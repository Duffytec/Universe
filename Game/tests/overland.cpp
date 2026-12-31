#include "Parking.h"
#include "Practice.h"
#include "RoadPilot.h"
#include "Landscape.h"
#include <chrono>
#include <iostream>
#include <cstdlib>

using namespace tide;
namespace {
void need(bool ok, const char* what) {
    if (!ok) {
        std::cerr << "Overland " << what << '\n';
        std::exit(1);
    }
}
struct Survey {
    int routes = 0, turns = 0, passed = 0, contacts = 0, stops[7]{}, terrain = 0;
    double worst = 0., metres = 0., total = 0., longest = 0.;
    void run(Game g, int biome, int test, int type) {
        const auto p = g.car.pos;
        double range = test < 8 ? 110. : test < 16 ? 254. : test < 18 ? 512. : 918.;
        auto goal = p + forward(g.car.yaw + (test % 8) * pi * .25) * range;
        auto begin = std::chrono::steady_clock::now();
        auto plan = Departure(g).acrossCountry(goal);
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
        total += ms;
        longest = std::max(longest, ms);
        if (!plan.active()) {
            need(plan.reason != RoadPlan::None && plan.refusal()[0], "no rejection reason");
            ++stops[plan.reason];
            return;
        }
        ++routes;
        need(plan.trail && plan.pinned && flat(plan.pin, goal) < .01 && flat(plan.line.back(), goal) < .90,
             "moved goal");
        turns += !plan.departure.empty();
        terrain += plan.line.size() > 2;
        RoadPilot pilot;
        need(pilot.engage(g, plan), "arm");
        Control steer;
        steer.strafe = .92;
        need(pilot.update(g, plan, steer).strafe == .92 && !pilot.engaged() && pilot.engage(g, plan),
             "manual override");
        int hit = 0;
        double t = 0.;
        for (; t < 66. + range * .60 && pilot.moving(); t += tick) {
            g.step(pilot.update(g, plan));
            hit += g.water.contacts;
        }
        // Validate the stop after the wheels and suspension settle.
        for (int i = 0; i < 90; ++i) {
            g.step(pilot.update(g, plan));
            hit += g.water.contacts;
        }
        double miss = flat(g.car.pos, goal);
        bool ok = pilot.state == RoadPilot::Arrived && miss < 2.2 && std::abs(g.velocity) < .23 && !hit;
        if (!ok)
            std::cerr << "FAIL " << biome << "/" << test << " vehicle " << type << " stop " << miss
                      << " m v=" << g.velocity << " t=" << t << " contacts=" << hit
                      << " state=" << int(pilot.state) << '\n';
        else
            ++passed;
        worst = std::max(worst, miss);
        metres += plan.lengths.back();
        contacts += hit;
    }
};
} // namespace
int main(int argc, char** argv) {
    const char* data = argc > 1 ? argv[1] : "Game/data";
    loadRelief(data);
    loadLunarStates(data);
    bool full = argc > 2 && std::string(argv[2]) == "--all";
    int one = argc > 2 && !full ? std::atoi(argv[2]) : -1;
    Survey report;
    int vehicles = 0;
    for (int type = 0; type < MotorSkin::Count; ++type) {
        if (one >= 0 && one != type)
            continue;
        if (!full && one < 0 && type != 3 && type != MotorSkin::Shuttle && type != MotorSkin::Plant &&
            type != MotorSkin::Bike)
            continue;
        int before = report.passed, count = report.routes;
        ++vehicles;
        for (int k = 0; k < 6; ++k) {
            Game g;
            startSurvey(g, k, true);
            g.setFreeDrive(true);
            need(!g.chooseRide(type, {.2, .31, .6}), "dispatch");
            auto p = g.car.pos;
            auto d = forward(g.car.yaw);
            Departure copy(g);
            std::atomic_bool stopped{true};
            need(!copy.acrossCountry(p + d * 125., &stopped).active(), "cancellation");
            for (double t : {1., 2600.})
                need(copy.acrossCountry(p + d * t).reason == RoadPlan::Distance, "range");
            if (full || one >= 0) {
                for (int n = 0; n < 20; ++n)
                    report.run(g, k, n, type);
            } else {
                report.run(g, k, k == 0 ? 4 : k == 1 ? 0 : k == 5 ? 2 : 3, type);
                if (k == 5 && type == MotorSkin::Shuttle)
                    report.run(g, k, 10, type);
                if (k == 2 && type == MotorSkin::Plant)
                    report.run(g, k, 8, type);
            }
        }
        std::cout << "Vehicle " << type << " parked " << report.passed - before << "/" << report.routes - count
                  << std::endl;
    }
    std::cout << report.passed << "/" << report.routes << " routes, " << report.metres / 1000. << " km, "
              << report.terrain << " bends, " << report.turns << " manoeuvres, " << report.contacts
              << " contacts, worst " << report.worst << " m. Worker total/longest " << report.total << "/"
              << report.longest << " ms\n";
    std::cout << "Rejections distance/sea/occupied/grade/path/turn";
    for (int i = 1; i <= 6; ++i)
        std::cout << " " << report.stops[i];
    std::cout << '\n';
    need(report.routes >= (full || one >= 0 ? 42 : 2) * vehicles &&
             report.turns >= (one == MotorSkin::Plant ? 0 : 1) && report.terrain > 0 &&
             report.passed == report.routes,
         "arrival or manoeuvre");
}
