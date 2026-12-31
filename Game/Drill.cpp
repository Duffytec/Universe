#include "Palette.h"
#include <cstdio>

namespace tide {
using namespace palette;

void Drill::begin(Exercise e, const Game& g, RoadPlan& route) {
    *this = {};
    if (e < Exercise::RelayDrive || e > Exercise::SpotPark)
        return;
    kind = e;
    if (e == Exercise::TimeTrial) {
        route = harbourLane(g.car.pos);
        const double length = route.lengths.back();
        // The seam of a convoy plan is opposite its initial position. Keep
        // timing independent of later detours, route changes or cancellation.
        auto at = [&](double s) { return route.sample(std::fmod(s + length * .5, length)); };
        const double offsets[] = {51., 106., 158., 192., 253., length * .5};
        for (int j = 0; j < 12; ++j) {
            double s = offsets[j % 6] + (j / 6) * length * .5;
            gates[j] = {at(s), unit(at(s + 1.2) - at(s - 1.2))};
        }
        last = g.car.pos;
        vehicle = g.roadSkin().key;
    } else if (e == Exercise::BusStop) {
        target = g.car.pos + forward(g.car.yaw) * 96.;
        vehicle = g.roadSkin().key;
        pinned = true;
    }
}

void Drill::update(const Game& g, const Display& ui, double dt) {
    if (done) {
        since += dt;
        return;
    }
    const bool driving = g.roadSeat();
    const auto key = driving ? g.roadSkin().key : MotorID{};
    if (kind == Exercise::TimeTrial) {
        const V p = g.car.pos;
        if (!driving || key != vehicle || flat(last, p) > 12.) {
            now = progress = 0.;
            assisted = false;
            stage = 0;
            last = p;
            vehicle = key;
            // Require a real start line crossing after changing cars.
            pinned = true;
            return;
        }
        if (now > 0. || std::abs(g.velocity) > .1)
            now += dt;
        if (ui.driver.engaged() || ui.scout.engaged())
            assisted = true;
        const auto& gate = gates[pinned ? gates.size() - 1 : stage];
        double a = (last - gate.p).Dot(gate.axis), b = (p - gate.p).Dot(gate.axis);
        if (a < 0. && b >= 0. && flat(gate.p, last + (p - last) * (a / (a - b))) < 8.1) {
            double remainder = dt * b / (b - a);
            if (!pinned)
                marks[stage] = now - remainder;
            if (pinned || ++stage == int(gates.size())) {
                if (!pinned) {
                    ++laps;
                    previous = now - remainder;
                    previousAssisted = assisted;
                    if (!assisted && (best == 0. || previous < best)) {
                        best = previous;
                        record = marks;
                    }
                }
                pinned = false;
                stage = 0;
                now = remainder;
                assisted = ui.driver.engaged() || ui.scout.engaged();
            }
        }
        last = p;
    } else if (kind == Exercise::RelayDrive) {
        if (key != vehicle) {
            vehicle = key;
            progress = 0.;
        } else if (driving && key != first && key.source != MotorSource::Personal) {
            const auto d = flat(g.car.pos, last);
            if (d < 12.)
                progress += d;
            if (progress >= 20.) {
                if (++stage == 2)
                    done = true;
                else {
                    first = key;
                    progress = 0.;
                }
            }
        }
        last = g.car.pos;
    } else if (kind == Exercise::CameraRun) {
        if (ui.scout.tracking()) {
            const auto& subject = ui.scout.subject.unit;
            if (subject.skin.key != vehicle) {
                vehicle = subject.skin.key;
                stage = 0;
                progress = 0.;
            }
            const V delta = subject.centre() - g.drone.pos;
            V lens = g.quad.optics(g.drone.pitch).turn({0., 0., -1.});
            if (!stage && delta.Dot(lens) > .98481 * length(delta))
                progress += dt;
            if (progress >= 10.)
                stage = 1;
        }
        done = stage && driving && key == vehicle;
    } else if (pinned) {
        const bool rightCar = driving && (kind != Exercise::BusStop || key == vehicle);
        bool stopped = std::hypot(g.velocity, g.motion.lateral) < .55;
        if (rightCar && flat(g.car.pos, target) < 3.5 && stopped)
            progress += dt;
        else
            progress = 0.;
        done = progress >= .65;
    }
}
namespace {
template <class... Args> std::string format(const char* pattern, Args... args) {
    char line[150];
    std::snprintf(line, sizeof(line), pattern, args...);
    return line;
}
std::string timer(double seconds) {
    int t = int(std::min(59999., seconds) * 100.);
    return format("%02d:%02d.%02d", t / 6000, t / 100 % 60, t % 100);
}
} // namespace
void Hud::drawDrill(const Game& g, const View& v, const Display& u) {
    auto& run = u.drill;
    if (run.since > 5. || g.mode == Mode::Ship || (g.sensing() && run.kind != Exercise::SpotPark))
        return;
    const bool lap = run.kind == Exercise::TimeTrial;
    const double x = 37., y = u.perf                                            ? 214.
                              : g.roadSeat() && u.road.active() && !g.sensing() ? 135.
                              : g.sensing() || g.mode == Mode::Drone            ? 119.
                                                                                : 49.;
    const auto& item = activity(run.kind);
    if (run.done) {
        ribbon(Symbol::Goal, std::string(item.name) + "    完成", "Home  重试    F6  返回", x, y, ice, false);
        return;
    }
    std::string label1, label2;
    bool show = false;
    V target;
    double fraction = 0.;
    if (lap) {
        const auto& gate = run.gates[run.pinned ? run.gates.size() - 1 : run.stage];
        target = gate.p;
        show = g.roadSeat();
        label1 = run.pinned ? "返回起点" : timer(run.now);
        if (!run.pinned)
            label1 += run.assisted ? "    辅助" : "    手动";
        label2 =
            format("路标    %02d  /  12     %.0f m", run.pinned ? 12 : run.stage + 1, flat(g.car.pos, target));
        fraction = run.stage / 12.;
    } else if (run.kind == Exercise::CameraRun) {
        label1 = run.stage ? "跟拍完成" : format("航拍    %.1f  /  10 s", run.progress);
        label2 = run.stage            ? (u.scout.tracking() ? "O   接管拍摄车辆" : "接管刚才拍摄的车辆")
                 : u.scout.tracking() ? "移动鼠标环绕车辆"
                                      : "瞄准车辆    J 跟拍";
        fraction = run.progress * .1;
    } else if (run.kind == Exercise::RelayDrive) {
        label1 = format("换乘    %d  /  2", run.stage);
        label2 = !g.roadSeat() || g.roadSkin().key.source == MotorSource::Personal ? "瞄准车辆    F 接管"
                 : run.stage && g.roadSkin().key == run.first
                     ? "瞄准另一辆车    F 换乘"
                     : format("继续行驶    %.0f m", ceil(20. - run.progress));
        fraction = .5 * run.stage + run.progress * .025;
    } else if (!run.pinned) {
        label1 = item.name;
        label2 = g.sensing() && g.kit.hold ? (g.kit.click ? "J   驶向选定的点" : "点选前方 8 米外的路面")
                 : u.driver.queued         ? "正在选路"
                                           : "4   环扫路面";
    } else {
        target = run.target;
        show = g.roadSeat() && !g.sensing();
        double distance = flat(g.car.pos, target);
        label1 = format("停靠    %.1f m", distance);
        label2 = run.kind == Exercise::BusStop && (!show || run.vehicle != g.roadSkin().key) ? "回到原来的巴士"
                 : distance < 3.5                                                            ? "保持停车"
                 : u.driver.engaged() ? "WASD 或刹车接管"
                                      : "空格   刹车     J   自动";
        fraction = run.progress / .65;
    }
    const auto icon = lap                                ? Symbol::Time
                      : run.kind == Exercise::CameraRun  ? Symbol::Eye
                      : run.kind == Exercise::RelayDrive ? Symbol::Wheel
                                                         : Symbol::Goal;
    ribbon(icon, label1, label2, x, y, ice, false);
    if (fraction > .001 || lap) {
        tile(x, y + 32., 157., 2., fade(white, .26));
        tile(x, y + 32., 157. * saturate(fraction), 2., ice);
    }
    if (lap && run.laps) {
        auto summary =
            run.now < 6. || !run.best
                ? std::string(run.previousAssisted ? "上圈辅助    " : "上一圈    ") + timer(run.previous)
                : "最快    " + timer(run.best);
        haze(x + 62., y + 54., 211., 46.);
        if (run.best > 0. && !run.assisted && run.stage > 0 && run.now - run.marks[run.stage - 1] < 3.) {
            double diff = run.marks[run.stage - 1] - run.record[run.stage - 1];
            label(format("与最快圈    %+.2f s", diff), x, y + 54., 15., diff <= 0. ? ice : amber);
        } else
            label(summary, x, y + 54., 15., white);
    }
    if (u.expanded() && lap && !run.laps)
        label("Home   从起点重试", x, y + 54., 14., white);
    if (!show)
        return;
    double u1, v1;
    const double gap = flat(target, g.car.pos);
    auto accent = lap && (run.stage == 11 || run.pinned) ? Color{.54f, 1.f, .52f, 1.f} : ice;
    if (v.project(target + V{0., 2.4, 0.}, u1, v1) && std::abs(u1) < .81 && std::abs(v1) < .95 && gap > 4.) {
        const double px = .5 * width * (1. + u1), py = .5 * height * (1. - std::clamp(v1, -.69, .71));
        const double d = std::clamp(682. / gap, 10., 23.);
        for (int i : {-1, 1}) {
            line(px + d * i, py - d * .39, px, py + d * .21, 5., night);
            line(px + d * i, py - d * .39, px, py + d * .21, 2.8, accent);
        }
    } else if (gap > 4.) {
        double side = (target - g.car.pos).Dot(v.x) > 0. ? 1. : -1.;
        double px = width * (.5 + side * .46), py = height * .46;
        haze(px, py, 66., 68.);
        for (int sign : {-1, 1})
            line(px - side * 7., py + sign * 10., px + side * 3., py, 2.7, accent);
    }
    // World-aligned stripes use the existing text batch. No scene meshes or
    // collision bodies are created, and no arrows remain outside practice.
    if (gap < .01 || gap > 110.)
        return;
    V across = lap ? right(azimuth(run.gates[run.pinned ? 11 : run.stage].axis)) : right(g.car.yaw);
    double r = lap ? 4.7 : 3.35;
    for (int i = 0; i < 13; i += 2) {
        V p = target + across * ((2. * i / 13. - 1.) * r);
        V q = p + across * (2. * r / 13.);
        p.y = target.y + .055;
        q.y = p.y;
        double ax, ay, bx, by;
        if (v.project(p, ax, ay) && v.project(q, bx, by) && std::abs(ax) < .94 && std::abs(ay) < .74 &&
            std::abs(bx) < .94 && std::abs(by) < .74) {
            line(width * .5 * (1. + ax), height * .5 * (1. - ay), width * .5 * (1. + bx),
                 height * .5 * (1. - by), std::clamp(75. / gap, 1.5, 5.), fade(accent, .77));
        }
    }
}
} // namespace tide
