# Templates

A template describes one kind of vehicle at one level of detail: a fin-stabilised rocket, a propeller aircraft. It says what the user fills in, the **slots**, and how Flukt's models read them, and it comes with starting files: a vehicle file, scenarios and tables, all ordinary Flukt files. `rigg new` copies them into a folder of the user's; from then on the Flukt files are all there is.

Templates are data. Rigg has its templates built in (`templates/` in this repository), and reads templates of your own from folders you name (`--templates <folder>`, or the environment variable `RIGG_TEMPLATES`). This page describes the format, the extension Rigg writes into vehicle files, and the built-in templates: `rocket.passive_axisymmetric` and `aircraft.tables`.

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
| `vehicle` | Required: the starting vehicle file, in the template's folder |
| `scenarios` | The starting scenarios by name: each with its `file` and a `description` |
| `slots` | Required: what the user fills in (below), in the order front ends show them |
| `factors` | What the terms of sums may multiply their tables by, by name (below, "Sums of terms") |
| `unbounded_inputs` | Inputs whose tables hold their last value beyond their range by design, such as the height in a table of ground effect: Rigg does not narrow the envelope to them (below, "Importing tables") |
| `rules` | What a vehicle file must meet to fit the template (below) |
| `updates` | How `rigg update` brings files made with older versions up to this one (below, "Versions") |
| `methods` | The methods that can compute slots from the inputs, by name (below, "Methods") |
| `warnings` | The warnings `rigg check` gives, by name, each `true` for Rigg's limits or an object of the template's: `{"static_margin": {"min": 1.0}}` (`docs/user_guide.md`, "Warnings"). The names are those of Rigg's built-in warnings, which read slots of fixed names: `thrust`, `mass`, `xcp`, `xcg`, `reference_length`. A template without those slots cannot have them |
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

Each term's table may be over any of the slot's `inputs_from`, in any order; a term may also be a number, or a variable that holds one. `"0"` is a sum of no terms. The factors are the template's:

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

An aircraft described by tables, as JSBSim describes one and as NASA's F-16 is published: aerodynamic coefficients built up from tables of the angle of attack, the sideslip, the Mach number, the height above the ground and the controls, with damping by the body's rates; a jet engine whose thrust and fuel flow are tables of the Mach number, the altitude and the throttle; the empty aircraft's mass properties, and the fuel the engine uses up. It starts in flight: the layout has no landing gear and no control system (`docs/design.md`, section 17). Propellers belong to `aircraft.propeller`, a template to come.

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
| `thrust` | N | any of Mach number, altitude, engine throttle | Thrust of the engines together, along the body x axis |
| `fuel_flow` | kg/s | the same | Fuel the engines use |
| `engine_time_constant` | s | | Time constant of the engine's lag behind the throttle; zero for none |
| `thrust_station`, `thrust_waterline` | m | | The point the thrust acts through |
| `empty_mass` | kg | | Mass of the aircraft without its fuel |
| `empty_cg_station`, `empty_cg_waterline` | m | | The empty aircraft's centre of mass |
| `empty_ixx`, `empty_iyy`, `empty_izz` | kg m^2 | | The empty aircraft's moments of inertia about its centre of mass |
| `empty_ixz` | kg m^2 | | The empty aircraft's product of inertia, the integral of x z dm in the body axes (x forward, z down), usually positive. The inertia tensor holds it negated |
| `fuel_mass` | kg | | The fuel at the start |
| `fuel_station`, `fuel_waterline` | m | | The fuel's centre of mass |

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
