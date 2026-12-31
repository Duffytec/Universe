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
    if (ui.trial && ui.expanded())
        text("F6    返回原进度", 67., 66., 14., amber);
    text(start ? l.mode() : a.guide ? "自动制导" : "手动", width - 126., 36., 18., accent, 1.);
    tile(width - 108., 28., 1., 18., rule);
    text(fmt("%.0f ×", speed), width - 35., 36., 20., speed > 1 ? amber : white, 1);
    if (ui.expanded())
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
    const auto& l = g.launch;
    const auto& a = l.axes;
    const auto& f = g.flight;
    const double x = width * .5, y = height - 122., h = l.altitude(), metres = std::max(0., h * 1000.);
    const auto [up, pole, flow] = g.airAxes();
    const V axis = l.direction(), east = unit(pole.Cross(up)), north = unit(up.Cross(east));
    const double heading = std::abs(axis.Dot(up)) > .9999999
                               ? l.heading
                               : std::fmod(360. + atan2(axis.Dot(east), axis.Dot(north)) * 180. / pi, 360.);
    const double vr = l.p.v.Dot(up) * 1000., speed = length(l.indicator()) * 1000., payload = f.mass();
    const double full = l.fuel > 1.e-6 ? l.fullTwr(payload) : 0.;
    const double twr = full * l.throttle, rate = l.rateOfFlow();
    const double lift = Ascent::liftTwr / std::max(1.e-6, full);
    const double warp = l.running ? l.activeWarp : Ascent::rate[l.warp];
    const auto air = atmosphere(metres);
    const Color green{.54f, .916f, .685f, 1.f}, dark{.014f, .033f, .052f, .94f};
    const auto accent = l.guided ? ice : amber;
    const double right = width - 30., left = 30.;
    const bool live = g.tracking() || ui.livePlot(g);
    std::string hint;
    auto control = [&](double left, double top, double w, double h, int key, const char* help) {
        bool hover = live && key && hotspot(left, top, w, h, key);
        if (hover && help)
            hint = help;
        return hover;
    };
    auto padButton = [&](double left, double top, double w, double h, const char* name, int code,
                         const char* description, bool active = false) {
        bool hover = control(left, top, w, h, code, description);
        tile(left, top, w, h, hover ? white : active ? palette::selected : glass);
        if (active)
            tile(left, top, 2.5, h, hover ? night : ice);
        text(name, left + w * .5, top + h * .5 - .5, 14., hover ? night : active ? ice : white, .5);
    };
    edgeLights(148., 245.);
    // The top strip uses stationary digit wells. A changing least significant digit must
    // never push the other readings sideways at a power-of-ten boundary.
    auto wing = [&](double s, double top, double bottom, Color c) {
        for (int i : {0, 1, 3, 0, 3, 2})
            points.emplace_back(float(x + s * (181. + (i % 2 ? 26. : 0.) - (i / 2 ? 26. : 0.))),
                                float(i / 2 ? bottom : top), -1, 0, c);
    };
    for (double s : {-1., 1.}) {
        wing(s, 0., 63., dark);
        line(x + s * 207., 0., x + s * 181., 63., 1.3, fade(ice, .57));
    }
    // Centre trapezoid joins the two angled edges without blending twice.
    for (int i : {0, 1, 3, 0, 3, 2})
        points.emplace_back(float(x + (i % 2 ? 1. : -1.) * (i / 2 ? 155. : 181.)), float(i / 2 ? 63. : 0.), -1,
                            0, dark);
    tile(x - 181., 62., 362., 1., grid);
    std::string digits = fmt("%08.0f", metres);
    size_t leading = std::min<size_t>(digits.find_first_not_of('0'), digits.size() - 1);
    for (size_t i = 0; i < 8; i++) {
        const double k = x - 161. + i * 20. + (i > 1 ? 3. : 0.) + (i > 4 ? 3. : 0.);
        tile(k - 9.4, 10., 18.8, 33., i < leading ? fade(palette::key, .43) : palette::key);
        this->digits(std::string_view(digits).substr(i, 1), k, 26., 20.8,
                     i < leading ? fade(muted, .43) : white, .5);
    }
    text("m", x + 6., 31., 16., ice);
    tile(x + 32., 12., 1., 29., grid);
    text(fmt("%+.1f", vr), x + 133., 25., 21., vr < -10. ? amber : white, 1);
    text("m/s", x + 140., 28., 13., ice);
    // A logarithmic pressure strip keeps the stratosphere readable.
    double pressure = std::log1p(air.pressure) / std::log1p(101325.);
    tile(x - 165., 50., 188., 3., rule);
    tile(x - 165., 50., 188. * pressure, 3., ice);
    for (int i = 1; i < 8; i++)
        tile(x - 165. + i * 23.5, 50., 1.7, 3., night);
    text(metres < 120000. ? fmt("M %.2f    %.2f kPa", l.airSpeed / air.sound, air.pressure * .001) : "真空",
         x + 102., 50., 12.5, muted, .5);

    text("T +", left, 30., 16., ice);
    text(duration(l.age), left + 40., 29., 21., white);
    for (int i = 0; i < 4; ++i) {
        double start = left + 151. + i * 44.;
        bool over = control(start, 11., 42., 33., ascentWarp + i,
                            i ? "时间加速    ,  .  调节    /  恢复" : "正常速度    /");
        bool selected = l.warp == i;
        Color accent = selected && i ? amber : ice;
        tile(start, 11., 42., 33., over ? ice : selected ? palette::selected : glass);
        tile(start, 42., 42., 2., selected ? accent : rule);
        text(fmt("%.0f×", Ascent::rate[i]), start + 21., 27., 14.5,
             over       ? night
             : selected ? accent
                        : muted,
             .5);
    }
    if (!l.running) {
        bool switchable = !l.armed;
        int id = g.selectedRange(), prev = (id + spaceports - 2) % spaceports + 1, next = (id % spaceports) + 1;
        auto button = [&](double x, int k, int to, const char* symbol) {
            auto info = fmt("%s    转运至%s    %.0f min", symbol, spaceport(to).name, g.rangeTime(to) / 60.);
            padButton(x, 48., 37., 26., symbol, switchable ? k : 0, info.c_str());
        };
        if (switchable)
            button(left, GLFW_KEY_PAGE_UP, prev, "‹");
        tile(left + 38., 48., 188., 26., glass);
        const auto& site = l.port();
        text(fmt("%s    %s    %.2f°%s", site.code, site.name, std::abs(site.place.lat) * 180. / pi,
                 site.place.lat < 0. ? "S" : "N"),
             left + 132., 60., 14., ice, .5);
        if (switchable)
            button(left + 227., GLFW_KEY_PAGE_DOWN, next, "›");
        if (width > 1280. && switchable)
            text("PgUp  /  PgDn", left + 276., 61., 13., muted);
    } else {
        if (ui.expanded())
            text(l.port().name, left, 59., 14., ice);
        bool limited = warp != Ascent::rate[l.warp];
        if (limited || ui.expanded())
            text(limited ? fmt("当前  %.1f×", warp) : "按住 T 快进    ,  . 调速", left + 82., 59., 13.5,
                 limited ? amber : muted);
    }
    text(l.mode(), right, 30., 20., accent, 1.);
    text(l.running ? (l.level ? "二级" : "一级") : (l.armed ? "点火待命" : "发射台"), right - 114., 30., 18.,
         white, 1.);
    tile(right - 96., 21., 1., 18., rule);
    text(fmt("Δv   %.0f m/s", l.reserve(payload)), right - 225., 30., 16., ice, 1.);
    if (g.toastTime > 0. && !g.message.empty()) {
        double w = std::min(470., measure(g.message, 15.) + 36.);
        tile(x - w * .5, 72., w, 30., glass);
        text(g.message, x, 86., std::min(15., (w - 24.) / std::max(.01, measure(g.message, 1.))), white, .5);
    }

    // The three hardware rows read from ignition at the bottom to the payload
    // at the top. Fuel and RCS come from the same stores as the integrator.
    const double base = height - 117.;
    const bool spent = l.fuel <= 1.e-6;
    const auto orbital = elements(l.p, gravityKm(0));
    const bool safe = orbital.closed && orbital.low >= bodies[3].radiusKm + safeHeight(0);
    double rack = left + 2.;
    for (int i = 0; i <= 2; i++) {
        double b = base - 59. * i;
        bool detached = i < l.level, active = i == l.level, ship = i == 2;
        auto& stage = l.kit.stack(std::min(i, 1));
        double capacity = ship ? f.kit.capacity() : stage.loadedFuel;
        double remaining = detached ? 0. : active ? l.fuel : ship ? f.propellant : capacity;
        Color c = detached ? fade(muted, .51) : active ? amber : ice;
        shadeEdge(rack - 11., b - 26., 266., 54., active ? dark : fade(night, .80),
                  fade(night, detached ? .21 : .62));
        tile(rack - 11., b - 25., active ? 3. : 1.4, 52., active ? c : rule);
        text(fmt("%d", 2 - i), rack + 10., b - 1., 19., c, .5);
        const double k = rack + 45.;
        if (ship) {
            line(k - 12., b + 10., k, b - 13., 1.8, c);
            line(k, b - 13., k + 12., b + 10., 1.8, c);
            line(k + 12., b + 10., k, b + 6., 1.8, c);
            line(k, b + 6., k - 12., b + 10., 1.8, c);
            tile(k - 1., b - 5., 2., 11., c);
        } else {
            for (int n = 0; n < stage.bells; n++) {
                double u = 2. * pi * n / std::max(1, stage.bells - 1);
                double r = n == stage.bells - 1 ? 0. : stage.bells == 2 ? 0. : 11.;
                double dx = stage.bells == 2 ? (n ? 6. : -6.) : r * cos(u);
                double R = stage.bells < 3 ? (stage.bells == 2 ? 4.9 : 9.) : stage.bells > 9 ? 2. : 3.;
                circle(k + dx, b + r * sin(u), R, c, 1.3, stage.bells < 3 ? 24 : 10);
                if (active && l.power() > .0001)
                    dot(k + dx, b + r * sin(u), R * .64, fade(white, l.power()), 10);
            }
            if (detached)
                line(k - 16., b + 15., k + 16., b - 15., 1.6, muted);
        }
        text(ship ? f.kit.body().part.name : stage.name, rack + 75., b - 8., 15., detached ? muted : white);
        text(detached            ? std::string("已分离")
             : remaining < 1000. ? fmt("%.0f kg", remaining)
                                 : fmt("%.2f t", remaining * .001),
             rack + 238., b - 8., 16.,
             detached                      ? muted
             : remaining < capacity * .085 ? amber
                                           : white,
             1.);
        tile(rack + 75., b + 10., 163., 4., rule);
        tile(rack + 75., b + 10., 163. * saturate(remaining / capacity), 4., active && spent ? alarm : c);
        for (int j = 1; j < 8; j++)
            tile(rack + 75. + 163. * j / 8., b + 10., 1.5, 4., night);
    }
    shadeEdge(rack - 11., base - 184., 266., 35., fade(night, .79), fade(night, .59));
    text(fmt("TWR  %.2f", twr), left, base - 168., 16., !l.running && twr < Ascent::liftTwr ? amber : white);
    text(fmt("%.1f t", l.mass(payload) * .001), left + 246., base - 168., 16., white, 1.);
    std::string action = a.locked     ? "分级锁定"
                         : !l.running ? (l.armed                              ? "撤销点火"
                                         : l.guided || twr >= Ascent::liftTwr ? "点火离架"
                                                                              : "接通点火")
                         : l.guided   ? "关机"
                         : l.level    ? "释放轨道器"
                                      : "一级分离";
    bool fire = control(rack - 11., base + 38., 186., 50., GLFW_KEY_SPACE, "空格    点火或执行下一次分级");
    bool locked = control(rack + 175., base + 38., 80., 50., GLFW_KEY_L, "L    切换分级锁");
    tile(rack - 11., base + 38., 266., 50., fade(night, .89));
    if (fire)
        tile(rack - 10., base + 38., 184., 50., fade(a.locked ? alarm : green, .216));
    if (locked)
        tile(rack + 175., base + 38., 80., 50., fade(ice, .216));
    tile(rack + 175., base + 44., 1., 38., rule);
    tile(rack - 11., base + 38., 3., 50., a.locked ? alarm : green);
    text("空格", rack + 9., base + 62., 15., a.locked ? alarm : green);
    text(action, rack + 72., base + 62., 17., white);
    text(a.locked ? "解锁" : "L   锁定", rack + 239., base + 63., 13., muted, 1.);

    if (l.running) {
        shadeEdge(width - 373., 75., 373., 102., fade(night, 0.), fade(night, .67));
        insertionRing(l, orbital, width - 93., 123.);
        control(width - 152., 70., 121., 105., GLFW_KEY_M, "M    切换实时轨迹");
        shadeEdge(0., 83., 332., 85., fade(night, .70), fade(night, 0.));
        text(fmt("Q   %.1f kPa", l.q * .001), left, 107., 17., l.q > 45000. ? amber : white);
        text(fmt("MAX    %.1f", l.maxQ * .001), left + 246., 108., 14., muted, 1.);
        tile(left, 125., 246., 3., rule);
        tile(left, 125., 246. * saturate(l.q / 50000.), 3., l.q > 45000. ? amber : ice);
        tile(left + 246. * saturate(l.maxQ / 50000.), 121., 1.4, 11., amber);
        text(fmt(l.inertial() ? "对地    %.1f m/s" : "惯性    %.1f m/s",
                 l.inertial() ? l.airSpeed : length(l.p.v) * 1000.),
             left, 152., 15., white);
        text(rate > 0. ? fmt("%.0f kg/s", rate) : "关机", left + 246., 152., 15., muted, 1.);
    } else {
        shadeEdge(0., 102., 344., 157., fade(night, .84), fade(night, 0.));
        bool goal = control(left - 9., 110., 265., 61., ascentGoal, "拖动目标高度    上 / 下 调节 20 km");
        double requested = ui.pad.drag == ascentGoal ? ui.goalPosition() : l.target;
        text("目标轨道", left, 129., 15., goal ? white : ice);
        text(fmt("%.0f km", requested), left + 246., 128., 22.,
             goal || ui.pad.drag == ascentGoal ? amber : white, 1.);
        tile(left, 153., 244., 1., grid);
        for (int i = 0; i <= 16; i++) {
            double d = 180. + 20. * i, px = left + i * 15.2;
            bool selected = std::abs(d - requested) < 1.;
            tile(px, 149., selected ? 4. : 1.65,
                 selected ? 14.
                 : i % 4  ? 5.
                          : 10.,
                 selected        ? amber
                 : d < requested ? ice
                                 : muted);
        }
        text("发射方位", left, 190., 15., white);
        text(fmt("%03.0f°", l.heading), left + 178., 190., 19., white, .5);
        for (int s : {-1, 1}) {
            double b = left + 178. + s * 51.;
            bool hover = control(b - 18., 172., 36., 36., s == 1 ? GLFW_KEY_RIGHT : GLFW_KEY_LEFT,
                                 s == 1 ? "向右转 15°" : "向左转 15°");
            tile(b - 17., 174., 34., 32., hover ? ice : glass);
            for (double u : {-1., 1.})
                line(b - 3. * s, 190. + u * 6., b + 3. * s, 190., 1.7, hover ? night : ice);
        }
        text("上下调高度    左右调方位", left, 223., 14., muted);
        const bool can = l.guided ? l.reachable : l.forecast.closed;
        shadeEdge(width - 381., 75., 381., 110., fade(night, 0.), fade(night, .69));
        text(fmt("载荷   %.1f kg", f.cargo), right, 98., 15., white, 1.);
        text(l.guided ? (can ? "预计入轨    " + duration(l.estimate) : std::string("可降低高度或向东发射"))
                      : (can ? fmt("全推预演   %.0f × %.0f km", l.forecast.low, l.forecast.high)
                             : std::string("全推预演未入轨")),
             right, 128., 15., can ? ice : amber, 1.);
        padButton(right - 214., 144., 92., 32., "U  装配", GLFW_KEY_U, "U    飞船与助推器装配");
        padButton(right - 114., 144., 114., 32., "O  俯仰曲线", GLFW_KEY_O, "O    编辑俯仰曲线");
    }

    // Flight director, speed reference and the two independent circular scales.
    const double r = 79.;
    V target = l.referenceDirection();
    if (length(target) < .1 || l.guided) {
        double angle = l.turn.at(h) * pi / 180.;
        target = up * sin(angle) + l.along() * cos(angle);
    }
    dot(x, y, r + 21., dark, 112);
    drawAttitude(x, y, g.vessel(), up, l.indicator(), pole, target, !l.guided, r);
    for (double side : {-1., 1.}) {
        bool eng = side < 0.;
        double level = eng ? l.throttle : l.acceleration * .125;
        Color c = eng ? ice : l.acceleration > 5. ? amber : green;
        int count = eng ? 40 : 32;
        auto coord = [&](double k, double R) {
            double theta = (k / count - .5) * 2.04;
            return V(x + side * R * cos(theta), y - R * sin(theta), 0.);
        };
        auto segment = [&](V p, V q, double w, Color color) { line(p.x, p.y, q.x, q.y, w, color); };
        for (int i = 0; i < count; i++) {
            segment(coord(i, 105.), coord(i + 1., 105.), 12., dark);
            segment(coord(i, 105.), coord(i + .96, 105.), 5., i + .5 <= level * count ? c : grid);
            if (i % 4 == 0 || i == count - 1) {
                double k = i == count - 1 ? count : i;
                segment(coord(k, 112.), coord(k, k == 0 || k == count || k == count * .5 ? 122. : 118.), 1.5,
                        muted);
            }
        }
        segment(coord(saturate(level) * count, 98.), coord(saturate(level) * count, 117.), 2.6, white);
        if (eng && live) {
            if (!l.running && lift <= 1.) {
                auto point = coord(lift * count, 122.);
                segment(point, coord(lift * count, 130.), 2.6, amber);
                dot(point.x, point.y, 2.75, amber, 12);
            }
            bool focus = ui.pad.drag == ascentLever;
            for (int hit = 0; hit <= 40; hit += 4) {
                auto p = coord(hit, 105.);
                focus |= control(p.x - 14., p.y - 14., 28., 28., ascentLever, "拖动油门    滚轮微调");
            }
            auto needle = coord(saturate(level) * count, 105.);
            dot(needle.x, needle.y, focus ? 7.2 : 5.8, focus ? ice : white, 24);
            dot(needle.x, needle.y, 2.86, dark, 16);
            if (focus)
                hint = "拖动油门    滚轮微调";
            padButton(x - 209., y + 31., 43., 24., "Z 满", GLFW_KEY_Z, "Z    满推");
            padButton(x - 160., y + 31., 43., 24., "X 关", GLFW_KEY_X, "X    关机并解除点火待命");
        }
        double sx = x + side * 158.;
        text(eng ? "油门" : "过载", sx, y - 18., 14., muted, .5);
        text(eng ? fmt("%.0f %%", l.throttle * 100.) : fmt("%.2f g", l.acceleration), sx, y + 8., 18., c, .5);
    }
    bool speedOver = control(x - 105., y - 135., 210., 33., GLFW_KEY_B, "B    切换速度基准");
    tile(x - 105., y - 135., 210., 33., speedOver ? palette::selected : dark);
    tile(x - 105., y - 103., 210., 1.3, grid);
    text(l.inertial() ? "轨道" : "地表", x - 90., y - 119., 14., ice);
    text(fmt("%.1f", speed), x + 50., y - 120., 22., white, 1.);
    text("m/s", x + 59., y - 117., 14., muted);
    tile(x - 108., y + 92., 216., 28., dark);
    text(fmt("HDG   %03.0f°", std::fmod(round(heading), 360.)), x - 9., y + 106., 15., white, 1.);
    text(fmt("P   %+.1f°", l.pitch), x + 13., y + 106., 15., ice);
    auto lamp = [&](double cx, double k, const std::string& name, bool on, Color c, int code, const char* tip) {
        bool hover = control(cx - 46., k - 15., 92., 30., code, tip);
        tile(cx - 46., k - 14., 92., 28., hover ? ice : on ? palette::key : glass);
        tile(cx - 46., k + 13., 92., 1.6, on ? c : rule);
        text(name, cx, k, 14., hover ? dark : on ? c : muted, .5);
    };
    lamp(x - 165., y - 86.,
         l.guided    ? "制导"
         : l.program ? "高度俯仰"
         : a.classic ? "旧键位"
                     : std::string("SAS   ") + a.name(),
         l.guided || l.program || a.hold, ice, a.classic ? 0 : ascentSAS, "T    姿态稳定开关");
    lamp(x + 165., y - 86., a.jet > .01 ? "RCS   喷射" : "RCS", a.gas, green, a.classic ? 0 : GLFW_KEY_R,
         "R    姿态控制喷口");
    lamp(x - 165., y + 77., "微调", a.fine, amber, GLFW_KEY_CAPS_LOCK, "Caps    精细姿态和油门");
    lamp(x + 165., y + 77.,
         a.reference == 0   ? "B   自动"
         : a.reference == 1 ? "B   地表"
                            : "B   轨道",
         a.reference, ice, GLFW_KEY_B, "B    切换速度基准");
    if (!a.classic) {
        // Six pilot references, always drawn in the same order as the 1–6 keys.
        const char* labels[] = {"1    稳定当前姿态", "2    顺着速度方向", "3    逆着速度方向",
                                "4    径向向外",     "5    局部水平",     "6    轨道法向"};
        for (int j = 0; j < 6; ++j) {
            double cx = x - 250., cy = y - 100. + j * 36.;
            bool over = control(cx - 18., cy - 17., 36., 34., GLFW_KEY_1 + j, labels[j]);
            bool selected = a.hold == j + 1 && !l.guided && !l.program;
            Color c = over ? night : selected ? ice : muted;
            dot(cx, cy, 16., over ? ice : selected ? palette::selected : glass, 32);
            circle(cx, cy, 15.7, selected ? ice : grid, selected ? 1.66 : 1., 32);
            auto stroke = [&](double x1, double y1, double x2, double y2) {
                line(cx + x1, cy + y1, cx + x2, cy + y2, 1.56, c);
            };
            if (j == 0) {
                circle(cx, cy, 6.4, c, 1.46, 25);
                for (double s : {-1., 1.})
                    stroke(2. * s, 0., 11. * s, 0.);
                stroke(0., -10., 0., -3.);
            } else if (j == 1 || j == 2) {
                circle(cx, cy, 5.6, c, 1.51, 24);
                stroke(0., -10., 0., -6.);
                for (double s : {-1., 1.}) {
                    stroke(5. * s, 2.7, 9. * s, 5.6);
                    if (j == 2)
                        stroke(3.34 * s, -3.34, -3.34 * s, 3.34);
                }
            } else if (j == 3) {
                circle(cx, cy, 3.91, c, 1.5, 18);
                for (double s : {-1., 1.})
                    for (double t : {-1., 1.})
                        stroke(4.3 * s, 4.3 * t, 7.47 * s, 7.47 * t);
            } else if (j == 4) {
                for (double s : {-1., 1.}) {
                    stroke(3. * s, 0., 10. * s, 0.);
                    stroke(6. * s, -4., 6. * s, 4.);
                }
                dot(cx, cy, 1.7, c, 10);
            } else {
                for (double s : {-1., 1.})
                    stroke(0., -8., 8. * s, 6.5);
                stroke(-8., 6.5, 8., 6.5);
                dot(cx, cy + 1., 1.5, c, 10);
            }
        }
    }

    // A contextual checklist yields to the circularisation countdown on stage two.
    double by = height - 218., k = width - 310.;
    shadeEdge(k - 37., by - 29., width - k + 37., 218., fade(night, .05), fade(night, .75));
    double seconds = l.cutoffSeconds(payload);
    bool idle = l.throttle < 1.e-5;
    std::string lead, readout;
    if (!l.running) {
        lead = l.armed ? "加油门离架" : "离架推重比";
        readout = fmt("%.2f  /  %.2f", twr, Ascent::liftTwr);
    } else if (l.level) {
        lead = safe ? "已入轨" : "圆轨切向差";
        readout = fmt("%+.0f m/s", l.cutoff());
    } else {
        lead = "一级燃料余时";
        readout = spent ? "等待分级" : rate > 0. ? fmt("%.1f s", l.fuel / rate) : "待机";
    }
    text(lead, k, by, 15., white);
    text(readout, right, by, 19., safe ? green : amber, 1.);
    if (l.running && !l.guided && l.level && !idle && l.cutoff() < 250.)
        text(seconds >= 0. ? fmt("X   关机    %.1f s", seconds) : "X   关机", right, by + 33., 19., amber, 1.);
    else if (l.running && l.program) {
        int n = l.turn.next(h);
        auto knot = l.turn.points[std::min(n, TurnProgram::count - 1)];
        text(n < TurnProgram::count ? "俯仰点" : "末段保持", k, by + 32., 14., ice);
        text(fmt("%.1f km   %+.1f°", knot.km, knot.pitch), right, by + 32., 16., white, 1.);
    } else if (!l.running && live) {
        text("离架油门", k, by + 33., 14., muted);
        text(lift <= 1. ? fmt("%.1f %%", std::ceil(lift * 1000.) * .1) : std::string("推力不足"), right,
             by + 33., 16., amber, 1.);
    } else if (live) {
        text("本级 Δv", k, by + 33., 14., muted);
        text(fmt("%.0f m/s", l.stageReserve(payload, air.pressure)), right, by + 33., 16., ice, 1.);
    } else if (!l.running)
        text(a.classic ? "H    切换飞行键位" : "H    切换旧键位", right, by + 33., 14., muted, 1.);
    else
        text(l.guided    ? "F    手动接管"
             : a.classic ? "Shift    微调"
                         : fmt("角速率  %+.1f    %+.1f    %+.1f °/s", a.omega.x * 180. / pi,
                               -a.omega.y * 180. / pi, -a.omega.z * 180. / pi),
             right, by + 33., 14., ice, 1.);
    tile(k, by + 55., right - k, 1., rule);
    if (live) {
        // Axis deflections are measured body rates (not the last key pressed).
        const char* labels[] = {"俯仰", "偏航", "滚转"};
        double axes[] = {a.omega.x, -a.omega.y, -a.omega.z};
        for (int j = 0; j < 3; ++j) {
            double x0 = k + j * 96.;
            text(labels[j], x0, by + 76., 13., muted);
            double u = axes[j] * 180. / pi;
            text(fmt(std::abs(u) >= 99.95 ? "%+.0f°/s" : "%+.1f°/s", std::abs(u) < .05 ? 0. : u), x0 + 85.,
                 by + 76., 12.6, white, 1.);
            tile(x0, by + 89., 85., 2., grid);
            tile(x0 + 42., by + 86., 1., 8., white);
            if (std::abs(u) > .034) {
                double d = std::clamp(u / 9., -1., 1.) * 42.;
                tile(x0 + 42. + std::min(0., d), by + 88., std::abs(d), 3.4, ice);
            }
        }
        padButton(k, by + 104., 87., 31., "G   俯仰表", GLFW_KEY_G, "按高度转弯    手动输入可接管", l.program);
        padButton(k + 94., by + 104., 86., 31., l.guided ? "F   接管" : "F   制导", GLFW_KEY_F,
                  "F    切换自动制导", l.guided);
        padButton(k + 187., by + 104., 93., 31., ui.plot.open ? "M   返回" : "M   轨迹", GLFW_KEY_M,
                  "M    实时轨迹", ui.plot.open);
        padButton(k, by + 141., 87., 30., "Tab  座舱", GLFW_KEY_TAB, "Tab    操作台");
        padButton(k + 94., by + 141., 86., 30., "V   视角", GLFW_KEY_V, "V    舱内外视角");
        padButton(k + 187., by + 141., 93., 30., "F1   按键", GLFW_KEY_F1, "查看完整操作");
        if (hint.empty() && !ui.expanded() && l.running)
            return;
        if (hint.empty())
            hint = a.classic    ? "W / S 油门     方向键 姿态     H 切换"
                   : !l.running ? "Shift / Ctrl 油门    空格 点火    右拖视角"
                                : "W S 俯仰    A D 偏航    Q E 滚转";
        tile(k - 5., by + 178., right - k + 10., 26., fade(night, .71));
        double labelSize = std::min(13.9, 277. / std::max(.01, measure(hint, 1.)));
        text(hint, (k + right) * .5, by + 191., labelSize, ice, .5);
        return;
    }
    auto row = [&](int i, const char* cmd, const char* hint) {
        text(cmd, k, by + 81. + i * 27., 14., white);
        text(hint, right, by + 81. + i * 27., 14., muted, 1.);
    };
    row(0, a.classic ? "W / S     Z / X" : "Shift / Ctrl     Z / X", "油门   满推 / 关机");
    row(1, a.classic ? "方向键" : "W S    A D    Q E", a.classic ? "俯仰   航向" : "俯仰   偏航   滚转");
    if (a.classic)
        row(2, "Shift     B", "微调   速度基准");
    else
        row(2, "T     1 - 6     R", "稳定   定向   喷口");
    row(3, "G     F     Tab", "俯仰表   制导   座舱");
    row(4, a.classic ? "M    V    R" : "M    V    Backspace",
        ui.plot.open ? "返回   视角   逃逸"
        : l.running  ? "轨迹   视角   逃逸"
                     : "轨迹   视角   返回");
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
    if (ui.expanded())
        text("Tab   座舱      V   视角      R   逃逸", x, b + 48., 14., muted, .5);
}
} // namespace tide

namespace tide {
void Hud::lunarDeck(const Game& g, const View& v, const Display& ui) {
    const auto& l = g.luna;
    const auto& r = l.radar;
    double x = width * .5, b = height - 90., rightEdge = width - 36.;
    const bool local = g.lowFlight();
    double delta = g.flight.budget(g.boost);
    bool guide = l.program == Lander::Guide;
    if (!g.onThrusters()) {
        const auto pos = g.active().pos;
        const double far = flat(pos, {});
        const bool rover = g.mode == Mode::Car;
        if (rover)
            groundVehicle(g, v, ui);
        else {
            haze(95., height - 62., 213., 108.);
            label("生命维持", 36., height - 80., 14.4, white);
            battery(126., height - 51., g.charge * .01, false);
            if (far < 6.8)
                controls(g.onMars() ? "E   登船      C   火星车      K   取样"
                                    : "E   登船      C   月球车      K   取样",
                         height * .5 + 92.);
            else if (ui.expanded())
                controls("K   取样     R   返回着陆器", height - 73.);
            if (ui.expanded() || delta < 1800.)
                ribbon(Symbol::Launch, fmt("返航余量   %.0f m/s", delta), fmt("载荷   %.1f kg", g.flight.cargo),
                       rightEdge, height - 64., delta < 1800. ? amber : ice, true);
        }
        if (far > 7.5) {
            double offset = wrap(azimuth(-pos) - azimuth(v.z));
            double hx = x + std::clamp(offset * 270., -211., 211.);
            diamond(hx, 34., 5., amber);
            label(fmt("着陆器  %.0f m", far), hx, 57., 14., amber, .5);
        }
        notification(g, far > 7.5 ? 95. : 45.);
        legend(g, ui, height - 37.);
        return;
    }
    edgeLights(101., 212.);
    drawCompass(g, v, false);
    ribbon(Symbol::Down, r.speed.y > 0. ? "上升" : "下降",
           fmt("%.2f m/s²     %.2f t", r.gravity, g.flight.mass() * .001), 35., 50., ice, false);
    if (!l.crash)
        notification(g, 91.);
    if (ui.lunarPractice && ui.expanded())
        label("1  低月轨     2  进近     3  接地", 35., 95., 14., ice);

    const char* steps[] = {"轨道接入", l.mars ? "降低近火点" : "降低近月点", "无动力滑行", "制动",
                           "上升",     l.mars ? "滑向远火点" : "滑向远月点", "修圆"};
    const char* label = guide ? (local && l.leg < Lander::Rise ? "辅助着陆" : steps[int(l.leg)])
                        : l.program == Lander::Retrograde ? (local ? "水平制动" : "逆速锁定")
                                                          : "手动";
    text(label, rightEdge - 92., 37., 18., guide ? ice : amber, 1.);
    tile(rightEdge - 75., 28., 1., 18., rule);
    text(fmt("%.0f ×", l.rate), rightEdge, 37., 19., l.rate > 1. ? amber : white, 1.);
    if (ui.expanded())
        text("T   快进      ,  .   倍速", rightEdge, 66., 14., muted, 1.);
    if (g.onMars() && !l.seated && !l.crash &&
        (ui.expanded() || r.height < 135000. || l.skirt > 0. || l.inflate)) {
        const double y = ui.expanded() ? 99. : 70.;
        std::string shield = l.skirt > .997   ? "已展开"
                             : l.skirt < .003 ? "收起"
                                              : fmt("%.0f %%", l.skirt * 100.);
        text(std::string("B    减速罩    ") + shield, rightEdge, y, 16., l.inflate ? ice : white, 1.);
        if (r.q > .5 || ui.expanded())
            text(fmt("动压   %.2f kPa     气动减速   %.2f g", r.q * .001, l.decel / 9.80665), rightEdge,
                 y + 26., 14., l.decel > 49. ? amber : muted, 1.);
    }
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
        auto e = elements(l.p, l.muKm());
        double datum = l.datum() * .001;
        text(fmt(l.mars ? "近火点   %.1f km" : "近月点   %.1f km", e.low - datum), 36., b - 104., 15.,
             e.low < datum + (l.mars ? 126. : 11.) ? amber : ice);
        text(e.closed ? fmt(l.mars ? "远火点   %.1f km" : "远月点   %.1f km", e.high - datum) : "逃逸轨道",
             204., b - 104., 15., white);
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
    if (ui.expanded()) {
        text("W S   油门     空格   配平     X   关机", rightEdge, b + 10., 15., white, 1.);
        text("上下   俯仰    A D   侧倾    Q E   航向", rightEdge, b + 39., 14., muted, 1.);
    }
    if (!l.crash)
        text(guide                   ? "F   接管"
             : l.leg >= Lander::Rise ? (local ? "F   辅助爬升" : "F   辅助入轨")
                                     : "F   辅助下降",
             x, b + 14., 17., guide ? amber : white, .5);
    if ((ui.expanded() || l.seated || (!local && l.safe())) && !l.crash)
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
