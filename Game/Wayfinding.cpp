#include "Wayfinding.h"
#include <cstring>
#include <deque>
#include <fstream>
#include <queue>
#include <unordered_map>

namespace tide::drive {
namespace {
constexpr double infinity = 1.e30;
using Entry = std::pair<double, int>;
using Queue = std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>>;
struct Label {
    double cost = infinity;
    int parent = -1, root = -1;
    bool closed = false;
};
struct Visit {
    Town town;
    Label paths[2];
    double potential = 0.;
};
// Ignore absent cells in the node store. Sparse countryside searches
// typically have many more rejected addresses than settlements.
struct Frontier {
    std::deque<Visit> nodes;
    std::unordered_map<uint64_t, int> ids;
    int add(Cell cell) {
        uint64_t key = (uint64_t(uint32_t(cell.i)) << 32) | uint32_t(cell.j);
        auto [it, inserted] = ids.try_emplace(key, -1);
        if (inserted) {
            auto t = district(cell.i, cell.j);
            if (t.exists()) {
                it->second = int(nodes.size());
                nodes.emplace_back();
                nodes.back().town = t;
            }
        }
        return it->second;
    }
};
double minimum(V p, const std::vector<Access>& ends) {
    double value = infinity;
    for (const auto& entry : ends)
        value = std::min(value, flat(p, entry.centre) + entry.cost);
    return value;
}
} // namespace

double roadLength(const Town& a, const Town& b) {
    auto link = throughRoad(a, b);
    if (link.path.size() < 2)
        return infinity;
    double length = flat(a.p, link.path.front()) + flat(b.p, link.path.back());
    for (size_t k = 1; k < link.path.size(); ++k)
        length += flat(link.path[k - 1], link.path[k]);
    return length;
}

// A car can start mid-link or on a side street. Stop at the first
// indexed junction along each candidate path so the local search does
// not expand into the entire region. Also used in the offline survey.
std::vector<Approach> join(const std::vector<Access>& from, const std::function<int(Cell)>& hub,
                           unsigned budget, unsigned choices, const std::atomic_bool* cancelled) {
    Frontier seen;
    Queue queue;
    auto offer = [&](int id, int parent, int root, double cost) {
        auto& next = seen.nodes[id].paths[0];
        if (next.cost <= cost)
            return;
        next = {cost, parent, root, false};
        queue.push({cost, id});
    };
    for (int k = 0; k < int(from.size()); ++k) {
        int id = seen.add(from[k].cell);
        if (id >= 0)
            offer(id, -1, k, from[k].cost);
    }
    unsigned expanded = 0;
    std::vector<Approach> found;
    while (!queue.empty() && expanded < budget && found.size() < choices) {
        if (cancelled && cancelled->load(std::memory_order_relaxed))
            return {};
        auto [cost, id] = queue.top();
        queue.pop();
        if (!found.empty() && cost > found.front().metres + 36000.)
            break;
        auto& v = seen.nodes[id];
        auto& path = v.paths[0];
        if (path.closed)
            continue;
        path.closed = true;
        ++expanded;
        auto& t = v.town;
        if (int anchor = hub({t.i, t.j}); anchor >= 0) {
            Approach a{path.root, anchor, cost, {}};
            for (int at = id; at >= 0; at = seen.nodes[at].paths[0].parent) {
                auto& q = seen.nodes[at].town;
                a.cells.push_back({q.i, q.j});
            }
            std::reverse(a.cells.begin(), a.cells.end());
            found.push_back(std::move(a));
            continue;
        }
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx) {
                if (!dx && !dz)
                    continue;
                int j = seen.add({t.i + dx, t.j + dz});
                if (j < 0)
                    continue;
                auto& next = seen.nodes[j];
                if (next.paths[0].closed || cost + flat(t.p, next.town.p) >= next.paths[0].cost)
                    continue;
                offer(j, id, path.root, cost + roadLength(t, next.town));
            }
    }
    return found;
}

// Bidirectional A* on the actual graded roads, including the streets
// from a town centre to the gates. Opposite potentials cancel at every
// meeting. Both minima together bound the cost of any unseen detour.
Route search(const std::vector<Access>& from, const std::vector<Access>& to, unsigned budget,
             const std::atomic_bool* cancelled) {
    if (from.empty() || to.empty())
        return {};
    Frontier seen;
    seen.ids.reserve(384);
    Queue queues[2];
    int meet = -1;
    double best = infinity;
    auto relax = [&](int side, int id, int parent, int root, double cost) {
        auto& node = seen.nodes[id];
        auto& label = node.paths[side];
        if (cost >= label.cost || label.closed)
            return;
        if (label.root < 0 && node.paths[1 - side].root < 0)
            node.potential = .5 * (minimum(node.town.p, to) - minimum(node.town.p, from));
        label = {cost, parent, root, false};
        queues[side].push({cost + (side ? -node.potential : node.potential), id});
        double d = cost + node.paths[1 - side].cost;
        if (d < best) {
            best = d;
            meet = id;
        }
    };
    for (int side : {0, 1}) {
        auto& list = side ? to : from;
        for (int k = 0; k < int(list.size()); ++k) {
            int id = seen.add(list[k].cell);
            if (id >= 0)
                relax(side, id, -1, k, list[k].cost);
        }
    }
    unsigned expanded = 0;
    while (!queues[0].empty() && !queues[1].empty()) {
        if (cancelled && cancelled->load(std::memory_order_relaxed))
            return {};
        const double a = queues[0].top().first, b = queues[1].top().first;
        if (a + b >= best)
            break;
        int side = b < a || (a == b && (expanded & 1u));
        auto& front = queues[side];
        int id = front.top().second;
        front.pop();
        auto& here = seen.nodes[id];
        auto& label = here.paths[side];
        if (label.closed)
            continue;
        if (++expanded > budget || seen.ids.size() > size_t(budget) * 8) {
            Route none;
            none.limit = true;
            return none;
        }
        label.closed = true;
        const auto& t = here.town;
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx) {
                if (!dx && !dz)
                    continue;
                int j = seen.add({t.i + dx, t.j + dz});
                if (j < 0)
                    continue;
                auto& next = seen.nodes[j];
                if (next.paths[side].closed || label.cost + flat(t.p, next.town.p) >= next.paths[side].cost)
                    continue;
                relax(side, j, id, label.root, label.cost + roadLength(t, next.town));
            }
    }
    if (meet < 0)
        return {};
    Route result;
    result.start = seen.nodes[meet].paths[0].root;
    result.finish = seen.nodes[meet].paths[1].root;
    for (int side : {0, 1}) {
        if (side)
            std::reverse(result.cells.begin(), result.cells.end());
        int at = side ? seen.nodes[meet].paths[1].parent : meet;
        for (; at >= 0; at = seen.nodes[at].paths[side].parent) {
            auto& t = seen.nodes[at].town;
            result.cells.push_back({t.i, t.j});
        }
    }
    return result;
}

namespace {
// Stored in increasing (j,i) order. Only junctions, cities and the
// occasional connection on a long straight have an adjacency list.
struct Junction {
    int16_t i, j;
    uint32_t start;
    Cell address() const { return {i, j}; }
};
struct RunEdge {
    uint16_t to, decametres;
    uint32_t direction;
};
struct Guide {
    std::vector<Junction> nodes;
    std::vector<RunEdge> edges;
    std::vector<uint8_t> steps;
    struct Move {
        uint16_t a, b, distance;
        uint8_t count;
    };
    // Read each little endian field separately. No native struct padding
    // is present on disk. Verify every step and both endpoints before use.
    bool read(std::istream& in) {
        // Reading in blocks avoids an istream sentry for every direction
        // byte on first opening the picker. Keep the short-read checks,
        // including fields split across block boundaries and trailing junk.
        char buffer[16384];
        size_t head = 0, filled = 0;
        auto field = [&](auto& v) {
            if (filled - head < sizeof(v)) {
                size_t left = filled - head;
                std::memmove(buffer, buffer + head, left);
                head = 0;
                auto got = in.rdbuf()->sgetn(buffer + left, sizeof(buffer) - left);
                if (got <= 0)
                    return false;
                filled = left + size_t(got);
                if (filled < sizeof(v))
                    return false;
            }
            std::memcpy(&v, buffer + head, sizeof(v));
            head += sizeof(v);
            return true;
        };
        char tag[8]{};
        uint32_t size = 0, count = 0;
        if (!field(tag) || std::string(tag, 8) != "FTWAYS01" || !field(size) || !field(count) || !size ||
            size > 65534 || !count || count > 160000)
            return false;
        nodes.resize(size + 1);
        for (size_t k = 0; k < size; ++k) {
            auto& n = nodes[k];
            if (!field(n.i) || !field(n.j) || (k && !(nodes[k - 1].address() < n.address())))
                return false;
            n.start = 0;
        }
        std::vector<Move> runs(count);
        steps.reserve(size * 14);
        for (auto& r : runs) {
            if (!field(r.a) || !field(r.b) || !field(r.distance) || !field(r.count) || r.a >= size ||
                r.b >= size || !r.distance || !r.count || r.count > 20)
                return false;
            Cell p = nodes[r.a].address();
            ++nodes[r.a].start;
            ++nodes[r.b].start;
            steps.push_back(r.count);
            for (size_t k = 0; k < r.count; ++k) {
                uint8_t d;
                if (!field(d) || d >= 25 || d == 12)
                    return false;
                p.i += d % 5 - 2;
                p.j += d / 5 - 2;
                steps.push_back(d);
            }
            if (!(p == nodes[r.b].address()))
                return false;
        }
        if (head != filled || in.peek() != std::char_traits<char>::eof())
            return false;
        // Prefix sums turn into write cursors, then into adjacency offsets.
        uint32_t end = 0, offset = 0;
        for (auto& v : nodes) {
            end += v.start;
            v.start = end;
        }
        edges.resize(end);
        for (auto& r : runs) {
            edges[--nodes[r.a].start] = {r.b, r.distance, offset << 1};
            edges[--nodes[r.b].start] = {r.a, r.distance, (offset << 1) | 1u};
            offset += r.count + 1;
        }
        return true;
    }
    int find(Cell at) const {
        auto end = nodes.end() - 1;
        auto it =
            std::lower_bound(nodes.begin(), end, at, [](const Junction& n, Cell c) { return n.address() < c; });
        return it != end && it->address() == at ? int(it - nodes.begin()) : -1;
    }
    void append(uint32_t direction, std::vector<Cell>& cells) const {
        auto s = steps.data() + (direction >> 1);
        bool back = direction & 1u;
        const int n = *s;
        auto a = cells.back();
        for (int k = 0; k < n; ++k) {
            int d = back ? 24 - s[n - k] : s[1 + k];
            a.i += d % 5 - 2;
            a.j += d / 5 - 2;
            cells.push_back(a);
        }
    }
    Route navigate(const std::vector<Access>& from, const std::vector<Access>& to,
                   const std::atomic_bool* cancel) const {
        if (nodes.empty())
            return {};
        auto id = [&](Cell c) { return find(c); };
        auto goals = join(to, id, 192, 4, cancel);
        if (goals.empty())
            return {};
        auto starts = join(from, id, 192, 4, cancel);
        if (starts.empty())
            return {};
        Queue queue;
        struct Arrival {
            double cost = infinity;
            int parent = -1;
            int incoming = -1; // first access for a root, run direction otherwise
        };
        std::vector<Arrival> seen(nodes.size() - 1);
        for (int k = 0; k < int(starts.size()); ++k) {
            auto& a = starts[k];
            auto& node = seen[a.hub];
            if (node.cost > a.metres) {
                node = {a.metres, -1, k};
                queue.push({a.metres, a.hub});
            }
        }
        int bestGoal = -1;
        double best = infinity;
        while (!queue.empty()) {
            auto [cost, at] = queue.top();
            queue.pop();
            if (cost >= best)
                break;
            if (cancel && cancel->load(std::memory_order_relaxed))
                return {};
            if (cost > seen[at].cost)
                continue;
            for (int k = 0; k < int(goals.size()); ++k)
                if (at == goals[k].hub && cost + goals[k].metres < best) {
                    bestGoal = k;
                    best = cost + goals[k].metres;
                }
            for (uint32_t i = nodes[at].start; i < nodes[at + 1].start; ++i) {
                auto& link = edges[i];
                double d = cost + 10. * link.decametres;
                auto& next = seen[link.to];
                if (d >= next.cost || d >= best)
                    continue;
                // An incoming edge and a predecessor junction suffice.
                // The direction bit chooses forward or inverse turns.
                next = {d, at, int(link.direction)};
                queue.push({d, link.to});
            }
        }
        if (bestGoal < 0)
            return {};
        auto& last = goals[bestGoal];
        int at = last.hub;
        std::vector<uint32_t> runs;
        while (seen[at].parent >= 0) {
            runs.push_back(seen[at].incoming);
            at = seen[at].parent;
        }
        auto& first = starts[seen[at].incoming];
        Route result{first.start, last.start, std::move(first.cells)};
        for (auto i = runs.rbegin(); i != runs.rend(); ++i)
            append(*i, result.cells);
        result.cells.insert(result.cells.end(), last.cells.rbegin() + 1, last.cells.rend());
        return result;
    }
};
std::filesystem::path guideLocation;
const Guide& roadGuide() {
    // Optional on older installs. Short local drives still need no guide.
    static const Guide guide = [] {
        Guide data;
        if (std::ifstream input(guideLocation, std::ios::binary); input && data.read(input))
            return data;
        return Guide{};
    }();
    return guide;
}
} // namespace

void configure(const std::filesystem::path& directory) {
    guideLocation = std::filesystem::absolute(directory / "ways.bin");
}
std::vector<int> closeByRoad(V source, std::array<double, 5>& metres) {
    // Follow the contracted graph as far as the fifth named town. An
    // opposite shore can be close in the gazetteer but a very long drive.
    const auto& graph = roadGuide();
    if (graph.nodes.empty())
        return {};
    auto address = [](V p) {
        return Cell{int(floor(p.x / townPitch + .5)), int(floor((p.z - townOffset) / townPitch + .5))};
    };
    int origin = graph.find(address(source));
    if (origin < 0)
        return {};
    static const auto names = [&] {
        std::vector<uint16_t> marker(graph.nodes.size() - 1);
        const auto& sites = townSites();
        for (int i = 0; i < int(sites.size()); ++i) {
            int k = graph.find(address(sites[i].pos));
            if (k >= 0 && (!marker[k] || sites[marker[k] - 1].rank < sites[i].rank))
                marker[k] = uint16_t(i + 1);
        }
        return marker;
    }();
    std::vector<int> result;
    std::vector<uint32_t> distance(names.size(), UINT32_MAX);
    Queue queue;
    distance[origin] = 0;
    queue.emplace(0., origin);
    while (!queue.empty()) {
        auto [units, i] = queue.top();
        queue.pop();
        if (units != distance[i])
            continue;
        if (i != origin && names[i]) {
            metres[result.size()] = 10. * units;
            result.push_back(names[i] - 1);
            if (result.size() == metres.size())
                break;
        }
        for (auto k = graph.nodes[i].start; k < graph.nodes[i + 1].start; ++k) {
            auto link = graph.edges[k];
            double d = units + link.decametres;
            if (d >= distance[link.to])
                continue;
            distance[link.to] = uint32_t(d);
            queue.emplace(d, link.to);
        }
    }
    return result;
}
Route itinerary(const std::vector<Access>& from, const std::vector<Access>& to,
                const std::atomic_bool* cancel) {
    if (cancel && cancel->load(std::memory_order_relaxed))
        return {};
    return roadGuide().navigate(from, to, cancel);
}
} // namespace tide::drive
