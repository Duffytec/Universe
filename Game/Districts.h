#pragma once
#include "Geography.h"

namespace tide {
// One cell owns a settlement; its roads and influence may cross into adjacent cells.
// All local street, parcel and collision coordinates are metres in the same frame.
constexpr double townPitch = 3072., townOffset = -1280.;
struct Town {
    int i = 0, j = 0, nx = 0, nz = 0, place = -1;
    uint32_t seed = 0;
    V p{}, u{1., 0., 0.}, v{0., 0., 1.};
    double yaw = 0., sx = 0., sz = 0., intensity = 0., aridity = 0.;
    std::array<int16_t, 13> xLines{}, zLines{};
    std::array<uint16_t, 12> occupancy{};
    double xStreet(int k) const { return xLines[k + 6]; }
    double zStreet(int k) const { return zLines[k + 6]; }
    bool occupied(int a, int b) const {
        return a >= -nx && a < nx && b >= -nz && b < nz && (occupancy[b + 6] & (1u << (a + 6)));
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
};
std::string townLabel(const Town&);
std::string regionLabel(V p);
std::string placeName(const TownSite&);
const std::vector<int>& matchPlace(const std::string& query);
void loadPlaces(const std::filesystem::path& directory);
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
bool developed(double x, double z, double margin);
double gradeLandscape(double x, double z, double natural, Pavement* paint = nullptr);
enum class Use : uint8_t { Terrace, Flats, Business, Works, House, Park };
struct Parcel {
    V base, size;
    uint32_t id;
    Use use;
    int floors;
};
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
bool districtObstacle(V p, double r);
double districtSupport(V p);
} // namespace tide
