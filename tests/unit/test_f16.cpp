// NASA's F-16 in the template aircraft.tables (tests/f16/README.md): the aircraft of NASA's
// check cases for flight simulators, put into the template with rigg import and rigg fill from
// NASA's tables in NASA's own conventions (degrees, feet, slugs, pounds; an aileron positive to
// the left; forces along the body axes), and flown
//
// - against Flukt's own F-16, made from the same data, with every control moving: the two
//   must fly alike to a millionth;
// - against NASA's check case 11, within the range of the three tools that flew it.
//
// The design is left in the build folder, tests/f16_design, to look at and to fly.

#include <rigg/rigg.hpp>

#include <flukt/flukt.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using rigg::json;

namespace {

const std::string source = RIGG_SOURCE_DIR "/tests/f16";
const std::string design = RIGG_TEST_OUTPUT_DIR "/f16_design";
constexpr double pi = 3.14159265358979323846;
constexpr double ft = 0.3048;
constexpr double lbf = 4.4482216152605;
constexpr double knot = 1852.0 / 3600.0;
constexpr double deg = pi / 180.0;

json with_unit(const json& value, const char* unit) {
    return json{{"value", value}, {"unit", unit}};
}

/// Builds the design once: the template's starting aircraft, made into NASA's F-16.
void build_design() {
    static bool built = false;
    if (built) {
        return;
    }
    rigg::DiskFiles files;
    std::filesystem::remove_all(std::filesystem::path(design));
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    (void)rigg::create(catalogue.get("aircraft.tables"), design, files, {.name = "NASA's F-16", .overwrite = false});
    const std::string vehicle = design + "/vehicle.jsonc";
    const json f16 = json::parse(*files.read(source + "/f16.json"));
    const auto fill = [&](const std::string& slot, const json& value) {
        (void)rigg::fill(vehicle, slot, value, catalogue, files);
    };

    // The single values first, so that the coefficients convert to this reference: none do.
    fill("reference_area", with_unit(f16["reference_area"], "ft^2"));
    fill("reference_span", with_unit(f16["reference_span"], "ft"));
    fill("reference_chord", with_unit(f16["reference_chord"], "ft"));
    // NASA's centre of mass lies 1.132 ft ahead of the aerodynamic reference point, which is at
    // station zero; the engine pushes along the body x axis through both. The fuel is a point
    // mass on the centre of mass that the engine does not use, so that the mass and the
    // inertia are NASA's.
    const double fuel = 50.0;  // slug
    const json cg = with_unit(-f16["cg_ahead_of_reference"].get<double>(), "ft");
    fill("empty_mass", with_unit(f16["mass"].get<double>() - fuel, "slug"));
    fill("fuel_mass", with_unit(fuel, "slug"));
    fill("empty_ixx", with_unit(f16["ixx"], "slug ft^2"));
    fill("empty_iyy", with_unit(f16["iyy"], "slug ft^2"));
    fill("empty_izz", with_unit(f16["izz"], "slug ft^2"));
    fill("empty_ixz", with_unit(f16["ixz"], "slug ft^2"));
    fill("empty_cg_station", cg);
    fill("empty_cg_waterline", 0);
    fill("fuel_station", cg);
    fill("fuel_waterline", 0);
    fill("aero_station", 0);
    fill("aero_waterline", 0);
    fill("thrust_station", 0);
    fill("thrust_waterline", 0);
    fill("fuel_flow", 0);
    fill("engine_time_constant", 0);  // NASA's engine follows the power lever at once.

    const auto import = [&](const std::string& table, const std::string& slot, const std::string& id,
                            const std::function<void(rigg::ImportOptions&)>& set = {}) {
        rigg::ImportOptions o;
        o.slot = slot;
        o.id = id;
        o.convention.input_units = {{"alpha", "deg"}};
        // The grids over the sideslip and the angle of attack, which their corner cells name.
        for (const char* grid : {"clt.csv", "cnt.csv", "dclda.csv", "dcldr.csv", "dcnda.csv", "dcndr.csv"}) {
            if (table == grid) {
                o.convention.input_units["beta"] = "deg";
            }
        }
        if (set) {
            set(o);
        }
        return rigg::import_table(vehicle, source + "/tables/" + table, catalogue, files, o);
    };
    const auto over_elevator = [](rigg::ImportOptions& o) {
        o.inputs = {"elevator", "aero.alpha"};
        o.convention.input_units["elevator"] = "deg";
    };
    const auto factor = [](const std::string& name, bool negate = false) {
        return [name, negate](rigg::ImportOptions& o) {
            o.factor = name;
            if (name == "aileron" || name == "rudder") {
                o.convention.unit = "1/deg";
            }
            if (negate) {
                o.convention.negate = {name};
            }
        };
    };
    const auto and_fill = [](const std::function<void(rigg::ImportOptions&)>& set) {
        return [set](rigg::ImportOptions& o) {
            if (set) {
                set(o);
            }
            o.fill = true;
        };
    };

    // The moments are body-axis moments, as the template's: their tables are terms of the sums.
    // NASA's aileron is positive to the left, the template's to the right.
    for (const char* sum : {"c_roll", "c_pitch", "c_yaw"}) {
        fill(sum, 0);
    }
    (void)import("clt.csv", "c_roll", "f16_clt", and_fill({}));
    const rigg::ImportResult dclda = import("dclda.csv", "c_roll", "f16_dclda", and_fill(factor("aileron", true)));
    (void)import("dcldr.csv", "c_roll", "f16_dcldr", and_fill(factor("rudder")));
    (void)import("clp.csv", "c_roll", "f16_clp", and_fill(factor("p_hat")));
    (void)import("clr.csv", "c_roll", "f16_clr", and_fill(factor("r_hat")));
    (void)import("cmt.csv", "c_pitch", "f16_cmt", and_fill(over_elevator));
    (void)import("cmq.csv", "c_pitch", "f16_cmq", and_fill(factor("q_hat")));
    (void)import("cnt.csv", "c_yaw", "f16_cnt", and_fill({}));
    (void)import("dcnda.csv", "c_yaw", "f16_dcnda", and_fill(factor("aileron", true)));
    (void)import("dcndr.csv", "c_yaw", "f16_dcndr", and_fill(factor("rudder")));
    (void)import("cnp.csv", "c_yaw", "f16_cnp", and_fill(factor("p_hat")));
    (void)import("cnr.csv", "c_yaw", "f16_cnr", and_fill(factor("r_hat")));
    CHECK(dclda.term == "aileron * f16_dclda");
    CHECK(dclda.conversions == std::vector<std::string>{"aero.beta from deg to rad", "aero.alpha from deg to rad",
                                                       "aileron the other way round", "values from 1/deg to 1/rad"});

    // NASA's forces are along the body axes, the template's lift, drag and side force along the
    // wind axes: the tables go in as they are, and expressions turn them.
    (void)import("cxt.csv", "c_drag", "f16_cxt", over_elevator);
    (void)import("cxq.csv", "c_drag", "f16_cxq", factor("q_hat"));
    (void)import("czt.csv", "c_lift", "f16_czt");
    (void)import("czq.csv", "c_lift", "f16_czq", factor("q_hat"));
    (void)import("cyp.csv", "c_side", "f16_cyp", factor("p_hat"));
    (void)import("cyr.csv", "c_side", "f16_cyr", factor("r_hat"));
    {
        rigg::jsonc::Document doc(*files.read(vehicle), vehicle);
        const auto set = [&](const std::string& name, const json& value, const std::string& comment) {
            doc.set("/setup/variables/" + name, value, comment);
        };
        set("f16_cy_beta", with_unit(f16["cy_beta"], "1/deg"), "NASA's side force per degree of sideslip.");
        set("f16_cy_aileron", with_unit(-f16["cy_aileron"].get<double>(), "1/deg"),
            "NASA's side force per degree of aileron, negated: NASA's aileron is positive to the left.");
        set("f16_cy_rudder", with_unit(f16["cy_rudder"], "1/deg"), "NASA's side force per degree of rudder.");
        set("f16_cz_elevator", with_unit(f16["cz_elevator"], "1/deg"), "NASA's normal force per degree of elevator.");
        set("f16_cx", "f16_cxt + q_hat * f16_cxq", "NASA's force coefficients along the body axes.");
        set("f16_cy", "aero.beta * f16_cy_beta + aileron * f16_cy_aileron + rudder * f16_cy_rudder + p_hat * f16_cyp + r_hat * f16_cyr", "");
        set("f16_cz", "f16_czt * (1 - aero.beta^2) + elevator * f16_cz_elevator + q_hat * f16_czq", "");
        set("f16_drag", "-(f16_cx * cos(aero.alpha) * cos(aero.beta) + f16_cy * sin(aero.beta) + f16_cz * sin(aero.alpha) * cos(aero.beta))",
            "The same force along the wind axes: drag, side force and lift.");
        set("f16_side", "-f16_cx * cos(aero.alpha) * sin(aero.beta) + f16_cy * cos(aero.beta) - f16_cz * sin(aero.alpha) * sin(aero.beta)", "");
        set("f16_lift", "f16_cx * sin(aero.alpha) - f16_cz * cos(aero.alpha)", "");
        files.write(vehicle, doc.text());
    }
    fill("c_drag", "f16_drag");
    fill("c_side", "f16_side");
    fill("c_lift", "f16_lift");

    // The engine: thrust over the Mach number, the altitude and the power lever.
    (void)import("thrust.csv", "thrust", "f16_thrust", [](rigg::ImportOptions& o) {
        o.inputs = {"aero.mach", "geo.altitude", "engine_throttle"};
        o.convention.unit = "lbf";
        o.convention.input_units = {{"altitude", "ft"}, {"engine_throttle", "%"}};
        o.fill = true;
    });

    files.write(design + "/scenarios/case11.jsonc", *files.read(source + "/case11.jsonc"));
    built = true;
}

/// The pilot's controls as Flukt's F-16 takes them, added to the trim: stick and pedals -1 to 1,
/// throttle 0 to 1. A doublet of each surface in turn, then the throttle from the trim at 14 %
/// past military power to 64 % and back. The simple control system, off, passes them on
/// straight: elevator -25 degrees per unit of stick, aileron -21.5, rudder -30 per unit of
/// pedal plus 0.008 of the aileron, power lever 100 % per unit of throttle.
const std::string stick = "if(time > 5 && time < 9, 0.1 * sin(pi * (time - 5) / 2), 0)";
const std::string lateral = "if(time > 12 && time < 16, 0.1 * sin(pi * (time - 12) / 2), 0)";
const std::string pedal = "if(time > 20 && time < 24, 0.1 * sin(pi * (time - 20) / 2), 0)";
const std::string throttle =
    "if(time < 28, 0, if(time < 33, 0.25 * (1 - cos(pi * (time - 28) / 5)), if(time < 40, 0.5, "
    "if(time < 45, 0.25 * (1 + cos(pi * (time - 40) / 5)), 0))))";

/// The same controls for the template's F-16: deflections in radians, the aileron positive to
/// the right.
json template_inputs() {
    return {{"elevator_input", "-25 * (" + stick + ") * pi / 180"},
            {"aileron_input", "21.5 * (" + lateral + ") * pi / 180"},
            {"rudder_input", "(-30 * (" + pedal + ") - 0.008 * 21.5 * (" + lateral + ")) * pi / 180"},
            {"throttle_input", throttle}};
}

const json recorded = json::array({"time", "geo.latitude", "geo.longitude", "geo.altitude", "body.yaw", "body.pitch",
                                    "body.roll", "state.angular_velocity", "geo.velocity_ned", "aero.airspeed",
                                    "aero.mach", "aero.alpha", "aero.beta", "aerodynamics.force_body",
                                    "aerodynamics.moment"});

/// A scenario that includes `scenario`, records `recorded` every half second until `stop`, and
/// gives the vehicle `inputs`; with `rtol`, the integrator's tolerances.
json flight(const std::string& scenario, const json& inputs, double stop, double rtol = 0.0) {
    json c = json::object();
    c["format_version"] = 1;
    c["include"] = {scenario};
    if (!inputs.empty()) {
        c["vehicle"]["inputs"] = inputs;
    }
    c["setup"]["record"]["flight"] = nullptr;
    c["setup"]["record"]["compare"] = {{"variables", recorded}, {"every", 0.5}};
    c["setup"]["stop"] = "time >= " + std::to_string(stop);
    if (rtol > 0.0) {
        c["setup"]["integrator"] = {{"rtol", rtol}, {"atol", 100 * rtol}};
    }
    return c;
}

flukt::Recording fly(const json& config) {
    flukt::Simulation sim = flukt::Simulation::from_config(config);
    REQUIRE(sim.run().finished());
    return sim.results("compare");
}

/// The columns to compare, with the position north and east of the start in metres.
std::map<std::string, std::vector<double>> columns(const flukt::Recording& r) {
    std::map<std::string, std::vector<double>> out;
    for (std::size_t i = 0; i < r.columns.size(); ++i) {
        out[r.columns[i]] = r.column(r.columns[i]);
    }
    const std::vector<double> lat = out["geo.latitude"], lon = out["geo.longitude"];
    for (std::size_t k = 0; k < lat.size(); ++k) {
        out["north"].push_back((lat[k] - lat[0]) * 6.371e6);
        out["east"].push_back((lon[k] - lon[0]) * 6.371e6 * std::cos(lat[0]));
    }
    out.erase("geo.latitude");
    out.erase("geo.longitude");
    return out;
}

} // namespace

TEST_CASE("F-16: the template's F-16 flies as Flukt's own F-16, every control moving") {
    // The integrator's error where the doublets start and end, at the case's tolerances (1e-10),
    // would be 2e-5 of the yawing moment; at these it is below 2e-7.
    build_design();
    const flukt::Recording ours = fly(flight(design + "/scenarios/case11.jsonc", template_inputs(), 60.0, 1e-12));
    const flukt::Recording flukts = fly(flight(RIGG_FLUKT_SOURCE_DIR "/examples/f16.jsonc",
                                               {{"f16_control.longStk", stick},
                                                {"f16_control.latStk", lateral},
                                                {"f16_control.pedal", pedal},
                                                {"f16_control.throttle", throttle}},
                                               60.0, 1e-12));
    const auto a = columns(ours);
    const auto b = columns(flukts);
    REQUIRE(a.at("time").size() == b.at("time").size());

    // Each quantity within a millionth of its largest size during the flight.
    std::ostringstream summary;
    for (const auto& column : b) {
        const std::string& name = column.first;
        const std::vector<double>& theirs = column.second;
        const std::vector<double>& mine = a.at(name);
        double largest = 0.0, difference = 0.0, at = 0.0;
        for (double x : theirs) {
            largest = std::max(largest, std::abs(x));
        }
        for (std::size_t k = 0; k < theirs.size(); ++k) {
            if (std::abs(mine[k] - theirs[k]) > difference) {
                difference = std::abs(mine[k] - theirs[k]);
                at = b.at("time")[k];
            }
        }
        summary << " " << name << " " << difference / std::max(largest, 1e-300) << " (t = " << at << ");";
        CAPTURE(name);
        CAPTURE(at);
        CHECK(difference <= 1e-6 * largest);
    }
    MESSAGE("the template's F-16 differs from Flukt's, as a part of each quantity's largest size, by at most:"
            << summary.str());

    // Every control moved the aircraft: the surfaces turned it about each axis, the throttle
    // sped it up.
    const auto range = [&](const std::string& name) {
        const auto [lo, hi] = std::minmax_element(b.at(name).begin(), b.at(name).end());
        return *hi - *lo;
    };
    MESSAGE("ranges: alpha " << range("aero.alpha") / deg << " deg, beta " << range("aero.beta") / deg << " deg, roll rate "
                             << range("state.angular_velocity.x") / deg << " deg/s, airspeed " << range("aero.airspeed")
                             << " m/s");
    CHECK(range("aero.alpha") > 0.5 * deg);
    CHECK(range("aero.beta") > 0.5 * deg);
    CHECK(range("state.angular_velocity.x") > 5 * deg);
    CHECK(range("aero.airspeed") > 5.0);
}

TEST_CASE("F-16: the template's F-16 flies NASA's check case 11 within the range of NASA's tools") {
    build_design();
    const auto ours = columns(fly(flight(design + "/scenarios/case11.jsonc", json::object(), 180.0)));

    // NASA's data: for each quantity the smallest and the largest value of the three tools.
    std::ifstream in(source + "/atmos_11.csv");
    REQUIRE(in);
    std::vector<std::string> names;
    std::vector<std::vector<double>> rows;
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::stringstream cells(line);
        std::vector<std::string> row;
        for (std::string cell; std::getline(cells, cell, ',');) {
            row.push_back(cell);
        }
        if (names.empty()) {
            names = row;
            continue;
        }
        std::vector<double> values;
        for (const std::string& cell : row) {
            values.push_back(cell.empty() ? std::nan("") : std::stod(cell));
        }
        rows.push_back(values);
    }

    // The tools' quantities from ours, in NASA's units, and the margins Flukt's own validation
    // allows beyond the tools' range (Flukt's tests/validation/test_nesc_f16.cpp): the tools
    // trimmed the F-16 a little differently.
    struct Quantity {
        std::string column;
        double scale;
        double margin;
    };
    const std::map<std::string, Quantity> quantities{
        {"altitudeMsl_ft", {"geo.altitude", 1 / ft, 0.5}},
        {"eulerAngle_deg_Yaw", {"body.yaw", 1 / deg, 0.2}},
        {"eulerAngle_deg_Pitch", {"body.pitch", 1 / deg, 0.05}},
        {"eulerAngle_deg_Roll", {"body.roll", 1 / deg, 0.05}},
        {"bodyAngularRateWrtEi_deg_s_Roll", {"state.angular_velocity.x", 1 / deg, 0.1}},
        {"bodyAngularRateWrtEi_deg_s_Pitch", {"state.angular_velocity.y", 1 / deg, 0.1}},
        {"bodyAngularRateWrtEi_deg_s_Yaw", {"state.angular_velocity.z", 1 / deg, 0.1}},
        {"feVelocity_ft_s_X", {"geo.velocity_ned.x", 1 / ft, 1.0}},
        {"feVelocity_ft_s_Y", {"geo.velocity_ned.y", 1 / ft, 1.0}},
        {"feVelocity_ft_s_Z", {"geo.velocity_ned.z", 1 / ft, 0.1}},
        {"trueAirspeed_nmi_h", {"aero.airspeed", 1 / knot, 0.05}},
        {"mach", {"aero.mach", 1.0, 1e-4}},
        {"aero_bodyForce_lbf_X", {"aerodynamics.force_body.x", 1 / lbf, 5.0}},
        {"aero_bodyForce_lbf_Y", {"aerodynamics.force_body.y", 1 / lbf, 5.0}},
        {"aero_bodyForce_lbf_Z", {"aerodynamics.force_body.z", 1 / lbf, 25.0}},
        // About the centre of mass, as about NASA's reference point: both are on the body x axis.
        {"aero_bodyMoment_ftlbf_L", {"aerodynamics.moment.x", 1 / (lbf * ft), 10.0}},
    };
    const std::vector<double>& times = ours.at("time");
    std::ostringstream summary;
    std::size_t compared = 0;
    for (const auto& quantity : quantities) {
        const std::string& name = quantity.first;
        const Quantity& q = quantity.second;
        const auto lo_at = std::find(names.begin(), names.end(), name + "_min");
        REQUIRE(lo_at != names.end());
        const std::size_t lo_column = static_cast<std::size_t>(lo_at - names.begin());
        const std::vector<double>& values = ours.at(q.column);
        double worst = 0.0, worst_at = 0.0;
        for (const std::vector<double>& row : rows) {
            const double lo = row[lo_column], hi = row[lo_column + 1];
            if (std::isnan(lo)) {
                continue;
            }
            const auto k = static_cast<std::size_t>(std::lround(row[0] / 0.5));
            REQUIRE(k < times.size());
            REQUIRE(std::abs(times[k] - row[0]) < 1e-9);
            const double value = values[k] * q.scale;
            const double outside = std::max({0.0, lo - value, value - hi});
            if (outside > worst) {
                worst = outside;
                worst_at = row[0];
            }
            CAPTURE(name);
            CAPTURE(row[0]);
            CHECK(outside <= std::max(q.margin, 0.05 * (hi - lo)));
            ++compared;
        }
        summary << " " << name << " " << worst << " (t = " << worst_at << ");";
    }
    CHECK(compared > 16 * 300);
    MESSAGE("case 11: the template's F-16 is outside the tools' range by at most:" << summary.str());
}
