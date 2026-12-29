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
void water(double bearing, bool arrive) {
    Game g;
    startExercise(g, Exercise::Skiff);
    auto start = g.body;
    auto goal = start.pos + forward(start.yaw + bearing) * 140.;
    ScoutPilot nav;
    require(nav.engage(g, start.pos + V(69., 0., -11.)) != nullptr && !nav.engaged(), "allowed land target");
    require(nav.engage(g, goal) == nullptr && g.body.pos == start.pos, "boat engagement");
    double energy = g.helmPod()->drive.energy;
    int i = 0, hits = 0;
    double cross = 0., speed = 0., differential = 0.;
    for (; i < 120 * 115 && nav.moving(); i++) {
        g.step(nav.update(g));
        require(g.sailing(), "lost control");
        auto& prop = g.helmPod()->drive;
        hits += g.water.contacts;
        cross = std::max(cross, std::abs((g.body.pos - start.pos).Dot(right(start.yaw + bearing))));
        differential = std::max(differential, std::abs(prop.port - prop.starboard));
        speed = std::max(speed, g.velocity);
    }
    auto error = flat(g.body.pos, goal);
    for (int j = 0; j < 321; ++j)
        g.step(nav.update(g));
    std::cout << "Boat " << i * tick << " s, deviation " << cross << " m, v max " << speed << " m/s, miss "
              << error << " m, contacts " << hits << " state " << nav.state << "\n";
    require(!hits && energy > g.helmPod()->drive.energy && speed > 3. && differential > .25, "jets");
    if (arrive) {
        require(nav.state == ScoutPilot::Hold && error < 3.6 && std::abs(g.velocity) < 1.2, "boat arrival");
        if (bearing < -.75)
            require(cross > 8., "should steer around obstruction");
    } else
        require(nav.state == ScoutPilot::Shoal && nav.update(g).brake > .85, "unsafe passage");
    Control pilot;
    pilot.strafe = .44;
    require(nav.update(g, pilot).strafe == .44 && !nav.engaged(), "boat takeover");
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
    water(.55, true);
    water(-1., true);
    water(.72, false);
}
