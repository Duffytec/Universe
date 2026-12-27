#include "World.h"
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <utility>

namespace tide {
void Catalog::read(const std::filesystem::path& data) {
    auto bin = data / "hyg41.bin";
    const auto bytes = std::filesystem::file_size(bin);
    if (bytes == 0 || bytes % sizeof(Star) || bytes > 4000000)
        throw std::runtime_error("Invalid HYG data");
    stars.resize(bytes / sizeof(Star));
    std::ifstream f(bin, std::ios::binary);
    if (!f.read(reinterpret_cast<char*>(stars.data()), bytes))
        throw std::runtime_error("Short HYG data");
    std::ifstream index(data / "hyg41.txt");
    Named n;
    while (index >> n.index && std::getline(index >> std::ws, n.name)) {
        if (n.index >= stars.size())
            throw std::runtime_error("Bad name index");
        if (n.name.size() && n.name.back() == '\r')
            n.name.pop_back();
        names.push_back(n);
    }
    if (names.empty())
        throw std::runtime_error("Missing HYG names");
}
namespace {
double rawHeight(double x, double z) {
    double d = hypot(x, z);
    double h = 4.8 * sin(x * .041 + .3) * cos(z * .058) + 2.8 * sin(z * .034 + .07 * x) +
               .67 * sin(x * .185) * cos(z * .21) + .24 * sin(x * .47 - z * .34);
    double rim = smooth((d - 128.) / 110.) * (18. + 11. * sin(x * .072 + z * .03) + 9. * cos(z * .085));
    return smooth((d - 19.) / 24.) * (h + rim);
}
} // namespace
double groundHeight(double x, double z) {
    // Match the terrain's two triangles per cell, including at sloping probe sites.
    double a = spacing * floor(x / spacing), b = spacing * floor(z / spacing);
    double u = (x - a) / spacing, v = (z - b) / spacing;
    if (u == 0. && v == 0.)
        return rawHeight(x, z);
    double h0 = rawHeight(a + spacing, b), h1 = rawHeight(a, b + spacing);
    return u + v <= 1 ? (1. - u - v) * rawHeight(a, b) + u * h0 + v * h1
                      : (u + v - 1) * rawHeight(a + spacing, b + spacing) + (1. - v) * h0 + (1. - u) * h1;
}
V surveySite(int i) {
    const V location[] = {{-12, 0, 39}, {34, 0, 83}, {76, 0, 9}};
    V p = location[std::clamp(i, 0, 2)];
    p.y = groundHeight(p.x, p.z);
    return p;
}
bool Game::selectRoute(int id) {
    if (system != 0 || (id != 1 && id != 2) || (id == 2 && !returned))
        return false;
    route = id;
    say(route == 2 ? "已设定航线   /   比邻星 b" : "已设定航线   /   回声星域");
    return true;
}
Game::Game() {
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 3; ++i)
            blocks.push_back({{35. + i * 29, 0, -77. + j * 43}, {10, 0, 15}});
    blocks.push_back({fabricator, {1.25, 0, .75}});
    blocks.push_back({{5.27, 0, -32}, {1.25, 0, 3.15}});
    blocks.push_back({pads[0], {2, 0, 3.2}});
    say("港区维护网络在线   /   生命信号  01");
}
const Pilot& Game::active() const {
    switch (mode) {
    case Mode::Car:
        return car;
    case Mode::Drone:
        return drone;
    case Mode::Ship:
        return ship;
    default:
        return body;
    }
}
Pilot& Game::active() {
    return const_cast<Pilot&>(std::as_const(*this).active());
}
V Game::eye() const {
    if (orbit())
        return ship.pos;
    if (mode == Mode::Ship)
        return ship.pos + V(0, 2.6, 0);
    if (mode == Mode::Car)
        return car.pos + V(0, 1.32, 0);
    if (mode == Mode::Drone)
        return drone.pos;
    return body.pos + V(0, 1.7 + .035 * sin(bob), 0);
}
void Game::say(const char* s) {
    message = s;
    toastTime = 3.25;
}
double Game::ratio() const {
    // Reference station follows a circular geodesic. Neglect local planet gravity.
    return system == 1 ? 1. / sqrt(1. - 3. / orbitM) : 1.;
}
Goal Game::goal() const {
    if (phase == Phase::Space) {
        return toGate ? Goal{Target::Gate, gate, "虫洞入口"}
                      : Goal{Target::Land, landing,
                             system == 2 ? "赤原着陆区"
                             : system    ? "夜海着陆区"
                                         : "昼岸着陆区"};
    }
    if (phase != Phase::Ground)
        return {Target::None, {}, phase == Phase::Climbing ? "爬升中" : "着陆中"};
    if (system == 2 && survey < 3)
        return {Target::Survey, surveySite(survey), "光谱探头", survey};
    if (system == 1 && !sampled)
        return {Target::Beacon, beacon, "同步信标"};
    if (stage == 5) {
        if (!system && sampled && !returned)
            return {Target::Station, fabricator, "提交观测记录"};
        return {Target::Ship, pads[system], "登船"};
    }
    auto plan = plans[stage];
    if (metal >= plan.metal && cell >= plan.cell)
        return {Target::Station, fabricator, "制造台"};
    int best = -1;
    double dist = 1e8;
    for (int i = 0; i < int(nodes.size()); i++) {
        auto& n = nodes[i];
        if ((taken >> i & 1) || (n.pos.y > 0 && stage < 2))
            continue;
        if (!(metal < plan.metal && n.metal) && !(cell < plan.cell && n.cell))
            continue;
        double d = length(n.pos - active().pos);
        if (d < dist) {
            dist = d;
            best = i;
        }
    }
    if (best >= 0)
        return {Target::Node, nodes[best].pos, nodes[best].name, best};
    return {Target::Station, fabricator, "制造台"};
}
Goal Game::interact() const {
    Goal result{Target::None, {}, ""};
    const auto p = active().pos;
    double closest = 3.25;
    auto offer = [&](Target type, V pos, const char* name, int id = -1, double extra = 0) {
        double d = length(p - pos) - extra;
        if (d < closest) {
            closest = d;
            result = {type, pos, name, id};
        }
    };
    if (phase != Phase::Ground)
        return result;
    if (!system) {
        for (int i = 0; i < int(nodes.size()); ++i)
            if (!(taken >> i & 1))
                offer(Target::Node, nodes[i].pos, nodes[i].name, i);
        if (mode == Mode::Foot)
            offer(Target::Station, fabricator, "制造台");
    } else if (system == 2) {
        if (survey < 3)
            offer(Target::Survey, surveySite(survey), "采集光谱", survey, 1.);
    } else if (mode == Mode::Foot)
        offer(Target::Beacon, beacon, "同步信标");
    if (stage == 5 && mode == Mode::Foot)
        offer(Target::Ship, pads[system], "登船", -1, 2);
    return result;
}
void Game::board() {
    mode = Mode::Ship;
    phase = Phase::Climbing;
    duration = 0;
    ship = {pads[system], 0, .1};
    toGate = true;
    autoNav = false;
    velocity = 0;
    factory = false;
    say("升空序列启动   /   已锁定虫洞坐标");
}
void Game::dock() {
    mode = Mode::Foot;
    phase = Phase::Ground;
    velocity = vertical = 0;
    charge = 100;
    body = {pads[system] + V(0, 0, 6), system ? pi : 0, system == 1 ? .29 : .035};
    say(system == 2 ? "比邻星 b   /   赤原勘探区"
        : system    ? "夜海   /   地球时钟正在走快"
                    : "昼岸   /   已返回太阳系");
}
void Game::command(Command c) {
    if (factory) {
        if (c == Command::Use) {
            factory = false;
            return;
        }
        if ((c == Command::Build || c == Command::BoostBuild) && stage < 5) {
            const auto& p = plans[stage];
            bool fast = stage == 4 && c == Command::BoostBuild;
            if (metal < p.metal || cell < p.cell + int(fast)) {
                say("材料不足   /   在港区寻找补给箱");
                return;
            }
            metal -= p.metal;
            cell -= p.cell + int(fast);
            boost = fast;
            ++stage;
            if (stage == 1)
                say("道路接管已解锁   /   按 C 连接无人车");
            if (stage == 2)
                say("按 V 放飞无人机   /   可远程拾取");
            if (stage == 3)
                say("骨架已送至泊位");
            if (stage == 4)
                say("密封舱已安装");
            if (stage == 5)
                say("组装完成   /   前往海边泊位");
            factory = stage < 5 && metal >= plans[stage].metal && cell >= plans[stage].cell;
        }
        return;
    }
    if (orbit()) {
        if (c == Command::Pilot) {
            autoNav = !autoNav;
            if (autoNav)
                velocity = std::max(0., velocity);
            say(autoNav ? "已开启自动领航" : "已切换手动飞行");
        }
        if (c == Command::Alternate) {
            toGate = !toGate;
            autoNav = false;
            say(toGate ? "目标   /   虫洞" : "目标   /   着陆区");
        }
        if (c == Command::Recall) {
            autoNav = true;
            velocity = std::max(0., velocity);
            toGate = false;
            say("已请求返航");
        }
        return;
    }
    if (phase != Phase::Ground)
        return;
    if (c == Command::Recall) {
        mode = Mode::Foot;
        velocity = vertical = 0;
        charge = 100;
        body = system ? Pilot{pads[system] + V(0, 0, 6), pi, .15} : Pilot{initial};
        say("应急回收完成   /   物资已保留");
        return;
    }
    if (c == Command::Battery) {
        double& level = mode == Mode::Drone ? droneCharge : charge;
        if (level > 95) {
            say("当前无需充电");
            return;
        }
        if (cell < 1) {
            say("电芯不足   /   昼岸制造台每地球时产出一枚");
            return;
        }
        --cell;
        level = std::min(100., level + 55.);
        say("电芯已接入   /   恢复 55% 电量");
        return;
    }
    if (c == Command::Car || c == Command::Drone) {
        const bool wantCar = c == Command::Car;
        if (mode == (wantCar ? Mode::Car : Mode::Drone)) {
            mode = Mode::Foot;
            velocity = 0;
            say("已断开遥控   /   返回本体");
            return;
        }
        if (wantCar && system) {
            say("接管范围内没有车辆");
            return;
        }
        if (stage < (wantCar ? 1 : 2)) {
            say("请先在制造台解锁");
            return;
        }
        if (!wantCar && droneCharge < 10) {
            say("等待无人机充电");
            return;
        }
        velocity = 0;
        mode = wantCar ? Mode::Car : Mode::Drone;
        if (!wantCar)
            drone = {body.pos + V(0, 3, 0), body.yaw, -.23};
        say(wantCar ? "已连接 07 号无人车   /   C 返回" : "无人机在线   /   空格上升   Ctrl 下降");
        return;
    }
    if (c != Command::Use)
        return;
    auto g = interact();
    switch (g.type) {
    case Target::Node: {
        auto n = nodes[g.id];
        taken |= 1u << g.id;
        metal += n.metal;
        cell = std::min(32, cell + n.cell);
        charge = std::min(100., charge + 12.);
        say("物资已回收");
        break;
    }
    case Target::Station: {
        charge = 100;
        int supply = pendingCells();
        if (supply) {
            cell = std::min(32, cell + supply);
            lastDelivery = int64_t(earth / 3600.);
            say("已领取港区储能站的电芯");
        }
        if (stage < 5)
            factory = true;
        else if (sampled && !returned) {
            returned = true;
            say("新航线已解锁   /   M 星图选择比邻星 b");
        } else if (!supply)
            say("生命维持系统已充满");
        break;
    }
    case Target::Beacon:
        sampled = true;
        charge = 100;
        scanned = earth - proper;
        say("记录已写入   /   返回昼岸提交时差数据");
        break;
    case Target::Survey:
        ++survey;
        charge = 100;
        if (survey == 3) {
            boost = true;
            say("光谱已集齐   /   加力引擎校准完成");
        } else
            say("光谱已采集   /   下一探头已标记");
        break;
    case Target::Ship:
        board();
        break;
    default:
        say("请靠近标记点");
        break;
    }
}
void Game::look(double dx, double dy) {
    if (factory || (phase != Phase::Ground && !orbit()) || (orbit() && autoNav))
        return;
    auto& p = active();
    p.yaw = wrap(p.yaw + dx);
    p.pitch = std::clamp(p.pitch + dy, -1.54, 1.54);
}
void Game::moveGround(V diff) {
    auto& p = active().pos;
    auto valid = [&](V v) {
        if (system == 2) {
            if (std::abs(v.x) > 196 || std::abs(v.z) > 196)
                return false;
            return (mode == Mode::Drone && v.y > 4.) || !inside({pads[2], {2, 0, 3.2}}, v, .4);
        }
        if (mode == Mode::Drone) {
            if (std::abs(v.x) > 145 || std::abs(v.z) > 114)
                return false;
            if (system)
                return true;
        } else if (system) {
            if (std::abs(v.x) > 7.55 || std::abs(v.z) > 21.55)
                return false;
            return !inside({pads[1], {2, 0, 3.2}}, v, .4) && !inside({beacon, {.65, 0, .65}}, v, .4);
        } else if (v.x < -6.4 || v.x > 125 || v.z < -110 || v.z > 89)
            return false;
        if (mode == Mode::Foot) {
            if (v.y < .8)
                for (int i = 0; i < int(nodes.size()); ++i)
                    if (!(taken >> i & 1) && nodes[i].pos.y == 0 && flat(v, nodes[i].pos) < .86)
                        return false;
            if (std::abs(v.x - 7.1) < 1.12 && std::abs(std::remainder(v.z + 101., 8.6)) < 1.94)
                return false;
        }
        for (const auto& b : blocks)
            if (inside(b, v, mode == Mode::Car ? 1.7 : .42) &&
                (mode != Mode::Drone || v.y < (b.half.x > 8 ? 90. : 4.)))
                return false;
        return true;
    };
    V x = p + V(diff.x, 0, 0);
    if (valid(x))
        p = x;
    V z = p + V(0, 0, diff.z);
    if (valid(z))
        p = z;
}
bool hitSphere(V a, V b, V center, double r, double& t) {
    V d = b - a, q = a - center;
    const double A = d.Dot(d), B = q.Dot(d), C = q.Dot(q) - r * r;
    if (C <= 0) {
        t = 0;
        return true;
    }
    const double disc = B * B - A * C;
    if (disc < 0 || A < 1e-20 || B >= 0)
        return false;
    t = C / (-B + sqrt(disc));
    return t >= 0 && t <= 1;
}
void Game::cross(V at, V heading) {
    // Opposed mouth frames share the same outward normal in each local chart.
    V normal = unit(at - gate);
    if (length(normal) < .5)
        normal = -heading;
    system = destination();
    ++trips;
    toGate = false;
    autoNav = false;
    ship.pos = gate + normal * (throat + .2);
    velocity = 0;
    flash = 1;
    ship.yaw = azimuth(normal);
    ship.pitch = asin(std::clamp(normal.y, -1., 1.));
    say(system == 2 ? "穿越完成   /   比邻星" : system ? "穿越完成   /   回声星域" : "穿越完成   /   太阳系");
}
void Game::fly(const Control& in, double dt) {
    if (!orbit()) {
        duration += dt;
        double t = saturate(duration / 6.);
        bool up = phase == Phase::Climbing;
        double h = up ? t : 1. - t;
        ship.pos = pads[system] + V(0, 6000 * h * h * h, 0);
        velocity = (up ? 1. : -1.) * 3. * h * h;
        ship.pitch = up ? .1 + .165 * h : (system == 1 ? .29 : .035) - .31 * h;
        if (!up && system)
            ship.yaw = pi;
        if (t >= 1.) {
            if (up) {
                ship.pos = landing;
                phase = Phase::Space;
                toGate = true;
                velocity = 0;
                ship.pitch = asin(unit(gate - landing).y);
                say("W 加速   /   F 自动飞向虫洞");
            } else
                dock();
        }
        return;
    }
    if (in.move || in.strafe || in.lift || in.turn || in.tilt)
        autoNav = false;
    const double vmax = boost ? 110. : 72.;
    V dest = toGate ? gate : landing;
    // For a manual detour around the planet, direct the return path above the limb.
    if (autoNav && (ship.pos - core).y < radius + 4.) {
        V n = unit(ship.pos - core);
        V tangent = unit(V(0, 1, 0) - n * n.y);
        if (length(tangent) < .5)
            tangent = V(1, 0, 0);
        dest = core + n * (radius + 40) + tangent * 130;
    }
    // A recovery route can start behind the mouth. Follow a tangent around it
    // until the line of sight to the pad clears the capture sphere.
    double avoid;
    if (autoNav && !toGate && hitSphere(ship.pos, dest, gate, throat + .025, avoid)) {
        V n = unit(ship.pos - gate), aim = unit(dest - gate);
        V tangent = unit(aim - n * aim.Dot(n));
        if (length(tangent) < .5)
            tangent = unit(n.Cross(std::abs(n.x) > .9 ? V(0, 1, 0) : V(1, 0, 0)));
        dest = gate + n * (throat + 17) + tangent * 76;
    }
    V d = unit(dest - ship.pos);
    if (autoNav) {
        double s = 1. - exp(-6. * dt);
        ship.yaw = wrap(ship.yaw + wrap(azimuth(d) - ship.yaw) * s);
        ship.pitch += (asin(std::clamp(d.y, -1., 1.)) - ship.pitch) * s;
    }
    V dir = autoNav ? d : forward(ship.yaw, ship.pitch);
    double desired =
        autoNav ? std::min(vmax, 10. + length(dest - ship.pos) * .85) : in.move * vmax * (in.sprint ? 1. : .55);
    velocity += (desired - velocity) * (1 - exp(-dt * 3.2));
    V q = ship.pos + (dir * velocity + right(ship.yaw) * (in.strafe * 20) + V(0, in.lift * 20, 0)) * dt;
    double u;
    if (hitSphere(ship.pos, q, gate, throat, u)) {
        cross(mix(ship.pos, q, u), dir);
        return;
    }
    if (!toGate && hitSphere(ship.pos, q, landing, landingRange, u)) {
        phase = Phase::Descending;
        duration = 0;
        autoNav = false;
        velocity = 0;
        ship.pos = pads[system] + V(0, 6000, 0);
        ship.yaw = system ? pi : 0;
        return;
    }
    if (length(q - core) < radius + 2)
        q = core + unit(q - core) * (radius + 2);
    if (length(q - core) > 4000)
        q = core + unit(q - core) * 4000;
    ship.pos = q;
}
void Game::step(const Control& in, double dt) {
    if (factory)
        return;
    const bool fast = in.wait && mode == Mode::Foot;
    double elapsed = dt * (fast ? 3600. : 1.);
    proper += elapsed;
    earth += elapsed * ratio();
    flash = std::max(0., flash - dt * .86);
    toastTime = std::max(0., toastTime - dt);
    look(in.turn * dt * 1.8, in.tilt * dt * 1.35);
    if (mode == Mode::Ship) {
        fly(in, dt);
        return;
    }
    if (fast)
        return;
    if (!system)
        traffic.update(dt, body.pos, car.pos);
    if (!system && flat(active().pos, {3, 0, -12}) < 55.)
        relay.step(dt);
    charge -= dt * (system ? .28 : .12) * (in.sprint ? 2. : 1.);
    if (charge <= 0) {
        command(Command::Recall);
        say("生命维持耗尽   /   已紧急回收");
        return;
    }
    if (mode != Mode::Drone)
        droneCharge = std::min(100., droneCharge + dt * 3.);
    if (mode == Mode::Car) {
        velocity += (in.move * (in.sprint ? 28. : 17.) - velocity) * (1 - exp(-dt * (in.jump ? 12. : 2.)));
        if (in.jump)
            velocity *= exp(-dt * 15.);
        car.yaw = wrap(car.yaw + dt * in.strafe * (velocity < 0 ? -1. : 1.) * 1.55);
        moveGround(forward(car.yaw) * (velocity * dt));
        return;
    }
    V delta = forward(active().yaw) * in.move + right(active().yaw) * in.strafe;
    if (length(delta) > 1)
        delta = unit(delta);
    if (mode == Mode::Drone) {
        droneCharge = std::max(0., droneCharge - dt * .9);
        if (droneCharge == 0) {
            command(Command::Drone);
            return;
        }
        drone.pos.y = std::clamp(drone.pos.y + in.lift * dt * 9., system == 2 ? -12. : .85, 96.);
        moveGround(delta * (dt * (in.sprint ? 24. : 11.)));
        if (system == 2)
            drone.pos.y = std::max(drone.pos.y, .85 + groundHeight(drone.pos.x, drone.pos.z));
    } else {
        double floor = system == 2 ? groundHeight(body.pos.x, body.pos.z) : 0.;
        if (in.jump && body.pos.y <= floor + .001)
            vertical = 4.9;
        vertical -= dt * 9.81;
        body.pos.y = std::max(floor, body.pos.y + vertical * dt);
        if (body.pos.y <= floor)
            vertical = 0;
        double dist = dt * (in.sprint ? 7.5 : 4.2);
        moveGround(delta * dist);
        if (system == 2)
            body.pos.y = std::max(body.pos.y, groundHeight(body.pos.x, body.pos.z));
        bob += dist * length(delta) * 2.1;
    }
}
} // namespace tide
