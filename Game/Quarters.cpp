#include "Quarters.h"

namespace tide {
Parcel Quarter::lot(V p, int i) const {
    auto& b = plots[i];
    auto type = b.layer >= 6   ? Use::Business
                : b.layer >= 4 ? Use::Flats
                : b.layer >= 2 ? Use::Works
                               : Use::Terrace;
    double floor = type == Use::Works ? 4.59 : type == Use::Business ? 3.72 : 3.16;
    return {p + V(b.x, b.altitude * .25, b.z),
            {double(b.width), b.storeys * floor + .72, double(b.depth)},
            (seed ^ (0xda942043u * unsigned(i + 1))),
            type,
            b.storeys};
}
double Quarter::yard(V p, double& height, bool& covered) const {
    double best = 5.;
    for (auto& b : plots) {
        if (!b.storeys)
            continue;
        double outside = std::max(std::abs(p.x - b.x) - b.width * .5, std::abs(p.z - b.z) - b.depth * .5);
        if (outside < best) {
            best = outside;
            height = b.altitude * .25;
            if (best < 1.28)
                break;
        }
    }
    if (best >= 5.)
        return 0.;
    covered = true;
    return 1. - smooth((best - 1.28) / 3.72);
}
Pavement Quarter::road(V p, unsigned mask) {
    double u = p.x - (p.x < 0. ? -48. : 48.), v = p.z - (p.z < 0. ? -48. : 48.);
    double a = (mask & (p.x < 0. ? 1 : 2)) ? std::abs(u) : 85.;
    double b = (mask & (p.z < 0. ? 4 : 8)) ? std::abs(v) : 85.;
    if (std::min(a, b) > 7.5)
        return {};
    return {a < b ? float(u) : 0.f, a < b ? 0.f : float(v), 2.85f, float(std::max(a, b) - 2.85)};
}
} // namespace tide
