#pragma once
#include "Geography.h"

namespace tide {
constexpr double seleneM = 1737400.;
// Right-handed frame shared by ephemeris, rendering, radar and footsteps.
// Moon-fixed directions are (+X near side, +Y north, +Z west).
struct MoonAxes {
    V x{}, y{}, z{};
    V local(V q) const { return {x.Dot(q), y.Dot(q), z.Dot(q)}; }
    V global(V q) const { return x * q.x + y * q.y + z * q.z; }
};
MoonAxes moonFrame(double earth);
V lunarSpin(double earth);
inline V moonNormal(Geo p) {
    V n = p.normal();
    return {n.x, n.y, -n.z};
}
inline Geo moonGeo(V p) {
    return {atan2(-p.z, p.x), atan2(p.y, hypot(p.x, p.z))};
}
inline MoonAxes moonTangent(V n) {
    V e = unit({n.z, 0., -n.x});
    if (std::abs(n.y) > 1. - 1.e-14)
        e = {0., 0., -1.};
    return {e, n, e.Cross(n)};
}
// A fixed projection for each of the three dominant planes. The longitude
// seam and tangent frame rotations cannot drag stones across the regolith.
struct MoonPatch {
    V origin{}, xx{}, zz{};
    MoonPatch(V n) {
        auto frame = moonTangent(n);
        int plane = fabs(n.x) > fabs(n.y) ? (fabs(n.x) > fabs(n.z) ? 0 : 2) : (fabs(n.y) > fabs(n.z) ? 1 : 2);
        auto map = [&](V p) {
            return plane == 0 ? V{p.z, 0., p.y} : plane == 1 ? V{p.x, 0., p.z} : V{p.x, 0., p.y};
        };
        origin = map(n) * seleneM;
        xx = map(frame.x);
        zz = map(frame.z);
    }
    V cell(V local) const { return origin + xx * local.x + zz * local.z; }
    V point(V cell) const {
        V d = cell - origin;
        double det = xx.x * zz.z - xx.z * zz.x;
        return {(d.x * zz.z - d.z * zz.x) / det, 0., (d.z * xx.x - d.x * xx.z) / det};
    }
};
void mapAltimeter(const std::filesystem::path& directory);
double moonRelief(Geo place);
const uint8_t* lolaBlocks();
constexpr int lolaWidth = 3060, lolaRows = 1440;
double moonDetail(V normal);
inline double moonHeight(V normal) {
    return moonRelief(moonGeo(normal)) + moonDetail(normal);
}

struct MoonGround {
    MoonAxes frame;
    double centre;
    explicit MoonGround(V n) : frame(moonTangent(n)), centre(seleneM + moonHeight(n)) {}
    V normal(double x, double z) const { return unit(frame.global({x, centre, z})); }
    double floor(double x, double z) const;
    V slope(double x, double z, double span = 1.5) const;
};
} // namespace tide
