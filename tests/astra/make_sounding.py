"""Writes the made-up sounding of the ASTRA check (tests/astra/README.md), check.sounding, in the
University of Wyoming's text format, which ASTRA reads.

A summer's day at a launch site 50 m above sea level: the temperature falls by 6.5 K a kilometre
to a tropopause at 12 km, stays at -58 C to 20 km and rises by 1.5 K a kilometre above; the
pressure follows from the hydrostatic equation. The wind is from the west, with a jet of 60 knots
at 11.5 km, turns through the south to the east above 18 km, where it is weak, and blows from the
east at up to 25 knots above, as in summer. Run with any Python 3:

    python tests/astra/make_sounding.py tests/astra/check.sounding
"""

import math
import sys

R_AIR = 287.05
G0 = 9.80665
R0 = 6356766.0


def temperature_c(z):
    if z < 12000:
        return 18.0 - 6.5e-3 * (z - 50)
    if z < 20000:
        return 18.0 - 6.5e-3 * (12000 - 50)
    return 18.0 - 6.5e-3 * (12000 - 50) + 1.5e-3 * (z - 20000)


def wind(z):
    """Direction (deg, where it blows from) and speed (knots)."""
    km = z / 1000.0
    if km < 18:
        speed = 6 + 54 * math.exp(-((km - 11.5) / 4.0) ** 2)
        direction = 250 + 20 * min(km, 11.5) / 11.5
    elif km < 21:
        # Turning from the west through the south to the east, weakest at 19.5 km.
        f = (km - 18) / 3
        speed = 6 + 54 * math.exp(-((18 - 11.5) / 4.0) ** 2)
        speed = speed + (8 - speed) * f if km < 19.5 else 3 + (8 - 3) * (km - 19.5) / 1.5
        speed = max(speed, 3)
        direction = 270 - 180 * f
    else:
        speed = 8 + 17 * min((km - 21) / 12, 1.0)
        direction = 90
    return direction, speed


def main(path):
    lines = [
        "Made-up sounding of Rigg's ASTRA check (tests/astra/make_sounding.py)",
        "",
        "-----------------------------------------------------------------------------",
        "   PRES   HGHT   TEMP   DWPT   RELH   MIXR   DRCT   SKNT   THTA   THTE   THTV",
        "    hPa     m      C      C      %    g/kg    deg   knot     K      K      K ",
        "-----------------------------------------------------------------------------",
    ]
    z, p = 50.0, 100800.0
    step = 250.0
    while z <= 36000:
        t = temperature_c(z)
        direction, speed = wind(z)
        theta = (t + 273.15) * (1000.0 / (p / 100)) ** 0.2857
        lines.append("%7.1f%7d%7.1f%7.1f%7d%7.2f%7d%7d%7.1f%7.1f%7.1f" % (
            p / 100, round(z), t, t - 8, 55, 3.0, round(direction), round(speed), theta, theta + 5, theta + 0.5))
        # Up to the next level by the hydrostatic equation, in ten parts.
        for k in range(10):
            zz = z + step * (k + 0.5) / 10
            g = G0 * (R0 / (R0 + zz)) ** 2
            p *= math.exp(-g / (R_AIR * (temperature_c(zz) + 273.15)) * step / 10)
        z += step
    lines.append("")
    lines.append("Station information and sounding indices")
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main(sys.argv[1])
