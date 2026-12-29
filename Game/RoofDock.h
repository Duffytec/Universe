#pragma once
#include "Districts.h"

namespace tide {
// A zero-storage service point on a district roof. Distances here are in
// the same unrotated lot frame used by Quarter::lot and districtSupport.
// The cell grid, plot addresses and building footprints never change.
struct RoofDock {
    int id = -1;
    // The flight computer stores a zero-based slot. Use this display
    // number on the chart, in the flight instruments and in prompts.
    static constexpr int number(int slot) { return slot + 1; }
    V deck{}, bank{};
    static constexpr double half = 2.684, spacing = 2.14;
    static constexpr double width = 2.12, height = .802, depth = 1.157;

    static bool candidate(const Parcel& p) {
        if (p.floors < 2 || p.roof.form != RoofSpec::Level || p.use == Use::Works || p.use == Use::House)
            return false;
        uint32_t roll = p.id * 0x6edd0e9bu;
        roll ^= roll >> 16;
        return (roll & 63u) < (p.use == Use::Business ? 15u : p.use == Use::Flats ? 7u : 3u);
    }
    RoofDock(const Parcel& p, const Structure& form) {
        if (!form.walls || !candidate(p))
            return;
        auto& top = form.masses[form.walls - 1];
        if (top.size.x < 14.9 || top.size.z < 9.45)
            return;
        // Stair tower on one side, three PV modules on the other.
        double side = top.base.x < 0. ? 1. : -1.;
        V centre{top.base.x, top.roof(), top.base.z};
        deck = centre + V(side * (form.lift ? .96 : 0.), 0., 0.);
        bank = centre + V(side * (top.size.x * .5 - 2.03), 0., 0.);
        id = 12 + int((p.id >> 5) % 87u);
    }
    // Box around each panel and its two stands. Leave the gaps walkable.
    bool panel(V local, double margin) const {
        if (id < 0 || std::abs(local.x - bank.x) > width * .5 + margin)
            return false;
        double d = std::abs(local.z - bank.z);
        return std::min(d, std::abs(d - spacing)) <= depth * .5 + margin;
    }
};
// Point lookups inspect only the four plots of the current block.
int districtCharger(V p, V& centre);
} // namespace tide
