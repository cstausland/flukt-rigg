// The template aircraft.tables, and what Rigg gained for it: sums of terms, factors, slots over
// any of their inputs, and tables of several inputs (docs/templates.md).

#include <rigg/rigg.hpp>

#include "internal.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <functional>
#include <string>

using rigg::json;

namespace {

constexpr double pi = 3.14159265358979323846;

const rigg::Catalogue& catalogue() {
    static const rigg::Catalogue c = rigg::Catalogue::built_in();
    return c;
}

const rigg::Template& aircraft() {
    return catalogue().get("aircraft.tables");
}

/// A new design from the aircraft template, in memory, at "a/".
rigg::MemoryFiles design() {
    rigg::MemoryFiles files;
    (void)rigg::create(aircraft(), "a", files);
    return files;
}

json vehicle(const rigg::MemoryFiles& files) {
    return rigg::jsonc::Document(*files.read("a/vehicle.jsonc")).value();
}

json variable(const rigg::MemoryFiles& files, const std::string& name) {
    return vehicle(files)["setup"]["variables"][name];
}

std::string error_of(const std::function<void()>& f) {
    try {
        f();
    } catch (const rigg::Error& e) {
        return e.what();
    }
    return {};
}

rigg::ImportResult import(rigg::MemoryFiles& files, const std::string& table, const std::string& slot,
                          const std::function<void(rigg::ImportOptions&)>& set = {}) {
    rigg::ImportOptions o;
    o.slot = slot;
    if (set) {
        set(o);
    }
    return rigg::import_table("a/vehicle.jsonc", table, catalogue(), files, o);
}

/// The terms of a slot as rigg check gives them: "term: kind".
std::vector<std::string> terms(const json& check, const std::string& slot) {
    std::vector<std::string> out;
    for (const json& s : check["slots"]) {
        if (s["slot"] == slot) {
            for (const json& t : s["terms"]) {
                out.push_back(t["term"].get<std::string>() + ": " + t["kind"].get<std::string>());
            }
        }
    }
    return out;
}

} // namespace

TEST_CASE("aircraft: the template's slots, factors and inputs") {
    const rigg::Template& t = aircraft();
    CHECK(t.version == 1);
    const rigg::Slot* lift = t.find_slot("c_lift");
    REQUIRE(lift != nullptr);
    CHECK(lift->terms == "force");
    CHECK(lift->any_inputs);
    CHECK(lift->unit == "1");
    CHECK(lift->inputs.size() == 9);
    CHECK(t.find_slot("c_pitch")->length == "reference_chord");
    CHECK(t.find_slot("c_roll")->length == "reference_span");
    CHECK(t.find_slot("thrust")->inputs == std::vector<std::string>{"aero.mach", "geo.altitude", "engine_throttle"});
    CHECK(t.find_slot("thrust")->terms.empty());
    CHECK(t.find_slot("fuel_mass")->at == "/setup/vehicle/parts/fuel/mass/initial");
    REQUIRE(t.find_factor("q_hat") != nullptr);
    CHECK(t.find_factor("q_hat")->rate_length == "reference_chord");
    CHECK(t.find_factor("elevator")->unit == "rad");
    CHECK(t.find_factor("speed_brake")->unit == "1");
    CHECK(t.find_factor("lift_q") == nullptr);
    CHECK(t.unbounded_inputs == std::vector<std::string>{"height_over_span"});

    const json d = t.describe();
    CHECK(d["factors"].size() == t.factors.size());
    CHECK(d["unbounded_inputs"][0] == "height_over_span");
}

TEST_CASE("aircraft: the starting aircraft's sums, term by term") {
    rigg::MemoryFiles files = design();
    const json r = rigg::check("a/vehicle.jsonc", catalogue(), files, {.flukt = false});
    INFO(r.dump(2));
    CHECK(r["fits"] == true);
    CHECK(r["problems"].empty());
    CHECK(r["notes"].empty());
    CHECK(terms(r, "c_drag") == std::vector<std::string>{"drag_basic: table", "drag_beta: inline_table",
                                                         "drag_elevator: inline_table", "drag_flaps: inline_table",
                                                         "speed_brake * drag_speed_brake: number"});
    CHECK(terms(r, "c_lift")[4] == "q_hat * lift_q: number");
}

TEST_CASE("aircraft: the starting scenario flies level, trimmed, using fuel") {
    rigg::MemoryFiles files = design();
    const json r = rigg::check("a/scenarios/level_flight.jsonc", catalogue(), files, {.run = true});
    INFO(r.dump(2));
    CHECK(r["passed"] == true);
    CHECK(r["flukt"]["end_time"].get<double>() == doctest::Approx(120.0));
}

TEST_CASE("aircraft: reading sums of terms") {
    const rigg::Template& t = aircraft();
    const auto sum = rigg::detail::parse_sum(" lift_basic + q_hat*lift_q + lift_elevator * elevator + 0.1 + 2e+3 ", t);
    REQUIRE(sum.size() == 5);
    CHECK(sum[0].name == "lift_basic");
    CHECK(sum[0].factor.empty());
    CHECK(sum[1].text == "q_hat*lift_q");
    CHECK(sum[1].factor == "q_hat");
    CHECK(sum[1].name == "lift_q");
    CHECK(sum[2].factor == "elevator");  // A factor on either side.
    CHECK(sum[2].name == "lift_elevator");
    CHECK(sum[3].number == 0.1);
    CHECK(sum[4].number == 2000.0);  // Not split at the exponent's sign.

    // Terms Rigg cannot read: brackets, products of two tables, subtractions, functions.
    const auto unread = rigg::detail::parse_sum("a * b + (c + d) + e - f + sin(g) + q_hat * h * 2 +", t);
    REQUIRE(unread.size() == 6);
    CHECK_FALSE(unread[0].read);
    CHECK(unread[1].text == "(c + d)");
    CHECK_FALSE(unread[1].read);
    CHECK_FALSE(unread[2].read);
    CHECK_FALSE(unread[3].read);
    CHECK_FALSE(unread[4].read);
    CHECK_FALSE(unread[5].read);  // Nothing after the last '+'.

    CHECK(rigg::detail::parse_sum("0", t).empty());
    CHECK(rigg::detail::sum_text({}) == "0");
    CHECK(rigg::detail::term_text("q_hat", "lift_q") == "q_hat * lift_q");
}

TEST_CASE("aircraft: reading tables of several inputs") {
    const std::vector<std::string> allowed = aircraft().find_slot("c_lift")->inputs;
    using rigg::detail::read_table;

    SUBCASE("a grid: the second input along the first row") {
        std::vector<std::string> inputs{"aero.mach", "aero.alpha"};
        const auto t = read_table("# a grid\nM\\a, -5, 0, 5\n0, -0.3, 0.1, 0.5\n0.8, -0.4, 0.1, 0.6\n", "g.csv", inputs,
                                  allowed, "", "", "x");
        CHECK(t.axes == std::vector<std::vector<double>>{{0, 0.8}, {-5, 0, 5}});
        CHECK(t.values == std::vector<double>{-0.3, 0.1, 0.5, -0.4, 0.1, 0.6});
    }
    SUBCASE("a grid whose corner cell names its inputs, the rows' and the columns'") {
        std::vector<std::string> inputs;
        const auto t = read_table("beta\\Alpha,0,10\n-5,1,2\n5,3,4\n", "g.csv", inputs, allowed, "", "", "x");
        CHECK(inputs == std::vector<std::string>{"aero.beta", "aero.alpha"});
        CHECK(t.axes == std::vector<std::vector<double>>{{-5, 5}, {0, 10}});
        std::vector<std::string> unnamed;
        CHECK(error_of([&] { (void)read_table("el\\alpha,0,10\n-5,1,2\n5,3,4\n", "g.csv", unnamed, allowed, "", "", "x"); }) ==
              "g.csv is a grid of two inputs: say which they are, the rows' and the columns', with --inputs "
              "<first>,<second>, or name them in its corner cell, as <first>\\<second>");
    }
    SUBCASE("columns, found by the inputs' last part, in any order of rows") {
        std::vector<std::string> inputs;
        const auto t = read_table("alpha,mach,cl\n0,0.8,0.1\n0,0,0.12\n5,0,0.5\n5,0.8,0.6\n", "c.csv", inputs, allowed,
                                  "", "", "x");
        CHECK(inputs == std::vector<std::string>{"aero.alpha", "aero.mach"});
        CHECK(t.value_column == "cl");
        CHECK(t.axes == std::vector<std::vector<double>>{{0, 5}, {0, 0.8}});
        CHECK(t.values == std::vector<double>{0.12, 0.1, 0.5, 0.6});
    }
    SUBCASE("three inputs, by name in full") {
        std::vector<std::string> inputs{"aero.mach", "geo.altitude", "engine_throttle"};
        std::string text = "aero.mach,geo.altitude,engine_throttle,thrust\n";
        for (const int m : {0, 1}) {
            for (const int h : {0, 1000, 2000}) {
                for (const int t : {0, 1}) {
                    text += std::to_string(m) + "," + std::to_string(h) + "," + std::to_string(t) + "," +
                            std::to_string(100 * m + 10 * (h / 1000) + t) + "\n";
                }
            }
        }
        const auto t = read_table(text, "t.csv", inputs, aircraft().find_slot("thrust")->inputs, "", "", "thrust");
        CHECK(t.axes.size() == 3);
        CHECK(t.axes[1] == std::vector<double>{0, 1000, 2000});
        CHECK(t.values == std::vector<double>{0, 1, 10, 11, 20, 21, 100, 101, 110, 111, 120, 121});
    }
    SUBCASE("errors") {
        const auto error = [&](const std::string& text, std::vector<std::string> inputs = {"aero.mach", "aero.alpha"}) {
            return error_of([&] { (void)read_table(text, "t.csv", inputs, allowed, "", "", "x"); });
        };
        CHECK(error("mach,alpha,cl\n0,0,1\n1,0,2\n0,5,3\n") ==
              "t.csv: a table of 2 inputs needs a value at every point of its grid, 2 x 2 = 4 rows, but it has 3");
        CHECK(error("mach,alpha,cl\n0,0,1\n0,0,2\n1,0,3\n") == "t.csv:3: the same point as line 2");
        CHECK(error("m\\a,0,5\n0,1\n") == "t.csv:2: expected 3 columns like the first row, found 2");
        CHECK(error("height,cl\n0,1\n1,2\n", {}) ==
              "t.csv: no column is named like an input it may be over (aero.alpha, aero.beta, aero.mach, height_over_span, "
              "elevator, aileron, rudder, flaps or speed_brake); name the columns, or say which inputs it is over with "
              "--inputs");
    }
}

TEST_CASE("aircraft: importing terms") {
    rigg::MemoryFiles files = design();

    SUBCASE("a grid over degrees, added to the sum") {
        files.write("tunnel_lift.csv", "mach\\alpha,-10,0,10,20\n0,-0.8,0.1,1.0,1.3\n0.6,-0.9,0.1,1.1,1.4\n");
        const auto r = import(files, "tunnel_lift.csv", "c_lift", [](rigg::ImportOptions& o) {
            o.inputs = {"aero.mach", "aero.alpha"};
            o.convention.input_units = {{"alpha", "deg"}};
            o.place = rigg::ImportOptions::Place::file;
            o.fill = true;
        });
        CHECK(r.id == "tunnel_lift");
        CHECK(r.term == "tunnel_lift");
        CHECK(r.inputs == std::vector<std::string>{"aero.mach", "aero.alpha"});
        CHECK(r.points == 8);
        CHECK(r.file == "data/tunnel_lift.csv");
        CHECK(r.conversions == std::vector<std::string>{"aero.alpha from deg to rad"});
        CHECK(r.ranges[1].second == doctest::Approx(20 * pi / 180));
        const std::string grid = *files.read("a/data/tunnel_lift.csv");
        INFO(grid);
        CHECK(grid.find("mach\\alpha,-0.174532925199,0.0,0.174532925199,0.349065850399\n0.0,-0.8,0.1,1.0,1.3\n") !=
              std::string::npos);
        // Added to the sum; the envelope narrowed for each input.
        CHECK(variable(files, "c_lift").get<std::string>().ends_with(" + alpha_dot_hat * lift_alpha_dot + tunnel_lift"));
        CHECK(vehicle(files)["envelope"]["aero.alpha"]["min"].get<double>() == doctest::Approx(-10 * pi / 180));
        CHECK(vehicle(files)["envelope"]["aero.alpha"]["max"].get<double>() == doctest::Approx(20 * pi / 180));
        CHECK(vehicle(files)["envelope"]["aero.mach"]["max"] == 0.6);
        const json c = rigg::check("a/vehicle.jsonc", catalogue(), files, {.flukt = true});
        CHECK(c["passed"] == true);
        CHECK(terms(c, "c_lift").back() == "tunnel_lift: table");
    }
    SUBCASE("a derivative per degree, of a control the other way round") {
        files.write("clda.csv", "mach,clda\n0,-0.0022\n0.8,-0.0018\n");
        const auto r = import(files, "clda.csv", "c_roll", [](rigg::ImportOptions& o) {
            o.factor = "aileron";
            o.convention.unit = "1/deg";
            o.convention.negate = {"aileron"};
            o.fill = true;
        });
        CHECK(r.term == "aileron * clda");
        CHECK(r.conversions == std::vector<std::string>{"aileron the other way round", "values from 1/deg to 1/rad"});
        const json t = variable(files, "clda");
        CHECK(t["inputs"] == json::array({"aero.mach"}));
        CHECK(t["table"]["values"][0].get<double>() == doctest::Approx(0.0022 * 180 / pi));
        // Filled again, the term replaces itself rather than being added twice.
        (void)import(files, "clda.csv", "c_roll", [](rigg::ImportOptions& o) {
            o.factor = "aileron";
            o.overwrite = true;
            o.fill = true;
        });
        const std::string sum = variable(files, "c_roll").get<std::string>();
        CHECK(sum.find("aileron * clda") == sum.rfind("aileron * clda"));
    }
    SUBCASE("damping per q c / V, on another wing") {
        files.write("cmq.csv", "mach,cmq\n0,-20\n0.8,-24\n");
        const auto r = import(files, "cmq.csv", "c_pitch", [](rigg::ImportOptions& o) {
            o.factor = "q_hat";
            o.convention.rate_divisor = 1.0;
            o.convention.reference_area = 20.0;
            o.convention.reference_lengths = {{"reference_chord", 2.0}};
        });
        CHECK(r.conversions == std::vector<std::string>{"reference area 20 m^2 to 18 m^2", "reference chord 2 m to 1.9 m",
                                                        "damping per omega L / V to per omega L / (2 V)"});
        // The chord twice: the moment's, and the rate's.
        CHECK(variable(files, "cmq")["table"]["values"][0].get<double>() ==
              doctest::Approx(-20 * 20.0 / 18.0 * (2.0 / 1.9) * (2.0 / 1.9) * 2).epsilon(1e-11));
    }
    SUBCASE("a rolling moment on another span; a side force with no length") {
        files.write("clb.csv", "alpha,clb\n0,-0.1\n0.3,-0.14\n");
        (void)import(files, "clb.csv", "c_roll", [](rigg::ImportOptions& o) {
            o.factor = "aero.beta";
            o.convention.reference_lengths = {{"reference_span", 12.5}};
        });
        CHECK(variable(files, "clb")["table"]["values"][1].get<double>() == doctest::Approx(-0.14 * 12.5 / 10.0));
        files.write("cyb.csv", "alpha,cyb\n0,-0.7\n0.3,-0.8\n");
        CHECK(error_of([&] {
                  (void)import(files, "cyb.csv", "c_side", [](rigg::ImportOptions& o) {
                      o.factor = "aero.beta";
                      o.convention.reference_lengths = {{"reference_span", 12.5}};
                  });
              }) == "a reference span is given, but the values scale with no length");
        CHECK(error_of([&] {
                  (void)import(files, "clb.csv", "c_roll", [](rigg::ImportOptions& o) {
                      o.id = "clb2";
                      o.convention.reference_lengths = {{"reference_chord", 2.0}};
                  });
              }) == "a reference chord is given, but the values scale with the reference_span");
    }
    SUBCASE("thrust over three inputs, from columns in other units") {
        std::string text = "# From the engine's maker.\nmach,alt_ft,throttle,thrust_lbf\n";
        for (const double m : {0.0, 0.5}) {
            for (const double h : {0.0, 10000.0}) {
                for (const double t : {0.0, 1.0}) {
                    text += std::to_string(m) + "," + std::to_string(h) + "," + std::to_string(t) + "," +
                            std::to_string(1000 + 3000 * t - 1000 * m - 0.1 * h) + "\n";
                }
            }
        }
        files.write("engine.csv", text);
        const auto r = import(files, "engine.csv", "thrust", [](rigg::ImportOptions& o) {
            o.inputs = {"aero.mach", "geo.altitude", "engine_throttle"};
            o.convention.unit = "lbf";
            o.convention.input_units = {{"altitude", "ft"}};
            o.place = rigg::ImportOptions::Place::file;
            o.fill = true;
        });
        CHECK(r.id == "thrust_engine");
        CHECK(r.file == "data/thrust_engine.json");
        CHECK(r.points == 8);
        CHECK(r.conversions == std::vector<std::string>{"geo.altitude from ft to m", "values from lbf to N"});
        const json table = rigg::jsonc::Document(*files.read("a/data/thrust_engine.json")).value();
        CHECK(table["axes"][1][1].get<double>() == doctest::Approx(3048.0));
        CHECK(table["values"][1].get<double>() == doctest::Approx(4000 * 4.4482216152605));
        CHECK(variable(files, "thrust") == "thrust_engine");
        CHECK(vehicle(files)["envelope"]["geo.altitude"]["max"].get<double>() == doctest::Approx(3048.0));
        const json c = rigg::check("a/scenarios/level_flight.jsonc", catalogue(), files, {.run = true});
        CHECK(c["passed"] == true);
    }
    SUBCASE("ground effect does not narrow the envelope") {
        files.write("ground.csv", "h_b,cl_ground\n0,0.2\n0.5,0.05\n1,0\n");
        const auto r = import(files, "ground.csv", "c_lift", [](rigg::ImportOptions& o) {
            o.inputs = {"height_over_span"};
            o.fill = true;
        });
        CHECK(r.filled.changes.empty());
        CHECK_FALSE(vehicle(files)["envelope"].contains("height_over_span"));
    }
    SUBCASE("mistakes") {
        files.write("t.csv", "mach,alpha,x\n0,0,1\n0,1,2\n1,0,3\n1,1,4\n");
        CHECK(error_of([&] { (void)import(files, "t.csv", "c_lift", [](rigg::ImportOptions& o) { o.factor = "q_hats"; }); }) ==
              "the template aircraft.tables has no factor \"q_hats\"; did you mean \"q_hat\"? Its factors are p_hat, "
              "q_hat, r_hat, alpha_dot_hat, beta_dot_hat, aero.alpha, aero.beta, elevator, aileron, rudder, flaps and "
              "speed_brake.");
        CHECK(error_of([&] { (void)import(files, "t.csv", "thrust", [](rigg::ImportOptions& o) { o.factor = "q_hat"; }); }) ==
              "a factor is for a term of a sum of terms, and the slot thrust is not one");
        CHECK(error_of([&] {
                  (void)import(files, "t.csv", "c_lift", [](rigg::ImportOptions& o) { o.convention.input_unit = "deg"; });
              }) == "the table is over aero.mach and aero.alpha: give each input's unit by name, such as alpha=deg");
        CHECK(error_of([&] {
                  (void)import(files, "t.csv", "c_lift", [](rigg::ImportOptions& o) { o.inputs = {"aero.mach", "time"}; });
              }) == "the table is over time, which the terms of c_lift cannot be over; they may be over aero.alpha, "
                    "aero.beta, aero.mach, height_over_span, elevator, aileron, rudder, flaps or speed_brake");
        CHECK(error_of([&] { (void)import(files, "t.csv", "c_lift", [](rigg::ImportOptions& o) { o.id = "q_hat"; }); }) ==
              "the ID q_hat is the name of a factor; choose another with --id");
        CHECK(error_of([&] { (void)import(files, "t.csv", "c_lift", [](rigg::ImportOptions& o) { o.id = "c_drag"; }); }) ==
              "the ID c_drag is the name of a slot; choose another with --id");
        CHECK(error_of([&] {
                  (void)import(files, "t.csv", "c_lift", [](rigg::ImportOptions& o) { o.convention.negate = {"rudder"}; });
              }) == "--negate names rudder, but the table is over aero.mach and aero.alpha");
        CHECK(error_of([&] {
                  (void)import(files, "t.csv", "c_lift", [](rigg::ImportOptions& o) { o.convention.rate_divisor = 1.0; });
              }) == "a rate's normalisation is for damping and rate coefficients, and the table, without a rate as its "
                    "factor, is not one");
    }
}

TEST_CASE("aircraft: filling a sum, and checking its terms") {
    rigg::MemoryFiles files = design();
    const auto fill = [&](const std::string& slot, const std::string& value) {
        return rigg::fill("a/vehicle.jsonc", slot, json(value), catalogue(), files);
    };
    (void)fill("c_drag", "drag_basic + drag_flaps");
    CHECK(variable(files, "c_drag") == "drag_basic + drag_flaps");
    (void)fill("c_side", "0");
    CHECK(variable(files, "c_side") == "0");
    CHECK(error_of([&] { (void)fill("c_drag", "drag_basic * 2"); }) ==
          "Rigg fills a sum of terms with terms it can check: numbers, tables, and a factor times a table (the factors "
          "are p_hat, q_hat, r_hat, alpha_dot_hat, beta_dot_hat, aero.alpha, aero.beta, elevator, aileron, rudder, flaps "
          "and speed_brake); \"drag_basic * 2\" is not one. Write other terms in the vehicle file itself");
    CHECK(error_of([&] { (void)fill("c_drag", "drag_basic + thrust_example"); }).find("thrust_example") !=
          std::string::npos);

    // Written by hand: terms Rigg cannot read, or whose variable is an expression, are noted;
    // a term over an input the slot does not list, or of a missing variable, is a problem.
    std::string text = *files.read("a/vehicle.jsonc");
    const auto replace = [&](const std::string& from, const std::string& to) {
        const std::size_t at = text.find(from);
        REQUIRE(at != std::string::npos);
        text.replace(at, from.size(), to);
    };
    replace("\"c_yaw\": \"aero.beta * yaw_beta", "\"c_yaw\": \"0.01 * (aero.beta - 0.1) + yaw_drag + aero.beta * yaw_beta");
    replace("\"yaw_r\": -0.17,", "\"yaw_r\": -0.17, \"yaw_drag\": \"0.1 * c_drag\",");
    replace("\"c_side\": \"0\"", "\"c_side\": \"side_time + side_none\"");
    replace("\"yaw_aileron\"", "\"side_time\": { \"table\": { \"axes\": [[0, 1]], \"values\": [0, 1] }, \"inputs\": [\"time\"] }, \"yaw_aileron\"");
    files.write("a/vehicle.jsonc", text);
    const json r = rigg::check("a/vehicle.jsonc", catalogue(), files, {.flukt = false});
    INFO(r.dump(2));
    std::vector<std::string> notes, problems;
    for (const json& n : r["notes"]) {
        notes.push_back(n["message"].get<std::string>());
    }
    for (const json& p : r["problems"]) {
        problems.push_back(p["message"].get<std::string>());
    }
    CHECK(notes == std::vector<std::string>{
                       "the slot c_yaw has the term \"0.01 * (aero.beta - 0.1)\", which Rigg cannot read; it does not check it",
                       "the slot c_yaw has the term yaw_drag, whose yaw_drag is an expression; Rigg does not check what it "
                       "depends on"});
    CHECK(problems == std::vector<std::string>{
                          "the slot c_side: the table side_time is over time, which the terms of c_side cannot be over; "
                          "they may be over aero.alpha, aero.beta, aero.mach, height_over_span, elevator, aileron, rudder, "
                          "flaps or speed_brake",
                          "the slot c_side: the term side_none names side_none, which is not a variable of the vehicle"});
    CHECK(terms(r, "c_yaw")[0] == "0.01 * (aero.beta - 0.1): unread");
    CHECK(terms(r, "c_yaw")[1] == "yaw_drag: expression");
}
