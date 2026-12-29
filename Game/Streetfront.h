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
    // The regional preset biases the choice. Neighbouring lots keep their
    // own fenestration and finishes, even across floating-origin shifts.
    enum : unsigned { Standard = 0, Precast = 1, Stone = 17, Boards = 18, Gables = 19 };
    // Last five codes have no street-level fitting bits. Neighbouring
    // buildings can share an era, but change the frame on individual lots.
    enum : unsigned { Ribbon = 27, Fins = 28, Glazed = 29, Bays = 30, Gallery = 31 };
    static unsigned tower(uint32_t address, unsigned levels, bool office, unsigned climate, unsigned era,
                          bool east) {
        unsigned key = address * 0x9e3779b9u;
        key ^= key >> 16;
        unsigned coin = (key >> 8) % 100u;
        bool hot = climate == Quarter::Humid || climate == Quarter::Dry;
        if (office) {
            if (coin < 18u)
                return Standard;
            // Repetitive floors suit a ribbon. Sun-facing fins and full
            // curtain walls are more frequent on the taller core buildings.
            unsigned form = (key & 7u) < 3u ? era : (key >> 4) & 7u;
            if (form < 2u || (form == 2u && levels <= 9))
                return Ribbon;
            if (form <= 4u || (hot && form == 5u))
                return Fins;
            return Glazed;
        }
        if (levels < 5 || coin < (east ? 29u : hot ? 36u : 47u))
            return Standard;
        unsigned bank = (key & 7u) < 3u ? era : (key >> 18) & 7u;
        return bank < (hot ? 3u : climate == Quarter::Cold ? 7u : 5u) ? Bays : Gallery;
    }
    // Four possible row lengths per direction fit in the existing profile.
    static unsigned rowProfile(const Parcel& lot) {
        return Gables + (RoofFrame::houses(lot) - 3) / 2 + (lot.roof.turned ? 4 : 0);
    }
    unsigned facade(const Quarter::Plot& b, unsigned language) const {
        if (b.layer >= 6 || (b.layer >= 4 && b.storeys >= 5)) {
            bool eastern = language >= 1 && language <= 7;
            unsigned type = tower(seed, b.storeys, b.layer >= 6, zone, family, eastern);
            if (type != Standard || b.layer >= 6)
                return type;
        }
        return streetFinish(b, language);
    }
    // The tour scores addresses with the original ground-floor details.
    // An upper-floor treatment must not reroll the player's starting site.
    unsigned streetFinish(const Quarter::Plot& b, unsigned language) const {
        if (b.layer >= 6 || b.layer == 2 || b.layer == 3)
            return Standard;
        bool eastern = language >= 1 && language <= 7;
        bool southern = language == 8 || zone == Quarter::Dry;
        bool historic = (language >= 9 && language <= 13) || language == 15;
        unsigned roll = (seed >> 15) % 100u;
        if (!historic && b.storeys >= 2 && b.storeys <= 4 &&
            roll < (eastern                  ? 77u
                    : southern               ? 48u
                    : zone == Quarter::Humid ? 42u
                                             : 6u))
            return Precast + ((seed >> 5) & 15u);
        if (b.layer < 2 && b.storeys <= 3 && !southern && !eastern && language != 12 &&
            roll >= (zone == Quarter::Cold ? 46u
                     : historic            ? 85u
                                           : 71u))
            return Boards;
        if (b.storeys >= 2 && !eastern && roll < (historic ? 53u : southern ? 73u : 37u))
            return Stone;
        return Standard;
    }
    static bool modular(unsigned profile) { return profile >= Precast && profile < Stone; }
    // Paired with the column and storey selection in facade.glsl.
    // Vertical service risers stay in one stack, never in the ground-floor doorway.
    static unsigned unit(unsigned key, int column, int level) {
        if (level == 0)
            return 0;
        int stack = (column * 5 + int(key) * 3) % 11;
        if (stack == 5 && level > 1)
            return 3;
        if ((stack == 2 || stack == 6 || stack == 8) && level > 1)
            return 2;
        return (stack + level * 3 + int(key)) % 7 < 2 ? 1 : 0;
    }
    // Feet of a storey refer to the finished floor. The plinth continues
    // 32 cm below grade. Keep this fit in sync with facade.glsl.
    struct Elevation {
        double height, band;
        int levels;
        explicit Elevation(const Parcel& lot) {
            height = structure(lot).masses[0].size.y - ridge(lot);
            levels = std::max(1, int(std::floor((height + .32) / 3.16 + .405)));
            band = (height + .32) / levels;
        }
        static int columns(double span) { return std::max(1, int(std::floor(span / 6. + .5))); }
        double foot(int level) const { return band * level - .32; }
        static constexpr double offset = .009;
    };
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
    // Only add parking to the low-rise ring on a graded, unobstructed
    // frontage. Leave some blocks planted, even within busy districts.
    static bool motorCourt(const Quarter& block, int index) {
        const auto& p = block.plots[index];
        if (p.storeys > 4)
            return true;
        if (!block.verge || !p.storeys || p.layer == 2 || p.layer == 3 || !p.graded() ||
            std::abs(p.grade()) > .087)
            return false;
        unsigned key = block.address(index);
        unsigned roll = ((key ^ (key >> 13)) * 0x745d9f3bu) >> 28;
        return roll < (p.storeys == 1 ? 5u : p.layer >= 4 ? 14u : 11u);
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
    // Low five bits select a cladding. Four more tell the shader which
    // faces have real fittings. The rest use an orthographic projection.
    unsigned dress(unsigned profile, const Quarter::Plot& plot, unsigned edges, V delta, int quality) const {
        if (!modular(profile))
            return profile;
        // Include the largest stale-centre radius of the moving cache so
        // even economy settings show the geometry beside the player.
        const double range = quality == 2 ? 117. : quality == 1 ? 89. : 68.;
        if (std::abs(delta.x) > range + .5 * plot.width || std::abs(delta.z) > range + .5 * plot.depth ||
            delta.y > range + plot.storeys * 3.16 || delta.y < -range)
            return profile;
        unsigned code = profile;
        for (int side = 0; side < 4; ++side) {
            auto f = face(plot, edges, side);
            if (!f.active)
                continue;
            double front = delta.Dot(f.normal) - .5 * f.depth;
            double beside = std::max(0., std::abs(delta.z * f.normal.x - delta.x * f.normal.z) - .5 * f.span);
            if (front * front + beside * beside <= range * range)
                code |= 32u << side;
        }
        return code;
    }
};
} // namespace tide
