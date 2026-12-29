#include "Wayfinding.h"
#include "tools/TownPairs.h"
#include <fstream>
#include <iostream>
#include <set>

using namespace tide;
using namespace tide::drive;

namespace {
void check(bool good, const char* label) {
    if (!good)
        throw std::runtime_error(label);
}
Town town(std::string name) {
    auto p = townSites().at(matchPlace(name).at(0)).pos;
    auto t = district(survey::xcell(p), survey::zcell(p));
    check(t.exists(), "missing anchor");
    return t;
}
double distance(const std::vector<Cell>& cells) {
    check(!cells.empty(), "no anchor path");
    double cost = 0.;
    Town previous = district(cells.front().i, cells.front().j);
    for (size_t k = 1; k < cells.size(); ++k) {
        auto next = district(cells[k].i, cells[k].j);
        double d = roadLength(previous, next);
        check(d >= flat(previous.p, next.p) - .001 && d < 30000., "route missing on the ground");
        cost += d;
        previous = next;
    }
    return cost;
}
// A bounded uniform-cost search makes an independent length reference
// for shorter trips. Neither the potential nor the guide is involved.
void reference(const Town& a, const Town& b) {
    Cell start{a.i, a.j}, goal{b.i, b.j};
    auto exact = search({Access(a)}, {Access(b)}, 2048);
    auto uniform = join({Access(a)}, [&](Cell k) { return k == goal ? 0 : -1; }, 4096, 1);
    check(uniform.size() == 1 && !exact.cells.empty(), "unreachable comparison");
    check(exact.cells.front() == start && exact.cells.back() == goal, "reversed exact path");
    check(std::abs(distance(exact.cells) - uniform.front().metres) < .001, "non-optimal path");
    auto reversed = search({Access(b)}, {Access(a)}, 2048);
    check(std::abs(distance(reversed.cells) - uniform.front().metres) < .001, "asymmetric distance");
    auto same = search({Access(a), Access(b, 12.)}, {Access(b, 4.), Access(a, 23.)}, 128);
    check(same.start == 1 && same.finish == 0 && same.cells.size() == 1 && same.cells.front() == goal,
          "terminal offsets");
    std::atomic_bool stop{true};
    check(search({Access(a)}, {Access(b)}, 2048, &stop).cells.empty(), "cancelled frontier");
    check(itinerary({Access(a)}, {Access(b)}, &stop).cells.empty(), "cancelled index");
    check(search({Access(a)}, {Access(b)}, 1).limit, "expansion guard");
}
void verifyIndex(const std::filesystem::path& file, bool full) {
    std::ifstream input(file, std::ios::binary);
    auto read = [&](auto& field) {
        check(bool(input.read(reinterpret_cast<char*>(&field), sizeof field)), "short road file");
    };
    char tag[8];
    uint32_t count, runs;
    read(tag);
    read(count);
    read(runs);
    check(std::string(tag, 8) == "FTWAYS01" && count >= 6000 && count <= 65534 && runs < 160000,
          "invalid dimensions");
    std::vector<Cell> hubs;
    for (uint32_t k = 0; k < count; ++k) {
        int16_t i, j;
        read(i);
        read(j);
        Cell node{i, j};
        check(hubs.empty() || hubs.back() < node, "duplicate hub");
        hubs.push_back(node);
    }
    size_t samples = 0, steps = 0;
    std::set<std::pair<Cell, Cell>> unique;
    std::vector<Cell> trace;
    for (uint32_t k = 0; k < runs; ++k) {
        uint16_t a, b, cost;
        uint8_t n;
        read(a);
        read(b);
        read(cost);
        read(n);
        check(a < count && b < count && cost && n && n <= 20, "invalid run");
        Cell c = hubs[a];
        trace = {c};
        for (int j = 0; j < n; ++j) {
            uint8_t dir;
            read(dir);
            check(dir < 25 && dir != 12, "invalid turn");
            c.i += dir % 5 - 2;
            c.j += dir / 5 - 2;
            if (full)
                check(unique.insert(std::minmax(c, trace.back())).second, "duplicate link");
            trace.push_back(c);
            ++steps;
        }
        check(c == hubs[b], "wrong end");
        if (full || k % 257 == 0) {
            check(std::abs(distance(trace) - 10. * cost) <= 5.00001, "guide distance");
            samples += n;
        }
    }
    check(input.peek() == EOF, "trailing road data");
    std::cout << count << " hubs, " << runs << " runs, " << steps << " legs, " << samples
              << " distances checked\n";
}
void guided(Town a, Town b) {
    auto one = itinerary({Access(a)}, {Access(b)});
    auto two = itinerary({Access(b)}, {Access(a)});
    check(!one.cells.empty() && !two.cells.empty() && one.cells.front() == Cell{a.i, a.j} &&
              one.cells.back() == Cell{b.i, b.j},
          "missing guide path");
    check(std::abs(distance(one.cells) - distance(two.cells)) < .003, "asymmetric guide distance");
    for (size_t k : {one.cells.size() / 3, one.cells.size() / 2}) {
        auto cell = one.cells[k];
        auto here = district(cell.i, cell.j);
        auto onward = itinerary({Access(here)}, {Access(b)});
        check(!onward.cells.empty() && onward.cells.front() == cell && onward.cells.back() == one.cells.back(),
              "join from intermediate junction");
        distance(onward.cells);
    }
}
} // namespace
int main(int argc, char** argv) {
    std::filesystem::path root = argc > 1 ? argv[1] : "Game/data";
    bool full = argc > 2 && std::string(argv[2]) == "--all";
    loadRelief(root);
    verifyIndex(root / "ways.bin", full);
    reference(town("Bremerton"), town("Seattle"));
    reference(town("Tonsberg"), town("Moss"));
    // Short valley approaches formerly stopped at the last gap. A new
    // junction should also prevent the coast road from circling a continent.
    reference(town("Schwyz"), town("Altdorf"));
    reference(town("Librazhd"), town("Elbasan"));
    auto coast = itinerary({Access(town("Santiago Ixcuintla"))}, {Access(town("Tepic"))});
    check(distance(coast.cells) < 90000., "missing coastal link");
    guided(town("Shanghai"), town("Beijing"));
    guided(town("Madrid"), town("Lisbon"));
    guided(town("New York"), town("Los Angeles"));
    check(itinerary({Access(town("London"))}, {Access(town("Dublin"))}).cells.empty(), "road across the sea");
}
