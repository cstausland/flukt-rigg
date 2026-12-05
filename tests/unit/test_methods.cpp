// rigg inputs and rigg generate (include/rigg/methods.hpp, docs/methods.md): the template's
// methods run on a design's inputs, what they write, the records of it, and what they leave.

#include <rigg/rigg.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <string>

using rigg::json;

namespace {

const rigg::Catalogue& catalogue() {
    static const rigg::Catalogue c = rigg::Catalogue::built_in();
    return c;
}

/// A new design with the template's example inputs.
void new_design(rigg::MemoryFiles& files) {
    (void)rigg::create(catalogue().get("rocket.passive_axisymmetric"), "rocket", files);
    (void)rigg::write_example_inputs("rocket/vehicle.jsonc", catalogue(), files);
}

json vehicle(const rigg::MemoryFiles& files) {
    return rigg::jsonc::Document(*files.read("rocket/vehicle.jsonc")).value();
}

std::string error_of(const std::function<void()>& f) {
    try {
        f();
    } catch (const rigg::Error& e) {
        return e.what();
    }
    return "(no error)";
}

bool contains(const std::vector<std::string>& list, const std::string& part) {
    return std::any_of(list.begin(), list.end(), [&](const std::string& s) { return s.find(part) != std::string::npos; });
}

const json& generated_of(const json& report, const std::string& method) {
    for (const json& g : report.at("generated")) {
        if (g.at("method") == method) {
            return g;
        }
    }
    throw std::runtime_error("no record of " + method);
}

} // namespace

TEST_CASE("methods: the template's methods, and its example inputs") {
    const rigg::Template& t = catalogue().get("rocket.passive_axisymmetric");
    REQUIRE(t.methods.size() == 4);
    CHECK(t.methods[0].name == "barrowman");
    CHECK(t.methods[0].fills.front().slot == "cna");
    CHECK(t.methods[1].fills.back().phase == "coast");
    CHECK(t.example_files == std::vector<std::string>{"motors/example.eng"});

    // rigg new leaves the example's files to rigg inputs --example.
    rigg::MemoryFiles files;
    (void)rigg::create(t, "rocket", files);
    CHECK_FALSE(files.exists("rocket/motors/example.eng"));
    CHECK(error_of([&] { (void)rigg::generate("rocket/vehicle.jsonc", catalogue(), files); })
              .starts_with("rocket/vehicle.jsonc has no inputs for the methods: rigg inputs rocket/vehicle.jsonc --example"));
    const json none = rigg::describe_inputs("rocket/vehicle.jsonc", catalogue(), files);
    CHECK(none.at("inputs") == false);
    CHECK(none.at("methods")[0].at("ready") == false);

    const std::vector<std::string> written = rigg::write_example_inputs("rocket/vehicle.jsonc", catalogue(), files);
    CHECK(written == std::vector<std::string>{"rocket/motors/example.eng", "rocket/vehicle.jsonc"});
    CHECK(error_of([&] { (void)rigg::write_example_inputs("rocket/vehicle.jsonc", catalogue(), files); }) ==
          "rocket/vehicle.jsonc has inputs already; replace them with --overwrite");
    const json described = rigg::describe_inputs("rocket/vehicle.jsonc", catalogue(), files);
    for (const json& m : described.at("methods")) {
        CAPTURE(m.dump());
        CHECK(m.at("ready") == true);
        CHECK(m.at("generated") == "not generated");
    }
    CHECK(described.at("rocket").at("length") == doctest::Approx(1.85));
    CHECK(described.at("rocket").at("motor").at("impulse") == doctest::Approx(6905.0));
}

TEST_CASE("methods: rigg generate fills the slots, and rigg check follows the records") {
    rigg::MemoryFiles files;
    new_design(files);
    const rigg::GenerateResult r = rigg::generate("rocket/vehicle.jsonc", catalogue(), files);
    CHECK(r.methods == std::vector<std::string>{"barrowman", "drag", "components", "motor"});
    CHECK(contains(r.filled, "cna with cna_barrowman at setup.variables.cna"));
    CHECK(contains(r.filled, "cd with cd_power_off_drag at profiles.nominal.phases[2].variables.cd"));
    CHECK(contains(r.changes, "envelope aero.mach: max 2 to 0.8"));
    CHECK(r.left.empty());

    const json v = vehicle(files);
    CHECK(v.at("setup").at("variables").at("cmq") == "cmq_barrowman");
    CHECK(v.at("setup").at("variables").at("cmq_barrowman") ==
          "-2 * (cna_x2_barrowman - 2 * xcg * cna_barrowman * xcp_barrowman + xcg^2 * cna_barrowman) / "
          "vehicle.reference_length^2");
    // The mass tables have the thrust curve's times and times between them: more than ten points,
    // so they go into files of their own.
    CHECK(v.at("setup").at("variables").at("mass_components").at("table") == "data/mass_components.csv");
    const std::string mass = *files.read("rocket/data/mass_components.csv");
    CHECK(mass.find("\ntime,mass_components\n0.0,24.3590828805\n") != std::string::npos);
    CHECK(v.at("setup").at("models").at("motor").at("exit_area") == doctest::Approx(0.0012566).epsilon(1e-4));

    json report = rigg::check("rocket/vehicle.jsonc", catalogue(), files, {.flukt = false});
    CHECK(report.at("fits") == true);
    CHECK(report.at("notes").empty());
    for (const json& g : report.at("generated")) {
        CHECK(g.at("state") == "up to date");
    }

    // Run again, nothing changes.
    const rigg::GenerateResult again = rigg::generate("rocket/vehicle.jsonc", catalogue(), files);
    CHECK(again.variables.empty());
    CHECK(again.filled.empty());

    // New inputs make the methods that read them out of date; the motor's do not.
    rigg::jsonc::Document doc(*files.read("rocket/vehicle.jsonc"));
    doc.set("/extensions/flukt.rigg/inputs/fins/span", 0.15);
    files.write("rocket/vehicle.jsonc", doc.text());
    report = rigg::check("rocket/vehicle.jsonc", catalogue(), files, {.flukt = false});
    CHECK(generated_of(report, "barrowman").at("state") == "outdated");
    CHECK(generated_of(report, "motor").at("state") == "up to date");
    CHECK(report.at("notes")[0].at("message").get<std::string>().find(
              "what the method barrowman made is out of date: made from other inputs") != std::string::npos);

    // A variable changed by hand is not replaced without --force.
    doc.set("/setup/variables/cld_barrowman/out_of_range", "linear");
    files.write("rocket/vehicle.jsonc", doc.text());
    report = rigg::check("rocket/vehicle.jsonc", catalogue(), files, {.flukt = false});
    CHECK(generated_of(report, "barrowman").at("state") == "changed");
    CHECK(error_of([&] { (void)rigg::generate("rocket/vehicle.jsonc", catalogue(), files); }) ==
          "rigg generate would replace what is not its own:\n"
          "  the variable cld_barrowman has been changed since rigg generate made it\n"
          "Rename or remove them, or replace them with --force.");
    (void)rigg::generate("rocket/vehicle.jsonc", catalogue(), files, {.force = true});
    report = rigg::check("rocket/vehicle.jsonc", catalogue(), files, {.flukt = false});
    CHECK(generated_of(report, "barrowman").at("state") == "up to date");
}

TEST_CASE("methods: rigg generate leaves the user's own tables, unless asked") {
    rigg::MemoryFiles files;
    new_design(files);
    (void)rigg::generate("rocket/vehicle.jsonc", catalogue(), files);
    files.write("rocket/tunnel.csv", "mach,cna\n0,11\n0.8,12\n");
    rigg::ImportOptions import;
    import.slot = "cna";
    import.fill = true;
    (void)rigg::import_table("rocket/vehicle.jsonc", "rocket/tunnel.csv", catalogue(), files, import);
    rigg::GenerateResult r = rigg::generate("rocket/vehicle.jsonc", catalogue(), files, {.methods = {"barrowman"}});
    REQUIRE(r.left.size() == 1);
    CHECK(r.left[0] ==
          "the slot cna at setup.variables.cna, which holds cna_tunnel: rigg generate rocket/vehicle.jsonc --slots cna fills it "
          "with cna_barrowman");
    CHECK(vehicle(files).at("setup").at("variables").at("cna") == "cna_tunnel");

    r = rigg::generate("rocket/vehicle.jsonc", catalogue(), files, {.slots = {"cna"}});
    CHECK(r.methods == std::vector<std::string>{"barrowman"});
    CHECK(vehicle(files).at("setup").at("variables").at("cna") == "cna_barrowman");

    CHECK(error_of([&] { (void)rigg::generate("rocket/vehicle.jsonc", catalogue(), files, {.methods = {"barowman"}}); }) ==
          "the template rocket.passive_axisymmetric has no method \"barowman\"; did you mean \"barrowman\"? Its methods "
          "are barrowman, drag, components and motor");
    CHECK(error_of([&] {
              (void)rigg::generate("rocket/vehicle.jsonc", catalogue(), files, {.methods = {"motor"}, .slots = {"cna"}});
          }) == "no method given fills the slot cna");

    // A variable of the same name that rigg generate did not make.
    rigg::MemoryFiles other;
    new_design(other);
    rigg::jsonc::Document doc(*other.read("rocket/vehicle.jsonc"));
    doc.set("/setup/variables/thrust_motor", 1000);
    other.write("rocket/vehicle.jsonc", doc.text());
    CHECK(error_of([&] { (void)rigg::generate("rocket/vehicle.jsonc", catalogue(), other, {.methods = {"motor"}}); })
              .find("the vehicle has a variable thrust_motor that rigg generate did not make") != std::string::npos);
}

TEST_CASE("methods: incomplete inputs say what each method needs") {
    rigg::MemoryFiles files;
    new_design(files);
    rigg::jsonc::Document doc(*files.read("rocket/vehicle.jsonc"));
    doc.remove("/extensions/flukt.rigg/inputs/fins/thickness");
    files.write("rocket/vehicle.jsonc", doc.text());
    const json described = rigg::describe_inputs("rocket/vehicle.jsonc", catalogue(), files);
    CHECK(described.at("methods")[0].at("ready") == true);
    CHECK(described.at("methods")[1].at("ready") == false);
    CHECK(described.at("methods")[1].at("missing") ==
          "extensions.flukt.rigg.inputs.fins: \"thickness\", the fins' thickness, is required for the drag and the mass");
    // Barrowman's method needs no thickness.
    (void)rigg::generate("rocket/vehicle.jsonc", catalogue(), files, {.methods = {"barrowman"}});
    CHECK(error_of([&] { (void)rigg::generate("rocket/vehicle.jsonc", catalogue(), files); })
              .starts_with("extensions.flukt.rigg.inputs.fins: \"thickness\""));
}
