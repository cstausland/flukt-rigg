// The warnings of rigg check (docs/user_guide.md, "Warnings"): what each finds in the slots'
// tables and the flights, the limits the extension changes, and its mistakes.

#include <rigg/rigg.hpp>

#include <doctest/doctest.h>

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

const json& warning(const json& report, const std::string& name) {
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
    const json& rail = warning(flown, "rail_exit_speed");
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
