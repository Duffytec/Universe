#include "Scenery.h"
#include "Landscape.h"
#include "Promenade.h"
#include "RangeDeck.h"
#include <memory>
namespace tide {
namespace {
double hash(int x, int z) {
    auto u = uint32_t(x) * 0xA511E9B3u + uint32_t(z) * 0x63D83595u;
    u = (u ^ (u >> 15)) * 0x85ebca6bu;
    u = (u ^ (u >> 13)) * 0xc2b2ae35u;
    return ((u ^ (u >> 16)) >> 8) * (1. / 16777216.) * 2. - 1.;
}
double noise(double x, double z) {
    int i = int(floor(x)), j = int(floor(z));
    double u = smooth(x - i), v = smooth(z - j);
    return (hash(i, j) * (1. - u) + u * hash(i + 1, j)) * (1. - v) +
           (hash(i, j + 1) * (1. - u) + u * hash(i + 1, j + 1)) * v;
}
// The near saddle keeps the authored lift and small training slope.
// The surrounding drainage network continues across streaming boundaries.
double massif(double x, double z, double d) {
    double real = smooth((d - 4200.) / 4700.);
    auto survey = [&] {
        auto base = valleyOrigin();
        return earthBase(base.x + x, base.z + z) - valleyDatum();
    };
    if (real >= 1.)
        return survey();
    double a = std::min(3950., std::max(-z, -140.));
    double centre = (5.4 * sin(z * .0065) + 3.7 * sin(z * .0153)) * smooth((-z - 240.) / 460.);
    double lateral = x - centre;
    double across = std::abs(lateral);
    double grade = .248 * a + 1.23 * sin(z * .044) + 2.08 * sin(z * .015) + 4.92 * sin(z * .0068);
    // A long run with a shallow concave cross-section and linked rollers.
    double terrain = grade + .0024 * std::min(3400., lateral * lateral);
    if (across > 18. || z > 114. || z < -3580.) {
        double basin = noise(x * .0018, z * .0024);
        double coarse = noise(x * .0056 - .002 * z, z * .0038 + .0029 * x);
        double fault = noise(x * .00135 + .00074 * z + 1.04 * basin, z * .00145 - .00033 * x + .52 * coarse);
        double ridge = 1. - sqrt(fault * fault + .0034);
        double relief = noise(x * .019 + coarse * .36, z * .016 + basin * .55);
        double ribs = std::abs(noise(x * .039 - .016 * z + .54 * relief, z * .035 + .017 * x + .26 * coarse));
        double grains = noise(.092 * x, .094 * z);
        double cut = std::abs(noise(.014 * x + .001 * z + .35 * coarse, z * .009 + .31 * basin));
        double end = std::max({z - 135., -z - 3550., 0.});
        double edge = across + end;
        // Below the run-out, round the catchment into a glacial bowl.
        // A diamond-shaped rim aliases against the coarse ring diagonals.
        // The marked piste and the station keep their contact profile.
        if (z > 135.) {
            double blend = smooth((z - 135.) / 220.);
            double bank = lateral + (128. * basin + 38. * coarse) * blend;
            double basinEdge = sqrt(bank * bank + end * end);
            edge += blend * (basinEdge * (1. + .142 * basin + .061 * coarse) - edge);
        }
        edge = std::min(1060., edge);
        double rise = .436 * edge + smooth((edge - 85.) / 542.) *
                                        (241. * ridge * ridge + 86. * basin + 32. * coarse - 19.1 * cut);
        double roughness = smooth((edge - 18.) / 85.);
        double ground = grade + rise + roughness * (6.1 * relief - 4. * ribs + 1.26 * grains);
        // A gentler secondary chute on the east shoulder.
        double path = std::abs(x - 48. - 129. * sin(-z * .00141));
        double fork =
            (1. - smooth((path - 19.) / 61.)) * smooth((-z - 235.) / 490.) * smooth((2130. + z) / 385.);
        ground += fork * (grade + 25. + .0093 * path * path + 1.76 * relief - ground);
        double share = smooth((edge - 18.) / 78.);
        terrain += share * (ground - terrain);
    }
    return real == 0. ? terrain : terrain + (survey() - terrain) * real;
}
double uplands(double x, double z) {
    // Wind-carved plateau, a broad rift and a deterministic field of
    // irregular rimmed craters. A 3x3 test is unnecessary: each ring
    // fits inside its 512 metre parent cell with room to spare.
    double base = noise(x * .00138, z * .00172);
    double warped = noise(.0049 * x - .0024 * z + base * .59, .0038 * z + .0021 * x);
    double fold = std::abs(noise(.013 * x + .008 * z + .58 * warped, .018 * z - .004 * x));
    double rift = std::abs(noise(.00271 * x + .00098 * z + .35 * warped, .00164 * z - .0009 * x));
    double mesa = smooth((rift - .078) / .32);
    double fine = noise(.054 * x, .05 * z);
    double h = 3. + 147. * base + 31. * warped + mesa * (53. - 13. * fold) + 2.76 * fine +
               .56 * noise(.178 * x, .163 * z);
    int i = int(floor(x / 512.)), j = int(floor(z / 512.));
    double a = hash(i, j);
    if (a > .03) {
        double r = 46. + a * 98.;
        double dx = x - (i + .5) * 512. - 50. * hash(4 * j, 2 * i);
        double dz = z - (j + .5) * 512. - 48. * hash(2 * j + 1, 3 * i);
        double t = hypot(dx, dz) / r + .026 * fine;
        double rim = std::max(0., 1. - std::abs(t - .91) * 4.5);
        h += r * (.108 * rim * rim - .247 * (1. - smooth((t - .32) / .579)));
    }
    return h;
}
double knot(int site, double x, double z, bool bed) {
    if (site == 0)
        return earthKnot(x, z, nullptr, bed);
    double d = hypot(x, z);
    if (site == 1) {
        // A sheltered basalt ridge tapering into the ocean. No port infrastructure.
        double edge = hypot(x * 1.22, z + 3.) + 4.4 * noise(x * .054, z * .047) + 3. * sin(.135 * x + .08 * z);
        double strata =
            .76 * noise(x * .125, z * .14) + 2.34 * noise(x * .04, z * .041) + .23 * noise(x * .36, z * .36);
        double coast = -25. * smooth((edge - 15.) / 38.) - 18. * smooth((edge - 35.) / 37.) -
                       61. * smooth((edge - 40.) / 48.);
        double bank = 8. * smooth((std::abs(x) - 10.) / 14.) * (1. - smooth((edge - 16.) / 35.));
        // A basalt shoulder overlooking the central cut. The ridge is dry
        // even when the flat landing ground is washed over at high tide.
        double headland = 7.56 * smooth((14. - hypot(x + 19., .83 * (z + 13.))) / 13.);
        return (coast + strata + bank + headland) * smooth((hypot(x, z + 12.) - 4.) / 11.);
    }
    if (site == 3) {
        if (d >= 329.)
            return massif(x, z, d);
        double lateral = std::abs(x + .134 * z + 11. * sin(z * .021));
        double ridge = 1. - std::abs(noise(x * .016 + 4, z * .019));
        double h =
            8.8 * noise(x * .019, z * .023) + 1.63 * noise(x * .062, z * .073) + .35 * noise(x * .24, z * .21);
        double wall = std::max(0., lateral - 35.) * (.45 + .44 * ridge + .24 * noise(x * .067, z * .035));
        double shoulder = smooth((lateral - 27.) / 62.);
        double flute = std::abs(noise(x * .112 + 1.31 * noise(x * .026, z * .039), z * .058));
        double block = 3.4 * noise(x * .135, z * .071) + 1.51 * noise(x * .235, z * .127);
        double val = -z * .159 + wall + h + 3.4 * sin(x * .052 - z * .057) +
                     shoulder * (block + 5.4 - 10. * flute) + 1.16 * noise(x * .054, z * .052);
        // Long fall line between two shoulders, a short roll-over and a
        // natural run-out. The station remains at the old world origin.
        double lane = 1. - smooth((fabs(x) - 7.) / 24.);
        double roll = 1.12 * sin(.051 * z) + .47 * sin(.133 * z);
        double course = -.267 * z + roll + .011 * x * x + .33 * sin(.24 * x) * sin(.052 * z) +
                        1.58 * exp(-.006 * (z + 85.) * (z + 85.)) +
                        .009 * std::pow(std::clamp(z - 151., 0., 66.), 2.);
        double y = val * smooth(d / 19.);
        y += (course - y) * lane;
        return d <= 209. ? y : y + (massif(x, z, d) - y) * smooth((d - 209.) / 120.);
    }
    if (d >= 486.)
        return uplands(x, z);
    double h = 4.8 * sin(x * .041 + .3) * cos(z * .058) + 2.8 * sin(z * .034 + .07 * x) +
               .67 * sin(x * .185) * cos(z * .21) + .24 * sin(x * .47 - z * .34);
    h += noise(x * .069, z * .041) * 1.76 + .38 * noise(x * .177, z * .124);
    double ribs = smooth((d - 87.) / 91.) *
                  (5.6 * noise(x * .116, z * .085) + 12. * (1. - std::abs(noise(x * .062, z * .038))));
    double rim = smooth((d - 120.) / 109.) * (30. + 14. * sin(x * .072 + z * .03) + 13. * cos(z * .085) +
                                              26. * noise(x * .017, z * .021) + 6. * noise(x * .071, z * .054));
    double low = smooth((d - 19.) / 24.) * (h + rim + ribs);
    return d <= 217. ? low : low + (uplands(x, z) - low) * smooth((d - 217.) / 269.);
}
constexpr double gravity = 9.81, planetMetres = 6371000., ecc = .00029;
constexpr double meanDepth = 88., pulse = breakerInterval, closestAt = 48.;
double cycle() {
    return nightPeriod / nightRatio;
}
// Repeated chassis and obstacle probes usually fall into the same few
// triangles. Cache the exact double at each lattice corner, never the
// interpolated answer. Bridge deck, ground below, and different planets
// have distinct keys. Each simulation thread uses 16 KiB with no locks.
struct ContactGrid {
    struct Entry {
        uint64_t key;
        double height;
    };
    static constexpr unsigned side = 32;
    std::array<Entry, side * side> cells{};
    bool loaded = false;
    double at(int site, int i, int j, bool bed) {
        constexpr unsigned mask = (1u << 26) - 1;
        unsigned kind = 1 + unsigned(site) * 2 + unsigned(bed);
        uint64_t key = (uint64_t(kind) << 52) | (uint64_t(unsigned(i) & mask) << 26) | (unsigned(j) & mask);
        auto& old = cells[((unsigned(j) % side) * side + unsigned(i) % side) ^ (kind * 87 % (side * side))];
        if (old.key == key)
            return old.height;
        // The alpine footprint can sample its own lattice recursively.
        // Commit both fields only after the nested lookup has finished.
        double h = knot(site, i * spacing, j * spacing, bed);
        old = {key, h};
        return h;
    }
};
double sampledHeight(int site, double x, double z, bool bed) {
    if (!site && portDeck(x, z))
        return 0.;
    if (!site && Esplanade::covers(x, z))
        return Esplanade::height(x, z);
    if (!(std::abs(x) < 6.e7 && std::abs(z) < 6.e7) || site < 0 || site > 4)
        return knot(site, x, z, bed);
    thread_local auto storage = std::make_unique<ContactGrid>();
    auto& cache = *storage;
    if (!cache.loaded) {
        int w, h;
        if (elevationData(w, h)) {
            cache.cells.fill({});
            cache.loaded = true;
        }
    }
    int i = int(floor(x / spacing)), j = int(floor(z / spacing));
    double u = (x - i * spacing) / spacing, v = (z - j * spacing) / spacing;
    if (u == 0. && v == 0.)
        return cache.at(site, i, j, bed);
    double h0 = cache.at(site, i + 1, j, bed), h1 = cache.at(site, i, j + 1, bed);
    return u + v <= 1. ? (1. - u - v) * cache.at(site, i, j, bed) + u * h0 + v * h1
                       : (u + v - 1.) * cache.at(site, i + 1, j + 1, bed) + (1. - v) * h0 + (1. - u) * h1;
}
} // namespace
double earthFloor(double x, double z) {
    return sampledHeight(0, x, z, true);
}
double surfaceHeight(int site, double x, double z) {
    return sampledHeight(site, x, z, false);
}
double groundHeight(double x, double z) {
    return surfaceHeight(2, x, z);
}

Scenery::Scenery(int site) {
    Random rng{0x2134859u};
    const V Y(0, 1, 0), ink(.084, .117, .15), pewter(.42, .49, .52);
    auto stone = [&](V p, V size, V color, double angle) {
        rock.push_back({p, size, color, angle});
        if (size.y > .68)
            block(p, size.x * .426, size.z * .426, size.y * .49, angle);
    };
    if (site == 2) {
        // Natural mineral outcrops. Measurements are made with the player's kit.
        for (int j = 0; j < 3; j++) {
            V pos = surveySite(j);
            for (int k = 0; k < 7; k++) {
                double a = rng.range(0., 2 * pi), h = rng.range(.35, 1.55), r = rng.range(.25, 1.1);
                V col = mix(V(.27, .115, .061), V(.81, .48, .218), rng.next());
                stone(pos + right(a) * r + Y * h * .18, {h * .82, h, h * .51}, col, a);
            }
        }
        for (int i = 0; i < 1170; i++) {
            double a = rng.next() * 2 * pi, d = rng.range(19, 220);
            V p = right(a) * d;
            double r = .12 + pow(rng.next(), 3.) * (d < 114 ? .53 : 7.8);
            p.y = groundHeight(p.x, p.z) - .2 * r;
            stone(p, {r * 1.8, r * 1.51, r * 1.22}, mix(V(.29, .148, .098), V(.63, .377, .27), rng.next()), a);
        }
    } else if (site == 1) {
        for (int i = 0; i < 552; ++i) {
            double a = rng.next() * 2 * pi, d = rng.range(12, 65);
            V p = right(a) * d;
            if (std::abs(p.x) < 5. && p.z < 21.)
                continue;
            p.y = surfaceHeight(1, p.x, p.z);
            double h = .08 + pow(rng.next(), 3.) * (d > 24 ? 2.7 : .51);
            stone(p - Y * h * .18, V(2.1 * h, h, 1.45 * h),
                  mix(V(.089, .092, .113), V(.33, .306, .30), rng.next()), a);
        }
        for (int i = 0; i < 100; i++) {
            double a = rng.next() * 2 * pi, d = rng.range(59, 517);
            V p = right(a) * d;
            if (p.z > 0. && std::abs(p.x) < .7 * d)
                continue;
            double h = 1.55 + pow(rng.next(), 2.8) * 51. * smooth(d / 275.);
            for (int j = 0; j < 4; ++j) {
                double dz = rng.range(-.6, .6) * h, dx = rng.range(-.7, .7) * h;
                V q = p + V(dx, -20., dz);
                stone(q, {h * 2.23, h * 1.85 + 16., h * 1.35}, mix(ink, pewter, rng.next() * .51), a + .41 * j);
            }
        }
    } else {
        // A separate mountain valley with a navigable saddle and exposed ribs.
        for (int i = 0; i < 730; ++i) {
            V p{rng.range(-194, 194), 0, rng.range(-206, 202)};
            if (hypot(p.x, p.z) < 11 || std::abs(p.x) < 10)
                continue;
            p.y = surfaceHeight(3, p.x, p.z);
            double r = .32 + std::pow(rng.next(), 3.) * (std::abs(p.x) > 41 ? 8. : .72);
            stone(p - Y * r * .29, {r * 1.86, r * 1.65, r * 1.24}, V(.27, .286, .34), rng.range(-.84, .47));
        }
        for (int i = 0; i < 214; ++i) {
            V p{rng.range(-101, 101), 0, rng.range(-112, 170)};
            p.y = surfaceHeight(3, p.x, p.z);
            if (std::abs(p.x) < 25. || p.y > 39.)
                continue;
            double h = rng.range(3., 11.);
            // Keep the old procedural sequence so tree trunks and their
            // colliders remain at the same positions in saved games.
            float tone = float(rng.next());
            for (int k = 1; k < 8; ++k)
                rng.next();
            fir.push_back({p, h, i * .37, tone});
            block(p, h * .021, h * .021, h, 0., true);
        }
    }
}
void Scenery::block(V p, double rx, double rz, double h, double yaw, bool trunk) {
    // The collision footprint includes the pilot's radius. A boulder
    // tapers to a worn peak, while a tree trunk stays vertical.
    double size = std::max(rx, rz) + .24;
    if (std::abs(p.x) > 256. + size || std::abs(p.z) > 256. + size)
        return;
    auto id = uint16_t(solids.size());
    solids.push_back({floats(p), float(1. / (rx + .24)), float(1. / (rz + .24)), float(cos(yaw)),
                      float(sin(yaw)), float(h), trunk});
    for (int z = cell(p.z - size); z <= cell(p.z + size); ++z)
        for (int x = cell(p.x - size); x <= cell(p.x + size); ++x)
            grid[side * z + x].push_back(id);
}
double Scenery::support(double x, double z, double floor) const {
    for (auto i : grid[side * cell(z) + cell(x)]) {
        const auto& b = solids[i];
        double dx = x - b.p.x, dz = z - b.p.z;
        double u = (b.c * dx + b.s * dz) * b.radiusX, v = (b.c * dz - b.s * dx) * b.radiusZ;
        double q = u * u + v * v;
        if (q < 1.) {
            double top = b.p.y + b.height * (b.trunk ? 1. : 1. - .78 * q);
            floor = std::max(floor, top);
        }
    }
    return floor;
}
const Scenery& siteScenery(int site) {
    if (site == 3) {
        static const Scenery valley(3);
        return valley;
    }
    if (site == 2) {
        static const Scenery plain(2);
        return plain;
    }
    static const Scenery coast(1);
    return coast;
}
double Game::floorAt(V p) const {
    if (onRock())
        return MoonGround(luna.anchor, luna.mars).floor(p.x, p.z);
    if (!site()) {
        if (p.x < -7. && p.x >= -22. && fabs(p.z - 16.) <= 2. &&
            (p.y >= .315 * (p.x + 7.) - 1.86 || p.x < -18.))
            return std::max(surfaceHeight(0, p.x, p.z), .315 * (p.x + 7.));
        // Bridge decks, unlike earthworks, have navigable space below them.
        double h = earthFloor(p.x, p.z);
        if (ShuttleBoat::overPier(p) && p.x < -7. && p.y >= ShuttleBoat::pierHeight(p.x) - .34)
            h = std::max(h, ShuttleBoat::pierHeight(p.x));
        if (auto boat = nearFerry(p))
            h = std::max(h, boat->surface(p));
        if (p.y > .024 || (p.x > -9. && p.x < 52. && p.z > -88. && p.z < 38.))
            h = std::max(h, citySupport(p, &traffic.fleet));
        if (p.y > .36) {
            uint32_t mask = donorMask(p, taken);
            for (int i = 0; mask; ++i, mask >>= 1) {
                const auto& n = nodes[i];
                if (!(mask & 1u))
                    continue;
                double top = n.pos.y + n.base + n.size.y;
                if (p.y > top - .32 && top > h && n.blocks({p.x, top - .01, p.z}, 0., .1))
                    h = top;
            }
        }
        return RangeDeck::surface(p, h);
    }
    double y = surfaceHeight(site(), p.x, p.z);
    return std::max(std::abs(p.x), std::abs(p.z)) > 272. ? y : siteScenery(site()).support(p.x, p.z, y);
}

Tide tideAt(double t) {
    // Sub-primary site, synchronously rotating. Subtract the static deformation.
    // Only the small eccentric modulation of the quadrupolar tide drives the basin.
    double period = cycle();
    double cs = cos(2 * pi * std::remainder(t, period) / period);
    double q = 1. - ecc * cs;
    double staticHead =
        planetMetres * planetMetres / (gravity * massTime * massTime * orbitM * orbitM * orbitM);
    double head = staticHead * (1. / (q * q * q) - 1.);
    double range = 3. * ecc * staticHead;
    double height = -16. + head;
    double amplification = smooth((head / range + .35) / 1.25);
    double amp = 1.35 + amplification * range * 4.95;
    double speed = sqrt(gravity * (meanDepth + head + amp));
    double age = std::remainder(t - closestAt, pulse);
    // Reset only after passing behind the island. The incoming crest starts
    // beyond the rendered water grid, including at the lowest propagation speed.
    if (age > 18.)
        age -= pulse;
    double until = age <= 0 ? std::abs(age) : pulse - age;
    return {height, amp, until, 99. - age * speed, speed, period, range};
}
// The bore slows on the shelf. The quadratic travel-time correction
// corresponds to c(z) = c_deep / (1 + 2*(57-z)/53). Coast, flow and the
// shader all use this retarded phase rather than displacing the sea uphill.
double Tide::phaseDistance(double x, double z) const {
    double shelf = std::clamp(57. - z, 0., 98.);
    return z - centre + 7. * sin(.029 * x) + 2.3 * sin(.081 * x) - shelf * shelf / 53.;
}
double Tide::level(double x, double z) const {
    double h = phaseDistance(x, z);
    double k = sqrt(3. * amplitude / (4. * meanDepth * meanDepth * meanDepth));
    double fall = 1. / cosh(std::clamp(k * h * (h < 0 ? 2.96 : 1.14), -16., 16.));
    // A fraction of the broken crest runs up the saddle. The flanking
    // spurs take energy out of the incoming water and shelter the lookout.
    double wash = .307 * smooth((z + 39.) / 28.);
    double damping = wash + (1. - wash) * smooth((z + 4.) / 68.);
    damping *= 1. - .64 * smooth((std::abs(x) - 10.) / 9.) * (1. - smooth((z - 4.) / 27.));
    damping *= smooth((centre + 336.) / 198.) * (1. - smooth((centre - 1340.) / 406.));
    return height + amplitude * fall * fall * damping;
}
double nextBreaker(double t) {
    Tide q = tideAt(t);
    double next = t + q.until;
    if (q.amplitude < 30.)
        next += std::ceil((q.period - std::fmod(next, q.period)) / pulse) * pulse;
    if (next - t < 12.)
        next += pulse;
    return next - t - 12.;
}
void Game::waitOnShore(double seconds) {
    if (system != 1 || mode != Mode::Foot || phase != Phase::Ground || !mapped() || !(seconds > 0.))
        return;
    double delay = std::min(seconds, ocean().period);
    passBreakers(delay);
    earth += delay * ratio();
    proper += delay;
    stepSatellites(delay);
    swim = {};
    water = {};
    ripples.stop();
    body = {lookout, 2.38, .124};
    body.pos.y = floorAt(body.pos);
    vertical = 0.;
    say("已在高地等到所选时刻   /   M 查看潮汐");
}
void Game::sendSurvey(int primary) {
    if (primary <= 0 || primary > marsGravity)
        return;
    double& clock = primary == marsGravity   ? marsSurvey
                    : primary == moonGravity ? lunarSurvey
                                             : satellites[primary];
    if (clock >= 0.)
        return;
    clock = 0.;
    drop = {};
    dropView = false;
    drop.primary = primary;
    drop.bay = hatchAvailable() && !rack.loaded;
    if (drop.bay) {
        hatchOpen = true;
        if (hatch < .996) {
            say("正在开舱   /   卫星待分离");
            return;
        }
    }
    releaseSurvey();
}
void Game::stepHatch(double dt) {
    if (!hatchAvailable())
        hatchOpen = false;
    else if (drop.interlock())
        hatchOpen = true;
    hatch = std::clamp(hatch + dt * (hatchOpen ? .32 : -.476), 0., 1.);
    if (drop.primary && drop.age < 0. && (hatch >= .996 || !hatchOpen || rack.loaded)) {
        // A flight-mode transition can invalidate the planned berth.
        drop.bay = hatchOpen && !rack.loaded;
        releaseSurvey();
    }
}
void Game::releaseSurvey() {
    drop.age = 0.;
    drop.orbital = phase == Phase::Space && attractor() == drop.primary && flight.valid;
    V size = flight.kit.body().span;
    drop.mount = drop.bay      ? rack.deck + V(0., .458, -.17)
                 : rack.loaded ? V(size.x * .5 + .563, .476, 0.)
                               : V(0., size.y * .5 + .612, -.12);
    if (drop.orbital) {
        // Inherit velocity exactly once. The separating spacecraft, a later
        // attitude change, and the camera are not part of the probe's orbit.
        drop.seed = orbitState();
        drop.frame = vessel();
        drop.seed.r += drop.frame.turn(drop.mount) * .001;
        drop.seed.v += drop.frame.turn({.000073, .00086, -.00011});
    }
    say(drop.primary == moonGravity ? "月面测绘已启动   /   M 查看覆盖" : "测绘卫星已释放   /   M 查看覆盖");
}
bool Game::surveyPosition(V& relative) const {
    if (!drop.primary || surveyBody() != drop.primary)
        return false;
    if (drop.age < 0.) {
        relative = rack.deck + V(0., .458, -.17);
        return true;
    }
    if (drop.orbital) {
        if (phase != Phase::Space || !flight.valid)
            return false;
        const auto state = kepler(drop.seed, drop.age, gravityKm(drop.primary));
        relative = vessel().local((state.r - orbitState().r) * 1000.);
    } else {
        if (phase != Phase::Ground && !landingRock())
            return false;
        // Short launch assist for the miniature surface probe. The 18 s
        // survey is compressed independently of the local flight clocks.
        double t = drop.age;
        relative = drop.mount + V(.29 * t * t, 1.64 * t + 1.97 * t * t, -.18 * t * t);
    }
    return length(relative) < 180.;
}
void Game::stepSatellites(double dt, bool chart) {
    if (chart)
        stepHatch(dt);
    if (drop.primary && drop.age >= 0.) {
        if (chart && drop.orbital && drop.primary == attractor() && phase == Phase::Space && dt > 0. &&
            dt < 2.) {
            // The map pauses the parent ship. Move the conic's reference
            // with it while keeping the differential separation motion.
            const double mu = gravityKm(drop.primary);
            const auto p = orbitState(), a = kepler(p, dt, mu);
            auto q = kepler(drop.seed, drop.age + dt, mu);
            q.r += p.r - a.r;
            q.v += p.v - a.v;
            drop.seed = kepler(q, -(drop.age + dt), mu);
        }
        drop.age += dt;
        if (drop.age >= (drop.orbital ? 156. : 10.)) {
            drop = {};
            dropView = false;
        }
    }
    const int held = drop.age < 0. ? drop.primary : 0;
    if (held != marsGravity && marsSurvey >= 0. && marsSurvey < scanTime)
        marsSurvey = std::min(scanTime, marsSurvey + dt);
    if (held != moonGravity && lunarSurvey >= 0. && lunarSurvey < scanTime)
        lunarSurvey = std::min(scanTime, lunarSurvey + dt);
    for (int i = 1; i <= 2; ++i) {
        double& a = satellites[i];
        if (held != i && a >= 0. && a < scanTime) {
            a = std::min(scanTime, a + dt);
            if (a == scanTime && i == system)
                say("测绘完成   /   M 查看星球地表");
        }
    }
}
bool Game::expedition(Geo destination) {
    if (system || phase != Phase::Ground || mode != Mode::Foot || factory || stage < 2 ||
        std::abs(destination.lat) > pi * .5 || !std::isfinite(destination.lon + destination.lat))
        return false;
    V p = groundPoint(destination);
    if (stage == 5 && !alpine) {
        if (int id = RangeDeck::target(destination)) {
            const auto& port = spaceport(id);
            double trip = 134. + std::max(flightDistance(location(), port.place),
                                          flightDistance(geography(earthPad), port.place)) /
                                     1650.;
            launch.rangeId = id;
            earthPad = RangeDeck::cradle(id);
            ship.pos = earthPad;
            body = {earthPad + V(-6., 0, 5.), azimuth(V(6, 0, -5)), .07};
            swim = {};
            water = {};
            ripples.stop();
            ski = {};
            snowField.clear();
            panSurface = tiltSurface = vertical = velocity = 0.;
            charge = 100.;
            proper += trip;
            earth += trip;
            stepSatellites(trip);
            attach();
            say("发射场甲板    E 引导起飞    G 手动起飞");
            return true;
        }
    }
    // Dispatch from the surviving transport network. Search a bounded
    // area for clear, walkable footing, never deliver into open water.
    for (int i = 0; i < 72; ++i) {
        auto trial = p + forward(2.3999632297 * i) * (1.67 * i);
        if (flat(trial, initial) < 427.)
            trial = initial;
        trial.y = surfaceHeight(0, trial.x, trial.z);
        V local = trial - valleyOrigin();
        bool ridge = flat(trial, valleyOrigin()) < 5900.;
        if (ridge)
            local.y -= valleyDatum();
        if (trial.y < -.7 || (ridge ? (highlandObstacle(3, local, .89) ||
                                       siteScenery(3).support(local.x, local.z, local.y) > local.y + .045)
                                    : (fieldObstacle(trial, .89) || cityObstacle(trial, .89))))
            continue;
        double variation = 0.;
        for (int k = 0; k < 4; ++k) {
            V point = trial + forward(k * pi * .5) * 1.25;
            variation = std::max(variation, std::abs(surfaceHeight(0, point.x, point.z) - trial.y));
        }
        if (variation > .87)
            continue;
        double trip = 134. + flightDistance(location(), geography(trial)) / 1650.;
        body = {ridge ? local : trial, gridNorth(trial), .013};
        swim = {};
        water = {};
        ripples.stop();
        if (alpine != ridge)
            switchValley();
        ski = {};
        snowField.clear();
        vertical = velocity = 0.;
        charge = 100.;
        proper += trip;
        earth += trip;
        stepSatellites(trip);
        // Only the stock, idle car takes the settlement shuttle. Printed
        // vehicles, assemblies and any moving uncrewed car stay in the world.
        if (!ridge && flat(trial, initial) > 420. && !work.stripped && !work.pilot &&
            length(streetSpeed) < .2 && flat(car.pos, trial) > 350.) {
            for (const auto& t : nearbyTowns(trial, 155.)) {
                V d = t.local(trial);
                if (std::max(std::abs(d.x) - t.halfX(), std::abs(d.z) - t.halfZ()) > 28.)
                    continue;
                int i = std::clamp(t.xBlock(d.x), -t.nx, t.nx - 1);
                int j = std::clamp(t.zBlock(d.z), -t.nz, t.nz - 1);
                if (!t.occupied(i, j))
                    continue;
                int lane = i + (std::abs(t.xStreet(i + 1) - d.x) < std::abs(t.xStreet(i) - d.x));
                double z = std::clamp(d.z + 16., t.zStreet(j) + 12., t.zStreet(j + 1) - 12.);
                if (std::abs(z - d.z) < 6.)
                    z = std::max(t.zStreet(j) + 12., d.z - 17.);
                V parked = t.point(t.xStreet(lane) + (lane ? 1.67 : 2.27), z);
                if (!roadSample(parked.x, parked.z).paved() || cityObstacle(parked, 1.4) ||
                    flat(parked, trial) < 4.)
                    continue;
                parked.y = surfaceHeight(0, parked.x, parked.z);
                car = {parked, t.yaw};
                motion = {};
                streetSpeed = {};
                steering = wheelAngle = turnRate = lateralG = longG = roadPitch = roadBank = 0.;
                say("接驳舱着陆    C 接管随行车辆    V 无人机");
                return true;
            }
        }
        say(ridge ? "接驳舱着陆    /    P 雪岭列车" : "接驳舱着陆    /    R 返回昼岸港");
        return true;
    }
    return false;
}
void Game::switchValley() {
    std::swap(car, valleyCar);
    std::swap(streetSpeed, valleyDrift);
    alpine = !alpine;
    if (alpine)
        car.pos.y = std::max(car.pos.y, floorAt(car.pos));
    ski = {};
    snowField.clear();
    panSurface = tiltSurface = 0.;
}
void Game::enterPeaks() {
    if (system || phase != Phase::Ground || mode != Mode::Foot || factory)
        return;
    swim = {};
    water = {};
    ripples.stop();
    switchValley();
    body = alpine ? Pilot{{0, 0, 0}, 0., .035} : Pilot{initial, -.35, .046};
    vertical = velocity = 0.;
    charge = 100;
    proper += 420.;
    earth += 420.;
    stepSatellites(420.);
    say(alpine ? "雪岭    1 雪脊   2 中站   3 主峰   P 列车返回" : "昼岸港   /   列车到站");
}
} // namespace tide
