#include "Palette.h"
namespace tide {
void QuickWheel::start(const Game& g, const Display& ui, MotorTarget motor) {
    close();
    active = dirty = true;
    focus = motor;
    bool air = g.mode == Mode::Drone, foot = g.mode == Mode::Foot;
    bool autoPilot = (ui.driver.engaged() && !ui.driver.pacing()) || ui.driver.queued || ui.scout.current(g);
    const Option chart{GLFW_KEY_M, "地图", "查看位置和路线"};
    const Option camera{GLFW_KEY_TAB, g.thirdPerson ? "驾驶视角" : "跟随视角", "切换内外视角"};
    const Option aircraft{GLFW_KEY_V, air ? "收机" : "无人机", air ? "回到操作员" : "切换空中视角"};
    const Option ride = motor ? Option{air ? GLFW_KEY_O : GLFW_KEY_F, "接管车辆", motor.unit.skin.name()}
                              : Option{GLFW_KEY_C, foot ? "上车" : "下车", foot ? "连接当前车辆" : "返回步行"};
    const Option steering = autoPilot ? Option{GLFW_KEY_J, "手动驾驶", "退出自动控制"}
                            : ScoutPilot::canTrack(g, motor)
                                ? Option{GLFW_KEY_J, "跟车航拍", motor.unit.skin.name()}
                            : air                       ? Option{GLFW_KEY_J, "自动飞行", "沿当前朝向飞行"}
                            : g.sailing()               ? Option{GLFW_KEY_J, "自动航行", "探测前方水深"}
                            : g.roadSeat() && !g.alpine ? Option{GLFW_KEY_J, "自动驾驶", "跟随导航或车道"}
                                                        : Option{GLFW_KEY_J, "地形巡航", "沿缓坡选择路线"};
    auto& slot = choices;
    // Keep instrument positions fixed across all ground vehicles.
    slot[0] = chart;
    slot[1] = foot
                  ? (g.onRock() ? Option{GLFW_KEY_K, "取样", g.onMars() ? "采集火星土" : "采集月壤"} : aircraft)
                  : steering;
    slot[2] = g.sailing() ? Option{GLFW_KEY_E, "离艇", "切换到步行或游泳"} : ride;
    slot[3] = camera;
    slot[4] = {GLFW_KEY_4, "环扫", "定格并采集一周"};
    slot[5] = {GLFW_KEY_5, "激光雷达", "实时扫描"};
    slot[6] = {GLFW_KEY_6, "相机", "彩色光学镜头"};
    slot[7] = {GLFW_KEY_I, foot ? "制造" : "扫描设备", foot ? "打开随身打印机" : "检查附近设备"};
    if (g.sailing())
        slot[7] = {GLFW_KEY_X, "回正视角", "朝向船首"};
    else if (air) {
        slot[7] = aircraft;
        if (ui.scout.tracking())
            slot[2] = {GLFW_KEY_O, "接管车辆", ui.scout.subject.unit.skin.name()};
        else if (!motor)
            slot[2] = {GLFW_KEY_F, g.quad.fpv ? "侦察镜头" : "固定广角", "切换飞行镜头"};
        slot[3] = {GLFW_KEY_Z, "飞行模式", Quad::label(Quad::Mode((int(g.quad.mode) + 1) % 3))};
    } else if (g.mode == Mode::Car) {
        if (g.roadSeat() && !g.cycling() && !g.airborneCamera() && g.velocity < -.1)
            slot[6] = {GLFW_KEY_7, "倒车影像", "后视与转向引导"};
        slot[7] = g.onRock() ? Option{GLFW_KEY_B, "工作灯", g.moonBeacon ? "关闭车灯" : "开启车灯"}
                             : Option{GLFW_KEY_G, ui.comfort ? "直接响应" : "舒适响应", "切换驾驶响应"};
    } else if (g.alpine) {
        slot[7] = {GLFW_KEY_G, g.ski.on ? "收起雪板" : "穿上雪板", "切换滑行与步行"};
    } else if (g.site() && !g.onRock() && !motor) {
        slot[2] = {GLFW_KEY_E, "互动", "使用附近设备"};
    }
    if (foot && g.onRock())
        slot[7] = {GLFW_KEY_B, "工作灯", g.moonBeacon ? "关闭照明" : "开启照明"};
    if (g.sensing()) {
        auto& k = g.kit;
        slot[0] = {GLFW_KEY_0, "关闭仪器", "恢复正常视野"};
        slot[1] = {GLFW_KEY_8, "采集", "保存到本地"};
        slot[2] = k.bumper ? Option{GLFW_KEY_7, "收起影像", "返回驾驶视野"}
                           : Option{GLFW_KEY_7, "机位", "切换观察位置"};
        slot[3] = foot ? camera : steering;
        slot[5] = {GLFW_KEY_5,
                   k.mode == FieldKit::Sweep   ? "三维点云"
                   : k.mode == FieldKit::Cloud ? "关闭雷达"
                                               : "激光雷达",
                   "切换扫描显示"};
        if (k.path)
            slot[5] = {GLFW_KEY_5, k.trueColour ? "相对高度" : "原色", "切换点云配色"};
        slot[6] = {GLFW_KEY_6,
                   k.mode == FieldKit::Colour     ? "微光相机"
                   : k.mode == FieldKit::LowLight ? "深度相机"
                   : k.mode == FieldKit::Depth    ? "关闭相机"
                                                  : "彩色相机",
                   "切换成像模式"};
        slot[7] = k.mode == FieldKit::Cloud ? Option{GLFW_KEY_9, "定格", "选点测量和导航"}
                  : k.lidar()               ? Option{GLFW_KEY_3, "移动测绘", "沿途拼合局部点云"}
                                            : chart;
    }
}
void QuickWheel::shift(double dx, double dy) {
    if (!active || (!dx && !dy))
        return;
    x += dx;
    y += dy;
    double d = std::hypot(x, y);
    if (d > 97.) {
        x *= 97. / d;
        y *= 97. / d;
    }
    int i =
        d < (index < 0 ? 21. : 14.) ? -1 : int(std::floor((std::atan2(y, x) + pi * .5) * 4. / pi + 8.5)) % 8;
    // Resist small mouse jitter on a divider.
    if (i >= 0 && index >= 0 && std::abs(wrap(std::atan2(y, x) + pi * .5 - index * pi * .25)) < .426)
        i = index;
    dirty = true;
    index = i;
}
void QuickWheel::select(int choice) {
    if (!active)
        return;
    index = (choice + 8) % 8;
    x = sin(index * pi * .25) * 88.;
    y = -cos(index * pi * .25) * 88.;
    dirty = true;
}
namespace {
Hud::Symbol actionSymbol(int key) {
    using S = Hud::Symbol;
    switch (key) {
    case GLFW_KEY_M:
        return S::Compass;
    case GLFW_KEY_7:
    case GLFW_KEY_TAB:
        return S::Bearing;
    case GLFW_KEY_J:
        return S::Route;
    case GLFW_KEY_F:
    case GLFW_KEY_O:
    case GLFW_KEY_C:
        return S::Wheel;
    case GLFW_KEY_4:
        return S::Radio;
    case GLFW_KEY_5:
        return S::Goal;
    case GLFW_KEY_6:
        return S::Eye;
    case GLFW_KEY_K:
    case GLFW_KEY_I:
        return S::Cargo;
    case GLFW_KEY_V:
        return S::Rotor;
    case GLFW_KEY_G:
    case GLFW_KEY_Z:
        return S::Settings;
    case GLFW_KEY_8:
        return S::Down;
    case GLFW_KEY_9:
        return S::Pause;
    default:
        return S::Exit;
    }
}
} // namespace
void Hud::drawWheel(const Game& g, const Display& ui) {
    using namespace palette;
    const auto& a = ui.wheelMenu;
    const double cx = width * .5, cy = height * .5 - 4.;
    // Tapered alpha at the rim. One ordinary HUD batch, no blurred copy
    // or stencil buffer. Angles increase clockwise from twelve o'clock.
    auto strip = [&](double r0, double r1, double start, double end, Color c0, Color c1, int steps) {
        double step = (end - start) / steps;
        double x = sin(start), y = -cos(start), cs = cos(step), sn = sin(step);
        auto point = [&](double r, Color c) { return Point(float(cx + x * r), float(cy + y * r), -1, 0, c); };
        auto b = point(r0, c0), t = point(r1, c1);
        for (int i = 0; i < steps; ++i) {
            double h = cs * x - sn * y;
            y = cs * y + sn * x;
            x = h;
            auto m = point(r0, c0), n = point(r1, c1);
            points.insert(points.end(), {b, t, n, b, n, m});
            b = m;
            t = n;
        }
    };
    tile(0., 0., width, height, fade(night, .25));
    strip(209., 333., 0, 2 * pi, fade(night, .56), fade(night, 0.), 120);
    strip(0., 213., 0, 2 * pi, fade(night, .71), fade(night, .71), 128);
    strip(0., 118., 0, 2 * pi, fade(night, .5), fade(night, .52), 112);
    circle(cx, cy, 116., fade(white, .33), 1., 112);
    auto chip = palette::ice;
    for (int i = 0; i < 8; ++i) {
        double d = pi * .25 * i;
        double left = d - pi * .125 + .01, right = d + pi * .125 - .01;
        bool on = a.index == i;
        auto& cmd = a.choices[i];
        auto tint = on ? night : white;
        strip(122., on ? 218. : 210., left, right, on ? chip : fade(palette::panel, .56),
              on ? chip : fade(palette::panel, .81), 21);
        strip(on ? 221. : 209., on ? 224. : 210., left, right, on ? white : fade(white, .45),
              on ? white : fade(white, .45), 21);
        double x = cx + sin(d) * 165., y = cy - cos(d) * 165.;
        auto symbol = actionSymbol(cmd.key);
        if (cmd.key == GLFW_KEY_G && g.alpine && g.mode == Mode::Foot)
            symbol = Symbol::Ski;
        if (cmd.key == GLFW_KEY_F && g.mode == Mode::Drone)
            symbol = Symbol::Eye;
        auto ink = on ? night : ice;
        double h = y - 12.;
        if (cmd.key == GLFW_KEY_4) {
            // Azimuth scan with a full horizontal return ring.
            for (int i = 0; i < 32; ++i) {
                double a = i * pi / 16., b = (i + 1) * pi / 16.;
                if (i != 24)
                    line(x + 13. * cos(a), h + 6. * sin(a), x + 13. * cos(b), h + 6. * sin(b), 1.6, ink);
            }
            line(x, h - 10., x, h + 7., 1.5, ink);
            line(x, h, x + 11., h - 8., 1.8, ink);
            dot(x + 11., h - 8., 2., ink, 12);
            dot(x, h, 2.5, ink, 12);
        } else if (cmd.key == GLFW_KEY_5) {
            for (int m : {-1, 1})
                for (int n : {-1, 1}) {
                    line(x + 11. * m, h + 10. * n, x + 11. * m, h + 5. * n, 1.76, ink);
                    line(x + 11. * m, h + 10. * n, x + 6. * m, h + 10. * n, 1.76, ink);
                }
            for (int n = -2; n <= 2; ++n)
                for (int k = -1; k <= 1; ++k)
                    dot(x + 3.46 * n, h + 3.7 * k - .61 * n, (k + n) % 3 == 0 ? 1.37 : .86, ink, 8);
        } else if (cmd.key == GLFW_KEY_6) {
            for (int m : {-1, 1}) {
                line(x + 12. * m, h - 7., x + 12. * m, h + 9., 1.72, ink);
                line(x + 12. * m, h - 7., x + 6. * m, h - 7., 1.72, ink);
                line(x + 6. * m, h - 7., x + 4. * m, h - 10., 1.72, ink);
            }
            line(x - 4.5, h - 10., x + 4.5, h - 10., 1.72, ink);
            line(x - 12.5, h + 9., x + 12.5, h + 9., 1.72, ink);
            circle(x, h + .5, 5.3, ink, 1.6, 24);
        } else if (cmd.key == GLFW_KEY_B)
            icon(Symbol::Bolt, x, h, 12., ink);
        else
            icon(symbol, x, h, 12.2, ink);
        text(cmd.caption, x, y + 15., 16.2, tint, .5);
    }
    if (a.index < 0) {
        icon(Symbol::Compass, cx, cy - 42., 15., ice);
        const char* title = g.sensing()             ? "观测仪器"
                            : g.mode == Mode::Drone ? g.quad.spec().name
                            : g.sailing()           ? "双喷艇"
                            : g.roadSeat()          ? g.coachName()
                            : g.mode == Mode::Car   ? (g.onMars()   ? "火星车"
                                                       : g.onRock() ? "月球车"
                                                                    : "勘探车")
                            : g.ski.on              ? "滑雪"
                                                    : "步行";
        text(title, cx, cy, std::min(24., 171. * 22. / std::max(1., measure(title, 22.))), white, .5);
        text("移动鼠标选择", cx, cy + 33., 14., muted, .5);
    } else {
        auto& cmd = a.choices[a.index];
        char shortcut[2] = {char(cmd.key), 0};
        auto token = cmd.key == GLFW_KEY_TAB ? "Tab" : shortcut;
        double w = std::max(26., measure(token, 14.) + 14.);
        tile(cx - w * .5, cy - 60., w, 23., fade(ice, .16));
        text(token, cx, cy - 48.5, 14., ice, .5);
        text(cmd.caption, cx, cy - 4., 25., white, .5);
        text(cmd.explanation, cx, cy + 32.,
             std::min(15., 172. * 15. / std::max(1., measure(cmd.explanation, 15.))), ice, .5);
        double d = std::atan2(a.y, a.x) + pi * .5;
        strip(113., 118., d - .124, d + .124, white, white, 10);
        dot(cx + sin(d) * 108., cy - cos(d) * 108., 3.7, white, 14);
    }
    label("松开确认     回到中心或 Esc 取消", cx, cy + 271., 15.2, white, .5);
}
} // namespace tide
