#include "World.h"
#include "Parking.h"
#include "Practice.h"
#include "RoadPilot.h"
#include "Landscape.h"
#include "Wharf.h"
#include "Forecourt.h"
#include "Quarters.h"
#include "Promenade.h"
#include <iostream>
#include <cstdlib>
using namespace tide;
namespace {
int attempts = 0, success = 0;
void assess(StreetMotor a) {
    Game g;
    g.stage = 2;
    g.body.pos = a.pos + V{0., 0., 3.};
    if (!g.takeWheel({a}))
        std::exit(2);
    if (!g.cycling() || g.roadSkin().drive().kg != 114. || g.runningGear().halfTrack != 0.)
        std::exit(3);
    g.step({});
    RoadPlan plan = Departure(g).plan(g.car.pos, true);
    RoadPilot pilot;
    bool engaged = pilot.engage(g, plan);
    auto cue = plan.cue(g.car.pos, forward(g.car.yaw));
    int contact = 0;
    double farthest = 0.;
    double duration = 0.;
    for (; duration < 34. && pilot.moving() && farthest < 57.; duration += tick) {
        auto c = pilot.update(g, plan);
        g.step(c);
        if (g.water.contacts)
            ++contact;
        farthest = std::max(farthest, flat(g.car.pos, a.pos));
    }
    std::cout << a.pos.x << "," << a.pos.z << " " << a.skin.name() << " " << int(a.skin.key.source) << " route "
              << plan.line.size() << " steps " << plan.departure.size() << " off " << cue.off << " entered "
              << engaged << " state " << int(pilot.state) << " reached " << farthest << " m in " << duration
              << "s contacts " << contact << " yaw " << a.yaw << " delta " << g.car.pos.x - a.pos.x << ","
              << g.car.pos.z - a.pos.z << "\n";
    ++attempts;
    if (engaged && !contact && farthest > 45. && pilot.state != RoadPilot::Blocked &&
        pilot.state != RoadPilot::Departing)
        ++success;
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    loadLunarStates(argc > 1 ? argv[1] : "Game/data");
    Esplanade::visit([&](const Esplanade::Part& p) {
        if (p.kind == Esplanade::Cycle)
            assess(cycleMotor(p.base, p.yaw));
    });
    for (const char* name : {"Hong Kong", "New York", "Shanghai"}) {
        V eye = townSites().at(matchPlace(name).front()).pos;
        int found = 0;
        for (auto& page : cityPages(eye, 1200.)) {
            for (auto& block : page->blocks) {
                V p = page->origin(block.cell);
                for (int j = 0; j < 4 && found < 4; ++j) {
                    if (!block.plots[j].storeys)
                        continue;
                    auto lot = block.lot(p, j);
                    Forecourt parking(block, j, page->edges(block.cell));
                    Fixture vehicle;
                    if (!parking.furniture(lot.id, vehicle) || vehicle.kind != FixtureKind::Cycle)
                        continue;
                    ++found;
                    assess(cycleMotor(lot.base + vehicle.pos, vehicle.quarter * pi * .5));
                }
                if (found == 4)
                    break;
            }
            if (found == 4)
                break;
        }
    }
    std::cout << success << " of " << attempts << " park manoeuvres\n";
    return success == attempts && attempts >= 32 ? 0 : 1;
}
