"""Flies the balloon of Rigg's ASTRA check with ASTRA (tests/astra/README.md) and writes what the
check compares Flukt's flight with:

- astra_air.csv: ASTRA's air and wind, from its smoothing splines of the sounding, every 25 m from
  the launch site to 40 km, as a sounding that rigg import reads;
- astra_flight.csv: ASTRA's flight, every 3 s: its altitude, and its drift north and east in
  metres as ASTRA adds it up (and its latitude and longitude);
- astra_flight.json: the balloon, and what ASTRA found, with the versions it ran with.

Run in an environment of ASTRA's own, with ASTRA's source in a folder of its own:

    python make_reference.py <folder of ASTRA's source> tests/astra/check.sounding tests/astra
"""

import datetime
import json
import math
import os
import platform
import subprocess
import sys


def main(astra_dir, sounding, out):
    sys.path.insert(0, os.path.abspath(astra_dir))
    import numpy
    import scipy

    from astra import available_balloons_parachutes as abp
    from astra import flight_tools as ft
    from astra import global_tools as tools
    from astra.simulator import flight
    from astra.weather import soundingEnvironment

    # The launch: 50 m above sea level. A UTC offset other than zero keeps ASTRA from asking
    # Google for one; a sounding's air does not depend on the time.
    env = soundingEnvironment(launchSiteLat=50.0, launchSiteLon=10.0, launchSiteElev=50.0,
                              dateAndTime=datetime.datetime(2026, 7, 1, 12, 0), soundingFile=sounding,
                              timeFromSounding=0.0, distanceFromSounding=0.0, inflationTemperature=18.0,
                              UTC_offset=2.0)
    # A Totex TA1000 lifting a payload train as heavy as itself, filled to a nozzle lift of
    # 1.7 kg; a 48-inch parachute. One flight: ASTRA's own values, without its Monte Carlo
    # perturbations.
    balloon, payload, nozzle_lift, parachute = "TA1000", 1.0, 1.7, "SPH48"
    sim = flight(balloonGasType="Helium", balloonModel=balloon, nozzleLift=nozzle_lift,
                 payloadTrainWeight=payload, environment=env, parachuteModel=parachute, numberOfSimRuns=1,
                 trainEquivSphereDiam=0.1, maxFlightTime=18000)
    result, solution = sim.fly(0, env.dateAndTime)

    # The air and the wind, as ASTRA flies through them.
    with open(os.path.join(out, "astra_air.csv"), "w", newline="\n") as f:
        f.write("# ASTRA's air and wind for Rigg's ASTRA check, from its smoothing splines of check.sounding "
                "(tests/astra/make_reference.py).\n")
        f.write("height (m),pressure (hPa),temperature (degC),direction (deg),speed (kt),"
                "air density (kg/m^3),air viscosity (Pa s)\n")
        for z in numpy.arange(50.0, 40000.0 + 1.0, 25.0):
            f.write("%r,%r,%r,%r,%r,%r,%r\n" % (
                float(z), float(env.getPressure(z)), float(env.getTemperature(z)),
                float(env.getWindDirection(z)), float(env.getWindSpeed(z)), float(env.getDensity(z)),
                float(env.getViscosity(z))))

    # The flight, and the drift in metres as ASTRA adds it up from the wind at each sample.
    times = list(result.timeVector)
    altitudes = list(result.altitudeProfile)
    north, east = [0.0], [0.0]
    for z in altitudes[1:]:
        u, v = tools.dirspeed2uv(env.getWindDirection(z), env.getWindSpeed(z) * 0.514444)
        north.append(north[-1] + float(v) * sim.samplingTime)
        east.append(east[-1] + float(u) * sim.samplingTime)
    with open(os.path.join(out, "astra_flight.csv"), "w", newline="\n") as f:
        f.write("# ASTRA's flight of Rigg's ASTRA check (tests/astra/make_reference.py), every 3 s.\n")
        f.write("time (s),altitude (m),north (m),east (m),latitude (deg),longitude (deg)\n")
        for k in range(len(times)):
            f.write("%r,%r,%r,%r,%r,%r\n" % (float(times[k]), float(altitudes[k]), north[k], east[k],
                                             float(result.latitudeProfile[k]), float(result.longitudeProfile[k])))

    gas_molar_mass = ft.MIXEDGAS_MOLECULAR_MASS["Helium"]
    top = max(range(len(altitudes)), key=lambda k: altitudes[k])
    try:
        commit = subprocess.run(["git", "-C", astra_dir, "rev-parse", "HEAD"], capture_output=True, text=True,
                                check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        commit = "unknown"
    summary = {
        "balloon": balloon,
        "balloon_mass": sim._balloonWeight,
        "payload_mass": payload,
        "nozzle_lift": nozzle_lift,
        "gas": "Helium",
        "gas_molar_mass": gas_molar_mass,
        "air_molar_mass": ft.MOLECULAR_MASS["air"],
        "molar_gas_constant": 8.31447,
        "gas_mass": sim._gasMassAtInflation,
        "burst_diameter": sim._burstDiameter[0],
        "parachute": parachute,
        "parachute_reference_area": abp.parachutes[parachute],
        "parachute_cd": sim._parachuteCD[0],
        "remains_fraction": sim._balloonReturnFraction[0],
        "train_sphere_diameter": sim.trainEquivSphereDiam,
        "cd": {"high": sim._highCD[0], "low": sim._lowCD[0], "transition": sim._transition[0] * 1e5,
               "band": sim._ReBand[0] * 1e5},
        "launch": {"latitude": env.launchSiteLat, "longitude": env.launchSiteLon, "elevation": env.launchSiteElev},
        "burst_altitude": sim._lastFlightBurstAlt,
        "highest": {"time": float(times[top]), "altitude": float(altitudes[top])},
        "landing": {"time": float(times[-1]), "north": north[-1], "east": east[-1],
                    "latitude": float(result.latitudeProfile[-1]), "longitude": float(result.longitudeProfile[-1])},
        "sampling_time": sim.samplingTime,
        "versions": {"astra_commit": commit, "python": platform.python_version(), "numpy": numpy.__version__,
                     "scipy": scipy.__version__},
    }
    with open(os.path.join(out, "astra_flight.json"), "w", newline="\n") as f:
        json.dump(summary, f, indent=2)
        f.write("\n")
    print(json.dumps({k: summary[k] for k in ("gas_mass", "burst_diameter", "burst_altitude", "highest", "landing")},
                     indent=2))


if __name__ == "__main__":
    main(*sys.argv[1:4])
