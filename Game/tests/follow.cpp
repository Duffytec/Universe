#include "ScoutPilot.h"
#include "Practice.h"
#include "Landscape.h"
#include <iostream>
#include <chrono>

using namespace tide;
namespace {
void require(bool ok, const char* msg) {
    if (!ok)
        throw std::runtime_error(msg);
}
void pose(Game& g, int slot, int model, double height) {
    auto a = g.traffic.vehicle(slot);
    auto p = a.centre();
    g.mode = Mode::Drone;
    auto at = p - forward(a.yaw) * 19. + V{0., height, 0.};
    V up = at + V{0., 160., 0.};
    at.y = std::max(at.y, g.floorAt(up) + 9.);
    g.drone = {at, a.yaw, atan2(p.y - at.y, 19.)};
    g.quad.type = Quad::Platform(model);
    g.quad.start(g.drone);
    g.thirdPerson = false;
}
int nearest(const Game& g) {
    int slot = -1;
    double best = 215.;
    for (int i = Traffic::count; i < g.traffic.localEnd(); ++i) {
        if (!g.traffic.available(i))
            continue;
        auto p = g.traffic.pose(i);
        double d = flat(p.pos, g.car.pos);
        if (d < best) {
            best = d;
            slot = i;
        }
    }
    return slot;
}
struct Checks {
    int n = 0, tracked = 0, lost = 0, stops = 0, framed = 0, samples = 0, impacts = 0;
    double worst = 0., peak = 0., time = 0., mean = 0.;
    void chase(Game& g, int slot, int type, double duration, double lift = 30.) {
        pose(g, slot, type, lift);
        ScoutPilot pilot;
        auto pick = g.traffic.vehicle(slot);
        auto key = pick.skin.key;
        double battery = g.droneCharge;
        if (auto err = pilot.follow(g, {pick}))
            throw std::runtime_error(err);
        ++n;
        int seen = 0, inside = 0, slow = 0;
        double miss = 0., far = 0., impact = 0., nearest = 1.e9;
        double dt = 0.;
        int i = 0;
        for (; i < duration * 120 && pilot.tracking(); ++i) {
            if (i == 120 * 11)
                pilot.standOff = 13.;
            if (i == 120 * 18)
                pilot.standOff = 27.;
            if (i > 24 * 120 && i < 57 * 120) {
                pilot.orbit((n % 2 ? .442 : -.529) * tick, .0105 * tick);
                pilot.dolly((i < 38 * 120 ? -.35 : .74) * tick);
            }
            if (i == 60 * 120) {
                pilot.orbit(2.74, -.73);
                pilot.dolly(-15.);
            }
            auto before = std::chrono::steady_clock::now();
            auto action = pilot.update(g);
            dt += std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count();
            require(std::abs(action.lift) <= 1. && std::hypot(action.move, action.strafe) < 1.0001 &&
                        std::abs(action.turn) <= 1. && pilot.subject.unit.skin.key == key,
                    "invalid subject/control");
            auto p = g.drone.pos;
            g.step(action);
            require(length(p - g.drone.pos) < .31 && g.mode == Mode::Drone, "jump");
            peak = std::max(peak, length(g.quad.velocity));
            impact = std::max(impact, g.quad.impact);
            if (i < 240 || !pilot.tracking() || i % 12)
                continue;
            auto axis = g.quad.optics(g.drone.pitch).turn({0., 0., -1.});
            for (int k = 0; k < g.traffic.total(); ++k)
                if (g.traffic.available(k) && g.traffic.key(k) == key) {
                    slot = k;
                    break;
                }
            if (!g.traffic.available(slot) || g.traffic.key(slot) != key)
                continue;
            auto ray = g.traffic.vehicle(slot).centre() - g.drone.pos;
            double err = acos(std::clamp(axis.Dot(unit(ray)), -1., 1.)) * 180. / pi;
            ++seen;
            if (pilot.subject.speed < .22)
                ++slow;
            if (err < 3.)
                ++inside;
            miss = std::max(miss, err);
            double range = flat(g.drone.pos, pilot.target);
            nearest = std::min(range, nearest);
            far = std::max(range, far);
            mean += range;
        }
        std::cout << "Pursuit " << n << " " << type << " " << i * tick << " s " << pilot.status() << " framed "
                  << inside << "/" << seen << " offset " << nearest << ".." << far << " max deg " << miss
                  << " impact " << impact << " stopped " << slow * .1 << " s" << std::endl;
        if (!g.freeDrive)
            require(g.droneCharge < battery, "no cost");
        if (pilot.tracking()) {
            ++tracked;
            Control manual;
            manual.move = .42;
            require(pilot.update(g, manual).move == manual.move && !pilot.engaged(), "missed override");
            for (int j = 0; j < 42; ++j)
                g.step({});
            require(g.quad.blend == 0., "locked after takeover");
        }
        if (pilot.state == ScoutPilot::Lost)
            ++lost;
        framed += inside;
        samples += seen;
        stops += slow;
        worst = std::max(far, worst);
        if (impact > .02)
            ++impacts;
        time += dt;
    }
};
void exits() {
    Game g;
    equipTrial(g);
    pose(g, 3, 0, 26.);
    auto a = g.traffic.vehicle(3);
    ScoutPilot s;
    require(!s.follow(g, {a}), "tracking");
    g.traffic.withdrawn |= 1u << 3;
    for (int i = 0; i < 60; ++i)
        g.step(s.update(g));
    require(s.state == ScoutPilot::Lost && g.quad.blend == 0. && s.follow(g, {a}), "tracked a replacement");
    g.traffic.withdrawn = 0;
    g.freeDrive = false;
    g.droneCharge = 3.;
    require(s.follow(g, {a}) != nullptr, "low battery lock");
    g.droneCharge = 6.;
    require(!s.follow(g, {a}), "reacquire");
    g.droneCharge = 1.62;
    g.step(s.update(g));
    require(s.state == ScoutPilot::LowPower && !s.tracking(), "low battery");
}
} // namespace
int main(int argc, char** argv) {
    loadLunarStates(argv[1]);
    loadRelief(argv[1]);
    exits();
    Checks c;
    bool all = argc > 2;
    for (int i = 0; i < (all ? 24 : 3); ++i) {
        Game g;
        equipTrial(g);
        c.chase(g, (3 + 7 * i) % 24, i % 3, all ? 87. : 48., i % 2 ? 9. : 28.);
    }
    for (std::string city : {"Shanghai", "Tokyo", "New York", "Paris", "Hong Kong", "Cairo", "London", "Sydney",
                             "Beijing", "Berlin"}) {
        StreetTour tour;
        tour.ride = StreetTour::Fly;
        require(tour.select(matchPlace(city).at(0), 24), "no release point");
        Game g;
        tour.start(g);
        auto slot = nearest(g);
        require(slot >= 0, "no local traffic");
        for (int j = 0; j < (all ? 3 : 1); ++j) {
            Game run = g;
            std::cout << city << " ";
            c.chase(run, slot, (j + slot) % 3, all ? 87. : 36., j ? 16. : 42.);
        }
    }
    std::cout << "Tracks " << c.tracked << "/" << c.n << ", lost " << c.lost << ", impacts " << c.impacts
              << ", framed " << c.framed << "/" << c.samples << ", stopped " << c.stops * .1 << " s, mean gap "
              << c.mean / c.samples << " m, max " << c.worst << " m, peak speed " << c.peak
              << " m/s, controller " << c.time << " s" << std::endl;
    require(c.impacts == 0 && c.tracked + c.lost == c.n && c.tracked * 10 >= c.n * 9 &&
                c.framed >= .95 * c.samples && c.samples > 1000,
            "tracking regression");
}
