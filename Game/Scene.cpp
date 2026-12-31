#include "Scene.h"
#include "Dashboard.h"
#include "Steering.h"
#include "CockpitGlove.h"
#include "Windscreen.h"
#include "RearLens.h"
#include "Forecourt.h"
#include "RoofPlant.h"
#include "Streetfront.h"
#include "Signs.h"
#include "Greenway.h"
#include "Verge.h"
#include "PowerWay.h"
#include "Pocket.h"
#include "Parkland.h"
#include "Wharf.h"
#include "Promenade.h"
#include "Suburbs.h"
#include "Viaduct.h"
#include "Scenery.h"
#include <map>
#include <tuple>
#include "RangeDeck.h"
namespace tide {
namespace {
const V white(.86, .87, .84), pewter(.42, .49, .52), ink(.084, .117, .15), black(.028, .047, .067),
    glass(.08, .19, .24), amber(1, .40, .055), blue(.018, .51, .75), cyan(.13, .89, 1.), red(.99, .105, .025),
    sand(.66, .62, .51), mint(.31, .92, .72), brass(.66, .37, .14);
const V X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
struct Model {
    Lists& list;
    V p, u, v, w;
    Model(Lists& l, V pos = {}, double yaw = 0) : list(l), p(pos), u(right(yaw)), v(Y), w(-forward(yaw)) {}
    V axis(V a) { return u * a.x + v * a.y + w * a.z; }
    void put(V pos, V x, V y, V z, V col, Material mat, Shape shape) {
        list[shape].push_back({floats(p + axis(pos) - list.origin), floats(axis(x)), floats(axis(y)),
                               floats(axis(z)), floats(col), shape >= Sedan ? -1.f - float(mat) : float(mat)});
    }
    void box(V pos, V size, V col, Material mat = Metal, Shape shape = Box, double angle = 0) {
        put(pos, right(angle) * size.x, Y * size.y, -forward(angle) * size.z, col, mat, shape);
    }
    void stockPart(Shape shape, V shade = V(1.), Material finish = Finish) {
        const auto& info = stock(shape);
        box(info.centre, info.span, shade, finish, shape);
    }
    void rod(V a, V b, double r, V col, Material mat = Metal, Shape shape = Tube) {
        V j = unit(b - a), i = unit(j.Cross(std::abs(j.y) > .98 ? Z : Y)), k = i.Cross(j);
        put((a + b) * .5, i * (r * 2), b - a, k * (r * 2), col, mat, shape);
    }
    void gem(V a, V dim, V col, Material mat = Metal) { box(a, dim, col, mat, Bevel); }
    void tire(V pos, double r, double width, V col) {
        rod(pos - X * (width * .5), pos + X * (width * .5), r, col, Tread);
    }
};

void serviceApron(Lists& moving, int id, V eye) {
    V p = spaceport(id).deck;
    p.y = RangeDeck::top;
    Model m(moving, p);
    bool close = flat(eye, p) < 350.;
    V stripe[] = {white,
                  V(.082, .356, .536),
                  V(.857, .264, .123),
                  V(.207, .354, .356),
                  V(.174, .304, .479),
                  V(.192, .48, .34)};
    V color = stripe[id], paint(.74, .739, .682), hull(.104, .141, .171);
    // A service pontoon with a short loading bridge and a swimming ramp.
    const double x = RangeDeck::apronX, z = RangeDeck::apronZ, b = RangeDeck::bridgeZ;
    m.gem({x, -3.46, z}, {RangeDeck::halfX * 2., 6.18, RangeDeck::halfZ * 2.}, hull);
    m.box({x, -.225, z}, {RangeDeck::halfX * 2., .45, RangeDeck::halfZ * 2.}, pewter, ServiceDeck);
    m.box({20.625, -.24, b}, {15.75, .48, 4.4}, hull);
    auto ramp = m;
    ramp.p = p + V(RangeDeck::rampX, -RangeDeck::rampRise * .5, z + RangeDeck::halfZ + RangeDeck::rampRun * .5);
    ramp.w = unit(V(0., -RangeDeck::rampRise, RangeDeck::rampRun));
    ramp.v = ramp.w.Cross(X);
    ramp.box({0., -.12, 0.}, {4.4, .24, hypot(RangeDeck::rampRise, RangeDeck::rampRun)}, pewter);
    for (double side : {-1., 1.}) {
        double y = b + side * 2.16;
        m.rod({12.72, 1., y}, {28.58, 1., y}, .065, amber);
        m.box({x + side * 18.46, -.94, z}, {.16, .56, 35.64}, color);
        m.box({x, -.94, z + side * 17.97}, {36.74, .56, .16}, color);
    }
    // Insulated transfer tanks stand outside the cargo corridor.
    for (double q : {-7.09, -.91}) {
        V a(33., 0., q);
        m.rod(a, a + Y * 4.68, 2.91, paint);
        m.gem(a + Y * 4.68, {5.36, 1.57, 5.36}, paint);
        m.rod(a + Y * 3.32, a + Y * 3.86, 2.938, color);
        m.rod(a + Y * 5.09, a + Y * 5.51, .74, ink);
    }
    // Raised operations room and louvred plant below.
    m.box({60., 2.11, -4.}, {6.88, 4.22, 12.81}, paint, Concrete);
    m.box({60., 5.04, -4.}, {7.13, 1.77, 12.94}, V(.087, .139, .172), Panel);
    m.box({60., 6.05, -4.}, {7.32, .32, 13.08}, paint);
    auto dish = Model(moving, p + V(59., 6.21, -1.8), -1.38 + id * .33);
    dish.u *= 1.91;
    dish.w *= 1.91;
    dish.v *= 1.91;
    dish.stockPart(RoofDish);
    V mast(61., 6.21, -8.);
    m.gem(mast + Y * .88, {2.32, 1.76, 2.07}, hull);
    m.rod(mast, mast + Y * 6.62, .182, pewter);
    m.rod(mast + Y * 6.62, mast + Y * 8.82, .075, ink);
    m.gem(mast + Y * 8.86, {.21, .28, .21}, red, Light);
    m.box({60., 3.744, 2.61}, {7.4, .127, .92}, color);
    if (!close)
        return;
    for (double h : {3., 5., 6.42}) {
        V t = mast + Y * h;
        m.rod(t - X * 1.23, t + X * 1.23, .073, paint);
        m.rod(t - X * 1.23, t - X * 1.23 + Y * .67, .041, white);
    }
    // Fender posts sit below the top course and drain lines fall overboard.
    for (auto r : RangeDeck::rails) {
        V a{r.x, 0., r.z}, span{r.dx, 0., r.dz};
        m.rod(a + Y * 1.11, a + span + Y * 1.11, .054, amber);
        m.rod(a + Y * .58, a + span + Y * .58, .036, paint);
        int n = int(ceil(length(span) / 2.85));
        for (int j = 0; j <= n; ++j) {
            V at = a + span * (double(j) / n);
            m.rod(at, at + Y * 1.14, .058, hull);
            if (j % 2)
                continue;
            V d = at - V(x, 0., z);
            V outside = r.dx == 0. ? X * std::copysign(.348, d.x) : Z * std::copysign(.41, d.z);
            m.gem(at + outside - Y * 1.963, {.63, 2.78, .63}, V(.058, .075, .091), Tread);
            m.box(at + outside - Y * .887, {.652, .225, .652}, paint);
            m.box(at + outside - Y * 1.265, {.652, .225, .652}, amber);
        }
    }
    // Embarkation ramp handrails, striped posts and a light above the door.
    for (double side : {-1., 1.}) {
        V hand{side * 2.09, 1.02, 0.};
        ramp.rod(hand - Z * 7.32, hand + Z * 6.93, .063, amber);
        for (int j = 0; j < 6; ++j) {
            V foot{side * 2.09, 0., 2.84 * j - 7.22};
            ramp.rod(foot, foot + Y * 1.04, .062, paint);
        }
        m.rod({60. + side * 3.24, 0., 2.55}, {60. + side * 3.24, 4.18, 2.55}, .128, pewter);
        m.box({60. + side * 2.2, 1.779, 2.449}, {1.34, 1.372, .151}, hull, Louvre);
        m.gem({60. + side * 1.91, 3.289, 2.499}, {.877, .159, .192}, V(.941, .817, .562), Light);
    }
    for (int i = 0; i < 2; ++i) {
        double tx = 59.548 + .904 * i;
        m.box({tx, 1.18, 2.46}, {.897, 2.36, .126}, ink);
        m.box({tx, 1.18, 2.562}, {.817, 2.248, .079}, color);
        m.box({tx, 1.732, 2.636}, {.548, .551, .056}, glass, Glass);
        m.box({tx, 1.032, 2.675}, {.592, .048, .128}, white);
    }
    for (double side : {-1., 1.}) {
        double h = side < 0. ? -10.24 : 2.24;
        m.rod({32., .47, h}, {34., .47, h}, .226, hull);
        m.gem({33., .926, h}, {1.216, 1.851, .25}, color);
        for (double a : {-.42, .42})
            m.rod({33. + a, .9, h}, {33. + a, 3.29, h}, .117, white);
    }
    for (double side : {-1., 1.}) {
        double y = b + side * 2.16;
        m.box({20.63, .012, b + side * 1.87}, {15.75, .024, .158}, white, Paint);
        m.rod({12.72, .53, y}, {28.58, .53, y}, .037, white);
        for (int k = 0; k <= 7; ++k) {
            double x0 = 12.72 + 2.263 * k;
            m.rod({x0, 0., y}, {x0, 1.06, y}, .058, pewter);
        }
        for (double dir : {-1., 1.}) {
            V foot(x + side * 17., 0., z + dir * 16.6);
            m.rod(foot, foot + Y * 3.36, .11, white);
            m.gem(foot + Y * 3.47, {.24, .33, .24}, amber, Light);
        }

        m.rod({33. + 2.89 * side, .39, -8.79}, {33. + 2.89 * side, .39, 2.68}, .194, pewter);
    }
    for (int j = 0; j < 9; j++) {
        m.box({56.418, 5.016, -9.65 + 1.412 * j}, {.074, 1.65, .119}, paint);
    }
    m.box({60., 4.97, 2.524}, {7.08, 1.67, .032}, color, Paint);
    for (int j = 0; j < 6; j++)
        m.box({56.51, 1.03 + .286 * j, -4.}, {.091, .132, 9.14}, hull);
    for (int j = 0; j < 7; ++j)
        m.box({56.439, 4.981, -9.41 + j * 1.648}, {.048, .142, 1.298},
              j % 4 ? V(.981, .726, .36) : V(.337, .521, .608), Light);
    // Range ID repeated as a set of short deck bars.
    for (int j = 0; j < id; j++)
        m.box({30.19 + .667 * j, .017, 8.5}, {.36, .034, 3.8}, white, Paint);
    for (int j = 0; j < 10; j++)
        ramp.box({0., .017, 6.45 - 1.43 * j}, {4.31, .034, .107}, amber, Paint);
}

// A terminal is a small set of instanced shared meshes. Railings, ropes,
// painted bays and fenders drop out as the eye leaves the immediate shore.
void wharfModel(Lists& draft, const Berth& b, double d, double nearRange, double middle) {
    Model deck(draft, b.edge, b.yaw);
    const bool detail = d < nearRange + 128., mid = d < middle + 120.;
    const V concrete{.47, .465, .442}, paint{.794, .734, .601}, ochre{.884, .61, .168}, zinc{.416, .441, .431};
    auto part = [&](double x, double z, double h, double turn, Shape type, V shade = V(1.)) {
        Model item(draft, b.point(x, z, h), b.yaw + turn);
        item.stockPart(type, shade);
    };
    deck.box({0., -3.11, 38.}, {216., 6.22, 76.}, concrete, Concrete);
    double water = -2. - b.edge.y;
    part(b.shipX, b.shipZ, water, -pi * .5, FeederVessel);
    part(b.tugX, b.tugZ, water, -pi * .5, HarbourTug);
    for (int i = 0; i < b.cranes(); ++i)
        part(b.gantry(i), b.railZ, .023, 0., DockGantry);
    for (double x : {-101., 0., 101.})
        part(x, b.mastZ, 0., 0., YardMast);
    static const V weather[] = {{1., 1., 1.},      {.79, .91, .913},   {.727, .746, .849}, {.94, .731, .635},
                                {.772, .68, .528}, {.762, .741, .708}, {.64, .766, .667},  {.943, .892, .763}};
    for (int bay = 0; bay < 6; ++bay)
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 4; ++col) {
                uint32_t paint = b.storage(bay, row, col);
                if (!paint)
                    continue;
                part(b.yardX(bay, col), b.yardZ(row), .004, (paint & 512) ? pi : 0., DockStack,
                     weather[(paint >> 10) & 7]);
            }
    if (!mid)
        return;
    // Continuous rails at the 30.48 m gauge of the original crane. Leave
    // two unobstructed lanes under its legs and an exit behind the stacks.
    for (double z : {b.railZ - 15.24, b.railZ + 15.24}) {
        deck.box({0., .014, z}, {209., .025, .474}, ink, Asphalt);
        deck.box({0., .046, z}, {209., .075, .117}, zinc, Metal);
    }
    for (double z : {.43, 6.74, 32.85, 44.26, 66.86})
        deck.box({0., .023, z}, {210., .044, .135}, ochre, Paint);
    deck.box({0., -1.71, -.027}, {216., 3.47, .19}, V(.296, .306, .288), Concrete);
    deck.box({0., -.206, -.137}, {216., .457, .37}, pewter, Concrete);
    for (int i = -8; i <= 8; ++i) {
        double x = i * 12.4;
        deck.box({x, -1.926, -.404}, {1.423, 3.18, .651}, black, Tread);
        deck.box({x, .053, .932}, {.759, .139, .971}, zinc);
        deck.box({x, .31, .932}, {.479, .562, .475}, ochre, Metal, Tube);
        deck.box({x, .547, .932}, {.551, .169, .673}, ochre);
        if (!detail)
            continue;
        for (double dx : {-4., 0., 4.})
            for (double z : {13., 19.69, 26.36, 70.884})
                deck.box({x + dx, .021, z}, {2.21, .031, .118}, paint, Paint);
        deck.box({x, -.199, -.371}, {3.42, .353, .083}, ochre, Paint);
        for (int k : {-2, -1, 0, 1, 2})
            deck.box({x + k * .656, -.199, -.417}, {.291, .357, .04}, ink, Paint);
    }
    if (!detail)
        return;
    for (int bay = 0; bay < 6; ++bay) {
        for (int i = 0; i < 5; ++i)
            deck.box({b.yardX(bay, i) - 3.24, .021, 55.929}, {.144, .027, 19.74}, paint, Paint);
        for (int j = 0; j < 4; ++j)
            deck.box({b.yardX(bay, 1) + 3.24, .021, b.yardZ(j) - 3.29}, {26., .027, .139}, paint, Paint);
    }
    // Pairs of mooring lines from the bitts fore and aft, with a little sag.
    for (int i = 0; i < 4; ++i) {
        V p = i == 0   ? V{-76., water + 7.78, -9.58}
              : i == 1 ? V{48., water + 5.857, -6.6}
              : i == 2 ? V{69., water + 3.26, -6.8}
                       : V{95., water + 2.87, -5.74};
        for (int k : {0, 1}) {
            V end{12.4 * ((i == 0 ? -8 : i == 1 ? 4 : i == 2 ? 5 : 7) + k), .35, .8};
            V centre = (p + end) * .5 - Y * .314;
            deck.rod(p, centre, .068, sand, Tread, Box);
            deck.rod(centre, end, .068, sand, Tread, Box);
        }
    }
}

// Dimensions are in metres from the civil alignment, independent of LOD.
// Only the top needs skewed corners. Longitudinal beams and the two rows
// of rails share the same mitred ends as the lane surface.
void bridgeModel(Lists& draft, const BridgeSpan& s, double dist, double ground, double close, double medium) {
    Model m(draft);
    auto u = s.across();
    V axis = s.b - s.a, along{-u.z, 0., u.x};
    V stone{.583, .561, .529}, steel{.263, .315, .321}, zinc{.66, .665, .653};
    bool detail = dist < close + 76.;
    bool mid = dist < medium + 89.;
    double wide = s.width + s.lip, top = s.top;
    // Pack the two joint slopes in the colour attribute. No dedicated
    // vertex buffer. Re-use the same instanced box for every deck.
    m.put((s.a + s.b) * .5 + Y * (top - s.thickness * .5), u * (wide * 2.), Y * s.thickness, axis,
          {s.startSkew, s.endSkew, s.lip}, BridgeDeck, Box);
    auto beam = [&](double x, double y, double dx, double dy, V tint, Material finish) {
        V a = s.edge(x, 0.), b = s.edge(x, 1.);
        m.put((a + b) * .5 + Y * (top + y), u * dx, Y * dy, b - a, tint, finish, Box);
    };
    if (s.flyover && mid) {
        for (int side : {-1, 1}) {
            beam(side * s.width * .59, -.972, .75, .94, steel, Metal);
            beam(side * s.width * .59, -1.391, 1.13, .094, zinc, Metal);
        }
    }
    if (s.pier()) {
        double h = s.depth;
        auto col = mid ? Tube : Box;
        const double diameter = 2. * s.radius, cap = std::max(1.92, diameter + .418);
        for (int i : {-1, 1}) {
            V p = s.pile(i);
            m.put(p - Y * ((h + 1.28) * .5), u * diameter, Y * (h - 1.28), along * diameter, stone * .927,
                  Concrete, col);
            if (mid) {
                if (h > 7.9)
                    m.put(p - Y * (h - 4.82), u * (diameter + .659), Y * 1.717, along * (diameter + .659),
                          stone * .754, Concrete, col);
                m.put(p - Y * 1.941, u * (diameter + .23), Y * .47, along * (diameter + .23), stone * .81,
                      Concrete, col);
                if (ground < -2.7 && s.b.y > 1.)
                    m.put({p.x, -1.84, p.z}, u * (diameter + .025), Y * 1.31, along * (diameter + .025),
                          steel * .91, Concrete, col);
            }
        }
        // Tie the columns on tall ravine crossings. Deep pier caps carry
        // the bearings over both rows of columns.
        if (h > 26.) {
            for (int k = 1; k <= s.ties(); ++k)
                m.put(s.b - Y * s.brace(k), u * (s.width * 1.23), Y * 1.318, along * (diameter * .763),
                      stone * .814, Concrete, Box);
            m.put(s.b - Y * 2.032, u * (s.width * 1.648), Y * .58, along * (cap - .226), stone * .927, Concrete,
                  Box);
            m.put(s.b - Y * 1.629, u * (s.width * 2.18), Y * .54, along * cap, stone * .94, Concrete, Box);
        }
        m.put(s.b - Y * 1.431, u * (s.width * 2.36), Y * 1.006, along * cap, stone, Concrete, Box);
        if (detail) {
            m.put(s.b - Y * 1.855, u * (s.width * 2.409), Y * .185, along * (cap + .114), stone * .768,
                  Concrete, Box);
            for (int i : {-1, 1})
                m.put(s.b - Y * .789 + u * (i * s.width * .798), u * 1.23, Y * .367, along * (cap - .679), ink,
                      Metal, Box);
        }
    }
    if (s.first || s.last) {
        for (int k : {0, 1})
            if (k ? s.last : s.first) {
                V p = k ? s.b : s.a;
                m.put(p - Y * 3.018, u * (wide * 2. + .38), Y * 5.92, along * 1.96, stone, Concrete, Box);
            }
    }
    for (int side : {-1, 1}) {
        double x = side * (s.width + s.rail);
        beam(x, .18, .462, .41, stone, Concrete);
        beam(side * (s.width + 1.057), .027, 1.67, .134, stone * .985, Concrete);
        if (!mid)
            continue;
        beam(side * (wide - .061), -.387, .163, .24, stone * .87, Concrete);
        beam(side * (s.width - .392), -.75, .597, .58, steel, Metal);
        beam(x, .884, .113, .24, zinc, Metal);
        beam(x, .579, .077, .08, zinc * .737, Metal);
        if (detail) {
            beam(x, .999, .12, .054, zinc * .856, Metal);
            beam(x, -.651, .149, .149, ink * .681, Metal);
            beam(side * (s.width - .392), -1.013, .764, .1, steel * 1.275, Metal);
            beam(side * s.width * .32, -.803, .438, .486, steel, Metal);
            int posts = std::max(2, int(std::round(flat(s.a, s.b) / 2.17)));
            for (int j = 0; j < posts; ++j) {
                V q = s.edge(x, (j + .5) / posts) + Y * top;
                m.put(q + Y * .673, u * .097, Y * .733, along * .093, steel, Metal, Box);
                if (j % 3 == 0)
                    m.put(q + Y * .885 - u * (.065 * side), u * .024, Y * .144, along * .196,
                          side > 0 ? V(.95, .592, .107) : white, Paint, Box);
            }
        }
        if (detail && (s.first || s.last)) {
            // A black and yellow target faces approaching traffic on
            // each end of the parapet. Tape lies inside the existing rail.
            for (int end : {0, 1}) {
                if (end ? !s.last : !s.first)
                    continue;
                double sign = end ? 1. : -1.;
                V q = s.edge(x, double(end)) + Y * (top + .683) - along * (sign * .078);
                m.put(q, u * .413, Y * .654, along * .098, black, Paint, Box);
                V stripe = u * .363 - Y * (side * .147);
                V thickness = Y * .089 + u * (side * .036);
                for (int offset = -1; offset <= 1; ++offset) {
                    m.put(q + along * (sign * .056) + Y * (offset * .197), stripe, thickness, along * .019,
                          V(1., .699, .104), Paint, Box);
                }
            }
        }
        // Stagger the lamp columns. These are anchored to joints so that
        // they agree in overlapping render pages and in both directions.
        if ((s.index & 1) != (side > 0))
            continue;
        V p = s.edge(x, .032);
        m.put(p + Y * 3.86, u * .156, Y * 7.51, along * .159, steel, Metal, Box);
        m.rod(p + Y * 7.55, p + Y * 8.29 - u * (side * 1.382), .057, steel, Metal, Box);
        m.put(p + Y * 8.29 - u * (side * 1.52), u * .822, Y * .166, along * .359, steel, Metal, Box);
        m.put(p + Y * 8.198 - u * (side * 1.571), u * .642, Y * .058, along * .286, V(1., .86, .641), StreetLED,
              Box);
        if (detail)
            m.put(p + Y * .854, u * .283, Y * 1.17, along * .282, zinc, Metal, Box);
    }
}

// Imported buildings share the same finite set of shapes as the roof
// sampler. Paint varies by parcel, never by the current streaming page.
void exterior(Model& home, const Parcel& lot) {
    static_assert(int(StreetDepot) - int(StreetShop) + 2 == int(Exterior::Count));
    auto shape = Shape(int(StreetShop) + int(lot.shell) - 1);
    Random r{lot.id};
    V wash = mix(V(1.034, .977, .885), V(.824, .914, 1.), r.next());
    wash *= r.range(.868, 1.135);
    home.box({0., lot.size.y * .5, 0.}, lot.size, wash, Finish, shape, lot.flipped ? pi : 0.);
}
double entranceWidth(const Parcel& p) {
    switch (p.shell) {
    case Exterior::Garage:
        return 3.82;
    case Exterior::Villa:
        return p.size.x * .68;
    case Exterior::Market:
        return p.size.x * .86;
    case Exterior::Adobe:
        return 1.685;
    default:
        return 1.43 + .045 * (p.id % 8u);
    }
}
double entranceX(const Parcel& p) {
    switch (p.shell) {
    case Exterior::Adobe:
        return .147 * p.size.x;
    case Exterior::Ordinary:
        return -.156 * p.size.x;
    default:
        return 0.;
    }
}

// Shared structural details per city block. Rooms are shaded per pixel.
void podium(Model& m, double width, double height, double depth, V frame) {
    const double x = width * .5 + .26, z = depth * .5 + .26;
    for (int side : {-1, 1}) {
        // Set back automatic doors, ribbed threshold and a passenger canopy.
        double a = x * side;
        m.box({a, 1.34, 0.}, {.065, 2.68, 3.36}, V(.11, .224, .266), Lobby);
        m.box({a, 2.789, 0.}, {.271, .154, 3.87}, ink);
        m.box({a + side * .135, 2.78, 0.}, {.03, .042, 3.77}, sand, Paint);
        m.box({a + side * .618, 3.11, 0.}, {1.51, .097, 5.47}, ink);
        m.box({a + side * 1.36, 3.112, 0.}, {.045, .073, 5.43}, pewter);
        m.box({a + side * .321, .034, 0.}, {.87, .062, 4.08}, ink, Panel);
        for (int k : {-1, 1}) {
            m.box({a, 1.399, k * 1.77}, {.225, 2.798, .19}, frame);
            m.box({a + side * .055, 1.24, k * .109}, {.071, .595, .033}, pewter);
            m.box({a + side * .789, 3.035, k * 1.72}, {.904, .016, .056}, V(.97, .823, .61), Light);
        }
        for (int k = -4; k <= 4; k++) {
            if (!k)
                continue;
            m.box({a, 1.656, z * k * .21}, {.154, 3.32, .166}, ink);
        }
        // Crown and roof service plant, visible to survey drones.
        m.box({0., height + .23, side * depth * .31}, {width * .52, .46, .69}, ink);
        m.box({side * width * .268, height + .439, 0.}, {1.13, .878, depth * .45}, frame);
        for (int j = -1; j <= 1; j++)
            m.box({side * width * .268, height + .917, j * depth * .118}, {.98, .08, 2.1}, ink, Panel);
    }
}
Material wallFinish(int layer) {
    return Material(int(Masonry) + layer);
}
V mineral(int layer, Random& r) {
    // Multipliers for scanned plaster, brick, concrete and aluminium.
    static const V paint[] = {{1.57, 1.68, 1.78}, {1.71, 1.79, 1.87}, {1.29, 1.34, 1.36}, {1.12, 1.31, 1.55},
                              {1.55, 1.52, 1.39}, {1.31, 1.42, 1.43}, {1.11, 1.12, 1.21}, {1.66, 1.78, 1.86}};
    V tone = paint[int(r.next() * 8.)];
    if (layer == 2 || layer == 3)
        tone = mix(tone, V(1.04, .95, .86), .78);
    if (layer == 4 || layer == 5)
        tone = mix(tone, V(1.1, 1.17, 1.21), .57);
    if (layer >= 6)
        tone = tone * 1.19;
    return tone * r.range(.79, 1.21);
}
// All service pieces use the same instanced boxes, rods and shared street
// furniture as the central district. The loading face points to a road when
// there is one. Keep small fittings off low-detail / distant blocks.
void threshold(Model& m, const Forecourt& plan, const Parcel& lot, V frame, bool detail, int quality) {
    const V zinc(.473, .494, .508), iron(.117, .144, .159), rubber(.062, .071, .076);
    const double w = plan.front;
    const unsigned id = lot.id;
    if (plan.cargo) {
        // A closed bay has a full-height recess, rubber contact strips and a
        // coping above the guide rails. Offset service door at the end bay.
        int count = std::clamp(int((w - 3.) / 7.25), 1, 4);
        double dx = std::min(7.68, (w - 2.74) / count);
        V shutter = mix(V(.402, .467, .487), V(.706, .685, .624), ((id >> 14) & 31u) / 31.);
        if ((id & 15u) < 5)
            shutter = V(.214, .374, .438);
        double h = (id & 512u) ? 3.83 : 4.18;
        for (int j = 0; j < count; ++j) {
            double x = (j - (count - 1) * .5) * dx;
            m.box({x, .5 * h + .136, -.059}, {4.649, h + .258, .264}, rubber);
            m.box({x, .5 * h + .059, -.194}, {4.044, h, .041}, shutter, RollerDoor);
            if (!detail)
                continue;
            for (double side : {-1., 1.}) {
                double t = x + side * 2.203;
                m.box({t, h * .5, -.236}, {.276, h, .346}, iron);
                m.box({t, .619, -.441}, {.219, 1.142, .236}, V(.923, .621, .113), Paint);
                if (quality)
                    m.box({t, .894, -.444}, {.227, .165, .251}, rubber);
            }
            m.box({x, h + .174, -.397}, {4.536, .349, .612}, zinc, Weatherboard);
            m.box({x, h + .277, -1.079}, {1.476, .067, .127}, V(.937, .855, .748), StreetLED);
        }
        double run = (count - 1) * dx + 5.78;
        run = std::min(w - .24, run);
        m.box({0., h + .376, -.948}, {run, .161, 2.116}, iron, GravelRoof);
        m.box({0., h + .401, -1.962}, {run + .097, .22, .13}, zinc);
        if (detail && w > run + 6.4) {
            double x = (run * .5 + 1.96) * (id & 4u ? -1. : 1.);
            m.box({x, 1.237, -.066}, {1.53, 2.499, .21}, zinc);
            m.box({x, 1.16, -.166}, {1.234, 2.266, .096}, iron);
            m.box({x, 1.679, -.229}, {.604, .674, .021}, glass, Glass);
            m.box({x, 1.062, -.244}, {1.036, .059, .076}, frame);
            m.box({-x, 1.852, -.23}, {.734, 1.223, .46}, zinc, Weatherboard);
        }
        if (detail && quality) {
            for (int s : {-1, 1}) {
                double x = s * (run * .5 - .221);
                m.rod({x, h - .343, -.12}, {x, h + .299, -1.779}, .055, iron, Metal, Box);
                m.box({s * (w * .5 - .465), lot.size.y * .498, -.109}, {.146, lot.size.y, .23}, zinc);
            }
        }
        return;
    }
    // A low vestibule fits below even the first balcony slab. The wider
    // commercial version has side glazing and shallow projecting awnings.
    bool civic = plan.shop, single = lot.floors <= 3 && !civic;
    double door = civic ? std::min(4.26, w * .37) : single ? 1.334 : 2.381;
    double bay = civic ? w * .617 : door + .512;
    double head = single ? 2.392 : civic ? 2.776 : 2.642;
    V trim = (id & 16u) ? mix(frame, iron, .49) : iron;
    V canopy = civic ? mix(V(.137, .24, .214), V(.306, .301, .246), ((id >> 8) & 31u) / 31.) : trim;
    m.box({0., head * .5, -.052}, {bay + .39, head + .162, .197}, trim);
    // Wide retail units keep a real entrance. Fit a shorter run of
    // displays either side, with independent returns and lighting, instead
    // of stretching a single 6.48 m room through the sliding doors.
    const bool broad = civic && detail && bay > 9.1;
    const double entry = broad ? std::min(3.21, bay * .243) : bay;
    m.box({0., head * .5, -.151}, {entry, head - .173, .045}, single ? ink : glass, single ? Metal : ShopGlass);
    if (civic) {
        const float code = float(((lot.id >> 10) & 7u) + 1) / 32.f;
        if (broad) {
            const double run = .5 * (bay - entry);
            for (int side : {-1, 1}) {
                m.box({side * .5 * (run + entry), head * .5, -.151}, {run, head - .173, .045}, glass,
                      ShopGlass);
                m.list[Box].back().mat += code + (side < 0 ? .0078125f : 0.f);
            }
        } else
            m.list[Box].back().mat += code;
    }
    m.box({0., head + .162, -.696}, {bay + .736, .185, 1.536}, canopy, GravelRoof);
    m.box({0., .091, -.771}, {door + .793, .185, 1.551}, V(.514, .495, .467), PavementSlab);
    if (!detail)
        return;
    m.box({0., head + .103, -1.419}, {bay + .816, .231, .157}, canopy);
    m.box({0., head + .039, -1.18}, {std::min(door, 1.96), .047, .125}, V(.947, .809, .591), StreetLED);
    if (single) {
        m.box({0., head * .64, -.186}, {.858, 1.066, .064}, glass, Glass);
        m.box({-.473, 1.132, -.266}, {.056, .427, .14}, zinc);
        m.box({-1.45, 1.327, -.204}, {.57, .812, .434}, frame, Weatherboard);
    } else {
        int divisions = civic ? std::clamp(int(bay / 2.12), 4, 10) : 2;
        if (broad) {
            int panes = std::max(2, divisions / 2 - 1);
            m.box({0., head * .5, -.218}, {.096, head, .179}, trim);
            for (int side : {-1, 1})
                for (int j = 0; j <= panes; ++j) {
                    double x = .5 * side * (entry + (bay - entry) * (double(j) / panes));
                    m.box({x, head * .5, -.218}, {.096, head, .179}, trim);
                }
        } else {
            for (int j = 0; j <= divisions; ++j) {
                double x = bay * (double(j) / divisions - .5);
                m.box({x, head * .5, -.218}, {.096, head, .179}, trim);
            }
        }
        m.box({0., head * .816, -.234}, {bay, .103, .117}, trim);
        m.box({0., .282, -.204}, {bay, .186, .176}, zinc);
        if (quality)
            for (double s : {-1., 1.}) {
                m.box({s * .185, 1.264, -.345}, {.046, .862, .117}, zinc);
                m.box({s * (bay * .5 + .147), head * .5, -.117}, {.294, head, .532}, frame, Concrete);
            }
    }
    if (quality) {
        for (double s : {-1., 1.}) {
            double x = s * bay * .46;
            m.rod({x, head - .289, 0.}, {x, head + .121, -1.336}, .044, trim, Metal, Box);
        }
        m.box({door * .5 + .344, 1.365, -.412}, {.168, .318, .086}, iron);
    }
}

void flightOfSteps(Model& m, const EntrySteps& s, bool detail) {
    if (!s.count)
        return;
    V steel(.203, .224, .238), cast(.579, .556, .498), stripe(.771, .676, .409);
    for (int k = 0; k < s.count; ++k) {
        double d = s.start + (k + .5) * s.pitch, y = s.top(k);
        m.box({0., y - .162, -d}, {2.139, .324, s.pitch + .002}, cast, PavementSlab);
        if (detail && (k == 0 || k == s.count - 1))
            m.box({0., y + .004, -d + (s.slope > 0. ? 1. : -1.) * (s.pitch * .5 - .085)}, {1.964, .012, .083},
                  stripe, Paint);
    }
    double end = s.start + s.count * s.pitch;
    for (int sign : {-1, 1}) {
        double x = sign * s.rail;
        m.rod({x, s.railTop(s.start), -s.start}, {x, s.railTop(end), -end}, .046, steel, Metal, Tube);
        int n = std::max(1, int(std::ceil(s.count * s.pitch / 1.88)));
        for (int i = 0; i <= n; ++i) {
            double d = s.start + (end - s.start) * i / n;
            m.rod({x, s.railTop(d) - 1.18, -d}, {x, s.railTop(d), -d}, .043, steel, Metal, Box);
        }
    }
}
V roofColour(const Parcel& lot, V fallback) {
    if (lot.use == Use::House)
        return fallback;
    static const V finishes[] = {{.496, .277, .191}, {.265, .277, .286}, {.691, .609, .531},
                                 {.438, .455, .458}, {.314, .396, .451}, {.457, .301, .239},
                                 {.336, .409, .386}, {.587, .614, .614}};
    unsigned batch = (lot.id * 0x261904f3u) >> 8;
    V raw = finishes[lot.roof.finish];
    double bleach = .046 + .021 * ((batch >> 10) & 15u);
    return mix(raw, V(.508, .481, .444), bleach) * (.756 + .0278 * (batch & 15u));
}
// The planes are the ones used by roofHeight(). One shared mesh per bay,
// with flashings, gutters and properly raked collectors at local range.
void pitchedRoof(Model& home, const Parcel& lot, V cap, V frame, double eye, bool near, bool medium,
                 int quality) {
    RoofFrame roof(lot);
    Model m = home;
    if (roof.turned) {
        m.u = home.w;
        m.w = -home.u;
    }
    const double length = roof.span;
    const double peak = lot.size.y, eave = peak - roof.rise;
    const bool works = lot.use == Use::Works, house = lot.use == Use::House;
    auto surface = house || lot.roof.finish <= RoofSpec::Slate ? RoofTile : StandingSeam;
    V paint = roofColour(lot, cap);
    V trim = mix(frame, paint, .416) * .784;
    V steel(.234, .256, .263);
    for (int bay = 0; bay < roof.bays; ++bay) {
        const double centre = roof.centre(bay), rise = roof.bayRise(bay), crest = eave + rise;
        const unsigned kit = (lot.id + (roof.row ? 31u * unsigned(bay) : 0u)) * 0xba86532du;
        auto tile = roof.row ? paint * (.795 + .047 * double((kit >> 26) & 7u)) : paint;
        m.box({0., crest - rise * .5, centre}, {length, rise, roof.run * 2.}, tile, surface,
              roof.hip ? Hip : Gable);
        if (!medium)
            continue;
        // Parallel glazing strips in a mill, low-profile panels on a home.
        // The local normal is perpendicular to both panel tangents. Avoid
        // extending beyond a hip or through the chimney on a small house.
        const bool panel = works ? ((kit >> 8) & 3u) == 1 : ((kit >> 8) & 7u) < (house ? 3u : 2u);
        const double side = house ? -1. : ((kit & 128u) ? 1. : -1.);
        if (quality && eye > eave - 3. && roof.run > 2.15 &&
            (panel || (works ? (kit & 7u) != 2u : !house && (kit & 15u) < 3u))) {
            int banks = std::clamp(int(length / (panel ? 17. : 14.)), 1, near ? 5 : 3);
            if (kit & 256u)
                banks = 1;
            double f = std::min(panel ? .546 : .255, (panel ? 4.19 : 1.81) / roof.run);
            double t = panel ? .476 : .269 + .029 * double((kit >> 17) & 7u);
            double width = length * (roof.hip ? .476 : works ? .761 : .586);
            V normal = unit({0., roof.run, side * rise});
            V across{0., -side * rise, roof.run};
            for (int i = 0; i < banks; ++i) {
                const double x = width * ((i + .5) / banks - .5);
                V mid{x, crest - rise * t, centre + side * roof.run * t};
                double w = width / banks * (banks > 1 ? .84 : .722 + .031 * ((kit >> 12) & 7u));
                m.put(mid + normal * .041, X * w, normal * .115, across * f,
                      panel ? V(.118, .188, .227) : V(.367, .461, .514), panel ? RoofPanel : RoofLight, Box);
            }
        }
        if (quality && !house && eye > eave - 7. && ((kit >> 5) % 7u < 5u) &&
            (roof.bays == 1 || (roof.row && (kit & 3u) == 0u) ||
             bay == int((kit >> 17) % unsigned(roof.bays)))) {
            int vents = std::clamp(int(length / (works ? 14.2 : 18.)), 1, near ? 4 : 2);
            for (int i = 0; i < vents; ++i) {
                double x = ((i + .5) / vents - .5) * (roof.hip ? .53 : .764) * length;
                double t = .264 + .037 * double((kit >> 12) & 7u);
                V p{x, crest - rise * t, centre - side * roof.run * t};
                if (works) {
                    m.box(p + Y * .203, {1.89, .779, 1.03}, trim, Weatherboard);
                    if (near) {
                        m.box(p + Y * .58, {2.112, .129, 1.135}, V(.626, .64, .626), Metal);
                        for (int s : {-1, 1})
                            m.box(p + V(0., .314, .504 * s), {1.644, .331, .082}, steel, Weatherboard);
                    }
                } else {
                    double h = .778 + .099 * double((lot.id >> 16) & 7u);
                    m.box(p + Y * (h * .5 - .081), {.916, h + .238, .685}, mix(frame, V(.47, .294, .213), .439),
                          Weatherboard);
                    if (near) {
                        m.box(p + Y * h, {1.076, .193, .841}, frame * .763, Concrete);
                        for (int s : {-1, 1})
                            m.box(p + V(.233 * s, h + .264, 0.), {.223, .379, .223}, steel, Metal, Tube);
                    }
                }
            }
        }
        if (!near)
            continue;
        m.box({0., crest, centre}, {length * (roof.hip ? .51 : 1.), .113, .238}, trim, Weatherboard);
        if (!roof.hip && quality)
            for (int e : {-1, 1})
                for (int s : {-1, 1}) {
                    double x = e * length * .5;
                    m.rod({x, crest, centre}, {x, eave, centre + s * roof.run}, .068, trim, Metal, Box);
                }
    }
    if (!near)
        return;
    double depth = roof.run * roof.bays;
    for (int s : {-1, 1}) {
        m.box({0., eave - .057, s * (depth - .064)}, {length, .203, .191}, trim, Weatherboard);
        if (!quality)
            continue;
        m.box({0., eave - .056, s * (depth + .091)}, {length + .062, .135, .156}, steel);
        double x = s * (length * .5 - .713), z = s * (depth - (roof.bays == 1 ? .301 : -.081));
        m.box({x, eave * .5 - .184, z}, {.139, eave - .145, .131}, steel);
        m.rod({x, eave - .24, z}, {x, eave - .09, s * (depth + .091)}, .078, steel, Metal, Box);
    }
    if (roof.hip)
        for (int x : {-1, 1}) {
            m.box({x * (length * .5 - .073), eave - .058, 0.}, {.184, .202, depth * 2.}, trim, Weatherboard);
            if (quality)
                for (int s : {-1, 1})
                    m.rod({x * length * .25, peak, 0.}, {x * length * .5, eave, s * depth}, .078, trim, Metal,
                          Box);
        }
}
void chargeRoof(Model& m, const Parcel& lot, const RoofDock& dock, bool close, int quality) {
    // The marking is paint on the existing roof. Even at low detail,
    // a pilot can still locate the landing ring and all three modules.
    m.box(dock.deck + Y * .001, {2. * dock.half, .019, 2. * dock.half}, V(.429, .451, .428), Dock);
    double turn = std::cos(gridNorth(lot.base)) * geography(lot.base).lat >= 0. ? pi : 0.;
    for (int k = -1; k <= 1; ++k) {
        V p = dock.bank + Z * (k * dock.spacing);
        if (close && quality > 0) {
            m.box(p + Y * (.5 * dock.height), {dock.width, dock.height, dock.depth}, V(.94, .971, 1.),
                  Photovoltaic, Helio, turn);
        } else {
            V u = right(turn), v = -forward(turn);
            m.put(p + Y * .485, u * dock.width, (Y * .893 - v * .45) * .091, (v * .893 + Y * .45) * 1.211,
                  V(.107, .173, .227), RoofPanel, Box);
            if (close)
                m.box(p + Y * .199, {1.62, .391, .734}, pewter, Weatherboard);
        }
    }
    if (!close)
        return;
    const V slate(.243, .266, .278);
    double sign = dock.bank.x > dock.deck.x ? 1. : -1.;
    V feed = dock.bank - X * (sign * 1.213) + Y * .022;
    m.box(feed, {.092, .042, 5.12}, slate, Weatherboard);
    double strip = std::abs(feed.x - dock.deck.x) - dock.half;
    m.box(feed - X * (sign * .5 * strip), {strip, .042, .092}, slate, Weatherboard);
    for (int i : {-1, 1}) {
        V edge = dock.deck + X * (i * (dock.half - .08)) + Y * .014;
        m.box(edge, {.133, .016, dock.half * 2.}, slate, Weatherboard);
        for (int j : {-1, 1})
            m.box(edge + Z * (j * 2.27) + Y * .022, {.126, .04, .298}, mint, StreetLED);
    }
}
void worksRoof(Model& home, const Parcel& lot, bool detailed, int quality) {
    RoofPlant::Factory plant(lot.size);
    V cap(.514, .551, .563);
    double run = plant.run;
    for (int i = 0; i < plant.strips; ++i) {
        V p = plant.light(i);
        home.box(p, {2.614, .487, run}, cap, Weatherboard);
        home.box(p + Y * .255, {2.34, .078, run - .268}, V(.246, .324, .376), RoofPanel);
    }
    for (int s : {-1, 1}) {
        Model fan = home;
        fan.p += home.axis(plant.fan(s));
        if (quality || detailed)
            fan.stockPart(s < 0 ? RoofCooling : RoofVents);
        else {
            auto size = RoofPlant::extent(s < 0 ? RoofPlant::Cooler : RoofPlant::Flue);
            fan.box(Y * (size.y * .5), size, cap, Weatherboard);
        }
    }
}
// Elements on a street elevation. Local -Z points out onto the pavement.
// The two wings leave the occupied entrance, ramp and porch intact.
// The fractional part is exactly representable in the existing instance
// attribute. Language and trade are attached to the building, not the camera.
void nameplate(Model& m, V p, double width, double height, V pigment, Signs::Board board) {
    if (board.finish == Signs::Lacquer)
        pigment = board.language == 1 ? V(.563, .105, .076) : V(.314, .131, .069);
    else if (board.finish == Signs::Porcelain)
        pigment = mix(pigment, V(.938, .901, .776), .857);
    else if (board.finish >= Signs::Marquee)
        pigment = mix(pigment, V(.052, .079, .094), .737);
    m.box(p, {width, height, board.projecting ? .133 : .082}, pigment, Fascia, Box,
          board.projecting ? .5 * pi : 0.);
    m.list[Box].back().mat += board.fraction();
}
void shopBlade(Model& m, V mounting, V pigment, Signs::Board board) {
    // Facing along the pavement. Both sides share one readable mask.
    const bool upright = board.language == 1;
    const double w = upright ? .609 : .924, h = upright ? 1.258 : .493;
    board.projecting = true;
    if (board.finish == Signs::Paint)
        board.finish = Signs::Porcelain;
    // Bolt to the canopy beam below the first floor and carry the name
    // clear of the deepest canvas valance and the balcony above it.
    constexpr double reach = 1.617;
    m.box(mounting + V(0., 0., -.823), {.082, .096, 1.686}, ink);
    m.rod(mounting + V(0., .217, -.061), mounting + V(0., .045, -.968), .031, ink, Metal, Box);
    nameplate(m, mounting + V(0., 0., -reach - .5 * w), w, h, pigment, board);
}
void shopBays(Model& m, const Streetfront& style, double w, double h, bool door, bool close, int quality,
              unsigned language) {
    const V dark(.132, .155, .161), sill(.546, .538, .504);
    const double aisle = door ? 2.48 : .12;
    const double run = w * .5 - .56 - aisle;
    if (run < 3.)
        return;
    const int bins = std::clamp(int((run + 1.) / 6.9), 1, 3);
    const double pitch = run / bins;
    const double head = std::min(2.81, h - .065);
    m.box({0., head + .061, -.133}, {w + .039, .268, .315}, sill, Concrete);
    for (int sign : {-1, 1}) {
        auto stripe = style.enamel(sign > 0 && (style.seed & 64u) ? 1 : 0);
        for (int j = 0; j < bins; ++j) {
            const double x = sign * (aisle + (j + .5) * pitch);
            const double width = pitch - .259;
            const unsigned key = (style.seed >> (3 * j + (sign > 0 ? 9 : 0))) & 7u;
            const bool shutters = key < 2;
            unsigned trade = ((style.seed >> 5) + j + (sign < 0 ? 3 : 0)) & 7u;
            auto finish = mix(stripe, style.enamel(trade), .56);
            m.box({x, head * .5, -.081}, {width + .194, head, .197}, dark);
            m.box({x, head * .5 + .045, -.182}, {width, head - .284, .053},
                  shutters ? mix(sill, finish, .38) : glass, shutters ? RollerDoor : ShopGlass);
            if (!shutters)
                m.list[Box].back().mat += float(trade + 1) / 32.f;
            if (shutters || key == 2) {
                m.box({x, head - .12, -.279}, {width + .16, .345, .436}, stripe, Weatherboard);
            } else {
                double slope = key < 5 ? .45 : .19;
                double deep = key < 5 ? 1.48 : 1.23;
                // Tilt the fabric plane down to the valance. No texture
                // sheet is needed for the seams or woven stripes.
                m.put({x, head + .103 - .5 * slope, -deep * .5}, X * (width + .142),
                      {0., .066, -.066 * slope / deep}, {0., slope, deep}, stripe,
                      (style.seed & 0x200u) ? CanvasStripe : Canvas, Box);
                m.box({x, head + .051 - slope, -deep + .037}, {width + .132, .212, .108}, stripe,
                      (style.seed & 0x200u) ? CanvasStripe : Canvas);
                if (close && quality > 0)
                    for (int k : {-1, 1})
                        m.rod({x + .478 * width * k, head - .643, -.19},
                              {x + .478 * width * k, head + .076 - slope, -deep + .104}, .044, dark, Metal,
                              Box);
            }
            if (!close)
                continue;
            // Keep a clear entrance under the folded shutter or awning.
            const bool canopy = key > 2;
            const double edge = key < 5 ? 1.48 : 1.23;
            const double fall = key < 5 ? .45 : .19;
            V trim = mix(finish, dark, .17);
            auto board = Signs::address(style.seed, j + (sign < 0 ? 3u : 0u), language, trade, shutters);
            if (canopy) {
                board.finish = Signs::Cloth;
                // The lettering is printed on the fabric valance itself.
                if (quality)
                    nameplate(m, {x, head + .015 - fall, -edge - .051}, std::min(width, .412 * 6.16), .371,
                              trim, board);
            } else {
                nameplate(m, {x, head - .093, -.515}, width + .143, .612, trim, board);
            }
            if (!shutters && quality && j == 0 && head > 2.54 && (board.name & 3u) != 1u) {
                // On a continuous shopfront keep the two cantilevers at
                // least one bay apart instead of bunching at the central seam.
                board = Signs::address(style.seed, sign < 0 ? 3u : 0u, language, trade);
                const double bracket = door ? sign * (aisle + .124) : x;
                shopBlade(m, {bracket, head + .151, 0.}, trim, board);
            }
            if (shutters)
                continue;
            m.box({x, .193, -.223}, {width + .15, .247, .21}, sill, Concrete);
            m.box({x, head - .511, -.244}, {width, .085, .112}, dark);
            int panels = std::clamp(int(width / 1.292), 2, 7);
            for (int a = 1; a < panels; ++a)
                m.box({x + width * (a / double(panels) - .5), head * .5, -.242}, {.085, head, .101}, dark);
        }
    }
}
// Fittings are shared instances, never cut into a second building mesh.
void windowFittings(Model& m, unsigned profile, double w, const Streetfront::Elevation& floors) {
    const int bays = floors.columns(w);
    const double width = w / bays;
    static constexpr Shape models[]{WindowCooler, WindowCage, WindowTerrace, WindowPlant};
    for (int k = 0; k < bays; ++k) {
        double x = (k + .5) * width - w * .5;
        for (int floor = 1; floor < floors.levels; ++floor) {
            auto type = models[Streetfront::unit(profile, k, floor)];
            const auto& part = stock(type);
            const double scaleX = width / 6., scaleY = floors.band / 3.;
            V pivot(x + part.centre.x * scaleX, floors.foot(floor) + part.centre.y * scaleY,
                    part.centre.z - floors.offset);
            V span(part.span.x * scaleX, part.span.y * scaleY, part.span.z);
            m.box(pivot, span, V(.923 + .049 * ((profile + k) % 4)), Finish, type);
        }
    }
}
// Keep the middle door on the graded walk. Extra stoops are entirely
// on the existing foundation walk, clear of parking and retaining walls.
void rowEntries(Model& m, const Streetfront& style, const RoofFrame& roof, double eave, bool shop, bool close,
                int quality) {
    const V iron(.156, .174, .165), zinc(.561, .57, .573), stone(.624, .569, .491);
    const double pitch = 2. * roof.run;
    for (int j = 0; j < roof.bays; ++j) {
        double x = roof.centre(j);
        V door = mix(style.enamel(j), iron, .32);
        V trim = mix(door, stone, .487);
        unsigned h = (style.seed + unsigned(j)) * 0x372e15b5u;
        if (!shop && j != roof.bays / 2) {
            m.box({x, 1.247, -.055}, {1.639, 2.508, .144}, trim, Concrete);
            m.box({x, 1.208, -.139}, {1.163, 2.252, .056}, door);
            m.box({x, 2.55, -.514}, {2.038, .128, 1.099}, iron, GravelRoof);
            if (close) {
                m.box({x, .115, -.573}, {1.764, .225, 1.183}, stone, PavementSlab);
                m.box({x, 1.862, -.184}, {.832, .576, .061}, glass, Glass);
                m.box({x + .416, 1.171, -.209}, {.086, .19, .094}, zinc);
                if (quality) {
                    for (int sign : {-1, 1}) {
                        double t = x + sign * .722;
                        m.box({t, 1.228, -.167}, {.145, 2.461, .173}, stone * .817, Concrete);
                        m.rod({t, 2.096, -.211}, {t, 2.492, -.92}, .029, iron, Metal, Box);
                    }
                    m.box({x, 1.035, -.197}, {.373, .076, .066}, iron);
                    m.box({x, .611, -.182}, {.857, .48, .064}, door * .802);
                    m.box({x, 2.536, -1.055}, {2.11, .183, .071}, door);
                    m.box({x, 2.463, -.714}, {.528, .047, .149}, V(.938, .784, .621), StreetLED);
                }
            }
        }
        if (!close)
            continue;
        if (j) {
            const double at = x - .5 * pitch;
            if (!shop) {
                m.box({at, eave * .5, -.067}, {.23, eave, .164}, mix(trim, zinc, .417), Concrete);
                if (quality) {
                    m.box({at, eave * .5, -.182}, {.104, eave, .143}, iron, Metal, Tube);
                    m.rod({at, eave - .296, -.182}, {at, eave, -.353}, .056, iron, Metal, Tube);
                    m.box({at, eave - .045, -.242}, {.305, .196, .317}, iron);
                }
            }
        }
        if (quality && (h & 3u) != 0) {
            int bay = m.u.Dot(roof.turned ? -X : Z) < 0. ? roof.bays - 1 - j : j;
            double y = eave + roof.bayRise(bay) * .453;
            m.box({x, y, -.397}, {.84, .546, .133}, iron);
            for (int s : {-1, 1})
                m.box({x + .164 * s, y, -.477}, {.253, .41, .046}, glass, Glass);
            m.box({x, y - .303, -.457}, {1.011, .086, .277}, zinc, Concrete);
        }
    }
}
void streetElevation(Model& house, const Parcel& lot, const Quarter::Plot& plot, const Forecourt& plan,
                     const Streetfront& style, unsigned edges, double dist, bool close, int quality,
                     unsigned language, unsigned dressed) {
    if (plan.cargo || plan.shop || plot.storeys < 2)
        return;
    const unsigned profile = dressed & 31u;
    Streetfront::Elevation floors(lot);
    const double height = floors.height, band = floors.band;
    const V limestone(.729, .697, .633), metal(.186, .209, .212);
    V trim = mix(limestone, style.enamel(), .34);
    for (int side = 0; side < 4; ++side) {
        auto part = style.face(plot, edges, side);
        if (!part.active)
            continue;
        V p = lot.base + part.normal * (.5 * part.depth);
        double w = part.span;
        bool door = part.normal.Dot(plan.outward) > .9;
        Model m(house.list, p, azimuth(part.normal));
        if (part.retail)
            shopBays(m, style, w, band, door, close, quality, language);
        if (RoofFrame::isRow(lot)) {
            if (door && (dist < 248. || close))
                rowEntries(m, style, RoofFrame(lot), height, part.retail, close, quality);
            continue;
        }
        if (Streetfront::modular(profile)) {
            if (dressed & (32u << side))
                windowFittings(m, profile, w, floors);
            if (close && quality > 0)
                m.box({0., height - .135, -.071}, {w + .105, .146, .187}, trim, Concrete);
            continue;
        }
        if (dist > 248. && !close)
            continue;
        auto roll = style.seed ^ ((unsigned(side) + 1) * 0xb5297a4du);
        bool arcade = profile != Streetfront::Boards && (roll & 7u) < (style.zone == Quarter::Cold ? 3u : 5u);
        // Match the integral room pitch used for the window atlas.
        int rooms = std::max(1, int(std::floor(w / (profile == Streetfront::Boards ? 2.64 : 3.09) + .5)));
        double pitch = w / rooms;
        int per = std::clamp(int((w + 3.) / 12.), 1, 5);
        if (arcade && plot.storeys <= 8) {
            const bool ribbon = style.zone == Quarter::Humid || (roll & 16u);
            const double deep = ribbon ? 1.14 : 1.32;
            const double slab = ribbon ? .139 : .178;
            const double colour = ((roll >> 3) & 31u) / 31.;
            const V rail = mix(style.enamel(), limestone, colour * .77);
            const int n = ribbon ? 1 : per;
            for (int b = 0; b < n; ++b) {
                int mid = int((b + .5) * rooms / n);
                const double span = ribbon ? w - 1.508 : pitch * (rooms / per <= 3 ? 1.13 : 1.84);
                const double x = ribbon ? 0. : (mid + .5 - .5 * rooms) * pitch;
                for (int floor = 1; floor < plot.storeys; ++floor) {
                    double y = band * floor - .32;
                    if (y + .98 > height - .28)
                        break;
                    // Keep the shop canopy below the first balcony.
                    if (floor == 1 && part.retail && y < 3.18)
                        continue;
                    if (floor == 1 && door && std::abs(x) - .5 * span < 2.3 && y < 2.96)
                        continue;
                    m.box({x, y, -deep * .5 + .032}, {span, slab, deep + .13}, trim, Concrete);
                    m.box({x, y + .513, -deep + .017}, {span - .072, .926, .115}, rail, Guardrail);
                    if (!close || quality == 0)
                        continue;
                    for (int k : {-1, 1})
                        m.box({x + k * (span * .5 - .083), y + .51, -deep * .5}, {.094, .941, deep - .082},
                              rail, Guardrail);
                    if (ribbon && quality > 0) {
                        for (int a = 1; a < per; ++a)
                            m.box({x + span * (a / double(per) - .5), y + .996, -deep * .47},
                                  {.102, 1.995, deep * .91}, trim, Weatherboard);
                    }
                }
            }
        } else if (!part.retail || plot.storeys > 2) {
            // Not every address has balconies. Thin sills and chimney
            // returns visually break long double-height end walls.
            for (int floor = 1; floor < std::min(8, int(plot.storeys)); ++floor) {
                double y = floor * band - .32;
                if (y > height - .32 || (part.retail && floor == 1))
                    continue;
                m.box({0., y, -.048}, {w + .162, .184, .224}, trim, Concrete);
            }
            if (close && quality > 0)
                for (int a = 1; a < per; ++a) {
                    double q = std::round(rooms * a / double(per)) * pitch - w * .5;
                    if (door && std::abs(q) < 2.41)
                        continue;
                    double lo = part.retail ? band + .197 : 0.;
                    m.box({q, (lo + height) * .5, -.086}, {.32, height - lo, .218}, trim, Concrete);
                    m.box({q + .245, (lo + height) * .5, -.132}, {.113, height - lo, .121}, metal,
                          Weatherboard);
                }
        }
        if (!close)
            continue;
        // Outer trim and small plant rooms use the same integral spacing
        // as the facade scan. These stay on the address even with different
        // loading orders or a floating origin change.
        if (quality && dist < (quality == 2 ? 122. : 87.) && plot.layer < 6) {
            const bool hot = style.zone == Quarter::Humid || style.zone == Quarter::Dry;
            const bool shutters = plot.layer < 2 && !arcade && (roll % 9u) < (hot ? 7u : 4u);
            const V board = mix(style.enamel(), trim, .145);
            const V fan = mix(white, limestone, ((roll >> 11) & 15u) / 18.);
            const bool services = hot ? (roll & 32u) != 0 : (roll & 0x70u) == 0;
            const int count = std::min(int(plot.storeys), quality == 2 ? 6 : 4);
            for (int level = 1; level < count; ++level) {
                const double sill = band * level - .32 + .138 * band;
                if (sill + band * .691 > height - .065)
                    break;
                unsigned seed = (roll + unsigned(level) * 0x89dcd599u);
                if (shutters) {
                    int stride = rooms >= 8 ? 3 : 2;
                    for (int i = int((roll >> 13) % stride); i < rooms; i += stride) {
                        double centre = (i + .5) * pitch - w * .5;
                        if (((seed >> ((i * 3) % 22)) & 7u) == 1)
                            continue;
                        V colour = board * (.88 + .057 * ((seed >> (i % 24)) & 3u));
                        double y = sill + band * .319;
                        for (int dir : {-1, 1})
                            m.box({centre + dir * pitch * .403, y, -.081}, {pitch * .157, band * .655, .147},
                                  colour, Louvre);
                        if (quality == 2 && dist < 92.)
                            m.box({centre, sill - .071, -.089}, {pitch * .811, .112, .301}, trim, Concrete);
                    }
                }
                if (services && (seed & 7u) < (hot ? 6u : 4u) &&
                    (!arcade || !((roll & 16u) || style.zone == Quarter::Humid))) {
                    double x = (roll & 8u ? -1. : 1.) * (w * .5 - .736);
                    double y = sill + .421;
                    m.box({x, y, -.271}, {.909, .597, .437}, fan, Condenser);
                    if (quality == 2 && dist < 89.) {
                        m.box({x, y - .344, -.237}, {1.002, .09, .49}, metal);
                        m.box({x + (roll & 8u ? -.527 : .527), y + .22, -.132}, {.065, 1.003, .096}, metal,
                              Weatherboard);
                    }
                }
            }
        }
        m.box({0., height - .205, -.022}, {w + .094, .214, .31}, trim, Concrete);
        if (quality > 0 && (roll & 4u)) {
            double x = (w * .5 - .383) * ((roll & 64u) ? 1. : -1.);
            m.box({x, .5 * height, -.144}, {.138, height, .161}, metal, Weatherboard);
            for (int i = 0; i < 3; ++i)
                m.box({x, height * (.17 + .337 * i), -.162}, {.198, .068, .175}, trim);
        }
    }
}
void ledges(Model& m, double w, double h, double d, int layer, V frame, int quality) {
    // A shallow return on each corner, two real materials on the narrow elevations.
    int levels = std::max(1, int(floor(h / (layer >= 6 ? 3.79 : 3.16) + .405)));
    double floor = h / levels;
    auto iron = V(.197, .202, .195);
    for (int s : {-1, 1}) {
        double a = s * w * .5;
        m.box({a, h * .5, d * .31}, {.25, h, d * .146}, frame, Concrete);
        if (quality)
            m.box({a + s * .16, h * .5, -d * .38}, {.135, h, .161}, iron, Weatherboard);
        if (layer >= 6) {
            for (int u : {-1, 1})
                m.box({a * .88, h * .5, d * .5 * u}, {.493, h, .44}, frame, Concrete);
        } else if (layer < 2 && quality) {
            for (int j = 1; j < levels; ++j) {
                double y = j * floor;
                double z = s * d * .13;
                m.box({a + .572 * s, y, z}, {1.21, .189, 5.34}, frame, Concrete);
                m.box({a + 1.09 * s, y + .41, z}, {.098, .778, 5.18}, frame * .72, Weatherboard);
                m.box({a + 1.09 * s, y + .992, z}, {.093, .071, 5.3}, iron);
                for (int off : {-1, 1}) {
                    m.box({a + .581 * s, y + .53, z + off * 2.59}, {1.16, .89, .079}, iron, Weatherboard);
                    m.box({a + .257 * s, y - .73, z + off * 3.39}, {.46, .607, .91}, frame, Panel);
                }
            }
        }
    }
}
// Put the finish in the fractional material field of the existing cap.
// The cover, joints and repair marks stay with the building as the camera
// moves. Small parapets are only instantiated within the service detail.
void roofCover(Model& m, const Parcel& lot, V size, V cap, V frame, bool parapet, bool inspect) {
    unsigned key = lot.id * 0x7ca41u;
    key ^= key >> 17;
    bool factory = lot.use == Use::Works;
    bool office = lot.use == Use::Business;
    unsigned type = factory                                 ? 3u
                    : (key % 11 < (office ? 4u : 2u))       ? 2u
                    : (key % 5 == 0 || (office && key % 2)) ? 1u
                                                            : 0u;
    if (type == 0u)
        cap = mix(cap, (key & 4) ? V(.227, .243, .246) : V(.309, .291, .278), .42);
    if (type == 1u)
        cap = mix(cap, (key & 32) ? V(.649, .633, .586) : V(.609, .633, .655), .77);
    if (type == 2u)
        cap = mix(cap, (key & 32) ? V(.433, .419, .391) : V(.344, .367, .374), .52);
    if (type == 3u)
        cap = mix(cap, (key & 16) ? V(.452, .512, .539) : V(.276, .365, .429), .38);
    m.box(Y * (size.y - .123), {size.x + .316, .251, size.z + .316}, cap, GravelRoof);
    unsigned pattern = 4u + type + ((key >> 3) & 124u);
    m.list[Box].back().mat += float(pattern) / 512.f;
    if (!parapet)
        return;
    double h = RoofPlant::coping(lot), w = RoofPlant::kerb;
    V curb = mix(frame, cap, .51) * .903;
    for (int sign : {-1, 1}) {
        V a{sign * (size.x - w) * .5, size.y + h * .5, 0.};
        V b{0., size.y + h * .5, sign * (size.z - w) * .5};
        m.box(a, {w, h, size.z}, curb, Weatherboard);
        m.box(b, {size.x - 2. * w, h, w}, curb, Weatherboard);
        if (inspect) {
            V metal = mix(pewter, cap, .36) * .824;
            m.box(a + Y * (h * .5 - .024), {w + .093, .056, size.z + .074}, metal);
            m.box(b + Y * (h * .5 - .024), {size.x - 2. * w - .093, .056, w + .093}, metal);
        }
    }
}
void liftDetails(Model& home, const Mass& stairs, double x, V frame, bool close) {
    V trim = mix(frame, pewter, .52);
    // Screen the ventilation duct on the long sides. Both front and
    // back are visible to a drone flying around a small stair enclosure.
    for (int s : {-1, 1}) {
        V p = stairs.base + V(0., stairs.size.y * .643, s * (stairs.size.z * .5 + .03));
        V span{std::min(stairs.size.x * .636, 3.627), stairs.size.y * .277, .078};
        home.box(p, span, trim * .696, Louvre);
        if (close)
            home.box(p + Y * (span.y * .5 + .037), {span.x + .103, .082, .214}, trim);
    }
    if (!close)
        return;
    double facing = x < 0. ? -1. : 1.;
    V door = stairs.base + X * x;
    home.box(door + V(.046 * facing, 1.062, 0.), {.054, 2.105, 1.067}, V(.304, .374, .364), Weatherboard);
    home.box(door + V(.101 * facing, 1.045, .374), {.084, .048, .202}, pewter);
    home.box(door + V(.218 * facing, 2.326, 0.), {.526, .092, 1.661}, trim);
    home.box(door + V(.092 * facing, 2.248, 0.), {.151, .082, .429}, V(.979, .813, .592), StreetLED);
    // Rainwater leader returns through the wall at roof level.
    V drain = door + V(.087 * facing, 0., -.5 * stairs.size.z + .346);
    home.rod(drain, drain + Y * (stairs.size.y - .12), .075, pewter, Metal, Box);
    for (double y : {.315, 2.13})
        home.box(drain + Y * y, {.203, .056, .22}, trim * .524);
}
// One low utility tray from the machinery bank to the lift / riser.
// Follow the wall normal at both turns. A charging roof has its own runs.
void roofServices(Model& home, const Structure& shape, const RoofPlant& plant, V frame) {
    if (!shape.lift || !plant.count)
        return;
    const auto& top = shape.masses[shape.walls - 1];
    const auto& stairs = shape.masses[shape.walls];
    double s = top.base.x < 0. ? 1. : -1.;
    V at = stairs.base + V(s * stairs.size.x * .5, .059, -stairs.size.z * .5 + .45);
    V end = plant.bank + V(-s * (plant.size.x * .5 + .181), .059, 0.);
    V elbow{end.x, at.y, at.z};
    V tone = mix(frame, pewter, .61);
    auto run = [&](V a, V b) {
        if (flat(a, b) < .12)
            return;
        V d = b - a;
        home.box((a + b) * .5, {std::abs(d.x) + .146, .115, std::abs(d.z) + .146}, tone, Weatherboard);
    };
    run(at, elbow);
    double dz = (plant.count - 1) * .5 * plant.pitch;
    run({end.x, end.y, std::min(end.z - dz, elbow.z)}, {end.x, end.y, std::max(end.z + dz, elbow.z)});
    for (int i = 0; i < plant.count; ++i) {
        V p = plant.anchor(i);
        run({end.x, end.y, p.z}, {end.x + .49 * s, end.y, p.z});
    }
}
// Streets can be re-used for 62 m of flight. Include the nearby roofs
// a climbing drone can reach before its next cache swap. Distance is to
// the centre of a 96 m square and includes up to 68 m of cell margin.
bool reachableRoof(double distance, double aboveEye) {
    return distance < 145. && aboveEye < 74.;
}
// The silhouette and stepped roofline are independent of quality and distance.
// Furnish the roofs and balconies only where those pieces can be resolved.
void apartment(Model& home, const Parcel& lot, int layer, V tone, V cap, V frame, double distance, double eye,
               bool near, bool medium, int quality, std::vector<V>* docks = nullptr, unsigned facade = 0) {
    const bool district = docks != nullptr;
    bool climbing = district && reachableRoof(distance, lot.size.y - eye);
    auto shape = structure(lot);
    bool office = lot.use == Use::Business, house = lot.use == Use::House, factory = lot.use == Use::Works;
    for (int k = 0; k < shape.walls; ++k) {
        const auto& seg = shape.masses[k];
        V size = seg.size;
        double extend = k ? .0 : district && distance > 1230. ? (distance > 1920. ? 8. : 2.2) : .32;
        size.y -= ridge(lot);
        Model m = home;
        m.p += m.axis(seg.base);
        // Vary podium stone and brick independently of the upper storeys.
        bool podium = k == 0 && shape.walls > 1 && office;
        int cladding = podium ? 4 + int((lot.id >> 3) & 1u) : layer;
        V color = podium ? mix(tone, V(1.24, 1.198, 1.14), .67) : tone * (k && office ? .932 + .027 * k : 1.);
        double h = size.y;
        m.box(Y * ((h - extend) * .5), {size.x, h + extend, size.z}, color, wallFinish(cladding));
        m.list[Box].back().mat += float(k ? (facade & 31u) : facade) / 1024.f;
        if (house || lot.roof.form != RoofSpec::Level) {
            pitchedRoof(m, lot, cap, frame, eye, near, medium, quality);
            if (!house && !factory && near && !(district && cladding < 2))
                ledges(m, size.x, h, size.z, cladding, frame, quality);
            return;
        }
        if (distance < 739.) {
            bool visible = district && medium && k + 1 == shape.walls && (climbing || eye > lot.size.y - 12.);
            roofCover(m, lot, size, cap, frame, visible && RoofPlant::flatRoof(lot), near && quality > 0);
        }
        if (!factory && medium && (near || office) && !(district && cladding < 2))
            ledges(m, size.x, h, size.z, cladding, frame, near && quality > 0);
        if (near && k + 1 < shape.walls && quality > 0) {
            const auto& upper = shape.masses[k + 1];
            // Metal parapet caps on exposed setback edges.
            for (int s : {-1, 1}) {
                double ledge = (size.x - upper.size.x) * .5 - (upper.base.x - seg.base.x) * s;
                if (ledge > 1.26)
                    m.box({s * (size.x * .5 - .126), h + .224, 0.}, {.26, .452, size.z}, frame * .69, Concrete);
            }
        }
    }
    if (shape.lift) {
        const auto& stairs = shape.masses[shape.walls];
        home.box(stairs.base + Y * (stairs.size.y * .5), stairs.size, frame * .828, Weatherboard);
        if (medium) {
            home.box(stairs.base + Y * (stairs.size.y - .071),
                     {stairs.size.x + .281, .142, stairs.size.z + .291}, cap * .786, GravelRoof);
            double x = stairs.base.x < 0. ? stairs.size.x * .5 : -stairs.size.x * .5;
            home.box(stairs.base + V(x, 1.099, 0.), {.091, 2.219, 1.24}, ink, Panel);
            if (eye > lot.size.y - 9. && quality)
                liftDetails(home, stairs, x, frame, near);
        }
    }
    if (district && medium && RoofDock::candidate(lot)) {
        RoofDock dock(lot, shape);
        if (dock.id >= 0) {
            chargeRoof(home, lot, dock, near && eye > lot.size.y - 7., quality);
            if (distance < 226.)
                docks->push_back(lot.base + dock.deck);
            return;
        }
    }
    if (!medium || factory || (!climbing && eye < lot.size.y - 15.) || lot.floors < 3)
        return;
    const auto& top = shape.masses[shape.walls - 1];
    V area = top.size;
    double sign = top.base.x < 0. ? 1. : -1.;
    RoofPlant plant(lot, top);
    if (!plant.count)
        return;
    V bank = plant.bank;
    if (near && quality > 0)
        roofServices(home, shape, plant, frame);
    V power(.103, .178, .221);
    if (plant.kind < RoofPlant::Solar) {
        static constexpr Shape kits[] = {RoofTanks, RoofDish, RoofCooling, RoofHandler, RoofVents};
        for (int i = 0; i < plant.count; ++i) {
            Model rooftop = home;
            rooftop.p += home.axis(plant.anchor(i));
            if (quality || near)
                rooftop.stockPart(kits[plant.kind]);
            else
                rooftop.box(Y * (.5 * plant.size.y), plant.size, V(.494, .522, .528), Weatherboard);
        }
        return;
    }
    if (plant.kind == RoofPlant::Solar) {
        // Three rows of tilted collectors on the opposite side from the lift.
        double depth = std::min(2.07, area.z * .192);
        for (int i = 0; i < plant.count; ++i) {
            V p = plant.anchor(i) + Y * (.124 + .109 * depth);
            home.put(p, X * plant.size.x, {0., .117, .025}, {0., -.208 * depth, .978 * depth}, power, RoofPanel,
                     Box);
            if (near)
                home.box(p - Y * .137, {plant.size.x * .8, .235, depth * .45}, pewter);
        }
    } else {
        int count = plant.count;
        double width = plant.size.x;
        double pitch = plant.pitch;
        for (int k = 0; k < count; ++k) {
            V p = plant.anchor(k) + Y * .436;
            home.box(p, {width, .872, pitch * .83}, frame * .914, Weatherboard);
            home.rod(p + Y * .439, p + Y * .517, std::min(width, pitch * .83) * .392, ink, Panel);
        }
        if (near && quality > 0) {
            V feed = bank + X * (-sign * (width * .5 + .326));
            home.box(feed + Y * .216, {.44, .414, pitch * count}, pewter, Weatherboard);
        }
    }
}

void portExchange(Model& m, const Waterfront& plan, int i) {
    const V stone(.744, .705, .618), mullion(.388, .417, .421), bronze(.302, .275, .224);
    auto& part = plan.parts[i];
    const double w = part.size.x, h = part.size.y, d = part.size.z;
    if (i == 0) {
        // Two taller public floors at the quayside and a recessed loading
        // elevation facing the railway.
        m.box({0., 6.44, d * .5 + .055}, {w * .897, 6.72, .16}, glass, Lobby);
        for (int j = -4; j <= 4; ++j)
            m.box({j * w * .11, 6.355, d * .5 + .119}, {.603, 6.61, .233}, stone, Concrete);
        m.box({0., 9.87, d * .5 + .093}, {w + .28, .386, .367}, bronze, Metal);
        m.box({0., 15.35, 0.}, {w + .246, 1.094, d + .221}, bronze, Weatherboard);
        return;
    }
    if (i == 3) {
        // The screened upper storey is smaller and set back from the
        // office floor. Its dark slots break up the lit upper edge.
        for (int j = 0; j < 5; ++j)
            m.box({0., .792 + 1.338 * j, 0.}, {w + .19, .424, d + .19}, ink, Weatherboard);
        return;
    }
    for (int s : {-1, 1}) {
        double a = s * (d * .5 + .071);
        for (int k = -2; k <= 2; ++k) {
            double x = (w - .612) * k * .248;
            m.box({x, h * .5, a}, {k == -2 || k == 2 ? .46 : .188, h, .219}, i == 1 ? mullion : stone,
                  Concrete);
        }
        m.box({s * (w * .5 + .061), h * .5, -d * .31}, {.216, h, d * .202}, i == 1 ? bronze : mullion,
              Weatherboard);
        m.box({s * (w * .5 + .079), h * .5, d * .413}, {.25, h, .511}, stone, Concrete);
    }
    for (double y = 31.; y < h - 4.; y += 34.02) {
        m.box({0., y, 0.}, {w + .206, 2.31, d + .201}, bronze, Weatherboard);
        m.box({0., y - 1.092, 0.}, {w + .35, .165, d + .35}, mullion, Concrete);
    }
}
void tower(Model& m, const CityLot& lot, Random& sequence) {
    Waterfront plan(lot);
    const double w = lot.size.x, h = lot.size.y, d = lot.size.z;
    const bool service = plan.landing, landmark = plan.form == Waterfront::Exchange;
    // The street trees use the original per-block sequence. Local detail
    // draws from the lot's own stable seed.
    if (!landmark)
        for (int k = 0; k < 4; ++k)
            sequence.next();
    Random rng{plan.seed};
    V frame = mix(V(.266, .267, .259), V(.814, .791, .738), rng.range(.222, .864));
    int layer = plan.form == Waterfront::Shed ? 2 + int((plan.seed >> 3) & 1u)
                : h > 64.                     ? 6 + int((plan.seed >> 5) & 1u)
                : h > 29.                     ? 4 + int((plan.seed >> 5) % 4u)
                                              : int((plan.seed >> 3) % 2u);
    if (service && m.p.x < 46.)
        layer = m.p.z < -50. ? 2 : m.p.z < -17. ? 1 : m.p.z < 22. ? 4 : 0;
    V tone = mineral(layer, rng);
    V chalk(.731, .701, .622), slate(.242, .266, .275), panel(.368, .396, .413);
    for (int i = 0; i < plan.count; ++i) {
        const auto& part = plan.parts[i];
        Model wall = m;
        wall.p += m.axis(part.base);
        V size = part.size;
        double a = size.x, b = size.z, y = size.y;
        bool plinth = !i && plan.count > 1;
        bool wing = plan.form == Waterfront::Wing && i == 1;
        int finish = plinth ? (h > 34. ? 5 : 4) : wing ? int((plan.seed >> 2) & 1u) : layer;
        bool curtain = landmark ? i == 2
                                : !plinth && !wing && h > 53. &&
                                      ((plan.seed >> 5) % 5u == 0 || plan.form == Waterfront::Slab);
        V paint = plinth ? mix(tone, V(1.45, 1.289, 1.135), .541) : wing ? tone * .784 : tone;
        if (curtain)
            paint = mix(V(.209, .263, .282), V(.319, .327, .331), rng.next());
        Material surf = curtain ? Windows : wallFinish(finish);
        if (landmark && !curtain) {
            surf = i == 3 ? Weatherboard : wallFinish(i == 1 ? 6 : 4);
            paint = i == 3 ? panel : V(1.54, 1.485, 1.384);
        }
        wall.box(Y * (y * .5), size, paint, surf);
        wall.box(Y * (y + Waterfront::coping - Waterfront::band * .5),
                 {a + 2. * Waterfront::border, Waterfront::band, b + 2. * Waterfront::border},
                 plinth ? slate : frame, GravelRoof);
        if (landmark) {
            portExchange(wall, plan, i);
        } else if (plan.lobby || (!i && h > 72.)) {
            ledges(wall, a, y, b, finish, frame, service);
            if (service || h > 59.)
                wall.box(Y * (y - .431), {a + .302, .102, b + .302}, ink, Metal);
        }
        if (!landmark && i && h > 41. && ((plan.seed >> 4) % 4u) != 2u) {
            // Precast stair return and a narrow strip of shaded glazing.
            // The returns stay inside the coping overhang.
            double x = ((plan.seed & 32u) ? 1. : -1.) * a * .313;
            double z = ((plan.seed & 4u) ? 1. : -1.) * (b * .5 + .059);
            wall.box({x, y * .5, z}, {std::min(a * .255, 4.3), y, .188}, curtain ? chalk : frame, Concrete);
            wall.box({x + a * .030, y * .5, z * 1.008}, {std::min(a * .094, 1.05), y - .5, .117}, slate,
                     Windows);
        }
        if (!landmark && (plinth || h > 62.) && ((plan.seed >> 5) & 1u)) {
            double rise = plinth ? 1.08 : 1.66;
            wall.box(Y * (y - rise * .5 - .346), {a + .138, rise, b + .149}, panel, Weatherboard);
        }
    }
    if (plan.lift.size.y > 0.) {
        const auto& room = plan.lift;
        m.box(room.base + Y * ((room.size.y - .2) * .5), room.size + Y * .2,
              service ? V(.421, .427, .418) : frame * .756, service ? Dock : Weatherboard);
        if (!service && (plan.seed & 3u) == 0u)
            m.box(room.base + Y * (room.size.y - .084), {room.size.x + .18, .169, room.size.z + .174}, slate,
                  GravelRoof);
    }
    if (plan.kit != Waterfront::None) {
        static constexpr Shape kits[] = {Box, RoofCooling, RoofVents, RoofTanks, RoofHandler, RoofDish};
        auto& p = plan.plant;
        m.box(p.base + Y * (p.size.y * .5), p.size, V(1.), Finish, kits[int(plan.kit)]);
    }
    if (service) {
        for (int i : {-1, 1})
            for (int j : {-1, 1}) {
                m.box({i * (w * .22 - .185), h + 1.813, j * (d * .27 - .365)}, {.116, .022, .49}, sand, Paint);
                m.box({i * (w * .22 - .37), h + 1.813, j * (d * .27 - .18)}, {.48, .022, .11}, sand, Paint);
            }
    }
    if (plan.antenna > 0.) {
        const double tip = h + plan.antenna;
        m.rod(Y * h, Y * tip, .237, slate);
        if (landmark) {
            for (int j = 0; j < 4; ++j)
                m.rod(Y * (tip - 17.6 + j * 4.), Y * (tip - 15.6 + j * 4.), .27, red, Paint);
        }
        m.rod(Y * (tip - .698), Y * tip, .433, red, Light);
    }
    if (plan.lobby) {
        m.box({0, 1.7, 0}, {w + .45, 3.3, d + .45}, glass, Lobby);
        if (service)
            podium(m, w, h, d, frame);
        m.box({0, 3.55, 0}, {w + 2., .31, d + 2.}, frame, GravelRoof);
        for (int s : {-1, 1}) {
            m.box({s * (w * .5 + .27), 3.24, 0}, {.12, .21, d}, V(.212, .231, .235), Weatherboard);
            for (int k = -2; k <= 2; ++k)
                m.box({s * (w * .5 + .18), 1.71, k * d * .204}, {.42, 3.38, .38}, frame, Concrete);
        }
    }
}
// Same 8 m centre radius and tangency points as the autonomous outer lane.
// Paint and slab lines are evaluated in metres on the road material.
void boulevard(Model& m) {
    const V asphalt(.218, .237, .257);
    for (int i : {-1, 1}) {
        m.box({64. + 50 * i, .018, -10.}, {11., .035, 191.}, asphalt, Boulevard);
        m.box({64., .018, -10. + 90. * i}, {89., .035, 11.}, asphalt, Boulevard);
        for (int s : {-1, 1}) {
            double r = 50. + s * 5.54;
            m.box({64. + r * i, .082, -10.}, {.18, .164, 164.}, pewter, Concrete);
            m.box({64., .082, -10. + i * (r + 40.)}, {84., .164, .18}, pewter, Concrete);
        }
        m.box({14., .018, -10. + i * 97.75}, {11., .035, 4.5}, asphalt, Boulevard);
        for (int j : {-1, 1}) {
            V o(64. + i * 42., .082, -10. + j * 82.);
            m.box({o.x + i * 1.25, .018, o.z + j * 1.25}, {2.51, .035, 2.51}, asphalt, Boulevard);
            for (double radius : {2.43, 13.56}) {
                if (i < 0 && radius > 10.)
                    continue;
                for (int k = 0; k < 10; k++) {
                    auto arc = [&](int q) {
                        double a = q * pi * .05;
                        return o + V(i * cos(a), 0., j * sin(a)) * radius;
                    };
                    m.rod(arc(k), arc(k + 1), .083, pewter, Concrete, Box);
                }
            }
        }
    }
}
// Continuous pavement, a small terminal, and a planted embankment. This
// geometry is compiled into the normal static distance bins exactly once.
void promenade(Lists& all, std::vector<Plant>& avenue) {
    using Q = Esplanade;
    Model m(all);
    const V stone(.427, .411, .38), zinc(.378, .387, .383), pipe(.159, .181, .197), whitewash(.72, .71, .68),
        steel(.161, .212, .219), brassRail(.824, .568, .124);
    for (auto d : Q::decks) {
        double x = (d.x0 + d.x1) * .5;
        double a = Q::height(x, d.z0), b = Q::height(x, d.z1);
        V middle(x, .5 * (a + b), (d.z0 + d.z1) * .5);
        V across = X * (d.x1 - d.x0), along(0., b - a, d.z1 - d.z0);
        // Give the mesh a square vertical face at both ends of the grade.
        m.put(middle - Y * 3., across, Y * 6., along, stone, QuayRoad, Box);
    }
    // Capped retaining walls, mooring fenders, zinc facing plates.
    auto wall = [&](int side, double start, double end) {
        V a(side ? side * Q::edge : start, Q::level, side ? start : Q::north);
        double length = end - start;
        Model f(all, a, pi * .5 * side);
        double c = length * .5 * double(side == -1 ? -1 : 1);
        f.box({c, -.213, 0.}, {length, .477, .323}, stone, Concrete);
        f.box({c, -1.441, -.018}, {length, 1.99, .086}, zinc, Concrete);
        for (int j = 0; j < int(length / 12.4); ++j) {
            double u = 6.2 + j * 12.4;
            if (!side && std::abs(start + u - 14.) < 8.6)
                continue;
            double rise = side == -1 ? Q::height(-Q::edge, start + u) - Q::level : 0.;
            double x = side == -1 ? -u : u;
            f.box({x, -1.679 + rise, .139}, {.767, 3.06, .566}, black, Tread);
            f.box({x, -.34 + rise, .448}, {.545, .215, .072}, brassRail, Paint);
            f.box({x, -.12 + rise, .154}, {2.31, .161, .106}, steel, Metal);
        }
    };
    wall(0, -Q::edge, Q::edge);
    wall(-1, Q::north, Q::toe);
    wall(1, Q::north, Q::end);
    Random r{0xc72381fu};
    Q::visit([&](const Q::Part& a) {
        Model f(all, a.base, a.yaw);
        V s = a.size;
        int k = a.variant;
        switch (a.kind) {
        case Q::Hut: {
            const V tones[] = {{.321, .25, .187}, {.724, .697, .632}, {.226, .286, .287}, {.345, .319, .274}};
            f.box(Y * (s.y * .5), s, tones[k], k == 0 ? Weatherboard : Concrete);
            double w = s.x - .69;
            int bays = std::max(3, int(w / 3.75));
            double step = w / bays;
            // A regular, shadowed colonnade with full-height ticket halls,
            // loading doors on the sheds and a glazed clerestory.
            for (int j = 0; j < bays; ++j) {
                double x = (j + .5) * step - w * .5;
                bool roller = k == 3 || (k == 1 && (j == 1 || j == 2));
                double y = roller ? 3.24 : 3.62;
                f.box({x, y * .5, s.z * .5 + .044}, {step - .175, y, .127}, roller ? pipe : V(.224, .264, .27),
                      roller ? RollerDoor : Lobby);
                f.box({x - step * .5, s.y * .5, s.z * .5 + .065}, {.235, s.y, .31}, k == 1 ? stone : whitewash,
                      Concrete);
                if (k == 0 || k == 2) {
                    double rise = s.y - 4.15;
                    f.box({x, s.y - .311 - rise * .5, s.z * .5 + .055}, {step - .262, rise, .155}, glass,
                          Lobby);
                }
            }
            f.box({.5 * w, .5 * s.y, s.z * .5 + .065}, {.235, s.y, .31}, whitewash, Concrete);
            f.box({0., 3.742, s.z * .5 + .48}, {s.x + .12, .184, 1.28}, steel, Metal);
            f.box({0., 3.619, s.z * .5 + .951}, {s.x - .38, .077, .149}, V(1., .841, .615), StreetLED);
            break;
        }
        case Q::Canopy: {
            f.box(Y * (s.y * .5), s, k == 2 ? zinc : stone, GravelRoof);
            f.box({0., s.y * .35, s.z * .5 + .022}, {s.x, .158, .077}, k == 1 ? brassRail : pipe);
            break;
        }
        case Q::Skylight:
            f.box(Y * (s.y * .5), s, glass, Windows);
            f.box(Y * (s.y - .064), {s.x + .113, .128, s.z + .18}, pipe, Metal);
            break;
        case Q::Lantern:
            f.rod({}, Y * 5.93, .094, pipe);
            f.rod(Y * .015, Y * .491, .136, zinc);
            f.rod(Y * 5.33, Y * 5.907 - Z * .649, .041, zinc, Metal, Box);
            f.box({0., 5.947, -.651}, {.331, .169, 1.352}, pipe);
            f.box({0., 5.826, -.976}, {.293, .094, .643}, V(1., .832, .581), StreetLED);
            break;
        case Q::Rail:
            for (auto h : {.33, .711, 1.088})
                f.box({0., h, 0.}, {s.x, h > 1. ? .089 : .038, .085}, h > 1. ? zinc : pipe);
            for (int j = -2; j <= 1; ++j)
                f.box({j * 2. + .023, .545, 0.}, {.069, 1.104, .108}, pipe);
            break;
        case Q::Tree: {
            double angle = r.range(.0, pi * 2.);
            double height = r.range(4.956, 8.185);
            f.box(Y * .013, {1.068, .032, 1.042}, ink, Panel);
            avenue.push_back({floats(f.p), float(height), float(cos(angle)), float(sin(angle)),
                              float(r.range(.104, .802)), 1.f});
            break;
        }
        case Q::Planter: {
            f.box(Y * (s.y * .5), s, stone, Concrete);
            f.box(Y * (s.y + .009), {2.32, .021, 1.08}, pipe, Panel);
            for (double x : {-.77, .77}) {
                double angle = r.next() * pi * 2.;
                avenue.push_back({floats(f.p + f.axis({x, s.y, 0.})), .91f, float(cos(angle)),
                                  float(sin(angle)), float(r.next()), 2.f});
            }
            break;
        }
        case Q::Bollard:
            f.rod({}, Y * .61, .148, brassRail, Paint);
            f.box(Y * .599, {.367, .108, .467}, brassRail, Paint);
            f.box(Y * .053, {.472, .103, .459}, pipe);
            break;
        case Q::Seat:
            f.stockPart(StreetBench);
            break;
        case Q::Stop:
            f.stockPart(StopFrame);
            f.stockPart(StopGlass);
            break;
        case Q::Cycle:
            // Racks stay here. Individual cycles live in the published bay list.
            break;
        case Q::Bin:
            f.stockPart(StreetBin);
            break;
        case Q::Kiosk:
            f.stockPart(StreetVendor);
            break;
        case Q::Standpipe:
            f.stockPart(StreetHydrant);
            break;
        }
    });
}

void roadLight(Model& m, double reach) {
    // A pair of cut-off luminaires share the pavement pole. The longer
    // cantilever lights the middle lanes without an obstacle in the median.
    const V grey(.408, .435, .449);
    m.box({0., .471, 0.}, {.375, .942, .375}, grey);
    m.rod(Y * .426, Y * 8.14, .113, pewter, Metal, Box);
    m.rod(Y * 7.551, V(reach, 8.477, 0.), .08, grey, Metal, Box);
    m.rod(Y * 6.64, V(reach * .47, 7.99, 0.), .051, grey, Metal, Box);
    for (double arm : {2., reach}) {
        double h = 7.525 + .926 * arm / reach;
        m.box({arm, h - .105, 0.}, {1.56, .174, .439}, ink);
        m.box({arm, h - .21, 0.}, {1.28, .053, .36}, V(.929, .892, .787), StreetLED);
    }
}
void lamp(Model& m) {
    m.rod({}, Y * .66, .19, white);
    m.rod(Y * .15, Y * 5.9, .082, ink);
    m.rod(Y * 5.1, Y * 6.45 + X * 1.9, .084, pewter, Metal, Box);
    m.gem({2, 6.46, 0}, {1.34, .115, .22}, white);
    m.box({2, 6.37, 0}, {1.3, .05, .17}, V(.81, .764, .616), StreetLED);
    m.box({0, 3, 0}, {.275, .85, .23}, ink);
    m.box({0, 3, .12}, {.13, .62, .04}, amber, Paint);
}
// A short run shares footings with its neighbours. Shear along the actual
// slope so that the capping stone, rails and walkable top stay aligned.
void boundary(Lists& draft, const Verge& v, int k, V a, V b, double d, int quality) {
    Model m(draft, (a + b) * .5);
    V along = b - a, side = v.axis.Cross(Y);
    bool open = v.style == Verge::Rail;
    bool near = d < (quality == 2 ? 116. : quality == 1 ? 79. : 51.);
    bool fine = quality && d < (quality == 2 ? 66. : 39.);
    double grey = double((v.seed >> 7) & 255u) / 255.;
    V stone = mix(V(.311, .306, .281), V(.627, .6, .543), grey);
    V wall = v.style == Verge::Brick ? mix(V(.303, .229, .202), V(.589, .342, .234), grey) : stone;
    V coping = mix(wall, V(.621, .616, .587), .537);
    V steel = mix(V(.111, .14, .136), V(.237, .273, .258), grey);
    double h = v.height;
    auto beam = [&](double lower, double upper, double width, V colour, Material mat) {
        m.put(Y * ((upper + lower) * .5), along, Y * (upper - lower), side * width, colour, mat, Box);
    };
    auto pillar = [&](double t, double base, double top, double size, V colour, Material finish) {
        m.box(along * t + Y * ((top + base) * .5), {size, top - base, size}, colour, finish);
    };
    if (open) {
        beam(-.41, .211, .172, stone, Concrete);
        beam(h - .062, h, .068, steel, Metal);
        if (near) {
            beam(.285, .337, .046, steel, Metal);
            int div = fine ? 16 : 6;
            for (int j = 1; j < div; ++j)
                pillar(double(j) / div - .5, .211, h - .041,
                       j == div / 2 ? .058
                       : fine       ? .024
                                    : .035,
                       steel, Metal);
        }
    } else {
        auto mat = v.style == Verge::Brick ? BoundaryBrick : Concrete;
        beam(-.48, h - .087, .194, wall, mat);
        beam(h - .094, h, .256, coping, Concrete);
        if (near)
            beam(-.19, .114, .228, wall * .727, Concrete);
    }
    if (near || open) {
        for (int j : {-1, 1}) {
            if (j < 0 && k > 0 && (v.fences & (1u << (k - 1))))
                continue;
            pillar(.5 * j, -.325, h, open ? .109 : .267, open ? steel : wall, open ? Metal : Concrete);
            if (fine && !open)
                pillar(.5 * j, h - .116, h, .309, coping, Concrete);
        }
    }
}
constexpr Shape streetStock[] = {StopFrame,     StreetBench, StreetCycle, StreetVendor,
                                 StreetHydrant, StreetPost,  StreetBin,   StreetPole};
void suspendCables(Lists& draft, const FeedSpan& span, double lo, double hi, V eye, int quality) {
    // Clipping a quadratic to a subinterval scales its sag by the square
    // of the interval length. Both cells therefore meet at the same point.
    // Use the uncut span's midpoint so adjacent cells choose the same
    // wires on either side of the joint, including on economy settings.
    double distance = flat((span.a + span.b) * .5, eye);
    if (distance > (quality == 2 ? 346. : quality == 1 ? 257. : 154.))
        return;
    for (auto& wire : FeedSpan::lines) {
        if (distance > (quality == 2 ? 186. : quality == 1 ? 157. : 134.) && wire.thickness < .04)
            continue;
        V a = span.point(wire, lo), b = span.point(wire, hi);
        double drop = span.sag(wire) * (hi - lo) * (hi - lo);
        Model m(draft, (a + b) * .5);
        m.put({}, b - a, Y * drop, span.out * wire.thickness, wire.thickness < .04 ? V(.194, .189, .165) : ink,
              Feeder, Cable);
    }
}
void feeder(Lists& draft, const CityPage& page, const Quarter& block, const PowerWay& way, V origin, V eye,
            int quality) {
    const auto& span = way.span;
    suspendCables(draft, span, 0., 1., eye, quality);
    for (int sign : {-1, 1}) {
        FeedSpan link;
        if (!way.link(page, block, sign, link))
            continue;
        double t = ((origin - link.a).Dot(link.axis()) + sign * .5 * CityPage::step) / link.run();
        suspendCables(draft, link, sign < 0 ? t : 0., sign < 0 ? 1. : t, eye, quality);
    }
}
template <class PlantFn>
void pocketGarden(Lists& draft, PlantFn& plant, const Pocket& park, double dist, bool close, int quality) {
    Model m(draft, park.p, azimuth(park.out));
    // Trees remain billboards at distance. Model pivots keep the paths
    // clear. Their contact coordinates live in Pocket, not in the cache.
    for (int i = 0; i < park.trees(); ++i) {
        double h, turn, tone;
        int kind;
        V base = park.tree(i, h, kind, tone, turn);
        plant(park.point(base), h, turn, tone, kind);
        if (!close || !quality || park.kind == Pocket::Court)
            continue;
        // Along the entry walk keep the shrub outside the canopy's trunk.
        double offset = i < 4 ? -.713 : .862;
        auto bush = base + V{base.x > 0. ? offset : -offset, 0., base.z > .0 ? -.379 : .379};
        plant(park.point(bush), .84 + .663 * tone, turn, .68, 2);
    }
    if (park.kind == Pocket::Court) {
        int hue = (park.seed >> 7) % 4;
        const V paint[] = {{.276, .381, .359}, {.446, .277, .213}, {.241, .352, .395}, {.334, .368, .363}};
        m.box({0., -.085, 0.}, {16.372, .226, 16.254}, paint[hue], HalfCourt);
        if (dist < 274.)
            Model(draft, park.point({0., .026, Pocket::hoop}), azimuth(park.out)).stockPart(GardenHoop);
    } else if (park.kind == Pocket::Play) {
        if (dist < 243.)
            Model(draft, park.p, azimuth(park.out) + park.turn() * pi * .5)
                .stockPart(GardenSlide, V(.842 + .033 * (park.seed & 7u), .81 + .021 * ((park.seed >> 3) & 7u),
                                          .825 + .031 * ((park.seed >> 6) & 7u)));
    } else if (dist < 236.) {
        V beam(.417, .339, .244), wood(.518, .418, .303), zinc(.315, .346, .339);
        for (int side : {-1, 1}) {
            V base = park.bench(side);
            for (int j : {-1, 1}) {
                V x = base + Z * (1.227 * j);
                m.box(x + Y * 1.286, {.146, 2.572, .146}, zinc);
                m.box(x + Y * 2.519, {2.634, .183, .132}, beam, Weatherboard);
                if (close)
                    m.box(x + Y * .178, {.253, .408, .253}, V(.544, .529, .491), Concrete);
            }
            if (close && quality) {
                for (int j = -4; j <= 4; ++j)
                    m.box(base + Y * 2.676 + X * (.281 * j), {.176, .157, 3.18}, wood * (1. + .041 * (j % 3)),
                          Weatherboard);
            } else
                m.box(base + Y * 2.676, {2.45, .129, 3.091}, wood, Weatherboard);
        }
    }
    if (close) {
        for (int sign : {-1, 1})
            Model(draft, park.point(park.bench(sign)), azimuth(-park.side * sign)).stockPart(StreetBench);
    }
}
template <class PlantFn>
void vergeModel(Lists& draft, Scene::Urban& cache, PlantFn& plant, const Quarter& block, V p, V eye,
                const CityPage& area, double dist, double mid, int quality, double detailed) {
    const unsigned edges = area.edges(block.cell);
    bool close = dist < (quality == 2 ? 264. : quality == 1 ? 207. : 156.);
    for (int face = 0; face < 4; ++face) {
        if (!(edges & (1u << face)))
            continue;
        Verge v(block, p, face);
        PowerWay way;
        if (dist < mid && PowerWay::enabled(area, block, face) && way.load(v))
            feeder(draft, area, block, way, p, eye, quality);
        for (int k = 0; k < Verge::count; ++k) {
            unsigned bit = 1u << k;
            if (dist < detailed && (v.stalls & bit)) {
                Fixture item;
                if (v.furnishing(k, item)) {
                    Model curb(draft, item.pos, item.quarter * pi * .5);
                    if (item.kind == FixtureKind::Cycle)
                        cache.bays.push_back(cycleMotor(item.pos, azimuth(-curb.w)));
                    else
                        curb.stockPart(streetStock[int(item.kind)]);
                }
            }
            if (v.trees & bit) {
                double h, tone, turn;
                int kind;
                V pos = v.tree(k, h, tone, turn, kind);
                if (Verge::ground(pos))
                    plant(pos, h, turn, tone, kind, quality == 2 ? 571. : quality ? 440. : 313.);
            }
            if (dist >= mid) {
                // The distant footprint needs the arm tip, not another
                // post, power line, ground query or collision body.
                if (v.lamps & bit)
                    cache.lights.push_back(floats(v.position(k, v.lampLine + 2.) - draft.origin));
                continue;
            }
            if (v.lamps & bit) {
                V pos = v.position(k, v.lampLine);
                if (Verge::ground(pos)) {
                    Model pole(draft, pos);
                    pole.u = v.outward;
                    pole.w = pole.u.Cross(Y);
                    if (way.slots & bit) {
                        Model mast(draft, pos);
                        mast.w = -v.outward;
                        mast.u = Y.Cross(mast.w);
                        mast.stockPart(GridMast);
                        mast.box({0., 5.071, -1.088}, {.177, .031, .317}, V(.94, .903, .726), StreetLED);
                        cache.lights.push_back(floats(pos + mast.axis({0., 5.046, -1.088}) - draft.origin));
                    } else if (close)
                        lamp(pole);
                    else {
                        pole.box(Y * 2.796, {.129, 5.592, .129}, ink);
                        pole.rod(Y * 5.337, Y * 6.43 + X * 2., .065, pewter, Metal, Box);
                        pole.box({2., 6.41, 0.}, {1.215, .096, .204}, V(.89, .826, .741), StreetLED);
                    }
                    if (!(way.slots & bit))
                        cache.lights.push_back(floats(pos + pole.axis({2., 6.37, 0.}) - draft.origin));
                }
            }
            if (close && (v.fences & bit)) {
                V a, b;
                if (!v.panel(k, a, b))
                    continue;
                double d = length((a + b) * .5 - eye);
                boundary(draft, v, k, a, b, d, quality);
                if (quality && d < 130. && v.style == Verge::Garden) {
                    Random r{v.seed + unsigned(k) * 0x9e3779b9u};
                    V line = (a + b) * .5 - v.outward * .681;
                    int n = (v.seed & 1u) ? 3 : 2;
                    for (int i = 0; i < n; ++i) {
                        V q = line + v.axis * ((i - (n - 1) * .5) * 1.747 + r.range(-.178, .178));
                        if (Verge::ground(q)) {
                            double height = r.range(.941, 1.714), yaw = r.range(.0, 6.28);
                            plant(q, height, yaw, r.next(), 2);
                        }
                    }
                }
            }
        }
    }
}
void rail(Model& m, int n) {
    for (int i = 0; i <= n; ++i) {
        double z = i * 4.;
        m.gem({0, .12, z}, {.29, .24, .3}, ink);
        m.box({0, .58, z}, {.093, 1.04, .11}, white);
        m.box({0, .89, z + .065}, {.11, .12, .024}, amber, Light);
    }
    for (double h : {.34, .62, 1.06})
        m.rod(Y * h, Y * h + Z * (4. * n), h > 1 ? .048 : .019, h > 1 ? white : pewter);
}
void pad(Model& m) {
    for (int i = 0; i < 48; ++i) {
        double a = i * pi / 24;
        V q = right(a) * 4.8;
        m.box(q + Y * .035, {.13, .03, .54}, i % 4 ? white : amber, Paint, Box, a);
        if (i % 4 == 0)
            m.box(q * 1.035 + Y * .07, {.12, .08, .32}, cyan, Light, Box, a);
    }
    for (int s : {-1, 1})
        m.box({s * 1.4, .028, 0}, {.22, .03, 3.25}, white, Paint);
    m.box({0, .028, 0}, {3., .03, .22}, white, Paint);
}
void station(Model& m) {
    m.gem({0, .24, 0}, {2.5, .48, 1.44}, ink);
    m.gem({0, .87, 0}, {2.35, .95, 1.38}, white);
    m.gem({0, 1.4, 0}, {2.65, .19, 1.62}, black);
    for (int s : {-1, 1}) {
        m.gem({s * 1.15, 1.67, -.48}, {.22, 2.75, .35}, amber);
        m.box({s * .85, .92, .71}, {.24, .58, .06}, ink);
        m.box({s * .85, 1.13, .75}, {.17, .09, .025}, mint, Light);
    }
    m.gem({0, 3.06, 0}, {2.85, .25, 1.84}, white);
    m.box({0, 2.9, .62}, {2.38, .04, .12}, cyan, Light);
    m.gem({0, 2.15, -.45}, {1.96, 1., .18}, glass, Glass);
    for (int j = 0; j < 6; j++)
        m.box({-.43, 2.46 - j * .11, -.34}, {.65 + .23 * sin(4 * j), .034, .03}, cyan, Light);
    for (int j = 0; j < 3; j++)
        m.box({.45, 2.3 - j * .14, -.34}, {.45, .065, .03}, j == 0 ? amber : mint, Light);
    for (int j = 0; j < 8; j++)
        m.box({0, .62 + .075 * j, .7}, {.85, .028, .03}, ink);
}
// Installed racks, conduit and service markings live in the static cells.
// Only the assemblies on top can disappear with the inventory bitmask.
void bays(Model& port) {
    const auto& p = nodes[1];
    port.box(p.pos + V(0., .056, -1.23), {1.14, .112, 9.48}, ink);
    for (int i = -2; i <= 1; i++) {
        Model unit(port.list, p.pos + Z * (i * 2.46), p.yaw);
        unit.gem({0., .112, 0.}, {2.01, .224, 1.13}, pewter, Concrete);
        for (int side : {-1, 1}) {
            unit.box({.772 * side, .375, .0}, {.087, .321, .873}, white);
            unit.box({0., p.base - .03, .419 * side}, {2.09, .06, .12}, ink);
            unit.box({.971 * side, .302, .41}, {.046, .114, .087}, brass);
        }
        unit.gem({0., .314, -.467}, {.638, .32, .20}, ink);
        unit.box({-.11, .393, -.571}, {.227, .061, .025}, i ? mint : amber, Light);
        unit.box({.21, .33, -.577}, {.074, .14, .033}, pewter);
        if (i)
            unit.box(Y * (p.base + .5 * p.size.y), p.size, V(.916, .972, 1.), Photovoltaic, Helio);
    }
    for (int k : {-1, 1}) {
        V start = p.pos + V(-.399, .348 + .079 * k, 3.292);
        port.rod(start, start - Z * 8.86, .033, k > 0 ? ink : brass);
        port.rod(start - Z * 8.86, start - Z * 8.86 - Y * .32, .032, ink);
    }
    // Five service stalls. The centre slot and chargers stay put.
    port.box({36.7, .011, -57.66}, {17.2, .022, 6.24}, V(.278, .3, .321), Panel);
    for (int j = 0; j <= 5; ++j)
        port.box({28.2 + 3.4 * j, .028, -57.66}, {.078, .012, 5.77}, white, Paint);
    for (int j = 0; j < 5; ++j) {
        Model slot(port.list, {29.9 + 3.4 * j, .02, -60.32});
        for (int s : {-1, 1}) {
            slot.gem({s * .77, .068, .78}, {.84, .136, .21}, ink);
            slot.box({s * .77, .138, .79}, {.427, .018, .147}, amber, Paint);
        }
        slot.gem({0., .47, 0.}, {.65, .94, .37}, pewter);
        slot.box({0., .836, .193}, {.37, .073, .025}, j == 2 ? cyan : amber, Light);
        slot.box({0., .523, .192}, {.184, .323, .037}, ink);
        slot.box({0., .36, -.184}, {.295, .06, .036}, brass);
    }
    for (int i = 12; i < donorCount; ++i) {
        const auto& n = nodes[i];
        Model clamp(port.list, n.pos, n.yaw);
        clamp.box({0., n.base * .5, 0.}, {n.size.x + .18, n.base, n.size.z + .18}, ink);
        for (int k : {-1, 1}) {
            clamp.box({0., n.base - .01, k * (n.size.z * .5 + .08)}, {n.size.x + .18, .048, .071}, brass);
            clamp.box({k * (n.size.x * .5 + .06), n.base, 0.}, {.052, .038, .44}, amber, Light);
        }
    }
    auto& a = nodes[0];
    Model stand(port.list, a.pos, a.yaw);
    stand.gem({0., a.base - .036, 0.}, {2.347, .072, 1.079}, white);
    stand.gem({0., .29, 0.}, {2.196, .58, .936}, ink);
    for (int k = 0; k < 4; k++) {
        stand.box({-.355, .127 + k * .128, .468}, {1.315, .115, .047}, pewter);
        stand.box({-.355, .146 + k * .128, .5}, {1.026, .019, .037}, black);
    }
    stand.box({.705, .329, .47}, {.602, .489, .051}, amber);
    stand.box({.927, .424, .50}, {.025, .195, .036}, ink);
    // The tyres and tools stay with the bench after the axle is removed.
    stand.tire({-.935, .352, .791}, .344, .22, black);
    stand.rod({.68, 0., .85}, {.68, .229, .85}, .337, black);
    stand.rod({.68, .23, .85}, {.68, .239, .85}, .197, pewter);
    stand.rod({.68, .24, .85}, {.68, .252, .85}, .095, ink);
    stand.box({-.254, .035, .838}, {.381, .07, .557}, pewter, Metal, Bevel, .36);
    // Isolated charger and cable at the disused service vehicle.
    Model charger(port.list, {5.24, 0., -20.48}, -pi * .5);
    charger.gem({0., .114, 0.}, {.813, .227, .583}, ink);
    charger.gem({0., .906, 0.}, {.68, 1.421, .434}, white);
    charger.box({0., 1.256, -.222}, {.546, .47, .037}, ink);
    charger.box({0., 1.219, -.245}, {.294, .058, .021}, amber, Light);
    for (int k = -1; k < 2; k++)
        charger.box({k * .106, 1.383, -.246}, {.077, .062, .026}, k == 1 ? amber : pewter);
    V prev{-.252, .863, -.222};
    for (int j = 1; j <= 12; j++) {
        double t = j / 12.;
        V point{-.452 - .183 * sin(pi * t), .492 + .431 * cos(2. * pi * t), -.222 + .415 * t};
        charger.rod(prev, point, .027, black);
        prev = point;
    }
    for (int j : {0, 2, 3, 4, 6, 7}) {
        auto& n = nodes[j];
        Model slot(port.list, n.pos, n.yaw);
        double dx = std::max(1.286, n.size.x * .5 + .194), dz = std::max(1.573, n.size.z * .5 + .314);
        if (j == 3 || j == 4 || j == 6) {
            slot.box({0., .5 * n.base - .007, 0.}, {n.size.x * .919, n.base + .014, n.size.z * .919}, ink,
                     Panel);
            for (int k = -1; k <= 1; ++k)
                slot.box({n.size.x * .459, n.base * .55, k * n.size.z * .293}, {.063, .032, n.size.z * .116},
                         amber, Paint);
        }
        for (int x : {-1, 1})
            for (int z : {-1, 1}) {
                slot.box({x * dx, .044, z * (dz - .37)}, {.073, .009, .832}, white, Paint);
                slot.box({x * (dx - .318), .044, z * dz}, {.689, .009, .073}, white, Paint);
                slot.box({x * (dx - .138), .044, z * (dz - .221)}, {.092, .009, .327}, amber, Paint);
            }
    }
}
struct CoachParts {
    Shape body, glass, hand, tyre;
};
constexpr CoachParts coaches[] = {
    {Apex, ApexGlass, ApexHand, ApexTyre},
    {Hybrid, HybridGlass, HybridHand, HybridTyre},
    {Saloon, SaloonGlass, SaloonHand, SaloonTyre},
    {Estate, EstateGlass, EstateHand, EstateTyre},
    {Scout, ScoutGlass, ScoutHand, ScoutTyre},
    {CargoVan, CargoVanGlass, CargoVanHand, CargoVanTyre},
    {Minibus, MinibusGlass, MinibusHand, MinibusTyre},
    {Fastback, FastbackGlass, FastbackHand, FastbackTyre},
    {CityCar, CityCarGlass, CityCarHand, CityCarTyre},
};
static_assert(std::size(coaches) == Game::coachCount);
void courierEV(Model frame, const Game* g, double advance, double angle, V shade, bool stopping, bool lamps,
               int index, double distance);
void wreck(Model& m, int i, double distance = 0., Material state = Parked) {
    if (i == 2 || i == 7 || i == 11) {
        auto d = nodes[i].size;
        m.box(Y * (d.y * .5), d, V(1.), state, i == 2 ? DonorEV : i == 7 ? EarthMover : FlatTruck);
        return;
    }
    if (i >= 8 && i <= 10) {
        const int index = i == 8 ? 2 : i == 9 ? 3 : 6;
        courierEV(m, nullptr, .4, 0., V(.72, .776, .85), false, false, index, distance);
        return;
    }
    constexpr Shape meshes[] = {Axle,  SolarPanel, Suv, Freighter, Generator,  Dish, Miner,    Digger,
                                Sedan, Suv,        Van, Flatbed,   SolarPanel, Dish, Generator};
    const V d = nodes[i].size;
    constexpr Shape close[] = {EDrive, Helio, Suv, CargoPod, PowerUnit, Dish, Miner,    Digger,
                               Sedan,  Suv,   Van, Flatbed,  Helio,     Dish, PowerUnit};
    static_assert(std::size(meshes) == donorCount && std::size(close) == donorCount);
    bool detail = distance < 108. * std::max(d.y, 1.18) && meshes[i] != close[i];
    m.box(Y * (d.y * .5), d, detail ? V(1.) : V(.8, .82, .81),
          !detail             ? (i >= 8 && i <= 11 ? RoadCoat : Metal)
          : close[i] == Helio ? Photovoltaic
                              : RoadCoat,
          detail ? close[i] : meshes[i]);
    if ((i == 3 && !detail) || i == 6)
        for (int sign : {-1, 1}) {
            m.rod({sign * .85, .14, 2.3}, {sign * .85, 1.3, 2.0}, .115, pewter);
            m.gem({sign * .85, .095, 2.36}, {.63, .19, .86}, ink);
        }
}
Material runningMaterial(const Game* g, bool stopping, bool lamps) {
    if (!lamps)
        return Parked;
    bool brake = g ? g->brakeLights() : stopping;
    if (g && g->velocity < -.15)
        return brake ? ReverseBrake : Backing;
    return brake ? StopLights : Finish;
}
// The reusable front/rear wheel instances remain separate from the body.
void courierEV(Model frame, const Game* g, double advance, double angle, V shade, bool stopping, bool lamps,
               int index, double distance) {
    const auto& info = coaches[index];
    Model body = frame;
    double pitch = g ? g->roadPitch : 0., bank = g ? g->roadBank : 0.;
    auto align = [&](Model& a, double tilt, double roll) {
        V f = forward(0., tilt), side = right(0.);
        V x = side * cos(roll) + side.Cross(f) * sin(roll);
        a.u = frame.axis(x);
        a.v = frame.axis(x.Cross(f));
        a.w = frame.axis(-f);
    };
    align(body, pitch + (g ? g->motion.pitch : 0.), bank + (g ? g->motion.roll : 0.));
    if (g)
        body.p += frame.axis(Y * g->motion.heave);
    Material state = runningMaterial(g, stopping, lamps);
    body.stockPart(info.body, shade, state);
    body.stockPart(info.glass);
    if (distance < 23.) {
        const auto& h = stock(info.hand);
        auto q = Quaternion::axis(Dashboard::spindle(index) * (-angle * Dashboard::ratio));
        // Tilt-column trim. Leave the scale visible through the rim.
        double rise = Steering::lift(index);
        body.put(h.centre + Y * rise, q.turn(X) * h.span.x, q.turn(Y) * h.span.y, q.turn(Z) * h.span.z, V(1.),
                 state, info.hand);
    }
    Model running = frame;
    align(running, pitch, bank);
    for (int s : {-1, 1}) {
        for (int k : {-1, 1}) {
            double turn = k < 0 ? atan2(tan(angle), 1. - s * .839 * tan(angle) / 2.79) : 0.;
            V center(s * .839, .344, k * 1.395);
            double spin = advance;
            if (g && g->motion.initialized) {
                const auto& tyre = g->motion.tyres[(k < 0 ? 0 : 2) + (s > 0)];
                spin = tyre.spin;
                turn = tyre.steer;
                center.y += tyre.compression;
            }
            V z = -forward(turn);
            // A half turn for the left wheel keeps the rim outboard and
            // triangle winding positive. Spin is still in road coordinates.
            V lateral = right(turn);
            running.put(center, lateral * (.270 * s), (Y * cos(spin) - z * sin(spin)) * .688,
                        (z * cos(spin) + Y * sin(spin)) * (.688 * s), V(1.), Finish, info.tyre);
            if (index == 0 && distance < 18.) {
                const V offset = stock(ApexPad).centre - stock(ApexTyre).centre;
                running.box(center + lateral * (offset.x * s) + Y * offset.y + z * offset.z,
                            stock(ApexPad).span, V(1.), Finish, ApexPad, turn);
            }
        }
    }
}
// Measured in the stock car frames (metres). Only the occupied cabin
// uses live instrument glass. No new draw lists for traffic or parked cars.
V wheelReadings(const Game& g) {
    auto& d = g.motion;
    double speed = std::hypot(g.velocity, d.lateral) * 3.6;
    double load = g.velocity < -.1 ? -d.drive : d.drive;
    return {g.velocity < -.1 ? -speed : speed, g.brakeLights() ? -std::max(.8, std::abs(load)) : load,
            std::max(d.skid, d.intervention)};
}
// Factory shells without a physical mirror use a recessed camera monitor.
// Its support belongs to the cab and obeys the same suspension movement.
void monitorMount(Model m, const Game& g) {
    if (!g.roadSkin().sealed() && g.coach >= 2)
        return;
    V back = -forward(g.car.yaw, g.roadPitch + g.motion.pitch), axle = right(g.car.yaw);
    double bank = g.roadBank + g.motion.roll;
    m.u = axle * cos(bank) + back.Cross(axle) * sin(bank);
    m.v = back.Cross(m.u);
    m.w = back;
    m.p = g.driverEye();
    auto a = Dashboard::monitor(g);
    V body{.072, .088, .104}, edge{.203, .225, .248};
    V joint = a.p - Z * .034;
    m.gem(a.p - Z * .019, {a.width + .023, a.height + .022, .035}, body);
    m.gem(joint, {.068, .048, .038}, edge);
    if (g.roadSkin().sealed()) {
        double h = g.roadSkin().bus() ? .641 : g.roadSkin().plant() ? .59 : .405;
        m.rod(joint, {a.p.x, h, a.p.z + .033}, .022, body, Metal, Box);
    } else {
        // Stand on the scuttle, with a telescoping stem and a wide foot.
        V foot = joint - Z * .129 - Y * (g.coach ? .287 : .27);
        m.rod(joint, foot, .0075, edge);
        m.rod(foot + Y * .041, foot - Y * .076, .013, body);
        m.rod(foot - Y * .035, foot - Y * .048, .039, body);
    }
}
// Rear, aerial and lidar cameras never receive the cabin rig. Couple
// each link and blade to the same chassis frame and sweep as the wet film.
void windscreenRig(Model m, const Game& g) {
    auto glass = Windscreen::fit(g);
    auto basis = Windscreen::at(g);
    auto& drive = g.rain.blades;
    const double angle = glass.angle(drive);
    const double sn = std::sin(angle), cs = std::cos(angle);
    const double length = glass.reach(cs);
    const V axis = X * sn + Y * cs, lateral = X * cs - Y * sn;
    const V rubber{.054, .062, .073}, steel{.147, .163, .175};
    m.u = basis.right;
    m.v = (basis.up * glass.rise - basis.front * glass.run) / glass.slant();
    m.w = m.u.Cross(m.v);
    m.p = g.driverEye() + basis.right * glass.centre - basis.up * glass.drop + basis.front * glass.base;
    for (int k = 0; k < (glass.single() ? 1 : 2); ++k) {
        V pivot = X * glass.pivot(k) - Y * glass.recess();
        V swivel = pivot + axis * (.559 * length);
        V elbow = pivot + axis * (.46 * length) + lateral * (.036 - .011 * k);
        V bearer = pivot + axis * (.6 * length);
        m.put(bearer, lateral * .015, axis * (.8 * length), Z * .009, rubber, CabinTrim, Box);
        m.put(bearer - Z * .006, lateral * .009, axis * (.693 * length), Z * .006, steel, CabinTrim, Box);
        m.rod(pivot - Z * .028, elbow - Z * .026, .011, steel, CabinTrim, Box);
        m.rod(elbow - Z * .026, swivel - Z * .021, .0085, steel, CabinTrim, Box);
        m.put(swivel - Z * .015, lateral * .023, axis * .043, Z * .022, rubber, CabinTrim, Box);
    }
}
void driverCluster(Model m, const Game& g) {
    auto p = Dashboard::at(g);
    m.p = p.centre;
    m.u = p.side;
    m.v = p.up;
    m.w = p.normal;
    auto data = wheelReadings(g);
    if (!p.round) {
        if (!g.cycling() && !g.roadSkin().sealed() && g.coach == 1) {
            m.gem({0., -.062, -.052}, {.237, .049, .084}, ink, CabinTrim);
            m.gem({0., .051, -.027}, {.265, .014, .069}, ink, CabinTrim);
        }
        m.gem(-Z * .010, {p.width + .012, p.height + .012, .018}, {.031, .043, .052});
        m.box({}, {p.width, p.height, .002}, data, SpeedCluster);
        return;
    }
    for (int side = -1; side <= 1; ++side) {
        double d = side ? p.trim : p.width;
        V face = X * (side * p.spacing) - Z * (side ? .0062 : 0.);
        auto surface = side < 0 ? TorqueGauge : side > 0 ? SlipGauge : RoadGauge;
        m.put(face, X * d, Z * .0025, -Y * d, data, surface, Tube);
    }
}
// Only the occupied cabin gets two hand instances. Their cuffs meet the
// same two-link solve in a bend, on a bank, or under braking.
void drivingHands(Model m, const Game& g, const Steering& column) {
    if (g.sensing() || !(g.traffic.fleet.aboard || g.freeDrive))
        return;
    V toEye = g.driverEye() - m.p;
    V eye{toEye.Dot(m.u), toEye.Dot(m.v), toEye.Dot(m.w)};
    for (int s : {-1, 1}) {
        auto h = column.hold(s);
        auto wrist = h.wrist(s), elbow = Steering::elbow(eye, wrist, s);
        V arm = wrist - elbow;
        V side = unit(arm.Cross(eye - wrist));
        V back = unit(side.Cross(arm));
        m.put((elbow + wrist) * .5, side * .136, arm, back * .136, {double(s), 0., 0.}, Cuff, Sleeve);
        m.put(h.palm, h.side * .24, h.along * .24, h.back * .24, {double(s), h.release, 0.}, HandWear,
              s == 1 ? RightGrip : LeftGrip);
    }
}
void stockHands(Model m, const Game& g) {
    V f = forward(g.car.yaw, g.roadPitch + g.motion.pitch), x = right(g.car.yaw);
    double roll = g.roadBank + g.motion.roll;
    m.u = x * cos(roll) + x.Cross(f) * sin(roll);
    m.w = -f;
    m.v = m.w.Cross(m.u);
    m.p = g.car.pos + Y * g.motion.heave;
    drivingHands(m, g, Steering::road(g.coach, stock(coaches[g.coach].hand).centre, g.wheelAngle));
}
// Utility and bus exteriors are sealed one-piece models. Draw the cab
// from the driver's physical position, in the same pitch, roll and yaw
// frame. A single cab exists only in first person. The rim uses the
// imported mesh, and the cluster takes real speed, torque and brake input.
void utilityCab(Model m, const Game& g) {
    MotorSkin skin = g.roadSkin();
    bool bus = skin.bus(), plant = skin.plant();
    bool truck = plant || bus;
    V f = forward(g.car.yaw, g.roadPitch + g.motion.pitch);
    V side = right(g.car.yaw);
    double roll = g.roadBank + g.motion.roll;
    m.u = side * cos(roll) + side.Cross(f) * sin(roll);
    m.v = m.u.Cross(f);
    m.w = -f;
    m.p = g.driverEye();
    size_t firstBox = m.list[Box].size(), firstCurve = m.list[Bevel].size(), firstTube = m.list[Tube].size();
    V dash{.221, .245, .26}, rubber{.109, .123, .136}, edge{.365, .393, .417};
    V trim = plant ? V{.886, .485, .089} : bus ? V{.16, .44, .508} : V{.431, .476, .497};
    const double wide = plant ? .626 : bus ? 1.233 : .928;
    const double centre = plant ? 0. : skin.size().x * .22;
    const double glassZ = bus ? 1.223 : plant ? 1.08 : 1.068;
    const double top = bus ? .639 : plant ? .58 : .398;
    const double inset = truck ? .031 : .118;
    const double sill = truck ? -.53 : -.381;
    // Split header with seal, roof and side windows. Leave clear sight
    // through the windscreen, including to the ground near the front axle.
    m.box({centre, top + .062, .082}, {2. * wide, .126, 2. * glassZ + .56}, rubber);
    m.gem({centre, top - .007, -glassZ + .116}, {2. * wide, .10, .169}, dash);
    m.box({centre, top - .057, -glassZ + .065}, {2. * wide, .012, .024}, rubber);
    m.gem({-.017, top - .071, -glassZ + .195}, {.653, .098, .071}, rubber);
    m.gem({centre, -1.32, .03}, {2. * wide, .185, 3.22}, rubber);
    m.box({centre, -.461, 1.224}, {2. * wide, 2., .141}, dash);
    for (double s : {-1., 1.}) {
        double x = centre + wide * s;
        V foot(x, sill, -glassZ), head(x - inset * s, top, -glassZ + (truck ? .092 : .317));
        m.rod(foot, head, truck ? .053 : .063, rubber, Metal, Box);
        m.rod(foot + Z * .034, head + Z * .034, .034, edge, Metal, Box);
        m.rod({x, sill, -glassZ}, {x, sill, 1.102}, .055, rubber, Metal, Box);
        m.rod({x, sill, .338}, {x - inset * s, top, .349}, .076, dash, Metal, Box);
        m.box({x, sill - .429, 0.}, {.147, .83, 2. * glassZ}, dash);
        m.box({x - .08 * s, sill - .067, 0.}, {.019, .034, 1.836}, trim);
        m.gem({x - .094 * s, sill - .199, -.164}, {.144, .082, .465}, rubber);
        if (truck) {
            auto mount = foot + Z * .152 - X * (s * .063);
            m.rod(mount, mount + Y * .447, .019, plant ? amber : edge);
            m.rod(mount + Y * .447, mount + Y * .457 - Z * .127, .019, edge);
        }
    }
    // Hood lip and wipers are below the driver's horizon.
    m.gem({centre, sill - .216, -glassZ + .249}, {wide * 2., .493, .653}, rubber);
    m.gem({centre, sill + .026, -glassZ + .046}, {wide * 2., .074, .34}, dash);
    m.box({centre, sill + .065, -glassZ + .08}, {wide * 2., .012, .019}, ink);
    if (!truck) {
        m.gem({centre, sill - .084, -glassZ - .419}, {1.86, .191, 1.018}, V(.439, .496, .53));
    }
    m.gem({centre, -.592, -.929}, {wide * 2., .392, .504}, dash);
    m.gem({centre, -.427, -.962}, {wide * 2., .102, .457}, rubber);
    m.box({centre, -.401, -.731}, {wide * 2., .019, .026}, trim);
    m.gem({0., -.337, -.964}, {.553, .271, .152}, ink);
    m.gem({0., -.279, -.887}, {.5, .164, .029}, rubber);
    m.box({0., -.279, -.861}, {.447, .124, .011}, wheelReadings(g), SpeedCluster);
    m.gem({0., -.2, -.916}, {.504, .023, .19}, rubber);
    for (int k : {-1, 1}) {
        V p(k * .384, -.337, -.817);
        m.gem(p, {.145, .092, .142}, ink);
        for (int n = 0; n < 4; ++n)
            m.box(p + V{0., n * .013 - .019, .072}, {.115, .004, .014}, edge);
        m.rod({k * .069, -.406, -.616}, {k * .235, -.359, -.575}, .012, rubber);
        m.gem({k * .238, -.363, -.575}, {.076, .035, .046}, ink);
    }
    if (bus || plant) {
        V console(.416, -.478, -.551);
        m.gem(console, {.275, .22, .32}, rubber);
        for (int i = 0; i < 5; ++i) {
            m.gem(console + V{-.1 + .05 * i, .113, .069}, {.038, .022, .059}, dash);
            m.box(console + V{-.1 + .05 * i, .126, .069}, {.022, .003, .013}, i == 3 ? amber : cyan, Light);
        }
        if (plant) {
            m.rod(console + Y * .111, console + V{.027, .285, .044}, .012, edge);
            m.gem(console + V{.028, .286, .044}, {.048, .114, .067}, ink);
        }
    }
    Shape rim = plant ? CargoVanHand : bus ? MinibusHand : ScoutHand;
    auto& part = stock(rim);
    auto column = Steering::utility(skin, g.wheelAngle);
    V hub = column.hub, axle = column.normal;
    auto q = Quaternion::axis(axle * column.turn);
    m.rod(hub - axle * .252, hub, .077, ink);
    m.put(hub, q.turn(X) * part.span.x, q.turn(Y) * part.span.y, q.turn(Z) * part.span.z, V(1.), Finish, rim);
    auto interior = [&](Shape k, size_t begin) {
        for (size_t i = begin; i < m.list[k].size(); ++i)
            if (m.list[k][i].mat == float(Metal))
                m.list[k][i].mat = float(CabinTrim);
    };
    interior(Box, firstBox);
    interior(Bevel, firstCurve);
    interior(Tube, firstTube);
    drivingHands(m, g, column);
}

// The workshop's survey conversion reuses a complete road car, leaving
// the damaged salvage model and its material bill untouched. Both camera
// and scanner sit on the roof centreline in the same suspension frame.
void surveyPod(Model rig, const Game* live, double distance) {
    // Exclude the sensor's own roof rack from its calibrated views.
    if (distance > 95. || (live && live->sensing() && live->kit.mount))
        return;
    if (live) {
        auto base = rig;
        V f = forward(0., live->roadPitch + live->motion.pitch);
        double roll = live->roadBank + live->motion.roll;
        V x = X * cos(roll) + X.Cross(f) * sin(roll);
        rig.u = base.axis(x);
        rig.v = base.axis(x.Cross(f));
        rig.w = base.axis(-f);
        rig.p += base.v * live->motion.heave;
    }
    V rubber(.033, .054, .067), alloy(.56, .615, .644), enamel(.923, .938, .93);
    for (double z : {-.254, .312}) {
        for (int s : {-1, 1})
            rig.gem({.536 * s, 1.545, z}, {.107, .184, .11}, rubber);
        rig.gem({0., 1.63, z}, {1.225, .044, .085}, alloy);
    }
    rig.gem({0., 1.682, .027}, {.779, .085, .705}, rubber);
    rig.gem({0., 1.736, .027}, {.694, .067, .622}, enamel);
    rig.rod(Y * 1.762, Y * 1.805, .153, rubber);
    rig.rod(Y * 1.805, Y * 1.832, .133, alloy);
    rig.rod(Y * 1.832, Y * 1.953, .129, black, Glass);
    rig.rod(Y * 1.953, Y * 1.967, .133, blue, Light);
    rig.rod(Y * 1.967, Y * 1.997, .132, enamel);
    if (distance < 34.) {
        double t = live ? std::remainder(live->proper, 1.) * 2. * pi * 10. : .18;
        rig.box(Y * 1.892 + forward(t) * .129, {.048, .077, .011}, glass, Light, Box, t);
        rig.box(Y * 1.892 + forward(t) * .135, {.026, .053, .004}, cyan, Light, Box, t);
    }
    if (distance > 56.)
        return;
    // Four oblique camera pods, rubber feet, and GNSS patches on the crossbar.
    for (int side : {-1, 1}) {
        rig.rod({side * .465, 1.646, .311}, {side * .465, 1.701, .311}, .073, enamel);
        rig.gem({side * .48, 1.651, -.244}, {.196, .055, .098}, amber);
        for (int end : {-1, 1}) {
            V p{side * .267, 1.704, .028 + end * .273};
            V face = unit(V{.55 * side, 0., double(end)});
            rig.box(p, {.116, .101, .165}, rubber, Metal, Bevel, azimuth(face));
            rig.rod(p + face * .064, p + face * .102, .041, ink);
            rig.rod(p + face * .102, p + face * .109, .027, glass, Glass);
        }
    }
}

// The same skin is used by a parked instance, a moving agent, the car in
// front of the camera and its inspection mesh. No model swap on transfer.
void roadVehicle(Model frame, MotorSkin skin, const Game* live, double spin, double steer, bool brake,
                 bool lamps, double distance) {
    if (skin.bicycle()) {
        frame.stockPart(StreetCycle);
        return;
    }
    if (!skin.sealed()) {
        courierEV(frame, live, spin, steer, skin.paint(), brake, lamps, skin.model, distance);
        if (skin.survey())
            surveyPod(frame, live, distance);
        return;
    }
    if (live) {
        V f = forward(0., live->roadPitch + live->motion.pitch);
        double bank = live->roadBank + live->motion.roll;
        V x = X * cos(bank) + X.Cross(f) * sin(bank);
        Model axes = frame;
        frame.u = axes.axis(x);
        frame.v = axes.axis(x.Cross(f));
        frame.w = axes.axis(-f);
        frame.p += Y * live->motion.heave;
    }
    if (skin.bus())
        frame.stockPart(LowFloorBus, skin.finish, runningMaterial(live, brake, lamps));
    else
        wreck(frame, skin.donor(), distance, runningMaterial(live, brake, lamps));
}
void parkedCar(Scene::Urban& cache, Model item, const Fixture& f) {
    cache.bays.push_back(bayMotor(item.p, azimuth(-item.w), item.v, f.variant));
}
void streetItems(Scene::Urban& cache, Lists& draft, const Town& t, const Block& plan, int i, int j, V eye,
                 int quality) {
    auto street = furnish(t, i, j, plan);
    using K = FixtureKind;
    for (int n = 0; n < street.count; ++n) {
        const auto& f = street.item[n];
        double d = length(f.pos - eye);
        const double limit = (f.kind == K::Car                         ? 196.
                              : f.kind == K::Stop || f.kind == K::Pole ? 309.
                                                                       : 137.) *
                             (.63 + .185 * quality);
        if (d > limit + 27.)
            continue;
        Model item(draft, f.pos, t.yaw + f.quarter * pi * .5);
        if (f.kind == K::Car) {
            parkedCar(cache, item, f);
        } else {
            if (f.kind == K::Cycle)
                cache.bays.push_back(cycleMotor(item.p, azimuth(-item.w)));
            else
                item.stockPart(streetStock[int(f.kind)]);
            if (f.kind == K::Stop)
                item.stockPart(StopGlass);
            if (f.kind == K::Cycle && quality > 0) {
                for (int s : {-1, 1}) {
                    V p{.16, 0., s * .432};
                    item.rod(p, p + Y * .708, .037, ink);
                }
                item.rod({.16, .708, -.432}, {.16, .708, .432}, .039, ink);
            }
        }
    }
}
void parkingBays(Model m, V size, double distance) {
    m.box({0., .032, 0.}, {size.x, .091, size.z}, V(.246, .256, .267), PavementSlab);
    if (distance > 267.)
        return;
    constexpr double pitch = 2.834;
    V mark{.712, .712, .655};
    for (int k = -2; k <= 2; ++k)
        m.box({pitch * k, .081, 0.}, {.093, .006, 5.48}, mark, Paint);
    m.box({0., .081, 2.71}, {4. * pitch, .006, .088}, mark, Paint);
    if (distance < 119.)
        for (int k = 0; k < 4; ++k)
            m.box({pitch * (k - 1.5), .14, 2.047}, {1.23, .12, .19}, V(.36, .357, .349), Concrete);
}
V yokePivot() {
    return {0., .37183, -.35141};
}
V yokePoint(V p, double steering) {
    V d = p - yokePivot();
    return yokePivot() + right(steering * .52) * d.x + Y * d.y - forward(steering * .52) * d.z;
}
V grip(int sign, double steering) {
    return yokePoint({.254 * sign, .459, -.278}, steering);
}
void waterJet(Model& m, const PumpDrive& feed, double distance) {
    m.stockPart(HydroJet);
    if (distance > 56.)
        return;
    auto& bar = stock(HydroYoke);
    m.box(yokePoint(bar.centre, feed.vane), bar.span, V(1.), Finish, HydroYoke, feed.vane * .52);
    auto& nozzle = stock(HydroBell);
    double a = -atan(.165 * feed.vane);
    for (int sign : {-1, 1}) {
        V root = PumpDrive::outlet(sign);
        m.rod(root - Z * .388 + Y * .121 - X * (sign * .144), root, .087, ink);
        m.box(root - forward(a) * nozzle.centre.z, nozzle.span, V(1.), Finish, HydroBell, a);
    }
}
void part(Model& m, const Piece& p, double distance, double spin, double steering = 0.,
          const Game::RoadMotion* d = nullptr, bool lunar = false) {
    int id = p.order.product;
    auto size = mountSize(p.size, p.order.face);
    V f = forward(p.yaw, p.pitch), u = right(p.yaw);
    V rolled = u * cos(p.bank) + u.Cross(f) * sin(p.bank);
    V side = m.axis(rolled), behind = m.axis(-f), up = m.axis(rolled.Cross(f));
    m.u = side;
    m.w = behind;
    m.v = up;
    switch (p.order.face) {
    case 1:
        m.v = -behind;
        m.w = up;
        break;
    case 2:
        m.u = up;
        m.v = -side;
        break;
    case 3:
        m.v = -up;
        m.w = -behind;
        break;
    case 4:
        m.v = behind;
        m.w = -up;
        break;
    case 5:
        m.u = -up;
        m.v = side;
        break;
    default:
        break;
    }
    V color = feeds[int(p.order.feed)].color;
    if (id == Rover) {
        const auto gear = Game::gearFor(lunar, true);
        const double root = lunar ? .812 : .5 * p.size.y;
        m.p -= m.v * root;
        m.stockPart(lunar ? Sev : Prospector);
        const Shape tyres = lunar ? SevPair : ProspectorWheel;
        const auto& rim = stock(tyres);
        for (int i = 0; i < 6; ++i) {
            V c = gear.hub(i);
            double angle = i < 2 ? steering : i < 4 ? -steering : 0.;
            if (d && d->initialized) {
                const auto& tyre = d->tyres[i];
                spin = tyre.spin;
                angle = tyre.steer;
                c.y += tyre.compression - d->heave - c.z * d->pitch - c.x * d->roll;
            }
            double side = c.x * rim.centre.x < 0. ? -1. : 1.;
            V w = -forward(angle);
            m.put(c, right(angle) * (side * rim.span.x), (Y * cos(spin) - w * sin(spin)) * rim.span.y,
                  (w * cos(spin) + Y * sin(spin)) * (side * rim.span.z), V(1.), Finish, tyres);
        }
    } else if (id == JetPod)
        waterJet(m, p.drive, distance);
    else if (id == Collector)
        m.box({}, size, V(1.), distance < 122. ? Photovoltaic : Metal, distance < 122. ? Helio : SolarPanel,
              pi);
    else if (id == DroneBay)
        m.box({}, size, V(1.), distance < 26. ? RoadCoat : Metal, distance < 26. ? PowerUnit : Generator);
    else if (id == Float)
        m.box({}, size, color, p.fixed() ? Mooring : Buoy, Canister);
    else if (id == Girder) {
        for (double sign : {-1., 1.})
            m.box(Y * (.109 * sign * p.order.scale), V(.18, .022, 1.8) * p.order.scale, color);
        m.box({}, V(.016, .196, 1.8) * p.order.scale, color);
    } else if (id == Plate)
        m.box({}, size, color);
    else if (id >= Custom)
        m.box({}, size, color, Metal,
              distance > std::min(530., 280. * length(size)) ? Box : designShape(id - Custom));
}
// The suit and its limbs share the production primitives. Articulation is
// evaluated only for an observable avatar, with no per-frame skinned mesh.
const V frontHub = Dashboard::frontHub(), backHub{0., .352, .56}, bottomBracket{0., .284, .101};
Quaternion fork(const Game& g) {
    return Dashboard::fork(g);
}
void explorer(Model& root, const Game& g, bool cycling = false) {
    const auto& s = g.swim;
    const double swim = (cycling || g.sailing()) ? 0. : smooth((s.wet - .32) / .40);
    double stroke = g.helm, gait = cycling ? 0. : g.gait * (1. - swim), step = g.bob;
    double lean = -swim * (.31 + .54 * g.gait) - gait * .09;
    const V fabric(.807, .843, .836), trim(.936, .38, .086), rubber(.06, .078, .093), shell(.956, .963, .936);
    auto body = root;
    V shoulder{0., 1.37 + .026 * gait * sin(2. * step) + .021 * swim * sin(stroke), 0.};
    body.p += root.axis(shoulder);
    body.v = root.axis(Y * cos(lean) + Z * sin(lean));
    body.w = body.u.Cross(body.v);
    auto sphere = [](Model& m, V p, V size, V col, Material mat = Metal) { m.box(p, size, col, mat, Ball); };
    bool carving = g.ski.on;
    auto& sk = g.ski;
    if (carving) {
        double power = saturate(length(sk.v) / 13.);
        gait = 0.;
        body.p = root.p + root.axis({sk.edge * .296 * power, 1.292 - .12 * power - .074 * sk.brake,
                                     -.195 - .12 * power});
        body.v = unit(root.axis({.19 * sk.edge, 1., -.31 - .25 * power}));
        body.w = unit(root.u.Cross(body.v));
        body.u = body.v.Cross(body.w);
    }
    if (g.sailing()) {
        const auto& jet = g.helmPod()->drive;
        double lean = std::clamp(.07 * jet.turn * std::abs(g.velocity), -.24, .24);
        body.p = root.p + root.axis({lean * .481, .938, .115});
        body.v = unit(root.axis({lean, 1., -.259 - .008 * g.velocity}));
        body.w = unit(root.u.Cross(body.v));
        body.u = body.v.Cross(body.w);
    }
    if (cycling) {
        // Keep the seated hip on the saddle as the torso leans forward.
        double curl = .355 + .12 * smooth(std::abs(g.velocity) / 11.);
        body.v = root.axis({0., std::cos(curl), -std::sin(curl)});
        body.w = body.u.Cross(body.v);
        body.p = root.p + root.axis({0., 1.066, .318}) + body.v * .561;
    }
    auto local = [&](V p) {
        auto v = p - body.p;
        return V(v.Dot(body.u), v.Dot(body.v), v.Dot(body.w));
    };
    // Sealed suit, flotation collar, battery and oxygen pack.
    body.gem({0., -.191, 0.}, {.481, .559, .322}, fabric);
    body.gem({0., -.201, -.157}, {.386, .315, .121}, shell);
    body.gem({0., -.424, 0.}, {.459, .096, .385}, rubber);
    body.gem({0., -.557, 0.}, {.427, .238, .319}, pewter);
    body.gem({0., -.137, .226}, {.413, .557, .236}, ink);
    body.gem({0., -.122, .31}, {.377, .472, .119}, white);
    body.gem({0., -.251, .363}, {.298, .163, .063}, rubber);
    for (int k = 0; k < 4; ++k)
        body.box({0., -.201 - .031 * k, .396}, {.233, .012, .012}, pewter);
    body.box({0., -.04, .374}, {.192, .043, .016}, cyan, Light);
    body.rod({0., .018, 0.}, {0., .092, 0.}, .223, rubber);
    body.rod({0., .084, 0.}, {0., .108, 0.}, .216, trim);
    body.rod({0., .102, 0.}, {0., .121, 0.}, .207, white);
    if (swim > .1)
        sphere(body, {0., .026, -.02}, {.566 + .1 * swim, .074 + .157 * swim, .491 + .143 * swim}, trim);
    // Shoulder-mounted radio, thermal cover, rear locator and tether.
    body.gem({-.147, .065, .265}, {.079, .159, .151}, pewter);
    body.rod({-.16, .106, .26}, {-.192, .317, .303}, .008, ink);
    body.gem({-.192, .319, .303}, {.018, .025, .016}, trim, Light);
    for (int k : {-1, 1}) {
        body.gem({k * .151, -.198, .366}, {.036, .288, .029}, pewter);
        body.gem({k * .145, -.095, .374}, {.036, .069, .021}, trim);
        body.gem({k * .273, .01, -.016}, {.164, .119, .228}, shell);
        body.rod({k * .193, -.29, .245}, {k * .207, -.375, .24}, .053, ink);
        body.rod({k * .189, -.40, .154}, {k * .233, -.34, .24}, .017, trim);
    }
    body.gem({0., -.126, .376}, {.23, .095, .021}, fabric);
    body.box({-.064, -.127, .389}, {.06, .052, .008}, trim);
    body.box({.054, -.127, .389}, {.092, .022, .008}, ink);
    Model helmet = root;
    helmet.p = body.p + body.v * .086 + root.v * .194;
    sphere(helmet, {}, {.464, .467, .431}, shell);
    helmet.gem({0., .016, .188}, {.241, .109, .049}, rubber);
    helmet.gem({0., .016, .213}, {.192, .036, .011}, pewter);
    helmet.box({0., .016, .223}, {.112, .015, .006}, cyan, Light);
    helmet.rod({0., -.144, .012}, {0., -.123, .01}, .195, pewter);
    sphere(helmet, {0., .008, -.094}, {.458, .373, .363}, ink);
    sphere(helmet, {0., .008, -.119}, {.427, .322, .347}, V(.184, .345, .39), Glass);
    for (int k : {-1, 1}) {
        double side = k, beat = step + (k == 1 ? 0. : pi);
        double cycle = stroke + (k == 1 ? 0. : pi);
        helmet.rod({side * .189, .023, 0.}, {side * .242, .023, 0.}, .097, pewter);
        helmet.rod({side * .24, .023, 0.}, {side * .25, .023, 0.}, .071, ink);
        helmet.gem({side * .188, .145, -.041}, {.058, .052, .094}, white);
        helmet.box({side * .188, .144, -.089}, {.046, .034, .008}, cyan, Light);
        body.rod({side * .203, -.354, .26}, {side * .203, .063, .26}, .064, pewter);
        body.rod({side * .203, -.159, .26}, {side * .203, -.072, .26}, .069, trim);
        body.rod({side * .22, -.243, .33}, {side * .22, .192, .32}, .011, ink);
        body.gem({side * .214, -.438, -.025}, {.086, .134, .192}, trim);
        V hip{side * .131, -.561, 0.}, neck{side * .265, -.036, 0.};
        double a = -.61 * gait * sin(beat) - .031 - .21 * swim + .16 * swim * sin(cycle);
        double b = a + .084 + gait * (.21 + .65 * std::max(0., -cos(beat))) + swim * (.46 + .26 * cos(cycle));
        V knee = hip + V(.018 * side, -cos(a), sin(a)) * .368;
        V boot = knee + V(0., -cos(b), sin(b)) * .34;
        if (!carving && swim < .01) {
            double idle = saturate(1. - gait * 1.5);
            knee += V(.027 * side, .003, -.047 + .028 * side) * idle;
            boot += V(.071 * side, .013, .052 * side) * idle;
        }
        if (carving) {
            // Bent tip, metal edge, toe binding, heel release, graphics.
            Model blade(root.list, root.p + root.u * (side * .193), g.body.yaw - side * sk.brake * .249);
            blade.p.y += .025 + std::clamp(tan(sk.bank), -.47, .47) * side * .193;
            blade.w = unit(blade.w - Y * tan(sk.pitch));
            blade.u = unit(blade.u + Y * (tan(sk.bank) - .162 * sk.edge));
            blade.v = unit(blade.w.Cross(blade.u));
            blade.u = blade.v.Cross(blade.w);
            auto& ski = stock(AlpineSki);
            blade.box(ski.centre - Y * .017, ski.span, V(1.), Finish, AlpineSki);
            boot = local(blade.p + blade.v * .161 + blade.w * .033);
            V chord = boot - hip;
            V aim = unit(chord);
            V bend = unit(-Z - aim * aim.Dot(-Z));
            knee = hip + chord * .52 + bend * sqrt(std::max(.003, .129 - chord.Dot(chord) * .25));
        }
        if (g.sailing()) {
            boot = local(root.p + root.axis({.349 * side, .047, .148}));
            knee = local(root.p + root.axis({.277 * side, .384, -.076}));
        }
        if (cycling) {
            V pedal =
                bottomBracket + Quaternion::axis(-X * g.motion.crank).turn({.166 * side, 0., -.169 * side});
            boot = local(root.p + root.axis(pedal + V{0., .116, .035}));
            auto chord = boot - hip;
            V along = unit(chord);
            auto bend = unit(-Z + along * along.z);
            knee = hip + chord * .513 + bend * std::sqrt(std::max(.002, .423 * .423 - .25 * chord.Dot(chord)));
        }
        body.rod(hip, knee, .107, fabric);
        body.rod(mix(hip, knee, .18), mix(hip, knee, .29), .112, trim);
        sphere(body, knee, {.207, .209, .214}, rubber);
        body.gem(knee - Z * .07, {.164, .171, .085}, shell);
        body.rod(knee, boot, .095, white);
        body.rod(mix(knee, boot, .09), mix(knee, boot, .18), .101, pewter);
        body.rod(mix(knee, boot, .3), mix(knee, boot, .366), .101, trim);
        body.gem(mix(hip, knee, .53) + X * (side * .091), {.078, .148, .178}, pewter);
        body.rod(mix(knee, boot, .65), boot, .101, pewter);
        body.gem(boot + V(0., -.015, -.035), {.208, .186, .322}, ink);
        body.gem(boot + V(0., -.072, -.035), {.215, .093, .34}, rubber);
        double swing = .57 * gait * sin(beat);
        V elbow = neck + V(.068 * side, -.287 * cos(swing), .281 * sin(swing));
        V hand = elbow + V(-.015 * side, -.263 * cos(swing - .41), .273 * sin(swing - .41));
        V paddle = V(.43 * side, .21 + .17 * sin(cycle), .38 * cos(cycle));
        elbow = mix(elbow, neck + unit(paddle) * .323, swim);
        hand = mix(hand, elbow + unit(V(side * .16, .24 * sin(cycle + .64), -.22 + .24 * cos(cycle))) * .312,
                   swim);
        if (carving) {
            elbow = neck + V(.143 * side, -.251, .116);
            hand = elbow + V(.036 * side, -.163, -.221);
            V pole = hand + V(.227 * side, -1.148, .364);
            body.rod(hand, pole, .014, black);
            body.rod(hand, mix(hand, pole, .211), .027, trim);
            sphere(body, mix(hand, pole, .91), {.111, .026, .111}, black);
            if (sk.powder > .028 && sk.air < .025) {
                for (int j = 0; j < 18; j++) {
                    double phase = fmod(.318 * j + 3.7 * g.proper, 1.);
                    double s = sk.powder * sin(pi * phase);
                    if (s < .022)
                        continue;
                    double z = .54 + 3.13 * phase, xx = side * (.18 + .65 * phase + .26 * s * sin(j * 1327.47));
                    double h = -z * tan(sk.pitch) + .081 + (.69 + .39 * cos(j * 132.1)) * s;
                    sphere(root, {xx, h, z}, V(.061, .041, .121) * (.13 + s), shell);
                }
            }
        }
        if (g.sailing()) {
            hand = local(root.p + root.axis(grip(side, g.helmPod()->drive.vane)));
            V chord = hand - neck;
            V aim = unit(chord), out = V(.78 * side, -.5, .53);
            elbow = neck + chord * .51 +
                    unit(out - aim * out.Dot(aim)) * sqrt(std::max(.003, .114 - chord.Dot(chord) * .25));
        }
        if (cycling) {
            V grip{.268 * side, 1.112, -.15};
            hand = local(root.p + root.axis(frontHub + fork(g).turn(grip - frontHub)));
            V chord = hand - neck, along = unit(chord), out{.74 * side, -.51, .56};
            elbow = neck + chord * .51 +
                    unit(out - along * along.Dot(out)) *
                        std::sqrt(std::max(.003, .339 * .339 - .25 * chord.Dot(chord)));
        }
        body.rod(neck, elbow, .086, fabric);
        sphere(body, neck, {.215, .239, .243}, white);
        body.rod(mix(neck, elbow, .27), mix(neck, elbow, .52), .096, trim);
        sphere(body, elbow, {.18, .18, .18}, rubber);
        body.rod(elbow, hand, .081, white);
        body.rod(mix(elbow, hand, .77), hand, .084, ink);
        sphere(body, hand, {.149, .192, .157}, pewter);
    }
}

// The source uses 42 identical shoes on each side. Draw a single shoe
// instanced 84 times around the sprockets, advancing by measured belt
// displacement. A stationary machine still uses its original single mesh.
void driveBelts(Model frame, Scene::AxleRig& rig, Scene::CarPart slot, const Game& g) {
    using C = Crawler;
    auto& info = stock(EarthMover);
    V extent = g.roadSkin().size();
    V offset = info.centre - V{.99, C::height, C::sample};
    auto scale = [&](V d) {
        return V{d.x * extent.x / info.span.x, d.y * extent.y / info.span.y, d.z * extent.z / info.span.z};
    };
    auto base = frame;
    V f = forward(0., g.roadPitch);
    V x = X * cos(g.roadBank) + X.Cross(f) * sin(g.roadBank);
    frame.u = base.axis(x);
    frame.v = base.axis(x.Cross(f));
    frame.w = base.axis(-f);
    rig.body = slot;
    rig.shoes.resize(C::links * 2);
    F across = floats(frame.u * extent.x);
    for (int s = 0; s < 2; ++s) {
        double phase = g.motion.tyres[s].spin * (C::links / (2. * pi));
        phase = (phase - floor(phase)) * C::pitch;
        double sign = s ? 1. : -1.;
        double sink = .5 * (g.motion.tyres[s].compression + g.motion.tyres[s + 2].compression);
        for (int i = 0; i < C::links; ++i) {
            auto pose = C::shoe(i * C::pitch + phase);
            double cosine = pose.cosine, sine = pose.sine;
            auto turn = [&](V v) { return scale({v.x, cosine * v.y + sine * v.z, cosine * v.z - sine * v.y}); };
            V axle = {sign * .99, C::height, pose.z};
            V centre = Y * (.5 * extent.y + sink) + scale(axle - info.centre) + turn(offset);
            rig.shoes[s * C::links + i] = {floats(frame.p - frame.list.origin + frame.axis(centre)),
                                           across,
                                           floats(frame.axis(turn(Y * info.span.y))),
                                           floats(frame.axis(turn(Z * info.span.z))),
                                           F(1.f),
                                           -1.f - float(Finish)};
        }
    }
}

void driveAxles(Model frame, Scene::AxleRig& rig, Scene::CarPart slot, const Game& g) {
    int type = slot.shape;
    auto& info = stock(Shape(type));
    // The pickup was fitted to its service bay by the same scale used in
    // wreck(). Spin in its native coordinates before applying that fit.
    V extent = type == LowFloorBus ? info.span : g.roadSkin().size();
    V centre = type == LowFloorBus ? info.centre : Y * (extent.y * .5);
    auto scale = [&](V d) {
        return V{d.x * extent.x / info.span.x, d.y * extent.y / info.span.y, d.z * extent.z / info.span.z};
    };
    auto base = frame;
    V f = forward(0., g.roadPitch);
    V x = X * cos(g.roadBank) + X.Cross(f) * sin(g.roadBank);
    frame.u = base.axis(x);
    frame.v = base.axis(x.Cross(f));
    frame.w = base.axis(-f);
    rig.body = slot;
    for (int i = 0; i < 4; ++i) {
        const auto& tyre = g.motion.tyres[i];
        V hub = rig.hub(type, i);
        V pin = scale(hub - info.centre);
        auto steer = Quaternion::axis(-Y * tyre.steer);
        auto roll = Quaternion::axis(-X * tyre.spin);
        auto turn = [&](V v) { return steer.turn(scale(roll.turn(v))); };
        V at = centre + pin + Y * tyre.compression - turn(hub - info.centre);
        rig.wheels[i] = {floats(frame.p - frame.list.origin + frame.axis(at)),
                         floats(frame.axis(turn(X * info.span.x))),
                         floats(frame.axis(turn(Y * info.span.y))),
                         floats(frame.axis(turn(Z * info.span.z))),
                         F(1.f),
                         -1.f - float(Finish)};
    }
}

void handlebars(Model bike, const Game& g) {
    const auto q = fork(g);
    Model bars = bike;
    bars.p += bike.axis(frontHub - q.turn(frontHub));
    bars.u = bike.axis(q.turn(X));
    bars.v = bike.axis(q.turn(Y));
    bars.w = bike.axis(q.turn(Z));
    // Bracket and controls turn about the actual steering axis.
    bars.rod({0., 1.03, -.324}, {0., 1.155, -.301}, .011, ink);
    bars.gem({0., 1.122, -.313}, {.073, .035, .041}, pewter);
    driverCluster(bike, g);
    const V glove{.147, .162, .186}, weave{.266, .289, .309}, trim{.947, .363, .086};
    for (int i : {-1, 1}) {
        double s = i;
        V centre{.259 * s, 1.114, -.151};
        V palm = frontHub + q.turn(centre - frontHub);
        V elbow{.357 * s, 1.273, .133};
        V wrist = mix(elbow, palm, .793);
        bike.rod(elbow, wrist, .061, white);
        bike.rod(mix(elbow, wrist, .64), mix(elbow, wrist, .77), .063, trim);
        bike.rod(mix(elbow, wrist, .79), mix(elbow, wrist, .832), .063, pewter);
        bike.rod(mix(elbow, wrist, .844), mix(elbow, wrist, .876), .062, glove);
        bike.rod(mix(elbow, wrist, .863), palm, .052, glove);
        bars.gem(centre + Y * .021, {.105, .063, .088}, glove);
        bars.gem(centre + Y * .052, {.081, .015, .061}, weave);
        bars.gem(centre + Y * .06, {.034, .003, .006}, trim);
        for (int j = -1; j <= 1; ++j) {
            bars.gem(centre + V{.023 * j, .055, -.027}, {.018, .013, .021}, glove);
            bars.rod(centre + V{.023 * j, .062, -.033}, centre + V{.023 * j, .062, -.025}, .0016, pewter);
        }
        bars.rod(centre - X * (s * .056) + Y * .013, centre - X * (s * .058) - Y * .029 - Z * .016, .018,
                 glove);
        double lever = g.brakeLights() ? .031 : .069;
        bars.rod({s * .178, 1.092, -.207}, centre - X * (s * .038) - Y * .01 - Z * lever, .0055, ink);
        for (int n = 0; n < 4; ++n) {
            V knuckle = centre + V{(.034 - .022 * n) * s, .029, -.035};
            V finger = knuckle - V{0., .034, n == 3 ? lever - .027 : .009};
            bars.rod(knuckle, finger, .011, weave);
            bars.rod(finger, finger - Y * .025 + Z * .012, .0105, glove);
        }
    }
}
void rideCycle(Model bike, Scene::CycleRig& rig, const Game& g, bool exterior) {
    using R = Scene::CycleRig;
    V f = forward(0., g.roadPitch + g.motion.pitch * .42);
    double bank = g.roadBank + g.motion.roll;
    const auto axes = bike;
    V x = X * std::cos(bank) + X.Cross(f) * std::sin(bank);
    bike.u = bike.axis(x);
    bike.w = axes.u * (-f.x) + axes.v * (-f.y) + axes.w * (-f.z);
    bike.v = bike.w.Cross(bike.u);
    bike.p += Y * g.motion.heave;
    auto section = [&](int k, V anchor, Quaternion q) {
        Model part = bike;
        part.p += bike.axis(anchor - q.turn(anchor));
        part.u = bike.axis(q.turn(X));
        part.v = bike.axis(q.turn(Y));
        part.w = bike.axis(q.turn(Z));
        part.stockPart(StreetCycle);
        auto& batch = part.list[StreetCycle];
        rig.part[k] = batch.back();
        batch.pop_back();
    };
    rig.active = true;
    section(R::Fixed, {}, {});
    section(R::Bars, frontHub, fork(g));
    section(R::Front, frontHub, fork(g) * Quaternion::axis(-X * g.motion.tyres[0].spin));
    section(R::Rear, backHub, Quaternion::axis(-X * g.motion.tyres[2].spin));
    section(R::Crank, bottomBracket, Quaternion::axis(-X * g.motion.crank));
    // Tail lamp and the slim rear hub battery belong only to the e-bike.
    bike.gem({0., .692, .579}, {.11, .11, .337}, ink);
    bike.gem({0., .699, .792}, {.116, .043, .018}, g.brakeLights() ? red : V(.43, .026, .015), Light);
    if (exterior)
        explorer(bike, g, true);
    else if (!g.sensing())
        handlebars(bike, g);
}
void droneView(Model& d, double t, const Quad& q, bool live = false) {
    const auto& a = q.spec();
    d.stockPart(q.type == Quad::Micro ? Crazyflie : q.type == Quad::Survey ? SurveyorFrame : X2Frame);
    if (q.type == Quad::Survey) {
        auto& info = stock(SurveyorCamera);
        const Quaternion tilt = Quaternion::axis(X * (q.fpv ? q.cameraPitch() : -.18));
        d.put(V(0., -.096, -.15) + tilt.turn(info.centre), X * info.span.x, tilt.turn(Y) * info.span.y,
              tilt.turn(Z) * info.span.z, V(1.), Finish, SurveyorCamera);
    }
    // At rest use the solid blades. At speed the shutter shader uses
    // these same axes and phases, and renders four discs in one call.
    for (int i = 0; i < 4; ++i) {
        if (live && q.speed[i] >= 70.)
            continue;
        const double turn = (i >= 2 ? 1. : -1.) * ((i & 1) ? 1. : -1.);
        const double angle = live ? -q.theta[i] : t * turn * 86.;
        if (q.type == Quad::X2)
            d.box(a.hub(i), {a.radius * 2., .009, .029}, V(1.), RoadCoat, SurveyRotor, angle);
        else {
            Shape mesh = q.type == Quad::Micro ? MicroBlade : SurveyorBlade;
            Model blade = d;
            blade.p += d.axis(a.hub(i));
            blade.u = d.axis(right(angle));
            blade.w = d.axis(-forward(angle));
            blade.stockPart(mesh);
        }
    }
}
void walker(Model& m, const Patrol::Unit& bot, double distance) {
    if (distance > 48.) {
        m.stockPart(G1Distant);
        return;
    }
    const auto pose = servicePose(bot.stride, bot.pace / bot.limit);
    Model core = m;
    core.p += m.axis(pose.centre);
    core.stockPart(G1Body);
    auto hinge = [&](const PatrolJoint& joint, Shape kind) {
        Model group = m;
        group.p += m.axis(joint.pivot);
        group.v = m.axis(joint.turn(Y));
        group.w = m.axis(joint.turn(Z));
        group.stockPart(kind);
    };
    for (int side = 0; side < 2; ++side) {
        const auto& leg = pose.sides[side];
        int first = side ? G1RightThigh : G1LeftThigh;
        hinge(leg.thigh, Shape(first));
        hinge(leg.shin, Shape(first + 1));
        hinge(leg.foot, Shape(first + 2));
        hinge(leg.arm, Shape(first + 3));
        hinge(leg.hand, Shape(first + 4));
    }
}
void porter(Model& bot, bool live) {
    bot.stockPart(TidyBase);
    bot.box({0., .478, 0.}, {.494, .271, .303}, V(1.), Finish, InsulatedCrate);
    bot.box({0., .337, 0.}, {.452, .017, .382}, ink);
    bot.box({0., .269, -.234}, {.242, .019, .011}, live ? mint : pewter, live ? Light : Metal);
    bot.box({0., .205, -.231}, {.327, .062, .01}, black);
    for (int side : {-1, 1}) {
        bot.box({.102 * side, .203, -.238}, {.042, .034, .016}, glass, Panel);
        for (int wheel : {-1, 1})
            bot.tire({side * .167, .045, wheel * .153}, .045, .061, black);
    }
}
// The NASA bodies share the game's drive choices and landing assembly.
// The actual number, positions and sizes of the bells are hull-specific.
void surveyor(Model carrier, const Game& g) {
    V r;
    if (!g.surveyPosition(r))
        return;
    const auto& drop = g.drop;
    const bool lunar = drop.primary == moonGravity;
    const double t = std::max(0., drop.age);
    const double deploy = smooth((t - (drop.orbital ? 1.85 : .91)) / (drop.orbital ? 3.7 : 1.92));
    Model bus = carrier;
    bus.p += carrier.axis(r);
    auto orient = [&](V a) {
        if (drop.orbital)
            return carrier.axis(g.vessel().local(drop.frame.turn(a)));
        return carrier.axis(a);
    };
    bus.u = orient(X);
    bus.v = orient(Y);
    bus.w = orient(Z);
    bus.stockPart(lunar ? LunarImager : MapperBus);
    auto panel = [&](Shape shape, V hinge, V axis) {
        const auto& a = stock(shape);
        auto q = Quaternion::axis(axis * ((1. - deploy) * pi * .5));
        bus.put(hinge + q.turn(a.centre - hinge), q.turn(X) * a.span.x, q.turn(Y) * a.span.y,
                q.turn(Z) * a.span.z, V(1.), Finish, shape);
    };
    if (lunar)
        panel(LunarWing, {.31255, -.2893, .054}, Z);
    else {
        panel(MapperL, {-.434, 0., 0.}, Y);
        panel(MapperR, {.434, 0., 0.}, -Y);
    }
    if (!drop.orbital && drop.age > .29) {
        // A short powered kick clears the bus from the surface launch rail.
        double root = lunar ? .428 : .287;
        bus.rod(-Y * root, -Y * (root + .102), .145, ink);
        bus.put(-Y * (root + .181), X * .143, Z * .143, -Y * .184, V(1.), Finish, OrbiterEngine);
        const double jet = smooth((t - .29) * 5.) * (.73 + .14 * cos(t * 61.));
        bus.rod(-Y * (root + .264), -Y * (root + .27 + jet), .044, V(.494, .762, 1.), Light);
    }
}
void crewShip(Model& m, const Loadout& kit, bool far, double power, int focus, double gear, double hatch) {
    const int cabin = kit.pick[0], fuel = kit.pick[2];
    Shape hull = cabin == 3 ? Orbiter : cabin == 4 ? GeminiPod : ServicePod;
    m.stockPart(hull);
    if (kit.orbiter()) {
        for (int sign : {-1, 1}) {
            const Shape shape = sign == 1 ? HatchR : HatchL;
            const auto& a = stock(shape);
            V hinge(sign * .8567, -.7455, 0.);
            Quaternion q = Quaternion::axis(Z * (-sign * 2.481 * smooth(hatch)));
            m.put(hinge + q.turn(a.centre - hinge), q.turn(X) * a.span.x, q.turn(Y) * a.span.y, Z * a.span.z,
                  V(1.), Finish, shape);
        }
    }
    for (int i = 0; i < kit.mainCount(); ++i) {
        const V root = kit.mount(i), rim = kit.exhaustPoint(i);
        double r = kit.engineRadius();
        m.box((root + rim) * .5, {r * 2., r * 2., kit.engineLength()}, V(1.),
              power > .013 ? StopLights : Finish, cabin == 5 ? ServiceBell : OrbiterEngine);
        if (!far) {
            m.rod(root - Z * .21, root + Z * .045, r * .546, ink);
            m.rod(root + Z * .029, root + Z * .068, r * .565,
                  kit.pick[1] == 1   ? blue
                  : kit.pick[1] == 2 ? brass
                                     : pewter);
            V hub = root + Z * .097;
            m.rod(hub, hub + Z * .012, r * .385,
                  power > .013 ? cyan
                  : focus == 1 ? brass
                               : black,
                  power > .013 ? Light : Metal);
        }
    }
    if (far)
        return;
    if (gear > .001) {
        double ground = -.5 * kit.body().span.y;
        V pivot(0., ground + .836 - .4175 * gear, kit.gearShift());
        m.box(pivot, {2.669, .8351 * gear, 3.9583}, V(1.), HullCoat, LandingGear);
        if (!kit.orbiter())
            for (int sign : {-1, 1}) {
                V pivot1(sign * .942, ground + .623, kit.gearShift());
                m.rod(pivot1 - Z * 1.41, pivot1 + Z * 1.46, .108, ink);
                for (int end : {-1, 1}) {
                    V a = pivot1 + Z * (end * 1.39);
                    m.rod(a, a + V(-sign * .469, 1.15, 0.), .119, pewter);
                }
            }
    }
    for (int sign : {-1, 1}) {
        if (kit.orbiter()) {
            m.box({sign * 3.73, -1.83, 2.74}, {.065, .056, .269}, sign < 0 ? red : mint, Light);
            if (fuel == 2) {
                V a(sign * 1.432, -1.146, -.68), b = a + Z * 2.91;
                m.rod(a, b, .319, white);
                for (auto p : {a, b}) {
                    m.box(p, V(.64), ink, Metal, Ball);
                    m.rod(p, p - X * (sign * .613), .088, ink);
                }
            }
        } else {
            V base(sign * (cabin == 4 ? 1.662 : 1.615), .214, .917);
            double size = fuel == 2 ? 1.416 : fuel == 1 ? .485 : .916;
            V a = base - Z * size, b = base + Z * size;
            m.rod(a, b, .184, pewter);
            for (auto p : {a, b}) {
                m.box(p, V(.371), ink, Metal, Ball);
                m.rod(p, p - X * (sign * .467), .068, brass);
            }
            m.box(a - Z * .192, {.117, .072, .029}, sign < 0 ? red : mint, Light);
        }
    }
}

void cradle(Model& m, const Game::Rack& rack) {
    if (!rack.loaded || (!rack.inside && !rack.dorsal))
        return;
    V base = rack.deck;
    const double w = rack.inside ? .611 : 1.89;
    m.box(base - Y * .033, {w * 2., .066, 4.622}, ink, Metal);
    for (int sign : {-1, 1}) {
        m.box(base + X * (sign * (w - .034)) - Y * .032, {.056, .061, 4.63}, pewter, Metal);
        for (int k = -1; k <= 1; k++) {
            V foot = base + Z * (k * 1.76) + X * (sign * (rack.inside ? .265 : .574));
            m.rod(foot - Y * (rack.inside ? .319 : .829), foot - Y * .062, rack.inside ? .056 : .087, pewter);
            if (rack.dorsal)
                m.rod(foot - Y * .546, foot + X * (sign * 1.17) - Y * .066, .063, pewter);
        }
    }
}
void shipShell(Model m, const Loadout& kit, bool far, double power, int focus = -1, double gear = 0.,
               double hatch = 0.) {
    if (kit.imported()) {
        crewShip(m, kit, far, power, focus, gear, hatch);
        return;
    }
    int type = kit.pick[0], motor = kit.pick[1], fuel = kit.pick[2];
    const Shape nearHull[] = {Tender, Kestrel, Foundry}, farHull[] = {TenderFar, KestrelFar, FoundryFar};
    const double clearance[] = {.473, .399, .3275};
    double gap = clearance[type];
    auto dimensions = kit.body().span;
    m.box(Y * (gap * .5), dimensions - Y * gap, V(1.), HullCoat, far ? farHull[type] : nearHull[type]);
    if (gear > .001 && !far) {
        V pivot(0., .836 - .5 * dimensions.y - .4175 * gear, kit.gearShift());
        m.box(pivot, {2.669, .8351 * gear, 3.9583}, V(1.), HullCoat, LandingGear);
    }
    if (far)
        return;
    for (int s : {-1, 1}) {
        V port = kit.mainPort(s);
        if (motor == 1)
            m.box(port + Z * .464, {1.442, 1.442, .928}, V(1.), HullCoat, LongArc);
        if (motor == 2)
            m.box(port + Z * .338, {1.316, 1.1756, .676}, V(1.), HullCoat, Flare);
        if (power > .013 || focus == 1) {
            V fire = port + Z * (motor ? .315 : .01);
            m.rod(fire, fire + Z * .009, .241, power > .013 ? cyan : brass, Light);
        }
        // Seal, feed manifold and optional extra drop tanks.
        V pod = port - Z * (type == 2 ? 3.44 : type ? 2.86 : 2.41) + V(s * .233, .486, 0);
        if (fuel == 2) {
            V a = pod + V(.048 * s, .204, -1.351), b = a + Z * 2.673;
            m.rod(a, b, .361, white);
            for (auto end : {a, b}) {
                m.box(end, V(.717, .717, .642), pewter, Metal, Ball);
                m.rod(end - Z * .079, end + Z * .081, .38, ink);
            }
            for (double t : {.19, .35, .91}) {
                auto p = mix(a, b, t);
                m.rod(p, p + Z * .12, .372, t == .35 ? pewter : amber);
            }
            for (double t : {.161, .83}) {
                V p = mix(a, b, t);
                m.rod(p, p + V(-.226 * s, -.489, 0.), .091, ink);
            }
            m.rod(a + Y * .361, b + Y * .361, .027, brass);
        } else {
            V at = pod + Y * .068;
            m.gem(at, {.358, .102, fuel ? 1.12 : 1.89}, fuel ? amber : ink);
            for (int j = 0; j < (fuel ? 4 : 8); ++j) {
                auto l = at + V(0., .054, .19 * j - (fuel ? .282 : .654));
                m.box(l, {.258, .034, .128}, fuel ? ink : pewter);
            }
        }
        if (!type) {
            m.box({s * .762, .086, -2.618}, {.249, .062, .102}, cyan, Light);
            m.box({s * 3.173, -.342, 1.33}, {.065, .073, .245}, s < 0 ? red : mint, Light);
        } else if (type == 1)
            m.box({s * 3.795, -.141, 2.561}, {.061, .086, .323}, s < 0 ? red : mint, Light);
        else
            m.box({s * 2.801, .244, 2.518}, {.262, .082, .115}, s < 0 ? red : mint, Light);
    }
}
void aeroshell(Model& m, const Lander& l, double y) {
    if (l.skirt <= .0001)
        return;
    // Reuse one fluted, rolled-edge fabric panel in 32 sectors. Radial
    // stays follow the inflated shape and keep the four engine ports clear.
    const double f = l.skirt;
    const double radius = 2.03 + (Lander::skirtRadius - 2.03) * f;
    const double depth = .21 + 1.77 * f;
    const V base = Y * (y - .135 - .21 * f);
    const double hot = smooth((l.radar.q * length(l.radar.speed) - .58e6) / 5.3e6);
    const V graph(.195, .21, .236), tile(.779, .705, .59);
    for (int k = 0; k < 32; k++) {
        double a = k * pi / 16.;
        V r = right(a), b = -forward(a), edge = base + r * (radius * .989) + Y * (depth * .924);
        V skin = k % 8 == 0 ? V(.87, .32, .062) : k % 8 == 1 ? graph : tile * (k % 2 ? .894 : 1.);
        m.put(base, r * radius, Y * depth, b * radius, skin, Paint, BrakePanel);
        if (!(k & 1)) {
            m.rod(base + r * (radius * .255) + Y * .14, edge, .037, graph, Metal, Box);
            m.rod(base + r * (radius * .244), r * 1.11 + Y * (y + .14), .069, pewter);
        }
        V next = base + right(a - pi / 16.) * (radius * .989) + Y * (depth * .924);
        m.rod(edge, next, .071, mix(ink, V(1.1, .41, .074), hot), hot > .17 ? Light : Paint, Box);
    }
}
void jets(Model& hull, const Game& g, double power) {
    double y = -g.flight.kit.body().span.y * .5;
    if (g.onMars())
        aeroshell(hull, g.luna, y);
    for (int i : {-1, 1})
        for (int j : {-1, 1}) {
            V bell(1.45 * i, y + .29, j * 1.36);
            hull.rod(bell + Y * .57, bell + Y * .29, .188, ink);
            hull.rod(bell + Y * .31, bell + Y * .054, .223, pewter);
            hull.rod(bell + Y * .12, bell, .264, brass);
            hull.rod(bell, bell - Y * .027, .201, power > .012 ? cyan : ink, power > .012 ? Light : Metal);
            if (power > .012) {
                double burn = (.06 + .57 * power) * (.92 + .08 * sin(g.earth * 109. + j * 3. + i));
                hull.box(bell - Y * (burn * .28 + .03), {.235, burn, .235}, V(.62, .924, 1.), Light, Ball);
            }
        }
}
void launchStack(Model m, const Loadout& kit, int level, double since, int focus = -1,
                 const Ascent* flight = nullptr) {
    auto collar = [](Model& h, double z, double width, double radius, V col) {
        h.rod(Z * z, Z * (z + width), radius, col);
    };
    // S-IC/S-II surface coordinates in the asset pack use one radius in
    // the transverse plane and one unit of length along the aft axis.
    auto tank = [](Model& h, Shape shape, double z, double radius, double length) {
        const auto& skin = stock(shape);
        V scale(radius, radius, length);
        h.box(Z * z + skin.centre * scale, skin.span * scale, V(1.), Finish, shape);
    };
    auto engines = [&](Model& h, int which) {
        const auto& chamber = stock(Chamber);
        double scale = kit.bellSize(which);
        const bool live = flight && level == which && flight->power() > .001;
        for (int i = 0; i < kit.stack(which).bells; ++i) {
            V pivot = kit.stagePort(which, i), z = live ? flight->nozzleAxis(i) : Z;
            V x = unit(Y.Cross(z)), y = z.Cross(x);
            h.put(pivot + z * (scale * chamber.centre.z), x * (scale * chamber.span.x),
                  y * (scale * chamber.span.y), z * (scale * chamber.span.z), V(1.), live ? StopLights : Finish,
                  Chamber);
            // Retain a dark throat instead of a solid orange disc when off.
            h.rod(pivot + z * (scale * .735), pivot + z * (scale * .747), scale * .168, live ? amber : black,
                  live ? Light : Metal);
        }
    };
    double u = kit.upperEnd(), b = kit.firstEnd();
    double ur = 1.95 * kit.stack(1).width, br = 2.04 * kit.stack(0).width;
    if (focus != 3) {
        collar(m, 1.68, 1.82, 1.33, ink);
        collar(m, 3.294, .183, 1.396, brass);
        tank(m, SecondTank, 3.45, ur, u - 3.45);
        collar(m, u - .16, .46, ur - .064, ink);
        collar(m, u - .36, .128, ur + .014, kit.pick[4] == 1 ? blue : kit.pick[4] == 2 ? brass : pewter);
        engines(m, 1);
    }
    if (focus == 4 || (level && since > 7.5))
        return;
    Model lower = m;
    if (level) {
        double t = since;
        lower.p += m.axis({-.75 * t, -.4 * t * t, 3.1 * t + 4.8 * t * t});
        lower.u = m.axis(right(.036 * t));
        lower.w = m.axis(-forward(.036 * t));
    }
    tank(lower, FirstTank, u + .012, br, b - u);
    collar(lower, u + .01, .105, br + .066, pewter);
    collar(lower, u + .21, .122, br + .038, kit.pick[3] == 1 ? blue : kit.pick[3] == 2 ? red : amber);
    collar(lower, u + 3.36, .096, br + .035, ink);
    collar(lower, b - .11, 1.624, br - .118, ink);
    collar(lower, b + .866, .139, br - .067, pewter);
    // The socket frame and feed lines remain on the spent stage.
    for (int i = 0; i < 4; ++i) {
        double a = pi * .5 * i + .638;
        V r(cos(a), sin(a), 0.);
        lower.rod(r * (br * .34) + Z * (u + .65), r * (br * .92) + Z * (u + .398), .061, pewter);
        lower.rod(r * (br * .17) + Z * (b + 1.527), r * (br * .836) + Z * (b + 1.527), .102, brass);
    }
    engines(lower, 0);
}
void craft(Model& m, int stage) {
    m.box({0., .458061, -.08913}, {2.669, .83512, 3.95826}, V(1.), HullCoat, LandingGear);
    if (stage == 3)
        m.box({0., 1.52009, -.131}, {6.51067, 1.90818, 6.194}, V(1.), HullCoat, Keel);
    else
        m.box({0., 1.722, -.093}, {6.42, 2.418, 6.354}, V(1.), HullCoat, Pressure);
}
} // namespace
void Scene::build(int id) {
    system = id;
    avenue.clear();
    staticObjects.clear();
    chunks.clear();
    bounds.clear();
    Lists all;
    Model m(all);
    Random rng{0x2134859u};
    if (!system) {
        m.box({59.5, -2.1, -10}, {133, 4.2, 201}, V(.532, .523, .497), PavementSlab);
        boulevard(m);
        for (int j = 0; j < 12; j++) {
            auto lot = harbourLot(j);
            Model t(all, lot.centre);
            rng.next(); // Keep the original paint and balcony sequence.
            double height = lot.size.y;
            if (j == 8)
                t.box({0, height * .5, 0}, lot.size, V(.89, .93, .96), Metal, Mill);
            else if (j == 5)
                t.box({0, height * .5, 0}, lot.size, V(.87, .91, .98), Metal, HighRise);
            else
                tower(t, lot, rng);
        }
        for (int j = 0; j < 4; j++) {
            for (int i = -12; i < 11; i++) {
                auto lot = backLot(i, j);
                if (!lot.size.x)
                    continue;
                Model t(all, lot.centre);
                Random infill{0x17295adc};
                tower(t, lot, i == 0 || i == 1 ? infill : rng);
            }
        }
        for (int i = 0; i < 44; ++i) {
            for (int side : {-1, 1}) {
                auto lot = bankLot(i, side);
                if (!lot.size.x)
                    continue;
                Model t(all, lot.centre);
                tower(t, lot, rng);
            }
        }
        for (int side : {-1, 1})
            m.box({side * 295., -8, 50}, {240, 13, 375}, pewter, Concrete);
        m.box({0, -8, -211}, {820, 13, 157}, pewter, Concrete);
        promenade(all, avenue);
        for (int i = 0; i < 22; i++) {
            double z = i * 8.6 - 101;
            // Real leaf clusters close to the player, directional cutouts in
            // the distance, shared with the wilderness canopy atlas.
            for (double x : {7.1, 21.7}) {
                if (x > 15. && (z < -91. || z > 71.))
                    continue;
                double angle = rng.next() * 2. * pi;
                double base = x < 15. ? .441 : .045;
                avenue.push_back({floats({x, base, z}), float(rng.range(5.38, 7.45)), float(cos(angle)),
                                  float(sin(angle)), float(rng.range(.12, .918)), 1.f});
                m.box({x, base + .016, z}, {1.364, .041, 3.08}, ink, Panel);
                for (int k : {-1, 1}) {
                    double v = angle + 2.31 * k;
                    avenue.push_back({floats({x, base + .013, z + k * .99}), float(rng.range(.606, .947)),
                                      float(cos(v)), float(sin(v)), float(rng.next()), 2.f});
                }
            }
            if (i % 2 == 0) {
                Model l(all, {8., 0, z + 3.9});
                lamp(l);
            }
            m.gem({7.12, .221, z}, {1.68, .45, 3.44}, white, Concrete);
        }
        Model r(all, {-6.8, 0, -110});
        rail(r, 31);
        Model south(all, {-6.8, 0, 18.});
        rail(south, 3);
        Model jettyExit(all, {-6.8, 0., 34.});
        rail(jettyExit, 14);
        // A separate passenger gangway, clear of the swimming slipway.
        auto plank = [](double x, double dz) {
            return V(x, ShuttleBoat::pierHeight(x), ShuttleBoat::dockZ + dz);
        };
        for (int n = 0; n < 2; ++n) {
            auto a = plank(n ? -28.32 : -22.7368, 0.);
            auto b = plank(n ? -22.7368 : -7., 0.);
            V up = unit(Z.Cross(b - a));
            m.put((a + b) * .5 - up * .157, b - a, up * .314, Z * 3.85, V(.543, .612, .593), Concrete, Box);
            for (int s : {-1, 1}) {
                m.put((a + b) * .5 + Z * (s * 1.788) + up * .013, b - a, up * .025, Z * .087, amber, Paint,
                      Box);
                for (double h : {.542, .996})
                    m.rod(a + Z * (1.854 * s) + Y * h, b + Z * (1.854 * s) + Y * h, .036,
                          h > .7 ? white : pewter);
            }
        }
        for (int k = 0; k <= 11; ++k) {
            double x = -7. - 21.23 * k / 11.;
            for (int s : {-1, 1}) {
                V anchor = plank(x, s * 1.854);
                m.rod(anchor - Y * .181, anchor + Y * .996, .044, ink);
                if (!(k % 2)) {
                    m.rod(anchor + Y * .793, anchor + Y * .964, .061, k != 10 ? cyan : amber, Light);
                    if (k > 0)
                        m.rod(anchor - Y * 3.3, anchor - Y * .164, .177, pewter);
                }
            }
            m.box(plank(x, 0.) + Y * .006, {.069, .014, 3.41}, ink, Panel);
        }
        for (int s : {-1, 1}) {
            V f = plank(-28.23, 1.51 * s);
            m.rod(f - Y * 1.16, f + Y * .231, .191, ink);
            m.rod(f + Y * .126, f + Y * .191, .198, amber, Light);
        }
        for (int i = 0; i < 9; ++i)
            m.box(plank(-27.994, (i - 4) * .296) + Y * .015, {.311, .031, .151}, amber, Paint);
        for (int s : {-1, 1}) {
            V p = plank(-7.52, 1.721 * s);
            m.rod(p, p + Y * 2.43, .096, pewter);
            m.gem(p + Y * 2.47, {.355, .491, .62}, ink);
            m.box(p + Y * 2.49, {.365, .248, .66}, mint, Light);
        }
        // A shallow concrete slipway cut into a four-metre rail opening.
        V along(1., .315, 0.), up = unit(V(-.315, 1., 0.));
        V edge(-7., 0., 16.);
        m.put(edge - along * 7.5 - up * .151, along * 15., up * .302, Z * 4., V(.41, .456, .468), Concrete,
              Box);
        for (int side : {-1, 1}) {
            double cross = side * 1.927;
            for (int j = 0; j < 9; ++j) {
                auto p = edge - along * (j * .91) + Z * cross;
                m.rod(p - Y * .087, p + Y * .93, .038, pewter);
                if (j % 2 == 0)
                    m.rod(p + Y * .76, p + Y * .87, .041, cyan, Light);
            }
            m.rod(edge + Z * cross + Y * .93, edge + Z * cross + Y * .93 - along * 7.4, .047, white);
            m.put(edge - along * 7.51 + up * .012 + Z * (side * 1.76), along * 15., up * .022, Z * .122, amber,
                  Paint, Box);
        }
        for (int j = 0; j < 42; ++j)
            m.put(edge - along * (.21 + .35 * j) + up * .008, along * .094, up * .024, Z * 3.01,
                  V(.19, .224, .248), Metal, Box);
        for (double z = -110; z < 90; z += 5.) {
            if (z < 13. || z > 18.)
                m.box({-5.97, .018, z}, {.087, .026, 4.88}, white, Paint);
            m.box({5.59, .018, z}, {.08, .026, 4.93}, white, Paint);
            if (z < 13. || z > 18.)
                for (int j = 0; j < 8; j++)
                    m.box({-6.23, .023, z + .5 * j - 2}, {.37, .035, .14}, amber, Paint, Box, .54);
            m.box({3.9, .02, z}, {.15, .02, 3.6}, amber, Paint);
        }
        for (int s : {-1, 1}) {
            double end = s < 0 ? -110. : 90.;
            for (int j = 0; j < 44; ++j) {
                double z = end + s * (j + .5) * 6.;
                // The new quayside replaces the old straight viaduct here.
                if (s < 0 && j >= 2 && j < 6)
                    continue;
                const double run = s < 0 && j == 1 ? 5. : 6.;
                z -= s * (6. - run) * .5;
                if (j < 6) {
                    m.box({14, -.24, z}, {12.9, .48, run}, pewter, Concrete);
                    m.box({14, .016, z}, {10.66, .032, run}, V(.153, .162, .174), Asphalt);
                    m.box({14, .039, z}, {.14, .016, 3.1}, amber, Paint);
                }
                for (double a : {-1., 1.}) {
                    V p(14 + a * 5.56, 0, z);
                    if (j < 6) {
                        m.box(p + Y * .34, {.11, .68, .11}, ink);
                        m.box(p + Y * .66, {.16, .24, run}, pewter);
                    } else if (j % 3 == 0) {
                        m.box(p + Y * .41, {.099, .86, .105}, white);
                        m.box(p + Y * .76, {.10, .14, .116}, amber, Light);
                    }
                }
            }
        }
        // A cable stayed automated rail link across the harbour.
        for (int s : {-1, 1})
            m.box({-97, 9.05, -81. + s * 2.9}, {205, .91, .24}, ink);
        m.box({-97, 8, -81}, {205, 1.36, 6}, pewter, Concrete);
        m.box({-97, 8.72, -77.91}, {205, .15, .14}, V(.48, .417, .28), Metal);
        // Two rails on slab track, with open inspection strips outside the
        // running envelope. Height includes the flange below the tread.
        m.box({-97, 8.735, -81.}, {205, .112, 2.68}, ink, Concrete);
        for (int s : {-1, 1}) {
            m.box({-97, 8.816, -81. + s * .751}, {205., .16, .071}, pewter);
            m.box({-97, 8.79, -81. + s * 2.04}, {205., .015, .053}, amber);
            m.box({-97, 9.68, -81. + s * 2.9}, {205., .064, .084}, pewter);
        }
        m.box({-97, 13.69, -81.}, {205., .023, .024}, black);
        for (int p = 0; p <= 10; p++) {
            double x = -197. + p * 20.;
            m.box({x, 11.88, -83.83}, {.129, 6.52, .14}, pewter);
            m.box({x, 14.33, -82.03}, {.099, .107, 3.61}, ink);
            m.rod({x, 13.69, -81.}, {x, 14.33, -81.}, .024, pewter);
            m.rod({x, 14.33, -82.36}, {x, 13.21, -83.83}, .044, ink);
            for (int s : {-1, 1})
                m.box({x, 9.42, -81. + s * 2.9}, {.057, .65, .057}, pewter);
        }
        for (double x : {-198., 4.}) {
            // Bearings carry the deck onto the shore abutments. Leave
            // the maintenance corridor below the terminal clear.
            m.box({x, 2.827, -81.}, {1.788, 7.301, 2.706}, V(.455, .442, .417), Concrete);
            m.box({x, 6.671, -81.}, {2.678, .696, 5.893}, pewter, Concrete);
            for (int side : {-1, 1}) {
                m.box({x, 7.123, -81. + side * 1.734}, {1.694, .402, 1.024}, ink);
                m.box({x, 6.401, -81. + side * 2.063}, {1.375, .113, 1.004}, V(.92, .842, .677), StreetLED);
            }
            m.box({x, 9.266, -81.}, {.67, 1.12, 2.44}, ink);
            for (int s : {-1, 1})
                m.box({x, 9.87, -81. + s * .86}, {.184, .07, .35}, red, Light);
        }
        for (int i = 0; i < 2; i++) {
            double x = -53 - 89 * i;
            m.box({x, -4.294, -81.}, {2.74, 9.366, 10.7}, V(.367, .376, .369), Concrete);
            m.box({x, .181, -81.}, {2.874, .416, 10.91}, pewter, Concrete);
            for (int side : {-1, 1})
                m.box({x, .414, -81. + side * 4.812}, {1.209, .067, .371}, V(.829, .758, .635), StreetLED);
            for (int s : {-1, 1}) {
                V top(x, 54, -81. + s * 1.87);
                m.rod({x, -5, -81. + s * 3.64}, top, 1.02, white, Concrete, Box);
                for (int j = 1; j <= 9; j++)
                    for (int k : {-1, 1})
                        m.rod(top - Y * (j * .85), {x + k * j * 4.38, 8.35, -81. + s * 2.36}, .048, white,
                              Metal, Box);
            }
            m.box({x, 54, -81}, {2.3, 1., 5.87}, amber);
            m.box({x, 54.7, -81}, {.55, .47, .56}, red, Light);
        }
        Model work(all, fabricator);
        station(work);
        bays(m);
        work.box({-.79, .96, .65}, {.83, .59, .6}, V(1.), Metal, Computer);
        work.box({-.84, .42, 1.57}, {.59, .84, .46}, V(.95), Metal, Seat, pi);
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 8; j++) {
                V p(1.65 + .99 * i, .038, -8. - j);
                m.box(p, {.31, .026, .045}, white, Paint);
                m.box(p, {.045, .026, .31}, white, Paint);
            }
        m.gem({2.64, .21, -11}, {.82, .42, .82}, amber);
        Model base(all, pads[0]);
        pad(base);
        m.gem({5.27, 1.4, -32}, {2.3, 2.8, 6}, pewter, Panel);
        m.box({5.27, 2.87, -32}, {2.47, .29, 6.34}, white);
        m.box({5.27, 2.48, -28.93}, {2.18, .124, .19}, amber, Light);
        for (int i = 0; i < 2; i++) {
            m.box({-5.3, .04, -38 - i * 4.6}, {1.7, .08, 3.6}, ink, Panel);
        }
    } else {
        const auto& scenery = siteScenery(system);
        for (auto& b : scenery.rock)
            m.box(b.p, b.size, b.color, Rock, system == 1 && b.size.y > 23. ? Basalt : Stone, b.angle);
        // The base valley and streamed slopes now share the same mesh,
        // directional canopy and fade distance. Bake the transforms once.
        for (const auto& t : scenery.fir)
            avenue.push_back({floats(t.p - Y * (.032 * t.height)), float(t.height), float(cos(t.angle)),
                              float(sin(t.angle)), t.tone, 0.f});
    }
    // One spatial index per immutable scene. Small features disappear before whole blocks.
    using Key = std::tuple<int, int, int, int>;
    std::map<Key, std::vector<Instance>> cells;
    for (int k = 0; k < Count; k++)
        for (auto& a : all[k]) {
            double span = std::max({a.x.GetLength(), a.y.GetLength(), a.z.GetLength()});
            int far = span < 1 ? 90 : span < 6 ? 320 : span < 22 ? 670 : 2200;
            if (k >= StreetBench && k <= StreetBin)
                far = std::min(far, 135);
            if (k == StopFrame || k == StopGlass)
                far = 245;
            double size = far < 300 ? 24 : far <= 670 ? 72 : 180;
            cells[{k, far, int(floor(a.center.x / size)), int(floor(a.center.z / size))}].push_back(a);
        }
    // std::map orders by shape first, so the resident boxes are a prefix.
    static_assert(Box == 0);
    staticBoxes = all[Box].size();
    staticRadius = staticReach = 0.;
    for (auto& pair : cells) {
        auto& items = pair.second;
        V lo(1e6), hi(-1e6);
        for (auto& a : items)
            for (int j = 0; j < 3; ++j) {
                double r = .5 * (std::abs(a.x[j]) + std::abs(a.y[j]) + std::abs(a.z[j]));
                lo[j] = std::min(lo[j], a.center[j] - r);
                hi[j] = std::max(hi[j], a.center[j] + r);
            }
        chunks.push_back({(hi + lo) * .5, length(hi - lo) * .5, double(std::get<1>(pair.first)),
                          int(staticObjects.size()), int(items.size()), Shape(std::get<0>(pair.first))});
        const auto& chunk = chunks.back();
        const double rim = hypot(chunk.center.x, chunk.center.z) + chunk.radius;
        staticRadius = std::max(staticRadius, rim);
        staticReach = std::max(staticReach, rim + chunk.limit);
        staticObjects.insert(staticObjects.end(), items.begin(), items.end());
        for (auto& a : items)
            bounds.push_back({a.center, .5f * sqrtf(a.x.Dot(a.x) + a.y.Dot(a.y) + a.z.Dot(a.z))});
    }
    for (int i = 0; i < Count; ++i)
        moving[i].reserve(i < Sedan ? 512 : 12);
}

// A metre-valued height per 2 m square. Generated once from the same
// tower tiers as the draw list. Mip levels act as low-pass filters for
// distant reflections. The CPU copy is discarded on upload.
std::vector<uint8_t> Scene::skyline() const {
    constexpr int edge = 512;
    std::vector<uint8_t> heights(edge * edge, 0);
    for (const auto& chunk : chunks) {
        const bool shell = chunk.shape == Mill || chunk.shape == HighRise;
        for (int index = chunk.first; index < chunk.first + chunk.count; ++index) {
            const auto& a = staticObjects[index];
            if (!shell && a.mat != float(Windows) && a.mat != float(Lobby) &&
                (a.mat < float(Masonry) || a.mat >= float(GravelRoof) + .5f))
                continue;
            double x = a.center.x, z = a.center.z;
            int h = int(std::round(a.center.y + .5 * a.y.y));
            double r = a.x.GetLength() * .5, b = a.z.GetLength() * .5;
            auto grid = [](double p) { return std::clamp(int(round(p * .5 + 256.)), 0, 512); };
            int low = grid(x - r), high = grid(x + r);
            int first = grid(z - b), last = grid(z + b);
            for (int j = first; j < last; ++j)
                for (int i = low; i < high; ++i) {
                    auto& value = heights[j * edge + i];
                    value = uint8_t(std::clamp(h, int(value), 255));
                }
        }
    }
    return heights;
}
void Scene::scatter(const Landscape::Tile& tile, V eye, const LeafDetail& detail) {
    Model m(moving);
    for (auto& item : tile.props) {
        auto p = item.p;
        double h = item.height, d = (p - eye).GetSquaredLength(), angle = item.angle;
        double limit = detail.level(1.3, 1.98, 2.64) * (23. + h * 13.);
        if (system == 0 && (item.type == Prop::Pine || item.type == Prop::Aspen))
            limit = std::min(limit, detail.level(244., 337., 398.) * (.79 + .21 * item.tone));
        if (d > limit * limit)
            continue;
        if (item.type == Prop::Boulder) {
            m.box(p - Y * (.134 * h), {1.59 * h, 1.1 * h, 1.23 * h},
                  (system == 2 ? mix(V(.307, .129, .081), V(.632, .39, .293), item.tone)
                               : mix(V(.202, .213, .24), V(.45, .408, .34), item.tone)),
                  Rock, Stone, angle);
        } else {
            float type = item.type == Prop::Pine ? 0.f : item.type == Prop::Aspen ? 1.f : 2.f;
            plants.push_back(
                {floats(p - moving.origin - Y * (.032 * h)), float(h), item.cs, item.sn, item.tone, type});
            plants.back().limit(limit);
        }
    }
    if (detail.grade <= .001 || tile.grass.empty())
        return;
    double radius = detail.level(0., 13., 22.);
    const double bush = detail.level(0., 25., 39.);
    const double limit = tile.radius + bush;
    if ((tile.centre - eye).GetSquaredLength() > limit * limit)
        return;
    V corner(tile.origin.x, 0., tile.origin.z);
    V rel = eye - corner, local = corner - moving.origin;
    for (auto& stem : tile.grass) {
        V p{stem.x * .001, stem.y, stem.z * .001};
        double d = (p - rel).GetSquaredLength();
        double r = stem.species() == 2 ? bush : radius;
        if (d >= r * r)
            continue;
        float scale = stem.cm * .01f * float(smooth(detail.grade) * (1. - smooth((d / (r * r) - .42) / .58)));
        if (scale < .048f)
            continue;
        plants.push_back({floats(p + local - Y * (.013 + scale * .065)), scale, stem.cs / 127.f,
                          stem.sn / 127.f, (stem.x & 511u) / 511.f, stem.variety()});
    }
}

// The scene builder only reads immutable street pages. It writes to one
// private instance set. OpenGL calls, simulation and the live set stay
// on the main thread. Close movement does not queue any work.
namespace {
struct CityBuilder {
    // Generated along with the immutable district, off the rendering
    // thread on a normal approach. The bounds survive origin rebasing.
    static void bounds(Scene::Urban& city) {
        city.walls.clear();
        auto abs3 = [](F x) { return F{std::abs(x.x), std::abs(x.y), std::abs(x.z)}; };
        F focus = floats(city.centre - city.origin);
        for (size_t id = 0; id < city.blocks.size(); ++id) {
            auto& b = city.blocks[id];
            // Conductors face the camera and bridge decks are sheared
            // by the vertex shader. Keep those batches on the old path.
            if (b.shape == Cable)
                continue;
            bool eligible = b.shape == Box && (b.center - city.centre).GetSquaredLength() < 445. * 445.;
            F lo(1.e6f), hi(-1.e6f);
            bool valid = true;
            for (int j = b.first; j < b.first + b.count; ++j) {
                const auto& a = city.parts[j];
                if (a.mat == float(BridgeDeck)) {
                    valid = false;
                    continue;
                }
                F h = (abs3(a.x) + abs3(a.y) + abs3(a.z)) * .5f;
                F p = a.center - h, q = a.center + h;
                lo.x = std::min(lo.x, p.x);
                lo.y = std::min(lo.y, p.y);
                lo.z = std::min(lo.z, p.z);
                hi.x = std::max(hi.x, q.x);
                hi.y = std::max(hi.y, q.y);
                hi.z = std::max(hi.z, q.z);
                if (eligible && a.y.y >= 4.65f && a.mat >= float(Masonry) && a.mat < float(GravelRoof) &&
                    a.x.y == 0.f && a.z.y == 0.f && a.y.x == 0.f && a.y.z == 0.f && a.x.Dot(a.x) > 28.f &&
                    a.z.Dot(a.z) > 28.f && (a.center - focus).GetSquaredLength() < 344.f * 344.f)
                    city.walls.push_back({int(id), j});
            }
            if (!valid)
                continue;
            F mid = (hi + lo) * .5f - floats(b.center - city.origin), half = (hi - lo) * .5f;
            if (mid.Dot(mid) > 3980.f * 3980.f || half.Dot(half) > 3980.f * 3980.f)
                continue;
            // Cover the maximum rounding displacement plus float drift.
            b.dx = int16_t(std::round(mid.x * 8));
            b.dy = int16_t(std::round(mid.y * 8));
            b.dz = int16_t(std::round(mid.z * 8));
            b.rx = int16_t(std::ceil(half.x * 8) + 1);
            b.ry = int16_t(std::ceil(half.y * 8) + 1);
            b.rz = int16_t(std::ceil(half.z * 8) + 1);
        }
    }
    static void assemble(Scene::Urban& cache, V eye, V shift, int quality) {
        cache.centre = eye;
        cache.origin = shift;
        cache.quality = quality;
        cache.parts.clear();
        cache.blocks.clear();
        cache.canopy.clear();
        cache.lights.clear();
        cache.bays.clear();
        if (flat(eye, initial) < 696.)
            Esplanade::visit([&](const Esplanade::Part& a) {
                if (a.kind == Esplanade::Cycle)
                    cache.bays.push_back(cycleMotor(a.base, a.yaw));
            });
        cache.roofDocks.clear();
        cache.yard = {};
        double litRange = 509.;
        Lists draft;
        draft.origin = shift;
        // Near, medium, horizon. A distant block never allocates railings or street props.
        const double detailed = quality == 2 ? 157. : quality == 1 ? 112. : 79.;
        const double middle = quality == 2 ? 431. : quality == 1 ? 342. : 231.;
        const double radius = quality == 2 ? 1910. : quality == 1 ? 1460. : 1160.;
        const double vergeRange = quality == 2 ? 571. : quality ? 440. : 313.;
        const double courtsRange = quality == 2 ? 697. : quality ? 537. : 383.;
        auto plant = [&](V p, double h, double angle, double tone, int kind, double radius = 0.) {
            cache.canopy.push_back(
                {floats(p - shift), float(h), float(cos(angle)), float(sin(angle)), float(tone), float(kind)});
            // Keep headroom for the district worker and the offset of the
            // trunk from the centre used for the street visibility test.
            double end = radius > 0. ? radius : kind == 2 ? detailed : middle;
            cache.canopy.back().limit(std::max(56., end - (kind == 2 ? 46. : 100.)) * (.927 + .073 * tone));
        };
        // Keep the sequence stable across GCC, Clang and MSVC. The tree
        // height also decides when a mesh turns into a distant silhouette.
        auto seededPlant = [&](V p, Random& r, double lo, double hi, double arc, int kind, double radius = 0.) {
            double h = r.range(lo, hi), turn = r.range(0., arc);
            plant(p, h, turn, r.next(), kind, radius);
        };
        auto quay = [&](const Berth& b) {
            if (!b.nearby(eye.x, eye.z, radius + 225.))
                return;
            V middlePoint = b.point(0., 14., 17.);
            double distance = length(middlePoint - eye);
            if (distance > radius + 162.)
                return;
            wharfModel(draft, b, distance, detailed, middle);
            cache.bays.push_back(busMotor(b));
            if (distance < litRange) {
                litRange = distance;
                auto q = b.edge - shift;
                cache.yard = {float(q.x),         float(q.z),
                              float(b.u.x),       float(b.u.z),
                              float(b.gantry(0)), float(b.gantry(b.cranes() - 1)),
                              float(q.y),         1.f};
            }
            for (int k = 0; k < Count; ++k) {
                auto& list = draft[k];
                if (list.empty())
                    continue;
                cache.blocks.push_back(
                    {middlePoint, 137., int(cache.parts.size()), int(list.size()), Shape(k)});
                cache.parts.insert(cache.parts.end(), list.begin(), list.end());
                list.clear();
            }
        };
        quay(homeBerth());
        for (auto& dock : berths())
            quay(dock);
        const double bridgeRange = quality == 2 ? 3150. : quality == 1 ? 2395. : 1630.;
        for (const auto& span : nearbyBridges(eye, bridgeRange)) {
            V mid = (span.a + span.b) * .5;
            double dist = length(mid - eye);
            if (dist > bridgeRange + 68.)
                continue;
            double ground = span.b.y - span.depth;
            bridgeModel(draft, span, dist, ground, detailed, middle);
            if (dist < 532.) {
                int side = (span.index & 1) ? 1 : -1;
                V lamp = span.edge(side * (span.width + span.rail), .032) + Y * 8.198 -
                         span.across() * (side * 1.571);
                cache.lights.push_back(floats(lamp - shift));
            }
            double height = mid.y - ground;
            for (int k : {int(Box), int(Tube)}) {
                auto& items = draft[k];
                if (items.empty())
                    continue;
                cache.blocks.push_back({mid - Y * (height * .5), .5 * (height + length(span.b - span.a)) + 17.,
                                        int(cache.parts.size()), int(items.size()), Shape(k)});
                cache.parts.insert(cache.parts.end(), items.begin(), items.end());
                items.clear();
            }
        }
        // The short flexible blades have no rigid collision body. Emit
        // this small batch only on street refresh, never per wheel tick.
        if (quality > 0) {
            auto& blades = draft[Box];
            const double range = detailed + 94.;
            Model m(draft);
            for (auto& mark : vergeMarkers(eye, range)) {
                V u = mark.across, axis = u.Cross(Y), p = mark.point;
                m.put(p + Y * .381, u * .139, Y * 1.071, axis * .081, white, Paint, Box);
                m.put(p + Y * .72, u * .144, Y * .262, axis * .089, black, Paint, Box);
                if ((p - eye).GetSquaredLength() < detailed * detailed) {
                    for (double face : {-1., 1.}) {
                        V tone = mark.side * face > 0. ? V(1., .338, .043) : white * 1.15;
                        m.put(p + Y * .726 + axis * (face * .051), u * .081, Y * .14, axis * .017, tone, Paint,
                              Box);
                    }
                    m.put(p + Y * .037, u * .164, Y * .16, axis * .116, ink, Paint, Box);
                }
            }
            if (!blades.empty()) {
                cache.blocks.push_back({eye, range + 2., int(cache.parts.size()), int(blades.size()), Box});
                cache.parts.insert(cache.parts.end(), blades.begin(), blades.end());
                blades.clear();
            }
        }
        cache.district = {};
        double lightRange = flat(eye, initial) < 536. ? -1.e9 : 1240.;
        for (auto t : nearbyTowns(eye, radius + fringeWidth)) {
            V local = t.local(eye);
            double range = std::max(std::abs(local.x) - t.halfX(), std::abs(local.z) - t.halfZ());
            if (range < lightRange) {
                lightRange = range;
                cache.district = t;
            }
            for (int j = -t.nz; j < t.nz; ++j)
                for (int i = -t.nx; i < t.nx; ++i) {
                    if (!t.occupied(i, j))
                        continue;
                    double spanX = t.xStreet(i + 1) - t.xStreet(i), spanZ = t.zStreet(j + 1) - t.zStreet(j);
                    V centre = t.point(t.xStreet(i) + spanX * .5, t.zStreet(j) + spanZ * .5);
                    double dist = length(centre - eye);
                    if (dist > radius + 74.)
                        continue;
                    auto plan = blockPlan(t, i, j);
                    bool near = dist < detailed, medium = dist < middle;
                    Model block(draft, centre, t.yaw);
                    double tallest = 0.;
                    if (dist < 409.)
                        streetItems(cache, draft, t, plan, i, j, eye, quality);
                    double major = t.mainWidth(j) - .12;
                    double left = i == 0 ? major : 3.4, rightEdge = i == -1 ? major : 3.4;
                    double north = j == 0 ? 4.69 : 3.33, south = j == -1 ? 4.69 : 3.33;
                    double w = spanX - left - rightEdge, d = spanZ - north - south;
                    V middlePoint((left - rightEdge) * .5, 0., (north - south) * .5);
                    bool lawn =
                        std::none_of(plan.lots.begin(), plan.lots.begin() + plan.count,
                                     [](const Parcel& l) { return l.use != Use::House && l.use != Use::Park; });
                    if (dist < 742.) {
                        if (!lawn) {
                            block.box(middlePoint - Y * .036, {w, .156, d}, V(.504, .487, .448), PavementSlab);
                            if (medium)
                                block.box(middlePoint - Y * .032, {w - 5.5, .174, d - 5.5}, V(.365, .363, .352),
                                          PavementSlab);
                        }
                        for (int s : {-1, 1}) {
                            if (lawn) {
                                block.box(middlePoint + V(s * (w * .5 - 1.3), -.03, 0.), {2.6, .151, d},
                                          sand * .82, PavementSlab);
                                block.box(middlePoint + V(0., -.024, s * (d * .5 - 1.3)), {w - 5.2, .151, 2.6},
                                          sand * .82, PavementSlab);
                            }
                            if (medium) {
                                block.box(middlePoint + V(s * w * .5, .067, 0.), {.18, .145, d},
                                          V(.536, .513, .467), Concrete);
                                block.box(middlePoint + V(0., .067, s * d * .5), {w, .145, .18},
                                          V(.536, .513, .467), Concrete);
                            }
                        }
                    }
                    // One instanced road surface per main-street block.
                    // Both carriageways, turn arrows and hatch marks fit
                    // the existing Box draw, even on a four-lane approach.
                    if (i == 0 && t.avenue.lanes(j) > 1 && dist < 511.) {
                        const double length = d - 8.927;
                        block.box({-.5 * spanX, .002, (north - south) * .5}, {2. * major, .014, length},
                                  V(.21, .22, .235), AvenuePaint);
                        const int out = t.avenue.exit(t.avenue.lanes(j) - 1);
                        unsigned bits = (j == -out ? 1u : 0u) | (j == out - 1 ? 2u : 0u);
                        draft[Box].back().mat += float(bits) / 32.f;
                    }
                    // One crossing owner per junction. Streets remain one continuous
                    // height field; markings have no physical thickness in the solver.
                    if (medium && (!i || !j) && t.occupied(i - 1, j - 1)) {
                        Model crossing(draft, t.point(t.xStreet(i), t.zStreet(j)), t.yaw);
                        const double cross = !i ? t.intersection(j) - .12 : left;
                        for (int s : {-1, 1}) {
                            double approach = !i ? t.mainWidth(s < 0 ? j - 1 : j) - .12 : left;
                            crossing.box({0., .012, s * (north + 2.31)}, {approach * 1.82, .021, 2.67}, sand,
                                         Crosswalk);
                            crossing.box({s * (cross + 2.31), .012, 0.}, {north * 1.82, .021, 2.67}, sand,
                                         Crosswalk, Box, pi * .5);
                            V mark(.721, .727, .702);
                            crossing.box({s * approach * .513, .014, s * (north + 4.24)},
                                         {approach * .836, .019, .36}, mark, Paint);
                            crossing.box({s * (cross + 4.24), .014, -s * north * .513},
                                         {.36, .019, north * .836}, mark, Paint);
                            if (near) {
                                V pole(s * (cross + .96), 0., s * (north + .96));
                                crossing.rod(pole, pole + Y * 4.46, .093, pewter);
                                crossing.box(pole + Y * 3.92 + Z * (.19 * s), {.46, 1.27, .267}, ink,
                                             SignalNorth);
                                crossing.box(pole + Y * 3.92 + X * (.19 * s), {.46, 1.27, .267}, ink,
                                             SignalEast, Box, pi * .5);
                                crossing.box(pole + Y * 2.91, {1.42, .326, .06}, V(.108, .251, .23), Paint);
                                if (cross <= 6.)
                                    crossing.box(pole + Y * 4.597, {.65, .104, .62}, ink);
                                if (cross > 6.) {
                                    // Pairs of overhead signal heads remain legible
                                    // from the median lane as well as the kerb.
                                    auto foot = pole + Y * 6.18;
                                    double reach = cross - 1.24;
                                    crossing.rod(pole + Y * 4.42, foot, .082, pewter, Metal, Box);
                                    crossing.rod(foot, foot - X * (reach * s), .077, pewter, Metal, Box);
                                    crossing.rod(foot - Y * .91, foot - X * (s * 3.), .048, pewter, Metal, Box);
                                    for (int k : {0, 1}) {
                                        double run = k ? reach : 2.87;
                                        if (!k && reach < 6.5)
                                            continue;
                                        crossing.box(foot - X * (s * run) - Y * .648, {.46, 1.27, .267}, ink,
                                                     SignalNorth);
                                    }
                                }
                            }
                        }
                    }
                    for (int k = 0; k < plan.count; ++k) {
                        const auto& lot = plan.lots[k];
                        Random r{lot.id};
                        auto use = lot.use;
                        V size = lot.size;
                        double h = size.y;
                        tallest = std::max(tallest, h);
                        bool house = use == Use::House, works = use == Use::Works;
                        bool office = use == Use::Business, terraced = use == Use::Terrace;
                        Model home(draft, lot.base, t.yaw);
                        if (parking(lot)) {
                            if (dist < 584.)
                                parkingBays(home, size, dist);
                            continue;
                        }
                        if (use == Use::Park) {
                            if (dist < 584.) {
                                home.box(Y * .027, {size.x, .21, size.z},
                                         mix(V(.24, .282, .166), sand, t.aridity * .48), Concrete);
                                for (int l = 0; l < 11; ++l) {
                                    V base = home.p + home.axis({r.range(-.39, .39) * size.x, .123,
                                                                 r.range(-.39, .39) * size.z});
                                    seededPlant(base, r, l < 4 ? 5. : .67, l < 4 ? 10. : 1.4, 6.28,
                                                l < 4 ? 1 : 2, 584.);
                                }
                            }
                            continue;
                        }
                        if (lot.shell != Exterior::Ordinary) {
                            exterior(home, lot);
                            if (medium && house) {
                                double sign = lot.flipped ? 1. : -1.;
                                double walk = d * .5 - std::abs((lot.base - centre).Dot(t.v) - middlePoint.z) -
                                              size.z * .5 - 1.67;
                                if (walk > .12) {
                                    home.box({-sign * entranceX(lot), .021, sign * (walk + size.z) * .5},
                                             {entranceWidth(lot), .114, walk + .18}, V(.447, .438, .409),
                                             PavementSlab);
                                }
                            }
                            continue;
                        }
                        int layer = house      ? int(lot.id % 2) * 2 + 1
                                    : works    ? 2 + (lot.id & 1u)
                                    : office   ? 6 + (lot.id & 1u)
                                    : terraced ? int(lot.id & 1u)
                                               : 4 + int(lot.id & 1u);
                        V tone = mineral(layer, r);
                        if (house)
                            tone = mix(tone, V(1.57, 1.64, 1.68), .33);
                        V frame = mix(V(.31, .304, .284), V(.88, .862, .762), r.next());
                        V cap = mix(V(.229, .23, .232), V(.422, .431, .432), r.next());
                        if (house && r.next() > .37)
                            cap = mix(V(.312, .153, .115), V(.612, .332, .185), r.next());
                        unsigned face = 0;
                        if (office || use == Use::Flats)
                            face =
                                Streetfront::tower(lot.id, lot.floors, office,
                                                   t.cold            ? Quarter::Cold
                                                   : t.aridity > .63 ? Quarter::Dry
                                                                     : Quarter::Temperate,
                                                   (t.seed >> 11) & 7u, t.lettering >= 1 && t.lettering <= 7);
                        apartment(home, lot, layer, tone, cap, frame, dist, eye.y - lot.base.y, near, medium,
                                  quality, nullptr, face);
                        if (!medium)
                            continue;
                        if (works) {
                            for (double side : {-1., 1.}) {
                                double plane = side * size.z * .5;
                                home.box({0., 2.28, plane}, {std::min(14., size.x * .64), 4.56, .218},
                                         V(.271, .308, .321), Weatherboard);
                                home.box({0., 4.64, plane + side * .84}, {size.x * .62, .17, 2.01}, frame);
                            }
                            for (int l = -1; l <= 1; ++l)
                                home.box({l * size.x * .19, h + .125, 0.}, {size.x * .12, .39, size.z * .62},
                                         V(.46, .508, .522), Panel);
                        } else {
                            double side = (lot.base - centre).Dot(t.v) < 0. ? -1. : 1.;
                            double z = side * size.z * .5;
                            V accent = house ? cap : V(.221, .226, .212);
                            home.box({0., 1.33, z}, {house ? 1.42 : 3.89, 2.73, .213}, accent,
                                     house ? Weatherboard : Lobby);
                            home.box({0., 2.836, z + .62 * side}, {house ? 2.24 : 5.19, .201, 1.59}, frame,
                                     GravelRoof);
                            if (house) {
                                home.box({size.x * .277, h - .49, -size.z * .14}, {.63, 1.97, .69}, frame,
                                         Weatherboard);
                                home.box({0., .068, z + 1.29 * side}, {1.9, .264, 2.61}, frame, Concrete);
                                double walk = std::max(
                                    1., d * .5 - std::abs((lot.base - centre).Dot(t.v) - middlePoint.z) -
                                            std::abs(z) - 1.91);
                                home.box({0., .009, z + side * walk * .5}, {1.64, .068, walk}, frame,
                                         PavementSlab);
                                home.box({0., .294, 0.}, {size.x + .19, .59, size.z + .19}, V(.468, .445, .402),
                                         Concrete);
                                V shrub = home.p + home.axis({-size.x * .31, .07, z + side * 1.38});
                                seededPlant(shrub, r, .59, 1.41, pi, 2);
                            } else if (near || office) {
                                if (near && !house && (office || (lot.id & 3u) == 0) && size.x > 7.2 &&
                                    h > 5.7) {
                                    Model fascia = home;
                                    fascia.p += home.w * z;
                                    fascia.u = home.u * (-side);
                                    fascia.w = home.w * (-side);
                                    nameplate(fascia, {0., 3.285, -1.343}, std::min(size.x * .623, 5.547), .659,
                                              mix(ink, frame, .26),
                                              Signs::address(lot.id, 7, t.lettering, lot.id >> 9));
                                }
                                home.box(Y * .402, {size.x + .153, .816, size.z + .153}, frame * .728,
                                         PavementSlab);
                                if (near && h > 8.) {
                                    home.box(Y * 3.261, {size.x + .49, .162, size.z + .49}, frame, Concrete);
                                    for (int s : {-1, 1}) {
                                        home.box({s * size.x * .5, 1.62, 0.}, {.31, 2.84, size.z * .69},
                                                 V(.191, .21, .221), Lobby);
                                        home.box({s * (size.x * .5 + .539), 3.041, 0.},
                                                 {1.36, .227, size.z * .756}, accent, Metal);
                                        for (int n = -2; n <= 2; n++)
                                            home.box({s * (size.x * .5 + .124), 1.55, n * size.z * .159},
                                                     {.27, 2.917, .21}, frame, Concrete);
                                    }
                                }
                            }
                            if (near) {
                                home.box({0., 1.36, z + side * .139}, {.08, 2.69, .052}, frame);
                                home.box({0., 2.671, z + .97 * side}, {1.08, .041, .123}, V(.618, .478, .316),
                                         Light);
                                for (int l : {-1, 1})
                                    home.box({l * (house ? .84 : 2.), 1.37, z + .27 * side}, {.163, 2.731, .41},
                                             frame, Concrete);
                            }
                        }
                    }
                    if (medium || (quality > 0 && dist < 927.)) {
                        for (int l : {-1, 1}) {
                            V verge = middlePoint + V(l * (w * .5 - 1.5), .113, 0.);
                            double height = 6.1 + 1.3 * sin(i * 5.2 + j * 3.14 + l);
                            for (int u = -1; u <= 1; u++) {
                                V p = centre + block.axis(verge + Z * (u * d * .345));
                                if ((medium || u == 0 || (i + j) % 2 == 0) && (t.aridity < .74 || u == 0))
                                    plant(p, height + u * .461, i + j * 3.11 + u, .44 + .146 * u, 1,
                                          quality && (u == 0 || (i + j) % 2 == 0) ? 927. : middle);
                            }
                            if (dist < 571.) {
                                const bool highway =
                                    t.avenue.lanes(j) > 1 && ((!i && l < 0) || (i == -1 && l > 0));
                                auto streetLight = [&](V point, double azimuth, bool render = true,
                                                       bool arterial = false) {
                                    V p = centre + block.axis(point);
                                    Model pole(draft, p, t.yaw + azimuth);
                                    if (arterial) {
                                        double reach = 1.95 + major * .584;
                                        if (dist < 274.)
                                            roadLight(pole, reach);
                                        for (double arm : {2., reach})
                                            cache.lights.push_back(floats(
                                                p + pole.axis({arm, 7.315 + .926 * arm / reach, 0.}) - shift));
                                        return;
                                    }
                                    if (render && dist < 214.)
                                        lamp(pole);
                                    cache.lights.push_back(floats(p + pole.axis({2., 6.37, 0.}) - shift));
                                };
                                streetLight(verge + Z * (l * d * .21), l < 0 ? pi : 0., true, highway);
                                streetLight(middlePoint + V(-l * w * .23, .113, l * (d * .5 - 1.52)),
                                            l * pi * .5);
                                if (i == 0 || i == -1)
                                    streetLight(verge - Z * (l * d * .21), l < 0 ? pi : 0., near, highway);
                            }
                        }
                    }
                    auto save = [&](int shape) {
                        auto& items = draft[shape];
                        if (items.empty())
                            return;
                        cache.blocks.push_back({centre + Y * (tallest * .5),
                                                .5 * length({spanX, tallest, spanZ}) + 9.,
                                                int(cache.parts.size()), int(items.size()), Shape(shape)});
                        cache.parts.insert(cache.parts.end(), items.begin(), items.end());
                        items.clear();
                    };
                    for (int k : {int(Box), int(Tube), int(Bevel), int(Gable), int(Hip)})
                        save(k);
                    if (dist < 409.) {
                        for (int k = firstVehicle; k < int(FirstDesign); ++k)
                            save(k);
                    } else {
                        for (int k = StreetShop; k <= StreetDepot; ++k)
                            save(k);
                    }
                }
            if (residential(t)) {
                auto neighbourhood = suburbs(t);
                const auto& plots = neighbourhood->plots;
                // Consecutive lots on the same side of a street share a
                // visibility bound and a batch, never a draw per house.
                for (size_t a = 0; a < plots.size();) {
                    V origin = plots[a].lot.base;
                    size_t b = a + 1;
                    while (b < plots.size() && b < a + 7 &&
                           (plots[b].lot.base - origin).GetSquaredLength() < 120. * 120.)
                        ++b;
                    if ((origin - eye).GetSquaredLength() < (radius + 160.) * (radius + 160.)) {
                        V low(0.), high(0.);
                        for (size_t j = a; j < b; ++j) {
                            auto& plot = plots[j];
                            const Parcel& lot = plot.lot;
                            V p = lot.base, delta = p - origin;
                            const double dist = length(p - eye);
                            if (dist > radius + 44.)
                                continue;
                            low.x = std::min(low.x, delta.x);
                            low.y = std::min(low.y, delta.y);
                            low.z = std::min(low.z, delta.z);
                            high.x = std::max(high.x, delta.x);
                            high.y = std::max(high.y, delta.y + lot.size.y);
                            high.z = std::max(high.z, delta.z);
                            const bool near = dist < detailed, medium = dist < middle;
                            Random random{lot.id};
                            const bool imported = lot.shell != Exterior::Ordinary;
                            const bool gable = !imported && lot.use == Use::House;
                            Model home(draft, p, plot.angle());
                            V frame = mix(V(.259, .272, .285), sand, random.next());
                            if (imported)
                                exterior(home, lot);
                            else {
                                int layer = gable ? int((lot.id >> 17u) % 4u) : int((lot.id >> 1) & 1u);
                                if (lot.rowhouse && lot.floors > 4)
                                    layer = 4 + int((lot.id >> 10) & 1u);
                                V tone = mineral(layer, random);
                                if (gable)
                                    tone = mix(tone, V(1.55, 1.57, 1.56), .232);
                                static const V finish[] = {{.721, .838, .891},   {1.114, 1.032, .896},
                                                           {.981, .927, .799},   {.797, .869, .771},
                                                           {1.04, 1.034, 1.021}, {1.104, .936, .835}};
                                V tint = finish[(lot.id >> 21u) % 6u];
                                tone = V(tone.x * tint.x, tone.y * tint.y, tone.z * tint.z);
                                V cap = mix(V(.156, .164, .161), V(.379, .347, .296), random.next());
                                if (random.next() < .391 + t.aridity * .24 && !lot.rowhouse)
                                    cap = mix(V(.306, .168, .111), V(.584, .291, .173), random.next());
                                apartment(home, lot, layer, tone, cap, frame, dist, eye.y - p.y, near, medium,
                                          quality);
                            }
                            double x = lot.size.x, z = lot.size.z, h = lot.size.y;
                            if (medium) {
                                double inset = flat(plot.verge, p) - laneWidth - z * .5;
                                double door = entranceX(lot), path = entranceWidth(lot);
                                V stone = mix(V(.371, .358, .334), sand, random.next() * .67);
                                if (!imported) {
                                    home.box({0., -.143, 0.}, {x + .14, .701, z + .14}, V(.466, .448, .419),
                                             Concrete);
                                    if (lot.rowhouse) {
                                        home.box({0., 1.529, -z * .5 - .05}, {x * .771, 2.89, .119},
                                                 V(.128, .223, .268), Lobby);
                                        home.box({0., 3.021, -z * .5 - .48}, {x * .916, .223, 1.12},
                                                 frame * 1.07, GravelRoof);
                                        for (int side : {-1, 1})
                                            home.box({side * x * .237, 1.521, -z * .5 - .126},
                                                     {.159, 2.92, .123}, frame, Concrete);
                                        home.box({0., -.046, -z * .5 - .993}, {x + .53, .24, 2.099}, stone,
                                                 PavementSlab);
                                    } else
                                        home.box({door, 1.27, -z * .5}, {1.34, 2.607, .185}, ink, Weatherboard);
                                    home.box({door, 2.644, -z * .5 - .43}, {2.01, .151, 1.11}, frame,
                                             GravelRoof);
                                    if ((lot.id & 3u) != 2u && gable)
                                        home.box({x * .24, h - .46, z * .18}, {.67, 1.807, .64}, frame,
                                                 Weatherboard);
                                } else if (lot.shell != Exterior::Adobe)
                                    home.box({0., -.329, 0.}, {x + .06, .66, z + .062}, stone * .78, Concrete);
                                if (inset > 1.) {
                                    double wide = path;
                                    bool split = path > 3.8 && lot.shell == Exterior::Garage && (lot.id & 1u);
                                    if (split)
                                        wide = .81;
                                    double midZ = -.5 * (z + inset);
                                    double entry = split ? 1.63 : 0.;
                                    home.box({door - entry * .5, -.073, midZ}, {wide, .261, inset + .31}, stone,
                                             PavementSlab);
                                    if (split)
                                        home.box({door + entry * .5, -.073, midZ}, {wide, .261, inset + .31},
                                                 stone, PavementSlab);
                                }
                                if (near) {
                                    if (!imported) {
                                        home.box({door, .169, -z * .5 - .37}, {1.72, .34, .86}, frame,
                                                 Concrete);
                                        home.box({door, 2.516, -z * .5 - .69}, {.63, .068, .16},
                                                 V(.761, .588, .324), Light);
                                    }
                                    double side = (lot.id & 1u) ? 1. : -1.;
                                    if (t.aridity < .8 && path < x * .65) {
                                        int n = 1 + int(lot.id % 4u);
                                        for (int k = 0; k < n; k++) {
                                            double v = side * (x * .47 - k * .933);
                                            if (std::abs(v - door) < path * .5 + .86)
                                                break;
                                            V hedge =
                                                p + home.axis({v, .031, -z * .5 - random.range(.89, 1.51)});
                                            seededPlant(hedge, random, .96, 1.998, pi, 2);
                                        }
                                    }
                                    if (x > 8. && inset > 3. && (lot.id >> 5) % 11u < 5u) {
                                        auto kind = lot.shell == Exterior::Villa ? StreetPost
                                                    : lot.id % 5u == 0           ? StreetCycle
                                                                                 : StreetBin;
                                        double f = side * -x * .368;
                                        if (std::abs(f - door) > path * .5 + .65) {
                                            const auto& m = stock(kind);
                                            V pt(f, .02, -z * .5 - 1.48);
                                            if (kind == StreetCycle)
                                                cache.bays.push_back(
                                                    cycleMotor(home.p + home.axis(pt), azimuth(-home.w) + .48));
                                            else
                                                home.box(pt + m.centre, m.span, V(.953), Finish, kind);
                                            if (kind == StreetBin && lot.id & 1u)
                                                home.box(pt + m.centre + V(-side * .658, 0., 0.), m.span,
                                                         V(.843), Finish, kind);
                                        }
                                    }
                                }
                            }
                            // Green verge beyond the last occupied grid block.
                            if (dist < middle + 295. && (lot.id % 8) > 1 && t.aridity < .81) {
                                double offset = flat(plot.verge, p) - laneWidth - 1.58;
                                double side = ((lot.id >> 5) & 1u) ? -1. : 1.;
                                double lateral = x * side * (.378 + .006 * (lot.id % 10));
                                if (std::abs(lateral - entranceX(lot)) < entranceWidth(lot) * .5 + 1.093 ||
                                    lot.shell == Exterior::Villa || lot.shell == Exterior::Garage)
                                    continue;
                                V elm = p + home.axis({lateral, .03, -offset});
                                plant(elm, 5.76 + (lot.id >> 6) % 7 * .61, double(lot.id % 74) * .085,
                                      .027 * (lot.id % 37), 1, middle + 295.);
                            }
                        }
                        V mid = (low + high) * .5 + origin + Y * 3.6;
                        double bound = .5 * length(high - low) + 27.;
                        auto save = [&](int k) {
                            auto& items = draft[k];
                            if (items.empty())
                                return;
                            cache.blocks.push_back(
                                {mid, bound, int(cache.parts.size()), int(items.size()), Shape(k)});
                            cache.parts.insert(cache.parts.end(), items.begin(), items.end());
                            items.clear();
                        };
                        for (int k : {int(Box), int(Tube), int(Gable), int(Hip), int(Bevel)})
                            save(k);
                        for (int k = StreetCottage; k <= StreetDepot; ++k)
                            save(k);
                        for (int k : {StreetBin, StreetPost})
                            save(k);
                        for (int k = RoofTanks; k <= RoofVents; ++k)
                            save(k);
                    }
                    a = b;
                }
            }
        }
        // Service districts share one frustum test per 96 m cell. A skyline
        // lot more than a kilometre away has just its exterior envelope.
        double horizon = quality == 2 ? 4420. : quality == 1 ? 3470. : 2660.;
        cache.pages = cityPages(eye, horizon + 87.);
        // Full block parks have no building record. Walk only the clipped
        // city grid, and thin out individual crowns at different distances.
        const double trees = quality == 2 ? 1270. : quality ? 935. : 673.;
        for (const auto& area : cache.pages) {
            if (!area->parks)
                continue;
            auto lo = [&](double a) { return std::max(0, int(std::floor((a - trees) / CityPage::step))); };
            auto hi = [&](double a) {
                return std::min(CityPage::columns - 1, int(std::floor((a + trees) / CityPage::step)));
            };
            V local = eye - area->corner;
            for (int row = lo(local.z); row <= hi(local.z); ++row)
                for (int col = lo(local.x); col <= hi(local.x); ++col) {
                    int index = row * CityPage::columns + col;
                    if (!area->park(index))
                        continue;
                    V centre = area->origin(index);
                    double dx = eye.x - centre.x, dz = eye.z - centre.z;
                    if (dx * dx + dz * dz > trees * trees)
                        continue;
                    Parkland stand(*area, index);
                    double distance2 = dx * dx + dz * dz;
                    if (distance2 < 257. * 257.) {
                        // One draw range per stock shape in a park. The
                        // shadow and main passes use the same instances.
                        double level = 0.;
                        int number = 0;
                        for (int face = 0; face < 4; ++face) {
                            Parkland::Rest a;
                            if (!stand.rest(face, a))
                                continue;
                            level += a.p.y;
                            ++number;
                            double yaw = azimuth(-a.w);
                            bool close = distance2 < 174. * 174.;
                            if (close) {
                                Model seat(draft, a.p, yaw);
                                seat.stockPart(StreetBench);
                                if (a.waste)
                                    Model(draft, a.bin, yaw).stockPart(StreetBin);
                            }
                            Model post(draft, a.post, yaw);
                            const V metal(.184, .208, .194);
                            post.box({0., 1.495, 0.}, {.116, 3.136, .116}, metal);
                            post.box({0., 3.147, 0.}, {.246, .231, .246}, V(.902, .801, .624), StreetLED);
                            post.box({0., 3.292, 0.}, {.359, .076, .359}, metal);
                            cache.lights.push_back(floats(a.post + Y * 3.112 - shift));
                            if (close && quality) {
                                post.box({0., .194, 0.}, {.303, .474, .303}, metal);
                                post.box({0., .422, 0.}, {.344, .044, .344}, pewter);
                                post.box({0., 3.011, 0.}, {.281, .06, .281}, metal);
                            }
                        }
                        if (number > 0) {
                            V c = stand.origin + Y * (level / number + 1.47);
                            for (int shape : {int(Box), int(StreetBench), int(StreetBin)}) {
                                auto& parts = draft[shape];
                                if (parts.empty())
                                    continue;
                                cache.blocks.push_back(
                                    {c, 56., int(cache.parts.size()), int(parts.size()), Shape(shape)});
                                cache.parts.insert(cache.parts.end(), parts.begin(), parts.end());
                                parts.clear();
                            }
                        }
                    }
                    for (int j = 0; j < Parkland::count; ++j)
                        for (int i = 0; i < Parkland::count; ++i) {
                            Parkland::Tree t;
                            if (!stand.tree(i, j, t))
                                continue;
                            double reach = trees * (.539 + .369 * t.yaw / (2. * pi) + .078 * t.tone);
                            V d = t.p - eye;
                            if (d.x * d.x + d.z * d.z > reach * reach || !t.ground())
                                continue;
                            plant(t.p - Y * (.031 * t.h), t.h, t.yaw, t.tone, t.type,
                                  std::min(trees, reach + 38.));
                            if (quality && distance2 < 218. * 218. && stand.kind != Parkland::Avenue &&
                                stand.gap(t.p - stand.origin) > 8.1 && t.tone > .413) {
                                int cluster = stand.climate == Quarter::Dry ? 1 : quality + 1;
                                for (int k = 0; k < cluster; ++k) {
                                    V pos = t.p + right(t.yaw + k * .67) * (1.392 + .313 * k);
                                    pos.y = earthFloor(pos.x, pos.z);
                                    if (pos.y > 1.)
                                        plant(pos, .762 + .773 * t.tone + .183 * k, t.yaw - k, 1. - t.tone, 2);
                                }
                            }
                        }
                }
        }
        for (auto& area : cache.pages)
            for (const auto& block : area->blocks) {
                V p = area->origin(block.cell);
                double d2 = (p.x - eye.x) * (p.x - eye.x) + (p.z - eye.z) * (p.z - eye.z);
                if (d2 > horizon * horizon)
                    continue;
                double low = 1.e6, high = -1.e6;
                double dist = sqrt(d2);
                for (int k = 0; k < 4; ++k) {
                    auto& b = block.plots[k];
                    if (!b.storeys)
                        continue;
                    auto lot = block.lot(p, k);
                    low = std::min(low, lot.base.y);
                    high = std::max(high, lot.base.y + lot.size.y + 4.);
                    Random r{lot.id};
                    Streetfront elevation(block, lot.id);
                    unsigned profile = RoofFrame::isRow(lot) ? Streetfront::rowProfile(lot)
                                                             : elevation.facade(b, area->lettering);
                    V paint = elevation.render(mineral(b.layer, r), b.layer);
                    if (Streetfront::modular(profile))
                        paint = mix(paint, V(1.32, 1.34, 1.31), .751);
                    else if (profile == Streetfront::Boards)
                        paint = mix(paint, V(1.286, 1.271, 1.25), .31);
                    Model house(draft, lot.base);
                    double height = lot.size.y;
                    // Preserve the sparse office silhouettes to the skyline.
                    // Ordinary distant parcels become a single box.
                    if (dist > 1230. && !b.highOffice()) {
                        double skirt = dist < 1920. ? 2.2 : 8.;
                        house.box(Y * ((height - skirt) * .5), {lot.size.x, height + skirt, lot.size.z}, paint,
                                  wallFinish(b.layer));
                        house.list[Box].back().mat += float(profile) / 1024.f;
                        continue;
                    }
                    V frame = mix(V(.34, .32, .29), V(.81, .79, .755), r.next());
                    V cap = mix(V(.266, .269, .272), V(.518, .513, .489), r.next());
                    if (lot.use == Use::Works && r.next() > .49)
                        cap = V(.296, .357, .406);
                    if (lot.roof.form == RoofSpec::Level &&
                        (lot.use == Use::Works || block.climate == Quarter::Dry))
                        cap = mix(cap, roofColour(lot, cap), .62);
                    unsigned dressed =
                        elevation.dress(profile, b, area->edges(block.cell), eye - lot.base, quality);
                    if (RoofFrame::isRow(lot)) {
                        int side = block.approach(k);
                        if (!elevation.face(b, area->edges(block.cell), side).retail)
                            dressed |= 32u << side;
                    }
                    apartment(house, lot, b.layer, paint, cap, frame, dist, eye.y - lot.base.y, dist < detailed,
                              dist < middle, quality, &cache.roofDocks, dressed);
                    if (dist < 710.) {
                        auto size = lot.size;
                        house.box(Y * (-.173), {size.x + 3.25, .447, size.z + 3.25}, V(.438, .44, .429),
                                  PavementSlab);
                        Forecourt plan(block, k, area->edges(block.cell));
                        V front = lot.base + plan.outward * (plan.depth * .5);
                        if (dist < 571.) {
                            V lamp = front + plan.outward * 1.24 + Y * (plan.cargo ? 4.17 : 2.73);
                            cache.lights.push_back(floats(lamp - shift));
                        }
                        if (dist < middle) {
                            bool close = dist < detailed;
                            Model entry(draft, front, azimuth(plan.outward));
                            threshold(entry, plan, lot, frame, close, quality);
                            streetElevation(house, lot, b, plan, elevation, area->edges(block.cell), dist,
                                            close, quality, area->lettering, dressed);
                            if (close && plan.shop && plan.front > 7.54)
                                nameplate(entry, {0., 3.148, -1.534}, std::min(6.24, plan.front * .519), .687,
                                          elevation.enamel(),
                                          Signs::address(lot.id, 8, area->lettering, lot.id >> 10));
                            if (close && plan.cargo && plan.front > 8.4 && (lot.id & 3u)) {
                                double y = (lot.id & 512u) ? 4.73 : 5.08;
                                if (y + .379 < height)
                                    nameplate(entry, {0., y, -.24}, std::min(6.81, plan.front * .6), .676,
                                              elevation.enamel(1),
                                              Signs::address(lot.id, 9, area->lettering, 6));
                            }
                            if (b.graded() && std::abs(b.grade()) >= .169)
                                flightOfSteps(entry, EntrySteps(block, k), close);
                            if (plan.cargo && lot.roof.form == RoofSpec::Level &&
                                (eye.y >= lot.base.y + height - 3. ||
                                 reachableRoof(dist, lot.base.y + height - eye.y))) {
                                worksRoof(house, lot, close, quality);
                            }
                            Fixture f;
                            if (dist < 194. && plan.parking != V{}) {
                                V up{};
                                if (plan.park(p, lot.id, f, up)) {
                                    Model car(draft, f.pos, f.quarter * pi * .5);
                                    car.u = unit(up.Cross(car.w));
                                    car.v = up;
                                    car.w = car.u.Cross(up);
                                    parkedCar(cache, car, f);
                                }
                            }
                            if (close && plan.furniture(lot.id, f)) {
                                Model item(draft, lot.base + f.pos, f.quarter * pi * .5);
                                if (f.kind == FixtureKind::Cycle)
                                    cache.bays.push_back(cycleMotor(item.p, azimuth(-item.w)));
                                else
                                    item.stockPart(streetStock[int(f.kind)]);
                            }
                        }
                        if (!plan.cargo && (lot.id & 7u) != 1) {
                            for (int s : {-1, 1}) {
                                if (plan.shop && (lot.id & 3u) == 2 && s < 0)
                                    continue;
                                V pos =
                                    front + plan.outward * 1.39 + plan.side * (s * plan.front * .45) + Y * .068;
                                seededPlant(pos, r, 4.49, 9.56, 6.28, 1, 710.);
                            }
                        }
                    }
                }
                if (dist < middle && area->garden(block.cell))
                    pocketGarden(draft, plant, Pocket(*area, block), dist, dist < std::max(119., detailed),
                                 quality);
                if (block.verge && dist < vergeRange)
                    vergeModel(draft, cache, plant, block, p, eye, *area, dist, middle, quality, detailed);
                if (block.courts && dist < courtsRange) {
                    for (int face : {1, 3})
                        if (block.courts & (1u << face)) {
                            Greenway way(*area, block.cell, face);
                            for (int i = 0; i < Greenway::count; ++i) {
                                double h, tone, turn;
                                int kind;
                                auto v = way.tree(i, h, kind, tone, turn);
                                if (h == 0.)
                                    continue;
                                v.y = earthFloor(v.x, v.z);
                                if (v.y < .2)
                                    continue;
                                plant(v, h, turn, tone, kind, courtsRange);
                                if (quality && dist < detailed && !way.freight &&
                                    ((way.seed >> (i + 3)) & 1u)) {
                                    auto side = v + way.tangent * 1.39;
                                    side.y = earthFloor(side.x, side.z);
                                    if (side.y > .2)
                                        plant(side, .54 + .64 * tone, turn, 1. - tone, 2);
                                }
                            }
                            if (dist < detailed) {
                                auto bench = way.bench();
                                bench.y = earthFloor(bench.x, bench.z);
                                if (bench.y > .2) {
                                    Model seat(draft, bench, azimuth(-way.across * way.benchSide()));
                                    seat.stockPart(StreetBench);
                                }
                            }
                        }
                }
                V centre = p + Y * ((low + high) * .5);
                double bounds = std::hypot(68., .5 * (high - low)) + 8.;
                auto save = [&](int shape) {
                    auto& items = draft[shape];
                    if (items.empty())
                        return;
                    cache.blocks.push_back(
                        {centre, bounds, int(cache.parts.size()), int(items.size()), Shape(shape)});
                    cache.parts.insert(cache.parts.end(), items.begin(), items.end());
                    items.clear();
                };
                save(Box);
                save(Gable);
                save(Hip);
                if (dist < middle) {
                    save(Helio);
                    save(Cable);
                    save(GridMast);
                    save(GardenHoop);
                    save(GardenSlide);
                    save(Tube);
                    save(Bevel);
                    for (int k = RoofTanks; k <= RoofVents; ++k)
                        save(k);
                    if (dist < 194.)
                        for (int k = Apex; k <= CityCarTyre; ++k)
                            save(k);
                    if (dist < detailed || (area->garden(block.cell) && dist < 119.)) {
                        for (int k = StreetBench; k <= StreetBin; ++k)
                            save(k);
                    }
                    for (int k = WindowCooler; k <= WindowPlant; ++k)
                        save(k);
                }
            }
        bounds(cache);
    }
    static void rebase(Scene::Urban& cache, V shift) {
        const F delta = floats(cache.origin - shift);
        for (auto& part : cache.parts)
            part.center += delta;
        for (auto& tree : cache.canopy)
            tree.base += delta;
        for (auto& light : cache.lights)
            light += delta;
        if (cache.yard[7]) {
            cache.yard[0] += delta.x;
            cache.yard[1] += delta.z;
        }
        cache.origin = shift;
        ++cache.serial;
    }
};
} // namespace
void CanopySwap::begin(const std::vector<Plant>& from, V originFrom, const std::vector<Plant>& to, V originTo,
                       double now) {
    reset();
    since = now;
    origin = originTo;
    pairs.reserve(from.size() + to.size());
    size_t capacity = 16;
    while (capacity < 2 * from.size())
        capacity *= 2;
    std::vector<int> table(capacity, -1);
    auto slot = [&](F root) {
        auto x = uint32_t(int(std::round(root.x * 32.f)));
        auto z = uint32_t(int(std::round(root.z * 32.f)));
        uint32_t h = (x * 0x9e3779b9u) ^ (z * 0x85ebca6bu);
        return size_t(h ^ (h >> 16)) & (capacity - 1);
    };
    for (auto a : from) {
        a.base += floats(originFrom - originTo);
        auto h = slot(a.base);
        while (table[h] != -1)
            h = (h + 1) & (capacity - 1);
        table[h] = int(pairs.size());
        pairs.push_back({a, a.kind, -1.f});
    }
    for (auto b : to) {
        bool kept = false;
        for (auto h = slot(b.base); table[h] >= 0; h = (h + 1) & (capacity - 1)) {
            auto& p = pairs[table[h]];
            if (p.newKind >= 0.f || int(p.oldKind) != int(b.kind) || std::abs(p.tree.h - b.h) > .01f ||
                (b.base - p.tree.base).GetSquaredLength() > .0001f)
                continue;
            p.tree = b;
            p.newKind = b.kind;
            kept = true;
            break;
        }
        if (!kept)
            pairs.push_back({b, -1.f, b.kind});
    }
}
bool CanopySwap::append(std::vector<Plant>& out, V eye, V shift, double now) {
    if (since < 0.)
        return false;
    if (now < since || now >= since + duration) {
        reset();
        return false;
    }
    float t = float(smooth((now - since) / duration));
    out.reserve(out.size() + pairs.size());
    F delta = floats(origin - shift);
    for (auto& c : pairs) {
        Plant p = c.tree;
        p.base += delta;
        V d = shift - eye + V(p.base.x, p.base.y + p.h * .5, p.base.z);
        auto fade = [&](float code) {
            if (code < 0.f)
                return 1.f;
            auto q = p;
            q.kind = code;
            return q.lost(d.GetSquaredLength());
        };
        float lost = fade(c.oldKind) * (1.f - t) + fade(c.newKind) * t;
        if (lost >= 1.f)
            continue;
        p.dissolve(lost);
        out.push_back(p);
    }
    return true;
}
void Scene::streets(V eye, int quality, bool stream, double now) {
    constexpr double step = 34., advance = 29., lag = 62.;
    const V shift = moving.origin;
    auto distance = [&](const Urban& c) { return (eye - c.centre).GetSquaredLength(); };
    const bool live = stream && now >= 0.;
    if (live && canopySwap.since >= 0. && now < canopySwap.since + CanopySwap::duration &&
        distance(urban) < lag * lag)
        quality = urban.quality;
    auto retiering = [&] { return live && urban.quality >= 0 && urban.quality != quality; };
    if ((distance(urban) > step * step || retiering()) && cityJob.valid() &&
        cityJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        cityJob.get();
        // An abrupt change of direction, quality, teleport, or rebase
        // can make a finished job obsolete. Never replace newer geometry.
        if (planned->serial == urban.serial && planned->quality == quality &&
            distance(*planned) < step * step && (retiering() || distance(*planned) < distance(urban))) {
            if (retiering())
                canopySwap.begin(urban.canopy, urban.origin, planned->canopy, planned->origin, now);
            std::swap(*planned, urban);
            ++urban.serial;
        }
    }
    const auto d2 = distance(urban);
    if ((urban.quality != quality && !retiering()) || d2 > lag * lag ||
        (!stream && (d2 > step * step || urban.origin != shift))) {
        // First view and discontinuous moves must be complete immediately.
        canopySwap.reset();
        CityBuilder::assemble(urban, eye, shift, quality);
        ++urban.serial;
    } else {
        if (urban.origin != shift)
            CityBuilder::rebase(urban, shift);
        if (stream && (d2 > advance * advance || retiering()) && !cityJob.valid()) {
            if (!planned)
                planned = std::make_unique<Urban>();
            planned->serial = urban.serial;
            auto* destination = planned.get();
            V focus = retiering() || d2 > step * step
                          ? eye
                          : urban.centre + (eye - urban.centre) * (step / std::sqrt(d2));
            cityJob = std::async(std::launch::async, [destination, focus, shift, quality] {
                CityBuilder::assemble(*destination, focus, shift, quality);
            });
        }
    }
    if (!live)
        canopySwap.reset();
    if (!canopySwap.append(plants, eye, shift, now))
        plants.insert(plants.end(), urban.canopy.begin(), urban.canopy.end());
}

void Scene::showBays(const Fleet& fleet) {
    auto& parked = stalls;
    bool rebuild = parked.serial != urban.serial || parked.empty.size() != urban.bays.size();
    if (rebuild)
        parked.empty.resize(urban.bays.size());
    for (size_t k = 0; k < urban.bays.size(); ++k) {
        bool vacant = fleet.has(urban.bays[k].skin.key);
        rebuild |= parked.empty[k] != vacant;
        parked.empty[k] = uint8_t(vacant);
    }
    if (rebuild) {
        parked.serial = urban.serial;
        auto& batch = parked.instances;
        for (auto group : parked.groups)
            batch[group].clear();
        parked.groups.clear();
        batch.origin = moving.origin;
        for (size_t k = 0; k < urban.bays.size(); ++k) {
            if (parked.empty[k])
                continue;
            auto& a = urban.bays[k];
            Model item(batch, a.pos, a.yaw);
            item.u = unit(a.up.Cross(item.w));
            item.v = a.up;
            item.w = item.u.Cross(a.up);
            roadVehicle(item, a.skin, nullptr, 0., 0., false, false, length(a.pos - urban.centre));
        }
        for (int i = 0; i < Count; ++i)
            if (!batch[i].empty())
                parked.groups.push_back(i);
    }
    for (int i : parked.groups) {
        auto& items = parked.instances[i];
        moving[i].insert(moving[i].end(), items.begin(), items.end());
    }
}
void Scene::landingShadow(const Game& g) {
    Model hull(moving, g.ship.pos + Y * g.lunarCabin());
    auto q = g.vessel();
    hull.u = q.turn(X);
    hull.v = q.turn(Y);
    hull.w = q.turn(Z);
    shipShell(hull, g.flight.kit, false, 0., -1, smooth((400. - g.luna.radar.clearance) / 300.));
    jets(hull, g, 0.);
    cradle(hull, g.rack);
    for (const auto& p : g.work.pieces)
        if (p.onboard()) {
            Model a = hull;
            a.p += a.axis(g.rack.deck + p.offset);
            part(a, p, 1., 0.);
        }
}
V RearLens::envelope(MotorSkin skin) {
    // Include both the collision box and the visible coachwork. Some of
    // the shared chassis carry considerably longer estate-car shells.
    V box = skin.size();
    box.z *= .5;
    if (!skin.sealed() || skin.bus()) {
        auto& raw = stock(skin.bus() ? LowFloorBus : coaches[skin.model].body);
        box.z = std::max(box.z, raw.centre.z + raw.span.z * .5);
        box.x = std::max(box.x, raw.span.x);
        box.y = std::max(box.y, raw.centre.y + raw.span.y * .5);
    }
    return box;
}
std::array<Scene::CarPart, 2> Scene::shell(MotorSkin skin) const {
    std::array<CarPart, 2> parts{};
    if (skin.sealed()) {
        Shape body = skin.bus()                          ? LowFloorBus
                     : skin.plant()                      ? EarthMover
                     : skin.body() == MotorSkin::Flatbed ? FlatTruck
                                                         : DonorEV;
        parts[0] = {int(body), moving[body].size()};
    } else {
        const auto& c = coaches[skin.model];
        parts[0] = {int(c.body), moving[c.body].size()};
        parts[1] = {int(c.glass), moving[c.glass].size()};
    }
    return parts;
}
void Scene::noteDamage(const Game& g) {
    if (!g.roadSkin().bicycle() && g.panels[g.coach].peak())
        bent = shell(g.roadSkin());
}
void Scene::noteNearby(MotorSkin skin, const Bodywork& damage, double distance) {
    if (distance >= 55. || skin.bicycle() || !damage.peak())
        return;
    unsigned index = nearbyCount;
    if (index == nearbyDents.size()) {
        index = nearbyDents[0].distance > nearbyDents[1].distance ? 0 : 1;
        if (nearbyDents[index].distance <= distance)
            return;
    } else
        ++nearbyCount;
    nearbyDents[index] = {shell(skin), damage, distance};
}
void Scene::update(const Game& g, bool exterior) {
    contactCars.clear();
    bent = {};
    blinker = {};
    nearbyCount = 0;
    cycle.active = false;
    axles.body = {};
    bareScuttle = {};
    plants.clear();
    // Rebase before converting metres to GPU floats, including at sites
    // on the other side of the Earth.
    auto eye = g.eye();
    moving.origin = g.streaming() ? V(round(eye.x / 4096.) * 4096., 0., round(eye.z / 4096.) * 4096.) : V{};
    for (auto& l : moving)
        l.clear();
    if (g.onRock()) {
        if (g.luna.landed) {
            if (flat(eye, {}) < 500.) {
                Model hull(moving, {0., g.lunarCabin(), 0.}, g.luna.heading);
                shipShell(hull, g.flight.kit, flat(eye, {}) > 80., 0., -1, 1., g.hatch);
                jets(hull, g, 0.);
                surveyor(hull, g);
                cradle(hull, g.rack);
                for (const auto& p : g.work.pieces)
                    if (p.onboard()) {
                        Model a = hull;
                        a.p += a.axis(g.rack.deck + p.offset);
                        part(a, p, flat(eye, {}), 0.);
                    }
            }
            if ((g.mode != Mode::Car || exterior) && flat(eye, g.car.pos) < 270.) {
                Piece buggy;
                buggy.order.product = Rover;
                buggy.size = {2.92, 2.87, 4.27};
                buggy.yaw = g.car.yaw;
                V f = forward(buggy.yaw), x = right(buggy.yaw);
                buggy.pitch = atan2(g.floorAt(g.car.pos + f * 1.23) - g.floorAt(g.car.pos - f * 1.23), 2.46) +
                              g.motion.pitch;
                buggy.bank = atan2(g.floorAt(g.car.pos + x * 1.23) - g.floorAt(g.car.pos - x * 1.23), 2.46) +
                             g.motion.roll;
                Model rover(moving, g.car.pos + Y * (.812 + g.motion.heave));
                part(rover, buggy, flat(g.car.pos, eye), g.wheelSpin, g.wheelAngle, &g.motion, true);
            }
            if (exterior && g.mode == Mode::Foot) {
                Model person(moving, g.body.pos, g.body.yaw);
                explorer(person, g);
            }
        }
        if (eye.y < 112. || g.luna.landed) {
            MoonGround ground(g.luna.anchor, g.luna.mars);
            MoonPatch patch(g.luna.anchor, g.luna.mars);
            V field = patch.cell(eye);
            int i = int(floor(field.x / 8.)), j = int(floor(field.z / 8.));
            V cell(i, 0., j);
            auto& stones = moving[Stone];
            if (g.luna.landed && (g.luna.anchor - rockAnchor).GetSquaredLength() < 1.e-28 &&
                (cell - rockCell).GetSquaredLength() < .01 &&
                (moving.origin - rockBase).GetSquaredLength() < .01 && !moonRocks.empty()) {
                stones.insert(stones.end(), moonRocks.begin(), moonRocks.end());
                return;
            }
            auto firstStone = stones.size();
            for (int y = j - 9; y <= j + 9; y++)
                for (int x = i - 9; x <= i + 9; x++) {
                    Random rng{uint32_t(x) * 0x5187f759u ^ uint32_t(y) * 0xc041e5d1u ^ 5983u};
                    int count = (abs(y - j) < 3 && abs(x - i) < 3) ? 7 : 1;
                    for (int k = 0; k < count; k++) {
                        V p = patch.point({(x + rng.next()) * 8., 0., (y + rng.next()) * 8.});
                        double dist = flat(eye, p);
                        if (dist > 68.)
                            continue;
                        double size = k ? .024 + .119 * rng.next() : .077 + 1.75 * pow(rng.next(), 9.);
                        if (size > .39 && flat(p, {}) < 10.)
                            size = .21;
                        if (dist > 18. && size < .158)
                            continue;
                        p.y = ground.floor(p.x, p.z) - size * .092;
                        Model rock(moving, p, rng.next() * pi);
                        V dimensions{1., rng.range(.51, .87), rng.range(.62, 1.37)};
                        V tint = g.luna.mars ? mix(V(.61, .53, .49), V(1., .665, .444), rng.next())
                                             : V(.98, .946, .918);
                        rock.box({}, dimensions * size, tint * rng.range(.22, .53), Paint, Stone);
                    }
                }
            if (g.luna.landed) {
                rockAnchor = g.luna.anchor;
                rockCell = cell;
                rockBase = moving.origin;
                moonRocks.assign(stones.begin() + std::ptrdiff_t(firstStone), stones.end());
            }
        }
        return;
    }
    if (g.phase != Phase::Ground && g.ship.pos.y > 240)
        return;
    if (g.padStack())
        vehicleView(g);
    const int visiting = !system && g.phase == Phase::Ground ? RangeDeck::near(eye, 1150.) : 0;
    if (visiting || (g.powered() && g.launch.altitude() < 2.)) {
        const int range = visiting ? visiting : g.launch.rangeId;
        const V deck = spaceport(range).deck;
        if (range)
            serviceApron(moving, range, eye);
        Model rig(moving, deck);
        rig.gem({0., -6.62, 0.}, {25., 7.34, 34.}, ink);
        rig.box({0., -3.21, 0.}, {25.5, .73, 34.5}, pewter);
        rig.box({0., -2.815, 0.}, {13., .17, 15.}, black);
        for (int s : {-1, 1}) {
            rig.box({s * 10.4, -2.78, 0.}, {.3, .16, 32.}, amber, Paint);
            for (int i = -1; i <= 1; i += 2) {
                rig.rod({s * 11.8, -2.9, i * 16.1}, {s * 11.8, 1.8, i * 16.1}, .082, white);
                rig.gem({s * 11.8, 1.86, i * 16.1}, {.24, .29, .24}, amber, Light);
                rig.rod({s * 2.85, -2.3, i * 2.2}, {s * 1.88, 2.08, i * 1.47}, .19, pewter);
            }
            for (int j = -6; j <= 6; j++) {
                // Leave a real opening for the gangway on the service side.
                if (range && s > 0 && j == 4)
                    continue;
                V p(s * 12.47, -2.82, j * 2.2);
                rig.rod(p, p + Y * 1.05, .041, ink);
                if (j < 6 && !(range && s > 0 && j == 3))
                    rig.rod(p + Y * 1.05, p + Y * 1.05 + Z * 2.2, .038, amber);
            }
        }
        const auto& k = visiting ? g.flight.kit : g.launch.kit;
        auto mount = rig;
        mount.p -= Y * 2.752;
        mount.v = Y * 1.158;
        mount.stockPart(HoldDown);
        // A scaled launch tower faces the vehicle from the far end of the
        // barge. The hinge follows the selected upper and booster lengths.
        Model tower(moving, deck + V(0., -2.814, -4.291), pi);
        tower.w = -Z * .68;
        tower.u = -X * .832;
        tower.v = Y * ((k.stackHeight(0) + k.stackShift()) * .0207);
        tower.stockPart(PadTower);
        V armPivot = tower.p + tower.axis({.8, 50., 7.});
        double swing = 1.514 * (visiting ? 1. : smooth(g.launch.age / 1.709));
        Model arm(moving, armPivot, pi - swing);
        arm.w *= std::clamp((9.051 - k.body().span.y * .5 - .32) / 4.31, 1.22, 1.692);
        arm.u *= .86;
        arm.v *= .72;
        arm.stockPart(WhiteRoom);
        // Hinged service lights, catwalks, and aviation obstruction beacons.
        for (int s : {-1, 1}) {
            V foot(s * 11.4, -2.8, 12.5);
            rig.gem(foot + Y * .5, {1.42, 1., 1.42}, ink);
            rig.rod(foot, foot + Y * 10.8, .174, pewter);
            rig.rod(foot + Y * .6, foot + V(0., 4.51, -1.2), .079, white);
            V head = foot + Y * 10.8;
            rig.box(head, {1.52, .91, .35}, ink);
            for (int i = -1; i <= 1; i++)
                rig.box(head + V(.489 * i, .054, -.192), {.396, .726, .079},
                        s > 0 ? V(.87, .936, 1.) : V(1., .836, .59), Light);
            for (int i = 0; i < 4; i++) {
                double level = 7. + i * 14.1;
                V rim(s * 2.85, level, -5.41);
                if (flat(eye, deck) < 413.) {
                    // Outriggers tie each light platform back to the tower truss.
                    V root = rim - Z * 5.09;
                    rig.box(rim - Z * 3.1, {1.34, .181, 4.35}, pewter);
                    for (int side : {-1, 1}) {
                        V a = X * (side * .597);
                        rig.rod(root + a - Y * 2.57, rim + a, .119, ink);
                        rig.rod(root + a + Y * .931, rim + a + Y * .931, .053, amber);
                        rig.rod(rim + a, rim + a + Y * .931, .053, pewter);
                    }
                }
                rig.box(rim, {1.89, .19, 2.83}, pewter);
                rig.box(rim + Y * .454, {.621, .45, .381}, ink);
                rig.box(rim + V(-s * .032, .465, .19), {.564, .349, .057}, V(.77, .875, 1.), Light);
                rig.rod(rim + V(0., 0., 1.), rim + V(0., 1.24, 1.), .051, pewter);
                rig.gem(rim + V(0., 1.27, 1.), {.218, .27, .218}, V(1., .068, .014), Light);
            }
        }
        if (flat(eye, deck) < 330.) {
            rig.rod({-8.8, -2.568, -14.}, {-8.8, -2.568, 9.}, .235, pewter);
            rig.rod({-8.8, -2.568, 9.}, {0., -2.568, 9.}, .235, pewter);
            for (int i = 0; i <= 5; i++) {
                V p{-8.8, -2.568, 8.8 - 4.525 * i};
                rig.rod(p + Z * .11, p - Z * .11, .27, amber);
            }
        }
    }
    Model m(moving);
    if ((!system || g.alpine) && !g.work.stripped) {
        auto& ev = g.work.pilot ? g.roadCar : g.car;
        if (flat(ev.pos, eye) < 360.) {
            Model car(moving, ev.pos, ev.yaw);
            bool live = g.mode == Mode::Car && !g.work.pilot;
            if (!g.site() && (!live || exterior)) {
                V up = Y;
                if (live) {
                    V x = right(ev.yaw), f = forward(ev.yaw, g.roadPitch);
                    up = (x * std::cos(g.roadBank) + x.Cross(f) * std::sin(g.roadBank)).Cross(f);
                }
                contactCars.push_back({g.roadSkin(), ev.pos, ev.yaw, up});
            }
            if (!live && g.alpine) {
                V f = -car.w;
                double rise = (g.floorAt(ev.pos + f * 1.38) - g.floorAt(ev.pos - f * 1.38)) / 2.76;
                double camber = (g.floorAt(ev.pos + car.u * .82) - g.floorAt(ev.pos - car.u * .82)) / 1.64;
                car.w = unit(car.w - Y * rise);
                car.v = unit(car.w.Cross(car.u + Y * camber));
                car.u = car.v.Cross(car.w);
            }
            if (!live || exterior || !g.roadSkin().sealed())
                noteDamage(g);
            if (live && !g.cycling() && g.motion.signals.lit())
                blinker = shell(g.roadSkin())[0];
            if (live && exterior && (g.roadSkin().bus() || g.roadSkin().body() == MotorSkin::Flatbed))
                driveAxles(car, axles, shell(g.roadSkin())[0], g);
            if (live && !exterior && !g.sensing() && !g.cycling() && g.roadSkin().body() == 0)
                bareScuttle = shell(g.roadSkin())[0];
            if (live && exterior && g.roadSkin().plant())
                driveBelts(car, axles, shell(g.roadSkin())[0], g);
            // Some one-piece utility meshes have no transparent cabin.
            if (live && g.cycling())
                rideCycle(car, cycle, g, exterior);
            else if (live && !exterior && g.roadSkin().sealed())
                utilityCab(car, g);
            else
                roadVehicle(car, g.roadSkin(), live ? &g : nullptr, g.wheelSpin, live ? g.wheelAngle : 0.,
                            false, live, flat(ev.pos, eye));
            if (live && !exterior && !g.cycling()) {
                if (!g.roadSkin().sealed()) {
                    driverCluster(car, g);
                    stockHands(car, g);
                }
                if (!g.sensing()) {
                    monitorMount(car, g);
                    windscreenRig(car, g);
                }
            }
        }
    }
    if (!system && g.streaming()) {
        for (auto& stored : g.traffic.fleet.rest) {
            auto& a = stored.car;
            double d = length(a.pos - eye);
            noteNearby(a.skin, stored.damage, d);
            if (d < 128.)
                contactCars.push_back(a);
            if (d < 376.) {
                Model agent(moving, a.pos, a.yaw);
                agent.v = a.up;
                agent.w = agent.u.Cross(a.up);
                roadVehicle(agent, a.skin, nullptr, stored.spin, stored.run.steer, stored.run.accel < -.7,
                            stored.run.service != 0, d);
            }
        }
        int first = flat(eye, initial) < 600. ? 0 : Traffic::count;
        for (int k = first; k < g.traffic.total(); ++k) {
            if (!g.traffic.available(k))
                continue;
            auto a = g.traffic.vehicle(k);
            double d = length(a.pos - eye);
            if (d > (k < Traffic::count ? 318. : 378.))
                continue;
            if (d < 128.)
                contactCars.push_back(a);
            Model agent(moving, a.pos, a.yaw);
            agent.v = a.up;
            agent.w = agent.u.Cross(a.up);
            if (d < 55. && !g.traffic.fleet.marks.empty())
                if (auto* damage = g.traffic.fleet.damage(a.skin.key))
                    noteNearby(a.skin, *damage, d);
            roadVehicle(agent, a.skin, nullptr, g.traffic.travel(k) / .344, g.traffic.steer(k),
                        g.traffic.braking(k), true, d);
        }
    }
    if (!system)
        for (int i = 0; i < g.patrol.count; ++i) {
            const auto& unit = g.patrol.units[i];
            V position = unit.position();
            double range = length(position - eye);
            if (range < 116.) {
                Model robot(moving, position, unit.yaw());
                walker(robot, unit, range);
            }
        }
    if (system == 3 && std::abs(eye.x) < 520. && std::abs(eye.z) < 540.) {
        for (const auto& tree : avenue) {
            plants.push_back(tree);
            plants.back().limit(367.);
        }
    }
    if (!system && flat(eye, initial) < 600.) {
        for (const auto& p : avenue)
            if (std::abs(eye.x - p.base.x) < 329. && std::abs(eye.z - p.base.z) < 329.) {
                plants.push_back(p);
                plants.back().limit(321.);
            }
        for (int i = 0; i < int(nodes.size()); i++)
            if (!(g.taken >> i & 1)) {
                if (motorDonor(i) && length(eye - nodes[i].pos) < 128.)
                    contactCars.push_back(salvageMotor(i));
                Model donor(moving, nodes[i].pos + Y * nodes[i].base, nodes[i].yaw);
                wreck(donor, i, length(eye - nodes[i].pos));
            }
        const auto& courier = g.relay;
        V p{1.65 + .99 * courier.u(), 0., -8. - courier.v()};
        if (length(p - eye) < 99.) {
            Model bot(moving, p + Y * .042, courier.yaw());
            porter(bot, courier.mode() != Relay::Manual || courier.connected);
            if (courier.connected && (courier.automatic || courier.mode() == Relay::Manual)) {
                std::array<int, Relay::cells> path;
                int count = courier.path(path);
                V a{1.65 + .99 * courier.x, .066, -8. - courier.z};
                for (int i = 0; i < count; ++i) {
                    V b{1.65 + .99 * (path[i] % 4), .066, -8. - path[i] / 4};
                    V d = b - a;
                    m.box((a + b) * .5, {.04 + .58 * std::abs(d.x), .012, .04 + .58 * std::abs(d.z)}, pewter,
                          Light);
                    a = b;
                }
            }
            m.box({1.65 + .99 * courier.tx, .063, -8. - courier.tz}, {.66, .03, .66}, mint, Light);
        }
        for (const auto& v : g.ferries().ships) {
            Model ferry(moving, v.centre);
            ferry.u = v.x;
            ferry.v = v.y;
            ferry.w = v.z;
            ferry.box({0., 1.769617, .183087}, {4.382596, 4.474766, 9.92082}, V(1.), RoadCoat, Shuttle);
            ferry.stockPart(WamFloats);
            const double metres = length(eye - v.centre);
            if (metres < 165.) {
                const double turn = v.rudder();
                for (int s : {-1, 1}) {
                    Model foot = ferry;
                    foot.p = v.toWorld(v.bracket(s));
                    if (metres < 52.)
                        foot.stockPart(MotorClamp);
                    foot.u = ferry.axis(right(turn));
                    foot.w = ferry.axis(-forward(turn));
                    foot.stockPart(Outboard);
                    if (metres < 32.) {
                        Model prop = foot;
                        prop.p = v.toWorld(v.screw(s));
                        double angle = v.shaft * s;
                        prop.u = foot.u * cos(angle) + foot.v * sin(angle);
                        prop.v = foot.v * cos(angle) - foot.u * sin(angle);
                        prop.stockPart(Screw);
                    }
                }
            }
            if (flat(v.centre, eye) < 190.) {
                for (int s : {-1, 1}) {
                    ferry.box({s * 1.794, 2.815, -.65}, {.046, .036, 3.762}, cyan, Light);
                    ferry.box({s * 1.532, 3.118, -1.2}, {.159, .066, .151}, s > 0 ? mint : red, Light);
                    ferry.box({s * .899, 1.07, -3.309}, {.44, .082, .037}, V(.917, .957, 1.), Light);
                    ferry.box({s * .58, .764, 4.29}, {.067, .035, .534}, amber, Light);
                }
            }
        }
        RailLine train = RailLine::at(g.earth);
        if (flat({train.x, 0., -81.}, eye) < 630.) {
            for (int sign : {-1, 1}) {
                V p{train.x + sign * 10.174, 8.24, -81.};
                Model unit(moving, p, sign * pi * .5);
                unit.stockPart(RailPower);
                if (sign == 1)
                    unit.stockPart(RailCoach);
                // Only the near wheels need independent angular motion.
                auto& ax = stock(RailAxle);
                bool close = flat(p, eye) < 92.;
                double a = close ? -sign * train.x / .458 : 0.;
                V up(0., cos(a), sin(a)), back = X.Cross(up);
                for (double z : {-15.45, -12.45, -4.25, -1.25, 2.3, 4.8, 15.6, 18.1}) {
                    if (z > 0. && sign < 0)
                        break;
                    V pos{0., 1.096, z};
                    if (close || flat(unit.p + unit.axis(pos), eye) < 186.)
                        unit.put(pos, X * ax.span.x, up * ax.span.y, back * ax.span.z, V(1.), Finish, RailAxle);
                }
                if (close)
                    for (int s : {-1, 1}) {
                        unit.box({s * .713, 2.187, -18.23}, {.36, .08, .078},
                                 train.speed * sign >= 0. ? white : red, Light);
                    }
            }
        }
    }
    if (system != 3 && g.phase == Phase::Ground && g.stage >= 3 && flat(eye, g.pad()) < 500.) {
        Model hull(moving, g.pad(), g.system ? g.approach.yaw : 0.);
        if (g.system == 1 && g.wash.free) {
            hull.u = g.wash.pose.turn(X);
            hull.v = g.wash.pose.turn(Y);
            hull.w = g.wash.pose.turn(Z);
            hull.p += (Y - hull.v) * g.lunarCabin();
        }
        if (g.outpost() && g.pad().y < -1.99) {
            V p = g.pad();
            double tilt = (g.waterAt(p + X * 1.83) - g.waterAt(p - X * 1.83)) / 3.66;
            double pitch = (g.waterAt(p + Z * 2.3) - g.waterAt(p - Z * 2.3)) / 4.6;
            hull.p.y += .87 * (g.waterAt(p) + 2.) - .21;
            hull.u = unit(X + Y * tilt);
            hull.v = unit((Z + Y * pitch).Cross(hull.u));
            hull.w = hull.u.Cross(hull.v);
        }
        for (const auto& p : g.work.pieces)
            if (p.onboard() && p.site == system && length(p.p - eye) < 228.) {
                Model obj = hull;
                obj.p += obj.axis(g.rack.deck + V(0., g.lunarCabin(), -.094) + p.offset);
                part(obj, p, length(p.p - eye), 0.);
            }
        if (g.stage < 5)
            craft(hull, g.stage);
        else {
            hull.p += hull.axis({0, g.flight.kit.body().span.y * .5 + .04, -.094});
            shipShell(hull, g.flight.kit, flat(eye, g.pad()) > 64., 0., -1, 1., g.hatch);
            surveyor(hull, g);
            cradle(hull, g.rack);
        }
    }
    for (auto& p : g.work.pieces) {
        if (p.onboard() || p.site != system ||
            (!exterior && g.work.pilot && p.base >= 0 && g.work.pieces[p.base].id == g.work.pilot))
            continue;
        double d = length(p.p - eye);
        if (d > 228. || d > 300. * length(p.size))
            continue;
        Model obj(moving, p.p);
        part(obj, p, d, p.id == g.work.pilot ? g.wheelSpin : 0., p.id == g.work.pilot ? g.wheelAngle : 0.,
             p.id == g.work.pilot ? &g.motion : nullptr);
        if (p.id == g.work.skipper) {
            if (exterior)
                explorer(obj, g);
            else
                for (int k : {-1, 1}) {
                    V hand = grip(k, p.drive.vane);
                    obj.gem(hand, {.129, .1, .119}, pewter);
                    obj.rod(hand + Z * .044, {k * .415, .67, .183}, .081, white);
                    obj.rod(hand + Z * .105 + Y * .03, hand + Z * .16 + Y * .064, .083, amber);
                }
        }
    }
    if (!exterior && g.mode == Mode::Foot && g.swim.wet > .25 && system < 2) {
        // Arms remain in world coordinates, crossing the actual waterline.
        Model swim(moving, g.eye(), g.body.yaw);
        for (int sign : {-1, 1}) {
            double a = g.helm + (sign > 0 ? pi : 0.);
            double stroke = .5 + .5 * sin(a);
            double near = smooth((g.swim.wet - .25) / .46);
            V elbow(sign * (.361 + .055 * cos(a)), -.327 + .111 * sin(a) - .34 * (1. - near),
                    -.19 - .177 * stroke);
            V hand = elbow + unit(V(sign * (-.166 + .201 * cos(a)), .117 + .151 * cos(a), -.336)) * .342;
            swim.rod(V(.252 * sign, -.26, .095), elbow, .091, white);
            swim.box(elbow, V(.175), ink, Metal, Ball);
            swim.rod(elbow, hand, .071, white);
            swim.rod(mix(elbow, hand, .57), mix(elbow, hand, .78), .081, amber);
            swim.rod(mix(elbow, hand, .81), hand, .076, ink);
            swim.gem(hand - Z * .044, {.146, .095, .177}, pewter);
            swim.gem(hand + V(-sign * .068, 0., -.101), {.068, .074, .095}, ink);
            for (int j = 0; j < 4; j++)
                swim.gem(hand + V(sign * (j * .034 - .045), -.015, -.157 + .012 * abs(1 - j)),
                         {.031, .064, .128}, black);
            swim.gem(hand + V(.0, .051, -.036), {.077, .01, .066}, white);
        }
    }
    if ((exterior && g.mode == Mode::Foot) || g.mode == Mode::Drone ||
        (g.mode == Mode::Car && flat(g.car.pos, g.body.pos) > 1.6)) {
        Model person(moving, g.body.pos, g.body.yaw);
        if (length(g.body.pos - eye) < 86.)
            explorer(person, g);
    }
    if ((exterior && g.mode == Mode::Drone) || (g.paired() && !g.airborneCamera())) {
        Model flyer(moving, g.drone.pos, g.drone.yaw);
        auto& q = g.quad;
        if (q.live) {
            flyer.u = q.q.turn(X);
            flyer.v = q.top();
            flyer.w = -q.nose();
        }
        droneView(flyer, g.proper, q, q.live);
    }
}
double Scene::exhibit(const Game& g, int id, Order a, const std::vector<Piece>& assembly, const Loadout* choice,
                      int focus, V& centre, const MotorSkin* garage) {
    bent = {};
    nearbyCount = 0;
    cycle.active = false;
    axles.body = {};
    bareScuttle = {};
    moving.origin = {};
    for (auto& v : moving)
        v.clear();
    Model m(moving);
    if (garage) {
        if (focus >= MotorSkin::Count && focus < Game::garageCount) {
            Quad q;
            q.type = Quad::Platform(focus - MotorSkin::Count);
            droneView(m, .0115, q);
        } else
            roadVehicle(m, *garage, nullptr, 0., 0., false, true, 0.);
    } else if (g.factory && id == scanHull && !choice && focus >= 0) {
        if (focus == 0)
            courierEV(m, nullptr, 0., 0., coachPaint(g.coach), false, true, g.coach, 0.);
        else if (focus == 1)
            droneView(m, .0115, g.quad);
        else if (focus < 4)
            craft(m, focus + 1);
        else
            shipShell(m, g.flight.kit, false, 0., focus == 5 ? 1 : -1, 1.);
    } else if (choice && (focus == 3 || focus == 4))
        launchStack(m, *choice, 0, 0., focus);
    else if (id == scanHull)
        shipShell(m, choice ? *choice : g.flight.kit, false, 0., focus, 0., focus == 6 ? 1. : 0.);
    else if (id == scanEV) {
        noteDamage(g);
        roadVehicle(m, g.roadSkin(), nullptr, 0., 0., false, true, 0.);
    } else if (id <= scanDonor && id > scanDonor - int(nodes.size()))
        wreck(m, scanDonor - id);
    else if (!assembly.empty()) {
        if (assembly.front().onboard()) {
            Model hull = m;
            auto rack = g.rackFor(assembly);
            hull.p = -rack.deck;
            shipShell(hull, g.flight.kit, false, 0., -1, 0., rack.inside ? 1. : 0.);
            cradle(hull, rack);
        }
        for (auto& p : assembly) {
            Model item(moving, p.p);
            part(item, p, 0., .15);
        }
    } else {
        Piece p;
        p.order = a;
        p.size = mountSize(g.work.recipe(a).size, a.face);
        part(m, p, 0., .15);
    }
    F lo(1.e9f), hi(-1.e9f);
    for (auto& l : moving)
        for (auto& p : l) {
            for (int k = 0; k < 3; ++k) {
                float d = .5f * (std::abs(p.x[k]) + std::abs(p.y[k]) + std::abs(p.z[k]));
                lo[k] = std::min(lo[k], p.center[k] - d);
                hi[k] = std::max(hi[k], p.center[k] + d);
            }
        }
    float span = std::max(.000001f, (hi - lo).GetLength());
    F centreF = (lo + hi) * .5f;
    centre = {centreF.x, centreF.y, centreF.z};
    for (auto& l : moving)
        for (auto& p : l) {
            p.center = (p.center - (hi + lo) * .5f) / span;
            p.x /= span;
            p.y /= span;
            p.z /= span;
        }
    return span;
}
// The vehicle and any cargo use their actual metre dimensions. They share
// the hull frame even while the observer orbits the stack with the mouse.
void Scene::vehicleView(const Game& g) {
    // On the pad use the same metric depth and world geometry as the
    // ground. The tower and train can occlude the rocket and its reflection.
    const bool placed = g.padStack();
    if (!placed) {
        bent = {};
        nearbyCount = 0;
        cycle.active = false;
        axles.body = {};
        bareScuttle = {};
        moving.origin = {};
        for (auto& a : moving)
            a.clear();
    }
    auto view = g.trackingView();
    auto q = g.vessel();
    auto cam = [&](V local) {
        V p = q.turn(local);
        return V(p.Dot(view.x), p.Dot(view.y), -p.Dot(view.z));
    };
    Model m(moving, V(0., view.rise, -view.distance) - cam(Z) * view.offset - cam(view.focus));
    m.u = cam(X);
    m.v = cam(Y);
    m.w = cam(Z);
    if (placed) {
        m.u = q.turn(X);
        m.v = q.turn(Y);
        m.w = q.turn(Z);
        m.p = g.ship.pos - m.w * g.launch.kit.stackHeight(g.launch.level);
    }
    auto hull = [&](Model& h) {
        shipShell(h, g.flight.kit, view.distance > 89., g.flight.burn, -1,
                  g.onThrusters() ? smooth((400. - g.luna.radar.clearance) / 300.)
                  : g.entering()  ? smooth((480. - g.descent.clearance) / 357.)
                                  : 0.,
                  g.hatch);
        if (g.onThrusters())
            jets(h, g, g.luna.nozzle);
        cradle(h, g.rack);
        for (auto& p : g.work.pieces)
            if (p.onboard()) {
                Model a = h;
                a.p += a.axis(g.rack.deck + p.offset);
                part(a, p, 1., 0.);
            }
    };
    if (g.entering())
        m.p -= m.axis(q.local(Y)) * (10. * g.descent.canopy);
    Model crew = m;
    if (g.powered()) {
        const double shift = g.flight.kit.stackShift();
        crew.p -= m.w * shift;
        if (shift > .01)
            m.rod(Z * 1.962, Z * 3.151, 1.391, ink);
    }
    hull(crew);
    if (g.phase == Phase::Space || g.landingRock())
        surveyor(crew, g);
    if (g.entering() && g.descent.canopy > .002) {
        // Each of the three reefing canopies shares one curved cloth panel.
        // Cords use the same edge points as the opening hem.
        double opened = g.descent.canopy, span = smooth(opened);
        V vertical = q.local(Y), base = vertical * (24. * smooth(opened * 3.4) + 2.);
        Model cloth = m;
        for (int i = 0; i < 3; ++i) {
            double bearing = 2. * pi * i / 3. + .22 + .017 * sin(g.proper * .32);
            V split = q.local(right(bearing)), tangent = split.Cross(vertical);
            V up = unit(vertical + split * (span * .34));
            V radial = up.Cross(tangent);
            V pivot =
                base + split * (.96 + span * 14.24) + vertical * (i == 0 ? .85 : .24 * sin(g.proper * 1.8 + i));
            double size = (.73 + span * 11.6) * smooth(opened * 5.);
            double depth = (3.2 + span * 5.68) * smooth(opened * 6.);
            for (int k = 0; k < 24; ++k) {
                double phi = 2. * pi * k / 24.;
                V a = radial * cos(phi) + tangent * sin(phi);
                V b = tangent * cos(phi) - radial * sin(phi);
                V color = k % 8 < 3 ? V(.982, .17, .04) : k % 8 == 3 ? V(.996, .52, .14) : V(.96, .946, .827);
                cloth.put(pivot, a * size, up * depth, b * size, color, Paint, Gore);
                V line = vertical * 1.14 + split * .94;
                if (k % 2 == 0)
                    cloth.rod(line, pivot + a * size, .024, white, Paint, Box);
            }
        }
    }
    if (!g.powered())
        return;
    launchStack(m, g.launch.kit, g.launch.level, g.launch.since, -1, &g.launch);
}
// Cockpit coordinates are camera-relative, with x/y scaled by the view frustum.
void Scene::console(const Game& g, int width, int height) {
    bent = {};
    nearbyCount = 0;
    cycle.active = false;
    axles.body = {};
    bareScuttle = {};
    moving.origin = {};
    for (auto& a : moving)
        a.clear();
    double exitView = g.phase == Phase::Descending ? smooth((g.duration - 5.01) / .86) : 0.;
    Model m(moving, {0, 0, exitView * 1.45});
    bool car = g.mode == Mode::Car;
    if (car) {
        V x = right(g.panSurface), z = forward(g.panSurface, g.tiltSurface);
        V y = x.Cross(z);
        auto adapt = [&](V a) { return V(a.Dot(x), a.Dot(y), -a.Dot(z)); };
        m.u = adapt(X);
        m.v = adapt(Y);
        m.w = adapt(Z);
    }
    if (g.atPanel()) {
        // Cockpit axes follow the same head pitch as the viewport above them.
        double angle = atan(tan(DeckPlate::pitch) / tan(35. * pi / 180.));
        m.v = V(0., cos(angle), sin(angle));
        m.w = V(0., -sin(angle), cos(angle));
    }
    V trim = car ? blue : g.boost ? amber : pewter;
    m.gem({0, -1.08, -1.05}, {2.9, .36, .36}, black, Cabinet);
    m.gem({0, -.968, -1.1}, {.77, .217, .24}, ink, Cabinet);
    m.gem({0, -.889, -1.04}, {.64, .175, .17}, black, Cabinet);
    V trimDark(.117, .162, .202), steel(.318, .383, .441);
    if (car) {
        // Road wheel position drives the yoke including its rate limit.
        double angle = -g.wheelAngle * 2.65;
        m.gem({0., -.816, -1.31}, {.661, .217, .327}, ink, Cabinet);
        m.gem({0., -.763, -1.165}, {.523, .156, .079}, black, Cabinet);
        for (int k : {-1, 1}) {
            m.gem({k * .519, -.766, -1.132}, {.272, .296, .167}, trimDark, Cabinet);
            m.box({k * .519, -.748, -1.045}, {.241, .222, .017}, V(.019, .087, .106), Instrument);
            m.rod({k * .728, -.816, -1.113}, {k * 1.07, -.64, -1.04}, .055, steel, Cabinet, Box);
            m.box({k * .512, -.682, -1.235}, {.31, .016, .018}, k > 0 ? cyan : amber, Light);
            for (int i = 0; i < 3; ++i) {
                auto p = V(k * (.706 + i * .051), -.736, -1.01);
                m.gem(p, {.047, .062, .037}, black, Cabinet);
                m.box(p + Z * .024, {.019, .009, .008}, cyan, Light);
            }
        }
        Model yoke = m;
        yoke.p = m.axis({0., -.61, -.687});
        yoke.u = m.axis(V(.564 * cos(angle), sin(angle), 0.));
        yoke.v = m.axis(V(-.564 * sin(angle), cos(angle), 0.));
        yoke.gem({}, {.276, .131, .081}, trimDark, Cabinet);
        yoke.gem({0., 0., .041}, {.218, .104, .039}, black, Cabinet);
        yoke.box({0., .023, .061}, {.071, .008, .006}, cyan, Light);
        for (int k : {-1, 1}) {
            V root(k * .081, .0, .0), end(k * .241, .031, 0.);
            yoke.rod(root, end, .036, steel, Cabinet, Box);
            yoke.rod(root + Y * .021 + Z * .034, end + Y * .021 + Z * .034, .005, cyan, Light, Box);
            for (int j = 0; j < 10; ++j) {
                auto curve = [&](int i) {
                    double a = -.937 + i * .167;
                    return V(k * .256 * cos(a), .249 * sin(a), -.069 * sin(a));
                };
                yoke.rod(curve(j), curve(j + 1), .024, j == 8 ? amber : ink, Cabinet);
            }
            yoke.gem({k * .177, .011, .043}, {.078, .079, .041}, black, Cabinet);
            yoke.rod({k * .174, .019, .066}, {k * .174, .019, .074}, .023, pewter, Cabinet);
        }
    }
    if (!car) {
        // Recessed dashboard, keel line and individually lit thrust segments.
        double power = g.engineSetting();
        m.gem({0, -.782, -1.08}, {.608, .022, .149}, trimDark, Cabinet);
        m.box({0, -.769, -1.097}, {.537, .009, .061}, V(.011, .034, .049), Cabinet);
        for (int j = 0; j < 29; ++j) {
            auto c = j < 1 + power * 28 ? (j > 24 ? amber : cyan) : V(.062, .173, .201);
            m.box({(j - 14) * .0179, -.763, -1.097}, {.012, .002, .018}, c, Light);
        }
        m.box({0, -.923, -.944}, {.397, .003, .008}, mint * .61, Light);
    }
    for (int s : {-1, 1}) {
        V a(s * .71, -.99, -1.09), b(s * .428, -.835, -1.06);
        m.rod(a, b, .093, pewter, Cabinet, Box);
        m.rod(a + Y * .086, b + Y * .078, .011, trim, Cabinet, Box);
        m.gem({s * .894, -.979, -1.1}, {.67, .32, .24}, ink, Cabinet);
        for (int i = 0; i < 6; i++) {
            m.box({s * (.648 + .04 * i), -.829, -1.107}, {.018, .009, .06}, i < 3 ? cyan : pewter, Light);
        }
        if (!car) {
            V x(s * 1.11, -.93, -1.2), y(s * 1.32, .42, -1.18), z(s * .74, 1.25, -1.2);
            m.rod(x, y, .087, ink, Cabinet, Box);
            m.rod(y, z, .073, ink, Cabinet, Box);
            m.rod(x - X * (s * .093), y - X * (s * .093), .012, trim, Cabinet, Box);
            m.rod(y - X * (s * .093), z - X * (s * .093), .011, pewter, Cabinet, Box);
            // Retainers and inset indicator strips move with the pressure hull.
            for (int j = 0; j < 2; ++j) {
                V p = (j ? y : x) - X * (s * .066), q = (j ? z : y) - X * (s * .066);
                m.rod(p, q, .008, steel, Cabinet, Box);
                for (double u : {.13, .38, .64, .88}) {
                    V c = mix(p, q, u);
                    m.gem(c, {.039, .042, .056}, trimDark, Cabinet);
                    m.box(c + Z * .030, {.015, .014, .002}, steel, Cabinet);
                }
                double phase = j ? .63 : .26;
                m.rod(mix(p, q, phase) + Z * .013, mix(p, q, phase + .119) + Z * .013, .0029, cyan * .81, Light,
                      Box);
            }
            m.rod({s * .878, -.84, -1.088}, {s * .813, -.475, -1.082}, .053, trimDark, Cabinet, Box);
            m.rod({s * .92, -.85, -1.065}, {s * .848, -.491, -1.037}, .008, steel, Cabinet, Box);
            m.rod({s * 1.16, -.417, -1.189}, {s * .895, -.444, -1.097}, .026, trimDark, Cabinet, Box);
            m.gem({s * .828, -.553, -1.072}, {.119, .068, .081}, steel, Cabinet);
            m.box({s * .80, -.448, -1.015}, {.319, .189, .164}, V(1.), Cabinet, FlightPanel);
            m.box({s * .80, -.436, -.943}, {.17, .093, .004}, V(.037, .123, .17), Instrument);
            double handle = g.engineSetting();
            m.box({s * .506, -.798, -.985 - .072 * handle}, {.151, .179, .23}, V(.84), Cabinet, ThrustHandle);
            m.rod({s * .771, -.933, -.887}, {s * .627, -.756, -.989}, .062, black, Cabinet, Box);
            m.rod({s * .763, -.912, -.866}, {s * .625, -.721, -.98}, .007, steel, Cabinet, Box);
            for (int j = 0; j < 9; ++j) {
                V p(s * (.407 + .027 * j), -.826 - .009 * j, -1.143);
                m.box(p, {.012, .012, .112}, trimDark, Cabinet);
            }
        } else {
            m.rod({s * 1.22, -.93, -1.16}, {s * .97, 1.21, -1.13}, .048, ink, Cabinet, Box);
            m.rod({s * 1.159, -.93, -1.16}, {s * .92, 1.21, -1.13}, .009, pewter, Cabinet, Box);
        }
    }
    if (g.atPanel()) {
        double scale = std::min(height / 720., width / 1160.);
        double w = width / scale, h = height / scale;
        // Work in projected pixels at each depth so the handle and its
        // click region agree even on a 4:3 or ultrawide display.
        auto plate = [&](double x, double y, double z, double sx, double sy, double sz, V tint,
                         Shape shape = Bevel, Material mat = Cabinet) {
            V p((2. * x - DeckPlate::width) * z / w, (1. - 2. * (DeckPlate::top(h) + y) / h) * z, -z - sz * .5);
            Model f(moving, p);
            f.box({}, {2. * sx * z / w, 2. * sy * z / h, sz}, tint, mat, shape);
        };
        // The lower bezel encloses the switches and connects the three
        // panels to the pedestal under both wide and narrow canopies.
        plate(524., 555., .742, 958., 448., .22, black);
        plate(524., 416., .632, 1102., 89., .13, ink);
        plate(524., 417., .605, 1066., 59., .091, black);
        for (double x : {-15., 1063.}) {
            plate(x, 417., .595, 11., 35., .014, steel);
            plate(x, 417., .588, 5., 14., .009, amber, Box, Light);
        }
        plate(524, 196, .651, 1160, 456, .133, trimDark);
        plate(524, 182, .596, 1124, 415, .083, black);
        for (double x : {159., 511., 878.}) {
            double span = x == 159. ? 318. : x == 511. ? 356. : 340.;
            plate(x, 182, .565, span + 16., 391., .054, steel);
            plate(x, 182, .563, span + 11., 383., .037, ink);
            plate(x, 182, .557, span, 364., .019, black, Box);
            for (int side : {-1, 1})
                for (double t : {-8., 372.}) {
                    double at = x + side * (span * .5 - 14.);
                    plate(at, t, .554, 8., 8., .012, pewter);
                    plate(at, t, .552, 4., 1.6, .004, black, Box);
                }
            plate(x, -8., .553, 52., 2., .004, cyan, Box, Light);
        }
        plate(49., 179., .547, 39., 222., .019, trimDark);
        plate(49., 179., .542, 14., 206., .019, black);
        double handle = 270. - g.engineSetting() * 182.;
        plate(49., handle, .491, 68., 36., .054, black);
        plate(49., handle, .485, 60., 29., .039, steel);
        plate(49., handle, .482, 56., 23., .006, ink);
        for (int i = -2; i <= 2; i++)
            plate(49., handle + i * 4., .48, 44., 1.5, .002, i ? pewter : amber, Box, i ? Cabinet : Light);
    }
}
std::array<std::vector<Vertex>, Count> meshes() {
    std::array<std::vector<Vertex>, Count> out;
    for (int k = 0; k < Sedan; k++) {
        auto tri = [&](V a, V b, V c) {
            V n = unit((b - a).Cross(c - a));
            if (n.Dot(a) < 0) {
                n = -n;
                std::swap(b, c);
            }
            for (V p : {a, b, c})
                out[k].push_back({floats(p), floats(n)});
        };
        auto quad = [&](V a, V b, V c, V d) {
            tri(a, b, c);
            tri(a, c, d);
        };
        if (k == Sleeve) {
            cockpitSleeve(out[k]);
        } else if (k == LeftGrip || k == RightGrip) {
            cockpitGlove(out[k], k == LeftGrip ? -1 : 1);
        } else if (k == Canister) {
            // One instanced shell instead of five overlapping closed drums.
            // The hard, recessed end caps have an independent face normal.
            constexpr int sides = 16;
            V r[sides];
            for (int j = 0; j < sides; ++j)
                r[j] = V(cos(2. * pi * j / sides), sin(2. * pi * j / sides), 0.);
            auto emit = [&](int j, double z, double radius, double tilt) {
                V d = r[j % sides];
                V p = d * radius + Z * z;
                V n = unit(d * (1. - std::abs(tilt)) + Z * tilt);
                out[k].push_back({floats(p), floats(n)});
            };
            for (int j = 0; j < sides; ++j) {
                auto band = [&](double z1, double r1, double n1, double z2, double r2, double n2) {
                    emit(j, z1, r1, n1);
                    emit(j + 1, z1, r1, n1);
                    emit(j + 1, z2, r2, n2);
                    emit(j, z1, r1, n1);
                    emit(j + 1, z2, r2, n2);
                    emit(j, z2, r2, n2);
                };
                band(-.5, .407, -1., -.479, .476, -.48);
                band(-.479, .476, -.48, -.435, .5, 0.);
                band(-.435, .5, 0., .435, .5, 0.);
                band(.435, .5, 0., .479, .476, .48);
                band(.479, .476, .48, .5, .407, 1.);
                for (int sign : {-1, 1}) {
                    int a = sign > 0 ? j : j + 1, b = sign > 0 ? j + 1 : j;
                    emit(a, .5 * sign, .407, sign);
                    emit(b, .5 * sign, .407, sign);
                    emit(j, .5 * sign, 0., sign);
                }
            }
        } else if (k == Basalt) {
            // A closed shelf with eroded vertical joints and two unequal
            // benches. Tilt and depth vary across the existing instances.
            // All meridians share positions to avoid light leaks.
            constexpr int sides = 18;
            V rim[sides][5];
            for (int j = 0; j < sides; ++j) {
                double a = 2 * pi * j / sides;
                V radial = right(a);
                double fault = sin(3. * a - .78) * .44 + sin(7. * a + .43) * .31 + .25 * sin(11. * a);
                double joint = .5 + .5 * cos(7. * a + .41);
                double h = .36 + .051 * cos(2. * a) + fault * .104 + .026 * joint;
                double toe = .471 + .032 * fault;
                double shelf = .354 + .059 * fault + .024 * joint;
                V bias = X * .088 - Z * .036;
                rim[j][0] = radial * (toe * .76) - Y * .46;
                rim[j][1] = radial * toe + Y * (-.132 + .064 * fault);
                rim[j][2] = radial * (toe - .048 - .025 * joint) + Y * (.096 + fault * .073) + bias * .36;
                rim[j][3] = radial * shelf + Y * (h - .066 - .082 * joint) + bias * .58;
                rim[j][4] = radial * (shelf * .69) + bias + Y * h;
            }
            auto facet = [&](V a, V b, V c) {
                V normal = unit((b - a).Cross(c - a));
                for (auto p : {a, b, c}) {
                    V soft = unit(normal * .68 + unit(p) * .32);
                    out[k].push_back({floats(p), floats(soft)});
                }
            };
            for (int j = 0; j < sides; ++j) {
                V *a = rim[j], *b = rim[(j + 1) % sides];
                for (int s = 0; s < 4; ++s) {
                    facet(a[s], a[s + 1], b[s + 1]);
                    facet(a[s], b[s + 1], b[s]);
                }
                facet(a[4], {.14, .478, -.061}, b[4]);
                facet(a[0], b[0], -Y * .5);
            }
        } else if (k == Cable) {
            // A shared strip. Only the chord, transverse diameter and sag
            // differ between spans. No per-frame construction or upload.
            constexpr int pieces = 16;
            auto end = [&](int n, double side) {
                double t = double(n) / pieces;
                out[k].push_back({floats({t - .5, -4. * t * (1. - t), side}), floats(Y)});
            };
            for (int i = 0; i < pieces; ++i) {
                end(i, -.5);
                end(i + 1, -.5);
                end(i + 1, .5);
                end(i, -.5);
                end(i + 1, .5);
                end(i, .5);
            }
        } else if (k == Gable || k == Hip) {
            const double ridge = k == Hip ? .25 : .5;
            for (double s : {-1., 1.}) {
                tri({s * .5, -.5, -.5}, {s * ridge, .5, 0.}, {s * .5, -.5, .5});
                quad({-.5, -.5, s * .5}, {.5, -.5, s * .5}, {ridge, .5, 0.}, {-ridge, .5, 0.});
            }
            quad({-.5, -.5, -.5}, {-.5, -.5, .5}, {.5, -.5, .5}, {.5, -.5, -.5});
        } else if (k == Box || k == Bevel) {
            double b = k == Box ? .5 : .411;
            for (int j = 0; j < 3; j++) {
                V a = j == 0 ? X : j == 1 ? Y : Z, v = j == 0 ? Y : j == 1 ? Z : X, w = a.Cross(v);
                for (double s : {-1., 1.}) {
                    V p = a * .5 * s;
                    quad(p + v * b + w * b, p - v * b + w * b, p - v * b - w * b, p + v * b - w * b);
                    if (k == Bevel)
                        for (double r : {-1., 1.}) {
                            V c = p + v * b * r, d = a * b * s + v * .5 * r;
                            quad(c + w * b, c - w * b, d - w * b, d + w * b);
                        }
                }
            }
            if (k == Bevel)
                for (double i : {-1., 1.})
                    for (double j : {-1., 1.})
                        for (double h : {-1., 1.})
                            tri({i * .5, j * b, h * b}, {i * b, j * .5, h * b}, {i * b, j * b, h * .5});
        } else if (k == Ball) {
            auto node = [](int i, int j) {
                double angle = 2. * pi * i / 16., a = pi * (j / 10. - .5);
                return (right(angle) * cos(a) + Y * sin(a)) * .5;
            };
            for (int i = 0; i < 16; ++i)
                for (int j = 0; j < 10; ++j) {
                    auto first = out[k].size();
                    if (j > 0)
                        tri(node(i, j), node(i + 1, j), node(i + 1, j + 1));
                    if (j < 9)
                        tri(node(i, j), node(i + 1, j + 1), node(i, j + 1));
                    for (auto end = out[k].size(); first < end; ++first)
                        out[k][first].n = out[k][first].p * 2.f;
                }
        } else if (k == BrakePanel) {
            // The two faces and the return lip are in one small shared VBO.
            auto point = [](int i, int j) {
                constexpr double r[] = {.225, .252, .276, .52,  .763, .935, .984, 1.,
                                        .994, .969, .922, .755, .515, .27,  .242, .225};
                constexpr double y[] = {.009, .079, .087, .318, .606, .878,  .947,  .872,
                                        .771, .732, .741, .472, .199, -.049, -.054, .009};
                double a = i * pi / 48.;
                double sag = (i == 0 || i == 3) ? 0. : .023;
                return V(r[j] * cos(a), y[j] + sag, r[j] * sin(a));
            };
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 15; j++) {
                    V a = point(i, j), b = point(i + 1, j), c = point(i + 1, j + 1), d = point(i, j + 1);
                    V n = unit((b - a).Cross(d - a));
                    for (auto p : {a, b, c, a, c, d})
                        out[k].push_back({floats(p), floats(n)});
                }
        } else if (k == Gore) {
            // Open central vent, three subdivisions per gore and double-sided
            // fabric. No cloth simulation outside the visible descent view.
            auto shell = [](int i, int j) {
                double angle = i * pi / 36., a = j * (1.458 / 9.);
                double s = cos(a) * (1. + .017 * sin(i * pi / 3.));
                return V(s * cos(angle), sin(a), s * sin(angle));
            };
            for (int j = 0; j < 9; ++j)
                for (int i = 0; i < 3; ++i) {
                    quad(shell(i, j), shell(i + 1, j), shell(i + 1, j + 1), shell(i, j + 1));
                    size_t end = out[k].size();
                    for (int k0 = 1; k0 <= 6; k0++) {
                        auto vertex = out[k][end - k0];
                        vertex.n = -vertex.n;
                        out[k].push_back(vertex);
                    }
                }
        } else {
            for (int j = 0; j < 10; j++) {
                V a = right(j * pi / 5) * .5, b = right((j + 1) * pi / 5) * .5;
                if (k == Tube) {
                    quad(a + Y * .5, b + Y * .5, b - Y * .5, a - Y * .5);
                    for (double s : {-.5, .5})
                        tri(a + Y * s, b + Y * s, Y * s);
                } else {
                    V c = a * (.6 + .22 * sin(14 * j)) + Y * (.28 + .08 * cos(j * 4));
                    V d = b * (.6 + .22 * sin(14 * ((j + 1) % 10))) + Y * (.28 + .08 * cos(((j + 1) % 10) * 4));
                    size_t first = out[k].size();
                    quad(a - Y * .14, b - Y * .14, d, c);
                    tri(c, d, Y * .5 + X * .12);
                    tri(a - Y * .14, b - Y * .14, -Y * .5);
                    // Partially worn edges, preserving the original 40
                    // triangles, visual silhouette and collision volume.
                    for (; first < out[k].size(); ++first) {
                        auto& v = out[k][first];
                        V radial = unit({v.p.x, v.p.y, v.p.z});
                        v.n = floats(unit(radial * .57 + V(v.n.x, v.n.y, v.n.z) * .43));
                    }
                }
            }
        }
    }
    return out;
}
} // namespace tide
