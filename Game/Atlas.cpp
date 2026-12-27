#include "Palette.h"
#include "Survey.h"
#include <cstdio>
#include <array>
#include <cmath>
#include <utility>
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
    V p = g.site() ? V{} : d.pointAway ? groundPoint({d.angle, d.incline}) : g.active().pos;
    return p + V(d.panX, 0., d.panZ);
}
double surfaceRadius(const Game& g) {
    return g.system ? bodies[home(g.system)].radiusKm * 1000. : sphereM;
}
double orientation(const Game& g, V p, double span) {
    if (g.system || span >= 700000.)
        return 0.;
    return (g.alpine ? gridAngle : gridNorth(p)) * (1. - smooth((span - 130000.) / 570000.));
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
    Color fill = over ? mint : selected ? palette::selected : palette::key;
    Color glyph = over ? palette::night : selected ? mint : paper;
    double cut = (std::min({w, h, 40.}) * .168);
    // One clipped corner keeps compact clusters legible as controls.
    Point a{float(x), float(y), -1, 0, fill}, b{float(x + w), float(y), -1, 0, fill},
        c{float(x + w), float(y + h - cut), -1, 0, fill}, d{float(x + w - cut), float(y + h), -1, 0, fill},
        e{float(x), float(y + h), -1, 0, fill};
    points.insert(points.end(), {a, b, c, a, c, d, a, d, e});
    if (selected && !over)
        tile(x, y, 2.3, h, mint);
    double size = std::min(15., (w - 10.) * 15. / std::max(1., measure(label, 15.)));
    text(label, x + w * .5, y + h * .48, size, glyph, .5);
}
void Hud::dot(double x, double y, double r, Color color, int steps) {
    if (r < 1.4) {
        tile(x - r, y - r, 2 * r, 2 * r, color);
        return;
    }
    Point a{float(x), float(y), -1, 0, color}, b{float(x + r), float(y), -1, 0, color};
    for (int j = 1; j <= steps; ++j) {
        double q = 2 * pi * j / steps;
        Point c{float(x + r * cos(q)), float(y + r * sin(q)), -1, 0, color};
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
    auto project = [&](V p) {
        p = p - centre;
        return V(cx + p.Dot(x) * mag, cy - p.Dot(y) * mag, 0);
    };
    std::array<std::pair<V, int>, 6> ticks;
    size_t tickCount = 0;
    for (double r : {2., 4., 8., 12., 16., 24.}) {
        if (r * mag > pane * 1.34)
            continue;
        V last;
        for (int j = 0; j <= 144; ++j) {
            double a = j * pi / 72.;
            V p = project(centre + V(r * cos(a), r * sin(a), 0));
            if (j && p.x > 12. && p.x < pane - 9 && p.y > 84 && p.y < height - 57)
                line(last.x, last.y, p.x, p.y, 1., alpha(grid, .49));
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
    const double maxD = std::min(122., std::max(24., pane / mag * 1.32));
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
        double px = cx + star.offset.Dot(x) * mag, py = cy - star.offset.Dot(y) * mag;
        if (px < 10. || px > pane - 10. || py < 87. || py > height - 66.)
            continue;
        ++visible;
        double radius = star.radius;
        tile(px - radius, py - radius, 2. * radius, 2. * radius, star.color, -.9f, 0, .8f, 1.);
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
        double w = measure(name.name, 12.5) + 15;
        if (p.x < 16 || p.x > pane - w - 24 || p.y < 111 || p.y > height - 95)
            continue;
        Rectangle bounds = {p.x + 3, p.y - 23, w + 13, 31};
        if (occupied(bounds))
            continue;
        labels.push_back(bounds);
        text(name.name, p.x + 10, p.y - 5, 12.5, muted);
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
    text("HYG   /   4.1", x0, 115, 13, mint);
    text(f("%d 颗可见", visible), width - 22, 115, 13, muted, 1);
    auto label = starName(id);
    if (const char* cn = Catalog::localName(label); cn[0])
        label = std::string(cn) + "   " + label;
    text(label, x0, 156, std::min(24., 258. * 24. / std::max(1., measure(label, 24))), paper);
    text(f("HYG %u", cat.stars[id].id), x0, 191, 15, muted);
    double pc = length(selected - origin[g.system]);
    text(f("%.3f", pc * 3.26156), x0, 248, 35, paper);
    text("光年", width - 27, 252, 16, mint, 1);
    tile(x0, 282, width - x0 - 23, 1, divider);
    auto field = [&](int y, const char* name, std::string s) {
        text(name, x0, y, 15, muted);
        text(s, width - 25, y, 15, paper, 1);
    };
    field(312, "相对距离", f("%.3f pc", pc));
    field(347, "绝对星等", f("%.2f", cat.stars[id].absmag));
    field(382, "色指数  B-V", f("%.2f", cat.stars[id].ci));
    field(417, "当前星域", g.system ? g.system == 1 ? "回声" : "比邻星" : "太阳系");
    if (u.search) {
        tile(x0, 455, 269, 42, Color{.048, .151, .171, .99});
        text(u.query.empty() ? "星名或 HYG 编号" : u.query + "_", x0 + 12, 476,
             std::min(17., 17. * 242. / std::max(1., measure(u.query + "_", 17))), paper);
        if (found >= 0)
            hotspot(x0, 504, 106, 43, GLFW_KEY_ENTER);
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
    text("HYG 4.1   ·   David Nash   ·   CC BY-SA 4.0", x0, height - 84, 12.2, muted);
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
        if (u.zoom < 3.) {
            for (int i = 0; i < Traffic::count; ++i) {
                auto car = g.traffic.pose(i);
                auto q = pt(car.pos);
                if (!valid(q))
                    continue;
                V d = forward(car.yaw);
                line(q.x - 3 * d.x, q.y - 3 * d.z, q.x + 3 * d.x, q.y + 3 * d.z, 2.2, alpha(paper, .72));
            }
            symbol({-67, 8, -81}, "高架铁路", muted, false);
        }
        for (int i = 0; i < int(nodes.size()); ++i)
            if (!(g.taken & (1 << i)))
                symbol(nodes[i].pos, "", gold, false);
        symbol(fabricator, "制造台", paper);
        symbol(g.pad(), g.stage == 5 ? "飞船" : "船坞", paper);
        if (g.stage >= 1 && !g.work.stripped)
            symbol(g.work.pilot ? g.roadCar.pos : g.car.pos, "07", gold, false);
    } else if (g.alpine)
        symbol({0., 0., 0.}, "雪岭", paper);
    else {
        symbol(pads[g.system], "飞船", paper);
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
    if (!g.site() && flat(origin, initial) > 198.) {
        V towards = unit(V(initial.x - origin.x, initial.z - origin.z, 0.));
        V c(cx, cy, 0.);
        double reach = std::min((cx - 86.) / std::max(.01, std::abs(towards.x)),
                                (cy - 121.) / std::max(.01, std::abs(towards.y)));
        V mark = c + towards * reach;
        tile(mark.x - 64., mark.y - 15., 128., 30., dark);
        text(f("昼岸  %.1f km", flat(origin, initial) * .001), mark.x, mark.y, 13., paper, .5);
        line(mark.x, mark.y + 16., mark.x + towards.x * 13., mark.y + 16. + towards.y * 13., 2., mint);
    }
    if (valid(a)) {
        V d = forward(g.active().yaw), side = right(g.active().yaw);
        circle(a.x, a.y, 19, alpha(mint, .51), 1.5);
        dot(a.x, a.y, 10, navy);
        for (double k : {-1., 1.}) {
            V p = a - d * 6 + side * 6 * k;
            line(a.x + d.x * 10, a.y + d.z * 10, p.x, p.y, 3.2, mint);
            line(p.x, p.y, a.x - d.x * 3, a.y - d.z * 3, 2., mint);
        }
    }
    double metres = scale > 35. ? 2. : scale > 14. ? 5. : scale > 7. ? 10. : scale > 2.8 ? 25. : 50.;
    double x = 35, y = height - 90;
    tile(x - 10, y - 33, metres * scale + 26., 47, navy);
    line(x, y, x + metres * scale, y, 2, paper);
    for (double k : {0., .5, 1.})
        tile(x + k * metres * scale - 1, y - 4, 2, 8, paper);
    text(f("%.0f m", metres), x, y - 18, 14, paper);
    dot(pane - 50, 128, 25, navy);
    double north = g.system ? 0. : g.alpine ? gridAngle : gridNorth(origin);
    V base(pane - 50, 128, 0), toward(sin(north), -cos(north), 0), b(cos(north), sin(north), 0);
    V tag = base + toward * 14., tip = base + toward * 5., tail = base - toward * 15.;
    text("N", tag.x, tag.y, 13, mint, .5);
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
void Display::slideChart(const Game& g, double dx, double dy) {
    double span = globeSpan(g);
    if (layer(g) == 1) {
        if (g.site()) {
            double bound = g.site() == 1 ? 200. : 234.;
            panX = std::clamp(panX + dx * span, -bound, bound);
            panZ = std::clamp(panZ + dy * span, -bound, bound);
        } else {
            V p = mapOrigin(g, *this) + V(dx * span, 0., dy * span);
            Geo q = geography(p);
            angle = q.lon;
            incline = q.lat;
            panX = panZ = 0.;
            pointAway = true;
        }
    } else if (!g.site() && span < 130000.) {
        Geo q = geography(mapOrigin(g, *this) + V(dx * span, 0., dy * span));
        angle = q.lon;
        incline = q.lat;
        pointAway = true;
    } else {
        if (g.site() && span < 250000.)
            return;
        double bearing = orientation(g, mapOrigin(g, *this), span);
        double tu = cos(bearing) * dx + sin(bearing) * dy;
        double tv = -sin(bearing) * dx + cos(bearing) * dy;
        double step = span / surfaceRadius(g);
        if (!g.site())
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
    int mode = layer(g);
    auto newZoom = zoom * exp(std::clamp(steps, -70., 70.) * .126);
    if ((mode == 0 || mode == 5) && siteKnown(g) && !g.orbit()) {
        if (newZoom >= 2.85) {
            alternate = true;
            flatMap = false;
            panX = panZ = 0.;
            zoom = std::min(9., .85 * newZoom / 2.85);
            if (g.site()) {
                angle = g.location().lon;
                incline = g.location().lat;
            }
            actions.clear();
        } else {
            if (newZoom > 1.25 && steps > 0. && (g.site() || !pointAway)) {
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
        bool away = !g.site() && (pointAway || std::abs(panX) + std::abs(panZ) > 1.);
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
    const bool skyChart = layer == 2;
    const double pane = skyChart ? width : width - 318, cx = pane * .5, cy = height * (skyChart ? .486 : .513);
    double span = u.globeSpan(g);
    bool groundChart = layer == 1 || ((layer == 0 || (layer == 5 && u.siteKnown(g))) && !g.orbit());
    double morph =
        groundChart ? 1. - smooth((span - (g.system ? 310. : 90000.)) / (g.system ? 3200. : 430000.)) : 0.;
    double globeRadius =
        groundChart ? height * surfaceRadius(g) / span : std::min(pane * .423, height * .368) * u.zoom;
    V origin = mapOrigin(g, u);
    double x0 = pane + 24, r = width - 24;
    V east(-sin(u.angle), 0, cos(u.angle));
    V north(-cos(u.angle) * sin(u.incline), cos(u.incline), -sin(u.angle) * sin(u.incline));
    V front(cos(u.angle) * cos(u.incline), sin(u.incline), sin(u.angle) * cos(u.incline));
    V e(cos(u.angle), 0, sin(u.angle)),
        n(-sin(u.angle) * sin(u.incline), cos(u.incline), cos(u.angle) * sin(u.incline));
    const int layout = u.solarChart(g) ? u.orbitScale : 0;
    const double scalePx = std::min(height * .571, pane * .399) * u.zoom;
    double modelRadius = g.system ? length(positionOf(home(g.system), g.earth)) : 1.;
    auto compress = [&](V world) {
        if (g.system)
            return world * (.73 / modelRadius);
        if (layout)
            return world / ((layout == 1 ? 2. : 31.) * au);
        // Overview: preserve true position angles. Give neighbouring inner
        // orbits enough radial room without altering the physical ephemeris.
        constexpr double axes[] = {0., .387, .723, 1., 1.524, 5.203, 9.54, 19.19, 30.07, 40.};
        constexpr double target[] = {0., .206, .31, .43, .553, .674, .787, .899, .998, 1.09};
        double d = length(world) / au;
        if (d < 1.e-10)
            return V{};
        int k = 1;
        while (k < 9 && d > axes[k])
            ++k;
        double fraction = (d - axes[k - 1]) / (axes[k] - axes[k - 1]);
        double radius = target[k - 1] + fraction * (target[k] - target[k - 1]);
        return world * (radius / (d * au));
    };
    V centre{};
    auto project = [&](V world) {
        V p = world - centre;
        return V(cx + p.Dot(e) * scalePx, cy + p.Dot(n) * scalePx, 0.);
    };
    auto inBounds = [&](V a) {
        return a.x > 12 && a.x < pane - 12 && a.y > (skyChart ? 13 : 76) && a.y < height - (skyChart ? 87 : 65);
    };
    int start = central(g.system), last = u.lunar ? 1 : g.system ? home(g.system) : 8;
    auto bodyAt = [&](int slot) { return u.lunar ? (slot == 0 ? 3 : moonId) : slot; };
    int chartId = u.lunar ? 3 : g.system;
    const int focus = u.shownBody(g);
    bool portal = u.solarChart(g) && u.gatePlot && focus == 6;
    V earthKm = u.lunar ? positionOf(3, g.earth) : V{};
    constexpr double lunarScale = .875 / 400000.;
    auto chartPoint = [&](V p) { return u.lunar ? (p - earthKm) * lunarScale : compress(p); };
    std::array<float, 9 * 4> markers{};
    constexpr double radiusPx[] = {21., 4.4, 6.5, 8.1, 5.3, 13.1, 11.8, 8.5, 8.2, 70., 18., 46., 15.};
    auto markerRadius = [&](int id) {
        double base = u.lunar ? (id == 0 ? 38. : 10.4) : radiusPx[id];
        if (layout == 2 && id <= 4)
            base *= .124 + .876 * smooth((u.zoom - 1.) / 18.);
        if (layout == 2 && id > 4)
            base *= .68 + .32 * smooth((u.zoom - 1.) / 2.);
        return base * std::clamp(std::sqrt(u.zoom), .8, 1.37);
    };
    if (layer == 2 && (tracks.epoch != g.earth || tracks.system != chartId || tracks.scale != layout)) {
        tracks.epoch = g.earth;
        tracks.system = chartId;
        tracks.scale = layout;
        for (int id = start; id <= last; ++id) {
            tracks.points[id - start] = chartPoint(positionOf(bodyAt(id), g.earth));
            if (id == start)
                continue;
            auto& path = tracks.path[id - start - 1];
            if (u.lunar) {
                // One sidereal month in an Earth-centred inertial plane.
                // Perturbations prevent exact closure. Do not join the ends.
                for (int j = 0; j <= pathSteps; ++j)
                    path[j] =
                        moonOffset(g.earth + j * bodies[moonId].periodDays * 86400. / pathSteps) * lunarScale;
            } else {
                for (int j = 0; j < pathSteps; ++j)
                    path[j] = compress(positionOf(id, g.earth, j * 2 * pi / pathSteps));
                path.back() = path.front();
            }
        }
    }
    if (layer == 2 && u.zoom > 1.08) {
        int tracked = u.lunar ? int(focus == moonId) : layout == 1 && focus > 4 ? 0 : focus - start;
        centre = tracks.points[tracked] * smooth((u.zoom - 1.08) / .85);
    }
    if (layer == 2)
        for (int id = start; id <= last; ++id) {
            auto pos = project(tracks.points[id - start]);
            int k = 4 * (id - start);
            markers[k] = float(pos.x);
            markers[k + 1] = float(pos.y);
            markers[k + 2] = float(markerRadius(id));
        }
    auto displayBody = [&](int id) {
        int j = 4 * (id - start);
        return V(markers[j], markers[j + 1], 0.);
    };
    double bearing = groundChart ? orientation(g, origin, span) : 0.;
    V gridEast = east * cos(bearing) + north * sin(bearing),
      gridUp = north * cos(bearing) - east * sin(bearing);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindVertexArray(engine->blank);
    chart.use();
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
    bool earthDetail = !g.system && groundChart && span < 880000.;
    if ((layer == 0 || layer == 1 || layer == 6) && !g.system)
        engine->topo.prepareDEM();
    if (earthDetail) {
        V location = g.alpine ? groundPoint(valleyGeo) + origin : origin;
        engine->topo.update(location, span, u.uiTime, synchronous);
        engine->topo.submit(chart);
        chart.set("viewOrigin", 0.f, 0.f);
        chart.set("walkOrigin", float(origin.x), float(origin.z));
        auto biome = regionAt(location.x, location.z);
        chart.set("biome", g.alpine ? 2700.f : float(biome.snow), float(biome.dryness));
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
    chart.set("bodyCount", chartId ? 2 : layout == 1 ? 5 : 9);
    glUniform4fv(chart.get("place[0]"), 9, markers.data());
    for (int j = 0; j < 4; ++j)
        sample(j, engine->tex[j]);
    sample(4, engine->topo.dem);
    sample(5, engine->tex[4]);
    sample(6, engine->tex[5]);
    sample(7, engine->elevation[std::max(0, g.site() - 1)]);
    sample(8, engine->atlas);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    auto rule = [&](double y) { tile(x0, y, 268, 1, divider); };
    auto pair = [&](double y, const std::string& name, const std::string& value, Color c = paper) {
        text(name, x0, y, 14, muted);
        text(value, r, y, 15, c, 1.);
    };
    auto surfaceName = g.alpine                               ? "雪岭"
                       : g.system == 2                        ? "赤原"
                       : g.system                             ? "夜海"
                       : flat(g.active().pos, initial) > 420. ? "地表勘探"
                                                              : "昼岸港";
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
        icon(pads[1], "飞船", paper);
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
    if (layer == 3)
        drawStars(g, cat, u, cx, cy, pane);
    if (layer == 0 || layer == 1 || layer == 5 || layer == 6) {
        if (layer == 1)
            drawTerrainMap(g, u, cx, cy, pane);
        if ((layer == 0 || layer == 5) && span <= localSpan(g) * 2.4 && !g.orbit()) {
            Display local;
            local.pointAway = u.pointAway;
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
            if ((layer == 6 || landingSite.Dot(front) > 0.) && inBounds(p)) {
                circle(p.x, p.y, 13, alpha(paper, .73), 1.6);
                dot(p.x, p.y, 6, dark);
                dot(p.x, p.y, 4, gold);
                int dir = p.x + 164 < pane ? 1 : -1;
                double yy = p.y > 153 ? p.y - 37 : p.y + 37;
                line(p.x + dir * 9, p.y + (yy < p.y ? -9 : 9), p.x + dir * 37, yy, 1.4, gold);
                double tx = p.x + dir * 93;
                tile(tx - 56, yy - 18, 112, 36, navy);
                text(surfaceName, tx, yy, 16, paper, .5);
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
        text(g.system == 0   ? "地球   /   SOL 03"
             : g.system == 1 ? "回声   /   ECHO 09"
                             : "比邻星 b   /   PROX b",
             x0, 115, 14, mint);
        text(surfaceName, x0, 165, 31, paper);
        rule(202);
        if (groundChart && span > localSpan(g) * 2.4) {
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
                if (g.alpine && layer == 1)
                    centre = g.location();
                pair(239, "经度", f("%.4f° %s", std::abs(centre.lon) * 180 / pi, centre.lon < 0. ? "W" : "E"),
                     mint);
                pair(276, "纬度", f("%.4f° %s", std::abs(centre.lat) * 180 / pi, centre.lat < 0. ? "S" : "N"),
                     mint);
                double sea = relief(centre), metres = flightDistance(g.location(), centre);
                bool local = layer == 1 || morph > .46;
                pair(313, local ? "地形高度" : "区域高程",
                     f("%+.0f m", local ? surfaceHeight(g.site(), origin.x, origin.z) + 2. : sea));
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
                bool can = g.mode == Mode::Foot && g.stage >= 2 && (!g.alpine || layer != 1);
                if (can && (layer == 6 || u.pointAway)) {
                    for (double k : {-1., 1.}) {
                        line(cx + 7. * k, cy, cx + 19. * k, cy, 1.6, paper);
                        line(cx, cy + 7. * k, cx, cy + 19. * k, 1.6, paper);
                    }
                    circle(cx, cy, 10., mint, 1.5);
                }
                if (can) {
                    button(x0, 401, 269, 42, "L    接驳舱前往准星", GLFW_KEY_L, true);
                    if (u.uiTime - u.refusedAt < 3.)
                        text("水域或陡坡，请移动准星", x0, 467, 14, gold);
                    else
                        text("拖动地图选点，滚轮查看地表", x0, 467, 14, muted);
                } else
                    text(g.stage < 2 ? "解锁无人机后可在全球选点" : "断开遥控后可以乘车", x0, 434, 14, muted);
                if (g.mode == Mode::Foot)
                    button(x0, 497, 269, 44, g.alpine ? "P    乘列车返回昼岸港" : "P    乘列车到雪岭",
                           GLFW_KEY_P, !can);
            }
            button(x0, height - 126, 269, 40, "Home    重新居中", GLFW_KEY_HOME);
        }
    }
    if (layer == 2 || layer == 4) {
        if (layer == 2) {
            auto clipped = [&](V p) {
                for (int j = start; j <= last; ++j) {
                    double r = markerRadius(j) * (j == 6 ? 2.3 : 1.06) + 2.;
                    if ((p - displayBody(j)).GetSquaredLength() < r * r)
                        return true;
                }
                return false;
            };
            for (int id = start + 1; id <= last; ++id) {
                if (layout == 1 && id > 4)
                    continue;
                double highlight = std::atan2(tracks.points[id - start].z, tracks.points[id - start].x);
                V prior;
                // Solve the elliptic orbit at equal intervals of mean anomaly.
                for (int j = 0; j <= pathSteps; ++j) {
                    V p = project(tracks.path[id - start - 1][j]);
                    if (j && inBounds(p) && inBounds(prior) && !clipped(p) && !clipped(prior)) {
                        V path = tracks.path[id - start - 1][j];
                        double v = .5 + .5 * cos(std::atan2(path.z, path.x) - highlight + .6);
                        if (focus == bodyAt(id))
                            glowLine(prior, p, 1.49, alpha(mint, .58 + .4 * v));
                        else
                            line(prior.x, prior.y, p.x, p.y, 1.05,
                                 Color{.55, .74, .88, float(.196 + .409 * v)});
                    }
                    prior = p;
                }
            }
            // Plot a ship-target bearing, not a promised collision-free path.
            V vessel = project(chartPoint(g.positionKm()));
            V aim = portal ? project(chartPoint(saturnMouth(g.earth)))
                           : displayBody(u.lunar ? int(focus == moonId) : focus);
            if (inBounds(vessel) && inBounds(aim) && length(aim - vessel) > 60.) {
                V axis = unit(aim - vessel);
                double stop = length(aim - vessel) - markerRadius(u.lunar ? int(focus == moonId) : focus) - 13.;
                for (double startD = 12.; startD + 6. < stop; startD += 12.) {
                    V p = vessel + axis * startD, q = p + axis * 6.;
                    if (!clipped(p) && !clipped(q))
                        line(p.x, p.y, q.x, q.y, 1.4, alpha(gold, .78));
                }
            }
            std::vector<Rectangle> labels;
            labels.reserve(22);
            for (int id = start; id <= last; ++id) {
                auto p = displayBody(id);
                double x = markerRadius(id) * (id == 6 ? 1.99 : 1.);
                labels.push_back({p.x - x - 3, p.y - x - 3, x * 2 + 6, x * 2 + 6});
            }
            // The mouth and Saturn are only a few thousandths of an AU
            // apart. Keep the world coordinate fixed and offset its label.
            if (u.solarChart(g) && layout != 1) {
                auto p = project(chartPoint(saturnMouth(g.earth)));
                auto sat = displayBody(6);
                if (inBounds(p)) {
                    double dx = p.x > pane - 208 ? -1. : 1., dy = p.y < 182 ? 1. : -1.;
                    auto a = p + V(dx * 49., dy * 43., 0.);
                    Color c = portal ? mint : Color{.752, .68, .943, 1.};
                    Rectangle label{a.x + (dx < 0. ? -92. : -12.), a.y - 13., 104., 26.};
                    bool over = hotspot(label.x, label.y, label.w, label.h, pickMouth);
                    labels.push_back(label);
                    double r = length(sat - p) < markerRadius(6) * 2. ? markerRadius(6) * 1.58 : 0.;
                    if (r < .01)
                        circle(p.x, p.y, 4., c);
                    auto start = p + unit(a - p) * r;
                    line(start.x, start.y, a.x, a.y, 1., alpha(c, .73));
                    tile(label.x, label.y, label.w, label.h, over ? navy : dark);
                    circle(a.x, a.y, 7.8, c, 1.2, 24);
                    circle(a.x, a.y, 4., alpha(c, .74), 1., 16);
                    text("土星虫洞", a.x + dx * 17., a.y, 14, over ? paper : c, dx < 0. ? 1. : 0.);
                }
            }
            for (int id = start; id <= last; ++id) {
                auto a = displayBody(id);
                int body = bodyAt(id);
                if (!inBounds(a))
                    continue;
                if (layout == 2 && u.zoom < 6. && id < 5 && focus != id)
                    continue;
                if (layout == 1 && id > 4)
                    continue;
                double bodyR = markerRadius(id) * (id == 6 ? 1.86 : 1.);
                double hitR = std::max(12., bodyR + 6.);
                bool hover = hotspot(a.x - hitR, a.y - hitR, 2 * hitR, 2 * hitR, pickBody + body);
                bool selected = focus == body;
                Color c = selected ? mint : home(g.system) == body ? gold : paper;
                if (selected || hover) {
                    double outer = bodyR + 11.;
                    circle(a.x, a.y, bodyR + 6, alpha(c, .69), 1.2, 64);
                    for (int sx : {-1, 1})
                        for (int sy : {-1, 1}) {
                            V v = a + V(sx * outer, sy * outer, 0);
                            line(v.x, v.y, v.x - sx * 6, v.y, 1.5, c);
                            line(v.x, v.y, v.x, v.y - sy * 6, 1.5, c);
                        }
                } else if (body == home(g.system))
                    circle(a.x, a.y, bodyR + 5, alpha(c, .78), 1.4);
                std::string label = bodies[body].name;
                if (!g.deep() && body == home(g.system))
                    label += " · 当前";
                double w = measure(label, 14.5) + 11, tx = a.x, ty = -1.;
                for (auto offset :
                     {V(0., 1., 0), V(0., -1., 0), V(1., 0., 0), V(-1., 0., 0), V(1., 1., 0), V(-1., -1., 0),
                      V(1., -1., 0), V(-1., 1., 0), V(0., 1.73, 0), V(0., -1.73, 0)}) {
                    double x = a.x + offset.x * (bodyR + 15 + w * .5), y = a.y + offset.y * (bodyR + 23.);
                    Rectangle b{x - w * .5, y - 11., w, 22};
                    if (b.x < 7 || b.y < 84 || x + w * .5 > pane - 7 || y + 15 > height - 58 ||
                        std::any_of(labels.begin(), labels.end(), [&](auto& box) { return b.overlaps(box); }))
                        continue;
                    tx = x;
                    ty = y;
                    labels.push_back(b);
                    break;
                }
                if (ty > 84 && ty < height - 56) {
                    text(label, tx + 1., ty + 1., 14.5, dark, .5);
                    text(label, tx, ty, 14.5, c, .5);
                    hotspot(tx - w * .5, ty - 11, w, 22, pickBody + body);
                }
            }
            if (layout) {
                double barAu = (layout == 1 ? .5 : 5.) / std::pow(2., floor(log2(std::max(1., u.zoom))));
                double w = barAu * scalePx / (layout == 1 ? 2. : 31.);
                double y = height - 117.;
                tile(24, y - 38, w + 59, 56, navy);
                text(f("%.3g AU", barAu), 38, y - 21, 14, mint);
                line(38, y, 38 + w, y, 1.6, paper);
                for (double step : {0., .5, 1.})
                    tile(37 + step * w, y - 4, 2, 9, paper);
            }
            if (g.deep()) {
                V p = vessel;
                if (inBounds(p)) {
                    diamond(p.x, p.y, 8, gold);
                    if (p.y > 130)
                        text("飞船", p.x, p.y - 26, 14, gold, .5);
                }
            }
        }
        std::string label = g.system == 1   ? "回声星域"
                            : g.system == 2 ? "比邻星系"
                            : u.lunar       ? "地月系"
                                            : "太阳系";
        if (layer == 2) {
            // Thin floating target rail keeps the orbital plane unobstructed.
            tile(18, 18, 177, 37, dark);
            tile(18, 18, 2., 37, mint);
            text(label, 32, 36, 17., paper);
            text(u.lunar ? "DE441" : g.system ? "航区" : "J2000", 180, 36, 12., muted, 1.);
            if (!g.system)
                button(204, 18, 110, 37, u.lunar ? "G  太阳系" : "G  地月系", GLFW_KEY_G, u.lunar);
            button(g.system ? 204 : 322, 18, 115, 37, "Tab  恒星", switchB);
            if (!g.deep())
                button(g.system ? 327 : 445, 18, 105, 37, "O  变轨", GLFW_KEY_O);
            button(width - 107, 18, 89, 37, "M  返回", GLFW_KEY_M);
            if (u.solarChart(g))
                button(width - 502., 18, 118, 37, "K  土星虫洞", GLFW_KEY_K, portal);
            if (!g.system && !g.deep()) {
                button(width - 373, 18, 117, 37, "1  夜海", GLFW_KEY_1, g.route == 1);
                if (g.returned || u.trial)
                    button(width - 249, 18, 135, 37, "2  比邻星 b", GLFW_KEY_2, g.route == 2);
            }
            if (g.system && !g.deep())
                button(width - 313., 18., 193., 37., g.mapped() ? "H   查看测绘" : "H   释放测绘卫星",
                       GLFW_KEY_H, true);
            double y = height - 84.;
            tile(16, y, width - 32, 69, alpha(navy, .847));
            tile(16, y, width - 32, 1, divider);
            double d = length((portal ? saturnMouth(g.earth) : positionOf(focus, g.earth)) - g.positionKm());
            button(27, y + 14, 36, 41, "[", GLFW_KEY_LEFT_BRACKET);
            text(portal ? "土星虫洞" : bodies[focus].name, 80., y + 22, 19, paper);
            text(range(d), 80., y + 48, 13.4, gold);
            button(207., y + 14, 36, 41, "]", GLFW_KEY_RIGHT_BRACKET);
            double available = std::min(474., width - 730.);
            double span = std::min(54., available / (last - start + 1));
            double rail = 260.;
            for (int j = start; j <= last; j++) {
                double x = rail + (j - start + .5) * span;
                int i = bodyAt(j);
                bool over = hotspot(x - span * .48, y + 4, span * .96, 61, pickBody + i);
                Color c = i == focus ? mint : home(g.system) == i ? gold : over ? paper : muted;
                double h = i == focus ? 1. : over ? .63 : .17;
                double ball = std::clamp(markerRadius(j) * .32, 2.6, 6.);
                dot(x, y + 22, ball, alpha(c, .6 + .4 * h));
                if (i == 6)
                    line(x - 8, y + 24, x + 8, y + 20, 1., c);
                if (i == focus || over)
                    circle(x, y + 22, 10., alpha(c, h), 1.4);
                text(bodies[i].name, x, y + 46,
                     std::min(13., 13. * (span - 3) / std::max(1., measure(bodies[i].name, 13.))), c, .5);
            }
            if (u.solarChart(g))
                button(width - 462, y + 14, 162, 41,
                       layout == 1   ? "Z   2 AU  线性"
                       : layout == 2 ? "Z   31 AU  线性"
                                     : "Z   压缩轨道",
                       GLFW_KEY_Z, layout != 0);
            if (u.lunar) {
                text(f("地月间距   %.0f km", length(moonOffset(g.earth))), width - 320, y + 22, 14, paper, 1.);
                text(f("亮面   %.1f %%",
                       50. * (1. + unit(earthKm + moonOffset(g.earth)).Dot(unit(moonOffset(g.earth))))),
                     width - 320, y + 46, 13., muted, 1.);
            }
            if (g.system && !u.lunar)
                text(g.system == 1 ? "回声    12 GM / c²" : "比邻星    11.186 d", width - 320, y + 35, 14,
                     muted, 1.);
            if (portal)
                button(width - 290, y + 14, 120, 41, "J  手动", GLFW_KEY_J);
            else
                button(width - 290, y + 14., 120, 41, "Enter  近观", GLFW_KEY_ENTER);
            button(width - 161, y + 14., 132, 41, "F  领航", GLFW_KEY_F, true);
            return;
        }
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
                 : focus == 9                      ? "非旋转模型   ·   薄吸积盘"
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
    if (u.surveying) {
        button(20, 20, 130, 37, "轨道导航", switchA);
    } else if (layer != 5) {
        double q = 20.;
        if (!g.system || (!g.orbit() && g.system == 1)) {
            button(q, 20, 139, 37,
                   g.orbit()   ? "G   地月系"
                   : g.system  ? u.forecast ? "G   地表" : "G   潮汐预报"
                   : u.flatMap ? "G   地球仪"
                               : "G   平面地图",
                   GLFW_KEY_G, g.orbit() ? u.lunar : u.flatMap || u.forecast);
            q += 147.;
        }
        if (g.orbit()) {
            button(q, 20, 108, 37, "行星系", switchA, !u.alternate && !u.lunar);
            button(q + 116., 20, 114., 37, "邻近恒星", switchB, u.alternate);
        } else if (u.flatMap || u.forecast)
            button(q, 20, 102, 37, "地表", switchA);
        else if (!g.mapped() && u.alternate)
            button(q, 20, 143, 37, "Tab  卫星轨迹", switchA);
    }
    button(width - 127, 20, 103, 37, "M  返回", GLFW_KEY_M);
    std::string note = layer == 7    ? "拖动曲线或滚轮调整时间"
                       : layer == 5  ? "卫星过境后显露地形"
                       : layer == 6  ? "拖动平移   滚轮缩放"
                       : layer == 1  ? "滚轮缩小返回全貌   Home 居中"
                       : layer == 3  ? "点击恒星定位   / 搜索"
                       : layer == 4  ? "拖动旋转   滚轮缩放"
                       : u.surveying ? "拖动旋转   H 返回"
                                     : "滚轮放大到当地地形   Home 居中";
    double w = measure(note, 13) + 31;
    tile(20, height - 49, w, 30, dark);
    text(note, 34., height - 34., 13., muted);
}
} // namespace tide
