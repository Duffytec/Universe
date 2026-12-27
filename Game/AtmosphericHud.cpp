#include "Palette.h"
#include <cstdio>

namespace tide {
namespace {
template <class... A> std::string fmt(const char* s, A... a) {
    char b[192];
    std::snprintf(b, sizeof b, s, a...);
    return b;
}
std::string duration(double s) {
    int t = static_cast<int>(std::max(0., s));
    return fmt("%02d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
}
} // namespace
using namespace palette;

// Launch and entry share a fixed panel-free scan pattern. The reticle always
// refers to the aircraft, never to an independently orbiting chase camera.
void Hud::atmosphericDeck(const Game& g, const Display& ui) {
    bool start = g.powered();
    auto& a = g.descent;
    auto& l = g.launch;
    bool guiding = start ? l.guided : a.guide;
    double x = width * .5, b = height - 87.;
    double age = start ? l.age : a.age;
    auto stage = start              ? (l.running ? (l.level ? "二级" : "一级")
                                       : l.armed ? "点火待命"
                                                 : "待发")
                 : a.throttle > .01 ? "反推"
                 : a.canopy > 0.    ? "伞降"
                 : a.speed > 850.   ? "再入"
                                    : "减速";
    auto accent = guiding ? ice : amber;
    double speed = start ? (l.running ? l.activeWarp : Ascent::rate[l.warp]) : a.activeWarp;
    edgeLights(189., 242.);
    // Smooth local protection for characters on sunlit cloud and flame.
    auto protect = [&](double edge, double span, double y, double core, double ramp, double density) {
        auto vert = [&](double r, double f, double s) {
            points.emplace_back(float(edge + span * r), float(y + s), -1, 0,
                                fade(night, density * (1. - smooth((r - .51) / .49)) * f));
        };
        double sy[] = {-core - ramp, -core, core, core + ramp}, k[] = {0., 1., 1., 0.};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 9; ++j) {
                for (int c : {0, 1, 3, 0, 3, 2}) {
                    int id = i + (c / 2);
                    vert((j + c % 2) / 9., k[id], sy[id]);
                }
            }
    };
    protect(0., 458., height - 95., 116., 110., .61);
    protect(width, -515., height - 101., 145., 123., .72);
    protect(width, -490., 98., 110., 145., .54);
    if (!start || l.running)
        protect(0., 372., 90., 92., 133., .54);
    else
        protect(0., 435., height * .5, 150., 182., .68);
    marker(42, 38, 10, accent);
    text(stage, 67., 36., 22., white);
    text("T + " + duration(age), 87. + measure(stage, 22), 37., 17., ice);
    text(ui.trial ? "F6    返回原进度" : "地球   /   飞行", 67., 66., 14., ui.trial ? amber : muted);
    text(start ? l.mode() : a.guide ? "自动制导" : "手动", width - 126., 36., 18., accent, 1.);
    tile(width - 108., 28., 1., 18., rule);
    text(fmt("%.0f ×", speed), width - 35., 36., 20., speed > 1 ? amber : white, 1);
    text("T   快进     ,  .   倍速", width - 35., 65., 14., white, 1.);
    if (g.toastTime > 0. && !g.message.empty()) {
        double sz = std::min(16., (width - 600.) / std::max(.1, measure(g.message, 1.)));
        text(g.message, x, 39., sz, white, .5);
    }
    auto q = g.vessel();
    auto [up, pole, flow] = g.airAxes();
    V director{};
    if (start) {
        double pitch = l.turn.at(l.altitude()) * pi / 180.;
        director = up * sin(pitch) + l.along() * cos(pitch);
    }
    drawAttitude(98., b - 3., q, up, flow, pole, director, start && !guiding, 55.);
    double metres = start ? l.altitude() * 1000. : a.clearance;
    double vy = start ? 1000. * l.p.v.Dot(up) : -a.down;
    std::string altitude = metres >= 1000. ? fmt("%.2f", metres * .001) : fmt("%.1f", metres);
    text(start ? "海拔" : "离地", 177., b - 57., 14., muted);
    text(altitude, 175., b - 29., 29., white);
    text(metres >= 1000. ? "km" : "m", 184. + measure(altitude, 29.), b - 25., 15., ice);
    double v = start ? l.airSpeed : a.speed;
    text(fmt("%+.1f m/s", vy), 177., b + 5., 17.,
         (!start && vy < -5. && metres < 90.) || (start && vy < -35.) ? amber : ice);
    text(fmt(start && metres >= 120000. ? "对地    %.0f m/s" : "空速    %.0f m/s", v), 177., b + 36., 15.,
         white);
    double load = start ? l.acceleration : a.load;
    auto air = atmosphere(std::max(0., start ? metres : a.altitude));
    if (start && l.running)
        text(metres >= 120000.
                 ? fmt("惯性   %.0f m/s       %.2f g", length(l.p.v) * 1000., load)
                 : fmt("惯性   %.0f m/s     M %.2f     %.2f g", length(l.p.v) * 1000., v / air.sound, load),
             35., height - 190., 15., load > 6. ? amber : white);
    if (!start)
        text(fmt("M %.2f        %.2f g      峰值  %.2f g", v / air.sound, load, a.peakLoad), 35., height - 190.,
             15., load > 6. ? amber : white);
}

// A cut-now osculating orbit. Keep the actual angular positions and
// magnify only the few hundred km of altitude above the planet. Segments
// under the surface are deliberately absent. No propagation or allocation.
void Hud::insertionRing(const Ascent& l, const Apsides& e, double x, double y) {
    double earth = bodies[3].radiusKm;
    double scale = 25. / std::max(360., l.target);
    auto radial = [&](double km) { return 30. + std::min(35., std::max(0., km) * scale); };
    double low = e.low - earth, high = e.high - earth;
    bool safe = low >= safeHeight(0) && e.closed;
    dot(x, y, 30., fade(selected, .8), 64);
    circle(x, y, 30., fade(ice, .6), 1.25, 70);
    circle(x, y, radial(safeHeight(0)), fade(amber, .56), 1., 70);
    circle(x, y, radial(l.target), fade(ice, .50), 1., 80);
    text(safe ? "闭合" : "Pe", x, y - 8., 13., safe ? ice : white, .5);
    text(low < 0. ? "< 0" : low > 9999. ? "高轨" : fmt("%.0f", low), x, y + 9., 14., safe ? white : amber, .5);
    double r = length(l.p.r);
    V h = l.p.r.Cross(l.p.v);
    double p = h.Dot(h) / gravityKm(0);
    V u = l.p.r / r, v = unit(h.Cross(u));
    double er = e.eccentric.Dot(u), et = e.eccentric.Dot(v);
    if (p > 1.e-4) {
        // Sample near local position more densely, especially during the
        // steep first stage when the visible arc is only a few degrees wide.
        V prev{};
        bool visible = false;
        for (int i = -80; i <= 80; ++i) {
            double t = i / 80., phi = t * std::abs(t) * pi;
            double a = cos(phi), b = sin(phi), den = 1. + er * a + et * b;
            double km = den > 0. ? p / den - earth : -1.;
            if (km < 0.) {
                visible = false;
                continue;
            }
            double R = radial(km);
            V pt(x + R * b, y - R * a, 0.);
            if (visible)
                line(prev.x, prev.y, pt.x, pt.y, 1.85, km < safeHeight(0) ? amber : ice);
            prev = pt;
            visible = true;
        }
    }
    dot(x, y - radial(r - earth), 3.3, white, 14);
    text("Ap", x - 221., y - 24., 14., muted);
    text("Pe", x - 221., y + 4., 14., muted);
    text(!e.closed      ? "逃逸"
         : high > 9999. ? fmt("%.0f km", high)
                        : fmt("%.1f km", high),
         x - 84., y - 24., 16., white, 1.);
    text(low < 0. ? "地表以下" : fmt("%.1f km", low), x - 84., y + 4., 16., safe ? ice : amber, 1.);
    text(fmt("目标   %.0f km", l.target), x - 84., y + 33., 13.5, ice, 1.);
}

void Hud::drawLaunch(const Game& g, const Display& ui) {
    atmosphericDeck(g, ui);
    const auto& l = g.launch;
    const double x = width * .5, h = l.altitude(), b = height - 87., right = width - 35.;
    const auto c = l.level ? amber : ice;
    const double mass = g.flight.mass(), shift = width - 312.;
    if (!l.running) {
        // Selection ladder. Each short interval is exactly 20 km.
        double left = 37., top = std::max(121., height * .5 - 143.);
        text("目标轨道", left, top, 15., ice);
        text(fmt("%.0f km", l.target), left + 252., top, 25., white, 1.);
        for (int i = 0; i <= 16; i++) {
            double d = 180. + 20. * i, px = left + i * 15.5;
            bool select = std::abs(d - l.target) < 1;
            tile(px, top + 29., select ? 4. : 1.55, select ? 14. : (i % 4 ? 5. : 10.),
                 select         ? amber
                 : d < l.target ? ice
                                : muted);
        }
        text("发射方位", left, top + 69., 15., white);
        text(fmt("%03.0f°", l.heading), left + 252., top + 69., 20., white, 1.);
        text("上下调高度     左右调方位", left, top + 100., 14., muted);
        tile(left, top + 122., 252., 1., rule);
        text("载荷", left, top + 149., 15., muted);
        text(fmt("%.1f kg", g.flight.cargo), left + 251., top + 149., 17., white, 1.);
        double twr = l.twr(mass);
        text("离架推重比", left, top + 182., 15., muted);
        text(fmt("%.2f  /  1.04", twr), left + 251., top + 182., 18., twr >= 1.04 ? ice : amber, 1.);
        bool can = l.guided ? l.reachable : l.forecast.closed;
        auto label = l.guided
                         ? (can ? "预计入轨    " + duration(l.estimate) : std::string("可降低高度或向东发射"))
                         : (can ? fmt("全推预演    %.0f × %.0f km", l.forecast.low, l.forecast.high)
                                : std::string("全推预演未入轨"));
        text(label, left, top + 224., 15., can ? ice : amber);
    } else {
        auto e = elements(l.p, gravityKm(0));
        insertionRing(l, e, width - 100., 164.);
        text("动压", 36., 124., 14., muted);
        text(fmt("%.1f kPa", l.q * .001), 235., 124., 18., l.q > 45000. ? amber : white, 1.);
        tile(36., 145., 199., 3., rule);
        tile(36., 145., 199. * saturate(l.q / 50000.), 3., l.q > 45000. ? amber : ice);
        tile(36. + 199. * saturate(l.maxQ / 50000.), 141., 1.3, 10., amber);
        text("MAX Q", 36., 169., 13., muted);
        text(fmt("%.1f kPa", l.maxQ * .001), 235., 169., 15., amber, 1.);
        if (!l.guided) {
            double k = height - 235.;
            if (l.program) {
                int i = l.turn.next(h);
                auto knot = l.turn.points[std::min(i, TurnProgram::count - 1)];
                text(i < TurnProgram::count ? "下个俯仰点" : "末段保持", shift, k, 14., muted);
                text(fmt("%.1f km    %+.1f°", knot.km, knot.pitch), right, k, 16., ice, 1.);
            }
            double pressure = atmosphere(1000. * h).pressure / 101325.;
            double flow = l.stage().thrust(pressure) * l.throttle / (9.80665 * l.stage().isp(pressure));
            double gap = l.cutoff();
            bool ready = l.level && e.closed && e.low >= bodies[3].radiusKm + safeHeight(0);
            std::string msg = l.level ? (ready ? "已入轨   /   切向差" : "圆轨切向差") : "燃料余时";
            auto value = l.level          ? fmt("%+.0f m/s", gap)
                         : l.fuel < .0001 ? std::string("等待分级")
                         : flow > 0.      ? fmt("%.1f s", l.fuel / flow)
                                          : std::string("待机");
            text(msg, shift, k + 32., 14., white);
            text(value, right, k + 32., 19., l.level ? (ready ? ice : amber) : (l.fuel < 6100. ? amber : white),
                 1.);
        }
    }
    // The throttle scale reads the actual thrust command, including the
    // manual pre-ignition setting. It is never a proxy for velocity.
    tile(shift, height - 175., right - shift, 1., rule);
    for (int i = 0; i <= 10; ++i)
        tile(right - (i % 5 == 0 ? 17. : 11.), b + 55 - i * 11.55, i % 5 == 0 ? 10. : 4., 1.2,
             i / 10. <= l.throttle ? c : muted);
    tile(right - 3., b - 60., 3., 116., rule);
    tile(right - 3., b + 56., 3., -116. * l.throttle, c);
    double thumb = b + 55. - 115.5 * l.throttle;
    tile(right - 12., thumb - 1.5, 17., 3., white);
    double end = right - 38.;
    text("油门", shift, b - 54., 15., ice);
    text(fmt("%.1f %%", l.throttle * 100.), end, b - 55., 23., white, 1.);
    text("推进剂", shift, b - 21., 14., muted);
    text(fmt("%.1f t", l.fuel * .001), end, b - 21., 16., white, 1.);
    double f = saturate(l.fuel / l.stage().loadedFuel);
    tile(shift, b - 4., end - shift, 2., rule);
    tile(shift, b - 4., (end - shift) * f, 2., f < .1 ? amber : c);
    text(fmt("Δv   %.0f m/s", l.reserve(mass)), shift, b + 22., 14., white);
    text(fmt("总重   %.1f t", l.mass(mass) * .001), end, b + 22., 14., white, 1.);
    text(fmt("方位   %03.0f°", l.heading), shift, b + 51., 14., muted);
    text(fmt("俯仰   %+.1f°", l.pitch), end, b + 51., 15., ice, 1.);
    std::string action, controls, extra;
    if (!l.running) {
        action = l.guided ? "空格   点火" : l.armed ? "W   加推力离架" : "空格   接通点火";
        controls = l.guided  ? "F   手动"
                   : l.armed ? "Shift   微调      空格   撤销"
                             : "W / S   推力     Z   满推     G   高度俯仰";
        extra = l.armed    ? "O   俯仰曲线     F   制导     Tab   座舱"
                : l.guided ? "U   装配     O   俯仰曲线     Tab   座舱"
                           : "U   装配     O   俯仰曲线     F   制导     Tab   座舱";
    } else if (l.guided) {
        action = "F   手动接管";
        controls = "空格   关机       R   逃逸";
        extra = "Tab   座舱       V   视角";
    } else {
        bool spent = !l.level && l.fuel <= 1.e-6;
        bool idle = l.throttle < .00001;
        bool cut = l.level && !idle && l.cutoff() < 250.;
        double seconds = l.cutoffSeconds(mass);
        auto e = elements(l.p, gravityKm(0));
        bool free = l.level && idle && e.closed && e.low >= bodies[3].radiusKm + safeHeight(0);
        action = spent       ? "空格   一级分离"
                 : free      ? "空格   释放轨道器"
                 : idle      ? "Z   恢复推力"
                 : cut       ? (seconds >= 0. ? fmt("X   关机     %.1f s", seconds) : std::string("X   关机"))
                 : l.program ? fmt("俯仰指令    %+.1f°", l.turn.at(h))
                             : fmt("参考俯仰    %+.1f°", l.turn.at(h));
        controls = "W / S   油门     方向键   姿态     Shift   微调";
        extra = l.program ? "G   手动俯仰" : "G   高度俯仰";
        extra += l.level ? "     空格   释放" : "     空格   分级";
        extra += "     X   关机     F   制导     R   逃逸";
    }
    text(action, x, b - 22., 20., amber, .5);
    text(controls, x, b + 15., 15., white, .5);
    text(extra, x, b + 48., 14., muted, .5);
}

void Hud::drawEntry(const Game& g, const Display& ui) {
    atmosphericDeck(g, ui);
    const auto& a = g.descent;
    double x = width * .5, b = height - 87., left = width - 322., end = width - 35.;
    auto p = g.location();
    text(fmt(p.lat < 0. ? "%.3f° S" : "%.3f° N", fabs(p.lat) * 180. / pi), 35., 119., 16., ice);
    text(fmt(p.lon < 0. ? "%.3f° W" : "%.3f° E", fabs(p.lon) * 180. / pi), 143., 119., 16., ice);
    bool shield = a.canopy <= 0.;
    auto accent = shield ? (a.heat > 4.e6 ? alarm : amber) : ice;
    double frac = shield ? a.heat / 5.75e6 : g.flight.propellant / g.flight.kit.capacity();
    text(shield ? "热流" : "推进剂", left, b - 57., 15., accent);
    text(shield ? fmt("%.2f MW/m²", a.heat * .000001) : fmt("%.1f kg", g.flight.propellant), end, b - 57., 22.,
         white, 1.);
    tile(left, b - 34., end - left, 3., rule);
    tile(left, b - 34., (end - left) * saturate(frac), 3., accent);
    if (shield)
        tile(left + (end - left) * saturate(a.peakHeat / 5.75e6), b - 37., 1.4, 10., ice);
    text(shield ? fmt("攻角    %.1f°", a.attack) : fmt("伞面    %.0f%%", 100. * a.canopy), left, b - 9., 15.,
         white);
    text(shield ? fmt("倾侧    %+.1f°", a.bank) : fmt("反推    %.1f%%", 100. * a.throttle), end, b - 9., 15.,
         white, 1.);
    text("动压", left, b + 21., 14., muted);
    text(fmt("%.1f kPa", a.pressure * .001), end, b + 21., 15., a.pressure > 71000. ? alarm : white, 1.);
    text("累计热量", left, b + 50., 14., muted);
    text(fmt("%.1f MJ/m²", a.heatLoad * 1.e-6), end, b + 50., 15., a.heatLoad > 1.2e9 ? alarm : ice, 1.);
    bool clear = a.speed < 212. && a.pressure < 22600.;
    const char* s = a.throttle > .01 ? "末端制动"
                    : !shield        ? "减速伞已展开"
                    : a.deploy       ? "减速伞待命"
                    : clear          ? "空格   展开减速伞"
                                     : "空格   预置减速伞";
    text(s, x, b - 22., 20., accent, .5);
    text(a.guide ? "F   手动接管" : "上下   攻角     左右   倾侧     F   自动", x, b + 15., 15., white, .5);
    text("Tab   座舱      V   视角      R   逃逸", x, b + 48., 14., muted, .5);
}
} // namespace tide

namespace tide {
void Hud::lunarDeck(const Game& g, const View& v, const Display& ui) {
    const auto& l = g.luna;
    const auto& r = l.radar;
    double x = width * .5, b = height - 90., rightEdge = width - 36.;
    auto p = g.location();
    bool local = g.lowFlight(), flying = g.onThrusters(), rover = g.mode == Mode::Car;
    double delta = g.flight.budget(g.boost);
    bool guide = l.program == Lander::Guide;
    edgeLights(129., 229.);
    drawCompass(g, v, false);
    marker(42., 38., 9., ice);
    text(local    ? (g.system == 1 ? "夜海   /   垂直飞行" : "赤原   /   垂直飞行")
         : flying ? "月球   /   轨道与地表"
         : rover  ? "月球   /   勘探车"
                  : "月球   /   舱外",
         65., 37., 20., white);
    if (local)
        text(fmt("%.2f m/s²     %.2f t", r.gravity, g.flight.mass() * .001), 65., 64., 14., ice);
    else
        text(fmt("%.3f° %c    %.3f° %c", fabs(p.lat) * 180 / pi, p.lat > 0. ? 'N' : 'S', fabs(p.lon) * 180 / pi,
                 p.lon > 0. ? 'E' : 'W'),
             65., 64., 14., ice);
    if (ui.trial)
        text("F6   返回原进度", 65., 88., 13., muted);
    if (ui.lunarPractice)
        text("1  低月轨     2  进近     3  接地", 65., 113., 14., ice);
    if (g.toastTime > 0. && !g.message.empty() && !l.crash) {
        double size = std::clamp((width - 460.) / std::max(.1, measure(g.message, 1.)), 12., 16.);
        double w = measure(g.message, size) + 41.;
        tile(x - w * .5, 75., w, 33., fade(night, .67));
        text(g.message, x, 91., size, white, .5);
    }
    if (!flying) {
        drawClock(g);
        auto pos = g.active().pos;
        double far = flat(pos, {});
        V to = -pos;
        if (far > 7.5) {
            double offset = wrap(azimuth(to) - azimuth(v.z));
            double hx = x + std::clamp(offset * 270., -211., 211.);
            diamond(hx, 70., 5., amber);
            text(fmt("%.0f m", far), hx, 86., 13.5, amber, .5);
        }
        if (rover)
            groundGauge(g, v);
        else {
            dial(85., b, 49., g.charge * .01, g.charge > 24. ? ice : alarm);
            text(fmt("%.0f", g.charge), 85., b - 2., 27., white, .5);
            text("%", 85., b + 22., 14., muted, .5);
            text("生命维持", 153., b - 24., 15., white);
            text(fmt("月面重力   %.2f m/s²", r.gravity), 153., b + 4., 15., ice);
            text(fmt("离地   %.2f m", std::max(0., pos.y - g.floorAt(pos))), 153., b + 32., 14., muted);
        }
        text(fmt("返航余量    %.0f m/s", delta), rightEdge, b - 35., 17., delta < 1800. ? amber : white, 1.);
        text(fmt("载荷    %.1f kg", g.flight.cargo), rightEdge, b - 6., 15., ice, 1.);
        text(rover       ? "空格   制动     Z   防滑     C   下车"
             : far < 6.8 ? "E   登船     C   月球车     K   取样"
                         : "K   取样     R   返回着陆器",
             rightEdge, b + 30., 16., white, 1.);
        text("M   地图       Tab   视角       B   工作灯", x, height - 33., 14., muted, .5);
        return;
    }

    const char* steps[] = {"轨道接入", "降低近月点", "无动力滑行", "制动", "上升", "滑向远月点", "修圆"};
    const char* label = guide ? (local && l.leg < Lander::Rise ? "辅助着陆" : steps[int(l.leg)])
                        : l.program == Lander::Retrograde ? (local ? "水平制动" : "逆速锁定")
                                                          : "手动";
    text(label, rightEdge - 92., 37., 18., guide ? ice : amber, 1.);
    tile(rightEdge - 75., 28., 1., 18., rule);
    text(fmt("%.0f ×", l.rate), rightEdge, 37., 19., l.rate > 1. ? amber : white, 1.);
    text("T   快进      ,  .   倍速", rightEdge, 66., 14., muted, 1.);
    auto vel = r.speed;
    V up{0., 1., 0.};
    drawAttitude(97., b - 2., g.vessel(), up, vel, {0., 0., -1.}, -unit(vel), true, 55.);
    double heightM = std::max(0., r.clearance);
    text("雷达高度", 177., b - 60., 14., muted);
    text(heightM >= 1000. ? fmt("%.2f km", heightM * .001) : fmt("%.1f m", heightM), 175., b - 29., 28., white);
    text(fmt("垂直  %+.2f m/s", vel.y), 177., b + 7., 16., heightM < 62. && vel.y < -2.7 ? alarm : ice);
    text(fmt("水平    %.2f m/s", r.lateral), 177., b + 34., 15.,
         heightM < 62. && r.lateral > 1.8 ? alarm : white);
    if (local && g.approach.wet) {
        text(fmt("水面    姿态   %.1f°", acos(std::clamp(cos(l.pitch) * cos(l.bank), -1., 1.)) * 180. / pi),
             37., b - 104., 15., amber);
    } else if (local || heightM < 1200.) {
        text(fmt("坡度   %.1f°    姿态   %.1f°", r.grade * 180. / pi,
                 acos(std::clamp(cos(l.pitch) * cos(l.bank), -1., 1.)) * 180. / pi),
             37., b - 104., 15., r.grade > .39 ? alarm : white);
    } else {
        auto e = elements(l.p, lunarMu);
        text(fmt("近月点   %.1f km", e.low - 1737.4), 36., b - 104., 15., e.low < 1748.4 ? amber : ice);
        text(e.closed ? fmt("远月点   %.1f km", e.high - 1737.4) : "逃逸轨道", 204., b - 104., 15., white);
    }
    if (local && !l.crash) {
        const auto& field = g.approach;
        // Heading-up plan view. Amber is the selected landing point,
        // ice is a two-second horizontal velocity vector, not a flight aid.
        double cy = b - 84.;
        V delta = pads[g.system] - g.ship.pos;
        delta.y = 0.;
        double d = length(delta), range = std::max({5., 1.18 * d, 2.38 * r.lateral});
        double factor = 48. / range;
        V rightward = right(l.heading) * factor, nose = -forward(l.heading) * factor;
        dial(x, cy, 48., 1., fade(ice, .42));
        line(x - 43., cy, x + 43., cy, 1., rule);
        line(x, cy - 43., x, cy + 43., 1., rule);
        if (l.leg < Lander::Rise) {
            double ix = x + delta.Dot(rightward), iy = cy + delta.Dot(nose);
            circle(ix, iy, 6.5, amber, 1.6, 22);
            text(fmt("%.1f m", d), x, cy - 62., 15., amber, .5);
        } else
            text("1200 m", x, cy - 62., 15., amber, .5);
        double vx = x + vel.Dot(rightward) * 2., vy = cy + vel.Dot(nose) * 2.;
        line(x, cy, vx, vy, 2., ice);
        diamond(vx, vy, 3.6, ice);
        if (l.leg < Lander::Rise) {
            if (field.unsafe())
                text(field.wet        ? "水面"
                     : field.occupied ? "落点有物件"
                                      : "地形不平",
                     x, cy + 64., 14., amber, .5);
            else
                text(fmt("制动   %.1f m", field.stop), x, cy + 64., 14.,
                     field.stop > heightM * .78 && vel.y < -2.7 ? alarm : ice, .5);
        }
    }
    double match = r.gravity * g.flight.mass() / g.flight.thrust(g.boost);
    text(fmt("推力   %.1f %%", 100. * l.nozzle), rightEdge, b - 74., 18., ice, 1.);
    text(fmt("配平  %.1f %%", 100. * match), rightEdge - 133, b - 74., 14., muted, 1.);
    double w = 240.;
    tile(rightEdge - w, b - 51., w, 4., rule);
    tile(rightEdge - w, b - 51., l.nozzle * w, 4., ice);
    tile(rightEdge - (1. - match) * w, b - 55., 1.5, 12., amber);
    text(fmt("%.0f kg     %.0f m/s", g.flight.propellant, delta), rightEdge, b - 22., 18.,
         delta < 650. ? amber : white, 1.);
    text("W S   油门     空格   配平     X   关机", rightEdge, b + 10., 15., white, 1.);
    text("上下   俯仰    A D   侧倾    Q E   航向", rightEdge, b + 39., 14., muted, 1.);
    text(guide                   ? "F   接管"
         : l.leg >= Lander::Rise ? (local ? "F   辅助爬升" : "F   辅助入轨")
                                 : "F   辅助下降",
         x, b + 14., 17., guide ? amber : white, .5);
    text(local && !l.seated   ? "G   平移制动     Tab   仪表"
         : !local && l.safe() ? "L   回轨     Tab   仪表"
         : l.seated           ? "R   离座     Tab   仪表"
                              : "G   逆速     Tab   仪表",
         x, b + 41., 14., muted, .5);
    if (l.crash) {
        tile(x - 218., height * .5 - 52., 436., 118., fade(night, .92));
        text(local && g.approach.unsafe() ? (g.approach.wet        ? "落入海面"
                                             : g.approach.occupied ? "撞击物件"
                                                                   : "着陆地形不平")
                                          : "着陆架过载",
             x, height * .5 - 26., 21., alarm, .5);
        text(fmt("下沉 %.1f    水平 %.1f m/s    坡度 %.1f°", l.lastImpact, l.lastDrift, r.grade * 180. / pi), x,
             height * .5 + 4., 16., white, .5);
        text("R   返回本次点火前", x, height * .5 + 39., 16., ice, .5);
    }
}
} // namespace tide
