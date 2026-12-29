#include "Landscape.h"
#include "BlockTexture.h"
#include "Forecourt.h"
#include "Practice.h"
#include "World.h"
#include <fstream>
#include <iostream>
#include <map>
#include <chrono>
#include <stdexcept>
using namespace tide;
namespace {
void require(bool ok, const std::string& what) {
    if (!ok)
        throw std::runtime_error(what);
}
void surfaces(const std::filesystem::path& data) {
    const auto path = data / "soil.bin";
    require(std::filesystem::file_size(path) < 3700000, "ground material budget");
    std::ifstream in(path, std::ios::binary);
    char tag[8];
    require(in.read(tag, 8) && std::string(tag, 8) == "FTSOIL02", "ground header");
    constexpr int layers = 7;
    std::vector<uint8_t> blocks, rgb;
    for (int channel = 0; channel < 2; ++channel)
        for (int side = 512; side; side /= 2) {
            int pitch = std::max(4, side);
            blocks.resize(pitch * pitch * layers / (channel == 0 ? 2 : 1));
            require(bool(in.read(reinterpret_cast<char*>(blocks.data()), std::streamsize(blocks.size()))),
                    "missing ground mip");
            if (channel)
                continue;
            unpackBlocks(rgb, blocks.data(), side, layers);
            require(rgb.size() == size_t(side) * side * layers * 3, "expanded BC1 dimensions");
            if (side != 512)
                continue;
            const int pixels = side * side * 3;
            for (int material = 0; material < layers; ++material) {
                uint64_t sum = 0, squares = 0;
                for (int i = 0; i < pixels; ++i) {
                    int c = rgb[pixels * material + i];
                    sum += c;
                    squares += c * c;
                }
                double mean = double(sum) / pixels;
                require(mean > 99. && mean < 116. && squares / double(pixels) > mean * mean + 30.,
                        "missing or uncalibrated scan");
            }
        }
    require(in.peek() == std::char_traits<char>::eof(), "extra surface data");
    uint8_t gray[8] = {0x28, 0x42, 0, 0, 0xe4};
    unpackBlocks(rgb, gray, 4, 1);
    require(rgb[0] == 66 && rgb[1] == 69 && rgb[2] == 66 && rgb[3] == 0 && rgb[6] == 44 && rgb[9] == 22,
            "BC1 endpoint expansion");
}
void clearances() {
    size_t total = 0, bushes = 0;
    double error = 0.;
    for (Exercise example :
         {Exercise::DockFlight, Exercise::PortRoad, Exercise::Mooring, Exercise::HarbourWalk, Exercise::Bay,
          Exercise::Bends, Exercise::Verge, Exercise::Parks, Exercise::FirstLight, Exercise::Prairie,
          Exercise::Forest, Exercise::Dunes, Exercise::Summit, Exercise::Foothills, Exercise::Boulevard}) {
        Game g;
        startExercise(g, example);
        V eye = g.active().pos;
        const size_t previous = total, nearby = bushes;
        size_t ram = 0;
        for (int i = -4; i < 4; ++i)
            for (int j = -4; j < 4; ++j) {
                int x = (int(floor(eye.x / 32.)) + i) * 32, z = (int(floor(eye.z / 32.)) + j) * 32;
                Landscape::Tile tile;
                tile.origin = {x, z, 2};
                Landscape::build(tile);
                for (auto& q : tile.grass) {
                    ++total;
                    require(q.x < 32000 && q.z < 32000 && q.cm > 0 && (q.kind == 2 || q.species() == 3),
                            "invalid tuft");
                    V p(x + q.x * .001, q.y, z + q.z * .001);
                    require(!hardstanding(p, .53) && !roadSample(p).paved(2.41), "shoot on pavement");
                    if (q.kind == 2)
                        ++bushes;
                    error = std::max(error, std::abs(p.y - earthFloor(p.x, p.z)));
                }
                ram += tile.grass.capacity() * sizeof(Landscape::GroundCover);
                for (auto& prop : tile.props)
                    require(!hardstanding(prop.p, .5), "wild prop on a paved court");
            }
        require(ram < 1100000, "near ground cover budget");
        if (example == Exercise::Prairie)
            require(total > previous + 3000, "grass suppressed by low canopy");
        if (example == Exercise::Forest)
            require(bushes > nearby + 500, "missing understorey");
        if (example == Exercise::Summit || example == Exercise::Dunes)
            require(total == previous, "grass above the snow line or in the Sahara");
    }
    std::cout << total << " rooted plants, " << bushes << " shrubs, maximum contact error " << error << " m\n";
    require(error < .0009, "root off terrain");
}
void lawns(bool full) {
    size_t managed = 0, sites = 0, maxBytes = 0;
    double error = 0.;
    // Exercise four cardinal path rotations, paving on slopes and vertices
    // close to a half-metre rounding boundary in the yard atlas.
    constexpr unsigned visits[]{2, 10, 18, 25, 48, 81, 128, 303, 341, 461, 530};
    const int starts = full ? 1280 : int(std::size(visits));
    for (int i = 0; i < starts; ++i) {
        Game g;
        unsigned visit = full ? unsigned(i) : visits[i];
        startExercise(g, Exercise::Backstreet, visit);
        auto eye = g.active().pos;
        size_t before = managed;
        size_t bytes = 0;
        for (int z = -1; z <= 1; z++)
            for (int x = -1; x <= 1; x++) {
                Landscape::Tile t;
                t.origin = {(int(std::floor(eye.x / 32.)) + x) * 32, (int(std::floor(eye.z / 32.)) + z) * 32,
                            2};
                Landscape::build(t);
                bytes += t.grass.capacity() * sizeof(Landscape::GroundCover);
                for (auto& tuft : t.grass) {
                    if (tuft.kind < 4)
                        continue;
                    require(tuft.species() == 3 && tuft.variety() > 3.f && tuft.variety() < 4.f,
                            "lawn mesh or dryness code");
                    V p{t.origin.x + .001 * tuft.x, tuft.y, t.origin.z + .001 * tuft.z};
                    require(!hardstanding(p, .53) && !roadSample(p).paved(2.41), "lawn covers hard surface");
                    error = std::max(error, std::abs(p.y - earthFloor(p.x, p.z)));
                    ++managed;
                }
            }
        sites += managed > before;
        maxBytes = std::max(maxBytes, bytes);
    }
    require(sites > size_t(starts) / 2 && managed > size_t(starts) * 64 && error < .0009,
            "missing or floating lawn");
    require(maxBytes <= 144 * 1024, "nine-tile plant budget");
    std::cout << sites << " landscaped starts of " << starts << ", " << managed << " lawn clumps, " << maxBytes
              << " peak bytes per nine tiles and " << error << " m maximum root error\n";
}
void atlas(std::filesystem::path data) {
    // Explicitly exercise the non-S3TC path, including both BC3 endpoint
    // modes. An alpha selector is three bits even across byte boundaries.
    std::array<uint8_t, 32> block{};
    for (int i = 0; i < 2; i++) {
        auto* p = block.data() + i * 16;
        p[0] = i ? 16 : 190;
        p[1] = i ? 116 : 50;
        uint64_t mask = 0;
        for (int k = 0; k < 16; k++)
            mask |= uint64_t(k % 8) << (k * 3);
        for (int k = 0; k < 6; k++)
            p[k + 2] = uint8_t(mask >> (8 * k));
        p[11] = 248;
        for (int k = 0; k < 4; k++)
            p[k + 12] = 0xff;
    }
    std::vector<uint8_t> pixels;
    unpackBlocks<true>(pixels, block.data(), 4, 2);
    const int expected[] = {190, 50, 170, 150, 130, 110, 90, 70, 16, 116, 36, 56, 76, 96, 0, 255};
    for (int i = 0; i < 32; i++) {
        require(pixels[i * 4] == 170 && !pixels[i * 4 + 1] && !pixels[i * 4 + 2], "BC3 four-colour mode");
        require(pixels[i * 4 + 3] == expected[(i / 16) * 8 + i % 8], "BC3 opacity");
    }
    const auto path = data / "grove.bin";
    require(std::filesystem::file_size(path) < 5200000, "vegetation disk budget");
    std::ifstream f(path, std::ios::binary);
    char header[8];
    require(f.read(header, 8) && std::string(header, 8) == "FTTREE02", "tree header");
    for (int i = 0; i < 4; ++i) {
        uint32_t counts[2];
        f.read((char*)counts, 8);
        require(counts[0] > 0 && counts[0] < 65536 && counts[1] > 0 && counts[1] <= 60000, "mesh bounds");
        f.seekg(16 * counts[0] + 2 * counts[1], std::ios::cur);
    }
    std::array<uint8_t, 63 * 4> rect{};
    f.read((char*)rect.data(), rect.size());
    size_t area = 0, total = 0;
    for (int k = 0; k < 2; ++k) {
        int layers = k ? 63 : 5;
        for (int side = k ? 192 : 512; side; side >>= 1) {
            int pitch = (side + 3) & ~3;
            std::vector<uint8_t> packed(pitch * pitch * layers);
            total += packed.size();
            require(bool(f.read((char*)packed.data(), std::streamsize(packed.size()))), "short BC3 texture");
            unpackBlocks<true>(pixels, packed.data(), side, layers);
            require(pixels.size() == size_t(side) * side * layers * 4, "decoded size");
            if (!k || side != 192)
                continue;
            for (int j = 0; j < layers; ++j) {
                auto q = rect.data() + j * 4;
                require(q[0] < q[2] && q[1] < q[3] && q[2] <= 192 && q[3] <= 192, "crop rectangle");
                area += (q[2] - q[0]) * (q[3] - q[1]);
                int count = 0;
                for (int y = 0; y < side; ++y)
                    for (int x = 0; x < side; ++x) {
                        if (pixels[((j * side + y) * side + x) * 4 + 3] < 67)
                            continue;
                        require(x >= q[0] && y >= q[1] && x < q[2] && y < q[3], "cropped foliage");
                        count++;
                    }
                require(count > 900 && count < side * side * .89, "empty or saturated foliage");
            }
        }
    }
    double areaRatio = double(area) / (63. * 192. * 192.);
    std::cout << total << " BC3 texture bytes across all levels, mean trimmed area " << areaRatio << "\n";
    require(f.peek() == std::char_traits<char>::eof() && total < 4900000 && areaRatio < .69,
            "forest atlas budget");
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 2 && (argc != 3 || std::string(argv[2]) != "--all"))
        return 1;
    atlas(argv[1]);
    surfaces(argv[1]);
    loadRelief(argv[1]);
    loadLunarStates(argv[1]);
    clearances();
    lawns(argc == 3);
    auto rainforest = groundPoint({-60. * pi / 180., -4. * pi / 180.});
    auto desert = groundPoint({14. * pi / 180., 24. * pi / 180.});
    auto snow = groundPoint({86.925 * pi / 180., 27.989 * pi / 180.});
    auto sea = groundPoint({-142. * pi / 180., -10. * pi / 180.});
    Landscape view;
    for (auto p : {rainforest, desert, snow, sea}) {
        size_t groups = 0, bytes = 0, near = 0, far = 0;
        auto start = std::chrono::steady_clock::now();
        view.update(p, [](int, const auto&) {});
        double previous = -1.;
        for (int id : view.active) {
            double distance = flat(view.anchor, view.cache[id].centre);
            require(distance >= previous, "wrong visibility order");
            previous = distance;
            const auto& tile = view.cache[id];
            size_t n = tile.forest.size();
            auto a = tile.origin;
            if (!n)
                continue;
            require(a.step >= 4 && a.step <= 64, "stand ring boundaries");
            require(n <= size_t(a.step * a.step / 2), "per-tile stand budget");
            for (auto& b : tile.forest) {
                require(b.x < a.step * 512 && b.z < a.step * 512 && b.kind >= 4 && b.kind <= 7,
                        "stand encoding");
                require(b.reach <= 2254 && b.reach >= 750 && std::isfinite(b.y), "stand dimensions");
                if (a.step <= 8)
                    near++;
                if (a.step >= 32)
                    far++;
            }
            bytes += tile.forest.capacity() * sizeof(Landscape::Copse);
            groups += n;
        }
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        std::cout << groups << " stands (" << near << " near, " << far << " far), " << bytes
                  << " bytes reserved, " << ms << " ms to fill\n";
        if (p == rainforest)
            require(near > 150 && far > 600 && bytes < 3200000, "rainforest coverage and memory");
        else
            require(!groups, "forest in desert, glaciated terrain or sea");
        for (int i = 0; i < 1200; i++)
            view.update(p, [](int, const auto&) { require(false, "stationary tile upload"); });
    }
    int x = int(floor(rainforest.x / 512.)) * 512, z = int(floor(rainforest.z / 512.)) * 512;
    using Key = std::pair<int, int>;
    std::map<Key, Landscape::Copse> coarse;
    for (int step : {32, 16, 8}) {
        int matches = 0;
        for (int j = 0; j < 512; j += 16 * step)
            for (int i = 0; i < 512; i += 16 * step) {
                Landscape::Tile t;
                t.origin = {x + i, z + j, step};
                auto terrain = Landscape::build(t);
                for (auto& h : terrain)
                    require(h.normal.y >= 0.f && h.normal.y <= 1.f, "canopy weight");
                for (auto& b : t.forest) {
                    Key k{i * 32 + int(b.x), j * 32 + int(b.z)};
                    auto old = coarse.find(k);
                    if (step == 32)
                        require(coarse.emplace(k, b).second, "duplicated stand");
                    else if (old != coarse.end()) {
                        auto& a = old->second;
                        require(b.reach == a.reach && a.kind == b.kind && a.scale == b.scale &&
                                    a.tone == b.tone && a.phase == b.phase,
                                "unstable vegetation seed");
                        matches++;
                    }
                }
            }
        if (step != 32)
            require(matches > int(coarse.size() * .95) && matches > 100, "missing groups after LOD split");
    }
    std::cout << coarse.size() << " repeatable locations across three resolutions\n";
}
