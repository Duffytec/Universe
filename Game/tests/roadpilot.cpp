#include "RoadPilot.h"
#include "Practice.h"
#include "Landscape.h"
#include "Coast.h"
#include <chrono>
#include <iostream>
using namespace tide;
namespace {
void check(bool ok, const std::string& label) {
    if (!ok)
        throw std::runtime_error(label);
}
struct Trials {
    double travelled = 0., driven = 0., light = 0., following = 0., yield = 0., peak = 0., time = 0.;
    int runs = 0, turns = 0, parking = 0;
    void drive(Game& g, V goal, double limit, const std::string& label) {
        auto route = planRoad(g.car.pos, forward(g.car.yaw), goal, goal == V{});
        RoadPilot pilot;
        check(route.active() && !pilot.engaged() && pilot.engage(g, route), "enter " + label);
        double plan = route.lengths.back(), energy = g.charge;
        auto origin = g.body.pos;
        if (!runs) {
            for (int j = 0; j < 5; j++) {
                Control c;
                c.move = j == 0;
                c.strafe = j == 1 ? -.27 : 0.;
                c.brake = j == 2 ? .13 : 0.;
                c.jump = j == 3;
                c.turn = j == 4;
                auto p = pilot;
                auto m = p.update(g, route, c);
                check(!p.engaged() && m.move == c.move && m.strafe == c.strafe && m.brake == c.brake &&
                          m.jump == c.jump && m.turn == c.turn,
                      "driver did not retain control");
            }
            auto p = pilot;
            p.update(g, {});
            check(!p.engaged(), "removed route");
        }
        auto begin = std::chrono::steady_clock::now();
        int hits = 0;
        double t = 0., path = 0., outside = 0.;
        int steps = 0;
        for (; t < 270. + std::min(plan, limit) * .21 && pilot.moving() && pilot.progress < limit;
             t += tick, ++steps) {
            auto start = g.car.pos;
            auto c = pilot.update(g, route);
            check(c.brake >= 0. && c.brake <= 1. && std::abs(c.strafe) <= 1. && std::abs(c.move) <= 1. &&
                      (!c.brake || !c.move) && !c.wait,
                  "illegal driver action");
            g.step(c);
            double step = flat(start, g.car.pos);
            check(g.roadSeat() && step < .4 && std::isfinite(g.velocity), "lost vehicle or jumped");
            path += step;
            peak = std::max(peak, std::abs(g.velocity));
            if (g.water.contacts)
                hits++;
            if (pilot.state == RoadPilot::Lights)
                light += tick;
            if (pilot.state == RoadPilot::Following)
                following += tick;
            if (pilot.state == RoadPilot::Crossing)
                yield += tick;
            if (!(steps % 6)) {
                auto road = roadSample(g.car.pos);
                outside = std::max<double>(outside, hypot(road.dx, road.dz) - road.width);
            }
        }
        time += std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
        std::cout << label << " " << path << " m " << steps << " steps, peak verge " << outside
                  << " m, contacts " << hits << " strokes " << pilot.strokes << " travel time " << t
                  << " s, state " << pilot.state << "\n";
        check(!hits && outside < .01 && std::abs(g.charge - energy) < 1.e-6 && g.body.pos == origin,
              "contact, departure or trial operator " + label);
        check(pilot.progress >= limit || pilot.state == RoadPilot::Arrived, "did not reach " + label);
        if (pilot.state == RoadPilot::Arrived) {
            auto at = g.car.pos;
            for (int i = 0; i < 120; i++)
                g.step(pilot.update(g, route));
            check(flat(at, g.car.pos) < .22 && std::abs(g.velocity) < .08 && flat(at, route.line.back()) < 16.,
                  "arrival brake " + label);
            parking++;
        }
        turns += pilot.strokes > 1;
        runs++;
        driven += t;
        travelled += path;
    }
};
} // namespace
int main(int argc, char** argv) {
    loadLunarStates(argv[1]);
    loadRelief(argv[1]);
    bool all = argc > 2 && std::string(argv[2]) == "--all";
    std::cout << std::unitbuf;
    // Check both turns from an actual multi-lane street. Marker geometry
    // must follow the paved lane through an abrupt width transition.
    size_t stations = 0;
    double maxJump = 0.;
    for (auto ex : {Exercise::AvenueDay, Exercise::AvenueNight, Exercise::AvenueWest}) {
        Game g;
        startExercise(g, ex);
        V start = g.car.pos, axis = forward(g.car.yaw);
        for (double side : {-1., 1.}) {
            V target = start + axis * 52. + right(g.car.yaw) * (side * 106.);
            auto route = pinStreet(start, axis, target);
            check(route.active() && !route.turns.empty(), "guidance route");
            V last{}, tangent{};
            for (double s = 0.; s < route.lengths.back(); s += .1) {
                V dir;
                V q = RoadPilot::along(route, s, dir);
                check(roadSample(q).paved(.2) && std::abs(length(dir) - 1.) < .001,
                      "projected lane or tangent");
                if (s > 0.) {
                    maxJump = std::max(maxJump, flat(q, last));
                    check(tangent.Dot(dir) > .994, "sudden guidance direction change");
                }
                last = q;
                tangent = dir;
                ++stations;
            }
        }
    }
    std::cout << "Lane projection " << stations << " points, max jump " << maxJump << " m per 10 cm\n";
    check(stations > 8000 && maxJump < .15, "projected lane discontinuity");
    Trials test;
    for (auto e :
         {Exercise::Drive, Exercise::Causeway, Exercise::EastBank, Exercise::PortRoad, Exercise::AvenueDay,
          Exercise::AvenueWest, Exercise::AvenueNight, Exercise::Country, Exercise::Pass, Exercise::Delta}) {
        if (!all && (e == Exercise::Pass || e == Exercise::Delta))
            continue;
        Game g;
        V dest{};
        startExercise(g, e, 1, &dest);
        test.drive(g, dest, 200000., "Exercise " + std::to_string(int(e)));
    }
    for (std::string place : {"Tokyo", "Paris", "Shanghai", "Stans", "Bozeman", "Beijing", "Cairo", "Sydney",
                              "Hong Kong", "Los Angeles", "Bangkok", "Lisbon"}) {
        if (!all && place != "Tokyo")
            continue;
        StreetTour tour;
        auto ids = matchPlace(place);
        check(!ids.empty() && tour.select(ids[0], 27), "tour setup");
        tour.ride = StreetTour::Drive;
        Game g;
        tour.start(g);
        auto targets = tour.nearbyGoals();
        check(!targets.empty() && targets[0] >= 0, "intercity goal");
        test.drive(g, townSites()[targets[0]].pos, all ? 200000. : 1200., place);
    }
    std::cout << test.runs << " drives, " << test.parking << " parked, " << test.travelled * .001
              << " km, peak " << test.peak << " m/s; held for lights " << test.light << " s, following "
              << test.following << " s, yielding " << test.yield << " s. Total simulation " << test.driven
              << " s in " << test.time << " wall s\n";
    check(test.parking >= 5 && test.turns >= 1 && test.peak > 16. && test.light > 2. && test.following > 1. &&
              test.yield > .1,
          "missing driving behaviour");
    Game campaign;
    campaign.stage = 2;
    campaign.command(Command::Car);
    campaign.step({});
    check(campaign.roadSeat() && campaign.charge < 100., "campaign consumption");
}
