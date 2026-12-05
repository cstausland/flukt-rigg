"""Makes OpenRocket's numbers for the example rocket of the template rocket.passive_axisymmetric
(tests/openrocket/README.md): its normal force slope, centre of pressure and drag over Mach
number, and its mass properties without and with its motor.

    python tests/openrocket/make_reference.py <OpenRocket-24.12.jar>

It needs Java 17 or later, and JPype (pip install jpype1). It builds the rocket in OpenRocket from
the template's example inputs, part by part, and writes example_rocket.json beside itself.
"""

import hashlib
import io
import json
import pathlib
import sys

import jpype
import jpype.imports

HERE = pathlib.Path(__file__).resolve().parent
TEMPLATE = HERE.parents[1] / "templates" / "rocket.passive_axisymmetric"

# Rigg's materials and finishes that the example uses (src/rocket.cpp, OpenRocket's values).
DENSITIES = {"fibreglass": 1850.0}
FINISHES = {"regular_paint": "NORMAL"}
MACH = [0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8]


def read_jsonc(text):
    """JSON with // and /* */ comments, outside strings."""
    out, i, in_string = [], 0, False
    while i < len(text):
        c = text[i]
        if in_string:
            out.append(c)
            if c == "\\":
                out.append(text[i + 1])
                i += 1
            elif c == '"':
                in_string = False
        elif c == '"':
            in_string = True
            out.append(c)
        elif text.startswith("//", i):
            i = text.index("\n", i) - 1
        elif text.startswith("/*", i):
            i = text.index("*/", i) + 1
        else:
            out.append(c)
        i += 1
    return json.loads("".join(out))


def start_openrocket(jar):
    jpype.startJVM("-Djava.awt.headless=true", classpath=[str(jar)])
    from com.google.inject import Guice
    from info.openrocket.core.plugin import PluginModule
    from info.openrocket.core.startup import Application, CoreModule

    Application.setInjector(Guice.createInjector(CoreModule(), PluginModule()))


def build(inputs, eng_text):
    """The rocket in OpenRocket, from Rigg's inputs, with its motor in a mount of no mass."""
    from java.io import ByteArrayInputStream
    from info.openrocket.core.file.motor import RASPMotorLoader
    from info.openrocket.core.material import Material
    from info.openrocket.core.motor import MotorConfiguration
    from info.openrocket.core.rocketcomponent.position import AxialMethod
    from info.openrocket.core.rocketcomponent import (AxialStage, BodyTube, ExternalComponent, FinSet,
                                                      FlightConfigurationId, InnerTube, MassComponent, NoseCone,
                                                      Rocket, Transition, TrapezoidFinSet)

    def material(name):
        return Material.newMaterial(Material.Type.BULK, name, DENSITIES[name], False)

    finish = getattr(ExternalComponent.Finish, FINISHES[inputs["finish"]])
    rocket = Rocket()
    stage = AxialStage()
    rocket.addChild(stage)
    parts = []  # (component, start, end)
    x = 0.0
    radius = 0.0
    for p in inputs["body"]:
        length = p["length"]
        if p["type"] == "nose":
            assert p["shape"] == "ogive", "the script builds the example's ogive"
            radius = p["diameter"] / 2
            c = NoseCone(Transition.Shape.OGIVE, length, radius)
            c.setShapeParameter(1.0)
        elif p["type"] == "tube":
            radius = p.get("diameter", 2 * radius) / 2
            c = BodyTube(length, radius, p["thickness"])
        else:
            raise ValueError("the script builds noses and tubes")
        c.setThickness(p["thickness"])
        c.setMaterial(material(p["material"]))
        c.setFinish(finish)
        stage.addChild(c)
        parts.append((c, x, x + length))
        x += length

    def parent_at(position):
        for c, start, end in parts:
            if start - 1e-9 <= position <= end + 1e-9 and isinstance(c, BodyTube):
                return c, start
        raise ValueError(f"no tube at {position} m")

    f = inputs["fins"]
    fins = TrapezoidFinSet(f["count"], f["root_chord"], f["tip_chord"], f["sweep"], f["span"])
    fins.setThickness(f["thickness"])
    fins.setCrossSection(getattr(FinSet.CrossSection, f["profile"].upper()))
    fins.setMaterial(material(f["material"]))
    fins.setFinish(finish)
    tube, start = parent_at(f["position"])
    tube.addChild(fins)
    fins.setAxialMethod(AxialMethod.TOP)
    fins.setAxialOffset(f["position"] - start)

    for m in inputs["masses"]:
        tube, start = parent_at(m["position"])
        c = MassComponent(m["length"], m["diameter"] / 2, m["mass"])
        c.setName(m["name"])
        tube.addChild(c)
        c.setAxialMethod(AxialMethod.TOP)
        c.setAxialOffset(m["position"] - m["length"] / 2 - start)

    builders = RASPMotorLoader().load(ByteArrayInputStream(eng_text.encode()), "example.eng")
    motor = builders.get(0).build()
    tube, start = parent_at(inputs["motor"]["position"])
    mount = InnerTube()
    tube.addChild(mount)
    mount.setOuterRadius(motor.getDiameter() / 2)
    mount.setThickness(0.0001)
    mount.setLength(motor.getLength())
    mount.setAxialMethod(AxialMethod.TOP)
    mount.setAxialOffset(inputs["motor"]["position"] - motor.getLength() - start)
    mount.setMassOverridden(True)
    mount.setOverrideMass(0.0)
    mount.setMotorMount(True)
    fcid = FlightConfigurationId()
    rocket.createFlightConfiguration(fcid)
    mc = MotorConfiguration(mount, fcid)
    mc.setMotor(motor)
    mount.setMotorConfig(mc, fcid)
    rocket.setSelectedConfiguration(fcid)
    # OpenRocket places the parts one after another only once its events are on, as when it
    # opens a file.
    rocket.enableEvents()
    return rocket, motor


def main():
    jar = pathlib.Path(sys.argv[1])
    template = read_jsonc((TEMPLATE / "template.jsonc").read_text(encoding="utf-8"))
    inputs = template["example_inputs"]["inputs"]
    eng_text = (TEMPLATE / inputs["motor"]["file"]).read_text(encoding="utf-8")
    start_openrocket(jar)

    from info.openrocket.core.aerodynamics import BarrowmanCalculator, FlightConditions
    from info.openrocket.core.logging import WarningSet
    from info.openrocket.core.masscalc import MassCalculator
    from info.openrocket.core.util import BuildProperties

    rocket, motor = build(inputs, eng_text)
    config = rocket.getSelectedConfiguration()

    calc = BarrowmanCalculator()
    aero = {"mach": MACH, "cna": [], "xcp": [], "cd": [], "cd_friction": [], "cd_pressure": [], "cd_base": []}
    reference = {}
    for mach in MACH:
        conditions = FlightConditions(config)
        conditions.setMach(mach)
        conditions.setAOA(0.0)
        warnings = WarningSet()
        cp = calc.getCP(config, conditions, warnings)
        forces = calc.getAerodynamicForces(config, conditions, warnings)
        aero["cna"].append(float(cp.weight))
        aero["xcp"].append(float(cp.x))
        aero["cd"].append(float(forces.getCD()))
        aero["cd_friction"].append(float(forces.getFrictionCD()))
        aero["cd_pressure"].append(float(forces.getPressureCD()))
        aero["cd_base"].append(float(forces.getBaseCD()))
        reference = {"reference_area": float(conditions.getRefArea()),
                     "reference_length": float(conditions.getRefLength())}

    def body(b):
        return {"mass": float(b.getMass()), "xcg": float(b.getCM().x),
                "ixx": float(b.getRotationalInertia()), "iyy": float(b.getLongitudinalInertia())}

    times = [float(t) for t in motor.getTimePoints()]
    out = {
        "made_by": "tests/openrocket/make_reference.py",
        "openrocket": str(BuildProperties.getVersion()),
        "openrocket_jar_sha256": hashlib.sha256(jar.read_bytes()).hexdigest(),
        "inputs": inputs,
        **reference,
        "aerodynamics": aero,
        "structure": body(MassCalculator.calculateStructure(config)),
        "launch": body(MassCalculator.calculateLaunch(config)),
        "burnout": body(MassCalculator.calculateBurnout(config)),
        "motor": {"time": times,
                  "mass": [float(motor.getTotalMass(t)) for t in times],
                  "xcg_from_its_front": [float(motor.getCMx(t)) for t in times],
                  "length": float(motor.getLength()), "diameter": float(motor.getDiameter())},
    }
    path = HERE / "example_rocket.json"
    with io.open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(out, f, indent=1)
        f.write("\n")
    print(f"Wrote {path}")


if __name__ == "__main__":
    main()
