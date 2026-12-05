# Rigg, a setup tool with templates: design

Status: agreed on 27 November 2026, with all the recommendations of section 11. Moved here from the Flukt repository (`docs/design/setup_tool.md`) the same day. Parts 1 to 4 of the plan (section 12) are built; sections 13 to 16 record what was decided while building them. Section 17 proposes part 5, the template `aircraft.tables`, for review.

**Rigg** (a working name, from the Norwegian *rigge*, to rig or set up) makes Flukt easier to use for one kind of vehicle at a time: a small rocket, a propeller aircraft, a balloon, a satellite. The user picks a **template**, fills in what the template asks for (the rocket's aerodynamic tables, its mass and motor, where it launches), and the tool writes ordinary Flukt files: a vehicle file and one or more scenarios. Those files are all there is. Flukt runs them without the tool, and the tool can open them again later, even after someone has edited them by hand.

The tool is not a layer at run time. It only helps set Flukt up; it never adds physics that Flukt cannot see.

## 1. Aims

- **One tool with many templates**, not one tool per kind of vehicle. Rockets, aircraft, balloons and satellites need most of the same machinery: forms, units, plots, checking and running Flukt.
- **The Flukt files are the only saved state.** There is no project file of the tool's own that could disagree with the files it wrote. Everything the tool needs to reopen a design is in the Flukt files (section 3).
- **Flukt never needs the tool.** A file the tool wrote runs in plain Flukt, from the program, Python, C or JavaScript.
- **The tool is a library first.** Its functions do not depend on how it is used: from C++, Python, WebAssembly or a command-line program, and later a desktop GUI and a web app (sections 7 and 8).

## 2. Templates

A **template** describes one kind of vehicle at one level of detail. It holds:

- the Flukt models a vehicle of that kind uses, with their defaults;
- the **slots** the user fills in: the quantities its models read, each with its unit, its inputs and its convention (for a passive rocket: CNA, XCP, CMQ, CLP, CLD and CD over Mach number, the mass, centre of mass and inertia over time, and the thrust). A slot is filled with a table the user gives, which is the usual way, or by a method (section 4);
- optional **methods** that compute slots from other inputs, such as Barrowman's method from the rocket's shape (section 4);
- the **rules** a vehicle file must meet to fit the template, so the tool can tell when a file no longer fits (section 5);
- **starting scenarios**: a launch from a rail with wind, an orbit from elements or a TLE, a takeoff from a runway.

**The word.** "Template", not "profile": vehicle files already have profiles, the phase sequences a scenario picks with `"vehicle": {"profile": "ascent"}`. A second meaning would confuse everyone.

**Names.** A template's name gives the kind of vehicle and the level of detail. A first set:

| Template | What it covers | Main Flukt models |
|---|---|---|
| `rocket.passive_axisymmetric` | A fin-stabilised rocket, possibly spun by canted fins, with a parachute | `axisymmetric`, `thrust`, `parachute` |
| `rocket.guided` | A launcher with guidance, stages and full aerodynamic tables | `axisymmetric` or `coefficients`, `thrust`, `actuator`, controllers, releases |
| `aircraft.propeller` | A light aircraft with a propeller and landing gear | `coefficients`, `propeller`, `landing_gear` |
| `aircraft.tables` | An aircraft described by full tables, as NASA's F-16 | `coefficients`, `thrust`, `landing_gear`, controllers |
| `aerostat.balloon` | A free balloon, possibly with a parachute | `buoyancy`, `added_mass`, `drag_only`, `parachute` |
| `aerostat.airship` | A powered airship | `buoyancy`, `added_mass`, `coefficients`, `propeller` |
| `spacecraft.satellite` | A satellite with attitude control | `plates`, `reaction_wheel`, `magnetic_dipole`, sensors |

**Moving up a level.** A design can move to a more detailed template: a passive rocket becomes a guided one by adding tables and a controller. Moving down loses data, so the tool says first what it would drop.

**Templates are data.** A template is a file the tool reads, not code. Methods are code (section 4).

## 3. Where the tool keeps its data

Flukt rejects keys it does not know, which catches misspelt settings. Data for other tools therefore already has one place of its own: `"extensions"`, at the top level of vehicle files, configurations and group files (Flukt's `docs/design/vehicle_files.md`, section 10). Flukt checks only that each extension is an object named `owner.name` and never reads inside. Names beginning with `flukt.` are reserved for extensions that Flukt documents itself; Rigg belongs to the Flukt project, so it takes one of those names. Flukt needs no new key.

The tool keeps **one extension**, on the **vehicle file**, since a template describes the object, and the vehicle file describes the object while the scenario describes the flight. When the user gives every table directly, the extension is only `{"template": "rocket.passive_axisymmetric", "version": 1}`: the Flukt settings themselves say which table fills each slot. The rest appears only when a method is used:

```jsonc
"extensions": {
  "flukt.rigg": {
    "template": "rocket.passive_axisymmetric",
    "version": 1,

    // Only when a method is used: the inputs it computes from. Flukt does not use these.
    "inputs": {
      "nose": { "shape": "ogive", "length": { "value": 0.35, "unit": "m" } },
      "body": { "diameter": { "value": 0.098, "unit": "m" }, "length": { "value": 1.6, "unit": "m" } },
      "fins": { "count": 4, "root_chord": { "value": 0.18, "unit": "m" },
                "tip_chord": { "value": 0.08, "unit": "m" }, "span": { "value": 0.10, "unit": "m" },
                "cant": { "value": 0.5, "unit": "deg" } },
      "motor": { "file": "data/motor.eng" }
    },

    // What the tool generated from them, to notice later changes on either side (section 4).
    "generated": [
      { "target": "/models/aerodynamics", "by": "barrowman 1.0",
        "inputs_sha256": "9f2c...", "result_sha256": "41ab..." },
      { "target": "/vehicle/parts", "by": "components 1.0",
        "inputs_sha256": "77d0...", "result_sha256": "c3e1..." }
    ]
  }
}
```

- **Inputs use Flukt's units**: `{"value": 0.35, "unit": "m"}`, as in configurations (Flukt's `docs/units.md`), so units work the same everywhere.
- **Scenarios.** When the tool opens a scenario, it follows `"vehicle": {"file": ...}` to the vehicle file and finds the template there. A configuration with its vehicle written inline (no vehicle file) carries the extension itself. Whether a scenario should also record which starting scenario it came from is question 3.
- **Identity of a run.** Extensions are not part of the resolved configuration, so changing only the tool's inputs leaves the resolved configuration's SHA-256 alone. That is right: the physics did not change. The vehicle file's own SHA-256, which the record of results shows, does change.
- **The tool's own state stays out.** Which tab was open or how a plot was zoomed does not belong in the file.

## 4. Tables and methods

**Tables first.** The usual way to fill a template is with tables the user already has, from wind-tunnel tests, CFD, another tool or earlier work. Each table has an ID, and the user says which table fills each slot. Rigg converts a table from the convention it was given in (a CMQ per q·d/V, say, which Flukt takes per q·L/(2V)) and writes it into the Flukt files as an ordinary table. Nothing is generated, and no method runs.

**Methods, if wanted.** For a design that has no tables yet, Rigg can compute slots with a method. The user chooses slot by slot, and only when asked does a method run (`rigg generate --method barrowman --slots cna,xcp`). A design can mix the two: CNA and XCP from Barrowman's method, CD and CMQ from the user's own tables. For the passive rocket:

| Inputs | Method | Slots it fills |
|---|---|---|
| Nose, body, fins | Barrowman's method, with the usual extensions for fin cant and damping | CNA, XCP, CLD, CLP, CMQ |
| Nose, body, fins, surface finish | A drag build-up: skin friction, base, fins | CD |
| Components (nose, tubes, fins) with materials, or with masses where known | Mass, centre of mass and inertia of each component's shape | Mass, centre of mass and inertia, as `vehicle.parts`, which Flukt adds up itself |
| Motor file | Reading the thrust curve | Thrust and propellant mass |

The generated settings are ordinary Flukt settings, so Flukt runs them like any other. The inputs stay in the extension, so the tool can generate again.

**Keeping inputs and results in step.** The risk of this design is that the inputs and the generated settings drift apart without anyone noticing. Each entry in `generated` therefore records the section it wrote (a JSON pointer), the method and its version, and SHA-256 sums of the inputs it used and of the result it wrote. When the tool opens the file, it compares them:

| Inputs | Generated section | What the tool does |
|---|---|---|
| unchanged | unchanged | Nothing; they match |
| changed | unchanged | Says the section is out of date and offers to generate it again |
| unchanged | edited by hand | Warns that generating again would overwrite the hand edits |
| changed | edited by hand | Shows both and lets the user choose |

**Marking.** The tool writes a comment above each generated section, `// generated by Rigg from its inputs; change the inputs instead`, so people editing by hand know.

**Switching.** A slot can move between a table and a method at any time. Giving a generated slot a table of the user's own makes it an ordinary table slot again: the tool removes its entry from `generated` and leaves it alone. Switching a slot to a method keeps the user's table in the file, unused, so the user can switch back or plot the two side by side. Flukt does not care where a table came from.

**Large tables go in data files.** Flukt tables can be inline or CSV and JSON files. A table over Mach number and angle of attack written inline makes the vehicle file long and its changes in git hard to read. The tool writes large tables, given or generated, to files in the vehicle's `data/` folder, as the F-16 does, and small ones inline. The result SHA-256 covers the files as well. The vehicle file stays the only entry point.

**Limits of the methods.** Each method documents where it holds, as Flukt documents its own simplifications (Flukt's `docs/simplifications.md`), and writes that range into the vehicle file's `envelope`. A rocket whose aerodynamics come from a method valid only below Mach 0.8 gets `"envelope": {"aero.mach": {"max": 0.8}}`, so Flukt warns when a flight goes beyond it.

**What this gives up.** A Monte Carlo study or an optimisation in Flukt cannot vary a method's inputs, such as the fin span, because Flukt never sees them; it can vary only the numbers in the tables. Aerodynamic uncertainty is usually given that way anyway. The template can add factors as vehicle parameters with uncertainties (`cn_factor`, `ca_factor`, `thrust_factor`) that multiply the tables, given or generated, so `vehicle_uncertainties` can vary them. When a study really needs to vary the shape, a Python loop can call the tool to generate and Flukt to run, sample by sample, because the tool is a library.

## 5. Opening a file

- **A file the tool made.** The tool reads the template from the extension and checks the file against the template's rules. It shows what it understands in its forms and keeps everything else unchanged.
- **A file that no longer fits.** The tool says what does not fit and why ("aerodynamics: `cn` is not a table over Mach number and angle of attack any more"), and offers a plain editor for the file. It never drops what it does not understand.
- **A file without the extension** (written by hand). The tool opens it in the plain editor and may offer the templates it fits, to adopt one.
- **Comments and order.** Configurations are JSONC. A tool that reads a file and writes it out again loses the comments and the order of keys, and people would stop editing by hand. The tool therefore edits files in place, changing only the values it means to change. Flukt's own reader drops comments (`read_vehicle` returns a file without them), so the tool needs a JSONC editor of its own.
- **Older templates.** The `version` in the extension lets the tool update a file when a template changes. It says what it changed.

## 6. What Flukt does

Nothing new. Flukt runs the files, ignores the extension as it ignores all extensions, and documents the reserved name `flukt.rigg` beside the other `flukt.` names. The dependency goes one way: the tool uses Flukt, and Flukt never uses the tool.

## 7. The tool as a library

- **The core** is C++20, like Flukt, and uses Flukt's library to check and run what it makes.
- **No user interface in the core.** Every operation takes files and returns files, plus a few questions the core can answer:
  - which templates there are, and what a template asks for;
  - whether a file fits its template, and if not, why;
  - what is out of date;
  - import tables with their conventions, generate slots with a method, generate again, switch a slot between a table and a method, change template, update to a newer template version.
- **On top of the core**, the same ways in as Flukt: the C++ API, a C API, Python, WebAssembly for the browser and Node.js, and a command-line program, `rigg` (`rigg new --template rocket.passive_axisymmetric`, `rigg check`, `rigg generate`). The front ends stay thin, so choosing a GUI later does not affect the core.
- **Checks.** Every template's starting files must pass `flukt check` and run, and each template carries check cases against another tool where one exists. For the passive rocket that is RocketPy, which Flukt's `docs/validation.md` already compares with a rocket written by hand.

## 8. A GUI later

A desktop GUI and a web app should share one interface. There are two main ways:

- **Qt**, compiled for the desktop and to WebAssembly. Qt's WebAssembly port is offered only under GPLv3 or a commercial licence, not LGPL, and some modules a simulation GUI would want, such as Qt Charts and Qt Graphs, are GPL-only in the open-source edition. A GPLv3 GUI in its own repository is allowed, and Flukt and the core stay MIT, but anyone who builds on that GUI must also use GPL. Qt's WebAssembly downloads are also large.
- **A web interface** (HTML and JavaScript) on top of the core's WebAssembly build, shipped on the desktop in a webview such as Tauri (MIT or Apache 2.0). This keeps everything under permissive licences and suits the plots and 3D views of the later STK-like tool.

Nothing needs deciding now. Building the core first leaves the choice open (question 8).

## 9. The first template: a passive axisymmetric rocket

It is the simplest kind of vehicle, and Flukt already has every model it needs (`axisymmetric`, `thrust`, `parachute`) and a RocketPy comparison to check against.

- **Tables (the main path):** CNA, XCP, CMQ, CLP, CLD and CD over Mach number; the mass, centre of mass and inertia over time; the thrust curve; parachutes (size, type, when they open). Each table is given directly, with its convention, and a phase can switch a slot to another table, such as power-off drag after burnout.
- **Methods (an optional extra, built after the table path):** normal force and centre of pressure by Barrowman's method, roll moment from fin cant and roll damping, a drag build-up (skin friction, base, fins), Flukt parts from the components. Their inputs (nose, body tubes and transitions, fins with count, chords, span, sweep, position and cant, materials or known masses) are asked for only when a method is used.
- **Starting scenario:** a launch from a rail at a site, with wind, a stop on landing, and the usual recording.
- **Check case:** the same rocket in RocketPy.

## 10. Out of scope

- Physics in the tool that Flukt cannot see. Whatever the tool computes ends up as Flukt settings.
- Templates for groups of simulations. Possible later.
- Graphics (3D models). A separate extension later, as Flukt's `docs/design/vehicle_files.md` describes.
- The online library of vehicles. Later, with the documentation website.
- Weapon templates, as for Flukt's examples and vehicles.

## 11. Questions for review

Decided on 27 November 2026: all as recommended.

1. **Name.** Decided on 27 November 2026: **Rigg**, as a working name. The extension is `flukt.rigg` and the command `rigg`. The packages would be `flukt-rigg` on PyPI and npm, since `rigg` is already reserved on PyPI by an unrelated project.
2. **Repository.** The core and its command line, Python and WebAssembly front ends in a repository of their own, which depends on a released Flukt and also tests against Flukt's main branch, so changes to the format before 1.0 are caught early. The GUI goes in the same repository or in another, depending on its licence (question 8). Flukt gains only the documented extension name. *Recommended*: Flukt stays focused, its releases do not wait for the tool, the tool can use only Flukt's public interface (which makes it a good test of that interface), and the tool's builds stay out of Flukt's CI.
3. **Scenarios.** The template on the vehicle file only, with scenarios finding it through their vehicle. Starting scenarios could later record which one they came from, if the forms need it. *Recommended.*
4. **Tables Rigg writes.** Large ones in data files beside the vehicle file, small ones inline; for generated tables, SHA-256 sums of inputs and results in the extension. *Recommended.*
5. **User templates.** Users may write their own templates, since templates are data, using the tool's methods. Methods of their own come later, perhaps as plugins like Flukt's. *Recommended.*
6. **Uncertainty factors.** Templates add factors on the tables, given or generated, as vehicle parameters with uncertainties, so Monte Carlo studies can vary them. *Recommended.*
7. **First template.** `rocket.passive_axisymmetric` (section 9), with tables given directly as the main path and methods such as Barrowman's as an optional extra. *Recommended.*
8. **GUI.** Decided later, once the core exists; the licence is the main thing to settle before choosing Qt.

## 12. Plan

**Part 1:** the core: template and extension formats, opening files and checking whether they fit, editing JSONC in place, the command-line program. *Done on 27 November 2026, with a first draft of the rocket template.*

**Part 2:** the first template with tables given directly: importing tables with their conventions, phases that switch tables, the starting scenario and the RocketPy check case. *Done on 1 December 2026, with jet damping.*

**Part 3:** the Python and WebAssembly front ends. *Done on 2 December 2026, with everything ready for a first public release.*

**Part 4:** the optional methods for the first template: Barrowman's method, the drag build-up and parts from components, with the records of what was generated. *Done on 5 December 2026, with warnings of designs that may fly badly, and checked against OpenRocket and, in flight, against RocketPy.*

**Part 5:** the template `aircraft.tables`, proposed in section 17.

**Later:** more templates, and the GUI.

## 13. Decided while building part 1

Decided on 27 November 2026. The first three were questions to the user, answered as recommended; the rest follow from the design.

- **Flukt is pinned to a commit.** Flukt has no release yet, so Rigg's CMake fetches a fixed commit of Flukt's main branch (`cmake/Flukt.cmake`), and the automated builds can also build against Flukt's main branch when started by hand. Rigg will name a release once Flukt tags one. Flukt's repository is private, so the automated builds fetch it with a token (`docs/building.md`). *Changed on 1 December 2026: Flukt goes public as https://github.com/cstausland/flukt, and Rigg is built against its first public release, `v0.1.0` (`RIGG_FLUKT_VERSION`); no token is needed. Its earlier private repository is an archive that Rigg no longer uses. Changed again on 2 December 2026: Rigg 0.1.0 is built against Flukt `v0.2.0`, whose library only adds what Rigg does not use (a confined file reader and a limit on Lua's libraries), because the npm package of Rigg 0.1.0 was built with it.*
- **The rocket template came in part 1, as a first draft.** The template format is tried on the real case: its slots, its layout and its starting files, which pass Flukt's checks and fly. Part 2 completes it.
- **Rules are Rigg's own,** a few kinds (exists, equals, one of, type) at JSON pointers, not JSON Schema: no new library, and messages that say what the template needs at the place and why.
- **A template is a folder**: `template.jsonc`, and the starting files beside it as ordinary Flukt files, which can be checked and run with Flukt as they are. The built-in templates are compiled into the library, so the program needs no files beside it, also in WebAssembly later.
- **Slots are variables.** A slot is a variable of the vehicle file named after it (or another place, such as the reference area), which names the table that fills it, by the table's ID among the variables. Modes and phases fill a slot differently by changing the variable at the same place. The template's rules hold the layout that reads the slots, so a file whose layout was changed by hand no longer fits.
- **Checking a vehicle file sets up the template's scenarios.** A vehicle file alone cannot be set up without a world to fly in, so Flukt's check of it finds only some mistakes. Rigg also sets up the template's starting scenarios flying the vehicle, which finds the rest, such as an expression with a mistake.
- **Files written by hand can be adopted.** `rigg adopt` adds the extension to a vehicle file that fits a template, and changes nothing else.
- **The JSONC editor is stricter than JSON readers in one way:** a key given twice in one object is an error, since an edit could not know which of the two is meant. Flukt's reader takes the last.
- **Every operation goes through a set of files** (`rigg::Files`): the disk, or memory for the tests and for WebAssembly later.

## 14. Decided while building part 2

Decided on 1 December 2026. The first four were questions to the user, answered as recommended.

- **Jet damping, with the mass flow from the mass table.** The rocket's mass properties are one Flukt part made of the slots `mass`, `xcg`, `ixx` and `iyy`, so that Flukt finds their rates of change from the tables; the motor's mass flow is the rate at which the mass falls, and its nozzle (a new slot, `nozzle_position`) gives the jet damping and Flukt's other terms of the changing mass. No slot for the mass flow, which could disagree with the mass table. The thrust is as measured at sea level, corrected for the ambient pressure through the nozzle's exit area (another new slot).
- **The power-off drag by a phase.** The profiles have a boost phase, which ends when the thrust is zero, and a coast phase that fills the slot `cd` with another table: the general mechanism of phases that switch tables (section 2), set with `rigg fill ... --phase coast`, not a slot of its own.
- **The conventions `rigg import` converts:** units of values and inputs by Flukt's units, the reference area and length of coefficients, damping per omega L / V or L / (2 V), and positions from any origin in either direction. Each slot has a `kind` that says which apply. CSV files only; motor files (.eng) stay with the motor method of part 4.
- **The RocketPy check case uses the rocket of Flukt's comparison,** so that the difference can be traced: 5.3 m at a 1535 m apogee, of which 2.6 m are Flukt's terms for the changing mass and 3.0 m the template's layout (`docs/validation.md`).
- **Tables Rigg imports** go into the vehicle file up to ten points and into `data/<id>.csv` beyond, with a comment saying where they came from and what was converted (section 4, question 4). Their IDs come from their files' names unless given.
- **The envelope follows the tables:** filling a slot with a table narrows the vehicle's envelope for the table's input to the table's range, so that Flukt warns when a flight leaves the tables. Rigg never widens it.
- **`rigg fill`** fills a slot with a table or a number in the setup, a phase (of every profile with one of that name, or of one) or a mode, and `--reset` removes a phase's or a mode's own filling.
- **The template's version stays 1.** Part 2 changed the draft's layout before any release, so files made from part 1's draft no longer fit; there were none to update.
- **The starting scenario starts the nose tip above the ground.** Standing exactly on it, rounding of the height (1e-9 m) could end the flight on the pad.

## 15. Decided while building part 3

Decided on 2 December 2026. The first four were questions to the user, answered as recommended but for the import name, which the user chose, and the last, which the user widened to making everything ready to go public.

- **The Python package has its own copy of Flukt.** Its module links Rigg and Flukt's library, as the program does, so it needs nothing else; a script that also uses Flukt's own Python package to fly the designs has two copies of the library in it, which only exchange files.
- **Python imports `flukt_rigg`**, as the package `flukt-rigg` is named on PyPI (where `rigg` is another project's), so that it never clashes.
- **The JavaScript module is Rigg's own** (`createRigg`, the npm package `flukt-rigg`), beside Flukt's; a page that flies designs loads both. A page has no disk, so the functions take the files as a plain object of contents by path, and write what they change back into it.
- **Ready to go public, on the owner's command.** The repository has what a public project needs (`CHANGELOG.md`, `CONTRIBUTING.md`, `SECURITY.md`), and a release workflow that builds and tests the wheels, the source distribution and the npm package, and publishes them through PyPI's and npm's trusted publishing; it runs only for a version tag that is pushed, or when started by hand. `docs/releasing.md` lists the owner's steps. Rigg 0.1.0 was published on npm on 2 December 2026 and on PyPI on 3 December 2026.
- **The front ends are thin.** They call the same library and pass its JSON through: the core takes the options of `import` and `fill` as JSON (`ImportOptions::from_json`, `FillPlace::from_json`), loads the catalogue with the folders and `RIGG_TEMPLATES` (`Catalogue::load`), and reads quantities with units (`parse_quantity`), for the program and both front ends alike. Both also offer Rigg's JSONC editor, for editing Flukt's files from scripts and pages.
- **The C API of section 7 is not built:** both front ends use C++ directly, and no one needs it yet.

## 16. Decided while building part 4

Decided on 3 to 5 December 2026. The first five were questions to the user: the normal force and the warnings as the user chose, the rest as recommended.

- **The normal force is linear in the angle of attack,** as in Barrowman's method, RocketPy and OpenRocket, not in its sine: version 2 of `rocket.passive_axisymmetric`, with `rigg update` for files made with version 1.
- **Warnings, on by default.** `rigg check` warns of a design that may fly badly: a static margin below 1 calibre, a thrust-to-weight ratio below 5, a speed leaving the rail below 15 m/s (with `--run`), a thrust table that does not end at zero, a mass that falls after burnout. They never fail a check, and the extension's optional `warnings` changes their limits or turns them off. Like the methods, they are built into Rigg, and a template names those it has, with its limits.
- **A slot for the normal force of the pitch rate,** `cnq`, which the starting file fills with an estimate from `cna`, `xcp` and `xcg`, and Barrowman's method leaves to that estimate.
- **The methods hold below Mach 0.8** and narrow the envelope to it, so that Flukt stops a flight that goes faster. Above it the fins' lift and the wave drag need methods of their own.
- **The methods follow RocketPy and OpenRocket closely,** so that they can be checked against them: Barrowman's method as RocketPy 1.13 has it, the drag build-up and the mass of the parts as OpenRocket 24.12 has them. Where the two differ, as for the roll damping, the choice is in `docs/simplifications.md`. OpenRocket's numbers for the example rocket were made once with its own program, through a script, and are kept with the tests (`tests/openrocket/`), so that the tests need neither Java nor OpenRocket.
- **The example rocket is checked in flight against RocketPy 1.14.0,** built from its parts by the methods in Rigg and by RocketPy's own surfaces and motor in RocketPy: within 1.1 m to its 2499 m apogee (`tests/rocketpy/README.md`, "The example rocket"). RocketPy 1.13.0 turned a rocket whose centre of mass is not at its centre of dry mass about the wrong point, which this check found as a 41 m difference; 1.14.0 corrects it.
- **The methods are built into Rigg, and a template chooses among them.** A template's `methods` say which method's outputs fill which slots, in the setup and in phases, and which parameters they set (`docs/templates.md`, "Methods"). Methods written as data, or as scripts, would need a language of their own; the four the rocket needs are written in C++ and tested there.
- **The inputs are in the extension, under `inputs`,** in metres and kilograms, positions aft of the nose tip as the slots have them. The template's `example_inputs` are a rocket to start from, with a motor file, which `rigg inputs --example` writes and `rigg new` does not, so that a design of tables only has no inputs it does not use.
- **The mass comes as tables of time,** not as `vehicle.parts` as section 4 had it: the template's layout makes the rocket one Flukt part whose mass properties are the slots, so that the motor's mass flow is the rate at which the mass falls (section 14). The method `components` adds up the parts, the masses inside and the burning motor into those tables, over the motor file's times.
- **Generated variables are named for their output and method,** `cna_barrowman`, and each has a comment saying it was generated and that the inputs are what to change. A slot is filled with the variable, as with a table of the user's own, so `rigg check` shows which method fills it.
- **The records hold a SHA-256 for each variable and file a method wrote,** and one of the inputs it read, rather than one for a section as section 4 had it, because a method's tables are spread over the variables, the phases and the parameters. `rigg check` says whether each method's are up to date, out of date, changed by hand or incomplete, as notes.
- **Switching:** a slot that holds a table of the user's own is left as it is, and `rigg generate` says how to fill it anyway (`--slots`); filling a slot with the user's table leaves the method's variables in the file, unused, so that the two can be compared, and its record with them. A method always writes all its variables, so that they come from one set of inputs. Where section 4 would show both and let the user choose, `rigg generate` stops on a variable changed by hand and names it, and `--force` replaces it: a choice made by a flag, as a program without a GUI can offer it.

## 17. Part 5, proposed: the template `aircraft.tables`

Proposed on 5 December 2026. The questions at the end decide its layout, so it is built once they are answered.

**What it covers.** An aircraft described by full tables, as NASA's F-16 in Flukt (Flukt's `docs/aircraft.md`): its aerodynamic coefficients built up from tables of the angle of attack, the sideslip, the Mach number and the control surfaces, with damping by the body's rates; an engine's thrust from a table of the Mach number, the altitude and the throttle; its mass properties; and its controls, which a scenario's trim, controllers or expressions move. It flies with Flukt's `coefficients` model, as the F-16 does. Propellers belong to `aircraft.propeller`.

**The build-up of the coefficients.** Each of the six coefficients is a sum of slots:

```
C = C_base + C_elevator + C_aileron + C_rudder + C_p p' + C_q q' + C_r r' + C_alpha_dot alpha_dot'
```

with the rates made non-dimensional as the F-16 and most data have them: p' = p b / (2 V), q' = q c / (2 V), r' = r b / (2 V) and alpha_dot' = alpha_dot c / (2 V), with the span b, the chord c and the airspeed V. An aircraft is symmetric about its plane of symmetry, so the longitudinal coefficients (cx, cz and cm) take the elevator, the pitch rate and the rate of the angle of attack, and the lateral ones (cy, cl and cn) the ailerons, the rudder and the roll and yaw rates:

| Slots | Their tables may be over |
|---|---|
| `cx_base`, `cz_base`, `cm_base`, `cy_base`, `cl_base`, `cn_base` | the angle of attack, the sideslip and the Mach number |
| `cx_elevator`, `cz_elevator`, `cm_elevator` | those, and the elevator |
| `cy_aileron`, `cl_aileron`, `cn_aileron`, `cy_rudder`, `cl_rudder`, `cn_rudder` | those, and the aileron or the rudder |
| `cx_q`, `cz_q`, `cm_q`, `cx_alpha_dot`, `cz_alpha_dot`, `cm_alpha_dot`, `cy_p`, `cl_p`, `cn_p`, `cy_r`, `cl_r`, `cn_r` | the angle of attack and the Mach number |

That is 27 slots; those an aircraft has no data for stay at zero. A slot's table may be over any of the inputs listed, in any order, so that a pitching moment over the angle of attack alone fits as well as one over the angle of attack and the Mach number. The surfaces' slots are increments, tables of the deflection itself rather than derivatives per radian of it, so that a surface whose effect is not linear fits, as the F-16's elevator does; `rigg import` makes an increment of two points from a derivative.

NASA's F-16 fits exactly. Its axial force over the angle of attack and the elevator is `cx_elevator`, with `cx_base` zero. Its rolling and yawing moments over the size of the sideslip become tables over the sideslip, mirrored, since they are zero at zero sideslip. Its engine's three tables, which the throttle blends, are one table over the Mach number, the altitude and the throttle, with the throttle at idle, military power and full afterburner. The factor (1 - beta^2) of its normal force stays an expression in `cz_base`.

**The other slots.** The reference area, span and chord; the mass, the centre of mass and the moments of inertia (`ixx`, `iyy`, `izz` and the product `ixz`); the thrust and where it acts (question 4).

**The controls** `elevator`, `aileron` and `rudder` (in radians) and `throttle` (0 to 1) are stored variables of the vehicle file that start at zero: a scenario's trim adjusts them, its controllers set them, or it defines them as expressions instead.

**What Rigg gains for it,** whatever the answers:

- `rigg import` of tables of more than one input: CSV grids of two inputs, as Flukt reads them, and CSV files with a column for each input for more, which Rigg writes as JSON tables in `data/`, since Flukt reads CSV tables of two inputs at most. Each input's unit and sign convert on their own.
- Slots whose tables may be over any of their inputs.
- Increments from derivatives, at import.
- The envelope narrowed for each input of a table.
- Uncertainty factors (question 6 of section 11): `cx_factor` to `cn_factor` and `thrust_factor`, as vehicle parameters.

**Questions.**

1. **The build-up.** (a) The 27 slots above. (b) One slot for each of the six coefficients, over whatever the user likes, with the build-up written by hand as expressions: fewer slots, but Rigg can check and convert little. (c) All eight terms for each of the six coefficients, 48 slots, for aircraft that are not symmetric. *Recommended: (a).* A later version can add slots for flaps, speed brakes or ground effect, which until then go into `C_base` as expressions.
2. **The axes of the forces.** (a) Body axes, cx, cy and cz, as DAVE-ML's F-16 has them and Flukt's `coefficients` model takes them by default. `rigg import` turns a lift table and a drag table into cx and cz together, with points added between the angles of attack so that the result differs from turning the interpolated lift and drag by less than 1e-4. (b) Stability axes: drag, side force and lift, as most wind-tunnel data and DATCOM give them; the F-16's tables would then be turned the other way. *Recommended: (a)*, which fits the check case exactly. The moments are in body axes either way.
3. **Conventions.** (a) The tables in SI units, with the angles in radians, which `rigg import` converts from degrees, so that the slots read Flukt's own `aero.alpha` and `aero.beta`. The surfaces' signs as NASA's F-16 has them: elevator trailing edge down, aileron left wing down, rudder trailing edge left, each giving a negative moment; `rigg import` can turn an input's sign. (b) As (a), but with signs by their effect, as Flukt's light aircraft has them: positive aileron rolls right, positive rudder yaws right. *Recommended: (a).*
4. **Engine and mass.** (a) The thrust from a table over the Mach number, the altitude and the throttle, along the body x axis through a point in the plane of symmetry (`thrust_x`, `thrust_z`); a fuel flow over the same inputs, zero by default, by which the mass falls; the centre of mass and the inertia fixed, a simplification for flights that burn little of the mass. The engine follows the throttle at once; a scenario can lag it with an actuator. (b) As (a), without fuel. (c) As (a), with the centre of mass and the inertia as tables of the fuel's mass. *Recommended: (a).*
5. **Control systems and landing gear.** (a) No actuators, control laws or landing gear in the template's layout, so that the starting scenario is in flight. A user may add them as Flukt models, which Rigg leaves alone. Landing gear comes with `aircraft.propeller`, which needs it, and can come to this template in a later version. (b) Landing gear in the layout (a nose wheel and two main wheels, with slots for their positions, stiffness and damping) and a takeoff scenario. *Recommended: (a).*
6. **Starting scenario and check cases.** A scenario `level_flight`: trimmed by the elevator, the throttle and the pitch at a given altitude and airspeed, over the round, rotating Earth in the US Standard Atmosphere 1976, for a minute. Two check cases: (a) NASA's case 11 for the F-16, filled by `rigg import` from tables a script makes from Flukt's translation, against the range of the three tools every half second, as Flukt's own test does; (b) the same aircraft against Flukt's own F-16 in a flight where every surface and the throttle move in turn, which exercises every slot, to 1e-6. *Recommended: both.* The first compares with other tools; the second shows that the layout reproduces the DAVE-ML model.
