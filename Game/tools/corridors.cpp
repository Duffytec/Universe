#include "Corridors.h"
#include "Roads.h"
#include "TownPairs.h"
#include "Wayfinding.h"
#include "Landscape.h"
#include <atomic>
#include <cmath>
#include <deque>
#include <fstream>
#include <iostream>
#include <queue>
#include <thread>
#include <unordered_map>

using namespace tide;
namespace {
using namespace tide::survey;
struct Result {
    std::vector<unsigned> marks;
    std::vector<unsigned> path;
    int expanded = 0;
    double km = 0.;
    bool exhausted = false;
};
// Keep established settlement footprints, port entrances, bridges and
// existing roads free of new buildings. Use centreline construction only
// for potential conflicts, after two cheap bounds tests.
bool clearSite(const Town& t, bool extend) {
    std::array<Town, 49> close;
    int count = 0;
    int radius = extend ? 3 : 2;
    for (int j = t.j - radius; j <= t.j + radius; ++j)
        for (int i = t.i - radius; i <= t.i + radius; ++i) {
            auto q = district(i, j);
            if (!q.exists())
                continue;
            double d = flat(t.p, q.p);
            // Small mountain towns often have only one viable pass, closer
            // than the original open-country spacing. Keep the entire
            // mapped urban footprint free of new approaches.
            if (extend) {
                if (d < 2190. || (q.field >= 0 && d < 8360.) ||
                    (q.place >= 0 && townSites()[q.place].field >= 0 && d < 11600.))
                    return false;
            } else if (d < 3350. || (q.place >= 0 && d < 7900.) || (q.field >= 0 && d < 4300.))
                return false;
            if (d < (extend ? 8050. : 6120.))
                close[count++] = q;
        }
    for (int u = 0; u < count; ++u)
        for (int v = 0; v < u; ++v) {
            auto& a = close[u];
            auto& b = close[v];
            auto d = b.p - a.p;
            double d2 = norm(d);
            if (d2 > 8280. * 8280. || d2 < 1020. * 1020.)
                continue;
            d.y = 0.;
            auto e = t.p - a.p;
            // A new vertex in the relative neighbourhood of an existing
            // junction can suppress its original road, even well outside
            // the physical right of way.
            if (extend && (a.roadside || b.roadside) &&
                std::max(norm(a.p - t.p), norm(b.p - t.p)) < .939 * d2 && !throughRoad(a, b).path.empty())
                return false;
            if (norm(d * std::clamp(e.Dot(d) / d2, 0., 1.) - e) > 1200. * 1200.)
                continue;
            auto road = throughRoad(a, b);
            for (auto p : road.path)
                if (norm(t.p - p) < 574. * 574.)
                    return false;
        }
    return true;
}
using Pack = std::unordered_map<unsigned, unsigned>;
struct Cell {
    Town t;
    double dist = 1.e20;
    int parent = -1;
    bool visited = false;
};
// Search the actual graded graph without relying on the shipping ways
// index. Keep the first pass intact wherever a short local route exists.
bool shortRoute(const Pair& pair) {
    auto town = [](int id) {
        auto p = townSites()[id].pos;
        return district(xcell(p), zcell(p));
    };
    auto a = town(pair.from), b = town(pair.to);
    auto path = drive::search({drive::Access(a)}, {drive::Access(b)}, 2048);
    if (path.cells.empty())
        return false;
    double length = 0.;
    for (size_t i = 1; i < path.cells.size(); ++i) {
        auto q = path.cells[i];
        auto t = district(q.i, q.j);
        length += drive::roadLength(a, t);
        if (length > pair.length * 2.35)
            return false;
        a = t;
    }
    return true;
}
Result route(const Pair& pair, const Pack& existing, bool extend) {
    Result result;
    const auto& list = townSites();
    auto a = list[pair.from].pos, b = list[pair.to].pos;
    // Reject open water. Short straits and valleys may have a bridge
    // or a path around the shore. The search itself checks every grade.
    double sea = 0.;
    for (double s = 2500.; s < pair.length; s += 4000.) {
        V p = mix(a, b, s / pair.length);
        sea = naturalElevation(p.x, p.z) < -58. ? sea + 4000. : 0.;
        if (sea > std::clamp(.21 * pair.length, 18000., 42000.))
            return result;
    }
    if (extend && shortRoute(pair))
        return result;
    std::deque<Cell> cells;
    std::unordered_map<unsigned, int> ids;
    ids.reserve(768);
    const double search = pair.length + (extend ? std::clamp(pair.length * .93, 97000., 239000.)
                                                : std::clamp(pair.length * .38, 25000., 76000.));
    auto offer = [&](int i, int j) {
        unsigned key = trailKey(i, j);
        auto [it, added] = ids.emplace(key, -1);
        if (!added)
            return it->second;
        V mid(i * townPitch, 0., j * townPitch + townOffset);
        if (flat(mid, a) + flat(mid, b) > search + 2300.)
            return -1;
        auto t = district(i, j);
        if (!t.exists()) {
            if (flat(mid, {}) < 29100. || flat(mid, valleyOrigin()) < 15700.)
                return -1;
            auto prior = existing.find(key);
            if (prior != existing.end())
                t = roadsideSite(i, j, extend ? 0u : prior->second);
            else {
                t = roadsideSite(i, j, 0);
                if (!t.exists() || !clearSite(t, extend))
                    return -1;
            }
        }
        if (!t.exists())
            return -1;
        it->second = int(cells.size());
        cells.push_back({t});
        return it->second;
    };
    const int start = offer(xcell(a), zcell(a)), end = offer(xcell(b), zcell(b));
    if (start < 0 || end < 0 || start == end)
        return result;
    using Entry = std::pair<double, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> stack;
    cells[start].dist = 0.;
    stack.push({0., start});
    int limit = extend ? std::clamp(int(pair.length / 32.), 5700, 9500)
                       : std::clamp(int(pair.length / 108.), 370, 1900);
    while (!stack.empty()) {
        auto [cost, i] = stack.top();
        stack.pop();
        auto& here = cells[i];
        if (here.visited)
            continue;
        if (++result.expanded > limit) {
            result.exhausted = true;
            break;
        }
        here.visited = true;
        if (i == end) {
            int child = -1;
            while (i >= 0) {
                auto& t = cells[i].t;
                if (extend)
                    result.path.push_back(trailKey(t.i, t.j));
                int prev = cells[i].parent;
                if (prev >= 0)
                    result.km += flat(t.p, cells[prev].t.p) / 1000.;
                if (prev >= 0 && child >= 0 && t.roadside) {
                    auto key = trailKey(t.i, t.j);
                    if (!existing.count(key)) {
                        auto axis = cells[child].t.p - cells[prev].t.p;
                        unsigned orientation = unsigned(int(std::lround(azimuth(axis) * 32. / pi))) & 15u;
                        result.marks.push_back(key | orientation);
                    }
                }
                child = i;
                i = prev;
            }
            break;
        }
        auto& t = here.t;
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx) {
                if (!dx && !dz)
                    continue;
                int v = offer(t.i + dx, t.j + dz);
                if (v < 0 || cells[v].visited)
                    continue;
                auto& q = cells[v].t;
                auto d = flat(t.p, q.p);
                double extra = q.roadside && !existing.count(trailKey(q.i, q.j)) ? 4430. : 0.;
                double w = here.dist + d + extra + std::abs(t.p.y - q.p.y) * 3.5;
                // A grade alone can look possible where a nearby older town
                // suppresses the edge. Here we can consult the pruned graph.
                if (w >= cells[v].dist || (extend ? throughRoad(t, q).path.empty() : !passable(t, q)))
                    continue;
                cells[v].dist = w;
                cells[v].parent = i;
                stack.push({w + (extend ? 1.64 : 1.38) * flat(q.p, b), v});
            }
    }
    return result;
}
using Turns = std::unordered_map<unsigned, std::vector<unsigned>>;
// A new junction faces along its road unless doing so shortens the
// approach too much for a safe grade. The route search used zero yaw.
// Rotate one site at a time, preserving every required incident grade.
void setBearings(Pack& pack, const Turns& turns) {
    auto site = [](unsigned key) { return district(int(key >> 4 & 16383u) - 8192, int(key >> 18) - 8192); };
    auto proposal = [](unsigned key, unsigned yaw) {
        return roadsideSite(int(key >> 4 & 16383u) - 8192, int(key >> 18) - 8192, yaw);
    };
    std::vector<unsigned> work;
    for (auto& [key, angle] : pack)
        if (!site(key).exists()) {
            work.push_back(key | angle);
            angle = 0;
        }
    std::sort(work.begin(), work.end());
    for (auto row : work) {
        unsigned key = row & ~15u;
        if (!(row & 15u))
            continue;
        std::vector<Town> adjacent;
        for (unsigned edge : turns.at(key)) {
            auto t = site(edge);
            adjacent.push_back(t.exists() ? t : proposal(edge, pack.at(edge)));
        }
        // Step alternately to either side of the desired bearing.
        for (int n = 0; n < 16; ++n) {
            unsigned yaw = (row + unsigned(n & 1 ? -(n + 1) / 2 : n / 2)) & 15u;
            auto t = proposal(key, yaw);
            if (std::all_of(adjacent.begin(), adjacent.end(), [&](const Town& q) { return passable(t, q); })) {
                pack.at(key) = yaw;
                break;
            }
        }
    }
}
// Test both tyre tracks at an existing town's gate. Two branches can
// share an exit yet require different lengths of level road before one
// starts climbing. Keep the original grade all the way to the fork.
bool joinsAtGrade(const Town& stop) {
    for (int j = stop.j - 2; j <= stop.j + 2; ++j)
        for (int i = stop.i - 2; i <= stop.i + 2; ++i) {
            auto existing = district(i, j);
            if (!existing.exists())
                continue;
            auto arc = throughRoad(existing, stop);
            if (arc.path.empty())
                continue;
            auto last = arc.path.front();
            for (auto p : arc.path) {
                if (flat(arc.path.front(), p) > 206.)
                    break;
                V side{p.z - last.z, 0., last.x - p.x};
                if (side.Dot(side) > .001) {
                    side = unit(side) * 1.023;
                    for (auto q : {p - side, p + side})
                        if (std::abs(roadLevel(q) - p.y) > .24)
                            return false;
                }
                last = p;
            }
        }
    return true;
}
bool writeSet(const std::filesystem::path& path, const std::vector<unsigned>& rows) {
    std::ofstream out(path, std::ios::binary);
    out.write("FTWAY001", 8);
    for (auto r : rows)
        out.write(reinterpret_cast<const char*>(&r), 4);
    out.close();
    return bool(out);
}
// With all surveyed junctions visible, real terrain cuts can change a
// provisional pass. Peel isolated branches before shipping. Removing a
// blocking candidate can expose an alternative road, never hide one.
int prune(const std::filesystem::path& source, const std::filesystem::path& path) {
    loadRelief(source, GroundData::Terrain);
    std::ifstream file(source / "corridors.bin", std::ios::binary);
    if (!file)
        return 1;
    file.seekg(8);
    std::vector<unsigned> codes;
    std::unordered_map<unsigned, int> ids;
    for (unsigned v; file.read(reinterpret_cast<char*>(&v), 4);) {
        ids.emplace(v & ~15u, int(codes.size()));
        codes.push_back(v);
    }
    file.close();
    struct Links {
        std::vector<int> other;
        int degree = 0, roots = 0;
        bool gone = false;
    };
    std::vector<Links> graph(codes.size());
    std::atomic<size_t> next{0};
    std::vector<std::thread> group;
    int jobs = std::min(5, std::max(1, int(std::thread::hardware_concurrency()) - 2));
    const auto& table = ids;
    for (int worker = 0; worker < jobs; ++worker)
        group.emplace_back([&] {
            for (size_t k; (k = next.fetch_add(1)) < codes.size();) {
                auto code = codes[k];
                auto t = district(int((code >> 4) & 16383u) - 8192, int(code >> 18) - 8192);
                if (!t.roadside || !t.exists())
                    continue;
                auto& g = graph[k];
                for (int z = t.j - 2; z <= t.j + 2; ++z)
                    for (int x = t.i - 2; x <= t.i + 2; ++x) {
                        if (x == t.i && z == t.j)
                            continue;
                        auto q = district(x, z);
                        if (!q.exists() || throughRoad(t, q).path.empty())
                            continue;
                        ++g.degree;
                        if (q.roadside)
                            g.other.push_back(table.at(trailKey(x, z)));
                        else
                            ++g.roots;
                    }
            }
        });
    for (auto& w : group)
        w.join();
    std::vector<int> queue;
    for (int i = 0; i < int(graph.size()); ++i)
        if (graph[i].degree < 2)
            queue.push_back(i);
    while (!queue.empty()) {
        int i = queue.back();
        queue.pop_back();
        graph[i].gone = true;
        for (int j : graph[i].other)
            if (!graph[j].gone && --graph[j].degree == 1)
                queue.push_back(j);
    }
    // Also discard closed loops with fewer than two outside approaches.
    std::vector<uint8_t> visited(graph.size());
    for (int i = 0; i < int(graph.size()); ++i)
        if (!visited[i] && !graph[i].gone) {
            queue.clear();
            queue.push_back(i);
            visited[i] = 1;
            int roots = 0;
            for (size_t k = 0; k < queue.size(); ++k) {
                auto& row = graph[queue[k]];
                roots += row.roots;
                for (int j : row.other)
                    if (!visited[j] && !graph[j].gone) {
                        queue.push_back(j);
                        visited[j] = 1;
                    }
            }
            if (roots < 2)
                for (int j : queue)
                    graph[j].gone = true;
        }
    std::vector<unsigned> keep;
    for (size_t i = 0; i < graph.size(); ++i)
        if (!graph[i].gone)
            keep.push_back(codes[i]);
    std::cout << "Retained " << keep.size() << " of " << codes.size() << " junctions, " << 8 + 4 * keep.size()
              << " bytes\n";
    return keep.empty() || !writeSet(path, keep);
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 3 && argc != 4)
        return 1;
    if (argc == 4 && std::string(argv[3]) == "--prune")
        return prune(argv[1], argv[2]);
    bool sample = argc == 4 && std::string(argv[3]) == "--sample";
    bool extend = argc == 4 && std::string(argv[3]) == "--extend";
    if (argc == 4 && !sample && !extend)
        return 2;
    loadRelief(argv[1], extend ? GroundData::Terrain : GroundData::RuralSurvey);
    auto tasks = pairs(sample);
    Pack pack;
    Turns turns;
    if (extend) {
        // loadRelief validated the file. Do not overwrite a missing base.
        std::ifstream entries(std::filesystem::path(argv[1]) / "corridors.bin", std::ios::binary);
        entries.seekg(8);
        for (unsigned row; entries.read(reinterpret_cast<char*>(&row), 4);)
            pack.emplace(row & ~15u, row & 15u);
        if (pack.empty() || !entries.eof())
            return 3;
        std::cout << pack.size() << " original junctions\n";
    }
    auto tick = std::chrono::steady_clock::now();
    std::cout << std::unitbuf << tasks.size() << " candidate links\n";
    int ok = 0, already = 0, limited = 0;
    long long visited = 0;
    double length = 0.;
    // All workers in a batch see an immutable snapshot. Reduce in the
    // source order so the bytes do not depend on core count or scheduling.
    constexpr size_t chunk = 64;
    int workers = std::min(5, std::max(1, int(std::thread::hardware_concurrency()) - 2));
    for (size_t base = 0; base < tasks.size(); base += chunk) {
        std::vector<Result> solutions(std::min(chunk, tasks.size() - base));
        std::atomic<size_t> next{0};
        std::vector<std::thread> group;
        for (int j = 0; j < workers; ++j)
            group.emplace_back([&] {
                for (size_t q; (q = next.fetch_add(1)) < solutions.size();)
                    solutions[q] = route(tasks[base + q], pack, extend);
            });
        for (auto& w : group)
            w.join();
        for (size_t j = 0; j < solutions.size(); ++j) {
            auto& r = solutions[j];
            auto& p = tasks[base + j];
            if (r.km > 0.) {
                ++ok;
                length += r.km;
                already += r.marks.empty();
            }
            visited += r.expanded;
            limited += r.exhausted;
            for (size_t n = 1; n < r.path.size(); ++n) {
                auto a = r.path[n - 1], b = r.path[n];
                turns[a].push_back(b);
                turns[b].push_back(a);
            }
            for (auto code : r.marks)
                pack.emplace(code & ~15u, code & 15u);
            if (sample)
                std::cout << townSites()[p.from].name << " -> " << townSites()[p.to].name << " " << r.km
                          << "km, " << r.marks.size() << " new, " << r.expanded << " visits\n";
        }
        if (base % (chunk * 4) == 0 || base + chunk >= tasks.size())
            std::cout << base + solutions.size() << " / " << tasks.size() << " pairs, " << ok << " corridors, "
                      << already << " reused, " << limited << " capped, " << length << " km, " << pack.size()
                      << " stops, " << visited << " visits, "
                      << std::chrono::duration<double>(std::chrono::steady_clock::now() - tick).count()
                      << " s\n";
    }
    if (extend)
        setBearings(pack, turns);
    std::vector<unsigned> rows;
    for (auto [k, h] : pack) {
        if (extend) {
            int i = int(k >> 4 & 16383u) - 8192, j = int(k >> 18) - 8192;
            if (!district(i, j).roadside && !joinsAtGrade(roadsideSite(i, j, h)))
                continue;
        }
        rows.push_back(k | h);
    }
    std::sort(rows.begin(), rows.end());
    return (!extend && ok == 0) || rows.empty() || !writeSet(argv[2], rows);
}
