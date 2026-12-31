#include "World.h"
#include "Landscape.h"
#include <iostream>
#include <cstdlib>
using namespace tide;
#define TEST(c)                                                                                                \
    do {                                                                                                       \
        if (!(c)) {                                                                                            \
            std::cerr << __LINE__ << " failed " << #c << "\n";                                                 \
            std::exit(1);                                                                                      \
        }                                                                                                      \
    } while (0)
int main(int argc, char** argv) {
    if (argc > 1)
        loadRelief(argv[1]);
    auto origin = valleyOrigin();
    std::cout << "Snow valley datum " << valleyDatum() << " m; grid offset " << origin.x << " " << origin.z
              << "\n";
    TEST(flightDistance(geography(origin), valleyGeo) < 1.43);
    for (int i = -480; i <= 480; i++) {
        double z = i * 19.633;
        double x = 38.411 * sin(i * .33);
        double h = surfaceHeight(3, x, z) + valleyDatum();
        TEST(fabs(h - surfaceHeight(0, origin.x + x, origin.z + z)) < 1.e-5);
    }
    int parentKnots = 0;
    double worstNormal = 0.;
    const V snow = groundPoint({86.925 * pi / 180., 27.989 * pi / 180.});
    int earthKnots = 0;
    for (int site : {2, 3, 0})
        for (int step = 2; step <= 32; step *= 2)
            for (int side : {-1, 1}) {
                Landscape::Tile large, small;
                large.origin = {-32 * step * side, -32 * step, 2 * step};
                if (!site) {
                    large.origin.x += int(std::round(snow.x / (32. * step))) * 32 * step;
                    large.origin.z += int(std::round(snow.z / (32. * step))) * 32 * step;
                }
                auto parent = Landscape::build(large, site);
                for (int face = 0; face < 4; ++face) {
                    int tx = 8 * (face & 1), tz = 8 * (face >> 1);
                    small.origin = {large.origin.x + 2 * step * tx, large.origin.z + 2 * step * tz, step};
                    auto child = Landscape::build(small, site);
                    for (int i = 0; i <= 16; i += 2)
                        for (int j = 0; j <= 16; j += 2) {
                            auto& v = child[i + 17 * j];
                            auto& p = parent[tx + i / 2 + 17 * (tz + j / 2)];
                            TEST(v.y == p.y);
                            int code = int(v.normal.y);
                            if (!site) {
                                if (code <= 1) {
                                    TEST(v.normal.y >= -1.f && v.normal.y <= 1.f);
                                    continue;
                                }
                                ++earthKnots;
                                TEST(v.y >=
                                     regionAt(small.origin.x + i * step, small.origin.z + j * step).snow);
                            }
                            TEST(code > 1 && code < (1 << 24));
                            double dx = ((code % 4096) - 2048) / 2047.;
                            double dz = ((code / 4096) - 2048) / 2047.;
                            auto expected = unit({p.normal.x,
                                                  sqrt(std::max(.000001, 1. - double(p.normal.x) * p.normal.x -
                                                                             double(p.normal.z) * p.normal.z)),
                                                  p.normal.z});
                            auto actual = unit({dx, std::max(.0001, 1. - fabs(dx) - fabs(dz)), dz});
                            worstNormal = std::max(worstNormal, length(actual - expected));
                            ++parentKnots;
                        }
                }
            }
    TEST(earthKnots > 2800);
    std::cout << earthKnots << " high altitude Earth knots\n";
    TEST(worstNormal < .0015);
    std::cout << parentKnots << " parent slope knots; max error " << worstNormal << "\n";
    // Force an asynchronous ring on one planet and move to the same x,z
    // on another planet before the worker is ready. Check the uploaded bytes.
    Landscape land;
    int uploads = 0;
    std::vector<Landscape::Pixels> atlas(Landscape::capacity);
    auto send = [&](int slot, const auto& image) {
        ++uploads;
        atlas.at(slot) = image;
    };
    for (int zone : {3, 2, 0, 3, 2}) {
        V v{3484., 0., -2664.};
        uploads = 0;
        auto begin = std::chrono::steady_clock::now();
        land.update(v, send, zone);
        auto cold = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
        TEST(uploads == (int)land.active.size() && uploads > 100 && uploads <= Landscape::capacity);
        for (int slot : land.active) {
            auto& tile = land.cache.at(slot);
            auto key = tile.origin;
            int i = 13, j = 7;
            double x = key.x + key.step * i, z = key.z + key.step * j;
            // Far-only pages on Earth exclude small roads and buildings.
            // All nearby and non-Earth pages retain exact contact heights.
            auto h = zone == 0 && key.step > 64 ? naturalElevation(x, z) : surfaceHeight(zone, x, z);
            TEST(atlas[slot][i + Landscape::samples * j].y == float(h));
        }
        int first = uploads;
        for (int i = 0; i < 1200; ++i)
            land.update(v, send, zone);
        TEST(uploads == first);
        std::cout << "Zone " << zone << ", " << first << " initial pages in " << cold
                  << " ms, unchanged uploads 0\n";
        land.update(v + V(32., 0., -32.), send, zone);
    }
    land.synchronous = true;
    for (int i = 0; i < 10; ++i) {
        V p(3488. + 8. * i, 0., -2680. + 8. * i);
        land.update(p, send, 2);
        TEST(!land.loading() && land.anchor == p);
    }
    land.synchronous = false;
    // The last ring carrying road grading blends to the unmodified DEM at
    // the coarse edge. Exercise both sides of each shared edge, including
    // negative coordinates, irregular coastlines and the authored valley.
    int seams = 0;
    for (auto p : {V{2212., 0., -1372.}, V{-5813., 0., 2193.}, origin + V{0., 0., 6400.},
                   groundPoint({121.47 * pi / 180., 31.23 * pi / 180.})}) {
        land.update(p, send, 0);
        int before = seams;
        for (int a : land.active) {
            auto from = land.cache[a].origin;
            if (from.step != 64)
                continue;
            for (int b : land.active) {
                auto to = land.cache[b].origin;
                if (to.step != 128)
                    continue;
                for (int dir = 0; dir < 4; ++dir) {
                    for (int k = 0; k <= 16; k += 2) {
                        int i = dir < 2 ? k : dir == 2 ? 0 : 16, j = dir < 2 ? (dir == 1 ? 16 : 0) : k;
                        int x = from.x + i * 64, z = from.z + j * 64;
                        int u = (x - to.x) / 128, v = (z - to.z) / 128;
                        if (u < 0 || u > 16 || v < 0 || v > 16)
                            continue;
                        const auto& sample = atlas[a][i + 17 * j];
                        const auto& coarse = atlas[b][u + 17 * v];
                        TEST(sample.normal.y == coarse.y);
                        TEST(std::max(std::abs(x - land.anchor.x), std::abs(z - land.anchor.z)) >= 3072.);
                        TEST(std::isfinite(coarse.normal.x) && std::isfinite(coarse.normal.z));
                        ++seams;
                    }
                }
            }
        }
        TEST(seams - before > 80);
    }
    std::cout << seams << " equal positions on the graded-to-remote boundary\n";
    Game g;
    g.stage = 5;
    g.command(Command::Peaks);
    for (int j = 1; j <= 2; j++) {
        g.changeSkis(true, j);
        auto p = g.body.pos;
        TEST(g.ski.on && g.alpine && p.z < -1000.);
        double top = 0.;
        int step = 0;
        int pages = 0;
        for (; step < 31500 && g.body.pos.z < 110.; step++) {
            g.step({});
            top = std::max(top, length(g.ski.v));
            if (!(step % 100))
                pages = std::max(pages, g.snowField.resident());
            TEST(g.ski.on && std::isfinite(g.body.pos.y));
            TEST(g.body.pos.y >= g.floorAt(g.body.pos) - .0001);
            if (step == 2474) {
                auto file = std::filesystem::path("highlands.tmp");
                Game back;
                TEST(g.save(file) && back.load(file) && back.ski.on);
                TEST(length(g.body.pos - back.body.pos) < 1.e-6);
                std::filesystem::remove(file);
            }
        }
        auto b = g.body.pos;
        std::cout << "Slope " << j + 1 << " passive descent in " << step / 120. << "s, " << g.ski.run
                  << "m travelled drop " << g.ski.drop << "m, altitude change " << p.y - b.y << "m peak speed "
                  << top << "m/s; xz " << b.x << ", " << b.z << " pages " << pages << "\n"
                  << std::flush;
        TEST(p.y - b.y > 300. && b.z > 109. && pages <= SnowField::width * SnowField::width);
    }
    g.command(Command::Recall);
    TEST(flat(g.body.pos, {}) < 2.);
    g.command(Command::Peaks);
    TEST(g.expedition(geography(origin + V(0., 0., -2850.))));
    TEST(g.alpine && fabs(g.body.pos.z + 2850.) < 1. && flat(g.mapPoint(g.location()), g.body.pos) < .001);
    TEST(g.expedition(harbour) && !g.alpine);
    g.system = 2;
    g.body = {{211., 0., 0.}, pi / 2., 0.};
    g.body.pos.y = g.floorAt(g.body.pos);
    Control c;
    c.move = 1.;
    for (int i = 0; i < 1100; i++)
        g.step(c);
    std::cout << "Red plain final position " << g.body.pos.x << " / " << g.body.pos.z << "\n";
    TEST(g.body.pos.x > 230.);
}
