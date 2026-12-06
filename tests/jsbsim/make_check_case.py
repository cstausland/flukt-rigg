"""Makes the JSBSim check case of the template aircraft.tables (README.md).

The template's starting aircraft, a made-up jet trainer, is written as a JSBSim aircraft from its
vehicle file, term by term, and flown by JSBSim through the manoeuvre of the check scenario,
from the state that Flukt's trim finds. The script writes, into the folder it is in:

- aircraft/trainer/trainer.xml: the trainer as a JSBSim aircraft;
- checks/jsbsim.jsonc: the check scenario, which a test copies into a design's checks folder;
- checks/jsbsim_reference.csv: JSBSim's flight at the check's times.

Run it with Flukt's command-line program, which it runs to trim the trainer:
    python tests/jsbsim/make_check_case.py <flukt program>
It needs JSBSim 1.3.3 (pip install jsbsim==1.3.3).
"""

import csv
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile

import jsbsim

HERE = os.path.dirname(os.path.abspath(__file__))
TEMPLATE = os.path.join(HERE, "..", "..", "templates", "aircraft.tables")

FT = 0.3048
LBF = 4.4482216152605
LB = 0.45359237

# Where the trainer flies: the starting scenario's level flight at 3000 m and 150 m/s, heading
# north off Bergen.
LATITUDE, LONGITUDE, ALTITUDE, SPEED = 60.4, 4.9, 3000.0, 150.0
STOP = 120.0

# JSBSim's step, and its integrators (JSBSim's FGPropagate): by default Euler's method for the
# body rates and the attitude, which undamps an oscillation by half its frequency squared times
# the step, per second; here Adams-Bashforth of the fourth order for all four.
STEPS_PER_SECOND = int(os.environ.get("JSBSIM_STEPS", "4000"))
INTEGRATORS = {"rate/rotational": 5, "rate/translational": 5, "position/rotational": 5, "position/translational": 5}
if os.environ.get("JSBSIM_DEFAULT_INTEGRATORS"):
    INTEGRATORS = {}

# The manoeuvre, as tables over time, the same in both: a doublet of each surface in turn, a
# step of the throttle, the speed brake out and in, and the flaps down.
MANOEUVRE = {
    "elevator_input": [(0, 0), (5, 0), (5.2, -0.02), (5.8, -0.02), (6.2, 0.02), (6.8, 0.02), (7, 0)],
    "aileron_input": [(0, 0), (15, 0), (15.2, 0.03), (15.8, 0.03), (16.2, -0.03), (16.8, -0.03), (17, 0)],
    "rudder_input": [(0, 0), (25, 0), (25.2, 0.03), (25.8, 0.03), (26.2, -0.03), (26.8, -0.03), (27, 0)],
    "throttle_input": [(0, 0), (35, 0), (35.5, 0.2), (50, 0.2), (50.5, 0)],
    "speed_brake": [(0, 0), (60, 0), (62, 1), (75, 1), (77, 0)],
    "flaps": [(0, 0), (85, 0), (88, 0.35)],
}

# The template's inputs and factors as JSBSim's properties.
PROPERTIES = {
    "aero.mach": "velocities/mach",
    "aero.alpha": "aero/alpha-rad",
    "aero.beta": "aero/beta-rad",
    "height_over_span": "aero/h_b-cg-ft",
    "geo.altitude": "position/h-sl-meters",
    "elevator": "fcs/elevator-rad",
    "aileron": "fcs/aileron-rad",
    "rudder": "fcs/rudder-rad",
    "flaps": "fcs/flaps-rad",
    "speed_brake": "fcs/speed-brake",
    "engine_throttle": "propulsion/engine-throttle",
}
FACTORS = {
    "p_hat": ("aero/bi2vel", "velocities/p-aero-rad_sec"),
    "q_hat": ("aero/ci2vel", "velocities/q-aero-rad_sec"),
    "r_hat": ("aero/bi2vel", "velocities/r-aero-rad_sec"),
    "alpha_dot_hat": ("aero/ci2vel", "aero/alphadot-rad_sec"),
    "beta_dot_hat": ("aero/bi2vel", "aero/betadot-rad_sec"),
}
AXES = [("DRAG", "c_drag", "drag_factor", None), ("SIDE", "c_side", "side_factor", None),
        ("LIFT", "c_lift", "lift_factor", None), ("ROLL", "c_roll", "roll_factor", "metrics/bw-ft"),
        ("PITCH", "c_pitch", "pitch_factor", "metrics/cbarw-ft"), ("YAW", "c_yaw", "yaw_factor", "metrics/bw-ft")]

# What the check records, with JSBSim's property and the factor to the recorder's unit.
RECORDED = [
    ("geo.latitude", "deg", "position/lat-geod-deg", 1.0),
    ("geo.longitude", "deg", "position/long-gc-deg", 1.0),
    ("geo.altitude", "m", "position/h-sl-meters", 1.0),
    ("body.yaw", "deg", "attitude/psi-deg", 1.0),
    ("body.pitch", "deg", "attitude/theta-deg", 1.0),
    ("body.roll", "deg", "attitude/phi-deg", 1.0),
    ("aero.airspeed", "m/s", "velocities/vtrue-fps", FT),
    ("aero.alpha", "deg", "aero/alpha-deg", 1.0),
    ("aero.beta", "deg", "aero/beta-deg", 1.0),
    ("state.angular_velocity.x", "deg/s", "velocities/pi-rad_sec", 180 / math.pi),
    ("state.angular_velocity.y", "deg/s", "velocities/qi-rad_sec", 180 / math.pi),
    ("state.angular_velocity.z", "deg/s", "velocities/ri-rad_sec", 180 / math.pi),
    ("engine.magnitude", "N", "propulsion/thrust-lbs", LBF),
    ("vehicle.fuel.mass", "kg", "inertia/pointmass-weight-lbs[0]", LB),
]


def read_jsonc(path):
    """JSON with comments: the comments outside strings are dropped."""
    text = open(path, encoding="utf-8").read()
    out, i, in_string = [], 0, False
    while i < len(text):
        c = text[i]
        if in_string:
            out.append(c)
            if c == "\\":
                out.append(text[i + 1])
                i += 1
            elif c == '"':
                in_string = False
        elif c == '"':
            in_string = True
            out.append(c)
        elif text.startswith("//", i):
            i = text.find("\n", i) - 1
        elif text.startswith("/*", i):
            i = text.find("*/", i) + 1
        else:
            out.append(c)
        i += 1
    return json.loads("".join(out))


def read_table(definition, folder=TEMPLATE):
    """A table of the vehicle file in `folder`: (axes, values with the last axis fastest)."""
    table = definition["table"]
    if isinstance(table, dict):
        return table["axes"], table["values"]
    path = os.path.join(folder, table)
    if path.endswith(".json"):
        t = read_jsonc(path)
        return t["axes"], t["values"]
    rows = [r for r in csv.reader(open(path, encoding="utf-8")) if r and not r[0].lstrip().startswith("#")]
    first = [float(r[0]) for r in rows[1:]]
    if len(rows[0]) == 2 and not rows[0][1].strip().lstrip("-").replace(".", "", 1).isdigit():
        # Two columns, the input's and the table's, named in the first row.
        return [first], [float(r[1]) for r in rows[1:]]
    columns = [float(x) for x in rows[0][1:]]
    return [first, columns], [float(x) for r in rows[1:] for x in r[1:]]


def table_xml(axes, values, inputs, indent, properties=None):
    pad = " " * indent
    names = [(properties or PROPERTIES)[i] for i in inputs]
    lines = [pad + "<table>"]
    if len(axes) == 1:
        lines.append(pad + f"  <independentVar>{names[0]}</independentVar>")
        lines.append(pad + "  <tableData>")
        lines += [pad + f"    {x!r} {v!r}" for x, v in zip(axes[0], values)]
        lines.append(pad + "  </tableData>")
    else:
        for name, lookup in zip(names, ("row", "column", "table")):
            lines.append(pad + f'  <independentVar lookup="{lookup}">{name}</independentVar>')
        slices = axes[2] if len(axes) == 3 else [None]
        for k, b in enumerate(slices):
            lines.append(pad + ("  <tableData>" if b is None else f'  <tableData breakPoint="{b!r}">'))
            lines.append(pad + "        " + " ".join(repr(x) for x in axes[1]))
            for i, x in enumerate(axes[0]):
                if b is None:
                    row = values[i * len(axes[1]):(i + 1) * len(axes[1])]
                else:
                    n2 = len(axes[2])
                    row = [values[(i * len(axes[1]) + j) * n2 + k] for j in range(len(axes[1]))]
                lines.append(pad + f"    {x!r} " + " ".join(repr(v) for v in row))
            lines.append(pad + "  </tableData>")
    lines.append(pad + "</table>")
    return lines


def term_xml(axis_name, term, variables, length, factor_value, folder=TEMPLATE, properties=None, factors=None):
    """A term of a sum, "name" or "factor * name", as a JSBSim function in pounds or foot-pounds:
    the template's tables in `folder`, its inputs and factors as JSBSim's `properties` and
    `factors` (this script's by default)."""
    properties = properties or PROPERTIES
    factors = factors or FACTORS
    parts = [p.strip() for p in term.split("*")]
    factor, name = (None, parts[0]) if len(parts) == 1 else (parts[0], parts[1])
    if factor not in factors and factor not in properties and factor is not None:
        factor, name = name, factor
    lines = [f'      <function name="aero/{axis_name.lower()}/{name}">', "        <product>",
             "          <property>aero/qbar-psf</property>", "          <property>metrics/Sw-sqft</property>"]
    if length:
        lines.append(f"          <property>{length}</property>")
    lines.append(f"          <value>{factor_value!r}</value>")
    if factor in factors:
        lines += [f"          <property>{p}</property>" for p in factors[factor]]
    elif factor is not None:
        lines.append(f"          <property>{properties[factor]}</property>")
    definition = variables[name]
    if isinstance(definition, (int, float)):
        lines.append(f"          <value>{float(definition)!r}</value>")
    else:
        axes, values = read_table(definition, folder)
        lines += table_xml(axes, values, definition["inputs"], 10, properties)
    lines += ["        </product>", "      </function>"]
    return lines


def time_table(points, indent):
    pad = " " * indent
    return ([pad + "<table>", pad + "  <independentVar>simulation/sim-time-sec</independentVar>", pad + "  <tableData>"]
            + [pad + f"    {float(t)!r} {float(v)!r}" for t, v in points] + [pad + "  </tableData>", pad + "</table>"])


def aircraft_xml(vehicle):
    v = vehicle["setup"]["variables"]
    aero = vehicle["setup"]["models"]["aerodynamics"]
    parameters = {k: p["value"] for k, p in vehicle["parameters"].items()}
    fuel = vehicle["setup"]["vehicle"]["parts"]["fuel"]["mass"]["initial"]

    def location(name, x, z, unit="M"):
        return [f'    <location name="{name}" unit="{unit}"><x>{x!r}</x><y>0.0</y><z>{z!r}</z></location>' if name else
                f'      <location unit="{unit}"><x>{x!r}</x><y>0.0</y><z>{z!r}</z></location>']

    x = ['<?xml version="1.0"?>',
         "<!-- The starting aircraft of Rigg's template aircraft.tables, a made-up jet trainer, written",
         "     by tests/jsbsim/make_check_case.py from the template's vehicle file. -->",
         '<fdm_config name="trainer" version="2.0" release="ALPHA">',
         "  <metrics>",
         f'    <wingarea unit="M2">{float(vehicle["setup"]["vehicle"]["reference_area"])!r}</wingarea>',
         f'    <wingspan unit="M">{float(aero["reference_span"])!r}</wingspan>',
         f'    <chord unit="M">{float(aero["reference_chord"])!r}</chord>']
    x += location("AERORP", float(v["aero_station"]), float(v["aero_waterline"]))
    x += location("EYEPOINT", 0.0, 0.0) + location("VRP", 0.0, 0.0)
    x += ["  </metrics>",
          # The products of inertia as the template's: positive for the integral of x z dm.
          '  <mass_balance negated_crossproduct_inertia="false">',
          f'    <ixx unit="KG*M2">{float(v["empty_ixx"])!r}</ixx>',
          f'    <iyy unit="KG*M2">{float(v["empty_iyy"])!r}</iyy>',
          f'    <izz unit="KG*M2">{float(v["empty_izz"])!r}</izz>',
          f'    <ixz unit="KG*M2">{float(v["empty_ixz"])!r}</ixz>',
          f'    <emptywt unit="KG">{float(v["empty_mass"])!r}</emptywt>']
    x += location("CG", float(v["empty_cg_station"]), float(v["empty_cg_waterline"]))
    x += ['    <pointmass name="fuel">', f'      <weight unit="KG">{float(fuel)!r}</weight>']
    x += location(None, float(v["fuel_station"]), float(v["fuel_waterline"]))
    x += ["    </pointmass>", "  </mass_balance>", "  <ground_reactions/>", "  <propulsion/>"]

    # The controls, the engine's lag and the fuel it burns.
    x += ['  <system name="controls and engine">']
    for name in ("elevator", "aileron", "rudder", "throttle"):
        x.append(f'    <property value="0">fcs/{name}-trim</property>')
    x.append('    <channel name="controls">')
    for name, prop in (("elevator", "fcs/elevator-rad"), ("aileron", "fcs/aileron-rad"),
                       ("rudder", "fcs/rudder-rad"), ("throttle", "fcs/throttle")):
        x += [f'      <fcs_function name="fcs/{name}-input">', "        <function>"]
        x += time_table(MANOEUVRE[name + "_input"], 10)
        x += ["        </function>", "      </fcs_function>",
              f'      <summer name="{prop}">', f"        <input>fcs/{name}-trim</input>",
              f"        <input>fcs/{name}-input</input>", "      </summer>"]
    for name, prop in (("flaps", "fcs/flaps-rad"), ("speed_brake", "fcs/speed-brake")):
        x += [f'      <fcs_function name="{prop}">', "        <function>"]
        x += time_table(MANOEUVRE[name], 10)
        x += ["        </function>", "      </fcs_function>"]
    tau = float(v["engine_time_constant"])
    # The engine lags behind the throttle, from the trim: the lag, being linear, is the trim and
    # the lagged input, and JSBSim's filters start at zero.
    x += ["    </channel>", '    <channel name="engine">',
          '      <lag_filter name="propulsion/engine-lag">', "        <input>fcs/throttle-input</input>",
          f"        <c1>{1.0 / tau!r}</c1>", "      </lag_filter>",
          '      <summer name="propulsion/engine-throttle">', "        <input>fcs/throttle-trim</input>",
          "        <input>propulsion/engine-lag</input>", "      </summer>",
          '      <fcs_function name="propulsion/fuel-flow-kg_sec">', "        <function>"]
    axes, values = read_table(v[v["fuel_flow"]])
    x += table_xml(axes, values, v[v["fuel_flow"]]["inputs"], 10)
    x += ["        </function>", "      </fcs_function>",
          '      <integrator name="propulsion/fuel-burned-kg">', "        <input>propulsion/fuel-flow-kg_sec</input>",
          "        <c1>1</c1>", "      </integrator>",
          '      <fcs_function name="propulsion/fuel-lbs">', "        <function>", "          <quotient>",
          "            <difference>", f"              <value>{float(fuel)!r}</value>",
          "              <property>propulsion/fuel-burned-kg</property>", "            </difference>",
          f"            <value>{LB!r}</value>", "          </quotient>", "        </function>",
          "        <output>inertia/pointmass-weight-lbs[0]</output>", "      </fcs_function>",
          "    </channel>", "  </system>"]

    # The thrust, along the body x axis.
    axes, values = read_table(v[v["thrust"]])
    x += ["  <external_reactions>", '    <force name="engine" frame="BODY">', '      <function name="propulsion/thrust-lbs">', "        <product>",
          f"          <value>{parameters['thrust_factor'] / LBF!r}</value>"]
    x += table_xml(axes, values, v[v["thrust"]]["inputs"], 10)
    x += ["        </product>", "      </function>"]
    x += location(None, float(v["thrust_station"]), float(v["thrust_waterline"]))
    x += ["      <direction><x>1</x><y>0</y><z>0</z></direction>", "    </force>", "  </external_reactions>"]

    # The aerodynamics: each sum's terms.
    x.append("  <aerodynamics>")
    for axis_name, slot, factor, length in AXES:
        x.append(f'    <axis name="{axis_name}">')
        for term in v[slot].split("+"):
            x += term_xml(axis_name, term.strip(), v, length, float(parameters[factor]))
        x.append("    </axis>")
    x += ["  </aerodynamics>", "</fdm_config>"]
    return "\n".join(x) + "\n"


def scenario(vehicle):
    """The check scenario: the starting scenario's flight, with the manoeuvre."""
    inputs = {name: {"table": {"axes": [[float(t) for t, _ in points]], "values": [float(v) for _, v in points]},
                     "inputs": ["time"], "out_of_range": "clamp"} for name, points in MANOEUVRE.items()}
    return {
        "format_version": 1,
        "description": "Check case: the jet trainer through a manoeuvre with every control, against JSBSim",
        "vehicle": {"file": "../vehicle.jsonc", "inputs": inputs},
        "run": {"central_body": "earth", "integration_frame": "earth_inertial"},
        "setup": {
            "variables": {"pitch0": {"initial": 0.03}},
            "models": {"gravity": {"type": "j2"}, "atmosphere": {"type": "us1976"}},
            "initial_state": {
                "position": {"geodetic": {"latitude": {"value": LATITUDE, "unit": "deg"},
                                          "longitude": {"value": LONGITUDE, "unit": "deg"}, "altitude": ALTITUDE}},
                "velocity": {"ned": [SPEED, 0.0, 0.0]},
                "attitude": {"euler": {"yaw": 0.0, "pitch": "pitch0", "roll": 0.0}},
                "angular_velocity": {"ned": [0, 0, 0]}},
            "trim": {"adjust": ["elevator_trim", "throttle_trim", "pitch0", "engine_lag"],
                     "zero": ["aero.airspeed_rate", "aero.alpha_rate", "motion.angular_acceleration.y", "engine_settling"]},
            "integrator": {"rtol": 1e-10, "atol": 1e-8},
            "record": {"check": {"variables": ["time"] + [name for name, _, _, _ in RECORDED[:9]]
                                 + ["state.angular_velocity", "engine.magnitude", "vehicle.fuel.mass",
                                    "elevator_trim", "throttle_trim"],
                                 "units": {name: unit for name, unit, _, _ in RECORDED if unit in ("deg", "deg/s")
                                           and not name.startswith("state.")} | {"state.angular_velocity": "deg/s"},
                                 "every": 1.0}},
            "stop": f"time >= {STOP:g}"}}


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    flukt = sys.argv[1]
    vehicle = read_jsonc(os.path.join(TEMPLATE, "vehicle.jsonc"))
    folder = os.path.join(HERE, "aircraft", "trainer")
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, "trainer.xml"), "w", encoding="utf-8", newline="\n") as f:
        f.write(aircraft_xml(vehicle))
    os.makedirs(os.path.join(HERE, "checks"), exist_ok=True)
    check = scenario(vehicle)
    header = ("// Check case of the template aircraft.tables against JSBSim (tests/jsbsim/README.md): the\n"
              "// starting jet trainer, trimmed in level flight, through a doublet of each surface, a step of the\n"
              "// throttle, the speed brake and the flaps. jsbsim_reference.csv is JSBSim 1.3.3's flight of the\n"
              "// same aircraft from the same state, made by tests/jsbsim/make_check_case.py.\n")
    with open(os.path.join(HERE, "checks", "jsbsim.jsonc"), "w", encoding="utf-8", newline="\n") as f:
        f.write(header + json.dumps(check, indent=2) + "\n")

    # Flukt's flight, in a copy of the template's starting files: its trim, and its results to
    # compare with.
    work = tempfile.mkdtemp()
    try:
        for name in ("vehicle.jsonc", "data"):
            source = os.path.join(TEMPLATE, name)
            (shutil.copytree if os.path.isdir(source) else shutil.copy)(source, os.path.join(work, name))
        os.makedirs(os.path.join(work, "checks"))
        shutil.copy(os.path.join(HERE, "checks", "jsbsim.jsonc"), os.path.join(work, "checks"))
        subprocess.run([flukt, "run", os.path.join(work, "checks", "jsbsim.jsonc"), "--all", "--out", work], check=True,
                       stdout=subprocess.DEVNULL)
        data = json.load(open(os.path.join(work, "check.json"), encoding="utf-8"))["data"]
    finally:
        shutil.rmtree(work)
    flukts = [{name: values[k] for name, values in data.items()} for k in range(len(data["time"]))]
    start = flukts[0]
    print(f"Flukt's trim: elevator {start['elevator_trim']:.6f} rad, throttle {start['throttle_trim']:.6f}, "
          f"pitch {start['body.pitch']:.6f} deg")

    # JSBSim's flight from the same state: the trim's controls and pitch, and turning with the
    # local horizon, as Flukt's initial state says (JSBSim's initial rates are relative to the
    # Earth).
    fdm = jsbsim.FGFDMExec(HERE, None)
    fdm.set_debug_level(0)
    fdm.set_dt(1.0 / STEPS_PER_SECOND)  # Before the model: its filters and integrators take the step as they load.
    fdm.load_model("trainer")
    for name, kind in INTEGRATORS.items():
        fdm["simulation/integrator/" + name] = kind
    a, e2 = 6378137.0, 6.69437999014e-3
    lat = math.radians(LATITUDE)
    meridian_radius = a * (1 - e2) / (1 - e2 * math.sin(lat) ** 2) ** 1.5
    pitch = math.radians(start["body.pitch"])
    fdm["ic/lat-geod-deg"] = LATITUDE
    fdm["ic/long-gc-deg"] = LONGITUDE
    fdm["ic/h-sl-ft"] = ALTITUDE / FT
    fdm["ic/vn-fps"] = SPEED / FT
    fdm["ic/ve-fps"] = 0.0
    fdm["ic/vd-fps"] = 0.0
    fdm["ic/psi-true-rad"] = 0.0
    fdm["ic/theta-rad"] = pitch
    fdm["ic/phi-rad"] = 0.0
    fdm["ic/p-rad_sec"] = 0.0
    fdm["ic/q-rad_sec"] = -SPEED / (meridian_radius + ALTITUDE)
    fdm["ic/r-rad_sec"] = 0.0
    fdm["fcs/elevator-trim"] = start["elevator_trim"]
    fdm["fcs/throttle-trim"] = start["throttle_trim"]
    fdm.run_ic()
    jsbsims = []
    step = 0
    while True:
        t = step / STEPS_PER_SECOND
        if step % STEPS_PER_SECOND == 0:
            row = {"time": t}
            for name, unit, prop, scale in RECORDED:
                row[name] = fdm[prop] * scale
            row["body.yaw"] = (row["body.yaw"] + 180.0) % 360.0 - 180.0
            jsbsims.append(row)
            if step == 0:
                print("JSBSim's accelerations at the trimmed state: u' %.2e, w' %.2e m/s^2, q' %.2e rad/s^2"
                      % (fdm["accelerations/udot-ft_sec2"] * FT, fdm["accelerations/wdot-ft_sec2"] * FT,
                         fdm["accelerations/qdot-rad_sec2"]))
        if t >= STOP - 1e-9:
            break
        fdm.run()
        step += 1

    columns = ["time"] + [name for name, _, _, _ in RECORDED]
    units = ["s"] + [unit for _, unit, _, _ in RECORDED]
    with open(os.path.join(HERE, "checks", "jsbsim_reference.csv"), "w", encoding="utf-8", newline="\n") as f:
        f.write("# JSBSim 1.3.3's flight of the template aircraft.tables' starting aircraft (tests/jsbsim/README.md)\n")
        f.write("# units: " + ",".join(units) + "\n")
        f.write(",".join(columns) + "\n")
        for row in jsbsims:
            f.write(",".join(repr(round(row[c], 9) + 0.0) for c in columns) + "\n")

    print("The largest differences, Flukt less JSBSim:")
    for name in columns[1:]:
        k = max(range(len(jsbsims)), key=lambda k: abs(flukts[k][name] - jsbsims[k][name]))
        print(f"  {name:26s} {flukts[k][name] - jsbsims[k][name]:+.3e} at {jsbsims[k]['time']:g} s")


if __name__ == "__main__":
    main()
