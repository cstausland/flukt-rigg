# Rigg, a setup tool with templates: design

Status: agreed on 27 November 2026, with all the recommendations of section 11. Moved here from the Flukt repository (`docs/design/setup_tool.md`) the same day. Parts 1 to 9 of the plan (section 12) are built; sections 13 to 16 record what was decided while building parts 1 to 4, and section 17 the decisions for part 5, the template `aircraft.tables`, and what was decided while building it. Sections 18 and 19 hold the decisions for parts 6 and 7, the templates `aircraft.propeller` and `rocket.guided`, decided on 6 December 2026 as recommended, and what was decided while building them. Section 20 holds the decisions for part 8, the template `aerostat.balloon`, decided on 13 December 2026 as recommended, and what was decided while building it. Section 21 holds the decisions for part 9, the template `spacecraft.satellite`, decided on 14 December 2026 as recommended, and what was decided while building it. Section 22 holds the decisions proposed for part 10, the template `aerostat.airship`, for review.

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

**Part 5:** the template `aircraft.tables` (section 17). *Done on 6 December 2026, checked against NASA's F-16 and against JSBSim.*

**Part 6:** the template `aircraft.propeller` (section 18). *Done on 6 December 2026, checked against Flukt's example light aircraft and against JSBSim.*

**Part 7:** the template `rocket.guided` (section 19). *Done on 6 December 2026, checked against Flukt's example launcher and against JSBSim.*

**Part 8:** the template `aerostat.balloon` (section 20). *Done on 13 December 2026, with the import of soundings, checked against Flukt's example weather balloon and against ASTRA.*

**Part 9:** the template `spacecraft.satellite` (section 21). *Done on 14 December 2026, with the import of plates, checked against Flukt's example CubeSat and against Basilisk.*

**Part 10:** the template `aerostat.airship` (section 22). *Proposed on 15 December 2026, for review.*

**Later:** more templates, and the GUI.

## 13. Decided while building part 1

Decided on 27 November 2026. The first three were questions to the user, answered as recommended; the rest follow from the design.

- **Flukt is pinned to a commit.** Flukt has no release yet, so Rigg's CMake fetches a fixed commit of Flukt's main branch (`cmake/Flukt.cmake`), and the automated builds can also build against Flukt's main branch when started by hand. Rigg will name a release once Flukt tags one. Flukt's repository is private, so the automated builds fetch it with a token (`docs/building.md`). *Changed on 1 December 2026: Flukt goes public as https://github.com/cstausland/flukt, and Rigg is built against its first public release, `v0.1.0` (`RIGG_FLUKT_VERSION`); no token is needed. Its earlier private repository is an archive that Rigg no longer uses. Changed again on 2 December 2026: Rigg 0.1.0 is built against Flukt `v0.2.0`, whose library only adds what Rigg does not use (a confined file reader and a limit on Lua's libraries), because the npm package of Rigg 0.1.0 was built with it. Changed again on 14 December 2026: Rigg 0.2.0 is built against Flukt `v0.5.1`, whose format changed in 0.4.0 in places Rigg's templates do not use; built against it, every check of Rigg gives the same numbers as against `v0.2.0`.*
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

## 17. Part 5: the template `aircraft.tables`

Proposed on 5 December 2026 with six questions. Before answering, the user asked whether the recommendations follow JSBSim, which the user would take as the guide in an area outside the user's own: they did in the form of the build-up, the units and the engine, but not in three places, and the recommendations were revised to follow it (JSBSim's source and the 60 aircraft in its repository, read on 6 December 2026). Decided on 6 December 2026: all as revised.

**What it covers.** An aircraft described by tables, as JSBSim describes one and as NASA's F-16 is published: aerodynamic coefficients built up from tables of the angle of attack, the sideslip, the Mach number, the height above the ground and the controls, with damping by the body's rates; an engine's thrust and fuel flow from tables of the Mach number, the altitude and the throttle; the empty aircraft's mass properties and its fuel. It flies with Flukt's `coefficients` model. Propellers belong to `aircraft.propeller`.

**1. The build-up: sums of terms, as JSBSim's.** JSBSim sums any number of terms for each axis, and most of its aircraft go beyond the usual ones: of the 52 with lift, 38 mention flaps in their aerodynamics, 34 the landing gear, 27 speed brakes or spoilers and 26 ground effect, and the median aircraft has 25 terms. Each of the six coefficients is therefore a slot of a new kind, a **sum of terms**: a variable whose value adds up terms, each a table or a table times a **factor**:

```jsonc
"c_lift": "lift_basic + lift_flaps + elevator * lift_elevator + q_hat * lift_q + alpha_dot_hat * lift_alpha_dot"
```

A term's table may be over any of the inputs the template lists (the angle of attack, the sideslip, the Mach number, the height above the ground over the span, and the controls), in any order. A factor is one the template lists: a normalised rate (`p_hat`, `q_hat`, `r_hat`, `alpha_dot_hat`, as JSBSim's `bi2vel` and `ci2vel` make them), a control or an angle, for a term given as a derivative, as JSBSim writes most of its terms. Rigg checks each term as it checks a slot's table, and converts a table for a term by what the term is: a force or a moment coefficient, and per a rate or not. Terms it cannot read, such as an expression with brackets, it notes as unchecked.

**2. The axes of the forces: drag, side force and lift,** in the wind axes, as all 52 of JSBSim's aircraft with lift give them, and the moments in the body axes, as JSBSim's default. Data in the body axes, as DAVE-ML's F-16, go in as one term for each force, an expression that turns them, which Rigg notes as unchecked: exact.

**3. Conventions.** SI units, angles in radians, which `rigg import` converts from degrees input by input. The controls' signs as JSBSim's: positive elevator is trailing edge down, positive aileron rolls right, positive rudder is trailing edge left; `rigg import` turns an input's sign, as NASA's aileron needs. Positions on the aircraft as JSBSim's structural frame: a station (aft), a buttline (right) and a waterline (up) from a datum of the user's choice, which is the vehicle's reference point.

**4. Engine and mass.** The thrust is a table over the Mach number, the altitude and the throttle, as JSBSim's turbine engine (its idle, military and afterburner tables blended by the throttle), along the body x axis through a point; a lag of the engine behind the throttle is optional, and none by default. The fuel flow is a table over the same inputs, and the fuel is a Flukt part whose mass falls by it: the tanks drain together, so the fuel's centre of mass stays where it is and its inertia falls with its mass (`docs/simplifications.md`). The empty aircraft is another part, and Flukt adds the two up, so that the centre of mass and the inertia follow the fuel.

**5. Control systems and landing gear** are not in the template's layout: the starting scenario is in flight. A user may add them as Flukt models, which Rigg leaves alone. Landing gear comes with `aircraft.propeller`, or in a later version of this template.

**6. Starting files and checks.** The starting aircraft is a made-up jet trainer that uses every kind of term, flying trimmed and level (`level_flight`). The checks: NASA's F-16 in the template's layout against Flukt's own F-16 in a flight where every control moves, to 1e-6, and in NASA's case 11 against the range of the three tools; and, once the template works, a comparison with JSBSim itself, flying the same aircraft in both.

**What Rigg gains for it:** slots whose tables may be over any of their inputs (`inputs_from`); sums of terms and the template's factors; `rigg import` of tables of several inputs (CSV grids of two, and columns of any number, written as JSON tables beyond two), with each input's unit and sign; the envelope narrowed for each input of a table; and the uncertainty factors `drag_factor`, `side_factor`, `lift_factor`, `roll_factor`, `pitch_factor`, `yaw_factor` and `thrust_factor`.

**As built (6 December 2026).** Choices made while building, within the decisions above:

- **Names.** The sums are `c_drag`, `c_side`, `c_lift`, `c_roll`, `c_pitch` and `c_yaw`, which cannot be mistaken for one another as `cl` for lift and for roll could. The factors are `p_hat`, `q_hat`, `r_hat`, `alpha_dot_hat` and `beta_dot_hat`, the angles `aero.alpha` and `aero.beta`, and the controls `elevator`, `aileron`, `rudder`, `flaps` and `speed_brake`.
- **Positions in the plane of symmetry.** A station and a waterline for each of the aerodynamic reference point, the thrust line, the empty aircraft's centre of mass and the fuel's; no buttlines, and of the products of inertia only `empty_ixz`, as NASA's F-16 and most aircraft data give them. Asymmetric aircraft are left for later.
- **The fuel as a point mass**, as JSBSim's tanks without a size, and the flight without the terms of the changing mass (`"variable_mass": false`), as JSBSim's. The engine is Flukt's `thrust` model with a position, so that the thrust has its moment, and with the fuel flow as its propellant flow, which the fuel part's mass follows; both stop when the fuel runs out.
- **The engine's lag** is a stored variable, `engine_lag`, since Flukt's `actuator` cannot start at a trimmed value: a scenario's trim adjusts it and zeroes `engine_settling`, the throttle less the lag, so the engine starts settled.
- **The controls** are a trim, which a scenario's trim adjusts, plus the pilot's input, the vehicle's input that a scenario gives, as Flukt's F-16 has them.
- **`unbounded_inputs`**, a template key: inputs whose tables hold their last value beyond their range by design, which Rigg does not narrow the envelope to. Without it, the ground-effect table would put every flight above a span's height outside the envelope.
- **Columns found partly by name.** `rigg import --inputs` names the inputs; columns not named like them are taken in order, if those that are named are where that order puts them (`mach,alt_ft,throttle,thrust`). Inputs may be named by their last part (`alpha`).
- **A grid's corner cell names its inputs**, the rows' and the columns', as `beta\alpha`, so that `--inputs` is needed only where the names are not the template's (NASA's `el\alpha`). `rigg fill` takes a number with its unit (`"300 ft^2"`), as NASA's numbers are in feet and slugs.
- **The F-16 checks** (`tests/f16/README.md`) agree to 1.6e-7 with Flukt's own F-16 at an integrator tolerance of 1e-12; at the case's 1e-10 the integrator's error at the doublets' corners was 2e-5. In case 11 the design stays within the tools' range without the margins.
- **The JSBSim check** (`tests/jsbsim/README.md`) writes the starting trainer as a JSBSim aircraft and flies it from Flukt's trim: 6 cm after 18 km, 3e-4 of the largest roll rate. JSBSim's own integrators (Euler's method for the rotation) undamp the Dutch roll 26 times as much as the two differ; the check sets Adams-Bashforth of the fourth order.

## 18. Part 6: the template `aircraft.propeller`

Proposed on 6 December 2026, with the decisions below for review, and decided the same day: all as recommended. They follow JSBSim where it has a way, as part 5's do: its propeller, engines and landing gear in its source, and the 24 aircraft with propellers among those it ships (read on 6 December 2026). They also follow Flukt's `propeller`, rotors and `landing_gear` (Flukt's `docs/vehicle_physics.md`) and its example `light_aircraft.jsonc`, which flies a made-up light aircraft from takeoff to a stop.

**What it covers.** A light aircraft with one engine turning a propeller, and with landing gear. The airframe is `aircraft.tables`': aerodynamics built up from tables, the empty aircraft and its fuel. The propeller's thrust and power are tables of its advance ratio, and also of its blade pitch for a constant-speed propeller. The engine's power at the shaft is a table of its speed, the altitude and the throttle. The points that touch the ground are wheels that roll, brake and steer, and skids. It flies in the air and on the ground, from a takeoff to a landing, with Flukt's `coefficients`, `propeller` and `landing_gear` models and a rotor for the propeller and the engine.

**1. The airframe: `aircraft.tables`'s.** The airframe slots are those of `aircraft.tables`, with its conventions:

- the aerodynamics: the six sums of terms with their factors, the forces in the wind axes and the moments about the body axes;
- the reference lengths and point;
- the empty aircraft and the fuel;
- the uncertainty factors.

They move into a file that both templates include, so that the two stay the same. `aircraft.tables` itself does not change. The controls are the same too: a trim, which a scenario's trim adjusts, plus the pilot's input. To the elevator, ailerons, rudder, flaps and speed brake they add:

- the throttle;
- the propeller lever;
- the left and right brakes;
- the landing gear's position, `gear`, from 0 up to 1 down. It is also a new input of the terms, for the drag of a retractable gear.

*Recommended.* The other way, a copy of `aircraft.tables`'s slots, would drift from it.

**2. The propeller, as JSBSim's and Flukt's.** Its slots:

- the thrust and power coefficients C_T and C_P, tables of the advance ratio J, and also of the blade pitch for a constant-speed propeller, as makers, wind tunnels (NACA's reports) and JSBSim's propeller files give them;
- its diameter, and its hub as a station, a buttline and a waterline;
- the way it turns. Right-hand is clockwise seen from the cockpit, JSBSim's `sense` of 1.
- the moment of inertia of the propeller and the engine together about the shaft, JSBSim's `ixx`;
- the gear ratio from the engine's speed to the propeller's.

The shaft is along the body x axis, or tilted down and to the right by small angles. JSBSim's thruster orientation tilts it in the same way, for the down-thrust and side-thrust of many light aircraft. From these, Flukt computes:

- the thrust along the shaft;
- the air's torque on the propeller;
- the propeller's angular momentum, which gives the gyroscopic coupling;
- the engine's torque on the airframe.

The **P-factor** is JSBSim's: the line of the thrust moves sideways and up or down in proportion to the angle of the flow at the disc. Its size is the slot `p_factor`, with zero for none; 12 of JSBSim's 24 aircraft with propellers give one. The propeller's normal force is left out, as it is in both Flukt and JSBSim. *Recommended.*

**3. The slipstream, as JSBSim's aircraft write it.** The air in the propeller's wake moves at the airspeed along the shaft plus twice the induced velocity, from momentum theory. JSBSim's propeller gives that induced velocity as `prop-induced-velocity_fps`. A new factor, `slipstream`, is the wake's dynamic pressure over the free stream's, less one. A term can use it for what the wake does to the wing and tail behind the propeller, as 5 of JSBSim's 24 aircraft with propellers do, among them the Cessna 172P and the Piper Cub. Terms are multiplied by the free stream's dynamic pressure, as all terms are, and the factor takes the airspeed as at least 1 m/s, as the template's rates do. So the factor gives what JSBSim's terms give above that speed, and nothing at rest (`docs/simplifications.md`). It is zero unless a term uses it. *Recommended*: without it, the tail's power at full throttle and low speed cannot be written. That matters on a takeoff roll and in a go-around.

**4. Fixed pitch and constant speed, as JSBSim's.**

- A **fixed-pitch** propeller's speed follows from the engine's torque less the air's, over the inertia.
- A **constant-speed** propeller's blade pitch is moved by a governor. The governor holds the speed that the propeller lever sets, between a lowest and a highest speed, as JSBSim's does. The pitch changes by one degree a second for each rpm of error, within the blades' limits. That gain is the slot `governor_gain`, with JSBSim's value by default.

Feathering and reverse pitch, which JSBSim keeps for its turboprops, are left out. Of JSBSim's 24 aircraft with propellers, 12 have fixed-pitch propellers and 11 constant-speed ones. *Recommended.*

**5. The engine: its power as a table.** The power at the shaft is a table of the engine's speed, the altitude and the throttle. The fuel flow is a table of the same inputs. Engine makers give power this way in their charts, and `aircraft.tables` gives its jet engine's thrust this way. It covers the performance of a piston engine, a turboprop or an electric motor; an electric motor has no fuel flow and no fuel.

JSBSim's own piston engine, which 18 of its 24 aircraft with propellers use, is a different kind of model: it models the engine's workings.

- It needs:
  - the displacement;
  - the manifold pressures;
  - the fuel consumption;
  - JSBSim's own tables, such as the one for the mixture's efficiency.
- It computes:
  - the air and fuel through the cylinders;
  - the friction and pumping losses;
  - the temperatures of the exhaust, the cylinders and the oil.

Most users don't have that data. The template therefore leaves out the mixture, the magnetos, carburettor heat, the starter and the temperatures (`docs/simplifications.md`). *Recommended.* The other way, JSBSim's piston engine in Rigg, would be a model of its own to write and check. It could come later as a method that fills the power table.

**6. The landing gear: contact points, as many as needed.** Each point is a Flukt `landing_gear` model:

- a **wheel** that rolls, brakes and steers (JSBSim's BOGEY);
- or a **skid** that slides (JSBSim's STRUCTURE), such as a tail bumper or a wing tip.

Each point's slots are:

- its position: a station, a buttline and a waterline;
- its strut's stiffness;
- its damping in compression and in rebound;
- its friction and rolling friction;
- for a wheel:
  - its brake: the left brake, the right brake, or none;
  - its steering: with the rudder pedals up to an angle, or castering. Flukt has no castering wheel, so the template gives one as a wheel without side force.
  - whether it retracts with the gear.

JSBSim's aircraft with propellers have up to 16 wheels and up to 13 other points. The points are therefore a **list**, a new kind of Rigg slot: `rigg add contact tail_skid --kind skid` adds a point with its slots, and `rigg remove` takes one out. The starting aircraft has a nose wheel, two main wheels and a tail skid. A retractable gear moves with the control `gear` at a rate. As in JSBSim, its points touch the ground only while it is down, at a position above 0.99. The ground is the scenario's `run.terrain`. *Recommended.* The other way, a fixed set of three wheels and a skid, is simpler. But it leaves out wing tips, a belly, and the twin main wheels of larger aircraft.

**7. One engine,** as the template's name says; 15 of JSBSim's 24 aircraft with propellers have one. Twins are left for later; engine failures are the cases their pilots train for. They can come when the engine and propeller become a list, as the contact points do here. *Recommended.*

**8. Starting files and checks.** The starting aircraft is a made-up four-seat aircraft. It has a constant-speed propeller and a fixed tricycle gear with a tail skid, and its sums use every kind of term, as `aircraft.tables`'s trainer does. The template has two starting scenarios:

- `level_flight`: trimmed and level, with the propeller's speed and blade pitch settled.
- `takeoff`: from rest on a runway at full throttle, rotating at a set speed, and climbing to 15 m (50 ft, where a takeoff distance ends). The pilot is a set of PID controllers in the scenario, as in Flukt's example.

The checks:

- **Flukt's example `light_aircraft.jsonc`** in the template's layout, against Flukt's own flight of it from takeoff to the stop after landing, to 1e-6, as part 5 checked the F-16. Its forces are in the stability axes, so they go in as expressions that turn them, as the F-16's body axes did.
- **JSBSim** flies the starting aircraft, written as a JSBSim aircraft:
  - its aerodynamics as part 5's check writes them;
  - JSBSim's own propeller, with the template's tables;
  - the engine as JSBSim's electric motor, whose throttle a JSBSim system sets at each step so that it gives the table's power;
  - the contact points as JSBSim's.

  **In flight**, through a manoeuvre with every control, including the throttle and the propeller lever, it should agree as part 5's did, with the propeller fixed and with it governed.

  **On the ground**, the two differ by design:
  - JSBSim solves friction as constraints (Lagrange multipliers), where Flukt uses bristles;
  - JSBSim compresses a wheel's strut along its leg, where Flukt pushes along the ground's normal;
  - JSBSim's tyres have no relaxation length.

  A takeoff run from rest shows how much these differ; the check allows that and documents it.

  **The gyroscopic moment.** JSBSim's source gives it one sign in propeller files of version 1.0 and earlier, which most of its aircraft use, and the opposite sign in later versions. The check writes a later version, whose sign is that of Flukt's rotor.

*Recommended.*

**What Rigg gains for it:**

- templates that include slots and rules from a shared file;
- **lists**, slots repeated for each member a user adds, with `rigg add` and `rigg remove`, and a fit check that finds the members. Here the members are contact points; in `rocket.guided` they are stages.
- the rotor's speed and the blade pitch in the starting scenario's trim;
- the inputs `gear` and the propeller's blade pitch, and the factor `slipstream`.

`aircraft.tables` could take the contact points in a version 2 later (section 17, decision 5).

**As built (6 December 2026).** Choices made while building, within the decisions above:

- **The shared airframe** is `templates/shared/aircraft_airframe.jsonc`, a file of kind `rigg.include` with the airframe's slots, factors, rules and unbounded inputs. Each template gives the inputs of its sums' terms itself (`term_inputs`), since `aircraft.propeller`'s include the landing gear's position. `aircraft.tables`' files are unchanged; `rigg template` lists its airframe's slots before its engine's.
- **Lists** are a template key, `lists`: where the members are (`at`) and what tells them from their neighbours (`where`), their kinds (`kind_key`, `default_kind`), the slots and rules of every member and of each kind, with `{name}` for the member's name, what adding one writes (`add`) and the choices it offers (`options`). A member's slots are named `<name>_<slot>`. `rigg add` writes a comment above the member and above its slots, and `rigg remove` takes those with it, so that adding and removing leaves the file as it was, byte for byte.
- **The propeller's speed** is a stored variable whose rate is the engine's power less the propeller's, over the inertia and the speed, held above 1 rad/s; the rotor's speed is that variable times `propeller_sense`. The rotor's angular momentum gives the gyroscopic moments and, as the speed changes, the engine's torque on the aircraft.
- **The governor** is a stored `blade_pitch`, moved by JSBSim's law with the slot `governor_gain`, 0.16667 (JSBSim's 1/6) in the starting aircraft. A trim adjusts the propeller's speed and the blade pitch.
- **The P-factor and the slipstream** follow JSBSim's propeller: the air at the hub in the shaft's axes, the induced velocity from momentum theory written from the thrust coefficient, so that the vehicle file needs no density, and the P-factor as a moment of the thrust about the point its line has moved to.
- **The contact points' layout.** The brakes are the inputs `brake_left` and `brake_right`; a wheel steers by `-steering * rudder`; a castering wheel's cornering stiffness is 0.001, and a retracted point's strut 1e-9 of its own, since Flukt's must be positive. The envelope has no limits on the angles of attack and sideslip, which take any value at rest.
- **The light aircraft check** (`tests/light_aircraft/README.md`) sets up Flukt's example by `rigg remove`, `rigg add` and `rigg fill`, and agrees with Flukt's flight of the example to 1e-7 of each quantity, at integrator tolerances of 1e-11. The test allows 1e-6.
- **The JSBSim check** (`tests/jsbsim/README.md`) gives JSBSim's tyres the steady curve of Flukt's, and sets the pilot's inputs from the script at each step, so that one aircraft file serves the three checks. JSBSim's propeller starts at rest, so it is spun up first with the aircraft held, and the initial state is set again, since the Earth turns under a held aircraft. On the ground the largest difference turned out to be where the force acts, rather than the strut's direction. Flukt applies it at the strut's extended point, below the ground by the compression, though its `simplifications.md` says that a strut pushes at the point of contact; JSBSim applies it on the ground.
- **An option given twice** to the command-line program: a list option adds to its list, and any other is an error. `--choose brake=left --choose retracts=yes` had kept only the last.

## 19. Part 7: the template `rocket.guided`

Proposed on 6 December 2026, to follow part 6, with the decisions below for review, and decided the same day: all as recommended. They draw on:

- Flukt's `thrust`, `actuator` and controller models;
- its example launcher, `examples/vehicles/example_launcher`, flown by `launch_to_orbit.jsonc`;
- its controlled rocket, `controlled_rocket.jsonc`;
- how JSBSim flies a launcher: its rocket engines and nozzles in its source, and its J246, a rough model of the DIRECT project's Jupiter-246 whose guidance and control are written as JSBSim systems.

**What it covers.** A launcher of one or more stages stacked in series, flying from a pad into orbit or on a suborbital path:

- each stage's dry mass and propellant;
- each stage's engine, liquid or solid, steered by a gimbal;
- the aerodynamics of the stack above the stage that burns;
- a guidance program and an autopilot that steer the engines;
- the separations, with the spent stages released to fly on by themselves;
- the jettison of the fairing.

It flies with six degrees of freedom, using Flukt's `axisymmetric`, `thrust` and `actuator` models and its `pid` controllers, and with three for performance studies. Guidance takes it towards an orbit or along a trajectory. There are no seekers and no targets, since weapon templates are out of scope (section 10). Strap-on boosters, aerodynamic control surfaces, closed-loop guidance into orbit, and the vehicle's flexing and sloshing are left for later.

**1. Stages: a list.** Each stage is a member of a list, part 6's new kind of slot, in the order the stages burn: `rigg add stage third` adds one, with its slots and its phases in the profile. The starting launcher has two. Strap-on boosters, which burn beside a core stage as J246's two solid boosters do, are left for later. *Recommended.*

**2. Mass.** Each stage has two parts:

- a dry part: its mass, centre of mass and inertia. It includes the stage's interstage, which drops with it.
- its propellant, whose mass falls by its engine's flow. The propellant's centre of mass and inertia are tables of the propellant left. When no tables are given, it is a point mass at a station, as JSBSim's tanks without a size are.

The payload and the fairing are parts of their own. Positions are stations aft of the nose tip, as in `rocket.passive_axisymmetric`. That template's mass properties are tables of the time. Tables of the propellant left stay right when an engine is throttled or cut off early. *Recommended.*

**3. Engines.** A stage's engine is one of two kinds:

- **liquid**: its vacuum thrust times a throttle, its specific impulse, and its nozzle's exit area;
- **solid**: its vacuum thrust a table of the time since ignition, its specific impulse, and its exit area.

For both, the thrust is the vacuum thrust less the ambient pressure times the exit area, and the mass flow is the vacuum thrust over the specific impulse. JSBSim's rocket engine and nozzle compute them this way, and so does Flukt's `thrust` model. The thrust acts at the gimbal point. A six-degree-of-freedom flight therefore has the jet damping and the other terms of the changing mass, as the passive rocket does. An engine stops when its propellant runs out or when the guidance cuts it off. For Monte Carlo studies there are uncertainty factors on the thrust and the specific impulse, and a misalignment of the thrust. *Recommended.*

**4. Aerodynamics.** The `axisymmetric` model, with tables of the Mach number and the total angle of attack:

- the axial force, with the power on and off for the base drag;
- the normal force;
- the centre of pressure;
- the pitch damping;
- the roll damping.

Missile DATCOM and wind tunnels give them this way for a body of revolution. Each stage carries the tables of the stack it is the bottom of, so that they change at each separation. An upper stage that flies above the air may have none. Winged and finned shapes whose aerodynamics depend on the roll angle need `coefficients`, and are left out. *Recommended.*

**5. Steering.** Each stage's engine swivels in pitch and yaw on a gimbal, through two second-order actuators with limits on their angle and rate. The thrust turns with the engine about the gimbal point. A roll-control system, thrusters or a vernier, holds the roll: the autopilot commands its moment, up to a limit and through a lag. Some things are left out:

- fins with control surfaces, as on some sounding rockets. A later version could add them as terms in `coefficients`.
- the gimbal's inertia ("tail wags dog");
- flexing;
- sloshing.

The last three are noted in `docs/simplifications.md`. *Recommended.*

**6. The autopilot.** A flight computer runs at a set rate, 50 times a second in the starting launcher. It has a PID controller for each axis, Flukt's `pid`. The errors are in the body axes: the commanded nose direction seen from the body, and the roll about the nose. They therefore work through the vertical, where Euler angles cannot. The body's rates damp the motion. The gains are tables of the time of flight or of the dynamic pressure (gain scheduling), since a parameter of a Flukt controller may be any definition. Navigation is perfect: the autopilot reads the flight's true state. Flukt's IMU and GNSS receiver can be added later. *Recommended.*

**7. Guidance.** The modes are those that JSBSim's J246 and most launcher studies fly:

1. **A vertical rise** up the tower, in Flukt's rail motion, with the rail as long as the tower.
2. **A pitch-over**: the launcher turns at a set rate to a kick angle, in the plane of the launch azimuth.
3. **A gravity turn** through the dense air, at zero angle of attack and sideslip. In this mode the autopilot's errors are the angle of attack and the sideslip.
4. **A pitch program**, a table of the time, from a set dynamic pressure or from a given stage on.

The engine is cut off when the orbit's apoapsis reaches its target, or when the propellant runs out. The mission's numbers are vehicle inputs that a scenario gives, as in Flukt's example launcher: the azimuth, the kick, the pitch program and the target. Closed-loop guidance into orbit, such as linear tangent steering or PEG, is left for later. A user can add it as a Lua controller or as one in a host program, which Rigg leaves alone. *Recommended.*

**8. The sequence.** The template writes the profile from the stages:

1. lift-off and the tower;
2. each stage's burn;
3. a coast of a set time after burnout;
4. the separation, which:
   - drops the stage's parts;
   - records the stage as a release, with a vehicle file of its own that Rigg writes from the stage's slots, with a drag table for its fall, so that a scenario can fly it to its impact;
5. the next stage's ignition, after a set delay.

The fairing goes when the dynamic pressure falls below a set level, or at a set altitude. *Recommended.*

**9. Three degrees of freedom as well.** A second profile flies the same vehicle with its attitude following the guidance's commands, without the autopilot and the actuators, as Flukt's example launcher flies. It is for performance studies and for optimising the pitch program, which need fast runs. *Recommended.*

**10. Starting files and checks.** The starting launcher is made up. It takes Flukt's example launcher's masses, engines and drag, which were made up for Flukt's examples, and adds made-up inertias, aerodynamics over the angle of attack, gimbals and an autopilot. The template has two starting scenarios:

- `orbit`: the ascent into a 200 km orbit in six degrees of freedom, through a wind profile;
- `orbit_3dof`: the same in three degrees of freedom.

The checks:

- **The 3-DOF profile against Flukt's `launch_to_orbit.jsonc`,** to 1e-6. The drag goes in as axial and normal coefficients that add up to it, written as expressions, so this is exact.
- **JSBSim** flies the same launcher:
  - with its own rocket engines, nozzles, tanks and gimbals;
  - with the guidance and the autopilot as JSBSim systems that run at the flight computer's rate, as its J246 does;
  - with staging done by JSBSim dropping point masses and tanks.

  JSBSim leaves out the terms of the changing mass, so the check switches them off.

*Recommended.*

**What Rigg gains for it:**

- lists of stages, with the profile written from them;
- slots that are tables of a part's own mass, for the propellant's centre and inertia;
- the guidance and autopilot settings as slots, with gains as tables;
- vehicle files for the spent stages, which Rigg writes for their releases.

**As built (6 December 2026).** Choices made while building, within the decisions above, and where they differ from them:

- **Stages** are the list `stages`, whose members are found by their engine: a list's new `key`, `{name}_engine`, since a stage is several models and parts. There is one kind of stage rather than a liquid and a solid one. Its slot `thrust` is a number for a liquid engine at full thrust, or a table of the stage's burn time, `<name>_burn_time`, a stored variable that runs while the propellant flows, for a solid motor's curve or a liquid engine's throttling.
- **The phases** are a list kind's new `phases`: each stage brings four, its ignition, burn, coast and separation, which `rigg add` writes into both profiles before the phase `orbit`. With `liftoff`, `rise` and `orbit` they make each profile. The first stage burns from the pad: its engine is active in the setup, where the stack's aerodynamics are its own, and its ignition after the rise has no delay.
- **The cut-off** waits for both the apoapsis and the periapsis to reach their targets, where the decision named the apoapsis: an apoapsis alone cuts the engine off on a path that falls back. A suborbital path gives a periapsis far below the ground.
- **The fairing** is a part whose mass and inertia are its slots times a flag, `fairing_on`. An event of every phase clears the flag once the launcher is above `fairing_altitude` with the dynamic pressure below `fairing_pressure`: both, where the decision said either, since a launcher's fairing goes when the heating allows, high and in thin air.
- **Spent stages** fly with one vehicle file of the starting files, `spent_stage.jsonc`, which each separation's release names, with the stage's dry mass, propellant left, reference area and drag as its parameters. The decision had Rigg write a file for each stage; one file with parameters needs nothing written. It falls as a point mass with a tumbling stage's drag.
- **The gravity turn** follows the velocity over the ground, moved towards the velocity through the air by the slot `load_relief`. At zero angle of attack in a wind, as the decision had it, the launcher turned into the wind at low speed and off its course. The starting file raises the load relief with the dynamic pressure, from none below 10 kPa to full at 20 kPa.
- **The phase `orbit`** switches the autopilot off and zeroes its commands; the payload alone has no aerodynamics.
- **The starting scenarios** start the launcher a ten-thousandth of a degree off the vertical. On its rail Flukt keeps the body's y axis level, and with the body exactly vertical it puts that axis east whatever the azimuth, so the launcher would leave the tower rolled. `orbit` flies through a wind from the west-north-west that peaks at 40 m/s at 11 km, and `orbit_3dof` in still air. Each has its own kick and pitch program, tuned for its flight, as open-loop programs are.
- **The example launcher check** (`tests/example_launcher/README.md`) flies the example's own check case rather than `launch_to_orbit.jsonc`: the same launcher on the same program, but at the integrator's tolerances of 1e-12 rather than Flukt's defaults, so that what is left is the layout's difference. Set up by `rigg fill` alone, the design agrees with Flukt's flight of the example to 3e-10 of each quantity, at the example's integrator tolerances of 1e-12. The test allows 1e-6.
- **The JSBSim check** (`tests/jsbsim/README.md`) is as decided, with these differences. The guidance runs at every step, as Flukt evaluates it at every moment; only the autopilot runs at the flight computer's rate. The staging empties JSBSim's tanks, which hold the dry parts and the fairing as well as the propellant, rather than dropping point masses. The check has no tower, since JSBSim has none, and cuts off at an apoapsis of 300 km, which the scenario's program reaches without the tower. It compares the Mach number below 86 km only, where JSBSim's atmosphere ends. The flights agree to 21 m in height after 1200 km, most of it JSBSim's step: its rocket engine's thrust starts a step late, and the gravity turn magnifies that.
- **Found in Flukt, for Flukt** (not changed here). A controller's next run is the last run's time plus the period, so the runs drift by rounding to either side of the multiples of the period, and a recorder row at a run's time shows the commands of the run before or after it, as the rounding falls; the JSBSim check follows that clock. When a phase drops parts, Flukt keeps the vehicle's position, the centre of mass of what it was, so the stack that flies on is put 2.3 m aft of where it is at the starting launcher's first separation. And on a rail with the body exactly vertical, the body's y axis points east whatever the yaw (above).

## 20. Part 8: the template `aerostat.balloon`

Proposed on 7 December 2026, with the decisions below for review, and decided on 13 December 2026: all as recommended. Of the templates in section 2 not yet built, the free balloon is the next in the list and the smallest. `spacecraft.satellite` could come first instead. The decisions draw on:

- Flukt's `buoyancy`, `added_mass`, `drag_only` and `parachute` models (Flukt's `docs/vehicle_physics.md`), and its example `weather_balloon.jsonc`;
- ASTRA, the University of Southampton's flight planner for high-altitude balloons, open source under the BSD licence: how it fills a balloon, flies it, bursts it and brings its payload down (its source, read on 7 December 2026);
- Gallice and others, "Modeling the ascent of sounding balloons: derivation of the vertical air motion" (Atmospheric Measurement Techniques 4, 2011), on the drag of sounding balloons.

**What it covers.** A sounding balloon: a latex envelope filled with helium or hydrogen, carrying a payload on a line from the ground to the height where it bursts. The payload then comes down on a parachute. Weather services fly them twice a day with radiosondes; amateurs and schools fly them with cameras and trackers. The balloon grows as the air thins, the wind carries it, and the question is usually where it lands. It flies with Flukt's `buoyancy`, `added_mass`, `drag_only` and `parachute` models.

**1. Latex balloons only, for now.** Two other kinds of free balloon are left for a later version:

- **zero-pressure balloons**, the large polyethylene balloons of scientific ballooning. Once full, they vent gas through ducts, and they drop ballast to stay up through the night;
- **superpressure balloons**, sealed and of a fixed volume, which float for weeks at a constant density.

Their flights are set by the temperature of the gas. The sun heats it well above the air's by day, and a zero-pressure balloon sinks at sunset unless it drops ballast. That needs a thermal model of the gas and the film, with the sunlight, the Earth's infrared and convection, as NASA's BalloonAscent (Farley, 2005) and SABAT have. A later version can add one and be checked against one of them. A sounding balloon's gas is taken at the air's temperature, as ASTRA and Flukt's example take it; `docs/simplifications.md` will say how much that leaves out, from Gallice and others' model of the difference. Hot-air and solar balloons are left out for the same reason, and airships are `aerostat.airship`. *Recommended.* The other way, all three kinds now with the gas at the air's temperature plus a given excess, would fly a zero-pressure balloon through a day only as well as that excess was guessed.

**2. The gas, by its free lift.** Two slots:

- `gas_constant`: helium's 2077.1 J/(kg K) by default, hydrogen's 4124.2, or a mixture's;
- `free_lift`: the lift beyond the weight of the balloon and its payload at launch, in kilograms. Launch crews fill to it, or to the neck lift, which is the free lift plus the payload.

The mass of the gas follows. With the gas at the air's temperature and pressure, its buoyancy less its own weight is m_gas (R_gas / R_air - 1) g whatever the weather, so m_gas = (free lift + envelope + payload) / (R_gas / R_air - 1). The volume follows the gas law, V = m_gas R_gas T / p, at each moment. The net lift therefore stays the free lift all the way up, while the balloon grows. Gas lost through the latex is left out. *Recommended*: the free lift is what a launch is filled to, and needs no weather. The other way, the gas's mass or volume, depends on the temperature and pressure where the balloon is filled.

**3. The envelope and its burst.** The slots `envelope_mass` and `burst_diameter` are as the makers give them. The balloon bursts when the diameter of a sphere of its volume reaches the burst diameter. After the burst the gas is gone, and a fraction of the envelope stays on the line, `remains_fraction`, as in ASTRA. The latex's own pressure, which keeps the gas a little above the air's, is left out. Burst diameters scatter from flight to flight. ASTRA draws them from a Weibull distribution fitted to flights; here the burst diameter is a parameter with an uncertainty, which Monte Carlo studies draw. *Recommended.*

**4. Drag and added mass.** The balloon's drag coefficient `cd` is a table of the Reynolds number, on the area of a sphere of its volume. Sounding balloons pass through the drag crisis as they climb, where the coefficient of a sphere falls steeply. Gallice and others found this in flights, and ASTRA takes the coefficient from 0.425 below a Reynolds number of 3.3e5 to 0.225 above 3.7e5. The Reynolds number is a variable of the template's layout: the air's density, the air's speed past the balloon and its diameter, over the air's viscosity. Flukt has no viscosity, so the layout writes it by Sutherland's law as the US Standard Atmosphere 1976 gives it. The payload's drag is a drag area, `payload_drag_area`. The balloon carries air with it: an added mass along each axis of `added_mass_coefficient` times the air it displaces, a half for a sphere. *Recommended.* A constant coefficient, as Flukt's example has, is a table of one value.

**5. One body.** The balloon, the line and the payload fly as one rigid body, with every force at its centre of mass. The template flies no attitude, and the payload does not swing or spin under the balloon. That would need the line as a pendulum, which Flukt does not have; Flukt's parachute and its load are one rigid body too. The flight is in six degrees of freedom, which Flukt's added mass needs, and with no moments the attitude stays as it starts. *Recommended.*

**6. The descent.** At the burst, or at a cut-down, the payload comes down on its parachute. This is Flukt's `parachute`, with the slots `parachute_drag_area` and `parachute_fill_time`. A cut-down releases the whole balloon when the time or the altitude reaches the scenario's `cut_down_time` or `cut_down_altitude`, none by default; amateur flights use one to end early. The flight ends on the ground, the scenario's `run.terrain`. *Recommended.*

**7. The wind and the air from a sounding.** A balloon goes where the wind takes it, so the wind is the input that matters most. `rigg import` gains a scenario as a target. A CSV file of a sounding or a forecast at one place gives heights, the wind's speed and direction or its north and east parts, and if it has them, the temperature and the pressure. Rigg writes:

- the scenario's wind, as tables of the altitude in Flukt's `ned` wind;
- the scenario's air, as Flukt's `custom` atmosphere, with the standard atmosphere above the sounding's top, as ASTRA does.

The units are converted as for slots: knots, feet, hectopascals, degrees Celsius. The wind then changes with height only, not with place or time. Forecasts in four dimensions, such as the GFS forecasts that ASTRA downloads, are left for later. *Recommended*: the starting scenario's made-up wind is no use for a real flight, and a rocket's launch can use a sounding as well.

**8. Warnings,** as the rocket's, with limits that the extension's `warnings` can change:

- a free lift too small for the balloon to rise;
- with `rigg check --run`, an ascent too slow or too fast: the mean rate to the burst, between 3 and 8 m/s by default;
- with `rigg check --run`, a landing faster than 6 m/s by default.

*Recommended.*

**9. Starting files and checks.** The starting balloon is made up: a 1000 g balloon lifting a 1.5 kg payload, filled to rise at about 5 m/s. The template has two starting scenarios:

- `flight`: from a launch site through a made-up wind profile, to the burst and the landing;
- `landing_area`: a Monte Carlo study of the same flight, over the free lift, the burst diameter, the drag, the parachute and the strength of the wind, for the area where the payload lands.

The checks:

- **Flukt's example `weather_balloon.jsonc`**, set up in the template by `rigg fill` alone, against Flukt's flight of the example, to 1e-6, as parts 6 and 7 checked theirs.
- **ASTRA** flies the same balloon through the same sounding:
  - with ASTRA's own drag curve, filled into `cd` as a table, and its parachute;
  - Flukt with ASTRA's air and wind, sampled from ASTRA's smoothing spline of the sounding;
  - with ASTRA's constant gravity of 9.81 m/s^2;
  - without the added mass, which ASTRA leaves out.

  ASTRA moves the balloon with the wind exactly, and adds up its drift in steps of 3 s; Flukt flies it through the air. The check shows how much these differences move the landing. ASTRA has not changed since 2021 and was tested on older versions of Python, so the check runs it in an environment of its own. Its results are kept with the tests, so that the tests need neither ASTRA nor that environment.

*Recommended.*

**What Rigg gains for it:**

- `rigg import` of a sounding into a scenario's wind and air;
- the warnings of the free lift, the ascent rate and the landing speed;
- uncertainties on the free lift, the burst diameter, the drag and the parachute.

**As built (13 December 2026).** Choices made while building, within the decisions above, and where they differ from them:

- **The air is the vehicle's input.** A vehicle file reads only its own variables and inputs, so the gas law's temperature and pressure are the required inputs `air_temperature` and `air_pressure`, which every scenario gives as `atmosphere.temperature` and `atmosphere.pressure`. The cut-down is two inputs with a default of never, `cut_down_time` and `cut_down_altitude`.
- **The gas's mass** is a variable, `(lift_factor * free_lift + envelope_mass + payload_mass) / (gas_constant / 287.0530720470647 - 1)`, with Flukt's gas constant of air, and the volume `gas_mass * gas_constant * air_temperature / air_pressure`. The vehicle's mass keeps the payload, the fractions `envelope_left` and `gas_left` of the envelope and the gas, which the descent's phases set.
- **The phases** are `ascent`, which ends at the burst diameter or at a cut-down; `descent`, after the burst, with the envelope's remains; and `cut_down`, based on it, without the envelope. Each turns the buoyancy, the balloon's drag and the added mass off and opens the parachute. The payload's drag, `payload_drag_area`, stays on in both; on the way down it stands for the payload alone, since the parachute has its own drag area.
- **The uncertainties** are factors, as the rocket's are: `lift_factor` (3 %), `burst_factor` (8 %), `cd_factor` and `parachute_factor` (10 % each). The burst diameter's spread is a normal distribution, not ASTRA's Weibull, since Flukt's parameters draw from normal, truncated normal and uniform distributions.
- **The warnings** read the flights through a new part of the report of `rigg check --run`: the start and end of each named phase, and the state at the end. `free_lift` warns at zero or less; `ascent_rate` takes the mean rate over the phase `ascent`, and warns too of a flight that ends before the phase does, as a balloon that floats; `landing_speed` takes the speed at the end on the ground.
- **The sounding** is a CSV or whitespace-separated table, read by its headings or by named columns, with a line of units under the headings if it has one. Its variables are `wind_north`, `wind_east`, `sounding_pressure` and `sounding_temperature`, since a scenario's variables share one namespace with the vehicle's, where `air_pressure` and `air_temperature` already are. The tables are in files beside the scenario, `data/<id>_<quantity>.csv`, unless they are ten points or fewer. The air is joined above the sounding's top to the US Standard Atmosphere 1976 by the hydrostatic equation, with the sounding's offset from the standard's temperature fading over 10 km, to 86 km; above that the tables hold their last values. The wind holds its values above the sounding's top and below its bottom. A sounding needs the wind or the air; with only one, the scenario's other stays as it was.
- **The weather balloon check** (`tests/weather_balloon/README.md`) is as decided. Set up by `rigg fill` alone, the design agrees with Flukt's flight of the example to 1.5e-11 of each quantity. The test allows 1e-6.
- **The ASTRA check** (`tests/astra/README.md`) is as decided, with these choices. It flies over Flukt's flat Earth, since ASTRA's drift is in metres over a flat Earth. It fills the gas constant with Flukt's gas constant of air times ASTRA's ratio of the molar masses, which gives ASTRA's mass of gas for the free lift. Its one change by hand is ASTRA's viscosity, which differs from the template's. The sounding is made up, a summer's day with a jet and easterlies above, and ASTRA's air and wind come from ASTRA's own splines of it, which smooth it by up to 6 hPa and 4.8 K; `rigg import` puts them in. The altitudes agree to 16 m in 33 km, and the landings to 541 m in 63 km, 25 m when Flukt bursts where ASTRA's flight turns.
- **Found in ASTRA** (not Flukt's, and not changed). ASTRA bursts its balloon inside the function its integrator calls for the rate of change, the first time the integrator tries a moment past the burst, and goes on from the last moment it kept: its flight turns 263 m below the burst diameter, and it reports the altitude it tried, 360 m above where its flight turns. Its descent's weight counts the envelope's remains as a fraction of the payload, its mass as a fraction of the balloon. Right after the burst its parachute pulls the payload up for half a second.
- **Found in Flukt, for Flukt.** Nothing new. Rigg was then still built against Flukt 0.2.0. Flukt's main branch was at 0.5.0, with changes to the format, such as the buoyancy model's `center` renamed `center_of_buoyancy` in 0.4.0, so moving to it was a decision of its own. *Changed on 14 December 2026: Rigg is built against Flukt 0.5.1 (section 13).*

## 21. Part 9: the template `spacecraft.satellite`

Proposed on 14 December 2026, with the decisions below for review, and decided the same day: all as recommended. Of the templates in section 2 not yet built, the satellite covers what no other template does: an orbit, and an attitude held by control rather than by fins or by its own weight. `aerostat.airship` is close to the balloon, and can follow. The decisions draw on:

- Flukt 0.5.1, which part 9 builds on:
  - the `plates`, `reaction_wheel`, `magnetic_dipole`, `gravity_gradient` and `sunlight` models, the vehicle's rotors, and the `magnetometer` and `pid` controllers (Flukt's `docs/spacecraft.md`, `docs/orbits.md`, `docs/sensors.md`);
  - its attitudes and rates relative to the local orbit frame, new in 0.4.0;
  - its example `cubesat_detumble.jsonc`;
- Basilisk, the astrodynamics framework of the University of Colorado Boulder's AVS Laboratory, open source under the ISC licence, with wheels for Windows on PyPI (`bsk`):
  - its flight software for pointing: `hillPoint`, `inertial3D`, `mrpFeedback` and `rwMotorTorque`;
  - its reaction wheels and torque rods;
- Schaub and Junkins, *Analytical Mechanics of Space Systems*, chapter 8, on attitude control with modified Rodrigues parameters.

**What it covers.** A satellite in orbit around the Earth, from a CubeSat to a small satellite of a few hundred kilograms, whose attitude is the question:

- after it leaves the launcher, tumbling, its magnetorquers slow it down;
- reaction wheels then point it at the Sun, at the Earth or in a fixed direction in space, and hold it there against the push of sunlight and air and the pull of gravity;
- the magnetorquers unload the momentum the wheels gather.

The orbit is the scenario's: Flukt's gravity fields, atmospheres, the Sun and the Moon, which Flukt's own validation checks against Orekit. The questions are usually how long the detumbling takes, how well the satellite points, and whether the wheels saturate.

**1. Attitude control, without propulsion.** Several things are left for a later version:

- thrusters, for manoeuvres, station-keeping and attitude control. Many small satellites have none, and they bring propellant, plumes and a mass that changes; a later `spacecraft.propelled` can add them;
- flexible arrays and antennas, fuel slosh, and the wheels' imbalance and jitter;
- passive stabilisation by spin, a gravity-gradient boom or a permanent magnet.

A satellite with magnetorquers and no wheels flies the detumbling and nothing after it. *Recommended.* The other way, thrusters now as a second list, would make the part twice as large for satellites that are the smaller share.

**2. One rigid body of fixed mass.** The slots `mass`, `inertia` (three moments and three products, about the centre of mass, in the body axes) and `center_of_mass` (from the body's reference point, the centre of the bus). The rotors of the wheels are part of the inertia, as Flukt takes them. *Recommended.*

**3. The surfaces, as Flukt's plates, given directly.** Sunlight, the Earth's albedo and infrared, and drag push on the satellite's surfaces. Their moments are the disturbances that the control holds against and that fill the wheels with momentum. Flukt's `plates` model gives all three, with their moments:

- a plate's area, normal, position and optical properties are numbers in the model's list, not definitions, so they cannot be slots. The surfaces are the plates themselves, under the model `surfaces`;
- the starting satellite's bus is a box of six plates, and its arrays two plates back to back;
- the arrays may turn about an axis, by an angle that follows the Sun: an expression of the Sun's direction in the body axes, which the template writes;
- `rigg import --plates` reads a CSV file of plates, one row each, in the units and from the origin given, as for positions in other tables;
- the rules ask for the model `surfaces`, linked to the `sunlight` model.

Since the plates are numbers, a Monte Carlo study cannot vary them. A later version of Flukt could let a plate's properties be expressions; that is Flukt's to decide, and part 9 does not ask for it. *Recommended.* The other way would be a method that writes the plates from a box's sizes and its arrays, as part 4's methods write tables. That puts a layer between the user's numbers and the file, for shapes that are seldom a single box.

**4. Reaction wheels as a list.** `rigg add <vehicle file> wheel <name>` adds a wheel. It is a rotor of the vehicle, with a `reaction_wheel` model, and these slots:

- its axis in the body frame;
- its inertia;
- its largest torque and its top speed;
- its viscous and Coulomb friction.

The control's torque is shared among the wheels by the minimum-norm inverse, as Basilisk's `rwMotorTorque` shares it. Each wheel takes `a_i^T (sum of a_j a_j^T)^-1 T`, with `a_i` its axis. The sum is a matrix of the wheels' axes, and the template writes its inverse as expressions. Lists gain **sums**: variables that each member adds a term to, which `rigg add` and `rigg remove` keep up to date. That covers three wheels along the axes, four in a pyramid, or any other set that spans the three axes. *Recommended.* The other way, the layouts as fixed choices of three or four wheels, is simpler but shuts out the others, and the sums serve later lists too.

**5. Magnetorquers.** Three torquers along the body axes, one `magnetic_dipole` model, with the slot `torquer_max_dipole` (A m^2). A second `magnetic_dipole` model carries the residual dipole of the electronics, the slot `residual_dipole`. *Recommended.*

**6. What the control knows.** The two laws know the attitude differently:

- **The detumbling** reads Flukt's `magnetometer`, as real satellites and Flukt's example do. Its errors are slots: rate, noise density, bias and resolution.
- **The pointing** reads the true attitude and rates, without a star tracker, gyroscopes or a filter. This is as `rocket.guided` steers by the true state. A filter is the user's own, as a controller of theirs.

`docs/simplifications.md` will say what perfect knowledge leaves out. *Recommended.* The other way, the pointing on the star tracker's and the gyroscopes' samples, adds their noise without the filter that real flight software puts between them and the control, so it is not more realistic.

**7. The modes, as phases.** One profile, `mission`, with these phases:

- **`detumble`**: the B-dot law, `m = -k dB/dt`, on the magnetometer's samples, within the torquers' saturation. As in Flukt's example, it is a `pid` controller with only a derivative gain on each axis. The wheels are idle. It ends when the body's rate falls below the slot `detumbled_rate`.
- **`sun`**: the arrays' normal at the Sun, for power, until the scenario's time `nadir_time`. The rotation about the Sun's direction is held by a second axis.
- **`nadir`**: body z at the Earth's centre and body y against the orbit's angular momentum, which is Flukt's local orbit frame. Three angles of the slot `nadir_offset` turn it.

A scenario may give a fixed attitude in space instead, the phase `inertial`, by three angles.

The pointing law in each pointing phase is the MRP feedback of Schaub and Junkins, which Basilisk's `mrpFeedback` implements: `L = -K sigma - P delta_omega + omega x (I omega + h)`, with terms for the target's own turning. Here:

- `sigma` is the attitude's error to the target as modified Rodrigues parameters, written as expressions from the body's attitude matrix and the target's, by Shepperd's method;
- `delta_omega` is the rate's error;
- `h` is the wheels' momentum.

The gains `K` and `P` and the flight computer's rate are slots, with an integral term as an option. One `pid` controller per axis gives the torque, with `sigma` as its measurement and the rest as its feedforward.

The magnetorquers unload the wheels at the same time, by the cross-product law `m = k (h x B) / |B|^2`, with the slot `unload_gain`.

*Recommended.* The other way, a controller on the three Euler angles to the target, is simpler. But it fails far from the target and is not what flight software does.

**8. Starting files.** The starting satellite is made up: a microsatellite of 50 kg in a sun-synchronous orbit at 550 km. It has:

- a bus of 0.5 by 0.5 by 0.6 m;
- two arrays of 0.5 m^2 each, which turn about body y to follow the Sun;
- four wheels in a pyramid, and torquers of 5 A m^2.

It has three starting scenarios:

- **`deployment`**: from separation, tumbling at 5 deg/s, through the detumbling and the Sun's pointing to the Earth's, over four orbits;
- **`nadir_day`**: a day of pointing at the Earth with every disturbance: NRLMSISE-00 with a given solar flux, so that it needs no file; the Sun and the Moon; the plates; the gravity gradient and the residual dipole. It shows the error and the wheels' momentum, which the torquers keep down;
- **`detumble_study`**: a Monte Carlo study of the detumbling time, over the tumble, the inertia, the torquers and the residual dipole.

**9. Warnings**, with limits that the extension's `warnings` can change:

- `wheel_axes`: the wheels do not span the three axes, by the determinant of the sum of `a a^T`;
- with `rigg check --run`, `wheel_speed`: a wheel faster than 80 % of its top speed;
- with `rigg check --run`, `detumble_time`: the detumbling longer than three orbits, or never ending;
- with `rigg check --run`, `pointing_error`: an error above 1 degree in a pointing phase, after its first `settle_time` (10 minutes by default).

*Recommended.*

**10. Checks.**

- **Flukt's example `cubesat_detumble.jsonc`.** It is set up in the template by `rigg fill`, with no wheels and plates of no area, and flown in its scenario against Flukt's flight of the example, to 1e-6, as parts 6 to 8 checked theirs. The flight stays in the phase `detumble`.
- **Basilisk** flies the starting satellite from `deployment`, from the tumble to pointing at the Earth:
  - with Basilisk's own spacecraft, reaction wheels, torque rods, gravity gradient, and facets for sunlight and drag;
  - with Basilisk's own flight software for the pointing: the target from `hillPoint` (or `inertial3D`), the law from `mrpFeedback` and the wheels' share from `rwMotorTorque`, so that the law is checked against another implementation as well;
  - with the B-dot law and the unloading written as Python modules of Basilisk's, since Basilisk has neither in the same form.

  The environment is the same where both have it:
  - gravity: a point mass with J2;
  - the magnetic field: a dipole along the Earth's axis in both, so that the field does not depend on how each program turns the Earth;
  - the air: an exponential atmosphere, in Flukt as a `custom` one;
  - the Sun, with its shadow.

  Basilisk runs in an environment of its own, and its results are kept with the tests, so that the tests need neither Basilisk nor Python. Where the two differ, the check finds out why, as the earlier checks did.

*Recommended.*

**What Rigg gains for it:**

- lists whose members add terms to the template's sums;
- `rigg import --plates`, for surfaces in other units and from another origin;
- attitude errors as modified Rodrigues parameters, written as expressions;
- the warnings of the wheels' axes and speed, the detumbling time and the pointing error.

**As built (14 December 2026).** Choices made while building, within the decisions above, and where they differ from them:

- **The rates of the flight computer are numbers.** A Flukt controller's rate is a number, not an expression, so the magnetometer's rate and the flight computer's are numbers in the vehicle file, twice a second and once, not slots. The rules ask only that they are numbers.
- **The magnetometer is the controller `mag`.** A Flukt controller reads the sensors as they were before the controllers due at that moment ran, so the torquers, once a second, read the magnetometer's sample of half a second before. The B-dot law's change is that between the samples the torquers read.
- **The unloading reads the magnetometer** too, not the true field. It is the torquers' feedforward, `m = k (h x B) / |B|^2`, with the B-dot law's gain set to zero by the variable `bdot_on` in the pointing phases.
- **The wheels' momentum is a sum** of the list of wheels, `wheels_hx`, `wheels_hy` and `wheels_hz`, beside the six sums of a a^T. A list's `sums` are variables of a term for each member, `0` with none, which `rigg add` and `rigg remove` keep up to date and `rigg check` checks. The pointing law, the unloading and the records read the sums, so the recorders of the starting scenarios name no wheel, and stay valid when wheels are added or taken out.
- **The attitude at the Earth** is the local orbit frame turned by three slots, `nadir_yaw`, `nadir_pitch` and `nadir_roll`, 3-2-1 angles. The fixed attitude in space is three inputs, `inertial_yaw`, `inertial_pitch` and `inertial_roll`, from the time `inertial_time`.
- **The Sun's target** is body -z at the Sun, where the arrays' cells face at an angle of zero, and body y as near the inertial frame's z axis as it can be. The arrays turn about body y by `array_angle`, from the Sun's direction in body axes.
- **The plates** are two models, both linked to `sunlight`: `surfaces`, fixed to the body, and `arrays`, which turn. The rules ask for both. A satellite without arrays that turn keeps one plate of zero area in `arrays`, since Flukt's plates model needs one plate.
- **An object left empty goes.** Removing the last wheel leaves the vehicle's `rotors` empty, which Flukt does not take, so `rigg remove` takes out an object it leaves empty, other than the list's own.
- **The pointing law's inertia** is the slots', without `inertia_factor`: the factor's spread in a Monte Carlo study is the inertia the control does not know.
- **`nadir_day`** takes the Earth's albedo and infrared on its plates, on Flukt's grid of the Earth at 20 degrees (`earth_resolution` 0.35 rad), which keeps the day's flight quick.
- **The warnings** read the flights through new parts of the report of `rigg check --run`: `maxima`, the largest size of each variable a warning names, in the phases it names, noted a step at a time; and `orbit`, the period of the orbit the flight starts on. A warning's `list` names the template's list of wheels, which `rigg` checks is one of the template's.
- **The CubeSat check** (`tests/cubesat/README.md`) is as decided. Set up by `rigg remove`, `rigg fill` and `rigg import --plates`, the design detumbles as Flukt's example to 1.2e-12 of each quantity. The test allows 1e-6.
- **The Basilisk check** (`tests/basilisk/README.md`) is as decided, with these choices. It flies from the tumble to the Earth's pointing in 10000 s, the detumbling ending at 4000 s, a whole second where Basilisk's flight software runs, rather than at the detumbled rate. Flukt's Earth turns about the inertial z axis at a constant rate (`run.earth_orientation: "simple"`), along which Basilisk's dipole and J2 lie. The arrays have no area, the magnetometer is perfect, and the wheels have no friction: Basilisk's viscous friction acts on another speed than Flukt's once Basilisk flies Flukt's equation for the wheels. The Sun is where Flukt's ephemeris puts it. With Flukt's equation for the wheels, the two agree to 2.3e-5 of the rates in the tumble, all of it Basilisk's step, and to 1.3e-9 rad/s at the Earth. With Basilisk's own wheels, the tumble differs by a percent, which the pointing takes out.
- **Found in Flukt, for Flukt** (not changed here). Flukt's `reaction_wheel` turns a wheel by `Js dW/dt = T - friction`, with W its speed relative to the body, and leaves out the body's angular acceleration about its axis, `-Js a . dw/dt`. So the wheel turns with the body when the body's rate about its axis changes, as if its motor held it, and the body answers the motor as if its inertia about the wheel's axis were larger by the wheel's: 8.5e-5 of the starting satellite's about z. The Basilisk check shows what it does to a flight, and `docs/simplifications.md` says so.

## 22. Part 10: the template `aerostat.airship`

Proposed on 15 December 2026, with the decisions below for review. It is the last template of section 2's first set, and close to the balloon of part 8: buoyancy and the air the hull carries along, now with a hull that has a shape, fins and engines. The decisions draw on:

- Flukt 0.5.1:
  - its `buoyancy`, `added_mass`, `coefficients`, `propeller` and `moment` models, and its rotors, whose axes may be expressions (Flukt's `docs/vehicle_physics.md`);
  - its example `airship.jsonc`;
- the templates `aircraft.tables` and `aircraft.propeller`: their shared airframe, their propeller and engine, and Rigg's lists;
- Lamb, *Hydrodynamics*: the added mass of a prolate spheroid, and the motion of a liquid that fills an ellipsoidal vessel;
- Munk, "Aerodynamic forces on airship hulls" (NACA Report 184, 1924), on the moment of the added mass;
- Fossen, *Handbook of Marine Craft Hydrodynamics and Motion Control* (2021), and his Python Vehicle Simulator, open source under the MIT licence, which writes the same equations for ships and underwater vehicles;
- JSBSim's airships, the Zeppelin NT and the Submarine Scout, with their gas cells, their ballonets and Anders Gidenstam's model of the added mass.

**What it covers.** A powered airship, non-rigid or semi-rigid: an envelope of helium or hydrogen with ballonets of air inside it, fins with an elevator and a rudder, and a gondola with engines whose propellers may tilt. It weighs about as much as the air it displaces, so four things that hardly matter for an aeroplane set its flight:

- the buoyancy carries almost all of its weight. It flies a little heavy, and the hull's lift carries the rest;
- the air the hull sets moving is a large part of its inertia. It also turns the hull broadside to the flow, by Munk's moment, which the fins must overcome;
- the centre of mass hangs below the centre of buoyancy, which rights it in pitch and roll like a pendulum;
- as it climbs, its gas expands and its ballonets blow air out, up to the pressure height, where they are empty.

The questions are usually how it trims and turns, how high it may go, and how far and how long it flies on its fuel.

**1. Non-rigid and semi-rigid airships, in the air.** Several things are left for a later version:

- the ground: mooring to a mast, and landing and taking off on the gondola's wheel. A later version can take the contact points of `aircraft.propeller`;
- valving gas above the pressure height, and dropping ballast. The template warns when a flight climbs past the pressure height instead (item 9);
- gas warmer than the air in sunshine (superheat), as for the balloon (section 20);
- rigid airships with many gas cells, and envelopes that bend.

A hybrid airship, whose hull lifts like a wing, fits as far as its tables describe it. Gusts are left out too. Flukt's buoyancy and added mass take the air as steady, so in a gust they leave out the push of the accelerating air on the hull: 0.1 g of the displaced air for a gust that grows by 1 m/s in a second (Flukt's `docs/simplifications.md`). The template's scenarios fly in steady winds, and `docs/simplifications.md` will say so. Adding the air's acceleration would be Flukt's to decide. *Recommended.* The other way, the gas a given number of degrees warmer than the air, adds a slot whose value changes through the day.

**2. The masses, from the shared airframe.** The template includes the airframe that `aircraft.tables` and `aircraft.propeller` share (section 18):

- the empty airship, with its mass, centre and inertia: the envelope, the gondola, the fins, the engines, the crew and the load, without the gas, the ballonets' air and the fuel;
- its fuel, which the engines burn.

Three more parts are the template's own:

- **the gas**, at the centre of buoyancy. In translation it moves with the hull. In rotation it does not turn as a solid would. A fluid that fills an ellipsoid resists turning about a transverse axis with `((a^2 - b^2) / (a^2 + b^2))^2` times a solid's inertia, with `a` and `b` its half length and half diameter, and not at all about the axis of a round hull (Lamb). For a hull 3.7 times as long as it is wide, that is three quarters;
- **the ballonets' air** (item 3);
- **the ballast** (item 4).

*Recommended.* The other way, the user's inertia with the gas in it, leaves the user to work out a fluid's inertia, and gives the ballonets' air none.

**3. The ballonets keep the envelope full.** The envelope's volume is a slot, `envelope_volume`. The buoyancy is the weight of the air it displaces, at the centre of buoyancy, the slots `buoyancy_station` and `buoyancy_waterline`. The gas's volume follows the gas law at the air's temperature and pressure, `V_gas = m_gas R_gas T / p`. The ballonets hold the rest of the envelope, with air at the air's density: `m_air = rho (V_envelope - V_gas)`.

There are two ballonets, fore and aft, with their centres as slots. An input, `ballonet_trim`, gives the share of the air in the forward one, which trims the pitch as pilots do.

Since `rho V_gas = m_gas R_gas / R_air` whatever the weather, the airship's static heaviness stays the same as it climbs, until the ballonets are empty at the pressure height. Above it the template keeps the ballonets empty and all the gas in the envelope, without valving any; the warning `pressure_height` says so. The envelope's pressure above the air's, a few hundred pascals, is left out.

*Recommended.* The other way, a fixed mass, as Flukt's example has, is right at one height only.

**4. The gas by its pressure height, the ballast by the heaviness.** These are the numbers a crew works with. Three slots:

- `gas_constant`: helium's 2077.1 J/(kg K) by default, or hydrogen's 4124.2;
- `pressure_height`: the height where the ballonets would be empty, in the US Standard Atmosphere 1976. Crews fill the envelope to it. The gas's mass follows: the envelope's volume of gas at that height's pressure and temperature;
- `heaviness`: the weight beyond the buoyancy at the start, in kilograms, positive when heavy. Crews weigh off to it with ballast.

Below the pressure height the heaviness does not depend on the weather (item 3). So the ballast follows from the slots alone: `ballast = heaviness - empty - fuel + m_gas (R_gas / R_air - 1)`. As the fuel burns, the airship grows lighter by its mass.

*Recommended.* The other way, the gas's mass and the ballast as slots, leaves the user to find the heaviness and the pressure height.

**5. The added mass, by Lamb's coefficients.** Flukt's `added_mass`, about the centre of buoyancy, with the displaced air `rho V`:

- along the hull `k1 rho V`, across it `k2 rho V`, and in pitch and yaw `k' rho V (a^2 + b^2) / 5`. Here `a` and `b` are half the slots `hull_length` and `hull_diameter`;
- the coefficients are slots, `added_mass_axial`, `added_mass_transverse` and `added_mass_rotational`. By default they are Lamb's for a prolate spheroid of the hull's length and diameter, written as expressions. For Flukt's example, 50 m long and 12.5 m wide, they are its 0.082, 0.860 and 0.608;
- there is none in roll, and none for the fins, as in Flukt's example.

*Recommended.* The other way, the whole six-by-six matrix as slots, suits an added mass from a panel code, which few users have; the coefficients take such numbers too.

**6. The aerodynamics, from the shared airframe, without Munk's moment.** The coefficients are the airframe's sums of terms:

- drag, side force and lift in the wind axes, and the moments in the body axes, with JSBSim's signs;
- `rigg import` and `rigg fill` work as for the aircraft;
- the reference area is the volume to the power 2/3, and the reference span and chord are the hull's length, as is usual for airships;
- the controls are an elevator and a rudder. The four surfaces of an X tail mix into them through the terms.

Munk's moment comes from the added mass (item 5), so the tables must leave it out, as Flukt's example's do. Tables from a wind tunnel hold it, because the tunnel measures the steady moment of the whole hull. A slot, `tables_include_munk`, says which kind the tables are. At 1, a `moment` model takes the steady Munk moment back out, with the added mass's own coefficients: `dCm = -2 (k2 - k1) V / (S c) sin(alpha) cos(alpha) cos(beta)^2`, and the yawing moment likewise.

Damping terms measured by oscillating a model hold some of the added mass too. The template takes them as the hull's viscous damping and the fins', as Flukt's example does, and `docs/templates.md` will say so.

*Recommended.* The other way, leaving it to the user, doubles a destabilising moment whenever a tunnel's tables go in unchanged.

**7. Engines as a list.** `rigg add <vehicle file> engine <name>` adds an engine, on a rotor at its position, drawing on the shared fuel. It has:

- the propeller of `aircraft.propeller`: thrust and power coefficients over the advance ratio and the blade pitch, at a fixed pitch or with JSBSim's constant-speed governor;
- its engine: the power and the fuel flow as tables of the speed, the altitude and the throttle.

There are two kinds:

- **`fixed`**: the propeller pulls along a fixed axis;
- **`vectored`**: the propeller turns about the body's y axis by a vector angle, from forward to up, as many airships' engines do. The rotor's axis is then an expression of the angle, which Flukt takes (tried on its example).

Each engine's throttle and vector angle are slots of its own, filled with the shared inputs `throttle` and `vector_angle`, so that a scenario may also move one engine alone. The engines sit on the gondola, away from the tail, so the propeller's slipstream over the fins is left out.

*Recommended.* The other way, a fixed set of two engines, shuts out a third at the stern, as on the Zeppelin NT.

**8. Starting files.** The starting airship is made up:

- an envelope 52 m long and 14 m wide, holding about 5300 m^3, filled with helium to a pressure height of 1500 m;
- two ballonets, and four fins in a cross;
- a gondola below with two vectored engines;
- about 100 kg heavy at the start, cruising at about 18 m/s.

It has two starting scenarios:

- **`flight`**: trimmed in level flight at 500 m; a turn on the rudder; a climb to 1200 m with the engines tilted up, below the pressure height, the ballonets blowing air out; and back down;
- **`patrol`**: a Monte Carlo study of a patrol that holds its height and heading in a steady wind, by PID controllers on the elevator and the rudder, until the fuel is down to a reserve. It shows how far and how long the airship flies, over the drag, the heaviness, the fuel flow and the wind.

**9. Warnings**, with limits that the extension's `warnings` can change:

- `pendulum`: the centre of mass not below the centre of buoyancy at the start, which leaves the airship without its righting moment;
- `ballast`: a ballast below zero, when the airship is heavier than the heaviness asked for even without ballast;
- with `rigg check --run`, `pressure_height`: a flight above the pressure height, where the ballonets are empty and gas would be valved;
- with `rigg check --run`, `dynamic_pressure`: a dynamic pressure above the envelope's pressure, the slot `envelope_pressure`, 400 Pa by default, where the nose would dent.

*Recommended.*

**10. Checks.**

- **Flukt's example `airship.jsonc`.** It is set up in the template by `rigg fill`, and flown against Flukt's flight of the example, to 1e-6, as parts 6 to 9 checked theirs. Two things need care:
  - the example's coefficients are in the stability axes, so the check fills the wind axes' slots with them turned through the sideslip, which is exact;
  - the example has no ballonets and lumps its masses together. So the check fills the gas to a pressure height below the flight, and gives the empty airship the example's mass and inertia less the gas's.
- **Fossen's Python Vehicle Simulator** flies the starting airship from the trimmed cruise of `flight` through its turn:
  - its `m2c` gives the forces of the rigid body's and the added mass's motion, Munk's moment among them, with every term kept. (Its REMUS 100 drops some of them, which can destabilise a model without enough damping.) Its `gvect` gives the weight and the buoyancy, its `Hmtrx` moves the mass matrices to the centre of buoyancy, and Lamb's coefficients come from the hull's length and diameter as in its REMUS 100;
  - the aerodynamics and the propellers are forces from the same tables, written in Python, at each step;
  - it flies in Fossen's world: still air of one density over a flat Earth that does not turn, with one gravity. Flukt flies that too, as in the ASTRA check. The fuel's flow and the ballonets' air are held, since Fossen's masses are fixed.

  Fossen steps forward by Euler's method. The check integrates his equations with SciPy instead, to a tolerance that leaves the comparison to the models. His simulator is not on PyPI, so the check installs it from GitHub into an environment of its own. Its results are kept with the tests, so that the tests need neither it nor Python.

*Recommended.* The other way is JSBSim, which flies airships with its own gas cells and ballonets. Its added mass, Gidenstam's model in a system file, is simpler than Flukt's:
- it takes the accelerations of the step before;
- it leaves out the coupling of the rotation with the flow;
- it puts Munk's moment in the aerodynamics.

A check against it would measure those choices more than the template, and JSBSim's propellers were checked in part 6. It could follow as a second check, flown both with Gidenstam's model and with Flukt's terms written for JSBSim, as the Basilisk check flew both kinds of wheel.

**What Rigg gains for it:**

- engines as list members of two kinds, with thrust that tilts;
- the ballonets' air, the ballast and the gas's inertia as a fluid's, written as expressions;
- Lamb's coefficients as defaults;
- the correction for Munk's moment in tables that hold it;
- the warnings of the pendulum, the ballast, the pressure height and the dynamic pressure.
