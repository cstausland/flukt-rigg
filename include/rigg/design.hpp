#pragma once

// Designs: a vehicle file made from a template, and the scenarios that fly it. The Flukt files
// are all there is; Rigg's own data is the extension flukt.rigg in the vehicle file, which
// names the template (docs/templates.md, "The extension"). This header opens and checks
// designs, writes new ones from a template, and adopts files written by hand.

#include <rigg/templates.hpp>

#include <optional>
#include <string>
#include <vector>

namespace rigg {

class Files;

/// The name of Rigg's extension, and where it is in a file.
inline constexpr const char* extension_name = "flukt.rigg";
inline constexpr const char* extension_pointer = "/extensions/flukt.rigg";

/// The extension flukt.rigg: the template a vehicle file was made from, and for a design
/// whose tables Rigg's methods make, their inputs and the records of what they made
/// (docs/templates.md, "The extension").
struct Extension {
    std::string template_name;
    int version = 0;
    /// The methods' inputs: the rocket's parts, its motor and its finish. Null if none.
    json inputs;
    /// The records of what the methods made, by method. Null if none.
    json generated;
    /// The warnings' settings: false for none, or an object that changes their limits. Null
    /// for the template's.
    json warnings;

    /// {"template": ..., "version": ...}, the extension of a new design.
    [[nodiscard]] json to_json() const;
};

/// Something wrong with a file, or worth knowing about it, and where.
struct Problem {
    /// A JSON pointer into the file; empty for the whole file.
    std::string at;
    std::string message;

    /// The place as Flukt names places: "setup.models.aerodynamics.cn".
    [[nodiscard]] std::string where() const;
    [[nodiscard]] json to_json() const;
};

/// How one place in a vehicle file fills a slot.
struct SlotFill {
    enum class Kind {
        table,         ///< The name of a table among the variables.
        inline_table,  ///< A table written in place.
        number,        ///< A number, or the name of a variable that is one.
        expression,    ///< An expression, which Rigg does not check.
        other,         ///< Another kind of variable, such as a Lua function.
        missing,       ///< Not there.
        removed,       ///< Removed by a mode or a phase (null).
        sum            ///< A sum of terms, for a slot that is one: see `terms`.
    };

    /// One term of a sum of terms.
    struct TermFill {
        /// As written: "q_hat * lift_q".
        std::string term;
        /// The template's factor it has, if any.
        std::string factor;
        /// "table", "inline_table", "number", "expression", or "unread" for a term Rigg cannot read.
        std::string kind;
        std::string table;
        std::string file;
    };

    std::string slot;
    /// Where, as a JSON pointer.
    std::string at;
    /// Empty for the vehicle's setup; "mode parachute"; "profile nominal, phase coast".
    std::string context;
    Kind kind = Kind::missing;
    /// The table's ID, for a table (or the name of the variable a number is in).
    std::string table;
    /// The table's file, if it has one.
    std::string file;
    /// For a sum of terms: its terms.
    std::vector<TermFill> terms;

    [[nodiscard]] json to_json() const;
};

/// How a vehicle fits a template.
struct Fit {
    /// Why the vehicle does not fit; empty if it fits.
    std::vector<Problem> problems;
    /// What Rigg leaves unchecked, such as a slot filled by an expression.
    std::vector<Problem> notes;
    /// How each slot is filled, in the order of the template's slots, then the slots of the
    /// members of its lists.
    std::vector<SlotFill> slots;
    /// The members of the template's lists the vehicle has (docs/templates.md, "Lists").
    std::vector<ListMember> members;

    [[nodiscard]] bool fits() const noexcept { return problems.empty(); }
    [[nodiscard]] json to_json() const;
};

/// Reads the extension flukt.rigg of a file (its value, without comments). Nothing if the
/// file has none. A wrong extension adds to `problems` and gives what could be read.
[[nodiscard]] std::optional<Extension> read_extension(const json& file, std::vector<Problem>& problems);

/// Checks a vehicle against a template: the value of a vehicle file, or of a configuration
/// with its vehicle written in it. Rules and slots under "/setup" are checked in the setup,
/// and in every mode and phase that changes the same place; so are those of each member of
/// the template's lists the vehicle has.
[[nodiscard]] Fit check_fit(const Template& t, const json& vehicle);

struct CheckOptions {
    /// Also check the files with Flukt: a vehicle file and its check cases, or a scenario.
    bool flukt = true;
    /// Also run the scenario, or the vehicle file's check cases (with `flukt`).
    bool run = false;
};

/// Opens a vehicle file or a scenario and says what Rigg understands of it, as JSON (the
/// format is in docs/user_guide.md): which file holds the vehicle, whether Flukt accepts the
/// files, the template, whether the vehicle fits it and how its slots are filled. For a file
/// without the extension, it gives the templates the file fits. Throws rigg::Error if the file
/// cannot be read or is not JSONC.
[[nodiscard]] json check(const std::string& path, const Catalogue& catalogue, const Files& files,
                         const CheckOptions& options = {});

struct NewOptions {
    /// The vehicle's name; the template's if empty.
    std::string name;
    /// Replace files that are there already.
    bool overwrite = false;
};

/// Writes a template's starting files into `folder`: its vehicle file (with the extension),
/// its scenarios and its tables. Returns the paths written. Throws rigg::Error, listing them,
/// if files are there already, unless `options.overwrite`.
std::vector<std::string> create(const Template& t, const std::string& folder, Files& files,
                                const NewOptions& options = {});

/// What updating a vehicle file to the latest version of its template changed.
struct UpdateResult {
    int from = 0;
    int to = 0;
    /// What changed, for people: what each version brought, and each place changed.
    std::vector<std::string> changes;

    /// {"from", "to", "changes"}.
    [[nodiscard]] json to_json() const;
};

/// Updates a vehicle file made with an older version of its template to the template's
/// version, by the template's updates (docs/templates.md, "Versions"): each changes only the
/// places it names, so the rest of the file, comments included, stays as it was. Throws
/// rigg::Error, saying why, if the file is not made from a template, is up to date, has been
/// changed where an update needs it, or does not fit the template afterwards; nothing is
/// written then.
UpdateResult update(const std::string& path, const Catalogue& catalogue, Files& files);

/// Marks a vehicle file written by hand as made from `t`, by adding the extension. Throws
/// rigg::Error, listing why, if the file does not fit the template or already has one. Only
/// the extension is added: the rest of the file stays as it was, comments included.
void adopt(const std::string& path, const Template& t, Files& files);

} // namespace rigg
