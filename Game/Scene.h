#pragma once
#include "World.h"
namespace tide {
enum Material {
    Metal,
    Light,
    Glass,
    Windows,
    Concrete,
    Asphalt,
    Paint,
    Rock,
    Panel,
    Tread,
    Bark,
    Leaves,
    Dust,
    Cabinet,
    Instrument
};
enum Shape { Box, Bevel, Tube, Stone, Fir, Count };
struct Instance {
    F center, x, y, z, color;
    float mat;
};
static_assert(sizeof(Instance) == 64);
struct Bounds {
    F p;
    float radius;
};
struct Chunk {
    V center;
    double radius, limit;
    int first, count;
    Shape shape;
};
struct Scene {
    std::vector<Instance> staticObjects;
    std::vector<Chunk> chunks;
    std::vector<Bounds> bounds;
    std::array<std::vector<Instance>, Count> moving;
    int system = 0;
    void build(int systemId, const Game& g);
    void update(const Game& g);
    void console(const Game& g);
};
struct Vertex {
    F p, n;
};
std::array<std::vector<Vertex>, Count> meshes();
} // namespace tide
