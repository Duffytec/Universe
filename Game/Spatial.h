#pragma once
#include "Basis.h"

namespace tide {
// Swept proxies only enter the broad phase while their chunk is active. Cells
// are unbounded in world space. Full signed coordinates disambiguate collisions
// in the bucket hash. An overlapping pair belongs to exactly one shared cell.
struct Neighbours {
    struct Cell {
        int x, y, z;
    };
    struct Ref {
        Cell cell;
        int item, next;
    };
    struct Proxy {
        V lo, hi;
        int id;
        Cell first;
    };
    struct Pair {
        int a, b;
    };
    std::vector<Proxy> proxies;
    std::vector<Ref> refs;
    std::vector<int> buckets;
    std::vector<Pair> pairs;
    int candidates = 0;
    static Cell cell(V p) { return {int(floor(p.x * .25)), int(floor(p.y * .25)), int(floor(p.z * .25))}; }
    static unsigned hash(Cell c) {
        return (uint32_t(c.x) * 73856093u) ^ (uint32_t(c.y) * 19349663u) ^ (uint32_t(c.z) * 83492791u);
    }
    void clear() {
        proxies.clear();
        refs.clear();
        pairs.clear();
        candidates = 0;
    }
    void add(int id, V a, V b, V half) {
        V lo, hi;
        for (int i = 0; i < 3; ++i) {
            lo[i] = std::min(a[i], b[i]) - half[i];
            hi[i] = std::max(a[i], b[i]) + half[i];
        }
        proxies.push_back({lo, hi, id, cell(lo)});
    }
    void test(const Proxy& a, const Proxy& b) {
        ++candidates;
        if (a.lo.x <= b.hi.x && b.lo.x <= a.hi.x && a.lo.y <= b.hi.y && b.lo.y <= a.hi.y && a.lo.z <= b.hi.z &&
            b.lo.z <= a.hi.z)
            pairs.push_back({a.id, b.id});
    }
    void resolve() {
        if (proxies.size() < 8) {
            for (size_t i = 1; i < proxies.size(); ++i)
                for (size_t j = 0; j < i; ++j)
                    test(proxies[j], proxies[i]);
            return;
        }
        unsigned cap = 64;
        while (cap < proxies.size() * 8)
            cap *= 2;
        buckets.assign(cap, -1);
        for (int i = 0; i < int(proxies.size()); ++i) {
            const auto& a = proxies[i];
            auto end = cell(a.hi);
            for (int x = a.first.x; x <= end.x; ++x)
                for (int y = a.first.y; y <= end.y; ++y)
                    for (int z = a.first.z; z <= end.z; ++z) {
                        Cell key{x, y, z};
                        int& head = buckets[hash(key) & (cap - 1)];
                        for (int j = head; j >= 0; j = refs[j].next) {
                            auto r = refs[j];
                            if (r.cell.x != x || r.cell.y != y || r.cell.z != z)
                                continue;
                            const auto& b = proxies[r.item];
                            if (x == std::max(a.first.x, b.first.x) && y == std::max(a.first.y, b.first.y) &&
                                z == std::max(a.first.z, b.first.z))
                                test(b, a);
                        }
                        refs.push_back({key, i, head});
                        head = int(refs.size()) - 1;
                    }
        }
    }
};
struct Immersion {
    V v{};
    double depth = 0, wet = 0, air = 36, splash = 0;
};
struct WaterFrame {
    enum Source : unsigned char { Contact, Downwash, Nozzle, Bow };
    struct Wake {
        V p{};
        double width = 0, level = 0;
        V speed{};
        Source source = Contact;
        double surface = -1.e7;
        // Inverse horizontal radii in the object's own frame. Zero for jets.
        F footprint{};
    };
    std::array<Wake, 8> wakes{};
    int count = 0, moving = 0, sleeping = 0, submerged = 0, contacts = 0;
    void add(V eye, V p, double width, double level, V speed, Source source = Contact, double surface = -1.e7,
             F footprint = {}) {
        if (level < .01 || length(eye - p) > 85.)
            return;
        int i = count;
        for (; i > 0 && length(eye - p) < length(eye - wakes[i - 1].p); --i)
            if (i < 8)
                wakes[i] = wakes[i - 1];
        if (i < 8)
            wakes[i] = {p, width, level, speed, source, surface, footprint};
        count = std::min(count + 1, 8);
    }
};
} // namespace tide
