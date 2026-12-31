#include "World.h"
#include "Landscape.h"
#include "PowerWay.h"
#include <cstdio>
#include <istream>
#include <ostream>

namespace tide {
// X2 and CF2 inertias follow the corresponding MuJoCo Menagerie MJCF
// (permuted from +Z up). The 4.86 kg survey platform is a game design.
// clang-format off
const QuadProfile Quad::fleet[Count] = {
    {"Skydio X2", 1.325,13.,1130.,{.02447,.06136,.03665},.000017,.0201,.039,.055,.007,
     .1322713,.188246,.176473,.142619,-.00601,.02533,
     .0591232,.024,-.023,.101,{0.,.0105,-.154},{0.,.157,.063},.026,.048,.32,1.14,
     {.117,.133,.122},{.028,.038,.021},30.,9.2,40./3.6,10.65,6.28},
    {"Crazyflie 2",.027, .0579*9.80665/4.,23882.*pi/30.,
     {2.3951e-5,3.2347e-5,2.3951e-5},1.72e-8,.006,.021,.029,.000015,
     .023135,.032658,.032658,.032658,.012941,.012941,
     .012517,.032658,-.032658,.032658,{0.,.008,-.015},{0.,.017,0.},.006,.010,.069,.299,
     {.0046,.0061,.0046},{.00113,.00148,.00113},7.,5.1,8.25,3.5,2.55,true},
    {"巡检四旋翼",4.86,27.5,638.,{.228,.411,.224},.000258,.034,.071,.102,.052,
     .25013,.3,.3,.3,.103,.103,
     .236,.132,-.184,.184,{0.,-.096,-.189},{0.,.161,.02},.035,.104,.589,1.99,
     {.461,.612,.397},{.091,.121,.087},25.,11.6,15.73,6.84,4.5}
};
// clang-format on
namespace {
// Bitcraze's static bench reports total thrust for all four propellers.
// Use the same monotone curve in the mixer and plant, including low RPM.
constexpr double rpm[] = {0,     4485,  7570,  9374,  10885, 12277, 13522, 14691,
                          15924, 17174, 18179, 19397, 20539, 21692, 22598, 23882};
constexpr double grams[] = {0,    1.6,  4.8,  7.9,  10.9, 13.9, 17.3, 21.,
                            24.4, 28.6, 32.8, 37.3, 41.7, 46.,  51.9, 57.9};
constexpr double g0 = 9.80665;
template <size_t N> double motorCurve(double x, const double (&a)[N], const double (&b)[N]) {
    if (x <= a[0])
        return b[0];
    if (x >= a[N - 1])
        return b[N - 1];
    auto j = std::lower_bound(a + 1, a + N, x) - a;
    return b[j - 1] + (b[j] - b[j - 1]) * ((x - a[j - 1]) / (a[j] - a[j - 1]));
}
} // namespace
double QuadProfile::thrust(double omega) const {
    if (measured)
        return motorCurve(omega * (30. / pi), rpm, grams) * (g0 * .00025);
    return (peak / (maxSpeed * maxSpeed)) * omega * omega;
}
double QuadProfile::motor(double newtons) const {
    if (measured)
        return motorCurve(newtons / (g0 * .00025), grams, rpm) * (pi / 30.);
    return sqrt(newtons / (peak / (maxSpeed * maxSpeed)));
}
namespace {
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
double QuadProfile::dash() const {
    return sprint * (measured ? 1.5 : mass > 2. ? 1.91 : 2.7);
}
void Quad::start(const Pilot& drone) {
    const auto model = type;
    *this = {};
    type = model;
    const auto& craft = spec();
    live = true;
    heading = drone.yaw;
    altitude = drone.pos.y;
    collective = requested = craft.weight / (4. * craft.peak);
    speed.fill(craft.motor(craft.weight * .25));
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
void Game::changeQuad(int delta) {
    if (mode != Mode::Drone || !delta)
        return;
    // A campaign exchange requires a safe landing or hand launch. In
    // free flight the new craft inherits the current pose and velocity.
    const bool parked = quadTouchdown() && quad.stopped && quad.rpm() < 325.;
    const bool launch = !quad.stopped && length(drone.pos - body.pos) < 4.5 && length(quad.velocity) < .52 &&
                        quad.mode == Quad::Height;
    bool flying = freeDrive && !parked && quad.live;
    if (!parked && !launch && !flying) {
        say("靠近角色悬停或落地停桨后换机");
        return;
    }
    const auto next = Quad::Platform((int(quad.type) + Quad::Count + (delta > 0 ? 1 : -1)) % Quad::Count);
    V pos = parked || flying ? drone.pos : body.pos + V(0., 3., 0.);
    const auto& a = Quad::fleet[next];
    if (parked)
        pos.y = floorAt(pos) + a.skids;
    const auto old = quad.type;
    quad.type = next;
    if (!clearSurface(pos, drone.pos, Mode::Drone) || pos.y < waterAt(pos) + a.skids - .001) {
        quad.type = old;
        say("起飞点空间不足");
        return;
    }
    if (flying) {
        // Validate the new rotor footprint before committing a larger
        // airframe. A stationary exchange on a roof still uses the skids.
        for (int j = 0; j < 4; ++j) {
            V hub = pos + quad.q.turn(a.hub(j));
            V leg = pos + quad.q.turn(a.leg(j));
            if (hub.y < std::max(floorAt(hub), waterAt(hub)) + .01 ||
                leg.y < std::max(floorAt(leg), waterAt(leg)) - .002 || !clearSurface(hub, pos, Mode::Drone)) {
                quad.type = old;
                say("换机空间不足    请拉开距离");
                return;
            }
        }
        auto& previous = Quad::fleet[old];
        // Preserve thrust per unit weight, including differential thrust.
        // Raw shaft speed differs by more than 2x between these motors.
        double ratio = a.weight / previous.weight;
        for (double& rpm : quad.speed)
            rpm = a.motor(std::min(a.peak, previous.thrust(rpm) * ratio));
        ratio *= previous.peak / a.peak;
        quad.collective = saturate(quad.collective * ratio);
        quad.requested = saturate(quad.requested * ratio);
        quad.previous = quad.omega;
        quad.integral = quad.filtered = {};
        quad.boost = {};
        say(a.name);
        return;
    }
    drone.pos = pos;
    quad.start(drone);
    if (parked) {
        quad.stopped = true;
        quad.requested = quad.collective = 0.;
        quad.speed.fill(0.);
    }
    char label[130];
    std::snprintf(label, sizeof(label), "%s    %.0f g    /    %.1f min    %s", a.name, a.mass * 1000.,
                  a.minutes, parked ? "G 启动" : "定高");
    say(label);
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
    return h > waterAt(drone.pos) && drone.pos.y - h < quad.spec().skids + .032 &&
           drone.pos.y - h > quad.spec().skids - .012;
}
bool Game::chargingQuad() const {
    if (site() || !quad.stopped || quad.rpm() > 320.)
        return false;
    V centre;
    return roofCharger(drone.pos, centre) >= 0 && flat(drone.pos, centre) <= .862 &&
           std::abs(drone.pos.y - centre.y - quad.spec().skids) < .042 && quadTouchdown();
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
void Quad::servo(const Control& in, const Pilot& drone, double dt, double now, double power, double clearance,
                 const RideSetup& tune) {
    if (stopped) {
        collective = 0.;
        plant({}, dt, now);
        return;
    }
    const auto& craft = spec();
    V stick = clip({in.move, 0., in.strafe}, 1.);
    V target;
    if (mode == Rates) {
        const double rate = (in.sprint ? 6.2 : 3.43) * tune.rates();
        target = {-stick.x * rate, limit(-3.1 * (in.turn + in.roll) - wrap(heading - drone.yaw) * 6., 3.45),
                  -stick.z * rate};
    } else {
        double lean = in.direct ? (in.sprint ? (craft.measured ? .89 : 1.064) : .641) : in.sprint ? .689 : .383;
        lean = std::min(lean * tune.lean(), 1.19);
        V slope = stick * (-lean);
        if (mode == Height) {
            // X2 targets its published 40 km/h maximum, while heavier
            // and lighter frames have separate drag feed-forward. Motors
            // tilt the craft and brake it. Angle and Rates bypass this loop.
            V targetVelocity = stick * tune.horizontal() *
                               (in.direct   ? (in.sprint ? craft.dash() : craft.sprint)
                                : in.sprint ? craft.sprint
                                            : craft.cruise);
            V current = {velocity.Dot(forward(heading)), 0., velocity.Dot(right(heading))};
            auto feed = [&](double v, double k, double c) {
                return v * (k + c * std::abs(v)) * .918 / craft.weight;
            };
            V trim = {feed(targetVelocity.x, craft.linear.z, craft.quadratic.z), 0.,
                      feed(targetVelocity.z, craft.linear.x, craft.quadratic.x)};
            slope = clip((current - targetVelocity) * (in.direct ? .143 : .105) - trim,
                         (length(stick) < .015) ? (in.direct ? .618 : .462) : lean);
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
    double maximum = 4. * craft.thrust(craft.maxSpeed * supply);
    if (mode == Height) {
        double vz = in.lift * tune.vertical() * (in.lift > 0. ? craft.climb : craft.descend) *
                    (in.direct ? (in.sprint ? 1.85 : 1.29) : 1.);
        // The local altimeter can soften a commanded descent. It never
        // selects a target, steers laterally, or retards the other modes.
        if (vz < 0. && clearance < 12.)
            vz = std::max(vz, -.36 - .648 * std::max(0., clearance));
        if (std::abs(vz) > .001)
            altitude = drone.pos.y;
        else
            vz = limit((altitude - drone.pos.y) * 1.7, 5.1);
        double az = std::clamp((vz - velocity.y) * 3.21, -7.32, 15.9);
        // Reject the mean ground-effect thrust, leaving the moments of
        // the four unequal rotor cushions to the attitude controller.
        // Reduce thrust on a settled skid until the pilot requests climb.
        if (clearance < std::min(.012, craft.skids * .21) && in.lift <= 0. && std::abs(velocity.y) < .69 &&
            length(stick) < .035 && top().y > .977 && altitude <= drone.pos.y + .05)
            az = std::min(az, -2.48);
        double cushion = 1. + .25 * (boost[0] + boost[1] + boost[2] + boost[3]);
        double force = craft.mass * (g0 + az + .013 * velocity.y * std::abs(velocity.y)) / cushion;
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
    V tau = craft.momentum(demand) + omega.Cross(craft.momentum(omega));
    std::array<double, 4> effort{};
    double low = 0., high = 0.;
    // Account for the actual rectangular arms. Scale roll and pitch
    // together; allow yaw only the remaining counter-torque.
    for (int i = 0; i < 4; ++i) {
        int sx = i >= 2 ? 1 : -1, sz = (i & 1) ? 1 : -1;
        double f = .25 * (sx * tau.z / craft.gx - sz * tau.x / craft.gz);
        low = std::min(low, f);
        high = std::max(high, f);
        effort[i] = f;
    }
    const double cap = maximum * .25;
    double scale = cap / std::max(cap, high - low);
    double base = std::clamp(collective * cap, -low * scale, std::max(-low * scale, cap - high * scale));
    double yaw =
        limit(tau.y / (4. * craft.yawArm),
              std::max(0., std::min(base + low * scale, cap - base - high * scale)) * craft.gx / craft.front);
    for (int i = 0; i < 4; ++i) {
        int sign = (i == 0 || i == 3) ? 1 : -1;
        // Cross-weight yaw authority so the wider fore pair does not
        // induce an unintended roll moment during a pirouette.
        double thrust = base + effort[i] * scale + sign * yaw * ((i & 1) ? craft.front : craft.rear) / craft.gx;
        effort[i] = craft.motor(std::clamp(thrust, 0., cap));
    }
    plant(effort, dt, now);
}
void Quad::plant(const std::array<double, 4>& desired, double dt, double now) {
    const auto& craft = spec();
    V torque;
    double thrust = 0., rotorMomentum = 0., reaction = 0.;
    drawn = 0.;
    for (int i = 0; i < 4; i++) {
        int sx = i >= 2 ? 1 : -1, sz = (i & 1) ? 1 : -1;
        double command = std::clamp(desired[i], 0., craft.maxSpeed);
        double before = speed[i];
        speed[i] +=
            (command - speed[i]) * (1. - exp(-dt / (command > speed[i] ? craft.spoolUp : craft.spoolDown)));
        theta[i] = wrap(theta[i] - dt * sx * sz * speed[i]);
        double f = craft.thrust(speed[i]) * (1. + boost[i]);
        rotorMomentum -= sx * sz * craft.rotorInertia * (before + speed[i]) * .5;
        reaction += sx * sz * craft.rotorInertia * (speed[i] - before) / dt;
        thrust += f;
        torque += V(-sz * craft.gz, sx * sz * craft.yawArm, craft.hub(i).x) * f;
        drawn += speed[i] * speed[i] * speed[i];
    }
    double hover = craft.motor(craft.weight * .25);
    drawn = .115 + .885 * drawn / (4. * hover * hover * hover);
    requested = thrust / craft.weight;
    torque -= omega * craft.damping;
    // Spinning propellers carry momentum opposite to their air-drag yaw.
    torque.y += reaction;
    V net = torque - omega.Cross(craft.momentum(omega) + V(0., rotorMomentum, 0.));
    V next = clip(omega + craft.inverse(net) * dt, 14.);
    q = q * Quaternion::axis((next + omega) * (.5 * dt));
    q.normalize();
    omega = next;
    V wind{.37 * sin(now * .679) + .19 * sin(now * 1.71), .047 * sin(1.13 * now), .23 * sin(.428 * now)};
    V air = q.local(velocity - wind);
    V drag{air.x * (craft.linear.x + craft.quadratic.x * std::abs(air.x)),
           air.y * (craft.linear.y + craft.quadratic.y * std::abs(air.y)),
           air.z * (craft.linear.z + craft.quadratic.z * std::abs(air.z))};
    acceleration = q.turn(V(0., thrust, 0.) - drag) / craft.mass - V(0., g0, 0.);
    velocity = clip(velocity + acceleration * dt, 64.);
}
// Four local rotor discs, no raycasts far above the ground. Near a
// slope the lower rotor has a stronger cushion, giving a real moment.
void Quad::ground(const std::array<double, 4>& clearance) {
    double normal = saturate(top().y);
    const auto& craft = spec();
    double scale = craft.radius / standard().radius;
    for (int i = 0; i < 4; ++i) {
        double h = std::max(.114, clearance[i] / scale);
        double ratio = standard().radius / (4. * h);
        boost[i] = std::min(.158, 1.14 * ratio * ratio) * normal * normal * (1. - smooth((h - .82) / .5));
    }
}
// Resolve an impulse at the actual skid, rotor tip or body contact
// instead of reflecting only the vehicle's centre of mass.
void Quad::touch(V point, V n, double wet) {
    const auto& craft = spec();
    V normal = q.local(n);
    V arm = point.Cross(normal);
    V local = q.local(velocity) + omega.Cross(point);
    double incoming = local.Dot(normal);
    if (incoming >= 0.)
        return;
    impact = std::max(impact, saturate(-incoming / 7.8));
    double restitution = incoming < -1.3 ? .126 * (1. - wet) : 0.;
    double j = -(1. + restitution) * incoming / (1. / craft.mass + arm.Dot(craft.inverse(arm)));
    V impulse = normal * j;
    V slide = local - normal * incoming;
    double speed = length(slide);
    if (speed > .0001) {
        V tangent = slide / speed;
        V p = point.Cross(tangent);
        double jt = speed / (1. / craft.mass + p.Dot(craft.inverse(p)));
        impulse -= tangent * std::min(jt, j * (.62 - .37 * wet));
    }
    velocity = clip(velocity + q.turn(impulse) * (1. / craft.mass), 64.);
    omega = clip(omega + craft.inverse(point.Cross(impulse)), 14.);
}
namespace {
// Project the highest rotating contact points onto an overhead deck.
// The normal impulse uses the same body inertia and lever arms as a
// landing. Resolve the individual corners only after a broad-phase hit.
void upperContact(Quad& d, V& p, V previous) {
    const auto& spec = d.spec();
    const double reach = spec.clearance + .104;
    V origin{p.x, previous.y, p.z};
    if (cityCeiling(origin, reach) > p.y + reach + .05)
        return;
    const V normal{0., -1., 0.}, up = d.q.local(-normal);
    V rim{up.x, 0., up.z};
    if (length(rim) > .00001)
        rim = unit(rim) * spec.radius;
    double depth = 0.;
    auto test = [&](V local, double shell = 0.) {
        V off = d.q.turn(local);
        double roof = cityCeiling({p.x + off.x, previous.y, p.z + off.z}, shell);
        double intrusion = p.y + off.y + shell - roof;
        if (intrusion < -.00024)
            return;
        depth = std::max(depth, intrusion);
        d.touch(local + up * shell, normal, 0.);
    };
    for (int i = 0; i < 4; ++i) {
        test(spec.hub(i) + rim, .009 * spec.radius / Quad::standard().radius);
        test(spec.leg(i));
    }
    test(spec.camera, spec.lens);
    test(spec.crown, .003 * spec.radius / Quad::standard().radius);
    test({}, spec.bodyRadius);
    if (depth > .0) {
        p.y -= depth;
        d.altitude = std::min(d.altitude, p.y);
    }
}
} // namespace
void Game::flyQuad(const Control& in, double dt) {
    auto& d = quad;
    const auto& craft = d.spec();
    const auto tune = freeDrive && in.direct ? setups[MotorSkin::Count + int(d.type)] : RideSetup{};
    const double spanScale = craft.radius / Quad::standard().radius;
    if (!d.live)
        d.start(drone);
    d.impact = std::max(0., d.impact - 2. * dt);
    double yaw = std::clamp(in.turn + in.roll, -1., 1.);
    if (d.mode != Quad::Rates)
        d.heading = wrap(d.heading + yaw *
                                         (in.direct   ? (in.sprint ? 3.24 : 2.55)
                                          : in.sprint ? 2.92
                                                      : 1.83) *
                                         dt);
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
                V center = initial + d.q.turn(craft.hub(j));
                bed[j] = std::max(floorAt(center), wave > surface - 1. ? waterAt(center) : wave);
                // A vertical cliff next to the vehicle cannot be used
                // as a spring launching it onto a roof.
                bed[j] = std::min(bed[j], std::max(surface, wave) + .39 * spanScale);
                clearance[j] = center.y - bed[j];
            }
            d.ground(clearance);
        } else
            d.boost = {};
        d.servo(in, drone, h, proper - dt + (k + 1) * h, droneCharge,
                surface >= wave ? range - craft.skids : 1.e6, tune);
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
        if (!site()) {
            upperContact(d, drone.pos, initial);
            if (range > 3.6 && range < 14.7) {
                double width = craft.clearance;
                double height = std::max(craft.skids, craft.crown.y) + .025 * spanScale;
                // Rotation exposes more of the propeller discs to a line.
                height += width * std::sqrt(std::max(0., 1. - d.top().y * d.top().y));
                WireHit impact = strikeWire(initial, drone.pos, width, height);
                if (impact.depth > 0.) {
                    auto n = impact.normal;
                    drone.pos += n * (impact.depth + .0002);
                    V arm{-n.x * width * width, -n.y * height * height, -n.z * width * width};
                    arm = arm / std::sqrt(-arm.Dot(n));
                    d.touch(d.q.local(arm), n, 0.);
                    if (n.y > .48)
                        d.altitude = std::max(d.altitude, drone.pos.y);
                    if (n.y < -.48)
                        d.altitude = std::min(d.altitude, drone.pos.y);
                }
            }
        }
        double floor = floorAt(drone.pos), plane = std::max(floor, waterAt(drone.pos));
        if (near || drone.pos.y < plane + .76) {
            const double wet = plane > floor ? 1. : 0.;
            auto q = d.q;
            V up = q.local({0., 1., 0.});
            // Lowest point on the rotor rim in the current orientation.
            V rim = V(up.x, 0., up.z);
            if (length(rim) > .001)
                rim = unit(rim) * (-craft.radius);
            V normal{0., 1., 0.};
            if (near) {
                V moment{(bed[0] + bed[1] - bed[2] - bed[3]) / (4. * craft.gx), 0.,
                         (bed[0] + bed[2] - bed[1] - bed[3]) / (4. * craft.gz)};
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
                V leg = craft.leg(j);
                double a = near ? bed[j] : plane;
                project(leg, plane + limit((a - plane) * .47, .12 * spanScale));
                project(craft.hub(j) + rim, a + .009 * spanScale);
            }
            project(craft.camera, plane + craft.lens);
            project(craft.crown, plane + .003 * spanScale);
            project(-up * craft.bodyRadius, plane);
            if (penetration > 0.) {
                drone.pos.y += penetration;
                double friction = exp(-h * (wet ? 9. : 1.43));
                d.velocity.x *= friction;
                d.velocity.z *= friction;
                if (wet)
                    d.velocity.y *= friction;
                d.altitude = std::max(plane + quad.spec().skids + .001, d.altitude);
            }
        }
        V line = d.nose();
        if (std::abs(line.y) < .99999)
            drone.yaw = azimuth(line);
        if (d.mode == Quad::Rates)
            d.heading = drone.yaw;
        // Hover time depends on the pack. Draw scales with individual shaft speeds cubed.
        const double percentPerSecond = 100. / (craft.minutes * 60.);
        if (!freeDrive)
            droneCharge = std::max(0., droneCharge - h * percentPerSecond * d.drawn);
    }
    if (site() <= 1 && d.top().y > .41) {
        V pos = drone.pos;
        double level = waterAt(pos);
        double gap = pos.y - level;
        if (gap < 3.7 * spanScale && level > floorAt(pos)) {
            // At low height each rotor has its own footprint. At distance
            // the jets merge. Use the same local wave solver as swimming.
            auto wake = [&](V source, double strength, double radius) {
                V direction = d.top();
                V jet = source - direction * (std::max(0., source.y - level) / direction.y);
                if (floorAt(jet) >= level)
                    return;
                double intensity = strength * sqrt(craft.mass / Quad::standard().mass) *
                                   smooth((3.7 - gap / spanScale) / 2.65) * direction.y;
                V wind = d.velocity * .135 - direction * (2.71 + .31 * sin(proper * 27.));
                water.add(pos, jet, radius, std::min(1.48, intensity), wind, WaterFrame::Downwash);
            };
            double near = 1. - smooth((gap / spanScale - .47) / .82);
            if (near > .01)
                for (int j = 0; j < 4; ++j)
                    wake(pos + d.q.turn(craft.hub(j)),
                         near * .69 * craft.thrust(d.speed[j]) * 4. / craft.weight,
                         .24 * spanScale + gap * .105);
            if (near < .99)
                wake(pos, (1. - near) * d.requested, .36 * spanScale + .172 * gap);
        }
    }
    d.frame(in.subject, drone, dt);
    if (chargingQuad())
        droneCharge = std::min(100., droneCharge + dt * 7.2);
    if (!droneCharge && mode == Mode::Drone)
        command(Command::Drone);
}
void Quad::save(std::ostream& out) const {
    out << "ROTOR " << int(type) << ' ' << live << ' ' << int(mode) << ' ' << heading << ' ' << altitude << ' '
        << collective << ' ' << q.w;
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
    if (!(in >> tag))
        return false;
    int hardware = 0;
    if (tag == "ROTOR") {
        if (!(in >> hardware) || hardware < 0 || hardware >= Count)
            return false;
    } else if (tag != "QUAD")
        return false;
    type = Platform(hardware);
    if (!(in >> live >> m >> heading >> altitude >> collective >> q.w) || m < 0 || m > 2 ||
        !(std::abs(heading) <= pi + .001 && std::abs(altitude) < 100000. && collective >= 0. &&
          collective <= 1.))
        return false;
    blend = 0.;
    mode = Mode(m);
    for (auto p : {&q.v, &velocity, &omega, &integral, &previous, &filtered})
        if (!(in >> p->x >> p->y >> p->z) || !(length(*p) < 15000.))
            return false;
    if (!(std::abs(q.w * q.w + q.v.Dot(q.v) - 1.) < .00001 && length(velocity) < 65. && length(omega) < 15.))
        return false;
    for (double& s : speed)
        if (!(in >> s) || !(s >= 0. && s <= spec().maxSpeed))
            return false;
    for (double& a : theta)
        if (!(in >> a) || !(std::abs(a) <= pi + .001))
            return false;
    return true;
}
} // namespace tide
