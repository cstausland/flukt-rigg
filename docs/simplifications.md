# Simplifications

What Rigg's templates leave out, as Flukt's `docs/simplifications.md` does for Flukt itself: what each is, how large its effect is, why it is acceptable, and what would remove it. Rigg adds no physics of its own (`docs/design.md`): a template's simplifications are choices of how it lays Flukt's models out.

## rocket.passive_axisymmetric

The first draft of the template, from part 1 of the plan.

### The axial force is the drag at zero angle of attack

**What.** The template takes the slot `cd`, the drag coefficient at zero angle of attack, as Flukt's axial force coefficient at every angle of attack (`"ca": "ca_factor * cd"`).

**Effect.** At zero angle of attack the two are the same. At an angle of attack the drag is `CA cos(alpha) + CN sin(alpha)`, and the real axial force changes too. A stable rocket flies at a few degrees after leaving the rail, where cos(alpha) is above 0.996 and the normal force carries the rest. Just after the rail, in a crosswind, the angle can be larger: about 10 degrees for a moment in the template's starting scenario.

**Why acceptable.** Small rockets are usually described this way, with one drag curve of Mach number, and the user's data are usually given so.

**What would remove it.** A table of the axial force over Mach number and angle of attack, or a conversion of the drag on import (part 2 of the plan).

### The mass properties are tables of time

**What.** The mass, the centre of mass and the inertia are tables of the time since ignition. They do not follow the thrust: `thrust_factor`, which a Monte Carlo study varies, changes the thrust but not how fast the propellant burns.

**Effect.** The factor therefore stands for a motor that gives more or less thrust from the same propellant burnt at the same rate, such as one of higher specific impulse, and not for one that burns faster. A motor that burns 2 % faster loses its mass 2 % sooner, which the tables do not follow: for the example rocket, with 3.1 kg of propellant in 25 kg, the mass during the burn is then off by up to about 0.06 kg (2 % of 3.5 s at 0.9 kg/s), 0.25 %.

**Why acceptable.** Mass properties against time are what most motor data and mass budgets give, and what the user's own tools give. The error is far below the 2 % of the factor itself.

**What would remove it.** Mass properties from Flukt's parts, with the propellant burnt by the motor's mass flow; or a slot for the mass flow, scaled by the same factor.

### No jet damping

**What.** The motor has no nozzle position or mass flow, so Flukt leaves out the terms of the changing mass: the jet damping and the others.

**Effect.** The jet damping adds pitch and yaw damping while the motor burns, about the mass flow times the square of the distance from the centre of mass to the nozzle. For the example rocket this is about 0.9 kg/s times (0.9 m)^2, 0.7 N m s. Its aerodynamic damping, `cmq` times q S L^2 / (2 V), is about 1.8 N m s at 100 m/s: the jet damping would add some 40 % while the motor burns, and more at lower speeds. The example's `cmq` is made up and low; a real rocket's fins usually damp several times more, and the jet damping is then some 10 % of the damping during the burn. After burnout there is none.

**Why acceptable.** Only for this first draft: the burn is short (3.6 s of a 160 s flight), and the rocket is already stable without it. It is not small, and part 2 should remove it.

**What would remove it.** The nozzle's position and the mass flow given to the motor, as slots (part 2 of the plan); the RocketPy check case will show how much it matters.

### The normal force is linear in the sine of the angle of attack

**What.** The normal force coefficient is `cna sin(alpha_total)`, with `cna` a table of Mach number only.

**Effect.** The body's lift at larger angles of attack, which grows with the square of the angle, is left out. Below about 10 degrees it is small for a slender rocket.

**Why acceptable.** Passive rockets fly at small angles of attack, and their data are usually given as a slope.

**What would remove it.** A table of the normal force over Mach number and angle of attack, as the template `rocket.guided` will have.

### No dynamics of the parachute

**What.** Under the parachute the rocket flies with three degrees of freedom, as a point with the parachute's drag: it does not swing under the canopy.

**Effect.** The descent rate and the drift with the wind are right; the swinging, and the loads of the opening, are not modelled.

**Why acceptable.** The template is for the flight up and the landing point.

**What would remove it.** Flukt's parachute with the rocket under it in six degrees of freedom, the risers at `position`.
