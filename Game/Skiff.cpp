#include "World.h"
namespace tide {
void Game::waterTrial() {
    swim = {};
    ski = {};
    vertical = velocity = 0.;
    panSurface = tiltSurface = 0.;
    thirdPerson = false;
    body = {{-13.41, 0., 16.}, -pi * .5, -.19};
    body.pos.y = floorAt(body.pos);
    toastTime = 0.;
}
void Game::boardSkiff(int station) {
    auto* p = work.find(station);
    if (!p || p->order.product != JetPod || p->base < 0 || p->site != site() || mode != Mode::Foot ||
        phase != Phase::Ground || onRock() || site() > 1 || length(body.pos - p->p) > 5.3)
        return;
    if (p->obstructed) {
        say("座位被挡住   /   I 调整安装点");
        return;
    }
    if (waterAt(p->p) > p->p.y + .9) {
        say("驾驶台已淹没   /   I 调整浮力");
        return;
    }
    if (waterAt(p->p) < p->p.y - .55 && floorAt(p->p) > waterAt(p->p) - .36) {
        say("前方水深不足   /   I 移到水边");
        return;
    }
    auto& hull = work.pieces[p->base];
    // At embarkation conserve horizontal momentum. The passenger then
    // follows the moving frame instead of colliding with every attachment.
    V v = (hull.v * hull.mass() + swim.v * PumpDrive::pilotMass) / (hull.mass() + PumpDrive::pilotMass);
    hull.v.x = v.x;
    hull.v.z = v.z;
    swim = {};
    ski = {};
    work.skipper = station;
    mode = Mode::Skiff;
    thirdPerson = true;
    panSurface = tiltSurface = 0.;
    distanceFactor = 1.;
    rideSkiff();
    say(!p->drive.energy ? "B 接入电芯   /   W 前进    A D 转向" : "W S 推进    A D 转向    空格 制动");
}
void Game::rideSkiff() {
    auto* pod = helmPod();
    if (!pod)
        return;
    V f = forward(pod->yaw, pod->pitch);
    V x = right(pod->yaw);
    V up = (x * cos(pod->bank) + x.Cross(f) * sin(pod->bank)).Cross(f);
    body = {pod->p - f * .235 + up * .033, pod->yaw, pod->pitch};
    velocity = pod->v.Dot(forward(pod->yaw));
    vertical = pod->v.y;
    swim.v = pod->v;
    gait = 0.;
}
void Game::leaveSkiff(bool soaked) {
    auto* p = helmPod();
    if (!sailing() || !p)
        return;
    const auto& hull = work.pieces[p->base];
    V spot = body.pos;
    double best = 1.e20;
    // Search outside the joined shape. Prefer an accessible bank, and
    // otherwise transfer the vessel's current velocity to the swimmer.
    for (int j = 0; j < 32; ++j) {
        if (j == 16 && best < 1.e19)
            break;
        V dir = forward(p->yaw + pi * .5 + 2. * pi * j / 16.);
        V q = hull.p + dir * (hull.radius() + .69 + (j >= 16 ? .88 : 0.));
        double floor = floorAt(q);
        if (floor > p->p.y + 1.4)
            continue;
        double h = waterAt(q);
        q.y = std::max(floor, std::min(body.pos.y, h - .47));
        if (!clearSurface(q, body.pos, Mode::Foot))
            continue;
        auto blocked = [&] {
            for (const auto& other : work.pieces) {
                if (other.site != site() || other.onboard())
                    continue;
                double halfY = other.size.y * .5;
                if (q.y > other.p.y + halfY || q.y + 1.76 < other.p.y - halfY)
                    continue;
                if (flat(q, other.p) < .36 + .5 * std::max(other.size.x, other.size.z))
                    return true;
            }
            return !site() && !work.stripped && flat(q, car.pos) < 1.95;
        };
        if (blocked())
            continue;
        double cost = .033 * j + length(q - body.pos) * .17 + (floor < h ? 1.8 : 0.);
        if (cost < best) {
            spot = q;
            best = cost;
        }
    }
    if (best >= 1.e19 && !soaked && !p->obstructed) {
        say("两侧被挡住   /   移至开阔水面");
        return;
    }
    body = {spot, azimuth(p->p - spot), -.095};
    swim = {};
    swim.v = p->v;
    vertical = p->v.y;
    velocity = 0.;
    panSurface = tiltSurface = 0.;
    thirdPerson = false;
    work.skipper = 0;
    mode = Mode::Foot;
    say(soaked ? "座舱进水   /   已脱离底盘" : "E 再登船    I 装配");
}
} // namespace tide
