"""Flies the starting satellite of the template spacecraft.satellite in Basilisk, for the check
against Flukt (README.md in this folder): the satellite of templates/spacecraft.satellite/
vehicle.jsonc in the orbit of deployment.jsonc, tumbling after its separation, as flight.jsonc
flies it in Flukt. The torquers slow it by the B-dot law until 4000 s; the wheels then point it
at the Sun, and from 7000 s at the Earth.

Basilisk's own parts fly it: its spacecraft with the reaction wheels, the torque rods, the
gravity gradient, and facets for sunlight and drag; the Earth's gravity with J2, its magnetic
dipole, an exponential atmosphere turning with the Earth and the Sun's shadow; and its flight
software for the pointing: the target at the Earth from hillPoint, the error from
attTrackingError, the law from mrpFeedback and the wheels' shares from rwMotorTorque. Basilisk
has neither the B-dot law, the unloading of the wheels nor the template's target at the Sun in
the same form, so they are written here as Python modules of Basilisk's, from the template's
equations.

The Sun is where Flukt's ephemeris puts it: sun.csv is Flukt's record of it (flight.jsonc's
recorder "sun"), which Basilisk is given through a module that writes the Sun's message.

Run it in an environment of its own, with Basilisk:

    python -m venv bsk-venv
    bsk-venv/Scripts/python -m pip install bsk==2.12.2
    bsk-venv/Scripts/python tests/basilisk/fly_basilisk.py

It writes basilisk.csv next to itself: the flight every 10 s, with Flukt's names for the columns.
With --flukt-wheels it turns the wheels by Flukt's equation instead (README.md), and writes
basilisk_flukt_wheels.csv. A file named on the command line is written instead.
"""

import bisect
import csv
import math
import pathlib
import sys
import tempfile

import numpy as np
from Basilisk.architecture import messaging, sysModel
from Basilisk.fswAlgorithms import (attTrackingError, hillPoint, mrpFeedback,
                                    rwMotorTorque)
from Basilisk.simulation import (GravityGradientEffector, MtbEffector, eclipse,
                                 exponentialAtmosphere, facetDragDynamicEffector,
                                 facetSRPDynamicEffector, magneticFieldCenteredDipole,
                                 reactionWheelStateEffector, simpleNav, spacecraft,
                                 svIntegrators, zeroWindModel)
from Basilisk.utilities import (RigidBodyKinematics as rbk, SimulationBaseClass, macros,
                                orbitalMotion, simIncludeGravBody, simIncludeRW)

HERE = pathlib.Path(__file__).resolve().parent

# The Earth as Flukt has it (WGS84's mu and radius, EGM2008's J2, the IERS rate of the Earth
# rotation angle), but round.
MU = 3.986004418e14
RADIUS = 6378137.0
J2 = 1.08262982131e-3
EARTH_RATE = 2.0 * math.pi * 1.00273781191135448 / 86400.0
G10 = -30000e-9  # the dipole at the equator's surface, T

# The starting satellite of the template (vehicle.jsonc).
MASS = 50.0
INERTIA = np.array([[4.3, -0.02, 0.03], [-0.02, 2.5, -0.01], [0.03, -0.01, 3.9]])
CENTER_OF_MASS = [0.005, -0.003, 0.02]
WHEEL_AXES = [np.array(a, float) / np.linalg.norm(a)
              for a in ([1, 1, 1], [-1, 1, 1], [-1, -1, 1], [1, -1, 1])]
WHEEL_INERTIA = 2.5e-4
WHEEL_MAX_TORQUE = 0.01
WHEEL_MAX_SPEED = 628.0
TORQUER_MAX = 5.0
RESIDUAL = np.array([0.05, -0.03, 0.08])
BDOT_GAIN = 3.0e6
POINTING_K = 0.0075
POINTING_P = 0.18
UNLOAD_GAIN = 0.001
# The bus's plates: area, outward normal, centre; all with specular 0.1, diffuse 0.2 and a drag
# coefficient of 2.2. The arrays have no area in the check.
PLATES = [(0.3, [1, 0, 0], [0.25, 0, 0]), (0.3, [-1, 0, 0], [-0.25, 0, 0]),
          (0.3, [0, 1, 0], [0, 0.25, 0]), (0.3, [0, -1, 0], [0, -0.25, 0]),
          (0.25, [0, 0, 1], [0, 0, 0.3]), (0.25, [0, 0, -1], [0, 0, -0.3])]
SPECULAR, DIFFUSE, DRAG_COEFFICIENT = 0.1, 0.2, 2.2

# The flight: flight.jsonc. Basilisk holds what its modules give over each step of the
# dynamics (the field, the air, the shadow), where Flukt follows them
# through its integrator's steps: a step of 0.01 s keeps that small next to what the check
# compares (README.md). The flight software runs once a second and the magnetometer samples
# twice, as the template's controllers do.
TUMBLE = [0.05, -0.06, 0.04]  # rad/s, relative to inertial space, body axes
DETUMBLE_END = 4000.0
NADIR_TIME = 7000.0
STOP_TIME = 10000.0
RECORD_EVERY = 10.0
DYNAMICS_STEP = 0.01
CONTROL_STEP = 1.0
MAGNETOMETER_STEP = 0.5


def read_sun(path):
    """The Sun's place relative to the Earth, inertial frame, from Flukt's record of it."""
    times, places = [], []
    with open(path, newline="") as f:
        rows = csv.DictReader(line for line in f if not line.startswith("#"))
        for row in rows:
            t = float(row["time"])
            r = np.array([float(row[f"state.position.{c}"]) for c in "xyz"])
            d = np.array([float(row[f"sunlight.direction.{c}"]) for c in "xyz"])
            place = r + float(row["sunlight.distance"]) * d
            if times and t == times[-1]:
                places[-1] = place
            else:
                times.append(t)
                places.append(place)
    return times, places


def wheel_speeds(speeds_msg, state_msg, flukt_wheels):
    """The wheels' speeds relative to the body; with Flukt's wheel equation, their speeds plus
    the body's rate about their axes, which that equation turns as Flukt turns its speeds."""
    speeds = np.array(speeds_msg().wheelSpeeds[:len(WHEEL_AXES)])
    if flukt_wheels:
        w = np.array(state_msg().omega_BN_B)
        speeds = speeds + np.array([a @ w for a in WHEEL_AXES])
    return speeds


class SunEphemeris(sysModel.SysModel):
    """Writes the Sun's message from Flukt's record of where the Sun is, interpolated."""

    def __init__(self, times, places):
        super().__init__()
        self.times, self.places = times, places
        self.sunOutMsg = messaging.SpicePlanetStateMsg()

    def Reset(self, now):
        self.UpdateState(now)

    def UpdateState(self, now):
        t = now / 1e9
        i = min(max(bisect.bisect_right(self.times, t) - 1, 0), len(self.times) - 2)
        u = (t - self.times[i]) / (self.times[i + 1] - self.times[i])
        p = messaging.SpicePlanetStateMsgPayload()
        p.PositionVector = list((1 - u) * self.places[i] + u * self.places[i + 1])
        p.VelocityVector = [0.0, 0.0, 0.0]
        p.J20002Pfix = np.eye(3).tolist()
        p.PlanetName = "sun"
        self.sunOutMsg.write(p, now, self.moduleID)


class SunPointing(sysModel.SysModel):
    """The template's target at the Sun: body -z at the Sun, body y as near the inertial z axis as
    it can be; at rest."""

    def __init__(self):
        super().__init__()
        self.scStateInMsg = messaging.SCStatesMsgReader()
        self.sunInMsg = messaging.SpicePlanetStateMsgReader()
        self.attRefOutMsg = messaging.AttRefMsg()

    def Reset(self, now):
        pass

    def UpdateState(self, now):
        r = np.array(self.scStateInMsg().r_CN_N)
        s = np.array(self.sunInMsg().PositionVector) - r
        s /= np.linalg.norm(s)
        b3 = -s
        b2 = (np.array([0.0, 0.0, 1.0]) - s[2] * s) / math.sqrt(max(1 - s[2] ** 2, 1e-12))
        b1 = np.cross(b2, b3)
        p = messaging.AttRefMsgPayload()
        p.sigma_RN = list(rbk.C2MRP(np.array([b1, b2, b3])))
        p.omega_RN_N = [0.0, 0.0, 0.0]
        p.domega_RN_N = [0.0, 0.0, 0.0]
        self.attRefOutMsg.write(p, now, self.moduleID)


class Magnetometer(sysModel.SysModel):
    """Samples the field in body axes every MAGNETOMETER_STEP, without errors, as the template's
    magnetometer does in flight.jsonc."""

    def __init__(self):
        super().__init__()
        self.scStateInMsg = messaging.SCStatesMsgReader()
        self.magInMsg = messaging.MagneticFieldMsgReader()
        self.sample = None

    def Reset(self, now):
        self.sample = None

    def UpdateState(self, now):
        bn = rbk.MRP2C(np.array(self.scStateInMsg().sigma_BN))
        self.sample = bn @ np.array(self.magInMsg().magField_N)


class Torquers(sysModel.SysModel):
    """The torque rods' commands, as the template's controllers torquer_x, _y and _z give them, from
    the magnetometer's sample from before this moment, as Flukt's controllers read it: in the
    detumbling the B-dot law, m = -k dB/dt, with dB/dt the change of that sample since the run
    before; afterwards the unloading of the wheels, m = k (h x B) / |B|^2. Within the rods'
    limits. Before the first sample they give nothing, and on the run that sees the first sample
    the B-dot law has no change to act on. The fourth rod is the residual dipole."""

    def __init__(self, magnetometer, flukt_wheels):
        super().__init__()
        self.magnetometer, self.flukt_wheels = magnetometer, flukt_wheels
        self.scStateInMsg = messaging.SCStatesMsgReader()
        self.rwSpeedsInMsg = messaging.RWSpeedMsgReader()
        self.mtbCmdOutMsg = messaging.MTBCmdMsg()
        self.detumbling = True
        self.previous = None
        self.dipole = np.zeros(3)

    def Reset(self, now):
        self.previous = None
        self.dipole = np.zeros(3)
        self.write(now)

    def UpdateState(self, now):
        field = self.magnetometer.sample
        if field is not None:
            if self.detumbling:
                change = np.zeros(3) if self.previous is None else (field - self.previous) / CONTROL_STEP
                m = -BDOT_GAIN * change
            else:
                speeds = wheel_speeds(self.rwSpeedsInMsg, self.scStateInMsg, self.flukt_wheels)
                h = sum(WHEEL_INERTIA * speeds[i] * a for i, a in enumerate(WHEEL_AXES))
                m = UNLOAD_GAIN * np.cross(h, field) / np.dot(field, field)
            self.dipole = np.clip(m, -TORQUER_MAX, TORQUER_MAX)
            self.previous = field
        self.write(now)

    def write(self, now):
        p = messaging.MTBCmdMsgPayload()
        p.mtbDipoleCmds = list(self.dipole) + [float(np.linalg.norm(RESIDUAL))]
        self.mtbCmdOutMsg.write(p, now, self.moduleID)


class Actuators(sysModel.SysModel):
    """Has the wheels and the rods read the commands of the flight software as soon as it gives
    them, as Flukt's controllers do: without it they would read them at their next step."""

    def __init__(self, *modules):
        super().__init__()
        self.modules = modules

    def Reset(self, now):
        pass

    def UpdateState(self, now):
        for m in self.modules:
            m.UpdateState(now)


class Recorder(sysModel.SysModel):
    """The flight every RECORD_EVERY seconds, with Flukt's names for the columns. As in Flukt's
    recorders, a row at a moment when the flight software runs shows the commands and the
    magnetometer's sample from before it ran. The attitude's error is to the inertial frame in
    the detumbling, which the template's target is without a pointing phase."""

    def __init__(self, torquers, magnetometer, flukt_wheels):
        super().__init__()
        self.torquers, self.magnetometer = torquers, magnetometer
        self.flukt_wheels = flukt_wheels
        self.scStateInMsg = messaging.SCStatesMsgReader()
        self.guidanceInMsg = messaging.AttGuidMsgReader()
        self.rwSpeedsInMsg = messaging.RWSpeedMsgReader()
        self.eclipseInMsg = messaging.EclipseMsgReader()
        self.rows = []

    def Reset(self, now):
        pass

    def UpdateState(self, now):
        every = macros.sec2nano(RECORD_EVERY)
        if now % every:
            return
        state = self.scStateInMsg()
        if self.torquers.detumbling:
            sigma = np.array(state.sigma_BN)
        else:
            sigma = np.array(self.guidanceInMsg().sigma_BR)
        speeds = wheel_speeds(self.rwSpeedsInMsg, self.scStateInMsg, self.flukt_wheels)
        field = self.magnetometer.sample
        if field is None:
            field = [math.nan] * 3
        self.rows.append([now / 1e9, *sigma, 4 * math.atan(np.linalg.norm(sigma)),
                          *state.omega_BN_B, *speeds, *self.torquers.dipole, *state.r_CN_N,
                          self.eclipseInMsg().shadowFactor, *field])


COLUMNS = ["time", "sigma_x", "sigma_y", "sigma_z", "pointing_error",
           "state.angular_velocity.x", "state.angular_velocity.y", "state.angular_velocity.z",
           "rw1.speed", "rw2.speed", "rw3.speed", "rw4.speed", "dipole_x", "dipole_y", "dipole_z",
           "state.position.x", "state.position.y", "state.position.z", "sunlight.illumination",
           "mag.field.x", "mag.field.y", "mag.field.z"]


def j2_file(folder):
    """Basilisk's gravity in its JPL format: normalised coefficients, C00 = 1 and C20 alone."""
    path = pathlib.Path(folder) / "j2.csv"
    c20 = -J2 / math.sqrt(5.0)
    rows = [f"{RADIUS!r},{MU!r},0.0,2,2,1,0,0", "0,0,1.0,0.0", "1,0,0.0,0.0", "1,1,0.0,0.0",
            f"2,0,{c20!r},0.0", "2,1,0.0,0.0", "2,2,0.0,0.0"]
    path.write_text("\n".join(rows) + "\n")
    return str(path)


def lvlh(r, v):
    """The local orbit frame's axes in inertial components, as rows: z at the Earth's centre, y
    against the orbit's angular momentum."""
    z = -r / np.linalg.norm(r)
    h = np.cross(r, v)
    y = -h / np.linalg.norm(h)
    return np.array([np.cross(y, z), y, z])


def fly(sun_path, out_path, folder, flukt_wheels=False):
    sim = SimulationBaseClass.SimBaseClass()
    dyn = sim.CreateNewProcess("dynamics", 300)
    fsw = sim.CreateNewProcess("software", 200)
    act = sim.CreateNewProcess("actuators", 100)
    dyn.addTask(sim.CreateNewTask("dyn", macros.sec2nano(DYNAMICS_STEP)))
    # The magnetometer samples after the flight software, which reads its sample from before.
    fsw.addTask(sim.CreateNewTask("fsw", macros.sec2nano(CONTROL_STEP)), 20)
    fsw.addTask(sim.CreateNewTask("mag", macros.sec2nano(MAGNETOMETER_STEP)), 10)
    act.addTask(sim.CreateNewTask("act", macros.sec2nano(CONTROL_STEP)))

    # The Sun, and the Earth at the centre with its axes those of the inertial frame (it turns
    # about z; only the air's motion needs that, which the wind model gives).
    times, places = read_sun(sun_path)
    sun = SunEphemeris(times, places)
    sun.ModelTag = "sun"
    sim.AddModelToTask("dyn", sun, 100)
    earth_state = messaging.SpicePlanetStateMsgPayload()
    earth_state.PositionVector = [0.0, 0.0, 0.0]
    earth_state.VelocityVector = [0.0, 0.0, 0.0]
    earth_state.J20002Pfix = np.eye(3).tolist()
    earth_state.PlanetName = "custom"
    earth_msg = messaging.SpicePlanetStateMsg().write(earth_state)

    # The spacecraft: the hub holds the mass and all the inertia, the wheels' included as if they
    # were locked, as the template's slots do: Basilisk's balanced wheels add none of their own.
    # The flight software's inertia leaves out the wheels' about their axes, which their momentum
    # carries. With Flukt's wheel equation (--flukt-wheels), the wheels' inertia about their axes
    # comes on top in the hub: the body then answers the wheels' torque as in Flukt.
    sc = spacecraft.Spacecraft()
    sc.ModelTag = "satellite"
    sc.hub.mHub = MASS
    sc.hub.r_BcB_B = [[c] for c in CENTER_OF_MASS]
    spin_inertia = sum(WHEEL_INERTIA * np.outer(a, a) for a in WHEEL_AXES)
    hub_inertia = INERTIA + spin_inertia if flukt_wheels else INERTIA.copy()
    software_inertia = hub_inertia - spin_inertia
    sc.hub.IHubPntBc_B = hub_inertia.tolist()
    oe = orbitalMotion.ClassicElements()
    oe.a, oe.e = 6928137.0, 0.001
    oe.i, oe.Omega = math.radians(97.59), math.radians(67.5)
    oe.omega, oe.f = 0.0, 0.0
    r, v = orbitalMotion.elem2rv(MU, oe)
    r, v = np.array(r), np.array(v)
    bn = lvlh(r, v)
    sc.hub.r_CN_NInit = [[x] for x in r]
    sc.hub.v_CN_NInit = [[x] for x in v]
    sc.hub.sigma_BNInit = [[x] for x in rbk.C2MRP(bn)]
    sc_rate = np.array(TUMBLE)
    sc.hub.omega_BN_BInit = [[x] for x in sc_rate]
    integrator = svIntegrators.svIntegratorRKF78(sc)
    integrator.absTol = 1e-10
    integrator.relTol = 1e-10
    sc.setIntegrator(integrator)
    sim.AddModelToTask("dyn", sc, 90)

    gravity = simIncludeGravBody.gravBodyFactory()
    planet = gravity.createEarth()
    planet.isCentralBody = True
    planet.mu = MU
    planet.radEquator = RADIUS
    planet.useSphericalHarmonicsGravityModel(j2_file(folder), 2)
    gravity.addBodiesTo(sc)

    # The wheels: no mass, no inertia across their axes, which the hub's inertia holds, and no
    # friction, as in flight.jsonc. At rest relative to the body at the start; with Flukt's
    # equation, whose speeds are the body's rate about their axes above Basilisk's, at minus that
    # rate.
    wheels = simIncludeRW.rwFactory()
    for a in WHEEL_AXES:
        start = -(a @ sc_rate) if flukt_wheels else 0.0
        w = wheels.create("custom", list(a), Omega=start / macros.RPM, Omega_max=WHEEL_MAX_SPEED / macros.RPM,
                          Js=WHEEL_INERTIA, u_max=WHEEL_MAX_TORQUE, useRWfriction=False,
                          RWModel=messaging.BalancedWheels)
        w.Jt = 0.0
        w.Jg = 0.0
        w.mass = 0.0
    rw = reactionWheelStateEffector.ReactionWheelStateEffector()
    rw.ModelTag = "wheels"
    wheels.addToSpacecraft("wheels", rw, sc)
    sim.AddModelToTask("dyn", rw, 80)

    # The environment.
    field = magneticFieldCenteredDipole.MagneticFieldCenteredDipole()
    field.ModelTag = "field"
    field.g10, field.g11, field.h11 = G10, 0.0, 0.0
    field.planetRadius = RADIUS
    field.planetPosInMsg.subscribeTo(earth_msg)
    field.addSpacecraftToModel(sc.scStateOutMsg)
    sim.AddModelToTask("dyn", field, 70)

    air = exponentialAtmosphere.ExponentialAtmosphere()
    air.ModelTag = "air"
    air.baseDensity = 2.835e-9
    air.scaleHeight = 65000.0
    air.planetRadius = RADIUS
    air.planetPosInMsg.subscribeTo(earth_msg)
    air.addSpacecraftToModel(sc.scStateOutMsg)
    sim.AddModelToTask("dyn", air, 70)

    wind = zeroWindModel.ZeroWindModel()
    wind.ModelTag = "wind"
    wind.setUseSpiceOmegaFlag(False)
    wind.setPlanetOmega_N([0.0, 0.0, EARTH_RATE])
    wind.planetPosInMsg.subscribeTo(earth_msg)
    wind.addSpacecraftToModel(sc.scStateOutMsg)
    sim.AddModelToTask("dyn", wind, 70)

    shadow = eclipse.Eclipse()
    shadow.ModelTag = "shadow"
    shadow.sunInMsg.subscribeTo(sun.sunOutMsg)
    shadow.rEqCustom = RADIUS
    shadow.addPlanetToModel(earth_msg)
    shadow.addSpacecraftToModel(sc.scStateOutMsg)
    sim.AddModelToTask("dyn", shadow, 70)

    # The forces and torques besides gravity's.
    light = facetSRPDynamicEffector.FacetSRPDynamicEffector()
    light.ModelTag = "light"
    light.setNumFacets(len(PLATES))
    light.setNumArticulatedFacets(0)
    for area, normal, place in PLATES:
        light.addFacet(area, np.eye(3).tolist(), normal, [0.0, 0.0, 1.0], place, DIFFUSE, SPECULAR)
    light.sunInMsg.subscribeTo(sun.sunOutMsg)
    light.sunEclipseInMsg.subscribeTo(shadow.eclipseOutMsgs[0])
    sc.addDynamicEffector(light)
    sim.AddModelToTask("dyn", light, 60)

    drag = facetDragDynamicEffector.FacetDragDynamicEffector()
    drag.ModelTag = "drag"
    for area, normal, place in PLATES:
        drag.addFacet(area, DRAG_COEFFICIENT, normal, place)
    drag.atmoDensInMsg.subscribeTo(air.envOutMsgs[0])
    drag.windVelInMsg.subscribeTo(wind.envOutMsgs[0])
    sc.addDynamicEffector(drag)
    sim.AddModelToTask("dyn", drag, 60)

    gradient = GravityGradientEffector.GravityGradientEffector()
    gradient.ModelTag = "gradient"
    gradient.addPlanetName(planet.planetName)
    sc.addDynamicEffector(gradient)
    sim.AddModelToTask("dyn", gradient, 60)

    rods = MtbEffector.MtbEffector()
    rods.ModelTag = "rods"
    rod_config = messaging.MTBArrayConfigMsgPayload()
    rod_config.numMTB = 4
    u = RESIDUAL / np.linalg.norm(RESIDUAL)
    gt = [1.0, 0.0, 0.0, u[0],
          0.0, 1.0, 0.0, u[1],
          0.0, 0.0, 1.0, u[2]]
    rod_config.GtMatrix_B = gt
    rod_config.maxMtbDipoles = [TORQUER_MAX, TORQUER_MAX, TORQUER_MAX,
                                float(np.linalg.norm(RESIDUAL))]
    rod_msg = messaging.MTBArrayConfigMsg().write(rod_config)
    rods.mtbParamsInMsg.subscribeTo(rod_msg)
    rods.magInMsg.subscribeTo(field.envOutMsgs[0])
    sc.addDynamicEffector(rods)
    sim.AddModelToTask("dyn", rods, 60)

    # The flight software, once a second.
    nav = simpleNav.SimpleNav()
    nav.ModelTag = "nav"
    nav.scStateInMsg.subscribeTo(sc.scStateOutMsg)
    sim.AddModelToTask("fsw", nav, 100)

    at_sun = SunPointing()
    at_sun.ModelTag = "at_sun"
    at_sun.scStateInMsg.subscribeTo(sc.scStateOutMsg)
    at_sun.sunInMsg.subscribeTo(sun.sunOutMsg)
    sim.AddModelToTask("fsw", at_sun, 90)

    at_earth = hillPoint.hillPoint()
    at_earth.ModelTag = "at_earth"
    at_earth.transNavInMsg.subscribeTo(nav.transOutMsg)
    sim.AddModelToTask("fsw", at_earth, 90)

    error = attTrackingError.attTrackingError()
    error.ModelTag = "error"
    error.attNavInMsg.subscribeTo(nav.attOutMsg)
    error.attRefInMsg.subscribeTo(at_sun.attRefOutMsg)
    error.sigma_R0R = [0.0, 0.0, 0.0]
    sim.AddModelToTask("fsw", error, 80)

    vehicle = messaging.VehicleConfigMsgPayload()
    vehicle.ISCPntB_B = software_inertia.flatten().tolist()
    vehicle_msg = messaging.VehicleConfigMsg().write(vehicle)
    wheel_config_msg = wheels.getConfigMessage()

    law = mrpFeedback.mrpFeedback()
    law.ModelTag = "law"
    law.K = POINTING_K
    law.P = POINTING_P
    law.Ki = -1.0
    law.controlLawType = 1
    law.guidInMsg.subscribeTo(error.attGuidOutMsg)
    law.vehConfigInMsg.subscribeTo(vehicle_msg)
    law.rwParamsInMsg.subscribeTo(wheel_config_msg)
    law.rwSpeedsInMsg.subscribeTo(rw.rwSpeedOutMsg)
    sim.AddModelToTask("fsw", law, 70)

    shares = rwMotorTorque.rwMotorTorque()
    shares.ModelTag = "shares"
    shares.controlAxes_B = [1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0]
    shares.vehControlInMsg.subscribeTo(law.cmdTorqueOutMsg)
    shares.rwParamsInMsg.subscribeTo(wheel_config_msg)
    sim.AddModelToTask("fsw", shares, 60)
    # The wheels are idle in the detumbling.
    idle = messaging.ArrayMotorTorqueMsgPayload()
    idle.motorTorque = [0.0] * len(WHEEL_AXES)
    idle_msg = messaging.ArrayMotorTorqueMsg().write(idle)
    rw.rwMotorCmdInMsg.subscribeTo(idle_msg)

    magnetometer = Magnetometer()
    magnetometer.ModelTag = "magnetometer"
    magnetometer.scStateInMsg.subscribeTo(sc.scStateOutMsg)
    magnetometer.magInMsg.subscribeTo(field.envOutMsgs[0])
    sim.AddModelToTask("mag", magnetometer, 100)

    torquers = Torquers(magnetometer, flukt_wheels)
    torquers.ModelTag = "torquers"
    torquers.scStateInMsg.subscribeTo(sc.scStateOutMsg)
    torquers.rwSpeedsInMsg.subscribeTo(rw.rwSpeedOutMsg)
    rods.mtbCmdInMsg.subscribeTo(torquers.mtbCmdOutMsg)
    sim.AddModelToTask("fsw", torquers, 50)

    recorder = Recorder(torquers, magnetometer, flukt_wheels)
    recorder.ModelTag = "recorder"
    recorder.scStateInMsg.subscribeTo(sc.scStateOutMsg)
    recorder.guidanceInMsg.subscribeTo(error.attGuidOutMsg)
    recorder.rwSpeedsInMsg.subscribeTo(rw.rwSpeedOutMsg)
    recorder.eclipseInMsg.subscribeTo(shadow.eclipseOutMsgs[0])
    sim.AddModelToTask("fsw", recorder, 75)

    actuators = Actuators(rw, rods)
    actuators.ModelTag = "actuators"
    sim.AddModelToTask("act", actuators, 100)

    # The detumbling until DETUMBLE_END; then the wheels point at the Sun, and the torquers unload
    # them, until NADIR_TIME; then at the Earth: the local orbit frame, which is Hill's frame
    # turned by half a turn about its along-track axis. Each change before the flight software
    # runs at that moment, as Flukt's phases start before its controllers run.
    sim.InitializeSimulation()
    sim.ConfigureStopTime(macros.sec2nano(DETUMBLE_END - DYNAMICS_STEP))
    sim.ExecuteSimulation()
    torquers.detumbling = False
    rw.rwMotorCmdInMsg.subscribeTo(shares.rwMotorTorqueOutMsg)
    sim.ConfigureStopTime(macros.sec2nano(NADIR_TIME - DYNAMICS_STEP))
    sim.ExecuteSimulation()
    error.attRefInMsg.subscribeTo(at_earth.attRefOutMsg)
    lvlh_in_hill = np.array([[0.0, 1.0, 0.0], [0.0, 0.0, -1.0], [-1.0, 0.0, 0.0]])
    error.sigma_R0R = list(rbk.C2MRP(lvlh_in_hill.T))
    sim.ConfigureStopTime(macros.sec2nano(STOP_TIME))
    sim.ExecuteSimulation()

    with open(out_path, "w", newline="\n") as f:
        f.write("# Basilisk " + basilisk_version() + ": tests/basilisk/fly_basilisk.py\n")
        w = csv.writer(f, lineterminator="\n")
        w.writerow(COLUMNS)
        for row in recorder.rows:
            w.writerow([repr(float(x)) for x in row])
    return recorder.rows


def basilisk_version():
    try:
        from importlib.metadata import version
        return version("bsk")
    except Exception:
        return "(version unknown)"


def main():
    args = sys.argv[1:]
    flukt_wheels = "--flukt-wheels" in args
    args = [a for a in args if a != "--flukt-wheels"]
    sun_path = HERE / "sun.csv"
    name = "basilisk_flukt_wheels.csv" if flukt_wheels else "basilisk.csv"
    out_path = pathlib.Path(args[0]) if args else HERE / name
    with tempfile.TemporaryDirectory() as folder:
        rows = fly(sun_path, out_path, folder, flukt_wheels)
    print(f"{len(rows)} rows to {out_path}")


if __name__ == "__main__":
    main()
