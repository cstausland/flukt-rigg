# Flukt's light aircraft, in the template aircraft.propeller

Flukt comes with an example of a light aircraft, `examples/light_aircraft.jsonc`: a made-up two-seat trainer that takes off, climbs to 300 m, cruises, comes down and lands. It is written by hand, as one scenario, with its own way of laying the aircraft out. This check sets the same aircraft up in the template `aircraft.propeller` and flies it through the same flight, to show that the template's layout is Flukt's physics and nothing else.

The test (`tests/unit/test_light_aircraft.cpp`) does what a user would:

1. `rigg new` from the template, into `build/.../tests/light_aircraft_design`.
2. `rigg remove` of the template's three wheels, and `rigg add` of the example's, under the example's names: `nose_gear`, which steers, and `left_gear` and `right_gear`, with the left and the right brake. The tail skid stays.
3. `rigg fill` of the slots with the example's numbers: its mass and inertia, its wing, its propeller, the positions and the springs of its wheels.

The example's coefficients are its own expressions, put into the template's sums as terms that Rigg notes but does not check. Three things are written differently, because the template's layout differs from the example's:

- The example gives the drag and the side force in the stability axes, and the template in the wind axes, so the terms turn them through the sideslip: `C_D = C_D,s cos(beta) - C_Y,s sin(beta)` and `C_Y = C_D,s sin(beta) + C_Y,s cos(beta)`. The lift is the same in both.
- The example's rudder is positive yawing right, the template's positive trailing edge left, so the rudder's terms and the nose wheel's steering change sign, and the scenario gives the vehicle the pilot's rudder negated.
- The example's engine gives a torque that follows the air's density, and the template's engine a power. The power is the torque times the propeller's speed. A vehicle file cannot read the air's density itself, so the design has an input `air_density`, which the scenario gives as `atmosphere.density`.

The propeller has a fixed pitch (the lowest and highest the same, so the governor never moves the blades), no P-factor and a straight shaft. There is no fuel, as in the example. The engine's power is the example's at every speed, so the propeller's speed follows the same torques. The scenario, `light_aircraft.jsonc` here, is the example's own flight: the same phases, the same pilot of PID controllers and the same records.

## What it finds

Both are flown with the integrator's tolerances at 1e-11, tighter than the example's 1e-8, so that what is left is the difference of the layouts and not the integrator's error. The two flights agree row by row through 284 s, from rest to a stop after 11 km:

| Quantity | Largest difference | Largest value in the flight |
|---|---|---|
| Height above the runway | 0.04 um | 302 m |
| Distance from the start | 1 um | 11.2 km |
| Airspeed | 3e-8 m/s | 50.4 m/s |
| Angle of attack, above 5 m/s | 1.3e-7 deg | 8.5 deg |
| Pitch | 1.6e-7 deg | 10.1 deg |
| Roll | 8.6e-8 deg | 0.88 deg |
| Propeller speed | 1.2e-6 rpm | 2567 rpm |
| Thrust | 1.6e-6 N | 2517 N |
| Load on a main wheel | 0.0003 N | 3600 N |
| Time the run ends | 0.03 us | 284.3 s |

Each is within a ten-millionth of the quantity's largest value. They are the differences of rounding, through the integrator's error control: the two sides compute the same forces by different paths, such as the propeller's torque as its power over its speed. The test allows a millionth. The angle of attack is compared only above 5 m/s, the example's least airspeed for its rates. At the stop, at 0.2 m/s, a ten-millionth of a metre a second moves it by 1e-5 degrees.

The template's flight has one row more than the example's. At 143.7 s, in the dive into the approach at idle, the propeller runs past the end of its tables, at an advance ratio of 1. Flukt warns that it has left the vehicle's envelope and records the moment. The example's tables are in a scenario, not a vehicle file, so it has no envelope to leave. The rows are paired by their time, and the test checks that this is the only one without a pair.

The flights are written beside the design, `light_aircraft.csv` and `flukt_example.csv`, to look at.
