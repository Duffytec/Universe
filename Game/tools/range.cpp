// Offline cylindrical relief bake. The runtime can recolour light, snow and
// atmospheric perspective independently, with a single filtered lookup.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <vector>
namespace {
constexpr int W = 3072, H = 512;
constexpr double pi = 3.141592653589793;
double clamp01(double a) {
    return std::clamp(a, 0., 1.);
}
double ease(double a) {
    a = clamp01(a);
    return a * a * (3. - 2. * a);
}
double hash(int x, int z) {
    uint32_t s = uint32_t(x) * 0x81aac577u + uint32_t(z) * 0x71c07e31u;
    s = (s ^ (s >> 16)) * 0x85ebca6bu;
    s = (s ^ (s >> 13)) * 0xc2b2ae35u;
    return ((s ^ (s >> 16)) >> 8) * (1. / 8388608.) - 1.;
}
double n(double x, double z) {
    int i = int(std::floor(x)), j = int(std::floor(z));
    double u = ease(x - i), v = ease(z - j);
    return (1. - v) * ((1. - u) * hash(i, j) + u * hash(i + 1, j)) +
           v * ((1. - u) * hash(i, j + 1) + u * hash(i + 1, j + 1));
}
double mountain(double x, double z, double d) {
    // Kilometres. The valley cuts through folded, anisotropic rock.
    double u = .91 * x + .42 * z + .29 * n(.44 * x, .44 * z);
    double v = -.42 * x + .91 * z + .31 * n(.35 * x + 11., .35 * z);
    double ridge = 1. - std::abs(n(.485 * u, .373 * v));
    double h = 1.36 + .74 * n(.31 * x + 7.5, .27 * z) + 1.02 * ridge * ridge;
    double gain = .35;
    u *= .88;
    v *= .63;
    for (int i = 0; i < 8; i++) {
        double r = 1. - std::abs(n(u, v));
        h += gain * (r * r - .49);
        gain *= .51 * (.63 + .43 * r);
        double a = u;
        u = 2.04 * u + .24 * v + 7.4;
        v = 2.01 * v - .24 * a + 4.1;
    }
    // Carve branching chutes along the fall line. Their depth varies with
    // position rather than absolute altitude, avoiding contour stripes.
    double warp = .094 * n(2.68 * x, 2.68 * z) + .029 * n(8.6 * x, 8.6 * z);
    double spur = std::abs(n(5. * (x + .35 * z + warp), 1.46 * (z - .35 * x)));
    double flutes = .031 * std::abs(n(17.7 * (x + .31 * z + warp), 3.8 * z)) + .076 * spur;
    double shoulders = .27 * n(.25 * x - 6., .56 * z - 8.) + .1 * n(1.8 * x - 2., .41 * z + 2.);
    double relief = h + .19 * ridge * ridge + shoulders - flutes;
    return relief * (.12 + .88 * ease((d - .94) / 4.35)) - .43 - .65 * (1. - ease((d - .7) / 2.1));
}
uint8_t pack(double x) {
    return uint8_t(std::round(255. * clamp01(x)));
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 2)
        return 2;
    std::vector<uint8_t> out(W * H * 4);
    double maximum = 0;
    for (int i = 0; i < W; ++i) {
        double a = ((i + .5) / W - .5) * 2 * pi, dx = std::cos(a), dz = std::sin(a);
        int next = 0;
        for (double d = .85; d < 12.8 && next < H; d += .0031 + .0009 * d) {
            double x = d * dx, z = d * dz, h = mountain(x, z, d), q = h / d;
            maximum = std::max(maximum, q);
            int top = std::min(H, int(std::floor((q + .19) * H / .99 + .5)));
            if (top <= next)
                continue;
            double e = .002 + .0011 * d;
            double gx = (mountain(x + e, z, d) - mountain(x - e, z, d)) / (2 * e);
            double gz = (mountain(x, z + e, d) - mountain(x, z - e, d)) / (2 * e);
            double ny = 1. / std::sqrt(1 + gx * gx + gz * gz);
            double folded = n(2.81 * x, 2.81 * z) * .085 + n(10. * x, 10. * z) * .044;
            double light = std::max(0., (.39 + .7 * gx + .60 * gz) * ny);
            double shade = 1.;
            if (light > .02)
                for (double t = .024; t < 2.5; t *= 1.46) {
                    double u = x - .76 * t, v = z - .65 * t;
                    double excess = mountain(u, v, std::hypot(u, v)) - h - .44 * t;
                    shade = std::min(shade, clamp01(.61 - excess / (.04 * t + .001)));
                    if (shade == 0.)
                        break;
                }
            double dust = n(39. * x, 39. * z) * .08 + n(150. * x, 150. * z) * .065;
            double snow = ease((ny - .56 + .087 * (h - 1.28) + dust + folded - .025 * gx) / .23) *
                          ease((h - .18 + folded) * 2.95);
            double brightness = .045 + .179 * ny + .78 * light * (.23 + .77 * shade) + .26 * dust;
            for (; next < top; ++next) {
                auto p = &out[4 * (next * W + i)];
                p[0] = pack(brightness);
                p[1] = pack(snow);
                p[2] = pack((d - .75) / 11.3);
                p[3] = 255;
            }
        }
    }
    std::ofstream f(argv[1], std::ios::binary);
    f.write(reinterpret_cast<const char*>(out.data()), out.size());
    std::cout << "baked " << W << "x" << H << " horizon, highest slope " << maximum << "\n";
    return f ? 0 : 1;
}
