// Importing a vehicle's surfaces as flat plates (include/rigg/plates.hpp).

#include <rigg/error.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>
#include <rigg/plates.hpp>

#include "internal.hpp"

#include <flukt/core/error.hpp>
#include <flukt/core/units.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>

namespace rigg {

using namespace detail;

namespace {

/// What a plate's column gives, with the headings Rigg knows it by, written in lower case with
/// '_' for spaces.
struct Column {
    const char* name;
    /// For messages: "the areas".
    const char* title;
    /// The dimension's SI unit: "m^2", "m", or "" for a pure number.
    const char* unit;
    std::vector<std::string> headings;
};

const std::array<Column, 10>& columns() {
    static const std::array<Column, 10> c{{
        {"area", "the areas", "m^2", {"area", "a"}},
        {"normal_x", "the normals' x", "", {"normal_x", "nx", "n_x"}},
        {"normal_y", "the normals' y", "", {"normal_y", "ny", "n_y"}},
        {"normal_z", "the normals' z", "", {"normal_z", "nz", "n_z"}},
        {"position_x", "the positions' x", "m", {"position_x", "x", "px", "pos_x"}},
        {"position_y", "the positions' y", "m", {"position_y", "y", "py", "pos_y"}},
        {"position_z", "the positions' z", "m", {"position_z", "z", "pz", "pos_z"}},
        {"specular", "the specular fractions", "", {"specular", "specular_fraction", "rho_s"}},
        {"diffuse", "the diffuse fractions", "", {"diffuse", "diffuse_fraction", "rho_d"}},
        {"drag_coefficient", "the drag coefficients", "", {"drag_coefficient", "cd", "c_d"}},
    }};
    return c;
}

/// Columns that name a plate, which Rigg reads past.
bool label_heading(const std::string& name) {
    return name == "name" || name == "plate" || name == "label" || name == "description" || name == "surface";
}

/// The scale from a unit to the SI one of the column's dimension; rigg::Error if it is another
/// dimension.
double scale_to_si(const std::string& unit, const Column& c, const std::string& source) {
    const std::optional<flukt::Unit> u = flukt::parse_unit(unit_alias(unit));
    const std::optional<flukt::Unit> si = flukt::parse_unit(c.unit);
    if (!u) {
        throw Error(source + ": Flukt does not know the unit \"" + unit + "\" of " + c.title);
    }
    if (!u->same_dimension(*si)) {
        throw Error(source + ": " + c.title + " cannot be in \"" + unit + "\", which is not a unit of " +
                    (std::string(c.unit) == "m^2" ? "area" : "length"));
    }
    return u->scale;
}

/// A number for the file: to twelve significant digits, and whole numbers as such.
json tidy(double x) {
    const double r = round12(x);
    if (r == std::round(r) && std::abs(r) < 1e15) {
        return static_cast<long long>(r);
    }
    return r;
}

} // namespace

PlatesOptions PlatesOptions::from_json(const json& j) {
    const std::string what = "import of plates";
    PlatesOptions o;
    if (j.is_null()) {
        return o;
    }
    check_option_keys(j, {"model", "unit", "origin"}, what);
    if (const std::string given = option_text(j, "model", what); !given.empty()) {
        o.model = given;
    }
    o.unit = option_text(j, "unit", what);
    if (j.contains("origin") && !j.at("origin").is_null()) {
        const json& point = j.at("origin");
        if (!point.is_array() || point.size() != 3 ||
            !std::all_of(point.begin(), point.end(), [](const json& x) { return x.is_number(); })) {
            throw Error(what + ": \"origin\" is three numbers, [x, y, z], not " + point.dump());
        }
        for (std::size_t i = 0; i < 3; ++i) {
            o.origin[i] = point[i].get<double>();
        }
    }
    return o;
}

json PlatesResult::to_json() const {
    return {{"model", model},     {"plates", plates},           {"area", area},
            {"columns", columns}, {"conversions", conversions}, {"notes", notes}};
}

PlatesResult import_plates(const std::string& vehicle_path, const std::string& plates_path, Files& files,
                           const PlatesOptions& options) {
    // The vehicle file, and its plates model.
    const std::optional<std::string> vehicle_text = files.read(vehicle_path);
    if (!vehicle_text) {
        throw Error("cannot read the file '" + vehicle_path + "'");
    }
    jsonc::Document doc(*vehicle_text, vehicle_path);
    const json& v = doc.value();
    if (!v.is_object() || v.value("kind", json()) != "vehicle") {
        throw Error("'" + vehicle_path + "' is not a vehicle file: plates go into a vehicle file's plates model");
    }
    std::vector<std::string> models;
    if (const json* all = jsonc::lookup(v, "/setup/models"); all != nullptr && all->is_object()) {
        for (const auto& [name, model] : all->items()) {
            if (model.is_object() && model.value("type", json()) == "plates") {
                models.push_back(name);
            }
        }
    }
    if (std::find(models.begin(), models.end(), options.model) == models.end()) {
        throw Error(vehicle_path + " has no plates model \"" + options.model + "\"" +
                    (models.empty() ? std::string("; it has none") : "; its plates models are " + join(models)));
    }
    const std::string place = "/setup/models/" + jsonc::escape_token(options.model) + "/plates";

    // The plates' columns.
    std::optional<std::string> text = files.read(plates_path);
    if (!text) {
        throw Error("cannot read the file '" + plates_path + "'");
    }
    if (text->rfind("\xef\xbb\xbf", 0) == 0) {
        text->erase(0, 3);
    }
    const std::string& source = plates_path;
    std::vector<CsvRow> rows = csv_rows(*text);
    if (rows.empty()) {
        throw Error(source + ": the file is empty; a file of plates has a line of headings and a line for each plate");
    }
    const CsvRow heading_row = rows.front();
    rows.erase(rows.begin());
    if (rows.empty()) {
        throw Error(source + ": no plates, only the line of headings");
    }
    std::vector<std::string> known;
    for (const Column& c : columns()) {
        known.insert(known.end(), c.headings.begin(), c.headings.end());
    }

    // Each column's place and its scale to SI units.
    PlatesResult r;
    r.model = options.model;
    std::map<std::string, std::size_t> at;
    std::map<std::string, double> scale;
    std::map<std::string, std::string> unit_of;
    for (std::size_t i = 0; i < heading_row.cells.size(); ++i) {
        const Heading h = read_heading(heading_row.cells[i]);
        const std::string name = heading_name(h.name);
        if (label_heading(name)) {
            continue;
        }
        const auto c = std::find_if(columns().begin(), columns().end(), [&](const Column& k) {
            return std::find(k.headings.begin(), k.headings.end(), name) != k.headings.end();
        });
        if (c == columns().end()) {
            const std::string close = flukt::closest_match(name, known);
            throw Error(source + ": the column \"" + heading_row.cells[i] + "\" is not a plate's" +
                        (close.empty() ? "" : "; did you mean \"" + close + "\"?") +
                        " A plate has area, normal_x, normal_y and normal_z, and may have position_x, position_y, position_z, "
                        "specular, diffuse and drag_coefficient; a column name or label names it");
        }
        if (at.count(c->name) > 0) {
            throw Error(source + ": two columns give " + c->title + ", \"" + heading_row.cells[at[c->name]] + "\" and \"" +
                        heading_row.cells[i] + "\"");
        }
        at[c->name] = i;
        r.columns[c->name] = trim(heading_row.cells[i]);
        std::string unit = h.unit;
        if (std::string(c->unit).empty()) {
            if (!unit.empty() && unit != "1") {
                throw Error(source + ": " + c->title + " are pure numbers, without the unit \"" + unit + "\"");
            }
            scale[c->name] = 1.0;
            continue;
        }
        if (unit.empty() && !options.unit.empty()) {
            unit = std::string(c->unit) == "m^2" ? options.unit + "^2" : options.unit;
        }
        if (unit.empty()) {
            unit = c->unit;
        }
        scale[c->name] = scale_to_si(unit, *c, source);
        unit_of[c->name] = unit;
    }
    for (const char* needed : {"area", "normal_x", "normal_y", "normal_z"}) {
        if (at.count(needed) == 0) {
            std::vector<std::string> headings;
            for (const std::string& cell : heading_row.cells) {
                headings.push_back("\"" + cell + "\"");
            }
            throw Error(source + ": no column for " + std::string(needed) + "; a plate needs its area and its normal. The columns are " +
                        join(headings));
        }
    }
    const bool positions = at.count("position_x") > 0 || at.count("position_y") > 0 || at.count("position_z") > 0;
    double origin_scale = 1.0;
    if (!options.unit.empty()) {
        origin_scale = scale_to_si(options.unit, columns()[4], "the origin");
    }
    const bool moved = options.origin != std::array<double, 3>{0.0, 0.0, 0.0};

    // The plates.
    json plates = json::array();
    for (const CsvRow& row : rows) {
        const std::string line = source + ", line " + std::to_string(row.line);
        const auto value = [&](const char* name) -> std::optional<double> {
            const auto c = at.find(name);
            if (c == at.end() || c->second >= row.cells.size() || row.cells[c->second].empty()) {
                return std::nullopt;
            }
            double x = 0.0;
            if (!parse_number(row.cells[c->second], x)) {
                throw Error(line + ": " + name + " is \"" + row.cells[c->second] + "\", not a number");
            }
            return x * scale.at(name);
        };
        const std::optional<double> area = value("area");
        const std::array<std::optional<double>, 3> normal = {value("normal_x"), value("normal_y"), value("normal_z")};
        if (!area || !normal[0] || !normal[1] || !normal[2]) {
            throw Error(line + ": a plate needs its area and the three parts of its normal");
        }
        if (*area < 0.0) {
            throw Error(line + ": the area is negative");
        }
        if (*normal[0] == 0.0 && *normal[1] == 0.0 && *normal[2] == 0.0) {
            throw Error(line + ": the normal is zero");
        }
        json plate = {{"area", tidy(*area)}, {"normal", {tidy(*normal[0]), tidy(*normal[1]), tidy(*normal[2])}}};
        if (positions || moved) {
            json position = json::array();
            for (std::size_t k = 0; k < 3; ++k) {
                const std::optional<double> x = value(columns()[4 + k].name);
                position.push_back(tidy(x.value_or(0.0) + options.origin[k] * origin_scale));
            }
            plate["position"] = position;
        }
        const std::optional<double> specular = value("specular");
        const std::optional<double> diffuse = value("diffuse");
        const std::optional<double> drag = value("drag_coefficient");
        if ((specular && (*specular < 0.0 || *specular > 1.0)) || (diffuse && (*diffuse < 0.0 || *diffuse > 1.0)) ||
            specular.value_or(0.0) + diffuse.value_or(0.0) > 1.0) {
            throw Error(line + ": the specular and diffuse fractions are each from 0 to 1, together at most 1");
        }
        if (drag && *drag < 0.0) {
            throw Error(line + ": the drag coefficient is negative");
        }
        for (const auto& [key, x] : {std::pair{"specular", specular}, std::pair{"diffuse", diffuse}, std::pair{"drag_coefficient", drag}}) {
            if (x) {
                plate[key] = tidy(*x);
            }
        }
        r.area += *area;
        plates.push_back(std::move(plate));
    }
    r.plates = plates.size();

    for (const auto& [name, unit] : unit_of) {
        if (scale.at(name) != 1.0 && (name == "area" || name == "position_x")) {
            r.conversions.push_back(std::string(name == "area" ? "the areas" : "the positions") + " from " + unit + " to " +
                                    (name == "area" ? "m^2" : "m"));
        }
    }
    if (moved) {
        r.conversions.push_back("the positions from the file's origin, at (" + number(options.origin[0]) + ", " +
                                number(options.origin[1]) + ", " + number(options.origin[2]) + ")" +
                                (options.unit.empty() ? " m" : " " + options.unit) + " from the body's reference point");
    }
    if (!positions && !moved) {
        r.notes.push_back("the file gives no positions, so the plates' forces act at the body's reference point");
    }
    if (const json* axis = jsonc::lookup(v, "/setup/models/" + jsonc::escape_token(options.model) + "/axis");
        axis != nullptr && !axis->is_null()) {
        r.notes.push_back("the model " + options.model + " turns its plates about an axis: their normals and positions are "
                          "those at an angle of zero");
    }

    doc.set(place, plates);
    files.write(vehicle_path, doc.text());
    return r;
}

} // namespace rigg
