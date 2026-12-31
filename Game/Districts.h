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
// Count lanes travelling in one direction. Each outer lane feeds a
// shorter circuit, peeling off to the right at its own pair of junctions.
// Inbound lanes start from the intersecting street on the far side.
struct Avenue {
    uint8_t pairs = 1, core = 0;
    static constexpr double pitch = 3.28, median = .78, kerb = .412;
    static double offset(int lane) { return median + (lane + .5) * pitch; }
    static double width(int n) { return median + n * pitch + kerb; }
    int lanes(int row) const {
        int block = row >= 0 ? row : -row - 1;
        return std::max(1, int(pairs) - std::max(0, block + 1 - int(core)));
    }
    int exit(int lane) const { return int(core) + int(pairs) - 1 - lane; }
};
struct Town {
    int i = 0, j = 0, nx = 0, nz = 0, place = -1;
    uint32_t seed = 0;
    Morphology city{};
    V p{}, u{1., 0., 0.}, v{0., 0., 1.};
    double yaw = 0., sx = 0., sz = 0., intensity = 0., aridity = 0.;
    // Affine transformation from this street frame in metres to a local
    // 15 by 15 neighbourhood in the Mollweide overview. Inactive in villages.
    int field = -1;
    bool highDensity = false, cold = false, roadside = false;
    uint8_t lettering = 0;
    Avenue avenue;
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
    void fitAvenue();
    double mainWidth() const;
    double mainWidth(int row) const {
        int count = avenue.lanes(row);
        return count == 1 ? mainWidth() : Avenue::width(count);
    }
    double intersection(int j) const { return mainWidth(j > 0 ? j - 1 : j); }
    double stopExtension(int i, int j, bool across) const {
        return !i && across && avenue.pairs > 1 ? intersection(j) - mainWidth() : 0.;
    }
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
    uint8_t lettering = 0;
};
std::string townLabel(const Town&);
std::string regionLabel(V p);
std::string placeName(const TownSite&);
const std::vector<int>& matchPlace(const std::string& query);
struct BuildingDensity {
    double coverage, weight, height;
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
constexpr double countryWidth = 3.91, primaryWidth = 4.78;
struct Pavement {
    // Horizontal offset to the nearest road centre, lane half width,
    // and distance to the second intersecting roadway. No world floats.
    float dx = 80, dz = 0, width = 0, junction = 80;
    float stripe = 1.f;
    bool paved(double margin = 0.) const {
        return width > 0.f && dx * dx + dz * dz < (width + margin) * (width + margin);
    }
};
Pavement roadSample(double x, double z);
Pavement roadSample(V position);
// Support on a known driving lane, with a height hint for flyovers.
double roadLevel(V position);
bool developed(double x, double z, double margin, double* ruralEdge = nullptr);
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
// Packed in the last padding byte of a temporary parcel. The 8-byte plots
// on persistent city pages don't allocate any per-building roof state.
struct RoofSpec {
    enum Form : uint8_t { Level, Gabled, Hipped, Multi };
    enum Surface : uint8_t { Clay, Slate, Sand, Grey, Blue, Oxide, Green, Silver };
    Form form : 2;
    Surface finish : 3;
    uint8_t turned : 1;
    uint8_t pitch : 2;
};
static_assert(sizeof(RoofSpec) == 1);
struct Parcel {
    V base, size;
    uint32_t id;
    Use use;
    int floors;
    Exterior shell = Exterior::Ordinary;
    bool flipped = false, rowhouse = false;
    RoofSpec roof{};
};
static_assert(sizeof(Parcel) == 64);
void fitDwelling(const Town&, Parcel&, bool fringe);
// Positions relative to the lot centre, in the street basis. A zero height is a gap.
double roofHeight(const Parcel& lot, double x, double z, double radius = 0.);
// One analytic roof in local metres. Its ridge stays at the mapped height.
// Taper at a hipped end is linear over a quarter of the span. Odd bay
// counts keep the principal ridge and entry centred on the plot.
struct RoofFrame {
    double span, run, rise;
    int bays;
    bool turned, hip, row;
    uint8_t key;
    static bool isRow(const Parcel& lot) { return lot.use == Use::Terrace && lot.roof.form == RoofSpec::Multi; }
    static int houses(const Parcel& lot) {
        return 1 + 2 * std::clamp(int((lot.roof.turned ? lot.size.x : lot.size.z) / 16.), 1, 4);
    }
    explicit RoofFrame(const Parcel& lot) {
        auto r = lot.roof;
        turned = r.turned;
        hip = r.form == RoofSpec::Hipped || (lot.use == Use::House && (lot.id >> 13) % 5 < 2);
        row = isRow(lot);
        key = uint8_t(lot.id >> 16);
        bays = row ? houses(lot) : r.form == RoofSpec::Multi ? 3 : 1;
        span = (turned ? lot.size.z : lot.size.x) + .72;
        run = ((turned ? lot.size.x : lot.size.z) + (bays == 1 ? .76 : 0.)) / (2 * bays);
        if (lot.use == Use::House)
            rise = std::min({2.18, lot.size.z * .154, std::max(.34, lot.size.y - 2.97)});
        else {
            double limit = lot.use == Use::Works ? (lot.floors == 1 ? .635 : 2.24) : .62 + .482 * lot.floors;
            double pitch = row                     ? .364 + .058 * r.pitch
                           : lot.use == Use::Works ? .119 + .052 * r.pitch
                                                   : .183 + .071 * r.pitch;
            rise = std::min(limit, run * pitch);
        }
    }
    double centre(int i) const { return run * (2 * i + 1 - bays); }
    double bayRise(int i) const {
        if (!row || i == bays / 2)
            return rise;
        auto style = (unsigned(key) + 47u * unsigned(i)) * 0x6a362193u;
        return rise * (1. - .047 * (style >> 29));
    }
    double drop(double x, double z, double radius) const {
        if (row) {
            // Ridges run in the mesh's local X direction. Rotating the
            // mesh a quarter turn maps its Z axis onto minus world X.
            double q = turned ? -x : z;
            auto index = [&](double v) { return std::clamp(int(.5 * (v / run + bays)), 0, bays - 1); };
            int first = index(q - radius), last = index(q + radius);
            double high = 0.;
            for (int i = first; i <= last; ++i)
                high = std::max(high, bayRise(i) * (1. - saturate((std::abs(q - centre(i)) - radius) / run)));
            return rise - high;
        }
        double along = std::abs(turned ? z : x), across = std::abs(turned ? x : z);
        if (bays > 1 && across > run)
            across = std::abs(across - 2. * run);
        double slope = (across - radius) / run;
        if (hip)
            slope = std::max(slope, (along - radius) * (4. / span) - 1.);
        return rise * saturate(slope);
    }
};
inline double ridge(const Parcel& lot) {
    return lot.use == Use::House || lot.roof.form != RoofSpec::Level ? RoofFrame(lot).rise : 0.;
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
bool inNewStreetFixture(V p, double radius, const struct Fleet* = nullptr);
bool districtObstacle(V p, double r, const struct Fleet* = nullptr);
double districtSupport(V p, const struct Fleet* = nullptr);
} // namespace tide
