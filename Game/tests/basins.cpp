#include "Roads.h"
#include "Coast.h"
#include <iostream>
#include <chrono>
using namespace tide;
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path("Game/data"));
    auto began = std::chrono::steady_clock::now();
    int mapped = 0, isolated = 0, centres = 0, expanded = 0, samples = 0, roads = 0;
    int gaps = 0, obstructions = 0, bumps = 0, lost = 0;
    double worst = 0., km = 0.;
    for (auto& site : townSites()) {
        if (site.rank < 11)
            continue;
        auto survey = coastalSurvey(site.pos.x, site.pos.z);
        if (survey.strength < .999 || !std::isfinite(survey.elevation))
            return 1;
        if (survey.mapped > .98)
            ++mapped;
        int i = int(floor(site.pos.x / townPitch + .5));
        int j = int(floor((site.pos.z - townOffset) / townPitch + .5));
        auto town = district(i, j);
        if (!town.exists() || flat(town.p, site.pos) > 1.)
            return 1;
        ++centres;
        if (town.nx > 6 || town.nz > 6)
            ++expanded;
        if (town.nx > Town::limit || town.nz > Town::limit ||
            std::hypot(town.halfX(), town.halfZ()) > maxTownRadius)
            return 1;
        // Street indices on either side of each irregular block boundary.
        for (int z = -town.nz; z < town.nz; ++z)
            for (int x = -town.nx; x < town.nx; ++x)
                if (town.occupied(x, z)) {
                    if (town.xBlock(town.xStreet(x) + .03) != x ||
                        town.xBlock(town.xStreet(x + 1) - .03) != x ||
                        town.zBlock(town.zStreet(z) + .03) != z || town.zBlock(town.zStreet(z + 1) - .03) != z)
                        return 1;
                    if ((x > 0 && !town.occupied(x - 1, z)) || (x < -1 && !town.occupied(x + 1, z)))
                        return 1;
                }
        // Test the actual elevation, road paint metadata and parked obstacle
        // queries against the independent route graph. No vehicle controller.
        auto scan = [&](V a, V b) {
            double len = flat(a, b);
            int div = std::max(1, int(ceil(len / 6.)));
            km += len * .001;
            double prev = 0.;
            for (int k = 0; k <= div; ++k) {
                V p = mix(a, b, double(k) / div);
                Pavement surface;
                double h = gradeLandscape(p.x, p.z, naturalElevation(p.x, p.z), &surface);
                bool hit = districtObstacle({p.x, h + .14, p.z}, 1.29);
                double grade = k > 0 && len > 1.e-6 ? std::abs(h - prev) * div / len : 0.;
                if (!surface.paved())
                    ++gaps;
                if (hit)
                    ++obstructions;
                if (std::abs(p.y - h) > 1.4)
                    ++lost;
                worst = std::max(worst, grade);
                if (grade > .084)
                    ++bumps;
                if ((!surface.paved() || hit || grade > .084 || std::abs(p.y - h) > 1.4) &&
                    bumps + gaps + obstructions + lost < 12)
                    std::cerr << site.name << " obstruction " << hit << " grade " << grade << " ground " << h
                              << " route " << p.y << "\n";
                ++samples;
                prev = h;
            }
        };
        scan(town.point(-town.halfX(), 0.), town.point(town.halfX(), 0.));
        scan(town.point(0., -town.halfZ()), town.point(0., town.halfZ()));
        int links = 0;
        auto map = roadNetwork(site.pos, 3100.);
        for (auto& path : map.routes) {
            if (map.towns[path.a].p != town.p && map.towns[path.b].p != town.p)
                continue;
            for (size_t k = 1; k < path.path.size(); ++k)
                scan(path.path[k - 1], path.path[k]);
            ++links;
        }
        if (!links) {
            std::cerr << "No link: " << site.name << " " << i << "," << j << "\n";
            ++isolated;
        }
        roads += links;
    }
    std::cout << centres << " centres " << expanded << " extended " << mapped << " shore masks " << isolated
              << " isolated\n"
              << roads << " connections " << km << " km " << samples << " probes " << worst << " peak grade, "
              << gaps << " gaps " << obstructions << " obstacles " << lost << " grade mismatch " << bumps
              << " bumps, " << std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count()
              << " s\n";
    return isolated || gaps || obstructions || lost || bumps || centres != 994 || mapped != 586 ||
           expanded < 520;
}
