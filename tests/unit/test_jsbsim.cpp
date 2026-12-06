// The JSBSim check case (tests/jsbsim/README.md): the template aircraft.tables' starting
// aircraft, a made-up jet trainer, flown through a manoeuvre with every control against JSBSim
// 1.3.3's flight of the same aircraft, written as a JSBSim aircraft term by term. The design is
// left in the build folder, tests/jsbsim_design, to look at and to fly.

#include <rigg/rigg.hpp>

#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

using rigg::json;
using rigg::jsonc::ordered_json;

TEST_CASE("JSBSim: the template's starting aircraft flies as JSBSim flies it") {
    const std::string source = RIGG_SOURCE_DIR "/tests/jsbsim";
    rigg::DiskFiles files;
    const std::string design = RIGG_TEST_OUTPUT_DIR "/jsbsim_design";
    std::filesystem::remove_all(std::filesystem::path(design));
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    (void)rigg::create(catalogue.get("aircraft.tables"), design, files, {.name = {}, .overwrite = false});
    const std::string vehicle = design + "/vehicle.jsonc";
    for (const char* file : {"jsbsim.jsonc", "jsbsim_reference.csv"}) {
        files.write(design + "/checks/" + file, *files.read(source + "/checks/" + file));
    }

    // Just above the differences the comparison finds (tests/jsbsim/README.md): 1.4 cm of height,
    // 6 cm north after 18 km, 0.0033 deg/s of roll rate in the Dutch roll after the rudder's
    // doublet, where the roll rate reaches 9.8 deg/s.
    ordered_json tolerances = ordered_json::object();
    const auto allow = [&](const char* column, double atol) { tolerances[column] = {{"atol", atol}}; };
    allow("time", 1e-9);
    allow("geo.latitude", 1e-6);
    allow("geo.longitude", 1.2e-7);
    allow("geo.altitude", 0.02);
    allow("body.yaw", 0.001);
    allow("body.pitch", 0.0005);
    allow("body.roll", 0.0012);
    allow("aero.airspeed", 0.0012);
    allow("aero.alpha", 0.0004);
    allow("aero.beta", 0.001);
    allow("state.angular_velocity.x", 0.004);
    allow("state.angular_velocity.y", 0.0012);
    allow("state.angular_velocity.z", 0.0015);
    allow("engine.magnitude", 0.012);
    allow("vehicle.fuel.mass", 1e-4);
    ordered_json check = ordered_json::object();
    check["name"] = "jsbsim";
    check["description"] = "JSBSim 1.3.3's flight of the same aircraft, through a manoeuvre with every control";
    check["scenario"] = "checks/jsbsim.jsonc";
    check["recorder"] = "check";
    check["reference"] = "checks/jsbsim_reference.csv";
    check["tolerances"] = tolerances;
    rigg::jsonc::Document doc(*files.read(vehicle), vehicle);
    doc.set_ordered("/checks", ordered_json::array({check}), "JSBSim's flight of the same aircraft (tests/jsbsim/README.md).");
    files.write(vehicle, doc.text());

    const json r = rigg::check(vehicle, catalogue, files, {.flukt = true, .run = true});
    const json& result = r["flukt"]["checks"][0];
    for (const json& d : result["largest_differences"]) {
        MESSAGE(d["column"].get<std::string>() << ": " << d["difference"].get<double>() << " at " << d["time"].get<double>()
                                               << " s (allowed " << d["allowed"].get<double>() << ")");
    }
    INFO(r.dump(2));
    CHECK(r["fits"] == true);
    CHECK(result["passed"] == true);
    CHECK(r["passed"] == true);
}

TEST_CASE("JSBSim: the template aircraft.propeller's starting aircraft flies and rolls as JSBSim's") {
    const std::string source = RIGG_SOURCE_DIR "/tests/jsbsim";
    rigg::DiskFiles files;
    const std::string design = RIGG_TEST_OUTPUT_DIR "/jsbsim_propeller_design";
    std::filesystem::remove_all(std::filesystem::path(design));
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    (void)rigg::create(catalogue.get("aircraft.propeller"), design, files, {.name = {}, .overwrite = false});
    const std::string vehicle = design + "/vehicle.jsonc";
    for (const char* check : {"propeller_governed", "propeller_fixed", "propeller_ground"}) {
        for (const std::string& file : {std::string(check) + ".jsonc", std::string(check) + "_reference.csv"}) {
            files.write(design + "/checks/" + file, *files.read(source + "/checks/" + file));
        }
    }

    // Just above the differences the comparison finds (tests/jsbsim/README.md). In the air: 4 mm
    // of height after 110 s, 0.0013 deg/s of yaw rate after the rudder's doublet, 0.08 rpm of the
    // propeller's speed as the governor follows the lever. On the ground, where the two differ by
    // design: 0.24 degrees of pitch as JSBSim settles from Flukt's state at rest, 0.04 degrees of
    // yaw as the brakes let go, 5 cm along the runway after 185 m.
    const auto tolerances = [](const std::vector<std::pair<const char*, double>>& allowed) {
        ordered_json t = ordered_json::object();
        t["time"] = {{"atol", 1e-9}};
        for (const auto& [column, atol] : allowed) {
            t[column] = {{"atol", atol}};
        }
        return t;
    };
    const ordered_json in_flight = tolerances({
        {"geo.latitude", 3e-7}, {"geo.longitude", 6e-7}, {"geo.altitude", 0.005},
        {"body.yaw", 0.0007}, {"body.pitch", 0.0005}, {"body.roll", 0.0005},
        {"aero.airspeed", 0.0006}, {"aero.alpha", 0.00025}, {"aero.beta", 0.0004},
        {"state.angular_velocity.x", 0.0008}, {"state.angular_velocity.y", 0.0012}, {"state.angular_velocity.z", 0.0018},
        {"propeller_speed", 0.1}, {"blade_pitch", 5e-5}, {"propeller.thrust", 0.45}, {"vehicle.fuel.mass", 1e-5},
    });
    const ordered_json on_the_ground = tolerances({
        {"geo.latitude", 7e-7}, {"geo.longitude", 8e-7}, {"geo.altitude", 0.0005},
        {"body.yaw", 0.05}, {"body.pitch", 0.3}, {"body.roll", 0.006}, {"aero.airspeed", 0.008},
        {"state.angular_velocity.x", 0.45}, {"state.angular_velocity.y", 0.7}, {"state.angular_velocity.z", 0.4},
        {"propeller_speed", 0.001}, {"blade_pitch", 1e-5}, {"propeller.thrust", 0.15}, {"vehicle.fuel.mass", 1e-6},
        {"nose.compression", 0.007}, {"left_main.compression", 0.003}, {"right_main.compression", 0.003},
    });
    ordered_json checks = ordered_json::array();
    const auto add = [&](const char* name, const char* description, const ordered_json& allowed) {
        ordered_json check = ordered_json::object();
        check["name"] = name;
        check["description"] = description;
        check["scenario"] = std::string("checks/") + name + ".jsonc";
        check["recorder"] = "check";
        check["reference"] = std::string("checks/") + name + "_reference.csv";
        check["tolerances"] = allowed;
        checks.push_back(check);
    };
    add("propeller_governed", "JSBSim 1.3.3's flight of the same aircraft, through a manoeuvre with every control, the propeller governed", in_flight);
    add("propeller_fixed", "The same, the propeller's pitch fixed", in_flight);
    add("propeller_ground", "JSBSim 1.3.3's run-up against the brakes and takeoff run to 30 m/s", on_the_ground);
    rigg::jsonc::Document doc(*files.read(vehicle), vehicle);
    doc.set_ordered("/checks", checks, "JSBSim's flights of the same aircraft (tests/jsbsim/README.md).");
    files.write(vehicle, doc.text());

    const json r = rigg::check(vehicle, catalogue, files, {.flukt = true, .run = true});
    REQUIRE(r["flukt"]["checks"].size() == 3);
    for (const json& result : r["flukt"]["checks"]) {
        for (const json& d : result["largest_differences"]) {
            MESSAGE(result["name"].get<std::string>() << ", " << d["column"].get<std::string>() << ": " << d["difference"].get<double>()
                                                      << " at " << d["time"].get<double>() << " s (allowed " << d["allowed"].get<double>() << ")");
        }
    }
    INFO(r.dump(2));
    CHECK(r["fits"] == true);
    for (const json& result : r["flukt"]["checks"]) {
        CHECK(result["passed"] == true);
    }
    CHECK(r["passed"] == true);
}

TEST_CASE("JSBSim: the template rocket.guided's starting launcher flies into orbit as JSBSim flies it") {
    const std::string source = RIGG_SOURCE_DIR "/tests/jsbsim";
    rigg::DiskFiles files;
    const std::string design = RIGG_TEST_OUTPUT_DIR "/jsbsim_launcher_design";
    std::filesystem::remove_all(std::filesystem::path(design));
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    (void)rigg::create(catalogue.get("rocket.guided"), design, files, {.name = {}, .overwrite = false});
    const std::string vehicle = design + "/vehicle.jsonc";
    for (const char* file : {"launcher.jsonc", "launcher_reference.csv"}) {
        files.write(design + "/checks/" + file, *files.read(source + "/checks/" + file));
    }

    // Just above the differences the comparison finds (tests/jsbsim/README.md), which come mostly
    // from JSBSim's step: its rocket engine starts its thrust a step late, and the gravity turn
    // magnifies that to 21 m of height at 400 s and 0.07 m/s of speed at the cut-off. Times match
    // within a microsecond, as the integrator locates the phases' starts, which count the rows.
    ordered_json tolerances = ordered_json::object();
    tolerances["time"] = {{"atol", 1e-6}};
    for (const auto& [column, atol] : std::vector<std::pair<const char*, double>>{
             {"geo.latitude", 1e-4}, {"geo.longitude", 3e-4}, {"geo.altitude", 30.0}, {"geo.speed", 0.1},
             {"geo.flight_path_angle", 0.003}, {"body.pitch", 0.003}, {"aero.alpha", 0.007}, {"aero.beta", 0.003},
             {"mach_below_86_km", 1.5e-4}, {"aero.dynamic_pressure", 3.0},
             {"state.angular_velocity.x", 3e-5}, {"state.angular_velocity.y", 0.003}, {"state.angular_velocity.z", 1.5e-4},
             {"vehicle.mass", 1.5e-4}, {"command_elevation", 5e-5}, {"command_azimuth", 1.5e-5},
             {"pitch_error", 5e-5}, {"yaw_error", 3e-5}, {"roll_error", 7e-7},
             {"gimbal_pitch_command", 3e-5}, {"gimbal_yaw_command", 5e-6}, {"roll_command", 5e-4},
             {"orbit.apoapsis_altitude", 30.0}, {"orbit.periapsis_altitude", 200.0}}) {
        tolerances[column] = {{"atol", atol}};
    }
    ordered_json check = ordered_json::object();
    check["name"] = "launcher";
    check["description"] = "JSBSim 1.3.3's flight of the same launcher into orbit through the wind";
    check["scenario"] = "checks/launcher.jsonc";
    check["recorder"] = "check";
    check["reference"] = "checks/launcher_reference.csv";
    check["tolerances"] = tolerances;
    rigg::jsonc::Document doc(*files.read(vehicle), vehicle);
    doc.set_ordered("/checks", ordered_json::array({check}), "JSBSim's flight of the same launcher (tests/jsbsim/README.md).");
    files.write(vehicle, doc.text());

    const json r = rigg::check(vehicle, catalogue, files, {.flukt = true, .run = true});
    REQUIRE(r["flukt"]["checks"].size() == 1);
    const json& result = r["flukt"]["checks"][0];
    for (const json& d : result["largest_differences"]) {
        MESSAGE(d["column"].get<std::string>() << ": " << d["difference"].get<double>() << " at " << d["time"].get<double>()
                                               << " s (allowed " << d["allowed"].get<double>() << ")");
    }
    INFO(r.dump(2));
    CHECK(r["fits"] == true);
    CHECK(result["passed"] == true);
    CHECK(r["passed"] == true);
}
