// The rocket of the methods: reading its parts from the inputs, its shape, its motor file
// (src/rocket.hpp, docs/methods.md).

#include "rocket.hpp"

#include <rigg/error.hpp>

#include <flukt/core/error.hpp>
#include <flukt/core/units.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>

namespace rigg::rocket {

namespace {

constexpr double pi = 3.14159265358979323846;

[[noreturn]] void fail(const std::string& where, const std::string& message) {
    throw Error(where + ": " + message);
}

/// A length for a message: "0.5", "1.234".
std::string number(double x) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.4g", x);
    return buffer;
}

std::string index_place(const std::string& where, std::size_t i) {
    return where + "[" + std::to_string(i) + "]";
}

void check_keys(const json& o, const std::vector<std::string>& keys, const std::string& where) {
    if (!o.is_object()) {
        fail(where, "expected an object, found " + flukt::describe_type(o));
    }
    for (const auto& [key, value] : o.items()) {
        if (std::find(keys.begin(), keys.end(), key) == keys.end()) {
            const std::string close = flukt::closest_match(key, keys);
            fail(where + "." + key, "Rigg does not know this input" + (close.empty() ? "" : "; did you mean \"" + close + "\"?"));
        }
    }
}

/// A quantity in `unit`: a number in it, or {"value": ..., "unit": ...}.
std::optional<double> quantity(const json& o, const char* key, const char* unit, const std::string& where) {
    if (!o.contains(key)) {
        return std::nullopt;
    }
    const std::string at = where + "." + key;
    double x = 0.0;
    try {
        x = flukt::number_in(o.at(key), unit, at);
    } catch (const flukt::ConfigError& e) {
        fail(at, e.message());
    } catch (const flukt::Error& e) {
        fail(at, e.what());
    }
    if (!std::isfinite(x)) {
        fail(at, "expected a finite number");
    }
    return x;
}

double required(const json& o, const char* key, const char* unit, const std::string& where, const char* what) {
    const std::optional<double> x = quantity(o, key, unit, where);
    if (!x) {
        fail(where, std::string("\"") + key + "\", " + what + ", is required");
    }
    return *x;
}

double positive(double x, const std::string& at) {
    if (!(x > 0.0)) {
        fail(at, "must be greater than zero");
    }
    return x;
}

double not_negative(double x, const std::string& at) {
    if (x < 0.0) {
        fail(at, "must not be negative");
    }
    return x;
}

std::string normalised(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        } else if (c == ' ' || c == '-') {
            c = '_';
        }
    }
    return s;
}

std::string text(const json& o, const char* key, const std::string& where) {
    if (!o.contains(key)) {
        return {};
    }
    if (!o.at(key).is_string()) {
        fail(where + "." + key, "expected text, found " + flukt::describe_type(o.at(key)));
    }
    return o.at(key).get<std::string>();
}

/// A density: a material's name from the list, or a density (kg/m^3).
double density_of(const json& value, const std::string& at) {
    if (value.is_string()) {
        const std::string name = normalised(value.get<std::string>());
        std::vector<std::string> names;
        for (const auto& [known, density] : materials()) {
            if (known == name) {
                return density;
            }
            names.push_back(known);
        }
        // American spellings of the same materials.
        for (const auto& [american, british] : std::vector<std::pair<std::string, std::string>>{
                 {"aluminum", "aluminium"}, {"fiberglass", "fibreglass"}, {"carbon_fiber", "carbon_fibre"},
                 {"styrofoam", "eps"}}) {
            if (name == american) {
                return density_of(json(british), at);
            }
        }
        const std::string close = flukt::closest_match(name, names);
        fail(at, "Rigg does not know the material \"" + value.get<std::string>() + "\"" +
                     (close.empty() ? "" : "; did you mean \"" + close + "\"?") +
                     " Give its density instead, in kg/m^3, or as {\"value\": 1.2, \"unit\": \"g/cm^3\"}");
    }
    double x = 0.0;
    try {
        x = flukt::number_in(value, "kg/m^3", at);
    } catch (const flukt::ConfigError& e) {
        fail(at, "expected a material's name or a density: " + e.message());
    }
    return positive(x, at);
}

/// The material, wall and mass of a part of the body or of a fin set.
void read_material(const json& o, const std::string& where, double& density, std::optional<double>& mass) {
    if (o.contains("material")) {
        density = density_of(o.at("material"), where + ".material");
    }
    if (const auto m = quantity(o, "mass", "kg", where)) {
        mass = positive(*m, where + ".mass");
        if (o.contains("material")) {
            fail(where, "give its material or its mass, not both");
        }
    }
}

NoseShape read_shape(const std::string& name, const std::string& at, double& parameter, bool& needs_parameter) {
    const std::string s = normalised(name);
    needs_parameter = false;
    if (s == "conical" || s == "cone") {
        return NoseShape::conical;
    }
    if (s == "ogive" || s == "tangent_ogive") {
        parameter = 1.0;
        return NoseShape::ogive;
    }
    if (s == "ellipsoid" || s == "elliptical") {
        return NoseShape::ellipsoid;
    }
    if (s == "power" || s == "power_series") {
        needs_parameter = true;
        return NoseShape::power;
    }
    if (s == "parabolic" || s == "parabolic_series") {
        parameter = 1.0;
        return NoseShape::parabolic;
    }
    if (s == "von_karman" || s == "vonkarman") {
        parameter = 0.0;
        return NoseShape::haack;
    }
    if (s == "lv_haack" || s == "lvhaack") {
        parameter = 1.0 / 3.0;
        return NoseShape::haack;
    }
    if (s == "haack") {
        needs_parameter = true;
        return NoseShape::haack;
    }
    fail(at, "Rigg does not know the shape \"" + name +
                 "\"; the shapes are \"conical\", \"ogive\", \"ellipsoid\", \"power\", \"parabolic\", \"von_karman\", "
                 "\"lv_haack\" and \"haack\"");
}

Segment read_segment(const json& s, const std::string& where, const Segment* previous) {
    if (!s.is_object()) {
        fail(where, "expected an object such as {\"type\": \"tube\", \"length\": 1.2}");
    }
    const std::string type = text(s, "type", where);
    Segment seg;
    seg.where = where;
    std::vector<std::string> keys{"type", "length", "thickness", "filled", "material", "mass"};
    if (type == "nose") {
        seg.kind = Segment::Kind::nose;
        keys.insert(keys.end(), {"shape", "parameter", "diameter"});
    } else if (type == "tube") {
        seg.kind = Segment::Kind::tube;
        keys.push_back("diameter");
    } else if (type == "transition") {
        seg.kind = Segment::Kind::transition;
        keys.push_back("aft_diameter");
    } else {
        fail(where + ".type", type.empty() ? "each part of the body has a \"type\": \"nose\", \"tube\" or \"transition\""
                                           : "expected \"nose\", \"tube\" or \"transition\", not \"" + type + "\"");
    }
    check_keys(s, keys, where);
    seg.length = positive(required(s, "length", "m", where, "its length"), where + ".length");
    if (seg.kind == Segment::Kind::nose) {
        if (previous != nullptr) {
            fail(where, "the nose comes first in the body, and only once");
        }
        const std::string shape = text(s, "shape", where);
        if (shape.empty()) {
            fail(where, "\"shape\", the nose's shape, is required");
        }
        bool needs_parameter = false;
        seg.shape = read_shape(shape, where + ".shape", seg.parameter, needs_parameter);
        if (const auto p = quantity(s, "parameter", "1", where)) {
            seg.parameter = *p;
            const double most = seg.shape == NoseShape::haack ? 1.0 / 3.0 : 1.0;
            if (seg.shape == NoseShape::conical || seg.shape == NoseShape::ellipsoid) {
                fail(where + ".parameter", "a " + shape + " nose has no parameter");
            }
            if (seg.parameter < 0.0 || seg.parameter > most + 1e-12) {
                fail(where + ".parameter", "must be from 0 to " + std::string(most == 1.0 ? "1" : "1/3"));
            }
        } else if (needs_parameter) {
            fail(where, "a " + shape + " nose needs its \"parameter\"");
        }
        seg.fore_radius = 0.0;
        seg.aft_radius = positive(required(s, "diameter", "m", where, "its base's diameter"), where + ".diameter") / 2.0;
    } else {
        if (previous == nullptr) {
            fail(where, "the body starts with its nose: {\"type\": \"nose\", ...}");
        }
        seg.x0 = previous->x0 + previous->length;
        seg.fore_radius = previous->aft_radius;
        if (seg.kind == Segment::Kind::tube) {
            if (const auto d = quantity(s, "diameter", "m", where)) {
                seg.fore_radius = positive(*d, where + ".diameter") / 2.0;
            }
            seg.aft_radius = seg.fore_radius;
        } else {
            seg.aft_radius =
                not_negative(required(s, "aft_diameter", "m", where, "the diameter of its aft end"), where + ".aft_diameter") / 2.0;
        }
    }
    if (const auto t = quantity(s, "thickness", "m", where)) {
        seg.thickness = positive(*t, where + ".thickness");
    }
    if (s.contains("filled")) {
        if (!s.at("filled").is_boolean()) {
            fail(where + ".filled", "expected true or false");
        }
        seg.filled = s.at("filled").get<bool>();
    }
    read_material(s, where, seg.density, seg.mass);
    return seg;
}

FinSet read_fins(const json& f, const std::string& where, const Rocket& r, const Needs& needs) {
    check_keys(f, {"count", "root_chord", "tip_chord", "span", "sweep", "position", "thickness", "cant", "profile",
                   "material", "mass"},
               where);
    FinSet fins;
    fins.where = where;
    if (!f.contains("count") || !f.at("count").is_number_integer() || f.at("count").get<int>() < 1 ||
        f.at("count").get<int>() > 32) {
        fail(where + ".count", "expected the number of fins, a whole number from 1");
    }
    fins.count = f.at("count").get<int>();
    fins.root_chord = positive(required(f, "root_chord", "m", where, "the chord at the root"), where + ".root_chord");
    fins.tip_chord = not_negative(required(f, "tip_chord", "m", where, "the chord at the tip"), where + ".tip_chord");
    fins.span = positive(required(f, "span", "m", where, "the span from the body to the tip"), where + ".span");
    fins.sweep = quantity(f, "sweep", "m", where).value_or(fins.root_chord - fins.tip_chord);
    fins.position = not_negative(required(f, "position", "m", where, "where the root's leading edge is, aft of the nose tip"),
                                 where + ".position");
    if (const auto t = quantity(f, "thickness", "m", where)) {
        fins.thickness = positive(*t, where + ".thickness");
    } else if (needs.fin_thickness) {
        fail(where, "\"thickness\", the fins' thickness, is required for the drag and the mass");
    }
    fins.cant = quantity(f, "cant", "rad", where).value_or(0.0);
    if (std::abs(fins.cant) > 0.35) {
        fail(where + ".cant", "a cant of more than 20 degrees is outside what Barrowman's method covers");
    }
    if (const std::string profile = text(f, "profile", where); !profile.empty()) {
        if (profile == "square") {
            fins.profile = FinSet::Profile::square;
        } else if (profile == "rounded") {
            fins.profile = FinSet::Profile::rounded;
        } else if (profile == "airfoil") {
            fins.profile = FinSet::Profile::airfoil;
        } else {
            fail(where + ".profile", "expected \"square\", \"rounded\" or \"airfoil\", not \"" + profile + "\"");
        }
    }
    read_material(f, where, fins.density, fins.mass);
    const double mid_root = fins.position + fins.root_chord / 2.0;
    fins.body_radius = r.radius_at(std::min(mid_root, r.length() - 1e-9));
    if (fins.position + fins.root_chord > r.length() + 1e-9 || !(fins.body_radius > 0.0)) {
        fail(where + ".position", "the fins' root must be on the body, which ends " + number(r.length()) + " m aft of the nose tip");
    }
    return fins;
}

double read_double(std::string_view s, bool& ok) {
    double x = 0.0;
#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), x);
    ok = ec == std::errc() && end == s.data() + s.size() && std::isfinite(x);
#else
    std::istringstream in{std::string(s)};
    in.imbue(std::locale::classic());
    in >> x;
    ok = !in.fail() && in.peek() == std::char_traits<char>::eof() && std::isfinite(x);
#endif
    return x;
}

std::vector<std::string> split_words(const std::string& line) {
    std::vector<std::string> out;
    std::istringstream in(line);
    std::string w;
    while (in >> w) {
        out.push_back(w);
    }
    return out;
}

} // namespace

const std::vector<std::pair<std::string, double>>& materials() {
    // OpenRocket's bulk materials (its Databases.java), by names in lower case.
    static const std::vector<std::pair<std::string, double>> list{
        {"abs", 1050},           {"acrylic", 1190},     {"aluminium", 2700},       {"balsa", 170},
        {"basswood", 500},       {"birch", 670},        {"blue_tube", 1300},       {"brass", 8600},
        {"cardboard", 680},      {"carbon_fibre", 1780}, {"cork", 240},            {"delrin", 1420},
        {"depron", 40},          {"fibreglass", 1850},  {"kraft_phenolic", 950},   {"maple", 755},
        {"nylon", 1150},         {"paper", 820},        {"petg", 1250},            {"pine", 530},
        {"pla", 1250},           {"plywood", 630},      {"polycarbonate", 1200},   {"polystyrene", 1050},
        {"pvc", 1390},           {"quantum_tubing", 1050}, {"spruce", 450},        {"steel", 7850},
        {"eps", 20},             {"titanium", 4500},    {"xps", 32}};
    return list;
}

const std::vector<std::pair<std::string, double>>& finishes() {
    // OpenRocket's finishes (its ExternalComponent.Finish).
    static const std::vector<std::pair<std::string, double>> list{
        {"rough", 500e-6},       {"rough_unfinished", 250e-6}, {"unfinished", 150e-6}, {"regular_paint", 60e-6},
        {"smooth_paint", 20e-6}, {"sheet_metal", 2e-6},        {"polished", 0.5e-6},   {"mirror", 0.0}};
    return list;
}

std::vector<double> mach_grid() {
    std::vector<double> out;
    for (int k = 0; k <= 8; ++k) {
        out.push_back(k / 10.0);
    }
    return out;
}

double Segment::radius(double x) const {
    if (kind == Kind::tube) {
        return fore_radius;
    }
    if (kind == Kind::transition) {
        return fore_radius + (aft_radius - fore_radius) * std::clamp(x / length, 0.0, 1.0);
    }
    // The nose, as OpenRocket's Transition.Shape draws it, from the tip (radius 0).
    const double r = aft_radius;
    double l = length;
    x = std::clamp(x, 0.0, l);
    switch (shape) {
    case NoseShape::conical: return r * x / l;
    case NoseShape::ogive: {
        if (l < r) {
            x = x * r / l;
            l = r;
        }
        const double p = parameter;
        if (p < 1e-6) {
            return r * x / l;
        }
        const double rc = std::sqrt((l * l + r * r) * (std::pow((2 - p) * l, 2) + std::pow(p * r, 2)) / (4 * std::pow(p * r, 2)));
        const double lc = l / p;
        const double y0 = std::sqrt(std::max(rc * rc - lc * lc, 0.0));
        return std::sqrt(std::max(rc * rc - (lc - x) * (lc - x), 0.0)) - y0;
    }
    case NoseShape::ellipsoid: {
        const double xs = x * r / l;
        return std::sqrt(std::max(2 * r * xs - xs * xs, 0.0));
    }
    case NoseShape::power:
        if (parameter <= 0.00001) {
            return x <= 0.00001 ? 0.0 : r;
        }
        return r * std::pow(x / l, parameter);
    case NoseShape::parabolic: return r * ((2 * x / l - parameter * (x / l) * (x / l)) / (2 - parameter));
    case NoseShape::haack: {
        const double theta = std::acos(std::clamp(1 - 2 * x / l, -1.0, 1.0));
        const double s = std::sin(theta);
        return r * std::sqrt(std::max((theta - std::sin(2 * theta) / 2 + parameter * s * s * s) / pi, 0.0));
    }
    }
    return 0.0;
}

double FinSet::mac() const {
    const double sum = root_chord + tip_chord;
    return 2.0 / 3.0 * (sum - root_chord * tip_chord / sum);
}

double Rocket::length() const {
    return body.empty() ? 0.0 : body.back().x0 + body.back().length;
}

double Rocket::radius_at(double x) const {
    for (const Segment& s : body) {
        if (x >= s.x0 && x <= s.x0 + s.length) {
            return s.radius(x - s.x0);
        }
    }
    return 0.0;
}

double Rocket::max_radius() const {
    double r = 0.0;
    for (const Segment& s : body) {
        r = std::max({r, s.fore_radius, s.aft_radius});
    }
    return r;
}

double Motor::impulse() const {
    return impulse_at(times.empty() ? 0.0 : times.back());
}

double Motor::impulse_at(double t) const {
    double total = 0.0;
    for (std::size_t i = 1; i < times.size(); ++i) {
        const double a = times[i - 1];
        const double b = times[i];
        if (t <= a) {
            break;
        }
        const double end = std::min(t, b);
        const double f_end = thrusts[i - 1] + (thrusts[i] - thrusts[i - 1]) * (end - a) / (b - a);
        total += (thrusts[i - 1] + f_end) / 2.0 * (end - a);
    }
    return total;
}

double Motor::propellant_at(double t) const {
    const double total = impulse();
    return total > 0.0 ? propellant_mass * (1.0 - impulse_at(t) / total) : propellant_mass;
}

Motor read_eng(const std::string& text, const std::string& source) {
    Motor m;
    m.text = text;
    bool header = false;
    int line_number = 0;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        std::string line = text.substr(start, end - start);
        start = end + 1;
        ++line_number;
        if (const std::size_t semicolon = line.find(';'); semicolon != std::string::npos) {
            line.resize(semicolon);
        }
        const std::vector<std::string> words = split_words(line);
        if (words.empty()) {
            if (header && m.times.size() > 1) {
                continue;
            }
            continue;
        }
        const std::string place = source + ":" + std::to_string(line_number);
        if (!header) {
            // name diameter(mm) length(mm) delays propellant(kg) total(kg) manufacturer
            if (words.size() < 7) {
                throw Error(place + ": expected a RASP motor's header: its name, diameter (mm), length (mm), delays, "
                                    "propellant mass (kg), total mass (kg) and maker");
            }
            m.name = words[0];
            bool ok1 = false;
            bool ok2 = false;
            bool ok3 = false;
            bool ok4 = false;
            m.diameter = read_double(words[1], ok1) / 1000.0;
            m.length = read_double(words[2], ok2) / 1000.0;
            m.propellant_mass = read_double(words[4], ok3);
            m.total_mass = read_double(words[5], ok4);
            if (!(ok1 && ok2 && ok3 && ok4) || !(m.diameter > 0) || !(m.length > 0) || !(m.propellant_mass > 0) ||
                !(m.total_mass >= m.propellant_mass)) {
                throw Error(place + ": the header's diameter, length and masses must be numbers, the propellant no "
                                    "heavier than the whole motor");
            }
            header = true;
            continue;
        }
        if (words.size() != 2) {
            if (m.times.size() > 1) {
                break;  // Another motor in the same file.
            }
            throw Error(place + ": expected a time (s) and a thrust (N)");
        }
        bool ok1 = false;
        bool ok2 = false;
        const double t = read_double(words[0], ok1);
        const double f = read_double(words[1], ok2);
        if (!ok1 || !ok2) {
            if (m.times.size() > 1) {
                break;
            }
            throw Error(place + ": expected a time (s) and a thrust (N)");
        }
        if (m.times.empty() && t > 0.0) {
            m.times.push_back(0.0);  // RASP curves start from zero thrust at ignition.
            m.thrusts.push_back(0.0);
        }
        if (!m.times.empty() && !(t > m.times.back())) {
            throw Error(place + ": the times must increase");
        }
        if (f < 0.0) {
            throw Error(place + ": a thrust cannot be negative");
        }
        m.times.push_back(t);
        m.thrusts.push_back(f);
    }
    if (!header) {
        throw Error(source + ": not a RASP motor file: no header line");
    }
    if (m.times.size() < 2 || !(m.impulse() > 0.0)) {
        throw Error(source + ": the motor has no thrust curve");
    }
    return m;
}

Rocket read_rocket(const json& inputs, const std::string& where,
                   const std::function<std::optional<std::string>(const std::string&)>& read_file, const Needs& needs) {
    Rocket r;
    if (inputs.is_null()) {
        fail(where, "there are no inputs: rigg inputs <vehicle file> --example writes an example to start from");
    }
    check_keys(inputs, {"body", "fins", "masses", "motor", "finish"}, where);

    if (inputs.contains("body")) {
        const json& body = inputs.at("body");
        const std::string at = where + ".body";
        if (!body.is_array() || body.empty()) {
            fail(at, "expected a list of the body's parts from the nose tip: the nose, then tubes and transitions");
        }
        for (std::size_t i = 0; i < body.size(); ++i) {
            r.body.push_back(read_segment(body[i], index_place(at, i), r.body.empty() ? nullptr : &r.body.back()));
        }
    }
    if (needs.body && r.body.empty()) {
        fail(where, "\"body\", the rocket's body from its nose, is required");
    }
    if (needs.masses) {
        for (const Segment& s : r.body) {
            if (!s.mass && !(s.density > 0.0 && (s.thickness > 0.0 || s.filled))) {
                fail(s.where, "give its material and its \"thickness\" (or \"filled\": true), or its \"mass\", for the mass properties");
            }
        }
    }

    if (inputs.contains("fins")) {
        const json& fins = inputs.at("fins");
        const std::string at = where + ".fins";
        if (r.body.empty()) {
            fail(at, "fins need the body they sit on: give \"body\" too");
        }
        if (fins.is_array()) {
            for (std::size_t i = 0; i < fins.size(); ++i) {
                r.fins.push_back(read_fins(fins[i], index_place(at, i), r, needs));
            }
        } else {
            r.fins.push_back(read_fins(fins, at, r, needs));
        }
        if (needs.masses) {
            for (const FinSet& f : r.fins) {
                if (!f.mass && !(f.density > 0.0)) {
                    fail(f.where, "give the fins' material, or their \"mass\" (all of them together), for the mass properties");
                }
            }
        }
    }

    if (inputs.contains("masses")) {
        const json& masses = inputs.at("masses");
        const std::string at = where + ".masses";
        if (!masses.is_array()) {
            fail(at, "expected a list of masses: {\"name\": \"recovery\", \"mass\": 1.2, \"position\": 0.9}");
        }
        for (std::size_t i = 0; i < masses.size(); ++i) {
            const std::string w = index_place(at, i);
            const json& m = masses[i];
            check_keys(m, {"name", "mass", "position", "length", "diameter"}, w);
            InnerMass inner;
            inner.name = text(m, "name", w);
            inner.mass = positive(required(m, "mass", "kg", w, "its mass"), w + ".mass");
            inner.position = required(m, "position", "m", w, "where its centre of mass is, aft of the nose tip");
            inner.length = not_negative(quantity(m, "length", "m", w).value_or(0.0), w + ".length");
            inner.diameter = not_negative(quantity(m, "diameter", "m", w).value_or(0.0), w + ".diameter");
            r.masses.push_back(std::move(inner));
        }
    }

    if (inputs.contains("motor")) {
        const json& m = inputs.at("motor");
        const std::string at = where + ".motor";
        check_keys(m, {"file", "position", "exit_diameter"}, at);
        const std::string file = text(m, "file", at);
        if (file.empty()) {
            fail(at, "\"file\", the motor's RASP file (.eng), relative to the vehicle file, is required");
        }
        Motor motor;
        // The file is read only for the methods that need it.
        if (needs.motor) {
            const std::optional<std::string> content = read_file(file);
            if (!content) {
                fail(at + ".file", "cannot read the motor file '" + file + "'");
            }
            motor = read_eng(*content, file);
        }
        motor.file = file;
        motor.position = required(m, "position", "m", at, "where the nozzle's exit is, aft of the nose tip");
        if (const auto d = quantity(m, "exit_diameter", "m", at)) {
            motor.exit_diameter = positive(*d, at + ".exit_diameter");
            if (needs.motor && *motor.exit_diameter > motor.diameter) {
                fail(at + ".exit_diameter", "the nozzle's exit is wider than the motor");
            }
        }
        if (needs.motor && motor.position - motor.length < 0.0) {
            fail(at + ".position", "the motor, " + number(motor.length) + " m long, would stick out of the nose");
        }
        r.motor = std::move(motor);
    } else if (needs.motor) {
        fail(where, "\"motor\", the motor's file and position, is required");
    }

    if (inputs.contains("finish")) {
        const json& f = inputs.at("finish");
        const std::string at = where + ".finish";
        if (f.is_string()) {
            const std::string name = normalised(f.get<std::string>());
            std::vector<std::string> names;
            bool found = false;
            for (const auto& [known, roughness] : finishes()) {
                names.push_back(known);
                if (known == name) {
                    r.roughness = roughness;
                    found = true;
                }
            }
            if (!found) {
                const std::string close = flukt::closest_match(name, names);
                fail(at, "Rigg does not know the finish \"" + f.get<std::string>() + "\"" +
                             (close.empty() ? "" : "; did you mean \"" + close + "\"?") + " Give its roughness instead, in m");
            }
        } else {
            r.roughness = not_negative(*quantity(inputs, "finish", "m", where), at);
        }
    }
    return r;
}

} // namespace rigg::rocket
