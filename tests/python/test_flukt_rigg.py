"""Tests of the Python package flukt_rigg (docs/python.md). They need only the package: they make
their files in temporary folders, from the built-in templates."""

import math
import pathlib

import pytest

import flukt_rigg as rigg

ROCKET = "rocket.passive_axisymmetric"


@pytest.fixture
def design(tmp_path):
    rigg.new(tmp_path / "rocket", template=ROCKET, name="Test rocket")
    return tmp_path / "rocket"


def test_versions():
    assert rigg.__version__.count(".") == 2
    assert rigg.flukt_version.count(".") == 2


def test_templates():
    names = [t["name"] for t in rigg.templates()]
    assert ROCKET in names
    t = rigg.template(ROCKET)
    assert t["version"] == 2
    cna = next(s for s in t["slots"] if s["name"] == "cna")
    assert cna["unit"] == "1/rad" and cna["inputs"] == ["aero.mach"] and cna["kind"] == "force_coefficient"
    with pytest.raises(rigg.Error, match='there is no template "rocket.passive"; did you mean'):
        rigg.template("rocket.passive")


def test_new_and_check(design):
    assert (design / "vehicle.jsonc").is_file()
    assert (design / "data" / "cd_power_off.csv").is_file()
    report = rigg.check(design / "vehicle.jsonc")
    assert report["passed"] and report["fits"]
    assert report["template"]["name"] == ROCKET
    assert report["slots"][0] == {"slot": "cna", "at": "/setup/variables/cna", "where": "setup.variables.cna",
                                  "kind": "table", "table": "cna_example", "file": "data/cna.csv"}
    flight = rigg.check(design / "scenarios" / "launch.jsonc", run=True)
    assert flight["flukt"]["ran"] and flight["flukt"]["end_time"] > 100
    with pytest.raises(rigg.Error, match="these files are there already"):
        rigg.new(design, template=ROCKET)


def test_import_and_fill(design, tmp_path):
    table = tmp_path / "tunnel.csv"
    table.write_text("Mach,CNa\n0,0.2\n0.5,0.21\n1.0,0.25\n", encoding="utf-8")
    result = rigg.import_table(design / "vehicle.jsonc", table, slot="cna", unit="1/deg",
                               reference_area="200 cm^2", fill=True)
    assert result["id"] == "cna_tunnel"
    assert result["conversions"] == ["values from 1/deg to 1/rad", "reference area 0.02 m^2 to 0.0177 m^2"]
    assert result["filled"]["places"] == ["/setup/variables/cna"]
    assert result["filled"]["changes"] == ["envelope aero.mach: max 2 to 1, where the table cna_tunnel ends"]
    doc = rigg.Document((design / "vehicle.jsonc").read_text(encoding="utf-8"))
    values = doc.get("/setup/variables/cna_tunnel/table/values")
    assert values[0] == pytest.approx(0.2 * 180 / math.pi * 0.02 / 0.0177, rel=1e-11)

    filled = rigg.fill(design / "vehicle.jsonc", "cmq", -160, phase="coast", profile="nominal")
    assert filled["places"] == ["/profiles/nominal/phases/2/variables/cmq"]
    assert rigg.unfill(design / "vehicle.jsonc", "cmq", phase="coast")["places"] == filled["places"]
    rigg.fill(design / "vehicle.jsonc", "reference_area", {"value": 177, "unit": "cm^2"})
    assert rigg.check(design / "vehicle.jsonc")["passed"]

    with pytest.raises(rigg.Error, match='the table thrust_example is over time, but the slot cd is over aero.mach'):
        rigg.fill(design / "vehicle.jsonc", "cd", "thrust_example")
    with pytest.raises(rigg.Error, match='"per" is "L/V" or "L/\\(2V\\)"'):
        rigg.import_table(design / "vehicle.jsonc", table, slot="cmq", per="L/3V")
    with pytest.raises(rigg.Error, match="reference_area"):
        rigg.import_table(design / "vehicle.jsonc", table, slot="cna", reference_area="200 cm")


def test_sounding(tmp_path):
    rigg.new(tmp_path / "balloon", template="aerostat.balloon")
    scenario = tmp_path / "balloon" / "scenarios" / "flight.jsonc"
    sounding = tmp_path / "day.csv"
    sounding.write_text("Z,P,T,FF,DD\n200,985,15,10,270\n1000,900,10,20,180\n15000,120,-56.5,60,250\n",
                        encoding="utf-8")
    result = rigg.import_sounding(scenario, sounding,
                                  columns={"height": "Z", "speed": "FF", "direction": "DD"},
                                  units={"pressure": "hPa", "temperature": "degC", "speed": "kt"})
    assert result["wind"] and result["air"] and result["points"] == 3
    assert result["columns"] == {"height": "Z", "pressure": "P", "temperature": "T", "speed": "FF", "direction": "DD"}
    assert result["files"] == ["data/day_pressure.csv", "data/day_temperature.csv"]
    doc = rigg.Document(scenario.read_text(encoding="utf-8"))
    assert doc.get("/setup/variables/wind_east/table/values")[0] == pytest.approx(10 * 1852 / 3600)
    assert doc.get("/setup/models/atmosphere/type") == "custom"
    assert rigg.check(scenario, run=True)["flukt"]["passed"]
    with pytest.raises(rigg.Error, match='"place" is "automatic", "inline" or "file"'):
        rigg.import_sounding(scenario, sounding, place="here")


def test_import_plates_into_a_satellite(tmp_path):
    rigg.new(tmp_path / "sat", template="spacecraft.satellite")
    plates = tmp_path / "bus.csv"
    plates.write_text("name,area (cm^2),normal_x,normal_y,normal_z,position_x,position_z\n"
                      "top,2500,0,0,1,250,600\nbottom,2500,0,0,-1,250,0\n", encoding="utf-8")
    vehicle = tmp_path / "sat" / "vehicle.jsonc"
    result = rigg.import_plates(vehicle, plates, unit="mm", origin=[-250, 0, -300])
    assert result["plates"] == 2
    assert result["area"] == pytest.approx(0.5)
    doc = rigg.Document(vehicle.read_text(encoding="utf-8"))
    assert doc.get("/setup/models/surfaces/plates")[0] == {"area": 0.25, "normal": [0, 0, 1], "position": [0, 0, 0.3]}
    assert rigg.check(vehicle, flukt=False)["fits"]
    with pytest.raises(rigg.Error, match='no plates model "wings"'):
        rigg.import_plates(vehicle, plates, model="wings")


def test_positions_from_another_origin(design, tmp_path):
    table = tmp_path / "cp.csv"
    table.write_text("mach,cp\n0,-400\n0.8,-420\n", encoding="utf-8")
    result = rigg.import_table(design / "vehicle.jsonc", table, slot="xcp", unit="mm", origin="1280 mm",
                               forward=True, id="xcp_rocketpy")
    assert len(result["conversions"]) == 2
    doc = rigg.Document((design / "vehicle.jsonc").read_text(encoding="utf-8"))
    assert doc.get("/setup/variables/xcp_rocketpy/table/values") == [1.68, 1.7]


def test_aircraft_terms(tmp_path):
    rigg.new(tmp_path / "jet", template="aircraft.tables")
    vehicle = tmp_path / "jet" / "vehicle.jsonc"
    t = rigg.template("aircraft.tables")
    lift = next(s for s in t["slots"] if s["name"] == "c_lift")
    assert lift["terms"] == "force" and lift["any_inputs"] and "aero.alpha" in lift["inputs"]
    assert {"name": "q_hat", "title": "Pitch rate, q c / (2 V)", "unit": "1", "rate_length": "reference_chord"} in t["factors"]

    grid = tmp_path / "cl_tunnel.csv"
    grid.write_text("mach\\alpha,-10,0,10,20\n0,-0.8,0.1,1.0,1.3\n0.6,-0.9,0.1,1.1,1.4\n", encoding="utf-8")
    result = rigg.import_table(vehicle, grid, slot="c_lift", inputs=["mach", "alpha"], input_unit={"alpha": "deg"},
                               fill=True)
    assert result["term"] == "cl_tunnel" and result["points"] == 8
    assert [i["input"] for i in result["inputs"]] == ["aero.mach", "aero.alpha"]
    assert result["inputs"][1]["max"] == pytest.approx(math.radians(20))

    table = tmp_path / "clda.csv"
    table.write_text("mach,clda\n0,-0.0022\n0.8,-0.0018\n", encoding="utf-8")
    result = rigg.import_table(vehicle, table, slot="c_roll", factor="aileron", negate="aileron", unit="1/deg",
                               reference_span="9.5 m", fill=True)
    assert result["term"] == "aileron * clda"
    doc = rigg.Document(vehicle.read_text(encoding="utf-8"))
    assert doc.get("/setup/variables/c_roll").endswith(" + aileron * clda")
    assert doc.get("/setup/variables/clda/table/values")[0] == pytest.approx(0.0022 * 180 / math.pi * 9.5 / 10)
    report = rigg.check(vehicle)
    roll = next(s for s in report["slots"] if s["slot"] == "c_roll")
    assert roll["kind"] == "sum" and roll["terms"][-1]["term"] == "aileron * clda"
    with pytest.raises(rigg.Error, match="has no factor \"q\""):
        rigg.import_table(vehicle, table, slot="c_roll", factor="q", id="clda2")


def test_members_of_lists(tmp_path):
    rigg.new(tmp_path / "prop", template="aircraft.propeller")
    vehicle = tmp_path / "prop" / "vehicle.jsonc"
    before = vehicle.read_text(encoding="utf-8")
    t = rigg.template("aircraft.propeller")
    contacts = next(l for l in t["lists"] if l["member"] == "contact")
    assert contacts["default_kind"] == "wheel"
    assert [s["name"] for s in contacts["slots"]][:3] == ["station", "buttline", "waterline"]

    result = rigg.add(vehicle, "contact", "left_tip", kind="skid")
    assert result["kind"] == "skid" and result["slots"][0] == "left_tip_station"
    result = rigg.add(vehicle, "contact", "tail_wheel", choices={"brake": "right"})
    assert result["kind"] == "wheel"
    doc = rigg.Document(vehicle.read_text(encoding="utf-8"))
    assert doc.get("/setup/models/tail_wheel/brake") == "brake_right"
    assert doc.get("/setup/models/left_tip/kind") == "skid"
    report = rigg.check(vehicle, flukt=False)
    assert report["fits"] and {"list": "contacts", "name": "left_tip", "kind": "skid"} in report["members"]
    with pytest.raises(rigg.Error, match="has no choice \"both\""):
        rigg.add(vehicle, "contact", "x", choices={"brake": "both"})

    rigg.remove(vehicle, "contact", "left_tip")
    rigg.remove(vehicle, "contact", "tail_wheel")
    assert vehicle.read_text(encoding="utf-8") == before
    with pytest.raises(rigg.Error, match="has no contact called left_tip"):
        rigg.remove(vehicle, "contact", "left_tip")


def test_adopt(design):
    path = design / "vehicle.jsonc"
    doc = rigg.Document(path.read_text(encoding="utf-8"), str(path))
    doc.remove("/extensions")
    path.write_text(doc.text, encoding="utf-8")
    report = rigg.check(path)
    assert report["template"] is None and report["fitting_templates"] == [ROCKET]
    rigg.adopt(path, template=ROCKET)
    assert rigg.check(path)["fits"]
    assert "// The template's slots: each names the table that fills it." in path.read_text(encoding="utf-8")
    with pytest.raises(rigg.Error, match="already"):
        rigg.adopt(path, template=ROCKET)


def test_update(design):
    path = design / "vehicle.jsonc"
    doc = rigg.Document(path.read_text(encoding="utf-8"), str(path))
    doc.set("/setup/models/aerodynamics/cn", "cn_factor * cna * sin(aero.alpha_total)")
    doc.set("/extensions/flukt.rigg/version", 1)
    path.write_text(doc.text, encoding="utf-8")
    assert not rigg.check(path, flukt=False)["fits"]
    result = rigg.update(path)
    assert result["from"] == 1 and result["to"] == 2
    assert "changed setup.models.aerodynamics.cn" in result["changes"]
    assert rigg.check(path, flukt=False)["fits"]
    with pytest.raises(rigg.Error, match="nothing to update"):
        rigg.update(path)


def test_methods(design):
    path = design / "vehicle.jsonc"
    assert [m["name"] for m in rigg.template(ROCKET)["methods"]] == ["barrowman", "drag", "components", "motor"]
    with pytest.raises(rigg.Error, match="has no inputs for the methods"):
        rigg.generate(path)
    written = rigg.example_inputs(path)
    assert (design / "motors" / "example.eng").is_file() and len(written) == 2
    with pytest.raises(rigg.Error, match="has inputs already"):
        rigg.example_inputs(path)
    described = rigg.inputs(path)
    assert all(m["ready"] for m in described["methods"])
    assert math.isclose(described["rocket"]["length"], 1.85)
    result = rigg.generate(path, methods=["barrowman"])
    assert result["methods"] == ["barrowman"]
    assert "cna with cna_barrowman at setup.variables.cna" in result["filled"]
    report = rigg.check(path, flukt=False)
    assert report["fits"]
    assert next(g for g in report["generated"] if g["method"] == "barrowman")["state"] == "up to date"
    assert rigg.generate(path, methods=["barrowman"])["variables"] == []


def test_document():
    doc = rigg.Document('{\n  // The mass.\n  "mass": 25.0\n}\n', "rocket.jsonc")
    assert doc.value == {"mass": 25.0}
    assert doc.contains("/mass") and not doc.contains("/name")
    assert doc.get("/name", "none") == "none"
    doc.set("/mass", 30)
    doc.set("/motor", {"type": "thrust", "reference_force": 2000}, comment="The motor.")
    assert doc.text == ('{\n  // The mass.\n  "mass": 30,\n  // The motor.\n'
                        '  "motor": { "type": "thrust", "reference_force": 2000 }\n}\n')
    assert doc.keys() == ["mass", "motor"]
    assert doc.position("/motor") == (5, 12)
    with pytest.raises(rigg.Error, match="rocket.jsonc:1:3: expected a key"):
        rigg.Document("{ x }", "rocket.jsonc")


def test_templates_of_ones_own(design, tmp_path):
    folder = tmp_path / "mine" / "rocket.copy"
    folder.mkdir(parents=True)
    (folder / "vehicle.jsonc").write_text((design / "vehicle.jsonc").read_text(encoding="utf-8"), encoding="utf-8")
    (folder / "template.jsonc").write_text(
        '{ "format_version": 1, "kind": "rigg.template", "name": "rocket.copy", "version": 1, "title": "A copy", '
        '"vehicle": "vehicle.jsonc", "slots": { "cna": { "title": "CNA", "inputs": ["aero.mach"] } } }',
        encoding="utf-8")
    names = [t["name"] for t in rigg.templates(templates=tmp_path / "mine")]
    assert "rocket.copy" in names and ROCKET in names


def test_program():
    from flukt_rigg import __main__ as main
    if main.program() is None:
        pytest.skip("the program rigg comes with the installed package, not with a build folder")
    assert main.main(["--version"]) == 0
