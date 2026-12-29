#pragma once
#include "RoofDock.h"

namespace tide {
// Coordinates in the roof's own frame. The same small set of clearances
// drives instancing and rotor contact. No index or mesh per rooftop.
struct RoofPlant {
    enum Kind { Tank, Dish, Cooler, AirHandler, Flue, Solar, Fans, Vacant };
    static constexpr double kerb = .254;
    // Clearance envelopes rounded up to the nearest centimetre. The scene
    // test checks these against the five shared meshes in Vehicles.inc.
    static V extent(Kind k) {
        static const V envelope[] = {
            {3.60, 4.93, 2.65}, {1.19, 1.41, 1.31}, {2.80, 1.20, 1.81}, {3.30, 1.62, 2.28}, {1.84, 2.43, .84}};
        return envelope[k];
    }
    static bool flatRoof(const Parcel& p) {
        return p.roof.form == RoofSpec::Level && p.use != Use::House && (p.floors >= 2 || p.use == Use::Works);
    }
    static double coping(const Parcel& p) { return .492 + .056 * int((p.id >> 13u) & 3u); }
    Kind kind = Vacant;
    int count = 0;
    double pitch = 0.;
    V bank{}, size{};
    RoofPlant(const Parcel& p, const Mass& top) {
        if (p.use == Use::Works || p.floors < 3)
            return;
        auto span = top.size;
        double sign = top.base.x < 0. ? 1. : -1.;
        bank = top.base + V(sign * span.x * .283, span.y, 0.);
        if ((p.id >> 9) % 3 == 0 && span.x > 13.6 && span.z > 8.7) {
            static constexpr Kind kits[] = {Cooler, Tank, AirHandler, Dish, Flue};
            kind = kits[(p.id >> 13) % 5];
            size = extent(kind);
            double separation = size.z + (kind == Cooler ? 1.36 : 1.06);
            bool multiple = (kind == Cooler || kind == AirHandler) && (p.use == Use::Business || (p.id & 4u));
            count = multiple ? std::clamp(int((span.z - 2.) / separation), 1, 3) : 1;
            pitch = separation;
        } else if ((p.id >> 3) % 5 <= 1) {
            kind = Solar;
            double depth = std::min(2.07, span.z * .192);
            size = {span.x * .289, .183 + .213 * depth, .978 * depth + .025};
            count = 3;
            pitch = depth * 1.251;
        } else {
            kind = Fans;
            count = 1 + int((p.id >> 10) % 3);
            pitch = std::min(2.79, span.z * .266);
            size = {std::min(2.32, span.x * .255), .953, pitch * .83};
        }
        // Preserve the original landing column through every setback.
        // There may be less usable room on the inward side of a tower
        // than the dimensions of the top floor alone suggest.
        double start = std::max(.893, sign * top.base.x + .073 * span.x);
        double end = sign * top.base.x + .5 * span.x - kerb - .134;
        if (end - start < size.x) {
            if (kind == Solar && end - start >= 1.84)
                size.x = end - start;
            else {
                count = 0;
                kind = Vacant;
                return;
            }
        }
        bank.x = sign * std::max(start + .5 * size.x, std::min(sign * bank.x, end - .5 * size.x));
        while (count > 0 && size.z + (count - 1) * pitch > span.z - 2. * (kerb + .095))
            --count;
    }
    V anchor(int i) const { return bank + V(0., 0., (i - (count - 1) * .5) * pitch); }
    bool covers(V q, double r) const {
        if (!count || std::abs(q.x - bank.x) > size.x * .5 + r)
            return false;
        for (int i = 0; i < count; ++i)
            if (std::abs(q.z - anchor(i).z) <= size.z * .5 + r)
                return true;
        return false;
    }
    // Low factory skylights and extractors share the warehouse footprint.
    // A change in draw distance must not move the row under a flying drone.
    struct Factory {
        V span;
        int strips;
        double run;
        explicit Factory(V size)
            : span(size), strips(std::clamp(int(size.x / 10.), 1, 5)), run(std::min(size.z * .638, 21.)) {}
        V light(int i) const {
            return {span.x * .808 * ((i + .5) / strips - .5), span.y + .231, -span.z * .08};
        }
        V fan(int s) const { return {span.x * s * .251, span.y + .014, span.z * .356}; }
        double obstacle(V q, double r) const {
            for (int side : {-1, 1}) {
                auto d = q - fan(side);
                auto size = extent(side < 0 ? Cooler : Flue);
                if (std::abs(d.x) <= size.x * .5 + r && std::abs(d.z) <= size.z * .5 + r)
                    return size.y + .014;
            }
            if (std::abs(q.z + span.z * .08) <= run * .5 + r)
                for (int i = 0; i < strips; ++i)
                    if (std::abs(q.x - light(i).x) <= 1.307 + r)
                        return .525;
            return 0.;
        }
    };
    // Return height above the upper roof. Leave service aisles and
    // the approach to the landing pad clear, including on stepped towers.
    static double obstacle(const Parcel& p, const Structure& form, V q, double r) {
        auto& top = form.masses[form.walls - 1];
        double dx = top.size.x * .5 - std::abs(q.x - top.base.x);
        double dz = top.size.z * .5 - std::abs(q.z - top.base.z);
        double edge = std::min(dx, dz);
        if (edge < -r)
            return 0.;
        double h = edge < kerb + r ? coping(p) : 0.;
        if (p.use == Use::Works)
            return std::max(h, Factory(p.size).obstacle(q, r));
        if (RoofDock::candidate(p)) {
            RoofDock dock(p, form);
            if (dock.id >= 0)
                return dock.panel(q, r) ? RoofDock::height : h;
        }
        RoofPlant plant(p, top);
        return plant.covers(q, r) ? std::max(h, plant.size.y) : h;
    }
};
} // namespace tide
