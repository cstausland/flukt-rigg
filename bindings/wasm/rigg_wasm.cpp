// The JavaScript interface of Rigg, for the browser and Node.js (Emscripten, embind;
// docs/javascript.md).
//
//   import createRigg from "./rigg.js";
//   const rigg = await createRigg();
//   const files = {};                                    // the files, by path: text or bytes
//   rigg.create("rocket.passive_axisymmetric", "my_rocket", files, { name: "My rocket" });
//   files["tunnel.csv"] = csv;
//   rigg.importTable("my_rocket/vehicle.jsonc", "tunnel.csv", files, { slot: "cna", fill: true });
//   const report = rigg.check("my_rocket/vehicle.jsonc", files, { run: true });
//
// Every function that reads or writes files takes them as a plain object of contents by path,
// and writes what it changes back into the same object. Errors become JavaScript Errors with
// Rigg's message.
//
// The build also writes TypeScript definitions of the module, rigg.d.ts (--emit-tsd), with the
// types registered below.

#include <rigg/rigg.hpp>

#include <flukt/version.hpp>

#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

using emscripten::val;
using rigg::json;
using rigg::jsonc::ordered_json;

namespace {

// JavaScript values with a TypeScript type, registered under it in EMSCRIPTEN_BINDINGS.
EMSCRIPTEN_DECLARE_VAL_TYPE(Files)
EMSCRIPTEN_DECLARE_VAL_TYPE(CatalogueOptions)
EMSCRIPTEN_DECLARE_VAL_TYPE(CreateOptions)
EMSCRIPTEN_DECLARE_VAL_TYPE(AdoptOptions)
EMSCRIPTEN_DECLARE_VAL_TYPE(CheckOptions)
EMSCRIPTEN_DECLARE_VAL_TYPE(ImportOptions)
EMSCRIPTEN_DECLARE_VAL_TYPE(FillOptions)
EMSCRIPTEN_DECLARE_VAL_TYPE(TemplateList)
EMSCRIPTEN_DECLARE_VAL_TYPE(TemplateInfo)
EMSCRIPTEN_DECLARE_VAL_TYPE(Paths)
EMSCRIPTEN_DECLARE_VAL_TYPE(CheckReport)
EMSCRIPTEN_DECLARE_VAL_TYPE(ImportResult)
EMSCRIPTEN_DECLARE_VAL_TYPE(SoundingOptions)
EMSCRIPTEN_DECLARE_VAL_TYPE(SoundingResult)
EMSCRIPTEN_DECLARE_VAL_TYPE(PlatesOptions)
EMSCRIPTEN_DECLARE_VAL_TYPE(PlatesResult)
EMSCRIPTEN_DECLARE_VAL_TYPE(FillResult)
EMSCRIPTEN_DECLARE_VAL_TYPE(AddOptions)
EMSCRIPTEN_DECLARE_VAL_TYPE(MemberResult)
EMSCRIPTEN_DECLARE_VAL_TYPE(UpdateResult)
EMSCRIPTEN_DECLARE_VAL_TYPE(ExampleOptions)
EMSCRIPTEN_DECLARE_VAL_TYPE(GenerateOptions)
EMSCRIPTEN_DECLARE_VAL_TYPE(GenerateResult)
EMSCRIPTEN_DECLARE_VAL_TYPE(InputsReport)
EMSCRIPTEN_DECLARE_VAL_TYPE(Value)
EMSCRIPTEN_DECLARE_VAL_TYPE(OptionalValue)
EMSCRIPTEN_DECLARE_VAL_TYPE(Position)
EMSCRIPTEN_DECLARE_VAL_TYPE(Keys)

[[noreturn]] void throw_js(const std::string& message) {
    val::global("Error").new_(message).throw_();
    __builtin_unreachable();
}

/// Runs `body`, turning C++ exceptions into JavaScript Errors.
template <class Body>
auto guarded(Body&& body) -> decltype(body()) {
    try {
        return body();
    } catch (const std::exception& e) {
        throw_js(e.what());
    }
}

template <class J = json>
J to_json(const val& v) {
    if (v.isUndefined() || v.isNull()) {
        return nullptr;
    }
    return J::parse(val::global("JSON").call<std::string>("stringify", v));
}

val to_val(const json& j) {
    return val::global("JSON").call<val>("parse", j.dump());
}

/// The options' value for `key`, or null.
json option(const json& options, const char* key) {
    return options.is_object() && options.contains(key) ? options.at(key) : json();
}

/// Checks that an object of options has only the keys a function takes.
void check_keys(const json& options, std::initializer_list<const char*> known, const char* what) {
    if (options.is_null()) {
        return;
    }
    if (!options.is_object()) {
        throw rigg::Error(std::string(what) + ": expected an object of options");
    }
    for (const auto& [key, value] : options.items()) {
        if (std::find_if(known.begin(), known.end(), [&](const char* k) { return key == k; }) == known.end()) {
            throw rigg::Error(std::string(what) + ": unknown option \"" + key + "\"");
        }
    }
}

/// The files of a JavaScript object, by path: text, or bytes (a Uint8Array).
class JsFiles {
public:
    explicit JsFiles(const val& files) : files_(files) {
        if (files.isUndefined() || files.isNull() || files.typeOf().as<std::string>() != "object") {
            throw rigg::Error("give the files as an object of their contents by path, such as {}");
        }
        const val entries = val::global("Object").call<val>("entries", files);
        const unsigned n = entries["length"].as<unsigned>();
        for (unsigned i = 0; i < n; ++i) {
            const std::string path = entries[i][0].as<std::string>();
            // embind takes a string, or bytes from an ArrayBuffer or a typed array of bytes.
            const std::string content = entries[i][1].as<std::string>();
            memory_.write(path, content);
            given_[rigg::join_path("", path)] = content;
        }
    }

    rigg::MemoryFiles& files() { return memory_; }

    /// Writes the files that are new or changed back into the object.
    void write_back() {
        for (const auto& [path, content] : memory_.all()) {
            const auto it = given_.find(path);
            if (it == given_.end() || it->second != content) {
                files_.set(path, content);
            }
        }
    }

private:
    val files_;
    rigg::MemoryFiles memory_;
    std::map<std::string, std::string> given_;
};

std::vector<std::string> folders_of(const json& options) {
    const json folders = option(options, "templates");
    if (folders.is_null()) {
        return {};
    }
    if (!folders.is_array() || !std::all_of(folders.begin(), folders.end(), [](const json& f) { return f.is_string(); })) {
        throw rigg::Error("\"templates\": expected a list of folders among the files");
    }
    return folders.get<std::vector<std::string>>();
}

/// The built-in templates and those of the folders "templates" names among the files.
rigg::Catalogue catalogue(const json& options, const rigg::Files& files) {
    return rigg::Catalogue::load(folders_of(options), files, false);
}

/// The catalogue when no files are given: the built-in templates, or those of `options.files`.
rigg::Catalogue catalogue_of(const val& options) {
    const json o = to_json(options);
    check_keys(o, {"files", "templates"}, "templates");
    if (options.isUndefined() || options.isNull() || options["files"].isUndefined()) {
        if (!folders_of(o).empty()) {
            throw rigg::Error("templates: give the files the template folders are among, as \"files\"");
        }
        return rigg::Catalogue::built_in();
    }
    JsFiles files(options["files"]);
    return catalogue(o, files.files());
}

TemplateList templates(CatalogueOptions options) {
    return guarded([&] {
        json out = json::array();
        const rigg::Catalogue c = catalogue_of(options);
        for (const rigg::Template& t : c.templates()) {
            out.push_back({{"name", t.name}, {"version", t.version}, {"title", t.title}, {"origin", t.origin}});
        }
        return TemplateList(to_val(out));
    });
}
TemplateList templates_only() { return templates(CatalogueOptions(val::undefined())); }

TemplateInfo template_info(const std::string& name, CatalogueOptions options) {
    return guarded([&] { return TemplateInfo(to_val(catalogue_of(options).get(name).describe())); });
}
TemplateInfo template_only(const std::string& name) { return template_info(name, CatalogueOptions(val::undefined())); }

Paths create(const std::string& name, const std::string& folder, Files files, CreateOptions options) {
    return guarded([&] {
        const json o = to_json(options);
        check_keys(o, {"name", "overwrite", "templates"}, "create");
        JsFiles js(files);
        const rigg::Catalogue c = catalogue(o, js.files());
        const json vehicle_name = option(o, "name");
        const json overwrite = option(o, "overwrite");
        const std::vector<std::string> written =
            rigg::create(c.get(name), folder, js.files(),
                         rigg::NewOptions{.name = vehicle_name.is_string() ? vehicle_name.get<std::string>() : "",
                                          .overwrite = overwrite.is_boolean() && overwrite.get<bool>()});
        js.write_back();
        return Paths(to_val(written));
    });
}
Paths create_only(const std::string& name, const std::string& folder, Files files) {
    return create(name, folder, files, CreateOptions(val::undefined()));
}

CheckReport check(const std::string& path, Files files, CheckOptions options) {
    return guarded([&] {
        const json o = to_json(options);
        check_keys(o, {"run", "flukt", "templates"}, "check");
        JsFiles js(files);
        const json run = option(o, "run");
        const json use_flukt = option(o, "flukt");
        const json report =
            rigg::check(path, catalogue(o, js.files()), js.files(),
                        rigg::CheckOptions{.flukt = !use_flukt.is_boolean() || use_flukt.get<bool>(),
                                           .run = run.is_boolean() && run.get<bool>()});
        return CheckReport(to_val(report));
    });
}
CheckReport check_only(const std::string& path, Files files) { return check(path, files, CheckOptions(val::undefined())); }

void adopt(const std::string& path, const std::string& name, Files files, AdoptOptions options) {
    guarded([&] {
        const json o = to_json(options);
        check_keys(o, {"templates"}, "adopt");
        JsFiles js(files);
        rigg::adopt(path, catalogue(o, js.files()).get(name), js.files());
        js.write_back();
    });
}
void adopt_only(const std::string& path, const std::string& name, Files files) {
    adopt(path, name, files, AdoptOptions(val::undefined()));
}

UpdateResult update(const std::string& path, Files files, AdoptOptions options) {
    return guarded([&] {
        const json o = to_json(options);
        check_keys(o, {"templates"}, "update");
        JsFiles js(files);
        const rigg::UpdateResult r = rigg::update(path, catalogue(o, js.files()), js.files());
        js.write_back();
        return UpdateResult(to_val(r.to_json()));
    });
}
UpdateResult update_only(const std::string& path, Files files) { return update(path, files, AdoptOptions(val::undefined())); }

ImportResult import_table(const std::string& vehicle, const std::string& table, Files files, ImportOptions options) {
    return guarded([&] {
        json o = to_json(options);
        const std::vector<std::string> folders = folders_of(o);
        if (o.is_object()) {
            o.erase("templates");
        }
        JsFiles js(files);
        const rigg::Catalogue c = rigg::Catalogue::load(folders, js.files(), false);
        const rigg::ImportResult r = rigg::import_table(vehicle, table, c, js.files(), rigg::ImportOptions::from_json(o));
        js.write_back();
        return ImportResult(to_val(r.to_json()));
    });
}

SoundingResult import_sounding(const std::string& scenario, const std::string& sounding, Files files,
                               SoundingOptions options) {
    return guarded([&] {
        const json o = to_json(options);
        JsFiles js(files);
        const rigg::SoundingResult r =
            rigg::import_sounding(scenario, sounding, js.files(), rigg::SoundingOptions::from_json(o));
        js.write_back();
        return SoundingResult(to_val(r.to_json()));
    });
}
SoundingResult import_sounding_only(const std::string& scenario, const std::string& sounding, Files files) {
    return import_sounding(scenario, sounding, files, SoundingOptions(val::undefined()));
}

PlatesResult import_plates(const std::string& vehicle, const std::string& plates, Files files, PlatesOptions options) {
    return guarded([&] {
        const json o = to_json(options);
        JsFiles js(files);
        const rigg::PlatesResult r = rigg::import_plates(vehicle, plates, js.files(), rigg::PlatesOptions::from_json(o));
        js.write_back();
        return PlatesResult(to_val(r.to_json()));
    });
}
PlatesResult import_plates_only(const std::string& vehicle, const std::string& plates, Files files) {
    return import_plates(vehicle, plates, files, PlatesOptions(val::undefined()));
}

/// The place to fill at: the options without "templates".
json fill_place(const json& o) {
    json where = o;
    if (where.is_object()) {
        where.erase("templates");
    }
    return where;
}

FillResult fill(const std::string& vehicle, const std::string& slot, Value value, Files files, FillOptions options) {
    return guarded([&] {
        json o = to_json(options);
        JsFiles js(files);
        const rigg::Catalogue c = catalogue(o, js.files());
        const rigg::FillResult r = rigg::fill(vehicle, slot, to_json(value), c, js.files(),
                                              rigg::FillPlace::from_json(fill_place(o)));
        js.write_back();
        return FillResult(to_val(r.to_json()));
    });
}
FillResult fill_only(const std::string& vehicle, const std::string& slot, Value value, Files files) {
    return fill(vehicle, slot, value, files, FillOptions(val::undefined()));
}

FillResult unfill(const std::string& vehicle, const std::string& slot, Files files, FillOptions options) {
    return guarded([&] {
        json o = to_json(options);
        JsFiles js(files);
        const rigg::Catalogue c = catalogue(o, js.files());
        const rigg::FillResult r = rigg::unfill(vehicle, slot, c, js.files(), rigg::FillPlace::from_json(fill_place(o)));
        js.write_back();
        return FillResult(to_val(r.to_json()));
    });
}

MemberResult add_member(const std::string& vehicle, const std::string& member, const std::string& name, Files files,
                 AddOptions options) {
    return guarded([&] {
        json o = to_json(options);
        JsFiles js(files);
        const rigg::Catalogue c = catalogue(o, js.files());
        if (o.is_object()) {
            o.erase("templates");
        }
        const rigg::MemberResult r = rigg::add_member(vehicle, member, name, c, js.files(), rigg::AddOptions::from_json(o));
        js.write_back();
        return MemberResult(to_val(r.to_json()));
    });
}
MemberResult add_member_only(const std::string& vehicle, const std::string& member, const std::string& name, Files files) {
    return add_member(vehicle, member, name, files, AddOptions(val::undefined()));
}

MemberResult remove_member(const std::string& vehicle, const std::string& member, const std::string& name, Files files,
                    AdoptOptions options) {
    return guarded([&] {
        const json o = to_json(options);
        check_keys(o, {"templates"}, "remove");
        JsFiles js(files);
        const rigg::MemberResult r = rigg::remove_member(vehicle, member, name, catalogue(o, js.files()), js.files());
        js.write_back();
        return MemberResult(to_val(r.to_json()));
    });
}
MemberResult remove_member_only(const std::string& vehicle, const std::string& member, const std::string& name, Files files) {
    return remove_member(vehicle, member, name, files, AdoptOptions(val::undefined()));
}

InputsReport inputs(const std::string& path, Files files, AdoptOptions options) {
    return guarded([&] {
        const json o = to_json(options);
        check_keys(o, {"templates"}, "inputs");
        JsFiles js(files);
        return InputsReport(to_val(rigg::describe_inputs(path, catalogue(o, js.files()), js.files())));
    });
}
InputsReport inputs_only(const std::string& path, Files files) { return inputs(path, files, AdoptOptions(val::undefined())); }

Paths example_inputs(const std::string& path, Files files, ExampleOptions options) {
    return guarded([&] {
        const json o = to_json(options);
        check_keys(o, {"overwrite", "templates"}, "exampleInputs");
        JsFiles js(files);
        const json overwrite = option(o, "overwrite");
        const std::vector<std::string> written = rigg::write_example_inputs(
            path, catalogue(o, js.files()), js.files(), overwrite.is_boolean() && overwrite.get<bool>());
        js.write_back();
        return Paths(to_val(written));
    });
}
Paths example_inputs_only(const std::string& path, Files files) {
    return example_inputs(path, files, ExampleOptions(val::undefined()));
}

/// A list of names from the options, or none.
std::vector<std::string> names(const json& o, const char* key) {
    const json list = option(o, key);
    if (list.is_null()) {
        return {};
    }
    if (!list.is_array() || !std::all_of(list.begin(), list.end(), [](const json& n) { return n.is_string(); })) {
        throw rigg::Error(std::string("generate: \"") + key + "\" is a list of names");
    }
    return list.get<std::vector<std::string>>();
}

GenerateResult generate(const std::string& path, Files files, GenerateOptions options) {
    return guarded([&] {
        const json o = to_json(options);
        check_keys(o, {"methods", "slots", "force", "templates"}, "generate");
        JsFiles js(files);
        const json force = option(o, "force");
        const rigg::GenerateResult r =
            rigg::generate(path, catalogue(o, js.files()), js.files(),
                           rigg::GenerateOptions{.methods = names(o, "methods"), .slots = names(o, "slots"),
                                                 .force = force.is_boolean() && force.get<bool>()});
        js.write_back();
        return GenerateResult(to_val(r.to_json()));
    });
}
GenerateResult generate_only(const std::string& path, Files files) {
    return generate(path, files, GenerateOptions(val::undefined()));
}

/// The JSONC editor (rigg::jsonc::Document): edits keep comments and layout.
class Document {
public:
    static Document make(const std::string& text, const std::string& source) {
        return guarded([&] { return Document(rigg::jsonc::Document(text, source)); });
    }
    static Document make_only(const std::string& text) { return make(text, "text"); }

    std::string text() const { return doc_.text(); }
    Value value() const { return Value(to_val(doc_.value())); }
    bool contains(const std::string& pointer) const {
        return guarded([&] { return doc_.contains(pointer); });
    }
    OptionalValue get(const std::string& pointer) const {
        return guarded([&] {
            const auto v = doc_.get(pointer);
            return OptionalValue(v ? to_val(*v) : val::undefined());
        });
    }
    Keys keys(const std::string& pointer) const {
        return guarded([&] { return Keys(to_val(doc_.keys(pointer))); });
    }
    Position position(const std::string& pointer) const {
        return guarded([&] {
            const auto p = doc_.position(pointer);
            return Position(p ? to_val(json{{"line", p->first}, {"column", p->second}}) : val::undefined());
        });
    }
    void set(const std::string& pointer, Value value, const std::string& comment) {
        guarded([&] { doc_.set_ordered(pointer, to_json<ordered_json>(value), comment); });
    }
    void set_only(const std::string& pointer, Value value) { set(pointer, value, ""); }
    void insert(const std::string& pointer, Value value) {
        guarded([&] { doc_.insert(pointer, to_json(value)); });
    }
    void remove(const std::string& pointer) {
        guarded([&] { doc_.remove(pointer); });
    }

private:
    explicit Document(rigg::jsonc::Document doc) : doc_(std::move(doc)) {}
    rigg::jsonc::Document doc_;
};

} // namespace

EMSCRIPTEN_BINDINGS(rigg) {
    using namespace emscripten;
    register_type<Files>("Record<string, string | Uint8Array>");
    register_type<CatalogueOptions>("{ files?: Record<string, string | Uint8Array>; templates?: string[] } | undefined");
    register_type<AdoptOptions>("{ templates?: string[] } | undefined");
    register_type<CreateOptions>("{ name?: string; overwrite?: boolean; templates?: string[] } | undefined");
    register_type<CheckOptions>("{ run?: boolean; flukt?: boolean; templates?: string[] } | undefined");
    register_type<ImportOptions>(
        "{ slot: string; inputs?: string[] | string; factor?: string; id?: string; column?: string; "
        "input_column?: string; unit?: string; input_unit?: string | Record<string, string>; negate?: string[] | string; "
        "reference_area?: number | string; reference_length?: number | string; reference_span?: number | string; "
        "reference_chord?: number | string; per?: \"L/V\" | \"L/(2V)\"; "
        "origin?: number | string; forward?: boolean; out_of_range?: \"clamp\" | \"linear\" | \"error\"; "
        "place?: \"automatic\" | \"inline\" | \"file\"; overwrite?: boolean; fill?: boolean; phase?: string; "
        "profile?: string; mode?: string; templates?: string[] }");
    register_type<FillOptions>("{ phase?: string; profile?: string; mode?: string; templates?: string[] } | undefined");
    register_type<TemplateList>("{ name: string; version: number; title: string; origin: string }[]");
    // A slot of a template, of a list or of a list's kind.
    const std::string slot =
        "{ name: string; title: string; description: string; unit: string; inputs: string[]; at: string; "
        "required: boolean; kind: string; default: unknown; any_inputs?: boolean; terms?: \"force\" | \"moment\"; "
        "length?: string }";
    static const std::string template_type =
        "{ name: string; version: number; title: string; description: string; origin: string; vehicle: string; "
        "scenarios: { name: string; file: string; description: string }[]; "
        "slots: " + slot + "[]; term_inputs: string[]; includes: string[]; "
        "lists: { name: string; member: string; title: string; description: string; at: string; "
        "where: Record<string, unknown>; kind_key: string; default_kind: string; slots: " + slot + "[]; "
        "kinds: { name: string; title: string; slots: " + slot + "[]; "
        "options: { name: string; title: string; default: string; choices: string[] }[] }[] }[]; "
        "members?: { list: string; name: string; kind: string }[]; "
        "factors: { name: string; title: string; unit: string; rate_length?: string }[]; unbounded_inputs: string[]; "
        "methods: { name: string; title: string; description: string; "
        "fills: { slot: string; output: string; phase?: string }[]; parameters: Record<string, string> }[]; "
        "example_inputs: boolean; warnings: { name: string; title: string; limits: Record<string, number | string> }[]; "
        "rules: { at: string; kind: string; value?: unknown; why?: string }[] }";
    register_type<TemplateInfo>(template_type.c_str());
    register_type<Paths>("string[]");
    register_type<CheckReport>("Record<string, any>");
    register_type<ImportResult>(
        "{ id: string; file: string; points: number; input: string; input_min: number; input_max: number; "
        "inputs: { input: string; min: number; max: number }[]; term?: string; "
        "conversions: string[]; filled: { places: string[]; changes: string[] } }");
    register_type<SoundingOptions>(
        "{ id?: string; columns?: Record<string, string>; units?: Record<string, string>; geopotential?: boolean; "
        "place?: \"automatic\" | \"inline\" | \"file\"; overwrite?: boolean } | undefined");
    register_type<SoundingResult>(
        "{ id: string; points: number; bottom: number; top: number; wind: boolean; air: boolean; "
        "columns: Record<string, string>; variables: string[]; files: string[]; conversions: string[]; "
        "changes: string[]; notes: string[] }");
    register_type<PlatesOptions>("{ model?: string; unit?: string; origin?: [number, number, number] } | undefined");
    register_type<PlatesResult>(
        "{ model: string; plates: number; area: number; columns: Record<string, string>; conversions: string[]; "
        "notes: string[] }");
    register_type<FillResult>("{ places: string[]; changes: string[] }");
    register_type<AddOptions>("{ kind?: string; choices?: Record<string, string>; templates?: string[] } | undefined");
    register_type<MemberResult>("{ list: string; name: string; kind: string; places: string[]; slots: string[] }");
    register_type<UpdateResult>("{ from: number; to: number; changes: string[] }");
    register_type<ExampleOptions>("{ overwrite?: boolean; templates?: string[] } | undefined");
    register_type<GenerateOptions>("{ methods?: string[]; slots?: string[]; force?: boolean; templates?: string[] } | undefined");
    register_type<GenerateResult>(
        "{ methods: string[]; variables: string[]; files: string[]; filled: string[]; changes: string[]; left: string[] }");
    register_type<InputsReport>("Record<string, any>");
    register_type<Value>("any");
    register_type<OptionalValue>("any");
    register_type<Position>("{ line: number; column: number } | undefined");
    register_type<Keys>("string[]");

    constant("version", std::string(rigg::version()));
    constant("fluktVersion", std::string(flukt::version()));

    function("templates", &templates);
    function("templates", &templates_only);
    function("template", &template_info);
    function("template", &template_only);
    function("create", &create);
    function("create", &create_only);
    function("check", &check);
    function("check", &check_only);
    function("adopt", &adopt);
    function("adopt", &adopt_only);
    function("update", &update);
    function("update", &update_only);
    function("importTable", &import_table);
    function("importSounding", &import_sounding);
    function("importSounding", &import_sounding_only);
    function("importPlates", &import_plates);
    function("importPlates", &import_plates_only);
    function("fill", &fill);
    function("fill", &fill_only);
    function("unfill", &unfill);
    function("add", &add_member);
    function("add", &add_member_only);
    function("remove", &remove_member);
    function("remove", &remove_member_only);
    function("inputs", &inputs);
    function("inputs", &inputs_only);
    function("exampleInputs", &example_inputs);
    function("exampleInputs", &example_inputs_only);
    function("generate", &generate);
    function("generate", &generate_only);

    class_<Document>("Document")
        .constructor(&Document::make)
        .constructor(&Document::make_only)
        .property("text", &Document::text)
        .property("value", &Document::value)
        .function("contains", &Document::contains)
        .function("get", &Document::get)
        .function("keys", &Document::keys)
        .function("position", &Document::position)
        .function("set", &Document::set)
        .function("set", &Document::set_only)
        .function("insert", &Document::insert)
        .function("remove", &Document::remove);
}
