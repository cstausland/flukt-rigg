# The Basilisk check of spacecraft.satellite

Basilisk is the astrodynamics framework of the AVS Laboratory at the University of Colorado Boulder, open source under the ISC licence at <https://github.com/AVSLab/basilisk>, with wheels for Windows on PyPI (`bsk`). Missions fly its flight software, and it is checked against them. This check flies the template's starting satellite in both programs: from its tumble after the separation, through the detumbling and the pointing at the Sun, to the pointing at the Earth. Basilisk flies it with its own spacecraft, reaction wheels, torque rods, gravity gradient and facets, and with its own flight software for the pointing. So the check compares the template's control laws with another implementation as well as Flukt's physics with Basilisk's.

## The flight

The satellite is the template's starting satellite, as `rigg new` writes it: 50 kg, a bus of 0.5 by 0.5 by 0.6 m, four wheels in a pyramid, torquers of 5 A m^2 and a magnetometer that samples twice a second. `flight.jsonc` flies it in the orbit of the scenario `deployment`: sun-synchronous at 550 km, from 21 June 2026, tumbling at 5 degrees a second. It changes four things in the vehicle, through its `changes`:

- **A perfect magnetometer**, with no noise, bias or resolution: the two programs would draw different noise.
- **Wheels without friction.** Basilisk's Coulomb friction fades in as the speed rises from zero in another way than Flukt's. Its viscous friction acts on the wheel's speed relative to the body, which with Flukt's equation for the wheels (below) is not Flukt's speed. With the template's viscous friction of 1e-8 N m s, the rates in the tumble differ by 1.8e-6 rad/s after 300 s, and without it by 1.7e-8.
- **Arrays of no area.** The arrays turn to follow the Sun, which Basilisk's facets could do only through a module of their own. With no area they push on nothing, and the bus's six plates are the surfaces.
- **The detumbling ends at 4000 s**, rather than when the rate falls below `detumbled_rate`, at 3861.3 s. Basilisk's flight software runs on whole seconds, and the pointing starts with the phase. The scenario's `phases` changes the phase's `until`.

The pointing at the Earth starts at 7000 s, the scenario's `nadir_time`, and the flight ends at 10000 s.

The environment is one that both programs have:

- **Gravity:** a round Earth with J2: WGS84's mu and radius and EGM2008's J2, through Basilisk's spherical harmonics to degree 2.
- **The Earth's turning:** Flukt's `run.earth_orientation: "simple"`, the Earth turning about the inertial z axis at the IERS rate of its rotation angle. Basilisk's dipole and J2 are along that axis, since its Earth's frame here is the inertial one.
- **The magnetic field:** a dipole of -30000 nT at the equator's surface (g10), along the Earth's axis, in both.
- **The air:** an exponential atmosphere, 6e-13 kg/m^3 at 550 km and a scale height of 65 km, turning with the Earth. Flukt's `exponential` atmosphere; Basilisk's `exponentialAtmosphere`, with its `zeroWindModel` for the air's turning.
- **The Sun**, with its shadow. Flukt's ephemeris puts the Sun, and Basilisk is given the same: `sun.csv` is Flukt's record of where the Sun is, every 60 s, which `fly_basilisk.py` interpolates.

## What each does

The test (`tests/unit/test_basilisk.cpp`) writes the template's starting design with `rigg new`, puts `flight.jsonc` beside its scenarios and flies it with Flukt, the integrator's tolerances at 1e-10. It records every 10 s: the attitude error as modified Rodrigues parameters and its angle, the body's rates, the wheels' speeds, the torquers' dipoles, the position, the Sun's visible fraction and the magnetometer's field. It checks that the Sun is still where `sun.csv` says, to 1e-9, and compares the rest with Basilisk's flights, kept here.

Basilisk (`fly_basilisk.py`) flies:

- **The spacecraft:** one hub with the mass, the centre of mass and all the inertia, the wheels' as if locked, as the template's slots have it. Basilisk's balanced wheels add no inertia of their own, so the hub holds it.
- **The wheels:** Basilisk's reaction wheels, balanced, of the template's axes, inertia, largest torque and top speed, with no mass and no inertia across their axes.
- **The torquers:** Basilisk's torque rods, three along the body axes, and a fourth, fixed, for the residual dipole.
- **The disturbances:** Basilisk's gravity gradient, and its facets for sunlight and drag with the bus's six plates, with their optical properties and drag coefficient.
- **The integrator:** RKF78, with tolerances of 1e-10, on a step of 0.01 s.
- **The flight software**, once a second, on the true state (`simpleNav` without errors), as the template's:
  - the target at the Sun: a Python module of the template's target, body -z at the Sun and body y towards the inertial z axis, since Basilisk's `sunSafePoint` holds no second axis;
  - the target at the Earth: `hillPoint`, and `attTrackingError` with the turn from Basilisk's Hill frame to Flukt's local orbit frame;
  - the law: `mrpFeedback`, with the template's gains and no integral;
  - the wheels' shares: `rwMotorTorque`, by the minimum-norm inverse over the four axes;
  - the B-dot law and the unloading: a Python module of the template's laws, since Basilisk has neither in the same form;
  - the magnetometer: a Python module that samples the field in body axes twice a second, after the flight software, so that the torquers read the sample of half a second before, as Flukt's controllers do (`docs/templates.md`, "spacecraft.satellite").

  A Python module also has the wheels and the rods take their commands as soon as the flight software gives them, as Flukt's controllers do; otherwise they would take them at their next step. The torquers' law and the pointing switch at 4000 s and 7000 s, between runs of the simulation.

## Flukt's wheels and Basilisk's

Flukt's `reaction_wheel` turns a wheel by `Js dW/dt = T - friction`, with W its speed relative to the body. The full equation has `Js (dW/dt + a . dw/dt)` on the left, with a the wheel's axis and w the body's rate. Flukt leaves out the second term. So a Flukt wheel's speed relative to the body changes only by its motor's torque: when the body's rate about its axis changes, the wheel turns with the body, as if its motor held it. Basilisk's wheel keeps its own speed in space, and the body turns under it. When the motor drives the wheel, the body answers in Flukt as if its inertia about the wheel's axis were larger by the wheel's: 8.5e-5 of the starting satellite's inertia about z. This is Flukt's, and is reported to Flukt rather than changed here (`docs/design.md`, section 21).

So `fly_basilisk.py` flies Basilisk twice:

- **`basilisk.csv`, with Basilisk's wheels**, as they are.
- **`basilisk_flukt_wheels.csv`, with Flukt's equation** (`--flukt-wheels`). The hub holds the wheels' inertia about their axes a second time, and the wheels start at minus the body's rate about their axes. A Basilisk wheel's speed in space is then Flukt's wheel's speed relative to the body, and turns by the same equation; the records add the body's rate about the axes back. Without friction, which acts on the speed relative to the body, Basilisk then flies Flukt's equations.

In both, `mrpFeedback` is given the inertia less the wheels' about their axes, as Basilisk's law asks, so that its gyroscopic term is the template's.

## What it finds

The largest difference of each quantity in each phase, against Basilisk with Flukt's equation for the wheels and with its own:

| Quantity | Largest value | Tumble, to 4000 s | Sun, to 7000 s | Earth, to 10000 s | Basilisk's wheels: tumble | Sun | Earth |
|---|---|---|---|---|---|---|---|
| Rates | 0.073 rad/s | 1.7e-6 rad/s | 8.8e-7 | 1.3e-9 | 9.0e-4 | 1.5e-4 | 5.8e-7 |
| Attitude error's angle | 180 deg | 0.0079 deg | 0.0036 | 9e-6 | 1.3 | 0.83 | 0.0014 |
| Wheels' speeds | 174 rad/s | 0 | 0.0093 rad/s | 0.00087 | 0.11 | 2.2 | 0.022 |
| Torquers' dipoles | 5 A m^2 | 5.5e-4 A m^2 | 6.7e-5 | 4.6e-6 | 0.088 | 0.012 | 1.1e-4 |
| Magnetometer's field | 4.7e-5 T | 5.5e-9 T | 2.9e-9 | 6.9e-12 | 1.3e-6 | 5.2e-7 | 6.6e-10 |
| Position | 6900 km | 0.8 mm | 3.7 mm | 3.2 mm | 6.6 mm | 14 mm | 20 mm |
| Sun's visible fraction | 1 | 3.1e-4 | 7.4e-5 | 2.5e-4 | the same | | |

In both programs the satellite detumbles from 5 degrees a second to 0.49 degrees a second by 4000 s. It then points at the Sun to within 1 degree 440 s after the turn, and within 0.57 degrees from 600 s after it, against the disturbances' pull. From 7000 s it points at the Earth to within 1 degree 360 s after the turn, and within 0.15 degrees from 600 s after it.

The differences, from the largest:

- **Flukt's wheels.** With Basilisk's own wheels, the tumble differs by a percent of the rates. In the tumble the wheels are idle. Flukt's turn with the body, as if locked, while Basilisk's spin on as the body turns under them. The detumbling then works on a different tumble, and the satellite starts the Sun's pointing 0.83 degrees and 4.8e-5 rad/s apart. The pointing takes that out: by 7000 s the two agree to 1e-4 degrees and 4e-9 rad/s. In the turn to the Earth, where the wheels drive hardest, they come apart again, by up to 5.8e-7 rad/s, 0.0014 degrees and 1.3e-4 of the wheels' speeds, as Flukt's body answers its wheels as if it had more inertia about their axes. By 7600 s the rates agree to 5e-9 rad/s again.
- **Basilisk's step.** With Flukt's equation for the wheels, the tumble differs by 2.3e-5 of the rates. Basilisk holds what its modules give over each step of 0.01 s: the field, the air, the shadow and the torques of the rods and facets. Flukt follows them through its integrator's steps. The B-dot law magnifies the difference, since it acts on the change of the field. Halving Basilisk's step halves the differences, and halving it again halves them again: over the first 2000 s, the rates differ by 1.7e-6, 8.1e-7 and 3.9e-7 rad/s at steps of 0.01, 0.005 and 0.0025 s, and the dipoles by 5.5e-4, 2.7e-4 and 1.4e-4 A m^2. Extrapolated to a zero step, Basilisk comes within 3.6e-8 rad/s and 5.2e-6 A m^2 of Flukt, 50 to 100 times closer. In the pointing the control takes the differences out, and at the Earth the rates agree to 1.3e-9 rad/s. The kept flights are at 0.01 s, which takes five minutes.
- **The Sun's size.** Basilisk takes the Sun's radius as 695,000 km, Flukt as 695,700 km. In the penumbra the visible fractions differ by up to 3.1e-4.
- **The orbit.** The positions agree to 4 mm with Flukt's wheels, and to 2 cm with Basilisk's, whose different attitudes give a different drag and push of sunlight.

The test holds Flukt to this, phase by phase, each quantity within a fraction of its largest value in the flight. With Flukt's equation for the wheels, 2e-4 in the tumble, 1e-4 in the Sun's pointing and 2e-5 in the Earth's. With Basilisk's wheels, 2e-4 in the Earth's pointing, after the control has taken the tumble's difference out. In both, the Sun's visible fraction within 1e-3 and the position within 5 cm throughout. It also checks the pointing: within 1 degree from 500 s after each turn; from 600 s after, within 0.6 degrees at the Sun and 0.2 at the Earth.

## Running Basilisk again

The test needs neither Basilisk nor Python: it reads the files here. To make them again, in an environment of its own (the check used Python 3.13 and `bsk` 2.12.2):

```
py -3.13 -m venv build/bsk-venv
build/bsk-venv/Scripts/python -m pip install bsk==2.12.2
build/bsk-venv/Scripts/python tests/basilisk/fly_basilisk.py
build/bsk-venv/Scripts/python tests/basilisk/fly_basilisk.py --flukt-wheels
```

Each run takes about five minutes. If Flukt's flight changes, the Sun's record comes first: the test writes it to `build/<preset>/tests/basilisk_design/sun.csv`, to copy here before Basilisk runs.
