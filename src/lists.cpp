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

/// The comment adding a member writes above its first place in another object, such as its
/// slots among the variables.
std::string slots_comment(const TemplateList& list, const std::string& name) {
    return "The " + list.member + " " + name + "'s slots";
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
    const std::string place = list.at + "/" + jsonc::escape_token(name);
    if (d.doc.contains(place)) {
        throw Error(path + " has " + jsonc::describe_pointer(place) + " already: choose another name");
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
            comment = slots_comment(list, name);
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
    const std::vector<std::string> comments = {member_comment(list, *kind, name), slots_comment(list, name)};
    for (const std::string& at : places) {
        // A place inside one removed before is gone with it.
        if (d.doc.contains(at)) {
            d.doc.remove(at, comments);
            r.places.push_back(at);
        }
    }
    const std::vector<Problem> added = new_problems(before, check_fit(t, d.doc.value()));
    if (!added.empty()) {
        refuse("removing the " + list.member + " " + name + " would leave " + path + " not fitting its template", added);
    }
    files.write(path, d.doc.text());
    return r;
}

} // namespace rigg
