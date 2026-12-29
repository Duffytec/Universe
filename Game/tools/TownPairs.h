#pragma once
#include "Districts.h"

namespace tide::survey {
inline int xcell(V p) {
    return int(floor(p.x / townPitch + .5));
}
inline int zcell(V p) {
    return int(floor((p.z - townOffset) / townPitch + .5));
}
inline double norm(V d) {
    return d.x * d.x + d.z * d.z;
}
struct Pair {
    int from, to;
    double length;
};
inline std::vector<Pair> pairs(bool sample) {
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
} // namespace tide::survey
