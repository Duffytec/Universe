#include "Landscape.h"
#include "BlockTexture.h"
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
    if (argc != 2)
        return 1;
    atlas(argv[1]);
    loadRelief(argv[1]);
    auto rainforest = groundPoint({-60. * pi / 180., -4. * pi / 180.});
    auto desert = groundPoint({14. * pi / 180., 24. * pi / 180.});
    auto snow = groundPoint({86.925 * pi / 180., 27.989 * pi / 180.});
    auto sea = groundPoint({-142. * pi / 180., -10. * pi / 180.});
    Landscape view;
    for (auto p : {rainforest, desert, snow, sea}) {
        size_t groups = 0, bytes = 0, near = 0, far = 0;
        auto start = std::chrono::steady_clock::now();
        view.update(p, [](int, const auto&) {});
        for (int id : view.active) {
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
