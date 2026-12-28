#include "Landscape.h"
#include "World.h"
#include <chrono>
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
    double coast = smooth((r.mean + 16.) / 41.);
    return (1. - f) * home + f * (r.mean - 2. + local * (.16 + .84 * coast));
}
double rangeToCity(double x, double z) {
    return std::max(std::abs(x) - 352., std::abs(z + 32.) - 282.);
}
} // namespace
bool portDeck(double x, double z) {
    return x >= -7. && x <= 126. && z >= -110.5 && z <= 90.5;
}
double earthKnot(double x, double z, Pavement* road) {
    auto centre = valleyOrigin();
    if (std::abs(x - centre.x) < 8900. && std::abs(z - centre.z) < 8900. &&
        std::hypot(x - centre.x, z - centre.z) < 8900.)
        return valleyDatum() + surfaceHeight(3, x - centre.x, z - centre.z);
    if (portDeck(x, z))
        return 0.;
    return gradeLandscape(x, z, naturalElevation(x, z), road);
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
    return base;
}
CityLot backLot(int i, int j) {
    Random r{hash2(i + 710, j)};
    double x = i * 32. + r.range(-2., 2.), z = -152. - j * 41. + r.range(-2., 2.);
    double width = r.range(18., 28.), depth = r.range(20., 28.);
    // Lower sheds at the wharf, offices and housing behind the railway.
    double centre = std::max(0., 1. - std::abs(i + 2.5) * .115);
    double height = 6.3 + 3.19 * floor(r.range(1., 5. + 2.4 * j) + centre * j * r.range(1., 6.));
    if (j >= 2 && i % 5 == 0)
        height += r.range(24., 56.);
    if (j == 1 && i == -2) {
        width = depth = 16;
        height = 137;
    }
    if (j == 0 && i == -4) {
        width = 25.8;
        depth = 23.4;
        height = 23.26;
    }
    if (std::abs(x - 14.) < 9. + width * .5)
        width = 0.;
    return {{x, -3., z}, {width, height, depth}};
}
CityLot bankLot(int i, int side) {
    Random rng{hash2(i + 1150, side)};
    int row = i % 4;
    double x = side * (189. + row * 43. + rng.range(-4., 4.)), z = 33. * (i / 4) - 100. + rng.range(-1.2, 1.2);
    double width = rng.range(22., 34.), depth = rng.range(19., 28.);
    double height = 6.6 + 3.25 * floor(rng.range(1., 4. + row * 4.6));
    if (row == 3 && (i / 4 + (side < 0)) % 3 == 1)
        height = rng.range(110., 162.);
    if (row == 2 && i / 4 == 6)
        height = 94.;
    return {{x, -3., z}, {width, height, depth}};
}
CityLot harbourLot(int slot) {
    constexpr double height[] = {17.7472, 14.5058, 43.8052, 15.8158, 18.4445, 75,
                                 25.3093, 59.1966, 20.6,    26.5703, 44.4992, 53.013};
    return {{35. + (slot % 3) * 29., 0., -77. + (slot / 3) * 43.}, {slot == 5 ? 22. : 20., height[slot], 30.}};
}
Prop vegetation(int i, int j) {
    Random rng{hash2(i, j)};
    double x = (i + rng.range(.12, .88)) * 8., z = (j + rng.range(.12, .88)) * 8.;
    Prop item{{x, 0, z}, 0., 0., Prop::None, 0.f};
    if (rangeToCity(x, z) < 41. || developed(x, z, 3.6))
        return item;
    double woodland = noise(x * .0084, z * .0104);
    if (rng.next() > .52 + woodland * .47)
        return item;
    double y = surfaceHeight(0, x, z);
    if (y < -.38)
        return item;
    item.p.y = y;
    double v = rng.next();
    auto climate = regionAt(x, z);
    item.type = v < .21 || y > climate.snow - 10. || v < climate.dryness * .84 ? Prop::Boulder
                : v < .41 || y < 2.                                            ? Prop::Shrub
                : v < .69 || y > climate.snow * .4                             ? Prop::Pine
                                                                               : Prop::Aspen;
    item.height = item.type == Prop::Boulder ? rng.range(.26, 1.73)
                  : item.type == Prop::Shrub ? rng.range(.35, 1.19)
                                             : rng.range(4.8, 13.7);
    item.angle = rng.next() * 2. * pi;
    item.tone = float(rng.next());
    return item;
}
bool fieldObstacle(V p, double r) {
    if (rangeToCity(p.x, p.z) < 36. || developed(p.x, p.z, .62))
        return false;
    double pad = r + 1.34;
    for (int j = int(floor((p.z - pad) / 8.)); j <= int(floor((p.z + pad) / 8.)); ++j)
        for (int i = int(floor((p.x - pad) / 8.)); i <= int(floor((p.x + pad) / 8.)); ++i) {
            Prop q = vegetation(i, j);
            if (q.type == Prop::None || q.type == Prop::Shrub || p.y >= q.p.y + q.height)
                continue;
            if (flat(p, q.p) < r + q.height * (q.type == Prop::Boulder ? .68 : .025))
                return true;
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
std::vector<Landscape::Key> Landscape::cover(V center) {
    std::vector<Key> keys;
    keys.reserve(384);
    auto visit = [&](auto&& self, int x, int z, int step) -> void {
        int half = step * edge / 2;
        double d = box(x + half - center.x, z + half - center.z, half, half);
        if (d > 2180.)
            return;
        if (step > 2 && d < 1.6 * half * 2.) {
            self(self, x, z, step / 2);
            self(self, x + half, z, step / 2);
            self(self, x, z + half, step / 2);
            self(self, x + half, z + half, step / 2);
        } else
            keys.push_back({x, z, step});
    };
    constexpr int span = 64 * edge;
    int x = int(floor(center.x / span)) * span, z = int(floor(center.z / span)) * span;
    for (int j = -3; j <= 3; ++j)
        for (int i = -3; i <= 3; ++i)
            visit(visit, x + i * span, z + j * span, 64);
    return keys;
}
Landscape::Pixels Landscape::build(Tile& tile, int site) {
    auto [x, z, step] = tile.origin;
    const int width = step * edge;
    constexpr int stride = samples + 2;
    Pixels data;
    std::array<float, stride * stride> height;
    for (int j = -1; j <= samples; ++j)
        for (int i = -1; i <= samples; ++i) {
            double u = x + i * step, v = z + j * step;
            // The harbour is an authored solid quay with its own walls.
            Pavement road;
            height[(j + 1) * stride + i + 1] = float(site             ? surfaceHeight(site, u, v)
                                                     : portDeck(u, v) ? -.14
                                                                      : earthKnot(u, v, &road));
            if (i < 0 || i >= samples || j < 0 || j >= samples)
                continue;
            // Signed distances around the centreline preserve a subpixel stripe.
            // The separate edge distance prevents bands where two roads compete.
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
    for (int j = 0; j < samples; ++j)
        for (int i = 0; i < samples; ++i) {
            int index = (j + 1) * stride + i + 1;
            V normal(height[index - 1] - height[index + 1], 2. * step,
                     height[index - stride] - height[index + stride]);
            float h = height[index];
            lo = std::min(lo, h);
            hi = std::max(hi, h);
            data[j * samples + i] = {h, floats(unit(normal))};
        }
    tile.top = hi;
    tile.bottom = lo;
    tile.centre = {x + .5 * width, .5 * (lo + hi), z + .5 * width};
    tile.radius = length({.5 * width, .5 * (hi - lo), .5 * width}) + .12;
    if (step <= 8 && (site || hi > -.4f)) {
        for (int j = z / 8; j < (z + width) / 8; ++j)
            for (int i = x / 8; i < (x + width) / 8; ++i) {
                auto prop = site ? highlandProp(site, i, j) : vegetation(i, j);
                if (prop.type == Prop::None)
                    continue;
                if (site || step > 2) {
                    // Set distant roots on the coarser mesh, not several
                    // metres above a slope that no longer exists at this LOD.
                    double u = (prop.p.x - x) / step, v = (prop.p.z - z) / step;
                    int a = int(u), b = int(v);
                    u -= a;
                    v -= b;
                    const auto* q = &data[b * samples + a];
                    prop.p.y = u + v <= 1. ? q[0].y * (1. - u - v) + q[1].y * u + q[samples].y * v
                                           : q[samples + 1].y * (u + v - 1.) + q[1].y * (1. - v) +
                                                 q[samples].y * (1. - u);
                }
                prop.cs = float(cos(prop.angle));
                prop.sn = float(sin(prop.angle));
                tile.props.push_back(prop);
            }
    }
    if (!site && step == 2 && hi > .45f && rangeToCity(x + 16., z + 16.) > 11.) {
        Random r{hash2(x + 17, z - 53)};
        Region area = regionAt(x + 16., z + 16.);
        if (area.dryness < .94 && lo < area.snow) {
            tile.grass.reserve(256);
            for (int j = 0; j < edge; ++j)
                for (int i = 0; i < edge; ++i) {
                    const auto* q = &data[j * samples + i];
                    if (q->normal.y < .72 || q->y < .48 || q->y > area.snow - 4.)
                        continue;
                    double s = x + i * 2. + 1., t = z + j * 2. + 1.;
                    if (rangeToCity(s, t) < 34. || developed(s, t, 1.48))
                        continue;
                    double mask = noise(s * .163, t * .134) + .76 * noise(s * .037, t * .051);
                    int n = int((3.8 + mask * 3.4) * (1. - area.dryness));
                    for (int l = 0; l < n; ++l) {
                        double u = r.next(), v = r.next();
                        double h = u + v <= 1. ? q[0].y * (1. - u - v) + q[1].y * u + q[samples].y * v
                                               : q[samples + 1].y * (u + v - 1.) + q[1].y * (1. - v) +
                                                     q[samples].y * (1. - u);
                        tile.grass.push_back({float(2. * (i + u)), float(h), float(2. * (j + v)),
                                              float(r.range(.12, .375) * (1. + mask * .22))});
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
        if (job.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready && flat(p, anchor) < 56.)
            return;
        commit(job.get(), upload);
    }
    if (generation && q == anchor)
        return;
    Batch batch{q, cover(q), {}, zone};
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
    if (!generation || flat(q, anchor) > 56.)
        commit(compute(std::move(batch)), upload);
    else
        job = std::async(std::launch::async, compute, std::move(batch));
}
} // namespace tide
