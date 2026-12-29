#pragma once
#include "Roads.h"
#include <functional>

namespace tide::drive {
struct Cell {
    int i, j;
    bool operator==(Cell b) const { return i == b.i && j == b.j; }
    bool operator<(Cell b) const { return j < b.j || (j == b.j && i < b.i); }
};
struct Access {
    Cell cell;
    V centre;
    double cost = 0.;
    explicit Access(const Town& t, double d = 0.) : cell{t.i, t.j}, centre(t.p), cost(d) {}
};
struct Route {
    int start = -1, finish = -1;
    std::vector<Cell> cells;
    bool limit = false;
};
struct Approach {
    int start, hub;
    double metres;
    std::vector<Cell> cells;
};
std::vector<Approach> join(const std::vector<Access>& from, const std::function<int(Cell)>& hub,
                           unsigned budget, unsigned choices, const std::atomic_bool* cancelled = nullptr);
double roadLength(const Town& a, const Town& b);
Route search(const std::vector<Access>& from, const std::vector<Access>& to, unsigned budget,
             const std::atomic_bool* cancelled = nullptr);
void configure(const std::filesystem::path& directory);
// Approximate town-to-town distances from the contracted road network.
std::vector<int> closeByRoad(V source, std::array<double, 5>& metres);
Route itinerary(const std::vector<Access>& from, const std::vector<Access>& to,
                const std::atomic_bool* cancelled = nullptr);
} // namespace tide::drive
