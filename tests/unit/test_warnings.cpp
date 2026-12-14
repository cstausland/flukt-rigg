// The warnings of rigg check (docs/user_guide.md, "Warnings"): what each finds in the slots'
// tables and the flights, the limits the extension changes, and its mistakes.

#include <rigg/rigg.hpp>

#include <doctest/doctest.h>

#include <cmath>
#include <map>
#include <stdexcept>
#include <string>

using rigg::json;

namespace {

const rigg::Catalogue& catalogue() {
    static const rigg::Catalogue c = rigg::Catalogue::built_in();
    return c;
}

rigg::MemoryFiles new_design() {
    rigg::MemoryFiles files;
    (void)rigg::create(catalogue().get("rocket.passive_axisymmetric"), "rocket", files);
    return files;
}

void edit(rigg::MemoryFiles& files, const std::string& pointer, const json& value) {
    rigg::jsonc::Document doc(*files.read("rocket/vehicle.jsonc"));
    doc.set(pointer, value);
    files.write("rocket/vehicle.jsonc", doc.text());
}

json check(const rigg::MemoryFiles& files, bool run = false) {
    return rigg::check(run ? "rocket/scenarios/launch.jsonc" : "rocket/vehicle.jsonc", catalogue(), files,
                       {.flukt = run, .run = run});
}

json warning(const json& report, const std::string& name) {
    for (const json& w : report.at("warnings")) {
        if (w.at("warning") == name) {
            return w;
        }
    }
    throw std::runtime_error("no warning " + name);
}

} // namespace

TEST_CASE("warnings: the template's, on the starting design") {
    const rigg::Template& t = catalogue().get("rocket.passive_axisymmetric");
    REQUIRE(t.warnings.size() == 5);
    CHECK(t.warnings[3].name == "static_margin");
    CHECK(t.warnings[3].settings.at("min") == 1.0);
    CHECK(t.describe().at("warnings")[4].at("limits").at("phase") == "rail");

    const rigg::MemoryFiles files = new_design();
    const json report = check(files);
    CHECK(report.at("passed") == true);
    for (const json& w : report.at("warnings")) {
        CAPTURE(w.dump());
        CHECK(w.at("state") == (w.at("warning") == "rail_exit_speed" ? "not checked" : "ok"));
    }
    CHECK(warning(report, "thrust_ends").at("message") == "the thrust ends at zero, at 3.6 s");
    CHECK(warning(report, "thrust_to_weight").at("value").get<double>() == doctest::Approx(8.69).epsilon(1e-2));
    CHECK(warning(report, "static_margin").at("message").get<std::string>().starts_with("the static margin is 2.66 to 3.13"));

    // A flight notes the speed leaving the rail.
    const json flown = check(files, true);
    const json rail = warning(flown, "rail_exit_speed");
    CHECK(rail.at("state") == "ok");
    CHECK(rail.at("value").get<double>() == doctest::Approx(29.2).epsilon(1e-2));
}

TEST_CASE("warnings: what each finds") {
    rigg::MemoryFiles files = new_design();
    // A thrust that does not end, and a mass that falls after the thrust ends.
    files.write("rocket/data/thrust.csv", "time,thrust\n0,1000\n2,900\n");
    edit(files, "/setup/variables/mass_example",
         json{{"table", {{"axes", {{0, 2, 4}}}, {"values", {30, 28, 27}}}}, {"inputs", {"time"}}, {"out_of_range", "clamp"}});
    json report = check(files);
    CHECK(warning(report, "thrust_ends").at("state") == "warning");
    CHECK(warning(report, "thrust_ends").at("message").get<std::string>().starts_with(
        "the thrust ends at 900 N, not at zero, at 2 s: beyond its table the motor would not stop"));
    CHECK(warning(report, "mass_flow").at("state") == "ok");
    CHECK(report.at("passed") == true);  // Warnings never fail a check.

    files.write("rocket/data/thrust.csv", "time,thrust\n0,1000\n2,900\n2.1,0\n");
    report = check(files);
    CHECK(warning(report, "thrust_ends").at("state") == "ok");
    CHECK(warning(report, "mass_flow").at("message").get<std::string>().starts_with(
        "the mass falls by 0.95 kg after the thrust ends at 2.1 s"));
    // 987.5 N over the first 0.5 s against 30 kg.
    CHECK(warning(report, "thrust_to_weight").at("state") == "warning");
    CHECK(warning(report, "thrust_to_weight").at("value").get<double>() ==
          doctest::Approx(987.5 / (30 * 9.80665)).epsilon(1e-9));

    // A centre of pressure ahead of the centre of mass; and a slot no warning can read.
    edit(files, "/setup/variables/xcp", 0.9);
    report = check(files);
    CHECK(warning(report, "static_margin").at("state") == "warning");
    CHECK(warning(report, "static_margin").at("value").get<double>() < 0.0);
    edit(files, "/setup/variables/xcp", "xcp_example * 1.1");
    report = check(files);
    CHECK(warning(report, "static_margin").at("state") == "not checked");
    CHECK(warning(report, "static_margin").at("message") == "the slot xcp is filled by an expression, xcp_example * 1.1");
}

TEST_CASE("warnings: the extension changes their limits, or turns them off") {
    rigg::MemoryFiles files = new_design();
    edit(files, "/extensions/flukt.rigg/warnings",
         json{{"static_margin", {{"min", 3}}}, {"thrust_to_weight", false}, {"rail_exit_speed", {{"min", "100 ft/s"}}}});
    json report = check(files);
    CHECK(report.at("fits") == true);
    CHECK(report.at("warnings").size() == 4);
    CHECK(warning(report, "static_margin").at("state") == "warning");
    report = check(files, true);
    CHECK(warning(report, "rail_exit_speed").at("state") == "warning");
    CHECK(warning(report, "rail_exit_speed").at("message").get<std::string>().find("less than 30.5 m/s") != std::string::npos);

    edit(files, "/extensions/flukt.rigg/warnings", false);
    CHECK(check(files).contains("warnings") == false);

    edit(files, "/extensions/flukt.rigg/warnings", json{{"static_margn", {{"min", 3}}}, {"thrust_ends", {{"min", 1}}}});
    report = check(files);
    CHECK(report.at("fits") == false);
    CHECK(report.at("problems")[0].at("message").get<std::string>().starts_with(
        "the template rocket.passive_axisymmetric has no warning \"static_margn\"; did you mean \"static_margin\"?"));
    CHECK(report.at("problems")[1].at("at") == "/extensions/flukt.rigg/warnings/thrust_ends/min");
    CHECK(report.at("problems")[1].at("message") == "the warning thrust_ends has no limit \"min\"; it has none");
}

TEST_CASE("warnings: a template's warnings are Rigg's, reading its slots") {
    std::map<std::string, std::string> folder;
    const auto read = [&](const std::string& warnings) {
        folder["template.jsonc"] =
            R"({ "format_version": 1, "kind": "rigg.template", "name": "t.x", "version": 1, "title": "X",
                 "vehicle": "vehicle.jsonc", "slots": { "thrust": { "title": "Thrust", "unit": "N", "inputs": ["time"] } },
                 "warnings": )" + warnings + " }";
        folder["vehicle.jsonc"] = "{}";
        return rigg::read_template(folder, "mine/t.x");
    };
    CHECK(read(R"({ "thrust_ends": true })").warnings.size() == 1);
    CHECK_THROWS_WITH(read(R"({ "thrust_end": true })"),
                      doctest::Contains("Rigg has no warning \"thrust_end\"; did you mean \"thrust_ends\"?"));
    CHECK_THROWS_WITH(read(R"({ "static_margin": true })"),
                      doctest::Contains("the warning static_margin reads the slot xcp, which the template does not have"));
}

TEST_CASE("warnings: a balloon's free lift, ascent and landing") {
    rigg::MemoryFiles files;
    (void)rigg::create(catalogue().get("aerostat.balloon"), "balloon", files);
    const auto set = [&](const std::string& pointer, const json& value) {
        rigg::jsonc::Document doc(*files.read("balloon/vehicle.jsonc"));
        doc.set(pointer, value);
        files.write("balloon/vehicle.jsonc", doc.text());
    };
    const auto flown = [&] {
        return rigg::check("balloon/scenarios/flight.jsonc", catalogue(), files, {.flukt = true, .run = true});
    };

    // The starting balloon: lifted by 0.8 kg, it rises at about 5 m/s to its burst above 30 km,
    // and its payload lands at under 5 m/s.
    json report = rigg::check("balloon/vehicle.jsonc", catalogue(), files, {.flukt = false});
    CHECK(warning(report, "free_lift").at("state") == "ok");
    CHECK(warning(report, "free_lift").at("value") == 0.8);
    CHECK(warning(report, "ascent_rate").at("state") == "not checked");
    CHECK(warning(report, "landing_speed").at("state") == "not checked");
    report = flown();
    CHECK(report.at("flukt").at("passed") == true);
    const json ascent = warning(report, "ascent_rate");
    CAPTURE(ascent.dump());
    CHECK(ascent.at("state") == "ok");
    CHECK(ascent.at("value").get<double>() == doctest::Approx(5.0).epsilon(0.02));
    CHECK(ascent.at("message").get<std::string>().find("to 31.4 km") != std::string::npos);
    const json landing = warning(report, "landing_speed");
    CAPTURE(landing.dump());
    CHECK(landing.at("state") == "ok");
    CHECK(landing.at("value").get<double>() == doctest::Approx(4.88).epsilon(0.01));
    // The flight notes where the ascent starts and ends, and where the flight ends.
    const json& flight = report.at("flukt");
    CHECK(flight.at("phases").at("ascent").at("start").at("time") == 0.0);
    CHECK(flight.at("phases").at("ascent").at("end").at("altitude").get<double>() > 31000.0);
    CHECK(std::abs(flight.at("end_state").at("height_above_terrain").get<double>()) < 1e-3);

    // Too little gas to rise; too much, and too small a parachute.
    set("/setup/variables/free_lift", -0.1);
    CHECK(warning(rigg::check("balloon/vehicle.jsonc", catalogue(), files, {.flukt = false}), "free_lift").at("state") == "warning");
    set("/setup/variables/free_lift", 4.0);
    set("/setup/variables/parachute_drag_area", 0.3);
    report = flown();
    CHECK(warning(report, "free_lift").at("state") == "ok");
    CHECK(warning(report, "ascent_rate").at("state") == "warning");
    CHECK(warning(report, "ascent_rate").at("message").get<std::string>().find("faster than 8 m/s") != std::string::npos);
    CHECK(warning(report, "landing_speed").at("state") == "warning");
    CHECK(warning(report, "landing_speed").at("value").get<double>() > 8.0);

    // A flight that ends before the balloon bursts, as one that floats would.
    set("/setup/variables/free_lift", 0.8);
    set("/setup/variables/parachute_drag_area", 1.0);
    rigg::jsonc::Document scenario(*files.read("balloon/scenarios/flight.jsonc"));
    scenario.set("/setup/stop", json::array({"geo.height_above_terrain < 0", "time >= 3600"}));
    files.write("balloon/scenarios/flight.jsonc", scenario.text());
    report = flown();
    const json floats = warning(report, "ascent_rate");
    CAPTURE(floats.dump());
    CHECK(floats.at("state") == "warning");
    CHECK(floats.at("message").get<std::string>().find("has not left the phase ascent") != std::string::npos);
    CHECK(warning(report, "landing_speed").at("state") == "not checked");
}

TEST_CASE("warnings: a satellite's wheels, detumbling and pointing") {
    rigg::MemoryFiles files;
    (void)rigg::create(catalogue().get("spacecraft.satellite"), "sat", files);
    const auto set = [&](const std::string& file, const std::string& pointer, const json& value) {
        rigg::jsonc::Document doc(*files.read("sat/" + file));
        doc.set(pointer, value);
        files.write("sat/" + file, doc.text());
    };
    // The deployment to half an hour after the detumbling, which ends at 4224 s.
    set("scenarios/deployment.jsonc", "/setup/stop", "time >= 6000");
    const auto flown = [&] {
        return rigg::check("sat/scenarios/deployment.jsonc", catalogue(), files, {.flukt = true, .run = true});
    };

    // Four wheels in a pyramid, each axis at 54.7 deg to body z: the sum of a a^T is 4/3 times
    // the identity.
    json report = rigg::check("sat/vehicle.jsonc", catalogue(), files, {.flukt = false});
    CHECK(warning(report, "wheel_axes").at("state") == "ok");
    CHECK(warning(report, "wheel_axes").at("value").get<double>() == doctest::Approx(64.0 / 27.0).epsilon(1e-12));
    CHECK(warning(report, "wheel_speed").at("state") == "not checked");
    CHECK(warning(report, "detumble_time").at("state") == "not checked");
    CHECK(warning(report, "pointing_error").at("state") == "not checked");

    report = flown();
    CHECK(report.at("flukt").at("passed") == true);
    const json& flight = report.at("flukt");
    // An orbit of 6928 km takes 95.7 min; the detumbling ends at 4224 s.
    CHECK(flight.at("orbit").at("period").get<double>() == doctest::Approx(5740.0).epsilon(2e-3));
    CHECK(flight.at("phases").at("detumble").at("end").at("time").get<double>() == doctest::Approx(4223.8).epsilon(1e-4));
    const json detumble = warning(report, "detumble_time");
    CAPTURE(detumble.dump());
    CHECK(detumble.at("state") == "ok");
    CHECK(detumble.at("value").get<double>() == doctest::Approx(0.736).epsilon(5e-3));
    // The pointing at the Sun from ten minutes after it begins, to within a degree.
    const json& noted = flight.at("maxima").at("pointing_error");
    CHECK(noted.at("phase") == "sun");
    CHECK(noted.at("time").get<double>() >= 4223.8 + 600.0);
    const json pointing = warning(report, "pointing_error");
    CAPTURE(pointing.dump());
    CHECK(pointing.at("state") == "ok");
    CHECK(pointing.at("value").get<double>() > 0.0);
    CHECK(pointing.at("value").get<double>() < 1.0);
    CHECK(flight.at("maxima").contains("rw1.speed"));
    const json speed = warning(report, "wheel_speed");
    CAPTURE(speed.dump());
    CHECK(speed.at("state") == "ok");
    CHECK(speed.at("value").get<double>() > 0.1);
    CHECK(speed.at("value").get<double>() < 0.8);

    // Stricter limits.
    set("vehicle.jsonc", "/extensions/flukt.rigg/warnings",
        json{{"wheel_speed", {{"max", 0.1}}}, {"detumble_time", {{"max_orbits", 0.5}}}, {"pointing_error", {{"max", "0.01 deg"}}}});
    report = flown();
    CHECK(warning(report, "wheel_speed").at("state") == "warning");
    CHECK(warning(report, "wheel_speed").at("message").get<std::string>().find("; above 10%") != std::string::npos);
    CHECK(warning(report, "detumble_time").at("state") == "warning");
    CHECK(warning(report, "pointing_error").at("state") == "warning");
    CHECK(warning(report, "pointing_error").at("message").get<std::string>().find("; more than 0.01 deg") != std::string::npos);
    // Pointing that has not settled when the flight ends.
    set("vehicle.jsonc", "/extensions/flukt.rigg/warnings", json{{"pointing_error", {{"settle_time", 3000}}}});
    report = flown();
    CHECK(warning(report, "pointing_error").at("state") == "not checked");
    CHECK(warning(report, "pointing_error").at("message") == "no flight flew the phases sun nadir inertial for longer than 50 min");

    // Torquers too weak to detumble it in the flight.
    set("vehicle.jsonc", "/setup/variables/bdot_gain", 1.0e4);
    report = flown();
    const json slow = warning(report, "detumble_time");
    CAPTURE(slow.dump());
    CHECK(slow.at("state") == "warning");
    CHECK(slow.at("message").get<std::string>().starts_with("the satellite has not left the phase detumble when the flight ends"));

    // Wheels whose axes lie in a plane; and two wheels.
    set("vehicle.jsonc", "/setup/variables/rw1_axis_z", 0.0);
    set("vehicle.jsonc", "/setup/variables/rw2_axis_z", 0.0);
    set("vehicle.jsonc", "/setup/variables/rw3_axis_z", 0.0);
    set("vehicle.jsonc", "/setup/variables/rw4_axis_z", 0.0);
    report = rigg::check("sat/vehicle.jsonc", catalogue(), files, {.flukt = false});
    CHECK(warning(report, "wheel_axes").at("state") == "warning");
    CHECK(warning(report, "wheel_axes").at("message").get<std::string>().starts_with("the 4 wheels' axes lie close to a plane"));
    (void)rigg::remove_member("sat/vehicle.jsonc", "wheel", "rw3", catalogue(), files);
    (void)rigg::remove_member("sat/vehicle.jsonc", "wheel", "rw4", catalogue(), files);
    report = rigg::check("sat/vehicle.jsonc", catalogue(), files, {.flukt = false});
    CHECK(warning(report, "wheel_axes").at("message").get<std::string>().starts_with(
        "the satellite has 2 wheels: fewer than three cannot turn it about every axis"));
}

TEST_CASE("warnings: a warning's list is the template's") {
    std::map<std::string, std::string> folder;
    folder["template.jsonc"] =
        R"({ "format_version": 1, "kind": "rigg.template", "name": "t.x", "version": 1, "title": "X",
             "vehicle": "vehicle.jsonc", "slots": { "mass": { "title": "Mass", "unit": "kg" } },
             "warnings": { "wheel_axes": true } })";
    folder["vehicle.jsonc"] = "{}";
    CHECK_THROWS_WITH((void)rigg::read_template(folder, "mine/t.x"),
                      doctest::Contains("the warning wheel_axes reads the list wheels, which the template does not have"));
}
