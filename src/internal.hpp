#pragma once

// What the library's own sources share and the public headers do not show: opening a design
// for editing and filling its slots (src/slots.cpp), and the built-in methods
// (src/generate.cpp).

#include <rigg/design.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>
#include <rigg/slots.hpp>
#include <rigg/templates.hpp>

#include "rocket.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rigg::detail {

/// A vehicle file made from a template, opened for editing.
struct Design {
    jsonc::Document doc;
    /// The template with the slots and rules of the members of its lists in the file added
    /// (Template::with_members).
    std::shared_ptr<const Template> t;
    /// The template itself.
    const Template* base;
    std::string folder;
};

/// The text with every "{name}" replaced by `name`; and the same in every text of a value,
/// its keys included.
[[nodiscard]] std::string with_name(std::string text, const std::string& name);
[[nodiscard]] json with_name(const json& value, const std::string& name);
[[nodiscard]] nlohmann::ordered_json with_name(const nlohmann::ordered_json& value, const std::string& name);

/// Opens a vehicle file made from a template. Throws rigg::Error saying why if it cannot be
/// read, is not made from a template, or its template is unknown.
[[nodiscard]] Design open_design(const std::string& path, const Catalogue& catalogue, const Files& files);

/// The template's slot of that name. Throws rigg::Error, with the closest name, if none.
[[nodiscard]] const Slot& find_slot(const Template& t, const std::string& name);

/// The slot's name if it is a variable of the setup, as most slots are; empty otherwise.
[[nodiscard]] std::string slot_variable(const Slot& slot);

/// The places to fill a slot at: in the setup, a mode, or a phase of every profile with it.
[[nodiscard]] std::vector<std::string> fill_places(const json& v, const Slot& slot, const FillPlace& where);

/// The variables of the mode or phase a place belongs to ("/modes/parachute/variables").
[[nodiscard]] std::string place_variables(const std::string& place, const Slot& slot);

/// Checks that `value` can fill the slot at a place. Returns the table's definition if the
/// value names a table.
std::optional<json> check_value(const json& v, const Slot& slot, const json& value, const std::string& variables);

/// The range of each input of a table, from its axes.
using Ranges = std::vector<std::pair<std::string, std::pair<double, double>>>;

/// Narrows the vehicle's envelope for each input of a table to its range, where it is wider
/// (not for time, whose tables end at burnout on purpose).
std::vector<std::string> narrow_envelope(jsonc::Document& doc, const Ranges& ranges, const std::string& id,
                                         const std::vector<std::string>& skip = {});

/// Fills the slot in the open document; validates everything before it changes anything.
FillResult fill_in(Design& d, const Slot& slot, const json& value, const FillPlace& where, const Files& files,
                   std::optional<Ranges> known_ranges = std::nullopt);

/// What is wrong with a table's inputs for a slot: they must be the slot's inputs in order, or
/// for a slot over any of its inputs (and a sum's terms) some of them, each once. Empty if
/// they suit.
[[nodiscard]] std::string inputs_problem(const json& table_inputs, const Slot& slot);

/// One term of a sum of terms, as Rigg reads it: a number, a variable (usually a table), or a
/// factor of the template's times a variable.
struct Term {
    /// As written, without the spaces around it.
    std::string text;
    std::string factor;
    std::string name;
    std::optional<double> number;
    /// False for a term Rigg cannot read, such as one with brackets.
    bool read = true;
};

/// An expression split at its additions outside brackets, as written: "a + b * (c + d)" gives
/// "a " and " b * (c + d)".
[[nodiscard]] std::vector<std::string> sum_terms(const std::string& expression);

/// The terms of a sum: the expression split at its additions. "0" is a sum of no terms.
[[nodiscard]] std::vector<Term> parse_sum(const std::string& expression, const Template& t);

/// The text of a term, "q_hat * lift_q", and of a sum of terms ("0" for none).
[[nodiscard]] std::string term_text(const std::string& factor, const std::string& name);
[[nodiscard]] std::string sum_text(const std::vector<Term>& terms);

/// A line of a CSV file: its cells, without the spaces around them, and its number (from 1).
struct CsvRow {
    std::vector<std::string> cells;
    int line = 0;
};

/// The lines of a CSV file, as Flukt reads tables: without empty lines and comments (lines
/// starting with '#'), and without empty cells at the ends of lines.
[[nodiscard]] std::vector<CsvRow> csv_rows(const std::string& text);

/// A heading of a CSV file's column as Rigg compares it: in lower case, with '_' for spaces and
/// dashes.
[[nodiscard]] std::string heading_name(std::string_view text);
/// The unit Flukt writes for one that data files write in other ways: "C", "knots", "mb".
[[nodiscard]] std::string unit_alias(const std::string& unit);
/// A column's heading: its name, and the unit it gives in brackets ("pressure (hPa)",
/// "pressure [hPa]"), if any.
struct Heading {
    std::string name;
    std::string unit;
};
[[nodiscard]] Heading read_heading(const std::string& cell);

/// Checks that an object of options from a front end has only known keys; rigg::Error, naming
/// `what` and the closest key, for another.
void check_option_keys(const json& j, const std::vector<std::string>& known, const std::string& what);
/// An option's text, empty if not given; rigg::Error if it is not text.
[[nodiscard]] std::string option_text(const json& j, const char* key, const std::string& what);
/// An option that is true or false, false if not given.
[[nodiscard]] bool option_flag(const json& j, const char* key, const std::string& what);

/// A table of any number of inputs: its axes, and its values with the last input's varying
/// fastest, as Flukt lays them out.
struct TableN {
    /// The columns read: the inputs', in the axes' order, and the values'.
    std::vector<std::string> input_columns;
    std::string value_column;
    std::vector<std::vector<double>> axes;
    std::vector<double> values;
};

/// Reads a CSV table of `inputs` (if empty, the columns named like one of `allowed`, in the
/// columns' order): for one input, two columns, as read_csv_table; for two, a grid as Flukt
/// reads one (a corner cell and the second input's points in the first row, the first input's
/// in the first column) or columns; for more, a column for each input and one of values, with
/// a row for each point of the grid, in any order. Columns are found by the inputs' names, in
/// full ("aero.alpha") or their last part ("alpha"); inputs not found are in the first columns,
/// in order, if those found are where that order puts them. The values' column is `value_column`, or
/// the one named `preferred`, or the only one left. Fills `inputs` if it was empty. Throws
/// rigg::Error naming `source` and the line for anything else.
[[nodiscard]] TableN read_table(const std::string& text, const std::string& source, std::vector<std::string>& inputs,
                                const std::vector<std::string>& allowed, const std::string& input_column,
                                const std::string& value_column, const std::string& preferred);

/// The ranges of a table's inputs, from the table written in place or its file (CSV or
/// JSON); nothing if they cannot be read.
[[nodiscard]] std::optional<Ranges> table_ranges(const json& def, const std::string& folder, const Files& files);

/// The vehicle's reference area or length ("reference_area", "m^2"). Throws rigg::Error if it
/// is not a number.
[[nodiscard]] double vehicle_reference(const json& v, const char* key, const char* unit);

/// The text without spaces, tabs and carriage returns at its ends.
[[nodiscard]] std::string trim(std::string_view s);
/// A finite number written in full, with '.' as the decimal point.
[[nodiscard]] bool parse_number(std::string_view text, double& out);
/// The text in lower case (ASCII).
[[nodiscard]] std::string lower(std::string s);

/// x to twelve significant digits.
[[nodiscard]] double round12(double x);
/// A number for a message.
[[nodiscard]] std::string number(double x);
/// "a, b and c".
[[nodiscard]] std::string join(const std::vector<std::string>& items, const std::string& last_separator = " and ");
/// A variable's name: letters, digits, '_' and '.', not starting with a digit or a dot.
[[nodiscard]] bool is_name(const std::string& s);

/// One thing a built-in method computes.
struct MethodOutput {
    enum class Kind {
        table,       ///< A table over `input`.
        expression,  ///< An expression of other outputs (`needs`) and the vehicle's variables.
        number
    };
    std::string name;
    Kind kind = Kind::table;
    std::string input;
    std::string unit;
    std::string description;
    /// The other outputs an expression refers to, as {name} in it.
    std::vector<std::string> needs;
};

/// A method Rigg has built in (docs/methods.md).
struct BuiltinMethod {
    std::string name;
    std::string title;
    std::vector<MethodOutput> outputs;
    /// The inputs' keys it reads, for the record of what it was made from.
    std::vector<std::string> uses;
    bool reference_area = false;
    bool reference_length = false;
    /// What the inputs must have for it.
    rocket::Needs needs;

    [[nodiscard]] const MethodOutput* find_output(std::string_view output) const;
};

[[nodiscard]] const std::vector<BuiltinMethod>& builtin_methods();
[[nodiscard]] const BuiltinMethod* find_builtin_method(std::string_view name);

/// Whether what a method made is up to date: "up to date"; "outdated", made from other
/// inputs; "changed", a variable or file changed since; "missing", one is gone; "unknown",
/// a method the template does not have.
struct GeneratedStatus {
    std::string method;
    std::string state;
    std::vector<std::string> details;

    [[nodiscard]] json to_json() const;
};

/// The status of each method the extension has a record of.
[[nodiscard]] std::vector<GeneratedStatus> generated_status(const json& vehicle, const Extension& e, const Template& t,
                                                            const std::string& folder, const Files& files);

/// One limit of a built-in warning.
struct WarningSetting {
    std::string name;
    /// Its unit, for a number; empty for a name, such as a phase's.
    std::string unit;
    json default_value;
};

/// A warning Rigg has built in (docs/user_guide.md, "Warnings").
struct BuiltinWarning {
    std::string name;
    std::string title;
    /// The slots it reads.
    std::vector<std::string> slots;
    std::vector<WarningSetting> settings;
    /// Whether it needs a flight (rigg check --run).
    bool flies = false;
};

[[nodiscard]] const std::vector<BuiltinWarning>& builtin_warnings();
[[nodiscard]] const BuiltinWarning* find_builtin_warning(std::string_view name);

/// A warning's limits: the warning's defaults, changed by `given` (true, or an object of
/// limits) over `base`. Throws flukt::ConfigError at `where` for limits it does not have.
[[nodiscard]] json warning_settings(const BuiltinWarning& w, const json& given, const json& base, const std::string& where);

/// The warnings for a design: the template's, changed or turned off by the extension's
/// `warnings`. Mistakes in those are problems.
[[nodiscard]] std::vector<TemplateWarning> design_warnings(const Template& t, const json& extension_warnings,
                                                           std::vector<Problem>& problems);

/// What a flight of rigg check --run notes for the warnings that read it.
struct RunNotes {
    /// The phases whose start and end it notes: the speed leaving the rail, the rate of a
    /// balloon's ascent, the time a satellite takes to detumble.
    std::vector<std::string> phases;
    /// A variable whose largest magnitude it notes, in the phases given (in all, if none), from
    /// `settle` seconds after each begins.
    struct Maximum {
        std::string variable;
        std::vector<std::string> phases;
        double settle = 0.0;
    };
    std::vector<Maximum> maxima;
    /// Whether it notes the period of the orbit it starts on.
    bool orbit = false;
};

/// What a flight is to note for `warnings`, for the vehicle `vehicle` made from `t`.
[[nodiscard]] RunNotes run_notes(const std::vector<TemplateWarning>& warnings, const Template& t, const json& vehicle);

/// What one warning found: "ok", "warning" or "not checked", and what it means.
struct WarningResult {
    std::string warning;
    std::string title;
    std::string state;
    std::string message;
    std::optional<double> value;

    [[nodiscard]] json to_json() const;
};

/// Checks the design against its warnings: from the slots' tables in the vehicle's setup,
/// and the flights in Flukt's report (rigg check's "flukt"), if it ran them.
[[nodiscard]] std::vector<WarningResult> check_warnings(const std::vector<TemplateWarning>& warnings, const json& vehicle,
                                                        const Template& t, const std::string& folder, const Files& files,
                                                        const json& flukt_report);

} // namespace rigg::detail
