// The template spacecraft.satellite (docs/templates.md): its wheels, which rigg add and rigg
// remove keep in the sums the control reads, and the vehicle file Flukt flies without them.

#include <rigg/rigg.hpp>

#include <doctest/doctest.h>

#include <string>

using rigg::json;

namespace {

const rigg::Catalogue& catalogue() {
    static const rigg::Catalogue c = rigg::Catalogue::built_in();
    return c;
}

json vehicle(const rigg::MemoryFiles& files) {
    return rigg::jsonc::Document(*files.read("sat/vehicle.jsonc")).value();
}

} // namespace

TEST_CASE("satellite: the wheels' sums follow rigg add and rigg remove") {
    rigg::MemoryFiles files;
    (void)rigg::create(catalogue().get("spacecraft.satellite"), "sat", files);
    json v = vehicle(files);
    CHECK(v.at("setup").at("variables").at("wheels_xy") == "rw1_ax * rw1_ay + rw2_ax * rw2_ay + rw3_ax * rw3_ay + rw4_ax * rw4_ay");
    CHECK(v.at("setup").at("vehicle").at("rotors").size() == 4);

    // Without wheels: the sums are zero, and the vehicle has no rotors, which Flukt would not
    // take empty.
    for (const char* name : {"rw1", "rw2", "rw3", "rw4"}) {
        const rigg::MemberResult r = rigg::remove_member("sat/vehicle.jsonc", "wheel", name, catalogue(), files);
        CHECK(r.slots.size() == 8);
    }
    v = vehicle(files);
    CHECK(v.at("setup").at("variables").at("wheels_hx") == 0);
    CHECK(v.at("setup").at("variables").contains("rw1_axis_x") == false);
    CHECK(v.at("setup").at("models").contains("rw4") == false);
    CHECK(v.at("setup").at("vehicle").contains("rotors") == false);
    json report = rigg::check("sat/vehicle.jsonc", catalogue(), files, {.flukt = true});
    CAPTURE(report.dump(2));
    CHECK(report.at("fits") == true);
    CHECK(report.at("flukt").at("passed") == true);

    // Three wheels along the body's axes.
    (void)rigg::add_member("sat/vehicle.jsonc", "wheel", "wx", catalogue(), files);
    (void)rigg::add_member("sat/vehicle.jsonc", "wheel", "wy", catalogue(), files);
    (void)rigg::add_member("sat/vehicle.jsonc", "wheel", "wz", catalogue(), files);
    (void)rigg::fill("sat/vehicle.jsonc", "wy_axis_x", 0.0, catalogue(), files);
    (void)rigg::fill("sat/vehicle.jsonc", "wy_axis_y", 1.0, catalogue(), files);
    (void)rigg::fill("sat/vehicle.jsonc", "wz_axis_x", 0.0, catalogue(), files);
    (void)rigg::fill("sat/vehicle.jsonc", "wz_axis_z", 1.0, catalogue(), files);
    v = vehicle(files);
    CHECK(v.at("setup").at("variables").at("wheels_hz") ==
          "wx_inertia * wx.speed * wx_az + wy_inertia * wy.speed * wy_az + wz_inertia * wz.speed * wz_az");
    CHECK(v.at("setup").at("vehicle").at("rotors").at("wy") ==
          json{{"axis", {"wy_axis_x", "wy_axis_y", "wy_axis_z"}}, {"inertia", "wy_inertia"}, {"speed", "wy.speed"}});
    report = rigg::check("sat/vehicle.jsonc", catalogue(), files, {.flukt = true});
    CAPTURE(report.dump(2));
    CHECK(report.at("fits") == true);
    CHECK(report.at("flukt").at("passed") == true);
    for (const json& w : report.at("warnings")) {
        if (w.at("warning") == "wheel_axes") {
            CHECK(w.at("state") == "ok");
            CHECK(w.at("value") == 1.0);
        }
    }

    // A sum changed by hand no longer fits.
    rigg::jsonc::Document doc(*files.read("sat/vehicle.jsonc"));
    doc.set("/setup/variables/wheels_xx", "wx_ax * wx_ax + wy_ax * wy_ax");
    files.write("sat/vehicle.jsonc", doc.text());
    report = rigg::check("sat/vehicle.jsonc", catalogue(), files, {.flukt = false});
    CHECK(report.at("fits") == false);
    CHECK(report.at("problems")[0].at("message").get<std::string>().starts_with(
        "the template's layout has \"wx_ax * wx_ax + wy_ax * wy_ax + wz_ax * wz_ax\" here, a term for each wheel"));
}

TEST_CASE("satellite: rigg import --plates") {
    rigg::MemoryFiles files;
    (void)rigg::create(catalogue().get("spacecraft.satellite"), "sat", files);

    // The starting bus from a CSV file in cm^2 and mm, from a corner of the bus.
    files.write("bus.csv", "name,area (cm^2),normal_x,normal_y,normal_z,position_x,position_y,position_z,specular,diffuse,drag_coefficient\n"
                           "+x,3000,1,0,0,500,250,300,0.1,0.2,2.2\n-x,3000,-1,0,0,0,250,300,0.1,0.2,2.2\n"
                           "+y,3000,0,1,0,250,500,300,0.1,0.2,2.2\n-y,3000,0,-1,0,250,0,300,0.1,0.2,2.2\n"
                           "+z,2500,0,0,1,250,250,600,0.1,0.2,2.2\n-z,2500,0,0,-1,250,250,0,0.1,0.2,2.2\n");
    const json before = vehicle(files).at("setup").at("models").at("surfaces").at("plates");
    files.write("sat/vehicle.jsonc", [&] {
        rigg::jsonc::Document doc(*files.read("sat/vehicle.jsonc"));
        doc.set("/setup/models/surfaces/plates", json::array({{{"area", 1}, {"normal", {1, 0, 0}}}}));
        return doc.text();
    }());
    rigg::PlatesOptions o;
    o.unit = "mm";
    o.origin = {-250.0, -250.0, -300.0};
    const rigg::PlatesResult r = rigg::import_plates("sat/vehicle.jsonc", "bus.csv", files, o);
    CHECK(r.plates == 6);
    CHECK(r.area == doctest::Approx(1.7).epsilon(1e-12));
    CHECK(r.columns.at("area") == "area (cm^2)");
    REQUIRE(r.conversions.size() == 3);
    CHECK(r.conversions[0] == "the areas from cm^2 to m^2");
    CHECK(r.conversions[1] == "the positions from mm to m");
    CHECK(vehicle(files).at("setup").at("models").at("surfaces").at("plates") == before);

    // Without positions, into the arrays.
    files.write("none.csv", "area,normal_x,normal_y,normal_z\n0,1,0,0\n");
    const rigg::PlatesResult none = rigg::import_plates("sat/vehicle.jsonc", "none.csv", files, rigg::PlatesOptions::from_json({{"model", "arrays"}}));
    CHECK(vehicle(files).at("setup").at("models").at("arrays").at("plates") == json::array({{{"area", 0}, {"normal", {1, 0, 0}}}}));
    REQUIRE(none.notes.size() == 2);
    CHECK(none.notes[0] == "the file gives no positions, so the plates' forces act at the body's reference point");

    // Mistakes, which leave the file as it was.
    const std::string kept = *files.read("sat/vehicle.jsonc");
    const auto fails = [&](const std::string& csv, const std::string& message, const rigg::PlatesOptions& options = {}) {
        files.write("bad.csv", csv);
        CHECK_THROWS_WITH((void)rigg::import_plates("sat/vehicle.jsonc", "bad.csv", files, options), doctest::Contains(message));
        CHECK(*files.read("sat/vehicle.jsonc") == kept);
    };
    fails("area,normal_x,normal_y,nomal_z\n1,0,0,1\n", "the column \"nomal_z\" is not a plate's; did you mean \"normal_z\"?");
    fails("area,normal_x,normal_y\n1,0,0\n", "no column for normal_z");
    fails("area,normal_x,normal_y,normal_z\n1,0,0,0\n", "bad.csv, line 2: the normal is zero");
    fails("area (s),normal_x,normal_y,normal_z\n1,0,0,1\n", "the areas cannot be in \"s\", which is not a unit of area");
    fails("area,normal_x,normal_y,normal_z,specular,diffuse\n1,0,0,1,0.6,0.6\n", "together at most 1");
    fails("area,normal_x,normal_y,normal_z\n1,0,0,x\n", "line 2: normal_z is \"x\", not a number");
    fails("area,normal_x,normal_y,normal_z\n1,0,0,1\n", "has no plates model \"wings\"; its plates models are arrays and surfaces",
          rigg::PlatesOptions::from_json({{"model", "wings"}}));
    CHECK_THROWS_WITH((void)rigg::PlatesOptions::from_json({{"origin", {1, 2}}}), doctest::Contains("\"origin\" is three numbers"));
}
