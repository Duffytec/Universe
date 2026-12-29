#include "Ripples.h"
#include <cstring>
#include <type_traits>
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
    bursts = 0;
    quiet = time = 0.;
}
void Ripples::centre(V eye, int location) {
    V p(std::round(eye.x / spacing), 0., std::round(eye.z / spacing));
    V offset = p - center / spacing;
    if (site != location || fabs(offset.x) > side - 8 || fabs(offset.z) > side - 8) {
        cells.assign(total, Cell{});
        v.assign(total, 0.f);
        center = p * spacing;
        site = location;
        bursts = 0;
        quiet = time = 0.;
        ++sequence;
        return;
    }
    if (fabs(offset.x) < 4. && fabs(offset.z) < 4.)
        return;
    int dx = int(std::round(offset.x)), dz = int(std::round(offset.z));
    // Overlap copies keep waves stationary in the world as the player moves.
    // The vacant strip stays at rest. No allocation on a boundary crossing.
    auto shift = [&](auto* data) {
        using T = std::remove_reference_t<decltype(*data)>;
        const int count = side - std::abs(dx);
        int start = dz < 0 ? side - 1 : 0, end = dz < 0 ? -1 : side, step = dz < 0 ? -1 : 1;
        for (int z = start; z != end; z += step) {
            auto dst = data + z * side;
            if (z + dz < 0 || z + dz >= side)
                std::fill_n(dst, side, T{});
            else {
                auto source = data + (z + dz) * side;
                std::memmove(dst + std::max(-dx, 0), source + std::max(dx, 0), count * sizeof(T));
                std::fill_n(dst, std::max(-dx, 0), T{});
                std::fill_n(dst + side - std::max(dx, 0), std::max(dx, 0), T{});
            }
        }
        std::fill_n(data, side, T{});
        std::fill_n(data + side * (side - 1), side, T{});
        for (int z = 0; z < side; ++z)
            data[z * side] = data[z * side + side - 1] = T{};
    };
    shift(cells.data());
    shift(v.data());
    center = p * spacing;
    ++sequence;
}
double Ripples::sample(double x, double z, bool speed) const {
    x = (x - center.x) / spacing + mid;
    z = (z - center.z) / spacing + mid;
    if (!active() || !(x >= 0. && z >= 0. && x < side - 1 && z < side - 1))
        return 0.;
    auto at = [&](int k) { return speed ? v[k] : cells[k].height; };
    int i = int(x) + side * int(z);
    double a = x - int(x), b = z - int(z);
    return (at(i) * (1. - a) + at(i + 1) * a) * (1. - b) + (at(i + side) * (1. - a) + at(i + side + 1) * a) * b;
}
void Ripples::impulse(V p, V move, double width, double energy, WaterFrame::Source source) {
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
    // Entrained air is a passive field. Store it next to elevation for the
    // existing texture upload. It cannot feed energy into the wave solver.
    double air = std::min(.91, energy * .245 * std::max(0., horizontal + .54 * std::abs(move.y) - .51));
    if (source == WaterFrame::Bow)
        air *= .45;
    double pulse = std::clamp(move.y * .49, -1.5, 1.5);
    double along = std::min(1.75, horizontal * .71) / std::max(.01, horizontal);
    for (int j = z0; j <= z1; ++j)
        for (int i = x0; i <= x1; ++i) {
            double u = (i - x) * spacing / r, w = (j - z) * spacing / r, q = u * u + w * w;
            if (q > 5.)
                continue;
            int k = j * side + i;
            double bell = exp(-q);
            cells[k].foam = std::max(cells[k].foam, float(air * bell));
            float dv = float(scale * bell * (pulse * (1. - q) + (u * move.x + w * move.z) * along));
            v[k] = std::clamp(v[k] + dv, -2.45f, 2.45f);
        }
}
void Ripples::eject(const WaterFrame::Wake& a, unsigned seed) {
    if (bursts >= capacity || a.surface < -1.e6 || a.level < .21 ||
        flat(a.p, center) > (a.source == WaterFrame::Bow ? 34. : 11.))
        return;
    const bool nozzle = a.source == WaterFrame::Nozzle;
    V relative(a.speed.x, 0., a.speed.z);
    double horizontal = length(relative);
    V axis = relative / std::max(.01, horizontal);
    V contact(a.p.x, a.surface, a.p.z);
    double energy = a.level * smooth((horizontal + std::abs(a.speed.y) - .82) * .37);
    if (nozzle) {
        energy *= smooth((.58 - (a.surface - a.p.y)) * 3.4);
        contact += axis * .21;
        relative *= .59;
    } else if (a.source == WaterFrame::Bow) {
        // The pressure footprint still covers the full hull. Only the spray
        // features follow the forward edge of the waterline.
        V side(-axis.z, 0., axis.x);
        double sign = sequence % 2 ? 1. : -1.;
        contact += axis * .74 + side * (sign * .439);
        relative = relative * .57 + side * (sign * 2.12);
        energy *= a.width > .79 && a.level > .57 ? 1.49 : .76;
    } else {
        contact += axis * std::min(.69, a.width * .56);
        relative *= .29;
        energy *= .58;
    }
    if (energy > .072)
        spray[bursts++] = {contact, relative, float(energy), seed, 0};
}
void Ripples::update(V eye, int location, const WaterFrame& water, double dt) {
    if (location > 1 || (site >= 0 && site != location) || (bursts && site < 0 && location != 1))
        stop();
    if (location > 1)
        return;
    bool drive = false, distant = false;
    for (int i = 0; i < water.count; ++i) {
        const auto& a = water.wakes[i];
        if (location == 1 && a.source == WaterFrame::Bow && a.level > .21 && flat(eye, a.p) < 33.)
            distant = true;
        if (a.level > .074 && flat(eye, a.p) < 10.5) {
            drive = true;
            break;
        }
    }
    const bool grid = drive || (active() && quiet <= 4.);
    if (!grid) {
        // A player on the ridge still sees a ship hit by the bore. Keep
        // only ballistic emitters in range. The pressure grid stays asleep.
        if (!distant && !bursts) {
            stop();
            return;
        }
        site = -1;
        center = eye;
    } else
        centre(eye, location);
    quiet = drive ? 0. : quiet + dt;
    time = std::min(time + dt, .1);
    while (time + 1.e-9 >= interval) {
        time -= interval;
        for (int i = bursts - 1; i >= 0; --i)
            if (++spray[i].age >= 16)
                spray[i] = spray[--bursts];
        if (drive || distant)
            for (int j = 0; j < water.count; ++j) {
                const auto& a = water.wakes[j];
                if (a.level > .074) {
                    if (drive)
                        impulse(a.p, a.speed, a.width, a.level, a.source);
                    eject(a, unsigned((sequence * 11 + j) % 1021));
                }
            }
        if (!grid) {
            ++sequence;
            continue;
        }
        // c dt / dx = 0.369, safely below 1/sqrt(2) for the five-point
        // stencil. A sponge boundary absorbs waves before the grid edge.
        constexpr float c = 4.15f;
        constexpr float k = float(c * c * interval / (spacing * spacing));
        for (int z = 1; z < side - 1; ++z) {
            for (int x = 1, i = z * side + 1; x < side - 1; ++x, ++i) {
                float lap = cells[i + 1].height + cells[i - 1].height + cells[i + side].height +
                            cells[i - side].height - 4.f * cells[i].height;
                float sponge = std::max(0.f, 1.f - std::min({x, z, side - 1 - x, side - 1 - z}) * .1f);
                float gain = .976f - .74f * sponge * sponge;
                v[i] = gain * (v[i] + k * lap);
            }
        }
        for (int i = side; i < total - side; ++i) {
            auto& point = cells[i];
            point.height = std::clamp((point.height + v[i] * float(interval)) * .997f, -.19f, .19f);
            point.foam = point.foam > .004f ? point.foam * .977f : 0.f;
        }
        ++sequence;
    }
}
} // namespace tide
