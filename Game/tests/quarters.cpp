#include "Quarters.h"
#include "RoofDock.h"
#include "Streetfront.h"
#include "Landscape.h"
#include "World.h"
#include "Coast.h"
#include <chrono>
#include <iostream>
#include <set>
using namespace tide;
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    auto start = std::chrono::steady_clock::now();
    size_t total = 0, overlap = 0, high = 0, bad = 0, blocked = 0, drives = 0, water = 0, isolated = 0,
           streets = 0;
    int towns = 0, active = 0;
    size_t open = 0, enclosed = 0;
    double worst = 0.;
    std::array<int, 5> kinds{};
    std::array<int, 4> roofCounts{}, climates{};
    size_t crossSections = 0, rows = 0, dwellings = 0, valleys = 0;
    unsigned rowProfiles = 0;
    std::array<size_t, 5> towers{};
    size_t ordinaryOffices = 0;
    int maxLevel = 0;
    std::array<int, 3> offices{};
    std::set<std::pair<int, int>> seen;
    for (auto& place : townSites()) {
        if (place.rank < 11 || ((++towns) % 13 && place.rank < 13 && argc <= 2))
            continue;
        auto pages = cityPages(place.pos, 3100.);
        if (!pages.empty())
            ++active;
        for (auto& page : pages) {
            if (!seen.emplace(int(page->corner.x), int(page->corner.z)).second)
                continue;
            for (auto& q : page->blocks) {
                if (!q.occupied() || page->at(q.cell) != &q || q.layout >= kinds.size())
                    return 2;
                ++kinds[q.layout];
                if (page->added(q.cell)) {
                    auto mask = page->edges(q.cell);
                    auto n = std::count_if(q.plots.begin(), q.plots.end(),
                                           [](auto& plot) { return plot.storeys > 0; });
                    bool corner = mask == 7 || mask == 11 || mask == 13 || mask == 14;
                    if ((!corner && mask != 15) || q.apron || q.courts || page->garden(q.cell) ||
                        (corner && n != 3) || (n != 3 && n != 4))
                        return 12;
                    (n == 3 ? open : enclosed)++;
                }
                V p = page->origin(q.cell);
                for (int i = 0; i < 4; ++i) {
                    if (!q.plots[i].storeys)
                        continue;
                    auto a = q.lot(p, i);
                    V pos = a.base;
                    ++total;
                    high += a.floors >= 8;
                    Streetfront elevation(q, a.id);
                    const auto& plot = q.plots[i];
                    if (plot.highOffice()) {
                        const int tier = int(plot.storeys) - 29;
                        ++offices[tier];
                        maxLevel = std::max(maxLevel, a.floors);
                        if (a.use != Use::Business || page->added(q.cell) || a.floors < 17 || a.floors > 60 ||
                            (tier == 2 && std::min(a.size.x, a.size.z) < 22) || RoofDock::candidate(a) ||
                            std::abs(a.size.y - a.floors * 3.72 - .72) > 1.e-6)
                            return 16;
                        auto form = structure(a);
                        if (form.walls < 1 || form.count() > 4 ||
                            std::abs(form.masses[form.walls - 1].roof() - a.size.y) > 1.e-6)
                            return 17;
                        for (int k = 1; k < form.count(); ++k) {
                            auto& m = form.masses[k];
                            auto& low = form.masses[k - 1];
                            V d = m.base - low.base;
                            if (std::abs(d.y - low.size.y) > 1.e-6 || m.size.y < 1. ||
                                2. * std::abs(d.x) + m.size.x > low.size.x + .001 ||
                                2. * std::abs(d.z) + m.size.z > low.size.z + .001)
                                return 18;
                        }
                        V top = pos + V{0., a.size.y, 0.};
                        if (!districtObstacle(top - V{0., .12, 0.}, 0.) ||
                            districtObstacle(top + V{0., .12, 0.}, 0.) ||
                            !inNewStreetFixture(top - V{0., 1.5, 0.}, 0.) || inNewStreetFixture(top, .31))
                            return 19;
                    }
                    auto film = elevation.facade(plot, page->lettering);
                    if (film >= Streetfront::Ribbon) {
                        if (film > 31 || ((film < Streetfront::Bays) != (a.use == Use::Business)) ||
                            (film >= Streetfront::Bays && (a.use != Use::Flats || a.floors < 5)) ||
                            elevation.dress(film, plot, page->edges(q.cell), {}, 2) != film ||
                            elevation.dress(film, plot, 15, {582., 71., 0.}, 0) != film)
                            return 13;
                        ++towers[film - Streetfront::Ribbon];
                    } else if (a.use == Use::Business) {
                        if (film != Streetfront::Standard)
                            return 14;
                        ++ordinaryOffices;
                    }
                    ++roofCounts[a.roof.form];
                    ++climates[q.climate];
                    if (a.roof.form != RoofSpec::Level) {
                        RoofFrame shape(a);
                        double eave = a.size.y - shape.rise;
                        if (eave < (a.use == Use::Works ? 4.62 : 2.67 * a.floors) || shape.span <= 0. ||
                            shape.run <= 0. || shape.rise <= 0.)
                            return 3;
                        if (shape.row) {
                            ++rows;
                            dwellings += shape.bays;
                            auto code = Streetfront::rowProfile(a);
                            auto entry =
                                Streetfront(q, a.id).face(q.plots[i], page->edges(q.cell), q.approach(i));
                            if (!entry.active || code < 19 || code > 26 ||
                                std::abs(shape.bays * 2. * shape.run - entry.span) > 1.e-6 ||
                                shape.bays != 3 + 2 * int((code - 19) & 3u) || shape.turned != (code >= 23) ||
                                shape.run < 3.1 || shape.run > 5.3 || shape.hip ||
                                std::abs(shape.centre(shape.bays / 2)) > 1.e-6 ||
                                std::abs(roofHeight(a, 0., 0.) - a.size.y) > 1.e-6)
                                return 7;
                            rowProfiles |= 1u << (code - 19);
                        }
                        // Exercise both slopes, transverse valleys, and the
                        // tapered ends. A wider probe must include the hit.
                        if ((a.id & (shape.row ? 127u : 511u)) == 0) {
                            auto check = [&](double x, double z, double drop) {
                                if (shape.turned) {
                                    std::swap(x, z);
                                    x = -x;
                                }
                                double expected = a.size.y - shape.rise * drop;
                                V top = pos + V(x, expected, z);
                                ++crossSections;
                                return std::abs(districtSupport(top) - top.y) < .001 &&
                                       roofHeight(a, x, z, .241) >= expected - .00001 &&
                                       !districtObstacle(top + V(0., .025, 0.), 0.) &&
                                       districtObstacle(top - V(0., .025, 0.), 0.);
                            };
                            for (int s : {-1, 1}) {
                                if (!check(s * .375 * shape.span, 0., shape.hip ? .5 : 0.) ||
                                    !check(0., s * .84 * shape.run, .84))
                                    return 4;
                                if (!shape.row && shape.bays == 3 &&
                                    (!check(0., s * shape.run, 1.) || !check(0., s * 2. * shape.run, 0.) ||
                                     !check(0., s * 2.48 * shape.run, .48)))
                                    return 5;
                            }
                            if (shape.row) {
                                for (int bay = 0; bay < shape.bays; ++bay) {
                                    double mid = shape.run * (2 * bay + 1 - shape.bays);
                                    double ratio = shape.bayRise(bay) / shape.rise;
                                    for (double t : {-.927, 0., .456, .97})
                                        if (!check(.18 * shape.span, mid + t * shape.run,
                                                   1. - ratio * (1. - std::abs(t))))
                                            return 8;
                                    if (!bay)
                                        continue;
                                    ++valleys;
                                    double side = mid - shape.run;
                                    if (!check(-.237 * shape.span, side, 1.))
                                        return 9;
                                    double expected =
                                        eave +
                                        .241 * std::max(shape.bayRise(bay - 1), shape.bayRise(bay)) / shape.run;
                                    double hit = shape.turned ? roofHeight(a, -side, 0., .241)
                                                              : roofHeight(a, 0., side, .241);
                                    if (std::abs(hit - expected) > 1.e-6)
                                        return 10;
                                }
                            }
                        }
                    }
                    for (int j = 0; j < i; ++j) {
                        if (!q.plots[j].storeys)
                            continue;
                        auto b = q.lot(p, j);
                        V d = b.base - pos;
                        if (std::abs(d.x) < .5 * (a.size.x + b.size.x) + 2.9 &&
                            std::abs(d.z) < .5 * (a.size.z + b.size.z) + 2.9)
                            ++overlap;
                    }
                    double diff = std::abs(surfaceHeight(0, pos.x, pos.z) - pos.y);
                    worst = std::max(worst, diff);
                    double roof = districtSupport(pos + V(0., a.size.y + .05, 0.));
                    bool hit = districtObstacle(pos + V(0., 1., 0.), .31);
                    if (diff > .32 || std::abs(roof - pos.y - a.size.y) > .081 || !hit ||
                        roadSample(pos.x, pos.z).paved(4.)) {
                        if (bad < 5)
                            std::cerr << place.name << " base " << pos.y << " offset " << diff << " hit " << hit
                                      << " roof " << roof - pos.y << "/" << a.size.y << "\n";
                        ++bad;
                    }
                    auto raw = coastalSurvey(pos.x, pos.z);
                    if (raw.water > .85 && raw.mapped > .75 && raw.elevation < 8.) {
                        if (water < 5)
                            std::cerr << place.name << " water under " << pos.x << " " << pos.z << " h "
                                      << pos.y << " vs " << raw.elevation << " strength " << raw.strength
                                      << " mapped " << raw.mapped << "\n";
                        ++water;
                    }
                }
                bool accessible = false;
                for (int s : {-1, 1})
                    for (int axis : {0, 1}) {
                        V v = axis ? V(47. * s, 0., 0.) : V(0., 0., 47. * s);
                        for (int k = -2; k <= 2; ++k) {
                            V point = p + v + (axis ? V(0., 0., k * 17.) : V(k * 17., 0., 0.));
                            auto r = roadSample(point.x, point.z);
                            if (!r.paved())
                                continue;
                            point.y = surfaceHeight(0, point.x, point.z) + .32;
                            ++drives;
                            if (districtObstacle(point, 1.22)) {
                                if (blocked < 9)
                                    std::cerr << place.name << " lane " << r.width << " offset " << r.dx << "/"
                                              << r.dz << " at " << std::fixed << point.x << "," << point.z
                                              << ", y " << point.y << " floor " << earthFloor(point.x, point.z)
                                              << "\n";
                                ++blocked;
                            } else
                                accessible = true;
                        }
                    }
                if (!accessible) {
                    if (isolated < 5)
                        std::cerr << place.name << " no lane by " << p.x << " " << p.z << "\n";
                    ++isolated;
                }
                ++streets;
            }
        }
    }
    std::cout << active << " cities " << seen.size() << " pages " << streets << " blocks " << total << " plots "
              << high << " mid-rise or taller. Layouts";
    for (auto n : kinds)
        std::cout << " " << n;
    std::cout << "\n"
              << overlap << " overlaps " << bad << " profiles, worst error " << worst << " m, " << water
              << " at water, " << isolated << " inaccessible, " << blocked << " of " << drives
              << " street tests blocked. "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s\n";
    std::cout << "Flat/gabled/hipped/multi-bay";
    for (int n : roofCounts)
        std::cout << " " << n;
    std::cout << " temperate/dry/cold/humid";
    for (int n : climates)
        std::cout << " " << n;
    std::cout << ", " << crossSections << " roof cross-section checks\n";
    std::cout << rows << " terraces, " << dwellings << " houses, " << valleys
              << " valley contacts, profile mask " << rowProfiles << "\n";
    std::cout << open << " open and " << enclosed << " enclosed court groups on pre-existing lanes\n";
    std::cout << "Existing offices " << ordinaryOffices << ", ribbon / fins / glass / bays / galleries";
    for (auto n : towers)
        std::cout << " " << n;
    std::cout << "\n";
    std::cout << "Stepped offices " << offices[0] << "/" << offices[1] << "/" << offices[2]
              << ", highest floor " << maxLevel << "\n";
    if (*std::min_element(offices.begin(), offices.end()) <= 0 || maxLevel < 55)
        return 20;
    if (!ordinaryOffices || *std::min_element(towers.begin(), towers.end()) < 20)
        return 15;
    if (!open || !enclosed)
        return 12;
    if (!rows || rowProfiles != 255 || valleys < 50)
        return 11;
    if (*std::min_element(roofCounts.begin(), roofCounts.end()) <= 0 ||
        *std::min_element(climates.begin(), climates.end()) <= 0 || crossSections < 500)
        return 6;
    return active < 45 || total < 22000 || overlap || bad || blocked || isolated || water;
}
