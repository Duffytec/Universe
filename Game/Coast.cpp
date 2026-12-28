#include "Coast.h"
#include "Districts.h"
#include <fstream>
#include <cstring>
#include <stdexcept>
#include <unordered_map>

namespace tide {
namespace {
constexpr int span = 17, side = 224, across = side / 8, groups = across * across;
constexpr double pitch = 80., chart = 8192., support = 14500.;
constexpr double minute = sphereM * pi / 10800.;
struct TidalMap {
    struct Shore {
        std::array<uint16_t, groups> tiles;
        std::vector<uint64_t> bits;
        unsigned wet(int u, int v) const {
            unsigned which = tiles[(v >> 3) * across + (u >> 3)];
            return unsigned((bits[which] >> ((u & 7) + ((v & 7) << 3))) & 1);
        }
        double amount(double u, double v) const {
            int i = int(u), j = int(v);
            int k = tiles[(j >> 3) * across + (i >> 3)];
            if (k < 2 && (i & 7) != 7 && (j & 7) != 7)
                return k;
            return ((1. - (u - i)) * wet(i, j) + (u - i) * wet(i + 1, j)) * (1. - (v - j)) +
                   ((1. - (u - i)) * wet(i, j + 1) + (u - i) * wet(i + 1, j + 1)) * (v - j);
        }
    };
    struct Patch {
        V p, dx, dz;
        double baseX, baseZ, lonScale;
        int shore = -1;
        std::array<int8_t, span * span> elevation;
        double at(int i, int j) const {
            int v = elevation[span * j + i];
            return .75 * v * std::abs(v);
        }
        double height(double u, double v) const {
            int i = int(u), j = int(v);
            return ((1. - (u - i)) * at(i, j) + (u - i) * at(i + 1, j)) * (1. - (v - j)) +
                   ((1. - (u - i)) * at(i, j + 1) + (u - i) * at(i + 1, j + 1)) * (v - j);
        }
    };
    std::vector<Patch> patches;
    std::vector<Shore> water;
    std::unordered_map<uint64_t, std::vector<uint16_t>> cells;
};
TidalMap world;
uint64_t cellKey(int i, int j) {
    return (uint64_t(uint32_t(i)) << 32) | uint32_t(j);
}
const std::vector<uint16_t>* chartAt(double x, double z) {
    struct Cell {
        uint64_t key = 0;
        const std::vector<uint16_t>* ids = nullptr;
        bool used = false;
    };
    thread_local std::array<Cell, 16> cache;
    int i = int(floor(x / chart)), j = int(floor(z / chart));
    auto key = cellKey(i, j);
    auto& c = cache[(i & 3) + 4 * (j & 3)];
    if (!c.used || c.key != key) {
        auto it = world.cells.find(key);
        c = {key, it == world.cells.end() ? nullptr : &it->second, true};
    }
    return c.ids;
}
} // namespace

void loadCoast(const std::filesystem::path& root) {
    std::ifstream f(root / "tidal.bin", std::ios::binary);
    constexpr char issue[] = "Damaged coastal survey data";
    auto read = [&](void* p, size_t n) {
        if (!f.read(static_cast<char*>(p), std::streamsize(n)))
            throw std::runtime_error(issue);
    };
    char tag[8];
    uint32_t count, wet;
    read(tag, 8);
    read(&count, 4);
    read(&wet, 4);
    auto& places = townSites();
    if (std::memcmp(tag, "FTBANK01", 8) || count > places.size() || count > 5000 || wet > count ||
        size_t(count) !=
            size_t(std::count_if(places.begin(), places.end(), [](auto& p) { return p.field >= 0; })))
        throw std::runtime_error(issue);
    TidalMap next;
    next.patches.resize(count);
    next.water.reserve(wet);
    for (uint32_t i = 0; i < count; ++i) {
        uint16_t id;
        uint8_t flag;
        read(&id, 2);
        read(&flag, 1);
        if (id >= places.size() || places[id].field != int(i) || flag > 1)
            throw std::runtime_error(issue);
        auto& q = next.patches[i];
        auto& t = places[id];
        q.p = t.pos;
        // Derivative of the local equidistant plane at the place. Two short
        // probes per location replace spherical trig in the terrain loop.
        auto delta = [&](V offset) {
            auto g = geography(q.p + offset);
            return V{wrap(g.lon - t.location.lon) * cos(t.location.lat), 0., t.location.lat - g.lat} *
                   (sphereM / 100.);
        };
        q.dx = delta({100., 0., 0.});
        q.dz = delta({0., 0., 100.});
        double x = (180. + t.location.lon * 180. / pi) * 60.;
        double y = (90. - t.location.lat * 180. / pi) * 60.;
        q.lonScale = 1. / (minute * std::max(.05, cos(t.location.lat)));
        q.baseX = 7.5 + x - floor(x);
        q.baseZ = 7.5 + y - floor(y);
        read(q.elevation.data(), span * span);
        if (flag) {
            std::array<uint8_t, groups / 4> keys;
            read(keys.data(), keys.size());
            q.shore = int(next.water.size());
            auto& detail = next.water.emplace_back();
            int size = 2;
            for (int k = 0; k < groups; ++k) {
                int mode = (keys[k >> 2] >> ((k & 3) * 2)) & 3;
                if (mode == 3)
                    throw std::runtime_error(issue);
                detail.tiles[k] = uint16_t(mode < 2 ? mode : size++);
            }
            detail.bits.resize(size);
            detail.bits[1] = ~uint64_t(0);
            read(detail.bits.data() + 2, size_t(size - 2) * 8);
        }
        for (int v = int(floor((q.p.z - support) / chart)); v <= int(floor((q.p.z + support) / chart)); ++v)
            for (int u = int(floor((q.p.x - support) / chart)); u <= int(floor((q.p.x + support) / chart)); ++u)
                next.cells[cellKey(u, v)].emplace_back(uint16_t(i));
    }
    if (next.water.size() != wet || f.peek() != std::char_traits<char>::eof())
        throw std::runtime_error(issue);
    world = std::move(next);
}

CoastalSample coastalSurvey(double x, double z) {
    CoastalSample s;
    if (world.patches.empty())
        return s;
    auto ids = chartAt(x, z);
    if (!ids)
        return s;
    double weight = 0., wet = 0.;
    for (auto i : *ids) {
        auto& q = world.patches[i];
        double dx = x - q.p.x, dz = z - q.p.z;
        double r = std::max(std::abs(dx), std::abs(dz));
        if (r >= support)
            continue;
        double east = q.dx.x * dx + q.dz.x * dz, south = q.dx.z * dx + q.dz.z * dz;
        double u = q.baseX + east * q.lonScale, v = q.baseZ + south / minute;
        double rim = std::max(std::abs(u - 8.), std::abs(v - 8.));
        if (rim >= 7.99)
            continue;
        double w = (1. - smooth((rim - 4.1) / 3.89)) * (1. - smooth((r - 11400.) / 3100.));
        s.elevation += w * q.height(u, v);
        weight += w;
        if (q.shore < 0)
            continue;
        double d = std::max(std::abs(east), std::abs(south));
        if (d >= 8880.)
            continue;
        double t = w * (1. - smooth((d - 6940.) / 1940.));
        s.water += t * world.water[q.shore].amount(east / pitch + 111.5, south / pitch + 111.5);
        wet += t;
    }
    if (weight > 0.)
        s.elevation /= weight;
    if (wet > 0.)
        s.water /= wet;
    s.strength = std::min(1., weight);
    s.mapped = std::min(1., wet);
    return s;
}
double coastalGround(double x, double z, double mean, double local) {
    auto q = coastalSurvey(x, z);
    double h = mean - 2. + local;
    if (q.strength <= 0.)
        return h;
    double a = q.elevation;
    double crags = smooth((std::abs(a) - 20.) / 164.);
    double level = a - 2. + std::clamp(local, -4. - 55. * crags, 5. + 55. * crags) * (.32 + .68 * crags);
    // Sea level and the DEM datum need not coincide. Restore dry coastal
    // terraces, including low basins, without lowering a mountain lake to sea.
    if (q.mapped > 0.) {
        double water = smooth((q.water - .21) / .58);
        double dry = std::max(level, 2.39 + std::clamp(local * .095, -1.73, 2.24));
        double bottom = std::min(level, -4.73 + .65 * std::clamp(local, -2., 2.));
        double tide = smooth((37. - level) / 24.);
        // Gradual bathymetry avoids an artificial wall along steep coasts.
        bottom = std::max(bottom, -7. - smooth((q.water - .67) / .33) * std::max(0., -level));
        level += q.mapped * (dry + (bottom - dry) * water * tide - level);
    }
    return h + (level - h) * q.strength;
}
} // namespace tide
