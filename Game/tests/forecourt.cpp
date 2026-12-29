#include "Forecourt.h"
#include "Landscape.h"
#include "Wharf.h"
#include <iostream>
#include <set>
#include <chrono>
using namespace tide;
namespace {
size_t doorways = 0, cargo = 0, fronts = 0, dry = 0, fittings = 0, tiles = 0, pixels = 0, drives = 0,
       vehicles = 0;
size_t failures = 0;
void check(bool ok, const char* message, V p = {}) {
    if (!ok && ++failures < 12)
        std::cerr << message << " at " << std::fixed << p.x << " " << p.z << "\n";
}
void fixture() {
    Quarter q;
    q.plots[0] = {12, 0, 0, 22, 24, 5, 4};
    for (int i = 0; i < 4; ++i) {
        Forecourt f(q, 0, 1u << i);
        V out = i < 2 ? V{i ? 1. : -1., 0., 0.} : V{0., 0., i == 2 ? -1. : 1.};
        check(f.through && f.outward == out && f.side.Dot(out) == 0., "wrong side");
        check(f.sealed(f.door + out * 11.) && !f.sealed(f.door + out * 11. + f.side * 7.), "walkway");
    }
    q.plots[1] = {12, -27, 0, 16, 20, 4, 4};
    auto path = Forecourt(q, 0, 1 | 8);
    check(path.outward.z == 1. && path.through, "path through neighbour");
    check(!Forecourt(q, 0, 1).through, "blocked corridor");
    // A page across the origin must paint the same pixel as the same
    // geometry in the opposite corner of the projected world.
    CityPage page;
    q.plots[1] = {};
    q.cell = 0;
    page.blocks.push_back(q);
    page.index[0] = 1;
    page.connect(0, 8);
    YardCover image;
    for (double x : {-12000000., 13000000.}) {
        page.corner = {x, 0., -7.};
        image.reset(page.origin(0));
        image.paint(page);
        int i = (YardCover::side / 2 + 22) * YardCover::side + YardCover::side / 2;
        check(image.pixels[i][0] == 255 && image.pixels[i + 6][0] == 0, "floating origin");
    }
}
void real(const CityPage& page, const Quarter& block, int k, YardCover& map) {
    V p = page.origin(block.cell);
    auto lot = block.lot(p, k);
    unsigned roads = page.edges(block.cell);
    Forecourt f(block, k, roads);
    ++doorways;
    cargo += f.cargo;
    V wall = p + f.door;
    wall.y = lot.base.y;
    check(f.count > 0 && f.count <= int(f.pads.size()) && f.gap >= 0. && f.front > 0., "invalid dimensions",
          wall);
    check(f.sealed(f.door) && std::abs((wall - lot.base).Dot(f.outward) - .5 * f.depth) < .001, "door off wall",
          wall);
    if (!f.through)
        return;
    ++fronts;
    V centre = wall + f.outward * (f.gap + 2.76);
    check(Quarter::road(centre - p, roads).paved(), "incomplete access", wall);
    // Confirm there is no foundation or solid prop blocking the approach,
    // including service lanes on the other side of a page boundary.
    Fixture item;
    if (f.furniture(lot.id, item)) {
        ++fittings;
        V at = lot.base + item.pos;
        check(districtObstacle(at + V{0., .16, 0.}, .154), "furniture collision", at);
        check(std::abs(districtSupport(at + V{0., item.dimensions().y + .02, 0.}) - at.y -
                       item.dimensions().y) < .01,
              "furniture support", at);
    }
    V normal;
    Fixture car;
    if (f.park(p, lot.id, car, normal)) {
        ++vehicles;
        check(normal.y > .994 && hardstanding(car.pos), "parked car off pavement", car.pos);
        check(!roadSample(car.pos.x, car.pos.z).paved(2.79), "parked in street", car.pos);
        check(districtObstacle(car.pos + V{0., .52, 0.}, .11), "car collision", car.pos);
        check(std::abs(districtSupport(car.pos + V{0., car.dimensions().y + .02, 0.}) - car.pos.y -
                       car.dimensions().y) < .01,
              "car support", car.pos);
        for (int j = 0; j < 4; ++j)
            if (j != k && block.plots[j].storeys) {
                auto other = block.lot(p, j);
                V q = car.pos - other.base;
                V bounds = car.dimensions() + other.size;
                check(std::abs(q.x) > .5 * bounds.x || std::abs(q.z) > .5 * bounds.z, "parked in building",
                      car.pos);
                auto adjacent = Forecourt(block, j, roads);
                if (adjacent.parking != V{}) {
                    q = car.pos - p - adjacent.parking;
                    check(std::abs(q.x) > 2.08 || std::abs(q.z) > 2.08, "double parking", car.pos);
                }
            }
        double centreline = std::abs(f.side.Dot(car.pos) * .375);
        check(std::abs(centreline - std::floor(centreline) - .5) < .0001, "bay registration", car.pos);
        for (double i : {-1., 1.})
            for (double j : {-1., 1.}) {
                V x = car.pos + f.side * (.839 * i) + f.outward * (1.395 * j);
                x.y = earthFloor(x.x, x.z);
                check(std::abs((x - car.pos).Dot(normal)) <= .0431, "ground registration", car.pos);
            }
    }
    double step = f.gap / std::max(1, int(std::ceil((f.gap - .02) / 5.)));
    for (double d = 1.03; d < f.gap; d += step) {
        V point = wall + f.outward * d;
        check(f.sealed(point - p) && hardstanding(point), "lost grip", point);
        check(!districtObstacle(point + V{0., .42, 0.}, .308), "blocked path", point);
        ++dry;
        V local = point - map.origin;
        if (local.x < 1. || local.z < 1. || local.x > YardCover::side - 1 || local.z > YardCover::side - 1)
            continue;
        auto code = map.pixels[int(local.z) * YardCover::side + int(local.x)];
        check(code[0] == 255 && code[1] > 0, "missing texture", point);
        ++pixels;
    }
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    fixture();
    auto start = std::chrono::steady_clock::now();
    bool full = argc > 2 && std::string(argv[2]) == "--all";
    YardCover image;
    std::set<std::pair<int, int>> seen;
    for (const auto& site : townSites()) {
        if (site.rank < 11 || (!full && site.name != "Shanghai" && site.name != "New York" &&
                               site.name != "Sydney" && site.name != "Tokyo" && site.name != "Hong Kong"))
            continue;
        auto pages = cityPages(site.pos, full ? 3100. : 1700.);
        for (const auto& page : pages) {
            if (page->blocks.empty() || !seen.emplace(int(page->corner.x), int(page->corner.z)).second)
                continue;
            image.reset(page->origin(page->blocks[page->blocks.size() / 2].cell));
            image.paint(*page);
            ++tiles;
            for (auto& block : page->blocks)
                for (int k = 0; k < 4; ++k)
                    if (block.plots[k].storeys)
                        real(*page, block, k, image);
        }
    }
    for (auto& b : berths()) {
        if (!b.reciprocal)
            continue;
        image.reset(b.start);
        image.paint(b);
        double length = 1. / std::sqrt(b.reciprocal);
        for (double d = 1.; d < std::min(length - .1, 256.); d += 3.45) {
            V core = b.start + b.along * (d / length);
            V lateral = V{-b.along.z, 0., b.along.x} / length;
            for (double v : {-6.92, 6.92}) {
                V q = core + lateral * v;
                check(hardstanding(q), "port hardstanding", q);
                auto uv = q - image.origin;
                check(image.pixels[int(uv.z) * YardCover::side + int(uv.x)][0] > 200, "port texture", q);
                ++drives;
            }
        }
    }
    std::cout << tiles << " pages " << doorways << " buildings " << cargo << " industrial " << fronts
              << " direct entrances " << dry << " grip and clearance samples " << pixels << " texels "
              << fittings << " fixtures " << vehicles << " parked cars " << drives << " quay samples "
              << failures << " failures in "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s\n";
    return failures || doorways < 100 || !cargo || !vehicles || !fittings || !pixels ||
           fronts < doorways * .42 || !drives;
}
