#include "RoadRequest.h"
#include "RoadPilot.h"
#include "Practice.h"
#include "Landscape.h"
#include "Coast.h"
#include "Promenade.h"
#include "Quarters.h"
#include <iostream>
#include <iomanip>
using namespace tide;
namespace {
int tried = 0, passed = 0, collided = 0, leftSignals = 0, rightSignals = 0;
double worst = 0., totalTime = 0.;
struct Result {
    bool ok;
    double distance;
};
Result run(Game g, V goal, std::string name, bool verbose = false) {
    ++tried;
    auto begin = std::chrono::steady_clock::now();
    auto plan = pinStreet(g.car.pos, forward(g.car.yaw), goal);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
    totalTime += ms;
    RoadPilot pilot;
    if (!plan.pinned || !plan.active() || !pilot.engage(g, plan)) {
        std::cout << name << " rejected " << flat(g.car.pos, goal) << " m after " << ms << " ms\n";
        return {false, 1.e9};
    }
    V start = g.car.pos;
    if (verbose) {
        std::cout << name << " from " << g.car.yaw << " to " << goal.x - start.x << "," << goal.z - start.z
                  << " via ";
        for (auto v : plan.line)
            std::cout << v.x - start.x << "," << v.z - start.z << " ";
        std::cout << "\n";
    }
    double sim = 0., maxOff = 0., wait = 0.;
    int hits = 0;
    for (; sim < 120. + plan.lengths.back() * .27 && pilot.moving(); sim += tick) {
        auto cmd = pilot.update(g, plan);
        if (verbose && int(sim / tick) % 20 == 0) {
            for (int i = 0; i < g.traffic.total(); ++i) {
                if (!g.traffic.available(i))
                    continue;
                auto other = g.traffic.pose(i);
                auto q = other.pos - g.car.pos;
                if (flat(other.pos, g.car.pos) > 11.)
                    continue;
                auto f = forward(g.car.yaw);
                auto r = right(g.car.yaw);
                std::cout << "near " << sim << " yaw " << g.car.yaw << " v " << g.velocity << " s "
                          << pilot.progress << " id " << i << " x " << q.Dot(r) << " z " << q.Dot(f)
                          << " angle " << wrap(other.yaw - g.car.yaw) << " speed " << g.traffic.speed(i)
                          << " hit " << hits << "\n";
            }
        }
        if (g.mode != Mode::Car || !std::isfinite(g.velocity))
            throw std::runtime_error("driver left car");
        const auto before = g.motion.signals.side();
        g.step(cmd);
        if (g.motion.signals.side() != cmd.indicator)
            throw std::runtime_error("road indicators lost route request");
        if (cmd.indicator && !before) {
            if (cmd.indicator > 0)
                ++rightSignals;
            else
                ++leftSignals;
        }
        if (g.water.contacts)
            ++hits;
        if (std::abs(g.velocity) < .14)
            wait += tick;
        maxOff = std::max(maxOff, pilot.error);
        if (verbose && int(sim / tick) % 240 == 0)
            std::cout << sim << " pos " << g.car.pos.x - start.x << " " << g.car.pos.z - start.z << " v "
                      << g.velocity << " yaw " << g.car.yaw << " state " << int(pilot.state) << " steer "
                      << cmd.strafe << " s " << pilot.progress << " off " << pilot.error << " impact " << hits
                      << "\n";
    }
    auto offset = flat(g.car.pos, plan.line.back());
    auto error = flat(goal, plan.line.back());
    bool ok = pilot.state == RoadPilot::Arrived && offset < 4. && hits == 0 && std::abs(g.velocity) < .25 &&
              error < 58.;
    if (ok) {
        ++passed;
        worst = std::max(worst, offset);
    }
    if (hits)
        ++collided;
    std::cout << name << " " << (ok ? "parked" : "FAILED") << " route " << plan.lengths.back() << " snap "
              << error << " final " << offset << " state " << int(pilot.state) << " off " << maxOff << " wait "
              << wait << " contact " << hits << " ms " << ms << "\n";
    return {ok, offset};
}
} // namespace
int main(int argc, char** argv) {
    const char* data = argc > 1 ? argv[1] : "Game/data";
    loadRelief(data);
    loadLunarStates(data);
    std::string trace = argc > 2 ? argv[2] : "";
    std::cout << std::fixed << std::setprecision(2);
    for (auto e : {Exercise::AvenueDay, Exercise::AvenueWest, Exercise::AvenueNight}) {
        Game g;
        startExercise(g, e);
        auto site = e == Exercise::AvenueDay ? "Shanghai" : e == Exercise::AvenueWest ? "Berlin" : "Beijing";
        auto p = townSites().at(matchPlace(site).front()).pos;
        auto t = district(int(floor(p.x / townPitch + .5)), int(floor((p.z - townOffset) / townPitch + .5)));
        if (!t.exists())
            return 2;
        p = g.car.pos;
        V here = t.local(p);
        int next = t.zBlock(here.z);
        int j = 0;
        std::cout << "town " << t.place << " extent " << t.nx << "," << t.nz << " z " << here.z << " row "
                  << next << " facing " << forward(g.car.yaw).Dot(t.v) << "\n";
        for (auto goal : {t.point(0., here.z - 76.), t.point(55., t.zStreet(next)),
                          t.point(-97., t.zStreet(next)), t.point(t.xStreet(1), t.zStreet(next) - 123.),
                          t.point(t.xStreet(-1), here.z - 161.), t.point(t.xStreet(2), here.z - 246.),
                          t.point(0., here.z + 154.), t.point(t.xStreet(-2), here.z + 71.)}) {
            auto tag = std::to_string(t.place) + "-" + std::to_string(j++);
            if (trace.empty() || trace == tag)
                run(g, goal, tag, !trace.empty());
        }
        if (trace.empty() || trace == "--all" || trace.find("cross") == 0) {
            int seed = 401 + int(e);
            auto pick = [&]() {
                seed = (seed * 421 + 269) % 30803;
                return double(seed) / 30803.;
            };
            for (int k = 0; k < 32; k++) {
                int i = int(pick() * std::min(8, t.nx * 2)) - std::min(4, t.nx),
                    j = std::clamp(next + int(pick() * 8) - 4, -t.nz, t.nz - 1);
                auto a = t.point(t.xStreet(i), t.zStreet(j));
                auto b = k % 2 == 0 ? t.point(t.xStreet(i + 1), t.zStreet(j))
                                    : t.point(t.xStreet(i), t.zStreet(j + 1));
                auto goal = mix(a, b, pick());
                if (flat(goal, p) < 25.)
                    continue;
                auto tag = "cross" + std::to_string(t.place) + "-" + std::to_string(k);
                // Keep two simultaneous green-light starts on every test run.
                if (trace == "--all" || trace == tag ||
                    (trace.empty() &&
                     ((e == Exercise::AvenueDay && k == 6) || (e == Exercise::AvenueWest && k == 2))))
                    run(g, goal, tag, trace == tag);
            }
        }
        std::atomic_bool stop{true};
        if (pinStreet(p, forward(g.car.yaw), p + t.v * 190., &stop).active())
            return 4;
    }
    Game g;
    startExercise(g, Exercise::Drive);
    int j = 0;
    for (auto v :
         {V{14., 0., -52.}, V{112., 0., 39.}, V{76., 0., -100.}, V{-161.5, 0., -85.}, V{161.5, 0., -58.}}) {
        auto tag = "port" + std::to_string(j++);
        if (trace.empty() || trace == tag)
            run(g, v, tag, !trace.empty());
    }
    std::cout << passed << "/" << tried << " stopped, contacts " << collided << ", worst " << worst
              << " m. Mean planning " << totalTime / std::max(1, tried) << " ms\n";
    std::cout << "Route indicators left " << leftSignals << ", right " << rightSignals << "\n";
    if (trace.empty() && (!leftSignals || !rightSignals))
        return 5;
    return passed == tried && tried > 0 ? 0 : 1;
}
