#pragma once
#include "Basis.h"
#include <vector>

namespace tide {
// A world-aligned irradiance field for street surfaces outside headlight
// range. Built only after sunset when a new street batch is published.
// No camera rotation, clock tick or vehicle movement rebuilds it in place.
struct NightStreets {
    static constexpr int side = 384, step = 3, cells = side * side;
    static constexpr int radius = 7, phases = 4, width = radius * 2 + 1;
    static constexpr float peak = 3.2f;
    std::vector<uint8_t> image;
    V corner;
    // One dusk switch drives the luminaire, ground, wall and car paint.
    static float power(double sunHeight) { return float(smooth((.041 - sunHeight) / .168)); }
    static double reach(int quality) { return quality == 2 ? 481. : quality == 1 ? 354. : 237.; }

    // Integrate the same falloff as a 6.37 m road lantern on level ground.
    // Four sub-texel positions per axis prevent poles jumping to grid centres.
    struct Lens {
        uint8_t taps[phases][phases][width][width];
        Lens() {
            for (int v = 0; v < phases; ++v)
                for (int u = 0; u < phases; ++u)
                    for (int r = 0; r < width; ++r)
                        for (int c = 0; c < width; ++c) {
                            double x = (c - radius - double(u) / phases) * step;
                            double z = (r - radius - double(v) / phases) * step;
                            double sq = 6.37 * 6.37 + x * x + z * z;
                            double lux = 2.69 * (6.37 / std::sqrt(sq)) * (1. - smooth((sq - 236.) / 277.)) /
                                         (1. + .0194 * sq);
                            taps[v][u][r][c] = uint8_t(std::round(255. * lux / peak));
                        }
        }
    };
    NightStreets(const std::vector<F>& poles, V centre, V origin) : image(cells) {
        static const Lens lens;
        auto snap = [](double v) { return (std::round(v / step) - side / 2) * step; };
        corner = {snap(centre.x), 0., snap(centre.z)};
        V delta = origin - corner;
        auto axis = [](double q) { return int(std::floor((q / step - .5 + radius) * phases + .5)); };
        for (F light : poles) {
            int a = axis(delta.x + light.x), b = axis(delta.z + light.z);
            if (a < 0 || b < 0 || a >= (side + width - 1) * phases || b >= (side + width - 1) * phases)
                continue;
            int x = a / phases - 2 * radius, z = b / phases - 2 * radius;
            auto& taps = lens.taps[b % phases][a % phases];
            int endX = std::min(width, side - x), endZ = std::min(width, side - z);
            for (int r = std::max(0, -z); r < endZ; ++r) {
                auto row = (z + r) * side + x;
                for (int c = std::max(0, -x); c < endX; ++c) {
                    auto& dst = image[row + c];
                    dst = uint8_t(std::min(255, int(dst) + taps[r][c]));
                }
            }
        }
    }
};
} // namespace tide
