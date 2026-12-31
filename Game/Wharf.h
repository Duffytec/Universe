#pragma once
#include "Basis.h"

namespace tide {
// On disk: integer metres in the ground projection, phase in turns/65536,
// and two indices back into Natural Earth. Dimensions stay in code.
struct BerthRecord {
    int32_t x, z;
    uint16_t phase, port, place;
    int16_t gate, dx, dz, height;
    uint16_t reserved;
};
static_assert(sizeof(BerthRecord) == 24);
struct Berth {
    V edge, u, v;
    double yaw;
    int place, port;
    V start{}, end{}, along{};
    double reciprocal = 0.;
    Berth(V origin, double angle, int site = -1, int id = -1)
        : edge(origin), u(right(angle)), v(-forward(angle)), yaw(angle), place(site), port(id) {}
    explicit Berth(BerthRecord data)
        : Berth({double(data.x), 1.1, double(data.z)}, data.phase * (2. * pi / 65536.), data.place, data.port) {
        if (data.dz > 0) {
            start = point(data.gate, 72.);
            end = point(data.dx * .25, data.dz * .25, data.height * .01 - edge.y);
            along = end - start;
            reciprocal = 1. / (along.x * along.x + along.z * along.z);
        }
    }
    V point(double x, double z, double h = 0.) const { return edge + u * x + v * z + V{0., h, 0.}; }
    V local(V p) const {
        V d = p - edge;
        return {u.Dot(d), d.y, v.Dot(d)};
    }
    bool nearby(double x, double z, double range = 185.) const {
        return std::abs(x - edge.x) < range && std::abs(z - edge.z) < range;
    }
    // The same rigging points and seeded storage lanes drive the rendering
    // and the physical shapes. No per-container runtime records.
    static constexpr double shipX = -13., shipZ = -14.3, tugX = 82., tugZ = -8.6;
    static constexpr double coachZ = 40.7, railZ = 19.8, mastZ = 45.4;
    int cranes() const { return port >= 0 && port % 5 == 2 ? 1 : 2; }
    double gantry(int i) const {
        if (cranes() == 1)
            return -32. + (port % 21);
        return i ? 10. + (port % 5) : -48. + (port % 7);
    }
    double coach() const { return port & 1 ? -77. : 75.; }
    uint32_t storage(int bay, int row, int col) const {
        uint32_t n = uint32_t(port + 13) * 0x9e3779b9u + uint32_t(bay * 12 + row * 4 + col) * 0x85ebca6bu;
        n ^= n >> 16;
        n *= 0x7feb352du;
        n ^= n >> 15;
        return (n & 255u) < (row == 2 ? 106u : 200u) ? n : 0;
    }
    static double yardX(int bay, int col) { return -80. + 32. * bay + (col - 1.5) * 6.48; }
    static double yardZ(int row) { return 49.4 + 6.58 * row; }
    // The closest point on the access lane is shared by grading and paint.
    V approach(double x, double z) const;
    double bed(double x, double z, double h, V lane) const;
    bool contact(V& centre, V& velocity, double angle, V size) const;
    double probe(V p, double r, bool landing, const struct Fleet* = nullptr) const;
};
const Berth& homeBerth();
const Berth* nearbyBerth(V p, double r = 0.);
const std::vector<Berth>& berths();
void loadBerths(const std::filesystem::path& directory);
} // namespace tide
