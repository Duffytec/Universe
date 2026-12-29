#include "Corridors.h"
#include "Landscape.h"
#include "Roads.h"
#include "World.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>
using namespace tide;

namespace {
struct Checks {
    int total = 0, missing = 0, cut = 0, links = 0, gaps = 0, blocks = 0, shifts = 0, slopes = 0;
    int64_t probes = 0, contacts = 0;
    double km = 0., peak = 0., worst = 0.;
    void error(const char* reason, V pos, double bad) {
        if (gaps + blocks + shifts + slopes <= 4)
            std::cerr << std::fixed << reason << " near " << pos.x << " " << pos.y << " " << pos.z << " by "
                      << bad << "\n";
    }
    void visit(const Game& g, unsigned code, bool dense) {
        auto t = district(int((code >> 4) & 16383u) - 8192, int(code >> 18) - 8192);
        ++total;
        if (!t.exists() || !t.roadside || t.place >= 0 || naturalElevation(t.p.x, t.p.z) < 1.12 || t.nx != 1 ||
            t.nz != 1) {
            ++missing;
            return;
        }
        int neighbours = 0;
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx) {
                if (!dx && !dz)
                    continue;
                auto q = district(t.i + dx, t.j + dz);
                if (!q.exists())
                    continue;
                auto edge = throughRoad(t, q);
                if (edge.path.empty())
                    continue;
                ++neighbours;
                if (q.roadside && trailKey(q.i, q.j) < code)
                    continue;
                ++links;
                edge.path.insert(edge.path.begin(), t.p);
                edge.path.push_back(q.p);
                double prev = t.p.y;
                for (size_t i = 1; i < edge.path.size(); ++i) {
                    auto a = edge.path[i - 1], b = edge.path[i];
                    auto run = flat(a, b);
                    if (run < .01)
                        continue;
                    km += run * .001;
                    int n = std::max(1, int(ceil(run / (dense ? 5.98 : 8.13))));
                    for (int j = 1; j <= n; ++j) {
                        auto p = mix(a, b, double(j) / n);
                        // Two asphalt surfaces can share an x,z coordinate at
                        // an overpass. Query the travelling level on this road.
                        double level = roadLevel(p), grade = std::abs(level - prev) * n / run;
                        peak = std::max(peak, grade);
                        if (grade > .114) {
                            ++slopes;
                            error("grade", p, grade);
                        }
                        prev = level;
                        p.y = level + .14;
                        if (!roadSample(p).paved()) {
                            ++gaps;
                            error("gap", p, 0.);
                        }
                        if (districtObstacle(p, 1.29)) {
                            ++blocks;
                            error("obstacle", p, 0.);
                        }
                        ++probes;
                        // The player's contact also includes the visible terrain
                        // triangles, approach slabs, abutments and flyovers.
                        if (j == n) {
                            auto offset = std::abs(g.floorAt(p) - level);
                            ++contacts;
                            worst = std::max(worst, offset);
                            if (offset > .31) {
                                ++shifts;
                                error("support", p, offset);
                            }
                        }
                    }
                }
            }
        if (neighbours < 2)
            ++cut;
    }
};
} // namespace
int main(int argc, char** argv) {
    std::filesystem::path data = argc > 1 ? argv[1] : "Game/data";
    loadRelief(data);
    bool all = argc > 2 && std::string(argv[2]) == "--all";
    std::vector<unsigned> codes;
    std::ifstream f(data / "corridors.bin", std::ios::binary);
    f.seekg(8);
    for (unsigned v; f.read(reinterpret_cast<char*>(&v), 4);)
        codes.push_back(v);
    if (codes.size() < 66000 || codes.size() > 130000)
        return 1;
    auto line = [&](const std::string& city, const std::string& other) {
        const auto start = townSites()[matchPlace(city).at(0)].pos;
        const auto end = townSites()[matchPlace(other).at(0)].pos;
        int wet = 0;
        for (int j = 0; j < 1000; ++j) {
            auto p = mix(start, end, j * .001);
            if (naturalElevation(p.x, p.z) < -2.)
                ++wet;
        }
        std::cout << city << " to " << other << ": " << wet << " of 1000 below the still water level\n";
        return wet;
    };
    int holland = line("Amsterdam", "Rotterdam"), delta = line("Shanghai", "Suzhou");
    if (holland < 4 || holland > 108 || delta < 3 || delta > 35)
        return 1;
    auto tick = std::chrono::steady_clock::now();
    std::atomic<size_t> next{0};
    std::vector<Checks> results(all ? 4 : 1);
    std::vector<std::thread> pool;
    for (auto& check : results)
        pool.emplace_back([&] {
            Game g;
            for (size_t i; (i = next.fetch_add(all ? 1 : 919)) < codes.size();)
                check.visit(g, codes[i], all);
        });
    for (auto& w : pool)
        w.join();
    Checks total;
    for (auto& stats : results) {
        total.total += stats.total;
        total.missing += stats.missing;
        total.cut += stats.cut;
        total.links += stats.links;
        total.km += stats.km;
        total.probes += stats.probes;
        total.contacts += stats.contacts;
        total.gaps += stats.gaps;
        total.blocks += stats.blocks;
        total.shifts += stats.shifts;
        total.slopes += stats.slopes;
        total.peak = std::max(total.peak, stats.peak);
        total.worst = std::max(total.worst, stats.worst);
    }
    std::cout << total.total << " junctions, " << total.links << " links, " << total.km << " km, "
              << total.probes << " samples, " << total.contacts << " wheel contacts, peak " << total.peak
              << ", max support error " << total.worst << " m, " << total.cut << " ends, " << total.missing
              << " missing, " << total.gaps << " gaps, " << total.blocks << " obstacles, " << total.shifts
              << " offsets, " << total.slopes << " excessive grades in "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - tick).count() << " s\n";
    return total.cut || total.missing || total.gaps || total.blocks || total.shifts || total.slopes ||
           total.links < 85;
}
