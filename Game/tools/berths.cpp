#include "Wharf.h"
#include "Quarters.h"
#include "Roads.h"
#include "Coast.h"
#include "Viaduct.h"
#include "Landscape.h"
#include <fstream>
#include <iostream>
#include <sstream>

using namespace tide;
namespace {
struct Source {
    uint16_t id;
    Geo pos;
    std::string name;
};
struct Choice {
    BerthRecord record;
    double cost;
};
auto survey(V p) {
    return coastalSurvey(p.x, p.z);
}
double slope(V p, V offset) {
    return survey(p + offset).water - survey(p - offset).water;
}

// Look first for a run of water parallel to a shore with some dry land
// behind it. Score as an entire ship length, not just a wet centre pixel.
bool waterfront(const Berth& b) {
    int onLand = 0;
    for (int i : {0, -3, 3, -2, 2, -1, 1}) {
        double u = i * 34.;
        auto q = survey(b.point(u, -7.));
        if (q.mapped < .78 || q.water < .628 || q.elevation > 14.)
            return false;
        auto land = survey(b.point(u, 98.));
        if (land.mapped < .73 || land.elevation > 14.)
            return false;
        if (land.water < .413)
            ++onLand;
        q = survey(b.point(u, -71.));
        if (q.water < .684 || q.elevation > 14.)
            return false;
    }
    return onLand >= 4;
}
bool accessible(const Berth& b) {
    // Check the generated world as well as the charts. Clearance includes
    // the tapered embankments and enough room under both moored vessels.
    int dry = 0;
    for (int i = -9; i <= 9; ++i) {
        for (int j : {-1, -3, -5, -8, 9}) {
            V p = b.point(12. * i, j * 10.);
            double h = earthBase(p.x, p.z);
            if (j < 0 && h > -2.27)
                return false;
            if (j > 0 && h > .1)
                ++dry;
            if (h > 10.2)
                return false;
        }
    }
    if (dry < 8)
        return false;
    for (int i = -16; i <= 16; ++i) {
        for (int j = -11; j <= 14; ++j) {
            V p = b.point(8. * i, 8. * j);
            if (developed(p.x, p.z, 8.6))
                return false;
            if (j >= 1 && earthBase(p.x, p.z) > 12.4)
                return false;
        }
    }
    return true;
}
std::vector<Choice> surveyPort(const Source& port, int city, const TownSite& town, bool refine) {
    const V marked = groundPoint(port.pos);
    std::vector<Choice> choices;
    // Restrict the search to the surveyed coast of a nearby city. When a
    // port pin is offshore the chart edge may be several kilometres inland.
    V centre = marked;
    double r = flat(centre, town.pos);
    if (r > 5900.)
        centre = mix(town.pos, marked, 5900. / r);
    const int cells = refine ? 162 : 81;
    double pitch = refine ? 39. : 78.;
    for (int j = -cells; j <= cells; ++j)
        for (int i = -cells; i <= cells; ++i) {
            V p = centre + V{pitch * i, 0., pitch * j};
            double dist = flat(marked, p);
            if (dist > 13800. || flat(p, town.pos) > 12900. || flat(p, {}) < 19400.)
                continue;
            auto q = survey(p);
            if (q.mapped < .78 || q.water < .05 || q.water > .95 || q.elevation > 15.)
                continue;
            V g{slope(p, {72., 0., 0.}), 0., slope(p, {0., 0., 72.})};
            double rise = length(g);
            if (rise < .374)
                continue;
            V mid = p + unit(g) * ((.5 - q.water) * 121. / rise);
            for (double turn : {0., -.127, .127, -.246, .246}) {
                double theta = azimuth(g) + turn;
                for (double reach : {41., 61., 82.}) {
                    V base = mid + forward(theta) * reach;
                    BerthRecord rec{int32_t(std::round(base.x)),
                                    int32_t(std::round(base.z)),
                                    uint16_t(std::lround(theta * (65536. / (2. * pi)))),
                                    port.id,
                                    uint16_t(city),
                                    0,
                                    0,
                                    0,
                                    0,
                                    0};
                    Berth b(rec);
                    if (!waterfront(b) || flightDistance(port.pos, geography(b.edge)) > 5900.)
                        continue;
                    auto urban = buildingDensity(city, b.point(0., 302.));
                    double density = std::min(1., 3.7 * urban.coverage) * urban.weight;
                    double cost = dist + flat(b.edge, town.pos) * .215 + std::abs(turn) * 410. +
                                  (reach - 41.) * 2.5 + .49 * std::abs(q.elevation) * std::abs(q.elevation) -
                                  density * 1450.;
                    choices.push_back({rec, cost});
                    break;
                }
            }
        }
    std::stable_sort(choices.begin(), choices.end(), [](auto& a, auto& b) { return a.cost < b.cost; });
    return choices;
}
// Find a short dry two-lane connection behind the apron. This runs after
// residential plots are settled. An access road cannot evict a building.
bool connect(BerthRecord& rec) {
    Berth quay(rec);
    double best = 590.;
    for (int gate : {0, -78, 78, -39, 39, -93, 93}) {
        V start = quay.point(gate, 72.);
        for (double steer : {0., -.29, .29, -.64, .64, -.95, .95}) {
            V ray = quay.v * std::cos(steer) + quay.u * std::sin(steer);
            for (double d = 33.; d < std::min(443., best); d += 5.) {
                V p = start + ray * d;
                auto s = roadSample(p.x, p.z);
                if (!s.paved(1.6))
                    continue;
                V q = p - V{s.dx, 0., s.dz};
                V to = quay.local(q);
                if (to.z < 116. || std::abs(to.x) > 463.)
                    break;
                double h = earthBase(q.x, q.z), span = flat(q, start);
                if (h < .05 || std::abs(h - quay.edge.y) > .066 * span ||
                    std::abs(h - earthFloor(q.x, q.z)) > .36)
                    break;
                double cost = span * (1. + .21 * std::abs(steer)) + .071 * std::abs(gate) +
                              3.2 * std::abs(h - quay.edge.y);
                if (cost >= best)
                    break;
                BerthRecord trial = rec;
                trial.gate = int16_t(gate);
                trial.dx = int16_t(std::lround(to.x * 4.));
                trial.dz = int16_t(std::lround(to.z * 4.));
                trial.height = int16_t(std::lround(h * 100.));
                Berth b(trial);
                V dir = unit(V{b.along.x, 0., b.along.z}), across{-dir.z, 0., dir.x};
                bool ok = true;
                for (double t = 0.; ok && t <= span; t += 2.65) {
                    V mid = mix(b.start, b.end, t / span);
                    for (double u : {0., -3.5, 3.5}) {
                        V x = mid + across * u;
                        double level = earthFloor(x.x, x.z);
                        double err = std::abs(level - mid.y);
                        if ((t > 32. && (level < -.27 || err > 3.05)) ||
                            (span - t < 18. && err > .36 + std::max(.0, span - t - 5.) * .071) ||
                            cityObstacle({x.x, level + .29, x.z}, 1.64) ||
                            (t > 25. && span - t > 14. && developed(x.x, x.z, 2.3))) {
                            ok = false;
                            break;
                        }
                    }
                }
                if (ok && nearbyBridges(b.end, 32.).empty()) {
                    // A painted lane may end on an island or below a bridge.
                    // Check the same local exits used by the car navigator.
                    if (s.width == 2.85f) {
                        auto exit = streetExit(b.end, .32, b.along);
                        if (!exit.required || !exit.connected())
                            break;
                        double distance = 0.;
                        for (size_t i = 1; i < exit.points.size(); ++i)
                            distance += flat(exit.points[i - 1], exit.points[i]);
                        cost += std::min(92., .018 * distance);
                        if (exit.points.size() > 1) {
                            auto dir = unit(exit.points[1] - exit.points[0]);
                            double cosine = dir.Dot(unit(b.along));
                            if (cosine < -.438 && flat(exit.points[0], exit.points[1]) > 3.5)
                                break;
                            cost += std::max(.0, .12 - cosine) * 54.;
                        }
                    } else {
                        // Prefer square T-junctions. Projecting the unit
                        // slip-road direction on the transverse offset
                        // works for both rotated districts and trunk roads.
                        double lateral = std::hypot(s.dx, s.dz);
                        if (lateral > 1.e-5) {
                            double cosine = std::abs((s.dx * ray.x + s.dz * ray.z) / lateral);
                            if (cosine < .913) {
                                auto route = planRoad(b.end, dir, {}, true);
                                if (!route.active() || flat(b.end, route.line.front()) > .4 ||
                                    unit(route.sample(8.) - b.end).Dot(dir) < -.388)
                                    break;
                                cost += 49.;
                            }
                            cost += (1. - cosine) * 118.;
                        }
                    }
                    if (cost < best) {
                        rec = trial;
                        best = cost;
                    }
                }
                break;
            }
        }
    }
    return rec.dz > 0;
}
std::vector<BerthRecord> fit(const std::vector<Source>& ports) {
    auto& sites = townSites();
    std::vector<BerthRecord> out;
    std::vector<int> cities(sites.size());
    int near = 0, wet = 0;
    auto trySite = [&](const Source& port, int city, bool refine) {
        auto& site = sites[city];
        auto options = surveyPort(port, city, site, refine);
        if (!options.empty() && !refine)
            ++wet;
        std::vector<V> tried;
        for (auto& choice : options) {
            if (tried.size() >= (refine ? 96u : 68u))
                break;
            Berth b(choice.record);
            if (std::any_of(out.begin(), out.end(),
                            [&](BerthRecord q) { return flat(b.edge, Berth(q).edge) < 485.; }))
                continue;
            if (std::any_of(tried.begin(), tried.end(),
                            [&](V v) { return flat(b.edge, v) < (refine ? 49. : 109.); }))
                continue;
            if (!accessible(b))
                continue;
            tried.push_back(b.edge);
            if (!connect(choice.record))
                continue;
            int away = int(flightDistance(port.pos, geography(b.edge)));
            std::cout << port.id << " " << port.name << " / " << site.name << " city " << city << " offset "
                      << away << " m to centre " << int(flat(b.edge, site.pos)) << " m road "
                      << int(length(Berth(choice.record).along)) << " m" << (refine ? " refined" : "") << "\n";
            out.push_back(choice.record);
            ++cities[city];
            return true;
        }
        return false;
    };
    std::vector<std::pair<int, int>> retry;
    for (const auto& port : ports) {
        double best = 23400.;
        int city = -1;
        for (int i = 0; i < int(sites.size()); ++i) {
            if (sites[i].field < 0)
                continue;
            double d = flightDistance(port.pos, sites[i].location);
            if (d < best) {
                best = d;
                city = i;
            }
        }
        if (city < 0 || cities[city] >= 3)
            continue;
        ++near;
        if (!trySite(port, city, false))
            retry.emplace_back(port.id, city);
    }
    // Refine unresolved shores only after the established terminals have
    // reserved their footprints. Recheck the identical access requirements.
    for (auto [id, city] : retry)
        if (cities[city] < 3)
            trySite(ports[id], city, true);
    std::sort(out.begin(), out.end(), [](auto a, auto b) { return a.port < b.port; });
    std::cout << ports.size() << " catalogue entries, " << near << " near mapped cities, " << wet
              << " on viable shores, "
              << std::count_if(cities.begin(), cities.end(), [](int i) { return i > 0; }) << " cities served\n";
    return out;
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 4)
        return 2;
    std::ifstream source(argv[2]);
    std::vector<Source> points;
    std::string line;
    while (std::getline(source, line)) {
        std::istringstream s(line);
        Source point{};
        if (!(s >> point.id >> point.pos.lon >> point.pos.lat) || point.id != points.size() ||
            points.size() >= 1081)
            return 3;
        s >> std::ws;
        std::getline(s, point.name);
        point.pos.lon *= pi / 180.;
        point.pos.lat *= pi / 180.;
        points.push_back(point);
    }
    if (points.size() != 1081)
        return 4;
    loadRelief(argv[1], GroundData::Streets);
    auto rows = fit(points);
    if (rows.empty())
        return 5;
    std::ofstream out(argv[3], std::ios::binary);
    uint32_t count = uint32_t(rows.size());
    out.write("FTDOCK02", 8);
    out.write(reinterpret_cast<char*>(&count), 4);
    out.write(reinterpret_cast<const char*>(rows.data()), std::streamsize(count * sizeof(BerthRecord)));
    out.close();
    std::cout << count << " berths, " << 12 + count * sizeof(BerthRecord) << " bytes\n";
    return out ? 0 : 1;
}
