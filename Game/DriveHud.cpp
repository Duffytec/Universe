#include "Palette.h"
#include "Dashboard.h"
#include "Quarters.h"
#include "Suburbs.h"
#include "Promenade.h"
#include "Wharf.h"
#include <cstdio>

namespace tide {
namespace {
using namespace palette;
template <class... A> std::string fmt(const char* s, A... a) {
    char buf[172];
    std::snprintf(buf, sizeof buf, s, a...);
    return buf;
}
constexpr double reach = 564.;
double horizontal2(V a) {
    return a.x * a.x + a.z * a.z;
}

// Query road geometry in projected metres, just as the steering solver
// does. A small snapshot lasts many seconds; no new terrain or map render.
Hud::LocalPlan collectLocal(V centre) {
    Hud::LocalPlan map;
    map.centre = centre;
    auto nearby = [&](V a, V b) {
        V p = a - centre, d = b - a;
        double f = saturate(-(p.x * d.x + p.z * d.z) / std::max(.001, horizontal2(d)));
        return horizontal2(p + d * f) < reach * reach;
    };
    auto add = [&](V a, V b, double w) {
        if (nearby(a, b))
            map.lines.push_back({a, b, w});
    };
    auto roof = [&](V pos, V run, double depth) {
        V p = pos - centre;
        if (horizontal2(p) < reach * reach && depth > 1.)
            map.roofs.push_back({float(p.x), float(p.z), float(run.x), float(run.z), float(depth)});
    };
    auto network = roadNetwork(centre, reach + 42.);
    auto main = mapLines(network, centre, reach + 42., .72);
    std::vector<Link> local;
    for (const auto& page : cityPages(centre, reach + 42.)) {
        page->frontages(local);
        for (const auto& block : page->blocks) {
            V origin = page->origin(block.cell);
            if (horizontal2(origin - centre) > (reach + 80.) * (reach + 80.))
                continue;
            for (const auto& lot : block.plots)
                if (lot.storeys)
                    roof(origin + V(lot.x, 0., lot.z), V(lot.width * .5, 0., 0.), lot.depth);
        }
    }
    for (const auto& a : local)
        add(a.a, a.b, a.width);
    for (auto& t : network.towns) {
        V local = t.local(centre);
        const double dx = std::abs(local.x) - t.halfX(), dz = std::abs(local.z) - t.halfZ();
        if (std::max(dx, dz) > reach + fringeWidth)
            continue;
        if (residential(t) && std::max(dx, dz) > -reach - 85.) {
            auto outer = suburbs(t);
            for (const auto& plot : outer->plots)
                roof(plot.lot.base, plot.u * (plot.lot.size.x * .5), plot.lot.size.z);
            for (const auto& street : outer->streets)
                for (size_t j = 1; j < street.path.size(); ++j)
                    add(street.path[j - 1], street.path[j], laneWidth);
        }
        if (dx > reach || dz > reach)
            continue;
        for (int row = -t.nz; row <= t.nz; ++row) {
            for (int col = -t.nx; col <= t.nx; ++col) {
                double x = t.xStreet(col), z = t.zStreet(row);
                if (std::abs(x - local.x) > reach + 160. || std::abs(z - local.z) > reach + 160.)
                    continue;
                if (row < t.nz && col < t.nx && t.occupied(col, row)) {
                    auto block = blockPlan(t, col, row);
                    for (int i = 0; i < block.count; ++i) {
                        auto& lot = block.lots[i];
                        if (lot.floors)
                            roof(lot.base, t.u * (lot.size.x * .5), lot.size.z);
                    }
                }
                if (col && row < t.nz && (t.occupied(col, row) || t.occupied(col - 1, row)))
                    add(t.point(x, z), t.point(x, t.zStreet(row + 1)), 3.58);
                if (row && col < t.nx && (t.occupied(col, row) || t.occupied(col, row - 1)))
                    add(t.point(x, z), t.point(t.xStreet(col + 1), z), 3.51);
            }
        }
        add(t.point(-t.halfX(), 0.), t.point(t.halfX(), 0.), 4.84);
        for (int j = -t.nz; j < t.nz; ++j)
            add(t.point(0., t.zStreet(j)), t.point(0., t.zStreet(j + 1)), t.mainWidth(j));
    }
    for (auto& e : main)
        add(e.a, e.b, e.width);
    for (const auto& b : berths())
        if (b.reciprocal > 0. && b.nearby(centre.x, centre.z, reach + 564.))
            add(b.start, b.end, 3.61);
    if (horizontal2(centre) < 1.e6) {
        for (int side : {-1, 1}) {
            auto pier = Esplanade::route(side);
            for (size_t i = 1; i < pier.size(); ++i)
                add(pier[i - 1], pier[i], Esplanade::half);
        }
    }
    return map;
}
} // namespace
using namespace palette;
// Project only short patches of road under the directions. Sampling depth
// under the bounding rectangles makes parked cars, kerbs, an overpass or
// the edge of a hill mask the marks without a second street render.
void Hud::projectRoad(const Game& g, const View& v, const RoadPlan& route, const RoadCue& cue) {
    if (v.spherical || !engine || !engine->primary.depth || cue.off > (route.trail ? 9. : 25.))
        return;
    constexpr int limit = 24;
    GLfloat data[limit * 12];
    int count = 0;
    auto add = [&](double s, bool destination) {
        auto gap = s - cue.progress;
        double fade = destination ? 1. : smooth((gap - 1.25) / 3.7) * smooth((88. - gap) / 38.);
        if (fade < .012)
            return;
        V dir;
        V p = RoadPilot::along(route, s, dir);
        if (flat(p, v.pos) < 1.8 || dir.Dot(dir) < .1)
            return;
        // Route stations are at fixed distances on the street. There is
        // no drift when the vehicle steers or the player looks sideways.
        p.y = route.trail ? earthFloor(p.x, p.z) : roadLevel(p);
        V d = p - v.pos;
        double z = d.Dot(v.z);
        if (z < .15)
            return;
        const double size = destination ? 1.18 : (route.trail ? .94 : 1.07);
        // Conservative screen bounds of a small box aligned to the world.
        V lo(2., 2., 0.), hi(-2., -2., 0.);
        const double extent = size * (destination ? 1. : 1.65);
        for (double a : {-extent, extent})
            for (double b : {-.35, .35})
                for (double c : {-extent, extent}) {
                    double x, y;
                    v.project(p + V(a, b, c), x, y);
                    lo.x = std::min(lo.x, x);
                    lo.y = std::min(lo.y, y);
                    hi.x = std::max(hi.x, x);
                    hi.y = std::max(hi.y, y);
                }
        if (hi.x < -1. || hi.y < -1. || lo.x > 1. || lo.y > 1.)
            return;
        double hard = cue.angle && g.velocity > cue.curveSpeed + 1.
                          ? smooth((18. - std::abs(gap - cue.distance)) / 14.)
                          : 0.;
        auto f = data + 12 * count++;
        f[0] = float(d.x);
        f[1] = float(d.y);
        f[2] = float(d.z);
        f[3] = float(fade);
        f[4] = float(dir.x);
        f[5] = float(dir.z);
        f[6] = float(destination ? -size : size);
        f[7] = float(hard);
        f[8] = float(std::max(-1., lo.x));
        f[9] = float(std::max(-1., lo.y));
        f[10] = float(std::min(1., hi.x));
        f[11] = float(std::min(1., hi.y));
    };
    constexpr double step = 4.8;
    const double end = route.lengths.back();
    double until = route.circuit ? cue.progress + std::min(end, 88.) : std::min(end - 2., cue.progress + 88.);
    for (double s = std::ceil(cue.progress / step) * step; s < until && count < limit - 1; s += step)
        add(s, false);
    if (!route.circuit && end - cue.progress < 90.)
        add(end, true);
    // One upright direction at the actual junction. Limit the angular
    // size in the cab, and let foreground traffic occlude the sign.
    if (!route.trail && !cue.reverse && std::abs(cue.angle) > .52 && cue.distance > 5. && cue.distance < 145. &&
        count < limit) {
        V tangent;
        auto p = RoadPilot::along(route, cue.progress + cue.distance, tangent);
        p.y = roadLevel(p) + 1.28;
        double x, y;
        if (v.project(p, x, y)) {
            double z = (p - v.pos).Dot(v.z);
            double r = std::clamp(1.26 / z, .021, .037);
            double w = r / v.sx, h = r / v.sy;
            double fade = smooth((cue.distance - 5.) / 8.) * smooth((145. - cue.distance) / 72.);
            auto f = data + 12 * count++;
            f[0] = float(x);
            f[1] = float(y);
            f[2] = float(z);
            f[3] = float(fade);
            f[4] = float(w);
            f[5] = float(h);
            f[6] = 0.f;
            f[7] = float(std::copysign(g.velocity > cue.curveSpeed + 1. ? 2. : 1., cue.angle));
            f[8] = float(x - w);
            f[9] = float(y - h);
            f[10] = float(x + w);
            f[11] = float(y + h);
        }
    }
    if (!count)
        return;
    roadGlass.use();
    roadGlass.frame("rays", v.x * v.sx, v.y * v.sy, v.z);
    glUniform4fv(roadGlass.get("marks[0]"), count * 3, data);
    sample(0, engine->primary.depth);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(engine->blank);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, count);
    glDisable(GL_BLEND);
}
// Reproject only pixels the driver can see. A forward view never invents
// a return behind the car. The full rotating instrument covers blind areas.
bool Hud::proximity(const Game& g, const View& v, const Display& ui) {
    if (!ui.driveLidar || g.airborneCamera() || g.sensing() || v.spherical || !engine ||
        !engine->primary.sampledDepth || !engine->primary.depth)
        return false;
    auto& r = *engine;
    const auto gear = g.runningGear();
    bool road = g.roadSeat();
    const bool tracked = road && g.roadSkin().plant();
    auto bounds = road ? g.roadSkin().size() : stock(g.luna.landed ? Sev : Prospector).span;
    double halfWidth = std::max(.34, bounds.x * .5), halfLength = bounds.z * .5;
    double hub = tracked ? 0. : gear.halfBase;
    double curvature = tracked
                           ? (std::abs(g.velocity) > .4 ? std::clamp(g.turnRate / g.velocity, -.21, .21) : 0.)
                           : std::tan(g.wheelAngle) / (2. * gear.halfBase);
    V f = forward(g.car.yaw, g.roadPitch);
    V x = right(g.car.yaw);
    x = x * cos(g.roadBank) + x.Cross(f) * sin(g.roadBank);
    const auto up = x.Cross(f);
    auto local = [&](V p) { return V{p.Dot(x), p.Dot(up), p.Dot(f)}; };
    renderToVertexTexture();
    auto& pr = proximityProgram;
    pr.use();
    pr.frame("lens", local(v.x), local(v.y), local(v.z));
    pr.set("origin", local(v.pos - g.car.pos));
    pr.set("slope", float(v.sx), float(v.sy));
    pr.set("lunarProjection", int(g.onRock()));
    pr.set("seaDrop", 0.f);
    pr.set("depthMap", 0);
    pr.set("image", 1);
    pr.set("tarmac", road && !g.alpine ? float(.124 + .158 * smooth((r.groundLight.y + .128) / .74)) : 0.f);
    glUniform4f(pr.get("hull"), float(halfWidth), float(std::max(1.3, bounds.y)), float(halfLength),
                float(hub));
    pr.set("bend", float(curvature), float(std::clamp(8. + .79 * g.velocity, 8., 28.)));
    int nx = r.stats.quality == 2 ? 288 : r.stats.quality ? 224 : 160, ny = nx / 2;
    pr.set("raster", float(nx), float(ny));
    pr.set("pitchPx", float(std::max(1.45, scale * (nx == 288 ? 1.53 : 1.84))));
    constexpr double centre = 120., edge = 91.;
    int side = int(std::round(scale * 2. * edge)), pad = int(std::round(scale * (centre - edge)));
    glViewport(pad, pad, side, side);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(r.blank);
    sample(1, r.primary.tex);
    sample(0, r.primary.depth);
    pr.set("layer", 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    pr.set("layer", 1);
    glEnable(GL_PROGRAM_POINT_SIZE);
    glDrawArrays(GL_POINTS, 0, nx * ny);
    glDisable(GL_PROGRAM_POINT_SIZE);
    glDisable(GL_BLEND);
    glViewport(0, 0, int(std::round(width * scale)), int(std::round(height * scale)));
    r.stats.calls += 2;
    if (ui.expanded())
        label("9    行车扫描", centre, height - 226., 14., white, .5);
    return true;
}
void Hud::roadInset(const Game& g, const RoadPlan& trip, const RoadCue& cue) {
    const auto& car = g.car;
    const V centre = car.pos;
    // Keep the last plan registered during an update. A pending snapshot
    // never blocks driving; teleports simply suppress out-of-range roads.
    if (insetTask.valid() &&
        (synchronous || insetTask.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready))
        inset = insetTask.get();
    if (!insetTask.valid() && horizontal2(centre - inset.centre) > 192. * 192.) {
        if (synchronous)
            inset = collectLocal(centre);
        else
            insetTask = std::async(std::launch::async, collectLocal, centre);
    }
    constexpr double r = 78., cx = 114., bias = 14.;
    const double cy = height - 114.;
    const double zoom = r / (140. + 136. * smooth((std::abs(g.velocity) - 4.) / 27.));
    const V ahead = forward(car.yaw), side = right(car.yaw);
    auto local = [&](V a) {
        V d = a - centre;
        return V{d.Dot(side) * zoom, bias - d.Dot(ahead) * zoom, 0.};
    };
    auto clipped = [&](V a, V b, double size, Color ink) {
        // Analytic chord clip in lens space. Avoid per-line draw calls
        // or an extra framebuffer and never clip the player's pointer.
        V dir = b - a;
        const double sq = dir.Dot(dir), edge = r - .5 * size;
        if (sq < .005)
            return;
        double t = -a.Dot(dir) / sq;
        V middle = a + dir * t;
        double span = edge * edge - middle.Dot(middle);
        if (span <= 0.)
            return;
        double range = std::sqrt(span / sq);
        double lo = std::max(0., t - range), hi = std::min(1., t + range);
        if (hi <= lo)
            return;
        auto u = a + dir * lo, v = a + dir * hi;
        line(cx + u.x, cy + u.y, cx + v.x, cy + v.y, size, ink);
    };
    haze(cx, cy, r * 2.3, r * 2.3, .68);
    dot(cx, cy, r + 2, fade(night, .82), 72);
    if (horizontal2(centre - inset.centre) < reach * reach) {
        // Use projected plot footprints from the same data as the full map.
        // No meshes, textures, or separate camera render for this inset.
        const auto offset = local(inset.centre);
        const V dx(side.x * zoom, -ahead.x * zoom, 0.), dz(side.z * zoom, -ahead.z * zoom, 0.);
        for (const auto& lot : inset.roofs) {
            V p = offset + dx * lot.x + dz * lot.z;
            if (p.Dot(p) > r * r)
                continue;
            V run = dx * lot.dx + dz * lot.dz;
            const double opacity = .65 * saturate((r * r - p.Dot(p)) / (r * 22.));
            clipped(p - run, p + run, std::max(.8, lot.depth * zoom - .55),
                    fade({.235f, .329f, .371f, 1.f}, opacity));
        }
        for (auto& e : inset.lines) {
            V p = local(e.a), q = local(e.b);
            if (std::min(p.x, q.x) > r || std::max(p.x, q.x) < -r || std::min(p.y, q.y) > r ||
                std::max(p.y, q.y) < -r)
                continue;
            double size = std::clamp(e.width * zoom * 1.57, 1.65, 12.5);
            clipped(p, q, size,
                    e.width > 4.6 ? Color{.62f, .734f, .803f, .89f} : Color{.36f, .459f, .519f, .90f});
            if (size > 6.7)
                clipped(p, q, 1.1, fade(night, .68));
        }
    }
    if (trip.active()) {
        const auto& path = trip.line;
        // A binary search on cumulative distances keeps even transcontinental
        // routes constant in cost. Draw a short tail behind the current fix.
        auto first = std::lower_bound(trip.lengths.begin(), trip.lengths.end(), cue.progress - 330.);
        size_t start = std::max(size_t(1), size_t(first - trip.lengths.begin()));
        for (int pass = 0; pass < 2; ++pass) {
            for (size_t j = start;
                 j < path.size() && j < start + 350 && trip.lengths[j - 1] < cue.progress + 530.; ++j) {
                Color color = trip.lengths[j] < cue.progress ? fade(ice, .63) : ice;
                clipped(local(path[j - 1]), local(path[j]), pass ? 3.9 : 6., pass ? color : fade(night, .89));
            }
        }
        V p = local(path.back());
        if (p.Dot(p) < (r - 7) * (r - 7)) {
            dot(p.x + cx, p.y + cy, 6., night);
            diamond(p.x + cx, p.y + cy, 4.7, amber);
        }
    }
    // Traffic comes from the neighbourhood simulation, including brake
    // lights. Distant districts have neither poses nor map markers.
    const int first = horizontal2(centre) > 330000. ? Traffic::count : 0;
    for (int i = first; i < g.traffic.total(); ++i) {
        if (!g.traffic.available(i))
            continue;
        auto a = g.traffic.pose(i);
        V p = local(a.pos);
        if (p.Dot(p) > (r - 6.) * (r - 6.))
            continue;
        auto q = forward(a.yaw);
        double dx = q.Dot(side) * 1.75, dy = -q.Dot(ahead) * 1.75;
        auto heat = g.traffic.braking(i) ? amber : white;
        line(cx + p.x - dx, cy + p.y - dy, cx + p.x + dx, cy + p.y + dy, 3.5, night);
        line(cx + p.x - dx, cy + p.y - dy, cx + p.x + dx, cy + p.y + dy, 1.7, heat);
    }
    circle(cx, cy, r + 2, fade(white, .46), 1., 76);
    arc(cx, cy, r + 4, -pi * .59, .18 * pi, 2.15, ice);
    auto north = gridNorth(centre) - car.yaw;
    double nx = cx + std::sin(north) * (r + 2), ny = cy - std::cos(north) * (r + 2);
    dot(nx, ny, 9., night);
    label("N", nx, ny, 12., white, .5);
    // Two triangles form a chevron with a notch in the tail.
    auto arrow = [&](double k, Color a, Color b) {
        float yy = float(cy + bias);
        auto pos = [&](float dx, float dy, Color c) {
            points.emplace_back(cx + k * dx, yy + k * dy, -1.f, 0.f, c);
        };
        for (float dir : {-1.f, 1.f}) {
            Color c = dir < 0 ? a : b;
            pos(0, -10, c);
            pos(dir * 7.5f, 7.f, c);
            pos(0, 3.2f, c);
        }
    };
    arrow(1.35, night, night);
    arrow(1., white, ice);
}

void Hud::speedDial(double speed, double maximum, double drive, char gear, bool brake) {
    const double x = width - 116., y = height - 109.;
    const double level = saturate(speed / maximum);
    const bool racer = gear != 0;
    constexpr double start = .76 * pi, span = 1.48 * pi;
    auto lit = brake ? amber : ice;
    haze(x, y, 202., 179., .97);
    haze(x, y, 146., 142., .57);
    arc(x, y, 77., start, span, 4., fade(night, .69));
    arc(x, y, 77., start, span, 1.7, fade(white, .54));
    if (level > .001)
        arc(x, y, 77., start, span * level, 4.5, lit);
    for (int j = 0; j <= 40; ++j) {
        double ang = start + span * j / 40.;
        double a = std::cos(ang), b = std::sin(ang);
        double r = j % 5 ? 70.5 : 65.5;
        line(x + a * r, y + b * r, x + a * 73.5, y + b * 73.5, j % 5 ? 1.05 : 1.68,
             fade(j * .025 <= level ? lit : white, j % 5 ? .45 : .88));
    }
    double theta = start + span * level;
    const double dx = cos(theta), dy = sin(theta);
    line(x + 63. * dx, y + 63. * dy, x + 83. * dx, y + 83. * dy, 2.6, lit);
    dot(x + dx * 77., y + dy * 77., 2.64, white, 12);
    bool decimal = !racer || (maximum <= 50. && speed < 10.);
    std::string read = fmt(decimal ? "%.1f" : "%.0f", std::max(0., speed));
    digits(read, x, y - 4., read.size() > 3 ? 34. : 43., white, .5, racer ? .117 : 0.);
    label("km/h", x, y + 30., 14.6, white, .5);
    if (racer) {
        char g[] = {gear, 0};
        double px = x - 84., py = y + 44.;
        dot(px, py, 17.2, fade(night, .93), 36);
        circle(px, py, 16., gear == 'R' ? amber : ice, 1.62);
        label(g, px, py - .6, 18.5, gear == 'R' ? amber : white, .5);
        // Signed motor output, never a fictitious combustion-engine RPM.
        double amount = std::clamp(drive / 9.64, -1., 1.);
        for (int i = -5; i < 5; ++i) {
            auto active = amount < 0. ? (i < 0 && i + 1 > amount * 5.) : (i >= 0 && i < amount * 5.);
            double s = x + 9. * i;
            line(s, y + 69., s + 2.5, y + 61., 5.6, active ? (amount < 0. ? amber : ice) : fade(white, .26));
        }
        tile(x - 2., y + 58., 1.3, 14., white);
    }
}

void Hud::groundVehicle(const Game& g, const View& v, const Display& ui) {
    const auto& d = g.motion;
    bool truck = g.luna.landed || g.work.pilot;
    const bool road = ui.roadMode(g) && !truck;
    RoadCue cue{};
    if (road && ui.road.active()) {
        cue = ui.road.cue(g.car.pos, forward(g.car.yaw));
        if (ui.expanded() && !g.airborneCamera() && !g.sensing() && !cue.arrived &&
            ui.driver.state != RoadPilot::Departing)
            projectRoad(g, v, ui.road, cue);
        roadCue(g, ui.road, cue);
    }
    bool scope = proximity(g, v, ui);
    if (road && !scope)
        roadInset(g, ui.road, cue);
    double speed = std::hypot(g.velocity, d.lateral) * 3.6;
    bool crawler = g.roadSeat() && g.roadSkin().plant();
    bool rest = speed < .8 && !ui.driver.moving() && (!crawler || std::abs(g.turnRate) < .023);
    const double fullScale = (truck || g.cycling()) ? std::max(60., 30. * std::ceil(speed / 30.))
                             : speed > 240.         ? std::max(320., 80. * std::ceil(speed / 80.))
                                                    : 240.;
    // The in-world cluster is readable in normal forward view.
    bool onDash =
        road && !v.exterior && std::abs(g.panSurface) < .413 && Dashboard::at(g).readable(v, height * scale);
    if (crawler) {
        // Two signed ribbon gauges. Neutral steering can have near-zero
        // road speed while both belts are moving in opposite directions.
        double cx = width - 116., cy = height - 106.;
        haze(cx, cy, 216., 199., .94);
        haze(cx, cy, 151., 130., .50);
        bool turn = std::abs(g.turnRate) > .009;
        auto colour = turn ? ice : white;
        double gauge = std::max(1.25, std::max(std::abs(d.tyres[0].surface), std::abs(d.tyres[1].surface)));
        for (int i = 0; i < 2; ++i) {
            double vx = cx + (i ? 1. : -1.) * 68., mps = d.tyres[i].surface;
            double active = std::clamp(mps / gauge, -1., 1.) * 5.;
            circle(vx, cy - 55., 7., fade(white, .43), 1.4, 16);
            circle(vx, cy + 55., 7., fade(white, .43), 1.4, 16);
            for (int j = -5; j < 5; ++j) {
                double f = saturate(j >= 0 ? active - j : j + 1. - active);
                tile(vx - 7.5, cy - 9.1 * j - 8., 15., 6.8,
                     fade(f > 0. ? (j >= 0 ? ice : amber) : white, .19 + .81 * f));
            }
            tile(vx - 11., cy - .5, 22., 1., fade(white, .86));
            label(i ? "R" : "L", vx, cy + 76., 12., white, .5);
        }
        digits(fmt(speed < 10. ? "%.1f" : "%.0f", speed), cx, cy - 3., speed < 100. ? 34. : 31., white, .5);
        label("km/h", cx, cy + 23., 13.5, white, .5);
        label(fmt("%+.0f°/s", turn ? g.turnRate * 180. / pi : 0.), cx, cy + 54., 15., colour, .5);
        double aim = std::clamp(g.turnRate, -1.34, 1.34);
        arc(cx, cy - 7., 36., 1.12 * pi, .76 * pi, 1.6, fade(white, .5));
        if (turn)
            arc(cx, cy - 7., 36., 1.5 * pi + std::min(0., aim * .82), std::abs(aim) * .82, 2.9, ice);
        dot(cx + sin(aim * .82) * 36., cy - 7. - cos(aim * .82) * 36., 2.75, colour, 13);
    } else if (!onDash || ui.expanded())
        speedDial(speed, fullScale, d.drive * (g.velocity < -.1 ? -1. : 1.),
                  g.velocity < -.1  ? 'R'
                  : g.velocity > .1 ? 'D'
                                    : 'P',
                  g.brakeLights());
    else if (double a = Dashboard::backup(g); a > .006) {
        const double cx = width - 91., cy = height - 71.;
        haze(cx, cy, 175., 113., a * .87);
        digits(fmt("%.0f", speed), cx, cy - 9., 34., fade(white, a), .5);
        label(g.velocity < -.1  ? "R    km/h"
              : g.velocity > .1 ? "D    km/h"
                                : "P    km/h",
              cx, cy + 19., 13.5, fade(g.velocity < -.1 ? amber : ice, a), .5);
    }
    if (g.roadSeat() && !g.cycling() && !crawler &&
        (engine->stats.driverLights > .015f || g.lamps == Game::Lamps::Marker)) {
        const bool high = engine->stats.mainBeam > .43f;
        const bool marker = g.lamps == Game::Lamps::Marker;
        const double x = width - 116., y = height - 151.;
        auto c = marker ? muted : high ? Color{.28f, .691f, 1.f, 1.f} : ice;
        if (onDash && !ui.expanded())
            haze(x, y, 48., 29., .74);
        // Horizontal rays indicate main beam. Dipped rays slope down.
        arc(x + 2., y, 6.25, -pi * .5, pi, 1.79, c);
        line(x + 2., y - 6.25, x + 2., y + 6.25, 1.77, c);
        for (int j = -1; j <= 1; ++j)
            line(x - 9., y + j * 4. + (high ? 0. : marker ? j : 3.), x - .67, y + j * 4., 1.61, c);
    }
    if (g.roadSeat() && d.signals.side() && !g.cycling()) {
        for (int sign : {-1, 1}) {
            if (d.signals.side() != 2 && d.signals.side() != sign)
                continue;
            double x = width - 116. + 35. * sign, y = height - 148.;
            auto c = fade(d.signals.side() == 2 ? amber : ice, d.signals.lit() ? 1. : .22);
            line(x - 5. * sign, y, x + 6. * sign, y, 2.45, c);
            line(x + 6. * sign, y, x + 1. * sign, y - 5., 2.45, c);
            line(x + 6. * sign, y, x + 1. * sign, y + 5., 2.45, c);
        }
    }
    auto wear = g.roadSeat() && g.panels[g.coach].peak();
    const double edge = width - 35.;
    if (ui.scout.current(g)) {
        const auto& nav = ui.scout;
        auto where = nav.offset > 2. ? fmt("距原目标 %.0f m", flat(g.car.pos, nav.requested))
                                     : fmt("距离 %.0f m", nav.distance);
        ribbon(Symbol::Bearing, nav.status(), where, edge, 54,
               nav.state == ScoutPilot::Obstacle || nav.offset > 2. ? amber : ice, true);
    } else if (road && ui.driver.pacing()) {
        auto& pilot = ui.driver;
        auto caption = pilot.state == RoadPilot::Following && !pilot.overriding && pilot.leadGap > 0.
                           ? fmt("设定 %d km/h     %.1f m", pilot.setKph, pilot.leadGap)
                           : fmt("设定    %d km/h", pilot.setKph);
        ribbon(Symbol::Bearing, pilot.status(), caption, edge, 54, pilot.overriding ? amber : ice, true);
    } else if (road && ui.driver.engaged()) {
        auto status = ui.driver.state;
        bool take = status == RoadPilot::Blocked;
        std::string sub = take ? "手动接管"
                          : ui.driver.moving() && std::abs(ui.driver.target) > .25
                              ? fmt("目标    %.0f km/h", std::abs(ui.driver.target) * 3.6)
                              : "";
        ribbon(take ? Symbol::Risk : Symbol::Wheel, ui.driver.status(), sub, edge, 54, take ? amber : ice,
               true);
    } else if (road && ui.driver.queued)
        ribbon(Symbol::Route, "正在选路", "J   取消", edge, 54, ice, true);
    else if (!road && g.charge < 17.)
        ribbon(Symbol::Bolt, "生命维持", fmt("%.0f%%", g.charge), edge, 54, alarm, true);
    const double top = height - 214.;
    if (d.handbrake) {
        haze(width - 116., top, 114., 51.);
        label(crawler ? "履带制动" : "后轮制动", width - 116., top, 15., amber, .5);
    } else if (d.intervention > .005 || !d.assist || wear) {
        std::string a = d.intervention > .005 ? "防滑介入" : !d.assist ? "辅助关闭" : "";
        if (wear)
            a += std::string(a.empty() ? "" : "    ") + (rest ? "退格  修复车身" : "车身受损");
        haze(width - 117., top, 186., 51.);
        label(a, width - 117., top, 14.5, amber, .5);
    }
    // Off-road steering and wheel slip matter more than an empty map.
    if ((!scope && (truck || !road)) || ui.expanded()) {
        double x = (road || scope) ? 265. : 75., y = height - 107.;
        haze(x + 52, y + 3, 219., 137., .9);
        double force = std::hypot(g.lateralG, g.longG);
        if (truck || !road) {
            label(truck ? (g.onMars()      ? "火星车"
                           : g.luna.landed ? "月球车"
                                           : "勘探车")
                        : g.coachName(),
                  x - 34., y - 55., 16., white);
        }
        tile(x - .75, y - 25., 1.5, 50., fade(white, .5));
        if (crawler) {
            for (double axle : {-19., 19.})
                tile(x - 16., y + axle - .6, 32., 1.2, fade(white, .49));
            for (int side = 0; side < 2; ++side) {
                const auto& fore = d.tyres[side];
                const auto& hind = d.tyres[side + 2];
                double cx = x + (side ? 16. : -16.);
                double slip = std::max(std::abs(fore.slip), std::abs(hind.slip));
                auto ink = fore.normal + hind.normal <= 1. ? muted
                           : slip > .18                    ? alarm
                           : slip > .085                   ? amber
                                                           : ice;
                tile(cx - 5., y - 30., 10., 60., night);
                // A full track revolution moves exactly 42 cleats.
                double progress = fore.spin * Crawler::links / (2. * pi);
                double offset = (progress - std::floor(progress)) * 5.;
                for (int j = 0; j < 12; ++j) {
                    double cy = y + 29. - j * 5. - offset;
                    tile(cx - 4., cy - 1.65, 8., 3.3, fade(ink, saturate((30. - std::abs(y - cy)) / 5.)));
                }
            }
        } else
            for (int i = 0; i < (truck ? 6 : 4); i++) {
                auto& t = d.tyres[i];
                double sign = (i & 1) ? 1. : -1., row = y + (i < 2 ? -22. : i < 4 ? 22. : 0.);
                if (sign < 0)
                    tile(x - 18., row - .6, 36, 1.2, fade(white, .49));
                double col = x + sign * 16.;
                double slip = saturate(std::abs(t.slip) * 4.6);
                double dx = std::sin(t.steer) * 8.2, dy = -std::cos(t.steer) * 8.2;
                line(col - dx, row - dy, col + dx, row + dy, 7.2, night);
                line(col - dx, row - dy, col + dx, row + dy, 5.2,
                     t.normal <= 1. ? muted
                     : slip > .83   ? alarm
                     : slip > .39   ? amber
                                    : ice);
            }
        if (truck || !road) {
            label(fmt("坡度   %+.1f°", d.pitch * 180. / pi), x + 40., y - 14., 15., white);
            label(fmt("侧倾   %+.1f°", d.roll * 180. / pi), x + 40., y + 12., 15., ice);
        } else {
            double px = x + 79., py = y - 6.;
            circle(px, py, 29., fade(white, .6));
            tile(px - 29., py, 58., 1., fade(white, .45));
            tile(px, py - 29., 1., 58., fade(white, .45));
            double scale = 28. / std::max(1., force);
            dot(px + g.lateralG * scale, py - g.longG * scale, 3.6, ice);
            label(fmt("%.2f g", force), px, py + 43., 14.5, white, .5);
        }
        if (!ui.expanded())
            label("C   下车", x - 34., y + 56., 14., white);
    }
    if (g.paired()) {
        const bool fly = g.flyingCamera();
        double x = width * .5, y = height - 71., h = g.drone.pos.y - g.car.pos.y,
               gap = length(g.drone.pos - g.car.pos);
        haze(x, y, 371., 63., .9);
        auto status = fly ? "手飞" : g.airborneCamera() ? "跟拍" : "起飞";
        label(status, x - 92., y, 15., fly ? amber : ice, 1.);
        label(fmt("高差 %+.0f m    距车 %.0f m", h, gap), x - 70., y, 14., gap > 218. ? amber : white);
        if (!g.freeDrive)
            battery(x + 186., y, g.droneCharge * .01, false);
        controls(fly ? "WASD  手飞    V  恢复跟拍    Y  收回" : "V  手飞    鼠标  环绕    Y  收回",
                 height - 36.);
    }
    if (ui.expanded()) {
        double py = height - 121., px = width - 238.;
        haze(px - 83., py, 274., 172.);
        label(road ? g.coachName() : v.exterior ? "外部视角" : "驾驶位", px, py - 39., 17., white, 1.);
        label(fmt("加速度    %+.1f m/s²", d.accel), px, py - 10., 14.5, white, 1.);
        label(fmt("加加速度    %+.1f m/s³", d.jerk), px, py + 16., 14.5, ice, 1.);
        if (crawler)
            label(fmt("左 %+.1f    右 %+.1f m/s", d.tyres[0].surface, d.tyres[1].surface), px, py + 42., 14.,
                  white, 1.);
        else
            label(fmt("转向 %+.0f°    侧偏 %.1f°", g.wheelAngle * 180. / pi, d.tireSlip * 180. / pi), px,
                  py + 42., 14., white, 1.);
    } else if (!road && rest && g.toastTime <= 0. && !ui.scout.current(g)) {
        controls("J   地形巡航     M   地图     右 Shift   低速挡", height - 40.);
    } else if (road && rest && g.toastTime <= 0. && !ui.driver.queued && !g.paired()) {
        controls(ui.driver.engaged() ? "J   手动驾驶     M   地图"
                 : crawler           ? "A / D   原地转向     2   车库     J   自动驾驶     C   下车"
                 : g.freeDrive && !g.alpine
                     ? "1  选车     2  车库     J  自动驾驶     Y  伴飞     M  地图     C  下车"
                 : g.traffic.fleet.aboard ? "J   自动驾驶       M   地图       F   换车       C   下车"
                                          : "J   自动驾驶       M   地图       [  ]   换车身",
                 height - 40.);
    }
}

} // namespace tide
