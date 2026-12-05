# Validation

What Rigg's templates fly, Flukt computes, and Flukt's `docs/validation.md` compares Flukt with other tools and published data. Rigg's checks add two things: that a template's layout, filled with another tool's numbers through Rigg's conversions, flies as that tool flies; and that the methods that compute a template's tables (`docs/methods.md`) give what the established tools give for the same rocket.

| Check | What it compares | Agreement |
|---|---|---|
| [OpenRocket](#openrocket) | The methods `barrowman`, `drag`, `components` and `motor` against OpenRocket 24.12, for the template's example rocket | The normal force slope to twelve digits; the centre of pressure to 0.2 mm to Mach 0.5, 7.3 mm at Mach 0.8; the drag to 0.002 %; the mass and centre of mass to a micrometre, the pitch inertia to 0.03 % |
| RocketPy's Barrowman method | The method `barrowman` against RocketPy 1.13.0's, for the RocketPy check case's rocket (`tests/unit/test_rocket.cpp`) | The normal force slope to nine digits, the centre of pressure to a few micrometres |
| [RocketPy](#rocketpy) | `rocket.passive_axisymmetric`, filled with RocketPy's numbers by `rigg import` and `rigg fill`, against RocketPy 1.13.0's flight of a hobby rocket to its 1535 m apogee | 3.7 m and 0.17 degrees: 2.6 m from Flukt's terms for the changing mass, 1.6 m from the template's layout |

The checks run with the other tests (`ctest --preset clang`, or `build/<preset>/tests/rigg_tests -tc="RocketPy*"` and `-tc="OpenRocket*"`), and print their largest differences.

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

The rocket and its flight are those of Flukt's comparison with RocketPy 1.13.0: a made-up 5-inch hobby rocket of 17.5 kg with a nose cone, four fins and a boat tail, from a 5.2 m rail at 85 degrees into a 6 m/s crosswind, to 1535 m. The test makes a new design from the template, fills it with RocketPy's numbers in RocketPy's own conventions, and flies it as a check case of the vehicle file against RocketPy's flight. It converts on the way:

- the centre of pressure, which RocketPy measures from the centre of dry mass, positive towards the nose (`--origin 1.28 --forward`);
- the pitch damping, which RocketPy computes from each surface's lift, per omega d / V (`--per L/V`);
- the power-off drag, which fills the coast phase.

The design flies to within 3.7 m of RocketPy's flight, and its axis within 0.17 degrees. The difference is understood part by part:

| Cause | Moves the flight by |
|---|---|
| Flukt's terms for the changing mass, which differ from RocketPy's in three identified ways, the largest being RocketPy's jet damping, a quarter of the standard one (Flukt's `docs/validation.md`) | 2.6 m |
| The template's layout: tables of the whole rocket where RocketPy computes each surface | 1.6 m |

Flukt set up with RocketPy's own physics reproduces RocketPy's flight to 0.2 mm and 0.005 degrees at the check's times, which checks the reference itself. `tests/rocketpy/README.md` has the details, the files and how to make them again, and `docs/simplifications.md` the layout's part. Version 1 of the template, with the normal force in the sine of the angle of attack and no normal force from the pitch rate, flew to within 5.3 m and 0.36 degrees.
