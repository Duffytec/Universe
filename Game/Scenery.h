#pragma once
#include "World.h"
namespace tide {
// A single immutable layout feeds both visual instances and collision queries.
// The 16 m bins contain only rock or trunk indices, never per-frame allocations.
struct Scenery {
    struct Rock {
        V p, size, color;
        double angle;
    };
    struct Fir {
        V p;
        double height, angle;
        std::array<float, 8> widths;
    };
    std::vector<Rock> rock;
    std::vector<Fir> fir;
    explicit Scenery(int site);
    double support(double x, double z, double ground) const;

  private:
    struct Barrier {
        F p;
        float radiusX, radiusZ, c, s, height;
        bool trunk;
    };
    static constexpr int side = 32;
    static int cell(double x) { return std::clamp(int(floor(x / 16.)) + side / 2, 0, side - 1); }
    void block(V p, double radiusX, double radiusZ, double height, double angle, bool trunk = false);
    std::vector<Barrier> solids;
    std::array<std::vector<uint16_t>, side * side> grid;
};
const Scenery& siteScenery(int site);
} // namespace tide
