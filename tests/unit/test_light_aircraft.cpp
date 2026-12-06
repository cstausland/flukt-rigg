// Flukt's example light aircraft (examples/light_aircraft.jsonc in Flukt), set up in the
// template aircraft.propeller (tests/light_aircraft/README.md): the template's starting aircraft
// with its contact points replaced by the example's, as rigg remove and rigg add replace them,
// and its slots filled with the example's numbers, the coefficients turned from the example's
// stability axes into the template's wind axes. Flown through the example's takeoff, climb,
// cruise, approach and landing by the same pilot, it flies as Flukt flies the example. The
// design is left in the build folder, tests/light_aircraft_design, to look at and to fly.

#include <rigg/rigg.hpp>

#include <flukt/io/json.hpp>
#include <flukt/sim/model.hpp>
#include <flukt/sim/simulation.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

using rigg::json;

namespace {

/// Flies a scenario with Flukt and gives its recording "flight", written to `out` rather than to
/// the scenario's file.
flukt::Recording fly(const std::string& path, rigg::Files& files, const std::string& out) {
    json config = flukt::parse_json(*files.read(path), path);
    config["setup"]["record"]["flight"].erase("file");
    // Tighter than the example's 1e-8, so that what is left is the layouts' difference.
    config["setup"]["integrator"] = {{"rtol", 1e-11}, {"atol", 1e-11}};
    const std::string folder = std::filesystem::path(path).parent_path().generic_string();
    flukt::Simulation sim(flukt::build_model(config, folder, flukt::SetupOptions{.files = rigg::flukt_file_provider(files)}));
    const flukt::RunStatus& status = sim.run();
    INFO(path << ": " << status.message);
    CHECK(status.finished());
    sim.write_recording("flight", out);
    return sim.results("flight");
}

} // namespace

TEST_CASE("light aircraft: Flukt's example, set up in the template aircraft.propeller, flies as the example") {
    rigg::DiskFiles files;
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    const std::string design = RIGG_TEST_OUTPUT_DIR "/light_aircraft_design";
    const std::string vehicle = design + "/vehicle.jsonc";
    std::filesystem::remove_all(std::filesystem::path(design));
    (void)rigg::create(catalogue.get("aircraft.propeller"), design, files, {.name = "Flukt's light aircraft", .overwrite = false});

    // The example's contact points, by its names: the nose wheel steers, the main wheels brake.
    for (const char* wheel : {"nose", "left_main", "right_main"}) {
        (void)rigg::remove_member(vehicle, "contact", wheel, catalogue, files);
    }
    (void)rigg::add_member(vehicle, "contact", "nose_gear", catalogue, files);
    (void)rigg::add_member(vehicle, "contact", "left_gear", catalogue, files, {.kind = "wheel", .choices = {{"brake", "left"}}});
    (void)rigg::add_member(vehicle, "contact", "right_gear", catalogue, files, {.kind = "wheel", .choices = {{"brake", "right"}}});

    // What the slots are filled with besides numbers: the coefficients, which the example gives in
    // the stability axes, turned through the sideslip into the wind axes, with its rates over half
    // the span or the chord and the airspeed held above 5 m/s; its rudder the other way round; its
    // engine's torque, which follows the air's density, as power; and its propeller's tables.
    rigg::jsonc::Document doc(*files.read(vehicle), vehicle);
    doc.set("/inputs/air_density", {{"unit", "kg/m^3"}, {"default", 1.225}, {"description", "Density of the air, which the engine's power follows"}});
    doc.set("/setup/variables/propeller_speed/initial", 120.0);
    const std::vector<std::pair<std::string, json>> variables = {
        {"light_p_hat", "aero.angular_velocity.x * 5.5 / max(aero.airspeed, 5)"},
        {"light_q_hat", "aero.angular_velocity.y * 0.75 / max(aero.airspeed, 5)"},
        {"light_r_hat", "aero.angular_velocity.z * 5.5 / max(aero.airspeed, 5)"},
        {"light_alpha_dot_hat", "aero.alpha_rate * 0.75 / max(aero.airspeed, 5)"},
        {"light_drag_stability", "0.030 + 0.055 * (0.30 + 4.8 * aero.alpha)^2"},
        {"light_side_stability", "-0.31 * aero.beta + 0.19 * rudder"},
        {"light_drag", "cos(aero.beta) * light_drag_stability - sin(aero.beta) * light_side_stability"},
        {"light_side", "sin(aero.beta) * light_drag_stability + cos(aero.beta) * light_side_stability"},
        {"light_lift", "0.30 + 4.8 * aero.alpha + 3.9 * light_q_hat + 1.7 * light_alpha_dot_hat - 0.40 * elevator"},
        {"light_roll", "-0.09 * aero.beta - 0.47 * light_p_hat + 0.10 * light_r_hat + 0.18 * aileron"},
        {"light_pitch", "0.04 - 0.85 * aero.alpha - 11 * light_q_hat - 4.5 * light_alpha_dot_hat - 1.25 * elevator"},
        {"light_yaw", "0.065 * aero.beta - 0.03 * light_p_hat - 0.10 * light_r_hat - 0.075 * rudder"},
        {"light_engine_power", "max(throttle, 0.08) * 430 * air_density / 1.225 * engine_speed"},
        {"light_thrust_coefficient", {{"table", {{"axes", {{0, 0.2, 0.4, 0.6, 0.8, 1.0}}}, {"values", {0.095, 0.090, 0.080, 0.064, 0.042, 0.015}}}},
                                      {"inputs", {"vehicle.propeller.advance_ratio"}}, {"out_of_range", "clamp"}}},
        {"light_power_coefficient", {{"table", {{"axes", {{0, 0.2, 0.4, 0.6, 0.8, 1.0}}}, {"values", {0.052, 0.052, 0.050, 0.048, 0.043, 0.032}}}},
                                     {"inputs", {"vehicle.propeller.advance_ratio"}}, {"out_of_range", "clamp"}}},
    };
    for (const auto& [name, value] : variables) {
        doc.set("/setup/variables/" + name, value);
    }
    files.write(vehicle, doc.text());

    const std::vector<std::pair<std::string, json>> slots = {
        {"c_drag", "light_drag"}, {"c_side", "light_side"}, {"c_lift", "light_lift"},
        {"c_roll", "light_roll"}, {"c_pitch", "light_pitch"}, {"c_yaw", "light_yaw"},
        {"reference_area", 16.0}, {"reference_span", 11.0}, {"reference_chord", 1.5},
        // The example's centre of mass is its reference point, and the aerodynamic one.
        {"aero_station", 0.0}, {"aero_waterline", 0.0},
        {"empty_mass", 1000.0}, {"empty_cg_station", 0.0}, {"empty_cg_waterline", 0.0},
        {"empty_ixx", 1200.0}, {"empty_iyy", 1900.0}, {"empty_izz", 2800.0}, {"empty_ixz", 0.0},
        {"fuel_mass", 0.0}, {"fuel_station", 0.0}, {"fuel_waterline", 0.0}, {"fuel_flow", 0.0},
        {"engine_power", "light_engine_power"}, {"gear_ratio", 1.0},
        {"thrust_coefficient", "light_thrust_coefficient"}, {"power_coefficient", "light_power_coefficient"},
        {"propeller_diameter", 1.9}, {"propeller_ixx", 2.0},
        {"propeller_station", -2.0}, {"propeller_buttline", 0.0}, {"propeller_waterline", 0.0},
        {"propeller_sense", 1}, {"shaft_down", 0.0}, {"shaft_right", 0.0}, {"p_factor", 0.0},
        // A fixed pitch: the governor never moves the blades.
        {"min_pitch", 0.35}, {"max_pitch", 0.35},
        {"nose_gear_station", -1.2}, {"nose_gear_buttline", 0.0}, {"nose_gear_waterline", -1.0},
        {"nose_gear_stiffness", 40000.0}, {"nose_gear_damping", 4400.0}, {"nose_gear_steering", 0.5},
        {"left_gear_station", 0.4}, {"left_gear_buttline", -1.25}, {"left_gear_waterline", -1.0},
        {"left_gear_stiffness", 60000.0}, {"left_gear_damping", 6600.0},
        {"right_gear_station", 0.4}, {"right_gear_buttline", 1.25}, {"right_gear_waterline", -1.0},
        {"right_gear_stiffness", 60000.0}, {"right_gear_damping", 6600.0},
        {"tail_skid_station", 4.6}, {"tail_skid_buttline", 0.0}, {"tail_skid_waterline", -0.35},
        {"tail_skid_stiffness", 100000.0}, {"tail_skid_damping", 5000.0}, {"tail_skid_friction", 0.4},
    };
    for (const auto& [slot, value] : slots) {
        (void)rigg::fill(vehicle, slot, value, catalogue, files);
    }
    // The other contact slots are the example's, Flukt's defaults: friction 0.8, rolling friction
    // 0.02, cornering 8, and the damping in rebound the same as in compression.
    const json fit = rigg::check(vehicle, catalogue, files, {.flukt = false});
    INFO(fit.dump(2));
    CHECK(fit["fits"] == true);
    CHECK(fit["members"].size() == 4);

    const std::string scenario = design + "/scenarios/light_aircraft.jsonc";
    files.write(scenario, *files.read(RIGG_SOURCE_DIR "/tests/light_aircraft/light_aircraft.jsonc"));
    const flukt::Recording ours = fly(scenario, files, design + "/light_aircraft.csv");
    const flukt::Recording example =
        fly(RIGG_FLUKT_SOURCE_DIR "/examples/light_aircraft.jsonc", files, design + "/flukt_example.csv");

    // The rows of the same moments, in order. Ours has one more: where its propeller passes the
    // end of its tables, at an advance ratio of 1 in the approach, Flukt warns that it has left
    // the vehicle's envelope and records the moment; the example's tables are not a vehicle's.
    const std::vector<double>& our_time = ours.column("time");
    const std::vector<double>& example_time = example.column("time");
    std::vector<std::pair<std::size_t, std::size_t>> rows;
    std::vector<double> only_ours;
    for (std::size_t i = 0, j = 0; i < our_time.size() && j < example_time.size();) {
        if (std::abs(our_time[i] - example_time[j]) < 1e-6) {
            rows.emplace_back(i++, j++);
        } else if (our_time[i] < example_time[j]) {
            only_ours.push_back(our_time[i++]);
        } else {
            FAIL("the example has a row at " << example_time[j] << " s that ours does not");
            ++j;
        }
    }
    MESSAGE(rows.size() << " rows to " << example_time.back() << " s, and ours at " << only_ours.size() << " moments more");
    CHECK(rows.size() == example.rows());
    REQUIRE(only_ours.size() == 1);
    CHECK(only_ours[0] == doctest::Approx(143.7173).epsilon(1e-6));

    // Each quantity to a millionth of its largest value in the flight (tests/light_aircraft/README.md).
    // The angle of attack is compared above 5 m/s, the example's least airspeed for its rates: at
    // the stop, at 0.2 m/s, a ten-millionth of a metre a second moves it by 1e-5 degrees.
    const std::vector<double>& airspeed = example.column("aero.airspeed");
    for (const std::string& column : example.columns) {
        const std::string mine = column == "prop.thrust" ? "propeller.thrust"
                                 : column == "elevator"  ? "pilot_elevator"
                                 : column == "throttle"  ? "pilot_throttle"
                                                         : column;
        const std::vector<double>& a = ours.column(mine);
        const std::vector<double>& b = example.column(column);
        double largest = 0.0;
        double at = 0.0;
        double scale = 0.0;
        for (const auto& [i, j] : rows) {
            scale = std::max(scale, std::abs(b[j]));
            if (column == "aero.alpha" && airspeed[j] < 5.0) {
                continue;
            }
            if (std::abs(a[i] - b[j]) > largest) {
                largest = std::abs(a[i] - b[j]);
                at = example_time[j];
            }
        }
        MESSAGE(column << ": " << largest << " at " << at << " s, of values up to " << scale);
        CHECK(largest <= 1e-6 * scale);
    }
}
