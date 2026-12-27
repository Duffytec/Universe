#pragma once
#include "Orbit.h"
#include <iosfwd>
namespace tide {
struct Control;
struct Pilot;
// SI throughout. Local axes are starboard, up and aft. Motor order is
// (-x,-z), (-x,+z), (+x,-z), (+x,+z), matching the four rendered arms.
struct Quad {
    static constexpr double radius = .189, rotorInertia = .000042;
    static constexpr double mass = 1.63, gx = .326, gz = .246, weight = mass * 9.80665;
    static constexpr double maxSpeed = 1130., thrustConstant = 8.34e-6, yawArm = .0175;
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
