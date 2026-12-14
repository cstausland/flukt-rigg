# Templates

A template describes one kind of vehicle at one level of detail: a fin-stabilised rocket, a propeller aircraft. It says what the user fills in, the **slots**, and how Flukt's models read them, and it comes with starting files: a vehicle file, scenarios and tables, all ordinary Flukt files. `rigg new` copies them into a folder of the user's; from then on the Flukt files are all there is.

Templates are data. Rigg has its templates built in (`templates/` in this repository), and reads templates of your own from folders you name (`--templates <folder>`, or the environment variable `RIGG_TEMPLATES`). This page describes the format, the extension Rigg writes into vehicle files, and the built-in templates: `rocket.passive_axisymmetric`, `aircraft.tables`, `aircraft.propeller`, `rocket.guided` and `aerostat.balloon`.

## A template's folder

A template is a folder with the template's name. It holds `template.jsonc` and the starting files:

```
rocket.passive_axisymmetric/
  template.jsonc          what the template is: its slots and its rules
  vehicle.jsonc           the starting vehicle file
  scenarios/launch.jsonc  a starting scenario, which flies ../vehicle.jsonc
  data/cna.csv ...        the tables the starting vehicle file names
```

Every file except `template.jsonc` is a starting file: `rigg new` writes each into the new folder at the same place. The starting files must work as they are: the starting vehicle file must fit the template, and every starting scenario must pass `flukt check` and run. Rigg's tests check this for each built-in template.

A folder beside the templates that has no `template.jsonc` is not a template. It may hold files that templates share, as `templates/shared/` holds the airframe that `aircraft.tables` and `aircraft.propeller` both include (below, "Includes").

## template.jsonc

```jsonc
{
  "format_version": 1,
  "kind": "rigg.template",
  "name": "rocket.passive_axisymmetric",
  "version": 2,
  "title": "Passive axisymmetric rocket",
  "description": "A fin-stabilised rocket without guidance ...",

  "vehicle": "vehicle.jsonc",
  "scenarios": {
    "launch": { "file": "scenarios/launch.jsonc", "description": "Launch from a rail at a site, ..." }
  },

  "slots": {
    "cna": { "title": "Normal force coefficient slope", "unit": "1/rad", "inputs": ["aero.mach"],
             "description": "Slope of the normal force coefficient of the whole rocket, per radian" },
    "reference_area": { "title": "Reference area", "unit": "m^2", "at": "/setup/vehicle/reference_area" }
  },

  "rules": [
    { "at": "/setup/models/aerodynamics/type", "equals": "axisymmetric" },
    { "at": "/setup/models/aerodynamics/cn", "equals": "cn_factor * cna * aero.alpha_total",
      "why": "the normal force reads the slot cna" }
  ],

  "updates": [
    { "to": 2, "description": "The normal force is linear in the angle of attack ...",
      "edits": [ { "at": "/setup/models/aerodynamics/cn", "replace": "cn_factor * cna * sin(aero.alpha_total)",
                   "with": "cn_factor * cna * aero.alpha_total" } ] }
  ],

  "methods": {
    "barrowman": { "title": "Barrowman's method", "description": "The normal force, ...",
                   "fills": { "cna": "cna", "xcp": "xcp", "cmq": "cmq", "clp": "clp", "cld": "cld" },
                   "parameters": { "fin_cant": "cant" } },
    "drag": { "title": "Drag build-up", "description": "The drag at zero angle of attack, ...",
              "fills": { "cd": "cd_power_on" }, "phases": { "coast": { "cd": "cd_power_off" } } }
  },
  "example_inputs": { "inputs": { "body": [ ... ], "motor": { "file": "motors/example.eng", ... } },
                      "files": ["motors/example.eng"] }
}
```

| Key | Meaning |
|---|---|
| `format_version`, `kind` | Required: `1` and `"rigg.template"` |
| `name` | Required: the kind of vehicle and the level of detail, in lower case and joined by dots: `rocket.passive_axisymmetric`. The folder has the same name |
| `version` | Required: the template's version, a whole number from 1. Raise it when a change means older vehicle files no longer fit, and add an update (below) |
| `title`, `description` | The template's name for people, required; and what it covers |
| `include` | The files it shares with other templates, from its folder: `["../shared/aircraft_airframe.jsonc"]` (below, "Includes") |
| `vehicle` | Required: the starting vehicle file, in the template's folder |
| `scenarios` | The starting scenarios by name: each with its `file` and a `description` |
| `slots` | Required, here or in a file it includes: what the user fills in (below), in the order front ends show them |
| `factors` | What the terms of sums may multiply their tables by, by name (below, "Sums of terms") |
| `term_inputs` | What the terms of its sums may be over, for each sum that does not give its own `inputs_from` (below, "Sums of terms") |
| `lists` | Parts of the vehicle that come in numbers the user chooses, such as contact points, by name (below, "Lists") |
| `unbounded_inputs` | Inputs whose tables hold their last value beyond their range by design, such as the height in a table of ground effect: Rigg does not narrow the envelope to them (below, "Importing tables") |
| `rules` | What a vehicle file must meet to fit the template (below) |
| `updates` | How `rigg update` brings files made with older versions up to this one (below, "Versions") |
| `methods` | The methods that can compute slots from the inputs, by name (below, "Methods") |
| `warnings` | The warnings `rigg check` gives, by name, each `true` for Rigg's limits or an object of the template's: `{"static_margin": {"min": 1.0}}` (`docs/user_guide.md`, "Warnings"). The names are those of Rigg's built-in warnings, which read slots of fixed names: `thrust`, `mass`, `xcp`, `xcg`, `reference_length`, `free_lift`. A template without those slots cannot have them. `wheel_axes` and `wheel_speed` read the members of the list their `list` names, `wheels` by default, and their slots `axis_x`, `axis_y`, `axis_z` and `max_speed`; the list must be one of the template's |
| `example_inputs` | The inputs `rigg inputs --example` writes: `inputs`, as they go into the extension, and `files`, the files they name, in the template's folder, which are copied beside the vehicle file (and which `rigg new` does not write) |

As in Flukt, a key Rigg does not know is an error, with the closest key it does know.

### Slots

A slot is a quantity the user fills in, usually with a table they already have: from wind-tunnel tests, CFD, another tool or earlier work.

| Key | Meaning |
|---|---|
| `title` | Required: the slot's name for people |
| `description` | What it is, and its convention: where it is measured from, what it is per |
| `unit` | Its unit, as Flukt writes units (`1/rad`, `m`, `kg m^2`); `1` for a pure number, the default |
| `inputs` | The variables its table is over, in order: `["aero.mach"]`, `["time"]`. Without it, the slot takes a single value |
| `inputs_from` | Instead of `inputs`: the variables its table may be over, any of them, in any order: `["aero.mach", "geo.altitude", "engine_throttle"]` |
| `terms` | For a sum of terms (below): `"force"` or `"moment"`, the kind of coefficient it adds up. Its unit is `1` and it gives `inputs_from` |
| `length` | For a sum of moment terms: the slot that holds its reference length, such as `reference_span` |
| `at` | Where it is in the vehicle file, as a JSON pointer. The default is the variable of the slot's name, `/setup/variables/<name>` |
| `required` | Whether the vehicle must fill it; `true` by default |
| `kind` | What kind of quantity it is, which says how `rigg import` converts a table given in another convention (below): `quantity` (the default), `force_coefficient`, `moment_coefficient`, `damping_coefficient`, `rate_force_coefficient` or `position` |
| `default` | The variable the starting file fills the slot with, when that is an expression of the template's own, such as an estimate from other slots. Rigg notes other expressions as unchecked, but not this one |

Most slots are variables. The template's layout reads the variable, and the variable names the table that fills it:

```jsonc
"variables": {
  "cna": "cna_tunnel",                                        // the slot names its table
  "cna_tunnel": { "table": "data/cna_tunnel.csv", "inputs": ["aero.mach"], "out_of_range": "clamp" }
}
```

A slot can be filled in four ways, and `rigg check` shows which:

| Filled with | Example | Rigg checks |
|---|---|---|
| A table, by its ID | `"cna": "cna_tunnel"`, with `cna_tunnel` a table among the variables | that the table is over the slot's inputs |
| A table in place | `"cna": { "table": "data/cna.csv", "inputs": ["aero.mach"] }` | the same |
| A number | `"cmq": -150`, or `{"value": 0.35, "unit": "m"}` | nothing more: a constant fits any slot |
| An expression, or a variable that holds one | `"cld": "2.5 * cld_tunnel"` | nothing: it says so in a note, unless it is the slot's `default` |

A slot without inputs takes a single value; a table there is an error.

### Sums of terms

An aircraft's coefficients are built up from many tables, as JSBSim builds them: the lift of the clean wing over the angle of attack and the Mach number, the flaps' increment, the elevator's derivative, the damping by the pitch rate, the ground effect. A slot with `terms` is such a sum: a variable whose value adds up terms, each a table, or a table times one of the template's **factors**:

```jsonc
"c_lift": "lift_basic + lift_flaps + elevator * lift_elevator + q_hat * lift_q + alpha_dot_hat * lift_alpha_dot"
```

Each term's table may be over any of the slot's `inputs_from`, in any order; a term may also be a number, or a variable that holds one. `"0"` is a sum of no terms. A template whose sums are all over the same inputs gives them once, as `term_inputs`, and a sum without `inputs_from` takes those. So `aircraft.tables` and `aircraft.propeller` share their sums, and each has its own inputs for them. The factors are the template's:

| Key | Meaning |
|---|---|
| `title` | Required: the factor's name for people, with its convention: `"Elevator, positive trailing edge down"` |
| `unit` | Its unit: `rad` for an angle or a control, `1` (the default) for a pure number. A term's table is per this unit |
| `rate_length` | For a rate made non-dimensional by a length over twice the airspeed, such as q c / (2 V): the slot that holds the length. The unit is `1` |

`rigg check` shows each term and checks it as it checks a slot's table. A term it cannot read, such as one with brackets, a subtraction, or a product of two tables, it notes as unchecked, as it notes a term whose variable is an expression; Flukt flies them all the same. `rigg import --factor` converts a table for a term (below) and `--fill` adds the term to the sum, or replaces the term of the same table; `rigg fill` fills a sum only with terms it can read.

**Modes and phases.** A slot under `/setup` may be filled differently in a mode or a phase, at the same place under theirs: `"variables": {"cd": "cd_power_off"}` in a coasting phase switches the drag to another table. Rigg checks each of these as it checks the setup, and the table may be among the variables of the mode or the phase, or of the setup. Removing a slot in a mode or a phase (`null`) is an error, since the layout still reads it.

### Rules

Rules are the layout the slots rely on: which models the vehicle has and how they read the slots. A vehicle file that breaks a rule no longer fits the template, and `rigg check` says which rule and why.

| Rule | The value at `at` |
|---|---|
| `"exists": true` | must be there |
| `"exists": false` | must not be there |
| `"equals": <value>` | must be this value |
| `"one_of": [<values>]` | must be one of these |
| `"type": "number"` | must be of this type: `number`, `string`, `boolean`, `object` or `array` |

Each rule gives `at`, a JSON pointer into the vehicle file, and exactly one condition. `why` says what the rule is for; it is added to the message. A rule under `/setup` also holds in each mode and phase that sets the same place: a phase may leave it alone, but not change it.

A message reads like this:

```
setup.models.aerodynamics.cn: the template's layout has "cn_factor * cna * aero.alpha_total" here, not "cna * sin(aero.alpha_total)" (the normal force reads the slot cna)
```

### Lists

Some parts of a vehicle come in numbers the user chooses: an aircraft's wheels and skids, a launcher's stages, a satellite's reaction wheels. A **list** holds such parts. Each **member** is a Flukt model, or another place in the vehicle file, under a name of the user's, with slots of its own named after it. `rigg add` adds a member with its slots and their starting values, and `rigg remove` takes one out (`docs/user_guide.md`). `aircraft.propeller`'s contact points are a list:

```jsonc
"lists": {
  "contacts": {
    "member": "contact", "title": "Contact points",
    "at": "/setup/models", "where": { "type": "landing_gear" },
    "kind_key": "kind", "default_kind": "wheel",
    "slots": { "stiffness": { "title": "Strut's stiffness", "unit": "N/m" }, ... },
    "rules": [ { "at": "/setup/models/{name}/friction", "equals": "{name}_friction" }, ... ],
    "kinds": {
      "wheel": {
        "title": "A wheel on a strut that rolls, brakes and steers",
        "slots": { "cornering": { "title": "Cornering stiffness", "unit": "1/rad" }, ... },
        "rules": [ ... ],
        "add": { "/setup/models/{name}": { "type": "landing_gear", "stiffness": "{name}_stiffness", ... },
                 "/setup/variables/{name}_stiffness": 50000.0, ... },
        "options": {
          "brake": { "title": "The brake it has", "default": "none",
                     "choices": { "none": { "/setup/models/{name}/brake": 0 },
                                  "left": { "/setup/models/{name}/brake": "brake_left" },
                                  "right": { "/setup/models/{name}/brake": "brake_right" } } }
        }
      },
      "skid": { ... }
    }
  }
}
```

| Key | Meaning |
|---|---|
| `member` | Required: what one member is called, in lower case: `contact`. The commands take it: `rigg add contact nose` |
| `title`, `description` | The list's name for people, required; and what its members are |
| `at` | Required: where the members are, a JSON pointer to an object. Each of its entries that has the values of `where` is a member, named by its key |
| `key` | A member's key at `at`, `{name}` standing for its name once: `{name}` itself by default, or `{name}_engine` for members found by a part of theirs. A launcher's stage `first` is the model `first_engine`, and an entry whose key does not fit is not a member |
| `where` | The values a member has, which tell it from the other entries there: `{"type": "landing_gear"}` |
| `kind_key` | For a list of several kinds: the key in a member that holds its kind, as Flukt's `"kind": "skid"` |
| `default_kind` | The kind of a member without the `kind_key`, and the kind `rigg add` adds without `--kind` |
| `slots`, `rules` | The slots and the rules of every member |
| `kinds` | Required: the kinds of member, by name. Each has a `title`, required; its own `slots` and `rules`; `add`, required, the places adding one writes; its `options`; and its `phases` |
| `sums` | Variables that each member adds a term to, by name (below) |

In a list's slots, rules and places, `{name}` stands for the member's name. A member's slot is named after it: the slot `stiffness` of the member `nose` is `nose_stiffness`, at `/setup/variables/nose_stiffness` unless the slot's `at` says otherwise. A member's name is therefore lower case: letters, digits and `_`, starting with a letter.

**Adding and removing.** `add` gives the places to write, in order, each a JSON pointer and its value: first the member itself, then usually its slots' starting values among the variables. Each option is a choice the user makes when adding one (`--choose brake=left`), with a `title`, its `default` choice, and the places each choice writes, after those of `add`. Adding writes a comment above the member, such as `nose, a wheel on a strut that rolls, brakes and steers (rigg add contact)`, and one above its first place in each other object it writes into, named after the object: `The stage third's slots` among the variables, `The stage third's parts` among the vehicle's parts. Removing takes out the places adding writes and the member's slots, and those comments with them. An object that removing leaves empty, such as the vehicle's rotors once the last wheel is gone, goes with it. Neither writes anything if the vehicle file would then break a rule it kept before.

**Phases.** A kind's `phases` are the phases a member brings to the vehicle's profiles, as a stage brings its ignition, burn, coast and separation:

```jsonc
"phases": {
  "profiles": ["ascent", "ascent_3dof"],
  "before": "orbit",
  "add": [
    { "name": "{name}_ignition", "variables": { "stack_ca": "{name}_ca", ... }, "until": "phase.time >= {name}_ignition_delay" },
    { "name": "{name}_burn", "models": { "{name}_engine": { "active": true } }, "until": [ ... ] },
    ...
  ]
}
```

`profiles` names the profiles that get them; a profile the vehicle file does not have is left alone. `before` is the phase they go before, by name, so that the members' phases come in the order the members were added; without it, or in a profile without that phase, they go at the end. `add` holds the phases, in order, each with a `name` that has `{name}` in it, as Flukt writes them. Adding a member writes its phases into each profile, with a comment above the first, `The stage third's phases`; removing it takes them out.

**Sums.** A list's `sums` are variables that each member adds a term to, such as the angular momentum of a satellite's wheels:

```jsonc
"sums": {
  "wheels_hx": { "title": "The wheels' angular momentum, x", "term": "{name}_inertia * {name}.speed * {name}_ax" },
  ...
}
```

The sum is at `/setup/variables/<name>`, unless its `at` says otherwise. Its `term` has `{name}` in it and no `+` outside brackets. With the wheels `rw1` and `rw2` the sum is `"rw1_inertia * rw1.speed * rw1_ax + rw2_inertia * rw2.speed * rw2_ax"`, and with none it is `0`. `rigg add` and `rigg remove` keep the sums up to date. `rigg check` says so if a sum has other terms than its members', in any order. The layout can then read the sum without knowing how many members there are.

`rigg check` finds the members, gives each its slots and rules, and lists them. A member of a kind the template does not know, or one whose slots would take a name the template has already, is a problem it names.

### Includes

Templates that share a part, as `aircraft.tables` and `aircraft.propeller` share their airframe, keep it in one file that both include, so that the two stay the same:

```jsonc
"include": ["../shared/aircraft_airframe.jsonc"]
```

The path is from the template's folder, to a file in another folder beside it. The file has `"format_version": 1`, `"kind": "rigg.include"` and a `description`, and any of `slots`, `factors`, `unbounded_inputs` and `rules`. These are added to the template's own, and the slots come first, in the order the files are included. A slot or a factor of the same name in two places is an error. A template's version covers the files it includes: a change to a shared file that older vehicle files no longer fit raises the version of each template that includes it.

### Versions

A template's version goes up when its layout changes, so that files made with the older version no longer fit its rules. `updates` says how to bring them up to date: one update for each version from 2, each a list of edits, which `rigg update <vehicle file>` applies in order. `rigg check` on an older file says to run it, and checks the file as it will be once updated.

| Edit | What it does |
|---|---|
| `{"at": <pointer>, "set": <value>, "comment": <text>}` | Adds the value where there is nothing, with the comment above it. A file that has something else there is not updated: the update names the place, so that the user can rename their own |
| `{"at": <pointer>, "replace": <old>, "with": <new>}` | Replaces the old value with the new one. A file that has something else there is not updated, unless the edit is `"optional": true`, as for a description people may have written their own of |

An update changes only the places it names, so the rest of the file, its comments included, stays as it was; and it writes nothing unless the file fits the template afterwards. A template without updates cannot update older files: they are made again, or changed by hand.

### Methods

A template names the methods that can fill its slots; the computations themselves are built into Rigg (`docs/methods.md` describes them and their inputs), so a template chooses among them, and says which of their outputs fill which slot:

| Key | Meaning |
|---|---|
| `title`, `description` | The method's name for people, required; and what it computes, with its limits |
| `fills` | Required: for each slot, the output that fills it. A table output fills a slot of tables; an expression or a number fills any slot |
| `phases` | Other outputs for the slots in phases of that name, in every profile: `{"coast": {"cd": "cd_power_off"}}` |
| `parameters` | Parameters of the vehicle file the method sets, to an output that is a number: `{"fin_cant": "cant"}` sets `/parameters/fin_cant/value` |

The method's name must be one Rigg has built in (`barrowman`, `drag`, `components`, `motor`), and each output one that method gives. A slot is filled by one method at most.

## Importing tables

Users' tables come in many conventions: per degree, on another reference area, with the damping per omega L / V, with positions from the base. `rigg import` converts a table from the convention it was given in to the template's, by the slot's `kind`, and writes it into the vehicle file as an ordinary Flukt table (`docs/user_guide.md` has the command). Each option has the template's convention as its default, so a table already in it is not changed.

| Kind | What converts | Options |
|---|---|---|
| every kind | The values' unit, to the slot's, by Flukt's units: `1/deg` to `1/rad`, `mm` to `m`, `lbf` to `N`, `kg mm^2` to `kg m^2`. The input's unit, to Flukt's SI unit: `ms` to `s` | `--unit`, `--input-unit` |
| `force_coefficient` | The reference area: a coefficient C' on the area S' is C' S' / S on the vehicle's S | `--reference-area` |
| `moment_coefficient` | The reference area and length: C' S' L' / (S L) | `--reference-area`, `--reference-length` |
| `damping_coefficient` | The reference area and the square of the length, C' S' L'^2 / (S L^2), and the normalisation of the rate: a coefficient per omega L / V is twice as large per omega L / (2 V) | `--reference-area`, `--reference-length`, `--per L/V` |
| `rate_force_coefficient` | A force per rate, such as the normal force from the pitch rate: the reference area and the length, C' S' L' / (S L), and the rate's normalisation as for damping | `--reference-area`, `--reference-length`, `--per L/V` |
| `position` | The origin and the direction: a distance x from an origin o metres aft of the vehicle's reference point becomes o + x, or o - x if x counts forward | `--origin`, `--forward` |
| a term of a force sum | The reference area, as a force coefficient; with a rate as its factor, also the rate's length and normalisation, as a rate force coefficient | `--reference-area`, `--reference-span`, `--reference-chord`, `--per L/V` |
| a term of a moment sum | The reference area and the sum's length, as a moment coefficient; with a rate as its factor, also the rate's length, as damping | the same |
| a term with a factor | The values per the factor's unit: a derivative per degree of elevator is converted to per radian with `--unit 1/deg`; and the factor's sign, with `--negate`, for an aileron positive to the left | `--factor`, `--unit`, `--negate` |

**Tables of several inputs.** A table for a slot over several inputs, or for a term, may be over two or more. A CSV file of two inputs is a grid, as Flukt reads one: a corner cell, the second input's points along the first row and the first input's down the first column, and a value at each point; or columns. A grid's corner cell may name its inputs, the rows' and the columns', as `beta\alpha`; `--inputs` names them where it does not. A file of columns has one for each input and one of values, a row for each point of the grid, in any order. Rigg finds the inputs' columns by their names, in full (`aero.alpha`) or by their last part (`alpha`); `--inputs` names the inputs in the order of the axes where the columns do not, and the inputs not found by name are then the first columns, in order. Each input's unit and sign converts on its own: `--input-unit alpha=deg,altitude=ft` and `--negate aileron` (the axis is turned round and its values with it). A table of three or more inputs goes into `data/<id>.json`, Flukt's JSON table with the last input varying fastest.

The vehicle's reference area and length are its own settings (`setup.vehicle.reference_area` and `reference_length`), which must be numbers when a coefficient converts: fill them first. A table of at most ten points goes into the vehicle file, a larger one into `data/<id>.csv` beside it, with a comment saying where it came from and what was converted. Converted values are written to twelve significant digits.

**The envelope.** When a table fills a slot (`rigg import --fill`, or `rigg fill`), Rigg narrows the vehicle's `envelope` for each of the table's inputs to the table's range, where the envelope is wider, so that Flukt warns when a flight leaves the tables (Flukt's `docs/vehicles.md`). Tables of time are left out, since a motor's tables end at burnout on purpose, and so are the template's `unbounded_inputs`, such as the height of a table of ground effect, beyond which the effect is zero. A missing lower limit is added only above zero, since Mach numbers start there. Rigg never widens the envelope: after replacing a table with a wider one, widen it by hand.

## The extension

Rigg keeps what it needs in the vehicle file, in Flukt's place for data of other tools, `"extensions"`, under the name `flukt.rigg`:

```jsonc
"extensions": {
  "flukt.rigg": {
    "template": "rocket.passive_axisymmetric", "version": 2,
    "inputs": { "body": [ ... ], "fins": { ... }, "masses": [ ... ], "motor": { ... } },
    "warnings": { "static_margin": { "min": 1.5 } },
    "generated": { "barrowman": { "by": "rigg 0.2.0", "inputs_sha256": "...", "variables": { ... } } }
  }
}
```

| Key | Meaning |
|---|---|
| `template` | The template's name |
| `version` | The template's version the file was made with |
| `inputs` | The description of the vehicle the template's methods read (`docs/methods.md`, "The inputs"). Optional: a design whose slots are all filled from the user's tables has none |
| `warnings` | Optional: `false` to turn the warnings of `rigg check` off, or for each warning `false`, or an object of the limits to change (`docs/user_guide.md`, "Warnings") |
| `generated` | Written by `rigg generate`: what each method wrote and from which inputs (`docs/methods.md`, "The records"). Not to be edited |

Flukt checks only that the extension is an object, and never reads inside. It is not part of the resolved configuration, so it does not change the SHA-256 of a run; the vehicle file's own SHA-256 does change with it. The tables are ordinary Flukt settings, and which table fills each slot is in those settings, so Flukt flies the design the same whether a method made the tables or the user did.

A scenario names no template: Rigg follows its `"vehicle"` to the vehicle file and finds the template there. A configuration with its vehicle written in it, without a vehicle file, carries the extension itself.

## rocket.passive_axisymmetric

A fin-stabilised rocket without guidance, possibly spun by canted fins, with a solid motor and a parachute. Its aerodynamics are tables of Mach number, with the drag switching to that of the burnt-out motor at burnout; its mass properties and thrust are tables of the time since ignition, and the propellant leaving through the nozzle damps pitch and yaw. `docs/validation.md` checks it against RocketPy.

### Slots

| Slot | Unit | Over | Kind | Convention |
|---|---|---|---|---|
| `cna` | 1/rad | Mach number | force coefficient | Normal force coefficient slope of the whole rocket. The normal force coefficient is `cna alpha_total` |
| `xcp` | m | Mach number | position | Centre of pressure, aft of the nose tip |
| `cmq` | 1 | Mach number | damping coefficient | Pitch and yaw damping moment coefficient per q L / (2 V), L the reference length, as a moment about the centre of mass |
| `cnq` | 1 | Mach number | rate force coefficient | Normal force coefficient per q L / (2 V) about the centre of mass, from the pitch and yaw rates, applied at the centre of mass. The starting file fills it with `cnq_estimate`, `2 cna (xcp - xcg) / L`, which is exact while each part's normal force follows the angle of attack the rotation gives it |
| `clp` | 1 | Mach number | damping coefficient | Roll damping moment coefficient per p L / (2 V) |
| `cld` | 1/rad | Mach number | moment coefficient | Roll moment coefficient per radian of fin cant |
| `cd` | 1 | Mach number | force coefficient | Drag coefficient at zero angle of attack, taken as the axial force coefficient. The coast phases fill it with the burnt-out motor's |
| `mass` | kg | time | | Mass. Its rate of fall is the motor's mass flow |
| `xcg` | m | time | position | Centre of mass, aft of the nose tip |
| `ixx` | kg m^2 | time | | Moment of inertia about the rocket's axis |
| `iyy` | kg m^2 | time | | Moment of inertia about a transverse axis through the centre of mass |
| `thrust` | N | time | | Thrust as measured at sea level, ending at zero, which ends the boost |
| `nozzle_position` | m | | position | The nozzle's exit, aft of the nose tip, for the jet damping |
| `nozzle_exit_area` | m^2 | | | The nozzle's exit area, for the thrust's change with the ambient pressure; zero leaves the change out |
| `reference_area` | m^2 | | | Reference area of the coefficients, usually the body's cross-section |
| `reference_length` | m | | | Reference length of the moment and damping coefficients, usually the diameter |

Time is Flukt's `time`, from the start of the flight, when the motor ignites.

### Layout

The starting vehicle file reads the slots like this (the template's rules):

```jsonc
"vehicle": {
  "reference_area": 0.0177, "reference_length": 0.15,
  "parts": {
    "rocket": { "mass": "mass", "center_of_mass": ["-xcg", 0, 0], "inertia": ["ixx", "iyy", "iyy"] }
  }
},
"models": {
  "motor": {
    "type": "thrust",
    "reference_force": "thrust_factor * thrust",
    "reference_pressure": 101325,
    "exit_area": 0.0012,
    "propellant_flow": "-vehicle.rocket.mass_rate",
    "position": ["-nozzle_position", 0, 0]
  },
  "aerodynamics": {
    "type": "axisymmetric",
    "ca": "ca_factor * cd",
    "cn": "cn_factor * cna * aero.alpha_total",
    "reference_point": ["-xcp", 0, 0],
    "cmq": "cmq", "clp": "clp", "cl": "cld * fin_cant"
  },
  "rate_force": {
    "type": "force", "frame": "body",
    "components": [0, "rate_force_scale * aero.angular_velocity.z", "-rate_force_scale * aero.angular_velocity.y"]
  }
}
```

Flukt's body axes point forward from a reference point, here the nose tip, so the slots' distances aft of the tip are negated. The forces act at the centre of pressure, so there is no pitching moment coefficient about it.

**The rate force.** As the rocket pitches or yaws, its fins meet the air at another angle, which gives the damping moment (`cmq`) and a normal force (`cnq`). The force acts at the centre of mass, its moment being in `cmq`: Flukt's `force` model in the body frame, with `rate_force_scale` = `cn_factor cnq rho V S L / 4` (written from the dynamic pressure, as a vehicle file cannot read the scenario's air, and held below 1 m/s). A pitch rate q gives the force `-rate_force_scale q` along the body's z axis, and a yaw rate r gives `rate_force_scale r` along its y axis. Version 1 of the template had neither the rate force nor the angle in place of its sine; `rigg update` adds them.

**The changing mass.** The whole rocket is one Flukt part whose mass, centre of mass and inertia are the slots. Flukt finds their rates of change from the tables, and the motor's mass flow is the rate at which the mass falls: the propellant always leaves as fast as the mass table says, and Flukt adds the jet damping and the other terms of the changing mass (Flukt's `docs/user_guide.md`, "The changing mass"). The thrust is as measured at sea level (101325 Pa); with a nozzle exit area, it grows as the ambient pressure falls.

**Phases.** Both profiles leave the rail, burn in a boost phase until the thrust is zero (or, should the thrust table never reach zero, until the apogee), and coast with the drag of the burnt-out motor: the coast phase fills `cd` with another table, `"variables": {"cd": "cd_power_off_example"}`, which `rigg fill <vehicle> cd <table> --phase coast` changes. `nominal` comes down under the parachute from the apogee, `parachute_drag_area` its drag area; `ballistic` flies to the ground without it. The starting scenario `launch` flies `nominal` from a rail at a site, in wind, to the ground.

**Parameters and outputs.** `cn_factor`, `ca_factor` and `thrust_factor` have uncertainties, so that a Monte Carlo study can vary the tables (`docs/design.md`, section 4); `fin_cant` is the fins' cant angle, zero by default. The variable `static_margin` is the centre of pressure's distance behind the centre of mass in reference lengths; the starting scenario records it.

The starting tables are made up, from Flukt's example rocket: 25 kg at lift-off, a motor of 6.9 kN s, 2.5 km to the apogee at Mach 0.73, a static margin of 2.7 to 3.2 calibres. Replace them with your own. `docs/simplifications.md` lists what the template leaves out.

## aircraft.tables

An aircraft described by tables, as JSBSim describes one and as NASA's F-16 is published: aerodynamic coefficients built up from tables of the angle of attack, the sideslip, the Mach number, the height above the ground and the controls, with damping by the body's rates; a jet engine whose thrust and fuel flow are tables of the Mach number, the altitude and the throttle; the empty aircraft's mass properties, and the fuel the engine uses up. It starts in flight: the layout has no landing gear and no control system (`docs/design.md`, section 17). Propellers and landing gear belong to `aircraft.propeller`, which has the same airframe: the slots from `c_drag` to `fuel_waterline` below are in `templates/shared/aircraft_airframe.jsonc`, which both include.

### Conventions

As JSBSim's, in SI units:

- **Units:** SI, angles in radians. `rigg import --input-unit alpha=deg` converts an input from degrees, `--unit 1/deg` a derivative.
- **Forces** in the wind axes: drag along the airflow and against it, side force to the right across it, lift up across it in the plane of symmetry. **Moments** about the body axes, at the aerodynamic reference point: rolling (on the span) positive right wing down, pitching (on the chord) nose up, yawing (on the span) nose right.
- **Controls:** elevator positive trailing edge down, aileron positive rolling right, rudder positive trailing edge left, flaps positive down, all in radians; speed brake 0 to 1. A table with a control the other way round, as NASA's F-16's aileron, imports with `--negate`.
- **Rates:** p b / (2 V), q c / (2 V), r b / (2 V), alpha-dot c / (2 V), beta-dot b / (2 V), with b the span, c the chord and V the airspeed: JSBSim's `bi2vel` and `ci2vel`. A table per q c / V imports with `--per L/V`.
- **Positions:** stations (aft) and waterlines (up), in metres, from a datum of the user's choice, which is the vehicle's reference point; the aircraft is symmetric, so they lie in its plane of symmetry.

### Slots

| Slot | Unit | Over | Convention |
|---|---|---|---|
| `c_drag`, `c_side`, `c_lift` | 1 | sums of terms | Drag, side force and lift coefficients, in the wind axes |
| `c_roll`, `c_pitch`, `c_yaw` | 1 | sums of terms | Rolling, pitching and yawing moment coefficients, about the body axes at the aerodynamic reference point; on the span, the chord and the span |
| `reference_area` | m^2 | | Reference area, usually the wing's |
| `reference_span` | m | | Reference length of the rolling and yawing moments, and of the roll and yaw rates: usually the span |
| `reference_chord` | m | | Reference length of the pitching moment and of the pitch rate: usually the mean aerodynamic chord |
| `aero_station`, `aero_waterline` | m | | The aerodynamic reference point, often a quarter of the mean aerodynamic chord |
| `empty_mass` | kg | | Mass of the aircraft without its fuel |
| `empty_cg_station`, `empty_cg_waterline` | m | | The empty aircraft's centre of mass |
| `empty_ixx`, `empty_iyy`, `empty_izz` | kg m^2 | | The empty aircraft's moments of inertia about its centre of mass |
| `empty_ixz` | kg m^2 | | The empty aircraft's product of inertia, the integral of x z dm in the body axes (x forward, z down), usually positive. The inertia tensor holds it negated |
| `fuel_mass` | kg | | The fuel at the start |
| `fuel_station`, `fuel_waterline` | m | | The fuel's centre of mass |
| `thrust` | N | any of Mach number, altitude, engine throttle | Thrust of the engines together, along the body x axis |
| `fuel_flow` | kg/s | the same | Fuel the engines use |
| `engine_time_constant` | s | | Time constant of the engine's lag behind the throttle; zero for none |
| `thrust_station`, `thrust_waterline` | m | | The point the thrust acts through |

The sums' terms may be over the angle of attack `aero.alpha`, the sideslip `aero.beta`, the Mach number `aero.mach`, `height_over_span` (the height above the ground over the span, for ground effect), and the controls `elevator`, `aileron`, `rudder`, `flaps` and `speed_brake`. Their factors are the rates `p_hat`, `q_hat`, `r_hat`, `alpha_dot_hat` and `beta_dot_hat`, the angles `aero.alpha` and `aero.beta`, and the controls.

### Layout

```jsonc
"motion": { "type": "6dof", "variable_mass": false },
"vehicle": {
  "reference_area": 18.0,
  "parts": {
    "empty": { "mass": "empty_mass", "center_of_mass": ["-empty_cg_station", 0, "-empty_cg_waterline"],
               "inertia": ["empty_ixx", 0, "-empty_ixz", 0, "empty_iyy", 0, "-empty_ixz", 0, "empty_izz"] },
    "fuel": { "mass": { "initial": 900.0, "rate": "-engine.mass_flow" },
              "center_of_mass": ["-fuel_station", 0, "-fuel_waterline"] }
  }
},
"models": {
  "aerodynamics": {
    "type": "coefficients", "force_axes": "wind",
    "force_coefficients": ["drag_factor * c_drag", "side_factor * c_side", "lift_factor * c_lift"],
    "moment_coefficients": ["roll_factor * c_roll", "pitch_factor * c_pitch", "yaw_factor * c_yaw"],
    "reference_span": 10.0, "reference_chord": 1.9,
    "reference_point": ["-aero_station", 0, "-aero_waterline"]
  },
  "engine": {
    "type": "thrust",
    "reference_force": "if(vehicle.fuel.mass > 0, thrust_factor * thrust, 0)",
    "propellant_flow": "if(vehicle.fuel.mass > 0, fuel_flow, 0)",
    "position": ["-thrust_station", 0, "-thrust_waterline"]
  }
}
```

The factors are variables of fixed definitions, `"q_hat": "aero.angular_velocity.y * aerodynamics.reference_chord / (2 * max(aero.airspeed, 1))"` and so on, with the rates relative to the air, which turbulence can turn; and `"height_over_span": "geo.height_above_terrain / aerodynamics.reference_span"`.

**Mass.** The empty aircraft and the fuel are two Flukt parts, which Flukt adds up, so the centre of mass and the inertia follow the fuel as the engine uses it. The fuel is a point mass at its centre, as JSBSim's tanks are unless they are given a size. Other parts may be added beside them: stores, a pilot. As in JSBSim, the flight leaves out the terms of the changing mass (`"variable_mass": false`), which for an aircraft are far smaller than its tables' accuracy.

**The engine** follows the throttle with the lag `engine_time_constant`: `engine_lag` integrates towards `throttle`, and `engine_throttle`, the input of the thrust and fuel flow tables, is `engine_lag`, or `throttle` itself with no lag. When the fuel runs out, the thrust and the fuel flow stop.

**The controls.** Each control is its trimmed position plus the pilot's input: `"elevator": "elevator_trim + elevator_input"`, and so for the aileron, the rudder and the throttle. The trims are stored variables a scenario's trim adjusts; the pilot's inputs, and the flaps and the speed brake, are the vehicle's inputs, zero unless a scenario gives them. The controls are not limited, and move at once; a control system, actuators or limits are Flukt models a user may add, which Rigg leaves alone.

**Parameters and outputs.** `drag_factor`, `side_factor`, `lift_factor`, `roll_factor`, `pitch_factor`, `yaw_factor` and `thrust_factor` multiply the coefficients and the thrust, with uncertainties for Monte Carlo studies.

**The starting files** are a made-up jet trainer of 4.5 tonnes, with a wing of 18 m^2, 10 m span and 1.9 m chord, and a single engine of 16 kN, whose tables use every kind of term: tables of one input in place and of two in files, numbers, and tables and numbers times factors. Its scenario `level_flight` trims it to level flight at 3000 m and 150 m/s, with the engine settled at the throttle (the trim adjusts `engine_lag` and zeroes `engine_settling`), and flies it for two minutes. `docs/simplifications.md` lists what the template leaves out.

## aircraft.propeller

A light aircraft with one engine turning a propeller, and landing gear. The airframe is `aircraft.tables`': aerodynamic coefficients built up from tables, the empty aircraft and its fuel, with the landing gear's position and the propeller's slipstream among the terms' inputs and factors. The propeller's thrust and power coefficients are tables of its advance ratio and blade pitch, with a governor for a constant-speed propeller. The engine's power and fuel flow are tables of its speed, the altitude and the throttle. The points that touch the ground are a list: wheels that roll, brake and steer, and skids that slide. It flies in the air and on the ground (`docs/design.md`, section 18). `tests/jsbsim/README.md` checks it against JSBSim, and `tests/light_aircraft/README.md` against Flukt's example light aircraft, from takeoff to landing.

### Conventions

As `aircraft.tables`', with these:

- **Speeds of turning** in rad/s; `rigg import --input-unit engine_speed=rpm` converts an input from rpm.
- **Positions** off the plane of symmetry have a buttline, to the right: the propeller's hub, and the contact points.
- **The propeller's sense:** 1 for a propeller that turns clockwise seen from the cockpit, as JSBSim's `sense`, -1 for one that turns the other way.
- **The blade pitch** is at 0.75 of the radius, in radians, as the tables' input `blade_pitch`. The tables are JSBSim's `C_THRUST` and `C_POWER`, with the pitch in radians rather than degrees.

### Slots

The airframe's slots are `aircraft.tables`' from `c_drag` to `fuel_waterline` (above). Then:

| Slot | Unit | Over | Convention |
|---|---|---|---|
| `engine_power` | W | any of engine speed, altitude, throttle | Power at the engine's shaft, as engine makers' charts give it |
| `fuel_flow` | kg/s | the same | Fuel the engine uses; zero for one that uses none, such as an electric motor |
| `gear_ratio` | 1 | | The engine's speed over the propeller's; 1 for a direct drive |
| `thrust_coefficient` | 1 | any of advance ratio, blade pitch | C_T = T / (rho n^2 D^4), against the advance ratio J = V / (n D) and, for a constant-speed propeller, the blade pitch |
| `power_coefficient` | 1 | the same | C_P = P / (rho n^3 D^5) |
| `propeller_diameter` | m | | The propeller's diameter |
| `propeller_ixx` | kg m^2 | | Moment of inertia of the propeller and the engine's turning parts about the shaft, as JSBSim's `ixx` |
| `propeller_station`, `propeller_buttline`, `propeller_waterline` | m | | The propeller's hub |
| `propeller_sense` | 1 | | 1 or -1, the way it turns |
| `shaft_down`, `shaft_right` | rad | | The shaft's tilt below and to the right of the body x axis, for down-thrust and side-thrust |
| `p_factor` | m/rad | | How far the line of the thrust moves for each radian of the flow's angle to the shaft at the disc, as JSBSim's `p_factor` (in inches there); zero for none |
| `min_pitch`, `max_pitch` | rad | | The blades' lowest and highest pitch; the same for a fixed-pitch propeller |
| `governor_min_speed`, `governor_max_speed` | rad/s | | The propeller's speed the governor holds with the propeller lever at 0 and at 1 |
| `governor_gain` | 1/s | | The blade pitch's rate for each rad/s of the propeller's speed above the governor's: 1/6 for JSBSim's, a degree a second for each rpm |
| `gear_time` | s | | The time the landing gear takes to go up or down |

Each contact point has these slots, named after it (`nose_stiffness`):

| Slot | Unit | Kinds | Convention |
|---|---|---|---|
| `station`, `buttline`, `waterline` | m | both | The point that touches the ground: the bottom of the tyre with the strut fully out |
| `stiffness`, `damping` | N/m, N s/m | both | The strut's spring and its damping as it compresses, as JSBSim's `spring_coeff` and `damping_coeff` |
| `rebound_damping` | N s/m | both | Its damping as it extends, as JSBSim's `damping_coeff_rebound`; the same as in compression by default |
| `friction` | 1 | both | The friction coefficient of sliding: a skid's in every direction, a tyre's across its heading and with the brakes full on |
| `rolling_friction` | 1 | wheel | The wheel's rolling friction coefficient |
| `steering` | 1 | wheel | The wheel's turn for each radian of rudder; zero for a wheel that does not steer |
| `cornering` | 1/rad | wheel | The tyre's side force for each radian of slip angle, over its load; zero for a castering wheel |

The sums' terms may be over `aircraft.tables`' inputs and `gear`, the landing gear's position from 0 up to 1 down. Their factors are `aircraft.tables`', `gear`, and `slipstream`: the dynamic pressure in the propeller's wake over the free stream's, less one.

### The contact points

```
rigg add vehicle.jsonc contact tail_bumper --kind skid
rigg add vehicle.jsonc contact left_main --choose brake=left --choose retracts=yes
rigg remove vehicle.jsonc contact nose
```

A **wheel**, the default kind, is Flukt's `landing_gear`; it rolls, brakes and steers. Its options are its brake, `none` (the default), `left` or `right`, and whether it retracts with the landing gear, `no` (the default) or `yes`. A **skid** is a `landing_gear` of kind `skid`, which slides. A new point's slots start at made-up values, at the datum: fill them. The starting aircraft has a nose wheel `nose`, which steers, main wheels `left_main` and `right_main` with the left and the right brake, and a tail skid `tail_skid`.

### Layout

```jsonc
"vehicle": {
  "parts": { "empty": { ... }, "fuel": { "mass": { "initial": 120.0, "rate": "-fuel_burn" }, ... } },
  "rotors": {
    "propeller": { "axis": ["cos(shaft_down) * cos(shaft_right)", "cos(shaft_down) * sin(shaft_right)", "sin(shaft_down)"],
                   "inertia": 2.4, "diameter": 1.93,
                   "position": ["-propeller_station", "propeller_buttline", "-propeller_waterline"],
                   "speed": "propeller_sense * propeller_speed" }
  }
},
"models": {
  "aerodynamics": { ... as aircraft.tables' ... },
  "propeller": { "type": "propeller", "rotor": "propeller",
                 "thrust_coefficient": "thrust_factor * thrust_coefficient", "power_coefficient": "power_coefficient" },
  "p_factor_moment": { "type": "moment", "frame": "body", "components": [ ... ] },
  "nose": { "type": "landing_gear", "position": ["-nose_station", "nose_buttline", "-nose_waterline"],
            "stiffness": "nose_stiffness", "damping": "nose_damping", "damping_rebound": "nose_rebound_damping",
            "friction": "nose_friction", "rolling_friction": "nose_rolling_friction", "brake": 0,
            "steering": "-nose_steering * rudder", "cornering": "max(nose_cornering, 0.001)" },
  ...
}
```

**The propeller and the engine.** The propeller is Flukt's `propeller` model on a rotor: the propeller and the engine's crank, turning together on the shaft. Its speed is a stored variable, `propeller_speed`, whose rate is the engine's power at the shaft less the propeller's, over the inertia and the speed (held above 1 rad/s). The engine turns at `engine_speed`, the propeller's speed times the gear ratio. It gives `shaft_power`, the slot `engine_power` times the parameter `power_factor`, until the fuel runs out. The model gives the propeller's thrust and the air's torque on it, and the rotor its angular momentum. Together they give the aircraft the engine's torque, the other way, and the propeller's gyroscopic moments.

**The governor**, as JSBSim's: above 200 rpm, it moves the blades at `governor_gain` times the propeller's speed above `speed_demand`, which the propeller lever sets between `governor_min_speed` and `governor_max_speed`. The blades stay between `min_pitch` and `max_pitch`. `blade_pitch` is a stored variable that a trim can adjust. A fixed-pitch propeller has the same lowest and highest pitch, and its blades start there.

**The slipstream and the P-factor**, as JSBSim's propeller has them: the air at the hub, in the shaft's axes, and the induced velocity from momentum theory, `induced_velocity`. The factor `slipstream` is `4 vi (u + vi) / V^2`, with u the speed along the shaft, vi the induced velocity and V the airspeed, held above 1 m/s. The P-factor moves the line of the thrust sideways and up or down by `p_factor` times the flow's angle at the disc. Its moment is the model `p_factor_moment`.

**The landing gear.** Each contact point is a Flukt `landing_gear` model of the point's name. The gear moves to the lever `gear_command` in `gear_time`. A point that retracts has its strut's stiffness and damping times `gear_down`, which is 1 while the gear is down (above 0.99) and next to nothing otherwise: as in JSBSim, such a point touches the ground only while the gear is down. A wheel steers with the rudder, by `-steering * rudder`: the rudder is positive trailing edge left, so a positive rudder turns the wheel left as the rudder turns the aircraft. A castering wheel's cornering stiffness is 0.001, next to none, since Flukt's must be positive. The ground is the scenario's `run.terrain`.

**The controls** are `aircraft.tables`', with the propeller lever `propeller_lever`, from the governor's lowest speed at 0 to its highest at 1, the landing gear's lever `gear_command`, and the brakes `brake_left` and `brake_right`, from 0 off to 1 full: all the vehicle's inputs.

**Parameters and outputs.** The airframe's factors, as `aircraft.tables`', and `thrust_factor` on the propeller's thrust coefficient and `power_factor` on the engine's power, with uncertainties for Monte Carlo studies. The envelope has no limits on the angle of attack and the sideslip, which at rest on the ground take any value.

**The starting files** are a made-up four-seater of 1000 kg empty with 120 kg of fuel, with a wing of 16.2 m^2, 11 m span and 1.49 m chord. A piston engine of 150 kW at 2700 rpm drives a constant-speed propeller of 1.93 m directly. It has a fixed tricycle gear and a tail skid. Its sums use every kind of term, as the trainer's do, with the slipstream's lift, pitching and yawing, and the gear's drag. Its scenario `level_flight` trims it to level flight at 1500 m and 60 m/s, the propeller governed at 2500 rpm, and flies it for two minutes. `takeoff` holds it against the brakes at full throttle for three seconds, lets them go, rotates at 30 m/s and climbs until its wheels are 15 m up, flown by PID controllers in the scenario. `docs/simplifications.md` lists what the template leaves out.

## rocket.guided

A launcher of one or more stages in series, flying from a pad into orbit or on a suborbital path. Each stage has a dry part and its propellant, and an engine on a gimbal whose vacuum thrust is corrected for the air's pressure. The aerodynamics are those of the stack above the stage that burns, as tables of the Mach number and the total angle of attack, and a roll-control system holds the roll. A guidance program rises, pitches over, turns with gravity and flies a pitch program, and cuts the engine off at a target orbit. An autopilot of PID controllers in the body axes steers the gimbals at a set rate. The separations release the spent stages to fall by themselves. The stages are a list: `rigg add stage` and `rigg remove stage` add and take out one. It flies with six degrees of freedom, or with three for performance studies (`docs/design.md`, section 19). `tests/example_launcher/README.md` checks it against Flukt's example launcher, and `tests/jsbsim/README.md` against JSBSim, into orbit through a wind.

### Conventions

- **Units:** SI, angles in radians.
- **Positions** are stations: distances aft of the nose tip, the vehicle's reference point, along the launcher's axis. The launcher is a body of revolution, so its parts lie on the axis.
- **Inertias** are each part's about its own centre of mass: `ixx` about the launcher's axis, `iyy` about a transverse axis, the same in pitch and yaw.
- **The thrust** is the vacuum thrust, and the specific impulse the vacuum's: the air's pressure on the nozzle's exit takes from it, as JSBSim's rocket engines and nozzles have it.
- **The gimbals** are positive turning the nose up and right; the roll-control moment is positive rolling right.
- **The orbit's heights** are above the equator's radius, as Flukt's `orbit.apoapsis_altitude` and `orbit.periapsis_altitude` are.

### Slots

| Slot | Unit | Over | Convention |
|---|---|---|---|
| `payload_station` | m | | The payload's centre of mass; its mass is the parameter `payload_mass` |
| `payload_ixx`, `payload_iyy` | kg m^2 | | The payload's moments of inertia |
| `fairing_mass`, `fairing_station`, `fairing_ixx`, `fairing_iyy` | kg, m, kg m^2 | | The fairing's mass, centre of mass and inertia; a zero mass for a launcher without one |
| `fairing_altitude`, `fairing_pressure` | m, Pa | | The fairing goes once the launcher is above the altitude with the dynamic pressure below the pressure |
| `tower_height` | m | | How far the launcher rises along the tower, held to it |
| `pitchover_start`, `pitchover_rate` | s, rad/s | | When the pitch-over starts, and the rate it turns the commanded direction from the vertical to the kick angle |
| `gravity_turn_start` | s | | When the gravity turn starts |
| `load_relief` | 1 | any of dynamic pressure, Mach number, time | In the gravity turn, from 0 to 1: how much of the velocity the launcher flies along is its velocity through the air rather than over the ground |
| `program_pressure` | Pa | | The pitch program takes over once the dynamic pressure has risen above this and fallen below it again; 0 for never |
| `steering_kp`, `steering_ki`, `steering_kr` | 1, 1/s, s | any of time, dynamic pressure, Mach number | The gimbal's angle per radian of the nose's error, per radian second of it, and per radian a second of the body's rate, against it |
| `roll_kp`, `roll_ki`, `roll_kr` | N m/rad, N m/(rad s), N m s/rad | the same | The roll-control moment per radian of roll, per radian second, and per radian a second of roll rate, against it |
| `roll_moment_max`, `roll_lag` | N m, s | | The largest roll-control moment, and the time constant of its lag behind the command |
| `reference_area`, `reference_length` | m^2, m | | The aerodynamic coefficients' reference area and the damping's reference length, usually the largest cross-section and diameter |

Each stage has these slots, named after it (`first_thrust`):

| Slot | Unit | Over | Convention |
|---|---|---|---|
| `dry_mass`, `dry_station`, `dry_ixx`, `dry_iyy` | kg, m, kg m^2 | | The stage without its propellant, with the interstage below it, which goes with it |
| `propellant_mass` | kg | | The propellant at lift-off |
| `propellant_station`, `propellant_ixx`, `propellant_iyy` | m, kg m^2 | the propellant left | The propellant's centre of mass and inertia, as it is used up |
| `thrust` | N | the burn time | The vacuum thrust: a number for a liquid engine at full thrust, or a table of the stage's burn time for a solid motor's curve or a liquid engine's throttling. The propellant flows at it over the specific impulse |
| `isp` | s | | The vacuum specific impulse |
| `exit_area` | m^2 | | The nozzle's exit area |
| `gimbal_station` | m | | The gimbal point, where the thrust acts |
| `gimbal_max`, `gimbal_rate` | rad, rad/s | | The gimbal's largest angle, in pitch and in yaw, and its largest rate |
| `gimbal_frequency`, `gimbal_damping` | rad/s, 1 | | The natural frequency and damping ratio of the gimbal's actuators, of the second order |
| `ca_burning`, `ca` | 1 | any of Mach number, total angle of attack | The axial force coefficient of the stack the stage is the bottom of, with its engine burning (less base drag) and off |
| `cn` | 1 | the same | The stack's normal force coefficient, in the plane of the total angle of attack |
| `xcp` | m | the same | The stack's centre of pressure |
| `cmq`, `clp` | 1 | Mach number | The stack's pitch and yaw damping per q L / (2 V), and its roll damping per p L / (2 V), L the reference length |
| `ignition_delay` | s | | From the separation of the stage below (for the first, the end of the rise) to the engine's ignition |
| `coast_time` | s | | From the engine's burnout or cut-off to the separation |
| `program` | 1 | | 1 for the pitch program to take over at the stage's ignition, 0 to leave the guidance as it is |
| `fall_drag` | 1 | | The spent stage's drag coefficient as it tumbles, at low speed, on the reference area |

The mission is the vehicle's inputs, which a scenario gives: `launch_azimuth`, the azimuth of the plane of the launch; `kick_angle`, the angle from the vertical the pitch-over turns to; `pitch_program`, the elevation of the launcher's axis above the local horizon, usually a table of the time; and `target_apoapsis` and `target_periapsis`, the orbit at which the engine is cut off. A suborbital path gives a periapsis far below the ground.

### The stages

```
rigg add vehicle.jsonc stage third
rigg remove vehicle.jsonc stage second
```

A stage is found by its engine, the `thrust` model `<name>_engine`. Adding one writes its engine and its gimbal's two actuators, `<name>_gimbal_pitch` and `<name>_gimbal_yaw`, its parts `<name>_dry` and `<name>_propellant`, its slots at made-up values, and its four phases in each profile, before the phase `orbit`: the stages burn in the order they were added. A new stage's slots start at made-up values: fill them. The starting launcher has two stages, `first` and `second`.

### Layout

```jsonc
"vehicle": {
  "reference_area": 1.13, "reference_length": 1.2,
  "parts": {
    "payload": { "mass": "payload_mass", "center_of_mass": ["-payload_station", 0, 0], "inertia": ["payload_ixx", "payload_iyy", "payload_iyy"] },
    "fairing": { "mass": "fairing_mass * fairing_on", ... },
    "first_dry": { "mass": "first_dry_mass", "center_of_mass": ["-first_dry_station", 0, 0], ... },
    "first_propellant": { "mass": { "initial": 10000.0, "rate": "-first_engine.mass_flow" },
                          "center_of_mass": ["-first_propellant_station", 0, 0], ... },
    ...
  }
},
"models": {
  "aerodynamics": { "type": "axisymmetric", "ca": "ca_factor * stack_ca", "cn": "cn_factor * stack_cn",
                    "reference_point": ["-stack_xcp", 0, 0], "cmq": "stack_cmq", "clp": "stack_clp" },
  "roll_control": { "type": "actuator", "command": "roll_command", "time_constant": "roll_lag", "min": "-roll_moment_max", "max": "roll_moment_max" },
  "roll_moment": { "type": "moment", "frame": "body", "components": ["roll_control.position", 0, 0] },
  "first_engine": { "type": "thrust", "reference_force": "thrust_factor * first_thrust", "specific_impulse": "isp_factor * first_isp",
                    "exit_area": "first_exit_area", "reference_pressure": 0,
                    "direction": ["cos(first_gimbal_pitch.position + misalignment_pitch) * cos(first_gimbal_yaw.position + misalignment_yaw)", ...],
                    "position": ["-first_gimbal_station", 0, 0] },
  "first_gimbal_pitch": { "type": "actuator", "order": 2, "command": "gimbal_pitch_command", "natural_frequency": "first_gimbal_frequency", ... },
  ...
},
"controllers": {
  "steer_pitch": { "type": "pid", "rate": 50, "measurement": "pitch_error", "kp": "steering_kp", "ki": "steering_ki",
                   "feedforward": "-steering_kr * state.angular_velocity.y", "output": "gimbal_pitch_command" },
  ...
}
```

**Mass.** Each stage's dry part and propellant, the payload and the fairing are Flukt parts, which Flukt adds up. The propellant's mass falls by its engine's flow, and its centre of mass and inertia are tables of the propellant left, which stay right when an engine is throttled or cut off early. A propellant given as a point mass at a station has a number for its station and zeros for its inertia. With six degrees of freedom Flukt adds the jet damping and the other terms of the changing mass. The fairing's mass and inertia are its slots times `fairing_on`, which the event `fairing_jettison` sets to 0.

**The engines** are Flukt's `thrust` models: the vacuum thrust less the air's pressure on the exit, and a mass flow of the vacuum thrust over the specific impulse. Each burns only in its stage's burn phase; the first stage's burns from the pad. A thrust that is a table of the burn time reads `<name>_burn_time`, a stored variable that runs while the engine's propellant flows. The thrust points along the gimbal's angles plus the parameters `misalignment_pitch` and `misalignment_yaw`, and acts at the gimbal.

**The aerodynamics** are Flukt's `axisymmetric` model on the variables `stack_ca`, `stack_cn`, `stack_xcp`, `stack_cmq` and `stack_clp`, which each stage's phases point at its own slots: the stack it is the bottom of, with the axial force of its engine burning in its burn phase. On the pad they are the first stage's. The phase `orbit` sets them to zero, for the payload alone.

**Steering.** The autopilot's commands, `gimbal_pitch_command` and `gimbal_yaw_command`, move every stage's gimbal through its two actuators, within the gimbal's angle and rate; the gimbals of the stages that do not burn move without effect. `roll_command` is the roll-control system's moment, through a lag, up to `roll_moment_max`.

**The autopilot** is three of Flukt's `pid` controllers, 50 times a second: `steer_pitch` and `steer_yaw` on the nose's error from the commanded direction, and `steer_roll` on the roll from the plane of the launch. The errors are in the body axes, so they hold through the vertical, where Euler angles do not: `pitch_error` is how far the nose is above the commanded direction, `yaw_error` how far it is left of it, and `roll_error` the roll to the right. The body's rates damp the motion, as the controllers' feedforward. The gains are slots, so they may be tables of the time, the dynamic pressure or the Mach number. Navigation is perfect: the autopilot reads the flight's true state. The phase `orbit` switches it off.

**Guidance.** The commanded direction, `command_elevation` above the local horizon and `command_azimuth`, is in turn:

1. **The vertical**, up the tower and on until `pitchover_start`. Up the tower the launcher is held to Flukt's rail.
2. **The pitch-over**: the direction turns at `pitchover_rate` towards `kick_angle` from the vertical, in the plane of the launch.
3. **The gravity turn**, from `gravity_turn_start`: along the launcher's velocity over the ground, moved by `load_relief` towards its velocity through the air. At 1 the launcher flies at no angle of attack and sideslip, which takes the wind's load off it; at low speed a wind would turn it off its course, so the starting file raises the load relief with the dynamic pressure.
4. **The pitch program**, from the ignition of a stage whose `program` is 1, or once the dynamic pressure has risen above `program_pressure` and fallen below it again: the input `pitch_program`, in the plane of the launch.

The events `pitch_over`, `kick` and `gravity_turn` mark the moments in the log.

**The sequence.** Each profile is the tower (`liftoff`), the rise (`rise`), then each stage's four phases, and `orbit`:

- `<name>_ignition`: the stack's aerodynamics become the stage's, for `ignition_delay`;
- `<name>_burn`: the engine burns, until the orbit's apoapsis and periapsis are at their targets or the propellant is gone. At its start the pitch program takes over if the stage's `program` is 1;
- `<name>_coast`: the engine is off, for `coast_time`;
- `<name>_separation`: the stage's parts, engine and gimbals drop, and the stage is released;
- `orbit`: the payload alone, the autopilot off and its commands zero.

**Spent stages.** Each separation releases the stage as Flukt's release, with `spent_stage.jsonc`: a point mass of the stage's dry mass and the propellant left, falling with the drag of a tumbling stage, `fall_drag` times a table of the Mach number (`data/tumbling_drag.csv`). `flukt run` writes the releases' states, from which a run of their own flies them to the ground (Flukt's `docs/vehicles.md`, "Releases").

**Three degrees of freedom.** The profile `ascent_3dof` flies the same vehicle as a point mass whose attitude follows the guidance's commands, without the autopilot. The gimbals stay at zero, so the thrust is along the axis. It is for performance studies and for choosing the pitch program, which need fast runs.

**Parameters and outputs.** `thrust_factor`, `isp_factor`, `ca_factor`, `cn_factor`, `misalignment_pitch` and `misalignment_yaw` have uncertainties for Monte Carlo studies; `payload_mass` is the payload's mass. The outputs are the guidance's commands and errors, the total angle of attack, the dynamic pressure, the orbit's heights and `fairing_on`.

**The starting files** are a made-up launcher of 13.8 t at lift-off with Flukt's example launcher's masses, engines and drag: a first stage of 10 t of propellant and 220 kN at 310 s, a second of 2.4 t and 30 kN at 345 s, a fairing of 60 kg, and a payload of 200 kg. Its inertias, aerodynamics over the angle of attack, gimbals and autopilot are made up. Its scenario `orbit` flies it due east from 28.6 degrees north with six degrees of freedom, through a wind that peaks at 40 m/s at 11 km, into an orbit of 201 by 202 km. `orbit_3dof` flies the same with three degrees of freedom in still air, with a pitch program of its own. Each scenario's kick and pitch program are tuned for its flight, as a launcher's are for the day's winds. `docs/simplifications.md` lists what the template leaves out.

## aerostat.balloon

A sounding balloon: a latex balloon filled with helium or hydrogen that lifts a payload on a line until it bursts, after which the payload comes down on its parachute. The gas follows from the free lift a crew fills to, at the air's temperature and pressure, so the balloon grows as the air thins. Its drag is a table of the Reynolds number, and it carries air with it. The balloon, the line and the payload fly as one body in six degrees of freedom, with no moments (`docs/design.md`, section 20). `tests/weather_balloon/README.md` checks it against Flukt's example weather balloon, and `tests/astra/README.md` against ASTRA, the University of Southampton's flight planner.

### Conventions

- **Units:** SI. The free lift and the masses are in kilograms.
- **The gas** is at the air's temperature and pressure, as ASTRA and Flukt's example have it.
- **The balloon's size** is the diameter of a sphere of the gas's volume, which the burst diameter and the drag's area are of.
- **The air** around the balloon is the vehicle's inputs `air_temperature` and `air_pressure`, which every scenario gives as `"atmosphere.temperature"` and `"atmosphere.pressure"`. A vehicle file reads only what it is given, and the template needs the air's temperature and pressure for the gas.

### Slots

| Slot | Unit | Over | Convention |
|---|---|---|---|
| `gas_constant` | J/(kg K) | | The gas's specific gas constant: helium 2077.1, hydrogen 4124.2, or a mixture's |
| `free_lift` | kg | | The lift at launch beyond the weight of the balloon and its payload: the neck lift less the payload's mass |
| `envelope_mass` | kg | | The empty balloon, as its maker gives it |
| `burst_diameter` | m | | The diameter at which the balloon bursts, as its maker gives it |
| `remains_fraction` | 1 | | The fraction of the envelope that stays on the line after the burst and comes down with the payload |
| `payload_mass` | kg | | Everything below the balloon: the payload, the parachute and the line |
| `payload_drag_area` | m^2 | | The drag area CdS of the payload, the line and the folded parachute |
| `cd` | 1 | Reynolds number | The balloon's drag coefficient, on the area of a sphere of the gas's volume |
| `added_mass_coefficient` | 1 | | The air the balloon carries along each axis, as a fraction of the air it displaces: a half for a sphere |
| `parachute_drag_area` | m^2 | | The open parachute's drag area CdS; zero for none |
| `parachute_fill_time` | s | | The time the parachute takes to fill; zero opens it at once |

A cut-down is the vehicle's inputs `cut_down_time` and `cut_down_altitude`, which a scenario may give: the balloon is let go when the time of flight or the altitude reaches them. Neither happens by default.

### Layout

```jsonc
"variables": {
  "gas_mass": "(lift_factor * free_lift + envelope_mass + payload_mass) / (gas_constant / 287.0530720470647 - 1)",
  "volume": "gas_mass * gas_constant * air_temperature / air_pressure",
  "diameter": "(6 * volume / pi)^(1/3)",
  "air_density": "air_pressure / (287.0530720470647 * air_temperature)",
  "viscosity": "1.458e-6 * air_temperature^1.5 / (air_temperature + 110.4)",
  "reynolds_number": "air_density * aero.airspeed * diameter / viscosity",
  "envelope_left": { "initial": 1.0 }, "gas_left": { "initial": 1.0 }
},
"vehicle": { "mass": "payload_mass + envelope_left * envelope_mass + gas_left * gas_mass", "inertia": [1, 1, 1] },
"models": {
  "lift": { "type": "buoyancy", "volume": "volume" },
  "drag": { "type": "drag_only", "cd": "cd_factor * cd", "reference_area": "pi * diameter^2 / 4" },
  "payload_drag": { "type": "drag_only", "cd": 1, "reference_area": "payload_drag_area" },
  "carried_air": { "type": "added_mass", "mass": ["added_mass_coefficient * lift.displaced_mass", ...] },
  "parachute": { "type": "parachute", "drag_area": "parachute_factor * parachute_drag_area",
                 "fill_time": "parachute_fill_time", "active": false }
}
```

**The gas.** With the gas at the air's temperature and pressure, its buoyancy less its own weight is its mass times (R_gas / R_air - 1) g, whatever the weather. So the free lift gives the gas's mass, and stays the net lift all the way up while the balloon grows. Its volume follows the gas law at each moment.

**Drag.** The balloon's drag is Flukt's `drag_only` model on the area of a sphere of the gas's volume, with the coefficient `cd` over the Reynolds number. Sounding balloons pass through the drag crisis as they climb, where a sphere's coefficient falls steeply. Flukt has no viscosity, so the layout writes it by Sutherland's law as the US Standard Atmosphere 1976 gives it. The payload's drag is a second `drag_only` model of its drag area.

**The air it carries** is Flukt's `added_mass`, along each axis `added_mass_coefficient` times the air the balloon displaces (`lift.displaced_mass`). Flukt's added mass needs six degrees of freedom; with no moments the attitude stays as it starts.

**The sequence.** The profile `flight` is:

- `ascent`: the balloon rises until its diameter reaches `burst_factor * burst_diameter`, or until a cut-down;
- `descent`, after the burst: the gas is gone and `remains_fraction` of the envelope stays on the line. The balloon's lift, drag and carried air stop, and the parachute opens;
- `cut_down`, after a cut-down: the same, with the whole balloon let go.

The descents drop mass through the stored variables `envelope_left` and `gas_left`, which their `at_start` sets.

**Parameters and outputs.** `lift_factor`, `burst_factor`, `cd_factor` and `parachute_factor` have uncertainties for Monte Carlo studies: 3 %, 8 %, 10 % and 10 %. The outputs are the balloon's `volume`, `diameter`, `reynolds_number` and `gas_mass`, and the mass of the air it displaces.

**Warnings.** `rigg check` warns of a free lift too small for the balloon to rise. With `--run` it also warns of a mean rate of ascent outside 3 to 8 m/s, and of a landing faster than 6 m/s (`docs/user_guide.md`, "Warnings").

**The starting files** are a made-up 1000 g balloon of helium lifting a 1.5 kg payload, with a free lift of 0.8 kg. Its drag coefficient falls from 0.45 to 0.25 across the drag crisis (`data/cd.csv`). Its scenario `flight` flies it from 200 m at 61 degrees north through a made-up wind from the west, strongest at 11 km, and from the east above 23 km. It rises at 5.0 m/s to burst at 31.4 km after 104 minutes, and its payload lands at 4.9 m/s after 151 minutes. `landing_area` is a Monte Carlo study of the same flight, 200 runs over the parameters' uncertainties and the wind's strength, which varies by 15 %, for the area where the payload lands. `rigg import` puts a sounding's wind and air into either scenario (`docs/user_guide.md`, "Importing a sounding"). `docs/simplifications.md` lists what the template leaves out.

## spacecraft.satellite

A satellite in orbit around the Earth, whose attitude is the question. It is one rigid body of fixed mass, from a CubeSat to a small satellite of a few hundred kilograms. After the separation, its magnetorquers slow its tumble by the B-dot law on a magnetometer's samples. Its reaction wheels then point it at the Sun, at the Earth or in a fixed direction in space, by feedback on modified Rodrigues parameters, while the torquers unload them. Its surfaces are Flukt's flat plates, which sunlight, the Earth's albedo and infrared and the thin air push on; gravity and the Earth's field turn it too. The wheels are a list: `rigg add wheel` and `rigg remove wheel` add and take out one. It has no propulsion, flexible parts or slosh (`docs/design.md`, section 21). `tests/cubesat/README.md` checks it against Flukt's example CubeSat, and `tests/basilisk/README.md` against Basilisk, from the tumble to pointing at the Earth.

### Conventions

- **Units:** SI, angles in radians.
- **The body axes** are the satellite's own, from its reference point, the centre of the bus in the starting satellite. Positions and directions are in them.
- **The inertia** is about the centre of mass, with the wheels' rotors as if locked, as Flukt takes them. The products of inertia are the integrals of x y dm and so on; the tensor has minus them off its diagonal.
- **The frame:** the scenarios fly in the inertial frame, Flukt's default for orbits. The layout writes the targets' directions in it.
- **The wheels' speeds** are relative to the body. A wheel's motor turns the wheel one way about its axis and the body the other.
- **The local orbit frame** is Flukt's: z at the Earth's centre, y against the orbit's angular momentum, and x completing them, along the velocity on a circular orbit.

### Slots

| Slot | Unit | Convention |
|---|---|---|
| `mass` | kg | The satellite, its wheels included |
| `ixx`, `iyy`, `izz` | kg m^2 | The moments of inertia about the body axes through the centre of mass |
| `ixy`, `ixz`, `iyz` | kg m^2 | The products of inertia |
| `center_of_mass_x`, `center_of_mass_y`, `center_of_mass_z` | m | The centre of mass, from the reference point |
| `torquer_max_dipole` | A m^2 | The largest dipole of each magnetorquer, one along each body axis |
| `residual_dipole_x`, `residual_dipole_y`, `residual_dipole_z` | A m^2 | The magnetic dipole of the electronics |
| `magnetometer_noise` | T/sqrt(Hz) | The magnetometer's white noise density on each axis; each sample averages it over the time between samples |
| `magnetometer_bias` | T | The standard deviation of the magnetometer's bias on each axis, drawn once in each run |
| `magnetometer_resolution` | T | The magnetometer's step; zero for none |
| `bdot_gain` | A m^2 s/T | The B-dot law's dipole per tesla a second of the field's change in body axes, against it |
| `detumbled_rate` | rad/s | The detumbling ends when the satellite turns slower than this, relative to inertial space |
| `pointing_k` | N m | The pointing's torque per unit of the attitude error as modified Rodrigues parameters, against it: about a quarter of the angle, for small angles |
| `pointing_p` | N m s/rad | The pointing's torque per rad/s of the body's rate relative to the target's, against it |
| `pointing_ki` | N m/s | The pointing's torque per second of the integral of the attitude error; zero for none |
| `unload_gain` | 1/s | The rate at which the torquers take out the wheels' momentum across the field |
| `nadir_yaw`, `nadir_pitch`, `nadir_roll` | rad | The attitude at the Earth, turned from the local orbit frame by these 3-2-1 angles |

Each wheel has these slots, named after it (`rw1_inertia`):

| Slot | Unit | Convention |
|---|---|---|
| `axis_x`, `axis_y`, `axis_z` | 1 | The wheel's spin axis in the body axes; the layout makes it a unit vector |
| `inertia` | kg m^2 | The rotor's moment of inertia about its axis |
| `max_torque` | N m | The largest torque of the wheel's motor |
| `max_speed` | rad/s | The speed beyond which the motor can drive the wheel no faster |
| `viscous_friction` | N m s | The bearing's friction torque per rad/s of the wheel's speed |
| `coulomb_friction` | N m | The bearing's friction torque that does not depend on the speed, fading in below 0.1 rad/s |

The pointing is the vehicle's inputs, which a scenario gives: `nadir_time`, the time from which the satellite points at the Earth, and `inertial_time`, the time from which it holds a fixed attitude in space, given by `inertial_yaw`, `inertial_pitch` and `inertial_roll` from the inertial frame. Neither happens by default: after the detumbling the satellite points at the Sun until told otherwise.

### The wheels

```
rigg add vehicle.jsonc wheel rw5
rigg remove vehicle.jsonc wheel rw4
```

A wheel is found by its model, of type `reaction_wheel`. Adding one writes the model, its rotor among the vehicle's `rotors`, its slots at made-up values with its axis along body x, and its axis as a unit vector and its command among the variables. It also adds a term for the wheel to each of the list's sums (above, "Lists"): `wheels_xx` to `wheels_yz`, the sum of a a^T over the wheels' axes, and `wheels_hx` to `wheels_hz`, their angular momentum. Removing it takes all of these out. So the wheels may be three along the axes, four in a pyramid, or any other set that spans the three axes; the warning `wheel_axes` says whether they do. The starting satellite has four wheels in a pyramid, `rw1` to `rw4`.

### The surfaces

Sunlight, the Earth's albedo and infrared, and drag push on the satellite's surfaces, and their moments are the disturbances that the control holds the attitude against. The surfaces are Flukt's `plates` models: each plate has an area, an outward normal, a position and optical properties. These are numbers in the model's list of plates, not variables, so they cannot be slots, and a Monte Carlo study cannot vary them. They are given directly, in two models:

- `surfaces`, the plates fixed to the body: in the starting satellite, a box of six plates;
- `arrays`, the plates that turn about body y by `array_angle` to face the Sun: in the starting satellite, two arrays of 0.5 m^2, each a plate of cells and its back. A satellite without arrays that turn keeps one plate of zero area here.

`rigg import --plates` puts a CSV file of plates into a plates model, `surfaces` or the one `--model` names, replacing its plates:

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

The file has a line of headings and a line for each plate. Rigg finds the columns by their headings, in any case:

| Column | Headings | Needed |
|---|---|---|
| `area` | `area`, `a` | yes |
| `normal_x`, `normal_y`, `normal_z` | `normal_x`, `nx`, `n_x`, and so on | yes |
| `position_x`, `position_y`, `position_z` | `position_x`, `x`, `px`, `pos_x`, and so on | no: without them, the plates' forces act at the reference point |
| `specular`, `diffuse` | `specular`, `specular_fraction`, `rho_s`; `diffuse`, `diffuse_fraction`, `rho_d` | no: Flukt's defaults |
| `drag_coefficient` | `drag_coefficient`, `cd`, `c_d` | no: Flukt's default |

A column headed `name`, `plate`, `label`, `description` or `surface` names the plate, and Rigg reads past it. A heading may give its unit: `area (cm^2)`, `x [mm]`. The specular and diffuse fractions are each from 0 to 1, and together at most 1.

| Option | Meaning |
|---|---|
| `--model <name>` | The plates model the plates go into; `surfaces` if not given |
| `--unit <unit>` | The positions' unit, and the areas' in its square, where the headings give none: `--unit mm` |
| `--origin <x>,<y>,<z>` | Where the file's positions are measured from: that point's position in the body axes, from the reference point, in `--unit` |
| `--json` | Print what was done as JSON |

For a model that turns its plates, such as `arrays`, the normals and positions are those at an angle of zero.

### Layout

```jsonc
"variables": {
  "wheels_xx": "rw1_ax * rw1_ax + rw2_ax * rw2_ax + ...",   // the sums, a term for each wheel
  "wheels_hx": "rw1_inertia * rw1.speed * rw1_ax + ...",
  "wheel_share_x": "if(wheels_det > 1e-9, (... * control_x + ... * control_y + ... * control_z) / wheels_det, 0)",
  "rw1_command": "-(rw1_ax * wheel_share_x + rw1_ay * wheel_share_y + rw1_az * wheel_share_z)",
  "unload_x": "unload_on * unload_gain * (wheels_hy * mag.field.z - wheels_hz * mag.field.y) / field_squared",
  "sigma_x": "error_sign * error_q1 / (1 + error_sign * error_q0)",
  "pointing_error": "4 * atan(sqrt(sigma_x^2 + sigma_y^2 + sigma_z^2))",
  "feedforward_x": "-pointing_p * rate_error_x + state.angular_velocity.y * momentum_z - state.angular_velocity.z * momentum_y + ...",
  "array_angle": "atan2(-sunlight.direction_body.x, -sunlight.direction_body.z)",
  ...
},
"vehicle": {
  "mass": "mass", "center_of_mass": ["center_of_mass_x", "center_of_mass_y", "center_of_mass_z"],
  "inertia": ["inertia_factor * ixx", "-inertia_factor * ixy", ...],
  "rotors": { "rw1": { "axis": ["rw1_axis_x", "rw1_axis_y", "rw1_axis_z"], "inertia": "rw1_inertia", "speed": "rw1.speed" }, ... }
},
"models": {
  "sunlight": { "type": "sunlight" },
  "surfaces": { "type": "plates", "sunlight": "sunlight", "plates": [ ... ] },
  "arrays": { "type": "plates", "sunlight": "sunlight", "axis": [0, 1, 0], "angle": "array_angle", "plates": [ ... ] },
  "gradient": { "type": "gravity_gradient" },
  "torquers": { "type": "magnetic_dipole", "dipole": ["torquer_factor * dipole_x", ...] },
  "residual": { "type": "magnetic_dipole", "dipole": ["residual_factor * residual_dipole_x", ...] },
  "rw1": { "type": "reaction_wheel", "rotor": "rw1", "torque": "rw1_command", "max_torque": "rw1_max_torque", ... },
  ...
},
"controllers": {
  "mag": { "type": "magnetometer", "rate": 2, "field_noise_density": ["magnetometer_noise", ...], ... },
  "point_x": { "type": "pid", "rate": 1, "active": false, "measurement": "sigma_x", "kp": "pointing_k", "ki": "pointing_ki",
               "feedforward": "feedforward_x", "output": "control_x" },
  "torquer_x": { "type": "pid", "rate": 1, "measurement": "mag.field.x", "kd": "bdot_on * bdot_gain", "feedforward": "unload_x",
                 "min": "-torquer_max_dipole", "max": "torquer_max_dipole", "output": "dipole_x" },
  ...
}
```

**Mass.** One rigid body of the slots' mass, centre of mass and inertia, the inertia times `inertia_factor`. The wheels' rotors are Flukt's rotors, whose angular momentum Flukt adds to the body's.

**The wheels** are Flukt's `reaction_wheel` models: each motor's torque is its command, within `max_torque`, and it drives the wheel no faster than `max_speed`, against the bearing's friction. The control asks for a torque on the body, `control_x`, `control_y` and `control_z`, and the wheels share it by the minimum-norm inverse, as Basilisk's `rwMotorTorque` does: each wheel's motor takes minus its axis dotted with (sum of a a^T)^-1 times the torque. The layout writes the inverse with the adjugate of the sum. Wheels that do not span the three axes, whose sum has a determinant of 1e-9 or less, get no torque.

**The magnetorquers** are one `magnetic_dipole` model of the commanded dipole, `dipole_x`, `dipole_y` and `dipole_z`, times `torquer_factor`. The residual dipole of the electronics is a second, times `residual_factor`.

**The flight computer** is Flukt's controllers. The magnetometer `mag` samples twice a second, with the slots' errors; the torquers and the pointing law run once a second. The rates are numbers in the vehicle file: change them there. A controller reads the sensors as they were before the controllers due at that moment ran, so the torquers read the magnetometer's sample of half a second before.

**The detumbling.** Each torquer is a `pid` controller with only a derivative gain, `bdot_gain`, on the magnetometer's field along its axis: `m = -k dB/dt`, the change between the samples it reads, within `torquer_max_dipole`. At its first run it has no change to go on, and gives none. The wheels are idle.

**The pointing.** The attitude error is that from the target's axes to the body's, as modified Rodrigues parameters `sigma_x`, `sigma_y` and `sigma_z`. The layout writes it from the body's attitude matrix and the target's axes, by Shepperd's method, the short way round; `pointing_error` is its angle. The law is the MRP feedback of Schaub and Junkins, which Basilisk's `mrpFeedback` implements:

L = -K sigma - P (w - w_r) + w x (I w + h) + I (dw_r/dt - w x w_r)

Here w is the body's rate, w_r the target's, h the wheels' momentum and I the slots' inertia, without `inertia_factor`, which the control does not know. One `pid` controller per axis gives it: `pointing_k` on sigma, the integral `pointing_ki`, and the rest as the feedforward. The law reads the true attitude and rates, without a star tracker, gyroscopes or a filter, as `rocket.guided` steers by the true state. The targets are:

- **the Sun:** body -z at the Sun, where the arrays' cells face at an angle of zero, and body y as near the inertial frame's z axis, the Earth's north, as it can be. The Sun's direction turns a degree a day, and the law takes the target as still;
- **the Earth:** the local orbit frame, turned by `nadir_yaw`, `nadir_pitch` and `nadir_roll`. Its rate is the orbit's, h / r^2, which changes as -2 (r . v) / r^2 times it on an orbit about a point mass;
- **a fixed attitude** in space, by the inputs `inertial_yaw`, `inertial_pitch` and `inertial_roll`.

**The unloading.** While the wheels point the satellite, the torquers take their momentum out by the cross-product law, `m = k (h x B) / |B|^2`, with `unload_gain` and the magnetometer's field, within `torquer_max_dipole`. It is the torquers' feedforward, with the B-dot law's gain set to zero. The torque it makes is across the field and against the wheels' momentum, and the wheels give it back as they hold the attitude, which slows them.

**The arrays** turn about body y by `array_angle`, so that their cells face the Sun as nearly as that axis allows.

**The sequence.** The profile `mission` is:

- `detumble`: the B-dot law, until the satellite turns slower than `detumbled_rate`;
- `sun`: the pointing at the Sun, with the unloading, until `nadir_time` or `inertial_time`;
- `nadir`: the pointing at the Earth, to the end;
- `inertial`: the fixed attitude, to the end.

**Parameters and outputs.** `inertia_factor` and `torquer_factor` have uncertainties of 5 % for Monte Carlo studies, and `residual_factor` one of 50 %. The control does not know them. The outputs are `body_rate`, `pointing_error`, the attitude error `sigma_x`, `sigma_y` and `sigma_z`, the wheels' momentum `wheels_hx`, `wheels_hy` and `wheels_hz`, and the torquers' dipole `dipole_x`, `dipole_y` and `dipole_z`.

**Warnings.** `rigg check` warns of wheels whose axes do not span the three axes. With `--run` it also warns of a wheel faster than 80 % of its top speed, of a detumbling longer than three orbits, and of a pointing error above 1 degree from 10 minutes after each pointing phase begins (`docs/user_guide.md`, "Warnings").

**The starting files** are a made-up microsatellite of 50 kg in a sun-synchronous orbit at 550 km. It has a bus of 0.5 by 0.5 by 0.6 m, two arrays of 0.5 m^2 that turn about body y, four wheels in a pyramid of 2.5e-4 kg m^2, 0.01 N m and 628 rad/s each, torquers of 5 A m^2, and a magnetometer that samples twice a second. Its scenarios:

- `deployment` flies it from the separation, tumbling at 5 degrees a second, in IGRF's field and NRLMSISE-00's air. It detumbles in 70 minutes, 0.74 orbits. It then points at the Sun to within 0.57 degrees, and from 11500 s at the Earth, over four orbits. Its wheels reach 41 % of their top speed.
- `nadir_day` is a day of pointing at the Earth with every disturbance: the plates with the Earth's albedo and infrared, the gravity gradient, the residual dipole, and the Sun and the Moon on the orbit. The error stays within 0.15 degrees while the torquers unload the wheels.
- `detumble_study` is a Monte Carlo study of how long the detumbling takes: 100 runs over a tumble drawn with a standard deviation of 0.05 rad/s on each axis, and over the parameters' uncertainties. The detumbling takes 66 minutes on average and at most 112.

`docs/simplifications.md` lists what the template leaves out.
