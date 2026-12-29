#include "Quarters.h"
#include "Landscape.h"
#include <queue>

namespace tide {
Parcel Quarter::lot(V p, int i) const {
    auto& b = plots[i];
    auto type = b.layer >= 6   ? Use::Business
                : b.layer >= 4 ? Use::Flats
                : b.layer >= 2 ? Use::Works
                               : Use::Terrace;
    double floor = type == Use::Works ? 4.59 : type == Use::Business ? 3.72 : 3.16;
    Parcel parcel{p + V(b.x, b.altitude * .25, b.z),
                  {double(b.width), b.storeys * floor + .72, double(b.depth)},
                  address(i),
                  type,
                  b.storeys};
    if (type == Use::Flats || type == Use::Business)
        return parcel;
    // The climate and finish agree within a neighbourhood, not everywhere.
    // Keep the shape stream separate from the plans and the road network.
    uint32_t h = parcel.id * 0xf3b9c971u;
    h ^= h >> 16;
    const unsigned roll = h % 100u;
    const unsigned accent = ((h >> 4) & 7u) < 5 ? finish : ((h >> 12) & 7u);
    auto& roof = parcel.roof;
    roof.turned = b.depth > b.width;
    roof.pitch = climate == Cold ? 2u + ((h >> 23) & 1u) : (h >> 22) & 3u;
    if (type == Use::Works) {
        constexpr RoofSpec::Surface stock[] = {RoofSpec::Grey,   RoofSpec::Blue, RoofSpec::Green,
                                               RoofSpec::Silver, RoofSpec::Grey, RoofSpec::Oxide,
                                               RoofSpec::Silver, RoofSpec::Sand};
        roof.finish = stock[accent];
        if (roll < 77u)
            roof.form = roll < 39u && std::min(b.width, b.depth) >= 18 ? RoofSpec::Multi : RoofSpec::Gabled;
    } else {
        constexpr RoofSpec::Surface tiles[4][8] = {
            {RoofSpec::Clay, RoofSpec::Clay, RoofSpec::Slate, RoofSpec::Oxide, RoofSpec::Grey, RoofSpec::Slate,
             RoofSpec::Clay, RoofSpec::Slate},
            {RoofSpec::Clay, RoofSpec::Sand, RoofSpec::Sand, RoofSpec::Silver, RoofSpec::Clay, RoofSpec::Sand,
             RoofSpec::Oxide, RoofSpec::Sand},
            {RoofSpec::Slate, RoofSpec::Slate, RoofSpec::Green, RoofSpec::Clay, RoofSpec::Oxide,
             RoofSpec::Slate, RoofSpec::Grey, RoofSpec::Slate},
            {RoofSpec::Clay, RoofSpec::Blue, RoofSpec::Slate, RoofSpec::Silver, RoofSpec::Green,
             RoofSpec::Oxide, RoofSpec::Clay, RoofSpec::Grey}};
        constexpr unsigned share[] = {74, 17, 91, 81};
        roof.finish = tiles[climate][accent];
        if (roll < share[climate])
            roof.form = (h >> 17) % 10u < (climate == Humid ? 6u : 4u) ? RoofSpec::Hipped : RoofSpec::Gabled;
        // A road-facing row shares a foundation and one graded entrance.
        // Work inside the existing parcel so adjacent yards and the street
        // network, including old saves, do not need to be replanned.
        if (roof.form != RoofSpec::Level && b.graded() && std::abs(b.grade()) < .109) {
            const auto side = approach(i);
            int front = side < 2 ? b.depth : b.width;
            int depth = side < 2 ? b.width : b.depth;
            double gap = CityPage::step * .5 - ((side & 1) ? 1. : -1.) * (side < 2 ? b.x : b.z) - .5 * depth;
            unsigned quota = climate == Humid ? 55u : climate == Dry ? 22u : 79u;
            if (front >= 20 && depth <= 29 && front * 5 >= depth * 6 && gap <= 22. &&
                ((h >> 10) % 100u) < quota) {
                roof.form = RoofSpec::Multi;
                roof.turned = side >= 2;
            }
        }
    }
    return parcel;
}
double Quarter::yard(V p, double& height, bool& covered) const {
    // Grade just the forecourt. The last knot is four metres from
    // the street centre. The through road and all of its adjacent
    // interpolation triangles therefore retain the original elevation.
    double best = 5., pull = 0., target = 0.;
    bool interior = std::max(std::abs(p.x), std::abs(p.z)) < 44.;
    for (int k = 0; k < 4; ++k) {
        const auto& b = plots[k];
        if (!b.storeys)
            continue;
        double x = p.x - b.x, z = p.z - b.z;
        double outside = std::max(std::abs(x) - b.width * .5, std::abs(z) - b.depth * .5);
        if (outside < best) {
            best = outside;
            height = b.altitude * .25;
            if (best < 1.28) {
                covered = true;
                return 1.;
            }
        }
        if (!interior || !b.graded())
            continue;
        unsigned face = approach(k);
        double across = std::abs(face < 2 ? z : x);
        double reach = b.layer == 2 || b.layer == 3 ? 3.82 : b.layer >= 6 ? 2.69 : 2.01;
        if (across > reach + 2.46)
            continue;
        double along = (face < 2 ? x : z) * (face & 1 ? 1. : -1.) - (face < 2 ? b.width : b.depth) * .5 - 1.28;
        if (along < 0.)
            continue;
        double amount = 1. - smooth((across - reach) / 2.46);
        if (amount > pull) {
            pull = amount;
            target = b.altitude * .25 + along * b.grade();
        }
    }
    double influence = 1. - smooth((best - 1.28) / 3.72);
    if (pull > 0.) {
        double w = influence * (1. - pull);
        height = w > 0. ? (w * height + target * pull) / (w + pull) : target;
        influence = w + pull;
    }
    if (influence > 0.)
        covered = true;
    return influence;
}
Pavement Quarter::road(V p, unsigned mask) {
    double u = p.x - (p.x < 0. ? -48. : 48.), v = p.z - (p.z < 0. ? -48. : 48.);
    double a = (mask & (p.x < 0. ? 1 : 2)) ? std::abs(u) : 85.;
    double b = (mask & (p.z < 0. ? 4 : 8)) ? std::abs(v) : 85.;
    if (std::min(a, b) > 7.5)
        return {};
    return {a < b ? float(u) : 0.f, a < b ? 0.f : float(v), 2.85f, float(std::max(a, b) - 2.85)};
}
void Junctions::project(const CityPage& page, V origin) {
    constexpr int cols = CityPage::columns;
    int x = int(std::lround((page.corner.x - origin.x) / CityPage::step)) + side / 2;
    int z = int(std::lround((page.corner.z - origin.z) / CityPage::step)) + side / 2;
    int left = std::max(0, -x), right = std::min(cols, side - x - 1);
    int first = std::max(0, -z), last = std::min(cols, side - z - 1);
    if (left >= right || first >= last)
        return;
    for (int j = first; j < last; ++j)
        for (int i = left; i < right; ++i) {
            unsigned edges = page.edges(j * cols + i);
            if (!edges)
                continue;
            int nw = (j + z) * side + i + x;
            // West/east links run north to south, and vice versa.
            for (int k : {0, 1}) {
                if (edges & (1u << k)) {
                    grid[nw + k][0] |= 8;
                    grid[nw + k + side][0] |= 4;
                }
                if (edges & (4u << k)) {
                    grid[nw + side * k][0] |= 2;
                    grid[nw + side * k + 1][0] |= 1;
                }
            }
        }
}
void Junctions::markings(V origin) {
    // A through street keeps its centre-line and paint along the run, even
    // if a streaming window is rebuilt on the other side of the intersection.
    int x0 = int(std::lround(origin.x / CityPage::step)) - side / 2;
    int z0 = int(std::lround((origin.z - townOffset) / CityPage::step)) - side / 2;
    for (int j = 0; j < side; ++j)
        for (int i = 0; i < side; ++i) {
            auto& node = grid[j * side + i];
            if (!node[0])
                continue;
            uint32_t x = uint32_t(i + x0) * 0x9e3779b9u;
            uint32_t z = uint32_t(j + z0) * 0xab4f85b5u;
            uint32_t code = x ^ (z * 0x7feb352du);
            code = (code ^ (code >> 16)) * 0x846ca68bu;
            bool alongX = (z >> 30) == 0, alongZ = (x >> 30) == 0;
            bool cross = (node[0] & 3) == 3 && (node[0] & 12);
            bool tee = (node[0] & 12) == 12 && (node[0] & 3);
            node[1] = uint8_t((alongX ? 1 : 0) | (alongZ ? 2 : 0) | ((cross || tee) ? 4 : 0) |
                              ((cross || tee) && (alongX || alongZ || code % 5u == 0) ? 8 : 0) | (code & 240));
        }
}
// One segment per uninterrupted frontage, including outer halves on a
// page boundary. Keep coordinates in metres until the map is projected.
void CityPage::frontages(std::vector<Link>& out) const {
    for (int turn : {0, 1})
        for (int k = 0; k <= columns; ++k) {
            int first = -1;
            V axis = turn ? V{1., 0., 0.} : V{0., 0., 1.};
            V p = corner + (turn ? V{0., 0., 1.} : V{1., 0., 0.}) * (step * k);
            for (int t = 0; t <= columns; ++t) {
                bool connected = false;
                if (t < columns) {
                    int w = std::min(k, columns - 1);
                    unsigned mask = edges(turn ? t + w * columns : w + t * columns);
                    connected = mask & (1u << (turn * 2 + (k == columns)));
                }
                if (connected && first < 0)
                    first = t;
                if (!connected && first >= 0) {
                    out.push_back({p + axis * (step * first), p + axis * (step * t), 2.85});
                    first = -1;
                }
            }
        }
}

namespace {
// Validate just a proposed path on the same triangulation as the wheels.
// 96 metres is an integer multiple of the ground grid. A coarse height
// estimate at either end would miss the cut or fill beside a major road.
bool passable(V a, V b) {
    double d = flat(a, b);
    if (d < .03)
        return true;
    int count = int(std::ceil(d / 2.));
    V along = (b - a) / d;
    V side{along.z, 0., -along.x};
    for (double shift : {0., -1.42, 1.42}) {
        V start = a + side * shift;
        double last = earthFloor(start.x, start.z);
        for (int n = 1; n <= count; ++n) {
            V p = start + along * (d * n / count);
            double h = earthFloor(p.x, p.z);
            if (h < -.12 || std::abs(h - last) > .173 * d / count)
                return false;
            last = h;
        }
    }
    return true;
}
} // namespace

// On-demand route search from a residential lane to a street
// owned by the intercity planner. Never used by a traffic tick or tile job.
AccessPath streetExit(V p, double margin, V incoming) {
    constexpr double s = CityPage::step;
    V origin{std::floor(p.x / s) * s, 0., std::floor((p.z - townOffset) / s) * s + townOffset};
    V east{s, 0., 0.}, south{0., 0., s};
    V near{};
    int a = -1, b = -1;
    double best = margin * margin;
    constexpr int radius = 48, width = 2 * radius + 1, count = width * width, centre = count / 2;
    auto point = [&](int j) { return origin + east * (j % width - radius) + south * (j / width - radius); };
    AccessPath path;
    for (int i = 0; i < 4; ++i) {
        int l = centre + (i >= 2 ? (i & 1 ? 1 : width) : 0), r = l + (i & 1 ? width : 1);
        V q = point(l), dir = point(r) - q;
        double t = saturate((p - q).Dot(dir) / (s * s));
        V mid = q + dir * t;
        double d = (mid.x - p.x) * (mid.x - p.x) + (mid.z - p.z) * (mid.z - p.z);
        if (d >= best)
            continue;
        auto edge = streetEdge(q, q + dir);
        if (!edge.lane)
            continue;
        path.required = true;
        if (edge.bridge)
            continue;
        best = d;
        a = t > .5 ? r : l;
        b = t > .5 ? l : r;
        near = mid;
    }
    if (a < 0)
        return path;
    auto start = streetEdge(point(a), point(b));
    if (start.connected && passable(near, start.landing)) {
        path.points = {near, start.landing};
        return path;
    }
    // Track both arrival axes at a corner. Equal-distance staircases
    // should lose to through streets. Each turn costs about 7 s of
    // braking and acceleration at neighbourhood speeds.
    static_assert(count * 2 < 32768);
    std::array<uint16_t, count * 2> distance;
    std::array<int16_t, count * 2> parent;
    // For each canonical edge: blocked, validated, through street.
    std::array<uint8_t, count> mask{};
    auto bit = [](int x, int y) { return std::abs(x - y) == 1 ? 1 : 2; };
    mask[std::min(a, b)] |= bit(a, b);
    int vertical = std::abs(a - b) > 1;
    const bool fromA = passable(near, point(a)), fromB = passable(near, point(b));
    using Item = std::pair<uint16_t, int16_t>;
    for (int retry = 0; retry < 8 && (fromA || fromB); ++retry) {
        distance.fill(65535);
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
        auto visit = [&](int key, int from, int weight) {
            if (weight >= distance[key])
                return;
            distance[key] = uint16_t(weight);
            parent[key] = int16_t(from);
            queue.emplace(uint16_t(weight), int16_t(key));
        };
        auto seed = [&](int x) {
            int key = x * 2 + vertical;
            V dir = point(x) - near;
            double d = length(dir);
            double arc = 0.;
            if (d > 3. && (incoming.x != 0. || incoming.z != 0.)) {
                double cosine = dir.Dot(incoming) / (d * std::max(1.e-4, length(incoming)));
                arc = 38. * (1. - cosine) + std::max(0., -cosine - .22) * 810.;
            }
            visit(key, key, int(std::round(d + arc)));
        };
        if (fromA)
            seed(a);
        if (fromB)
            seed(b);
        int exit = -1, other = -1, score = 65535;
        V landing{};
        while (!queue.empty()) {
            auto [cost, key] = queue.top();
            queue.pop();
            if (cost >= score)
                break;
            if (cost != distance[key])
                continue;
            int x = key / 2;
            if (x < width || x >= count - width || x % width == 0 || x % width == width - 1)
                continue;
            for (int y : {x - 1, x + 1, x - width, x + width}) {
                if (parent[key] / 2 == y)
                    continue;
                int flag = bit(x, y);
                auto& known = mask[std::min(x, y)];
                if (known & flag)
                    continue;
                int axis = flag - 1;
                int step = cost + ((key & 1) != axis ? 63 : 0);
                if (step >= score)
                    continue;
                if (!(known & (flag << 4))) {
                    auto edge = streetEdge(point(x), point(y));
                    if (!edge.lane || edge.bridge) {
                        known |= uint8_t(flag);
                        continue;
                    }
                    if (edge.connected) {
                        int total = step + int(std::round(flat(point(x), edge.landing)));
                        if (total < score) {
                            score = total;
                            exit = key;
                            other = y;
                            landing = edge.landing;
                        }
                        continue;
                    }
                    known |= uint8_t(flag << 4);
                }
                visit(2 * y + axis, key, step + int(s));
            }
        }
        if (exit < 0)
            break;
        auto& route = path.points;
        route.clear();
        route.push_back(landing);
        int key = exit, y = other;
        for (;;) {
            int x = key / 2;
            V pivot = point(x);
            auto& m = mask[std::min(x, y)];
            int flag = bit(x, y);
            if (!(m & (flag << 2)) && !passable(pivot, route.back())) {
                m |= uint8_t(flag);
                route.clear();
                break;
            }
            m |= uint8_t(flag << 2);
            if (flat(route.back(), pivot) > .016)
                route.push_back(pivot);
            if (parent[key] == key)
                break;
            y = x;
            key = parent[key];
        }
        if (route.empty())
            continue;
        if (flat(route.back(), near) > .016)
            route.push_back(near);
        std::reverse(route.begin(), route.end());
        size_t n = 0;
        for (auto q : route) {
            if (n >= 2) {
                V u = route[n - 1] - route[n - 2], v = q - route[n - 1];
                if (std::abs(u.x * v.z - u.z * v.x) < 1.e-7 && u.Dot(v) >= 0.)
                    --n;
            }
            route[n++] = q;
        }
        route.resize(n);
        return path;
    }
    return path;
}
} // namespace tide
