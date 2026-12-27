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
    std::vector<float> h, v;
    V center{};
    int site = -1;
    double time = 0., quiet = 0.;
    uint64_t sequence = 0;
    bool active() const { return site >= 0; }
    void stop();
    double sample(double x, double z, bool velocity = false) const;
    void update(V observer, int location, const WaterFrame&, double dt);
    void impulse(V position, V velocity, double width, double energy);
    void centre(V eye, int location);
};
} // namespace tide
