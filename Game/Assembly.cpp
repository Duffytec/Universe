#include "World.h"
#include <cstdio>

namespace tide {
void snap(Piece& p, const Piece* parent, int system) {
    if (p.order.socket == Hull) {
        p.site = system;
        p.p = pads[system] + V(0, 3.02 + p.size.y * .5, .86);
        p.yaw = p.order.yaw;
        return;
    }
    if (!parent)
        return;
    p.yaw = wrap(parent->yaw + p.order.yaw);
    p.pitch = parent->pitch;
    p.bank = parent->bank;
    p.v = parent->v;
    V f = forward(parent->yaw, parent->pitch), x = right(parent->yaw);
    V u = x.Cross(f);
    V side = x * cos(parent->bank) + u * sin(parent->bank);
    V above = side.Cross(f);
    V r = (p.size + parent->size) * .5;
    double cs = std::abs(cos(p.order.yaw)), sn = std::abs(sin(p.order.yaw));
    r.x = .5 * (parent->size.x + cs * p.size.x + sn * p.size.z);
    r.z = .5 * (parent->size.z + cs * p.size.z + sn * p.size.x);
    V delta = p.order.socket == Port        ? -side * r.x
              : p.order.socket == Starboard ? side * r.x
              : p.order.socket == Nose      ? f * r.z
                                            : above * r.y;
    if (parent->rover() && p.order.socket == Roof)
        delta -= above * .53;
    p.p = parent->p + delta;
}
const Piece* Game::closestPart(bool rootsOnly, bool roversOnly, double distance) const {
    const Piece* best = nullptr;
    for (auto& p : work.pieces) {
        if ((rootsOnly && !p.root()) || (roversOnly && (!p.rover() || p.order.socket != Loose)))
            continue;
        if (p.site != site())
            continue;
        V ray = p.p - eye();
        double d = length(ray) - .5 * length(p.size);
        if (d > distance)
            continue;
        if (!roversOnly)
            d += 1.5 * (1. - unit(ray).Dot(forward(active().yaw, active().pitch)));
        if (d <= distance) {
            best = &p;
            distance = d;
        }
    }
    return best;
}
const char* Game::prepare(const Order& a, Piece& p) const {
    bool moving = p.id != 0;
    if (phase != Phase::Ground || mode != Mode::Foot)
        return "请切换到步行";
    if (!moving && work.pieces.size() >= maxObjects)
        return "先回收闲置部件";
    auto r = work.recipe(a);
    if (r.name.empty() || !(a.yaw >= -pi && a.yaw <= pi))
        return "设计无效";
    if (!(r.bill.mass() >= 1.e-7 && r.bill.mass() <= 500000. && length(r.size) <= 12. &&
          length(r.size) >= .015))
        return "请调整尺寸至 15 mm 至 12 m";
    if (!moving && !work.store.can(r.bill))
        return "元素不足";
    auto available = [&](int parent, Socket socket) {
        for (auto& other : work.pieces)
            if (other.id != p.id && other.order.parent == parent && other.order.socket == socket)
                return false;
        return true;
    };
    p.order = a;
    p.site = site();
    p.size = r.size;
    p.kg = r.bill.mass();
    p.displaced = r.displacement;
    p.v = V{};
    p.pitch = p.bank = p.wet = p.rest = 0.;
    p.yaw = wrap(body.yaw + a.yaw);
    if (a.socket == Hull) {
        if (alpine || stage != 5 || flat(pad(), body.pos) > 11.)
            return "靠近飞船再装载";
        if (!available(0, Hull))
            return "飞船货架已占用";
        if (r.size.x > 3.8 || r.size.z > 4.6 || r.size.y > 2.3 || p.kg > 6200.)
            return "超出货架尺寸或承重";
        snap(p, nullptr, system);
        p.p += pad() - pads[system];
    } else if (a.socket >= Roof) {
        auto* q = work.find(a.parent);
        if (!q || q->id == p.id || q->site != site() || !q->root() || length(body.pos - q->p) > 10.)
            return "靠近需要装配的底座";
        if (!available(q->id, a.socket))
            return "此安装点已占用";
        if (p.kg > 5000. || p.rover())
            return "超出安装点承重";
        snap(p, q, system);
    } else {
        p.p = body.pos + forward(body.yaw) * (2.18 + .5 * hypot(p.size.x, p.size.z));
        double floor = floorAt(p.p);
        p.p.y = std::max(floor, waterAt(p.p)) + .5 * p.size.y + (p.fixed() ? 0. : .045);
        if (p.fixed())
            p.p.y = floor + .5 * p.size.y;
        if (a.socket != Loose && p.rover())
            return "勘探车需要可移动底盘";
        if (!site())
            for (auto& b : blocks)
                if (inside(b, p.p, p.radius()))
                    return "前方有建筑或泊位";
        if ((system || outpost()) && inside({pad(), {2., 0., 3.2}}, p.p, p.radius()))
            return "请避开飞船";
        for (auto& q : work.pieces)
            if (p.id != q.id && q.site == site() && q.root() && flat(p.p, q.p) < p.radius() + q.radius() &&
                std::abs(p.p.y - q.p.y) < .5 * (p.size.y + q.size.y))
                return "前方已有部件";
    }
    if (a.socket < Roof && a.parent)
        return "底座编号无效";
    return nullptr;
}
bool Game::print(const Order& a) {
    Piece p;
    if (auto reason = prepare(a, p)) {
        say(reason);
        return false;
    }
    auto r = work.recipe(a);
    if (!work.store.take(r.bill))
        return false;
    p.id = work.next++;
    work.pieces.push_back(p);
    work.recount();
    attach();
    say(p.rover()          ? "勘探车就绪   /   C 驾驶"
        : a.socket == Hull ? "货架安装完成   /   已更新飞船质量"
        : a.socket >= Roof ? "部件已锁入安装点"
                           : "打印完成   /   I 装配    X 回收");
    return true;
}
bool Game::relocate(int id, Socket socket, int parent, double yaw) {
    auto* old = work.find(id);
    if (!old || old->site != site() || length(body.pos - old->p) > 10.)
        return false;
    if (old->load > 0. && socket >= Hull) {
        say("请先卸下附属件");
        return false;
    }
    Piece copy = *old;
    Order a = copy.order;
    a.socket = socket;
    a.parent = parent;
    a.yaw = yaw;
    if (auto reason = prepare(a, copy)) {
        say(reason);
        return false;
    }
    *old = copy;
    work.recount();
    attach();
    say("已重新装配");
    return true;
}
bool Game::dismantle(int id) {
    if (phase != Phase::Ground || mode != Mode::Foot || !id)
        return false;
    for (auto it = work.pieces.begin(); it != work.pieces.end(); ++it) {
        if (it->id != id || it->site != site() || length(it->p - body.pos) > 10.)
            continue;
        if (it->load > 0.) {
            say("先回收附属部件");
            return false;
        }
        work.store.add(work.recipe(it->order).bill);
        work.pieces.erase(it);
        work.recount();
        attach();
        say("已还原为元素");
        return true;
    }
    return false;
}
void Game::attach() {
    for (auto& p : work.pieces) {
        if (p.root())
            continue;
        if (p.order.socket == Hull || p.site == site())
            snap(p, work.find(p.order.parent), system);
        if (p.order.socket == Hull)
            p.p += pad() - pads[system];
    }
    flight.cargo = work.payload();
}
void Game::collect() {
    if (mode != Mode::Foot || phase != Phase::Ground)
        return;
    V p = body.pos + forward(body.yaw) * 1.12;
    double floor = surfaceHeight(site(), p.x, p.z);
    bool water = waterAt(p) > floor + .32 && body.pos.y < waterAt(p) + 1.;
    if (!site() && !water && p.x > -7. && p.x < 126. && p.z > -111. && p.z < 91.) {
        say("铺装地面   /   拆解退役设备或到野外采矿");
        return;
    }
    int32_t x = int32_t(std::floor(p.x / 3.)), z = int32_t(std::floor(p.z / 3.));
    uint64_t id =
        (uint64_t(site()) << 62) | (uint64_t(uint32_t(x) & 0x7fffffffu) << 31) | (uint32_t(z) & 0x7fffffffu);
    auto it = std::lower_bound(work.mined.begin(), work.mined.end(), id);
    if (it != work.mined.end() && *it == id) {
        say("此处已采样   /   移动 3 m");
        return;
    }
    if (work.mined.size() >= 65536) {
        say("已达样区记录上限");
        return;
    }
    if (charge < 6.) {
        say("电量不足");
        return;
    }
    if (!water && std::abs(body.pos.y - floor) > 3.) {
        say("请靠近矿层");
        return;
    }
    work.mined.insert(it, id);
    Random seed{uint32_t(x) * 7112771u ^ uint32_t(z) * 302137u ^ uint32_t(site() * 13)};
    Feed f = water ? Feed::Water : ((!system && seed.next() < .24) ? Feed::Biomass : Feed::Ore);
    double litres = std::round(seed.range(80., 335.)) * .1;
    Matter result = material(f, litres);
    work.store.add(result);
    charge -= 2.5;
    char s[144];
    std::snprintf(s, sizeof(s), "%s    %.1f L    /    + %.1f kg", feeds[int(f)].name, litres, result.mass());
    say(s);
}
std::vector<int> Game::inspectable() const {
    std::vector<int> choices;
    if (phase != Phase::Ground || mode != Mode::Foot)
        return choices;
    for (auto& p : work.pieces)
        if (p.site == site() && length(p.p - body.pos) < 9.5)
            choices.push_back(p.id);
    if (!alpine && stage == 5 && flat(body.pos, pad()) < 10.)
        choices.push_back(scanHull);
    if (!site()) {
        if (!work.stripped && length(car.pos - body.pos) < 6.)
            choices.push_back(scanEV);
        for (int i = 0; i < int(nodes.size()); ++i)
            if (!(taken >> i & 1) && length(nodes[i].pos - body.pos) < 6.)
                choices.push_back(scanDonor - i);
    }
    return choices;
}
Part Game::inspect(int id) const {
    if (auto p = work.find(id))
        return work.recipe(p->order);
    if (id == scanHull) {
        auto bill = plans[2].bill();
        bill.add(plans[3].bill()).add(plans[4].bill(work.turbo));
        return {"远潮号船体", {6.42, 2.87, 6.354}, work.turbo ? 2885. : 2880., 0., bill};
    }
    if (id == scanEV)
        return {"07 号无人车", {1.86, 1.46, 4.32}, 370., 1280., components(294., 76.)};
    if (id <= scanDonor && id > scanDonor - int(nodes.size())) {
        const Node& n = nodes[scanDonor - id];
        return {n.name, {}, n.litres(), 0., n.yield()};
    }
    return {};
}
bool Game::reclaim(int id) {
    auto list = inspectable();
    if (!id || std::find(list.begin(), list.end(), id) == list.end())
        return false;
    if (id > 0)
        return dismantle(id);
    if (id == scanHull && (site() || work.has(0, Hull))) {
        say("请在地球泊位清空飞船货架");
        return false;
    }
    auto item = inspect(id);
    if (id == scanHull) {
        stage = 2;
        boost = work.turbo = false;
    } else if (id == scanEV) {
        work.stripped = true;
        streetSpeed = {};
    } else
        taken |= 1u << (scanDonor - id);
    work.store.add(item.bill);
    say("已拆解   /   元素入库");
    return true;
}
} // namespace tide
