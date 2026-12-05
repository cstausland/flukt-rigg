"""Makes the RocketPy check case of the template rocket.passive_axisymmetric (README.md).

The rocket and its flight are those of Flukt's comparison with RocketPy, in Flukt's
tests/data/rocketpy, which names the version of RocketPy that made it: rocketpy_values.jsonc
has the rocket's numbers as RocketPy computes them, rocketpy_flight.csv RocketPy's flight.
This script writes, into the folder it is in:

- tables/*.csv: the rocket's tables in RocketPy's conventions, which the test imports with
  rigg import: positions from the centre of dry mass, positive towards the nose; the pitch
  damping per omega d / V, from the lift slopes of the surfaces;
- rocket.json: the numbers the test fills slots with;
- checks/rocketpy_atmosphere.jsonc: RocketPy's atmosphere as tables;
- checks/rocketpy_reference.csv: RocketPy's flight at the check's times, as Flukt writes
  recorders.

Run it with Flukt's folder of RocketPy data:
    python tests/rocketpy/make_check_case.py <Flukt's folder>/tests/data/rocketpy
It needs only Python's own library.
"""

import csv
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

# The nose tip is 1.28 m ahead of the centre of dry mass: make_rocketpy_reference.py adds the
# nose with rocket.add_nose(length=0.55, kind="von karman", position=1.28), in RocketPy's
# coordinates "tail_to_nose" from the centre of dry mass.
NOSE_TIP = 1.28


def read_jsonc(path):
    with open(path, encoding="utf-8") as f:
        lines = [line for line in f if not line.lstrip().startswith("//")]
    return json.loads("".join(lines))


def interpolate(axis, values, x):
    if x <= axis[0]:
        return values[0]
    for i in range(1, len(axis)):
        if x <= axis[i]:
            t = (x - axis[i - 1]) / (axis[i] - axis[i - 1])
            return values[i - 1] + t * (values[i] - values[i - 1])
    return values[-1]


def write_csv(name, comment, header, rows):
    path = os.path.join(HERE, "tables", name)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        for line in comment:
            f.write("# " + line + "\n")
        f.write(",".join(header) + "\n")
        for row in rows:
            f.write(",".join(repr(round(x, 12)) for x in row) + "\n")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    source = sys.argv[1]
    v = read_jsonc(os.path.join(source, "rocketpy_values.jsonc"))["setup"]
    rp = v["variables"]
    os.makedirs(os.path.join(HERE, "tables"), exist_ok=True)
    os.makedirs(os.path.join(HERE, "checks"), exist_ok=True)
    # Flukt's flight file starts "# RocketPy <version>, made by ...".
    with open(os.path.join(source, "rocketpy_flight.csv"), encoding="utf-8") as f:
        version = f.readline().split()[2].rstrip(",")
    made_from = f"Made by make_check_case.py from RocketPy {version}'s numbers (Flukt's tests/data/rocketpy)."

    # Aerodynamics: each surface's lift slope on the reference area, at its position ahead of
    # the centre of dry mass, which is also the centre of mass: the propellant is centred on it.
    surfaces = [("nose", rp["rp.nose_x"]), ("fins", rp["rp.fins_x"]), ("tail", rp["rp.tail_x"])]

    def slope(name, mach):
        if name == "fins":  # Below Mach 0.8: C / (2 + sqrt(4 + K^2 (1 - M^2))).
            k = rp["rp.fins_lift_k"]
            return rp["rp.fins_lift_c"] / (2 + math.sqrt(4 + k * k * (1 - mach * mach)))
        return rp["rp.%s_lift_slope" % name]

    d = rp["rp.diameter"]
    machs = [round(0.05 * i, 2) for i in range(17)]
    cna, cp, cmq = [], [], []
    for m in machs:
        slopes = [(slope(name, m), x) for name, x in surfaces]
        total = sum(s for s, _ in slopes)
        cna.append((m, total))
        cp.append((m, sum(s * x for s, x in slopes) / total))
        # A pitch rate q turns the air at a surface x ahead of the centre of mass by -q x / V;
        # its normal force then gives the moment -q S sum(cl x^2) q / V: per q d / V,
        # -sum(cl x^2) / d^2.
        cmq.append((m, -sum(s * x * x for s, x in slopes) / (d * d)))
    write_csv("cna.csv", [made_from, "Normal force coefficient slope [1/rad] on RocketPy's reference area."],
              ["mach", "cna"], cna)
    write_csv("cp.csv", [made_from, "Centre of pressure [m] from the centre of dry mass, positive towards the nose."],
              ["mach", "cp"], cp)
    write_csv("cmq.csv", [made_from, "Pitch damping coefficient per q d / V, d the diameter, from the surfaces' lift slopes."],
              ["mach", "cmq"], cmq)
    for name in ("cd_power_on", "cd_power_off"):
        table = rp["rp." + name]["table"]
        write_csv(name + ".csv", [made_from, "Drag coefficient, along the rocket's axis, with the motor %s." %
                                  ("burning" if name.endswith("on") else "burnt out")],
                  ["mach", "cd"], list(zip(table["axes"][0], table["values"])))

    # Mass and inertia: the propellant leaves at the thrust over the exhaust velocity.
    thrust = rp["rp.thrust"]["table"]
    t_axis, f_values = thrust["axes"][0], thrust["values"]
    write_csv("thrust.csv", [made_from, "Thrust [N] against the time since ignition."], ["time", "thrust"],
              list(zip(t_axis, f_values)))
    initial_mass = v["vehicle"]["mass"]["initial"]
    dry_mass = rp["rp.dry_mass"]
    ve = rp["rp.exhaust_velocity"]
    times = sorted(set([round(0.01 * i, 2) for i in range(int(round(t_axis[-1] / 0.01)) + 1)] + list(t_axis)))
    impulse, last_t = 0.0, 0.0
    mass, ixx, iyy = [], [], []
    for t in times:
        impulse += 0.5 * (interpolate(t_axis, f_values, last_t) + interpolate(t_axis, f_values, t)) * (t - last_t)
        last_t = t
        m = initial_mass - impulse / ve
        propellant = m - dry_mass
        mass.append((t, m))
        ixx.append((t, rp["rp.dry_inertia_axial"] + propellant * rp["rp.propellant_inertia_axial_per_kg"]))
        iyy.append((t, rp["rp.dry_inertia_transverse"] + propellant * rp["rp.propellant_inertia_transverse_per_kg"]))
    write_csv("mass.csv", [made_from, "Mass [kg] against the time since ignition."], ["time", "mass"], mass)
    write_csv("ixx.csv", [made_from, "Axial moment of inertia [kg m^2] against the time since ignition."], ["time", "ixx"], ixx)
    write_csv("iyy.csv", [made_from, "Transverse moment of inertia about the centre of mass [kg m^2] against the time since ignition."],
              ["time", "iyy"], iyy)

    # The numbers the test fills slots with.
    with open(os.path.join(HERE, "rocket.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({
            "comment": made_from + " Lengths in m, areas in m^2.",
            "reference_area": rp["rp.area"],
            "reference_length": d,
            "nose_tip_ahead_of_centre_of_dry_mass": NOSE_TIP,
            "nozzle_position": NOSE_TIP + rp["rp.nozzle_to_cdm"],
            "rail_length": rp["rp.rail_length"],
            "wind_east": rp["rp.wind_east"],
            "elevation": v["initial_state"]["attitude"]["launch"]["elevation"],
            "azimuth": v["initial_state"]["attitude"]["launch"]["azimuth"],
        }, f, indent=2)
        f.write("\n")

    # RocketPy's atmosphere, for the check scenario.
    atmosphere = {"format_version": 1, "setup": {"variables": {
        name: rp[name] for name in ("rp.density", "rp.pressure", "rp.temperature", "rp.gas_constant")}}}
    with open(os.path.join(HERE, "checks", "rocketpy_atmosphere.jsonc"), "w", encoding="utf-8", newline="\n") as f:
        f.write(f"// RocketPy {version}'s standard atmosphere as tables of altitude. " + made_from + "\n")
        json.dump(atmosphere, f, indent=2)
        f.write("\n")

    # RocketPy's flight at the check's times: the centre of dry mass (north, east, altitude)
    # by Hermite interpolation of the positions and velocities RocketPy gives, and the rocket's
    # axis in north, east and down from its attitude quaternion.
    with open(os.path.join(source, "rocketpy_flight.csv"), encoding="utf-8") as f:
        rows = [[float(x) for x in r] for r in csv.reader(line for line in f if not line.startswith("#") and not line.startswith("time"))]
    # Flukt's recorders count their rows from the start of each phase. The rail ends at a time
    # of each program's own; the boost ends exactly at the end of the thrust table, 3.3 s, in
    # both. The check's times are therefore the start, a time on the rail, and every 0.25 s from
    # burnout to the apogee.
    burnout = t_axis[-1]
    times = [0.0, 0.25] + [round(burnout + 0.25 * k, 10) for k in range(1000) if burnout + 0.25 * k <= rows[-1][0]]
    out = []
    for t in times:
        i = max(j for j in range(len(rows) - 1) if rows[j][0] <= t) if t > 0 else 0
        a, b = rows[i], rows[i + 1]
        h = b[0] - a[0]
        s = (t - a[0]) / h
        h00, h10, h01, h11 = 2*s**3 - 3*s**2 + 1, s**3 - 2*s**2 + s, -2*s**3 + 3*s**2, s**3 - s**2
        pos = [h00 * a[k] + h10 * h * a[k + 3] + h01 * b[k] + h11 * h * b[k + 3] for k in (1, 2, 3)]
        q = [a[k] + s * (b[k] - a[k]) for k in (7, 8, 9, 10)]
        n = math.sqrt(sum(x * x for x in q))
        e0, e1, e2, e3 = (x / n for x in q)
        # RocketPy's third body axis (towards the nose) in east, north, up.
        axis_east = 2 * (e1 * e3 + e0 * e2)
        axis_north = 2 * (e2 * e3 - e0 * e1)
        axis_up = 1 - 2 * (e1 * e1 + e2 * e2)
        out.append([t, pos[1], pos[0], pos[2], axis_north, axis_east, -axis_up])
    with open(os.path.join(HERE, "checks", "rocketpy_reference.csv"), "w", encoding="utf-8", newline="\n") as f:
        f.write(f"# RocketPy {version}'s flight of its 5-inch hobby rocket to the apogee, every 0.25 s.\n")
        f.write("# " + made_from + "\n")
        f.write("# cdm.*: the centre of dry mass, m; body.x_axis: the rocket's axis in north, east, down.\n")
        f.write("time,cdm.north,cdm.east,cdm.altitude,body.x_axis.x,body.x_axis.y,body.x_axis.z\n")
        for r in out:
            f.write(",".join(repr(round(x, 9)) for x in r) + "\n")
    print("wrote the tables, rocket.json and the check's atmosphere and reference (%d rows)" % len(out))


if __name__ == "__main__":
    main()
