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
    // A spinning head reuses the regular visibility pass. One quadrant
    // per acquisition. Drones add a fifth look straight down. The first
    // bearing stays fixed in world coordinates while the vehicle corners.
    bool rotary = false;
    int sectors = 4;
    double nextExposure = 0.;
    static int ringSlots(int quality, int faces) { return capacity(quality) / faces * faces; }
    static double interval(int quality) { return 1. / (quality == 2 ? 80. : quality ? 60. : 40.); }
    static int raster(int quality) { return beams(quality) * 2; }
    bool linked(uint64_t id, int quality, V centre, double time, int faces = 4) const {
        return rotary && sectors == faces && session == id && count && base.width == raster(quality) &&
               time >= base.time && time - base.time <= .45 &&
               (centre - base.centre).GetSquaredLength() < 16. * 16.;
    }
    double bearing(double yaw) const {
        return !count ? yaw : azimuth(base.z) + ((head + 1) % sectors) * (.5 * pi);
    }
    void expose(uint64_t id, int quality, const Pose& camera, int faces = 4) {
        const int limit = ringSlots(quality, faces);
        const double period = interval(quality);
        if (!linked(id, quality, camera.centre, camera.time, faces)) {
            sectors = faces;
            count = 1;
            head = 0;
            session = id;
            base = camera;
            rotary = true;
            nextExposure = camera.time + period;
        } else {
            count = std::min(count + 1, limit);
            head = (head + 1) % limit;
            // Bounded work after a stall. Never invent missing samples or
            // accumulate a backlog of unrendered sectors.
            nextExposure = (nextExposure <= camera.time && nextExposure > camera.time - period ? nextExposure
                                                                                               : camera.time) +
                           period;
        }
        samples[head] = camera;
        base.centre = camera.centre;
        base.time = camera.time;
    }
    double hertz() const {
        if (!rotary || count < sectors)
            return 0.;
        const double elapsed = base.time - samples[source(0)].time;
        return elapsed > .00001 ? (count - 1) / (elapsed * sectors) : 0.;
    }
    bool current(int i) const {
        if (!rotary)
            return i == head;
        // A moving object belongs only to the latest sweep. High time
        // acceleration must not leave stale traffic in the other sectors.
        return (head + count - i) % count < sectors && base.time - samples[i].time <= .19;
    }
    int liveMask() const {
        int mask = 0;
        for (int i = 0; i < count; ++i)
            if (current(i))
                mask |= 1 << i;
        return mask;
    }
    bool retain(int index, unsigned pixel) const { return current(index) || !(pixel & transient); }
    void sample(uint64_t id, int quality, const Pose& camera, double yaw) {
        const auto& last = samples[head];
        if (rotary || session != id || !count || camera.time < last.time || camera.time > last.time + 3. ||
            length(camera.centre - last.centre) > 48.) {
            rotary = false;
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
