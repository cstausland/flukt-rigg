# Rigg from JavaScript

Rigg is also a WebAssembly module, for the browser and Node.js: the npm package `flukt-rigg`. It has what the program `rigg` and the Python package have, and Rigg's JSONC editor, with Flukt's library inside it to check and run what it writes. It is the base of a graphical interface in a web page (`docs/design.md`, section 8).

```js
import createRigg from "flukt-rigg";

const rigg = await createRigg();
const files = {};                                     // the files, by path
rigg.create("rocket.passive_axisymmetric", "my_rocket", files, { name: "My rocket" });
files["tunnel.csv"] = "Mach,CNa\n0,0.2\n0.5,0.21\n1.0,0.25\n";
rigg.importTable("my_rocket/vehicle.jsonc", "tunnel.csv", files,
                 { slot: "cna", unit: "1/deg", reference_area: "200 cm^2", fill: true });
const report = rigg.check("my_rocket/vehicle.jsonc", files, { run: true });
console.log(report.passed, report.slots);
```

## Files

A page has no disk, so every function that reads or writes files takes them as a plain object of their contents by path: text, or bytes (a `Uint8Array`). Paths use `/` and are relative. The function writes what it creates or changes back into the same object, as text, and leaves the rest as it was. To keep a design, save the object's files; to open one, put its files into an object.

## Functions

| Function | What it does | Returns |
|---|---|---|
| `templates(options?)` | Lists the templates | `[{ name, version, title, origin }]` |
| `template(name, options?)` | What a template asks for | Its name, version, title, description, starting scenarios, slots, the files it includes, its terms' inputs, its lists, methods, warnings and rules |
| `create(template, folder, files, options?)` | Writes the template's starting files into `files` under `folder`; options `name`, `overwrite` | The paths written |
| `check(path, files, options?)` | Checks a vehicle file or a scenario; options `run`, `flukt` | The report (`docs/user_guide.md`, "The report as JSON") |
| `adopt(path, template, files, options?)` | Marks a vehicle file written by hand as made from a template | Nothing |
| `update(path, files, options?)` | Updates a vehicle file made with an older version of its template | `{ from, to, changes }` |
| `importTable(vehicle, table, files, options)` | Converts a table and adds it to the vehicle file; the options of `rigg import` | `{ id, file, points, input, input_min, input_max, inputs, term, conversions, filled }` |
| `importSounding(scenario, sounding, files, options?)` | Puts a sounding's wind and air into a scenario; options `id`, `columns`, `units`, `geopotential`, `place`, `overwrite`, as the Python package's `import_sounding` | `{ id, points, bottom, top, wind, air, columns, variables, files, conversions, changes, notes }` |
| `importPlates(vehicle, plates, files, options?)` | Puts a CSV file of plates into a vehicle file's plates model, replacing its plates; options `model`, `unit`, `origin` (`[x, y, z]`), as the Python package's `import_plates` | `{ model, plates, area, columns, conversions, notes }` |
| `fill(vehicle, slot, value, files, options?)` | Fills a slot; options `phase`, `profile`, `mode` | `{ places, changes }` |
| `unfill(vehicle, slot, files, options)` | Removes a phase's or a mode's own filling | `{ places, changes }` |
| `add(vehicle, member, name, files, options?)` | Adds a member to one of the template's lists, as `rigg add`; options `kind`, and `choices`, an object of its kind's choices: `{ brake: "left" }` | `{ list, name, kind, places, slots }` |
| `remove(vehicle, member, name, files, options?)` | Takes a member out of a list, with its slots, as `rigg remove` | `{ list, name, kind, places, slots }` |
| `inputs(path, files, options?)` | What the inputs for the template's methods describe (`docs/methods.md`) | `{ inputs, methods, rocket }` |
| `exampleInputs(path, files, options?)` | Writes the template's example inputs into the vehicle file; option `overwrite` | The paths written |
| `generate(path, files, options?)` | Runs the template's methods and fills the slots with what they give; options `methods`, `slots` (lists of names), `force` | `{ methods, variables, files, filled, changes, left }` |
| `version`, `fluktVersion` | The versions of Rigg and of the Flukt inside it | |

The options of `importTable` have the names of the Python package's: `slot` (required), `inputs`, `factor`, `id`, `column`, `input_column`, `unit`, `input_unit` (text, or an object of each input's: `{ alpha: "deg" }`), `negate`, `reference_area`, `reference_length`, `reference_span`, `reference_chord`, `per`, `origin`, `forward`, `out_of_range`, `place`, `overwrite`, `fill`, `phase`, `profile` and `mode` (`docs/python.md`). An option a function does not take is an error, with its name.

Templates of your own are folders among the files: give their names as the option `templates` (`{ templates: ["my_templates"] }`); `templates()` and `template()` then take the files as the option `files`.

Errors are JavaScript `Error`s with the message the program prints.

## Editing Flukt's files

`rigg.Document` is Rigg's JSONC editor, as in Python (`docs/python.md`, "Editing Flukt's files"):

```js
const doc = new rigg.Document(files["my_rocket/vehicle.jsonc"], "my_rocket/vehicle.jsonc");
doc.set("/parameters/thrust_factor/value", 1.02);
doc.set("/setup/variables/note", "a variable", "Added from a page.");
files["my_rocket/vehicle.jsonc"] = doc.text;
doc.delete();                                          // objects from C++ must be deleted
```

Its members are `text`, `value`, `contains(pointer)`, `get(pointer)` (`undefined` if there is nothing there), `keys(pointer)`, `position(pointer)` (`{ line, column }`), `set(pointer, value, comment?)`, `insert(pointer, value)` and `remove(pointer)`.

## The files of the package

| File | What it is |
|---|---|
| `rigg.js`, `rigg.wasm` | An ES module: `import createRigg from "flukt-rigg"` (or `"./rigg.js"`) |
| `rigg.d.ts` | Its TypeScript definitions |
| `rigg-single.js` | A classic script with the WebAssembly inside, which defines the global function `createRigg`: for pages opened from the disk, where browsers do not let a script load a separate `.wasm` file (`flukt-rigg/single`) |

To fly a design in the page, Flukt's own JavaScript module runs the same files (Flukt's `docs/c_and_javascript.md`): `flukt.Model.fromText(files["my_rocket/scenarios/launch.jsonc"], { files, baseDir: "my_rocket/scenarios" })`.

## Building it

The Emscripten SDK builds the module (`docs/building.md`):

```
cmake --preset emscripten
cmake --build --preset emscripten
ctest --preset emscripten
```

The folder `build/emscripten/web` is then the npm package, and `ctest` runs its tests (`tests/wasm/test_rigg.mjs`) with Node.js.
