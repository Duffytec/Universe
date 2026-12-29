#include "Scene.h"
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace tide;
namespace {
int views = 0;
size_t instances = 0, trees = 0;
double drift = 0.;
void require(bool ok, const char* why) {
    if (!ok)
        throw std::runtime_error(why);
}
V shift(V p) {
    return {round(p.x / 4096.) * 4096., 0., round(p.z / 4096.) * 4096.};
}
void visit(Scene& s, V eye, int quality = 2, bool stream = true) {
    s.moving.origin = shift(eye);
    s.plants.clear();
    s.streets(eye, quality, stream);
    require(s.urban.origin == s.moving.origin, "wrong reference frame");
    require(s.urban.quality == quality, "stale quality");
    require(s.plants.size() == s.urban.canopy.size(), "stale canopy");
    require(length(eye - s.urban.centre) < 62.01, "worker missed fallback");
}
void verify(const Scene& s) {
    auto& a = s.urban;
    Scene reference;
    reference.moving.origin = a.origin;
    reference.streets(a.centre, a.quality, false);
    auto& b = reference.urban;
    require(b.blocks.size() == a.blocks.size() && a.parts.size() == b.parts.size() &&
                a.canopy.size() == b.canopy.size() && a.lights.size() == b.lights.size() &&
                a.pages.size() == b.pages.size() && a.district.p == b.district.p,
            "different set");
    ++views;
    instances += a.parts.size();
    trees += a.canopy.size();
    auto check = [](F x, F y) {
        auto delta = x - y;
        drift = std::max(drift, std::sqrt(double(delta.Dot(delta))));
        require(drift < .00086, "rebase drift");
    };
    for (size_t k = 0; k < a.parts.size(); ++k) {
        auto left = a.parts[k], right = b.parts[k];
        check(left.center, right.center);
        left.center = right.center;
        require(!std::memcmp(&left, &right, sizeof(left)), "instance attributes");
    }
    for (size_t k = 0; k < a.blocks.size(); ++k) {
        auto& x = a.blocks[k];
        auto& y = b.blocks[k];
        require(x.first == y.first && x.count == y.count && x.center == y.center && x.radius == y.radius &&
                    x.shape == y.shape,
                "wrong visible ranges");
    }
    for (size_t k = 0; k < a.canopy.size(); ++k) {
        auto l = a.canopy[k], r = b.canopy[k];
        check(l.base, r.base);
        l.base = r.base;
        require(!std::memcmp(&l, &r, sizeof(l)), "different foliage");
    }
    for (size_t k = 0; k < a.lights.size(); ++k)
        check(a.lights[k], b.lights[k]);
    for (size_t k = 0; k < 8; ++k)
        require(std::abs(a.yard[k] - b.yard[k]) < .00086, "quay light drift");
}
void await(Scene& s) {
    require(s.cityJob.valid() && s.cityJob.wait_for(std::chrono::seconds(8)) == std::future_status::ready,
            "worker did not finish");
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    const V sh{32592., 15., -47120.}, bk{-1243536., 25., -2634704.}, x{1., 0., 0.}, z{0., 0., 1.};
    for (V p : {sh, bk, V{.0, 2., .0}, V{339792., 24., 1690960.}}) {
        Scene s;
        visit(s, p);
        auto serial = s.urban.serial;
        verify(s);
        visit(s, p + z * 26.);
        serial += shift(p) != shift(p + z * 26.);
        verify(s);
        require(!s.cityJob.valid() && !s.planned && s.urban.serial == serial, "work while idle");
        visit(s, p + z * 30.);
        await(s);
        require(s.urban.serial == serial, "published from worker");
        visit(s, p + z * 35.);
        require(s.urban.serial > serial && flat(s.urban.centre, p + z * 34.) < .01, "wrong buffer");
        verify(s);
        // Reverse abruptly before a pending job is consumed.
        auto center = s.urban.centre;
        visit(s, center + x * 31.);
        await(s);
        visit(s, center - x * 36.);
        require(s.urban.centre == center, "reverse published stale view");
        await(s);
        visit(s, center - x * 37.);
        verify(s);
        // An old-quality job must not replace a new deterministic fallback.
        center = s.urban.centre;
        visit(s, center + z * 31.);
        visit(s, center + z * 32., 0);
        await(s);
        visit(s, center + z * 69., 0);
        verify(s);
        visit(s, p == bk ? sh : bk, 1);
        verify(s);
        visit(s, p, 2, false);
        verify(s);
    }
    Scene s;
    V edge{std::round(sh.x / 4096.) * 4096. - 2048., 11., sh.z};
    visit(s, edge - x * 2.);
    verify(s);
    for (int i = 0; i < 8; ++i) {
        visit(s, edge + x * (i % 2 ? -2. : 2.));
        verify(s);
    }
    // Destroying a scene while the worker is alive must wait for it.
    for (int j = 0; j < 6; ++j) {
        Scene temporary;
        visit(temporary, bk);
        visit(temporary, bk + z * 30.);
    }
    std::cout << views << " views, " << instances << " instances, " << trees << " plants, " << drift
              << " m maximum drift\n";
    return views < 30 || instances < 16000 || trees < 2400;
}