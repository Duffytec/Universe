#include "ArtInput.h"
#include "Palette.h"
#include "RoofDock.h"
#include "RangeDeck.h"
#include <fstream>
#include <cstdio>
#include <stdexcept>

namespace tide {
namespace {
using Color = Hud::Color;
constexpr Color white = palette::white, faint = palette::muted, gold = palette::amber, aqua = palette::ice,
                ink = palette::glass, solid = palette::night, lineColor = palette::rule, dark = palette::glass;
Color fade(Color c, float a) {
    c.a *= a;
    return c;
}
template <class... Args> std::string fmt(const char* f, Args... args) {
    char s[256];
    std::snprintf(s, sizeof(s), f, args...);
    return s;
}
uint32_t codepoint(std::string_view& s) {
    uint32_t c = uint8_t(s.front());
    s.remove_prefix(1);
    if (c < 128)
        return c;
    int n = c < 224 ? 1 : c < 240 ? 2 : 3;
    c &= 127 >> (n + 1);
    while (n-- && !s.empty()) {
        c = c * 64 + (uint8_t(s.front()) & 63);
        s.remove_prefix(1);
    }
    return c;
}
} // namespace
void Hud::init(const fs::path& assets, Render& render) {
    engine = &render;
    ArtInput f(assets / "data" / "glyphs.bin");
    auto read = [&](auto& a) { f.read(reinterpret_cast<char*>(&a), sizeof(a)); };
    uint32_t w, h, n;
    read(w);
    read(h);
    read(n);
    if (!f || w != 1000 || h > 4096 || h == 0 || n > 2500)
        throw std::runtime_error("Invalid font atlas");
    du = 40.f / w;
    dv = 40.f / h;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t c;
        float advance;
        read(c);
        read(advance);
        glyph[c] = {float(i % 25) * du, float(i / 25) * dv, advance};
    }
    std::vector<char> pixels(w * h);
    f.read(pixels.data(), w * h);
    if (!f || f.peek() != EOF)
        throw std::runtime_error("Incorrect font atlas size");
    atlas = texture(GL_R8, GL_UNSIGNED_BYTE, GL_RED, w, h, pixels.data(), false, true);
    proximityProgram.init(assets / "shaders", "nearby.vert", "nearby.frag");
    roadGlass.init(assets / "shaders", "road_glass.vert", "road_glass.frag");
    program.init(assets / "shaders", "hud.vert", "hud.frag");
    program.use();
    program.set("atlas", 0);
    program.set("roadRelief", 1);
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    for (int i = 0; i < 3; i++) {
        glVertexAttribPointer(i, i == 2 ? 4 : 2,
                              i == 0   ? GL_FLOAT
                              : i == 1 ? GL_SHORT
                                       : GL_UNSIGNED_BYTE,
                              i ? GL_TRUE : GL_FALSE, sizeof(Point),
                              reinterpret_cast<void*>(i == 0   ? 0
                                                      : i == 1 ? 8
                                                               : 12));
        glEnableVertexAttribArray(i);
    }
    points.reserve(28000);
}
void Hud::linkChart() {
    chart.link();
    chart.use();
    chart.set("noiseMap", 0);
    chart.set("skyA", 1);
    chart.set("skyB", 2);
    setRayFrame(chart);
    chart.set("skyC", 5);
    chart.set("coast", 6);
    chart.set("elevation", 7);
    chart.set("regionalLand", 9);
    chart.set("earthDEM", 4);
    chart.set("lotMap", 15);
    chart.set("earthRaster", 8);
    chart.set("hole", blackHole);
    PlanetMaps::assign(chart);
}
Hud::~Hud() {
    glDeleteTextures(1, &routeTile);
    glDeleteTextures(1, &atlas);
    glDeleteTextures(1, &lotMap);
    glDeleteBuffers(1, &buffer);
    glDeleteVertexArrays(1, &vao);
}
void Hud::tile(double x, double y, double w, double h, Color c, float u, float v, float su, float sv) {
    Point a{float(x), float(y), u, v, c}, b{float(x + w), float(y), u + su, v, c},
        d{float(x), float(y + h), u, v + sv, c}, e{float(x + w), float(y + h), u + su, v + sv, c};
    points.insert(points.end(), {a, b, e, e, d, a});
}
void Hud::line(double x, double y, double x2, double y2, double size, Color c) {
    double l = std::sqrt((x - x2) * (x - x2) + (y - y2) * (y - y2));
    if (l < .001)
        return;
    double half = .5 * (size + 1. / scale);
    double u = (y - y2) * half / l, v = (x2 - x) * half / l;
    const float tag = -.99f + float(std::min(20., half * scale)) * .001f;
    Point a{float(x + u), float(y + v), tag, 1, c}, b{float(x - u), float(y - v), tag, -1, c};
    Point d{float(x2 + u), float(y2 + v), tag, 1, c}, e{float(x2 - u), float(y2 - v), tag, -1, c};
    points.insert(points.end(), {a, b, e, e, d, a});
}
void Hud::circle(double x, double y, double r, Color c, double stroke, int sides) {
    arc(x, y, r, 0., 2. * pi, stroke, c, sides);
}
void Hud::diamond(double x, double y, double r, Color c) {
    for (int j : {-1, 1})
        for (int k : {-1, 1})
            line(x + r * j, y, x, y + r * k, 2, c);
    tile(x - 1.7, y - 1.7, 3.4, 3.4, c);
}
double Hud::measure(std::string_view s, double size) {
    double w = 0;
    while (!s.empty()) {
        auto it = glyph.find(codepoint(s));
        w += it == glyph.end() ? 22 : it->second.advance;
    }
    return w * size / 32;
}
void Hud::text(std::string_view s, double x, double y, double size, Color c, double align) {
    if (align)
        x -= measure(s, size) * align;
    const double unit = size / 32.;
    y -= size * .5;
    while (!s.empty()) {
        auto it = glyph.find(codepoint(s));
        auto a = it == glyph.end() ? glyph.at('?') : it->second;
        tile(x - 3 * unit, y - 3 * unit, 40 * unit, 40 * unit, c, a.u, a.v, du, dv);
        x += a.advance * unit;
    }
}
void Hud::panel(double x, double y, double w, double h) {
    tile(x, y, w, h, ink);
    tile(x, y, w, 1, lineColor);
}
void Hud::key(const char* s, double x, double y) {
    double w = std::max(22., measure(s, 13) + 12);
    tile(x, y - 11, w, 22, white);
    text(s, x + w * .5, y - .6, 13, solid, .5);
}
void Hud::drawScope(const Game& g, const View& v, const Display& u, const Stats& stats) {
    // A finder overlay has no nav axes or engine controls. Its own readout
    // follows the direction of the photons rather than the ship nose.
    double x = width * .5, y = height * .5;
    if (v.spherical)
        edgeLights(110., 96.);
    auto c = g.sightLabel.empty() ? faint : aqua;
    auto eq = g.catalogueAxis(v.z);
    double ra = atan2(eq.z, eq.x) * 12. / pi;
    int sec = int(std::round((ra + 24.) * 3600.)) % 86400;
    double dec = asin(std::clamp(eq.y, -1., 1.)) * 180. / pi;
    const char* clipped = nullptr;
    if (!g.system) {
        auto eye = g.positionKm(), dir = unit(catalogueRay(eq));
        double nearest = 1.;
        for (int i = 0; i < systemSize(0); i++) {
            int id = systemMember(0, i);
            double t;
            if (hitSphere(eye, eye + dir * (au * 128.), positionOf(id, g.earth), bodies[id].radiusKm, t) &&
                t < nearest) {
                nearest = t;
                clipped = bodies[id].name;
            }
        }
    }
    for (double j : {-1., 1.}) {
        line(x + 12 * j, y, x + 30 * j, y, 1, fade(c, .69));
        line(x, y + 12 * j, x, y + 30 * j, 1, fade(c, .69));
        for (int k = 0; k < 5; k++) {
            double q = 24.;
            double yy = y + (k - 2) * 16.;
            double xx = j < 0 ? q : width - q;
            line(xx, yy, xx - j * (k == 2 ? 16 : 6), yy, 1, fade(c, k == 2 ? .9 : .42));
        }
    }
    if (!g.sightLabel.empty()) {
        circle(x, y, 19, fade(aqua, .4), .95, 56);
        text(g.sightLabel, x + 31, y - 37, 16, white);
        if (clipped)
            text(std::string(clipped) + "遮挡", x + 31, y - 16, 13, gold);
    }
    std::string sky =
        v.spherical ? "广角观测"
        : g.system  ? "舷窗"
                    : fmt("J2000    %02dh %02dm %02ds    %+.3f°", sec / 3600, sec / 60 % 60, sec % 60, dec);
    text(sky, 35, 39, 14, white);
    text(fmt("%.1fx      %.2f°", g.magnification, atan(v.sy) * (v.spherical ? 720. : 360.) / pi), width - 35,
         39, 16, aqua, 1.);
    double D = g.skyShift(v.z);
    text(fmt("%s    %.3f",
             D < .999    ? "红移"
             : D > 1.001 ? "蓝移"
                         : "频率比",
             D),
         35, height - 38, 15, D < .999 ? gold : white);
    if (g.system == 1 && g.deep()) {
        auto observer = EchoObserver(g.cruisePos);
        text(fmt("%.3f M    %.3f ×    %s", observer.radius, g.ratio(),
                 observer.radius < stableOrbit ? "不稳定区" : "地球钟速"),
             35., 69., 15., observer.radius < stableOrbit ? gold : aqua);
    }
    text(g.system == 1 && g.deep() ? "H 追踪黑洞     滚轮 变焦     X 返回"
         : g.system                ? "滚轮 变焦     X 返回驾驶"
                                   : "[   ]   观测目标       滚轮 变焦       X 返回驾驶",
         x, height - 38, 14, faint, .5);
    if (g.system == 1 && g.deep()) {
        EchoObserver frame(g.cruisePos);
        text(fmt("零角动量系    %.4f c", length(frame.stationary(g.cruiseVector)) / lightSpeed), width - 35,
             height - 65, 15, aqua, 1.);
        text(fmt("相对圆轨道    %.1f km/s", g.velocity), width - 35, height - 38, 15, white, 1.);
    } else
        text(fmt("%s     %.1f km/s",
                 g.autoNav  ? "领航"
                 : g.deep() ? "巡航"
                            : "近轨",
                 g.velocity),
             width - 35, height - 38, 15, white, 1.);
    if (u.perf)
        text(fmt("%.1f ms", stats.gpu), width - 35, 68, 13, faint, 1.);
}
void Hud::drawPlay(const Game& g, const View& v, const Display& ui, const Stats& stats) {
    if (g.sensing()) {
        drawField(g, v, ui, stats);
        return;
    }
    if (g.onRock() || g.lowFlight()) {
        lunarDeck(g, v, ui);
        return;
    }
    if (g.freeLook && !g.transit() && g.orbit() && !ui.guided) {
        drawScope(g, v, ui, stats);
        return;
    }
    double x = width * .5, y = height * .5;
    if (g.entering()) {
        drawEntry(g, ui);
        return;
    }
    if (g.powered()) {
        drawLaunch(g, ui);
        return;
    }
    bool space = g.orbit();
    bool onFoot = g.mode == Mode::Foot, drone = g.mode == Mode::Drone, car = g.mode == Mode::Car;
    if (ui.guided) {
        tile(24, 22, 247, 32, ink);
        text("演示中    F10 接管    F6 退出", 38, 38, 14, aqua);
        if (!g.transit()) {
            const char* phase = g.phase == Phase::Ground       ? "夜海   /   观测潮汐"
                                : g.phase == Phase::Descending ? "夜海   /   进入大气层"
                                : g.system                     ? "回声星域   /   近轨"
                                                               : "地球   /   接近虫洞";
            double b = height - 76;
            tile(x - 177, b, 354, 48, ink);
            text(phase, x - 154, b + 23, 15, white);
            if (g.phase == Phase::Ground)
                text(fmt("浪峰 %.1f s", g.ocean().until), x + 153, b + 23, 15, gold, 1.);
            else
                text(fmt("%.1f km/s", g.velocity), x + 153, b + 23, 15, aqua, 1.);
            return;
        }
    }
    if (g.transit()) {
        auto& p = g.passage;
        double k = p.phase();
        const char* hub[] = {"土星", "夜海", "比邻星 b"};
        double y0 = height - 105;
        edgeLights(96., 215.);
        if (!ui.guided && !ui.perf)
            clockPanel(g, ui);
        text(hub[g.system], x - 245, y0 + 21, 16, faint);
        text(hub[g.destination()], x + 245, y0 + 21, 16, aqua, 1.);
        text(fmt("%+.1f km/s", p.speed), x - 8, y0 + 21, 18, white, 1.);
        text(fmt("%.0f km", Passage::half - p.l), x + 19, y0 + 21, 16, gold);
        tile(x - 246, y0 + 45, 492, 2, lineColor);
        tile(x - 246, y0 + 45, 492 * k, 2, aqua);
        for (int j = 0; j <= 20; ++j) {
            int h = j % 5 == 0 ? 10 : 5;
            tile(x - 246 + j * 24.6, y0 + 46 - h * .5, 1, h, j <= k * 20 ? aqua : lineColor);
        }
        diamond(x - 246 + 492 * k, y0 + 46, 5, aqua);
        if (!ui.expanded())
            ribbon(Symbol::Ship, p.trim ? "稳定辅助" : "手动穿越", p.trim ? "F   接管" : "F   稳定",
                   width - 36., height - 66., aqua, true);
        else
            text(p.trim ? "F 手动接管" : "W/S 推进    A/D 横移    空格 / Ctrl 升降    Q/E 滚转    F 稳定", x,
                 y0 + 66, 13, faint, .5);
        double px = 104, py = height - 104;
        shadeEdge(0, py - 116, 280, 230, fade(solid, .5), fade(solid, .0));
        text(fmt("横偏   %.1f km", length(p.offset)), px, py - 59, 14, faint, .5);
        circle(px, py, 41, lineColor, 1., 64);
        circle(px, py, 18, lineColor);
        for (int j : {1, -1}) {
            line(px + 3 * j, py, px + 42 * j, py, 1., faint);
            line(px, py + 3 * j, px, py + 42 * j, 1., faint);
        }
        double mag = 41. / (p.scale() * .73);
        auto a = p.offset * mag;
        line(px + a.x, py - a.y, px + a.x + p.lateral.x * mag * 2., py - a.y - p.lateral.y * mag * 2., 1.5,
             gold);
        dot(px + a.x, py - a.y, 3., aqua);
        text(fmt("%+.1f km/s", length(p.lateral)), px, py + 60, 13, aqua, .5);
        if (ui.expanded() && ui.trial && !ui.guided)
            text("F6   退出试飞", 36, 39, 14, gold);
        if (ui.perf)
            text(fmt("%.0f FPS   GPU %.2f ms", stats.fps, stats.gpu), width - 32, 39, 15, aqua, 1.);
        return;
    }
    auto navRange = [](double dist) {
        if (dist > au * .045)
            return fmt("%.4f AU", dist / au);
        if (dist > 100000.)
            return fmt("%.2f 万 km", dist / 10000.);
        return fmt("%.0f km", dist);
    };
    const bool intoField = !g.site() && g.phase == Phase::Ground && flat(g.active().pos, initial) > 420.;
    bool track = !ui.drill.active() && !g.sailing() && (!car || g.system || ui.expanded()) &&
                 (!drone || !ui.trial || ui.expanded()) &&
                 (!ui.trial || g.system || !g.returned || ui.expanded());
    auto goal = track ? g.goal() : Goal{Target::None, {}, ""};
    auto near = car && std::abs(g.velocity) > .22 ? Goal{Target::None, {}, ""} : g.interact();
    drawDeck(g, v, ui, intoField);
    if (ui.scout.current(g) && ui.scout.moving()) {
        V dest = ui.scout.target;
        if (g.sailing())
            dest.y = g.waterAt(dest) + 1.6;
        double dx = 0., dy = 0.;
        if (!ui.scout.tracking() && v.project(dest, dx, dy) && std::abs(dx) < .84 && std::abs(dy) < .52 &&
            ui.scout.distance > 9.) {
            double u = x + x * dx, h = y - y * dy;
            diamond(u, h, 10., dark);
            diamond(u, h, 8.1, gold);
            diamond(u, h, 5.6, dark);
        }
        goal.type = Target::None;
    }
    if (g.sailing()) {
        watercraft(g, ui);
        if (g.system == 1)
            shorePanel(g, ui);
        legend(g, ui, height - 37.);
    }
    if (drone && g.quad.live) {
        const auto& d = g.quad;
        double a = std::atan2(v.x.y, v.y.y);
        bool showAttitude = !v.exterior && (!ui.scout.tracking() || d.fpv || ui.expanded());
        if (showAttitude) {
            double u, h;
            if (length(d.velocity) > 1.3 && v.project(v.pos + d.velocity, u, h) && std::abs(u) < .83 &&
                std::abs(h) < .58) {
                double dx = x * (1. + u), dy = y * (1. - h);
                circle(dx, dy, 6., ink, 3.);
                circle(dx, dy, 6., aqua, 1.4);
                for (int sign : {-1, 1})
                    line(dx + sign * 6., dy, dx + sign * 16., dy, 1.5, aqua);
                line(dx, dy - 6., dx, dy - 13., 1.5, aqua);
            }
        }
        V axis(cos(a), sin(a), 0.), normal(-sin(a), cos(a), 0.);
        double pitch = asin(std::clamp(v.z.y, -1., 1.));
        for (int i = -8; showAttitude && i <= 8; ++i) {
            double offset = pitch - i * pi / 18.;
            if (std::abs(offset) > .26)
                continue;
            V mid = V(x, y, 0.) + normal * (tan(offset) * y / v.sy);
            double half = i == 0 ? 119. : 79.;
            for (double sign : {-1., 1.}) {
                V A = mid + axis * (sign * 46.), B = mid + axis * (sign * half);
                auto c = i == 0 ? aqua : fade(white, .74);
                line(A.x, A.y + 1.3, B.x, B.y + 1.3, 2.5, ink);
                line(A.x, A.y, B.x, B.y, 1.25, c);
                line(B.x, B.y, B.x + normal.x * 5., B.y + normal.y * 5., 1.2, c);
                V tag = B + axis * sign * 20.;
                tile(tag.x - 14, tag.y - 8, 28, 16, fade(ink, .56));
                text(fmt("%d", i * 10), tag.x, tag.y, 12, c, .5);
            }
        }
        V charge;
        int bay = g.site() ? -1 : roofCharger(g.drone.pos, charge);
        if (!ui.scout.tracking() && bay < 0 && stats.visibleDock.y > 0. && !g.site()) {
            double u, h;
            if (v.project(stats.visibleDock, u, h)) {
                double x0 = x * (1. + u), y0 = y * (1. - h) - 15.;
                double range = length(stats.visibleDock - g.drone.pos);
                auto c = fade(ink, .76);
                circle(x0, y0, 9., c, 11.);
                circle(x0, y0, 10.2, aqua, 1.36);
                line(x0 + 1.6, y0 - 5.5, x0 - 3.2, y0 + .54, 1.87, white);
                line(x0 - 3.2, y0 + .54, x0 + 3.1, y0 - .54, 1.87, white);
                line(x0 + 3.1, y0 - .54, x0 - 1.3, y0 + 5.6, 1.87, white);
                line(x0, y0 + 10.3, x0, y0 + 15., 1.42, aqua);
                tile(x0 + 14., y0 - 9., 51., 18., c);
                text(fmt("%.0f m", range), x0 + 39., y0, 12.2, aqua, .5);
            }
        }
        if (bay >= 0) {
            double dx = width - 109., dy = height * .5;
            V e = charge - g.drone.pos;
            double lateral = flat(g.drone.pos, charge);
            auto color = (lateral <= .862 && std::abs(d.velocity.y) < 1.3) ? aqua : gold;
            V f = forward(g.drone.yaw), side = right(g.drone.yaw);
            double scale = 32. / std::max(1.63, lateral);
            circle(dx, dy, 45., fade(ink, .7), 9.);
            circle(dx, dy, 45., fade(white, .6), 1.);
            circle(dx, dy, scale * .862, color, 1.3);
            double sx = dx - e.Dot(side) * scale, sy = dy + e.Dot(f) * scale;
            line(sx - 5., sy + 2., sx, sy - 5., 2., white);
            line(sx, sy - 5., sx + 5., sy + 2., 2., white);
            text(fmt("充电位    %02d", RoofDock::number(bay)), dx, dy - 62., 14., white, .5);
            text(g.chargingQuad() ? (g.droneCharge < 99.9 ? "补电中" : "已充满")
                                  : fmt("偏移   %.2f m", lateral),
                 dx, dy + 64., 14., color, .5);
        }
    }
    if (g.deep()) {
        V delta = g.cruiseGoal() - g.cruisePos;
        auto aim = g.system == 1 && g.focus == 9 ? g.shadowCone().axis
                                                 : sourceRay(unit(delta), g.course() * (-g.beta()));
        double u, h;
        bool visible = v.project(v.pos + aim * 100., u, h);
        if (visible && std::abs(u) < .86 && std::abs(h) < .6) {
            double xx = x + x * u, yy = y - y * h;
            for (int j : {-1, 1})
                for (int k : {-1, 1}) {
                    line(xx + 20. * j, yy + 20. * k, xx + 12. * j, yy + 20. * k, 1.3, gold);
                    line(xx + 20. * j, yy + 20. * k, xx + 20. * j, yy + 12. * k, 1.3, gold);
                }
        } else {
            if (std::abs(u) + std::abs(h) < 1.e-7)
                u = 1.;
            double angle = atan2(-h, u), dx = cos(angle), dy = sin(angle);
            double t = 1. / std::max(std::abs(dx) / (x - 42.), std::abs(dy) / (y - 156.));
            for (double a : {-.71, .71})
                line(x + dx * t, y + dy * t, x + dx * t - 16 * cos(angle + a), y + dy * t - 16 * sin(angle + a),
                     2.1, gold);
        }
        drawDrive(g, v, navRange(length(delta)), ui.expanded());
    }
    V separation;
    bool canFollow = g.phase == Phase::Space && g.drop.orbital && g.surveyPosition(separation);
    const bool surveyStrip =
        canFollow || ((g.system || g.flight.lunar || g.flight.martian) &&
                      (g.phase == Phase::Ground || g.phase == Phase::Space) && !g.mapped() && !g.sailing() &&
                      (ui.expanded() || (g.surveyClock(g.surveyBody())) >= 0.));
    if (surveyStrip) {
        double age = g.surveyClock(g.surveyBody());
        double bar = height - (space ? 195. : car ? 266. : 189.) - (g.system == 1 && !space ? 82. : 0.);
        shadeEdge(width - 415, bar, 415, 34, fade(solid, 0.), fade(solid, .86));
        std::string msg = age < 0. ? "H    发射测绘卫星   /   暂无地形图"
                          : g.drop.primary && g.drop.age < 0.
                              ? "舱门开启中    /    卫星待分离"
                              : fmt("M    查看测绘轨迹     剩余 %.1f s", scanTime - age);
        if (canFollow)
            msg = fmt("%s    %.1f m     H %s    M 星图",
                      g.flight.martian ? "火星测绘"
                      : g.flight.lunar ? "月面测绘"
                                       : "测绘卫星",
                      length(separation), g.dropView ? "返回飞船" : "跟拍");
        text(msg, width - 35, bar + 17, 14, aqua, 1.);
    }
    // Anchor objectives in world space. At long range leave the object itself unobscured.
    if (goal.type != Target::None && (near.type != goal.type || near.id != goal.id)) {
        V p = goal.pos;
        if (!space)
            p.y += goal.type == Target::Ship      ? 3.5
                   : goal.type == Target::Station ? 3.5
                   : goal.type == Target::Beacon  ? 4.7
                                                  : 1.35;
        double dx, dy;
        bool visible = v.project(p, dx, dy);
        double distance = length(goal.pos - g.active().pos);
        double xx = x + x * dx, yy = y - y * dy;
        bool onScreen = visible && yy >= 174 && yy <= height - 154 && xx >= 98 && xx <= width - 98;
        if (!onScreen) {
            if ((p - v.pos).Dot(v.z) < 0 && std::abs(dx) < .1)
                dx = 1;
            double q = std::max(std::abs(dx) * x / (x - 103), std::abs(dy) * y / (y - 174));
            xx = x + x * dx / std::max(1.e-8, q);
            yy = y - y * dy / std::max(1.e-8, q);
        }
        // Never draw a destination over the tide trace or the mapper. For
        // off-screen goals intersect the same bearing with the clear area.
        double shelf = !space && g.system == 1 ? height - (g.mapped() ? 245. : 284.)
                                               : height - (surveyStrip ? (space ? 225. : 184.) : 151.);
        if (xx > width - 423 && yy > shelf) {
            double fraction = std::clamp((shelf - y) / (yy - y), 0., 1.);
            if (!onScreen)
                xx = x + (xx - x) * fraction;
            else
                line(xx, shelf, xx, shelf + 13., 1.3, gold);
            yy = shelf;
        }
        double tx = xx, label = yy - 31;
        if (space) {
            distance =
                g.flight.martian ? std::max(0., distance * g.orbitScale() - bodies[4].radiusKm)
                : (g.flight.lunar || g.toMoon() || g.toEarth())
                    ? std::max(0.,
                               distance * orbitalScale(0) -
                                   bodies[g.toEarth() || (g.flight.lunar && g.toGate) ? 3 : moonId].radiusKm)
                    : std::max(0., distance - (g.toGate ? throat : landingRange)) * orbitalScale(g.system);
            if (onScreen) {
                // Offset the label only. The flight director stays on the actual
                // line of approach and the central reticle remains unobstructed.
                double dir = xx + 255. < width ? 1. : -1.;
                tx += dir * 164.;
                for (int i : {-1, 1})
                    for (int j : {-1, 1}) {
                        line(xx + i * 20, yy + j * 14, xx + i * 20, yy + j * 20, 1.5, gold);
                        line(xx + i * 14, yy + j * 20, xx + i * 20, yy + j * 20, 1.5, gold);
                    }
                line(xx + dir * 23, yy - 23, xx + dir * 31, yy - 31, 1.1, fade(gold, .7f));
                line(xx + dir * 31, yy - 31, tx - dir * 52, yy - 31, 1.1, fade(gold, .7f));
            } else {
                double a = atan2(yy - y, xx - x);
                for (double d : {-.65, .65})
                    line(xx, yy, xx - 13 * cos(a + d), yy - 13 * sin(a + d), 2.5, gold);
            }
        } else {
            diamond(xx, yy, 10, solid);
            diamond(xx, yy, 8, gold);
        }
        std::string tag = space               ? std::string(goal.name) + "    " + navRange(distance)
                          : distance >= 1000. ? fmt("%s    %.1f km", goal.name, distance * .001)
                                              : fmt("%s   %.0f m", goal.name, distance);
        double w = measure(tag, 14) + 17;
        tx = std::clamp(tx, 24. + w * .5, width - 24. - w * .5);
        tile(tx - w / 2, label - 13, w, 26, fade(solid, .73));
        for (int s : {1, -1})
            shadeEdge(tx + s * w / 2, label - 13, s * 18., 26, fade(solid, .73), fade(solid, 0.));
        text(tag, tx, label, 14, gold, .5);
    }
    if (auto pick = stats.vehicle;
        pick && g.canTransfer() && !ui.driver.engaged() &&
        (!ui.scout.current(g) ||
         (ui.scout.tracking() && ui.scout.subject.unit.skin.key == pick.unit.skin.key))) {
        double u, h;
        const auto& a = pick.unit;
        if (v.project(a.centre(), u, h) && std::abs(u) < .83 && std::abs(h) < .67) {
            double cx = x * (1. + u), cy = y * (1. - h);
            double b = std::clamp(y / (v.sy * std::max(1., pick.distance)) * .82, 10., 48.);
            double bh = b;
            if (drone) {
                // Only the selected body needs screen bounds. Eight oriented
                // corners keep the corners and the label off the camera subject.
                V box = a.skin.size() * .5;
                V nose = unit(a.up.Cross(right(a.yaw))), side = nose.Cross(a.up);
                auto centre = a.pos + a.up * box.y;
                double left = cx, top = cy, rightEdge = cx, base = cy;
                bool all = true;
                for (int mask = 0; mask < 8; ++mask) {
                    V at = centre + side * (mask & 1 ? box.x : -box.x) + nose * (mask & 2 ? box.z : -box.z) +
                           a.up * (mask & 4 ? box.y : -box.y);
                    if (!v.project(at, u, h)) {
                        all = false;
                        break;
                    }
                    double px = x * (1. + u), py = y * (1. - h);
                    left = std::min(left, px);
                    rightEdge = std::max(rightEdge, px);
                    top = std::min(top, py);
                    base = std::max(base, py);
                }
                if (all) {
                    cx = .5 * (rightEdge + left);
                    cy = .5 * (base + top);
                    b = std::clamp(.5 * (rightEdge - left) + 5., 12., x * .45);
                    bh = std::clamp(.5 * (base - top) + 4., 11., y * .58);
                }
            }
            const double t = std::max(74., cy - bh - 20.);
            auto name = ui.scout.tracking() ? fmt("%s    %.0f km/h", a.skin.name(), pick.speed * 3.6)
                                            : fmt("%s   %.0f m", a.skin.name(), pick.distance);
            if (ScoutPilot::canTrack(g, pick) && !ui.scout.tracking())
                name += "     J   跟拍";
            if (ui.expanded())
                name += "     1   选车";
            const double w = measure(name, 13.) + 47.;
            double x0 = std::clamp(cx - .5 * w, 26., width - w - 26.);
            for (int i : {-1, 1})
                for (int j : {-1, 1}) {
                    double px = cx + i * b, py = cy + j * bh;
                    for (int k = 0; k < 2; ++k) {
                        auto c = k ? aqua : fade(solid, .72);
                        line(px, py, px - 7 * i, py, k ? 1.4 : 3.2, c);
                        line(px, py, px, py - 7 * j, k ? 1.4 : 3.2, c);
                    }
                }
            tile(x0, t - 12., w, 24., fade(solid, .81));
            tile(x0 + 3., t - 9., 21., 18., aqua);
            text(drone ? "O" : "F", x0 + 13.5, t, 13., solid, .5);
            text(name, x0 + 33., t, 13., white);
        }
    }
    if ((space && !g.deep()) || (drone && !v.exterior && !ui.scout.tracking()) ||
        (onFoot && !v.exterior && (near.type != Target::None || ui.expanded())))
        for (int k : {-1, 1}) {
            line(x + 5 * k, y, x + 10 * k, y, 3, dark);
            line(x, y + k * 5, x, y + 10 * k, 3, dark);
            line(x + 5 * k, y, x + 10 * k, y, 1.5, white);
            line(x, y + k * 5, x, y + 10 * k, 1.5, white);
        }
    if (g.phase == Phase::Space)
        drawPilot(g, v, ui);
    else if (!g.deep() && !g.sailing())
        surfacePanel(g, v, ui, near, goal);
    if (g.relay.enabled && !space && onFoot && (!g.site() || ui.expanded())) {
        int offset = ui.perf ? 34 : -67;
        panel(24, 166 + offset, 276, 59);
        text(g.atYard() ? "本地训练    Q 配送机器人" : "配送机器人    本地训练", 38, 181 + offset, 15, aqua);
        text(fmt("成功 %d / %d   L 停止   F7 导出", g.relay.success, g.relay.episodes), 38, 207 + offset, 14,
             faint);
    }
    if (ui.perf) {
        const double dy = g.deep() ? 216. : 0.;
        panel(24, 95. + dy, 276, 87);
        text(fmt("%3.0f FPS     GPU %.2f ms", stats.fps, stats.gpu), 38, 113 + dy, 15, aqua);
        text(fmt("CPU %.2f ms     %d%%    %d calls", stats.cpu, int(stats.scale * 100. + .5), stats.calls), 38,
             138 + dy, 14, white);
        text(fmt("可见 %d / %d     %s", stats.visible, stats.total, ui.automatic ? "自动" : "固定"), 38,
             163 + dy, 14, faint);
    }
}
void Hud::drawYard(const Game& g, const Display&) {
    auto& r = g.relay;
    const bool policy = r.enabled || r.testing;
    auto tint = r.testing ? palette::violet : r.enabled ? gold : aqua;
    double y = height * .5 - 196., l = 26.;
    auto base = fade(solid, .87);
    tile(l, y, 205., 392., base);
    tile(l, y, 205., 2., tint);
    text("配送区", l + 18., y + 28., 18., white);
    text("点击选站", l + 187., y + 28., 14., faint, 1.);
    double step = 42., top = y + 71.;
    auto cx = [&](double u) { return l + 39.5 + u * step; };
    auto cy = [&](double v) { return top + (7. - v) * step; };
    for (int i = 0; i < Relay::cells; ++i) {
        int a = i % 4, b = i / 4;
        double x = cx(a), yy = cy(b);
        if (!Relay::open(a, b)) {
            for (int k = -1; k <= 1; ++k)
                line(x - 11. + std::max(k, 0) * 9, yy + 11. + std::min(k, 0) * 9, x + 11. + std::min(k, 0) * 9,
                     yy - 11. + std::max(k, 0) * 9, 1.7, gold);
            continue;
        }
        bool over = hotspot(x - step * .5, yy - step * .5, step, step, yardCell + i);
        tile(x - 19., yy - 19., 38., 38., over ? palette::selected : palette::key);
        if (i == Relay::id(r.tx, r.tz))
            diamond(x, yy, 11., aqua);
        else if (!i || i == r.stop)
            circle(x, yy, 7., faint, 1.6);
        else
            dot(x, yy, 1.8, lineColor);
    }
    std::array<int, Relay::cells> path;
    int count = r.path(path);
    if (!policy) {
        double x = cx(r.x), yy = cy(r.z);
        for (int i = 0; i < count; ++i) {
            double u = cx(path[i] % 4), v = cy(path[i] / 4);
            line(x, yy, u, v, 2., fade(aqua, .59));
            x = u;
            yy = v;
        }
    }
    double u = cx(r.u()), v = cy(r.v());
    dot(u, v, 8., r.bump > 0. ? palette::alarm : white);
    line(u, v, u + 14. * sin(r.yaw()), v - 14. * cos(r.yaw()), 2.4, white);
    tile(l, 24., 216., 62., base);
    dot(l + 19., 55., 4., tint);
    auto status = r.enabled ? "本地训练" : r.testing ? "策略测试" : r.automatic ? "自动配送" : "手动配送";
    text(status, l + 35., 54., 18., white);
    text(fmt("%c%02d", 'A' + r.tx, r.tz + 1), l + 196., 54., 21., aqua, 1.);
    double edge = width - 26.;
    auto action = [&](double a, double b, double w, int code, const char* hot, const char* name, bool active) {
        bool over = hotspot(a, b, w, 41., code);
        tile(a, b, w, 41., active ? tint : over ? palette::selected : base);
        text(hot, a + 14., b + 19.5, 15., active ? solid : faint);
        text(name, a + w - 14., b + 19.5, 15.5, active ? solid : white, 1.);
    };
    action(edge - 103., 24., 103., GLFW_KEY_Q, "Q", "退出", false);
    double x = edge - 244.;
    if (policy || r.episodes || r.weights != Relay::Features{}) {
        double b = y;
        tile(x, b, 244., 297., base);
        tile(x, b, 244., 2., tint);
        text(r.testing ? "测试送达" : "训练送达", x + 17., b + 27., 16., faint);
        text(fmt("%d / %d", r.testing ? r.passed : r.success, r.testing ? r.trials : r.episodes), edge - 17.,
             b + 27., 16., white, 1.);
        for (int i = 0; i < Relay::recent; ++i) {
            int bit = Relay::recent - i - 1;
            auto c = bit >= r.episodes ? lineColor : (r.wins >> bit & 1) ? aqua : palette::alarm;
            tile(x + 18. + i * 6.52, b + 50., 4.35, 11., c);
        }
        text("最近 32 轮训练", x + 17., b + 80., 13., faint);
        text("仅本机", edge - 17., b + 80., 13., aqua, 1.);
        constexpr const char* desc[] = {"靠近", "受阻", "直行", "折返"};
        for (int i = 0; i < 4; ++i) {
            double t = b + 118. + 27. * i;
            text(desc[i], x + 17., t, 15., white);
            double a = x + 116., delta = r.weights[i] * 12.;
            tile(a - 48., t - 1., 96., 2., lineColor);
            tile(a - 1., t - 6., 2., 12., faint);
            tile(a + std::min(0., delta), t - 2.5, std::abs(delta), 5., delta >= 0. ? aqua : gold);
            text(fmt("%+.2f", r.weights[i]), edge - 17., t, 15., white, 1.);
        }
        tile(x + 17., b + 223., 210., 1., lineColor);
        text("拖入 .relay 载入策略", x + 17., b + 243., 13.5, faint);
        bool over = hotspot(x + 10., b + 255., 224., 41., GLFW_KEY_F7);
        text("F7   导出上轮梯度", x + 17., b + 274., 15., over ? white : r.episodes ? aqua : faint);
    }
    double c = height - 67.;
    action(l, c, 150., GLFW_KEY_TAB, "Tab", r.chase ? "俯视" : "跟随", false);
    action(edge - 384., c, 122., GLFW_KEY_J, "J", "自动配送", r.automatic);
    action(edge - 253., c, 122., GLFW_KEY_L, "L", "本地训练", r.enabled);
    action(edge - 122., c, 122., GLFW_KEY_I, "I", "策略测试", r.testing);
    controls("WASD  接管      空格  停车", height - 46.);
    notification(g, 100.);
    std::string note = r.bump > 0.     ? "前方受阻"
                       : r.flash > .24 ? "送达"
                       : policy        ? fmt("本轮  %d / %d 步", r.steps, Relay::horizon)
                                       : fmt("已送达  %d    剩余  %d 步", r.delivered, count);
    double span = measure(note, 15.) + 39.;
    tile(width * .5 - span * .5, 29., span, 33., base);
    text(note, width * .5, 45., 15., r.bump > 0. ? gold : white, .5);
}

void Hud::drawMap(const Game& g, const Catalog& c, const Display& d) {
    if (g.system == 1)
        engine->loadSky(1, true);
    if (d.rockChart(g)) {
        lunarMap(g, d);
        return;
    }
    if (d.planning)
        drawTransfer(g, d);
    else
        drawAtlas(g, c, d);
}
void Hud::render(const Game& g, const Catalog& cat, const Display& ui, const Stats& stats, int w, int h) {
    panelState = &ui;
    ui.actions.clear();
    ui.roadPins.clear();
    if (ui.title && ui.roaming && ui.hidden && !ui.paused && !ui.search)
        return;
    if (ui.hidden && !ui.choosing() && !ui.livePlot(g) && !ui.garage.active && !ui.hangar.active &&
        !ui.curve.active && !g.atPanel() && !ui.printer.active && !ui.title && !ui.paused && !ui.map &&
        !g.factory)
        return;
    scale = std::min(h / 720., w / 1160.);
    width = w / scale;
    height = h / scale;
    ui.canvasX = width;
    ui.canvasY = height;
    points.clear();
    if (ui.garage.active)
        drawGarage(g, ui);
    else if (ui.vehicles.active)
        drawVehicles(g, ui);
    else if (ui.wheelMenu.active)
        drawWheel(g, ui);
    else if (ui.hangar.active)
        drawHangar(g, ui);
    else if (ui.curve.active)
        drawCurve(g, ui);
    else if (ui.printer.active)
        drawPrinter(g, ui);
    else if (ui.map)
        drawMap(g, cat, ui);
    else if (ui.paused)
        drawPause(ui, g);
    else if (ui.title)
        drawTitle(g, ui);
    else if (g.factory)
        drawFabricator(g, ui);
    else if (g.relay.connected)
        drawYard(g, ui);
    else if (g.atPanel())
        drawConsole(g, ui);
    else if (ui.livePlot(g)) {
        drawLaunchPlot(g, ui);
        drawLaunch(g, ui);
    } else {
        const View v(g, w, h);
        drawPlay(g, v, ui, stats);
        if (ui.drill.active() && g.phase == Phase::Ground)
            drawDrill(g, v, ui);
        const auto& s = ui.stick;
        if (s.enabled && !s.ready && (g.mode != Mode::Foot || s.device.mapped)) {
            auto hint = s.absolute ? fmt("油门  %.0f%% → %.0f%%    其余杆回中",
                                         (1. + s.value[Stick::Power]) * 50., s.pickUp(g) * 100.)
                                   : "松开按键，摇杆回中后接管";
            double span = measure(hint, 15.) + 36.;
            panel((width - span) * .5, height * .27 - 16., span, 32.);
            text(hint, width * .5, height * .27, 15., gold, .5);
        }
    }
    flush();
}
void Hud::flush() {
    program.use();
    program.set("screen", float(width), float(height));
    sample(0, atlas);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, points.size() * sizeof(Point), points.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(points.size()));
    glDisable(GL_BLEND);
}
} // namespace tide
