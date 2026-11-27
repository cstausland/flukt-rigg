# Rigg

Rigg sets up [Flukt](https://github.com/cstausland/FRIBS2) simulations from templates, one kind of vehicle at a time: a fin-stabilised rocket, a propeller aircraft, a balloon, a satellite. You fill in what the template asks for, usually the tables you already have, and Rigg writes ordinary Flukt files: a vehicle file and one or more scenarios. Flukt runs them without Rigg, and Rigg can open them again, even after they have been edited by hand.

Rigg is a working name, from the Norwegian *rigge*, to rig or set up.

**Status:** the design is agreed ([docs/design.md](docs/design.md)); nothing is built yet. The first template will be a passive axisymmetric rocket, with tables given directly and Barrowman's method as an optional extra.

**Licence:** MIT ([LICENSE](LICENSE)).
