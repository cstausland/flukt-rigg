// Filling slots and importing tables: the conversions, the places, the envelope, the errors.

#include <rigg/rigg.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <string>

using rigg::json;

namespace {

constexpr double pi = 3.14159265358979323846;

const rigg::Catalogue& catalogue() {
    static const rigg::Catalogue c = rigg::Catalogue::built_in();
    return c;
}

/// A new design from the rocket template, in memory, at "r/".
rigg::MemoryFiles design() {
    rigg::MemoryFiles files;
    (void)rigg::create(catalogue().get("rocket.passive_axisymmetric"), "r", files);
    return files;
}

json vehicle(const rigg::MemoryFiles& files) {
    return rigg::jsonc::Document(*files.read("r/vehicle.jsonc")).value();
}

std::string error_of(const std::function<void()>& f) {
    try {
        f();
    } catch (const rigg::Error& e) {
        return e.what();
    }
    return {};
}

rigg::FillPlace in_phase(const std::string& phase, const std::string& profile = {}) {
    rigg::FillPlace f;
    f.phase = phase;
    f.profile = profile;
    return f;
}

rigg::FillPlace in_mode(const std::string& mode) {
    rigg::FillPlace f;
    f.mode = mode;
    return f;
}

std::vector<double> values_of(const json& v, const std::string& id) {
    return v["setup"]["variables"][id]["table"]["values"].get<std::vector<double>>();
}

} // namespace

TEST_CASE("slots: reading CSV tables") {
    const auto t = rigg::read_csv_table("# A comment\nMach, CNa, CA\n0, 12, 0.4\n\n0.5,12.5,0.41\n# end\n1.0,14,0.5\n", "t.csv",
                                        "", "", "cna");
    CHECK(t.input_column == "Mach");
    CHECK(t.value_column == "CNa");
    CHECK(t.inputs == std::vector<double>{0, 0.5, 1.0});
    CHECK(t.values == std::vector<double>{12, 12.5, 14});

    const auto no_header = rigg::read_csv_table("0,1\r\n1,+2e1\r\n", "t.csv", "", "");
    CHECK(no_header.values == std::vector<double>{1, 20});
    CHECK(rigg::read_csv_table("a,b,c\n0,1,2\n1,3,4\n", "t.csv", "b", "c").inputs == std::vector<double>{1, 3});

    const auto error = [](const std::string& text, const std::string& value_column = "") {
        try {
            (void)rigg::read_csv_table(text, "t.csv", "", value_column, "cd");
        } catch (const rigg::Error& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    CHECK(error("m,x,y\n0,1,2\n1,2,3\n") == "t.csv: which column are the values? The columns are m, x and y; name one");
    CHECK(error("m,x\n0,1\n1,two\n") == "t.csv:3: \"two\" is not a number");
    CHECK(error("m,x\n0,1\n0,2\n") == "t.csv:3: the inputs must increase, but 0 comes after 0");
    CHECK(error("m,x\n0,1,2\n") == "t.csv:2: expected 2 columns, found 3");
    CHECK(error("m,x\n0,1\n") == "t.csv: a table needs at least two rows");
    CHECK(error("m,x\n0,1\n1,2\n", "z") == "t.csv: there is no column \"z\"; the columns are m and x");
    CHECK(error("m\n0\n1\n") == "t.csv: expected a table with a column of inputs and a column of values");
}

TEST_CASE("slots: importing with conversions") {
    rigg::MemoryFiles files = design();
    const double s = 0.0177;  // The starting vehicle's reference area and length.
    const double l = 0.15;

    SUBCASE("a force coefficient per degree, on another reference area") {
        files.write("tunnel.csv", "Mach,CNa\n0,0.2\n0.5,0.21\n1.0,0.25\n");
        rigg::ImportOptions o;
        o.slot = "cna";
        o.convention.unit = "1/deg";
        o.convention.reference_area = 0.02;
        const auto r = rigg::import_table("r/vehicle.jsonc", "tunnel.csv", catalogue(), files, o);
        CHECK(r.id == "cna_tunnel");
        CHECK(r.file.empty());
        CHECK(r.points == 3);
        CHECK(r.conversions == std::vector<std::string>{"values from 1/deg to 1/rad", "reference area 0.02 m^2 to 0.0177 m^2"});
        const auto v = values_of(vehicle(files), "cna_tunnel");
        CHECK(v[0] == doctest::Approx(0.2 * 180 / pi * 0.02 / s).epsilon(1e-11));
        CHECK(v[2] == doctest::Approx(0.25 * 180 / pi * 0.02 / s).epsilon(1e-11));
        // Not filled unless asked: the slot still names the example.
        CHECK(vehicle(files)["setup"]["variables"]["cna"] == "cna_example");
        const std::string text = *files.read("r/vehicle.jsonc");
        CHECK(text.find("      // Imported by Rigg from ../tunnel.csv for the slot cna; converted: values from 1/deg to 1/rad; "
                        "reference area 0.02 m^2 to 0.0177 m^2.\n      \"cna_tunnel\": {\n        \"table\": {") !=
              std::string::npos);
    }
    SUBCASE("damping per omega L / V, on another reference") {
        files.write("cmq.csv", "mach,cmq\n0,-80\n1,-90\n");
        rigg::ImportOptions o;
        o.slot = "cmq";
        o.convention.reference_area = 0.0127;
        o.convention.reference_length = 0.127;
        o.convention.rate_divisor = 1.0;
        const auto r = rigg::import_table("r/vehicle.jsonc", "cmq.csv", catalogue(), files, o);
        CHECK(r.conversions.size() == 3);
        CHECK(r.conversions[2] == "damping per omega L / V to per omega L / (2 V)");
        // The same moment: q S L C (omega L / V) on the old reference is q S' L' C' (omega L' / (2 V)).
        CHECK(values_of(vehicle(files), "cmq_cmq")[0] ==
              doctest::Approx(-80 * 2 * 0.0127 * 0.127 * 0.127 / (s * l * l)).epsilon(1e-11));
    }
    SUBCASE("a rate force per omega L / V, on another reference") {
        files.write("cnq.csv", "mach,cnq\n0,10\n1,12\n");
        rigg::ImportOptions o;
        o.slot = "cnq";
        o.convention.reference_area = 0.0127;
        o.convention.reference_length = 0.127;
        o.convention.rate_divisor = 1.0;
        const auto r = rigg::import_table("r/vehicle.jsonc", "cnq.csv", catalogue(), files, o);
        REQUIRE(r.conversions.size() == 3);
        CHECK(r.conversions[2] == "values per omega L / V to per omega L / (2 V)");
        // The same force: q S' C' (omega L' / V) is q S C (omega L / (2 V)).
        CHECK(values_of(vehicle(files), "cnq_cnq")[1] == doctest::Approx(12 * 2 * 0.0127 * 0.127 / (s * l)).epsilon(1e-11));
    }
    SUBCASE("a moment coefficient on another reference length") {
        files.write("cld.csv", "mach,cld\n0,3\n2,2\n");
        rigg::ImportOptions o;
        o.slot = "cld";
        o.convention.reference_length = 0.3;
        (void)rigg::import_table("r/vehicle.jsonc", "cld.csv", catalogue(), files, o);
        CHECK(values_of(vehicle(files), "cld_cld")[0] == doctest::Approx(3 * 0.3 / l).epsilon(1e-11));
    }
    SUBCASE("positions in millimetres, forward from the centre of mass") {
        files.write("cp.csv", "mach,cp\n0,-400\n0.8,-420\n");
        rigg::ImportOptions o;
        o.slot = "xcp";
        o.id = "xcp_rocketpy";
        o.convention.unit = "mm";
        o.convention.origin = 1.28;
        o.convention.forward = true;
        const auto r = rigg::import_table("r/vehicle.jsonc", "cp.csv", catalogue(), files, o);
        CHECK(r.conversions == std::vector<std::string>{
                                   "values from mm to m",
                                   "positions measured forward from 1.28 m aft of the reference point, to aft of the reference point"});
        CHECK(values_of(vehicle(files), "xcp_rocketpy") == std::vector<double>{1.68, 1.7});
    }
    SUBCASE("inputs in milliseconds, in a file of their own") {
        std::string csv = "t,F\n";
        for (int i = 0; i <= 11; ++i) {
            csv += std::to_string(i * 100) + "," + std::to_string(i < 11 ? 1000 : 0) + "\n";
        }
        files.write("motor.csv", csv);
        rigg::ImportOptions o;
        o.slot = "thrust";
        o.convention.input_unit = "ms";
        const auto r = rigg::import_table("r/vehicle.jsonc", "motor.csv", catalogue(), files, o);
        CHECK(r.id == "thrust_motor");
        CHECK(r.file == "data/thrust_motor.csv");
        CHECK(r.input_max == 1.1);
        CHECK(*files.read("r/data/thrust_motor.csv") ==
              "# Imported by Rigg from ../motor.csv for the slot thrust; converted: inputs from ms to s.\n"
              "time,thrust_motor\n0.0,1000.0\n0.1,1000.0\n0.2,1000.0\n0.3,1000.0\n0.4,1000.0\n0.5,1000.0\n"
              "0.6,1000.0\n0.7,1000.0\n0.8,1000.0\n0.9,1000.0\n1.0,1000.0\n1.1,0.0\n");
        CHECK(vehicle(files)["setup"]["variables"]["thrust_motor"]["table"] == "data/thrust_motor.csv");
        // The design still fits and flies with the new table filled in.
        (void)rigg::fill("r/vehicle.jsonc", "thrust", "thrust_motor", catalogue(), files);
        const json report = rigg::check("r/vehicle.jsonc", catalogue(), files);
        CHECK(report["passed"] == true);
    }
}

TEST_CASE("slots: importing and filling, with the envelope") {
    rigg::MemoryFiles files = design();
    files.write("cd_off.csv", "mach,cd\n0.1,0.5\n0.9,0.6\n");
    rigg::ImportOptions o;
    o.slot = "cd";
    o.id = "cd_power_off";
    o.fill = true;
    o.where.phase = "coast";
    const auto r = rigg::import_table("r/vehicle.jsonc", "cd_off.csv", catalogue(), files, o);
    CHECK(r.filled.places == std::vector<std::string>{"/profiles/ballistic/phases/2/variables/cd",
                                                      "/profiles/nominal/phases/2/variables/cd"});
    CHECK(r.filled.changes == std::vector<std::string>{
                                  "envelope aero.mach: min 0.1, where the table cd_power_off begins",
                                  "envelope aero.mach: max 2 to 0.9, where the table cd_power_off ends"});
    const json v = vehicle(files);
    CHECK(v["envelope"]["aero.mach"] == json::parse(R"({ "min": 0.1, "max": 0.9 })"));
    CHECK(v["profiles"]["nominal"]["phases"][2]["variables"]["cd"] == "cd_power_off");
    CHECK(v["setup"]["variables"]["cd"] == "cd_example");
    CHECK(rigg::check("r/vehicle.jsonc", catalogue(), files, {.flukt = false})["fits"] == true);

    SUBCASE("the same ID again") {
        CHECK(error_of([&] { (void)rigg::import_table("r/vehicle.jsonc", "cd_off.csv", catalogue(), files, o); }) ==
              "the vehicle has a variable cd_power_off already; choose another ID with --id, or replace it with --overwrite");
        o.overwrite = true;
        CHECK_NOTHROW((void)rigg::import_table("r/vehicle.jsonc", "cd_off.csv", catalogue(), files, o));
    }
}

TEST_CASE("slots: import errors") {
    rigg::MemoryFiles files = design();
    files.write("t.csv", "mach,cd\n0,0.4\n1,0.5\n");
    const auto import = [&](rigg::ImportOptions o) {
        return error_of([&] { (void)rigg::import_table("r/vehicle.jsonc", "t.csv", catalogue(), files, o); });
    };
    rigg::ImportOptions o;
    o.slot = "cmqq";
    CHECK(import(o) == "the template rocket.passive_axisymmetric has no slot \"cmqq\"; did you mean \"cmq\"? (rigg template "
                       "rocket.passive_axisymmetric lists them)");
    o.slot = "reference_area";
    CHECK(import(o).find("the slot reference_area takes a single value: fill it with rigg fill") == 0);
    o.slot = "cd";
    o.id = "cna";
    CHECK(import(o) == "the ID cna is the name of a slot; choose another with --id");
    o.id = "2cd";
    CHECK(import(o).find("a table's ID is a variable's name") == 0);
    o.id.clear();
    o.convention.rate_divisor = 1.0;
    CHECK(import(o) == "a rate's normalisation is for damping and rate coefficients, and the slot cd is not one");
    o.convention = {};
    o.convention.reference_length = 0.1;
    CHECK(import(o) == "a reference length is for moment, damping and rate coefficients, and the slot cd is a force coefficient");
    o.convention = {};
    o.convention.origin = 1.0;
    CHECK(import(o) == "an origin and a direction are for positions, and the slot cd is not one");
    o.convention = {};
    o.convention.unit = "m";
    CHECK(import(o).find("the values' unit: ") == 0);
    o.convention = {};
    o.out_of_range = "wrap";
    CHECK(import(o) == "out of range: expected \"clamp\", \"linear\" or \"error\", not \"wrap\"");
}

TEST_CASE("slots: filling in the setup, a phase or a mode") {
    rigg::MemoryFiles files = design();
    const std::string path = "r/vehicle.jsonc";

    auto r = rigg::fill(path, "cmq", -160, catalogue(), files);
    CHECK(r.places == std::vector<std::string>{"/setup/variables/cmq"});
    CHECK(vehicle(files)["setup"]["variables"]["cmq"] == -160);

    r = rigg::fill(path, "cmq", "cmq_example", catalogue(), files, in_mode("parachute"));
    CHECK(r.places == std::vector<std::string>{"/modes/parachute/variables/cmq"});

    r = rigg::fill(path, "cd", "cd_example", catalogue(), files, in_phase("coast", "ballistic"));
    CHECK(r.places == std::vector<std::string>{"/profiles/ballistic/phases/2/variables/cd"});
    CHECK(vehicle(files)["profiles"]["nominal"]["phases"][2]["variables"]["cd"] == "cd_power_off_example");

    r = rigg::fill(path, "reference_area", json::parse(R"({ "value": 177, "unit": "cm^2" })"), catalogue(), files);
    CHECK(r.places == std::vector<std::string>{"/setup/vehicle/reference_area"});

    r = rigg::unfill(path, "cd", catalogue(), files, in_phase("coast"));
    CHECK(r.places.size() == 2);
    CHECK_FALSE(vehicle(files)["profiles"]["nominal"]["phases"][2].contains("variables"));
    CHECK(rigg::check(path, catalogue(), files)["passed"] == true);

    const auto fill = [&](const std::string& slot, const json& value, const rigg::FillPlace& where = {}) {
        return error_of([&] { (void)rigg::fill(path, slot, value, catalogue(), files, where); });
    };
    CHECK(fill("cd", "cd_exmple") ==
          "the vehicle has no variable \"cd_exmple\"; did you mean \"cd_example\"? (rigg import adds tables)");
    CHECK(fill("cd", "thrust_example") == "the table thrust_example is over time, but the slot cd is over aero.mach");
    CHECK(fill("reference_area", "cd_example") == "the slot reference_area takes a single value, not a table");
    CHECK(fill("cd", "cd") == "the slot cd cannot be filled with itself");
    CHECK(fill("cd", "cd example") == "fill a slot with a table's ID, a variable's name or a number, not \"cd example\"");
    // A variable that is an expression, which Rigg does not check.
    CHECK(rigg::fill(path, "cnq", "static_margin", catalogue(), files).places == std::vector<std::string>{"/setup/variables/cnq"});
    (void)rigg::fill(path, "cnq", "cnq_estimate", catalogue(), files);
    CHECK(fill("cd", "cd_example", in_phase("glide")) == "the vehicle has no phase named \"glide\" in its profiles");
    CHECK(fill("cd", "cd_example", in_phase("coast", "x")) == "the vehicle has no profile \"x\"");
    CHECK(fill("cd", "cd_example", in_mode("drogue")) == "the vehicle has no mode \"drogue\"; its modes: parachute");
    // Phases may change the vehicle's settings too.
    CHECK(rigg::fill(path, "reference_area", 0.02, catalogue(), files, in_phase("coast", "nominal")).places ==
          std::vector<std::string>{"/profiles/nominal/phases/2/vehicle/reference_area"});
    CHECK(fill("reference_area", json::parse(R"({ "value": 1, "unit": "m" })")).find("the slot reference_area: ") == 0);
    CHECK(error_of([&] { (void)rigg::unfill(path, "cd", catalogue(), files, {}); }).find("a slot cannot be emptied") == 0);
    CHECK(error_of([&] { (void)rigg::unfill(path, "cd", catalogue(), files, in_phase("boost")); }) ==
          "the slot cd is not filled in the phase boost itself");
    CHECK(error_of([&] { (void)rigg::fill("r/scenarios/launch.jsonc", "cd", "cd_example", catalogue(), files); }) ==
          "r/scenarios/launch.jsonc is a scenario: give the vehicle file it flies");
}

TEST_CASE("jsonc: comments and the order of new members") {
    rigg::jsonc::Document doc("{\n  \"a\": 1\n}");
    doc.set("/b", 2, "Two.\nReally.");
    CHECK(doc.text() == "{\n  \"a\": 1,\n  // Two.\n  // Really.\n  \"b\": 2\n}");
    doc.set("/b", 3, "Ignored: the member is there.");
    CHECK(doc.text() == "{\n  \"a\": 1,\n  // Two.\n  // Really.\n  \"b\": 3\n}");

    rigg::jsonc::Document empty("{\n  \"v\": {}\n}");
    empty.set("/v/x", 1, "Why.");
    CHECK(empty.text() == "{\n  \"v\": {\n    // Why.\n    \"x\": 1\n  }\n}");

    rigg::jsonc::ordered_json ordered = rigg::jsonc::ordered_json::object();
    ordered["table"] = "data/t.csv";
    ordered["inputs"] = {"aero.mach"};
    rigg::jsonc::Document doc2("{ \"v\": 1 }");
    doc2.set_ordered("/t", ordered);
    CHECK(doc2.text() == "{ \"v\": 1, \"t\": { \"table\": \"data/t.csv\", \"inputs\": [\"aero.mach\"] } }");
}
