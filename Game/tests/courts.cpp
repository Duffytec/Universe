#include "Forecourt.h"
#include "Landscape.h"
#include "Greenway.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>
using namespace tide;
namespace {
using Count = std::uint64_t;
Count closed = 0, joined = 0, doors = 0, lanes = 0, samples = 0, errors = 0;
Count walks = 0, objects = 0, cornerChecks = 0, paintChecks = 0;
double peak = 0.;
std::set<uint64_t> blocked;
bool bake = false;
void check(bool good, V p, const char* cause) {
    if (!good && errors++ < 20)
        std::cerr << std::fixed << cause << " at " << p.x << "," << p.z << "\n";
}
struct Circuit {
    const CityPage& page;
    bool all;
    std::array<int8_t, CityPage::columns * CityPage::columns * 4> valid{};
    Junctions junctions;
    Circuit(const CityPage& page, bool all) : page(page), all(all) {
        if (bake)
            return;
        V center = page.corner + V(townPitch * .5, 0., townPitch * .5);
        junctions.project(page, center);
        junctions.markings(center);
        for (int j = 1; j < 30; ++j)
            for (int i = 1; i < 30; ++i) {
                int nw = j * 32 + i;
                auto node = junctions.grid[nw];
                if (!node[0])
                    continue;
                ++cornerChecks;
                V p = page.origin(nw) - V(48., 0., 48.);
                bool junction = (node[0] & 3) == 3 && (node[0] & 12);
                junction |= (node[0] & 12) == 12 && (node[0] & 3);
                check(bool(node[1] & 4) == junction && (junction || !(node[1] & 8)), p, "invalid crosswalk");
                auto edges = page.edges(nw);
                check(bool(node[0] & 8) == bool(edges & 1) && bool(node[0] & 2) == bool(edges & 4), p,
                      "phantom street markings");
                check(bool(node[0] & 1) == bool(page.edges(nw - 1) & 4) &&
                          bool(node[0] & 4) == bool(page.edges(nw - 32) & 1),
                      p, "missing street markings");
            }
    }
    void path(int i, int j, int dir) {
        Greenway a(page, i, dir), b(page, j, dir - 1);
        ++walks;
        check(a.seed == b.seed && flat(a.bench(), b.bench()) < .0001, a.centre, "footpath mismatch");
        YardCover paint;
        bool inspect = (walks % 13) == 1;
        if (inspect) {
            paint.reset(a.centre);
            paint.paint(page);
        }
        for (int d = -41; d <= 41; d += 2) {
            V p = a.path(d);
            p.y = earthFloor(p.x, p.z);
            check(flat(p, b.path(d)) < .0001 && a.paved(p) && b.paved(p) && hardstanding(p), p,
                  "unsealed path");
            check(!districtObstacle(p + V(0., .24, 0.), .31), p, "blocked walkway");
            if (inspect) {
                ++paintChecks;
                auto offset = p - paint.origin;
                auto colour = paint.pixels[int(offset.z) * YardCover::side + int(offset.x)];
                check(colour[0] >= 225, p, "invisible footpath");
            }
        }
        auto touch = [&](V p, double h) {
            p.y = earthFloor(p.x, p.z);
            if (p.y <= .2)
                return;
            ++objects;
            check(districtObstacle(p + V(0., .25, 0.), .2), p, "missing path fixture");
            check(std::abs(districtSupport(p + V(0., h, 0.)) - (p.y + h)) < .001, p, "floating path fixture");
        };
        touch(a.bench(), .918);
        for (int k = 0; k < Greenway::count; ++k) {
            double h, tone, turn;
            int species;
            V p = a.tree(k, h, species, tone, turn);
            if (h > 0.)
                touch(p, h * .743);
        }
    }
    bool pass(int i, int face) {
        int8_t& seen = valid[i * 4 + face];
        if (seen)
            return seen > 0;
        ++lanes;
        V side = face < 2 ? V(face ? 1. : -1., 0., 0.) : V(0., 0., face == 2 ? -1. : 1.);
        V u{-side.z, 0., side.x};
        V mid = page.origin(i) + side * 48.;
        V a = mid - u * 48., b = mid + u * 48.;
        auto route = streetEdge(a, b);
        if (!route.lane || route.bridge)
            return false;
        for (double v : {0., -1.42, 1.42}) {
            V s = a + side * v;
            double last = earthFloor(s.x, s.z);
            for (int k = 1; k <= 48; ++k) {
                V p = s + u * (k * 2.);
                double h = earthFloor(p.x, p.z);
                ++samples;
                double grade = std::abs(h - last) * .5;
                if (h < -.12 || grade > .173 ||
                    (v == 0. && k % 4 == 2 &&
                     (!roadSample(p).paved() || districtObstacle(p + V(0., h + .24, 0.), 1.24)))) {
                    seen = -1;
                    return false;
                }
                peak = std::max(peak, grade);
                last = h;
            }
        }
        seen = 1;
        return true;
    }
    bool loop(int i, int omitted, bool probe) {
        if ((page.edges(i) | (1u << omitted)) != 15)
            return false;
        if (!probe)
            return true;
        for (int face = 0; face < 4; ++face)
            if (face != omitted && !pass(i, face))
                return false;
        return true;
    }
    void run(const Quarter& block) {
        int i = block.cell;
        V p = page.origin(i);
        if (!block.courts)
            return;
        unsigned roads = page.edges(i);
        check((block.courts | roads) == 15 && (block.courts & roads) == 0, p, "inconsistent frontage");
        for (int k = 0; k < 4; ++k)
            if (block.plots[k].storeys) {
                Forecourt plan(block, k, roads);
                ++doors;
                check(plan.through && block.plots[k].graded() && (roads & (1u << block.approach(k))), p,
                      "lost a door");
            }
        ++joined;
        for (int dir : {1, 3})
            if (block.courts & (1u << dir)) {
                int j = i + (dir == 1 ? 1 : CityPage::columns);
                auto* neighbour = page.at(j);
                V mid = (p + page.origin(j)) * .5;
                V side = dir == 1 ? V(0., 0., 48.) : V(48., 0., 0.);
                ++closed;
                check(neighbour && (neighbour->courts & (1u << (dir - 1))), mid, "one-sided courtyard");
                check(!streetEdge(mid - side, mid + side).lane && !roadSample(mid).paved(), mid,
                      "phantom road");
                if (!bake && neighbour && (block.seed >> 5) % (all ? 211 : 23) == 0)
                    path(i, j, dir);
                bool probe = all || ((block.seed >> 6) % 37u == 0);
                if (!(loop(i, dir, probe) || loop(j, dir - 1, probe))) {
                    if (bake)
                        blocked.insert(courtPageKey(page.corner) | uint64_t(i * 2 + (dir == 3)));
                    else
                        check(false, mid, "no drivable bypass");
                }
            }
    }
};
} // namespace
int main(int argc, char** argv) {
    bake = argc == 4 && std::string(argv[2]) == "--bake";
    loadRelief(argc > 1 ? argv[1] : "Game/data", bake ? GroundData::CourtSurvey : GroundData::Full);
    auto start = std::chrono::steady_clock::now();
    bool all = bake || (argc > 2 && std::string(argv[2]) == "--all");
    bool sample = argc > 2 && std::string(argv[2]) == "--sample";
    std::set<std::pair<int, int>> seen;
    int cities = 0;
    for (auto& place : townSites()) {
        if (place.field < 0)
            continue;
        ++cities;
        if (!all && cities % (sample ? 31 : 103) != 0)
            continue;
        // fillQuarters only uses charts whose centres are at most 7790 m
        // from the page centre. Include outer pages and overlaps exactly once.
        int x = int(round(place.pos.x / townPitch)), z = int(round((place.pos.z - townOffset) / townPitch));
        for (int j = z - 3; j <= z + 3; ++j)
            for (int i = x - 3; i <= x + 3; ++i) {
                V centre{i * townPitch, 0., j * townPitch + townOffset};
                if (flat(centre, place.pos) > 7790. || !seen.emplace(i, j).second)
                    continue;
                for (auto& p : cityPages(centre, 0.)) {
                    Circuit c{*p, all || sample};
                    for (auto& b : p->blocks)
                        c.run(b);
                }
            }
        if (all && cities % 100 == 0)
            std::cout << cities << " charts, " << closed << " joined edges, " << errors << " errors, "
                      << blocked.size() << " exceptions" << std::endl;
    }
    if (bake && errors == 0 && closed > 100000) {
        std::ofstream stream(argv[3], std::ios::binary);
        stream.write("FTBYP001", 8);
        for (auto addr : blocked)
            for (int i = 5; i >= 0; --i)
                stream.put(char((addr >> (i * 8)) & 255u));
        stream.close();
        if (!stream)
            return 2;
        std::cout << blocked.size() << " retained roads out of " << closed << " candidates, "
                  << (8 + blocked.size() * 6) << " bytes\n";
    }
    if (!bake) {
        std::cout << cornerChecks << " junctions, " << walks << " paths, " << objects << " contacts, "
                  << paintChecks << " ground samples\n";
        if (!walks || objects < walks || paintChecks < 20 || cornerChecks < 100)
            return 3;
    }
    std::cout << seen.size() << " pages, " << closed << " courtyards in " << joined << " blocks, " << doors
              << " retained entrances, " << lanes << " bypass segments, " << samples
              << " tyre samples, max accepted grade " << peak << ", " << errors << " errors in "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s\n";
    return errors || closed < 300 || lanes < 80 || doors < 600;
}
