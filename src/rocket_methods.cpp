// What the methods compute from the rocket: Barrowman's method, the drag build-up and the mass
// properties (src/rocket.hpp, docs/methods.md).

#include "rocket.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <map>

namespace rigg::rocket {

namespace {

constexpr double pi = 3.14159265358979323846;

/// The International Standard Atmosphere at sea level: the speed of sound (m/s) and the
/// kinematic viscosity (m^2/s, Sutherland's law: 1.7894e-5 Pa s over 1.225 kg/m^3).
constexpr double sea_level_sound_speed = 340.294;
constexpr double sea_level_kinematic_viscosity = 1.7894e-5 / 1.225;

/// OpenRocket integrates each part of the body over this many lengthwise divisions.
constexpr int divisions = 128;

/// What one part of the body adds up to, from its nose-tip-relative integration: per unit
/// density for the material's.
struct Shell {
    /// The solid's volume, walls and inside together, for the centre of pressure.
    double full_volume = 0.0;
    double wet_area = 0.0;
    /// The material's volume, and its first and second moments.
    double volume = 0.0;
    double first_moment = 0.0;   ///< About the nose tip, along the axis.
    double axial = 0.0;          ///< About the axis.
    double transverse_tip = 0.0; ///< About a transverse axis through the nose tip.
};

Shell integrate(const Segment& s, double thickness, bool filled) {
    // Each division is a hollow frustum, its wall `thickness` thick at right angles to the
    // surface, as OpenRocket's SymmetricComponent; the frustum's integrals are polynomials of
    // degree four in x, which three-point Gauss-Legendre quadrature integrates exactly.
    static constexpr std::array<double, 3> xi{-0.7745966692414834, 0.0, 0.7745966692414834};
    static constexpr std::array<double, 3> wi{5.0 / 9.0, 8.0 / 9.0, 5.0 / 9.0};
    Shell out;
    for (int n = 0; n < divisions; ++n) {
        const double x1 = n * s.length / divisions;
        const double x2 = (n + 1) * s.length / divisions;
        const double l = x2 - x1;
        const double r1o = s.radius(x1);
        const double r2o = s.radius(x2);
        const double hyp = std::hypot(r2o - r1o, l);
        const double height = thickness * hyp / l;
        const double r1i = filled ? 0.0 : std::max(r1o - height, 0.0);
        const double r2i = filled ? 0.0 : std::max(r2o - height, 0.0);
        out.full_volume += pi * l / 3.0 * (r1o * r1o + r1o * r2o + r2o * r2o);
        out.wet_area += pi * (r1o + r2o) * hyp;
        for (std::size_t g = 0; g < 3; ++g) {
            const double f = (1.0 + xi[g]) / 2.0;
            const double w = wi[g] * l / 2.0;
            const double x = s.x0 + x1 + f * l;
            const double ro = r1o + (r2o - r1o) * f;
            const double ri = r1i + (r2i - r1i) * f;
            const double area = pi * (ro * ro - ri * ri);
            const double fourth = pi * (std::pow(ro, 4) - std::pow(ri, 4));
            out.volume += area * w;
            out.first_moment += area * x * w;
            out.axial += fourth / 2.0 * w;
            out.transverse_tip += (fourth / 4.0 + area * x * x) * w;
        }
    }
    return out;
}

/// A sum of masses, about the nose tip.
struct MassSum {
    double mass = 0.0;
    double first = 0.0;
    double axial = 0.0;
    double transverse_tip = 0.0;

    void add(double m, double x, double axial_own, double transverse_own) {
        mass += m;
        first += m * x;
        axial += axial_own;
        transverse_tip += transverse_own + m * x * x;
    }
    [[nodiscard]] MassProperties properties() const {
        MassProperties p;
        p.mass = mass;
        p.xcg = mass > 0.0 ? first / mass : 0.0;
        p.ixx = axial;
        p.iyy = transverse_tip - mass * p.xcg * p.xcg;
        return p;
    }
};

/// OpenRocket's correction of a fin set's lift for the number of fins.
double fin_count_factor(int n) {
    static constexpr std::array<double, 4> five_to_eight{2.37, 2.74, 2.99, 3.24};
    if (n <= 4) {
        return n / 2.0;
    }
    if (n <= 8) {
        return five_to_eight[static_cast<std::size_t>(n - 5)];
    }
    return 0.75 * n / 2.0;
}

/// One fin's normal force slope (per radian, on the reference area), Diederich's formula as
/// Barrowman's method has it.
double fin_lift_slope(const FinSet& f, double reference_area, double beta) {
    const double gamma_c = std::atan((f.sweep + f.tip_chord / 2.0 - f.root_chord / 2.0) / f.span);
    const double s2 = f.span * f.span;
    const double k = beta * s2 / (f.area() * std::cos(gamma_c));
    return 2.0 * pi * s2 / reference_area / (1.0 + std::sqrt(1.0 + k * k));
}

/// The fins' centre of pressure aft of the nose tip: a quarter of the mean aerodynamic chord.
double fin_center_of_pressure(const FinSet& f) {
    const double cr = f.root_chord;
    const double ct = f.tip_chord;
    return f.position + f.sweep / 3.0 * (cr + 2.0 * ct) / (cr + ct) + (cr + ct - cr * ct / (cr + ct)) / 6.0;
}

/// Barrowman's interference factors for the roll damping and forcing of fins on a body.
double roll_damping_interference(double tau, double lambda) {
    return 1.0 + ((tau - lambda) / tau - (1.0 - lambda) / (tau - 1.0) * std::log(tau)) /
                     ((tau + 1.0) * (tau - lambda) / 2.0 - (1.0 - lambda) * (tau * tau * tau - 1.0) / (3.0 * (tau - 1.0)));
}

double roll_forcing_interference(double tau) {
    const double t2 = tau * tau;
    const double a = std::asin((t2 - 1.0) / (t2 + 1.0));
    const double q = (t2 + 1.0) * (t2 + 1.0) / (t2 * (tau - 1.0) * (tau - 1.0));
    return (pi * pi / 4.0 * (tau + 1.0) * (tau + 1.0) / t2 + pi * q * a - 2.0 * pi * (tau + 1.0) / (tau * (tau - 1.0)) +
            q * a * a - 4.0 * (tau + 1.0) / (tau * (tau - 1.0)) * a + 8.0 / ((tau - 1.0) * (tau - 1.0)) * std::log((t2 + 1.0) / (2.0 * tau))) /
           (pi * pi);
}

/// OpenRocket's LinearInterpolator: points by x, linear between them, the end values beyond.
class Interpolator {
public:
    Interpolator() = default;
    Interpolator(std::initializer_list<double> x, std::initializer_list<double> y) {
        auto yi = y.begin();
        for (const double xv : x) {
            points_[xv] = *yi++;
        }
    }
    void add(double x, double y) { points_[x] = y; }
    [[nodiscard]] double operator()(double x) const {
        const auto hit = points_.find(x);
        if (hit != points_.end()) {
            return hit->second;
        }
        const auto upper = points_.upper_bound(x);
        if (upper == points_.begin()) {
            return upper->second;
        }
        if (upper == points_.end()) {
            return std::prev(upper)->second;
        }
        const auto lower = std::prev(upper);
        return (x - lower->first) / (upper->first - lower->first) * (upper->second - lower->second) + lower->second;
    }
    [[nodiscard]] std::vector<double> xs() const {
        std::vector<double> out;
        for (const auto& [x, y] : points_) {
            out.push_back(x);
        }
        return out;
    }
    [[nodiscard]] bool empty() const { return points_.empty(); }

private:
    std::map<double, double> points_;
};

double stagnation_cd(double m) {
    return 0.85 * (1.0 + m * m / 4.0 + std::pow(m, 4) / 40.0);
}

double base_cd(double m) {
    return 0.12 + 0.13 * m * m;
}

/// The pressure drag of conical and ogive noses, OpenRocket's.
Interpolator ogive_interpolator(double parameter, double sinphi) {
    constexpr double gamma = 1.4;
    const double v0 = sinphi;
    const double v1 = 2.1 * sinphi * sinphi + 0.6019 * sinphi;
    const double d0 = 4.0 / (gamma + 1.0) * (1.0 - 0.5 * v0);
    const double d1 = -1.1341 * sinphi;
    const double mul = 0.72 * (parameter - 0.5) * (parameter - 0.5) + 0.82;
    // The cubic through the values and slopes at Mach 1 and 1.3 (Hermite's form).
    const auto cubic = [&](double m) {
        const double h = 0.3;
        const double t = (m - 1.0) / h;
        const double t2 = t * t;
        const double t3 = t2 * t;
        return (2 * t3 - 3 * t2 + 1) * v0 + (t3 - 2 * t2 + t) * h * d0 + (-2 * t3 + 3 * t2) * v1 + (t3 - t2) * h * d1;
    };
    Interpolator out;
    for (double m = 1.0; m < 1.3001; m += 0.02) {
        out.add(m, mul * cubic(m));
    }
    for (double m = 1.32; m < 4.0; m += 0.02) {
        out.add(m, mul * (2.1 * sinphi * sinphi + 0.5 * sinphi / std::sqrt(m * m - 1.0)));
    }
    return out;
}

/// The pressure drag of a nose, or of a transition widening aftwards, per its frontal area:
/// OpenRocket's (its SymmetricComponentCalc), from NASA TR-R-100's measurements at fineness 3.
Interpolator nose_interpolator(const Segment& s) {
    static const Interpolator ellipsoid({1.2, 1.25, 1.3, 1.4, 1.6, 2.0, 2.4}, {0.110, 0.128, 0.140, 0.148, 0.152, 0.159, 0.162});
    static const Interpolator x14({1.2, 1.3, 1.4, 1.6, 1.8, 2.2, 2.6, 3.0, 3.6},
                                  {0.140, 0.156, 0.169, 0.192, 0.206, 0.227, 0.241, 0.249, 0.252});
    static const Interpolator x12({0.925, 0.95, 1.0, 1.05, 1.1, 1.2, 1.3, 1.7, 2.0},
                                  {0, 0.014, 0.050, 0.060, 0.059, 0.081, 0.084, 0.085, 0.078});
    static const Interpolator x34({0.8, 0.9, 1.0, 1.06, 1.2, 1.4, 1.6, 2.0, 2.8, 3.4},
                                  {0, 0.015, 0.078, 0.121, 0.110, 0.098, 0.090, 0.084, 0.078, 0.074});
    static const Interpolator von_karman({0.9, 0.95, 1.0, 1.05, 1.1, 1.2, 1.4, 1.6, 2.0, 3.0},
                                         {0, 0.010, 0.027, 0.055, 0.070, 0.081, 0.095, 0.097, 0.091, 0.083});
    static const Interpolator lv_haack({0.9, 0.95, 1.0, 1.05, 1.1, 1.2, 1.4, 1.6, 2.0},
                                       {0, 0.010, 0.024, 0.066, 0.084, 0.100, 0.114, 0.117, 0.113});
    static const Interpolator parabolic({0.95, 0.975, 1.0, 1.05, 1.1, 1.2, 1.4, 1.7},
                                        {0, 0.016, 0.041, 0.092, 0.109, 0.119, 0.113, 0.108});
    static const Interpolator parabolic12({0.8, 0.9, 0.95, 1.0, 1.05, 1.1, 1.3, 1.5, 1.8},
                                          {0, 0.016, 0.042, 0.100, 0.126, 0.125, 0.100, 0.090, 0.088});
    static const Interpolator parabolic34({0.9, 0.95, 1.0, 1.05, 1.1, 1.2, 1.4, 1.7},
                                          {0, 0.023, 0.073, 0.098, 0.107, 0.106, 0.089, 0.082});
    static const Interpolator blunt = [] {
        Interpolator b;
        for (double m = 0; m < 3; m += 0.05) {
            b.add(m, stagnation_cd(m));
        }
        return b;
    }();

    const double fineness = s.length / (2.0 * std::abs(s.aft_radius - s.fore_radius));
    const double r99 = s.radius(0.99 * s.length);
    const double sinphi = (s.aft_radius - r99) / std::hypot(s.aft_radius - r99, 0.01 * s.length);
    const NoseShape shape = s.kind == Segment::Kind::nose ? s.shape : NoseShape::conical;
    const double param = s.kind == Segment::Kind::nose ? s.parameter : 0.0;

    Interpolator out;
    const Interpolator* int1 = nullptr;
    Interpolator int2_storage;
    const Interpolator* int2 = nullptr;
    double p = 0.0;
    const auto conical = [&] { return ogive_interpolator(0.0, 1.0 / std::sqrt(1.0 + 4.0 * fineness * fineness)); };
    switch (shape) {
    case NoseShape::conical: out = ogive_interpolator(0.0, sinphi); break;
    case NoseShape::ogive: out = ogive_interpolator(param, sinphi); break;
    case NoseShape::ellipsoid: int1 = &ellipsoid; break;
    case NoseShape::power:
        if (param <= 0.25) {
            int1 = &blunt;
            int2 = &x14;
            p = param * 4;
        } else if (param <= 0.5) {
            int1 = &x14;
            int2 = &x12;
            p = (param - 0.25) * 4;
        } else if (param <= 0.75) {
            int1 = &x12;
            int2 = &x34;
            p = (param - 0.5) * 4;
        } else {
            int1 = &x34;
            int2_storage = conical();
            int2 = &int2_storage;
            p = (param - 0.75) * 4;
        }
        break;
    case NoseShape::parabolic:
        if (param <= 0.5) {
            int2_storage = conical();
            int1 = &int2_storage;
            int2 = &parabolic12;
            p = param * 2;
        } else if (param <= 0.75) {
            int1 = &parabolic12;
            int2 = &parabolic34;
            p = (param - 0.5) * 4;
        } else {
            int1 = &parabolic34;
            int2 = &parabolic;
            p = (param - 0.75) * 4;
        }
        break;
    case NoseShape::haack:
        int1 = &von_karman;
        int2 = &lv_haack;
        p = param * 3;
        break;
    }
    Interpolator blended;
    if (int2 != nullptr) {
        for (const Interpolator* from : {int1, int2}) {
            for (const double m : from->xs()) {
                blended.add(m, p * (*int2)(m) + (1 - p) * (*int1)(m));
            }
        }
        int1 = &blended;
    }
    if (int1 != nullptr) {
        // From fineness 3 to this one.
        const double exponent = std::log(fineness + 1.0) / std::log(4.0);
        for (const double m : int1->xs()) {
            const double stag = blunt(m);
            out.add(m, stag * std::pow((*int1)(m) / stag, exponent));
        }
    }
    // The subsonic region, as a M^b + cd(M = 0), if the measurements start above zero.
    const double min = out.xs().front();
    const double min_value = out(min);
    if (min_value < 0.001) {
        return out;
    }
    const double cd_mach0 = 0.8 * sinphi * sinphi;
    const double min_deriv = (out(min + 0.01) - min_value) / 0.01;
    if (cd_mach0 >= min_value - 0.01 || min_deriv <= 0.01) {
        return out;
    }
    const double b = min * min_deriv / (min_value - cd_mach0);
    const double a = (min_value - cd_mach0) / std::pow(min, b);
    for (double m = 0; m < min; m += 0.05) {
        out.add(m, a * std::pow(m, b) + cd_mach0);
    }
    return out;
}

/// The relative volume of a fin's cross-section, OpenRocket's.
double profile_volume(FinSet::Profile p) {
    switch (p) {
    case FinSet::Profile::square: return 1.0;
    case FinSet::Profile::rounded: return 0.99;
    case FinSet::Profile::airfoil: return 0.85;
    }
    return 1.0;
}

/// A fin set's mass and moments, by strips along the span.
void add_fins(MassSum& sum, const FinSet& f) {
    const double mass = f.mass ? *f.mass : f.density * f.area() * f.thickness * profile_volume(f.profile) * f.count;
    constexpr int strips = 200;
    const double d_eta = f.span / strips;
    double weight = 0.0;
    double first = 0.0;
    double radial2 = 0.0;
    double chord2 = 0.0;
    double second = 0.0;
    for (int k = 0; k < strips; ++k) {
        const double eta = (k + 0.5) * d_eta;
        const double chord = f.root_chord + (f.tip_chord - f.root_chord) * eta / f.span;
        const double x = f.position + f.sweep * eta / f.span + chord / 2.0;
        const double rho = f.body_radius + eta;
        const double w = chord * d_eta;
        weight += w;
        first += w * x;
        second += w * x * x;
        radial2 += w * rho * rho;
        chord2 += w * chord * chord / 12.0;
    }
    const double scale = mass / weight;
    const double x_bar = first / weight;
    // About its own centre: the strips' spread along the axis and within each chord, and, the
    // fins spread evenly round the axis, half their distance from it (a thin plate's).
    const double transverse_own = scale * (second - weight * x_bar * x_bar + chord2) + scale * radial2 / 2.0;
    sum.add(mass, x_bar, scale * radial2, transverse_own);
}

void add_body(MassSum& sum, const Rocket& r) {
    for (const Segment& s : r.body) {
        // A part given by its mass alone is taken as a thin shell, or as its wall if given.
        const bool by_mass = s.mass.has_value();
        const double thickness = s.thickness > 0.0 ? s.thickness : 1e-5;
        const Shell shell = integrate(s, thickness, s.filled);
        if (shell.volume <= 0.0) {
            continue;
        }
        const double density = by_mass ? *s.mass / shell.volume : s.density;
        const double m = density * shell.volume;
        const double x = shell.first_moment / shell.volume;
        sum.add(m, x, density * shell.axial, density * shell.transverse_tip - m * x * x);
    }
    for (const FinSet& f : r.fins) {
        add_fins(sum, f);
    }
    for (const InnerMass& m : r.masses) {
        const double radius = m.diameter / 2.0;
        sum.add(m.mass, m.position, m.mass * radius * radius / 2.0,
                m.mass * (3.0 * radius * radius + m.length * m.length) / 12.0);
    }
}

} // namespace

Barrowman barrowman(const Rocket& r, double reference_area, double reference_length, const std::vector<double>& mach) {
    const double S = reference_area;
    const double L = reference_length;
    // The body's parts: their normal force slopes do not change with Mach number.
    std::vector<std::pair<double, double>> body;  // slope, centre of pressure
    for (const Segment& s : r.body) {
        const double a_fore = pi * s.fore_radius * s.fore_radius;
        const double a_aft = pi * s.aft_radius * s.aft_radius;
        if (std::abs(s.aft_radius - s.fore_radius) < 1e-9) {
            continue;
        }
        const double full_volume = integrate(s, 0.0, true).full_volume;
        body.emplace_back(2.0 * (a_aft - a_fore) / S, s.x0 + (s.length * a_aft - full_volume) / (a_aft - a_fore));
    }
    // The cant the roll forcing is per: the largest, so that its table is the fins' together.
    double cant = 0.0;
    for (const FinSet& f : r.fins) {
        if (std::abs(f.cant) > std::abs(cant)) {
            cant = f.cant;
        }
    }

    Barrowman out;
    for (const double m : mach) {
        const double beta = std::sqrt(1.0 - std::min(m, 0.8) * std::min(m, 0.8));
        double cna = 0.0;
        double moment = 0.0;
        double second = 0.0;
        double clp = 0.0;
        double cld = 0.0;
        for (const auto& [slope, x] : body) {
            cna += slope;
            moment += slope * x;
            second += slope * x * x;
        }
        for (const FinSet& f : r.fins) {
            const double single = fin_lift_slope(f, S, beta);
            const double tau = (f.span + f.body_radius) / f.body_radius;
            const double slope = fin_count_factor(f.count) * (1.0 + 1.0 / tau) * single;
            const double x = fin_center_of_pressure(f);
            cna += slope;
            moment += slope * x;
            second += slope * x * x;

            // Roll: strips of the fins, each at its own angle from the roll rate.
            const double cr = f.root_chord;
            const double ct = f.tip_chord;
            const double s = f.span;
            const double rb = f.body_radius;
            const double lambda = ct / cr;
            const double strip_moment =
                ((cr + 3 * ct) * s * s * s + 4 * (cr + 2 * ct) * rb * s * s + 6 * (cr + ct) * s * rb * rb) / 12.0;
            const double fin_slope = single * S / f.area();  // On the fin's own area.
            clp -= 2.0 * roll_damping_interference(tau, lambda) * f.count * fin_slope * std::cos(f.cant) * strip_moment /
                   (S * L * L);
            const double y_mac = s / 3.0 * (cr + 2 * ct) / (cr + ct);
            const double per_cant = roll_forcing_interference(tau) * f.count * (y_mac + rb) * single / L;
            cld += cant != 0.0 ? per_cant * f.cant / cant : per_cant;
        }
        out.mach.push_back(m);
        out.cna.push_back(cna);
        out.xcp.push_back(cna > 0.0 ? moment / cna : 0.0);
        out.cna_x2.push_back(second);
        out.clp.push_back(clp);
        out.cld.push_back(cld);
    }
    out.cant = cant;
    return out;
}

Drag drag(const Rocket& r, double reference_area, const std::vector<double>& mach) {
    const double S = reference_area;
    const double length = r.length();
    std::vector<Shell> shells;
    std::vector<Interpolator> pressure_of;
    for (const Segment& s : r.body) {
        shells.push_back(integrate(s, 0.0, true));
        pressure_of.push_back(s.aft_radius > s.fore_radius + 1e-9 ? nose_interpolator(s) : Interpolator{});
    }
    Drag out;
    for (const double m : mach) {
        // Friction, fully turbulent, at least the surface's roughness allows, held below
        // Mach 0.1 at its value there.
        const double mf = std::max(m, 0.1);
        const double re = mf * sea_level_sound_speed * length / sea_level_kinematic_viscosity;
        double cf = re < 1e4 ? 1.48e-2 : 1.0 / std::pow(1.5 * std::log(re) - 5.6, 2);
        cf *= 1.0 - 0.1 * mf * mf;
        const double rough = 0.032 * std::pow(r.roughness / length, 0.2) * (1.0 - 0.1 * mf * mf);
        cf = std::max(cf, rough);
        double body_friction = 0.0;
        for (const Shell& sh : shells) {
            body_friction += cf * sh.wet_area / S;
        }
        const double fineness = (length + 0.0001) / r.max_radius();
        double friction = body_friction * (1.0 + 1.0 / (2.0 * fineness));
        for (const FinSet& f : r.fins) {
            friction += f.count * cf * (1.0 + 2.0 * f.thickness / f.mac()) * 2.0 * f.area() / S;
        }

        const double stag = stagnation_cd(m);
        const double base = base_cd(m);
        double pressure = 0.0;
        double base_drag = 0.0;
        for (std::size_t i = 0; i < r.body.size(); ++i) {
            const Segment& s = r.body[i];
            const double frontal = pi * std::abs(s.fore_radius * s.fore_radius - s.aft_radius * s.aft_radius);
            if (std::abs(s.fore_radius - s.aft_radius) < 1e-9) {
                // A tube: none.
            } else if (s.aft_radius < s.fore_radius) {
                // A boat tail, from the base drag.
                const double f = s.length / (2.0 * (s.fore_radius - s.aft_radius));
                if (f < 3.0) {
                    const double cd = base * frontal / S;
                    pressure += f <= 1.0 ? cd : cd * (3.0 - f) / 2.0;
                }
            } else {
                pressure += pressure_of[i](m) * frontal / S;
            }
            // A step outwards from the part ahead meets the air head-on.
            const double ahead = i == 0 ? 0.0 : r.body[i - 1].aft_radius;
            if (ahead < s.fore_radius) {
                pressure += stag * pi * (s.fore_radius * s.fore_radius - ahead * ahead) / S;
            }
            // A step inwards to the part behind, or the end of the body, has base drag.
            const double behind = i + 1 < r.body.size() ? r.body[i + 1].fore_radius : 0.0;
            if (behind < s.aft_radius) {
                base_drag += base * pi * (s.aft_radius * s.aft_radius - behind * behind) / S;
            }
        }
        for (const FinSet& f : r.fins) {
            double leading = f.profile == FinSet::Profile::square ? stag : std::pow(1.0 - m * m, -0.417) - 1.0;
            const double cos_sweep = std::cos(std::atan(f.sweep / f.span));
            leading *= cos_sweep * cos_sweep;
            const double trailing = f.profile == FinSet::Profile::square    ? base
                                    : f.profile == FinSet::Profile::rounded ? base / 2.0
                                                                            : 0.0;
            pressure += f.count * (leading + trailing) * f.span * f.thickness / S;
        }

        // While the motor burns, its jet fills the nozzle's exit: no base drag there.
        double jet = 0.0;
        if (r.motor && r.motor->exit_diameter && !r.body.empty()) {
            const double exit = pi * std::pow(*r.motor->exit_diameter / 2.0, 2);
            const double end = pi * std::pow(r.body.back().aft_radius, 2);
            jet = base * std::min(exit, end) / S;
        }
        out.mach.push_back(m);
        out.friction.push_back(friction);
        out.pressure.push_back(pressure);
        out.base.push_back(base_drag);
        out.power_off.push_back(friction + pressure + base_drag);
        out.power_on.push_back(friction + pressure + base_drag - jet);
    }
    return out;
}

MassProperties dry_mass(const Rocket& r) {
    MassSum sum;
    add_body(sum, r);
    return sum.properties();
}

MassTables mass_tables(const Rocket& r) {
    MassTables out;
    if (!r.motor) {
        return out;
    }
    const Motor& m = *r.motor;
    MassSum dry;
    add_body(dry, r);
    const double centre = m.position - m.length / 2.0;
    const double outer = m.diameter / 2.0;
    const double casing = m.total_mass - m.propellant_mass;
    // The thrust curve's times, and times between them. The propellant falls with the impulse,
    // which is quadratic in time where the thrust changes, and a straight line between two times
    // differs from it by at most the thrust's change times the interval over 8, in impulse: the
    // interval is cut into pieces short enough that this stays below 1e-4 of the propellant.
    std::vector<double> times;
    const double per_impulse = m.propellant_mass / m.impulse();
    for (std::size_t i = 0; i + 1 < m.times.size(); ++i) {
        const double a = m.times[i];
        const double dt = m.times[i + 1] - a;
        const double error = per_impulse * std::abs(m.thrusts[i + 1] - m.thrusts[i]) * dt / 8.0;
        const int pieces = std::max(1, static_cast<int>(std::ceil(std::sqrt(error / (1e-4 * m.propellant_mass)))));
        times.push_back(a);
        for (int j = 1; j < pieces; ++j) {
            times.push_back(a + dt * j / pieces);
        }
    }
    times.push_back(m.times.back());
    for (const double t : times) {
        MassSum sum = dry;
        // The casing, a thin tube.
        sum.add(casing, centre, casing * outer * outer, casing * (outer * outer / 2.0 + m.length * m.length / 12.0));
        // The grain, filling the casing round a bore of half its radius, burning outwards.
        const double left = m.propellant_at(t);
        if (left > 0.0) {
            const double inner2 = outer * outer * (1.0 - 0.75 * left / m.propellant_mass);
            sum.add(left, centre, left * (outer * outer + inner2) / 2.0,
                    left * (3.0 * (outer * outer + inner2) + m.length * m.length) / 12.0);
        }
        out.time.push_back(t);
        out.values.push_back(sum.properties());
    }
    return out;
}

} // namespace rigg::rocket
