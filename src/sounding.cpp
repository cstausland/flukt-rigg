// Importing a sounding into a scenario (include/rigg/sounding.hpp).

#include <rigg/error.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>
#include <rigg/sounding.hpp>

#include "internal.hpp"

#include <flukt/core/error.hpp>
#include <flukt/core/units.hpp>
#include <flukt/models/physics.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

namespace rigg {

using namespace detail;

namespace {

/// The quantities a sounding gives, with the headings Rigg knows them by, written in lower
/// case with '_' for spaces.
struct Quantity {
    const char* name;
    /// For messages: "the heights".
    const char* title;
    /// The unit Rigg converts to, and the one a column without a unit is in.
    const char* unit;
    std::vector<std::string> headings;
};

const std::array<Quantity, 7>& quantities() {
    static const std::array<Quantity, 7> q{{
        {"height", "the heights", "m",
         {"height", "altitude", "alt", "hght", "z", "geopotential_height", "geometric_height", "gph"}},
        {"pressure", "the pressure", "Pa", {"pressure", "pres", "press", "p"}},
        {"temperature", "the temperature", "K", {"temperature", "temp", "tmp", "t", "air_temperature"}},
        {"speed", "the wind's speed", "m/s", {"speed", "wind_speed", "windspeed", "wspd", "sknt", "ws"}},
        {"direction", "the wind's direction", "deg", {"direction", "wind_direction", "winddirection", "drct", "wdir", "wd"}},
        {"north", "the wind's north part", "m/s", {"north", "wind_north", "v", "v_wind", "vwind"}},
        {"east", "the wind's east part", "m/s", {"east", "wind_east", "u", "u_wind", "uwind"}},
    }};
    return q;
}

const Quantity* find_quantity(const std::string& name) {
    for (const Quantity& q : quantities()) {
        if (name == q.name) {
            return &q;
        }
    }
    return nullptr;
}

const Quantity& known_quantity(const std::string& name, const std::string& what) {
    if (const Quantity* q = find_quantity(name)) {
        return *q;
    }
    std::vector<std::string> names;
    for (const Quantity& q : quantities()) {
        names.emplace_back(q.name);
    }
    const std::string close = flukt::closest_match(name, names);
    throw Error(what + ": a sounding has no quantity \"" + name + "\"" + (close.empty() ? "" : "; did you mean \"" + close + "\"?") +
                " Its quantities are " + join(names) + ".");
}

/// A heading as Rigg compares it: in lower case, with '_' for spaces and dashes.
std::string heading_name(std::string_view text) {
    std::string out = lower(trim(text));
    for (char& c : out) {
        if (c == ' ' || c == '-') {
            c = '_';
        }
    }
    return out;
}

/// The units soundings write in ways Flukt does not: "C", "knots", "mb".
std::string unit_alias(const std::string& unit) {
    const std::string u = trim(unit);
    const std::string l = lower(u);
    if (l == "c" || l == "degc" || l == "deg_c" || l == "deg c" || l == "\xc2\xb0" "c" || l == "celsius") {
        return "degC";
    }
    if (l == "f" || l == "degf" || l == "deg_f" || l == "deg f" || l == "\xc2\xb0" "f" || l == "fahrenheit") {
        return "degF";
    }
    if (l == "k" || l == "kelvin") {
        return "K";
    }
    if (l == "degree" || l == "degrees" || l == "\xc2\xb0" || l == "deg") {
        return "deg";
    }
    if (l == "knot" || l == "knots" || l == "kts" || l == "kt" || l == "kn") {
        return "kt";
    }
    if (l == "hpa" || l == "mb" || l == "mbar") {
        return "hPa";
    }
    if (l == "pa") {
        return "Pa";
    }
    if (l == "kpa") {
        return "kPa";
    }
    if (l == "m/s" || l == "mps" || l == "m_s^_1" || l == "m s^-1" || l == "m s-1" || l == "ms^-1" || l == "ms-1") {
        return "m/s";
    }
    if (l == "feet" || l == "ft") {
        return "ft";
    }
    if (l == "metres" || l == "meters" || l == "m") {
        return "m";
    }
    if (l == "km") {
        return "km";
    }
    return u;
}

/// A column's heading: its name, and the unit it gives in brackets ("pressure (hPa)",
/// "pressure [hPa]"), if any.
struct Heading {
    std::string name;
    std::string unit;
};

Heading read_heading(const std::string& cell) {
    std::string t = trim(cell);
    if (t.size() >= 2 && t.front() == '"' && t.back() == '"') {
        t = trim(std::string_view(t).substr(1, t.size() - 2));
    }
    Heading h;
    if (!t.empty() && (t.back() == ')' || t.back() == ']')) {
        const std::size_t open = t.rfind(t.back() == ')' ? '(' : '[');
        if (open != std::string::npos && open > 0) {
            h.unit = trim(std::string_view(t).substr(open + 1, t.size() - open - 2));
            t = trim(std::string_view(t).substr(0, open));
        }
    }
    h.name = t;
    return h;
}

/// Whether a heading names a quantity: by one of its headings, or by one followed by '_' and a
/// unit of the quantity's dimension ("pressure_hPa"), whose unit is then set.
bool names_quantity(Heading& h, const Quantity& q) {
    const std::string name = heading_name(h.name);
    if (std::find(q.headings.begin(), q.headings.end(), name) != q.headings.end()) {
        return true;
    }
    if (!h.unit.empty()) {
        return false;
    }
    for (std::size_t at = name.find('_'); at != std::string::npos; at = name.find('_', at + 1)) {
        if (std::find(q.headings.begin(), q.headings.end(), name.substr(0, at)) == q.headings.end()) {
            continue;
        }
        const std::string unit = unit_alias(trim(std::string_view(h.name).substr(at + 1)));
        const std::optional<flukt::Unit> u = flukt::parse_unit(unit);
        const std::optional<flukt::Unit> target = flukt::parse_unit(q.unit);
        if (u && target && u->same_dimension(*target)) {
            h.unit = unit;
            return true;
        }
    }
    return false;
}

/// Whether an expression refers to a variable: the name, not as a part of a longer one.
bool mentions(const json& expression, const std::string& name) {
    if (!expression.is_string()) {
        return false;
    }
    const std::string& text = expression.get_ref<const std::string&>();
    const auto part = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
    };
    for (std::size_t at = text.find(name); at != std::string::npos; at = text.find(name, at + 1)) {
        const std::size_t end = at + name.size();
        if ((at == 0 || !part(text[at - 1])) && (end == text.size() || !part(text[end]))) {
            return true;
        }
    }
    return false;
}

/// The ID from a file's name: "soundings/oslo 12z.csv" is "oslo_12z".
std::string file_stem_id(const std::string& path) {
    std::string stem = path.substr(path.find_last_of("/\\") == std::string::npos ? 0 : path.find_last_of("/\\") + 1);
    if (const std::size_t dot = stem.rfind('.'); dot != std::string::npos && dot > 0) {
        stem.resize(dot);
    }
    for (char& c : stem) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) {
            c = '_';
        }
    }
    return stem;
}

/// One row of the sounding, in Rigg's units.
struct Point {
    double z = 0.0;
    std::optional<double> pressure;
    std::optional<double> temperature;
    std::optional<double> north;
    std::optional<double> east;
    int line = 0;
};

/// A table of one input to write: its points, and what it is, for its file's comment.
struct Profile {
    std::string variable;
    /// The end of its file's name, after the ID.
    std::string file;
    std::string what;
    std::string unit;
    /// The quantities it is made of, whose conversions its file names.
    std::vector<std::string> from;
    std::vector<double> z;
    std::vector<double> values;
};

/// The air above the sounding's top: the US Standard Atmosphere 1976, with its temperature
/// shifted to meet the sounding's at the top and the shift fading out over `fade` metres above
/// it, and the pressure from the hydrostatic equation, every 250 m up to 50 km and every
/// kilometre up to 86 km, where the standard's temperature profile ends. Returns the shift.
double join_standard(Profile& pressure, Profile& temperature) {
    constexpr double fade = 10000.0;
    constexpr double top_of_standard = 86000.0;
    const double zt = pressure.z.back();
    const double shift = temperature.values.back() - flukt::us1976(zt).temperature;
    if (zt >= top_of_standard) {
        return shift;
    }
    const auto shift_at = [&](double h) { return shift * std::max(0.0, 1.0 - (h - zt) / fade); };
    const auto t_at = [&](double h) { return flukt::us1976(h).temperature + shift_at(h); };
    // d ln p / dh = -g(h) / (R T_M(h)), with the standard's gravity falling with height, and its
    // molecular-scale temperature T_M = p / (rho R), which above 80 km is a little above the
    // temperature, as the air's molecules part.
    const auto rate = [&](double h) {
        const double r = flukt::us1976_earth_radius / (flukt::us1976_earth_radius + h);
        const flukt::AtmosphereState a = flukt::us1976(h);
        const double molecular = a.pressure / (a.density * flukt::us1976_gas_constant);
        return 9.80665 * r * r / (flukt::us1976_gas_constant * (molecular + shift_at(h)));
    };
    double h = zt;
    double ln_p = std::log(pressure.values.back());
    while (true) {
        const double step = h < 50000.0 ? 250.0 : 1000.0;
        double next = (std::floor(h / step) + 1.0) * step;
        if (next - h < 0.5 * step) {
            next += step;
        }
        if (next > top_of_standard) {
            break;
        }
        // Simpson's rule over eight parts of the step.
        constexpr int parts = 8;
        const double dh = (next - h) / parts;
        double sum = rate(h) + rate(next);
        for (int k = 1; k < parts; ++k) {
            sum += (k % 2 == 1 ? 4.0 : 2.0) * rate(h + k * dh);
        }
        ln_p -= sum * dh / 3.0;
        h = next;
        pressure.z.push_back(h);
        pressure.values.push_back(std::exp(ln_p));
        temperature.z.push_back(h);
        temperature.values.push_back(t_at(h));
    }
    return shift;
}

std::string metres(double z) {
    return number(std::round(z)) + " m";
}

} // namespace

SoundingOptions SoundingOptions::from_json(const json& j) {
    const std::string what = "import of a sounding";
    SoundingOptions o;
    if (j.is_null()) {
        return o;
    }
    check_option_keys(j, {"id", "columns", "units", "geopotential", "place", "overwrite"}, what);
    o.id = option_text(j, "id", what);
    for (const char* key : {"columns", "units"}) {
        if (!j.contains(key) || j.at(key).is_null()) {
            continue;
        }
        if (!j.at(key).is_object()) {
            throw Error(what + ": \"" + key + "\" is an object of texts by quantity, such as {\"height\": \"HGHT\"}");
        }
        for (const auto& [quantity, text] : j.at(key).items()) {
            if (!text.is_string()) {
                throw Error(what + ": \"" + key + "\" gives each quantity's " + (key[0] == 'c' ? "column" : "unit") +
                            " as text, not " + text.dump());
            }
            (key[0] == 'c' ? o.columns : o.units)[quantity] = text.get<std::string>();
        }
    }
    o.geopotential = option_flag(j, "geopotential", what);
    if (const std::string place = option_text(j, "place", what); !place.empty()) {
        if (place == "inline") {
            o.place = ImportOptions::Place::inline_table;
        } else if (place == "file") {
            o.place = ImportOptions::Place::file;
        } else if (place != "automatic") {
            throw Error(what + ": \"place\" is \"automatic\", \"inline\" or \"file\", not \"" + place + "\"");
        }
    }
    o.overwrite = option_flag(j, "overwrite", what);
    return o;
}

json SoundingResult::to_json() const {
    return {{"id", id},
            {"points", points},
            {"bottom", bottom},
            {"top", top},
            {"wind", wind},
            {"air", air},
            {"columns", columns},
            {"variables", variables},
            {"files", files},
            {"conversions", conversions},
            {"changes", changes},
            {"notes", notes}};
}

SoundingResult import_sounding(const std::string& scenario_path, const std::string& sounding_path, Files& files,
                               const SoundingOptions& options) {
    for (const auto& [quantity, column] : options.columns) {
        (void)known_quantity(quantity, "the columns");
    }
    for (const auto& [quantity, unit] : options.units) {
        (void)known_quantity(quantity, "the units");
    }

    // The scenario.
    const std::optional<std::string> scenario_text = files.read(scenario_path);
    if (!scenario_text) {
        throw Error("cannot read the file '" + scenario_path + "'");
    }
    jsonc::Document doc(*scenario_text, scenario_path);
    const json& v = doc.value();
    if (!v.is_object() || v.value("kind", json()) == "vehicle") {
        throw Error("'" + scenario_path + "' is a vehicle file: a sounding goes into a scenario, and a table into a "
                    "vehicle file for one of its slots");
    }
    if (!v.contains("setup") || !v.at("setup").is_object()) {
        throw Error("'" + scenario_path + "' has no setup, so it is not a scenario that a sounding can go into");
    }
    const std::string folder = parent_folder(scenario_path);

    SoundingResult r;
    r.id = options.id.empty() ? file_stem_id(sounding_path) : options.id;
    for (const char c : r.id) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) {
            throw Error("the ID \"" + r.id + "\" names the tables' files, so it has only letters, digits, '_' and '-'");
        }
    }
    if (r.id.empty()) {
        throw Error("the sounding's file name gives no ID for the tables' files; give one");
    }

    // The sounding's columns.
    std::optional<std::string> text = files.read(sounding_path);
    if (!text) {
        throw Error("cannot read the file '" + sounding_path + "'");
    }
    if (text->rfind("\xef\xbb\xbf", 0) == 0) {
        text->erase(0, 3);
    }
    const std::string& source = sounding_path;
    std::vector<CsvRow> rows = csv_rows(*text);
    if (rows.empty()) {
        throw Error(source + ": the file is empty; a sounding has a line of headings and a line for each height");
    }
    const CsvRow heading_row = rows.front();
    rows.erase(rows.begin());
    std::vector<Heading> headings;
    std::vector<std::string> heading_texts;
    for (const std::string& cell : heading_row.cells) {
        headings.push_back(read_heading(cell));
        heading_texts.push_back("\"" + cell + "\"");
    }
    std::map<std::string, std::size_t> column;
    std::map<std::string, std::string> unit;
    for (const auto& [quantity, name] : options.columns) {
        bool found = false;
        for (std::size_t i = 0; i < headings.size() && !found; ++i) {
            if (trim(heading_row.cells[i]) == trim(name) || heading_name(headings[i].name) == heading_name(name)) {
                column[quantity] = i;
                found = true;
            }
        }
        if (!found) {
            throw Error(source + ": no column \"" + name + "\" for " + known_quantity(quantity, "the columns").title +
                        "; the columns are " + join(heading_texts));
        }
    }
    for (const Quantity& q : quantities()) {
        if (column.count(q.name) > 0) {
            continue;
        }
        for (std::size_t i = 0; i < headings.size(); ++i) {
            const bool taken = std::any_of(column.begin(), column.end(), [&](const auto& c) { return c.second == i; });
            if (!taken && names_quantity(headings[i], q)) {
                column[q.name] = i;
                break;
            }
        }
    }
    const auto has = [&](const char* q) { return column.count(q) > 0; };
    if (!has("height")) {
        throw Error(source + ": no column of heights; its heading is height, altitude or HGHT, or name it. The columns "
                    "are " + join(heading_texts));
    }
    const bool parts = has("north") && has("east");
    const bool polar = has("speed") && has("direction");
    r.wind = parts || polar;
    r.air = has("pressure") && has("temperature");
    if (!r.wind && (has("north") || has("east") || has("speed") || has("direction"))) {
        throw Error(source + std::string(": the wind needs its speed and its direction, or its north and east parts; the "
                                         "sounding has only its ") +
                    (has("north") ? "north part" : has("east") ? "east part" : has("speed") ? "speed" : "direction"));
    }
    if (!r.wind && !r.air) {
        throw Error(source + ": the sounding has neither the wind (its speed and direction, or its north and east parts) "
                             "nor the air (its pressure and temperature). The columns are " + join(heading_texts));
    }
    if (parts && polar) {
        r.notes.push_back("The sounding gives the wind's speed and direction and its north and east parts; Rigg read the "
                          "parts.");
        column.erase("speed");
        column.erase("direction");
    }
    if (!r.air && (has("pressure") || has("temperature"))) {
        r.notes.push_back(std::string("The sounding has the air's ") + (has("pressure") ? "pressure" : "temperature") +
                          " but not its " + (has("pressure") ? "temperature" : "pressure") +
                          ", which the air needs both of: the scenario's atmosphere stays as it was.");
        column.erase("pressure");
        column.erase("temperature");
    }
    for (const auto& [quantity, i] : column) {
        r.columns[quantity] = trim(heading_row.cells[i]);
    }

    // A second line of units under the headings, as some soundings have.
    std::vector<std::string> unit_row;
    if (!rows.empty()) {
        double x = 0.0;
        const CsvRow& first = rows.front();
        const std::size_t h = column.at("height");
        if (h < first.cells.size() && !first.cells[h].empty() && !parse_number(first.cells[h], x)) {
            unit_row = first.cells;
            rows.erase(rows.begin());
        }
    }

    // The units, and the conversions to Rigg's.
    std::map<std::string, flukt::Conversion> convert;
    std::map<std::string, std::string> conversion_of;
    for (const auto& [quantity, i] : column) {
        const Quantity& q = *find_quantity(quantity);
        std::string given;
        if (const auto o = options.units.find(quantity); o != options.units.end()) {
            given = o->second;
        } else if (!headings[i].unit.empty()) {
            given = headings[i].unit;
        } else if (i < unit_row.size() && !unit_row[i].empty()) {
            given = unit_row[i];
        } else if (heading_name(headings[i].name) == "sknt") {
            given = "kt";
        }
        const std::string u = given.empty() ? q.unit : unit_alias(given);
        try {
            convert[quantity] = flukt::conversion(u, q.unit);
        } catch (const flukt::Error& e) {
            throw Error(source + ": the unit of " + q.title + ", \"" + given + "\": " + e.what());
        }
        if (!convert[quantity].identity()) {
            conversion_of[quantity] = std::string(q.title) + " from " + u + (quantity == "direction" ? "" : " to " + std::string(q.unit));
        }
    }
    if (options.geopotential) {
        const std::string geopotential = "the heights from geopotential to geometric";
        conversion_of["height"] = conversion_of.count("height") > 0 ? conversion_of["height"] + ", and " + geopotential.substr(12)
                                                                    : geopotential;
    }
    for (const Quantity& q : quantities()) {
        if (const auto c = conversion_of.find(q.name); c != conversion_of.end() && column.count(q.name) > 0) {
            r.conversions.push_back(c->second);
        }
    }

    // The points.
    std::vector<Point> points;
    std::size_t without_height = 0;
    std::size_t without_wind = 0;
    std::size_t without_air = 0;
    const auto cell = [&](const CsvRow& row, const char* quantity) -> std::optional<double> {
        const auto c = column.find(quantity);
        if (c == column.end() || c->second >= row.cells.size()) {
            return std::nullopt;
        }
        double x = 0.0;
        if (!parse_number(row.cells[c->second], x)) {
            return std::nullopt;
        }
        return convert.at(quantity)(x);
    };
    for (const CsvRow& row : rows) {
        const std::optional<double> height = cell(row, "height");
        if (!height) {
            ++without_height;
            continue;
        }
        Point p;
        p.line = row.line;
        p.z = *height;
        if (options.geopotential) {
            const double re = flukt::us1976_earth_radius;
            if (p.z >= re) {
                throw Error(source + ":" + std::to_string(row.line) + ": a geopotential height of " + number(p.z) +
                            " m is beyond any geometric altitude");
            }
            p.z = re * p.z / (re - p.z);
        }
        if (parts) {
            p.north = cell(row, "north");
            p.east = cell(row, "east");
            if (!p.north || !p.east) {
                p.north.reset();
                p.east.reset();
            }
        } else if (polar) {
            const std::optional<double> speed = cell(row, "speed");
            const std::optional<double> direction = cell(row, "direction");
            if (speed && direction) {
                if (*speed < 0.0) {
                    throw Error(source + ":" + std::to_string(row.line) + ": the wind's speed is " + number(*speed) +
                                ", below zero");
                }
                // The direction is where the wind blows from.
                const double a = *direction * std::numbers::pi / 180.0;
                p.north = -*speed * std::cos(a);
                p.east = -*speed * std::sin(a);
            }
        }
        if (r.air) {
            p.pressure = cell(row, "pressure");
            p.temperature = cell(row, "temperature");
            if (!p.pressure || !p.temperature) {
                p.pressure.reset();
                p.temperature.reset();
            } else if (*p.pressure <= 0.0 || *p.temperature <= 0.0) {
                throw Error(source + ":" + std::to_string(row.line) + ": the " +
                            (*p.pressure <= 0.0 ? "pressure is " + number(*p.pressure) + " Pa"
                                                : "temperature is " + number(*p.temperature) + " K") +
                            ", which is not above zero; is its unit right?");
            }
        }
        without_wind += r.wind && !p.north ? 1 : 0;
        without_air += r.air && !p.pressure ? 1 : 0;
        points.push_back(p);
    }
    std::stable_sort(points.begin(), points.end(), [](const Point& a, const Point& b) { return a.z < b.z; });
    for (std::size_t k = 1; k < points.size(); ++k) {
        if (points[k].z == points[k - 1].z) {
            throw Error(source + ": the lines " + std::to_string(std::min(points[k - 1].line, points[k].line)) + " and " +
                        std::to_string(std::max(points[k - 1].line, points[k].line)) + " have the same height, " +
                        number(points[k].z) + " m; a sounding has one line for each height");
        }
    }

    // The tables.
    std::vector<Profile> profiles;
    const auto profile = [&](const std::string& variable, const std::string& file, const std::string& what,
                             const std::string& unit_text, std::vector<std::string> from, const auto& value) {
        Profile p{variable, file, what, unit_text, std::move(from), {}, {}};
        for (const Point& point : points) {
            if (const std::optional<double> x = value(point)) {
                p.z.push_back(point.z);
                p.values.push_back(*x);
            }
        }
        if (p.z.size() < 2) {
            throw Error(source + ": " + (p.z.empty() ? std::string("no line has ") : std::string("only one line has ")) +
                        what + ", and a table needs two heights at least");
        }
        return p;
    };
    if (r.wind) {
        const std::vector<std::string> from =
            parts ? std::vector<std::string>{"height", "north", "east"} : std::vector<std::string>{"height", "speed", "direction"};
        profiles.push_back(profile("wind_north", "wind_north", "the wind's north part", "m/s", from,
                                   [](const Point& p) { return p.north; }));
        profiles.push_back(profile("wind_east", "wind_east", "the wind's east part", "m/s", from,
                                   [](const Point& p) { return p.east; }));
    }
    double shift = 0.0;
    double air_top = 0.0;
    if (r.air) {
        Profile pressure = profile("sounding_pressure", "pressure", "the air's pressure", "Pa", {"height", "pressure"},
                                   [](const Point& p) { return p.pressure; });
        Profile temperature = profile("sounding_temperature", "temperature", "the air's temperature", "K",
                                      {"height", "temperature"}, [](const Point& p) { return p.temperature; });
        for (std::size_t k = 1; k < pressure.z.size(); ++k) {
            if (pressure.values[k] >= pressure.values[k - 1]) {
                r.notes.push_back("The pressure does not fall from " + metres(pressure.z[k - 1]) + " to " +
                                  metres(pressure.z[k]) + ", as it does in the air; are the heights and the pressures right?");
                break;
            }
        }
        air_top = pressure.z.back();
        shift = join_standard(pressure, temperature);
        profiles.push_back(std::move(pressure));
        profiles.push_back(std::move(temperature));
    }
    r.points = points.size();
    r.bottom = points.front().z;
    r.top = points.back().z;

    // What a user should know.
    if (without_height > 0) {
        r.notes.push_back(std::to_string(without_height) + (without_height == 1 ? " line has" : " lines have") +
                          " no height, and Rigg left " + (without_height == 1 ? "it" : "them") + " out.");
    }
    if (without_wind > 0) {
        r.notes.push_back("The wind is missing at " + std::to_string(without_wind) + (without_wind == 1 ? " height" : " heights") +
                          ", which its table goes between.");
    }
    if (without_air > 0) {
        r.notes.push_back("The air is missing at " + std::to_string(without_air) + (without_air == 1 ? " height" : " heights") +
                          ", which its tables go between.");
    }
    if (r.wind) {
        r.notes.push_back("Above the sounding's top at " + metres(profiles[0].z.back()) +
                          ", the wind stays as it is there, and below its bottom at " + metres(profiles[0].z.front()) +
                          " as it is there.");
    }
    if (r.air && air_top < 86000.0) {
        r.notes.push_back("Above " + metres(air_top) + ", the air is the US Standard Atmosphere 1976, " +
                          (std::abs(shift) < 0.05 ? std::string("which the sounding meets there")
                                                  : number(std::round(std::abs(shift) * 10.0) / 10.0) + " K " +
                                                        (shift > 0 ? "warmer" : "colder") +
                                                        " at first, as the sounding is, the difference fading out over 10 km") +
                          ".");
    }
    if (const json* altitude = jsonc::lookup(v, "/setup/initial_state/position/geodetic/altitude");
        altitude != nullptr && altitude->is_number() && altitude->get<double>() < r.bottom - 1.0) {
        r.notes.push_back("The flight starts at " + metres(altitude->get<double>()) + ", below the sounding's bottom at " +
                          metres(r.bottom) + ": below it, the wind and the air are as at the bottom.");
    }

    // The scenario's variables, and the files.
    std::vector<std::pair<std::string, std::string>> writes;
    const std::string from = relative_path(sounding_path, folder);
    for (Profile& p : profiles) {
        std::string converted;
        for (const std::string& quantity : p.from) {
            if (const auto c = conversion_of.find(quantity); c != conversion_of.end()) {
                converted += (converted.empty() ? "; converted: " : "; ") + c->second;
            }
        }
        for (double& x : p.z) {
            x = round12(x);
        }
        for (double& x : p.values) {
            x = round12(x);
        }
        const bool in_file = options.place == ImportOptions::Place::file ||
                             (options.place == ImportOptions::Place::automatic && p.z.size() > 10);
        const bool joined = r.air && (p.variable == "sounding_pressure" || p.variable == "sounding_temperature") &&
                            p.z.back() > air_top;
        jsonc::ordered_json def = jsonc::ordered_json::object();
        std::string comment = "Imported by Rigg from " + from + ": " + p.what + " (" + p.unit + ") over the altitude";
        if (in_file) {
            const std::string file = "data/" + r.id + "_" + p.file + ".csv";
            const std::string path = join_path(folder, file);
            std::string content = "# " + comment + converted + ".\n";
            if (joined) {
                content += "# Above " + metres(air_top) +
                           ": the US Standard Atmosphere 1976, its temperature shifted to meet the sounding's and the "
                           "shift fading out over 10 km, the pressure from the hydrostatic equation.\n";
            }
            content += "altitude," + p.variable + "\n";
            for (std::size_t k = 0; k < p.z.size(); ++k) {
                content += json(p.z[k]).dump() + "," + json(p.values[k]).dump() + "\n";
            }
            // The same table again, as when one sounding goes into two scenarios side by side, is no
            // reason to stop.
            if (const std::optional<std::string> there = files.read(path); there && *there != content && !options.overwrite) {
                throw Error("the file " + path + " is there already, with another table; choose another ID, or replace it");
            }
            writes.emplace_back(path, content);
            r.files.push_back(file);
            def["table"] = file;
            comment += "; the file says more.";
        } else {
            jsonc::ordered_json table = jsonc::ordered_json::object();
            table["axes"] = std::vector<std::vector<double>>{p.z};
            table["values"] = p.values;
            def["table"] = table;
            comment += converted + ".";
        }
        def["inputs"] = std::vector<std::string>{"geo.altitude"};
        def["out_of_range"] = "clamp";
        doc.set_ordered("/setup/variables/" + p.variable, def, comment);
        r.variables.push_back(p.variable);
    }

    // The scenario's wind and atmosphere, to read the variables.
    const json* models = jsonc::lookup(v, "/setup/models");
    const auto model = [&](const char* name) -> const json* {
        return models != nullptr && models->is_object() && models->contains(name) ? &models->at(name) : nullptr;
    };
    const auto type_of = [](const json* m) {
        return m != nullptr && m->is_object() && m->contains("type") && m->at("type").is_string()
                   ? m->at("type").get<std::string>()
                   : std::string();
    };
    if (r.wind) {
        const json* wind = model("wind");
        const bool reads = type_of(wind) == "ned" && wind->contains("components") && wind->at("components").is_array() &&
                           wind->at("components").size() == 3 && mentions(wind->at("components")[0], "wind_north") &&
                           mentions(wind->at("components")[1], "wind_east");
        if (!reads) {
            jsonc::ordered_json m = jsonc::ordered_json::object();
            m["type"] = "ned";
            m["components"] = jsonc::ordered_json::array({"wind_north", "wind_east", 0});
            const std::string was = type_of(wind);
            doc.set_ordered("/setup/models/wind", m, "The wind of the sounding, imported by Rigg.");
            r.changes.push_back(wind == nullptr ? "added a wind, Flukt's ned wind, that blows as the sounding's"
                                                : "the wind" + (was.empty() ? std::string() : ", " + was + " before,") +
                                                      " is Flukt's ned wind now, which blows as the sounding's");
        }
    }
    if (r.air) {
        const json* atmosphere = model("atmosphere");
        const bool reads = type_of(atmosphere) == "custom" && atmosphere->contains("pressure") &&
                           atmosphere->contains("temperature") &&
                           mentions(atmosphere->at("pressure"), "sounding_pressure") &&
                           mentions(atmosphere->at("temperature"), "sounding_temperature");
        if (!reads) {
            jsonc::ordered_json m = jsonc::ordered_json::object();
            m["type"] = "custom";
            m["density"] = "sounding_pressure / (287.0530720470647 * sounding_temperature)";
            m["pressure"] = "sounding_pressure";
            m["temperature"] = "sounding_temperature";
            const std::string was = type_of(atmosphere);
            doc.set_ordered("/setup/models/atmosphere", m,
                            "The air of the sounding, imported by Rigg: dry air at its pressure and temperature.");
            r.changes.push_back(atmosphere == nullptr
                                    ? "added an atmosphere, Flukt's custom atmosphere, of the sounding's air"
                                    : "the atmosphere" + (was.empty() ? std::string() : ", " + was + " before,") +
                                          " is Flukt's custom atmosphere now, of the sounding's air");
        }
    }

    for (const auto& [path, content] : writes) {
        files.write(path, content);
    }
    files.write(scenario_path, doc.text());
    return r;
}

} // namespace rigg
