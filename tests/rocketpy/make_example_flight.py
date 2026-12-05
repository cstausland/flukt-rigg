"""Makes the RocketPy flight of the template's example rocket (README.md, "The example rocket"):
RocketPy 1.14.0 flies the rocket that the template's example inputs describe, built from its
parts, and this script writes the check case that test_rocketpy.cpp flies the Rigg design
against, into example/ beside itself:
- example.jsonc: the check scenario, in RocketPy's world;
- example_atmosphere.jsonc: RocketPy's atmosphere as tables of altitude;
- example_reference.csv: RocketPy's flight at the check's times, as Flukt writes recorders.

    python tests/rocketpy/make_example_flight.py

It needs RocketPy 1.14.0 (pip install rocketpy==1.14.0). Earlier versions turn a rocket whose
centre of mass is not at its centre of dry mass about the wrong point (README.md, "The example
rocket"). RocketPy computes neither the drag nor the mass of the parts: it is given OpenRocket's,
from tests/openrocket/example_rocket.json. It computes the rest itself: the nose's and the fins'
lift and centres of pressure by Barrowman's method, their damping from each surface's own
velocity, and the motor's mass from its RASP file.
"""

import io
import json
import math
import pathlib
from importlib.metadata import version

import numpy as np
from rocketpy import Environment, Flight, Function, GenericMotor, Rocket

ROCKETPY = "1.14.0"
assert version("rocketpy") == ROCKETPY, f"this script needs RocketPy {ROCKETPY} (pip install rocketpy=={ROCKETPY})"

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
TEMPLATE = ROOT / "templates" / "rocket.passive_axisymmetric"
OUT = HERE / "example"
G0 = 9.80665

# The world of the RocketPy check case (README.md): a flat Earth with constant gravity,
# RocketPy's standard atmosphere, a 6 m/s wind from the west, a 5.2 m rail at 85 degrees
# towards north.
HEADING_DEG = 0.0
INCLINATION_DEG = 85.0
RAIL_LENGTH = 5.2
WIND_EAST = 6.0


def read_jsonc(text):
    """JSON with // and /* */ comments, outside strings."""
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
            i = text.index("\n", i) - 1
        elif text.startswith("/*", i):
            i = text.index("*/", i) + 1
        else:
            out.append(c)
        i += 1
    return json.loads("".join(out))


def read_eng_header(text):
    """The RASP file's diameter and length (m), and its propellant and total masses (kg)."""
    for line in text.splitlines():
        line = line.strip()
        if line and not line.startswith(";"):
            fields = line.split()
            return float(fields[1]) / 1000, float(fields[2]) / 1000, float(fields[4]), float(fields[5])
    raise ValueError("no header in the motor file")


def read_eng_end(text):
    """The time of the thrust curve's last point (s)."""
    lines = [line.split(";")[0].split() for line in text.splitlines()]
    points = [fields for fields in lines if len(fields) == 2]
    return float(points[-1][0])


def table(points, input_name):
    return {"table": {"axes": [[p[0] for p in points]], "values": [p[1] for p in points]},
            "inputs": [input_name], "out_of_range": "clamp"}


def main():
    template = read_jsonc((TEMPLATE / "template.jsonc").read_text(encoding="utf-8"))
    inputs = template["example_inputs"]["inputs"]
    openrocket = json.loads((ROOT / "tests" / "openrocket" / "example_rocket.json").read_text(encoding="utf-8"))
    assert openrocket["inputs"] == inputs, "make tests/openrocket/example_rocket.json again first"
    nose_input = inputs["body"][0]
    fins_input = inputs["fins"]
    motor_input = inputs["motor"]
    eng_path = TEMPLATE / motor_input["file"]
    diameter, length, propellant, total = read_eng_header(eng_path.read_text(encoding="utf-8"))
    radius = nose_input["diameter"] / 2

    env = Environment(gravity=G0, latitude=0.0, longitude=0.0, elevation=0.0)
    env.set_atmospheric_model(type="custom_atmosphere", wind_u=WIND_EAST, wind_v=0.0)
    env.earth_rotation_vector = [0.0, 0.0, 0.0]

    # The motor as Rigg's method takes it (docs/simplifications.md): a casing, a thin tube of
    # the motor's size with the mass the file gives without the propellant, centred on the
    # motor's middle, and the propellant, whose mass falls with the impulse delivered, centred
    # there too. RocketPy's GenericMotor takes the propellant as a solid cylinder of the
    # motor's size; Rigg's grain is hollow, which changes the pitch inertia by 0.1 kg m^2 per
    # kilogram of propellant times 1e-4 (README.md).
    casing = total - propellant
    r = diameter / 2
    motor = GenericMotor(
        thrust_source=str(eng_path), burn_time=read_eng_end(eng_path.read_text(encoding="utf-8")), chamber_radius=r, chamber_height=length, chamber_position=length / 2,
        propellant_initial_mass=propellant, nozzle_radius=motor_input["exit_diameter"] / 2,
        dry_mass=casing, center_of_dry_mass_position=length / 2,
        dry_inertia=(casing * (r * r / 2 + length * length / 12), casing * (r * r / 2 + length * length / 12),
                     casing * r * r),
        nozzle_position=0.0, coordinate_system_orientation="nozzle_to_combustion_chamber")

    # The rocket without its motor: OpenRocket's mass properties and drag (RocketPy computes
    # neither), positions aft of the nose tip.
    structure = openrocket["structure"]
    aero = openrocket["aerodynamics"]
    drag = Function(list(zip(aero["mach"], aero["cd"])), interpolation="linear", extrapolation="constant")
    rocket = Rocket(radius=radius, mass=structure["mass"], inertia=(structure["iyy"], structure["iyy"], structure["ixx"]),
                    power_off_drag=drag, power_on_drag=drag, center_of_mass_without_motor=structure["xcg"],
                    coordinate_system_orientation="nose_to_tail")
    rocket.add_motor(motor, position=motor_input["position"])
    nose = rocket.add_nose(length=nose_input["length"], kind="tangent", position=0.0)
    fins = rocket.add_trapezoidal_fins(n=fins_input["count"], root_chord=fins_input["root_chord"],
                                       tip_chord=fins_input["tip_chord"], span=fins_input["span"],
                                       position=fins_input["position"], sweep_length=fins_input["sweep"])
    assert abs(rocket.area - openrocket["reference_area"]) < 1e-15

    burnout = float(motor.burn_out_time)
    summary = {
        "made_by": "tests/rocketpy/make_example_flight.py, with RocketPy " + ROCKETPY,
        "centre_of_dry_mass": float(rocket.center_of_dry_mass_position),
        "launch": {"mass": float(rocket.total_mass(0.0)), "xcg": float(rocket.center_of_mass(0.0))},
        "burnout": {"time": burnout, "mass": float(rocket.total_mass(burnout)),
                    "xcg": float(rocket.center_of_mass(burnout))},
        "static_margin_at_launch": float(rocket.static_margin(0.0)),
        "cna": {f"{m:.1f}": float(rocket.total_lift_coeff_der(m)) for m in (0.0, 0.4, 0.8)},
        "xcp": {f"{m:.1f}": float(rocket.cp_position(m)) for m in (0.0, 0.4, 0.8)},
    }

    flight = Flight(rocket=rocket, environment=env, rail_length=RAIL_LENGTH, inclination=INCLINATION_DEG,
                    heading=HEADING_DEG, terminate_on_apogee=True, max_time_step=0.01, rtol=1e-11,
                    atol=[1e-9] * 6 + [1e-13] * 4 + [1e-12] * 3, ode_solver="DOP853")
    rows = np.array(flight.solution)
    summary["flight"] = {"rail_exit_time": float(flight.out_of_rail_time),
                         "rail_exit_speed": float(flight.out_of_rail_velocity),
                         "apogee": float(flight.apogee), "apogee_time": float(flight.apogee_time),
                         "apogee_north": float(flight.apogee_y), "apogee_east": float(flight.apogee_x),
                         "max_mach": float(flight.max_mach_number)}
    start = rows[0]

    # The check's times: the start, a time on the rail, and every 0.25 s from burnout, where the
    # boost phase ends in both programs at the end of the thrust curve, until shortly before the
    # apogee, which each program finds at a time of its own.
    # Flukt's recorders count their rows from each phase's start: 0.25 s is on the rail.
    rail_time = 0.25
    assert flight.out_of_rail_time > rail_time + 0.05
    times = [0.0, rail_time] + [burnout + 0.25 * k for k in range(1000) if burnout + 0.25 * k <= flight.apogee_time - 0.3]
    reference = []
    for t in times:
        i = max(int(np.searchsorted(rows[:, 0], t, side="right")) - 1, 0)
        i = min(i, len(rows) - 2)
        a, b = rows[i], rows[i + 1]
        h = b[0] - a[0]
        s = (t - a[0]) / h
        h00, h10, h01, h11 = 2 * s**3 - 3 * s**2 + 1, s**3 - 2 * s**2 + s, -2 * s**3 + 3 * s**2, s**3 - s**2
        pos = [h00 * a[k] + h10 * h * a[k + 3] + h01 * b[k] + h11 * h * b[k + 3] for k in (1, 2, 3)]
        q = [a[k] + s * (b[k] - a[k]) for k in (7, 8, 9, 10)]
        n = math.sqrt(sum(x * x for x in q))
        e0, e1, e2, e3 = (x / n for x in q)
        # RocketPy's third body axis (towards the nose) in east, north, up.
        axis_east = 2 * (e1 * e3 + e0 * e2)
        axis_north = 2 * (e2 * e3 - e0 * e1)
        axis_up = 1 - 2 * (e1 * e1 + e2 * e2)
        reference.append([t, pos[1], pos[0], pos[2], axis_north, axis_east, -axis_up])

    OUT.mkdir(exist_ok=True)
    made = "Made by tests/rocketpy/make_example_flight.py with RocketPy " + ROCKETPY + "."
    with io.open(OUT / "example_reference.csv", "w", encoding="utf-8", newline="\n") as f:
        f.write("# RocketPy " + ROCKETPY + "'s flight of the template's example rocket, to shortly before the apogee.\n")
        f.write("# " + made + "\n")
        f.write("# cdm.*: the centre of dry mass, m; body.x_axis: the rocket's axis in north, east, down.\n")
        f.write("time,cdm.north,cdm.east,cdm.altitude,body.x_axis.x,body.x_axis.y,body.x_axis.z\n")
        for row in reference:
            f.write(",".join(repr(round(float(x), 9)) for x in row) + "\n")

    top = math.ceil((flight.apogee + 200) / 100) * 100
    heights = np.linspace(0.0, top, int(top / 10) + 1)
    tropopause = float(env.temperature.source[2][0])
    atmosphere = {"format_version": 1, "setup": {"variables": {
        "rp.density": table([[float(h), float(env.density(h))] for h in heights], "geo.altitude"),
        "rp.pressure": table([[float(h), float(env.pressure(h))] for h in heights], "geo.altitude"),
        "rp.temperature": table([[0.0, float(env.temperature(0.0))], [tropopause, float(env.temperature(tropopause))]],
                                "geo.altitude"),
        "rp.gas_constant": float(env.air_gas_constant)}}}
    with io.open(OUT / "example_atmosphere.jsonc", "w", encoding="utf-8", newline="\n") as f:
        f.write("// RocketPy " + ROCKETPY + "'s standard atmosphere as tables of altitude, to " + str(int(top)) + " m. " + made + "\n")
        json.dump(atmosphere, f, indent=1)
        f.write("\n")

    # RocketPy's state is the centre of dry mass, of the rocket with the motor's casing, which
    # starts where its rail puts it.
    xcdm = float(rocket.center_of_dry_mass_position)
    north0, east0, up0 = float(start[2]), float(start[1]), float(start[3])
    elevation = math.radians(INCLINATION_DEG)
    scenario = f"""// Check case of the template's example rocket (tests/rocketpy/README.md, "The example rocket"):
// RocketPy {ROCKETPY}'s flight of the rocket the example inputs describe, from its rail to shortly
// before the apogee, in the RocketPy check case's world: a flat Earth with constant gravity,
// RocketPy's atmosphere, and a 6 m/s wind from the west. RocketPy gives the centre of dry mass of
// the rocket with the motor's casing, {xcdm:.9f} m aft of the nose tip; the check records it.
// {made} Do not edit.
{{
  "format_version": 1,
  "description": "Check case: RocketPy's flight of the template's example rocket",
  "include": ["example_atmosphere.jsonc"],

  "vehicle": {{ "file": "../vehicle.jsonc", "profile": "ballistic", "inputs": {{ "rail_length": {RAIL_LENGTH} }} }},

  "run": {{ "central_body": "flat_earth" }},

  "setup": {{
    "integrator": {{ "method": "dop853", "rtol": 1e-10, "atol": 1e-10, "max_step": 0.01 }},

    // The vehicle's reference point is the nose tip, ahead of the centre of dry mass on the
    // rail at {INCLINATION_DEG:g} degrees towards north.
    "initial_state": {{
      "position": {{ "local": {{ "north": {north0 + xcdm * math.cos(elevation)!r}, "east": {east0!r},
                              "altitude": {up0 + xcdm * math.sin(elevation)!r} }} }},
      "attitude": {{ "launch": {{ "azimuth": {HEADING_DEG:g}, "elevation": {{ "value": {INCLINATION_DEG:g}, "unit": "deg" }} }} }}
    }},

    // The centre of dry mass, along the rocket's axis (north, east, down).
    "variables": {{
      "cdm.north": "geo.north - {xcdm!r} * body.x_axis.x",
      "cdm.east": "geo.east - {xcdm!r} * body.x_axis.y",
      "cdm.altitude": "geo.altitude + {xcdm!r} * body.x_axis.z"
    }},

    "models": {{
      "gravity": {{ "type": "constant" }},
      "atmosphere": {{ "type": "custom", "density": "rp.density", "pressure": "rp.pressure",
                      "temperature": "rp.temperature", "gas_constant": "rp.gas_constant" }},
      "wind": {{ "type": "ned", "components": [0, {WIND_EAST}, 0] }}
    }},

    "record": {{
      "check": {{ "variables": ["time", "cdm.north", "cdm.east", "cdm.altitude", "body.x_axis"], "every": 0.25 }}
    }},

    "stop": "geo.velocity_ned.z > 0 && geo.speed > 1"
  }}
}}
"""
    (OUT / "example.jsonc").write_text(scenario, encoding="utf-8", newline="\n")
    (OUT / "example_rocketpy.json").write_text(json.dumps(summary, indent=1) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps(summary, indent=1))
    print(f"start of the centre of dry mass: north {north0:.6f}, east {east0:.6f}, up {up0:.6f}; "
          f"{len(reference)} rows to {times[-1]:.2f} s")


if __name__ == "__main__":
    main()
