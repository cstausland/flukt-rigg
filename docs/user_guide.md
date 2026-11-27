# Using Rigg

Rigg sets up Flukt simulations from templates. You pick a template, Rigg writes its starting files, and you fill in what the template asks for, usually with tables you already have. The result is ordinary Flukt files, which Flukt runs without Rigg. Rigg can open them again later and say whether they still fit their template, even after you have edited them by hand.

`docs/templates.md` describes the templates, `docs/building.md` how to build Rigg, and `docs/design.md` why it is made this way.

## A new design

```
rigg templates
rigg template rocket.passive_axisymmetric
rigg new my_rocket --template rocket.passive_axisymmetric --name "My rocket"
```

`rigg templates` lists the templates, and `rigg template <name>` shows what one asks for: its slots, with their units and what their tables are over, and its starting scenarios. `rigg new` writes the template's starting files into a folder: a vehicle file, the scenarios that fly it and the tables it names. It will not replace files that are there already, unless you give `--overwrite`.

The starting files work as they are, with made-up tables. Fill the slots with your own: add your tables to the vehicle file's `variables`, each under an ID, and point the slots at them:

```jsonc
"variables": {
  "cna": "cna_tunnel",
  "cna_tunnel": { "table": "data/cna_tunnel.csv", "inputs": ["aero.mach"], "out_of_range": "clamp" },
  ...
}
```

A slot can also hold a number, or switch to another table in a phase (`docs/templates.md`, "Slots"). Then check the design and fly it with Flukt:

```
rigg check my_rocket/vehicle.jsonc
flukt run my_rocket/scenarios/launch.jsonc
```

## Checking a file

`rigg check` opens a vehicle file or a scenario and says what Rigg understands of it:

```
my_rocket/vehicle.jsonc: a vehicle file
Flukt: accepts it; the template's scenario launch sets it up
Template: rocket.passive_axisymmetric, version 1 (Passive axisymmetric rocket)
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
    setup.models.aerodynamics.cn: the template's layout has "cn_factor * cna * sin(aero.alpha_total)" here, not "cna * aero.alpha_total" (the normal force reads the slot cna)
    setup.variables.cna: the slot cna: the table cna_tunnel is over aero.mach and aero.alpha_total, but the slot is over aero.mach
  ```

  A file that no longer fits is still a Flukt file: Flukt runs it as before, and Rigg changes nothing in it. It only means that the template's forms no longer describe it.
- **Slots.** How each slot is filled: by which table, in which file, and how modes and phases fill it differently. Notes say what Rigg leaves unchecked, such as a slot filled by an expression.

**A file without the extension**, written by hand, is not made by Rigg. `rigg check` says which templates it fits, and `rigg adopt` marks it as made from one:

```
rigg adopt vehicle.jsonc --template rocket.passive_axisymmetric
```

`rigg adopt` adds only the extension; the rest of the file stays as it was. It refuses a file that does not fit, and says why.

The exit status is 0 if all is well, 1 if Flukt rejects the file, the vehicle does not fit its template or an error occurs, and 2 for a wrong command.

### The report as JSON

`rigg check --json` prints the report as JSON, for scripts and other programs. The same report comes from `rigg::check` in C++.

| Key | Meaning |
|---|---|
| `file` | The file checked |
| `kind` | `"vehicle"` or `"configuration"` |
| `vehicle_file` | The file that holds the vehicle: the same file, or the vehicle file a scenario flies |
| `flukt` | Flukt's check: `passed`; `where` and `message` if it failed; for a vehicle file, its `checks` (as `flukt check` reports them) and the template's `scenarios`, each with `name`, `passed`, and `where` and `message` if it failed; with `--run`, `ran`, `end_time` and `end`, the reason the run ended |
| `template` | `name`, `version` (the file's), `title` and `latest_version`; null for a file without the extension |
| `fits` | Whether the vehicle fits its template; only for a file with the extension |
| `fitting_templates` | For a file without the extension: the templates it fits |
| `problems`, `notes` | Each with `at` (a JSON pointer), `where` (the place as Flukt names places) and `message` |
| `slots` | How each slot is filled: `slot`, `at`, `where`, `kind` (`table`, `inline_table`, `number`, `expression`, `other`, `missing` or `removed`), and `context` (a mode or a phase), `table` and `file` where they apply |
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

New text follows the file: its indentation, and one line for a short value. When Rigg removes a member, a comment after it on its last line goes with it, and comments on the lines above it stay. Rigg is strict where Flukt is: a comma after the last member is an error, as is a key given twice in one object, since an edit could not know which of the two is meant.

## Limits of part 1

- Rigg checks the setup, modes and phases of a vehicle file. Changes a scenario makes to the vehicle's settings in its own setup or phases are left to Flukt.
- The template's starting scenarios are set up from the vehicle file's folder when Rigg checks a vehicle file; a starting scenario that reads files of its own beside it would not find them there. The built-in ones read none.
- Group files are not handled yet.
- Moving a design to another template, or to a newer version of its template, comes later (`docs/design.md`, sections 2 and 5).
