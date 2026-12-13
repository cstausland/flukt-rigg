# Flukt's example weather balloon, in the template aerostat.balloon

Flukt comes with an example of a weather balloon, `examples/weather_balloon.jsonc`. A latex balloon with 0.58 kg of helium lifts a 1.0 kg radiosonde and a 0.1 kg parachute from 150 m, growing as the air thins, until it bursts at 333 m^3 near 32 km. The radiosonde then comes down on its parachute, without the envelope. Its drag coefficient is 0.3 on the area of a sphere of the gas's volume, and it carries half the air it displaces. A 10 m/s wind from the west carries it east. This check sets the same balloon up in the template `aerostat.balloon` and flies it through the same flight, to show that the template's layout is Flukt's physics and nothing else.

The test (`tests/unit/test_weather_balloon.cpp`) does what a user would:

1. `rigg new` from the template, into `build/.../tests/weather_balloon_design`.
2. `rigg fill` of the slots with the example's numbers:
   - the gas constant, 2077.1 J/(kg K);
   - the free lift that gives 0.58 kg of helium: 0.58 (R_gas / R_air - 1) - 2.3 kg, about 1.317 kg;
   - the envelope's 1.2 kg, and the payload's 1.1 kg;
   - the burst diameter of a sphere of 333 m^3, about 8.60 m, and no remains of the envelope after the burst;
   - no drag of the payload, a drag coefficient of 0.3, an added mass of a half;
   - the parachute's drag area of 0.8 m^2, filling in 1.5 s.

Nothing in the vehicle file is written by hand. The scenario, `flight.jsonc` here, is the example's flight with the template's vehicle: the same Earth, gravity, air, wind, start and records.

## What it finds

Both are flown with the integrator's tolerances at 1e-12, so that what is left is the difference of the layouts and not the integrator's error. The two flights agree row by row, 761 rows through 7574 s, from the launch to the burst after 4611 s and the landing:

| Quantity | Largest difference | Largest value in the flight |
|---|---|---|
| Height | 4.1e-8 m | 32.5 km |
| Latitude | 3.5e-13 degrees | 60 degrees |
| Longitude | 1.2e-12 degrees | 16.4 degrees |
| Rate of descent | 6.4e-10 m/s | 43.9 m/s |
| Volume | 2.1e-9 m^3 | 333 m^3 |
| Time of the landing | 8.0e-9 s | 7574 s |

Each is within 1.5e-11 of the quantity's largest value, and the height within 1.3e-12. These are differences of rounding, through the integrator's error control: the two sides compute the same forces by different paths, such as the mass of the gas from the free lift. The test allows a millionth.

The flights are written beside the design, `example_flight.csv` and `flukt_example.csv`, to look at.
