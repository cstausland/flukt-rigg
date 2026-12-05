// Reading templates and the catalogue of them.

#include <rigg/error.hpp>
#include <rigg/files.hpp>
#include <rigg/templates.hpp>

#include <doctest/doctest.h>

#include <map>
#include <string>

namespace {

std::string error_of(const std::map<std::string, std::string>& files) {
    try {
        (void)rigg::read_template(files, "my_templates/x.y");
    } catch (const rigg::Error& e) {
        return e.what();
    }
    return {};
}

const std::string vehicle = R"({ "format_version": 1, "kind": "vehicle", "name": "x" })";

std::map<std::string, std::string> minimal(const std::string& extra = "", const std::string& slots = R"("a": { "title": "A" })") {
    return {{"template.jsonc", R"({ "format_version": 1, "kind": "rigg.template", "name": "x.y", "version": 1,
                                    "title": "X", "vehicle": "vehicle.jsonc", "slots": { )" + slots + " }" + extra + " }"},
            {"vehicle.jsonc", vehicle}};
}

} // namespace

TEST_CASE("templates: the built-in ones") {
    const rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    const rigg::Template& t = catalogue.get("rocket.passive_axisymmetric");
    CHECK(t.version == 2);
    CHECK(t.origin == "built in");
    CHECK(t.vehicle == "vehicle.jsonc");
    REQUIRE(t.scenarios.size() == 1);
    CHECK(t.scenarios[0].file == "scenarios/launch.jsonc");
    CHECK(t.files.count("data/cna.csv") == 1);
    CHECK(t.files.count("template.jsonc") == 0);
    const rigg::Slot* cna = t.find_slot("cna");
    REQUIRE(cna != nullptr);
    CHECK(cna->at == "/setup/variables/cna");
    CHECK(cna->unit == "1/rad");
    CHECK(cna->inputs == std::vector<std::string>{"aero.mach"});
    CHECK(t.find_slot("reference_area")->at == "/setup/vehicle/reference_area");
    CHECK(t.find_slot("reference_area")->inputs.empty());
    CHECK_FALSE(t.rules.empty());

    const rigg::json d = t.describe();
    CHECK(d["slots"].size() == t.slots.size());
    CHECK(d["rules"][0]["kind"] == "equals");

    try {
        (void)catalogue.get("rocket.passive_axisymetric");
        FAIL("expected an error");
    } catch (const rigg::Error& e) {
        CHECK(std::string(e.what()).find("did you mean \"rocket.passive_axisymmetric\"") != std::string::npos);
    }
}

TEST_CASE("templates: mistakes are named with their place") {
    CHECK(error_of({{"vehicle.jsonc", vehicle}}) == "my_templates/x.y: there is no template.jsonc");
    CHECK(rigg::read_template(minimal(), "o").slots[0].at == "/setup/variables/a");
    CHECK(error_of(minimal(R"(, "titel": "x")")).find("my_templates/x.y/template.jsonc:") == 0);
    CHECK(error_of(minimal(R"(, "titel": "x")")).find("unknown key 'titel'.") != std::string::npos);
    CHECK(error_of(minimal(R"(, "titel": "x")")).find("'title'") != std::string::npos);
    CHECK(error_of(minimal("", R"("a": { "title": "A", "inputs": "aero.mach" })")).find("slots.a.inputs") != std::string::npos);
    CHECK(error_of(minimal("", R"("A": { "title": "A" })")).find("slots.A: a slot's name is lower case") != std::string::npos);
    CHECK(error_of(minimal("", R"("a": { "title": "A", "at": "setup" })")).find("slots.a.at") != std::string::npos);
    CHECK(error_of(minimal("", "")).find("slots: expected an object") != std::string::npos);
    CHECK(error_of(minimal(R"(, "rules": [{ "at": "/kind", "equals": "vehicle", "exists": true }])"))
              .find("rules[0]: a rule gives exactly one of") != std::string::npos);
    CHECK(error_of(minimal(R"(, "rules": [{ "at": "/kind", "type": "text" }])")).find("rules[0].type") != std::string::npos);
    CHECK(error_of(minimal(R"(, "scenarios": { "s": { "file": "s.jsonc" } })"))
              .find("scenarios.s.file: the file 's.jsonc' is not in the template's folder") != std::string::npos);

    CHECK(error_of(minimal(R"(, "updates": [{ "to": 3, "description": "x", "edits": [] }])"))
              .find("updates[0].to: expected the version it updates to, 2") != std::string::npos);
    CHECK(error_of(minimal(R"(, "updates": [{ "to": 2, "description": "x", "edits": [] }])"))
              .find("updates: the updates must reach the template's version, 1") != std::string::npos);
    CHECK(error_of(minimal(R"(, "updates": [{ "to": 2, "description": "x", "edits": [{ "at": "/a", "set": 1, "replace": 2 }] }])"))
              .find("updates[0].edits[0]: an edit gives") != std::string::npos);

    auto bad_name = minimal();
    bad_name["template.jsonc"].replace(bad_name["template.jsonc"].find("\"x.y\""), 5, "\"Rocket\"");
    CHECK(error_of(bad_name).find("name: a template's name") != std::string::npos);

    auto no_vehicle = minimal();
    no_vehicle.erase("vehicle.jsonc");
    CHECK(error_of(no_vehicle).find("vehicle: the starting vehicle file 'vehicle.jsonc' is not in the template's folder") !=
          std::string::npos);

    auto not_jsonc = minimal();
    not_jsonc["template.jsonc"] = "{ \"a\": 1, }";
    CHECK(error_of(not_jsonc) == "my_templates/x.y/template.jsonc:1:11: a comma after the last member: remove it");
}

TEST_CASE("templates: folders of the user's own") {
    rigg::MemoryFiles files;
    for (const auto& [path, content] : minimal()) {
        files.write("mine/x.y/" + path, content);
    }
    files.write("mine/README.md", "Not a template");
    files.write("mine/notes/a.txt", "Not a template either");

    rigg::Catalogue catalogue = rigg::Catalogue::built_in();
    catalogue.add_folder("mine", files);
    REQUIRE(catalogue.find("x.y") != nullptr);
    CHECK(catalogue.find("x.y")->origin == "mine/x.y");
    CHECK(catalogue.templates().size() == rigg::Catalogue::built_in().templates().size() + 1);
    CHECK_THROWS_WITH_AS(catalogue.add_folder("mine", files),
                         "two templates are named \"x.y\": mine/x.y and mine/x.y", rigg::Error);

    rigg::MemoryFiles misnamed;
    for (const auto& [path, content] : minimal()) {
        misnamed.write("other/z.z/" + path, content);
    }
    rigg::Catalogue c;
    CHECK_THROWS_WITH_AS(c.add_folder("other", misnamed),
                         "other/z.z/template.jsonc: name: the template's folder must have its name, \"x.y\"", rigg::Error);
}
