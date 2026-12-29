#include "Palette.h"
#include "RangeDeck.h"
#include <cstdio>

namespace tide {
namespace {
using namespace palette;
template <class... A> std::string fmt(const char* s, A... a) {
    char buf[224];
    std::snprintf(buf, sizeof buf, s, a...);
    return buf;
}
std::string watch(double t) {
    int64_t s = int64_t(std::max(0., t));
    if (s >= 8640000)
        return fmt("%lld d  %02d:%02d", static_cast<long long>(s / 86400), int(s / 3600 % 24),
                   int(s / 60 % 60));
    return fmt("%02lld:%02d:%02d", static_cast<long long>(s / 3600), int(s / 60 % 60), int(s % 60));
}
} // namespace
using namespace palette;
void Hud::edgeLights(double hi, double lo) {
    // Keep the optical axis and most of the image free of any overlay.
    auto clear = fade(night, 0.);
    shadeEdge(0, 0, width, hi, fade(night, .87), clear, true);
    shadeEdge(0, height - lo, width, lo, clear, fade(night, .96), true);
}
void Hud::drawClock(const Game& g) {
    double tx = width - 35;
    double delta = g.earth - g.proper;
    for (int i = 0; i < 2; i++) {
        double y = 35 + i * 27;
        auto c = i ? ice : white;
        tile(tx - 193, y - 5, 2, 12, c);
        text(i ? "自身时" : "地球时", tx - 179, y, 13.5, white);
        text(watch(i ? g.proper : g.earth), tx, y, 19, c, 1.);
    }
    if (g.system || g.trips || g.deep() || delta >= .1) {
        auto line = std::abs(delta) >= 86400. ? fmt("%.3f ×     %+.2f d", g.ratio(), delta / 86400.)
                                              : fmt("%.3f ×     %+.1f s", g.ratio(), delta);
        text(line, tx, 89, 14, amber, 1.);
    }
}
void Hud::drawCompass(const Game& g, const View& v, bool regional) {
    double x = width * .5;
    double d = azimuth(v.z);
    if (!g.orbit() && !g.system && !g.onMoon())
        d -= g.alpine ? gridNorth(valleyOrigin() + v.pos) : regional ? gridNorth(v.pos) : gridAngle;
    double deg = fmod(d * 180. / pi + 1080., 360.);
    // Azimuth graduations scroll beneath a fixed line of sight.
    for (int i = -9; i <= 9; ++i) {
        int id = int(floor(deg / 5.)) + i;
        double q = id * 5. - deg;
        if (std::abs(q) >= 44.)
            continue;
        double xx = x + q * 4.6;
        double k = saturate((44. - std::abs(q)) / 18.);
        int a = (id * 5 + 720) % 360;
        bool major = a % 15 == 0;
        tile(xx, major ? 41 : 44, 1, major ? 10 : 5, fade(white, k * (major ? .95 : .6)));
        if (major) {
            constexpr const char* card[] = {"N", "E", "S", "W"};
            auto s = a % 90 || g.orbit() ? fmt("%03d", a) : std::string(card[a / 90]);
            text(s, xx, 30, 13.5, fade(a % 90 ? white : ice, k), .5);
        }
    }
    line(x - 4, 57, x, 52, 1.8, amber);
    line(x + 4, 57, x, 52, 1.8, amber);
    tile(x - .78, 56, 1.56, 5, amber);
}
void Hud::drawDeck(const Game& g, const View& v, const Display& ui, bool regional) {
    bool space = g.orbit();
    edgeLights(151, g.deep() ? 204 : 178);
    if (g.phase == Phase::Ground) {
        // A second falloff makes the gauges legible against white snow.
        shadeEdge(0, height - 148, width, 128, fade(night, 0.), fade(night, .43), true);
        tile(0, height - 20, width, 20, fade(night, .43));
    }
    double x = width * .5;
    auto tint = g.system ? amber : ice;
    marker(42, 38, 10, tint);
    const char* site = g.deep()         ? (g.system == 2 ? "比邻星   /   巡航"
                                           : g.system    ? "回声   /   巡航"
                                                         : "太阳系   /   巡航")
                       : g.alpine       ? "地球   /   雪岭"
                       : g.flight.lunar ? "月球   /   环月"
                       : g.toEarth()    ? "地月   /   返航"
                       : g.toMoon()     ? "地月   /   转移"
                       : space          ? (g.system == 2 ? "比邻星 b   /   轨道"
                                           : g.system    ? "夜海   /   轨道"
                                                         : "地球   /   轨道")
                                        : (g.system == 2 ? "比邻星 b   /   赤原"
                                           : g.system    ? "回声   /   夜海"
                                           : regional    ? "地球   /   地表勘探"
                                                         : "地球   /   昼岸港");
    std::string place =
        regional && !space && !g.site() && g.streaming() ? regionLabel(g.active().pos) : std::string{};
    if (regional && !space && !g.site())
        if (int id = RangeDeck::near(g.active().pos, 230.))
            place = std::string(spaceport(id).name) + "发射场";
    if (place.empty())
        text(site, 67, 36, 20, white);
    else
        text("地球   /   " + place, 67, 36, place.size() > 16 ? 15. : 20., white);
    std::string local;
    if (!space && !g.system) {
        bool solar = regional && flat(g.active().pos, initial) > 25000.;
        double offset = solar ? g.location().lon * (12. / pi) : 8.;
        int minutes = int(std::fmod(g.earth + (31.5 + offset) * 3600., 86400.) / 60.);
        local = fmt(solar ? "平太阳时  %02d:%02d" : "当地  %02d:%02d", minutes / 60, minutes % 60);
    } else
        local = g.system == 2    ? "PROX   b"
                : g.system       ? "ECHO   09"
                : g.flight.lunar ? "L  月面下降"
                                 : "SOL   03";
    text(local, 67, 65, 14, tint);
    if (ui.trial)
        text("F6   返回原进度", 87 + measure(local, 14), 65, 13.5, amber);
    else if (!space && !g.system && g.mode == Mode::Foot)
        text("T   快进", 87 + measure(local, 14), 65, 13.5, white);
    drawClock(g);
    drawCompass(g, v, regional);
    if (g.toastTime > 0.) {
        double size = std::min(15.5, (width - 570.) / std::max(.1, measure(g.message, 1)));
        double span = measure(g.message, size) * .5 + 16;
        auto c = fade(night, .78);
        tile(x - span, 75, span * 2, 34, c);
        for (int dir : {-1, 1})
            shadeEdge(x + span * dir, 75, 56. * dir, 34, c, fade(c, 0));
        text(g.message, x, 91, size, white, .5);
    }
}
void Hud::dial(double x, double y, double r, double level, Color c) {
    // Partial dial. Only the lit part denotes a reading.
    double start = pi * .75, span = pi * 1.5;
    level = saturate(level);
    for (int i = 0; i < 72; i++) {
        double p = start + i * span / 72., q = start + (i + 1) * span / 72.;
        auto selected = i + .5 <= 72 * level;
        line(x + cos(p) * r, y + sin(p) * r, x + cos(q) * r, y + sin(q) * r, selected ? 2.8 : 1.5,
             selected ? c : fade(white, .38));
        if (i % 9 == 0 || i == 71) {
            double a = i == 71 ? q : p;
            line(x + cos(a) * (r - 6), y + sin(a) * (r - 6), x + cos(a) * (r - 3), y + sin(a) * (r - 3), 1.1,
                 fade(white, .7));
        }
    }
    double p = start + level * span;
    dot(x + r * cos(p), y + r * sin(p), 2.92, c, 12);
}
void Hud::groundGauge(const Game& g, const View& v) {
    const bool car = g.mode == Mode::Car, drone = g.mode == Mode::Drone, foot = g.mode == Mode::Foot;
    const bool water = foot && g.swim.wet > .32, ski = foot && g.ski.on;
    const bool charge = drone || (foot && !water && !ski);
    double b = height - 68., x = width * .5;
    double speed = car     ? fabs(g.velocity) * 3.6
                   : drone ? length(g.quad.velocity)
                   : ski   ? length(g.ski.v) * 3.6
                   : water ? length(g.swim.v)
                           : fabs(g.velocity);
    double pct = water   ? g.swim.air / 36.
                 : drone ? g.droneCharge * .01
                 : foot  ? g.charge * .01
                 : car   ? hypot(g.lateralG, g.longG)
                         : speed / (g.boost ? 110. : 72.);
    Color c = (foot || drone) && pct < .18 ? alarm : ice;
    dial(73, b, 40, pct, c);
    auto digits = car             ? fmt("%.2f", pct)
                  : water         ? fmt("%.0f", g.swim.air)
                  : charge || ski ? fmt("%.0f", 100 * pct)
                                  : fmt("%.0f", speed);
    text(digits, 73, b - 4, 23, white, .5);
    text(water ? "氧气 s" : foot || drone ? "%" : car ? "g" : "km/s", 73, b + 19, 12.5, c, .5);
    double a = 136.;
    if (car) {
        text(g.luna.landed ? "月球车" : g.work.pilot ? "勘探车" : g.coachName(), a, b - 29, 17, white);
        bool six = g.luna.landed || g.work.pilot;
        auto& d = g.motion;
        double fx = a + 145.;
        auto accent = !d.assist ? muted : d.intervention > 0. ? amber : ice;
        tile(fx - 1., b - 22., 2., 39., fade(white, .23));
        for (int i = 0; i < (six ? 6 : 4); ++i) {
            const auto& t = d.tyres[i];
            double side = (i & 1) ? 1. : -1.;
            double row = b - 4. + (i < 2 ? -18. : i < 4 ? 18. : 0.);
            if (side < 0)
                tile(fx - 13., row, 26., 1.2, fade(white, .34));
            double mid = fx + side * 15.;
            double ratio = std::clamp(std::abs(t.slip) * 4.6, 0., 1.);
            V delta{sin(t.steer) * 6.8, -cos(t.steer) * 6.8, 0.};
            line(mid - delta.x, row - delta.y, mid + delta.x, row + delta.y, 6., fade(white, .34));
            if (t.normal > 1.) {
                auto heat = ratio > .83 ? alarm : ratio > .39 ? amber : ice;
                line(mid, row, mid + delta.x * ratio * (t.slip < 0 ? -1. : 1.),
                     row + delta.y * ratio * (t.slip < 0 ? -1. : 1.), 4., heat);
            }
        }
        text(d.assist ? d.intervention > 0. ? "防滑介入" : "TCS  ABS" : "辅助关闭", fx, b + 30., 12.5, accent,
             .5);
        text(fmt("a   %+.1f m/s²", g.motion.accel), a, b, 15, ice);
        text(fmt("j    %+.1f m/s³", g.motion.jerk), a, b + 25, 15, white);
        double yy = !v.exterior ? height * .799 : b;
        if (!v.exterior) {
            shadeEdge(x - 152, yy - 40, 152, 76, fade(night, 0.), glass);
            shadeEdge(x, yy - 40, 152, 76, glass, fade(night, 0.));
        }
        text(g.velocity < -.1 ? "R" : g.velocity > .1 ? "D" : "P", x - 91, yy - 4, 22, amber, .5);
        text(fmt("%.1f", speed), x - 29, yy - 8, 30, white, .5);
        text("km/h", x + 23, yy - 4, 14, ice, .5);
        // The dot is the signed lateral/longitudinal acceleration, in g.
        double dx = x + 84;
        circle(dx, yy, 26, fade(white, .57));
        tile(dx - 26, yy, 52, 1, fade(white, .36));
        tile(dx, yy - 26, 1, 52, fade(white, .36));
        double scale = 25 / std::max(1., hypot(g.lateralG, g.longG));
        dot(dx + g.lateralG * scale, yy - g.longG * scale, 3.5, ice);
        text(fmt("%+.2f g", g.lateralG), dx + 37, yy, 13.5, white);
        tile(x - 101, yy + 16, 152, 1.5, fade(white, .32));
        double drive = std::clamp(g.motion.drive * (g.velocity < -.1 ? -1. : 1.) / 9.64, -1., 1.);
        tile(x - 25, yy + 15, 76. * drive, 3, drive < 0 ? amber : ice);
        tile(x - 25, yy + 12, 1.2, 9, white);
    } else if (drone) {
        text(fmt("Z    %s", Quad::label(g.quad.mode)), a, b - 29, 17, white);
        text(fmt("%.1f m/s", speed), a, b, 19, ice);
        text(fmt("爬升   %+.1f m/s", g.quad.velocity.y), a, b + 26, 14.5, white);
    } else if (ski || water) {
        text(ski ? "双板滑行" : g.swim.depth > 1.69 ? "潜水" : "游泳", a, b - 29, 16, white);
        text(fmt(ski ? "%.1f km/h" : "%.1f m/s", speed), a, b, 20, ice);
        text(ski ? fmt("坡度   %.1f°", -g.ski.pitch * 180. / pi) : fmt("升沉   %+.1f m/s", g.swim.v.y), a,
             b + 26, 14.5, white);
    } else if (foot) {
        text("生命维持", a, b - 29, 15.5, white);
        const double stock = g.work.store.mass();
        text(stock >= 1000. ? fmt("库存   %.2f t", stock * .001) : fmt("库存   %.1f kg", stock), a, b, 17,
             white);
        text("I    打印装配", a, b + 27, 14, ice);
    } else {
        text("巡航飞船", a, b - 18, 16, white);
        text("姿态稳定", a, b + 13, 15, ice);
        text(fmt("高度    %05.0f  m", g.ship.pos.y), x, b, 18, ice, .5);
    }
}

// Distinct scales make all four engine ranges readable. The moving tick
// follows actual speed. Selection only sets the limit for future thrust.
void Hud::drawDrive(const Game& g, const View& v, const std::string& distance) {
    double x = width * .5, b = height - 78;
    auto& d = g.drive;
    bool above = g.velocity > d.top() + .01;
    double shift = g.skyShift(v.z);
    text(fmt(g.beta() < .01 ? "%.5f c" : "%.3f c", g.beta()), 35, b - 33, 28, white);
    text(fmt(g.system == 1 ? "相对圆轨道  %.1f km/s" : "%.1f km/s", g.velocity), 35, b + 2,
         g.system == 1 ? 15. : 18., ice);
    text(fmt("洛伦兹因子   %.3f", gammaOf(g.beta())), 35, b + 40, 14, muted);
    text(fmt("视线频移   %.3f", shift), 193, b + 40, 14, shift < .999 ? amber : ice);
    text(g.cruiseName(), width - 35, b - 31, 21, white, 1.);
    text(distance, width - 35, b + 1, 18, amber, 1.);
    text(g.autoNav ? "F 取消领航     T 加速航程     M 星图" : "W/S 调速    空格制动    F 领航    M 星图",
         width - 35, b + 39, 14, white, 1.);
    const char* state = g.drive.command < 0. ? "制动" : g.drive.command > 0. ? "加速" : "惯性";
    text(Drive::names[d.gear], x - 205, b - 32, 21, ice);
    text(Drive::marks[d.gear], x - 122, b - 31, 16, above ? amber : white);
    text(fmt("%s    %s", g.autoNav ? "领航" : "手控", state), x + 90, b - 31, 15, white, 1.);
    text(fmt("T    %.0f ×", d.active), x + 206, b - 31, 15, d.active > 1 ? amber : muted, 1.);
    if (!g.autoNav) {
        const auto lead = g.lead();
        // Moving-target corrections use a diamond. Keep the amber brackets
        // for the line of sight to the body at the current epoch.
        shadeEdge(width, 106., -330., 114., fade(night, .58), fade(night, 0.));
        const double r = width - 35., p = r - 222.;
        auto range = [](double km) {
            if (km > 5.e6)
                return fmt("%.4f AU", km / au);
            if (km > 1.e5)
                return fmt("%.2f 万 km", km * 1.e-4);
            return km < 1. ? fmt("%.0f m", km * 1000.) : km < 100. ? fmt("%.1f km", km) : fmt("%.0f km", km);
        };
        const bool alert = lead.radial > 0. && lead.brake > 0. && lead.brake * 1.18 > lead.travel;
        auto aim = sourceRay(lead.aim, g.course() * (-g.beta()));
        double u, h;
        if (v.project(v.pos + aim * 100., u, h) && fabs(u) < .86 && fabs(h) < .60) {
            double xx = x + x * u, yy = height * .5 * (1. - h);
            diamond(xx, yy, 6., g.flight.hold == 6 ? ice : violet);
        }
        text("空格   制动距离", p, 131., 14., alert ? alarm : white);
        text(range(lead.brake), r, 131., 16., alert ? alarm : ice, 1.);
        if (lead.obstacle >= 0) {
            double angle = acos(std::clamp(g.vessel().turn({0., 0., -1.}).Dot(lead.aim), -1., 1.)) * 180. / pi;
            text(std::string(bodies[lead.obstacle].name) + "遮挡", p, 162., 14., amber);
            text(angle > 1. ? fmt("绕行   %.1f°", angle) : "已对准绕行点", r, 162., 15.,
                 angle > 1. ? amber : ice, 1.);
        } else if (lead.closing && lead.time > 0.) {
            bool hit = lead.miss < lead.radius;
            const bool portal = d.gateTarget;
            auto tint = hit ? (portal ? ice : amber) : muted;
            text(hit ? (portal ? "预计入洞" : "轨迹相交") : "预计错距", p, 162., 14., tint);
            text(range(lead.miss), r, 162., 16., tint, 1.);
        } else {
            text("接近速度", p, 162., 14., muted);
            text(fmt("%+.2f km/s", lead.radial), r, 162., 15., white, 1.);
        }
        tile(p, 182., r - p, 1., rule);
        text(g.flight.hold == 6   ? "Z   手动航向"
             : lead.obstacle >= 0 ? "Z   对准绕行点"
                                  : "Z   对准交会点",
             p, 204., 14., g.flight.hold == 6 ? ice : white);
        text("Ctrl   修正", r, 204., 14., ice, 1.);
        auto orbit = g.localOrbit();
        if (orbit.status == Game::LocalOrbit::Ready) {
            auto e = elements(orbit.p, gravityKm(orbit.primary));
            bool safe = e.closed && e.low >= bodies[home(orbit.primary)].radiusKm + safeHeight(orbit.primary);
            std::string mode = safe ? "已闭合" : e.closed ? "低近点" : "逃逸";
            text(std::string(bodies[home(orbit.primary)].name) + "   /   " + mode, 35., 115., 15.,
                 safe ? ice : amber);
            text("O   接入轨道", 35., 144., 16., white);
            text(fmt("%.3f km/s", length(orbit.p.v)), 270., 144., 16., ice, 1.);
            tile(35., 165., 235., 1., rule);
        }
    }
    if (g.system == 1) {
        auto o = EchoObserver(g.cruisePos);
        double radial = o.coordinate(g.cruiseVector).Dot(o.normal);
        double y = g.localOrbit().status == Game::LocalOrbit::Ready && !g.autoNav ? 198. : 124.;
        text(fmt("轨道半径   %.4f M", o.radius), 35., y, 15., o.radius < 6. ? amber : ice);
        text(fmt("径向    %+.2f km/s", radial), 35., y + 26., 14., white);
        text(fmt("当地静止系   %.4f c", length(o.stationary(g.cruiseVector)) / lightSpeed), 35., y + 52., 14.,
             white);
        if (g.focus == 9) {
            text(fmt("目标   %.2f M   %s", rings[d.ring], rings[d.ring] < 6. ? "不稳定" : ""), 35., y + 81.,
                 15., rings[d.ring] < 6. ? amber : ice);
            text("PgUp / PgDn     调半径", 35., y + 108., 13.5, muted);
        }
    }
    double vMark = 0.;
    for (int k = 0; k < 4; ++k) {
        double a = x - 206 + k * 104;
        double low = k > 0 ? Drive::limit[k - 1] : 0.;
        double pct = saturate((g.velocity - low) / (Drive::limit[k] - low));
        if (g.velocity >= low)
            vMark = k + pct;
        tile(a, b - 2, 100, 2, fade(white, .4));
        tile(a, b - 2, 100 * pct, 2, above ? amber : ice);
        for (int i = 0; i <= 10; ++i)
            tile(a + i * 10, b - (i == 0 || i == 10 ? 9 : 5), 1, i == 0 || i == 10 ? 9 : 4, fade(white, .62));
        bool on = k == d.gear;
        if (on)
            shadeEdge(a, b, 100, 27, fade(ice, .31), fade(ice, 0), true);
        text(fmt("%d    %s", k + 1, Drive::marks[k]), a + 50, b + 13, 13.5, on ? ice : muted, .5);
    }
    double px = x - 206 + vMark * 104 - 4 * (vMark - floor(vMark));
    if (vMark == 4)
        px -= 4.;
    tile(px - 1, b - 14, 2.3, 16, white);
    text(above           ? "高于当前档限速    S 减速或空格制动"
         : g.system == 1 ? "H 追踪黑洞    , . 倍速    R 返航"
         : g.system      ? ", . 倍速    R 返航    X 观测"
                         : "G 土星虫洞    , . 倍速    R 返航    X 观测",
         x, b + 44, 13.5, above ? amber : muted, .5);
    // A reticle and a velocity marker are distinct when drifting sideways.
    if (g.velocity > .001) {
        double u, h;
        if (v.project(v.pos + g.course() * 100., u, h) && fabs(u) < .88 && fabs(h) < .52) {
            double dx = x + x * u, yy = height * .5 * (1. - h);
            circle(dx, yy, 13.5, fade(ice, .86), 1.15, 32);
            for (int k : {1, -1})
                line(dx + 14 * k, yy, dx + 23 * k, yy, 1.3, ice);
            tile(dx - .6, yy - 22, 1.2, 8, ice);
        }
    }
}
} // namespace tide
