#pragma once
#include "Basis.h"
#include <array>
namespace tide {
// Flight hardware invented for the game. Volumes are solid-equivalent litres
// of the same two stock feeds used by the fabricator. SI for flight data.
// The launch provider supplies both expendable stages and all propellants.
struct Loadout {
    enum Slot { Cabin, Motor, Reservoir, Booster, Upper, Count };
    std::array<int, Count> pick{};
    static constexpr int choices(int slot) { return slot == Cabin ? 6 : 3; }
    bool valid() const {
        for (int i = 0; i < Count; ++i)
            if (pick[i] < 0 || pick[i] >= choices(i))
                return false;
        return true;
    }
    struct Cell {
        const char* name;
        double frame, wiring;
    };
    struct Body {
        Cell part;
        V span, inertia;
        double liftArea;
    };
    struct Engine {
        Cell part;
        double force, speed, boosted, rapid;
    };
    struct Fuel {
        Cell part;
        double kg;
    };
    struct Stage {
        const char* name;
        double empty, loadedFuel, newtons, airLoss, impulse, ispLoss, drag;
        double width, length;
        int bells;
        double thrust(double atm) const { return newtons - airLoss * atm; }
        double isp(double atm) const { return impulse - ispLoss * atm; }
    };
    inline static const Body hulls[] = {
        {{"远潮", 1510, 120}, {6.42, 2.891, 6.354}, {1., 1.3, .68}, 34.},
        {{"雨燕", 1300, 98}, {7.68, 2.76, 7.14}, {1.09, 1.58, .89}, 39.5},
        {{"天港", 1790, 161}, {6.04, 3.22, 7.82}, {1.62, 1.49, .71}, 36.},
        {{"轨道翼", 2020, 206}, {7.496, 4.869, 11.769}, {2.46, 2.98, 1.09}, 47.4},
        {{"双子座", 1168, 119}, {3.586, 4.008, 6.796}, {.846, .848, .532}, 21.6},
        {{"阿波罗", 1450, 158}, {3.382, 3.828, 7.813}, {1.067, 1.09, .639}, 23.2}};
    static_assert(std::size(hulls) == 6);
    bool orbiter() const { return pick[Cabin] == 3; }
    bool imported() const { return pick[Cabin] >= 3; }
    double gearShift() const {
        constexpr double mount[] = {.004, .51, .846, .52, .352, .236};
        return mount[pick[Cabin]];
    }
    double stackShift() const { return imported() ? std::max(.0, .5 * body().span.z - 2.67) : 0.; }
    inline static constexpr Engine motors[] = {{{"双流", 620, 110}, 408000., 8120., 615000., 9150.},
                                               {{"长弧", 360, 180}, 253000., 10640., 387000., 11800.},
                                               {{"炬火", 790, 145}, 628000., 6970., 892000., 7630.}};
    inline static constexpr Fuel tanks[] = {
        {{"标准", 510, 10}, 9600.}, {{"短舱", 400, 8}, 7200.}, {{"远航", 714, 12}, 13700.}};
    inline static constexpr Stage stages[2][3] = {
        {{"泷九", 28000., 334000., 8400000., 600000., 321., 26., 6.5, 1., 1., 9},
         {"泷七", 22700., 280000., 7120000., 515000., 329., 26., 5.5, .935, .94, 7},
         {"泷十三", 37300., 423000., 10960000., 802000., 317., 25., 7.7, 1.123, 1.096, 13}},
        {{"苍穹", 7300., 108000., 1460000., 0., 446., 0., 4.3, 1., 1., 1},
         {"弦月", 6600., 96500., 1250000., 0., 466., 0., 3.91, .947, .989, 1},
         {"双子", 8820., 127000., 1840000., 0., 428., 0., 4.9, 1.074, 1.028, 2}}};
    static const char* label(int slot, int i) {
        if (slot == Cabin)
            return hulls[i].part.name;
        if (slot == Motor)
            return motors[i].part.name;
        if (slot == Reservoir)
            return tanks[i].part.name;
        return stages[slot - Booster][i].name;
    }
    const Body& body() const { return hulls[pick[Cabin]]; }
    const Engine& motor() const { return motors[pick[Motor]]; }
    const Fuel& tank() const { return tanks[pick[Reservoir]]; }
    const Stage& stack(int level) const { return stages[level][pick[Booster + level]]; }
    Cell material(bool fast) const {
        auto a = body().part, b = motor().part, c = tank().part;
        return {a.name, a.frame + b.frame + c.frame - (fast ? 10. : 0.),
                a.wiring + b.wiring + c.wiring + (fast ? 15. : 0.)};
    }
    double dryMass() const {
        auto s = material(false);
        return 4.5 * s.frame + 3. * s.wiring;
    }
    double capacity() const { return tank().kg; }
    double thrust(bool fast) const { return fast ? motor().boosted : motor().force; }
    double exhaust(bool fast) const { return fast ? motor().rapid : motor().speed; }
    // Mount coordinates in the metre-scale body frame. The same seats are
    // used for the detailed mesh, inspection view and exhaust emitters.
    double upperEnd() const { return 3.5 + 14.3 * stack(1).length; }
    double firstEnd() const { return upperEnd() + 3.4 + 30.65 * stack(0).length; }
    // Main propulsor count and rear interfaces. Engine choice is total
    // installed thrust, split across all the nozzles of a particular body.
    int mainCount() const { return orbiter() ? 3 : pick[Cabin] == 5 ? 1 : 2; }
    V mount(int i) const {
        if (orbiter())
            return !i ? V(0., -.48, 3.957) : V(i == 1 ? -.522 : .522, -1.384, 4.344);
        if (pick[Cabin] == 4)
            return {i ? .68 : -.68, .213, 3.28};
        if (pick[Cabin] == 5)
            return {0., .213, 2.07173};
        return mainPort(i ? 1 : -1);
    }
    double engineLength() const {
        double length = pick[Cabin] == 5 ? 1.833009 : orbiter() ? .820442 : .697;
        return length * (pick[Motor] == 1 ? 1.233 : pick[Motor] == 2 ? .854 : 1.);
    }
    double engineRadius() const {
        double r = pick[Cabin] == 5 ? .96 : orbiter() ? .388 : .321;
        return r * (pick[Motor] == 1 ? 1.063 : pick[Motor] == 2 ? .92 : 1.);
    }
    V exhaustPoint(int i) const {
        return imported() ? mount(i) + V(0., 0., engineLength()) : plume(i ? 1 : -1);
    }
    V mainPort(int side) const {
        int i = pick[Cabin];
        return {side * 1.71, i == 0 ? .012 : i == 1 ? .053 : -.18, i == 0 ? 2.701 : i == 1 ? 3.1985 : 3.536};
    }
    V plume(int side) const {
        return mainPort(side) + V(0, 0, pick[Motor] == 1 ? .904 : pick[Motor] == 2 ? .647 : .011);
    }
    V stagePort(int level, int i) const {
        int n = stack(level).bells;
        if (level)
            return {n == 1 ? 0. : (i ? 1.047 : -1.047), 0., upperEnd() + .31};
        double r = 1.38 * stack(0).width, a = 2. * pi * i / (n - 1);
        if (n == 13) {
            r = i < 3 ? .623 : 1.673;
            a = i < 3 ? 2. * pi * i / 3. : 2. * pi * (i - 3) / 10. + .29;
        } else if (!i)
            r = 0.;
        return {r * cos(a), r * sin(a), firstEnd() + 1.5};
    }
    double bellSize(int level) const {
        return level ? (stack(1).bells == 1 ? 1.89 * stack(1).width : 1.42)
                     : (stack(0).bells == 13  ? .976
                        : stack(0).bells == 7 ? 1.16
                                              : 1.046);
    }
    // Stage reference is the aft lip of the longest bell plus 20 cm for
    // the hold-downs. The injector-to-lip length is packed in Vehicles.inc.
    static constexpr double nozzleLength = 1.388;
    double stackHeight(int level) const { return stagePort(level, 0).z + bellSize(level) * nozzleLength + .2; }
    V inertia() const {
        double pod = (capacity() - 9600.) / 9600.;
        double bell = (motor().part.frame - 620.) / 620.;
        return body().inertia + V(.043, .086, .116) * pod + V(.12, .12, .05) * bell;
    }
};
} // namespace tide
