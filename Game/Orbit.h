#pragma once
#include "Spacecraft.h"
#include <iosfwd>

namespace tide {
// Near-planet state is inertial, in km and seconds. Programmed impulses are
// entered in metres per second in the frame of the orbit AT the node.
struct KeplerState {
    V r{}, v{};
};
struct Apsides {
    double energy = 0, eccentricity = 0, inclination = 0, semiMajor = 0;
    double low = 0, high = 0, period = 0, toLow = 0, toHigh = 0;
    V eccentric{}, normal{}, along{}, radial{};
    bool closed = false;
};
struct Axes {
    V along, out, normal;
    V vector(V x) const { return along * x.x + out * x.y + normal * x.z; }
};
Axes rtn(const KeplerState& p);
double tiltToPole(V normal, int world);
Apsides elements(const KeplerState& p, double mu);
KeplerState kepler(KeplerState p, double dt, double mu);
bool lambert(V start, V end, double seconds, double mu, V& velocity);
double gravityKm(int system);
double orbitalScale(int system);
double safeHeight(int system);

struct Quaternion {
    double w = 1.;
    V v{};
    Quaternion operator*(Quaternion b) const {
        return {w * b.w - v.Dot(b.v), b.v * w + v * b.w + v.Cross(b.v)};
    }
    V turn(V p) const { return p + v.Cross(v.Cross(p) + p * w) * 2.; }
    V local(V p) const { return p - v.Cross(p * w - v.Cross(p)) * 2.; }
    static Quaternion axis(V rot);
    static Quaternion view(double yaw, double pitch);
    void normalize();
};
struct NodeBurn {
    double time = 0;
    V dv{};
};
struct Firing {
    V aim{};
    double wait = 0., remaining = 0., duration = 0.;
};
struct Route {
    static constexpr int limit = 3;
    static constexpr double horizon = 22. * 86400.;
    int count = 0;
    bool armed = false, continuous = false;
    std::array<Firing, limit> program{};
    std::array<NodeBurn, limit> burns{};
    void reset() {
        count = 0;
        armed = continuous = false;
    }
    double cost() const;
    int insert(double time, V dv);
    void erase(int index);
    void move(int index, double time);
    bool transfer(KeplerState initial, double mu, double targetRadius, double delay = 30.);
    bool circular(KeplerState initial, double mu);
    bool evaluate(KeplerState initial, double mu, double bodyRadius, std::array<KeplerState, limit>& at,
                  std::array<KeplerState, limit>& after) const;
};
struct Projection {
    std::array<Firing, Route::limit> program{};
    std::array<KeplerState, Route::limit> before{}, at{}, after{};
    enum Status { Clear, Intercept, Overlap, OutOfFuel, TooEarly };
    Status status = Clear;
    double earliest = 0.;
    double gateAt = -1.;
    V portal{};
};
bool encounter(KeplerState start, int system, double seconds, double& time, V& point);
KeplerState burnPath(KeplerState p, V aim, double mass, double time, bool boost, double mu,
                     const Loadout& kit = {});
struct Control;
struct Orbit {
    Loadout kit;
    bool valid = false, approach = false, lunar = false, martian = false;
    bool returning = false;
    double transferWarp = 0.;
    double warpLimit() const { return transferWarp > 0. ? 21600. : 2400.; }
    double epoch = 0, propellant = 9600., cargo = 0, throttle = 0, burn = 0, coastRate = 1, burnCost = 0;
    int warp = 0, hold = 1;
    Quaternion attitude;
    V velocity{}, omega{}, mouse{};
    Route plan;
    static constexpr double rates[6] = {1., 5., 25., 120., 600., 2400.};
    static constexpr int countModes = 10;
    static constexpr const char* modes[countModes] = {"自由姿态", "姿态保持", "顺行锁定", "逆行锁定",
                                                      "径向朝外", "轨道法向", "对准目标", "径向朝内",
                                                      "反法向",   "背向目标"};
    // Shared tank, distinct engine operating points. Translation commands
    // can fire one opposed pair on each axis at the same time.
    static constexpr double jetSpeed = 3000., jetThrust = 3200.;
    double jets = 0.;
    double thrust(bool fast) const { return kit.thrust(fast); }
    double flow(bool fast) const { return thrust(fast) / exhaust(fast); }
    Projection project(KeplerState p, int system, bool boost) const;
    bool loadSequence(std::istream&, bool boost);
    void saveSequence(std::ostream&) const;
    double mass() const { return kit.dryMass() + cargo + propellant; }
    double exhaust(bool fast) const { return kit.exhaust(fast); }
    double budget(bool fast) const { return exhaust(fast) * std::log(mass() / (mass() - propellant)); }
    double spend(double request, bool fast);
    void reset();
    void steer(const Control& in, double dt, const Axes& axes, V aim, bool paused);
    bool save(std::ostream&) const;
    bool load(std::istream&);
};
} // namespace tide
