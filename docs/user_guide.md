# Using Rigg

Rigg sets up Flukt simulations from templates. You pick a template, Rigg writes its starting files, and you fill in what the template asks for, usually with tables you already have. The result is ordinary Flukt files, which Flukt runs without Rigg. Rigg can open them again later and say whether they still fit their template, even after you have edited them by hand.

`docs/templates.md` describes the templates, `docs/methods.md` the methods that compute slots from a description of the vehicle, `docs/python.md` and `docs/javascript.md` Rigg from Python and JavaScript, `docs/building.md` how to build Rigg, and `docs/design.md` why it is made this way.

## A new design

```
rigg templates
rigg template rocket.passive_axisymmetric
rigg new my_rocket --template rocket.passive_axisymmetric --name "My rocket"
```

`rigg templates` lists the templates, and `rigg template <name>` shows what one asks for: its slots, with their units and what their tables are over, and its starting scenarios. `rigg new` writes the template's starting files into a folder: a vehicle file, the scenarios that fly it and the tables it names. It will not replace files that are there already, unless you give `--overwrite`.

The starting files work as they are, with made-up tables. Fill the slots with your own, then check the design and fly it with Flukt:

```
rigg check my_rocket/vehicle.jsonc
flukt run my_rocket/scenarios/launch.jsonc
```

## Filling the slots

Each slot is filled by a table, under an ID among the vehicle file's variables, or by a number:

```jsonc
"variables": {
  "cna": "cna_tunnel",
  // Imported by Rigg from ../tunnel.csv for the slot cna; converted: values from 1/deg to 1/rad.
  "cna_tunnel": { "table": { "axes": [[0.0, 0.4, 0.8]], "values": [12.3, 12.5, 13.2] }, "inputs": ["aero.mach"], "out_of_range": "clamp" },
  ...
}
```

You can write this by hand, but two commands do it for you.

**rigg import** reads a table from a CSV file (a header, comments after `#`, as Flukt reads tables), converts it from the convention it is given in to the template's, and adds it under its ID. `--fill` also fills the slot with it:

```
rigg import my_rocket/vehicle.jsonc tunnel.csv --slot cna --column CNa --unit 1/deg --reference-area "200 cm^2" --fill
```

```
Imported the table cna_tunnel for the slot cna: 3 points, aero.mach from 0 to 0.8, in the vehicle file.
  converted: values from 1/deg to 1/rad
  converted: reference area 0.02 m^2 to 0.0177 m^2
Filled the slot cna with cna_tunnel at setup.variables.cna.
Changed the envelope aero.mach: max 2 to 0.8, where the table cna_tunnel ends.
```

| Option | Meaning |
|---|---|
| `--slot <slot>` | The slot the table is for (required): a slot of tables, or a sum of terms, for one of its terms |
| `--inputs <name>,...` | For a slot whose tables may be over any of its inputs, and a sum's terms: the inputs the table is over, in the order of its axes, by name in full or by the last part (`mach,alpha`). Without it, Rigg takes the columns named like the slot's inputs, or the inputs a grid's corner cell names (`beta\alpha`) |
| `--factor <name>` | For a term of a sum: the template's factor that multiplies the table, such as `q_hat` or `elevator` |
| `--id <id>` | The table's ID; from the file's name if not given, such as `cna_tunnel` for `tunnel.csv` (for a term, the file's name alone) |
| `--column <name>`, `--input-column <name>` | The columns to read: the values (the column named like the slot, or the second of two) and the input (the first) |
| `--unit <unit>`, `--input-unit <unit>` | The values' unit and the input's, as Flukt writes units: `1/deg`, `mm`, `lbf`, `kg mm^2`, `ms`. For a table of several inputs, each input's by name: `--input-unit alpha=deg,altitude=ft` |
| `--negate <name>,...` | The inputs, and the factor, whose sign the table has the other way round from the template's convention, such as an aileron positive to the left |
| `--reference-area <area>`, `--reference-length <length>` | The reference the coefficients were given for, such as `"200 cm^2"` (m^2 and m if no unit is given) |
| `--reference-span <length>`, `--reference-chord <length>` | For a template with a span and a chord, as `aircraft.tables`: the lengths the coefficients were given for |
| `--per L/V` | The damping is per omega L / V, not per omega L / (2 V) |
| `--origin <length>`, `--forward` | Positions are measured from a point this far aft of the vehicle's reference point (in the values' unit if no unit is given), and forward from it |
| `--out-of-range clamp\|linear\|error` | Flukt's setting for outside the table; `clamp` by default |
| `--inline`, `--file` | Put the table in the vehicle file, or in `data/<id>.csv` (`data/<id>.json` beyond two inputs); by default, tables of up to ten points go in the vehicle file |
| `--overwrite` | Replace a table of the same ID, and its file |
| `--fill` | Fill the slot with the table, or add its term to the sum; with `--phase` (and `--profile`) or `--mode`, there only |

A table of two inputs is a grid, as Flukt reads one (a corner cell, which may name the two inputs as `beta\alpha`, the second input's points along the first row), or columns, one for each input and one of values; a table of more inputs is columns. For an aircraft, a pitching moment derivative per degree of elevator, over the Mach number, on another wing's chord, goes in as a term of the sum `c_pitch`:

```
rigg import jet/vehicle.jsonc cm_de.csv --slot c_pitch --factor elevator --unit 1/deg --reference-chord 2.1 --fill
```

```
Imported the table cm_de for the term elevator * cm_de of c_pitch: 4 points, aero.mach from 0 to 0.85, in the vehicle file.
  converted: values from 1/deg to 1/rad
  converted: reference chord 2.1 m to 1.9 m
Added the term elevator * cm_de to the sum c_pitch at setup.variables.c_pitch.
```

`docs/templates.md`, "Importing tables", says which conventions each kind of slot converts. When a table fills a slot, Rigg narrows the vehicle's envelope to the table's range, so that Flukt warns when a flight leaves the tables.

**rigg fill** fills a slot with a table already among the variables, or with a number, which may have its unit, in the setup or in a phase or a mode:

```
rigg fill my_rocket/vehicle.jsonc reference_area 0.0127
rigg fill my_rocket/vehicle.jsonc reference_area "127 cm^2"
rigg fill my_rocket/vehicle.jsonc cd cd_power_off --phase coast
rigg fill my_rocket/vehicle.jsonc cd --reset --phase coast
```

A phase is named by its name, in every profile that has one of that name, or with `--profile` in one. `--reset` removes a phase's or a mode's own filling, so that the setup's holds there again. Rigg refuses what does not suit, and says why: a table over other inputs than the slot's, a table for a slot that takes a single value, an ID that is not there (with the closest that is).

## Parts in numbers of your own

Some parts come in numbers you choose: an aircraft's wheels and skids, a launcher's stages. A template keeps such parts in a **list**, and each part you add is a **member** of it, with slots of its own named after it. `rigg template` shows a template's lists, the kinds of member each takes and the choices each kind offers. In `aircraft.propeller` the members are contact points:

```
rigg add my_aircraft/vehicle.jsonc contact tail_bumper --kind skid
rigg add my_aircraft/vehicle.jsonc contact left_main --choose brake=left,retracts=yes
rigg remove my_aircraft/vehicle.jsonc contact nose
```

`rigg add` writes the member, a Flukt model of its name, and its slots among the variables, at made-up starting values: `tail_bumper_station`, `tail_bumper_stiffness` and so on, which `rigg fill` fills as any other. `--kind` chooses the kind of member, here a skid rather than a wheel, and `--choose` makes the choices its kind offers, such as the wheel's brake; it may be given once for each choice. A comment above the member says what it is and which command added it. `rigg remove` takes the member out, with its slots and those comments. Neither writes anything if the vehicle file would then break a rule of the template it kept before. `rigg check` lists the members it finds. A member you add or rename by hand is one too, as long as its slots and rules are there.

In `rocket.guided` the members are stages, in the order they burn:

```
rigg add my_launcher/vehicle.jsonc stage third
rigg remove my_launcher/vehicle.jsonc stage second
```

A stage is found by its engine, the model `third_engine`. Adding it also writes its gimbal's actuators, its dry part and its propellant among the vehicle's parts, and its phases in each profile: its ignition, burn, coast and separation, before the phase `orbit`, so that it burns after the stages before it. A comment above each says which stage it belongs to, and removing the stage takes them all out.

## Computing the slots

A design that has no tables yet can have the template's methods compute them, from a description of the vehicle in the vehicle file: for a rocket, its parts, fins, what is inside it and its motor file (`docs/methods.md`).

```
rigg inputs my_rocket/vehicle.jsonc --example
rigg inputs my_rocket/vehicle.jsonc
rigg generate my_rocket/vehicle.jsonc
```

`rigg inputs --example` writes the template's example inputs, to edit into your own; `rigg inputs` shows what they describe and whether each method has what it needs; `rigg generate` runs the methods and fills the slots with what they give:

```
Ran barrowman, drag, components and motor on the inputs of my_rocket/vehicle.jsonc.
Wrote the variables cna_barrowman, xcp_barrowman, ...
Filled the slot cna with cna_barrowman at setup.variables.cna.
...
```

A slot that holds a table of your own is left as it is, and `rigg generate` says how to fill it anyway (`--slots`). `--method` runs only the methods named. After the inputs change, `rigg check` says which methods' tables are out of date, and `rigg generate` makes them again.

## Importing a sounding

A balloon goes where the wind takes it, and a rocket's flight through a wind changes too. A **sounding** is the wind and the air over the height at one place: from a radiosonde, or a forecast at the launch site. `rigg import` puts one into a scenario, when the file it is given is a scenario:

```
rigg import my_balloon/scenarios/flight.jsonc oslo_12z.csv
```

```
Imported the sounding oslo_12z: the wind and the air at 92 heights, from 205 m to 31510 m.
  read: height from "HGHT", pressure from "PRES", temperature from "TEMP", speed from "SKNT", direction from "DRCT"
  converted: the pressure from hPa to Pa
  converted: the temperature from degC to K
  converted: the wind's speed from kt to m/s
Set the scenario's variables wind_north, wind_east, sounding_pressure and sounding_temperature, tables of the altitude.
Wrote the tables data/oslo_12z_wind_north.csv, data/oslo_12z_wind_east.csv, data/oslo_12z_pressure.csv and data/oslo_12z_temperature.csv beside it.
Changed the scenario: the atmosphere, us1976 before, is Flukt's custom atmosphere now, of the sounding's air.
Note: Above the sounding's top at 31510 m, the wind stays as it is there, and below its bottom at 205 m as it is there.
Note: Above 31510 m, the air is the US Standard Atmosphere 1976, 2.3 K colder at first, as the sounding is, the difference fading out over 10 km.
```

The sounding is a CSV file with a line of headings, a column of heights, and in any order the wind's speed and direction (where it blows from, clockwise from north) or its north and east parts, and if it has them, the air's pressure and temperature. The lines may come in any order of height; a cell that is empty or not a number is missing. Rigg finds the columns by their headings, in any case:

| Quantity | Headings | Unit if not given |
|---|---|---|
| `height` | `height`, `altitude`, `alt`, `hght`, `z`, `geopotential_height`, `gph` | m |
| `pressure` | `pressure`, `pres`, `press`, `p` | Pa |
| `temperature` | `temperature`, `temp`, `tmp`, `t` | K |
| `speed` | `speed`, `wind_speed`, `wspd`, `sknt`, `ws` | m/s (knots for `sknt`) |
| `direction` | `direction`, `wind_direction`, `drct`, `wdir`, `wd` | degrees |
| `north`, `east` | `north`, `wind_north`, `v`; `east`, `wind_east`, `u` | m/s |

A heading may give its unit: `pressure (hPa)`, `pressure [hPa]` or `pressure_hPa`. A second line of units under the headings, as the University of Wyoming's soundings have, gives them too. Rigg knows the units soundings write, such as `C`, `knot` and `mb`, besides Flukt's own.

| Option | Meaning |
|---|---|
| `--column <quantity>=<name>,...` | The columns of the quantities whose headings Rigg does not know: `--column height=Z,speed=FF` |
| `--unit <quantity>=<unit>,...` | The units of the quantities, as Flukt writes units: `--unit height=ft,pressure=hPa,temperature=degC,speed=kt` |
| `--geopotential` | The heights are geopotential, as many soundings' are; Rigg converts them to geometric altitudes |
| `--id <id>` | The start of the tables' files' names; from the sounding file's name if not given |
| `--inline`, `--file` | Put the tables in the scenario, or in files; by default, tables of up to ten points go in the scenario |
| `--overwrite` | Replace the tables' files if they are there with other tables. The same tables again, as when one sounding goes into two scenarios side by side, need no `--overwrite` |

What Rigg writes:

- **The wind** as the scenario's variables `wind_north` and `wind_east`, tables of `geo.altitude`. The scenario's wind becomes Flukt's `ned` wind of them, unless it reads them already: a wind of `"wind_factor * wind_north"`, as a Monte Carlo study has, stays as it is.
- **The air**, if the sounding has its pressure and temperature, as the variables `sounding_pressure` and `sounding_temperature`. The scenario's atmosphere becomes Flukt's `custom` atmosphere of them, of dry air, unless it reads them already. Above the sounding's top, the air is the US Standard Atmosphere 1976, its temperature shifted to meet the sounding's at the top and the shift fading out over 10 km above it, with the pressure from the hydrostatic equation. The tables go up to 86 km, where the standard's profile of temperature ends.

The wind then changes with height only, not with place or time; `docs/simplifications.md`, "Importing a sounding", says what that and the rest leave out. `tests/astra/README.md` flies a balloon through a sounding put in this way, against ASTRA.

## Importing plates

A satellite's surfaces are Flukt's plates, each with an area, a normal, a position and how it reflects light. `rigg import --plates` puts a CSV file of them into a vehicle file's plates model, in the units and from the origin given:

```
rigg import my_satellite/vehicle.jsonc bus_plates.csv --plates --unit mm --origin 0,0,-300
```

```
Imported 6 plates into the model surfaces, of 1.7 m^2 in all.
  read: area from "area (cm^2)", diffuse from "diffuse", drag_coefficient from "cd", normal_x from "normal_x", ...
  converted: the areas from cm^2 to m^2
  converted: the positions from mm to m
  converted: the positions from the file's origin, at (0, 0, -300) mm from the body's reference point
```

The plates replace those of the model `surfaces`, or of the one `--model` names. `docs/templates.md`, "spacecraft.satellite", gives the columns and the options.

## Checking a file

`rigg check` opens a vehicle file or a scenario and says what Rigg understands of it:

```
my_rocket/vehicle.jsonc: a vehicle file
Flukt: accepts it; the template's scenario launch sets it up
Template: rocket.passive_axisymmetric, version 2 (Passive axisymmetric rocket)
It fits the template.
Slots:
  cna               table cna_tunnel (data/cna_tunnel.csv)
  xcp               table xcp_example (data/xcp.csv)
  ...
  reference_area    a number
```

- **Flukt.** Rigg checks the file with Flukt's library. A scenario is set up as `flukt check` sets it up. A vehicle file is checked with its own check cases; and since a vehicle alone cannot be set up without a world to fly in, Rigg also sets up the template's starting scenarios flying it, which finds what only a full setup finds, such as an expression with a mistake. With `--run`, Rigg runs the scenarios too, or the vehicle file's check cases and the template's scenarios. `--no-flukt` leaves Flukt out.
- **The template.** For a scenario, Rigg follows its `"vehicle"` to the vehicle file and reads the template from the extension there (`docs/templates.md`, "The extension"). It then checks the vehicle against the template's rules and slots, and says what does not fit and why:

  ```
  It does not fit the template:
    setup.models.aerodynamics.cn: the template's layout has "cn_factor * cna * aero.alpha_total" here, not "cna * sin(aero.alpha_total)" (the normal force reads the slot cna)
    setup.variables.cna: the slot cna: the table cna_tunnel is over aero.mach and aero.alpha_total, but the slot is over aero.mach
  ```

  A file that no longer fits is still a Flukt file: Flukt runs it as before, and Rigg changes nothing in it. It only means that the template's forms no longer describe it.
- **Slots.** How each slot is filled: by which table, in which file, and how modes and phases fill it differently. Notes say what Rigg leaves unchecked, such as a slot filled by an expression.
- **Made by rigg generate.** For a design with methods' tables, whether each method's are up to date with the inputs (`docs/methods.md`, "The records"). Tables out of date are a note, not a problem.
- **Warnings.** Whether the design may fly badly, by the template's warnings (below).

**A file without the extension**, written by hand, is not made by Rigg. `rigg check` says which templates it fits, and `rigg adopt` marks it as made from one:

```
rigg adopt vehicle.jsonc --template rocket.passive_axisymmetric
```

`rigg adopt` adds only the extension; the rest of the file stays as it was. It refuses a file that does not fit, and says why.

**A file made with an older version of its template** no longer fits it: `rigg check` says so, says what the newer version changed, and checks the file as it will be once updated. `rigg update` updates it:

```
rigg update my_rocket/vehicle.jsonc
Updated my_rocket/vehicle.jsonc from version 1 to version 2 of its template:
  version 2: The normal force is linear in the angle of attack, not in its sine; and the pitch and yaw rates give a normal force too, ...
  changed setup.models.aerodynamics.cn
  added setup.variables.cnq
  ...
```

It changes only the places the template's updates name (`docs/templates.md`, "Versions"), with a comment above what it adds, and writes nothing if the file was changed by hand where an update needs it: it names the place instead. Files made with Rigg 0.1.0 are at version 1 of `rocket.passive_axisymmetric`.

The exit status is 0 if all is well, 1 if Flukt rejects the file, the vehicle does not fit its template or an error occurs, and 2 for a wrong command.

### Warnings

A design can be a valid Flukt file and fit its template, and still fly badly: a static margin too small to fly straight, a motor too weak to leave the rail fast enough. `rigg check` warns of these, by the template's warnings, and says what each found:

```
Warnings:
  thrust_ends       ok: the thrust ends at zero, at 3.6 s
  mass_flow         ok: the mass falls by 3.1 kg while the motor burns, and not after
  thrust_to_weight  ok: the thrust is 8.69 times the weight over the first 0.5 s
  static_margin     warning: the static margin is 0.82 to 1.3 reference lengths (calibres), the least at 0 s, with the centre of pressure at Mach 0; less than 1, the rocket may not fly straight. ...
  rail_exit_speed   ok: the rocket leaves the rail at 29.2 m/s in the scenario launch, after 0.39 s
```

Warnings never fail a check: the design is still valid, and Flukt flies it as it is. Each is `ok`, `warning`, or `not checked`, saying why: a slot filled by an expression, which Rigg does not evaluate, or the speed leaving the rail without `--run`. They read the setup's tables, not those that modes and phases switch to. `rocket.passive_axisymmetric` has these:

| Warning | What it checks | Limits, by default |
|---|---|---|
| `thrust_ends` | The thrust table ends at zero. If it does not, the motor would not stop beyond the table, and the boost phase, which ends when the thrust is zero, would not end | |
| `mass_flow` | The mass falls only while the motor burns, and never rises. Flukt takes the mass's fall as propellant leaving the nozzle, with its jet damping | |
| `thrust_to_weight` | The mean thrust over the first moments of the flight, against the weight at lift-off | `min` 5, `over` 0.5 s |
| `static_margin` | The centre of pressure's distance behind the centre of mass, in reference lengths: the centre of pressure at the lowest Mach number of its table, against the centre of mass at each time of its table | `min` 1 |
| `rail_exit_speed` | The speed at the end of the phase `phase`, from the flights of `rigg check --run`: the scenario checked, or the template's scenarios flying the vehicle file; the slowest of them | `min` 15 m/s, `phase` `"rail"` |

`aerostat.balloon` has these:

| Warning | What it checks | Limits, by default |
|---|---|---|
| `free_lift` | The free lift is above `min`: with less, the balloon would not rise | `min` 0 kg |
| `ascent_rate` | The mean rate of the ascent, from the start of the phase `phase` to its end, from the flights of `rigg check --run`; the slowest and the fastest of them. Too slow, the balloon may float instead of bursting; too fast, it bursts lower. A flight that ends before the phase does, as one that floats, is a warning too | `min` 3 m/s, `max` 8 m/s, `phase` `"ascent"` |
| `landing_speed` | The speed of the descent when the flight ends on the ground, from the flights of `rigg check --run`; the fastest of them | `max` 6 m/s |

`spacecraft.satellite` has these:

| Warning | What it checks | Limits, by default |
|---|---|---|
| `wheel_axes` | The wheels' axes span the body's three: the determinant of the sum of a a^T over the wheels' unit axes is above `min`. With fewer than three wheels, or axes close to a plane, the control cannot turn the satellite about every axis. `list` is the template's list of wheels | `min` 0.01, `list` `"wheels"` |
| `wheel_speed` | The largest speed of any wheel, as a fraction of its top speed, from the flights of `rigg check --run`. Near its top speed a wheel gives no more torque, and the pointing is lost | `max` 0.8 |
| `detumble_time` | How long the phase `phase` takes, in orbits, from the flights of `rigg check --run`; the longest of them. A flight that ends in the phase is a warning too | `max_orbits` 3, `phase` `"detumble"` |
| `pointing_error` | The largest pointing error in the phases `phases`, from `settle_time` after each begins, from the flights of `rigg check --run` | `max` 1 deg, `settle_time` 600 s, `phases` `"sun nadir inertial"` |

The warnings from the flights read what Rigg notes as Flukt flies each, a step at a time: the largest size of a variable in the phases a warning names, the phases' starts and ends, and the period of the orbit the flight starts on.

The vehicle file's extension changes the limits, or turns warnings off, under `warnings` (`docs/templates.md`, "The extension"):

```jsonc
"extensions": {
  "flukt.rigg": {
    "template": "rocket.passive_axisymmetric", "version": 2,
    "warnings": { "static_margin": { "min": 1.5 }, "rail_exit_speed": { "min": "50 ft/s" }, "thrust_to_weight": false }
  }
}
```

A limit with a unit is a number in the unit of the table above, a value with a unit (`{"value": 50, "unit": "ft/s"}`), or text (`"50 ft/s"`). `"warnings": false` turns them all off. A warning or a limit the template does not have is a problem, with the closest name.

### The report as JSON

`rigg check --json` prints the report as JSON, for scripts and other programs. The same report comes from `rigg::check` in C++.

| Key | Meaning |
|---|---|
| `file` | The file checked |
| `kind` | `"vehicle"` or `"configuration"` |
| `vehicle_file` | The file that holds the vehicle: the same file, or the vehicle file a scenario flies |
| `flukt` | Flukt's check: `passed`; `where` and `message` if it failed; for a vehicle file, its `checks` (as `flukt check` reports them) and the template's `scenarios`, each with `name`, `passed`, and `where` and `message` if it failed; with `--run`, `ran`, `end_time`, `end`, the reason the run ended, `end_state`, the flight's `time`, `speed`, `altitude`, `height_above_terrain` and `vertical_speed` (up) at its end, `phases`: for each phase the warnings read, its `start` and `end`, each with the `time`, `speed`, `altitude` and `vertical_speed`; `maxima`: for each variable the warnings read, its largest size, with the `value`, `time` and `phase`; and `orbit`, the `semi_major_axis` and `period` of the orbit the flight starts on |
| `template` | `name`, `version` (the file's), `title` and `latest_version`; null for a file without the extension |
| `fits` | Whether the vehicle fits its template; only for a file with the extension |
| `fitting_templates` | For a file without the extension: the templates it fits |
| `problems`, `notes` | Each with `at` (a JSON pointer), `where` (the place as Flukt names places) and `message` |
| `slots` | How each slot is filled: `slot`, `at`, `where`, `kind` (`table`, `inline_table`, `number`, `expression`, `other`, `missing` or `removed`), and `context` (a mode or a phase), `table` and `file` where they apply |
| `generated` | For each method that has written tables: `method`, `state` (`docs/methods.md`, "The records") and `details` |
| `warnings` | For each warning: `warning`, `title`, `state` (`"ok"`, `"warning"` or `"not checked"`), `message`, and `value`, what it found, in the units of its limits; only for a file at the template's version, and not when the extension turns them off |
| `passed` | Whether Flukt accepts the files and there are no problems |

## Templates of your own

Templates are data, so you can write your own (`docs/templates.md`). Put each in a folder with its name, in a folder of templates, and name that folder:

```
rigg templates --templates my_templates
rigg new my_balloon --template aerostat.weather_balloon --templates my_templates
```

The environment variable `RIGG_TEMPLATES` names such folders for every command, separated by `;` on Windows and `:` elsewhere. Your templates use the same rule kinds and slots as the built-in ones; a template may not have the name of another.

## How Rigg edits files

Flukt's files are JSON with comments, and people edit them by hand. Rigg therefore never reads a file and writes it out again: it changes the text in place, only where it means to change something. Everything else stays as it was: comments, the order of the keys, the layout, the line endings (`\n` or `\r\n`) and a byte order mark. After each change Rigg parses the text again and checks that the value is the one it meant to write; if not, it changes nothing and reports an internal error.

New text follows the file: its indentation, and one line for a value that fits in 110 characters. A member Rigg adds may have a comment above it, such as where an imported table came from. When Rigg removes a member, a comment after it on its last line goes with it, and comments on the lines above it stay, except those `rigg add` wrote, which `rigg remove` takes with what it removes. Rigg is strict where Flukt is: a comma after the last member is an error, as is a key given twice in one object, since an edit could not know which of the two is meant.

## Limits

- `rigg import` reads tables from CSV files, of any number of inputs; it writes tables of three or more inputs as JSON files, but does not read them. Motor files (.eng) are read by the method `motor` (`docs/methods.md`).
- The methods hold below Mach 0.8, for slender rockets at small angles of attack (`docs/simplifications.md`).
- Rigg checks the setup, modes and phases of a vehicle file. Changes a scenario makes to the vehicle's settings in its own setup or phases are left to Flukt.
- The template's starting scenarios are set up from the vehicle file's folder when Rigg checks a vehicle file; a starting scenario that reads files of its own beside it would not find them there. The built-in ones read none.
- Group files are not handled yet.
- Moving a design to another template comes later (`docs/design.md`, sections 2 and 5).
