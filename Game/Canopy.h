#pragma once
#include "Basis.h"

namespace tide {
struct Plant {
    F base;
    float h, cs, sn, tone, kind;
    // The city stream can lag by one block. Encode the last guaranteed
    // range in the spare fraction of a species ID before it reaches the
    // renderer. Grass already has its own dryness, and no range.
    void limit(double metres) { kind = float(int(kind)) + float(metres) * (1.f / 8192.f); }
    // Tree ranges use at most 1260 / 8192. During publication the upper
    // half stores a precomputed fade so the stride stays exactly 32 bytes.
    void dissolve(float amount) { kind = float(int(kind)) + .5f + .375f * std::clamp(amount, 0.f, 1.f); }
    float lost(double distance2) const {
        float code = kind - float(int(kind));
        if (code >= .5f)
            return (code - .5f) * (8.f / 3.f);
        double r = code * 8192.f;
        if (r <= 0. || distance2 <= r * r * .625)
            return 0.f;
        if (distance2 >= r * r)
            return 1.f;
        return float(smooth((distance2 / (r * r) - .625) / .375));
    }
};
static_assert(sizeof(Plant) == 32);

// Time and the vehicle's actual speed affect transition widths, not the
// underlying forest seed, physical sizes or visibility at the target tier.
struct LeafDetail {
    double grade = -1., pace = 0., previous = -1.;
    void begin(int quality, double speed, double now, bool live) {
        double dt = std::clamp(now - previous, 0., .045);
        bool reset = grade < 0. || !live || previous < 0. || now - previous > 1.5;
        double aim = smooth((speed - 6.) / 34.);
        if (reset) {
            grade = quality;
            pace = aim;
        } else {
            grade += std::clamp(quality - grade, -1.31 * dt, 1.31 * dt);
            pace += (aim - pace) * (1. - std::exp(-dt * 5.));
        }
        previous = now;
    }
    double level(double low, double mid, double high) const {
        return grade <= 1. ? low + grade * (mid - low) : mid + (grade - 1.) * (high - mid);
    }
    // d2 is squared distance in units of the reference switch radius.
    // Widen the band at road speeds. The two masks still sum to one.
    double card(double d2, int pass) const {
        double low = pass ? .76 : level(.64, .535, .535) - pace * .31;
        double high = pass ? 1.12 : level(1.49, 1.28, 1.28) + pace * .286;
        return smooth((d2 - low) / (high - low));
    }
};

// Only a live quality change needs the union. The normal street stream
// keeps the existing single-vector copy and shares no mutable job data.
struct CanopySwap {
    struct Pair {
        Plant tree;
        float oldKind, newKind;
    };
    std::vector<Pair> pairs;
    V origin{};
    double since = -1.;
    static constexpr double duration = .53;
    void reset() {
        pairs.clear();
        since = -1.;
    }
    void begin(const std::vector<Plant>& from, V originFrom, const std::vector<Plant>& to, V originTo,
               double now);
    bool append(std::vector<Plant>& out, V eye, V shift, double now);
};
} // namespace tide
