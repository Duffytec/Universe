#pragma once
#include "Quarters.h"

namespace tide {
struct Berth;
// One small plan is used for the doors, the ground material and tyre grip.
// x and z are metres relative to the centre of the 96 m block.
struct Forecourt {
    enum class Finish : uint8_t { ParkingX = 9, Asphalt = 82, Paver = 118, Concrete = 147, ParkingZ = 244 };
    struct Pad {
        double x, z, hx, hz;
        Finish surface;
        bool covers(V p) const { return std::abs(p.x - x) <= hx && std::abs(p.z - z) <= hz; }
    };
    V outward{}, side{}, door{}, parking{};
    double front = 0., depth = 0., gap = 0., aisle = 0., elevation = 0.;
    bool cargo = false, shop = false, through = false;
    std::array<Pad, 6> pads{};
    int count = 0;
    Forecourt(const Quarter& block, int plot, unsigned roads);
    bool sealed(V p) const;
    bool park(V p, uint32_t id, Fixture& car, V& normal) const;
    bool furniture(uint32_t id, Fixture& item) const;
};
bool hardstanding(V position);
struct YardCover {
    using Pixel = std::array<uint8_t, 2>;
    static constexpr int side = 576;
    static double apron(double along) { return 8.91 + std::max(0., 1. - along / 40.) * 14.; }
    using Image = std::vector<Pixel>;
    Image pixels;
    V origin;
    void reset(V centre);
    void paint(const CityPage& page);
    void paint(const Berth& berth);

  private:
    void slab(V p, double hx, double hz, Forecourt::Finish finish);
};
} // namespace tide
