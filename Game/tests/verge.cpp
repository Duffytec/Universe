#include "Verge.h"
#include "PowerWay.h"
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
            for (auto& b : data->blocks) {
                if (!b.verge || b.seed % (all ? 251 : 133) != 0)
                    continue;
                ++blocks;
                inspect(*data, b);
            }
        }
    }
    std::cout << feeders << " service runs " << links << " cross streets " << wireTests << " wire collisions, "
              << lowWire << " m lowest clearance\n";
    std::cout << seen.size() << " pages " << blocks << " blocks " << bays << " bays " << walls << " walls "
              << shops << " shops " << furniture << " fixtures " << lamps << " streetlights " << trees
              << " trees " << doors << " entrances " << road << " street samples " << gap << " m sag " << crest
              << " m rise " << errors << " errors\n";
    return errors || !feeders || (all && !links) || !shops || !furniture || walls < 700 || trees < 500 ||
           lamps < 500 || road < 10000;
}
