#pragma once
#include "Basis.h"
#include <array>

namespace tide {
// A local scan uses the actual simulation poses. No SLAM error model,
// synthetic through-wall rays or global point database. Each sensor ray is
// still just four 16-bit words packed in the scan texture.
struct ScanTrail {
    static constexpr int slots = 12;
    static constexpr unsigned transient = 0x8000u;
    struct Pose {
        V centre{}, x{}, y{}, z{};
        double sx = 0., sy = 0., time = 0.;
        int width = 0, height = 0, mount = 0;
        V axes(V v) const { return {x.Dot(v), y.Dot(v), z.Dot(v)}; }
        V point(unsigned u, unsigned v, unsigned depth) const {
            return (z + x * (((u & ~transient) + .5) * 2. / width - 1.) * sx +
                    y * ((v + .5) * 2. / height - 1.) * sy) *
                   (depth / 256.);
        }
        bool moved(const Pose& p, double metres, double cosine) const {
            V d = centre - p.centre;
            return d.Dot(d) >= metres * metres || z.Dot(p.z) < cosine || x.Dot(p.x) < cosine ||
                   mount != p.mount;
        }
        // Matrix columns consume (pixel centre X, pixel centre Y, 1)*Z.
        // Subtract city-scale coordinates in double before narrowing to GPU floats.
        void matrix(const Pose& target, float* out) const {
            int i = 0;
            for (V a :
                 {x * (2. * sx / width), y * (2. * sy / height), z - x * sx - y * sy, centre - target.centre}) {
                auto b = target.axes(a);
                out[i++] = float(b.x);
                out[i++] = float(b.y);
                out[i++] = float(b.z);
                out[i++] = 0.f;
            }
            out[15] = 1.f;
        }
    };
    std::array<Pose, slots> samples{};
    Pose base{}, reference{};
    uint64_t session = 0;
    int head = 0, count = 0;
    bool sealed = false;
    static constexpr int capacity(int quality) { return quality == 2 ? slots : quality ? 10 : 8; }
    static constexpr int beams(int quality) { return quality == 2 ? 320 : quality ? 256 : 192; }
    static constexpr int rings(int quality) { return quality == 2 ? 64 : quality ? 48 : 32; }
    int source(int n) const { return (head + n + 1) % count; }
    bool retain(int index, unsigned pixel) const { return index == head || !(pixel & transient); }
    void sample(uint64_t id, int quality, const Pose& camera, double yaw) {
        const auto& last = samples[head];
        if (session != id || !count || camera.time < last.time || camera.time > last.time + 3. ||
            length(camera.centre - last.centre) > 48.) {
            count = 1;
            head = 0;
            session = id;
            base = camera;
            base.x = right(yaw);
            base.y = {0., 1., 0.};
            base.z = forward(yaw);
            sealed = true;
            reference = camera;
        } else {
            if (sealed && reference.moved(camera, .27, .9996)) {
                sealed = false;
                head = (head + 1) % capacity(quality);
                count = std::min(count + 1, capacity(quality));
            }
            if (reference.moved(camera, 4.25, .975)) {
                sealed = true;
                reference = camera;
            }
        }
        samples[head] = camera;
        base.centre = camera.centre;
        base.time = camera.time;
    }
    double travel() const {
        double metres = 0.;
        for (int i = 1; i < count; ++i)
            metres += length(samples[source(i)].centre - samples[source(i - 1)].centre);
        return metres;
    }
};
} // namespace tide
