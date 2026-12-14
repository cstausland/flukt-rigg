#include <rigg/error.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>
#include <rigg/templates.hpp>

#include "builtin_templates.hpp"
#include "internal.hpp"

#include <flukt/core/error.hpp>

#include <algorithm>
#include <cstdlib>
#include <iterator>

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

Slot read_slot(const std::string& name, const json& s, const std::string& where, const std::vector<std::string>& term_inputs) {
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
        if (slot.inputs.empty() && !term_inputs.empty()) {
            slot.inputs = term_inputs;
            slot.any_inputs = true;
        }
        if (!slot.any_inputs) {
            throw flukt::ConfigError(where, "a sum of terms needs \"inputs_from\", or the template's \"term_inputs\": "
                                            "the variables its terms' tables may be over");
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

/// The values a member of a list sets, by JSON pointer, in the template's order.
std::vector<std::pair<std::string, nlohmann::ordered_json>> read_places(const json& places, const nlohmann::ordered_json& ordered,
                                                                       const std::string& where) {
    if (!places.is_object()) {
        throw flukt::ConfigError(where, "expected an object of values by JSON pointer, \"{name}\" standing for the member's name");
    }
    std::vector<std::pair<std::string, nlohmann::ordered_json>> out;
    for (auto it = ordered.begin(); it != ordered.end(); ++it) {
        check_pointer(it.key(), flukt::join_path(where, it.key()));
        out.emplace_back(it.key(), it.value());
    }
    return out;
}

/// The slots of a list or of one of its kinds: by default the variable of the member's name and
/// the slot's, "{name}_stiffness".
std::vector<Slot> read_list_slots(const json& slots, const std::string& where, const std::vector<std::string>& order) {
    if (!slots.is_object()) {
        throw flukt::ConfigError(where, "expected an object of the slots of each member, by name");
    }
    std::vector<Slot> out;
    for (const std::string& name : order) {
        const std::string at = flukt::join_path(where, name);
        Slot slot = read_slot(name, slots.at(name), at, {});
        if (!slot.terms.empty()) {
            throw flukt::ConfigError(at, "a list's slots are not sums of terms");
        }
        if (!slots.at(name).contains("at")) {
            slot.at = "/setup/variables/{name}_" + name;
        }
        out.push_back(std::move(slot));
    }
    return out;
}

/// The phases a member of a list brings to the profiles.
ListPhases read_list_phases(const json& p, const nlohmann::ordered_json& ordered, const std::string& where) {
    if (!p.is_object()) {
        throw flukt::ConfigError(where, "expected an object: {\"profiles\": [...], \"before\": ..., \"add\": [phases]}");
    }
    flukt::check_keys(p, {"profiles", "before", "add"}, where);
    ListPhases out;
    if (!p.contains("profiles") || !p.at("profiles").is_array() || p.at("profiles").empty() ||
        !std::all_of(p.at("profiles").begin(), p.at("profiles").end(), [](const json& v) { return v.is_string(); })) {
        throw flukt::ConfigError(flukt::join_path(where, "profiles"), "expected the names of the profiles that get the phases");
    }
    out.profiles = p.at("profiles").get<std::vector<std::string>>();
    out.before = text(p, "before", where, false);
    if (!p.contains("add") || !p.at("add").is_array() || p.at("add").empty()) {
        throw flukt::ConfigError(flukt::join_path(where, "add"), "expected the phases, in order, each with its \"name\"");
    }
    std::vector<std::string> names;
    for (std::size_t i = 0; i < p.at("add").size(); ++i) {
        const json& phase = p.at("add")[i];
        const std::string at = flukt::index_path(flukt::join_path(where, "add"), i);
        if (!phase.is_object() || !phase.contains("name") || !phase.at("name").is_string() ||
            phase.at("name").get<std::string>().find("{name}") == std::string::npos) {
            throw flukt::ConfigError(at, "expected a phase whose \"name\" has \"{name}\" in it, such as \"{name}_burn\"");
        }
        if (std::find(names.begin(), names.end(), phase.at("name").get<std::string>()) != names.end()) {
            throw flukt::ConfigError(flukt::join_path(at, "name"), "another of the phases has this name");
        }
        names.push_back(phase.at("name").get<std::string>());
        out.add.push_back(ordered.at("add")[i]);
    }
    return out;
}

std::vector<Rule> read_rules(const json& rules, const std::string& where) {
    if (!rules.is_array()) {
        throw flukt::ConfigError(where, "expected a list of rules");
    }
    std::vector<Rule> out;
    for (std::size_t i = 0; i < rules.size(); ++i) {
        out.push_back(read_rule(rules[i], flukt::index_path(where, i)));
    }
    return out;
}

TemplateList read_list(const std::string& name, const json& l, const nlohmann::ordered_json& ordered, const std::string& where,
                       const jsonc::Document& source, const std::string& pointer) {
    if (!lower_name(name)) {
        throw flukt::ConfigError(where, "a list's name is lower case: letters, digits and '_', starting with a letter");
    }
    if (!l.is_object()) {
        throw flukt::ConfigError(where, "expected an object, found " + flukt::describe_type(l));
    }
    flukt::check_keys(l, {"member", "title", "description", "at", "key", "where", "kind_key", "default_kind", "slots", "rules",
                          "kinds", "sums"},
                      where);
    TemplateList list;
    list.name = name;
    list.member = text(l, "member", where, true);
    if (!lower_name(list.member)) {
        throw flukt::ConfigError(flukt::join_path(where, "member"), "what a member is called, in lower case, such as \"contact\"");
    }
    list.title = text(l, "title", where, true);
    list.description = text(l, "description", where, false);
    list.at = text(l, "at", where, true);
    check_pointer(list.at, flukt::join_path(where, "at"));
    if (l.contains("key")) {
        list.key = text(l, "key", where, true);
        const std::size_t mark = list.key.find("{name}");
        if (mark == std::string::npos || list.key.find("{name}", mark + 1) != std::string::npos ||
            !std::all_of(list.key.begin(), list.key.end(), [](char c) {
                return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '{' || c == '}';
            })) {
            throw flukt::ConfigError(flukt::join_path(where, "key"), "a member's key, with \"{name}\" once for its name, such as "
                                                                    "\"{name}_engine\"");
        }
    }
    list.where = l.value("where", json::object());
    if (!list.where.is_object()) {
        throw flukt::ConfigError(flukt::join_path(where, "where"), "expected an object of the values each member has, such as "
                                                                  "{\"type\": \"landing_gear\"}");
    }
    list.kind_key = text(l, "kind_key", where, false);
    list.default_kind = text(l, "default_kind", where, false);
    if (l.contains("slots")) {
        list.slots = read_list_slots(l.at("slots"), flukt::join_path(where, "slots"), source.keys(pointer + "/slots"));
    }
    if (l.contains("rules")) {
        list.rules = read_rules(l.at("rules"), flukt::join_path(where, "rules"));
    }
    if (l.contains("sums")) {
        const std::string sums_at = flukt::join_path(where, "sums");
        if (!l.at("sums").is_object()) {
            throw flukt::ConfigError(sums_at, "expected an object of the variables each member adds a term to, by name");
        }
        for (const std::string& sum_name : source.keys(pointer + "/sums")) {
            const std::string at = flukt::join_path(sums_at, sum_name);
            const json& s = l.at("sums").at(sum_name);
            if (!lower_name(sum_name) || !s.is_object()) {
                throw flukt::ConfigError(at, "expected a sum, with a lower-case name: {\"title\": ..., \"term\": \"{name}_x * {name}_x\"}");
            }
            flukt::check_keys(s, {"title", "description", "term", "at"}, at);
            ListSum sum;
            sum.name = sum_name;
            sum.title = text(s, "title", at, true);
            sum.description = text(s, "description", at, false);
            sum.term = text(s, "term", at, true);
            if (sum.term.find("{name}") == std::string::npos || detail::sum_terms(sum.term).size() != 1) {
                throw flukt::ConfigError(flukt::join_path(at, "term"), "a member's term, with \"{name}\" in it and no '+' outside "
                                                                      "brackets, such as \"{name}_x * {name}_x\"");
            }
            sum.at = s.contains("at") ? text(s, "at", at, true) : "/setup/variables/" + sum_name;
            check_pointer(sum.at, flukt::join_path(at, "at"));
            list.sums.push_back(std::move(sum));
        }
    }
    if (!l.contains("kinds") || !l.at("kinds").is_object() || l.at("kinds").empty()) {
        throw flukt::ConfigError(flukt::join_path(where, "kinds"), "expected an object of the kinds of member, by name, each with "
                                                                  "what rigg add writes for one");
    }
    for (const std::string& kind_name : source.keys(pointer + "/kinds")) {
        const std::string at = flukt::join_path(flukt::join_path(where, "kinds"), kind_name);
        const std::string kind_pointer = pointer + "/kinds/" + jsonc::escape_token(kind_name);
        const json& k = l.at("kinds").at(kind_name);
        if (!lower_name(kind_name)) {
            throw flukt::ConfigError(at, "a kind's name is lower case: letters, digits and '_', starting with a letter");
        }
        if (!k.is_object()) {
            throw flukt::ConfigError(at, "expected an object, found " + flukt::describe_type(k));
        }
        flukt::check_keys(k, {"title", "slots", "rules", "add", "options", "phases"}, at);
        ListKind kind;
        kind.name = kind_name;
        kind.title = text(k, "title", at, true);
        if (k.contains("slots")) {
            kind.slots = read_list_slots(k.at("slots"), flukt::join_path(at, "slots"), source.keys(kind_pointer + "/slots"));
            for (const Slot& slot : kind.slots) {
                if (std::any_of(list.slots.begin(), list.slots.end(), [&](const Slot& s) { return s.name == slot.name; })) {
                    throw flukt::ConfigError(flukt::join_path(flukt::join_path(at, "slots"), slot.name),
                                             "the list has a slot of this name for every kind");
                }
            }
        }
        if (k.contains("rules")) {
            kind.rules = read_rules(k.at("rules"), flukt::join_path(at, "rules"));
        }
        if (!k.contains("add")) {
            throw flukt::ConfigError(at, "\"add\" is required: what rigg add writes for a member of this kind");
        }
        const nlohmann::ordered_json& ordered_kind = ordered.at("kinds").at(kind_name);
        kind.add = read_places(k.at("add"), ordered_kind.at("add"), flukt::join_path(at, "add"));
        if (k.contains("options")) {
            const json& options = k.at("options");
            const std::string options_at = flukt::join_path(at, "options");
            if (!options.is_object()) {
                throw flukt::ConfigError(options_at, "expected an object of the choices rigg add offers, by name");
            }
            for (const std::string& option_name : source.keys(kind_pointer + "/options")) {
                const std::string o_at = flukt::join_path(options_at, option_name);
                const json& o = options.at(option_name);
                if (!lower_name(option_name) || !o.is_object()) {
                    throw flukt::ConfigError(o_at, "expected an option, with a lower-case name: {\"title\": ..., \"default\": ..., "
                                                   "\"choices\": {...}}");
                }
                flukt::check_keys(o, {"title", "default", "choices"}, o_at);
                ListOption option;
                option.name = option_name;
                option.title = text(o, "title", o_at, true);
                option.default_choice = text(o, "default", o_at, true);
                if (!o.contains("choices") || !o.at("choices").is_object() || o.at("choices").empty()) {
                    throw flukt::ConfigError(flukt::join_path(o_at, "choices"), "expected an object of the choices, each the values it "
                                                                               "sets by JSON pointer");
                }
                const nlohmann::ordered_json& ordered_choices = ordered_kind.at("options").at(option_name).at("choices");
                for (auto it = ordered_choices.begin(); it != ordered_choices.end(); ++it) {
                    if (!lower_name(it.key())) {
                        throw flukt::ConfigError(flukt::join_path(flukt::join_path(o_at, "choices"), it.key()),
                                                 "a choice's name is lower case: letters, digits and '_', starting with a letter");
                    }
                    option.choices.emplace_back(it.key(), read_places(o.at("choices").at(it.key()), it.value(),
                                                                      flukt::join_path(flukt::join_path(o_at, "choices"), it.key())));
                }
                if (!o.at("choices").contains(option.default_choice)) {
                    throw flukt::ConfigError(flukt::join_path(o_at, "default"), "expected one of the choices");
                }
                kind.options.push_back(std::move(option));
            }
        }
        if (k.contains("phases")) {
            kind.phases = read_list_phases(k.at("phases"), ordered_kind.at("phases"), flukt::join_path(at, "phases"));
        }
        list.kinds.push_back(std::move(kind));
    }
    if (list.kind_key.empty()) {
        if (list.kinds.size() > 1) {
            throw flukt::ConfigError(flukt::join_path(where, "kind_key"), "a list of several kinds says where a member's kind is: "
                                                                         "the key of the member's that holds it");
        }
        if (!list.default_kind.empty() && list.default_kind != list.kinds.front().name) {
            throw flukt::ConfigError(flukt::join_path(where, "default_kind"), "expected the list's kind, \"" + list.kinds.front().name + "\"");
        }
        list.default_kind = list.kinds.front().name;
    } else if (!list.default_kind.empty() && list.find_kind(list.default_kind) == nullptr) {
        throw flukt::ConfigError(flukt::join_path(where, "default_kind"), "expected one of the list's kinds");
    }
    return list;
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

/// The files of the other folders, by their paths from `folder` ("../shared/airframe.jsonc"),
/// for a template to include.
std::map<std::string, std::string> beside(const std::map<std::string, std::map<std::string, std::string>>& folders,
                                          const std::string& folder) {
    std::map<std::string, std::string> out;
    for (const auto& [name, content] : folders) {
        if (name == folder) {
            continue;
        }
        for (const auto& [path, text] : content) {
            out.emplace("../" + name + "/" + path, text);
        }
    }
    return out;
}

} // namespace

namespace detail {

std::string with_name(std::string text, const std::string& name) {
    static const std::string mark = "{name}";
    for (std::size_t at = text.find(mark); at != std::string::npos; at = text.find(mark, at + name.size())) {
        text.replace(at, mark.size(), name);
    }
    return text;
}

namespace {

template <class J>
J replace_name(const J& value, const std::string& name) {
    if (value.is_string()) {
        return J(with_name(value.template get<std::string>(), name));
    }
    if (value.is_array()) {
        J out = J::array();
        for (const J& v : value) {
            out.push_back(replace_name(v, name));
        }
        return out;
    }
    if (value.is_object()) {
        J out = J::object();
        for (auto it = value.begin(); it != value.end(); ++it) {
            out[with_name(it.key(), name)] = replace_name(it.value(), name);
        }
        return out;
    }
    return value;
}

} // namespace

json with_name(const json& value, const std::string& name) {
    return replace_name(value, name);
}

nlohmann::ordered_json with_name(const nlohmann::ordered_json& value, const std::string& name) {
    return replace_name(value, name);
}

} // namespace detail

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

const ListKind* TemplateList::find_kind(std::string_view kind) const {
    for (const ListKind& k : kinds) {
        if (k.name == kind) {
            return &k;
        }
    }
    return nullptr;
}

std::string TemplateList::key_of(const std::string& member_name) const {
    return detail::with_name(key, member_name);
}

std::optional<std::string> TemplateList::name_of(const std::string& member_key) const {
    const std::size_t mark = key.find("{name}");
    const std::string prefix = key.substr(0, mark);
    const std::string suffix = key.substr(mark + 6);
    if (member_key.size() <= prefix.size() + suffix.size() || member_key.compare(0, prefix.size(), prefix) != 0 ||
        member_key.compare(member_key.size() - suffix.size(), suffix.size(), suffix) != 0) {
        return std::nullopt;
    }
    return member_key.substr(prefix.size(), member_key.size() - prefix.size() - suffix.size());
}

std::vector<std::string> ListKind::phase_names(const std::string& member_name) const {
    std::vector<std::string> out;
    for (const nlohmann::ordered_json& phase : phases.add) {
        out.push_back(detail::with_name(phase.at("name").get<std::string>(), member_name));
    }
    return out;
}

json ListSum::value_for(const std::vector<std::string>& members) const {
    if (members.empty()) {
        return 0;
    }
    std::string out;
    for (const std::string& m : members) {
        out += (out.empty() ? "" : " + ") + detail::with_name(term, m);
    }
    return out;
}

bool ListSum::adds_up(const json* value, const std::vector<std::string>& members) const {
    const auto bare = [](const std::string& s) {
        std::string out;
        std::copy_if(s.begin(), s.end(), std::back_inserter(out), [](char c) { return c != ' ' && c != '\t'; });
        return out;
    };
    if (value == nullptr) {
        return false;
    }
    if (members.empty()) {
        return (value->is_number() && value->get<double>() == 0.0) || (value->is_string() && bare(value->get<std::string>()) == "0");
    }
    if (!value->is_string()) {
        return false;
    }
    std::vector<std::string> given;
    for (const std::string& part : detail::sum_terms(value->get<std::string>())) {
        given.push_back(bare(part));
    }
    std::vector<std::string> expected;
    for (const std::string& m : members) {
        expected.push_back(bare(detail::with_name(term, m)));
    }
    std::sort(given.begin(), given.end());
    std::sort(expected.begin(), expected.end());
    return given == expected;
}

const TemplateList* Template::find_list(std::string_view member) const {
    for (const TemplateList& l : lists) {
        if (l.member == member || l.name == member) {
            return &l;
        }
    }
    return nullptr;
}

std::vector<ListMember> Template::find_members(const json& vehicle_value,
                                               std::vector<std::pair<std::string, std::string>>& found_problems) const {
    std::vector<ListMember> out;
    for (const TemplateList& list : lists) {
        const json* place = jsonc::lookup(vehicle_value, list.at);
        if (place == nullptr || !place->is_object()) {
            continue;
        }
        for (const auto& [member_key, value] : place->items()) {
            const std::optional<std::string> found = list.name_of(member_key);
            bool matches = found.has_value() && value.is_object();
            for (auto w = list.where.begin(); matches && w != list.where.end(); ++w) {
                matches = value.contains(w.key()) && value.at(w.key()) == w.value();
            }
            if (!matches) {
                continue;
            }
            const std::string& member = *found;
            const std::string at = list.at + "/" + jsonc::escape_token(member_key);
            std::string kind = list.default_kind;
            if (!list.kind_key.empty() && value.contains(list.kind_key)) {
                const json& k = value.at(list.kind_key);
                kind = k.is_string() ? k.get<std::string>() : std::string();
            }
            if (list.find_kind(kind) == nullptr) {
                std::vector<std::string> kinds;
                for (const ListKind& k : list.kinds) {
                    kinds.push_back("\"" + k.name + "\"");
                }
                found_problems.emplace_back(at + (list.kind_key.empty() ? "" : "/" + jsonc::escape_token(list.kind_key)),
                                            "the " + list.member + " " + member + " is " +
                                                (kind.empty() ? std::string("of no kind") : "a \"" + kind + "\"") +
                                                ", which the template does not know; the kinds of " + list.member +
                                                " it knows are " + detail::join(kinds, " and "));
                continue;
            }
            if (!lower_name(member)) {
                found_problems.emplace_back(at, "the template names a " + list.member + "'s slots after it, so its name is lower case: "
                                          "letters, digits and '_', starting with a letter");
                continue;
            }
            out.push_back({list.name, member, kind});
        }
    }
    return out;
}

Template Template::with_members(const json& vehicle_value, std::vector<std::pair<std::string, std::string>>& found_problems) const {
    Template out = *this;
    for (const ListMember& m : find_members(vehicle_value, found_problems)) {
        const TemplateList& list = *find_list(m.list);
        const ListKind& kind = *list.find_kind(m.kind);
        std::vector<Slot> added;
        for (const std::vector<Slot>* group : {&list.slots, &kind.slots}) {
            for (const Slot& s : *group) {
                Slot slot = s;
                slot.name = m.name + "_" + s.name;
                slot.title = s.title + " (" + m.name + ")";
                slot.description = detail::with_name(s.description, m.name);
                slot.at = detail::with_name(s.at, m.name);
                slot.default_fill = detail::with_name(s.default_fill, m.name);
                for (std::string& input : slot.inputs) {
                    input = detail::with_name(input, m.name);
                }
                added.push_back(std::move(slot));
            }
        }
        const auto taken = std::find_if(added.begin(), added.end(), [&](const Slot& s) { return out.find_slot(s.name) != nullptr; });
        if (taken != added.end()) {
            found_problems.emplace_back(list.at + "/" + jsonc::escape_token(list.key_of(m.name)),
                                  "the " + list.member + " " + m.name + " would have the slot " + taken->name +
                                      ", which the template has already: rename the " + list.member);
            continue;
        }
        out.slots.insert(out.slots.end(), added.begin(), added.end());
        for (const std::vector<Rule>* group : {&list.rules, &kind.rules}) {
            for (const Rule& r : *group) {
                Rule rule = r;
                rule.at = detail::with_name(r.at, m.name);
                rule.value = detail::with_name(r.value, m.name);
                rule.why = detail::with_name(r.why, m.name);
                out.rules.push_back(std::move(rule));
            }
        }
        out.members.push_back(m);
    }
    return out;
}

json Template::describe() const {
    json out = {{"name", name}, {"version", version}, {"title", title}, {"description", description},
                {"origin", origin}, {"vehicle", vehicle}};
    out["scenarios"] = json::array();
    for (const StartingScenario& s : scenarios) {
        out["scenarios"].push_back({{"name", s.name}, {"file", s.file}, {"description", s.description}});
    }
    const auto describe_slot = [](const Slot& s) {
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
        return slot;
    };
    out["slots"] = json::array();
    for (const Slot& s : slots) {
        out["slots"].push_back(describe_slot(s));
    }
    out["term_inputs"] = term_inputs;
    out["includes"] = includes;
    out["lists"] = json::array();
    for (const TemplateList& l : lists) {
        json list = {{"name", l.name}, {"member", l.member}, {"title", l.title}, {"description", l.description},
                     {"at", l.at}, {"key", l.key}, {"where", l.where}, {"kind_key", l.kind_key}, {"default_kind", l.default_kind},
                     {"slots", json::array()}, {"kinds", json::array()}};
        for (const Slot& s : l.slots) {
            list["slots"].push_back(describe_slot(s));
        }
        if (!l.sums.empty()) {
            list["sums"] = json::array();
            for (const ListSum& s : l.sums) {
                list["sums"].push_back({{"name", s.name}, {"title", s.title}, {"description", s.description}, {"term", s.term}, {"at", s.at}});
            }
        }
        for (const ListKind& k : l.kinds) {
            json kind = {{"name", k.name}, {"title", k.title}, {"slots", json::array()}, {"options", json::array()},
                         {"phases", k.phase_names("{name}")}, {"profiles", k.phases.profiles}, {"before", k.phases.before}};
            for (const Slot& s : k.slots) {
                kind["slots"].push_back(describe_slot(s));
            }
            for (const ListOption& o : k.options) {
                json option = {{"name", o.name}, {"title", o.title}, {"default", o.default_choice}, {"choices", json::array()}};
                for (const auto& [choice, places] : o.choices) {
                    option["choices"].push_back(choice);
                }
                kind["options"].push_back(option);
            }
            list["kinds"].push_back(kind);
        }
        out["lists"].push_back(list);
    }
    if (!members.empty()) {
        out["members"] = json::array();
        for (const ListMember& m : members) {
            out["members"].push_back({{"list", m.list}, {"name", m.name}, {"kind", m.kind}});
        }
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

namespace {

/// What a template and the files it includes may both give: slots, factors, unbounded inputs
/// and rules, added to the template's.
void read_parts(Template& t, const json& doc, const jsonc::Document& source) {
    if (doc.contains("slots")) {
        if (!doc.at("slots").is_object()) {
            throw flukt::ConfigError("slots", "expected an object of the slots the user fills in, by name");
        }
        // In the template's own order, which front ends show.
        for (const std::string& name : source.keys("/slots")) {
            const std::string where = flukt::join_path("slots", name);
            if (t.find_slot(name) != nullptr) {
                throw flukt::ConfigError(where, "the template has a slot of this name already");
            }
            t.slots.push_back(read_slot(name, doc.at("slots").at(name), where, t.term_inputs));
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
            if (t.find_factor(name) != nullptr) {
                throw flukt::ConfigError(where, "the template has a factor of this name already");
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
            if (!factor.rate_length.empty() && factor.unit != "1") {
                throw flukt::ConfigError(flukt::join_path(where, "unit"), "a normalised rate is a pure number, of unit 1");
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
        const std::vector<Rule> rules = read_rules(doc.at("rules"), "rules");
        t.rules.insert(t.rules.end(), rules.begin(), rules.end());
    }
}

} // namespace

Template read_template(const std::map<std::string, std::string>& files, const std::string& origin,
                       const std::map<std::string, std::string>& shared) {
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
        flukt::check_keys(doc, {"format_version", "kind", "name", "version", "title", "description", "include", "vehicle",
                                "scenarios", "slots", "factors", "term_inputs", "unbounded_inputs", "rules", "lists", "updates",
                                "methods", "example_inputs", "warnings"},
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
        if (doc.contains("term_inputs")) {
            const json& inputs = doc.at("term_inputs");
            if (!inputs.is_array() || inputs.empty() ||
                !std::all_of(inputs.begin(), inputs.end(), [](const json& v) { return v.is_string() && detail::is_name(v.get<std::string>()); })) {
                throw flukt::ConfigError("term_inputs", "expected a list of the variables the terms of sums may be over, such as "
                                                        "[\"aero.alpha\", \"aero.mach\"]");
            }
            t.term_inputs = inputs.get<std::vector<std::string>>();
        }
        // The files it includes first, then its own.
        if (doc.contains("include")) {
            const json& include = doc.at("include");
            if (!include.is_array() ||
                !std::all_of(include.begin(), include.end(), [](const json& v) { return v.is_string(); })) {
                throw flukt::ConfigError("include", "expected a list of the files it includes, from its folder, such as "
                                                    "[\"../shared/aircraft_airframe.jsonc\"]");
            }
            for (std::size_t i = 0; i < include.size(); ++i) {
                const std::string path = include[i].get<std::string>();
                const auto file = shared.find(path);
                if (file == shared.end()) {
                    throw flukt::ConfigError(flukt::index_path("include", i), "there is no file '" + path +
                                                                              "' beside the template's folder to include");
                }
                const std::string label = origin + "/" + path;
                const jsonc::Document part(file->second, label);
                try {
                    const json& p = part.value();
                    if (!p.is_object()) {
                        throw flukt::ConfigError("", "expected an object, found " + flukt::describe_type(p));
                    }
                    flukt::check_keys(p, {"format_version", "kind", "description", "slots", "factors", "unbounded_inputs", "rules"}, "");
                    if (p.value("format_version", json()) != 1 || p.value("kind", json()) != "rigg.include") {
                        throw flukt::ConfigError("", "a file a template includes needs \"format_version\": 1 and \"kind\": \"rigg.include\"");
                    }
                    read_parts(t, p, part);
                } catch (const flukt::ConfigError& e) {
                    throw Error(label + ": " + (e.where().empty() ? "" : e.where() + ": ") + e.message());
                }
                t.includes.push_back(path);
            }
        }
        read_parts(t, doc, source);
        if (t.slots.empty()) {
            throw flukt::ConfigError("slots", "expected an object of the slots the user fills in, by name");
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
        for (const Factor& factor : t.factors) {
            if (!factor.rate_length.empty()) {
                check_length(factor.rate_length, flukt::join_path(flukt::join_path("factors", factor.name), "rate_length"));
            }
        }
        if (doc.contains("lists")) {
            const json& lists = doc.at("lists");
            if (!lists.is_object()) {
                throw flukt::ConfigError("lists", "expected an object of lists, by name");
            }
            const nlohmann::ordered_json ordered = nlohmann::ordered_json::parse(found->second, nullptr, true, true);
            for (const std::string& name : source.keys("/lists")) {
                TemplateList list = read_list(name, lists.at(name), ordered.at("lists").at(name), flukt::join_path("lists", name),
                                              source, "/lists/" + jsonc::escape_token(name));
                if (t.find_list(list.member) != nullptr || t.find_list(list.name) != nullptr) {
                    throw flukt::ConfigError(flukt::join_path("lists", name), "two lists have this name, or this member");
                }
                t.lists.push_back(std::move(list));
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
                json settings = detail::warning_settings(*builtin, given, json::object(), where);
                if (settings.contains("list") && t.find_list(settings.at("list").get<std::string>()) == nullptr) {
                    throw flukt::ConfigError(flukt::join_path(where, "list"),
                                             "the warning " + name + " reads the list " + settings.at("list").get<std::string>() +
                                                 ", which the template does not have");
                }
                t.warnings.push_back({name, std::move(settings)});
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
        const auto folders = group_by_folder(files);
        for (const auto& [folder, content] : folders) {
            // Other folders hold files the templates include.
            if (content.find(template_file) == content.end()) {
                continue;
            }
            Template t = read_template(content, "built-in templates/" + folder, beside(folders, folder));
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
    const auto folders = group_by_folder(contents);
    for (const auto& [name, content] : folders) {
        if (content.find(template_file) == content.end()) {
            continue;
        }
        const std::string origin = join_path(folder, name);
        Template t = read_template(content, origin, beside(folders, name));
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
