#include "World.h"

namespace tide {
namespace {
constexpr double turn = 5. * pi;
constexpr double half = 164. + 84. + turn * 2;
constexpr double loop = 2 * half;
double arc(double s) {
    return s - loop * floor(s / loop);
}
Pilot roadAt(double distance) {
    double t = arc(distance);
    bool reverse = t >= half;
    if (reverse)
        t -= half;
    Pilot p;
    if (t < 164.)
        p = {{12, 0, 72. - t}, 0, 0};
    else if (t < 164. + turn) {
        double a = (t - 164.) * .1;
        p = {{22. - 10. * cos(a), 0, -92. - 10. * sin(a)}, a, 0};
    } else if (t < 248. + turn)
        p = {{22. + t - 164. - turn, 0, -102}, pi * .5, 0};
    else {
        double a = (t - 248. - turn) * .1;
        p = {{106. + 10. * sin(a), 0, -92. - 10. * cos(a)}, pi * .5 + a, 0};
    }
    if (reverse) {
        p.pos.x = 128 - p.pos.x;
        p.pos.z = -20 - p.pos.z;
        p.yaw = wrap(p.yaw + pi);
    }
    return p;
}
} // namespace
Traffic::Traffic() {
    for (int i = 0; i < count; i++)
        cars[i] = {loop * i / count, 10};
}
Pilot Traffic::pose(int i) const {
    return roadAt(cars[i].arcLength + cars[i].speed * accumulator);
}
void Traffic::update(double dt, V walker, V remote) {
    // A closed lane with finite turn radii. The controller runs at 10 Hz,
    // while rendering interpolates travelled arc length on the analytic path.
    accumulator += dt;
    if (accumulator < .1)
        return;
    accumulator -= .1;
    std::array<Vehicle, count> next{};
    for (int i = 0; i < count; i++) {
        Vehicle car = cars[i];
        double s = arc(car.arcLength + car.speed * .1);
        auto other = cars[(i + 1) % count];
        double free = arc(other.arcLength + other.speed * .1 - s) - 5.5;
        auto p = roadAt(s);
        if (flat(p.pos, walker) < 20 || flat(p.pos, remote) < 20) {
            for (int j = 0; j < 18; j++) {
                V a = roadAt(s + j).pos;
                if (flat(a, walker) < 1.6 || flat(a, remote) < 2.3) {
                    free = std::min(free, j - 2.9);
                    break;
                }
            }
        }
        double desired = std::min(10., std::max(0., free * .93));
        double speed = std::clamp(desired, car.speed - .95, car.speed + .35);
        next[i] = {s, std::max(0., std::min(speed, free * 10.))};
    }
    cars = next;
}
} // namespace tide
