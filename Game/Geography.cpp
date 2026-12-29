#include "Geography.h"
#include "Corridors.h"
#include "Wayfinding.h"
#include "Coast.h"
#include "Wharf.h"
#include "Quarters.h"
#include "Districts.h"
#include "World.h"
#include <fstream>
#include <cstring>
#include <mutex>
#include <stdexcept>

namespace tide {
namespace {
constexpr int width = 4320, height = 2160;
std::vector<unsigned char> raster;
// The map is expanded once for the CPU sampler and the GPU. Eight samples
// share a bit width, so decoding never needs a per-sample entropy table.
std::vector<unsigned char> unpackRelief(const std::filesystem::path& path) {
    constexpr size_t total = width * height, control = total / 16;
    static_assert(width % 16 == 0);
    constexpr char error[] = "Bad Earth relief grid";
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    auto size = file.tellg();
    if (!file || size < std::streamoff(8 + control) || size > std::streamoff(8 + control + total))
        throw std::runtime_error(error);
    file.seekg(0);
    char head[8];
    // Pad the last group so the unaligned read is valid for all widths.
    std::vector<unsigned char> bytes(size_t(size), 0);
    if (!file.read(head, 8) || std::memcmp(head, "FTREL006", 8) ||
        !file.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(size) - 8))
        throw std::runtime_error(error);
    size_t at = control;
    std::vector<unsigned char> data(total);
    for (int y = 0; y < height; ++y) {
        unsigned last = 128;
        for (int x = 0; x < width; x += 8) {
            size_t base = y * width + x;
            unsigned b = (bytes[base / 16] >> ((x & 8) >> 1)) & 15;
            if (b > 8 || at + b > bytes.size() - 8)
                throw std::runtime_error(error);
            if (b == 0) {
                std::memset(data.data() + base, int(last & 255), 8);
                continue;
            }
            uint64_t word;
            std::memcpy(&word, bytes.data() + at, sizeof(word));
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
            word = __builtin_bswap64(word);
#endif
            at += b;
            unsigned mask = (1u << b) - 1;
            for (unsigned k = 0; k < 8; ++k) {
                unsigned z = unsigned(word) & mask;
                last += (z >> 1) ^ (0u - (z & 1u));
                data[base + k] = uint8_t(last);
                word >>= b;
            }
        }
    }
    if (at != bytes.size() - 8)
        throw std::runtime_error(error);
    return data;
}

// Categorical maps with independently addressable runs. Neither the CPU
// nor the GPU expands the global labels into per-sample arrays.
constexpr int coverX = 5120, coverY = 2560, climateX = 3600, climateY = 1800;
template <int cols, int rows, int bandWidth, int last, int missing> struct Categories {
    static_assert(cols % bandWidth == 0 && bandWidth <= 263 && last < 32);
    std::vector<uint8_t> runs;
    std::vector<uint32_t> starts;
    void load(const std::filesystem::path& file, const char* signature, const char* error) {
        std::ifstream input(file, std::ios::binary | std::ios::ate);
        auto size = input.tellg();
        if (!input || size < 9 || size > cols * rows + 8)
            throw std::runtime_error(error);
        input.seekg(0);
        char tag[8];
        runs.resize(size_t(size) - 8);
        if (!input.read(tag, 8) || std::string(tag, 8) != signature ||
            !input.read(reinterpret_cast<char*>(runs.data()), std::streamsize(runs.size())))
            throw std::runtime_error(error);
        uint32_t p = 0;
        starts.resize(cols * rows / bandWidth);
        for (auto& offset : starts) {
            offset = p;
            int count = 0;
            while (count < bandWidth) {
                if (p >= runs.size() || (runs[p] >> 3) > last)
                    throw std::runtime_error(error);
                int c = (runs[p++] & 7) + 1;
                if (c == 8) {
                    if (p >= runs.size())
                        throw std::runtime_error(error);
                    c += runs[p++];
                }
                count += c;
            }
            if (count != bandWidth)
                throw std::runtime_error(error);
        }
        if (p != runs.size())
            throw std::runtime_error(error);
    }
    int at(int x, int y) const {
        if (runs.empty())
            return missing;
        x = (x + cols) % cols;
        uint32_t p = starts[(std::clamp(y, 0, rows - 1) * cols + x) / bandWidth];
        int left = x % bandWidth;
        for (;;) {
            int code = runs[p++], n = (code & 7) + 1;
            if (n == 8)
                n += runs[p++];
            if (left < n)
                return code >> 3;
            left -= n;
        }
    }
};
using Cover = Categories<coverX, coverY, 128, 18, 18>;
using Zones = Categories<climateX, climateY, 240, 30, 0>;
Cover surface;
Zones climateZones;
struct Biome {
    double forest, crops, built, pine, arid, ice;
};
Biome biome(Geo g, double fallback) {
    // IGBP land classes are observations; canopy fractions and compositions
    // below are gameplay parameters. Interpolate attributes, never class IDs.
    static constexpr Biome classes[] = {
        {.21, .18, .0, .28, .073, .0}, // sea/coast
        {.95, .01, .0, .942, .00, .0}, // evergreen needleleaf
        {.98, .00, .0, .016, .00, .0},   {.81, .00, .0, .86, .012, .0},
        {.86, .042, .0, .16, .00, .0},   {.87, .056, .0, .47, .00, .0}, // mixed forest
        {.28, .041, .0, .13, .358, .0},  {.09, .052, .0, .18, .507, .0},
        {.51, .195, .0, .13, .12, .0}, // woody savanna
        {.23, .254, .0, .04, .258, .0},  {.105, .198, .0, .227, .164, .0},
        {.35, .123, .0, .08, .0, .0}, // wetlands
        {.064, .976, .0, .12, .038, .0}, {.091, .196, 1., .162, .063, .0},
        {.35, .746, .0, .171, .046, .0}, {.0, .0, .0, .41, .0, 1.}, // permanent snow/ice
        {.009, .007, .0, .0, .965, .0},  {.21, .18, .0, .28, .073, .0},
        {.342, .22, .0, .42, .0, .0},
    };
    double x = (wrap(g.lon) / (pi * 2.) + .5) * coverX - .5;
    double y = (.5 - g.lat / pi) * coverY - .5;
    int i = int(floor(x)), j = int(floor(y));
    double u = smooth(x - i), v = smooth(y - j);
    Biome b{};
    for (int a = 0; a <= 1; ++a)
        for (int k = 0; k <= 1; ++k) {
            int c = surface.at(i + k, j + a);
            const Biome& z = classes[c];
            double w = (k ? u : 1. - u) * (a ? v : 1. - v);
            b.forest += w * z.forest;
            b.crops += w * z.crops;
            b.built += w * z.built;
            b.pine += w * z.pine;
            b.ice += w * z.ice;
            b.arid += w * (c == 18                        ? fallback
                           : c == 16 || c == 7 || c == 10 ? z.arid * (.36 + .64 * fallback)
                                                          : z.arid);
        }
    return b;
}
const V up = harbour.normal();
const V east(-sin(harbour.lon), 0., cos(harbour.lon));
const V north(-cos(harbour.lon) * sin(harbour.lat), cos(harbour.lat), -sin(harbour.lon) * sin(harbour.lat));
const V axisX = east * cos(gridAngle) + north * sin(gridAngle);
const V axisZ = east * sin(gridAngle) - north * cos(gridAngle);
double heightAt(int x, int y) {
    x = (x + width) % width;
    int v = int(raster[std::clamp(y, 0, height - 1) * width + x]) - 128;
    return .75 * v * std::abs(v);
}
Region blend(Region a, Region b, double t) {
    double r = 1. - t;
    return {r * a.mean + t * b.mean,     r * a.roughness + t * b.roughness,
            r * a.snow + t * b.snow,     r * a.dryness + t * b.dryness,
            r * a.forest + t * b.forest, r * a.crops + t * b.crops,
            r * a.urban + t * b.urban,   r * a.conifer + t * b.conifer,
            r * a.east + t * b.east,     r * a.south + t * b.south,
            r * a.soil + t * b.soil};
}
// Geographic trigonometry and climate estimates are amortized over
// thousands of metre-scale terrain vertices in a thread-local lattice.
Region cell(int i, int j) {
    struct Cell {
        int x = 0, z = 0;
        bool full = false;
        Region region{};
    };
    thread_local std::array<Cell, 256> cache;
    auto& c = cache[(i & 15) + 16 * (j & 15)];
    if (!c.full || c.x != i || c.z != j) {
        Geo p = geography({i * 2048., 0., j * 2048.});
        constexpr double step = pi / (180. * 12.);
        double h = relief(p);
        double dx = relief({p.lon + step, p.lat}) - relief({p.lon - step, p.lat});
        double dz = relief({p.lon, p.lat + step}) - relief({p.lon, p.lat - step});
        double slope = std::abs(dx) + std::abs(dz);
        double lat = std::abs(p.lat) * 180. / pi;
        // A climatic proxy for biomes, not a historical weather record.
        double snow = 5100. * (1. - smooth((lat - 21.) / 54.)) - 26.;
        double dry = smooth((lat - 9.) / 14.) * smooth((42. - lat) / 12.) * smooth(h / 270.) *
                     smooth((750. - slope) / 670.);
        auto b = biome(p, dry);
        // Let observed farms and forests stay green in an otherwise arid
        // region. A built-up land-cover pixel alone says little about rain.
        int code = climateClass(p);
        double soil = (code == 4 || code == 5   ? .921
                       : code == 6 || code == 7 ? .564
                       : code == 8 || code == 9 ? .287
                       : code == 3              ? .182
                                                : 0.) *
                      (1. - .83 * std::max(b.forest, b.crops));
        double angle = gridNorth({i * 2048., 0., j * 2048.});
        V gradient = (right(angle) * dx + forward(angle) * dz) / std::max(455., slope);
        snow -= (snow + 31.) * smooth((b.ice - .25) / .67);
        c = {i,
             j,
             true,
             {h, smooth(slope / 950.), snow, b.arid, b.forest, b.crops, b.built, b.pine, gradient.x, gradient.z,
              soil}};
    }
    return c.region;
}
} // namespace

Geo geography(V local) {
    local -= initial;
    double d = std::hypot(local.x, local.z);
    if (d < .0001)
        return harbour;
    double a = d / sphereM;
    V v = up * cos(a) + (axisX * local.x + axisZ * local.z) * (sin(a) / d);
    return {atan2(v.z, v.x), asin(std::clamp(v.y, -1., 1.))};
}
V groundPoint(Geo place) {
    V normal = place.normal(), p(normal.Dot(axisX), 0., normal.Dot(axisZ));
    double s = length(p), c = normal.Dot(up);
    if (s < 1.e-12)
        return c >= 0. ? initial : initial + V(pi * sphereM, 0., 0.);
    return initial + p * (sphereM * atan2(s, c) / s);
}
V valleyOrigin() {
    // Align the lift to an even-metre lattice node in the global grid.
    static const V origin = [] {
        V v = groundPoint(valleyGeo);
        return V(2. * round(v.x * .5), 0., 2. * round(v.z * .5));
    }();
    return origin;
}
double valleyDatum() {
    return relief(valleyGeo) - 2.;
}
double gridNorth(V local) {
    if (flat(local, initial) < 100.)
        return gridAngle;
    Geo p = geography(local);
    double arc = std::min(pi * .5 - 1.e-7, std::abs(p.lat));
    double lat = p.lat < 0. ? -arc : arc;
    V n = groundPoint({p.lon, lat + 1.e-7}) - groundPoint({p.lon, lat - 1.e-7});
    return azimuth(n);
}
double flightDistance(Geo a, Geo b) {
    V p = a.normal(), q = b.normal();
    return sphereM * atan2(length(p.Cross(q)), p.Dot(q));
}
void loadRelief(const std::filesystem::path& directory, GroundData level) {
    static std::once_flag once;
    std::call_once(once, [&] {
        auto data = unpackRelief(directory / "relief.bin");
        Cover cover;
        cover.load(directory / "landcover.bin", "FTIGBP24", "Bad Earth land cover grid");
        Zones zones;
        zones.load(directory / "climate.bin", "FTKG2020", "Bad Earth climate grid");
        loadPlaces(directory);
        drive::configure(directory);
        loadCoast(directory);
        loadTerraces(directory);
        if (level != GroundData::RuralSurvey)
            loadRoadside(directory);
        if (level != GroundData::Terrain && level != GroundData::RuralSurvey)
            loadFrontages(directory);
        if (level == GroundData::Full || level == GroundData::ParkSurvey)
            loadParkland(directory, level == GroundData::ParkSurvey);
        if (level == GroundData::Full || level == GroundData::CourtSurvey || level == GroundData::ParkSurvey) {
            loadBerths(directory);
            loadCourts(directory, level == GroundData::CourtSurvey);
        }
        surface = std::move(cover);
        climateZones = std::move(zones);
        raster = std::move(data);
    });
}
const unsigned char* elevationData(int& w, int& h) {
    w = width;
    h = height;
    return raster.data();
}
int climateClass(Geo p, bool coast) {
    const double x = (wrap(p.lon) / (pi * 2.) + .5) * climateX;
    const double y = (.5 - std::clamp(p.lat, -pi * .5, pi * .5) / pi) * climateY;
    int ix = int(floor(x)), iy = int(floor(y));
    int climate = climateZones.at(ix, iy);
    if (!coast || climate)
        return climate;
    double best = 3.23;
    const double scale = cos(p.lat);
    for (int dz = -2; dz <= 2; ++dz)
        for (int dx = -2; dx <= 2; ++dx) {
            double u = (ix + dx + .5 - x) * scale, v = iy + dz + .5 - y;
            double d = u * u + v * v;
            if (d >= best)
                continue;
            int sampled = climateZones.at(ix + dx, iy + dz);
            if (sampled) {
                best = d;
                climate = sampled;
            }
        }
    return climate;
}
int landClass(Geo p) {
    return surface.at(int(floor((wrap(p.lon) / (pi * 2.) + .5) * coverX)),
                      int(floor((.5 - p.lat / pi) * coverY)));
}
double relief(Geo p) {
    if (raster.empty())
        return 0.;
    double x = (wrap(p.lon) / (2 * pi) + .5) * width - .5;
    double y = (.5 - std::clamp(p.lat, -pi * .5, pi * .5) / pi) * height - .5;
    int i = int(floor(x)), j = int(floor(y));
    double u = x - i, v = y - j;
    return (1. - v) * ((1. - u) * heightAt(i, j) + u * heightAt(i + 1, j)) +
           v * ((1. - u) * heightAt(i, j + 1) + u * heightAt(i + 1, j + 1));
}
double frontier(double x, double z) {
    return smooth((std::max(std::abs(x), std::abs(z)) - 5200.) / 19500.);
}
Region regionAt(double x, double z) {
    double t = frontier(x, z);
    Region coast{12., .38, 142., 0.};
    if (t <= 0. || raster.empty())
        return coast;
    x /= 2048.;
    z /= 2048.;
    int i = int(floor(x)), j = int(floor(z));
    auto a = blend(cell(i, j), cell(i + 1, j), x - i);
    auto b = blend(cell(i, j + 1), cell(i + 1, j + 1), x - i);
    return blend(coast, blend(a, b, z - j), t);
}
} // namespace tide
