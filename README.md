# Rigg

Rigg sets up [Flukt](https://github.com/cstausland/FRIBS2) simulations from templates, one kind of vehicle at a time: a fin-stabilised rocket, a propeller aircraft, a balloon, a satellite. You fill in what the template asks for, usually the tables you already have, and Rigg writes ordinary Flukt files: a vehicle file and one or more scenarios. Flukt runs them without Rigg, and Rigg can open them again, even after they have been edited by hand.

Rigg is a working name, from the Norwegian *rigge*, to rig or set up.

```
rigg templates
rigg new my_rocket --template rocket.passive_axisymmetric --name "My rocket"
rigg import my_rocket/vehicle.jsonc tunnel.csv --slot cna --unit 1/deg --fill
rigg check my_rocket/vehicle.jsonc
flukt run my_rocket/scenarios/launch.jsonc
```

**Status:** parts 1 and 2 of the plan are done: the core library, editing JSONC in place, the command-line program, and the template `rocket.passive_axisymmetric` with tables given directly, converted from their conventions by `rigg import`, jet damping, and a check case against RocketPy. Next is part 3: the Python and WebAssembly front ends ([docs/design.md](docs/design.md), section 12).

**Documentation:**

- [docs/user_guide.md](docs/user_guide.md): using Rigg, filling slots and importing tables, checking files, templates of your own, how Rigg edits files
- [docs/templates.md](docs/templates.md): the template format, importing tables in other conventions, the extension `flukt.rigg`, and the rocket template
- [docs/building.md](docs/building.md): building Rigg, and how it gets Flukt
- [docs/simplifications.md](docs/simplifications.md): what the templates leave out
- [docs/validation.md](docs/validation.md): the templates checked against other tools
- [docs/design.md](docs/design.md): the design

**Licence:** MIT ([LICENSE](LICENSE)). The third-party code is listed in [third_party/README.md](third_party/README.md).
