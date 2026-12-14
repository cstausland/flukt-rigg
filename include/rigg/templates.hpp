#pragma once

// Templates (docs/templates.md). A template describes one kind of vehicle at one level of
// detail: the slots the user fills in, the rules a vehicle file must meet to fit it, and its
// starting files, which are ordinary Flukt files. Templates are data: a folder with a file
// template.jsonc and the starting files beside it.

#include <flukt/io/json.hpp>

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rigg {

class Files;
using json = flukt::json;

/// What kind of quantity a slot is, for converting tables given in other conventions.
enum class SlotKind {
    quantity,             ///< Only its unit converts.
    force_coefficient,    ///< Also scales with the reference area: CN, CD, CN per angle.
    moment_coefficient,   ///< Also with the reference area and length: a roll moment.
    damping_coefficient,  ///< Also with the area and the length squared, and per omega L/V or L/(2V).
    position,             ///< A distance aft of the vehicle's reference point, from another origin.
    rate_force_coefficient  ///< A force per omega L/V or L/(2V): with the area and the length.
};

/// The name of a kind as templates write it ("force_coefficient"), and back.
[[nodiscard]] std::string slot_kind_name(SlotKind kind);
[[nodiscard]] std::optional<SlotKind> slot_kind(std::string_view name);

/// A quantity the user fills in, usually with a table.
struct Slot {
    std::string name;
    std::string title;
    std::string description;
    /// Its unit, as Flukt writes units ("1/rad", "m", "kg m^2"); "1" for a pure number.
    std::string unit = "1";
    /// The variables its table is over, in order ("aero.mach"); empty for a single value.
    std::vector<std::string> inputs;
    /// Whether its table may be over any of `inputs`, in any order, rather than over all of
    /// them in order (the template's "inputs_from").
    bool any_inputs = false;
    /// For a sum of terms (docs/templates.md, "Sums of terms"): "force" or "moment", the kind
    /// of coefficient it adds up. Its terms' tables may be over any of `inputs`. Empty for
    /// other slots.
    std::string terms;
    /// For a sum of moment terms: the slot that holds its reference length, such as the span.
    std::string length;
    /// Where it is in the vehicle file, as a JSON pointer: "/setup/variables/<name>" unless
    /// the template says otherwise. A slot under "/setup" may be changed by modes and phases
    /// at the same place under theirs.
    std::string at;
    bool required = true;
    /// What kind of quantity it is, which says how a table given in another convention is
    /// converted (docs/templates.md, "Importing tables").
    SlotKind kind = SlotKind::quantity;
    /// The variable the starting file fills it with, if that is an expression of the
    /// template's own, such as an estimate from other slots: Rigg notes other expressions
    /// as unchecked, but not this one.
    std::string default_fill;
};

/// A factor that a term of a sum may multiply its table by: a normalised rate, or a control or
/// an angle for a term given as a derivative (docs/templates.md, "Sums of terms").
struct Factor {
    /// The variable, such as "q_hat" or "elevator".
    std::string name;
    std::string title;
    /// Its unit: "rad" for an angle, "1" for a pure number. A term's table is per this unit.
    std::string unit = "1";
    /// For a rate made non-dimensional by a length over twice the airspeed: the slot that holds
    /// that length, such as the chord for the pitch rate. Empty for other factors.
    std::string rate_length;
};

/// A condition a vehicle file must meet to fit its template.
struct Rule {
    enum class Kind { exists, absent, equals, one_of, type };
    /// Where, as a JSON pointer.
    std::string at;
    Kind kind = Kind::exists;
    /// For equals: the value; for one_of: the array of values; for type: the type's name.
    json value;
    /// Why the template needs it, for the message when the file breaks it.
    std::string why;
};

/// One change that updates a vehicle file to a newer version of its template.
struct UpdateEdit {
    enum class Kind {
        set,     ///< Adds `value` where there is nothing.
        replace  ///< Replaces `value` with `with`.
    };
    /// Where, as a JSON pointer.
    std::string at;
    Kind kind = Kind::set;
    json value;
    json with;
    /// For set: the value with its keys in the template's order, for the text it adds.
    nlohmann::ordered_json ordered;
    /// For replace: leave a place that holds something else alone, rather than fail. For
    /// texts people may have written their own of, such as the fidelity.
    bool optional = false;
    /// For set: the comment above a member it adds.
    std::string comment;
};

/// How to update a vehicle file from the version before `to` to the version `to`.
struct TemplateUpdate {
    int to = 2;
    /// What changed, for people.
    std::string description;
    std::vector<UpdateEdit> edits;
};

/// Where one of a method's outputs goes: a slot, filled in the setup or in phases.
struct MethodFill {
    std::string slot;
    std::string output;
    /// Empty for the setup; otherwise the name of the phases, in every profile, whose own
    /// filling of the slot it is.
    std::string phase;
};

/// A way the template's slots can be computed from a description of the vehicle, the inputs
/// in the vehicle file's extension (docs/methods.md): one of Rigg's built-in methods, and
/// where its outputs go.
struct TemplateMethod {
    std::string name;
    std::string title;
    std::string description;
    std::vector<MethodFill> fills;
    /// The parameters whose default it sets, and from which of its outputs.
    std::vector<std::pair<std::string, std::string>> parameters;
};

/// A warning of rigg check (docs/user_guide.md, "Warnings"): one of Rigg's built-in checks of
/// whether a design may fly badly, and its limits.
struct TemplateWarning {
    std::string name;
    /// The limits, by name, as numbers in the warning's units (and the phase for the speed
    /// leaving the rail).
    json settings;
};

/// A choice `rigg add` offers for a member of a list, such as a wheel's brake: each choice
/// sets places of the member's (docs/templates.md, "Lists").
struct ListOption {
    std::string name;
    std::string title;
    /// The choice made when none is given.
    std::string default_choice;
    /// Each choice, by name, with the values it sets, by JSON pointer, "{name}" standing for
    /// the member's name.
    std::vector<std::pair<std::string, std::vector<std::pair<std::string, nlohmann::ordered_json>>>> choices;
};

/// The phases a member of a list brings to the vehicle's profiles, such as a stage's burn and
/// separation (docs/templates.md, "Lists").
struct ListPhases {
    /// The profiles that get them; a profile the vehicle file does not have is left out.
    std::vector<std::string> profiles;
    /// The phase they go before, by name; at the end of a profile without it.
    std::string before;
    /// The phases, in order, "{name}" standing for the member's name. Each has a "name".
    std::vector<nlohmann::ordered_json> add;
};

/// One kind of member of a list, such as a wheel or a skid among contact points.
struct ListKind {
    std::string name;
    std::string title;
    /// Its own slots and rules, besides the list's, with "{name}" for the member's name.
    std::vector<Slot> slots;
    std::vector<Rule> rules;
    /// What `rigg add` writes for a member of this kind: values by JSON pointer, in order.
    std::vector<std::pair<std::string, nlohmann::ordered_json>> add;
    std::vector<ListOption> options;
    /// The phases `rigg add` writes into the profiles for a member, if any.
    ListPhases phases;

    /// The names of its phases for the member `name`.
    [[nodiscard]] std::vector<std::string> phase_names(const std::string& name) const;
};

/// A variable that each member of a list adds a term to, such as the sum of a satellite's
/// wheels' axes times themselves (docs/templates.md, "Lists"): `rigg add` and `rigg remove`
/// keep it up to date.
struct ListSum {
    std::string name;
    std::string title;
    std::string description;
    /// Each member's term, "{name}" standing for the member's name: "{name}_ax * {name}_ax".
    std::string term;
    /// Where it is in the vehicle file: "/setup/variables/<name>" unless the template says
    /// otherwise.
    std::string at;

    /// Its value for members of these names, in order: their terms joined by " + ", or 0 for
    /// none.
    [[nodiscard]] json value_for(const std::vector<std::string>& members) const;
    /// Whether `value` is the sum for these members: their terms added up, in any order and
    /// with any spaces, and nothing else; 0 for none.
    [[nodiscard]] bool adds_up(const json* value, const std::vector<std::string>& members) const;
};

/// A list: slots and rules repeated for each member a user adds, such as an aircraft's
/// contact points (docs/templates.md, "Lists"). A member is an entry of the object at `at`
/// whose key fits `key` and that has the values of `where`; its kind is its value at
/// `kind_key`, `default_kind` if it has none.
struct TemplateList {
    /// The list's name, "contacts", and a member's, "contact", as `rigg add` takes it.
    std::string name;
    std::string member;
    std::string title;
    std::string description;
    std::string at;
    /// A member's key at `at`, "{name}" standing for its name: "{name}" itself, or
    /// "{name}_engine" for members called after a part of theirs.
    std::string key = "{name}";
    json where;
    std::string kind_key;
    std::string default_kind;
    /// The slots and rules of every member, whatever its kind. A slot's name is the member's
    /// name and the slot's, "nose_stiffness"; it is the variable of that name unless `at`
    /// says otherwise.
    std::vector<Slot> slots;
    std::vector<Rule> rules;
    std::vector<ListKind> kinds;
    /// The variables each member adds a term to, in the template's order.
    std::vector<ListSum> sums;

    [[nodiscard]] const ListKind* find_kind(std::string_view kind) const;
    /// The key of the member `name` at `at`.
    [[nodiscard]] std::string key_of(const std::string& name) const;
    /// The name of the member whose key is `key`, or nothing if the key does not fit.
    [[nodiscard]] std::optional<std::string> name_of(const std::string& key) const;
};

/// A member of one of a template's lists, as found in a vehicle file.
struct ListMember {
    std::string list;
    std::string name;
    std::string kind;
};

/// A scenario that comes with the template.
struct StartingScenario {
    std::string name;
    std::string file;
    std::string description;
};

struct Template {
    std::string name;
    int version = 1;
    std::string title;
    std::string description;
    /// The starting vehicle file, relative to the template's folder.
    std::string vehicle;
    std::vector<StartingScenario> scenarios;
    std::vector<Slot> slots;
    /// The factors the terms of its sums may have, in the template's order.
    std::vector<Factor> factors;
    /// Inputs whose tables hold their last value beyond their range by design, such as the
    /// height in a table of ground effect: Rigg does not narrow the envelope to them.
    std::vector<std::string> unbounded_inputs;
    /// The inputs the terms of its sums may be over, for sums that do not list their own.
    std::vector<std::string> term_inputs;
    /// The shared files it includes (docs/templates.md, "Includes"), as it names them.
    std::vector<std::string> includes;
    std::vector<Rule> rules;
    /// Its lists, in the template's order.
    std::vector<TemplateList> lists;
    /// The members of its lists in the vehicle file whose slots and rules have been added to
    /// `slots` and `rules` (Template::with_members); empty in the template itself.
    std::vector<ListMember> members;
    /// How to update files made with older versions, in order of the version reached: one
    /// for each version from 2 to `version`, or none if older files cannot be updated.
    std::vector<TemplateUpdate> updates;
    /// The methods the slots can be computed by, in the template's order.
    std::vector<TemplateMethod> methods;
    /// Inputs for the methods to start from (rigg inputs --example), null if none, and the
    /// files they name, which rigg new does not write.
    nlohmann::ordered_json example_inputs;
    std::vector<std::string> example_files;
    /// The warnings rigg check gives, in the template's order, with their limits.
    std::vector<TemplateWarning> warnings;
    /// The starting files by their paths in the template's folder: every file except
    /// template.jsonc.
    std::map<std::string, std::string> files;
    /// Where the template came from: "built in", or the folder it was read from.
    std::string origin;

    [[nodiscard]] const Slot* find_slot(std::string_view slot) const;
    [[nodiscard]] const TemplateMethod* find_method(std::string_view method) const;
    [[nodiscard]] const Factor* find_factor(std::string_view factor) const;
    /// The list whose member is called `member` ("contact"), or whose name it is ("contacts").
    [[nodiscard]] const TemplateList* find_list(std::string_view member) const;

    /// The members of its lists in a vehicle (the value of a vehicle file), in the order of
    /// the lists, and by name in each. A member of a kind the list does not have adds to
    /// `problems`, as a JSON pointer and a message, and is left out.
    [[nodiscard]] std::vector<ListMember> find_members(const json& vehicle,
                                                       std::vector<std::pair<std::string, std::string>>& problems) const;

    /// The template with the slots and rules of each member of its lists in `vehicle` added,
    /// "{name}" replaced by the member's name: what the vehicle must fit. A member whose slot
    /// would have the name of another slot adds to `problems`, and is left out.
    [[nodiscard]] Template with_members(const json& vehicle,
                                        std::vector<std::pair<std::string, std::string>>& problems) const;

    /// What a front end needs to show the template: its name, version, title, description,
    /// slots, factors, lists, starting scenarios, methods, warnings and origin.
    [[nodiscard]] json describe() const;
};

/// Reads a template from the files of its folder (template.jsonc and the starting files, by
/// their paths in the folder). `shared` holds the files it may include from beside its folder,
/// by their paths from its folder ("../shared/aircraft_airframe.jsonc"). Throws rigg::Error,
/// naming `origin` and the place, if it is not a valid template.
[[nodiscard]] Template read_template(const std::map<std::string, std::string>& files, const std::string& origin,
                                     const std::map<std::string, std::string>& shared = {});

/// The templates Rigg knows: the built-in ones, and those of the folders added.
class Catalogue {
public:
    /// The built-in templates only.
    [[nodiscard]] static Catalogue built_in();

    /// The built-in templates, those of the folders named by the environment variable
    /// RIGG_TEMPLATES (separated by ';' on Windows and ':' elsewhere) if `environment`, and
    /// those of `folders`. Throws rigg::Error as add_folder does.
    [[nodiscard]] static Catalogue load(const std::vector<std::string>& folders, const Files& files,
                                        bool environment = true);

    /// Adds the templates of a folder: each folder in it with a template.jsonc. Throws
    /// rigg::Error if one is not valid or has the name of a template already known.
    void add_folder(const std::string& folder, const Files& files);

    /// Adds a template. Throws rigg::Error if one of that name is already known.
    void add(Template t);

    [[nodiscard]] const Template* find(std::string_view name) const;

    /// The template of that name. Throws rigg::Error, with the closest name, if there is none.
    [[nodiscard]] const Template& get(std::string_view name) const;

    [[nodiscard]] const std::vector<Template>& templates() const noexcept { return templates_; }

private:
    std::vector<Template> templates_;
};

} // namespace rigg
