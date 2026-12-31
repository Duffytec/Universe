#pragma once
#include "Orbit.h"
#include "RideSetup.h"
#include <iosfwd>
namespace tide {
struct Control;
struct Pilot;
// SI throughout. Local axes are starboard, up and aft. Motor order is
// (-x,-z), (-x,+z), (+x,-z), (+x,+z), matching the four rendered arms.
// Metres about centre of mass. Every contact, rotor, FPV camera, and
// downwash emitter reads these same points. Propulsion is per motor.
struct QuadProfile {
    const char* name;
    double mass, peak, maxSpeed;
    V inertia;
    double rotorInertia, yawArm, spoolUp, spoolDown, damping;
    double radius, front, rear, gz, frontY, rearY;
    double skids, skidX, skidFront, skidRear;
    V camera, crown;
    double lens, bodyRadius, clearance, boom;
    V linear, quadratic;
    double minutes, cruise, sprint, climb, descend;
    bool measured = false;
    double gx = (front + rear) * .5, weight = mass * 9.80665;
    V hub(int i) const {
        return {(i >= 2 ? 1. : -1.) * (i & 1 ? rear : front), i & 1 ? rearY : frontY, i & 1 ? gz : -gz};
    }
    V leg(int i) const { return {i >= 2 ? skidX : -skidX, -skids, i & 1 ? skidRear : skidFront}; }
    double thrust(double omega) const;
    double motor(double newtons) const;
    // Fully deflected direct stick. This is a speed request for the flight
    // controller. Drag, available thrust and tilt still set the actual speed.
    double dash() const;
    V momentum(V velocity) const {
        return {velocity.x * inertia.x, velocity.y * inertia.y, velocity.z * inertia.z};
    }
    V inverse(V j) const { return {j.x / inertia.x, j.y / inertia.y, j.z / inertia.z}; }
};
struct Quad {
    enum Platform { X2, Micro, Survey, Count };
    static const QuadProfile fleet[Count];
    Platform type = X2;
    const QuadProfile& spec() const { return fleet[type]; }
    static const QuadProfile& standard() { return fleet[X2]; }
    enum Mode { Height, Angle, Rates };
    Mode mode = Height;
    bool live = false, fpv = false, stopped = false;
    int uptilt = 20;
    double cameraPitch() const { return uptilt * pi / 180.; }
    void tilt(int step) { uptilt = std::clamp(uptilt + step, -15, 60); }
    Quaternion q;
    V velocity{}, omega{}, integral{}, previous{}, filtered{}, acceleration{};
    // Transient lens state, never a saved autopilot or a change to the
    // airframe. The operator can always switch back to the rigid FPV view.
    double lensYaw = 0., lensTilt = 0., blend = 0., focal = 1.;
    void frame(V subject, const Pilot&, double dt);
    Quaternion optics(double pitch) const;
    double heading = 0., altitude = 0., collective = 0., requested = 0., impact = 0., drawn = 0.;
    std::array<double, 4> speed{}, theta{}, boost{};
    void ground(const std::array<double, 4>& clearance);
    void touch(V point, V normal, double wet);
    static const char* label(Mode m);
    void start(const Pilot&);
    void select(Mode, const Pilot&);
    void servo(const Control&, const Pilot&, double h, double t, double power, double clearance,
               const RideSetup& tune = {});
    void plant(const std::array<double, 4>& desired, double dt, double now);
    void save(std::ostream&) const;
    bool load(std::istream&);
    double rpm() const { return (speed[0] + speed[1] + speed[2] + speed[3]) * (7.5 / pi); }
    V nose() const { return q.turn({0., 0., -1.}); }
    V top() const { return q.turn({0., 1., 0.}); }
    double bank() const { return atan2(q.turn({1., 0., 0.}).y, top().y); }
};
} // namespace tide
