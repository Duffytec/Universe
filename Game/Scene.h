#pragma once
#include "World.h"
#include "Landscape.h"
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
    Instrument,
    HullCoat = 16,
    RoadCoat,
    Lobby,
    Boulevard,
    Dock,
    Photovoltaic
};
enum Shape {
    Box,
    Bevel,
    Tube,
    Stone,
    Fir,
    Gore,
    Ball,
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
    TenderFar,
    CourierEV,
    RoadWheel,
    Kestrel,
    KestrelFar,
    Foundry,
    FoundryFar,
    LandingGear,
    Flare,
    LongArc,
    Pressure,
    Keel,
    SurveyQuad,
    SurveyRotor,
    Helio,
    EDrive,
    PowerUnit,
    CargoPod,
    ParcelVan,
    Carrier,
    Shuttle,
    Manta,
    FirstDesign,
    Count = FirstDesign + maxBlueprints
};
static_assert(FirstDesign - Sedan == 44);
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
struct Lists : std::array<std::vector<Instance>, Count> {
    V origin{};
};
struct Plant {
    F base;
    float h, cs, sn, tone, kind;
};
static_assert(sizeof(Plant) == 32);
struct Scene {
    std::vector<Instance> staticObjects;
    std::vector<Chunk> chunks;
    std::vector<Bounds> bounds;
    Lists moving;
    std::vector<Plant> plants, avenue;
    std::vector<uint8_t> skyline() const;
    std::vector<Instance> moonRocks;
    V rockAnchor{}, rockCell{}, rockBase{};
    void landingShadow(const Game&);
    int system = 0;
    void build(int systemId);
    void update(const Game& g, bool exterior = false);
    void scatter(const Landscape::Tile& tile, V eye, int quality);
    void console(const Game& g, int width, int height);
    void vehicleView(const Game&);
    double exhibit(const Game&, int subject, Order, const std::vector<Piece>& assembly,
                   const Loadout* choice = nullptr, int focus = -1);
};
struct Vertex {
    F p, n;
};
std::array<std::vector<Vertex>, Count> meshes();
} // namespace tide
