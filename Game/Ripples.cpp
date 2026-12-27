#include "Ripples.h"
#include <cstring>
namespace tide {
WindSea::WindSea(V p, double t) {
    phase = {wrap(.64 * p.x + .32 * p.z - 2.65 * t), wrap(-.43 * p.x + 1.43 * p.z - 3.82 * t),
             wrap(.17 * p.x + .06 * p.z - 1.329 * t)};
    warp = {wrap(.126 * p.x - .078 * p.z + .211 * t), wrap(.079 * p.x + .197 * p.z - .114 * t),
            wrap(.045 * p.x - .033 * p.z - .089 * t)};
}
V WindSea::angles(double x, double z) const {
    double a = sin(.126 * x - .078 * z + warp.x), b = sin(.079 * x + .197 * z + warp.y);
    return phase + V(.64 * x + .32 * z + 1.74 * a + .82 * b, -.43 * x + 1.43 * z + 2.26 * b - .77 * a,
                     .17 * x + .06 * z + .63 * sin(.045 * x - .033 * z + warp.z));
}
double WindSea::height(double x, double z) const {
    V s = angles(x, z);
    return .073 * sin(s.x) + .043 * sin(s.y) + .071 * sin(s.z);
}
double WindSea::speed(double x, double z) const {
    V s = angles(x, z);
    double a = .211 * cos(.126 * x - .078 * z + warp.x), b = -.114 * cos(.079 * x + .197 * z + warp.y);
    return .073 * cos(s.x) * (-2.65 + 1.74 * a + .82 * b) + .043 * cos(s.y) * (-3.82 + 2.26 * b - .77 * a) +
           .071 * cos(s.z) * (-1.329 - .089 * .63 * cos(.045 * x - .033 * z + warp.z));
}
V WindSea::flow(double x, double z, double depth) const {
    // Linear wave orbital velocities with depth decay. Use the three phases
    // from the vertex shader, including the derivative of the slow warp.
    V s = angles(x, z);
    V result;
    auto component = [&](double kx, double kz, double w, double a, double angle) {
        double k = hypot(kx, kz);
        double u = a * w * exp(-k * std::max(0., depth));
        result += V(kx / k * sin(angle), -cos(angle), kz / k * sin(angle)) * u;
    };
    double a = .211 * cos(.126 * x - .078 * z + warp.x), b = -.114 * cos(.079 * x + .197 * z + warp.y);
    component(.64, .32, 2.65 - 1.74 * a - .82 * b, .073, s.x);
    component(-.43, 1.43, 3.82 - 2.26 * b + .77 * a, .043, s.y);
    component(.17, .06, 1.329 + .089 * .63 * cos(.045 * x - .033 * z + warp.z), .071, s.z);
    return result;
}
void Ripples::stop() {
    site = -1;
    quiet = time = 0.;
}
void Ripples::centre(V eye, int location) {
    V p(std::round(eye.x / spacing), 0., std::round(eye.z / spacing));
    V offset = p - center / spacing;
    if (site != location || fabs(offset.x) > side - 8 || fabs(offset.z) > side - 8) {
        h.assign(total, 0.f);
        v.assign(total, 0.f);
        center = p * spacing;
        site = location;
        quiet = time = 0.;
        ++sequence;
        return;
    }
    if (fabs(offset.x) < 4. && fabs(offset.z) < 4.)
        return;
    int dx = int(std::round(offset.x)), dz = int(std::round(offset.z));
    // Overlap copies keep waves stationary in the world as the player moves.
    // The vacant strip stays at rest. No allocation on a boundary crossing.
    for (auto* field : {&h, &v}) {
        auto data = field->data();
        const int count = side - std::abs(dx);
        int start = dz < 0 ? side - 1 : 0, end = dz < 0 ? -1 : side, step = dz < 0 ? -1 : 1;
        for (int z = start; z != end; z += step) {
            auto dst = data + z * side;
            if (z + dz < 0 || z + dz >= side)
                std::fill_n(dst, side, 0.f);
            else {
                auto source = data + (z + dz) * side;
                std::memmove(dst + std::max(-dx, 0), source + std::max(dx, 0), count * sizeof(float));
                std::fill_n(dst, std::max(-dx, 0), 0.f);
                std::fill_n(dst + side - std::max(dx, 0), std::max(dx, 0), 0.f);
            }
        }
        std::fill_n(data, side, 0.f);
        std::fill_n(data + side * (side - 1), side, 0.f);
        for (int z = 0; z < side; ++z)
            data[z * side] = data[z * side + side - 1] = 0.f;
    }
    center = p * spacing;
    ++sequence;
}
double Ripples::sample(double x, double z, bool speed) const {
    x = (x - center.x) / spacing + mid;
    z = (z - center.z) / spacing + mid;
    if (!active() || !(x >= 0. && z >= 0. && x < side - 1 && z < side - 1))
        return 0.;
    auto& data = speed ? v : h;
    int i = int(x) + side * int(z);
    double a = x - int(x), b = z - int(z);
    return (data[i] * (1. - a) + data[i + 1] * a) * (1. - b) +
           (data[i + side] * (1. - a) + data[i + side + 1] * a) * b;
}
void Ripples::impulse(V p, V move, double width, double energy) {
    if (!active() || flat(p, center) > mid * spacing - 1.)
        return;
    double r = std::clamp(width * .79, .375, 1.7);
    double x = (p.x - center.x) / spacing + mid, z = (p.z - center.z) / spacing + mid;
    double influence = r * 2.36 / spacing;
    int x0 = std::max(1, int(x - influence)), x1 = std::min(side - 2, int(x + influence + 1.));
    int z0 = std::max(1, int(z - influence)), z1 = std::min(side - 2, int(z + influence + 1.));
    // A compression / relaxation pair has approximately zero integral,
    // so swimming does not raise the mean sea level. Horizontal momentum
    // drives a dipole ahead of / behind a moving hull.
    double horizontal = hypot(move.x, move.z);
    double scale = std::min(.25, energy * .075 * (1. + horizontal * .3));
    double pulse = std::clamp(move.y * .49, -1.5, 1.5);
    double along = std::min(1.75, horizontal * .71) / std::max(.01, horizontal);
    for (int j = z0; j <= z1; ++j)
        for (int i = x0; i <= x1; ++i) {
            double u = (i - x) * spacing / r, w = (j - z) * spacing / r, q = u * u + w * w;
            if (q > 5.)
                continue;
            int k = j * side + i;
            float dv = float(scale * exp(-q) * (pulse * (1. - q) + (u * move.x + w * move.z) * along));
            v[k] = std::clamp(v[k] + dv, -2.45f, 2.45f);
        }
}
void Ripples::update(V eye, int location, const WaterFrame& water, double dt) {
    if (location > 1 || (site >= 0 && site != location))
        stop();
    if (location > 1)
        return;
    bool drive = false;
    for (int i = 0; i < water.count; ++i) {
        const auto& a = water.wakes[i];
        if (a.level > .074 && flat(eye, a.p) < 10.5) {
            drive = true;
            break;
        }
    }
    if (!drive && (!active() || quiet > 4.)) {
        stop();
        return;
    }
    centre(eye, location);
    quiet = drive ? 0. : quiet + dt;
    time = std::min(time + dt, .1);
    while (time + 1.e-9 >= interval) {
        time -= interval;
        if (drive)
            for (int j = 0; j < water.count; ++j) {
                const auto& a = water.wakes[j];
                if (a.level > .074)
                    impulse(a.p, a.speed, a.width, a.level);
            }
        // c dt / dx = 0.369, safely below 1/sqrt(2) for the five-point
        // stencil. A sponge boundary absorbs waves before the grid edge.
        constexpr float c = 4.15f;
        constexpr float k = float(c * c * interval / (spacing * spacing));
        for (int z = 1; z < side - 1; ++z) {
            for (int x = 1, i = z * side + 1; x < side - 1; ++x, ++i) {
                float lap = h[i + 1] + h[i - 1] + h[i + side] + h[i - side] - 4.f * h[i];
                float sponge = std::max(0.f, 1.f - std::min({x, z, side - 1 - x, side - 1 - z}) * .1f);
                float gain = .976f - .74f * sponge * sponge;
                v[i] = gain * (v[i] + k * lap);
            }
        }
        for (int i = side; i < total - side; ++i)
            h[i] = std::clamp((h[i] + v[i] * float(interval)) * .997f, -.19f, .19f);
        ++sequence;
    }
}
} // namespace tide
