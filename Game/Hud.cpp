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
std::string elapsed(double seconds) {
    int64_t s = int64_t(seconds);
    return fmt("%02lld:%02d:%02d", static_cast<long long>(s / 3600), int(s / 60 % 60), int(s % 60));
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
    chart.set("bending", 3);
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
    for (int i = 0; i < sides; i++) {
        double a = 2 * pi * i / sides, b = 2 * pi * (i + 1) / sides;
        line(x + r * cos(a), y + r * sin(a), x + r * cos(b), y + r * sin(b), stroke, c);
    }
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
                 observer.radius < 6. ? "不稳定区" : "地球钟速"),
             35., 69., 15., observer.radius < 6. ? gold : aqua);
    }
    text(g.system == 1 && g.deep() ? "H 追踪黑洞     滚轮 变焦     X 返回"
         : g.system                ? "滚轮 变焦     X 返回驾驶"
                                   : "[   ]   观测目标       滚轮 变焦       X 返回驾驶",
         x, height - 38, 14, faint, .5);
    if (g.system == 1 && g.deep()) {
        EchoObserver frame(g.cruisePos);
        text(fmt("当地静止系    %.4f c", length(frame.stationary(g.cruiseVector)) / lightSpeed), width - 35,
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
    if (g.onMoon() || g.lowFlight()) {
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
            drawClock(g);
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
        if (ui.trial && !ui.guided)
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
    auto goal = g.goal();
    auto near = g.interact();
    drawDeck(g, v, ui, intoField);
    if (ui.scout.current(g) && ui.scout.moving()) {
        V dest = ui.scout.target;
        if (g.sailing())
            dest.y = g.waterAt(dest) + 1.6;
        double dx = 0., dy = 0.;
        if (v.project(dest, dx, dy) && std::abs(dx) < .84 && std::abs(dy) < .52 && ui.scout.distance > 9.) {
            double u = x + x * dx, h = y - y * dy;
            diamond(u, h, 10., dark);
            diamond(u, h, 8.1, gold);
            diamond(u, h, 5.6, dark);
        }
        goal.type = Target::None;
    }
    if (g.sailing()) {
        const auto& p = *g.helmPod();
        const auto& d = p.drive;
        const auto& hull = g.work.pieces[p.base];
        double b = height - 88, rx = width - 33;
        double speed = std::hypot(p.v.x, p.v.z);
        double margin = hull.volume * 1.025 - hull.mass() - PumpDrive::pilotMass;
        dial(81., b, 51., saturate(speed * .1), aqua);
        text(fmt("%.1f", speed * 3.6), 81., b - 5., 25.5, white, .5);
        text("km/h", 81., b + 20, 13., aqua, .5);
        text(fmt("%.0f %%    %.1f kW", d.energy * 100., .001 * d.watts), 154, b - 29, 16,
             d.energy > .12 ? white : gold);
        for (int k : {-1, 1}) {
            double power = k < 0 ? d.port : d.starboard;
            double y0 = b + 7 + 11 * k;
            text(k < 0 ? "L" : "R", 154, y0, 13., white);
            tile(174, y0 - 2, 123, 4, lineColor);
            tile(235, y0 - 5, 1.5, 10, white);
            tile(235, y0 - 2, power * 61., 4, power < 0. ? gold : aqua);
        }
        text(d.solar > 1. ? fmt("光伏  +%.0f W", d.solar) : fmt("生命维持   %.0f %%", g.charge), 154, b + 39,
             13.5, white);
        text(fmt("横滚  %+.1f°     纵倾  %+.1f°", p.bank * 180. / pi, p.pitch * 180. / pi), rx, b - 25, 15,
             white, 1.);
        text(fmt("剩余浮力   %+.0f kg", margin), rx, b + 3, 15, margin < 22. ? gold : aqua, 1.);
        text("B 电芯     Tab 视角     E 离座", rx, b + 39, 14., white, 1.);
        if (ui.scout.current(g) && d.energy > .001) {
            text(std::string(ui.scout.status()) + fmt("   %.0f m", ui.scout.distance), x, b + 8., 16., aqua,
                 .5);
        } else if (d.energy <= .001)
            text("B    接入电芯", x, b + 10, 18, gold, .5);
        else if (d.wet < .41)
            text("进水口露出水面", x, b + 10, 15, gold, .5);
        text(ui.scout.current(g) ? "WASD 或刹车接管    J 手动    T 六倍速"
                                 : "W/S 推进    A/D 转向    空格 制动    M 地图    J 自动",
             x, b + 39, 14., white, .5);
        return;
    }
    if (drone && g.quad.live) {
        const auto& d = g.quad;
        double a = std::atan2(v.x.y, v.y.y);
        if (!v.exterior) {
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
        for (int i = -8; !v.exterior && i <= 8; ++i) {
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
        double z = height - 71;
        double w = std::min(228., width - 700.);

        V charge;
        int bay = g.site() ? -1 : roofCharger(g.drone.pos, charge);
        if (bay < 0 && stats.visibleDock.y > 0. && !g.site()) {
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
        double step = (w - 27.) / 4.;
        for (int i = 0; i < 4; i++) {
            double col = x - w * .5 + 13. + step * i;
            tile(col, z - 11., step - 5., 3., lineColor);
            tile(col, z - 11., (step - 5.) * d.speed[i] / d.spec().maxSpeed, 3., aqua);
            text(fmt("%.0f", d.speed[i] * 30. / pi), col + step * .5 - 2., z + 5, 12.5, white, .5);
        }
        text(fmt("%s   RPM    %.0f%%", d.spec().name, 100 * d.collective), x, z + 23, 12.6, aqua, .5);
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
        drawDrive(g, v, navRange(length(delta)));
    }
    V separation;
    bool canFollow = g.phase == Phase::Space && g.drop.orbital && g.surveyPosition(separation);
    const bool surveyStrip =
        canFollow ||
        ((g.system || g.flight.lunar) && (g.phase == Phase::Ground || g.phase == Phase::Space) && !g.mapped());
    if (surveyStrip) {
        double age = g.flight.lunar ? g.lunarSurvey : g.satellites[g.system];
        double bar = height - (space ? 195. : 150.) - (g.system == 1 && !space ? 99. : 0.);
        shadeEdge(width - 415, bar, 415, 34, fade(solid, 0.), fade(solid, .86));
        std::string msg = age < 0. ? "H    发射测绘卫星   /   暂无地形图"
                          : g.drop.primary && g.drop.age < 0.
                              ? "舱门开启中    /    卫星待分离"
                              : fmt("M    查看测绘轨迹     剩余 %.1f s", scanTime - age);
        if (canFollow)
            msg = fmt("%s    %.1f m     H %s    M 星图", g.flight.lunar ? "月面测绘" : "测绘卫星",
                      length(separation), g.dropView ? "返回飞船" : "跟拍");
        text(msg, width - 35, bar + 17, 14, aqua, 1.);
    }
    if (g.system == 1 && g.phase == Phase::Ground) {
        Tide tide = g.ocean();
        double ry = height - 211., right = width - 35., left = right - 273.;
        bool warn = tide.until < 15. && tide.amplitude > 24.;
        shadeEdge(width - 444, ry - 3, 444, 99, fade(solid, 0.), fade(solid, .88));
        text(fmt("潮位  %+.1f m", tide.height + 16.), left, ry + 13, 14, aqua);
        text(fmt("外海峰高  %.1f m", tide.amplitude), right, ry + 13, 14, white, 1.);
        // Read the same physical station as the tide gauge. Keep twelve
        // seconds of history and a forecast instead of animating a sine wave.
        double now = g.nightTime(), prev = 0;
        const double y0 = ry + 57;
        tile(left, y0, 273, 1., lineColor);
        for (int i = 0; i <= 120; ++i) {
            double t = .5 * i - 12.;
            Tide sample = tideAt(now + t);
            double h = y0 - std::clamp((sample.level(0., 99.) - sample.height) * .61, 0., 30.);
            double px = left + 2.275 * i;
            if (i)
                line(px - 2.275, prev, px, h, 1.4, i <= 24 ? aqua : warn ? gold : faint);
            if (i == 24) {
                tile(px, ry + 29, 1., 33., aqua);
                dot(px, h, 2.65, aqua);
            }
            if (i % 20 == 4)
                tile(px, y0 + 2, 1, 3, lineColor);
            prev = h;
        }
        double shore = -tide.phaseDistance(pads[1].x, pads[1].z) / tide.speed;
        if (tide.amplitude > 12. && shore < 5.7 && shore > -3.7) {
            text(g.wash.tipped() ? "飞船倾覆    留在高处"
                 : shore > 0.    ? "大浪上岸    留在高处"
                                 : "回流    留在高处",
                 left, ry + 78, 14, gold);
            text(fmt("浪高 %.1f m", tide.level(pads[1].x, pads[1].z) - tide.height), right, ry + 78, 15, gold,
                 1.);
        } else if (g.wash.tipped() && !warn) {
            text("飞船倾覆    R 扶正回收", left, ry + 78, 14, gold);
        } else {
            text(warn ? "大浪接近   留在高处" : "下次外海浪峰", left, ry + 78, 14, warn ? gold : faint);
            text(fmt("%.1f s", tide.until), right, ry + 78, 18, warn ? gold : white, 1.);
        }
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
                (g.flight.lunar || g.toMoon() || g.toEarth())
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
    for (int k : {-1, 1}) {
        line(x + 5 * k, y, x + 10 * k, y, 3, dark);
        line(x, y + k * 5, x, y + 10 * k, 3, dark);
        line(x + 5 * k, y, x + 10 * k, y, 1.5, white);
        line(x, y + k * 5, x, y + 10 * k, 1.5, white);
    }
    if (near.type != Target::None &&
        !(near.type == Target::Ship && g.system && (near.pos - g.active().pos).Dot(v.z) < -1.5)) {
        std::string hint = near.name;
        if (near.type == Target::Node) {
            auto& n = nodes[near.id];
            hint = fmt("拆解 %s   %.1f L   %.1f kg", n.name, n.litres(), n.yield().mass());
            if (drone || g.mode == Mode::Car)
                hint += "    I 扫描";
        } else if (near.type == Target::Station)
            hint = g.stage < 5 ? "使用制造台" : g.sampled && !g.returned ? "提交观测记录" : "补充生命维持";
        else if (near.type == Target::Ship)
            hint = g.outpost() && RangeDeck::near(g.body.pos) ? "制导发射    G 手动发射    R 回港"
                   : g.outpost()                              ? "转运制导    G 手动发射    R 回港"
                   : g.system                                 ? "快速升空    G 手动起飞"
                                                              : "制导发射    G 手动发射    U 装配";
        else if (near.type == Target::Beacon)
            hint = "记录两地时差";
        double w = measure(hint, 16) + 68;
        panel(x - w * .5, y + 62, w, 43);
        key(drone ? "K" : "E", x - w * .5 + 11, y + 83);
        text(hint, x - w * .5 + 48, y + 83, 16, white);
    }
    if (g.phase == Phase::Space)
        drawPilot(g, v, ui);
    else if (!g.deep()) {
        double b = height - 108;
        groundGauge(g, v);
        double rx = width - 35;
        std::string next, tip;
        if (g.mode == Mode::Ship) {
            next = space ? (g.toGate ? "穿越虫洞" : "降落到行星") : goal.name;
            tip = space ? "F 领航    G 换目标    J 巡航    M 星图" : "姿态控制已接管";
        } else if (car) {
            next = fmt("转向 %+.0f°    侧偏 %.1f°", g.wheelAngle * 180. / pi, g.motion.tireSlip * 180. / pi);
            tip = g.roadSeat() && std::abs(g.velocity) < .25
                      ? "N 导航    M 地图    [  ] 换车身    C 返回"
                      : "W/S 驱动   A/D 转向    空格 刹车   Z 防滑   C 返回";
            if (ui.roadMode(g)) {
                if (ui.road.active())
                    roadCue(g, ui.road);
                if (ui.driver.engaged()) {
                    next = ui.driver.status();
                    if (ui.driver.moving())
                        next += fmt("    %.0f km/h", std::abs(ui.driver.target) * 3.6);
                    tip = ui.driver.moving() ? "WASD 或刹车接管   T 六倍速   J 手动   M 地图"
                                             : "WASD 接管    J 手动    M 地图";
                } else if (ui.driver.queued)
                    next = "正在选路    J 取消";
                else if (ui.road.active() || std::abs(g.velocity) < .25)
                    tip = g.roadSeat() && std::abs(g.velocity) < .25
                              ? "J 自动驾驶   M 地图   N 导航   [ ] 换车身   C 返回"
                              : "J 自动驾驶    M 地图    N 导航    C 返回";
            }
            if (g.roadSeat() && g.panels[g.coach].peak()) {
                next += "    车身受损";
                if (std::abs(g.velocity) < .25 && !ui.driver.moving())
                    tip = "退格 修复车身    J 自动驾驶    M 地图    C 返回";
            }
        } else if (drone) {
            next =
                fmt("离地   %.1f m", g.drone.pos.y - std::max(g.floorAt(g.drone.pos), g.waterAt(g.drone.pos)));
            if (g.quad.fpv && !v.exterior)
                next = fmt("FPV   %+.0f°    ", double(g.quad.uptilt)) + next;
            else
                next = "F   广角    " + next;
            tip = g.quad.stopped                ? "G 启动电机    [ ] 换机   M 地图   J 自动    V 返回"
                  : g.quadTouchdown()           ? "G 停桨     空格升高     V 返回"
                  : g.quad.mode == Quad::Height ? "空格 / Ctrl 升降   Q/E 航向   M 地图   J 自动   V 返回"
                                                : "空格 / Ctrl 油门    X 定高   V 返回";
            if (ui.scout.current(g)) {
                next = std::string(ui.scout.status()) + fmt("    %.0f m", ui.scout.distance);
                tip = ui.scout.moving() ? "WASD 接管   J 手动    T 六倍速    M 地图"
                                        : "WASD 接管    J 手动    V 返回";
            }
        } else if (onFoot && !g.site() && ShuttleBoat::atPier(g.body.pos)) {
            double wait = ShuttleBoat::schedule(g.earth);
            next = wait > 0. ? fmt("渡船    %.0f s 后到港", ceil(wait))
                             : fmt("靠岸    %.0f s 后离港", ceil(-wait));
            tip = "走到栈桥尽头登船    T 六倍速";
        } else if (onFoot && near.type == Target::Ferry && g.swim.wet < .3) {
            auto ship = g.nearFerry(g.body.pos);
            next = fmt("渡船    %.1f km/h", ship ? ship->speed * 3.6 : 0.);
            tip = "E 离船    Tab 切换视角    T 六倍速";
        } else if (g.swim.wet > .32 && onFoot) {
            next = g.swim.depth > 1.69 ? fmt("水深 %.1f m    氧气 %.0f s", g.swim.depth - 1.69, g.swim.air)
                                       : fmt("水深   %.1f m", g.swim.depth);
            tip = "WASD 划水   空格 上浮   Ctrl 下潜   R 回收";
        } else if (g.ski.on) {
            next = fmt("滑行 %.0f m    落差 %.0f m", g.ski.run, g.ski.drop);
            tip = g.alpine ? "1 / 2 / 3 上山   S 制动   空格 起跳   G 卸板" : "S 制动   空格 起跳   G 卸板";
        } else if (g.alpine) {
            next = "雪岭   /   山谷探索";
            tip = g.stage >= 1 ? "1 雪脊   2 中站   3 主峰   G 滑雪   C 车辆   P 返回"
                               : "1 雪脊   2 中站   3 主峰   G 滑雪   P 返回";
        } else if (g.system == 2) {
            next = g.survey == 3 ? "光谱已集齐，可返航" : fmt("采集光谱    %d / 3", g.survey);
            tip = "E 采样    I 打印    C 勘探车    V 无人机";
        } else if (g.system) {
            next = g.sampled ? "带着记录返回昼岸" : "在岩岸测定时差";
            tip = "Y 等待大浪    T 快进    E 交互";
        } else if (intoField) {
            Geo pos = g.location();
            next = fmt("%.4f° %s    %.4f° %s", std::abs(pos.lat) * 180. / pi, pos.lat < 0. ? "S" : "N",
                       std::abs(pos.lon) * 180. / pi, pos.lon < 0. ? "W" : "E");
            tip = "K 取样   I 打印   M 选点   R 回收";
        } else if (ui.trial && g.returned && g.scanned == 0.) {
            next = "自由探索";
            tip = "E 交互   K 采集   G 发射   U 装配";
        } else if (g.returned) {
            next = "观测时差   +" + elapsed(g.scanned);
            tip = g.route == 2 ? "已锁定比邻星 b    E 登船" : "登船后按 M    选择比邻星 b";
        } else if (g.stage == 5) {
            next = g.sampled ? "在制造台交付记录" : "驾驶飞船前往虫洞";
            tip = g.sampled ? "观测时差   +" + elapsed(g.scanned) : "E 登船    M 地图    F1 操作说明";
        } else {
            auto recipe = plans[g.stage];
            next = fmt("%02d / 05    制造%s", g.stage + 1, recipe.name);
            tip = fmt("%.1f L   %.1f kg    %s", recipe.litres(), recipe.bill().mass(),
                      g.canBuild() ? "前往制造台" : "E 拆解   K 采集");
        }
        marker(rx - 9, b + 32, 8.5, gold);
        text(next, rx - 35, b + 30, 18.5, white, 1.);
        text(tip, rx, b + 67, 14, white, 1.);
        if (!g.returned && !g.system && !g.alpine && g.stage < 5 && onFoot && !intoField)
            for (int i = 0; i < 5; ++i)
                tile(rx - 131 + i * 27, b + 4, 23, 2, i < g.stage ? aqua : i == g.stage ? gold : lineColor);
        if (onFoot) {
            auto keys = g.swim.wet > .32 ? "Tab 视角     Shift 加速"
                        : g.system       ? "V 无人机       M 地图       Esc 暂停"
                        : g.ski.on       ? "W 撑杖    A / D 压刃    Shift 收身    X 回正"
                        : g.alpine       ? "WASD 移动      Shift 冲刺      空格 跳跃"
                        : g.stage >= 2   ? "C 车辆     V 无人机     P 雪岭     M 地图"
                        : g.stage        ? "C 车辆     P 雪岭     M 地图     E 交互"
                                         : "WASD 移动    E 交互    M 地图    P 雪岭    F6 试飞    F1 帮助";
            text(keys, x, height - 40, 13.5, white, .5);
        }
        if (g.pendingCells() && g.mode == Mode::Foot) {
            tile(24, b - 36, 254, 30, dark);
            text(fmt("昼岸储能站    %d 枚电芯待领取", g.pendingCells()), 40, b - 21, 14, aqua);
        }
    }
    if (g.relay.enabled) {
        int offset = ui.perf ? 34 : -67;
        panel(24, 166 + offset, 276, 59);
        text(g.site() || g.phase != Phase::Ground || flat(g.active().pos, {3, 0, -12}) >= 55.
                 ? "本地训练   /   暂离港区"
                 : "本地训练   /   配送机器人",
             38, 181 + offset, 15, aqua);
        text(fmt("成功 %d / %d   L 停止   F7 导出", g.relay.success, g.relay.episodes), 38, 207 + offset, 14,
             faint);
    }
    if (ui.perf) {
        panel(24, 95, 276, 87);
        text(fmt("%3.0f FPS     GPU %.2f ms", stats.fps, stats.gpu), 38, 113, 15, aqua);
        text(fmt("CPU %.2f ms     %d%%    %d calls", stats.cpu, int(stats.scale * 100. + .5), stats.calls), 38,
             138, 14, white);
        text(fmt("可见 %d / %d     %s", stats.visible, stats.total, ui.automatic ? "自动" : "固定"), 38, 163,
             14, faint);
    }
}
void Hud::drawMap(const Game& g, const Catalog& c, const Display& d) {
    if (g.system == 1)
        engine->loadSky(1, true);
    if (g.onMoon()) {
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
    if (ui.hidden && !ui.livePlot(g) && !ui.hangar.active && !ui.curve.active && !g.atPanel() &&
        !ui.printer.active && !ui.title && !ui.paused && !ui.map && !g.factory)
        return;
    scale = std::min(h / 720., w / 1160.);
    width = w / scale;
    height = h / scale;
    ui.canvasX = width;
    ui.canvasY = height;
    points.clear();
    if (ui.hangar.active)
        drawHangar(g, ui);
    else if (ui.curve.active)
        drawCurve(g, ui);
    else if (ui.printer.active)
        drawPrinter(g, ui);
    else if (ui.map)
        drawMap(g, cat, ui);
    else if (ui.paused)
        drawPause(ui);
    else if (ui.title)
        drawTitle(g, ui);
    else if (g.factory)
        drawFabricator(g, ui);
    else if (g.atPanel())
        drawConsole(g, ui);
    else if (ui.livePlot(g)) {
        drawLaunchPlot(g, ui);
        drawLaunch(g, ui);
    } else {
        drawPlay(g, View(g, w, h), ui, stats);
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
