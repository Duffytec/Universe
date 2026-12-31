#include "Landscape.h"
#include "Practice.h"
#include "Promenade.h"
#include "World.h"
#include <iostream>
#include <chrono>
#include <future>

using namespace tide;
namespace {
// Reference without caching. Keep the native triangle diagonal and bridge layer.
double direct(double x, double z, bool bed) {
    if (portDeck(x, z))
        return 0.;
    if (Esplanade::covers(x, z))
        return Esplanade::height(x, z);
    double a = spacing * floor(x / spacing), b = spacing * floor(z / spacing);
    double u = (x - a) / spacing, v = (z - b) / spacing;
    auto at = [&](double x, double z) { return earthKnot(x, z, nullptr, bed); };
    if (u == 0. && v == 0.)
        return at(x, z);
    double h0 = at(a + spacing, b), h1 = at(a, b + spacing);
    return u + v <= 1. ? (1. - u - v) * at(a, b) + u * h0 + v * h1
                       : (u + v - 1.) * at(a + spacing, b + spacing) + (1. - v) * h0 + (1. - u) * h1;
}
bool original(V p, double r) {
    if (std::max(std::abs(p.x) - 352., std::abs(p.z + 32.) - 282.) < 36. || developed(p.x, p.z, .62))
        return false;
    double pad = r + 1.34;
    for (int j = int(floor((p.z - pad) / 8.)); j <= int(floor((p.z + pad) / 8.)); ++j)
        for (int i = int(floor((p.x - pad) / 8.)); i <= int(floor((p.x + pad) / 8.)); ++i) {
            Prop q = vegetation(i, j);
            if (q.type == Prop::None || q.type == Prop::Shrub || p.y + 1.91 < q.p.y || p.y >= q.p.y + q.height)
                continue;
            if (flat(p, q.p) < r + q.height * (q.type == Prop::Boulder ? .68 : .025))
                return true;
        }
    return false;
}
int exercise(V origin, bool bench) {
    double elapsed[2]{};
    double sum[2]{};
    int contacts[2]{}, n = bench ? 300000 : 5200;
    std::vector<double> heights(n);
    std::vector<uint8_t> bits(n);
    for (int pass = 0; pass < 2; ++pass) {
        auto t = std::chrono::steady_clock::now();
        for (int i = 0; i < n; ++i) {
            auto p = origin + forward(.943) * (.11 * ((i / 4) % 18000)) + right(.943) * ((i % 4) * 1.22 - 1.83);
            double r = (i & 1) ? 1.15 : 1.67;
            p.y = pass ? earthFloor(p.x, p.z) : direct(p.x, p.z, true);
            bool hit = pass ? fieldObstacle(p, r) : original(p, r);
            sum[pass] += p.y;
            contacts[pass] += hit;
            if (!pass) {
                heights[i] = p.y;
                bits[i] = hit;
            } else if (bits[i] != hit || std::abs(heights[i] - p.y) > 1.e-8)
                throw std::runtime_error("terrain contact mismatch");
        }
        elapsed[pass] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    }
    for (int i = -50; i <= 50; ++i) {
        V p = origin + V{i * 64., 0., i * 128.};
        for (int side : {0, 1, 0}) {
            double x = p.x + side * (59. + 1. / 7.), z = p.z + side * .183;
            if (std::abs(direct(x, z, true) - earthFloor(x, z)) > 1.e-8 ||
                std::abs(direct(x, z, false) - surfaceHeight(0, x, z)) > 1.e-8)
                throw std::runtime_error("wrapped cell");
        }
    }
    if (bench)
        std::cout << n << " probes, " << contacts[0] << " contacts, reference " << elapsed[0]
                  << " ms, resident " << elapsed[1] << " ms\n";
    return contacts[1];
}
} // namespace
int main(int argc, char** argv) {
    bool bench = argc > 2 && std::string(argv[2]) == "--bench";
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    std::vector<std::future<int>> workers;
    int count = 0;
    for (int region : {0, 1, 2, 5}) {
        Game g;
        startSurvey(g, region, true);
        if (bench)
            count += exercise(g.body.pos, true);
        else
            workers.push_back(std::async(std::launch::async, exercise, g.body.pos, false));
    }
    for (auto& job : workers)
        count += job.get();
    for (int i = 0; i < 60; ++i) {
        V p{i * 2. - 112., 0., i * 1.3 - 77.};
        double values[4]{};
        for (int j = 0; j < 4; ++j)
            values[j] = surfaceHeight(j, p.x, p.z);
        for (int j = 3; j >= 0; --j)
            if (values[j] != surfaceHeight(j, p.x, p.z))
                return 2;
    }
    std::cout << "Matching ground and vegetation contacts " << count << "\n";
    return count > 1 ? 0 : 1;
}