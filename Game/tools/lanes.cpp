#include "Coast.h"
#include "Quarters.h"
#include "Landscape.h"
#include <fstream>
#include <iostream>
#include <map>
#include <set>
using namespace tide;
namespace {
// Offline infill across vacant street edges only. A cell has four
// frontage bits, including its half of a page boundary.
using Cell = std::pair<int, int>;
using Table = std::map<Cell, std::map<int, unsigned>>;
constexpr double pitch = CityPage::step;
constexpr int cells = CityPage::columns;
V pos(Cell j) {
    return {j.first * pitch, 0., j.second * pitch + townOffset};
}
Cell corner(V p) {
    return {int(std::lround(p.x / pitch)), int(std::lround((p.z - townOffset) / pitch))};
}

// The only extra runtime state is the released set of edge bits. Work in
// a bounded 18 km window offline, then fold duplicate edges across cities.
constexpr int side = 199, n = side * side;
static_assert(n <= 65535);
struct Run {
    uint32_t active = 0, components = 0, before = 0, after = 0, newLanes = 0, checked = 0;
};
struct PageIndex {
    Table pages;
    bool contains(int x, int z, int mask) const {
        int i = int(std::floor((x + cells * .5) / cells)), j = int(std::floor((z + cells * .5) / cells));
        auto page = pages.find({i, j});
        if (page == pages.end())
            return false;
        int local = (x - i * cells + cells / 2) + (z - j * cells + cells / 2) * cells;
        auto e = page->second.find(local);
        return e != page->second.end() && (e->second & mask);
    }
    void add(int x, int z, unsigned mask) {
        int i = int(std::floor((x + cells * .5) / cells)), j = int(std::floor((z + cells * .5) / cells));
        int a = x - i * cells + cells / 2, b = z - j * cells + cells / 2;
        pages[{i, j}][a + b * cells] |= mask;
    }
    void save(std::filesystem::path path) const {
        std::ofstream out(path, std::ios::binary);
        uint32_t count = uint32_t(pages.size());
        out.write("FTROAD01", 8);
        out.write(reinterpret_cast<const char*>(&count), 4);
        auto put = [&](int x) {
            uint16_t code = uint16_t(x);
            out.write(reinterpret_cast<const char*>(&code), 2);
        };
        for (auto& [address, list] : pages) {
            put(address.first);
            put(address.second);
            put(int(list.size()));
            for (auto [id, mask] : list)
                put(id | (mask << 12));
        }
        auto bytes = out.tellp();
        out.close();
        if (!out)
            throw std::runtime_error("Street export failure");
        std::cout << count << " pages, " << bytes << " bytes\n";
    }
};
struct Street {
    uint8_t sides = 0;
    bool gate = false, checked = false, blocked = false;
};
struct Node {
    int root = -1;
    int next = -1, tail = -1;
    bool connected = false, active = false, original = false;
    Street e[2];
};
struct District {
    PageIndex& results;
    Run& stats;
    V begin;
    std::vector<Node> nodes;
    struct Visit {
        int previous = -1, steps = 0, stamp = -1;
    };
    std::vector<Visit> wave;
    std::vector<int> queue;
    int attempt = 0;
    V point(int i) const { return begin + V{(i % side) * pitch, 0., (i / side) * pitch}; }
    int index(V v) const {
        return int(std::lround((v.x - begin.x) / pitch)) + side * int(std::lround((v.z - begin.z) / pitch));
    }
    bool interior(int i) const { return i >= side && i < n - side && i % side != 0 && i % side != side - 1; }
    void wake(int i) {
        if (nodes[i].active)
            return;
        nodes[i].active = true;
        nodes[i].tail = i;
    }
    int root(int x) {
        while (nodes[x].root >= 0) {
            int p = nodes[x].root;
            if (nodes[p].root >= 0)
                nodes[x].root = nodes[p].root;
            x = p;
        }
        return x;
    }
    void merge(int i, int j, bool connected) {
        wake(i);
        wake(j);
        i = root(i);
        j = root(j);
        if (i != j) {
            if (nodes[j].root < nodes[i].root)
                std::swap(i, j);
            auto& a = nodes[i];
            auto& b = nodes[j];
            nodes[a.tail].next = j;
            a.tail = b.tail;
            a.root += b.root;
            b.root = i;
            a.connected |= b.connected;
        }
        nodes[i].connected |= connected;
    }
    Street& edge(int l, int r) { return nodes[std::min(l, r)].e[std::abs(l - r) > 1]; }
    void record(int a, int b, Street& street) {
        auto [x, z] = corner(point(std::min(a, b)));
        bool south = std::abs(a - b) > 1;
        bool cut = (south ? x + cells / 2 : z + cells / 2) % cells == 0;
        if (!street.sides)
            ++stats.newLanes;
        if (!(street.sides & 1))
            results.add(x, z, south ? 1 : 4);
        if (cut && !(street.sides & 2))
            results.add(x - int(south), z - int(!south), south ? 2 : 8);
        street.sides = 3;
    }
    void import(const CityPage& page) {
        for (int i = 0; i < cells * cells; ++i) {
            auto mask = page.edges(i);
            if (!mask)
                continue;
            auto p = page.origin(i) - V{pitch * .5, 0., pitch * .5};
            if (p.x < begin.x + pitch || p.z < begin.z + pitch || p.x > begin.x + (side - 3) * pitch ||
                p.z > begin.z + (side - 3) * pitch)
                continue;
            int j = index(p);
            if (mask & 1)
                nodes[j].e[1].sides |= 1;
            if (mask & 2)
                nodes[j + 1].e[1].sides |= 2;
            if (mask & 4)
                nodes[j].e[0].sides |= 1;
            if (mask & 8)
                nodes[j + side].e[0].sides |= 2;
        }
    }
    bool clear(int a, int b, Street& e) {
        if (e.checked)
            return !e.blocked;
        e.checked = e.blocked = true;
        ++stats.checked;
        V p = point(a), q = point(b);
        auto at = streetEdge(p, q);
        if (at.bridge)
            return false;
        e.gate = at.connected;
        V along = (q - p) / pitch, across{along.z, 0., -along.x};
        auto ok = [&](V p) {
            auto surface = roadSample(p.x, p.z);
            if (!surface.paved(2.65) && developed(p.x, p.z, 0.))
                return false;
            double h = earthFloor(p.x, p.z);
            if (h < 1.04 || h > 5550.)
                return false;
            auto coast = coastalSurvey(p.x, p.z);
            return coast.mapped < .7 || coast.water < .367 || coast.elevation > 37.;
        };
        if (!ok((p + q) * .5) || !ok(q) || !ok(p))
            return false;
        for (double shift : {0., -2.89, 2.89}) {
            double last = 0.;
            for (int i = 0; i <= 32; ++i) {
                V u = p + across * shift + along * (i * 3.);
                double h = earthFloor(u.x, u.z);
                if (h < .861 || (i && std::abs(h - last) > .426))
                    return false;
                u.y = h + .2;
                if (districtObstacle(u, 1.64))
                    return false;
                if ((i % 4 == 2) && !ok(u))
                    return false;
                last = h;
            }
        }
        e.blocked = false;
        return true;
    }
    bool solve(int firstNode, int depth) {
        int group = root(firstNode);
        if (nodes[group].connected)
            return false;
        queue.clear();
        ++attempt;
        for (int i = group; i >= 0; i = nodes[i].next) {
            queue.push_back(i);
            wave[i] = {-1, 0, attempt};
        }
        int goal = -1, from = -1, score = 100000;
        for (size_t j = 0; j < queue.size(); ++j) {
            int i = queue[j];
            int distance = wave[i].steps + 1;
            if (distance > depth || distance * 8 > score)
                break;
            for (int z : {i - 1, i + 1, i - side, i + side}) {
                if (!interior(z) || wave[z].stamp == attempt)
                    continue;
                auto& e = edge(i, z);
                if (e.sides)
                    continue;
                int link = root(z);
                if (nodes[z].active && link == group)
                    continue;
                if (!clear(i, z, e))
                    continue;
                if (e.gate || nodes[z].active) {
                    bool exit = e.gate || nodes[link].connected;
                    int cost = distance * 8 + (exit ? 0 : 13);
                    if (cost < score) {
                        score = cost;
                        goal = z;
                        from = i;
                    }
                } else if (distance < depth) {
                    wave[z] = {i, distance, attempt};
                    queue.push_back(z);
                }
            }
        }
        if (goal < 0)
            return false;
        for (int p = from; p >= 0; p = wave[p].previous) {
            auto& segment = edge(p, goal);
            record(p, goal, segment);
            merge(p, goal, segment.gate);
            goal = p;
        }
        return true;
    }
    void run(V site, int maxDepth) {
        auto pages = cityPages(site, 6410.);
        if (pages.empty())
            return;
        begin = pos(corner(site)) - V{pitch * (side / 2), 0., pitch * (side / 2)};
        std::fill(nodes.begin(), nodes.end(), Node{});
        for (auto& page : pages)
            import(*page);
        // Merge results when two Natural Earth sites share a chart.
        for (int i = 0; i < n; ++i) {
            if (!interior(i))
                continue;
            auto [x, z] = corner(point(i));
            for (int k : {0, 1}) {
                auto& e = nodes[i].e[k];
                int dest = i + (k ? side : 1);
                if (e.sides != 3 && results.contains(x, z, k ? 1 : 4))
                    e.sides = 3;
                if (!e.sides)
                    continue;
                if (e.sides != 3 && ((k ? x : z) + cells / 2) % cells == 0)
                    record(i, dest, e);
                auto hit = streetEdge(point(i), point(dest));
                if (hit.bridge)
                    continue;
                e.gate = hit.connected;
                merge(i, dest, e.gate);
            }
        }
        for (int i = 0; i < n; ++i)
            if ((nodes[i].original = nodes[i].active) && root(i) == i) {
                stats.active -= nodes[i].root;
                ++stats.components;
                if (nodes[i].connected)
                    stats.before -= nodes[i].root;
            }
        for (int depth = 1; depth <= maxDepth; ++depth) {
            for (int i = 0; i < n; ++i) {
                if (!nodes[i].active || root(i) != i || nodes[i].connected)
                    continue;
                if (depth > 2 && -nodes[i].root < depth)
                    continue;
                solve(i, depth);
            }
        }
        for (int i = 0; i < n; ++i)
            if (nodes[i].original && nodes[root(i)].connected)
                ++stats.after;
    }
    District(PageIndex& storage, Run& perf) : results(storage), stats(perf), nodes(n), wave(n) {
        queue.reserve(n);
    }
};
} // namespace
int main(int argc, char** argv) {
    if (argc < 3)
        return 2;
    loadRelief(argv[1], GroundData::Terrain);
    PageIndex data;
    Run stats;
    District job(data, stats);
    int i = 0;
    bool sample = argc > 3;
    for (auto& site : townSites()) {
        if (site.field < 0)
            continue;
        if (sample && site.name != "Hong Kong" && site.name != "Shanghai" && site.name != "Lisbon" &&
            site.name != "New York" && site.name != "Nice" && site.name != "Boston" &&
            site.name != "Kawasaki" && site.name != "Catania" && site.name != "Mumbai" &&
            site.name != "Sacramento" && site.name != "Oslo" && site.name != "Tokyo")
            continue;
        auto was = stats;
        job.run(site.pos, 5);
        if (sample) {
            std::cout << site.name << " " << stats.active - was.active << " nodes in "
                      << stats.components - was.components << " groups, " << stats.before - was.before << " -> "
                      << stats.after - was.after << ", " << stats.newLanes - was.newLanes << " added "
                      << stats.checked - was.checked << " checked" << std::endl;
        }
        if (++i % 25 == 0)
            std::cout << i << " charts, " << stats.newLanes << " added " << stats.checked << " checked"
                      << std::endl;
    }
    std::cout << i << " charts, " << stats.active << " nodes in " << stats.components << " local components, "
              << stats.before << " -> " << stats.after << ", " << stats.newLanes << " extra streets\n";
    data.save(argv[2]);
}
