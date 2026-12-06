# The F-16 check case

A check of the template `aircraft.tables` against NASA's F-16: the aircraft of NASA's check cases for flight simulators (NASA/TM-2015-218675, "Check-Cases for Verification of 6-Degree-of-Freedom Flight Vehicle Simulations"), with subsonic aerodynamics from wind-tunnel data, an engine with an afterburner, and a simple control system. NASA published its models in DAVE-ML at https://nescacademy.nasa.gov/flightsim/2015. Flukt translated them line by line into its own files (Flukt's `examples/vehicles/f16`), and checks them against NASA's results (Flukt's `docs/validation.md`). The data are a work of the US Government.

The test `tests/unit/test_f16.cpp` puts the F-16 into the template as a user would, from NASA's tables in NASA's own conventions, and flies it twice:

1. **Against Flukt's own F-16**, made from the same data, for 60 s with every control moving: a doublet of the elevator, the ailerons and the rudder in turn, then the throttle from the trim past military power to 64 % and back. The two must fly alike to a millionth of each quantity's largest size. This checks that the template's layout and Rigg's conversions carry NASA's model over exactly.
2. **NASA's check case 11**, trimmed level flight at 10,013 ft and Mach 0.53 for three minutes, against the range of the three tools that flew it, with the margins Flukt's own validation allows.

It leaves the design in the build folder, `build/<preset>/tests/f16_design`, to look at and to fly: `flukt run scenarios/case11.jsonc` there.

## Files

| File | What it is |
|---|---|
| `make_tables.py` | The script that makes the files below from Flukt's `examples/vehicles/f16/data`: `python tests/f16/make_tables.py <Flukt>/examples/vehicles/f16/data` |
| `tables/*.csv` | NASA's aerodynamic tables in NASA's conventions: over the angle of attack, the sideslip and the elevator in degrees; the derivatives of the controls per degree; the thrust in pounds over the Mach number, the altitude in feet and the power lever in per cent |
| `f16.json` | NASA's single values in feet, slugs and pounds, and the side and normal force derivatives that the model gives as numbers |
| `case11.jsonc` | The design's scenario of case 11: NASA's starting point, the trim, the world (J2 gravity and the US Standard Atmosphere 1976) |
| `atmos_11.csv` | NASA's results for case 11, as Flukt's `tests/data/nesc` has them: every half second, for each quantity the smallest and the largest value of the three tools |

## The design

The same steps with the command-line program, from a new design:

```
rigg new f16 --template aircraft.tables --name "NASA's F-16"
rigg fill f16/vehicle.jsonc reference_area "300 ft^2"
rigg fill f16/vehicle.jsonc reference_span "30 ft"
rigg fill f16/vehicle.jsonc reference_chord "11.32 ft"
rigg fill f16/vehicle.jsonc empty_mass "587.1595 slug"
rigg fill f16/vehicle.jsonc fuel_mass "50 slug"
rigg fill f16/vehicle.jsonc empty_ixx "9496 slug ft^2"
rigg fill f16/vehicle.jsonc empty_cg_station "-1.132 ft"
rigg fill f16/vehicle.jsonc c_roll 0
rigg import f16/vehicle.jsonc tables/clt.csv --slot c_roll --id f16_clt --input-unit alpha=deg,beta=deg --fill
rigg import f16/vehicle.jsonc tables/dclda.csv --slot c_roll --id f16_dclda --factor aileron --negate aileron --unit 1/deg --input-unit alpha=deg,beta=deg --fill
rigg import f16/vehicle.jsonc tables/clp.csv --slot c_roll --id f16_clp --factor p_hat --input-unit alpha=deg --fill
rigg import f16/vehicle.jsonc tables/cmt.csv --slot c_pitch --id f16_cmt --inputs elevator,alpha --input-unit elevator=deg,alpha=deg --fill
rigg import f16/vehicle.jsonc tables/cxt.csv --slot c_drag --id f16_cxt --inputs elevator,alpha --input-unit elevator=deg,alpha=deg
rigg import f16/vehicle.jsonc tables/thrust.csv --slot thrust --id f16_thrust --inputs aero.mach,geo.altitude,engine_throttle --unit lbf --input-unit altitude=ft,engine_throttle=% --fill
```

and so on for the other inertias, positions and tables; the test has them all. The single values come first, so that the coefficients convert to this aircraft's reference: here none do. `rigg fill c_roll 0` empties the starting aircraft's sum, so that the imports build NASA's up term by term. What each convention means:

- **Angles and deflections** are in degrees: `--input-unit alpha=deg,beta=deg,elevator=deg`. The grids over the sideslip and the angle of attack name their inputs in their corner cells (`beta\alpha`); those over the elevator say `el\alpha`, which is not the template's name, so `--inputs elevator,alpha`.
- **The control derivatives.** NASA's are per normalised deflection: the aileron's per 20 degrees, the rudder's per 30, the elevator's per 25. `make_tables.py` divides them, so that they are per degree: `--unit 1/deg`.
- **Signs.** NASA's aileron is positive when it rolls the aircraft to the left, the template's (as JSBSim's) to the right: `--negate aileron`. The rudder is positive with its trailing edge to the left and the elevator with its trailing edge down in both.
- **The rolling and yawing moments over the sideslip.** NASA's tables are over its size, and take its sign. `make_tables.py` mirrors them over the sideslip of either sign, which gives the same values.
- **Rates.** NASA's damping derivatives are per p b / (2 V), q c / (2 V) and r b / (2 V), as the template's `p_hat`, `q_hat` and `r_hat`.
- **Forces along the body axes.** NASA gives the axial, side and normal force coefficients along the body axes, the template drag, side force and lift along the wind axes. Their tables go in without `--fill`, and three expressions turn them: `c_drag` is `-(cx cos(alpha) cos(beta) + cy sin(beta) + cz sin(alpha) cos(beta))`, `c_side` is `-cx cos(alpha) sin(beta) + cy cos(beta) - cz sin(alpha) sin(beta)`, `c_lift` is `cx sin(alpha) - cz cos(alpha)`. `rigg check` notes that it does not check what they depend on. NASA's normal force at zero sideslip, `czt`, falls with the square of the sideslip, and its side force is linear in the sideslip and the controls; those numbers are in `f16.json`.
- **The centre of mass.** NASA's check cases put it at 25 % of the mean chord, 1.132 ft ahead of the aerodynamic reference point at 35 %. The reference point is at station zero, so the centre of mass is at station -1.132 ft. The engine pushes along the body x axis through both.
- **The engine.** Its thrust is linear in the power lever between idle (0 %), military power (50 %) and full afterburner (100 %), from tables over the Mach number and the altitude; a table over all three gives the same values. The template's throttle 0 to 1 is the power lever from 0 to 100 %: `--input-unit engine_throttle=%`. NASA's engine follows the lever at once: `engine_time_constant` 0.
- **The fuel.** NASA's F-16 keeps its mass. The template's fuel is a point mass of 50 slug on the centre of mass, which the engine does not use (`fuel_flow` 0), so that the mass and the inertia are NASA's.

The design differs from NASA's model in two small ways, both far below the checks: NASA's `cz` takes the sideslip in radians with pi as 3.14159265, which changes the sideslip's term by 2e-9 of itself; and the template's damping factors hold the airspeed above 1 m/s, NASA's above 0.1 ft/s.

## The checks

**Against Flukt's own F-16.** Flukt's F-16 takes the pilot's stick, pedals and throttle, which its control system, with its stability augmentation and autopilot off, turns into deflections: the elevator -25 degrees per unit of stick, the aileron -21.5, the rudder -30 per unit of pedal plus 0.008 of the aileron, and the power lever 100 % per unit of throttle. The template's F-16 gets the same deflections directly, in radians and with its aileron's sign. Both are trimmed alike, the elevator, the throttle and the pitch attitude, and flown for 60 s. The test compares the position (north and east of the start, and the altitude), the attitude, the body rates, the velocity, the airspeed, the Mach number, the angles of attack and sideslip, and the aerodynamic force and moment.

**NASA's check case 11.** The template's F-16 flies `case11.jsonc`, and the test compares it with the tools' range every half second: the altitude, the attitude, the body rates, the velocity, the airspeed, the Mach number, the aerodynamic force and the rolling moment. The tools trimmed the F-16 a little differently, so a flight may be outside their range by a margin, the same as in Flukt's validation (Flukt's `tests/validation/test_nesc_f16.cpp`): 0.5 ft of altitude, 0.05 degrees of pitch, 0.05 kt and so on, or 5 % of the range where that is larger. The pitching and yawing moments are not compared, since the tools give them about different points.

## Results

**Against Flukt's own F-16**, every quantity is within 1.6e-7 of its largest size during the flight: the largest difference is the pitching moment's at the end of the elevator doublet. The position differs by 15 µm at most, after 7.3 km north and as far east. The difference left is the integrator's error, which the test holds down by flying both at a tolerance of 1e-12: at the case's own, 1e-10, the integrator's error where the doublets start and end makes 2e-5 of the yawing moment, and falls a hundredfold at the tighter tolerance, as an integrator's error does and a difference of the models would not.

**NASA's check case 11**: the template's F-16 stays within the range of the three tools all three minutes, without the margins. It is outside by 0.007 ft lbf of rolling moment at most, 0.003 lbf of side force and 3e-5 ft/s of velocity, where the margins are 10 ft lbf, 5 lbf and 0.1 ft/s.
