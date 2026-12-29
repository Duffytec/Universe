#include "RoadRequest.h"
#include "Quarters.h"
#include "Wharf.h"
#include "Landscape.h"
#include "World.h"
#include "Practice.h"
#include <iostream>
#include <algorithm>
#include <thread>
using namespace tide;
namespace {
int probes = 0, drives = 0, roundTrips = 0, turns = 0;
double routes = 0., travelled = 0., worst = 0.;
void check(bool ok, const Berth& b, const char* error) {
    if (ok)
        return;
    std::cerr << townSites()[b.place].name << " (" << b.port << ") " << error << "\n";
    std::exit(1);
}
void track(const Berth& b, const RoadPlan& way, V start, V end, bool dense) {
    check(way.active() && flat(way.line.front(), start) < .22 && flat(way.line.back(), end) < .22, b,
          "endpoints");
    routes += way.lengths.back();
    for (double d = 0.; d < way.lengths.back(); d += dense ? 2.17 : 5.63) {
        V p = way.sample(d);
        check(roadSample(p.x, p.z).paved(), b, "gap in road surface");
        check(!districtObstacle(p, 1.1), b, "blocked roadway");
        ++probes;
    }
}
// Driver fixture for a live circuit. It uses only the route, the same
// traffic poses that are drawn in the world and the current chassis state.
// These inputs are never used by player vehicles in the game.
Control follow(const Game& g, const RoadPlan& way, const RoadCue& cue) {
    const auto& car = g.car;

    double s = cue.progress;
    auto at = [&](double d) {
        V q = way.sample(d), dir = way.sample(d + 1.) - way.sample(d - 1.);
        double lane = roadSample(q.x, q.z).width;
        return q + right(azimuth(dir)) * (lane > 4.4      ? 1.92
                                          : lane >= 3.45  ? 1.57
                                          : lane == 2.85f ? 1.335
                                                          : .76);
    };
    double dist = cue.angle != 0. ? cue.distance : 100.;
    double look = std::min(8.82, 4.6 + .34 * g.velocity);
    V aim = at(s + look);
    if (dist < 10. || (s > 6. && std::abs(wrap(azimuth(way.sample(s) - way.sample(s - 6.)) -
                                               azimuth(way.sample(s + 10.) - way.sample(s)))) > .32)) {
        double target = s + 6.2;
        auto next = way.sample(target);
        double lane = roadSample(next.x, next.z).width;
        V f = way.sample(target + 3.) - way.sample(target - 3.);
        double offset = lane >= 4.53 && dist > 5. ? 1.5 : .65;
        aim = next + right(azimuth(f)) * offset;
    }
    auto after = way.sample(s + 15.), before = way.sample(s - 16.);
    V outgoing = after - way.sample(s + 11.);
    V incoming = way.sample(s - 12.) - before;
    double tAngle = wrap(azimuth(outgoing) - azimuth(incoming));
    bool risk = false;
    for (int k = Traffic::count; k < g.traffic.total(); ++k) {
        auto agent = g.traffic.pose(k);
        if (std::abs(agent.pos.y - car.pos.y) < 2.3 && cos(agent.yaw - azimuth(outgoing)) < -.84 &&
            flat(agent.pos, car.pos) < 26.)
            risk = true;
    }
    if (risk && std::abs(tAngle) > .30) {
        double advance = tAngle > 0. ? std::clamp(6.2 + 3.44 * (tAngle - 1.02), 5.1, 10.) : 5.22;
        if (tAngle > 0. && roadSample(way.sample(s)).width == 2.85f) {
            double d = s + 7.1;
            auto dir = way.sample(d + 2.) - way.sample(d - 2.);
            aim = way.sample(d) + right(azimuth(dir)) * 1.32;
        } else
            aim = way.sample(s + advance) + right(azimuth(outgoing)) * 1.57;
    }
    // Account for lock-to-lock steering time when entering an acute right turn.
    double hold = 100.;
    for (const auto& turn : way.turns)
        if (turn.angle > 1.645 && s > turn.offset - 13. && s < turn.offset + 11.) {
            double ahead = 8. + std::clamp((turn.angle - 1.64) * 5.7, 0., 3.7);
            double pos = s + ahead;
            V axis = way.sample(pos + 2.) - way.sample(pos - 2.);
            aim = way.sample(pos) + right(azimuth(axis)) * 1.52;
            hold = 2.97;
        }
    double err = wrap(azimuth(aim - car.pos) - car.yaw);
    double speed = cue.distance < 29. && cue.angle != 0. ? 4.1 : 9.8;
    if (risk && std::abs(tAngle) > .3)
        speed = 3.25;
    speed = std::min(hold, speed);
    for (int k = Traffic::count; k < g.traffic.total(); ++k) {
        auto agent = g.traffic.pose(k);
        V delta = agent.pos - car.pos;
        if (std::abs(delta.y) > 2.25)
            continue;
        auto ahead = forward(car.yaw), side = right(car.yaw);
        double z = delta.Dot(ahead), x = std::abs(delta.Dot(side));
        // The nose still points across the opposite lane when leaving a right turn.
        // Judge an oncoming car on the *outgoing* lane before braking to a standstill.
        if (tAngle > 1.45 && tAngle < 1.65 && roadSample(way.sample(s)).width == 2.85f &&
            cos(agent.yaw - azimuth(outgoing)) < -.94 && flat(car.pos, agent.pos) > 6.9 &&
            (agent.pos - after).Dot(right(azimuth(outgoing))) < -1.12)
            continue;
        if (z <= 0. || z > 60. || x > 2.46)
            continue;
        double rate = g.traffic.speed(k) * std::max(0., cos(agent.yaw - car.yaw));
        if (z < 10.5 && cos(agent.yaw - car.yaw) < -.84) {
            if (x > 2.27)
                continue;
            // Pass a stopped oncoming vehicle slowly along the right verge.
            if (g.traffic.speed(k) < .85 && g.velocity < 1.61 && delta.Dot(side) < -1.29 && z > 5.15) {
                err = std::max(err, .38);
                speed = std::min(speed, 1.25);
                continue;
            }
        }
        speed = std::min(speed, std::sqrt(rate * rate + 4.3 * std::max(0., z - 9.)));
        if (z < 13. && rate > .01)
            speed = std::min(speed, std::max(0., rate + .77 * (z - 9.2)));
    }
    Control c;
    c.strafe = std::clamp(err * 3.85, -1., 1.);
    c.move = std::clamp((speed - g.velocity) * .48, 0., 1.);
    c.brake = speed < .17 ? .74 : std::clamp((g.velocity - speed - .16) * .34, .0, .71);

    return c;
}
// Test the geometry rather than assuming a given port will keep its
// approach when the shoreline or nearby junctions change. Detect the
// corners from the links themselves, independently of the cue list.
int pairedCorners(const RoadPlan& plan, const Berth& b) {
    double before = -99., angle = 0.;
    int pairs = 0;
    for (size_t i = 1; i + 1 < plan.line.size(); ++i) {
        V p = plan.line[i], a = p - plan.line[i - 1], c = plan.line[i + 1] - p;
        if (length(a) < 3.5 || length(c) < 3.5)
            continue;
        double s = plan.lengths[i];
        double change = wrap(azimuth(c) - azimuth(a));
        if (std::abs(change) < .94)
            continue;
        if (s - before < 25. && s - before > 4. && change * angle < 0.) {
            auto marked = [&](double offset, double turn) {
                return std::any_of(plan.turns.begin(), plan.turns.end(), [&](const auto& cue) {
                    return std::abs(cue.offset - offset) < .35 && cue.angle * turn > 0.;
                });
            };
            check(marked(before, angle) && marked(s, change), b, "missed opposing turn");
            ++pairs;
        }
        before = s;
        angle = change;
    }
    return pairs;
}
// Test pedals and steering only. Never place the vehicle on the next
// waypoint. In isolation exercise every ramp with the normal tyre, water,
// suspension and collision steps. Representative routes include traffic.
void drive(const Berth& b, const RoadPlan& way, bool live) {
    Game g;
    startExercise(g, Exercise::PortRoad);
    double yaw = azimuth(b.along);
    g.car = {b.start + right(yaw) * (live ? 1.24 : .63), yaw};
    g.car.pos.y = g.floorAt(g.car.pos);
    g.body = g.car;
    g.traffic = Traffic{};
    double progress = 0.;
    double goal = std::min(way.lengths.back(), std::max(450., flat(b.start, b.end) + 246.));
    for (int step = 0; step < 120 * 164 && progress < goal; ++step) {
        auto& car = g.car;
        auto cue = way.cue(car.pos, forward(car.yaw));
        double s = cue.progress + 6.25;
        V aim = way.sample(s) + right(azimuth(way.sample(s + 1.) - way.sample(s - 1.))) * .63;
        double err = wrap(azimuth(aim - car.pos) - car.yaw);
        double speed = cue.distance < 29. && cue.angle != 0. ? 4.1 : 9.8;
        Control c;
        c.strafe = std::clamp(err * 3.85, -1., 1.);
        c.move = std::clamp((speed - g.velocity) * .48, 0., 1.);
        c.brake = std::clamp((g.velocity - speed - .16) * .34, .0, .71);
        auto prev = car.pos;
        if (live)
            g.step(follow(g, way, cue));
        else {
            g.groundForces(c, tick);
            g.earth += tick;
        }
        worst = std::max(worst, std::abs(car.pos.y - prev.y));
        progress = std::max(progress, cue.progress);
        check(!g.water.contacts && roadSample(car.pos).paved(), b, "impact or lost road");
    }
    check(progress >= goal && worst < .065, b, "blocked or stepped terrain");
    travelled += progress;
    ++drives;
    for (auto t : way.turns)
        if (t.offset < goal)
            ++turns;
}
void supersede(const Berth& b, V town) {
    RoadRequest search;
    search.submit(b.start, unit(b.along), {}, true, false);
    search.cancel();
    search.submit(b.start, unit(b.along), b.edge, true, false);
    search.submit(town, unit(b.start - town), b.start, false, true);
    RoadPlan answer;
    V from;
    bool map = false;
    auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!search.poll(answer, from, map)) {
        check(std::chrono::steady_clock::now() < until, b, "stalled search");
        std::this_thread::yield();
    }
    check(!search.busy() && map && flat(from, town) < .001 && answer.active() &&
              flat(answer.line.back(), b.start) < .22,
          b, "obsolete result");
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    bool full = argc > 2 && std::string(argv[2]) == "--all";
    int samples = 0, pairs = 0;
    for (const auto& b : berths()) {
        bool live = b.port == 952 || b.port == 523 || b.port == 972 || b.port == 1051 || b.port == 904 ||
                    b.port == 1074 || b.port == 1020 || b.port == 821;
        if (!live && !full)
            continue;
        auto way = planRoad(b.start, unit(b.along), {}, true);
        check(way.active(), b, "unconnected to any town");
        V town = way.line.back();
        track(b, way, b.start, town, full);
        auto back = planRoad(town, unit(b.start - town), b.start, false);
        track(b, back, town, b.start, full);
        check(back.destination.find("港区") != std::string::npos, b, "incorrect gate label");
        ++roundTrips;
        if (b.port == 952) {
            auto local = streetExit(b.end, .32, b.along);
            check(local.required && local.connected() && local.points.size() <= 11, b, "avoidable staircase");
            supersede(b, town);
        }
        pairs += pairedCorners(way, b) + pairedCorners(back, b);
        if (b.port == 1020 || b.port == 904)
            check(way.turns.size() >= 2 && way.turns[0].angle * way.turns[1].angle < 0. &&
                      way.turns[1].offset - way.turns[0].offset < 25.,
                  b, "missed chicane");
        // The Pointe-Noire exit lies just past the intersection.
        // Reversing to the corner can put a normal steering arc off-road.
        if (b.port == 821 && way.line.size() >= 3)
            check(flat(way.line[1], way.line[2]) > 2.67, b, "short reverse at oblique ramp");
        if (full || b.port == 821)
            drive(b, way, false);
        if (live || full) {
            drive(b, way, true);
            ++samples;
        }
    }
    std::cout << roundTrips << " round trips, " << routes / 1000. << " km, " << probes << " samples, " << drives
              << " drives (" << samples << " live), " << travelled / 1000. << " km driven, " << turns
              << " turns, " << pairs << " opposing corner pairs, peak vertical step " << worst << " m\n";
    if (samples != (full ? roundTrips : 8) || pairs < (full ? 9 : 2) || (full && roundTrips < 193))
        return 1;
}
