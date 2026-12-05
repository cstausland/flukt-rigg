// The warnings of rigg check (docs/user_guide.md, "Warnings"): checks of whether a design may
// fly badly, from its slots' tables and the flights rigg check --run makes. They never fail a
// check: a design that breaks one is still a valid design, which Flukt flies as it is.

#include <rigg/design.hpp>
#include <rigg/error.hpp>
#include <rigg/files.hpp>
#include <rigg/jsonc.hpp>
#include <rigg/slots.hpp>
#include <rigg/templates.hpp>

#include "internal.hpp"

#include <flukt/core/error.hpp>
#include <flukt/core/units.hpp>
#include <flukt/io/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace rigg::detail {

const std::vector<BuiltinWarning>& builtin_warnings() {
    static const std::vector<BuiltinWarning> list{
        {"thrust_ends", "The thrust ends at zero", {"thrust"}, {}, false},
        {"mass_flow", "The mass falls only while the motor burns", {"mass", "thrust"}, {}, false},
        {"thrust_to_weight",
         "Thrust-to-weight ratio at lift-off",
         {"thrust", "mass"},
         {{"min", "1", 5.0}, {"over", "s", 0.5}},
         false},
        {"static_margin", "Static margin", {"xcp", "xcg", "reference_length"}, {{"min", "1", 1.0}}, false},
        {"rail_exit_speed", "Speed leaving the rail", {}, {{"min", "m/s", 15.0}, {"phase", "", "rail"}}, true},
    };
    return list;
}

const BuiltinWarning* find_builtin_warning(std::string_view name) {
    for (const BuiltinWarning& w : builtin_warnings()) {
        if (w.name == name) {
            return &w;
        }
    }
    return nullptr;
}

json warning_settings(const BuiltinWarning& w, const json& given, const json& base, const std::string& where) {
    json out = base.is_object() ? base : json::object();
    for (const WarningSetting& s : w.settings) {
        if (!out.contains(s.name)) {
            out[s.name] = s.default_value;
        }
    }
    if (given == true) {
        return out;
    }
    if (!given.is_object()) {
        throw flukt::ConfigError(where, "expected true, false, or an object of the warning's limits");
    }
    std::vector<std::string> names;
    for (const WarningSetting& s : w.settings) {
        names.push_back(s.name);
    }
    for (const auto& [key, value] : given.items()) {
        const auto s = std::find_if(w.settings.begin(), w.settings.end(), [&](const WarningSetting& k) { return k.name == key; });
        const std::string at = flukt::join_path(where, key);
        if (s == w.settings.end()) {
            const std::string close = flukt::closest_match(key, names);
            throw flukt::ConfigError(at, "the warning " + w.name + " has no limit \"" + key + "\"" +
                                             (close.empty() ? "" : "; did you mean \"" + close + "\"?") +
                                             (names.empty() ? "; it has none" : "; its limits are " + join(names)));
        }
        if (s->unit.empty()) {
            if (!value.is_string() || value.get<std::string>().empty()) {
                throw flukt::ConfigError(at, "expected a name, found " + flukt::describe_type(value));
            }
            out[key] = value;
        } else if (value.is_string()) {
            try {
                out[key] = parse_quantity(value.get<std::string>(), s->unit, "", "the limit");
            } catch (const Error& e) {
                throw flukt::ConfigError(at, e.what());
            }
        } else {
            out[key] = flukt::number_in(value, s->unit, at);
        }
    }
    return out;
}

std::vector<TemplateWarning> design_warnings(const Template& t, const json& extension_warnings,
                                             std::vector<Problem>& problems) {
    if (extension_warnings == false) {
        return {};
    }
    std::vector<TemplateWarning> out = t.warnings;
    if (!extension_warnings.is_object()) {
        return out;
    }
    std::vector<std::string> names;
    for (const TemplateWarning& w : t.warnings) {
        names.push_back(w.name);
    }
    const std::string pointer = std::string(extension_pointer) + "/warnings";
    for (const auto& [name, given] : extension_warnings.items()) {
        const std::string at = pointer + "/" + jsonc::escape_token(name);
        const auto it = std::find_if(out.begin(), out.end(), [&](const TemplateWarning& w) { return w.name == name; });
        if (it == out.end()) {
            const std::string close = flukt::closest_match(name, names);
            problems.push_back({at, "the template " + t.name + " has no warning \"" + name + "\"" +
                                        (close.empty() ? "" : "; did you mean \"" + close + "\"?") +
                                        (names.empty() ? "" : " Its warnings are " + join(names))});
            continue;
        }
        if (given == false) {
            out.erase(it);
            continue;
        }
        const std::string where = jsonc::describe_pointer(at);
        try {
            it->settings = warning_settings(*find_builtin_warning(name), given, it->settings, where);
        } catch (const flukt::ConfigError& e) {
            // At the limit, if the problem is with one.
            const std::string limit = e.where().starts_with(where + ".") ? e.where().substr(where.size() + 1) : "";
            problems.push_back({limit.empty() ? at : at + "/" + jsonc::escape_token(limit), e.message()});
        }
    }
    return out;
}

std::string warning_phase(const std::vector<TemplateWarning>& warnings) {
    for (const TemplateWarning& w : warnings) {
        if (w.name == "rail_exit_speed") {
            return w.settings.value("phase", "");
        }
    }
    return {};
}

json WarningResult::to_json() const {
    json out = {{"warning", warning}, {"title", title}, {"state", state}, {"message", message}};
    if (value) {
        out["value"] = *value;
    }
    return out;
}

namespace {

/// A slot's value in the vehicle's setup: a table of one input, or a single value (one point
/// with no input).
struct Series {
    std::vector<double> x;
    std::vector<double> y;

    [[nodiscard]] bool single() const { return x.empty(); }

    /// The value at x, linearly between the points and held beyond them.
    [[nodiscard]] double at(double at_x) const {
        if (single() || at_x <= x.front()) {
            return y.front();
        }
        if (at_x >= x.back()) {
            return y.back();
        }
        const auto upper = std::upper_bound(x.begin(), x.end(), at_x);
        const std::size_t i = static_cast<std::size_t>(upper - x.begin());
        const double f = (at_x - x[i - 1]) / (x[i] - x[i - 1]);
        return y[i - 1] + f * (y[i] - y[i - 1]);
    }

    /// The integral from a to b.
    [[nodiscard]] double integral(double a, double b) const {
        std::vector<double> points{a};
        for (double p : x) {
            if (p > a && p < b) {
                points.push_back(p);
            }
        }
        points.push_back(b);
        double sum = 0.0;
        for (std::size_t i = 1; i < points.size(); ++i) {
            sum += 0.5 * (at(points[i - 1]) + at(points[i])) * (points[i] - points[i - 1]);
        }
        return sum;
    }
};

/// Why a warning could not be checked.
struct NotChecked {
    std::string why;
};

/// A number for a warning's message: three significant digits.
std::string short_number(double x) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.3g", x);
    return buffer;
}

/// The slot's value in the vehicle's setup, following variables that name others.
Series slot_series(const json& v, const Template& t, const std::string& name, const std::string& folder,
                   const Files& files) {
    const Slot* slot = t.find_slot(name);
    if (slot == nullptr) {
        throw NotChecked{"the template has no slot " + name};
    }
    const json* value = jsonc::lookup(v, slot->at);
    const json* variables = jsonc::lookup(v, "/setup/variables");
    std::string id;
    for (int depth = 0; value != nullptr && value->is_string() && depth < 16; ++depth) {
        const std::string text = value->get<std::string>();
        if (!is_name(text) || variables == nullptr || !variables->is_object() || !variables->contains(text)) {
            throw NotChecked{"the slot " + name + " is filled by an expression, " + text};
        }
        id = text;
        value = &variables->at(text);
    }
    if (value == nullptr) {
        throw NotChecked{"the slot " + name + " is not filled"};
    }
    if (value->is_number()) {
        return {{}, {value->get<double>()}};
    }
    if (flukt::has_unit(*value)) {
        try {
            return {{}, {flukt::number_in(*value, slot->unit, slot->at)}};
        } catch (const flukt::ConfigError& e) {
            throw NotChecked{"the slot " + name + ": " + e.message()};
        }
    }
    if (!value->is_object() || !value->contains("table")) {
        throw NotChecked{"the slot " + name + " is not filled by a table or a number"};
    }
    const json& table = value->at("table");
    const json inputs = value->value("inputs", json::array());
    if (!inputs.is_array() || inputs.size() != 1) {
        throw NotChecked{"the table " + id + " of the slot " + name + " is not over one input"};
    }
    Series out;
    if (table.is_string()) {
        const std::string path = join_path(folder, table.get<std::string>());
        const std::optional<std::string> text = files.read(path);
        if (!text) {
            throw NotChecked{"cannot read " + path + ", the table of the slot " + name};
        }
        if (path.size() < 4 || path.compare(path.size() - 4, 4, ".csv") != 0) {
            throw NotChecked{"the table of the slot " + name + " is not in a CSV file"};
        }
        try {
            const Table1 read = read_csv_table(*text, path, "", "");
            out = {read.inputs, read.values};
        } catch (const Error& e) {
            throw NotChecked{e.what()};
        }
    } else {
        const json* axis = jsonc::lookup(table, "/axes/0");
        const json* values = jsonc::lookup(table, "/values");
        if (axis == nullptr || values == nullptr || !axis->is_array() || !values->is_array() || axis->empty() ||
            axis->size() != values->size()) {
            throw NotChecked{"the table " + id + " of the slot " + name + " is not a table of one input"};
        }
        for (std::size_t i = 0; i < axis->size(); ++i) {
            if (!(*axis)[i].is_number() || !(*values)[i].is_number()) {
                throw NotChecked{"the table " + id + " of the slot " + name + " has a point that is not a number"};
            }
            out.x.push_back((*axis)[i].get<double>());
            out.y.push_back((*values)[i].get<double>());
        }
    }
    if (out.x.empty()) {
        throw NotChecked{"the table of the slot " + name + " is empty"};
    }
    return out;
}

/// The time the thrust ends: the first point of zero after the last point above it; infinity
/// if it never ends.
double burnout(const Series& thrust) {
    if (thrust.y.back() > 0.0) {
        return std::numeric_limits<double>::infinity();
    }
    std::size_t last = thrust.y.size();
    for (std::size_t i = 0; i < thrust.y.size(); ++i) {
        if (thrust.y[i] > 0.0) {
            last = i;
        }
    }
    return last == thrust.y.size() ? (thrust.single() ? 0.0 : thrust.x.front()) : thrust.x[last + 1];
}

constexpr double standard_gravity = 9.80665;

WarningResult check_one(const TemplateWarning& w, const BuiltinWarning& builtin, const json& v, const Template& t,
                        const std::string& folder, const Files& files, const json& flukt_report) {
    WarningResult r{w.name, builtin.title, "ok", "", std::nullopt};
    const auto series = [&](const std::string& slot) { return slot_series(v, t, slot, folder, files); };
    const auto warn = [&](const std::string& message) {
        r.state = "warning";
        r.message = message;
    };
    if (w.name == "thrust_ends") {
        const Series thrust = series("thrust");
        const double end = thrust.y.back();
        if (end > 0.0) {
            warn("the thrust ends at " + short_number(end) + " N, not at zero" +
                 (thrust.single() ? "" : ", at " + short_number(thrust.x.back()) + " s") +
                 ": beyond its table the motor would not stop, and the boost phase, which ends when the thrust is "
                 "zero, would not end. End the thrust table with a point at zero");
        } else {
            r.message = "the thrust ends at zero, at " + short_number(burnout(thrust)) + " s";
        }
        r.value = end;
    } else if (w.name == "mass_flow") {
        const Series mass = series("mass");
        const Series thrust = series("thrust");
        for (std::size_t i = 1; i < mass.y.size(); ++i) {
            if (mass.y[i] > mass.y[i - 1] * (1.0 + 1e-9)) {
                warn("the mass rises from " + short_number(mass.y[i - 1]) + " to " + short_number(mass.y[i]) +
                     " kg between " + short_number(mass.x[i - 1]) + " and " + short_number(mass.x[i]) +
                     " s: Flukt would take mass flowing in through the nozzle");
                return r;
            }
        }
        const double end = burnout(thrust);
        const double burnt = mass.at(0.0) - mass.at(end);
        const double after = std::isfinite(end) ? mass.at(end) - mass.y.back() : 0.0;
        if (after > 1e-9 * std::max(1.0, mass.y.front())) {
            warn("the mass falls by " + short_number(after) + " kg after the thrust ends at " + short_number(end) +
                 " s: Flukt takes the mass's fall as propellant leaving the nozzle, which the motor does not do "
                 "without thrust. Let the mass table end where the thrust does");
            r.value = after;
        } else {
            r.message = "the mass falls by " + short_number(burnt) + " kg while the motor burns, and not after";
            r.value = 0.0;
        }
    } else if (w.name == "thrust_to_weight") {
        const Series thrust = series("thrust");
        const Series mass = series("mass");
        const double over = w.settings.at("over").get<double>();
        const double min = w.settings.at("min").get<double>();
        const double weight = mass.at(0.0) * standard_gravity;
        if (over <= 0.0 || weight <= 0.0) {
            throw NotChecked{"the mass at lift-off is not above zero"};
        }
        const double ratio = thrust.integral(0.0, over) / over / weight;
        r.value = ratio;
        const std::string what = "the thrust is " + short_number(ratio) + " times the weight over the first " +
                                 short_number(over) + " s";
        if (ratio < min) {
            warn(what + ", less than " + short_number(min) +
                 ": the rocket gathers speed slowly, and may leave the rail too slowly to fly straight. A motor with "
                 "more thrust at the start, or a lighter rocket, helps");
        } else {
            r.message = what;
        }
    } else if (w.name == "static_margin") {
        const Series xcp = series("xcp");
        const Series xcg = series("xcg");
        const Series length = series("reference_length");
        if (!length.single() || length.y.front() <= 0.0) {
            throw NotChecked{"the reference length is not a single value above zero"};
        }
        const double l = length.y.front();
        const double cp = xcp.y.front();
        double least = std::numeric_limits<double>::infinity();
        double most = -least;
        double when = 0.0;
        for (std::size_t i = 0; i < xcg.y.size(); ++i) {
            const double margin = (cp - xcg.y[i]) / l;
            if (margin < least) {
                least = margin;
                when = xcg.single() ? 0.0 : xcg.x[i];
            }
            most = std::max(most, margin);
        }
        const double min = w.settings.at("min").get<double>();
        r.value = least;
        std::string what = "the static margin is " + short_number(least);
        if (!xcg.single() && xcg.y.size() > 1 && most > least) {
            what += " to " + short_number(most) + " reference lengths (calibres), the least at " + short_number(when) + " s";
        } else {
            what += " reference lengths (calibres)";
        }
        if (!xcp.single()) {
            what += ", with the centre of pressure at Mach " + short_number(xcp.x.front());
        }
        if (least < min) {
            warn(what + "; less than " + short_number(min) +
                 ", the rocket may not fly straight. Mass further forward, or larger fins or fins further aft, "
                 "raise it");
        } else {
            r.message = what;
        }
    } else if (w.name == "rail_exit_speed") {
        const std::string phase = w.settings.at("phase").get<std::string>();
        const double min = w.settings.at("min").get<double>();
        // The flights: this scenario's, or the template's scenarios flying the vehicle file.
        static const json none = json::array();
        const json* scenarios = jsonc::lookup(flukt_report, "/scenarios");
        const json& list = scenarios != nullptr && scenarios->is_array() ? *scenarios : none;
        bool ran = flukt_report.is_object() && flukt_report.value("ran", false);
        for (const json& s : list) {
            ran = ran || (s.is_object() && s.value("ran", false));
        }
        if (!ran) {
            r.state = "not checked";
            r.message = "rigg check --run flies the scenarios and checks it";
            return r;
        }
        std::vector<std::pair<std::string, const json*>> flights;
        if (const json* end = jsonc::lookup(flukt_report, "/phase_end"); end != nullptr && end->is_object()) {
            flights.emplace_back("", end);
        }
        for (const json& s : list) {
            if (const json* end = jsonc::lookup(s, "/phase_end"); end != nullptr && end->is_object()) {
                flights.emplace_back(s.value("name", ""), end);
            }
        }
        if (flights.empty()) {
            r.state = "not checked";
            r.message = "no flight left the phase " + phase;
            return r;
        }
        const auto slowest = std::min_element(flights.begin(), flights.end(), [](const auto& a, const auto& b) {
            return a.second->value("speed", 0.0) < b.second->value("speed", 0.0);
        });
        const double speed = slowest->second->value("speed", 0.0);
        r.value = speed;
        const std::string what = "the rocket leaves the rail at " + short_number(speed) + " m/s" +
                                 (slowest->first.empty() ? "" : " in the scenario " + slowest->first) + ", after " +
                                 short_number(slowest->second->value("time", 0.0)) + " s";
        if (speed < min) {
            warn(what + "; less than " + short_number(min) +
                 " m/s, it may turn into the wind as it leaves. A longer rail, or more thrust at the start, helps");
        } else {
            r.message = what;
        }
    }
    return r;
}

} // namespace

std::vector<WarningResult> check_warnings(const std::vector<TemplateWarning>& warnings, const json& vehicle,
                                          const Template& t, const std::string& folder, const Files& files,
                                          const json& flukt_report) {
    std::vector<WarningResult> out;
    for (const TemplateWarning& w : warnings) {
        const BuiltinWarning* builtin = find_builtin_warning(w.name);
        if (builtin == nullptr) {
            continue;
        }
        try {
            out.push_back(check_one(w, *builtin, vehicle, t, folder, files, flukt_report));
        } catch (const NotChecked& e) {
            out.push_back({w.name, builtin->title, "not checked", e.why, std::nullopt});
        } catch (const std::exception& e) {
            out.push_back({w.name, builtin->title, "not checked", e.what(), std::nullopt});
        }
    }
    return out;
}

} // namespace rigg::detail
