# Flukt's example launcher, in the template rocket.guided

Flukt comes with an example of a launcher, `examples/vehicles/example_launcher`: a made-up launcher of two stages for studies of performance, with three degrees of freedom. Its attitude follows a pitch program given as a table of the time, its drag is one coefficient of the Mach number, and its thrust is corrected for the air's pressure. It has a check case of its own, `checks/ascent.jsonc`: due east from 28.6 degrees north, until the second stage's propellant is gone. This check sets the same launcher up in the template `rocket.guided` and flies it through the same flight, to show that the template's layout is Flukt's physics and nothing else.

The test (`tests/unit/test_example_launcher.cpp`) does what a user would:

1. `rigg new` from the template, into `build/.../tests/example_launcher_design`.
2. `rigg fill` of the slots with the example's numbers: each stage's dry and propellant masses and stations, its thrust, specific impulse and nozzle's exit area, and the reference area. The fairing's mass is zero, and there is no tower and no pitch-over, so that the first stage's pitch program flies from lift-off, as the example's does. The first stage has no coast, and the second stage lights 4 s after the first burns out, as in the example.
3. The example's drag goes into the template's axial and normal force: C_A = C_D cos(alpha_total) and C_N = C_D sin(alpha_total), from the example's own table. They add up to the drag along the air's velocity at any angle of attack. This is the one thing written by hand in the vehicle file, as variables that the slots name.

The scenario, `ascent.jsonc` here, is the example's check case flown with the template's profile `ascent_3dof`, whose attitude follows the guidance's commands. It has the same pitch program, from the first stage's slot `first_program`, the same Earth, gravity and air, and the same records. There is no kick, and the orbit's targets are out of reach, so each stage burns out as the example's does.

## What it finds

Both are flown with the integrator's tolerances at 1e-12, the example's own, so that what is left is the difference of the layouts and not the integrator's error. The two flights agree row by row through 413 s, from the pad to the second stage's burnout:

| Quantity | Largest difference | Largest value in the flight |
|---|---|---|
| Height | 0.08 mm | 276 km |
| Speed | 4.8e-7 m/s | 8715 m/s |
| Mass | 5e-9 kg | 13700 kg |
| Periapsis | 0.9 mm | 6370 km below the surface, at lift-off |
| Time of the burnout | 7e-11 s | 412.8 s |

Each is within 3e-10 of the quantity's largest value. These are differences of rounding, through the integrator's error control: the two sides compute the same forces by different paths, such as the drag as its axial and normal parts. The test allows a millionth.

The template's flight has more rows than the example's. A recorder writes a row before and after each change of phase, and the template's profile has more phases, several of which end at once: at lift-off, and at the first stage's burnout, where its coast of no time and its separation end together. The test pairs the first and the last rows of each moment. The template also has two moments that the example does not: the gravity turn's event at 25 s, which the pitch program leaves alone, and the fairing's jettison at 169 s, of no mass here. The test checks that these are the only rows without a pair.

The flights are written beside the design, `example_ascent.csv` and `flukt_example.csv`, to look at.
