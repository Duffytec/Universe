#pragma once
#include "Quarters.h"

namespace tide {
// A colour family for a few adjoining blocks, plus a separate paint
// choice for each address. Nothing is added to the on-disk city record.
struct Streetfront {
    uint32_t seed;
    unsigned zone, family;
    Streetfront(const Quarter& block, uint32_t id)
        : seed(id * 0x27d4eb2du), zone(block.climate), family(block.finish) {
        seed ^= seed >> 15;
    }
    V render(V tone, int layer) const {
        if (layer > 5 || layer == 2 || layer == 3)
            return tone;
        // Multipliers for baked masonry albedo, not emissions. A darker
        // dado, reveal or cornice uses a separate painted material.
        constexpr double colours[][3] = {{1.86, 1.83, 1.76}, {1.57, 1.61, 1.62}, {1.34, 1.42, 1.39},
                                         {1.81, 1.68, 1.46}, {2.03, 1.66, 1.17}, {1.66, 1.32, 1.08},
                                         {1.98, 1.89, 1.61}, {1.25, 1.07, .97},  {1.71, 1.43, 1.29},
                                         {1.19, 1.36, 1.46}, {1.23, 1.47, 1.43}, {1.67, 1.79, 1.78}};
        constexpr int tones[4][8] = {{0, 3, 1, 8, 2, 9, 3, 4},
                                     {4, 3, 5, 6, 7, 3, 6, 8},
                                     {1, 8, 7, 3, 0, 9, 5, 2},
                                     {11, 10, 0, 6, 3, 1, 8, 9}};
        auto& paint = colours[tones[zone][(seed & 7u) < 4 ? family : (seed >> 11) & 7u]];
        V tint(paint[0], paint[1], paint[2]);
        return mix(tone, tint * (.89 + .008 * ((seed >> 21) & 31u)), layer < 2 ? .81 : .46);
    }
    V enamel(unsigned bay = 0) const {
        static const V colour[] = {{.219, .314, .293}, {.263, .338, .396}, {.52, .237, .151},
                                   {.672, .481, .259}, {.362, .384, .346}, {.446, .186, .157},
                                   {.215, .244, .257}, {.415, .479, .451}};
        return colour[((seed >> 12) + family + bay * 3u) & 7u];
    }
    // Only a face directly overlooking a road can have a shop. An entry
    // or a second lot never loses its access strip to a display window.
    struct Face {
        V normal;
        double span, depth, setback;
        bool active, retail;
    };
    Face face(const Quarter::Plot& plot, unsigned edges, int side) const {
        V normal = side < 2 ? V(side ? 1. : -1., 0., 0.) : V(0., 0., side == 3 ? 1. : -1.);
        double w = side < 2 ? plot.depth : plot.width, d = side < 2 ? plot.width : plot.depth;
        double gap = CityPage::step * .5 - normal.x * plot.x - normal.z * plot.z - d * .5;
        bool active = gap <= 22. && (edges & (1u << side));
        const auto hash = (seed + uint32_t(side) * 0x91e10da5u);
        unsigned chance = zone == Quarter::Humid ? 9u : zone == Quarter::Cold ? 4u : 6u;
        bool shop = active && gap <= 17. && w >= 14. && plot.storeys >= 2 &&
                    plot.ramp != Quarter::Plot::terrace && (!plot.graded() || std::abs(plot.grade()) < .082) &&
                    (plot.layer < 2 || plot.layer == 4 || plot.layer == 5) && ((hash >> 17) & 15u) < chance;
        return {normal, w, d, gap, active, shop};
    }
};
} // namespace tide
