#include "Corridors.h"
#include "Roads.h"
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
int xcell(V p) {
    return int(floor(p.x / townPitch + .5));
}
int zcell(V p) {
    return int(floor((p.z - townOffset) / townPitch + .5));
}
double norm(V d) {
    return d.x * d.x + d.z * d.z;
}
struct Pair {
    int from, to;
    double length;
};
struct Result {
    std::vector<unsigned> marks;
    int expanded = 0;
    double km = 0.;
    bool exhausted = false;
};
std::vector<Pair> pairs(bool sample) {
    const auto& list = townSites();
    std::vector<Pair> tasks;
    if (sample) {
        for (auto& names : std::vector<std::pair<std::string, std::string>>{{"Cairo", "Alexandria"},
                                                                            {"Amsterdam", "Rotterdam"},
                                                                            {"Berlin", "Leipzig"},
                                                                            {"Paris", "Rouen"},
                                                                            {"Paris", "Lille"},
                                                                            {"San Diego", "Los Angeles"},
                                                                            {"Moscow", "Tula"},
                                                                            {"Milan", "Turin"},
                                                                            {"Mumbai", "Pune"},
                                                                            {"Shanghai", "Nanjing"},
                                                                            {"Sydney", "Newcastle"},
                                                                            {"Shanghai", "Ningbo"},
                                                                            {"London", "Oxford"},
                                                                            {"New York", "Philadelphia"},
                                                                            {"Seoul", "Incheon"},
                                                                            {"Bangkok", "Chiang Mai"}}) {
            int a = matchPlace(names.first).at(0), b = matchPlace(names.second).at(0);
            tasks.push_back({a, b, flat(list[a].pos, list[b].pos)});
        }
        return tasks;
    }
    // Relative neighbourhood between named towns. Two closer, comparable
    // centres can share one road. No mesh, atlas, or real route is included.
    std::vector<int> towns;
    for (int i = 0; i < int(list.size()); ++i) {
        auto p = list[i].pos;
        auto t = district(xcell(p), zcell(p));
        if (t.place == i && t.exists())
            towns.push_back(i);
    }
    for (int i : towns) {
        std::vector<std::pair<double, int>> near;
        auto a = list[i].pos;
        for (int j : towns) {
            if (i == j)
                continue;
            auto d = norm(list[j].pos - a);
            if (d < 360000. * 360000.)
                near.push_back({d, j});
        }
        std::sort(near.begin(), near.end());
        for (auto [dd, j] : near) {
            if (j <= i || dd < 13900. * 13900.)
                continue;
            auto b = list[j].pos;
            double d = sqrt(dd);
            if (d > 198000. + 8300. * std::min(list[i].rank, list[j].rank))
                continue;
            bool share = false;
            for (auto [dist, k] : near) {
                if (dist >= dd * .947)
                    break;
                auto other = norm(list[k].pos - b);
                if (other < dd * .947 && sqrt(dist) + sqrt(other) < 1.272 * d) {
                    share = true;
                    break;
                }
            }
            if (!share)
                tasks.push_back({i, j, d});
        }
    }
    return tasks;
}
// Keep established settlement footprints, port entrances, bridges and
// existing roads free of new buildings. Use centreline construction only
// for potential conflicts, after two cheap bounds tests.
bool clearSite(const Town& t) {
    std::array<Town, 25> close;
    int count = 0;
    for (int j = t.j - 2; j <= t.j + 2; ++j)
        for (int i = t.i - 2; i <= t.i + 2; ++i) {
            auto q = district(i, j);
            if (!q.exists())
                continue;
            double d = flat(t.p, q.p);
            if (d < 3350. || (q.place >= 0 && d < 7900.) || (q.field >= 0 && d < 4300.))
                return false;
            if (d < 6120.)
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
Result route(const Pair& pair, const Pack& existing) {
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
    std::deque<Cell> cells;
    std::unordered_map<unsigned, int> ids;
    ids.reserve(768);
    const double search = pair.length + std::clamp(pair.length * .38, 25000., 76000.);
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
                t = roadsideSite(i, j, prior->second);
            else {
                t = roadsideSite(i, j, 0);
                if (!t.exists() || !clearSite(t))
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
    int limit = std::clamp(int(pair.length / 108.), 370, 1900);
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
                if (w >= cells[v].dist || !passable(t, q))
                    continue;
                cells[v].dist = w;
                cells[v].parent = i;
                stack.push({w + 1.38 * flat(q.p, b), v});
            }
    }
    return result;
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
    if (argc == 4 && std::string(argv[3]) != "--sample")
        return 2;
    loadRelief(argv[1], GroundData::RuralSurvey);
    bool sample = argc == 4 && std::string(argv[3]) == "--sample";
    auto tasks = pairs(sample);
    Pack pack;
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
                    solutions[q] = route(tasks[base + q], pack);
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
    std::vector<unsigned> rows;
    for (auto [k, h] : pack)
        rows.push_back(k | h);
    std::sort(rows.begin(), rows.end());
    return ok == 0 || !writeSet(argv[2], rows);
}
