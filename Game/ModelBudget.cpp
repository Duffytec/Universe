// Imported geometry is immutable. Only the import thread builds the levels.
// The mass ledger and fabrication dimensions never depend on these reductions.
#include "Blueprint.h"
#include "vendor/meshoptimizer/meshoptimizer.h"
#include <stdexcept>
#include <cmath>
#include <map>

namespace tide {
namespace {
using Corners = std::vector<uint32_t>;
using Positions = std::vector<F>;
static_assert(sizeof(F) == 3 * sizeof(float));
V asDouble(F q) {
    return V(q.x, q.y, q.z);
}
void running(const std::atomic<bool>& stop) {
    if (stop.load(std::memory_order_relaxed))
        throw std::runtime_error("已取消导入");
}
constexpr auto dense = "无法在显示预算内保留外形   /   请先简化网格";

// Limit the working set of edge-collapse simplification. Bins pick a real
// source vertex close to their centre instead of moving curved surfaces
// onto the cubic lattice. Use anisotropic cells to preserve thin designs.
struct Sample {
    F p;
    uint32_t code;
    float distance;
};
bool reduceInput(const Positions& source, const Corners& triangles, Positions& points, Corners& faces,
                 uint32_t grid, const std::atomic<bool>& stop) {
    constexpr size_t maxCells = 65000, capacity = 131072, maxFaces = 125000;
    std::vector<uint32_t> table(capacity, 0), remap(source.size());
    std::vector<Sample> values;
    values.reserve(maxCells);
    for (size_t i = 0; i < source.size(); i++) {
        if ((i & 16383) == 0)
            running(stop);
        const F p = source[i], u = p * float(grid);
        auto x = uint32_t(u.x + .5f), y = uint32_t(u.y + .5f), z = uint32_t(u.z + .5f);
        uint32_t hash = ((x * 73856093u) ^ (y * 19349663u) ^ (z * 83492791u)) & (capacity - 1);
        uint32_t code = x << 20 | y << 10 | z;
        while (table[hash] && values[table[hash] - 1].code != code)
            hash = (hash + 1) & (capacity - 1);
        F gap = u - F(float(x), float(y), float(z));
        float d = gap.Dot(gap);
        if (!table[hash]) {
            if (values.size() >= maxCells)
                return false;
            values.push_back({p, code, d});
            table[hash] = uint32_t(values.size());
        }
        auto id = table[hash] - 1;
        if (d < values[id].distance)
            values[id] = {p, code, d};
        remap[i] = id;
    }
    faces.clear();
    faces.reserve(maxFaces * 3);
    for (size_t i = 0; i < triangles.size(); i += 3) {
        uint32_t a = remap[triangles[i]], b = remap[triangles[i + 1]], c = remap[triangles[i + 2]];
        if (a == b || b == c || c == a)
            continue;
        if (faces.size() >= maxFaces * 3)
            return false;
        faces.push_back(a);
        faces.push_back(b);
        faces.push_back(c);
    }
    if (faces.size() < 12)
        return false;
    points.resize(values.size());
    for (size_t k = 0; k < values.size(); ++k)
        points[k] = values[k].p;
    return true;
}
void simplify(Corners& faces, Positions& p, size_t target, float tolerance) {
    if (faces.size() <= 3 * target)
        return;
    // An edge can move to reduce curvature and volume error inside
    // the original bounds. Keep the unmodified coordinates for fallback.
    Positions solve = p;
    Corners refined = faces;
    size_t solved = meshopt_simplifyWithUpdate(refined.data(), refined.size(), &solve[0].x, solve.size(),
                                               sizeof(F), nullptr, 0, nullptr, 0, nullptr, 3 * target,
                                               tolerance, meshopt_SimplifyRegularizeLight);
    if (solved >= 12 && solved <= 3 * target) {
        F hi(0.f), lo(1.f);
        for (auto& v : p)
            for (int j = 0; j < 3; ++j) {
                hi[j] = std::max(v[j], hi[j]);
                lo[j] = std::min(v[j], lo[j]);
            }
        for (auto& v : solve)
            for (int k = 0; k < 3; ++k)
                v[k] = std::clamp(v[k], lo[k], hi[k]);
        refined.resize(solved);
        faces.swap(refined);
        p.swap(solve);
        return;
    }
    auto data = &p.front().x;
    const auto count = faces.size();
    Corners result(count);
    auto next = meshopt_simplifySloppy(result.data(), faces.data(), count, data, p.size(), sizeof(F), nullptr,
                                       3 * target, 1.f);
    result.resize(next);
    if (next < 12 || next > 3 * target)
        throw std::runtime_error(dense);
    faces.swap(result);
}
// Compare after translation/reflection. Equal counts alone cannot show
// that bores or mounting holes are identical. Match the vertices, then
// check directed folds, ignoring triangulation inside each planar face.
struct Pattern {
    Positions prototype;
    Corners base;
    using Coord = std::array<int, 3>;
    std::map<Coord, uint32_t> dictionary;
    std::vector<Geometry::Offset> offsets;
    bool repeated = true;
    struct Fold {
        uint32_t a, b;
        V n;
    };
    std::vector<Fold> reference;
    static Coord cell(F v) {
        return {int(floor(v.x * 131072.f)), int(floor(v.y * 131072.f)), int(floor(v.z * 131072.f))};
    }
    std::vector<Fold> folds(const Corners& f) const {
        std::vector<Fold> e;
        e.reserve(f.size());
        for (size_t i = 0; i < f.size(); i += 3) {
            auto a = f[i], b = f[i + 1], c = f[i + 2];
            V n = unit(asDouble(prototype[b] - prototype[a]).Cross(asDouble(prototype[c] - prototype[a])));
            e.push_back({a, b, n});
            e.push_back({b, c, n});
            e.push_back({c, a, n});
        }
        auto id = [](const Fold& a) {
            return std::pair<uint32_t, uint32_t>(std::min(a.a, a.b), std::max(a.a, a.b));
        };
        std::sort(e.begin(), e.end(),
                  [&](const Fold& a, const Fold& b) { return id(a) != id(b) ? id(a) < id(b) : a.a < b.a; });
        size_t k = 0;
        for (size_t j = 0; j < e.size();) {
            if (j + 1 < e.size() && e[j].a == e[j + 1].b && e[j].b == e[j + 1].a &&
                e[j].n.Dot(e[j + 1].n) > 1. - 1.e-9) {
                j += 2;
            } else
                e[k++] = e[j++];
        }
        e.resize(k);
        return e;
    }
    bool match(const Positions& p, const Corners& f, int flips) {
        if (flips == 0 && base == f) {
            bool same = true;
            for (size_t j = 0; j < p.size(); ++j) {
                auto gap = p[j] - prototype[j];
                if (gap.Dot(gap) > 1.6e-11f) {
                    same = false;
                    break;
                }
            }
            if (same)
                return true;
        }
        if (dictionary.empty()) {
            for (uint32_t k = 0; k < prototype.size(); ++k)
                if (!dictionary.emplace(cell(prototype[k]), k).second) {
                    repeated = false;
                    return false;
                }
            reference = folds(base);
        }
        Corners order(p.size());
        std::vector<bool> used(p.size(), false);
        for (size_t i = 0; i < p.size(); ++i) {
            auto q = p[i];
            for (int j = 0; j < 3; ++j)
                if (flips & (1 << j))
                    q[j] = -q[j];
            auto c = cell(q);
            auto found = dictionary.find(c);
            if (found == dictionary.end()) {
                for (int j = 0; j < 27; ++j) {
                    auto near = dictionary.find({c[0] + j % 3 - 1, c[1] + j / 3 % 3 - 1, c[2] + j / 9 - 1});
                    if (near != dictionary.end()) {
                        found = near;
                        break;
                    }
                }
            }
            if (found == dictionary.end())
                return false;
            auto id = found->second;
            auto gap = prototype[id] - q;
            if (used[id] || gap.Dot(gap) > 1.6e-11f)
                return false;
            used[id] = true;
            order[i] = id;
        }
        bool reverse = flips == 1 || flips == 2 || flips == 4 || flips == 7;
        Corners candidate(f.size());
        for (size_t i = 0; i < f.size(); i += 3) {
            candidate[i] = order[f[i]];
            candidate[i + 1] = order[f[i + (reverse ? 2 : 1)]];
            candidate[i + 2] = order[f[i + (reverse ? 1 : 2)]];
        }
        if (candidate == base)
            return true;
        auto edges = folds(candidate);
        if (edges.size() != reference.size() || edges.empty())
            return false;
        for (size_t i = 0; i < edges.size(); ++i) {
            auto& a = edges[i];
            auto& b = reference[i];
            if (a.a != b.a || a.b != b.b || a.n.Dot(b.n) < 1. - 1.e-7)
                return false;
        }
        return true;
    }
    void compare(Positions& p, const Corners& f, V centre) {
        for (auto& q : p)
            q = F(float(q.x - centre.x), float(q.y - centre.y), float(q.z - centre.z));
        Geometry::Offset offset{};
        for (int j = 0; j < 3; ++j)
            offset[j] = int16_t(lround((centre[j] - .5) * 65534.));
        if (offsets.empty()) {
            prototype = p;
            base = f;
        } else {
            if (p.size() != prototype.size() || f.size() != base.size()) {
                repeated = false;
                return;
            }
            int signs = 0;
            while (signs < 8 && !match(p, f, signs)) {
                if (!repeated)
                    return;
                ++signs;
            }
            if (signs == 8) {
                repeated = false;
                return;
            }
            offset[3] = int16_t(signs * 2);
        }
        offsets.push_back(offset);
    }
};
// Keep bolts, washers and identical subassemblies from collapsing into
// their neighbours. Split disconnected shells before using a coarse grid.
// One list link per source face, one solver arena per shell.
bool components(Geometry& mesh, Positions& p, Corners& corners, V size, const std::atomic<bool>& stop) {
    if (corners.size() <= 3 * 480)
        return false;
    constexpr uint32_t none = UINT32_MAX;
    Corners root(p.size());
    for (uint32_t i = 0; i < root.size(); ++i)
        root[i] = i;
    auto find = [&](uint32_t j) {
        while (root[j] != j) {
            root[j] = root[root[j]];
            j = root[j];
        }
        return j;
    };
    for (size_t k = 0; k < corners.size(); k += 3) {
        auto x = find(corners[k]);
        root[find(corners[k + 1])] = x;
        root[find(corners[k + 2])] = x;
    }
    for (size_t k = 0; k < root.size(); ++k)
        root[k] = find(uint32_t(k));
    struct Group {
        uint32_t head = none, count = 0;
        double area = 0., weight = 0.;
    };
    std::vector<Group> group;
    Corners state(root.size(), none), next(corners.size() / 3);
    for (uint32_t k = 0; k < corners.size(); k += 3) {
        auto& part = state[root[corners[k]]];
        if (part == none) {
            if (group.size() >= maxFacets / 8)
                return false;
            part = uint32_t(group.size());
            group.push_back({});
        }
        auto& g = group[part];
        next[k / 3] = g.head;
        g.head = k;
        ++g.count;
        if (g.count > 125000)
            return false;
        auto a = asDouble(p[corners[k]]);
        auto b = (asDouble(p[corners[k + 1]]) - a) * size;
        auto c = (asDouble(p[corners[k + 2]]) - a) * size;
        g.area += length(b.Cross(c));
    }
    if (group.size() < 2)
        return false;
    double weight = 0.;
    size_t base = 0;
    for (auto& g : group) {
        base += std::min<size_t>(8, g.count);
        g.weight = g.count > 8 ? sqrt(g.area) * sqrt(double(g.count)) : 0.;
        weight += g.weight;
    }
    if (weight == 0.)
        return false;
    // A shell owns each source vertex, so its local indices need no
    // between-shell resets. Use its own metric to avoid flattening a row.
    bool sameSize =
        group.size() <= Geometry::maxCopies && std::all_of(group.begin(), group.end(), [&](const Group& g) {
            return g.count == group.front().count &&
                   fabs(g.area - group.front().area) < group.front().area * .00025;
        });
    for (int pass = sameSize ? 0 : 1; pass < 2; ++pass) {
        if (pass && corners.size() <= 3 * maxFacets)
            return false;
        Pattern pattern;
        std::fill(state.begin(), state.end(), none);
        Positions points, part;
        Corners index, ids;
        for (auto& g : group) {
            running(stop);
            part.clear();
            ids.clear();
            V lo{1.e30}, hi{-1.e30};
            for (auto k = g.head; k != none; k = next[k / 3]) {
                for (int j = 0; j < 3; ++j) {
                    auto id = corners[k + j];
                    auto& q = state[id];
                    if (q == none) {
                        q = uint32_t(part.size());
                        part.push_back(p[id]);
                        for (int a = 0; a < 3; ++a) {
                            lo[a] = std::min(lo[a], double(p[id][a]));
                            hi[a] = std::max(hi[a], double(p[id][a]));
                        }
                    }
                    ids.push_back(q);
                }
            }
            if (part.size() > 65000)
                return false;
            if (!pass) {
                pattern.compare(part, ids, (lo + hi) * .5);
                if (!pattern.repeated)
                    break;
                continue;
            }
            size_t goal = 8 + size_t((maxFacets - base) * g.weight / weight);
            if (ids.size() > 3 * goal) {
                auto width = (hi - lo) * size;
                const auto longest = std::max({width.x, width.y, width.z});
                if (longest < 1.e-10)
                    return false;
                V scale;
                for (int j = 0; j < 3; ++j)
                    scale[j] = size[j] / std::max(width[j], longest * .16);
                for (auto& v : part) {
                    auto n = (asDouble(v) - lo) * scale;
                    v = F(float(n.x), float(n.y), float(n.z));
                }
                auto n = meshopt_simplifyWithUpdate(ids.data(), ids.size(), &part[0].x, part.size(), sizeof(F),
                                                    nullptr, 0, nullptr, 0, nullptr, goal * 3, 1.f, 0);
                if (n < 3 || n > goal * 3)
                    return false;
                ids.resize(n);
                for (auto& v : part)
                    for (int axis = 0; axis < 3; ++axis)
                        v[axis] = float(std::clamp(lo[axis] + v[axis] / scale[axis], lo[axis], hi[axis]));
            }
            // Only referenced positions survive into the packed display copy.
            root.assign(part.size(), none);
            for (auto i : ids) {
                auto& v = root[i];
                if (v == none) {
                    v = uint32_t(points.size());
                    points.push_back(part[i]);
                }
                index.push_back(v);
            }
        }
        if (!pass) {
            if (!pattern.repeated)
                continue;
            for (auto& v : pattern.prototype)
                v = v + F(.5f, .5f, .5f);
            p.swap(pattern.prototype);
            corners.swap(pattern.base);
            mesh.pattern.swap(pattern.offsets);
            return true;
        }
        if (index.size() > 3 * maxFacets || index.size() < 12)
            return false;
        p.swap(points);
        corners.swap(index);
        return true;
    }
    return false;
}
struct Normal {
    V area;
    uint32_t first = 0;
};
struct Variant {
    uint32_t next;
    uint16_t index;
};
// Vertices are quantized in part space. The lighting transform later
// applies the inverse transpose of the real, non-uniform part scale.
void pack(Geometry& out, const Positions& p, const Corners& source, V size) {
    Corners indices;
    indices.reserve(source.size());
    std::vector<Normal> normals(p.size());
    std::vector<V> face;
    face.reserve(source.size() / 3);
    for (size_t k = 0; k < source.size(); k += 3) {
        auto a = source[k], b = source[k + 1], c = source[k + 2];
        V n = asDouble(p[b] - p[a]).Cross(asDouble(p[c] - p[a]));
        if (n.Dot(n) < 1.e-22)
            continue;
        indices.push_back(a);
        indices.push_back(b);
        indices.push_back(c);
        face.push_back(unit(n));
        normals[a].area += n;
        normals[b].area += n;
        normals[c].area += n;
    }
    if (indices.size() < 12 || indices.size() > 3 * maxFacets)
        throw std::runtime_error(dense);
    std::vector<Variant> variants;
    variants.reserve(indices.size());
    out.indices.reserve(indices.size());
    out.vertices.reserve(std::min(p.size(), indices.size()));
    for (size_t k = 0; k < indices.size(); ++k) {
        auto id = indices[k];
        auto& normal = normals[id];
        V n = face[k / 3];
        // Blend normals across gentle curves but preserve a hard crease.
        if (normal.area.Dot(normal.area) > 1.e-22 && unit(normal.area / size).Dot(unit(n / size)) > .90)
            n = unit(normal.area);
        int8_t sn[3];
        for (int j = 0; j < 3; ++j)
            sn[j] = int8_t(lround(n[j] * 127.));
        auto link = normal.first;
        while (link) {
            auto& v = out.vertices[variants[link - 1].index];
            if (sn[0] == v.n[0] && sn[1] == v.n[1] && sn[2] == v.n[2])
                break;
            link = variants[link - 1].next;
        }
        if (!link) {
            PackedVertex v;
            for (int j = 0; j < 3; ++j) {
                v.p[j] = int16_t(lround((double(p[id][j]) - .5) * 65534.));
                v.n[j] = sn[j];
                v.rgb[j] = 255;
            }
            variants.push_back({normal.first, uint16_t(out.vertices.size())});
            normal.first = link = uint32_t(variants.size());
            out.vertices.push_back(v);
        }
        out.indices.push_back(variants[link - 1].index);
    }
    out.vertices.shrink_to_fit();
}
void levels(Geometry& mesh, const std::atomic<bool>& stop) {
    if (mesh.indices.size() * mesh.copies() <= 3 * 180)
        return;
    Positions points;
    points.reserve(mesh.vertices.size());
    for (auto& v : mesh.vertices)
        points.push_back(F(float(v.p[0]), float(v.p[1]), float(v.p[2])) * (1.f / 65534.f));
    Corners idx(mesh.indices.begin(), mesh.indices.end()), temp(idx.size());
    size_t last = idx.size();
    for (int i = 0; i < 2; ++i) {
        running(stop);
        size_t goal = 3 * (i ? std::max<size_t>(120, idx.size() / 60) : std::max<size_t>(480, idx.size() / 12));
        if (mesh.copies() > 1)
            goal = 3 * std::max<size_t>(12, (i ? 18000 : 60000) / mesh.copies());
        if (goal >= last * .88)
            continue;
        auto n =
            meshopt_simplify(temp.data(), idx.data(), idx.size(), &points[0].x, points.size(), sizeof(F), goal,
                             mesh.copies() > 1 ? (i ? .23f : .065f)
                             : i               ? .046f
                                               : .009f,
                             meshopt_SimplifyPermissive);
        if (n < 12 || n > last * .82)
            continue;
        mesh.detail[i].assign(temp.begin(), temp.begin() + n);
        last = n;
    }
}
} // namespace
std::shared_ptr<Geometry> designLevels(Positions points, Corners faces, V lower, V size, bool flip,
                                       const std::atomic<bool>& stop) {
    auto result = std::make_shared<Geometry>();
    for (auto& q : points) {
        auto t = (asDouble(q) - lower) / size;
        q = F(float(t.x), float(t.y), float(t.z));
    }
    if (flip)
        for (size_t k = 0; k < faces.size(); k += 3)
            std::swap(faces[k + 1], faces[k + 2]);
    running(stop);
    components(*result, points, faces, size, stop);
    if (faces.size() > 3 * 125000 || points.size() > 65000) {
        Positions proxy;
        Corners indices;
        for (uint32_t grid : {100u, 72u, 51u, 35u, 24u, 16u, 11u, 7u, 4u}) {
            if (!reduceInput(points, faces, proxy, indices, grid, stop))
                continue;
            points.swap(proxy);
            faces.swap(indices);
            break;
        }
        if (faces.size() > 3 * 125000 || points.size() > 65000)
            throw std::runtime_error(dense);
    }
    running(stop);
    simplify(faces, points, std::min<size_t>(maxFacets, Geometry::drawBudget / result->copies()), .12f);
    running(stop);
    pack(*result, points, faces, size);
    levels(*result, stop);
    return result;
}
} // namespace tide
