#include "Palette.h"
#include <cstdio>
namespace tide {
namespace {
using Tint = Hud::Color;
constexpr Tint ice = palette::white, muted = palette::muted, mint = palette::ice, warm = palette::amber,
               horizon = palette::rule, field = palette::night, fog = palette::selected;
template <typename... Args> std::string num(const char* f, Args... args) {
    char out[144];
    snprintf(out, sizeof(out), f, args...);
    return out;
}
constexpr const char* bays[] = {"机体", "主机", "储箱", "一级", "二级"};
} // namespace
void Hangar::choose(int i) {
    slot = (i + Loadout::Count) % Loadout::Count;
    spin = slot == 1 ? .46 : slot == 0 ? 2.36 : slot == 2 ? 1.98 : 1.136;
    tilt = slot >= 3 ? .15 : slot == 1 ? .251 : slot == 2 ? .539 : .34;
    magnify = slot >= 3 ? 1.18 : slot == 1 ? 1.42 : 1.31;
}
void Hangar::begin(const Game& g) {
    *this = {};
    kit = g.flight.kit;
    active = g.canRefit();
    choose(0);
    update(g);
}
void Hangar::update(const Game& g) {
    draft.kit = kit;
    draft.propellant = kit.capacity();
    draft.cargo = g.work.payload();
    tower = g.launch;
    tower.running = false;
    tower.kit = kit;
    tower.configure(draft.mass(), g.powered() ? g.launch.target : 300., g.powered() ? g.launch.heading : 90.);
    tower.throttle = 1.;
}
void Hangar::action(Game& g, int k) {
    if (k == GLFW_KEY_ESCAPE || k == GLFW_KEY_U) {
        active = false;
        return;
    }
    if (k == GLFW_KEY_ENTER) {
        if (kit.pick == g.flight.kit.pick || g.refit(kit)) {
            active = false;
            g.say("舰体已锁定");
        }
        return;
    }
    if (k >= shipSlot && k < shipSlot + 5) {
        choose(k - shipSlot);
        return;
    }
    if (k == GLFW_KEY_W || k == GLFW_KEY_UP) {
        choose(slot - 1);
        return;
    }
    if (k == GLFW_KEY_S || k == GLFW_KEY_DOWN) {
        choose(slot + 1);
        return;
    }
    auto old = kit.pick;
    int& n = kit.pick[slot];
    int count = Loadout::choices(slot);
    if (slot == 0 && (k == shipFamily || k == GLFW_KEY_TAB))
        n = (n + 3) % count;
    if (slot == 0 && kit.orbiter() && (k == shipHatch || k == GLFW_KEY_Y))
        open = !open;
    if (k >= shipVariant && k < shipVariant + count)
        n = k - shipVariant;
    if (k == GLFW_KEY_LEFT || k == GLFW_KEY_A)
        n = (n + count - 1) % count;
    if (k == GLFW_KEY_RIGHT || k == GLFW_KEY_D)
        n = (n + 1) % count;
    if (k == GLFW_KEY_HOME)
        kit = {};
    if (k == GLFW_KEY_BACKSPACE)
        kit = g.flight.kit;
    if (old != kit.pick) {
        if (!kit.orbiter())
            open = false;
        update(g);
    }
}

void Hud::plinth(double left, double right, double shelf) {
    double span = right - left, cx = left + span * .5, cy = shelf * .5 + 14.;
    tile(0, 0, width, height, field);
    // Depth grid and a few etched azimuth ticks sit below the opaque geometry.
    for (int i = 0; i < 48; i++) {
        float t = float(i) / 47;
        tile(left, i * height / 48, span, height / 48 + 1,
             {.018f + .022f * (1 - t), .034f + .048f * (1 - t), .058f + .063f * (1 - t), 1});
    }
    double r = std::min(span * .422, shelf * .449);
    Tint thin{.408, .697, .808, .134f};
    for (int j = 0; j < 5; j++) {
        double a = r * (.55 + .146 * j);
        for (int i = 0; i < 120; ++i) {
            double t = i * pi / 60., b = (i + 1.) * pi / 60.;
            line(cx + cos(t) * a, cy + r * .39 + sin(t) * a * .281, cx + cos(b) * a,
                 cy + r * .39 + sin(b) * a * .281, j == 3 ? 1.45 : .75, j == 3 ? horizon : thin);
            if (j == 3 && i % 2 == 0) {
                auto w = i % 10 == 0 ? 12. : 5.;
                line(cx + cos(t) * a, cy + r * .39 + sin(t) * a * .281, cx + cos(t) * (a + w),
                     cy + r * .39 + sin(t) * (a + w) * .281, 1., muted);
            }
        }
    }
    for (int i = 0; i < 72; i++) {
        double t = i * pi / 36.;
        for (int s : {1, -1}) {
            double x = cx + sin(t) * r * .972, y = cy + s * cos(t) * r * .938;
            if (s == 1 && cos(t) > .64)
                dot(x, y, .7, thin);
        }
    }
    for (int i = 0; i < 4; i++) {
        double x = i % 2 == 0 ? left + 22 : right - 22, y = i < 2 ? 75 : shelf - 59;
        line(x, y, x + (i % 2 == 0 ? 11. : -11.), y, 1, muted);
        line(x, y, x, y + (i < 2 ? 11. : -11.), 1, muted);
    }
    flush();
    points.clear();
}
void Hud::drawHangar(const Game& g, const Display& u) {
    auto& bay = u.hangar;
    auto& k = bay.kit;
    auto& orb = bay.draft;
    auto& stage = bay.tower;
    int slot = bay.slot, n = k.pick[slot];
    double left = 219., right = width - 298., span = right - left, cx = left + span * .5;
    double shelf = height - 169.;
    auto& base = g.flight.kit;
    auto stock = g.work.store;
    auto cost = g.shipBill(k);
    auto rebate = g.shipBill(base);
    int missing = stock.add(rebate).shortOf(cost);
    double diff = cost.mass() - rebate.mass();
    double y0 = height * .5 - 349.;
    plinth(left, right, shelf);
    int wpx = int(lround(width * scale)), hpx = int(lround(height * scale));
    engine->displayPart(g, scanHull, {}, {}, bay.spin, bay.tilt, bay.magnify, int((left + 6) * scale),
                        int((height - shelf + 36) * scale), int((span - 12) * scale), int((shelf - 82) * scale),
                        &k, slot == 0 && bay.open ? 6 : slot);
    glViewport(0, 0, wpx, hpx);
    text(k.body().part.name, left + 26, 38, 26., ice);
    text(bays[slot], right - 26, 38, 16., mint, 1.);
    if (slot == 0) {
        button(left + 17, shelf - 46, 162, 34, n >= 3 ? "Tab    原创机体" : "Tab    航天实型", shipFamily);
        if (k.orbiter())
            button(right - 159, shelf - 46, 142, 34, bay.open ? "Y    关闭货舱" : "Y    开启货舱", shipHatch);
        if (span > 590. || !k.orbiter())
            text("拖动旋转    滚轮缩放", cx + (k.orbiter() ? 0. : 58.), shelf - 27, 13, muted, .5);
    } else
        text("拖动旋转     滚轮缩放", cx, shelf - 26, 13, muted, .5);
    tile(left, 0, 1, height, horizon);
    tile(right, 0, 1, height, horizon);
    icon(Symbol::Ship, 36., y0 + 34., 11., mint);
    text("轨道船坞", 61., y0 + 34., 19.5, ice);
    button(left - 60., y0 + 18., 40., 32., "U", GLFW_KEY_U);
    for (int i = 0; i < 5; ++i) {
        double y = y0 + 91 + i * 83. + (i >= 3 ? 35 : 0);
        bool lit = i == slot, over = hotspot(12, y - 35, left - 24, 70, shipSlot + i);
        if (lit || over)
            tile(12, y - 35, left - 24, 70, lit ? fog : horizon);
        if (lit)
            tile(12, y - 35, 2.3, 70, mint);
        if (i == 3)
            text("发射场供给", 26, y - 59, 13, muted);
        Tint c = lit || over ? mint : muted;
        // Tiny elevation drawings rather than five repeated button labels.
        double x = 42.;
        if (!i) {
            line(x, y - 18, x - 14, y + 9, 1.5, c);
            line(x, y - 18, x + 14, y + 9, 1.5, c);
            line(x - 14, y + 9, x, y + 5, 1.4, c);
            line(x + 14, y + 9, x, y + 5, 1.4, c);
            line(x, y - 11, x, y + 11, 1., c);
        } else if (i == 1) {
            for (double j : {x - 6., x + 6.}) {
                circle(j, y - 6, 4, c, 1.3);
                line(j - 2, y - 2, j - 5, y + 9, 1.4, c);
                line(j + 2, y - 2, j + 5, y + 9, 1.4, c);
                line(j - 5, y + 9, j + 5, y + 9, 1.5, c);
            }
        } else if (i == 2) {
            for (int s : {-1, 1}) {
                line(x + 7 * s, y - 9, x + 7 * s, y + 9, 1.42, c);
                line(x + 7 * s, y - 9, x, y - 14, 1.42, c);
                line(x + 7 * s, y + 9, x, y + 14, 1.42, c);
                line(x - 7, y + 6 * s, x + 7, y + 6 * s, 1.42, c);
            }
        } else {
            int count = k.stack(i - 3).bells;
            circle(x, y, 14, c, 1.3);
            for (int j = 0; j < count; ++j) {
                auto v = k.stagePort(i - 3, j);
                circle(x + v.x * 6., y + v.y * 6., i == 3 ? 2.05 : 4.25, c, 1.3, 12);
            }
        }
        text(bays[i], 78, y - 12, 13, c);
        text(Loadout::label(i, k.pick[i]), 78, y + 11, 19, ice);
        if (k.pick[i] != base.pick[i])
            dot(left - 32, y, 3, warm);
    }
    button(20, height - 126, 178, 36, "Home    标准配置", GLFW_KEY_HOME);
    button(20, height - 76, 178, 42, "Esc    取消", GLFW_KEY_ESCAPE);
    double cell = (span - 50.) / 3.;
    for (int col = 0; col < 3; ++col) {
        int i = col + (slot == 0 && n >= 3 ? 3 : 0);
        double x = left + 17 + col * (cell + 8.);
        bool active = n == i, hover = hotspot(x, shelf, cell, 132, shipVariant + i);
        tile(x, shelf, cell, 132, active ? palette::key : hover ? fog : field);
        tile(x, shelf, cell, active ? 3. : 1., active ? mint : horizon);
        text(Loadout::label(slot, i), x + 15, shelf + 28, 21, active ? mint : ice);
        if (i == base.pick[slot])
            text("在用", x + cell - 14, shelf + 28, 13, muted, 1.);
        Loadout option = k;
        option.pick[slot] = i;
        std::string a, b;
        if (slot == 0) {
            a = num("%.1f m²", option.body().liftArea);
            constexpr const char* forms[] = {"通用舱",           "滑翔翼",     "重型货舱",
                                             "STS   /   轨道器", "双人返回舱", "指令服务舱"};
            b = forms[i];
        } else if (slot == 1) {
            a = num("%.0f kN", option.thrust(g.boost) * .001);
            b = num("Isp    %.0f s", option.exhaust(g.boost) / 9.80665);
        } else if (slot == 2) {
            a = num("%.2f t", option.capacity() * .001);
            b = num("Δv    %.0f m/s",
                    option.exhaust(g.boost) * log1p(option.capacity() / (option.dryMass() + orb.cargo)));
        } else {
            auto& part = option.stack(slot - 3);
            a = num("%.2f MN", part.thrust(slot == 3 ? 1. : 0.) * 1.e-6);
            b = num("%d 喷口   %.0f s", part.bells, part.impulse);
        }
        text(a, x + 15, shelf + 62, 16, ice);
        text(b, x + 15, shelf + 89, 14, muted);
        double dm = slot < 3 ? option.dryMass() - k.dryMass()
                             : option.stack(slot - 3).empty + option.stack(slot - 3).loadedFuel -
                                   k.stack(slot - 3).empty - k.stack(slot - 3).loadedFuel;
        text(i == n ? "已选" : num("%+.2f t", dm * .001), x + 15, shelf + 114, 13, i == n ? mint : muted);
    }
    double x = right + 25., e = width - 25.;
    auto row = [&](double y, const char* label, std::string val, Tint c = ice) {
        text(label, x, y0 + y, 14, muted);
        text(val, e, y0 + y, 16, c, 1.);
    };
    text("在轨余量", x, y0 + 35, 16, muted);
    text(g.boost ? "增推" : "标准", e, y0 + 35, 13, mint, 1.);
    double dv = orb.budget(g.boost);
    digits(num("%.0f", dv), x, y0 + 79., 31., ice, 0.);
    text("m/s", e, y0 + 82, 17, muted, 1.);
    tile(x, y0 + 115, e - x, 3, horizon);
    tile(x, y0 + 115, (e - x) * saturate(dv / 10000.), 3, mint);
    auto norm = base.exhaust(g.boost) * log1p(base.capacity() / (base.dryMass() + orb.cargo));
    tile(x + (e - x) * saturate(norm / 10000.), y0 + 111, 1.4, 11, warm);
    row(147, "相对在用", std::abs(dv - norm) < .5 ? "0 m/s" : num("%+.0f m/s", dv - norm),
        dv < norm - .5 ? warm : mint);
    row(189, "干重", num("%.2f t", k.dryMass() * .001));
    row(222, "载荷", num("%.1f kg", orb.cargo));
    row(255, "满载", num("%.2f t", orb.mass() * .001));
    row(288, "初始加速度", num("%.2f m/s²", orb.thrust(g.boost) / orb.mass()));
    tile(x, y0 + 315, e - x, 1, horizon);
    icon(Symbol::Launch, x + 10., y0 + 347., 9., mint);
    text("离架", x + 29., y0 + 347, 17, ice);
    text(num("%.0f km    %03.0f°", stage.target, stage.heading), e, y0 + 347, 15, muted, 1.);
    row(384, "起飞质量", num("%.1f t", stage.mass(orb.mass()) * .001));
    auto twr = stage.twr(orb.mass());
    row(417, "推重比", num("%.2f", twr), twr < 1.04 ? warm : mint);
    auto& p = stage.forecast;
    row(450, "高度曲线", p.closed ? num("%.0f × %.0f km", p.low, p.high) : "未入轨", p.closed ? mint : warm);
    row(483, "全制导", stage.reachable ? num("%.0f s", stage.estimate) : "未达标",
        stage.reachable ? mint : warm);
    tile(x, y0 + 509, e - x, 1, horizon);
    row(541, diff >= 0. ? "补料" : "回收", num("%.1f kg", fabs(diff)));
    text(missing < 0 ? (fabs(diff) < .001 ? "无需补料" : "按元素结算")
                     : num("缺 %s   %.2f kg", symbol[missing], cost.kg[missing] - stock.kg[missing]),
         x, y0 + 580, 16, missing < 0 ? mint : warm);
    bool enabled = missing < 0;
    bool hot = hotspot(x, height - 87, e - x, 53, enabled ? GLFW_KEY_ENTER : 0);
    tile(x, height - 87, e - x, 53, enabled ? (hot ? ice : mint) : horizon);
    text(enabled ? "Enter    锁定配置" : "元素不足", .5 * (x + e), height - 61, 17, enabled ? field : muted,
         .5);
}
} // namespace tide
