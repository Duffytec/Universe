#include "World.h"
#include <istream>
#include <ostream>

namespace tide {
RailLine RailLine::at(double seconds) {
    // Quintic rest-to-rest motion. Speed and acceleration go to zero at
    // the stops, so the car never snaps into reverse or leaves the bridge.
    constexpr double hold = 6., travel = 24., west = -165., span = 136.;
    double t = fmod(seconds, 2. * (hold + travel));
    if (t < 0.)
        t += 2. * (hold + travel);
    const bool east = t < hold + travel;
    if (!east)
        t -= hold + travel;
    const double u = saturate((t - hold) / travel), v = 1. - u;
    double x = span * u * u * u * (10. + u * (-15. + 6. * u));
    double dx = (span / travel) * 30. * u * u * v * v;
    return {east ? west + x : west + span - x, east ? dx : -dx};
}
namespace {
// The lane follows the outer edge of the 8 m centre-line bends.
// Track distance is monotonically increasing, modulo a complete lap.
constexpr double radius = 10.46, turn = .5 * pi * radius;
constexpr double half = 164. + 84. + turn * 2., loop = 2. * half;
double arc(double s) {
    return s - loop * floor(s / loop);
}
double corner(double s) {
    double t = arc(s);
    if (t >= half)
        t -= half;
    if (t < 164.)
        return 164. - t;
    if (t < 164. + turn || t >= 248. + turn)
        return 0.;
    return 248. + turn - t;
}
Pilot roadAt(double distance) {
    double t = arc(distance);
    bool reverse = t >= half;
    if (reverse)
        t -= half;
    Pilot p;
    if (t < 164.)
        p = {{22. - radius, 0., 72. - t}, 0., 0.};
    else if (t < 164. + turn) {
        double a = (t - 164.) / radius;
        p = {{22. - radius * cos(a), 0., -92. - radius * sin(a)}, a, 0.};
    } else if (t < 248. + turn)
        p = {{22. + t - 164. - turn, 0., -92. - radius}, pi * .5, 0.};
    else {
        double a = (t - 248. - turn) / radius;
        p = {{106. + radius * sin(a), 0., -92. - radius * cos(a)}, pi * .5 + a, 0.};
    }
    if (reverse) {
        p.pos.x = 128 - p.pos.x;
        p.pos.z = -20 - p.pos.z;
        p.yaw = wrap(p.yaw + pi);
    }
    return p;
}
int tileX(double x) {
    return int(floor((x + 12.) / 12.));
}
int tileZ(double z) {
    return int(floor((z + 132.) / 12.));
}
double shift(const Traffic::Vehicle& car, double dt) {
    if (car.accel < 0. && car.speed + car.accel * dt < 0.)
        dt = -car.speed / car.accel;
    return dt * (car.speed + .5 * dt * car.accel);
}
} // namespace
Traffic::Traffic() {
    for (int i = 0; i < count; ++i) {
        double s = loop * i / count;
        cars[i] = {s, std::min(9.76, sqrt(29. + corner(s) * 3.52)), 0.};
    }
    refresh();
}
double Traffic::travel(int i) const {
    return arc(cars[i].arcLength + shift(cars[i], accumulator));
}
double Traffic::speed(int i) const {
    return std::max(0., cars[i].speed + cars[i].accel * accumulator);
}
bool Traffic::braking(int i) const {
    return cars[i].accel < -.69 || speed(i) < .61;
}
double Traffic::steer(int i) const {
    auto s = travel(i);
    return atan(2.79 * wrap(roadAt(s + 1.56).yaw - roadAt(s - 1.56).yaw) / 3.12);
}
Pilot Traffic::pose(int i) const {
    return roadAt(travel(i));
}
void Traffic::refresh() {
    static_assert(count < 32);
    field.fill(0);
    for (int k = 0; k < count; k++) {
        V p = roadAt(cars[k].arcLength).pos;
        // One tick of travel plus the bounding circles of both vehicles.
        for (int j = tileZ(p.z - 7.6); j <= tileZ(p.z + 7.6); j++)
            for (int i = tileX(p.x - 7.6); i <= tileX(p.x + 7.6); i++)
                field[j * columns + i] |= 1u << k;
    }
}
void Traffic::update(double dt, V walker, V remote, V remoteVel, double yaw, V walkerVel) {
    // Smooth constant-acceleration interpolation between controller ticks.
    // Longitudinal control uses relative speed and a dynamic bumper gap (IDM).
    accumulator += dt;
    while (accumulator >= period - 1.e-12) {
        accumulator = std::max(0., accumulator - period);
        for (auto& car : cars) {
            car.arcLength = arc(car.arcLength + shift(car, period));
            car.speed = std::max(0., car.speed + car.accel * period);
        }
        auto next = cars;
        for (int i = 0; i < count; i++) {
            auto& car = cars[i];
            auto& lead = cars[(i + 1) % count];
            double s = car.arcLength, v = car.speed, front = lead.speed;
            double gap = arc(lead.arcLength - s) - 5.04;
            auto here = roadAt(s);
            auto detect = [&](V point, V velocity, double width, double length, double heading) {
                V delta = point - here.pos;
                if (point.y > 2.32 || point.y < -2. || delta.Dot(delta) > 42. * 42. || gap < 0.)
                    return;
                for (double d = 0.; d < std::min(36., gap + 6.); d += 2.) {
                    auto at = roadAt(s + d);
                    V f = forward(at.yaw), r = right(at.yaw);
                    double a = std::abs(sin(heading - at.yaw)), b = std::abs(cos(heading - at.yaw));
                    V predicted = point - at.pos;
                    double longitudinal = predicted.Dot(f);
                    double time = std::clamp((longitudinal + d - 2.) / std::max(3., v), 0., .87);
                    if (fabs(longitudinal) > 1.32 ||
                        fabs(predicted.Dot(r) + time * velocity.Dot(r)) > 1.212 + width * b + length * a)
                        continue;
                    double travel = d + longitudinal;
                    if (travel < -.63)
                        return;
                    double free = travel - 2.54 - length * b - width * a;
                    if (free < gap) {
                        gap = free;
                        front = std::max(0., velocity.Dot(f));
                    }
                    break;
                }
            };
            detect(walker, walkerVel, .32, .32, 0.);
            detect(remote, remoteVel, 1.033, 2.309, yaw);
            constexpr double maxAccel = 2.29, comfortable = 2.88;
            double cap = std::min(11.42, sqrt(27.6 + corner(s) * 3.84));
            double approach = std::max(0., v * 1.036 + v * (v - front) / (2. * sqrt(maxAccel * comfortable)));
            double goal = 1.54 + approach;
            double freeDrive = v / cap;
            double braking = std::min(10., goal / std::max(.1, gap));
            double a = maxAccel * (1. - freeDrive * freeDrive * freeDrive * freeDrive - braking * braking);
            bool emergency = gap < 1.33 + std::max(.0, (v * v - front * front) / 11.2);
            a = std::clamp(a, car.accel - (emergency ? 2.17 : .54), car.accel + .466);
            a = std::clamp(a, -9.12, maxAccel);
            if (gap < .26 + v * period) {
                // Last resort for a pedestrian or printed vehicle entering
                // between two ticks. Do not invert the order on the ring.
                next[i].speed = std::clamp((gap - .06) / period, 0., v);
                a = std::min(0., a);
            }
            next[i].accel = std::max(a, -next[i].speed / period);
        }
        cars = next;
        refresh();
    }
}
double Traffic::contact(V& p, double yaw, double width, double depth, double height, double mass, V& velocity,
                        double* spin) {
    if (p.y > 2.43 || p.y + height < 0.)
        return 0.;
    int i = tileX(p.x), j = tileZ(p.z);
    if (i < 0 || j < 0 || i >= columns || j >= rows)
        return 0.;
    uint32_t mask = field[j * columns + i];
    if (!mask)
        return 0.;
    V f = forward(yaw), r = right(yaw);
    double peak = 0.;
    for (int k = 0; mask; ++k, mask >>= 1) {
        if (!(mask & 1u))
            continue;
        Pilot other = pose(k);
        V d = p - other.pos;
        d.y = 0.;
        if (d.Dot(d) > 34. || p.y > (k % 4 == 2 ? 2.327 : 1.889))
            continue;
        V g = forward(other.yaw), s = right(other.yaw);
        double penetration = 1.e12;
        V axis;
        for (auto a : {g, s, f, r}) {
            double projection = a.Dot(d);
            double overlap = width * fabs(r.Dot(a)) + depth * fabs(f.Dot(a)) + 1.028 * fabs(s.Dot(a)) +
                             2.366 * fabs(g.Dot(a)) - fabs(projection);
            if (overlap <= 0.) {
                penetration = 0.;
                break;
            }
            if (overlap < penetration) {
                penetration = overlap;
                axis = projection < 0. ? -a : a;
            }
        }
        if (penetration <= 0.)
            continue;
        // Traffic keeps its path constraint. Project both momenta on the
        // active separating axis; friction and spin remain with the player.
        p += axis * (penetration + .001);
        double v = speed(k);
        double closing = v * g.Dot(axis) - velocity.Dot(axis);
        if (closing <= 0.)
            continue;
        peak = std::max(peak, closing);
        double align = g.Dot(axis);
        double impulse = closing * 1.041 / (1. / mass + align * align / 1660.);
        double after = std::clamp(v - align * impulse / 1660., 0., 13.72);
        double room = arc(travel((k + 1) % count) - travel(k)) - 5.04;
        after = std::min(after, std::max(0., (room - .06) / period));
        double next = after * align - velocity.Dot(axis) + .041 * closing;
        velocity += axis * std::max(0., next);
        if (spin) {
            double arm = std::clamp(d.Dot(f), -depth, depth) * axis.Dot(r) -
                         std::clamp(d.Dot(r), -width, width) * axis.Dot(f);
            *spin = std::clamp(*spin - .157 * arm * next, -1.63, 1.63);
        }
        cars[k] = {arc(travel(k) - after * accumulator), after, 0.};
    }
    return peak;
}
void Traffic::save(std::ostream& f) const {
    f << "TRAFFIC " << accumulator << "\n";
    for (const auto& a : cars)
        f << a.arcLength << " " << a.speed << " " << a.accel << "\n";
}
bool Traffic::load(std::istream& f) {
    std::string tag;
    if (!(f >> tag >> accumulator) || tag != "TRAFFIC" || !(accumulator >= 0. && accumulator < period))
        return false;
    for (auto& a : cars) {
        if (!(f >> a.arcLength >> a.speed >> a.accel) ||
            !(a.arcLength >= 0. && a.arcLength < loop && a.speed >= 0. && a.speed <= 16. && a.accel >= -10. &&
              a.accel <= 3.))
            return false;
    }
    double total = 0.;
    for (int i = 0; i < count; i++) {
        double gap = arc(travel((i + 1) % count) - travel(i));
        if (gap < 4.89)
            return false;
        total += gap;
    }
    if (fabs(total - loop) > .0001)
        return false;
    refresh();
    return true;
}
} // namespace tide
