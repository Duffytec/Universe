#include "Palette.h"
#include "Coast.h"
#include "Survey.h"
#include <cstdio>
#include <cctype>
#include <array>
#include <cmath>
#include <utility>
#include "RangeDeck.h"
namespace tide {
namespace {
using Color = Hud::Color;
constexpr Color paper = palette::white, muted = palette::muted, mint = palette::ice, gold = palette::amber,
                navy = palette::panel, divider = palette::rule, grid = palette::grid, dark = palette::glass;
Color alpha(Color a, double opacity) {
    a.a = float(opacity);
    return a;
}
template <class... T> std::string f(const char* s, T... args) {
    char buf[188];
    std::snprintf(buf, sizeof(buf), s, args...);
    return buf;
}
std::string range(double km) {
    if (km > au * .045)
        return f("%.3f AU", km / au);
    if (km > 100000.)
        return f("%.2f 万 km", km / 10000.);
    return f("%.0f km", km);
}
double mapScale(const Game& g, double zoom, double h) {
    return h * zoom / localSpan(g);
}
V mapOrigin(const Game& g, const Display& d) {
    V p = !g.streaming() ? V{} : d.pointAway ? g.mapPoint({d.angle, d.incline}) : g.active().pos;
    return p + V(d.panX, 0., d.panZ);
}
double surfaceRadius(const Game& g) {
    return g.system ? bodies[home(g.system)].radiusKm * 1000. : sphereM;
}
double orientation(const Game& g, V p, double span) {
    if (g.system || span >= 700000.)
        return 0.;
    return gridNorth(g.alpine ? valleyOrigin() + p : p) * (1. - smooth((span - 130000.) / 570000.));
}
struct Rectangle {
    double x, y, w, h;
    bool overlaps(const Rectangle& b) const {
        return x <= b.x + b.w && x + w >= b.x && y <= b.y + b.h && y + h >= b.y;
    }
};
} // namespace
bool Hud::hotspot(double x, double y, double w, double h, int code) {
    if (!panelState)
        return false;
    HotArea b{x, y, w, h, code};
    if (code)
        panelState->actions.push_back(b);
    return b.has(panelState->pointerX * width, panelState->pointerY * height);
}
void Hud::button(double x, double y, double w, double h, const std::string& label, int code, bool selected) {
    bool over = hotspot(x, y, w, h, code);
    // The painted rectangle and the actual pointer target share a boundary.
    // A selection has a high contrast rail even without colour perception.
    if (selected && w > 155. && h >= 37. &&
        (code == GLFW_KEY_ENTER || code == GLFW_KEY_J || code == GLFW_KEY_F)) {
        tile(x, y, w, h, over ? paper : mint);
        text(label, x + w * .5, y + h * .49, std::min(16.5, (w - 26.) / std::max(.1, measure(label, 1.))),
             palette::night, .5);
        return;
    }
    Color fill = over ? paper : selected ? palette::selected : palette::key;
    Color glyph = over ? palette::night : selected ? mint : paper;
    tile(x, y, w, h, fill);
    if (selected)
        tile(x, y, 2.7, h, over ? palette::night : mint);
    double size = std::min({h >= 39. ? 16.2 : 15., h * .58, (w - 9.) / std::max(.01, measure(label, 1.))});
    text(label, x + w * .5, y + h * .485, size, glyph, .5);
}
void Hud::dot(double x, double y, double r, Color color, int steps) {
    if (r < 1.4) {
        tile(x - r, y - r, 2 * r, 2 * r, color);
        return;
    }
    Point a{float(x), float(y), -1, 0, color}, b{float(x + r), float(y), -1, 0, color};
    const double angle = 2. * pi / std::max(3, steps), co = cos(angle), si = sin(angle);
    double dx = r, dy = 0.;
    for (int j = 1; j <= steps; ++j) {
        const double next = co * dx - si * dy;
        dy = si * dx + co * dy;
        dx = next;
        Point c{float(x + dx), float(y + dy), -1, 0, color};
        points.push_back(a);
        points.push_back(b);
        points.push_back(c);
        b = c;
    }
}

void Hud::drawStars(const Game& g, const Catalog& cat, const Display& u, double cx, double cy, double pane) {
    double mag = std::min(pane / 24., height / 16.4) * u.zoom;
    V centre = origin[g.system];
    if (u.star >= 0 && u.star < int(cat.stars.size())) {
        auto& target = cat.stars[u.star];
        centre = {target.x, target.y, target.z};
    }
    V x(cos(u.angle), sin(u.angle), 0.);
    V y(-sin(u.angle) * sin(u.incline), cos(u.angle) * sin(u.incline), cos(u.incline));
    V view = unit(x.Cross(y));
    double depthPlane = std::max(14., height / mag * 2.48);
    auto perspective = [&](double depth) { return 1. / std::clamp(1. - depth / depthPlane, .48, 2.1); };
    auto project = [&](V p) {
        p = p - centre;
        double m = perspective(p.Dot(view)) * mag;
        return V(cx + p.Dot(x) * m, cy - p.Dot(y) * m, 0);
    };
    std::array<std::pair<V, int>, 6> ticks;
    size_t tickCount = 0;
    for (double r : {2., 4., 8., 12., 16., 24.}) {
        if (r * mag > pane * 1.34)
            continue;
        V last{};
        for (int j = 0; j <= 144; ++j) {
            double a = j * pi / 72.;
            V p = project(centre + V(r * cos(a), r * sin(a), 0));
            if (j && p.x > 12. && p.x < pane - 9 && p.y > 84 && p.y < height - 57)
                line(last.x, last.y, p.x, p.y, 1., alpha(mint, .115 + .116 * std::max(0., sin(a - u.angle))));
            if (j % 6 == 0 && p.x > 14 && p.x < pane - 12 && p.y > 92 && p.y < height - 65) {
                V dir = unit(p - V(cx, cy, 0.));
                line(p.x, p.y, p.x + dir.x * 4., p.y + dir.y * 4., 1., alpha(mint, .37));
            }
            last = p;
        }
        if (last.x < pane - 71 && last.y > 85 && last.y < height - 71)
            ticks[tickCount++] = {last, int(r)};
    }
    auto a = project(origin[0]), b = project(origin[g.route]);
    double d = length(a - b);
    if (d > 2 && std::abs(a.x - cx) < pane * 3. && std::abs(b.x - cx) < pane * 3.) {
        int n = std::clamp(int(d / 6.), 3, 380);
        for (int j = 0; j < n; j += 2) {
            V p = mix(a, b, j / double(n)), q = mix(a, b, (j + 1.) / n);
            if (p.x > 12 && p.x < pane - 11 && p.y > 86 && p.y < height - 63)
                line(p.x, p.y, q.x, q.y, 2., gold);
        }
    }
    int nearest = -1;
    double best = 121., mx = u.pointerX * width, my = u.pointerY * height;
    std::vector<Rectangle> labels;
    int found = u.search ? cat.lookup(u.query) : -1;
    V selected;
    auto starPos = [&](int i) {
        const auto& s = cat.stars[i];
        return V(s.x, s.y, s.z);
    };
    auto starName = [&](int i) -> std::string {
        for (auto& n : cat.names)
            if (int(n.index) == i)
                return n.name;
        return "HYG " + std::to_string(cat.stars[i].id);
    };
    // Round the candidate volume up so a smooth wheel zoom does not
    // rescan the entire database on every animation frame.
    const double maxD = std::min(122., std::max(24., ceil((pane / mag * 1.32) / 8.) * 8.));
    if (skyCache.radius != maxD || skyCache.selected != u.star || skyCache.system != g.system) {
        skyCache.radius = maxD;
        skyCache.selected = u.star;
        skyCache.system = g.system;
        auto& list = skyCache.points;
        list.clear();
        for (int k = 0; k < int(cat.stars.size()); ++k) {
            const auto& star = cat.stars[k];
            V delta = starPos(k) - centre;
            double len2 = delta.GetSquaredLength();
            if (len2 > maxD * maxD || (len2 > 73. && star.absmag > 7.3 && k != u.star))
                continue;
            double heat = saturate((star.ci + .14) / 1.95);
            double lum = saturate(1. - star.absmag * .102) / (1. + len2 * .0017);
            Color col{float(.593 + .407 * std::min(1., heat * 2.3)), float(.803 - .169 * heat),
                      float(1. - .59 * heat), float(.36 + lum * .64)};
            list.push_back({delta, col, 1.9 + lum * 2.9, k});
        }
    }
    int visible = 0;
    for (const auto& star : skyCache.points) {
        double q = perspective(star.offset.Dot(view));
        double px = cx + star.offset.Dot(x) * mag * q, py = cy - star.offset.Dot(y) * mag * q;
        if (px < 10. || px > pane - 10. || py < 87. || py > height - 66.)
            continue;
        ++visible;
        double radius = star.radius * std::clamp(q * .94 + .27, .76, 1.64);
        auto col = star.color;
        col.a = float(std::min(1., col.a * (.48 + .64 * q)));
        if (radius > 3.14) {
            double r = radius * 3.64;
            tile(px - r, py - r, 2. * r, 2. * r, alpha(col, std::min(.23, (radius - 2.9) * .087)), -.9f, 0, .8f,
                 1.);
        }
        tile(px - radius, py - radius, 2. * radius, 2. * radius, col, -.9f, 0, .8f, 1.);
        if (radius > 4.)
            tile(px - 1.98, py - 1.98, 3.96, 3.96, alpha(paper, .93), -.9f, 0, .8f, 1.);
        double dx = px - mx, dy = py - my, dist = dx * dx + dy * dy;
        if (dist < best) {
            nearest = star.index;
            best = dist;
        }
    }
    // Reserve the symbols first. Candidate label slots are tried in a
    // deterministic order, so selected names never hide another system.
    labels.reserve(32);
    auto occupied = [&](Rectangle box) {
        return box.x < 8 || box.x + box.w > pane - 8 || box.y < 84 || box.y + box.h > height - 66 ||
               std::any_of(labels.begin(), labels.end(), [&](const Rectangle& b) { return b.overlaps(box); });
    };
    auto mark = [&](V p, Color c, bool diamondIcon, bool active) {
        if (diamondIcon)
            diamond(p.x, p.y, 8, c);
        else
            circle(p.x, p.y, 8, c, 1.8);
        dot(p.x, p.y, 2.85, c);
        if (active)
            circle(p.x, p.y, 14, alpha(c, .56), 1);
        double r = active ? 15. : 10.;
        labels.push_back({p.x - r, p.y - r, r * 2, r * 2});
    };
    auto caption = [&](V p, const std::string& title, Color color, int side, bool selectedLabel) {
        double size = selectedLabel ? 15. : 16., w = measure(title, size) + (selectedLabel ? 20. : 12.);
        double h = selectedLabel ? 28. : 24.;
        for (double row : {0., -1., 1., -2., 2.}) {
            for (int sign : {side, -side}) {
                double xx = sign > 0 ? p.x + 21. : p.x - 21. - w, yy = p.y + row * (h + 4.);
                Rectangle bounds{xx - 4, yy - h * .5 - 3, w + 8, h + 6};
                if (occupied(bounds))
                    continue;
                labels.push_back(bounds);
                tile(xx, yy - h * .5, w, h, selectedLabel ? navy : dark);
                text(title, xx + w * .5, yy, size, color, .5);
                return;
            }
        }
    };
    std::array<bool, 3> seen{};
    for (int j = 0; j < 3; ++j) {
        V p = project(origin[j]);
        if (p.x < 10. || p.x > pane - 12. || p.y < 89 || p.y > height - 75)
            continue;
        seen[j] = true;
        mark(p, g.system == j ? mint : gold, j == 1, j == g.system);
    }
    if (u.star > 0 && u.star < int(cat.stars.size()) && cat.stars[u.star].id != 70666) {
        V p(cx, cy, 0);
        mark(p, mint, false, true);
        caption(p, starName(u.star), mint, 1, true);
    }
    for (int j = 0; j < 3; ++j)
        if (seen[j]) {
            std::string label = j == 0 ? "太阳系" : j == 1 ? "回声  ·  虚构" : "比邻星";
            caption(project(origin[j]), label, j == g.system ? mint : gold, j == 2 ? -1 : 1, false);
        }
    for (size_t j = 0; j < tickCount; ++j) {
        auto& [p, r] = ticks[j];
        Rectangle b{p.x, p.y - 20, 51, 21};
        if (occupied(b))
            continue;
        labels.push_back(b);
        text(f("%d pc", r), p.x + 3, p.y - 10, 12, muted);
    }
    int count = 0;
    for (const auto& name : cat.names) {
        int k = int(name.index);
        if (!k || k == u.star || cat.stars[k].id == 70666)
            continue;
        V pos = starPos(k);
        if ((pos - centre).GetSquaredLength() > maxD * maxD)
            continue;
        V p = project(pos);
        const char* local = Catalog::localName(name.name);
        const std::string& title = local[0] ? std::string(local) : name.name;
        double w = measure(title, 13.) + 16;
        if (p.x < 16 || p.x > pane - w - 24 || p.y < 111 || p.y > height - 95)
            continue;
        Rectangle bounds = {p.x + 3, p.y - 23, w + 13, 31};
        if (occupied(bounds))
            continue;
        labels.push_back(bounds);
        V base = project({pos.x, pos.y, centre.z});
        double delta = length(p - base);
        if (delta > 18. && delta < 212. && base.x > 15. && base.x < pane - 14. && base.y > 95. &&
            base.y < height - 92.) {
            line(p.x, p.y, base.x, base.y, 1., alpha(mint, .21));
            circle(base.x, base.y, 2., alpha(mint, .48), .88, 9);
        }
        text(title, p.x + 10, p.y - 5, 13., muted);
        hotspot(bounds.x, bounds.y, bounds.w, bounds.h, pickStar + k);
        if (++count >= 17)
            break;
    }
    if (nearest >= 0) {
        auto h = project(starPos(nearest));
        circle(h.x, h.y, 8, alpha(paper, .9), 1.5);
        hotspot(h.x - 12, h.y - 12, 24, 24, pickStar + nearest);
    }
    int id = u.search ? found : nearest >= 0 ? nearest : u.star;
    if (id < 0 && g.system == 2)
        id = cat.lookup("70666");
    u.starMatch = found;
    if (id < 0 || id >= int(cat.stars.size()))
        id = 0;
    selected = starPos(id);
    double x0 = pane + 23;
    auto& record = cat.stars[id];
    double pc = length(selected - origin[g.system]), t = cat.colorTemperature(id);
    chart.set("stellarData", V(record.ci, record.absmag, cat.hasColor(id) ? 1. : 0.));
    auto label = starName(id);
    if (const char* cn = Catalog::localName(label); cn[0])
        label = std::string(cn) + "   " + label;
    text(label, x0, 114, std::min(23., 146. / std::max(1., measure(label, 1))), paper);
    text(f("HYG %u", record.id), x0, 148, 14, muted);
    auto spec = cat.spectralClass(id);
    text(*spec ? spec : "未知光谱", x0, 177, 16, mint);
    text(f("%.3f", pc * 3.26156), x0, 231, 35, paper);
    text("光年", width - 27, 236, 16, mint, 1.);
    tile(x0, 263, width - x0 - 23, 1, divider);
    auto field = [&](double y, const char* title, const std::string& value) {
        text(title, x0, y, 14., muted);
        text(value, width - 25, y, 15., paper, 1.);
    };
    field(286, "相对距离", f("%.3f pc", pc));
    field(318, "绝对星等", f("%.2f", record.absmag));
    field(350, "色指数  B-V", cat.hasColor(id) ? f("%.3f", record.ci) : "未知");
    field(382, "估算色温", t > 0. ? f("%.0f K", t) : "未知");
    field(414, "当前星域", g.system ? g.system == 1 ? "回声" : "比邻星" : "太阳系");
    text(f("%d 颗可见", visible), pane - 32, height - 34, 13., muted, 1.);
    if (u.search) {
        tile(x0, 455, 269, 42, palette::selected);
        tile(x0, 495, 269, 2, mint);
        text(u.query.empty() ? "星名或 HYG 编号" : u.query + "_", x0 + 12, 476,
             std::min(17., 17. * 242. / std::max(1., measure(u.query + "_", 17))), paper);
        if (found >= 0)
            hotspot(x0, 504, 106, 43, GLFW_KEY_ENTER);
        std::array<int, 3> ids{-1, -1, -1};
        int n = 0;
        auto append = [&](int k) {
            if (k >= 0 && n < int(ids.size()) && std::find(ids.begin(), ids.end(), k) == ids.end())
                ids[n++] = k;
        };
        if (!u.query.empty()) {
            append(found);
            for (auto& a : cat.names) {
                auto fold = [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); };
                if (std::search(a.name.begin(), a.name.end(), u.query.begin(), u.query.end(), fold) !=
                        a.name.end() ||
                    std::string_view(Catalog::localName(a.name)).find(u.query) != std::string_view::npos)
                    append(int(a.index));
                if (n == 3)
                    break;
            }
        } else
            for (auto key : {"Vega", "Sirius", "70666"})
                append(cat.lookup(key));
        for (int j = 0; j < n; j++) {
            int k = ids[j];
            double y = 554. + j * 30.;
            bool over = hotspot(x0, y - 14, 269, 28, pickStar + k);
            auto s = starName(k);
            auto local = Catalog::localName(s);
            text(local[0] ? local : s, x0, y, std::min(14., 155. / std::max(1., measure(s, 1))),
                 over || k == found ? mint : paper);
            text(f("%.2f 光年", length(starPos(k) - origin[g.system]) * 3.26156), width - 25, y, 13., muted,
                 1.);
        }
        text(found >= 0        ? "Enter 定位       Esc 取消"
             : u.query.empty() ? "示例   织女星    Vega    70666"
                               : "未找到匹配项",
             x0, 525, 14, found >= 0 ? mint : gold);
    } else {
        button(x0, 456, 269, 39, "/    搜索星名或 HYG 编号", GLFW_KEY_SLASH);
        button(x0, 505, 269, 39, "Home    回到当前星域", GLFW_KEY_HOME);
        if (!g.system && u.star > 0)
            button(x0, 554, 269, 39, "X    舷窗观测所选恒星", GLFW_KEY_X, true);
    }
    text("HYG 4.1   ·   David Nash   ·   CC BY-SA 4.0", x0, height - 41, 12.2, muted);
}
void Hud::headingMarker(V a, double yaw) {
    V tip{std::sin(yaw), -std::cos(yaw), 0.}, wing{-tip.y, tip.x, 0.};
    circle(a.x, a.y, 16., alpha(mint, .7), 1.45);
    dot(a.x, a.y, 12.4, navy);
    V front = a + tip * 9.8, base = a - tip * 3.46;
    for (double k : {-1., 1.}) {
        V p = a - tip * 6.74 + wing * (6.09 * k);
        line(front.x, front.y, p.x, p.y, 2.74, mint);
        line(p.x, p.y, base.x, base.y, 1.9, mint);
    }
}
void Hud::drawTerrainMap(const Game& g, const Display& u, double cx, double cy, double pane) {
    V origin = mapOrigin(g, u);
    double scale = mapScale(g, u.zoom, height);
    auto pt = [&](V p) { return V(cx + (p.x - origin.x) * scale, cy + (p.z - origin.z) * scale, 0); };
    auto valid = [&](V p) { return p.x > 13 && p.x < pane - 13 && p.y > 85 && p.y < height - 64; };
    auto symbol = [&](V pos, const char* name, Color c, bool major = true) {
        V p = pt(pos);
        if (!valid(p))
            return;
        circle(p.x, p.y, major ? 6 : 3.6, navy, 3.);
        dot(p.x, p.y, major ? 5.8 : 3.2, c);
        if (!name[0])
            return;
        double w = measure(name, 14) + 15;
        double xx = p.x + 27 + w < pane ? p.x + 24 : p.x - 24 - w;
        tile(xx, p.y - 12, w, 24, dark);
        text(name, xx + 7, p.y, 14, c);
    };
    if (!g.site()) {
        auto stroke = [&](V a, V b, double size, Color color) {
            if (valid(a) && valid(b))
                line(a.x, a.y, b.x, b.y, size, color);
        };
        if (int id = RangeDeck::near(origin, 2200.)) {
            const auto& port = spaceport(id);
            auto box = [&](double x, double z, double w, double l, Color c) {
                auto p = pt(port.deck + V(x, 0., z));
                double x0 = std::max(4., p.x - .5 * w * scale), x1 = std::min(pane - 4., p.x + .5 * w * scale);
                double y0 = std::max(78., p.y - .5 * l * scale),
                       y1 = std::min(height - 56., p.y + .5 * l * scale);
                if (x1 > x0 && y1 > y0)
                    tile(x0, y0, x1 - x0, y1 - y0, c);
            };
            auto deck = alpha(muted, .86), edge = alpha(paper, .88);
            box(0, 0, 25.5, 34.5, edge);
            box(0, 0, 24.8, 33.8, deck);
            box(47., 6., 37., 36., edge);
            box(47., 6., 36.3, 35.3, deck);
            box(20.625, 8.5, 16.05, 4.4, edge);
            box(41., 31., 4.4, 14., mint);
            box(60., -4., 7.13, 12.94, dark);
            box(-.65, -10.65, 11.7, 12.22, navy);
            for (double z : {-.91, -7.09})
                box(33., z, 5.84, 5.84, dark);
            if (scale > 1.78) {
                V d = pt(RangeDeck::cradle(id));
                if (d.x > 7. * scale && d.x < pane - 7. * scale && d.y > 78. + 7. * scale &&
                    d.y < height - 55. - 7. * scale)
                    circle(d.x, d.y, 6.52 * scale, edge, 1.61);
                symbol(port.deck, "发射架", gold);
                if (scale > 1.95)
                    symbol(port.deck + V(41., 0., 34.), "下水坡道", mint, false);
            }
        }
        if (g.sailing() && flat(origin, {ShuttleBoat::trackX, 0., ShuttleBoat::trackZ}) < 165. + pane / scale) {
            // Only draw the harbour lane in the waterjet's local chart.
            // These are the same arc lengths, directions and live poses as the helmsman sees.
            static const auto track = [] {
                std::array<V, 160> points;
                ShuttleBoat ferry;
                for (size_t i = 0; i < points.size(); ++i) {
                    ferry.onTrack(double(i) * ShuttleBoat::lengthM / points.size());
                    points[i] = ferry.centre;
                }
                return points;
            }();
            const auto ink = palette::violet;
            const double ribbon = std::clamp(scale * 10., 4., 22.);
            for (size_t i = 0; i < track.size(); ++i) {
                V a = pt(track[i]), b = pt(track[(i + 1) % track.size()]);
                stroke(a, b, ribbon, alpha(ink, .14));
                if ((i & 1) == 0)
                    stroke(a, b, 1.45, alpha(ink, .88));
            }
            for (const auto& boat : g.ferries().ships) {
                V p = pt(boat.centre), d{-boat.Z.x, -boat.Z.z, 0.};
                V side{-d.y, d.x, 0.};
                double r = std::clamp(scale * ShuttleBoat::halfLength, 7., 14.);
                V bow = p + d * r, stern = p - d * (.78 * r), front = p + d * (.15 * r);
                if (!valid(bow) || !valid(stern))
                    continue;
                stroke(stern, front, r * .93 + 2., navy);
                stroke(stern, front, r * .76, ink);
                for (double s : {-1., 1.})
                    stroke(bow, front + side * (s * .37 * r), 2.65, paper);
                stroke(front, front + d * (.52 * r), .57 * r, ink);
            }
        }
        auto roadGlyph = [&](V centre, double yaw, double width, double length, bool stored) {
            auto q = pt(centre);
            if (!valid(q))
                return;
            V d = forward(yaw);
            V dir = {d.x, d.z, 0.};
            double half = std::clamp(length * .46 * scale, 2.49, 34.);
            double w = std::clamp(width * .83 * scale, 1.96, half * 1.1);
            V start = q - dir * half, tip = q + dir * half;
            if (!valid(start) || !valid(tip))
                return;
            stroke(start, tip, w + 2., navy);
            stroke(start, tip, w, stored ? gold : alpha(paper, .894));
            if (half > 4.61) {
                stroke(q + dir * (half * .17), q + dir * (half * .5), w * .85, navy);
                stroke(start, start + dir * (half * .16), w * .86, stored ? navy : alpha(palette::alarm, .97));
            }
        };
        for (int i = 0; i < g.traffic.total(); ++i) {
            if (!g.traffic.available(i))
                continue;
            auto car = g.traffic.pose(i);
            roadGlyph(car.pos, car.yaw, 1.86, 4.68, false);
        }
        for (const auto& rest : g.traffic.fleet.rest) {
            auto& car = rest.car;
            auto size = car.skin.size();
            roadGlyph(car.pos, car.yaw, size.x, size.z, true);
        }
        if (u.zoom < 3.)
            symbol({-67, 8, -81}, "高架铁路", muted, false);
        for (int i = 0; i < int(nodes.size()); ++i)
            if (!(g.taken & (1 << i)))
                symbol(nodes[i].pos, scale > (i >= 8 && i <= 11 ? 36. : 13.) ? nodes[i].name : "",
                       nodes[i].pos.y > 10. ? mint : gold, false);
        symbol({-27., 0., ShuttleBoat::dockZ}, "渡口", mint, false);
        symbol(fabricator, "制造台", paper);
        symbol(g.pad(), g.stage == 5 ? "飞船" : "船坞", paper);
        if (g.stage >= 1 && !g.work.stripped && (g.mode != Mode::Car || g.work.pilot))
            symbol(g.work.pilot ? g.roadCar.pos : g.car.pos, "07", gold, false);
    } else if (g.alpine) {
        symbol({0., 0., 0.}, "山脚站", paper);
        symbol({0., 0., -178.}, "雪脊", mint);
        symbol({0., 0., -1320.}, "中站", mint);
        symbol({0., 0., -3450.}, "主峰", gold);
        if (g.stage >= 1 && !g.work.stripped && flat(g.car.pos, {}) > 24.)
            symbol(g.car.pos, "07", gold, false);
    } else {
        symbol(g.pad(), "飞船", paper);
        if (g.system == 1)
            symbol(beacon, "测时点", gold);
        if (g.system == 2)
            for (int i = 0; i < 3; i++) {
                V p = pt(surveySite(i));
                if (!valid(p))
                    continue;
                diamond(p.x, p.y, 7, i < g.survey ? mint : gold);
                text(f("%02d", i + 1), p.x + 12, p.y - 3, 14, paper);
            }
    }
    for (auto& piece : g.work.pieces) {
        if (piece.site != g.site() || !piece.root())
            continue;
        V q = pt(piece.p);
        if (!valid(q))
            continue;
        diamond(q.x, q.y, 4.3, mint);
    }
    auto a = pt(g.active().pos);
    if (ScoutPilot::available(g) || u.scout.current(g)) {
        V spot = u.scout.current(g) ? pt(u.scout.target) : V{cx, cy, 0.};
        auto v = spot - a;
        double dist = length(v);
        if (u.scout.current(g) && !u.scout.waypoints.empty()) {
            V from = a;
            for (size_t k = u.scout.next; k < u.scout.waypoints.size(); ++k) {
                V to = pt(u.scout.waypoints[k]);
                if (valid(from) && valid(to)) {
                    line(from.x, from.y, to.x, to.y, 4., navy);
                    line(from.x, from.y, to.x, to.y, 1.8, mint);
                }
                from = to;
            }
        } else if (dist > 22.) {
            V dir = v / dist;
            int count = std::min(100, int(dist / 15.));
            for (int k = 0; k < count; k++) {
                V from = spot - dir * (14. + 15. * k);
                if (valid(from))
                    line(from.x, from.y, from.x - dir.x * 7., from.y - dir.y * 7., 1.55, gold);
            }
        }
        if (u.scout.current(g) && valid(spot)) {
            diamond(spot.x, spot.y, 9., navy);
            diamond(spot.x, spot.y, 7., gold);
            if (u.scout.offset > 2.) {
                V original = pt(u.scout.requested);
                if (valid(original)) {
                    line(original.x, original.y, spot.x, spot.y, 1., gold);
                    circle(original.x, original.y, 7., gold, 1.6);
                }
            }
        }
    }
    V station = !g.site() ? initial : g.alpine ? V{} : g.pad();
    if (g.streaming() && (g.site() || (!u.road.active() && flat(origin, station) < 18000.)) &&
        flat(origin, station) > 198. && !valid(pt(station))) {
        V towards = unit(V(station.x - origin.x, station.z - origin.z, 0.));
        V c(cx, cy, 0.);
        double reach = std::min((cx - 86.) / std::max(.01, std::abs(towards.x)),
                                (cy - 121.) / std::max(.01, std::abs(towards.y)));
        V mark = c + towards * reach;
        tile(mark.x - 64., mark.y - 15., 128., 30., dark);
        text(f(g.alpine   ? "山脚站 %.1f km"
               : g.system ? "飞船 %.1f km"
                          : "昼岸  %.1f km",
               flat(origin, station) * .001),
             mark.x, mark.y, 13., paper, .5);
        line(mark.x, mark.y + 16., mark.x + towards.x * 13., mark.y + 16. + towards.y * 13., 2., mint);
    }
    if (valid(a))
        headingMarker(a, g.active().yaw);
    double metres = scale > 35. ? 2. : scale > 14. ? 5. : scale > 7. ? 10. : scale > 2.8 ? 25. : 50.;
    double x = 35, y = height - 90;
    tile(x - 10, y - 33, metres * scale + 26., 47, navy);
    line(x, y, x + metres * scale, y, 2, paper);
    for (double k : {0., .5, 1.})
        tile(x + k * metres * scale - 1, y - 4, 2, 8, paper);
    text(f("%.0f m", metres), x, y - 18, 14, paper);
    mapCompass(pane, g.system ? 0. : gridNorth(g.alpine ? valleyOrigin() + origin : origin));
}
void Hud::mapCompass(double pane, double north) {
    compass(pane - 50., 128., north, 25.);
}
void Hud::compass(double x, double y, double north, double radius) {
    dot(x, y, radius, navy);
    double k = radius / 25.;
    V base(x, y, 0), toward(sin(north) * k, -cos(north) * k, 0), b(cos(north) * k, sin(north) * k, 0);
    V tag = base + toward * 14., tip = base + toward * 5., tail = base - toward * 15.;
    text("N", tag.x, tag.y, 10. + 3. * k, mint, .5);
    line(tip.x, tip.y, tail.x, tail.y, 2, mint);
    for (double side : {-1., 1.}) {
        V q = base - toward * 4. + b * (5. * side);
        line(tip.x, tip.y, q.x, q.y, 2, mint);
    }
}

double Display::globeSpan(const Game& g) const {
    if (layer(g) == 1)
        return localSpan(g) / zoom;
    double px = std::min((canvasX - 318.) * .423, canvasY * .368);
    double start = surfaceRadius(g) * canvasY / std::max(1., px);
    if (zoom <= 1. || (layer(g) != 0 && (layer(g) != 5 || !siteKnown(g))) || g.orbit())
        return start / zoom;
    // The same metres per pixel drive the sphere radius, relief pages,
    // pointer motion, overlaid objects and the final street grid.
    double end = localSpan(g) / .85;
    double progress = saturate(log(zoom) / log(2.85));
    return start * std::pow(end / start, progress);
}
void Display::frameRoute(const Game& g) {
    if (!road.active())
        return;
    pointAway = true;
    V lo = g.active().pos, hi = lo;
    auto bound = [&](V p) {
        lo.x = std::min(lo.x, p.x);
        lo.z = std::min(lo.z, p.z);
        hi.x = std::max(hi.x, p.x);
        hi.z = std::max(hi.z, p.z);
    };
    for (auto p : road.line)
        bound(p);
    if (road.pinned)
        bound(road.pin);
    roadFocus = (lo + hi) * .5;
    auto geo = g.mapGeo(roadFocus);
    angle = geo.lon;
    incline = geo.lat;
    panX = panZ = wheel = 0.;
    double aspect = std::max(.32, (canvasX - 318.) / std::max(1., canvasY));
    // During the globe transition a ground rectangle may rotate, so
    // bound the whole line in both map bases, not just the end points.
    double extent = std::max((hi.x - lo.x) / aspect, hi.z - lo.z);
    double desired = std::max(road.pinned ? 108. : 1680., 1.59 * extent);
    if (road.pinned) {
        alternate = desired < localSpan(g) / .85;
        if (alternate) {
            zoom = std::clamp(localSpan(g) / desired, .85, 9.);
            return;
        }
    }
    if (desired > 79000.) {
        double radius = 0.;
        for (auto p : road.line)
            radius = std::max(radius, flat(roadFocus, p));
        desired = std::max(desired, 2.93 * radius / std::min(1., aspect));
    }
    if (desired >= 780000. && !road.outline.empty()) {
        // At continental scale a metre in the harbour projection may
        // subtend very different angles across the route. Fit the same
        // orthographic sphere the player will see, including the detours.
        V centre = geo.normal();
        for (int pass = 0; pass < 4; ++pass) {
            double lon = std::atan2(centre.z, centre.x);
            V east(-std::sin(lon), 0., std::cos(lon)), north = east.Cross(centre);
            double l = 1., r = -1., b = 1., t = -1.;
            auto point = [&](V n) {
                double x = n.Dot(east), y = n.Dot(north);
                l = std::min(l, x);
                r = std::max(r, x);
                b = std::min(b, y);
                t = std::max(t, y);
            };
            point(g.location().normal());
            for (auto& q : road.outline)
                if (q.error >= 120.)
                    point({q.globe.x, q.globe.y, q.globe.z});
            if (pass < 3)
                centre = unit(centre + east * (.5 * (r + l)) + north * (.5 * (b + t)));
            else {
                angle = lon;
                incline = std::asin(std::clamp(centre.y, -1., 1.));
                roadFocus = g.mapPoint({angle, incline});
                auto extent = std::max(std::max(-l, r) / aspect, std::max(-b, t));
                desired = std::max(710000., 2.81 * surfaceRadius(g) * extent);
            }
        }
    }
    double a = 1., b = 2.85;
    for (int k = 0; k < 16; ++k) {
        zoom = (a + b) * .5;
        if (globeSpan(g) > desired)
            a = zoom;
        else
            b = zoom;
    }
}
void Display::slideChart(const Game& g, double dx, double dy) {
    if (rockChart(g)) {
        double factor = canvasY / moonScale();
        angle = wrap(angle + dx * factor / std::max(.0001, cos(incline)));
        incline = std::clamp(incline - dy * factor, -pi * .5 + 1.e-6, pi * .5 - 1.e-6);
        return;
    }
    double span = globeSpan(g);
    if (layer(g) == 1) {
        if (!g.streaming()) {
            double bound = 200.;
            panX = std::clamp(panX + dx * span, -bound, bound);
            panZ = std::clamp(panZ + dy * span, -bound, bound);
        } else {
            V p = mapOrigin(g, *this) + V(dx * span, 0., dy * span);
            Geo q = g.mapGeo(p);
            angle = q.lon;
            incline = q.lat;
            panX = panZ = 0.;
            pointAway = true;
        }
    } else if (g.streaming() && span < 130000.) {
        Geo q = g.mapGeo(mapOrigin(g, *this) + V(dx * span, 0., dy * span));
        angle = q.lon;
        incline = q.lat;
        pointAway = true;
    } else {
        if (!g.streaming() && span < 250000.)
            return;
        double bearing = orientation(g, mapOrigin(g, *this), span);
        double tu = cos(bearing) * dx + sin(bearing) * dy;
        double tv = -sin(bearing) * dx + cos(bearing) * dy;
        double step = span / surfaceRadius(g);
        if (g.streaming())
            pointAway = true;
        angle = wrap(angle + tu * step / std::max(.045, std::cos(incline)));
        incline = std::clamp(incline - tv * step, -pi * .5 + .000001, pi * .5 - .000001);
    }
}
void Display::updateChart(const Game& g, double dt) {
    if (std::abs(wheel) < 1.e-7)
        return;
    double delta =
        std::abs(wheel) < .002 ? wheel : std::clamp(wheel * (1. - exp(-dt * 15.)), -dt * 12., dt * 12.);
    wheel -= delta;
    zoomChart(g, delta);
}
void Display::zoomChart(const Game& g, double steps) {
    if (rockChart(g)) {
        zoom = std::clamp(zoom * exp(.071 * steps), .72, 4.22);
        return;
    }
    int mode = layer(g);
    auto newZoom = zoom * exp(std::clamp(steps, -70., 70.) * .126);
    if ((mode == 0 || mode == 5) && siteKnown(g) && !g.orbit()) {
        if (newZoom >= 2.85) {
            alternate = true;
            flatMap = false;
            panX = panZ = 0.;
            zoom = std::min(9., .85 * newZoom / 2.85);
            if (!g.streaming()) {
                angle = g.location().lon;
                incline = g.location().lat;
            }
            actions.clear();
        } else {
            if (newZoom > 1.25 && steps > 0. && (!g.streaming() || !pointAway)) {
                auto geo = g.location();
                double lon = geo.lon, lat = geo.lat;
                double f = smooth((newZoom - 1.25) / .27);
                angle = wrap(angle + wrap(lon - angle) * f);
                incline += (lat - incline) * f;
            }
            zoom = std::max(.55, newZoom);
        }
    } else if (mode == 1 && newZoom < .85) {
        Geo geo = destination(g);
        bool away = g.streaming() && (pointAway || std::abs(panX) + std::abs(panZ) > 1.);
        alternate = flatMap = false;
        auto remaining = wheel;
        resetView(g);
        wheel = remaining;
        if (away) {
            angle = geo.lon;
            incline = geo.lat;
            pointAway = true;
        }
        zoom = std::clamp(newZoom * 2.85 / .85, .55, 2.849999);
        actions.clear();
    } else {
        double high = mode == 5 && !g.orbit()            ? 1.
                      : solarChart(g) && orbitScale == 2 ? 44.
                      : mode == 1                        ? 9.
                      : mode == 2                        ? 9.
                                                         : 3.8;
        zoom = std::clamp(newZoom, .55, high);
    }
}
void Hud::drawAtlas(const Game& g, const Catalog& cat, const Display& u) {
    const int layer = u.layer(g);
    if (layer == 2) {
        drawOrrery(g, u);
        return;
    }
    const double pane = width - 318, cx = pane * .5, cy = height * .513;
    double span = u.globeSpan(g);
    bool groundChart = layer == 1 || ((layer == 0 || (layer == 5 && u.siteKnown(g))) && !g.orbit());
    double morph = groundChart ? 1. - smooth((span - (g.system == 1   ? 310.
                                                      : g.system == 2 ? 18000.
                                                      : g.alpine      ? 42000.
                                                                      : 90000.)) /
                                             (g.system == 1   ? 3200.
                                              : g.system == 2 ? 114000.
                                              : g.alpine      ? 179000.
                                                              : 430000.))
                               : 0.;
    double globeRadius =
        groundChart ? height * surfaceRadius(g) / span : std::min(pane * .423, height * .368) * u.zoom;
    V origin = mapOrigin(g, u);
    double x0 = pane + 24, r = width - 24;
    V east(-sin(u.angle), 0, cos(u.angle));
    V north(-cos(u.angle) * sin(u.incline), cos(u.incline), -sin(u.angle) * sin(u.incline));
    V front(cos(u.angle) * cos(u.incline), sin(u.incline), sin(u.angle) * cos(u.incline));
    const int focus = u.shownBody(g);
    int chartId = u.lunar ? 3 : g.system;
    int start = central(g.system);
    auto inBounds = [&](V a) { return a.x > 12 && a.x < pane - 12 && a.y > 76 && a.y < height - 65; };
    double bearing = groundChart ? orientation(g, origin, span) : 0.;
    V gridEast = east * cos(bearing) + north * sin(bearing),
      gridUp = north * cos(bearing) - east * sin(bearing);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindVertexArray(engine->blank);
    chart.use();
    engine->planets.earth(chart, g.earth);
    chart.set("screen", float(width), float(height));
    chart.set("centre", float(cx), float(cy));
    chart.set("pane", float(pane));
    chart.set("survey", float(g.system ? std::min(g.satellites[g.system] / scanTime, 1.) : 1.));
    chart.set("localBlend", float(morph), float(height / span));
    chart.set("layer", layer);
    chart.set("site", g.site());
    chart.set("systemId", chartId);
    chart.set("selected", focus);
    chart.set("time", float(std::fmod(g.proper + u.uiTime, 8192.)));
    chart.set("diskPhase", float(fmod(g.earth / 65536., 1.)));
    bool regionalDetail = g.streaming() && groundChart && span < (g.system == 2 ? 230000. : 880000.);
    if ((layer == 0 || layer == 1 || layer == 6) && !g.system)
        engine->topo.prepareDEM();
    if (regionalDetail) {
        V location = g.alpine ? valleyOrigin() + origin : origin;
        engine->topo.update(origin, span, u.uiTime, synchronous, g.site());
        engine->topo.submit(chart);
        chart.set("viewOrigin", 0.f, 0.f);
        chart.set("walkOrigin", float(origin.x), float(origin.z));
        auto biome = g.system ? Region{} : regionAt(location.x, location.z);
        chart.set("biome", g.alpine ? 2700.f : float(biome.snow), float(biome.surfaceDryness()));
    } else
        chart.set("viewOrigin", float(origin.x), float(origin.z));
    double detailRadius = globeRadius * (focus == 9 ? .58 : focus == 6 ? .70 : .85);
    double flatWidth = std::min(pane * .949, (height - 177.) * 2.) * u.zoom;
    chart.set("flatCenter", float(u.angle / (2 * pi) + .5), float(u.incline / pi + .5));
    chart.set("scale", float(layer == 6   ? flatWidth
                             : layer == 1 ? mapScale(g, u.zoom, height)
                             : layer == 4 ? detailRadius
                                          : globeRadius));
    chart.set("seaLevel", g.system == 1 ? float(g.ocean().height) : -2.f);
    const double shoreX = pane * .2765, shoreY = (height - 313. + 77.) * .5;
    const double shoreScale = std::min((height - 390.) / 106., pane * .553 / 119.);
    Tide present{}, projected{};
    if (layer == 7) {
        present = g.ocean();
        projected = tideAt(g.nightTime() + present.period * u.fraction);
        chart.set("scale", float(shoreScale));
        chart.set("centre", float(shoreX), float(shoreY));
        chart.set("viewOrigin", 0.f, 0.f);
        chart.set("seaLevel", float(projected.height));
    }
    chart.frame("basis", gridEast, gridUp, front);
    if (!g.system) {
        chart.set("noon", earthFrame(g.earth).geographic(unit(-positionOf(3, g.earth))));
    }
    if (u.lunar) {
        V nearSide = -unit(moonOffset(g.earth)), west = unit(nearSide.Cross({0, 1, 0}));
        V sunDir = unit(-positionOf(moonId, g.earth));
        chart.set("moonLight", V(sunDir.Dot(nearSide), sunDir.Dot(west.Cross(nearSide)), sunDir.Dot(west)));
    }
    chart.set("bodyCount", 0);
    engine->bindChartSky();
    sample(4, engine->topo.dem);
    sample(5, engine->tex[4]);
    sample(6, engine->tex[5]);
    sample(7, g.site() ? engine->elevation[0] : engine->skyline);
    sample(8, engine->atlas);
    chart.set("lotGrid", V{});
    if (!g.site() && g.streaming() && (layer == 0 || layer == 1))
        roadChart(origin, span, cx, cy, pane, u, g, morph, globeRadius, gridEast, gridUp, front);
    if (regionalDetail && !g.site() && span < 1400. && engine->topo.cover) {
        sample(15, engine->topo.cover);
        double countryside = 1.;
        if (!u.road.trail) {
            // Keep dense settlement silhouettes darker than the terrain.
            double away = std::max(std::abs(origin.x) - 342., std::abs(origin.z + 32.) - 275.);
            for (const auto& a : streets.areas) {
                auto local = a.local(origin);
                away = std::min(away, std::max(std::abs(local.x) - a.halfX(), std::abs(local.z) - a.halfZ()));
            }
            countryside = smooth((away + 16.) / 187.);
        }
        chart.set("lotGrid", V{countryside, u.road.trail ? 1. : 0., -1.});
    }
    if (layer == 3)
        drawStars(g, cat, u, cx, cy, pane);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // Leave the star catalogue's photometric inset alone.
    if (layer != 3)
        tile(pane, 0., width - pane, height, palette::night);
    auto rule = [&](double y) { shadeEdge(x0, y, 268, 1, divider, alpha(divider, .08)); };
    auto pair = [&](double y, const std::string& name, const std::string& value, Color c = paper) {
        text(name, x0, y, 15, muted);
        text(value, r, y, 16, c, 1.);
    };
    auto surfaceName = g.alpine                               ? "雪岭"
                       : g.system == 2                        ? "赤原"
                       : g.system                             ? "夜海"
                       : flat(g.active().pos, initial) > 420. ? "地表勘探"
                                                              : "昼岸港";
    std::string settlement;
    if (!g.site() && g.streaming() && groundChart && span < 22000.) {
        settlement = regionLabel(origin);
        if (!settlement.empty() && settlement.size() < 17)
            surfaceName = settlement.c_str();
    }
    const bool ports = !g.site() && !g.alpine && (groundChart || (layer == 6 && !g.orbit()));
    int berth = ports ? RangeDeck::near(g.active().pos, 230.) : 0;
    std::string station;
    int choice = ports ? RangeDeck::target(u.destination(g)) : 0;
    if (choice || berth) {
        station = std::string(spaceport(choice ? choice : berth).name) + "发射场";
        surfaceName = station.c_str();
    }
    if (layer == 7) {
        const double fraction = u.fraction, delay = present.period * fraction;
        const double elapsedHours = delay / 3600., periodHours = present.period / 3600.;
        text("轨道测绘   /   夜海", x0, 112, 14, mint);
        text("潮汐预报", x0, 157, 29, paper);
        rule(194);
        pair(228, "当地经过", f("+%.2f h", elapsedHours), mint);
        pair(264, "地球经过", f("+%.2f h", elapsedHours * g.ratio()), gold);
        pair(300, "两地时差增加", f("%.1f min", elapsedHours * 60. * (g.ratio() - 1.)));
        rule(333);
        pair(364, "相对平均潮位", f("%+.2f m", projected.height + 16.), mint);
        pair(399, "外海峰高", f("%.1f m", projected.amplitude), gold);
        pair(434, "浪峰速度", f("%.1f m/s", projected.speed));
        rule(467);
        if (g.mode != Mode::Foot)
            text("收回无人机后可以在高地等待", x0, 505, 14, muted);
        else if (delay > .0)
            button(x0, 487, 269, 44, "Enter   在高地等到此时", GLFW_KEY_ENTER, true);
        else
            text("拖动曲线选择等待时长", x0, 508, 15, muted);
        if (g.mode == Mode::Foot)
            button(x0, 546, 269, 41, "Y   等到下一个大浪", GLFW_KEY_Y);
        button(x0, height - 119, 269, 40, "Home   回到现在", GLFW_KEY_HOME);

        double split = height - 313.;
        auto icon = [&](V p, const char* name, Color tint) {
            double x = shoreX + shoreScale * p.x, y = shoreY + shoreScale * p.z;
            circle(x, y, 7, navy, 2.5);
            dot(x, y, 5., tint);
            tile(x + 13, y - 12, 70, 24, dark);
            text(name, x + 48, y, 14, tint, .5);
        };
        icon(g.pad(), "飞船", paper);
        icon(beacon, "测时点", gold);
        tile(22, 96, 171, 29, dark);
        text("仅按潮位推算岸线", 35, 110, 14, paper);
        tile(pane * .553, 77, 1., split - 77, divider);
        double left = pane * .553 + 31;
        text("预报时刻   /   当地时", left, shoreY - 105, 14, muted);
        text(f("+ %02d h   %02d min   %02d s", int(delay / 3600.), int(delay / 60.) % 60, int(delay) % 60),
             left, shoreY - 64, 25, paper);
        text(projected.amplitude > 30.  ? "巨浪活跃   /   建议留在高地"
             : projected.amplitude > 8. ? "涌浪较强   /   留意岸线"
                                        : "涌浪较弱",
             left, shoreY - 19, 16, projected.amplitude > 8. ? gold : mint);
        tile(left, shoreY + 13, pane - left - 30, 1., divider);
        text("至下一浪峰通过外海观测线", left, shoreY + 46, 14, muted);
        text(f("%.1f s", projected.until), left, shoreY + 85, 25, mint);

        tile(0, split, pane, 1, divider);
        const double L = 76., R = pane - 76., top = height - 244., bottom = height - 106.;
        text(f("一个潮汐周期    %.2f h", periodHours), 29, split + 32, 17, paper);
        tile(pane - 294, split + 31, 23, 2, mint);
        text("潮位  m", pane - 260, split + 32, 14, mint);
        tile(pane - 162, split + 31, 23, 2, gold);
        text("外海峰高  m", pane - 128, split + 32, 14, gold);
        for (int i = 0; i <= 4; ++i) {
            double y = top + (bottom - top) * i / 4.;
            tile(L, y, R - L, 1, i == 2 ? alpha(grid, .76) : divider);
            text(f("%+d", 10 - 5 * i), L - 14, y, 12.7, mint, 1);
            text(f("%d", 48 - 12 * i), R + 14, y, 12.7, gold);
            double x = L + (R - L) * i / 4.;
            tile(x, top, 1, bottom - top, alpha(grid, .44));
            text(i ? f("+%.1f h", periodHours * i / 4.) : "现在", x, bottom + 22, 13.1, muted, .5);
        }
        auto mark = [&](Tide t, double v) {
            return V(L + (R - L) * v, bottom - (bottom - top) * (.5 + (t.height + 16.) / 20.),
                     bottom - (bottom - top) * t.amplitude / 48.);
        };
        V prev = mark(present, 0.);
        for (int i = 1; i <= 144; ++i) {
            double v = i / 144.;
            auto q = mark(tideAt(g.nightTime() + present.period * v), v);
            line(prev.x, prev.z, q.x, q.z, 1.95, gold);
            line(prev.x, prev.y, q.x, q.y, 2.25, mint);
            prev = q;
        }
        V p = mark(projected, fraction);
        tile(p.x - .75, top - 6, 1.5, bottom - top + 12, alpha(paper, .83));
        dot(p.x, p.y, 6., navy);
        dot(p.x, p.y, 4.1, mint);
        dot(p.x, p.z, 6., navy);
        dot(p.x, p.z, 4.1, gold);
    }

    if (layer == 0 || layer == 1 || layer == 5 || layer == 6) {
        if (layer == 1)
            drawTerrainMap(g, u, cx, cy, pane);
        if ((layer == 0 || layer == 5) && span <= localSpan(g) * 2.4 && !g.orbit()) {
            Display local;
            local.pointAway = u.pointAway;
            local.scout = u.scout;
            local.angle = u.angle;
            local.incline = u.incline;
            local.alternate = true;
            local.zoom = localSpan(g) / span;
            drawTerrainMap(g, local, cx, cy, pane);
        }
        if (((layer == 0 || (layer == 5 && u.siteKnown(g))) && span > localSpan(g) * 2.4 && !u.surveying) ||
            layer == 6) {
            auto here = g.location();
            double lon = here.lon, lat = here.lat;
            V landingSite(cos(lon) * cos(lat), sin(lat), sin(lon) * cos(lat));
            V p(cx + globeRadius * landingSite.Dot(gridEast), cy - globeRadius * landingSite.Dot(gridUp), 0.);
            // Cross-fade the marker with the same ground projection as
            // the terrain. Away from the home coast a tangent to the
            // sphere and the projected road grid diverge even over 200 m.
            if (regionalDetail && morph > 0.) {
                V local = g.mapPoint(here) - origin;
                p = mix(p, {cx + local.x * height / span, cy + local.z * height / span, 0.}, morph);
            }
            if (layer == 6) {
                auto geographic = [&](double x, double y) {
                    return V(cx + flatWidth * wrap(x - u.angle) / (2. * pi),
                             cy - flatWidth * (y - u.incline) / (2. * pi), 0.);
                };
                p = geographic(lon, lat);
                const struct Region {
                    double lon, lat;
                    const char* name;
                } regions[] = {{85, 52, "亚洲"},     {15, 52, "欧洲"},     {18, 9, "非洲"},
                               {135, -25, "大洋洲"}, {-102, 46, "北美洲"}, {-58, -13, "南美洲"},
                               {15, -79, "南极洲"},  {-157, 1, "太平洋"},  {-35, 18, "大西洋"},
                               {76, -24, "印度洋"}};
                for (auto z : regions) {
                    V q = geographic(z.lon * pi / 180., z.lat * pi / 180.);
                    if (!inBounds(q) || q.x < 43 || q.x > pane - 43 || q.y < 100 || q.y > height - 82 ||
                        length(q - p) < 101)
                        continue;
                    text(z.name, q.x + 1, q.y + 1, 16.5, navy, .5);
                    text(z.name, q.x, q.y, 16.5, paper, .5);
                }
            }
            if (ports && (layer == 0 || layer == 6)) {
                for (int j = 1; j <= spaceports; j++) {
                    const auto& port = spaceport(j);
                    V normal = port.place.normal(), mark;
                    if (layer == 6)
                        mark = V(cx + flatWidth * wrap(port.place.lon - u.angle) / (2. * pi),
                                 cy - flatWidth * (port.place.lat - u.incline) / (2. * pi), 0.);
                    else {
                        if (normal.Dot(front) <= 0.)
                            continue;
                        mark = V(cx + globeRadius * normal.Dot(gridEast), cy - globeRadius * normal.Dot(gridUp),
                                 0.);
                        if (regionalDetail && morph > 0.) {
                            V local = port.deck - origin;
                            mark = mix(mark, {cx + local.x * height / span, cy + local.z * height / span, 0.},
                                       morph);
                        }
                    }
                    if ((span < 393. && morph > .99) || !inBounds(mark) ||
                        hypot(p.x - mark.x, p.y - mark.y) < 21.)
                        continue;
                    bool picked = g.stage == 5 && j == g.selectedRange();
                    auto c = picked ? gold : paper;
                    double x = mark.x, y = mark.y;
                    dot(x, y, 10., navy);
                    line(x - 5., y + 4., x, y - 5., 1.6, c);
                    line(x, y - 5., x + 5., y + 4., 1.6, c);
                    line(x, y + 1., x, y + 6., 1.6, c);
                    if (picked)
                        circle(x, y, 13., gold, 1.3);
                    bool over = g.stage == 5 && hotspot(x - 14., y - 14., 28., 28., portMark + j);
                    if (over || picked || span < 1960000.) {
                        double w = measure(port.name, 14.) + 16.;
                        double tx = x + 22. + w < pane ? x + 18. + w * .5 : x - 18. - w * .5;
                        tile(tx - .5 * w, y - 12., w, 24., navy);
                        text(port.name, tx, y, 14., c, .5);
                        if (g.stage == 5)
                            hotspot(tx - .5 * w, y - 12., w, 24., portMark + j);
                    }
                }
            }
            if (layer == 0 && !g.site() && groundChart && span < 22000. && inBounds(p)) {
                headingMarker(p, g.active().yaw);
                hotspot(p.x - 18., p.y - 18., 36., 36., switchB);
            } else if ((layer == 6 || landingSite.Dot(front) > 0.) && inBounds(p)) {
                circle(p.x, p.y, 13, alpha(paper, .73), 1.6);
                dot(p.x, p.y, 6, dark);
                dot(p.x, p.y, 4, gold);
                int dir = p.x + 164 < pane ? 1 : -1;
                double yy = p.y > 153 ? p.y - 37 : p.y + 37;
                line(p.x + dir * 9, p.y + (yy < p.y ? -9 : 9), p.x + dir * 37, yy, 1.4, gold);
                double tx = p.x + dir * 93;
                tile(tx - 56, yy - 18, 112, 36, navy);
                std::string tag = !berth && choice
                                      ? (flat(g.active().pos, initial) < 420. ? "昼岸港" : "当前位置")
                                      : surfaceName;
                if (berth)
                    tag = spaceport(berth).name;
                else if (!g.site() && groundChart && (span < 2250000. || u.road.active())) {
                    tag = regionLabel(g.active().pos);
                    if (flat(g.active().pos, initial) < 420.)
                        tag = "昼岸港";
                    if (tag.empty() || measure(tag, 16.) > 101. || span < 22000.)
                        tag = g.mode == Mode::Car ? "当前车辆" : "当前位置";
                }
                text(tag, tx, yy, 16, paper, .5);
                hotspot(tx - 56, yy - 18, 112, 36, switchB);
                hotspot(p.x - 18, p.y - 18, 36, 36, switchB);
            }
            if (layer == 0 && u.zoom <= 1.07) {
                circle(cx, cy, globeRadius + 16, alpha(grid, .62), 1, 160);
                for (int j = 0; j < 64; j++) {
                    double a = j * pi / 32., r0 = globeRadius + 15, r1 = r0 + (j % 4 == 0 ? 7. : 2.);
                    line(cx + r0 * cos(a), cy + r0 * sin(a), cx + r1 * cos(a), cy + r1 * sin(a), 1, muted);
                }
            }
        }
        bool navigating = !g.site() && groundChart && u.road.active() && span > 17800.;
        icon(navigating   ? Symbol::Route
             : g.mapped() ? Symbol::Compass
                          : Symbol::Radio,
             x0 + 11., 104., 11., mint);
        text(g.system == 0 ? "地球" : g.system == 1 ? "回声星域" : "比邻星 b", x0 + 34., 104., 15.5, mint);
        std::string_view title = navigating ? "公路导航" : surfaceName;
        text(title, x0 - 1., 157., std::min(31., 265. / std::max(.1, measure(title, 1.))), paper);
        rule(202);
        if (groundChart && span > localSpan(g) * 2.4) {
            if (!g.site() && span < 2250000.)
                mapCompass(pane, bearing);
            double lim = span * 115. / height;
            double decade = pow(10., floor(log10(lim)));
            double step = lim / decade >= 5. ? 5. : lim / decade >= 2. ? 2. : 1.;
            double x = 36., y = height - 90., metres = step * decade, pixels = metres * height / span;
            tile(x - 11., y - 35., std::max(100., pixels + 25.), 48., navy);
            text(metres >= 1000. ? f("%.0f km", metres * .001) : f("%.0f m", metres), x, y - 19., 14, paper);
            line(x, y, x + pixels, y, 1.75, paper);
            for (double k : {0., .5, 1.})
                tile(x + pixels * k - 1., y - 4., 2., 8., paper);
        }
        if (layer == 5 || (layer == 1 && !g.mapped())) {
            double age = g.satellites[g.system], progress = saturate(age / scanTime);
            if (age >= 0.) {
                auto projected = [&](V n) {
                    return V(cx + globeRadius * n.Dot(east), cy - globeRadius * n.Dot(north), n.Dot(front));
                };
                auto inset = [&](V n) {
                    return V(x0 + 269. * (.5 + atan2(n.z, n.x) / (2. * pi)),
                             491. + 134.5 * (.5 - asin(std::clamp(n.y, -1., 1.)) / pi), 0.);
                };
                auto allowed = [&](V p) {
                    return p.z > 0. && p.x > 6 && p.x < pane - 6 && p.y > 6 && p.y < height - 6;
                };
                V prev, mini;
                // Keep the complete current revolution visible in the
                // transmission window even when it runs behind the limb.
                double t0 = floor(progress * Mapper::turns) / Mapper::turns;
                for (int j = 0; j <= 180; j++) {
                    double t = t0 + j / (180. * Mapper::turns);
                    V n = Mapper::track(t), q = projected(n), m = inset(n);
                    Color path = t < progress ? alpha(mint, .83) : alpha(gold, .81);
                    if (j && j % 4) {
                        if (layer == 5 && allowed(q) && allowed(prev))
                            line(prev.x, prev.y, q.x, q.y, 1.46, path);
                        if (std::abs(m.x - mini.x) < 19.)
                            line(mini.x, mini.y, m.x, m.y, 1.18, path);
                    }
                    prev = q;
                    mini = m;
                }
                V here = Mapper::track(progress);
                V a = projected(here), b = inset(here);
                if (layer == 5 && allowed(a)) {
                    // Swept arc and spacecraft directly above the ground track.
                    double lat = asin(std::clamp(here.y, -1., 1.)), lon = atan2(here.z, here.x);
                    double arc = Mapper::arc(lat);
                    V last;
                    for (int j = 0; j <= 44; ++j) {
                        V q = projected(Geo{lon + arc * (j / 22. - 1.), lat}.normal());
                        if (j && allowed(q) && allowed(last))
                            line(last.x, last.y, q.x, q.y, 2.1, mint);
                        last = q;
                    }
                    double heightRatio = Mapper::altitude / bodies[home(g.system)].radiusKm;
                    V sat = a + V(a.x - cx, a.y - cy, 0.) * heightRatio;
                    dot(a.x, a.y, 12, alpha(mint, .23));
                    dot(a.x, a.y, 4, mint);
                    if (allowed(sat)) {
                        line(a.x, a.y, sat.x, sat.y, 1.3, paper);
                        double x = sat.x, y = sat.y;
                        dot(x, y, 11., navy);
                        line(x - 13., y, x + 13., y, 1.7, paper);
                        tile(x - 13., y - 3., 7., 6., gold);
                        tile(x + 6., y - 3., 7., 6., gold);
                        tile(x - 3.4, y - 4.75, 6.8, 9.5, paper);
                    }
                }
                circle(b.x, b.y, 5.5, paper, 1.25);
                dot(b.x, b.y, 3., mint);
            } else {
                circle(cx, cy, globeRadius + 14., grid, 1., 180);
                tile(cx - 75, cy - 20., 150, 41, navy);
                text("尚未测绘", cx, cy, 18, muted, .5);
            }
            double radius = bodies[home(g.system)].radiusKm;
            double period = 2 * pi * sqrt(std::pow(radius + Mapper::altitude, 3) / gravityKm(g.system));
            pair(239, "极轨卫星", age < 0 ? "待发射" : f("轨次 %02d   /   10", 1 + int(progress * 10.)), gold);
            pair(278, "轨道高度", f("%.0f km", Mapper::altitude));
            pair(317, "轨道周期", f("%.1f min", period / 60.));
            pair(356, "扫描带宽", f("%.0f km", radius * 2. * Mapper::halfWidth));
            rule(391);
            if (age < 0.)
                button(x0, 421, 269, 48, "H    发射测绘卫星", GLFW_KEY_H, true);
            else {
                pair(427, "加速回传", f("余 %.1f s", scanTime - age), mint);
                if (!g.orbit())
                    text(u.siteKnown(g) ? "着陆点已覆盖   /   滚轮缩放" : "等待覆盖着陆点", x0, 463, 14,
                         u.siteKnown(g) ? mint : muted);
                else
                    text("星下点航迹", x0, 463, 14, muted);
            }
        } else if (u.surveying) {
            pair(239, "测绘卫星", "覆盖完成", mint);
            pair(276, "地形图", "已存入飞船");
            button(x0, 423, 269, 42, "返回轨道", switchA, true);
        } else {
            if (g.system) {
                pair(239, "地表测绘", "卫星就绪", mint);
                pair(276, "所在区域", surfaceName);
                pair(313, "本地高度", f("%+.1f m", g.active().pos.y));
                pair(350, "相对起点", f("%.0f m", flat(g.active().pos, pads[g.system])));
            } else {
                Geo centre = u.destination(g);
                pair(239, "经度", f("%.4f° %s", std::abs(centre.lon) * 180 / pi, centre.lon < 0. ? "W" : "E"),
                     mint);
                pair(276, "纬度", f("%.4f° %s", std::abs(centre.lat) * 180 / pi, centre.lat < 0. ? "S" : "N"),
                     mint);
                double sea = relief(centre), metres = flightDistance(g.location(), centre);
                bool local = layer == 1 || morph > .46;
                if (!local) {
                    auto point = groundPoint(centre);
                    auto detail = coastalSurvey(point.x, point.z);
                    sea += (detail.elevation - sea) * detail.strength;
                }
                if (choice)
                    pair(313, "甲板离海面", f("%.2f m", RangeDeck::top + 2.));
                else
                    pair(313, local ? "地形高度" : "区域高程",
                         f("%+.0f m", local ? surfaceHeight(g.site(), origin.x, origin.z) + 2. +
                                                  (g.alpine ? valleyDatum() : 0.)
                                            : sea));
                pair(350, "距当前位置", metres > 5000. ? f("%.1f km", metres * .001) : f("%.0f m", metres));
            }
            rule(383);
            if (g.system == 1) {
                auto t = g.ocean();
                pair(421, "当前潮位", f("%+.2f m", t.height + 16.));
                pair(459, "下一浪峰", f("%.1f s", t.until), gold);
                if (g.mode == Mode::Foot)
                    button(x0, 500, 269, 43, "Y   等到下一个大浪", GLFW_KEY_Y);
            } else if (g.system == 2) {
                pair(421, "矿物光谱", f("%d / 3", g.survey), gold);
                text("地形为推想，使用本地测绘数据。", x0, 466, 14, muted);
            } else {
                bool can = g.mode == Mode::Foot && g.stage >= 2;
                if ((can || u.roadMode(g) || (u.canRelocate(g) && !u.scoutMap(g))) &&
                    (layer == 6 || u.pointAway)) {
                    for (double k : {-1., 1.}) {
                        line(cx + 7. * k, cy, cx + 19. * k, cy, 1.6, paper);
                        line(cx, cy + 7. * k, cx, cy + 19. * k, 1.6, paper);
                    }
                    circle(cx, cy, 10., mint, 1.5);
                }
                if (can) {
                    int base = g.stage == 5 ? choice : 0;
                    button(x0, 401, 269, 42,
                           base && base == berth && RangeDeck::near(g.earthPad) == base ? "L    返回飞船泊位"
                           : base ? f("L    人船转运至%s", spaceport(base).name)
                           : settlement.empty() || g.work.stripped || length(g.streetSpeed) > .2 ||
                                   flat(origin, g.car.pos) < 350.
                               ? "L    接驳舱前往准星"
                               : "L    携车接驳至街区",
                           GLFW_KEY_L, true);
                    if (u.uiTime - u.roadFailed < 3.)
                        text(u.roadLimited ? "路线搜索到达上限，请分段选点" : "附近没有连通的公路", x0, 467.,
                             14., gold);
                    else if (u.road.active() && u.roadMode(g))
                        text("公路    " + u.road.destination, x0, 467., 14., mint);
                    else if (u.uiTime - u.refusedAt < 3.)
                        text("水域或陡坡，请移动准星", x0, 467, 14, gold);
                    else if (base)
                        text("海上发射场    PgUp PgDn 换场", x0, 467, 14, gold);
                    else
                        text(g.alpine       ? "区域高程来自 ETOPO，雪道由程序生成"
                             : g.stage == 5 ? "PgUp PgDn 选发射场    L 出发"
                                            : "拖动地图选点，滚轮查看地表",
                             x0, 467, 14, muted);
                } else if (g.mode != Mode::Car && !u.scoutMap(g))
                    text(g.stage < 2 ? "解锁无人机后可在全球选点" : "断开遥控后可以乘车", x0, 434, 14, muted);
                if (u.roadMode(g) && (layer == 0 || layer == 1)) {
                    bool selected = flat(origin, g.active().pos) > 260.;
                    bool stop = u.streetPick || u.cancelRoad(origin, g.active().pos);
                    bool street = u.streetTap(g);
                    button(x0, g.mode == Mode::Car ? 401. : 485., 269, 39,
                           stop       ? "N    结束导航"
                           : street   ? "N    规划路线"
                           : selected ? "N    导航至附近城镇"
                                      : "N    沿公路探索",
                           GLFW_KEY_N, false);
                    if (g.mode == Mode::Car) {
                        if (u.streetPick)
                            text(u.roadFailed < -50. ? "正在规划路线" : u.roadNote, x0, 471., 15., gold);
                        else if (u.uiTime - u.roadFailed < 3.)
                            text(u.roadLimited ? "路线搜索到达上限，请分段选点" : "附近没有连通的公路", x0,
                                 471., 15., gold);
                        else if (u.road.active()) {
                            auto cue = u.road.cue(g.active().pos, forward(g.active().yaw));
                            text(u.road.destination, x0, 474., 16., paper);
                            if (u.road.pinned && flat(u.road.pin, u.road.line.back()) > 2.)
                                text(f("距选点 %.0f m", flat(u.road.pin, u.road.line.back())), r, 474., 14.,
                                     gold, 1.);
                            pair(509, u.road.trail ? "越野距离" : "沿公路剩余",
                                 cue.remaining < 1000. ? f("%.0f m", cue.remaining)
                                                       : f("%.2f km", cue.remaining * .001),
                                 mint);
                            button(x0, 531., 107., 39., "F   全览", GLFW_KEY_F);
                        } else
                            text(span < 5000. ? "点选街道或空地    拖动平移" : "点城镇或港口    滚轮查看街道",
                                 x0, 471., 14., muted);
                        bool shortKey = u.road.active() && u.uiTime - u.roadFailed >= 3.;
                        button(x0 + (shortKey ? 116. : 0.), 531., shortKey ? 153. : 269., 39.,
                               u.driver.engaged()       ? "J    手动接管"
                               : u.driver.queued        ? "J    取消启动"
                               : shortKey               ? (u.road.trail ? "J    地形巡航" : "J    自动驾驶")
                               : street || u.streetPick ? "J    驶向选点"
                               : selected               ? "J    自动驶向附近城镇"
                                                        : "J    沿路自动驾驶",
                               GLFW_KEY_J, !u.driver.engaged());
                    }
                }
                if (g.mode == Mode::Foot)
                    button(x0, u.roadMode(g) ? 532. : 497., 269, 39,
                           g.alpine ? "P    乘列车返回昼岸港" : "P    乘列车到雪岭", GLFW_KEY_P, !can);
            }
            if (u.scoutMap(g)) {
                bool off = u.scout.current(g);
                auto point = u.scoutPoint(g);
                double d = flat(g.active().pos, point);
                const auto* hazard =
                    !off && g.sailing() && d > 3. ? ScoutPilot::waterTarget(g, point) : nullptr;
                if (d > 3.) {
                    for (double k : {-1., 1.}) {
                        line(cx + 8. * k, cy, cx + 19. * k, cy, 1.6, paper);
                        line(cx, cy + 8. * k, cx, cy + 19. * k, 1.6, paper);
                    }
                    circle(cx, cy, 10., hazard ? palette::alarm : mint, 1.5);
                }
                double y0 = g.system ? 505. : 407.;
                bool refused =
                    hazard || (u.uiTime - u.refusedAt < 3. && u.scoutNote[0] && (!g.sailing() || d <= 3.));
                std::string label = hazard    ? hazard
                                    : refused ? u.scoutNote
                                    : off     ? u.scout.status()
                                    : d > 3.  ? "准星为目标"
                                              : "点选航点    拖动平移";
                text(label, x0, y0, 14, refused ? gold : muted);
                if (!refused && g.mode == Mode::Car)
                    text(f("%.0f m", off ? u.scout.distance : d), r, y0, 15., mint, 1.);
                else if (!refused) {
                    double charge = g.sailing() ? g.helmPod()->drive.energy * 100. : g.droneCharge;
                    text(f("电量   %.0f %%", charge), r, y0, 15., charge < 14. ? gold : mint, 1.);
                }
                button(x0, y0 + 24., 269., 40.,
                       off                   ? "J    手动接管"
                       : hazard              ? "拖动地图另选航点"
                       : d <= 3.             ? "J    沿当前航向"
                       : g.mode == Mode::Car ? "J    驶向目标"
                       : g.sailing()         ? "J    航行到这里"
                                             : "J    飞到这里",
                       GLFW_KEY_J, !off && !hazard);
                if (g.sailing() && !g.site() && span < 635. &&
                    flat(origin, {ShuttleBoat::trackX, 0., ShuttleBoat::trackZ}) < 162. + span &&
                    y0 + 112. < height - 142.) {
                    for (int j = 0; j < 3; ++j)
                        line(x0 + 11. * j, y0 + 93., x0 + 11. * j + 7., y0 + 93., 2., palette::violet);
                    text("渡船航道", x0 + 39., y0 + 93., 14., paper);
                    text("可穿越    禁停", r, y0 + 93., 14., muted, 1.);
                }
            }
            button(x0, height - 126, 269, 40, "Home    重新居中", GLFW_KEY_HOME);
        }
    }
    if (layer == 4) {
        text(bodies[focus].name, x0, 112, 24, paper);
        text(g.system  ? "推想轨道"
             : u.lunar ? (g.earth + epochOffset > 4018. * 86400. ? "外推轨道" : "JPL   /   DE441")
                       : "JPL   /   J2000",
             r, 111, 12, muted, 1);
        {
            text("天体参数", x0, 171, 17, muted);
            rule(207);
            auto p = g.positionKm();
            pair(243, focus == 9 ? "视界半径" : "平均半径", range(bodies[focus].radiusKm));
            pair(284, "距天体中心", range(length(positionOf(focus, g.earth) - p)));
            if (focus != start) {
                pair(325, focus == moonId ? "地月间距" : "轨道距离",
                     focus == moonId ? range(length(moonOffset(g.earth)))
                                     : range(length(positionOf(focus, g.earth))));
                pair(366, "公转周期", f("%.2f 天", bodies[focus].periodDays));
            }
            rule(401);
            text(focus == 0                        ? "光球层   ·   日珥   ·   日冕"
                 : focus == 9                      ? "旋转黑洞    ·    倾斜薄盘"
                 : (focus <= 8 || focus == moonId) ? "Solar System Scope   ·   CC BY 4.0"
                                                   : "表面与云系为程序化绘制",
                 x0, 436, 14, muted);
            button(x0, 476, 127, 38, "[    上一个", GLFW_KEY_LEFT_BRACKET);
            button(x0 + 139, 476, 130, 38, "]    下一个", GLFW_KEY_RIGHT_BRACKET);
            button(x0, 526, 269, 38, "Enter    返回轨道", GLFW_KEY_ENTER);
        }
        button(x0, height - 126, 269, 42, "F    领航至" + std::string(bodies[focus].name), GLFW_KEY_F, true);
    }
    tile(pane, 16., 1., height - 32., divider);
    shadeEdge(0, 0, pane, 86, alpha(navy, .92), alpha(navy, 0.), true);
    icon(g.orbit() ? Symbol::Planet : Symbol::Compass, 37., 36., 11., mint);
    if (u.surveying)
        mapLink(57, 36, 130, "轨道导航", switchA);
    else if (layer != 5) {
        double q = 56.;
        if (!g.system || (!g.orbit() && g.system == 1)) {
            mapLink(q, 36, 131,
                    g.flight.martian ? "G   火星测绘"
                    : g.orbit()      ? "G   地月系"
                    : g.system       ? u.forecast ? "G   地表" : "G   潮汐预报"
                    : u.flatMap      ? "G   地球仪"
                                     : "G   平面地图",
                    GLFW_KEY_G, g.orbit() ? u.lunar : u.flatMap || u.forecast);
            q += 147.;
        }
        if (g.orbit()) {
            mapLink(q, 36, 108, "行星系", switchA, !u.alternate && !u.lunar);
            mapLink(q + 116., 36, 114., "邻近恒星", switchB, u.alternate);
            if (g.flight.lunar)
                mapLink(q + 238., 36, 121., "H   月面测绘", GLFW_KEY_H);
        } else if (u.flatMap || u.forecast)
            mapLink(q, 36, 102., "地表", switchA);
        else if (!g.mapped() && u.alternate)
            mapLink(q, 36, 143, "Tab  卫星轨迹", switchA);
    }
    if (!g.system && !g.orbit() && g.streaming()) {
        mapLink(372., 36., 158., "/    查找城市", GLFW_KEY_SLASH, u.search);
        if (u.search) {
            auto& choices = matchPlace(u.query);
            double sx = std::min(364., pane - 411.), sy = 66.;
            tile(sx, sy, 395., 98. + choices.size() * 48., alpha(navy, .983));
            tile(sx, sy, 395., 2., mint);
            auto name = u.query.empty() ? "城市名或英文拼写" : u.query;
            text(name, sx + 17., sy + 28., 18., u.query.empty() ? muted : paper);
            text("Esc", sx + 375., sy + 28., 14., muted, 1.);
            for (size_t n = 0; n < choices.size(); n++) {
                auto& town = townSites()[choices[n]];
                double y = sy + 74. + 48. * n;
                bool over = hotspot(sx + 6., y - 22., 383., 44., townResult + int(n));
                if (!n || over)
                    tile(sx + 6., y - 21., 383., 42., alpha(mint, over ? .219 : .11));
                std::string label = placeName(town);
                if (label != town.name)
                    label += "   " + town.name;
                if (label.size() > 28)
                    label = label.substr(0, 24) + "...";
                text(label, sx + 17., y, 15., n && !over ? paper : mint);
                text(f("%.2f   %.2f", town.location.lat * 180. / pi, town.location.lon * 180. / pi), sx + 373.,
                     y, 13., muted, 1.);
            }
            text(choices.empty()                                       ? "未找到，试试英文拼写"
                 : u.exploring && g.freeDrive && g.roadSeat()          ? "Enter 定位    L 落车    V 空中查看"
                 : u.exploring && g.freeDrive && g.mode == Mode::Drone ? "Enter 定位    L 前往上空"
                                                                       : "Enter 定位    L 接驳    Esc 取消",
                 sx + 18., sy + 75. + 48. * choices.size(), 14., muted);
        }
    }
    if (u.canRelocate(g)) {
        const bool car = g.roadSeat(), quad = g.mode == Mode::Drone;
        const double w = car ? 306. : 211., x = cx - w * .5, y = height - 125.;
        bool warning = u.moveIssue && u.uiTime - u.moveFailed < 3.2;
        if (warning) {
            double width = measure(u.moveIssue, 15.) + 36.;
            tile(cx - width * .5, y - 43., width, 34., alpha(navy, .95));
            text(u.moveIssue, cx, y - 26., 15., gold, .5);
        }
        tile(x - 5., y - 5., w + 10., 51., alpha(navy, .964));
        if (u.movePending)
            button(x, y, w, 41, "Esc    取消转运", GLFW_KEY_ESCAPE);
        else if (car) {
            button(x, y, 148, 41, "L    就近落车", GLFW_KEY_L);
            button(x + 156., y, 150, 41, "V    空中查看", GLFW_KEY_V);
        } else
            button(x, y, w, 41, quad ? "L    转到准星上空" : "V    无人机空中查看",
                   quad ? GLFW_KEY_L : GLFW_KEY_V);
    }
    mapLink(width - 121., 36, 99., "M   返回", GLFW_KEY_M);
    std::string note = layer == 7    ? "拖动曲线或滚轮调整时间"
                       : layer == 5  ? "卫星过境后显露地形"
                       : layer == 6  ? "拖动平移   滚轮缩放"
                       : layer == 1  ? "滚轮缩小返回全貌   Home 居中"
                       : layer == 3  ? "点击恒星定位   / 搜索"
                       : layer == 4  ? "拖动旋转   滚轮缩放"
                       : u.surveying ? "拖动旋转   H 返回"
                                     : "滚轮放大到当地地形   Home 居中";
    double w = measure(note, 14.5) + 31;
    shadeEdge(0, height - 55, w + 53, 44, dark, alpha(dark, 0));
    label(note, 34., height - 34., 14.5, paper);
}
} // namespace tide

namespace tide {
void Hud::lunarMap(const Game& g, const Display& u) {
    auto& mesh = engine->moonMesh;
    auto& pr = mesh.map;
    auto& tiles = engine->lunarTiles;
    const bool mars = g.nearMars();
    double radius = u.moonScale(), step = rockRadius(mars) / radius;
    double progress = g.surveyClock(g.surveyBody()) / scanTime;
    mesh.prepare(true, synchronous, mars);
    const bool albedo = tiles.update(!mars, synchronous);
    bool detail = mesh.ready() && (mars || albedo);
    Geo cursor{u.angle, u.incline};
    V target = moonNormal(cursor);
    auto frame = moonTangent(target);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindVertexArray(engine->blank);
    pr.use();
    pr.set("screen", float(width), float(height));
    pr.set("radius", float(radius));
    pr.set("survey", float(progress));
    pr.set("layer", detail ? (mars ? 0 : tiles.level + 1) : -1);
    pr.set("sun", rockFrame(g.earth, mars).local(unit(-positionOf(mars ? 4 : moonId, g.earth))));
    anchorElevation(pr, target, mars);
    PlanetMaps::assign(pr);
    pr.set("sourceTex", 15);
    pr.set("terrain", 7);
    pr.frame("basis", frame.x, -frame.z, frame.y);
    sample(7, mesh.height);
    glActiveTexture(GL_TEXTURE15);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tiles.handle);
    glActiveTexture(GL_TEXTURE0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    edgeLights(124., 126.);
    auto project = [&](V n) {
        V relative = frame.local(n);
        return V(width * .5 + relative.x * radius, height * .5 + relative.z * radius, relative.y);
    };
    auto shown = [&](V p) {
        return p.z > .002 && p.x > 23. && p.x < width - 23. && p.y > 88. && p.y < height - 74.;
    };
    auto name = [&](V n, const char* label, Color tint, double y) {
        auto p = project(n);
        if (!shown(p))
            return;
        diamond(p.x, p.y, 8., navy);
        diamond(p.x, p.y, 6., tint);
        double w = measure(label, 14.);
        double x = std::clamp(p.x, 16. + .5 * w, width - 16. - w * .5);
        tile(x - .5 * w - 7, p.y + y - 12., w + 14., 24., navy);
        text(label, x, p.y + y, 14., tint, .5);
    };
    if (progress >= 0. && progress < 1. && u.zoom < 1.56) {
        auto point = [&](double t) {
            V n = Mapper::track(t);
            return project({n.x, n.y, -n.z});
        };
        V end = point(progress);
        V prev = end;
        for (int i = 1; i <= 260; i++) {
            V next = point(progress - .00029 * i);
            if (shown(prev) && shown(next) && i * .00029 < progress)
                line(prev.x, prev.y, next.x, next.y, 1.85, alpha(mint, .96 * (1. - i / 260.)));
            prev = next;
        }
        if (shown(end)) {
            dot(end.x, end.y, 8., navy);
            marker(end.x, end.y, 6., mint);
        }
    }
    auto a = g.active().pos;
    auto actor = moonNormal(u.surveyCenter(g));
    if (g.luna.landed) {
        MoonGround land(g.luna.anchor, mars);
        if (u.scoutMap(g) && progress >= 0.) {
            bool live = u.scout.current(g);
            V goal = live ? u.scout.target : u.scoutPoint(g);
            double d = flat(a, goal);
            auto p = project(actor), q = project(land.normal(goal.x, goal.z));
            if (live && shown(q)) {
                diamond(q.x, q.y, 7., mint);
                if (shown(p))
                    line(p.x, p.y, q.x, q.y, 1.7, mint);
            }
            bool available = live || (progress >= Mapper::firstImage(cursor) && u.moonWaypoint(g));
            auto prompt = live                 ? "J    手动接管"
                          : !u.moonWaypoint(g) ? "地平线以外"
                          : !available         ? "等待本区测绘"
                          : d < 3.             ? "J    沿当前航向"
                                               : "J    地形巡航";
            button(width - 346., height - 63., 176., 38., prompt, GLFW_KEY_J, available);
            if (u.uiTime - u.refusedAt < 3. && u.scoutNote[0])
                text(u.scoutNote, width - 170., height - 85., 15., gold, 1.);
            else if (d > 3. && available)
                text(f("%.0f m", d), width - 170., height - 85., 16., mint, 1.);
        }
        if (flat(a, {}) / step > 67.)
            name(g.luna.anchor, "着陆器", gold, -23.);
        if (flat(a, g.car.pos) / step > 57.)
            name(land.normal(g.car.pos.x, g.car.pos.z), mars ? "火星车" : "月球车", mint, 25.);
    }
    name(actor, !g.luna.landed ? "星下点" : "当前位置", gold, 25.);
    marker(42., 40., 9., mint);
    text(mars ? "火星" : "月球", 65., 38., 21., paper);
    text(f("%.4f° %c    %.4f° %c", fabs(u.incline) * 180. / pi, u.incline >= 0. ? 'N' : 'S',
           fabs(u.angle) * 180. / pi, u.angle >= 0. ? 'E' : 'W'),
         65., 67., 15., muted);
    if (progress >= Mapper::firstImage(cursor) && detail) {
        text(f("中心高程  %+.1f m", rockHeight(target, mars)), width - 36., 69., 15., mint, 1.);
    }
    text(progress < 0.    ? "暂无测绘数据"
         : progress >= 1. ? "全域覆盖"
                          : "卫星过境",
         width - 36., 38., 18., progress < 0. ? gold : mint, 1.);
    if (progress < 0.) {
        button(width * .5 - 105., height - 115., 210., 41., "H    释放测绘卫星", GLFW_KEY_H, true);
    } else {
        for (double d : {-1., 1.}) {
            line(width * .5 + d * 11., height * .5, width * .5 + d * 16., height * .5, 1., paper);
            line(width * .5, height * .5 + d * 11., width * .5, height * .5 + d * 16., 1., paper);
        }
    }
    double power = std::pow(10., floor(log10(116. * step))), dp = 116. * step / power;
    double m = (dp >= 5. ? 5. : dp >= 2. ? 2. : 1.) * power, widthM = m / step;
    double y = height - 39.;
    line(37., y, 37. + widthM, y, 1.6, paper);
    line(37., y - 5., 37., y + 2., 1.6, paper);
    line(37. + widthM, y - 5., 37. + widthM, y + 2., 1.6, paper);
    text(m >= 1000. ? f("%.0f km", m / 1000.) : f("%.0f m", m), 37., y - 21., 14., paper);
    text(u.surveying ? "滚轮   缩放     Home   定位     Tab   星图"
                     : "滚轮   缩放      拖动   移动      Home   定位",
         width * .5, y - 3., 15., paper, .5);
    mapLink(width - 150., y - 19., 115., "M    返回", GLFW_KEY_M, false);
}
} // namespace tide
