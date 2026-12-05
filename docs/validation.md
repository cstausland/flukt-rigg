# Validation

Rigg adds no physics of its own: what its templates compute, Flukt computes, and Flukt's `docs/validation.md` compares Flukt with other tools and published data. What Rigg's checks add is the templates: that a template's layout, filled with another tool's numbers through Rigg's conversions, flies as that tool flies.

| Check | What it compares | Agreement |
|---|---|---|
| [RocketPy](#rocketpy) | `rocket.passive_axisymmetric`, filled with RocketPy's numbers by `rigg import` and `rigg fill`, against RocketPy 1.13.0's flight of a hobby rocket to its 1535 m apogee | 3.7 m and 0.17 degrees: 2.6 m from Flukt's terms for the changing mass, 1.6 m from the template's layout |

The checks run with the other tests (`ctest --preset clang`, or `build/<preset>/tests/rigg_tests -tc="RocketPy*"`), and print their largest differences.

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
