// Flukt's example launcher (examples/vehicles/example_launcher in Flukt), set up in the template
// rocket.guided (tests/example_launcher/README.md): the template's starting launcher with its
// slots filled with the example's numbers, the example's drag split into the template's axial and
// normal force. Flown in three degrees of freedom through the example's check case, it flies as
// Flukt flies the example. The design is left in the build folder,
// tests/example_launcher_design, to look at and to fly.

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

/// Flies a scenario with Flukt and gives its recording "check", written to `out`.
flukt::Recording fly(const std::string& path, rigg::Files& files, const std::string& out) {
    const json config = flukt::parse_json(*files.read(path), path);
    const std::string folder = std::filesystem::path(path).parent_path().generic_string();
    flukt::Simulation sim(flukt::build_model(config, folder, flukt::SetupOptions{.files = rigg::flukt_file_provider(files)}));
    const flukt::RunStatus& status = sim.run();
    INFO(path << ": " << status.message);
    CHECK(status.finished());
    sim.write_recording("check", out);
    return sim.results("check");
}

} // namespace

TEST_CASE("example launcher: Flukt's example, set up in the template rocket.guided, flies as the example") {
    rigg::DiskFiles files;
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    const std::string design = RIGG_TEST_OUTPUT_DIR "/example_launcher_design";
    const std::string vehicle = design + "/vehicle.jsonc";
    const std::string example = RIGG_FLUKT_SOURCE_DIR "/examples/vehicles/example_launcher";
    std::filesystem::remove_all(std::filesystem::path(design));
    (void)rigg::create(catalogue.get("rocket.guided"), design, files, {.name = "Flukt's example launcher", .overwrite = false});

    // The example's drag, one coefficient of the Mach number along the air's velocity, as the
    // template's axial and normal force: C_A = C_D cos(alpha_total) and C_N = C_D sin(alpha_total)
    // add up to it at any angle of attack.
    files.write(design + "/data/example_drag.csv", *files.read(example + "/data/drag_coefficient.csv"));
    rigg::jsonc::Document doc(*files.read(vehicle), vehicle);
    doc.set("/setup/variables/example_drag", {{"table", "data/example_drag.csv"}, {"inputs", {"aero.mach"}}, {"out_of_range", "clamp"}});
    doc.set("/setup/variables/example_ca", "example_drag * cos(aero.alpha_total)");
    doc.set("/setup/variables/example_cn", "example_drag * sin(aero.alpha_total)");
    files.write(vehicle, doc.text());

    const std::vector<std::pair<std::string, json>> slots = {
        // No fairing; no tower and no pitch-over: the first stage's pitch program flies from
        // lift-off, as the example's.
        {"fairing_mass", 0.0}, {"tower_height", 0.0}, {"pitchover_start", 0.0}, {"reference_area", 1.13},
        {"first_dry_mass", 900.0}, {"first_dry_station", 14.0}, {"first_propellant_mass", 10000.0}, {"first_propellant_station", 12.5},
        {"first_thrust", 220000.0}, {"first_isp", 310.0}, {"first_exit_area", 0.4},
        {"first_ca_burning", "example_ca"}, {"first_ca", "example_ca"}, {"first_cn", "example_cn"},
        {"first_ignition_delay", 0.0}, {"first_coast_time", 0.0}, {"first_program", 1},
        {"second_dry_mass", 200.0}, {"second_dry_station", 5.0}, {"second_propellant_mass", 2400.0}, {"second_propellant_station", 4.5},
        {"second_thrust", 30000.0}, {"second_isp", 345.0}, {"second_exit_area", 0.1},
        {"second_ca_burning", "example_ca"}, {"second_ca", "example_ca"}, {"second_cn", "example_cn"},
        // The example's four seconds from the first stage's burnout to the second's ignition.
        {"second_ignition_delay", 4.0},
    };
    for (const auto& [slot, value] : slots) {
        (void)rigg::fill(vehicle, slot, value, catalogue, files);
    }
    const json fit = rigg::check(vehicle, catalogue, files, {.flukt = false});
    INFO(fit.dump(2));
    CHECK(fit["fits"] == true);
    CHECK(fit["members"].size() == 2);

    const std::string scenario = design + "/scenarios/example_ascent.jsonc";
    files.write(scenario, *files.read(RIGG_SOURCE_DIR "/tests/example_launcher/ascent.jsonc"));
    const flukt::Recording ours = fly(scenario, files, design + "/example_ascent.csv");
    const flukt::Recording theirs = fly(example + "/checks/ascent.jsonc", files, design + "/flukt_example.csv");

    // The rows of the same moments. A recorder writes a row at each change of phase, before and
    // after it, and the template's profile has more phases, several of them over at once: at
    // lift-off, and at the first stage's burnout, where its coast of no time and its separation
    // end together. At each moment the first rows and the last rows are paired. Ours has two
    // moments more, its events: the gravity turn at 25 s, which its pitch program leaves alone,
    // and the fairing's jettison, of no mass here.
    const std::vector<double>& our_time = ours.column("time");
    const std::vector<double>& their_time = theirs.column("time");
    const auto moments = [](const std::vector<double>& time) {
        std::vector<std::pair<std::size_t, std::size_t>> out;  // the first and the last row of each
        for (std::size_t i = 0; i < time.size(); ++i) {
            if (!out.empty() && std::abs(time[i] - time[out.back().first]) < 1e-6) {
                out.back().second = i;
            } else {
                out.emplace_back(i, i);
            }
        }
        return out;
    };
    const auto our_moments = moments(our_time);
    const auto their_moments = moments(their_time);
    std::vector<std::pair<std::size_t, std::size_t>> rows;
    std::vector<double> only_ours;
    for (std::size_t i = 0, j = 0; i < our_moments.size() && j < their_moments.size();) {
        const double a = our_time[our_moments[i].first];
        const double b = their_time[their_moments[j].first];
        if (std::abs(a - b) < 1e-6) {
            rows.emplace_back(our_moments[i].first, their_moments[j].first);
            rows.emplace_back(our_moments[i].second, their_moments[j].second);
            ++i;
            ++j;
        } else if (a < b) {
            only_ours.push_back(a);
            ++i;
        } else {
            FAIL("the example has a row at " << b << " s that ours does not");
            ++j;
        }
    }
    MESSAGE(their_moments.size() << " moments to " << their_time.back() << " s, and ours at " << only_ours.size() << " more");
    CHECK(rows.size() == 2 * their_moments.size());
    REQUIRE(only_ours.size() == 2);
    CHECK(only_ours[0] == doctest::Approx(25.0));
    CHECK(only_ours[1] == doctest::Approx(168.97).epsilon(1e-4));
    // Both end at the second stage's burnout.
    CHECK(our_time.back() == doctest::Approx(their_time.back()).epsilon(1e-9));
    CHECK(rows.back().first == our_time.size() - 1);

    // Each quantity to a millionth of its largest value in the flight (tests/example_launcher/README.md).
    for (const std::string& column : theirs.columns) {
        const std::vector<double>& a = ours.column(column);
        const std::vector<double>& b = theirs.column(column);
        double largest = 0.0;
        double at = 0.0;
        double scale = 0.0;
        for (const auto& [i, j] : rows) {
            scale = std::max(scale, std::abs(b[j]));
            if (std::abs(a[i] - b[j]) > largest) {
                largest = std::abs(a[i] - b[j]);
                at = their_time[j];
            }
        }
        MESSAGE(column << ": " << largest << " at " << at << " s, of values up to " << scale);
        CHECK(largest <= 1e-6 * scale);
    }
}
