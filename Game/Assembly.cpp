#include "World.h"
#include "Landscape.h"
#include <cstdio>

#include "RangeDeck.h"
namespace tide {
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
const char* Game::prepare(const Order& a, Piece& p, std::vector<Piece>* draft) const {
    bool moving = p.id != 0;
    if (phase != Phase::Ground || mode != Mode::Foot)
        return "请切换到步行";
    if (onRock())
        return "着陆器未配备打印机";
    if (!moving && (work.pieces.size() >= maxObjects || work.next >= 1000000000))
        return "先回收闲置部件";
    if (moving) {
        auto old = work.find(p.id);
        if (!old || old->site != site() || length(body.pos - old->p) > 10.)
            return "靠近需要装配的部件";
        if (old->order.product != a.product || old->order.feed != a.feed || old->order.scale != a.scale)
            return "不能在移动时改变材料";
    }
    auto r = work.recipe(a);
    if (r.name.empty() || !(std::abs(a.yaw) <= pi) || a.face < 0 || a.face >= faces)
        return "设计无效";
    if (!(r.bill.mass() >= 1.e-7 && r.bill.mass() <= 500000. && length(r.size) <= 12. &&
          length(r.size) >= .015))
        return "请调整尺寸至 15 mm 至 12 m";
    p.order = a;
    if (a.product == JetPod)
        p.drive.park();
    p.site = site();
    p.size = mountSize(r.size, a.face);
    p.kg = r.bill.mass();
    p.displaced = r.displacement;
    p.v = {};
    p.pitch = p.bank = p.wet = p.rest = 0.;
    p.yaw = wrap(body.yaw + a.yaw);
    if (a.socket == Hull) {
        if (alpine || stage != 5 || flat(pad(), body.pos) > 11.)
            return "靠近飞船再装载";
    } else if (a.socket >= Roof) {
        auto* q = work.find(a.parent);
        if (!q || q->site != site() || length(body.pos - q->p) > 10.)
            return "靠近需要装配的部件";
        if (moving && work.contains(p.id, q->id))
            return "不能将组件安装到自身";
    } else {
        if (a.socket != Loose && p.rover())
            return "勘探车需要可移动底盘";
        p.p = body.pos + forward(body.yaw) * (2.18 + .5 * hypot(p.size.x, p.size.z));
    }
    std::vector<Piece> scratch;
    auto& trial = draft ? *draft : scratch;
    trial = work.pieces;
    int target = int(trial.size());
    if (moving) {
        target = int(work.find(p.id) - work.pieces.data());
        trial[target] = p;
    } else {
        trial.push_back(p);
        trial.back().id = work.next;
    }
    if (auto reason = composeRig(trial))
        return reason;
    auto& item = trial[target];
    if (item.root()) {
        if (auto boat = nearFerry(item.p); boat) {
            if (item.fixed())
                return "请在固定地面上锚固";
            if (boat->blocked(item.p, item.radius()))
                return "请避开渡船上层建筑";
        }
        double floor = floorAt(item.p);
        item.p.y = item.foot + (item.fixed() ? floor : std::max(floor, waterAt(item.p)) + .045);
        if (!site() &&
            blockedByDonor(item.p - V(0., item.foot, 0.), item.radius(), item.foot + item.top, taken))
            return "请避开港区设备";
        if (!site() && cityObstacle(item.p - V(0., item.foot, 0.), item.radius(), &traffic.fleet))
            return "前方有建筑或泊位";
        if (!site())
            for (auto& b : blocks)
                if (inside(b, item.p, item.radius()))
                    return "前方有建筑或泊位";
        if ((system || outpost() || (stage == 5 && !alpine && flight.kit.imported())) &&
            hullBlocks(item.p, item.radius()))
            return "请避开飞船";
        for (auto& q : trial)
            if (item.id != q.id && q.site == site() && q.root() &&
                flat(item.p, q.p) < item.radius() + q.radius() && q.p.y - q.foot < item.p.y + item.top &&
                item.p.y - item.foot < q.p.y + q.top)
                return "前方已有部件";
    } else if (item.base >= 0) {
        auto& root = trial[item.base];
        root.rest = 0.;
        double ground = floorAt(root.p) + root.foot;
        if (root.fixed() && root.p.y + .001 < ground)
            return "底部部件穿过地面";
        root.p.y = std::max(root.p.y, ground);
    }
    placeRig(trial, rackFor(trial));
    p = item;
    if (!moving && !work.store.can(r.bill))
        return "元素不足";
    return nullptr;
}
bool Game::print(const Order& a) {
    Piece p;
    std::vector<Piece> draft;
    if (auto reason = prepare(a, p, &draft)) {
        say(reason);
        return false;
    }
    if (!work.store.take(work.recipe(a).bill))
        return false;
    ++work.next;
    work.pieces.swap(draft);
    attach();
    say(p.onboard()           ? "货架安装完成   /   已更新飞船质量"
        : a.product == JetPod ? "水上底盘就绪   /   E 登船    B 接电"
        : p.rover()           ? "勘探车就绪   /   C 驾驶"
        : a.socket >= Roof    ? "部件已锁入安装点"
                              : "打印完成   /   I 装配    X 回收");
    return true;
}
bool Game::relocate(int id, const Order& a) {
    auto* old = work.find(id);
    if (!old)
        return false;
    Piece copy = *old;
    std::vector<Piece> draft;
    if (auto reason = prepare(a, copy, &draft)) {
        say(reason);
        return false;
    }
    work.pieces.swap(draft);
    attach();
    say(copy.load > 0. ? "已移动整个组件" : "已重新装配");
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
    rack = rackFor(work.pieces);
    if (rack.dorsal) {
        hatchOpen = false;
        hatch = 0.;
    }
    placeRig(work.pieces, rack);
    flight.cargo = work.payload();
}
void Game::collect() {
    if (mode != Mode::Foot || phase != Phase::Ground)
        return;
    V p = body.pos + forward(body.yaw) * 1.12;
    double floor = floorAt(p);
    bool water = waterAt(p) > floor + .32 && body.pos.y < waterAt(p) + 1.;
    if (!site() && !water &&
        (RangeDeck::near(p) || (p.x > -7. && p.x < 126. && p.z > -111. && p.z < 91.) ||
         roadSample(p).paved(.15))) {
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
    if (phase != Phase::Ground)
        return choices;
    if (mode == Mode::Drone || mode == Mode::Car) {
        auto item = interact();
        if (item.type == Target::Node)
            choices.push_back(scanDonor - item.id);
        return choices;
    }
    if (mode != Mode::Foot)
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
            if (!(taken >> i & 1) && nodes[i].distance(body.pos + V(0., .87, 0.)) < 4.6)
                choices.push_back(scanDonor - i);
    }
    return choices;
}
Matter Game::shipBill(const Loadout& choice) const {
    auto part = choice.material(boost);
    return components(part.frame, part.wiring);
}
bool Game::canRefit() const {
    if (stage != 5 || site() || outpost())
        return false;
    return powered() ? (!launch.running && !launch.armed)
                     : (phase == Phase::Ground && mode == Mode::Foot && flat(body.pos, pad()) < 10.);
}
bool Game::refit(const Loadout& choice) {
    if (!canRefit() || !choice.valid())
        return false;
    auto store = work.store;
    store.add(shipBill(flight.kit));
    if (!store.take(shipBill(choice)))
        return false;
    work.store = store;
    flight.kit = launch.kit = choice;
    if (!choice.orbiter()) {
        hatchOpen = false;
        hatch = 0.;
    }
    flight.propellant = choice.capacity();
    work.turbo = boost;
    attach();
    if (powered()) {
        launch.configure(flight.mass(), launch.target, launch.heading);
        syncLaunch();
    }
    return true;
}
Part Game::inspect(int id) const {
    if (auto p = work.find(id))
        return work.recipe(p->order);
    if (id == scanHull) {
        auto c = flight.kit.material(boost);
        return {c.name, flight.kit.body().span, c.frame + c.wiring, 0., shipBill(flight.kit)};
    }
    if (id == scanEV) {
        const auto skin = roadSkin().factory();
        if (skin.key.source == MotorSource::Salvage)
            return inspect(scanDonor - int(skin.key.id));
        bool own = skin.key.source == MotorSource::Personal;
        Part car{own ? "07 号无人车" : skin.name(), own ? roadSize() : skin.size(), 0., roadDisplacement, {}};
        double scale = own ? 1. : (skin.bicycle() ? 29. : skin.drive().kg) / roadMass;
        car.displacement *= scale;
        for (auto& sub : roadMaterials) {
            car.litres += sub.litres * scale;
            car.bill.add(material(sub.feed, sub.litres * scale));
        }
        return car;
    }
    if (id <= scanDonor && id > scanDonor - int(nodes.size())) {
        const Node& n = nodes[scanDonor - id];
        return {n.name, n.size, n.litres(), 0., n.yield()};
    }
    return {};
}
bool Game::reclaim(int id) {
    auto list = inspectable();
    if (!id || std::find(list.begin(), list.end(), id) == list.end())
        return false;
    if (mode == Mode::Drone || mode == Mode::Car) {
        if (id > scanDonor || id <= scanDonor - donorCount)
            return false;
        command(Command::Use);
        return (taken & (1u << (scanDonor - id))) != 0;
    }
    if (id > 0)
        return dismantle(id);
    if (id == scanHull && (site() || work.has(0, Hull))) {
        say("请在地球泊位清空飞船货架");
        return false;
    }
    auto item = inspect(id);
    if (id == scanHull) {
        stage = 2;
        flight.kit = launch.kit = Loadout{};
        flight.propellant = flight.kit.capacity();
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
