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
    V centre, size;
};
CityLot backLot(int i, int j);
CityLot harbourLot(int slot);
CityLot bankLot(int i, int side);
inline bool isSpire(int i, int j) {
    return j == 1 && i == -2;
}
inline int floorTiers(double h) {
    return h > 70 ? 3 : h > 25 ? 2 : 1;
}
inline V tierSize(V s, int i) {
    return {s.x * (1. - .13 * i), s.y / floorTiers(s.y), s.z * (1. - .08 * i)};
}
// Highest physical landing surface at a probe, excluding decks overhead.
double citySupport(V);
int roofCharger(V p, V& centre);
bool cityObstacle(V p, double radius);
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
        // For Earth's detailed rings y of the normal stores canopy cover.
        // The transition ring at 64 m uses it for the coarser altitude.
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
    struct Grass {
        // Metres relative to the patch corner, y remains in metres ASL.
        float x, y, z, h;
    };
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
        std::vector<Grass> grass;
        std::vector<Copse> forest;
    };
    using Upload = std::function<void(int, const Pixels&)>;
    explicit Landscape();
    void update(V eye, const Upload& upload, int site = 0);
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
