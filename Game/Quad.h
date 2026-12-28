#pragma once
#include "Orbit.h"
#include <iosfwd>
namespace tide {
struct Control;
struct Pilot;
// SI throughout. Local axes are starboard, up and aft. Motor order is
// (-x,-z), (-x,+z), (+x,-z), (+x,+z), matching the four rendered arms.
struct Quad {
    // Menagerie X2 mass model and motor limits. Use measured disc centres
    // from the OBJ for clearance, thrust and rendering. RPM and spool time
    // are gameplay estimates, not a calibration of the manufacturer's ESC.
    static constexpr double radius = .1322713, rotorInertia = .000017;
    static constexpr double front = .188246, rear = .176473, gx = .5 * (front + rear), gz = .142619;
    static constexpr double skids = .0591232, mass = 1.325, weight = mass * 9.80665;
    static constexpr double maxSpeed = 1130., thrustConstant = 13. / (maxSpeed * maxSpeed), yawArm = .0201;
    static V hub(int i) {
        return {(i >= 2 ? 1. : -1.) * (i & 1 ? rear : front), i & 1 ? .02533 : -.00601, i & 1 ? gz : -gz};
    }
    static V leg(int i) { return {i >= 2 ? .024 : -.024, -skids, i & 1 ? .101 : -.023}; }
    static V camera() { return {0., .0105, -.154}; }
    static constexpr double peak = thrustConstant * maxSpeed * maxSpeed;
    enum Mode { Height, Angle, Rates };
    Mode mode = Height;
    bool live = false, fpv = false, stopped = false;
    int uptilt = 20;
    double cameraPitch() const { return uptilt * pi / 180.; }
    void tilt(int step) { uptilt = std::clamp(uptilt + step, -15, 60); }
    Quaternion q;
    V velocity{}, omega{}, integral{}, previous{}, filtered{}, acceleration{};
    double heading = 0., altitude = 0., collective = 0., requested = 0., impact = 0., drawn = 0.;
    std::array<double, 4> speed{}, theta{}, boost{};
    void ground(const std::array<double, 4>& clearance);
    void touch(V point, V normal, double wet);
    static const char* label(Mode m);
    void start(const Pilot&);
    void select(Mode, const Pilot&);
    void servo(const Control&, const Pilot&, double h, double t, double power);
    void plant(const std::array<double, 4>& desired, double dt, double now);
    void save(std::ostream&) const;
    bool load(std::istream&);
    double rpm() const { return (speed[0] + speed[1] + speed[2] + speed[3]) * (7.5 / pi); }
    V nose() const { return q.turn({0., 0., -1.}); }
    V top() const { return q.turn({0., 1., 0.}); }
    double bank() const { return atan2(q.turn({1., 0., 0.}).y, top().y); }
};
} // namespace tide
