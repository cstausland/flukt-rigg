# Simplifications

What Rigg's templates and methods leave out, as Flukt's `docs/simplifications.md` does for Flukt itself: what each is, how large its effect is, why it is acceptable, and what would remove it. A template adds no physics of its own (`docs/design.md`): its simplifications are choices of how it lays Flukt's models out. The methods, which compute a template's slots from a description of the vehicle (`docs/methods.md`), are physics of Rigg's own, the established handbook methods; their simplifications are in the second part of each template's section. Flukt's own simplifications hold as well.

## rocket.passive_axisymmetric

The RocketPy check case (`docs/validation.md`) measures the first two together: against RocketPy's surface-by-surface model of the same rocket, with the same terms for the changing mass, the template's layout moves the flight by 1.6 m at a 1535 m apogee, 430 m from the rail.

### The aerodynamics are those of the whole rocket

**What.** The template describes the rocket by its whole-rocket coefficients over Mach number. Tools that build the aerodynamics surface by surface, as RocketPy does, let each surface meet the air at its own speed, angle and Mach number as the rocket turns; tables of the whole rocket give the same forces only to first order in the angles and the rates.

**Effect.** 1.6 m of the 1.9 m in the RocketPy check case, whose rocket meets angles of attack of up to 13 degrees just after its rail, in a 6 m/s crosswind.

**Why acceptable.** Whole-rocket tables are what wind tunnels, CFD and most tools give, and the template is for them. The terms left out are of second order.

**What would remove it.** A template with the surfaces as its slots, like `rocket.guided`'s full tables over Mach number and angle of attack.

### The normal force is linear in the angle of attack

**What.** The normal force coefficient is `cna alpha_total`, with `cna` a table of Mach number only, as in Barrowman's method and RocketPy. The body's own lift at larger angles, which grows with the square of the angle (OpenRocket adds it), is left out, and the fins' lift does not level off as they near the stall. Version 1 of the template took the sine of the angle instead; at 13 degrees the sine is 0.9 % smaller.

**Effect.** Below about 10 degrees the body's lift is a few per cent of the normal force for a slender rocket. A stable rocket is at such angles only briefly, after leaving the rail in a crosswind.

**Why acceptable.** Passive rockets fly at small angles of attack, and their data are usually given as a slope.

**What would remove it.** A table of the normal force over Mach number and angle of attack, as `rocket.guided` has.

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

**What.** The method `components` gives `mass`, `xcg`, `ixx` and `iyy` from the parts: the nose and the transitions as walls of their thickness, integrated in 128 lengthwise pieces as OpenRocket does, or filled; the tubes as walls; the fins as thin plates of their material, of OpenRocket's relative volume for the profile; masses inside as points or solid cylinders. A part given by its mass alone is taken as a thin shell of its shape. The motor, from its RASP file, is a casing, a thin tube of the motor's size with the mass the file gives without the propellant, and a grain that fills it round a bore of half its radius and burns outwards, its mass falling with the impulse delivered, as RASP files assume; its centre of mass stays at the motor's middle. The tables are at the thrust curve's points and at times between them, linear between those, as Flukt reads tables. The method `motor` gives `thrust`, `nozzle_position` and `nozzle_exit_area` from the same file and inputs.

**Effect.** Against OpenRocket 24.12 for the template's example rocket, the mass and the centre of mass agree to a micrometre without the motor, at launch and at burnout, the motor's mass at every point of its thrust curve exactly, and the pitch inertia to 0.03 %. The roll inertia is 1 % larger without the motor, from the fins, and 5 % larger with it, as OpenRocket takes the motor as a solid cylinder where Rigg takes a casing and a hollow grain (`docs/validation.md`). A real casing, its nozzle at one end, has its centre of mass off its middle; this moves the rocket's centre of mass by the casing's share of the mass times that offset: for the template's example rocket, a 2 kg casing in 25 kg, 1.6 mm for an offset of 2 cm. The grain's own inertia about its centre, which its shape sets, is about 1.5 % of the example rocket's pitch inertia. Between the table's times the mass falls linearly, where it falls with the impulse, quadratic in time where the thrust changes: the error is at most the thrust's change times the interval over 8, in impulse, and the method puts enough times between the thrust curve's points to keep it below 1e-4 of the propellant, 0.3 g for the example motor. With the thrust curve's points alone it was 48 g, 0.2 % of the example rocket's mass, between 3.0 and 3.5 s, where the thrust falls by 1700 N, which lowered the rocket by 0.5 m against RocketPy (`tests/rocketpy/README.md`, "The example rocket").

**Why acceptable.** RASP files give no more than the motor's size, masses and thrust curve, and OpenRocket and RocketPy make similar assumptions from them.

**What would remove it.** A motor of RockSim's format (`.rse`), which gives the centre of mass over time; or the motor's mass properties as tables in the inputs.

## aircraft.tables

The template lays out Flukt's models as JSBSim lays out its own for an aircraft of tables, so its simplifications are mostly JSBSim's too. The checks against Flukt's own F-16 and against JSBSim are in `docs/validation.md`.

### The fuel is a point mass whose tanks drain together

**What.** The fuel is one Flukt part at a fixed centre, `fuel_station` and `fuel_waterline`, whose mass the engine uses up: as if every tank drained in proportion to its contents. Its inertia about its own centre is left out, as JSBSim leaves it out for tanks not given a size.

**Effect.** The centre of mass moves as the fuel's mass falls, along the line from the full aircraft's centre to the empty aircraft's, rather than as the tanks' order of use moves it. The fuel's own inertia is that of a body of the fuel's mass and the tanks' size: for the template's starting jet trainer, 900 kg spread over about 3 m of fuselage would add about 700 kg m^2 to the pitch and yaw inertias of 24000 and 30000 kg m^2, some 3 %.

**Why acceptable.** Aircraft data rarely give more than the fuel's mass and centre for a flight; the order in which tanks are used belongs to a fuel system, which the template does not model.

**What would remove it.** More parts of fuel, each with its own flow, or Flukt's shaped parts (`tank`), which a user may add beside the template's.

### No terms of the changing mass

**What.** The template flies with `"variable_mass": false`: the mass, the centre of mass and the inertia change with the fuel, but the forces and moments of the changing mass (the fuel flowing inside, its momentum leaving with the exhaust, the inertia's rate) are left out, as JSBSim leaves them out.

**Effect.** For a jet aircraft, the fuel's flow is about 1 % of the air's through the engine, and the thrust tables already hold the air's momentum. The largest term, the jet damping of the fuel leaving 5 m behind the centre of mass, is about 1e-4 of the aerodynamic pitch damping of the starting jet trainer in its scenario (0.14 kg/s times 5.1 m squared, against q S c Cmq c / (2 V)).

**Why acceptable.** They are far below the accuracy of an aircraft's tables, and JSBSim, the reference the template follows, has none.

**What would remove it.** `"variable_mass": true` and a nozzle with the engine's whole mass flow; a template for rockets with wings.

### The thrust acts along the body x axis

**What.** The engines' thrust is one force along the body x axis, through `thrust_station` and `thrust_waterline`, in the plane of symmetry. Engines tilted up or out, and asymmetric thrust, such as with an engine out, are left out.

**Effect.** A thrust line tilted 2 degrees up gives a lift of 3.5 % of the thrust, about 0.4 % of the weight at the starting jet trainer's thrust and weight.

**Why acceptable.** Most aircraft data give the thrust line along the body axis, and most designs keep it near there.

**What would remove it.** A `direction` and an engine for each side, which a later version of the template could take as slots.

### The engine is a table and a lag

**What.** The thrust and the fuel flow are tables of the Mach number, the altitude and the throttle the engine has reached, which follows the throttle with a first-order lag. JSBSim's turbine engine models the spools' speeds, idle and afterburner tables blended by the throttle, starting, and the thrust's dependence on the air's density rather than on the altitude. The altitude here is `geo.altitude`, above the ellipsoid.

**Effect.** On a standard day, the density altitude JSBSim uses and the geometric altitude differ by the square of the altitude over the Earth's radius, 16 m at 10 km, which moves the thrust by about 0.1 %. On a hotter or colder day the thrust is that of a standard day at the same altitude.

**Why acceptable.** Engine data are usually given as tables of these inputs, and the lag captures the spool-up time that matters for handling.

**What would remove it.** Tables over the density altitude, or a model of the spools, which Flukt does not have.

### The surfaces move without limit or lag

**What.** The controls are the trimmed positions plus the pilot's inputs, with no limits on their travel or their rates, and no actuators. A control system belongs to the user, as Flukt models added beside the template's.

**Effect.** A scenario that asks for more than a surface can give gets it; the tables' ranges, and the envelope, still warn.

**Why acceptable.** Control systems differ from aircraft to aircraft, and the template is for the aircraft's aerodynamics and engine; Flukt has actuators and controllers to add them.

**What would remove it.** A later template, `aircraft.tables_fcs`, with actuators in its layout.

### No landing gear

**What.** The layout has no landing gear, so the aircraft starts and stays in the air; the starting scenario is in flight.

**Effect.** Take-off and landing cannot be flown without adding Flukt's `landing_gear` models.

**Why acceptable.** `aircraft.propeller` has landing gear. For a jet, Flukt's `landing_gear` models can be added by hand meanwhile.

**What would remove it.** The contact points of `aircraft.propeller`, a list of wheels and skids, in a later version of this template.

## aircraft.propeller

The template has `aircraft.tables`' airframe, and its simplifications above hold for it too. It lays out the propeller and the landing gear as JSBSim does, so most of its simplifications are JSBSim's as well. The checks against JSBSim and against Flukt's example light aircraft are in `docs/validation.md`.

### The engine is a table of its power

**What.** The engine's power at the shaft is a table of its speed, the altitude and the throttle, and so is its fuel flow. JSBSim's piston engine, which 18 of its 24 aircraft with propellers use, models the engine's workings instead: the manifold pressure, the mixture, the magnetos, carburettor heat, the starter and the temperatures. These are left out.

**Effect.** The power at a speed, an altitude and a throttle is the table's. Leaning the mixture, which changes the power by some per cent, and the engine warming up, are not modelled. The engine cannot be started or fail, but stops when the fuel runs out.

**Why acceptable.** Engine makers publish power charts of the speed, the manifold pressure and the altitude, which give the table. Most users have no data for a model of the engine's workings.

**What would remove it.** JSBSim's piston engine as a method that fills the power table from its data, or a Flukt model of an engine's workings.

### The governor is JSBSim's

**What.** A constant-speed propeller's governor moves the blades at a rate in proportion to the propeller's speed above the speed the lever sets, as JSBSim's does, between the blades' limits, above 200 rpm. The oil's pressure and flow, and the governor's own dynamics, are left out, and so are feathering and reverse pitch. The starting aircraft's gain, `governor_gain`, is 0.16667, JSBSim's 1/6 to 2e-5.

**Effect.** The propeller's speed follows the lever as the gain and the propeller's inertia make it: for the starting aircraft, with the lever moved from 2500 to 2700 rpm over a second, it overshoots by 4 rpm and settles within half an rpm in 4 s. The response of a real governor depends on its oil system as well. A propeller cannot be feathered after an engine failure, nor reversed on landing.

**Why acceptable.** JSBSim's light aircraft use this governor. Feathering matters for twins, and reverse pitch for turboprops, which the template does not cover.

**What would remove it.** Feathering and reverse pitch as choices of the governor, with twins.

### The propeller's normal force is left out

**What.** At an angle of attack, a propeller's disc gives a force across its shaft as well as its thrust: the normal force, which acts at the disc. It is left out, as in JSBSim and in Flukt's `propeller` model. The P-factor, which moves the line of the thrust, is in.

**Effect.** On a tractor propeller the normal force acts ahead of the centre of mass and lowers the static stability in pitch and yaw, more so at high power and low speed.

**Why acceptable.** Wind-tunnel data taken with the propeller running include it, and terms over `slipstream` can carry it.

**What would remove it.** The normal force in Flukt's `propeller` model, from the propeller's geometry.

### The slipstream fades below 1 m/s

**What.** The factor `slipstream` takes the airspeed as at least 1 m/s, as the template's rates do. A term multiplies it by the free stream's dynamic pressure, as every term is, so below 1 m/s the wake's effect on the wing and the tail fades to nothing at rest, where a real tail in the wake still feels the wake's dynamic pressure.

**Effect.** Above 1 m/s the terms are JSBSim's. Below it, at rest with the engine running, the elevator and the rudder in the wake have no power. A run-up against the brakes has no downforce from the wake on the tail.

**Why acceptable.** Below 1 m/s the aircraft is held by its brakes, or taxies at a walking pace and steers with its nose wheel.

**What would remove it.** Terms multiplied by the wake's own dynamic pressure: the tail as a model of its own, in the wake.

### The landing gear

**What.** Each contact point is Flukt's `landing_gear`: a linear spring and damper, with friction through bristles and a tyre with a relaxation length (Flukt's `docs/simplifications.md` gives that model's own simplifications). The relaxation length is not a slot; Flukt's default of 0.5 m holds. A castering wheel has a cornering stiffness of 0.001 rather than zero, since Flukt's must be positive. A point that retracts keeps its place: while the gear is not down, its strut's stiffness and damping are 1e-9 of theirs, since Flukt's must be positive too. The gear's moving parts do not move the centre of mass.

**Effect.** A castering wheel's side force is a thousandth of a tyre's with a cornering stiffness of 1. A retracted point pushes with a billionth of its strut's force: a belly landing needs a skid. Against JSBSim's ground reactions, on a run-up against the brakes and a takeoff run (`tests/jsbsim/README.md`), three differences show, all by design:

- Flukt applies a point's force at the bottom of the tyre with its strut fully out, which is below the ground by the strut's compression; JSBSim applies it on the ground. The friction's moment about the centre of mass differs by the friction times the compression. At rest against the brakes at full throttle, the starting aircraft pitches 0.13 degrees further nose down in Flukt; in a run, where the friction is the rolling friction, 0.01 degrees. Flukt's own `simplifications.md` says that a strut pushes at the point of contact.
- At rest, Flukt's friction gives 1.3 cm as it takes up the thrust and then holds still. JSBSim's, solved as constraints, creeps forward at 2.4 mm/s against the brakes.
- Flukt's tyres build up their side force over half a metre of rolling, JSBSim's at once. As the aircraft starts to roll, the heading differs by 0.04 degrees.

After 185 m of a takeoff run the two are 5 cm apart along the runway.

**Why acceptable.** The springs and dampers are linear in JSBSim too, and a retracted wheel touches nothing there either. The differences from JSBSim are a fraction of a degree, and a few centimetres in a run, far below what a takeoff's distance is known to.

**What would remove it.** The relaxation length as a slot of a wheel; the force at the point on the ground, in Flukt's `landing_gear`.

### One engine

**What.** The template has one engine and one propeller, as its name says, and as 15 of JSBSim's 24 aircraft with propellers have.

**Effect.** Twins, and the engine failures their pilots train for, cannot be set up from the template.

**Why acceptable.** Most light aircraft have one engine.

**What would remove it.** The engine and the propeller as a list, as the contact points are, in a later version (`docs/design.md`, section 18).

## rocket.guided

The template lays out a launcher as most launcher studies and JSBSim do. The checks against Flukt's example launcher and against JSBSim are in `docs/validation.md`; the JSBSim check also shows what JSBSim's step and atmosphere change (`tests/jsbsim/README.md`).

### Navigation is perfect

**What.** The guidance and the autopilot read the flight's true state: its position, velocity, attitude and rates. A real launcher's inertial unit, and its receiver of satellite navigation, measure them with noise, biases and drifts, and with delays.

**Effect.** The autopilot steers without the sensors' errors, and a Monte Carlo study of the template leaves out the scatter of the orbit that navigation adds.

**Why acceptable.** The template is for setting a launcher up and tuning its guidance and autopilot, where navigation is a separate study.

**What would remove it.** Flukt's IMU and GNSS sensors (Flukt's `docs/sensors.md`) between the state and the guidance, as a choice of the template; a user can add them now.

### The guidance is open-loop

**What.** The guidance flies a rise, a pitch-over, a gravity turn and a pitch program that are fixed before the flight, and cuts the engine off once the apoapsis and the periapsis reach their targets. Closed-loop guidance into orbit, which steers the last stage on the orbit it is reaching (linear tangent steering, PEG), is left out.

**Effect.** Each flight needs a kick and a pitch program of its own: the starting scenarios `orbit` and `orbit_3dof` have programs that differ by 2 degrees, tuned for six degrees of freedom through a wind and for three in still air. Flown without its tower, as in the JSBSim check, the starting launcher on the scenario's program leaves the periapsis short of 200 km. A Monte Carlo study's errors of thrust or drag move the orbit the launcher reaches, where closed-loop guidance would correct most of them.

**Why acceptable.** Open-loop programs are what early studies and the starting point of every launcher's guidance use; the cut-off at the targets corrects the orbit's size, if not its shape.

**What would remove it.** Closed-loop guidance as a choice of the template. A user can add it as a Lua controller or as one in a host program, which Rigg leaves alone.

### The launcher is rigid

**What.** The launcher is one rigid body. The gimbal's own inertia, whose reaction turns the launcher against the engine's swing ("tail wags dog"), the launcher's bending, and the propellant's sloshing are left out. The propellant's centre of mass and inertia follow the propellant left, as tables.

**Effect.** Gains that steer the rigid launcher well may excite a real launcher's bending or sloshing, whose frequencies can be near the autopilot's. A heavy engine on a fast gimbal pushes back on the launcher, which shows as a zero in the response to the gimbal that the template does not have.

**Why acceptable.** These belong to the next step of a launcher's control design, which needs structural data that early studies do not have.

**What would remove it.** Flukt models of bending modes and of sloshing as pendulums, and the gimbal's inertia, as choices of a later version.

### The aerodynamics are the stack's, of a body of revolution

**What.** The aerodynamics are those of the stack above the stage that burns, from that stage's tables: the axial force, with the engine burning and off; the normal force and the centre of pressure, over the Mach number and the total angle of attack; and the damping. They do not change with the roll angle, so finned and winged shapes, and fins with control surfaces, are not covered. Between a stage's ignition and its burn, and in its coast, the axial force is that of the engine off. Above the tables' Mach numbers the last values hold: the starting tables end at Mach 6 and 10.

**Effect.** The starting launcher passes Mach 6 at 50 km, where its dynamic pressure is 2 kPa and falling. The plume's other effects on the flow, which grow as the air thins, are only in the axial force's difference with the engine burning.

**Why acceptable.** Tables of a body of revolution are what Missile DATCOM and wind tunnels give, and launchers are such bodies.

**What would remove it.** Flukt's `coefficients` model with terms over the roll angle and the controls, for finned shapes, in a later version.

### The roll-control system is a moment

**What.** The roll-control system gives the moment the autopilot commands, through a lag, up to its limit. The thrusters' or verniers' own thrust, their propellant and their pulses are left out.

**Effect.** The moment is smooth where thrusters pulse, and costs no propellant. Their thrust along the axis, which for thrusters is small, is not added.

**Why acceptable.** The roll is held, as a launcher's is; its control's details matter to the roll-control system's own design.

**What would remove it.** The thrusters as Flukt `thrust` models in pairs, with their propellant as a part.

### Ignition, cut-off and the separations are instantaneous

**What.** An engine's thrust starts at full at its ignition and stops at once when it is cut off or its propellant runs out: there is no build-up and no tail-off. A separation drops the stage's parts at once, without the springs' or rockets' push between the two. The fairing goes at once.

**Effect.** A real engine's tail-off adds an impulse after the cut-off, which a launcher's cut-off allows for; here the orbit at the cut-off is the orbit reached. The spent stage and the stack above it leave each other at the same velocity. At the separation Flukt keeps the vehicle's position, the centre of mass of what it was: the stack that flies on is placed with its own centre of mass there, 2.3 m aft of where it is, at the starting launcher's first separation. That is a millisecond of its flight at 2.6 km/s.

**Why acceptable.** Build-ups and tail-offs last a fraction of a second to a few seconds, and are characteristics of an engine that early studies do not have. The thrust can be a table of the burn time, which takes a liquid engine's start or a solid motor's tail-off.

**What would remove it.** Tables of the thrust that end at zero, which the template allows; the separation's push as a release's velocity; the position at a separation, in Flukt.

### Spent stages fall as point masses

**What.** A spent stage falls as a point mass with the drag of a tumbling body: one coefficient on the launcher's reference area, times a table of the Mach number, and no lift. It does not break up.

**Effect.** The impact point depends on the drag of the tumbling stage, which the slot `fall_drag` sets. The spent stage's file gives that drag an uncertainty, so that a Monte Carlo study spreads the impact points.

**Why acceptable.** Ranges and safety studies use such ballistic coefficients, with their spread, for the areas where stages fall.

**What would remove it.** The stage's own aerodynamics, as a vehicle file a user writes for its release.

### Stages in series

**What.** The stages burn one after another, each the bottom of the stack above it. Strap-on boosters, which burn beside a core stage, and stages that burn together are left out.

**Effect.** Launchers with boosters, as many are, cannot be set up from the template.

**Why acceptable.** Most small launchers, and the upper parts of large ones, are stages in series.

**What would remove it.** Boosters as a second list in a later version (`docs/design.md`, section 19).

## aerostat.balloon

The template lays out a sounding balloon as ASTRA and Flukt's example weather balloon do. The checks against that example and against ASTRA are in `docs/validation.md`.

### The gas is at the air's temperature and pressure

**What.** The gas in the balloon has the air's temperature and pressure at every moment, so its volume follows from the gas law. The sun warming the gas, the gas cooling as it expands faster than heat flows in, and the latex's own tension, which keeps the gas a little above the air's pressure, are left out. So is the gas lost through the latex.

**Effect.** Each kelvin that the gas is warmer than the air at 220 K swells the balloon by 0.45 %. For the starting balloon that adds 17 g of lift, 2.2 % of its free lift, and 1.1 % to its rate of ascent; it bursts a little lower.

**Why acceptable.** The rate of ascent is set by the free lift a crew fills to, which itself is uncertain by more than that; the starting balloon's free lift has an uncertainty of 3 %. ASTRA and Flukt's example make the same choice.

**What would remove it.** A thermal model of the gas and the envelope, with the sunlight, the Earth's infrared and convection, as NASA's BalloonAscent and SABAT have. It is needed for zero-pressure and superpressure balloons, which a later version may add (`docs/design.md`, section 20).

### The burst is at a diameter

**What.** The balloon bursts when the diameter of a sphere of its volume reaches the burst diameter, and not before. The diameter has an uncertainty, normal with a spread of 8 %, which Monte Carlo studies draw. ASTRA draws it from a Weibull distribution fitted to flights, whose spread is 9 % and which is skewed towards early bursts.

**Effect.** A spread of 8 % in the diameter is 26 % in the volume. In the stratosphere, where the pressure falls by a factor e in about 6.5 km, that spreads the burst's altitude by about 1.5 km. A normal distribution has fewer very early bursts than the fitted one.

**Why acceptable.** A latex balloon's burst is not predictable flight by flight, and makers give a burst diameter. The spread is a parameter, so a user can widen or narrow it.

**What would remove it.** A Weibull distribution for the parameter, if Flukt adds one.

### The drag is a sphere's, and the payload's is constant

**What.** The balloon's drag is a coefficient over the Reynolds number on the area of a sphere of its volume. The payload's drag is a constant drag area. Both act at the centre of mass, against the air's velocity there. The balloon's wake around the payload, the lift of a balloon that is not round, and the swing of the payload on its line are left out. The air the balloon carries with it is half the air it displaces, in every direction, as a sphere's is.

**Effect.** A real balloon is not a sphere, and it oscillates and spins as it rises, so its drag scatters from flight to flight around any curve of the Reynolds number. The template leaves that to the coefficient's uncertainty of 10 %.

**Why acceptable.** A curve of the Reynolds number fitted to flights is the established model: ASTRA's and Gallice and others' are both such curves.

**What would remove it.** A drag coefficient fitted to the user's own flights, which a table of the slot `cd` takes.

### One body, without a pendulum

**What.** The balloon, the line and the payload are one rigid body in six degrees of freedom, with no moments, so the attitude stays as it starts. After the burst, the payload and the parachute are one rigid body too, carrying a fraction of the envelope as mass but not as drag.

**Effect.** The payload's swing under the balloon, which a radiosonde's measured winds must allow for, is missing. The remains of the envelope add a little drag to the descent, which the template leaves out.

**Why acceptable.** The swing stays within the length of the line, some tens of metres, which does not matter to where the payload lands. The remains' drag is small next to the parachute's, and ASTRA leaves it out as well.

**What would remove it.** Two bodies joined by a line, which Flukt does not have.

## spacecraft.satellite

The template lays out a satellite whose attitude reaction wheels and magnetorquers control. The checks against Flukt's example CubeSat and against Basilisk are in `docs/validation.md`.

### The pointing knows the attitude perfectly

**What.** The pointing law reads the true attitude and body rates. There is no star tracker, gyroscope or attitude filter between them and the law, as `rocket.guided` steers by the true state. The detumbling ends on the true rate too. Only the torquers read a sensor: the B-dot law and the unloading read the magnetometer, with its noise, bias and resolution.

**Effect.** A star tracker knows the attitude to some 10 arcseconds, 0.003 degrees, and a filter blends it with the gyroscopes' rates. The starting satellite points to within 0.1 to 0.6 degrees, set by its gains, its wheels and the disturbances, so the missing knowledge errors would add little to it. A satellite whose pointing must be held to arcseconds needs them.

**Why acceptable.** The template is for the control's authority and the disturbances: whether the wheels and torquers can hold the attitude, and how fast they fill and unload. Sensors without the filter that flight software puts between them and the law would add their noise and nothing more realistic.

**What would remove it.** A user's own filter, as a controller of theirs, reading Flukt's star tracker and gyroscope, whose output the pointing law reads in place of the true attitude.

### One rigid body, without thrusters

**What.** The satellite is one rigid body of fixed mass. Thrusters and their propellant, the slosh of the propellant, and the flexing of arrays and booms are left out. The arrays turn about one axis to face the Sun exactly, at once.

**Effect.** A satellite without propulsion holds its mass. Flexible arrays ring after a slew, at a fraction of a hertz to a few hertz, and add to the pointing error for some tens of seconds; an array drive turns at a set rate, and lags the Sun by a little.

**Why acceptable.** The microsatellites and CubeSats the template is for seldom carry propulsion, and their arrays are stiff next to the slow slews of the pointing law.

**What would remove it.** Thrusters as a second list of the template, with their propellant, which `docs/design.md`, section 21, leaves to a later part. Flexible modes would need Flukt to have them.

### The targets' own turning: the Sun's taken as none, the Earth's as on a Keplerian orbit

**What.** The pointing law takes out the target's own turning, its rate and the rate's change. The Sun's direction is taken as fixed. Pointing at the Earth, the target turns with the orbit at `h / r^2`, from the true position and velocity; the rate's change is that of an orbit around the Earth's point mass, `-2 (r . v) / r^2` times the rate, without J2's part.

**Effect.** The Sun's direction turns about a degree a day, 2e-7 rad/s. The rate gain of the starting satellite turns that into an error of about 0.001 degrees. J2 changes the orbit's turning by about a thousandth, and leaves out of its change a torque of the order of 1e-8 N m for the starting satellite, which the attitude gain turns into 0.0002 degrees.

**Why acceptable.** Both are far below the error that the disturbances leave, and the attitude term of the law takes them out.

**What would remove it.** The Sun's rate from two of the `sunlight` model's directions, and J2's part of the orbit's acceleration, written as expressions.

### The pointing's directions are those of the integration frame

**What.** The targets, the orbit's angular momentum and the body's attitude are written in the integration frame, which the scenarios leave at Flukt's default for orbits, the inertial frame. A scenario that flies in the Earth-fixed frame would hold the attitude fixed to the turning Earth instead of in space, and take the orbit's turning relative to it.

**Effect.** None in the starting scenarios. In the Earth-fixed frame, a fixed attitude would turn with the Earth, 15 degrees an hour, and the Earth's pointing would be off by the Earth's turning, which is 7 % of the orbit's.

**Why acceptable.** Orbits are integrated in the inertial frame, which is Flukt's default; the scenarios say so.

**What would remove it.** The targets written from Flukt's inertial variables in every frame, if Flukt adds the attitude relative to the inertial frame as a variable.

### The magnetorquers do not disturb the magnetometer

**What.** The magnetometer measures the Earth's field alone. The torquers' own field at the magnetometer, which real satellites avoid by switching the torquers off while it samples, is left out, and the torquers work all the time.

**Effect.** A satellite that measures for 20 % of each period and drives the torquers for the rest has 80 % of the template's authority in the detumbling, and detumbles about a quarter slower.

**Why acceptable.** The B-dot gain and the torquers' dipole are slots: a user can take the duty cycle into the gain.

**What would remove it.** The torquers' dipole held at zero over part of each period, which a controller of the user's can command.

### The wheels' friction is not compensated

**What.** The bearings' friction acts between each wheel and the body, and the control does not add it to the motors' torque. The pointing law meets it as a disturbance.

**Effect.** For the starting wheels, the friction is up to some 4e-6 N m at their highest speeds in the starting scenarios, about as large as the residual dipole's torque. Without an integral gain, the law leaves an error of up to 0.1 degrees for it while the wheels turn fast after a slew, and some 0.03 degrees at the speeds of the Earth's pointing.

**Why acceptable.** Flight software often does not compensate friction either, and the integral gain, a slot, takes it out.

**What would remove it.** The friction's model in the commands, as Basilisk's `rwMotorTorque` can add it.

### Flukt's wheels turn with the body

**What.** Flukt's `reaction_wheel` turns a wheel by its motor's torque less its friction, `Js dW/dt = T - friction`, with W its speed relative to the body. The full equation also has the body's angular acceleration about the wheel's axis: `Js (dW/dt + a . dw/dt)` on the left. So when the body's rate about a wheel's axis changes, the wheel turns with the body, as if its motor held it. When the motor drives the wheel, the body answers as if its inertia about the wheel's axis were larger by the wheel's. This is Flukt's, not the template's.

**Effect.** The starting satellite's wheels have 8.5e-5 of its inertia about z. In a tumble, idle wheels turn with the body as if locked, where real ones spin on. Over the 4000 s of the Basilisk check's detumbling, the rates come a percent apart, and the Sun's pointing starts 0.83 degrees apart. The pointing takes the difference out: at the Earth the two agree to 0.0014 degrees in the turn, and to 5e-9 rad/s once it is over (`tests/basilisk/README.md`).

**Why acceptable.** The detumbling's time depends far more on the tumble, the orbit and the field than on a percent of the rates. The pointing's error is set by the disturbances, not by the wheels' inertia.

**What would remove it.** The missing term in Flukt's equation, which is Flukt's to change (`docs/design.md`, section 21).

### The surfaces are numbers

**What.** The plates' areas, normals, positions and optical properties are numbers in the `plates` models, not slots, because Flukt takes them as numbers. A Monte Carlo study cannot vary them, and the plates do not shade one another, as Flukt's plates do not.

**Effect.** The torques of sunlight, the Earth's radiation and the air have no spread in a Monte Carlo study, beyond the attitude and the orbit's. A body that shades its own arrays gets more torque from them than it should.

**Why acceptable.** The residual dipole and the inertia have their uncertainties; the plates' optical properties are known better than the satellite's magnetic cleanliness.

**What would remove it.** Plates whose properties are expressions, which is Flukt's to decide.

## Importing plates

`rigg import --plates` puts a CSV file of plates into a vehicle's `plates` model (`docs/templates.md`, "spacecraft.satellite").

### The file's axes are the body's

**What.** The file's positions and normals are taken in the body axes. Its origin may be anywhere, but its axes may not be turned from the body's, nor point the other way.

**Effect.** A file from a CAD model whose axes differ from the body's gives wrong plates.

**Why acceptable.** A satellite's body axes are usually its mechanical axes, which its CAD model uses.

**What would remove it.** An option that turns the file's axes, as the tables' `--forward` turns the axis of positions.

## Importing a sounding

`rigg import` puts a sounding's wind and air into a scenario (`docs/user_guide.md`, "Importing a sounding"). It is used for balloons, and can be used for any vehicle.

### The wind changes with height only

**What.** The sounding gives the wind at one place and one time, so the scenario's wind changes with altitude but not with place or time. Above the sounding's top the wind stays as it is there, and below its bottom as it is there. The vertical wind is zero. A radiosonde drifts tens of kilometres as it rises, and its sounding mixes the wind of those places.

**Effect.** A balloon's flight lasts two to three hours and drifts tens to over a hundred kilometres, through weather that moves and changes. The further the balloon drifts, and the longer after the sounding it flies, the more the wind it meets differs from the sounding's.

**Why acceptable.** One sounding, or one forecast at the launch site, is how flight planners such as ASTRA start, and what launch crews have.

**What would remove it.** The wind of a forecast in four dimensions, such as GFS, which ASTRA downloads; Flukt would need tables of four inputs for it.

### Heights above sea level are taken as altitudes

**What.** The sounding's heights are taken as altitudes above the ellipsoid, which the tables are over (`geo.altitude`). Soundings give heights above mean sea level, which differs from the ellipsoid by the geoid's height, up to 100 m. Geopotential heights are converted to geometric ones only if the user says the heights are geopotential, as many soundings' are.

**Effect.** Where the geoid stands about 40 m above the ellipsoid, as in southern Norway, the wind and the air are those 40 m lower. Geopotential heights taken as geometric put the air 140 m too low at 30 km.

**Why acceptable.** The wind and the air change little over 40 m, much less than a sounding's own error.

**What would remove it.** A geoid model, which Flukt does not have.

### The air is dry, and the standard atmosphere above the sounding

**What.** The air has the sounding's pressure and temperature, and the gas constant of dry air. Humidity, which makes air lighter, is left out. Above the sounding's top the air is the US Standard Atmosphere 1976, its temperature shifted to meet the sounding's at the top and the shift fading out over 10 km, with the pressure from the hydrostatic equation. That way the pressure and the temperature are continuous at the top, and above 10 km over the top the temperature is the standard's.

**Effect.** Air at 30 degrees C and 70 % relative humidity is 1 % lighter than dry air at the same pressure and temperature; a balloon's lift is 1 % less there, near the ground only. Above the sounding's top the air is the standard's, not the day's: a balloon that rises above the sounding bursts where the standard atmosphere would swell it to its burst diameter.

**Why acceptable.** A sounding's humidity matters to the lift only in warm, humid air near the ground. The virtual temperature, which takes the humidity into account, can be given as the temperature. A radiosonde's sounding ends where its own balloon burst, often near 30 km, so another balloon's flight seldom goes far above it.

**What would remove it.** A column of humidity, from which Rigg would write the virtual temperature.
