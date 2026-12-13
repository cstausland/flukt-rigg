#pragma once

// Importing a sounding into a scenario: the wind and the air over the altitude at one place,
// as a weather balloon measures them or a forecast gives them, from a CSV file into the
// scenario's wind and atmosphere (docs/user_guide.md, "Importing a sounding"). It edits the
// scenario in place.

#include <rigg/slots.hpp>

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace rigg {

class Files;

struct SoundingOptions {
    /// The start of the names of the tables' files, data/<id>_wind_north.csv and the others;
    /// from the sounding file's name if empty.
    std::string id;
    /// The column of each quantity, by the quantity: "height", "pressure", "temperature",
    /// "speed" and "direction" of the wind, or its "north" and "east" parts. A quantity not
    /// given here is found by its column's heading (docs/user_guide.md lists the headings).
    std::map<std::string, std::string> columns;
    /// The unit of each quantity, by the quantity, as Flukt writes units ("ft", "hPa", "degC",
    /// "kt"). For a quantity not given here: the unit in its column's heading, as in
    /// "pressure (hPa)", "pressure [hPa]" or "pressure_hPa"; else the SI unit, and degrees for
    /// the direction.
    std::map<std::string, std::string> units;
    /// Whether the heights are geopotential, as many soundings give them. Rigg converts them to
    /// geometric altitudes.
    bool geopotential = false;
    /// Where the tables go: in the scenario if they have at most ten points, else in files
    /// beside it; or as chosen.
    ImportOptions::Place place = ImportOptions::Place::automatic;
    /// Replace the tables' files if they are there already.
    bool overwrite = false;

    /// From the options as the front ends give them, each optional: "id", "columns" and
    /// "units" (objects by quantity), "geopotential", "place" ("automatic", "inline" or
    /// "file") and "overwrite". Throws rigg::Error for other keys or values of the wrong kind.
    [[nodiscard]] static SoundingOptions from_json(const json& j);
};

struct SoundingResult {
    std::string id;
    /// The rows of the sounding read, and the range of their altitudes (m).
    std::size_t points = 0;
    double bottom = 0.0;
    double top = 0.0;
    /// Whether it gave the wind, and the air (its pressure and temperature).
    bool wind = false;
    bool air = false;
    /// The column read for each quantity.
    std::map<std::string, std::string> columns;
    /// The scenario's variables set, and the files written (relative to the scenario).
    std::vector<std::string> variables;
    std::vector<std::string> files;
    /// What was converted, what changed in the scenario besides its variables, and what a
    /// user should know, for people.
    std::vector<std::string> conversions;
    std::vector<std::string> changes;
    std::vector<std::string> notes;

    /// {"id", "points", "bottom", "top", "wind", "air", "columns", "variables", "files",
    /// "conversions", "changes", "notes"}.
    [[nodiscard]] json to_json() const;
};

/// Imports the sounding in the CSV file `sounding_path` into the scenario at `scenario_path`.
/// The sounding has a column of heights and, in any order, the wind's speed and direction (the
/// direction it blows from, clockwise from north) or its north and east parts, and if it has
/// them, the air's pressure and temperature. Rows may come in any order of height; a cell that
/// is empty or not a number is missing. Rigg writes:
/// - the wind's north and east parts as tables of geo.altitude, the scenario's variables
///   wind_north and wind_east, and makes the scenario's wind Flukt's `ned` wind of them,
///   unless it reads them already;
/// - the pressure and the temperature as the variables sounding_pressure and
///   sounding_temperature, joined above the sounding's top to the US Standard Atmosphere 1976,
///   and makes the scenario's atmosphere Flukt's `custom` atmosphere of them, unless it reads
///   them already.
/// Throws rigg::Error, saying why, if the files or the options do not suit; nothing is
/// written then.
SoundingResult import_sounding(const std::string& scenario_path, const std::string& sounding_path, Files& files,
                               const SoundingOptions& options = {});

} // namespace rigg
