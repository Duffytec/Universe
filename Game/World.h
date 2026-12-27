#pragma once
#include "../Math/VectorMath/Vector3.h"
#include "Relay.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace tide {
using V = Vector3<double>;
using F = Vector3<float>;
constexpr double pi = 3.141592653589793;
constexpr double tick = 1.0 / 120;
inline double length(V v) {
    return v.GetLength();
}
inline V unit(V v) {
    return v / std::max(1e-10, length(v));
}
inline F floats(V v) {
    return F(float(v.x), float(v.y), float(v.z));
}
inline V forward(double yaw, double pitch = 0) {
    return V(sin(yaw) * cos(pitch), sin(pitch), -cos(yaw) * cos(pitch));
}
inline double azimuth(V v) {
    return atan2(v.x, -v.z);
}
inline V right(double yaw) {
    return V(cos(yaw), 0, sin(yaw));
}
inline double wrap(double a) {
    return std::remainder(a, 2 * pi);
}
inline double flat(V a, V b) {
    return hypot(a.x - b.x, a.z - b.z);
}
inline double saturate(double v) {
    return std::clamp(v, 0., 1.);
}
inline double smooth(double v) {
    v = saturate(v);
    return v * v * (3. - 2. * v);
}
inline V mix(V a, V b, double t) {
    return a + (b - a) * t;
}
struct Random {
    uint32_t seed;
    double next() {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) * (1. / 16777216.);
    }
    double range(double lo, double hi) { return lo + next() * (hi - lo); }
};

// Metres on the ground, kilometres in local flight, parsecs on the map.
// Never add a metre-sized displacement to the galactic position on the GPU.
inline const V origin[3] = {{0, 0, 0}, {-3.68, 6.35, 2.1}, {-.472264, -.361451, -1.151219}}; // HYG 70666
inline const V redDwarf = unit(V(.21, .14, 1.));
inline V lightSource(int id) {
    return id == 2 ? redDwarf : id == 1 ? unit(V(-.19, .39, 1)) : unit(V(-.54, .31, -1));
}
inline const V gate(0, 106, -363);
inline const V core(0, -550, 0);
constexpr double radius = 550., throat = 44., landingRange = 9., orbitEntry = 6.;
constexpr double orbitM = 12.; // areal radius in GM/c² of the distant planet
inline const V landing(0, orbitEntry, 0);
inline const V fabricator(-5.5, 0, -7.);
inline const V pads[3] = {{-0.5, 0, -32}, {0, 0, -12}, {0, 0, -12}};
inline const V beacon(-3, 0, 12);
inline const V initial(0, 0, 16);
inline const V blackHole = lightSource(1);
inline const V sun = lightSource(0);
constexpr double spacing = 2.;
constexpr int terrainN = 257;
double groundHeight(double x, double z);
V surveySite(int index);

struct Body {
    V center, half;
};
struct Node {
    V pos;
    int metal, cell;
    const char* name;
};
inline const std::array<Node, 8> nodes{{{{-1.6, 0, 10}, 2, 0, "合金箱"},
                                        {{2.3, 0, 4}, 0, 2, "储能箱"},
                                        {{-2., 0, -2}, 2, 1, "维修箱"},
                                        {{-3.8, 0, -18}, 2, 1, "航材箱"},
                                        {{5.2, 0, -23}, 1, 2, "能源箱"},
                                        {{-3.8, 10, -43}, 0, 2, "空中信标"},
                                        {{4, 0, -54}, 3, 1, "运载箱"},
                                        {{14, 0, 8}, 1, 1, "补给箱"}}};
struct Plan {
    const char* name;
    int metal, cell;
};
inline constexpr Plan plans[] = {
    {"道路接管器", 2, 1}, {"勘探无人机", 1, 1}, {"飞船骨架", 2, 0}, {"密封舱", 1, 1}, {"推进器", 1, 2}};
struct Control {
    double move = 0, strafe = 0, lift = 0, turn = 0, tilt = 0;
    bool sprint = false, jump = false, wait = false;
};
enum class Mode { Foot, Car, Drone, Ship };
enum class Phase { Ground, Climbing, Space, Descending };
enum class Target { Node, Station, Ship, Beacon, Gate, Land, Survey, None };
struct Goal {
    Target type;
    V pos;
    const char* name;
    int id = -1;
};
enum class Command { Use, Drone, Car, Pilot, Build, BoostBuild, Recall, Alternate, Battery };
struct Pilot {
    V pos;
    double yaw = 0, pitch = 0;
};
struct Traffic {
    struct Vehicle {
        double arcLength, speed;
    };
    static constexpr int count = 24;
    std::array<Vehicle, count> cars;
    double accumulator = 0;
    Traffic();
    void update(double dt, V walker, V remote);
    Pilot pose(int i) const;
};
struct Game {
    Game();
    Relay relay;
    Traffic traffic;
    int64_t lastDelivery = 0;
    int pendingCells() const { return int(std::clamp<int64_t>(int64_t(earth / 3600.) - lastDelivery, 0, 4)); }
    int system = 0, route = 1, survey = 0, stage = 0, metal = 0, cell = 0, trips = 0;
    uint32_t taken = 0;
    bool sampled = false, returned = false, boost = false, autoNav = false, toGate = true, factory = false;
    double earth = 0, proper = 0, charge = 100, droneCharge = 100;
    double duration = 0, velocity = 0, bob = 0, vertical = 0, toastTime = 0, flash = 0, scanned = 0;
    Mode mode = Mode::Foot;
    Phase phase = Phase::Ground;
    Pilot body{initial, -.35, .046}, car{{14, 0, 11}}, drone{}, ship{};
    std::string message;
    std::vector<Body> blocks;
    const Pilot& active() const;
    Pilot& active();
    void say(const char* s);
    Goal goal() const;
    Goal interact() const;
    void command(Command c);
    bool selectRoute(int id);
    int destination() const { return system == 0 ? route : 0; }
    void step(const Control& in, double dt = tick);
    void look(double dx, double dy);
    void moveGround(V diff);
    void fly(const Control& in, double dt);
    void dock();
    void board();
    void cross(V at, V heading);
    double ratio() const;
    bool orbit() const { return phase == Phase::Space; }
    V eye() const;
    bool save(const std::filesystem::path& path) const;
    bool load(const std::filesystem::path& path);
};
bool hitSphere(V a, V b, V center, double r, double& t);
inline bool inside(const Body& b, V p, double d) {
    return std::abs(b.center.x - p.x) < b.half.x + d && std::abs(b.center.z - p.z) < b.half.z + d;
}
struct Star {
    float x, y, z, absmag, ci;
    uint32_t id;
};
static_assert(sizeof(Star) == 24);
struct Named {
    unsigned index;
    std::string name;
};
struct Catalog {
    std::vector<Star> stars;
    std::vector<Named> names;
    void read(const std::filesystem::path& data);
};
} // namespace tide
