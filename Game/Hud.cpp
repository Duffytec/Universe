#include "Hud.h"
#include <fstream>
#include <cstdio>
#include <stdexcept>

namespace tide {
namespace {
using Color = Hud::Color;
constexpr Color white{.956f, .98f, 1, 1}, faint{.675f, .775f, .817f, 1}, gold{1, .694f, .282f, 1},
    aqua{.339f, .931f, .935f, 1}, red{1, .33f, .2f, 1}, ink{.016f, .046f, .068f, .85f},
    solid{.008f, .034f, .051f, .966f}, lineColor{.65f, .85f, .93f, .31f}, dark{.014f, .052f, .083f, .74f};
Color fade(Color c, float a) {
    c.a *= a;
    return c;
}
template <class... Args> std::string fmt(const char* f, Args... args) {
    char s[256];
    std::snprintf(s, sizeof(s), f, args...);
    return s;
}
std::string elapsed(double seconds) {
    int64_t s = int64_t(seconds);
    return fmt("%02lld:%02d:%02d", static_cast<long long>(s / 3600), int(s / 60 % 60), int(s % 60));
}
uint32_t codepoint(std::string_view& s) {
    uint32_t c = uint8_t(s.front());
    s.remove_prefix(1);
    if (c < 128)
        return c;
    int n = c < 224 ? 1 : c < 240 ? 2 : 3;
    c &= 127 >> (n + 1);
    while (n-- && !s.empty()) {
        c = c * 64 + (uint8_t(s.front()) & 63);
        s.remove_prefix(1);
    }
    return c;
}
} // namespace
void Hud::init(const fs::path& assets) {
    std::ifstream f(assets / "data" / "glyphs.bin", std::ios::binary);
    auto read = [&](auto& a) { f.read(reinterpret_cast<char*>(&a), sizeof(a)); };
    uint32_t w, h, n;
    read(w);
    read(h);
    read(n);
    if (!f || w != 1000 || h > 4096 || h == 0 || n > 2500)
        throw std::runtime_error("Invalid font atlas");
    du = 40.f / w;
    dv = 40.f / h;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t c;
        float advance;
        read(c);
        read(advance);
        glyph[c] = {float(i % 25) * du, float(i / 25) * dv, advance};
    }
    std::vector<char> pixels(w * h);
    f.read(pixels.data(), w * h);
    if (!f)
        throw std::runtime_error("Short font atlas");
    atlas = texture(GL_R8, GL_UNSIGNED_BYTE, GL_RED, w, h, pixels.data(), false, true);
    program.init(assets / "shaders", "hud.vert", "hud.frag");
    program.use();
    program.set("atlas", 0);
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    for (int i = 0; i < 3; i++) {
        glVertexAttribPointer(i, i == 2 ? 4 : 2, GL_FLOAT, GL_FALSE, sizeof(Point),
                              reinterpret_cast<void*>(i * 2 * sizeof(float)));
        glEnableVertexAttribArray(i);
    }
    points.reserve(28000);
}
Hud::~Hud() {
    glDeleteTextures(1, &atlas);
    glDeleteBuffers(1, &buffer);
    glDeleteVertexArrays(1, &vao);
}
void Hud::tile(double x, double y, double w, double h, Color c, float u, float v, float su, float sv) {
    Point a{float(x), float(y), u, v, c}, b{float(x + w), float(y), u + su, v, c},
        d{float(x), float(y + h), u, v + sv, c}, e{float(x + w), float(y + h), u + su, v + sv, c};
    points.insert(points.end(), {a, b, e, e, d, a});
}
void Hud::line(double x, double y, double x2, double y2, double size, Color c) {
    double l = hypot(x - x2, y - y2);
    if (l < .001)
        return;
    double u = (y - y2) * size / (2 * l), v = (x2 - x) * size / (2 * l);
    Point a{float(x + u), float(y + v), -1, 0, c}, b{float(x - u), float(y - v), -1, 0, c};
    Point d{float(x2 + u), float(y2 + v), -1, 0, c}, e{float(x2 - u), float(y2 - v), -1, 0, c};
    points.insert(points.end(), {a, b, e, e, d, a});
}
void Hud::circle(double x, double y, double r, Color c, double stroke, int sides) {
    for (int i = 0; i < sides; i++) {
        double a = 2 * pi * i / sides, b = 2 * pi * (i + 1) / sides;
        line(x + r * cos(a), y + r * sin(a), x + r * cos(b), y + r * sin(b), stroke, c);
    }
}
void Hud::diamond(double x, double y, double r, Color c) {
    for (int j : {-1, 1})
        for (int k : {-1, 1})
            line(x + r * j, y, x, y + r * k, 2, c);
    tile(x - 1.7, y - 1.7, 3.4, 3.4, c);
}
double Hud::measure(std::string_view s, double size) {
    double w = 0;
    while (!s.empty()) {
        auto it = glyph.find(codepoint(s));
        w += it == glyph.end() ? 22 : it->second.advance;
    }
    return w * size / 32;
}
void Hud::text(std::string_view s, double x, double y, double size, Color c, double align) {
    if (align)
        x -= measure(s, size) * align;
    const double unit = size / 32.;
    y -= size * .5;
    while (!s.empty()) {
        auto it = glyph.find(codepoint(s));
        auto a = it == glyph.end() ? glyph.at('?') : it->second;
        tile(x - 3 * unit, y - 3 * unit, 40 * unit, 40 * unit, c, a.u, a.v, du, dv);
        x += a.advance * unit;
    }
}
void Hud::panel(double x, double y, double w, double h) {
    tile(x, y, w, h, ink);
    tile(x, y, w, 1, lineColor);
}
void Hud::key(const char* s, double x, double y) {
    double w = std::max(22., measure(s, 13) + 12);
    tile(x, y - 11, w, 22, white);
    text(s, x + w * .5, y - .6, 13, solid, .5);
}
void Hud::drawPlay(const Game& g, const View& v, const Display& ui, const Stats& stats) {
    double x = width * .5, y = height * .5;
    bool space = g.orbit();
    bool onFoot = g.mode == Mode::Foot, drone = g.mode == Mode::Drone, car = g.mode == Mode::Car;
    auto goal = g.goal();
    auto near = g.interact();
    auto left = [&](double yy, double ww) { tile(24, yy, ww, 34, dark); };
    left(22, 219);
    tile(24, 22, 3, 34, g.system ? gold : aqua);
    text(space ? (g.system == 2 ? "比邻星 / 轨道"
                  : g.system    ? "回声 / 轨道"
                                : "太阳系 / 轨道")
               : (g.system == 2 ? "比邻星 b  /  赤原"
                  : g.system    ? "回声  /  夜海"
                                : "太阳系  /  昼岸"),
         39, 38, 16, white);
    text(g.system == 2 ? "PROX  b" : g.system ? "ECHO  09" : "SOL  03", 229, 38, 12, g.system ? gold : aqua, 1);
    if (ui.trial) {
        left(60, 171);
        text("试飞    /    F6 返回原进度", 39, 77, 14, gold);
    }
    panel(width - 250, 22, 226, 76);
    text("地球时", width - 234, 42, 14, faint);
    text(elapsed(g.earth), width - 38, 41, 19, white, 1);
    text("自身时", width - 234, 73, 14, faint);
    text(elapsed(g.proper), width - 38, 72, 19, aqua, 1);
    if (g.system || g.trips) {
        tile(width - 250, 98, 226, 29, ink);
        text(fmt("%.3f ×    + %.1f s", g.ratio(), g.earth - g.proper), width - 38, 112, 14, gold, 1);
    }
    if (space || drone || car) {
        panel(x - 161, 22, 322, 34);
        double deg = g.active().yaw * 180 / pi;
        for (int k = -6; k <= 6; k++) {
            double dx = k * 5. - fmod(deg, 5.);
            if (std::abs(dx) < 21) {
                double xx = x + dx * 7.;
                tile(xx, 43, 1, 7, white);
                int a = (int(std::round(deg + dx)) + 720) % 360;
                if (a % 15 == 0)
                    text(fmt("%03d", a), xx, 33, 12, faint, .5);
            }
        }
        tile(x - 1, 46, 2, 13, gold);
    }
    if (g.toastTime > 0) {
        double tw = measure(g.message, 15) + 38;
        tile(x - tw * .5, 77, tw, 35, dark);
        text(g.message, x, 94, 15, white, .5);
    }
    // Anchor objectives in world space. At long range leave the object itself unobscured.
    if (goal.type != Target::None && (near.type != goal.type || near.id != goal.id)) {
        V p = goal.pos;
        if (!space)
            p.y += goal.type == Target::Ship      ? 3.5
                   : goal.type == Target::Station ? 3.5
                   : goal.type == Target::Beacon  ? 4.7
                                                  : 1.35;
        double dx, dy;
        bool visible = v.project(p, dx, dy);
        double distance = length(goal.pos - g.active().pos);
        double xx = x + x * dx, yy = y - y * dy;
        bool onScreen = visible && yy >= 174 && yy <= height - 154 && xx >= 98 && xx <= width - 98;
        if (!onScreen) {
            if ((p - v.pos).Dot(v.z) < 0 && std::abs(dx) < .1)
                dx = 1;
            double q = std::max(std::abs(dx) * x / (x - 103), std::abs(dy) * y / (y - 174));
            xx = x + x * dx / std::max(1.e-8, q);
            yy = y - y * dy / std::max(1.e-8, q);
        }
        double tx = xx, label = yy - 31;
        if (space) {
            distance = std::max(0., distance - (g.toGate ? throat : landingRange));
            if (onScreen) {
                // Offset the label only. The flight director stays on the actual
                // line of approach and the central reticle remains unobstructed.
                double dir = xx + 255. < width ? 1. : -1.;
                tx += dir * 164.;
                for (int i : {-1, 1})
                    for (int j : {-1, 1}) {
                        line(xx + i * 20, yy + j * 14, xx + i * 20, yy + j * 20, 1.5, gold);
                        line(xx + i * 14, yy + j * 20, xx + i * 20, yy + j * 20, 1.5, gold);
                    }
                line(xx + dir * 23, yy - 23, xx + dir * 31, yy - 31, 1.1, fade(gold, .7f));
                line(xx + dir * 31, yy - 31, tx - dir * 52, yy - 31, 1.1, fade(gold, .7f));
            } else {
                double a = atan2(yy - y, xx - x);
                for (double d : {-.65, .65})
                    line(xx, yy, xx - 13 * cos(a + d), yy - 13 * sin(a + d), 2.5, gold);
            }
        } else {
            diamond(xx, yy, 10, solid);
            diamond(xx, yy, 8, gold);
        }
        std::string tag = fmt("%s   %.0f %s", goal.name, distance, space ? "km" : "m");
        double w = measure(tag, 14) + 20;
        tile(tx - w / 2, label - 13, w, 26, ink);
        text(tag, tx, label, 14, gold, .5);
    }
    for (int k : {-1, 1}) {
        line(x + 5 * k, y, x + 10 * k, y, 3, dark);
        line(x, y + k * 5, x, y + 10 * k, 3, dark);
        line(x + 5 * k, y, x + 10 * k, y, 1.5, white);
        line(x, y + k * 5, x, y + 10 * k, 1.5, white);
    }
    if (near.type != Target::None) {
        std::string hint = near.name;
        if (near.type == Target::Node) {
            auto& n = nodes[near.id];
            hint = fmt("回收   合金 +%d    电芯 +%d", n.metal, n.cell);
        } else if (near.type == Target::Station)
            hint = g.stage < 5 ? "使用制造台" : g.sampled && !g.returned ? "提交观测记录" : "补充生命维持";
        else if (near.type == Target::Ship)
            hint = "登船并升空";
        else if (near.type == Target::Beacon)
            hint = "记录两地时差";
        double w = measure(hint, 16) + 68;
        panel(x - w * .5, y + 62, w, 43);
        key("E", x - w * .5 + 11, y + 83);
        text(hint, x - w * .5 + 48, y + 83, 16, white);
    }
    double b = height - 108;
    panel(24, b, 254, 84);
    const char* name = onFoot ? "生命维持" : car ? "无人车  07" : drone ? "勘探无人机" : "巡航飞船";
    text(name, 40, b + 19, 15, white);
    if (onFoot || drone) {
        double q = drone ? g.droneCharge : g.charge;
        text(fmt("%.0f%%", q), 262, b + 19, 15, q < 18 ? red : aqua, 1);
        tile(40, b + 36, 222, 4, lineColor);
        tile(40, b + 36, 2.22 * q, 4, q < 18 ? red : aqua);
    } else {
        text(fmt("%.1f %s", std::abs(g.velocity) * (car ? 3.6 : 1), car ? "km/h" : "km/s"), 262, b + 19, 16,
             aqua, 1);
        tile(40, b + 36, 222, 4, lineColor);
        tile(40, b + 36, 222 * saturate(std::abs(g.velocity) / (car ? 28 : g.boost ? 110 : 72)), 4, aqua);
    }
    if (g.mode != Mode::Ship) {
        text(fmt("合金    %02d", g.metal), 40, b + 61, 14, faint);
        text(fmt("电芯    %02d", g.cell), 157, b + 61, 14, faint);
    } else
        text(space ? (g.autoNav ? "自动领航   /   F 取消" : "手动飞行   /   F 领航") : "姿态稳定", 40, b + 61,
             14, faint);
    double rx = width - 347;
    panel(rx, b, 323, 84);
    tile(rx, b, 3, 84, gold);
    std::string next, tip;
    if (g.mode == Mode::Ship) {
        next = space ? (g.toGate ? "穿越虫洞" : "降落到行星") : goal.name;
        tip = space ? "W/S 推进    G 切换目标    M 星图" : "姿态控制已接管";
    } else if (car) {
        next = "接管道路车辆";
        tip = "W/S 驱动   A/D 转向   C 返回";
    } else if (drone) {
        next = fmt("飞行高度   %.1f m", g.drone.pos.y);
        tip = "空格上升   Ctrl 下降   V 返回";
    } else if (g.system == 2) {
        next = g.survey == 3 ? "光谱已集齐，可返航" : fmt("采集光谱    %d / 3", g.survey);
        tip = "地貌为推想    公转周期约 11.2 天";
    } else if (g.system) {
        next = g.sampled ? "带着记录返回昼岸" : "同步夜海信标";
        tip = "长按 T 等待    每秒度过一小时";
    } else if (g.returned) {
        next = "信标时差   +" + elapsed(g.scanned);
        tip = g.route == 2 ? "已锁定比邻星 b    E 登船" : "M 星图    选择比邻星 b";
    } else if (g.stage == 5) {
        next = g.sampled ? "在制造台交付记录" : "驾驶飞船前往虫洞";
        tip = g.sampled ? "信标时差   +" + elapsed(g.scanned) : "E 交互    M 星图    F1 操作说明";
    } else {
        auto recipe = plans[g.stage];
        next = fmt("%02d / 05    制造%s", g.stage + 1, recipe.name);
        tip =
            fmt("需合金 %d    电芯 %d     %s", recipe.metal, recipe.cell, g.stage >= 2 ? "V 无人机" : "E 拾取");
    }
    text(next, rx + 18, b + 25, 18, white);
    text(tip, rx + 18, b + 59, 14, faint);
    if (g.mode == Mode::Ship || car) {
        double yy = height * .909;
        double speed = std::abs(g.velocity);
        double maxSpeed = car ? 28. : g.boost ? 110. : 72.;
        if (car)
            text(fmt("%03.0f  km/h", speed * 3.6), x, yy, 19, aqua, .5);
        else if (space)
            text(fmt("%06.1f  km    /    %s", length(g.ship.pos - core) - radius, g.boost ? "BOOST" : "CRUISE"),
                 x, yy, 15, aqua, .5);
        else
            text(fmt("ALT    %05.0f  m", g.ship.pos.y), x, yy, 16, aqua, .5);
        for (int i = 0; i < 28; ++i)
            tile(x - 97 + i * 7, yy + 18, 5, 4, i < speed / maxSpeed * 28 ? aqua : lineColor);
    }
    if (onFoot) {
        auto keys = g.system       ? "V 无人机       M 星图       Esc 暂停"
                    : g.stage >= 2 ? "C 车辆       V 无人机       M 星图       Esc 暂停"
                    : g.stage      ? "C 无人车       E 交互       Esc 暂停"
                                   : "WASD 移动     E 交互     F6 试飞     F1 帮助";
        double w = measure(keys, 13) + 28;
        tile(x - w * .5, height - 54, w, 30, dark);
        text(keys, x, height - 39, 13, white, .5);
    }
    if (g.pendingCells() && g.mode == Mode::Foot) {
        tile(24, b - 36, 254, 30, dark);
        text(fmt("昼岸储能站    %d 枚电芯待领取", g.pendingCells()), 40, b - 21, 14, aqua);
    }
    if (g.relay.enabled) {
        int offset = ui.trial ? 36 : 0;
        panel(24, 166 + offset, 276, 59);
        text(g.system || g.phase != Phase::Ground || flat(g.active().pos, {3, 0, -12}) >= 55.
                 ? "本地训练   /   暂离港区"
                 : "本地训练   /   配送机器人",
             38, 181 + offset, 15, aqua);
        text(fmt("成功 %d / %d   L 停止   F7 导出", g.relay.success, g.relay.episodes), 38, 207 + offset, 14,
             faint);
    }
    if (ui.perf) {
        panel(24, ui.trial ? 103 : 68, 276, 87);
        text(fmt("%3.0f FPS     GPU %.2f ms", stats.fps, stats.gpu), 38, ui.trial ? 120 : 85, 15, aqua);
        text(fmt("CPU %.2f ms     %d%%    %d calls", stats.cpu, int(stats.scale * 100. + .5), stats.calls), 38,
             ui.trial ? 146 : 111, 14, white);
        text(fmt("可见 %d / %d     %s", stats.visible, stats.total, ui.automatic ? "自动" : "固定"), 38,
             ui.trial ? 172 : 137, 14, faint);
    }
}
void Hud::drawFabricator(const Game& g) {
    double x = width * .5 - 275, y = height * .5 - 222;
    tile(0, 0, width, height, fade(solid, .58));
    tile(x, y, 550, 444, solid);
    tile(x, y, 550, 3, gold);
    text("泊位制造台", x + 30, y + 43, 25, white);
    text(fmt("合金 %02d      电芯 %02d", g.metal, g.cell), x + 517, y + 44, 16, aqua, 1);
    text("依次修复控制器并组装飞船。", x + 30, y + 87, 15, faint);
    for (int i = 0; i < 5; i++) {
        auto p = plans[i];
        double yy = y + 130 + i * 43;
        if (g.stage == i)
            tile(x + 21, yy - 19, 508, 39, fade(aqua, .112));
        text(fmt("%02d", i + 1), x + 34, yy, 14, faint);
        text(p.name, x + 84, yy, 17, i == g.stage ? white : faint);
        text(fmt("合金  %d    电芯  %d", p.metal, p.cell), x + 251, yy, 15, faint);
        text(i < g.stage    ? "已完成"
             : i == g.stage ? "待制造"
                            : "未解锁",
             x + 510, yy, 14,
             i < g.stage    ? aqua
             : i == g.stage ? gold
                            : faint,
             1);
    }
    if (g.stage != 4)
        text("每过一小时地球时，制造台储存一枚电芯，最多四枚。", x + 30, y + 348, 14, faint);
    if (g.stage == 4)
        text("可选加力推进器，多用 1 枚电芯，最高航速提升至 110 km/s。", x + 30, y + 348, 14, gold);
    if (g.toastTime > 0 && g.message.find("材料不足") == 0)
        text("材料不足，按 E 离开", x + 515, y + 85, 14, red, 1);
    tile(x + 25, y + 376, 500, 1, lineColor);
    key("1", x + 31, y + 408);
    text(g.stage == 4 ? "标准推进器" : "确认制造", x + 66, y + 408, 15, white);
    if (g.stage == 4) {
        key("2", x + 202, y + 408);
        text("加力推进器", x + 237, y + 408, 15, gold);
    }
    key("E", x + 431, y + 408);
    text("离开", x + 468, y + 408, 15, faint);
}
void Hud::drawPause(const Display& ui) {
    tile(0, 0, width, height, fade(solid, .67));
    double x = width * .5 - 343, y = height * .5 - 273;
    tile(x, y, 686, 546, solid);
    tile(x, y, 686, 3, aqua);
    text("远 潮", x + 34, y + 48, 32, white);
    text("UNIVERSE    /    FAR TIDE", x + 151, y + 51, 14, aqua);
    text("已暂停", x + 652, y + 48, 15, faint, 1);
    text("人类从港区消失了。修好船，穿过虫洞，带回另一端的时钟记录。", x + 34, y + 99, 16, white);
    const char* rows[][2] = {{"步行", "WASD 移动   鼠标转向   Shift 冲刺   空格跳跃   T 等待"},
                             {"采集与制造", "E 回收或交互    1 制造    2 加力引擎    B 电芯补能"},
                             {"遥控", "C 无人车    V 无人机    空格上升或刹车    Ctrl 下降"},
                             {"飞行", "W/S 推进    Shift 加速    G 换目标    F 自动领航"},
                             {"导航", "M 星图    R 应急回收    F5 存档    F9 读档"},
                             {"画面", "F2 隐藏界面    F3 性能    F6 试飞    F8 音效    F11 全屏"},
                             {"画质", "F4 切换    自动 / 高 / 均衡 / 节能"}};
    for (int i = 0; i < 7; i++) {
        double yy = y + 151 + i * 39.;
        text(rows[i][0], x + 34, yy, 15, aqua);
        text(rows[i][1], x + 161, yy, 15, white);
    }
    text(ui.automatic      ? "自动"
         : ui.quality == 2 ? "高"
         : ui.quality == 1 ? "均衡"
                           : "节能",
         x + 652, y + 385, 15, gold, 1);
    tile(x + 34, y + 418, 618, 1, lineColor);
    text("L 本地训练配送机器人    F7 导出梯度    默认关闭，无上传。", x + 34, y + 449, 14, faint);
    if (ui.reset) {
        text("再次按 N 开始新游戏，旧存档将备份。Esc 取消。", x + 34, y + 502, 17, gold);
    } else {
        key("Esc", x + 34, y + 502);
        text("继续", x + 86, y + 502, 16, white);
        if (ui.trial) {
            key("F6", x + 253, y + 502);
            text("退出试飞", x + 290, y + 502, 16, gold);
        } else {
            key("N", x + 253, y + 502);
            text("新游戏", x + 290, y + 502, 16, white);
        }
        key("Q", x + 494, y + 502);
        text(ui.trial ? "退出游戏" : "保存并退出", x + 531, y + 502, 16, white);
    }
}
void Hud::drawMap(const Game& g, const Catalog& cat, const Display& ui) {
    tile(0, 0, width, height, {.01f, .029f, .056f, .972f});
    double x = width * .5, y = height * .5;
    double px = std::min(width * .035, height * .056) * ui.zoom;
    V e = V(cos(ui.angle), sin(ui.angle), 0);
    V n = V(-sin(ui.angle) * sin(ui.incline), cos(ui.angle) * sin(ui.incline), cos(ui.incline));
    auto project = [&](V p) {
        return V(x + (p - origin[1] * .5).Dot(e) * px, y - (p - origin[1] * .5).Dot(n) * px, 0);
    };
    for (int r = 2; r < 25; r *= 2) {
        V last;
        for (int i = 0; i <= 120; i++) {
            V q = project(V(cos(pi * i / 60) * r, sin(pi * i / 60) * r, 0));
            if (i)
                line(last.x, last.y, q.x, q.y, 1, fade(lineColor, .41));
            last = q;
        }
    }
    double mouseDist2 = 11. * 11.;
    const double rangeLimit2 = (31. * 31.) / (ui.zoom * ui.zoom);
    const double cursorX = width * ui.pointerX, cursorY = height * ui.pointerY;
    const Star* selected = nullptr;
    size_t index = 0;
    V anchor;
    for (size_t i = 0; i < cat.stars.size(); ++i) {
        const auto& s = cat.stars[i];
        V p(s.x, s.y, s.z);
        double range2 = p.GetSquaredLength();
        if (range2 > rangeLimit2 || range2 < .0001)
            continue;
        V q = project(p);
        if (q.x < 0 || q.x > width || q.y < 0 || q.y > height)
            continue;
        double lum = saturate(1.22 - s.absmag * .089), r = .75 + lum * 1.53;
        Color tint = s.ci > .86 ? Color{1, .7f, .46f, 1} : white;
        tile(q.x - r, q.y - r, 2 * r, 2 * r, fade(tint, float(.31 + .68 * lum)));
        double dx = q.x - cursorX, dy = q.y - cursorY;
        double d2 = dx * dx + dy * dy;
        if (d2 < mouseDist2) {
            selected = &s;
            mouseDist2 = d2;
            anchor = q;
            index = i;
        }
    }
    V start = project(origin[0]), end = project(origin[g.route]);
    for (int j = 0; j < 31; j += 2) {
        V a = mix(start, end, j / 31.), b = mix(start, end, (j + 1) / 31.);
        line(a.x, a.y, b.x, b.y, 2, gold);
    }
    for (int j = 0; j < 3; j++) {
        auto p = project(origin[j]);
        Color c = j ? gold : aqua;
        if (g.system == j)
            circle(p.x, p.y, 18, fade(c, .47), 1.5);
        circle(p.x, p.y, 9, c, 2);
        tile(p.x - 3, p.y - 3, 6, 6, c);
        text(j == 2 ? "比邻星 b" : j ? "回声  /  虚构" : "太阳系", p.x + 23, p.y - 14, 17, c);
        if (g.system == j)
            text("当前位置", p.x + 23, p.y + 8, 13, faint);
    }
    if (selected) {
        std::string name = fmt("HYG %u", selected->id);
        for (auto& a : cat.names)
            if (a.index == index) {
                name = a.name + "   /   " + name;
                break;
            }
        double xx = std::clamp(anchor.x + 21., 18., width - 338),
               yy = std::clamp(anchor.y - 72., 114., height - 170);
        circle(anchor.x, anchor.y, 10, white, 1.4);
        panel(xx, yy, 319, 73);
        text(name, xx + 11, yy + 19, 16, white);
        double pc = length(V(selected->x, selected->y, selected->z) - origin[g.system]);
        text(fmt("距当前星域 %.2f pc    %.2f 光年", pc, pc * 3.26156), xx + 11, yy + 49, 14, faint);
    }
    tile(0, 0, width, 99, solid);
    text("邻近恒星", 36, 32, 24, white);
    text("HYG  4.1     /     等距投影     /     网格间距  2、4、8、16 pc", 37, 71, 14, faint);
    text(fmt("虫洞航线    %.2f 光年", length(origin[g.route]) * 3.26156), width - 35, 32, 18, gold, 1);
    text(g.system     ? "飞回太阳系后可选择航线"
         : g.returned ? "按 1 前往回声    按 2 前往比邻星 b"
                      : "提交夜海记录后解锁比邻星 b",
         width - 35, 70, 14, faint, 1);
    tile(0, height - 71, width, 71, solid);
    text("鼠标悬停查看恒星    滚轮缩放    方向键旋转    M 返回", 35, height - 36, 16, white);
    text("HYG Database   /   David Nash   /   CC BY-SA 4.0", width - 35, height - 36, 13, faint, 1);
}
void Hud::render(const Game& g, const Catalog& cat, const Display& ui, const Stats& stats, int w, int h) {
    if (ui.hidden && !ui.paused && !ui.map && !g.factory)
        return;
    scale = std::min(h / 720., w / 1160.);
    width = w / scale;
    height = h / scale;
    points.clear();
    if (ui.map)
        drawMap(g, cat, ui);
    else if (ui.paused)
        drawPause(ui);
    else if (g.factory)
        drawFabricator(g);
    else
        drawPlay(g, View(g, w, h), ui, stats);
    program.use();
    program.set("screen", float(width), float(height));
    sample(0, atlas);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, points.size() * sizeof(Point), points.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(points.size()));
    glDisable(GL_BLEND);
}
} // namespace tide
