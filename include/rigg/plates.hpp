#pragma once

// Importing a vehicle's surfaces as flat plates: a CSV file of plates, one row each, into a
// `plates` model of a vehicle file, in the units and from the origin given (docs/templates.md,
// "spacecraft.satellite"). It edits the vehicle file in place.

#include <rigg/slots.hpp>

#include <array>
#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace rigg {

class Files;

struct PlatesOptions {
    /// The `plates` model the plates go into.
    std::string model = "surfaces";
    /// The unit of the positions, as Flukt writes units ("mm", "in"), and of the areas, in its
    /// square, for columns whose headings give no unit of their own. Metres if empty.
    std::string unit;
    /// Where the file's positions are measured from: the point's position in the body axes,
    /// from the body's reference point, in `unit`.
    std::array<double, 3> origin{0.0, 0.0, 0.0};

    /// From the options as the front ends give them, each optional: "model", "unit" and
    /// "origin" ([x, y, z]). Throws rigg::Error for other keys or values of the wrong kind.
    [[nodiscard]] static PlatesOptions from_json(const json& j);
};

struct PlatesResult {
    std::string model;
    /// The plates read, and their area in all (m^2).
    std::size_t plates = 0;
    double area = 0.0;
    /// The column read for each of a plate's numbers: "area", "normal_x", "position_x",
    /// "specular", "diffuse", "drag_coefficient" and so on.
    std::map<std::string, std::string> columns;
    /// What was converted, and what a user should know, for people.
    std::vector<std::string> conversions;
    std::vector<std::string> notes;

    /// {"model", "plates", "area", "columns", "conversions", "notes"}.
    [[nodiscard]] json to_json() const;
};

/// Imports the plates in the CSV file `plates_path` into the `plates` model of the vehicle file
/// at `vehicle_path`, replacing its plates. The file has a line of headings and a line for each
/// plate: its area, its outward normal (normal_x, normal_y, normal_z) and, if given, its
/// position (position_x, position_y, position_z), the fractions of light it reflects like a
/// mirror (specular) and diffusely (diffuse), and its drag coefficient (drag_coefficient). A
/// heading may give its unit, as "area (cm^2)". Throws rigg::Error, saying why, if the files or
/// the options do not suit; nothing is written then.
PlatesResult import_plates(const std::string& vehicle_path, const std::string& plates_path, Files& files,
                           const PlatesOptions& options = {});

} // namespace rigg
