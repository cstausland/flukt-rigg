"""Makes the JSBSim check case of the template rocket.guided (README.md, "The guided launcher").

The template's starting launcher, two stages and a payload under a fairing, is written as a JSBSim
aircraft from its vehicle file: the stages' propellant and dry parts and the fairing as JSBSim's
tanks, the engines as JSBSim's rocket engines and nozzles, turned by the gimbals, the
aerodynamics of the stack, and the guidance and the autopilot as JSBSim systems, the guidance at
every step and the autopilot 50 times a second. JSBSim flies the template's mission into orbit
through its wind, from the pad, with this script stepping through the profile's phases as Flukt's
profile does. The script writes, into the folder it is in:

- aircraft/launcher/launcher.xml, and the engines and nozzles in aircraft/launcher/Engines;
- checks/launcher.jsonc: the check scenario, the template's scenario orbit without the tower and
  without the terms of the changing mass, which JSBSim leaves out;
- checks/launcher_reference.csv: JSBSim's flight at the check's times.

Run it with Flukt's command-line program, which it runs to compare the two:
    python tests/jsbsim/make_launcher_case.py <flukt program>
It needs JSBSim 1.3.3 (pip install jsbsim==1.3.3).
"""

import ast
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
TEMPLATE = os.path.join(HERE, "..", "..", "templates", "rocket.guided")

# JSBSim's units, which the script writes everything in, so that JSBSim converts nothing.
FT, LBF, LB = common.FT, common.LBF, common.LB
INCH = 0.0254
SLUG = LBF / FT  # kg
SLUG_FT2 = SLUG * FT * FT  # kg m^2
PSF = LBF / (FT * FT)  # Pa
LBF_FT = LBF * FT  # N m
G0 = 9.80665
# Flukt's Earth: the orbit's apoapsis and periapsis are heights above the equator's radius.
MU = 3.986004418e14
EQUATOR = 6378137.0

# JSBSim's step: its rocket engine gives in each step the thrust of the propellant it drew in the
# step before, so that its thrust starts a step late; 16000 steps a second keep that small.
STEPS_PER_SECOND = int(os.environ.get("JSBSIM_STEPS", "16000"))
INTEGRATORS = common.INTEGRATORS
STOP = 400.0
EVERY = 2.0  # the check's rows, counted from the start of each phase
SIX_DOF = {"type": "6dof", "variable_mass": False}
# The check's changes to the template's slots: no tower, since JSBSim has no rail; and the
# gravity turn starting between two of the autopilot's runs rather than at one, 25 s, where the
# two programs' clocks, a hair apart, could see it start a run apart.
CHANGES = {"tower_height": 0.0, "gravity_turn_start": 25.01}
# The check's targets: the scenario's pitch program, tuned for the tower, leaves the periapsis
# short of 200 km here; the engine is cut off instead when the apoapsis reaches 300 km, which it
# rises through fast, so that the moment is sharp.
TARGETS = {"target_apoapsis": 300000.0, "target_periapsis": 0.0}

# The Mach number up to 86 km, where JSBSim's atmosphere ends: above, JSBSim holds the temperature
# at the standard's 186.87 K, where Flukt's us1976 follows the standard's thermosphere, which warms
# to 1000 K, so that the two speeds of sound part there; the air is too thin there to matter.
MACH_BELOW_86_KM = "if(geo.altitude < 86000, aero.mach, 0)"

# The template's inputs as JSBSim's properties.
PROPERTIES = {
    "aero.mach": "velocities/mach",
    "aero.alpha_total": "aero/alpha-total-rad",
    "aero.dynamic_pressure": "guidance/qbar-pa",
    "time": "simulation/sim-time-sec",
}

# What the check records, with how to read it from JSBSim and the factor to the recorder's unit.
DEG = 180 / math.pi
RECORDED = [
    ("geo.latitude", "deg", "position/lat-geod-deg", 1.0),
    ("geo.longitude", "deg", "position/long-gc-deg", 1.0),
    ("geo.altitude", "m", "position/h-sl-meters", 1.0),
    ("geo.speed", "m/s", "speed", 1.0),
    ("geo.flight_path_angle", "deg", "flight_path_angle", DEG),
    ("body.pitch", "deg", "attitude/theta-deg", 1.0),
    ("aero.alpha", "deg", "aero/alpha-deg", 1.0),
    ("aero.beta", "deg", "aero/beta-deg", 1.0),
    ("mach_below_86_km", "1", "mach_below_86_km", 1.0),
    ("aero.dynamic_pressure", "Pa", "aero/qbar-psf", PSF),
    ("state.angular_velocity.x", "deg/s", "velocities/pi-rad_sec", DEG),
    ("state.angular_velocity.y", "deg/s", "velocities/qi-rad_sec", DEG),
    ("state.angular_velocity.z", "deg/s", "velocities/ri-rad_sec", DEG),
    ("vehicle.mass", "kg", "mass", 1.0),
    ("command_elevation", "rad", "guidance/command-elevation-rad", 1.0),
    ("command_azimuth", "rad", "guidance/command-azimuth-rad", 1.0),
    ("pitch_error", "rad", "guidance/pitch-error-rad", 1.0),
    ("yaw_error", "rad", "guidance/yaw-error-rad", 1.0),
    ("roll_error", "rad", "guidance/roll-error-rad", 1.0),
    ("gimbal_pitch_command", "rad", "autopilot/gimbal-pitch-command-rad", 1.0),
    ("gimbal_yaw_command", "rad", "autopilot/gimbal-yaw-command-rad", 1.0),
    ("roll_command", "N m", "autopilot/roll-command-nm", 1.0),
    ("orbit.apoapsis_altitude", "m", "apoapsis", 1.0),
    ("orbit.periapsis_altitude", "m", "periapsis", 1.0),
]


def number(variables, value):
    """A slot's number, following a variable it names."""
    while isinstance(value, str):
        value = variables[value]
    return float(value)


# Expressions, written as Python's, as JSBSim's functions: a name is a property or a number.
OPERATORS = {ast.Add: "sum", ast.Sub: "difference", ast.Mult: "product", ast.Div: "quotient", ast.Pow: "pow"}
COMPARISONS = {ast.Gt: "gt", ast.GtE: "ge", ast.Lt: "lt", ast.LtE: "le"}
CALLS = {"sin", "cos", "exp", "abs", "atan2", "min", "max", "ifthen"}


def function_xml(text, names, indent):
    """The expression `text` as the body of a JSBSim function."""
    return emit(ast.parse(text, mode="eval").body, names, indent)


def emit(node, names, indent):
    pad = " " * indent

    def wrap(tag, operands):
        x = [pad + f"<{tag}>"]
        for operand in operands:
            x += emit(operand, names, indent + 2)
        return x + [pad + f"</{tag}>"]

    if isinstance(node, ast.Constant):
        return [pad + f"<value>{float(node.value)!r}</value>"]
    if isinstance(node, ast.Name):
        value = math.pi if node.id == "pi" else names[node.id]
        if isinstance(value, str):
            return [pad + f"<property>{value}</property>"]
        return [pad + f"<value>{float(value)!r}</value>"]
    if isinstance(node, ast.UnaryOp) and isinstance(node.op, ast.USub):
        return wrap("product", [ast.Constant(-1.0), node.operand])
    if isinstance(node, ast.BinOp):
        tag = OPERATORS[type(node.op)]
        operands = [node.left, node.right]
        if tag in ("sum", "product"):  # a chain of one operator as one element
            while isinstance(operands[0], ast.BinOp) and isinstance(operands[0].op, type(node.op)):
                operands = [operands[0].left, operands[0].right] + operands[1:]
        return wrap(tag, operands)
    if isinstance(node, ast.Compare):
        assert len(node.ops) == 1
        return wrap(COMPARISONS[type(node.ops[0])], [node.left, node.comparators[0]])
    if isinstance(node, ast.BoolOp):
        return wrap("and" if isinstance(node.op, ast.And) else "or", node.values)
    if isinstance(node, ast.Call):
        name = node.func.id
        if name == "hypot":
            a, b = node.args
            return wrap("sqrt", [ast.BinOp(ast.BinOp(a, ast.Pow(), ast.Constant(2)), ast.Add(),
                                           ast.BinOp(b, ast.Pow(), ast.Constant(2)))])
        assert name in CALLS, name
        return wrap(name, node.args)
    raise ValueError(ast.dump(node))


def fcs_function(name, text, names, indent=6, output=None):
    pad = " " * indent
    x = [pad + f'<fcs_function name="{name}">', pad + "  <function>"]
    x += function_xml(text, names, indent + 4)
    x.append(pad + "  </function>")
    if output:
        x.append(pad + f"  <output>{output}</output>")
    return x + [pad + "</fcs_function>"]


def table_body(definition, indent, scale=1.0, over=None):
    """A table of the vehicle file as the body of a JSBSim function, its values times `scale`;
    with `over`, a table of one input as (its property, the factor on its axis)."""
    axes, values = common.read_table(definition, TEMPLATE)
    values = [float(v) * scale * definition.get("value_scale", 1.0) for v in values]
    if over:
        prop, factor = over
        return common.table_xml([[float(a) * factor for a in axes[0]]], values, ["input"], indent, {"input": prop})
    return common.table_xml(axes, values, definition["inputs"], indent, PROPERTIES)


def definition_body(variables, slot, indent, scale=1.0):
    """A slot, a number or a table, as the body of a JSBSim function."""
    value = variables[slot]
    while isinstance(value, str):
        value = variables[value]
    if isinstance(value, (int, float)):
        return [" " * indent + f"<value>{float(value) * scale!r}</value>"]
    return table_body(value, indent, scale)


def named_function(tag, name, body, indent):
    pad = " " * indent
    return [pad + f'<{tag} name="{name}">'] + ([pad + "  <function>"] if tag == "fcs_function" else []) + body + (
        [pad + "  </function>"] if tag == "fcs_function" else []) + [pad + f"</{tag}>"]


def location(x_m, indent):
    return " " * indent + f"<location><x>{x_m / INCH!r}</x><y>0.0</y><z>0.0</z></location>"


def stages(vehicle):
    """The stages, in the order they burn: the members of the template's list."""
    return [name[:-len("_engine")] for name, model in vehicle["setup"]["models"].items() if model.get("type") == "thrust"]


def second_order(omega, zeta, dt):
    """The exact step of x'' = w^2 (u - x) - 2 z w x', u held: x - u and x' after dt from each."""
    assert 0 < zeta < 1
    wd = omega * math.sqrt(1 - zeta * zeta)
    e = math.exp(-zeta * omega * dt)
    c, s = math.cos(wd * dt), math.sin(wd * dt)
    return (e * (c + zeta * omega / wd * s), e * s / wd, -omega * omega * e * s / wd, e * (c - zeta * omega / wd * s))


def engine_xml(name, thrust, isp):
    return "\n".join([
        '<?xml version="1.0"?>',
        f"<!-- The {name} stage's engine of Rigg's template rocket.guided's starting launcher, written by",
        "     tests/jsbsim/make_launcher_case.py: JSBSim's liquid rocket engine, its vacuum thrust the",
        "     specific impulse times its propellant flow, in pounds a second. -->",
        f'<rocket_engine name="{name}_engine">',
        f"  <isp>{isp!r}</isp>",
        f"  <propflowmax>{thrust / (isp * G0) / LB!r}</propflowmax>",
        "  <mixtureratio>0</mixtureratio>",
        "  <minthrottle>0.1</minthrottle>",
        "  <maxthrottle>1.0</maxthrottle>",
        "</rocket_engine>"]) + "\n"


def nozzle_xml(name, area):
    return "\n".join([
        '<?xml version="1.0"?>',
        f"<!-- The {name} stage's nozzle: the thrust is the vacuum thrust less the ambient pressure times",
        "     the exit area, in square feet. -->",
        f'<nozzle name="{name}_nozzle">',
        f"  <area>{area / (FT * FT)!r}</area>",
        "</nozzle>"]) + "\n"


def aircraft_xml(vehicle, mission):
    v = vehicle["setup"]["variables"]
    parameters = {k: p["value"] for k, p in vehicle["parameters"].items()}
    parts = vehicle["setup"]["vehicle"]["parts"]
    models = vehicle["setup"]["models"]
    names = stages(vehicle)
    area = float(vehicle["setup"]["vehicle"]["reference_area"])
    length = float(vehicle["setup"]["vehicle"]["reference_length"])
    dt = 1.0 / STEPS_PER_SECOND
    rate = vehicle["setup"]["controllers"]["steer_pitch"]["rate"]
    assert STEPS_PER_SECOND % rate == 0
    execrate = STEPS_PER_SECOND // rate

    def slot(name):
        return number(v, v[name])

    # The tanks: each stage's propellant, then the parts that drop, which no engine draws from and
    # which the script empties as they go. A tank's centre of mass moves in a line from its
    # drain, empty, to its location, full; its inertia about its own centre is a function of
    # what is in it.
    tanks = []
    for name in names:
        part = parts[f"{name}_propellant"]
        full = float(part["mass"]["initial"])
        station = v[f"{name}_propellant_station"]
        axes, values = common.read_table(station, TEMPLATE)
        empty, at_full = float(values[0]), float(values[-1])
        assert float(axes[0][0]) == 0.0 and float(axes[0][-1]) == full
        for m, s in zip(axes[0], values):  # JSBSim's tank moves in a line, so the table must be one
            assert abs(empty + (at_full - empty) * float(m) / full - float(s)) < 1e-9, (name, m, s)
        tanks.append((f"{name}_propellant", full, at_full, empty,
                      [v[f"{name}_propellant_ixx"], v[f"{name}_propellant_iyy"], v[f"{name}_propellant_iyy"]]))
    dropped = [("fairing", "fairing_mass", "fairing_station", "fairing_ixx", "fairing_iyy")]
    dropped += [(f"{name}_dry", f"{name}_dry_mass", f"{name}_dry_station", f"{name}_dry_ixx", f"{name}_dry_iyy")
                for name in names]
    for part, mass, station, ixx, iyy in dropped:
        tanks.append((part, slot(mass), slot(station), slot(station), [slot(ixx), slot(iyy), slot(iyy)]))
    x = ['<?xml version="1.0"?>',
         "<!-- The starting launcher of Rigg's template rocket.guided, written by",
         "     tests/jsbsim/make_launcher_case.py from the template's vehicle file, in JSBSim's units.",
         "     The script steps through the profile's phases: it sets the throttles, the flags of the",
         "     stack's aerodynamics and of the autopilot, the wind, and drops the parts. -->",
         '<fdm_config name="launcher" version="2.0" release="ALPHA">',
         "  <metrics>",
         f"    <wingarea>{area / (FT * FT)!r}</wingarea>",
         f"    <wingspan>{length / FT!r}</wingspan>",
         f"    <chord>{length / FT!r}</chord>",
         '    <location name="AERORP"><x>0.0</x><y>0.0</y><z>0.0</z></location>',
         '    <location name="EYEPOINT"><x>0.0</x><y>0.0</y><z>0.0</z></location>',
         '    <location name="VRP"><x>0.0</x><y>0.0</y><z>0.0</z></location>',
         "  </metrics>",
         # The payload, which stays, as the empty aircraft.
         "  <mass_balance>",
         f"    <ixx>{slot('payload_ixx') / SLUG_FT2!r}</ixx>",
         f"    <iyy>{slot('payload_iyy') / SLUG_FT2!r}</iyy>",
         f"    <izz>{slot('payload_iyy') / SLUG_FT2!r}</izz>",
         f"    <emptywt>{float(parameters['payload_mass']) / LB!r}</emptywt>",
         f'    <location name="CG"><x>{slot("payload_station") / INCH!r}</x><y>0.0</y><z>0.0</z></location>']
    # The tanks' contents, made here, before the tanks, which reckon their inertia from them as
    # they load and only then make the properties they tie to them.
    x += [f'    <property value="{full / LB!r}">propulsion/tank[{i}]/contents-lbs</property>'
          for i, (_, full, _, _, _) in enumerate(tanks)]
    x += ["  </mass_balance>",
         "  <ground_reactions/>",
         "  <propulsion>"]

    # The engines, each fed by its stage's propellant, the thrust at the gimbal.
    for i, name in enumerate(names):
        x += [f'    <engine file="{name}_engine">', f"      <feed>{i}</feed>",
              f'      <thruster file="{name}_nozzle">', location(slot(f"{name}_gimbal_station"), 8),
              "        <orient><roll>0.0</roll><pitch>0.0</pitch><yaw>0.0</yaw></orient>",
              "      </thruster>", "    </engine>"]

    for i, (part, full, at_full, empty, inertia) in enumerate(tanks):
        x += [f'    <tank type="FUEL" number="{i}">', f"      <!-- {part} -->", location(at_full, 6),
              f"      <drain_location><x>{empty / INCH!r}</x><y>0.0</y><z>0.0</z></drain_location>",
              f"      <capacity>{full / LB!r}</capacity>", f"      <contents>{full / LB!r}</contents>",
              '      <grain_config type="FUNCTION">']
        for axis, value in zip(("ixx", "iyy", "izz"), inertia):
            x += [f"        <{axis}>", "          <function>"]
            if isinstance(value, dict):  # a table of the propellant's mass
                x += table_body(value, 12, 1.0 / SLUG_FT2, (f"propulsion/tank[{i}]/contents-lbs", 1.0 / LB))
            else:  # the part's inertia, while it is there
                x += ["            <product>", f"              <property>propulsion/tank[{i}]/contents-lbs</property>",
                      f"              <value>{value / SLUG_FT2 / (full / LB)!r}</value>", "            </product>"]
            x += ["          </function>", f"        </{axis}>"]
        x += ["      </grain_config>", "    </tank>"]
    x += ["  </propulsion>"]

    # The flight computer. Three channels run at every step: the gimbals' and the roll-control
    # system's actuators, stepped exactly over the step from the commands held over it; the
    # guidance, whose expressions Flukt evaluates at every moment; and the engines' angles. The
    # autopilot runs 50 times a second, at the start and at every execrate-th step after: at 0,
    # 0.02, 0.04 s, as Flukt's controllers.
    names_ = {"dt": "simulation/dt", "t": "simulation/sim-time-sec",
              "phi": "attitude/phi-rad", "theta": "attitude/theta-rad", "psi": "attitude/psi-rad",
              "vn": "velocities/v-north-fps", "ve": "velocities/v-east-fps", "vd": "velocities/v-down-fps",
              "wn": "atmosphere/wind-north-fps", "we": "atmosphere/wind-east-fps", "wd": "atmosphere/wind-down-fps",
              "qbar": "aero/qbar-psf", "ft": FT, "psf": PSF,
              "lr": "guidance/load-relief", "program": "guidance/pitch-program-rad", "program_on": "launcher/program-on",
              "turn_n": "guidance/turn-north", "turn_e": "guidance/turn-east", "turn_d": "guidance/turn-down",
              "el": "guidance/command-elevation-rad", "az": "guidance/command-azimuth-rad",
              "cn": "guidance/command-north", "ce": "guidance/command-east", "cd": "guidance/command-down",
              "kick": float(mission["kick_angle"]), "launch_azimuth": float(mission["launch_azimuth"]),
              "pitchover_start": slot("pitchover_start"), "pitchover_rate": slot("pitchover_rate"),
              "gravity_turn_start": CHANGES.get("gravity_turn_start", slot("gravity_turn_start"))}
    for i in range(1, 4):
        for j in range(1, 4):
            names_[f"t{i}{j}"] = f"guidance/t{i}{j}"
    for axis in ("x", "y", "z"):
        names_[f"cb{axis}"] = f"guidance/command-body-{axis}"

    x += ['  <system name="launcher">',
          # Set by the script as the phases go.
          '    <property value="1">launcher/stack-first</property>',
          '    <property value="0">launcher/stack-second</property>',
          '    <property value="1">launcher/burning</property>',
          '    <property value="0">launcher/program-on</property>',
          '    <property value="1">launcher/autopilot-on</property>',
          '    <property value="0">launcher/pid-trigger</property>',
          '    <channel name="actuators">']
    # The gimbals: second-order, the command held within its limits, the rate within its limit
    # as Flukt's actuator holds it, by not speeding up beyond it.
    for name in names:
        w, z = slot(f"{name}_gimbal_frequency"), slot(f"{name}_gimbal_damping")
        p11, p12, p21, p22 = second_order(w, z, dt)
        for axis in ("pitch", "yaw"):
            g = f"gimbal/{name}-{axis}"
            n = dict(names_, u=f"{g}-input", x=f"{g}-rad", s=f"{g}-rate", a=f"{g}-acceleration", held=f"{g}-held",
                     sfree=f"{g}-rate-free", xfree=f"{g}-rad-free", snew=f"{g}-rate-new",
                     command=f"autopilot/gimbal-{axis}-command-rad", limit=slot(f"{name}_gimbal_max"),
                     L=slot(f"{name}_gimbal_rate"), w=w, z=z, p11=p11, p12=p12, p21=p21, p22=p22, step=dt)
            x += fcs_function(f"{g}-input", "max(-limit, min(limit, command))", n)
            x += fcs_function(f"{g}-acceleration", "w * w * (u - x) - 2 * z * w * s", n)
            x += fcs_function(f"{g}-held", "(s >= L and a > 0) or (s <= -L and a < 0)", n)
            x += fcs_function(f"{g}-rate-free", "p21 * (x - u) + p22 * s", n)
            x += fcs_function(f"{g}-rad-free", "u + p11 * (x - u) + p12 * s", n)
            x += fcs_function(f"{g}-rate-new", "ifthen(held > 0, s, max(-L, min(L, sfree)))", n)
            x += fcs_function(f"{g}-rad", "ifthen(dt > 0, ifthen(held > 0, x + s * step, ifthen(abs(sfree) > L, "
                                          "x + step * (s + snew) / 2, xfree)), x)", n)
            x += fcs_function(f"{g}-rate", "ifthen(dt > 0, snew, s)", n)
    # The roll-control system: a lag of the command within its limits.
    n = dict(names_, u="autopilot/roll-input", x="autopilot/roll-moment-nm", command="autopilot/roll-command-nm",
             limit=slot("roll_moment_max"), decay=math.exp(-dt / slot("roll_lag")))
    x += fcs_function("autopilot/roll-input", "max(-limit, min(limit, command))", n)
    x += fcs_function("autopilot/roll-moment-nm", "ifthen(dt > 0, u + (x - u) * decay, x)", n)
    x += ["    </channel>", '    <channel name="guidance">']

    # The guidance: the direction it commands, and the errors in the body axes. JSBSim's
    # velocities are over the ground; through the air they are less the wind.
    gains = [("guidance/load-relief", "load_relief"), ("guidance/pitch-program-rad", None),
             ("guidance/steering-kp", "steering_kp"), ("guidance/steering-ki", "steering_ki"),
             ("guidance/steering-kr", "steering_kr")]
    x += fcs_function("guidance/qbar-pa", "qbar * psf", names_)
    for prop, name in gains:
        body = table_body(mission["pitch_program"], 10) if name is None else definition_body(v, name, 10)
        x += named_function("fcs_function", prop, body, 6)
    x += fcs_function("guidance/turn-north", "vn * ft - lr * wn * ft", names_)
    x += fcs_function("guidance/turn-east", "ve * ft - lr * we * ft", names_)
    x += fcs_function("guidance/turn-down", "vd * ft - lr * wd * ft", names_)
    x += fcs_function("guidance/command-elevation-rad",
                      "ifthen(program_on > 0, program, ifthen(t >= gravity_turn_start, atan2(-turn_d, hypot(turn_n, turn_e)), "
                      "pi / 2 - min(kick, pitchover_rate * max(t - pitchover_start, 0))))", names_)
    x += fcs_function("guidance/command-azimuth-rad",
                      "ifthen(program_on < 1 and t >= gravity_turn_start, atan2(turn_e, turn_n), launch_azimuth)", names_)
    x += fcs_function("guidance/command-north", "cos(el) * cos(az)", names_)
    x += fcs_function("guidance/command-east", "cos(el) * sin(az)", names_)
    x += fcs_function("guidance/command-down", "-sin(el)", names_)
    # North-east-down to the body, from JSBSim's Euler angles.
    rows = {"t11": "cos(theta) * cos(psi)", "t12": "cos(theta) * sin(psi)", "t13": "-sin(theta)",
            "t21": "sin(phi) * sin(theta) * cos(psi) - cos(phi) * sin(psi)",
            "t22": "sin(phi) * sin(theta) * sin(psi) + cos(phi) * cos(psi)", "t23": "sin(phi) * cos(theta)",
            "t31": "cos(phi) * sin(theta) * cos(psi) + sin(phi) * sin(psi)",
            "t32": "cos(phi) * sin(theta) * sin(psi) - sin(phi) * cos(psi)", "t33": "cos(phi) * cos(theta)"}
    for name, text in rows.items():
        x += fcs_function(f"guidance/{name}", text, names_)
    for i, axis in enumerate(("x", "y", "z"), start=1):
        x += fcs_function(f"guidance/command-body-{axis}", f"t{i}1 * cn + t{i}2 * ce + t{i}3 * cd", names_)
    plane = dict(names_, pn=-math.sin(float(mission["launch_azimuth"])), pe=math.cos(float(mission["launch_azimuth"])))
    x += fcs_function("guidance/pitch-error-rad", "atan2(cbz, cbx)", names_)
    x += fcs_function("guidance/yaw-error-rad", "-atan2(cby, cbx)", names_)
    x += fcs_function("guidance/roll-error-rad", "atan2(-(t31 * pn + t32 * pe), t21 * pn + t22 * pe)", plane)

    # The autopilot: JSBSim's PID controllers, their integrals rectangular as Flukt's, with the
    # body's inertial rates as the damping; switched off in orbit.
    x += ["    </channel>", f'    <channel name="autopilot" execrate="{execrate}" execute="launcher/autopilot-on">']
    for axis, error, rate_prop, kp, ki, kr in (
            ("pitch", "guidance/pitch-error-rad", "velocities/qi-rad_sec", "guidance/steering-kp", "guidance/steering-ki", "guidance/steering-kr"),
            ("yaw", "guidance/yaw-error-rad", "velocities/ri-rad_sec", "guidance/steering-kp", "guidance/steering-ki", "guidance/steering-kr"),
            ("roll", "guidance/roll-error-rad", "velocities/pi-rad_sec", repr(slot("roll_kp")), repr(slot("roll_ki")), slot("roll_kr"))):
        x += [f'      <pid name="autopilot/{axis}-pid">', f"        <input>-{error}</input>", f"        <kp>{kp}</kp>",
              f'        <ki type="rect">{ki}</ki>', "        <trigger>launcher/pid-trigger</trigger>", "      </pid>"]
        output = "autopilot/roll-command-nm" if axis == "roll" else f"autopilot/gimbal-{axis}-command-rad"
        x += fcs_function(output, "pid - kr * rate", dict(pid=f"autopilot/{axis}-pid", kr=kr, rate=rate_prop))

    # The engines' angles: JSBSim's thruster points along (cos p cos y, cos p sin y, -sin p) for
    # its pitch p and yaw y, Flukt's along (cos p cos y, -cos p sin y, sin p).
    x += ["    </channel>", '    <channel name="engines">']
    for i, name in enumerate(names):
        for axis in ("pitch", "yaw"):
            x += fcs_function(f"propulsion/{name}-{axis}-angle", "-(gimbal + misalignment)",
                              {"gimbal": f"gimbal/{name}-{axis}-rad", "misalignment": float(parameters[f"misalignment_{axis}"])},
                              output=f"propulsion/engine[{i}]/{axis}-angle-rad")
    x += ["    </channel>", "  </system>"]

    # The aerodynamics of the stack, in the body axes, at the nose: the axial force, the normal
    # force against the crossflow at the centre of pressure, the damping, and the roll-control
    # system's moment.
    a = {"u": "velocities/u-aero-fps", "v": "velocities/v-aero-fps", "w": "velocities/w-aero-fps",
         "cf": "aero/crossflow-fps", "first": "launcher/stack-first", "second": "launcher/stack-second",
         "burning": "launcher/burning", "qbar": "aero/qbar-psf", "S": "metrics/Sw-sqft", "L": "metrics/cbarw-ft",
         "ci2vel": "aero/ci2vel", "p": "velocities/p-aero-rad_sec", "q": "velocities/q-aero-rad_sec",
         "r": "velocities/r-aero-rad_sec", "ca": "aero/ca", "cn": "aero/cn", "xcp": "aero/xcp-ft", "cmq": "aero/cmq",
         "clp": "aero/clp", "ey": "aero/crossflow-y", "ez": "aero/crossflow-z", "roll": "autopilot/roll-moment-nm",
         "lbf_ft": LBF_FT, "ca_factor": float(parameters["ca_factor"]), "cn_factor": float(parameters["cn_factor"])}
    x += ["  <aerodynamics>"]
    for prop, text in (("aero/alpha-total-rad", "atan2(hypot(v, w), u)"), ("aero/crossflow-fps", "hypot(v, w)"),
                       ("aero/crossflow-y", "ifthen(cf > 0, v / ifthen(cf > 0, cf, 1), 0)"),
                       ("aero/crossflow-z", "ifthen(cf > 0, w / ifthen(cf > 0, cf, 1), 0)")):
        x += [f'    <function name="{prop}">'] + function_xml(text, a, 6) + ["    </function>"]
    for name in names:
        for coefficient, scale in (("ca_burning", 1.0), ("ca", 1.0), ("cn", 1.0), ("xcp", 1.0 / FT), ("cmq", 1.0), ("clp", 1.0)):
            prop = f"aero/{name}-{coefficient.replace('_', '-')}"
            a[f"{name}_{coefficient}"] = prop
            x += [f'    <function name="{prop}">'] + definition_body(v, f"{name}_{coefficient}", 6, scale) + ["    </function>"]
    selection = {
        "ca": "ca_factor * ({})".format(" + ".join(f"{n} * (burning * {n}_ca_burning + (1 - burning) * {n}_ca)" for n in names)),
        "cn": "cn_factor * ({})".format(" + ".join(f"{n} * {n}_cn" for n in names)),
        "xcp-ft": " + ".join(f"{n} * {n}_xcp" for n in names),
        "cmq": " + ".join(f"{n} * {n}_cmq" for n in names),
        "clp": " + ".join(f"{n} * {n}_clp" for n in names),
    }
    for coefficient, text in selection.items():
        x += [f'    <function name="aero/{coefficient}">'] + function_xml(text, a, 6) + ["    </function>"]
    for axis, text in (("AXIAL", "qbar * S * ca"), ("SIDE", "-(qbar * S * cn * ey)"), ("NORMAL", "qbar * S * cn * ez"),
                       ("ROLL", "qbar * S * L * clp * ci2vel * p + roll / lbf_ft"),
                       ("PITCH", "-(xcp * qbar * S * cn * ez) + qbar * S * L * cmq * ci2vel * q"),
                       ("YAW", "xcp * qbar * S * cn * ey + qbar * S * L * cmq * ci2vel * r")):
        x += [f'    <axis name="{axis}">', f'      <function name="aero/{axis.lower()}">']
        x += function_xml(text, a, 8) + ["      </function>", "    </axis>"]
    x += ["  </aerodynamics>", "</fdm_config>"]
    return "\n".join(x) + "\n"


def check_scenario(orbit):
    """The check scenario: the template's scenario orbit, without the tower, which JSBSim does not
    have, and without the terms of the changing mass, which it leaves out."""
    return {
        "format_version": 1,
        "description": "Check case: the starting launcher into orbit through the wind, from the pad without the tower, "
                       "against JSBSim",
        "vehicle": {"file": "../vehicle.jsonc", "profile": "ascent", "inputs": dict(orbit["vehicle"]["inputs"], **TARGETS),
                    "changes": {"variables": CHANGES}},
        "run": dict(orbit["run"], earth_orientation="simple"),
        "setup": {
            "initial_state": orbit["setup"]["initial_state"],
            "variables": orbit["setup"]["variables"] | {"mach_below_86_km": MACH_BELOW_86_KM},
            "models": orbit["setup"]["models"],
            "integrator": {"rtol": 1e-10, "atol": 1e-8},
            "record": {"check": {"variables": ["time"] + [n for n, _, _, _ in RECORDED if not n.startswith("state.")]
                                 + ["state.angular_velocity"],
                                 "units": {n: u for n, u, _, _ in RECORDED if u in ("deg", "deg/s") and not n.startswith("state.")}
                                 | {"state.angular_velocity": "deg/s"},
                                 "every": EVERY}},
            "stop": f"time >= {STOP:g}"},
        "phases": {"liftoff": {"motion": SIX_DOF}, "rise": {"motion": SIX_DOF}},
    }


def wind(check, altitude):
    """The scenario's wind at `altitude`, north and east, in m/s."""
    model = check["setup"]["models"]["wind"]
    table = check["setup"]["variables"][model["speed"]]
    axes, values = common.read_table(table, TEMPLATE)
    speed = interpolate(list(zip(axes[0], values)), altitude)
    direction = model["from_direction"]
    assert direction["unit"] == "deg"
    towards = math.radians(direction["value"]) + math.pi
    return speed * math.cos(towards), speed * math.sin(towards)


def interpolate(points, t):
    if t <= points[0][0]:
        return float(points[0][1])
    for (t0, v0), (t1, v1) in zip(points, points[1:]):
        if t <= t1:
            return v0 + (v1 - v0) * (t - t0) / (t1 - t0)
    return float(points[-1][1])


def orbit_heights(fdm):
    """The osculating orbit's apoapsis and periapsis above the equator's radius, with Flukt's
    gravitational parameter, from JSBSim's inertial position and velocity."""
    r = [fdm[f"position/eci-{a}-ft"] * FT for a in "xyz"]
    v = [fdm[f"velocities/eci-{a}-fps"] * FT for a in "xyz"]
    rr = math.sqrt(sum(c * c for c in r))
    v2 = sum(c * c for c in v)
    h = [r[1] * v[2] - r[2] * v[1], r[2] * v[0] - r[0] * v[2], r[0] * v[1] - r[1] * v[0]]
    h2 = sum(c * c for c in h)
    energy = v2 / 2 - MU / rr
    e = math.sqrt(max(0.0, 1 + 2 * energy * h2 / (MU * MU)))
    p = h2 / MU
    periapsis = p / (1 + e) - EQUATOR
    apoapsis = p / (1 - e) - EQUATOR if e < 1 else math.inf
    return apoapsis, periapsis


class Profile:
    """The profile's phases and the template's events, as Flukt's profile ascent steps through
    them, from JSBSim's state at the end of each step."""

    def __init__(self, fdm, vehicle, mission):
        self.fdm = fdm
        self.v = vehicle["setup"]["variables"]
        self.names = stages(vehicle)
        self.mission = mission
        self.stage = 0
        self.phase = "burn"
        self.start = 0.0
        self.fairing = True
        self.log = []

    def slot(self, name):
        return number(self.v, self.v[name])

    def contents(self, part):
        index = self.tank_index[part]
        return self.fdm[f"propulsion/tank[{index}]/contents-lbs"] * LB

    def drop(self, part):
        self.fdm[f"propulsion/tank[{self.tank_index[part]}]/contents-lbs"] = 0.0

    def enter(self, phase, t):
        self.phase, self.start = phase, t
        self.log.append((t, f"{self.names[self.stage] if self.stage < len(self.names) else ''}_{phase}"))

    def update(self, t):
        fdm, name = self.fdm, (self.names[self.stage] if self.stage < len(self.names) else None)
        # The fairing's jettison, an event of every phase.
        if self.fairing and fdm["position/h-sl-meters"] >= self.slot("fairing_altitude") \
                and fdm["aero/qbar-psf"] * PSF <= self.slot("fairing_pressure"):
            self.drop("fairing")
            self.fairing = False
            self.log.append((t, "fairing_jettison"))
        while True:
            if self.phase == "burn":
                apoapsis, periapsis = orbit_heights(fdm)
                reached = apoapsis >= self.mission["target_apoapsis"] and periapsis >= self.mission["target_periapsis"]
                if not reached and self.contents(f"{name}_propellant") > 0:
                    return
                # The engine stops: cut off at the orbit by its throttle; burnt out, starved.
                if reached:
                    fdm[f"fcs/throttle-cmd-norm[{self.stage}]"] = 0.0
                fdm["launcher/burning"] = 0.0
                self.enter("coast", t)
            elif self.phase == "coast":
                if t - self.start < self.slot(f"{name}_coast_time") - 1e-9:
                    return
                # The separation: the stage's parts drop, and the next stage's aerodynamics hold.
                self.drop(f"{name}_dry")
                self.drop(f"{name}_propellant")
                fdm[f"launcher/stack-{name}"] = 0.0
                self.stage += 1
                if self.stage == len(self.names):
                    # In orbit: the payload alone, the autopilot off and its commands zero.
                    fdm["launcher/autopilot-on"] = 0.0
                    for prop in ("autopilot/gimbal-pitch-command-rad", "autopilot/gimbal-yaw-command-rad",
                                 "autopilot/roll-command-nm"):
                        fdm[prop] = 0.0
                    self.enter("orbit", t)
                    return
                fdm[f"launcher/stack-{self.names[self.stage]}"] = 1.0
                self.enter("ignition", t)
            elif self.phase == "ignition":
                name = self.names[self.stage]
                if t - self.start < self.slot(f"{name}_ignition_delay") - 1e-9:
                    return
                fdm[f"fcs/throttle-cmd-norm[{self.stage}]"] = 1.0
                fdm["launcher/burning"] = 1.0
                fdm["launcher/program-on"] = max(fdm["launcher/program-on"], self.slot(f"{name}_program"))
                self.enter("burn", t)
            else:
                return


def flukt_runs(rate):
    """The times at which Flukt runs a controller of `rate`: at the start, then each run's time
    plus the period, with the rounding of each sum. Flukt's recorder writes a row at a run's time
    before the run, so that a row shows the commands of the last run before it; and its runs
    drift from the multiples of the period, to either side of a row at the same time."""
    runs = [0.0]
    while runs[-1] <= STOP:
        runs.append(runs[-1] + 1.0 / rate)
    return runs


def jsbsim_flight(vehicle, check, times):
    """JSBSim's flight from the pad, with the script stepping through the phases and setting the
    wind before each step at the height the step ends at; recorded at `times`, Flukt's: between
    two of JSBSim's steps, the autopilot's commands as they were after the first, as Flukt holds
    them, and the rest in a line between the two. At the step of one of the autopilot's runs, its
    commands from before the run if Flukt's run comes at or after the row."""
    mission = check["vehicle"]["inputs"]
    fdm = jsbsim.FGFDMExec(HERE, None)
    fdm.set_debug_level(0)
    fdm.set_dt(1.0 / STEPS_PER_SECOND)
    fdm.load_model("launcher")
    for name, kind in INTEGRATORS.items():
        fdm["simulation/integrator/" + name] = kind
    start = check["setup"]["initial_state"]
    position = start["position"]["geodetic"]
    euler = start["attitude"]["euler"]

    def angle(value):
        return math.radians(value["value"]) if isinstance(value, dict) else float(value)

    fdm["ic/lat-geod-rad"] = float(position["latitude"])
    fdm["ic/long-gc-rad"] = float(position["longitude"])
    fdm["ic/h-sl-ft"] = float(position["altitude"]) / FT
    for name in ("vn", "ve", "vd"):
        fdm[f"ic/{name}-fps"] = 0.0
    fdm["ic/phi-rad"] = angle(euler["roll"])
    fdm["ic/theta-rad"] = angle(euler["pitch"])
    fdm["ic/psi-true-rad"] = angle(euler["yaw"])
    for name in ("p", "q", "r"):
        fdm[f"ic/{name}-rad_sec"] = 0.0
    names = stages(vehicle)
    fdm["fcs/throttle-cmd-norm[0]"] = 1.0
    for i in range(1, len(names)):
        fdm[f"fcs/throttle-cmd-norm[{i}]"] = 0.0
    # The wind at the start, which JSBSim takes from its initial conditions: its speed and the
    # direction it blows towards.
    north, east = wind(check, float(position["altitude"]))
    fdm["ic/vw-mag-fps"] = math.hypot(north, east) / FT
    fdm["ic/vw-dir-deg"] = math.degrees(math.atan2(east, north))
    # JSBSim runs its systems twice at the start, with its PID controllers' step: their
    # integrals are held at zero, as Flukt's first run has none.
    fdm["launcher/pid-trigger"] = -1.0
    fdm.run_ic()
    fdm["launcher/pid-trigger"] = 0.0

    profile = Profile(fdm, vehicle, mission)
    order = [f"{n}_propellant" for n in names] + ["fairing"] + [f"{n}_dry" for n in names]
    profile.tank_index = {part: i for i, part in enumerate(order)}
    payload = float(vehicle["parameters"]["payload_mass"]["value"])
    dt = 1.0 / STEPS_PER_SECOND
    commands = [prop for _, _, prop, _ in RECORDED if prop.startswith("autopilot/")]
    rate = vehicle["setup"]["controllers"]["steer_pitch"]["rate"]
    execrate = STEPS_PER_SECOND // rate
    runs = flukt_runs(rate)

    def read(step):
        apoapsis, periapsis = orbit_heights(fdm)
        vn, ve, vd = (fdm[f"velocities/v-{a}-fps"] * FT for a in ("north", "east", "down"))
        values = {"speed": math.sqrt(vn * vn + ve * ve + vd * vd), "flight_path_angle": math.atan2(-vd, math.hypot(vn, ve)),
                  "mass": payload + sum(fdm[f"propulsion/tank[{i}]/contents-lbs"] for i in range(len(order))) * LB,
                  "apoapsis": apoapsis, "periapsis": periapsis,
                  "mach_below_86_km": fdm["velocities/mach"] if fdm["position/h-sl-meters"] < 86000 else 0.0}
        # Flukt's recorder writes its first row before its controllers first run.
        if step == 0:
            values.update({prop: 0.0 for prop in commands})
        return {prop: values[prop] if prop in values else fdm[prop] for _, _, prop, _ in RECORDED}

    times = sorted(times)
    rows = []
    step, before, k = 0, None, 0
    while k < len(times):
        t = step / STEPS_PER_SECOND
        profile.update(t)
        now = None
        while k < len(times) and times[k] <= t + 1e-9:
            now = now or read(step)
            if abs(times[k] - t) < 1e-9:
                values = now
                if step % execrate == 0 and runs[step // execrate] >= times[k]:
                    values = {prop: before[prop] if prop in commands else now[prop] for prop in now}
            else:
                f = (times[k] - (t - dt)) / dt
                values = {prop: before[prop] if prop in commands else before[prop] + f * (now[prop] - before[prop])
                          for prop in now}
            row = {"time": times[k]}
            for name, unit, prop, scale in RECORDED:
                row[name] = values[prop] * scale
            rows.append(row)
            k += 1
        if k < len(times) and times[k] < t + dt + 1e-9:
            before = now or read(step)
        # The wind at the height the step ends at.
        north, east = wind(check, fdm["position/h-sl-meters"] - fdm["velocities/v-down-fps"] * FT * dt)
        fdm["atmosphere/wind-north-fps"] = north / FT
        fdm["atmosphere/wind-east-fps"] = east / FT
        fdm.run()
        step += 1
    return rows, profile.log


def flukt_flight(flukt, check_file):
    """Flukt's flight of the check scenario, in a copy of the template's starting files: its rows,
    and from its log the times at which phases started and events fired."""
    work = tempfile.mkdtemp()
    try:
        for name in ("vehicle.jsonc", "spent_stage.jsonc", "data"):
            source = os.path.join(TEMPLATE, name)
            (shutil.copytree if os.path.isdir(source) else shutil.copy)(source, os.path.join(work, name))
        os.makedirs(os.path.join(work, "checks"))
        shutil.copy(check_file, os.path.join(work, "checks"))
        log = subprocess.run([flukt, "run", os.path.join(work, "checks", os.path.basename(check_file)), "--all", "--out", work],
                             check=True, capture_output=True, text=True).stdout
        with open(os.path.join(work, "check.json"), encoding="utf-8") as f:
            data = json.load(f)["data"]
    finally:
        shutil.rmtree(work)
    starts, events = [], []
    for line in log.splitlines():
        words = line.split()
        if len(words) > 3 and words[1] == "s":
            if words[3] == "phase" and words[-1] == "started":
                starts.append(float(words[0]))
            elif words[3] == "event":
                events.append(float(words[0]))
    return [{name: values[k] for name, values in data.items()} for k in range(len(data["time"]))], starts, events


def write_reference(path, rows):
    columns = ["time"] + [name for name, _, _, _ in RECORDED]
    units = ["s"] + [unit for _, unit, _, _ in RECORDED]
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# JSBSim 1.3.3's flight of the template rocket.guided's starting launcher into orbit through the wind "
                "(tests/jsbsim/README.md)\n")
        f.write("# units: " + ",".join(units) + "\n")
        f.write(",".join(columns) + "\n")
        for row in rows:
            f.write(",".join(repr(round(row[c], 9) + 0.0) for c in columns) + "\n")


def compare(flukts, jsbsims):
    print("The largest differences, Flukt less JSBSim, and the largest values:")
    pairs = []
    for j in jsbsims:
        same = [r for r in flukts if abs(r["time"] - j["time"]) < 1e-6]
        if same:
            pairs.append((same[0], j))
    for name, unit, _, _ in RECORDED:
        k = max(range(len(pairs)), key=lambda k: abs(pairs[k][0][name] - pairs[k][1][name]))
        largest = max(abs(j[name]) for _, j in pairs)
        f, j = pairs[k]
        print(f"  {name:26s} {f[name] - j[name]:+.3e} at {j['time']:g} s, of up to {largest:.4g} {unit}")


def write_aircraft(vehicle, check):
    """Writes the launcher as a JSBSim aircraft, with its engines and nozzles."""
    v = vehicle["setup"]["variables"]
    parameters = {k: p["value"] for k, p in vehicle["parameters"].items()}
    folder = os.path.join(HERE, "aircraft", "launcher")
    os.makedirs(os.path.join(folder, "Engines"), exist_ok=True)
    files = [(os.path.join(folder, "launcher.xml"), aircraft_xml(vehicle, check["vehicle"]["inputs"]))]
    for name in stages(vehicle):
        thrust = float(parameters["thrust_factor"]) * number(v, v[f"{name}_thrust"])
        isp = float(parameters["isp_factor"]) * number(v, v[f"{name}_isp"])
        files.append((os.path.join(folder, "Engines", f"{name}_engine.xml"), engine_xml(name, thrust, isp)))
        files.append((os.path.join(folder, "Engines", f"{name}_nozzle.xml"), nozzle_xml(name, number(v, v[f"{name}_exit_area"]))))
    for path, text in files:
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)


def grid_rows(rows, starts, events):
    """The times of the rows the recorder writes every EVERY seconds from the start of each phase,
    and of the last: without the rows it writes at the changes of phase and at the events, where
    the flight steps, as the guidance's commands do (the log gives the times to a microsecond)."""
    times = [r["time"] for r in rows]
    kept = []
    for i, t in enumerate(times):
        if any(abs(t - s) < 2e-6 for s in starts + events):
            continue
        k = (t - max(s for s in starts if s < t)) / EVERY
        if abs(k - round(k)) < 1e-5 or i + 1 == len(times):
            kept.append(t)
    return kept


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    flukt = sys.argv[1]
    vehicle = common.read_jsonc(os.path.join(TEMPLATE, "vehicle.jsonc"))
    check = check_scenario(common.read_jsonc(os.path.join(TEMPLATE, "scenarios", "orbit.jsonc")))
    write_aircraft(vehicle, check)
    path = os.path.join(HERE, "checks", "launcher.jsonc")
    header = ("// Check case of the template rocket.guided against JSBSim (tests/jsbsim/README.md): the starting\n"
              "// launcher flies the template's scenario orbit through the wind, from the pad without the tower\n"
              "// and without the terms of the changing mass, which JSBSim does not have, with the gravity turn\n"
              "// between two of the autopilot's runs, until the apoapsis reaches 300 km; then into orbit.\n"
              "// launcher_reference.csv is JSBSim 1.3.3's flight of the same launcher, made by\n"
              "// tests/jsbsim/make_launcher_case.py, at the times of the check's rows.\n")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(header + json.dumps(check, indent=2) + "\n")
    flukts, starts, events = flukt_flight(flukt, path)
    jsbsims, log = jsbsim_flight(vehicle, check, grid_rows(flukts, starts, events))
    for t, what in log:
        print(f"JSBSim: {what} at {t:.6f} s")
    write_reference(os.path.join(HERE, "checks", "launcher_reference.csv"), jsbsims)
    compare(flukts, jsbsims)


if __name__ == "__main__":
    main()
