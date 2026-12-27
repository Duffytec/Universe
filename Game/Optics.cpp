#include "Optics.h"
namespace tide {
// In the plane of each null geodesic, u = M/r obeys u'' + u = 3 u².
// RK4 over azimuth. Stop at the horizon (u=1/2) or infinity (u=0).
std::vector<float> opticalTable() {
    constexpr double h = 2 * pi / (angles - 1);
    std::vector<float> table((angles + 1) * columns);
    auto accel = [](double u) { return 3 * u * u - u; };
    for (int i = 0; i < columns; ++i) {
        double alpha = pi * (i + .5) / columns;
        double u = 1. / orbitM;
        double v = u * sqrt(1. - 2 * u) / tan(alpha);
        double escape = -1.;
        for (int j = 0; j < angles; ++j) {
            table[j * columns + i] = float(u);
            double k1 = accel(u), a = v + .5 * h * k1, k2 = accel(u + .5 * h * v);
            double b = v + .5 * h * k2, k3 = accel(u + .5 * h * a), c = v + h * k3, k4 = accel(u + h * b);
            double next = u + h / 6 * (v + 2 * (a + b) + c);
            v += h / 6 * (k1 + 2 * (k2 + k3) + k4);
            if (next <= 0) {
                escape = h * (j + u / (u - next));
                break;
            }
            if (next >= .5) {
                for (int k = j + 1; k < angles; ++k)
                    table[k * columns + i] = .5f;
                break;
            }
            u = next;
        }
        table[angles * columns + i] = float(escape);
    }
    return table;
}
// The two local charts are fixed over a short flight. Reproject the same catalogue
// once per observer, including the change in apparent magnitude with distance.
std::vector<uint8_t> celestial(const Catalog& catalog, int side, int w, int h) {
    std::vector<uint8_t> pixels(w * h * 3);
    for (const Star& s : catalog.stars) {
        V p = V(s.x, s.z, s.y) - V(origin[side].x, origin[side].z, origin[side].y);
        double d = length(p);
        if (d < .001)
            continue;
        double mag = s.absmag + 5 * log10(d) - 5;
        if (mag > 8.5)
            continue;
        double u = (atan2(p.z, p.x) / pi * .5 + .5) * w - .5;
        double v = (asin(p.y / d) / pi + .5) * h - .5;
        double lum = std::min(3., .106 * pow(1.56, 8. - mag));
        V col = mix(V(.61, .77, 1), V(1, .978, .932), saturate((s.ci + .25) / .89));
        col = mix(col, V(1, .54, .268), saturate((s.ci - .64) / 1.52));
        int extent = mag < 3 ? 7 : 2;
        for (int i = int(u) - extent; i <= int(u) + extent; ++i)
            for (int j = int(v) - extent; j <= int(v) + extent; ++j) {
                if (j < 0 || j >= h)
                    continue;
                double r = (u - i) * (u - i) + (v - j) * (v - j);
                double value = lum * (exp(-r / (.46 + .25 * lum)) + (mag < 3 ? .092 * exp(-r * .098) : 0.));
                int k = 3 * (j * w + (i + w) % w);
                for (int m = 0; m < 3; m++)
                    pixels[k + m] = uint8_t(std::min(255., pixels[k + m] + value * col[m] * 255));
            }
    }
    return pixels;
}
std::vector<uint8_t> waves(int w) {
    Random rng{96543u};
    std::vector<double> grid(w * w), sum(w * w);
    std::vector<uint8_t> pixels(w * w * 4);
    for (double& n : grid)
        n = rng.next();
    auto idx = [w](int x, int y) { return (x & (w - 1)) + w * (y & (w - 1)); };
    auto lerp = [](double a, double b, double t) { return a + (b - a) * t; };
    for (int y = 0; y < w; ++y)
        for (int x = 0; x < w; ++x) {
            int k = idx(x, y);
            double weight = .49;
            for (int s = 32; s; s /= 2) {
                int a = x / s, b = y / s;
                auto at = [&](int i, int j) { return grid[idx(i % (w / s), j % (w / s))]; };
                double u = smooth((x % s) / double(s)), v = smooth((y % s) / double(s));
                sum[k] +=
                    weight * lerp(lerp(at(a, b), at(a + 1, b), u), lerp(at(a, b + 1), at(a + 1, b + 1), u), v);
                weight *= .52;
            }
            pixels[k * 4] = uint8_t(255 * grid[k]);
            pixels[k * 4 + 1] = uint8_t(255 * saturate(sum[k]));
        }
    for (int y = 0; y < w; ++y)
        for (int x = 0; x < w; ++x) {
            int k = idx(x, y) * 4;
            pixels[k + 2] = uint8_t(255 * saturate(.5 + 4.2 * (sum[idx(x - 1, y)] - sum[idx(x + 1, y)])));
            pixels[k + 3] = uint8_t(255 * saturate(.5 + 4.2 * (sum[idx(x, y - 1)] - sum[idx(x, y + 1)])));
        }
    return pixels;
}
} // namespace tide
