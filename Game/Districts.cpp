#include "ArtInput.h"
#include "Roads.h"
#include "Corridors.h"
#include "Signs.h"
#include "Viaduct.h"
#include "Quarters.h"
#include "Forecourt.h"
#include "RoofPlant.h"
#include "FittingContact.h"
#include "Greenway.h"
#include "Verge.h"
#include "PowerWay.h"
#include "Pocket.h"
#include "Parkland.h"
#include "Suburbs.h"
#include "Coast.h"
#include "Wharf.h"
#include "Fleet.h"
#include "Promenade.h"
#include "Landscape.h"
#include <fstream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <unordered_map>

namespace tide {
namespace {
constexpr int empty = -1000000;
constexpr double catchment = townPitch * 12;
constexpr double pad = 240.;
int cx(double x) {
    return int(floor(x / townPitch + .5));
}
int cz(double z) {
    return cx(z - townOffset);
}
int bin(double x) {
    return int(floor(x / catchment));
}
uint64_t key(int i, int j) {
    return (uint64_t(uint32_t(i)) << 32) | uint32_t(j);
}
uint32_t mixBits(uint32_t a) {
    a = (a ^ (a >> 16)) * 0x7feb352du;
    a = (a ^ (a >> 15)) * 0x846ca68bu;
    return a ^ (a >> 16);
}
uint32_t seedFor(int x, int z) {
    return mixBits(uint32_t(x) * 0x9e3779b9u + uint32_t(z) * 0x27d4eb2du + 0x1a0b7193u);
}
double square(double x) {
    return x * x;
}
double d2(V a, V b) {
    return square(a.x - b.x) + square(a.z - b.z);
}
constexpr int first = -5, last = 6;
bool trunk(int i, int j) {
    return !i && j >= first && j <= last;
}
double trunkX(int j) {
    Random rng{seedFor(0, j)};
    return rng.range(-388., 388.) * (std::abs(j) < 2 ? .37 : 1.);
}
double trunkY(int j) {
    Random rng{seedFor(0, j) ^ 0xec0a376au};
    return j == 0 ? 13. : j == 1 ? 18. : rng.range(10., 42.);
}
constexpr double northEnd = townOffset + first * townPitch, southEnd = townOffset + last * townPitch;
double trunkHeight(double z) {
    int j = std::clamp(cz(z), first, last);
    double at = townOffset + j * townPitch;
    if (std::abs(z) <= 382.)
        return 0.;
    if (z > townOffset && z < townOffset + townPitch)
        return trunkY(z < 0 ? 0 : 1) * smooth((std::abs(z) - 382.) / 564.);
    double dy = z - at;
    int next = std::clamp(j + (dy < 0 ? -1 : 1), first, last);
    double t = std::clamp((std::abs(dy) - 498.) / (townPitch - 996.), 0., .5);
    int lower = std::min(j, next);
    double roll = double(int(seedFor(4, lower) % 17) - 8);
    return trunkY(j) + (trunkY(next) - trunkY(j)) * smooth(t) + roll * square(sin(pi * t));
}
struct Gazetteer {
    std::vector<TownSite> places;
    std::vector<std::array<uint8_t, 225>> density;
    std::vector<V> chartOrigins;
    std::unordered_map<uint64_t, std::vector<int>> bins;
};
Gazetteer index;
double nearest(int x, int z, V p, int& focus, int& influence) {
    int a = bin(p.x), b = bin(p.z);
    double attraction = 0.;
    for (int j = b - 1; j <= b + 1; ++j)
        for (int i = a - 1; i <= a + 1; ++i) {
            auto it = index.bins.find(key(i, j));
            if (it == index.bins.end())
                continue;
            for (int n : it->second) {
                auto& q = index.places[n];
                if (cx(q.pos.x) == x && cz(q.pos.z) == z && (focus < 0 || q.rank > index.places[focus].rank))
                    focus = n;
                double strength = q.rank / 16.;
                double r = 6300. + strength * strength * 30000.;
                double k = d2(p, q.pos) / square(r);
                if (k < 1.) {
                    double score = (.38 + .62 * strength) * square(1. - k);
                    if (score > attraction) {
                        attraction = score;
                        influence = n;
                    }
                }
            }
        }
    return attraction;
}
// Keep the native grid orientation even when the ground plane is oblique
// to true north. Only a settlement proposal performs a projection.
V builtCell(Geo place) {
    double theta = place.lat;
    for (int k = 0; k < 10; ++k) {
        double ds =
            (2. * theta + sin(2. * theta) - pi * sin(place.lat)) / std::max(.000001, 2. + 2. * cos(2. * theta));
        theta -= ds;
        if (std::abs(ds) < 1.e-10)
            break;
    }
    constexpr double scale = 1.4142135623730951 * 6378137.;
    return {(18041000. + 2. * scale / pi * place.lon * cos(theta)) * 45103. / 36082000., 0.,
            (9000000. - scale * sin(theta)) / 800.};
}
struct Built {
    double height = 0., coverage = 0., weight = 0.;
};
Built massAt(const Town& town, double x, double z) {
    Built result;
    if (town.field < 0)
        return result;
    auto transform = [&](F a) { return a.x * x + a.z * z + a.y; };
    double u = transform(town.chartX), v = transform(town.chartZ);
    if (u < 0. || v < 0. || u >= 14. || v >= 14.)
        return result;
    int i = int(u), j = int(v);
    auto& data = index.density[town.field];
    for (int b = 0; b < 2; ++b)
        for (int a = 0; a < 2; ++a) {
            double s = (a ? u - i : 1. - (u - i)) * (b ? v - j : 1. - (v - j));
            int d = data[(j + b) * 15 + i + a];
            result.coverage += s * (d & 15) / 24.;
            if (d) {
                result.weight += s;
                result.height += s * square((d >> 4) * .5);
            }
        }
    if (result.weight > .01)
        result.height /= result.weight;
    return result;
}
void locate(Town& t, int slot) {
    if (slot < 0 || index.places[slot].field < 0 || d2(t.p, index.places[slot].pos) > square(7900.))
        return;
    auto& centre = index.places[slot];
    V mid = index.chartOrigins[centre.field], at = builtCell(geography(t.p));
    V dx = (builtCell(geography(t.p + t.u * 100.)) - at) * .01;
    V dz = (builtCell(geography(t.p + t.v * 100.)) - at) * .01;
    if (flat(dx, {}) > .01 || flat(dz, {}) > .01)
        return;
    t.field = centre.field;
    t.chartX = floats({dx.x, at.x - floor(mid.x) + 6.5, dz.x});
    t.chartZ = floats({dx.z, at.z - floor(mid.z) + 6.5, dz.z});
}
bool inundated(const Town& t, double x, double z) {
    auto p = t.point(x, z);
    auto q = coastalSurvey(p.x, p.z);
    return q.mapped > .62 && q.water > .58 && q.elevation < 33.;
}
void trimShore(Town& t) {
    if (t.field < 0)
        return;
    // Maintain a contiguous street on each side of the arterial spine.
    // Trim flooded outer plots without marooning adjacent blocks.
    for (int j = -t.nz; j < t.nz; ++j) {
        if (j == 0 || j == -1)
            continue;
        double z = (t.zStreet(j) + t.zStreet(j + 1)) * .5;
        for (int sign : {-1, 1}) {
            bool wet = false;
            for (int a = 1; a < t.nx; ++a) {
                int i = sign < 0 ? -a - 1 : a;
                if (!t.occupied(i, j))
                    break;
                if (!wet)
                    wet = inundated(t, (t.xStreet(i) + t.xStreet(i + 1)) * .5, z);
                if (wet)
                    t.occupancy[j + Town::limit] &= ~(1u << (i + Town::limit));
            }
        }
    }
}
Town propose(int i, int j, bool roadside = false) {
    Town t;
    t.i = i;
    t.j = j;
    t.seed = seedFor(i, j);
    Random rng{t.seed};
    const bool main = trunk(i, j);
    V m{i * townPitch, 0., j * townPitch + townOffset};
    // The packed road graph uses the X draw before Z. Braced initializers
    // guarantee the same order on every compiler, including candidate retries.
    t.p = m + V{rng.range(-768., 768.), 0., rng.range(-768., 768.)};
    if (main)
        t.p = {trunkX(j), trunkY(j), m.z};
    if (d2(t.p, valleyOrigin()) < square(11000.) || d2(t.p, {}) > square(pi * sphereM - 3100.))
        return t;
    int influence = -1;
    double urban = nearest(i, j, m, t.place, influence);
    if (t.place >= 0 || influence >= 0)
        t.lettering = index.places[t.place >= 0 ? t.place : influence].lettering;
    if (main)
        t.lettering = 1;
    // Leave the authored harbour corridor intact. Adjacent generated
    // suburbs inherit the lower part of the city's height distribution.
    if (!main && (t.place >= 0 || (urban > .25 && influence >= 0))) {
        t.city = index.places[t.place >= 0 ? t.place : influence].city;
        if (t.place < 0) {
            t.city.core = t.city.typical;
            t.city.peak = uint8_t(t.city.high * 2 / 3);
            t.city.high = uint8_t((t.city.high * 4 + t.city.core * 3) / 8);
            t.city.density = uint8_t(t.city.density * .817);
        }
    }
    if (!main && t.place >= 0)
        t.p = index.places[t.place].pos;
    Region region = regionAt(t.p.x, t.p.z);
    auto basin = coastalSurvey(t.p.x, t.p.z);
    bool mappedLand = basin.mapped > .63 && basin.water < .57;
    if (mappedLand && urban > .46)
        urban = std::max(.86, urban);
    t.aridity = region.dryness;
    urban = std::max(urban, .96 * region.urban);
    const double local = 1. - smooth((std::max(std::abs(m.x), std::abs(m.z)) - 5200.) / 13000.);
    if (main) {
        t.intensity = j == 0 ? .56 : j == 1 ? .29 : rng.range(.11, .62);
    } else if (t.place >= 0) {
        t.intensity = .33 + .67 * index.places[t.place].rank / 16.;
        // A five-minute DEM can put a real harbour on an underwater pixel.
        // Restore only the small inhabited terrace, never a causeway across an ocean.
        t.p.y = std::max(4.6, naturalElevation(t.p.x, t.p.z));
    } else {
        double prob = (.114 + .904 * sqrt(urban)) * (1. - .78 * region.roughness) * (1. - .61 * region.dryness);
        prob *= 1. - .69 * smooth((region.forest - .474) * 2.17);
        if ((rng.next() > std::max(prob, local * .927) && !roadside) || (region.mean < -22. && !mappedLand) ||
            region.mean > region.snow + 440.)
            return t;
        // Try a few footprints before accepting a hill or a marsh. The best
        // compact shelf wins. No surfaceHeight calls from this layer.
        double cost = 1.e10;
        for (int k = 0; k < 6; ++k) {
            V q = k == 0 ? t.p : m + V{rng.range(-962., 962.), 0., rng.range(-962., 962.)};
            q.y = naturalElevation(q.x, q.z);
            if (q.y < 1.15 || q.y > 4730.)
                continue;
            double variation = 0., height = q.y;
            for (auto off : {V(151., 0., 83.), V(-151., 0., -83.), V(83., 0., -151.), V(-83., 0., 151.)}) {
                double h = naturalElevation(q.x + off.x, q.z + off.z);
                variation += std::abs(q.y - h) + std::max(0., -h) * 2.;
                height += h;
            }
            if (variation < cost) {
                t.p = q;
                t.p.y = std::max(3.6, height * .2);
                cost = variation;
                if (variation < 7.)
                    break;
            }
        }
        if (cost > 89. + local * 245. + urban * 50.)
            return t;
        t.intensity =
            std::clamp(.05 + .66 * urban + .33 * local + rng.range(-.16, .13) - cost * .001, .04, .88);
    }
    auto geo = geography(t.p);
    double lon = geo.lon * 180. / pi, lat = geo.lat * 180. / pi;
    t.cold = std::abs(lat) > 45. || region.mean > 1730.;
    t.highDensity = (lon > 102. && lon < 146. && lat > 18. && lat < 48. && t.intensity > .45) ||
                    (t.city.valid() && t.city.density >= 171 && t.city.typical >= 26);
    // Streets loosely follow the local contour rather than sharing one global grid.
    if (!main) {
        double dx = naturalElevation(t.p.x + 120., t.p.z) - naturalElevation(t.p.x - 120., t.p.z);
        double dz = naturalElevation(t.p.x, t.p.z + 120.) - naturalElevation(t.p.x, t.p.z - 120.);
        t.yaw = std::remainder(atan2(dz, dx) + rng.range(-.24, .24), .5 * pi);
        t.u = right(t.yaw);
        t.v = forward(t.yaw) * -1.;
    }
    t.sx = round(rng.range(73., 105.));
    t.sz = round(rng.range(64., 97.));
    t.nx = std::clamp(int(1.2 + t.intensity * 4.9 + rng.range(-.6, .65)), 1, 6);
    t.nz = std::clamp(int(1.45 + t.intensity * 5.3 + rng.range(-.6, .65)), 1, 6);
    if (main)
        t.nz = std::min(t.nz, 4);
    if (!main && t.city.valid())
        locate(t, t.place >= 0 ? t.place : influence);
    if (t.field >= 0) {
        // Only rows next to the two main streets are mandatory. Narrow the
        // core if a surveyed river, estuary or coast crosses either street.
        for (int k = 2; k <= t.nx; ++k)
            if (inundated(t, k * t.sx, 0.) || inundated(t, -k * t.sx, 0.))
                t.nx = k - 1;
        for (int k = 2; k <= t.nz; ++k)
            if (inundated(t, 0., k * t.sz) || inundated(t, 0., -k * t.sz))
                t.nz = k - 1;
    }
    // Shift interior streets without disturbing the four arterial gates.
    for (int k = -t.nx; k <= t.nx; ++k)
        t.xLines[k + Town::limit] =
            int16_t(k * t.sx + (k && std::abs(k) < t.nx ? round(rng.range(-13., 13.)) : 0.));
    for (int k = -t.nz; k <= t.nz; ++k)
        t.zLines[k + Town::limit] =
            int16_t(k * t.sz + (k && std::abs(k) < t.nz ? round(rng.range(-11., 11.)) : 0.));
    // Rows grow out from the main junction, thinning into farmsteads and woodlots.
    double bias = rng.range(-.286, .286);
    for (int b = -t.nz; b < t.nz; ++b) {
        double dz = (b + .5) / t.nz;
        for (int sign : {-1, 1}) {
            double factor = 1.07 - .88 * dz * dz + sign * bias * dz + rng.range(-.36, .24);
            int n = std::abs(b + .5) < 1. ? t.nx : std::clamp(int(round(t.nx * factor)), 1, t.nx);
            for (int k = 0; k < n; ++k) {
                int a = sign < 0 ? -k - 1 : k;
                t.occupancy[b + Town::limit] |= 1u << (a + Town::limit);
            }
        }
    }
    return t;
}
} // namespace

namespace {
struct Corridor {
    std::vector<uint32_t> marks;
    // No per-cell hash table or per-road allocations during play.
    // Only allocate the row directory if this data pack is present.
    std::vector<uint32_t> rows;
    unsigned find(int i, int j) const {
        if (rows.empty() || i < -8192 || i >= 8192 || j < -8192 || j >= 8192)
            return 16u;
        auto k = trailKey(i, j);
        auto a = marks.begin() + rows[j + 8192], b = marks.begin() + rows[j + 8193];
        auto it = std::lower_bound(a, b, k);
        return it == b || (*it >> 4) != (k >> 4) ? 16u : *it & 15u;
    }
} corridor;
} // namespace
void loadRoadside(const std::filesystem::path& root) {
    std::ifstream f(root / "corridors.bin", std::ios::binary | std::ios::ate);
    if (!f)
        return;
    char tag[8];
    std::streamoff size = f.tellg();
    f.seekg(0);
    Corridor data;
    if (size < 8 || size > 4 * 1024 * 1024 || (size - 8) % 4 || !f.read(tag, 8) ||
        std::string(tag, 8) != "FTWAY001")
        throw std::runtime_error("Invalid intercity survey");
    data.marks.resize(size_t((size - 8) / 4));
    if (!f.read(reinterpret_cast<char*>(data.marks.data()), size - 8))
        throw std::runtime_error("Truncated intercity survey");
    data.rows.resize(16385);
    for (size_t k = 0; k < data.marks.size(); ++k) {
        auto v = data.marks[k];
        if (k && (data.marks[k - 1] >> 4) >= (v >> 4))
            throw std::runtime_error("Unsorted intercity survey");
        data.rows[1 + (v >> 18)]++;
    }
    for (int j = 1; j <= 16384; ++j)
        data.rows[j] += data.rows[j - 1];
    corridor = std::move(data);
}
Town roadsideJunction(double draw) {
    if (corridor.marks.empty())
        return {};
    auto code =
        corridor.marks[std::min(corridor.marks.size() - 1, size_t(saturate(draw) * corridor.marks.size()))];
    return district(int((code >> 4) & 16383u) - 8192, int(code >> 18) - 8192);
}
Town roadsideSite(int i, int j, unsigned bearing) {
    // Keep the original seed and all geophysical rejection criteria.
    // There is room for a tiny road junction on just two opposite corners.
    auto t = propose(i, j, true);
    if (!t.exists() || t.place >= 0 || trunk(i, j))
        return {};
    t.roadside = true;
    t.field = -1;
    t.city = {};
    t.highDensity = false;
    t.nx = t.nz = 1;
    t.intensity = .063;
    t.yaw = (bearing & 15u) * (pi / 32.);
    t.u = right(t.yaw);
    t.v = forward(t.yaw) * -1.;
    t.occupancy = {};
    for (int k : {-1, 0}) {
        int x = t.seed & 1 ? k : -k - 1;
        t.occupancy[k + Town::limit] = 1u << (x + Town::limit);
    }
    // The original proposal may have jittered the first interior road.
    for (int k : {-1, 1}) {
        t.xLines[Town::limit + k] = int16_t(k * t.sx);
        t.zLines[Town::limit + k] = int16_t(k * t.sz);
    }
    return t;
}

void loadPlaces(const std::filesystem::path& directory) {
    std::ifstream f(directory / "places.bin", std::ios::binary);
    char tag[8];
    uint32_t count;
    if (!f.read(tag, 8) || std::string(tag, 8) != "FTTOWN01" || !f.read(reinterpret_cast<char*>(&count), 4) ||
        !count || count > 50000)
        throw std::runtime_error("Invalid Earth settlement table");
    Gazetteer result;
    result.places.reserve(count);
    for (uint32_t n = 0; n < count; ++n) {
        int32_t x, y;
        uint8_t rank, length;
        if (!f.read(reinterpret_cast<char*>(&x), 4) || !f.read(reinterpret_cast<char*>(&y), 4) ||
            !f.read(reinterpret_cast<char*>(&rank), 1) || !f.read(reinterpret_cast<char*>(&length), 1) ||
            std::abs(double(x)) > 180000000. || std::abs(double(y)) > 90000000. || rank > 16 || length > 63)
            throw std::runtime_error("Bad settlement record");
        std::string name(length, ' ');
        if (!f.read(name.data(), length))
            throw std::runtime_error("Truncated settlement name");
        Geo g{x * (pi / 180000000.), y * (pi / 180000000.)};
        V p = groundPoint(g);
        result.places.push_back({g, p, std::move(name), rank});
        result.bins[key(bin(p.x), bin(p.z))].push_back(int(n));
    }
    if (f.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Trailing data in settlement table");
    // Terrain-only survey tools can build the city seed before artwork exists.
    if (ArtInput stores(directory / "shops.bin", ArtInput::Optional); stores) {
        if (Signs::header(stores) != count)
            throw std::runtime_error("Incompatible shop lettering");
        for (auto& entry : result.places)
            if (!stores.read(reinterpret_cast<char*>(&entry.lettering), 1) ||
                entry.lettering >= Signs::languages)
                throw std::runtime_error("Unknown shop lettering");
    }
    std::ifstream data(directory / "heights.bin", std::ios::binary);
    uint32_t records = 0;
    if (!data.read(tag, 8) || std::string(tag, 8) != "FTCITY01" ||
        !data.read(reinterpret_cast<char*>(&records), 4) || records != count)
        throw std::runtime_error("Incompatible Earth city heights");
    for (auto& entry : result.places)
        if (!data.read(reinterpret_cast<char*>(&entry.city), sizeof(entry.city)) || entry.city.samples > 225)
            throw std::runtime_error("Bad city height record");
    if (data.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Trailing city height data");
    ArtInput layers(directory / "built.bin");
    uint32_t n = 0;
    if (!layers.read(tag, 8) || std::string(tag, 8) != "FTGRID01" ||
        !layers.read(reinterpret_cast<char*>(&n), 4) ||
        n != uint32_t(std::count_if(result.places.begin(), result.places.end(),
                                    [](auto& q) { return q.rank >= 11; })))
        throw std::runtime_error("Incompatible district coverage");
    result.density.resize(n);
    for (uint32_t k = 0; k < n; ++k) {
        uint16_t town;
        if (!layers.read(reinterpret_cast<char*>(&town), 2) || town >= count || result.places[town].rank < 11 ||
            result.places[town].field >= 0 ||
            !layers.read(reinterpret_cast<char*>(result.density[k].data()), 225))
            throw std::runtime_error("Bad district coverage");
        result.places[town].field = int(k);
        result.chartOrigins.push_back(builtCell(result.places[town].location));
    }
    if (layers.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Trailing district coverage");
    index = std::move(result);
}
BuildingDensity buildingDensity(int id, V p) {
    Town t;
    t.p = p;
    locate(t, id);
    auto q = massAt(t, 0., 0.);
    return {q.coverage, q.weight, q.height};
}

void loadTerraces(const std::filesystem::path& directory) {
    // loadCoast has copied the nominal gazetteer coordinates. Offsetting
    // the fictional settlement must never move the surveyed hills or sea.
    std::ifstream f(directory / "terraces.bin", std::ios::binary);
    char tag[8];
    uint32_t n = 0;
    constexpr char problem[] = "Invalid settlement terrace table";
    if (!f.read(tag, 8) || std::string(tag, 8) != "FTLAND01" || !f.read(reinterpret_cast<char*>(&n), 4) ||
        n > index.density.size())
        throw std::runtime_error(problem);
    int last = -1;
    for (uint32_t i = 0; i < n; ++i) {
        uint16_t id = 0;
        int8_t u = 0, v = 0;
        if (!f.read(reinterpret_cast<char*>(&id), 2) || !f.read(reinterpret_cast<char*>(&u), 1) ||
            !f.read(reinterpret_cast<char*>(&v), 1) || id >= index.places.size() || int(id) <= last ||
            index.places[id].field < 0 || (!u && !v) || u * u + v * v > 100)
            throw std::runtime_error(problem);
        auto& p = index.places[id];
        p.pos += V{384. * u, 0., 384. * v};
        p.location = geography(p.pos);
        last = id;
    }
    if (f.peek() != std::char_traits<char>::eof())
        throw std::runtime_error(problem);
    index.bins.clear();
    for (int id = 0; id < int(index.places.size()); ++id) {
        V p = index.places[id].pos;
        index.bins[key(bin(p.x), bin(p.z))].push_back(id);
    }
}
const std::vector<TownSite>& townSites() {
    return index.places;
}
double highway(double z) {
    if (std::abs(z) <= 382.)
        return 14.;
    if (z > townOffset && z < townOffset + townPitch)
        return 14. + (trunkX(z < 0 ? 0 : 1) - 14.) * smooth((std::abs(z) - 382.) / 573.);
    int j = std::clamp(cz(z), first, last);
    double delta = z - townOffset - j * townPitch;
    int next = std::clamp(j + (delta < 0 ? -1 : 1), first, last);
    double t = std::clamp((std::abs(delta) - 493.) / (townPitch - 986.), 0., .5);
    double k = double(int(seedFor(18, std::min(j, next)) % 311) - 155);
    return trunkX(j) + (trunkX(next) - trunkX(j)) * smooth(t) + k * square(sin(pi * t));
}
namespace {
struct Slot {
    int i = empty, j = empty;
    bool loaded = false, expanded = false;
    Town t{};
    double compact = 0.;
};
// Neighbours only need one another's original footprint and centre.
// Separate proposal and growth to avoid either recursion or load-order effects.
Slot& seedTown(int i, int j) {
    // A whole 116 KiB neighbourhood in static TLS would be copied
    // into every new thread, including audio, UI and driver workers.
    thread_local auto cache = std::make_unique<std::array<Slot, 256>>();
    auto& q = (*cache)[(i & 15) + 16 * (j & 15)];
    bool loaded = !index.places.empty();
    if (q.i != i || q.j != j || q.loaded != loaded) {
        q = {i, j, loaded, false, propose(i, j)};
        if (!q.t.exists()) {
            unsigned turn = corridor.find(i, j);
            if (turn < 16)
                q.t = roadsideSite(i, j, turn);
        }
        q.compact = std::hypot(q.t.halfX(), q.t.halfZ());
    }
    return q;
}
void extend(Town& t) {
    if (t.field < 0 || !t.exists() || t.intensity < .35 || t.city.samples < 26 || d2(t.p, {}) < square(23100.))
        return;
    Built mid = massAt(t, 0., 0.);
    const bool centre = t.place >= 0;
    if (!centre && (mid.coverage < .055 || mid.weight < .48))
        return;
    double spread = std::min(1., .0042 * t.city.samples + .18 * mid.weight);
    double ambition = (centre ? .69 : .29) + mid.coverage * .98;
    double limit = std::min(maxTownRadius, 468. + (centre ? 1490. : 1120.) * spread * ambition);
    // Keep the ungraded gap for a road connection including two gate throats.
    // If a compact neighbour was already close by, never grow into its plots.
    for (int j = t.j - 2; j <= t.j + 2; ++j)
        for (int i = t.i - 2; i <= t.i + 2; ++i) {
            if (i == t.i && j == t.j)
                continue;
            auto& other = seedTown(i, j);
            if (!other.t.exists() || other.t.roadside)
                continue;
            double d = flat(t.p, other.t.p);
            const double split = centre == (other.t.place >= 0) ? .5 : centre ? .606 : .394;
            limit = std::min({limit, split * (d - 381.), d - other.compact - 381.});
        }
    if (limit <= std::hypot(t.halfX(), t.halfZ()) + 42.)
        return;
    int nx = t.nx, nz = t.nz;
    Random rng{t.seed ^ 0x3784a21u};
    auto grow = [&](bool along) {
        int x = t.nx + int(along), z = t.nz + int(!along);
        if (x > Town::limit || z > Town::limit || std::hypot(x * t.sx, z * t.sz) > limit)
            return false;
        // Avoid extending a level platform across a bay, cliff or steep hillside.
        for (int side : {-1, 1}) {
            double u = along ? side * x * t.sx : 0., v = along ? 0. : side * z * t.sz;
            V p = t.point(u, v);
            double raw = naturalElevation(p.x, p.z);
            auto local = massAt(t, u, v);
            if (inundated(t, u, v) || std::abs(p.y - raw) > 41. ||
                (raw < .5 && (local.coverage < .053 || raw < -7.5)))
                return false;
        }
        t.nx = x;
        t.nz = z;
        int k = along ? x : z;
        auto& lines = along ? t.xLines : t.zLines;
        double step = along ? t.sx : t.sz;
        for (int s : {-1, 1})
            lines[Town::limit + s * k] = int16_t(s * k * step);
        if (k > (along ? nx : nz) + 1)
            for (int s : {-1, 1})
                lines[Town::limit + s * (k - 1)] += int16_t(round(rng.range(-11., 11.)));
        return true;
    };
    for (;;) {
        bool x = t.halfX() < t.halfZ();
        if (!grow(x) && !grow(!x))
            break;
    }
    if (t.nx == nx && t.nz == nz)
        return;
    for (int j = -t.nz; j < t.nz; ++j) {
        double z = (j + .5) * t.sz;
        double v = (j + .5) / t.nz;
        for (int side : {-1, 1}) {
            // Each row reaches the spine. A hollow on one side of a town
            // does not cut off the other bank's roads or private entrances.
            double taper = std::sqrt(std::max(0., 1. - .72 * v * v));
            double reach = (taper + rng.range(-.185, .147)) * t.nx;
            for (int k = 0; k < t.nx; ++k) {
                int i = side < 0 ? -k - 1 : k;
                double x = (i + .5) * t.sx;
                if (k > 0 && std::abs(j + .5) > .6) {
                    auto local = massAt(t, x, z);
                    double occupied = saturate(3.3 * local.coverage);
                    if (k + .5 > reach * (.67 + .56 * occupied) || local.weight < .23)
                        break;
                    if (k >= nx || j < -nz || j >= nz) {
                        V p = t.point(x, z);
                        double raw = naturalElevation(p.x, p.z);
                        if (std::abs(p.y - raw) > 46. || raw < -8. || (raw < .4 && local.coverage < .055))
                            break;
                    }
                }
                t.occupancy[j + Town::limit] |= 1u << (i + Town::limit);
            }
        }
    }
}
} // namespace
void Town::fitAvenue() {
    avenue = {};
    if (place < 0 || nz < 4 || nx < 2 || intensity < .701)
        return;
    int request = intensity > .893 || (highDensity && intensity > .85) ? 4 : intensity > .754 ? 3 : 2;
    // The extra lanes feed successive pairs of side streets. Reserve
    // only closed circuits on actual dry blocks, inside the four gates.
    for (int n = request; n > 1; --n) {
        for (int c = std::min(4, std::min(6, nz - 1) - n + 2); c >= 2; --c) {
            if (nx < n - 1)
                break;
            bool fits = true;
            for (int d = 1; d < n && fits; ++d) {
                for (int j = 1 - c - d; j < c + d - 1; ++j) {
                    if (!occupied(-d, j) || !occupied(d - 1, j)) {
                        fits = false;
                        break;
                    }
                }
            }
            if (fits) {
                avenue.pairs = uint8_t(n);
                avenue.core = uint8_t(c);
                return;
            }
        }
    }
}
Town district(int i, int j) {
    auto& slot = seedTown(i, j);
    if (!slot.expanded) {
        extend(slot.t);
        trimShore(slot.t);
        slot.t.fitAvenue();
        slot.expanded = true;
    }
    return slot.t;
}
std::vector<Town> nearbyTowns(V eye, double range) {
    std::vector<Town> out;
    double span = std::min(range, 40000.);
    const double boundary = span + maxTownRadius + 80.;
    for (int j = cz(eye.z - boundary); j <= cz(eye.z + boundary); ++j)
        for (int i = cx(eye.x - boundary); i <= cx(eye.x + boundary); ++i) {
            auto t = district(i, j);
            if (t.exists() &&
                d2(t.p, eye) < square(span + std::max(970., std::hypot(t.halfX(), t.halfZ()) + 80.)))
                out.push_back(t);
        }
    return out;
}

namespace {
constexpr int cells = 32;
constexpr double step = townPitch / cells;
constexpr double shoulder = 128., localShoulder = 39.;
struct Cut {
    V a, axis;
    double width, inv;
    uint16_t index, route;
    int span = -1;
};
struct Ref {
    uint16_t line, next;
};
struct Page {
    int i = empty, j = empty;
    bool loaded = false;
    V corner;
    std::vector<Town> towns;
    std::shared_ptr<CityPage> city;
    std::vector<Cut> paths;
    uint16_t serial = 0, route = 0;
    std::vector<BridgeSpan> spans;
    std::vector<const Berth*> docks;
    struct Crossing {
        V point, lowDirection, slope;
        uint16_t upper, lower;
        double radius, lowerWidth;
        bool split;
    };
    std::vector<Crossing> junctions;
    std::vector<Ref> refs;
    std::array<uint16_t, cells * cells> heads{};
    int cell(double dx) const { return std::clamp(int(dx / step), 0, cells - 1); }
    int bucket(double x, double z) const { return cell(x - corner.x) + cells * cell(z - corner.z); }
    bool near(V a, V b, double gap) const {
        return std::min(a.x, b.x) < corner.x + townPitch + gap && std::max(a.x, b.x) > corner.x - gap &&
               std::min(a.z, b.z) < corner.z + townPitch + gap && std::max(a.z, b.z) > corner.z - gap;
    }
    void segment(V a, V b, double width, double margin = shoulder) {
        ++serial;
        if (!near(a, b, margin) || d2(a, b) < 1.e-6)
            return;
        auto id = uint16_t(paths.size());
        paths.push_back({a, b - a, width, 1. / d2(a, b), serial, route});
        int i0 = cell(std::min(a.x, b.x) - corner.x - margin),
            i1 = cell(std::max(a.x, b.x) - corner.x + margin);
        int j0 = cell(std::min(a.z, b.z) - corner.z - margin),
            j1 = cell(std::max(a.z, b.z) - corner.z + margin);
        for (int y = j0; y <= j1; ++y)
            for (int x = i0; x <= i1; ++x) {
                auto& head = heads[y * cells + x];
                if (refs.size() >= 65535)
                    throw std::runtime_error("Street cell capacity");
                refs.push_back({id, head});
                head = uint16_t(refs.size());
            }
    }
    // Check only overlapping segment bins. Two long links can pass at
    // entirely different elevations even when both town gates are clear.
    void intersections(size_t first) {
        auto cross = [](V a, V b) { return a.x * b.z - a.z * b.x; };
        for (size_t i = first; i < paths.size(); i++) {
            auto& a = paths[i];
            V mid = a.a + a.axis * .5;
            for (auto k = heads[bucket(mid.x, mid.z)]; k;) {
                auto ref = refs[k - 1];
                k = ref.next;
                if (ref.line <= i)
                    continue;
                auto& b = paths[ref.line];
                if (a.route == b.route || std::abs(a.a.x - b.a.x) > 86. || std::abs(a.a.z - b.a.z) > 86.)
                    continue;
                double den = cross(a.axis, b.axis);
                double angle = std::abs(den) * std::sqrt(a.inv * b.inv);
                if (angle < .346)
                    continue;
                V q = b.a - a.a;
                double t = cross(q, b.axis) / den, u = cross(q, a.axis) / den;
                if (t < 0. || t >= 1. || u < 0. || u >= 1.)
                    continue;
                V x = a.a + a.axis * t, y = b.a + b.axis * u;
                double gap = std::abs(x.y - y.y);
                if (gap < .016)
                    continue;
                auto& upper = x.y > y.y ? a : b;
                auto& lower = x.y > y.y ? b : a;
                V direction = lower.axis * std::sqrt(lower.inv);
                // Leave room for a girder and a road vehicle. If the
                // levels are close, join them on a common graded platform.
                bool split = gap > 4.58 && angle > .46;
                double radius = split ? std::min(60., 24. / angle + 25.) : 97.;
                V slope{(a.axis.y * b.axis.z - b.axis.y * a.axis.z) / den, 0.,
                        (a.axis.x * b.axis.y - b.axis.x * a.axis.y) / den};
                slope *= std::min(1., .09 / std::max(.0001, length(slope)));
                junctions.push_back(
                    {(x + y) * .5, direction, slope, upper.route, lower.route, radius, lower.width, split});
            }
        }
    }
    // Only actual inter-town links may cross a channel. Generate collars
    // with the whole neighbouring chord visible on either side of a page
    // boundary. The 128 m road halo is wider than two adjacent spans.
    void markSpans(size_t first) {
        intersections(first);
        for (size_t i = first; i < paths.size(); ++i) {
            auto& c = paths[i];
            V b = c.a + c.axis;
            V mid = c.a + c.axis * .5;
            if (c.inv > 1. / 81. || !near(c.a, b, 64.))
                continue;
            const Crossing* over = nullptr;
            bool ground = false;
            for (auto& q : junctions) {
                if (d2(q.point, mid) > square(q.radius))
                    continue;
                if (q.split && q.upper == c.route)
                    over = &q;
                if (q.lower == c.route || (!q.split && q.upper == c.route))
                    ground = true;
            }
            if (ground)
                continue;
            double h = naturalElevation(mid.x, mid.z);
            // Retain ordinary fills at the shore and for shallow cuts.
            // Deep, dry ravines can use the same trestle construction.
            double gap = mid.y - h;
            if (!over && (gap < 4.18 || (h > -1.2 && gap < 24.)))
                continue;
            // A road inside an already terraced town remains at grade.
            bool city = false;
            for (auto& t : towns) {
                V q = t.local(mid);
                if (std::abs(q.x) < t.halfX() + 46. && std::abs(q.z) < t.halfZ() + 46.) {
                    city = true;
                    break;
                }
            }
            // Several arcs may share one gate, then fork. Put abutments
            // beyond the entire conflict area, never through a traffic lane.
            for (auto head = heads[bucket(mid.x, mid.z)]; head && !city;) {
                auto ref = refs[head - 1];
                head = ref.next;
                const auto& other = paths[ref.line];
                if (other.route == c.route || (over && other.route == over->lower))
                    continue;
                V q = mid - other.a;
                double u = saturate((q.x * other.axis.x + q.z * other.axis.z) * other.inv);
                double reach = .5 / std::sqrt(c.inv) + c.width + other.width + 2.;
                city = d2(mid, other.a + other.axis * u) < square(reach);
            }
            if (city)
                continue;
            bool start = i == first || paths[i - 1].route != c.route || paths[i - 1].span < 0 ||
                         d2(paths[i - 1].a + paths[i - 1].axis, c.a) > .01;
            BridgeSpan span{c.a, b, c.width, start, true, c.index};
            if (over) {
                span.flyover = true;
                auto low = over->lowDirection;
                V delta = b - over->point;
                span.clearJoint = std::abs(delta.x * low.z - delta.z * low.x) < over->lowerWidth + 9.;
            }
            if (!start) {
                auto& prev = spans.back();
                prev.last = false;
                prev.depth = std::max(4.9, c.a.y - naturalElevation(c.a.x, c.a.z) + 5.5);
                prev.radius = .73 + .911 * smooth((prev.depth - 14.) / 51.);
                auto u = prev.across(), v = span.across();
                double skew = (u.x * v.z - u.z * v.x) / std::max(.5, 1. + u.Dot(v));
                prev.endSkew = skew;
                span.startSkew = -skew;
            }
            c.span = int(spans.size());
            spans.push_back(span);
        }
    }
    struct PlotRef {
        const Residence* plot;
        uint16_t next;
    };
    std::array<uint16_t, cells * cells> estates{};
    std::vector<std::shared_ptr<const Suburb>> edges;
    std::vector<PlotRef> lots;
    void estate(const Town& t) {
        edges.push_back(suburbs(t));
        const auto& s = *edges.back();
        for (auto& r : s.streets)
            for (size_t k = 1; k < r.path.size(); ++k)
                segment(r.path[k - 1], r.path[k], laneWidth, localShoulder);
        for (auto& plot : s.plots) {
            const V pos = plot.lot.base;
            if (!near(pos, pos, 31.))
                continue;
            int x0 = cell(pos.x - corner.x - 31.), x1 = cell(pos.x - corner.x + 31.);
            int z0 = cell(pos.z - corner.z - 31.), z1 = cell(pos.z - corner.z + 31.);
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) {
                    auto& id = estates[z * cells + x];
                    if (lots.size() >= 65535)
                        throw std::runtime_error("Residential cell capacity");
                    lots.push_back({&plot, id});
                    id = uint16_t(lots.size());
                }
        }
    }
};
struct Gate {
    V foot, tip;
};
Gate gate(const Town& t, V goal) {
    V d = t.local(goal);
    bool across = std::abs(d.x) > std::abs(d.z);
    if (trunk(t.i, t.j) && std::abs(d.x) > 1000.)
        across = true;
    V direction = across ? t.u * (d.x < 0 ? -1. : 1.) : t.v * (d.z < 0 ? -1. : 1.);
    V p = t.p + direction * (across ? t.halfX() : t.halfZ());
    return {p, p + direction * 118.};
}
struct Approaches {
    Gate from, to;
    double run = 0.;
    bool usable() const { return run >= 220. && std::abs(from.tip.y - to.tip.y) <= run * .082; }
};
Approaches approaches(const Town& a, const Town& b) {
    Gate from = gate(a, b.p), to = gate(b, a.p);
    Approaches best{from, to, flat(from.tip, to.tip)};
    if (best.usable())
        return best;
    // Reserve a short tangent so the intersection stays level. For nearby
    // settlements recover the rest of the length for climbing the hill.
    for (double extent : {82., 51., 28., 15.}) {
        Gate u{from.foot, mix(from.foot, from.tip, extent / 118.)};
        Gate v{to.foot, mix(to.foot, to.tip, extent / 118.)};
        Approaches plan{u, v, flat(u.tip, v.tip)};
        if (plan.run > best.run)
            best = plan;
        if (plan.run >= 325. && std::abs(u.tip.y - v.tip.y) < .071 * plan.run)
            break;
    }
    return best;
}
// Fit a vertical corridor between level intersection tangents. A pass
// that needs an extreme fill or cuts hundreds of metres of rock cannot
// invalidate a lower path around the ridge.
template <bool cache = true> bool permitted(const Town& a, const Town& b, const Approaches& path) {
    // The sheltered harbour has its own authored blending zone. Do
    // not use global DSM survey limits to sever its existing approaches.
    if (frontier(a.p.x, a.p.z) < 1. || frontier(b.p.x, b.p.z) < 1.)
        return true;
    struct Memo {
        int x = empty, y = empty, u = empty, v = empty;
        bool loaded = false, ok = false;
    };
    thread_local auto tests = std::make_unique<std::array<Memo, 1024>>();
    auto& m = (*tests)[(a.seed + (b.seed >> 10)) & 1023];
    bool loaded = !index.places.empty();
    if (cache && m.loaded == loaded && m.x == a.i && m.y == a.j && m.u == b.i && m.v == b.j)
        return m.ok;
    auto from = path.from.tip, to = path.to.tip;
    auto cheap = [&]() {
        if (!a.roadside && !b.roadside && std::max(a.p.y, b.p.y) < 21. && path.run < 3100.)
            return true;
        int n = std::clamp(int(path.run / 423.), 3, 19);
        double up = path.run * .0825 / n;
        double floor = from.y, ceiling = from.y;
        // A candidate regional road cannot turn an offshore sandbar into a
        // cheap land route. Short river valleys may use the existing spans.
        int water = 0;
        for (int i = 1; i < n; ++i) {
            V p = mix(from, to, double(i) / n);
            double h = naturalElevation(p.x, p.z);
            if (a.roadside || b.roadside) {
                water = h < -3. ? water + 1 : 0;
                if (h < -26. || water * path.run / n > 1450.)
                    return false;
            }
            floor = std::max(floor - up, h - (91. + 93. * smooth((h - 1670.) / 630.)));
            ceiling = std::min(ceiling + up, h + 66.);
            if (floor > ceiling)
                return false;
        }
        return floor - up <= to.y && to.y <= ceiling + up;
    };
    if constexpr (!cache)
        return cheap();
    m = {a.i, a.j, b.i, b.j, loaded, cheap()};
    return m.ok;
}
template <bool cache = true> bool canGrade(const Town& a, const Town& b) {
    if (a.j > b.j || (a.j == b.j && a.i > b.i))
        return canGrade<cache>(b, a);
    auto route = approaches(a, b);
    return route.usable() && permitted<cache>(a, b, route);
}
bool neighbours(const Town& a, const Town& b) {
    if (!b.exists() || (trunk(a.i, a.j) && trunk(b.i, b.j)))
        return false;
    if (a.i * b.i < 0 && std::max(a.j, b.j) >= first && std::min(a.j, b.j) <= last)
        return false;
    const double dd = d2(a.p, b.p);
    if (dd > square(8280.) || dd < square(1020.) || !canGrade(a, b))
        return false;
    // Relative neighbourhood test. Evaluate the same unordered edge in
    // every page, so generating grids in a different order cannot break a link.
    V mid = (a.p + b.p) * .5;
    double r = sqrt(dd) * .89;
    for (int j = cz(mid.z - r); j <= cz(mid.z + r); ++j)
        for (int i = cx(mid.x - r); i <= cx(mid.x + r); ++i) {
            if ((i == a.i && j == a.j) || (i == b.i && j == b.j))
                continue;
            Town c = district(i, j);
            // Keep every established connection. The survey excludes
            // junctions on top of those roads before accepting a site.
            if (c.roadside && !a.roadside && !b.roadside)
                continue;
            // An unusable shortcut must not suppress the next valley route.
            if (!c.exists() || std::max(d2(a.p, c.p), d2(b.p, c.p)) >= dd * .939)
                continue;
            if (canGrade(a, c) && canGrade(b, c))
                return false;
            // Where the intermediate pass is too steep, a detour is possible
            // only outside the other settlement and its curve-fitting margin.
            auto bypass = approaches(a, b);
            V p = bypass.from.tip, d = bypass.to.tip - p;
            d.y = 0.;
            double along = saturate((c.p - p).Dot(d) / d.Dot(d));
            if (d2(p + d * along, c.p) < square(std::hypot(c.halfX(), c.halfZ()) + 398.))
                return false;
        }
    return true;
}
// Pick a curved valley route, then smooth and grade its vertical profile.
// Route fitting only samples raw relief. A route must never depend on itself.
template <class Output> void connect(Output& out, const Town& a, const Town& b) {
    auto path = approaches(a, b);
    if (!path.usable())
        return;
    auto from = path.from, to = path.to;
    V p = from.tip, q = to.tip;
    const double run = path.run;
    V side{(q.z - p.z) / run, 0., (p.x - q.x) / run};
    Random rng{mixBits(a.seed ^ b.seed)};
    const double room = std::min(1., run / 1170.);
    const double sway = room * rng.range(-193., 193.), bend = room * rng.range(-107., 107.);
    const int n = std::clamp(int(round(run / 151.)), 4, 64);
    const double ds = run / n;
    std::array<V, 67> nodes;
    nodes[0] = from.foot;
    nodes[1] = p;
    nodes[n + 1] = q;
    nodes[n + 2] = to.foot;
    double prev = 0.;
    for (int k = 1; k < n; ++k) {
        double t = double(k) / n;
        double guess = (sway + bend * 2. * cos(pi * t)) * square(sin(pi * t));
        double cost = 1.e12, delta = 0.;
        for (int attempt = 0; attempt < 5; ++attempt) {
            double off = guess + double(attempt - 2) * 69. * room * sin(pi * t);
            V s = mix(p, q, t) + side * off;
            double h = naturalElevation(s.x, s.z);
            if (h < -34.)
                continue;
            double w = std::abs(h - s.y) * .37 + std::abs(h - nodes[k].y) * .79 + std::abs(off - guess) * .072 +
                       square(off - prev) * .0025 + std::max(0., 2. - h) * 3.5;
            if (w < cost) {
                cost = w;
                s.y = std::max(3.1, h);
                nodes[k + 1] = s;
                delta = off;
            }
        }
        if (cost > 1.e10)
            return;
        prev = delta;
    }
    for (int pass = 0; pass < 5; ++pass) {
        V last = p;
        for (int k = 2; k <= n; ++k) {
            auto& cur = nodes[k];
            V tmp = cur;
            cur = cur * .5 + (last + nodes[k + 1]) * .25;
            cur.y = std::clamp(cur.y, last.y - ds * .064, last.y + ds * .064);
            double cap = (n + 1 - k) * ds * .082;
            cur.y = std::clamp(cur.y, q.y - cap, q.y + cap);
            last = tmp;
        }
    }
    // Two causal passes enforce endpoint slopes even for an isolated ridge.
    // Gates can feed several independently fitted valleys. Keep the shared
    // tangent level until the branches have physically separated. Reserve
    // enough of the remaining run to reach the other gate at 8.3% grade.
    const double apron = std::min({62., .68 * ds, std::max(0., .49 * (run - std::abs(q.y - p.y) / .083))});
    auto rise = [&](int k) { return (ds - ((k == 2 || k == n + 1) ? apron : 0.)) * .083; };
    for (int k = 2; k <= n; ++k)
        nodes[k].y = std::clamp(nodes[k].y, nodes[k - 1].y - rise(k), nodes[k - 1].y + rise(k));
    for (int k = n; k >= 2; --k)
        nodes[k].y = std::clamp(nodes[k].y, nodes[k + 1].y - rise(k + 1), nodes[k + 1].y + rise(k + 1));
    double width = (a.intensity + b.intensity > .72) ? primaryWidth : countryWidth;
    V last = nodes[0];
    for (int k = 0; k <= n + 1; k++) {
        V A = nodes[k], B = nodes[k + 1];
        V U = k ? (B - nodes[k - 1]) * .5 : B - A;
        V W = k < n + 1 ? (nodes[k + 2] - A) * .5 : B - A;
        if (k <= 1)
            U = p - from.foot;
        if (k >= n)
            W = to.foot - q;
        int count = std::clamp(int(ceil(flat(A, B) / 33.)), 3, 10);
        for (int s = 1; s <= count; ++s) {
            double t = double(s) / count;
            V p1 = (k == 0 || k == n + 1) ? mix(A, B, t)
                                          : mix(A, B, smooth(t)) + (U * (1. - t) - W * t) * (t * (1. - t));
            // Uniform Hermite time is not uniform road distance, especially
            // near the gates. Limit grade by the actual chord. Keep enough
            // vertical travel left to reach B with the same bound.
            double rise = .083 * flat(last, p1), remaining = .083 * flat(p1, B);
            double low = std::max(last.y - rise, B.y - remaining);
            double high = std::min(last.y + rise, B.y + remaining);
            if (k == 1) {
                double d = .083 * std::max(0., flat(p1, p) - apron);
                low = std::max(low, p.y - d);
                high = std::min(high, p.y + d);
            } else if (k == n) {
                double d = .083 * std::max(0., flat(p1, q) - apron);
                low = std::max(low, q.y - d);
                high = std::min(high, q.y + d);
            }
            p1.y = s == count ? B.y : (k == 0 || k == n + 1) ? A.y : std::max(low, std::min(high, p1.y));
            out.segment(last, p1, width);
            last = p1;
        }
    }
}
// Secondary housing follows the measured 800 m built-up cells. This step
// can only inspect completed roads and proposals, never query another Page.
double earthworks(double, double, double, Pavement*, bool, const Page* fixed = nullptr);
struct CourtyardLot {
    int x, z, w, d;
};
// Lay out a single ensemble around an open garden. The longest wing
// stands on the street opposite the open end. Keep pedestrian passages
// between separate buildings, including where roof eaves protrude.
int courtyard(std::array<CourtyardLot, 4>& lots, unsigned roads, uint32_t seed, bool depot, bool dense) {
    int back = int((seed >> 19) & 3u);
    for (int k = 0; k < 4; ++k)
        if (!(roads & (1u << k)))
            back = k;
    bool closed = roads == 15 && dense && (seed & 3u) && !depot;
    int n = 0;
    auto wing = [&](int x, int z, int width, int depth) {
        if (!(back & 1))
            z = -z;
        lots[n++] = back < 2 ? CourtyardLot{z, x, depth, width} : CourtyardLot{x, z, width, depth};
    };
    int north = 35 + int((seed >> 21) & 3u), depth = depot ? 22 : 14 + 2 * int((seed >> 3) & 3u);
    int span = 56 + 4 * int((seed >> 6) & 3u);
    wing(int((seed >> 29) & 3u) - 1, -north + depth / 2, span, depth);
    int start = -north + depth + 8;
    int end = closed ? 11 : 31 + int((seed >> 25) & 7u);
    for (int side : {-1, 1}) {
        auto code = seed >> (side < 0 ? 8 : 13);
        int across = depot ? 24 : 14 + 2 * int(code & 3u);
        int length = end - start - int((code >> 2) & 3u);
        length = std::max(12, length - length % 2);
        int edge = 34 + int((code >> 3) & 3u);
        wing(side * (edge - across / 2), start + length / 2, across, length);
    }
    if (closed)
        wing(int((seed >> 23) & 3u) - 2, 28, 36 + 6 * int((seed >> 16) & 3u), 16);
    return n;
}
// A few hundred metres of taller offices around local centres. Use
// absolute street coordinates, so neighbouring pages share the same
// catchments. The density and height surveys can veto an entire cluster.
double commercialCentre(int column, int row, double odds) {
    constexpr double span = 17.;
    int x = int(floor(column / span)), z = int(floor(row / span));
    int sx = column - x * span < span * .5 ? -1 : 1;
    int sz = row - z * span < span * .5 ? -1 : 1;
    double best = 0.;
    // Centres are inset by four cells, radii never exceed eight.
    for (int i : {x, x + sx})
        for (int j : {z, z + sz}) {
            uint32_t key = mixBits(seedFor(i, j) ^ 0x9275adb5u);
            if ((key >> 24) >= 256. * odds)
                continue;
            double u = column - i * span - 4. - (key & 255u) * (9. / 256.);
            double v = row - j * span - 4. - ((key >> 8) & 255u) * (9. / 256.);
            double r = 4.45 + ((key >> 16) & 255u) * (3.54 / 256.);
            double t = (u * u + v * v) / (r * r);
            if (t < 1.)
                best = std::max(best, 1. - smooth(std::sqrt(t)));
        }
    return best;
}
// Keep every original curb, lot boundary and rooftop charging station.
// A separate address hash leaves the plot and frontage sequences intact.
void highOffice(Quarter& block, int n, double peak, double height, int col, int row) {
    auto& b = block.plots[n];
    if (b.storeys < 5 || std::min(b.width, b.depth) < 18 || peak < 31. || height < 14.)
        return;
    double growth = smooth((height - 13.) / 21.);
    double odds = smooth((peak - 30.) / 18.);
    double pull = commercialCentre(col, row, odds);
    if (pull <= .017)
        return;
    uint32_t code = mixBits(block.address(n) ^ 0x5795b09du);
    if ((code & 65535u) >= 65536. * (.09 + .45 * growth + .62 * pull) || RoofDock::candidate(block.lot({}, n)))
        return;
    // The highest class requires a broad base. Between clusters, leave
    // an occasional group of mid-rise buildings instead of lone needles.
    double reach = pull * (.67 + .42 * growth) + .47 * ((code >> 16) / 65536. - .5) + .17 * growth;
    auto original = b.storeys;
    b.storeys = reach > 1.021 && std::min(b.width, b.depth) >= 22 ? 31 : reach > .675 ? 30 : 29;
    if (b.levels() <= original)
        b.storeys = original;
}
bool allowParks = false;
std::vector<uint64_t> steepParks;
void fillQuarters(Page& a) {
    static_assert(cells == CityPage::columns && step == CityPage::step);
    if (index.density.empty() || d2(a.corner, {}) < square(25200.))
        return;
    constexpr double reach = 8370.;
    V mid = a.corner + V(townPitch * .5, 0., townPitch * .5);
    std::vector<Town> charts;
    for (int j = bin(mid.z - reach); j <= bin(mid.z + reach); ++j)
        for (int i = bin(mid.x - reach); i <= bin(mid.x + reach); ++i) {
            auto it = index.bins.find(key(i, j));
            if (it == index.bins.end())
                continue;
            for (int id : it->second) {
                auto& site = index.places[id];
                if (site.field < 0 || d2(site.pos, mid) > square(7790.))
                    continue;
                Town atlas;
                atlas.p = mid;
                atlas.place = id;
                atlas.city = site.city;
                locate(atlas, id);
                if (atlas.field >= 0)
                    charts.push_back(atlas);
            }
        }
    if (charts.empty())
        return;
    auto result = std::make_shared<CityPage>();
    result->corner = a.corner;
    // Match the closest city chart once per 3 km page.
    double closest = 1.e12;
    for (auto& t : charts) {
        const auto& centre = index.places[t.place];
        if (double d = d2(centre.pos, mid); d < closest) {
            result->place = t.place;
            result->lettering = centre.lettering;
            closest = d;
        }
    }
    // A regional bias overlaid with a shared 3 x 3 block palette. Sample the
    // climate at most once per page, never per visible house or wheel probe.
    const auto place = geography(mid);
    const int code = climateClass(place, true);
    const auto climateBand = [&] {
        if (!code) {
            auto proxy = regionAt(mid.x, mid.z);
            if (proxy.dryness > .418)
                return Quarter::Dry;
            if (proxy.mean > 1730. || std::abs(place.lat) > .796)
                return Quarter::Cold;
            return std::abs(place.lat) < .462 ? Quarter::Humid : Quarter::Temperate;
        }
        if (code >= 4 && code <= 7)
            return Quarter::Dry;
        if (code >= 17 || code == 10 || code == 13 || code == 16)
            return Quarter::Cold;
        if (code <= 3 || ((code == 11 || code == 14) && std::abs(place.lat) < .462))
            return Quarter::Humid;
        return Quarter::Temperate;
    }();
    // Terrain is immutable while a page is laid out. Share corner and
    // midpoint samples between adjoining lots. Probe the finished cuts,
    // before building any yards, without recursively loading another page.
    constexpr int stride = 2 * cells + 1;
    std::array<float, stride * stride> elevations{};
    auto ground = [&](double x, double z, double h) { return earthworks(x, z, h, nullptr, true, &a); };
    auto height = [&](int col, int row) {
        auto& sample = elevations[row * stride + col];
        if (sample == 0.f) {
            double x = a.corner.x + col * step * .5, z = a.corner.z + row * step * .5;
            double h = naturalElevation(x, z);
            sample = h < 1.41 ? -1.f : float(ground(x, z, h));
        }
        return sample;
    };
    auto streets = [&](int bin) {
        int x = (bin % cells) * 2, z = (bin / cells) * 2;
        unsigned mask = 0;
        for (int k = 0; k < 4; ++k) {
            int i = x + (k == 1 ? 2 : 0), j = z + (k == 3 ? 2 : 0), dx = k >= 2, dz = k < 2;
            double l = height(i, j), r = height(i + 2 * dx, j + 2 * dz);
            if (std::min(l, r) < 1.35 || std::abs(l - r) > 13.8)
                continue;
            double c = height(i + dx, j + dz);
            if (c < 1.35 || std::max(std::abs(l - c), std::abs(r - c)) > 7.64)
                continue;
            if (a.heads[bin] || std::abs(l - r) > 5.2 || std::abs(l + r - 2. * c) > 2.3) {
                V mid = a.corner + V((i + dx) * step * .5, 0., (j + dz) * step * .5);
                bool steep = false;
                for (int side : {-1, 1}) {
                    V v = mid + V(side * dx * 24., 0., side * dz * 24.);
                    double h = naturalElevation(v.x, v.z);
                    double m = ground(v.x, v.z, h);
                    if (std::min(h, m) < 1.35 ||
                        std::max(std::abs(m - c), std::abs(m - (side < 0 ? l : r))) > 4.15) {
                        steep = true;
                        break;
                    }
                }
                if (steep)
                    continue;
            }
            mask |= 1u << k;
        }
        return mask;
    };
    // Reconsider skipped cells after neighbouring roads are known. No
    // new road, junction, coastal cut or duplicate survey is required.
    constexpr int slots = cells * cells;
    std::array<uint16_t, slots> vacant;
    int count = 0;
    for (int phase = 0; phase < slots + count; ++phase) {
        bool extra = phase >= slots;
        int bin = extra ? vacant[phase - slots] : phase;
        if (extra) {
            const unsigned edges = result->edges(bin);
            if ((edges != 15 && edges != 7 && edges != 11 && edges != 13 && edges != 14) || a.heads[bin] ||
                a.estates[bin])
                continue;
        }
        V p = result->origin(bin);
        V q = p - mid;
        Built local{};
        int rank = 0;
        double peak = 0.;
        for (auto& site : charts) {
            auto mass = massAt(site, q.x, q.z);
            if (mass.coverage > local.coverage) {
                local = mass;
                rank = index.places[site.place].rank;
                peak = .5 * site.city.peak;
            }
        }
        if (local.weight < .34 || local.coverage < .062)
            continue;
        int row = a.j * cells + bin / cells, col = a.i * cells + bin % cells;
        Quarter block;
        block.cell = uint16_t(bin);
        block.seed = seedFor(col, row);
        Random rng{block.seed};
        double intensity = saturate((local.coverage - .051) * 2.17);
        if (rng.next() > .39 + intensity * .568 && !extra) {
            if (local.coverage >= .146)
                vacant[count++] = uint16_t(bin);
            continue;
        }
        if (extra) {
            // The fourth frontage is a stronger signal than a T junction.
            // Retain breaks in the housing fabric, especially at low density.
            double rate = (result->edges(bin) == 15 ? .51 : .196) + .514 * intensity;
            if (rng.next() > std::min(.907, rate))
                continue;
        }
        bool skip = false;
        for (auto& t : a.towns) {
            V d = t.local(p);
            // A rotated 96 m cell can reach 68 m beyond its centre.
            // Do not assign through traffic where the edge of the terrace
            // (or the mouth of a spur) still changes the camber.
            double margin = std::max(std::abs(d.x) - t.halfX(), std::abs(d.z) - t.halfZ());
            if (margin < (t.field >= 0 ? 153. : pad + 68.))
                block.apron = true;
            if (margin < 79.) {
                skip = true;
                break;
            }
        }
        if (skip || a.estates[bin] || (extra && block.apron))
            continue;
        // Roads run between the blocks. Subdivide the interior independently:
        // strips, deep yards, slab pairs, and four-sided courtyards. Only the
        // storage grid is regular. Streets and lot boundaries are not the same.
        uint32_t districtSeed = seedFor(int(std::floor(col / 3.)), int(std::floor(row / 3.)));
        Random ward{districtSeed};
        double zone = ward.next(), cityScale = ward.range(.58, 1.38);
        double cap = std::clamp(local.height * (.69 + .57 * intensity) * cityScale, 4.8, 58.);
        bool depot = (zone < .19 && cap < 21.) || (cap < 9. && rng.next() < .32);
        bool high = rank >= 12 && intensity > .46 && cap > 13.;
        double border = naturalElevation(p.x, p.z);
        if (border < 1.9 || border > 5330.)
            continue;
        unsigned access = extra ? result->edges(bin) : streets(bin);
        if (!access)
            continue;
        double kind = rng.next();
        int pattern = depot ? 0 : kind < .29 ? 1 : kind < .58 ? 2 : kind < .88 ? 3 : 4;
        bool turn = (ward.next() > .49) != (rng.next() < .17);
        int splitX = int(rng.range(-8., 9.)), splitZ = int(rng.range(-10., 11.));
        std::array<CourtyardLot, 4> layout{};
        int number = 0;
        auto plots = [&](int l, int t, int r, int b, double lo, double hi) {
            int w = std::min(r - l, int(rng.range(lo, hi)));
            int d = std::min(b - t, int(rng.range((hi >= 47. ? 19. : 13.), hi >= 47. ? 36. : 32.)));
            int x = int(std::round(rng.range(l + .5 * w, r - .5 * w)));
            int z = int(std::round(rng.range(t + .5 * d, b - .5 * d)));
            layout[number++] = turn ? CourtyardLot{z, x, d, w} : CourtyardLot{x, z, w, d};
        };
        if (extra) {
            pattern = depot ? 0 : 4;
            number = courtyard(layout, access, mixBits(block.seed ^ 0xa82d5631u), depot, intensity > .57);
        } else if (pattern == 0) {
            plots(-39, -39, 39, splitZ - 4, 44., 75.);
            plots(-39, splitZ + 4, 39, 39, 34., 73.);
        } else if (pattern == 1) {
            for (int i = 0; i < 3; ++i)
                plots(-39, -39 + i * 28, 39, -19 + i * 28, 33., 76.);
        } else if (pattern == 2) {
            plots(-39, -39, 39, splitZ - 4, 39., 75.);
            plots(-39, splitZ + 4, splitX - 4, 39, 18., 41.);
            plots(splitX + 4, splitZ + 4, 39, 39, 17., 37.);
        } else if (pattern == 3) {
            for (int n = 0; n < 4; ++n)
                plots(n % 2 ? splitX + 4 : -39, n >= 2 ? splitZ + 4 : -39, n % 2 ? 39 : splitX - 4,
                      n >= 2 ? 39 : splitZ - 4, 17., 39.);
        } else {
            // Courtyard, with an open end facing one of the lanes.
            plots(-39, -39, 39, -18, 49., 75.);
            plots(-39, -10, -13, 39, 18., 32.);
            plots(13, -10, 39, 39, 18., 32.);
        }
        block.layout = uint8_t(pattern);
        block.climate = uint8_t(climateBand);
        block.finish = uint8_t((districtSeed >> 11) & 7u);
        for (int n = 0; n < number; ++n) {
            if (!extra && n > 0 && rng.next() > .69 + .27 * intensity)
                continue;
            auto [x, z, w, d] = layout[n];
            V pos = p + V(x, 0., z);
            bool clear = true;
            for (auto head = a.heads[bin]; head;) {
                auto r = a.refs[head - 1];
                head = r.next;
                const auto& cut = a.paths[r.line];
                V s = pos - cut.a;
                double t = saturate((s.x * cut.axis.x + s.z * cut.axis.z) * cut.inv);
                if (d2(pos, cut.a + cut.axis * t) <
                    square(.5 * std::hypot(double(w), double(d)) + cut.width + 7.5)) {
                    clear = false;
                    break;
                }
            }
            if (!clear)
                continue;
            double h = naturalElevation(pos.x, pos.z);
            if (h < 1.95 || std::abs(h - border) > 4.12)
                continue;
            double terrain = ground(pos.x, pos.z, h);
            if (terrain < 1.9 || std::abs(terrain - h) > 4.5)
                continue;
            h = terrain;
            // Do not lay a foundation over a mapped channel or cliff.
            for (int k : {-1, 1})
                for (int l : {-1, 1}) {
                    double u = pos.x + .5 * k * w, v = pos.z + .5 * l * d;
                    double edge = naturalElevation(u, v);
                    if (edge < 1.61 || std::abs(edge - h) > 5.82 || std::abs(ground(u, v, edge) - h) > 2.93)
                        clear = false;
                }
            if (!clear)
                continue;
            double rise = pattern == 1 ? rng.range(.72, .946) : rng.range(.51, 1.38);
            if (n == 0 && high && (block.seed % 13u) == 0)
                rise = 2.;
            // A common storey line and a lower cross wing distinguish
            // the court from unrelated towers in neighbouring blocks.
            if (extra)
                rise = n == 0 ? .87 + rise * .21 : n == 3 ? .49 : .57 + rise * .19;
            int stories = std::clamp(int(cap * rise / 3.23), 2, high ? 28 : 12);
            int wall = depot ? 2 : stories <= 3 ? 0 : high && rng.next() < .325 ? 6 : 4;
            if (depot)
                stories = 1 + (rng.next() < .58);
            block.plots[n] = {int16_t(std::round(4. * h)),
                              int8_t(x),
                              int8_t(z),
                              uint8_t(w),
                              uint8_t(d),
                              uint8_t(stories),
                              uint8_t(wall + (rng.next() < .5))};
            if (!extra && wall == 6)
                highOffice(block, n, peak, local.height, col, row);
        }
        if (block.occupied()) {
            if (extra) {
                bool complete = true;
                for (int j = 0; j < number; ++j)
                    complete = complete && block.plots[j].storeys && Forecourt(block, j, access).through;
                if (!complete)
                    continue;
                ++result->infill;
            }
            result->blocks.push_back(block);
            result->index[bin] |= uint16_t(result->blocks.size());
            if (!extra)
                result->connect(bin, access);
        }
    }
    if (result->blocks.empty())
        return;
    if (!allowParks) {
        a.city = result;
        return;
    }
    // Complete vacant interior cells using the shared ground samples.
    // The reservation cannot affect any terrain, road or building profile.
    result->climate = uint8_t(climateBand);
    auto freeBlock = [&](int bin) {
        V p = result->origin(bin);
        for (auto& t : a.towns) {
            auto d = t.local(p);
            if (std::max(std::abs(d.x) - t.halfX(), std::abs(d.z) - t.halfZ()) < 79.)
                return false;
        }
        for (auto k = a.heads[bin]; k;) {
            auto& ref = a.refs[k - 1];
            auto& path = a.paths[ref.line];
            auto d = p - path.a;
            double along = saturate((d.x * path.axis.x + d.z * path.axis.z) * path.inv);
            if (d2(p, path.a + path.axis * along) < square(70. + path.width))
                return false;
            k = ref.next;
        }
        int col = (bin % cells) * 2, row = (bin / cells) * 2;
        double centre = height(col + 1, row + 1);
        if (centre < 1.57 || centre > 3480.)
            return false;
        for (int z = 0; z <= 2; ++z)
            for (int x = 0; x <= 2; ++x) {
                if (x == 1 && z == 1)
                    continue;
                double y = height(col + x, row + z);
                if (y < 1.27 || std::abs(y - centre) > (x == 1 || z == 1 ? 7.5 : 10.5))
                    return false;
            }
        return true;
    };
    for (int bin = 0; bin < slots; ++bin) {
        auto access = result->edges(bin);
        if (result->at(bin) || !(access & (access - 1)) || a.estates[bin])
            continue;
        if (freeBlock(bin)) {
            result->index[bin] |= 0x800u;
            ++result->parks;
        }
    }
    a.city = result;
    if (result->parks && !steepParks.empty()) {
        auto first = courtPageKey(a.corner);
        for (auto it = std::lower_bound(steepParks.begin(), steepParks.end(), first);
             it != steepParks.end() && *it < first + slots; ++it) {
            int i = int(*it - first);
            if (result->park(i)) {
                result->index[i] &= uint16_t(~0x800u);
                --result->parks;
            }
        }
    }
}

// Sparse frontage completions are keyed by the same signed page address
// as the residential grid. All data become immutable at world load.
std::unordered_map<uint64_t, std::vector<uint16_t>> additions;
void completeStreets(Page& out) {
    if (additions.empty())
        return;
    auto it = additions.find(key(out.i, out.j));
    if (it == additions.end())
        return;
    if (!out.city) {
        out.city = std::make_shared<CityPage>();
        out.city->corner = out.corner;
    }
    for (uint16_t row : it->second)
        out.city->connect(row & 1023, row >> 12);
}
// Use the already completed terrain before shaping the ramps. The query
// stops at the street centreline. Query the local page even at the edge
// to avoid recursively preparing neighbouring pages. Keep the ramps
// four metres clear of the centreline used by the navigation graph.
void gradeEntrances(Page& area) {
    if (!area.city)
        return;
    auto gradeBlock = [&](Quarter& block) {
        V centre = area.city->origin(block.cell);
        unsigned mask = area.city->edges(block.cell);
        V midpoint[4], extents[4];
        for (int k = 0; k < 4; ++k) {
            auto& unit = block.plots[k];
            if (!unit.storeys)
                continue;
            Forecourt first(block, k, mask);
            if (!first.through)
                continue;
            unsigned face = 0;
            double best = 1.e9, grade = 0.;
            int shift = 0;
            auto evaluate = [&](const Forecourt& plan) {
                if (!plan.through)
                    return;
                unsigned direction = plan.outward.x < 0.   ? 0
                                     : plan.outward.x > 0. ? 1
                                     : plan.outward.z < 0. ? 2
                                                           : 3;
                V lip = centre + plan.door + plan.outward * (plan.gap - 1.24);
                // A geometrically short gate must not cut across the fill
                // or cutting of an intercity road. Separate the horizontal
                // segment from a padded driveway box on all three axes.
                V door = centre + plan.door;
                V mid = (lip + door) * .5, d = (lip - door) * .5;
                for (auto head = area.heads[block.cell]; head;) {
                    auto ref = area.refs[head - 1];
                    head = ref.next;
                    const Cut& path = area.paths[ref.line];
                    double r = path.width + (plan.cargo ? 6.32 : 4.865);
                    double x = std::abs(d.x) + r, z = std::abs(d.z) + r;
                    V axis = path.axis * .5, delta = mid - (path.a + axis);
                    if (std::abs(delta.x) > x + std::abs(axis.x) || std::abs(delta.z) > z + std::abs(axis.z))
                        continue;
                    if (std::abs(delta.x * axis.z - delta.z * axis.x) <=
                        x * std::abs(axis.z) + z * std::abs(axis.x))
                        return;
                }
                const double halfX = std::abs(d.x), halfZ = std::abs(d.z);
                // Avoid routing the back door of one house straight over
                // the drive of a neighbour at a different level.
                for (int j = 0; j < k; ++j)
                    if (block.plots[j].graded()) {
                        const V other = mid - centre - midpoint[j];
                        if (std::abs(other.x) < halfX + extents[j].x + 5.5 &&
                            std::abs(other.z) < halfZ + extents[j].z + 5.5)
                            return;
                    }
                auto at = [&](V point) {
                    return earthworks(point.x, point.z, naturalElevation(point.x, point.z), nullptr, true,
                                      &area);
                };
                // The surveyed ordinate must match the rendered triangles.
                bool half = direction < 2 ? unit.z % 2 != 0 : unit.x % 2 != 0;
                double end = half ? .5 * (at(lip - plan.side) + at(lip + plan.side)) : at(lip);
                double run = std::max(1., plan.gap - 2.52);
                double difference = end - plan.elevation;
                double cost = std::abs(difference) / run + .00115 * plan.gap;
                if (plan.cargo)
                    cost += .0021 * std::max(.0, 16. - plan.gap);
                if (area.heads[block.cell] || !area.towns.empty() || cost > .092) {
                    // There can be a retaining wall at the kerb itself.
                    // Check both triangles at the lane boundary, also by
                    // a town terrace even where there is no arterial.
                    auto along = [&](double t) {
                        V point = lip + plan.outward * t;
                        return half ? .5 * (at(point - plan.side) + at(point + plan.side)) : at(point);
                    };
                    double toe = along(2.), edge = along(4.);
                    if (std::max(std::abs(toe - end), std::abs(edge - toe)) > (plan.cargo ? .342 : .525))
                        return;
                }
                if (cost < best && end > 1.35) {
                    best = cost;
                    face = direction;
                    // Small cut or fill to seat the entrance closer to the
                    // kerb on hillside lots. Keep the quarter-metre datum
                    // used by the renderer, landing and contact tests.
                    double target = plan.cargo ? .123 : .146;
                    double excess = difference - std::clamp(difference, -run * target, run * target);
                    shift = std::max(8 - int(unit.altitude), std::clamp(int(std::round(4. * excess)), -5, 5));
                    grade = (difference - .25 * shift) / run;
                    midpoint[k] = mid - centre;
                    extents[k] = {halfX, 0., halfZ};
                }
            };
            evaluate(first);
            if (best > .133) {
                auto skip = best == 1.e9 ? 4u : face;
                for (unsigned dir = 0; dir < 4; ++dir)
                    if ((mask & (1u << dir)) && dir != skip)
                        evaluate(Forecourt(block, k, 1u << dir));
            }
            if (best == 1.e9 || std::abs(grade) > (first.cargo ? .168 : .271)) {
                // An intersecting lane can still be on the same level as
                // the house. Keep such drives without grading the crossing.
                // If a retaining wall intervenes, end at a short landing.
                int n = int(std::ceil((first.gap + 2.76) / 1.84));
                double step = (first.gap + 2.76) / n, last = first.elevation;
                for (int j = 1; j <= n; ++j) {
                    V v = centre + first.door + first.outward * (j * step);
                    double h = earthworks(v.x, v.z, naturalElevation(v.x, v.z), nullptr, true, &area);
                    if (std::abs(h - last) > (first.cargo ? .178 : .267) * step) {
                        unit.ramp = Quarter::Plot::terrace;
                        break;
                    }
                    last = h;
                }
                continue;
            }
            unit.altitude += int16_t(shift);
            unit.ramp = uint8_t(128 + std::round(grade * 250.));
            block.gates |= uint8_t(face << (2 * k));
        }
    };
    auto& page = *area.city;
    constexpr int neighbour[] = {-1, 1, -cells, cells};
    for (auto& block : page.blocks) {
        if (!block.courts) {
            gradeBlock(block);
            continue;
        }
        Quarter original = block;
        gradeBlock(block);
        // On a hillside an alternative doorway may only admit a landing.
        // Restore both halves of the street. Previously graded neighbours
        // retain their checked entrances, even with this extra connection.
        for (const auto& unit : block.plots) {
            if (!unit.storeys || unit.graded())
                continue;
            int i = block.cell;
            for (unsigned side = 0; side < 4; ++side)
                if (block.courts & (1u << side)) {
                    int j = i + neighbour[side];
                    auto& next = page.blocks[(page.index[j] & 2047u) - 1];
                    next.courts &= ~(1u << (side ^ 1u));
                }
            page.connect(i, block.courts);
            block = original;
            block.courts = 0;
            gradeBlock(block);
            break;
        }
    }
}
// The survey stores only unfit links (six bytes each). Preserve the old
// layout when rebuilding the underlying road/port surveys or using old data.
bool allowCourts = false;
std::vector<uint64_t> steepLinks;
void reopenLinks(CityPage& page) {
    if (steepLinks.empty() || page.blocks.empty())
        return;
    uint64_t address = courtPageKey(page.corner);
    for (auto it = std::lower_bound(steepLinks.begin(), steepLinks.end(), address);
         it != steepLinks.end() && *it < address + 2048u; ++it) {
        int segment = int(*it - address);
        bool vertical = !(segment & 1);
        int index = segment / 2, next = index + (vertical ? 1 : cells);
        auto l = page.index[index] & 2047u, r = page.index[next] & 2047u;
        if (!l || !r)
            continue;
        unsigned bit = vertical ? 2u : 8u;
        auto& block = page.blocks[l - 1];
        if (!(block.courts & bit))
            continue;
        block.courts &= ~bit;
        page.blocks[r - 1].courts &= ~(bit >> 1);
        page.connect(index, bit);
    }
}
// Merge adjoining residential/industrial lots without removing an entrance.
// A candidate road is one side of a complete loop. Lock the three remaining
// sides so every deletion has a permanent 288 m bypass. Do this on the
// unshared page before driveway grading, never during a draw or route search.
void openCourts(Page& a) {
    if (!a.city || a.city->blocks.empty())
        return;
    auto& page = *a.city;
    std::array<uint8_t, cells * cells> reserved{};
    for (auto& b : page.blocks) {
        int i = b.cell;
        if (!i || i < cells || i >= cells * (cells - 1) || i % cells == 0 || i % cells == cells - 1 ||
            a.heads[i] || a.estates[i] || page.edges(i) != 15u || page.added(i)) {
            reserved[i] = 15;
            continue;
        }
        if (!a.docks.empty()) {
            auto p = page.origin(i);
            for (auto* berth : a.docks)
                if (berth->nearby(p.x, p.z, 124.))
                    reserved[i] = 15;
        }
    }
    // Orient each entrance to an unobstructed edge. A walk to a different
    // street is acceptable only if there is still room for the full drive.
    auto served = [](const Quarter& block, unsigned mask) {
        for (int k = 0; k < 4; ++k)
            if (block.plots[k].storeys) {
                Forecourt door(block, k, mask);
                if (!door.through || door.gap > (door.cargo ? 38. : 32.))
                    return false;
            }
        return true;
    };
    // Keep frontage completion links intact even if both adjoining
    // blocks have usable entrances facing away from the link.
    if (auto extra = additions.find(key(a.i, a.j)); extra != additions.end())
        for (auto token : extra->second)
            reserved[token & 1023] |= uint8_t(token >> 12);
    for (auto& b : page.blocks) {
        int i = b.cell;
        if (reserved[i] == 15)
            continue;
        unsigned h = mixBits(b.seed ^ 0x17ab0523u);
        int first = ((b.finish >> 1) ^ (h % 13u == 0u)) & 1u;
        for (int turn : {first, 1 - first}) {
            int axis = turn * 2;
            int j = i + (turn ? cells : 1);
            unsigned bit = 2u << axis, opposite = bit >> 1;
            if ((reserved[i] & bit) || (reserved[j] & opposite))
                continue;
            auto k = page.index[j] & 2047u;
            if (!k)
                continue;
            auto& next = page.blocks[k - 1];
            // One of the two cells must still have its original four edges.
            // Both must retain at least two sides for later access.
            auto sides = page.edges(i), other = page.edges(j);
            if ((sides != 15 && other != 15) || !(sides & bit) || !(other & opposite))
                continue;
            if (b.courts && (b.courts & (b.courts - 1)))
                continue;
            if (next.courts && (next.courts & (next.courts - 1)))
                continue;
            // Avoid a four-way pedestrian junction surrounded by roadwork.
            int along = turn ? 1 : cells;
            auto connected = [&](int cell) { return (page.edges(cell) & bit) != 0; };
            if (!connected(i - along) && !connected(i + along))
                continue;
            if (((h >> (turn ? 14 : 21)) & 15u) < (turn == first ? 2u : 6u))
                continue;
            if (!served(b, sides ^ bit) || !served(next, other ^ opposite))
                continue;
            b.courts |= bit;
            next.courts |= opposite;
            page.index[i] &= uint16_t(~(bit << 12));
            page.index[j] &= uint16_t(~(opposite << 12));
            int lock = sides != 15 ? j : other != 15 ? i : (h & 1u) ? j : i;
            reserved[lock] = 15;
        }
    }
}
// Choose a spare corner only after access grades, parking and bridge
// clearances are final. A camera heading never enters these decisions.
void makeSquare(Page& area, const Quarter& b) {
    if (!b.verge || b.apron || !b.layout || b.courts)
        return;
    auto& city = *area.city;
    uint32_t key = (b.seed ^ (b.seed >> 13)) * 0x2fe41c37u;
    if ((key >> 20) % 10 > 5)
        return;
    V origin = city.origin(b.cell);
    const unsigned roads = city.edges(b.cell);
    // Look at most once on either side of a corner. Try four corners
    // then the middle of an open street frontage.
    for (int j = 0; j < 8; ++j) {
        int side = (int(key & 3u) + j) % 4;
        if (!(roads & (1u << side)))
            continue;
        int bay = (j < 4 ? 0 : 1);
        if ((key >> (7 + side)) & 1u)
            bay = 3 - bay;
        V q = Pocket::offset(side, bay);
        bool clear = true;
        for (auto& plot : b.plots) {
            if (!plot.storeys)
                continue;
            double distance =
                std::max(std::abs(q.x - plot.x) - plot.width * .5, std::abs(q.z - plot.z) - plot.depth * .5);
            if (distance < 14.05) {
                clear = false;
                break;
            }
        }
        if (!clear)
            continue;
        Verge verge(b, origin, side);
        auto opening = 1u << Pocket::slots[bay];
        if ((verge.fences | verge.trees | verge.lamps | verge.stalls) & opening)
            continue;
        for (int k = 0; k < 4; ++k) {
            if (!b.plots[k].storeys)
                continue;
            Forecourt access(b, k, roads);
            if (access.sealed(q, 12.21) || access.sealed(q + verge.outward * 14., 3.36)) {
                clear = false;
                break;
            }
        }
        if (!clear)
            continue;
        V p = origin + q;
        auto ground = [&](V v) {
            return earthworks(v.x, v.z, naturalElevation(v.x, v.z), nullptr, true, &area);
        };
        double level = ground(p);
        if (level < 1.79 || level > 6200.)
            continue;
        for (auto dir : {V(-9., 0., -9.), V(9., 0., -9.), V(-9., 0., 9.), V(9., 0., 9.), verge.outward * 15.}) {
            if (std::abs(ground(p + dir) - level) > .676) {
                clear = false;
                break;
            }
        }
        if (!clear)
            continue;
        unsigned choice = (key >> 12) % 12;
        auto type = choice < 5 ? Pocket::Grove : choice < 9 ? Pocket::Play : Pocket::Court;
        city.squares.push_back(Pocket::pack(b.cell, side, bay, type, level));
        city.index[b.cell] |= 0x800u;
        return;
    }
}
void footings(Page&);
void prepare(Page& out, int ix, int iz) {
    out.i = ix;
    out.j = iz;
    out.loaded = !index.places.empty();
    out.corner = V((ix - .5) * townPitch, 0., (iz - .5) * townPitch + townOffset);
    for (int j = iz - 1; j <= iz + 1; ++j)
        for (int i = ix - 1; i <= ix + 1; ++i) {
            auto a = district(i, j);
            if (a.exists() && out.near(a.p, a.p,
                                       std::max(1150., std::hypot(a.halfX(), a.halfZ()) +
                                                           (residential(a) ? 1070. : pad + 20.))))
                out.towns.push_back(a);
            if (residential(a) && out.near(a.p, a.p, std::hypot(a.halfX(), a.halfZ()) + fringeWidth + 47.))
                out.estate(a);
        }
    size_t first = out.paths.size();
    for (int j = iz - 3; j <= iz + 3; ++j)
        for (int i = ix - 3; i <= ix + 3; ++i) {
            auto a = district(i, j);
            if (!a.exists())
                continue;
            for (int dz = 0; dz <= 2; ++dz)
                for (int dx = dz ? -2 : 1; dx <= 2; ++dx) {
                    auto b = district(i + dx, j + dz);
                    if (b.exists() && out.near(a.p, b.p, maxTownRadius + shoulder + 220.) && neighbours(a, b)) {
                        ++out.route;
                        out.serial = 0;
                        connect(out, a, b);
                    }
                }
        }
    out.markSpans(first);
    fillQuarters(out);
    footings(out);
    completeStreets(out);
    // The offline pass excluded plots and through roads. Register the
    // selected lots only after page layout, never during its construction.
    for (auto& b : berths())
        if (out.near(b.edge, b.end, 195.))
            out.docks.push_back(&b);
    if (allowCourts)
        openCourts(out);
    gradeEntrances(out);
    if (out.city) {
        reopenLinks(*out.city);
        // The port survey runs before the approach lanes are attached.
        // Keep its working area clear, including narrow causeways.
        if (out.city->parks && !out.docks.empty())
            for (int i = 0; i < cells * cells; ++i)
                if (out.city->park(i)) {
                    V p = out.city->origin(i);
                    for (auto b : out.docks) {
                        auto lane = b->approach(p.x, p.z);
                        if (b->nearby(p.x, p.z, 193.) || lane.x * lane.x + lane.z * lane.z < square(92.)) {
                            out.city->index[i] &= uint16_t(~0x800u);
                            --out.city->parks;
                            break;
                        }
                    }
                }
        // Keep the approach to a bridge, dock or regional arterial
        // unobstructed. The last flag fits in the cell address word.
        for (auto& block : out.city->blocks) {
            int i = block.cell;
            if (out.heads[i] || out.estates[i] || !out.city->edges(i))
                continue;
            bool clear = true;
            for (auto& plot : block.plots)
                if (plot.storeys && !plot.graded())
                    clear = false;
            for (auto b : out.docks) {
                auto p = out.city->origin(i);
                auto lane = b->approach(p.x, p.z);
                if (b->nearby(p.x, p.z, 193.) || lane.x * lane.x + lane.z * lane.z < square(84.))
                    clear = false;
            }
            block.verge = clear;
            if (clear && !out.city->added(i))
                makeSquare(out, block);
        }
    }
}
// Fixed-size shared working set. The terrain workers are short lived; they
// hold a small hot set of immutable pages without locking the sampling loop.
const Page& page(double x, double z) {
    int i = cx(x), j = cz(z);
    using Ptr = std::shared_ptr<Page>;
    thread_local std::array<Ptr, 16> hot;
    static std::array<Ptr, 16 * 16> shared;
    static std::mutex guard;
    auto matches = [=](const Ptr& p) {
        return p && p->i == i && p->j == j && p->loaded == !index.places.empty();
    };
    auto& item = hot[(i & 3) + 4 * (j & 3)];
    if (matches(item))
        return *item;
    auto& wide = shared[(i & 15) + 16 * (j & 15)];
    {
        std::lock_guard<std::mutex> hold(guard);
        if (matches(wide)) {
            item = wide;
            return *item;
        }
    }
    auto fresh = std::make_shared<Page>();
    prepare(*fresh, i, j);
    std::lock_guard<std::mutex> hold(guard);
    if (!matches(wide))
        wide = std::move(fresh);
    item = wide;
    return *item;
}
constexpr double missed = 1.e7;
struct Sample {
    double d = missed, h = 0., dx = 0., dz = 0., width = 0., cross = 80., urban = 0., foundation = 0.;
    bool built = false;
    float stripe = 1.f;
    double yard = 0., platform = 0., opening = 0.;
    bool parapet = false;
    const Berth* pier = nullptr;
    V lane{};
    void wharf(const Berth& b, V p) {
        V d = b.approach(p.x, p.z);
        double sq = d.x * d.x + d.z * d.z;
        if (sq > 256. && !b.nearby(p.x, p.z))
            return;
        pier = &b;
        lane = d;
        if (sq < 256.) {
            float span = float(std::sqrt(sq));
            if (!service.width || span - 3.61f < std::hypot(service.dx, service.dz) - service.width) {
                float crossing = float(std::min(d2(b.end, p), d2(b.start, p)));
                service = {float(d.x), float(d.z), 3.61f, std::sqrt(crossing)};
            }
        }
        V q = b.local(p);
        built |= std::abs(q.x) < 114. && q.z >= -1. && q.z < 82.;
    }
    bool offer(double x, double z, double elevation, double half) {
        double distance = std::sqrt(x * x + z * z);
        if (distance - half < d - width) {
            if (d < 64. && std::abs(x * dz - z * dx) > .49 * d * distance)
                cross = std::min(cross, d - width);
            d = distance;
            h = elevation;
            dx = x;
            dz = z;
            width = half;
            return true;
        } else if (distance < 64. && std::abs(x * dz - z * dx) > .49 * d * distance)
            cross = std::min(cross, distance - half);
        return false;
    }
    Pavement service{};
    Pavement pavement() const {
        // The urban falloff is a terrain blend, not a street exclusion.
        // A service lane can cross it on the way to the main street.
        if (service.width > 0.f && !parapet && (d > width + 2.35 || (d > width && service.paved())))
            return service;
        if (d > 64.)
            return {};
        return {float(dx), float(dz), float(width), float(cross), stripe};
    }
};
double terrace(const Town& t, V p) {
    return std::max(std::abs(p.x) - t.halfX(), std::abs(p.z) - t.halfZ());
}
Sample inspect(double x, double z, double level = 1.e6, Sample* upper = nullptr, const Page* fixed = nullptr) {
    Sample s;
    if (z >= northEnd && z <= southEnd && std::abs(x) < 959.) {
        double u = x - highway(z);
        if (std::abs(u) < 189.)
            s.offer(u, 0., trunkHeight(z), 5.43);
    }
    if (std::abs(x) < 430. && std::abs(z) < 326.) {
        if (homeBerth().nearby(x, z))
            s.wharf(homeBerth(), {x, 0., z});
        return s;
    }
    const auto& a = fixed ? *fixed : page(x, z);
    V p{x, 0., z};
    for (auto& t : a.towns) {
        V q = t.local(p);
        double edge = terrace(t, q);
        if (edge > pad)
            continue;
        const int i = std::clamp(t.xBlock(q.x), -t.nx, t.nx - 1),
                  j = std::clamp(t.zBlock(q.z), -t.nz, t.nz - 1);
        bool filled = t.occupied(i, j);
        double reach = pad;
        if (t.field >= 0) {
            // Do not flatten an entire rectangular pad over curved inlets.
            // At an unoccupied point only a nearby plot can affect the grade.
            reach = 68.;
            if (edge > 83.)
                continue;
            if (!filled) {
                // Measure to the nearest occupied footprint, including the
                // rounded corners of the terrace. The rectangular distance
                // left diagonal creases across peripheral streets.
                double gap2 = 84. * 84.;
                for (int row = std::max(j - 2, -t.nz); row <= std::min(j + 2, t.nz - 1); ++row) {
                    double dz = std::max({0., t.zStreet(row) - q.z, q.z - t.zStreet(row + 1)});
                    if (dz * dz >= gap2)
                        continue;
                    for (int col = std::max(i - 2, -t.nx); col <= std::min(i + 2, t.nx - 1); ++col) {
                        if (!t.occupied(col, row))
                            continue;
                        double dx = std::max({0., t.xStreet(col) - q.x, q.x - t.xStreet(col + 1)});
                        gap2 = std::min(gap2, dx * dx + dz * dz);
                    }
                }
                edge = std::max(edge, std::sqrt(gap2));
            }
        }
        double factor = 1. - smooth((edge - 14.) / (reach - 14.));
        if (factor > s.urban) {
            s.urban = factor;
            s.foundation = t.p.y;
        }
        if (edge > 83.)
            continue;
        s.built |= filled && edge < 7.;
        double along = missed, across = missed;
        for (int k = 0; k <= 1; ++k) {
            if (filled || t.occupied(i + 2 * k - 1, j)) {
                double dx = q.x - t.xStreet(i + k);
                double dz = q.z - std::clamp(q.z, t.zStreet(j), t.zStreet(j + 1));
                V v = t.u * dx + t.v * dz;
                s.offer(v.x, v.z, t.p.y, i + k == 0 ? t.mainWidth(j) : 3.58);
                along = std::min(along, std::abs(dx));
            }
            if (filled || t.occupied(i, j + 2 * k - 1)) {
                double dx = q.x - std::clamp(q.x, t.xStreet(i), t.xStreet(i + 1));
                double dz = q.z - t.zStreet(j + k);
                V v = t.u * dx + t.v * dz;
                s.offer(v.x, v.z, t.p.y, j + k == 0 ? 4.84 : 3.51);
                across = std::min(across, std::abs(dz));
            }
        }
        // A re-entrant corner may have only a diagonal neighbour. The rounded
        // road endpoint still occupies its share of the junction in this cell.
        if (!filled) {
            int a = q.x > .5 * (t.xStreet(i) + t.xStreet(i + 1)),
                b = q.z > .5 * (t.zStreet(j) + t.zStreet(j + 1));
            if (t.occupied(i + 2 * a - 1, j + 2 * b - 1)) {
                V v = t.u * (q.x - t.xStreet(i + a)) + t.v * (q.z - t.zStreet(j + b));
                s.offer(v.x, v.z, t.p.y, 3.58);
            }
        }
        s.cross = std::min(s.cross, std::max(along, across) - 4.);
    }
    int bin = a.bucket(x, z);
    if (a.city && a.city->edges(bin)) {
        V local = p - a.city->origin(bin);
        s.service = Quarter::road(local, a.city->edges(bin));
        if (auto block = a.city->at(bin)) {
            double y = 0.;
            double amount = block->yard(local, y, s.built);
            if (a.city->garden(bin))
                Pocket(*a.city, *block).grade(p, amount, y, s.built);
            if (block->courts &&
                (Greenway::touches(*block, local, false, 1.) || Greenway::touches(*block, local, true, 1.)))
                s.built = true;
            if (amount > s.yard) {
                s.yard = amount;
                s.platform = y;
            }
        } else if (a.city->park(bin))
            s.built = true;
    }
    for (auto k = a.estates[bin]; k;) {
        auto& ref = a.lots[k - 1];
        k = ref.next;
        const auto& plot = *ref.plot;
        auto& lot = plot.lot;
        V q = p - lot.base;
        double edge =
            std::max(std::abs(q.Dot(plot.u)) - .5 * lot.size.x, std::abs(q.Dot(plot.v)) - .5 * lot.size.z);
        if (edge < 5.)
            s.built = true;
        double weight = 1. - smooth((edge - 1.9) / 6.);
        if (weight > s.yard) {
            s.yard = weight;
            s.platform = lot.base.y;
        }
    }
    // At a crossing, sample the two routes separately. A wheel on the
    // lower lane must not pick up the upper road at the nearest segment.
    const Page::Crossing* crossing = nullptr;
    for (auto& q : a.junctions) {
        if (d2(q.point, p) <= square(upper && q.split ? 242. : q.radius) &&
            (!crossing || d2(q.point, p) < d2(crossing->point, p)))
            crossing = &q;
    }
    Sample top;
    uint16_t head = a.heads[bin];
    for (; head;) {
        auto ref = a.refs[head - 1];
        head = ref.next;
        const auto& lane = a.paths[ref.line];
        double t = saturate(((x - lane.a.x) * lane.axis.x + (z - lane.a.z) * lane.axis.z) * lane.inv);
        V near = lane.a + lane.axis * t;
        double dx = x - near.x, dz = z - near.z;
        // A widening service street must stop short of the rail even on
        // the short level abutment where the road meets the ground.
        if (lane.span >= 0 && dx * dx + dz * dz < square(lane.width + BridgeSpan::lip + 1.36))
            s.parapet = true;
        if (level < 1.e5 && crossing && crossing->split && lane.route == crossing->upper) {
            if (top.offer(dx, dz, near.y, lane.width))
                top.opening = lane.span < 0 ? 0. : a.spans[lane.span].opening(t);
            continue;
        }
        if (dx * dx + dz * dz < square(std::min(shoulder, s.d + 2.)) && s.offer(dx, dz, near.y, lane.width)) {
            s.opening = lane.span < 0 ? 0. : a.spans[lane.span].opening(t);
            // A whole number of stripes per fitted chord. A triangular
            // wave survives linear interpolation across the terrain tiles,
            // including the shared knot when the direction changes.
            if (s.width == countryWidth && s.d < 2.5) {
                float q = float(t * (lane.inv < 1. / (27.5 * 27.5)   ? 3
                                     : lane.inv < 1. / (16.5 * 16.5) ? 2
                                                                     : 1));
                s.stripe = std::abs(q - int(q) - .5f) * 2.f;
            }
        }
    }
    if (crossing) {
        if (!crossing->split) {
            double blend = 1. - smooth((flat(p, crossing->point) - 12.) / (crossing->radius - 12.));
            s.h += blend * (crossing->point.y + (p - crossing->point).Dot(crossing->slope) - s.h);
        } else if (upper) {
            *upper = top;
        } else if (top.d < top.width + 22.) {
            if (top.opening < .999 || (level >= top.h - .64 && top.d <= top.width + BridgeSpan::lip)) {
                s.offer(top.dx, top.dz, top.h, top.width);
                if (s.d >= top.d - 1.e-6 || level >= top.h - .64) {
                    s.dx = top.dx;
                    s.dz = top.dz;
                    s.h = top.h;
                    s.width = top.width;
                    s.d = top.d;
                    s.opening = top.opening;
                }
            }
        }
    }
    if (!fixed && !a.docks.empty())
        for (auto b : a.docks)
            s.wharf(*b, p);
    return s;
}
// Where two roads cut the same slope, intersect their excavations and
// unite their fills. A nearest-centreline decision would leave a vertical
// cliff on the angular bisector. Only the two active corridors need work.
double earthworks(double x, double z, double natural, Pavement* paint, bool bed, const Page* fixed) {
    Sample top;
    auto s = inspect(x, z, bed ? -1.e6 : 1.e6, bed ? &top : nullptr, fixed);
    double base = natural + s.urban * (s.foundation - natural);
    bool together = top.d < shoulder;
    bool upper = together && top.opening < .3 && top.d - top.width < s.d - s.width;
    if (paint) {
        *paint = upper ? top.pavement() : bed && s.opening > .3 ? s.service : s.pavement();
        if (upper && top.d > top.width + 2.35 && s.service.width > 0.f && !s.parapet)
            *paint = s.service;
    }
    auto margin = [](const Sample& line) { return std::max(.0, line.d - line.width - 1.44); };
    auto bank = [&](const Sample& line, double h) {
        double d = margin(line);
        if (d < .01)
            return h;
        double k = std::clamp(15. + std::abs(base - h) * 1.18, 19.,
                              line.width == laneWidth ? 31. : shoulder - line.width - 1.5);
        if (d >= k)
            return base;
        double cut = h + std::clamp(base - h, -d * .61, d * .78) * smooth(d / 12.);
        return cut + (base - cut) * smooth(d / k);
    };
    auto bedOf = [&](const Sample& line) {
        if (line.d >= shoulder || (bed && line.opening >= 1.))
            return base;
        double h = bank(line, line.h);
        return bed ? h + (base - h) * line.opening : h;
    };
    double result = bedOf(s);
    if (together) {
        double a = result, b = bank(top, top.h);
        if (top.opening > 0.) {
            // Under a bridge the upper road constrains clearance but never
            // fills the gorge. Continue the upper cutting past both abutments.
            double cut = std::min(base, bank(top, top.h - 2.76));
            b += (cut - b) * top.opening;
        }
        result = std::min({base, a, b}) + std::max({base, a, b}) - base;
        // Preserve the designated grade at both hard shoulders even where
        // the opposite cutting extends beneath a paved embankment.
        double near = std::clamp(7. + .66 * std::abs(top.h - s.h), 9., 38.);
        double keepHigh = (1. - top.opening) * (1. - smooth(margin(top) / near));
        double keepLow = 1. - smooth(margin(s) / near);
        double f = keepHigh * (1. - keepLow), g = keepLow * (1. - keepHigh);
        double rest = (1. - keepLow) * (1. - keepHigh);
        result = (f + g + rest > 1.e-8) ? (b * f + a * g + result * rest) / (f + g + rest) : a;
        if (top.opening > 0. && margin(s) > 1. && margin(top) < 8.) {
            double limit = top.h - 2.76 + std::max(.0, margin(top) - 2.5) * .82;
            result += std::min(.0, limit - result) * top.opening * (1. - smooth((margin(top) - 2.5) / 5.5));
        }
    }
    // At an at-grade junction the local street needs its own approach,
    // not the steep slope of the arterial's earth embankment. Limit only
    // the narrow paved strip and taper into the untouched verges.
    if (!together && !s.parapet && s.opening == 0. && s.service.width == 2.85f && s.d < 92.) {
        double d = margin(s);
        double offset = std::max(std::abs(s.service.dx), std::abs(s.service.dz));
        // Residential cuts are indexed with a much smaller margin than
        // an arterial. End the falloff on this side of its query radius,
        // including the lane width and the 1.44 m hard shoulder.
        const double end = s.width == laneWidth ? localShoulder - laneWidth - 1.5 : 83.;
        double amount = (1. - smooth((offset - 3.34) / 4.16)) * smooth((end - d) / 24.);
        // A cliff or a separate hillside road is not a junction. Amplifying
        // a distant cutting would introduce a step when the lane ends.
        amount *= 1. - smooth((std::abs(base - s.h) - 4.75) / 3.75);
        double ramp = .092 * (d < 5. ? d * d * .1 : d - 2.5);
        double h = s.h + std::clamp(base - s.h, -ramp, ramp);
        result += (h - result) * amount;
    }
    if (s.yard > 0.) {
        double edge = upper ? top.d - top.width : s.d - s.width;
        double amount = s.yard * smooth((edge - .71) / 2.41);
        result += (s.platform - result) * amount;
    }
    return s.pier ? s.pier->bed(x, z, result, s.lane) : result;
}
void footings(Page& a) {
    for (auto& span : a.spans) {
        if (!span.pier())
            continue;
        for (int side : {-1, 1}) {
            auto p = span.pile(side);
            double h = earthworks(p.x, p.z, naturalElevation(p.x, p.z), nullptr, true, &a);
            span.depth = std::max(span.depth, p.y - h + 3.8);
        }
        span.radius = .73 + .911 * smooth((span.depth - 14.) / 51.);
    }
}

} // namespace
// Broad phase uses the existing 96 m road index. Only a moving root that
// overlaps a pile asks for per-part tests, never the full visual mesh.

namespace {
// Both surveys store sorted 48-bit addresses. The high words identify
// the page. The low word holds a cell or a directed street edge.
bool loadExceptions(const std::filesystem::path& path, const char* tag, std::vector<uint64_t>& records,
                    bool edges) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f)
        return false;
    auto size = std::streamoff(f.tellg());
    char title[8];
    f.seekg(0);
    if (size < 8 || size > 1024 * 1024 || (size - 8) % 6 || !f.read(title, 8) || std::string(title, 8) != tag)
        throw std::runtime_error("Invalid street survey");
    records.reserve(size_t((size - 8) / 6));
    for (auto i = 8; i < size; i += 6) {
        unsigned char data[6];
        if (!f.read(reinterpret_cast<char*>(data), 6))
            throw std::runtime_error("Truncated street survey");
        uint64_t addr = 0;
        for (auto b : data)
            addr = (addr << 8) | b;
        int segment = addr & 65535u, block = segment / 2;
        bool bad = edges ? (segment >= 2048 ||
                            (segment & 1 ? block >= cells * (cells - 1) : block % cells == cells - 1))
                         : segment >= cells * cells;
        if (bad || (!records.empty() && addr <= records.back()))
            throw std::runtime_error("Invalid street survey index");
        records.push_back(addr);
    }
    return true;
}
} // namespace
void loadCourts(const std::filesystem::path& root, bool surveying) {
    steepLinks.clear();
    allowCourts = surveying || loadExceptions(root / "bypass.bin", "FTBYP001", steepLinks, true);
}
void loadParkland(const std::filesystem::path& root, bool surveying) {
    steepParks.clear();
    allowParks = surveying || loadExceptions(root / "trails.bin", "FTWALK01", steepParks, false);
}
void loadFrontages(const std::filesystem::path& root) {
    ArtInput in(root / "lanes.bin", ArtInput::Optional);
    if (!in)
        return;
    auto read = [&](void* p, size_t n) {
        if (!in.read(reinterpret_cast<char*>(p), std::streamsize(n)))
            throw std::runtime_error("Truncated street extensions");
    };
    char tag[8]{};
    uint32_t pages;
    read(tag, 8);
    read(&pages, 4);
    if (std::string(tag, 8) != "FTROAD01" || pages > 65000u)
        throw std::runtime_error("Invalid street extension header");
    decltype(additions) data;
    size_t total = 0;
    for (uint32_t n = 0; n < pages; ++n) {
        int16_t i, j;
        uint16_t count;
        read(&i, 2);
        read(&j, 2);
        read(&count, 2);
        auto& list = data[key(i, j)];
        total += count;
        if (!count || count > 1024 || !list.empty() || total > 2300000)
            throw std::runtime_error("Invalid street page");
        list.resize(count);
        read(list.data(), count * 2);
        for (auto bits : list)
            if (!(bits >> 12) || (bits & 3072))
                throw std::runtime_error("Invalid cell frontage");
    }
    if (in.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Trailing street data");
    additions = std::move(data);
}
StreetEdge streetEdge(V p, V q) {
    StreetEdge edge;
    V mid = (p + q) * .5;
    const auto& a = page(mid.x, mid.z);
    int bin = a.bucket(mid.x, mid.z);
    edge.lane = a.city && (a.city->edges(bin) & (p.x == q.x ? 1u : 4u));
    auto cross = [](V a, V b) { return a.x * b.z - b.x * a.z; };
    V dir = q - p;
    double best = 1.001;
    // Use ground intersections only. A bridge above a residential road
    // never implies an on-ramp to the highway.
    for (auto head = a.heads[bin]; head;) {
        auto ref = a.refs[head - 1];
        head = ref.next;
        const auto& s = a.paths[ref.line];
        double det = cross(dir, s.axis);
        if (std::abs(det) < 1.e-7)
            continue;
        double t = cross(s.a - p, s.axis) / det;
        double u = cross(s.a - p, dir) / det;
        if (t < 0. || t > 1. || u < 0. || u > 1.)
            continue;
        if (s.span >= 0) {
            edge.bridge = true;
            continue;
        }
        if (t >= best)
            continue;
        edge.landing = s.a + s.axis * u;
        edge.connected = true;
        best = t;
    }
    return edge;
}

const Berth* nearbyBerth(V p, double r) {
    if (homeBerth().nearby(p.x, p.z, 185. + r))
        return &homeBerth();
    for (auto b : page(p.x, p.z).docks)
        if (b->nearby(p.x, p.z, 185. + r))
            return b;
    return nullptr;
}
int crossingPiles(V p, double radius, std::array<Pier, 8>& result) {
    auto& a = page(p.x, p.z);
    if (a.spans.empty())
        return 0;
    int count = 0;
    for (auto head = a.heads[a.bucket(p.x, p.z)]; head;) {
        auto ref = a.refs[head - 1];
        head = ref.next;
        auto& c = a.paths[ref.line];
        if (c.span < 0)
            continue;
        auto& s = a.spans[c.span];
        if (!s.pier() || p.y >= s.b.y + radius - 1.2 || d2(p, s.b) > square(radius + s.width + s.radius))
            continue;
        for (int side : {-1, 1}) {
            V pile = s.pile(side);
            if (d2(pile, p) <= square(radius + s.radius)) {
                result[count++] = {pile, s.radius};
                if (count == int(result.size()))
                    return count;
            }
        }
    }
    return count;
}
std::vector<RoadMarker> vergeMarkers(V eye, double range) {
    std::vector<RoadMarker> result;
    for (int j = cz(eye.z - range - 8.); j <= cz(eye.z + range + 8.); ++j)
        for (int i = cx(eye.x - range - 8.); i <= cx(eye.x + range + 8.); ++i) {
            const auto& a = page(i * townPitch, j * townPitch + townOffset);
            for (const auto& line : a.paths) {
                if (line.span >= 0 || (line.width != countryWidth && line.width != primaryWidth) ||
                    line.inv > 1. / (14. * 14.))
                    continue;
                V mid = line.a + line.axis * .5;
                if (d2(mid, eye) > square(range + 8.) || cx(mid.x) != i || cz(mid.z) != j ||
                    std::abs(mid.y - eye.y) > range)
                    continue;
                auto road = roadSample(mid);
                if (road.junction < 5.4 || std::abs(road.width - line.width) > .02 ||
                    std::abs(roadLevel(mid) - mid.y) > .31)
                    continue;
                V v = unit(V(line.axis.z, 0., -line.axis.x));
                for (int side : {-1, 1}) {
                    V p = mid + v * ((line.width + 1.18) * side);
                    if ((p - eye).GetSquaredLength() >= square(range) || developed(p.x, p.z, .78) ||
                        hardstanding(p, .47))
                        continue;
                    p.y = earthFloor(p.x, p.z);
                    if (p.y > -.65 && std::abs(p.y - mid.y) < .59)
                        result.push_back({p, v, side});
                }
            }
        }
    return result;
}
std::vector<BridgeSpan> nearbyBridges(V eye, double range) {
    std::vector<BridgeSpan> result;
    for (int j = cz(eye.z - range); j <= cz(eye.z + range); ++j) {
        for (int i = cx(eye.x - range); i <= cx(eye.x + range); ++i) {
            const auto& a = page(i * townPitch, j * townPitch + townOffset);
            for (auto& s : a.spans) {
                V m = (s.a + s.b) * .5;
                if (cx(m.x) == i && cz(m.z) == j && d2(m, eye) < square(range))
                    result.push_back(s);
            }
        }
    }
    return result;
}
std::vector<std::shared_ptr<const CityPage>> cityPages(V p, double range) {
    std::vector<std::shared_ptr<const CityPage>> out;
    if (index.density.empty() || d2(p, {}) < square(18400.))
        return out;
    range = std::min(6410., range);
    double limit = range + 10100.;
    bool any = false;
    for (int j = bin(p.z - limit); !any && j <= bin(p.z + limit); ++j)
        for (int i = bin(p.x - limit); !any && i <= bin(p.x + limit); ++i) {
            auto ids = index.bins.find(key(i, j));
            if (ids == index.bins.end())
                continue;
            for (int id : ids->second)
                if (index.places[id].field >= 0 && d2(p, index.places[id].pos) < square(limit)) {
                    any = true;
                    break;
                }
        }
    if (!any)
        return out;
    for (int z = cz(p.z - range); z <= cz(p.z + range); ++z)
        for (int x = cx(p.x - range); x <= cx(p.x + range); ++x) {
            auto& a = page(x * townPitch, townOffset + z * townPitch);
            if (a.city)
                out.push_back(a.city);
        }
    return out;
}
double Town::mainWidth() const {
    return trunk(i, j) ? 5.43 : 5.06;
}
Pavement roadSample(double x, double z) {
    return Esplanade::road(x, z, inspect(x, z).pavement());
}
double roadLevel(V p) {
    if (Esplanade::covers(p.x, p.z))
        return Esplanade::height(p.x, p.z);
    auto s = inspect(p.x, p.z, p.y);
    if (s.d > s.width + .18)
        return p.y;
    return s.h + (s.opening > .005 ? BridgeSpan::top : 0.);
}
Pavement roadSample(V p) {
    auto s = inspect(p.x, p.z, p.y);
    return Esplanade::road(p.x, p.z, s.opening > 0. && p.y < s.h - .64 ? s.service : s.pavement());
}
// At the finest LOD each 32 m tile fits a single 96 m city block.
// This transient metre grid replaces a full street and building query per
// tuft. It includes a two-texel halo for roots close to the tile boundary.
bool YardCover::cropBlock(int x, int z, int span) {
    V centre{x + span * .5, 0., z + span * .5};
    auto& a = page(centre.x, centre.z);
    if (!a.city)
        return false;
    int i = a.bucket(centre.x, centre.z);
    auto* block = a.city->at(i);
    if ((!block && !a.city->park(i)) || !a.city->edges(i))
        return false;
    V offset = centre - a.city->origin(i);
    if (std::max(std::abs(offset.x), std::abs(offset.z)) + span * .5 > .5 * CityPage::step)
        return false;
    crop({x - 2., 0., z - 2.}, span + 4, span + 4);
    paint(*a.city);
    for (auto b : a.docks)
        paint(*b);
    return true;
}
bool hardstanding(V p, double margin) {
    if (Esplanade::covers(p.x, p.z))
        return true;
    auto& a = page(p.x, p.z);
    for (auto b : a.docks) {
        V q = b->local(p);
        if (std::abs(q.x) < 108. + margin && q.z > -margin && q.z < 76. + margin)
            return true;
        V lane = b->approach(p.x, p.z);
        if (lane.y > 0. && lane.y < 1. &&
            lane.x * lane.x + lane.z * lane.z <
                square(YardCover::apron(lane.y / std::sqrt(b->reciprocal)) + margin))
            return true;
    }
    if (!a.city)
        return false;
    int i = a.bucket(p.x, p.z);
    auto block = a.city->at(i);
    V q = p - a.city->origin(i);
    if (!block)
        return a.city->park(i) && (Quarter::road(q, a.city->edges(i)).paved(2.1 + margin) ||
                                   Parkland(*a.city, i).paved(p, margin));
    if (a.city->garden(i) && Pocket(*a.city, *block).covers(p, margin))
        return true;
    if (Quarter::road(q, a.city->edges(i)).paved(2.1 + margin))
        return true;
    if (block->courts)
        for (bool z : {false, true})
            if (Greenway::touches(*block, q, z, margin) &&
                Greenway(*a.city, i, Greenway::face(q, z)).paved(p, margin))
                return true;
    for (int k = 0; k < 4; ++k)
        if (block->plots[k].storeys && Forecourt(*block, k, a.city->edges(i)).sealed(q, margin))
            return true;
    return false;
}
bool developed(double x, double z, double margin, double* ruralEdge) {
    auto s = inspect(x, z);
    if (ruralEdge && (s.width == countryWidth || s.width == primaryWidth) && !s.parapet && s.opening == 0. &&
        !s.service.paved(8.))
        *ruralEdge = s.d - s.width;
    return s.built || s.d < s.width + margin || s.service.paved(margin);
}
double gradeLandscape(double x, double z, double natural, Pavement* paint, bool bed) {
    return earthworks(x, z, natural, paint, bed);
}

bool passable(const Town& a, const Town& b) {
    double r = d2(a.p, b.p);
    // The offline survey can rotate a proposed village without changing
    // its cell. Only fixed, installed roads share the in-game memo.
    return a.exists() && b.exists() && r >= square(1020.) && r <= square(8280.) && canGrade<false>(a, b);
}
RoadArc throughRoad(const Town& a, const Town& b) {
    // Build a connection in the same canonical order as Page::prepare.
    // Inverting the road after fitting it preserves every terrain bend.
    if (!a.exists() || !b.exists() || std::max(std::abs(a.i - b.i), std::abs(a.j - b.j)) > 2)
        return {};
    if (a.j > b.j || (a.j == b.j && a.i > b.i)) {
        auto reverse = throughRoad(b, a);
        std::reverse(reverse.path.begin(), reverse.path.end());
        return reverse;
    }
    RoadArc edge;
    if (trunk(a.i, a.j) && trunk(b.i, b.j) && b.j == a.j + 1) {
        edge.width = 5.43;
        edge.path.reserve(97);
        for (int n = 0; n <= 96; ++n) {
            double z = a.p.z + n * 32.;
            edge.path.emplace_back(highway(z), trunkHeight(z), z);
        }
    } else if (neighbours(a, b))
        connect(edge, a, b);
    return edge;
}
RoadNetwork roadNetwork(V eye, double range) {
    // Fit each unordered edge once. Rendering a large chart must not fill the
    // bounded road-sampler pages with distant segments and their bucket lists.
    RoadNetwork net;
    range = std::clamp(range, 0., 22000.);
    const double radius = range + 9570.;
    const int i0 = cx(eye.x - radius), j0 = cz(eye.z - radius);
    const int cols = cx(eye.x + radius) - i0 + 1, rows = cz(eye.z + radius) - j0 + 1;
    std::vector<int> ids(cols * rows, -1);
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < cols; ++i) {
            auto t = district(i + i0, j + j0);
            if (t.exists() && d2(t.p, eye) < square(radius)) {
                ids[j * cols + i] = int(net.towns.size());
                net.towns.push_back(t);
            }
        }
    auto add = [&](int u, int v) {
        auto& a = net.towns[u];
        auto& b = net.towns[v];
        V axis = b.p - a.p;
        double sq = d2(a.p, b.p);
        if (sq > square(8280.) || sq < square(1020.))
            return;
        double f = saturate(((eye.x - a.p.x) * axis.x + (eye.z - a.p.z) * axis.z) / sq);
        if (d2(eye, a.p + axis * f) > square(range + maxTownRadius + 160.))
            return;
        auto edge = throughRoad(a, b);
        edge.a = u;
        edge.b = v;
        if (edge.path.size() > 1)
            net.routes.push_back(std::move(edge));
    };
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < cols; ++i) {
            int u = ids[j * cols + i];
            if (u < 0)
                continue;
            for (int dz = 0; dz <= 2 && j + dz < rows; ++dz)
                for (int dx = dz ? -2 : 1; dx <= 2; ++dx) {
                    if (i + dx < 0 || i + dx >= cols)
                        continue;
                    int v = ids[(j + dz) * cols + i + dx];
                    if (v >= 0)
                        add(u, v);
                }
        }
    return net;
}
std::vector<Link> regionalRoads(V eye, double range) {
    return mapLines(roadNetwork(eye, range), eye, std::min(range, 22000.));
}

Structure structure(const Parcel& p) {
    Structure result;
    if (!p.floors)
        return result;
    auto& m = result.masses;
    m[result.walls++] = {V{}, p.size};
    if (p.shell != Exterior::Ordinary || p.use == Use::House || p.use == Use::Works || p.rowhouse ||
        p.floors < 4)
        return result;
    Random rng{p.id ^ 0x41d5d861u};
    const bool office = p.use == Use::Business;
    const double floor = (p.size.y - .64) / p.floors;
    const double design = rng.next();
    const int side = (p.id & 4u) ? 1 : -1;
    auto step = [&](int level, double width, double depth, double dx, double dz) {
        Mass& low = m[result.walls - 1];
        double w = low.size.x * width, d = low.size.z * depth;
        if (w < 7.4 || d < 7.6)
            return;
        double y = floor * level + .64;
        double x = low.base.x + (low.size.x - w) * dx;
        double z = low.base.z + (low.size.z - d) * dz;
        // Keep a clear central service shaft from the lobby to the top floor.
        x = std::clamp(x, 2.1 - w * .5, w * .5 - 2.1);
        z = std::clamp(z, 2.1 - d * .5, d * .5 - 2.1);
        low.size.y = y - low.base.y;
        m[result.walls++] = {{x, y, z}, {w, p.size.y - y, d}};
    };
    if (office && design > .22 && p.floors >= 7) {
        int level = 2 + int(rng.next() * 2.6);
        double width = rng.range(.692, .876);
        step(level, width, rng.range(.651, .935), side * .31, .209);
    }
    if (office && p.floors >= 13 && (design < .23 || design > .50)) {
        int level = p.floors - 2 - int(rng.next() * 4.);
        double width = rng.range(.713, .947);
        step(level, width, rng.range(.716, .901), side * -.34, -.177);
    }
    if (!office && design < .61 && p.floors >= 5)
        step(p.floors - (p.floors > 8 ? 2 : 1), design < .313 ? .69 : .98, design < .313 ? .925 : .716,
             side * .446, -.448);
    const auto& top = m[result.walls - 1];
    if (top.size.x > 10. && top.size.z > 8. && (office || (p.id & 8u))) {
        double w = std::min(top.size.x * .292, rng.range(4.8, 8.4));
        double d = std::min(top.size.z * .425, rng.range(4., 7.1));
        // Access stairs/elevator overrun, clear of the central landing area.
        double sign = top.base.x < 0. ? -1. : 1.;
        V corner{sign * (top.size.x * .5 - w * .5 - 1.23), top.size.y, (top.size.z - d) * rng.range(-.33, .33)};
        m[result.walls] = {top.base + corner, {w, office ? rng.range(3.36, 5.14) : 2.97, d}};
        result.lift = true;
    }
    return result;
}

// A block can share a building tradition without sharing identical houses.
// Use a private hash of the already allocated parcel. Choosing an exterior
// must never move the next plot or change an intersection in existing saves.
void fitDwelling(const Town& t, Parcel& p, bool fringe) {
    const double w = p.size.x, d = p.size.z, ratio = w / d;
    const double chance = ((p.id >> 8u) & 65535u) / 65536.;
    const double scale = .937 + .0023 * (p.id % 57u);
    const bool arid = t.aridity > .418;
    auto shape = [&](Exterior e, double x, double y, double z, int floors) {
        p.shell = e;
        p.size = {std::min(w, x * (scale + .091)), y * scale, std::min(d, z * (scale + .115))};
        p.floors = floors;
    };
    if (p.use == Use::Works) {
        if (w > 31. && d > 17. && p.id % 6u && ratio < 3.76)
            shape(Exterior::Depot, 42.2, 10.63, 29.65, 2);
        else if (w >= 14. && d >= 11. && p.id % 5u && ratio > .66 && ratio < 2.12)
            shape(Exterior::Workshop, 16.95, 7.98, 14.6, 1);
        return;
    }
    if (!fringe && p.use != Use::House && p.use != Use::Flats && p.use != Use::Terrace)
        return;
    if (!fringe && p.floors > 6)
        return;
    const bool single = fringe || p.use == Use::House;
    // The broad, dry courtyard house and shed need a different frontage.
    if (single && arid && w > 11.7 && d > 6.7 && ratio > 1.16 && chance < .749)
        shape(Exterior::Adobe, 17.10, 4.51, 7.9, 1);
    else if (single && w < 11. && d >= 6.2 && ratio < .98 && chance < .231 && !t.highDensity)
        shape(Exterior::Garage, 4.4, 3.55, 7.33, 1);
    else if (w >= 11.6 && d > 9.65 && p.id % 17u < (fringe ? 1u : 2u) && p.floors <= 3)
        shape(Exterior::Market, 15.07, 5.64, 13.86, 1);
    else if (w >= 9.87 && d >= 9.28 && ratio > .68 && ratio < 1.65 &&
             (single ? chance < (t.highDensity                    ? .621
                                 : fringe && t.city.density > 126 ? .124
                                                                  : .028)
                     : chance < (t.highDensity ? .54 : .249) && p.floors >= 3))
        shape(Exterior::Villa, 12.59, 15.67, 11.90, 4);
    else if (single && !arid && !t.highDensity && w > 7.59 && d > 6.85 && ratio > .79 && ratio < 1.71 &&
             chance < (t.cold ? .402 : .201))
        shape(Exterior::Cottage, 9.65, 7.41, 8.815, 1);
    else if (single && !arid && w > 8.42 && d > 8.47 && ratio > .625 && ratio < 1.53 &&
             chance < (t.highDensity ? .70
                       : t.cold      ? .673
                                     : .433))
        shape(Exterior::House, 10.76, 11.65, 11.61, 2);
}

Block blockPlan(const Town& t, int i, int j) {
    Block out;
    if (!t.occupied(i, j))
        return out;
    uint32_t code = mixBits(t.seed ^ seedFor(i + 18, j - 24));
    Random rng{code};
    const double radius = std::max(std::abs(i + .5) / t.nx, std::abs(j + .5) / t.nz);
    const double localX = (t.xStreet(i) + t.xStreet(i + 1)) * .5;
    const double localZ = (t.zStreet(j) + t.zStreet(j + 1)) * .5;
    const auto sector = massAt(t, localX, localZ);
    const double scale = t.field >= 0 ? 1. + .54 * (sector.coverage - .235) : 1.;
    const double intensity = t.intensity * (1.18 - .86 * radius * radius) * scale;
    const double zoning = rng.next();
    const bool works = radius > .48 && zoning > (sector.coverage > .18 ? .911 : .744);
    const bool houses = intensity < .24 || (intensity < .51 && zoning < .27);
    const auto& city = t.city;
    bool measured = city.valid();
    double cluster = 0., canopy = 0., contrast = 0., spacing = 1.;
    if (measured) {
        const double x = (i + .5) / t.nx - (city.east - 128.) * .004;
        const double z = (j + .5) / t.nz - (city.south - 128.) * .004;
        cluster = 1. - smooth((std::sqrt(x * x + z * z) - .065) / 1.07);
        double centre = city.core * .25, fringe = city.typical * .25;
        canopy = std::max(4.3, fringe * .869 + (centre - fringe * .869) * cluster);
        contrast = saturate((city.peak * .5 - 28.) / 28. + (city.high / 3. - 24.) * .018);
        spacing = std::clamp(.76 + city.density * .00286, .758, 1.071);
        if (t.field >= 0 && sector.weight > .22) {
            double f = std::min(1., sector.weight) * (.31 + .357 * radius);
            canopy += (std::max(4.3, sector.height) - canopy) * f;
            spacing = std::clamp(spacing + .58 * (sector.coverage - city.density / 255.), .696, 1.105);
            contrast *= .57 + .56 * std::min(1., sector.height / centre);
        }
    }
    const bool cbd = measured ? intensity > .48 && zoning > .653 - .26 * contrast && canopy > 9.
                              : intensity > .54 && zoning > .41;
    const bool park =
        (zoning < .068 || (t.field >= 0 && sector.weight < .18 && radius > .38)) && t.nx + t.nz > 2;
    double sx = t.xStreet(i + 1) - t.xStreet(i), sz = t.zStreet(j + 1) - t.zStreet(j);
    const int mx = works ? 1 : houses ? (sx > 77. ? 3 : 2) : cbd ? 2 : (sx > 89. ? 3 : 2);
    const int mz = works && sz < 82. ? 1 : 2;
    // Preserve the address and random sequence when a block loses
    // a strip to the avenue. Its shops, trees and bays share this inset.
    const double reserve = (i == 0 || i == -1) ? (t.avenue.lanes(j) > 1 ? t.mainWidth(j) - 4.54 : 0.) : 0.;
    const double shift = i == 0 ? reserve : 0.;
    const double available = sx - reserve;
    double dx = (available - 16.) / mx, dz = (sz - 16.) / mz;
    int base = 1 + int(rng.next() * 2. + intensity * intensity * 12.);
    const bool estate = !works && !park && !houses && sx >= 65. && sz >= 57. && (code >> 16) % 9 == 0;
    for (int b = 0; b < mz; ++b)
        for (int a = 0; a < mx; ++a) {
            double u = 8. + shift + (a + .5) * dx, v = 8. + (b + .5) * dz;
            double r = rng.next();
            Use kind = park || r < .077 ? Use::Park
                       : works          ? Use::Works
                       : houses         ? Use::House
                       : cbd && r > .37 ? Use::Business
                       : r < .54        ? Use::Terrace
                                        : Use::Flats;
            int levels = kind == Use::Park       ? 0
                         : kind == Use::House    ? (r > .66 ? 2 : 1)
                         : kind == Use::Works    ? 1 + (r > .85)
                         : kind == Use::Business ? std::min(41, base + int(rng.range(2., 19.) * intensity))
                                                 : std::clamp(base + int(rng.range(-1.4, 2.6)), 2, 14);
            if (measured && (kind == Use::Business || kind == Use::Terrace || kind == Use::Flats)) {
                double noise = (double((mixBits(code + uint32_t(a + b * 4)) >> 8) & 65535) / 65535.);
                double h = canopy * (.711 + .524 * noise + .148 * zoning);
                if (kind == Use::Business) {
                    const double bright = std::max(city.high / 3., canopy);
                    double crest = std::max(canopy, city.peak * .5 * (.971 + 1.68 * contrast));
                    h += std::max(.0, bright - canopy) * (.47 + .51 * noise);
                    h += (crest - h) * cluster * (.135 + .832 * noise * noise) * (.386 + .614 * contrast);
                }
                const bool tower = kind == Use::Business;
                levels = std::clamp(int(round(h / (tower ? 3.83 : 3.16))), 2, tower ? 41 : 14);
            }
            double w = dx * (kind == Use::Park    ? .8
                             : kind == Use::House ? rng.range(.57, .8)
                                                  : rng.range(.71, .93));
            double d = dz * (kind == Use::Park      ? .8
                             : kind == Use::House   ? rng.range(.48, .69)
                             : kind == Use::Terrace ? rng.range(.55, .75)
                                                    : rng.range(.71, .91));
            if (measured && kind != Use::Park && kind != Use::Works) {
                w = std::min(.957 * dx, w * spacing);
                d = std::min(.949 * dz, d * spacing);
            }
            double h = levels * (kind == Use::Business ? 3.83 : kind == Use::Works ? 6.4 : 3.16) + .64;
            u += rng.range(-.31, .31) * (dx - w);
            v += (b ? .37 : -.37) * (dz - d);
            V p = t.point(t.xStreet(i) + u, t.zStreet(j) + v);
            uint32_t id = mixBits(code + uint32_t(a + b * 4 + 1));
            // A longer housing slab consumes a whole row. Avoid stretching
            // shop shutters and windows across blocks with a different aspect.
            if (estate && !b) {
                if (a == 0) {
                    double width = std::min(62., available - 19.);
                    double depth = std::min(dz - 1., 12.46 * width / 54. + 1.);
                    Exterior shell = Exterior::Estate;
                    int floors = 5;
                    double height = 16.45;
                    if (dz > 18.8 && (code % 9u == 2 || (t.highDensity && code % 9u <= 4u)) &&
                        (t.city.peak >= 65 || (!measured && intensity > .84))) {
                        width = std::min(width, 41.48 + .146 * (id % 39u));
                        depth = std::min(dz - 1., 18.5);
                        height = 54.24 + .343 * (id % 35u);
                        floors = 20;
                        shell = Exterior::Tower;
                    } else if (dz > 19.5 && id % 7u == 2 && radius > .45) {
                        width = std::min(width, 42.6);
                        depth = std::min(dz - 1., 24.34);
                        height = 10.12;
                        floors = 2;
                        shell = Exterior::School;
                    }
                    auto pos = t.point(t.xStreet(i) + shift + available * .5, t.zStreet(j) + 9. + depth * .5);
                    out.lots[out.count++] = {pos, {width, height, depth}, id, Use::Flats, floors, shell, false};
                }
                continue;
            }
            Exterior style = Exterior::Ordinary;
            const double ratio = w / d;
            if (kind == Use::Business && levels >= 11 && levels <= 26 && w > 21. && d > 14. && ratio > 1.08 &&
                ratio < 2.05 && id % 4 < 2) {
                style = Exterior::Office;
                h = std::clamp(h, 52., 89.);
            } else if ((kind == Use::Terrace || kind == Use::Flats) && levels >= 4 && levels <= 10 && w > 19. &&
                       d > 13. && ratio > 1.17 && ratio < 2.26 && (id >> 4) % 3 == 1) {
                style = Exterior::Apartment;
                h = std::clamp(h, 18.9, 25.4);
                levels = 6;
            } else if ((kind == Use::Terrace || kind == Use::Flats) && levels <= 6 && w > 14. && w < 29. &&
                       d > 14. && d < 29. && ratio > .75 && ratio < 1.37 && id % 5 == 0) {
                style = Exterior::Shop;
                h = 13.6 + ((id >> 8) % 27) * .079;
                levels = 3;
            }
            auto& plot = out.lots[out.count++];
            plot = {p, {w, h, d}, id, kind, levels, style, b != 0};
            if (style == Exterior::Ordinary)
                fitDwelling(t, plot, false);
        }
    return out;
}
double roofHeight(const Parcel& lot, double x, double z, double radius) {
    if (lot.shell == Exterior::Ordinary) {
        if (lot.roof.form == RoofSpec::Level && lot.use != Use::House)
            return lot.size.y;
        return lot.size.y - RoofFrame(lot).drop(x, z, radius);
    }
    static constexpr uint8_t heights[][24 * 24] = {
#include "Roofs.inc"
    };
    static_assert(std::size(heights) + 1 == int(Exterior::Count));
    if (lot.flipped) {
        x = -x;
        z = -z;
    }
    auto cell = [](double u, double w) { return std::clamp(int((u / w + .5) * 24.), 0, 23); };
    int x0 = cell(x - radius, lot.size.x), x1 = cell(x + radius, lot.size.x);
    int z0 = cell(z - radius, lot.size.z), z1 = cell(z + radius, lot.size.z);
    auto& roof = heights[int(lot.shell) - 1];
    uint8_t value = 0;
    for (int j = z0; j <= z1; ++j)
        for (int i = x0; i <= x1; ++i)
            value = std::max(value, roof[i + 24 * j]);
    return value * (lot.size.y / 255.);
}
bool parking(const Parcel& p) {
    return p.use == Use::Park && p.size.x > 13.6 && p.size.z > 10.4 && p.id % 5 < 2;
}
V Fixture::dimensions() const {
    // Inexpensive conservative envelopes. Keep the space below the
    // shelter free by testing its rear wall rather than the whole canopy.
    static const V size[] = {{4.64, 2.50, 1.66}, {1.80, .92, .684}, {.626, 1.15, 1.87},
                             {1., 1.83, .77},    {.389, .83, .363}, {1.10, 1.75, .452},
                             {.53, .97, .45},    {.38, 9.14, .38},  {2.02, 1.65, 4.71}};
    V d = size[int(kind)];
    if (kind == FixtureKind::Car && (variant == 5 || variant == 6))
        d.y = 2.36;
    if (quarter & 1)
        std::swap(d.x, d.z);
    return d;
}
Streetside furnish(const Town& t, int i, int j, const Block& plan) {
    Streetside out;
    if (!plan.count)
        return out;
    auto add = [&](FixtureKind kind, V pos, int orient = 0, int model = 0) {
        if (out.count < int(out.item.size()))
            out.item[out.count++] = {kind, pos, uint8_t(orient & 3), uint8_t(model)};
    };
    // Tuck bays into open plots, clear of the through lane and its shoulder.
    for (int k = 0; k < plan.count; ++k) {
        const auto& lot = plan.lots[k];
        if (!parking(lot))
            continue;
        Random r{lot.id ^ 0xa3124bcdu};
        for (int n = 0; n < 4; ++n) {
            if (r.next() < .316)
                continue;
            auto pos = lot.base + t.u * ((n - 1.5) * 2.834 + r.range(-.075, .075)) + V(0., .083, 0.);
            int facing = r.next() > .52 ? 0 : 2;
            add(FixtureKind::Car, pos, facing, int(r.next() * 8.) + 1);
        }
    }
    const auto code = plan.lots[0].id;
    double west = t.xStreet(i), east = t.xStreet(i + 1), x = (west + east) * .5;
    double north = t.zStreet(j), south = t.zStreet(j + 1), z = (north + south) * .5;
    auto base = [&](double u, double v) { return t.point(u, v) + V(0., .047, 0.); };
    int sign = j == 0 ? 1 : j == -1 ? -1 : (code & 1 ? 1 : -1);
    double verge = (sign > 0 ? north : south) + sign * ((!j || j == -1) ? 6.25 : 4.79);
    int face = sign > 0 ? 0 : 2;
    using K = FixtureKind;
    bool stop = (!j || j == -1) && (i == 0 || (code % 4 == 0 && std::abs(i) > 1));
    if (stop) {
        add(K::Stop, base(x, verge), face);
        add(K::Vendor, base(x + 3.35, verge + .18 * sign), face);
        add(K::Bin, base(x - 3.212, verge), face);
    } else if (code % 4 == 1) {
        add(K::Seat, base(x, verge), face);
        add(K::Bin, base(x - 1.92, verge), face);
    } else if (code % 4 == 2) {
        add(K::Mail, base(x - 1.63, verge), face);
        add(K::Cycle, base(x + 1.46, verge), face + 1);
    } else if (code % 4 == 3)
        add(K::Hydrant, base(x + 2.19, verge), face);
    if ((!i || i == -1) && ((code >> 8) % 3 == 0 || j == 0)) {
        int toward = i == 0 ? 1 : -1;
        double u = (toward > 0 ? west : east) + toward * (t.avenue.lanes(j) > 1 ? t.mainWidth(j) + 1.43
                                                          : t.i == 0            ? 6.75
                                                                                : 6.39);
        add(K::Cycle, base(u, z - 3.48), 0);
        add(K::Cycle, base(u + .24 * toward, z - 5.8), 2);
        add(K::Hydrant, base(u - .616 * toward, z + 4.10));
    }
    // Utility poles line the outer streets. Their transformers overhang
    // the verge, so only the post consumes the ground clearance.
    if (t.intensity < .57 && (i == -t.nx || i == t.nx - 1)) {
        int side = i < 0 ? 1 : -1;
        add(K::Pole, base((side > 0 ? west : east) + side * 4.25, z + (south - north) * .111) - V(0., .4, 0.),
            side > 0 ? 3 : 1);
    }
    return out;
}
namespace {
void parkedContact(double& best, const CityPage& area, const Quarter& block, int n, V origin, V p,
                   double radius, bool landing, const Fleet* fleet) {
    double border = std::max(std::abs(p.x - origin.x), std::abs(p.z - origin.z));
    if (border < 38.30 - radius || border > 43.16 + radius || !Streetfront::motorCourt(block, n))
        return;
    Forecourt f(block, n, area.edges(block.cell));
    if (f.parking == V{})
        return;
    V delta = p - origin - f.parking;
    if (std::abs(delta.Dot(f.side)) > 1.026 + radius || std::abs(delta.Dot(f.outward)) > 2.411 + radius)
        return;
    Fixture car;
    V up;
    if (!f.park(origin, block.address(n), car, up) || (fleet && fleet->moved(car.pos)))
        return;
    double top = car.pos.y + car.dimensions().y;
    if (p.y > car.pos.y - .9 && (landing ? top <= p.y + .46 : top > p.y))
        best = std::max(best, top);
}
// The old lantern shaft already handles ground-level contacts. Only the
// transformer, upper pole and crossarms have to be added in a wired bay.
template <bool overhead = false>
double poleTop(const CityPage& city, const Quarter& block, V p, double radius, bool landing, double best) {
    auto face = PowerWay::face(city);
    V origin = city.origin(block.cell), delta = p - origin;
    double x = (face < 2 ? delta.x : delta.z) * ((face & 1) ? 1. : -1.) - Verge::lampLine;
    if (std::abs(x) > 1.26 + radius || !PowerWay::enabled(city, block, face))
        return best;
    double t = face < 2 ? delta.z : delta.x;
    int slot = int(std::floor(t / 6. + 7.));
    if (slot < 0 || slot >= Verge::count || std::abs(t - Verge::slot(slot)) > radius + 1.02)
        return best;
    Verge verge(block, origin, face);
    if (!(verge.lamps & (1u << slot)))
        return best;
    V post = verge.position(slot, Verge::lampLine);
    if (!Verge::ground(post) || p.y < post.y + 3.5)
        return best;
    PowerWay way;
    if (!way.load(verge))
        return best;
    V side = V(0., 1., 0.).Cross(-verge.outward);
    double u = (p - post).Dot(side);
    auto solid = [&](double lo, double hi) {
        if constexpr (overhead) {
            if (post.y + lo >= p.y - .002)
                best = std::min(best, post.y + lo);
        } else if (landing ? post.y + hi <= p.y + .46
                           : (p.y + std::min(.24, radius) >= post.y + lo && p.y < post.y + hi))
            best = std::max(best, post.y + hi);
    };
    if (u * u + x * x < square(radius + .185))
        solid(0., PowerWay::mastHeight);
    if (std::abs(u) < .58 + radius && std::abs(x - .248) < .234 + radius)
        solid(8.13, 9.53);
    if (std::abs(u - .48) < .533 + radius && std::abs(x + .206) < .211 + radius)
        solid(5.59, 6.43);
    if (std::abs(u) < .091 + radius) {
        if (std::abs(x) < 1.02 + radius) {
            solid(10.81, 11.093);
            solid(11.51, 11.79);
        }
        if (std::abs(x) < .56 + radius)
            solid(8.02, 8.15);
        if (x > 0. && x < 1.25 + radius)
            solid(4.871, 5.14);
    }
    return best;
}
template <bool overhead = false> double probe(V p, double radius, bool landing, const Fleet* fleet = nullptr) {
    const auto& a = page(p.x, p.z);
    double best = overhead ? 1.e6 : -1.e6;
    if constexpr (!overhead)
        for (auto b : a.docks)
            best = std::max(best, b->probe(p, radius, landing, fleet));
    int bin = a.bucket(p.x, p.z);
    if (!a.spans.empty()) {
        for (auto k = a.heads[bin]; k;) {
            auto ref = a.refs[k - 1];
            k = ref.next;
            const auto& lane = a.paths[ref.line];
            if (lane.span < 0)
                continue;
            const auto& s = a.spans[lane.span];
            V q = p - s.a;
            V normal = s.across();
            double lateral = q.Dot(normal);
            if (std::abs(lateral) > s.width + s.lip + radius)
                continue;
            V advance{-normal.z, 0., normal.x};
            double along = q.Dot(advance);
            double len = lane.axis.Dot(advance);
            if (s.pier() && p.y < s.b.y - .62 && std::abs(along - len) < s.radius + .251 + radius) {
                if constexpr (overhead) {
                    // Pier heads and the transverse ties have their own
                    // underside, often well below the main slab soffit.
                    auto beam = [&](double y) {
                        if (y >= p.y - .002)
                            best = std::min(best, y);
                    };
                    if (std::abs(lateral) < s.width * 1.18 + radius)
                        beam(s.b.y - (s.depth > 26. ? 2.32 : 1.934));
                    if (s.depth > 26. && std::abs(along - len) < s.radius * .763 + radius &&
                        std::abs(lateral) < s.width * .615 + radius)
                        for (int j = 1; j <= s.ties(); ++j)
                            beam(s.b.y - s.brace(j) - .659);
                } else {
                    if (!landing && p.y > s.b.y - (s.depth > 26. ? 2.32 : 1.93) - radius &&
                        std::abs(lateral) < s.width * 1.18 + radius)
                        return s.b.y;
                    if (!landing &&
                        (flat(p, s.pile(-1)) < radius + s.radius || flat(p, s.pile(1)) < radius + s.radius))
                        return s.b.y;
                    if (s.ties() && std::abs(along - len) < s.radius * .763 + radius &&
                        std::abs(lateral) < s.width * .615 + radius) {
                        for (int k = 1; k <= s.ties(); ++k) {
                            double y = s.b.y - s.brace(k);
                            if (landing && p.y >= y + .21)
                                best = std::max(best, y + .659);
                            else if (!landing && p.y < y + .659 && p.y + radius > y - .659)
                                return y + .659;
                        }
                    }
                }
            }
            double origin = lateral * s.startSkew;
            double extent = len + lateral * s.endSkew - origin;
            if (along < origin - .072 || along > origin + extent + .072)
                continue;
            double h = s.a.y + lane.axis.y * saturate((along - origin) / extent) + s.top;
            if constexpr (overhead) {
                double x = std::abs(lateral);
                double bottom = h - BridgeSpan::thickness;
                if (std::abs(x - s.width * .59) < .565 + radius && s.flyover)
                    bottom = std::min(bottom, h - 1.442);
                if (std::abs(x - s.width + .392) < .382 + radius)
                    bottom = std::min(bottom, h - 1.063);
                if (std::abs(x - s.width * .32) < .219 + radius)
                    bottom = std::min(bottom, h - 1.046);
                if (bottom >= p.y - .002)
                    best = std::min(best, bottom);
                continue;
            }
            double dy = p.y - h;
            if (landing) {
                if (dy >= -.46)
                    best = std::max(best, h + (std::abs(lateral) > s.width + .222 ? s.kerb : 0.));
                if (dy >= .68 && std::abs(lateral) > s.width + s.rail - .17)
                    best = std::max(best, h + 1.03);
            } else {
                if (dy < -.46 && dy > -1.03 - radius)
                    return h;
                if (dy >= -.46 && dy < 1.03 && std::abs(lateral) + radius > s.width + s.rail - .17)
                    return h + 1.03;
            }
        }
    }
    if constexpr (overhead) {
        if (a.city) {
            if (auto block = a.city->at(bin)) {
                if (a.city->garden(bin))
                    best = Pocket(*a.city, *block).probe<true>(p, radius, false, best);
                best = poleTop<true>(*a.city, *block, p, radius, false, best);
                V origin = a.city->origin(bin);
                for (int n = 0; n < 4; ++n) {
                    auto& b = block->plots[n];
                    if (b.storeys < 2 || b.storeys > 4)
                        continue;
                    V q = p - origin - V(b.x, b.altitude * .25, b.z);
                    if (q.y > b.storeys * 3.16 + .73)
                        continue;
                    double outside = FittingContact::outside(q, b);
                    if (outside < -radius || outside > radius + 1.36)
                        continue;
                    FittingContact::test<true>(best, *a.city, *block, b, block->lot(origin, n), q, radius,
                                               false);
                }
            }
        }
        return best;
    }
    if (a.city && a.city->park(bin))
        best = Parkland(*a.city, bin).probe(p, radius, landing, best);
    if (a.city)
        if (auto quarter = a.city->at(bin)) {
            if (a.city->garden(bin))
                best = Pocket(*a.city, *quarter).probe(p, radius, landing, best);
            best = poleTop(*a.city, *quarter, p, radius, landing, best);
            V origin = a.city->origin(bin);
            if (quarter->verge && Verge::touches(p - origin, radius)) {
                auto local = p - origin;
                bool z = std::abs(local.z) > std::abs(local.x);
                auto face = Greenway::face(local, z);
                if ((a.city->edges(bin) & (1u << face)) != 0)
                    best = Verge(*quarter, origin, face).probe(p, radius, landing, best, fleet);
                if (std::min(std::abs(local.x), std::abs(local.z)) + radius > 40.82) {
                    face = Greenway::face(local, !z);
                    if ((a.city->edges(bin) & (1u << face)) != 0)
                        best = Verge(*quarter, origin, face).probe(p, radius, landing, best, fleet);
                }
            }
            if (quarter->courts)
                for (bool z : {false, true}) {
                    auto local = p - origin;
                    if (!Greenway::touches(*quarter, local, z, .44 + radius))
                        continue;
                    Greenway way(*a.city, bin, Greenway::face(local, z));
                    auto delta = p - way.bench();
                    auto hit = [&](V v, double height) {
                        double h = earthFloor(v.x, v.z);
                        if (h < .2 || p.y < h - .81)
                            return;
                        if (landing ? h + height <= p.y + .46 : h + height > p.y)
                            best = std::max(best, h + height);
                    };
                    if (std::abs(delta.Dot(way.tangent)) < .901 + radius &&
                        std::abs(delta.Dot(way.across)) < .343 + radius)
                        hit(way.bench(), .918);
                    double t = (p - way.centre).Dot(way.tangent);
                    int start = std::max(0, int(std::ceil(4. + (t - radius - 2.) / 8.81)));
                    int end = std::min(Greenway::count - 1, int(std::floor(4. + (t + radius + 2.) / 8.81)));
                    for (int k = start; k <= end; ++k) {
                        double height, tone, turn;
                        int species;
                        V centre = way.tree(k, height, species, tone, turn);
                        if (height > 0. && d2(centre, p) < square(radius + Greenway::trunk(height)))
                            hit(centre, .743 * height);
                    }
                }
            for (int n = 0; n < 4; ++n) {
                auto& b = quarter->plots[n];
                if (!b.storeys)
                    continue;
                auto lot = quarter->lot(origin, n);
                V q = p - lot.base;
                parkedContact(best, *a.city, *quarter, n, origin, p, radius, landing, fleet);
                if (b.graded() && std::abs(b.grade()) >= .169) {
                    EntrySteps steps(*quarter, n);
                    double d = q.Dot(steps.axis) - steps.wall;
                    int index = steps.index(d);
                    if (index >= 0) {
                        double side = std::abs(q.x * steps.axis.z - q.z * steps.axis.x);
                        double h = steps.top(index);
                        if (landing && side <= 1.0695 && h <= q.y + .46)
                            best = std::max(best, lot.base.y + h);
                        if (std::abs(side - steps.rail) < .046 + radius) {
                            double rail = steps.railTop(d);
                            if (landing ? rail <= q.y + .46 : q.y < rail && q.y > h - .44)
                                best = std::max(best, lot.base.y + rail);
                        }
                    }
                }
                double outside = FittingContact::outside(q, b);
                if (q.y < -1. || outside > radius + 1.625)
                    continue;
                if (q.y < 2.46 && outside > -.4) {
                    Fixture item;
                    if (Forecourt(*quarter, n, a.city->edges(bin)).furniture(lot.id, item) &&
                        !(item.kind == FixtureKind::Cycle && fleet && fleet->cycled(lot.base + item.pos))) {
                        V gap = q - item.pos, box = item.dimensions();
                        if (std::abs(gap.x) <= box.x * .5 + radius && std::abs(gap.z) <= box.z * .5 + radius) {
                            double h = lot.base.y + item.pos.y + box.y;
                            if (landing ? h <= p.y + .46 : h > p.y)
                                best = std::max(best, h);
                        }
                    }
                }
                if (q.y > 1.83 && b.storeys >= 2 && b.storeys <= 4 && outside >= -radius &&
                    outside <= radius + 1.36)
                    FittingContact::test<false>(best, *a.city, *quarter, b, lot, q, radius, landing);
                if (outside > radius)
                    continue;
                auto group = structure(lot);
                if (q.y >= lot.size.y - .55 && RoofPlant::flatRoof(lot)) {
                    double above = RoofPlant::obstacle(lot, group, q, radius);
                    double h = lot.base.y + lot.size.y + above;
                    if (above > 0. && (landing ? h <= p.y + .46 : h > p.y))
                        best = std::max(best, h);
                }
                for (int j = 0; j < group.count(); ++j) {
                    auto& m = group.masses[j];
                    if (std::abs(q.x - m.base.x) > m.size.x * .5 + radius ||
                        std::abs(q.z - m.base.z) > m.size.z * .5 + radius)
                        break;
                    double h =
                        lot.base.y +
                        (lot.roof.form == RoofSpec::Level ? m.roof() : roofHeight(lot, q.x, q.z, radius));
                    if (landing ? h <= p.y + .46 : h > p.y)
                        best = std::max(best, h);
                }
            }
        }
    for (auto k = a.estates[bin]; k;) {
        auto& ref = a.lots[k - 1];
        k = ref.next;
        auto& plot = *ref.plot;
        auto& lot = plot.lot;
        V d = p - lot.base;
        const double z = std::abs(d.Dot(plot.v));
        if (d.y < -1. || std::abs(d.Dot(plot.u)) > lot.size.x * .5 + radius || z > lot.size.z * .5 + radius)
            continue;
        double height = roofHeight(lot, d.Dot(plot.u), d.Dot(plot.v), radius);
        if (height <= 0.)
            continue;
        double top = lot.base.y + height;
        if (landing ? top <= p.y + .46 : top > p.y)
            best = std::max(best, top);
    }
    for (auto& t : a.towns) {
        V q = t.local(p);
        if (q.y < -1. || q.y > 205. || terrace(t, q) > radius)
            continue;
        for (int j = t.zBlock(q.z - radius); j <= t.zBlock(q.z + radius); ++j)
            for (int i = t.xBlock(q.x - radius); i <= t.xBlock(q.x + radius); ++i) {
                auto plan = blockPlan(t, i, j);
                if (q.y <= 10. + radius) {
                    auto furniture = furnish(t, i, j, plan);
                    for (int n = 0; n < furniture.count; ++n) {
                        auto& f = furniture.item[n];
                        V d = p - f.pos;
                        V box = f.dimensions();
                        double u = d.Dot(t.u), v = d.Dot(t.v);
                        if (std::abs(u) > box.x * .5 + radius || std::abs(v) > box.z * .5 + radius)
                            continue;
                        if (f.kind == FixtureKind::Stop && d.y < 2.25 && std::abs(u) < 1.79 - radius &&
                            v * (f.quarter ? -1. : 1.) < .43 - radius)
                            continue;
                        if (f.kind == FixtureKind::Cycle && fleet && fleet->cycled(f.pos))
                            continue;
                        if (f.kind == FixtureKind::Car && fleet && fleet->moved(f.pos))
                            continue;
                        double top = f.pos.y + box.y;
                        if (landing ? top <= p.y + .46 : top > p.y)
                            best = std::max(best, top);
                    }
                }
                for (int k = 0; k < plan.count; ++k) {
                    auto& lot = plan.lots[k];
                    if (!lot.floors)
                        continue;
                    V delta = p - lot.base;
                    if (std::abs(delta.Dot(t.u)) > lot.size.x * .5 + radius ||
                        std::abs(delta.Dot(t.v)) > lot.size.z * .5 + radius)
                        continue;
                    double top = -1.e6;
                    const double u = delta.Dot(t.u), v = delta.Dot(t.v);
                    if (lot.shell != Exterior::Ordinary) {
                        double h = roofHeight(lot, u, v, radius);
                        if (h > .0 && (landing ? lot.base.y + h <= p.y + .46 : lot.base.y + h > p.y))
                            best = std::max(best, lot.base.y + h);
                        continue;
                    }
                    auto building = structure(lot);
                    for (int section = 0; section < building.count(); ++section) {
                        const auto& segment = building.masses[section];
                        if (std::abs(u - segment.base.x) > segment.size.x * .5 + radius ||
                            std::abs(v - segment.base.z) > segment.size.z * .5 + radius)
                            break;
                        top = lot.base.y + segment.roof();
                    }
                    if (lot.use == Use::House)
                        top -= RoofFrame(lot).drop(u, v, radius);
                    if (landing ? top <= p.y + .46 : top > p.y)
                        best = std::max(best, top);
                }
            }
    }
    return best;
}
} // namespace
// A restored position may predate the window fittings or the small car
// parks. Never move a player simply for being on installed terrain, a
// flight deck, or a street that has not gained either kind of object.
WireHit strikeWire(V from, V to, double reach, double vertical) {
    const V mid = (from + to) * .5;
    auto& area = page(mid.x, mid.z);
    if (!area.city)
        return {};
    auto& city = *area.city;
    int bin = area.bucket(mid.x, mid.z);
    auto block = city.at(bin);
    if (!block)
        return {};
    int face = PowerWay::face(city);
    V local = mid - city.origin(bin);
    double pole = (face < 2 ? local.x : local.z) * ((face & 1) ? 1. : -1.);
    if (std::abs(pole - Verge::lampLine) > 1. + reach)
        return {};
    PowerWay way;
    if (!way.load(city, *block, face))
        return {};
    FeedSpan span = way.span;
    V axis = span.axis();
    double along = (mid - span.a).Dot(axis);
    if (along < 0. || along > span.run()) {
        if (!way.link(city, *block, along < 0. ? -1 : 1, span))
            return {};
    }
    double inv = 1. / span.run();
    double a = (from - span.a).Dot(axis) * inv, b = (to - span.a).Dot(axis) * inv;
    WireHit result;
    // Sweep an oblate rotor envelope against the transverse plane. A flight
    // step is at most 27 cm. The omitted curvature within it is <0.1 mm.
    for (const auto& w : FeedSpan::lines) {
        double rx = 1. / (reach + w.thickness * .5), ry = 1. / (vertical + w.thickness * .5);
        if (std::abs(pole - Verge::lampLine - w.offset) > 1. / rx + .14)
            continue;
        auto normalised = [&](V v, double t) {
            V q = v - span.point(w, t);
            return V{q.Dot(span.out) * rx, q.y * ry, 0.};
        };
        V start = normalised(from, a), end = normalised(to, b);
        V travel = end - start;
        double speed = travel.Dot(travel), dot = start.Dot(travel);
        double closest = speed > 1.e-12 ? saturate(-dot / speed) : 0.;
        if ((start + travel * closest).GetSquaredLength() >= 1.)
            continue;
        double c = start.GetSquaredLength() - 1.;
        double at = c > 0. && speed > 1.e-12
                        ? saturate((-dot - std::sqrt(std::max(0., dot * dot - speed * c))) / speed)
                        : 0.;
        V hit = start + travel * at;
        V n = hit.GetSquaredLength() > 1.e-12 ? unit(hit) : V{0., 1., 0.};
        double slope = (span.b.y - span.a.y + span.sag(w) * (8. * (a + (b - a) * at) - 4.)) * inv;
        V gradient = span.out * (n.x * rx) + (V{0., 1., 0.} - axis * slope) * (n.y * ry);
        double norm = length(gradient);
        double depth = (1. - n.Dot(end)) / norm;
        if (depth > result.depth)
            result = {gradient / norm, depth};
    }
    return result;
}
int districtCharger(V p, V& centre) {
    if (p.y < 7.0)
        return -1;
    auto& area = page(p.x, p.z);
    if (!area.city)
        return -1;
    int bin = area.bucket(p.x, p.z);
    auto b = area.city->at(bin);
    if (!b)
        return -1;
    V origin = area.city->origin(bin);
    double nearest = 10.6 * 10.6;
    int id = -1;
    for (int n = 0; n < 4; ++n) {
        auto& plot = b->plots[n];
        if (plot.storeys < 2 || p.y < plot.altitude * .25 + 6.)
            continue;
        auto lot = b->lot(origin, n);
        double dz = p.y - lot.base.y - lot.size.y;
        if (dz < -.25 || dz > 19. || !RoofDock::candidate(lot))
            continue;
        RoofDock dock(lot, structure(lot));
        if (dock.id < 0)
            continue;
        V point = lot.base + dock.deck;
        double range = d2(p, point);
        if (range > nearest)
            continue;
        nearest = range;
        id = dock.id;
        centre = point;
    }
    return id;
}
bool inNewStreetFixture(V p, double radius, const Fleet* fleet) {
    auto& area = page(p.x, p.z);
    if (!area.city)
        return false;
    int bin = area.bucket(p.x, p.z);
    auto block = area.city->at(bin);
    if (!block)
        return area.city->park(bin) && Parkland(*area.city, bin).probe(p, radius, false, -1.e6) > p.y;
    auto origin = area.city->origin(bin);
    // Check the actual solid, not just the outline of a newly occupied
    // lot. Pavements, courtyards and landings on the roof remain valid.
    if (area.city->added(bin) &&
        (districtObstacle(p + V{0., .005, 0.}, 0., fleet) || p.y + .32 < earthFloor(p.x, p.z)))
        return true;
    if (area.city->garden(bin)) {
        const Pocket square(*area.city, *block);
        if (square.probe(p, radius, false, -1.e6) > p.y ||
            (square.covers(p) && earthFloor(p.x, p.z) > p.y + .32))
            return true;
    }
    if (poleTop(*area.city, *block, p, radius, false, -1.e6) > p.y)
        return true;
    double best = -1.e6;
    for (int n = 0; n < 4; ++n) {
        auto& plot = block->plots[n];
        if (!plot.storeys)
            continue;
        if ((plot.storeys >= 2 || plot.layer == 2 || plot.layer == 3) && p.y > plot.altitude * .25 + 4.) {
            auto roof = block->lot(origin, n);
            V delta = p - roof.base;
            if (plot.highOffice() && delta.y <= roof.size.y + 5.14 &&
                FittingContact::outside(delta, plot) <= 0. && districtObstacle(p + V{0., .005, 0.}, 0., fleet))
                return true;
            if (delta.y >= roof.size.y - .01 && delta.y < roof.size.y + 5. && RoofPlant::flatRoof(roof)) {
                double above = RoofPlant::obstacle(roof, structure(roof), delta, radius);
                if (above > 0. && delta.y + .001 < roof.size.y + above)
                    return true;
            }
        }
        if (plot.storeys > 4)
            continue;
        parkedContact(best, *area.city, *block, n, origin, p, radius, false, fleet);
        if (best > p.y)
            return true;
        if (plot.storeys == 1)
            continue;
        auto lot = block->lot(origin, n);
        V q = p - lot.base;
        if (RoofFrame::isRow(lot) && q.y >= lot.size.y - 2.082 && FittingContact::outside(q, plot) <= 0. &&
            q.y < roofHeight(lot, q.x, q.z) - .01)
            return true;
        // A legitimate landing close to an overhang must survive a reload.
        // Test the centre inside rigid hardware, not rotor tip clearance.
        if (q.y > 1.83 && FittingContact::outside(q, plot) <= 1.36) {
            FittingContact::test<false>(best, *area.city, *block, plot, lot, q, 0., false);
            if (best > p.y)
                return true;
        }
    }
    return false;
}
bool districtObstacle(V p, double r, const Fleet* fleet) {
    return probe(p, r, false, fleet) > -1.e5;
}
double bridgeCeiling(V p, double radius) {
    return probe<true>(p, radius, false);
}
double districtSupport(V p, const Fleet* fleet) {
    return probe(p, 0., true, fleet);
}
} // namespace tide

namespace tide {
namespace {
struct LocalName {
    const char* ascii;
    const char* local;
};
constexpr LocalName translations[] = {{"Shanghai", "上海"},
                                      {"Maanshan", "马鞍山"},
                                      {"Pune", "浦那"},
                                      {"Mumbai", "孟买"},
                                      {"Wuhu", "芜湖"},
                                      {"Xuanzhou", "宣州"},
                                      {"Taizhou", "泰州"},
                                      {"Tongling", "铜陵"},
                                      {"New York", "纽约"},
                                      {"Tokyo", "东京"},
                                      {"Paris", "巴黎"},
                                      {"Sydney", "悉尼"},
                                      {"Beijing", "北京"},
                                      {"Shenzhen", "深圳"},
                                      {"Guangzhou", "广州"},
                                      {"Hangzhou", "杭州"},
                                      {"Nanjing", "南京"},
                                      {"Ningbo", "宁波"},
                                      {"Chengdu", "成都"},
                                      {"Changsha", "长沙"},
                                      {"Chongqing", "重庆"},
                                      {"Tianjin", "天津"},
                                      {"Hong Kong", "香港"},
                                      {"Wuhan", "武汉"},
                                      {"Xian", "西安"},
                                      {"Lhasa", "拉萨"},
                                      {"Harbin", "哈尔滨"},
                                      {"Suzhou", "苏州"},
                                      {"Xiamen", "厦门"},
                                      {"Qingdao", "青岛"},
                                      {"Dalian", "大连"},
                                      {"Wuxi", "无锡"},
                                      {"London", "伦敦"},
                                      {"Vienna", "维也纳"},
                                      {"San Francisco", "旧金山"},
                                      {"Los Angeles", "洛杉矶"},
                                      {"Rome", "罗马"},
                                      {"Cairo", "开罗"},
                                      {"Moscow", "莫斯科"},
                                      {"Berlin", "柏林"},
                                      {"Amsterdam", "阿姆斯特丹"},
                                      {"Singapore", "新加坡"},
                                      {"Osaka", "大阪"},
                                      {"Seoul", "首尔"},
                                      {"Cape Town", "开普敦"},
                                      {"Bangkok", "曼谷"},
                                      {"New Delhi", "新德里"},
                                      {"Melbourne", "墨尔本"},
                                      {"Madrid", "马德里"},
                                      {"Vancouver", "温哥华"},
                                      {"Toronto", "多伦多"},
                                      {"Istanbul", "伊斯坦布尔"},
                                      {"Hong Kong SAR", "香港"},
                                      {"Yokohama", "横滨"},
                                      {"Kawasaki", "川崎"},
                                      {"Lisbon", "里斯本"},
                                      {"Setubal", "塞图巴尔"},
                                      {"Rotterdam", "鹿特丹"},
                                      {"Leipzig", "莱比锡"},
                                      {"Rouen", "鲁昂"},
                                      {"Lille", "里尔"},
                                      {"Alexandria", "亚历山大"},
                                      {"Incheon", "仁川"},
                                      {"Turin", "都灵"},
                                      {"Milan", "米兰"},
                                      {"San Diego", "圣迭戈"},
                                      {"Newcastle", "纽卡斯尔"},
                                      {"Zhuhai", "珠海"},
                                      {"Oxford", "牛津"},
                                      {"Taipei", "台北"},
                                      {"Hsinchu", "新竹"},
                                      {"Taichung", "台中"},
                                      {"Nantong", "南通"},
                                      {"Changzhou", "常州"},
                                      {"Huzhou", "湖州"},
                                      {"Jiaxing", "嘉兴"},
                                      {"Shaoxing", "绍兴"},
                                      {"Yangzhou", "扬州"},
                                      {"Zhenjiang", "镇江"},
                                      {"Yancheng", "盐城"},
                                      {"Jinhua", "金华"},
                                      {"Hefei", "合肥"}};
std::string normalise(std::string input) {
    for (auto& ch : input)
        if (ch >= 'A' && ch <= 'Z')
            ch += 'a' - 'A';
    input.erase(
        std::remove_if(input.begin(), input.end(), [](char c) { return c == ' ' || c == '-' || c == 39; }),
        input.end());
    return input;
}
} // namespace
std::string placeName(const TownSite& p) {
    for (auto q : translations)
        if (p.name == q.ascii)
            return q.local;
    return p.name;
}
std::string townLabel(const Town& t) {
    if (!t.exists())
        return {};
    if (t.place >= 0)
        return placeName(index.places[t.place]);
    if (t.roadside)
        return "乡镇 " + std::to_string(1000 + t.seed % 9000);
    if (!t.i && !t.j)
        return "北岸";
    if (!t.i && t.j == 1)
        return "南浦";
    if (std::abs(t.p.x) < 27000. && std::abs(t.p.z) < 27000.) {
        const char* start[] = {"西", "临", "东", "石", "沙", "南", "青", "上",
                               "松", "北", "长", "龙", "盐", "金", "新", "白"};
        const char* end[] = {"浦", "湾", "桥", "浜", "港", "河", "镇", "山",
                             "洲", "岗", "里", "渡", "村", "塘", "溪", "田"};
        return std::string(start[(t.seed >> 10) & 15]) + end[(t.seed >> 18) & 15];
    }
    return {};
}
std::string regionLabel(V p) {
    const Town* nearest = nullptr;
    double gap = 1.e9;
    const auto& area = page(p.x, p.z);
    for (const auto& t : area.towns) {
        V relative = t.local(p);
        double extent = residential(t) ? fringeWidth + std::clamp(relative.y * 2.8, 0., 610.) : 148.;
        double distance = terrace(t, relative);
        if (distance < extent && distance < gap) {
            gap = distance;
            nearest = &t;
        }
    }
    if (nearest && nearest->place >= 0)
        return townLabel(*nearest);
    // Outside the core keep the city name while walking a mapped block
    // or its street. A blank field in the same 3 km page stays anonymous.
    if (area.city && area.city->place >= 0 && area.city->index[area.bucket(p.x, p.z)])
        return placeName(index.places[area.city->place]);
    return nearest ? townLabel(*nearest) : std::string{};
}
const std::vector<int>& matchPlace(const std::string& query) {
    struct Results {
        std::string key;
        std::vector<int> list;
        size_t count = 0;
    };
    thread_local Results prev;
    if (prev.count == index.places.size() && prev.key == query)
        return prev.list;
    prev = {query, {}, index.places.size()};
    std::string wanted = normalise(query);
    std::string translated;
    for (auto q : translations)
        if (q.local == query) {
            translated = normalise(q.ascii);
            break;
        }
    std::vector<std::pair<int, int>> found;
    for (size_t i = 0; i < index.places.size(); ++i) {
        const auto& city = index.places[i];
        std::string name = normalise(city.name);
        if (name.empty())
            continue;
        auto pos = name.find(translated.empty() ? wanted : translated);
        if (pos == std::string::npos)
            continue;
        int score = (pos == 0 ? 100 : 0) + (name == wanted || name == translated ? 500 : 0) + city.rank * 3;
        found.emplace_back(-score, int(i));
    }
    auto n = std::min<size_t>(found.size(), 5);
    std::partial_sort(found.begin(), found.begin() + n, found.end());
    for (size_t i = 0; i < n; ++i)
        prev.list.push_back(found[i].second);
    return prev.list;
}
} // namespace tide
