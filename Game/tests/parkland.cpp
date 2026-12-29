#include "Parkland.h"
#include "Forecourt.h"
#include <iostream>
#include <fstream>
#include <set>
#include <string>
using namespace tide;
namespace {
int errors = 0;
unsigned kinds[3]{}, regions[4]{};
uint64_t fixtures = 0, trees = 0, walked = 0, paths = 0, painted = 0, submerged = 0, contacts = 0;
double maxGrade = 0., minHeight = 1.e6;
void check(bool ok, V p, const char* problem) {
    if (!ok && ++errors <= 16)
        std::cerr << std::fixed << problem << " at " << p.x << ", " << p.y << ", " << p.z << '\n';
}
void test(const CityPage& page, int bin, bool detailed, bool complete) {
    Parkland park(page, bin);
    check(!page.at(bin) && !page.garden(bin) && park.roads && (park.roads & (park.roads - 1)), park.origin,
          "conflicting use");
    ++kinds[park.kind];
    ++regions[park.climate];
    YardCover paving;
    if (detailed) {
        paving.crop(park.origin - V{48., 0., 48.}, 96, 96);
        paving.paint(page);
        ++painted;
    }
    auto covered = [&](V p) {
        auto d = p - paving.origin;
        return paving.pixels[int(d.x) + 96 * int(d.z)][0] > 127;
    };
    for (int side = 0; side < 4; ++side) {
        Parkland::Rest arbour;
        if (!park.rest(side, arbour))
            continue;
        auto fixture = [&](V base, double height) {
            V p = base + V{0., .15, 0.};
            check(districtObstacle(p, .34) && inNewStreetFixture(p, .34), p, "missing park fixture");
            check(hardstanding(p, .24), p, "fixture off paving");
            check(!detailed || covered(p), p, "park fixture missing from metre grid");
            p.y = base.y + height + .041;
            check(std::abs(districtSupport(p) - base.y - height) < .001 && !districtObstacle(p, .02), p,
                  "fixture height");
            ++fixtures;
        };
        fixture(arbour.p, .919);
        fixture(arbour.post, Parkland::Rest::height);
        if (arbour.waste)
            fixture(arbour.bin, .97);
    }
    Parkland::Tree tree;
    for (int j = 0; j < Parkland::count; ++j)
        for (int i = 0; i < Parkland::count; ++i) {
            if (!park.tree(i, j, tree))
                continue;
            auto p = tree.p;
            check(!park.walk(p - park.origin, 2.38), p, "tree over a walk");
            if (!tree.ground()) {
                ++submerged;
                continue;
            }
            p = tree.p;
            check(!roadSample(p).paved(3.63), p, "tree on road");
            ++trees;
            if (!detailed && !complete && (i || j != 2))
                continue;
            p.y += .19;
            check(districtObstacle(p, .36) && inNewStreetFixture(p, .36), p, "missing trunk");
            check(!hardstanding(p, 1.54) && (!detailed || !covered(p)), p, "trunk on paving");
            check(!fieldObstacle(p, .27), p, "unplanned obstruction");
            double top = tree.p.y + .743 * tree.h;
            p.y = top + .08;
            check(std::abs(districtSupport(p) - top) < .001 && !districtObstacle(p, .026), p, "trunk profile");
            ++contacts;
        }
    for (int face = 0; face < 4; ++face) {
        if (!(park.roads & (1u << face)))
            continue;
        ++paths;
        V last;
        int steps = detailed ? 24 : complete ? 13 : 6;
        for (int n = 0; n <= steps; ++n) {
            auto p = park.path(face, double(n) / steps);
            p.y = earthFloor(p.x, p.z);
            minHeight = std::min(minHeight, p.y);
            if (n)
                maxGrade = std::max(maxGrade, std::abs(p.y - last.y) / flat(p, last));
            last = p;
            check(p.y > .43, p, "submerged walkway");
            check(!districtObstacle(p, .46) && !fieldObstacle(p, .46), p, "blocked walk");
            if (detailed) {
                check(hardstanding(p, .05), p, "missing walkway");
                if (n != steps)
                    check(covered(p), p, "walk lost in yard texture");
                if (n == steps)
                    check(roadSample(p).paved(1.02), p, "gate not on a street");
            }
            ++walked;
        }
    }
}
// Survey the finished collision mesh at walking scale, including the last
// two metres where the street verge meets an arterial embankment. Only
// exceptions are shipped. Never run a footpath survey on a streaming job.
int survey(const char* output) {
    uint64_t samples = 0, checked = 0, paths = 0;
    std::vector<uint64_t> excluded;
    std::set<std::pair<int, int>> seen;
    int towns = 0;
    double worst = 0.;
    auto usable = [&](const Parkland& p) {
        double high = 0.;
        for (int side = 0; side < 4; ++side) {
            if (!(p.roads & (1u << side)))
                continue;
            ++paths;
            V prev;
            for (int i = 0; i <= 48; ++i) {
                V q = p.path(side, i / 48.);
                q.y = earthFloor(q.x, q.z);
                ++samples;
                if (q.y < 1.12)
                    return false;
                if (i) {
                    V delta = q - prev;
                    double sq = delta.x * delta.x + delta.z * delta.z;
                    if (delta.y * delta.y > sq * .168 * .168)
                        return false;
                    high = std::max(high, delta.y * delta.y / sq);
                }
                prev = q;
            }
        }
        worst = std::max(worst, high);
        return true;
    };
    for (auto& place : townSites()) {
        if (place.field < 0)
            continue;
        // Include peripheral pages once, with the same radius as fillQuarters.
        int x = int(std::round(place.pos.x / townPitch)),
            z = int(std::round((place.pos.z - townOffset) / townPitch));
        for (int j = z - 3; j <= z + 3; ++j)
            for (int i = x - 3; i <= x + 3; ++i) {
                V centre{i * townPitch, 0., j * townPitch + townOffset};
                if (flat(centre, place.pos) > 7790. || !seen.emplace(i, j).second)
                    continue;
                for (auto& page : cityPages(centre, 0.)) {
                    if (!page->parks)
                        continue;
                    for (int bin = 0; bin < 1024; ++bin)
                        if (page->park(bin)) {
                            ++checked;
                            if (!usable(Parkland(*page, bin)))
                                excluded.push_back(courtPageKey(page->corner) | uint64_t(bin));
                        }
                }
            }
        if (++towns % 100 == 0)
            std::cout << towns << " charts, " << checked << " sites, " << samples << " steps, "
                      << excluded.size() << " excluded" << std::endl;
    }
    std::cout << seen.size() << " pages, " << checked << " sites, " << paths << " walks, " << samples
              << " steps, " << excluded.size() << " excluded, peak approved grade " << std::sqrt(worst)
              << std::endl;
    if (checked < 300000 || excluded.size() > 60000)
        return 2;
    if (!output)
        return !excluded.empty();
    std::sort(excluded.begin(), excluded.end());
    std::ofstream file(output, std::ios::binary);
    file.write("FTWALK01", 8);
    for (auto addr : excluded)
        for (int shift = 40; shift >= 0; shift -= 8)
            file.put(char((addr >> shift) & 255u));
    file.close();
    return !file;
}
} // namespace
int main(int argc, char** argv) {
    std::string flag = argc > 2 ? argv[2] : "";
    loadRelief(argc > 1 ? argv[1] : "Game/data", flag == "--bake" ? GroundData::ParkSurvey : GroundData::Full);
    if (flag == "--bake" && argc == 4)
        return survey(argv[3]);
    if (flag == "--survey")
        return survey(nullptr);
    bool complete = flag == "--full";
    bool all = flag == "--all" || complete;
    unsigned count = 0, total = 0;
    std::set<uint64_t> seen;
    for (auto& site : townSites()) {
        if (site.field < 0 || (!all && ++count % 71 != 0))
            continue;
        for (auto& page : cityPages(site.pos, 2750.)) {
            if (!seen.insert(courtPageKey(page->corner)).second)
                continue;
            int matches = 0;
            for (int i = 0; i < 1024; ++i)
                if (page->park(i)) {
                    if (all || total % 7 == 0)
                        test(*page, i, total % (all ? 211 : 21) == 0, complete);
                    ++matches;
                    ++total;
                }
            check(matches == page->parks, page->corner, "park registry");
        }
        if (all && ++count % 100 == 0)
            std::cout << count << " charts, " << total << " parks " << errors << " errors" << std::endl;
    }
    std::cout << seen.size() << " pages, " << total << " parks. Woods, meadows, avenues checked " << kinds[0]
              << '/' << kinds[1] << '/' << kinds[2] << ", regions ";
    for (auto v : regions)
        std::cout << v << ' ';
    std::cout << '\n'
              << trees << " trees, " << submerged << " wet roots excluded, " << fixtures << " park fixtures, "
              << contacts << " trunk contacts, " << painted << " material grids\n"
              << paths << " paths, " << walked << " samples, low " << minHeight << " grade " << maxGrade
              << " errors " << errors << '\n';
    return errors || !kinds[0] || !kinds[1] || !kinds[2] || !painted || contacts < 100 || fixtures < 100 ||
           paths < 200;
}
