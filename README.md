# Rigg

Rigg sets up [Flukt](https://github.com/cstausland/FRIBS2) simulations from templates, one kind of vehicle at a time: a fin-stabilised rocket, a propeller aircraft, a balloon, a satellite. You fill in what the template asks for, usually the tables you already have, and Rigg writes ordinary Flukt files: a vehicle file and one or more scenarios. Flukt runs them without Rigg, and Rigg can open them again, even after they have been edited by hand.

Rigg is a working name, from the Norwegian *rigge*, to rig or set up.

```
rigg templates
rigg new my_rocket --template rocket.passive_axisymmetric --name "My rocket"
rigg check my_rocket/vehicle.jsonc
flukt run my_rocket/scenarios/launch.jsonc
```

**Status:** part 1 of the plan is done: the core library, the template format, opening and checking files against their template, editing JSONC in place, and the command-line program, with a first draft of the template `rocket.passive_axisymmetric`. Next is part 2: that template with tables given in other conventions, phases that switch tables, and a check case against RocketPy ([docs/design.md](docs/design.md), section 12).

**Documentation:**

- [docs/user_guide.md](docs/user_guide.md): using Rigg, checking files, templates of your own, how Rigg edits files
- [docs/templates.md](docs/templates.md): the template format, the extension `flukt.rigg`, and the rocket template
- [docs/building.md](docs/building.md): building Rigg, and how it gets Flukt
- [docs/simplifications.md](docs/simplifications.md): what the templates leave out
- [docs/design.md](docs/design.md): the design

**Licence:** MIT ([LICENSE](LICENSE)). The third-party code is listed in [third_party/README.md](third_party/README.md).
