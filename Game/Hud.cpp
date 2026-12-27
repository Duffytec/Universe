#include "Hud.h"
#include <fstream>
#include <cstdio>
#include <stdexcept>

namespace tide {
namespace {
using Color = Hud::Color;
constexpr Color white{.956f, .98f, 1, 1}, faint{.675f, .775f, .817f, 1}, gold{1, .694f, .282f, 1},
    aqua{.339f, .931f, .935f, 1}, red{1, .33f, .2f, 1}, ink{.016f, .046f, .068f, .85f},
    solid{.008f, .034f, .051f, .966f}, lineColor{.65f, .85f, .93f, .31f}, dark{.014f, .052f, .083f, .74f};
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
    std::ifstream f(assets / "data" / "glyphs.bin", std::ios::binary);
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
    if (!f)
        throw std::runtime_error("Short font atlas");
    atlas = texture(GL_R8, GL_UNSIGNED_BYTE, GL_RED, w, h, pixels.data(), false, true);
    program.init(assets / "shaders", "hud.vert", "hud.frag");
    program.use();
    program.set("atlas", 0);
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
    chart.set("earthRaster", 8);
    chart.set("hole", blackHole);
    PlanetMaps::assign(chart);
}
Hud::~Hud() {
    glDeleteTextures(1, &atlas);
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
void Hud::drawEntry(const Game& g, const Display& u) {
    const auto& a = g.descent;
    double x = width * .5, b = height - 141., v = width - 302.;
    auto c = a.canopy > 0. ? aqua : a.heat > 3.e5 ? gold : white;
    tile(24, 22, 218, 38, ink);
    tile(24, 22, 3, 38, c);
    text(a.throttle > .01 ? "反推" : a.canopy > 0. ? "伞降" : a.speed > 850. ? "再入" : "减速", 40, 40, 17, c);
    text("T + " + elapsed(a.age), 225, 40, 15, white, 1.);
    if (u.trial)
        text("F6   退出试飞", 39, 80, 14, gold);
    tile(width - 218, 22, 194, 38, ink);
    text(a.guide ? "自动制导" : "手动", width - 201, 40, 16, a.guide ? aqua : gold);
    text(fmt("%.0fx", Entry::rates[a.warp]), width - 40, 40, 16, white, 1.);
    if (g.toastTime > 0.) {
        double w = measure(g.message, 16) + 38;
        tile(x - .5 * w, 26, w, 34, ink);
        text(g.message, x, 42, 16, aqua, .5);
    }
    panel(24, b, 278, 121);
    text(a.clearance > 1000. ? fmt("%.2f km", a.clearance * .001) : fmt("%.1f m", a.clearance), 41, b + 25, 21,
         white);
    text(fmt("%+.1f m/s", -a.down), 285, b + 25, 15, c, 1.);
    tile(41, b + 44, 244, 1, lineColor);
    text(fmt("空速  %.0f m/s", a.speed), 41, b + 66, 14, white);
    text(fmt("%.1f kPa", a.pressure * .001), 285, b + 66, 14, a.pressure > 71000. ? gold : faint, 1.);
    auto p = g.location();
    text(fmt(p.lat < 0 ? "%.3f° S" : "%.3f° N", fabs(p.lat) * 180 / pi), 41, b + 98, 14, aqua);
    text(fmt(p.lon < 0 ? "%.3f° W" : "%.3f° E", fabs(p.lon) * 180 / pi), 285, b + 98, 14, aqua, 1.);
    panel(v, b, 278, 121);
    bool shield = a.canopy <= 0.;
    text(shield ? fmt("热流   %.2f MW/m²", a.heat * .000001) : fmt("推进剂   %.0f kg", g.flight.propellant),
         v + 17, b + 24, 16, c);
    text(fmt("%.2f g", a.load), width - 41, b + 24, 15, a.load > 6. ? gold : white, 1.);
    tile(v + 17, b + 42, 244, 3, lineColor);
    tile(v + 17, b + 42,
         244 * saturate(shield ? a.heat / 5.75e6 : g.flight.propellant / g.flight.kit.capacity()), 3, c);
    if (shield)
        tile(v + 17 + 244 * saturate(a.peakHeat / 5.75e6), b + 39, 1, 9, gold);
    text(shield ? fmt("攻角   %.1f°", a.attack) : fmt("伞面   %.0f%%", 100. * a.canopy), v + 17, b + 66, 14,
         white);
    text(shield ? fmt("倾侧   %+.1f°", a.bank) : fmt("反推   %.0f%%", a.throttle * 100.), width - 41, b + 66,
         14, white, 1.);
    text(fmt("峰值   %.2f g", a.peakLoad), v + 17, b + 98, 14, faint);
    text(fmt("%.1f MJ/m²", a.heatLoad * 1.e-6), width - 41, b + 98, 14, faint, 1.);
    double w = std::min(405., width - 630.);
    tile(x - w * .5, b + 38, w, 83, ink);
    text(a.guide ? "T 快进     ,  .  倍速     F 手动" : "方向键 姿态     F 制导", x, b + 63, w < 311 ? 13 : 15,
         white, .5);
    text(a.deploy ? "减速伞已就绪    V 视角    R 逃逸" : "空格 预置伞     V 视角    R 逃逸", x, b + 99, 14,
         faint, .5);
}
void Hud::drawLaunch(const Game& g, const Display& u) {
    auto& l = g.launch;
    double x = width * .5, y = height * .5;
    auto orbit = elements(l.p, gravityKm(0));
    double h = l.altitude(), vy = 1000. * unit(l.p.r).Dot(l.p.v);
    double ap = orbit.high - bodies[3].radiusKm, pe = orbit.low - bodies[3].radiusKm;
    auto c = l.level ? gold : aqua;
    double b = height - 147.;
    tile(24, 22, 215, 38, ink);
    tile(24, 22, 3, 38, c);
    text(l.running ? (l.level ? "二级" : "一级") : l.armed ? "已接通" : "待发", 40, 40, 17, c);
    text("T + " + elapsed(l.age), 221, 40, 15, white, 1.);
    if (u.trial)
        text("F6   退出试飞", 39, 80, 14, gold);
    tile(width - 214, 22, 190, 38, ink);
    text(l.mode(), width - 199, 40, 16, l.guided ? aqua : gold);
    text(fmt("%.0fx", l.running ? l.activeWarp : Ascent::rate[l.warp]), width - 40, 40, 16, white, 1.);
    if (g.toastTime > 0) {
        double w = measure(g.message, 16) + 38;
        tile(x - .5 * w, 26, w, 34, ink);
        text(g.message, x, 42, 16, aqua, .5);
    }
    double v = width - 307;
    if (!l.running) {
        double a = std::max(105., y - 148.);
        panel(24, a, 283, 253);
        text("目标高度", 41, a + 26, 15, faint);
        text(fmt("%.0f km", l.target), 288, a + 26, 22, white, 1.);
        for (int i = 0; i < 17; ++i) {
            double u = (l.target - 180) / 20.;
            tile(41 + i * 15.13, a + 48, 7, 3 + (u == i ? 6 : 0), i <= u ? aqua : lineColor);
        }
        text("发射方位", 41, a + 86, 15, faint);
        text(fmt("%03.0f°", l.heading), 288, a + 86, 21, white, 1.);
        text("船载货物", 41, a + 120, 15, faint);
        text(fmt("%.1f kg", g.flight.cargo), 288, a + 120, 16, white, 1.);
        tile(41, a + 140, 248, 1, lineColor);
        text("推重比", 41, a + 165, 15, faint);
        auto twr = l.twr(g.flight.mass());
        text(fmt("%.2f / 1.04", twr), 288, a + 165, 17, twr >= 1.04 ? aqua : gold, 1.);
        if (l.guided)
            text(l.reachable ? ("预计入轨    " + elapsed(l.estimate)) : "可降低高度或向东发射", 41, a + 197, 15,
                 l.reachable ? aqua : gold);
        else
            text(l.forecast.closed ? fmt("全推演算   %.0f × %.0f km", l.forecast.low, l.forecast.high)
                                   : "全推预演未入轨",
                 41, a + 197, 15, l.forecast.closed ? aqua : gold);
        text("上下调高度     左右调方位", 41, a + 229, 14, faint);
    } else {
        tile(24, 101, 215, 85, ink);
        text("动压", 40, 121, 14, faint);
        text(fmt("%.1f kPa", l.q * .001), 221, 121, 17, l.q > 45000 ? gold : white, 1.);
        tile(40, 141, 181, 3, lineColor);
        tile(40, 141, 181 * saturate(l.q / 50000.), 3, c);
        tile(40 + 181 * saturate(l.maxQ / 50000.), 138, 1, 9, gold);
        text("MAX Q", 40, 165, 13, faint);
        text(fmt("%.1f kPa", l.maxQ * .001), 221, 165, 14, gold, 1.);
    }
    panel(24, b, 283, 127);
    text(h < 1. ? fmt("%.0f m", 1000 * h) : fmt("%.2f km", h), 41, b + 24, 21, white);
    text(fmt("%+.0f m/s", vy), 288, b + 24, 15, c, 1.);
    tile(41, b + 45, 247, 1, lineColor);
    text(fmt("惯性  %.0f m/s", g.velocity * 1000.), 41, b + 67, 14, white);
    text(fmt("空速  %.0f m/s", l.airSpeed), 288, b + 67, 14, faint, 1.);
    text(orbit.closed ? fmt("Ap   %.1f km", ap) : "逃逸", 41, b + 101, 14, aqua);
    text(pe < 0 ? "Pe   地表以下" : fmt("Pe   %.1f km", pe), 288, b + 101, 14, pe < 100 ? gold : aqua, 1.);
    panel(v, b, 283, 127);
    text(fmt("推进剂   %.1f t", l.fuel * .001), v + 17, b + 22, 16, white);
    text(fmt("%.2f g", l.acceleration), width - 41, b + 22, 15, faint, 1.);
    tile(v + 17, b + 42, 249, 3, lineColor);
    tile(v + 17, b + 42, 249 * l.fuel / l.stage().loadedFuel, 3, c);
    text(fmt("Δv  %.0f m/s", l.reserve(g.flight.mass())), v + 17, b + 66, 14, faint);
    text(fmt("总重  %.1f t", l.mass(g.flight.mass()) * .001), width - 41, b + 66, 14, white, 1.);
    text(fmt("油门  %02.0f%%", 100 * l.throttle), v + 17, b + 101, 14, aqua);
    text(fmt("俯仰   %+.1f°", l.pitch), width - 41, b + 101, 14, white, 1.);
    double w = std::min(440., width - 642.);
    tile(x - w * .5, b + 40, w, 87, ink);
    if (!l.running) {
        text(l.guided  ? "空格   点火"
             : l.armed ? "W 推油门离架    空格 取消"
                       : "W/S 油门    Z 满推    空格 点火",
             x, b + 65, 17, white, .5);
        tile(x - 52, b + 83, 104, 1, aqua);
    } else {
        if (!l.guided) {
            double rx = width - 280., ry = 112.;
            tile(rx, ry, 256., l.program ? 135. : 96., ink);
            text(l.level ? "圆轨切向速度差" : "燃料余时", rx + 16., ry + 24, 15, white);
            if (l.level)
                text(fmt("%+.0f m/s", l.cutoff()), rx + 240, ry + 24, 18, fabs(l.cutoff()) < 80. ? gold : aqua,
                     1.);
            else
                text(l.throttle > .001
                         ? fmt("%.1f s",
                               l.fuel * 9.80665 * l.stage().isp(atmosphere(h * 1000.).pressure / 101325.) /
                                   (l.stage().thrust(atmosphere(h * 1000.).pressure / 101325.) * l.throttle))
                         : "待机",
                     rx + 240., ry + 24., 18, aqua, 1.);
            text(l.level ? "X 关机    Z 满推" : "G 高度俯仰    X 关机", rx + 16, ry + 60, 14, faint);
            if (l.program) {
                int k = std::min(l.turn.next(h), TurnProgram::count - 1);
                auto node = l.turn.points[k];
                text(fmt("%.1f km     %+.1f°", node.km, node.pitch), rx + 16., ry + 106., 17, aqua);
            }
        }
        text(l.guided  ? "T 快进     ,  .  倍速     空格 关机"
             : l.level ? "W/S 油门    方向键 姿态    空格 释放"
                       : "W/S 油门    方向键 姿态    空格 分级",
             x, b + 65, w < 315 ? 13 : 15, white, .5);
    }
    text(!l.running
             ? (l.armed ? "O 俯仰曲线    F 制导    Tab 座舱" : "U 装配    O 俯仰曲线    F 制导    Tab 座舱")
         : l.guided ? "F 手动    V 视角    R 逃逸"
                    : "T 快进    F 制导    Tab 座舱    R 逃逸",
         x, b + 104, 14, faint, .5);
}
void Hud::drawScope(const Game& g, const View& v, const Display& u, const Stats& stats) {
    // A finder overlay has no nav axes or engine controls. Its own readout
    // follows the direction of the photons rather than the ship nose.
    double x = width * .5, y = height * .5;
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
        g.system ? "舷窗"
                 : fmt("J2000    %02dh %02dm %02ds    %+.3f°", sec / 3600, sec / 60 % 60, sec % 60, dec);
    text(sky, 35, 39, 14, white);
    text(fmt("%.1fx      %.2f°", g.magnification, atan(v.sy) * 360. / pi), width - 35, 39, 16, aqua, 1.);
    double D = doppler(g.beta(), g.course().Dot(v.z));
    text(fmt("%s    %.3f",
             D < .999    ? "红移"
             : D > 1.001 ? "蓝移"
                         : "频率比",
             D),
         35, height - 38, 15, D < .999 ? gold : white);
    text(g.system ? "滚轮 变焦     X 返回驾驶" : "[   ]   观测目标       滚轮 变焦       X 返回驾驶", x,
         height - 38, 14, faint, .5);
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
        tile(x - 264, y0, 528, 82, ink);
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
        tile(px - 80, py - 80, 160, 160, ink);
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
    auto left = [&](double yy, double ww) { tile(24, yy, ww, 34, dark); };
    left(22, 219);
    tile(24, 22, 3, 34, g.system ? gold : aqua);
    text(g.deep()         ? (g.system == 2 ? "比邻星 / 巡航"
                             : g.system    ? "回声 / 巡航"
                                           : "太阳系 / 巡航")
         : g.alpine       ? "地球  /  雪岭"
         : g.flight.lunar ? "月球  /  环月"
         : g.toEarth()    ? "地月  /  返航"
         : g.toMoon()     ? "地月  /  转移"
         : space          ? (g.system == 2 ? "比邻星 / 轨道"
                             : g.system    ? "回声 / 轨道"
                                           : "太阳系 / 轨道")
                          : (g.system == 2 ? "比邻星 b  /  赤原"
                             : g.system    ? "回声  /  夜海"
                             : intoField   ? "地球  /  地表勘探"
                                           : "太阳系  /  昼岸"),
         39, 38, 16, white);
    text(g.system == 2 ? "PROX  b" : g.system ? "ECHO  09" : "SOL  03", 229, 38, 12, g.system ? gold : aqua, 1);
    if (ui.trial) {
        left(60, 171);
        text("试飞    /    F6 返回原进度", 39, 77, 14, gold);
    }
    if (!space && !g.system && !ui.trial) {
        // Outside the authored region display local mean solar time.
        // Civil time zones and daylight saving are not inferred from longitude.
        bool solar = intoField && flat(g.active().pos, initial) > 25000.;
        double offset = solar ? g.location().lon * (12. / pi) : 8.;
        int minutes = int(std::fmod(g.earth + (31.5 + offset) * 3600., 86400.) / 60.);
        left(60, 208);
        text(fmt(solar ? "平太阳时  %02d:%02d" : "当地   %02d:%02d", minutes / 60, minutes % 60), 39, 77, 14,
             white);
        text(g.mode == Mode::Foot ? "T   快进" : solar ? "LMT" : "UTC+8", 212, 77, 13, aqua, 1);
    }
    panel(width - 250, 22, 226, 76);
    text("地球时", width - 234, 42, 14, faint);
    text(elapsed(g.earth), width - 38, 41, 19, white, 1);
    text("自身时", width - 234, 73, 14, faint);
    text(elapsed(g.proper), width - 38, 72, 19, aqua, 1);
    if (g.system || g.trips || g.deep() || g.earth - g.proper >= .1) {
        tile(width - 250, 98, 226, 29, ink);
        text(fmt("%.3f ×    +%.1f s", g.ratio(), g.earth - g.proper), width - 38, 112, 14, gold, 1);
    }
    if (drone && g.quad.live) {
        const auto& d = g.quad;
        double a = std::atan2(v.x.y, v.y.y);
        V axis(cos(a), sin(a), 0.), normal(-sin(a), cos(a), 0.);
        double pitch = asin(std::clamp(v.z.y, -1., 1.));
        for (int i = -8; i <= 8; ++i) {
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
        tile(x - w * .5, z - 27, w, 62, fade(ink, .8));
        double step = (w - 27.) / 4.;
        for (int i = 0; i < 4; i++) {
            double col = x - w * .5 + 13. + step * i;
            tile(col, z - 11., step - 5., 3., lineColor);
            tile(col, z - 11., (step - 5.) * d.speed[i] / Quad::maxSpeed, 3., aqua);
            text(fmt("%.0f", d.speed[i] * 30. / pi), col + step * .5 - 2., z + 5, 12.5, white, .5);
        }
        text(fmt("RPM       %.0f%%     %+.1f m/s", 100 * d.collective, d.velocity.y), x, z + 23, 12.6, aqua,
             .5);
    }
    if (space || drone || car) {
        panel(x - 161, 22, 322, 34);
        double deg =
            (azimuth(v.z) - (!space && !g.system ? (intoField ? gridNorth(v.pos) : gridAngle) : 0.)) * 180 / pi;
        for (int k = -6; k <= 6; k++) {
            double dx = k * 5. - fmod(deg, 5.);
            if (std::abs(dx) < 21) {
                double xx = x + dx * 7.;
                tile(xx, 43, 1, 7, white);
                int a = (int(std::round(deg + dx)) + 720) % 360;
                if (a % 15 == 0)
                    text(fmt("%03d", a), xx, 33, 12, faint, .5);
            }
        }
        tile(x - 1, 46, 2, 13, gold);
    }
    if (g.toastTime > 0) {
        double tw = measure(g.message, 15) + 38;
        tile(x - tw * .5, 77, tw, 35, dark);
        text(g.message, x, 94, 15, white, .5);
    }
    if (g.deep()) {
        V delta = g.cruiseGoal() - g.cruisePos;
        auto aim = sourceRay(unit(delta), g.course() * (-g.beta()));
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
        double b = height - 112.;
        panel(24, b, 298, 88);
        text(fmt("%.3f c", g.beta()), 40, b + 24, 23, aqua);
        text(fmt("%.0f km/s", g.velocity), 305, b + 25, 15, white, 1.);
        tile(40, b + 46, 265, 3, lineColor);
        tile(40, b + 46, 265. * saturate(g.beta() / .95), 3, aqua);
        text(fmt("洛伦兹因子   %.3f", gammaOf(g.beta())), 40, b + 65, 14, faint);
        double D = doppler(g.beta(), g.course().Dot(v.z));
        text(fmt(g.freeLook ? "视线频移   %.3f" : "前向频移   %.3f", D), 305, b + 65, 14,
             D < .999 ? gold : aqua, 1.);
        if (g.freeLook) {
            tile(x - 122, 70, 244, 31, ink);
            text(fmt(D < 1. ? "红移   %.3f    /    X  回到驾驶" : "蓝移   %.3f    /    X  回到驾驶", D), x, 85,
                 14, D < 1. ? gold : aqua, .5);
        }
        double rx = width - 346;
        panel(rx, b, 322, 88);
        tile(rx, b, 3, 88, gold);
        text(g.cruiseName(), rx + 19, b + 24, 20, white);
        text(navRange(length(delta)), width - 41, b + 25, 16, gold, 1.);
        text(g.autoNav ? "F 取消领航     T 加速航程     M 星图" : "W/S 调速   空格制动    F 领航    M 星图",
             rx + 19, b + 62, 14, faint);
        double sx = x - 169.;
        tile(sx, b, 338, 88, ink);
        for (int k = 0; k < 4; k++) {
            bool on = g.drive.gear == k;
            double slot = sx + 8. + 81. * k;
            tile(slot, b + 9, 79, 27, on ? aqua : lineColor);
            text(fmt("%d  %s", k + 1, Drive::names[k]), slot + 39.5, b + 22, 14, on ? solid : white, .5);
        }
        text(Drive::marks[g.drive.gear], sx + 16, b + 56, 15, g.velocity > g.drive.top() + .01 ? gold : white);
        text(fmt("%s   %.0fx",
                 g.autoNav              ? "领航"
                 : g.drive.command < 0. ? "制动"
                 : g.drive.command > 0. ? "加速"
                                        : "惯性",
                 g.drive.active),
             sx + 322, b + 56, 15, aqua, 1.);
        text(g.system ? " , . 倍速    R 返航    X 后视" : "G 土星虫洞    , . 倍速    R 返航    X 观测", x,
             b + 75, 12, faint, .5);
    }
    if (g.system && (g.phase == Phase::Ground || g.phase == Phase::Space) && !g.mapped()) {
        double age = g.satellites[g.system];
        double bar = height - (space ? 206. : 151.) - (g.system == 1 && !space ? 76. : 0.);
        tile(width - 347, bar, 323, 36, ink);
        text(age < 0. ? "H   发射测绘卫星     /    暂无地形图"
                      : fmt("M   测绘地表      余 %.1f s", scanTime - age),
             width - 330, bar + 17, 14, aqua);
    }
    if (g.system == 1 && g.phase == Phase::Ground) {
        Tide tide = g.ocean();
        double ry = height - 184.;
        bool warn = tide.until < 15. && tide.amplitude > 24.;
        tile(width - 347, ry, 323, 69, ink);
        text(fmt("潮位  %+.1f m", tide.height + 16.), width - 330, ry + 18, 14, aqua);
        text(fmt("外海峰高  %.1f m", tide.amplitude), width - 44, ry + 18, 14, white, 1.);
        text(warn ? "大浪接近   留在高处" : "外海浪峰通过观测线", width - 330, ry + 46, 14,
             warn ? gold : faint);
        text(fmt("%.1f s", tide.until), width - 44, ry + 46, 18, warn ? gold : white, 1.);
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
        std::string tag = space ? std::string(goal.name) + "    " + navRange(distance)
                                : fmt("%s   %.0f m", goal.name, distance);
        double w = measure(tag, 14) + 20;
        tile(tx - w / 2, label - 13, w, 26, ink);
        text(tag, tx, label, 14, gold, .5);
    }
    for (int k : {-1, 1}) {
        line(x + 5 * k, y, x + 10 * k, y, 3, dark);
        line(x, y + k * 5, x, y + 10 * k, 3, dark);
        line(x + 5 * k, y, x + 10 * k, y, 1.5, white);
        line(x, y + k * 5, x, y + 10 * k, 1.5, white);
    }
    if (near.type != Target::None) {
        std::string hint = near.name;
        if (near.type == Target::Node) {
            auto& n = nodes[near.id];
            hint = fmt("拆解 %s   %.1f L   %.1f kg", n.name, n.litres(), n.yield().mass());
        } else if (near.type == Target::Station)
            hint = g.stage < 5 ? "使用制造台" : g.sampled && !g.returned ? "提交观测记录" : "补充生命维持";
        else if (near.type == Target::Ship)
            hint = g.outpost() ? "登船返回轨道    R   回收至港区"
                   : g.system  ? "登船并升空"
                               : "快速升空    G 分级发射    U 装配";
        else if (near.type == Target::Beacon)
            hint = "记录两地时差";
        double w = measure(hint, 16) + 68;
        panel(x - w * .5, y + 62, w, 43);
        key("E", x - w * .5 + 11, y + 83);
        text(hint, x - w * .5 + 48, y + 83, 16, white);
    }
    if (g.phase == Phase::Space)
        drawPilot(g, v, ui);
    else if (!g.deep()) {
        double b = height - 108;
        panel(24, b, 254, 84);
        const char* name = onFoot  ? "生命维持"
                           : car   ? (g.work.pilot ? "勘探车" : "无人车  07")
                           : drone ? "勘探无人机"
                                   : "巡航飞船";
        text(name, 40, b + 19, 15, white);
        if (onFoot || drone) {
            double q = drone ? g.droneCharge : g.charge;
            text(fmt("%.0f%%", q), 262, b + 19, 15, q < 18 ? red : aqua, 1);
            tile(40, b + 36, 222, 4, lineColor);
            tile(40, b + 36, 2.22 * q, 4, q < 18 ? red : aqua);
        } else {
            text(fmt("%.1f %s", std::abs(g.velocity) * (car ? 3.6 : 1), car ? "km/h" : "km/s"), 262, b + 19, 16,
                 aqua, 1);
            tile(40, b + 36, 222, 4, lineColor);
            tile(40, b + 36,
                 222 * saturate(std::abs(g.velocity) / (car       ? (g.work.pilot ? 18 : 34)
                                                        : g.boost ? 110
                                                                  : 72)),
                 4, aqua);
        }
        if (g.mode != Mode::Ship) {
            if (car) {
                text(fmt("a  %+.1f m/s²", g.motion.accel), 40, b + 61, 14, white);
                text(fmt("j  %+.1f m/s³", g.motion.jerk), 262, b + 61, 14, aqua, 1);
            } else if (drone) {
                text(fmt("Z  %s", Quad::label(g.quad.mode)), 40, b + 61, 15, aqua);
                text(fmt("%.1f m/s", length(g.quad.velocity)), 262, b + 61, 16, white, 1.);
            } else if (g.ski.on) {
                text(fmt("%.1f km/h", length(g.ski.v) * 3.6), 40, b + 61, 16, aqua);
                text(fmt("坡度 %.1f°", -g.ski.pitch * 180. / pi), 262, b + 61, 14, white, 1);
            } else if (g.swim.wet > .2 && onFoot) {
                text(g.swim.depth > 1.69 ? "水下氧气" : "涉水", 40, b + 61, 14, faint);
                text(fmt("%.1f s   %.1f m/s", g.swim.air, length(g.swim.v)), 262, b + 61, 14,
                     g.swim.air < 10 ? red : aqua, 1);
            } else {
                text(fmt("%.1f kg", g.work.store.mass()), 40, b + 61, 14, faint);
                text("I   打印装配", 262, b + 61, 14, aqua, 1);
            }
        } else
            text(space ? (g.autoNav ? "自动领航   /   F 取消" : "手动飞行   /   F 领航") : "姿态稳定", 40,
                 b + 61, 14, faint);
        double rx = width - 347;
        panel(rx, b, 323, 84);
        tile(rx, b, 3, 84, gold);
        std::string next, tip;
        if (g.mode == Mode::Ship) {
            next = space ? (g.toGate ? "穿越虫洞" : "降落到行星") : goal.name;
            tip = space ? "F 领航    G 换目标    J 巡航    M 星图" : "姿态控制已接管";
        } else if (car) {
            next = fmt("转向 %+.0f°    侧偏 %.1f°", g.wheelAngle * 180. / pi, g.motion.tireSlip * 180. / pi);
            tip = "W/S 驱动   A/D 转向    空格 刹车    C 返回";
        } else if (drone) {
            next = fmt("离地高度   %.1f m",
                       g.drone.pos.y - std::max(g.floorAt(g.drone.pos), g.waterAt(g.drone.pos)));
            tip = g.quad.mode == Quad::Height ? "空格上升   Ctrl 下降   Q/E 航向   V 返回"
                                              : "空格 / Ctrl 油门    X 定高   V 返回";
        } else if (g.swim.wet > .32 && onFoot) {
            next = g.swim.depth > 1.69 ? fmt("水深 %.1f m    氧气 %.0f s", g.swim.depth - 1.69, g.swim.air)
                                       : fmt("随浪起伏    %+.1f m/s", g.swim.v.y);
            tip = "WASD 划水   空格 上浮   Ctrl 下潜   R 回收";
        } else if (g.ski.on) {
            next = fmt("滑行 %.0f m    落差 %.0f m", g.ski.run, g.ski.drop);
            tip = g.alpine ? "Y 上山   S 制动   空格 起跳   G 卸板" : "S 制动   空格 起跳   G 卸板";
        } else if (g.alpine) {
            next = "雪岭   /   山谷探索";
            tip = g.stage >= 1 ? "Y 缆车    G 滑雪    C 车辆    P 返回" : "Y 缆车    G 滑雪    P 返回";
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
        text(next, rx + 18, b + 25, 18, white);
        text(tip, rx + 18, b + 59, 14, faint);
        if (g.mode == Mode::Ship || car) {
            double yy = height * (car && !v.exterior ? .799 : .909);
            double speed = std::abs(g.velocity);
            double maxSpeed = car ? (g.work.pilot ? 18. : 34.) : g.boost ? 110. : 72.;
            if (car) {
                tile(x - 104., yy - 19., 208., 45., ink);
                text(g.velocity < -.1 ? "R" : g.velocity > .1 ? "D" : "P", x - 86., yy, 17., gold, .5);
                text(fmt("%03.0f  km/h", speed * 3.6), x, yy, 19, aqua, .5);
                text(fmt("%.1f g", fabs(g.lateralG)), x + 96., yy, 13., white, 1.);
            } else if (space)
                text(fmt("%06.1f  km    /    %s", length(g.ship.pos - core) - radius,
                         g.boost ? "BOOST" : "CRUISE"),
                     x, yy, 15, aqua, .5);
            else
                text(fmt("ALT    %05.0f  m", g.ship.pos.y), x, yy, 16, aqua, .5);
            for (int i = 0; i < 28; ++i)
                tile(x - 97 + i * 7, yy + 18, 5, 4, i < speed / maxSpeed * 28 ? aqua : lineColor);
        }
        if (onFoot) {
            auto keys = g.system           ? "V 无人机       M 地图       Esc 暂停"
                        : g.swim.wet > .32 ? "Tab 视角     Shift 加速"
                        : g.ski.on         ? "W 撑杖    A / D 压刃    Shift 收身    X 回正"
                        : g.alpine         ? "WASD 移动      Shift 冲刺      空格 跳跃"
                        : g.stage >= 2     ? "C 车辆     V 无人机     P 雪岭     M 地图"
                        : g.stage          ? "C 车辆     P 雪岭     M 地图     E 交互"
                                           : "WASD 移动    E 交互    M 地图    P 雪岭    F6 试飞    F1 帮助";
            double w = measure(keys, 13) + 28;
            tile(x - w * .5, height - 54, w, 30, dark);
            text(keys, x, height - 39, 13, white, .5);
        }
        if (g.pendingCells() && g.mode == Mode::Foot) {
            tile(24, b - 36, 254, 30, dark);
            text(fmt("昼岸储能站    %d 枚电芯待领取", g.pendingCells()), 40, b - 21, 14, aqua);
        }
    }
    if (g.relay.enabled) {
        int offset = ui.trial ? 36 : 0;
        panel(24, 166 + offset, 276, 59);
        text(g.site() || g.phase != Phase::Ground || flat(g.active().pos, {3, 0, -12}) >= 55.
                 ? "本地训练   /   暂离港区"
                 : "本地训练   /   配送机器人",
             38, 181 + offset, 15, aqua);
        text(fmt("成功 %d / %d   L 停止   F7 导出", g.relay.success, g.relay.episodes), 38, 207 + offset, 14,
             faint);
    }
    if (ui.perf) {
        panel(24, ui.trial ? 103 : 68, 276, 87);
        text(fmt("%3.0f FPS     GPU %.2f ms", stats.fps, stats.gpu), 38, ui.trial ? 120 : 85, 15, aqua);
        text(fmt("CPU %.2f ms     %d%%    %d calls", stats.cpu, int(stats.scale * 100. + .5), stats.calls), 38,
             ui.trial ? 146 : 111, 14, white);
        text(fmt("可见 %d / %d     %s", stats.visible, stats.total, ui.automatic ? "自动" : "固定"), 38,
             ui.trial ? 172 : 137, 14, faint);
    }
}
void Hud::drawFabricator(const Game& g) {
    double x = width * .5 - 473., y = height * .5 - 262.;
    int stage = std::clamp(g.stage, 0, 4);
    const Plan& part = plans[stage];
    tile(0, 0, width, height, fade(solid, .71));
    tile(x, y, 946, 524, solid);
    tile(x + 26, y + 26, 3, 37, gold);
    text("泊位制造台", x + 45, y + 42, 26, white);
    text("DAYSHORE   /   07", x + 202, y + 46, 13, faint);
    text(fmt("元素储备    %.1f kg", g.work.store.mass()), x + 914, y + 44, 17, aqua, 1);
    tile(x + 26, y + 85, 893, 1, lineColor);
    text("装配顺序", x + 43, y + 118, 15, faint);
    text("体积 L", x + 293, y + 118, 15, faint, .5);
    text("质量 kg", x + 368, y + 118, 15, faint, .5);
    text("状态", x + 485, y + 118, 15, faint, 1);
    for (int i = 0; i < 5; ++i) {
        double yy = y + 164 + i * 48.;
        bool active = stage == i, done = stage > i;
        auto c = done ? aqua : active ? white : faint;
        if (active) {
            tile(x + 26, yy - 22, 480, 44, fade(aqua, .12));
            tile(x + 26, yy - 22, 2, 44, aqua);
        }
        text(fmt("%02d", i + 1), x + 43, yy, 14, active ? gold : faint);
        text(plans[i].name, x + 98, yy, 17, c);
        text(fmt("%.1f", plans[i].litres()), x + 293, yy, 16, active && !g.canBuild() ? gold : c, .5);
        text(fmt("%.1f", plans[i].bill().mass()), x + 368, yy, 16, active && !g.canBuild() ? gold : c, .5);
        text(done ? "完成" : active ? "待装配" : "未解锁", x + 485, yy, 14, active ? gold : c, 1.);
    }
    double cx = x + 723., cy = y + 243.;
    tile(x + 528, y + 103, 391, 276, Color{.035, .094, .126, 1});
    for (int i = -8; i <= 8; ++i)
        tile(cx + i * 22., cy - 128, 1, 252, fade(lineColor, i ? .21 : .72));
    for (int i = -5; i <= 5; ++i)
        tile(cx - 185, cy + i * 22., 370, 1, fade(lineColor, i ? .21 : .72));
    text("FT   /   01", x + 546, y + 123, 13, aqua);
    text(fmt("装配   %d %%", 20 * stage), x + 900, y + 123, 13, faint, 1);
    // Orthographic assembly view, nose up. Highlight the current slot.
    auto rail = [&](int sign, double a, double b, double c, double d, int component, double weight = 1.4) {
        Color ink = stage == component ? gold : stage > component ? aqua : fade(faint, .57);
        line(cx + sign * a * 32., cy + b * 32., cx + sign * c * 32., cy + d * 32.,
             stage == component ? weight + .55 : weight, ink);
    };
    for (int s : {-1, 1}) {
        auto stroke = [&](double a, double b, double c, double d, int slot) { rail(s, a, b, c, d, slot); };
        stroke(0, -3.34, 1.26, -1.02, 2);
        stroke(1.26, -1.02, 1.15, 2.18, 2);
        stroke(1.15, 2.18, .6, 3.13, 2);
        stroke(.6, 3.13, 0, 3.18, 2);
        stroke(.98, -1.21, 3.17, 1.69, 2);
        stroke(3.17, 1.69, 3.17, 2.37, 2);
        stroke(3.17, 2.37, 1.21, 1.92, 2);
        stroke(.99, -.92, 2.92, 1.66, 2);
        stroke(2.92, 1.66, 2.92, 2.13, 2);
        stroke(0, -2.38, .88, -1.17, 3);
        stroke(.88, -1.17, .81, .82, 3);
        stroke(.81, .82, .25, 1.23, 3);
        stroke(.25, 1.23, 0, 1.23, 3);
        stroke(.8, .17, 0, .46, 3);
        stroke(.79, -1.04, 0, -1.27, 3);
        for (int i = 0; i < 5; ++i)
            stroke(0, 1.67 + i * .19, .54, 1.67 + i * .19, 3);
        for (double p : {1.16, 2.22}) {
            double o = p < 1.2 ? 1. : -1.;
            stroke(p, -.65, p + o * .16, -1.11, 4);
            stroke(p, -.65, p, 2.32, 4);
            stroke(p, 2.32, p + .13 * o, 2.54, 4);
            stroke(p + .13 * o, 2.54, p + .04 * o, 2.87, 4);
            stroke(p + .04 * o, 2.87, 1.69, 2.87, 4);
        }
        stroke(1.32, -1.11, 2.06, -1.11, 4);
        for (double z : {-.64, -.47, .42, 1.49, 2.29, 2.54})
            stroke(1.16, z, 2.22, z, 4);
        if (stage == 4)
            rail(s, 1.28, 3., 2.1, 3., 4, 3.);
    }
    for (int i = 0; i < 5; ++i)
        tile(x + 530 + 78 * i, y + 378, 75, 2, i < stage ? aqua : i == stage ? gold : lineColor);
    const char* help[] = {"解锁 07 号无人车。按 C 接入驾驶，寻找可拆解的设备。",
                          "按 V 放飞无人机，可以拆解轨道桥上的天线。", "船坞将装配机身和翼面，下一步是密封舱。",
                          "密封舱可维持舱压，安装推进器后即可升空。",
                          "推力 408 kN。加力型 615 kN，排气速度更高，相同燃料能完成更大变轨。"};
    bool lack = !g.canBuild();
    bool needCell = stage == 4 && !g.canBuild(true);
    text(help[stage], x + 29, y + 415, 15, faint);
    if (lack || needCell)
        text(lack ? "元素不足" : "加力型缺料", x + 916, y + 415, 15, gold, 1.);
    tile(x + 26, y + 441, 893, 1, lineColor);
    button(x + 26, y + 459, 232, 42, stage == 4 ? "1    标准推进器" : "1    制造" + std::string(part.name),
           GLFW_KEY_1, !lack);
    if (stage == 4)
        button(x + 265, y + 459, 224, 42, "2    加力型    +15 L 机电", GLFW_KEY_2, !needCell);
    else
        text("每地球时补充 1 枚电芯，最多储存 4 枚。", x + 287, y + 480, 14, faint);
    button(x + 761, y + 459, 158, 42, "E    离开", GLFW_KEY_E);
}
void Hud::drawTitle(const Game& g, const Display& ui) {
    // Fade one edge of the live shoreline instead of loading a menu background.
    double fadeWidth = std::min(780., width * .68);
    auto tint = [&](int i, bool top) {
        double v = i / 24.;
        double a = 1. - smooth((v - .21) / .79);
        return Point(float(fadeWidth * v), top ? 0.f : float(height), -1, 0, fade(solid, float(.978 * a)));
    };
    for (int i = 0; i < 24; ++i) {
        Point p = tint(i, true), q = tint(i + 1, true), r = tint(i + 1, false), s = tint(i, false);
        points.insert(points.end(), {p, q, r, r, s, p});
    }
    double x = std::clamp(width * .072, 52., 140.);
    double y = height * .5 - 279.;
    tile(x, y, 3, 18, gold);
    text("U N I V E R S E", x + 16, y + 8, 15, white);
    tile(x - 7., y + 32., 196., 95., white, 0., 1. - dv * 3.6f, du * 7.4f, dv * 3.6f);
    text("F A R    T I D E", x + 2, y + 149, 18, aqua);
    auto row = [&](int i, const char* caption, const char* key, int code) {
        double yy = y + 186 + i * 50.;
        bool over = hotspot(x - 3, yy, 310, 46, code);
        if (over || i == 0) {
            tile(x - 3, yy, 310, 46, over ? Color{.062, .325, .346, .965} : Color{.063, .227, .25, .91});
            tile(x - 3, yy, 3, 46, aqua);
        } else {
            tile(x - 3, yy, 310, 46, fade(solid, .24));
            tile(x - 3, yy + 45, 310, 1, fade(lineColor, .74));
        }
        text(caption, x + 16, yy + 22, 17, i == 0 || over ? aqua : white);
        text(key, x + 286, yy + 22, 14, over || i == 0 ? aqua : faint, 1.);
    };
    row(0, ui.hasSave ? "继续航程" : "在昼岸醒来", "Enter", GLFW_KEY_ENTER);
    row(1, "分级发射", "F7", GLFW_KEY_F7);
    row(2, "轨道试飞", "F6", GLFW_KEY_F6);
    row(3, "打印与装配", "F12", GLFW_KEY_F12);
    row(4, "虫洞与潮汐", "F10", GLFW_KEY_F10);
    row(5, "操作与设置", "F1", GLFW_KEY_F1);
    row(6, "退出游戏", "Q", GLFW_KEY_Q);
    if (ui.hasSave) {
        const char* place = g.entering()    ? "大气再入"
                            : g.powered()   ? "分级发射"
                            : g.transit()   ? "虫洞内部"
                            : g.deep()      ? "深空"
                            : g.orbit()     ? "近轨"
                            : g.system == 1 ? "夜海"
                            : g.system == 2 ? "赤原"
                            : g.alpine      ? "雪岭"
                                            : "昼岸港";
        text(std::string("上次停留   ") + place + "     /     " + elapsed(g.proper), x, y + 554, 14, faint);
    } else
        text("试验、试飞和演示均独立运行", x, y + 554, 14, faint);
    tile(width - 253, height - 66, 222, 32, ink);
    text("卡冈图雅    /    夜海  01", width - 50, height - 50, 14, white, 1.);
}
void Hud::drawPause(const Display& ui) {
    double x = width * .5 - 489, y = height * .5 - 301;
    tile(0, 0, width, height, fade(solid, .65));
    tile(x, y, 978, 602, solid);
    tile(x + 27, y + 29, 3, 41, aqua);
    text("远 潮", x + 46, y + 46, 32, white);
    text("UNIVERSE     /     FAR TIDE", x + 171, y + 50, 14, aqua);
    text(ui.trial ? "试飞暂停   /   不写入进度" : "游戏暂停", x + 944, y + 50, 15, gold, 1.);
    tile(x + 27, y + 97, 924, 1, lineColor);
    tile(x + 314, y + 122, 1, 446, lineColor);
    if (ui.reset) {
        text("开始新游戏", x + 342, y + 225, 26, white);
        text("当前存档将备份，随后从昼岸港重新开始。", x + 342, y + 280, 18, faint);
        button(x + 342, y + 369, 218, 48, "Esc    取消", GLFW_KEY_ESCAPE, true);
        button(x + 570, y + 369, 218, 48, "N    确认新游戏", GLFW_KEY_N);
        return;
    }
    auto menu = [&](int i, const std::string& choice, int k) {
        button(x + 27, y + 124 + 53 * i, 260, 45, choice, k, i == 0);
    };
    menu(0, ui.title ? "Esc     返回主菜单" : "Esc     继续", GLFW_KEY_ESCAPE);
    menu(1, ui.trial ? "F6     返回原进度" : "F6     轨道试飞", GLFW_KEY_F6);
    menu(2,
         "F4     画质    " + std::string(ui.automatic      ? "自动"
                                         : ui.quality == 2 ? "高"
                                         : ui.quality == 1 ? "均衡"
                                                           : "节能"),
         GLFW_KEY_F4);
    menu(3, ui.muted ? "F8     音效    关" : "F8     音效    开", GLFW_KEY_F8);
    menu(4, "F11     切换全屏", GLFW_KEY_F11);
    if (!ui.trial)
        menu(5, "F10     虫洞与潮汐演示", GLFW_KEY_F10);
    if (!ui.trial)
        menu(6, "N     新游戏", GLFW_KEY_N);
    menu(7, ui.trial || ui.title ? "Q     退出游戏" : "Q     保存并退出", GLFW_KEY_Q);
    text("走出昼岸港", x + 343, y + 137, 22, white);
    text("人类消失后，港区仍在运转。造一艘船，带回虫洞另一端的时间记录。", x + 343, y + 178, 15, faint);
    struct Hint {
        const char *name, *commands;
    };
    const Hint guide[] = {
        {"地面", "WASD 移动   Shift 冲刺   空格跳跃   Tab 视角   P 雪岭"},
        {"制造", "I 打印与装配   E 拆解与交互    K 采集   X 回收   B 补能"},
        {"遥控", "C 无人车    V 无人机    空格上升或刹车    Ctrl 下降"},
        {"地表地图", "M 打开    Tab 切换    G 世界地图    H 发射测绘卫星"},
        {"夜海", "Y 看大浪    测绘后 M 再按 G 看潮汐    R 紧急回收"},
        {"近轨", "Tab 驾驶舱    O 变轨    W/S 油门    空格切断    Z 姿态    J 巡航"},
        {"深空", "M 星图    G 地月系    F 领航    X 后视    T 快进    R 返航"},
        {"显示与存档", "F2 隐藏界面    F3 性能    F5 保存    F9 读取"},
    };
    for (int i = 0; i < 8; ++i) {
        double yy = y + 225 + i * 38;
        text(guide[i].name, x + 343, yy, 15, aqua);
        text(guide[i].commands, x + 461, yy, 15, white);
    }
    tile(x + 343, y + 523, 604, 1, lineColor);
    text("L 训练港区机器人     F7 导出梯度     仅在本机运行，默认关闭", x + 343, y + 552, 14, faint);
}
void Hud::drawMap(const Game& g, const Catalog& c, const Display& d) {
    if (d.planning)
        drawTransfer(g, d);
    else
        drawAtlas(g, c, d);
}
void Hud::render(const Game& g, const Catalog& cat, const Display& ui, const Stats& stats, int w, int h) {
    panelState = &ui;
    ui.actions.clear();
    if (ui.hidden && !ui.hangar.active && !ui.curve.active && !g.atPanel() && !ui.printer.active && !ui.title &&
        !ui.paused && !ui.map && !g.factory)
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
        drawFabricator(g);
    else if (g.atPanel())
        drawConsole(g, ui);
    else
        drawPlay(g, View(g, w, h), ui, stats);
    flush();
}
void Hud::drawStartup(int w, int h, int stage, double now) {
    scale = std::min(h / 720., w / 1160.);
    width = w / scale;
    height = h / scale;
    points.clear();
    double x = width * .5, y = height * .49;
    tile(0., 0., width, height, Color{.013, .035, .061, 1.});
    Random seed{807413};
    for (int i = 0; i < 240; ++i) {
        double px = seed.next() * width, py = seed.next() * height;
        double glow = seed.next();
        if (std::abs(px - x) < 315 && std::abs(py - y) < 231)
            continue;
        double q = 2. + glow * 3.9;
        tile(px, py, q, q, fade(faint, .22 + .45 * glow), -.9f, 0, .8f, 1.);
    }
    tile(x - 286, y - 171, 572, 1, lineColor);
    tile(x - 286, y - 171, 54, 2, aqua);
    text("UNIVERSE", x - 286, y - 201, 15, faint);
    text("SOL   /   03", x + 286, y - 201, 14, faint, 1.);
    // Four orbits all share one focus. The changing dot positions also
    // make pending driver compilation distinguishable from a frozen window.
    double cx = x - 132., cy = y - 19.;
    for (int k = 0; k < 4; ++k) {
        double r = 54. + k * 29.;
        auto path = [=](double theta) {
            double u = std::cos(theta) * r, v = std::sin(theta) * r * .54;
            return V(cx + .913 * u + .408 * v, cy - .408 * u + .913 * v, 0.);
        };
        auto p = path(0);
        for (int i = 1; i <= 112; ++i) {
            V q = path(i * pi / 56.);
            line(p.x, p.y, q.x, q.y, 1, fade(aqua, .21 + .11 * k));
            p = q;
        }
        auto q = path((now * .75 + 2.93 * k) / (1. + k * .3));
        dot(q.x, q.y, 3. + k * .85, k == 2 ? gold : white, 18);
    }
    for (int i = 9; i >= 1; --i)
        dot(cx, cy, i * 4., fade(gold, .064), 44);
    dot(cx, cy, 15, gold, 42);
    text("远 潮", x + 57, y - 47, 50, white);
    text("F A R     T I D E", x + 59, y + 17, 17, aqua);
    static const char* status[] = {
        "连接地面终端",       "读取恒星目录",         "生成山脉和海岸", "载入地球与雪地材质",
        "计算星光与引力透镜", "编译天空和海面着色器", "准备轨道地图",   "导航就绪"};
    text(status[std::clamp(stage, 0, 7)], x - 285, y + 144, 15, faint);
    text(fmt("%02d   /   08", stage + 1), x + 285, y + 144, 14, aqua, 1.);
    for (int i = 0; i < 8; ++i)
        tile(x - 286 + 72. * i, y + 173., 68, 3, i <= stage ? aqua : lineColor);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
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
