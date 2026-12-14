// Flukt's example CubeSat (examples/cubesat_detumble.jsonc in Flukt), set up in the template
// spacecraft.satellite (tests/cubesat/README.md): the template's starting satellite without its
// wheels, its slots filled with the example's numbers by rigg fill, and its plates, of which the
// example has none, replaced by rigg import --plates with one of no area. Flown through the
// example's flight, it detumbles as Flukt's example does. The design is left in the build
// folder, tests/cubesat_design, to look at and to fly.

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

/// Flies a configuration with Flukt, at the integrator's tolerances `tolerance`, recording what
/// the two flights are compared by as "flight", written to `out`.
flukt::Recording fly(const std::string& path, rigg::Files& files, const std::string& out, double tolerance) {
    json config = flukt::parse_json(*files.read(path), path);
    config["setup"]["integrator"] = {{"rtol", tolerance}, {"atol", tolerance}};
    config["setup"]["record"] = {
        {"flight",
         {{"variables", {"time", "state.angular_velocity", "magnetic.field_body", "mag.field", "dipole_x", "dipole_y", "dipole_z",
                         "geo.latitude", "geo.longitude", "geo.altitude"}},
          {"every", 10},
          {"units", {{"state.angular_velocity", "deg/s"}, {"geo.latitude", "deg"}, {"geo.longitude", "deg"}}}}}};
    const std::string folder = std::filesystem::path(path).parent_path().generic_string();
    flukt::Simulation sim(flukt::build_model(config, folder, flukt::SetupOptions{.files = rigg::flukt_file_provider(files)}));
    const flukt::RunStatus& status = sim.run();
    INFO(path << ": " << status.message);
    CHECK(status.finished());
    sim.write_recording("flight", out);
    return sim.results("flight");
}

} // namespace

TEST_CASE("cubesat: Flukt's example, set up in the template spacecraft.satellite, detumbles as the example") {
    rigg::DiskFiles files;
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    const std::string design = RIGG_TEST_OUTPUT_DIR "/cubesat_design";
    const std::string vehicle = design + "/vehicle.jsonc";
    std::filesystem::remove_all(std::filesystem::path(design));
    (void)rigg::create(catalogue.get("spacecraft.satellite"), design, files, {.name = "Flukt's example CubeSat", .overwrite = false});

    // The example's CubeSat: 4 kg in 10 x 10 x 34 cm, the long axis along x; torquers of
    // 0.2 A m^2 with the B-dot law's gain of 2e4 A m^2 s/T; a residual dipole; a magnetometer
    // with a little noise and no bias. No wheels, and no surfaces that light or air push on.
    for (const char* wheel : {"rw1", "rw2", "rw3", "rw4"}) {
        (void)rigg::remove_member(vehicle, "wheel", wheel, catalogue, files);
    }
    const std::vector<std::pair<std::string, json>> slots = {
        {"mass", 4.0}, {"ixx", 0.0067}, {"iyy", 0.0419}, {"izz", 0.0419}, {"ixy", 0.0}, {"ixz", 0.0}, {"iyz", 0.0},
        {"center_of_mass_x", 0.0}, {"center_of_mass_y", 0.0}, {"center_of_mass_z", 0.0},
        {"torquer_max_dipole", 0.2}, {"residual_dipole_x", 0.002}, {"residual_dipole_y", -0.001}, {"residual_dipole_z", 0.003},
        {"magnetometer_noise", 1e-8}, {"magnetometer_bias", 0.0}, {"magnetometer_resolution", 1e-9},
        {"bdot_gain", 2e4}, {"detumbled_rate", 0.0},
    };
    for (const auto& [slot, value] : slots) {
        (void)rigg::fill(vehicle, slot, value, catalogue, files);
    }
    for (const char* model : {"surfaces", "arrays"}) {
        rigg::PlatesOptions o;
        o.model = model;
        (void)rigg::import_plates(vehicle, RIGG_SOURCE_DIR "/tests/cubesat/no_plates.csv", files, o);
    }
    const json fit = rigg::check(vehicle, catalogue, files, {.flukt = false});
    INFO(fit.dump(2));
    CHECK(fit["fits"] == true);

    // The example's flight: its own file, and its world flying the design. Both at the
    // integrator's tolerances of 1e-12, so that what is left is the layouts' difference.
    const std::string scenario = design + "/scenarios/example_detumble.jsonc";
    files.write(scenario, *files.read(RIGG_SOURCE_DIR "/tests/cubesat/detumble.jsonc"));
    const flukt::Recording ours = fly(scenario, files, design + "/example_detumble.csv", 1e-12);
    const flukt::Recording theirs =
        fly(RIGG_FLUKT_SOURCE_DIR "/examples/cubesat_detumble.jsonc", files, design + "/flukt_example.csv", 1e-12);

    // Row by row, every 10 s for three hours.
    const std::vector<double>& our_time = ours.column("time");
    const std::vector<double>& their_time = theirs.column("time");
    REQUIRE(our_time.size() == their_time.size());
    MESSAGE(their_time.size() << " rows to " << their_time.back() << " s");
    CHECK(their_time.back() == 10800.0);

    // Each quantity to a millionth of its largest value in the flight (tests/cubesat/README.md).
    for (const std::string& column : theirs.columns) {
        const std::vector<double>& a = ours.column(column);
        const std::vector<double>& b = theirs.column(column);
        double largest = 0.0;
        double at = 0.0;
        double scale = 0.0;
        for (std::size_t i = 0; i < b.size(); ++i) {
            scale = std::max(scale, std::abs(b[i]));
            if (std::abs(a[i] - b[i]) > largest) {
                largest = std::abs(a[i] - b[i]);
                at = their_time[i];
            }
        }
        MESSAGE(column << ": " << largest << " at " << at << " s, of values up to " << scale);
        CHECK(largest <= 1e-6 * scale);
    }

    // It slows from 10 deg/s, and the flight stays in the phase detumble.
    const std::vector<double>& x = ours.column("state.angular_velocity.x");
    const std::vector<double>& y = ours.column("state.angular_velocity.y");
    const std::vector<double>& z = ours.column("state.angular_velocity.z");
    const double start = std::sqrt(x.front() * x.front() + y.front() * y.front() + z.front() * z.front());
    const double end = std::sqrt(x.back() * x.back() + y.back() * y.back() + z.back() * z.back());
    MESSAGE("the rate falls from " << start << " to " << end << " deg/s");
    CHECK(end < 0.2 * start);
}
