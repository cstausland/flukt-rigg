# Rigg

Rigg sets up [Flukt](https://github.com/cstausland/flukt) simulations from templates, one kind of vehicle at a time: a fin-stabilised rocket, an aircraft described by tables, a propeller aircraft with landing gear, a guided launcher of stages, a sounding balloon and a satellite with reaction wheels and magnetorquers. You fill in what the template asks for, usually the tables you already have, in the conventions they come in, and Rigg writes ordinary Flukt files: a vehicle file and the scenarios that fly it. Flukt runs them without Rigg, and Rigg can open them again, even after they have been edited by hand.

```
rigg new my_rocket --template rocket.passive_axisymmetric --name "My rocket"
rigg import my_rocket/vehicle.jsonc tunnel.csv --slot cna --unit 1/deg --reference-area "200 cm^2" --fill
rigg check my_rocket/vehicle.jsonc
flukt run my_rocket/scenarios/launch.jsonc
```

- **Templates** say what a kind of vehicle needs: the slots you fill (for the rocket: its normal force slope, centre of pressure, damping and drag over Mach number; its mass, centre of mass, inertia and thrust over time; for the aircraft: its coefficients built up from tables as JSBSim builds them, its engine's thrust and fuel flow, its mass and fuel; for the propeller aircraft also its propeller's coefficients, its engine's power and its wheels and skids, as many as you add; for the launcher its stages, as many as you add, each with its masses, engine, gimbal and aerodynamics, and its guidance and autopilot; for the balloon its free lift, envelope, burst diameter, payload, drag over the Reynolds number and parachute; for the satellite its mass and inertia, its reaction wheels, as many as you add, its magnetorquers, magnetometer and control gains, and its surfaces as plates), and how Flukt's models read them. Templates are data, and you can write your own.
- **Your tables, as they come**: per degree or per radian, on another reference area or wing, with the damping per omega L / V, with positions from the base or from the centre of mass, with an aileron the other way round, as grids or columns of several inputs; a sounding's wind and air, from the heights or pressures it comes in; a satellite's plates, in other units and from another origin. Rigg converts them and says what it converted.
- **Or tables from the rocket's shape**: with no tables yet, Rigg computes them from a description of the rocket, its parts, fins, masses and motor file, by Barrowman's method, OpenRocket's drag build-up and the mass of the parts (`rigg generate`), and says when they are out of date with the description.
- **Checks**: whether Flukt accepts the files, whether they still fit their template after hand edits and why not, how each slot is filled, in each phase, and warnings of a design that may fly badly, such as a small static margin.
- **Ordinary files**: nothing of Rigg's is needed to run them, and Rigg edits them without losing your comments.

The rocket template is checked against RocketPy: filled with RocketPy's numbers, it flies RocketPy's rocket to within 1.9 m at a 1535 m apogee, and every part of that difference is explained. Its methods give OpenRocket's normal force, drag and mass for the same rocket. The aircraft template, filled with NASA's F-16, flies as Flukt's own F-16 to 2e-7 of each quantity and within the range of the tools that flew NASA's check case; its starting jet trainer flies a manoeuvre with every control as JSBSim flies it, to 6 cm after 18 km. The propeller aircraft template, set up as Flukt's example light aircraft, flies Flukt's example flight from takeoff to landing to a ten-millionth; its starting four-seater flies and rolls as JSBSim's, with JSBSim's own propeller and contact points, to 2.5 cm after 6.3 km in the air and 5 cm after a 185 m takeoff run. The launcher template, set up as Flukt's example launcher, flies the example's ascent to 3e-10; its starting launcher flies into orbit through a wind as JSBSim flies it, with JSBSim's own rocket engines, to 21 m in height after 1200 km, most of that JSBSim's step. The balloon template, set up as Flukt's example weather balloon, flies the example's flight to 1.5e-11; a balloon flown through a sounding as ASTRA flies it rises to within 16 m of ASTRA's in 33 km, and lands 25 m from ASTRA's landing in a drift of 63 km when both burst at the same height. The satellite template, set up as Flukt's example CubeSat, detumbles as the example to 1.2e-12; its starting satellite detumbles and points at the Sun and the Earth as Basilisk flies it with its own wheels, torque rods and flight software, to 1.3e-9 rad/s at the Earth with Flukt's equation for the wheels ([docs/validation.md](docs/validation.md)).

## Installing

```
pip install flukt-rigg          # the program rigg, and the Python package flukt_rigg
npm install flukt-rigg          # the JavaScript module, in WebAssembly
```

Or build it from the source with CMake and a C++20 compiler ([docs/building.md](docs/building.md)).

## Documentation

- [docs/user_guide.md](docs/user_guide.md): using Rigg: new designs, filling slots and importing tables, checking files, templates of your own, how Rigg edits files
- [docs/methods.md](docs/methods.md): computing the rocket's tables from its shape, and the inputs
- [docs/templates.md](docs/templates.md): the template format, sums of terms, lists, importing tables in other conventions, the extension `flukt.rigg`, and the rocket, aircraft, launcher, balloon and satellite templates
- [docs/python.md](docs/python.md) and [docs/javascript.md](docs/javascript.md): Rigg from Python and from JavaScript
- [docs/simplifications.md](docs/simplifications.md): what the templates leave out, and how much it matters
- [docs/validation.md](docs/validation.md): the templates and the methods checked against other tools
- [docs/building.md](docs/building.md): building Rigg, and how it gets Flukt
- [docs/design.md](docs/design.md): the design, and what comes next
- [CHANGELOG.md](CHANGELOG.md), [CONTRIBUTING.md](CONTRIBUTING.md), [SECURITY.md](SECURITY.md)

**Status:** version 0.1.0 is released, with the template `rocket.passive_axisymmetric`. The main branch adds the methods that compute a rocket's tables from its shape, the warnings, the templates `aircraft.tables`, `aircraft.propeller`, `rocket.guided`, `aerostat.balloon` and `spacecraft.satellite`, and the import of soundings and plates, for 0.2.0 ([CHANGELOG.md](CHANGELOG.md)). Next: more templates, and a graphical interface ([docs/design.md](docs/design.md), section 12).

Rigg is a working name, from the Norwegian *rigge*, to rig or set up.

**Licence:** MIT ([LICENSE](LICENSE)). The program and the packages contain Flukt and its third-party code, under their own licences (MIT, and ERFA's BSD licence); the third-party code in this repository is listed in [third_party/README.md](third_party/README.md).
