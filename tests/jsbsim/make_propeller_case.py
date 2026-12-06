"""Makes the JSBSim check cases of the template aircraft.propeller (README.md, "The propeller aircraft").

The template's starting aircraft, a made-up four-seater with a constant-speed propeller, is
written as a JSBSim aircraft from its vehicle file, term by term, with JSBSim's own propeller and
contact points, and flown by JSBSim from the state that Flukt's trim finds. The script writes,
into the folder it is in:

- aircraft/fourseater/fourseater.xml, and its motor and propeller in aircraft/fourseater/Engines;
- checks/propeller_governed.jsonc and checks/propeller_fixed.jsonc: the check scenarios in the
  air, the propeller governed and with its pitch fixed;
- checks/propeller_ground.jsonc: the check scenario on the ground, a run-up against the brakes
  and a takeoff run to 30 m/s;
- checks/propeller_<case>_reference.csv: JSBSim's flights at the checks' times.

Run it with Flukt's command-line program, which it runs to trim the aircraft:
    python tests/jsbsim/make_propeller_case.py <flukt program>
It needs JSBSim 1.3.3 (pip install jsbsim==1.3.3).
"""

import json
import math
import os
import shutil
import subprocess
import sys
import tempfile

import jsbsim

import make_check_case as common

HERE = os.path.dirname(os.path.abspath(__file__))
TEMPLATE = os.path.join(HERE, "..", "..", "templates", "aircraft.propeller")

FT, LBF, LB = common.FT, common.LBF, common.LB
INCH = 0.0254

# Where the cases fly. In the air: the starting scenario's level flight at 1500 m and 60 m/s,
# heading north off Bergen, the propeller governed at 2500 rpm. On the ground: the starting
# takeoff's runway, 50 m above the ellipsoid, at rest on the struts with the brakes on and the
# throttle full, as Flukt's aircraft settles there.
FLIGHT = {"latitude": 60.4, "longitude": 4.9, "altitude": 1500.0, "speed": 60.0, "stop": 110.0, "every": 1.0}
GROUND = {"latitude": 60.29, "longitude": 5.22, "altitude": 51.053, "speed": 0.0, "terrain": 50.0,
          "pitch": -0.04085, "roll": -0.00133, "stop": 17.0, "every": 0.5}
LEVER = 0.6667

# JSBSim's propeller cannot be given a speed to start at: it starts at rest. JSBSim turns it
# with the aircraft held where it starts (its integrators off) for this long first, until it has
# settled at the trimmed state; then the aircraft flies.
SPIN_UP = 60.0
STARTER = 20000.0  # W, below 600 rpm while held

STEPS_PER_SECOND = common.STEPS_PER_SECOND
INTEGRATORS = common.INTEGRATORS

# The pilot's inputs, the same in both: a number, a table over time as (time, value) points, or
# the heading hold below.
#
# In the air, a doublet of each surface in turn, a step of the throttle, the propeller lever
# forward and back, and the flaps down.
MANOEUVRE = {
    "elevator_input": [(0, 0), (5, 0), (5.2, -0.02), (5.8, -0.02), (6.2, 0.02), (6.8, 0.02), (7, 0)],
    "aileron_input": [(0, 0), (15, 0), (15.2, 0.03), (15.8, 0.03), (16.2, -0.03), (16.8, -0.03), (17, 0)],
    "rudder_input": [(0, 0), (25, 0), (25.2, 0.03), (25.8, 0.03), (26.2, -0.03), (26.8, -0.03), (27, 0)],
    "throttle_input": [(0, 0), (35, 0), (35.5, 0.15), (50, 0.15), (50.5, 0)],
    "propeller_lever": [(0, LEVER), (60, LEVER), (61, 1.0), (75, 1.0), (76, LEVER)],
    "flaps": [(0, 0), (85, 0), (88, 0.17)],
}
# On the ground, the starting takeoff's: the throttle full (the trimmed 0.7 and 0.3 more), the
# propeller lever forward, the flaps at 0.17 rad, the stick neutral; the brakes let go at 5 s;
# and the rudder, which steers the nose wheel, holding the heading. The heading hold is the
# takeoff's controller without its integral, the rudder 2 per radian of yaw and 0.5 per rad/s of
# the yaw rate; the rudder is positive trailing edge left.
HEADING_HOLD = {"yaw": 2.0, "rate": 0.5}
GROUND_RUN = {
    "elevator_input": 0.0, "aileron_input": 0.0, "rudder_input": HEADING_HOLD, "throttle_input": 0.3,
    "propeller_lever": 1.0, "flaps": 0.17,
    "brake_left": [(0, 1), (5, 1), (5.5, 0)], "brake_right": [(0, 1), (5, 1), (5.5, 0)],
}
# The vehicle's inputs as JSBSim's properties, which the script sets at each step.
INPUTS = {
    "elevator_input": "fcs/elevator-input", "aileron_input": "fcs/aileron-input", "rudder_input": "fcs/rudder-input",
    "throttle_input": "fcs/throttle-input", "propeller_lever": "fcs/advance-cmd-norm[0]", "flaps": "fcs/flaps-rad",
    "brake_left": "fcs/left-brake-cmd-norm", "brake_right": "fcs/right-brake-cmd-norm",
}

# The template's inputs and factors as JSBSim's properties: the airframe's, and the propeller's.
PROPERTIES = dict(common.PROPERTIES)
PROPERTIES.update({
    "gear": "gear/gear-pos-norm",
    "throttle": "fcs/throttle",
    "engine_speed": "propulsion/engine-speed-rad_sec",
})
FACTORS = dict(common.FACTORS)
FACTORS["slipstream"] = ("aero/slipstream",)

# What the checks record, with JSBSim's property and the factor to the recorder's unit. On the
# ground the angles of attack and sideslip are left out, since at rest there is no flow to have
# them; the struts' compressions are added.
PROPELLER = [
    ("propeller_speed", "rpm", "propulsion/engine/propeller-rpm", 1.0),
    ("blade_pitch", "rad", "propulsion/engine/blade-angle", math.pi / 180),
    ("propeller.thrust", "N", "propulsion/engine/thrust-lbs", LBF),
    ("vehicle.fuel.mass", "kg", "inertia/pointmass-weight-lbs[0]", LB),
]
FLIGHT_RECORDED = common.RECORDED[:12] + PROPELLER
GROUND_RECORDED = common.RECORDED[:7] + common.RECORDED[9:12] + PROPELLER


def number(variables, value):
    """A slot's number, following a variable it names."""
    while isinstance(value, str):
        value = variables[value]
    return float(value)


def interpolate(points, t):
    """A table over time at `t`, linear between its points and held beyond them."""
    if t <= points[0][0]:
        return float(points[0][1])
    for (t0, v0), (t1, v1) in zip(points, points[1:]):
        if t <= t1:
            return float(v1) if t1 == t0 else v0 + (v1 - v0) * (t - t0) / (t1 - t0)
    return float(points[-1][1])


def location(x, y, z, indent=4):
    pad = " " * indent
    return [pad + f'<location unit="M"><x>{x!r}</x><y>{y!r}</y><z>{z!r}</z></location>']


def wheels(vehicle):
    """The names of the wheels, in the order of JSBSim's contact points."""
    return [name for name, model in vehicle["setup"]["models"].items()
            if model.get("type") == "landing_gear" and model.get("kind", "wheel") == "wheel"]


def contacts_xml(vehicle):
    """The contact points as JSBSim's: a wheel as a BOGEY, a skid as a STRUCTURE."""
    v = vehicle["setup"]["variables"]
    x = ["  <ground_reactions>"]
    steering = []
    index = -1
    for name, model in vehicle["setup"]["models"].items():
        if model.get("type") != "landing_gear":
            continue
        index += 1
        wheel = model.get("kind", "wheel") == "wheel"

        def slot(s):
            return number(v, v[f"{name}_{s}"])

        friction = slot("friction")
        x += [f'    <contact type="{"BOGEY" if wheel else "STRUCTURE"}" name="{name}">']
        x += location(slot("station"), slot("buttline"), slot("waterline"), 6)
        x += [f"      <static_friction>{friction!r}</static_friction>",
              f"      <dynamic_friction>{friction!r}</dynamic_friction>",
              f'      <spring_coeff unit="N/M">{slot("stiffness")!r}</spring_coeff>',
              f'      <damping_coeff unit="N/M/SEC">{slot("damping")!r}</damping_coeff>',
              f'      <damping_coeff_rebound unit="N/M/SEC">{slot("rebound_damping")!r}</damping_coeff_rebound>']
        if wheel:
            brake = {0: "NONE", "brake_left": "LEFT", "brake_right": "RIGHT"}[model["brake"]]
            cornering = slot("cornering")

            # The tyre's side force over the slip angle (JSBSim's, in degrees): Flukt's tyre once
            # its relaxation length has rolled by, C tan(a) / (1 + C |tan(a)| / mu) of the load,
            # in steps fine enough near zero to follow its slope there.
            def side(degrees):
                t = math.tan(math.radians(degrees))
                return cornering * t / (1.0 + cornering * t / friction)

            slips = [0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 45.0]
            curve = ([(-90.0, -friction)] + [(-a, -side(a)) for a in reversed(slips)] + [(0.0, 0.0)]
                     + [(a, side(a)) for a in slips] + [(90.0, friction)])
            x += [f"      <rolling_friction>{slot('rolling_friction')!r}</rolling_friction>",
                  f"      <brake_group>{brake}</brake_group>",
                  # Steered by the FCS below, through fcs/steer-pos-deg.
                  f'      <max_steer unit="DEG">{90.0 if slot("steering") else 0.0!r}</max_steer>',
                  "      <retractable>0</retractable>",
                  '      <table name="CORNERING_COEFF" type="internal">', "        <tableData>"]
            x += [f"          {a!r} {c!r}" for a, c in curve]
            x += ["        </tableData>", "      </table>"]
            if slot("steering"):
                steering.append((index, slot("steering")))
        x += ["    </contact>"]
    x += ["  </ground_reactions>"]
    return x, steering


def propeller_xml(vehicle):
    v = vehicle["setup"]["variables"]
    rotor = vehicle["setup"]["vehicle"]["rotors"]["propeller"]
    rpm = 30.0 / math.pi

    def grid(name, definition):
        assert definition["inputs"] == ["vehicle.propeller.advance_ratio", "blade_pitch"], definition["inputs"]
        axes, values = common.read_table(definition, TEMPLATE)
        ratios, pitches = axes
        lines = [f'  <table name="{name}" type="internal">', "    <tableData>",
                 "            " + " ".join(repr(math.degrees(p)) for p in pitches)]
        for i, j in enumerate(ratios):
            lines.append(f"      {float(j)!r} " + " ".join(repr(float(c)) for c in values[i * len(pitches):(i + 1) * len(pitches)]))
        lines += ["    </tableData>", "  </table>"]
        return lines

    x = ['<?xml version="1.0"?>',
         "<!-- The propeller of Rigg's template aircraft.propeller's starting aircraft, written by",
         "     tests/jsbsim/make_propeller_case.py from its vehicle file: its blade angles in degrees.",
         "     Version 1.1 gives the gyroscopic moment the sign of JSBSim's later propellers, and of",
         "     Flukt's rotor. -->",
         '<propeller version="1.1" name="propeller">',
         f'  <ixx unit="KG*M2">{float(rotor["inertia"])!r}</ixx>',
         f'  <diameter unit="M">{float(rotor["diameter"])!r}</diameter>',
         "  <numblades>2</numblades>",
         f"  <gearratio>{number(v, v['gear_ratio'])!r}</gearratio>",
         f"  <minpitch>{math.degrees(number(v, v['min_pitch']))!r}</minpitch>",
         f"  <maxpitch>{math.degrees(number(v, v['max_pitch']))!r}</maxpitch>",
         f"  <minrpm>{number(v, v['governor_min_speed']) * rpm!r}</minrpm>",
         f"  <maxrpm>{number(v, v['governor_max_speed']) * rpm!r}</maxrpm>"]
    x += grid("C_THRUST", v[v["thrust_coefficient"]]) + grid("C_POWER", v[v["power_coefficient"]])
    x += ["</propeller>"]
    return "\n".join(x) + "\n"


def motor_xml(power):
    return "\n".join([
        '<?xml version="1.0"?>',
        "<!-- The engine of Rigg's template aircraft.propeller's starting aircraft: JSBSim's electric",
        "     motor, whose throttle the aircraft's FCS sets at each step so that it gives the power of",
        "     the template's table; its power at full throttle is the table's largest. -->",
        '<electric_engine name="motor">',
        f'  <power unit="WATTS">{power!r}</power>',
        "</electric_engine>"]) + "\n"


def table_function(name, definition, indent, scale=None, output=None):
    pad = " " * indent
    axes, values = common.read_table(definition, TEMPLATE)
    x = [pad + f'<fcs_function name="{name}">', pad + "  <function>"]
    if scale is None:
        x += common.table_xml(axes, values, definition["inputs"], indent + 4, PROPERTIES)
    else:
        x += [pad + "    <product>", pad + f"      <value>{scale!r}</value>"]
        x += common.table_xml(axes, values, definition["inputs"], indent + 6, PROPERTIES)
        x.append(pad + "    </product>")
    x.append(pad + "  </function>")
    if output:
        x.append(pad + f"  <output>{output}</output>")
    x.append(pad + "</fcs_function>")
    return x


def aircraft_xml(vehicle, power):
    v = vehicle["setup"]["variables"]
    aero = vehicle["setup"]["models"]["aerodynamics"]
    parameters = {k: p["value"] for k, p in vehicle["parameters"].items()}
    parts = vehicle["setup"]["vehicle"]["parts"]
    fuel = parts["fuel"]["mass"]["initial"]
    rotor = vehicle["setup"]["vehicle"]["rotors"]["propeller"]

    def slot(name):
        return number(v, v[name])

    x = ['<?xml version="1.0"?>',
         "<!-- The starting aircraft of Rigg's template aircraft.propeller, a made-up four-seater, written",
         "     by tests/jsbsim/make_propeller_case.py from the template's vehicle file. The pilot's",
         "     inputs (fcs/*-input, the propeller lever, the flaps and the brakes) are set by the",
         "     script at each step. -->",
         '<fdm_config name="fourseater" version="2.0" release="ALPHA">',
         "  <metrics>",
         f'    <wingarea unit="M2">{float(vehicle["setup"]["vehicle"]["reference_area"])!r}</wingarea>',
         f'    <wingspan unit="M">{float(aero["reference_span"])!r}</wingspan>',
         f'    <chord unit="M">{float(aero["reference_chord"])!r}</chord>',
         f'    <location name="AERORP" unit="M"><x>{slot("aero_station")!r}</x><y>0.0</y><z>{slot("aero_waterline")!r}</z></location>',
         '    <location name="EYEPOINT" unit="M"><x>0.0</x><y>0.0</y><z>0.0</z></location>',
         '    <location name="VRP" unit="M"><x>0.0</x><y>0.0</y><z>0.0</z></location>',
         "  </metrics>",
         '  <mass_balance negated_crossproduct_inertia="false">',
         f'    <ixx unit="KG*M2">{slot("empty_ixx")!r}</ixx>',
         f'    <iyy unit="KG*M2">{slot("empty_iyy")!r}</iyy>',
         f'    <izz unit="KG*M2">{slot("empty_izz")!r}</izz>',
         f'    <ixz unit="KG*M2">{slot("empty_ixz")!r}</ixz>',
         f'    <emptywt unit="KG">{slot("empty_mass")!r}</emptywt>',
         f'    <location name="CG" unit="M"><x>{slot("empty_cg_station")!r}</x><y>0.0</y><z>{slot("empty_cg_waterline")!r}</z></location>',
         '    <pointmass name="fuel">', f'      <weight unit="KG">{float(fuel)!r}</weight>']
    x += location(slot("fuel_station"), 0.0, slot("fuel_waterline"), 6)
    x += ["    </pointmass>", "  </mass_balance>"]
    contacts, steering = contacts_xml(vehicle)
    x += contacts

    # The motor and JSBSim's propeller, on the template's shaft: tilted down by shaft_down (a
    # negative pitch of the thruster) and to the right by shaft_right.
    hub = (slot("propeller_station"), slot("propeller_buttline"), slot("propeller_waterline"))
    x += ["  <propulsion>", '    <engine file="motor">',
          '      <thruster file="propeller">',
          f"        <sense>{slot('propeller_sense')!r}</sense>",
          f"        <p_factor>{slot('p_factor') / INCH!r}</p_factor>"]
    x += location(*hub, 8)
    x += [f'        <orient unit="DEG"><pitch>{-math.degrees(slot("shaft_down"))!r}</pitch><roll>0.0</roll>'
          f'<yaw>{math.degrees(slot("shaft_right"))!r}</yaw></orient>',
          "      </thruster>", "    </engine>", "  </propulsion>"]

    # The controls: each the trim plus the pilot's input.
    x += ['  <system name="controls, motor and fuel">']
    for name in ("elevator", "aileron", "rudder", "throttle"):
        x += [f'    <property value="0">fcs/{name}-trim</property>', f'    <property value="0">fcs/{name}-input</property>']
    x += ['    <property value="0">fcs/flaps-rad</property>', '    <property value="1">propulsion/held</property>',
          '    <property value="0">fcs/heading-hold</property>', '    <channel name="controls">']
    # The ground case's heading hold, which the script switches on: the yaw rate is the body's
    # relative to inertial space, Flukt's state.angular_velocity.z, and the yaw from -180 to 180
    # degrees, as Flukt's body.yaw.
    x += ['      <fcs_function name="fcs/rudder-hold">', "        <function>", "          <product>",
          "            <property>fcs/heading-hold</property>", "            <sum>", "              <product>",
          f"                <value>{HEADING_HOLD['yaw']!r}</value>", "                <ifthen>",
          f"                  <gt><property>attitude/psi-rad</property><value>{math.pi!r}</value></gt>",
          f"                  <difference><property>attitude/psi-rad</property><value>{2 * math.pi!r}</value></difference>",
          "                  <property>attitude/psi-rad</property>", "                </ifthen>", "              </product>",
          f"              <product><value>{HEADING_HOLD['rate']!r}</value><property>velocities/ri-rad_sec</property></product>",
          "            </sum>", "          </product>", "        </function>", "      </fcs_function>"]
    for name, prop in (("elevator", "fcs/elevator-rad"), ("aileron", "fcs/aileron-rad"),
                       ("rudder", "fcs/rudder-rad"), ("throttle", "fcs/throttle")):
        x += [f'      <summer name="{prop}">', f"        <input>fcs/{name}-trim</input>",
              f"        <input>fcs/{name}-input</input>"]
        if name == "rudder":
            x.append("        <input>fcs/rudder-hold</input>")
        x.append("      </summer>")
    # The steered wheels turn with the rudder, the template's way: positive rudder (trailing
    # edge left) turns them left.
    for index, ratio in steering:
        x += [f'      <fcs_function name="fcs/steering-{index}">', "        <function>", "          <product>",
              f"            <value>{-math.degrees(ratio)!r}</value>", "            <property>fcs/rudder-rad</property>",
              "          </product>", "        </function>", f"        <output>fcs/steer-pos-deg[{index}]</output>",
              "      </fcs_function>"]
    x += ["    </channel>", '    <channel name="motor and fuel">',
          '      <fcs_function name="propulsion/engine-speed-rad_sec">', "        <function>", "          <product>",
          "            <property>propulsion/engine/propeller-rpm</property>",
          f"            <value>{slot('gear_ratio') * math.pi / 30.0!r}</value>",
          "          </product>", "        </function>", "      </fcs_function>"]
    # The motor's throttle, so that it gives the table's power at the engine's speed. The table
    # gives no power at rest, so while the aircraft is held a starter turns the propeller up to
    # 600 rpm, where the table's power takes it on to the governor's speed.
    x += table_function("propulsion/shaft-power-watts", v[v["engine_power"]], 6, float(parameters["power_factor"]))
    x += ['      <fcs_function name="propulsion/motor-throttle">', "        <function>", "          <quotient>",
          "            <sum>", "              <property>propulsion/shaft-power-watts</property>",
          "              <product>", "                <property>propulsion/held</property>",
          "                <lt><property>propulsion/engine/propeller-rpm</property><value>600</value></lt>",
          f"                <value>{STARTER!r}</value>", "              </product>", "            </sum>",
          f"            <value>{power!r}</value>",
          "          </quotient>", "        </function>", "        <output>fcs/throttle-pos-norm[0]</output>",
          "      </fcs_function>"]
    # The fuel, burned from the end of the spin-up.
    x += table_function("propulsion/fuel-flow-kg_sec", v[v["fuel_flow"]], 6)
    x += ['      <integrator name="propulsion/fuel-burned-kg">', "        <input>propulsion/fuel-flow-kg_sec</input>",
          "        <trigger>propulsion/held</trigger>", "        <c1>1</c1>", "      </integrator>",
          '      <fcs_function name="propulsion/fuel-lbs">', "        <function>", "          <quotient>",
          "            <difference>", f"              <value>{float(fuel)!r}</value>",
          "              <property>propulsion/fuel-burned-kg</property>", "            </difference>",
          f"            <value>{LB!r}</value>", "          </quotient>", "        </function>",
          "        <output>inertia/pointmass-weight-lbs[0]</output>", "      </fcs_function>",
          "    </channel>", "  </system>"]

    # The aerodynamics: the slipstream, from JSBSim's propeller, then each sum's terms. The
    # speed along the shaft is the advance ratio times the propeller's diameter and speed.
    diameter_ft = float(rotor["diameter"]) / FT
    x += ["  <aerodynamics>", '    <function name="aero/slipstream">', "      <quotient>", "        <product>",
          "          <value>4</value>", "          <property>propulsion/engine/prop-induced-velocity_fps</property>",
          "          <sum>", "            <product>", "              <property>propulsion/engine/advance-ratio</property>",
          "              <property>propulsion/engine/propeller-rpm</property>",
          f"              <value>{diameter_ft / 60.0!r}</value>", "            </product>",
          "            <property>propulsion/engine/prop-induced-velocity_fps</property>", "          </sum>",
          "        </product>", "        <pow>", "          <max>", "            <property>velocities/vt-fps</property>",
          f"            <value>{1.0 / FT!r}</value>", "          </max>", "          <value>2</value>", "        </pow>",
          "      </quotient>", "    </function>"]
    for axis_name, sum_slot, factor, length in common.AXES:
        x.append(f'    <axis name="{axis_name}">')
        for term in v[sum_slot].split("+"):
            x += common.term_xml(axis_name, term.strip(), v, length, float(parameters[factor]), TEMPLATE, PROPERTIES, FACTORS)
        x.append("    </axis>")
    x += ["  </aerodynamics>", "</fdm_config>"]
    return "\n".join(x) + "\n"


def flukt_input(value):
    """A pilot's input as the check scenario gives it to the vehicle."""
    if value is HEADING_HOLD:
        return f"{HEADING_HOLD['yaw']!r} * body.yaw + {HEADING_HOLD['rate']!r} * state.angular_velocity.z"
    if isinstance(value, list):
        return {"table": {"axes": [[float(t) for t, _ in value]], "values": [float(v) for _, v in value]},
                "inputs": ["time"], "out_of_range": "clamp"}
    return value


def record(recorded, every):
    """The check's recorder: the recorded quantities in their units, and the trimmed controls,
    which JSBSim starts from."""
    variables, units = ["time"], {}
    for name, unit, _, _ in recorded:
        if name.startswith("state.angular_velocity."):
            if "state.angular_velocity" not in variables:
                variables.append("state.angular_velocity")
                units["state.angular_velocity"] = "deg/s"
            continue
        variables.append(name)
        if unit in ("deg", "rpm"):
            units[name] = unit
    return {"variables": variables + ["elevator_trim", "throttle_trim", "aileron_trim", "rudder_trim"],
            "units": units, "every": every}


def position(case):
    return {"geodetic": {"latitude": {"value": case["latitude"], "unit": "deg"},
                         "longitude": {"value": case["longitude"], "unit": "deg"}, "altitude": case["altitude"]}}


def flight_scenario(fixed_pitch=None):
    """A check scenario in the air: the starting scenario's flight, with the manoeuvre; with
    `fixed_pitch`, the propeller's pitch fixed there."""
    vehicle = {"file": "../vehicle.jsonc", "inputs": {name: flukt_input(value) for name, value in MANOEUVRE.items()}}
    adjust = ["elevator_trim", "throttle_trim", "pitch0", "aileron_trim", "rudder_trim", "roll0", "propeller_speed",
              "blade_pitch"]
    zero = ["aero.airspeed_rate", "aero.alpha_rate", "motion.angular_acceleration.y", "motion.angular_acceleration.x",
            "motion.angular_acceleration.z", "aero.beta_rate", "vehicle.propeller.speed_rate", "governor_error"]
    if fixed_pitch is not None:
        vehicle["changes"] = {"variables": {"min_pitch": fixed_pitch, "max_pitch": fixed_pitch,
                                            "blade_pitch": {"initial": fixed_pitch}}}
        adjust.remove("blade_pitch")
        zero.remove("governor_error")
    return {
        "format_version": 1,
        "description": "Check case: the four-seater through a manoeuvre with every control, against JSBSim, "
                       + ("the propeller's pitch fixed" if fixed_pitch is not None else "the propeller governed"),
        "vehicle": vehicle,
        "run": {"central_body": "earth", "integration_frame": "earth_inertial"},
        "setup": {
            "variables": {"pitch0": {"initial": 0.0}, "roll0": {"initial": 0.0}},
            "models": {"gravity": {"type": "j2"}, "atmosphere": {"type": "us1976"}},
            "initial_state": {"position": position(FLIGHT), "velocity": {"ned": [FLIGHT["speed"], 0.0, 0.0]},
                              "attitude": {"euler": {"yaw": 0.0, "pitch": "pitch0", "roll": "roll0"}},
                              "angular_velocity": {"ned": [0, 0, 0]}},
            "trim": {"adjust": adjust, "zero": zero},
            "integrator": {"rtol": 1e-10, "atol": 1e-8},
            "record": {"check": record(FLIGHT_RECORDED, FLIGHT["every"])},
            "stop": f"time >= {FLIGHT['stop']:g}"}}


def ground_scenario(recorded):
    """The check scenario on the ground: the starting takeoff's run-up and run, to 30 m/s."""
    return {
        "format_version": 1,
        "description": "Check case: the four-seater's run-up against the brakes and takeoff run to 30 m/s, against JSBSim",
        "vehicle": {"file": "../vehicle.jsonc", "inputs": {name: flukt_input(value) for name, value in GROUND_RUN.items()}},
        "run": {"central_body": "earth", "integration_frame": "earth_inertial", "terrain": GROUND["terrain"]},
        "setup": {
            "models": {"gravity": {"type": "j2"}, "atmosphere": {"type": "us1976"}},
            "initial_state": {"position": position(GROUND), "velocity": {"ned": [0.0, 0.0, 0.0]},
                              "attitude": {"euler": {"yaw": 0.0, "pitch": GROUND["pitch"], "roll": GROUND["roll"]}},
                              "angular_velocity": {"earth": [0, 0, 0]}},
            # The propeller at the governor's speed, at full throttle.
            "trim": {"adjust": ["propeller_speed", "blade_pitch"],
                     "zero": ["vehicle.propeller.speed_rate", "governor_error"]},
            "integrator": {"rtol": 1e-10, "atol": 1e-8},
            "record": {"check": record(recorded, GROUND["every"])},
            "stop": f"time >= {GROUND['stop']:g}"}}


def flukt_flight(flukt, check_file):
    """Flukt's flight of a check scenario, in a copy of the template's starting files: its trim, and
    its results to compare with."""
    work = tempfile.mkdtemp()
    try:
        for name in ("vehicle.jsonc", "data"):
            source = os.path.join(TEMPLATE, name)
            (shutil.copytree if os.path.isdir(source) else shutil.copy)(source, os.path.join(work, name))
        os.makedirs(os.path.join(work, "checks"))
        shutil.copy(check_file, os.path.join(work, "checks"))
        subprocess.run([flukt, "run", os.path.join(work, "checks", os.path.basename(check_file)), "--all", "--out", work],
                       check=True, stdout=subprocess.DEVNULL)
        data = json.load(open(os.path.join(work, "check.json"), encoding="utf-8"))["data"]
    finally:
        shutil.rmtree(work)
    return [{name: values[k] for name, values in data.items()} for k in range(len(data["time"]))]


def jsbsim_flight(case, inputs, recorded, start, fixed_pitch=None):
    """JSBSim's flight of a case from the state Flukt's trim finds: the trim's controls and
    attitude, and in the air turning with the local horizon, as Flukt's initial state says
    (JSBSim's initial rates are relative to the Earth). The propeller is first spun up with the
    aircraft held there. The script sets the pilot's inputs before each step, from the state at
    its start, as Flukt's scenario gives them."""
    fdm = jsbsim.FGFDMExec(HERE, None)
    fdm.set_debug_level(0)
    fdm.set_dt(1.0 / STEPS_PER_SECOND)
    fdm.load_model("fourseater")
    a, e2 = 6378137.0, 6.69437999014e-3
    lat = math.radians(case["latitude"])
    meridian_radius = a * (1 - e2) / (1 - e2 * math.sin(lat) ** 2) ** 1.5
    pitch = math.radians(start["body.pitch"])
    roll = math.radians(start["body.roll"])
    horizon = -case["speed"] / (meridian_radius + case["altitude"])

    def initial_state():
        if "terrain" in case:
            fdm["ic/terrain-elevation-ft"] = case["terrain"] / FT
        fdm["ic/lat-geod-deg"] = case["latitude"]
        fdm["ic/long-gc-deg"] = case["longitude"]
        fdm["ic/h-sl-ft"] = case["altitude"] / FT
        fdm["ic/vn-fps"] = case["speed"] / FT
        fdm["ic/ve-fps"] = 0.0
        fdm["ic/vd-fps"] = 0.0
        fdm["ic/psi-true-rad"] = 0.0
        fdm["ic/theta-rad"] = pitch
        fdm["ic/phi-rad"] = roll
        fdm["ic/p-rad_sec"] = 0.0
        fdm["ic/q-rad_sec"] = horizon * math.cos(roll)
        fdm["ic/r-rad_sec"] = -horizon * math.sin(roll)
        fdm.run_ic()

    # JSBSim's step moves the clock and the state on and then runs the FCS, so the tables are set
    # before a step at the time of its end. The heading hold is the FCS's own, from the state.
    constant = {INPUTS[name]: float(value) for name, value in inputs.items() if not isinstance(value, (list, dict))}
    tables = [(INPUTS[name], value) for name, value in inputs.items() if isinstance(value, list)]
    if inputs.get("rudder_input") is HEADING_HOLD:
        constant["fcs/heading-hold"] = 1.0

    def set_inputs(t):
        for prop, points in tables:
            fdm[prop] = interpolate(points, t)

    for name in ("elevator", "aileron", "rudder", "throttle"):
        fdm[f"fcs/{name}-trim"] = start[f"{name}_trim"]
    for prop, value in constant.items():
        fdm[prop] = value
    fdm["gear/gear-cmd-norm"] = 1.0
    fdm["gear/gear-pos-norm"] = 1.0
    set_inputs(0.0)
    initial_state()
    fdm["propulsion/engine/blade-angle"] = math.degrees(start["blade_pitch"])
    if fixed_pitch is not None:
        fdm["propulsion/engine/constant-speed-mode"] = 0
    for name in INTEGRATORS:
        fdm["simulation/integrator/" + name] = 0
    for _ in range(int(round(SPIN_UP * STEPS_PER_SECOND))):
        set_inputs(0.0)
        fdm.run()
    held = {"rpm": fdm["propulsion/engine/propeller-rpm"], "pitch": fdm["propulsion/engine/blade-angle"]}
    # Held, the aircraft keeps its place in the inertial frame while the Earth turns under it, so
    # it is put back where it starts. Setting the initial state again leaves the propeller as it
    # is, and the clock.
    initial_state()
    for name, kind in INTEGRATORS.items():
        fdm["simulation/integrator/" + name] = kind
    fdm["propulsion/held"] = 0.0
    every = int(round(case["every"] * STEPS_PER_SECOND))
    rows = []
    step = 0
    while True:
        t = step / STEPS_PER_SECOND
        if step % every == 0:
            row = {"time": t}
            for name, unit, prop, scale in recorded:
                row[name] = fdm[prop] * scale
            row["body.yaw"] = (row["body.yaw"] + 180.0) % 360.0 - 180.0
            rows.append(row)
            if step == 0:
                print("JSBSim after the spin-up: %.6f rpm, blade angle %.6f deg; accelerations u' %.2e, w' %.2e m/s^2, "
                      "q' %.2e, p' %.2e, r' %.2e rad/s^2"
                      % (held["rpm"], held["pitch"], fdm["accelerations/udot-ft_sec2"] * FT,
                         fdm["accelerations/wdot-ft_sec2"] * FT, fdm["accelerations/qdot-rad_sec2"],
                         fdm["accelerations/pdot-rad_sec2"], fdm["accelerations/rdot-rad_sec2"]))
        if t >= case["stop"] - 1e-9:
            break
        set_inputs((step + 1) / STEPS_PER_SECOND)
        fdm.run()
        step += 1
    return rows


def write_reference(path, rows, recorded, what):
    columns = ["time"] + [name for name, _, _, _ in recorded]
    units = ["s"] + [unit for _, unit, _, _ in recorded]
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(f"# JSBSim 1.3.3's flight of the template aircraft.propeller's starting aircraft, {what} "
                "(tests/jsbsim/README.md)\n")
        f.write("# units: " + ",".join(units) + "\n")
        f.write(",".join(columns) + "\n")
        for row in rows:
            f.write(",".join(repr(round(row[c], 9) + 0.0) for c in columns) + "\n")


def compare(flukts, jsbsims, recorded):
    print("The largest differences, Flukt less JSBSim, and the largest values:")
    flukts = [next(r for r in flukts if abs(r["time"] - j["time"]) < 1e-6) for j in jsbsims]
    for name, unit, _, _ in recorded:
        k = max(range(len(jsbsims)), key=lambda k: abs(flukts[k][name] - jsbsims[k][name]))
        largest = max(abs(r[name]) for r in jsbsims)
        print(f"  {name:26s} {flukts[k][name] - jsbsims[k][name]:+.3e} at {jsbsims[k]['time']:g} s, of up to {largest:.4g} {unit}")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    flukt = sys.argv[1]
    vehicle = common.read_jsonc(os.path.join(TEMPLATE, "vehicle.jsonc"))
    v = vehicle["setup"]["variables"]
    power = max(common.read_table(v[v["engine_power"]], TEMPLATE)[1])
    folder = os.path.join(HERE, "aircraft", "fourseater")
    os.makedirs(os.path.join(folder, "Engines"), exist_ok=True)
    for path, text in ((os.path.join(folder, "fourseater.xml"), aircraft_xml(vehicle, power)),
                       (os.path.join(folder, "Engines", "propeller.xml"), propeller_xml(vehicle)),
                       (os.path.join(folder, "Engines", "motor.xml"), motor_xml(power))):
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)

    # The struts' compressions, on the ground.
    ground_recorded = GROUND_RECORDED + [(f"{name}.compression", "m", f"gear/unit[{i}]/compression-ft", FT)
                                         for i, name in enumerate(wheels(vehicle))]
    checks = os.path.join(HERE, "checks")
    os.makedirs(checks, exist_ok=True)
    fixed = None
    for case in ("governed", "fixed", "ground"):
        if case == "ground":
            check, recorded, where, inputs = ground_scenario(ground_recorded), ground_recorded, GROUND, GROUND_RUN
            what = ("on the ground, a run-up against the brakes at full throttle and a takeoff run to 30 m/s, the rudder "
                    "holding the heading")
        else:
            check, recorded, where, inputs = flight_scenario(fixed), FLIGHT_RECORDED, FLIGHT, MANOEUVRE
            what = ("trimmed in level flight, through a doublet of each surface, a step of the throttle, the propeller "
                    "lever forward and back, and the flaps, "
                    + ("the propeller governed" if fixed is None else "the propeller's pitch fixed at the governed trim's"))
        path = os.path.join(checks, f"propeller_{case}.jsonc")
        header = ("// Check case of the template aircraft.propeller against JSBSim (tests/jsbsim/README.md): the\n"
                  f"// starting four-seater, {what}.\n"
                  f"// propeller_{case}_reference.csv is JSBSim 1.3.3's flight of the same aircraft from the same\n"
                  "// state, made by tests/jsbsim/make_propeller_case.py.\n")
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(header + json.dumps(check, indent=2) + "\n")
        flukts = flukt_flight(flukt, path)
        start = flukts[0]
        print(f"{case}: Flukt's trim: elevator {start['elevator_trim']:.6f} rad, throttle {start['throttle_trim']:.6f}, "
              f"aileron {start['aileron_trim']:.6f}, rudder {start['rudder_trim']:.6f}, pitch {start['body.pitch']:.6f} deg, "
              f"roll {start['body.roll']:.6f} deg, {start['propeller_speed']:.6f} rpm, blade {math.degrees(start['blade_pitch']):.6f} deg")
        jsbsims = jsbsim_flight(where, inputs, recorded, start, fixed if case == "fixed" else None)
        write_reference(os.path.join(checks, f"propeller_{case}_reference.csv"), jsbsims, recorded,
                        {"governed": "the propeller governed", "fixed": "the propeller's pitch fixed",
                         "ground": "on the ground"}[case])
        compare(flukts, jsbsims, recorded)
        if case == "governed":
            fixed = round(start["blade_pitch"], 6)


if __name__ == "__main__":
    main()
