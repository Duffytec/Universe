#include "World.h"
#include "RoadRequest.h"
#include "Practice.h"
#include "Quarters.h"
#include "Wharf.h"
#include "Landscape.h"
#include <iostream>
#include <thread>
using namespace tide;
namespace {
int probes = 0, cues = 0, trips = 0;
double kilometres = 0.;
void check(bool good, const char* error) {
    if (!good) {
        std::cerr << error << "\n";
        std::exit(1);
    }
}
V town(const std::string& name) {
    const auto& found = matchPlace(name);
    check(!found.empty(), "unknown city");
    return groundPoint(townSites()[found.front()].location);
}
V dock(int port) {
    for (const auto& b : berths())
        if (b.port == port)
            return b.start;
    throw std::runtime_error("unknown terminal");
}
void trace(V start, V face, V end, bool dense, bool port = false) {
    auto way = planRoad(start, face, end, false);
    std::cout << "heading for " << way.destination << "\n" << std::flush;
    check(way.active() && !way.limit && !way.destination.empty(), "no connected road");
    check(flat(way.line.front(), start) < 9. && flat(way.line.back(), end) < (port ? .2 : 1780.), "endpoints");
    const double len = way.lengths.back();
    check(len >= flat(way.line.front(), way.line.back()) - .01 && len > 27000., "travel distance");
    check(std::is_sorted(way.turns.begin(), way.turns.end(),
                         [](const auto& a, const auto& b) { return a.offset < b.offset; }),
          "turn order");
    kilometres += len / 1000.;
    ++trips;
    for (double d = 0.; d < len; d += dense ? .93 : 6.127) {
        auto q = way.sample(d);
        if (!roadSample(q).paved() || districtObstacle(q, 1.07)) {
            std::cerr << d << " m at " << q.x << ", " << q.z << "\n";
            check(roadSample(q).paved(), "unpaved drive");
            check(!districtObstacle(q, 1.07), "blocked drive");
        }
        ++probes;
    }
    check(way.bounds.size() == (way.line.size() + 30) / 32, "spatial index");
    check(way.sections.size() == (way.bounds.size() + 31) / 32, "continental index");
    RoadPlan scan = way;
    scan.bounds.clear();
    Random rng{823951u};
    for (int k = 0; k < (dense ? 3000 : 320); ++k) {
        auto s = rng.next() * len;
        auto p = way.sample(s);
        auto f = unit(way.sample(s + 3.) - way.sample(s - 3.));
        if (k % 5)
            p += right(azimuth(f)) * rng.range(-320., 320.);
        if (k % 3 == 1)
            f = -f;
        if (k % 17 == 0)
            p = way.line[k % way.line.size()];
        auto a = way.cue(p, f), b = scan.cue(p, f);
        check(a.off == b.off && a.reverse == b.reverse && a.progress == b.progress && a.angle == b.angle &&
                  a.curveSpeed == b.curveSpeed && a.remaining == b.remaining && a.arrived == b.arrived &&
                  a.distance == b.distance,
              "indexed cue");
        ++cues;
    }
    for (double scale : {3., 8., 50., 220., 1000.}) {
        size_t j = 0;
        check(way.outline.size() > 1 && way.outline.front().point == 0, "map origin");
        for (auto& v : way.outline) {
            if (!v.point || v.error < scale)
                continue;
            auto a = way.line[j], d = way.line[v.point] - a;
            d.y = 0.;
            check(v.point > int(j), "map sequence");
            for (size_t k = j + 1; k < size_t(v.point); k++) {
                auto p = way.line[k];
                double u = std::clamp((p - a).Dot(d) / std::max(1.e-9, d.Dot(d)), 0., 1.);
                check(flat(p, a + d * u) <= scale + .00012, "map simplification error");
            }
            j = v.point;
        }
        check(j + 1 == way.line.size(), "map destination");
    }
}
void preview(const RoadPlan& route) {
    std::atomic_bool stopped{true};
    check(!RouteChart::survey(route, &stopped).ready(), "preview ignored cancellation");
    const auto chart = RouteChart::survey(route);
    check(chart.ready() && chart.shade.size() == RouteChart::width * RouteChart::height &&
              chart.bends.size() >= 2 && chart.profile.size() == 1 + RouteChart::intervals &&
              std::isfinite(chart.north),
          "chart data");
    auto a = chart.bends.front(), b = chart.bends.back();
    check(std::abs(b.z - a.z) < .0001 && b.x > a.x &&
              std::abs((b.x - a.x) * chart.step - flat(route.line.front(), route.line.back())) <
                  .00002 * chart.step,
          "chart endpoints");
    for (auto p : chart.bends)
        check(p.x >= 6.99 && p.z >= 6.49 && p.x <= RouteChart::width - 6.99 && p.z <= RouteChart::height - 6.49,
              "chart framing");
    for (int i = 0; i <= RouteChart::intervals; ++i) {
        auto p = route.sample(route.lengths.back() * i / RouteChart::intervals);
        check(std::abs(chart.profile[i] - std::max(0., naturalElevation(p.x, p.z))) < .001 &&
                  chart.profile[i] >= chart.low && chart.profile[i] <= chart.high,
              "projected relief");
    }
}
void replacement() {
    RoadRequest job;
    RoadPlan answer;
    V origin;
    bool map = false;
    auto a = town("Shanghai"), b = town("Nanjing"), c = town("Suzhou");
    std::atomic_bool cancelled{true};
    check(!planRoad(a, unit(b - a), b, false, &cancelled).active(), "cancelled job");
    job.submit(a, unit(b - a), b, false, false);
    job.cancel();
    check(!job.busy(), "stale result");
    job.submit(a, unit(b - a), b, false, false);
    job.submit(a, unit(c - a), c, false, true, true);
    RouteChart chart;
    auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    while (!job.poll(answer, origin, map, &chart)) {
        check(std::chrono::steady_clock::now() < limit, "replacement request stalled");
        std::this_thread::yield();
    }
    check(chart.ready(), "worker did not survey the selected route");
    preview(answer);
    check(!job.busy() && answer.active() && map && flat(origin, a) < .01 && flat(answer.line.back(), c) < 50.,
          "stale destination");
    preview(planRoad(town("Stans"), unit(town("Altdorf") - town("Stans")), town("Altdorf"), false));
}
} // namespace
int main(int argc, char** argv) {
    loadRelief(argc > 1 ? argv[1] : "Game/data");
    bool full = argc > 2 && std::string(argv[2]) == "--all";
    auto from = [&](Exercise e, const char* dest) {
        Game g;
        startExercise(g, e);
        trace(g.car.pos, forward(g.car.yaw), town(dest), full);
    };
    from(Exercise::Drive, "Nanjing");
    from(Exercise::Bends, "Suzhou");
    from(Exercise::PortRoad, "Hangzhou");
    from(Exercise::Crossroads, "Yokohama");
    from(Exercise::Esplanade, "Setubal");
    trace(dock(972), {1., 0., 0.}, dock(609), full, true);
    if (full) {
        trace(dock(1074), {1., 0., 0.}, dock(760), full, true);
        for (auto& pair : std::vector<std::pair<std::string, std::string>>{{"Nanjing", "Suzhou"},
                                                                           {"Seoul", "Incheon"},
                                                                           {"London", "Oxford"},
                                                                           {"Melbourne", "Geelong"},
                                                                           {"Stans", "Altdorf"},
                                                                           {"Santiago Ixcuintla", "Tepic"},
                                                                           {"Maiquetia", "Caracas"}})
            trace(town(pair.first), {1., 0., 0.}, town(pair.second), true);
    }
    trace(town("Bremerton"), {1., 0., 0.}, town("Seattle"), full);
    trace(town("Tonsberg"), {1., 0., 0.}, town("Moss"), full);
    from(Exercise::Bends, "Beijing");
    if (full) {
        from(Exercise::Esplanade, "Madrid");
        from(Exercise::Crossroads, "Osaka");
        from(Exercise::FirstLight, "Los Angeles");
        from(Exercise::Polders, "Berlin");
    }
    replacement();
    std::cout << trips << " trips " << kilometres << " km " << probes << " pavement samples " << cues
              << " indexed cues\n";
}
