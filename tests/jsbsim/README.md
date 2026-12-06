# The JSBSim check cases

Checks of the templates `aircraft.tables` and `aircraft.propeller` against JSBSim (https://github.com/JSBSim-Team/jsbsim, GNU LGPL 2.1), the open-source flight dynamics model of FlightGear and of many research simulators. The templates describe an aircraft as JSBSim does, each coefficient a sum of terms over tables, so JSBSim can fly the same aircraft from the same numbers. Each check flies a template's starting aircraft, with nothing changed.

The tests in `tests/unit/test_jsbsim.cpp` make a new design from each template and fly it, as check cases of the vehicle file, against JSBSim 1.3.3's flights of the same aircraft. They leave the designs in the build folder, `build/<preset>/tests/jsbsim_design` and `build/<preset>/tests/jsbsim_propeller_design`, to look at and to fly.

## The jet trainer: aircraft.tables

The starting aircraft of `aircraft.tables` is a made-up jet trainer of 4.5 t.

### Files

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

### The aircraft in JSBSim

The script reads the vehicle file and writes what each part of the template's layout means as JSBSim says it:

- **The aerodynamics.** Each term of the sums is a JSBSim function: the dynamic pressure, the wing's area, the span or the chord for the moments, the template's factor on the coefficient (1), the term's factor and its table or number. JSBSim's `DRAG`, `SIDE` and `LIFT` are along the wind axes and its moments about the body axes at the aerodynamic reference point, as the template's are. The factors are JSBSim's own: `p_hat` is `aero/bi2vel` times `velocities/p-aero-rad_sec`, `alpha_dot_hat` is `aero/ci2vel` times `aero/alphadot-rad_sec`, the height over the span is `aero/h_b-cg-ft`.
- **The mass.** The empty aircraft's weight, centre of mass and inertia, its product of inertia as the template's (`negated_crossproduct_inertia="false"`), and the fuel as a point mass, whose weight a JSBSim system lowers by the fuel flow's integral.
- **The engine.** JSBSim's engine models are not used: the thrust table is an external force along the body x axis at the template's thrust station. The lag is a JSBSim lag filter of the pilot's throttle, added to the trim, which is the same as the template's lag of the whole throttle from a settled start, since JSBSim's filters start at zero.
- **The controls** are the trim plus the pilot's input, as tables of the time, the same in both.

Two parts of the template are not translated, since the flight does not reach them: the engine stopping when the fuel runs out (the flight burns 18 of 900 kg), and the ground effect, whose table holds its last value above a span's height (the flight stays above 2400 m).

**The start.** JSBSim starts from the state Flukt's trim finds: the elevator, the throttle and the pitch attitude. Flukt's aircraft turns with the local horizon as it moves over the curved Earth; JSBSim's initial body rates are relative to the Earth, so its pitch rate starts at -V / (R + h), the horizon's, with R the meridian's radius of curvature. At that state JSBSim's accelerations are 6e-6 and 7.6e-5 m/s² along and across the body and 1.5e-7 rad/s² in pitch: the two agree on the equilibrium.

**JSBSim's integrators.** JSBSim integrates the body rates and the attitude with Euler's method by default, which undamps an oscillation by half its frequency squared times the step, per second. The script uses Adams-Bashforth of the fourth order for all four of JSBSim's integrators, at 4000 steps a second. With JSBSim's own integrators at 1000 steps a second, the Dutch roll after the rudder's doublet grows larger in JSBSim, and the roll rates part by 0.085 deg/s, 26 times as much as below. At 16000 steps a second JSBSim's flight changes by 3e-4 deg/s of pitch rate during the elevator's doublet, a quarter of the change from 1000 to 4000, and by less elsewhere: JSBSim takes the rate of the angle of attack from the step before, an error in proportion to the step.

### The manoeuvre

| Time | Input |
|---|---|
| 5 to 7 s | A doublet of the elevator, 0.02 rad up and down |
| 15 to 17 s | A doublet of the ailerons, 0.03 rad |
| 25 to 27 s | A doublet of the rudder, 0.03 rad |
| 35 to 50.5 s | The throttle 0.2 forward from the trim, 0.472 |
| 60 to 77 s | The speed brake out and in |
| 85 to 88 s | The flaps down to 0.35 rad, to the end |

The roll rate reaches 9.8 deg/s and the sideslip 2.9 degrees; the speed goes from 140 to 159 m/s, and the height from 3098 m down to 2408 m.

### Results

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

## The propeller aircraft: aircraft.propeller

The starting aircraft of `aircraft.propeller` is a made-up four-seater with a constant-speed propeller turned by an engine of 150 kW, a fixed tricycle gear and a tail skid. It has three checks: two in the air, with the propeller governed and with its pitch fixed, and one on the ground, a run-up against the brakes and a takeoff run.

### Files

| File | What it is |
|---|---|
| `make_propeller_case.py` | The script that makes the files below from the template's starting files |
| `aircraft/fourseater/fourseater.xml` | The four-seater as a JSBSim aircraft, written from its vehicle file term by term |
| `aircraft/fourseater/Engines/propeller.xml` and `motor.xml` | Its propeller, with the template's tables, and its engine |
| `checks/propeller_governed.jsonc` | The check in the air: the starting scenario's trimmed level flight at 1500 m and 60 m/s, with the manoeuvre below, the propeller governed |
| `checks/propeller_fixed.jsonc` | The same, with the propeller's pitch fixed at the governed trim's |
| `checks/propeller_ground.jsonc` | The check on the ground, from the starting takeoff |
| `checks/propeller_<check>_reference.csv` | JSBSim's flights at the checks' times: every second for 110 s in the air, every half second for 17 s on the ground |

Make them again with Flukt's command-line program and JSBSim 1.3.3, as for the trainer:

```
python tests/jsbsim/make_propeller_case.py <flukt program>
```

### The aircraft in JSBSim

The aerodynamics, the mass and the controls are written as the trainer's, with the slipstream and the landing gear's position among the terms' factors. The rest is JSBSim's own:

- **The slipstream** factor is a JSBSim function of its propeller's induced velocity (`propulsion/engine/prop-induced-velocity_fps`), the speed along the shaft and the airspeed, held above 1 m/s, as the template's.
- **The propeller** is JSBSim's, with the template's tables of the thrust and power coefficients over the advance ratio and the blade pitch (in degrees for JSBSim). It also has the template's inertia, diameter, gear ratio, pitch limits, the governor's speeds, the way it turns, the P-factor (in inches per radian for JSBSim) and the shaft's tilt, as the thruster's orientation. The file is of version 1.1, whose gyroscopic moment has the sign of Flukt's rotor; JSBSim's files of version 1.0 and before, which most of its aircraft use, have the opposite sign. The governor is JSBSim's: the pitch moves by one degree a second for each rpm of error, which is 1/6 rad/s for each rad/s, the template's `governor_gain` of 0.16667 to 2e-5.
- **The engine** is JSBSim's electric motor. A JSBSim function sets its throttle at each step to the template's power table, at the engine's speed, the altitude and the throttle, over the motor's power.
- **The contact points** are JSBSim's: a wheel is a BOGEY, with its brake and its steering from the rudder as the template's, and a skid is a STRUCTURE. A tyre's side force is a table over the slip angle: Flukt's tyre once its relaxation length has rolled by, C tan α / (1 + C |tan α| / μ) of the load.
- **The pilot's inputs** are set by the script before each step, from the same tables as the check scenarios, at the time of the step's end: JSBSim moves its clock and its state on before its controls run. The ground check's heading hold is in JSBSim's own controls, which the script switches on, so that it reads the state as Flukt's does.

**The start.** JSBSim starts from the state Flukt's trim finds, as the trainer does. JSBSim's propeller starts at rest and cannot be given a speed, so the script first turns it for 60 s with the aircraft held there (JSBSim's integrators off), until it has settled. The Earth turns under a held aircraft, by 0.25 degrees of longitude in that time, so the script then sets the initial state again, which leaves the propeller as it is. On the ground the power table gives nothing at rest, so while the aircraft is held a starter of 20 kW turns the propeller up to 600 rpm, and the table's power takes it on from there.

### In the air

| Time | Input |
|---|---|
| 5 to 7 s | A doublet of the elevator, 0.02 rad up and down |
| 15 to 17 s | A doublet of the ailerons, 0.03 rad |
| 25 to 27 s | A doublet of the rudder, 0.03 rad |
| 35 to 50.5 s | The throttle 0.15 forward from the trim, 0.786 |
| 60 to 76 s | The propeller lever forward from 0.667 to 1 and back: the governor's speed from 2500 rpm to 2700 rpm |
| 85 to 88 s | The flaps down to 0.17 rad, to the end |

The roll rate reaches 7.3 deg/s and the sideslip 3.9 degrees; the speed goes from 49 to 63 m/s, and the height from 1494 to 1588 m. Governed, the propeller turns at 2494 to 2703 rpm, its blades between 0.343 and 0.420 rad; with its pitch fixed, it turns at 2328 to 2668 rpm.

| Quantity | Largest difference, governed | Fixed | When |
|---|---|---|---|
| Position | 1.8 cm north, 2.3 cm east, 3.8 mm in height | 2.5 cm north, 0.7 cm east, 2.6 mm in height | towards the end, 6.3 km north of the start; the fixed check's height at 15 s |
| Attitude | 0.0005 degrees | 0.0004 degrees | the yaw at 110 s; the roll at 28 s |
| Body rates | 0.0013 deg/s | 0.0013 deg/s | the yaw rate, at 28 s, after the rudder's doublet; it reaches 3 deg/s |
| Airspeed | 0.0004 m/s | 0.0004 m/s | at 14 s |
| Angles of attack and sideslip | 0.0003 degrees | 0.0003 degrees | the sideslip, at 30 s |
| Propeller's speed | 0.076 rpm | 0.034 rpm | governed, at 76 s, as the lever comes back; fixed, at 51 s, as the throttle comes back |
| Blade pitch | 3.4e-5 rad | | at 77 s |
| Thrust | 0.33 N of 1565 N | 0.016 N of 1609 N | at 77 s and 51 s |
| Fuel | 3e-7 kg | 4e-6 kg | |

The aircraft's motion agrees as the trainer's does. The height and the airspeed part from the start for the same reason: JSBSim's air at 1500 m is 8.2e-6 denser than Flukt's, which shows as 7.7e-5 m/s² across the body at the trimmed state. It also shows in the propeller: absorbing that much more power, JSBSim's propeller with its pitch fixed settles 2.5e-6 slower, 0.006 rpm, and governed, its blades settle 1e-6 rad finer.

The propeller differs most while its speed changes. JSBSim steps its propeller's speed and its governor's pitch on with Euler's method, once a step. At 16000 steps a second, the governed propeller's speed differs by 0.021 rpm and its thrust by 0.11 N, about a quarter as much: most of the difference is JSBSim's step. The rest of the flight changes little, apart from the pitch rate in the elevator's doublet, as the trainer's.

### On the ground

| Time | Input |
|---|---|
| 0 to 5 s | At rest on the struts, the brakes on, the throttle full, the propeller at its governor's highest speed, 2700 rpm |
| 5 to 5.5 s | The brakes let go |
| 5.5 to 17 s | The takeoff run, the stick neutral, the flaps at 0.17 rad, to 29.6 m/s and 185 m along the runway |

Throughout, the rudder, which steers the nose wheel, holds the heading: 2 for each radian of yaw and 0.5 for each rad/s of yaw rate, the starting takeoff's controller without its integral. Without it the aircraft swings 39 degrees to the left by 30 m/s. Both start from the state at rest that Flukt's aircraft settles to: 2.34 degrees nose down against the brakes, its nose strut compressed by 12 cm and its main struts by 6 cm.

| Quantity | Largest difference | When |
|---|---|---|
| Position | 5.4 cm along the runway, 0.4 mm in height | after 185 m; the height at 5.5 s |
| Pitch | 0.24 degrees | at 0.5 s, as JSBSim settles; 0.13 degrees at rest against the brakes, 0.01 degrees in the run |
| Yaw | 0.037 degrees | at 6.5 s, as the aircraft starts to roll; 0.0005 degrees by 10 s |
| Roll | 0.004 degrees | at 0.5 s |
| Body rates | 0.55 deg/s | the pitch rate at 0.5 s, as JSBSim settles; the yaw rate by 0.28 deg/s at 6 s, as the aircraft starts to roll; 0.001 deg/s once rolling |
| Airspeed | 0.006 m/s | as the brakes let go; 0.003 m/s at 17 s |
| Struts | 5.6 mm | the nose strut at 0.5 s; 2.8 mm at rest against the brakes, 0.2 mm in the run |
| Propeller's speed | 0.0006 rpm | |
| Thrust | 0.09 N of 3308 N | |

On the ground, Flukt's and JSBSim's models differ by design (`docs/simplifications.md`), and the differences above come from three of them:

- **Where the ground pushes.** Flukt applies each point's force at its `position`, the bottom of the tyre with the strut fully extended. That point is below the ground by the strut's compression. JSBSim applies the force at the compressed point, on the ground. Against the brakes, 3300 N of friction holds the thrust, nearly all of it at the main wheels, which are 6 cm lower in Flukt. That pitches Flukt's aircraft some 200 N m more nose down: 0.13 degrees, with the nose strut 2.8 mm more compressed and the main struts 1.3 mm less. JSBSim starts from Flukt's state at rest and settles to its own in the first second, where the pitch and its rate differ most. In the run, the friction is the rolling friction, 2 per cent of the load, and the pitch differs by 0.01 degrees. (Flukt's own `simplifications.md` says that a strut pushes at the point of contact.)
- **Friction at rest.** Flukt's friction gives 1.3 cm as it takes up the thrust and then holds the aircraft still. JSBSim solves friction at rest as constraints, which let its aircraft creep forward against the brakes at about 2.4 mm/s, 9 mm by the time they let go. As they let go, Flukt's aircraft gains 0.006 m/s on JSBSim's, which takes it 5 cm further along the runway by the end.
- **The tyres' relaxation.** Flukt's tyre builds up its side force over half a metre of rolling, its relaxation length; JSBSim's has it at once. As the aircraft starts to roll, the heading hold swings the nose by 0.3 degrees, and there the two differ by 0.037 degrees in yaw. Once rolling, they agree to 0.0005 degrees.

The check allows just above the differences in each of the three checks.
