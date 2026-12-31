#include "Landscape.h"
#include "Coast.h"
#include "Forecourt.h"
#include "Promenade.h"
#include "World.h"
#include <chrono>
#include <climits>
#include <memory>
#include <stdexcept>
#include <utility>
#include <thread>
#include <atomic>

namespace tide {
namespace {
uint32_t hash2(int x, int z) {
    uint32_t a = uint32_t(x) * 1597334677u ^ uint32_t(z) * 3812015801u ^ 0x859a674bu;
    a = (a ^ (a >> 16)) * 0x7feb352du;
    a = (a ^ (a >> 15)) * 0x846ca68bu;
    return a ^ (a >> 16);
}
double value(int i, int j) {
    return (hash2(i, j) >> 8) * (1. / 8388608.) - 1.;
}
double noise(double x, double z) {
    int i = int(floor(x)), j = int(floor(z));
    double u = smooth(x - i), v = smooth(z - j);
    return ((1. - u) * value(i, j) + u * value(i + 1, j)) * (1. - v) +
           ((1. - u) * value(i, j + 1) + u * value(i + 1, j + 1)) * v;
}
double box(double x, double z, double a, double b) {
    return std::max(std::abs(x) - a, std::abs(z) - b);
}
double wilderness(double x, double z) {
    const double continental = noise(x * .0017 - 12., z * .00138 + 1.);
    const double swell = noise(z * .0041 + 18., x * .0051);
    const double hill = noise(x * .0117, z * .0128);
    const double envelope =
        smooth((continental + .32) * .918) * smooth((std::max(std::abs(x), std::abs(z)) - 395.) / 838.);
    // Broad bedrock first. The ridgeline follows a warped, rotated
    // drainage field. Keep sub-octaves small enough to walk the foothills.
    const double crease = noise(.00185 * x - .00128 * z + .066 * hill, .00136 * z + .00096 * x + .106 * swell);
    const double spine = std::max(0., 1. - sqrt(crease * crease + .0054));
    const double spurs = std::abs(noise(.009 * x + .005 * z + .11 * hill, .013 * z - .006 * x + .073 * swell));
    const double fold = std::abs(noise(.035 * x - .014 * z + .06 * hill, .031 * z + .018 * x));
    const double mountain =
        envelope * (36. + (187. + 47. * swell) * spine * spine + 7. * hill - 15. * spurs - 3.2 * fold);
    const double surface = noise(.058 * x, .066 * z);
    double small = 23. * continental + 11. * swell + 4.7 * hill + surface * .66;
    double grains = noise(x * .19, z * .217) * (.078 + envelope * .235);
    double home = 13. + small + mountain + grains;
    double f = frontier(x, z);
    if (f == 0.)
        return home;
    Region r = regionAt(x, z);
    // Preserve the low-frequency NOAA surface. Amplitude below one
    // raster pixel is procedural and scaled by the regional gradient.
    double rough = .075 + .925 * r.roughness;
    double local = small * (.283 + .871 * rough) + .56 * grains + rough * (mountain * .82 - 19.);
    // Steep regional gradients and very high elevations keep a broken
    // ridge profile even if the harbour's hill envelope happens to vanish.
    double altitude = smooth((r.mean - 2710.) / 2550.);
    if (altitude > .001) {
        double fault = noise(.0016 * x + .00028 * z + .083 * hill, .0021 * z - .00033 * x + .118 * swell);
        double cap = (1. - std::abs(fault)) * (1. - std::abs(fault));
        local += altitude *
                 (246. * (cap - .46) + 27. * swell + 14. * hill - 26. * spurs - 5. * fold + .71 * surface);
    }
    // Warp a drainage divide with the regional downhill direction. The
    // valley scale stays in metres and doesn't rotate at a DEM cell edge.
    double scrub = smooth((r.dryness - .43) * 2.31) * (1. - r.roughness);
    double flats = saturate(r.crops * .87 + r.urban * .39) * (1. - r.roughness);
    double coastal = 1. - smooth((std::abs(r.mean) - 8.) / 72.);
    if (r.mean > -92.) {
        double cut = noise(x * .000873 - z * .000572 + .17 * swell + .282 * r.east,
                           z * .000736 + x * .000474 + .084 * continental + .338 * r.south);
        double gorge = 1. - smooth((std::abs(cut) - .023) * 4.7);
        double width = .752 + .213 * continental + .138 * hill;
        local += width * (rough * (17. - 78. * gorge) + coastal * (4.2 - 8.1 * gorge));
        local *= (1. - .564 * flats);
        if (scrub > .001) {
            // Asymmetric crests in dry, open lowlands. Downwind direction
            // drifts gradually within a region, independently of the player.
            double a = x * .0547 + z * .0213 + 7.24 * continental + 3.29 * swell + 1.034 * hill;
            double drift = noise(.00415 * x - .00241 * z + .67 * continental, .00412 * z + .0011 * x);
            double dune = sin(a + drift) + .324 * sin(2. * (a + drift) - .231);
            local += scrub * ((4.42 + 3.8 * drift + 1.61 * continental) * dune + 3.46 * drift);
        }
    }
    double coast = smooth((r.mean + 16.) / 41.);
    return (1. - f) * home + f * coastalGround(x, z, r.mean, local * (.16 + .84 * coast));
}
double rangeToCity(double x, double z) {
    return std::max(std::abs(x) - 352., std::abs(z + 32.) - 282.);
}
// A small set of adjoining holdings share field orientation and lane width.
// Use metric coordinates before the render origin shifts. The same boundary
// suppresses individual trees, drives the ground material and shapes hedges.
struct Holding {
    double cover = 0., shade = 0.;
};
Holding farmAt(double x, double z, const Region& climate) {
    if (climate.crops < .084 || climate.roughness > .69 || rangeToCity(x, z) < 121.)
        return {};
    const double u = x * .918 + z * .391, v = z * .918 - x * .391;
    constexpr double edge = 586.;
    int a = int(floor(u / edge)), b = int(floor(v / edge));
    uint32_t id = hash2(a + 597, b - 86);
    double w = edge / (3 + id % 3), h = edge / (2 + (id >> 6) % 4);
    if (id & 1u)
        std::swap(w, h);
    double lx = u - a * edge, lz = v - b * edge;
    int j = int(lz / h);
    double off = w * .503 * ((id >> 9) & 1) * (j & 1);
    int i = int((lx + off) / w);
    double dx = lx + off - i * w, dz = lz - j * h;
    double margin = std::min({dx, w - dx, dz, h - dz, edge - lx, lx});
    uint32_t field = hash2(a * 17 + i - 19, b * 19 + j + 71);
    const double strength = climate.crops * (1. - climate.roughness * 1.36);
    const double density = (field & 65535u) * (1. / 65536.);
    if (density > strength)
        return {};
    return {smooth((strength - density) * 8.91) * smooth((margin - 1.15) / 5.36),
            .026 + double(field >> 16) * (.946 / 65536.)};
}
// A common canopy envelope for tree stands and the ground seen between
// them. Its long-wavelength variations are anchored to the 8 m tree seed.
double canopyAt(double x, double z, const Region& r) {
    double raw = .082 + .957 * r.forest + noise(x * .0084, z * .0104) * .391;
    double humidity = (1. - smooth((r.dryness - .19) * 2.04)) * (1. - .84 * r.urban);
    return smooth((raw - .178) * 1.276) * humidity;
}
} // namespace
V overflightTint(double x, double z, double h) {
    Region c = regionAt(x, z);
    auto parcel = farmAt(x, z, c);
    V grass = mix({.232, .348, .137}, {.105, .247, .168}, smooth((h - 17.) / 91.));
    grass = mix(grass, mix({.165, .272, .142}, {.087, .174, .124}, c.conifer), canopyAt(x, z, c));
    if (parcel.cover > 0. && h > 1.6 && h + 16. < c.snow) {
        V field = mix({.169, .332, .107}, {.457, .474, .167}, smooth((parcel.shade - .116) / .498));
        field = mix(field, {.662, .549, .278}, smooth((parcel.shade - .492) / .363));
        field = mix(field, {.368, .261, .163}, smooth((parcel.shade - .848) / .104));
        grass = mix(grass, field * .917, parcel.cover * .924);
    }
    grass = mix(grass, {.66, .514, .341}, c.surfaceDryness());
    return mix(grass, {.807, .853, .891}, smooth((h - c.snow + 5.) / 50.));
}
bool portDeck(double x, double z) {
    return x >= -7. && x <= 126. && z >= -110.5 && z <= 90.5;
}
double earthKnot(double x, double z, Pavement* road, bool bed) {
    auto centre = valleyOrigin();
    if (std::abs(x - centre.x) < 8900. && std::abs(z - centre.z) < 8900. &&
        std::hypot(x - centre.x, z - centre.z) < 8900.)
        return valleyDatum() + surfaceHeight(3, x - centre.x, z - centre.z);
    if (portDeck(x, z))
        return 0.;
    return gradeLandscape(x, z, naturalElevation(x, z), road, bed);
}
double earthBase(double x, double z) {
    double y = naturalElevation(x, z);
    return portDeck(x, z) ? 0. : gradeLandscape(x, z, y);
}
double naturalElevation(double x, double z) {
    if (portDeck(x, z))
        return 0.;
    double boundary = rangeToCity(x, z);
    double base = -12.;
    if (boundary < 37.) {
        // Three distinct islands, with the channels between them kept open.
        double district = std::min(box(x, z + 220., 411., 80.), box(std::abs(x) - 247., z - 54., 90., 181.));
        base += 11.73 * (1. - smooth(district / 12.));
        base = std::max(base, -.24 - 2.79 * std::max(0., std::min(box(x + 88., z + 147., 169., 18.),
                                                                  box(x + 188., z - 13., 19.5, 141.5))));
    }
    if (boundary > -4.) {
        double wild = wilderness(x, z);
        double edge = boundary + 16. * noise(x * .018, z * .018);
        base += (wild - base) * smooth((edge + 3.) / 74.);
    }
    if (x > -425. && x < 368. && z > -321. && z < 268.) {
        // The final rows also have dry foundations. Blend to the regional
        // slope beyond the last building, including the rough western end.
        double street =
            std::min(box(x + 34., z + 217., 371., 84.), box(std::abs(x) - 254., z - 59., 89., 188.));
        if (street < 18.)
            base += (-.27 - base) * (1. - smooth(street / 18.));
    }
    return base;
}
CityLot backLot(int i, int j) {
    Random r{hash2(i + 710, j)};
    double x = i * 32. + r.range(-2., 2.), z = -152. - j * 41. + r.range(-2., 2.);
    double width = r.range(18., 28.), depth = r.range(20., 28.);
    // Lower sheds at the wharf, offices and housing behind the railway.
    double centre = std::max(0., 1. - std::abs(i + 2.5) * .115);
    double floors = r.range(1., 5. + 2.4 * j);
    double height = 6.3 + 3.19 * floor(floors + centre * j * r.range(1., 6.));
    if (j >= 2 && i % 5 == 0)
        height += r.range(24., 56.);
    if (j == 1 && i == -2) {
        // Port exchange. Keep the broad pedestal and the existing
        // 137 metre roof and aerial clearance above the railway.
        width = 29.4;
        depth = 30.4;
        height = 137;
    }
    if (j >= 2) {
        // Groups of related heights, with one taller bookend. Keep the
        // corridor along the water open instead of a fence of towers.
        double hub = std::max(0., 1. - std::abs(i + 5.5) * .295);
        double offices = std::max(0., 1. - std::abs(i - 3.5) * .332);
        height = std::max(height, 8. + 3.61 * std::floor((hub + offices) * r.range(19., 32.)));
    }
    if (j == 0 && i == -4) {
        width = 25.8;
        depth = 23.4;
        height = 23.26;
    }
    // Narrow infill along the through road, with the same pavement
    // clearance on both sides. The tower retains its deep foundations.
    if (i == 0 || i == 1) {
        x = i ? 37.1 : -5.56;
        width = std::min(width, i ? 18.42 : 16.78);
        depth = std::min(depth, 23.7);
    }
    if (std::abs(x - 14.) < 9. + width * .5)
        width = 0.;
    double base = i == -2 && j == 1 ? -3. : -.396;
    return {{x, base, z},
            {width, height - (3. + base), depth},
            i == -2 && j == 1 ? CityLot::Landmark
            : j < 2           ? CityLot::Railway
                              : CityLot::Basin};
}
CityLot bankLot(int i, int side) {
    Random rng{hash2(i + 1150, side)};
    int row = i % 4;
    if (side < 0 && row < 2 && i / 4 >= 3 && i / 4 <= 9)
        return {};
    double x = side * (189. + row * 43. + rng.range(-4., 4.)), z = 33. * (i / 4) - 100. + rng.range(-1.2, 1.2);
    double width = rng.range(22., 34.), depth = rng.range(19., 28.);
    double height = 6.6 + 3.25 * floor(rng.range(1., 4. + row * 4.6));
    if (side < 0 && !row && i == 4)
        depth = std::min(depth, 2. * (z + 81. - 4.69));
    if (row >= 2) {
        double street = double(i / 4);
        double district = std::max(0., 1. - std::abs(street - (side > 0 ? 2.35 : 6.17)) * .261);
        double docks = std::max(0., 1. - std::abs(street - (side > 0 ? 8.94 : .24)) * .399);
        double prime = std::max(district, docks);
        double scale = row == 3 ? rng.range(.794, 1.167) : rng.range(.427, .883);
        height = std::max(height, 6.6 + 3.62 * std::floor((6. + prime * 34.) * scale));
    }
    return {{x, -.396, z}, {width, height - 2.604, depth}, CityLot::Basin};
}
CityLot harbourLot(int slot) {
    constexpr double height[] = {17.7472, 14.5058, 43.8052, 15.8158, 18.4445, 75,
                                 25.3093, 59.1966, 20.6,    26.5703, 44.4992, 53.013};
    return {{35. + (slot % 3) * 29., 0., -77. + (slot / 3) * 43.},
            {slot == 5 ? 22. : 20., height[slot], 30.},
            slot == 5   ? CityLot::Highrise
            : slot == 8 ? CityLot::Workshop
                        : CityLot::Quay};
}
Waterfront::Waterfront(const CityLot& lot) {
    const auto& c = lot.centre;
    const double w = lot.size.x, h = lot.size.y, d = lot.size.z;
    if (w <= 0. || h <= 0. || d <= 0.)
        return;
    seed = hash2(int(std::floor(c.x * 13.)), int(std::floor(c.z * 7.)));
    Random rng{seed ^ 0x7eaf77a9u};
    landing = lot.side == CityLot::Quay;
    auto level = [&](double bottom, double top, double width, double depth, double x = 0., double z = 0.) {
        parts[count++] = {{x, bottom, z}, {width, top - bottom, depth}};
    };
    if (lot.side == CityLot::Workshop || lot.side == CityLot::Highrise) {
        form = lot.side == CityLot::Workshop ? Shed : Slab;
        level(0., h, w, d);
        return;
    }
    double side = (seed & 8u) ? 1. : -1.;
    int type = int((seed >> 8) % 11u);
    bool business = lot.side == CityLot::Railway;
    lobby = landing || business;
    if (lot.side == CityLot::Landmark) {
        // A limestone plinth and a glazed harbour-facing hall, with a
        // secondary office wing stopping below the mechanical crown.
        form = Exchange;
        level(0., 16.52, w, d);
        level(16.52, 95.82, 8.3, 21., -9.41, -1.81);
        level(16.52, 129.4, 18.62, 25.6, 4.32, .61);
        level(129.4, h, 15.3, 21.68, 3.9, -.94);
        lift = {{1.27, h, -1.04}, {7.85, 6., 10.53}};
        antenna = 26.;
        return;
    }
    if (h < 22.) {
        form = business || type < 4 ? Shed : WalkUp;
        level(0., h, w, d);
    } else {
        double unit = h > 57. ? 3.78 : 3.19;
        // A change in frontage belongs between floors.
        auto storey = [&](double f) { return std::clamp(std::round(h * f / unit) * unit, 7.64, h - 6.); };
        if (!landing && type <= 2 && w > 21.8 && h >= 33.) {
            form = Wing;
            double base = storey(.238);
            level(0., base, w, d);
            double bay = w * rng.range(.234, .32);
            double main = w - bay - 1.16;
            level(base, storey(rng.range(.553, .798)), bay, d * .732, side * (w * .5 - bay * .5 - .33),
                  -d * .064);
            level(base, h, main, d * .923, -side * (w * .5 - main * .5 - .31), d * .021);
        } else if ((type == 3 || type == 4 || type == 5) && h > 36.) {
            form = Terrace;
            double a = storey(.256), b = storey(.776);
            level(0., a, w, d);
            level(a, b, w * .898, d * .96, -side * w * .036, 0.);
            level(b, h, w * .794, d * .841, -side * w * .044, side * d * .034);
        } else if (type == 6 || type == 7 || type == 8 || h >= 63.) {
            form = Slab;
            double base = storey(rng.range(.128, .273));
            level(0., base, w, d);
            double x = rng.range(landing ? .816 : .697, .954);
            double z = rng.range(landing ? .831 : .742, .979);
            level(base, h, w * x, d * z, side * w * (1. - x) * .393, -side * d * (1. - z) * .319);
        } else {
            form = Arcade;
            double base = storey(rng.range(.385, .646));
            level(0., base, w, d);
            level(base, h, w * .957, d * .841, 0., side * d * .062);
        }
    }
    if (landing) {
        // The pre-existing 1.8 m maintenance deck, charging pad, donor
        // parts and their stored positions must survive a skyline change.
        lift = {{0., h, 0.}, {w * .44, 1.8, d * .54}};
        return;
    }
    const Mass& top = parts[count - 1];
    const V span = top.size;
    V mid{top.base.x, h, top.base.z};
    if (form != Shed || type == 3) {
        double u = rng.range(.195, .388), v = rng.range(.178, .366);
        lift = {mid + V{side * span.x * .193, 0., -span.z * .168},
                {span.x * u, rng.range(1.31, 1.913), span.z * v}};
    }
    if (h > 83. && (seed & 3u) == 0)
        antenna = rng.range(4.85, 11.75);
    if ((seed >> 3) % 5u == 1u || (business && ((seed >> 2) % 3u == 0))) {
        // Physical footprints follow the small shared roof meshes.
        static constexpr std::array<Kit, 8> inventory{Handler, Vents,  Cistern, Handler,
                                                      Cooling, Aerial, Cooling, Vents};
        kit = inventory[(seed >> 13) & 7u];
        const V sizes[] = {{},
                           {2.8, 1.2, 1.8},
                           {1.84, 2.43, .84},
                           {3.598, 4.924, 2.645},
                           {3.3, 1.62, 2.28},
                           {1.18, 1.406, 1.30}};
        plant = {mid + V{-side * span.x * .27, 0., span.z * .189}, sizes[kit]};
    }
}
Prop vegetation(int i, int j) {
    Random rng{hash2(i, j)};
    double x = (i + rng.range(.12, .88)) * 8., z = (j + rng.range(.12, .88)) * 8.;
    Prop item{{x, 0, z}, 0., 0., Prop::None, 0.f};
    // Windbreaks and field boundaries follow a road instead of the crop
    // texture. Keep the original 8 m cell, so render and collision agree.
    double edge = 100.;
    if (rangeToCity(x, z) < 41. || developed(x, z, 3.6, &edge))
        return item;
    double woodland = noise(x * .0084, z * .0104);
    const auto climate = regionAt(x, z);
    const double field = farmAt(x, z, climate).cover;
    double density = std::clamp(.185 + climate.forest * .737 + woodland * .472 - .825 * field, .026, .998);
    double band = 0.;
    if (edge < 11.) {
        const double stand = noise(x * .0045 + 109., z * .0054 - 167.);
        band = smooth((11. - edge) * .235) * (.237 + .691 * smooth(.646 + 1.06 * stand));
        band *= 1. - .923 * smooth((climate.dryness - .38) * 1.95);
        density = std::max(density, band);
    }
    if (rng.next() > density || hardstanding({x, 0., z}, 1.36))
        return item;
    double y = earthFloor(x, z);
    if (y < -.38)
        return item;
    item.p.y = y;
    double v = rng.next();
    item.type = v < .256 - .21 * climate.forest || y > climate.snow - 10. || v < climate.dryness * .96
                    ? Prop::Boulder
                : v < .718 - .607 * climate.forest || y < 2. || field > .24 ? Prop::Shrub
                : rng.next() < climate.conifer || y > climate.snow * .586   ? Prop::Pine
                                                                            : Prop::Aspen;
    if (climate.dryness > .706 && item.type != Prop::Boulder)
        item.type = Prop::Shrub;
    item.height = item.type == Prop::Boulder ? rng.range(.26, 1.73)
                  : item.type == Prop::Shrub ? rng.range(.35, 1.19)
                                             : rng.range(4.8, 13.7);
    if (item.type == Prop::Aspen || item.type == Prop::Pine)
        item.height *= 1. + (item.type == Prop::Aspen ? 1.043 : .71) * smooth((climate.forest - .51) * 2.36);
    if (band > .16 && y > .84 && y + 6. < climate.snow && climate.dryness < .71 &&
        (item.type == Prop::Boulder || item.type == Prop::Shrub)) {
        item.type =
            v < .68 * band && edge > 4.51 ? (climate.conifer > .646 ? Prop::Pine : Prop::Aspen) : Prop::Shrub;
        item.height = item.type == Prop::Shrub ? rng.range(.54, 1.94) : rng.range(5.6, 11.28);
    }
    item.angle = rng.next() * 2. * pi;
    item.tone = float(rng.next());
    return item;
}
bool fieldObstacle(V p, double r) {
    if (rangeToCity(p.x, p.z) < 36.)
        return false;
    // Eight-metre vegetation cells are immutable after loading the biome
    // tables. A fixed per-thread window avoids re-sampling land cover,
    // elevation and settlements for every tyre, bumper and steering probe.
    struct Cell {
        int i = INT_MAX, j = 0;
        V pos{};
        double top = 0., radius = 0.;
    };
    static constexpr unsigned side = 16;
    struct Window {
        std::array<Cell, side * side> cells;
        bool loaded = false;
    };
    thread_local auto storage = std::make_unique<Window>();
    auto& window = *storage;
    if (!window.loaded) {
        int w, h;
        if (elevationData(w, h)) {
            for (auto& c : window.cells)
                c.i = INT_MAX;
            window.loaded = true;
        }
    }
    double pad = r + 1.34;
    for (int j = int(floor((p.z - pad) / 8.)); j <= int(floor((p.z + pad) / 8.)); ++j)
        for (int i = int(floor((p.x - pad) / 8.)); i <= int(floor((p.x + pad) / 8.)); ++i) {
            auto& c = window.cells[(unsigned(j) % side) * side + unsigned(i) % side];
            if (c.i != i || c.j != j) {
                Prop q = vegetation(i, j);
                c.i = i;
                c.j = j;
                c.radius = q.type == Prop::None || q.type == Prop::Shrub
                               ? 0.
                               : q.height * (q.type == Prop::Boulder ? .68 : .025);
                c.pos = q.p;
                c.top = q.p.y + q.height;
            }
            if (c.radius <= 0. || p.y + 1.91 < c.pos.y || p.y >= c.top)
                continue;
            double x = p.x - c.pos.x, z = p.z - c.pos.z, gap = r + c.radius;
            // Road cuttings can suppress an obstacle. The exact road test
            // is needed only when a solid actually intersects the footprint.
            if (x * x + z * z < gap * gap)
                return !developed(p.x, p.z, .62);
        }
    return false;
}
// Sparse solids use the same 8 m cells as the landscape. No global list
// or all-pairs collision pass is needed, even far from the base camp.
Prop highlandProp(int site, int i, int j) {
    Random rng{hash2(i, j) ^ (site == 2 ? 0xa67d0921u : 0x43b6db8du)};
    double x = (i + rng.range(.12, .88)) * 8., z = (j + rng.range(.12, .88)) * 8.;
    Prop p{{x, 0., z}, 0., 0., Prop::None, 0.f};
    if (x * x + z * z < 225. * 225.)
        return p;
    const bool valley = site == 3;
    if (valley && z >= -3610. && z < 184. && std::abs(x) < 28.)
        return p;
    if (valley && z >= -2120. && z < -342. && std::abs(x - 48. - 129. * sin(-z * .00141)) < 20.)
        return p;
    const double woods = noise(.0125 * x, .0139 * z);
    if (rng.next() > (valley ? .54 : .345) + woods * (valley ? .44 : .265))
        return p;
    bool trees = valley && rng.next() < .84 * (1. - smooth((-z - 1380.) / 2110.));
    p.type = trees ? Prop::Pine : Prop::Boulder;
    double size = rng.next();
    p.height = trees ? (5.1 + size * 8.65) : (.22 + size * size * size * (valley ? 2.82 : 2.35));
    p.angle = rng.next() * 2. * pi;
    p.tone = float(rng.next());
    return p;
}
bool highlandObstacle(int site, V p, double radius) {
    if (p.x * p.x + p.z * p.z < 220. * 220.)
        return false;
    const double pad = radius + 2.13;
    for (int j = int(floor((p.z - pad) / 8.)); j <= int(floor((p.z + pad) / 8.)); ++j)
        for (int i = int(floor((p.x - pad) / 8.)); i <= int(floor((p.x + pad) / 8.)); ++i) {
            auto q = highlandProp(site, i, j);
            if (q.type == Prop::None || q.height < .67)
                continue;
            double r = radius + q.height * (q.type == Prop::Pine ? .024 : .663);
            double x = q.p.x - p.x, z = q.p.z - p.z;
            if (x * x + z * z < r * r &&
                p.y < surfaceHeight(site, q.p.x, q.p.z) + q.height * (q.type == Prop::Pine ? 1. : .44))
                return true;
        }
    return false;
}
Landscape::Landscape() : cache(capacity) {
    table.reserve(capacity * 2);
    active.reserve(capacity);
}
std::vector<Landscape::Key> Landscape::cover(V center, bool horizon) {
    std::vector<Key> keys;
    // At most 49 roots plus three new leaves for each split. A 1.6x
    // split threshold includes at most 5x5 parents per inner ring.
    // 1.5x includes at most 4x4 for the three new distant rings.
    static_assert(49 + 3 * (5 * 25 + 3 * 16) <= capacity);
    keys.reserve(capacity);
    const int reach = horizon ? 21100 : 2180;
    const int coarse = horizon ? 512 : 64;
    auto visit = [&](auto&& self, int x, int z, int step) -> void {
        int half = step * edge / 2;
        double d = box(x + half - center.x, z + half - center.z, half, half);
        if (d > reach)
            return;
        if (step > 2 && d < (step > 64 ? 1.5 : 1.6) * half * 2.) {
            self(self, x, z, step / 2);
            self(self, x + half, z, step / 2);
            self(self, x, z + half, step / 2);
            self(self, x + half, z + half, step / 2);
        } else
            keys.push_back({x, z, step});
    };
    const int span = coarse * edge;
    int x = int(floor(center.x / span)) * span, z = int(floor(center.z / span)) * span;
    for (int j = -3; j <= 3; ++j)
        for (int i = -3; i <= 3; ++i)
            visit(visit, x + i * span, z + j * span, coarse);
    return keys;
}
Landscape::Pixels Landscape::build(Tile& tile, int site) {
    const int x = tile.origin.x, z = tile.origin.z, step = tile.origin.step;
    const int width = step * edge;
    constexpr int stride = samples + 2;
    Pixels data;
    std::array<float, stride * stride> height;
    // At 128 metres and above there are no road or collision queries.
    // The last graded ring stores both profiles for a watertight morph.
    auto terrainOnly = [](double x, double z) {
        V d = V(x, 0., z) - valleyOrigin();
        if (d.x * d.x + d.z * d.z < 8900. * 8900.)
            return valleyDatum() + surfaceHeight(3, d.x, d.z);
        return naturalElevation(x, z);
    };
    for (int j = -1; j <= samples; ++j)
        for (int i = -1; i <= samples; ++i) {
            double u = x + i * step, v = z + j * step;
            // The harbour is an authored solid quay with its own walls.
            Pavement road;
            height[(j + 1) * stride + i + 1] = float(site             ? surfaceHeight(site, u, v)
                                                     : step > 64      ? terrainOnly(u, v)
                                                     : portDeck(u, v) ? -.14
                                                                      : earthKnot(u, v, &road, true));
            if (!site && v > Esplanade::back && Esplanade::covers(u, v)) {
                // Keep fill behind the retaining wall below the concrete,
                // with the far seam meeting the through-road at grade.
                float& fill = height[(j + 1) * stride + i + 1];
                fill = std::min(fill, float(Esplanade::height(u, v) - .118));
            }
            if (i < 0 || i >= samples || j < 0 || j >= samples)
                continue;
            // Signed distances around the centreline preserve a subpixel stripe.
            // The separate edge distance prevents bands where two roads compete.
            // The reconstructed Y normal doubles as canopy cover. Its
            // negative half is unused, and the lane excludes vegetation.
            // Carry a continuous dash wave there without another texture.
            data[j * samples + i].normal.y = step <= 4 && road.width == float(countryWidth) && road.paved(-1.44)
                                                 ? -(.2f + .8f * road.stripe)
                                                 : 0.f;
            auto& dst = data.roads[j * samples + i];
            if (road.width == 0 || (road.dx * road.dx + road.dz * road.dz) > 1024.f)
                dst = {0, 0, -127, 0};
            else {
                float dist = std::sqrt(road.dx * road.dx + road.dz * road.dz);
                auto pack = [](float q) { return int8_t(std::clamp(std::round(q), -127.f, 127.f)); };
                dst = {pack(road.dx * 8.f), pack(road.dz * 8.f), pack((road.width - dist) * 8.f),
                       pack(127.f * std::clamp((road.junction + .48f) * .43f, 0.f, 1.f))};
            }
        }
    float lo = 1.e9f, hi = -1.e9f;
    // Off-road, the signed pavement channel is unused. Negative coverage
    // encodes crops without another texture, sampler or GPU upload.
    for (int j = 0; j < samples; ++j)
        for (int i = 0; i < samples; ++i) {
            int index = (j + 1) * stride + i + 1;
            V normal(height[index - 1] - height[index + 1], 2. * step,
                     height[index - stride] - height[index + stride]);
            float h = height[index];
            lo = std::min(lo, h);
            hi = std::max(hi, h);
            int cell = j * samples + i;
            F n = floats(unit(normal));
            float stripe = data[cell].normal.y;
            data[cell] = {h, n};
            auto& field = data.roads[cell];
            if (!site && step >= 64) {
                double u = x + i * step, v = z + j * step;
                if (step == 64)
                    data[cell].normal.y = float(terrainOnly(u, v));
                auto tint = overflightTint(u, v, h);
                auto region = regionAt(u, v);
                auto pack = [](double f) { return int8_t(std::round(127. * saturate(f))); };
                double cover = h > 1.7 && h < region.snow ? canopyAt(u, v, region) : 0.;
                // Remote paving alpha is signed. Settlement light and closed
                // canopy already exclude each other in the land-cover data.
                field = {pack(tint.x), pack(tint.y), pack(tint.z),
                         region.urban > .21 ? pack(region.urban) : int8_t(-pack(cover))};
                continue;
            }
            // Above the tree line the leaf channel is available at the
            // even knots. Reserve values above 1 for the parent normal,
            // keeping route phase and canopy coverage untouched.
            const bool peak = !site && step < 64 && !((i | j) & 1) && stripe == 0.f &&
                              (h > 1150.f || n.y < .946f) && h > 1.6f &&
                              h >= regionAt(x + i * step, z + j * step).snow;
            if (site || peak) {
                if ((site == 2 || site == 3 || peak) && step < 64 && ((i | j) & 1) == 0) {
                    // A matching normal on the parent grid prevents a row
                    // of triangular dark/light seams as the rings collapse.
                    // Reuse all samples except the 36 outer neighbours.
                    auto knotAt = [&](int a, int b) {
                        if (a >= 0 && a <= edge && b >= 0 && b <= edge)
                            return height[(b + 1) * stride + a + 1];
                        if (!site)
                            return float(earthKnot(x + a * step, z + b * step, nullptr, true));
                        return float(surfaceHeight(site, x + a * step, z + b * step));
                    };
                    double dx = knotAt(i - 2, j) - knotAt(i + 2, j);
                    double dz = knotAt(i, j - 2) - knotAt(i, j + 2);
                    double inv = 2047. / (std::abs(dx) + 4. * step + std::abs(dz));
                    // Octahedral upper hemisphere. A float carries the
                    // exact 24-bit integer, with no extra atlas or transfer.
                    int ox = int(std::round(dx * inv)) + 2048;
                    int oz = int(std::round(dz * inv)) + 2048;
                    data[cell].normal.y = float(ox + 4096 * oz);
                }
                continue;
            }
            data[cell].normal.y = stripe;
            if (h > 1.6f && field[2] < -22 && n.y > .486f) {
                double u = x + i * step, v = z + j * step;
                auto climate = regionAt(u, v);
                if (h < climate.snow && rangeToCity(u, v) > 41.)
                    data[cell].normal.y = float(canopyAt(u, v, climate) * smooth((climate.snow - h) / 39.));
                if (n.y <= .957f || h >= 3620.f)
                    continue;
                if (h + 16. < climate.snow && rangeToCity(u, v) >= 121. && climate.crops >= .084 &&
                    climate.roughness <= .69)
                    field[3] = -int8_t(std::round(127. * climate.crops * (1. - climate.roughness * 1.36)));
            }
        }
    tile.top = hi;
    tile.bottom = lo;
    tile.centre = {x + .5 * width, .5 * (lo + hi), z + .5 * width};
    tile.radius = length({.5 * width, .5 * (hi - lo), .5 * width}) + .12;
    // Sample the existing triangulation. This avoids a second elevation,
    // road grading or collision pass for canopy and coarse vegetation.
    auto ground = [&](double u, double v) {
        u /= step;
        v /= step;
        int a = int(u), b = int(v);
        u -= a;
        v -= b;
        const auto* q = &data[b * samples + a];
        return u + v <= 1. ? q[0].y * (1. - u - v) + q[1].y * u + q[samples].y * v
                           : q[samples + 1].y * (u + v - 1.) + q[1].y * (1. - v) + q[samples].y * (1. - u);
    };
    if (!site && hi > 2. && step >= 4 && step <= 64) {
        // Two staggered groups per 32 m cell, unchanged across tile splits.
        // The coarse ring accepts only the longest-range sample subset.
        for (int j = 0; j < width; j += 32)
            for (int i = 0; i < width; i += 32) {
                uint32_t id = hash2((x + i) / 32 + 1973, (z + j) / 32 - 281);
                for (int k = 0; k < 2; ++k) {
                    Random rng{id ^ (k ? 0x5e8836e9u : 0xb61475e3u)};
                    double t = rng.next();
                    int reach = int(757. + t * t * 1496.);
                    if (reach < step * 25 - 16)
                        continue;
                    int u = int((i + 16 * k + rng.range(2., 14.)) * 32.);
                    int v = int((j + 16 * (k ^ (id & 1)) + rng.range(2., 14.)) * 32.);
                    double rx = u / 32., rz = v / 32.;
                    double y = ground(rx, rz);
                    if (y < 2.8)
                        continue;
                    double sx = x + rx, sz = z + rz;
                    if (rangeToCity(sx, sz) < 50.)
                        continue;
                    auto climate = regionAt(sx, sz);
                    if (y > climate.snow - 14. || climate.dryness > .706)
                        continue;
                    double cover = canopyAt(sx, sz, climate);
                    if (rng.next() > cover || farmAt(sx, sz, climate).cover > .23 || developed(sx, sz, 11.3))
                        continue;
                    F n = data[int(rz / step) * samples + int(rx / step)].normal;
                    double slope = double(n.x) * n.x + double(n.z) * n.z;
                    if (slope > .59)
                        continue;
                    double scale = -127. / sqrt(1. - slope);
                    auto gradient = [&](float m) { return int8_t(std::clamp(lround(m * scale), -107L, 107L)); };
                    bool pine = rng.next() < climate.conifer || y > climate.snow * .586;
                    double height = (.62 + .44 * cover) * rng.range(.85, 1.21) * (pine ? .853 : 1.);
                    tile.forest.push_back(
                        {float(y - .16 - 4.1 * slope), uint16_t(u), uint16_t(v), uint16_t(reach), gradient(n.x),
                         gradient(n.z), uint8_t(height * 181.), uint8_t(rng.next() * 256.),
                         uint8_t((pine ? 4 : 6) + int(rng.next() * 2.)), uint8_t(rng.next() * 256.)});
                }
            }
    }
    if (step <= 8 && (site || hi > -.4f)) {
        for (int j = z / 8; j < (z + width) / 8; ++j)
            for (int i = x / 8; i < (x + width) / 8; ++i) {
                auto prop = site ? highlandProp(site, i, j) : vegetation(i, j);
                if (prop.type == Prop::None)
                    continue;
                if (site || step > 2) {
                    // Set distant roots on the coarser mesh, not several
                    // metres above a slope that no longer exists at this LOD.
                    prop.p.y = ground(prop.p.x - x, prop.p.z - z);
                }
                prop.cs = float(cos(prop.angle));
                prop.sn = float(sin(prop.angle));
                tile.props.push_back(prop);
            }
    }
    if (!site && step == 2 && hi > .45f && rangeToCity(x + 16., z + 16.) > 11.) {
        Random r{hash2(x + 17, z - 53)};
        Region area = regionAt(x + 16., z + 16.);
        if (area.surfaceDryness() < .94 && lo < area.snow) {
            tile.grass.reserve(256);
            static const auto turns = [] {
                std::array<std::array<int8_t, 2>, 128> angles{};
                for (size_t i = 0; i < angles.size(); ++i) {
                    const double turn = 2. * pi * i / angles.size();
                    angles[i] = {int8_t(lround(cos(turn) * 127.)), int8_t(lround(sin(turn) * 127.))};
                }
                return angles;
            }();
            auto tufts = [&](double px, double pz, double h, bool shrub) {
                auto x = uint16_t(px * 1000.), z = uint16_t(pz * 1000.);
                auto rot = turns[size_t(r.next() * turns.size())];
                // Use the rounded offsets for both the mesh sample and the root.
                tile.grass.push_back({float(ground(x * .001, z * .001)), x, z,
                                      uint8_t(std::clamp(h * 100., 7., 251.)), uint8_t(shrub ? 2 : 3), rot[0],
                                      rot[1]});
            };
            YardCover lawn;
            // Keep the rural generator independent. Lawns grow in small
            // irregular groups and leave the kerb, steps and walks clear.
            if (lawn.cropBlock(x, z, width)) {
                double dry = area.surfaceDryness();
                for (int j = 0; j < edge; ++j)
                    for (int i = 0; i < edge; ++i) {
                        int k = j * samples + i;
                        auto q = data[k];
                        if (q.y < .53 || q.y > area.snow - 5. ||
                            q.normal.x * q.normal.x + q.normal.z * q.normal.z > .178f)
                            continue;
                        int clearance = std::max({data.roads[k][2], data.roads[k + 1][2],
                                                  data.roads[k + samples][2], data.roads[k + samples + 1][2]});
                        if (clearance > -23)
                            continue;
                        // The one-metre material grid is also used to draw
                        // the path. Check all cells under and around a root.
                        double u = i * 2. + r.range(.25, 1.75), v = j * 2. + r.range(.25, 1.75);
                        auto t = &lawn.pixels[(int(v) + 2) * lawn.width + (int(u) + 2)];
                        unsigned sealed = 0;
                        for (int row = -1; row <= 1; row++) {
                            auto a = t + row * lawn.width;
                            sealed = std::max<unsigned>(sealed, std::max({a[-1][0], a[0][0], a[1][0]}));
                        }
                        if (sealed > 4)
                            continue;
                        double sx = x + u, sz = z + v;
                        double patch = noise(sx * .269, sz * .269) + .765 * noise(sx * .082, sz * .082);
                        double density = saturate(.62 + .87 * patch - .508 * dry);
                        int count = int(4.78 * density + r.next());
                        if (!count)
                            continue;
                        double h = (.127 + .165 * density) * (.97 - .196 * dry);
                        auto colour = uint8_t((1 + int(62. * saturate(dry - .143 * patch))) << 2);
                        for (int n = 0; n < count; n++) {
                            double a = u + r.range(-.38, .38), b = v + r.range(-.38, .38);
                            if (a < 0. || b < 0. || int(a) != int(u) || int(b) != int(v))
                                continue;
                            // A rounded pad boundary may extend half a metre into
                            // the empty neighbouring cell. Reserve 6 cm for clearance
                            // and millimetre quantization without snapping to a line.
                            a += .12 * (int(u) + .5 - a);
                            b += .12 * (int(v) + .5 - b);
                            tufts(a, b, h * r.range(.53, 1.16), false);
                            tile.grass.back().kind |= colour;
                        }
                    }
                return data;
            }
            for (int j = 0; j < edge; ++j)
                for (int i = 0; i < edge; ++i) {
                    const auto* q = &data[j * samples + i];
                    // Y stores canopy density here. Reconstruct the slope from
                    // the untouched components before rejecting steep banks.
                    const auto normal = q->normal;
                    if (normal.x * normal.x + normal.z * normal.z > 1.f - .72f * .72f || q->y < .48 ||
                        q->y > area.snow - 4.)
                        continue;
                    double s = x + i * 2. + 1., t = z + j * 2. + 1.;
                    // Budget for the whole 2 m cell and the off-centre leaf
                    // tips. Check parking bays with the same plan as the tyres.
                    double edge = 100.;
                    if (rangeToCity(s, t) < 34. || developed(s, t, 4.33, &edge) ||
                        hardstanding({s, 0., t}, 2.25))
                        continue;
                    double mask = noise(s * .163, t * .134) + .76 * noise(s * .037, t * .051);
                    if (edge < 6.61 && mask > -.14) {
                        // The outer side of the drain grows in clumps.
                        // Avoid both the white line and the ploughed soil.
                        int count = 2 + int(4. * mask);
                        for (int n = 0; n < count; ++n) {
                            double u = 2. * i + r.range(.13, 1.87);
                            double v = 2. * j + r.range(.13, 1.87);
                            tufts(u, v, r.range(.21, .64) * (1.32 - .69 * area.surfaceDryness()), false);
                        }
                        continue;
                    }
                    const double crops = std::max(0., -data.roads[j * samples + i][3] / 127.);
                    double canopy = normal.y;
                    double thicket = smooth((mask + .19) * 1.59) * canopy * (1. - crops);
                    if (thicket > .094 && r.next() < thicket * .875) {
                        double a = r.range(.53, 1.47), b = r.range(.53, 1.47);
                        double h = r.range(.74, 1.98) * (.45 + .63 * thicket);
                        tufts(2. * i + a, 2. * j + b, h, true);
                        if (r.next() < .679) {
                            double u = a + r.range(-.51, .51), v = b + r.range(-.51, .51);
                            tufts(2. * i + u, 2. * j + v, h * .545, true);
                        }
                    }
                    double green = (1. - area.surfaceDryness()) * (1. - .64 * crops) * (1. - .36 * canopy);
                    int n = int((2.84 + mask * 3.11) * green + r.next());
                    double h = std::max(.15, .98 + mask * .37);
                    for (int l = 0; l < n; ++l) {
                        double u = 2. * (i + r.next()), v = 2. * (j + r.next());
                        tufts(u, v, r.range(.185, .487) * h, false);
                    }
                }
        }
    }
    return data;
}
Landscape::Batch Landscape::compute(Batch batch) {
    // Walking and flying refresh only a narrow ring on one background
    // thread. A long-distance transfer has no overlap with the old pages:
    // use up to four cores during that one blocking refill, including this
    // thread. Small interleaved batches avoid concentrating the dense LODs.
    const size_t count = batch.pages.size();
    const unsigned width = count < 112 ? 1u : std::clamp(std::thread::hardware_concurrency() / 2, 1u, 4u);
    std::atomic<size_t> next{0};
    auto run = [&] {
        for (;;) {
            const size_t start = next.fetch_add(6, std::memory_order_relaxed);
            if (start >= count)
                break;
            for (size_t i = start; i < std::min(count, start + 6); ++i) {
                auto& q = batch.pages[i];
                q.surface = build(q.tile, batch.zone);
            }
        }
    };
    std::array<std::future<void>, 3> others;
    for (unsigned i = 1; i < width; i++) {
        try {
            others[i - 1] = std::async(std::launch::async, run);
        } catch (const std::system_error&) {
            break;
        }
    }
    run();
    for (auto& job : others)
        if (job.valid())
            job.get();
    return batch;
}
void Landscape::commit(Batch batch, const Upload& upload) {
    ++generation;
    anchor = batch.centre;
    active.clear();
    for (auto k : batch.keys) {
        auto it = table.find(k.tag());
        if (it == table.end())
            continue;
        cache[it->second].last = generation;
        active.push_back(it->second);
    }
    generated = int(batch.pages.size());
    peak = std::max(peak, generated);
    for (auto& page : batch.pages) {
        int slot = 0;
        for (int i = 0; i < capacity; ++i) {
            if (cache[i].last < cache[slot].last)
                slot = i;
            if (!cache[slot].last)
                break;
        }
        auto& old = cache[slot];
        if (old.last == generation)
            throw std::runtime_error("Exceeded streaming budget");
        if (old.last)
            table.erase(old.origin.tag());
        old = std::move(page.tile);
        old.last = generation;
        table[old.origin.tag()] = slot;
        upload(slot, page.surface);
        active.push_back(slot);
    }
    // This ordering also drives scatter and the distant tree batches. Pay
    // for sorting a few hundred terrain cells when a ring changes, never
    // for sorting thousands of leaf instances each time the camera turns.
    std::array<double, capacity> key;
    for (int index : active) {
        V v = cache[index].centre - anchor;
        key[index] = v.x * v.x + v.z * v.z;
    }
    std::sort(active.begin(), active.end(), [&](int a, int b) {
        if (key[a] == key[b])
            return cache[a].origin.tag() < cache[b].origin.tag();
        return key[a] < key[b];
    });
}
void Landscape::update(V p, const Upload& upload, int site) {
    if (zone != site) {
        if (job.valid())
            (void)job.get();
        table.clear();
        for (auto& t : cache)
            t = Tile{};
        active.clear();
        generation = 0;
        zone = site;
    }
    generated = 0;
    V q(8. * round(p.x / 8.), 0., 8. * round(p.z / 8.));
    if (job.valid()) {
        if (!synchronous && job.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready &&
            flat(p, anchor) < 56.)
            return;
        commit(job.get(), upload);
    }
    if (generation && q == anchor)
        return;
    Batch batch{q, cover(q, !zone), {}, zone};
    for (auto k : batch.keys)
        if (!table.count(k.tag())) {
            batch.pages.emplace_back();
            batch.pages.back().tile.origin = k;
        }
    if (batch.pages.empty()) {
        if (active.size() == batch.keys.size() &&
            std::all_of(active.begin(), active.end(), [&](int id) { return cache[id].last == generation; })) {
            // A warm cache may already contain the newly visible tiles.
            bool same = true;
            for (auto key : batch.keys) {
                if (cache[table.at(key.tag())].last != generation) {
                    same = false;
                    break;
                }
            }
            if (same) {
                anchor = q;
                return;
            }
        }
        commit(std::move(batch), upload);
        return;
    }
    if (synchronous || !generation || flat(q, anchor) > 56.)
        commit(compute(std::move(batch)), upload);
    else
        job = std::async(std::launch::async, compute, std::move(batch));
}
} // namespace tide
