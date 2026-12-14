// Tests of the JavaScript interface (docs/javascript.md), run by Node.js:
//   node tests/wasm/test_rigg.mjs <the folder with rigg.js>

import assert from "node:assert/strict";
import path from "node:path";
import { pathToFileURL } from "node:url";

const web = process.argv[2];
const { default: createRigg } = await import(pathToFileURL(path.join(web, "rigg.js")).href);
const rigg = await createRigg();
const ROCKET = "rocket.passive_axisymmetric";
let failures = 0;

function test(name, body) {
    try {
        body();
        console.log(`ok: ${name}`);
    } catch (e) {
        failures += 1;
        console.log(`FAILED: ${name}\n${e.stack}`);
    }
}

function design() {
    const files = {};
    rigg.create(ROCKET, "rocket", files, { name: "Test rocket" });
    return files;
}

test("versions", () => {
    assert.match(rigg.version, /^\d+\.\d+\.\d+$/);
    assert.match(rigg.fluktVersion, /^\d+\.\d+\.\d+$/);
});

test("templates", () => {
    assert.ok(rigg.templates().some((t) => t.name === ROCKET));
    const t = rigg.template(ROCKET);
    const cna = t.slots.find((s) => s.name === "cna");
    assert.deepEqual(cna.inputs, ["aero.mach"]);
    assert.equal(cna.kind, "force_coefficient");
    assert.throws(() => rigg.template("rocket.passive"), /there is no template "rocket.passive"; did you mean/);
});

test("a new design, checked and flown", () => {
    const files = {};
    const written = rigg.create(ROCKET, "rocket", files);
    assert.ok(written.includes("rocket/vehicle.jsonc"));
    assert.equal(Object.keys(files).length, written.length);
    const report = rigg.check("rocket/vehicle.jsonc", files);
    assert.equal(report.passed, true);
    assert.equal(report.fits, true);
    assert.equal(report.slots[0].table, "cna_example");
    const flight = rigg.check("rocket/scenarios/launch.jsonc", files, { run: true });
    assert.equal(flight.flukt.ran, true);
    assert.ok(flight.flukt.end_time > 100);
    assert.throws(() => rigg.create(ROCKET, "rocket", files), /these files are there already/);
});

test("importing a table and filling slots", () => {
    const files = design();
    files["tunnel.csv"] = "Mach,CNa\n0,0.2\n0.5,0.21\n1.0,0.25\n";
    const r = rigg.importTable("rocket/vehicle.jsonc", "tunnel.csv", files,
        { slot: "cna", unit: "1/deg", reference_area: "200 cm^2", fill: true });
    assert.equal(r.id, "cna_tunnel");
    assert.deepEqual(r.conversions, ["values from 1/deg to 1/rad", "reference area 0.02 m^2 to 0.0177 m^2"]);
    assert.deepEqual(r.filled.places, ["/setup/variables/cna"]);
    const doc = new rigg.Document(files["rocket/vehicle.jsonc"], "rocket/vehicle.jsonc");
    const values = doc.get("/setup/variables/cna_tunnel/table/values");
    assert.ok(Math.abs(values[0] - 0.2 * 180 / Math.PI * 0.02 / 0.0177) < 1e-9);
    assert.equal(doc.get("/setup/variables/cna"), "cna_tunnel");
    doc.delete();

    const filled = rigg.fill("rocket/vehicle.jsonc", "cmq", -160, files, { phase: "coast", profile: "nominal" });
    assert.deepEqual(filled.places, ["/profiles/nominal/phases/2/variables/cmq"]);
    rigg.unfill("rocket/vehicle.jsonc", "cmq", files, { phase: "coast" });
    rigg.fill("rocket/vehicle.jsonc", "reference_area", { value: 177, unit: "cm^2" }, files);
    assert.equal(rigg.check("rocket/vehicle.jsonc", files).passed, true);
    assert.throws(() => rigg.fill("rocket/vehicle.jsonc", "cd", "thrust_example", files),
        /the table thrust_example is over time, but the slot cd is over aero.mach/);
    assert.throws(() => rigg.importTable("rocket/vehicle.jsonc", "tunnel.csv", files, { slot: "cna", colour: "red" }),
        /unknown option "colour"/);
});

test("tables in files of their own, and bytes", () => {
    const files = design();
    let csv = "t,F\n";
    for (let i = 0; i <= 11; i++) csv += `${i * 100},${i < 11 ? 1000 : 0}\n`;
    files["motor.csv"] = new TextEncoder().encode(csv);   // a file given as bytes
    const r = rigg.importTable("rocket/vehicle.jsonc", "motor.csv", files, { slot: "thrust", input_unit: "ms" });
    assert.equal(r.file, "data/thrust_motor.csv");
    assert.match(files["rocket/data/thrust_motor.csv"], /^# Imported by Rigg from \.\.\/motor\.csv/);
    assert.ok(files["motor.csv"] instanceof Uint8Array);   // unchanged files stay as they were given
});

test("a sounding into a balloon's scenario", () => {
    const files = {};
    rigg.create("aerostat.balloon", "balloon", files);
    files["day.csv"] = "HGHT,PRES,TEMP,SKNT,DRCT\nm,hPa,C,knot,deg\n200,985,15,10,270\n1000,900,10,20,180\n15000,120,-56.5,60,250\n";
    const r = rigg.importSounding("balloon/scenarios/flight.jsonc", "day.csv", files);
    assert.equal(r.points, 3);
    assert.deepEqual(r.files, ["data/day_pressure.csv", "data/day_temperature.csv"]);
    assert.match(files["balloon/scenarios/data/day_pressure.csv"], /^# Imported by Rigg from \.\.\/\.\.\/day\.csv/);
    const doc = new rigg.Document(files["balloon/scenarios/flight.jsonc"], "flight.jsonc");
    assert.equal(doc.get("/setup/models/atmosphere/type"), "custom");
    assert.ok(Math.abs(doc.get("/setup/variables/wind_east/table/values")[0] - 10 * 1852 / 3600) < 1e-9);
    assert.throws(() => rigg.importSounding("balloon/scenarios/flight.jsonc", "day.csv", files, { colour: "red" }),
        /unknown option "colour"/);
});

test("plates into a satellite", () => {
    const files = {};
    rigg.create("spacecraft.satellite", "sat", files);
    files["bus.csv"] = "area,normal_x,normal_y,normal_z\n0,1,0,0\n";
    const r = rigg.importPlates("sat/vehicle.jsonc", "bus.csv", files, { model: "arrays" });
    assert.equal(r.plates, 1);
    const doc = new rigg.Document(files["sat/vehicle.jsonc"], "vehicle.jsonc");
    assert.deepEqual(doc.get("/setup/models/arrays/plates"), [{ area: 0, normal: [1, 0, 0] }]);
    assert.throws(() => rigg.importPlates("sat/vehicle.jsonc", "bus.csv", files, { origin: [1, 2] }), /"origin" is three numbers/);
});

test("an aircraft: terms of sums, and tables of several inputs", () => {
    const files = {};
    rigg.create("aircraft.tables", "jet", files);
    const t = rigg.template("aircraft.tables");
    assert.equal(t.slots.find((s) => s.name === "c_pitch").length, "reference_chord");
    assert.ok(t.factors.some((f) => f.name === "elevator" && f.unit === "rad"));
    files["cl_tunnel.csv"] = "mach\\alpha,-10,0,10,20\n0,-0.8,0.1,1.0,1.3\n0.6,-0.9,0.1,1.1,1.4\n";
    const r = rigg.importTable("jet/vehicle.jsonc", "cl_tunnel.csv", files,
        { slot: "c_lift", inputs: "mach,alpha", input_unit: { alpha: "deg" }, place: "file", fill: true });
    assert.equal(r.term, "cl_tunnel");
    assert.equal(r.file, "data/cl_tunnel.csv");
    assert.deepEqual(r.inputs.map((i) => i.input), ["aero.mach", "aero.alpha"]);
    assert.match(files["jet/data/cl_tunnel.csv"], /\nmach\\alpha,-0\.174532925199,/);
    files["cmq.csv"] = "mach,cmq\n0,-20\n0.8,-24\n";
    const q = rigg.importTable("jet/vehicle.jsonc", "cmq.csv", files,
        { slot: "c_pitch", factor: "q_hat", per: "L/V", reference_chord: "200 cm", fill: true });
    assert.equal(q.term, "q_hat * cmq");
    const report = rigg.check("jet/vehicle.jsonc", files);
    assert.equal(report.passed, true);
    const pitch = report.slots.find((s) => s.slot === "c_pitch");
    assert.equal(pitch.terms.at(-1).term, "q_hat * cmq");
});

test("a propeller aircraft: members of lists, added and removed", () => {
    const files = {};
    rigg.create("aircraft.propeller", "prop", files);
    const before = files["prop/vehicle.jsonc"];
    const t = rigg.template("aircraft.propeller");
    const contacts = t.lists.find((l) => l.member === "contact");
    assert.deepEqual(contacts.kinds.map((k) => k.name), ["wheel", "skid"]);
    assert.deepEqual(contacts.kinds[0].options.find((o) => o.name === "brake").choices, ["none", "left", "right"]);
    assert.ok(t.includes.includes("../shared/aircraft_airframe.jsonc"));
    const r = rigg.add("prop/vehicle.jsonc", "contact", "tail_wheel", files, { choices: { brake: "left", retracts: "yes" } });
    assert.equal(r.kind, "wheel");
    assert.equal(r.slots.length, 10);
    assert.match(files["prop/vehicle.jsonc"], /"brake": "brake_left"/);
    assert.match(files["prop/vehicle.jsonc"], /"tail_wheel_stiffness \* gear_down"/);
    const report = rigg.check("prop/vehicle.jsonc", files, { flukt: false });
    assert.equal(report.fits, true);
    assert.ok(report.members.some((m) => m.name === "tail_wheel"));
    rigg.remove("prop/vehicle.jsonc", "contact", "tail_wheel", files);
    assert.equal(files["prop/vehicle.jsonc"], before);
    assert.throws(() => rigg.add("prop/vehicle.jsonc", "contact", "nose", files), /has a contact called nose already/);
    assert.throws(() => rigg.add("prop/vehicle.jsonc", "contact", "x", files, { kind: "float" }), /float/);
});

test("adopting a file written by hand", () => {
    const files = design();
    const doc = new rigg.Document(files["rocket/vehicle.jsonc"]);
    doc.remove("/extensions");
    files["rocket/vehicle.jsonc"] = doc.text;
    doc.delete();
    const report = rigg.check("rocket/vehicle.jsonc", files);
    assert.equal(report.template, null);
    assert.deepEqual(report.fitting_templates, [ROCKET]);
    rigg.adopt("rocket/vehicle.jsonc", ROCKET, files);
    assert.equal(rigg.check("rocket/vehicle.jsonc", files).fits, true);
});

test("updating a file made with an older version of its template", () => {
    const files = design();
    const doc = new rigg.Document(files["rocket/vehicle.jsonc"]);
    doc.set("/setup/models/aerodynamics/cn", "cn_factor * cna * sin(aero.alpha_total)");
    doc.set("/extensions/flukt.rigg/version", 1);
    files["rocket/vehicle.jsonc"] = doc.text;
    doc.delete();
    assert.equal(rigg.check("rocket/vehicle.jsonc", files, { flukt: false }).fits, false);
    const r = rigg.update("rocket/vehicle.jsonc", files);
    assert.equal(r.from, 1);
    assert.equal(r.to, 2);
    assert.equal(rigg.check("rocket/vehicle.jsonc", files, { flukt: false }).fits, true);
});

test("the methods: example inputs, and the slots generated from them", () => {
    const files = design();
    assert.deepEqual(rigg.template(ROCKET).methods.map((m) => m.name), ["barrowman", "drag", "components", "motor"]);
    assert.throws(() => rigg.generate("rocket/vehicle.jsonc", files), /has no inputs for the methods/);
    assert.deepEqual(rigg.exampleInputs("rocket/vehicle.jsonc", files), ["rocket/motors/example.eng", "rocket/vehicle.jsonc"]);
    assert.ok(files["rocket/motors/example.eng"].includes("Example"));
    assert.throws(() => rigg.exampleInputs("rocket/vehicle.jsonc", files), /has inputs already/);
    assert.ok(rigg.inputs("rocket/vehicle.jsonc", files).methods.every((m) => m.ready));
    const r = rigg.generate("rocket/vehicle.jsonc", files, { methods: ["barrowman", "motor"] });
    assert.deepEqual(r.methods, ["barrowman", "motor"]);
    assert.ok(r.filled.includes("cna with cna_barrowman at setup.variables.cna"));
    const report = rigg.check("rocket/vehicle.jsonc", files, { flukt: false });
    assert.equal(report.fits, true);
    assert.ok(report.generated.filter((g) => g.method === "barrowman" || g.method === "motor").every((g) => g.state === "up to date"));
    assert.throws(() => rigg.generate("rocket/vehicle.jsonc", files, { methods: "barrowman" }), /is a list of names/);
});

test("the JSONC editor", () => {
    const doc = new rigg.Document('{\n  // The mass.\n  "mass": 25.0\n}\n', "rocket.jsonc");
    assert.deepEqual(doc.value, { mass: 25 });
    assert.equal(doc.contains("/name"), false);
    assert.equal(doc.get("/name"), undefined);
    doc.set("/mass", 30);
    doc.set("/motor", { type: "thrust", reference_force: 2000 }, "The motor.");
    assert.equal(doc.text, '{\n  // The mass.\n  "mass": 30,\n  // The motor.\n'
        + '  "motor": { "type": "thrust", "reference_force": 2000 }\n}\n');
    assert.deepEqual(doc.keys(""), ["mass", "motor"]);
    assert.deepEqual(doc.position("/motor"), { line: 5, column: 12 });
    doc.delete();
    assert.throws(() => new rigg.Document("{ x }", "rocket.jsonc"), /rocket.jsonc:1:3: expected a key/);
});

test("templates of one's own, among the files", () => {
    const files = design();
    files["mine/rocket.copy/vehicle.jsonc"] = files["rocket/vehicle.jsonc"];
    files["mine/rocket.copy/template.jsonc"] = JSON.stringify({
        format_version: 1, kind: "rigg.template", name: "rocket.copy", version: 1, title: "A copy",
        vehicle: "vehicle.jsonc", slots: { cna: { title: "CNA", inputs: ["aero.mach"] } },
    });
    const names = rigg.templates({ files, templates: ["mine"] }).map((t) => t.name);
    assert.ok(names.includes("rocket.copy") && names.includes(ROCKET));
});

if (failures > 0) {
    console.log(`${failures} failed`);
    process.exit(1);
}
console.log("all passed");
