#pragma once

// The rocket of the methods of rocket.passive_axisymmetric (docs/methods.md): its parts, read
// from the inputs in the extension flukt.rigg, and what the methods compute from them. Every
// length is in metres, aft of the nose tip; every quantity in SI units.

#include <flukt/io/json.hpp>

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace rigg::rocket {

using json = flukt::json;

/// The shapes of a nose cone, as OpenRocket draws them.
enum class NoseShape { conical, ogive, ellipsoid, power, parabolic, haack };

/// A part of the body: the nose cone, a tube or a conical transition.
struct Segment {
    enum class Kind { nose, tube, transition };
    Kind kind = Kind::tube;
    /// Where its fore end is, aft of the nose tip.
    double x0 = 0.0;
    double length = 0.0;
    double fore_radius = 0.0;
    double aft_radius = 0.0;
    NoseShape shape = NoseShape::conical;
    /// The shape's parameter: the ogive's, the power's exponent, the parabola's K, Haack's C.
    double parameter = 0.0;
    /// The wall's thickness, at right angles to the surface; a filled part if `filled`.
    double thickness = 0.0;
    bool filled = false;
    /// The material's density (kg/m^3), or the part's mass if given instead; neither if both
    /// are zero and `mass` is empty.
    double density = 0.0;
    std::optional<double> mass;
    /// Where it is in the inputs, for messages: "inputs.body[0]".
    std::string where;

    /// The outer radius at `x` from its fore end.
    [[nodiscard]] double radius(double x) const;
};

struct FinSet {
    int count = 3;
    double root_chord = 0.0;
    double tip_chord = 0.0;
    double span = 0.0;
    /// How far the tip's leading edge is aft of the root's.
    double sweep = 0.0;
    /// The root's leading edge, aft of the nose tip.
    double position = 0.0;
    double thickness = 0.0;
    /// The cant angle (rad).
    double cant = 0.0;
    enum class Profile { square, rounded, airfoil };
    Profile profile = Profile::square;
    double density = 0.0;
    std::optional<double> mass;
    /// The body's radius at the fins' root.
    double body_radius = 0.0;
    std::string where;

    /// One fin's planform area.
    [[nodiscard]] double area() const { return (root_chord + tip_chord) * span / 2.0; }
    /// The length of the mean aerodynamic chord.
    [[nodiscard]] double mac() const;
};

/// A mass inside the rocket: a recovery system, electronics, ballast.
struct InnerMass {
    std::string name;
    double mass = 0.0;
    /// Where its centre of mass is.
    double position = 0.0;
    /// A cylinder's, for its inertia; a point if zero.
    double length = 0.0;
    double diameter = 0.0;
};

/// A motor from a RASP (.eng) file.
struct Motor {
    std::string file;
    std::string name;
    double diameter = 0.0;
    double length = 0.0;
    double propellant_mass = 0.0;
    double total_mass = 0.0;
    /// The thrust curve, from (0, 0).
    std::vector<double> times;
    std::vector<double> thrusts;
    /// The nozzle's exit, aft of the nose tip: the motor's aft end.
    double position = 0.0;
    std::optional<double> exit_diameter;
    /// The file's text, for the record of what the methods were given.
    std::string text;

    /// The total impulse (N s).
    [[nodiscard]] double impulse() const;
    /// The impulse delivered by time t.
    [[nodiscard]] double impulse_at(double t) const;
    /// The propellant left at time t, which falls with the impulse delivered, as in RASP files.
    [[nodiscard]] double propellant_at(double t) const;
};

struct Rocket {
    std::vector<Segment> body;
    std::vector<FinSet> fins;
    std::vector<InnerMass> masses;
    std::optional<Motor> motor;
    /// The surface's roughness (m).
    double roughness = 60e-6;

    /// The body's length: from the nose tip to the aft end of its last part.
    [[nodiscard]] double length() const;
    /// The body's outer radius at x aft of the nose tip; zero outside it.
    [[nodiscard]] double radius_at(double x) const;
    [[nodiscard]] double max_radius() const;
};

/// What the inputs must have for a method.
struct Needs {
    bool body = false;
    bool masses = false;  ///< The parts' materials or masses.
    bool fin_thickness = false;
    bool motor = false;
};

/// Reads the inputs: the extension's "inputs", whose place in the file is `where`
/// ("extensions.flukt.rigg.inputs"). `read_file` reads a file the inputs name, relative to the
/// vehicle file. Throws rigg::Error naming the place for what is wrong or missing.
[[nodiscard]] Rocket read_rocket(const json& inputs, const std::string& where,
                                 const std::function<std::optional<std::string>(const std::string&)>& read_file,
                                 const Needs& needs);

/// Reads a RASP motor file. Throws rigg::Error naming `source` and the line.
[[nodiscard]] Motor read_eng(const std::string& text, const std::string& source);

/// The materials Rigg knows, with OpenRocket's densities (kg/m^3), by name.
[[nodiscard]] const std::vector<std::pair<std::string, double>>& materials();
/// The finishes Rigg knows, with OpenRocket's roughness (m), by name.
[[nodiscard]] const std::vector<std::pair<std::string, double>>& finishes();

/// The Mach numbers of the aerodynamic tables: 0 to 0.8 by 0.1.
[[nodiscard]] std::vector<double> mach_grid();

/// Barrowman's method: the normal force slope, its centre of pressure and second moment, the
/// roll forcing and damping, at each Mach number.
struct Barrowman {
    std::vector<double> mach;
    std::vector<double> cna;
    std::vector<double> xcp;
    /// The sum of each part's normal force slope times the square of its centre of pressure's
    /// distance from the nose tip (m^2), for the pitch damping about any centre of mass.
    std::vector<double> cna_x2;
    std::vector<double> clp;
    /// The roll forcing per radian of `cant`: the largest of the fin sets' cants, or per radian
    /// of every set's if none is canted.
    std::vector<double> cld;
    double cant = 0.0;
};
[[nodiscard]] Barrowman barrowman(const Rocket& r, double reference_area, double reference_length,
                                  const std::vector<double>& mach);

/// The drag build-up at zero angle of attack, in sea-level air, as OpenRocket's.
struct Drag {
    std::vector<double> mach;
    std::vector<double> friction;
    std::vector<double> pressure;
    std::vector<double> base;
    /// The whole drag with the motor burnt out, and burning (the nozzle's exit filled by the
    /// jet, so without its base drag).
    std::vector<double> power_off;
    std::vector<double> power_on;
};
[[nodiscard]] Drag drag(const Rocket& r, double reference_area, const std::vector<double>& mach);

/// Mass properties: the moments of inertia about the axis and about a transverse axis through
/// the centre of mass.
struct MassProperties {
    double mass = 0.0;
    double xcg = 0.0;
    double ixx = 0.0;
    double iyy = 0.0;
};
/// The rocket without its motor.
[[nodiscard]] MassProperties dry_mass(const Rocket& r);
/// The rocket with its motor, at the thrust curve's times and between them, where the mass curves.
struct MassTables {
    std::vector<double> time;
    std::vector<MassProperties> values;
};
[[nodiscard]] MassTables mass_tables(const Rocket& r);

} // namespace rigg::rocket
