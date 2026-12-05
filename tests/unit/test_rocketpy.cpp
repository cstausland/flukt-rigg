// The RocketPy check case (tests/rocketpy/README.md): the rocket of Flukt's comparison with
// RocketPy 1.13.0, put into the template rocket.passive_axisymmetric with rigg import and
// rigg fill from RocketPy's numbers in RocketPy's own conventions, and flown against
// RocketPy's flight with Flukt's check cases. The design is left in the build folder,
// tests/rocketpy_design, to look at and to fly.

#include <rigg/rigg.hpp>

#include <doctest/doctest.h>

#include <cstdio>
#include <filesystem>
#include <string>

using rigg::json;
using rigg::jsonc::ordered_json;

namespace {

const std::string source = RIGG_SOURCE_DIR "/tests/rocketpy";

} // namespace

TEST_CASE("RocketPy: the rocket template flies RocketPy's rocket as RocketPy does") {
    rigg::DiskFiles files;
    const std::string design = RIGG_TEST_OUTPUT_DIR "/rocketpy_design";
    std::filesystem::remove_all(std::filesystem::path(design));
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    (void)rigg::create(catalogue.get("rocket.passive_axisymmetric"), design, files,
                       {.name = "RocketPy's 5-inch hobby rocket", .overwrite = false});
    const std::string vehicle = design + "/vehicle.jsonc";
    const json rocket = json::parse(*files.read(source + "/rocket.json"));

    // The single values first, so that the coefficients convert to this reference.
    const auto fill = [&](const std::string& slot, const json& value) {
        (void)rigg::fill(vehicle, slot, value, catalogue, files);
    };
    fill("reference_area", rocket["reference_area"]);
    fill("reference_length", rocket["reference_length"]);
    fill("nozzle_position", rocket["nozzle_position"]);
    fill("nozzle_exit_area", 0);  // RocketPy's thrust does not change with the ambient pressure.
    fill("xcg", rocket["nose_tip_ahead_of_centre_of_dry_mass"]);  // The propellant is centred on it.
    fill("clp", 0);  // RocketPy's flight has no roll: no cant, no roll moment.
    fill("cld", 0);

    // The tables, as RocketPy gives them.
    const auto import = [&](const std::string& table, const std::string& slot, const std::string& id,
                            const rigg::Convention& convention, const std::string& phase = {}) {
        rigg::ImportOptions o;
        o.slot = slot;
        o.id = id;
        o.convention = convention;
        o.fill = true;
        o.where.phase = phase;
        return rigg::import_table(vehicle, source + "/tables/" + table, catalogue, files, o);
    };
    rigg::Convention from_cdm;  // Positions from the centre of dry mass, positive towards the nose.
    from_cdm.origin = rocket["nose_tip_ahead_of_centre_of_dry_mass"].get<double>();
    from_cdm.forward = true;
    rigg::Convention per_l_over_v;
    per_l_over_v.rate_divisor = 1.0;
    (void)import("cna.csv", "cna", "cna_rocketpy", {});
    const auto xcp = import("cp.csv", "xcp", "xcp_rocketpy", from_cdm);
    const auto cmq = import("cmq.csv", "cmq", "cmq_rocketpy", per_l_over_v);
    (void)import("cd_power_on.csv", "cd", "cd_power_on", {});
    (void)import("cd_power_off.csv", "cd", "cd_power_off", {}, "coast");
    (void)import("mass.csv", "mass", "mass_rocketpy", {});
    (void)import("ixx.csv", "ixx", "ixx_rocketpy", {});
    (void)import("iyy.csv", "iyy", "iyy_rocketpy", {});
    (void)import("thrust.csv", "thrust", "thrust_rocketpy", {});
    CHECK(xcp.conversions.size() == 1);
    CHECK(cmq.conversions == std::vector<std::string>{"damping per omega L / V to per omega L / (2 V)"});

    // The check case: RocketPy's flight.
    for (const char* file : {"rocketpy.jsonc", "rocketpy_atmosphere.jsonc", "rocketpy_reference.csv"}) {
        files.write(design + "/checks/" + file, *files.read(source + "/checks/" + file));
    }
    // Just above the differences the comparison finds (tests/rocketpy/README.md): the centre of
    // mass 0.54 m north, 0.78 m east and 1.70 m in height at the apogee, the axis 0.0009.
    ordered_json tolerances = ordered_json::object();
    tolerances["default"] = {{"atol", 0.0015}};
    tolerances["time"] = {{"atol", 1e-9}};
    tolerances["cdm.north"] = {{"atol", 0.7}};
    tolerances["cdm.east"] = {{"atol", 1.0}};
    tolerances["cdm.altitude"] = {{"atol", 2.0}};
    ordered_json check = ordered_json::object();
    check["name"] = "rocketpy";
    check["description"] = "RocketPy 1.14.0's flight of the same rocket, from the rail to the apogee";
    check["scenario"] = "checks/rocketpy.jsonc";
    check["recorder"] = "check";
    check["reference"] = "checks/rocketpy_reference.csv";
    check["tolerances"] = tolerances;
    rigg::jsonc::Document doc(*files.read(vehicle), vehicle);
    doc.set_ordered("/checks", ordered_json::array({check}), "RocketPy's flight of the same rocket (tests/rocketpy/README.md).");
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

TEST_CASE("RocketPy: the template's example rocket, from the methods, flies as RocketPy flies it") {
    // The example inputs, without the nozzle's exit: RocketPy's thrust does not change with the
    // ambient pressure, and RocketPy is given OpenRocket's drag, which keeps the base drag while
    // the motor burns (tests/rocketpy/README.md, "The example rocket").
    rigg::DiskFiles files;
    const std::string design = RIGG_TEST_OUTPUT_DIR "/rocketpy_example_design";
    std::filesystem::remove_all(std::filesystem::path(design));
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    (void)rigg::create(catalogue.get("rocket.passive_axisymmetric"), design, files,
                       {.name = "The template's example rocket", .overwrite = false});
    const std::string vehicle = design + "/vehicle.jsonc";
    (void)rigg::write_example_inputs(vehicle, catalogue, files);
    {
        rigg::jsonc::Document doc(*files.read(vehicle), vehicle);
        doc.remove("/extensions/flukt.rigg/inputs/motor/exit_diameter");
        files.write(vehicle, doc.text());
    }
    const rigg::GenerateResult generated = rigg::generate(vehicle, catalogue, files);
    CHECK(generated.left.empty());

    // The check case: RocketPy's flight. The design flies to within 0.39 m north, 0.29 m east and
    // 1.04 m in height of it, to 2499 m, and its axis within 0.0003 (tests/rocketpy/README.md);
    // the tolerances are just above.
    for (const char* file : {"example.jsonc", "example_atmosphere.jsonc", "example_reference.csv"}) {
        files.write(design + "/checks/" + file, *files.read(source + "/example/" + file));
    }
    ordered_json tolerances = ordered_json::object();
    tolerances["default"] = {{"atol", 0.0005}};
    tolerances["time"] = {{"atol", 1e-9}};
    tolerances["cdm.north"] = {{"atol", 0.5}};
    tolerances["cdm.east"] = {{"atol", 0.4}};
    tolerances["cdm.altitude"] = {{"atol", 1.3}};
    ordered_json check = ordered_json::object();
    check["name"] = "rocketpy";
    check["description"] = "RocketPy 1.14.0's flight of the example rocket, from the rail to shortly before the apogee";
    check["scenario"] = "checks/example.jsonc";
    check["recorder"] = "check";
    check["reference"] = "checks/example_reference.csv";
    check["tolerances"] = tolerances;
    rigg::jsonc::Document doc(*files.read(vehicle), vehicle);
    doc.set_ordered("/checks", ordered_json::array({check}),
                    "RocketPy's flight of the same rocket (tests/rocketpy/README.md, \"The example rocket\").");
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
