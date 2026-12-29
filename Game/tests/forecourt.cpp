#include "Forecourt.h"
#include "Landscape.h"
#include "Wharf.h"
#include "RoofDock.h"
#include "World.h"
#include <iostream>
#include <set>
#include <chrono>
using namespace tide;
namespace {
size_t doorways = 0, cargo = 0, fronts = 0, dry = 0, streetItems = 0, tiles = 0, pixels = 0, drives = 0,
       vehicles = 0, lowRise = 0, infillCars = 0, originalCars = 0, stations = 0;
size_t failures = 0, walks = 0, terraces = 0, steps = 0;
void check(bool ok, const char* message, V p = {}) {
    if (!ok && ++failures < 12)
        std::cerr << message << " at " << std::fixed << p.x << " " << p.z << "\n";
}
// Use the same piecewise planar terrain and the same collision width as a
// traveller walking or delivering cargo. This catches a final steep triangle
// on the neighbouring lot which a door-to-street average conceals.
bool allGrades = false;
size_t profiles = 0;
double maxGrade = 0.;
void approach(V p, const Forecourt& f) {
    if (!f.through)
        return;
    ++profiles;
    double last = f.elevation, steep = 0.;
    const int n = std::max(1, int(std::ceil(f.gap / 1.72)));
    const double step = (f.gap + 2.74) / n;
    for (int i = 1; i <= n; ++i) {
        V q = p + f.door + f.outward * (step * i);
        double h = earthFloor(q.x, q.z);
        steep = std::max(steep, std::abs(h - last) / step);
        check(h >= -.12, "submerged driveway", q);
        q.y = h + .351;
        if (i > 1)
            check(!districtObstacle(q, f.cargo ? 1.12 : .31), "blocked driveway", q);
        last = h;
    }
    maxGrade = std::max(steep, maxGrade);
    check(steep <= (f.cargo ? .265 : .32), "steep kerb", p);
}
void boundaries() {
    check(std::abs(earthKnot(1208832., 1058680., nullptr, true) -
                   earthKnot(1208831.99, 1058680., nullptr, true)) < .01,
          "discontinuous street shoulder");
    struct Site {
        double x, z;
        int k;
        bool direct;
    };
    constexpr Site sites[] = {{1208784, 1058704, 1, true},   {377328, 527440, 3, true},
                              {-7788528, 17021776, 2, true}, {428592, -986864, 2, false},
                              {4293648, -4775984, 1, true},  {8660304, -3002960, 0, true}};
    for (const auto& s : sites) {
        V p{s.x, 0., s.z};
        bool found = false;
        for (const auto& page : cityPages(p, 1.))
            for (const auto& block : page->blocks) {
                if (page->origin(block.cell) != p || !block.plots[s.k].storeys)
                    continue;
                found = true;
                Forecourt f(block, s.k, page->edges(block.cell));
                check(f.through || (!s.direct && f.terrace), "hill access lost", p);
                approach(p, f);
            }
        check(found, "missing hillside fixture", p);
    }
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
void station(const Parcel& lot) {
    if (!RoofDock::candidate(lot))
        return;
    RoofDock dock(lot, structure(lot));
    if (dock.id < 0)
        return;
    ++stations;
    V deck = lot.base + dock.deck;
    V aim;
    check(roofCharger(deck + V{0., 6., 0.}, aim) == dock.id && flat(deck, aim) < .001 &&
              std::abs(aim.y - deck.y) < .001,
          "dock lookup", deck);
    for (int x : {-1, 1})
        for (int z : {-1, 1}) {
            V p = deck + V{x * dock.half, 6., z * dock.half};
            check(std::abs(districtSupport(p) - deck.y) < .002, "dock edge outside roof", p);
        }
    for (int sign : {-1, 0, 1}) {
        V panel = lot.base + dock.bank + V{0., .35, dock.spacing * sign};
        check(std::abs(districtSupport(panel + V{0., 1., 0.}) - deck.y - dock.height) < .002 &&
                  inNewStreetFixture(panel, .04),
              "panel has no roof contact", panel);
    }
    V gap = lot.base + dock.bank + V{0., 1., dock.spacing * .5};
    check(std::abs(districtSupport(gap) - deck.y) < .002, "gap between panels", gap);
}
void real(const CityPage& page, const Quarter& block, int k, YardCover& map, const Game& player) {
    V p = page.origin(block.cell);
    auto lot = block.lot(p, k);
    unsigned roads = page.edges(block.cell);
    Forecourt f(block, k, roads);
    ++doorways;
    station(lot);
    cargo += f.cargo;
    V wall = p + f.door;
    wall.y = lot.base.y;
    check(f.count > 0 && f.count <= int(f.pads.size()) && f.gap >= 0. && f.front > 0., "invalid dimensions",
          wall);
    check(f.sealed(f.door) && std::abs((wall - lot.base).Dot(f.outward) - .5 * f.depth) < .001, "door off wall",
          wall);
    if (f.terrace) {
        ++terraces;
        check(!f.through && f.gap <= 3.82 && f.parking == V{}, "drive on a cliff", wall);
        return;
    }
    if (!f.through) {
        ++walks;
        check(f.walk != V{} && f.sealed(f.walk) && Quarter::road(f.walk, roads).paved(), "no walk to street",
              wall);
        for (int m = std::max(0, f.count - 2); m < f.count; ++m) {
            auto pad = f.pads[m];
            check(!districtObstacle(p + V{pad.x, wall.y + .55, pad.z}, .31), "blocked rear path", wall);
        }
        return;
    }
    ++fronts;
    if (allGrades)
        approach(p, f);
    auto& unit = block.plots[k];
    if (unit.graded() && std::abs(unit.grade()) >= .169) {
        EntrySteps s(block, k);
        if (s.count) {
            ++steps;
            check(s.axis == f.outward, "stairs face away from road", wall);
            for (int dir : {-1, 1}) {
                V previous{};
                for (int n = 0; n < s.count; ++n) {
                    int j = dir == 1 ? n : s.count - 1 - n;
                    double distance = s.start + s.pitch * (j + .5);
                    V point = wall + f.outward * distance;
                    point.y += s.top(j);
                    check(std::abs(districtSupport(point) - point.y) < .005, "tread support", point);
                    check(std::abs(player.floorAt(point) - point.y) < .077, "ground through steps", point);
                    if (n) {
                        auto oldHeight = point;
                        oldHeight.y = previous.y;
                        check(player.clearSurface(oldHeight, previous, Mode::Foot), "blocked stair", point);
                        check(std::abs(point.y - previous.y) <= .14601, "oversized riser", point);
                    }
                    check(districtObstacle(point + f.side * s.rail, .125), "missing handrail", point);
                    previous = point;
                }
            }
        }
    }

    V centre = wall + f.outward * (f.gap + 2.76);
    check(Quarter::road(centre - p, roads).paved(), "incomplete access", wall);
    // Confirm there is no foundation or solid prop blocking the approach,
    // including service lanes on the other side of a page boundary.
    Fixture item;
    if (f.furniture(lot.id, item)) {
        ++streetItems;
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
        if (unit.storeys <= 4) {
            ++lowRise;
            check(block.verge && unit.graded() && std::abs(unit.grade()) <= .087 &&
                      inNewStreetFixture(car.pos + V{0., .42, 0.}, .1),
                  "low-rise parking or save recovery", car.pos);
        } else if (page.added(block.cell)) {
            // The whole court was vacant in saves predating the infill.
            // A high-rise parking space here is new too.
            ++infillCars;
            check(inNewStreetFixture(car.pos + V{0., .42, 0.}, .1), "missing new courtyard car", car.pos);
        } else {
            ++originalCars;
            check(!inNewStreetFixture(car.pos + V{0., .42, 0.}, .1), "unchanged car marked for recovery",
                  car.pos);
        }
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
    Game player;
    boundaries();
    bool detailed = argc > 2 && std::string(argv[2]) == "--all-grades";
    bool full = detailed || (argc > 2 && std::string(argv[2]) == "--all");
    allGrades = detailed || !full;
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
                        real(*page, block, k, image, player);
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
              << " direct entrances " << stations << " charging bays " << walks << " rear walks " << terraces
              << " short landings " << steps << " stairways " << dry << " grip and clearance samples " << pixels
              << " texels " << streetItems << " fixtures " << vehicles << " parked cars (" << lowRise
              << " low-rise, " << infillCars << " infill and " << originalCars
              << " pre-existing tall-building cars) " << drives << " quay samples " << profiles
              << " grade checks " << maxGrade << " maximum grade " << failures << " failures in "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s\n";
    return failures || doorways < 100 || !cargo || !stations || !lowRise || !infillCars || !originalCars ||
           !vehicles || !streetItems || !pixels || fronts < doorways * .97 ||
           fronts + walks + terraces != doorways || !drives;
}
