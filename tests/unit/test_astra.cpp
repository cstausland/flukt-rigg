// The ASTRA check (tests/astra/README.md): a Totex TA1000 sounding balloon set up in the template
// aerostat.balloon by rigg fill, rigg import and one expression by hand, flown by Flukt through
// ASTRA's air and wind, against ASTRA's own flight of it (tests/astra/astra_flight.csv, made by
// tests/astra/make_reference.py in an environment of ASTRA's own). The design is left in the build
// folder, tests/astra_design, to look at and to fly.

#include <rigg/rigg.hpp>

#include <flukt/io/json.hpp>
#include <flukt/sim/model.hpp>
#include <flukt/sim/simulation.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using rigg::json;

namespace {

/// The rows of ASTRA's flight: time, altitude, north and east.
struct AstraRow {
    double time;
    double altitude;
    double north;
    double east;
};

std::vector<AstraRow> astra_flight(const rigg::Files& files) {
    std::vector<AstraRow> rows;
    std::istringstream in(*files.read(RIGG_SOURCE_DIR "/tests/astra/astra_flight.csv"));
    std::string line;
    bool heading = true;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        if (heading) {
            heading = false;
            continue;
        }
        std::istringstream cells(line);
        std::string cell;
        std::vector<double> x;
        while (std::getline(cells, cell, ',')) {
            x.push_back(std::stod(cell));
        }
        rows.push_back({x[0], x[1], x[2], x[3]});
    }
    return rows;
}

} // namespace

TEST_CASE("ASTRA: a TA1000 in the template aerostat.balloon flies as ASTRA flies it, but for how ASTRA flies") {
    rigg::DiskFiles files;
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    const std::string design = RIGG_TEST_OUTPUT_DIR "/astra_design";
    const std::string vehicle = design + "/vehicle.jsonc";
    std::filesystem::remove_all(std::filesystem::path(design));
    (void)rigg::create(catalogue.get("aerostat.balloon"), design, files, {.name = "ASTRA's TA1000", .overwrite = false});
    const json astra = flukt::parse_json(*files.read(RIGG_SOURCE_DIR "/tests/astra/astra_flight.json"), "astra_flight.json");

    // ASTRA's balloon. Its gas is a mixture of helium and air; the gas constant that gives
    // ASTRA's mass of gas for the free lift, with Flukt's gas constant of air. ASTRA's payload
    // train is a sphere 0.1 m across, with the balloon's drag coefficient, which at its Reynolds
    // numbers is always the higher one. Its parachute opens at once. No added mass.
    const double gas_constant =
        287.0530720470647 * astra.at("air_molar_mass").get<double>() / astra.at("gas_molar_mass").get<double>();
    const double payload = astra.at("payload_mass");
    const double high_cd = astra.at("cd").at("high");
    const double low_cd = astra.at("cd").at("low");
    const double train = astra.at("train_sphere_diameter");
    const std::vector<std::pair<std::string, json>> slots = {
        {"gas_constant", gas_constant},
        {"free_lift", astra.at("nozzle_lift").get<double>() - payload},
        {"envelope_mass", astra.at("balloon_mass")},
        {"burst_diameter", astra.at("burst_diameter")},
        {"remains_fraction", astra.at("remains_fraction")},
        {"payload_mass", payload},
        {"payload_drag_area", high_cd * std::numbers::pi * train * train / 4.0},
        {"added_mass_coefficient", 0.0},
        {"parachute_drag_area",
         astra.at("parachute_cd").get<double>() * astra.at("parachute_reference_area").get<double>()},
        {"parachute_fill_time", 0.0},
    };
    for (const auto& [slot, value] : slots) {
        (void)rigg::fill(vehicle, slot, value, catalogue, files);
    }
    // ASTRA's drag coefficient: the higher one up to the transition, falling linearly to the
    // lower one across the band, which a table of four points gives exactly.
    const double transition = astra.at("cd").at("transition");
    const double band = astra.at("cd").at("band");
    std::ostringstream cd;
    cd.precision(17);
    cd << "reynolds_number,cd\n0," << high_cd << "\n" << transition << "," << high_cd << "\n" << transition + band << ","
       << low_cd << "\n1e8," << low_cd << "\n";
    files.write(design + "/astra_cd.csv", cd.str());
    rigg::ImportOptions table;
    table.slot = "cd";
    table.id = "cd_astra";
    table.fill = true;
    (void)rigg::import_table(vehicle, design + "/astra_cd.csv", catalogue, files, table);
    // ASTRA's viscosity, by Sutherland's law with its own constants, by hand: a layout variable,
    // which the design then no longer fits.
    rigg::jsonc::Document doc(*files.read(vehicle), vehicle);
    doc.set("/setup/variables/viscosity",
            "1.827e-5 * (air_temperature / 288.15)^1.5 * (0.999 * 288.15 + 120) / (0.999 * air_temperature + 120)");
    files.write(vehicle, doc.text());

    // The flight, with ASTRA's air and wind put in by rigg import.
    const std::string scenario = design + "/scenarios/astra_flight.jsonc";
    files.write(scenario, *files.read(RIGG_SOURCE_DIR "/tests/astra/flight.jsonc"));
    files.write(design + "/astra_air.csv", *files.read(RIGG_SOURCE_DIR "/tests/astra/astra_air.csv"));
    rigg::SoundingOptions sounding;
    sounding.id = "astra";
    const rigg::SoundingResult imported = rigg::import_sounding(scenario, design + "/astra_air.csv", files, sounding);
    CHECK(imported.wind);
    CHECK(imported.air);
    CHECK(imported.points == 1599);

    // Flies the design, and gives its recording and its burst: the time, and the altitude, north
    // and east there.
    struct Flight {
        flukt::Recording recording;
        double burst_time = 0.0;
        std::vector<double> burst;
    };
    const auto fly = [&](const std::string& out) {
        json config = flukt::parse_json(*files.read(scenario), scenario);
        config["setup"]["integrator"] = {{"rtol", 1e-10}, {"atol", 1e-10}};
        flukt::Simulation sim(flukt::build_model(config, design + "/scenarios",
                                                 flukt::SetupOptions{.files = rigg::flukt_file_provider(files)}));
        sim.set_snapshot_variables({"geo.altitude", "geo.north", "geo.east", "diameter"});
        const flukt::RunStatus& status = sim.run();
        INFO(status.message);
        REQUIRE(status.finished());
        sim.write_recording("flight", out);
        Flight f{sim.results("flight"), 0.0, {}};
        for (const flukt::LogEntry& e : sim.events()) {
            if (e.text.rfind("phase 'ascent' ended", 0) == 0) {
                f.burst_time = e.time;
                f.burst = e.values;
            }
        }
        REQUIRE(f.burst_time > 0.0);
        return f;
    };
    const std::vector<AstraRow> theirs = astra_flight(files);
    const double astra_top_time = astra.at("highest").at("time");
    const double astra_top = astra.at("highest").at("altitude");
    const double astra_burst = astra.at("burst_altitude");
    const AstraRow& landed = theirs.back();
    const auto top_row = std::find_if(theirs.begin(), theirs.end(), [&](const AstraRow& r) { return r.time == astra_top_time; });
    REQUIRE(top_row != theirs.end());

    // Each bursting where its own diameter reaches the burst diameter. ASTRA's flight turns
    // before that: it bursts at the first moment its integrator tries past the burst, and goes
    // on from the last moment it kept, before (tests/astra/README.md).
    const Flight first = fly(design + "/astra_flight.csv");
    CHECK(first.burst.at(3) == doctest::Approx(astra.at("burst_diameter").get<double>()).epsilon(1e-9));
    MESSAGE("burst: Flukt at " << first.burst[0] << " m after " << first.burst_time << " s; ASTRA's flight turns at "
                               << astra_top << " m after " << astra_top_time << " s, its burst said to be at "
                               << astra_burst << " m");
    CHECK(first.burst[0] > astra_top);
    CHECK(first.burst[0] < astra_burst);

    // The ascent, every 3 s to ASTRA's highest point: the altitude, and the drift.
    const std::vector<double>& time = first.recording.column("time");
    const std::vector<double>& altitude = first.recording.column("geo.altitude");
    const std::vector<double>& north = first.recording.column("geo.north");
    const std::vector<double>& east = first.recording.column("geo.east");
    double worst_altitude = 0.0;
    double worst_drift = 0.0;
    double worst_drift_altitude = 0.0;
    std::size_t k = 0;
    std::size_t k_top = 0;
    for (const AstraRow& r : theirs) {
        if (r.time > astra_top_time) {
            break;
        }
        while (k < time.size() && time[k] < r.time - 1e-6) {
            ++k;
        }
        REQUIRE(k < time.size());
        REQUIRE(time[k] == doctest::Approx(r.time));
        worst_altitude = std::max(worst_altitude, std::abs(altitude[k] - r.altitude));
        if (const double d = std::hypot(north[k] - r.north, east[k] - r.east); d > worst_drift) {
            worst_drift = d;
            worst_drift_altitude = r.altitude;
        }
        k_top = k;
    }
    MESSAGE("ascent: altitudes apart by up to " << worst_altitude << " m; at " << astra_top_time << " s Flukt at "
                                                << altitude[k_top] << " m. Drifts apart by up to " << worst_drift << " m, at "
                                                << worst_drift_altitude << " m; at ASTRA's top ASTRA north " << top_row->north
                                                << " east " << top_row->east << ", Flukt north " << north[k_top] << " east "
                                                << east[k_top]);
    CHECK(worst_altitude < 20.0);
    CHECK(worst_drift < 120.0);
    const double first_apart = std::hypot(north.back() - landed.north, east.back() - landed.east);
    MESSAGE("landing: ASTRA after " << landed.time << " s, north " << landed.north << " east " << landed.east
                                    << "; Flukt after " << time.back() << " s, north " << north.back() << " east "
                                    << east.back() << ": apart by " << first_apart << " m, of a drift of "
                                    << std::hypot(landed.north, landed.east) << " m");
    CHECK(first_apart < 650.0);

    // Bursting where ASTRA's flight turns: the burst diameter is the diameter Flukt's balloon has
    // at that altitude.
    const std::vector<double>& diameter = first.recording.column("diameter");
    std::size_t j = 1;
    while (altitude[j] < astra_top) {
        ++j;
    }
    const double at_top = diameter[j - 1] + (diameter[j] - diameter[j - 1]) * (astra_top - altitude[j - 1]) /
                                                (altitude[j] - altitude[j - 1]);
    (void)rigg::fill(vehicle, "burst_diameter", at_top, catalogue, files);
    const Flight second = fly(design + "/astra_flight_burst_as_astra.csv");
    const std::vector<double>& north2 = second.recording.column("geo.north");
    const std::vector<double>& east2 = second.recording.column("geo.east");
    const std::vector<double>& time2 = second.recording.column("time");
    const double descent = time2.back() - second.burst_time;
    const double astra_descent = landed.time - astra_top_time;
    const double second_apart = std::hypot(north2.back() - landed.north, east2.back() - landed.east);
    MESSAGE("bursting where ASTRA turns: at " << second.burst[0] << " m after " << second.burst_time << " s; down in "
                                              << descent << " s, ASTRA in " << astra_descent << " s; landed north "
                                              << north2.back() << " east " << east2.back() << ", apart by " << second_apart
                                              << " m");
    MESSAGE("drift in the descent: ASTRA north " << landed.north - top_row->north << " east " << landed.east - top_row->east
                                                 << "; Flukt north " << north2.back() - second.burst[1] << " east "
                                                 << east2.back() - second.burst[2] << "; Flukt at its burst north "
                                                 << second.burst[1] << " east " << second.burst[2]);
    CHECK(second.burst[0] == doctest::Approx(astra_top).epsilon(1e-5));
    CHECK(std::abs(descent - astra_descent) < 5.0);
    CHECK(second_apart < 35.0);
}
