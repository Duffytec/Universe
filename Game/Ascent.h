#pragma once
#include "Orbit.h"
#include "Geography.h"
namespace tide {
struct Air {
    double density, pressure, sound;
};
// SI atmosphere with a cut-off high in the mesosphere.
Air atmosphere(double metres);
V groundSpin();
struct Spaceport {
    const char* name;
    const char* code;
    Geo place;
    V deck;
    double north;
    V spin;
    // Transform vectors in the pad tangent frame to the common Earth
    // orbit axes at ignition. Body angular rates stay in body coordinates.
    Quaternion toOrbit;
};
constexpr int spaceports = 5;
// Index 0 exists only to finish ascents already in flight in older saves.
const Spaceport& spaceport(int index);
// A launch begins in the inertial frame whose axes coincide with the
// rotating launch site at ignition. p uses the orbital integrator's km, km/s.
// UI angles, target altitude and the force model use degrees, km and SI.
struct TurnProgram {
    static constexpr int count = 11;
    struct Knot {
        double km, pitch;
    };
    std::array<Knot, count> points{{{.8, 90.},
                                    {4., 77.},
                                    {11., 65.},
                                    {22., 55.},
                                    {40., 43.},
                                    {60., 36.},
                                    {85., 28.},
                                    {120., 13.},
                                    {166., 6.},
                                    {220., -1.},
                                    {290., -9.}}};
    double at(double km) const;
    int next(double km) const;
    void adjust(int i, double height, double angle);
    bool valid() const;
};
// Osculating two-body coast from the current inertial state. The ground
// intersection is geometric, not a landing prediction through the atmosphere.
// For ellipses use eccentric anomaly as the plotting parameter. Sampling the
// entire orbit never advances the simulation or iterates Kepler per vertex.
struct CutoffArc {
    explicit CutoffArc(KeplerState state);
    KeplerState start;
    Apsides orbit;
    V u{}, v{}, centre{};
    double initial = 0., span = 0., seconds = 0.;
    bool collision = false;
    V point(double fraction) const;
    double elapsed(double fraction) const;
};
struct Ascent {
    struct Axes {
        Quaternion q;
        V omega{}; // right, up, aft in radians / second
        bool active = false, gas = false, locked = false, fine = false, classic = false;
        int hold = 1, reference = 0;
        enum { Off, Damping, Prograde, Retrograde, Out, Horizontal, Normal };
        double used = 0., jet = 0.;
        const char* name() const;
        void save(std::ostream&) const;
        bool load(std::istream&);
    } axes;
    // Instantaneous outputs of the force allocator, recomputed on each
    // integration step. All engine directions point aft in the hull frame.
    V vectoring{}, exhaustMean{0., 0., 1.};
    V nozzleAxis(int i) const {
        const auto p = kit.stagePort(level, i);
        const double x = vectoring.x + p.y * vectoring.z, y = vectoring.y - p.x * vectoring.z;
        return {x, y, sqrt(std::max(0., 1. - x * x - y * y))};
    }
    V propulsiveAxis() const { return axes.active ? axes.q.turn(-exhaustMean) : direction(); }
    Quaternion attitude() const;
    bool inertial() const;
    V indicator() const;
    V referenceDirection() const;
    double rateOfFlow() const;
    double power() const { return running && fuel > 1.e-7 ? throttle : 0.; }
    void rotate(const Control&, double dt, double mass, double thrust, V air);
    void selectHold(int lock);
    int rangeId = 0;
    const Spaceport& port() const { return spaceport(rangeId); }
    // Launch position already includes the site's radial direction. A
    // map projection offset must never be interpreted as orbital height.
    V cameraKm(V mountMetres) const {
        mountMetres.y += port().deck.y;
        return p.r + Quaternion::axis(port().spin * age).turn(mountMetres) * .001;
    }
    KeplerState p{};
    Loadout kit;
    const Loadout::Stage& stage() const { return kit.stack(level); }
    static constexpr double rate[] = {1., 5., 15., 40.};
    int level = 0, warp = 0;
    bool guided = true, running = false;
    bool armed = false, program = false;
    TurnProgram turn{};
    double pitchRate = 0., yawRate = 0.;
    bool customTurn = false;
    struct Trial {
        KeplerState injection{};
        double h = 0., vr = 0., elapsed = 0., maximum = 0., fuel = 0., low = 0., high = 0., speed = 0.;
        bool closed = false;
    } forecast;
    Trial predictTurn(double orbiter, const TurnProgram& law) const;
    void tune(double orbiter);
    double cutoff() const;
    double cutoffSeconds(double orbiter) const;
    double activeWarp = 1.;
    static constexpr double liftTwr = 1.04;
    double fullTwr(double orbiter) const;
    double twr(double orbiter) const { return fullTwr(orbiter) * throttle; }
    double stageReserve(double orbiter, double pressurePa) const;
    void setPower(double value);
    const char* mode() const { return guided ? "自动制导" : program ? "高度俯仰" : "手动"; }
    void manual(bool curve = false) {
        guided = false;
        program = curve;
        if (curve)
            axes.hold = Axes::Damping;
    }
    void enableGuide(bool yes);
    void configure(double orbiter, double km, double az);
    void savePilot(std::ostream&) const;
    bool loadPilot(std::istream&);
    double fuel = kit.stack(0).loadedFuel, age = 0, pitch = 90, heading = 90, throttle = 1, target = 300,
           maxQ = 0, q = 0, acceleration = 0, since = 0, airSpeed = 0;
    // A one-shot preview, integrated only when the pad settings change.
    double predicted = 0, estimate = 0;
    bool reachable = false;
    enum Result { Flying, Release, Abort };
    double altitude() const;
    double mass(double orbiter) const;
    double reserve(double orbiter) const;
    void setup(double orbiter, double km = 300, double az = 90);
    V along() const;
    V direction() const;
    bool separate();
    Result integrate(const Control&, double seconds, double orbiter);
    void save(std::ostream&) const;
    bool load(std::istream&);
};
} // namespace tide
