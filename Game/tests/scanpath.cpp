#include "ScanTrail.h"
#include <iostream>
#include <cstdlib>

using namespace tide;
namespace {
void require(bool ok, const char* error) {
    if (!ok) {
        std::cerr << error << "\n";
        std::exit(1);
    }
}
ScanTrail::Pose view(V centre, double angle, double pitch, double t, int width = 1678) {
    V x = right(angle), z = forward(angle, pitch);
    return {centre, x, x.Cross(z), z, 1.14, .73, t, width, 735, 1};
}
} // namespace
int main() {
    double worst = 0.;
    int stations = 0;
    for (int quality : {0, 1, 2}) {
        int n = ScanTrail::capacity(quality);
        auto bytes = n * ScanTrail::beams(quality) * ScanTrail::rings(quality) * 8;
        require(bytes <= (512 << quality) * 1024, "budget");
        ScanTrail path;
        V o{7391860.46, -11.8175, -17147357.54};
        for (int i = 0; i < 320; ++i) {
            auto p = view(o + V{sin(i * .003) * .07, 0., 0.}, .81, -.12, i * .04);
            path.sample(100, quality, p, .81);
        }
        require(path.count == 1 && path.travel() == 0., "stationary frames");
        for (int k = 0; k < 1000; ++k) {
            V centre = o + V{96. * sin(.01 * k), sin(.05 * k) * 3., 2.7 * k};
            auto pose = view(centre, k * .024, -.7 + .63 * sin(k * .06), 14. + .06 * k, (k & 1) ? 2831 : 1344);
            path.sample(100, quality, pose, .81);
            double prior = 0.;
            for (int i = 0; i < path.count; ++i) {
                int j = path.source(i);
                const auto& p = path.samples[j];
                require(p.time > prior && (i != path.count - 1 || j == path.head), "age ordering");
                require(path.retain(j, 0u) && path.retain(j, ScanTrail::transient) == (i == path.count - 1),
                        "actor age");
                prior = p.time;
                float m[16];
                p.matrix(path.base, m);
                for (int id = 0; id < 7; ++id) {
                    int u = (k * 171 + id * 293) % p.width, v = (k * 53 + id * 47) % p.height;
                    int z = 90 + (k * 431 + id * 10013) % 42280;
                    V hit = p.centre + p.point(u, v, z);
                    auto col = [&](int c) { return V{m[c], m[c + 1], m[c + 2]}; };
                    V out = (col(0) * (u + .5) + col(4) * (v + .5) + col(8)) * (z / 256.) + col(12);
                    V ideal = path.base.axes(hit - pose.centre);
                    worst = std::max(worst, length(out - ideal));
                    ++stations;
                }
            }
        }
        require(path.count == n && path.travel() > 20., "ring full");
        require(worst < .0001, "precision");
        auto next = path.samples[path.head];
        next.centre.x += 62.;
        path.sample(100, quality, next, 0.);
        require(path.count == 1 && path.travel() == 0., "teleport clear");
        for (int i = 0; i < 64; ++i)
            path.sample(100, quality, view(o, i * .27, -pi * .5, 82. + i * .03), 0.);
        require(path.count == n && path.travel() == 0., "nadir rotation");
        path.sample(100, quality, view(o, 0., 0., 42.), 0.);
        require(path.count == 1, "earlier time");
        path.sample(101, quality, view(o + V{3., 0., 2.}, 1., .15, 43.), 0.);
        require(path.count == 1, "new survey");
        path.sample(101, quality, view(o + V{6., 0., 2.}, 1., .15, 47.), 0.);
        require(path.count == 1, "exposure gap");
        // Sector positions are exact quarter turns even as the host turns.
        // Exercise both sides of the refresh cap with irregular frame times.
        int limit = ScanTrail::ringSlots(quality, 4);
        require(limit <= ScanTrail::slots && limit % 4 == 0, "full turns");
        for (int fps : {23, 60, 144, 301}) {
            ScanTrail ring;
            double dt = 1. / fps;
            int exposed = 0;
            constexpr double first = .67;
            for (int frame = 0; frame < fps * 10; ++frame) {
                double now = frame * dt;
                V centre = o + V(8. * now, 0., 5. * std::sin(now * 3.));
                if (ring.linked(74, quality, centre, now) && now + 1.e-8 < ring.nextExposure)
                    continue;
                auto p = view(centre, ring.bearing(first + now * .9), 0., now, ScanTrail::raster(quality));
                require(p.z.Dot(forward(first + (exposed & 3) * pi * .5)) > 1. - 1.e-10, "rotating seam");
                ring.expose(74, quality, p);
                ++exposed;
                require(ring.count == std::min(exposed, limit) && ring.rotary, "ring occupancy");
                for (int j = 0; j < ring.count; ++j) {
                    int slot = ring.source(j);
                    bool newest = j + 4 >= ring.count;
                    require(ring.retain(slot, 0u) && ring.retain(slot, ScanTrail::transient) == newest,
                            "turn age");
                    require(bool(ring.liveMask() & (1 << slot)) == newest, "GPU turn mask");
                }
            }
            double goal = 10. * std::min(double(fps), 1. / ScanTrail::interval(quality));
            require(std::abs(exposed - goal) < 1.5 && ring.hertz() > 5., "exposure budget");
            auto p = ring.base;
            p.time += .3;
            ring.expose(74, quality, p);
            require(ring.liveMask() == (1 << ring.head), "do not ghost in fast time");
            p.centre.x += 32.;
            ring.expose(74, quality, p);
            require(ring.count == 1 && ring.head == 0, "teleport coherence");
            p.time += .89;
            ring.expose(74, quality, p);
            require(ring.count == 1, "sector gap");
            ring.sample(75, quality, p, 0.);
            require(!ring.rotary && ring.count == 1, "return to strip");
        }
    }
    std::cout << stations << " beams, origin at 17,147 km, worst " << worst << " m\n";
}
