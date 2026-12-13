# The ASTRA check of aerostat.balloon

ASTRA is the University of Southampton's flight planner for high-altitude balloons (Sóbester and others, "High Altitude Gas Balloon Trajectory Prediction: a Monte Carlo Model", AIAA Journal 52(4), 2014), open source under the BSD licence at <https://github.com/sobester/astra_simulator>. It flies a balloon's height alone: it lets the wind carry the balloon exactly, and adds up the drift from the wind afterwards, in steps of 3 s. Flukt flies the balloon in three dimensions through the air, carried by the wind through its drag. This check flies one balloon through one sounding in both, to show how far apart those two ways of flying put the landing, and what else differs.

## The balloon and the sounding

- A Totex TA1000 balloon of 1.0 kg, ASTRA's mean burst diameter for it, 8.498 m, and 3 % of it coming down with the payload after the burst.
- Helium, as ASTRA mixes it: 94.5 % helium and 5.5 % air by moles.
- A nozzle lift of 1.7 kg, so a free lift of 0.7 kg, which ASTRA fills with 0.6154 kg of gas.
- A payload train of 1.0 kg, which ASTRA takes as a sphere 0.1 m across.
- A 48-inch parachute (ASTRA's SPH48), of 0.84 m^2 and a drag coefficient of 0.9, open at once.
- The launch 50 m above sea level, the landing at sea level, as ASTRA has it.
- A made-up sounding of a summer's day (`check.sounding`, written by `make_sounding.py`). The wind is from the west at the ground and in a jet of 60 knots at 11.5 km. Above 18 km it turns through the south to blow from the east, at up to 25 knots.

The payload train weighs as much as the balloon on purpose. In ASTRA's descent the weight counts the remains of the balloon as a fraction of the payload, and the mass counts them as a fraction of the balloon. With the two equal, the weight and the mass agree.

## What each does

ASTRA (`make_reference.py`) flies one flight with its own values, without its Monte Carlo perturbations. It writes:

- `astra_flight.csv`: the flight every 3 s, with the drift in metres as ASTRA adds it up;
- `astra_flight.json`: the balloon, what ASTRA found, and the versions it ran with;
- `astra_air.csv`: ASTRA's air and wind every 25 m up to 40 km, from its smoothing splines of the sounding.

ASTRA smooths a sounding before it flies through it, and joins the standard atmosphere to its top. Here the smoothing moves the air from the sounding by up to 6 hPa at the ground, 4.8 K at the tropopause's corner, 6.5 degrees and 3 knots. So the check flies Flukt through ASTRA's air, not through the sounding.

The test (`tests/unit/test_astra.cpp`) does what a user would. Starting from `rigg new`, it fills the template's slots with `rigg fill`:

- The gas constant: Flukt's gas constant of air times ASTRA's ratio of the molar masses of air and gas, 1546.54 J/(kg K). That gives ASTRA's mass of gas for the free lift. ASTRA's own gas constant of air is 287.10 J/(kg K), not Flukt's 287.05, so the balloon's volume is 0.017 % smaller than ASTRA's. That raises the burst by about a metre.
- The free lift, 0.7 kg; the envelope, 1.0 kg; the burst diameter, 8.498 m; the remains, 3 %; and the payload, 1.0 kg.
- The payload's drag area, 0.00334 m^2. That is ASTRA's sphere of 0.1 m, whose Reynolds numbers keep it at ASTRA's higher drag coefficient, 0.425.
- No added mass, which ASTRA leaves out.
- The parachute's drag area, 0.756 m^2, filling at once.

It also does three things beyond `rigg fill`:

- **The drag.** `rigg import` puts in ASTRA's drag coefficient as a table of the Reynolds number: 0.425 up to 3.296e5, falling linearly to 0.225 at 3.659e5. Four points give the curve exactly.
- **The viscosity, by hand.** The template writes the air's viscosity by the US Standard Atmosphere's form of Sutherland's law. ASTRA uses its own: 1.827e-5 Pa s at 15 C, and a constant of 120 K. The check writes ASTRA's in its place. This is the one change by hand, and after it the design no longer fits the template.
- **The flight.** The scenario is `flight.jsonc`, over Flukt's flat Earth with ASTRA's constant gravity of 9.81 m/s^2. `rigg import` puts `astra_air.csv` into its wind and atmosphere.

Flukt flies the design twice, with its integrator's tolerances at 1e-10. The first time the balloon bursts where its diameter reaches the burst diameter. The second time it bursts where ASTRA's flight turns.

## What it finds

| | ASTRA | Flukt |
|---|---|---|
| Altitude after 6339 s | 33,450 m | 33,465 m (16 m higher; the most at any time) |
| Burst | flight turns at 33,450 m after 6339 s; burst said to be at 33,810 m | 33,713 m after 6372 s |
| Drift at 6339 s | 3703 m north, 36,573 m east | 3706 m north, 36,617 m east |
| Landing | after 9375 s, 6104 m north and 62,827 m east | after 9416 s, 541 m west of ASTRA's |
| Bursting where ASTRA's flight turns: descent | 3036 s | 3038 s |
| Bursting where ASTRA's flight turns: landing | | 25 m from ASTRA's, of a drift of 63 km |

The differences, from the largest:

- **ASTRA bursts early.** ASTRA checks the burst inside the function its integrator (SciPy's `odeint`) calls for the rate of change. It bursts the balloon the first time the integrator tries a moment past the burst diameter. The integrator then goes on from the last moment it kept, before the burst. So ASTRA's flight turns 33 s early, 263 m below where its balloon reaches the burst diameter. ASTRA reports the altitude of the moment it tried, 33,810 m, 360 m above where its flight turns. Flukt finds the moment the diameter reaches the burst diameter, 33,713 m, which lies between the two. The extra half minute rising through the easterlies, and the fall from higher, put Flukt's landing 541 m west of ASTRA's.
- **ASTRA's drift is summed in steps; Flukt's balloon lags behind the wind.** Over the flight, the drifts differ by up to 101 m, at 11.5 km in the jet. ASTRA adds up the drift from the wind at the end of each step of 3 s. That puts it ahead of the true sum by half a step of the change in the wind since the launch: 40 m in the jet. Flukt's balloon is carried by its drag, and there it takes about 2.4 s to follow the wind, which has grown by 26 m/s since the launch: 60 m. Both shrink again as the wind returns to what it was at the launch. Bursting where ASTRA's flight turns, the landings are 25 m apart.
- **The ascent.** The altitudes agree to 16 m in 33 km, 0.05 %, at every moment. This is not taken apart further. ASTRA's air is 0.017 % lighter than Flukt's for the same pressure and temperature, and Flukt's balloon meets the air at a slight angle as it lags behind the wind.
- **The descent.** Bursting at the same altitude, the descents take 3036 s and 3038 s. Right after the burst, while the payload still rises, ASTRA's parachute pulls it up instead of down, for half a second.

The test holds Flukt to these results with some room: the altitudes within 20 m, the drifts within 120 m, the landings within 650 m, and within 35 m and 5 s bursting where ASTRA's flight turns.

## Running ASTRA again

The test needs neither ASTRA nor its environment: it reads the files here. To make them again:

1. Get ASTRA's source into a folder of its own, outside the repository (the check used commit `b0f1567` of 2021). On Windows, a file name in ASTRA's tests has a `?`, so check out only the rest:
   ```
   git clone --no-checkout https://github.com/sobester/astra_simulator build/astra/astra_simulator
   git -C build/astra/astra_simulator checkout HEAD -- astra setup.py requirements.txt LICENSE README
   ```
2. Make an environment of its own, and install what ASTRA imports. The check used Python 3.13, NumPy 2.5.5, SciPy 1.18.1, six, grequests, deap and matplotlib:
   ```
   py -3.13 -m venv build/astra/venv
   build/astra/venv/Scripts/python -m pip install numpy scipy six grequests deap matplotlib
   ```
3. Make the sounding (with any Python) and run ASTRA:
   ```
   python tests/astra/make_sounding.py tests/astra/check.sounding
   build/astra/venv/Scripts/python tests/astra/make_reference.py build/astra/astra_simulator tests/astra/check.sounding tests/astra
   ```

ASTRA was tested on Python 2.7 and 3.6 when it was last changed. On Python 3.13 and NumPy 2 its single flight runs as it is; the check does not run its Monte Carlo flights.
