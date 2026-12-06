// The methods: the built-in ones, running them on a design's inputs, and the records of what
// they wrote (include/rigg/methods.hpp, docs/methods.md).

#include <rigg/design.hpp>
#include <rigg/error.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>
#include <rigg/methods.hpp>
#include <rigg/rigg.hpp>

#include "internal.hpp"
#include "rocket.hpp"

#include <flukt/core/error.hpp>
#include <flukt/io/sha256.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace rigg {

namespace detail {

const MethodOutput* BuiltinMethod::find_output(std::string_view output) const {
    for (const MethodOutput& o : outputs) {
        if (o.name == output) {
            return &o;
        }
    }
    return nullptr;
}

const std::vector<BuiltinMethod>& builtin_methods() {
    using K = MethodOutput::Kind;
    static const std::vector<BuiltinMethod> list{
        {"barrowman",
         "Barrowman's method",
         {{"cna", K::table, "aero.mach", "1/rad", "the normal force coefficient's slope", {}},
          {"xcp", K::table, "aero.mach", "m", "the centre of pressure, aft of the nose tip", {}},
          {"cna_x2", K::table, "aero.mach", "m^2",
           "the sum of each part's normal force slope times the square of its centre of pressure's distance from the "
           "nose tip, for the pitch damping about any centre of mass",
           {}},
          {"cmq", K::expression, "", "1", "the pitch damping about the centre of mass xcg, per q L / (2 V)",
           {"cna", "xcp", "cna_x2"}},
          {"clp", K::table, "aero.mach", "1", "the roll damping, per p L / (2 V)", {}},
          {"cld", K::table, "aero.mach", "1/rad", "the roll forcing per radian of the fins' cant", {}},
          {"cant", K::number, "", "rad", "the fins' cant", {}}},
         {"body", "fins"},
         true,
         true,
         {.body = true}},
        {"drag",
         "Drag build-up",
         {{"cd_power_on", K::table, "aero.mach", "1", "the drag coefficient while the motor burns", {}},
          {"cd_power_off", K::table, "aero.mach", "1", "the drag coefficient with the motor burnt out", {}}},
         {"body", "fins", "finish", "motor"},
         true,
         false,
         {.body = true, .fin_thickness = true}},
        {"components",
         "Mass from the parts",
         {{"mass", K::table, "time", "kg", "the mass", {}},
          {"xcg", K::table, "time", "m", "the centre of mass, aft of the nose tip", {}},
          {"ixx", K::table, "time", "kg m^2", "the moment of inertia about the axis", {}},
          {"iyy", K::table, "time", "kg m^2", "the moment of inertia about a transverse axis through the centre of mass", {}}},
         {"body", "fins", "masses", "motor"},
         false,
         false,
         {.body = true, .masses = true, .fin_thickness = true, .motor = true}},
        {"motor",
         "Motor file",
         {{"thrust", K::table, "time", "N", "the thrust", {}},
          {"nozzle_position", K::number, "", "m", "the nozzle's exit, aft of the nose tip", {}},
          {"nozzle_exit_area", K::number, "", "m^2", "the area of the nozzle's exit", {}}},
         {"motor"},
         false,
         false,
         {.motor = true}},
    };
    return list;
}

const BuiltinMethod* find_builtin_method(std::string_view name) {
    for (const BuiltinMethod& m : builtin_methods()) {
        if (m.name == name) {
            return &m;
        }
    }
    return nullptr;
}

} // namespace detail

namespace {

using detail::BuiltinMethod;
using detail::MethodOutput;
namespace rk = rocket;

constexpr const char* inputs_place = "extensions.flukt.rigg.inputs";

/// What a method computed for one output.
struct Computed {
    std::vector<double> x;
    std::vector<double> y;
    std::string expression;
    double value = 0.0;
};

std::map<std::string, Computed> run(const BuiltinMethod& m, const rk::Rocket& r, double area, double length) {
    std::map<std::string, Computed> out;
    const auto table = [&](const std::string& name, const std::vector<double>& x, const std::vector<double>& y) {
        out[name] = Computed{x, y, {}, 0.0};
    };
    if (m.name == "barrowman") {
        const rk::Barrowman b = rk::barrowman(r, area, length, rk::mach_grid());
        table("cna", b.mach, b.cna);
        table("xcp", b.mach, b.xcp);
        table("cna_x2", b.mach, b.cna_x2);
        table("clp", b.mach, b.clp);
        table("cld", b.mach, b.cld);
        // About the centre of mass, which moves as the motor burns: the sum of each part's
        // normal force slope times the square of its distance from it.
        out["cmq"].expression =
            "-2 * ({cna_x2} - 2 * xcg * {cna} * {xcp} + xcg^2 * {cna}) / vehicle.reference_length^2";
        out["cant"].value = b.cant;
    } else if (m.name == "drag") {
        const rk::Drag d = rk::drag(r, area, rk::mach_grid());
        table("cd_power_on", d.mach, d.power_on);
        table("cd_power_off", d.mach, d.power_off);
    } else if (m.name == "components") {
        const rk::MassTables t = rk::mass_tables(r);
        std::vector<double> mass, xcg, ixx, iyy;
        for (const rk::MassProperties& p : t.values) {
            mass.push_back(p.mass);
            xcg.push_back(p.xcg);
            ixx.push_back(p.ixx);
            iyy.push_back(p.iyy);
        }
        table("mass", t.time, mass);
        table("xcg", t.time, xcg);
        table("ixx", t.time, ixx);
        table("iyy", t.time, iyy);
    } else if (m.name == "motor") {
        table("thrust", r.motor->times, r.motor->thrusts);
        out["nozzle_position"].value = r.motor->position;
        const double d = r.motor->exit_diameter.value_or(0.0);
        out["nozzle_exit_area"].value = 3.14159265358979323846 * d * d / 4.0;
    }
    return out;
}

std::string sha256_of(const json& value) {
    return flukt::sha256_hex(value.dump());
}

/// The method's own inputs, for the record: the inputs' keys it reads, the motor file's text
/// if it reads that, and the vehicle's references.
json method_inputs(const BuiltinMethod& m, const json& inputs, const rk::Rocket& r, double area, double length) {
    json out = {{"method", m.name}, {"inputs", json::object()}};
    for (const std::string& key : m.uses) {
        if (inputs.contains(key)) {
            out["inputs"][key] = inputs.at(key);
        }
    }
    if (m.needs.motor && r.motor) {
        out["motor_file_sha256"] = flukt::sha256_hex(r.motor->text);
    }
    if (m.reference_area) {
        out["reference_area"] = area;
    }
    if (m.reference_length) {
        out["reference_length"] = length;
    }
    return out;
}

/// The short name of a table's input, for a CSV file's header: "mach", "time".
std::string short_input(const std::string& input) {
    const std::size_t dot = input.find_last_of('.');
    return dot == std::string::npos ? input : input.substr(dot + 1);
}

std::string generated_comment(const detail::BuiltinMethod& b, const TemplateMethod& m, const MethodOutput& o) {
    return "Generated by rigg generate, " + (m.title.empty() ? b.title : m.title) + ": " + o.description + " [" + o.unit +
           "], from the inputs in the extension flukt.rigg. Change the inputs and run rigg generate again, rather "
           "than this.";
}

/// The methods to run, and their fills to make, from the options.
struct Selection {
    const TemplateMethod* method = nullptr;
    const BuiltinMethod* builtin = nullptr;
    std::vector<MethodFill> fills;
};

std::vector<Selection> select(const Template& t, const GenerateOptions& options) {
    std::vector<const TemplateMethod*> methods;
    if (options.methods.empty()) {
        for (const TemplateMethod& m : t.methods) {
            methods.push_back(&m);
        }
    } else {
        std::vector<std::string> names;
        for (const TemplateMethod& m : t.methods) {
            names.push_back(m.name);
        }
        for (const std::string& name : options.methods) {
            const TemplateMethod* m = t.find_method(name);
            if (m == nullptr) {
                const std::string close = flukt::closest_match(name, names);
                throw Error("the template " + t.name + " has no method \"" + name + "\"" +
                            (close.empty() ? "" : "; did you mean \"" + close + "\"?") + " Its methods are " +
                            detail::join(names));
            }
            if (std::find(methods.begin(), methods.end(), m) == methods.end()) {
                methods.push_back(m);
            }
        }
    }
    for (const std::string& slot : options.slots) {
        (void)detail::find_slot(t, slot);
        const bool filled = std::any_of(methods.begin(), methods.end(), [&](const TemplateMethod* m) {
            return std::any_of(m->fills.begin(), m->fills.end(), [&](const MethodFill& f) { return f.slot == slot; });
        });
        if (!filled) {
            throw Error("no method " + std::string(options.methods.empty() ? "of the template" : "given") +
                        " fills the slot " + slot);
        }
    }
    std::vector<Selection> out;
    for (const TemplateMethod* m : methods) {
        Selection s{m, detail::find_builtin_method(m->name), {}};
        for (const MethodFill& f : m->fills) {
            if (options.slots.empty() ||
                std::find(options.slots.begin(), options.slots.end(), f.slot) != options.slots.end()) {
                s.fills.push_back(f);
            }
        }
        if (!s.fills.empty()) {
            out.push_back(std::move(s));
        }
    }
    return out;
}

rk::Needs needs_of(const std::vector<const BuiltinMethod*>& methods) {
    rk::Needs n;
    for (const BuiltinMethod* m : methods) {
        n.body = n.body || m->needs.body;
        n.masses = n.masses || m->needs.masses;
        n.fin_thickness = n.fin_thickness || m->needs.fin_thickness;
        n.motor = n.motor || m->needs.motor;
    }
    return n;
}

/// The vehicle's references, if the methods need them.
std::pair<double, double> references(const json& v, const std::vector<const BuiltinMethod*>& methods) {
    double area = 0.0;
    double length = 0.0;
    for (const BuiltinMethod* m : methods) {
        if (m->reference_area && area == 0.0) {
            area = detail::vehicle_reference(v, "reference_area", "m^2");
        }
        if (m->reference_length && length == 0.0) {
            length = detail::vehicle_reference(v, "reference_length", "m");
        }
    }
    return {area, length};
}

std::function<std::optional<std::string>(const std::string&)> reader(const Files& files, const std::string& folder) {
    return [&files, folder](const std::string& file) { return files.read(join_path(folder, file)); };
}

/// The id of a method's output among the vehicle's variables: "cna_barrowman".
std::string output_id(const std::string& output, const std::string& method) {
    return output + "_" + method;
}

/// Sets a member of the extension. An extension written on one line, as a new design's is,
/// is written out again over several lines with the member, rather than have a long member
/// added to its line.
void set_extension_member(jsonc::Document& doc, const std::string& key, const jsonc::ordered_json& value,
                          const std::string& comment = {}) {
    const std::string at = extension_pointer;
    const std::vector<std::string> keys = doc.keys(at);
    const auto start = doc.position(at);
    const auto last = keys.empty() ? std::nullopt : doc.position(at + "/" + jsonc::escape_token(keys.back()));
    if (!doc.contains(at + "/" + jsonc::escape_token(key)) && start && last && start->first == last->first) {
        jsonc::ordered_json whole = jsonc::ordered_json::object();
        for (const std::string& k : keys) {
            whole[k] = jsonc::ordered_json::parse(doc.value().at("extensions").at(extension_name).at(k).dump());
        }
        whole[key] = value;
        doc.set_ordered(at, whole);
        return;
    }
    doc.set_ordered(at + "/" + jsonc::escape_token(key), value, comment);
}

} // namespace

json GenerateResult::to_json() const {
    return {{"methods", methods}, {"variables", variables}, {"files", files},
            {"filled", filled},   {"changes", changes},     {"left", left}};
}

GenerateResult generate(const std::string& path, const Catalogue& catalogue, Files& files, const GenerateOptions& options) {
    detail::Design d = detail::open_design(path, catalogue, files);
    const Template& t = *d.t;
    std::vector<Problem> problems;
    const Extension e = *read_extension(d.doc.value(), problems);
    if (e.version != t.version) {
        throw Error(path + " is made with version " + std::to_string(e.version) + " of the template " + t.name +
                    ", which is now at version " + std::to_string(t.version) + ": rigg update " + path + " first");
    }
    if (t.methods.empty()) {
        throw Error("the template " + t.name + " has no methods: its slots are filled by hand, with rigg fill and rigg import");
    }
    if (e.inputs.is_null()) {
        throw Error(path + " has no inputs for the methods: rigg inputs " + path +
                    " --example writes an example to start from (docs/methods.md)");
    }
    const std::vector<Selection> selection = select(t, options);
    std::vector<const BuiltinMethod*> builtins;
    for (const Selection& s : selection) {
        builtins.push_back(s.builtin);
    }
    const rk::Rocket r = rk::read_rocket(e.inputs, inputs_place, reader(files, d.folder), needs_of(builtins));
    const auto [area, length] = references(d.doc.value(), builtins);
    const json starting = jsonc::Document(t.files.at(t.vehicle), t.origin + "/" + t.vehicle).value();

    // What to write, checked before anything is.
    struct Variable {
        std::string id;
        jsonc::ordered_json def;
        std::string comment;
        std::string file;
        std::string csv;
    };
    struct Plan {
        const Selection* selection;
        std::map<std::string, Computed> computed;
        std::vector<Variable> variables;
        json record;
    };
    std::vector<Plan> plans;
    std::vector<std::string> conflicts;
    for (const Selection& s : selection) {
        Plan plan{&s, run(*s.builtin, r, area, length), {}, json::object()};
        const json old = e.generated.is_object() && e.generated.contains(s.method->name) ? e.generated.at(s.method->name)
                                                                                        : json::object();
        // The outputs the method's fills use, and those they refer to: all of them, so that the
        // record is of one set of inputs, even when only some slots are filled.
        std::vector<std::string> wanted;
        const std::function<void(const std::string&)> want = [&](const std::string& name) {
            const MethodOutput* o = s.builtin->find_output(name);
            if (o->kind == MethodOutput::Kind::number ||
                std::find(wanted.begin(), wanted.end(), name) != wanted.end()) {
                return;
            }
            for (const std::string& need : o->needs) {
                want(need);
            }
            wanted.push_back(name);
        };
        for (const MethodFill& f : s.method->fills) {
            want(f.output);
        }
        for (const std::string& name : wanted) {
            const MethodOutput& o = *s.builtin->find_output(name);
            const Computed& c = plan.computed.at(name);
            Variable v;
            v.id = output_id(name, s.method->name);
            v.comment = generated_comment(*s.builtin, *s.method, o);
            if (o.kind == MethodOutput::Kind::expression) {
                std::string text = c.expression;
                for (const std::string& need : o.needs) {
                    const std::string token = "{" + need + "}";
                    for (std::size_t at = text.find(token); at != std::string::npos; at = text.find(token)) {
                        text.replace(at, token.size(), output_id(need, s.method->name));
                    }
                }
                v.def = text;
            } else {
                std::vector<double> x;
                std::vector<double> y;
                for (std::size_t i = 0; i < c.x.size(); ++i) {
                    x.push_back(detail::round12(c.x[i]));
                    y.push_back(detail::round12(c.y[i]) + 0.0);  // No "-0".
                }
                v.def = jsonc::ordered_json::object();
                if (x.size() > 10) {
                    v.file = "data/" + v.id + ".csv";
                    v.def["table"] = v.file;
                    v.csv = "# " + v.comment + "\n" + short_input(o.input) + "," + v.id + "\n";
                    for (std::size_t i = 0; i < x.size(); ++i) {
                        v.csv += json(x[i]).dump() + "," + json(y[i]).dump() + "\n";
                    }
                    v.comment = "Generated by rigg generate (" + s.method->name + "); the file says from what.";
                } else {
                    jsonc::ordered_json inline_table = jsonc::ordered_json::object();
                    inline_table["axes"] = jsonc::ordered_json::array({x});
                    inline_table["values"] = y;
                    v.def["table"] = inline_table;
                }
                v.def["inputs"] = {o.input};
                v.def["out_of_range"] = "clamp";
            }
            // Rigg's own, or the user's?
            const std::string at = "/setup/variables/" + jsonc::escape_token(v.id);
            if (const json* current = jsonc::lookup(d.doc.value(), at); current != nullptr && !options.force) {
                const json* recorded = jsonc::lookup(old, "/variables/" + jsonc::escape_token(v.id));
                if (recorded == nullptr) {
                    conflicts.push_back("the vehicle has a variable " + v.id + " that rigg generate did not make");
                } else if (*recorded != sha256_of(*current)) {
                    conflicts.push_back("the variable " + v.id + " has been changed since rigg generate made it");
                }
            }
            if (!v.file.empty() && !options.force) {
                if (const std::optional<std::string> current = files.read(join_path(d.folder, v.file))) {
                    const json* recorded = jsonc::lookup(old, "/files/" + jsonc::escape_token(v.file));
                    if (recorded == nullptr) {
                        conflicts.push_back("the file " + join_path(d.folder, v.file) + " is there, and rigg generate did not make it");
                    } else if (*recorded != flukt::sha256_hex(*current)) {
                        conflicts.push_back("the file " + join_path(d.folder, v.file) +
                                            " has been changed since rigg generate made it");
                    }
                }
            }
            plan.variables.push_back(std::move(v));
        }
        // The places of numbers it filled before, and does not fill this time, stay its own.
        const json* old_places = jsonc::lookup(old, "/places");
        plan.record = {{"by", "rigg " + std::string(rigg::version())},
                       {"inputs_sha256", sha256_of(method_inputs(*s.builtin, e.inputs, r, area, length))},
                       {"variables", json::object()},
                       {"files", json::object()},
                       {"places", old_places != nullptr && old_places->is_object() ? *old_places : json::object()}};
        plans.push_back(std::move(plan));
    }
    if (!conflicts.empty()) {
        std::string message = "rigg generate would replace what is not its own:";
        for (const std::string& c : conflicts) {
            message += "\n  " + c;
        }
        throw Error(message + "\nRename or remove them, or replace them with --force.");
    }

    // The variables.
    GenerateResult result;
    for (Plan& plan : plans) {
        result.methods.push_back(plan.selection->method->name);
        for (const Variable& v : plan.variables) {
            const std::string at = "/setup/variables/" + jsonc::escape_token(v.id);
            const json value = json::parse(v.def.dump());
            if (const json* current = jsonc::lookup(d.doc.value(), at); current == nullptr || *current != value) {
                d.doc.set_ordered(at, v.def, v.comment);
                result.variables.push_back(v.id);
            }
            plan.record["variables"][v.id] = sha256_of(value);
            if (!v.file.empty()) {
                plan.record["files"][v.file] = flukt::sha256_hex(v.csv);
            }
        }
    }

    // The slots and the parameters, where they hold the starting file's or Rigg's own.
    for (Plan& plan : plans) {
        const Selection& s = *plan.selection;
        const json old = e.generated.is_object() && e.generated.contains(s.method->name) ? e.generated.at(s.method->name)
                                                                                        : json::object();
        const auto ours = [&](const std::string& place, const json& current, const json& value) {
            if (current == value || options.force) {
                return true;
            }
            if (const json* start = jsonc::lookup(starting, place); start != nullptr && *start == current) {
                return true;
            }
            const json* recorded = jsonc::lookup(old, "/places/" + jsonc::escape_token(place));
            return recorded != nullptr && *recorded == current;
        };
        for (const MethodFill& f : s.fills) {
            const Slot& slot = detail::find_slot(t, f.slot);
            const MethodOutput& o = *s.builtin->find_output(f.output);
            const Computed& c = plan.computed.at(f.output);
            const json value = o.kind == MethodOutput::Kind::number ? json(detail::round12(c.value) + 0.0)
                                                                    : json(output_id(f.output, s.method->name));
            const bool named = std::find(options.slots.begin(), options.slots.end(), f.slot) != options.slots.end();
            bool filled = false;
            for (const std::string& place : detail::fill_places(d.doc.value(), slot, FillPlace{"", f.phase, ""})) {
                const json* current = jsonc::lookup(d.doc.value(), place);
                if (current != nullptr && !named && !ours(place, *current, value)) {
                    result.left.push_back("the slot " + f.slot + " at " + jsonc::describe_pointer(place) + ", which holds " +
                                          (current->is_string() ? current->get<std::string>() : current->dump()) +
                                          ": rigg generate " + path + " --slots " + f.slot + " fills it with " +
                                          (value.is_string() ? value.get<std::string>() : value.dump()));
                    continue;
                }
                (void)detail::check_value(d.doc.value(), slot, value, detail::place_variables(place, slot));
                if (current == nullptr || *current != value) {
                    d.doc.set(place, value);
                    result.filled.push_back(f.slot + " with " + (value.is_string() ? value.get<std::string>() : value.dump()) +
                                            " at " + jsonc::describe_pointer(place));
                }
                if (value.is_number()) {
                    plan.record["places"][place] = value;
                }
                filled = true;
            }
            if (filled && o.kind == MethodOutput::Kind::table) {
                const auto changes = detail::narrow_envelope(d.doc, {{o.input, {c.x.front(), c.x.back()}}},
                                                             output_id(f.output, s.method->name));
                result.changes.insert(result.changes.end(), changes.begin(), changes.end());
            }
        }
        for (const auto& [parameter, output] : s.method->parameters) {
            const std::string place = "/parameters/" + jsonc::escape_token(parameter) + "/value";
            if (jsonc::lookup(d.doc.value(), "/parameters/" + jsonc::escape_token(parameter)) == nullptr) {
                throw Error("the vehicle has no parameter " + parameter + ", whose value the method " + s.method->name +
                            " sets");
            }
            const json value = detail::round12(plan.computed.at(output).value) + 0.0;
            const json* current = jsonc::lookup(d.doc.value(), place);
            if (current != nullptr && !ours(place, *current, value)) {
                result.left.push_back("the parameter " + parameter + ", whose value is " + current->dump() +
                                      ": rigg generate " + path + " --force sets it to " + value.dump());
                continue;
            }
            if (current == nullptr || *current != value) {
                d.doc.set(place, value);
                result.changes.push_back("parameter " + parameter + ": value " + value.dump());
            }
            plan.record["places"][place] = value;
        }
        for (const char* key : {"files", "places"}) {
            if (plan.record[key].empty()) {
                plan.record.erase(key);
            }
        }
        const jsonc::ordered_json record = jsonc::ordered_json::parse(plan.record.dump());
        if (d.doc.contains(std::string(extension_pointer) + "/generated")) {
            d.doc.set_ordered(std::string(extension_pointer) + "/generated/" + jsonc::escape_token(s.method->name), record);
        } else {
            set_extension_member(d.doc, "generated", jsonc::ordered_json{{s.method->name, record}});
        }
    }

    for (const Plan& plan : plans) {
        for (const Variable& v : plan.variables) {
            if (!v.file.empty() && files.read(join_path(d.folder, v.file)) != v.csv) {
                files.write(join_path(d.folder, v.file), v.csv);
                result.files.push_back(join_path(d.folder, v.file));
            }
        }
    }
    files.write(path, d.doc.text());
    return result;
}

std::vector<std::string> write_example_inputs(const std::string& path, const Catalogue& catalogue, Files& files,
                                              bool overwrite) {
    detail::Design d = detail::open_design(path, catalogue, files);
    const Template& t = *d.t;
    if (t.example_inputs.is_null()) {
        throw Error("the template " + t.name + " has no example inputs");
    }
    const std::string at = std::string(extension_pointer) + "/inputs";
    if (d.doc.contains(at) && !overwrite) {
        throw Error(path + " has inputs already; replace them with --overwrite");
    }
    std::vector<std::string> there;
    for (const std::string& file : t.example_files) {
        const std::string target = join_path(d.folder, file);
        if (const std::optional<std::string> current = files.read(target); current && *current != t.files.at(file)) {
            there.push_back(target);
        }
    }
    if (!there.empty() && !overwrite) {
        throw Error("the example's files are there already, with other content: " + detail::join(there) +
                    "; replace them with --overwrite");
    }
    set_extension_member(d.doc, "inputs", t.example_inputs);
    std::vector<std::string> written;
    for (const std::string& file : t.example_files) {
        const std::string target = join_path(d.folder, file);
        files.write(target, t.files.at(file));
        written.push_back(target);
    }
    files.write(path, d.doc.text());
    written.push_back(path);
    return written;
}

namespace detail {

std::vector<GeneratedStatus> generated_status(const json& vehicle, const Extension& e, const Template& t,
                                              const std::string& folder, const Files& files) {
    std::vector<GeneratedStatus> out;
    if (!e.generated.is_object()) {
        return out;
    }
    // In the template's order, then any others.
    std::vector<std::string> names;
    for (const TemplateMethod& m : t.methods) {
        if (e.generated.contains(m.name)) {
            names.push_back(m.name);
        }
    }
    for (const auto& [name, record] : e.generated.items()) {
        if (std::find(names.begin(), names.end(), name) == names.end()) {
            names.push_back(name);
        }
    }
    for (const std::string& name : names) {
        const json& record = e.generated.at(name);
        GeneratedStatus s;
        s.method = name;
        const BuiltinMethod* builtin = find_builtin_method(name);
        if (builtin == nullptr || t.find_method(name) == nullptr || !record.is_object()) {
            s.state = "unknown";
            s.details.push_back("the template " + t.name + " has no method " + name);
            out.push_back(std::move(s));
            continue;
        }
        // The variables and files: there, and as rigg generate wrote them?
        if (const json* variables = jsonc::lookup(record, "/variables"); variables != nullptr && variables->is_object()) {
            for (const auto& [id, hash] : variables->items()) {
                const json* current = jsonc::lookup(vehicle, "/setup/variables/" + jsonc::escape_token(id));
                if (current == nullptr) {
                    s.details.push_back("the variable " + id + " is not there");
                    s.state = "missing";
                } else if (hash != sha256_of(*current)) {
                    s.details.push_back("the variable " + id + " has been changed since rigg generate made it");
                    if (s.state.empty()) {
                        s.state = "changed";
                    }
                }
            }
        }
        if (const json* written = jsonc::lookup(record, "/files"); written != nullptr && written->is_object()) {
            for (const auto& [file, hash] : written->items()) {
                const std::optional<std::string> current = files.read(join_path(folder, file));
                if (!current) {
                    s.details.push_back("the file " + file + " is not there");
                    s.state = "missing";
                } else if (hash != flukt::sha256_hex(*current)) {
                    s.details.push_back("the file " + file + " has been changed since rigg generate made it");
                    if (s.state.empty()) {
                        s.state = "changed";
                    }
                }
            }
        }
        // The inputs: the same as those it was made from?
        try {
            if (e.inputs.is_null()) {
                throw Error("there are no inputs");
            }
            const rk::Rocket r = rk::read_rocket(e.inputs, inputs_place, reader(files, folder), builtin->needs);
            const auto [area, length] = references(vehicle, {builtin});
            if (record.value("inputs_sha256", json()) != sha256_of(method_inputs(*builtin, e.inputs, r, area, length))) {
                s.details.push_back("made from other inputs than the vehicle file's now");
                if (s.state.empty()) {
                    s.state = "outdated";
                }
            }
        } catch (const Error& error) {
            s.details.push_back(std::string("the inputs cannot be read: ") + error.what());
            if (s.state.empty()) {
                s.state = "outdated";
            }
        }
        if (s.state.empty()) {
            s.state = "up to date";
        }
        out.push_back(std::move(s));
    }
    return out;
}

json GeneratedStatus::to_json() const {
    return {{"method", method}, {"state", state}, {"details", details}};
}

} // namespace detail

json describe_inputs(const std::string& path, const Catalogue& catalogue, const Files& files) {
    const detail::Design d = detail::open_design(path, catalogue, files);
    const Template& t = *d.t;
    std::vector<Problem> problems;
    const Extension e = *read_extension(d.doc.value(), problems);
    json out = {{"file", path}, {"template", t.name}, {"inputs", !e.inputs.is_null()}, {"methods", json::array()}};
    const std::vector<detail::GeneratedStatus> status = detail::generated_status(d.doc.value(), e, t, d.folder, files);
    for (const TemplateMethod& m : t.methods) {
        const BuiltinMethod* builtin = detail::find_builtin_method(m.name);
        json method = {{"name", m.name}, {"title", m.title}, {"slots", json::array()}};
        for (const MethodFill& f : m.fills) {
            method["slots"].push_back(f.phase.empty() ? f.slot : f.slot + " (phase " + f.phase + ")");
        }
        if (e.inputs.is_null()) {
            method["ready"] = false;
            method["missing"] = "there are no inputs";
        } else {
            try {
                (void)rk::read_rocket(e.inputs, inputs_place, reader(files, d.folder), builtin->needs);
                (void)references(d.doc.value(), {builtin});
                method["ready"] = true;
            } catch (const Error& error) {
                method["ready"] = false;
                method["missing"] = error.what();
            }
        }
        method["generated"] = "not generated";
        for (const detail::GeneratedStatus& s : status) {
            if (s.method == m.name) {
                method["generated"] = s.state;
                method["details"] = s.details;
            }
        }
        out["methods"].push_back(method);
    }
    // A summary of the rocket, as far as the inputs go.
    if (!e.inputs.is_null()) {
        try {
            const rk::Rocket r = rk::read_rocket(e.inputs, inputs_place, reader(files, d.folder), {});
            json rocket = {{"length", r.length()}, {"diameter", 2.0 * r.max_radius()}, {"parts", r.body.size()},
                           {"fin_sets", r.fins.size()}, {"masses", r.masses.size()}};
            try {
                const rk::Rocket full =
                    rk::read_rocket(e.inputs, inputs_place, reader(files, d.folder), {.body = true, .masses = true, .fin_thickness = true});
                const rk::MassProperties dry = rk::dry_mass(full);
                rocket["dry_mass"] = {{"mass", dry.mass}, {"xcg", dry.xcg}, {"ixx", dry.ixx}, {"iyy", dry.iyy}};
            } catch (const Error&) {
            }
            if (e.inputs.contains("motor")) {
                try {
                    const rk::Rocket with_motor = rk::read_rocket(e.inputs, inputs_place, reader(files, d.folder), {.motor = true});
                    const rk::Motor& m = *with_motor.motor;
                    rocket["motor"] = {{"name", m.name},
                                       {"file", m.file},
                                       {"impulse", m.impulse()},
                                       {"burn_time", m.times.back()},
                                       {"propellant_mass", m.propellant_mass},
                                       {"total_mass", m.total_mass}};
                } catch (const Error&) {
                }
            }
            out["rocket"] = rocket;
        } catch (const Error& error) {
            out["problem"] = error.what();
        }
    }
    return out;
}

} // namespace rigg
