#include "Districts.h"
#include "Coast.h"
#include <fstream>
#include <iostream>
#include <unordered_map>

// The solver is a separate build target. Only a sorted list of offsets is
// shipped. All candidate distances are in the game's local ground plane.
using namespace tide;
namespace {
struct Record {
    uint16_t id;
    int8_t x, z;
};
static_assert(sizeof(Record) == 4);
int cx(double x) {
    return int(std::floor(x / townPitch + .5));
}
int cz(double z) {
    return cx(z - townOffset);
}
uint64_t cell(int x, int z) {
    return (uint64_t(uint32_t(x)) << 32) | uint32_t(z);
}
// Natural Earth represents a settlement by a point. In hilly cities this
// may fall on a nearby peak. Keep both measurement grids fixed there and
// look for a smaller cut on occupied land for the generated town centre.
std::vector<Record> fitTerraces() {
    const auto& places = townSites();
    std::vector<Record> rows;
    std::unordered_map<uint64_t, int> busy;
    for (auto& place : places)
        ++busy[cell(cx(place.pos.x), cz(place.pos.z))];
    for (int id = 0; id < int(places.size()); ++id) {
        auto& place = places[id];
        if (place.field < 0)
            continue;
        V origin = place.pos;

        auto survey = [&](V p) { return coastalSurvey(p.x, p.z); };
        auto terrain = [&](V p, double h) {
            double sum = 0., peak = 0.;
            for (V axis : {V(1., 0., 0.), V(0., 0., 1.), V(-1., 0., 0.), V(0., 0., -1.)}) {
                V ortho{axis.z, 0., -axis.x};
                for (V v : {axis * 421., axis * 397. + ortho * 397., axis * 841.}) {
                    auto q = survey(p + v);
                    double cost = std::abs(h - std::max(0., q.elevation));
                    sum += cost;
                    peak = std::max(peak, cost);
                }
            }
            return sum / 12. + .269 * peak;
        };
        auto home = survey(origin);
        double relief = terrain(origin, home.elevation);
        if (relief < 49.)
            continue;
        auto area = buildingDensity(id, origin);
        double best = relief - 36. * saturate(area.coverage * 3.);
        auto anchor = cell(cx(origin.x), cz(origin.z));
        V winner = origin;
        // Fixed proposal order and a distance penalty keep ties stable.
        for (int j = -10; j <= 10; ++j)
            for (int i = -10; i <= 10; ++i) {
                int steps = i * i + j * j;
                if (!steps || steps > 100)
                    continue;
                V delta{384. * i, 0., 384. * j};
                V p = origin + delta;
                auto block = buildingDensity(id, p);
                if (block.weight < .36 || block.coverage < std::max(.032, area.coverage * .38))
                    continue;
                auto target = cell(cx(p.x), cz(p.z));
                if (target != anchor && busy.find(target) != busy.end())
                    continue;
                auto q = survey(p);
                if (q.elevation > home.elevation + 120. || q.detail < .99999 || q.elevation < 2. ||
                    (q.mapped > .52 && q.water > .33))
                    continue;
                double d = terrain(p, q.elevation);
                if (d > relief * .72)
                    continue;
                double score = d - 36. * saturate(block.coverage * 3.) + 7. + 3.28 * std::sqrt(double(steps));
                if (score < best) {
                    best = score;
                    winner = p;
                }
            }
        if (winner == origin)
            continue;
        if (!--busy.at(anchor))
            busy.erase(anchor);
        ++busy[cell(cx(winner.x), cz(winner.z))];
        rows.push_back({uint16_t(id), int8_t(std::lround((winner.x - origin.x) / 384.)),
                        int8_t(std::lround((winner.z - origin.z) / 384.))});
        std::cout << place.name << " distance " << int(flat(winner, origin)) << " m, relief " << int(relief)
                  << " -> " << int(terrain(winner, survey(winner).elevation)) << "\n";
    }
    return rows;
}
} // namespace
int main(int argc, char** argv) {
    if (argc < 2)
        return 2;
    std::filesystem::path root = argv[1];
    loadPlaces(root);
    loadCoast(root);
    auto rows = fitTerraces();
    std::ofstream out(argc > 2 ? std::filesystem::path(argv[2]) : root / "terraces.bin", std::ios::binary);
    uint32_t count = uint32_t(rows.size());
    out.write("FTLAND01", 8);
    out.write(reinterpret_cast<char*>(&count), 4);
    out.write(reinterpret_cast<const char*>(rows.data()), std::streamsize(count * 4));
    out.close();
    std::cout << count << " terrace adjustments, " << 12 + count * 4 << " bytes\n";
    return out ? 0 : 1;
}
