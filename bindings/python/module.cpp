// The Python module of Rigg, _flukt_rigg. The package flukt_rigg (flukt_rigg/__init__.py) wraps
// it, and is the documented interface (docs/python.md): this module takes and gives plain values
// and leaves the keywords, the paths and the documentation to the package.

#include <rigg/rigg.hpp>

#include <flukt/core/error.hpp>
#include <flukt/version.hpp>

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <cstdint>
#include <string>
#include <vector>

namespace py = pybind11;
using rigg::json;
using rigg::jsonc::ordered_json;

namespace {

py::handle error_type;

template <class J>
py::object to_python(const J& j) {
    switch (j.type()) {
    case J::value_t::boolean: return py::bool_(j.template get<bool>());
    case J::value_t::number_integer: return py::int_(j.template get<std::int64_t>());
    case J::value_t::number_unsigned: return py::int_(j.template get<std::uint64_t>());
    case J::value_t::number_float: return py::float_(j.template get<double>());
    case J::value_t::string: return py::str(j.template get_ref<const std::string&>());
    case J::value_t::array: {
        py::list out;
        for (const J& item : j) {
            out.append(to_python(item));
        }
        return out;
    }
    case J::value_t::object: {
        py::dict out;
        for (const auto& [key, item] : j.items()) {
            out[py::str(key)] = to_python(item);
        }
        return out;
    }
    default: return py::none();
    }
}

/// A Python value as JSON: None, bools, numbers, text, lists and tuples, and dictionaries with
/// text keys. Anything else that converts to a float (a NumPy number) is taken as one.
template <class J>
J from_python(py::handle h) {
    if (h.is_none()) {
        return nullptr;
    }
    if (py::isinstance<py::bool_>(h)) {
        return h.cast<bool>();
    }
    if (py::isinstance<py::int_>(h)) {
        return h.cast<std::int64_t>();
    }
    if (py::isinstance<py::float_>(h)) {
        return h.cast<double>();
    }
    if (py::isinstance<py::str>(h)) {
        return h.cast<std::string>();
    }
    if (py::isinstance<py::dict>(h)) {
        J out = J::object();
        for (const auto& item : h.cast<py::dict>()) {
            if (!py::isinstance<py::str>(item.first)) {
                throw py::type_error("a dictionary for JSON has text keys");
            }
            out[item.first.cast<std::string>()] = from_python<J>(item.second);
        }
        return out;
    }
    if (py::isinstance<py::list>(h) || py::isinstance<py::tuple>(h)) {
        J out = J::array();
        for (const py::handle item : h) {
            out.push_back(from_python<J>(item));
        }
        return out;
    }
    if (py::hasattr(h, "__float__")) {
        return h.cast<double>();
    }
    throw py::type_error("cannot write a " + py::str(py::type::of(h).attr("__name__")).cast<std::string>() +
                         " as JSON");
}

rigg::Catalogue catalogue(const std::vector<std::string>& folders) {
    const rigg::DiskFiles files;
    return rigg::Catalogue::load(folders, files);
}

} // namespace

PYBIND11_MODULE(_flukt_rigg, m) {
    m.doc() = "Rigg's core, for the package flukt_rigg";
    m.attr("__version__") = std::string(rigg::version());
    m.attr("flukt_version") = std::string(flukt::version());

    // rigg::Error, and the errors of Flukt's library that reach Python, are flukt_rigg.Error.
    static py::exception<rigg::Error> error(m, "Error");
    error_type = error;
    py::register_exception_translator([](std::exception_ptr p) {
        try {
            if (p) {
                std::rethrow_exception(p);
            }
        } catch (const rigg::Error& e) {
            py::set_error(error_type, e.what());
        } catch (const flukt::Error& e) {
            py::set_error(error_type, e.what());
        }
    });

    m.def("templates", [](const std::vector<std::string>& folders) {
        json out = json::array();
        // Kept in a variable: a temporary's member in a range-for would not outlive the loop's
        // start (before C++23).
        const rigg::Catalogue c = catalogue(folders);
        for (const rigg::Template& t : c.templates()) {
            out.push_back({{"name", t.name}, {"version", t.version}, {"title", t.title}, {"origin", t.origin}});
        }
        return to_python(out);
    });

    m.def("template", [](const std::string& name, const std::vector<std::string>& folders) {
        return to_python(catalogue(folders).get(name).describe());
    });

    m.def("new", [](const std::string& folder, const std::string& name, const std::string& vehicle_name, bool overwrite,
                    const std::vector<std::string>& folders) {
        rigg::DiskFiles files;
        return rigg::create(catalogue(folders).get(name), folder, files,
                            rigg::NewOptions{.name = vehicle_name, .overwrite = overwrite});
    });

    m.def("check", [](const std::string& path, bool run, bool use_flukt, const std::vector<std::string>& folders) {
        const rigg::DiskFiles files;
        json report;
        {
            // A run can take a while; other Python threads may go on meanwhile.
            const rigg::Catalogue c = catalogue(folders);
            py::gil_scoped_release release;
            report = rigg::check(path, c, files, rigg::CheckOptions{.flukt = use_flukt, .run = run});
        }
        return to_python(report);
    });

    m.def("adopt", [](const std::string& path, const std::string& name, const std::vector<std::string>& folders) {
        rigg::DiskFiles files;
        rigg::adopt(path, catalogue(folders).get(name), files);
    });

    m.def("update", [](const std::string& path, const std::vector<std::string>& folders) {
        rigg::DiskFiles files;
        return to_python(rigg::update(path, catalogue(folders), files).to_json());
    });

    m.def("import_table", [](const std::string& vehicle, const std::string& table, py::handle options,
                             const std::vector<std::string>& folders) {
        rigg::DiskFiles files;
        const rigg::ImportOptions o = rigg::ImportOptions::from_json(from_python<json>(options));
        return to_python(rigg::import_table(vehicle, table, catalogue(folders), files, o).to_json());
    });

    m.def("import_sounding", [](const std::string& scenario, const std::string& sounding, py::handle options) {
        rigg::DiskFiles files;
        const rigg::SoundingOptions o = rigg::SoundingOptions::from_json(from_python<json>(options));
        return to_python(rigg::import_sounding(scenario, sounding, files, o).to_json());
    });

    m.def("import_plates", [](const std::string& vehicle, const std::string& plates, py::handle options) {
        rigg::DiskFiles files;
        const rigg::PlatesOptions o = rigg::PlatesOptions::from_json(from_python<json>(options));
        return to_python(rigg::import_plates(vehicle, plates, files, o).to_json());
    });

    m.def("fill", [](const std::string& vehicle, const std::string& slot, py::handle value, py::handle where,
                     const std::vector<std::string>& folders) {
        rigg::DiskFiles files;
        return to_python(rigg::fill(vehicle, slot, from_python<json>(value), catalogue(folders), files,
                                    rigg::FillPlace::from_json(from_python<json>(where)))
                             .to_json());
    });

    m.def("unfill", [](const std::string& vehicle, const std::string& slot, py::handle where,
                       const std::vector<std::string>& folders) {
        rigg::DiskFiles files;
        return to_python(
            rigg::unfill(vehicle, slot, catalogue(folders), files, rigg::FillPlace::from_json(from_python<json>(where)))
                .to_json());
    });

    m.def("add", [](const std::string& vehicle, const std::string& member, const std::string& name, py::handle options,
                    const std::vector<std::string>& folders) {
        rigg::DiskFiles files;
        const rigg::AddOptions o = rigg::AddOptions::from_json(from_python<json>(options));
        return to_python(rigg::add_member(vehicle, member, name, catalogue(folders), files, o).to_json());
    });

    m.def("remove", [](const std::string& vehicle, const std::string& member, const std::string& name,
                       const std::vector<std::string>& folders) {
        rigg::DiskFiles files;
        return to_python(rigg::remove_member(vehicle, member, name, catalogue(folders), files).to_json());
    });

    m.def("inputs", [](const std::string& path, const std::vector<std::string>& folders) {
        rigg::DiskFiles files;
        return to_python(rigg::describe_inputs(path, catalogue(folders), files));
    });

    m.def("example_inputs", [](const std::string& path, bool overwrite, const std::vector<std::string>& folders) {
        rigg::DiskFiles files;
        return rigg::write_example_inputs(path, catalogue(folders), files, overwrite);
    });

    m.def("generate", [](const std::string& path, const std::vector<std::string>& methods,
                         const std::vector<std::string>& slots, bool force, const std::vector<std::string>& folders) {
        rigg::DiskFiles files;
        return to_python(rigg::generate(path, catalogue(folders), files,
                                        rigg::GenerateOptions{.methods = methods, .slots = slots, .force = force})
                             .to_json());
    });

    m.def("parse_quantity", &rigg::parse_quantity);

    using rigg::jsonc::Document;
    py::class_<Document>(m, "Document")
        .def(py::init<std::string, std::string>(), py::arg("text"), py::arg("source") = "text")
        .def_property_readonly("text", &Document::text)
        .def_property_readonly("source", &Document::source)
        .def_property_readonly("value", [](const Document& d) { return to_python(d.value()); })
        .def("contains", &Document::contains, py::arg("pointer"))
        .def("get",
             [](const Document& d, const std::string& pointer, py::object fallback) -> py::object {
                 const auto v = d.get(pointer);
                 return v ? to_python(*v) : fallback;
             },
             py::arg("pointer"), py::arg("default") = py::none())
        .def("keys", &Document::keys, py::arg("pointer") = "")
        .def("position", &Document::position, py::arg("pointer"))
        .def("set",
             [](Document& d, const std::string& pointer, py::handle value, const std::string& comment) {
                 d.set_ordered(pointer, from_python<ordered_json>(value), comment);
             },
             py::arg("pointer"), py::arg("value"), py::arg("comment") = "")
        .def("insert",
             [](Document& d, const std::string& pointer, py::handle value) {
                 d.insert(pointer, from_python<json>(value));
             },
             py::arg("pointer"), py::arg("value"))
        .def("remove", py::overload_cast<std::string_view>(&Document::remove), py::arg("pointer"));
}
