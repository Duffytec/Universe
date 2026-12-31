#include "Scene.h"
#include "Forecourt.h"
#include "RoofPlant.h"
#include "Parkland.h"
#include "StreetSight.h"
#include "Practice.h"
#include "PowerWay.h"
#include "NightStreets.h"
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace tide;
namespace {
int views = 0;
size_t instances = 0, trees = 0, bounded = 0, walls = 0;
double drift = 0.;
void require(bool ok, const char* why) {
    if (!ok)
        throw std::runtime_error(why);
}
V shift(V p) {
    return {round(p.x / 4096.) * 4096., 0., round(p.z / 4096.) * 4096.};
}
void visit(Scene& s, V eye, int quality = 2, bool stream = true) {
    s.moving.origin = shift(eye);
    s.plants.clear();
    s.streets(eye, quality, stream);
    require(s.urban.origin == s.moving.origin, "wrong reference frame");
    require(s.urban.quality == quality, "stale quality");
    require(s.plants.size() == s.urban.canopy.size(), "stale canopy");
    require(length(eye - s.urban.centre) < 62.01, "worker missed fallback");
}
void verify(const Scene& s) {
    auto& a = s.urban;
    Scene reference;
    reference.moving.origin = a.origin;
    reference.streets(a.centre, a.quality, false);
    auto& b = reference.urban;
    require(b.blocks.size() == a.blocks.size() && a.parts.size() == b.parts.size() &&
                a.canopy.size() == b.canopy.size() && a.lights.size() == b.lights.size() &&
                a.bays.size() == b.bays.size() && a.roofDocks == b.roofDocks &&
                a.pages.size() == b.pages.size() && a.district.p == b.district.p,
            "different set");
    ++views;
    instances += a.parts.size();
    trees += a.canopy.size();
    auto check = [](F x, F y) {
        auto delta = x - y;
        drift = std::max(drift, std::sqrt(double(delta.Dot(delta))));
        require(drift < .00086, "rebase drift");
    };
    for (size_t k = 0; k < a.parts.size(); ++k) {
        auto left = a.parts[k], right = b.parts[k];
        check(left.center, right.center);
        left.center = right.center;
        require(!std::memcmp(&left, &right, sizeof(left)), "instance attributes");
    }
    for (size_t k = 0; k < a.blocks.size(); ++k) {
        auto& x = a.blocks[k];
        auto& y = b.blocks[k];
        require(x.first == y.first && x.count == y.count && x.center == y.center && x.radius == y.radius &&
                    x.shape == y.shape,
                "wrong visible ranges");
        if (!x.rx)
            continue;
        require(x.shape != Cable, "deformed wire in screen test");
        auto middle = x.midpoint() - a.origin, r = x.extents();
        // Independently transform all eight corners, including in a new
        // coordinate frame after a 4096 metre rebase.
        for (int j = x.first; j < x.first + x.count; ++j) {
            auto& part = a.parts[j];
            require(part.mat != float(BridgeDeck), "skewed viaduct in screen test");
            for (int corner = 0; corner < 8; ++corner) {
                F q = part.center + part.x * (corner & 1 ? .5f : -.5f) + part.y * (corner & 2 ? .5f : -.5f) +
                      part.z * (corner & 4 ? .5f : -.5f);
                require(std::abs(q.x - middle.x) <= r.x && std::abs(q.y - middle.y) <= r.y &&
                            std::abs(q.z - middle.z) <= r.z,
                        "clipped instance after rebase");
            }
            ++bounded;
        }
    }
    for (auto wall : a.walls) {
        auto& group = a.blocks.at(wall.block);
        auto& part = a.parts.at(wall.part);
        require(group.shape == Box && wall.part >= group.first && wall.part < group.first + group.count &&
                    part.mat >= Masonry && part.mat < GravelRoof && part.y.y > 4.,
                "false occluder");
        ++walls;
    }
    for (size_t k = 0; k < a.canopy.size(); ++k) {
        auto l = a.canopy[k], r = b.canopy[k];
        check(l.base, r.base);
        l.base = r.base;
        require(!std::memcmp(&l, &r, sizeof(l)), "different foliage");
    }
    for (size_t k = 0; k < a.bays.size(); ++k) {
        auto& x = a.bays[k];
        auto& y = b.bays[k];
        require(x.pos == y.pos && x.yaw == y.yaw && x.up == y.up && x.skin.key == y.skin.key &&
                    x.skin.body() == y.skin.body(),
                "parked contact drift");
    }
    for (size_t k = 0; k < a.lights.size(); ++k)
        check(a.lights[k], b.lights[k]);
    for (size_t k = 0; k < 8; ++k)
        require(std::abs(a.yard[k] - b.yard[k]) < .00086, "quay light drift");
}
void reload(const Game& before, Game& after) {
    const auto file =
        std::filesystem::temp_directory_path() /
        ("tide-reload-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp");

    bool ok = before.save(file) && after.load(file);
    std::filesystem::remove(file);
    require(ok, "city fixture round trip");
}
void saveRecovery(V rail, V deck) {
    Scene street;
    visit(street, {33987.63, 5.984, -46248.797}, 1, false);
    int cars = 0;
    for (auto& parked : street.urban.bays) {
        if (!parked.skin.key.bay() || length(parked.pos - street.urban.centre) > 106.)
            continue;
        V p = parked.pos;
        if (!inNewStreetFixture(p, 0.))
            continue;
        Game g, restored;
        startExercise(g, Exercise::Arcades);
        g.body.pos = g.car.pos = p;
        g.mode = Mode::Car;
        g.streetSpeed = {1., 0., 0.};
        g.velocity = 4.;
        reload(g, restored);
        require(!cityObstacle(restored.car.pos, 1.15) && !cityObstacle(restored.body.pos, .32),
                "parking recovery");
        require(flat(p, restored.car.pos) < 13. && flat(p, restored.body.pos) < 13. && restored.velocity == 0.,
                "vehicle moved away");
        ++cars;
        break;
    }
    require(cars, "no low-rise parking at test site");
    size_t used = 0;
    for (const auto& bay : street.urban.bays) {
        if (length(bay.pos - street.urban.centre) > 130. || !bay.skin.key.bay())
            continue;
        Game g;
        g.body.pos = bay.pos + V{0., 0., 3.};
        auto hit = g.aimVehicle(street.urban.bays, bay.centre() + V{0., 8., 0.}, {0., -1., 0.});
        require(hit && hit.unit.skin.key == bay.skin.key && g.takeWheel(hit), "aimed parked vehicle");
        require(!cityObstacle(bay.pos, .22, &g.traffic.fleet), "parked collision remained");
        Game loaded;
        reload(g, loaded);
        require(flat(g.car.pos, loaded.car.pos) < .01 && loaded.traffic.fleet.aboard,
                "reload moved occupied bay");
        street.update(g, true);
        street.showBays(g.traffic.fleet);
        auto index = size_t(&bay - street.urban.bays.data());
        require(street.stalls.empty[index], "duplicate parked instance");
        Game copy = g;
        double distance = 0.;
        for (int d : {1, -1}) {
            copy = g;
            Control in;
            in.move = d;
            for (int i = 0; i < 172; ++i)
                copy.step(in);
            distance = std::max(distance, flat(copy.car.pos, bay.pos));
        }
        require(distance > .94, "claimed car stuck inside bay");
        ++used;
    }
    std::cout << used << " parked cars evacuated\n";
    require(used > 0, "no transferable bay");
    // Check infill car spaces in two distant projections. A save from
    // vacant land must move once, a valid spot in the same cell must stay.
    int recoveries = 0;
    for (const char* name : {"New York", "Hong Kong"}) {
        auto site = townSites().at(matchPlace(name).front()).pos;
        int found = 0;
        for (auto& page : cityPages(site, 1700.)) {
            for (size_t j = page->primary(); j < page->blocks.size(); ++j) {
                const auto& q = page->blocks[j];
                V base = page->origin(q.cell);
                for (int i = 0; i < 4; ++i) {
                    if (q.plots[i].storeys <= 4)
                        continue;
                    auto lot = q.lot(base, i);
                    Forecourt access(q, i, page->edges(q.cell));
                    Fixture car;
                    V normal;
                    if (!access.park(base, lot.id, car, normal))
                        continue;
                    V front = car.pos + access.outward * 4.51;
                    front.y = earthFloor(front.x, front.z);
                    require(!inNewStreetFixture(front, .32) && !districtObstacle(front, .32),
                            "unobstructed forecourt");
                    Game saved, restored, twice;
                    startExercise(saved, Exercise::Arcades);
                    saved.body.pos = front;
                    saved.car.pos = car.pos;
                    saved.mode = Mode::Car;
                    saved.velocity = 3.;
                    saved.streetSpeed = {1., 0., 0.};
                    reload(saved, restored);
                    require(flat(car.pos, restored.car.pos) > .5 && flat(car.pos, restored.car.pos) < 13. &&
                                !cityObstacle(restored.car.pos, 1.15) && restored.velocity == 0. &&
                                restored.streetSpeed == V{} && length(restored.body.pos - front) < .00001,
                            "infill car or clear pedestrian");
                    reload(restored, twice);
                    require(length(restored.car.pos - twice.car.pos) < .00001 &&
                                length(twice.body.pos - front) < .00001,
                            "repeated car recovery");
                    ++found;
                }
            }
        }
        require(found > 0, "missing new parking spaces");
        recoveries += found;
    }
    std::cout << "Recovered from " << recoveries
              << " infill cars, clear foot positions and second loads unchanged\n";
    // A position saved on a vacant site can be inside a courtyard wing
    // after an update. Round-trip an obstructed and a clear position
    // using the same save path that restores regular play.
    int restoredBlocks = 0;
    for (const char* name : {"Shanghai", "Quito"}) {
        auto p = townSites().at(matchPlace(name).front()).pos;
        for (auto& page : cityPages(p, 2260.)) {
            if (!page->infill)
                continue;
            const auto& block = page->blocks[page->primary()];
            require(page->added(block.cell), "courtyard identity");
            auto lot = block.lot(page->origin(block.cell), 0);
            Game saved, recovered, clean;
            startExercise(saved, Exercise::Arcades);
            saved.body.pos = saved.car.pos = lot.base;
            saved.drone.pos = lot.base + V{0., 1.9, 0.};
            saved.quad.start(saved.drone);
            saved.mode = Mode::Drone;
            double clock = saved.earth;
            require(inNewStreetFixture(lot.base, 0.), "missing infill contact");
            reload(saved, recovered);
            require(!cityObstacle(recovered.car.pos, 1.15) && !cityObstacle(recovered.body.pos, .32) &&
                        flat(lot.base, recovered.car.pos) <= 32.001 &&
                        flat(lot.base, recovered.body.pos) <= 32.001 &&
                        recovered.drone.pos.y >= lot.base.y + lot.size.y &&
                        flat(recovered.drone.pos, saved.drone.pos) < .001 &&
                        !cityObstacle(recovered.drone.pos, recovered.quad.spec().clearance) &&
                        recovered.earth == clock,
                    "restore from new wing");
            reload(recovered, clean);
            require(length(clean.body.pos - recovered.body.pos) < .00001 &&
                        length(clean.car.pos - recovered.car.pos) < .00001 &&
                        length(clean.drone.pos - recovered.drone.pos) < .00001,
                    "courtyard recovery applied twice");
            ++restoredBlocks;
            break;
        }
    }
    require(restoredBlocks == 2, "urban and hillside restore coverage");

    // A drone saved on a former office roof must reach the new one.
    // Test all five-bit extension codes including the highest level.
    unsigned bands = 0;
    V highSite = townSites().at(matchPlace("Shanghai").front()).pos;
    for (auto& page : cityPages(highSite, 3900.)) {
        for (auto& q : page->blocks)
            for (int n = 0; n < 4; ++n) {
                auto plot = q.plots[n];
                if (!plot.highOffice())
                    continue;
                unsigned bit = 1u << (plot.storeys - 29);
                if (bands & bit || (bit == 4 && plot.levels() < 55))
                    continue;
                auto lot = q.lot(page->origin(q.cell), n);
                Game saved, restored, twice;
                startExercise(saved, Exercise::Arcades);
                saved.drone.pos = lot.base + V{0., 33., 0.};
                saved.quad.start(saved.drone);
                saved.mode = Mode::Drone;
                reload(saved, restored);
                V now = restored.drone.pos;
                require(flat(now, saved.drone.pos) < .001 && now.y >= lot.base.y + lot.size.y &&
                            !districtObstacle(now, restored.quad.spec().clearance) &&
                            length(restored.body.pos - saved.body.pos) < .00001 &&
                            restored.earth == saved.earth,
                        "higher office recovery");
                reload(restored, twice);
                require(length(twice.drone.pos - now) < .00001, "higher office recovered twice");
                bands |= bit;
            }
    }
    require(bands == 7, "test city missing tall office bands");

    Game g, safe, again;
    startExercise(g, Exercise::Arcades);
    g.mode = Mode::Drone;
    g.drone.pos = rail;
    g.quad.start(g.drone);
    reload(g, safe);
    require(safe.drone.pos.y > rail.y && !cityObstacle(safe.drone.pos, safe.quad.spec().clearance),
            "saved drone in rail");
    g.drone.pos = deck + V(0., g.quad.spec().skids + .002, 0.);
    g.quad.start(g.drone);
    reload(g, again);
    require(length(g.drone.pos - again.drone.pos) < .00001 && length(g.body.pos - again.body.pos) < .00001 &&
                length(g.car.pos - again.car.pos) < .00001,
            "unobstructed save changed");
}
void checkParks() {
    Scene s;
    auto wide = [](F p) { return V{p.x, p.y, p.z}; };
    int slides = 0, hoops = 0, flights = 0;
    for (int n : {2, 10, 18}) {
        Game walker;
        startExercise(walker, Exercise::Backstreet, n);
        auto eye = walker.body.pos;
        for (int quality : {0, 1, 2}) {
            visit(s, eye, quality, false);
            auto& cache = s.urban;
            int nearby = 0;
            for (auto& b : cache.blocks) {
                if (b.shape != GardenSlide && b.shape != GardenHoop)
                    continue;
                for (int k = 0; k < b.count; ++k) {
                    auto& a = cache.parts[b.first + k];
                    auto& info = stock(Shape(b.shape));
                    auto place = [&](V q) {
                        V d = q - info.centre;
                        return cache.origin + wide(a.center) + wide(a.x) * (d.x / info.span.x) +
                               wide(a.y) * (d.y / info.span.y) + wide(a.z) * (d.z / info.span.z);
                    };
                    if (flat(place({}), eye) < 30.)
                        ++nearby;
                    if (b.shape == GardenSlide) {
                        ++slides;
                        require(cityObstacle(place({-3.76, 1., .60}), .036),
                                "swing base misses rendered frame");
                        V p = place({-2., 1., .6});
                        require(std::abs(cityCeiling(p, .038) - p.y - 1.366) < .003, "swing bar misses");
                        require(cityObstacle(place({2.4, 1., -.606}), .071), "chute misses");
                    } else {
                        ++hoops;
                        V p = place({0., 1.61, -2.176});
                        require(!cityObstacle(p, .26) && std::abs(cityCeiling(p, .018) - p.y - .989) < .003,
                                "room below net");
                        require(cityObstacle(place({.67, 3.42, -1.794}), .02), "backboard misses");
                        if (flights < 3) {
                            for (int model = 0; model < 3; ++model) {
                                Game g;
                                g.mode = Mode::Drone;
                                g.quad.type = Quad::Platform(model);
                                g.drone.pos = p;
                                g.quad.start(g.drone);
                                g.quad.velocity = {0., 12., 0.};
                                double impact = 0., rise = 0.;
                                for (int j = 0; j < 24; ++j) {
                                    g.flyQuad({}, tick);
                                    impact = std::max(impact, g.quad.impact);
                                    rise = std::max(rise, g.drone.pos.y - p.y);
                                }
                                if (impact < .06 || rise > .991)
                                    std::cerr << "court " << model << " " << impact << " " << rise << "\n";
                                require(impact > .06 && rise < .991, "drone crossed hoop");
                                ++flights;
                            }
                        }
                    }
                }
            }
            if (n != 18)
                require(nearby, "invisible playground");
        }
    }
    std::cout << slides << " slide transforms, " << hoops << " hoop transforms and " << flights
              << " overhead strikes\n";
    require(slides >= 3 && hoops >= 3 && flights == 3, "no park contacts");
}
void checkDistribution() {
    unsigned total = 0, posts = 0, flights = 0;
    auto wide = [](F p) { return V{p.x, p.y, p.z}; };
    Scene s;
    for (V eye :
         {V{32740.11, 8., -47266.3}, V{-1242532.11, 10., -2635978.3}, V{5135997.7, 154., -6655899.89}}) {
        for (int quality : {0, 1, 2}) {
            visit(s, eye, quality, false);
            auto& cache = s.urban;
            int here = 0;
            for (auto& block : cache.blocks)
                if (block.shape == GridMast || block.shape == Cable) {
                    for (int i = 0; i < block.count; ++i) {
                        auto& item = cache.parts[block.first + i];
                        V c = cache.origin + wide(item.center), a = wide(item.x), drop = wide(item.y),
                          diameter = wide(item.z);
                        if (block.shape == GridMast) {
                            auto& m = stock(GridMast);
                            V p = c - a * (m.centre.x / m.span.x) - diameter * (m.centre.z / m.span.z);
                            require(cityObstacle(p + V{0., 4.1, 0.}, .022), "rendered mast not solid");
                            ++posts;
                            continue;
                        }
                        auto centre = c - drop;
                        V normal = unit(diameter);
                        require(strikeWire(centre + normal * .129, centre - normal * .129, .062, .033).depth >
                                    .13,
                                "wire separation after rebase");
                        ++total;
                        ++here;
                        if (length(diameter) < .08 || length(a) < 33. || flights >= 9)
                            continue;
                        for (V axis : {normal, V{0., 1., 0.}, V{0., -1., 0.}}) {
                            for (int model = 0; model < 3; ++model) {
                                Game g;
                                g.mode = Mode::Drone;
                                g.quad.type = Quad::Platform(model);
                                g.drone.pos = centre + axis * (g.quad.spec().clearance + .39);
                                g.quad.start(g.drone);
                                g.quad.velocity = axis * (-21.6);
                                double gap = 9., impact = 0.;
                                for (int frame = 0; frame < 12; ++frame) {
                                    g.flyQuad({}, tick);
                                    gap = std::min(gap, (g.drone.pos - centre).Dot(axis));
                                    impact = std::max(impact, g.quad.impact);
                                }
                                if (gap < .014 || impact < .12)
                                    std::cerr << model << " gap " << gap << " impact " << impact << " axis "
                                              << axis.x << "," << axis.y << "," << axis.z << "\n";
                                require(gap > .014 && impact > .12, "quad passed through a live span");
                                ++flights;
                            }
                        }
                    }
                }
            require(here != 0, "no visible service on this street");
        }
    }
    require(total > 28 && posts > 10 && flights == 9, "wire trials incomplete");
    std::cout << posts << " masts, " << total << " wire transforms, " << flights << " rotor contacts\n";
}
void checkParkland() {
    V site{33552., 0., -46448.};
    Scene s;
    int found = 0;
    for (auto& page : cityPages(site, 1.))
        for (int i = 0; i < 1024; ++i) {
            if (!page->park(i) || page->origin(i) != site)
                continue;
            Parkland park(*page, i);
            Parkland::Rest a;
            require(park.kind == Parkland::Avenue && park.rest(1, a) && a.waste, "missing avenue");
            Game g, restored, again;
            startExercise(g, Exercise::Arcades);
            g.body.pos = a.p;
            g.mode = Mode::Foot;
            reload(g, restored);
            require(!cityObstacle(restored.body.pos, .32) && flat(restored.body.pos, a.p) < 2.,
                    "park seat recovery");
            reload(restored, again);
            require(length(restored.body.pos - again.body.pos) < .0001, "seat recovery applied twice");
            for (int quality : {0, 1, 2}) {
                visit(s, park.path(1, .76) + V(0., 1.71, 0.), quality, false);
                auto& cache = s.urban;
                auto world = [&](F p) { return cache.origin + V{p.x, p.y, p.z}; };
                int bench = 0, bin = 0, lamp = 0, light = 0;
                for (auto& group : cache.blocks)
                    for (int j = 0; j < group.count; ++j) {
                        auto& inst = cache.parts[group.first + j];
                        V p = world(inst.center);
                        if (group.shape == StreetBench && length(p - a.p - stock(StreetBench).centre) < .001)
                            ++bench;
                        if (group.shape == StreetBin && length(p - a.bin - stock(StreetBin).centre) < .001)
                            ++bin;
                        if (group.shape == Box && inst.mat == float(StreetLED) &&
                            length(p - a.post - V{0., 3.147, 0.}) < .001)
                            ++lamp;
                    }
                for (auto p : cache.lights)
                    if (length(world(p) - a.post - V{0., 3.112, 0.}) < .001)
                        ++light;
                require(bench == 1 && bin == 1 && lamp == 1 && light == 1, "park models or lights");
                int stems = 0;
                for (int j = 0; j < Parkland::count; ++j)
                    for (int k = 0; k < Parkland::count; ++k) {
                        Parkland::Tree t;
                        if (!park.tree(k, j, t) || !t.ground())
                            continue;
                        V root = t.p - V(0., t.h * .031, 0.);
                        int matches = 0;
                        for (auto& item : cache.canopy)
                            if (length(world(item.base) - root) < .001 && std::abs(item.h - t.h) < .0001)
                                ++matches;
                        require(matches == 1, "trunk/mesh disagreement");
                        ++stems;
                    }
                require(stems >= 15, "empty park");
                ++found;
            }
        }
    require(found == 3, "avenue address");
}
void checkPlant() {
    // Existing flat roofs from the world survey. Cover the five compact
    // meshes as well as both instanced banks. No test-only buildings.
    const struct Roof {
        V centre;
        uint32_t id;
        RoofPlant::Kind kind;
    } roofs[] = {{{34585., 57., -46762.}, 2150495320u, RoofPlant::Tank},
                 {{341503., 30., 1694439.}, 2451855853u, RoofPlant::Dish},
                 {{5144007., 52., -6654485.}, 3226345419u, RoofPlant::Cooler},
                 {{8500352., 83., -3800364.}, 4180562426u, RoofPlant::AirHandler},
                 {{34235., 36., -46758.}, 2765818796u, RoofPlant::Flue},
                 {{8500063., 105., -3800161.}, 3445720765u, RoofPlant::Solar},
                 {{34701., 86., -46655.}, 186375787u, RoofPlant::Fans}};
    Scene s;
    unsigned matches = 0, contacts = 0;
    for (auto& entry : roofs) {
        Parcel lot{};
        for (auto& page : cityPages(entry.centre, 64.))
            for (auto& block : page->blocks)
                for (int k = 0; k < 4; ++k)
                    if (block.plots[k].storeys && block.address(k) == entry.id)
                        lot = block.lot(page->origin(block.cell), k);
        require(lot.id == entry.id, "missing rooftop");
        auto group = structure(lot);
        auto& top = group.masses[group.walls - 1];
        RoofPlant plant(lot, top);
        require(plant.kind == entry.kind && plant.count > 0, "missing plant");
        if (entry.kind < RoofPlant::Solar) {
            auto span = stock(Shape(RoofTanks + int(plant.kind))).span;
            auto d = plant.size - span;
            require(std::min({d.x, d.y, d.z}) >= -.00001 && std::max({d.x, d.y, d.z}) < .0101,
                    "mesh clearance");
        }
        V edge = lot.base + top.base + V(.5 * top.size.x - .125, top.size.y + .122, .15);
        require(cityObstacle(edge, .012) && std::abs(citySupport(edge + V(0., 1., 0.)) - lot.base.y -
                                                     lot.size.y - RoofPlant::coping(lot)) < .001,
                "missing parapet");
        for (int i = 0; i < plant.count; ++i) {
            V p = lot.base + plant.anchor(i);
            V inside = p + V(0., plant.size.y * .71, 0.);
            V clear = p + V(0., plant.size.y + .093, 0.);
            require(cityObstacle(inside, .041) && inNewStreetFixture(inside, .041), "missed plant");
            require(std::abs(citySupport(clear) - p.y - plant.size.y) < .003 && !cityObstacle(clear, .041) &&
                        !inNewStreetFixture(clear, .041),
                    "roof blocked above plant");
            Game saved, restored, again;
            startExercise(saved, Exercise::Arcades);
            saved.drone.pos = inside;
            saved.quad.start(saved.drone);
            saved.mode = Mode::Drone;
            reload(saved, restored);
            double deck = p.y + plant.size.y + saved.quad.spec().skids;
            require(flat(inside, restored.drone.pos) < .00001 && std::abs(restored.drone.pos.y - deck) < .002 &&
                        !cityObstacle(restored.drone.pos, restored.quad.spec().clearance) &&
                        restored.quad.altitude == restored.drone.pos.y && saved.earth == restored.earth,
                    "drone embedded after equipment recovery");
            reload(restored, again);
            require(length(again.drone.pos - restored.drone.pos) < .00001, "roof recovery applied twice");
            ++contacts;
        }
        for (int quality : {0, 1, 2}) {
            // Start the low-detail cache before the aircraft climbs.
            auto focus = entry.centre + V{2., 8., 6.};
            if (!quality)
                focus = lot.base + V{0., lot.size.y - 55., top.size.z * .5 + 6.};
            visit(s, focus, quality, false);
            auto& cache = s.urban;
            int count = 0;
            for (auto& section : cache.blocks) {
                bool shared = plant.kind < RoofPlant::Solar;
                if (section.shape != (shared ? Shape(RoofTanks + int(plant.kind)) : Box))
                    continue;
                for (int i = 0; i < section.count; ++i) {
                    auto& p = cache.parts[section.first + i];
                    if (!shared && p.mat != (plant.kind == RoofPlant::Solar ? RoofPanel : Weatherboard))
                        continue;
                    V centre = cache.origin + V{p.center.x, p.center.y, p.center.z};
                    for (int j = 0; j < plant.count; ++j) {
                        V anchor = lot.base + plant.anchor(j);
                        if (flat(centre, anchor) < .001 &&
                            std::abs(centre.y - anchor.y - plant.size.y * .5) < .051)
                            ++count;
                    }
                }
            }
            require(count == plant.count, "plant/physics disagreement");
            matches += unsigned(count);
        }
    }
    // The centre panels on a factory used to jump sideways when the
    // renderer reduced five skylights to two. Check both ranges.
    V at{8500265., 63.65, -3800650.};
    Parcel shed{};
    for (auto& page : cityPages(at, 64.))
        for (auto& block : page->blocks)
            for (int k = 0; k < 4; ++k)
                if (block.plots[k].storeys && block.address(k) == 3194000804u)
                    shed = block.lot(page->origin(block.cell), k);
    require(shed.id && shed.use == Use::Works && RoofPlant::flatRoof(shed), "missing hall");
    RoofPlant::Factory plant(shed.size);
    int recovered = 0;
    for (int quality : {0, 1, 2})
        for (double distance : {1., 184.}) {
            visit(s, at + V{distance, distance < 2. ? -12. : 12., 0.}, quality, false);
            auto& cache = s.urban;
            int found = 0;
            for (auto& group : cache.blocks)
                if (group.shape == Box)
                    for (int i = 0; i < group.count; ++i) {
                        auto& part = cache.parts[group.first + i];
                        if (part.mat != RoofPanel)
                            continue;
                        V centre = cache.origin + V{part.center.x, part.center.y, part.center.z};
                        for (int j = 0; j < plant.strips; ++j) {
                            V panel = shed.base + plant.light(j) + V(0., .255, 0.);
                            if (length(panel - centre) > .001)
                                continue;
                            require(cityObstacle(centre, .03) &&
                                        std::abs(citySupport(centre) - centre.y - .039) < .001,
                                    "light without contact");
                            ++found;
                        }
                    }
            require(found == plant.strips, "skylights moved with LOD");
            recovered += found;
            for (int sign : {-1, 1}) {
                V p = shed.base + plant.fan(sign) + V(0., .352, 0.);
                require(cityObstacle(p, .01) && inNewStreetFixture(p, .01), "missing roof fan");
            }
        }
    std::cout << recovered << " skylight transforms\n";
    std::cout << matches << " plant transforms, " << contacts << " clearance checks and " << std::size(roofs)
              << " parapets\n";
}
void checkDocks() {
    auto wide = [](F p) { return V{p.x, p.y, p.z}; };
    Scene s;
    int stations = 0, panels = 0, landed = 0;
    for (V city : {V{32474., 34., -47126.}, V{-1243368., 21., -2634869.}, V{336542., 76., 1691802.}}) {
        for (int quality : {0, 1, 2}) {
            visit(s, city, quality, false);
            auto& cache = s.urban;
            int local = 0;
            for (auto& block : cache.blocks)
                if (block.shape == Box || block.shape == Helio) {
                    for (int i = 0; i < block.count; ++i) {
                        auto& part = cache.parts[block.first + i];
                        V c = wide(part.center) + cache.origin;
                        if (block.shape == Helio) {
                            require(quality > 0 && cityObstacle(c, .13), "absent PV contact");
                            require(std::abs(citySupport(c + V{0., 1., 0.}) - c.y - .5 * part.y.y) < .002,
                                    "PV support altitude");
                            ++panels;
                            continue;
                        }
                        if (part.mat != Dock)
                            continue;
                        V pad;
                        int slot = roofCharger(c, pad);
                        require(slot >= 12 && slot < 99 && flat(pad, c) < .001 && std::abs(pad.y - c.y) < .002,
                                "district dock transform");
                        if (flat(pad, city) < 120.)
                            require(std::find(cache.roofDocks.begin(), cache.roofDocks.end(), pad) !=
                                        cache.roofDocks.end(),
                                    "missing approach beacon");
                        require(std::abs(citySupport(c + V{0., 3., 0.}) - pad.y) < .002, "dock support");
                        ++stations;
                        ++local;
                        if (landed >= 3 || landed != quality)
                            continue;
                        Game g;
                        startExercise(g, Exercise::Rooftops);
                        g.drone.pos = pad + V{.402, 1.1, -.177};
                        g.quad.type = Quad::Platform(landed);
                        g.quad.start(g.drone);
                        g.quad.select(Quad::Rates, g.drone);
                        Control descend;
                        descend.collective = .08;
                        for (int k = 0; k < 243; ++k)
                            g.flyQuad(descend, tick);
                        require(g.quadTouchdown() && !g.chargingQuad(), "district touchdown before disarm");
                        g.droneCharge = 27.;
                        g.switchMotors();
                        for (int k = 0; k < 289; ++k)
                            g.flyQuad({}, tick);
                        require(g.chargingQuad() && g.droneCharge > 39., "roof supply");
                        const auto file =
                            std::filesystem::temp_directory_path() /
                            ("tide-roof-" +
                             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
                             ".tmp");
                        Game other;
                        bool ok = g.save(file) && other.load(file);
                        std::filesystem::remove(file);
                        require(ok && other.chargingQuad() && flat(g.drone.pos, other.drone.pos) < .002,
                                "save on live dock");
                        g.drone.pos.x = pad.x + 1.15;
                        require(!g.chargingQuad(), "recharge outside bullseye");
                        g.switchMotors();
                        require(!g.quad.stopped, "motor restart on deck");
                        ++landed;
                    }
                }
            require(local != 0, "docks missing on low or high preset");
        }
    }
    require(stations > 12 && panels >= 3 && panels % 3 == 0 && landed == 3, "incomplete dock trials");
    std::cout << stations << " rooftop rings, " << panels << " panel contacts and " << landed
              << " charging flights\n";
}
void checkLettering() {
    Scene scene;
    unsigned boards = 0, blades = 0, lit = 0, rightToLeft = 0, upright = 0;
    auto wide = [](F v) { return V(v.x, v.y, v.z); };
    auto half = [](const Instance& i) {
        auto mag = [](F v) { return V(std::abs(v.x), std::abs(v.y), std::abs(v.z)); };
        return (mag(i.x) + mag(i.y) + mag(i.z)) * .5;
    };
    // Check final instance buffers, including the sign's exposed face and
    // the bracket pair. Construct a new cell at all three detail settings.
    for (V eye : {V{32356., 4., -46568.}, V{34477., 6., -46918.}, V{5135236., 191., -6658195.},
                  V{6040786., 147., -3272603.}, V{336536., 11., 1693511.}}) {
        for (int quality : {0, 1, 2}) {
            visit(scene, eye, quality, false);
            auto& city = scene.urban;
            for (auto& i : city.parts) {
                if (int(i.mat + .5f) != Fascia)
                    continue;
                ++boards;
                unsigned code = unsigned((i.mat - 56.f) * 65536 + .5);
                unsigned region = (code >> 3) & 15u, style = (code >> 10) & 7u;
                if (style >= 3 && style <= 6)
                    ++lit;
                if (region == 8)
                    ++rightToLeft;
                if (!(code & 8192u))
                    continue;
                ++blades;
                upright += region == 1;
                require(quality > 0 && i.y.y > .48 && (i.y.y > 1.) == (region == 1), "blade detail");
                auto a = wide(i.center), r = half(i);
                unsigned bracket = 0;
                bool matching = false;
                for (auto& b : city.parts) {
                    if (&b == &i)
                        continue;
                    V d = wide(b.center) - a;
                    if (std::abs(d.x) > 10. || std::abs(d.y) > 5. || std::abs(d.z) > 10.)
                        continue;
                    if (int(b.mat + .5f) == Fascia) {
                        unsigned mate = unsigned((b.mat - 56.f) * 65536 + .5);
                        if ((mate & 0x23ffu) == (code & 0x3ffu) && std::abs(wide(i.z).Dot(wide(b.z))) < .001)
                            matching = true;
                    }
                    V radii = r + half(b);
                    if (std::abs(d.x) + .004 < radii.x && std::abs(d.y) + .004 < radii.y &&
                        std::abs(d.z) + .004 < radii.z) {
                        require(b.mat == Metal && std::abs(b.y.y - .096) < .001, "sign through fixture");
                        ++bracket;
                    }
                }
                require(bracket == 1 && matching, "unmounted or mismatched shop sign");
            }
        }
    }
    std::cout << boards << " fascias, " << blades << " matched blades, " << upright << " vertical, " << lit
              << " neon, " << rightToLeft << " Arabic\n";
    require(boards > 40 && lit > 5 && blades > 5 && rightToLeft && upright, "missing shop signs");
}
void checkFittings() {
    // Start at the rendered transform, not at the procedural collision
    // shape. A missing batch, the wrong face or a flipped bay must fail.
    Scene s;
    unsigned seen[4]{}, sides = 0, contacts = 0, flights = 0;
    auto wide = [](F v) { return V(v.x, v.y, v.z); };
    for (V pos : {V{32356., 4., -46568.}, V{-1242926., 5., -2637627.}, V{336676., 17., 1691692.},
                  V{31743., 5., -45924.}}) {
        for (int quality : {0, 1, 2}) {
            visit(s, pos, quality, false);
            auto previous = contacts;
            const auto& city = s.urban;
            for (auto& block : city.blocks) {
                if (block.shape < WindowCooler || block.shape > WindowPlant)
                    continue;
                unsigned k = unsigned(block.shape - WindowCooler);
                auto& model = stock(block.shape);
                for (int i = 0; i < block.count; ++i) {
                    auto& part = city.parts[block.first + i];
                    V x = wide(part.x) / model.span.x, y = wide(part.y) / model.span.y,
                      z = wide(part.z) / model.span.z;
                    V base = wide(part.center) + city.origin - x * model.centre.x - y * model.centre.y -
                             z * model.centre.z;
                    auto at = [&](double u, double h, double w) { return base + x * u + y * h - z * w; };
                    int side = z.x > .5 ? 0 : z.x < -.5 ? 1 : z.z > .5 ? 2 : 3;
                    sides |= 1u << side;
                    ++seen[k];
                    V target[] = {at(-1.42, .54, .211), at(.0, 1.36, .62), at(1.38, .65, 1.29),
                                  at(.46, .745, .29)};
                    require(cityObstacle(target[k], .003), "rendered window fitting missed");
                    ++contacts;
                    if (k != 2)
                        continue;
                    // The canopy over a lower window can project 77 cm.
                    // Approach the slab ahead of it and behind the railing.
                    V bottom = at(1.35, 0., 1.017), deck = at(1.35, .22, 1.017);
                    V below = bottom - V(0., .31, 0.);
                    require(!cityObstacle(below, .03), "solid under balcony");
                    require(std::abs(cityCeiling(below, .01) - bottom.y) < .001, "missing underside");
                    require(citySupport(below) < below.y, "support through balcony");
                    require(std::abs(citySupport(deck) - deck.y) < .001, "missing deck");
                    require(!cityObstacle(deck + V(0., .154, 0.), .082), "closed balcony");
                    if (!flights)
                        saveRecovery(target[k], at(1.35, .22, .656));
                    if (flights < 3) {
                        Game game;
                        game.mode = Mode::Drone;
                        game.drone.pos = below;
                        game.quad.type = Quad::Platform(flights);
                        game.quad.start(game.drone);
                        game.quad.velocity = {0., 4.5, 0.};
                        double peak = -1.e5;
                        for (int frame = 0; frame < 18; ++frame) {
                            game.flyQuad({}, tick);
                            peak = std::max(peak, game.drone.pos.y);
                        }
                        require(peak > below.y + .081 && peak < bottom.y && game.quad.impact > .0,
                                "rotor/soffit response");
                        // Approach the front rail horizontally and descend
                        // into the open half of the same bay from above.
                        auto& d = game.quad;
                        V rail = at(1.15, .617, 1.315);
                        game.drone.pos = rail - z * (d.spec().clearance + .16);
                        d.start(game.drone);
                        d.velocity = z * 4.;
                        for (int frame = 0; frame < 12; ++frame)
                            game.flyQuad({}, tick);
                        require((rail - game.drone.pos).Dot(z) >= d.spec().clearance - .001 && d.impact > .0,
                                "rail clearance");
                        V pad = at(1.35, .22, .656);
                        game.drone.pos = pad + V(0., d.spec().skids + .31, 0.);
                        d.start(game.drone);
                        d.velocity = {0., -3.1, 0.};
                        double low = 1.e6;
                        for (int frame = 0; frame < 21; ++frame) {
                            game.flyQuad({}, tick);
                            low = std::min(low, game.drone.pos.y - pad.y);
                        }
                        require(low >= d.spec().skids - .007 && low < d.spec().skids + .01 && d.impact > .0,
                                "balcony deck descent");
                        ++flights;
                    }
                }
            }
            require(contacts > previous, "empty fitting list");
        }
    }
    for (unsigned n : seen)
        require(n > 0, "missing fitting type");
    require(sides == 15 && flights == 3, "insufficient contact coverage");
    std::cout << contacts << " fittings, " << flights << " underside, rail and landing runs\n";
}
// Even sub-pixel gaps, a roofline or a nearer car invalidate a column.
// Exercise these deliberately, including high latitudes after a rebase.
void checkSight() {
    struct Camera {
        bool spherical = false;
        V pos{0., 1.77, 0.}, x{1., 0., 0.}, y{0., 1., 0.}, z{0., 0., -1.};
        double sx = 1., sy = .625;
        bool visible(V, double) const { return true; }
    } view;
    using C = StreetSight;
    C c;
    for (V p : {V{}, V{10940416., 0., -9236480.}}) {
        view.pos = p + V{0., 1.77, 0.};
        Scene::Urban city;
        city.origin = p;
        auto face = [&](double x, double w) {
            city.walls.push_back({int(city.blocks.size()), int(city.parts.size())});
            city.blocks.push_back({p + V{x, 4., -18.}, 20., int(city.parts.size()), 1, Box});
            city.parts.push_back({F(float(x), 4.f, -18.f), F(float(w), 0.f, 0.f), F(0.f, 8.f, 0.f),
                                  F(0.f, 0.f, 3.f), F(1.f), float(Masonry)});
        };
        auto target = [&](double x, double y, double z) {
            return StreetBlock{p + V{x, y, z}, 4., 0, 1, Box, 0, 0, 0, 16, 16, 16};
        };
        auto far = target(0, 3., -70.);
        c.prepare(city, view);
        require(c.test(far) == C::Draw && c.test(target(60, 3, -25)) == C::Outside &&
                    c.test(target(0, 3, 40)) == C::Outside,
                "empty street frustum");
        face(0., 20.);
        c.prepare(city, view);
        require(c.test(far) == C::Hidden, "building behind solid facade");
        require(c.test(target(0, 2, -8)) == C::Draw && c.test(target(0, 3, -17)) == C::Draw,
                "car in front of wall");
        require(c.test(target(0, 27, -70)) == C::Draw && c.test(target(44, 3, -70)) == C::Draw,
                "exposed roof or wall edge");
        require(c.test(target(0, -6, -70)) == C::Draw, "below clip plane");
        auto exempt = far;
        exempt.rx = 0;
        require(c.test(exempt) == C::Draw, "shader deformation was clipped");
        view.spherical = true;
        c.prepare(city, view);
        require(c.test(far) == C::Draw && c.test(target(60, 3, -25)) == C::Draw, "wide lens skipped geometry");
        view.spherical = false;
        view.pos.y = 9.;
        c.prepare(city, view);
        require(c.test(far) == C::Draw, "looking over wall");
        view.pos.y = 1.77;
        city.walls.clear();
        face(-5.003, 10.);
        face(5.003, 10.);
        c.prepare(city, view);
        require(c.test(far) == C::Draw && c.test(target(21, 3, -70)) == C::Hidden, "alley not preserved");
        // Move both faces near the eye. A partly clipped face cannot occlude.
        for (auto& a : city.parts)
            a.center.z = -1.68f;
        c.prepare(city, view);
        require(c.test(target(21, 3, -70)) == C::Draw, "near clip ambiguity");
    }
}
void checkStreetGlow() {
    using N = NightStreets;
    static_assert(N::cells == 144 * 1024);
    require(N::power(.17767) == 0.f && N::power(.041) == 0.f && N::power(-.127) == 1.f && N::power(0.) > 0.f &&
                N::power(0.) < N::power(-.01),
            "shared street light clock");
    V focus(12782763.03, 62., -870001.782);
    V origin = shift(focus);
    std::vector<F> lights;
    NightStreets off(lights, focus, origin);
    require(std::all_of(off.image.begin(), off.image.end(), [](auto x) { return x == 0; }), "unlit road");
    for (int z = 0; z < 4; ++z)
        for (int x = 0; x < 4; ++x)
            lights.push_back(floats(off.corner + V{235.5 + 69.75 * x, 6.37, 268.5 + 72.75 * z} - origin));
    NightStreets a(lights, focus, origin);
    // A floating origin shift must not move the projected light patterns.
    V s{4096., 0., -4096.};
    for (auto& f : lights)
        f -= floats(s);
    NightStreets b(lights, focus, origin + s);
    require(a.image == b.image && a.corner == b.corner, "street lighting rebase");
    double error = 0.;
    int probes = 0;
    for (auto l : lights) {
        auto d = origin + s - a.corner;
        double x = l.x + d.x, z = l.z + d.z;
        for (int r = int(z / N::step) - 7; r <= int(z / N::step) + 7; ++r)
            for (int c = int(x / N::step) - 7; c <= int(x / N::step) + 7; ++c) {
                double dx = (c + .5) * N::step - x, dz = (r + .5) * N::step - z;
                double sq = dx * dx + dz * dz + 6.37 * 6.37;
                double power = 2.69 * 6.37 / sqrt(sq) * (1. - smooth((sq - 236.) / 277.)) / (1. + .0194 * sq);
                error = std::max(error, std::abs(power - a.image[r * N::side + c] * N::peak / 255.));
                ++probes;
            }
    }
    require(error < .0064, "street light footprint filter");
    lights.clear();
    for (double x : {-600., -1., 0., 1152., 1278.})
        for (double z : {-1000., -1., 0., 1152., 1630.})
            for (int n = 0; n < 8; ++n)
                lights.push_back(floats(a.corner + V{x, 5., z} - origin));
    NightStreets clipped(lights, focus, origin);
    require(clipped.image.front() == 255 && clipped.image.back() == 255 &&
                clipped.image[N::side * 10 + 13] == 0,
            "clipped or overflowing lamp");
    Scene town;
    StreetTour tour;
    require(tour.select(matchPlace("Shanghai").front(), 27), "Shanghai tour");
    tour.ride = StreetTour::Fly;
    Game g;
    tour.start(g);
    visit(town, g.drone.pos, 2, false);
    auto& batch = town.urban;
    NightStreets field(batch.lights, batch.centre, batch.origin);
    int remote = 0;
    for (int r = 0; r < N::side; ++r)
        for (int c = 0; c < N::side; ++c) {
            if (field.image[r * N::side + c] < 18)
                continue;
            auto p = field.corner + V{(c + .5) * N::step, 0., (r + .5) * N::step};
            if (flat(p, batch.centre) > 186. && flat(p, batch.centre) < 371.)
                ++remote;
        }
    require(remote > 1100, "missing aerial street lighting");
    std::cout << "Night lamps " << batch.lights.size() << ", " << remote << " lit samples beyond 186 m, "
              << probes << " kernel probes, max flux error " << error << "\n";
}
void checkCanopy() {
    int kept = 0, thinning = 0;
    Scene s;
    for (int q : {0, 1, 2}) {
        StreetTour tour;
        tour.select(matchPlace("Shanghai").front(), 27);
        Game g;
        tour.ride = StreetTour::Drive;
        tour.start(g);
        V start = g.car.pos;
        std::map<std::pair<float, float>, Plant> previous;
        for (int i = -2; i < 4; i++) {
            V eye = start + forward(g.car.yaw) * (i * 36.);
            s.moving.origin = start;
            s.plants.clear();
            s.streets(eye, q, false);
            std::map<std::pair<float, float>, Plant> present;
            for (auto& tree : s.plants)
                if (tree.kind < 2.f)
                    present[{tree.base.x, tree.base.z}] = tree;
            for (auto& [pos, a] : previous) {
                double d2 = (start + V(a.base.x, a.base.y + .5 * a.h, a.base.z) - eye).GetSquaredLength();
                auto fade = a.lost(d2);
                require(a.lost(0.) == 0.f && a.lost(2000. * 2000.) == 1.f && a.lost(d2 + .02) >= fade,
                        "canopy range");
                if (fade >= .999f)
                    continue;
                auto t = present.find(pos);
                require(t != present.end() && !std::memcmp(&t->second, &a, sizeof(a)),
                        "tree changed inside fade range");
                ++kept;
                thinning += fade > 0.f;
            }
            previous.swap(present);
        }
    }
    require(kept > 500 && thinning > 20, "canopy transitions not covered");
    std::cout << kept << " stable trees, " << thinning << " in last range\n";
}
void await(Scene& s) {
    require(s.cityJob.valid() && s.cityJob.wait_for(std::chrono::seconds(8)) == std::future_status::ready,
            "worker did not finish");
}
void qualityChange() {
    int transitions = 0, steps = 0, matched = 0;
    double worst = 0., publish = 0., blend = 0.;
    for (const char* name : {"Shanghai", "Paris", "Nairobi", "New York"}) {
        StreetTour tour;
        tour.select(matchPlace(name).front(), 27);
        tour.ride = StreetTour::Drive;
        Game g;
        tour.start(g);
        auto eye = g.car.pos + V(0., 2., 0.);
        Scene s;
        s.moving.origin = shift(eye);
        auto frame = [&](int grade, double time) {
            s.plants.clear();
            auto start = std::chrono::steady_clock::now();
            s.streets(eye, grade, true, time);
            return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        };
        auto weight = [&](const std::vector<Plant>& trees) {
            double sum = 0.;
            for (auto p : trees) {
                auto offset = s.moving.origin - eye + V(p.base.x, p.base.y + .5 * p.h, p.base.z);
                double weight = 1. - p.lost(offset.GetSquaredLength());
                require(weight >= -.0001 && weight < 1.0001, "tree coverage");
                sum += weight;
            }
            return sum;
        };
        frame(2, 0.);
        for (int q : {0, 1, 2}) {
            double start = transitions + 1.;
            double old = weight(s.urban.canopy);
            auto serial = s.urban.serial;
            frame(q, start - .01);
            require(s.urban.serial == serial && s.urban.quality != q && s.cityJob.valid(),
                    "tier rebuilt on render thread");
            await(s);
            publish = std::max(publish, frame(q, start));
            require(s.urban.quality == q && s.urban.serial > serial, "completed tier not consumed");
            double next = weight(s.urban.canopy);
            for (auto p : s.canopySwap.pairs)
                matched += p.newKind >= 0.f && p.oldKind >= 0.f;
            for (int k = 0; k <= 36; ++k) {
                double t = k / 60.;
                blend = std::max(blend, frame(q, start + t));
                double projected = old + (next - old) * smooth(t / CanopySwap::duration);
                double error = std::abs(projected - weight(s.plants));
                worst = std::max(worst, error);
                require(error < .006, "changed coverage while switching quality");
                ++steps;
            }
            require(s.canopySwap.pairs.empty() && !s.cityJob.valid(), "idle transition");
            ++transitions;
        }
    }
    require(matched > 250, "insufficient shared canopy");
    LeafDetail foliage;
    foliage.begin(2, 0., 0., true);
    double prev = 0., peak = 0.;
    for (int i = 1; i <= 128; ++i) {
        foliage.begin(0, 48., i / 60., true);
        double extent = foliage.level(1.18, 2.45, 4.15) * 10.;
        double opacity = foliage.card(18. * 18. / (extent * extent), 0);
        require(opacity >= prev - 1e-7, "reversed mesh handoff");
        peak = std::max(peak, opacity - prev);
        prev = opacity;
    }
    require(prev == 1. && peak < .16, "one frame detail jump");
    foliage.begin(0, 48., 4., false);
    auto band = [&] {
        double lower = 0., upper = 0.;
        for (int i = 0; i <= 2000; ++i) {
            double distance = .001 * i;
            double edge = foliage.card(distance * distance, 0);
            if (edge == 0.)
                lower = distance;
            if (edge < 1.)
                upper = distance;
        }
        return (upper - lower) * 11.8;
    };
    double fast = band();
    require(fast > 8., "abrupt roadside transition");
    double ordinary = (sqrt(1.46) - sqrt(.705)) * 11.8;
    std::cout << transitions << " city quality changes, " << matched << " matching trees, " << steps
              << " frame checks, coverage error " << worst << ", peak mesh change " << peak
              << ", time (ms) publish " << publish << " blend " << blend << ", 10m tree at 48m/s (60fps) "
              << ordinary * 60. / 48. << " to " << fast * 60. / 48. << " frames\n";
}
} // namespace
int main(int argc, char** argv) {
    loadLunarStates(argc > 1 ? argv[1] : "Game/data");
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    qualityChange();
    if (argc > 2 && std::string(argv[2]) == "--trees")
        return 0;
    checkCanopy();
    checkSight();
    checkStreetGlow();
    checkParks();
    checkDistribution();
    checkDocks();
    checkPlant();
    checkParkland();
    checkFittings();
    checkLettering();
    const V sh{32592., 15., -47120.}, bk{-1243536., 25., -2634704.}, x{1., 0., 0.}, z{0., 0., 1.};
    for (V p : {sh, bk, V{.0, 2., .0}, V{339792., 24., 1690960.}}) {
        Scene s;
        visit(s, p);
        auto serial = s.urban.serial;
        verify(s);
        visit(s, p + z * 26.);
        serial += shift(p) != shift(p + z * 26.);
        verify(s);
        require(!s.cityJob.valid() && !s.planned && s.urban.serial == serial, "work while idle");
        visit(s, p + z * 30.);
        await(s);
        require(s.urban.serial == serial, "published from worker");
        visit(s, p + z * 35.);
        require(s.urban.serial > serial && flat(s.urban.centre, p + z * 34.) < .01, "wrong buffer");
        verify(s);
        // Reverse abruptly before a pending job is consumed.
        auto center = s.urban.centre;
        visit(s, center + x * 31.);
        await(s);
        visit(s, center - x * 36.);
        require(s.urban.centre == center, "reverse published stale view");
        await(s);
        visit(s, center - x * 37.);
        verify(s);
        // An old-quality job must not replace a new deterministic fallback.
        center = s.urban.centre;
        visit(s, center + z * 31.);
        visit(s, center + z * 32., 0);
        await(s);
        visit(s, center + z * 69., 0);
        verify(s);
        visit(s, p == bk ? sh : bk, 1);
        verify(s);
        visit(s, p, 2, false);
        verify(s);
    }
    Scene s;
    V edge{std::round(sh.x / 4096.) * 4096. - 2048., 11., sh.z};
    visit(s, edge - x * 2.);
    verify(s);
    for (int i = 0; i < 8; ++i) {
        visit(s, edge + x * (i % 2 ? -2. : 2.));
        verify(s);
    }
    // Destroying a scene while the worker is alive must wait for it.
    for (int j = 0; j < 6; ++j) {
        Scene temporary;
        visit(temporary, bk);
        visit(temporary, bk + z * 30.);
    }
    require(bounded > 50000 && walls > 100, "street batch tests did not run");
    std::cout << bounded << " enclosed instances, " << walls << " indexed walls\n";
    std::cout << views << " views, " << instances << " instances, " << trees << " plants, " << drift
              << " m maximum drift\n";
    return views < 30 || instances < 16000 || trees < 2400;
}