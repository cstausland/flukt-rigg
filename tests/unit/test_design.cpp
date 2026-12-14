// Designs: new ones from templates, opening and checking them, how they fit, and adopting
// files written by hand.

#include <rigg/rigg.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <string>

using rigg::json;

namespace {

const rigg::Template& rocket() {
    static const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    return catalogue.get("rocket.passive_axisymmetric");
}

/// The rocket template's starting vehicle, as a value.
json starting_vehicle() {
    return rigg::jsonc::Document(rocket().files.at("vehicle.jsonc")).value();
}

/// The rocket's starting vehicle with one change.
json changed(const std::string& pointer, const json& value) {
    rigg::jsonc::Document doc(rocket().files.at("vehicle.jsonc"));
    doc.set(pointer, value);
    return doc.value();
}

bool has_problem(const rigg::Fit& fit, const std::string& at, const std::string& part) {
    return std::any_of(fit.problems.begin(), fit.problems.end(), [&](const rigg::Problem& p) {
        return p.at == at && p.message.find(part) != std::string::npos;
    });
}

std::string messages(const rigg::Fit& fit) {
    std::string out;
    for (const rigg::Problem& p : fit.problems) {
        out += p.where() + ": " + p.message + "\n";
    }
    return out;
}

} // namespace

TEST_CASE("design: every built-in template's starting files fit it, pass Flukt and run") {
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    for (const rigg::Template& t : catalogue.templates()) {
        INFO(t.name);
        rigg::MemoryFiles files;
        const auto written = rigg::create(t, "design", files);
        CHECK(written.size() == t.files.size() - t.example_files.size());

        // Checking the vehicle file flies each starting scenario once; none warns.
        const json vehicle = rigg::check("design/" + t.vehicle, catalogue, files, {.flukt = true, .run = true});
        INFO(vehicle.dump(2));
        CHECK(vehicle["passed"] == true);
        CHECK(vehicle["fits"] == true);
        CHECK(vehicle["flukt"]["passed"] == true);
        CHECK(vehicle["template"]["name"] == t.name);
        CHECK(vehicle["notes"].empty());
        REQUIRE(vehicle["flukt"]["scenarios"].size() == t.scenarios.size());
        for (const json& flight : vehicle["flukt"]["scenarios"]) {
            CHECK(flight["ran"] == true);
            CHECK(flight["passed"] == true);
        }
        for (const json& w : vehicle.value("warnings", json::array())) {
            CAPTURE(w.dump());
            CHECK(w.at("state") != "warning");
        }

        for (const rigg::StartingScenario& s : t.scenarios) {
            const json scenario = rigg::check("design/" + s.file, catalogue, files, {.flukt = true});
            INFO(scenario.dump(2));
            CHECK(scenario["passed"] == true);
            CHECK(scenario["vehicle_file"] == "design/" + t.vehicle);
            CHECK(scenario["flukt"]["passed"] == true);
            CHECK(scenario["fits"] == true);
        }
    }
}

TEST_CASE("design: the rocket's starting scenario lands under its parachute") {
    rigg::MemoryFiles files;
    (void)rigg::create(rocket(), "r", files);
    const json r = rigg::check("r/scenarios/launch.jsonc", rigg::Catalogue::built_in(), files, {.run = true});
    CHECK(r["flukt"]["end"].get<std::string>().find("geo.height_above_terrain < 0") != std::string::npos);
    CHECK(r["flukt"]["end_time"].get<double>() > 100.0);
}

TEST_CASE("design: how the starting vehicle fills the slots") {
    const rigg::Fit fit = rigg::check_fit(rocket(), starting_vehicle());
    INFO(messages(fit));
    CHECK(fit.fits());
    CHECK(fit.notes.empty());
    // Each slot in the setup, and the drag again in the coast phase of each profile.
    REQUIRE(fit.slots.size() == rocket().slots.size() + 2);
    CHECK(fit.slots[0].slot == "cna");
    const auto coast = std::find_if(fit.slots.begin(), fit.slots.end(), [](const rigg::SlotFill& s) {
        return s.slot == "cd" && s.context == "profile nominal, phase coast";
    });
    REQUIRE(coast != fit.slots.end());
    CHECK(coast->table == "cd_power_off_example");
    CHECK(fit.slots[0].kind == rigg::SlotFill::Kind::table);
    CHECK(fit.slots[0].table == "cna_example");
    CHECK(fit.slots[0].file == "data/cna.csv");
    const auto area = std::find_if(fit.slots.begin(), fit.slots.end(),
                                   [](const rigg::SlotFill& s) { return s.slot == "reference_area"; });
    REQUIRE(area != fit.slots.end());
    CHECK(area->kind == rigg::SlotFill::Kind::number);
}

TEST_CASE("design: a vehicle that no longer fits says why") {
    SUBCASE("another model") {
        const rigg::Fit fit = rigg::check_fit(rocket(), changed("/setup/models/aerodynamics/type", "coefficients"));
        CHECK(has_problem(fit, "/setup/models/aerodynamics/type",
                          "the template's layout has \"axisymmetric\" here, not \"coefficients\""));
    }
    SUBCASE("a layout changed by hand") {
        const rigg::Fit fit = rigg::check_fit(rocket(), changed("/setup/models/aerodynamics/cn", "cna * aero.alpha_total"));
        CHECK(has_problem(fit, "/setup/models/aerodynamics/cn", "(the normal force reads the slot cna)"));
        CHECK(fit.problems.size() == 1);
    }
    SUBCASE("a table over other inputs") {
        const rigg::Fit fit = rigg::check_fit(rocket(), changed("/setup/variables/cna_example/inputs",
                                                                json::array({"aero.mach", "aero.alpha_total"})));
        CHECK(has_problem(fit, "/setup/variables/cna",
                          "the slot cna: the table cna_example is over aero.mach and aero.alpha_total, but the slot is over aero.mach"));
    }
    SUBCASE("a slot not filled") {
        rigg::jsonc::Document doc(rocket().files.at("vehicle.jsonc"));
        doc.remove("/setup/variables/cd");
        const rigg::Fit fit = rigg::check_fit(rocket(), doc.value());
        CHECK(has_problem(fit, "/setup/variables/cd", "the slot cd (drag coefficient) is not filled"));
    }
    SUBCASE("a single value given a table") {
        const rigg::Fit fit = rigg::check_fit(rocket(), changed("/setup/vehicle/reference_area", "cd_example"));
        CHECK(has_problem(fit, "/setup/vehicle/reference_area", "the slot reference_area: takes a single value, not a table"));
    }
    SUBCASE("other parts than the mass slots") {
        const rigg::Fit fit = rigg::check_fit(rocket(), changed("/setup/vehicle/parts/grain", json::parse(
            R"({ "mass": 3, "center_of_mass": [-1.5, 0, 0], "inertia": [0, 0, 0] })")));
        CHECK(has_problem(fit, "/setup/vehicle/parts", "(the rocket's mass properties are the slots mass, xcg, ixx and iyy)"));
    }
    SUBCASE("a motor without jet damping") {
        rigg::jsonc::Document doc(rocket().files.at("vehicle.jsonc"));
        doc.remove("/setup/models/motor/position");
        const rigg::Fit fit = rigg::check_fit(rocket(), doc.value());
        CHECK(has_problem(fit, "/setup/models/motor/position", "is missing"));
    }
    SUBCASE("a mode that changes the layout") {
        const rigg::Fit fit = rigg::check_fit(rocket(), changed("/modes/parachute/models/aerodynamics/cn", 0));
        CHECK(has_problem(fit, "/modes/parachute/models/aerodynamics/cn", "the template's layout has"));
    }
    SUBCASE("a phase that removes a slot") {
        const rigg::Fit fit = rigg::check_fit(rocket(), changed("/profiles/nominal/phases/2/variables/cd", nullptr));
        CHECK(has_problem(fit, "/profiles/nominal/phases/2/variables/cd", "but not remove it"));
    }
}

TEST_CASE("design: phases and modes may fill slots with other tables") {
    rigg::jsonc::Document doc(rocket().files.at("vehicle.jsonc"));
    doc.set("/setup/variables/cd_coast", json::parse(R"({ "table": "data/cd_coast.csv", "inputs": ["aero.mach"] })"));
    doc.set("/profiles/nominal/phases/1/variables/cd", "cd_coast");  // boost
    doc.set("/modes/parachute/variables/cmq", -10);
    doc.set("/profiles/ballistic/phases/1/variables/clp",
            json::parse(R"({ "table": { "axes": [[0, 2]], "values": [-5, -4] }, "inputs": ["aero.mach"] })"));
    doc.set("/setup/variables/cld", "2.5 * cld_example");
    const rigg::Fit fit = rigg::check_fit(rocket(), doc.value());
    INFO(messages(fit));
    CHECK(fit.fits());

    const auto find = [&](const std::string& slot, const std::string& context) {
        return std::find_if(fit.slots.begin(), fit.slots.end(),
                            [&](const rigg::SlotFill& s) { return s.slot == slot && s.context == context; });
    };
    const auto coast = find("cd", "profile nominal, phase boost");
    REQUIRE(coast != fit.slots.end());
    CHECK(coast->kind == rigg::SlotFill::Kind::table);
    CHECK(coast->table == "cd_coast");
    REQUIRE(find("cmq", "mode parachute") != fit.slots.end());
    CHECK(find("cmq", "mode parachute")->kind == rigg::SlotFill::Kind::number);
    REQUIRE(find("clp", "profile ballistic, phase boost") != fit.slots.end());
    CHECK(find("clp", "profile ballistic, phase boost")->kind == rigg::SlotFill::Kind::inline_table);
    CHECK(find("cld", "")->kind == rigg::SlotFill::Kind::expression);
    REQUIRE(fit.notes.size() == 1);
    CHECK(fit.notes[0].message == "the slot cld is the expression \"2.5 * cld_example\"; Rigg does not check what it depends on");
}

TEST_CASE("design: the extension") {
    std::vector<rigg::Problem> problems;
    CHECK_FALSE(rigg::read_extension(json::object(), problems).has_value());

    const auto read = [&](const json& e) {
        problems.clear();
        json file = json::object();
        file["extensions"]["flukt.rigg"] = e;
        return rigg::read_extension(file, problems);
    };
    const auto good = read(json::parse(R"({ "template": "rocket.passive_axisymmetric", "version": 1 })"));
    REQUIRE(good.has_value());
    CHECK(good->template_name == "rocket.passive_axisymmetric");
    CHECK(problems.empty());

    (void)read(json::parse(R"({ "template": "rocket.passive_axisymmetric", "versoin": 1 })"));
    REQUIRE(problems.size() == 2);
    CHECK(problems[0].where() == "extensions.flukt.rigg.versoin");
    CHECK(problems[0].message == "Rigg does not know this key; did you mean \"version\"?");
    CHECK(problems[1].at == "/extensions/flukt.rigg/version");

    (void)read("rocket");
    CHECK(problems.size() == 1);
}

TEST_CASE("design: checking files") {
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    rigg::MemoryFiles files;
    (void)rigg::create(rocket(), "r", files);
    const std::string original = *files.read("r/vehicle.jsonc");
    const auto edit = [&](const std::string& pointer, const json& value) {
        rigg::jsonc::Document doc(original, "r/vehicle.jsonc");
        doc.set(pointer, value);
        files.write("r/vehicle.jsonc", doc.text());
    };

    SUBCASE("a template Rigg does not know") {
        edit("/extensions/flukt.rigg/template", "rocket.pasive_axisymmetric");
        const json r = rigg::check("r/scenarios/launch.jsonc", catalogue, files, {.flukt = false});
        CHECK(r["passed"] == false);
        CHECK(r["fits"] == false);
        CHECK(r["problems"][0]["message"].get<std::string>().find("did you mean \"rocket.passive_axisymmetric\"") !=
              std::string::npos);
        CHECK_FALSE(r.contains("flukt"));
    }
    SUBCASE("a newer version of the template") {
        edit("/extensions/flukt.rigg/version", 3);
        const json r = rigg::check("r/vehicle.jsonc", catalogue, files, {.flukt = false});
        CHECK(r["problems"][0]["where"] == "extensions.flukt.rigg.version");
        CHECK(r["problems"][0]["message"].get<std::string>().find("update Rigg") != std::string::npos);
    }
    SUBCASE("a vehicle Flukt rejects") {
        // A vehicle file alone cannot be set up without a world to fly in, so Flukt finds a
        // broken expression in it through a scenario: for a vehicle file, the template's own.
        edit("/setup/models/aerodynamics/clp", "clp +");
        const json r = rigg::check("r/vehicle.jsonc", catalogue, files);
        CHECK(r["passed"] == false);
        CHECK(r["fits"] == false);
        CHECK(r["flukt"]["passed"] == false);
        CHECK(r["flukt"]["scenarios"][0]["name"] == "launch");
        CHECK(r["flukt"]["scenarios"][0]["where"].get<std::string>().find("aerodynamics.clp") != std::string::npos);
        const json s = rigg::check("r/scenarios/launch.jsonc", catalogue, files);
        CHECK(s["passed"] == false);
        CHECK(s["flukt"]["passed"] == false);
        CHECK(s["flukt"]["where"].get<std::string>().find("aerodynamics.clp") != std::string::npos);
    }
    SUBCASE("a file without the extension") {
        rigg::jsonc::Document doc(original, "r/vehicle.jsonc");
        doc.remove("/extensions");
        files.write("r/vehicle.jsonc", doc.text());
        const json r = rigg::check("r/scenarios/launch.jsonc", catalogue, files);
        CHECK(r["passed"] == true);
        CHECK(r["template"].is_null());
        CHECK_FALSE(r.contains("fits"));
        CHECK(r["fitting_templates"] == json::array({"rocket.passive_axisymmetric"}));
    }
    SUBCASE("a missing vehicle file") {
        files.write("r/other.jsonc", R"({ "format_version": 1, "vehicle": "nowhere.jsonc" })");
        const json r = rigg::check("r/other.jsonc", catalogue, files);
        CHECK(r["passed"] == false);
        CHECK(r["problems"][0]["message"] == "cannot read the vehicle file 'r/nowhere.jsonc'");
    }
    SUBCASE("files that cannot be opened") {
        CHECK_THROWS_WITH_AS((void)rigg::check("r/none.jsonc", catalogue, files), "cannot read the file 'r/none.jsonc'",
                             rigg::Error);
        files.write("r/bad.jsonc", "{ \"a\": }");
        CHECK_THROWS_WITH_AS((void)rigg::check("r/bad.jsonc", catalogue, files),
                             "r/bad.jsonc:1:8: expected a value: an object, an array, a string, a number, true, false or null",
                             rigg::Error);
        files.write("r/group.jsonc", R"({ "format_version": 1, "kind": "group" })");
        CHECK_THROWS_AS((void)rigg::check("r/group.jsonc", catalogue, files), rigg::Error);
    }
}

TEST_CASE("design: updating a file made with an older version of its template") {
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    rigg::MemoryFiles files;
    (void)rigg::create(rocket(), "r", files);
    // The file as version 1 wrote it: version 2's changes undone.
    rigg::jsonc::Document doc(*files.read("r/vehicle.jsonc"), "r/vehicle.jsonc");
    doc.set("/setup/models/aerodynamics/cn", "cn_factor * cna * sin(aero.alpha_total)");
    for (const char* p : {"/setup/variables/cnq", "/setup/variables/cnq_estimate", "/setup/variables/rate_force_scale",
                          "/setup/models/rate_force"}) {
        doc.remove(p);
    }
    doc.set("/extensions/flukt.rigg/version", 1);
    const std::string version1 = doc.text();
    files.write("r/vehicle.jsonc", version1);
    const auto update_error = [&] {
        try {
            (void)rigg::update("r/vehicle.jsonc", catalogue, files);
        } catch (const rigg::Error& e) {
            return std::string(e.what());
        }
        return std::string();
    };

    SUBCASE("rigg check says to update it, and rigg update does") {
        const json before = rigg::check("r/vehicle.jsonc", catalogue, files, {.flukt = false});
        INFO(before.dump(2));
        CHECK(before["passed"] == false);
        REQUIRE(before["problems"].size() == 1);
        CHECK(before["problems"][0]["message"].get<std::string>().find(
                  "made with version 1 of the template, which is now at version 2: rigg update r/vehicle.jsonc updates it.") == 0);
        CHECK(before["slots"].size() == rocket().slots.size() + 2);

        const rigg::UpdateResult r = rigg::update("r/vehicle.jsonc", catalogue, files);
        CHECK(r.from == 1);
        CHECK(r.to == 2);
        CHECK(r.changes == std::vector<std::string>{r.changes[0], "changed setup.models.aerodynamics.cn",
                                                    "added setup.variables.cnq", "added setup.variables.cnq_estimate",
                                                    "added setup.variables.rate_force_scale", "added setup.models.rate_force"});
        const json after = rigg::check("r/vehicle.jsonc", catalogue, files, {.run = true});
        INFO(after.dump(2));
        CHECK(after["passed"] == true);
        CHECK(after["notes"].empty());
        // Only the places the update names change: comments elsewhere stay.
        const std::string text = *files.read("r/vehicle.jsonc");
        CHECK(text.find("// The template's slots: each names the table that fills it.") != std::string::npos);
        CHECK(text.find("// The template's slot cnq (since version 2)") != std::string::npos);
        CHECK(update_error().find("its latest: there is nothing to update") != std::string::npos);
    }
    SUBCASE("a file changed where an update needs it is left as it was") {
        rigg::jsonc::Document changed_doc(version1, "r/vehicle.jsonc");
        changed_doc.set("/setup/variables/cnq_estimate", 40);
        files.write("r/vehicle.jsonc", changed_doc.text());
        CHECK(update_error().find("setup.variables.cnq_estimate is in the file already, as 40") != std::string::npos);
        CHECK(*files.read("r/vehicle.jsonc") == changed_doc.text());

        changed_doc = rigg::jsonc::Document(version1, "r/vehicle.jsonc");
        changed_doc.set("/setup/models/aerodynamics/cn", "cna * sin(aero.alpha_total)");
        files.write("r/vehicle.jsonc", changed_doc.text());
        CHECK(update_error().find("setup.models.aerodynamics.cn has been changed to") != std::string::npos);
        const json report = rigg::check("r/vehicle.jsonc", catalogue, files, {.flukt = false});
        CHECK(report["problems"][0]["message"].get<std::string>().find("and rigg update cannot update it") != std::string::npos);
    }
}

TEST_CASE("design: Flukt's example rocket, written by hand") {
    rigg::DiskFiles files;
    const std::string path = RIGG_FLUKT_SOURCE_DIR "/examples/vehicles/example_rocket/vehicle.jsonc";
    const json r = rigg::check(path, rigg::Catalogue::built_in(), files, {.run = true});
    INFO(r.dump(2));
    CHECK(r["passed"] == true);
    CHECK(r["flukt"]["checks"].size() == 1);
    CHECK(r["flukt"]["checks"][0]["passed"] == true);
    CHECK(r["fitting_templates"] == json::array());
}

TEST_CASE("design: new designs") {
    rigg::MemoryFiles files;
    const auto written = rigg::create(rocket(), "a/b", files, {.name = "Test rocket"});
    CHECK(std::find(written.begin(), written.end(), "a/b/data/thrust.csv") != written.end());
    const rigg::jsonc::Document doc(*files.read("a/b/vehicle.jsonc"));
    CHECK(doc.get("/name") == json("Test rocket"));
    CHECK(doc.get("/extensions/flukt.rigg/version") == json(2));
    CHECK(doc.text().find("// The template's slots: each names the table that fills it.") != std::string::npos);

    try {
        (void)rigg::create(rocket(), "a/b", files);
        FAIL("expected an error");
    } catch (const rigg::Error& e) {
        CHECK(std::string(e.what()).find("these files are there already:\n  a/b/data/cd.csv") == 0);
        CHECK(std::string(e.what()).find("--overwrite") != std::string::npos);
    }
    CHECK_NOTHROW((void)rigg::create(rocket(), "a/b", files, {.name = {}, .overwrite = true}));
    CHECK(rigg::jsonc::Document(*files.read("a/b/vehicle.jsonc")).get("/name") == json("New rocket"));
}

TEST_CASE("design: adopting a file written by hand") {
    rigg::MemoryFiles files;
    (void)rigg::create(rocket(), "r", files);
    rigg::jsonc::Document doc(*files.read("r/vehicle.jsonc"), "r/vehicle.jsonc");
    const json with_extension = doc.value();
    doc.remove("/extensions");
    const std::string by_hand = doc.text();
    files.write("r/vehicle.jsonc", by_hand);

    rigg::adopt("r/vehicle.jsonc", rocket(), files);
    const std::string adopted = *files.read("r/vehicle.jsonc");
    CHECK(rigg::jsonc::Document(adopted).value() == with_extension);
    // Only the extension was added: the text before it is the same.
    const std::size_t before_end = by_hand.rfind("\"default_profile\": \"nominal\"");
    CHECK(adopted.compare(0, before_end, by_hand, 0, before_end) == 0);

    CHECK_THROWS_WITH_AS(rigg::adopt("r/vehicle.jsonc", rocket(), files),
                         "r/vehicle.jsonc is made from the template rocket.passive_axisymmetric already", rigg::Error);
    CHECK_THROWS_WITH_AS(rigg::adopt("r/scenarios/launch.jsonc", rocket(), files),
                         "r/scenarios/launch.jsonc is a scenario: adopt the vehicle file it flies instead", rigg::Error);

    rigg::jsonc::Document other(by_hand, "r/other.jsonc");
    other.set("/setup/models/aerodynamics/type", "coefficients");
    files.write("r/other.jsonc", other.text());
    try {
        rigg::adopt("r/other.jsonc", rocket(), files);
        FAIL("expected an error");
    } catch (const rigg::Error& e) {
        CHECK(std::string(e.what()) ==
              "r/other.jsonc does not fit the template rocket.passive_axisymmetric:\n"
              "  setup.models.aerodynamics.type: the template's layout has \"axisymmetric\" here, not \"coefficients\"");
    }
    CHECK(*files.read("r/other.jsonc") == other.text());
}
