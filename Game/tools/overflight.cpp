// Offline camera-independent four-level ground cache around the launch point.
// Uses the same terrain function and the same immutable meshes as gameplay.
#include "Scene.h"
#include <fstream>
#include <iostream>
using namespace tide;
constexpr int n = 512;
static uint8_t byte(double d) {
    return uint8_t(std::clamp(std::round(d * 255.), 0., 255.));
}
int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: overflight Game/data output.rgba\n";
        return 1;
    }
    std::filesystem::path data(argv[1]);
    loadRelief(data);
    std::ofstream f(argv[2], std::ios::binary);
    if (!f)
        return 1;
    Scene town;
    town.build(0);
    for (double step : {2., 8., 32., 128.}) {
        struct Sample {
            V albedo{};
            double h = 0, top = -1.e9;
            bool roof = false;
        };
        std::vector<Sample> map(n * n);
        auto world = [=](int i) { return (i + .5 - n / 2) * step; };
        auto idx = [=](double p) { return int(std::clamp(floor(p / step + n / 2.), 0., n - 1.)); };
        for (int j = 0; j < n; j++)
            for (int i = 0; i < n; i++) {
                double x = world(i), z = world(j);
                auto& cell = map[i + n * j];
                Pavement strip;
                cell.h = cell.top = earthKnot(x, z, &strip);
                if (cell.h < -2.)
                    cell.albedo = {.022, .204, .273};
                else if (portDeck(x, z) || cell.h < 0.)
                    cell.albedo = {.36, .41, .42};
                else {
                    V c = overflightTint(x, z, cell.h);
                    if (step <= 32. && strip.paved(std::max(0., step * .35 - 3.5)))
                        c = {.41, .435, .456};
                    cell.albedo = c;
                }
            }
        if (step <= 32.) {
            // Bake the same oriented lots into the launch/entry clipmap.
            for (const auto& district : nearbyTowns({}, n * step * .72)) {
                for (int b = -district.nz; b < district.nz; ++b)
                    for (int a = -district.nx; a < district.nx; ++a) {
                        auto plan = blockPlan(district, a, b);
                        for (int k = 0; k < plan.count; ++k) {
                            const auto& lot = plan.lots[k];
                            if (!lot.floors)
                                continue;
                            double r = .5 * std::hypot(lot.size.x, lot.size.z) + step;
                            auto form = structure(lot);
                            for (int j = idx(lot.base.z - r); j <= idx(lot.base.z + r); ++j)
                                for (int i = idx(lot.base.x - r); i <= idx(lot.base.x + r); ++i) {
                                    V p = V(world(i), 0., world(j)) - lot.base;
                                    if (std::abs(p.Dot(district.u)) > lot.size.x * .5 + .22 * step ||
                                        std::abs(p.Dot(district.v)) > lot.size.z * .5 + .22 * step)
                                        continue;
                                    auto& v = map[i + n * j];
                                    v.roof = true;
                                    if (lot.shell != Exterior::Ordinary)
                                        v.top = std::max(v.top, lot.base.y + roofHeight(lot, p.Dot(district.u),
                                                                                        p.Dot(district.v),
                                                                                        step * .22));
                                    else
                                        for (int section = 0; section < form.count(); ++section) {
                                            auto& part = form.masses[section];
                                            if (std::abs(p.Dot(district.u) - part.base.x) >
                                                    part.size.x * .5 + .22 * step ||
                                                std::abs(p.Dot(district.v) - part.base.z) >
                                                    part.size.z * .5 + .22 * step)
                                                break;
                                            v.top = std::max(v.top, lot.base.y + part.roof());
                                        }
                                    v.albedo = (lot.use == Use::House && lot.id % 2 ? V(.482, .267, .192)
                                                                                    : V(.381, .39, .38)) *
                                               (.78 + .029 * (lot.id % 19));
                                }
                        }
                    }
            }
        }
        if (step <= 32.)
            for (const auto& shape : town.staticObjects) {
                double w = 0, d = 0, h = 0;
                for (auto a : {shape.x, shape.y, shape.z}) {
                    w += std::abs(a.x) * .5;
                    d += std::abs(a.z) * .5;
                    h += std::abs(a.y) * .5;
                }
                if (w * d < .5 * step * step || shape.center.y + h < -.01)
                    continue;
                int x0 = idx(shape.center.x - w), x1 = idx(shape.center.x + w);
                int z0 = idx(shape.center.z - d), z1 = idx(shape.center.z + d);
                for (int j = z0; j <= z1; ++j)
                    for (int i = x0; i <= x1; ++i) {
                        auto& v = map[i + n * j];
                        if (shape.center.y + h <= v.top)
                            continue;
                        v.top = shape.center.y + h;
                        v.roof = true;
                        v.albedo = V(shape.color.x, shape.color.y, shape.color.z) * .69 + V(.091, .114, .133);
                    }
            }
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) {
                auto at = [&](int x, int z) -> auto& {
                    return map[std::clamp(x, 0, n - 1) + n * std::clamp(z, 0, n - 1)];
                };
                auto& v = at(i, j);
                V col = v.albedo;
                if (!v.roof && v.h >= -2.) {
                    auto p =
                        unit(V(at(i - 1, j).h - at(i + 1, j).h, 2. * step, at(i, j - 1).h - at(i, j + 1).h));
                    double lambert = p.Dot(unit(V(1., .61, -1.)));
                    col *= .58 + .88 * std::max(0., lambert);
                    col = mix(col, V(.43, .461, .478), smooth((.92 - p.y) * 6.));
                }
                if (step <= 8.) {
                    double shade = 0.;
                    for (int k = 1; k < 35; ++k) {
                        double excess = at(i + k, j - k).top - v.top - k * step * .77;
                        shade = std::max(shade, smooth(excess / 9.));
                    }
                    col *= 1. - .48 * shade;
                }
                const uint8_t pixel[4] = {byte(col.x), byte(col.y), byte(col.z),
                                          byte(v.roof       ? .92
                                               : v.h >= -2. ? .16
                                                            : .0)};
                f.write(reinterpret_cast<const char*>(pixel), 4);
            }
    }
    std::cout << argv[2] << ' ' << f.tellp() << "\n";
    f.close();
    return f ? 0 : 1;
}