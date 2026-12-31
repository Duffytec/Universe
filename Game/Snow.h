#pragma once
#include "Basis.h"
namespace tide {
// Local, signed snow deformation in metres. Only touched 2 m squares have CPU
// storage. Stable world tile addresses wrap on the GPU, never the physics.
struct SnowField {
    static constexpr int pitch = 32, side = 64, width = 24, span = width * 2, dim = width * side;
    static constexpr double maxCut = .109;
    enum Contact { Sole, Blade, Tread, Rubber, Belt };
    struct Tile {
        int x = 0, z = 0;
        uint64_t version = 0;
        std::vector<int8_t> cell;
    };
    std::vector<Tile> pages;
    int tx = 0, tz = 0, site = -1;
    uint64_t marks = 0;
    double distance = 0.;
    int foot = 1;
    bool connected = false, rubber = false;
    double lastTrace = 0., elevation = 0.;
    uint64_t revision = 0;
    V prev;
    double angle = 0.;
    V anchor() const { return V(double(tx * 2 + 1), 0., double(tz * 2 + 1)); }
    void follow(V p, int planet);
    void stamp(V p, double yaw, Contact type, double depth = 1., double sweep = .0, double phase = 0.);
    double cut(V p) const;
    int resident() const;
    void clear() { *this = {}; }
};
struct SkiState {
    bool on = false, latch = false;
    V v;
    double edge = 0., headingRate = 0., brake = 0., pitch = 0., bank = 0., run = 0., drop = 0., air = 0.,
           powder = 0.;
};
} // namespace tide
