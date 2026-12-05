# Changelog

Every change that a user of Rigg may notice: in the templates, the files Rigg writes, the command-line program, and the C++, Python and JavaScript interfaces. Versions before 1.0 may change them; each such change is listed here, with what to do about it.

## 0.2.0 (unreleased)

- **`rocket.passive_axisymmetric` is at version 2.** The normal force is linear in the angle of attack, as in Barrowman's method, RocketPy and OpenRocket, not in its sine; and the pitch and yaw rates give a normal force too, by a new slot `cnq`, which the starting file fills from `cna`, `xcp` and `xcg`. Against RocketPy the design now flies to within 3.7 m and 0.17 degrees, from 5.3 m and 0.36 degrees. *What to do*: files made with Rigg 0.1.0 are at version 1 and no longer fit; `rigg update <vehicle file>` updates them, changing only the places the update names.
- **`rigg update`**, and templates' `updates`, which say how to bring files made with older versions up to date (`docs/templates.md`, "Versions"). `rigg check` on an older file says to run it.
- **Methods that compute the slots** of `rocket.passive_axisymmetric` from a description of the rocket in the vehicle file's extension (`docs/methods.md`): Barrowman's method, as RocketPy has it, for the normal force, the centre of pressure, the pitch damping and the roll moments; OpenRocket's drag build-up, with and without the motor's base drag; the mass, centre of mass and inertia against time from the parts' materials, the masses inside and the motor; and the thrust from a RASP motor file (.eng). They hold below Mach 0.8, to which they narrow the envelope.
- **`rigg inputs`** shows what the inputs describe and whether each method has what it needs; `--example` writes the template's example inputs, with a motor file. **`rigg generate`** runs the methods and fills the slots with their tables, leaving slots that hold tables of your own unless `--slots` names them; `--method` runs only some. The extension keeps a record of what each method wrote, and `rigg check` says whether it is up to date with the inputs. In Python `inputs`, `example_inputs` and `generate`; in JavaScript `inputs`, `exampleInputs` and `generate`.
- **Templates' `methods` and `example_inputs`** say which of Rigg's methods fill which slots, and what the example inputs are (`docs/templates.md`, "Methods"). `rigg template` and `template()` list a template's methods.
- **A slot kind `rate_force_coefficient`**, for a force per rate, which `rigg import` converts by the reference area and length and by `--per L/V`; and a slot's `default`, an expression of the template's own that `rigg check` does not note as unchecked. Slots may be filled with a variable that holds an expression.

## 0.1.0 (2 December 2026)

The first public release, built on Flukt 0.2.0.

- **Templates**: one kind of vehicle at one level of detail, with the slots the user fills in, the rules a vehicle file must meet to fit, and starting files that are ordinary Flukt files. Templates are data; templates of your own come from folders (`docs/templates.md`).
- **The first template**, `rocket.passive_axisymmetric`: a fin-stabilised rocket with its aerodynamics as tables of Mach number, the power-off drag after burnout, mass properties and thrust as tables of time, jet damping, a parachute, and a static margin output. Checked against RocketPy (`docs/validation.md`); its simplifications are in `docs/simplifications.md`.
- **Tables in the conventions they come in**: `rigg import` converts units, reference areas and lengths, the normalisation of damping coefficients, and the origin and direction of positions, and `rigg fill` points a slot at a table or a number in the setup, a phase or a mode (`docs/user_guide.md`).
- **Checking files**: `rigg check` says whether Flukt accepts a vehicle file or a scenario, whether it fits its template and why not, and how each slot is filled; it adopts files written by hand into a template (`rigg adopt`).
- **Editing in place**: Rigg changes Flukt's JSONC files without losing their comments, the order of their keys or their layout.
- **Interfaces**: the program `rigg`; the C++ library; the Python package `flukt-rigg` (`import flukt_rigg`, `docs/python.md`); the JavaScript module `flukt-rigg` in WebAssembly (`docs/javascript.md`).
