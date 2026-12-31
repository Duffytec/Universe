#pragma once
#include "Basis.h"
#include "Districts.h"
#include <functional>
#include <future>
#include <memory>
#include <unordered_map>

namespace tide {
double highway(double z);
double earthKnot(double x, double z, Pavement* road = nullptr, bool bed = false);
double earthBase(double x, double z);
// Triangulated terrain, including open space under viaducts.
double earthFloor(double x, double z);
V overflightTint(double x, double z, double h);
bool portDeck(double x, double z);
bool fieldObstacle(V p, double radius);
struct CityLot {
    enum Side { Quay, Basin, Railway, Landmark, Workshop, Highrise };
    V centre, size;
    Side side = Quay;
};
CityLot backLot(int i, int j);
CityLot harbourLot(int slot);
CityLot bankLot(int i, int side);
// One compact plan describes both the silhouette and the solid surfaces
// probed by the drone, including the occupied roof of an offset tower.
// All dimensions are local to the plot, with Y measured from its footing.
struct Waterfront {
    enum Kit : uint8_t { None, Cooling, Vents, Cistern, Handler, Aerial };
    enum Form : uint8_t { Shed, WalkUp, Arcade, Terrace, Slab, Wing, Exchange };
    static constexpr double coping = .055, border = .197, band = .36;
    Form form = WalkUp;
    Kit kit = None;
    uint32_t seed = 0;
    std::array<Mass, 4> parts{};
    int count = 0;
    Mass lift{}, plant{};
    double antenna = 0.;
    bool landing = false, lobby = false;
    explicit Waterfront(const CityLot&);
};
// Highest physical landing surface at a probe, excluding decks overhead.
double citySupport(V, const struct Fleet* = nullptr);
// Nearest underside at or above this level. Empty sky returns 1e6 m.
double cityCeiling(V p, double radius);
int roofCharger(V p, V& centre);
bool cityObstacle(V p, double radius, const struct Fleet* = nullptr);
struct Prop {
    V p{};
    double height, angle;
    enum Type : uint8_t { Pine, Aspen, Boulder, Shrub, None } type;
    float tone;
    float cs = 1., sn = 0.;
};
Prop vegetation(int x, int z);
bool highlandObstacle(int site, V p, double radius);

// CPU-produced patches, uploaded into an atlas once on moving into a region.
// A stationary observer touches no tile data, even while looking around.
// All visible patches use one 17x17 index pattern regardless of scale.
class Landscape {
  public:
    static constexpr int edge = 16, samples = edge + 1, rows = 24, capacity = rows * rows;
    struct Height {
        float y;
        // Detailed rings use positive Y for canopy cover and negative Y
        // for the country road stripe phase. Reconstruct up from X and Z.
        // The transition ring at 64 m uses it for the coarser altitude.
        // Alpine / red pages below 64 m store the parent normal at
        // even knots here. Y is reconstructed from XZ for shading.
        F normal;
    };
    struct Pixels : std::array<Height, samples * samples> {
        std::array<std::array<int8_t, 4>, samples * samples> roads;
    };
    struct Key {
        int x, z, step;
        uint64_t tag() const {
            return (uint64_t(uint32_t(x / 32) & 0x07ffffff) << 37) |
                   (uint64_t(uint32_t(z / 32) & 0x07ffffff) << 10) | step;
        }
    };
    struct GroundCover {
        // X/Z in millimetres on a 32 m patch. Rotation and magnitude are
        // immutable, so the view loop need not generate angles or seeds.
        float y;
        uint16_t x, z;
        uint8_t cm, kind; // Low two bits select the mesh. Upper six encode lawn dryness.
        int species() const { return kind & 3; }
        float variety() const { return float(species()) + float(kind >> 2) / 64.f; }
        int8_t cs, sn;
    };
    static_assert(sizeof(GroundCover) == 12);
    // One worker-produced group represents 11 to 15 crowns. Roots are
    // packed in local 1/32 m units, independent of the moving render origin.
    struct Copse {
        float y;
        uint16_t x, z;
        uint16_t reach;
        int8_t dx, dz;
        uint8_t scale, tone, kind, phase;
    };
    static_assert(sizeof(Copse) == 16);
    struct Tile {
        Key origin{};
        V centre{};
        double radius = 0.;
        float top = 0, bottom = 0;
        unsigned last = 0;
        std::vector<Prop> props;
        std::vector<GroundCover> grass;
        std::vector<Copse> forest;
    };
    using Upload = std::function<void(int, const Pixels&)>;
    explicit Landscape();
    void update(V eye, const Upload& upload, int site = 0);
    bool loading() const { return job.valid(); }
    // Offline image sequences advance several seconds per rendered frame.
    // Build their exact terrain cut before measuring the next sensor pose.
    bool synchronous = false;
    V anchor{};
    std::vector<Tile> cache;
    std::vector<int> active;
    int generated = 0, peak = 0;
    static Pixels build(Tile& tile, int site = 0);
    static std::vector<Key> cover(V centre, bool horizon = true);

  private:
    struct Page {
        Tile tile;
        Pixels surface;
    };
    struct Batch {
        V centre;
        std::vector<Key> keys;
        std::vector<Page> pages;
        int zone = 0;
    };
    int zone = 0;
    unsigned generation = 0;
    std::unordered_map<uint64_t, int> table;
    std::future<Batch> job;
    static Batch compute(Batch batch);
    void commit(Batch data, const Upload& upload);
};
} // namespace tide
