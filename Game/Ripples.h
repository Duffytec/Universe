#pragma once
#include "Spatial.h"
namespace tide {
struct WindSea {
    V phase, warp;
    WindSea(V p, double t);
    V angles(double x, double z) const;
    double height(double x, double z) const;
    double speed(double x, double z) const;
    V flow(double x, double z, double depth) const;
};
// Camera-near surface disturbances only. A linearised wave equation adds
// small displacements to the incident swell / much larger tidal bore.
struct Ripples {
    static constexpr int side = 97, mid = side / 2;
    static constexpr double spacing = .28125, interval = 1. / 40.;
    static constexpr int total = side * side;
    struct Cell {
        float height = 0., foam = 0.;
    };
    static_assert(sizeof(Cell) == 2 * sizeof(float));
    std::vector<Cell> cells;
    std::vector<float> v;
    // One short-lived emission represents a fan of droplets. Age is stored
    // in fixed steps to keep motion independent of frame rate and time warp.
    struct Burst {
        V p, v;
        float amount;
        unsigned seed, age;
    };
    static constexpr int capacity = 64;
    std::array<Burst, capacity> spray{};
    int bursts = 0;
    void eject(const WaterFrame::Wake&, unsigned);
    V center{};
    int site = -1;
    double time = 0., quiet = 0.;
    uint64_t sequence = 0;
    bool active() const { return site >= 0; }
    void stop();
    double sample(double x, double z, bool velocity = false) const;
    void update(V observer, int location, const WaterFrame&, double dt);
    void impulse(V position, V velocity, double width, double energy, WaterFrame::Source = WaterFrame::Contact);
    void centre(V eye, int location);
};
} // namespace tide
