// Flukt's example weather balloon (examples/weather_balloon.jsonc in Flukt), set up in the template
// aerostat.balloon (tests/weather_balloon/README.md): the template's starting balloon with its
// slots filled with the example's numbers by rigg fill alone. Flown through the example's flight,
// it flies as Flukt flies the example. The design is left in the build folder,
// tests/weather_balloon_design, to look at and to fly.

#include <rigg/rigg.hpp>

#include <flukt/io/json.hpp>
#include <flukt/sim/model.hpp>
#include <flukt/sim/simulation.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

using rigg::json;

namespace {

/// Flies a configuration with Flukt, at the integrator's tolerances `tolerance`, and gives its
/// recording "flight", written to `out`.
flukt::Recording fly(const std::string& path, rigg::Files& files, const std::string& out, double tolerance) {
    json config = flukt::parse_json(*files.read(path), path);
    config["setup"]["integrator"] = {{"rtol", tolerance}, {"atol", tolerance}};
    const std::string folder = std::filesystem::path(path).parent_path().generic_string();
    flukt::Simulation sim(flukt::build_model(config, folder, flukt::SetupOptions{.files = rigg::flukt_file_provider(files)}));
    const flukt::RunStatus& status = sim.run();
    INFO(path << ": " << status.message);
    CHECK(status.finished());
    sim.write_recording("flight", out);
    return sim.results("flight");
}

} // namespace

TEST_CASE("weather balloon: Flukt's example, set up in the template aerostat.balloon, flies as the example") {
    rigg::DiskFiles files;
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    const std::string design = RIGG_TEST_OUTPUT_DIR "/weather_balloon_design";
    const std::string vehicle = design + "/vehicle.jsonc";
    std::filesystem::remove_all(std::filesystem::path(design));
    (void)rigg::create(catalogue.get("aerostat.balloon"), design, files, {.name = "Flukt's example weather balloon", .overwrite = false});

    // The example's balloon: 0.58 kg of helium in a 1.2 kg envelope that bursts at 333 m^3,
    // lifting a 1.0 kg radiosonde and a 0.1 kg parachute, which come down without the envelope.
    // The free lift that gives that much helium, and the diameter of a sphere of that volume.
    const double gas_constant = 2077.1;
    const double free_lift = 0.58 * (gas_constant / 287.0530720470647 - 1.0) - 2.3;
    const double burst_diameter = std::cbrt(6.0 * 333.0 / std::numbers::pi);
    const std::vector<std::pair<std::string, json>> slots = {
        {"gas_constant", gas_constant}, {"free_lift", free_lift}, {"envelope_mass", 1.2},
        {"burst_diameter", burst_diameter}, {"remains_fraction", 0.0}, {"payload_mass", 1.1},
        {"payload_drag_area", 0.0}, {"cd", 0.3}, {"added_mass_coefficient", 0.5},
        {"parachute_drag_area", 0.8}, {"parachute_fill_time", 1.5},
    };
    for (const auto& [slot, value] : slots) {
        (void)rigg::fill(vehicle, slot, value, catalogue, files);
    }
    const json fit = rigg::check(vehicle, catalogue, files, {.flukt = false});
    INFO(fit.dump(2));
    CHECK(fit["fits"] == true);

    // The example's flight: its own file, and its world flying the design. Both at the
    // integrator's tolerances of 1e-12, so that what is left is the layouts' difference.
    const std::string scenario = design + "/scenarios/example_flight.jsonc";
    files.write(scenario, *files.read(RIGG_SOURCE_DIR "/tests/weather_balloon/flight.jsonc"));
    const flukt::Recording ours = fly(scenario, files, design + "/example_flight.csv", 1e-12);
    const flukt::Recording theirs =
        fly(RIGG_FLUKT_SOURCE_DIR "/examples/weather_balloon.jsonc", files, design + "/flukt_example.csv", 1e-12);

    // Row by row: every 10 s, the burst's two rows, and the landing.
    const std::vector<double>& our_time = ours.column("time");
    const std::vector<double>& their_time = theirs.column("time");
    REQUIRE(our_time.size() == their_time.size());
    MESSAGE(their_time.size() << " rows to " << their_time.back() << " s");
    CHECK(their_time.back() > 7000.0);

    // Each quantity to a millionth of its largest value in the flight (tests/weather_balloon/README.md).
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
}
