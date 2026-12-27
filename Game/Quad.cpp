#include "World.h"
#include <istream>
#include <ostream>

namespace tide {
namespace {
const V J(.038, .092, .067);
constexpr double g0 = 9.80665;
V inertia(V w) {
    return {w.x * J.x, w.y * J.y, w.z * J.z};
}
double limit(double a, double peak) {
    return std::clamp(a, -peak, peak);
}
V clip(V a, double maximum) {
    double n = length(a);
    return n > maximum ? a * (maximum / n) : a;
}
} // namespace
const char* Quad::label(Mode mode) {
    return mode == Rates ? "角速率" : mode == Angle ? "自稳" : "定高";
}
void Quad::start(const Pilot& drone) {
    *this = {};
    live = true;
    heading = drone.yaw;
    altitude = drone.pos.y;
    collective = requested = weight / (4. * peak);
    speed.fill(sqrt(weight / (4. * thrustConstant)));
    q = Quaternion::view(heading, 0.);
}
void Quad::select(Mode how, const Pilot& drone) {
    if (!live)
        start(drone);
    mode = how;
    heading = drone.yaw;
    altitude = drone.pos.y;
    integral = filtered = {};
    previous = omega;
    collective = saturate(collective);
}
void Game::quadMode(bool recover) {
    if (mode != Mode::Drone)
        return;
    quad.select(recover ? Quad::Height : Quad::Mode((int(quad.mode) + 1) % 3), drone);
    if (recover)
        drone.pitch = -.12;
    say(quad.mode == Quad::Height  ? "定高   /   松杆减速   空格上升   Ctrl 下降"
        : quad.mode == Quad::Angle ? "自稳   /   手动油门   空格加推力   Ctrl 减推力"
                                   : "角速率   /   松杆保留姿态   X 恢复定高");
}
void Quad::servo(const Control& in, const Pilot& drone, double dt, double now, double power) {
    V stick = clip({in.move, 0., in.strafe}, 1.);
    V target;
    if (mode == Rates) {
        const double rate = in.sprint ? 6.2 : 3.43;
        target = {-stick.x * rate, limit(-3.1 * (in.turn + in.roll) - wrap(heading - drone.yaw) * 6., 3.45),
                  -stick.z * rate};
    } else {
        double lean = in.sprint ? .689 : .383;
        V slope = stick * (-lean);
        if (mode == Height && length(stick) < .015) {
            // Braking is a pitch/roll request, never a velocity reset.
            slope =
                clip({velocity.Dot(forward(heading)) * .096, 0., velocity.Dot(right(heading)) * .096}, .462);
        }
        Quaternion wanted = Quaternion::view(heading, 0.) * Quaternion::axis(slope);
        Quaternion error = Quaternion{q.w, -q.v} * wanted;
        target = clip(error.v * (error.w < 0. ? -13.8 : 13.8), 4.75);
        // Yaw authority comes from drag torque alone. Limit the request
        // by the stopping distance at available differential thrust.
        double yawError = wrap(heading - drone.yaw);
        target.y = -limit(2.66 * yawError, std::min(2.45, sqrt(3.65 * std::abs(yawError))));
    }
    double supply = 1. - .116 * (1. - smooth(power / 19.));
    double maximum = 4. * peak * supply * supply;
    if (mode == Height) {
        double vz = in.lift * (in.lift > 0. ? 10.65 : 6.28);
        if (std::abs(vz) > .001)
            altitude = drone.pos.y;
        else
            vz = limit((altitude - drone.pos.y) * 1.7, 5.1);
        double az = std::clamp((vz - velocity.y) * 3.21, -7.32, 15.9);
        double force = mass * (g0 + az + .013 * velocity.y * std::abs(velocity.y));
        collective = saturate(force / (maximum * std::max(.375, top().y)));
    } else if (in.collective >= 0.)
        collective = saturate(in.collective);
    else
        collective = saturate(collective + in.lift * dt * .414);
    // Angular-rate feedback with body-frame feed-forward and filtered
    // gyro derivative. Freeze the integrator at collective saturation.
    V error = target - omega;
    if (collective > .041 && collective < .944)
        integral = clip(integral + error * dt, .53);
    filtered += ((omega - previous) / dt - filtered) * (1. - exp(-71. * dt));
    previous = omega;
    V demand = error * 21.4 + integral * 14.5 - filtered * .26;
    demand.y = error.y * 9.74 + integral.y * 1.17 - filtered.y * .14;
    V tau = inertia(demand) + omega.Cross(inertia(omega));
    std::array<double, 4> effort{};
    double low = 0., high = 0.;
    // Account for the actual rectangular arms. Scale roll and pitch
    // together; allow yaw only the remaining counter-torque.
    for (int i = 0; i < 4; ++i) {
        int sx = i >= 2 ? 1 : -1, sz = (i & 1) ? 1 : -1;
        double f = .25 * (sx * tau.z / gx - sz * tau.x / gz);
        low = std::min(low, f);
        high = std::max(high, f);
        effort[i] = f;
    }
    const double cap = maximum * .25;
    double scale = cap / std::max(cap, high - low);
    double base = std::clamp(collective * cap, -low * scale, std::max(-low * scale, cap - high * scale));
    double yaw =
        limit(tau.y / (4. * yawArm), std::max(0., std::min(base + low * scale, cap - base - high * scale)));
    for (int i = 0; i < 4; ++i) {
        int sign = (i == 0 || i == 3) ? 1 : -1;
        double thrust = base + effort[i] * scale + sign * yaw;
        effort[i] = sqrt(std::clamp(thrust, 0., cap) / thrustConstant);
    }
    plant(effort, dt, now);
}
void Quad::plant(const std::array<double, 4>& desired, double dt, double now) {
    V torque;
    double thrust = 0.;
    drawn = 0.;
    for (int i = 0; i < 4; i++) {
        int sx = i >= 2 ? 1 : -1, sz = (i & 1) ? 1 : -1;
        double command = std::clamp(desired[i], 0., maxSpeed);
        speed[i] += (command - speed[i]) * (1. - exp(-dt / (command > speed[i] ? .039 : .055)));
        theta[i] = wrap(theta[i] - dt * sx * sz * speed[i]);
        double f = thrustConstant * speed[i] * speed[i];
        thrust += f;
        torque += V(-sz * gz, sx * sz * yawArm, sx * gx) * f;
        drawn += speed[i] * speed[i] * speed[i];
    }
    double hover = sqrt(weight / (4. * thrustConstant));
    drawn = .115 + .885 * drawn / (4. * hover * hover * hover);
    requested = thrust / weight;
    torque -= omega * .007;
    V net = torque - omega.Cross(inertia(omega));
    V next = clip(omega + V(net.x / J.x, net.y / J.y, net.z / J.z) * dt, 14.);
    q = q * Quaternion::axis((next + omega) * (.5 * dt));
    q.normalize();
    omega = next;
    V wind{.37 * sin(now * .679) + .19 * sin(now * 1.71), .047 * sin(1.13 * now), .23 * sin(.428 * now)};
    V air = q.local(velocity - wind);
    V drag{air.x * (.117 + .028 * std::abs(air.x)), air.y * (.133 + .038 * std::abs(air.y)),
           air.z * (.122 + .021 * std::abs(air.z))};
    acceleration = q.turn(V(0., thrust, 0.) - drag) / mass - V(0., g0, 0.);
    velocity = clip(velocity + acceleration * dt, 64.);
}
void Game::flyQuad(const Control& in, double dt) {
    auto& d = quad;
    if (!d.live)
        d.start(drone);
    d.impact = std::max(0., d.impact - 2. * dt);
    double yaw = std::clamp(in.turn + in.roll, -1., 1.);
    if (d.mode != Quad::Rates)
        d.heading = wrap(d.heading + yaw * (in.sprint ? 2.92 : 1.83) * dt);
    int n = std::clamp(int(std::ceil(dt * 240.)), 1, 24);
    double h = dt / n;
    for (int k = 0; k < n; ++k) {
        V initial = drone.pos, previous = d.velocity;
        d.servo(in, drone, h, proper - dt + (k + 1) * h, droneCharge);
        V travel = (previous + d.velocity) * (.5 * h);
        drone.pos.y += travel.y;
        moveSurface(drone.pos, travel, Mode::Drone);
        auto collide = [&](double& v) {
            d.impact = std::max(d.impact, saturate(std::abs(v) / 13.));
            v *= -.174;
        };
        if (drone.pos.x == initial.x && std::abs(travel.x) > .000001)
            collide(d.velocity.x);
        if (drone.pos.z == initial.z && std::abs(travel.z) > .000001)
            collide(d.velocity.z);
        double floor = floorAt(drone.pos), water = waterAt(drone.pos);
        double bottom = std::max(floor + .17, water + .143);
        if (drone.pos.y < bottom) {
            drone.pos.y = bottom;
            if (d.velocity.y < 0.)
                collide(d.velocity.y);
            double friction = exp(-h * (water >= floor ? 18. : 6.));
            d.velocity.x *= friction;
            d.velocity.z *= friction;
            d.altitude = std::max(bottom, d.altitude);
        }
        V line = d.nose();
        if (std::abs(line.y) < .99999)
            drone.yaw = azimuth(line);
        if (d.mode == Quad::Rates)
            d.heading = drone.yaw;
        droneCharge = std::max(0., droneCharge - h * .694 * d.drawn);
    }
    if (!droneCharge)
        command(Command::Drone);
}
void Quad::save(std::ostream& out) const {
    out << "QUAD " << live << ' ' << int(mode) << ' ' << heading << ' ' << altitude << ' ' << collective << ' '
        << q.w;
    for (auto v : {q.v, velocity, omega, integral, previous, filtered})
        out << ' ' << v.x << ' ' << v.y << ' ' << v.z;
    for (auto s : speed)
        out << ' ' << s;
    for (auto a : theta)
        out << ' ' << a;
    out << '\n';
}
bool Quad::load(std::istream& in) {
    std::string tag;
    int m;
    if (!(in >> tag >> live >> m >> heading >> altitude >> collective >> q.w) || tag != "QUAD" || m < 0 ||
        m > 2 ||
        !(std::abs(heading) <= pi + .001 && std::abs(altitude) < 100000. && collective >= 0. &&
          collective <= 1.))
        return false;
    mode = Mode(m);
    for (auto p : {&q.v, &velocity, &omega, &integral, &previous, &filtered})
        if (!(in >> p->x >> p->y >> p->z) || !(length(*p) < 15000.))
            return false;
    if (!(std::abs(q.w * q.w + q.v.Dot(q.v) - 1.) < .00001 && length(velocity) < 65. && length(omega) < 15.))
        return false;
    for (double& s : speed)
        if (!(in >> s) || !(s >= 0. && s <= maxSpeed))
            return false;
    for (double& a : theta)
        if (!(in >> a) || !(std::abs(a) <= pi + .001))
            return false;
    return true;
}
} // namespace tide
