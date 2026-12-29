#include "Patrol.h"
#include "Districts.h"
#include "Landscape.h"
namespace tide {
namespace {
struct Bind {
    V hip, knee, ankle, shoulder, elbow;
    double ground;
};
const Bind bind[2] = {
#include "RobotJoints.inc"
};
constexpr double stride = .943;
constexpr double pivotTime = .927;
double frac(double v) {
    return v - floor(v);
}
double planar(V d) {
    return sqrt(d.y * d.y + d.z * d.z);
}
} // namespace
PatrolBody servicePose(double travel, double activity) {
    const double active = saturate(activity);
    const double cycle = frac(travel / stride);
    const double sway = cos(cycle * 2. * pi);
    PatrolBody out{};
    out.centre = {0., -bind[0].ground - (.024 + .048 * sway * sway) * active, 0.};
    for (int s = 0; s < 2; ++s) {
        auto& b = bind[s];
        auto& group = out.sides[s];
        double t = frac(cycle + .5 * s);
        // The foot advances one full stride during swing. During the other
        // half-cycle its speed in local Z cancels the pelvis' forward speed.
        double swing = saturate(2. * t - 1.);
        double z = stride * (t - .25 - smooth(swing)) * active;
        double lift = sin(pi * swing);
        double h = lift * lift * active;
        auto& thigh = group.thigh;
        auto& shin = group.shin;
        auto& foot = group.foot;
        thigh.pivot = b.hip + out.centre;
        V aim = b.ankle + V(0., .079 * h - b.ground, z);
        V upper = b.knee - b.hip, lower = b.ankle - b.knee;
        V reach = aim - thigh.pivot;
        double a = planar(upper), c = planar(lower), d = std::min(planar(reach), a + c);
        double direction = atan2(-reach.z, -reach.y);
        double knee = acos(std::clamp((d * d - a * a - c * c) / (2. * a * c), -1., 1.));
        double angle = direction + atan2(c * sin(knee), a + c * cos(knee));
        thigh.pitch = angle - atan2(-upper.z, -upper.y);
        shin.pivot = thigh.pivot + thigh.turn(upper);
        shin.pitch = angle - knee - atan2(-lower.z, -lower.y);
        foot.pivot = shin.pivot + shin.turn(lower);
        foot.pitch = h * (.143 - .281 * swing);
        group.arm = {b.shoulder + out.centre, z * 1.41};
        group.hand = {group.arm.pivot + group.arm.turn(b.elbow - b.shoulder),
                      group.arm.pitch + .184 + .327 * std::max(0., group.arm.pitch)};
    }
    return out;
}
void Patrol::populate(double epoch, V eye, V person, V car) {
    auto prior = units;
    int size = count;
    count = 0;
    centre = eye;
    auto add = [&](V a, V b, uint32_t id) {
        V line = b - a;
        double span = length(line);
        if (span < 8.)
            return;
        V axis = line / span;
        auto separation = [&](V p) {
            return (a + axis * std::clamp((p - a).Dot(axis), 0., span) - p).GetSquaredLength();
        };
        double d = separation(eye);
        if (d > 169. * 169.)
            return;
        int handle = count;
        if (count >= capacity) {
            double max = d;
            for (int i = 0; i < count; i++) {
                double gap = (units[i].position() - eye).GetSquaredLength();
                if (gap > max) {
                    max = gap;
                    handle = i;
                }
            }
            if (handle == count)
                return;
        }
        Unit next{};
        bool resumed = false;
        for (int i = 0; i < size; ++i)
            if (prior[i].origin == a) {
                resumed = true;
                next = prior[i];
                break;
            }
        if (!resumed) {
            Random rng{id ^ 0x8cd92631u};
            next.origin = a;
            next.direction = axis;
            next.length = span;
            next.limit = rng.range(.844, 1.269);
            double arc = std::fmod(epoch * next.limit + rng.range(0., 2. * span), 2. * span);
            next.sign = arc > span ? -1 : 1;
            next.along = arc > span ? 2. * span - arc : arc;
            next.stride = arc;
            next.pace = next.limit;
            if (flat(next.position(), person) < 1.82 || flat(next.position(), car) < 3.9)
                next.along = std::fmod(next.along + .5 * span, span);
        }
        units[handle] = next;
        if (count < capacity)
            ++count;
    };
    // Keep the porter clear of the robot training grid, launch pad, EV
    // stalls and the player's original straight approach to the recycler.
    if (flat(eye, {}) < 309.) {
        add({1.91, .038, -5.55}, {1.91, .038, 35.42}, 2093);
        add({4.42, .038, -4.67}, {4.42, .038, 30.92}, 2161);
        add({1.17, .038, 38.1}, {1.17, .038, 69.4}, 3151);
        add({3.36, .038, -64.6}, {3.36, .038, -36.9}, 9113);
        add({4.63, .038, 36.51}, {4.63, .038, 68.87}, 7761);
        return;
    }
    for (const auto& town : nearbyTowns(eye, 204.)) {
        V q = town.local(eye);
        if (std::abs(q.y) > 138.)
            continue;
        for (int j = town.zBlock(q.z - 187.); j <= town.zBlock(q.z + 187.); ++j)
            for (int i = town.xBlock(q.x - 187.); i <= town.xBlock(q.x + 187.); ++i) {
                if (!town.occupied(i, j))
                    continue;
                auto plan = blockPlan(town, i, j);
                if (!plan.count)
                    continue;
                uint32_t key = plan.lots[0].id;
                if (key % 7u < 2u)
                    continue;
                bool east = (key & 8u) != 0;
                int line = i + int(east);
                double walk = (line == 0 ? town.mainWidth(j) : 3.58) + 2.296;
                double x = town.xStreet(line) + (east ? -walk : walk);
                V a = town.point(x, town.zStreet(j) + 9.88) + V(0., .054, 0.);
                V b = town.point(x, town.zStreet(j + 1) - 9.88) + V(0., .054, 0.);
                // Reject fixtures (notably bicycle stands on the main boulevard).
                auto f = furnish(town, i, j, plan);
                bool blocked = false;
                for (int n = 0; n < f.count; ++n) {
                    V p = f.item[n].pos - a, sz = f.item[n].dimensions();
                    if (std::abs(p.Dot(town.u)) < .394 + .5 * sz.x && p.Dot(town.v) > -.39 - .5 * sz.z &&
                        p.Dot(town.v) < length(b - a) + .39 + .5 * sz.z) {
                        blocked = true;
                        break;
                    }
                }
                if (!blocked)
                    add(a, b, key);
            }
    }
}
void Patrol::update(double dt, double epoch, V eye, V person, V car) {
    if ((eye - centre).GetSquaredLength() > 47. * 47.)
        populate(epoch, eye, person, car);
    for (int i = 0; i < count; ++i) {
        auto& a = units[i];
        if (a.turn > 0.) {
            a.turn = std::max(0., a.turn - dt / pivotTime);
            continue;
        }
        V p = a.position();
        auto ahead = [&](V q, double span, double radius) {
            V d = q - p;
            double z = d.Dot(a.direction) * a.sign;
            return d.y > -1.9 && d.y < 1.315 && z > -.21 && z < span &&
                   d.GetSquaredLength() - z * z < radius * radius;
        };
        bool yield = ahead(person, 1.55, .735) || ahead(car, 3.86, 1.85);
        a.wait = yield ? a.wait + dt : 0.;
        double left = a.sign > 0 ? a.length - a.along : a.along;
        double pace = yield ? 0. : std::min(a.limit, sqrt(4.1 * left));
        a.pace += std::clamp(pace - a.pace, -3.35 * dt, 1.946 * dt);
        double step = std::min(left, dt * a.pace);
        a.stride += step;
        a.along = std::clamp(a.along + step * a.sign, 0., a.length);
        if (left <= step + .0004 || a.wait > 1.79) {
            a.turn = 1.;
            a.sign = -a.sign;
            a.pace = a.wait = 0.;
        }
    }
}
bool Patrol::blocks(V next, V before, double radius) const {
    for (int i = 0; i < count; ++i) {
        V p = units[i].position();
        V d = next - p;
        if (d.y < -.37 || d.y > 1.336 + std::min(.24, radius))
            continue;
        double r = radius + .234;
        if (d.x * d.x + d.z * d.z < r * r && flat(next, p) < flat(before, p) - 1.e-7)
            return true;
    }
    return false;
}
} // namespace tide
