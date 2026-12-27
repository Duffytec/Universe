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
enum Shape {
    Box,
    Bevel,
    Tube,
    Stone,
    Fir,
    Sedan,
    Suv,
    Van,
    Flatbed,
    Axle,
    Digger,
    SolarPanel,
    Mill,
    HighRise,
    Freighter,
    Miner,
    Dish,
    Generator,
    RailCab,
    RailCar,
    Computer,
    Seat,
    Pathfinder,
    Rim,
    FlightPanel,
    ThrustHandle,
    Tender,
    FirstDesign,
    Count = FirstDesign + maxBlueprints
};
static_assert(FirstDesign - Sedan == 22);
inline Shape designShape(int k) {
    return Shape(FirstDesign + k);
}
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
    double exhibit(const Game&, int subject, Order);
};
struct Vertex {
    F p, n;
};
std::array<std::vector<Vertex>, Count> meshes();
} // namespace tide
