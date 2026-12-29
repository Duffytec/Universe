#include "Palette.h"
#include <cstdio>
#include <fstream>

namespace tide {
namespace {
using palette::amber;
using palette::fade;
using palette::ice;
using palette::muted;
using palette::night;
using palette::rule;
using palette::white;
using Color = Hud::Color;

std::string lastPlace(const Game& g) {
    const char* location = g.onMoon()       ? "月面"
                           : g.entering()   ? "大气再入"
                           : g.powered()    ? "发射场"
                           : g.transit()    ? "虫洞内部"
                           : g.deep()       ? "深空"
                           : g.flight.lunar ? "月球轨道"
                           : g.orbit()      ? "近轨"
                           : g.system == 1  ? "夜海"
                           : g.system == 2  ? "赤原"
                           : g.alpine       ? "雪岭"
                                            : "昼岸港";
    long long t = static_cast<long long>(g.proper);
    char buf[100];
    std::snprintf(buf, sizeof(buf), "%s      %02lld:%02lld:%02lld", location, t / 3600, t / 60 % 60, t % 60);
    return buf;
}
} // namespace
void Hud::shadeEdge(double x, double y, double w, double h, Color left, Color right, bool vertical) {
    Point a{float(x), float(y), -1, 0, left};
    Point b{float(x + w), float(y), -1, 0, vertical ? left : right};
    Point c{float(x + w), float(y + h), -1, 0, right};
    Point d{float(x), float(y + h), -1, 0, vertical ? right : left};
    points.insert(points.end(), {a, b, c, c, d, a});
}
void Hud::marker(double x, double y, double r, Color tint) {
    // An open ring with a short, inclined approach. Used for focus on the
    // menu and the active course, never in place of a manoeuvre arrow.
    double a = -.52;
    for (int i = 0; i < 26; i++) {
        double p = a + .43 + i * 5.42 / 26., q = p + 5.42 / 26.;
        line(x + cos(p) * r, y + sin(p) * r, x + cos(q) * r, y + sin(q) * r, 1.41, tint);
    }
    dot(x, y, r * .295, tint, 12);
    line(x + r * .68, y - r * .387, x + r * 1.62, y - r * .929, 1.36, tint);
}
void Hud::wordmark(double x, double y, double s, double phase) {
    // The two parts of a single, projected orbital arc pass behind and
    // underneath the two characters. One high-resolution glyph strip.
    auto mark = [=](double angle) {
        double u = cos(angle) * 151., v = sin(angle) * 39.;
        return V(x + s * (133. + u + .27 * v), y + s * (71. + v - .279 * u), 0);
    };
    auto arc = [&](double a, double b, double opacity) {
        auto p = mark(a);
        for (int j = 1; j <= 72; j++) {
            double t = j / 72.;
            auto q = mark(a + (b - a) * t);
            line(p.x, p.y, q.x, q.y, s * (.69 + .8 * t), fade(ice, opacity * (.18 + .82 * t)));
            p = q;
        }
    };
    arc(pi - .12, pi + .94, .6);
    arc(4.71, 6.65, .79);
    tile(x - 7 * s, y - 8 * s, 296 * s, 144 * s, white, 0., 1. - dv * 3.6f, du * 7.4f, dv * 3.6f);
    arc(.88, 2.96, .61);
    auto p = mark(5.975 + .107 * sin(phase * .27));
    double z = s * (1. + .09 * sin(phase * 1.45));
    tile(p.x - 14 * z, p.y - 14 * z, 28 * z, 28 * z, fade(ice, .42), -.9f, 0, .8f, 1.);
    dot(p.x, p.y, 3.2 * z, white);
    // Letter spacing independent of the rasterized alphabet's side bearings.
    const char* name = "FARTIDE";
    double x0 = x + 22 * s;
    for (int i = 0; i < 7; i++) {
        if (i == 3)
            x0 += 20 * s;
        text(std::string_view(name + i, 1), x0, y + 160 * s, 19 * s, white, .5);
        x0 += 34 * s;
    }
}
void Hud::drawPractice(const Display& u) {
    double left = std::clamp(width * .063, 64., 137.);
    double mid = height * .5;
    constexpr Color ink{.012, .035, .065, 1.};
    double wing = left + 44. * exerciseGroups + 25.;
    // The game camera is already drawing the player's exact initial state.
    // Only the left margin and control strip require a contrast gradient.
    shadeEdge(0., 0., wing * .73, height, fade(ink, .978), fade(ink, .78));
    shadeEdge(wing * .73, 0., wing * .27, height, fade(ink, .78), fade(ink, 0.));
    shadeEdge(0., height - 212., width, 212., fade(ink, 0.), fade(ink, .97), true);

    const char* tabs[exerciseGroups] = {"地表", "航天", "深空", "桥路", "港区", "长途",
                                        "街巷", "近郊", "地貌", "城市", "车流", "远征"};
    bool home = hotspot(left - 12., 37., 138., 42., GLFW_KEY_ESCAPE);
    for (double d : {-1., 1.})
        line(left, 58, left + 6., 58 + 6 * d, 1.5, home ? white : ice);
    text("主菜单", left + 21., 58., 16., home ? ice : white);
    text("Esc", left + 89., 58., 13.5, muted);
    double top = mid - 175.;
    for (int j = 0; j < exerciseGroups; j++) {
        double p = left + 44. * j;
        bool active = u.group() == j;
        bool hover = hotspot(p - 5., top - 27., 44., 52., practiceGroup + j);
        text(tabs[j], p, top - 4., 17.5, active ? white : hover ? ice : muted);
        tile(p, top + 17., 37., active ? 2.3 : 1., active ? ice : hover ? white : rule);
    }
    for (int j = 0; j < exercisesPerGroup; j++) {
        int index = u.group() * exercisesPerGroup + j;
        auto& info = activity(Exercise(index));
        bool current = u.exercise == index;
        double y = top + 66. + j * 53.;
        bool over = hotspot(left - 18., y - 24., 338., 48., practicePick + index);
        if (current) {
            shadeEdge(left - 17., y - 23., 318., 46., fade(ice, .21), fade(ice, 0.));
            marker(left + 5., y, 8.1, ice);
        } else {
            text(std::to_string(j + 1), left + 5., y, 14., muted, .5);
        }
        text(info.name, left + 35., y - .7, current ? 23. : 19.,
             current               ? white
             : over && !u.keyFocus ? ice
                                   : fade(white, .78));
        if (*info.key)
            text(info.key, left + 293., y, 14., current ? ice : muted, 1.);
        if (current && !*info.key)
            for (double d : {-1., 1.})
                line(left + 292., y, left + 286., y + d * 6., 1.5, ice);
    }
    text("A / D    分组       W / S    选择", left, top + 348., 14., muted);

    auto& info = activity(Exercise(u.exercise));
    const double y = height - 63.;
    tile(left, y - 28., 2., 48., ice);
    text(info.site, left + 17., y - 17., 18., white);
    text("独立练习    F6 返回", left + 17., y + 12., 14., muted);
    double edge = width - left;
    bool go = hotspot(edge - 175., y - 28., 177., 51., practiceBegin);
    text(info.controls, edge - 210., y - 3., 16., white, 1.);
    tile(edge - 175., y - 28., 177., 51., go ? white : ice);
    text("进入", edge - 150., y - 3., 19., ink);
    text("Enter", edge - 24., y - 3., 15., ink, 1.);
}
void Hud::drawJourney(const Display& u, double edge) {
    const auto& trip = u.journey;
    const auto& plan = trip.plan;
    const auto& chart = trip.chart;
    bool good = chart.ready() && plan.active();
    // The same road that will be loaded into the car. Only the chart is
    // simplified, and only the selected trip holds on to these samples.
    constexpr double cell = 2.65, w = cell * RouteChart::width, h = cell * RouteChart::height;
    double x = edge - w - 16., y = 72.;
    double bottom = good ? y + h + 164. : y + 119.;
    tile(x - 16., y, w + 32., bottom - y, fade(night, .89));
    tile(x - 16., y, w + 32., 2., ice);
    auto label = trip.target == StreetTour::localRoad ? (good ? plan.destination : "本地短途")
                                                      : placeName(townSites()[trip.target]);
    text(label, x, y + 26., 21. * std::min(1., 167. / std::max(1., measure(label, 21.))), white);
    char value[72];
    if (!good) {
        text(trip.pending ? "正在核对沿途路口"
             : plan.limit ? "距离过远，请分段选点"
                          : "未找到连通公路，试试沿途城镇",
             x, y + 60., 15., trip.pending ? muted : amber);
    } else {
        std::snprintf(value, sizeof(value), "%.1f km", plan.lengths.back() * .001);
        text(value, x + w, y + 26., 16., ice, 1.);
        double top = y + 49.;
        // One R8 tile, allocated on the first successful search. Comparing
        // a few KiB is cheaper than resending thousands of quads on drags.
        sample(1, routeTile);
        if (routeTone != chart.shade) {
            routeTone = chart.shade;
            if (!routeTile)
                routeTile = texture(GL_R8, GL_UNSIGNED_BYTE, GL_RED, chart.width, chart.height,
                                    routeTone.data(), false, false);
            else
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, chart.width, chart.height, GL_RED, GL_UNSIGNED_BYTE,
                                routeTone.data());
        }
        tile(x, top, w, h, white, 0.f, -.25f, 1.f, -.5f);
        // Leave gaps between distant ticks. Do not imply a geographic grid.
        for (int i = 12; i < chart.width; i += 12)
            for (int j = 12; j < chart.height; j += 12) {
                double a = x + i * cell, b = top + j * cell;
                tile(a - 2., b - .45, 4., .9, rule);
                tile(a - .45, b - 2., .9, 4., rule);
            }
        auto pt = [&](F p) { return V{x + p.x * cell, top + p.z * cell, 0.}; };
        auto start = pt(chart.bends.front()), end = pt(chart.bends.back());
        for (int pass = 0; pass < 2; ++pass) {
            V prev = start;
            for (size_t k = 1; k < chart.bends.size(); ++k) {
                V next = pt(chart.bends[k]);
                if (k + 1 != chart.bends.size() && length(next - prev) < .53)
                    continue;
                line(prev.x, prev.y, next.x, next.y, pass ? 2. : 4., pass ? ice : night);
                prev = next;
            }
        }
        circle(start.x, start.y, 5.3, night, 4.);
        circle(start.x, start.y, 5.3, white, 2.);
        diamond(end.x, end.y, 7., night);
        diamond(end.x, end.y, 5.3, amber);
        // Keep both endpoints clear, even for a route that turns back on itself.
        compass(x + w - 121., y + 25., chart.north, 19.);
        double base = top + h + 48., step = w / chart.intervals;
        auto altitude = [&](int j) {
            return base - 4. - 32. * (chart.profile[j] - chart.low) / std::max(16.f, chart.high - chart.low);
        };
        for (int i = 0; i < chart.intervals; ++i) {
            double s = x + i * step, low = altitude(i), high = altitude(i + 1);
            tile(s, low, step, base - low, fade(ice, .142));
            line(s, low, s + step, high, 1.37, ice);
        }
        line(x, base, x + w, base, 1., rule);
        text("沿途地形", x, base + 17., 14., muted);
        std::snprintf(value, sizeof(value), "%.0f – %.0f m", double(chart.low), double(chart.high));
        text(value, x + w, base + 17., 14., white, 1.);
    }
    double row = bottom - 21.;
    line(x, row - 19., x + w, row - 19., 1., rule);
    bool back = hotspot(x - 9., row - 17., 167., 34., GLFW_KEY_BACKSPACE);
    text("Backspace  清除", x, row, 14., back ? white : muted);
    bool change = hotspot(x + w - 124., row - 17., 136., 34., GLFW_KEY_TAB);
    text("Tab  换终点", x + w, row, 14., change ? white : ice, 1.);
}
void Hud::drawTour(const Display& u) {
    const auto& tour = u.tour;
    const auto& city = townSites().at(tour.place);
    auto p = geography(tour.stop.foot);
    auto fit = [&](std::string_view name, double size, double maxW) {
        return size * std::min(1., maxW / std::max(1., measure(name, size)));
    };
    double x = std::clamp(width * .046, 45., 86.), edge = width - x;
    double y = height - 56.;
    shadeEdge(0, 0, width, 104., fade(night, .70), fade(night, 0.), true);
    shadeEdge(0, height - 282., width, 222., fade(night, 0.), fade(night, .93), true);
    shadeEdge(0, height - 60., width, 60., fade(night, .93), night, true);
    auto action = [&](double left, double cy, double w, int key, const char* caption, const char* code) {
        bool over = !u.search && hotspot(left - 10., cy - 20., w, 40., key);
        if (over)
            tile(left - 10., cy - 19., w, 38., fade(ice, .17));
        text(code, left, cy, 14., over ? white : ice);
        text(caption, left + measure(code, 14.) + 14., cy, 16., white);
    };
    action(x, 39., 124., GLFW_KEY_ESCAPE, "主菜单", "Esc");
    if (!u.search) {
        action(edge - 276., 39., 142., GLFW_KEY_SLASH, "出发城市", "/");
        action(edge - 119., 39., 129., GLFW_KEY_TAB, "城际路线", "Tab");
        if (u.journey.selected())
            drawJourney(u, edge);
    }
    char coords[110];
    std::snprintf(coords, sizeof(coords), "%.3f %c    %.3f %c", std::abs(p.lat) * 180. / pi,
                  p.lat < 0 ? 'S' : 'N', std::abs(p.lon) * 180. / pi, p.lon < 0 ? 'W' : 'E');
    auto label = placeName(city);
    text(label, x - 2., y - 90., fit(label, 41., width * .48), white);
    double after = x;
    if (label != city.name) {
        text(city.name, x, y - 50., 16., white);
        after += measure(city.name, 16.) + 24.;
    }
    text(coords, after, y - 50., 14., muted);
    int minutes = int(std::lround(tour.hour() * 60.));
    constexpr const char* tone[] = {"自然光", "清晨", "正午", "傍晚", "夜间"};
    char local[72];
    std::snprintf(local, sizeof(local), "%s    %02d:%02d", tone[tour.light], minutes / 60, minutes % 60);
    action(edge - 151., y - 54., 161., GLFW_KEY_T, local, "T");
    line(x, y - 27., edge, y - 27., 1., rule);
    action(x, y + 5., 109., GLFW_KEY_R, "换城市", "R");
    action(x + 122., y + 5., 143., GLFW_KEY_SPACE, "换街区", "Space");
    if (u.journey.plan.active())
        action(edge - 316., y + 5., 142., GLFW_KEY_J, "自动驾驶", "J");
    else if (city.field >= 0)
        action(edge - 277., y + 5., 99., GLFW_KEY_P, tour.park == V{} ? "公园" : "换公园", "P");
    const char* modes[] = {"步行", "驾车",
                           tour.ride != StreetTour::Fly ? "航拍"
                           : tour.overhead              ? "远眺"
                                                        : "俯瞰"};
    for (int j = 0; j < 3; ++j) {
        const double a = width * .5 + (j - 1) * 116.;
        bool active = j == int(tour.ride);
        bool hot = !u.search && hotspot(a - 53., y - 19., 106., 47., GLFW_KEY_1 + j);
        if (active || hot)
            tile(a - 45., y - 28., 90., active ? 2.6 : 1.8, active ? ice : muted);
        text(std::to_string(j + 1), a - 30., y + 5., 14., active ? ice : muted);
        text(modes[j], a - 8., y + 5., 18., active || hot ? white : muted);
    }
    bool ready = !u.journey.selected() || u.journey.plan.active();
    bool go = ready && !u.search && hotspot(edge - 163., y - 17., 163., 44., GLFW_KEY_ENTER);
    tile(edge - 163., y - 17., 163., 44., go ? white : ready ? ice : rule);
    if (ready) {
        text(u.journey.selected() ? "手动" : "进入", edge - 134., y + 5., 19., night);
        text("Enter", edge - 28., y + 5., 15., night, 1.);
    } else
        text(u.journey.pending ? "选路中" : "请换终点", edge - 81., y + 5., 17., muted, .5);
    if (u.uiTime - u.tourFail < 3.)
        text(u.parkMiss ? "附近没有可进入的新公园" : "未找到可通行的街道", width * .5, y - 70., 16., amber, .5);
    else if (!u.search && after + measure(coords, 14.) < width * .5 - 134.) {
        text(tour.views[tour.camera()].changed ? "Home 复位" : "拖动环视", width * .5 - 99., y - 53., 14.,
             muted);
        action(width * .5 + 18., y - 54., 114., GLFW_KEY_F2, "隐藏", "F2");
    }
    if (!u.search)
        return;
    // Keep the street visible while choosing a name. In search mode only
    // the results and cancel control can receive clicks.
    const auto& choices = u.tourChoices();
    double sx = edge - 421., sy = 21.;
    tile(sx, sy, 421., 99. + choices.size() * 46., fade(night, .957));
    tile(sx, sy, 421., 2., ice);
    auto name =
        u.query.empty() ? (u.journey.choose ? "附近目的地   /   输入城市名" : "城市名或英文拼写") : u.query;
    text(name, sx + 18., sy + 29., fit(name, 19., 315.), u.query.empty() ? muted : white);
    bool close = hotspot(edge - 66., sy + 7., 63., 41., GLFW_KEY_ESCAPE);
    text("Esc", edge - 20., sy + 29., 14., close ? ice : white, 1.);
    for (int j = 0; j < int(choices.size()); ++j) {
        double row = sy + 76. + j * 46.;
        bool over = hotspot(sx + 6., row - 22., 409., 44., townResult + j);
        bool picked = j == u.tourChoice;
        if (picked || over)
            tile(sx + 6., row - 22., 409., 44., fade(ice, over ? .23 : .13));
        if (choices[j] == StreetTour::localRoad) {
            text("本地短途", sx + 18., row, 17., picked || over ? ice : white);
            text("沿路找终点", edge - 18., row, 13., muted, 1.);
            continue;
        }
        auto& town = townSites()[choices[j]];
        auto full = placeName(town);
        if (full != town.name)
            full += "    " + town.name;
        text(full, sx + 18., row, fit(full, 17., 247.), picked || over ? ice : white);
        if (u.journey.choose && u.query.empty())
            std::snprintf(coords, sizeof(coords), "公路约  %.1f km", u.journey.estimate[j] * .001);
        else if (u.journey.choose)
            std::snprintf(coords, sizeof(coords), "直线  %.1f km", flat(tour.stop.centre, town.pos) * .001);
        else
            std::snprintf(coords, sizeof(coords), "%.2f %c   %.2f %c", std::abs(town.location.lat) * 180. / pi,
                          town.location.lat < 0 ? 'S' : 'N', std::abs(town.location.lon) * 180. / pi,
                          town.location.lon < 0 ? 'W' : 'E');
        text(coords, edge - 18., row, 13., muted, 1.);
    }
    text(choices.empty()    ? "未找到，试试英文拼写"
         : u.journey.choose ? "↑ ↓  选择      Enter  规划公路"
                            : "↑ ↓  选择      Enter  预览",
         sx + 18., sy + 74. + choices.size() * 46., 14., muted);
}
void Hud::drawTitle(const Game& g, const Display& u) {
    if (u.roaming) {
        drawTour(u);
        return;
    }
    if (u.practiceOpen) {
        drawPractice(u);
        return;
    }
    double t = u.menuStill ? 0. : u.uiTime;
    double left = std::clamp(width * .078, 78., 150.), start = height * .5 - 250.;
    const Color shadow{.013, .039, .070, 1};
    double w = std::min(width * .59, left + 534.);
    shadeEdge(0, 0, w * .47, height, fade(shadow, .94), fade(shadow, .832));
    shadeEdge(w * .47, 0, w * .53, height, fade(shadow, .832), fade(shadow, 0));
    shadeEdge(0, height - 144, width, 144, fade(shadow, 0), fade(shadow, .74), true);
    wordmark(left - 1, start - 16, .82, t);
    const char* labels[] = {u.hasSave ? "继续航程" : "开始生存",
                            "自由探索",
                            "练习场",
                            "地球漫游",
                            "虫洞演示",
                            "操作与设置",
                            "退出"};
    const char* keys[] = {"Enter", "E", "Tab", "R", "F10", "F1", "Q"};
    const char* hints[] = {"从昼岸港出发，带回虫洞彼端的时间记录。",
                           "驾驶汽车、放飞无人机，或去雪岭滑雪。",
                           "从地表到黑洞，选择你想练习的起点。",
                           "选一座城市，步行、驾车或放飞无人机。",
                           "从地球飞往土星虫洞，可随时接管。",
                           "查看按键、画质与声音。",
                           ""};
    double top = start + 206;
    double row = 44.;
    double base = top + 5 * row + 32;
    int active = u.keyFocus ? std::clamp(u.titleItem, 0, 6) : 0;
    for (int i = 0; i < int(u.startKeys.size()); i++) {
        double x = left + (i == 6 ? 164 : 0), y = i < 5 ? top + i * row : base;
        if (hotspot(x - 19, y - row * .48,
                    i < 5    ? 303.
                    : i == 6 ? 105
                             : 152.,
                    row * .96, u.startKeys[i]) &&
            !u.keyFocus)
            active = i;
    }
    for (int i = 0; i < int(u.startKeys.size()); i++) {
        double x = left + (i == 6 ? 164 : 0), y = i < 5 ? top + i * row : base;
        bool focus = i == active;
        double size = i < 5 ? focus ? 23. : 20. : 16.;
        auto c = focus ? white : i < 5 ? fade(white, .854) : muted;
        double lab = x + (focus ? 28 : 0);
        if (focus) {
            if (i < 5)
                shadeEdge(x - 16, y - row * .45, 298, row * .90, fade(ice, .153), fade(ice, 0));
            marker(x + 4, y, 7.4, ice);
        }
        text(labels[i], lab, y - .5, size, c);
        text(keys[i], x + (i < 5 ? 253. : i == 6 ? 84. : 123.), y, 14, focus ? ice : muted, 1.);
    }
    shadeEdge(left, base - 34, 285, 1, rule, fade(rule, 0.));
    std::string info = active == 0 && u.hasSave ? lastPlace(g) : hints[active];
    if (!info.empty())
        text(info, left, height - 43, 14, muted);
    if (active >= 1 && active <= 4)
        text("独立试玩    F6 返回", left, height - 68, 13, amber);
    // The small mark at the shoreline gives the actual rate between the
    // two clocks. No simulated time is taken from the player's voyage.
    double right = width - 46;
    text("夜海", right, height - 62, 18, white, 1.);
    char readout[72];
    std::snprintf(readout, sizeof(readout), "地球时    %.3f x", 1. / sqrt(1. - 3. / orbitM));
    text(readout, right, height - 36, 13, muted, 1.);
    line(right + 15, height - 68, right + 15, height - 31, 1.34, amber);
}
void Hud::drawStartup(int w, int h, int stage, double now) {
    scale = std::min(h / 720., w / 1160.);
    width = w / scale;
    height = h / scale;
    points.clear();
    double x = width * .5, y = height * .49;
    tile(0., 0., width, height, Color{.009, .019, .037, 1});
    Random rng{78431};
    for (int j = 0; j < 365; j++) {
        double u = rng.next() * width, v = rng.next() * height, q = rng.next();
        if (std::abs(x - u) < 236 && std::abs(y - v) < 174)
            continue;
        double r = 1.14 + q * q * 2.64;
        tile(u - r, v - r, r * 2., r * 2., fade(q > .91 ? amber : ice, .064 + .48 * q), -.9f, 0, .8f, 1.);
    }
    wordmark(x - 144, y - 95, 1.068, now);
    static const char* loading[] = {"地面终端",       "恒星目录",   "山脉与海岸", "地表材质",
                                    "星光与引力透镜", "天空与海面", "轨道导航",   "就绪"};
    double by = height - 68;
    double a = -(now * .64);
    marker(x - 102, by, 6.3, ice);
    text(loading[std::clamp(stage, 0, 7)], x, by, 15, muted, .5);
    for (int k = 0; k < 3; k++)
        dot(x + 92 + 8 * k, by, 1.75, fade(white, .57 + .41 * cos(a * 7. + k * 1.7)));
    shadeEdge(0, height - 3, width, 3, fade(ice, .09), fade(ice, .27));
    shadeEdge(0, height - 3, width * std::clamp((stage + 1.) / 8., 0., 1.), 3, fade(ice, .22), ice);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    flush();
}
} // namespace tide

namespace tide {
bool Display::readOptions(const std::filesystem::path& file) {
    std::ifstream in(file);
    int a = 0, q = 0, m = 0, s = 0, level = 0, mouse = 0;
    std::string header;
    if (!(in >> header >> a >> q >> m >> s >> level >> mouse) || header != "FarTide1")
        return false;
    auto flag = [](int v) { return v == 0 || v == 1; };
    if (!flag(a) || !flag(m) || !flag(s) || q < 0 || q > 2 || level < 0 || level > 10 || mouse < 2 ||
        mouse > 25)
        return false;
    automatic = a != 0;
    quality = q;
    muted = m != 0 || !level;
    menuStill = s != 0;
    soundLevel = level;
    sensitivity = mouse;
    stick.read(in);
    return true;
}
bool Display::saveOptions(const std::filesystem::path& file) {
    auto tmp = file;
    tmp += ".tmp";
    std::ofstream out(tmp, std::ios::trunc);
    out << "FarTide1\n"
        << int(automatic) << ' ' << quality << ' ' << int(muted) << ' ' << int(menuStill) << ' ' << soundLevel
        << ' ' << sensitivity << "\n";
    stick.write(out);
    out.close();
    if (!out)
        return false;
    std::error_code ec;
    std::filesystem::rename(tmp, file, ec);
    return !ec;
}
void Hud::drawPause(const Display& u) {
    // Left hand: commands with immediate feedback. Right hand: one
    // contextual control sheet. No scrolling or tiny-print legend.
    double x = width * .5 - 515., y = height * .5 - 295.;
    tile(0, 0, width, height, fade(night, .69));
    if (u.reset) {
        double l = width * .5 - 281, t = height * .5 - 126;
        tile(l, t, 562, 252, palette::panel);
        marker(l + 37, t + 42, 10, amber);
        text("重新开始", l + 65, t + 43, 24, white);
        text("当前存档会单独备份，之后从昼岸港开始新航程。", l + 31, t + 105, 17, muted);
        button(l + 31, t + 167, 240, 48, "Esc    取消", GLFW_KEY_ESCAPE, true);
        button(l + 291, t + 167, 240, 48, "N    建立新存档", GLFW_KEY_N);
        return;
    }
    tile(x, y, 1030, 590, fade(night, .934));
    shadeEdge(x, y, 313., 590, fade(palette::key, .74), fade(palette::key, .17));
    marker(x + 37, y + 42, 9.8, ice);
    text(u.title ? "设置" : u.trial ? "试玩暂停" : "暂停", x + 64, y + 43, 25, white);
    if (u.trial)
        text("不写入航程", x + 292, y + 45, 13, amber, 1.);
    auto command = [&](int row, int code, const char* label, const char* keyLabel, std::string value = "",
                       bool hot = false) {
        double left = x + 18, top = y + 76 + row * 44., mid = top + 20;
        bool hover = hotspot(left, top, 278, 40, code);
        if (hover || hot)
            shadeEdge(left, top, 278, 40, fade(ice, hover ? .25 : .119), fade(ice, .01));
        if (hover)
            tile(left, top, 2, 40, ice);
        text(keyLabel, left + 14, mid, 13., hot || hover ? ice : muted);
        text(label, left + 76, mid, 16., hot || hover ? ice : white);
        if (!value.empty())
            text(value, left + 260, mid, 14., muted, 1.);
    };
    command(0, GLFW_KEY_ESCAPE, u.title ? "返回主菜单" : "继续", "Esc", "", true);
    command(1, GLFW_KEY_F4, "画质", "F4",
            u.automatic      ? "自动"
            : u.quality == 2 ? "高"
            : u.quality == 1 ? "均衡"
                             : "节能");
    command(2, GLFW_KEY_F11, "显示", "F11", u.screenFull ? "全屏" : "窗口");
    command(3, GLFW_KEY_F8, "音效", "F8", !u.soundAvailable ? "无设备" : u.muted ? "关" : "开");
    auto adjust = [&](int row, const char* label, int low, int high, int value) {
        double yy = y + 96 + row * 44.;
        text(low == GLFW_KEY_J ? "J  K" : "-  +", x + 32, yy, 13, muted);
        text(label, x + 94, yy, 16, white);
        text(std::to_string(value * 10) + "%", x + 233, yy, 14, ice, .5);
        for (int side : {-1, 1}) {
            double cx = x + 233 + side * 42;
            bool over = hotspot(cx - 17, yy - 17, 34, 34, side < 0 ? low : high);
            auto c = over ? white : ice;
            line(cx - 6, yy, cx + 6, yy, 1.55, c);
            if (side > 0)
                line(cx, yy - 6, cx, yy + 6, 1.55, c);
            if (over)
                circle(cx, yy, 14, c);
        }
    };
    adjust(4, "音量", GLFW_KEY_MINUS, GLFW_KEY_EQUAL, u.soundLevel);
    adjust(5, "灵敏度", GLFW_KEY_J, GLFW_KEY_K, u.sensitivity);
    command(6, GLFW_KEY_T, "主菜单镜头", "T", u.menuStill ? "静止" : "动态");
    shadeEdge(x + 33, y + 391, 245, 1, rule, fade(rule, 0.));
    if (!u.title && !u.trial)
        command(8, GLFW_KEY_HOME, "保存并返回主菜单", "Home");
    else if (u.trial)
        command(8, GLFW_KEY_F6, "退出本次试玩", "F6");
    else
        command(8, GLFW_KEY_F6, "轨道试飞", "F6");
    if (!u.trial)
        command(9, GLFW_KEY_N, "新游戏", "N");
    command(10, GLFW_KEY_Q, u.title || u.trial ? "退出游戏" : "保存并退出", "Q");
    double l = x + 351, w = 640, top = y + 37;
    constexpr const char* groups[] = {"探索", "载具", "制造", "发射", "轨道", "深空", "月面", "摇杆"};
    for (int j = 0; j < 8; j++) {
        double px = l + w * j / 8;
        int active = u.guide == j;
        bool over = hotspot(px - 2, top - 18, w / 8 - 3, 45, GLFW_KEY_1 + j);
        auto c = active || over ? ice : muted;
        text(std::to_string(j + 1), px + 5, top + 3, 12, fade(c, .79));
        text(groups[j], px + 25, top + 2, 17, active ? white : c);
        tile(px, top + 28, w / 8 - 4, active ? 2 : 1, active ? ice : rule);
    }
    if (u.guide == 7) {
        drawStick(u.stick, l, y + 76.);
        return;
    }
    struct Lesson {
        const char* key;
        const char* action;
    };
    static constexpr Lesson lessons[][8] = {{{"WASD   Shift   空格", "移动、冲刺、跳跃"},
                                             {"Tab   滚轮", "第一人称与跟随视角，调节距离"},
                                             {"E   K   I", "交互或拆解、收集矿物、打开打印机"},
                                             {"空格   Ctrl", "游泳时上浮或下潜，浪头会推着你移动"},
                                             {"P   Y   G", "进入雪岭、乘缆车上山、穿脱雪板"},
                                             {"W   A/D   S   Shift", "撑杖、压刃转向、制动、收身减阻"},
                                             {"M   G   滚轮", "地球仪与平面图，连续放大到地形"},
                                             {"H   Y   R", "发射测绘卫星、在夜海等浪、紧急回收"}},
                                            {{"C   V   N   J", "接入汽车或无人机，N 选路，J 自动驾驶"},
                                             {"W/S   A/D   空格   Z", "驱动或倒车、转向、制动、切换防滑辅助"},
                                             {"Tab   鼠标   X", "切换视角、环顾、车内回正"},
                                             {"W/S   A/D", "无人机俯仰、横滚"},
                                             {"Q/E   鼠标   F", "控制航向、俯角，切换广角后滚轮调倾角"},
                                             {"Z   X", "切换定高、自稳、角速率模式，X 恢复定高"},
                                             {"空格   Ctrl", "定高时升降，其他模式直接增减油门"},
                                             {"G   K   B", "落地停桨或启动、远程拆解、接入电芯"}},
                                            {{"I   拖入文件", "打印机支持 OBJ、STL、BLEND、STEP"},
                                             {"上 / 下   左 / 右", "选择蓝图和材料"},
                                             {"- / +   [ / ]   0", "微调、减半或加倍、恢复尺寸"},
                                             {"Q   R   F", "旋转或翻转蓝图"},
                                             {"G   T", "指定父件、切换安装面"},
                                             {"WASD   M   Z", "移动装配点、改变步长、回到中心"},
                                             {"Enter   Tab   X", "打印或装配、选已有部件、在场景回收"},
                                             {"U", "靠近地球飞船或点火前更换模块"}},
                                            {{"G   E", "转运发射场    手动或制导起飞"},
                                             {"方向键   O", "发射前设置目标高度和方位，编辑俯仰曲线"},
                                             {"空格   Shift/Ctrl", "点火或分级、增减油门，推力足够后离架"},
                                             {"Z   X   L", "满推、关机、分级锁定，Backspace 逃逸"},
                                             {"W S    A D    Q E", "俯仰、偏航、滚转，Caps Lock 微调"},
                                             {"G   F   M", "高度俯仰、制导、实时轨迹，滚轮缩放"},
                                             {"T   R   B", "开关姿态稳定、姿控喷口、速度基准"},
                                             {"1 - 6    ,  .    T", "选择稳定方向、倍率、按住临时加速"}},
                                            {{"W/S   空格", "调整发动机推力、切断或中止计划"},
                                             {"方向键   Q/E   Z", "转向、滚转、切换姿态保持模式"},
                                             {"Alt + WASD", "用姿控喷口平移"},
                                             {"O   Enter", "编辑机动节点，确认后执行点火"},
                                             {"5   6", "在轨道图规划地月转移、捕获或返回"},
                                             {"逗号 / 句号   T", "时间倍率、按住加速"},
                                             {"F   G   J", "领航、切换目标、手动进入深空"},
                                             {"再入   空格", "在允许的速度下展开减速伞"}},
                                            {{"1 / 2 / 3 / 4", "前进挡位，切低挡仍需减速"},
                                             {"W/S   空格   Q/E", "调整速度、制动、滚转"},
                                             {"M   K   J / F", "星图选土星虫洞，手动出发或领航"},
                                             {"X   [ / ]   滚轮", "独立舷窗、选择天区、变焦"},
                                             {"M   Tab   /", "搜索恒星，选中后按 X 观测"},
                                             {"W/S   A/D", "虫洞推进或反推、横移。空格上移，Ctrl 下移"},
                                             {"F    PgUp/Dn    H", "虫洞稳定辅助、在回声调轨道半径、追踪黑洞"},
                                             {"Z   Ctrl   O", "巡航瞄准、按住修正航迹、接入本地轨道"}},
                                            {{"L    Tab    V", "低月轨与下降模式、驾驶舱、舷外视角"},
                                             {"W / S    Z / X", "加减推力、满推或关机，按住 Shift 微调"},
                                             {"↑ ↓    A D    Q E", "俯仰、侧倾、航向，低头向前加速"},
                                             {"G    空格", "逆速朝向、重力配平，配平会保留下降速度"},
                                             {"F    T", "切换辅助下降或上升、按住加速时间"},
                                             {"接地速度上限", "下降 2.7 m/s，横移 1.8 m/s，倾角约 18°"},
                                             {"K   C   E   R", "取样、月球车、登船、召回或重试"},
                                             {"H   M   B", "发射测绘卫星、查看地形、开关工作灯"}}};
    int group = std::clamp(u.guide, 0, 6);
    for (int j = 0; j < 8; j++) {
        auto& a = lessons[group][j];
        double yy = y + 107 + j * 47.;
        text(a.key, l + 5, yy, 15., ice);
        text(a.action, l + 195, yy, 16., white);
        if (j != 7)
            tile(l + 5, yy + 23, w - 15, 1, fade(rule, .43));
    }
    shadeEdge(l, y + 482, w, 1, rule, fade(rule, .1));
    text("F2    隐藏界面       F3    性能       F5    保存       F9    读档", l + 5, y + 516, 14, muted);
    text(group == 6 && u.lunarPractice ? "月面练习      1    低月轨        2    进近        3    最后 25 m"
         : group == 1                  ? "L    本机训练配送机器人        F7    导出梯度        默认关闭，不上传"
         : group == 2                  ? "BLEND 需要本机 Blender，STEP 需要 FreeCAD。"
                                       : "Tab   或   方向键    切换操作页",
         l + 5, y + 552, 14, muted);
}
} // namespace tide
