// Offline only. One vertex set serves three independent index buffers.
// Positions stay on the original surfaces. Preserve normals, texture seams
// and material boundaries where possible without touching the physical rig.
#include <meshoptimizer.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace {
struct Input {
    float xyz[3], normal[3], uv[2];
    uint8_t color[3], layer, rough, metal, effect, ao;
};
struct Vertex {
    int16_t pos[3];
    int8_t n[3];
    uint8_t rgb[3];
    uint16_t uv[2];
    uint8_t layer, rough, metal, effect;
};
static_assert(sizeof(Input) == 40 && sizeof(Vertex) == 20);
using Ids = std::vector<unsigned>;
using Weights = std::array<float, 11>;
constexpr Weights weights{.025f, .025f, .025f, .039f, .039f, .039f, .031f, .031f, .05f, .10f, .018f};
void ensure(bool ok) {
    if (!ok)
        throw std::runtime_error("Bad vehicle stream");
}
template <typename T> void read(std::istream& f, T* t, size_t n = 1) {
    ensure(bool(f.read(reinterpret_cast<char*>(t), n * sizeof(T))));
}
template <typename T> void write(std::ostream& f, const T* t, size_t n = 1) {
    ensure(bool(f.write(reinterpret_cast<const char*>(t), n * sizeof(T))));
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 3)
        return 2;
    std::ifstream f(argv[1], std::ios::binary);
    std::ofstream o(argv[2], std::ios::binary);
    uint32_t nv, ni, target[3];
    read(f, &nv);
    read(f, &ni);
    read(f, target, 3);
    ensure(nv > 0 && nv < 5000000 && ni >= 3 && ni < 18000000 && ni % 3 == 0);
    std::vector<Input> src(nv);
    Ids index(ni);
    read(f, src.data(), src.size());
    read(f, index.data(), index.size());
    ensure(*std::max_element(index.begin(), index.end()) < nv);
    std::vector<Vertex> dst(nv);
    std::vector<Weights> features(nv);
    std::array<float, 3> extent{};
    read(f, extent.data(), 3);
    for (size_t i = 0; i < nv; i++) {
        const Input& in = src[i];
        Vertex& out = dst[i];
        Weights& p = features[i];
        float l = 0;
        for (int j = 0; j < 3; ++j) {
            ensure(std::isfinite(in.xyz[j]) && std::abs(in.xyz[j]) <= 1.00001f);
            out.pos[j] = int16_t(meshopt_quantizeSnorm(in.xyz[j], 16));
            out.rgb[j] = uint8_t((unsigned(in.color[j]) * in.ao + 127) / 255);
            p[j] = in.normal[j];
            p[3 + j] = out.rgb[j] / 255.f;
            l += in.normal[j] * extent[j] * in.normal[j] * extent[j];
        }
        for (int j = 0; j < 3; j++) {
            out.n[j] = int8_t(meshopt_quantizeSnorm(in.normal[j] * extent[j] / sqrtf(std::max(l, 1.e-12f)), 8));
            src[i].xyz[j] *= extent[j];
        }
        for (int j = 0; j < 2; j++) {
            ensure(std::isfinite(in.uv[j]) && std::abs(in.uv[j]) < 1000);
            p[6 + j] = in.layer > 0 ? in.uv[j] : 0.f;
            out.uv[j] = meshopt_quantizeHalf(p[6 + j]);
        }
        out.layer = in.layer;
        out.rough = in.rough;
        out.metal = in.metal;
        out.effect = in.effect;
        p[8] = float(in.layer);
        p[9] = .5f * float(in.effect);
        p[10] = (in.rough - in.metal) / 255.f;
    }
    std::array<Ids, 3> levels;
    for (int k = 0; k < 3; k++) {
        auto& result = levels[k];
        auto& base = k ? levels[0] : index;
        size_t want = std::min(base.size(), size_t(target[k]) * 3);
        if (k && (!want || want >= base.size() * .89))
            continue;
        if (want == base.size()) {
            result = base;
        } else {
            float error{};
            result.resize(base.size());
            constexpr unsigned flags = meshopt_SimplifyPermissive | meshopt_SimplifyPrune;
            size_t n = meshopt_simplifyWithAttributes(result.data(), base.data(), base.size(), src[0].xyz, nv,
                                                      sizeof(Input), features[0].data(), sizeof(Weights),
                                                      weights.data(), weights.size(), nullptr, want,
                                                      k == 0   ? .15f
                                                      : k == 1 ? .16f
                                                               : .32f,
                                                      flags, &error);
            if (n < 12)
                n = 0;
            result.resize(n);
            if (k == 0)
                ensure(!result.empty());
            if (k && n >= (levels[k - 1].empty() ? base.size() : levels[k - 1].size()) * .93)
                result.clear();
        }
        if (!result.empty())
            meshopt_optimizeVertexCache(result.data(), result.data(), result.size(), nv);
    }
    Ids remap;
    for (auto i = levels.rbegin(); i != levels.rend(); ++i)
        remap.insert(remap.end(), i->begin(), i->end());
    auto count = meshopt_optimizeVertexFetch(dst.data(), remap.data(), remap.size(), dst.data(), dst.size(),
                                             sizeof(Vertex));
    if (count > 65535)
        std::cerr << count << " vertices; reduce near target\n";
    ensure(count > 0 && count <= 65535);
    auto it = remap.begin();
    for (auto i = levels.rbegin(); i != levels.rend(); ++i) {
        std::copy_n(it, i->size(), i->begin());
        it += i->size();
    }
    uint32_t header[] = {uint32_t(count), uint32_t(levels[0].size()), uint32_t(levels[1].size()),
                         uint32_t(levels[2].size())};
    write(o, header, 4);
    write(o, dst.data(), count);
    for (auto& level : levels) {
        std::vector<uint16_t> small(level.begin(), level.end());
        write(o, small.data(), small.size());
    }
}
