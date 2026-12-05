# Simplifications

What Rigg's templates and methods leave out, as Flukt's `docs/simplifications.md` does for Flukt itself: what each is, how large its effect is, why it is acceptable, and what would remove it. A template adds no physics of its own (`docs/design.md`): its simplifications are choices of how it lays Flukt's models out. The methods, which compute a template's slots from a description of the vehicle (`docs/methods.md`), are physics of Rigg's own, the established handbook methods; their simplifications are in the second part of each template's section. Flukt's own simplifications hold as well.

## rocket.passive_axisymmetric

The RocketPy check case (`docs/validation.md`) measures the first two together: against RocketPy's surface-by-surface model of the same rocket, with the same terms for the changing mass, the template's layout moves the flight by 1.6 m at a 1535 m apogee, 430 m from the rail.

### The aerodynamics are those of the whole rocket

**What.** The template describes the rocket by its whole-rocket coefficients over Mach number. Tools that build the aerodynamics surface by surface, as RocketPy does, let each surface meet the air at its own speed, angle and Mach number as the rocket turns; tables of the whole rocket give the same forces only to first order in the angles and the rates.

**Effect.** 1.6 m of the 3.7 m in the RocketPy check case, whose rocket meets angles of attack of up to 13 degrees just after its rail, in a 6 m/s crosswind.

**Why acceptable.** Whole-rocket tables are what wind tunnels, CFD and most tools give, and the template is for them. The terms left out are of second order.

**What would remove it.** A template with the surfaces as its slots, like `rocket.guided`'s full tables over Mach number and angle of attack.

### The normal force is linear in the angle of attack

**What.** The normal force coefficient is `cna alpha_total`, with `cna` a table of Mach number only, as in Barrowman's method and RocketPy. The body's own lift at larger angles, which grows with the square of the angle (OpenRocket adds it), is left out, and the fins' lift does not level off as they near the stall. Version 1 of the template took the sine of the angle instead; at 13 degrees the sine is 0.9 % smaller.

**Effect.** Below about 10 degrees the body's lift is a few per cent of the normal force for a slender rocket. A stable rocket is at such angles only briefly, after leaving the rail in a crosswind.

**Why acceptable.** Passive rockets fly at small angles of attack, and their data are usually given as a slope.

**What would remove it.** A table of the normal force over Mach number and angle of attack, as `rocket.guided` will have.

### The rate force is quasi-steady

**What.** The normal force from the pitch and yaw rates (the slot `cnq`) follows the rates at once: the lag of the downwash from the nose and the body to the fins, and the forces of the rate of change of the angle of attack, are left out, as they are in RocketPy and in OpenRocket. The starting file fills `cnq` from `cna`, `xcp` and `xcg`, which is exact under the same assumption; a measured `cnq` can replace it. The force is held below an airspeed of 1 m/s, where the vehicle file writes it from the dynamic pressure divided by the airspeed (a vehicle file cannot read the scenario's air density).

**Effect.** The lag terms change the damping of the weathercocking by a few per cent for a finned rocket. Below 1 m/s the force is at most a few millinewtons.

**Why acceptable.** Data for the lag terms are seldom available, and the tools users compare with leave them out too.

**What would remove it.** A slot for the damping from the rate of change of the angle of attack (`cmalphadot`), read by a moment model in the template's layout.

### The axial force is the drag at zero angle of attack

**What.** The template takes the slot `cd`, the drag coefficient at zero angle of attack, as Flukt's axial force coefficient at every angle of attack (`"ca": "ca_factor * cd"`).

**Effect.** At zero angle of attack the two are the same. At an angle of attack the drag is `CA cos(alpha) + CN sin(alpha)`, and the real axial force changes too. A stable rocket flies at a few degrees after leaving the rail, where cos(alpha) is above 0.996 and the normal force carries the rest. RocketPy makes the same choice, so the check case does not measure it.

**Why acceptable.** Small rockets are usually described this way, with one drag curve of Mach number, and the user's data are usually given so.

**What would remove it.** A table of the axial force over Mach number and angle of attack.

### The mass properties are tables of time

**What.** The mass, the centre of mass and the inertia are tables of the time since ignition, and the motor's mass flow is the rate at which the mass falls. `thrust_factor`, which a Monte Carlo study varies, changes the thrust but not the mass flow.

**Effect.** The factor therefore stands for a motor that gives more or less thrust from the same propellant burnt at the same rate, such as one of higher specific impulse, and not for one that burns faster. A motor that burns 2 % faster loses its mass 2 % sooner, which the tables do not follow: for the example rocket, with 3.1 kg of propellant in 25 kg, the mass during the burn is then off by up to about 0.06 kg (2 % of 3.5 s at 0.9 kg/s), 0.25 %.

**Why acceptable.** Mass properties against time are what most motor data and mass budgets give, and what the user's own tools give. The error is far below the 2 % of the factor itself.

**What would remove it.** Mass properties from Flukt's parts, with the propellant burnt by the motor's mass flow; or the factor applied to the time axis of the mass tables as well.

### No dynamics of the parachute

**What.** Under the parachute the rocket flies with three degrees of freedom, as a point with the parachute's drag: it does not swing under the canopy.

**Effect.** The descent rate and the drift with the wind are right; the swinging, and the loads of the opening, are not modelled.

**Why acceptable.** The template is for the flight up and the landing point.

**What would remove it.** Flukt's parachute with the rocket under it in six degrees of freedom, the risers at `position`.

### The methods: to Mach 0.8

**What.** The methods (`docs/methods.md`) give the aerodynamic tables from Mach 0 to 0.8, and `rigg generate` narrows the vehicle's envelope of Mach numbers to 0.8, so that Flukt stops a flight that goes faster.

**Effect.** None below Mach 0.8. Above it, the flight is not simulated.

**Why acceptable.** Barrowman's method and the drag build-up below are subsonic methods. Their transonic extensions (OpenRocket's) are rougher than the tables a transonic rocket's designers would have from wind tunnels or CFD, which the slots take.

**What would remove it.** Transonic and supersonic methods: the fins' lift from linear supersonic theory (Busemann's, as OpenRocket's), and the wave drag.

### The methods: Barrowman's method

**What.** The method `barrowman` gives `cna`, `xcp`, `cmq`, `clp` and `cld` as James Barrowman's method does, in the form RocketPy 1.13.0 uses: the nose and the transitions from slender-body theory (a normal force slope of twice the change of their cross-section, over the reference area, at their centre of volume's point), Diederich's formula for the fins' lift with the Prandtl-Glauert factor, the fins' interference factor `1 + r / (s + r)`, OpenRocket's correction for more than four fins, and the fins' centre of pressure at a quarter of their mean aerodynamic chord. It leaves out the body's lift at an angle of attack, which grows with the square of the angle (see the template's normal force above), the launch lugs and rail buttons, and the shoulders of the nose and the transitions. The fins are trapezoidal. The pitch damping `cmq` is the sum of each part's normal force times the square of its distance from the centre of mass, as RocketPy's surfaces give it (`tests/rocketpy/README.md`), an expression of the centre of mass `xcg`, since that moves as the motor burns.

The roll damping `clp` is by strips of the fins, each meeting the air at the angle the roll rate gives it, with Barrowman's interference factor for the roll damping; each strip's lift is the fin's three-dimensional lift slope. The tools differ here by more than a factor of two: RocketPy takes the fin set's lift slope on the reference area instead, smaller by the ratio of the fin's area to the reference area (0.78 for the RocketPy check case's rocket); OpenRocket takes the two-dimensional slope 2 pi / beta, larger by 2.1 for the same rocket. The roll forcing `cld` is Barrowman's, with his interference factor, per radian of the parameter `fin_cant`, which the method sets to the fins' cant; with several fin sets of different cants, per radian of the largest.

**Effect.** Against RocketPy's own Barrowman method for the RocketPy check case's rocket, the normal force slope agrees to nine digits and the centre of pressure to a few micrometres (`tests/unit/test_rocket.cpp`). Against OpenRocket 24.12 for the template's example rocket, the normal force slope agrees to twelve digits, and the centre of pressure to 0.2 mm up to Mach 0.5; above it OpenRocket moves the fins' centre of pressure aft as the Mach number grows, towards its supersonic place, and the two differ by up to 7.3 mm at Mach 0.8, 0.05 calibres of the static margin (`docs/validation.md`). The roll damping sets the spin rate a canted rocket settles at, `-cld fin_cant / clp` times `2 V / L`: a factor of two in `clp` halves or doubles it.

**Why acceptable.** Barrowman's method is the established method for slender rockets at small angles of attack, and RocketPy and OpenRocket build on it. The roll damping of low aspect-ratio fins lies between the tools' answers; the three-dimensional slope is the consistent one with the fins' lift.

**What would remove it.** Measured or CFD data in the slots, which `rigg import` takes; for the body's lift, a table over the angle of attack.

### The methods: the drag build-up

**What.** The method `drag` gives `cd` as OpenRocket 24.12's build-up does at zero angle of attack: fully turbulent skin friction, at least what the finish's roughness allows, with OpenRocket's correction for the body's fineness and the fins' thickness; the pressure drag of the nose (OpenRocket's fits of NASA TR-R-100's measurements) and of the fins' leading and trailing edges; the boat tail's pressure drag and the base drag, from OpenRocket's formulas. The Reynolds number is taken in sea-level air of the International Standard Atmosphere, and below Mach 0.1 the friction is held at its value there, where OpenRocket's grows without bound as the speed falls to zero. While the motor burns, the jet fills the nozzle's exit, which the method takes off the base drag (`cd`, filled in the setup), and the coast phases' `cd` keeps it; OpenRocket keeps the base drag while the motor burns. Launch lugs, rail buttons and other protrusions are left out.

**Effect.** Against OpenRocket 24.12 for the template's example rocket, the drag agrees to 0.002 %, the difference being the sea-level air's viscosity, which OpenRocket takes from its own formula (`docs/validation.md`). At altitude the air's viscosity per density is larger: at 3 km the Reynolds number is 22 % smaller and the turbulent friction 4 % larger, some 2 % of the drag. A painted rocket's friction is often limited by its roughness instead, which does not depend on the Reynolds number: the RocketPy check case's rocket, painted, is limited so at every Mach number. Protrusions add their own drag, which the inputs cannot describe yet.

**Why acceptable.** OpenRocket's build-up is the established method for hobby and research rockets, and the most common source of their drag curves. Drag at angles of attack is the template's axial force simplification above.

**What would remove it.** Measured or CFD drag in the slot `cd`; protrusions as inputs.

### The methods: the mass

**What.** The method `components` gives `mass`, `xcg`, `ixx` and `iyy` from the parts: the nose and the transitions as walls of their thickness, integrated in 128 lengthwise pieces as OpenRocket does, or filled; the tubes as walls; the fins as thin plates of their material, of OpenRocket's relative volume for the profile; masses inside as points or solid cylinders. A part given by its mass alone is taken as a thin shell of its shape. The motor, from its RASP file, is a casing, a thin tube of the motor's size with the mass the file gives without the propellant, and a grain that fills it round a bore of half its radius and burns outwards, its mass falling with the impulse delivered, as RASP files assume; its centre of mass stays at the motor's middle. The tables are at the thrust curve's points, linear between them, as Flukt reads tables. The method `motor` gives `thrust`, `nozzle_position` and `nozzle_exit_area` from the same file and inputs.

**Effect.** Against OpenRocket 24.12 for the template's example rocket, the mass and the centre of mass agree to a micrometre without the motor, at launch and at burnout, the motor's mass at every point of its thrust curve exactly, and the pitch inertia to 0.03 %. The roll inertia is 1 % larger without the motor, from the fins, and 5 % larger with it, as OpenRocket takes the motor as a solid cylinder where Rigg takes a casing and a hollow grain (`docs/validation.md`). A real casing, its nozzle at one end, has its centre of mass off its middle; this moves the rocket's centre of mass by the casing's share of the mass times that offset: for the template's example rocket, a 2 kg casing in 25 kg, 1.6 mm for an offset of 2 cm. The grain's own inertia about its centre, which its shape sets, is about 1.5 % of the example rocket's pitch inertia. Between the thrust curve's points the mass falls linearly, where it falls with the impulse, quadratic in time where the thrust changes: the error is at most the thrust's change times the interval over 8, in impulse, which for the example motor is 48 g of propellant, 0.2 % of the rocket's mass, between 3.0 and 3.5 s, where the thrust falls by 1700 N. The heavier rocket climbs a little less: against RocketPy, which follows the impulse, the example rocket's largest difference in height is 1.57 m, and 1.06 m with the mass every 0.02 s (`tests/rocketpy/README.md`, "The example rocket").

**Why acceptable.** RASP files give no more than the motor's size, masses and thrust curve, and OpenRocket and RocketPy make similar assumptions from them.

**What would remove it.** A motor of RockSim's format (`.rse`), which gives the centre of mass over time; or the motor's mass properties as tables in the inputs. For the straight lines, tables with more times between the thrust curve's points: the error falls with the square of the interval.
