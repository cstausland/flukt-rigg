// The methods of rocket.passive_axisymmetric (src/rocket.hpp, docs/methods.md): the inputs,
// the motor file, Barrowman's method against RocketPy's, the drag build-up and the mass.

#include "rocket.hpp"

#include <rigg/error.hpp>
#include <rigg/files.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

using json = rigg::rocket::json;
namespace rk = rigg::rocket;

namespace {

/// The rocket of the RocketPy check case (tests/rocketpy/README.md), in Rigg's inputs.
json rocketpy_inputs() {
    return json::parse(R"({
        "body": [
            {"type": "nose", "shape": "von_karman", "length": 0.55, "diameter": 0.127},
            {"type": "tube", "length": 1.92},
            {"type": "transition", "length": 0.06, "aft_diameter": 0.087}
        ],
        "fins": {"count": 4, "root_chord": 0.12, "tip_chord": 0.06, "span": 0.11, "position": 2.33}
    })");
}

std::optional<std::string> no_files(const std::string&) {
    return std::nullopt;
}

/// A CSV table of two columns, by its first.
std::map<double, double> read_table(const std::string& path) {
    std::ifstream in(path);
    std::map<double, double> out;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#' || line[0] == 'm') {
            continue;
        }
        const std::size_t comma = line.find(',');
        out[std::stod(line.substr(0, comma))] = std::stod(line.substr(comma + 1));
    }
    return out;
}

constexpr double reference_area = 0.012667686977437444;
constexpr double reference_length = 0.127;

std::string message_of(const std::function<void()>& f) {
    try {
        f();
    } catch (const rigg::Error& e) {
        return e.what();
    }
    return "(no error)";
}

} // namespace

TEST_CASE("rocket methods: Barrowman's method gives RocketPy's normal force and centre of pressure") {
    const rk::Rocket r = rk::read_rocket(rocketpy_inputs(), "inputs", no_files, {.body = true});
    const auto cna = read_table(RIGG_SOURCE_DIR "/tests/rocketpy/tables/cna.csv");
    const auto cp = read_table(RIGG_SOURCE_DIR "/tests/rocketpy/tables/cp.csv");
    std::vector<double> mach;
    for (const auto& [m, v] : cna) {
        mach.push_back(m);
    }
    const rk::Barrowman b = rk::barrowman(r, reference_area, reference_length, mach);
    for (std::size_t i = 0; i < mach.size(); ++i) {
        CAPTURE(mach[i]);
        // RocketPy's centre of pressure is from the centre of dry mass, 1.28 m aft of the nose
        // tip, positive forwards.
        CHECK(b.cna[i] == doctest::Approx(cna.at(mach[i])).epsilon(1e-9));
        CHECK(b.xcp[i] == doctest::Approx(1.28 - cp.at(mach[i])).epsilon(1e-6));
    }
}

TEST_CASE("rocket methods: the inputs say what is wrong and where") {
    const auto error = [](const char* text, rk::Needs needs = {.body = true}) {
        return message_of([&] { (void)rk::read_rocket(json::parse(text), "inputs", no_files, needs); });
    };
    CHECK(error(R"({"body": [{"type": "tube", "length": 1, "diameter": 0.1}]})") ==
          "inputs.body[0]: the body starts with its nose: {\"type\": \"nose\", ...}");
    CHECK(error(R"({"body": [{"type": "nose", "shape": "von karman", "length": 0.5, "diameter": 0.1}], "fin": {}})") ==
          "inputs.fin: Rigg does not know this input; did you mean \"fins\"?");
    CHECK(error(R"({"body": [{"type": "nose", "shape": "ogiv", "length": 0.5, "diameter": 0.1}]})")
              .starts_with("inputs.body[0].shape: Rigg does not know the shape \"ogiv\""));
    CHECK(error(R"({"body": [{"type": "nose", "shape": "power", "length": 0.5, "diameter": 0.1}]})") ==
          "inputs.body[0]: a power nose needs its \"parameter\"");
    CHECK(error(R"({"body": [{"type": "nose", "shape": "conical", "length": {"value": 50, "unit": "cm"}, "diameter": 0.1,
                              "material": "cardbord", "thickness": 0.002}]})")
              .starts_with("inputs.body[0].material: Rigg does not know the material \"cardbord\"; did you mean \"cardboard\"?"));
    CHECK(error(R"({"body": [{"type": "nose", "shape": "conical", "length": 0.5, "diameter": 0.1}]})", {.body = true, .masses = true})
              .starts_with("inputs.body[0]: give its material and its \"thickness\""));
    CHECK(error(R"({"body": [{"type": "nose", "shape": "conical", "length": 0.5, "diameter": 0.1}],
                    "fins": {"count": 3, "root_chord": 0.1, "tip_chord": 0.05, "span": 0.05, "position": 0.45}})") ==
          "inputs.fins.position: the fins' root must be on the body, which ends 0.5 m aft of the nose tip");
    CHECK(error("{}", {.body = true}) == "inputs: \"body\", the rocket's body from its nose, is required");
}

TEST_CASE("rocket methods: the mass of the body, the fins and what is inside") {
    // A solid cone, a cardboard-like tube and rectangular fins, against their formulas.
    const rk::Rocket r = rk::read_rocket(json::parse(R"({
        "body": [
            {"type": "nose", "shape": "conical", "length": 0.3, "diameter": 0.1, "filled": true, "material": 1000},
            {"type": "tube", "length": 1.0, "thickness": 0.002, "material": {"value": 1, "unit": "g/cm^3"}}
        ],
        "fins": {"count": 4, "root_chord": 0.2, "tip_chord": 0.2, "span": 0.1, "position": 1.0, "thickness": 0.004,
                 "material": "plywood"},
        "masses": [{"name": "payload", "mass": 2.0, "position": 0.5, "length": 0.2, "diameter": 0.09}]
    })"),
                                         "inputs", no_files, {.body = true, .masses = true, .fin_thickness = true});
    const double pi = 3.14159265358979323846;
    struct Part {
        double m, x, ixx, iyy;
    };
    const double rc = 0.05;
    const Part cone{1000 * pi * rc * rc * 0.3 / 3, 0.225, 0.3 * 1000 * pi * rc * rc * 0.1 * rc * rc,
                    1000 * pi * rc * rc * 0.1 * (3 * rc * rc / 20 + 3 * 0.09 / 80)};
    const double ri = 0.048;
    const double mt = 1000 * pi * (rc * rc - ri * ri);
    const Part tube{mt, 0.8, mt * (rc * rc + ri * ri) / 2, mt * (3 * (rc * rc + ri * ri) + 1.0) / 12};
    const double mf = 630 * 0.2 * 0.1 * 0.004;  // One fin.
    const double rho2 = rc * rc + rc * 0.1 + 0.01 / 3;  // The mean of the square of the distance from the axis.
    const Part fins{4 * mf, 1.1, 4 * mf * rho2, 4 * mf * 0.04 / 12 + 2 * mf * rho2};
    const Part payload{2.0, 0.5, 2.0 * 0.045 * 0.045 / 2, 2.0 * (3 * 0.045 * 0.045 + 0.04) / 12};
    double m = 0, first = 0, ixx = 0, iyy_tip = 0;
    for (const Part& p : {cone, tube, fins, payload}) {
        m += p.m;
        first += p.m * p.x;
        ixx += p.ixx;
        iyy_tip += p.iyy + p.m * p.x * p.x;
    }
    const rk::MassProperties dry = rk::dry_mass(r);
    CHECK(dry.mass == doctest::Approx(m).epsilon(1e-9));
    CHECK(dry.xcg == doctest::Approx(first / m).epsilon(1e-9));
    CHECK(dry.ixx == doctest::Approx(ixx).epsilon(1e-5));
    CHECK(dry.iyy == doctest::Approx(iyy_tip - m * (first / m) * (first / m)).epsilon(1e-5));
}

TEST_CASE("rocket methods: a RASP motor file, and the mass as the motor burns") {
    const std::string eng = R"(; A made-up motor
Example 100 600 0 3.1 5.1 Rigg
0.1 2500
0.5 2200
3 2000
3.5 300
3.6 0
;
)";
    const rk::Motor motor = rk::read_eng(eng, "example.eng");
    CHECK(motor.name == "Example");
    CHECK(motor.diameter == doctest::Approx(0.1));
    CHECK(motor.length == doctest::Approx(0.6));
    REQUIRE(motor.times.size() == 6);
    CHECK(motor.times.front() == 0.0);
    CHECK(motor.thrusts.front() == 0.0);
    CHECK(motor.impulse() == doctest::Approx(6905.0));
    CHECK(motor.propellant_at(0.0) == doctest::Approx(3.1));
    CHECK(motor.propellant_at(3.6) == doctest::Approx(0.0));
    CHECK(motor.propellant_at(1.0) == doctest::Approx(3.1 * (1.0 - (125.0 + 940.0 + 1090.0) / 6905.0)));

    CHECK(message_of([] { (void)rk::read_eng("Example 100 600 0 3.1", "m.eng"); })
              .starts_with("m.eng:1: expected a RASP motor's header"));
    CHECK(message_of([] {
              (void)rk::read_eng(R"(Example 100 600 0 3.1 5.1 Rigg
0.5 10
0.2 0
)",
                                 "m.eng");
          }) == "m.eng:3: the times must increase");

    const auto read = [&](const std::string& file) -> std::optional<std::string> {
        return file == "motors/example.eng" ? std::optional<std::string>(eng) : std::nullopt;
    };
    const json inputs = json::parse(R"({
        "body": [
            {"type": "nose", "shape": "ogive", "length": 0.45, "diameter": 0.15, "mass": 1.0},
            {"type": "tube", "length": 1.4, "mass": 4.0}
        ],
        "motor": {"file": "motors/example.eng", "position": 1.85}
    })");
    const rk::Rocket r = rk::read_rocket(inputs, "inputs", read, {.body = true, .masses = true, .motor = true});
    const rk::MassTables tables = rk::mass_tables(r);
    // The thrust curve's times, and times between them where the mass curves: a straight line
    // between two times of the table stays within 1e-4 of the propellant of the mass, which falls
    // with the impulse.
    REQUIRE(tables.time.size() > r.motor->times.size());
    for (const double t : r.motor->times) {
        CHECK(std::find(tables.time.begin(), tables.time.end(), t) != tables.time.end());
    }
    const double burnt_out = tables.values.back().mass;
    for (std::size_t i = 0; i < tables.time.size(); ++i) {
        CHECK(tables.values[i].mass == doctest::Approx(burnt_out + r.motor->propellant_at(tables.time[i])));
        if (i + 1 < tables.time.size()) {
            const double middle = (tables.time[i] + tables.time[i + 1]) / 2.0;
            const double line = (tables.values[i].mass + tables.values[i + 1].mass) / 2.0;
            CHECK(std::abs(line - burnt_out - r.motor->propellant_at(middle)) <= 1e-4 * 3.1);
        }
    }
    CHECK(tables.values.front().mass == doctest::Approx(10.1));
    CHECK(tables.values.back().mass == doctest::Approx(7.0));
    // The motor's centre stays put; the centre of mass moves forwards as the grain burns.
    CHECK(tables.values.back().xcg < tables.values.front().xcg);
    CHECK(tables.values.back().ixx < tables.values.front().ixx);

    json missing = inputs;
    missing["motor"]["file"] = "motors/other.eng";
    CHECK(message_of([&] { (void)rk::read_rocket(missing, "inputs", read, {.motor = true}); }) ==
          "inputs.motor.file: cannot read the motor file 'motors/other.eng'");
}

TEST_CASE("rocket methods: the drag build-up, OpenRocket's") {
    json in = rocketpy_inputs();
    in["fins"]["thickness"] = 0.004;
    const rk::Rocket r = rk::read_rocket(in, "inputs", no_files, {.body = true, .fin_thickness = true});
    const rk::Drag d = rk::drag(r, reference_area, rk::mach_grid());
    REQUIRE(d.mach.size() == 9);
    // Hand-made from OpenRocket's formulas at Mach 0.3: the friction limited by the paint's
    // roughness, the square fins' edges, the boat tail's pressure and the base.
    const double pi = 3.14159265358979323846;
    const double cf = 0.032 * std::pow(60e-6 / 2.53, 0.2) * (1 - 0.1 * 0.09);
    const double stagnation = 0.85 * (1 + 0.09 / 4 + 0.0081 / 40);
    const double base = 0.12 + 0.13 * 0.09;
    const double sweep = std::cos(std::atan(0.06 / 0.11));
    const double fins_pressure = 4 * (stagnation * sweep * sweep + base) * 0.11 * 0.004 / reference_area;
    const double boat_tail = base * pi * (0.0635 * 0.0635 - 0.0435 * 0.0435) / reference_area * (3 - 1.5) / 2;
    CHECK(d.pressure[3] == doctest::Approx(fins_pressure + boat_tail).epsilon(1e-9));
    CHECK(d.base[3] == doctest::Approx(base * pi * 0.0435 * 0.0435 / reference_area).epsilon(1e-9));
    const double mac = 2.0 / 3.0 * (0.18 - 0.12 * 0.06 / 0.18);
    const double fins_friction = 4 * cf * (1 + 2 * 0.004 / mac) * 2 * 0.0099 / reference_area;
    CHECK(d.friction[3] > fins_friction);
    CHECK(d.friction[3] == doctest::Approx(0.306).epsilon(0.01));
    // The von Karman nose has no pressure drag below Mach 0.9; without a nozzle exit, the
    // burning motor's drag is the same.
    CHECK(d.power_on[3] == d.power_off[3]);
    CHECK(d.power_off[0] == doctest::Approx(d.friction[0] + d.pressure[0] + d.base[0]));
}
