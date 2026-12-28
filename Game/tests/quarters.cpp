#include "Quarters.h"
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
    double worst = 0.;
    std::array<int, 5> kinds{};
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
                V p = page->origin(q.cell);
                for (int i = 0; i < 4; ++i) {
                    if (!q.plots[i].storeys)
                        continue;
                    auto a = q.lot(p, i);
                    V pos = a.base;
                    ++total;
                    high += a.floors >= 8;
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
    return active < 45 || total < 22000 || overlap || bad || blocked || isolated || water;
}
