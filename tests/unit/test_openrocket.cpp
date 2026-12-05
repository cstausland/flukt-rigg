// The methods of rocket.passive_axisymmetric against OpenRocket 24.12, on the template's example
// rocket (tests/openrocket/README.md, docs/validation.md): OpenRocket's numbers, made once by
// tests/openrocket/make_reference.py, against Rigg's methods on the same inputs.

#include "rocket.hpp"

#include <rigg/rigg.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using json = rigg::rocket::json;
namespace rk = rigg::rocket;

namespace {

json reference() {
    std::ifstream in(RIGG_SOURCE_DIR "/tests/openrocket/example_rocket.json");
    std::stringstream text;
    text << in.rdbuf();
    return json::parse(text.str());
}

const rigg::Template& rocket_template() {
    static const rigg::Catalogue c = rigg::Catalogue::built_in();
    return c.get("rocket.passive_axisymmetric");
}

rk::Rocket example_rocket(const json& inputs) {
    const rigg::Template& t = rocket_template();
    const auto read_file = [&](const std::string& path) -> std::optional<std::string> {
        const auto it = t.files.find(path);
        return it == t.files.end() ? std::nullopt : std::optional<std::string>(it->second);
    };
    return rk::read_rocket(inputs, "inputs", read_file, {.body = true, .masses = true, .fin_thickness = true, .motor = true});
}

std::vector<double> numbers(const json& list) {
    return list.get<std::vector<double>>();
}

/// The largest difference, relative to OpenRocket's value if `relative`.
double largest(const std::vector<double>& rigg, const std::vector<double>& openrocket, bool relative) {
    REQUIRE(rigg.size() == openrocket.size());
    double out = 0.0;
    for (std::size_t i = 0; i < rigg.size(); ++i) {
        const double d = std::abs(rigg[i] - openrocket[i]);
        out = std::max(out, relative ? d / std::abs(openrocket[i]) : d);
    }
    return out;
}

} // namespace

TEST_CASE("OpenRocket: the reference is of the template's example inputs") {
    // If this fails, the example inputs have changed: make the reference again
    // (tests/openrocket/README.md).
    CHECK(reference().at("inputs") == json(rocket_template().example_inputs));
}

TEST_CASE("OpenRocket: Barrowman's method, the drag build-up and the mass") {
    const json ref = reference();
    const rk::Rocket r = example_rocket(ref.at("inputs"));
    const double area = ref.at("reference_area").get<double>();
    const double length = ref.at("reference_length").get<double>();
    const json& aero = ref.at("aerodynamics");
    const std::vector<double> mach = numbers(aero.at("mach"));

    const rk::Barrowman b = rk::barrowman(r, area, length, mach);
    const double cna = largest(b.cna, numbers(aero.at("cna")), true);
    const double xcp = largest(b.xcp, numbers(aero.at("xcp")), false);
    // To Mach 0.5, where OpenRocket starts to move the fins' centre of pressure aft.
    const std::size_t subsonic = static_cast<std::size_t>(std::count_if(mach.begin(), mach.end(), [](double m) { return m <= 0.5 + 1e-9; }));
    const double xcp_subsonic =
        largest(std::vector<double>(b.xcp.begin(), b.xcp.begin() + static_cast<std::ptrdiff_t>(subsonic)),
                std::vector<double>(aero.at("xcp").begin(), aero.at("xcp").begin() + static_cast<std::ptrdiff_t>(subsonic)), false);
    MESSAGE("normal force slope: within ", cna * 100, " %; centre of pressure: within ", xcp_subsonic * 1000,
            " mm to Mach 0.5, ", xcp * 1000, " mm to Mach 0.8");

    const rk::Drag d = rk::drag(r, area, mach);
    const double cd = largest(d.power_off, numbers(aero.at("cd")), true);
    const double friction = largest(d.friction, numbers(aero.at("cd_friction")), true);
    const double pressure = largest(d.pressure, numbers(aero.at("cd_pressure")), true);
    const double base = largest(d.base, numbers(aero.at("cd_base")), true);
    MESSAGE("drag: within ", cd * 100, " %; friction ", friction * 100, " %, pressure ", pressure * 100, " %, base ",
            base * 100, " %");

    const rk::MassProperties dry = rk::dry_mass(r);
    const json& structure = ref.at("structure");
    const rk::MassTables tables = rk::mass_tables(r);
    const json& launch = ref.at("launch");
    const json& burnout = ref.at("burnout");
    const json& motor = ref.at("motor");
    // OpenRocket's numbers are at the thrust curve's times, which the tables have among others.
    std::vector<double> motor_mass;
    for (const double t : numbers(motor.at("time"))) {
        const auto at = std::find(tables.time.begin(), tables.time.end(), t);
        REQUIRE(at != tables.time.end());
        motor_mass.push_back(tables.values[static_cast<std::size_t>(at - tables.time.begin())].mass - dry.mass);
    }
    const double motor_mass_difference = largest(motor_mass, numbers(motor.at("mass")), false);
    MESSAGE("dry mass: ", dry.mass, " kg against ", structure.at("mass").get<double>(), "; centre of mass ", dry.xcg,
            " m against ", structure.at("xcg").get<double>(), "; inertia ", dry.ixx, " and ", dry.iyy, " kg m^2 against ",
            structure.at("ixx").get<double>(), " and ", structure.at("iyy").get<double>());
    MESSAGE("with the motor, at launch: ", tables.values.front().mass, " kg at ", tables.values.front().xcg,
            " m, inertia ", tables.values.front().ixx, " and ", tables.values.front().iyy, " kg m^2; OpenRocket ",
            launch.dump());
    MESSAGE("at burnout: ", tables.values.back().mass, " kg at ", tables.values.back().xcg, " m, inertia ",
            tables.values.back().ixx, " and ", tables.values.back().iyy, " kg m^2; OpenRocket ", burnout.dump());
    MESSAGE("the motor's mass: within ", motor_mass_difference * 1000, " g");

    // Barrowman's method: OpenRocket's normal force; its centre of pressure to Mach 0.5, above
    // which OpenRocket moves the fins' aft and Rigg keeps them at a quarter of their mean chord.
    CHECK(cna < 1e-9);
    CHECK(xcp_subsonic < 0.0005);
    CHECK(xcp < 0.01);
    // The drag build-up is OpenRocket's, but for the air's viscosity in the Reynolds number.
    CHECK(cd < 1e-4);
    CHECK(friction < 1e-4);
    CHECK(pressure < 1e-9);
    CHECK(base < 1e-9);
    // The mass of the parts and the motor's is OpenRocket's. The roll inertia differs by the
    // fins' (1 %) and the motor's, which OpenRocket takes as a solid cylinder.
    const auto close = [](double rigg, const json& openrocket, double tolerance) {
        return std::abs(rigg - openrocket.get<double>()) <= tolerance * std::abs(openrocket.get<double>());
    };
    CHECK(close(dry.mass, structure.at("mass"), 1e-9));
    CHECK(close(dry.xcg, structure.at("xcg"), 1e-6));
    CHECK(close(dry.iyy, structure.at("iyy"), 1e-4));
    CHECK(close(dry.ixx, structure.at("ixx"), 0.02));
    CHECK(motor_mass_difference < 1e-9);
    for (const auto& [rigg, openrocket] : {std::pair{tables.values.front(), &launch}, std::pair{tables.values.back(), &burnout}}) {
        CHECK(close(rigg.mass, openrocket->at("mass"), 1e-9));
        CHECK(close(rigg.xcg, openrocket->at("xcg"), 1e-6));
        CHECK(close(rigg.iyy, openrocket->at("iyy"), 1e-3));
        CHECK(close(rigg.ixx, openrocket->at("ixx"), 0.06));
    }
}
