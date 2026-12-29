#include "Wayfinding.h"
#include "TownPairs.h"
#include <iostream>
#include <map>
#include <fstream>
#include <thread>

using namespace tide;
using namespace tide::drive;
namespace {
struct Vertex {
    std::map<Cell, double> edges;
    int id = -1;
    bool named = false;
};
struct Run {
    int a, b;
    double metres = 0.;
    std::vector<uint8_t> directions;
};
template <class T> void write(std::ofstream& out, T n) {
    out.write(reinterpret_cast<const char*>(&n), sizeof n);
}
int encode(const std::filesystem::path& path, const std::vector<Route>& routes) {
    std::map<Cell, Vertex> net;
    size_t total = 0, links = 0;
    for (auto& route : routes) {
        auto& cells = route.cells;
        if (cells.size() < 2)
            continue;
        net[cells.front()].named = net[cells.back()].named = true;
        for (size_t i = 1; i < cells.size(); ++i) {
            auto a = cells[i - 1], b = cells[i];
            ++total;
            if (net[a].edges.count(b))
                continue;
            double d = roadLength(district(a.i, a.j), district(b.i, b.j));
            if (!(d > 3. && d < 30000.))
                throw std::runtime_error("invalid leg");
            net[a].edges[b] = net[b].edges[a] = d;
            ++links;
        }
    }
    // A short town pair or a small centre outside the pair survey
    // may already touch the same road. Trace its real local access to
    // the first indexed town rather than guessing a line to a neighbour.
    for (int i = 0; i < int(townSites().size()); ++i) {
        auto p = townSites()[i].pos;
        auto t = district(survey::xcell(p), survey::zcell(p));
        if (!t.exists() || t.place != i)
            continue;
        auto at = net.find({t.i, t.j});
        if (at != net.end()) {
            at->second.named = true;
            continue;
        }
        auto connectors = join({Access(t)}, [&](Cell c) { return net.count(c) ? 0 : -1; }, 1600, 1);
        if (connectors.empty())
            continue;
        auto& cells = connectors.front().cells;
        net[cells.front()].named = true;
        for (size_t i = 1; i < cells.size(); ++i) {
            auto a = cells[i - 1], b = cells[i];
            ++total;
            double d = roadLength(district(a.i, a.j), district(b.i, b.j));
            net[a].edges[b] = net[b].edges[a] = d;
            ++links;
        }
    }
    int named = 0, hubs = 0;
    // Keep the towns and forks, collapse the intervening degree-two
    // chains. For a lone stretch, add occasional stops to aid access
    // from a car which is already travelling on that road.
    auto mark = [&](Cell p) {
        if (net.at(p).id < 0)
            net.at(p).id = hubs++;
    };
    for (auto& [p, node] : net) {
        if (node.named)
            ++named;
        if (node.named || node.edges.size() != 2)
            mark(p);
    }
    std::vector<Run> runs;
    size_t directions = 0;
    // Cut each run from one end, removing both directions together.
    // A branch point inserted behind the iterator goes onto the queue.
    std::vector<Cell> queue;
    for (auto& [p, node] : net)
        if (node.id >= 0)
            queue.push_back(p);
    for (size_t k = 0; k < queue.size(); ++k) {
        auto p = queue[k];
        auto& first = net.at(p);
        while (!first.edges.empty()) {
            Run run{first.id, -1, 0., {}};
            auto a = p;
            do {
                auto& edges = net.at(a).edges;
                auto [b, dist] = *edges.begin();
                run.metres += dist;
                run.directions.push_back(uint8_t(5 * (b.j - a.j + 2) + (b.i - a.i + 2)));
                edges.erase(edges.begin());
                net.at(b).edges.erase(a);
                a = b;
                if (net.at(a).id < 0 && run.directions.size() >= 20) {
                    mark(a);
                    queue.push_back(a);
                }
            } while (net.at(a).id < 0);
            run.b = net.at(a).id;
            directions += run.directions.size();
            runs.push_back(std::move(run));
        }
    }
    if (hubs > 65534 || directions != links)
        throw std::runtime_error("unexpected junction count");
    std::vector<uint16_t> remap(hubs);
    std::ofstream out(path, std::ios::binary);
    out.write("FTWAYS01", 8);
    write<uint32_t>(out, hubs);
    write<uint32_t>(out, uint32_t(runs.size()));
    uint16_t n = 0;
    for (auto& [p, node] : net) {
        if (node.id < 0)
            continue;
        remap[node.id] = n++;
        write<int16_t>(out, int16_t(p.i));
        write<int16_t>(out, int16_t(p.j));
    }
    for (auto& run : runs) {
        write<uint16_t>(out, remap[run.a]);
        write<uint16_t>(out, remap[run.b]);
        write<uint16_t>(out, uint16_t(std::round(run.metres / 10.)));
        write<uint8_t>(out, uint8_t(run.directions.size()));
        for (auto d : run.directions)
            write(out, d);
    }
    std::cout << named << " terminals " << net.size() << " road nodes " << total << " steps " << hubs
              << " indexed " << runs.size() << " runs " << links << " directions " << out.tellp() << " bytes\n";
    out.close();
    return !out;
}
} // namespace
int main(int argc, char** argv) {
    if (argc < 3)
        return 2;
    loadRelief(argv[1]);
    auto tasks = survey::pairs(false);
    const auto& data = townSites();
    std::vector<Route> paths(tasks.size());
    const int jobs = argc >= 4 ? std::clamp(std::atoi(argv[3]), 1, 24) : 3;
    std::atomic<size_t> next{0};
    std::atomic<int> count{0}, limited{0};
    std::vector<std::thread> workers;
    for (int i = 0; i < jobs; ++i)
        workers.emplace_back([&] {
            for (size_t k; (k = next.fetch_add(1)) < tasks.size();) {
                auto& pair = tasks[k];
                auto town = [&](int id) {
                    auto p = data[id].pos;
                    return district(survey::xcell(p), survey::zcell(p));
                };
                auto u = town(pair.from), v = town(pair.to);
                auto r = search({Access(u)}, {Access(v)}, 8192);
                if (!r.cells.empty())
                    ++count;
                if (r.limit)
                    ++limited;
                paths[k] = std::move(r);
                if (k % 1000 == 999)
                    std::cout << k + 1 << " / " << tasks.size() << " surveyed, " << count << " found "
                              << limited << " limits\n"
                              << std::flush;
            }
        });
    for (auto& t : workers)
        t.join();
    std::cout << count << " of " << tasks.size() << " routes " << limited << " limits\n" << std::flush;
    return encode(argv[2], paths);
}
