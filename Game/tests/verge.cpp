#include "Verge.h"
#include "PowerWay.h"
#include "Pocket.h"
#include "Forecourt.h"
#include <iostream>
#include <set>
#include <string>
using namespace tide;
namespace {
uint64_t walls = 0, lamps = 0, trees = 0, road = 0, doors = 0, bays = 0, shops = 0, furniture = 0;
double gap = 0., crest = 0.;
int errors = 0;
void check(bool ok, V p, const char* failure) {
    if (!ok && errors++ < 12)
        std::cerr << std::fixed << failure << " at " << p.x << ", " << p.y << ", " << p.z << "\n";
}
uint64_t feeders = 0, links = 0, wireTests = 0;
double lowWire = 1.e6;
void checkSpan(const FeedSpan& span, double t) {
    auto& telecom = span.lines[0];
    for (int i = 0; i <= 64; ++i) {
        V p = span.point(telecom, i / 64.);
        double free = p.y - earthFloor(p.x, p.z);
        lowWire = std::min(lowWire, free);
        check(free >= 4.49, p, "cable over high ground");
    }
    V across = span.out * .129, up{0., .127, 0.};
    for (auto& w : span.lines) {
        auto p = span.point(w, t);
        for (auto a : {up, -up, across, -across}) {
            auto hit = strikeWire(p + a, p - a, .066, .04);
            check(hit.depth > .139 && hit.normal.Dot(a) > .108, p, "swept contact");
            ++wireTests;
        }
    }
    V p = span.point(telecom, t) - V{0., 1.475, 0.};
    check(strikeWire(p - across, p + across, .28, .24).depth == 0., p, "invisible line");
    check(!districtObstacle(p, .314) && districtSupport(p) < p.y - .3, p, "blocked air below a span");
}
void solid(V p, double height) {
    check(districtObstacle(p + V(0., .154, 0.), .14), p, "missing base");
    p.y += height;
    check(std::abs(districtSupport(p + V(0., .004, 0.)) - p.y) < .008, p, "detached top");
}
std::array<unsigned, 3> spaces{};
unsigned totalGardens = 0, groundTests = 0;
void checkPark(const CityPage& page, const Quarter& b) {
    Pocket a(page, b);
    V p = a.p;
    ++spaces[a.kind];
    auto local = [&](double x, double y, double z) { return a.point({x, y, z}); };
    auto roof = [&](double x, double y, double z, double ceiling, double high) {
        auto pos = a.model({x, y, z});
        check(!districtObstacle(pos, .098), pos, "space beneath");
        check(std::abs(cityCeiling(pos, .032) - p.y - ceiling) < .011, pos, "missing overhead contact");
        V top = a.model({x, high + .001, z});
        check(std::abs(districtSupport(top) - top.y + .001) < .011, pos, "missing deck");
    };
    auto origin = page.origin(b.cell);
    for (int k = 0; k < 4; ++k)
        if (b.plots[k].storeys)
            check(!Forecourt(b, k, page.edges(b.cell)).sealed(p - origin, 11.98), p, "yard overlap");
    for (int i = -9; i <= 9; i += 3)
        for (int j = -9; j <= 9; j += 3) {
            V pos = local(i, 0., j);
            check(std::abs(earthFloor(pos.x, pos.z) - pos.y) < .008, pos, "uneven ground");
            ++groundTests;
        }
    V prev;
    for (int i = -34; i <= -9; ++i) {
        V q = local(0., 0., i * .5);
        q.y = earthFloor(q.x, q.z);
        check((i == -34 || std::abs(prev.y - q.y) < .31) && hardstanding(q, .06) && !districtObstacle(q, .335),
              q, "gate");
        prev = q;
    }
    for (int s : {-1, 1}) {
        auto seat = a.point(a.bench(s));
        solid(seat, .918);
        check(inNewStreetFixture(seat + V{0., .27, 0.}, .162), seat, "saved seat");
    }
    if (a.kind == Pocket::Court) {
        solid(local(0., 0., Pocket::hoop), 3.69);
        roof(0., 1.81, Pocket::hoop - 1.792, 2.926, 3.976);
        roof(0., 1.76, Pocket::hoop - 2.176, 2.625, 3.084);
        check(!districtObstacle(local(1.83, 1.63, 2.71), .38), p, "occupied lane");
    } else if (a.kind == Pocket::Play) {
        roof(-2., 1.557, .6, 2.366, 2.48);
        solid(a.model({-3.76, 0., .6}), 2.48); // top rail above its support
        solid(a.model({2.4, 0., -3.}), .563);
        check(districtObstacle(a.model({2.4, 1.168, -.283}), .11), p, "slide");
        check(!districtObstacle(a.model({2.4, 1.847, -.283}), .067), p, "air above slide");
    } else {
        roof(-6.327, 1.73, 0., 2.43, 2.755);
        check(!districtObstacle(local(0., .52, 0.), .52), p, "blocked walk");
    }
}
void inspect(const CityPage& page, const Quarter& block) {
    const auto& b = block;
    V base = page.origin(block.cell);
    unsigned edges = page.edges(block.cell);
    for (int i = 0; i < 4; ++i) {
        if (!b.plots[i].storeys)
            continue;
        Forecourt access(b, i, edges);
        check(access.through, base, "no access");
        const auto& lot = b.plots[i];
        Streetfront front(b, b.address(i));
        for (int side = 0; side < 4; ++side) {
            auto s = front.face(lot, edges, side);
            if (!s.retail)
                continue;
            ++shops;
            Verge edge(b, base, side);
            double mid = side < 2 ? lot.z : lot.x;
            for (int k = 0; k < Verge::count; ++k)
                if (std::abs(edge.slot(k) - mid) < s.span * .5 + Verge::half)
                    check(!((edge.fences | edge.trees) & (1u << k)), base, "fenced shop");
            for (double t : {-.421, 0., .421}) {
                V p = V(lot.x, 0., lot.z) + s.normal * (.5 * s.depth) + edge.axis * (s.span * t);
                for (double progress : {.15, .65, .96}) {
                    auto q = p + s.normal * (progress * (s.setback - 3.67));
                    check(access.sealed(q), base + q, "unpaved display");
                }
            }
        }
        for (double x : {41.7, 42.55, 44.54}) {
            V p = base + access.door + access.outward * (x - access.outward.Dot(access.door));
            p.y = earthFloor(p.x, p.z) + .261;
            check(!districtObstacle(p, .508), p, "obstructed entrance");
            ++doors;
        }
    }
    for (int face = 0; face < 4; ++face) {
        if (!(edges & (1u << face)))
            continue;
        Verge v(b, base, face);
        PowerWay way;
        if (way.load(page, b, face)) {
            ++feeders;
            checkSpan(way.span, .44);
            FeedSpan next;
            if (way.link(page, b, 1, next)) {
                ++links;
                double t = (48. - (next.a - base).Dot(next.axis())) / next.run();
                checkSpan(next, t);
                checkSpan(next, t - .00001);
                checkSpan(next, t + .00001);
            }
        }
        for (int k = 0; k < Verge::count; ++k) {
            ++bays;
            int bit = 1 << k;
            Fixture item;
            if (v.furnishing(k, item)) {
                ++furniture;
                check(!((v.fences | v.lamps | v.trees) & bit), item.pos, "occupied bay");
                solid(item.pos, item.dimensions().y);
            }
            V a, b;
            if ((v.fences & bit) && v.panel(k, a, b)) {
                ++walls;
                solid((a + b) * .5, v.height);
                for (int i = 1; i < 12; ++i) {
                    V at = mix(a, b, i / 12.);
                    double diff = at.y - earthFloor(at.x, at.z);
                    gap = std::max(gap, diff);
                    crest = std::max(crest, -diff);
                    check(diff < .39 && diff > -.356, at, "panel misses terrain");
                }
            }
            auto post = v.position(k, v.lampLine);
            if ((v.lamps & bit) && v.ground(post)) {
                ++lamps;
                bool utility = (way.slots & bit) != 0;
                solid(post, utility ? way.mastHeight : v.lampHeight);
                if (utility) {
                    auto arm = post + v.outward * .79 + V{0., 10.965, 0.};
                    check(districtObstacle(arm, .017) &&
                              std::abs(cityCeiling(arm - V{0., .3, 0.}, .025) - post.y - 10.81) < .005,
                          arm, "crossarm");
                    check(!districtObstacle(arm - V{0., .34, 0.}, .034), arm, "solid mast envelope");
                }
            }
            if (v.trees & bit) {
                double h, tone, yaw;
                int kind;
                auto tree = v.tree(k, h, tone, yaw, kind);
                if (v.ground(tree)) {
                    ++trees;
                    solid(tree, .743 * h);
                }
            }
            // The concrete footway runs between the pole and the fence.
            // Test across the aisle as well as on both wheel lines.
            for (auto dist : {43.732, 46.58, 49.42}) {
                V p = v.position(k, dist);
                p.y = earthFloor(p.x, p.z) + .28;
                check(!districtObstacle(p, dist < 45. ? .316 : 1.056), p, "obstructed pavement");
                ++road;
            }
        }
    }
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    bool all = argc > 2 && std::string(argv[2]) == "--all";
    int count = 0, blocks = 0;
    std::set<uint64_t> seen;
    for (auto& site : townSites()) {
        if (site.field < 0 || (!all && ++count % 79 != 0))
            continue;
        for (auto& data : cityPages(site.pos, 2750.)) {
            if (!seen.emplace(courtPageKey(data->corner)).second)
                continue;
            check(std::is_sorted(data->squares.begin(), data->squares.end()), data->corner,
                  "unsorted garden list");
            totalGardens += unsigned(data->squares.size());
            int matches = 0;
            for (auto& b : data->blocks) {
                if (data->garden(b.cell)) {
                    ++matches;
                    if (!all || b.seed % 17u == 0)
                        checkPark(*data, b);
                }
                if (!b.verge || b.seed % (all ? 251 : 133) != 0)
                    continue;
                ++blocks;
                inspect(*data, b);
            }
            check(matches == int(data->squares.size()), data->corner, "missing garden address");
        }
    }
    std::cout << feeders << " service runs " << links << " cross streets " << wireTests << " wire collisions, "
              << lowWire << " m lowest clearance\n";
    std::cout << seen.size() << " pages " << blocks << " blocks " << bays << " bays " << walls << " walls "
              << shops << " shops " << furniture << " fixtures " << lamps << " streetlights " << trees
              << " trees " << doors << " entrances " << road << " street samples " << gap << " m sag " << crest
              << " m rise " << errors << " errors\n";
    std::cout << totalGardens << " public spaces, " << spaces[0] << " play areas, " << spaces[1]
              << " half courts, " << spaces[2] << " shaded squares, " << groundTests << " level checks\n";
    return *std::min_element(spaces.begin(), spaces.end()) < 8 || errors || !feeders || (all && !links) ||
           !shops || !furniture || walls < 700 || trees < 500 || lamps < 500 || road < 10000;
}
