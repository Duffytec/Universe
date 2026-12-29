#pragma once
#include "Ripples.h"

namespace tide {
struct ShuttleBoat {
    static constexpr double cruise = 4.35, radius = 39., straight = 125.;
    static constexpr double lengthM = straight * 2. + 2. * pi * radius;
    static constexpr double accelTime = 6., dwell = 10., firstStop = 7.3, dockZ = 32.;
    static constexpr double trackX = -70., trackZ = -7.5;
    static constexpr double berthX = trackX + radius, berthZ = dockZ - 4.5;
    static constexpr double halfBeam = 2.025, halfLength = 5.01;
    static constexpr double circuit = lengthM / cruise + accelTime + dwell;
    static double schedule(double t);
    static double pierHeight(double x);
    // Two straights connected by semicircles, evaluated without a waypoint list.
    static double laneDistance(V p) {
        const double dz = std::max(0., std::abs(p.z - trackZ) - .5 * straight);
        return std::abs(std::hypot(p.x - trackX, dz) - radius);
    }
    static bool overPier(V p, double margin = 0.) {
        return p.x <= -7. + margin && p.x >= -28.32 - margin && std::abs(p.z - dockZ) < 1.925 + margin;
    }
    static bool atPier(V p);
    bool moored() const { return speed < .00001; }
    // X points to starboard. Local +Z points aft. R and Z are level,
    // x,y,z include heave and trim, and apply to the drawing and the deck.
    V centre, R, Z, x, y, z;
    double course = 0., rate = 0., speed = cruise;
    V toWorld(V q) const { return centre + x * q.x + y * q.y + z * q.z; }
    V toLocal(V p) const {
        V d = p - centre;
        return {d.Dot(x), d.Dot(y), d.Dot(z)};
    }
    V speedAt(V p) const {
        V d = p - centre;
        return -Z * speed + V(-d.z, 0., d.x) * rate;
    }
    double shaft = 0.;
    static V bracket(int side) { return {side * 1.392, .046, 4.488}; }
    double rudder() const {
        return rate == 0. ? 0. : atan2(-rate * 6.35, speed) * smooth(std::abs(sin(course)) * 13.);
    }
    static constexpr double screwDepth = .46716, screwArm = .725236;
    V screw(int side) const { return bracket(side) - forward(rudder()) * screwArm - V(0., screwDepth, 0.); }
    void onTrack(double s);
    void steer(int id, double t);
    void trim(const WindSea&, const Ripples&);
    void wake(WaterFrame&, V eye) const;
    double surface(V p) const;
    bool aboard(V foot) const;
    bool ladder(V foot) const;
    bool blocked(V p, double r) const;
    bool contact(V& p, V& velocity, double r, double height) const;
};
struct SeaTraffic {
    static constexpr int count = 3;
    std::array<ShuttleBoat, count> ships, previous;
    double prior = -100.;
    double last = -1., waves = -1.;
    void sample(double earth, double proper, const Ripples& ring);
    const ShuttleBoat* at(V p) const;
    static bool channel(V p) {
        return p.x < -19. && p.x > -121. && p.z > -121. && p.z < 106. && p.y < 8. && p.y > -8.;
    }
};
} // namespace tide
