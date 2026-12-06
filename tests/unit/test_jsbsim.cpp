// The JSBSim check case (tests/jsbsim/README.md): the template aircraft.tables' starting
// aircraft, a made-up jet trainer, flown through a manoeuvre with every control against JSBSim
// 1.3.3's flight of the same aircraft, written as a JSBSim aircraft term by term. The design is
// left in the build folder, tests/jsbsim_design, to look at and to fly.

#include <rigg/rigg.hpp>

#include <doctest/doctest.h>

#include <filesystem>
#include <string>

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
