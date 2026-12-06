// What Rigg gained for the template aircraft.propeller (docs/templates.md): files a template
// includes from beside its folder, the inputs of its sums' terms, and lists of members, which
// rigg add and rigg remove add to and take out of a design.

#include <rigg/rigg.hpp>

#include <doctest/doctest.h>

#include <functional>
#include <map>
#include <string>

using rigg::json;

namespace {

// A template of legs: a shared file it includes, and a list of legs of two kinds, a foot (the
// default, with a brake to choose) and a peg.
const std::string shared = R"(// Shared by templates of legged things.
{
  "format_version": 1,
  "kind": "rigg.include",
  "description": "A legged thing",
  "slots": {
    "mass": { "title": "Mass", "unit": "kg", "at": "/setup/vehicle/mass" },
    "c_x": { "title": "Force coefficient", "terms": "force" }
  },
  "factors": { "tilt": { "title": "Tilt", "unit": "rad" } },
  "rules": [{ "at": "/kind", "equals": "vehicle" }]
})";

const std::string legs = R"({
  "format_version": 1,
  "kind": "rigg.template",
  "name": "x.legs",
  "version": 1,
  "title": "Legs",
  "vehicle": "vehicle.jsonc",
  "include": ["../shared/legged.jsonc"],
  "term_inputs": ["aero.alpha", "aero.mach"],
  "slots": { "span": { "title": "Span", "unit": "m" } },
  "lists": {
    "legs": {
      "member": "leg", "title": "Legs", "description": "What it stands on",
      "at": "/setup/models", "where": { "type": "landing_gear" }, "kind_key": "kind", "default_kind": "foot",
      "slots": { "length": { "title": "Length", "unit": "m" } },
      "rules": [{ "at": "/setup/models/{name}/position", "equals": [0, 0, "{name}_length"] }],
      "kinds": {
        "foot": {
          "title": "A foot that grips",
          "slots": { "grip": { "title": "Grip" } },
          "rules": [{ "at": "/setup/models/{name}/friction", "equals": "{name}_grip" },
                    { "at": "/setup/models/{name}/brake", "one_of": [0, "brake_left"] }],
          "add": { "/setup/models/{name}": { "type": "landing_gear", "position": [0, 0, "{name}_length"],
                                             "friction": "{name}_grip", "brake": 0 },
                   "/setup/variables/{name}_length": 1.0,
                   "/setup/variables/{name}_grip": 0.5 },
          "options": { "brake": { "title": "Its brake", "default": "none",
                                  "choices": { "none": {}, "left": { "/setup/models/{name}/brake": "brake_left" } } } }
        },
        "peg": {
          "title": "A peg",
          "add": { "/setup/models/{name}": { "type": "landing_gear", "kind": "peg", "position": [0, 0, "{name}_length"] },
                   "/setup/variables/{name}_length": 2.0 }
        }
      }
    }
  }
})";

const std::string vehicle = R"({
  "format_version": 1,
  "kind": "vehicle",
  "name": "x",
  "setup": {
    "vehicle": { "mass": 10 },
    "variables": {
      "span": 2.0,
      "c_x": "cx_basic",
      "cx_basic": 0.02,
      // The left leg's slots
      "left_length": 1.0,
      "left_grip": 0.5
    },
    "models": {
      "gravity": { "type": "uniform" },
      "left": { "type": "landing_gear", "position": [0, 0, "left_length"], "friction": "left_grip", "brake": 0 }
    }
  },
  "extensions": { "flukt.rigg": { "template": "x.legs", "version": 1 } }
}
)";

/// The files of the template and a design of it at "d/vehicle.jsonc".
rigg::MemoryFiles files_with(const std::string& template_text = legs, const std::string& vehicle_text = vehicle) {
    rigg::MemoryFiles files;
    files.write("mine/shared/legged.jsonc", shared);
    files.write("mine/x.legs/template.jsonc", template_text);
    files.write("mine/x.legs/vehicle.jsonc", vehicle_text);
    files.write("d/vehicle.jsonc", vehicle_text);
    return files;
}

rigg::Catalogue catalogue_of(const rigg::MemoryFiles& files) {
    rigg::Catalogue c;
    c.add_folder("mine", files);
    return c;
}

std::string error_of(const std::function<void()>& f) {
    try {
        f();
    } catch (const rigg::Error& e) {
        return e.what();
    }
    return {};
}

json design(const rigg::MemoryFiles& files) {
    return rigg::jsonc::Document(*files.read("d/vehicle.jsonc")).value();
}

/// The template's text with `from` replaced by `to`.
std::string legs_with(const std::string& from, const std::string& to) {
    std::string text = legs;
    const std::size_t at = text.find(from);
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
}

} // namespace

TEST_CASE("lists: a template includes a shared file and gives its sums' inputs") {
    const rigg::MemoryFiles files = files_with();
    const rigg::Catalogue c = catalogue_of(files);
    // The shared folder has no template.jsonc, so it is no template.
    REQUIRE(c.templates().size() == 1);
    const rigg::Template& t = c.get("x.legs");
    CHECK(t.includes == std::vector<std::string>{"../shared/legged.jsonc"});
    // The included slots come first.
    REQUIRE(t.slots.size() == 3);
    CHECK(t.slots[0].name == "mass");
    CHECK(t.slots[2].name == "span");
    CHECK(t.find_slot("c_x")->inputs == std::vector<std::string>{"aero.alpha", "aero.mach"});
    CHECK(t.find_slot("c_x")->any_inputs);
    CHECK(t.find_factor("tilt") != nullptr);
    CHECK(t.rules.size() == 1);
    const json d = t.describe();
    CHECK(d["includes"][0] == "../shared/legged.jsonc");
    CHECK(d["term_inputs"].size() == 2);

    // Mistakes in the included file are named with its place.
    rigg::MemoryFiles bad = files_with();
    bad.write("mine/shared/legged.jsonc", R"({ "format_version": 1, "kind": "rigg.include", "slots": { "span": { "title": "S" } } })");
    CHECK(error_of([&] { (void)catalogue_of(bad); }).find("span") != std::string::npos);
    rigg::MemoryFiles missing = files_with(legs_with("legged.jsonc", "legless.jsonc"));
    CHECK(error_of([&] { (void)catalogue_of(missing); }).find("legless.jsonc") != std::string::npos);
    rigg::MemoryFiles wrong_kind = files_with();
    wrong_kind.write("mine/shared/legged.jsonc", R"({ "format_version": 1, "kind": "rigg.template" })");
    CHECK_FALSE(error_of([&] { (void)catalogue_of(wrong_kind); }).empty());
}

TEST_CASE("lists: the template's lists and a design's members") {
    rigg::MemoryFiles files = files_with();
    const rigg::Catalogue c = catalogue_of(files);
    const rigg::Template& t = c.get("x.legs");
    REQUIRE(t.lists.size() == 1);
    const rigg::TemplateList& l = t.lists[0];
    CHECK(t.find_list("leg") == &l);
    CHECK(t.find_list("legs") == &l);
    CHECK(t.find_list("arm") == nullptr);
    CHECK(l.slots[0].at == "/setup/variables/{name}_length");
    REQUIRE(l.find_kind("foot") != nullptr);
    CHECK(l.find_kind("foot")->options[0].choices.size() == 2);
    CHECK(l.find_kind("hoof") == nullptr);

    std::vector<std::pair<std::string, std::string>> problems;
    const rigg::Template expanded = t.with_members(design(files), problems);
    CHECK(problems.empty());
    REQUIRE(expanded.members.size() == 1);
    CHECK(expanded.members[0].name == "left");
    CHECK(expanded.members[0].kind == "foot");
    REQUIRE(expanded.find_slot("left_grip") != nullptr);
    CHECK(expanded.find_slot("left_length")->at == "/setup/variables/left_length");
    CHECK(expanded.rules.size() == t.rules.size() + 3);

    const json r = rigg::check("d/vehicle.jsonc", c, files, {.flukt = false});
    INFO(r.dump(2));
    CHECK(r["fits"] == true);
    CHECK(r["members"][0]["name"] == "left");

    // A member of a kind the list does not have, and a member whose slots another slot has.
    std::string hoof = vehicle;
    hoof.replace(hoof.find("\"brake\": 0 }"), 12, "\"brake\": 0, \"kind\": \"hoof\" }");
    rigg::MemoryFiles hoofed = files_with(legs, hoof);
    const json h = rigg::check("d/vehicle.jsonc", c, hoofed, {.flukt = false});
    CHECK(h["fits"] == false);
    CHECK(h.dump().find("hoof") != std::string::npos);
    const std::string clash = legs_with(R"("span": { "title": "Span", "unit": "m" })", R"("left_grip": { "title": "Grip" })");
    rigg::MemoryFiles clashing = files_with(clash);
    const rigg::Catalogue cc = catalogue_of(clashing);
    problems.clear();
    CHECK(cc.get("x.legs").with_members(design(clashing), problems).members.empty());
    REQUIRE(problems.size() == 1);
    CHECK(problems[0].second.find("left_grip") != std::string::npos);
    CHECK(rigg::check("d/vehicle.jsonc", cc, clashing, {.flukt = false})["fits"] == false);
}

TEST_CASE("lists: adding and removing members") {
    rigg::MemoryFiles files = files_with();
    const rigg::Catalogue c = catalogue_of(files);
    const std::string before = *files.read("d/vehicle.jsonc");

    const rigg::MemberResult r = rigg::add_member("d/vehicle.jsonc", "leg", "right", c, files,
                                                  rigg::AddOptions::from_json({{"choices", {{"brake", "left"}}}}));
    CHECK(r.kind == "foot");
    CHECK(r.slots == std::vector<std::string>{"right_length", "right_grip"});
    CHECK(r.places.front() == "/setup/models/right");
    json v = design(files);
    CHECK(v["setup"]["models"]["right"]["brake"] == "brake_left");
    CHECK(v["setup"]["variables"]["right_grip"] == 0.5);
    const std::string text = *files.read("d/vehicle.jsonc");
    CHECK(text.find("// right, a foot that grips (rigg add leg)") != std::string::npos);
    CHECK(text.find("// The leg right's slots") != std::string::npos);
    CHECK(rigg::check("d/vehicle.jsonc", c, files, {.flukt = false})["fits"] == true);

    const rigg::MemberResult p = rigg::add_member("d/vehicle.jsonc", "legs", "tail", c, files,
                                                  rigg::AddOptions::from_json({{"kind", "peg"}}));
    CHECK(p.kind == "peg");
    CHECK(p.slots == std::vector<std::string>{"tail_length"});
    CHECK(design(files)["setup"]["models"]["tail"]["kind"] == "peg");

    // What it refuses, leaving the file as it was.
    const std::string now = *files.read("d/vehicle.jsonc");
    CHECK(error_of([&] { (void)rigg::add_member("d/vehicle.jsonc", "leg", "right", c, files); })
              .find("has a leg called right already") != std::string::npos);
    CHECK(error_of([&] { (void)rigg::add_member("d/vehicle.jsonc", "arm", "a", c, files); })
              .find("has no list of arms") != std::string::npos);
    CHECK(error_of([&] {
              (void)rigg::add_member("d/vehicle.jsonc", "leg", "b", c, files, rigg::AddOptions::from_json({{"kind", "hoof"}}));
          }).find("hoof") != std::string::npos);
    CHECK(error_of([&] {
              (void)rigg::add_member("d/vehicle.jsonc", "leg", "b", c, files,
                                     rigg::AddOptions::from_json({{"choices", {{"brake", "both"}}}}));
          }).find("has no choice \"both\"; its choices are none and left") != std::string::npos);
    CHECK(error_of([&] {
              (void)rigg::add_member("d/vehicle.jsonc", "leg", "b", c, files,
                                     rigg::AddOptions::from_json({{"kind", "peg"}, {"choices", {{"brake", "left"}}}}));
          }).find("a peg has no option \"brake\"") != std::string::npos);
    CHECK_FALSE(error_of([&] { (void)rigg::add_member("d/vehicle.jsonc", "leg", "Right", c, files); }).empty());
    CHECK_FALSE(error_of([&] { (void)rigg::AddOptions::from_json({{"colour", "red"}}); }).empty());
    CHECK(*files.read("d/vehicle.jsonc") == now);

    // Taking them out again gives back the file as it was, the comments adding wrote too.
    const rigg::MemberResult out = rigg::remove_member("d/vehicle.jsonc", "leg", "right", c, files);
    CHECK(out.kind == "foot");
    CHECK(out.places.size() == 3);
    (void)rigg::remove_member("d/vehicle.jsonc", "leg", "tail", c, files);
    CHECK(*files.read("d/vehicle.jsonc") == before);
    CHECK(error_of([&] { (void)rigg::remove_member("d/vehicle.jsonc", "leg", "tail", c, files); })
              .find("has no leg called tail; its legs are left") != std::string::npos);

    // A comment of the user's own above a member stays.
    (void)rigg::remove_member("d/vehicle.jsonc", "leg", "left", c, files);
    const std::string bare = *files.read("d/vehicle.jsonc");
    CHECK(bare.find("// The left leg's slots") != std::string::npos);
    CHECK(bare.find("left_grip") == std::string::npos);
    CHECK(design(files)["setup"]["models"].size() == 1);
}
