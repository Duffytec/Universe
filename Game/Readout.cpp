#include "Palette.h"
#include <cstdio>

namespace tide {
using namespace palette;

void Hud::haze(double x, double y, double w, double h, double alpha) {
    // A radial luma falloff only behind a readout. The sky and the centre
    // of the screen remain free of full-width strips during exploration.
    tile(x - w, y - h, w * 2, h * 2, fade(night, alpha), -.9f, 0, .8f, 1);
}

void Hud::label(std::string_view s, double x, double y, double size, Color c, double align) {
    if (s.empty() || c.a < .003f)
        return;
    if (align)
        x -= align * measure(s, size);
    text(s, x + .45, y + 1.3, size, fade(night, c.a * .93));
    text(s, x, y, size, c);
}

void Hud::arc(double x, double y, double r, double start, double sweep, double thick, Color color, int steps) {
    if (std::abs(sweep) * r < .4 || color.a < .003f)
        return;
    int count = steps > 0 ? steps : std::clamp(int(std::ceil(std::abs(sweep) * std::sqrt(r * 1.6))), 2, 120);
    double u = std::cos(start), v = std::sin(start), s = std::sin(sweep / count), c = std::cos(sweep / count);
    for (int i = 0; i < count; i++) {
        double a = u * c - v * s, b = u * s + v * c;
        line(x + r * u, y + r * v, x + r * a, y + r * b, thick, color);
        u = a;
        v = b;
    }
}

// Fixed pitch numerals, optical centring, and sub-pixel slant on the
// road speed scale. The source is a single channel next to the title.
double Hud::digits(std::string_view s, double x, double y, double h, Color c, double align, double lean) {
    auto size = [=](char n) {
        return h * (n == '.' ? .274 : n == ' ' ? .2 : (n == '+' || n == '-') ? .56 : .702);
    };
    double w = 0;
    for (char n : s)
        w += size(n);
    x -= w * align;
    for (char n : s) {
        const double mid = x + size(n) * .5;
        if (n == '.') {
            dot(mid - lean * h * .42, y + h * .433 + 1.2, h * .09, fade(night, .66), 10);
            dot(mid - lean * h * .42, y + h * .433, h * .085, c, 12);
        } else if (n == '-' || n == '+') {
            line(mid - .194 * h, y, mid + .194 * h, y, .099 * h, c);
            if (n == '+')
                line(mid, y - .194 * h, mid, y + .194 * h, .099 * h, c);
        } else if (n >= '0' && n <= '9') {
            const double top = y - h * .636, bottom = y + h * .697;
            const float u0 = (320.f + 64.f * float(n - '0')) * du / 40.f, u1 = u0 + du * 1.6f;
            const float v0 = 1.f - dv * 3.f, v1 = 1.f - dv * .6f;
            const float l = float(mid - h * .42), r = float(mid + h * .42);
            const float shift = float(lean * h * .665);
            auto stamp = [&](double dy, Color ink) {
                Point a{l + shift, float(top + dy), u0, v0, ink}, b{r + shift, float(top + dy), u1, v0, ink};
                Point d{l - shift, float(bottom + dy), u0, v1, ink},
                    e{r - shift, float(bottom + dy), u1, v1, ink};
                points.insert(points.end(), {a, b, e, e, d, a});
            };
            stamp(std::max(1.25, .036 * h), fade(night, c.a * .65));
            stamp(0., c);
        }
        x += size(n);
    }
    return w;
}

void Hud::icon(Symbol symbol, double x, double y, double r, Color c) {
    const double u = r * .1, pen = std::clamp(r * .156, 1.25, 2.8);
    auto chain = [&](std::initializer_list<std::pair<double, double>> path) {
        auto a = *path.begin();
        for (auto b : path) {
            if (a != b)
                line(x + u * a.first, y + u * a.second, x + u * b.first, y + u * b.second, pen, c);
            a = b;
        }
    };
    auto ring = [&](double a, double b, double radius) {
        circle(x + a * u, y + b * u, radius * u, c, pen, 24);
    };
    switch (symbol) {
    case Symbol::Bolt:
        chain({{2, -10}, {-6, 1}, {.5, 1}, {-2, 10}, {6, -1}, {-.5, -1}, {2, -10}});
        break;
    case Symbol::Bearing:
    case Symbol::Launch:
        chain({{-8, 8}, {0, -9}, {8, 8}, {0, 4}, {-8, 8}});
        break;
    case Symbol::Down:
        chain({{0, -9}, {0, 6}});
        chain({{-6, 0}, {0, 6}, {6, 0}});
        chain({{-9, 9}, {9, 9}});
        break;
    case Symbol::Wheel:
        ring(0, 0, 9);
        ring(0, 0, 2.1);
        chain({{0, 2}, {0, 9}});
        chain({{-9, -2}, {-1, 0}});
        chain({{1, 0}, {9, -2}});
        break;
    case Symbol::Rotor:
        for (int i : {-1, 1})
            for (int j : {-1, 1}) {
                ring(i * 6, j * 6, 3.34);
                chain({{0, 0}, {i * 4., j * 4.}});
            }
        dot(x, y, r * .2, c);
        break;
    case Symbol::Anchor:
        ring(0, -7, 2.6);
        chain({{0, -4}, {0, 9}});
        chain({{-5, -2}, {5, -2}});
        chain({{-9, 1}, {-7, 5}, {0, 9}, {7, 5}, {9, 1}});
        break;
    case Symbol::Risk:
        chain({{-9, 7}, {0, -9}, {9, 7}, {-9, 7}});
        chain({{0, -3}, {0, 1}});
        dot(x, y + 4 * u, u * 1.02, c, 8);
        break;
    case Symbol::Eye:
        chain({{-10, 0}, {-6, -5}, {0, -7}, {6, -5}, {10, 0}, {6, 5}, {0, 7}, {-6, 5}, {-10, 0}});
        ring(0, 0, 3);
        break;
    case Symbol::Wave:
        for (double d : {-4., 2.})
            chain({{-10, d + 3}, {-7, d + 2}, {-2, d - 2}, {1, d - 2}, {6, d + 2}, {10, d + 2}});
        break;
    case Symbol::Time:
        ring(0, 0, 9);
        chain({{0, -6}, {0, 0}, {4, 3}});
        break;
    case Symbol::Goal:
        ring(0, -3, 2.6);
        arc(x, y - 3 * u, 6.4 * u, pi * .83, 1.34 * pi, pen, c);
        chain({{-5.5, .25}, {0, 9}, {5.5, .25}});
        break;
    case Symbol::Ski:
        for (double a : {-3., 3.})
            chain({{a - 4, 9}, {a + 2, -6}, {a + 5, -9}});
        break;
    case Symbol::Cargo:
        chain({{-8, -5}, {0, -9}, {8, -5}, {8, 5}, {0, 9}, {-8, 5}, {-8, -5}, {0, -1}, {8, -5}});
        chain({{0, -1}, {0, 9}});
        break;
    case Symbol::Route:
        ring(-6, 6, 2.7);
        ring(6, -6, 2.7);
        chain({{-3.5, 6}, {5, 6}, {7, 4}, {7, 2}, {5, 0}, {-5, 0}, {-7, -2}, {-7, -4}, {-5, -6}, {3.5, -6}});
        break;
    case Symbol::Radio:
        for (double rad : {4., 8., 12.})
            arc(x, y + 6. * u, u * rad, pi * 1.24, pi * .52, pen, c);
        dot(x, y + 6 * u, 1.3 * u, c, 10);
        break;
    case Symbol::Planet:
        ring(0, 0, 7.6);
        chain({{-6, -1}, {-11, 4}, {-11, 6}, {-8, 6}, {6, 0}, {11, -5}, {10, -6}, {6, -6}});
        break;
    case Symbol::Settings:
        for (double row : {-6., 0., 6.}) {
            const double knob = row ? -3. : 4.;
            chain({{-9., row}, {knob - 2., row}});
            chain({{knob + 2., row}, {9., row}});
            ring(knob, row, 2.2);
        }
        break;
    case Symbol::Exit:
        chain({{1, -8}, {-7, -8}, {-7, 8}, {1, 8}});
        chain({{-2, 0}, {9, 0}});
        chain({{4, -5}, {9, 0}, {4, 5}});
        break;
    case Symbol::Arrow:
        chain({{-9, 0}, {8, 0}});
        chain({{2, -6}, {8, 0}, {2, 6}});
        break;
    case Symbol::Compass:
        ring(0, 0, 9);
        chain({{5, -5}, {2, 2}, {-5, 5}, {-2, -2}, {5, -5}});
        break;
    case Symbol::Ship:
        chain({{-9, 7}, {-6, -1}, {0, -9}, {6, -1}, {9, 7}, {0, 4}, {-9, 7}});
        chain({{0, -9}, {0, 4}});
        break;
    case Symbol::Pause:
        chain({{-3, -7}, {-3, 7}});
        chain({{3, -7}, {3, 7}});
        break;
    }
}

// A single status + one supporting value replaces per-frame control tables.
void Hud::ribbon(Symbol sym, std::string_view a, std::string_view b, double x, double y, Color c, bool right) {
    if (a.empty())
        return;
    const double w = std::max(measure(a, 17.), measure(b, 13.8));
    double left = right ? x - w - 41 : x;
    double yy = b.empty() ? y : y - 9.;
    haze(left + w * .5 + 18, y, w + 123, b.empty() ? 65 : 94, .88);
    double star = right ? x - 12 : left + 12;
    icon(sym, star, y, 11.4, c);
    double edge = right ? x - 36 : left + 36;
    label(a, edge, yy, 17., white, right ? 1 : 0);
    if (!b.empty())
        label(b, edge, y + 14., 13.8, c, right ? 1 : 0);
}
void Hud::controls(std::string_view s, double y, double strength) {
    if (s.empty() || strength <= .01)
        return;
    double size = std::min(14.6, (width - 543.) / std::max(1., measure(s, 1)));
    double span = measure(s, size) * .5 + 14.;
    auto c = fade(night, strength * .74);
    shadeEdge(width * .5 - span, y - 15, span * 2, 30, c, c);
    for (int k : {-1, 1})
        shadeEdge(width * .5 + span * k, y - 15, k * 38., 30, c, fade(c, 0.));
    label(s, width * .5, y - .5, size, fade(white, strength), .5);
}
void Hud::notification(const Game& g, double y) {
    if (g.toastTime <= 0. || g.message.empty())
        return;
    double opacity = smooth(g.toastTime / .32);
    double size = std::min(15.75, (width - 578.) / std::max(1., measure(g.message, 1.)));
    double half = measure(g.message, size) * .5 + 12.;
    y -= 5. * (1. - opacity);
    auto bg = fade(night, .78 * opacity);
    tile(width * .5 - half, y - 16., half * 2, 32., bg);
    for (int side : {-1, 1})
        shadeEdge(width * .5 + side * half, y - 16., side * 39., 32., bg, fade(bg, 0.));
    label(g.message, width * .5, y - .5, size, fade(white, opacity), .5);
}
void Hud::battery(double x, double y, double fraction, bool charge) {
    const double f = saturate(fraction);
    auto c = charge ? ice : f < .12 ? alarm : f < .24 ? amber : white;
    double left = x - 81;
    for (double dy : {-6., 6.})
        tile(left, y + dy - .7, 24, 1.4, c);
    for (double dx : {0., 22.6})
        tile(left + dx, y - 5.5, 1.4, 11., c);
    tile(left + 25.4, y - 2.85, 1.7, 5.7, c);
    tile(left + 3., y - 3.42, 18 * f, 6.84, c);
    char t[16];
    std::snprintf(t, sizeof t, "%.0f%%", f * 100.);
    label(t, x, y - .6, 16.4, c, 1.);
    if (charge)
        icon(Symbol::Bolt, left - 15, y, 9.1, ice);
}
void Hud::legend(const Game& g, const Display& ui, double y) {
    if (!ui.expanded())
        return;
    std::string_view s;
    if (g.sailing())
        s = "W S 推进    A D 操舵    空格 制动    B 电芯    M 地图    J 自动    E 离座";
    else if (g.mode == Mode::Car)
        s = ui.roadMode(g) ? "W S 驱动    空格 制动    M 地图    N 路线    J 自动    Z 防滑    C 下车"
                           : "W S 驱动    A D 转向    空格 制动    Z 防滑    C 步行";
    else if (g.mode == Mode::Drone)
        s = g.quad.stopped ? "G 启动    [ ] 换机    J 自动    M 地图    V 返回"
            : g.quad.mode == Quad::Height
                ? "空格 Ctrl 升降    Q E 偏航    Z 模式    F 视角    M 地图    J 自动    V 返回"
                : "空格 Ctrl 油门    Q E 偏航    Z 模式    X 定高    V 返回";
    else if (g.ski.on)
        s = "W 撑杖    S 制动    A D 压刃    Shift 收身    空格 起跳    G 卸板";
    else if (g.swim.wet > .32)
        s = "WASD 划水    空格 上浮    Ctrl 下潜    Shift 加速    R 回收";
    else if (g.onRock())
        s = g.onMars() ? "WASD 移动    空格 跳跃    C 火星车    M 地图"
                       : "WASD 移动    空格 跳跃    C 月球车    M 地图";
    else if (g.alpine)
        s = "1 雪脊    2 中站    3 主峰    G 滑雪    P 返回";
    else if (g.system == 1)
        s = "Y 等浪    R 回收    T 快进    E 交互    V 无人机    M 地图";
    else if (g.system == 2)
        s = "E 采样    C 勘探车    V 无人机    M 地图    I 打印";
    else if (g.atYard())
        s = "E 交互    Q 配送机器人    I 打印    K 采集    C 汽车    V 无人机    M 地图";
    else if (g.mode == Mode::Foot)
        s = g.stage >= 2 ? "E 交互    I 打印    K 采集    C 汽车    V 无人机    P 雪岭    M 地图"
            : g.stage    ? "E 交互    I 打印    K 采集    C 汽车    P 雪岭    M 地图"
                         : "E 交互    I 打印    K 采集    P 雪岭    M 地图    F1 操作";
    controls(s, y);
}
} // namespace tide
