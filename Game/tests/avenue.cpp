#include "World.h"
#include "Districts.h"
#include <iostream>
#include <set>
#include <stdexcept>

using namespace tide;
namespace {
void check(bool ok, const char* what) {
    if (!ok)
        throw std::runtime_error(what);
}
Town siteAt(V p) {
    return district(int(floor(p.x / townPitch + .5)), int(floor((p.z - townOffset) / townPitch + .5)));
}
V inactive(9.e7, 0., 0.);
void pavement(bool all) {
    int towns = 0, counts[5] = {}, loops = 0, lights = 0, slots = 0;
    long long samples = 0;
    double minimum = 100.;
    std::set<int> known;
    for (auto& s : townSites()) {
        if (!all && s.rank < 13)
            continue;
        Town t = siteAt(s.pos);
        if (t.place < 0 || !known.insert(t.place).second)
            continue;
        int n = t.avenue.pairs;
        ++counts[n];
        if (n == 1)
            continue;
        ++towns;
        Traffic f;
        f.neighbourhood(0., 213., t.p, inactive, inactive, {}, 0., {});
        check(f.total() <= Traffic::capacity && f.localEnd() - Traffic::count <= Traffic::localCars,
              "vehicle capacity");
        std::set<uint32_t> ids;
        for (int i = Traffic::count; i < f.localEnd(); ++i) {
            check(ids.insert(f.identity(i)).second, "duplicate car");
            check(f.ordinal(i) >= 0 && f.ordinal(i) < f.routes[f.circuit(i)].active, "invalid traffic index");
        }
        int found = 0;
        for (int i = 0; i < f.used; ++i) {
            auto& lane = f.routes[i];
            if (lane.circuit < 0x4000)
                continue;
            ++found;
            ++loops;
            lights += lane.intersections;
            slots += lane.active;
            check(lane.active >= 6 && lane.intersections <= int(lane.stops.size()), "junction capacity");
            for (double d = 0.; d < lane.lap();) {
                auto a = lane.plan(d);
                bool turn = lane.nextTurn(d) < 5. || lane.nextTurn(d - 4.) < 1.;
                // Every corner on a bend and every straight on the main
                // corridor. The street streaming test covers the side roads.
                if (std::abs(t.local(a.pos).x) > 24. && !turn) {
                    d += 6.;
                    continue;
                }
                for (int front : {-1, 1})
                    for (int side : {-1, 1}) {
                        V p = a.pos + forward(a.yaw) * (front * 2.31) + right(a.yaw) * (side * 1.03);
                        auto paint = roadSample(p);
                        double margin = paint.width - std::hypot(paint.dx, paint.dz);
                        minimum = std::min(minimum, margin);
                        ++samples;
                        check(margin > .12 && !districtObstacle(p + V(0., .11, 0.), .04),
                              "vehicle corner outside roadway");
                    }
                d += turn ? .517 : 4.34;
            }
        }
        check(found == 2 * (n - 1), "missing arterial circuit");
    }
    std::cout << towns << " avenues, " << loops << " circuits, " << slots << " cars, " << lights << " stops, "
              << samples << " corner samples, minimum margin " << minimum << " m. Counts by pairs";
    for (int n : {1, 2, 3, 4})
        std::cout << " " << counts[n];
    std::cout << "\n";
    check(loops > 70 && counts[4] > 4 && counts[3] > 4 && (!all || counts[2] > 30), "avenue coverage");
}
struct Footprint {
    V p, u, v;
    bool through;
    bool overlaps(const Footprint& b) const {
        V d = p - b.p;
        if (d.Dot(d) > 25.6)
            return false;
        for (V a : {u, v, b.u, b.v}) {
            if (std::abs(d.Dot(a)) >=
                1.024 * (fabs(u.Dot(a)) + fabs(b.u.Dot(a))) + 2.31 * (fabs(v.Dot(a)) + fabs(b.v.Dot(a))))
                return false;
        }
        return true;
    }
};
void signals(bool all) {
    double minimum = 1.e8;
    int greens = 0, halts = 0, sites = 0;
    long poses = 0;
    for (auto name : {"Shanghai", "Berlin", "New Delhi", "New York", "Seoul", "Cairo", "Bangkok", "Shenzhen",
                      "Nairobi", "Beijing", "Guangzhou", "Hong Kong"}) {
        if (!all && sites >= 3)
            break;
        auto t = siteAt(townSites().at(matchPlace(name).at(0)).pos);
        Traffic f;
        double base = 5469.751;
        f.neighbourhood(0., base, t.p, inactive, inactive, {}, 0., {});
        check(t.avenue.pairs > 1 && f.used > 0 && f.localEnd() > Traffic::count,
              "no local traffic on arterial");
        ++sites;
        int moves = 0;
        for (int frame = 1; frame <= (all ? 1900 : 980); ++frame) {
            double epoch = base + .1 * frame;
            f.neighbourhood(.1, epoch, t.p, inactive, inactive, {}, 0., {});
            std::array<Footprint, Traffic::localCars> moving;
            int used = 0;
            for (int i = Traffic::count; i < f.localEnd(); ++i) {
                auto& lane = f.routes[f.circuit(i)];
                auto car = f.pose(i);
                bool through = lane.circuit >= 0x4000;
                if (through) {
                    auto dist = f.travel(i);
                    // Count crossings of the controller's stop position.
                    // Allow a car already committed under amber to clear.
                    for (int k = 0; k < lane.intersections; ++k) {
                        double last = lane.arc(dist - lane.stops[k].s);
                        if (last <= 1. && last < .1 * f.speed(i) && frame > 48) {
                            double sec = fmod(epoch + (lane.stops[k].alongX ? 24. : 0.), 48.);
                            check(sec <= 24.3 || sec >= 47.9, "crossing against red");
                            ++greens;
                            ++moves;
                        }
                    }
                    if (f.speed(i) < .1)
                        ++halts;
                    int slot = f.ordinal(i);
                    double gap = lane.arc(lane.cars[(slot + 1) % lane.active].arcLength - dist);
                    minimum = std::min(gap, minimum);
                }
                Footprint a{car.pos, right(car.yaw), forward(car.yaw), through};
                ++poses;
                for (int j = 0; j < used; ++j)
                    if (a.through || moving[j].through)
                        check(!a.overlaps(moving[j]), "junction overlap");
                moving[used++] = a;
            }
        }
        check(moves > 10, "traffic did not flow");
    }
    std::cout << sites << " cities, " << poses << " poses, " << greens << " permitted approaches, " << halts
              << " stationary samples, minimum headway " << minimum << " m\n";
    check(halts > 200 && greens > 150 && minimum > 5.1, "traffic spacing");
}
} // namespace
int main(int argc, char** argv) {
    auto root = argc > 1 ? argv[1] : "Game/data";
    loadLunarStates(root);
    loadRelief(root);
    bool all = argc > 2 && std::string(argv[2]) == "--all";
    pavement(all);
    signals(all);
}
