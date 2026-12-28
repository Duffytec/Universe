#include "Suburbs.h"
#include "Roads.h"
#include "Landscape.h"
#include "World.h"
#include <iostream>
using namespace tide;
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path("Game/data"));
    std::array<int, int(Exterior::Count)> variants{};
    int centres = 0, loops = 0, plots = 0, segments = 0, seeds = 0, checked = 0;
    int broken = 0, obstructions = 0, gaps = 0, slopes = 0, buried = 0, overlap = 0, unsupported = 0;
    double worst = 0., rise = 0., along = 0.;
    for (auto& site : townSites()) {
        if (site.rank < 11)
            continue;
        auto t = district(int(floor(site.pos.x / townPitch + .5)),
                          int(floor((site.pos.z - townOffset) / townPitch + .5)));
        auto s = suburbs(t);
        if (!s->streets.empty())
            ++centres;
        loops += int(s->streets.size());
        plots += int(s->plots.size());
        segments += int(s->bends);
        for (auto& st : s->streets) {
            const auto& path = st.path;
            if (path.size() < 5 || flat(path.front(), path.back()) < 40.)
                return 1;
            for (auto p : {path.front(), path.back()}) {
                if (st.parent >= 0 && p == path.back()) {
                    if (s->streets.at(st.parent).path.at(st.end) != p)
                        ++broken;
                    continue;
                }
                V q = t.local(p);
                bool x = false, z = false;
                for (int i = -t.nx; i <= t.nx; ++i)
                    x = x || std::abs(q.x - t.xStreet(i)) < .01;
                for (int j = -t.nz; j <= t.nz; ++j)
                    z = z || std::abs(q.z - t.zStreet(j)) < .01;
                if (!x || !z || std::abs(q.y) > .01)
                    ++broken;
            }
            double prev = t.p.y;
            for (size_t k = 1; k < path.size(); ++k) {
                double len = flat(path[k - 1], path[k]);
                along += len;
                if (len < .01 || std::abs(path[k].y - path[k - 1].y) > .06401 * len)
                    return 1;
                int n = std::max(1, int(ceil(len / 5.)));
                for (int a = 1; a <= n; ++a) {
                    V p = mix(path[k - 1], path[k], double(a) / n);
                    Pavement lane;
                    double h = gradeLandscape(p.x, p.z, naturalElevation(p.x, p.z), &lane);
                    if (!lane.paved())
                        ++gaps;
                    if (districtObstacle(p + V(0., .229, 0.), 1.22))
                        ++obstructions;
                    if (std::abs(p.y - h) > .17)
                        ++buried;
                    worst = std::max(worst, std::abs(p.y - h));
                    double grade = std::abs(h - prev) * n / len;
                    rise = std::max(rise, grade);
                    if (grade > .084)
                        ++slopes;
                    ++checked;
                    prev = h;
                }
            }
        }
        for (const auto& plot : s->plots) {
            V p = plot.lot.base;
            ++variants[int(plot.lot.shell)];
            if (!districtObstacle(p + V(0., .32, 0.), .27) || roadSample(p.x, p.z).paved(4.))
                ++overlap;
            double top = districtSupport(p + V(0., plot.lot.size.y + .17, 0.));
            if (std::abs(top - p.y - roofHeight(plot.lot, 0., 0.)) > .01 ||
                std::abs(surfaceHeight(0, p.x, p.z) - p.y) > .35)
                ++unsupported;
        }
        if (!s->streets.empty() && (site.name == "Shanghai" || site.name == "Hong Kong" ||
                                    site.name == "Tokyo" || site.name == "Sydney")) {
            auto& path = s->streets.front().path;
            V p = path[path.size() / 2];
            auto plan = planRoad(p, unit(path[path.size() / 2 + 1] - p), t.p, false);
            if (plan.active() && flat(plan.line.front(), p) < .1 && flat(plan.line.back(), t.p) < .1) {
                bool smooth = true;
                for (double q = 0.; q < plan.lengths.back(); q += 5.3) {
                    V v = plan.sample(q);
                    if (!roadSample(v.x, v.z).paved() || districtObstacle(v + V(0., .3, 0.), 1.2))
                        smooth = false;
                }
                if (smooth)
                    ++seeds;
            }
        }
    }
    std::cout << "Shells ";
    for (int n : variants)
        std::cout << n << " ";
    std::cout << "\n";
    for (int k = int(Exterior::Cottage); k <= int(Exterior::Villa); ++k)
        if (variants[k] < 100)
            return 2;
    std::cout << centres << " centres " << loops << " streets " << plots << " lots " << segments << " segments "
              << along / 1000. << " km " << checked << " probes, " << seeds << " routes\n"
              << broken << " disconnected " << obstructions << " obstacles " << gaps << " gaps " << slopes
              << " slopes " << buried << " mismatch " << overlap << " collision faults " << unsupported
              << " unsupported; peak " << worst << " m " << rise << " grade\n";
    return centres < 920 || loops < 8100 || plots < 310000 || broken || obstructions || gaps || slopes ||
           buried || overlap || unsupported || seeds < 4;
}
