#include "Suburbs.h"
#include "Roads.h"
#include "Coast.h"
#include <unordered_map>
#include <mutex>
namespace tide {
namespace {
double sq(double d) {
    return d * d;
}
double ground2(V d) {
    return sq(d.x) + sq(d.z);
}
double separation(V p, const Link& ab) {
    V start = p - ab.a, axis = ab.b - ab.a;
    double f = saturate((start.x * axis.x + start.z * axis.z) / std::max(.001, ground2(axis)));
    return ground2(start - axis * f);
}
struct Clearance {
    // Build-time bins only. Avoid comparing every plot with every candidate.
    struct Bin {
        std::vector<int> roads, homes;
    };
    V origin;
    Suburb& out;
    std::vector<Link> links;
    std::unordered_map<int, Bin> bins;
    static int key(int i, int j) { return (i + 1024) + 2048 * (j + 1024); }
    int x(V p) const { return int(std::floor((p.x - origin.x) / 64.)); }
    int z(V p) const { return int(std::floor((p.z - origin.z) / 64.)); }
    void insert(Link ab) {
        int k = int(links.size());
        links.push_back(ab);
        for (int j = std::min(z(ab.a), z(ab.b)) - 1; j <= std::max(z(ab.a), z(ab.b)) + 1; ++j)
            for (int i = std::min(x(ab.a), x(ab.b)) - 1; i <= std::max(x(ab.a), x(ab.b)) + 1; ++i)
                bins[key(i, j)].roads.push_back(k);
    }
    void insert(const Residence& home) {
        V p = home.lot.base;
        int k = int(out.plots.size());
        out.plots.push_back(home);
        for (int j = z(p) - 1; j <= z(p) + 1; ++j)
            for (int i = x(p) - 1; i <= x(p) + 1; ++i)
                bins[key(i, j)].homes.push_back(k);
    }
    bool open(V p, double roadDistance, double garden) const {
        auto it = bins.find(key(x(p), z(p)));
        if (it == bins.end())
            return true;
        for (int k : it->second.roads) {
            const Link& s = links[k];
            if (separation(p, s) < sq(roadDistance + s.width))
                return false;
        }
        for (int k : it->second.homes) {
            const auto& q = out.plots[k].lot;
            if (ground2(p - q.base) < sq(garden + .5 * std::hypot(q.size.x, q.size.z)))
                return false;
        }
        return true;
    }
};
struct Perimeter {
    const Town& town;
    // The lot at a junction may be recessed on either side. Keep the
    // departure on the *outside* face of the last occupied block.
    bool east;
    int sign;
    int limit() const { return east ? town.nz : town.nx; }
    double station(int i) const { return east ? town.zStreet(i) : town.xStreet(i); }
    V at(double reach, double k) const {
        return east ? town.point(sign * reach, k) : town.point(k, sign * reach);
    }
    double face(int j) const {
        for (int k = (east ? town.nx : town.nz); k >= 1; --k) {
            int a = sign > 0 ? k - 1 : -k;
            bool active = east ? (town.occupied(a, j) || town.occupied(a, j - 1))
                               : (town.occupied(j, a) || town.occupied(j - 1, a));
            if (active)
                return sign * (east ? town.xStreet(sign * k) : town.zStreet(sign * k));
        }
        return -1.;
    }
};
struct Builder {
    const Town& town;
    Suburb& out;
    Clearance space;
    std::vector<V> axes;
    std::vector<double> limits;
    Builder(const Town& t, Suburb& s) : town(t), out(s), space{t.p, s, {}, {}} {
        // Reserve the through corridors before any local street or house.
        double own = std::hypot(t.halfX(), t.halfZ());
        auto net = roadNetwork(t.p, own + fringeWidth + 94.);
        for (const auto& link : mapLines(net, t.p, own + fringeWidth + 94.))
            space.insert(link);
        for (auto& other : net.towns) {
            if (t.p == other.p)
                continue;
            double distance = flat(t.p, other.p);
            double half = .5 * (distance + own - std::hypot(other.halfX(), other.halfZ())) - 29.;
            if (half > own + fringeWidth + 20.)
                continue;
            V n = (other.p - t.p) / distance;
            axes.push_back({n.x, 0., n.z});
            limits.push_back(half);
        }
    }
    bool inside(V p, double radius) const {
        for (size_t k = 0; k < axes.size(); ++k)
            if ((p - town.p).Dot(axes[k]) + radius > limits[k])
                return false;
        return true;
    }
    bool outside(V p, double margin) const {
        // Test actual irregular occupied cells, not the enclosing rectangle.
        V q = town.local(p);
        int a = town.xBlock(q.x - margin), b = town.xBlock(q.x + margin);
        int l = town.zBlock(q.z - margin), m = town.zBlock(q.z + margin);
        for (int j = l; j <= m; ++j)
            for (int i = a; i <= b; ++i)
                if (town.occupied(i, j))
                    return false;
        return true;
    }
    static bool wet(V p) {
        auto land = coastalSurvey(p.x, p.z);
        return land.mapped > .51 && land.water > .49 && land.elevation < 33.;
    }
    void infill(size_t parent, const Perimeter& side, int first, int end, double rim, Random rng) {
        // Short streets start at an existing block corner and end on an
        // actual sampled node of the outer curve. Some gaps become gardens.
        for (int row = first + 1; row < end; ++row) {
            if (rng.next() < (row + 1 == end ? .185 : .098))
                continue;
            const auto& outer = out.streets[parent].path;
            double mid = side.station(row), from = side.face(row);
            if (from < 0.)
                continue;
            V along = side.at(0., 1.) - side.at(0., 0.);
            V base = side.at(0., mid);
            V A = side.at(from, mid);
            V dir = side.at(1., 0.) - side.at(0., 0.);
            size_t join = 0;
            double err = 1.e10;
            double move = rng.range(-22., 22.);
            for (size_t k = 1; k + 1 < outer.size(); ++k) {
                V d = outer[k] - base;
                double cost = std::abs(d.Dot(along) - move);
                if (cost < err && d.Dot(dir) > rim + 55.) {
                    join = k;
                    err = cost;
                }
            }
            if (!join || err > 17.)
                continue;
            V B = outer[join];
            double len = flat(A, B);
            if (len < 72. || std::abs(B.y - A.y) > .039 * (len - 26.))
                continue;
            SideStreet feeder;
            feeder.parent = int(parent);
            feeder.end = int(join);
            auto& line = feeder.path;
            int n = std::max(5, int(std::ceil(len / 14.)));
            double wave = std::min(19., len * .083) * rng.range(-1., 1.);
            line.reserve(n + 1);
            line.push_back(A);
            for (int k = 1; k < n; ++k) {
                double t = double(k) / n;
                V p = A + dir * ((B - A).Dot(dir) * t);
                double f = smooth((t - .14) / .742);
                p += along * (f * ((B - A).Dot(along) + 4. * (1. - f) * wave));
                p.y = A.y + (B.y - A.y) * smooth((t * len - 13.) / (len - 26.));
                if (!inside(p, 15.) || wet(p) || !outside(p, 8.) ||
                    (flat(p, B) > 26. && !space.open(p, 12., 9.)))
                    break;
                double h = naturalElevation(p.x, p.z);
                if (h < -.21 || std::abs(h - p.y) > 9.8 ||
                    std::abs(p.y - line.back().y) > .064 * flat(p, line.back()))
                    break;
                line.push_back(p);
            }
            if (int(line.size()) != n)
                continue;
            line.push_back(B);
            for (size_t k = 1; k < line.size(); ++k)
                space.insert(Link{line[k - 1], line[k], laneWidth});
            out.bends += line.size() - 1;
            out.streets.push_back(std::move(feeder));
        }
    }
    // Rounded loops have two existing junctions. They always lead back into
    // the town even if none of the other loops on that side survive.
    bool insert(const Perimeter& side, int first, int end, double depth, Random rng) {
        double a = side.station(first), b = side.station(end);
        double start = side.face(first), stop = side.face(end);
        if (start < 0. || stop < 0. || b - a < 93.)
            return false;
        double rim = std::max(start, stop);
        for (int i = first + 1; i < end; ++i)
            rim = std::max(rim, side.face(i));
        if (rim - std::min(start, stop) > 321.)
            return false;
        double w = b - a;
        double enter = rim + depth * rng.range(.55, .91);
        double exit = rim + depth * rng.range(.51, .98);
        double r = std::min({.23 * w, .44 * (enter - rim), .43 * (exit - rim), rng.range(29., 86.)});
        V A = side.at(start, a), B = side.at(stop, b);
        V C = side.at(enter, a + r), D = side.at(exit, b - r);
        V u = side.at(1., 0.) - side.at(0., 0.);
        V v = side.at(0., 1.) - side.at(0., 0.);
        V n = unit(v + u * rng.range(-.42, .27));
        V m = unit(v + u * rng.range(-.38, .35));
        SideStreet street;
        auto& path = street.path;
        path.reserve(64);
        path.push_back(A);
        auto bezier = [&](V p, V c, V d, V q) {
            int steps = std::max(3, int(ceil((length(c - p) + length(d - c) + length(q - d)) / 15.)));
            for (int j = 1; j <= steps; ++j) {
                double t = double(j) / steps, s = 1. - t;
                V at = p * (s * s * s) + c * (3. * s * s * t) + d * (3. * s * t * t) + q * (t * t * t);
                if (ground2(at - path.back()) > 4. || j == steps)
                    path.push_back(at);
            }
        };
        V M = side.at(enter - r, a), N = side.at(exit - r, b);
        bezier(A, mix(A, M, .347), mix(A, M, .709), M);
        bezier(M, M + u * (r * .563), C - n * (r * .56), C);
        double ctrl = std::min(.33 * flat(C, D), 91.);
        bezier(C, C + n * ctrl, D - m * ctrl, D);
        bezier(D, D + m * (r * .58), N + u * (r * .591), N);
        bezier(N, mix(N, B, .39), mix(N, B, .73), B);
        std::vector<double> ideal(path.size(), town.p.y), arc(path.size());
        for (size_t i = 1; i < path.size(); ++i)
            arc[i] = arc[i - 1] + flat(path[i - 1], path[i]);
        double influence = town.field < 0 ? 227. : 71.;
        for (size_t i = 1; i + 1 < path.size(); ++i) {
            V p = path[i];
            double away = std::min(arc[i], arc.back() - arc[i]);
            if (!inside(p, 13.) || !space.open(p, 16., 10.) || wet(p) || (away > 11. && !outside(p, 7.)))
                return false;
            double h = naturalElevation(p.x, p.z);
            if (h < -.19 || std::abs(h - town.p.y) > 23.)
                return false;
            ideal[i] = town.p.y + (h - town.p.y) * smooth((away - 28.) / influence);
        }
        for (size_t i = 1; i + 1 < path.size(); ++i) {
            double desired = (ideal[i - 1] + ideal[i] * 2. + ideal[i + 1]) * .25;
            double reach = .061 * (arc[i] - arc[i - 1]);
            double left = .061 * (arc.back() - arc[i]);
            double h = std::clamp(desired, path[i - 1].y - reach, path[i - 1].y + reach);
            path[i].y = std::clamp(h, town.p.y - left, town.p.y + left);
        }
        for (size_t i = 1; i < path.size(); ++i)
            space.insert(Link{path[i - 1], path[i], laneWidth});
        out.bends += path.size() - 1;
        out.streets.push_back(std::move(street));
        infill(out.streets.size() - 1, side, first, end, rim, rng);
        return true;
    }
    void buildings() {
        Random r{town.seed ^ 0x2e4dd517u};
        for (auto& street : out.streets) {
            auto& line = street.path;
            double metres = 0.;
            for (size_t i = 1; i < line.size(); ++i)
                metres += flat(line[i], line[i - 1]);
            for (int side : {-1, 1}) {
                double d = 0.;
                size_t k = 1;
                for (double s = 17. + r.range(0., 7.); s < metres - 16.;) {
                    double w = r.range(8.26, 15.31), h = r.range(7.55, 13.37);
                    double yard = r.range(3.9, 10.05);
                    double dest = s;
                    s += w + r.range(6.1, 13.1);
                    while (k + 1 < line.size() && d + flat(line[k - 1], line[k]) < dest) {
                        d += flat(line[k - 1], line[k]);
                        ++k;
                    }
                    double run = flat(line[k - 1], line[k]);
                    if (run < .1 || r.next() < .083)
                        continue;
                    V verge = mix(line[k - 1], line[k], saturate((dest - d) / run));
                    V tangent = (line[k] - line[k - 1]) / run;
                    tangent.y = 0.;
                    V u = tangent * side, v(-u.z, 0., u.x);
                    V p = verge + v * (laneWidth + yard + h * .5);
                    double radius = .5 * std::hypot(w, h);
                    if (!inside(p, radius) || !outside(p, radius + 6.) ||
                        !space.open(p, radius + .65, radius + 1.65) || wet(p))
                        continue;
                    double land = naturalElevation(p.x, p.z);
                    if (land < .18 || std::abs(p.y - land) > 11.)
                        continue;
                    uint32_t id = r.seed;
                    int floors = 1 + int(r.next() < .47);
                    if (town.intensity > .75 && r.next() < .14)
                        ++floors;
                    bool flatRoof = floors == 3 || r.next() < (.076 + .18 * town.aridity);
                    double roof = floors * 3.02 + (flatRoof ? .57 : 1.21);
                    Parcel lot{p, {w, roof, h}, id, flatRoof ? Use::Terrace : Use::House, floors};
                    // In a dense basin the same narrow plot can carry a walk-up
                    // or a row of shops. Keep building and traffic seeds independent.
                    double density = town.city.valid() ? smooth((town.city.typical - 38.) / 41.) : 0.;
                    double central = town.city.valid() ? smooth((town.city.core - 60.) / 57.) : 0.;
                    Random style{id ^ 0x76d3ca31u};
                    double chance = .42 * density + .37 * central + .153 * (town.highDensity ? 1. : 0.);
                    if (style.next() < chance * (w < 9.84 ? .79 : 1.)) {
                        lot.floors = std::clamp(int(style.range(2., 5. + density * 4.4)), 2, 9);
                        lot.size.y = lot.floors * 3.19 + .69;
                        lot.use = Use::Terrace;
                        lot.rowhouse = true;
                    } else
                        fitDwelling(town, lot, true);
                    space.insert(Residence{lot, u, v, verge});
                }
            }
        }
    }
    void build() {
        Random rng{town.seed ^ 0x97dec4a1u};
        // Split each side at the through road. Neighbouring suburbs evolve
        // independently from their surveyed centre and never share a lot.
        for (bool latitude : {true, false})
            for (int sign : {-1, 1}) {
                Perimeter side{town, latitude, sign};
                int last = side.limit();
                for (int direction : {1, -1}) {
                    for (int j = 1; j + 1 < last;) {
                        int step = std::min(int(rng.range(2., 5.1)), last - j);
                        if (last - j - step == 1 && step < 5)
                            ++step;
                        int a = direction * j, b = direction * (j + step);
                        if (a > b)
                            std::swap(a, b);
                        double depth = rng.range(115., 317.);
                        Random section{rng.seed};
                        bool accepted = false;
                        if (rng.next() > .076)
                            for (double factor : {1., .651, .409})
                                if (insert(side, a, b, depth * factor, section)) {
                                    accepted = true;
                                    break;
                                }
                        j += accepted ? step + 1 : 1;
                    }
                }
            }
        buildings();
    }
};
} // namespace
std::shared_ptr<const Suburb> suburbs(const Town& t) {
    static auto none = std::make_shared<const Suburb>();
    if (!residential(t))
        return none;
    struct Entry {
        std::mutex guard;
        V p{};
        int place = -1;
        std::shared_ptr<const Suburb> data;
    };
    static std::array<Entry, 64> entries;
    auto& e = entries[(t.i & 7) + 8 * (t.j & 7)];
    std::lock_guard<std::mutex> guard(e.guard);
    if (e.data && e.p == t.p && t.place == e.place)
        return e.data;
    auto sub = std::make_shared<Suburb>();
    Builder(t, *sub).build();
    e.p = t.p;
    e.place = t.place;
    e.data = sub;
    return sub;
}
} // namespace tide
