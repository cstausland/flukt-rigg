// The Basilisk check of spacecraft.satellite (tests/basilisk/README.md): the template's starting
// satellite, as rigg new lays it out, flown by Flukt through tests/basilisk/flight.jsonc from its
// tumble through the detumbling and the Sun's pointing to the Earth's, against the same flight in
// Basilisk, which tests/basilisk/fly_basilisk.py flew and whose results are kept beside it:
// basilisk_flukt_wheels.csv with Flukt's equation for the wheels, and basilisk.csv with
// Basilisk's. The design and Flukt's flight are left in the build folder, tests/basilisk_design,
// to look at.

#include <rigg/rigg.hpp>

#include <flukt/io/json.hpp>
#include <flukt/sim/model.hpp>
#include <flukt/sim/simulation.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

using rigg::json;

namespace {

/// A CSV file of numbers: lines that start with '#' are comments, the first other line names
/// the columns.
struct Table {
    std::vector<std::string> columns;
    std::vector<std::vector<double>> rows;

    std::vector<double> column(const std::string& name) const {
        const auto at = std::find(columns.begin(), columns.end(), name);
        REQUIRE(at != columns.end());
        const auto i = static_cast<std::size_t>(at - columns.begin());
        std::vector<double> out;
        for (const std::vector<double>& row : rows) {
            out.push_back(row[i]);
        }
        return out;
    }
};

std::vector<std::string> cells(const std::string& line) {
    std::vector<std::string> out;
    std::stringstream s(line);
    std::string cell;
    while (std::getline(s, cell, ',')) {
        out.push_back(cell);
    }
    return out;
}

Table read_table(const std::string& path) {
    std::ifstream in(path);
    REQUIRE(in.good());
    Table t;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line.front() == '#') {
            continue;
        }
        if (t.columns.empty()) {
            t.columns = cells(line);
            continue;
        }
        std::vector<double> row;
        for (const std::string& c : cells(line)) {
            row.push_back(std::strtod(c.c_str(), nullptr));
        }
        REQUIRE(row.size() == t.columns.size());
        t.rows.push_back(row);
    }
    return t;
}

/// The row of each time: Flukt records two rows at a phase's end, before and after it; the later
/// one counts.
std::map<double, std::size_t> rows_by_time(const std::vector<double>& time) {
    std::map<double, std::size_t> out;
    for (std::size_t i = 0; i < time.size(); ++i) {
        out[time[i]] = i;
    }
    return out;
}

} // namespace

TEST_CASE("Basilisk: the starting satellite detumbles and points at the Sun and at the Earth as Basilisk flies it") {
    rigg::DiskFiles files;
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    const std::string design = RIGG_TEST_OUTPUT_DIR "/basilisk_design";
    std::filesystem::remove_all(std::filesystem::path(design));
    (void)rigg::create(catalogue.get("spacecraft.satellite"), design, files, {.name = "New satellite", .overwrite = false});

    // The flight of flight.jsonc, beside the design's own scenarios.
    const std::string scenario = design + "/scenarios/flight.jsonc";
    files.write(scenario, *files.read(RIGG_SOURCE_DIR "/tests/basilisk/flight.jsonc"));
    const json config = flukt::parse_json(*files.read(scenario), scenario);
    flukt::Simulation sim(flukt::build_model(config, design + "/scenarios", flukt::SetupOptions{.files = rigg::flukt_file_provider(files)}));
    const flukt::RunStatus& status = sim.run();
    INFO(status.message);
    REQUIRE(status.finished());
    sim.write_recording("flight", design + "/flight.csv");
    sim.write_recording("sun", design + "/sun.csv");
    const flukt::Recording ours = sim.results("flight");
    const std::map<double, std::size_t> our_rows = rows_by_time(ours.column("time"));

    // The Sun that Basilisk was given is where Flukt still puts it.
    {
        const flukt::Recording sun = sim.results("sun");
        const Table kept = read_table(RIGG_SOURCE_DIR "/tests/basilisk/sun.csv");
        const std::map<double, std::size_t> sun_rows = rows_by_time(sun.column("time"));
        const std::vector<double> time = kept.column("time");
        REQUIRE(time.size() == sun.column("time").size());
        for (const std::string& column : kept.columns) {
            const std::vector<double> a = kept.column(column);
            const std::vector<double>& b = sun.column(column);
            double largest = 0.0;
            double scale = 0.0;
            for (std::size_t i = 0; i < time.size(); ++i) {
                const std::size_t j = sun_rows.at(time[i]);
                scale = std::max(scale, std::abs(a[i]));
                largest = std::max(largest, std::abs(a[i] - b[j]));
            }
            INFO("the Sun's " << column);
            CHECK(largest <= 1e-9 * scale);
        }
    }

    // Row by row, every 10 s through 10000 s, each quantity within a fraction of its largest
    // value in the flight, phase by phase: the tumble to 4000 s, the Sun's pointing to 7000 s,
    // and the Earth's (README.md). With Flukt's equation for the wheels, the whole flight. With
    // Basilisk's, whose idle wheels spin on as the body turns under them where Flukt's turn with
    // it, the tumble and so the start of the Sun's pointing differ by a percent; from the Earth's
    // pointing on, the control has taken that out. The Sun's visible fraction within 1e-3, in
    // the penumbra, where Basilisk's Sun is 0.1 % smaller.
    struct Reference {
        const char* file;
        double tumble;  ///< Fractions of the largest value; 0 for not compared.
        double sun;
        double nadir;
    };
    const char* const phases[] = {"tumble", "sun", "nadir"};
    for (const Reference& r : {Reference{"basilisk_flukt_wheels.csv", 2e-4, 1e-4, 2e-5}, Reference{"basilisk.csv", 0.0, 0.0, 2e-4}}) {
        const Table theirs = read_table(std::string(RIGG_SOURCE_DIR "/tests/basilisk/") + r.file);
        const std::vector<double> time = theirs.column("time");
        REQUIRE(time.size() == 1001);
        CHECK(time.back() == 10000.0);
        const double fractions[] = {r.tumble, r.sun, r.nadir};
        for (const std::string& column : theirs.columns) {
            if (column == "time") {
                continue;
            }
            const std::vector<double> b = theirs.column(column);
            const std::vector<double>& a = ours.column(column);
            double scale = 0.0;
            for (const double x : b) {
                if (!std::isnan(x)) {
                    scale = std::max(scale, std::abs(x));
                }
            }
            double largest[3] = {0.0, 0.0, 0.0};
            double at[3] = {0.0, 0.0, 0.0};
            for (std::size_t i = 0; i < time.size(); ++i) {
                const double x = a[our_rows.at(time[i])];
                // The magnetometer has not sampled yet at 0 s, in either.
                CHECK(std::isnan(x) == std::isnan(b[i]));
                if (std::isnan(x) || std::isnan(b[i])) {
                    continue;
                }
                const int phase = time[i] < 4000.0 ? 0 : (time[i] < 7000.0 ? 1 : 2);
                if (std::abs(x - b[i]) > largest[phase]) {
                    largest[phase] = std::abs(x - b[i]);
                    at[phase] = time[i];
                }
            }
            for (int phase = 0; phase < 3; ++phase) {
                const bool compared = fractions[phase] > 0.0 || column == "sunlight.illumination" || column.rfind("state.position", 0) == 0;
                MESSAGE(std::string(r.file) << ", " << column << ", " << std::string(phases[phase]) << ": " << largest[phase] << " at "
                                            << at[phase] << " s, of values up to " << scale
                                            << std::string(compared ? "" : " (not compared)"));
                if (column == "sunlight.illumination") {
                    CHECK(largest[phase] <= 1e-3);
                } else if (column.rfind("state.position", 0) == 0) {
                    // The orbit hardly feels the attitude: within 5 cm in either.
                    CHECK(largest[phase] <= 0.05);
                } else if (compared) {
                    CHECK(largest[phase] <= fractions[phase] * scale);
                }
            }
        }
    }

    // What the flight shows: the pointing within 1 degree from 500 s after it turns to the Sun
    // and to the Earth, and from 600 s after, within 0.6 degrees at the Sun, where the
    // disturbances pull it off by up to 0.57, and 0.2 at the Earth.
    const std::vector<double>& time = ours.column("time");
    const std::vector<double>& error = ours.column("pointing_error");
    double sun = 0.0;
    double earth = 0.0;
    for (std::size_t i = 0; i < time.size(); ++i) {
        const double degrees = error[i] * 180.0 / std::numbers::pi;
        if ((time[i] >= 4500.0 && time[i] < 7000.0) || time[i] >= 7500.0) {
            CHECK(degrees < 1.0);
        }
        if (time[i] >= 4600.0 && time[i] < 7000.0) {
            sun = std::max(sun, degrees);
        }
        if (time[i] >= 7600.0) {
            earth = std::max(earth, degrees);
        }
    }
    MESSAGE("the pointing error from 600 s after each turn: at most " << sun << " degrees at the Sun, " << earth << " at the Earth");
    CHECK(sun < 0.6);
    CHECK(earth < 0.2);
}
