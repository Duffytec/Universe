#include "Viaduct.h"
#include "Landscape.h"
#include "Roads.h"
#include "Practice.h"
#include "World.h"
#include <iostream>
#include <chrono>
using namespace tide;

// Run each rigid body through a level and a banked collision. The
// free passage, retreat and landing use normal player controls.
bool underpass(V p, V across, double top, double ceiling) {
    double smallestGap = 99., landing = 0.;
    for (int type = 0; type < Quad::Count; ++type)
        for (int test = 0; test < 5; ++test) {
            Game g;
            startExercise(g, Exercise::Quad);
            V start = p;
            start.y = ceiling - 1.52;
            if (test == 2)
                start.y = top + .573;
            if (test == 3)
                start.y = ceiling - .84;
            if (test == 4) {
                start -= across * 9.;
                start.y = ceiling - 1.62;
            }
            g.drone = {start, azimuth(across)};
            auto& q = g.quad;
            q.type = Quad::Platform(type);
            q.start(g.drone);
            q.select(test < 3 ? Quad::Rates : Quad::Height, g.drone);
            if (test == 1)
                q.q = Quaternion::axis({0., 0., 1.02});
            if (test < 2 || test == 3)
                q.velocity.y = 6.76;
            Control c;
            c.collective = test == 2 ? .047 : .47;
            if (test == 4)
                c.move = .454;
            double peak = 0.;
            const auto& spec = q.spec();
            int ticks = test < 2 ? 53 : test == 4 ? 1200 : 240;
            for (int i = 0; i < ticks; ++i) {
                if (test == 3 && i > 44)
                    c.lift = -.31;
                g.step(c);
                V pos = g.drone.pos;
                peak = std::max(peak, q.impact);
                if (test == 4 && (pos - start).Dot(across) > 19.)
                    break;
                if (test < 2) {
                    V up = q.q.local({0., 1., 0.});
                    double tip = spec.radius * std::hypot(up.x, up.z);
                    double highest = spec.crown.Dot(up);
                    for (int blade = 0; blade < 4; ++blade)
                        highest = std::max(highest, spec.hub(blade).Dot(up) + tip);
                    smallestGap = std::min(smallestGap, ceiling - pos.y - highest);
                }
            }
            V end = g.drone.pos;
            if (test == 2)
                landing = std::max(landing, std::abs(end.y - top - spec.skids));
            if ((test < 2 && peak < .18) || (test == 2 && length(q.velocity) > .08) ||
                (test == 3 && (peak < .18 || end.y > start.y - .33)) ||
                (test == 4 && (peak > .01 || (end - start).Dot(across) < 18.95)))
                return false;
        }
    std::cout << "Overhead contact, 3 aircraft, 15 runs, minimum clearance " << smallestGap
              << " m, peak skid error " << landing << " m\n";
    return smallestGap >= -.0001 && landing < .002;
}

bool exerciseChannel() {
    if (!underpass({-99., 0., -81.}, {0., 0., 1.}, 8.791, 7.32))
        return false;
    for (int mode = 0; mode < 3; ++mode) {
        Game g;
        startExercise(g, Exercise::Channel);
        if (!g.sailing() || !g.helmPod())
            return false;
        auto& hull = g.work.pieces[g.helmPod()->base];
        auto axis = forward(hull.yaw);
        V crossing = hull.p + axis * 43.2;
        auto spans = nearbyBridges(crossing, 14.);
        if (spans.size() != 1)
            return false;
        auto& span = spans.front();
        if (mode == 0) {
            V p = span.edge(0., .51);
            if (!underpass(p, span.across(), p.y + span.top, p.y + span.top - span.thickness))
                return false;
        }
        V pier = span.pile(1);
        if (mode == 1) {
            hull.p = pier - axis * 10.;
            hull.p.y = g.waterAt(hull.p) + .04;
            hull.v = axis * 4.;
            g.attach();
            g.rideSkiff();
        }
        if (mode == 2) {
            g.leaveSkiff();
            if (g.mode != Mode::Foot)
                return false;
            g.body.pos = crossing - axis * 11.;
            g.body.pos.y = g.waterAt(g.body.pos) - 1.37;
            g.body.yaw = azimuth(axis);
            g.swim = {};
            g.vertical = 0.;
        }
        Control c;
        c.move = 1.;
        c.sprint = true;
        int impacts = 0;
        double far = -1.e7, low = 1.e7, peak = 0., deflection = 0.;
        for (int t = 0; t < 120 * (mode == 1 ? 5 : 35); ++t) {
            g.step(c);
            impacts += g.water.contacts;
            auto p = mode == 2 ? g.body.pos : hull.p;
            far = std::max(far, (p - (mode == 1 ? pier : crossing)).Dot(axis));
            low = std::min(low, flat(p, pier));
            peak = std::max(peak, mode == 2 ? length(g.swim.v) : length(hull.v));
            deflection = std::max(deflection, std::abs(p.y - g.waterAt(p)));
            if (mode != 1 && far > 12.)
                break;
        }
        std::cout << (mode == 2   ? "swimmer"
                      : mode == 1 ? "pier"
                                  : "skiff")
                  << " furthest " << far << " m relative to structure, " << impacts << " contacts, closest "
                  << low << " m peak " << peak << " m/s vertical " << deflection << "\n";
        if ((mode == 1 && (!impacts || low < .94 || far > -.9)) || (mode != 1 && (far < 11.9 || impacts)) ||
            deflection > 2.3)
            return false;
    }
    return true;
}

int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    if (!exerciseChannel())
        return 2;
    Game g;
    size_t bridges = 0, sections = 0, streets = 0, elevated = 0, faults = 0, badRail = 0, close = 0, water = 0,
           collisions = 0, joints = 0, towns = 0, dry = 0, seam = 0, shallow = 0;
    double high = 0., worst = 0., run = 0.;
    int floating = 0;
    double gap = 0.;
    auto start = std::chrono::steady_clock::now();
    for (auto& city : townSites()) {
        if (city.rank < 11 || ((++towns) % 31 && city.name != "Hong Kong" && city.name != "New York" &&
                               city.name != "Shanghai" && argc <= 2))
            continue;
        auto spans = nearbyBridges(city.pos, 3100.);
        for (auto& s : spans) {
            ++sections;
            bridges += s.first;
            run += flat(s.a, s.b);
            if (!s.last) {
                V a = s.pile(1);
                auto pile = a - V(0., 3.1, 0.);
                if (s.pier() && !districtObstacle(pile, .23))
                    ++close;
                if (s.pier()) {
                    for (int side : {-1, 1}) {
                        V foot = s.pile(side);
                        double air = foot.y - s.depth - earthFloor(foot.x, foot.z);
                        if (air > 0.) {
                            if (floating < 5)
                                std::cerr << city.name << " pier " << foot.x << " " << foot.z << " gap " << air
                                          << "\n";
                            ++floating;
                            gap = std::max(gap, air);
                        }
                    }
                }
                // Render pages can meet inside a bridge. Test the analytic
                // bevels and the two surfaces at both guardrails, not only
                // along the centreline.
                if (flat(city.pos, s.b) < 3040.) {
                    ++joints;
                    auto it = std::find_if(spans.begin(), spans.end(),
                                           [&](auto& k) { return flat(s.b, k.a) < .01 && !k.first; });
                    if (it == spans.end() || length(s.edge(s.width, 1.) - it->edge(s.width, 0.)) > .001)
                        ++seam;
                }
            }
            for (int k : {-1, 1}) {
                V p = s.edge(k * (s.width + s.rail), .42);
                if (!districtObstacle(p + V(0., .38, 0.), .162))
                    ++badRail;
            }
            V centre = s.edge(0., .5);
            double h = g.floorAt(centre - V(0., 2.87, 0.));
            if (h < centre.y - 2.1) {
                ++elevated;
                if (h < -1.9) {
                    ++water;
                    V p = centre;
                    p.y = g.waterAt(p) - .71;
                    // The water surface moves and can recede below a shoal.
                    // In either case the floor is still the actual bed.
                    double bed = g.floorAt(p);
                    if (h > p.y + .5)
                        ++shallow;
                    if (std::abs(h - bed) > .001 || districtObstacle(p, .31) ||
                        (h <= p.y + .5 && bed > p.y + .5)) {
                        if (dry < 5)
                            std::cerr << city.name << " bed " << h << " queried " << bed << " level "
                                      << p.y + .71 << " obstacle " << districtObstacle(p, .31) << "\n";
                        ++dry;
                    }
                }
            }
            for (double t : {0., .05, .17, .32, .48, .62, .82, .95, 1.})
                for (double x : {-2., 0., 2.}) {
                    ++streets;
                    V p = s.edge(x, t);
                    p.y += s.top;
                    double actual = g.floorAt(p);
                    double d = std::abs(actual - p.y);
                    bool blocked = districtObstacle(p + V(0., .17, 0.), 1.205);
                    bool paved = roadSample(p.x, p.z).paved();
                    if (d > .136 || blocked || !paved) {
                        if (faults < 9)
                            std::cerr << city.name << " i " << s.index << " t " << t << " lane " << x
                                      << " start/end " << s.first << "/" << s.last << " deck " << p.y
                                      << " floor " << actual << " hit " << blocked << " paved " << paved
                                      << "\n";
                        ++faults;
                    }
                    high = std::max(high, d);
                    if (!s.first && !s.last)
                        worst = std::max(worst, d);
                    collisions += blocked;
                }
        }
    }
    std::cout << sections << " sampled spans, " << bridges << " abutments, " << run * .001 << " km, "
              << elevated << " open undersides, " << water << " littoral (" << shallow << " shallow, " << dry
              << " blocked), " << close << " bad piers, " << badRail << " bad rails, " << seam << " of "
              << joints << " joints missing\n"
              << streets << " wheel probes, " << faults << " faults, " << collisions << " blocked, peak error "
              << high << " interior " << worst << " m, "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s\n";
    std::cout << floating << " unseated piers, maximum air gap " << gap << " m\n";
    return floating || faults || collisions || seam || dry || badRail || close || water < 10 || bridges < 25;
}
