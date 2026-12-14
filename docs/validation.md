# Validation

What Rigg's templates fly, Flukt computes, and Flukt's `docs/validation.md` compares Flukt with other tools and published data. Rigg's checks add two things: that a template's layout, filled with another tool's numbers through Rigg's conversions, flies as that tool flies; and that the methods that compute a template's tables (`docs/methods.md`) give what the established tools give for the same rocket.

| Check | What it compares | Agreement |
|---|---|---|
| [OpenRocket](#openrocket) | The methods `barrowman`, `drag`, `components` and `motor` against OpenRocket 24.12, for the template's example rocket | The normal force slope to twelve digits; the centre of pressure to 0.2 mm to Mach 0.5, 7.3 mm at Mach 0.8; the drag to 0.002 %; the mass and centre of mass to a micrometre, the pitch inertia to 0.03 % |
| RocketPy's Barrowman method | The method `barrowman` against RocketPy 1.13.0's, for the RocketPy check case's rocket (`tests/unit/test_rocket.cpp`) | The normal force slope to nine digits, the centre of pressure to a few micrometres |
| [RocketPy](#rocketpy) | `rocket.passive_axisymmetric`, filled with RocketPy's numbers by `rigg import` and `rigg fill`, against RocketPy 1.14.0's flight of a hobby rocket to its 1535 m apogee | 1.9 m and 0.05 degrees: 0.5 m from Flukt's terms for the changing mass, 1.6 m from the template's layout |
| [RocketPy, the example rocket](#rocketpy-the-example-rocket) | The template's example rocket, with every table made by the methods, against RocketPy 1.14.0's flight of the same rocket built from its parts, to 2499 m | 1.1 m: 0.39 m north, 0.29 m east, 1.04 m in height; the axis 0.023 degrees |
| [NASA's F-16](#nasas-f-16) | `aircraft.tables`, filled with NASA's F-16 by `rigg import` and `rigg fill`, against Flukt's own F-16 for 60 s with every control moving | 1.6e-7 of each quantity's largest size, the integrator's error |
| [NASA's F-16, case 11](#nasas-f-16) | The same design in NASA's check case 11, three minutes of trimmed level flight, against the three tools that flew it | Within their range throughout |
| [JSBSim](#jsbsim) | `aircraft.tables`' starting jet trainer against JSBSim 1.3.3's flight of the same aircraft, for 120 s through a doublet of each surface, the throttle, the speed brake and the flaps | 6 cm after 18 km, 1.4 cm in height; 0.0033 deg/s of a roll rate of 9.8 deg/s |
| [Flukt's light aircraft](#flukts-light-aircraft) | `aircraft.propeller`, with Flukt's example light aircraft set up in it by `rigg remove`, `rigg add` and `rigg fill`, against Flukt's own flight of the example from takeoff to the stop after landing, 284 s | 1e-7 of each quantity's largest value: 0.04 µm in height, 1 µm after 11 km |
| [JSBSim, the propeller aircraft](#jsbsim-the-propeller-aircraft) | `aircraft.propeller`'s starting four-seater against JSBSim 1.3.3 with its own propeller, motor and contact points: in the air for 110 s through every control, the propeller governed and with its pitch fixed; on the ground, a run-up against the brakes and a takeoff run | In the air, 2.5 cm after 6.3 km and 0.0013 deg/s of a yaw rate of 3 deg/s; on the ground, 5 cm after 185 m, by design |
| [Flukt's example launcher](#flukts-example-launcher) | `rocket.guided`, with Flukt's example launcher set up in it by `rigg fill`, against Flukt's own flight of the example's check case with three degrees of freedom, from the pad to the second stage's burnout, 413 s | 3e-10 of each quantity's largest value: 0.08 mm in height at 276 km, 4.8e-7 m/s of 8715 m/s |
| [JSBSim, the guided launcher](#jsbsim-the-guided-launcher) | `rocket.guided`'s starting launcher against JSBSim 1.3.3 with its own rocket engines, nozzles and tanks, and the guidance and autopilot as JSBSim systems: from the pad into orbit through a wind, with six degrees of freedom, 400 s | 21 m in height after 1200 km, 0.068 m/s of 7392 m/s, 0.0023 degrees of attitude; JSBSim's step, magnified by the gravity turn: a fifth to a tenth of that against JSBSim extrapolated to a zero step |
| [Flukt's weather balloon](#flukts-weather-balloon) | `aerostat.balloon`, with Flukt's example weather balloon set up in it by `rigg fill` alone, against Flukt's own flight of the example, from the launch through the burst at 32 km to the landing, 7574 s | 1.5e-11 of each quantity's largest value: 4e-8 m in height, 8e-9 s in the landing's time |
| [ASTRA](#astra) | `aerostat.balloon`, filled with a TA1000 balloon by `rigg fill`, with ASTRA's drag by `rigg import` and its viscosity by hand, against ASTRA's flight of the same balloon through ASTRA's air and wind, imported by `rigg import` from a made-up sounding, to 33 km | The altitude to 16 m; the landing 541 m apart in a drift of 63 km, since ASTRA bursts its balloon 263 m early; 25 m apart bursting where ASTRA's flight turns |
| [Flukt's example CubeSat](#flukts-example-cubesat) | `spacecraft.satellite`, with Flukt's example CubeSat set up in it by `rigg remove`, `rigg fill` and `rigg import --plates`, against Flukt's own flight of the example, detumbling for three hours | 1.2e-12 of each quantity's largest value; the magnetometer's samples and the torquers' dipoles the same to the last bit |
| [Basilisk](#basilisk) | `spacecraft.satellite`'s starting satellite against Basilisk 2.12.2 with its own spacecraft, wheels, torque rods, gravity gradient and facets, and its own flight software for the pointing: from the tumble through the detumbling and the Sun's pointing to the Earth's, 10000 s | With Flukt's equation for the wheels, 2.3e-5 of the rates in the tumble, Basilisk's step, and 1.3e-9 rad/s pointing at the Earth; with Basilisk's, a percent in the tumble, which the pointing takes out to 0.0014 degrees |

The checks run with the other tests (`ctest --preset clang`, or `build/<preset>/tests/rigg_tests -tc="RocketPy*"`, `-tc="OpenRocket*"`, `-tc="F-16*"`, `-tc="JSBSim*"`, `-tc="light aircraft*"`, `-tc="example launcher*"`, `-tc="weather balloon*"`, `-tc="ASTRA*"`, `-tc="cubesat*"` and `-tc="Basilisk*"`), and print their largest differences.

## OpenRocket

OpenRocket (https://openrocket.info, GNU GPL v3) is the most used design tool for hobby and research rockets, and the methods follow its build-up of the drag and its mass of the parts. The check builds the template's example rocket (`docs/methods.md`) in OpenRocket 24.12, part by part from the same inputs, and compares OpenRocket's numbers with the methods':

| Quantity | Agreement | Why they differ |
|---|---|---|
| Normal force slope, Mach 0.1 to 0.8 | 3e-16 | |
| Centre of pressure, Mach 0.1 to 0.5 | 0.2 mm | The nose's centre of pressure, from OpenRocket's own integration of its volume |
| Centre of pressure, Mach 0.6 to 0.8 | 7.3 mm, at Mach 0.8 | OpenRocket moves the fins' centre of pressure aft above Mach 0.5, towards its supersonic place; Rigg keeps it at a quarter of the mean chord, as Barrowman and RocketPy do |
| Drag, and its friction, pressure and base parts, Mach 0.1 to 0.8 | 0.002 % | The sea-level air's viscosity in the Reynolds number |
| Mass and centre of mass, without the motor, at launch and at burnout | 1 µm | |
| The motor's mass, at each point of its thrust curve | 2e-15 kg | |
| Pitch inertia | 0.03 % | |
| Roll inertia | 1 % without the motor, 5 % with it | The fins' roll inertia; OpenRocket takes the motor as a solid cylinder, Rigg as a casing and a hollow grain |

The roll damping and forcing are not compared: the tools differ there by design (`docs/simplifications.md`, "Barrowman's method"), and OpenRocket gives them only within its simulation. The drag while the motor burns is not either, since OpenRocket keeps the base drag then. `tests/openrocket/README.md` says how the numbers were made.

## RocketPy

The rocket and its flight are those of Flukt's comparison with RocketPy 1.14.0: a made-up 5-inch hobby rocket of 17.5 kg with a nose cone, four fins and a boat tail, from a 5.2 m rail at 85 degrees into a 6 m/s crosswind, to 1535 m. The test makes a new design from the template, fills it with RocketPy's numbers in RocketPy's own conventions, and flies it as a check case of the vehicle file against RocketPy's flight. It converts on the way:

- the centre of pressure, which RocketPy measures from the centre of dry mass, positive towards the nose (`--origin 1.28 --forward`);
- the pitch damping, which RocketPy computes from each surface's lift, per omega d / V (`--per L/V`);
- the power-off drag, which fills the coast phase.

The design flies to within 1.9 m of RocketPy's flight, and its axis within 0.05 degrees. The difference is understood part by part:

| Cause | Moves the flight by |
|---|---|
| Flukt's terms for the changing mass, which differ from RocketPy's in two identified ways, nearly all of it RocketPy's force for the changing flow inside the motor, which a thrust measured on a test stand already contains (Flukt's `docs/validation.md`) | 0.5 m |
| The template's layout: tables of the whole rocket where RocketPy computes each surface | 1.6 m |

Both raise the rocket, so they add up in the height. Flukt set up with RocketPy's own physics reproduces RocketPy's flight to 0.1 mm and 0.0005 degrees at the check's times, which checks the reference itself. `tests/rocketpy/README.md` has the details, the files and how to make them again, and `docs/simplifications.md` the layout's part. Against RocketPy 1.13.0, whose jet damping was a quarter of the standard one and whose Coriolis force of the flow pointed the other way, the terms for the changing mass made 2.6 m and the design flew to within 3.7 m; version 1 of the template, with the normal force in the sine of the angle of attack and no normal force from the pitch rate, to within 5.3 m and 0.36 degrees.

## RocketPy, the example rocket

The second RocketPy check tests the methods and the template's layout together, in flight. The template's example rocket, a 24 kg rocket 15 cm across, with a tangent ogive nose, four fins and a motor from a RASP file, gets every table from the methods, from the example inputs. RocketPy 1.14.0 flies the same rocket, built from the same inputs with its own nose, fins and motor, in the first check's world, to 2499 m after 22.6 s. RocketPy computes its own lift, centres of pressure, damping and motor mass, and is given OpenRocket's drag and the mass of the parts, which it does not compute and the methods match (see [OpenRocket](#openrocket)).

The design flies to within 0.39 m north, 0.29 m east and 1.04 m in height of RocketPy's flight, 670 m from the rail at 22.1 s, and its axis within 0.023 degrees. To 16 s the two are within 0.3 m; the difference grows in the last seconds before the apogee, with or without wind, as the rocket slows and its angle of attack grows, and has not been traced further. The check found one error of the methods' own: the mass tables had only the thrust curve's points, with straight lines between them, which made the rocket up to 48 g heavier during the burn and moved it by 0.5 m; they now have times between them.

The check was first made with RocketPy 1.13.0, and the design then flew 41 m east of RocketPy's flight. RocketPy 1.13.0 applies the distance between its centre of dry mass and the centre of mass with the wrong sign, so that it turned this rocket, whose motor puts the centre of mass 7.8 cm behind the centre of dry mass, into the crosswind with a moment about 40 % too large. RocketPy 1.14.0 corrects it (RocketPy's issue [#1186](https://github.com/RocketPy-Team/RocketPy/issues/1186)), and with the sign turned by hand 1.13.0 agreed with the design too. The first check's rocket has its propellant centred on the centre of dry mass, so the error does not touch it. RocketPy 1.14.0 also corrects the jet damping that Flukt's comparison found to be a quarter of the standard one, and the first check, made again from Flukt's comparison with 1.14.0, now finds 0.5 m from the terms for the changing mass instead of 2.6 m. `tests/rocketpy/README.md` has the details.

## NASA's F-16

NASA's check cases for flight simulators (NASA/TM-2015-218675) include an F-16 with subsonic aerodynamics from wind-tunnel data, an engine with an afterburner and a simple control system, published as DAVE-ML models. Flukt translated them line by line into its own files, and its own validation flies them against the tools that completed NASA's cases. The test makes a new design from `aircraft.tables` and fills it with NASA's tables in NASA's conventions, converting on the way:

- the angles and deflections, in degrees (`--input-unit alpha=deg,beta=deg,elevator=deg`), and the control derivatives, per degree (`--unit 1/deg`);
- the aileron, positive to the left in NASA's model and to the right in the template, as in JSBSim (`--negate aileron`);
- the thrust, in pounds over the altitude in feet and the power lever in per cent (`--unit lbf --input-unit altitude=ft,engine_throttle=%`);
- the forces, which NASA gives along the body axes and the template along the wind axes: their tables go in as they are, and three expressions turn them.

It flies the design twice. Against Flukt's own F-16, for 60 s with a doublet of each surface and the throttle past military power, every quantity agrees to 1.6e-7 of its largest size, the position to 15 µm after 10 km: what is left is the integrator's error, which falls a hundredfold with the integrator's tolerance. In NASA's case 11, three minutes of trimmed level flight at Mach 0.53, it stays within the range of the three tools throughout, without the margins Flukt's validation allows. `tests/f16/README.md` has the details, the files and the steps with the command-line program.

## JSBSim

JSBSim (https://github.com/JSBSim-Team/jsbsim, GNU LGPL 2.1) is the open-source flight dynamics model of FlightGear and of many research simulators, and `aircraft.tables` describes an aircraft as JSBSim does: each coefficient a sum of terms over tables, lift, drag and side force along the wind axes and the moments about the body axes. The check writes the template's starting aircraft, a made-up jet trainer, as a JSBSim aircraft from its vehicle file, term by term, and flies it in JSBSim 1.3.3 from the state Flukt's trim finds, through a doublet of the elevator, the ailerons and the rudder, a step of the throttle, the speed brake out and in and the flaps down. The design, as the template makes it, flies that manoeuvre as a check case of the vehicle file.

At the trimmed state JSBSim's accelerations are below 8e-5 m/s²: the two agree on the equilibrium. Over 120 s and 18 km the flights agree to 6 cm north, 5 mm east and 1.4 cm in height, the attitude to 0.0009 degrees, the airspeed to 0.0009 m/s and the body rates to 0.0033 deg/s, where the roll rate reaches 9.8 deg/s. The height and the airspeed part because JSBSim's air at 3000 m is 7.6e-6 denser than Flukt's US Standard Atmosphere 1976; the rest of the lateral difference, 3e-4 of the largest roll rate, has not been traced further. JSBSim integrates the rotation with Euler's method by default, which undamps the Dutch roll: with it the roll rates part by 0.085 deg/s, so the check sets JSBSim's integrators to Adams-Bashforth of the fourth order. `tests/jsbsim/README.md` has the details, and how the aircraft translates into JSBSim.

## Flukt's light aircraft

Flukt comes with an example of a light aircraft, `examples/light_aircraft.jsonc`: a made-up two-seat trainer that takes off, climbs to 300 m, cruises, comes down and lands, written by hand as one scenario. The test sets it up in `aircraft.propeller` as a user would. It removes the template's wheels with `rigg remove` and adds the example's with `rigg add`, under the example's names and with their brakes, then fills the slots with the example's numbers with `rigg fill`. The example's coefficients go into the sums as terms, turned from its stability axes into the template's wind axes. Its engine's torque, which follows the air's density, goes in as power, with the density an input that the scenario gives.

Flown through the example's own flight by the same PID pilot, with the integrator's tolerances at 1e-11, the two agree row by row through 284 s, from rest to the stop after 11 km. The height agrees to 0.04 µm, the distance to 1 µm, the angle of attack to 1.3e-7 degrees, the propeller's speed to 1.2e-6 rpm and the load on a main wheel to 0.3 mN: each within a ten-millionth of its largest value. The template's layout is Flukt's physics and nothing else. `tests/light_aircraft/README.md` has the details.

## JSBSim, the propeller aircraft

The second JSBSim check writes `aircraft.propeller`'s starting aircraft, a made-up four-seater, as a JSBSim aircraft. It has JSBSim's own propeller with the template's tables, JSBSim's electric motor set at each step to the template's power, and JSBSim's contact points. In the air, through a doublet of each surface, a step of the throttle, the propeller lever forward and back, and the flaps, it agrees as the trainer does, with the propeller governed and with its pitch fixed. Over 6.3 km the position agrees to 2.5 cm and the height to 3.8 mm, the attitude to 0.0005 degrees and the body rates to 0.0013 deg/s, where the yaw rate reaches 3 deg/s. The propeller's speed agrees to 0.08 rpm and its thrust to 0.33 N of 1565 N, most of it JSBSim's step: JSBSim steps the propeller's speed and the governor's pitch on with Euler's method, and at four times the steps the difference is a quarter as large.

On the ground the two differ by design. In a run-up against the brakes at full throttle and a takeoff run to 30 m/s, with the rudder holding the heading, they agree to 5 cm after 185 m, and to 0.24 degrees of pitch as JSBSim settles in the first second. Three differences of the models account for this. Flukt applies the ground's force at the bottom of the extended strut, below the ground, where JSBSim applies it on the ground, which pitches Flukt's aircraft 0.13 degrees further nose down against the brakes. JSBSim's friction, solved as constraints, creeps at 2.4 mm/s against the brakes, where Flukt's holds still. Flukt's tyres build up their side force over half a metre of rolling, and JSBSim's at once (`docs/simplifications.md`). `tests/jsbsim/README.md` has the details.

## Flukt's example launcher

Flukt comes with an example of a launcher, `examples/vehicles/example_launcher`: a made-up launcher of two stages for performance studies, with three degrees of freedom, a pitch program as a table of the time and a drag coefficient of the Mach number, and a check case of its own. The test sets it up in `rocket.guided` as a user would, filling the slots with the example's numbers with `rigg fill`: each stage's masses and stations, its thrust, specific impulse and nozzle, and the reference area, with no fairing, no tower and no pitch-over. The example's drag goes into the template's axial and normal force as `C_D cos(alpha_total)` and `C_D sin(alpha_total)`, which add up to it along the air's velocity at any angle.

Flown with the template's profile `ascent_3dof` through the example's check case, at the example's integrator tolerances of 1e-12, the two agree row by row through 413 s, from the pad to the second stage's burnout at 276 km and 8715 m/s. The height agrees to 0.08 mm, the speed to 4.8e-7 m/s, the mass to 5e-9 kg and the burnout's time to 7e-11 s: each within 3e-10 of its largest value. The template's layout is Flukt's physics and nothing else. `tests/example_launcher/README.md` has the details.

## JSBSim, the guided launcher

The third JSBSim check writes `rocket.guided`'s starting launcher as a JSBSim aircraft. Its stages' propellant, dry parts and fairing are JSBSim's tanks, which the script empties as they drop; its engines are JSBSim's rocket engines and nozzles, turned by the gimbals. The guidance is JSBSim functions at every step, and the autopilot JSBSim's PID controllers, 50 times a second as Flukt's. JSBSim flies the template's scenario `orbit` from the pad, through its wind, into an orbit of 198 by 300 km, with the script stepping through the phases. JSBSim has no rail and no terms of the changing mass, so the check has no tower and switches those terms off. It cuts the engine off when the apoapsis reaches 300 km, which the program reaches without the tower.

Over 400 s the flights agree to 21 m in height, 20 m east and 6 m north, 1200 km downrange. The speed agrees to 0.068 m/s of 7392 m/s, the attitude to 0.0023 degrees, the body rates to 0.0023 deg/s, the dynamic pressure to 1.7 Pa of 40 kPa, and the autopilot's commands to 1.6e-5 rad of the gimbals. Most of this is JSBSim's step. JSBSim's rocket engine gives in each step the thrust of the propellant it drew in the step before, so its thrust starts late, and the gravity turn magnifies the difference that makes. At half the step the differences nearly double. Extrapolated to a zero step, JSBSim comes 5 to 10 times closer: 3.2 m in height, 0.014 m/s in speed. Two differences do not change with the step. JSBSim's air above 86 km is thinner than Flukt's thermosphere, which turns the launcher by 2e-6 rad/s more in Flukt in the second stage's coast, where nothing holds it. JSBSim also sees the first stage's burnout at its next step, 11 microseconds late, so its second stage burns 1e-4 kg less.

The check also found that Flukt runs its controllers at the sum of the last run's time and the period, so their times drift by rounding to either side of the multiples of the period. A row of the recorder at a run's time shows the commands of the run before or after it, as the rounding falls. The check follows Flukt's clock to read JSBSim's commands the same way. `tests/jsbsim/README.md` has the details.

## Flukt's weather balloon

Flukt comes with an example of a weather balloon, `examples/weather_balloon.jsonc`: a latex balloon with 0.58 kg of helium and a 1.1 kg payload, bursting at 333 m^3 near 32 km and coming down on a parachute through a wind from the west. The test sets it up in `aerostat.balloon` as a user would, filling the slots with the example's numbers with `rigg fill`. The gas's mass goes in as the free lift that gives it, and the burst volume as the diameter of a sphere of that volume. Nothing in the vehicle file is written by hand.

Flown through the example's flight at the integrator's tolerances of 1e-12, the two agree row by row through 7574 s, from the launch through the burst after 4611 s to the landing. The height agrees to 4.1e-8 m in 32.5 km, the rate of descent to 6.4e-10 m/s, the volume to 2.1e-9 m^3 and the landing's time to 8e-9 s: each within 1.5e-11 of its largest value. These are differences of rounding, since the two compute the same forces by different paths. `tests/weather_balloon/README.md` has the details.

## ASTRA

ASTRA (Sóbester and others, AIAA Journal 52(4), 2014; BSD licence) is the University of Southampton's flight planner for high-altitude balloons. It flies a balloon's height alone, lets the wind carry the balloon exactly, and adds up the drift afterwards in steps of 3 s. Flukt flies the balloon in three dimensions, carried by the wind through its drag. The check flies one balloon through one sounding in both: a TA1000 of 1.0 kg with a free lift of 0.7 kg, a 1.0 kg payload and a 48-inch parachute, through a made-up summer sounding with a jet of 60 knots at 11.5 km and easterlies above 21 km.

The test fills the template's slots with ASTRA's balloon with `rigg fill`, and puts in ASTRA's drag curve with `rigg import`. ASTRA's viscosity is written by hand: the one change to the design that `rigg` does not make. ASTRA smooths a sounding before it flies through it, by up to 6 hPa and 4.8 K here, so `rigg import` puts ASTRA's own smoothed air and wind, as ASTRA wrote them, into the scenario. The flight is over Flukt's flat Earth with ASTRA's constant gravity.

| | ASTRA | Flukt |
|---|---|---|
| Altitude after 6339 s | 33,450 m | 33,465 m, the most apart at any time |
| Burst | the flight turns at 33,450 m after 6339 s | 33,713 m after 6372 s |
| Landing | after 9375 s, 63.1 km from the launch | after 9416 s, 541 m west of ASTRA's |
| Bursting where ASTRA's flight turns | descent of 3036 s | descent of 3038 s, landing 25 m from ASTRA's |

Three things make the differences:

- **ASTRA bursts early.** ASTRA bursts the balloon inside the function its integrator calls for the rate of change, the first time the integrator tries a moment past the burst diameter. The integrator then goes on from the last moment it kept. So ASTRA's flight turns 33 s early, 263 m below the burst diameter, while ASTRA reports the altitude it tried, 33,810 m. Flukt bursts at the burst diameter, in between, and its landing is 541 m west of ASTRA's after the extra half minute in the easterlies.
- **The drift.** The drifts differ by up to 101 m, in the jet. ASTRA adds up the wind at the end of each step of 3 s, which runs 40 m ahead there. Flukt's balloon takes about 2.4 s to follow the wind through its drag, which puts it 60 m behind.
- **The ascent.** The altitudes agree to 16 m in 33 km at every moment. ASTRA's air is 0.017 % lighter than Flukt's for the same pressure and temperature, and Flukt's balloon meets the air at a slight angle as it lags behind the wind.

Bursting where ASTRA's flight turns, Flukt lands 25 m from ASTRA, in a drift of 63 km. The check also found two quirks of ASTRA, beside the burst. In its descent the weight counts the remains of the envelope as a fraction of the payload, and the mass counts them as a fraction of the balloon; the check makes the two equal so that this does not matter. Right after the burst, while the payload still rises, ASTRA's parachute pulls it up for half a second. ASTRA's results are kept with the test, which needs neither ASTRA nor Python. `tests/astra/README.md` has the details, and how to run ASTRA again in an environment of its own.

## Flukt's example CubeSat

Flukt comes with an example of a CubeSat that detumbles, `examples/cubesat_detumble.jsonc`: a 3U CubeSat of 4 kg tumbling at 10 degrees a second at 500 km, slowed by the B-dot law on a noisy magnetometer's samples, with torquers of 0.2 A m^2, in IGRF-14's field. The test sets it up in `spacecraft.satellite` as a user would. It takes out the template's four wheels with `rigg remove`, fills the slots with the example's numbers with `rigg fill`, and puts one plate of no area into the template's plates models with `rigg import --plates`, since the example has no surfaces. Nothing in the vehicle file is written by hand.

Flown through the example's flight at the integrator's tolerances of 1e-12, the two agree row by row through three hours, as the rate falls from 10.1 to 0.15 degrees a second: the rates to 9.4e-12 deg/s, the field in body axes to 1.7e-15 T, the altitude to 3.8e-8 m, each within 1.2e-12 of its largest value. The magnetometer draws the same noise in both, and its samples and the dipoles they give are the same to the last bit. `tests/cubesat/README.md` has the details.

## Basilisk

Basilisk (AVS Laboratory, University of Colorado Boulder; ISC licence) is an astrodynamics framework that missions fly their flight software in. The check flies the template's starting satellite in both programs, from its tumble at 5 degrees a second through the B-dot law's detumbling to 4000 s, the pointing at the Sun to 7000 s and the pointing at the Earth to 10000 s. Basilisk flies it with its own spacecraft, reaction wheels, torque rods, gravity gradient and facets for sunlight and drag. Its own flight software points it: `hillPoint`, `attTrackingError`, `mrpFeedback` and `rwMotorTorque`. The B-dot law, the unloading and the Sun's target are Python modules of the template's laws, as Basilisk has none of them in the same form. The environment is one both have: a round Earth with J2, a dipole field along its axis, an exponential atmosphere turning with it, and the Sun where Flukt's ephemeris puts it. The magnetometer is perfect and the wheels have no friction, which the two programs would treat differently.

The check found that Flukt's reaction wheels turn with the body: their equation leaves out the body's angular acceleration about their axes, so the body answers their motors as if its inertia about their axes were larger by theirs. That is Flukt's, and is reported to it rather than changed. So Basilisk flies the satellite twice, with its own wheels and with Flukt's equation for them.

| | With Flukt's equation for the wheels | With Basilisk's wheels |
|---|---|---|
| Rates in the tumble | 1.7e-6 rad/s of 0.073 | 9.0e-4 rad/s |
| Rates pointing at the Earth | 1.3e-9 rad/s | 5.8e-7 rad/s, in the turn |
| Attitude pointing at the Earth | 9e-6 degrees | 0.0014 degrees |
| Wheels' speeds | 0.0093 rad/s of 174 | 2.2 rad/s at the Sun, 0.022 at the Earth |
| Torquers' dipoles in the tumble | 5.5e-4 A m^2 of 5 | 0.088 A m^2 |
| Position after 10000 s | 4 mm | 2 cm |

Three things make the differences:

- **Flukt's wheels.** In the tumble the wheels are idle. Flukt's turn with the body, as if locked, where Basilisk's spin on, and the tumbles come a percent apart. The Sun's pointing starts 0.83 degrees apart and takes the difference out, to 4e-9 rad/s by 7000 s.
- **Basilisk's step.** With Flukt's equation for the wheels, the tumble differs by 2.3e-5 of the rates and 1e-4 of the dipoles. Basilisk holds the field, the air and the shadow over each step of 0.01 s, and the B-dot law, which acts on the field's change, magnifies that. Each halving of the step halves the differences; extrapolated to a zero step, Basilisk comes 50 to 100 times closer.
- **The Sun's size.** Basilisk's Sun is 0.1 % smaller, so the visible fractions differ by up to 3.1e-4 in the penumbra.

In both programs the satellite points at the Sun to within 0.57 degrees and at the Earth to within 0.15 degrees, from 600 s after each turn. Basilisk's results are kept with the test, which needs neither Basilisk nor Python. `tests/basilisk/README.md` has the details, and how to run Basilisk again in an environment of its own.
