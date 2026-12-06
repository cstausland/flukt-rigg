#include <rigg/error.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>
#include <rigg/templates.hpp>

#include "builtin_templates.hpp"
#include "internal.hpp"

#include <flukt/core/error.hpp>

#include <algorithm>
#include <cstdlib>

namespace rigg {

namespace {

constexpr const char* template_file = "template.jsonc";

[[noreturn]] void fail(const std::string& origin, const std::string& where, const std::string& message) {
    throw Error(origin + "/" + template_file + ": " + (where.empty() ? "" : where + ": ") + message);
}

bool lower_name(std::string_view s) {
    if (s.empty() || s[0] < 'a' || s[0] > 'z') {
        return false;
    }
    return std::all_of(s.begin(), s.end(),
                       [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

/// "rocket.passive_axisymmetric": two or more lower-case names joined by dots.
bool valid_template_name(std::string_view name) {
    std::size_t parts = 0;
    std::size_t start = 0;
    while (true) {
        const std::size_t dot = name.find('.', start);
        if (!lower_name(name.substr(start, dot == std::string_view::npos ? std::string_view::npos : dot - start))) {
            return false;
        }
        ++parts;
        if (dot == std::string_view::npos) {
            break;
        }
        start = dot + 1;
    }
    return parts >= 2;
}

std::string text(const json& object, const std::string& key, const std::string& where, bool required) {
    if (!object.contains(key)) {
        if (required) {
            throw flukt::ConfigError(where, "\"" + key + "\" is required");
        }
        return {};
    }
    const json& value = object.at(key);
    if (!value.is_string()) {
        throw flukt::ConfigError(flukt::join_path(where, key), "expected text, found " + flukt::describe_type(value));
    }
    return value.get<std::string>();
}

void check_pointer(const std::string& pointer, const std::string& where) {
    try {
        (void)jsonc::split_pointer(pointer);
    } catch (const Error& e) {
        throw flukt::ConfigError(where, e.what());
    }
    if (pointer.empty()) {
        throw flukt::ConfigError(where, "expected a JSON pointer to a place in the vehicle file, such as \"/setup/vehicle/mass\"");
    }
}

Slot read_slot(const std::string& name, const json& s, const std::string& where) {
    if (!lower_name(name)) {
        throw flukt::ConfigError(where, "a slot's name is lower case: letters, digits and '_', starting with a letter");
    }
    if (!s.is_object()) {
        throw flukt::ConfigError(where, "expected an object, found " + flukt::describe_type(s));
    }
    flukt::check_keys(s, {"title", "description", "unit", "inputs", "inputs_from", "terms", "length", "at", "required",
                          "kind", "default"},
                      where);
    Slot slot;
    slot.name = name;
    slot.title = text(s, "title", where, true);
    slot.description = text(s, "description", where, false);
    if (s.contains("unit")) {
        slot.unit = text(s, "unit", where, true);
    }
    if (s.contains("inputs") && s.contains("inputs_from")) {
        throw flukt::ConfigError(where, "give \"inputs\" (all of them, in order) or \"inputs_from\" (any of them), not both");
    }
    for (const char* key : {"inputs", "inputs_from"}) {
        if (!s.contains(key)) {
            continue;
        }
        const json& inputs = s.at(key);
        if (!inputs.is_array() || !std::all_of(inputs.begin(), inputs.end(), [](const json& v) { return v.is_string(); })) {
            throw flukt::ConfigError(flukt::join_path(where, key), "expected a list of variable names, such as [\"aero.mach\"]");
        }
        slot.inputs = inputs.get<std::vector<std::string>>();
        slot.any_inputs = std::string(key) == "inputs_from";
        if (slot.any_inputs && slot.inputs.empty()) {
            throw flukt::ConfigError(flukt::join_path(where, key), "expected the variables its tables may be over");
        }
    }
    if (s.contains("terms")) {
        slot.terms = text(s, "terms", where, true);
        if (slot.terms != "force" && slot.terms != "moment") {
            throw flukt::ConfigError(flukt::join_path(where, "terms"),
                                     "a sum of terms adds up \"force\" or \"moment\" coefficients, not \"" + slot.terms + "\"");
        }
        if (!slot.any_inputs) {
            throw flukt::ConfigError(where, "a sum of terms needs \"inputs_from\": the variables its terms' tables may be over");
        }
        if (s.contains("kind") || s.contains("default") || slot.unit != "1") {
            throw flukt::ConfigError(where, "a sum of terms is a coefficient, of unit 1, without \"kind\" or \"default\"");
        }
    }
    slot.length = text(s, "length", where, false);
    if (!slot.length.empty() && slot.terms != "moment") {
        throw flukt::ConfigError(flukt::join_path(where, "length"), "only a sum of moment terms has a reference length");
    }
    slot.at = s.contains("at") ? text(s, "at", where, true) : "/setup/variables/" + name;
    check_pointer(slot.at, flukt::join_path(where, "at"));
    if (s.contains("required")) {
        if (!s.at("required").is_boolean()) {
            throw flukt::ConfigError(flukt::join_path(where, "required"), "expected true or false");
        }
        slot.required = s.at("required").get<bool>();
    }
    if (s.contains("kind")) {
        const auto kind = slot_kind(text(s, "kind", where, true));
        if (!kind) {
            throw flukt::ConfigError(flukt::join_path(where, "kind"),
                                     "expected one of \"quantity\", \"force_coefficient\", \"moment_coefficient\", "
                                     "\"damping_coefficient\", \"rate_force_coefficient\" and \"position\"");
        }
        slot.kind = *kind;
    }
    slot.default_fill = text(s, "default", where, false);
    if (slot.kind == SlotKind::position && slot.unit != "m") {
        throw flukt::ConfigError(flukt::join_path(where, "unit"), "a position is in metres: \"unit\": \"m\"");
    }
    return slot;
}

Rule read_rule(const json& r, const std::string& where) {
    if (!r.is_object()) {
        throw flukt::ConfigError(where, "expected an object, found " + flukt::describe_type(r));
    }
    flukt::check_keys(r, {"at", "exists", "equals", "one_of", "type", "why"}, where);
    Rule rule;
    rule.at = text(r, "at", where, true);
    check_pointer(rule.at, flukt::join_path(where, "at"));
    rule.why = text(r, "why", where, false);
    const int conditions = static_cast<int>(r.contains("exists")) + static_cast<int>(r.contains("equals")) +
                           static_cast<int>(r.contains("one_of")) + static_cast<int>(r.contains("type"));
    if (conditions != 1) {
        throw flukt::ConfigError(where, "a rule gives exactly one of \"exists\", \"equals\", \"one_of\" and \"type\"");
    }
    if (r.contains("exists")) {
        if (!r.at("exists").is_boolean()) {
            throw flukt::ConfigError(flukt::join_path(where, "exists"), "expected true or false");
        }
        rule.kind = r.at("exists").get<bool>() ? Rule::Kind::exists : Rule::Kind::absent;
    } else if (r.contains("equals")) {
        rule.kind = Rule::Kind::equals;
        rule.value = r.at("equals");
    } else if (r.contains("one_of")) {
        rule.kind = Rule::Kind::one_of;
        rule.value = r.at("one_of");
        if (!rule.value.is_array() || rule.value.empty()) {
            throw flukt::ConfigError(flukt::join_path(where, "one_of"), "expected a list of the values allowed");
        }
    } else {
        rule.kind = Rule::Kind::type;
        rule.value = r.at("type");
        static const std::vector<std::string> types{"number", "string", "boolean", "object", "array"};
        if (!rule.value.is_string() ||
            std::find(types.begin(), types.end(), rule.value.get<std::string>()) == types.end()) {
            throw flukt::ConfigError(flukt::join_path(where, "type"),
                                     "expected one of \"number\", \"string\", \"boolean\", \"object\" and \"array\"");
        }
    }
    return rule;
}

UpdateEdit read_edit(const json& e, const nlohmann::ordered_json& ordered, const std::string& where) {
    if (!e.is_object()) {
        throw flukt::ConfigError(where, "expected an object, found " + flukt::describe_type(e));
    }
    flukt::check_keys(e, {"at", "set", "replace", "with", "optional", "comment"}, where);
    UpdateEdit edit;
    edit.at = text(e, "at", where, true);
    check_pointer(edit.at, flukt::join_path(where, "at"));
    if (e.contains("set") == e.contains("replace")) {
        throw flukt::ConfigError(where, "an edit gives \"set\", or \"replace\" with \"with\"");
    }
    if (e.contains("set")) {
        edit.kind = UpdateEdit::Kind::set;
        edit.value = e.at("set");
        edit.ordered = ordered.at("set");
        if (e.contains("with") || e.contains("optional")) {
            throw flukt::ConfigError(where, "\"with\" and \"optional\" go with \"replace\"");
        }
    } else {
        edit.kind = UpdateEdit::Kind::replace;
        edit.value = e.at("replace");
        if (!e.contains("with")) {
            throw flukt::ConfigError(where, "\"replace\" needs \"with\", the new value");
        }
        edit.with = e.at("with");
        if (e.contains("comment")) {
            throw flukt::ConfigError(flukt::join_path(where, "comment"), "a comment goes with \"set\"");
        }
    }
    if (e.contains("optional")) {
        if (!e.at("optional").is_boolean()) {
            throw flukt::ConfigError(flukt::join_path(where, "optional"), "expected true or false");
        }
        edit.optional = e.at("optional").get<bool>();
    }
    edit.comment = text(e, "comment", where, false);
    return edit;
}

std::string rule_kind_name(Rule::Kind kind) {
    switch (kind) {
    case Rule::Kind::exists: return "exists";
    case Rule::Kind::absent: return "absent";
    case Rule::Kind::equals: return "equals";
    case Rule::Kind::one_of: return "one_of";
    case Rule::Kind::type: return "type";
    }
    return {};
}

/// Groups the files of a folder of templates by the template folder they are in.
std::map<std::string, std::map<std::string, std::string>> group_by_folder(
    const std::vector<std::pair<std::string, std::string>>& files) {
    std::map<std::string, std::map<std::string, std::string>> out;
    for (const auto& [path, content] : files) {
        const std::size_t slash = path.find('/');
        if (slash == std::string::npos) {
            continue;
        }
        out[path.substr(0, slash)][path.substr(slash + 1)] = content;
    }
    return out;
}

} // namespace

std::string slot_kind_name(SlotKind kind) {
    switch (kind) {
    case SlotKind::quantity: return "quantity";
    case SlotKind::force_coefficient: return "force_coefficient";
    case SlotKind::moment_coefficient: return "moment_coefficient";
    case SlotKind::damping_coefficient: return "damping_coefficient";
    case SlotKind::position: return "position";
    case SlotKind::rate_force_coefficient: return "rate_force_coefficient";
    }
    return {};
}

std::optional<SlotKind> slot_kind(std::string_view name) {
    for (const SlotKind k : {SlotKind::quantity, SlotKind::force_coefficient, SlotKind::moment_coefficient,
                             SlotKind::damping_coefficient, SlotKind::position, SlotKind::rate_force_coefficient}) {
        if (slot_kind_name(k) == name) {
            return k;
        }
    }
    return std::nullopt;
}

const Slot* Template::find_slot(std::string_view slot) const {
    for (const Slot& s : slots) {
        if (s.name == slot) {
            return &s;
        }
    }
    return nullptr;
}

const Factor* Template::find_factor(std::string_view factor) const {
    for (const Factor& f : factors) {
        if (f.name == factor) {
            return &f;
        }
    }
    return nullptr;
}

const TemplateMethod* Template::find_method(std::string_view method) const {
    for (const TemplateMethod& m : methods) {
        if (m.name == method) {
            return &m;
        }
    }
    return nullptr;
}

json Template::describe() const {
    json out = {{"name", name}, {"version", version}, {"title", title}, {"description", description},
                {"origin", origin}, {"vehicle", vehicle}};
    out["scenarios"] = json::array();
    for (const StartingScenario& s : scenarios) {
        out["scenarios"].push_back({{"name", s.name}, {"file", s.file}, {"description", s.description}});
    }
    out["slots"] = json::array();
    for (const Slot& s : slots) {
        json slot = {{"name", s.name}, {"title", s.title}, {"description", s.description},
                     {"unit", s.unit}, {"inputs", s.inputs}, {"at", s.at}, {"required", s.required},
                     {"kind", slot_kind_name(s.kind)}, {"default", s.default_fill}};
        if (s.any_inputs) {
            slot["any_inputs"] = true;
        }
        if (!s.terms.empty()) {
            slot["terms"] = s.terms;
            if (!s.length.empty()) {
                slot["length"] = s.length;
            }
        }
        out["slots"].push_back(slot);
    }
    out["factors"] = json::array();
    for (const Factor& f : factors) {
        json factor = {{"name", f.name}, {"title", f.title}, {"unit", f.unit}};
        if (!f.rate_length.empty()) {
            factor["rate_length"] = f.rate_length;
        }
        out["factors"].push_back(factor);
    }
    out["unbounded_inputs"] = unbounded_inputs;
    out["methods"] = json::array();
    for (const TemplateMethod& m : methods) {
        json method = {{"name", m.name}, {"title", m.title}, {"description", m.description}, {"fills", json::array()},
                       {"parameters", json::object()}};
        for (const MethodFill& f : m.fills) {
            json fill = {{"slot", f.slot}, {"output", f.output}};
            if (!f.phase.empty()) {
                fill["phase"] = f.phase;
            }
            method["fills"].push_back(fill);
        }
        for (const auto& [parameter, output] : m.parameters) {
            method["parameters"][parameter] = output;
        }
        out["methods"].push_back(method);
    }
    out["example_inputs"] = !example_inputs.is_null();
    out["warnings"] = json::array();
    for (const TemplateWarning& w : warnings) {
        const detail::BuiltinWarning* builtin = detail::find_builtin_warning(w.name);
        out["warnings"].push_back(
            {{"name", w.name}, {"title", builtin != nullptr ? builtin->title : ""}, {"limits", w.settings}});
    }
    out["rules"] = json::array();
    for (const Rule& r : rules) {
        json rule = {{"at", r.at}, {"kind", rule_kind_name(r.kind)}};
        if (r.kind == Rule::Kind::equals || r.kind == Rule::Kind::one_of || r.kind == Rule::Kind::type) {
            rule["value"] = r.value;
        }
        if (!r.why.empty()) {
            rule["why"] = r.why;
        }
        out["rules"].push_back(rule);
    }
    return out;
}

namespace {

/// A method of the template: one of Rigg's built-in methods, and where its outputs go.
TemplateMethod read_method(const std::string& name, const json& m, const std::string& where, const Template& t,
                           const jsonc::Document& source) {
    const detail::BuiltinMethod* builtin = detail::find_builtin_method(name);
    if (builtin == nullptr) {
        std::vector<std::string> names;
        for (const detail::BuiltinMethod& b : detail::builtin_methods()) {
            names.push_back(b.name);
        }
        const std::string close = flukt::closest_match(name, names);
        throw flukt::ConfigError(where, "Rigg has no method \"" + name + "\"" +
                                            (close.empty() ? "" : "; did you mean \"" + close + "\"?") +
                                            " Its methods are " + detail::join(names));
    }
    if (!m.is_object()) {
        throw flukt::ConfigError(where, "expected an object, found " + flukt::describe_type(m));
    }
    flukt::check_keys(m, {"title", "description", "fills", "phases", "parameters"}, where);
    TemplateMethod out;
    out.name = name;
    out.title = text(m, "title", where, false);
    if (out.title.empty()) {
        out.title = builtin->title;
    }
    out.description = text(m, "description", where, false);
    const auto output_of = [&](const json& value, const std::string& at) -> const detail::MethodOutput& {
        if (!value.is_string()) {
            throw flukt::ConfigError(at, "expected the name of one of the method's outputs");
        }
        const detail::MethodOutput* o = builtin->find_output(value.get<std::string>());
        if (o == nullptr) {
            std::vector<std::string> names;
            for (const detail::MethodOutput& known : builtin->outputs) {
                names.push_back(known.name);
            }
            throw flukt::ConfigError(at, "the method " + name + " has no output \"" + value.get<std::string>() +
                                             "\"; its outputs are " + detail::join(names));
        }
        return *o;
    };
    const std::string pointer = "/methods/" + jsonc::escape_token(name);
    const auto read_fills = [&](const json& fills, const std::string& at, const std::string& phase, const std::string& in) {
        if (!fills.is_object()) {
            throw flukt::ConfigError(at, "expected an object of the outputs that fill the slots, by slot");
        }
        // In the template's own order.
        for (const std::string& slot_name : source.keys(in)) {
            const json& value = fills.at(slot_name);
            const std::string place = flukt::join_path(at, slot_name);
            const Slot* slot = t.find_slot(slot_name);
            if (slot == nullptr) {
                throw flukt::ConfigError(place, "the template has no slot \"" + slot_name + "\"");
            }
            const detail::MethodOutput& o = output_of(value, place);
            const bool fits = o.kind == detail::MethodOutput::Kind::number
                                  ? slot->inputs.empty()
                                  : !slot->inputs.empty() &&
                                        (o.kind == detail::MethodOutput::Kind::expression || slot->inputs == std::vector<std::string>{o.input});
            if (!fits) {
                throw flukt::ConfigError(place, "the output " + o.name + " cannot fill the slot " + slot_name +
                                                    (slot->inputs.empty() ? ", which takes a single value"
                                                                          : ", which is over " + detail::join(slot->inputs)));
            }
            out.fills.push_back({slot_name, o.name, phase});
        }
    };
    if (m.contains("fills")) {
        read_fills(m.at("fills"), flukt::join_path(where, "fills"), "", pointer + "/fills");
    }
    if (m.contains("phases")) {
        const json& phases = m.at("phases");
        const std::string at = flukt::join_path(where, "phases");
        if (!phases.is_object()) {
            throw flukt::ConfigError(at, "expected an object of the phases' own fillings, by phase");
        }
        for (const std::string& phase : source.keys(pointer + "/phases")) {
            read_fills(phases.at(phase), flukt::join_path(at, phase), phase, pointer + "/phases/" + jsonc::escape_token(phase));
        }
    }
    if (m.contains("parameters")) {
        const json& parameters = m.at("parameters");
        const std::string at = flukt::join_path(where, "parameters");
        if (!parameters.is_object()) {
            throw flukt::ConfigError(at, "expected an object of the outputs that set the parameters' defaults, by parameter");
        }
        for (const std::string& parameter : source.keys(pointer + "/parameters")) {
            const json& value = parameters.at(parameter);
            const std::string place = flukt::join_path(at, parameter);
            if (output_of(value, place).kind != detail::MethodOutput::Kind::number) {
                throw flukt::ConfigError(place, "a parameter's default is a single value, from a number of the method's");
            }
            out.parameters.emplace_back(parameter, value.get<std::string>());
        }
    }
    if (out.fills.empty()) {
        throw flukt::ConfigError(where, "the method fills no slot: give its \"fills\"");
    }
    return out;
}

} // namespace

Template read_template(const std::map<std::string, std::string>& files, const std::string& origin) {
    const auto found = files.find(template_file);
    if (found == files.end()) {
        throw Error(origin + ": there is no " + template_file);
    }
    const jsonc::Document source(found->second, origin + "/" + template_file);
    const json& doc = source.value();

    Template t;
    t.origin = origin;
    try {
        if (!doc.is_object()) {
            throw flukt::ConfigError("", "expected an object, found " + flukt::describe_type(doc));
        }
        flukt::check_keys(doc, {"format_version", "kind", "name", "version", "title", "description", "vehicle",
                                "scenarios", "slots", "factors", "unbounded_inputs", "rules", "updates", "methods",
                                "example_inputs", "warnings"},
                          "");
        if (doc.value("format_version", json()) != 1) {
            throw flukt::ConfigError("format_version", "a template needs \"format_version\": 1");
        }
        if (doc.value("kind", json()) != "rigg.template") {
            throw flukt::ConfigError("kind", "a template needs \"kind\": \"rigg.template\"");
        }
        t.name = text(doc, "name", "", true);
        if (!valid_template_name(t.name)) {
            throw flukt::ConfigError("name", "a template's name is a kind of vehicle and a level of detail, in "
                                             "lower case and joined by a dot, such as \"rocket.passive_axisymmetric\"");
        }
        if (!doc.contains("version") || !doc.at("version").is_number_integer() || doc.at("version").get<int>() < 1) {
            throw flukt::ConfigError("version", "expected the template's version, a whole number from 1");
        }
        t.version = doc.at("version").get<int>();
        t.title = text(doc, "title", "", true);
        t.description = text(doc, "description", "", false);

        t.vehicle = text(doc, "vehicle", "", true);
        if (files.find(t.vehicle) == files.end()) {
            throw flukt::ConfigError("vehicle", "the starting vehicle file '" + t.vehicle + "' is not in the template's folder");
        }
        if (doc.contains("scenarios")) {
            const json& scenarios = doc.at("scenarios");
            if (!scenarios.is_object()) {
                throw flukt::ConfigError("scenarios", "expected an object of starting scenarios by name");
            }
            for (const std::string& name : source.keys("/scenarios")) {
                const json& s = scenarios.at(name);
                const std::string where = flukt::join_path("scenarios", name);
                if (!s.is_object()) {
                    throw flukt::ConfigError(where, "expected an object, found " + flukt::describe_type(s));
                }
                flukt::check_keys(s, {"file", "description"}, where);
                StartingScenario scenario{name, text(s, "file", where, true), text(s, "description", where, false)};
                if (files.find(scenario.file) == files.end()) {
                    throw flukt::ConfigError(flukt::join_path(where, "file"),
                                             "the file '" + scenario.file + "' is not in the template's folder");
                }
                t.scenarios.push_back(std::move(scenario));
            }
        }
        if (!doc.contains("slots") || !doc.at("slots").is_object() || doc.at("slots").empty()) {
            throw flukt::ConfigError("slots", "expected an object of the slots the user fills in, by name");
        }
        // In the template's own order, which front ends show.
        for (const std::string& name : source.keys("/slots")) {
            t.slots.push_back(read_slot(name, doc.at("slots").at(name), flukt::join_path("slots", name)));
        }
        // A length a sum or a factor refers to is a slot of a single value.
        const auto check_length = [&](const std::string& length, const std::string& where) {
            const Slot* slot = t.find_slot(length);
            if (slot == nullptr || !slot->inputs.empty() || !slot->terms.empty()) {
                throw flukt::ConfigError(where, "expected the name of a slot that holds a single value, such as "
                                                "\"reference_span\"; not \"" + length + "\"");
            }
        };
        for (const Slot& slot : t.slots) {
            if (!slot.length.empty()) {
                check_length(slot.length, flukt::join_path(flukt::join_path("slots", slot.name), "length"));
            }
        }
        if (doc.contains("factors")) {
            const json& factors = doc.at("factors");
            if (!factors.is_object()) {
                throw flukt::ConfigError("factors", "expected an object of the factors the terms of sums may have, by name");
            }
            for (const std::string& name : source.keys("/factors")) {
                const std::string where = flukt::join_path("factors", name);
                const json& f = factors.at(name);
                if (!detail::is_name(name)) {
                    throw flukt::ConfigError(where, "a factor is a variable: letters, digits, '_' and '.'");
                }
                if (!f.is_object()) {
                    throw flukt::ConfigError(where, "expected an object, found " + flukt::describe_type(f));
                }
                flukt::check_keys(f, {"title", "unit", "rate_length"}, where);
                Factor factor;
                factor.name = name;
                factor.title = text(f, "title", where, true);
                if (f.contains("unit")) {
                    factor.unit = text(f, "unit", where, true);
                }
                factor.rate_length = text(f, "rate_length", where, false);
                if (!factor.rate_length.empty()) {
                    check_length(factor.rate_length, flukt::join_path(where, "rate_length"));
                    if (factor.unit != "1") {
                        throw flukt::ConfigError(flukt::join_path(where, "unit"), "a normalised rate is a pure number, of unit 1");
                    }
                }
                t.factors.push_back(std::move(factor));
            }
        }
        if (doc.contains("unbounded_inputs")) {
            const json& inputs = doc.at("unbounded_inputs");
            if (!inputs.is_array()) {
                throw flukt::ConfigError("unbounded_inputs", "expected a list of the inputs whose tables hold their last value "
                                                             "beyond their range by design");
            }
            for (std::size_t i = 0; i < inputs.size(); ++i) {
                if (!inputs[i].is_string() || !detail::is_name(inputs[i].get<std::string>())) {
                    throw flukt::ConfigError(flukt::index_path("unbounded_inputs", i), "expected the name of a variable");
                }
                t.unbounded_inputs.push_back(inputs[i].get<std::string>());
            }
        }
        if (doc.contains("rules")) {
            const json& rules = doc.at("rules");
            if (!rules.is_array()) {
                throw flukt::ConfigError("rules", "expected a list of rules");
            }
            for (std::size_t i = 0; i < rules.size(); ++i) {
                t.rules.push_back(read_rule(rules[i], flukt::index_path("rules", i)));
            }
        }
        if (doc.contains("updates")) {
            const json& updates = doc.at("updates");
            if (!updates.is_array()) {
                throw flukt::ConfigError("updates", "expected a list of updates, one for each version from 2");
            }
            for (std::size_t i = 0; i < updates.size(); ++i) {
                const std::string where = flukt::index_path("updates", i);
                const json& u = updates[i];
                if (!u.is_object()) {
                    throw flukt::ConfigError(where, "expected an object, found " + flukt::describe_type(u));
                }
                flukt::check_keys(u, {"to", "description", "edits"}, where);
                TemplateUpdate update;
                const int expected = static_cast<int>(i) + 2;
                if (!u.contains("to") || u.at("to") != expected) {
                    throw flukt::ConfigError(flukt::join_path(where, "to"),
                                             "expected the version it updates to, " + std::to_string(expected) +
                                                 ": the updates go from version 2 up, one for each version");
                }
                update.to = expected;
                update.description = text(u, "description", where, true);
                if (!u.contains("edits") || !u.at("edits").is_array()) {
                    throw flukt::ConfigError(flukt::join_path(where, "edits"), "expected a list of edits");
                }
                const json& edits = u.at("edits");
                // The same edits with their keys in order, for the text an update adds.
                const nlohmann::ordered_json ordered = nlohmann::ordered_json::parse(found->second, nullptr, true, true);
                for (std::size_t j = 0; j < edits.size(); ++j) {
                    update.edits.push_back(read_edit(edits[j], ordered.at("updates").at(i).at("edits").at(j),
                                                     flukt::index_path(flukt::join_path(where, "edits"), j)));
                }
                t.updates.push_back(std::move(update));
            }
            if (!t.updates.empty() && t.updates.back().to != t.version) {
                throw flukt::ConfigError("updates", "the updates must reach the template's version, " +
                                                        std::to_string(t.version));
            }
        }
        if (doc.contains("methods")) {
            const json& methods = doc.at("methods");
            if (!methods.is_object()) {
                throw flukt::ConfigError("methods", "expected an object of the methods the slots can be computed by, by name");
            }
            for (const std::string& name : source.keys("/methods")) {
                t.methods.push_back(read_method(name, methods.at(name), flukt::join_path("methods", name), t, source));
            }
        }
        if (doc.contains("example_inputs")) {
            const json& example = doc.at("example_inputs");
            if (!example.is_object()) {
                throw flukt::ConfigError("example_inputs", "expected {\"inputs\": {...}, \"files\": [...]}");
            }
            flukt::check_keys(example, {"inputs", "files"}, "example_inputs");
            if (!example.contains("inputs") || !example.at("inputs").is_object()) {
                throw flukt::ConfigError("example_inputs.inputs", "expected an object of inputs for the methods");
            }
            // In the template's own order, for the text rigg inputs --example writes.
            t.example_inputs = nlohmann::ordered_json::parse(found->second, nullptr, true, true).at("example_inputs").at("inputs");
            if (example.contains("files")) {
                const json& list = example.at("files");
                if (!list.is_array()) {
                    throw flukt::ConfigError("example_inputs.files", "expected a list of the files the inputs name");
                }
                for (std::size_t i = 0; i < list.size(); ++i) {
                    const std::string where = flukt::index_path("example_inputs.files", i);
                    if (!list[i].is_string() || files.find(list[i].get<std::string>()) == files.end()) {
                        throw flukt::ConfigError(where, "expected the path of a file in the template's folder");
                    }
                    t.example_files.push_back(list[i].get<std::string>());
                }
            }
        }
        if (doc.contains("warnings")) {
            const json& warnings = doc.at("warnings");
            if (!warnings.is_object()) {
                throw flukt::ConfigError("warnings", "expected an object of the warnings rigg check gives, by name");
            }
            std::vector<std::string> names;
            for (const detail::BuiltinWarning& b : detail::builtin_warnings()) {
                names.push_back(b.name);
            }
            for (const std::string& name : source.keys("/warnings")) {
                const std::string where = flukt::join_path("warnings", name);
                const detail::BuiltinWarning* builtin = detail::find_builtin_warning(name);
                if (builtin == nullptr) {
                    const std::string close = flukt::closest_match(name, names);
                    throw flukt::ConfigError(where, "Rigg has no warning \"" + name + "\"" +
                                                        (close.empty() ? "" : "; did you mean \"" + close + "\"?") +
                                                        " Its warnings are " + detail::join(names));
                }
                for (const std::string& slot : builtin->slots) {
                    if (t.find_slot(slot) == nullptr) {
                        throw flukt::ConfigError(where, "the warning " + name + " reads the slot " + slot +
                                                            ", which the template does not have");
                    }
                }
                const json& given = warnings.at(name);
                if (given == false) {
                    continue;
                }
                t.warnings.push_back({name, detail::warning_settings(*builtin, given, json::object(), where)});
            }
        }
    } catch (const flukt::ConfigError& e) {
        fail(origin, e.where(), e.message());
    }
    for (const auto& [path, content] : files) {
        if (path != template_file) {
            t.files.emplace(path, content);
        }
    }
    return t;
}

Catalogue Catalogue::built_in() {
    static const Catalogue catalogue = [] {
        std::vector<std::pair<std::string, std::string>> files;
        for (const detail::EmbeddedFile& f : detail::builtin_template_files()) {
            files.emplace_back(f.path, std::string(reinterpret_cast<const char*>(f.data), f.size));
        }
        Catalogue c;
        for (const auto& [folder, content] : group_by_folder(files)) {
            Template t = read_template(content, "built-in templates/" + folder);
            t.origin = "built in";
            c.add(std::move(t));
        }
        return c;
    }();
    return catalogue;
}

namespace {

/// The value of an environment variable, empty if it is not set.
std::string environment_variable(const char* name) {
#ifdef _WIN32
    char* value = nullptr;
    std::size_t size = 0;
    std::string out;
    if (_dupenv_s(&value, &size, name) == 0 && value != nullptr) {
        out = value;
    }
    std::free(value);
    return out;
#else
    const char* value = std::getenv(name);
    return value != nullptr ? std::string(value) : std::string();
#endif
}

} // namespace

Catalogue Catalogue::load(const std::vector<std::string>& folders, const Files& files, bool environment) {
    Catalogue c = built_in();
    std::vector<std::string> all;
    if (const std::string list = environment ? environment_variable("RIGG_TEMPLATES") : std::string(); !list.empty()) {
#ifdef _WIN32
        const char separator = ';';
#else
        const char separator = ':';
#endif
        std::size_t start = 0;
        while (start <= list.size()) {
            const std::size_t end = std::min(list.find(separator, start), list.size());
            if (end > start) {
                all.push_back(list.substr(start, end - start));
            }
            start = end + 1;
        }
    }
    all.insert(all.end(), folders.begin(), folders.end());
    for (const std::string& folder : all) {
        c.add_folder(folder, files);
    }
    return c;
}

void Catalogue::add_folder(const std::string& folder, const Files& files) {
    std::vector<std::pair<std::string, std::string>> contents;
    for (const std::string& path : files.list(folder)) {
        if (auto content = files.read(join_path(folder, path))) {
            contents.emplace_back(path, *std::move(content));
        }
    }
    for (const auto& [name, content] : group_by_folder(contents)) {
        if (content.find(template_file) == content.end()) {
            continue;
        }
        const std::string origin = join_path(folder, name);
        Template t = read_template(content, origin);
        if (t.name != name) {
            throw Error(origin + "/" + template_file + ": name: the template's folder must have its name, \"" +
                        t.name + "\"");
        }
        add(std::move(t));
    }
}

void Catalogue::add(Template t) {
    if (const Template* known = find(t.name)) {
        throw Error("two templates are named \"" + t.name + "\": " + known->origin + " and " + t.origin);
    }
    templates_.push_back(std::move(t));
    std::sort(templates_.begin(), templates_.end(), [](const Template& a, const Template& b) { return a.name < b.name; });
}

const Template* Catalogue::find(std::string_view name) const {
    for (const Template& t : templates_) {
        if (t.name == name) {
            return &t;
        }
    }
    return nullptr;
}

const Template& Catalogue::get(std::string_view name) const {
    if (const Template* t = find(name)) {
        return *t;
    }
    std::vector<std::string> names;
    std::vector<std::string> starting;
    for (const Template& t : templates_) {
        names.push_back(t.name);
        if (!name.empty() && t.name.compare(0, name.size(), name) == 0) {
            starting.push_back(t.name);
        }
    }
    // A misspelt name, or the start of only one.
    std::string close = flukt::closest_match(name, names);
    if (close.empty() && starting.size() == 1) {
        close = starting.front();
    }
    throw Error("there is no template \"" + std::string(name) + "\"" +
                (close.empty() ? "" : "; did you mean \"" + close + "\"?") + " (rigg templates lists them)");
}

} // namespace rigg
