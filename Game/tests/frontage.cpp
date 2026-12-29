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
// Test pedals and steering only. Never place the vehicle on the next
// waypoint. In isolation exercise every ramp with the normal tyre, water,
// suspension and collision steps. Representative routes include traffic.
void drive(const Berth& b, const RoadPlan& way, bool live) {
    Game g;
    startExercise(g, Exercise::PortRoad);
    double yaw = azimuth(b.along);
    g.car = {b.start + right(yaw) * .63, yaw};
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
            g.step(c);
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
    int samples = 0;
    for (const auto& b : berths()) {
        bool live = b.port == 952 || b.port == 523 || b.port == 972 || b.port == 1051 || b.port == 904 ||
                    b.port == 1074 || b.port == 1020;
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
        if (b.port == 1020 || b.port == 1074)
            check(way.turns.size() >= 2 && way.turns[0].angle * way.turns[1].angle < 0. &&
                      way.turns[1].offset - way.turns[0].offset < 25.,
                  b, "missed chicane");
        if (full)
            drive(b, way, false);
        if (live) {
            drive(b, way, true);
            ++samples;
        }
    }
    std::cout << roundTrips << " round trips, " << routes / 1000. << " km, " << probes << " samples, " << drives
              << " drives (" << samples << " live), " << travelled / 1000. << " km driven, " << turns
              << " turns, peak vertical step " << worst << " m\n";
    if (samples != 7 || (full && roundTrips < 193))
        return 1;
}
