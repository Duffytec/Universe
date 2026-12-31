#pragma once
#include "World.h"
#include "Canopy.h"
#include <string_view>
#include "Landscape.h"
#include "Quarters.h"
#include <future>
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
    Photovoltaic,
    Finish,
    StopLights,
    Parked,
    Backing,
    Masonry, // 26..33 select the baked facade layer
    GravelRoof = 34,
    PavementSlab,
    Weatherboard,
    Crosswalk,
    SignalNorth,
    SignalEast,
    RoofPanel,
    StreetLED = 42,
    ReverseBrake = 43,
    BridgeDeck = 45,
    RollerDoor = 46,
    ShopGlass = 47,
    QuayRoad = 48,
    RoofTile = 49,
    StandingSeam = 50,
    RoofLight = 51,
    BoundaryBrick = 52,
    Canvas = 53,
    CanvasStripe = 54,
    Guardrail = 55,
    Fascia = 56,
    Louvre = 57,
    Condenser = 58,
    Feeder = 59,
    HalfCourt = 60,
    ServiceDeck = 61,
    AvenuePaint = 62,
    SpeedCluster = 63,
    Buoy = 64,
    Mooring = 65,
    RoadGauge = 66,
    TorqueGauge = 67,
    SlipGauge = 68,
    CabinTrim = 69,
    HandWear = 70,
    Cuff = 71
};
enum Shape {
    Box,
    Bevel,
    Tube,
    Stone,
    Gore,
    Ball,
    Gable,
    Hip,
    Cable,
    Basalt,
    Canister,
    BrakePanel,
    LeftGrip,
    RightGrip,
    Sleeve,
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
#define VEHICLE(id, ...) id,
#include "Vehicles.inc"
#undef VEHICLE
    FirstDesign,
    Count = FirstDesign + maxBlueprints
};
inline constexpr int firstVehicle = Manta + 1;
static_assert(firstVehicle - Sedan == 44);
struct VehicleInfo {
    const char* name;
    V centre, span;
    bool glass;
};
inline const VehicleInfo vehicleInfo[] = {
#define VEHICLE(id, a, b, c, x, y, z)                                                                          \
    {#id, {a, b, c}, {x, y, z}, std::string_view(#id).find("Glass") != std::string_view::npos},
#include "Vehicles.inc"
#undef VEHICLE
};
static_assert(std::size(vehicleInfo) == FirstDesign - firstVehicle);
inline const VehicleInfo& stock(Shape shape) {
    return vehicleInfo[shape - firstVehicle];
}
inline bool detailed(int k) {
    return k >= firstVehicle && k < FirstDesign;
}
// Preserve the ordinary geometry pass. Switch shaders once, then finish
// transparent windscreens after their dashboard, doors and wheel wells.
inline const auto drawOrder = [] {
    std::array<int, Count> order{};
    int n = 0;
    for (int k = 0; k < Count; ++k)
        if (!detailed(k))
            order[n++] = k;
    for (bool glass : {false, true})
        for (int k = firstVehicle; k < FirstDesign; ++k)
            if (vehicleInfo[k - firstVehicle].glass == glass)
                order[n++] = k;
    return order;
}();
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
// Replace the unused visibility limit of urban batches with a compact
// local box. The outer sphere still drives reflection and shadow passes.
struct StreetBlock {
    V center;
    double radius;
    int first, count;
    Shape shape;
    // Eighth-metres relative to center. Zero extent = use sphere only.
    int16_t dx = 0, dy = 0, dz = 0, rx = 0, ry = 0, rz = 0;
    V midpoint() const { return center + V{double(dx), double(dy), double(dz)} * .125; }
    V extents() const { return V{double(rx), double(ry), double(rz)} * .125; }
};
static_assert(sizeof(StreetBlock) <= sizeof(Chunk));
struct Lists : std::array<std::vector<Instance>, Count> {
    V origin{};
};
struct Scene {
    std::vector<Instance> staticObjects;
    std::vector<Chunk> chunks;
    size_t staticBoxes = 0;
    double staticRadius = 0., staticReach = 0.;
    std::vector<Bounds> bounds;
    Lists moving;
    // Near mobile bodies only. Parked contacts reuse the visible bay list.
    std::vector<StreetMotor> contactCars;
    // References only the player's body and glazing. Other moving
    // instances, including identical cars, still batch against stock meshes.
    struct CarPart {
        int shape = -1;
        size_t at = 0;
    };
    std::array<CarPart, 2> bent{};
    CarPart blinker, bareScuttle;
    // One active rig. Parked cycles keep the shared static draw call.
    struct CycleRig {
        enum { Fixed, Bars, Front, Rear, Crank, Parts };
        std::array<Instance, Parts> part{};
        bool active = false;
    } cycle;
    // One high-detail vehicle may split its original index buffer around
    // the four GLB hubs. All other instances use the ordinary single draw.
    struct AxleRig {
        static constexpr int groups = 5;
        static constexpr int index(int shape) { return shape == LowFloorBus ? 0 : shape == FlatTruck ? 1 : -1; }
        // Converted to the same right/up/back frame as the packed meshes.
        static V hub(int shape, int wheel) {
            int side = wheel % 2 ? 1 : -1;
            if (shape == LowFloorBus)
                return {side * (wheel < 2 ? 1.05 : .925), .48, wheel < 2 ? -3.3 : 2.7};
            return {side * .8, .39, wheel < 2 ? -1.73 : 1.47};
        }
        CarPart body;
        std::array<Instance, 4> wheels;
        std::vector<Instance> shoes;
    } axles;
    struct NearbyDent {
        std::array<CarPart, 2> parts{};
        Bodywork panels;
        double distance = 55.;
    };
    std::array<NearbyDent, 2> nearbyDents{};
    unsigned nearbyCount = 0;
    std::array<CarPart, 2> shell(MotorSkin) const;
    void noteNearby(MotorSkin, const Bodywork&, double distance);
    void noteDamage(const Game&);
    std::vector<Plant> plants, avenue;
    struct Urban {
        uint64_t serial = 0;
        std::vector<std::shared_ptr<const CityPage>> pages;
        std::vector<Instance> parts;
        std::vector<StreetBlock> blocks;
        struct Occluder {
            int block, part;
        };
        std::vector<Occluder> walls;
        std::vector<Plant> canopy;
        std::vector<F> lights;
        std::vector<StreetMotor> bays;
        std::vector<V> roofDocks;
        std::array<float, 8> yard{};
        Town district;
        V centre{1.e9, 1.e9, 1.e9}, origin{};
        int quality = -1;
    } urban;
    // Destruction waits for the worker before releasing its destination.
    std::unique_ptr<Urban> planned;
    std::future<void> cityJob;
    CanopySwap canopySwap;
    void streets(V eye, int quality, bool stream = true, double now = -1.);
    // Parking changes independently from the asynchronous city batch.
    // Re-bake only those small instance lists when a bay is vacated.
    struct BayBatch {
        Lists instances;
        std::vector<int> groups;
        std::vector<uint8_t> empty;
        uint64_t serial = ~uint64_t(0);
    } stalls;
    void showBays(const Fleet& fleet);
    std::vector<uint8_t> skyline() const;
    std::vector<Instance> moonRocks;
    V rockAnchor{}, rockCell{}, rockBase{};
    void landingShadow(const Game&);
    int system = 0;
    void build(int systemId);
    void update(const Game& g, bool exterior = false);
    void scatter(const Landscape::Tile& tile, V eye, const LeafDetail&);
    void console(const Game& g, int width, int height);
    void vehicleView(const Game&);
    double exhibit(const Game&, int subject, Order, const std::vector<Piece>& assembly, const Loadout* choice,
                   int focus, V& centre, const MotorSkin* garage = nullptr);
};
struct Vertex {
    F p, n;
};
std::array<std::vector<Vertex>, Count> meshes();
} // namespace tide
