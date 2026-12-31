#pragma once
#include "Basis.h"
#include <memory>
#include <iosfwd>

namespace tide {
// SI kilograms in the refinery. Volumes used by the printer are litres of
// consolidated material; enclosed air does not consume feedstock.
enum Element { Fe, Al, C, H, O, N, Si, Cu, Li, Ti, Ni, Mg, Elements };
enum class Feed : uint8_t {
    Steel,
    Aluminium,
    Foam,
    Polymer,
    Copper,
    Carbon,
    Glass,
    Titanium,
    Frame,
    Circuit,
    Ore,
    Biomass,
    Water,
    End
};
constexpr int printable = int(Feed::Frame);
struct Mix {
    const char* name;
    double density; // kg/L
    V color;
    std::array<double, Elements> weight;
};
extern const Mix feeds[];
extern const char* const symbol[];
struct Matter {
    std::array<double, Elements> kg{};
    double mass() const;
    Matter& add(const Matter&);
    int shortOf(const Matter&) const;
    bool can(const Matter& m) const { return shortOf(m) < 0; }
    bool take(const Matter&);
    int batches(const Matter&) const;
};
Matter material(Feed, double litres);
Matter components(double structure, double circuit);
Matter battery();
struct Constituent {
    Feed feed;
    double litres;
};
using Inputs = std::array<Constituent, 7>;
constexpr int donorCount = 15;
static_assert(donorCount < 32);
constexpr uint32_t allDonors = (1u << donorCount) - 1;
struct Node {
    V pos;
    double frame, electronics;
    const char* name;
    double yaw;
    V size;
    double base;
    Feed stream;
    double extra;
    double roadRatio = 0.;
    Inputs materials() const;
    double litres() const;
    Matter yield() const;
    V centre() const { return pos + V(0., base + .5 * size.y, 0.); }
    double distance(V p) const;
    bool blocks(V p, double radius, double height) const;
};
extern const std::array<Node, donorCount> nodes;
uint32_t donorMask(V p, uint32_t taken);
bool blockedByDonor(V p, double radius, double height, uint32_t taken);
inline constexpr double roadMass = 1550., roadDisplacement = 1280.;
// Used by the startup donor table. Vector3 has a non-constexpr constructor.
inline V roadSize() {
    return {2.165, 1.842, 4.637};
}
extern const Inputs roadMaterials;
struct Plan {
    const char* name;
    double frame, electronics;
    Matter bill(bool boost = false) const;
    double litres() const { return frame + electronics; }
};
extern const Plan plans[5];

// Shared, renderer-independent mesh. Positions span [-32767,32767] on each
// local axis, normals are signed bytes, RGB is linear paint in display space.
// A blueprint is immutable, so inspecting or saving a world never clones a mesh.
#pragma pack(push, 1)
struct PackedVertex {
    int16_t p[3];
    int8_t n[3];
    uint8_t rgb[3];
};
#pragma pack(pop)
static_assert(sizeof(PackedVertex) == 12);
struct Geometry {
    std::vector<PackedVertex> vertices;
    std::vector<uint16_t> indices;
    // Two optional screen-space levels share the same immutable vertices.
    std::array<std::vector<uint16_t>, 2> detail;
    // Centred translations in the same signed coordinates as PackedVertex.
    using Offset = std::array<int16_t, 4>;
    std::vector<Offset> pattern;
    size_t copies() const { return std::max<size_t>(1, pattern.size()); }
    static constexpr size_t maxCopies = 1024, drawBudget = 196608;
};
constexpr int maxBlueprints = 8, maxObjects = 256, maxFacets = 16000;
constexpr uint32_t maxSourceFacets = 2000000;
struct Blueprint {
    std::string name;
    V size{};
    double litres = 0;
    uint32_t faces = 0;
    std::shared_ptr<const Geometry> mesh;
    bool valid() const;
};
// A bracket, beam and block support real material and dimensional changes.
// The rover and collector have a component bill and an enclosed displacement.
enum Product {
    Float,
    Girder,
    Plate,
    Collector,
    Rover,
    DroneBay,
    JetPod,
    Custom,
    Products = Custom + maxBlueprints
};
enum Socket { Loose, Fixed, Hull, Roof, Port, Starboard, Nose, Tail, Belly, Sockets };
constexpr int faces = 6, maxDepth = 12;
extern const char* const orientations[faces];
V mountSize(V physical, int face);
extern const char* const fittings[];
struct Part {
    std::string name;
    V size; // metres, full x y z
    double litres = 0., displacement = 0.;
    Matter bill;
    V color;
};
struct Order {
    int product = Float;
    Feed feed = Feed::Foam;
    double scale = 1, yaw = 0;
    Socket socket = Loose;
    int parent = 0;
    int face = 0;
    double along = 0., across = 0.;
};
struct PumpDrive {
    // Only a JetPod has electrical/mechanical state. Charge is fractional.
    double energy = 0., port = 0., starboard = 0.;
    double turn = 0., trim = 0., roll = 0.;
    double wet = 0., watts = 0., solar = 0.;
    double vane = 0.; // current speed-limited deflection command, reconstructed by the flow solver
    static V outlet(int sign) { return {sign * .347, -.424, .96}; }
    static constexpr double joules = 1.26e3 * 3600., pilotMass = 91.;
    void park() { port = starboard = turn = trim = roll = wet = watts = solar = vane = 0.; }
};
struct Piece {
    Order order;
    int id = 0, site = 0;
    // Position is geometric centre. Attached children use resolved world poses.
    V p{}, v{};
    double yaw = 0, pitch = 0, bank = 0, wet = 0, rest = 0;
    V size{};
    double kg = 0., displaced = 0., load = 0.;
    // Derived only at assembly edits / save restoration. A negative base
    // indicates the ship's cargo rack. The root's own frame contains every
    // descendant so the hot path needs no ID lookups or pointer chasing.
    PumpDrive drive;
    bool obstructed = false;
    int helm = -1; // index of the twin-jet controls in this rigid group
    V inertia{};   // kg m^2, about the unoccupied mass centre
    int base = -2, link = -1, depth = 0, first = -1, next = -1;
    V offset{}, centreMass{};
    double twist = 0., foot = 0., top = 0., reach = 0., volume = 0.;
    bool onboard() const { return base == -1; }
    bool root() const { return order.socket <= Fixed; }
    bool rover() const { return order.product == Rover; }
    bool fixed() const { return order.socket == Fixed; }
    double mass() const { return kg + load; }
    double radius() const { return std::max(reach, .5 * std::max(size.x, size.z)); }
};
// Upright waterline with a seated pilot in still water. One calculation
// per assembly change. Runtime roll and trim still come from the wave solver.
struct Flotation {
    V centre{}, buoyancy{};
    double mass = 0., capacity = 0., waterline = 0., draft = 0.;
    double gm = 0., offset = 0.;
    bool obstructed = false;
    bool hull() const { return mass > 0.; }
    bool floats() const { return capacity > mass; }
    bool risky() const { return gm < .056 || std::abs(offset) > .27 * gm; }
};
Flotation flotation(const std::vector<Piece>&);
V riderOffset(const Piece& pod);
const char* composeRig(std::vector<Piece>& pieces, bool validate = true);
bool orientable(int product);
constexpr int scanHull = -1, scanEV = -2, scanDonor = -3;
struct Workshop {
    Matter store;
    std::vector<Blueprint> library;
    std::vector<Piece> pieces;
    std::vector<uint64_t> mined;
    int next = 1, pilot = 0, skipper = 0;
    bool stripped = false, turbo = false;
    int count() const { return Custom + int(library.size()); }
    int addDesign(Blueprint design);
    Part recipe(const Order&) const;
    Piece* find(int id);
    const Piece* find(int id) const;
    bool recount();
    bool contains(int parent, int id) const;
    double payload() const;
    bool has(int parent, Socket s) const;
    void save(std::ostream&) const;
    bool load(std::istream&);
    void migrate(int metal, int cells, int stage);
};
} // namespace tide
