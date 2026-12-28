#include "World.h"
#include <istream>
#include <ostream>
namespace tide {
namespace {
constexpr double rad = pi / 180.;
double clampTurn(double a, double limit) {
    return std::clamp(a, -limit, limit);
}
} // namespace
const char* Ascent::Axes::name() const {
    constexpr const char* names[] = {"自由", "稳定", "顺行", "逆行", "径向", "水平", "法向"};
    return names[std::clamp(hold, 0, int(Normal))];
}
bool Ascent::inertial() const {
    return axes.reference == 2 || (!axes.reference && altitude() >= 52.);
}
V Ascent::indicator() const {
    return inertial() ? p.v : p.v - groundSpin().Cross(p.r);
}
V Ascent::referenceDirection() const {
    V up = unit(p.r), drift = indicator();
    if (program || guided) {
        double v = (program ? turn.at(altitude()) : pitch) * rad;
        return up * sin(v) + along() * cos(v);
    }
    if (axes.hold == Axes::Out)
        return up;
    if (axes.hold == Axes::Horizontal) {
        V flat = drift - up * drift.Dot(up);
        return length(flat) > .003 ? unit(flat) : along();
    }
    if (axes.hold == Axes::Normal)
        return unit(p.r.Cross(drift));
    if (axes.hold == Axes::Prograde || axes.hold == Axes::Retrograde)
        return length(drift) < .003 ? V{} : unit(drift) * (axes.hold == Axes::Prograde ? 1. : -1.);
    return {};
}
Quaternion Ascent::attitude() const {
    if (axes.active)
        return axes.q;
    V dir = direction(), right = unit(along().Cross(unit(p.r)));
    Quaternion q = Quaternion::view(azimuth(dir), asin(std::clamp(dir.y, -1., 1.)));
    V local = q.local(right);
    q = q * Quaternion::axis(V(0, 0, atan2(local.y, local.x)));
    q.normalize();
    return q;
}
double Ascent::rateOfFlow() const {
    double p = atmosphere(altitude() * 1000.).pressure / 101325.;
    return running && fuel > 1.e-8 ? throttle * stage().thrust(p) / (stage().isp(p) * 9.80665) : 0.;
}
void Ascent::selectHold(int lock) {
    axes.hold = std::clamp(lock, 0, int(Axes::Normal));
    if (axes.hold != Axes::Damping) {
        program = guided = false;
        warp = 0;
    }
}
void Ascent::rotate(const Control& in, double dt, double mass, double thrust, V air) {
    const double yaw = std::clamp(in.turn + in.strafe, -1., 1.);
    auto& s = axes;
    bool moving = in.tilt || yaw || in.roll;
    if (!s.active) {
        s.q = attitude();
        s.active = true;
        s.omega = {pitchRate * rad, -yawRate * rad, 0.};
        pitchRate = yawRate = 0.;
    }
    if (moving) {
        program = false;
        if (s.hold > Axes::Damping)
            s.hold = Axes::Damping;
    }
    // Constant-radius tank approximation. Perpendicular inertia and gimbal
    // authority change when the lower stage falls away and fuel is burned.
    double span = (level ? 0. : 34.2 * kit.stack(0).length) + 16.4 * kit.stack(1).length + 6.7;
    double radius = 1.89 * stage().width;
    double transverse = mass * (span * span / 12. + .25 * radius * radius);
    double axial = .5 * mass * radius * radius;
    V inertia(transverse, transverse, axial);
    V stick(in.tilt, -yaw, -in.roll);
    double fine = in.sprint ? .225 : 1.;
    V desired = stick * V(.139, .139, .49) * fine;
    // Authority comes from exhaust deflection, aero fins, the flywheels and
    // optional cold-gas jets. No thrust means no thrust-vector authority.
    double fins = level ? 0. : q * 4.5 * .26 * span;
    double main = thrust * sin((level ? 5.8 : 6.3) * rad) * .45 * span;
    double roll = thrust * radius * (level && stage().bells == 1 ? 0. : .048);
    V motors(main + fins + 9800., main + fins + 9800., roll + .066 * fins + 3700.);
    V jets = s.gas ? V(5600. * .45 * span, 5600. * .45 * span, 10400. * radius) : V{};
    // On coast a reaction wheel or jet needs time to stop a slew.
    // Approach the target on the braking curve for the available torque.
    const V target = referenceDirection();
    if (!moving && length(target) > .5) {
        const V body = s.q.local(target);
        const V axis = V(0., 0., -1.).Cross(body);
        const double a = atan2(length(axis), -body.z);
        const double accel = (motors.x + jets.x) / transverse;
        const double stop = sqrt(1.62 * accel * a);
        desired = (length(axis) < 1.e-9 ? V(1., 0., 0.) : unit(axis)) * std::min({.155, 2.7 * a, stop});
    }
    V torque{}, used{}, order{};
    for (int k = 0; k < 3; k++) {
        double requested =
            s.hold ? (desired[k] - s.omega[k]) * inertia[k] * 7.4 : stick[k] * fine * (motors[k] + jets[k]);
        double actuator = clampTurn(requested, motors[k]);
        used[k] = clampTurn(requested - actuator, jets[k]);
        order[k] = actuator / motors[k];
        torque[k] = actuator + used[k];
    }
    // Share the cone between pitch, yaw and differential roll. Sum the
    // force and moment from the SAME individual pivots that are drawn.
    // Roll is a tangential cant, whose transverse forces cancel on a
    // balanced ring. One central upper engine has no such authority.
    vectoring = {};
    exhaustMean = {0., 0., 1.};
    if (thrust > .01 && order.Dot(order) > 1.e-18) {
        double sine = sin((level ? 5.8 : 6.3) * rad);
        const int count = stage().bells;
        V ports[13];
        double square = 0.;
        for (int i = 0; i < count; ++i) {
            ports[i] = kit.stagePort(level, i);
            ports[i].z = .45 * span;
            square += ports[i].x * ports[i].x + ports[i].y * ports[i].y;
        }
        vectoring = {-order.y * sine, order.x * sine,
                     square > 1.e-8 ? order.z * roll * count / (thrust * square) : 0.};
        double peak = sine * sine;
        for (int i = 0; i < count; ++i) {
            double x = vectoring.x + ports[i].y * vectoring.z, y = vectoring.y - ports[i].x * vectoring.z;
            peak = std::max(peak, x * x + y * y);
        }
        vectoring *= sine / sqrt(peak);
        V sum{}, moment{};
        for (int i = 0; i < count; ++i) {
            V n = nozzleAxis(i);
            sum += n;
            moment -= ports[i].Cross(n);
        }
        exhaustMean = sum / double(count);
        torque += moment * (thrust / count) - order * V(main, main, roll);
    }
    s.jet = std::hypot(used.x, used.y) / (.45 * span) + std::abs(used.z) / radius;
    s.used += dt * s.jet / 2850.;
    V wind = s.q.local(unit(air));
    // A centre of pressure aft of the centre of mass produces a restoring
    // moment. Damping vanishes with the atmosphere and is not an SAS.
    double restoring = q * stage().drag * (level ? .068 : .114) * span;
    torque += V(wind.y, -wind.x, 0.) * restoring;
    torque -= s.omega * inertia * V(1., 1., .36) * (.23 * saturate(q / 30000.));
    // Exact torque-free drift of an axisymmetric body between half kicks.
    // In inertial coordinates angular momentum stays fixed. The remaining
    // spin is about the body's long axis. Both rotations are finite.
    V half = torque / inertia * (.5 * dt);
    V w = s.omega + half;
    V h = s.q.turn(w * inertia);
    double twist = w.z * (1. - axial / transverse);
    auto local = Quaternion::axis({0., 0., twist * dt});
    s.q = Quaternion::axis(h * (dt / transverse)) * s.q * local;
    s.q.normalize();
    s.omega = local.local(w) + half;
    if (length(s.omega) > 2.24)
        s.omega = unit(s.omega) * 2.24;
    V d = s.q.turn({0., 0., -1.});
    pitch = asin(std::clamp(d.Dot(unit(p.r)), -1., 1.)) / rad;
}
void Ascent::Axes::save(std::ostream& out) const {
    out << "GIMBAL " << active << " " << gas << " " << locked << " " << fine << " " << classic << " " << hold
        << " " << reference << " " << q.w << " " << q.v.x << " " << q.v.y << " " << q.v.z << " " << omega.x
        << " " << omega.y << " " << omega.z << " " << used << "\n";
}
bool Ascent::Axes::load(std::istream& in) {
    std::string name;
    return (in >> name >> active >> gas >> locked >> fine >> classic >> hold >> reference >> q.w >> q.v.x >>
            q.v.y >> q.v.z >> omega.x >> omega.y >> omega.z >> used) &&
           name == "GIMBAL" && hold >= 0 && hold <= Normal && reference >= 0 && reference <= 2 &&
           std::abs(q.w * q.w + q.v.Dot(q.v) - 1.) < 1.e-6 && length(omega) <= 2.241 && used >= 0. &&
           used <= 16000.;
}
} // namespace tide
