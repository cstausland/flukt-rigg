# The JSBSim check case

A check of the template `aircraft.tables` against JSBSim (https://github.com/JSBSim-Team/jsbsim, GNU LGPL 2.1), the open-source flight dynamics model of FlightGear and of many research simulators. The template describes an aircraft as JSBSim does, each coefficient a sum of terms over tables, so JSBSim can fly the same aircraft from the same numbers. The aircraft is the template's starting aircraft, a made-up jet trainer of 4.5 t, with nothing changed.

The test `tests/unit/test_jsbsim.cpp` makes a new design from the template and flies it, as a check case of the vehicle file, against JSBSim 1.3.3's flight of the same aircraft. It leaves the design in the build folder, `build/<preset>/tests/jsbsim_design`, to look at and to fly.

## Files

| File | What it is |
|---|---|
| `make_check_case.py` | The script that makes the files below from the template's starting files |
| `aircraft/trainer/trainer.xml` | The trainer as a JSBSim aircraft, written from its vehicle file term by term |
| `checks/jsbsim.jsonc` | The check scenario: the starting scenario's trimmed level flight at 3000 m and 150 m/s, with the manoeuvre below |
| `checks/jsbsim_reference.csv` | JSBSim's flight at the check's times, every second for 120 s |

Make them again with Flukt's command-line program, which the script runs to trim the trainer, and JSBSim 1.3.3 (`pip install jsbsim==1.3.3`):

```
python tests/jsbsim/make_check_case.py <flukt program>
```

The reference must be made again when the starting aircraft changes; the test fails until it is. The script prints the largest differences between Flukt's flight and JSBSim's. `JSBSIM_STEPS=16000` runs JSBSim at 16000 steps a second, and `JSBSIM_DEFAULT_INTEGRATORS=1` with its own integrators, to see what they change.

## The aircraft in JSBSim

The script reads the vehicle file and writes what each part of the template's layout means as JSBSim says it:

- **The aerodynamics.** Each term of the sums is a JSBSim function: the dynamic pressure, the wing's area, the span or the chord for the moments, the template's factor on the coefficient (1), the term's factor and its table or number. JSBSim's `DRAG`, `SIDE` and `LIFT` are along the wind axes and its moments about the body axes at the aerodynamic reference point, as the template's are. The factors are JSBSim's own: `p_hat` is `aero/bi2vel` times `velocities/p-aero-rad_sec`, `alpha_dot_hat` is `aero/ci2vel` times `aero/alphadot-rad_sec`, the height over the span is `aero/h_b-cg-ft`.
- **The mass.** The empty aircraft's weight, centre of mass and inertia, its product of inertia as the template's (`negated_crossproduct_inertia="false"`), and the fuel as a point mass, whose weight a JSBSim system lowers by the fuel flow's integral.
- **The engine.** JSBSim's engine models are not used: the thrust table is an external force along the body x axis at the template's thrust station. The lag is a JSBSim lag filter of the pilot's throttle, added to the trim, which is the same as the template's lag of the whole throttle from a settled start, since JSBSim's filters start at zero.
- **The controls** are the trim plus the pilot's input, as tables of the time, the same in both.

Two parts of the template are not translated, since the flight does not reach them: the engine stopping when the fuel runs out (the flight burns 18 of 900 kg), and the ground effect, whose table holds its last value above a span's height (the flight stays above 2400 m).

**The start.** JSBSim starts from the state Flukt's trim finds: the elevator, the throttle and the pitch attitude. Flukt's aircraft turns with the local horizon as it moves over the curved Earth; JSBSim's initial body rates are relative to the Earth, so its pitch rate starts at -V / (R + h), the horizon's, with R the meridian's radius of curvature. At that state JSBSim's accelerations are 6e-6 and 7.6e-5 m/s² along and across the body and 1.5e-7 rad/s² in pitch: the two agree on the equilibrium.

**JSBSim's integrators.** JSBSim integrates the body rates and the attitude with Euler's method by default, which undamps an oscillation by half its frequency squared times the step, per second. The script uses Adams-Bashforth of the fourth order for all four of JSBSim's integrators, at 4000 steps a second. With JSBSim's own integrators at 1000 steps a second, the Dutch roll after the rudder's doublet grows larger in JSBSim, and the roll rates part by 0.085 deg/s, 26 times as much as below. At 16000 steps a second JSBSim's flight changes by 3e-4 deg/s of pitch rate during the elevator's doublet, a quarter of the change from 1000 to 4000, and by less elsewhere: JSBSim takes the rate of the angle of attack from the step before, an error in proportion to the step.

## The manoeuvre

| Time | Input |
|---|---|
| 5 to 7 s | A doublet of the elevator, 0.02 rad up and down |
| 15 to 17 s | A doublet of the ailerons, 0.03 rad |
| 25 to 27 s | A doublet of the rudder, 0.03 rad |
| 35 to 50.5 s | The throttle 0.2 forward from the trim, 0.472 |
| 60 to 77 s | The speed brake out and in |
| 85 to 88 s | The flaps down to 0.35 rad, to the end |

The roll rate reaches 9.8 deg/s and the sideslip 2.9 degrees; the speed goes from 140 to 159 m/s, and the height from 3098 m down to 2408 m.

## Results

| Quantity | Largest difference | When |
|---|---|---|
| Position | 6 cm north, 5 mm east, 1.4 cm in height | north and east at 120 s, 18 km from the start; the height at 34 s |
| Attitude | 0.0009 degrees | the roll, at 35 s |
| Body rates | 0.0033 deg/s | the roll rate, at 31 s; it reaches 9.8 deg/s |
| Airspeed | 0.0009 m/s | at 33 s |
| Angles of attack and sideslip | 0.0007 degrees | the sideslip, at 32 s |
| Thrust | 0.009 N of 4776 N | at 39 s |
| Fuel | 0.00005 kg | at 7 s |

The height and the airspeed part from the start: JSBSim's air at 3000 m is 7.6e-6 denser than Flukt's US Standard Atmosphere 1976, and that much more lift is the 7.6e-5 m/s² JSBSim shows at the trimmed state. The lateral motion agrees to 5e-5 of itself after the aileron's doublet and to 3e-4 of the largest roll rate through the Dutch roll; that last difference has not been traced further. The check allows just above these differences.
