#include "World.h"
#include <iostream>
#include <stdexcept>

using namespace tide;
namespace {
void check(bool condition, const char* what) {
    if (!condition)
        throw std::runtime_error(what);
}
} // namespace
int main(int argc, char** argv) {
    if (argc < 2)
        return 1;
    loadLunarStates(argv[1]);
    // Pixel centres from the original MEGT90N000EB. North down, east positive.
    struct Spot {
        int j, i, h;
    };
    constexpr Spot samples[] = {{1162, 3631, 21171}, {1965, 995, -8177},  {1440, 0, -1544},
                                {10, 2880, -2004},   {2200, 5012, -3283}, {16, 5759, -2274},
                                {2209, 27, 1290},    {2001, 2051, 1919},  {1901, 4022, 4919}};
    for (auto s : samples) {
        Geo p{wrap((s.i + .5) * pi / 2880.), pi * .5 - (s.j + .5) * pi / 2880.};
        double h = marsRelief(p);
        check(std::abs(h - s.h) <= 128.00001, "MOLA direction, datum or unit");
        if (s.h == 21171 || s.h == -8177)
            std::cout << "MOLA " << s.h << " region " << h << " m\n";
    }
    check(fabs(marsRelief({0., pi * .5}) + 1958.0637) < 30. && fabs(marsRelief({0., -pi * .5}) - 3838.74) < 30.,
          "polar datum");
    double maxError = 0.;
    for (int j = -900; j <= 900; j++) {
        double lat = j * pi / 1800.;
        maxError = std::max(maxError, fabs(marsRelief({pi - 1.e-11, lat}) - marsRelief({-pi + 1.e-11, lat})));
        Geo p{wrap(2.399963 * j), lat};
        V n = moonNormal(p);
        auto patch = MoonGround(n, true);
        check(fabs(patch.floor(0., 0.)) < 1.e-5 && length(patch.slope(0., 0.)) > .99999, "ground normal");
        V shift{j * .25, 0., -1.3 * j};
        MoonPatch grid(n, true);
        check(length(grid.point(grid.cell(shift)) - shift) < 1.e-6, "surface patch");
        auto a = marsFrame(1234. * j), b = marsFrame(1234. * j + 1.);
        check(length(n - a.local(a.global(n))) < 1.e-11 && length(a.x.Cross(a.y) - a.z) < 1.e-11, "rotation");
        check(length(b.x - a.x - a.y.Cross(a.x) * marsOmega) < 4.e-9, "sidereal rate");
    }
    check(maxError < .001, "MOLA seam");
    std::cout << "MOLA max seam " << maxError << " m\n";
    if (argc > 2) {
        // An exhaustive pass over the packed shader/CPU atlas, no reference
        // raster required in an installed game.
        double lo = 1.e6, hi = -1.e6, sum = 0.;
        for (int j = 0; j < 2880; j++)
            for (int i = 0; i < 5760; i++) {
                double h = marsRelief({(i + .5) * pi / 2880. - pi, pi * .5 - (j + .5) * pi / 2880.});
                lo = std::min(lo, h);
                hi = std::max(hi, h);
                sum += h;
            }
        std::cout << "cells " << lo << " " << hi << " " << sum / (5760. * 2880.) << "\n";
        check(lo > -8310. && lo < -8090. && hi > 21055. && hi < 21300. &&
                  std::abs(sum / (5760. * 2880.) + 721.1) < 2.,
              "global extremes");
    }
}
