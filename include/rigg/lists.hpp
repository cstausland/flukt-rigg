#pragma once

// The members of a template's lists, such as an aircraft's contact points: adding one, with
// its slots, and removing one (docs/templates.md, "Lists"). Each edits the vehicle file in
// place.

#include <rigg/templates.hpp>

#include <map>
#include <string>
#include <vector>

namespace rigg {

class Files;

struct AddOptions {
    /// The member's kind ("skid"); the list's default kind if empty.
    std::string kind;
    /// The kind's options and the choice for each ({"brake": "left"}); the default choice for
    /// those not given.
    std::map<std::string, std::string> choices;

    /// From {"kind": ..., "choices": {...}}, each optional. Throws rigg::Error for other keys or
    /// values of the wrong kind.
    [[nodiscard]] static AddOptions from_json(const json& j);
};

/// What adding or removing a member changed.
struct MemberResult {
    /// The list ("contacts"), the member's name and its kind.
    std::string list;
    std::string name;
    std::string kind;
    /// The places written or removed, as JSON pointers.
    std::vector<std::string> places;
    /// The member's slots, by their names in the design ("tail_skid_stiffness").
    std::vector<std::string> slots;

    /// {"list", "name", "kind", "places", "slots"}.
    [[nodiscard]] json to_json() const;
};

/// Adds a member called `name` to the template's list whose member is `member` ("contact") in
/// the vehicle file at `path`: writes what the template's list has for one of its kind, with
/// the choices made. Its slots are then filled as other slots are. Throws rigg::Error, saying
/// why, if the list, the kind, a choice or the name does not suit, or if the vehicle would no
/// longer fit its template; the file is then left as it was.
MemberResult add_member(const std::string& path, const std::string& member, const std::string& name, const Catalogue& catalogue,
                        Files& files, const AddOptions& options = {});

/// Removes the member called `name` of the list whose member is `member` from the vehicle file
/// at `path`: the places that adding it would write, and its slots. Variables its slots name,
/// such as tables, stay. Throws rigg::Error, saying why, if there is no such member or the
/// vehicle would no longer fit its template; the file is then left as it was.
MemberResult remove_member(const std::string& path, const std::string& member, const std::string& name,
                           const Catalogue& catalogue, Files& files);

} // namespace rigg
