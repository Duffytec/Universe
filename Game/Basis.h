#pragma once
#include "../Math/VectorMath/Vector3.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace tide {
using V = Vector3<double>;
using F = Vector3<float>;
constexpr double pi = 3.141592653589793;
constexpr double tick = 1.0 / 120;
inline double length(V v) {
    return v.GetLength();
}
inline V unit(V v) {
    return v / std::max(1e-10, length(v));
}
inline F floats(V v) {
    return F(float(v.x), float(v.y), float(v.z));
}
inline V forward(double yaw, double pitch = 0) {
    return V(sin(yaw) * cos(pitch), sin(pitch), -cos(yaw) * cos(pitch));
}
inline double azimuth(V v) {
    return atan2(v.x, -v.z);
}
inline V right(double yaw) {
    return V(cos(yaw), 0, sin(yaw));
}
inline double wrap(double a) {
    return std::remainder(a, 2 * pi);
}
inline double flat(V a, V b) {
    return hypot(a.x - b.x, a.z - b.z);
}
inline double saturate(double v) {
    return std::clamp(v, 0., 1.);
}
inline double smooth(double v) {
    v = saturate(v);
    return v * v * (3. - 2. * v);
}
inline V mix(V a, V b, double t) {
    return a + (b - a) * t;
}
struct Random {
    uint32_t seed;
    double next() {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) * (1. / 16777216.);
    }
    double range(double lo, double hi) { return lo + next() * (hi - lo); }
};

} // namespace tide
