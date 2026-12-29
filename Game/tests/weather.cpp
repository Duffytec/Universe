#include "Weather.h"
#include <iostream>
#include <fstream>
#include <stdexcept>
using namespace tide;
namespace {
void check(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
bool close(double a, double b) {
    return std::abs(a - b) < 1.e-7;
}
double angle(double a, double b) {
    return std::remainder(a - b, 1.);
}
} // namespace
void skyUpdates(const CloudAtlas& atlas) {
    auto bakes = cloudCells();
    check(bakes.size() == cloudResolution * cloudResolution * cloudResolution && bakes == cloudCells(),
          "non-repeatable cloud relief");
    auto extremes = std::minmax_element(bakes.begin(), bakes.end());
    check(*extremes.first < 7 && *extremes.second > 250, "empty cloud brick");
    CloudWindow window;
    V light = unit(V{.535, .738, .337});
    V home = groundPoint(harbour) + V{0., 32., 0.};
    double t = 339.7;
    for (int s : {384, 576, 768}) {
        auto first = window.advance(s, atlas.site(home, t), light, t);
        check(first.from == 0 && first.rows == s && first.layer == window.current, "missing initial bake");
        for (int j = 0; j < 42; ++j) {
            t += .01;
            check(!window.advance(s, atlas.site(home, t), light, t).rows, "unnecessary refresh");
        }
        home.z += 32.;
        for (int j = 0; j < 24; ++j) {
            t += .013;
            auto slice = window.advance(s, atlas.site(home, t), light, t);
            check(slice.rows == s / 24 && slice.from == j * slice.rows && slice.layer != window.current,
                  "strip overlap");
            check(j == 23 || !window.transition, "partial image displayed");
        }
        check(window.transition > 0., "missing map swap");
        int old = window.current;
        for (int j = 0; j < 40; ++j) {
            t += .013;
            check(!window.advance(s, atlas.site(home, t), light, t).rows, "overlap during blend");
        }
        check(!window.transition && window.current != old, "unfinished lens blend");
        auto next = window.advance(s, atlas.site(home + V{-41., 0., 0.}, t), light, t);
        check(next.rows == s / 24 && next.layer == old, "wrong next image");
        home.x += 1000039.;
        auto jump = window.advance(s, atlas.site(home, t), light, t);
        check(jump.rows == s && !window.transition && !window.writing, "restore while updating");
        t += 2108.;
        check(window.advance(s, atlas.site(home, t), light, t).rows == s, "fast forward");
    }
    auto a = atlas.site(home, t);
    a.u = .99999;
    a.v = .000001;
    auto b = a;
    b.u = .00001;
    b.v = .999999;
    CloudWindow::Snapshot snap{a, light, t};
    auto proj = snap.shift(b);
    check(close(proj.x, .00002 * Weather::width / (a.height + 325.)) &&
              close(proj.z, -.000002 * Weather::width / (a.height + 325.)) && proj.y == 1.,
          "clock wrap projection");
}
int main(int argc, char** argv) {
    auto data = std::filesystem::path(argc > 1 ? argv[1] : "Game/data");
    CloudAtlas atlas;
    std::vector<uint8_t> b(CloudAtlas::bytes);
    b[0] = 224;
    b[1] = 28;
    for (int i = 0; i < 16; ++i) {
        int bit = i * 3;
        unsigned val = (i & 7) << (bit % 8);
        b[2 + bit / 8] |= val & 255u;
        if (bit / 8 != 5)
            b[3 + bit / 8] |= val >> 8;
    }
    std::copy_n(b.begin(), 8, b.end() - 8);
    std::swap(b[b.size() - 8], b[b.size() - 7]);
    atlas.initialise(b);
    auto texel = [&](int i, int j) {
        return atlas.column(
            {((i + .5) / CloudAtlas::width - .5) * 2. * pi, ((j + .5) / CloudAtlas::height - .5) * pi}, 0.);
    };
    for (int k = 0; k < 16; ++k) {
        double longCode[] = {224, 28, 196, 168, 140, 112, 84, 56};
        double shortCode[] = {28, 224, 67.2, 106.4, 145.6, 184.8, 0, 255};
        check(close(texel(k % 4, k / 4) * 255., longCode[k & 7]), "seven-step RGTC1");
        check(close(texel(CloudAtlas::width - 4 + k % 4, CloudAtlas::height - 4 + k / 4) * 255.,
                    shortCode[k & 7]),
              "five-step RGTC1");
    }
    check(close(atlas.column({-pi, -pi / 2}, 0.), 112. / 255.), "longitude repeat and pole clamp");
    std::ifstream input(data / "clouds.bin", std::ios::binary);
    for (int i = 0; i < CloudAtlas::level; ++i)
        input.seekg(((4096 >> i) * (2048 >> i)) / 2, std::ios::cur);
    check(bool(input.read(reinterpret_cast<char*>(b.data()), b.size())), "missing weather atlas");
    atlas.initialise(b);
    check(std::abs(atlas.column(harbour, 0.) - .085) < .002, "harbour cloud tiepoint");
    check(std::abs(atlas.column({-74. * pi / 180., 40.7 * pi / 180.}, 43200.) - .791) < .002,
          "shifted longitude");
    loadRelief(data, GroundData::Terrain);
    skyUpdates(atlas);
    double minCover = 1., maxCover = 0., discontinuity = 0., driftError = 0.;
    int points = 0;
    for (int j = -87; j <= 87; j += 3)
        for (int i = -180; i <= 180; i += 3) {
            Geo g{i * pi / 180., j * pi / 180.};
            auto p = groundPoint(g);
            const double t = 219730000. + j * 317 + i * 134.;
            check(close(atlas.column(g, t), atlas.column(g, t - Weather::driftPeriod)), "time wrap");
            check(close(atlas.column({g.lon + 2. * pi, g.lat}, t), atlas.column(g, t)), "longitude seam");
            auto x = atlas.site(p, t), y = atlas.site(p + V{.1, .04, -.07}, t + .01);
            check(x.cover >= 0. && x.cover <= 1. && x.mist >= 0. && x.mist <= 1. && x.sediment >= 0. &&
                      x.sediment <= 1.,
                  "unbounded weather");
            check(x.height >= 1. && x.visible >= 0. && x.visible <= 1., "ceiling");
            driftError =
                std::max({driftError, std::abs(angle(y.u, x.u) * Weather::width - (.1 - 9.75 * .01)),
                          std::abs(angle(y.v, x.v) * Weather::width - (-.07 + 2.26 * .01)),
                          std::abs(angle(y.highU, x.highU) * 2. * Weather::width - (.1 - 22.14 * .01)),
                          std::abs(angle(y.highV, x.highV) * 2. * Weather::width - (-.07 - .91 * .01))});
            minCover = std::min(minCover, x.cover);
            maxCover = std::max(maxCover, x.cover);
            discontinuity = std::max(std::abs(y.cover - x.cover), discontinuity);
            ++points;
        }
    std::cout << "motion error " << driftError << " m" << std::endl;
    check(driftError < .000005, "cloud displacement");
    check(discontinuity < .002 && minCover < .12 && maxCover > .92, "weather variation");
    std::cout << points << " global probes, cloud range " << minCover << " to " << maxCover
              << ", maximum change " << discontinuity << ", compressed bytes " << b.size() << "\n";
}
