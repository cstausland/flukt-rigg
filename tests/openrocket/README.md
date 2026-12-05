# The OpenRocket comparison

A check of the methods of the template `rocket.passive_axisymmetric` (`docs/methods.md`) against OpenRocket 24.12 (https://openrocket.info, GNU GPL v3), the most used design tool for hobby and research rockets. `docs/validation.md` has the results.

The test `tests/unit/test_openrocket.cpp` runs the methods on the template's example inputs and compares them with OpenRocket's numbers for the same rocket, which `make_reference.py` made once and `example_rocket.json` keeps. The test first checks that the reference was made from the template's example inputs as they are now, so that a change to them shows.

## Files

| File | What it is |
|---|---|
| `make_reference.py` | The script that builds the example rocket in OpenRocket and writes its numbers |
| `example_rocket.json` | OpenRocket's numbers: the version and the SHA-256 of the program that made them, the inputs, the reference area and length, the normal force slope, the centre of pressure and the drag with its parts at Mach 0.1 to 0.8, the mass properties without the motor, at launch and at burnout, and the motor's mass at the points of its thrust curve |

## How the rocket is built

The script reads the example inputs from the template, and builds the rocket from them as OpenRocket's own parts: a tangent ogive nose cone and a body tube of the inputs' fibreglass (1850 kg/m^3) and wall thickness, four trapezoidal fins of rounded profile, and the masses inside as OpenRocket's mass components, cylinders of their length and diameter centred where the inputs say. Every outside part has OpenRocket's regular paint, the inputs' finish. The motor comes from the template's `motors/example.eng`, through OpenRocket's reader of RASP files, in a mount of no mass whose aft end is at the inputs' motor position. The aerodynamics are OpenRocket's at zero angle of attack in its standard sea-level air; the mass properties are OpenRocket's mass calculator's.

## Making the numbers again

```
python tests/openrocket/make_reference.py <folder>/OpenRocket-24.12.jar
```

It needs Java 17 or later and JPype (`pip install jpype1`). OpenRocket's program is at https://github.com/openrocket/openrocket/releases/tag/release-24.12; `example_rocket.json` names the SHA-256 of the one used. The script runs OpenRocket without its window, and changes nothing but `example_rocket.json`.
