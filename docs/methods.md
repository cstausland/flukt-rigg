# Methods

A template's slots are usually filled with tables you already have (`docs/user_guide.md`). For a design that has none yet, Rigg can compute them with a method from a description of the vehicle: for a rocket, its parts, its fins, what is inside it and its motor. The description, the inputs, lives in the vehicle file's extension `flukt.rigg`, and `rigg generate` runs the methods on it and writes what they give as ordinary Flukt tables. A design can mix the two: the normal force from a wind tunnel, the rest from the methods.

```
rigg new my_rocket --template rocket.passive_axisymmetric
rigg inputs my_rocket/vehicle.jsonc --example
rigg generate my_rocket/vehicle.jsonc
rigg check my_rocket/scenarios/launch.jsonc --run
```

`rigg inputs --example` writes the template's example inputs into the vehicle file, with the motor file they name, to edit into your own rocket. `rigg inputs` shows what the inputs describe, and whether they are complete for each method. `rigg generate` runs the methods and fills the slots; `rigg check` says afterwards whether what they wrote is still up to date with the inputs.

The methods are established handbook methods, the ones OpenRocket and RocketPy use, and they hold where those hold: for slender rockets at small angles of attack, below Mach 0.8. `docs/simplifications.md` says what each leaves out and how much it matters, and `docs/validation.md` compares them with RocketPy and OpenRocket.

## The inputs

The inputs of `rocket.passive_axisymmetric` describe the rocket from its nose tip aft. Every length is in metres, measured aft of the nose tip; every quantity may also be given with a unit, as Flukt takes them: `{"value": 55, "unit": "cm"}`.

```jsonc
"extensions": {
  "flukt.rigg": {
    "template": "rocket.passive_axisymmetric",
    "version": 2,
    "inputs": {
      "body": [
        { "type": "nose", "shape": "ogive", "length": 0.45, "diameter": 0.15,
          "material": "fibreglass", "thickness": 0.003 },
        { "type": "tube", "length": 1.4, "material": "fibreglass", "thickness": 0.003 }
      ],
      "fins": { "count": 4, "root_chord": 0.25, "tip_chord": 0.1, "span": 0.14, "sweep": 0.12,
                "position": 1.58, "thickness": 0.005, "profile": "rounded", "material": "fibreglass" },
      "masses": [
        { "name": "payload", "mass": 9.0, "position": 0.6, "length": 0.3, "diameter": 0.14 }
      ],
      "motor": { "file": "motors/example.eng", "position": 1.85, "exit_diameter": 0.04 },
      "finish": "regular_paint"
    }
  }
}
```

### body

The parts of the body in order from the nose tip, each following on from the one before: the nose first, then tubes and transitions.

| Key | Parts | Meaning |
|---|---|---|
| `type` | all | `"nose"`, `"tube"` or `"transition"` |
| `length` | all | Its length |
| `shape` | nose | `"conical"`, `"ogive"` (tangent ogive), `"ellipsoid"`, `"power"`, `"parabolic"`, `"von_karman"`, `"lv_haack"` or `"haack"`, as OpenRocket draws them |
| `parameter` | nose | The shape's parameter, as OpenRocket's: the ogive's (1 tangent, towards 0 a cone), the power's exponent, the parabola's K, Haack's C (0 von Kármán, 1/3 LV-Haack). Needed for `power` and `haack` |
| `diameter` | nose, tube | The diameter of the nose's base; a tube's diameter, the part before's if left out |
| `aft_diameter` | transition | The diameter of its aft end; its fore end is the part before's. Smaller for a boat tail |
| `thickness` | all | The wall's thickness, at right angles to the surface |
| `filled` | all | `true` for a solid part |
| `material` | all | A material from the list below, or a density in kg/m^3 |
| `mass` | all | Its mass instead of its material; Rigg takes it as a shell of its shape, or as its wall if `thickness` is given |

### fins

One fin set, or a list of them. The fins are trapezoidal, spaced evenly round the body.

| Key | Meaning |
|---|---|
| `count` | The number of fins |
| `root_chord`, `tip_chord` | The chords at the body and at the tip |
| `span` | From the body to the tip |
| `sweep` | How far the tip's leading edge is aft of the root's; `root_chord - tip_chord` (a straight trailing edge) if left out |
| `position` | Where the root's leading edge is |
| `thickness` | The fins' thickness, needed for the drag and the mass |
| `cant` | The cant angle (radians, or with a unit: `{"value": 1, "unit": "deg"}`), which spins the rocket; 0 if left out |
| `profile` | `"square"` (the default), `"rounded"` or `"airfoil"`: the shape of the leading and trailing edges |
| `material`, `mass` | As the body's parts; `mass` is that of all the set's fins together |

### masses

Masses inside the rocket that the parts do not include: the recovery system, electronics, a payload, ballast, the motor's mount. Each is a point, or a solid cylinder along the axis if it has a length and a diameter.

| Key | Meaning |
|---|---|
| `name` | What it is, for people |
| `mass` | Its mass |
| `position` | Where its centre of mass is |
| `length`, `diameter` | Its size, for its own inertia |

### motor

| Key | Meaning |
|---|---|
| `file` | The motor's file in RASP's format (`.eng`), relative to the vehicle file. Most motors' files are at https://www.thrustcurve.org |
| `position` | Where the nozzle's exit is: the motor's aft end |
| `exit_diameter` | The diameter of the nozzle's exit, for the thrust's change with the ambient pressure and the base drag while the motor burns; neither if left out |

### finish

The surface's finish, for the skin friction: a name, or a roughness in metres.

| Finish | Roughness |
|---|---|
| `rough` | 500 µm |
| `rough_unfinished` | 250 µm |
| `unfinished` | 150 µm |
| `regular_paint` (the default) | 60 µm |
| `smooth_paint` | 20 µm |
| `sheet_metal` | 2 µm |
| `polished` | 0.5 µm |
| `mirror` | 0 |

### Materials

OpenRocket's densities, in kg/m^3: `abs` 1050, `acrylic` 1190, `aluminium` 2700, `balsa` 170, `basswood` 500, `birch` 670, `blue_tube` 1300, `brass` 8600, `cardboard` 680, `carbon_fibre` 1780, `cork` 240, `delrin` 1420, `depron` 40, `eps` 20, `fibreglass` 1850, `kraft_phenolic` 950, `maple` 755, `nylon` 1150, `paper` 820, `petg` 1250, `pine` 530, `pla` 1250, `plywood` 630, `polycarbonate` 1200, `polystyrene` 1050, `pvc` 1390, `quantum_tubing` 1050, `spruce` 450, `steel` 7850, `titanium` 4500, `xps` 32. `aluminum`, `fiberglass`, `carbon_fiber` and `styrofoam` (EPS) are taken too. Any other is a density: `"material": 1600`, or `{"value": 1.6, "unit": "g/cm^3"}`.

## The methods of rocket.passive_axisymmetric

| Method | What it gives | Slots | Inputs it needs |
|---|---|---|---|
| `barrowman` | Barrowman's method: the normal force slope, the centre of pressure, the pitch damping and the roll moments, at Mach 0 to 0.8 | `cna`, `xcp`, `cmq`, `clp`, `cld`, and the parameter `fin_cant` | `body`, `fins` |
| `drag` | OpenRocket's drag build-up at zero angle of attack, at Mach 0 to 0.8: with the motor burning, and burnt out | `cd`, and `cd` in the coast phases | `body`, `fins` with `thickness`; `finish`, `motor.exit_diameter` |
| `components` | The mass, the centre of mass and the inertia against the time since ignition, with the motor burning | `mass`, `xcg`, `ixx`, `iyy` | `body` and `fins` with their materials or masses, `masses`, `motor` |
| `motor` | The thrust curve, the nozzle's position and its exit's area | `thrust`, `nozzle_position`, `nozzle_exit_area` | `motor` |

**Barrowman's method** (James Barrowman, *The Practical Calculation of the Aerodynamic Characteristics of Slender Finned Vehicles*, 1967) as RocketPy 1.13.0 has it. The nose and the transitions give a normal force slope of twice the change of their cross-section over the reference area, at the point their volume sets; the tubes none. The fins' slope is Diederich's formula with the Prandtl-Glauert factor, times the interference of the body `1 + r / (s + r)` and OpenRocket's correction for more than four fins, at a quarter of the fins' mean aerodynamic chord. The pitch damping `cmq` is the sum of each part's normal force times the square of its distance from the centre of mass, written as an expression of `xcg`, which moves as the motor burns:

```
cmq_barrowman = -2 * (cna_x2_barrowman - 2 * xcg * cna_barrowman * xcp_barrowman + xcg^2 * cna_barrowman) / vehicle.reference_length^2
```

where `cna_x2_barrowman` is the sum of each part's normal force slope times the square of its centre of pressure's distance from the nose tip. The slot `cnq`, the normal force from the pitch rate, keeps the starting file's estimate from `cna`, `xcp` and `xcg`, which is the same sum's. The roll damping `clp` is by strips of the fins, each at the angle the roll rate gives it, with Barrowman's interference factor; the roll forcing `cld`, per radian of cant, is Barrowman's, and the method sets the parameter `fin_cant` to the fins' cant.

**The drag build-up** is OpenRocket 24.12's: the skin friction, fully turbulent, at least what the finish's roughness allows, with corrections for the body's fineness and the fins' thickness; the pressure drag of the nose (from measurements, NASA TR-R-100), of a boat tail, of steps in the body and of the fins' edges; and the base drag of the body's aft end. The Reynolds number is that of sea-level air. While the motor burns, its jet fills the nozzle's exit, so `cd` in the setup has no base drag there, and the coast phases' `cd` has it.

**The mass** adds up the parts: the nose and the transitions as walls of their thickness, integrated along their length as OpenRocket does; the tubes; the fins as thin plates; the masses inside; and the motor, a casing with the motor's mass less its propellant, and a grain that fills it round a bore and burns outwards, its mass falling with the impulse delivered, as RASP files assume. The tables are at the thrust curve's times and at times between them, where the mass curves, so that straight lines between the times follow it to 1e-4 of the propellant.

**The motor** gives the thrust curve as the file has it, from zero thrust at ignition, the nozzle's position, and the area of its exit (zero, which leaves the thrust's change with the ambient pressure out, if `exit_diameter` is not given).

## What rigg generate writes

Each method writes its outputs as variables of the vehicle file named `<output>_<method>`: `cna_barrowman`, `cd_power_off_drag`, `mass_components`, `thrust_motor`. A table of at most ten points goes into the vehicle file, a longer one into `data/<id>.csv` beside it, each with a comment saying it was generated and that the inputs, not it, are what to change. Then the method fills its slots with them, and narrows the vehicle's envelope of Mach numbers to the tables' 0.8, so that Flukt stops a flight that goes faster.

A slot that holds something of your own, such as a table you imported, is left as it is, and `rigg generate` says so; `--slots` names the slots to fill anyway:

```
rigg generate my_rocket/vehicle.jsonc --method barrowman --slots clp,cld
```

runs Barrowman's method and fills only the roll slots, leaving the others as they are. A method always writes all its variables, so that they come from one set of inputs, but it fills only the slots asked for. `rigg generate` replaces only variables and files that it made itself and that have not been changed since; for others it stops and says which, and `--force` replaces them (and fills every slot).

## The records

The extension keeps a record of what each method wrote, under `generated`:

```jsonc
"generated": {
  "barrowman": {
    "by": "rigg 0.2.0",
    "inputs_sha256": "aa48...",
    "places": { "/parameters/fin_cant/value": 0.0 },
    "variables": { "cna_barrowman": "3939...", "xcp_barrowman": "a809...", ... }
  }
}
```

`inputs_sha256` is the SHA-256 of the inputs the method read: the parts of the inputs it uses, the motor file's content if it reads it, and the vehicle's reference area and length if it uses them. `variables` and `files` have the SHA-256 of each variable's value and each file's content as written, and `places` the numbers it put in other places. From these, `rigg check` says for each method whether what it wrote is

| State | In the JSON report | Meaning |
|---|---|---|
| up to date | `"up to date"` | The inputs and what it wrote are as they were |
| out of date | `"outdated"` | The inputs have changed since: `rigg generate` makes the tables again |
| changed | `"changed"` | A variable or file it wrote has been changed by hand since: `rigg generate` would stop, and `--force` replace it |
| incomplete | `"missing"` | A variable or file it wrote is not there any more |
| unknown | `"unknown"` | The template has no method of that name: the record is from another template, or was written by hand |

These are notes, not problems: the file is still a valid design, and Flukt flies it as it is.

## From Python and JavaScript

`flukt_rigg.inputs`, `flukt_rigg.example_inputs` and `flukt_rigg.generate` in Python (`docs/python.md`), and `inputs`, `exampleInputs` and `generate` in JavaScript (`docs/javascript.md`), do the same as the commands.
