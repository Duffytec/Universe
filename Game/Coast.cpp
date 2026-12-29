#include "Coast.h"
#include "Districts.h"
#include "Uplands.h"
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
        void read(std::istream& input) {
            std::array<uint8_t, groups / 4> keys;
            if (!input.read(reinterpret_cast<char*>(keys.data()), keys.size()))
                throw std::runtime_error("Truncated shoreline index");
            int size = 2;
            for (int k = 0; k < groups; ++k) {
                int mode = (keys[k >> 2] >> ((k & 3) * 2)) & 3;
                if (mode == 3)
                    throw std::runtime_error("Bad shoreline index");
                tiles[k] = uint16_t(mode < 2 ? mode : size++);
            }
            bits.resize(size);
            bits[1] = ~uint64_t(0);
            if (!input.read(reinterpret_cast<char*>(bits.data() + 2), size_t(size - 2) * 8))
                throw std::runtime_error("Truncated shoreline");
        }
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
        Uplands uplands;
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
struct Lowlands {
    static constexpr int scale = 448;
    static constexpr double width = 32768., fringe = 49600.;
    struct Area {
        V p;
        TidalMap::Shore mask;
    };
    std::vector<Area> plains;
    std::unordered_map<uint64_t, std::vector<uint16_t>> nearby;
    // Hottest queries (heightfield generation, roads and vegetation)
    // usually touch only one or two of the same 32 km squares.
    const std::vector<uint16_t>* cell(double x, double z) const {
        struct Last {
            uint64_t key = 0;
            const std::vector<uint16_t>* indices = nullptr;
            bool known = false;
        };
        thread_local std::array<Last, 16> cache;
        int i = int(floor(x / width)), j = int(floor(z / width));
        auto k = cellKey(i, j);
        auto& q = cache[(i & 3) + 4 * (j & 3)];
        if (!q.known || q.key != k) {
            auto it = nearby.find(k);
            q = {k, it == nearby.end() ? nullptr : &it->second, true};
        }
        return q.indices;
    }
    void load(const std::filesystem::path& root, const TidalMap& details) {
        std::ifstream in(root / "lowlands.bin", std::ios::binary);
        if (!in)
            return;
        auto issue = "Damaged plains survey";
        char tag[8];
        uint32_t count = 0, spacing = 0;
        if (!in.read(tag, 8) || std::memcmp(tag, "FTDELTA1", 8) ||
            !in.read(reinterpret_cast<char*>(&count), 4) || !in.read(reinterpret_cast<char*>(&spacing), 4) ||
            count != details.water.size() || spacing != scale)
            throw std::runtime_error(issue);
        plains.resize(count);
        auto& places = townSites();
        for (uint32_t i = 0; i < count; ++i) {
            uint16_t id = 0;
            if (!in.read(reinterpret_cast<char*>(&id), 2) || id >= places.size() || places[id].field < 0 ||
                details.patches[places[id].field].shore != int(i))
                throw std::runtime_error(issue);
            auto& area = plains[i];
            area.p = places[id].pos;
            area.mask.read(in);
            for (int z = int(floor((area.p.z - fringe) / width)); z <= int(floor((area.p.z + fringe) / width));
                 ++z)
                for (int x = int(floor((area.p.x - fringe) / width));
                     x <= int(floor((area.p.x + fringe) / width)); ++x)
                    nearby[cellKey(x, z)].push_back(uint16_t(i));
        }
        if (in.peek() != std::char_traits<char>::eof())
            throw std::runtime_error(issue);
    }
    // Blend envelopes use the same local metres as the source resampling.
    // Very close to town the higher resolution water chart takes precedence.
    double apply(double x, double z, double height, double local, double finer) const {
        if (plains.empty() || height > 23. || height < -56. || finer >= .9999)
            return height;
        auto list = cell(x, z);
        if (!list)
            return height;
        double total = 0., amount = 0.;
        for (auto i : *list) {
            const auto& a = plains[i];
            double dx = x - a.p.x, dz = z - a.p.z;
            double d = std::max(std::abs(dx), std::abs(dz));
            if (d >= fringe)
                continue;
            double weight = 1. - smooth((d - 41700.) / (fringe - 41700.));
            amount += a.mask.amount(dx / scale + 111.5, dz / scale + 111.5) * weight;
            total += weight;
        }
        if (total <= 0.)
            return height;
        double presence = std::min(1., total) * (1. - smooth((finer - .46) / .54));
        // Handle low-lying farms and dyked urban land while keeping open
        // estuaries wet. No change to mountain lakes or deep ocean basins.
        double land = std::max(height, 2.85 + std::clamp(local * .196, -1.12, 2.23));
        double sea = std::min(height, -4.17 + std::clamp(local * .14, -1.55, 1.16));
        double blend = smooth((amount / total - .19) / .62);
        double fill = (land - height) * smooth((height + 56.) / 41.);
        double cut = (sea - height) * smooth((23. - height) / 15.);
        return height + presence * (fill * (1. - blend) + cut * blend);
    }
} lowlands;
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
            q.shore = int(next.water.size());
            next.water.emplace_back().read(f);
        }
        for (int v = int(floor((q.p.z - support) / chart)); v <= int(floor((q.p.z + support) / chart)); ++v)
            for (int u = int(floor((q.p.x - support) / chart)); u <= int(floor((q.p.x + support) / chart)); ++u)
                next.cells[cellKey(u, v)].emplace_back(uint16_t(i));
    }
    if (next.water.size() != wet || f.peek() != std::char_traits<char>::eof())
        throw std::runtime_error(issue);
    std::ifstream hills(root / "uplands.bin", std::ios::binary);
    uint32_t records = 0;
    hills.read(tag, 8);
    hills.read(reinterpret_cast<char*>(&records), 4);
    if (!hills || std::memcmp(tag, "FTRIDGE1", 8) || !records || records != count)
        throw std::runtime_error("Incompatible uplands data");
    int last = -1;
    for (uint32_t i = 0; i < records; ++i) {
        uint16_t id = 0;
        hills.read(reinterpret_cast<char*>(&id), 2);
        if (!hills || id >= places.size() || places[id].field <= last || places[id].field >= int(count))
            throw std::runtime_error("Wrong uplands place");
        last = places[id].field;
        next.patches[last].uplands.read(hills);
    }
    if (hills.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Trailing uplands data");
    lowlands.load(root, next);
    world = std::move(next);
}

CoastalSample coastalSurvey(double x, double z) {
    CoastalSample s;
    if (world.patches.empty())
        return s;
    auto ids = chartAt(x, z);
    if (!ids)
        return s;
    double weight = 0., wet = 0., sampled = 0.;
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
        double fine;
        double elev = q.uplands.sample(east, south, q.height(u, v), fine);
        // A neighbouring chart can still supply the shoreline even where
        // its terrain has already blended to the coarse halo.
        double overlap = w * (.16 + .84 * fine);
        sampled += overlap;
        s.elevation += overlap * elev;
        // A full-strength urban chart is not diluted by a neighbour's coarse halo.
        s.detail = std::max(s.detail, w * fine);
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
    if (weight > 0.) {
        s.elevation /= sampled;
    }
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
        return lowlands.apply(x, z, h, local, 0.);
    double a = q.elevation;
    // Leave the fine-scale surface texture but do not add a second ridge.
    local *= 1. - .76 * q.detail;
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
    // Across the outer longitude cells the coarse land pixel can be
    // hundreds of metres above a mapped channel. Give the shore priority
    // while it is reliable and fade back to the world DEM at its rim.
    double priority = smooth((q.mapped - .21) / .51) * smooth((24. - a) / 14.);
    double value = h + (level - h) * (q.strength + priority * (1. - q.strength));
    return lowlands.apply(x, z, value, local, q.mapped);
}
} // namespace tide
