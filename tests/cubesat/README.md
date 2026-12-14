# Flukt's example CubeSat, in the template spacecraft.satellite

Flukt comes with an example of a CubeSat that detumbles, `examples/cubesat_detumble.jsonc`. A 3U CubeSat of 4 kg, its long axis along x, leaves its deployer tumbling at some 10 degrees a second in an orbit at 500 km. Its magnetorquers slow it with the B-dot law: each torquer's dipole opposes the change of the field that its magnetometer measures, `m = -k dB/dt`, within 0.2 A m^2. The magnetometer has a little noise and samples twice a second; the law runs once a second. The residual dipole of the electronics, the gravity gradient and J2 act on it, in the Earth's field from IGRF-14. This check sets the same CubeSat up in the template `spacecraft.satellite` and flies it through the same flight, to show that the template's detumbling is Flukt's physics and nothing else.

The test (`tests/unit/test_cubesat.cpp`) does what a user would:

1. `rigg new` from the template, into `build/.../tests/cubesat_design`.
2. `rigg remove` of the four wheels: the example has none.
3. `rigg fill` of the slots with the example's numbers:
   - the mass of 4 kg, and the inertia of 0.0067, 0.0419 and 0.0419 kg m^2 with no products, about the centre of mass at the reference point;
   - torquers of 0.2 A m^2, the B-dot law's gain of 2e4 A m^2 s/T, and the residual dipole of (0.002, -0.001, 0.003) A m^2;
   - the magnetometer's noise of 1e-8 T/sqrt(Hz), no bias, and a resolution of 1e-9 T;
   - a `detumbled_rate` of zero, so that the flight stays in the phase `detumble`, as the example does not point.
4. `rigg import --plates` of one plate of no area (`no_plates.csv`) into the models `surfaces` and `arrays`: the example has no surfaces for light or air to push on, and a plates model needs one plate.

Nothing in the vehicle file is written by hand. The scenario, `detumble.jsonc` here, is the example's flight with the template's vehicle: the same Earth, epoch, gravity, field, orbit, tumble and records.

## What it finds

Both are flown with the integrator's tolerances at 1e-12, so that what is left is the difference of the layouts and not the integrator's error. The two flights agree row by row, 1081 rows through three hours, as the rate falls from 10.1 to 0.15 degrees a second:

| Quantity | Largest difference | Largest value in the flight |
|---|---|---|
| Rate about x, y and z | 9.4e-12 degrees a second | 8.2 degrees a second |
| The field in body axes | 1.7e-15 T | 4.7e-5 T |
| The magnetometer's samples | none | 4.7e-5 T |
| The torquers' dipoles | none | 0.087 A m^2 |
| Latitude | 8.1e-13 degrees | 82.7 degrees |
| Longitude | 6.3e-12 degrees | 180 degrees |
| Altitude | 3.8e-8 m | 515 km |

Each is within 1.2e-12 of the quantity's largest value. The magnetometer draws the same noise in both, from the stream named after it, and its samples and the dipoles they give are the same to the last bit. What differs comes from rounding through the integrator's error control: the template adds the moments of its models in another order, its plates add nothing, and its `sunlight` model makes the integrator stop at the edges of the Earth's shadow. The test allows a millionth.

The flights are written beside the design, `example_detumble.csv` and `flukt_example.csv`, to look at.
