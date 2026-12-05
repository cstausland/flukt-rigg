# The RocketPy check case

A check of the template `rocket.passive_axisymmetric` against RocketPy, the open-source rocket trajectory simulator (https://github.com/RocketPy-Team/RocketPy, MIT License). The rocket and its flight are those of Flukt's own comparison with RocketPy 1.13.0 (Flukt's `tests/data/rocketpy` and `docs/validation.md`): a made-up 5-inch hobby rocket of 17.5 kg with a von Kármán nose cone, four fins and a boat tail, which leaves a 5.2 m rail at 85 degrees towards north and reaches 1535 m after 18.4 s in a 6 m/s wind from the west.

The test `tests/unit/test_rocketpy.cpp` puts the rocket into the template as a user would, from RocketPy's numbers in RocketPy's own conventions, and flies it against RocketPy's flight with a Flukt check case. It leaves the design in the build folder, `build/<preset>/tests/rocketpy_design`, to look at and to fly.

A second check, [the example rocket](#the-example-rocket), flies the template's example rocket, with every table made by the methods, against RocketPy's flight of the same rocket built from its parts.

## Files

| File | What it is |
|---|---|
| `make_check_case.py` | The script that makes the files below from Flukt's `tests/data/rocketpy` |
| `tables/*.csv` | The rocket's tables in RocketPy's conventions: lift slope, centre of pressure, pitch damping and drag over Mach number; mass, inertia and thrust over time |
| `rocket.json` | Its single values: reference area and length, where the nose tip and the nozzle are |
| `checks/rocketpy.jsonc` | The check scenario: RocketPy's world (a flat Earth with constant gravity, its atmosphere, the wind) and a recorder of the centre of dry mass and the rocket's axis |
| `checks/rocketpy_atmosphere.jsonc` | RocketPy's atmosphere as tables |
| `checks/rocketpy_reference.csv` | RocketPy's flight at the check's times |
| `make_example_flight.py` | The script that flies the example rocket in RocketPy 1.14.0 and makes the files below |
| `example/example.jsonc` | The example rocket's check scenario, in the same world |
| `example/example_atmosphere.jsonc` | RocketPy's atmosphere as tables, to above the example rocket's apogee |
| `example/example_reference.csv` | RocketPy's flight of the example rocket at the check's times |
| `example/example_rocketpy.json` | RocketPy's numbers for the example rocket: its mass, centre of mass, normal force slope and centre of pressure, and its flight |

## The design

The same steps with the command-line program, from a new design:

```
rigg new rocketpy_design --template rocket.passive_axisymmetric --name "RocketPy's 5-inch hobby rocket"
rigg fill rocketpy_design/vehicle.jsonc reference_area 0.012667686977437444
rigg fill rocketpy_design/vehicle.jsonc reference_length 0.127
rigg fill rocketpy_design/vehicle.jsonc nozzle_position 2.48
rigg fill rocketpy_design/vehicle.jsonc nozzle_exit_area 0
rigg fill rocketpy_design/vehicle.jsonc xcg 1.28
rigg fill rocketpy_design/vehicle.jsonc clp 0
rigg fill rocketpy_design/vehicle.jsonc cld 0
rigg import rocketpy_design/vehicle.jsonc tables/cna.csv --slot cna --id cna_rocketpy --fill
rigg import rocketpy_design/vehicle.jsonc tables/cp.csv --slot xcp --id xcp_rocketpy --origin 1.28 --forward --fill
rigg import rocketpy_design/vehicle.jsonc tables/cmq.csv --slot cmq --id cmq_rocketpy --per L/V --fill
rigg import rocketpy_design/vehicle.jsonc tables/cd_power_on.csv --slot cd --id cd_power_on --fill
rigg import rocketpy_design/vehicle.jsonc tables/cd_power_off.csv --slot cd --id cd_power_off --fill --phase coast
rigg import rocketpy_design/vehicle.jsonc tables/mass.csv --slot mass --id mass_rocketpy --fill
```

and so on for `ixx`, `iyy` and `thrust`. The single values come first, so that the coefficients convert to this rocket's reference. What each convention means:

- **Positions.** RocketPy measures from the centre of dry mass, positive towards the nose; the template from the nose tip, positive aft. The nose tip is 1.28 m ahead of the centre of dry mass (`rocket.add_nose(..., position=1.28)` in Flukt's script), so `--origin 1.28 --forward`. The centre of mass stays at the centre of dry mass, since the propellant is centred on it: `xcg` is 1.28 m. The nozzle is 1.2 m behind it, 2.48 m from the tip.
- **Pitch damping.** RocketPy has no damping coefficient: each surface's own lift, as the turning rocket changes the air's angle at it, damps the rotation. A pitch rate q turns the air at a surface x ahead of the centre of mass by -q x / V, so the damping moment is -q S (sum of cl x^2) q / V: per q d / V, the coefficient is minus the sum of cl x^2 over d^2. The template's is per q L / (2 V), so `--per L/V`.
- **Drag.** RocketPy's drag acts along the rocket's axis, as the template's axial force does. It switches from the burning motor's curve to the burnt-out motor's at burnout, which is the template's coast phase.
- **Roll.** The flight has none: no cant, and no roll moment. `clp` and `cld` are zero.
- **Nozzle.** RocketPy's thrust does not change with the ambient pressure: the nozzle's exit area is zero.

## The check

RocketPy writes the centre of dry mass; the scenario records it from the nose tip and the rocket's axis. Flukt's recorders count their rows from the start of each phase, and the rail ends at a time of each program's own, but the boost ends exactly at the end of the thrust table, 3.3 s, in both. The check therefore compares the start, a time on the rail, and every 0.25 s from burnout to the apogee. The reference interpolates RocketPy's rows, 0.05 s apart, by their positions and velocities (Hermite) and their attitude quaternions; Flukt with RocketPy's own physics reproduces it to 0.2 mm and 0.005 degrees.

## Results

The design flies to within 3.7 m of RocketPy's flight: 0.7 m north, 3.4 m east and 1.1 m in height at the apogee, 430 m from the rail, and the axis within 0.17 degrees. The check allows 1.0 m, 4.0 m and 1.5 m, and 0.003 in each component of the axis.

The difference has two causes, found once by flying each part of it with Flukt's program, which gives the check's own numbers to the last digit, and comparing at the check's times. The rows below were measured with version 1 of the template, which had the normal force in the sine of the angle of attack and no normal force from the pitch rate; version 2 has both, as the last row:

| Comparison | Largest difference of the centre of mass | Axis | Height at 18.3 s |
|---|---|---|---|
| Flukt with RocketPy's own physics (Flukt's hand-written configuration) | 0.0002 m | 0.005 degrees | 0.00 m |
| ... with Flukt's own terms for the changing mass | 2.60 m | 0.18 degrees | -0.04 m |
| The Rigg design, version 1 of the template | 5.31 m | 0.36 degrees | +1.51 m |
| The Rigg design, version 2 of the template | 3.70 m | 0.17 degrees | +1.13 m |
| The Rigg design without terms for the changing mass, against Flukt's configuration without them | 3.02 m | 0.20 degrees | +1.56 m |
| ... with the normal force linear in the angle of attack, not its sine | 2.63 m | 0.17 degrees | +1.49 m |
| ... and the normal force of the pitch rate added | 1.56 m | 0.01 degrees | +1.17 m |

- **The terms for the changing mass**, 2.6 m: Flukt's terms differ from RocketPy's in three identified ways (Flukt's `docs/validation.md`), the largest being RocketPy's jet damping, a quarter of the standard one. The template takes Flukt's.
- **The template's layout**, 1.6 m: the template describes the whole rocket by tables of Mach number, where RocketPy computes each surface, and each of RocketPy's surfaces meets the air at its own speed, angle and Mach number as the rocket turns, which tables of the whole rocket average (`docs/simplifications.md`). Version 1 of the template added 1.5 m more: its normal force was linear in the sine of the angle of attack, where RocketPy's is linear in the angle (0.4 m; right after the rail the angle reaches 13 degrees in the crosswind), and it had no normal force from the pitch rate, which RocketPy's surfaces give as they turn (1.1 m, and most of the axis' difference). Version 2's `cnq`, from `cna`, `xcp` and `xcg`, is RocketPy's own sum over its surfaces.

## The example rocket

The second check flies the template's example rocket (`docs/methods.md`), with every table made by the methods, against RocketPy 1.14.0's flight of the same rocket. The first check tests the template's layout with another tool's tables; this one tests the methods and the layout together. The test writes the example inputs into a new design, as `rigg inputs --example` does, runs the methods, as `rigg generate` does, and flies the design against RocketPy's flight. It leaves the design in `build/<preset>/tests/rocketpy_example_design`.

`make_example_flight.py` builds the rocket in RocketPy from the same inputs: the tangent ogive nose and the four fins as RocketPy's own surfaces, and the motor as a `GenericMotor` from the same RASP file, with its casing and its propellant centred on the motor's middle, as Rigg's method has them. RocketPy computes neither the drag nor the mass of the parts, so it is given OpenRocket's (`tests/openrocket/example_rocket.json`), which the methods match (`docs/validation.md`). The world is the first check's: a flat Earth with constant gravity, RocketPy's standard atmosphere, a 6 m/s wind from the west, and a 5.2 m rail at 85 degrees towards north. The rocket of 24.4 kg leaves the rail at 30.2 m/s and reaches 2499 m after 22.6 s, 455 m north and 517 m west of the rail.

The design leaves out one of the example inputs, the nozzle's exit. RocketPy's thrust does not change with the ambient pressure, and OpenRocket's drag keeps the base drag while the motor burns; without the exit, the methods do the same.

RocketPy's state is the centre of dry mass of the rocket with the motor's casing, 0.933 m aft of the nose tip; the scenario records that point. The check compares the start, a time on the rail, and every 0.25 s from burnout, at 3.6 s, to 22.1 s, shortly before the apogee, as the first check does.

**Results.** The design flies to within 0.57 m north, 0.41 m east and 1.57 m in height of RocketPy's flight, which at 22.1 s is 670 m from the rail, and its axis within 0.0022 in each component, 0.13 degrees. The check allows 0.8 m, 0.6 m and 2.0 m, and 0.003 in each component of the axis.

The difference in height is much the same without wind, 1.7 m, so it does not come from the template's layout in the crosswind. About a third of it comes from the design's mass table. The method gives the mass at the thrust curve's points, with straight lines between them, where the mass falls with the impulse, which curves between them (`docs/simplifications.md`, "The methods: the mass"): during the burn the design's rocket is up to 48 g heavier than RocketPy's, 0.2 %. Given the mass every 0.02 s, the design flies to within 1.06 m in height, and its axis within 0.0003. The rest, about 1 m in 2499 m, has not been traced further.

**RocketPy 1.13.0.** This check was first made with RocketPy 1.13.0, and the design then flew 41 m east of RocketPy's flight at 22 s, with its axis 0.025 apart. RocketPy 1.13.0 applies the distance from its centre of dry mass, about which it writes its equations, to the centre of mass with the wrong sign (RocketPy's issue [#1186](https://github.com/RocketPy-Team/RocketPy/issues/1186), corrected in 1.14.0 by [#1196](https://github.com/RocketPy-Team/RocketPy/pull/1196)). Its aerodynamic forces turn the rocket as if the centre of mass were as far ahead of the centre of dry mass as it really is behind it. The example rocket's motor puts the centre of mass 7.8 cm behind the centre of dry mass at launch, so just after the rail, in the crosswind, RocketPy 1.13.0 turned the rocket into the wind with a moment about 40 % too large, and it drifted 41 m further west. Flying RocketPy 1.13.0 with that one sign turned brought the 41 m down to 0.7 m. The first check's rocket has its propellant centred on its centre of dry mass, where the sign makes no difference.

RocketPy 1.14.0 also corrects the nozzle's gyration tensor ([#1188](https://github.com/RocketPy-Team/RocketPy/pull/1188)), which sets its jet damping. This is the error Flukt's comparison found, a jet damping a quarter of the standard one, and the largest part of the first check's 2.6 m from the terms for the changing mass. The first check keeps Flukt's numbers, made with RocketPy 1.13.0, until Flukt's comparison is made again.

## Making the files again

```
python tests/rocketpy/make_check_case.py <Flukt's folder>/tests/data/rocketpy
```

with the folder of Flukt's RocketPy data, in a checkout of Flukt (https://github.com/cstausland/flukt). The script needs only Python's own library; RocketPy itself is needed only to make Flukt's data again (Flukt's `tests/data/rocketpy/README.md`).

```
python tests/rocketpy/make_example_flight.py
```

makes the example rocket's files, in `example/`. It needs RocketPy 1.14.0 (`pip install rocketpy==1.14.0`), and takes about ten minutes.
