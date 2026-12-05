# The RocketPy check case

A check of the template `rocket.passive_axisymmetric` against RocketPy, the open-source rocket trajectory simulator (https://github.com/RocketPy-Team/RocketPy, MIT License). The rocket and its flight are those of Flukt's own comparison with RocketPy 1.13.0 (Flukt's `tests/data/rocketpy` and `docs/validation.md`): a made-up 5-inch hobby rocket of 17.5 kg with a von Kármán nose cone, four fins and a boat tail, which leaves a 5.2 m rail at 85 degrees towards north and reaches 1535 m after 18.4 s in a 6 m/s wind from the west.

The test `tests/unit/test_rocketpy.cpp` puts the rocket into the template as a user would, from RocketPy's numbers in RocketPy's own conventions, and flies it against RocketPy's flight with a Flukt check case. It leaves the design in the build folder, `build/<preset>/tests/rocketpy_design`, to look at and to fly.

## Files

| File | What it is |
|---|---|
| `make_check_case.py` | The script that makes the files below from Flukt's `tests/data/rocketpy` |
| `tables/*.csv` | The rocket's tables in RocketPy's conventions: lift slope, centre of pressure, pitch damping and drag over Mach number; mass, inertia and thrust over time |
| `rocket.json` | Its single values: reference area and length, where the nose tip and the nozzle are |
| `checks/rocketpy.jsonc` | The check scenario: RocketPy's world (a flat Earth with constant gravity, its atmosphere, the wind) and a recorder of the centre of dry mass and the rocket's axis |
| `checks/rocketpy_atmosphere.jsonc` | RocketPy's atmosphere as tables |
| `checks/rocketpy_reference.csv` | RocketPy's flight at the check's times |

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

## Making the files again

```
python tests/rocketpy/make_check_case.py <Flukt's folder>/tests/data/rocketpy
```

with the folder of Flukt's RocketPy data, in a checkout of Flukt (https://github.com/cstausland/flukt). The script needs only Python's own library; RocketPy itself is needed only to make Flukt's data again (Flukt's `tests/data/rocketpy/README.md`).
