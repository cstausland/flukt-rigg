# flukt-rigg

Rigg sets up [Flukt](https://github.com/cstausland/flukt) simulations from templates, one kind of vehicle at a time: you fill in what the template asks for, usually the tables you already have, and Rigg writes ordinary Flukt files, which Flukt runs without Rigg. This package is Rigg for the browser and Node.js, in WebAssembly.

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

Every function that reads or writes files takes them as a plain object of their contents by path, and writes what it changes back into it. `rigg-single.js` (`flukt-rigg/single`) is the same module as a classic script with the WebAssembly inside, for pages opened from the disk.

The documentation is in the repository: https://github.com/cstausland/flukt-rigg (docs/javascript.md). MIT licence; the module contains Flukt and its third-party code, whose licences are in `licenses/`.
