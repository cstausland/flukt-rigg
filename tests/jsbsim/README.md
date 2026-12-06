# The JSBSim check cases

Checks of the templates `aircraft.tables`, `aircraft.propeller` and `rocket.guided` against JSBSim (https://github.com/JSBSim-Team/jsbsim, GNU LGPL 2.1), the open-source flight dynamics model of FlightGear and of many research simulators. The aircraft templates describe an aircraft as JSBSim does, each coefficient a sum of terms over tables, so JSBSim can fly the same aircraft from the same numbers. The launcher's parts become JSBSim's tanks, rocket engines and systems. Each check flies a template's starting vehicle, with nothing changed.

The tests in `tests/unit/test_jsbsim.cpp` make a new design from each template and fly it, as check cases of the vehicle file, against JSBSim 1.3.3's flights of the same vehicle. They leave the designs in the build folder, `build/<preset>/tests/jsbsim_design`, `build/<preset>/tests/jsbsim_propeller_design` and `build/<preset>/tests/jsbsim_launcher_design`, to look at and to fly.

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

## The guided launcher: rocket.guided

The starting launcher of `rocket.guided` is a made-up launcher of two stages, 13.8 t at liftoff, that puts 200 kg into a low orbit. Its first stage gives 220 kN at a specific impulse of 310 s and its second 30 kN at 345 s, both turned by their gimbals. The check flies the template's scenario `orbit` with six degrees of freedom, from the pad at 28.6 degrees north through the scenario's wind. The guidance rises straight up for 8 s, pitches over by 3.2 degrees, turns with gravity from 25 s and flies the pitch program on the second stage; the autopilot steers the gimbals and the roll-control system. The flight passes 40 kPa of dynamic pressure at 66 s and Mach 9.8 by 86 km. The first stage burns out at 138 s, 65 km up at 2640 m/s. The fairing goes at 100 km, and the second stage reaches an orbit of 198 by 300 km.

### Files

| File | What it is |
|---|---|
| `make_launcher_case.py` | The script that makes the files below from the template's starting files |
| `aircraft/launcher/launcher.xml` | The launcher as a JSBSim aircraft, written from its vehicle file |
| `aircraft/launcher/Engines/<stage>_engine.xml` and `<stage>_nozzle.xml` | Each stage's rocket engine and nozzle |
| `checks/launcher.jsonc` | The check scenario: the scenario `orbit` with the changes below |
| `checks/launcher_reference.csv` | JSBSim's flight at the check's times: every 2 s from the start of each phase, to 400 s |

Make them again with Flukt's command-line program, which the script runs to find the check's times, and JSBSim 1.3.3:

```
python tests/jsbsim/make_launcher_case.py <flukt program>
```

JSBSim takes about two minutes, at 16000 steps a second (`JSBSIM_STEPS` changes that).

### The launcher in JSBSim

- **The parts.** Each stage's propellant is a JSBSim tank that its engine draws from. The stages' dry parts and the fairing are tanks that no engine draws from, which the script empties as they drop; the payload is the empty weight. A tank's centre of mass moves in a line from its drain, empty, to its location, full, as the template's propellant does (the script checks that the template's table of the propellant's station is that line). Its inertia about its own centre is a JSBSim function of its contents, from the template's tables. The values are written in JSBSim's own units, slugs, feet and inches, so that JSBSim converts nothing.
- **The engines** are JSBSim's rocket engines, with the template's specific impulse and the flow F / (Isp g0) at full throttle. Each has a JSBSim nozzle with the template's exit area: the thrust is the vacuum thrust less the air's pressure over the exit, as the template's. The thrust acts at the gimbal. JSBSim points its thruster along (cos p cos y, cos p sin y, -sin p) for its pitch p and yaw y, and Flukt along (cos p cos y, -cos p sin y, sin p), so the gimbals' angles go to JSBSim negated.
- **The gimbals and the roll-control system** are JSBSim functions that step the template's actuators exactly over each step, from the command held over it. The gimbals are of the second order, with the command held within its limits, and the rate within its limit as Flukt's actuator holds it; the roll-control system is a lag.
- **The guidance** is JSBSim functions at every step, as Flukt evaluates it at every moment. They give the commanded direction (the gravity turn along the velocity over the ground, less the load relief times the wind, and the pitch program), turn it into the body axes through JSBSim's Euler angles, and give the errors.
- **The autopilot** is JSBSim's PID controllers, 50 times a second: at the start and at every 320th step after, at the same times as Flukt's controllers. Their integrals are rectangular, as Flukt's, and the body's inertial rates are the damping. JSBSim runs its systems twice as it starts, and the controllers' integrals are held at zero there, since Flukt's first run has none.
- **The aerodynamics** of the stack are the template's: the axial force, the normal force against the crossflow at the centre of pressure, and the damping in pitch, yaw and roll, from the tables of the stages still on.
- **The phases.** The script steps through the profile's phases as Flukt's profile `ascent` does: burnout as the propellant runs out, the coast, the separation (the stage's tanks emptied), the next stage's ignition, the cut-off once the orbit is reached, and the orbit, with the autopilot off. The fairing goes when the launcher is above 100 km and the dynamic pressure is below 100 Pa.
- **The wind.** JSBSim takes the wind at the start from its initial conditions. After that the script sets it before each step, at the height the step ends at.

The check scenario changes four things in the scenario `orbit`:

- **No tower.** JSBSim has no rail, so the launcher rises freely from the pad.
- **No terms of the changing mass** (`"variable_mass": false`). JSBSim leaves out the jet damping and the propellant's flow within the vehicle.
- **The gravity turn starts at 25.01 s** rather than at 25 s, between two of the autopilot's runs: at a run's time the two programs' clocks, a hair apart, could start it a run apart (see the controllers' clock below).
- **The engine is cut off when the apoapsis reaches 300 km.** The scenario's pitch program, tuned for the tower, leaves the periapsis here short of the scenario's 200 km. The apoapsis rises through 300 km fast, so the moment is sharp; the periapsis is then 198 km.

The Earth turns at a constant rate about its axis (`"earth_orientation": "simple"`), as JSBSim's does, and gravity has the J2 term in both.

**The check's rows.** JSBSim records at Flukt's rows' times, between two of its steps: the state in a line between the two, and the autopilot's commands as held from the last run. The rows at the starts of phases and at events are left out, where the flight steps. The Mach number is compared below 86 km only (`mach_below_86_km`, zero above), where JSBSim's atmosphere ends. Above that JSBSim holds the temperature at the standard's 186.87 K, while Flukt's `us1976` follows the standard's thermosphere, which warms to 1000 K: at 200 km their speeds of sound differ by a factor of 2.6.

**The controllers' clock.** Flukt runs a controller again at its last run's time plus its period, 1/50 s, and each sum rounds. Its runs drift from the multiples of the period by a few 1e-16 s, to either side. Flukt's recorder writes a row that falls on a run's time before the run, so the row shows the commands of the run before. Here the runs at 0.5 to 4 s fall just after the rows at the same times, and those from 4.5 s just before. The script follows Flukt's clock, with the same sums, to tell which of JSBSim's commands a row shows, and then the commands agree to 1e-8 of a newton metre at those rows rather than differing by a run's change.

### Results

| Quantity | Largest difference | When |
|---|---|---|
| Position | 6 m north, 20 m east, 21 m in height | at 400 s, 1200 km downrange |
| Speed | 0.068 m/s of 7392 m/s | at 388 s, just before the cut-off |
| Flight-path angle | 0.0021 degrees | at 138 s, the first stage's burnout |
| Attitude | 0.0023 degrees | the pitch, at 144 s, as the second stage takes over |
| Angles of attack and sideslip | 0.0049 degrees | the angle of attack at 2 s, rising at 6.6 m/s into a wind of 5 m/s: 33 degrees |
| Mach number | 8.8e-5 | at 154 s |
| Dynamic pressure | 1.7 Pa of 40 kPa | at 86 s |
| Body rates | 0.0023 deg/s | the pitch rate at 144 s; it reaches 3.8 deg/s at 26 s |
| Mass | 1.0e-4 kg | after the first stage's separation |
| Guidance's commands | 3.7e-5 rad | the elevation, at 138 s |
| Autopilot's commands | 1.6e-5 rad of the gimbals, 3.1e-4 N m of roll | at 144 s; the gimbals reach 0.086 rad and the roll command 1.65 N m |
| Orbit | 22 m of apoapsis, 153 m of periapsis | at 378 and 388 s; the periapsis then rises by 150 km a second |

Most of the difference is JSBSim's step. JSBSim's rocket engine gives in each step the thrust of the propellant it drew in the step before, so its thrust starts a step or two late: at 2 s JSBSim is 1.3e-3 m/s slower, the thrust of a step and a quarter. The gravity turn magnifies that. The launcher follows its velocity, so a launcher that leaves the pad a little slower turns over a little more, and by 400 s the height differs by 21 m. JSBSim also sees the burnout, the cut-off and the fairing's moment at the step after it. Its first stage burns out 11 microseconds late, so its second stage starts 11 microseconds late and has burnt 1e-4 kg less, the difference in mass. Flukt flies 4.8 m higher at 168 s and reaches 100 km and drops the fairing 4.7 ms earlier.

At 8000 steps a second the differences nearly double: 39 m of height, 0.12 m/s of speed, 0.0098 degrees of angle of attack. Extrapolated to a step of zero (twice JSBSim's flight at 16000 steps less its flight at 8000), JSBSim's flight comes 5 to 10 times closer to Flukt's: 3.2 m of height at 400 s, 0.014 m/s of speed, 4e-4 degrees of flight-path angle, 0.08 Pa of dynamic pressure, 32 m of periapsis.

Two differences do not change with the step:

- **The mass**, 1e-4 kg from the first stage's burnout, which JSBSim sees at the same step after it at both rates.
- **The yaw rate in orbit**, 1.2e-4 deg/s. Above 86 km JSBSim's air thins faster than Flukt's thermosphere: at 200 km Flukt's dynamic pressure is 0.0062 Pa and JSBSim's nearly none. While the engine burns, the gimbals hold the launcher against that air's small moment. In the second stage's 2 s coast nothing holds it, the 4.7 degrees of sideslip turn the launcher by 2e-6 rad/s more in Flukt, and the payload keeps that rate in orbit. The yaw error grows from it by 2e-6 rad a second.

The check allows just above the differences at 16000 steps a second.
