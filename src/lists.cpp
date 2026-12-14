// Adding and removing the members of a template's lists (include/rigg/lists.hpp).

#include <rigg/design.hpp>
#include <rigg/error.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>
#include <rigg/lists.hpp>

#include "internal.hpp"

#include <algorithm>

namespace rigg {

namespace {

bool member_name(const std::string& s) {
    if (s.empty() || s[0] < 'a' || s[0] > 'z') {
        return false;
    }
    return std::all_of(s.begin(), s.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

std::string lower_first(std::string s) {
    if (!s.empty() && s[0] >= 'A' && s[0] <= 'Z' && !(s.size() > 1 && s[1] >= 'A' && s[1] <= 'Z')) {
        s[0] = static_cast<char>(s[0] - 'A' + 'a');
    }
    return s;
}

const TemplateList& get_list(const Template& t, const std::string& member) {
    if (const TemplateList* list = t.find_list(member)) {
        return *list;
    }
    std::vector<std::string> members;
    for (const TemplateList& l : t.lists) {
        members.push_back(l.member);
    }
    throw Error("the template " + t.name + " has no list of " + member + "s" +
                (members.empty() ? std::string(": it has no lists") : "; its lists are of " + detail::join(members) + "s"));
}

/// The parent of a JSON pointer's place: "/setup/variables" for "/setup/variables/x".
std::string parent_of(const std::string& pointer) {
    const std::size_t slash = pointer.rfind('/');
    return slash == std::string::npos ? std::string() : pointer.substr(0, slash);
}

/// The problems of `after` that `before` did not have.
std::vector<Problem> new_problems(const Fit& before, const Fit& after) {
    std::vector<Problem> out;
    for (const Problem& p : after.problems) {
        if (std::none_of(before.problems.begin(), before.problems.end(),
                         [&](const Problem& q) { return q.at == p.at && q.message == p.message; })) {
            out.push_back(p);
        }
    }
    return out;
}

[[noreturn]] void refuse(const std::string& what, const std::vector<Problem>& problems) {
    std::string message = what + ", so it is left as it was:";
    for (const Problem& p : problems) {
        message += "\n  " + (p.at.empty() ? "" : p.where() + ": ") + p.message;
    }
    throw Error(message);
}

/// The names of a member's slots.
std::vector<std::string> slot_names(const TemplateList& list, const ListKind& kind, const std::string& name) {
    std::vector<std::string> out;
    for (const std::vector<Slot>* group : {&list.slots, &kind.slots}) {
        for (const Slot& s : *group) {
            out.push_back(name + "_" + s.name);
        }
    }
    return out;
}

/// The comment adding a member writes above its first place.
std::string member_comment(const TemplateList& list, const ListKind& kind, const std::string& name) {
    return name + ", " + lower_first(kind.title) + " (rigg add " + list.member + ")";
}

/// The last token of a JSON pointer, unescaped: "parts" for "/setup/vehicle/parts".
std::string last_token(const std::string& pointer) {
    std::string out;
    const std::string token = pointer.substr(pointer.rfind('/') + 1);
    for (std::size_t i = 0; i < token.size(); ++i) {
        if (token[i] == '~' && i + 1 < token.size()) {
            out += token[i + 1] == '1' ? '/' : '~';
            ++i;
        } else {
            out += token[i];
        }
    }
    return out;
}

/// The comment adding a member writes above its first place in another object: "The stage
/// third's slots" among the variables, "The stage third's parts" among the vehicle's parts, and
/// so on, after the object's name.
std::string place_comment(const TemplateList& list, const std::string& name, const std::string& parent) {
    const std::string what = parent == "/setup/variables" ? std::string("slots") : last_token(parent);
    return "The " + list.member + " " + name + "'s " + what;
}

/// The comments adding a member writes, which removing it takes with it.
std::vector<std::string> member_comments(const TemplateList& list, const ListKind& kind, const std::string& name) {
    std::vector<std::string> out = {member_comment(list, kind, name), place_comment(list, name, "/setup/variables")};
    for (const auto& [pointer, value] : kind.add) {
        const std::string comment = place_comment(list, name, parent_of(detail::with_name(pointer, name)));
        if (std::find(out.begin(), out.end(), comment) == out.end()) {
            out.push_back(comment);
        }
    }
    return out;
}

/// The comment adding a member writes above the first of its phases in each profile.
std::string phases_comment(const TemplateList& list, const std::string& name) {
    return "The " + list.member + " " + name + "'s phases";
}

/// The phases of a profile, "/profiles/<profile>/phases", or null if it has none.
const json* profile_phases(const json& vehicle, const std::string& profile) {
    const json* phases = jsonc::lookup(vehicle, "/profiles/" + jsonc::escape_token(profile) + "/phases");
    return phases != nullptr && phases->is_array() ? phases : nullptr;
}

std::string phase_name(const json& phase) {
    return phase.is_object() && phase.contains("name") && phase.at("name").is_string() ? phase.at("name").get<std::string>()
                                                                                         : std::string();
}

/// Sets each of the list's sums to the terms of the members the document has now, adding the
/// places it changes to `places`.
void update_sums(jsonc::Document& doc, const Template& t, const TemplateList& list, std::vector<std::string>& places) {
    if (list.sums.empty()) {
        return;
    }
    std::vector<std::pair<std::string, std::string>> ignored;
    std::vector<std::string> names;
    for (const ListMember& m : t.find_members(doc.value(), ignored)) {
        if (m.list == list.name) {
            names.push_back(m.name);
        }
    }
    for (const ListSum& sum : list.sums) {
        const json value = sum.value_for(names);
        const json* now = jsonc::lookup(doc.value(), sum.at);
        if (now == nullptr || *now != value) {
            doc.set(sum.at, value);
            places.push_back(sum.at);
        }
    }
}

} // namespace

AddOptions AddOptions::from_json(const json& j) {
    AddOptions out;
    if (j.is_null()) {
        return out;
    }
    if (!j.is_object()) {
        throw Error("the options of add are an object: {\"kind\": ..., \"choices\": {...}}");
    }
    for (const auto& [key, value] : j.items()) {
        if (key == "kind") {
            if (!value.is_string()) {
                throw Error("add: \"kind\" is the member's kind, such as \"skid\"");
            }
            out.kind = value.get<std::string>();
        } else if (key == "choices") {
            if (!value.is_object()) {
                throw Error("add: \"choices\" is an object of the choice for each option, such as {\"brake\": \"left\"}");
            }
            for (const auto& [option, choice] : value.items()) {
                if (!choice.is_string()) {
                    throw Error("add: the choice for " + option + " is the name of one, such as \"left\"");
                }
                out.choices[option] = choice.get<std::string>();
            }
        } else {
            throw Error("add has no option \"" + key + "\"; its options are \"kind\" and \"choices\"");
        }
    }
    return out;
}

json MemberResult::to_json() const {
    return {{"list", list}, {"name", name}, {"kind", kind}, {"places", places}, {"slots", slots}};
}

MemberResult add_member(const std::string& path, const std::string& member, const std::string& name, const Catalogue& catalogue,
                        Files& files, const AddOptions& options) {
    detail::Design d = detail::open_design(path, catalogue, files);
    const Template& t = *d.base;
    const TemplateList& list = get_list(t, member);
    std::vector<std::string> kinds;
    for (const ListKind& k : list.kinds) {
        kinds.push_back(k.name);
    }
    const std::string kind_name = options.kind.empty() ? list.default_kind : options.kind;
    if (kind_name.empty()) {
        throw Error("give the " + list.member + "'s kind: " + detail::join(kinds, " or "));
    }
    const ListKind* kind = list.find_kind(kind_name);
    if (kind == nullptr) {
        throw Error("the template's " + list.member + "s have no kind \"" + kind_name + "\"; their kinds are " +
                    detail::join(kinds, " and "));
    }
    if (!member_name(name)) {
        throw Error("a " + list.member + "'s name is lower case: letters, digits and '_', starting with a letter; not \"" + name + "\"");
    }
    const json& v = d.doc.value();
    std::vector<std::pair<std::string, std::string>> ignored;
    for (const ListMember& m : t.find_members(v, ignored)) {
        if (m.name == name) {
            throw Error(path + " has a " + t.find_list(m.list)->member + " called " + name + " already");
        }
    }
    const std::string place = list.at + "/" + jsonc::escape_token(list.key_of(name));
    if (d.doc.contains(place)) {
        throw Error(path + " has " + jsonc::describe_pointer(place) + " already: choose another name");
    }
    // Where its phases go in each profile: before the phase the kind names, or at the end.
    const std::vector<std::string> phases = kind->phase_names(name);
    std::vector<std::pair<std::string, std::size_t>> phases_at;
    for (const std::string& profile : kind->phases.profiles) {
        const json* existing = profile_phases(v, profile);
        if (existing == nullptr) {
            continue;
        }
        std::size_t index = existing->size();
        for (std::size_t i = 0; i < existing->size(); ++i) {
            const std::string n = phase_name((*existing)[i]);
            if (std::find(phases.begin(), phases.end(), n) != phases.end()) {
                throw Error(path + " has a phase " + n + " in the profile " + profile + " already: choose another name");
            }
            if (!kind->phases.before.empty() && n == kind->phases.before && index == existing->size()) {
                index = i;
            }
        }
        phases_at.emplace_back("/profiles/" + jsonc::escape_token(profile) + "/phases", index);
    }
    const std::vector<std::string> slots = slot_names(list, *kind, name);
    for (const std::string& slot : slots) {
        if (t.find_slot(slot) != nullptr) {
            throw Error("the " + list.member + " " + name + " would have the slot " + slot +
                        ", which the template has already: choose another name");
        }
    }

    // What to write: the kind's places, then the choices of its options.
    std::vector<std::pair<std::string, jsonc::ordered_json>> places;
    for (const auto& [pointer, value] : kind->add) {
        const std::string at = detail::with_name(pointer, name);
        if (d.doc.contains(at)) {
            throw Error(path + " has " + jsonc::describe_pointer(at) + " already: choose another name");
        }
        places.emplace_back(at, detail::with_name(value, name));
    }
    for (const auto& [option, choice] : options.choices) {
        if (std::none_of(kind->options.begin(), kind->options.end(), [&](const ListOption& o) { return o.name == option; })) {
            std::vector<std::string> names;
            for (const ListOption& o : kind->options) {
                names.push_back(o.name);
            }
            throw Error("a " + kind->name + " has no option \"" + option + "\"" +
                        (names.empty() ? std::string() : "; its options are " + detail::join(names)));
        }
    }
    std::vector<std::pair<std::string, jsonc::ordered_json>> chosen;
    for (const ListOption& o : kind->options) {
        const auto given = options.choices.find(o.name);
        const std::string choice = given == options.choices.end() ? o.default_choice : given->second;
        const auto found = std::find_if(o.choices.begin(), o.choices.end(), [&](const auto& c) { return c.first == choice; });
        if (found == o.choices.end()) {
            std::vector<std::string> names;
            for (const auto& c : o.choices) {
                names.push_back(c.first);
            }
            throw Error("the option " + o.name + " (" + lower_first(o.title) + ") has no choice \"" + choice + "\"; its choices are " +
                        detail::join(names, " and "));
        }
        for (const auto& [pointer, value] : found->second) {
            chosen.emplace_back(detail::with_name(pointer, name), detail::with_name(value, name));
        }
    }

    const Fit before = check_fit(t, v);
    MemberResult r;
    r.list = list.name;
    r.name = name;
    r.kind = kind->name;
    r.slots = slots;
    std::string last_parent;
    bool first = true;
    for (const auto& [at, value] : places) {
        std::string comment;
        if (first) {
            comment = member_comment(list, *kind, name);
        } else if (parent_of(at) != last_parent && parent_of(at) != place) {
            comment = place_comment(list, name, parent_of(at));
        }
        d.doc.set_ordered(at, value, comment);
        r.places.push_back(at);
        last_parent = parent_of(at);
        first = false;
    }
    for (const auto& [at, value] : chosen) {
        d.doc.set_ordered(at, value);
        if (std::find(r.places.begin(), r.places.end(), at) == r.places.end()) {
            r.places.push_back(at);
        }
    }
    for (const auto& [at, index] : phases_at) {
        for (std::size_t k = 0; k < kind->phases.add.size(); ++k) {
            const std::string element = at + "/" + std::to_string(index + k);
            d.doc.insert_ordered(element, detail::with_name(kind->phases.add[k], name),
                                 k == 0 ? phases_comment(list, name) : std::string());
            r.places.push_back(element);
        }
    }
    update_sums(d.doc, t, list, r.places);
    const std::vector<Problem> added = new_problems(before, check_fit(t, d.doc.value()));
    if (!added.empty()) {
        refuse("adding the " + list.member + " " + name + " would leave " + path + " not fitting its template", added);
    }
    files.write(path, d.doc.text());
    return r;
}

MemberResult remove_member(const std::string& path, const std::string& member, const std::string& name,
                           const Catalogue& catalogue, Files& files) {
    detail::Design d = detail::open_design(path, catalogue, files);
    const Template& t = *d.base;
    const TemplateList& list = get_list(t, member);
    const json& v = d.doc.value();
    std::vector<std::pair<std::string, std::string>> ignored;
    std::vector<std::string> names;
    const ListKind* kind = nullptr;
    for (const ListMember& m : t.find_members(v, ignored)) {
        if (m.list != list.name) {
            continue;
        }
        names.push_back(m.name);
        if (m.name == name) {
            kind = list.find_kind(m.kind);
        }
    }
    if (kind == nullptr) {
        throw Error(path + " has no " + list.member + " called " + name +
                    (names.empty() ? std::string(", and no " + list.member + "s at all") : "; its " + list.member + "s are " + detail::join(names)));
    }

    // The places adding it writes, and its slots.
    std::vector<std::string> places;
    for (const auto& [pointer, value] : kind->add) {
        places.push_back(detail::with_name(pointer, name));
    }
    for (const std::vector<Slot>* group : {&list.slots, &kind->slots}) {
        for (const Slot& s : *group) {
            places.push_back(detail::with_name(s.at, name));
        }
    }
    const Fit before = check_fit(t, v);
    MemberResult r;
    r.list = list.name;
    r.name = name;
    r.kind = kind->name;
    r.slots = slot_names(list, *kind, name);
    // The comments adding it wrote go with it.
    const std::vector<std::string> comments = member_comments(list, *kind, name);
    for (const std::string& at : places) {
        // A place inside one removed before is gone with it.
        if (d.doc.contains(at)) {
            d.doc.remove(at, comments);
            r.places.push_back(at);
        }
    }
    // An object it leaves empty goes too, other than the list's own: Flukt takes no empty
    // "rotors", for one.
    for (const std::string& at : places) {
        const std::string parent = parent_of(at);
        const json* left = jsonc::lookup(d.doc.value(), parent);
        if (parent != list.at && !parent.empty() && left != nullptr && left->is_object() && left->empty()) {
            d.doc.remove(parent);
            r.places.push_back(parent);
        }
    }
    // Its phases, from the last, so that the others keep their places.
    const std::vector<std::string> phases = kind->phase_names(name);
    for (const std::string& profile : kind->phases.profiles) {
        const json* existing = profile_phases(d.doc.value(), profile);
        if (existing == nullptr) {
            continue;
        }
        for (std::size_t i = existing->size(); i-- > 0;) {
            if (std::find(phases.begin(), phases.end(), phase_name((*existing)[i])) != phases.end()) {
                const std::string element = "/profiles/" + jsonc::escape_token(profile) + "/phases/" + std::to_string(i);
                d.doc.remove(element, {phases_comment(list, name)});
                r.places.push_back(element);
                existing = profile_phases(d.doc.value(), profile);
            }
        }
    }
    update_sums(d.doc, t, list, r.places);
    const std::vector<Problem> added = new_problems(before, check_fit(t, d.doc.value()));
    if (!added.empty()) {
        refuse("removing the " + list.member + " " + name + " would leave " + path + " not fitting its template", added);
    }
    files.write(path, d.doc.text());
    return r;
}

} // namespace rigg
