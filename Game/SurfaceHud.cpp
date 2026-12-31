#include "Palette.h"
#include "RangeDeck.h"
#include <cstdio>

namespace tide {
namespace {
using namespace palette;
template <class... A> std::string fmt(const char* pattern, A... a) {
    char s[192];
    std::snprintf(s, sizeof s, pattern, a...);
    return s;
}
std::string metres(double d) {
    return d >= 1000. ? fmt("%.1f km", d * .001) : fmt("%.0f m", d);
}
std::string action(const Game& g, const Goal& near) {
    if (near.type == Target::Node) {
        auto& n = nodes[near.id];
        return fmt("拆解%s    %.1f L    %.1f kg", n.name, n.litres(), n.yield().mass());
    }
    if (near.type == Target::Station)
        return g.stage < 5 ? "使用制造台" : g.sampled && !g.returned ? "提交观测记录" : "补充生命维持";
    if (near.type == Target::Ship) {
        if (g.outpost())
            return RangeDeck::near(g.body.pos) ? "制导发射     G 手动发射     R 回港"
                                               : "转运制导     G 手动发射     R 回港";
        return g.system ? "快速升空     G 手动起飞" : "制导发射     G 手动发射     U 装配";
    }
    return near.type == Target::Beacon ? "记录两地时差" : near.name;
}
} // namespace
using namespace palette;

void Hud::quadPanel(const Game& g, const View& v, const Display& ui) {
    auto& q = g.quad;
    double x = width - 35., y = height - 70.;
    double agl = std::max(0., g.drone.pos.y - std::max(g.floorAt(g.drone.pos), g.waterAt(g.drone.pos)));
    double climb = q.velocity.y;
    const bool danger = climb < -1.8 && agl < 2. - climb * 1.75;
    const bool charge = g.chargingQuad();
    bool low = g.droneCharge < 18.;
    std::string secondary;
    if (q.stopped)
        secondary = "G   启动电机";
    else if (g.quadTouchdown())
        secondary = "G   停桨";
    else if (q.fpv && !v.exterior)
        secondary = fmt("FPV    %+.0f°", double(q.uptilt));
    else if (ui.expanded())
        secondary = q.spec().name;
    ribbon(Symbol::Rotor, q.stopped ? "已停桨" : Quad::label(q.mode), secondary, 34, 54, ice, false);
    haze(x - 42, 45, 143, 82);
    battery(x, 45., g.droneCharge * .01, charge);
    if (low && !charge)
        label("电量低", x, 70., 14.5, amber, 1.);
    double left = 37.;
    haze(left + 61., y - 4., 233., 136.);
    label("地速", left, y - 35, 14.2, ice);
    double w = digits(fmt("%.1f", std::hypot(q.velocity.x, q.velocity.z)), left, y + 4, 28., white, 0.);
    label("m/s", left + w + 9., y + 11, 14.5, white);
    haze(x - 65., y - 17., 235., 153.);
    Color ink = danger ? alarm : ice;
    label("离地高度", x - 16., y - 46, 14.2, ink, 1.);
    digits(fmt(agl < 100. ? "%.1f" : "%.0f", agl), x - 40., y - 10., 28., white);
    label("m", x - 16., y - 2., 15., white, 1.);
    label(fmt("升降  %+.1f m/s", climb), x - 16., y + 25., 15., ink, 1.);
    // Vertical-speed zero line and uncluttered, signed climb tape.
    double middle = y - 9.;
    tile(x - 2., middle - 42., 2., 84., fade(white, .34));
    for (int i = -3; i <= 3; ++i)
        tile(x - 4., middle + i * 14., i ? 4. : 7., 1.1, i ? muted : white);
    tile(x - 2., middle, 2.6, std::clamp(-climb * 6., -42., 42.), ink);
    if (danger)
        ribbon(Symbol::Risk, "下降过快", "", x, height - 168., alarm, true);
    if (ui.expanded()) {
        double cx = width * .5;
        for (int i = 0; i < 4; i++) {
            double col = cx - 115. + i * 59.;
            tile(col, height - 119., 52., 3., rule);
            tile(col, height - 119., 52. * saturate(q.speed[i] / q.spec().maxSpeed), 3., ice);
            label(fmt("%.0f", q.speed[i] * 30. / pi), col + 26., height - 104., 13.7, white, .5);
        }
        label(fmt("旋翼 RPM     推力 %.0f%%", q.collective * 100.), cx, height - 136., 13.5, ice, .5);
    }
}

void Hud::watercraft(const Game& g, const Display& ui) {
    auto pod = g.helmPod();
    if (!pod || pod->base < 0 || size_t(pod->base) >= g.work.pieces.size())
        return;
    auto& p = *pod;
    const auto& d = p.drive;
    auto& hull = g.work.pieces[p.base];
    double margin = hull.volume * 1.025 - hull.mass() - PumpDrive::pilotMass;
    double x = width - 34., y = height - 80.;
    haze(x - 46., 46., 146., 79.);
    battery(x, 46., d.energy, d.solar > 1.);
    speedDial(std::hypot(p.v.x, p.v.z) * 3.6, 36., 0., 0, false);
    auto& pilot = ui.scout;
    bool guided = pilot.current(g);
    if (d.energy <= .001)
        ribbon(Symbol::Bolt, "电量耗尽", "B   接入电芯", 35., 53., alarm, false);
    else if (margin < 22.)
        ribbon(Symbol::Risk, "浮力不足", fmt("余量 %+.0f kg", margin), 35., 53., amber, false);
    else if (d.wet < .41)
        ribbon(Symbol::Wave, "进水口露出水面", "", 35., 53., amber, false);
    else if (guided) {
        bool yield = pilot.state == ScoutPilot::Yield;
        bool fault = !pilot.moving() && pilot.state != ScoutPilot::Hold;
        ribbon(fault   ? Symbol::Risk
               : yield ? Symbol::Anchor
                       : Symbol::Bearing,
               pilot.status(), metres(pilot.distance), 35., 53., fault || yield ? amber : ice, false);
    } else if (ui.expanded())
        ribbon(Symbol::Anchor, "剩余浮力", fmt("%+.0f kg", margin), 35., 53., ice, false);
    haze(112., y, 245., 126.);
    label(fmt("%.1f kW", d.watts * .001), 34., y - 33., 18.2, white);
    if (d.solar > 1.)
        label(fmt("+%.0f W", d.solar), 207., y - 32., 14., ice, 1.);
    for (int i : {-1, 1}) {
        double power = i < 0 ? d.port : d.starboard, by = y + 12. + 11. * i;
        label(i < 0 ? "L" : "R", 35., by, 13.5, white);
        tile(56., by - 2., 150., 4., fade(white, .35));
        tile(130.5, by - 5., 1., 10., white);
        tile(131., by - 2., power * 75., 4., power < 0. ? amber : ice);
    }
    if (ui.expanded() || std::abs(p.bank) > .35)
        label(fmt("横滚  %+.1f°     纵倾  %+.1f°", p.bank * 180. / pi, p.pitch * 180. / pi), 34., y - 63., 14.,
              white);
}

void Hud::shorePanel(const Game& g, const Display& ui) {
    auto tide = g.ocean();
    double shore = -tide.phaseDistance(pads[1].x, pads[1].z) / tide.speed;
    const bool runup = tide.amplitude > 12. && shore < 5.7 && shore > -3.7;
    const bool warn = tide.until < 15. && tide.amplitude > 24.;
    const bool tipped = g.wash.tipped();
    bool full = ui.expanded() || warn || runup;
    Color tint = runup ? alarm : warn || tipped ? amber : ice;
    double end = width - 35., y = height - 49.;
    if (g.mode == Mode::Drone)
        y -= 122.;
    else if (g.sailing() || g.mode == Mode::Car)
        y -= 190.;
    else if (ui.expanded())
        y -= 86.;
    if (full) {
        double x = end - 225., base = y - 21.;
        haze(end - 108., base - 11., 305., 132.);
        label(fmt("潮位  %+.1f m", tide.height + 16.), x, base - 49., 14., white);
        label(fmt("外海浪峰  %.1f m", tide.amplitude), end, base - 49., 14., white, 1.);
        // Same station as the world tide gauge. No standing graph in calm weather.
        double now = g.nightTime(), prev = 0.;
        tile(x, base, 225., 1., fade(white, .3));
        for (int i = 0; i <= 100; ++i) {
            Tide s = tideAt(now + .6 * i - 12.);
            double h = base - std::clamp((s.level(0., 99.) - s.height) * .57, 0., 32.);
            double a = x + 2.25 * i;
            if (i)
                line(a - 2.25, prev, a, h, 1.6, i <= 20 ? white : tint);
            if (i == 20) {
                tile(a, base - 32., 1., 36., ice);
                dot(a, h, 2.9, white);
            }
            prev = h;
        }
    } else if (!tipped && tide.amplitude < 12.)
        return;
    const char* caption = runup    ? (shore > 0. ? "大浪上岸" : "回流")
                          : warn   ? "大浪接近"
                          : tipped ? "飞船倾覆"
                                   : "下次浪峰";
    std::string value = runup ? "留在高处" : tipped && !warn ? "R   扶正回收" : fmt("%.1f s", tide.until);
    double span = full ? 225. : measure(caption, 15.) + measure(value, 16.) + 50.;
    haze(end - span * .5, y, span + 66., 66.);
    icon(Symbol::Wave, end - span + 10., y, 9.7, tint);
    label(caption, end - span + 31., y, 15., white);
    label(value, end, y, 16., tint, 1.);
}

void Hud::surfacePanel(const Game& g, const View& v, const Display& ui, const Goal& near, const Goal& goal) {
    const double x = width * .5, y = height - 68.;
    const bool detail = ui.expanded();
    if (g.phase != Phase::Ground) {
        bool up = g.phase == Phase::Climbing;
        ribbon(up ? Symbol::Launch : Symbol::Down, up ? "爬升" : "进近", fmt("高度  %.0f m", g.ship.pos.y), 36.,
               53., ice, false);
        return;
    }
    const bool drone = g.mode == Mode::Drone;
    if (g.mode == Mode::Car)
        groundVehicle(g, v, ui);
    else if (drone) {
        quadPanel(g, v, ui);
        if (ui.scout.current(g)) {
            const auto& pilot = ui.scout;
            auto range = pilot.tracking() ? fmt("%.0f m    J   退出", pilot.distance) : metres(pilot.distance);
            ribbon(Symbol::Bearing, pilot.status(), range, 36., y - 105., pilot.moving() ? ice : amber, false);
            if (pilot.tracking() && ui.expanded())
                label(fmt("跟距  %.0f m     方位  %+.0f°", pilot.standOff, pilot.side * 180. / pi), 36.,
                      y - 76., 14., ice);
        }
    } else {
        const auto& s = g.swim;
        const bool wet = s.wet > .32;
        if (!g.site() && ShuttleBoat::atPier(g.body.pos)) {
            double wait = ShuttleBoat::schedule(g.earth);
            ribbon(Symbol::Anchor, wait > 0. ? "渡船到港" : "渡船离港",
                   fmt("%.0f s     T  快进", ceil(std::abs(wait))), 35., 53., ice, false);
        } else if (near.type == Target::Ferry && !wet) {
            auto ship = g.nearFerry(g.body.pos);
            if (ship)
                ribbon(Symbol::Anchor, "渡船", fmt("%.1f km/h", ship->speed * 3.6), 35., 53., ice, false);
        } else if (g.system == 2 && g.survey < 3)
            ribbon(Symbol::Eye, "采集光谱", fmt("%d / 3", g.survey), 35., 53., amber, false);
        else if (!g.returned && !g.site() && !g.alpine && g.stage < 5 && goal.type != Target::None &&
                 flat(g.body.pos, initial) < 420. && !wet) {
            ribbon(Symbol::Goal, fmt("制造%s", plans[g.stage].name),
                   goal.type == Target::Station ? "前往制造台" : fmt("工序  %d / 5     K  采集", g.stage + 1),
                   35., 53., amber, false);
        } else if (detail && g.alpine && !g.ski.on)
            ribbon(Symbol::Ski, "雪岭", "G   穿上滑雪板", 35., 53., ice, false);
        if (wet) {
            bool under = s.depth > 1.69;
            if (under || s.air < 35.95 || detail) {
                auto c = s.air > 12. ? ice : alarm;
                haze(106., y, 222., 118.);
                arc(66., y, 30., -pi * .5, 2 * pi, 2.5, fade(white, .37));
                arc(66., y, 30., -pi * .5, 2 * pi * saturate(s.air / 36.), 3.5, c);
                digits(fmt("%.0f", ceil(s.air)), 66., y, 17., white, .5);
                label("氧气  /  秒", 113., y - 11., 14.4, c);
                label(under ? fmt("水下 %.1f m", s.depth - 1.69) : "水面", 113., y + 14., 16., white);
            } else
                ribbon(Symbol::Wave, "水深", fmt("%.1f m", s.depth), 36., y, ice, false);
        } else if (g.ski.on) {
            speedDial(length(g.ski.v) * 3.6, 135., 0., 0, g.ski.brake > .45);
            ribbon(Symbol::Ski, "滑行  " + metres(g.ski.run), "落差  " + metres(g.ski.drop), 36., y, ice,
                   false);
        } else if (detail || g.charge < 65.) {
            haze(98., y, 200., 102.);
            label("生命维持", 35., y - 18., 14., white);
            battery(125., y + 11., g.charge * .01, false);
        }
        if (!g.site() && g.pendingCells() && flat(g.body.pos, initial) < 70.)
            ribbon(Symbol::Bolt, fmt("%d 枚电芯待领取", g.pendingCells()), "昼岸储能站", width - 35., y, ice,
                   true);
        else if (detail && !g.ski.on)
            ribbon(Symbol::Cargo, "材料", fmt("%.1f kg", g.work.store.mass()), width - 35., y, ice, true);
    }
    if (g.system == 1)
        shorePanel(g, ui);
    if (g.mode == Mode::Car) {
        if (near.type == Target::Node)
            controls(std::string("I   扫描") + near.name, height * .5 + 84.);
    } else if (near.type != Target::None &&
               !(near.type == Target::Ship && g.system && (near.pos - g.active().pos).Dot(v.z) < -1.5)) {
        std::string hint = action(g, near);
        if (drone && near.type == Target::Node)
            hint += "    I 扫描";
        double w = measure(hint, 16.) + 60., cx = x - w * .5, cy = height * .5 + 84.;
        tile(cx, cy - 20., w, 40., glass);
        key(drone ? "K" : "E", cx + 10., cy);
        text(hint, cx + 44., cy, 16., white);
    }
    legend(g, ui, height - 37.);
}
} // namespace tide
