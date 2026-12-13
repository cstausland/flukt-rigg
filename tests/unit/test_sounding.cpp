// Importing a sounding into a scenario (include/rigg/sounding.hpp): the columns and their units,
// the wind's parts, the air joined to the standard atmosphere above the sounding's top, the
// scenario's models, and the mistakes Rigg stops at.

#include <rigg/rigg.hpp>

#include <flukt/models/physics.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

using rigg::json;

namespace {

const rigg::Catalogue& catalogue() {
    static const rigg::Catalogue c = rigg::Catalogue::built_in();
    return c;
}

/// The rows of a table's file Rigg wrote: altitude and value.
std::vector<std::pair<double, double>> table_rows(const rigg::Files& files, const std::string& path) {
    std::vector<std::pair<double, double>> rows;
    std::istringstream in(*files.read(path));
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
        const std::size_t comma = line.find(',');
        rows.emplace_back(std::stod(line.substr(0, comma)), std::stod(line.substr(comma + 1)));
    }
    return rows;
}

json scenario(const rigg::Files& files, const std::string& path) {
    return rigg::jsonc::Document(*files.read(path)).value();
}

/// Options with some fields set.
rigg::SoundingOptions with(const auto& set) {
    rigg::SoundingOptions o;
    set(o);
    return o;
}

std::string error_of(const auto& body) {
    try {
        body();
    } catch (const rigg::Error& e) {
        return e.what();
    }
    return "no error";
}

} // namespace

TEST_CASE("sounding: the wind and the air of a sounding in its own units, flown by Flukt") {
    rigg::MemoryFiles files;
    (void)rigg::create(catalogue().get("aerostat.balloon"), "b", files);
    // As the University of Wyoming's soundings have them, with a line of units, from the top
    // down, a line without the wind and one without a height.
    files.write("b/soundings/day.csv", "# A made-up sounding\n"
                                       "PRES,HGHT,TEMP,DWPT,DRCT,SKNT\n"
                                       "hPa,m,C,C,deg,knot\n"
                                       "120.0,15000,-56.5,-80,250,60\n"
                                       "260.0,10000,-50.0,-70,,\n"
                                       "500.0,5600,-20.0,-30,225,40\n"
                                       "900.0,1000,10.0,5,180,20\n"
                                       "985.0,200,15.0,10,270,10\n"
                                       "990.0,,15.5,10,270,10\n");
    const rigg::SoundingResult r = rigg::import_sounding("b/scenarios/flight.jsonc", "b/soundings/day.csv", files);
    CHECK(r.id == "day");
    CHECK(r.wind);
    CHECK(r.air);
    CHECK(r.points == 5);
    CHECK(r.bottom == 200.0);
    CHECK(r.top == 15000.0);
    CHECK(r.columns == std::map<std::string, std::string>{
                           {"height", "HGHT"}, {"pressure", "PRES"}, {"temperature", "TEMP"}, {"speed", "SKNT"}, {"direction", "DRCT"}});
    CHECK(r.conversions == std::vector<std::string>{"the pressure from hPa to Pa", "the temperature from degC to K",
                                                    "the wind's speed from kt to m/s"});
    CHECK(r.variables == std::vector<std::string>{"wind_north", "wind_east", "sounding_pressure", "sounding_temperature"});
    // The wind's four points go in the scenario; the air, with the standard atmosphere above
    // it, in files.
    CHECK(r.files == std::vector<std::string>{"data/day_pressure.csv", "data/day_temperature.csv"});
    // The starting scenario's wind reads wind_north and wind_east already; its atmosphere was the
    // standard one.
    REQUIRE(r.changes.size() == 1);
    CHECK(r.changes[0].find("the atmosphere, us1976 before,") == 0);
    CHECK(std::any_of(r.notes.begin(), r.notes.end(), [](const std::string& n) { return n.find("no height") != std::string::npos; }));
    CHECK(std::any_of(r.notes.begin(), r.notes.end(), [](const std::string& n) { return n.find("missing at 1 height") != std::string::npos; }));

    const json s = scenario(files, "b/scenarios/flight.jsonc");
    const json& north = s.at("setup").at("variables").at("wind_north");
    const json& east = s.at("setup").at("variables").at("wind_east");
    CHECK(north.at("inputs") == json::array({"geo.altitude"}));
    CHECK(north.at("table").at("axes") == json::array({json::array({200.0, 1000.0, 5600.0, 15000.0})}));
    // From the west at 200 m, blowing east; from the south at 1000 m, blowing north.
    const double knot = 1852.0 / 3600.0;
    CHECK(east.at("table").at("values")[0].get<double>() == doctest::Approx(10 * knot));
    CHECK(std::abs(north.at("table").at("values")[0].get<double>()) < 1e-9);
    CHECK(north.at("table").at("values")[1].get<double>() == doctest::Approx(20 * knot));
    CHECK(north.at("table").at("values")[2].get<double>() == doctest::Approx(40 * knot * std::sqrt(0.5)));
    CHECK(east.at("table").at("values")[2].get<double>() == doctest::Approx(40 * knot * std::sqrt(0.5)));
    const json& air = s.at("setup").at("models").at("atmosphere");
    CHECK(air.at("type") == "custom");
    CHECK(air.at("pressure") == "sounding_pressure");
    CHECK(air.at("temperature") == "sounding_temperature");
    CHECK(s.at("setup").at("variables").at("sounding_pressure").at("table") == "data/day_pressure.csv");

    // The air: the sounding's five heights, then every 250 m to 50 km and every kilometre to 86 km.
    const auto pressure = table_rows(files, "b/scenarios/data/day_pressure.csv");
    const auto temperature = table_rows(files, "b/scenarios/data/day_temperature.csv");
    REQUIRE(pressure.size() == 5 + 140 + 36);
    CHECK(pressure[0] == std::pair{200.0, 98500.0});
    CHECK(temperature[0].second == doctest::Approx(288.15));
    CHECK(pressure[4] == std::pair{15000.0, 12000.0});
    CHECK(pressure[5].first == 15250.0);
    CHECK(pressure.back().first == 86000.0);
    for (std::size_t k = 1; k < pressure.size(); ++k) {
        CHECK(pressure[k].second < pressure[k - 1].second);
    }

    // Flukt flies the balloon through it.
    const json report = rigg::check("b/scenarios/flight.jsonc", catalogue(), files, {.flukt = true, .run = true});
    CAPTURE(report.dump());
    CHECK(report.at("flukt").at("passed") == true);

    // The same sounding into the other scenario beside it: the same files, so no need to replace
    // them. Its wind, which a factor of the Monte Carlo study scales, reads the tables already.
    const rigg::SoundingResult again = rigg::import_sounding("b/scenarios/landing_area.jsonc", "b/soundings/day.csv", files);
    CHECK(again.changes.size() == 1);
    CHECK(scenario(files, "b/scenarios/landing_area.jsonc").at("setup").at("models").at("wind").at("components")[0] ==
          "wind_factor * wind_north");
}

TEST_CASE("sounding: above its top, the air is the standard atmosphere, shifted to meet it") {
    rigg::MemoryFiles files;
    (void)rigg::create(catalogue().get("aerostat.balloon"), "b", files);
    const auto sounding = [&](double warmer) {
        std::string text = "height (m),pressure (Pa),temperature (K),north,east\n";
        for (double z = 0.0; z <= 20000.0; z += 1000.0) {
            const flukt::AtmosphereState a = flukt::us1976(z);
            text += std::to_string(z) + "," + std::to_string(a.pressure) + "," +
                    std::to_string(a.temperature + (z == 20000.0 ? warmer : 0.0)) + ",0,0\n";
        }
        files.write("b/standard.csv", text);
    };

    // The standard atmosphere itself, to 20 km: above, Rigg's hydrostatic join gives the
    // standard's own pressure and temperature.
    sounding(0.0);
    const auto overwrite = with([](auto& o) { o.overwrite = true; });
    (void)rigg::import_sounding("b/scenarios/flight.jsonc", "b/standard.csv", files, overwrite);
    const auto pressure = table_rows(files, "b/scenarios/data/standard_pressure.csv");
    const auto temperature = table_rows(files, "b/scenarios/data/standard_temperature.csv");
    REQUIRE(pressure.size() == 21 + 120 + 36);
    double worst = 0.0;
    for (std::size_t k = 21; k < pressure.size(); ++k) {
        const flukt::AtmosphereState a = flukt::us1976(pressure[k].first);
        worst = std::max(worst, std::abs(pressure[k].second / a.pressure - 1.0));
        CHECK(temperature[k].second == doctest::Approx(a.temperature).epsilon(1e-11));
    }
    CHECK(worst < 1e-6);

    // A top 10 K warmer than the standard: half as much 5 km above it, none from 10 km above it.
    sounding(10.0);
    (void)rigg::import_sounding("b/scenarios/flight.jsonc", "b/standard.csv", files, overwrite);
    const auto warm = table_rows(files, "b/scenarios/data/standard_temperature.csv");
    const auto at = [&](double z) {
        return std::find_if(warm.begin(), warm.end(), [&](const auto& row) { return row.first == z; })->second;
    };
    CHECK(at(25000.0) == doctest::Approx(flukt::us1976(25000.0).temperature + 5.0));
    CHECK(at(30000.0) == doctest::Approx(flukt::us1976(30000.0).temperature));
    CHECK(at(40000.0) == doctest::Approx(flukt::us1976(40000.0).temperature));
}

TEST_CASE("sounding: headings with units, units given, and geopotential heights") {
    rigg::MemoryFiles files;
    (void)rigg::create(catalogue().get("aerostat.balloon"), "b", files);
    files.write("b/f.csv", "Height [ft],pressure_hPa,Temperature_C,Wind speed (knots),Wind direction (deg)\n"
                           "0,1013.25,15,10,90\n"
                           "10000,696.8,-4.8,20,90\n");
    rigg::SoundingResult r = rigg::import_sounding("b/scenarios/flight.jsonc", "b/f.csv", files,
                                                   with([](auto& o) {
                                                       o.id = "ft";
                                                       o.geopotential = true;
                                                       o.place = rigg::ImportOptions::Place::inline_table;
                                                   }));
    CHECK(r.conversions == std::vector<std::string>{"the heights from ft to m, and from geopotential to geometric",
                                                    "the pressure from hPa to Pa", "the temperature from degC to K",
                                                    "the wind's speed from kt to m/s"});
    CHECK(r.files.empty());
    json s = scenario(files, "b/scenarios/flight.jsonc");
    const double h = 3048.0;
    const double re = flukt::us1976_earth_radius;
    CHECK(s.at("setup").at("variables").at("sounding_pressure").at("table").at("axes")[0][1].get<double>() ==
          doctest::Approx(re * h / (re - h)).epsilon(1e-10));
    // From the east: blowing west.
    CHECK(s.at("setup").at("variables").at("wind_east").at("table").at("values")[1].get<double>() ==
          doctest::Approx(-20 * 1852.0 / 3600.0));

    // Columns and units named in the options, for headings Rigg does not know.
    files.write("b/g.csv", "Z,WE,WN\n0,1,2\n2,3,4\n");
    r = rigg::import_sounding("b/scenarios/flight.jsonc", "b/g.csv", files,
                              with([](auto& o) {
                                  o.columns = {{"height", "Z"}, {"east", "WE"}, {"north", "WN"}};
                                  o.units = {{"height", "km"}};
                              }));
    CHECK(!r.air);
    CHECK(r.top == 2000.0);
    s = scenario(files, "b/scenarios/flight.jsonc");
    CHECK(s.at("setup").at("variables").at("wind_north").at("table").at("values") == json::array({2.0, 4.0}));
}

TEST_CASE("sounding: the scenario's wind and air are replaced if they do not read the sounding") {
    rigg::MemoryFiles files;
    files.write("s/scenario.jsonc", "{\n  \"format_version\": 1,\n  \"setup\": {\n    \"models\": {\n"
                                    "      \"wind\": { \"type\": \"horizontal\", \"speed\": 10, \"direction\": 270 }\n"
                                    "    }\n  }\n}\n");
    files.write("s/w.csv", "height,speed,direction\n0,5,270\n1000,10,270\n");
    rigg::SoundingResult r = rigg::import_sounding("s/scenario.jsonc", "s/w.csv", files);
    REQUIRE(r.changes.size() == 1);
    CHECK(r.changes[0] == "the wind, horizontal before, is Flukt's ned wind now, which blows as the sounding's");
    json s = scenario(files, "s/scenario.jsonc");
    CHECK(s.at("setup").at("models").at("wind") ==
          json{{"type", "ned"}, {"components", json::array({"wind_north", "wind_east", 0})}});
    CHECK(!s.at("setup").at("models").contains("atmosphere"));

    files.write("s/bare.jsonc", "{ \"format_version\": 1, \"setup\": {} }\n");
    files.write("s/a.csv", "altitude,p,t\n0,101325,288.15\n1000,89876,281.65\n");
    r = rigg::import_sounding("s/bare.jsonc", "s/a.csv", files);
    CHECK(!r.wind);
    REQUIRE(r.changes.size() == 1);
    CHECK(r.changes[0] == "added an atmosphere, Flukt's custom atmosphere, of the sounding's air");
}

TEST_CASE("sounding: mistakes") {
    rigg::MemoryFiles files;
    (void)rigg::create(catalogue().get("aerostat.balloon"), "b", files);
    const auto import = [&](const std::string& text, const rigg::SoundingOptions& o = {}) {
        files.write("b/x.csv", text);
        return error_of([&] { (void)rigg::import_sounding("b/scenarios/flight.jsonc", "b/x.csv", files, o); });
    };
    CHECK(error_of([&] { (void)rigg::import_sounding("b/vehicle.jsonc", "b/x.csv", files); }).find("is a vehicle file") !=
          std::string::npos);
    CHECK(import("pressure,temperature\n1,2\n").find("no column of heights") != std::string::npos);
    CHECK(import("height,speed\n0,1\n1,2\n").find("the sounding has only its speed") != std::string::npos);
    CHECK(import("height,north,east\n0,1,1\n5,1,1\n0,2,2\n").find("the lines 2 and 4 have the same height") !=
          std::string::npos);
    CHECK(import("height,north,east\n0,1,1\n").find("only one line has the wind's north part") != std::string::npos);
    CHECK(import("height,north,east\n0,1,1\n1,1,1\n", with([](auto& o) { o.columns = {{"hight", "height"}}; })).find("did you mean \"height\"") !=
          std::string::npos);
    CHECK(import("height,north,east\n0,1,1\n1,1,1\n", with([](auto& o) { o.units = {{"north", "m"}}; })).find("the unit of the wind's north part") !=
          std::string::npos);
    CHECK(import("height,north,east,pressure,temperature\n0,1,1,1000,-5\n1,1,1,900,-6\n").find("is not above zero") !=
          std::string::npos);

    // A file of another table is not replaced unless asked.
    const auto in_file = with([](auto& o) { o.place = rigg::ImportOptions::Place::file; });
    const auto replace = with([](auto& o) {
        o.place = rigg::ImportOptions::Place::file;
        o.overwrite = true;
    });
    CHECK(import("height,north,east\n0,1,1\n1,1,1\n", in_file) == "no error");
    CHECK(import("height,north,east\n0,2,2\n1,2,2\n", in_file).find("is there already") !=
          std::string::npos);
    CHECK(import("height,north,east\n0,2,2\n1,2,2\n", replace) ==
          "no error");
}
