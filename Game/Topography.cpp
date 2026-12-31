#include "Render.h"
#include <chrono>
#include <cstring>

namespace tide {
namespace {
static_assert(terrainN == 257, "atlas.frag needs the same chart tile edge");
} // namespace
void Render::Topography::releaseCold(double wall) {
    if ((!layers && !dem) || wall - lastUse < 6.)
        return;
    if (pending >= 0) {
        if (worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        worker.get();
        obsolete.store(false, std::memory_order_relaxed);
        pending = -1;
    }
    glDeleteTextures(1, &cover);
    glDeleteTextures(1, &layers);
    glDeleteTextures(1, &dem);
    layers = dem = cover = 0;
    for (auto& page : pages)
        page = Page{};
    validAfter = {};
    uploaded = {};
    metadata = {};
}
void Render::Topography::prepareDEM() {
    lastUse = glfwGetTime();
    if (dem)
        return;
    int w = 0, h = 0;
    const auto* data = elevationData(w, h);
    glActiveTexture(GL_TEXTURE7);
    dem = texture(GL_R8, GL_UNSIGNED_BYTE, GL_RED, w, h, data, true, false);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
// At walking scale one texel holds the subcell position, height and
// species of the exact field prop. Only regenerate newly exposed strips.
void Render::Topography::Page::plants(V centre, int dx, int dz, const std::atomic_bool* stop) {
    constexpr int n = Render::Topography::coverN;
    static_assert(sizeof(Field) == 4 && n * 2 + 1 == terrainN);
    static_assert(Prop::Pine == 0 && Prop::Aspen == 1 && Prop::Boulder == 2 && Prop::Shrub == 3);
    if (cover.empty()) {
        cover.resize(n * n);
        dx = n;
    }
    int ox = int(std::llround(centre.x / 8.)) - n / 2;
    int oz = int(std::llround(centre.z / 8.)) - n / 2;
    int lo = std::max(-dx, 0), hi = std::min(n, n - dx);
    for (int row = 0; row < n; ++row) {
        if (stop && stop->load(std::memory_order_relaxed))
            return;
        int j = dz < 0 ? n - row - 1 : row, in = j + dz;
        auto* out = cover.data() + j * n;
        if (hi > lo && in >= 0 && in < n)
            std::memmove(out + lo, cover.data() + in * n + lo + dx, (hi - lo) * sizeof(Field));
        for (int i = 0; i < n; ++i) {
            if (i >= lo && i < hi && in >= 0 && in < n)
                continue;
            int x = ox + i, z = oz + j;
            auto a = vegetation(x, z);
            if (a.type == Prop::None) {
                out[i] = {};
                continue;
            }
            out[i] = {uint8_t(std::lround((a.p.x - x * 8.) * 255. / 8.)),
                      uint8_t(std::lround((a.p.z - z * 8.) * 255. / 8.)),
                      uint8_t(std::clamp(std::lround(a.height * 8.), 1L, 255L)),
                      uint8_t(int(a.type) * 64 + std::lround(a.tone * 63.))};
        }
    }
}

// One page for each 4x change in scale. All levels are anchored on the
// simulation lattice and the signed heights include the same road cuttings,
// islands and biome variation that the ground collision system sees.
void Render::Topography::Page::fill(V centre, int step, int zone, const std::atomic_bool* stop) {
    constexpr int n = terrainN;
    height.resize(n * n);
    int dx = int(std::clamp((centre.x - origin.x) / step, -double(n), double(n)));
    int dz = int(std::clamp((centre.z - origin.z) / step, -double(n), double(n)));
    int i0 = std::max(-dx, 0), i1 = std::min(n, n - dx);
    for (int row = 0; row < n; row++) {
        if (stop && stop->load(std::memory_order_relaxed))
            return;
        int j = dz < 0 ? n - row - 1 : row;
        int in = j + dz;
        float* out = height.data() + j * n;
        bool reuse = i1 > i0 && in >= 0 && in < n;
        auto line = [&](int from, int to) {
            double z = centre.z + step * (j - n / 2);
            for (int i = from; i < to; i++) {
                double x = centre.x + step * (i - n / 2);
                out[i] = float(zone        ? surfaceHeight(zone, x, z)
                               : step > 32 ? naturalElevation(x, z)
                                           : earthKnot(x, z));
            }
        };
        if (!reuse)
            line(0, n);
        else {
            std::memmove(out + i0, height.data() + in * n + i0 + dx, (i1 - i0) * sizeof(float));
            line(0, i0);
            line(i1, n);
        }
    }
    if (!zone && step == 4)
        plants(centre, dx / 2, dz / 2, stop);
    origin = centre;
}
void Render::Topography::update(V centre, double span, double time, bool synchronous, int zone) {
    if (zone != site) {
        // Coordinates on different planets can be numerically identical.
        // Reuse texture storage but never reuse a sample from another site.
        // One writer owns pages[pending] until the future is ready. Drop
        // the GPU mapping now, cancel at a row boundary, then invalidate
        // that page after get(). This also handles Earth -> rock -> Earth.
        if (pending >= 0)
            obsolete.store(true, std::memory_order_relaxed);
        for (int i = 0; i < count; ++i)
            if (i != pending)
                pages[i].origin = {1.e10, 0., 0.};
        validAfter = {};
        uploaded = {};
        metadata = {};
        site = zone;
    }
    auto pitch = [zone](int layer) { return (zone ? 2 : 4) << (2 * layer); };
    lastUse = glfwGetTime();
    glActiveTexture(GL_TEXTURE9);
    if (!layers) {
        glGenTextures(1, &layers);
        glBindTexture(GL_TEXTURE_2D_ARRAY, layers);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R32F, terrainN, terrainN, count, 0, GL_RED, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D_ARRAY, layers);
    auto upload = [&](int level) {
        auto& page = pages[level];
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, level, terrainN, terrainN, 1, GL_RED, GL_FLOAT,
                        page.height.data());
        if (!level && !zone && !page.cover.empty()) {
            // Lot coverage uses unit 15 at district scale. The two
            // layers have disjoint zoom ranges and share one sampler.
            glActiveTexture(GL_TEXTURE15);
            if (!cover) {
                cover = texture(GL_RGBA8, GL_UNSIGNED_BYTE, GL_RGBA, coverN, coverN, page.cover.data(), false,
                                false);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            } else {
                glBindTexture(GL_TEXTURE_2D, cover);
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, coverN, coverN, GL_RGBA, GL_UNSIGNED_BYTE,
                                page.cover.data());
            }
            glActiveTexture(GL_TEXTURE9);
        }
        uploaded[level] = page.origin;
        if (!validAfter[level] || !metadata[level].weight || validAfter[level] > time)
            validAfter[level] = std::max(.000001, time);
    };
    if (pending >= 0 &&
        (synchronous || worker.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
        worker.get();
        if (obsolete.exchange(false, std::memory_order_relaxed))
            pages[pending].origin = {1.e10, 0., 0.};
        else
            upload(pending);
        pending = -1;
    }
    double target = std::clamp(log2(std::max(1., span / (zone ? 120. : 240.))) * .5, 0., double(count - 1));
    int best = -1;
    V next;
    double cost = 100.;
    for (int i = 0; i < count; i++) {
        double dx = centre.x - uploaded[i].x, dz = centre.z - uploaded[i].z;
        double delta = std::max(std::abs(dx), std::abs(dz)) / pitch(i);
        const double spanInTexels = span / pitch(i);
        // Prefetch one adjacent level, and let the first requested
        // frame request its ideal scale before filling in neighbours.
        double distance = std::abs(i - target);
        if ((delta > 25. || !validAfter[i]) && distance < 1.72 &&
            (synchronous || (pending < 0 && distance < cost))) {
            double grid = pitch(i) * 32.;
            V aligned(grid * round(centre.x / grid), 0., grid * round(centre.z / grid));
            if (synchronous) {
                pages[i].fill(aligned, pitch(i), zone);
                upload(i);
                dx = centre.x - aligned.x;
                dz = centre.z - aligned.z;
                delta = std::max(std::abs(dx), std::abs(dz)) / pitch(i);
            } else {
                best = i;
                next = aligned;
                cost = distance;
            }
        }
        double weight =
            (validAfter[i] && delta < 126.) ? (synchronous ? 1. : smooth((time - validAfter[i]) / .125)) : 0.;
        // At the outer boundary the global DEM and the local projection
        // agree to first order. Coarser pages cover the corners.
        weight *= 1. - smooth((spanInTexels - 83.) / 142.);
        metadata[i] = {float(dx), float(dz), float(pitch(i)), float(weight)};
    }
    if (best >= 0) {
        pending = best;
        worker = std::async(std::launch::async, [this, best, next, pitch, zone] {
            pages[best].fill(next, pitch(best), zone, &obsolete);
        });
    }
}
void Render::Topography::submit(const Program& program) {
    static_assert(sizeof(Coordinate) == 4 * sizeof(float));
    glUniform4fv(program.get("landPage[0]"), count, &metadata[0].x);
    glActiveTexture(GL_TEXTURE9);
    glBindTexture(GL_TEXTURE_2D_ARRAY, layers);
}
Render::Topography::~Topography() {
    if (worker.valid()) {
        obsolete.store(true, std::memory_order_relaxed);
        worker.wait();
    }
    glDeleteTextures(1, &cover);
    glDeleteTextures(1, &layers);
    glDeleteTextures(1, &dem);
}
} // namespace tide
