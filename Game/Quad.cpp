#include "World.h"
#include "Landscape.h"
#include <istream>
#include <ostream>

namespace tide {
namespace {
const V J(.02447, .06136, .03665);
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
bool Game::quadTouchdown() const {
    if (mode != Mode::Drone || !quad.live || quad.top().y < .966 || length(quad.velocity) > .544 ||
        length(quad.omega) > .65)
        return false;
    const double h = floorAt(drone.pos);
    return h > waterAt(drone.pos) && drone.pos.y - h < Quad::skids + .032 &&
           drone.pos.y - h > Quad::skids - .012;
}
bool Game::chargingQuad() const {
    if (site() || !quad.stopped || quad.rpm() > 320.)
        return false;
    V centre;
    return roofCharger(drone.pos, centre) >= 0 && flat(drone.pos, centre) <= .862 && quadTouchdown();
}
void Game::switchMotors() {
    if (mode != Mode::Drone)
        return;
    if (quad.stopped) {
        quad.stopped = false;
        quad.select(Quad::Height, drone);
        say("电机已启动   /   空格起飞");
    } else if (quadTouchdown()) {
        quad.stopped = true;
        quad.collective = 0.;
        say("电机已停    G 启动");
    } else
        say("落地停稳后按 G 停桨");
}
void Quad::servo(const Control& in, const Pilot& drone, double dt, double now, double power) {
    if (stopped) {
        collective = 0.;
        plant({}, dt, now);
        return;
    }
    V stick = clip({in.move, 0., in.strafe}, 1.);
    V target;
    if (mode == Rates) {
        const double rate = in.sprint ? 6.2 : 3.43;
        target = {-stick.x * rate, limit(-3.1 * (in.turn + in.roll) - wrap(heading - drone.yaw) * 6., 3.45),
                  -stick.z * rate};
    } else {
        double lean = in.sprint ? .689 : .383;
        V slope = stick * (-lean);
        if (mode == Height) {
            // Assisted X2 flight targets the published 40 km/h no-wind
            // maximum. Feed-forward counters drag. The motors must still
            // tilt the craft and brake it. Angle and Rates bypass this loop.
            V targetVelocity = stick * (in.sprint ? 40. / 3.6 : 9.2);
            V current = {velocity.Dot(forward(heading)), 0., velocity.Dot(right(heading))};
            auto feed = [](double v, double k, double c) {
                return v * (k + c * std::abs(v)) * .918 / Quad::weight;
            };
            V trim = {feed(targetVelocity.x, .122, .021), 0., feed(targetVelocity.z, .117, .028)};
            slope = clip((current - targetVelocity) * .105 - trim, (length(stick) < .015) ? .462 : lean);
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
    double yaw = limit(tau.y / (4. * yawArm),
                       std::max(0., std::min(base + low * scale, cap - base - high * scale)) * gx / front);
    for (int i = 0; i < 4; ++i) {
        int sign = (i == 0 || i == 3) ? 1 : -1;
        // Cross-weight yaw authority so the wider fore pair does not
        // induce an unintended roll moment during a pirouette.
        double thrust = base + effort[i] * scale + sign * yaw * ((i & 1) ? front : rear) / gx;
        effort[i] = sqrt(std::clamp(thrust, 0., cap) / thrustConstant);
    }
    plant(effort, dt, now);
}
void Quad::plant(const std::array<double, 4>& desired, double dt, double now) {
    V torque;
    double thrust = 0., rotorMomentum = 0., reaction = 0.;
    drawn = 0.;
    for (int i = 0; i < 4; i++) {
        int sx = i >= 2 ? 1 : -1, sz = (i & 1) ? 1 : -1;
        double command = std::clamp(desired[i], 0., maxSpeed);
        double before = speed[i];
        speed[i] += (command - speed[i]) * (1. - exp(-dt / (command > speed[i] ? .039 : .055)));
        theta[i] = wrap(theta[i] - dt * sx * sz * speed[i]);
        double f = thrustConstant * speed[i] * speed[i] * (1. + boost[i]);
        rotorMomentum -= sx * sz * rotorInertia * (before + speed[i]) * .5;
        reaction += sx * sz * rotorInertia * (speed[i] - before) / dt;
        thrust += f;
        torque += V(-sz * gz, sx * sz * yawArm, hub(i).x) * f;
        drawn += speed[i] * speed[i] * speed[i];
    }
    double hover = sqrt(weight / (4. * thrustConstant));
    drawn = .115 + .885 * drawn / (4. * hover * hover * hover);
    requested = thrust / weight;
    torque -= omega * .007;
    // Spinning propellers carry momentum opposite to their air-drag yaw.
    torque.y += reaction;
    V net = torque - omega.Cross(inertia(omega) + V(0., rotorMomentum, 0.));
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
namespace {
V inverseInertia(V v) {
    return V(v.x / J.x, v.y / J.y, v.z / J.z);
}
} // namespace
// Four local rotor discs, no raycasts far above the ground. Near a
// slope the lower rotor has a stronger cushion, giving a real moment.
void Quad::ground(const std::array<double, 4>& clearance) {
    double normal = saturate(top().y);
    for (int i = 0; i < 4; ++i) {
        double h = std::max(.114, clearance[i]);
        double ratio = radius / (4. * h);
        boost[i] = std::min(.158, 1.14 * ratio * ratio) * normal * normal * (1. - smooth((h - .82) / .5));
    }
}
// Resolve an impulse at the actual skid, rotor tip or body contact
// instead of reflecting only the vehicle's centre of mass.
void Quad::touch(V point, V n, double wet) {
    V normal = q.local(n);
    V arm = point.Cross(normal);
    V local = q.local(velocity) + omega.Cross(point);
    double incoming = local.Dot(normal);
    if (incoming >= 0.)
        return;
    impact = std::max(impact, saturate(-incoming / 7.8));
    double restitution = incoming < -1.3 ? .126 * (1. - wet) : 0.;
    double j = -(1. + restitution) * incoming / (1. / mass + arm.Dot(inverseInertia(arm)));
    V impulse = normal * j;
    V slide = local - normal * incoming;
    double speed = length(slide);
    if (speed > .0001) {
        V tangent = slide / speed;
        V p = point.Cross(tangent);
        double jt = speed / (1. / mass + p.Dot(inverseInertia(p)));
        impulse -= tangent * std::min(jt, j * (.62 - .37 * wet));
    }
    velocity = clip(velocity + q.turn(impulse) * (1. / mass), 64.);
    omega = clip(omega + inverseInertia(point.Cross(impulse)), 14.);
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
        double surface = floorAt(initial), wave = waterAt(initial);
        double range = initial.y - std::max(surface, wave);
        const bool near = range < 2.;
        std::array<double, 4> bed{};
        if (near) {
            std::array<double, 4> clearance{};
            for (int j = 0; j < 4; ++j) {
                V center = initial + d.q.turn(Quad::hub(j));
                bed[j] = std::max(floorAt(center), wave > surface - 1. ? waterAt(center) : wave);
                // A vertical cliff next to the vehicle cannot be used
                // as a spring launching it onto a roof.
                bed[j] = std::min(bed[j], std::max(surface, wave) + .39);
                clearance[j] = center.y - bed[j];
            }
            d.ground(clearance);
        } else
            d.boost = {};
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
        double floor = floorAt(drone.pos), plane = std::max(floor, waterAt(drone.pos));
        if (near || drone.pos.y < plane + .76) {
            const double wet = plane > floor ? 1. : 0.;
            auto q = d.q;
            V up = q.local({0., 1., 0.});
            // Lowest point on the rotor rim in the current orientation.
            V rim = V(up.x, 0., up.z);
            if (length(rim) > .001)
                rim = unit(rim) * (-Quad::radius);
            V normal{0., 1., 0.};
            if (near) {
                V moment{(bed[0] + bed[1] - bed[2] - bed[3]) / (4. * Quad::gx), 0.,
                         (bed[0] + bed[2] - bed[1] - bed[3]) / (4. * Quad::gz)};
                V slope = q.turn(moment);
                normal = unit({limit(slope.x, .64), 1., limit(slope.z, .64)});
            }
            double penetration = 0.;
            auto project = [&](V local, double y) {
                double delta = y - drone.pos.y - up.Dot(local);
                if (delta < -.001)
                    return;
                penetration = std::max(penetration, delta);
                d.touch(local, normal, wet);
            };
            for (int j = 0; j < 4; ++j) {
                // Radiused skids, with the real fore and aft dimensions.
                V leg = Quad::leg(j);
                double a = near ? bed[j] : plane;
                project(leg, plane + limit((a - plane) * .47, .12));
                project(Quad::hub(j) + rim, a + .009);
            }
            project(Quad::camera(), plane + .026);
            project({0., .157, .063}, plane + .003);
            project(-up * .048, plane);
            if (penetration > 0.) {
                drone.pos.y += penetration;
                double friction = exp(-h * (wet ? 9. : 1.43));
                d.velocity.x *= friction;
                d.velocity.z *= friction;
                if (wet)
                    d.velocity.y *= friction;
                d.altitude = std::max(plane + Quad::skids + .001, d.altitude);
            }
        }
        V line = d.nose();
        if (std::abs(line.y) < .99999)
            drone.yaw = azimuth(line);
        if (d.mode == Quad::Rates)
            d.heading = drone.yaw;
        // 30 min nominal hover pack, allowing reserve against the quoted
        // 35 min maximum. Draw varies with the sum of individual RPM cubed.
        constexpr double percentPerSecond = 100. / (30. * 60.);
        droneCharge = std::max(0., droneCharge - h * percentPerSecond * d.drawn);
    }
    if (site() <= 1 && d.top().y > .41) {
        V pos = drone.pos;
        double level = waterAt(pos);
        double gap = pos.y - level;
        if (gap < 3.7 && level > floorAt(pos)) {
            // At low height each rotor has its own footprint. At distance
            // the jets merge. Use the same local wave solver as swimming.
            auto wake = [&](V source, double strength, double radius) {
                V direction = d.top();
                V jet = source - direction * (std::max(0., source.y - level) / direction.y);
                if (floorAt(jet) >= level)
                    return;
                double intensity = strength * smooth((3.7 - gap) / 2.65) * direction.y;
                V wind = d.velocity * .135 - direction * (2.71 + .31 * sin(proper * 27.));
                water.add(pos, jet, radius, std::min(1.48, intensity), wind, WaterFrame::Downwash);
            };
            double near = 1. - smooth((gap - .47) / .82);
            if (near > .01)
                for (int j = 0; j < 4; ++j)
                    wake(pos + d.q.turn(Quad::hub(j)),
                         near * .69 * d.speed[j] * d.speed[j] * Quad::thrustConstant * 4. / Quad::weight,
                         .24 + gap * .105);
            if (near < .99)
                wake(pos, (1. - near) * d.requested, .36 + .172 * gap);
        }
    }
    if (chargingQuad())
        droneCharge = std::min(100., droneCharge + dt * 7.2);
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
