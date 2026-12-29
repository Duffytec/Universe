#include "Palette.h"
#include <cstdio>
namespace tide {
using namespace palette;

namespace {
template <class... T> std::string fmt(const char* format, T... values) {
    char buf[96];
    std::snprintf(buf, sizeof buf, format, values...);
    return buf;
}
std::string countdown(double sec) {
    if (!std::isfinite(sec) || sec > 359999.)
        return "  > 99 h";
    auto n = int(std::max(0., std::round(sec)));
    return n >= 3600 ? fmt("%02d:%02d:%02d", n / 3600, n / 60 % 60, n % 60) : fmt("%02d:%02d", n / 60, n % 60);
}
std::string heightLabel(double h) {
    if (!std::isfinite(h) || h > 1.e7)
        return "逃逸";
    return h < 0. ? "地表以下" : h < 9999. ? fmt("%.1f km", h) : fmt("%.0f km", h);
}
constexpr Color coast{.30f, .903f, 1.f, 1.f}, burn{1.f, .69f, .26f, 1.f}, goal{.73f, .87f, 1.f, .50f};
} // namespace
void Hud::drawLaunchPlot(const Game& g, const Display& ui) {
    auto& l = g.launch;
    auto& plot = ui.plot;
    CutoffArc current(l.p);
    const auto& orbital = current.orbit;
    const double earth = bodies[3].radiusKm;
    const auto R = orbital.radial, T = l.running ? orbital.along : l.along();
    // Always keep the launch vehicle in view. At high magnification rotate
    // about the rocket rather than the planet's centre.
    V ex = T * cos(plot.angle) + R * sin(plot.angle), across = R * cos(plot.angle) - T * sin(plot.angle);
    V ey = across * cos(plot.tilt) - ex.Cross(across) * sin(plot.tilt), front = ex.Cross(ey);
    double cy0 = (height - 164.) * .5;
    const double radius = std::min(width * .286, (height - 397.) * .487);
    const double px = radius * plot.zoom / earth;
    const double focus = smooth((plot.zoom - 1.) / 1.05);
    double cx = width * .5 - l.p.r.Dot(ex) * px * focus, cy = cy0 + l.p.r.Dot(ey) * px * focus;
    auto screen = [&](V p) { return V(cx + p.Dot(ex) * px, cy - p.Dot(ey) * px, p.Dot(front)); };
    auto hidden = [&](V p) { return p.z < 0. && hypot(p.x - cx, p.y - cy) < earth * px - .3; };
    // Reuse the orbit atlas' streamed textures and Earth orientation. Use
    // the actual subsolar direction instead of a fixed portrait lamp.
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(engine->blank);
    chart.use();
    engine->planets.earth(chart, g.earth);
    chart.set("layer", 10);
    chart.set("screen", float(width), float(height));
    chart.set("pane", float(width));
    chart.set("centre", float(cx), float(cy));
    chart.set("scale", float(earth * px));
    chart.set("time", float(std::fmod(g.proper, 8192.)));
    chart.set("diskPhase", float(fmod(g.earth / 65536., 1.)));
    chart.set("selected", 3);
    chart.set("site", 0);
    auto now = earthFrame(g.earth), frame = g.flightFrame();
    auto globe = [&](V a) { return now.geographic(frame.global(a)); };
    chart.frame("basis", globe(ex), globe(ey), globe(front));
    chart.set("noon", now.geographic(unit(-positionOf(3, g.earth))));
    for (int i = 0; i < 4; i++)
        sample(i, engine->tex[i]);
    sample(5, engine->tex[4]);
    sample(6, engine->tex[5]);
    sample(7, engine->elevation[0]);
    sample(8, engine->atlas);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    auto draw = [&](auto projected, int segments, Color color, double w, int dashed) {
        auto prev = projected(0.);
        double along = 0.;
        for (int i = 1; i <= segments; ++i) {
            V next = projected(i / double(segments));
            const double d = hypot(next.x - prev.x, next.y - prev.y);
            if (std::max(prev.x, next.x) > 0. && std::min(prev.x, next.x) < width &&
                std::max(prev.y, next.y) > 65. && std::min(prev.y, next.y) < height && d > .001) {
                bool dim = hidden((prev + next) * .5);
                auto c = fade(color, dim ? .38 : 1.);
                if ((!dashed && !dim) || fmod(along, dim ? 7. : 11.) < (dim ? 3. : 6.)) {
                    if (w > 1.5 && !dim)
                        glowLine(prev, next, w, c);
                    else
                        line(prev.x, prev.y, next.x, next.y, dim ? 1.05 : w, c);
                }
            }
            along += d;
            prev = next;
        }
    };
    const int steps = std::clamp(int(510. * sqrt(plot.zoom)), 350, 2048);
    auto ring = [&](double h, Color c) {
        draw([&](double f) { return screen((R * cos(2. * pi * f) + T * sin(2. * pi * f)) * (earth + h)); },
             steps, c, 1.2, 1);
    };
    ring(l.target, goal);
    if (plot.zoom > 1.3)
        ring(safeHeight(0), fade(alarm, .49));
    // Ascent continues through the plot. Reuse a bounded prediction for
    // 80 ms and refresh earlier on staging, warp, attitude or throttle changes.
    const int duration[] = {10, 30, 60};
    const int future = duration[plot.horizon];
    int mode = (l.guided    ? 1
                : l.program ? 2
                            : 0) +
               4 * l.axes.hold + 32 * l.axes.gas + 64 * l.axes.locked + 128 * l.rangeId;
    bool prediction = l.running && (l.guided || l.power() > .0001);
    auto& pending = burnPrediction;
    if (prediction && (pending.at < 0. || pending.at > ui.uiTime || ui.uiTime - pending.at > .08 ||
                       pending.mode != mode || pending.horizon != future || pending.level != l.level ||
                       std::abs(pending.age - l.age) > .54 || pending.age > l.age ||
                       std::abs(pending.throttle - l.throttle) > .04 || length(l.p.r - pending.initial) > 4.)) {
        Ascent preview = l;
        pending = {};
        pending.initial = l.p.r;
        pending.throttle = l.throttle;
        pending.level = l.level;
        pending.age = l.age;
        pending.at = ui.uiTime;
        pending.horizon = future;
        pending.mode = mode;
        for (int i = 0; i < 20 * future; i++) {
            auto result = preview.integrate({}, .05, g.flight.mass());
            if (result != Ascent::Flying || (!preview.guided && preview.fuel <= .0000001)) {
                pending.failed = result == Ascent::Abort;
                break;
            }
        }
        pending.p = preview.p;
        pending.elapsed = std::max(.0, preview.age - l.age);
    }
    if (!prediction)
        pending.at = -1.;
    if (!l.running && length(l.forecast.injection.r) > earth) {
        CutoffArc path(l.forecast.injection);
        draw([&](double f) { return screen(path.point(f)); }, steps, burn, 1.54, 1);
        V insertion = screen(l.forecast.injection.r);
        diamond(insertion.x, insertion.y, 5.5, burn);
    }
    if (prediction && !pending.failed) {
        CutoffArc plan(pending.p);
        draw([&](double f) { return screen(plan.point(f)); }, steps, burn, 1.54, 1);
        V futurePos = screen(pending.p.r);
        diamond(futurePos.x, futurePos.y, 5.5, burn);
    }
    if (current.seconds > .01)
        draw([&](double f) { return screen(current.point(f)); }, steps, coast, 2., 0);
    V ship = screen(l.p.r);
    V tangent = screen(l.p.r + (l.running ? unit(l.p.v) : T) * earth) - ship;
    tangent.z = 0.;
    tangent = unit(tangent);
    V normal(-tangent.y, tangent.x, 0.);
    auto tick = [&](V p, Color c, const char* label) {
        if (p.x < 320. || p.x > width - 317. || p.y < 104. || p.y > height - 258. ||
            flat({p.x, 0., p.y}, {ship.x, 0., ship.y}) < 29.)
            return;
        dot(p.x, p.y, 4.9, night);
        circle(p.x, p.y, 4.4, c, 1.8, 16);
        double side = p.x < width * .5 ? -1. : 1.;
        double top = p.y < cy0 ? -1. : 1.;
        if (p.y > height - 296. || p.y < 129.)
            top = 0.;
        line(p.x + side * 5, p.y, p.x + side * 16, p.y + top * 15, 1., fade(c, .78));
        double w = measure(label, 14.) + 15.;
        double lx = p.x + 18. * side, ly = p.y + top * 15;
        tile(lx - (side < 0. ? w : 0.), ly - 11., w, 22., glass);
        text(label, lx + side * 7.5, ly, 14., c, side < 0. ? 1. : 0.);
    };
    if (orbital.closed && orbital.toHigh < current.seconds && orbital.eccentricity > .00001)
        tick(screen(current.centre - current.u), coast, "Ap");
    if (orbital.closed && !current.collision && orbital.eccentricity > .00001)
        tick(screen(current.centre + current.u), coast, "Pe");
    if (current.collision && current.seconds > .5)
        tick(screen(current.point(1.)), alarm, "触地");
    dot(ship.x, ship.y, 13., fade(night, .91));
    circle(ship.x, ship.y, 11., white, 1.1);
    for (int s : {-1, 1}) {
        V side = ship - tangent * 6. + normal * (s * 5.4);
        glowLine(ship + tangent * 8., side, 2.4, white);
        glowLine(side, ship - tangent * 2., 2., white);
    }
    if (!l.running) {
        auto& f = l.forecast;
        double y = height * .5 - 81.;
        text("俯仰表预演", 32., y, 15., burn);
        auto label = f.closed ? countdown(f.elapsed) : std::string("未闭合");
        text(label, 276., y, 15., burn, 1.);
        text("滚轮   缩放     Home   归中", 32., y + 31., 14., muted);
        text("目标倾角", width - 276., y, 15., muted);
        text(fmt("%.2f°", tiltToPole(R.Cross(T), 0) * 180. / pi), width - 30., y, 16., white, 1.);
        if (f.closed) {
            text("预计高度", width - 276., y + 28., 15., muted);
            text(fmt("%.0f × %.0f km", f.low, f.high), width - 30., y + 28., 16., burn, 1.);
        }
        return;
    }
    double y = height * .5 - 143.;
    y = std::clamp(y, 194., height - 455.);
    shadeEdge(0., y - 17., 337., 164., fade(night, .93), fade(night, 0.));
    struct Legend {
        Color c;
        const char* name;
        std::string value;
    };
    std::array<Legend, 3> items{
        {{coast, "关机滑行",
          current.collision ? "触地  " + countdown(current.seconds)
          : orbital.closed  ? "Ap  " + countdown(orbital.toHigh)
                            : "逃逸"},
         {burn, "继续推力",
          prediction ? pending.failed ? "超限" : fmt("+%.1f s", pending.elapsed) : fmt("+%d s", future)},
         {goal, "目标圆轨", fmt("%.0f km", l.target)}}};
    for (int i = 0; i < 3; i++) {
        auto& a = items[i];
        double yy = y + i * 27.;
        Color c = i == 1 && !prediction ? muted : a.c;
        if (!i)
            glowLine({32., yy, 0.}, {55., yy, 0.}, 2., c);
        else
            for (int j = 0; j < 3; j++)
                line(32. + j * 9, yy, 37. + j * 9, yy, 1.8, c);
        text(a.name, 68., yy, 15., i == 1 ? c : white);
        text(a.value, 276., yy, 15., i == 2 ? white : c, 1.);
    }
    text("真空弹道    [  ]   推演时长", 32., y + 87., 14., muted);
    text("滚轮   缩放     Home   归中", 32., y + 113., 14., muted);
    double edge = width - 29., col = width - 278.;
    shadeEdge(col - 72., y - 17., 350., 164., fade(night, 0.), fade(night, .93));
    auto item = [&](int j, const char* name, std::string value, Color c) {
        text(name, col, y + 27 * j, 14., muted);
        text(value, edge, y + 27 * j, 16., c, 1.);
    };
    item(0, "轨道倾角", fmt("%.2f°", g.tiltToPrimary(orbital.normal) * 180. / pi), white);
    item(1, "偏心率", fmt("%.5f", orbital.eccentricity), white);
    if (prediction && !pending.failed) {
        auto plan = elements(pending.p, gravityKm(0));
        tile(col, y + 52., edge - col, 1., rule);
        item(3, "推演   Ap", plan.closed ? heightLabel(plan.high - earth) : "逃逸", burn);
        item(4, "推演   Pe", heightLabel(plan.low - earth), burn);
    } else if (l.running) {
        item(2, "远地点倒计时", orbital.closed ? countdown(orbital.toHigh) : "--", white);
        if (orbital.closed && !current.collision)
            item(3, "周期", countdown(orbital.period), coast);
    }
}
} // namespace tide
