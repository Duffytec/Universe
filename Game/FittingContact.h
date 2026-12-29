#pragma once
#include "Streetfront.h"

namespace tide {
// Local metre envelopes of the rigid parts of the CC0 modules in
// tools/vehicles/fittings.py, measured before fitting each bay. Cloth,
// cables and trim are visual. Leave room both below and inside a balcony.
struct FittingContact {
    struct Solid {
        float left, right, bottom, top, inside, outside;
    };
    static constexpr Solid parts[] = {
        {-1.8f, -1.f, .35f, .9f, .04f, .336f},        {-1.425f, 1.425f, .69f, 2.62f, 0.f, .655f},
        {-1.48f, 1.48f, 2.62f, 2.85f, 0.f, .77f},     {1.84f, 2.46f, .55f, 1.f, .04f, .28f},
        {-2.98f, 2.98f, 0.f, .22f, .015f, 1.35f},     {-2.94f, 2.94f, .22f, 1.29f, 1.265f, 1.315f},
        {-2.945f, -2.895f, .22f, 1.29f, .06f, 1.29f}, {2.895f, 2.945f, .22f, 1.29f, .06f, 1.29f},
        {-2.4f, -1.6f, .24f, .79f, .27f, .586f},      {-.9f, -.3f, .22f, 1.08f, .215f, .785f},
        {-2.625f, -2.075f, 2.35f, 2.75f, .04f, .3f},  {-2.4f, -1.7f, .3f, .8f, .04f, .356f},
        {-1.75f, -.95f, 1.85f, 2.4f, .04f, .356f},    {-1.15f, -.35f, .45f, 1.f, .04f, .316f},
        {-.26f, .46f, 1.7f, 2.2f, .04f, .316f},       {.1f, .9f, .35f, .9f, .04f, .356f},
        {1.65f, 2.25f, 2.45f, 2.85f, .04f, .34f},     {2.15f, 2.75f, .4f, .85f, .01f, .18f},
    };
    static constexpr unsigned index[]{0, 1, 4, 10, unsigned(std::size(parts))};
    static double outside(V q, const Quarter::Plot& plot) {
        return std::max(std::abs(q.x) - plot.width * .5, std::abs(q.z) - plot.depth * .5);
    }
    template <bool overhead>
    static void test(double& best, const CityPage& area, const Quarter& block, const Quarter::Plot& plot,
                     const Parcel& lot, V q, double radius, bool landing) {
        if (RoofFrame::isRow(lot))
            return;
        Streetfront style(block, lot.id);
        unsigned profile = style.facade(plot, area.lettering);
        if (!Streetfront::modular(profile))
            return;
        Streetfront::Elevation floors(lot);
        if (floors.levels < 2)
            return;
        double zTop = std::min(radius, .24) + q.y;
        if (!overhead && !landing && (zTop < floors.foot(1) || q.y >= floors.height))
            return;
        for (int side = 0; side < 4; ++side) {
            auto f = style.face(plot, area.edges(block.cell), side);
            if (!f.active)
                continue;
            double depth = q.Dot(f.normal) - .5 * f.depth - floors.offset;
            if (depth < -radius || depth > radius + 1.35)
                continue;
            double u = q.z * f.normal.x - q.x * f.normal.z + f.span * .5;
            int n = floors.columns(f.span);
            double width = f.span / n, sx = width / 6., sy = floors.band / 3.;
            int begin = std::max(0, int(std::floor((u - radius) / width)));
            int end = std::min(n - 1, int(std::floor((u + radius) / width)));
            for (int k = begin; k <= end; ++k) {
                double x = u - (k + .5) * width;
                for (int level = 1; level < floors.levels; ++level) {
                    double base = floors.foot(level);
                    if (!overhead && base > q.y + .46)
                        break;
                    if ((overhead || !landing) && base + floors.band < q.y - .002)
                        continue;
                    unsigned type = Streetfront::unit(profile, k, level);
                    for (unsigned j = index[type]; j < index[type + 1]; ++j) {
                        auto& item = parts[j];
                        if (x + radius < item.left * sx || x - radius > item.right * sx ||
                            depth + radius < item.inside || depth - radius > item.outside)
                            continue;
                        double low = base + item.bottom * sy, high = base + item.top * sy;
                        if constexpr (overhead) {
                            if (low >= q.y - .002)
                                best = std::min(best, lot.base.y + low);
                        } else if (landing ? low <= q.y && high <= q.y + .46 : low < zTop && high > q.y)
                            best = std::max(best, lot.base.y + high);
                    }
                }
            }
        }
    }
};
} // namespace tide
