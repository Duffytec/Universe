#include "Palette.h"
#include <cstdio>
namespace tide {
namespace {
using CurveColor = Hud::Color;
constexpr CurveColor paper = palette::white, calm = palette::muted, signal = palette::ice,
                     gold = palette::amber, dark = palette::panel;
template <typename... A> std::string str(const char* f, A... a) {
    char b[128];
    snprintf(b, sizeof(b), f, a...);
    return b;
}
struct Plot {
    double x, y, w, h;
    Plot(double width, double height) : x(99.), y(height * .5 - 163.), w(width - 506.), h(344.) {}
};
} // namespace
void CurveEditor::begin(const Game& g) {
    *this = {};
    active = true;
    path = g.launch.turn;
    result = g.launch.forecast;
    edited = g.launch.customTurn;
    span = std::max(320., ceil(std::max(path.points.back().km, g.launch.target) / 80.) * 80.);
}
void CurveEditor::project(const Game& g) {
    result = g.launch.predictTurn(g.flight.mass(), path);
    dirty = false;
}
void CurveEditor::action(Game& g, int k) {
    auto& l = g.launch;
    if (!g.powered() || l.running || k == GLFW_KEY_ESCAPE || k == GLFW_KEY_O) {
        active = held = false;
        return;
    }
    if (k == GLFW_KEY_ENTER || k == GLFW_KEY_G) {
        if (dirty)
            project(g);
        l.turn = path;
        l.forecast = result;
        l.customTurn = edited;
        l.manual(true);
        l.armed = false;
        active = held = false;
        g.say("高度俯仰已接通   油门和分级由你控制");
        return;
    }
    if (k == GLFW_KEY_HOME) {
        auto a = l;
        a.tune(g.flight.mass());
        path = a.turn;
        result = a.forecast;
        dirty = edited = false;
        return;
    }
    if (k >= knotId && k < knotId + TurnProgram::count) {
        index = k - knotId;
        held = true;
        return;
    }
    if (k == GLFW_KEY_LEFT || k == GLFW_KEY_RIGHT) {
        index = std::clamp(index + (k == GLFW_KEY_LEFT ? -1 : 1), 0, TurnProgram::count - 1);
        return;
    }
    double h = (k == GLFW_KEY_D) - (k == GLFW_KEY_A);
    double a = (k == GLFW_KEY_W || k == GLFW_KEY_UP) - (k == GLFW_KEY_S || k == GLFW_KEY_DOWN);
    if (!a && !h)
        return;
    path.adjust(index, h * (path.points[index].km < 10. ? .1 : 1.), a * .5);
    span = std::max(span, path.points.back().km);
    edited = true;
    project(g);
}
void CurveEditor::drag(double x, double y, double w, double h) {
    if (!held)
        return;
    Plot a(w, h);
    auto p = path.points[index];
    double t = saturate((x - a.x) / a.w);
    double km = round(t * t * span * 10.) * .1;
    double pitch = round((90. - 120. * saturate((y - a.y) / a.h)) * 2.) * .5;
    path.adjust(index, km - p.km, pitch - p.pitch);
    dirty = edited = true;
}
void Hud::drawCurve(const Game& g, const Display& d) {
    auto& u = d.curve;
    Plot a(width, height);
    double top = height * .5 - 274., b = width - 344.;
    tile(0, 0, width, height, CurveColor{.004, .014, .025, .52});
    tile(32., top, width - 64., 548., dark);
    tile(32., top, 2.4, 548., signal);
    tile(b - 24, top + 24, 1., 500., CurveColor{.57, .76, .84, .16});
    text("俯仰程序", 61., top + 39., 23, paper);
    text(str("H   %.0f km      AZ   %03.0f°", g.launch.target, g.launch.heading), b - 55., top + 39., 15, calm,
         1.);
    auto px = [&](double km) { return a.x + sqrt(saturate(km / u.span)) * a.w; };
    auto py = [&](double pitch) { return a.y + a.h * (90. - pitch) / 120.; };
    for (int k = -30; k <= 90; k += 15) {
        double y = py(k);
        bool major = (k % 30 == 0);
        line(a.x - 7, y, a.x + a.w, y, k ? 1. : 1.6,
             CurveColor{.67, .802, .86, k ? (major ? .15f : .061f) : .419f});
        if (major)
            text(str("%d°", k), a.x - 13, y, 14, calm, 1.);
    }
    for (double h : {0., 5., 20., 50., 100., 150., 220., 300., 400., 500., 600., 700.}) {
        if (h > u.span)
            break;
        double x = px(h);
        line(x, a.y, x, a.y + a.h + 7., 1., CurveColor{.69, .81, .88, .098});
        text(str("%.0f", h), x, a.y + a.h + 22., 14, calm, .5);
    }
    text("km", a.x + a.w + 12., a.y + a.h + 22., 13, calm);
    auto knot = u.path.points[u.index];
    double selX = px(knot.km), selY = py(knot.pitch);
    line(selX, a.y, selX, a.y + a.h, 1., CurveColor{1., .683, .287, .343});
    line(a.x, selY, selX, selY, 1., CurveColor{1., .683, .287, .343});
    double x = a.x, y = py(90.);
    for (int j = 1; j <= 264; j++) {
        double t = j / 264., xx = a.x + a.w * t, yy = py(u.path.at(t * t * u.span));
        line(x, y, xx, yy, 5.9, CurveColor{.17, .99, .88, .091});
        line(x, y, xx, yy, 1.8, signal);
        x = xx;
        y = yy;
    }
    for (int j = 0; j < TurnProgram::count; ++j) {
        auto p = u.path.points[j];
        x = px(p.km);
        y = py(p.pitch);
        bool hover = hotspot(x - 11., y - 11., 22., 22., knotId + j);
        if (hover || j == u.index)
            circle(x, y, 11., j == u.index ? gold : paper, 1.1, 32);
        dot(x, y, 6., j == u.index ? gold : signal);
        dot(x, y, 3.5, dark);
    }
    text("拖动节点", 63, top + 507., 15, paper);
    text("左右选点      A / D 高度      W / S 俯仰", 164, top + 507., 14, calm);
    button(b - 189, top + 487, 130, 40, "恢复推荐", GLFW_KEY_HOME);
    text(str("节点    %02d / %02d", u.index + 1, TurnProgram::count), b, top + 42., 16, signal);
    double r = width - 55.;
    auto nudge = [&](double y, const char* s, std::string val, int left, int right) {
        text(s, b, y, 14., calm);
        button(b + 63., y - 19., 37, 38, "-", left);
        text(val, b + 167, y, 19., paper, .5);
        button(r - 37, y - 19., 37, 38, "+", right);
    };
    nudge(top + 101., "高度", str("%.1f km", knot.km), GLFW_KEY_A, GLFW_KEY_D);
    nudge(top + 158., "俯仰", str("%+.1f°", knot.pitch), GLFW_KEY_S, GLFW_KEY_W);
    tile(b, top + 202., r - b, 1., CurveColor{.71, .795, .834, .24});
    auto& t = u.result;
    CurveColor state = t.closed ? signal : gold;
    text(u.dirty ? "松开预演" : "全推力预演", b, top + 240., 16, calm);
    text(u.dirty ? "..." : t.closed ? "闭合" : "未入轨", r, top + 240., 16, state, 1.);
    auto row = [&](double y, const char* name, std::string value, CurveColor c) {
        text(name, b, top + y, 14., calm);
        text(u.dirty ? "..." : value, r, top + y, 17., c, 1.);
    };
    row(282., "Ap / Pe", str("%.0f / %.0f km", t.high, t.low), state);
    row(316., "径向速度", str("%+.1f m/s", t.vr), paper);
    row(350., "动压峰值", str("%.1f kPa", t.maximum * .001), paper);
    row(384., "参考关机", str("T + %.1f s", t.elapsed), paper);
    text("自行节流、分级和关机", b, top + 435., 15., gold);
    button(b, top + 480., 78., 43., "取消", GLFW_KEY_ESCAPE);
    button(b + 87., top + 480., r - b - 87., 43., "接通俯仰    Enter", GLFW_KEY_ENTER, true);
}
} // namespace tide
