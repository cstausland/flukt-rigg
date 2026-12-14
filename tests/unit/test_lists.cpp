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

TEST_CASE("lists: members found by a key, with places in several objects and phases in the profiles") {
    // rocket.guided's stages: each is found by its engine, "<name>_engine", and has parts, models,
    // slots and four phases in each of two profiles, before the phase orbit.
    rigg::MemoryFiles files;
    const rigg::Catalogue c = rigg::Catalogue::built_in();
    (void)rigg::create(c.get("rocket.guided"), "d", files, {.name = "A launcher", .overwrite = false});
    const std::string before = *files.read("d/vehicle.jsonc");
    const rigg::TemplateList& stages = *c.get("rocket.guided").find_list("stage");
    CHECK(stages.key_of("first") == "first_engine");
    CHECK(stages.name_of("first_engine") == "first");
    CHECK_FALSE(stages.name_of("first_gimbal_pitch").has_value());
    CHECK(stages.kinds.front().phase_names("third") ==
          std::vector<std::string>{"third_ignition", "third_burn", "third_coast", "third_separation"});

    const rigg::MemberResult r = rigg::add_member("d/vehicle.jsonc", "stage", "third", c, files);
    CHECK(r.places.front() == "/setup/models/third_engine");
    CHECK(r.places.size() == 5 + 26 + 8);
    json v = design(files);
    CHECK(v["setup"]["models"]["third_engine"]["active"] == false);
    CHECK(v["setup"]["vehicle"]["parts"]["third_propellant"]["mass"]["rate"] == "-third_engine.mass_flow");
    for (const char* profile : {"ascent", "ascent_3dof"}) {
        std::vector<std::string> phases;
        for (const json& p : v["profiles"][profile]["phases"]) {
            phases.push_back(p["name"]);
        }
        INFO(profile);
        REQUIRE(phases.size() == 15);
        CHECK(std::vector<std::string>(phases.end() - 5, phases.end()) ==
              std::vector<std::string>{"third_ignition", "third_burn", "third_coast", "third_separation", "orbit"});
    }
    const std::string text = *files.read("d/vehicle.jsonc");
    CHECK(text.find("// third, a stage with an engine on a gimbal (rigg add stage)") != std::string::npos);
    CHECK(text.find("// The stage third's parts") != std::string::npos);
    CHECK(text.find("// The stage third's slots") != std::string::npos);
    CHECK(text.find("// The stage third's phases") != text.rfind("// The stage third's phases"));
    const json fit = rigg::check("d/vehicle.jsonc", c, files, {.flukt = false});
    INFO(fit.dump(2));
    CHECK(fit["fits"] == true);
    CHECK(fit["members"].size() == 3);

    // A phase of the name it would add is in the way.
    const std::string with_third = *files.read("d/vehicle.jsonc");
    CHECK(error_of([&] { (void)rigg::add_member("d/vehicle.jsonc", "stage", "third", c, files); })
              .find("has a stage called third already") != std::string::npos);
    rigg::jsonc::Document doc(with_third);
    doc.set("/profiles/ascent/phases/0/name", "fourth_burn");
    files.write("d/vehicle.jsonc", doc.text());
    CHECK(error_of([&] { (void)rigg::add_member("d/vehicle.jsonc", "stage", "fourth", c, files); })
              .find("has a phase fourth_burn in the profile ascent already") != std::string::npos);
    files.write("d/vehicle.jsonc", with_third);

    // Taking it out gives back the file as it was, byte for byte.
    const rigg::MemberResult out = rigg::remove_member("d/vehicle.jsonc", "stage", "third", c, files);
    CHECK(out.places.size() == r.places.size());
    CHECK(*files.read("d/vehicle.jsonc") == before);

    // The starting launcher's upper stage comes out with its comments, and the file still fits.
    (void)rigg::remove_member("d/vehicle.jsonc", "stage", "second", c, files);
    const std::string one = *files.read("d/vehicle.jsonc");
    CHECK(one.find("second_") == std::string::npos);
    CHECK(one.find("The stage second's") == std::string::npos);
    CHECK(rigg::check("d/vehicle.jsonc", c, files, {.flukt = false})["fits"] == true);
}

TEST_CASE("lists: a list's key and phases are read with their mistakes named") {
    const auto mistake = [](const std::string& from, const std::string& to) {
        rigg::MemoryFiles files = files_with(legs_with(from, to));
        return error_of([&] { (void)catalogue_of(files); });
    };
    const std::string at = R"("at": "/setup/models", "where")";
    CHECK(mistake(at, R"("at": "/setup/models", "key": "leg", "where")").find("\"{name}\" once") != std::string::npos);
    CHECK(mistake(at, R"("at": "/setup/models", "key": "{name}_{name}", "where")").find("\"{name}\" once") != std::string::npos);
    CHECK(mistake(at, R"("at": "/setup/models", "key": "{name}-leg", "where")").find("\"{name}\" once") != std::string::npos);
    const std::string peg = R"("title": "A peg",)";
    CHECK(mistake(peg, R"("title": "A peg", "phases": { "profiles": [], "add": [] },)").find("profiles") != std::string::npos);
    CHECK(mistake(peg, R"("title": "A peg", "phases": { "profiles": ["walk"], "add": [{ "name": "step" }] },)")
              .find("\"{name}\" in it") != std::string::npos);
    CHECK(mistake(peg, R"("title": "A peg", "phases": { "profiles": ["walk"], "add": [{ "name": "{name}_a" }, { "name": "{name}_a" }] },)")
              .find("another of the phases has this name") != std::string::npos);
    CHECK(mistake(peg, R"("title": "A peg", "phases": { "profiles": ["walk"], "add": [], "after": "x" },)").find("after") !=
          std::string::npos);

    // With a key, the members are the entries whose keys have it.
    rigg::MemoryFiles keyed = files_with(legs_with(at, R"("at": "/setup/models", "key": "{name}", "where")"));
    CHECK(catalogue_of(keyed).get("x.legs").find_list("leg")->key_of("left") == "left");
}

TEST_CASE("lists: sums that each member adds a term to") {
    // The legs' reach: each leg adds twice its length, and rigg add and rigg remove keep it.
    const std::string summed = legs_with(R"("kinds": {)", R"("sums": { "reach": { "title": "Reach", "term": "2 * {name}_length" } },
      "kinds": {)");
    std::string with_reach = vehicle;
    with_reach.replace(with_reach.find("\"left_grip\": 0.5\n"), 17, "\"left_grip\": 0.5,\n      \"reach\": \"2 * left_length\"\n");
    rigg::MemoryFiles files = files_with(summed, with_reach);
    const rigg::Catalogue c = catalogue_of(files);
    const rigg::Template& t = c.get("x.legs");
    REQUIRE(t.lists[0].sums.size() == 1);
    const rigg::ListSum& reach = t.lists[0].sums[0];
    CHECK(reach.at == "/setup/variables/reach");
    CHECK(reach.value_for({}) == 0);
    CHECK(reach.value_for({"a", "b"}) == "2 * a_length + 2 * b_length");
    const json any_order = "2*b_length+ 2 * a_length";
    CHECK(reach.adds_up(&any_order, {"a", "b"}));
    const json missing_one = "2 * a_length";
    CHECK_FALSE(reach.adds_up(&missing_one, {"a", "b"}));
    const json zero = "0";
    CHECK(reach.adds_up(&zero, {}));
    CHECK_FALSE(reach.adds_up(nullptr, {}));
    CHECK(t.describe()["lists"][0]["sums"][0]["term"] == "2 * {name}_length");
    CHECK(rigg::check("d/vehicle.jsonc", c, files, {.flukt = false})["fits"] == true);

    const rigg::MemberResult r = rigg::add_member("d/vehicle.jsonc", "leg", "right", c, files);
    CHECK(r.places.back() == "/setup/variables/reach");
    CHECK(design(files)["setup"]["variables"]["reach"] == "2 * left_length + 2 * right_length");
    CHECK(rigg::check("d/vehicle.jsonc", c, files, {.flukt = false})["fits"] == true);
    (void)rigg::remove_member("d/vehicle.jsonc", "leg", "left", c, files);
    CHECK(design(files)["setup"]["variables"]["reach"] == "2 * right_length");
    (void)rigg::remove_member("d/vehicle.jsonc", "leg", "right", c, files);
    CHECK(design(files)["setup"]["variables"]["reach"] == 0);
    CHECK(rigg::check("d/vehicle.jsonc", c, files, {.flukt = false})["fits"] == true);

    // A sum that does not add up the members' terms does not fit.
    std::string wrong = with_reach;
    wrong.replace(wrong.find("\"2 * left_length\""), 17, "\"3 * left_length\"");
    rigg::MemoryFiles wrong_files = files_with(summed, wrong);
    const json w = rigg::check("d/vehicle.jsonc", c, wrong_files, {.flukt = false});
    INFO(w.dump(2));
    CHECK(w["fits"] == false);
    CHECK(w.dump().find(R"(the template's layout has \"2 * left_length\" here, a term for each leg (reach))") != std::string::npos);

    // A term must name the member, and be one term.
    const auto mistake = [](const std::string& term) {
        rigg::MemoryFiles bad = files_with(legs_with(R"("kinds": {)", R"("sums": { "reach": { "title": "Reach", "term": ")" + term +
                                                                         R"(" } }, "kinds": {)"));
        return error_of([&] { (void)catalogue_of(bad); });
    };
    CHECK(mistake("2 * length").find("{name}") != std::string::npos);
    CHECK(mistake("{name}_length + 1").find("no '+' outside brackets") != std::string::npos);
    CHECK(mistake("({name}_length + 1)").empty());
}
