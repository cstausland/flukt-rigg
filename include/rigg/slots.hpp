#pragma once

// Filling a design's slots: pointing a slot at a table or a number, in the setup or in a mode
// or a phase, and importing a table given in another convention (docs/user_guide.md and
// docs/templates.md, "Importing tables"). Each edits the vehicle file in place.

#include <rigg/templates.hpp>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace rigg {

class Files;

/// Where a slot is filled: the setup (all empty), a mode, or a phase. A phase is named by its
/// name, in every profile that has one of that name, or in one profile only.
struct FillPlace {
    std::string mode;
    std::string phase;
    std::string profile;

    /// From {"phase", "profile", "mode"}, each optional. Throws rigg::Error for other keys.
    [[nodiscard]] static FillPlace from_json(const json& j);
};

/// What filling a slot changed.
struct FillResult {
    /// The places set or removed, as JSON pointers.
    std::vector<std::string> places;
    /// Other changes, for people: the envelope narrowed to the table's range.
    std::vector<std::string> changes;

    /// {"places": [...], "changes": [...]}.
    [[nodiscard]] json to_json() const;
};

/// Fills a slot of the vehicle file at `path` with `value`: the ID of a table among the
/// variables (of the mode or phase, or of the setup), the name of a variable that holds a
/// number or an expression, or a number. A table must be over the slot's inputs. A sum of
/// terms is filled with the sum, such as "lift_basic + q_hat * lift_q", each of whose terms
/// Rigg checks. When a table fills a slot, the vehicle's envelope for each of its inputs but
/// time is narrowed to the table's range, where it is wider. Throws rigg::Error, saying why,
/// if the slot, the place or the value does not suit; the file is then left as it was.
FillResult fill(const std::string& path, const std::string& slot, const json& value, const Catalogue& catalogue,
                Files& files, const FillPlace& where = {});

/// Removes a mode's or a phase's own filling of a slot, so that it takes the setup's again.
FillResult unfill(const std::string& path, const std::string& slot, const Catalogue& catalogue, Files& files,
                  const FillPlace& where);

/// The convention a table is given in. Every field has the template's convention as its
/// default, so an empty Convention converts nothing.
struct Convention {
    /// The values' unit, as Flukt writes units ("1/deg", "mm", "lbf", "kg mm^2"); empty for the
    /// slot's own.
    std::string unit;
    /// The input's unit ("ms"), for a table of one input; empty for Flukt's own, the SI unit.
    std::string input_unit;
    /// Each input's unit, by the input's name in full ("aero.alpha") or its last part
    /// ("alpha"), for tables of several inputs.
    std::map<std::string, std::string> input_units;
    /// The inputs, and the factor of a term, whose sign the table has the other way round from
    /// the template's convention, by name as for `input_units`: an aileron positive to the left.
    std::vector<std::string> negate;
    /// For coefficients: the reference area (m^2) and length (m) they were given for; the
    /// vehicle's if not set. `reference_length` is the length of a template with one, as the
    /// rocket's; `reference_lengths` those of a template with several, by the slot that holds
    /// each ("reference_span", "reference_chord").
    std::optional<double> reference_area;
    std::optional<double> reference_length;
    std::map<std::string, double> reference_lengths;
    /// For damping and rate coefficients: k in "per omega L / (k V)", 2 as in Flukt or 1.
    double rate_divisor = 2.0;
    /// For positions: where they are measured from, as a distance (m) aft of the vehicle's
    /// reference point, and whether they count forward from there.
    double origin = 0.0;
    bool forward = false;
};

struct ImportOptions {
    /// The slot the table is for: a slot of tables, or a sum of terms, for one of its terms.
    std::string slot;
    /// The variables the table is over, in the order of its axes. For a slot over given inputs,
    /// empty or those; for a slot over any of its inputs, and a sum's terms, empty to take the
    /// columns named like them.
    std::vector<std::string> inputs;
    /// For a term of a sum: the template's factor it multiplies the table by ("q_hat",
    /// "elevator"); empty for none.
    std::string factor;
    /// The table's ID among the variables; from the file's name if empty.
    std::string id;
    /// The columns to read: the input's (the first if empty), and the values' (the column
    /// named like the slot, or the second of two, if empty).
    std::string input_column;
    std::string value_column;
    Convention convention;
    /// Flukt's "out_of_range" for the table: "clamp", "linear" or "error".
    std::string out_of_range = "clamp";
    /// Where the table goes: in the vehicle file if it has at most ten points, else in a file
    /// data/<id>.csv beside it; or as chosen.
    enum class Place { automatic, inline_table, file };
    Place place = Place::automatic;
    /// Replace a table of the same ID, and its file.
    bool overwrite = false;
    /// Also fill the slot with the table, at `where`; for a sum, add the term to it (or replace
    /// the term of the table's ID).
    bool fill = false;
    FillPlace where;

    /// From the options as the front ends give them, each optional but "slot": "slot",
    /// "inputs" (a list of names), "factor", "id", "column", "input_column", "unit",
    /// "input_unit" (a unit, or an object of units by input), "negate" (a list of names),
    /// "reference_area", "reference_length", "reference_span" and "reference_chord" (numbers in
    /// m^2 and m, or text with a unit: "200 cm^2"), "per" ("L/V" or "L/(2V)"), "origin" (a
    /// number in m, or text with a unit), "forward", "out_of_range", "place" ("automatic",
    /// "inline" or "file"), "overwrite", "fill", "phase", "profile" and "mode". Throws
    /// rigg::Error for other keys or values of the wrong kind.
    [[nodiscard]] static ImportOptions from_json(const json& j);
};

struct ImportResult {
    std::string id;
    /// The data file written, relative to the vehicle file; empty for a table written in it.
    std::string file;
    std::size_t points = 0;
    /// The table's first input, and its range.
    std::string input;
    double input_min = 0.0;
    double input_max = 0.0;
    /// Each input and its range, in the order of the table's axes.
    std::vector<std::string> inputs;
    std::vector<std::pair<double, double>> ranges;
    /// For a term: its text in the sum, "q_hat * lift_q".
    std::string term;
    /// What was converted, for people ("values from 1/deg to 1/rad").
    std::vector<std::string> conversions;
    /// What filling the slot changed, if asked to.
    FillResult filled;

    /// {"id", "file", "points", "input", "input_min", "input_max", "inputs" (a list of
    /// {"input", "min", "max"}), "term", "conversions", "filled"}.
    [[nodiscard]] json to_json() const;
};

/// Imports the table in `table_path` (CSV, as Flukt reads tables: a header, comments after
/// '#'; for two inputs a grid or columns, for more columns) into the vehicle file at `path`
/// for a slot or a term of a sum: converts it from `options.convention` to the template's,
/// and adds it under its ID among the setup's variables, with a comment saying where it came
/// from and what was converted. Throws rigg::Error, saying why, if the table or the options do
/// not suit; nothing is written then.
ImportResult import_table(const std::string& path, const std::string& table_path, const Catalogue& catalogue,
                          Files& files, const ImportOptions& options);

/// A quantity written as "<number> [unit]", such as "200 cm^2", in the unit `target` ("m^2");
/// a number without a unit is in `default_unit` (the target's if empty). Throws rigg::Error,
/// naming `what`, for text that is not a number with a unit of the target's dimension.
[[nodiscard]] double parse_quantity(const std::string& text, const std::string& target, const std::string& default_unit = {},
                                    const std::string& what = "the quantity");

/// A table of one input: its points, in order.
struct Table1 {
    std::vector<double> inputs;
    std::vector<double> values;
    /// The columns read.
    std::string input_column;
    std::string value_column;
};

/// Reads two columns of a CSV table: the input's (the first if `input_column` is empty) and
/// the values' (if empty: the column named `preferred`, or else the second of two). Throws
/// rigg::Error naming `source` and the line for anything that is not a table of numbers with
/// inputs that increase.
[[nodiscard]] Table1 read_csv_table(const std::string& text, const std::string& source, const std::string& input_column,
                                    const std::string& value_column, const std::string& preferred = {});

} // namespace rigg
