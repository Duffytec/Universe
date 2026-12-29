#pragma once
#include "Quarters.h"

namespace tide {
struct Berth;
// One small plan is used for the doors, the ground material and tyre grip.
// x and z are metres relative to the centre of the 96 m block.
struct Forecourt {
    enum class Finish : uint8_t {
        ParkingX = 9,
        Asphalt = 82,
        Paver = 118,
        Concrete = 147,
        Flagstone = 162,
        ParkingZ = 244
    };
    struct Pad {
        double x, z, hx, hz;
        Finish surface;
        bool covers(V p, double margin = 0.) const {
            return std::abs(p.x - x) <= hx + margin && std::abs(p.z - z) <= hz + margin;
        }
    };
    V outward{}, side{}, door{}, parking{}, walk{};
    double front = 0., depth = 0., gap = 0., aisle = 0., elevation = 0.;
    bool cargo = false, shop = false, through = false, terrace = false;
    // Foundation, up to three access runs plus three walks and four shop faces.
    std::array<Pad, 11> pads{};
    int count = 0;
    Forecourt(const Quarter& block, int plot, unsigned roads);
    bool sealed(V p, double margin = 0.) const;
    bool park(V p, uint32_t id, Fixture& car, V& normal) const;
    bool furniture(uint32_t id, Fixture& item) const;
};
// Ground-relative stair profile along a steep pedestrian entrance. The
// renderer, the walking surface and the rail contacts use the same steps.
struct EntrySteps {
    static constexpr double rail = 1.018;
    V axis;
    int count = 0;
    double start = 1.7, pitch = 0., slope = 0., wall = 0.;
    EntrySteps(const Quarter& block, int k);
    double top(int i) const { return .039 + slope * (start + (i + (slope > 0. ? 1. : 0.)) * pitch - 1.28); }
    double railTop(double d) const { return 1.084 + slope * (d - 1.28); }
    int index(double d) const {
        if (!count || d < start || d >= start + pitch * count)
            return -1;
        return std::min(count - 1, int((d - start) / pitch));
    }
};
bool hardstanding(V position, double margin = 0.);
struct YardCover {
    using Pixel = std::array<uint8_t, 2>;
    static constexpr int side = 576;
    static double apron(double along) { return 8.91 + std::max(0., 1. - along / 40.) * 14.; }
    using Image = std::vector<Pixel>;
    Image pixels;
    V origin;
    int width = side, height = side;
    void crop(V corner, int w, int h) {
        origin = corner;
        width = w;
        height = h;
        pixels.assign(w * h, {});
    }
    bool cropBlock(int x, int z, int span);
    void reset(V centre);
    void paint(const CityPage& page);
    void paint(const Berth& berth);

  private:
    void slab(V p, double hx, double hz, Forecourt::Finish finish);
};
} // namespace tide
