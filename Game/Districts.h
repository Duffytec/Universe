#pragma once
#include "Geography.h"

namespace tide {
// One cell owns a settlement; its roads and influence may cross into adjacent cells.
// All local street, parcel and collision coordinates are metres in the same frame.
constexpr double townPitch = 3072., townOffset = -1280., maxTownRadius = 1810.;
// The JRC building-height overviews are reduced to eight bytes at each
// Natural Earth urban centre. These are priors for massing, not addresses.
struct Morphology {
    uint8_t core = 0, typical = 0, high = 0, peak = 0, density = 0, east = 0, south = 0, samples = 0;
    bool valid() const { return samples >= 3; }
};
static_assert(sizeof(Morphology) == 8);
struct Town {
    int i = 0, j = 0, nx = 0, nz = 0, place = -1;
    uint32_t seed = 0;
    Morphology city{};
    V p{}, u{1., 0., 0.}, v{0., 0., 1.};
    double yaw = 0., sx = 0., sz = 0., intensity = 0., aridity = 0.;
    // Affine transformation from this street frame in metres to a local
    // 15 by 15 neighbourhood in the Mollweide overview. Inactive in villages.
    int field = -1;
    bool highDensity = false, cold = false;
    F chartX{}, chartZ{};
    static constexpr int limit = 16;
    std::array<int16_t, 2 * limit + 1> xLines{}, zLines{};
    std::array<uint32_t, 2 * limit> occupancy{};
    double xStreet(int k) const { return xLines[k + limit]; }
    double zStreet(int k) const { return zLines[k + limit]; }
    bool occupied(int a, int b) const {
        return a >= -nx && a < nx && b >= -nz && b < nz && (occupancy[b + limit] & (1u << (a + limit)));
    }
    int xBlock(double x) const {
        int k = std::clamp(int(floor(x / sx)), -nx, nx - 1);
        return k + (x >= xStreet(k + 1)) - (x < xStreet(k));
    }
    int zBlock(double z) const {
        int k = std::clamp(int(floor(z / sz)), -nz, nz - 1);
        return k + (z >= zStreet(k + 1)) - (z < zStreet(k));
    }
    bool exists() const { return nx != 0; }
    double mainWidth() const;
    double halfX() const { return sx * nx; }
    double halfZ() const { return sz * nz; }
    V point(double x, double z) const { return p + u * x + v * z; }
    V local(V world) const {
        V d = world - p;
        return {d.Dot(u), d.y, d.Dot(v)};
    }
};
struct TownSite {
    Geo location{};
    V pos{};
    std::string name;
    int rank = 0;
    Morphology city{};
    int field = -1;
};
std::string townLabel(const Town&);
std::string regionLabel(V p);
std::string placeName(const TownSite&);
const std::vector<int>& matchPlace(const std::string& query);
struct BuildingDensity {
    double coverage, weight;
};
BuildingDensity buildingDensity(int id, V p);
void loadPlaces(const std::filesystem::path& directory);
void loadTerraces(const std::filesystem::path& directory);
const std::vector<TownSite>& townSites();
Town district(int i, int j);
std::vector<Town> nearbyTowns(V eye, double range);
struct Link {
    V a, b;
    double width;
};
std::vector<Link> regionalRoads(V eye, double range);
double naturalElevation(double x, double z);
struct Pavement {
    // Horizontal offset to the nearest road centre, lane half width,
    // and distance to the second intersecting roadway. No world floats.
    float dx = 80, dz = 0, width = 0, junction = 80;
    bool paved(double margin = 0.) const {
        return width > 0.f && dx * dx + dz * dz < (width + margin) * (width + margin);
    }
};
Pavement roadSample(double x, double z);
Pavement roadSample(V position);
// Support on a known driving lane, with a height hint for flyovers.
double roadLevel(V position);
bool developed(double x, double z, double margin);
double gradeLandscape(double x, double z, double natural, Pavement* paint = nullptr, bool bed = false);
enum class Use : uint8_t { Terrace, Flats, Business, Works, House, Park };
enum class Exterior : uint8_t {
    Ordinary,
    Shop,
    Estate,
    Office,
    Apartment,
    Cottage,
    House,
    Garage,
    Market,
    Adobe,
    Villa,
    Tower,
    Workshop,
    School,
    Depot,
    Count
};
struct Parcel {
    V base, size;
    uint32_t id;
    Use use;
    int floors;
    Exterior shell = Exterior::Ordinary;
    bool flipped = false, rowhouse = false;
};
void fitDwelling(const Town&, Parcel&, bool fringe);
// Positions relative to the lot centre, in the street basis. A zero height is a gap.
double roofHeight(const Parcel& lot, double x, double z, double radius = 0.);
inline double ridge(const Parcel& lot) {
    return lot.use == Use::House ? std::min(2.18, lot.size.z * .154) : 0.;
}
// Local metres from the plot centre. Each box is supported by the preceding
// box. Rendering, the collision solver and the reflection map have one source.
struct Mass {
    V base, size;
    double roof() const { return base.y + size.y; }
};
struct Structure {
    std::array<Mass, 4> masses{};
    int walls = 0;
    bool lift = false;
    int count() const { return walls + int(lift); }
};
Structure structure(const Parcel& lot);
struct Block {
    std::array<Parcel, 8> lots;
    int count = 0;
};
Block blockPlan(const Town&, int i, int j);
enum class FixtureKind : uint8_t { Stop, Seat, Cycle, Vendor, Hydrant, Mail, Bin, Pole, Car };
struct Fixture {
    FixtureKind kind;
    V pos;
    uint8_t quarter = 0, variant = 0;
    // Width and depth are measured in the town axes after rotation.
    V dimensions() const;
};
struct Streetside {
    std::array<Fixture, 32> item;
    int count = 0;
};
bool parking(const Parcel& lot);
Streetside furnish(const Town&, int i, int j, const Block&);
bool districtObstacle(V p, double r);
double districtSupport(V p);
} // namespace tide
