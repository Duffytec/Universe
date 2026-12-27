// Offline FTM1 -> FTM2 packer. See Game/tools/meshlevels.md.
// A shape has exactly one set of packed vertices. The extra levels are
// short triangle index lists, cache-ordered coarse to fine in vertex memory.
#include <meshoptimizer.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <string>

namespace {
struct Vertex {
    int16_t p[3];
    int8_t n[3];
    uint8_t rgb[3];
};
static_assert(sizeof(Vertex) == 12);
using Ids = std::vector<unsigned int>;
using Levels = std::array<Ids, 3>;
using Position = std::array<float, 3>;
using Feature = std::array<float, 6>;
constexpr float normal = .025f, hue = .071f;
const float weights[] = {normal, normal, normal, hue, hue, hue};
void ensure(bool b) {
    if (!b)
        throw std::runtime_error("invalid mesh stream");
}
template <class T> void read(std::istream& f, T* p, size_t n = 1) {
    ensure(bool(f.read(reinterpret_cast<char*>(p), std::streamsize(n * sizeof(T)))));
}
template <class T> void write(std::ostream& f, const T* p, size_t n = 1) {
    ensure(bool(f.write(reinterpret_cast<const char*>(p), std::streamsize(n * sizeof(T)))));
}
std::vector<uint16_t> narrow(const Ids& index) {
    return {index.begin(), index.end()};
}
void optimize(std::vector<Vertex>& v, Levels& lod) {
    std::vector<Position> xyz(v.size());
    std::vector<Feature> feature(v.size());
    for (size_t j = 0; j < v.size(); ++j)
        for (int k = 0; k < 3; ++k) {
            xyz[j][k] = v[j].p[k] / 32767.f;
            feature[j][k] = v[j].n[k] / 127.f;
            feature[j][k + 3] = v[j].rgb[k] / 255.f;
        }
    Ids& base = lod[0];
    auto before = meshopt_analyzeVertexCache(base.data(), base.size(), v.size(), 16, 0, 0);
    meshopt_optimizeVertexCache(base.data(), base.data(), base.size(), v.size());
    auto after = meshopt_analyzeVertexCache(base.data(), base.size(), v.size(), 16, 0, 0);
    if (base.size() >= 300 * 3) {
        // Only attribute seams are permissive. Source positions, colours,
        // hard normals, rig and all contact dimensions remain immutable.
        unsigned flags = meshopt_SimplifyPermissive | meshopt_SimplifyPrune;
        for (int k = 1; k < 3; k++) {
            auto& level = lod[k];
            size_t target = size_t(std::max(72., (k == 1 ? .352 : .106) * double(base.size() / 3))) * 3;
            float limit = k == 1 ? .011f : .047f, error = 0.;
            level.resize(base.size());
            size_t count = meshopt_simplifyWithAttributes(
                level.data(), base.data(), base.size(), xyz[0].data(), v.size(), sizeof(Position),
                feature[0].data(), sizeof(Feature), weights, 6, nullptr, target, limit, flags, &error);
            size_t prior = lod[k - 1].empty() ? base.size() : lod[k - 1].size();
            if (count >= prior * .82 || count < 36 * 3 || error > limit * 1.001f) {
                level.clear();
                continue;
            }
            level.resize(count);
            meshopt_optimizeVertexCache(level.data(), level.data(), count, v.size());
        }
    }
    Ids fetch;
    for (auto i = lod.rbegin(); i != lod.rend(); ++i)
        fetch.insert(fetch.end(), i->begin(), i->end());
    auto n =
        meshopt_optimizeVertexFetch(v.data(), fetch.data(), fetch.size(), v.data(), v.size(), sizeof(Vertex));
    ensure(n > 0 && n <= v.size());
    v.resize(n);
    auto head = fetch.begin();
    for (auto i = lod.rbegin(); i != lod.rend(); ++i) {
        std::copy_n(head, i->size(), i->begin());
        head += i->size();
    }
    std::cout << base.size() / 3 << " / " << lod[1].size() / 3 << " / " << lod[2].size() / 3
              << " tris. cache-16 " << before.vertices_transformed << " -> " << after.vertices_transformed
              << "\n";
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 3)
        return 2;
    try {
        std::ifstream f(argv[1], std::ios::binary);
        std::ofstream out(argv[2], std::ios::binary | std::ios::trunc);
        char tag[4];
        uint32_t count;
        read(f, tag, 4);
        read(f, &count);
        ensure(std::string(tag, 4) == "FTM1" && count > 0 && count < 128);
        write(out, "FTM2", 4);
        write(out, &count);
        for (unsigned i = 0; i < count; i++) {
            uint32_t nv, ni;
            read(f, &nv);
            read(f, &ni);
            ensure(nv > 2 && nv <= 65535 && ni > 2 && ni <= 200000 && ni % 3 == 0);
            std::vector<Vertex> v(nv);
            std::vector<uint16_t> indices(ni);
            read(f, v.data(), nv);
            read(f, indices.data(), ni);
            ensure(*std::max_element(indices.begin(), indices.end()) < nv);
            Levels lod;
            lod[0].assign(indices.begin(), indices.end());
            std::cout << "#" << i << "  ";
            optimize(v, lod);
            nv = uint32_t(v.size());
            write(out, &nv);
            for (auto& level : lod) {
                uint32_t n = uint32_t(level.size());
                write(out, &n);
            }
            write(out, v.data(), nv);
            for (auto& level : lod)
                if (!level.empty()) {
                    indices = narrow(level);
                    ensure(*std::max_element(indices.begin(), indices.end()) < nv);
                    write(out, indices.data(), indices.size());
                }
        }
        out.close();
        ensure(bool(out));
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
