# Rigg from Python

The Python package `flukt-rigg` has what the program `rigg` has, as functions: it lists the templates, writes new designs, imports tables, fills slots, and checks and adopts files. It also comes with the program `rigg`, and with Rigg's JSONC editor, for editing Flukt's files from scripts without losing their comments.

```
pip install flukt-rigg              # Rigg
pip install "flukt-rigg[flukt]"     # with Flukt's own package, to fly the designs from Python
```

The package is imported as `flukt_rigg`, since `rigg` is another project's name on PyPI:

```python
import flukt_rigg as rigg

rigg.new("my_rocket", template="rocket.passive_axisymmetric", name="My rocket")
rigg.import_table("my_rocket/vehicle.jsonc", "tunnel.csv", slot="cna",
                  unit="1/deg", reference_area="200 cm^2", fill=True)
report = rigg.check("my_rocket/vehicle.jsonc", run=True)
print(report["passed"], report["slots"])
```

The package has Rigg and Flukt's library inside it, to check and run what it writes; it does not need Flukt's Python package. Paths are text or `pathlib.Path`, relative to the current folder. Problems raise `flukt_rigg.Error`, with the message the program prints.

## Functions

| Function | What it does | Returns |
|---|---|---|
| `templates(templates=None)` | Lists the templates | `[{"name", "version", "title", "origin"}]` |
| `template(name, templates=None)` | What a template asks for | Its name, version, title, description, starting scenarios, slots (title, description, unit, inputs, place, kind, required), the files it includes, its terms' inputs, its lists (with their keys, kinds, slots, options, phases and sums), methods, warnings and rules |
| `new(folder, template, name=None, overwrite=False, templates=None)` | Writes the template's starting files into the folder | The paths written |
| `check(path, run=False, flukt=True, templates=None)` | Checks a vehicle file or a scenario, as `rigg check` | The report (`docs/user_guide.md`, "The report as JSON") |
| `adopt(path, template, templates=None)` | Marks a vehicle file written by hand as made from a template | None |
| `update(path, templates=None)` | Updates a vehicle file made with an older version of its template, as `rigg update` | `{"from", "to", "changes"}` |
| `import_table(vehicle, table, slot, **options)` | Converts a table and adds it to the vehicle file, as `rigg import` | `{"id", "file", "points", "input", "input_min", "input_max", "inputs", "term", "conversions", "filled"}` |
| `import_sounding(scenario, sounding, **options)` | Puts a sounding's wind and air into a scenario, as `rigg import` of a sounding (`docs/user_guide.md`, "Importing a sounding") | `{"id", "points", "bottom", "top", "wind", "air", "columns", "variables", "files", "conversions", "changes", "notes"}` |
| `import_plates(vehicle, plates, model="surfaces", unit=None, origin=None)` | Puts a CSV file of plates into a vehicle file's plates model, replacing its plates, as `rigg import --plates` (`docs/templates.md`, "spacecraft.satellite") | `{"model", "plates", "area", "columns", "conversions", "notes"}` |
| `fill(vehicle, slot, value, phase=None, profile=None, mode=None, templates=None)` | Fills a slot with a table's ID, a variable's name or a number | `{"places", "changes"}` |
| `unfill(vehicle, slot, phase=None, profile=None, mode=None, templates=None)` | Removes a phase's or a mode's own filling | `{"places", "changes"}` |
| `add(vehicle, member, name, kind=None, choices=None, templates=None)` | Adds a member to one of the template's lists, as `rigg add`: `add("vehicle.jsonc", "contact", "tail_bumper", kind="skid")`; `choices` makes its kind's choices, `{"brake": "left"}` | `{"list", "name", "kind", "places", "slots"}` |
| `remove(vehicle, member, name, templates=None)` | Takes a member out of a list, with its slots, as `rigg remove` | `{"list", "name", "kind", "places", "slots"}` |
| `inputs(path, templates=None)` | What the inputs for the template's methods describe, as `rigg inputs` (`docs/methods.md`) | `{"inputs", "methods", "rocket"}`: each method, whether it is `ready` (or what is `missing`), and the state of what it `generated` |
| `example_inputs(path, overwrite=False, templates=None)` | Writes the template's example inputs into the vehicle file, as `rigg inputs --example` | The paths written |
| `generate(path, methods=None, slots=None, force=False, templates=None)` | Runs the template's methods and fills the slots with what they give, as `rigg generate` | `{"methods", "variables", "files", "filled", "changes", "left"}` |

`templates` names folders of templates of your own (a folder, or a list of them), as `--templates` does; the folders the environment variable `RIGG_TEMPLATES` names count too.

The options of `import_table` are those of `rigg import`, by keyword: `inputs` (a list of names, or text separated by commas), `factor`, `id`, `column`, `input_column`, `unit`, `input_unit` (text, or for several inputs a dict of each input's: `{"alpha": "deg"}`), `negate` (a list of names), `reference_area`, `reference_length`, `reference_span` and `reference_chord` (a number in m^2 and m, or text with a unit: `"200 cm^2"`), `per` (`"L/V"`), `origin` (a number in m, or text with a unit) and `forward`, `out_of_range`, `place` (`"automatic"`, `"inline"` or `"file"`), `overwrite`, and `fill` with `phase`, `profile` or `mode`. The result's `inputs` lists each input with its range, `{"input", "min", "max"}`, and `term` is the term added to a sum. `docs/templates.md`, "Importing tables", says what each converts.

A value for `fill` is a table's ID, a variable's name, a number, or a number with a unit: `{"value": 177, "unit": "cm^2"}`.

The options of `import_sounding` are those of `rigg import` for a sounding, by keyword: `id`, `columns` and `units` (dicts of each quantity's column and unit: `{"height": "Z"}`, `{"pressure": "hPa"}`; the quantities are `height`, `pressure`, `temperature`, `speed`, `direction`, `north` and `east`), `geopotential`, `place` and `overwrite`. The result's `bottom` and `top` are the sounding's lowest and highest altitudes in m, `wind` and `air` whether it had them, `columns` the column each quantity was read from, and `notes` what Rigg noted.

The options of `import_plates`: `model`, the plates model the plates go into; `unit`, the positions' unit and the areas' in its square where the headings give none, as Flukt writes units (`"mm"`); and `origin`, where the file's positions are measured from, `[x, y, z]` in `unit`, in the body axes from the reference point. The result's `plates` is how many were read and `area` their area in all, in m^2.

## Editing Flukt's files

`flukt_rigg.Document` is the editor Rigg itself uses (`docs/user_guide.md`, "How Rigg edits files"): it changes only the text of what it changes, so comments, the order of the keys and the layout stay.

```python
path = pathlib.Path("my_rocket/vehicle.jsonc")
doc = rigg.Document(path.read_text(encoding="utf-8"), str(path))
doc.set("/parameters/thrust_factor/value", 1.02)
doc.set("/setup/variables/note", "a variable", comment="Added from a script.")
doc.remove("/envelope")
path.write_text(doc.text, encoding="utf-8")
```

| Member | Meaning |
|---|---|
| `Document(text, source="text")` | Parses JSON with comments; `source` names it in messages |
| `text`, `value` | The text, and its value as Python objects (without comments) |
| `contains(pointer)`, `get(pointer, default=None)` | Whether there is a value at a JSON pointer, and what it is |
| `keys(pointer="")` | The keys of an object, in the order of the text |
| `position(pointer)` | The line and the column (from 1) of a value, or None |
| `set(pointer, value, comment="")` | Sets a value; a member it adds gets `comment` above it, and keeps the order of a dictionary's keys |
| `insert(pointer, value)` | Inserts into an array before the element `pointer` names, or at its end with `-` |
| `remove(pointer)` | Removes a member or an element |

## Flying designs from Python

Flukt's own package runs the files Rigg writes:

```python
import flukt
import flukt_rigg as rigg

rigg.new("design", template="rocket.passive_axisymmetric")
rigg.import_table("design/vehicle.jsonc", "cd_tunnel.csv", slot="cd")
rigg.import_table("design/vehicle.jsonc", "cd_cfd.csv", slot="cd")
for table in ("cd_example", "cd_tunnel", "cd_cfd"):
    rigg.fill("design/vehicle.jsonc", "cd", table)
    sim = flukt.Simulation.from_file("design/scenarios/launch.jsonc")
    sim.run()
    print(table, max(sim.results("trajectory")["geo.altitude"]))
```

This is how a study can vary what Flukt cannot see, such as which table fills a slot, or a rocket's shape once the methods of part 4 compute its tables (`docs/design.md`, section 4): Rigg writes each design, and Flukt flies it.

## The program

The package installs the program `rigg` among the environment's programs. `python -m flukt_rigg <arguments>` runs it too, for when that folder is not on the path:

```
python -m flukt_rigg check my_rocket/vehicle.jsonc
```

## From the source

`pip install .` in a checkout builds the package: it needs a C++20 compiler and CMake 3.25 or newer, and fetches Flukt with Git. For working on Rigg, a build with `-DRIGG_BUILD_PYTHON=ON` puts the package in `build/<preset>/python`, and `ctest` runs its tests (`tests/python`) with the others (`docs/building.md`).
