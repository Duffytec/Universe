#pragma once
#include "Districts.h"

namespace tide {
// Local to the starting basin. All metres are measured from the same datum as
// the cargo quay. The north carriageway turns into the two waterside streets.
// Keep this data immutable: it is read by terrain workers and the car solver.
struct Esplanade {
    static constexpr double level = 0., toe = -6.8, top = -12.8, foot = -28.8;
    static constexpr double edge = 153.2, inland = 169., north = -121., back = -144., end = 219.;
    static constexpr double lane = 161.5, bend = 9.5, street = -126.6, half = 3.16;
    static double ramp(double z) { return level + (.55 - level) * saturate((z - foot) / (top - foot)); }
    static bool covers(double x, double z) {
        double a = std::abs(x);
        return a <= inland && z >= back && (z <= north || (a >= edge && z <= (x < 0. ? toe : end)));
    }
    static double height(double x, double z) { return x < 0. ? ramp(z) : level; }
    static constexpr double freight = 21.42;
    static bool westAisle(double x, double z) {
        return std::abs(x + lane) < half + 1.1 && z >= toe && z <= freight + 7.;
    }
    static V cargo() { return {-lane, .55, freight}; }
    // Keep the approach to the gantry on the clear side of its seaward
    // rail. The centreline serves the road chart and the driver.
    using Axis = std::array<V, 16>;
    static Axis route(int side) {
        Axis line{};
        line[0] = {14., level, street};
        for (int j = 0; j <= 10; ++j) {
            double a = pi * .05 * j;
            line[j + 1] = {side * (lane - bend + bend * sin(a)), level, street + bend - bend * cos(a)};
        }
        if (side < 0) {
            line[12] = {-lane, level, foot};
            line[13] = {-lane, .55, top};
            line[14] = {-lane, .55, toe};
            line[15] = cargo();
        } else {
            for (int i = 12; i < 16; ++i)
                line[i] = {lane, level, street + bend + (end - 11. - street - bend) * (.25 * (i - 11))};
        }
        return line;
    }
    static Pavement road(double x, double z, Pavement fallback) {
        if (westAisle(x, z))
            return {float(x + lane), 0.f, float(half), 80.f};
        if (!covers(x, z))
            return fallback;
        // Distance and normal to an arc with two tangent streets.
        double ax = std::abs(x), dx = ax - (lane - bend), dz = z - (street + bend);
        double lateral = ax - lane, along = z - street;
        if (dx < 0.)
            lateral = 0.;
        else if (dz > 0.)
            along = 0.;
        else {
            double r = std::hypot(dx, dz);
            double scale = 1. - bend / std::max(.001, r);
            if (r < .001)
                return fallback;
            lateral = dx * scale;
            along = dz * scale;
        }
        double d2 = lateral * lateral + along * along;
        if (d2 > 64. || (fallback.width > 0.f &&
                         (fallback.paved() || fallback.dx * fallback.dx + fallback.dz * fallback.dz < d2)))
            return fallback;
        return {float(x < 0. ? -lateral : lateral), float(along), float(half), float(std::abs(x - 14.) - 5.43)};
    }
    struct Deck {
        double x0, x1, z0, z1;
    };
    static constexpr std::array<Deck, 5> decks{{{-inland, inland, back, north},
                                                {edge, inland, north, end},
                                                {-inland, -edge, north, foot},
                                                {-inland, -edge, foot, top},
                                                {-inland, -edge, top, toe}}};
    enum Kind {
        Rail,
        Tree,
        Lantern,
        Hut,
        Canopy,
        Skylight,
        Bollard,
        Seat,
        Planter,
        Stop,
        Cycle,
        Standpipe,
        Bin,
        Kiosk
    };
    struct Part {
        Kind kind;
        V base, size;
        double yaw;
        int variant;
        V span() const { return yaw == 0. ? size : V{size.z, size.y, size.x}; }
    };
    // Bottom-centred bounds are also used for obstruction and roof contact.
    // No per-frame creation or common random stream with other scenery.
    template <class Emit> static void visit(Emit emit) {
        auto piece = [&](Kind what, V base, V size, double turn = 0., int id = 0) {
            emit(Part{what, base, size, turn, id});
        };
        // Low ferry hall, offices and storage are separate buildings, with
        // public passages to the second street and the highway on-ramp.
        constexpr double hall[][4] = {{-132., 29., 4.87, 1.}, {-94., 36., 6.28, 0.}, {-64., 16., 4.48, 3.},
                                      {-30., 37., 5.32, 2.},  {44., 29., 5.22, 1.},  {76., 22., 4.34, 3.},
                                      {119., 41., 6.75, 0.}};
        for (auto& a : hall) {
            double x = a[0], width = a[1], h = a[2];
            int type = int(a[3]);
            piece(Hut, {x, level, -133.29}, {width, h, 5.24}, 0., type);
            piece(Canopy, {x, level + h, -132.66}, {width + 1.15, .318, 7.18}, 0., type);
            if (type == 0 || type == 2) {
                int n = int(width / 6.);
                for (int i = 0; i < n; ++i)
                    piece(Skylight, {x + width * ((i + .5) / n - .5), level + h + .318, -132.79},
                          {2.919, 1.163, 5.928}, 0., type);
            }
        }
        // Local u runs along the rail, w points inland. Keep the crossing
        // and the maintenance entrances unobstructed.
        auto shore = [&](int which, double start, double last) {
            double yaw = which * pi * .5;
            auto frame = [&](double u, double w) {
                double x = which ? which * (edge + w) : u, z = which ? u : north - w;
                return V{x, height(x, z), z};
            };
            for (double s = start; s <= last - 8.; s += 8.) {
                int k = int((s - start) / 8.);
                bool bridge = which < 0 && std::abs(s + 85.) < 8.;
                auto gap = [&](double u, double width) { return !which && std::abs(u - 14.) < 7.54 + width; };
                if (gap(s + 4., 4.))
                    continue;
                double w = which ? 1.44 : .803;
                if (k % 6 != 1 && !(which < 0 && s + 8. > foot))
                    piece(Rail, frame(s + 4., .264), {7.982, 1.133, .128}, yaw, k);
                else
                    for (double dx : {1.39, 6.61})
                        piece(Bollard, frame(s + dx, .762), {.469, .654, .466}, yaw, k);
                if (bridge || gap(s + 4., 5.8))
                    continue;
                if (k % 3 == 0 && !(which < 0 && s > foot - 11.))
                    piece(Lantern, frame(s + 3., w), {.209, 5.98, .209}, yaw, k);
                else if (which || k % 3 == 2) {
                    auto p = frame(s + 4., which ? 3.22 : 1.384);
                    if (!which && std::abs(p.x - 14.) < 13.5)
                        continue;
                    piece(Tree, p, {.314, 5.65, .314}, yaw, k);
                    if (which && k % 4 == 1)
                        piece(Planter, frame(s + 4., 3.22), {2.61, .45, 1.353}, yaw, k);
                }
                if (which && k % 4 == 2 && s + 7. < last && !(which < 0 && s > foot - 11.))
                    piece(Seat, frame(s + 6.9, 1.58), {1.8, .918, .684}, yaw, k);
            }
        };
        shore(0, -152., 152.);
        shore(-1, -117., -12.);
        shore(1, -117., 216.);
        // A pair of sheltered stops outside the first junction. The old
        // cable risers line up with the access walk, not the traffic lane.
        for (int side : {-1, 1}) {
            double face = -side * pi * .5;
            double x = 14. + 7.594 * side;
            for (int j = 0; j < 18; ++j) {
                double z = -138.15 - 8.43 * j;
                if (j == 2) {
                    piece(Stop, {x, -.029, z}, {4.637, 2.50, 1.662}, face);
                    piece(Bin, {x, -.029, z + 3.39}, {.529, .97, .45}, face);
                    if (side < 0)
                        piece(Kiosk, {x, -.029, z - 3.451}, {1., 1.83, .772}, face);
                    continue;
                }
                if (j % 3 == 0)
                    piece(Lantern, {x, -.027, z}, {.21, 5.98, .21}, face);
                else if (j % 4 == 1 || j % 5 == 0) {
                    piece(Tree, {x, -.028, z}, {.314, 5.65, .314}, face);
                    piece(Planter, {x, -.029, z}, {2.61, .45, 1.353}, face);
                } else if (j == 4 || j == 8) {
                    piece(Cycle, {x, -.024, z}, {.625, 1.148, 1.871});
                    piece(Cycle, {x + .79 * side, -.026, z + .268}, {.625, 1.148, 1.871});
                }
            }
        }
        for (int side : {-1, 1}) {
            for (int n = 0; n < ((side < 0) ? 2 : 7); ++n) {
                double z = -99. + 44. * n;
                double x = side * 166.094;
                if (n % 3 == 1) {
                    piece(Stop, {x, 0., z}, {4.637, 2.50, 1.662}, -side * pi * .5);
                    piece(Bin, {x, 0., z - 3.249}, {.529, .97, .45}, -side * pi * .5);
                } else {
                    piece(Cycle, {x, 0., z}, {.625, 1.148, 1.871});
                    piece(Cycle, {x, 0., z + 2.261}, {.625, 1.148, 1.871});
                    piece(Standpipe, {x, 0., z - 3.022}, {.39, .829, .39});
                }
            }
        }
    }
};
} // namespace tide
