#include "Palette.h"
#include "RearLens.h"
#include <cstdio>

namespace tide {
using namespace palette;
namespace {
template <typename... Args> std::string format(const char* pattern, Args... args) {
    char line[128];
    std::snprintf(line, sizeof(line), pattern, args...);
    return line;
}
} // namespace
void Hud::parkingClearance(const Game& g) {
    using S = ParkingSense;
    RearLens lens(g);
    auto zone = parkingScan.scan(g, lens.halfWidth, lens.length, lens.bend);
    int i = zone.closest();
    if (i < 0 && !zone.swing)
        return;
    const double x = 118., y = height * .52;
    const auto car = g.roadSkin();
    const bool coach = car.bus(), truck = car.sealed() || car.model == 5 || car.model == 6;
    const double w = coach ? 15. : truck ? 20. : 18.5, d = coach ? 57. : truck ? 44. : 41.;
    auto tint = [](double gap) { return gap < .54 ? alarm : gap < 1.20 ? amber : ice; };
    haze(x, y, 131., 216., .94);
    haze(x, y, 102., 162., .68);
    // The nose always points up. The arc directly beside the obstacle
    // lights up; its radial offset decreases as clearance is used up.
    for (int level = 0; level < 3; ++level) {
        double reach = 13. + 8. * level;
        auto mark = [&](int index, auto draw) {
            double gap = zone.gap[index];
            int band = gap < .54 ? 0 : gap < 1.2 ? 1 : gap < S::reach ? 2 : 3;
            if (band == level) {
                draw(fade(tint(gap), .18), 8.7);
                draw(tint(gap), 4.1);
            } else if (level == 1)
                draw(fade(white, .24), 1.17);
        };
        for (int sign : {-1, 1}) {
            for (int j = 0; j < 3; ++j) {
                double u = x + (j - 1) * 2. * w / 3., v = y + sign * (d + reach);
                mark((sign < 0 ? S::Nose : S::Tail) + j,
                     [&](Color c, double h) { line(u - w / 3. + 1., v, u + w / 3. - 1., v, h, c); });
            }
            for (int j = 0; j < 4; ++j) {
                double u = x + sign * (w + reach), v = y + (j - 1.5) * d * .5;
                mark((sign < 0 ? S::Left : S::Right) + j,
                     [&](Color c, double h) { line(u, v - d * .25 + 1.4, u, v + d * .25 - 1.4, h, c); });
            }
            for (int q : {-1, 1}) {
                mark((sign < 0 ? S::LF : S::LR) + (q > 0), [&](Color c, double h) {
                    double a = sign < 0 ? (q < 0 ? pi : 1.5 * pi) : (q < 0 ? .5 * pi : 0.);
                    arc(x + q * w, y + sign * d, reach, a + .066, .5 * pi - .132, h, c, 9);
                });
            }
        }
    }
    // A few flat facets replace a second model pass. Shape, front
    // wheels, mirrors and stop lights make front/back unambiguous.
    auto deck = [&](double a, double b, double c, double e, Color fill) {
        Point p{float(x - w * c), float(y + d * a), -1, 0, fill},
            q{float(x + w * c), float(y + d * a), -1, 0, fill};
        Point r{float(x + w * e), float(y + d * b), -1, 0, fill},
            s{float(x - w * e), float(y + d * b), -1, 0, fill};
        points.insert(points.end(), {p, q, r, r, s, p});
    };
    Color shell{.796, .865, .888, 1.}, glazing{.064, .134, .162, 1.}, shadow{.345, .427, .476, 1.};
    double tip = truck ? .88 : .68;
    deck(-1., -.887, tip, .99, shell);
    deck(-.887, .912, .99, .99, shell);
    deck(.912, 1., .99, tip, shadow);
    if (truck) {
        deck(-.91, -.72, .89, .84, glazing);
        deck(-.63, .87, .831, .831, shadow);
        deck(-.584, .81, .757, .757, shell);
        for (int j = -1; j <= 1; ++j)
            line(x + j * w * .44, y - .5 * d, x + j * w * .44, y + .72 * d, 1.22, fade(shadow, .66));
    } else {
        deck(-.57, -.413, .73, .87, glazing);
        deck(-.413, .458, .87, .87, glazing);
        deck(.458, .692, .87, .653, glazing);
        deck(-.217, .34, .699, .677, shell);
        deck(.34, .419, .677, .624, shadow);
    }
    for (int q : {-1, 1}) {
        auto xx = x + q * (w + 1.4);
        auto a = g.wheelAngle;
        line(xx - 5. * sin(a), y - d * .604 + 5. * cos(a), xx + 5. * sin(a), y - d * .604 - 5. * cos(a), 2.8,
             shadow);
        line(x + q * w * .94, y - d * .434, x + q * w * 1.263, y - d * .352, 2.66, shell);
        line(x + q * w * .93, y + d * .88, x + q * w * .62, y + d * .945, 2.51, alarm);
        line(x + q * w * .88, y - d * .862, x + q * w * .58, y - d * .951, 2.49, white);
        line(x + q * 5., y - d - 3., x, y - d - 7., 1.8, ice);
    }
    if (zone.swing) {
        label(zone.swing < 0 ? "左前外摆" : "右前外摆", x, y - d - 47., 15., alarm, .5);
        int q = zone.swing;
        line(x + q * (w + 22.), y - d - 14., x + q * (w + 30.), y - d - 6., 2.1, alarm);
        line(x + q * (w + 30.), y - d - 6., x + q * (w + 30.), y - d - 14., 2.1, alarm);
        line(x + q * (w + 30.), y - d - 6., x + q * (w + 22.), y - d - 6., 2.1, alarm);
    }
    if (i >= 0 && (i < S::Tail || (i >= S::Left && i < S::LR))) {
        auto c = tint(zone.gap[i]);
        auto side = i < S::Tail         ? "前方"
                    : i <= S::Left + 3  ? "左侧"
                    : i <= S::Right + 3 ? "右侧"
                    : i == S::LF        ? "左前"
                                        : "右前";
        auto gap = format("%s   %.1f m", side, zone.gap[i]);
        label(gap, x, y + d + 47., 15., c, .5);
    }
}
void Hud::drawField(const Game& g, const View& v, const Display& ui, const Stats& stats) {
    const auto& k = g.kit;
    const bool parking = RearLens::live(g);
    const auto& info = stats.sensor;
    const bool cloud = k.mode == FieldKit::Cloud, points = k.lidar(), depth = k.mode == FieldKit::Depth;
    constexpr const char* channels[]{"", "激光扫描", "三维点云", "光学相机", "微光相机", "深度相机"};
    constexpr const char* mounts[]{"跟随视角", "前向", "后向", "俯视"};
    double cx = width * .5, cy = height * .5;
    const auto accent = k.hold ? amber : ice;
    const double left = 43., bottom = height - 44.;
    // Four short registration marks leave the silhouette and both roadsides open.
    for (double i : {-1., 1.})
        for (double j : {-1., 1.}) {
            double x = cx + i * (cx - 24.), y = cy + j * (cy - 24.);
            line(x, y, x - i * 13., y, 1.3, fade(white, .83));
            line(x, y, x, y - j * 13., 1.3, fade(white, .83));
        }
    haze(81, 38, 217, 87, .77);
    if (!parking || std::abs(k.zoom - 1.) > .01)
        haze(width - 88, 44, 204, 89, .72);
    dot(left + 3., 45., 3.4, accent);
    label(k.rotary     ? "连续环扫"
          : k.path     ? "移动测绘"
          : k.panorama ? "环扫点云"
                       : channels[k.mode],
          left + 17., 44., 18., white);
    if (k.panorama || k.rotary)
        label(format("%d°", k.rotary ? std::min(4, info.keyframes) * 90 : info.panels * 90), left + 110., 45.,
              15., accent);
    else
        label(parking                              ? "倒车"
              : k.hold                             ? "已定格"
              : g.airborneCamera() && k.mount == 0 ? (g.flyingCamera() ? "手飞" : "跟拍")
                                                   : mounts[k.mount],
              left + 110., 45., 14., accent);
    if (k.rotary) {
        if (k.hold || info.rotationHz <= 0.)
            label(k.hold ? "已定格" : "扫描中", width - left, 42., 17., white, 1.);
        else
            label(format("%.1f Hz", info.rotationHz), width - left, 42., 18., white, 1.);
        label(format("%d  x  %d", info.beams, info.rings), width - left, 65., 13., accent, 1.);
    } else if (k.path) {
        label(format("%.1f m", info.travel), width - left, 42., 18., white, 1.);
        label(format("%d  帧", info.keyframes), width - left, 65., 13., accent, 1.);
    } else if (points) {
        label(format("%d  x  %d", info.beams, info.rings), width - left, 42., 17., white, 1.);
        label("248 m", width - left, 65., 13., muted, 1.);
    } else if (!parking || std::abs(k.zoom - 1.) > .01) {
        label(format("%.1fx", k.zoom), width - left, 42., 21., white, 1.);
        label(format("水平视角  %.1f°", atan(v.sx) * 360. / pi), width - left, 68., 13., accent, 1.);
    }
    if (parking) {
        parkingClearance(g);
        if (info.metres > 0.) {
            auto text = format("%.2f m", info.metres);
            auto color = info.metres < 1. ? alarm : info.metres < 2.5 ? amber : white;
            haze(cx, 57., 284., 132., .89);
            icon(Symbol::Risk, cx - 63., 51., 10., color);
            label(text, cx - 37., 50., 24., color);
        }
        const double leftMark = cx - 112.;
        haze(cx, bottom, 382., 91., .66);
        for (int i = 0; i < 4; ++i) {
            double x = leftMark + 64. * i;
            auto c = i == 0 ? alarm : i == 1 ? amber : ice;
            line(x, bottom, x + 13., bottom, 2.8, c);
            label(i == 0 ? "0.5" : i == 1 ? "1" : i == 2 ? "2" : "4 m", x + 20., bottom - .5, 14., white);
        }
    } else if (!cloud) {
        // Compass rotates with the lens rather than with the chassis.
        double head = azimuth(v.z) * 180. / pi;
        for (int i = int(std::floor(head / 5.)) - 7; i <= int(std::floor(head / 5.)) + 7; ++i) {
            double x = cx + (i * 5 - head) * 5.5;
            double alpha = 1. - smooth(std::abs(x - cx) / 196.);
            bool labelMark = i % 3 == 0;
            line(x, 31, x, labelMark ? 40. : 35., 1., fade(white, alpha));
            if (labelMark) {
                int h = (i * 5 + 360) % 360;
                auto name = h == 0 ? "N" : h == 90 ? "E" : h == 180 ? "S" : h == 270 ? "W" : format("%03d", h);
                label(name, x, 51, 12., fade(white, alpha), .5);
            }
        }
        diamond(cx, 25., 3.2, accent);
        for (int pass = 0; pass < 2; ++pass) {
            auto c = pass ? white : fade(night, .8);
            for (double t : {1., -1.}) {
                line(cx + 7 * t, cy, cx + 18 * t, cy, pass ? 1.3 : 3., c);
                line(cx, cy + 7 * t, cx, cy + 18 * t, pass ? 1.3 : 3., c);
            }
            dot(cx, cy, pass ? 1.28 : 2.28, c);
        }
        if (info.metres > 0.) {
            auto range = format("%.1f m", info.metres);
            double w = measure(range, 14.) + 17.;
            tile(cx - w * .5, cy + 26., w, 23., fade(night, .67));
            text(range, cx, cy + 37., 14., white, .5);
        }
    }
    if (k.path) {
        if (!k.trueColour) {
            Color bands[] = {{.08, .39, .82, 1.}, {.21, .99, .82, 1.}, {1., .81, .27, 1.}, {1., .30, .16, 1.}};
            constexpr int metres[]{0, 3, 10, 25};
            double x = width - 48.;
            label("高度", x + 3., cy - 91., 13., muted, 1.);
            for (int i = 0; i < 4; ++i) {
                double y = cy + 64. - i * 43.;
                if (i < 3)
                    shadeEdge(x, y - 43., 3., 43., bands[i + 1], bands[i], true);
                label(format(i == 3 ? "%d+" : "%d", metres[i]), x - 8., y, 12.5, white, 1.);
                line(x, y, x + 6., y, 1., white);
            }
            label("m", x, cy + 85., 12., muted, .5);
        }
        auto project = [&](int i) {
            const auto& p = info.route[i];
            return V{p.x * width, p.y * height, p.z};
        };
        auto inside = [&](V p) {
            return p.z > .18 && p.x > 22. && p.x < width - 60. && p.y > 82. && p.y < height - 92.;
        };
        // Outline the driver's own footprint in the blind cone. The
        // transparent sides distinguish this reference from a return.
        auto outline = [&]() {
            auto& box = info.body;
            if (box[0].z <= .18 || k.hold)
                return false;
            auto at = [&](double lateral, double along, double lift) {
                auto p = box[0] + box[1] * lateral + box[3] * along + box[2] * lift;
                return V{width * (1. + p.x / std::max(.18, p.z)) * .5,
                         height * (1. + p.y / std::max(.18, p.z)) * .5, p.z};
            };
            V centre = at(0., 0., .48);
            if (!inside(centre))
                return false;
            V hull[8], cap[8];
            // Keep the long, straight profile of a bus or van.
            const bool tall = g.roadSeat() && (g.roadSkin().bus() || g.coach == 5 || g.coach == 6);
            for (int i = 0; i < 8; ++i) {
                constexpr double x[] = {-.78, .78, 1., 1., .84, -.84, -1., -1.};
                constexpr double z[] = {1., 1., .87, -.876, -1., -1., -.876, .87};
                hull[i] = at(x[i], z[i], .16);
                cap[i] = at(x[i] * (tall ? .91 : .784), z[i] * (tall ? .86 : .493) - .061, 1.);
                if (!inside(hull[i]) || !inside(cap[i]))
                    return false;
            }
            auto draw = [&](V a, V b, double thickness, Color c) { line(a.x, a.y, b.x, b.y, thickness, c); };
            auto vertex = [&](V p, Color c) { this->points.emplace_back(p.x, p.y, -1.f, 0.f, c); };
            auto roof = at(0., -.061, 1.);
            for (int i = 0; i < 8; ++i) {
                int j = (i + 1) & 7;
                for (auto p : {hull[i], hull[j], centre})
                    vertex(p, fade(night, .73));
                for (auto p : {cap[i], cap[j], roof})
                    vertex(p, fade(ice, .29));
            }
            for (int i = 0; i < 8; ++i) {
                int j = (i + 1) & 7;
                draw(hull[i], hull[j], 3.4, fade(night, .86));
                draw(hull[i], hull[j], i == 0 ? 2.3 : 1.33, i == 0 ? white : i == 4 ? amber : ice);
                draw(cap[i], cap[j], 1., fade(white, .81));
                if (i == 1 || i == 2 || i == 5 || i == 6)
                    draw(cap[i], hull[i], 1., fade(ice, .82));
            }
            double mark = tall ? .5 : .311;
            for (double side : {-1., 1.})
                draw(at(.45 * side, -.16, 1.), at(0., mark, 1.), 2., white);
            return true;
        };
        bool chassis = outline();
        for (int i = 0; i < info.keyframes; ++i) {
            if (chassis)
                break;
            V a = project(i);
            if (!inside(a))
                continue;
            V b = project(i + 1);
            bool here = i + 1 == info.keyframes;
            if (inside(b)) {
                line(a.x, a.y, b.x, b.y, here ? 3.6 : 2.8, fade(night, .75));
                line(a.x, a.y, b.x, b.y, here ? 1.9 : 1.5, here ? white : amber);
            }
            dot(a.x, a.y, here ? 5.4 : 3.2, night);
            dot(a.x, a.y, here ? 3.2 : 1.7, here ? white : amber);
            if (here)
                circle(a.x, a.y, 7.6, white, 1.25);
        }
    } else if (points || depth) {
        constexpr Color scan[]{
            {1., .39, .15, 1.}, {1., .83, .3, 1.}, {.19, 1., .78, 1.}, {.12, .73, 1., 1.}, {.48, .51, 1., 1.}};
        constexpr Color field[]{{1., .95, .71, 1.},
                                {1., .53, .24, 1.},
                                {.87, .19, .32, 1.},
                                {.38, .175, .54, 1.},
                                {.073, .25, .49, 1.}};
        auto colors = depth ? field : scan;
        constexpr int laser[]{1, 5, 15, 36, 94}, optic[]{1, 5, 13, 30, 67};
        auto steps = depth ? optic : laser;
        const double x = width - 48.;
        if (!cloud)
            haze(width - 43., cy, 94., 199., .68);
        for (int i = 0; i < 5; ++i) {
            double y = cy + 88. - i * 44.;
            if (i != 4)
                shadeEdge(x, y - 44., 3., 44., colors[i + 1], colors[i], true);
            label(format(i == 4 ? "%d+" : "%d", steps[i]), x - 9., y, 12.5, white, 1.);
            line(x, y, x + 6., y, 1., white);
        }
        label("m", x + 2., cy + 109., 11., muted, .5);
    }
    if (cloud && k.hold) {
        auto project = [&](int i) {
            return V{info.pins[i].x * width, info.pins[i].y * height, info.pins[i].z};
        };
        auto inside = [&](V p) {
            return p.z > .18 && p.x > 16. && p.x < width - 16. && p.y > 71. && p.y < height - 72.;
        };
        if (info.marks == 2) {
            V a = project(0), b = project(1);
            if (inside(a) && inside(b)) {
                line(a.x, a.y, b.x, b.y, 4.6, fade(night, .87));
                line(a.x, a.y, b.x, b.y, 1.86, white);
            }
            haze(cx, 56., 237., 89., .84);
            label(format("%.2f m", info.distance), cx, 43., 24., white, .5);
            label(format("高差   %+.2f m", info.rise), cx, 68., 14., accent, .5);
        }
        for (int i = 0; i < info.marks; ++i) {
            V a = project(i);
            if (!inside(a))
                continue;
            auto color = i ? ice : amber;
            dot(a.x, a.y, 8.2, night);
            circle(a.x, a.y, 6.5, color, 2.2);
            dot(a.x, a.y, 2., white);
            label(i ? "B" : "A", a.x + 12., a.y - 10., 15., color);
        }
        if (info.picked && (stats.vehicle || g.mode != Mode::Foot)) {
            auto key = info.marks == 2 ? "B" : "A";
            double range = flat(g.active().pos, info.point);
            bool onRoad = g.roadSeat() && !g.alpine && ui.roadMode(g);
            double minRange = onRoad ? 8. : 3.;
            auto action = stats.vehicle           ? format("F    接管 %s", stats.vehicle.unit.skin.name())
                          : range < minRange      ? format("请选择 %.0f 米外的回波", minRange)
                          : g.mode == Mode::Drone ? format("J    飞至 %s 上空", key)
                          : g.sailing()           ? format("J    航向 %s", key)
                                                  : format("J    导航至 %s 附近", key);
            if (ScoutPilot::canTrack(g, stats.vehicle))
                action += "     J    跟拍";
            if (!stats.vehicle && range >= minRange)
                action += format("    %.1f m", range);
            double w = measure(action, 15.) + 32.;
            tile(cx - .5 * w, bottom - 103., w, 29., fade(night, .87));
            text(action, cx, bottom - 89., 15., stats.vehicle ? amber : ice, .5);
        }
        if (info.missed)
            label("这里没有回波", cx, height - 100., 15., amber, .5);
    }
    haze(165., height, 412., 119., .78);
    haze(width - 79., height - 40., 251., 115., .76);
    const bool autoDrive = ui.driver.engaged() || ui.scout.current(g);
    if (g.mode != Mode::Foot) {
        double speed = g.mode == Mode::Drone ? length(g.quad.velocity)
                       : g.sailing()         ? length(g.helmPod()->v)
                                             : std::hypot(g.velocity, g.motion.lateral);
        label(k.hold                ? "已暂停"
              : ui.driver.pacing()  ? format("手动转向    定速 %d", ui.driver.setKph)
              : g.flyingCamera()    ? (autoDrive ? "手飞    汽车自动" : "手飞    汽车制动")
              : g.airborneCamera()  ? (autoDrive ? "跟拍    汽车自动" : "跟拍    手动驾车")
              : ui.scout.tracking() ? "跟车航拍   J   接管"
              : !autoDrive && ScoutPilot::canTrack(g, stats.vehicle) ? "O   接管    J   跟拍"
              : autoDrive                                            ? "自动驾驶   J   接管"
                                                                     : "手动驾驶   J   自动",
              width - left, bottom - 35., 14., autoDrive ? ice : white, 1.);
        label(g.mode == Mode::Drone ? format("%.1f  m/s", speed) : format("%.0f  km/h", speed * 3.6),
              width - left, bottom - 3., 23., white, 1.);
    } else if (!cloud) {
        label(format("%.1f m", v.pos.y - g.floorAt(v.pos)), width - left, bottom, 18., white, 1.);
        label("离地高度", width - left, bottom - 25., 13., accent, 1.);
    }
    auto hint = [&](double x, const char* button, const char* call) {
        double w = std::max(22., measure(button, 13.) + 12.);
        tile(x, bottom - 11., w, 22., fade(night, .77));
        text(button, x + .5 * w, bottom, 13., accent, .5);
        label(call, x + w + 9., bottom, 14., white);
        return x + w + measure(call, 14.) + 32.;
    };
    auto x = hint(left, points ? "5" : "6",
                  k.path                       ? (k.trueColour ? "高度" : "原色")
                  : points                     ? (cloud ? "返回" : "点云")
                  : depth                      ? "返回"
                  : k.mode == FieldKit::Colour ? "微光"
                                               : "深度");
    if (!k.panorama)
        x = cloud ? hint(x, "9", k.hold ? "继续" : "定格") : hint(x, "7", parking ? "返回" : "机位");
    if (k.path) {
        x = hint(x, "4", k.rotary ? "定格环扫" : "连续环扫");
        if (width > 1060)
            x = hint(x, "7", k.rotary ? "测绘" : "机位");
    } else if (points) {
        x = hint(x, "4", k.panorama ? "实时" : "环扫");
        if (!k.panorama && !k.hold)
            x = hint(x, "3", "测绘");
    }
    x = hint(x, "8", "采集");
    label(k.hold    ? "点选测距    拖动旋转    右键清除"
          : k.path  ? "滚轮缩放    3  返回"
          : parking ? "滚轮变焦"
          : cloud   ? "鼠标旋转    滚轮缩放"
                    : "滚轮变焦    Esc 返回",
          x, bottom, 13.5, muted);
    if (!parking && !cloud && !autoDrive && stats.vehicle && g.canTransfer() && g.toastTime <= 0. &&
        info.status == Reading::Idle) {
        auto& a = stats.vehicle;
        auto hint =
            format("%s    %s     %.0f m", g.mode == Mode::Drone ? "O" : "F", a.unit.skin.name(), a.distance);
        double w = measure(hint, 14.) + 26.;
        tile(cx - .5 * w, bottom - 20., w, 28., fade(night, .74));
        text(hint, cx, bottom - 6., 14., ice, .5);
    }
    if (info.status != Reading::Idle || (g.toastTime > 0. && !g.message.empty())) {
        auto message = info.status == Reading::Writing  ? "正在保存"
                       : info.status == Reading::Saved  ? "采集已保存到本机"
                       : info.status == Reading::Failed ? "保存失败，请检查磁盘"
                                                        : g.message;
        double w = measure(message, 15.) + 34.;
        tile(cx - .5 * w, bottom - 66., w, 31., fade(night, .83));
        text(message, cx, bottom - 51., 15., info.status == Reading::Failed ? alarm : white, .5);
    }
}
} // namespace tide
