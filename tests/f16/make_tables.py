"""Makes the tables of NASA's F-16 for the check of the template aircraft.tables (README.md).

The F-16 is the one of NASA's check cases for flight simulators (NASA/TM-2015-218675), whose
DAVE-ML models Flukt translated into its own files (Flukt's examples/vehicles/f16/data). This
script reads those and writes, into the folder it is in:

- tables/*.csv: the F-16's aerodynamic and engine tables in NASA's conventions: angles and
  deflections in degrees, the engine's thrust in pounds over the Mach number, the altitude in
  feet and the power lever in per cent; the derivatives per degree of their control, with
  NASA's signs (a positive aileron rolls the aircraft left);
- f16.json: the F-16's numbers in NASA's units (feet, slugs, pounds), and the coefficients the
  model gives as numbers.

Run it with Flukt's folder of the F-16's data:
    python tests/f16/make_tables.py <Flukt's folder>/examples/vehicles/f16/data
It needs only Python's own library. The data are a work of the US Government.
"""

import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def read_jsonc(path):
    with open(path, encoding="utf-8") as f:
        lines = [line for line in f if not line.lstrip().startswith("//")]
    return json.loads("".join(lines))["setup"]["variables"]


def round12(x):
    """To twelve significant digits, far below the data's accuracy: 0.0028 for 0.056 / 20."""
    return float(f"{x:.12g}") + 0.0  # + 0.0 turns -0.0 into 0.0


def number(x):
    text = repr(round12(x))
    return text[:-2] if text.endswith(".0") else text


def write_csv(name, comment, header, rows):
    with open(os.path.join(HERE, "tables", name), "w", encoding="utf-8", newline="\n") as f:
        for line in comment:
            f.write("# " + line + "\n")
        f.write(",".join(header) + "\n")
        for row in rows:
            f.write(",".join(number(x) for x in row) + "\n")


def write_grid(name, comment, corner, table, scale=1.0, mirror=False):
    """A grid of two inputs, as Flukt reads one: the second input's points along the first row.
    With `mirror`, the first input is the size of the sideslip, and the grid is made over the
    sideslip of either sign, the values taking its sign, as NASA's model does."""
    first, second = table["axes"]
    values = table["values"]
    n = len(second)
    rows = [[x] + [scale * v for v in values[i * n:(i + 1) * n]] for i, x in enumerate(first)]
    if mirror:
        assert first[0] == 0.0 and all(v == 0.0 for v in rows[0][1:]), "the table is not zero at zero sideslip"
        rows = [[-r[0]] + [-v for v in r[1:]] for r in reversed(rows[1:])] + rows
    with open(os.path.join(HERE, "tables", name), "w", encoding="utf-8", newline="\n") as f:
        for line in comment:
            f.write("# " + line + "\n")
        f.write(corner + "," + ",".join(number(x) for x in second) + "\n")
        for row in rows:
            f.write(",".join(number(x) for x in row) + "\n")


def constant(expression, pattern):
    """A number in one of the model's expressions, found by a pattern with one group."""
    found = re.search(pattern, expression)
    assert found, (expression, pattern)
    return float(found.group(1))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    source = sys.argv[1]
    aero = read_jsonc(os.path.join(source, "f16_aero.jsonc"))
    prop = read_jsonc(os.path.join(source, "f16_prop.jsonc"))
    inertia = read_jsonc(os.path.join(source, "f16_inertia.jsonc"))
    os.makedirs(os.path.join(HERE, "tables"), exist_ok=True)
    made = "Made by make_tables.py from NASA's F-16 (NASA/TM-2015-218675), as Flukt's examples/vehicles/f16/data has it."

    def table(name):
        return aero["f16_aero." + name]["table"]

    # The deflections NASA's model normalises its derivatives by: del = el / 25 and so on.
    def divisor(name):
        return constant(aero["f16_aero." + name], r"/ ([0-9.]+)\)")
    el_norm, ail_norm, rdr_norm = divisor("del"), divisor("dail"), divisor("drdr")

    # Force and moment coefficients over the elevator and the angle of attack, in the body axes.
    write_grid("cxt.csv", [made, "Axial force coefficient, along the body x axis; rows: elevator, deg, positive trailing edge down; columns: angle of attack, deg."],
               "el\\alpha", table("cxt"))
    write_grid("cmt.csv", [made, "Pitching moment coefficient about the aerodynamic reference point; rows: elevator, deg; columns: angle of attack, deg."],
               "el\\alpha", table("cmt"))
    write_csv("czt.csv", [made, "Normal force coefficient, along the body z axis, at zero sideslip; angle of attack, deg."],
              ["alpha", "czt"], zip(table("czt")["axes"][0], table("czt")["values"]))
    # The rolling and yawing moments over the sideslip of either sign (NASA's tables are over its
    # size), and their derivatives per degree of aileron and rudder.
    write_grid("clt.csv", [made, "Rolling moment coefficient; rows: sideslip, deg; columns: angle of attack, deg."],
               "beta\\alpha", table("absCl0"), mirror=True)
    write_grid("cnt.csv", [made, "Yawing moment coefficient; rows: sideslip, deg; columns: angle of attack, deg."],
               "beta\\alpha", table("absCn0"), mirror=True)
    for name, norm, what in (("dclda", ail_norm, "Rolling moment per degree of aileron, positive rolling left"),
                             ("dcldr", rdr_norm, "Rolling moment per degree of rudder, positive trailing edge left"),
                             ("dcnda", ail_norm, "Yawing moment per degree of aileron, positive rolling left"),
                             ("dcndr", rdr_norm, "Yawing moment per degree of rudder, positive trailing edge left")):
        write_grid(name + ".csv", [made, what + f" (NASA's derivative per {number(norm)} degrees, divided by {number(norm)}); rows: sideslip, deg; columns: angle of attack, deg."],
                   "beta\\alpha", table(name), scale=1.0 / norm)
    # The damping and the rate derivatives, per p b / (2 V), q c / (2 V) or r b / (2 V).
    for name, what in (("cxq", "Axial force per q c / (2 V)"), ("czq", "Normal force per q c / (2 V)"),
                       ("cmq", "Pitching moment per q c / (2 V)"), ("cyp", "Side force per p b / (2 V)"),
                       ("cyr", "Side force per r b / (2 V)"), ("clp", "Rolling moment per p b / (2 V)"),
                       ("clr", "Rolling moment per r b / (2 V)"), ("cnp", "Yawing moment per p b / (2 V)"),
                       ("cnr", "Yawing moment per r b / (2 V)")):
        write_csv(name + ".csv", [made, what + ", body axes; angle of attack, deg."], ["alpha", name],
                  zip(table(name)["axes"][0], table(name)["values"]))

    # The engine: the thrust between idle, military and full power, linear in the power lever
    # between 0, 50 and 100 %, over the Mach number and the altitude.
    mil = prop["f16_prop.MIL_PWR"]
    machs, alts = prop["f16_prop.T_IDLE"]["table"]["axes"]
    for name in ("T_MIL", "T_MAX"):
        assert prop["f16_prop." + name]["table"]["axes"] == [machs, alts]
    rows = []
    for i, m in enumerate(machs):
        for j, h in enumerate(alts):
            k = i * len(alts) + j
            for pwr, name in ((0.0, "T_IDLE"), (mil, "T_MIL"), (100.0, "T_MAX")):
                rows.append([m, h, pwr, prop["f16_prop." + name]["table"]["values"][k]])
    write_csv("thrust.csv", [made, "Thrust, lbf, against the Mach number, the altitude in feet and the power lever in per cent;",
                             f"linear in the power lever between idle (0), military ({number(mil)}) and full afterburner (100)."],
              ["mach", "alt_ft", "pwr", "thrust_lbf"], rows)

    # The numbers.
    cy0 = aero["f16_aero.cy0"]
    cz1 = aero["f16_aero.cz1"]
    numbers = {
        "comment": made + " Lengths in ft, areas in ft^2, masses in slug, inertias in slug ft^2; coefficients per degree.",
        "reference_area": aero["f16_aero.sref"],
        "reference_span": aero["f16_aero.bspan"],
        "reference_chord": aero["f16_aero.cbar"],
        "mass": inertia["f16_inertia.XMASS"],
        "ixx": inertia["f16_inertia.XIXX"], "iyy": inertia["f16_inertia.XIYY"], "izz": inertia["f16_inertia.XIZZ"],
        "ixz": inertia["f16_inertia.XIZX"],
        # NASA's check cases put the centre of mass at 25 % of the chord, the model's reference
        # point being at 35 %: DXCG = 0.01 cbar (35 - 25) ahead of it.
        "cg_ahead_of_reference": round12(0.01 * inertia["f16_inertia.CBAR"] * (35.0 - 25.0)),
        "cy_beta": constant(cy0, r"\(\(\(([-0-9.]+)\) \* f16_aero.beta\)"),
        "cy_aileron": round12(constant(cy0, r"\(([-0-9.]+) \* f16_aero.dail\)") / ail_norm),
        "cy_rudder": round12(constant(cy0, r"\(([-0-9.]+) \* f16_aero.drdr\)") / rdr_norm),
        "cz_elevator": round12(constant(cz1, r"\(\(([-0-9.]+)\) \* f16_aero.del\)") / el_norm),
    }
    with open(os.path.join(HERE, "f16.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(numbers, f, indent=2)
        f.write("\n")
    print("wrote the tables and f16.json")


if __name__ == "__main__":
    main()
