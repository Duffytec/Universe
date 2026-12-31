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
void Hud::drawCompass(const Game& g, const View& v, bool regional) {
    double x = width * .5;
    double d = azimuth(v.z);
    if (!g.orbit() && !g.system && !g.onRock())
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
void Hud::clockPanel(const Game& g, const Display& ui) {
    const double delta = g.earth - g.proper;
    bool drift = std::abs(delta) >= .05 || std::abs(g.ratio() - 1.) >= .0005;
    const bool ship = g.orbit() || g.phase == Phase::Descending || g.phase == Phase::Climbing;
    if (!ui.expanded() && !drift)
        return;
    if (!ui.expanded() && !ship && g.system != 1)
        return;
    // A ground vehicle owns the upper right for control handover. When
    // piloting a drone on Night Sea, keep the two clocks below the battery.
    if (!ship && g.mode == Mode::Car)
        return;
    if (g.system == 0 && !ship && !g.onRock()) {
        int minutes = int(std::fmod(g.earth + (31.5 + g.location().lon * 12. / pi) * 3600., 86400.) / 60.);
        double y = g.mode == Mode::Drone || g.sailing() ? 111. : 55.;
        ribbon(Symbol::Time, fmt("%02d:%02d", minutes / 60, minutes % 60), "当地时间", width - 34., y, ice,
               true);
        return;
    }
    const double x = width - 34.;
    double y = g.mode == Mode::Drone || g.sailing() ? 106. : 36.;
    const double scale = g.ratio();
    if (!drift) {
        if (ui.expanded())
            ribbon(Symbol::Time, watch(g.proper), "自身时", x, y + 11, ice, true);
        return;
    }
    haze(x - 82., y + 27., 232., 112., .94);
    for (int i = 0; i < 2; i++) {
        auto col = i ? ice : white;
        label(i ? "自身时" : "地球时", x - 124., y + 23. * i, 13.2, col, 1.);
        label(watch(i ? g.proper : g.earth), x, y + 23. * i, 16.5, col, 1.);
    }
    auto diff = std::abs(delta) >= 86400. ? fmt("%+.2f d", delta / 86400.) : fmt("%+.1f s", delta);
    auto t = std::abs(scale - 1.) < .0005 ? diff : fmt("%.3f ×    ", scale) + diff;
    label(t, x, y + 48., 13.8, amber, 1.);
}

void Hud::drawDeck(const Game& g, const View& v, const Display& ui, bool regional) {
    const bool flight = g.orbit() || g.mode == Mode::Ship;
    const bool heading = flight || g.mode == Mode::Drone || g.sailing() || ui.expanded() ||
                         (g.mode == Mode::Foot && g.system == 2 && g.survey < 3);
    if (flight)
        edgeLights(93., g.deep() ? 176 : 157);
    else if (heading)
        haze(width * .5, 17., 452., 103., .83);
    if (heading)
        drawCompass(g, v, regional);
    clockPanel(g, ui);
    notification(g, heading ? 91. : 43.);
    if (ui.expanded() && ui.trial && !flight)
        label("F6   退出练习", width * .5, height - 72., 13.2, amber, .5);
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
// Distinct scales make all four engine ranges readable. The moving tick
// follows actual speed. Selection only sets the limit for future thrust.
void Hud::drawDrive(const Game& g, const View& v, const std::string& distance, bool detail) {
    double x = width * .5, b = height - 78;
    auto& d = g.drive;
    bool above = g.velocity > d.top() + .01;
    double shift = g.skyShift(v.z);
    text(fmt(g.beta() < .01 ? "%.5f c" : "%.3f c", g.beta()), 35, b - 33, 28, white);
    text(fmt(g.system == 1 ? "相对圆轨道  %.1f km/s" : "%.1f km/s", g.velocity), 35, b + 2,
         g.system == 1 ? 15. : 18., ice);
    if (detail || g.beta() > .01)
        text(fmt("洛伦兹因子   %.3f", gammaOf(g.beta())), 35, b + 40, 14, muted);
    if (detail || std::abs(shift - 1.) > .001)
        text(fmt("视线频移   %.3f", shift), 193, b + 40, 14, shift < .999 ? amber : ice);
    text(g.cruiseName(), width - 35, b - 31, 21, white, 1.);
    text(distance, width - 35, b + 1, 18, amber, 1.);
    if (detail)
        text(g.autoNav ? "F 取消领航     T 加速航程     M 星图" : "W/S 调速    空格制动    F 领航    M 星图",
             width - 35, b + 39, 14, white, 1.);
    const char* state = g.drive.command < 0. ? "制动" : g.drive.command > 0. ? "加速" : "惯性";
    text(Drive::names[d.gear], x - 205, b - 32, 21, ice);
    text(Drive::marks[d.gear], x - 122, b - 31, 16, above ? amber : white);
    text(fmt("%s    %s", g.autoNav ? "领航" : "手控", state), x + 90, b - 31, 15, white, 1.);
    if (detail || d.active > 1.)
        text(fmt("T    %.0f ×", d.active), x + 206, b - 31, 15, d.active > 1 ? amber : muted, 1.);
    if (!g.autoNav) {
        const auto lead = g.lead();
        // Moving-target corrections use a diamond. Keep the amber brackets
        // for the line of sight to the body at the current epoch.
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
        bool braking = lead.brake > .01 || alert || detail;
        bool plan = braking || lead.obstacle >= 0 || lead.closing;
        if (plan)
            shadeEdge(width, 106., -330., detail ? 114. : 76., fade(night, .7), fade(night, 0.));
        if (braking) {
            text(detail ? "空格   制动距离" : "制动距离", p, 131., 14., alert ? alarm : white);
            text(range(lead.brake), r, 131., 16., alert ? alarm : ice, 1.);
        }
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
        } else if (plan) {
            text("接近速度", p, 162., 14., muted);
            text(fmt("%+.2f km/s", lead.radial), r, 162., 15., white, 1.);
        }
        if (detail) {
            tile(p, 182., r - p, 1., rule);
            text(g.flight.hold == 6   ? "Z   手动航向"
                 : lead.obstacle >= 0 ? "Z   对准绕行点"
                                      : "Z   对准交会点",
                 p, 204., 14., g.flight.hold == 6 ? ice : white);
            text("Ctrl   修正", r, 204., 14., ice, 1.);
        }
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
        text(fmt("轨道半径   %.4f M", o.radius), 35., y, 15., o.radius < stableOrbit ? amber : ice);
        text(fmt("径向    %+.2f km/s", radial), 35., y + 26., 14., white);
        text(fmt("零角动量系   %.4f c", length(o.stationary(g.cruiseVector)) / lightSpeed), 35., y + 52., 14.,
             white);
        if (g.focus == 9) {
            text(fmt("目标   %.2f M   %s", rings[d.ring], rings[d.ring] < stableOrbit ? "不稳定" : ""), 35.,
                 y + 81., 15., rings[d.ring] < stableOrbit ? amber : ice);
            if (detail)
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
    if (above || detail)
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
