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
            auto h = surfaceHeight(zone, key.x + key.step * i, key.z + key.step * j);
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
