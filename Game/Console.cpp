#include "Palette.h"
#include <cstdio>

namespace tide {
namespace {
using DialTint = Hud::Color;
constexpr DialTint bright = palette::white, muted = palette::muted, cyan = palette::ice, amber = palette::amber,
                   green{.55, .957, .414, 1.}, lilac = palette::violet, red = palette::alarm,
                   dark = palette::panel, grid = palette::grid;
template <typename... T> std::string val(const char* format, T... a) {
    char line[120];
    std::snprintf(line, sizeof(line), format, a...);
    return line;
}
} // namespace
void Console::action(Game& g, int key, double y, double h) {
    auto& drive = g.flight;
    if (key >= navBank && key <= angleBank) {
        pressed = 0;
        bank = key - navBank;
        return;
    }
    if (g.onThrusters() && g.luna.crash)
        return;
    if (key >= cruiseKey && key < cruiseKey + 16) {
        if (g.onThrusters()) {
            if (key == moonHand || key == moonTrim) {
                g.luna.setProgram(Lander::Hand);
                g.luna.warp = 0;
                if (key == moonTrim)
                    g.luna.throttle =
                        drive.propellant > 0.
                            ? saturate(g.luna.radar.gravity * drive.mass() / drive.thrust(g.boost))
                            : 0.;
            } else if (key == moonLeft || key == moonRight)
                pressed = key;
        } else if (g.deep())
            pressed = key;
        return;
    }
    if (g.powered() && key >= holdKey && key <= holdKey + 6) {
        g.launch.selectHold(key - holdKey);
        g.launch.manual();
        pressed = 0;
        return;
    }
    if (key >= stickKey && key < stickKey + 6) {
        if (g.powered())
            bank = 0;
        pressed = key;
        return;
    }
    if (key == engineCut) {
        if (g.onThrusters()) {
            g.luna.setProgram(Lander::Hand);
            g.luna.throttle = 0.;
            g.luna.warp = 0;
        } else if (g.powered()) {
            if (g.launch.running || !g.launch.guided) {
                g.launch.guided = false;
                g.launch.throttle = 0.;
                g.launch.warp = 0;
            }
        } else if (g.phase == Phase::Space) {
            if (g.autoNav)
                g.setGuidance(false);
            if (drive.plan.armed)
                drive.plan.reset();
            drive.transferWarp = 0.;
            drive.throttle = 0.;
            drive.warp = 0;
            drive.hold = 1;
            drive.mouse = {};
        }
        pressed = 0;
        return;
    }
    if (g.phase == Phase::Space && (drive.plan.armed || g.autoNav))
        return;
    if (key >= holdKey && key < holdKey + Orbit::countModes && g.phase == Phase::Space) {
        drive.mouse = {};
        drive.hold = key - holdKey;
        drive.warp = 0;
        return;
    }
    if (key == lever || (key >= thrustKey && key <= thrustKey + 4)) {
        double value = key == lever ? leverPower(y, h) : (key - thrustKey) * .25;
        if (g.onThrusters()) {
            g.luna.setProgram(Lander::Hand);
            g.luna.throttle = drive.propellant > .0001 ? value : 0.;
            g.luna.warp = 0;
        } else if (g.phase == Phase::Space) {
            drive.throttle = drive.propellant > .0001 ? value : 0.;
            drive.warp = 0;
        } else if (g.powered() && !g.launch.guided) {
            g.launch.throttle = value;
            g.launch.warp = 0;
        } else
            return;
        if (key == lever)
            pressed = lever;
    }
}
void Console::input(Control& c) const {
    if (pressed >= cruiseKey && pressed < cruiseKey + 5) {
        if (pressed == cruiseKey)
            c.move = 1.;
        if (pressed == cruiseKey + 1)
            c.move = -1.;
        if (pressed == cruiseKey + 2)
            c.jump = true;
        if (pressed == cruiseKey + 3)
            c.wait = true;
        if (pressed == cruiseKey + 4)
            c.lift = -1.;
        return;
    }
    if (pressed == moonLeft || pressed == moonRight) {
        c.strafe = pressed == moonLeft ? -1. : 1.;
        return;
    }
    if (pressed < stickKey || pressed >= stickKey + 6)
        return;
    int axis = (pressed - stickKey) / 2;
    double value = (pressed - stickKey) % 2 == 0 ? 1. : -1.;
    if (bank == 1) {
        c.rcs = true;
        c.lift = axis == 0 ? value : 0.;
        c.strafe = axis == 1 ? value : 0.;
        c.move = axis == 2 ? value : 0.;
    } else {
        if (!axis)
            c.tilt = value;
        if (axis == 1)
            c.turn = value;
        if (axis == 2)
            c.roll = value;
    }
}

void Hud::drawAttitude(double x, double y, Quaternion q, V up, V velocity, V pole, V aim, bool mark, double r) {
    bool small = r < 70.;
    double kScale = r / 104.;
    int count = small ? 56 : 96;
    V c(x, y, 0.), vertical = q.local(up);
    double pitch = std::clamp(-vertical.z, -1., 1.);
    V n = unit(V(vertical.x, -vertical.y, 0.));
    if (length(n) < .9)
        n = {0., -1., 0.};
    V horiz(-n.y, n.x, 0.);
    auto segment = [&](V a, V b, double size, DialTint tint) { line(a.x, a.y, b.x, b.y, size, tint); };
    dot(x, y, r + 16. * kScale, {.013, .031, .048, 1.}, count);
    // Orthographic sphere. At each chord the visible horizon is a
    // projected great circle, not a flat pitch ladder.
    // Span each side with a strip so tilted instruments have no scan-line gaps.
    auto fill = [&](V a, V b, V c, V d, DialTint color) {
        for (auto p : {a, b, c, a, c, d}) {
            float glow = float(1.06 - .28 * saturate((p - V(x, y, 0.)).GetSquaredLength() / (r * r)));
            points.emplace_back(float(p.x), float(p.y), -1, 0,
                                DialTint{color.r * glow, color.g * glow, color.b * glow, 1.});
        }
    };
    V low, mid, high;
    for (int k = 0; k <= count; ++k) {
        double t = k * pi / count;
        V p = c + horiz * (r * cos(t)), v = n * (r * sin(t)), a = p - v, b = p - v * pitch, d = p + v;
        if (k) {
            fill(low, mid, b, a, {.431, .208, .093, 1.});
            fill(mid, high, d, b, {.037, .306, .46, 1.});
        }
        low = a;
        mid = b;
        high = d;
    }
    auto project = [&](V a) { return c + V(a.x, -a.y, 0.) * r; };
    V east = unit(pole.Cross(up));
    if (length(east) < .9)
        east = unit((std::abs(up.y) < .87 ? V(0., 1., 0.) : V(0., 0., 1.)).Cross(up));
    V north = unit(up.Cross(east));
    V no = q.local(north), ea = q.local(east);
    auto arc = [&](V a, V b, V center, double low, double high, int steps, DialTint tint, double weight) {
        double d = (high - low) / steps;
        V before = center + a * cos(low) + b * sin(low);
        for (int i = 1; i <= steps; i++) {
            double t = low + i * d;
            V after = center + a * cos(t) + b * sin(t);
            if (before.z < .001 && after.z < .001)
                segment(project(before), project(after), weight, tint);
            before = after;
        }
    };
    for (int i = -5; i <= 5; i++) {
        if (small && i % 2)
            continue;
        double a = i * pi / 12.;
        arc(no * cos(a), ea * cos(a), vertical * sin(a), 0., 2. * pi, small ? 32 : 52,
            i ? DialTint{.712, .887, .96, .37} : bright, i ? .84 : 1.7);
    }
    for (int i = 0; i < 12; i++) {
        double a = i * pi / 6.;
        V along = no * cos(a) + ea * sin(a);
        arc(along, vertical, {}, -pi * .5, pi * .5, small ? 18 : 32, !i ? amber : DialTint{.807, .93, 1., .265},
            !i ? 1.57 : .86);
        if (along.z < -.38 && i % 3 == 0) {
            V p = project(along * cos(.133) + vertical * sin(.133));
            text(std::array{"N", "E", "S", "W"}[i / 3], p.x, p.y, small ? 10. : 14., i ? bright : amber, .5);
        }
    }
    circle(x, y, r + 1., grid, small ? 1.25 : 2., count);
    for (int i = 0; i < 72; i += small ? 2 : 1) {
        V dir(cos(i * pi / 36.), sin(i * pi / 36.), 0.);
        segment(c + dir * (r + 4. * kScale),
                c + dir * (r + kScale * (i % 6 == 0 ? 14.
                                         : i % 3    ? 7.
                                                    : 10.)),
                i % 6 ? 1. : 1.77, i % 6 ? muted : bright);
    }
    auto target = [&](V ray, int type, DialTint color) {
        if (length(ray) < .0000001)
            return;
        V p = q.local(unit(ray));
        if (p.z > 0.)
            return;
        auto at = project(p);
        if (type == 2) {
            diamond(at.x, at.y, small ? 5. : 8., color);
            dot(at.x, at.y, 2., color);
        } else {
            circle(at.x, at.y, small ? 4.4 : 7., color, small ? 1.58 : 2., small ? 16 : 30);
            for (int i = 0; i < 3; ++i) {
                V dir(sin(i * 2. * pi / 3.), -cos(i * 2. * pi / 3.), 0.);
                segment(at + dir * (small ? 4.4 : 7.), at + dir * (small ? 8. : 14.), small ? 1.4 : 2., color);
            }
            if (type == 1) {
                for (double d : {-1., 1.})
                    segment(at - V(5., 5. * d, 0.) * kScale, at + V(5., 5. * d, 0.) * kScale, small ? 1.3 : 1.8,
                            color);
            } else
                dot(at.x, at.y, 1.67, color);
        }
    };
    target(velocity, 0, green);
    target(-velocity, 1, amber);
    if (mark)
        target(aim, 2, lilac);
    for (double k : {-1., 1.}) {
        segment(c + V(k * 33., 0., 0.) * kScale, c + V(k * 12., 0., 0.) * kScale, small ? 1.74 : 3., amber);
        segment(c + V(k * 12., 0., 0.) * kScale, c + V(k * 7., 5., 0.) * kScale, small ? 1.62 : 2.6, amber);
    }
    circle(x, y, small ? 2.3 : 3.4, bright, 1.42);
}

void Hud::drawConsole(const Game& g, const Display& ui) {
    const double ox = (width - Console::width) * .5, oy = Console::top(height);
    auto label = [&](double x, double y, const std::string& s, double size = 15., DialTint tint = bright,
                     double align = 0.) { text(s, ox + x, oy + y, size, tint, align); };
    auto rect = [&](double x, double y, double w, double h, DialTint color) {
        tile(ox + x, oy + y, w, h, color);
    };
    auto keycap = [&](double x, double y, double w, double h, const std::string& s, int action,
                      bool active = false, DialTint c = cyan) {
        bool hover = action && hotspot(ox + x, oy + y, w, h, action);
        if (action && ui.deck.pressed == action)
            active = true;
        DialTint back = !action ? palette::panel : hover ? bright : active ? palette::selected : palette::key;
        rect(x, y, w, h, back);
        if (active)
            rect(x, y, 2.8, h, hover ? palette::night : c);
        double size = std::min(15.7, (w - 9.) / std::max(.1, measure(s, 1.)));
        label(x + w * .5, y + h * .49, s, size,
              !action                ? muted
              : hover                ? palette::night
              : active || c.r > .93f ? c
                                     : bright,
              .5);
    };
    auto& f = g.flight;
    auto& route = f.plan;
    auto& l = g.launch;
    auto& a = g.descent;
    auto state = g.orbitState();
    bool orbit = g.phase == Phase::Space, pad = g.powered(), fall = g.entering(), deep = g.deep();
    bool moon = g.onThrusters();
    auto& m = g.luna;
    auto& radar = m.radar;
    bool sequence = orbit && route.armed && route.count;
    bool locked = sequence || (orbit && g.autoNav);
    bool manual = moon ? !m.crash : orbit ? !locked : pad && !l.guided;
    double power = g.engineSetting();
    V pole = g.orbitPole();
    V up = deep ? V(0., 1., 0.) : unit(state.r);
    V velocity = deep ? g.course() : state.v;
    if (pad || fall) {
        auto axes = g.airAxes();
        up = axes.up;
        pole = axes.pole;
        velocity = pad ? l.indicator() : axes.wind;
    }
    V aim = deep ? g.lead().aim : moon ? -radar.speed : g.aimingPoint() - g.ship.pos;
    if (pad) {
        aim = l.referenceDirection();
        if (length(aim) < .1) {
            auto angle = l.turn.at(l.altitude()) * pi / 180.;
            aim = up * sin(angle) + l.along() * cos(angle);
        }
    }
    if (moon) {
        up = {0., 1., 0.};
        pole = {0., 0., -1.};
        velocity = radar.speed;
    }
    Quaternion facing = f.attitude;
    if (sequence) {
        aim = route.continuous
                  ? route.program[0].aim
                  : rtn(kepler(state, route.burns[0].time, gravityKm(g.attractor()))).vector(route.burns[0].dv);
    }
    V bore = facing.turn({0., 0., -1.});
    double pitch = asin(std::clamp(up.Dot(bore), -1., 1.)) * 180. / pi;
    V east = unit(pole.Cross(up));
    if (deep) {
        pole = {0., 0., -1.};
        east = {1., 0., 0.};
    }
    double heading = std::abs(pitch) > 89.999
                         ? (pad ? l.heading : 0.)
                         : fmod(atan2(east.Dot(bore), up.Cross(east).Dot(bore)) * 180. / pi + 360., 360.);
    double radius = bodies[home(g.attractor())].radiusKm;
    // Exterior glass stays clear. The gauges sit below the window frame.
    if (g.toastTime > 0. && !g.message.empty()) {
        double w = measure(g.message, 15.) + 37.;
        tile((width - w) * .5, 28., w, 33., dark);
        text(g.message, width * .5, 44., 15., bright, .5);
    }
    rect(92., 0., 226., 364., dark);
    rect(0., 0., 92., 65., dark);
    rect(0., 293., 92., 71., dark);
    rect(333., 0., 356., 364., dark);
    rect(708., 0., 340., 364., dark);
    for (double x : {0., 333., 708.})
        rect(x + 12, 50, x == 0. ? 294. : x == 333. ? 332. : 316., 1., grid);
    label(17, 25,
          deep   ? Drive::names[g.drive.gear]
          : moon ? "腹部喷口"
          : fall ? "反推"
          : pad  ? (l.level ? "二级" : "一级")
                 : "主机",
          15., muted);
    label(299, 25, deep ? val("%.3f c", g.beta()) : val("%.1f %%", 100. * power), 23., cyan, 1.);
    for (int i = 0; i < 21; i++) {
        double y = 270. - 9.1 * i;
        rect(85. - (i % 5 ? 4. : 8.), y, i % 5 ? 4. : 8., 1.36, i <= power * 20. ? amber : muted);
    }
    if (manual)
        hotspot(ox + 10, oy + 66, 81., 226., lever);
    auto pair = [&](double y, const std::string& name, const std::string& value, DialTint color = bright) {
        label(102., y, name, 14., muted);
        label(300., y, value, 16., color, 1.);
    };
    double fuel = pad ? l.fuel : f.propellant, mass = pad ? l.mass(f.mass()) : f.mass();
    double pressure = pad ? atmosphere(std::max(0., l.altitude() * 1000.)).pressure : 0.;
    double thrust = (pad && l.running ? l.power() : power) *
                    (pad ? l.stage().thrust(pressure / 101325.) * .001 : g.flight.thrust(g.boost) * .001);
    if (deep) {
        pair(77, "航速", val("%.0f km/s", g.velocity));
        pair(113, "洛伦兹因子", val("%.4f", gammaOf(g.beta())), cyan);
        pair(149, "前向频移", val("%.3f", doppler(g.beta(), bore.Dot(g.course()))), cyan);
        pair(185, "背向频移", val("%.3f", doppler(g.beta(), -bore.Dot(g.course()))), amber);
        pair(221, "目标", g.cruiseName());
        pair(257, "距离", val("%.0f km", length(aim)));
        keycap(14, 298, 90, 47, "加速", cruiseKey);
        keycap(112, 298, 90, 47, "减速", cruiseKey + 1);
        keycap(210, 298, 94, 47, "制动", cruiseKey + 2, false, amber);
    } else {
        pair(77, pad && !l.running ? "预置推力" : "推力", val("%.1f kN", thrust), power > .01 ? amber : bright);
        pair(112, "总质量", val("%.2f t", mass * .001));
        pair(147, "推进剂", val("%.0f kg", fuel));
        double fraction = saturate(fuel / (pad ? l.stage().loadedFuel : g.flight.kit.capacity()));
        rect(102, 167, 198., 4., grid);
        rect(102, 167, 198. * fraction, 4., fraction > .125 ? cyan : red);
        pair(194, "Δv", val("%.0f m/s", pad ? l.reserve(f.mass()) : f.budget(g.boost)), cyan);
        if (moon) {
            pair(231, "水平", val("%.2f m/s", radar.lateral),
                 radar.lateral > 1.8 && radar.clearance < 60. ? red : bright);
            pair(266, "配平", val("%.2f %%", radar.gravity * mass * 100. / f.thrust(g.boost)), amber);
        } else if (fall || pad) {
            pair(231, "动压", val("%.1f kPa", (pad ? l.q : a.pressure) * .001));
            if (pad && !l.running)
                pair(266, "推重比", val("%.2f / 1.04", l.twr(f.mass())), amber);
            else
                pair(266, "过载", val("%.2f g", pad ? l.acceleration : a.load), amber);
        } else {
            pair(231, "载荷", val("%.1f kg", f.cargo));
            pair(266, "流量", val("%.2f kg/s", f.flow(g.boost) * power + f.jets));
        }
        if (moon) {
            keycap(15, 298, 95, 47, m.crash ? "重试" : "关机", m.crash ? GLFW_KEY_R : engineCut, false, red);
            keycap(118, 298, 90, 47, "配平", moonTrim, false, amber);
            keycap(216, 298, 88, 47, "满推", thrustKey + 4, m.throttle > .999);
        } else if (fall) {
            keycap(15, 298, 289, 47,
                   a.canopy > 0. ? "伞降"
                   : a.deploy    ? "减速伞待命"
                                 : "展开减速伞",
                   GLFW_KEY_SPACE, a.deploy, amber);
        } else if (pad && !l.running) {
            keycap(15, 298, 130, 47, l.armed ? "撤销点火" : "点火", GLFW_KEY_SPACE, l.armed, amber);
            keycap(153, 298, 151, 47, manual ? "满推" : "自动节流", manual ? thrustKey + 4 : 0,
                   manual && power >= .999);
        } else {
            keycap(15, 298, 95, 47, locked ? "中止" : "关机", engineCut, false, red);
            if (manual)
                for (int i = 0; i < 3; i++)
                    keycap(118 + i * 64, 298, 58, 47,
                           i == 0   ? "25%"
                           : i == 1 ? "50%"
                                    : "满推",
                           thrustKey + (i == 2 ? 4 : i + 1),
                           std::abs(power - (i == 2 ? 1. : (i + 1) * .25)) < .001, amber);
            else
                keycap(118, 298, 186, 47, pad ? "自动节流" : sequence ? "变轨程序" : "自动接驳", 0);
        }
    }

    label(349., 25., deep ? "方位" : moon || fall ? "离地" : pad ? "高度" : "轨道", 14., muted);
    label(672., 25.,
          deep   ? val("%05.1f°", heading)
          : moon ? (radar.clearance < 1000. ? val("%.1f m", std::max(0., radar.clearance))
                                            : val("%.2f km", radar.clearance * .001))
          : fall && a.clearance < 1500. ? val("%.0f m", a.clearance)
                                        : val("%.2f km", fall ? a.clearance * .001 : length(state.r) - radius),
          18., bright, 1.);
    drawAttitude(ox + 511., oy + 185., facing, up, velocity, pole, aim,
                 orbit || deep || moon || (pad && !l.guided));
    label(348., 76., "HDG", 12., muted);
    label(348., 98., val("%03.0f°", fmod(round(heading), 360.)), 16., bright);
    label(674., 76., "PIT", 12., muted, 1.);
    label(674., 98., val("%+.1f°", pitch), 16., bright, 1.);
    rect(350., 315., 322., 1., grid);
    label(349, 339,
          moon          ? "垂直"
          : pad         ? (l.inertial() ? "轨道" : "地表")
          : fall || pad ? "空速"
                        : "速度",
          14., muted);
    label(674, 339,
          deep          ? val("%.3f c", g.beta())
          : moon        ? val("%+.2f m/s", radar.speed.y)
          : fall || pad ? val("%.1f m/s", length(velocity) * 1000.)
                        : val("%.3f km/s", length(state.v)),
          19., moon && radar.clearance < 60. && radar.speed.y < -2.7 ? red : cyan, 1.);

    auto three = [&](int i, const std::string& s, int action, bool chosen) {
        keycap(720. + i * 106., 11., 102., 31., s, action, chosen);
    };
    auto pairKeys = [&](int row, const std::string& left, const std::string& right, int plus, int minus,
                        bool a = false, bool b = false) {
        keycap(721., 64. + row * 53., 153., 44., left, plus, a);
        keycap(881., 64. + row * 53., 153., 44., right, minus, b);
    };
    if (moon) {
        three(0, "手动", moonHand, m.program == Lander::Hand);
        three(1, g.lowFlight() ? "平移制动" : "逆速", GLFW_KEY_G, m.program == Lander::Retrograde);
        three(2, m.leg >= Lander::Rise ? "辅助上升" : "辅助下降", GLFW_KEY_F, m.program == Lander::Guide);
        pairKeys(0, "抬头", "低头", stickKey, stickKey + 1);
        pairKeys(1, "左倾", "右倾", moonLeft, moonRight);
        pairKeys(2, "左转", "右转", stickKey + 3, stickKey + 2);
        double angle = acos(std::clamp(cos(m.pitch) * cos(m.bank), -1., 1.)) * 180. / pi;
        label(722., 257., val("倾角  %.1f°", angle), 16.,
              angle > 18.35 && radar.clearance < 60. ? red : bright);
        label(1033., 257., radar.clearance > 1400. ? "坡度  —" : val("坡度  %.1f°", radar.grade * 180. / pi),
              16., radar.grade > .39 ? red : bright, 1.);
        if (m.crash)
            keycap(721., 293., 313., 51., "硬着陆    /    重试", GLFW_KEY_R, false, red);
        else if (m.seated)
            keycap(721., 293., 313., 51., "离开着陆器", GLFW_KEY_R);
        else if (g.onMars()) {
            keycap(721., 293., 153., 51., m.inflate ? "收回罩    B" : "展开罩    B", GLFW_KEY_B, m.inflate);
            if (m.safe())
                keycap(881., 293., 153., 51., "回到轨道    L", GLFW_KEY_L);
            else {
                label(958., 306., val("动压 %.2f kPa", radar.q * .001), 15., bright, .5);
                label(958., 331., val("减速 %.2f g", m.decel / 9.80665), 15., cyan, .5);
            }
        } else if (!g.lowFlight() && m.safe())
            keycap(721., 293., 313., 51., "接入月球轨道", GLFW_KEY_L);
        else {
            rect(722., 289., 311., 1., grid);
            label(877., 318., "接地    ↓ 2.7    横移 1.8 m/s", 16., cyan, .5);
        }
    } else if (orbit) {
        three(0, "姿态", navBank, ui.deck.bank == 0);
        three(1, "平移", translationBank, ui.deck.bank == 1);
        three(2, "转动", angleBank, ui.deck.bank == 2);
        if (locked) {
            label(878., 99., sequence ? "程序变轨" : "自动接驳", 22., cyan, .5);
            if (sequence) {
                auto& burn = route.program[0];
                bool live = route.continuous && burn.wait <= 1.e-9;
                label(878., 150.,
                      live ? val("关机  %.1f s", burn.remaining)
                           : val("点火  %.1f s", route.continuous ? burn.wait : route.burns[0].time),
                      19., amber, .5);
                label(878., 195., val("%.1f m/s", length(route.burns[0].dv)), 20., bright, .5);
                if (route.continuous) {
                    rect(735, 225, 286, 4, grid);
                    rect(735, 225, 286 * saturate(1. - burn.remaining / std::max(.00001, burn.duration)), 4,
                         amber);
                }
            } else {
                label(878., 150., g.toGate ? "虫洞入口" : "着陆区", 17., bright, .5);
                label(878., 198., val("%.0f km", length(aim) * orbitalScale(g.system)), 20., amber, .5);
            }
            keycap(721., 276., 313., 63., "切回手动", engineCut, false, amber);
        } else if (ui.deck.bank == 0) {
            int index[] = {2, 3, 4, 7, 5, 8, 6, 9, 1, 0};
            const char* names[] = {"顺行",   "逆行",     "径向外",   "径向内",   "法向",
                                   "反法向", "朝向目标", "背向目标", "姿态保持", "自由"};
            for (int i = 0; i < 10; i++) {
                int code = index[i];
                keycap(721. + (i % 2) * 160., 64. + (i / 2) * 48., 153., 40., names[i], holdKey + code,
                       f.hold == code,
                       i == 0   ? green
                       : i == 1 ? amber
                       : i == 6 ? lilac
                                : cyan);
            }
            keycap(721., 307., 153., 42.,
                   g.flight.martian ? "手动下降    L"
                   : g.flight.lunar ? (g.toGate ? "目标  地球" : "目标  月球")
                   : g.toGate       ? "目标  虫洞"
                                    : "目标  着陆区",
                   g.flight.martian ? GLFW_KEY_L : GLFW_KEY_G);
            keycap(881., 307., 153., 42.,
                   g.flight.martian        ? "辅助下降"
                   : g.system && !g.toGate ? "手动进近"
                                           : "自动接驳",
                   g.system && !g.toGate ? GLFW_KEY_L : GLFW_KEY_F);
        } else {
            bool jets = ui.deck.bank == 1;
            const char* translation[] = {"向上", "向下", "向右", "向左", "向前", "向后"};
            const char* angular[] = {"抬头", "低头", "右偏", "左偏", "右滚", "左滚"};
            auto names = jets ? translation : angular;
            for (int i = 0; i < 3; i++)
                pairKeys(i, names[i * 2], names[i * 2 + 1], stickKey + i * 2, stickKey + i * 2 + 1);
            label(878., 247., jets ? "按住微推  3.2 kN    Shift  四倍推力" : "按住操纵姿态", 15., cyan, .5);
            label(878., 279.,
                  val("%.2f°/s   %.2f°/s   %.2f°/s", f.omega.x * 180. / pi, -f.omega.y * 180. / pi,
                      -f.omega.z * 180. / pi),
                  14., muted, .5);
            keycap(721., 307., 313., 42., jets ? "保持姿态" : "停止转动", holdKey + 1, f.hold == 1);
        }
    } else if (pad || fall) {
        bool guide = pad ? l.guided : a.guide;
        label(723., 25., pad ? "发射制导" : "再入制导", 16., bright);
        keycap(886., 10., 150., 32., guide ? "自动" : "手动", GLFW_KEY_F, guide);
        if (pad && !l.running) {
            pairKeys(0, "降低轨道", "升高轨道", GLFW_KEY_DOWN, GLFW_KEY_UP);
            pairKeys(1, "方位  -15°", "方位  +15°", GLFW_KEY_LEFT, GLFW_KEY_RIGHT);
            label(878., 203., val("高度  %.0f km    方位  %03.0f°", l.target, l.heading), 17., bright, .5);
            label(878., 243.,
                  guide       ? (l.reachable ? val("预计余量  %.1f kg", l.predicted) : "推力或燃料不足")
                  : l.program ? "高度俯仰  /  手动节流"
                              : "手动  /  自由俯仰",
                  15., !guide || l.reachable ? cyan : red, .5);
            keycap(721., 288., 150., 54., "高度曲线", GLFW_KEY_O, l.program);
            keycap(881., 288., 153., 54., "返回泊位", GLFW_KEY_BACKSPACE);
        } else if (pad && !guide && !l.axes.classic) {
            auto& axes = l.axes;
            const char* modes[] = {"稳定", "顺行", "逆行", "径向", "水平", "法向"};
            for (int i = 0; i < 6; i++) {
                bool held = axes.hold == i + 1 && !l.program;
                keycap(720. + (i % 3) * 106., 59. + (i / 3) * 37., 102., 32., modes[i],
                       held ? holdKey : holdKey + i + 1, held);
            }
            for (int i = 0; i < 3; i++) {
                const char* axisButtons[] = {"抬头", "低头", "右偏", "左偏", "右滚", "左滚"};
                for (int j = 0; j < 2; j++)
                    keycap(720. + i * 106., 137. + j * 41., 102., 36., axisButtons[2 * i + j],
                           stickKey + 2 * i + j);
            }
            keycap(720., 227., 102., 39., "RCS", GLFW_KEY_R, axes.gas);
            keycap(826., 227., 102., 39., "微调", GLFW_KEY_CAPS_LOCK, axes.fine);
            keycap(932., 227., 102., 39., "俯仰表", GLFW_KEY_G, l.program);
            keycap(720., 284., 103., 59., axes.locked ? "已锁定" : "锁定", GLFW_KEY_L, axes.locked, amber);
            keycap(830., 284., 204., 59., l.level ? "释放飞船" : "一级分离", axes.locked ? 0 : GLFW_KEY_SPACE,
                   false, amber);
        } else {
            if (!guide) {
                pairKeys(0, fall ? "增大攻角" : "抬头", fall ? "减小攻角" : "低头", stickKey, stickKey + 1);
                pairKeys(1, fall ? "右倾" : "右转", fall ? "左倾" : "左转", stickKey + 2, stickKey + 3);
            } else {
                label(878., 96.,
                      fall ? val("攻角 %.1f°    倾侧 %+.1f°", a.attack, a.bank)
                           : val("目标轨道   %.0f km", l.target),
                      17., bright, .5);
                label(878., 143.,
                      fall ? val("热流  %.2f MW/m²", a.heat * 1.e-6) : val("发射方位   %03.1f°", l.heading),
                      16., amber, .5);
            }
            label(878., 205., fall ? val("下降率  %.1f m/s", a.down) : val("高度  %.1f km", l.altitude()), 16.,
                  cyan, .5);
            label(878., 244., fall ? val("伞面   %.0f %%", a.canopy * 100.) : val("飞行时间   %.1f s", l.age),
                  15., muted, .5);
            keycap(721., 290., 313., 52.,
                   fall      ? "中止再入"
                   : guide   ? "关机"
                   : l.level ? "释放飞船"
                             : "一级分离",
                   fall ? GLFW_KEY_R : GLFW_KEY_SPACE, false, amber);
        }
    } else {
        label(722., 25., "巡航", 16., cyan);
        label(1034., 25., g.cruiseName(), 16., bright, 1.);
        pairKeys(0, "抬头", "低头", stickKey, stickKey + 1);
        pairKeys(1, "右转", "左转", stickKey + 2, stickKey + 3);
        keycap(721., 184., 313., 45., g.autoNav ? "取消领航" : "自动领航", GLFW_KEY_F, g.autoNav);
        if (g.autoNav)
            keycap(721., 243., 313., 45., "按住加速航程", cruiseKey + 3);
        else {
            keycap(721., 243., 153., 45., "对准交会点", GLFW_KEY_Z, f.hold == 6);
            keycap(881., 243., 153., 45., "按住修正", cruiseKey + 4);
        }
        if (g.system == 1) {
            keycap(721., 302., 64., 45., "-", GLFW_KEY_PAGE_DOWN);
            label(878., 324., val("%.2f M", rings[g.drive.ring]), 17.,
                  rings[g.drive.ring] < stableOrbit ? amber : cyan, .5);
            keycap(970., 302., 64., 45., "+", GLFW_KEY_PAGE_UP);
        } else
            keycap(721., 302., 313., 45., "返回本地轨道", GLFW_KEY_J);
    }
    // A single, reachable row of bezel switches. No permanent heading bar.
    double y = 399.;
    if (moon) {
        if (g.lowFlight()) {
            keycap(0., y, 150., 40., "地形    M", GLFW_KEY_M);
            label(238., y + 19., val("%.2f m/s²", radar.gravity), 17., cyan, .5);
        } else {
            keycap(0., y, 150., 40., g.onMars() ? "火星    M" : "月图    M", GLFW_KEY_M);
            keycap(158., y, 160., 40.,
                   g.mapped()                            ? "测绘完成"
                   : g.surveyClock(g.surveyBody()) >= 0. ? "测绘中"
                                                         : "发射卫星",
                   GLFW_KEY_H, g.surveyClock(g.surveyBody()) >= 0.);
        }
    } else if (orbit || deep) {
        keycap(0., y, 150., 40., "星图    M", GLFW_KEY_M);
        bool remote = deep && g.localOrbit().status != Game::LocalOrbit::Ready;
        keycap(158., y, 160., 40., remote ? "返回    J" : "轨道    O", remote ? GLFW_KEY_J : GLFW_KEY_O);
    } else {
        label(14., y + 19., pad ? val("M+  %.1f s", l.age) : val("M+  %.1f s", a.age), 17., bright);
    }
    if (deep) {
        for (int i = 0; i < 4; i++)
            keycap(333. + i * 91., y, 85., 40., Drive::names[i], GLFW_KEY_1 + i, i == g.drive.gear);
    } else {
        bool disabled = orbit && (locked || power > .0);
        double rate = moon   ? m.rate
                      : pad  ? (l.running ? l.activeWarp : Ascent::rate[l.warp])
                      : fall ? a.activeWarp
                             : Orbit::rates[f.warp];
        keycap(333., y, 103., 40., "减速", disabled ? 0 : GLFW_KEY_COMMA);
        keycap(586., y, 103., 40., "加速", disabled ? 0 : GLFW_KEY_PERIOD);
        rect(441., y, 140., 40., dark);
        label(511., y + 20., locked ? "自动" : val("%.0f ×", rate), 17., cyan, .5);
    }
    keycap(708., y, 144., 40., "舷外    V", GLFW_KEY_V);
    keycap(860., y, 188., 40., "前视    Tab", GLFW_KEY_TAB);
}
} // namespace tide
