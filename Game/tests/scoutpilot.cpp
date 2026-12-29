#include "ScoutPilot.h"
#include "Coast.h"
#include "Landscape.h"
#include "Practice.h"
#include <iostream>
using namespace tide;
namespace {
void require(bool ok, const char* why) {
    if (!ok)
        throw std::runtime_error(why);
}
void airborne(Game& g, V to) {
    ScoutPilot nav;
    double energy = g.droneCharge;
    V start = g.drone.pos;
    auto delta = flat(to, start);
    require(nav.engage(g, to) == nullptr && g.quad.mode == Quad::Height && !g.quad.stopped, "quad rejected");
    require(g.drone.pos == start, "jumped away");
    double top = start.y, vmax = 0., impact = 0.;
    int i = 0;
    for (; i < 120 * 160 && nav.moving(); ++i) {
        auto c = nav.update(g);
        auto prev = g.drone.pos;
        require(std::abs(c.lift) <= 1. && std::hypot(c.move, c.strafe) < 1.00001 && std::abs(c.turn) <= 1.,
                "stick");
        g.step(c);
        impact = std::max(impact, g.quad.impact);
        require(flat(g.drone.pos, prev) < .19 && g.mode == Mode::Drone, "quad discontinuity");
        top = std::max(top, g.drone.pos.y);
        vmax = std::max(vmax, length(g.quad.velocity));
    }
    for (int j = 0; j < 240; j++)
        g.step(nav.update(g));
    double error = flat(to, g.drone.pos);
    std::cout << "UAV " << i * tick << " s over " << delta << " m altitude gain " << top - start.y
              << " m, v max " << vmax << " m/s, impact " << impact << ", miss " << error << " m\n";
    require(nav.state == ScoutPilot::Hold && error < .5 && impact < .08 && length(g.quad.velocity) < 1.3 &&
                energy > g.droneCharge && vmax > 3.,
            "hover");
    Control pilot;
    pilot.lift = -.93;
    require(nav.update(g, pilot).lift == -.93 && !nav.engaged(), "manual descent");
}
void water(double bearing, bool mustYield = false) {
    Game g;
    startExercise(g, Exercise::Skiff);
    auto start = g.body;
    auto goal = start.pos + forward(start.yaw + bearing) * 140.;
    ScoutPilot nav;
    require(nav.engage(g, start.pos + V(69., 0., -11.)) != nullptr && !nav.engaged(), "allowed land target");
    require(nav.engage(g, goal) == nullptr && g.body.pos == start.pos, "boat engagement");
    double energy = g.helmPod()->drive.energy;
    int i = 0, hits = 0;
    bool yielded = false;
    double cross = 0., speed = 0., differential = 0.;
    for (; i < 120 * 115 && nav.moving(); i++) {
        auto control = nav.update(g);
        if (nav.state == ScoutPilot::Yield) {
            require(nav.moving() && control.brake > .85 && control.move == 0., "ferry brakes");
            if (!yielded) {
                auto clone = nav;
                Control manual;
                manual.strafe = .27;
                require(clone.update(g, manual).strafe == .27 && !clone.engaged(), "take over while yielding");
            }
            yielded = true;
        }
        g.step(control);
        require(g.sailing(), "lost control");
        auto& prop = g.helmPod()->drive;
        hits += g.water.contacts;
        cross = std::max(cross, std::abs((g.body.pos - start.pos).Dot(right(start.yaw + bearing))));
        differential = std::max(differential, std::abs(prop.port - prop.starboard));
        speed = std::max(speed, g.velocity);
    }
    auto error = flat(g.body.pos, goal);
    for (int j = 0; j < 321; ++j) {
        g.step(nav.update(g));
        hits += g.water.contacts;
    }
    std::cout << "Boat " << i * tick << " s, deviation " << cross << " m, v max " << speed << " m/s, miss "
              << error << " m, contacts " << hits << " state " << nav.state << "\n";
    require(!hits && energy > g.helmPod()->drive.energy && speed > 3. && differential > .25, "jets");
    require(nav.state == ScoutPilot::Hold && error < 3.6 && std::abs(g.velocity) < 1.2, "boat arrival");
    if (bearing < -.75)
        require(cross > 8., "should steer around obstruction");
    require(!mustYield || yielded, "missed moving ferry");
    Control pilot;
    pilot.strafe = .44;
    require(nav.update(g, pilot).strafe == .44 && !nav.engaged(), "boat takeover");
}
// Exercise the clock and water surface independently. Keep driving the actual
// twin jets after arrival so an unsafe stop in the ferry lane is also a failure.
void passages() {
    Game start;
    startExercise(start, Exercise::Skiff);
    int runs = 0, crossings = 0;
    double worst = 0., maxWait = 0.;
    auto pass = [&](double bearing, int count, bool chop) {
        for (int j = 0; j < count; ++j) {
            Game g = start;
            g.earth += (j + (chop ? .433 : 0.)) * ShuttleBoat::circuit / (SeaTraffic::count * count);
            if (chop)
                g.proper += j * .858;
            ScoutPilot nav;
            auto to = g.body.pos + forward(g.body.yaw + bearing) * 140.;
            require(!nav.engage(g, to), "water waypoint rejected");
            int settled = 0, hits = 0;
            double wait = 0., stopped = 0.;
            for (int i = 0; i < 120 * 115; ++i) {
                if (!nav.moving() && !(nav.state == ScoutPilot::Hold && settled++ < 120 * 5))
                    break;
                auto pilot = nav.update(g);
                if (nav.state == ScoutPilot::Yield) {
                    wait += tick;
                    stopped += tick;
                    maxWait = std::max(maxWait, stopped);
                } else
                    stopped = 0.;
                g.step(pilot);
                hits += g.water.contacts;
                require(g.sailing(), "disembarked during crossing");
            }
            double err = flat(g.body.pos, to);
            if (hits || err > 4.25 || settled < 600 || nav.state != ScoutPilot::Hold) {
                std::cerr << "bearing " << bearing << ", phase " << j << "/" << count << " contacts " << hits
                          << ", state " << int(nav.state) << " gap " << err << " m\n";
                throw std::runtime_error("harbour crossing");
            }
            worst = std::max(worst, err);
            crossings += wait > 0.;
            ++runs;
        }
    };
    for (double b : {.72, .55, -1., .3, .47, -.85})
        pass(b, 30, false);
    for (double b : {-1.39, -1.27, -1.06, -.94, -.81, -.7, .27, .41, .6, .72, .78, .8, 1.22, 1.31})
        pass(b, 25, true);
    require(runs == 530 && crossings > 120 && maxWait < ShuttleBoat::circuit / SeaTraffic::count,
            "ferry delays");
    std::cout << runs << " crossings, " << crossings << " yielded, no contacts, maximum continuous wait "
              << maxWait << " s, worst error after 5 s " << worst << " m\n";
}
void hazards() {
    Game g;
    startExercise(g, Exercise::Skiff);
    ScoutPilot nav;
    for (int k = 0; k < SeaTraffic::count; ++k) {
        ShuttleBoat shuttle;
        for (int j = 0; j < 257; ++j) {
            shuttle.steer(k, ShuttleBoat::circuit * j / 257.);
            require(ShuttleBoat::laneDistance(shuttle.centre) < 1e-8, "ferry centreline");
            require(nav.engage(g, shuttle.centre) && !nav.engaged(), "parking in traffic");
        }
    }
    for (V p : {V{-21., 0., ShuttleBoat::dockZ}, g.body.pos + forward(g.body.yaw - .28) * 140.,
                g.body.pos + forward(g.body.yaw) * 140.})
        require(nav.engage(g, p) && !nav.engaged(), "rejected pier, berthed ship or shallow goal");
    auto target = g.body.pos + forward(g.body.yaw + .72) * 140.;
    require(!nav.engage(g, target), "launch hazard check");
    // A good destination does not override an immediate grounding. Put the
    // bow in the shallows at the top of the launch ramp for the first scan.
    auto* pod = g.work.find(g.work.skipper);
    pod->p = {-8., -1.85, 16.};
    require(nav.update(g).brake > .85 && nav.state == ScoutPilot::Shoal, "shoal did not stop the boat");
    for (int j = 0; j < 151; ++j)
        require(nav.update(g).brake > .85 && !nav.moving(), "unsafe restart");
}
} // namespace
int main(int argc, char** argv) {
    loadLunarStates(argv[1]);
    loadRelief(argv[1]);
    for (int i = 0; i < 3; i++) {
        Game g;
        startExercise(g, Exercise::Quad);
        if (i)
            g.changeQuad(i == 1 ? 1 : -1);
        airborne(g, g.drone.pos + forward(g.drone.yaw) * 280.);
    }
    for (std::string name : {"Shanghai", "Hong Kong", "Tokyo", "Bozeman", "Cairo", "Bangkok", "London",
                             "Sydney", "New York", "Paris"}) {
        StreetTour t;
        require(t.select(matchPlace(name).at(0), 24), "street launch");
        Game g;
        t.start(g);
        g.command(Command::Drone);
        std::cout << name << " ";
        airborne(g, g.drone.pos + forward(g.drone.yaw) * 368.);
    }
    if (argc > 2 && std::string(argv[2]) == "--all") {
        for (int j = 0; j < 100; ++j) {
            int index = (j * 53 + 61) % townSites().size();
            StreetTour tour;
            require(tour.select(index, 24), "sample");
            Game g;
            tour.start(g);
            g.command(Command::Drone);
            if (j % 3)
                g.changeQuad(j % 3 == 1 ? 1 : -1);
            std::cout << "sample " << index << " ";
            airborne(g, g.drone.pos + forward(g.drone.yaw) * 368.);
        }
    }
    water(.55);
    water(-1.);
    water(.72, true);
    hazards();
    if (argc > 2 && std::string(argv[2]) == "--all")
        passages();
}
