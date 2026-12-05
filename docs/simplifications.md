# Simplifications

What Rigg's templates leave out, as Flukt's `docs/simplifications.md` does for Flukt itself: what each is, how large its effect is, why it is acceptable, and what would remove it. Rigg adds no physics of its own (`docs/design.md`): a template's simplifications are choices of how it lays Flukt's models out. Flukt's own simplifications hold as well.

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
