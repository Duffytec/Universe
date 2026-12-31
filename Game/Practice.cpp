#include "Practice.h"
#include "World.h"
#include "RangeDeck.h"
#include "Landscape.h"
#include "Suburbs.h"
#include "Coast.h"
#include "Viaduct.h"
#include "Wharf.h"
#include "Quarters.h"
#include "Streetfront.h"
#include "Forecourt.h"
#include "PowerWay.h"
#include "Pocket.h"
#include "Parkland.h"
#include "Corridors.h"
#include "Roads.h"
#include "Wayfinding.h"

namespace tide {
const Activity& activity(Exercise e) {
    static constexpr Activity list[]{
        {"滨海公路", "昼岸港", "W 起步     A / D 转向     空格 制动     [  ] 换车身", ""},
        {"楼顶起飞", "昼岸港", "[ ] 换机    G 启动    空格 升高    Z 飞行模式", ""},
        {"主峰速降", "雪岭", "A / D 切弯     S 刹车     空格 起跳     Shift 收身", ""},
        {"双喷艇", "昼岸港", "W 推进     A / D 转向     空格 刹车     E 下水", ""},
        {"打印与装配", "昼岸港", "B 载入示例     T 安装面     Enter 打印     Tab 拆解", "F12"},
        {"手动发射", "海上发射台", "U 组装     O 俯仰表     空格 待命     Shift 油门", "F7"},
        {"轨道机动", "近地轨道", "O 设计轨道     Tab 操作台     M 星图     J 手动巡航", "F6"},
        {"大气再入", "地球", "方向键 调整攻角和倾侧     空格 开伞     T 快进", ""},
        {"月面下降", "月球", "1 低月轨     2 进近     3 最后 25 米     F 辅助", "L"},
        {"月球车", "月球", "W 起步     A / D 转向     C 步行     K 取样", ""},
        {"土星入口", "土星", "Z 对准     W 推进     Ctrl 修正     空格 制动", ""},
        {"虫洞穿行", "喉道", "W / S 进退     A / D 横移     Q / E 滚转     F 稳定", ""},
        {"黑洞近轨", "卡冈图雅", "句号 加快时间     X 驾驶     M 星图     H 追踪", ""},
        {"海岛垂降", "夜海", "W / S 推力     G 水平制动     空格 悬停推力", ""},
        {"迎浪游泳", "夜海", "1 飞船    2 横舱    3 游泳    4 正舱    R 回收", ""},
        {"跨湾进城", "香港 · 跨海桥", "W 起步    A / D 转向    Tab 驾驶位    N 导航", ""},
        {"桥下航行", "香港 · 内湾", "W 推进    A / D 转向    空格 制动    E 下水", ""},
        {"山城高架", "重庆 · 山谷", "W / S 俯仰    Q / E 偏航    Ctrl 下降    V 步行", ""},
        {"东岸夜行", "纽约 · 河岸", "W 起步    A / D 转向    Tab 驾驶位    M 地图", ""},
        {"越岭航拍", "里约热内卢 · 山谷", "W / S 俯仰    Q / E 偏航    Ctrl 下降    V 步行", ""},
        {"岸桥巡飞", "香港 · 货运码头", "W / S 俯仰    Q / E 偏航    Ctrl 下降    V 步行", ""},
        {"进港道路", "上海 · 堆场", "W 起步    A / D 转向    空格 制动    M 地图", ""},
        {"绕船航行", "里斯本 · 港池", "W 推进    A / D 转向    空格 制动    E 下水", ""},
        {"码头步行", "横滨 · 装卸区", "WASD 行走    C 接管汽车    V 无人机    M 地图", ""},
        {"随机港口", "全球 · 生成港区", "W / S 俯仰    Q / E 偏航    F6 换一个港口", ""},
        {"水乡公路", "中国 · 往苏州", "W 加速    A / D 转向    M 地图    N 结束导航", ""},
        {"圩田低地", "荷兰 · 往鹿特丹", "W 加速    A / D 转向    M 地图    N 结束导航", ""},
        {"三角洲村落", "埃及 · 往亚历山大", "W 加速    A / D 转向    M 地图    N 结束导航", ""},
        {"山口长坡", "印度 · 往浦那", "W 加速    A / D 转向    M 地图    N 结束导航", ""},
        {"随机公路", "全球 · 乡间路口", "W 加速    A / D 转向    F6 返回后再选可换地点", ""},
        {"沿街商铺", "开罗 · 清晨", "WASD 步行    C 接管汽车    V 无人机    M 地图", ""},
        {"街口起步", "东京 · 傍晚", "W 加速    A / D 转向    空格 制动    Tab 驾驶位", ""},
        {"街区散步", "里斯本 · 面包房", "WASD 步行    C 接管汽车    V 无人机    M 地图", ""},
        {"屋顶航拍", "曼谷 · 河岸街区", "W / S 俯仰    Q / E 偏航    Ctrl 下降    G 停桨补电", ""},
        {"随机街巷", "全球 · 随机街区", "C 接管汽车    V 无人机    F6 返回后再选可换地点", ""},
        {"海湾航拍", "香港 · 生成海岸", "W / S 俯仰    Q / E 偏航    Ctrl 下降    V 步行", ""},
        {"弯道进城", "上海 · 近郊", "W 起步    A / D 转向    N 导航    M 地图", ""},
        {"沿街散步", "悉尼 · 住宅区", "WASD 行走    C 接管汽车    V 无人机    M 地图", ""},
        {"街区低飞", "东京 · 近郊", "W / S 俯仰    Q / E 偏航    Ctrl 下降    V 步行", ""},
        {"清晨出发", "纽约 · 近郊", "W 起步    A / D 转向    Tab 驾驶位    M 地图", ""},
        {"田野航测", "内布拉斯加平原", "W / S 俯仰    Q / E 偏航    Ctrl 下降    V 步行", ""},
        {"雨林树冠", "亚马孙盆地", "W / S 俯仰    Q / E 偏航    Ctrl 下降    V 步行", ""},
        {"沙海低飞", "撒哈拉沙漠", "W / S 俯仰    Q / E 偏航    Ctrl 下降    V 步行", ""},
        {"雪峰穿行", "喜马拉雅山脉", "W / S 俯仰    Q / E 偏航    Ctrl 下降    V 步行", ""},
        {"山地勘探", "落基山脉", "W / S 俯仰    Q / E 偏航    Ctrl 下降    V 步行", ""},
        {"北线进城", "北岸干线", "W 起步    A / D 转向    Tab 驾驶位    M 地图", ""},
        {"住宅区漫步", "南浦", "WASD 行走    C 接管汽车    V 无人机    M 地图", ""},
        {"上海上空", "上海 · 生成街区", "W / S 俯仰    Q / E 转向    Ctrl 下降    V 返回", ""},
        {"纽约夜行", "纽约 · 生成街区", "W 起步    A / D 转向    Tab 驾驶位    M 地图", ""},
        {"随机城市", "全球 · 随机选址", "C 接管汽车    V 无人机    F6 换一个地点", ""},
        {"八车道进城", "上海 · 中央大道", "W 起步    J 自动驾驶    Tab 驾驶位    M 地图", ""},
        {"六车道穿城", "柏林 · 林荫大道", "W 起步    J 自动驾驶    Tab 驾驶位    M 地图", ""},
        {"夜间车流", "北京 · 八车道", "W 起步    J 自动驾驶    Tab 驾驶位    M 地图", ""},
        {"分流路口", "上海 · 无人机", "W / S 俯仰    Q / E 偏航    Ctrl 下降    V 步行", ""},
        {"霓虹夜市", "上海 · 沿街商铺", "WASD 行走    C 接管汽车    V 无人机    M 地图", ""},
        {"发射场漫步", "文昌 · 海上平台", "M 地图    PgUp PgDn 换场    L 转运    G 手动发射", ""},
        {"追光飞行", "比邻星 b · 晨昏线", "W / S 俯仰    Q / E 偏航    V 返回    M 测绘", ""},
        {"赤原勘探车", "比邻星 b · 向阳面", "W 起步    Tab 驾驶位    C 步行    I 装配", ""},
        {"背面观星", "比邻星 b · 永夜带", "移动鼠标观星    V 无人机    E 登船", ""},
        {"潮间带", "夜海 · 黑洞近岸", "WASD 行走    V 无人机    Y 等浪    M 潮汐预报", ""},
        {"近火轨道", "火星 · 低轨", "O 变轨    L 下降    F 辅助着陆    H 测绘    R 返航", ""},
        {"气动减速", "火星 · 高层大气", "B 收放减速罩    G 逆速    F 辅助    T 快进", ""},
        {"峡谷进近", "火星 · 水手峡谷", "W S 油门    空格 配平    F 辅助    V 视角", ""},
        {"峡谷穿行", "火星 · 峡谷底部", "W 起步    C 步行    H 放卫星    M 地图    J 领航", ""},
        {"火山暮色", "火星 · 奥林帕斯山麓", "K 取样    4 环扫    C 火星车    E 登船    T 快进", ""},
        {"路口换乘", "港区 · 接力驾驶", "瞄准路上的车    F 接管    每辆行驶 20 米", ""},
        {"巴士出库", "客运站 · 定点停车", "W 起步    空格刹车    J 自动停靠", ""},
        {"港区计时", "环线 · 单圈 562 米", "依次通过路标    绿线计时    J 跟线试跑", ""},
        {"跟车航拍", "港区 · 无人机", "鼠标环绕    滚轮调距    跟拍后按 O 接管", ""},
        {"扫描停靠", "上海 · 环扫点云", "点选路面    J 自动停靠    4 重新扫描", ""},
        {"港区配送", "昼岸 · 配送机器人", "WASD 驾驶    J 自动配送    L 本地训练    I 测试", ""},
        {"巡检建图", "上海 · 移动激光雷达", "W 起步    5 切换配色    9 冻结测距    8 保存", ""},
        {"俯视测绘", "上海 · 无人机", "W 前飞    空格 爬升    9 冻结测距    8 保存", ""},
        {"夜视巡航", "北京 · 车载相机", "W 起步    6 切换通道    7 切换镜头    8 拍摄", ""},
        {"雨林探路", "亚马孙 · 林地越野", "M 在地图选点    J 自动驾驶    WASD 手动接管", ""},
        {"雨幕车流", "上海 · 中央大道", "W 起步    J 自动驾驶    Y 伴飞    Tab 驾驶位", ""},
        {"雨夜行车", "北京 · 驾驶位", "W 起步    J 自动驾驶    Tab 跟车视角", ""},
        {"霓虹雨巷", "上海 · 沿街商铺", "WASD 漫步    6 取景    8 拍照    F 上车", ""},
        {"山路客运", "山口 · 长车制动", "W 起步    空格制动    J 自动驾驶    Tab 驾驶位", ""},
        {"雨后航拍", "柏林 · 林荫大道", "J 自动驾驶    V 手飞    Y 收回    3 测绘", ""},
    };
    static_assert(sizeof(list) / sizeof(list[0]) == exerciseCount);
    return list[std::clamp(int(e), 0, exerciseCount - 1)];
}
void equipTrial(Game& g) {
    g.touring = true;
    g.stage = 5;
    g.boost = g.work.turbo = true;
    g.taken = 31;
    g.work.store = components(5400., 1200.);
}
void startSurvey(Game& g, int k, bool onFoot) {
    equipTrial(g);
    const Geo cases[] = {{-98., 41.}, {-60., -4.}, {14., 24.}, {86.925, 27.989}, {-105.27, 39.8}, {24., -80.}};
    k = std::clamp(k, 0, 5);
    Geo loc{cases[k].lon * pi / 180., cases[k].lat * pi / 180.};
    if (!g.expedition(loc))
        throw std::runtime_error("No ground in biome sample");
    g.earth = g.proper =
        std::fmod(86400. + ((k == 2 ? 15.37 : 14.43) - 7.5 - loc.lon * (12. / pi)) * 3600., 86400.);
    if (!onFoot) {
        g.command(Command::Drone);
        g.drone = {g.body.pos + V(0.,
                                  k == 1   ? 54.
                                  : k == 3 ? 223.
                                           : 136.,
                                  0.),
                   .628,
                   k == 3   ? -.386
                   : k == 0 ? -.772
                            : -.527};
        g.quad.start(g.drone);
    } else {
        g.body.yaw = .578;
        g.body.pitch = -.103;
    }
    g.toastTime = 0.;
}
namespace {

bool parkWalk(const CityPage& page, Random& r, unsigned visit, StreetStop& entry) {
    auto count = page.squares.size();
    if (!count)
        return false;
    size_t first = std::min(size_t(r.next() * count), count - 1);
    for (size_t n = 0; n < std::min(size_t(8), count); ++n) {
        auto site = page.squares[(first + n) % count];
        if (n + 1 < std::min(size_t(8), count) && ((site >> 16) & 3u) != ((visit >> 3) % 3u))
            continue;
        int bin = site >> 22;
        Pocket park(page, *page.at(bin));
        V origin = page.origin(bin);
        V mid = origin + park.out * 48.;
        V walk = park.point({r.range(-.49, .49), 0., r.range(-14.073, -9.42)});
        V f = park.side * ((park.p - origin).Dot(park.side) > 0. ? -1. : 1.);
        double yaw = azimuth(f);
        V car = mid + right(yaw) * 1.335 - f * 22.;
        car.y = earthFloor(car.x, car.z);
        walk.y = earthFloor(walk.x, walk.z);
        if (car.y < 1.7 || walk.y < 1.7 || !roadSample(car).paved() || !roadSample(car + f * 10.).paved() ||
            districtObstacle(car, 1.17) || districtObstacle(car + f * 10., 1.17) || districtObstacle(walk, .73))
            continue;
        entry = {mid, yaw, r.range(8.27, 16.19), walk, park.point({r.range(-.48, .48), 1.403, 0.})};
        return true;
    }
    return false;
}

// This is a one-off search when entering a trial. Rank a short walk on
// the page already in memory, then do floor and collision probes only
// for the shortlist. The choices never feed back into town generation.
bool streetWalk(const CityPage& page, size_t first, Random& random, StreetStop& result, bool court = false) {
    struct Candidate {
        double score;
        const Quarter* block;
        int plot, side;
    };
    std::array<Candidate, 6> choices{};
    size_t start = court ? page.primary() : 0, count = court ? page.infill : page.primary();
    bool across = random.next() < .225;
    bool forecourt = !across && random.next() < .43;
    bool housing = random.next() < .1875;
    for (size_t j = 0; j < std::min(size_t(120), count); ++j) {
        const auto& b = page.blocks[start + (first + j) % count];
        if (!b.verge || b.apron)
            continue;
        auto roads = page.edges(b.cell);
        int overhead = -1;
        if (across) {
            PowerWay way;
            int side = PowerWay::face(page);
            if (way.load(page, b, side))
                overhead = side;
        }
        for (int i = 0; i < 4; ++i) {
            auto& lot = b.plots[i];
            if (lot.storeys < 2 || lot.layer == 2 || lot.layer == 3)
                continue;
            Streetfront style(b, b.address(i));
            for (int side = 0; side < 4; ++side) {
                if (!(roads & (1u << side)))
                    continue;
                auto face = style.face(lot, roads, side);
                if (!face.active || face.span < 13.)
                    continue;
                double score = (face.retail != housing ? 8. : 1.) + random.range(0., 6.);
                if (side == overhead)
                    score += 4.5;
                if (housing && !face.retail && b.approach(i) == unsigned(side) && lot.layer < 2 &&
                    RoofFrame::isRow(b.lot({}, i)))
                    score += 7.;
                if (style.streetFinish(lot, page.lettering))
                    score += 1.5;
                if (forecourt && b.approach(i) == unsigned(side) && face.setback >= 14.4 &&
                    Streetfront::motorCourt(b, i)) {
                    Forecourt plan(b, i, roads);
                    if (!(plan.parking == V{}) && plan.outward == face.normal)
                        score += 5.;
                }
                if (score <= choices.back().score)
                    continue;
                Candidate pick{score, &b, i, side};
                for (auto& q : choices)
                    if (pick.score > q.score)
                        std::swap(pick, q);
            }
        }
    }
    for (auto& choice : choices) {
        if (!choice.block)
            break;
        const auto& b = *choice.block;
        V origin = page.origin(b.cell);
        auto roads = page.edges(b.cell);
        auto lot = b.lot(origin, choice.plot);
        auto face = Streetfront(b, lot.id).face(b.plots[choice.plot], roads, choice.side);
        V out = face.normal, door = lot.base + out * (face.depth * .5);
        V mid = origin + out * (.5 * CityPage::step), tangent{out.z, 0., -out.x};
        Forecourt access(b, choice.plot, roads);
        Fixture parked;
        V up;
        bool row = forecourt && access.outward == out && access.park(origin, lot.id, parked, up);
        V subject = row ? parked.pos : door;
        if (random.next() < .5)
            tangent = -tangent;
        for (int sign : {1, -1}) {
            V f = tangent * sign;
            double along = (subject - mid).Dot(f);
            double lead = row ? random.range(8.52, 13.9) : random.range(7.4, 19.8) + (across ? 6. : 0.);
            if (std::abs(along - lead) > 39.)
                continue;
            V p = mid + f * std::clamp(along, -9., 25.);
            double yaw = azimuth(f);
            V car = p + right(yaw) * 1.335 - f * 22.;
            V foot = mid + f * (along - lead) + out * ((across ? 1. : -1.) * random.range(3.73, 4.52));
            foot.y = earthFloor(foot.x, foot.z);
            car.y = earthFloor(car.x, car.z);
            if (foot.y < 1.7 || car.y < 1.7 || districtObstacle(foot, .92) ||
                districtObstacle(foot + f * 1.46, .89) || !roadSample(car).paved() ||
                districtObstacle(car, 1.14) || !roadSample(car + f * 10.).paved() ||
                districtObstacle(car + f * 10., 1.14))
                continue;
            double lookAlong = row ? random.range(.44, 4.47) : random.range(-1.87, 6.73);
            auto aim =
                row ? subject + f * lookAlong - out * 2.1 + V{0., 2.41, 0.}
                    : door + f * lookAlong + out * .66 + V{0., random.range(2.12, across ? 5.92 : 4.4), 0.};
            bool clear = true;
            for (int i = 1; i < 9 && clear; ++i)
                clear = !districtObstacle(mix(foot + V{0., 1.68, 0.}, aim, i * .1), i < 3 ? .57 : .25);
            if (!clear)
                continue;
            // Prefer a facade in daylight while keeping a spread of hours.
            auto geo = geography(p);
            double hour = 12., best = -2.;
            for (int i = 0; i < 4; ++i) {
                double h = 8.17 + 2.13 * i + random.range(0., 2.);
                double time = std::fmod(86400. + (h - 7.5 - geo.lon * (12. / pi)) * 3600., 86400.);
                auto sun = earthFrame(time, geo, gridNorth(p)).local(unit(-positionOf(3, time)));
                double light = sun.y < .17 ? sun.y - 1. : sun.Dot(out) + .37 * sun.y;
                if (light > best) {
                    best = light;
                    hour = h;
                }
            }
            result = {p, yaw, hour, foot, aim};
            return true;
        }
    }
    return false;
}

bool viableStreet(const StreetStop& stop);

// Small settlements use their own contour-aligned streets. Identify an
// occupied frontage first. Check the car's launch lane, not just a point
// on the centreline. Never switch to another city on search failure.
bool townWalk(const Town& t, Random& random, StreetStop& stop) {
    if (!t.exists())
        return false;
    int cols = t.nx * 2, rows = t.nz * 2, count = cols * rows;
    int first = int(random.next() * count);
    for (int k = 0; k < count && k < 70; k++) {
        int cell = (first + k) % count;
        int x = cell % cols - t.nx, z = cell / cols - t.nz;
        if (!t.occupied(x, z))
            continue;
        double u = t.xStreet(x), span = t.zStreet(z + 1) - t.zStreet(z);
        if (span < 41.)
            continue;
        double at = t.zStreet(z) + span * random.range(.513, .631);
        double width = x == 0 ? t.mainWidth(z) : 3.58;
        V car = t.point(u + (width > 6. ? Avenue::offset(0) : 1.335), at);
        car.y = earthFloor(car.x, car.z);
        if (car.y < 1.6 || !roadSample(car).paved() || districtObstacle(car, 1.24))
            continue;
        V ahead = car - t.v * 13.;
        ahead.y = earthFloor(ahead.x, ahead.z);
        if (!roadSample(ahead).paved() || districtObstacle(ahead, 1.21) || std::abs(ahead.y - car.y) > 2.)
            continue;
        for (int m = 0; m < 5; m++) {
            double d = 6. + m * 2.87;
            V foot = t.point(u + width + 1.134, at - d);
            foot.y = earthFloor(foot.x, foot.z);
            if (foot.y < 1.57 || cityObstacle(foot, .79) || fieldObstacle(foot, .79) ||
                districtObstacle(foot - t.v * 1.74, .543))
                continue;
            V look = foot - t.v * 9.6 - t.u * 6.94 + V{0., 2.245, 0.};
            stop = {car - t.u * 1.335 - t.v * 22., t.yaw, random.range(8.17, 17.041), foot, look};
            if (viableStreet(stop))
                return true;
        }
    }
    return false;
}

bool viableStreet(const StreetStop& stop) {
    const auto f = forward(stop.yaw);
    V car = stop.centre + right(stop.yaw) * 1.335 - f * 22.;
    if (stop.foot == V{} || stop.look == V{} || flat(stop.foot, car) < 3.6 || fieldObstacle(stop.foot, .73) ||
        cityObstacle(stop.foot, .73))
        return false;
    bool secondary = false;
    for (double d : {-1.5, 0., 2., 6., 12.}) {
        V pos = car + f * d;
        pos.y = earthFloor(pos.x, pos.z);
        auto street = roadSample(pos);
        if (d == 0.)
            secondary = street.width == 2.85f;
        if (pos.y < 1.5 || !street.paved() || cityObstacle(pos, 1.18) || fieldObstacle(pos, 1.18))
            return false;
    }
    // A clear launch lane can still belong to an isolated group of
    // blocks. Reuse the map's exit search before offering this departure.
    return !secondary || streetExit(car, 3.88).connected();
}

bool tryStreet(int id, unsigned seed, Random& r, StreetStop& target) {
    auto& location = townSites()[id];
    auto p = location.pos;
    auto town = district(int(floor(p.x / townPitch + .5)), int(floor((p.z - townOffset) / townPitch + .5)));
    auto centre = [&] {
        // Neighbouring names may share one built-up district (e.g. Dispur and Guwahati).
        // Bound the walk by distance to the selected coordinates, also in a shared district.
        return town.exists() && town.place >= 0 && townWalk(town, r, target) && flat(target.foot, p) < 4890.;
    };
    // Some towns only have a core. Larger settlements also offer walks
    // through the secondary districts or along the edge of a park.
    if ((seed & 3u) == 0 && centre())
        return true;
    if (location.field >= 0) {
        double angle = r.range(0., 2. * pi);
        for (int j = 0; j < 5; ++j) {
            V focus = p + forward(angle + j * 2.39996323) * (j == 4 ? 0. : r.range(1267., 2952.));
            for (auto& page : cityPages(focus, 0.)) {
                if (page->blocks.empty() || (page->place >= 0 && page->place != id))
                    continue;
                // Offer a court as a separate choice. Established practice
                // positions continue to use the original block sequence.
                bool court = page->infill && (seed & 7u) == 5u;
                auto first = size_t(r.next() * (court ? page->infill : page->primary()));
                if (((seed & 7u) == 2 && parkWalk(*page, r, seed, target)) ||
                    streetWalk(*page, first, r, target, court)) {
                    if (flat(target.foot, p) < 4890. && viableStreet(target))
                        return true;
                }
            }
        }
    }
    return centre();
}
// Find a horizon without loading any new street pages. Read the same
// coarse building and surface surveys as the world generator. Favour an
// oblique view with buildings nearby, water along one side or a ridge
// behind the rooftops. Do this only when opening the aerial preview.
Pilot panorama(V eye, int place, const StreetStop& stop) {
    constexpr int count = 20;
    struct Sector {
        double city = 0., water = 0., ridge = 0., penalty = 0., foreground = 0., block = 0.;
    };
    std::array<Sector, count> note{};
    const auto& sites = townSites();
    const bool named = place >= 0 && place < int(sites.size());
    V bearing = named ? sites[place].pos - eye : V{};
    bearing.y = 0.;
    if (length(bearing) > 45.)
        bearing = unit(bearing);
    else
        bearing = forward(stop.yaw);
    auto geo = geography(stop.centre);
    double time = std::fmod(86400. + (stop.hour - 7.5 - geo.lon * (12. / pi)) * 3600., 86400.);
    auto sun = earthFrame(time, geo, gridNorth(stop.centre)).local(unit(-positionOf(3, time)));
    auto yaw = [&](int i) { return wrap(stop.yaw + (i + .5) * (2. * pi / count)); };
    for (int i = 0; i < count; ++i) {
        auto& s = note[i];
        auto f = forward(yaw(i));
        for (double d : {258., 648., 1450., 3340.}) {
            auto q = eye + f * d;
            double h = naturalElevation(q.x, q.z);
            if (d < 1500. && named && sites[place].field >= 0) {
                auto mass = buildingDensity(place, q);
                s.city += saturate(mass.coverage * 3.) * (.5 + saturate(mass.height / 33.)) *
                          (d < 400.   ? .54
                           : d < 900. ? .32
                                      : .23);
            }
            if (h < -.6)
                s.water += d < 400. ? .43 : .19;
            if (d <= 648.)
                s.penalty += saturate((h - eye.y + 40.) / 89.);
            s.ridge = std::max(s.ridge, saturate((h - eye.y) / (d * .314)));
        }
        // Avoid pointing straight at a low sun or exactly down a grid axis.
        s.penalty += .65 * saturate((f.Dot(sun) - .678) / .28);
        s.penalty += .19 * std::abs(std::cos(2. * (yaw(i) - stop.yaw)));
    }
    // Coverage is measured in large cells. The town plan already under
    // the aircraft resolves a vacant yard or a tower cutting the view.
    auto foreground = [&](const Parcel& p) {
        V delta = p.base - eye;
        delta.y = 0.;
        const double d = length(delta);
        if (d < 8. || d > 374. || p.use == Use::Park)
            return;
        const double spread = (.5 * std::max(p.size.x, p.size.z) + 8.) / d;
        const double angle = azimuth(delta);
        const double intrusion = p.base.y + p.size.y - eye.y + .277 * d;
        for (int i = 0; i < count; ++i) {
            double off = std::abs(wrap(yaw(i) - angle));
            if (off > spread + .61)
                continue;
            double weight = saturate((spread + .61 - off) / .56);
            auto& s = note[i];
            if (d < 138.)
                s.block = std::max(s.block,
                                   saturate((intrusion + 18.) / 41.) * weight * (1. - smooth((d - 63.) / 75.)));
            if (d > 81.)
                s.foreground += weight * (.28 + saturate(p.size.y / 48.)) * (1. - smooth((d - 164.) / 210.));
        }
    };
    for (auto& page : cityPages(eye, 0.)) {
        int x = int((eye.x - page->corner.x) / CityPage::step);
        int z = int((eye.z - page->corner.z) / CityPage::step);
        for (int row = std::max(0, z - 4); row <= std::min(CityPage::columns - 1, z + 4); ++row)
            for (int col = std::max(0, x - 4); col <= std::min(CityPage::columns - 1, x + 4); ++col) {
                auto k = row * CityPage::columns + col;
                if (const auto* b = page->at(k))
                    for (int n = 0; n < 4; ++n)
                        if (b->plots[n].storeys)
                            foreground(b->lot(page->origin(k), n));
            }
    }
    auto town = district(int(floor(eye.x / townPitch + .5)), int(floor((eye.z - townOffset) / townPitch + .5)));
    if (town.exists()) {
        auto p = town.local(eye);
        int x = town.xBlock(p.x), z = town.zBlock(p.z);
        for (int row = std::max(-town.nz, z - 6); row < std::min(town.nz, z + 7); ++row)
            for (int col = std::max(-town.nx, x - 6); col < std::min(town.nx, x + 7); ++col) {
                auto block = blockPlan(town, col, row);
                for (int j = 0; j < block.count; ++j)
                    foreground(block.lots[j]);
            }
    }
    double best = -1.e6;
    int pick = 0;
    for (int i = 0; i < count; ++i) {
        auto& s = note[i];
        auto& a = note[(i + count - 2) % count];
        auto& b = note[(i + 2) % count];
        double shore = std::abs(a.water - b.water) + .4 * std::abs(s.water - (a.water + b.water) * .5);
        double skyline = s.city + .36 * (a.city + b.city);
        double hills = s.ridge + .28 * (a.ridge + b.ridge);
        double score = skyline + shore * .83 + hills * .63 - s.water * .55 - s.penalty +
                       .347 * bearing.Dot(forward(yaw(i)));
        score += .825 * s.foreground / (s.foreground + 7.) - 1.97 * s.block - .38 * (a.block + b.block);
        if (score > best) {
            pick = i;
            best = score;
        }
    }
    auto& face = note[pick];
    return {eye, yaw(pick), -.341 + .085 * saturate(face.city) + .062 * face.ridge};
}

void streetStart(Game& g, const StreetStop& entry, bool random) {
    auto p = entry.centre;
    auto f = forward(entry.yaw), r = right(entry.yaw);
    g.earth = g.proper = std::fmod(86400. + (entry.hour - 7.5 - geography(p).lon * (12. / pi)) * 3600., 86400.);
    const bool shop = entry.look.y != 0.;
    g.car = {p + r * 1.335 - f * (random || shop ? 22. : 41.), entry.yaw};
    g.car.pos.y = g.floorAt(g.car.pos);
    g.body = {p + r * (random ? 3.89 : 4.178) - f * (random ? 9. : 13.82), entry.yaw - (random ? .49 : .301),
              -.052};
    if (shop)
        g.body.pos = entry.foot;
    g.body.pos.y = g.floorAt(g.body.pos);
    if (shop) {
        auto aim = unit(entry.look - g.body.pos - V(0., 1.68, 0.));
        g.body.yaw = azimuth(aim);
        g.body.pitch = asin(aim.y);
    }
}
} // namespace

bool StreetTour::select(int requested, unsigned seed) {
    auto& list = townSites();
    if (list.empty() || requested >= int(list.size()))
        return false;
    Random r{0x6819afe3u + seed * 0x9e3779b9u};
    StreetStop next;
    int choices = requested < 0 ? 18 : 1;
    for (int n = 0; n < choices; ++n) {
        int id = requested < 0 ? int(r.next() * list.size()) : requested;
        auto& site = list[id];
        if (requested < 0 && (id == place || (n < 5 && site.field < 0) || std::abs(site.location.lat) > 1.24))
            continue;
        if (tryStreet(id, seed, r, next)) {
            stop = next;
            park = {};
            views = {};
            overhead = false;
            place = id;
            return true;
        }
    }
    return false;
}
// Sample the current street page first. The first passing entrance offers
// a walk through the trees, a car facing down a real lane and a drone
// looking at the same park. No global index or off-screen actors.
bool StreetTour::selectPark(unsigned seed) {
    if (place < 0 || place >= int(townSites().size()) || townSites()[place].field < 0)
        return false;
    Random r{0x8f32be9du + seed * 0x9e3779b9u};
    V city = townSites()[place].pos;
    auto visitPage = [&](const CityPage& page) {
        if (!page.parks || (page.place >= 0 && page.place != place))
            return false;
        unsigned first = unsigned(r.next() * 1024.);
        unsigned stride = unsigned(r.next() * 512.) * 2 + 1;
        for (unsigned j = 0; j < 1024; ++j) {
            int i = int((first + j * stride) & 1023u);
            if (!page.park(i))
                continue;
            Parkland stand(page, i);
            if (flat(stand.origin, city) > 4830. || flat(stand.origin, stop.foot) < 60.)
                continue;
            unsigned start = unsigned(r.next() * 4.);
            for (unsigned k = 0; k < 4; ++k) {
                int face = int((start + k) & 3u);
                if (!(stand.roads & (1u << face)))
                    continue;
                V out = Pocket::outward(face), f{-out.z, 0., out.x};
                V mid = stand.path(face, 1.) + out * (48. - Parkland::gate) + f * 15.;
                V foot = stand.path(face, .86), aim = stand.path(face, .51);
                foot.y = earthFloor(foot.x, foot.z);
                aim.y = earthFloor(aim.x, aim.z) + 1.076;
                StreetStop candidate{mid, azimuth(f), r.range(8.17, 16.48), foot, aim};
                if (!viableStreet(candidate))
                    continue;
                stop = candidate;
                views = {};
                overhead = true;
                park = stand.origin;
                park.y = earthFloor(park.x, park.z);
                return true;
            }
        }
        return false;
    };
    for (auto& page : cityPages(stop.foot, 0.))
        if (visitPage(*page))
            return true;
    for (auto& page : cityPages(city, 2250.))
        if (visitPage(*page))
            return true;
    return false;
}
std::vector<int> StreetTour::nearbyGoals(std::array<double, 5>* estimate) const {
    if (place < 0 || place >= int(townSites().size()))
        return {};
    std::array<double, 5> metres{};
    auto goals = drive::closeByRoad(townSites()[place].pos, metres);
    if (estimate)
        *estimate = metres;
    if (goals.size() < metres.size())
        goals.push_back(localRoad);
    return goals;
}
double StreetTour::hour() const {
    constexpr double times[] = {0., 7.32, 12.27, 17.47, 21.32};
    return light > 0 && light < int(std::size(times)) ? times[light] : stop.hour;
}
void StreetTour::turn(Game& g, double yaw, double pitch) {
    // Reuse the camera limits and car boom from the driving simulation.
    // Start a hovering aircraft *at* its new heading. Advancing its
    // controller here would change the pilot's first state on entry.
    g.look(yaw, pitch);
    if (ride == Fly) {
        g.drone.yaw = g.quad.heading;
        g.quad.start(g.drone);
    }
    auto& a = views[camera()];
    a = ride == Drive ? Aim{g.panSurface, g.tiltSurface, true} : Aim{g.active().yaw, g.active().pitch, true};
}
void StreetTour::start(Game& g) const {
    equipTrial(g);
    auto here = stop;
    here.hour = hour();
    streetStart(g, here, true);
    if (ride == Drive) {
        g.command(Command::Car);
        g.thirdPerson = true;
        g.tiltSurface = -.115;
        g.distanceFactor = .84;
    } else if (ride == Fly) {
        g.command(Command::Drone);
        V eye = g.car.pos + V{0., 111., 0.};
        if (auto a = views[camera()]; a.changed)
            g.drone = {eye, a.yaw, a.pitch};
        else if (overhead && park != V{})
            g.drone = {eye, azimuth(park - eye), asin(unit(park - eye).y)};
        else if (overhead)
            g.drone = {eye, wrap(here.yaw), -atan2(100., 83.)};
        else
            g.drone = panorama(eye, place, stop);
        g.quad.start(g.drone);
    }
    if (auto a = views[camera()]; a.changed) {
        if (ride == Drive) {
            g.panSurface = a.yaw;
            g.tiltSurface = a.pitch;
        } else if (ride == Walk) {
            g.body.yaw = a.yaw;
            g.body.pitch = a.pitch;
        }
    }
    g.traffic.neighbourhood(0., g.earth, g.active().pos, g.body.pos, g.car.pos, {}, g.car.yaw, {});
    g.toastTime = 0.;
}
void shoreTrial(Game& g, bool broadside, bool capsule) {
    equipTrial(g);
    g.system = g.route = 1;
    g.trips = 1;
    g.focus = 9;
    g.proper = 45.;
    g.earth = g.proper * g.ratio();
    // Both are ordinary player configurations. No keyframes or prescribed
    // impacts. Each hull rests on the same low ground.
    if (broadside || capsule)
        g.flight.kit.pick[Loadout::Cabin] = 4;
    if (broadside)
        g.approach.yaw = pi * .5;
    g.dock();
    for (int i = 0; i < 2; ++i) {
        Order buoy;
        buoy.scale = 1.55;
        buoy.socket = i == 0 ? Fixed : Loose;
        g.body = {{-5.85, 0., i == 0 ? -9. : -4.}, pi, 0.};
        g.body.pos.y = g.floorAt(g.body.pos);
        g.print(buoy);
    }
    Order post;
    post.face = 1;
    post.scale = 1.36;
    g.body = {{-.7, 0., 5.1}, 0., 0.};
    g.body.pos.y = g.floorAt(g.body.pos);
    g.print(post);
    g.body = {{-15.8, 0., -12.0}, 1.567, -.426};
    g.body.pos.y = g.floorAt(g.body.pos);
    g.thirdPerson = false;
    g.say(broadside ? "侧向停船    退浪后 R 回收    4 同舱迎浪"
                    : "迎浪停船    近岸浮筒已锚固    2 侧向    3 游泳");
}
void startExercise(Game& g, Exercise e, unsigned visit, V* roadGoal) {
    if (roadGoal)
        *roadGoal = {};
    equipTrial(g);
    auto parking = [&] {
        g.board();
        g.phase = Phase::Space;
        V n = unit(g.aimingPoint() - landing);
        g.ship = {landing, azimuth(n), asin(std::clamp(n.y, -1., 1.))};
        g.setParking();
    };
    auto look = [&](V dir) {
        g.flight.attitude = Quaternion::view(azimuth(dir), asin(std::clamp(dir.y, -1., 1.)));
        g.syncAttitude();
    };
    switch (e) {
    case Exercise::DockFlight:
    case Exercise::PortRoad:
    case Exercise::Mooring:
    case Exercise::HarbourWalk:
    case Exercise::WorldPorts: {
        static const int ports[] = {972, 952, 523, 1051};
        auto& coast = berths();
        const Berth* selected = &homeBerth();
        if (e == Exercise::WorldPorts && !coast.empty()) {
            Random rng{0x2d7373b1u + visit * 0x9e3779b9u};
            selected = &coast[size_t(rng.next() * coast.size())];
        } else if (e != Exercise::WorldPorts) {
            int id = ports[int(e) - int(Exercise::DockFlight)];
            for (auto& b : coast)
                if (b.port == id)
                    selected = &b;
        }
        auto& b = *selected;
        if (e == Exercise::Mooring)
            startExercise(g, Exercise::Skiff);
        double hour = e == Exercise::Mooring ? 11.19 : e == Exercise::DockFlight ? 8.24 : 15.37;
        g.earth = g.proper =
            std::fmod(86400. + (hour - 7.5 - geography(b.edge).lon * (12. / pi)) * 3600., 86400.);
        g.body = {b.point(94., 39.), b.yaw - pi * .43, -.03};
        g.car = {b.point(93., 29.), b.yaw - pi * .5};
        if (e == Exercise::Mooring) {
            if (auto pod = g.helmPod()) {
                auto& hull = g.work.pieces[pod->base];
                hull.p = b.point(102., -39.);
                hull.p.y = g.waterAt(hull.p) + .08;
                hull.yaw = b.yaw - pi * .5;
                hull.pitch = hull.bank = 0.;
                hull.v = {};
                g.attach();
                g.rideSkiff();
                g.panSurface = -.478;
                g.tiltSurface = .094;
                g.distanceFactor = 1.18;
            }
        } else if (e == Exercise::PortRoad && b.reciprocal > 0.) {
            double yaw = azimuth(-b.along);
            V p = mix(b.start, b.end, .754);
            g.car = {p + right(yaw) * 1.76, yaw};
            g.car.pos.y = g.floorAt(g.car.pos);
            g.body = {p - right(yaw) * 5.18 - forward(yaw) * 13.5, yaw};
            g.body.pos.y = g.floorAt(g.body.pos);
            g.command(Command::Car);
            g.thirdPerson = true;
            g.tiltSurface = .036;
            g.panSurface = .026;
            g.distanceFactor = .963;
        } else if (e == Exercise::DockFlight || e == Exercise::WorldPorts) {
            V eye = b.point(-149., -162., 121.);
            eye.y = std::max(eye.y, g.floorAt(eye) + 69.);
            auto aim = unit(b.point(-6., 15., 10.) - eye);
            g.command(Command::Drone);
            g.drone = {eye, azimuth(aim), asin(aim.y)};
            g.quad.start(g.drone);
        } else if (e == Exercise::HarbourWalk) {
            g.body = {b.point(96., 31.), b.yaw - pi * .446, .154};
            g.car = {b.point(89., 24.), b.yaw - pi * .5};
        }
        g.traffic.neighbourhood(0., g.earth, g.active().pos, g.body.pos, g.car.pos, {}, g.car.yaw, {});
        if (e == Exercise::WorldPorts && b.place >= 0) {
            g.say((placeName(townSites()[b.place]) + "    /    F6 换一个港口").c_str());
            return;
        }
        break;
    }
    case Exercise::Causeway:
    case Exercise::Channel:
    case Exercise::Gorge:
    case Exercise::EastBank:
    case Exercise::Escarpment: {
        // A local reference identifies the desired part of a route. The
        // exact pose follows the generated road, water and mitered joints.
        struct Landmark {
            const char* name;
            V offset;
            double hour;
        };
        static const Landmark samples[]{
            {"Hong Kong", {-1426., 0., 975.}, 14.76},     {"Hong Kong", {-1050., 0., 446.}, 10.19},
            {"Chongqing", {-1342., 0., 2418.}, 15.43},    {"New York", {1536., 0., -2545.}, 20.29},
            {"Rio de Janeiro", {850., 0., -4500.}, 8.63},
        };
        auto& mark = samples[int(e) - int(Exercise::Causeway)];
        for (auto& place : townSites()) {
            if (place.rank < 11 || place.name != mark.name)
                continue;
            V target = place.pos + mark.offset;
            auto spans = nearbyBridges(target, 436.);
            double nearest = 1.e8;
            const BridgeSpan* selected = nullptr;
            for (auto& q : spans) {
                double d = flat(q.a, target);
                if (q.first || q.last || d >= nearest)
                    continue;
                selected = &q;
                nearest = d;
            }
            if (!selected)
                continue;
            auto& span = *selected;
            auto side = span.across();
            V along{-side.z, 0., side.x};
            V centre = (span.a + span.b) * .5;
            auto direction = (place.pos - centre).Dot(along) > 0. ? along : -along;
            double yaw = azimuth(direction), sign = right(yaw).Dot(side);
            g.earth = g.proper =
                std::fmod(86400. + (mark.hour - 7.5 - place.location.lon * (12. / pi)) * 3600., 86400.);
            if (e == Exercise::Channel) {
                // Same printed hull and pontoons as the harbour launch.
                startExercise(g, Exercise::Skiff);
                if (auto pod = g.helmPod()) {
                    auto& hull = g.work.pieces[pod->base];
                    hull.p = centre + side * 43.2;
                    hull.p.y = g.waterAt(hull.p) + .08;
                    hull.yaw = azimuth(-side);
                    hull.pitch = hull.bank = 0.;
                    hull.v = {};
                    g.attach();
                    g.rideSkiff();
                    g.panSurface = .121;
                    g.tiltSurface = -.157;
                    g.distanceFactor = 1.29;
                }
            } else {
                g.body = {span.edge(sign * (span.width + .99), sign > 0. ? .92 : .08), yaw, -.04};
                g.body.pos.y = g.floorAt(g.body.pos);
            }
            g.car = {centre + right(yaw) * (span.width * .478), yaw};
            g.car.pos.y = g.floorAt(g.car.pos);
            if (e == Exercise::Causeway || e == Exercise::EastBank) {
                g.command(Command::Car);
                g.thirdPerson = true;
                g.tiltSurface = -.158;
                g.panSurface = .041;
                g.distanceFactor = .826;
            } else if (e != Exercise::Channel) {
                bool high = e == Exercise::Escarpment;
                V p = centre - direction * (high ? 121. : 78.) + side * (high ? -116. : 81.);
                p.y = std::max(centre.y + (high ? 50. : 26.), g.floorAt(p) + 21.);
                auto aim = unit(centre + direction * (high ? 46. : 31.) - p);
                g.command(Command::Drone);
                g.drone = {p, azimuth(aim), asin(aim.y)};
                g.quad.start(g.drone);
            }
            g.traffic.neighbourhood(0., g.earth, g.active().pos, g.body.pos, g.car.pos, {}, g.car.yaw, {});
            g.say(activity(e).controls);
            return;
        }
        startExercise(g, Exercise::Drive);
        return;
    }
    case Exercise::Lakes:
    case Exercise::Polders:
    case Exercise::Delta:
    case Exercise::Pass:
    case Exercise::Country: {
        // Reference points on fitted roads. A preview builds a single
        // neighbourhood. Long-range planning starts off-thread on entry.
        struct Drive {
            V p;
            double yaw, hour;
            const char* to;
        };
        const Drive route[]{{{55843.093, 3.600, -116027.319}, -.041, 15.12, "Suzhou"},
                            {{8276192.801, 3.194, -3448361.813}, .013, 9.08, "Rotterdam"},
                            {{5253416.615, 5.498, -6562392.074}, 1.852, 16.21, "Alexandria"},
                            {{640131.078, 466.682, -5002123.267}, -1.991, 14.13, "Pune"}};
        bool shuffle = e == Exercise::Country;
        auto road = route[shuffle ? 0 : int(e) - int(Exercise::Lakes)];
        V target{};
        Random random{0xf7ab9543u + visit * 0x9e3779b9u};
        if (shuffle)
            for (int attempt = 0; attempt < 13; ++attempt) {
                Town hub = roadsideJunction(random.next());
                if (!hub.exists())
                    break;
                int first = int(random.next() * 25);
                for (int k = 0; k < 25; ++k) {
                    int index = (first + k) % 25;
                    if (index == 12)
                        continue;
                    Town from = district(hub.i + index % 5 - 2, hub.j + index / 5 - 2);
                    if (!from.exists() || flat(from.p, hub.p) < 2800.)
                        continue;
                    auto link = throughRoad(from, hub);
                    if (link.path.size() < 55)
                        continue;
                    // Clear sightline and a straight first stretch for a
                    // stationary car. The next corner is up to the player.
                    for (size_t n = link.path.size() / 2; n + 7 < link.path.size(); n += 3) {
                        V p = link.path[n], f = unit(link.path[n + 2] - p);
                        if (flat(p, hub.p) > 3950. || flat(p, hub.p) < 535. ||
                            f.Dot(unit(link.path[n + 5] - p)) < .997 ||
                            f.Dot(unit(p - link.path[n - 2])) < .997 || std::abs(f.y) > .064)
                            continue;
                        auto sample = roadSample(p);
                        if (!sample.paved() || sample.junction < 39. || std::abs(roadLevel(p) - p.y) > .21)
                            continue;
                        road = {p, azimuth(f), random.range(8.36, 16.73), nullptr};
                        target = hub.p;
                        break;
                    }
                    if (!road.to)
                        break;
                }
                if (!road.to)
                    break;
            }
        if (road.to) {
            auto& ids = matchPlace(road.to);
            if (!ids.empty())
                target = townSites()[ids.front()].pos;
        }
        V p = road.p;
        double yaw = road.yaw;
        auto lane = roadSample(p);
        if (!lane.paved() || target == V{}) {
            startExercise(g, Exercise::Drive);
            return;
        }
        if (roadGoal)
            *roadGoal = target;
        g.earth = g.proper =
            std::fmod(86400. + (road.hour - 7.5 - geography(p).lon * 12. / pi) * 3600., 86400.);
        g.car = {p + right(yaw) * 1.52, yaw};
        auto seat = [&](V here) { return g.floorAt(here + V(0., .19, 0.)); };
        g.car.pos.y = seat(g.car.pos);
        g.body = {p + right(yaw) * 3.24 - forward(yaw) * 9.12, yaw, -.052};
        g.body.pos.y = seat(g.body.pos);
        g.command(Command::Car);
        g.thirdPerson = true;
        g.tiltSurface = -.175;
        g.panSurface = .025;
        g.distanceFactor = .93;
        g.traffic.neighbourhood(0., g.earth, g.car.pos, g.body.pos, g.car.pos, {}, g.car.yaw, {});
        g.say(activity(e).controls);
        return;
    }
    case Exercise::Arcades:
    case Exercise::Crossroads:
    case Exercise::Esplanade:
    case Exercise::Rooftops:
    case Exercise::Backstreet: {
        // All origins are in ordinary, navigable districts. A visit changes
        // the street and the local hour, never the world beneath a saved car.
        static const StreetStop samples[]{
            {{5135232., 0., -6658183.},
             pi,
             8.25,
             {5135236.32, 0., -6658194.55},
             {5135243., 192.99, -6658177.01}},
            {{339744., 0., 1691008.}, 0., 16.53},
            {{9734688., 0., -4592927.},
             0.,
             15.375,
             {9734683.68, 0., -4592913.},
             {9734677., 46.99, -4592932.99}},
            {{-1243392., 0., -2634848.}, -pi * .5, 15.75},
        };
        const bool random = e == Exercise::Backstreet;
        StreetStop entry = random ? samples[0] : samples[int(e) - int(Exercise::Arcades)];
        int place = -1;
        if (random) {
            Random r{0x9340c27du + visit * 0x9e3779b9u};
            auto& sites = townSites();
            size_t start = size_t(r.next() * sites.size());
            for (size_t n = 0, attempts = 0; n < sites.size() && attempts < 9 && place < 0; ++n) {
                size_t index = (start + n) % sites.size();
                auto& city = sites[index];
                if (city.field < 0 || std::abs(city.location.lat) > 1.19)
                    continue;
                ++attempts;
                double angle = r.range(0., 2. * pi);
                auto pages = cityPages(city.pos + forward(angle) * r.range(1400., 2490.), 30.);
                for (auto& page : pages) {
                    auto count = page->primary();
                    auto first = size_t(r.next() * count);
                    if (((visit & 7u) == 2u && parkWalk(*page, r, visit, entry)) ||
                        ((visit & 7u) != 7u && streetWalk(*page, first, r, entry))) {
                        place = page->place >= 0 ? page->place : int(index);
                        break;
                    }
                    for (size_t j = 0; j < count; ++j) {
                        const auto& b = page->blocks[(first + j) % count];
                        if (!b.verge || b.apron)
                            continue;
                        auto roads = page->edges(b.cell);
                        int k = int(r.next() * 4.);
                        for (int count = 0; count < 4; ++count, k = (k + 1) % 4) {
                            if (!(roads & (1u << k)))
                                continue;
                            V normal = k < 2 ? V(k ? 1. : -1., 0., 0.) : V(0., 0., k == 3 ? 1. : -1.);
                            V mid = page->origin(b.cell) + normal * (.5 * CityPage::step);
                            double yaw = azimuth(normal) - .5 * pi;
                            V car = mid + normal * 1.335 - forward(yaw) * 22.;
                            V body = mid + normal * 3.89 - forward(yaw) * 9.;
                            car.y = earthFloor(car.x, car.z);
                            body.y = earthFloor(body.x, body.z);
                            if (!roadSample(car).paved() || districtObstacle(car, 1.14) ||
                                districtObstacle(body, .48) || body.y < 1.7 || car.y < 1.7)
                                continue;
                            entry = {mid, yaw, r.range(8.86, 17.61)};
                            place = page->place >= 0 ? page->place : int(index);
                            break;
                        }
                        if (place >= 0)
                            break;
                    }
                    if (place >= 0)
                        break;
                }
            }
        }
        streetStart(g, entry, random);
        if (e == Exercise::Crossroads) {
            g.command(Command::Car);
            g.thirdPerson = true;
            g.tiltSurface = .102;
            g.panSurface = -.102;
            g.distanceFactor = .801;
        } else if (e == Exercise::Rooftops) {
            g.command(Command::Drone);
            g.droneCharge = 65.;
            // Bangkok. The approach looks over the river ward toward pad 51.
            V target = entry.centre + V{24., 10.54, -21.};
            V eye = target + V{39., 80., -26.};
            eye.y = std::max(target.y, g.floorAt(eye)) + 54.;
            target.y += 7.8;
            auto sight = unit(target - eye);
            g.drone = {eye, azimuth(sight), asin(sight.y)};
            g.quad.start(g.drone);
        }
        g.traffic.neighbourhood(0., g.earth, g.active().pos, g.body.pos, g.car.pos, {}, g.car.yaw, {});
        if (place >= 0) {
            g.say((townSites()[place].name + "    /    C 汽车    V 无人机    M 地图").c_str());
            return;
        }
        break;
    }
    case Exercise::Bay:
    case Exercise::Bends:
    case Exercise::Verge:
    case Exercise::Parks:
    case Exercise::FirstLight: {
        constexpr const char* names[]{"Hong Kong", "Shanghai", "Sydney", "Tokyo", "New York"};
        constexpr double hours[]{14.79, 15.82, 10.71, 15.31, 8.14};
        int index = int(e) - int(Exercise::Bay);
        for (auto& place : townSites()) {
            if (place.name != names[index] || place.rank < 11)
                continue;
            auto t = district(int(floor(place.pos.x / townPitch + .5)),
                              int(floor((place.pos.z - townOffset) / townPitch + .5)));
            auto fringe = suburbs(t);
            if (fringe->streets.empty())
                continue;
            V p{}, front{};
            double best = -1.e12;
            for (auto& street : fringe->streets) {
                if (street.parent >= 0)
                    continue;
                auto& path = street.path;
                for (size_t k = 3; k + 4 < path.size(); ++k) {
                    V pos = path[k];
                    V dir = path[k + 3] - pos;
                    dir.y = 0.;
                    if (length(dir) < 21.)
                        continue;
                    dir = unit(dir);
                    double facing = unit(t.p - pos).Dot(dir);
                    double straight = unit(path[k + 1] - pos).Dot(dir) + unit(path[k + 2] - pos).Dot(dir);
                    double score = facing * 1.79 + straight * 61. + (t.p - pos).GetLength() * .0008;
                    if (score > best) {
                        best = score;
                        p = pos;
                        front = dir;
                    }
                }
            }
            if (best < -100.)
                continue;
            double yaw = azimuth(front);
            g.earth = g.proper =
                std::fmod(86400. + (hours[index] - 7.5 - place.location.lon * (12. / pi)) * 3600., 86400.);
            g.car = {p + right(yaw) * 1.37, yaw};
            g.car.pos.y = surfaceHeight(0, g.car.pos.x, g.car.pos.z);
            g.body = {p + right(yaw) * 3.97 - front * 8.72, yaw - .27, -.052};
            g.body.pos.y = g.floorAt(g.body.pos);
            if (e == Exercise::Bends || e == Exercise::FirstLight) {
                g.command(Command::Car);
                g.thirdPerson = true;
                g.tiltSurface = -.153;
                g.panSurface = .041;
                g.distanceFactor = .82;
            } else if (e == Exercise::Bay || e == Exercise::Parks) {
                V aim = t.p - p;
                aim.y = 0.;
                V eye = p - unit(aim) * (e == Exercise::Bay ? 128. : 40.);
                if (e == Exercise::Bay) {
                    double closest = 1.e9;
                    for (int b = -21; b <= 21; ++b)
                        for (int a = -21; a <= 21; ++a) {
                            V q = t.point(a * 72., b * 72.);
                            auto water = coastalSurvey(q.x, q.z);
                            if (water.mapped * water.water < .94 || naturalElevation(q.x, q.z) > -2.)
                                continue;
                            V front = unit(t.p - q);
                            double weight = std::abs(flat(q, t.p) - 1080.) + .043 * flat(q, p);
                            for (double d : {210., 390., 547.}) {
                                V c = q + front * d;
                                if (naturalElevation(c.x, c.z) > -2.)
                                    weight += 226.;
                            }
                            if (weight < closest) {
                                closest = weight;
                                eye = q;
                            }
                        }
                }
                eye.y = t.p.y + (e == Exercise::Bay ? 173. : 109.);
                aim = unit(t.p - eye);
                g.command(Command::Drone);
                g.drone = {eye, azimuth(aim), asin(aim.y) - .112};
                g.quad.start(g.drone);
            }
            g.traffic.neighbourhood(0., g.earth, g.active().pos, g.body.pos, g.car.pos, {}, g.car.yaw, {});
            g.say(activity(e).controls);
            return;
        }
        startExercise(g, Exercise::Boulevard);
        return;
    }
    case Exercise::Prairie:
    case Exercise::Forest:
    case Exercise::Dunes:
    case Exercise::Summit:
    case Exercise::Foothills:
        startSurvey(g, int(e) - int(Exercise::Prairie), false);
        break;
    case Exercise::Boulevard:
    case Exercise::Gardens:
    case Exercise::Metropolis:
    case Exercise::NightStreet:
    case Exercise::Roam: {
        auto& places = townSites();
        Town t = district(0, e == Exercise::Gardens ? 1 : 0);
        const bool flight = e == Exercise::Metropolis, night = e == Exercise::NightStreet;
        if ((flight || night || e == Exercise::Roam) && !places.empty()) {
            Random draw{0xca7e91a7u + visit * 0x9e3779b9u};
            size_t first = e == Exercise::Roam ? size_t(draw.next() * places.size()) : 0;
            for (size_t n = 0; n < places.size(); ++n) {
                const auto& q = places[(first + n) % places.size()];
                if (flight  ? q.name != "Shanghai"
                    : night ? q.name != "New York"
                            : (q.rank < 8 || std::abs(q.location.lat) > 1.18))
                    continue;
                auto s = district(int(floor(q.pos.x / townPitch + .5)),
                                  int(floor((q.pos.z - townOffset) / townPitch + .5)));
                if (s.exists() && s.place >= 0 && flat(q.pos, s.p) < .1) {
                    t = s;
                    break;
                }
            }
        }
        double lon = geography(t.p).lon;
        g.earth = g.proper = std::fmod(86400. + ((night    ? 21.43
                                                  : flight ? 14.53
                                                           : 15.18) -
                                                 7.5 - lon * (12. / pi)) *
                                                    3600.,
                                       86400.);
        double z = e == Exercise::Boulevard ? t.halfZ() + 58. : std::min(.72 * t.halfZ(), 94.);
        g.car = {t.point(2.27, z), t.yaw};
        g.car.pos.y = surfaceHeight(0, g.car.pos.x, g.car.pos.z);
        const double walk = t.avenue.pairs > 1 ? t.mainWidth(0) + 1.25 : 4.72;
        g.body = {t.point(walk, 21.), t.yaw - .48, -.035};
        g.body.pos.y = g.floorAt(g.body.pos);
        if (flight) {
            g.command(Command::Drone);
            g.drone = {t.point(1., 174.) + V(0., 131., 0.), t.yaw - .21, -.491};
            g.quad.start(g.drone);
        } else if (night || e == Exercise::Boulevard) {
            g.command(Command::Car);
            g.thirdPerson = true;
            g.tiltSurface = -.13;
            g.panSurface = night ? .045 : -.16;
            g.distanceFactor = .85;
        }
        g.traffic.neighbourhood(0., g.earth, g.active().pos, g.body.pos, g.car.pos, {}, g.car.yaw, {});
        if (e == Exercise::Roam && t.place >= 0) {
            g.say((places[t.place].name + "    /    C 汽车    V 无人机    M 地图").c_str());
            return;
        }
        break;
    }
    case Exercise::Drive:
        g.car.pos.x += 2.26;
        g.command(Command::Car);
        g.thirdPerson = true;
        g.tiltSurface = -.12;
        g.panSurface = -.24;
        g.distanceFactor = .78;
        break;
    case Exercise::Quad: {
        g.earth = g.proper = 940.;
        g.command(Command::Drone);
        const auto lot = harbourLot(0);
        g.drone = {lot.centre + V(0., lot.size.y + 1.8 + g.quad.spec().skids, 0.), -1.12, 0.};
        g.thirdPerson = true;
        g.tiltSurface = -.35;
        g.quad.start(g.drone);
        g.switchMotors();
        g.quad.speed.fill(0.);
        g.quad.requested = 0.;
        break;
    }
    case Exercise::Ski:
        g.earth = g.proper = 73050.;
        g.lastDelivery = 20;
        g.enterPeaks();
        g.changeSkis(true, 2);
        g.thirdPerson = true;
        break;
    case Exercise::Skiff: {
        g.waterTrial();
        Order a;
        a.product = JetPod;
        g.print(a);
        for (int side : {-1, 1}) {
            Order o;
            o.product = Float;
            o.parent = 1;
            o.socket = side < 0 ? Port : Starboard;
            o.along = -.21;
            g.print(o);
        }
        // Let the supports settle on the live water surface before boarding.
        for (int t = 0; t < 156; t++)
            g.step({});
        g.command(Command::Use);
        g.command(Command::Battery);
        g.thirdPerson = true;
        g.panSurface = -.45;
        g.tiltSurface = -.21;
        break;
    }
    case Exercise::Print:
        g.body = {{.4, 0., 21.}, 0., -.16};
        g.toastTime = 0.;
        return;
    case Exercise::Launch:
        g.startLaunch();
        return;
    case Exercise::Orbit:
        parking();
        g.say("试飞   /   Tab 驾驶舱    O 变轨    F 飞向虫洞    F6 返回");
        return;
    case Exercise::Entry:
        parking();
        g.startEntry({{0., bodies[3].radiusKm + 100., 0.}, {7.734, -.184, 0.}});
        g.descent.guide = false;
        g.tiltShip = -.43;
        break;
    case Exercise::Descent:
        g.moonTrial();
        return;
    case Exercise::Rover:
        g.moonPractice(2);
        g.parkRock();
        g.command(Command::Car);
        g.thirdPerson = true;
        g.panSurface = -.45;
        g.tiltSurface = -.18;
        break;
    case Exercise::Saturn:
    case Exercise::Passage: {
        parking();
        g.pursueGate(false);
        g.drive.gear = 0;
        V target = saturnMouth(g.earth);
        V host = unit(positionOf(6, g.earth) - target);
        V dir = unit(host - right(azimuth(host)) * .48);
        V drift = saturnMouth(g.earth + .5) - saturnMouth(g.earth - .5);
        g.cruisePos = target - dir * (e == Exercise::Saturn ? 2230. : mouthKm);
        g.cruiseVector = drift + dir * 46.;
        g.velocity = length(g.cruiseVector);
        look(dir);
        if (e == Exercise::Passage) {
            g.velocity = length(g.cruiseVector - drift);
            g.cruiseVector = {};
            g.cross(gate - dir * throat, dir);
            g.passage.trim = false;
            g.through(3.8);
        }
        break;
    }
    case Exercise::Hole:
    case Exercise::Approach:
        g.system = g.route = 1;
        g.trips = 1;
        g.earth = 14500.;
        g.proper = 11300.;
        g.focus = 9;
        parking();
        g.toGate = false;
        if (e == Exercise::Approach) {
            g.startVertical(false);
            return;
        }
        g.startCruise();
        g.cruisePos = unit(V(.773, 0., -.631)) * g.orbitTarget();
        g.cruiseVector = {};
        g.velocity = 0.;
        look(g.shadowCone().axis);
        g.centreShadow();
        break;
    case Exercise::AvenueDay:
    case Exercise::AvenueWest:
    case Exercise::AvenueNight:
    case Exercise::AvenueFlight: {
        const bool evening = e == Exercise::AvenueNight, fly = e == Exercise::AvenueFlight;
        const auto& ids = matchPlace(evening ? "Beijing" : e == Exercise::AvenueWest ? "Berlin" : "Shanghai");
        if (ids.empty()) {
            startExercise(g, fly ? Exercise::Quad : Exercise::Drive);
            return;
        }
        const auto p = townSites()[ids.front()].pos;
        auto t = district(int(floor(p.x / townPitch + .5)), int(floor((p.z - townOffset) / townPitch + .5)));
        if (!t.exists() || t.place != ids.front() || t.avenue.pairs < 2) {
            startExercise(g, fly ? Exercise::Quad : Exercise::Drive);
            return;
        }
        // Row 2 is a full-width block. Start in the through lane, with
        // the operator on the sidewalk rather than in the next lane.
        const double z = .622 * t.zStreet(3) + .378 * t.zStreet(2);
        double hour = evening ? 21.4306 : e == Exercise::AvenueDay ? 14.5062 : (fly ? 10.4 : 10.6573);
        g.earth = g.proper = std::fmod(86400. + (hour - 7.5 - geography(t.p).lon * 12. / pi) * 3600., 86400.);
        g.car = {t.point(Avenue::offset(0), z), t.yaw};
        g.car.pos.y = g.floorAt(g.car.pos);
        g.body = {t.point(t.mainWidth(2) + 1.25, z + 6.), t.yaw - .49, -.044};
        g.body.pos.y = g.floorAt(g.body.pos);
        if (fly) {
            const double branch = t.zStreet(t.avenue.core);
            V eye = t.point(-31., branch - 57.) + V(0., 96., 0.);
            eye.y = std::max(eye.y, g.floorAt(eye) + 57.);
            V aim = unit(t.point(0., branch) + V(0., 1., 0.) - eye);
            g.command(Command::Drone);
            g.drone = {eye, azimuth(aim), asin(aim.y)};
            g.quad.start(g.drone);
        } else {
            g.command(Command::Car);
            g.thirdPerson = true;
            g.tiltSurface = -.13;
            g.distanceFactor = .85;
        }
        g.traffic.neighbourhood(0., g.earth, g.active().pos, g.body.pos, g.car.pos, {}, g.car.yaw, {});
        break;
    }
    case Exercise::ShopWalk: {
        StreetStop s{{32352., 0., -46598.}, 0., 20.87, {32358.33, 0., -46563.95}, {32362.5, 5.74, -46554.01}};
        streetStart(g, s, true);
        g.traffic.neighbourhood(0., g.earth, g.active().pos, g.body.pos, g.car.pos, {}, g.car.yaw, {});
        break;
    }
    case Exercise::RangeWalk:
        g.expedition(spaceport(1).place);
        g.body.pos = spaceport(1).deck + V(32., 0., 8.5);
        g.body.pos.y = RangeDeck::top;
        g.body.yaw = azimuth({-32., 0., -12.});
        g.body.pitch = .36;
        break;
    case Exercise::RedTwilight:
    case Exercise::RedRover:
    case Exercise::RedDark: {
        g.system = g.route = 2;
        g.trips = 3;
        g.returned = g.sampled = true;
        if (e == Exercise::RedDark) {
            g.survey = 3;
            // Surveyed, level ground with a clear walk out from the ship.
            // The star is 33 degrees below the horizon here. Aim the player
            // at the Galactic centre above the plain.
            double slope;
            bool unstable;
            g.approach.parking = g.landingGround({-6096158., 0., -3568544.}, 0., slope, unstable);
            g.earth = g.proper = bodies[12].periodDays * 3600.;
        }
        g.dock();
        if (e == Exercise::RedTwilight) {
            g.command(Command::Drone);
            g.drone = {g.body.pos + V(0., 126., 0.), azimuth(redDwarf), .177};
            g.quad.start(g.drone);
        } else if (e == Exercise::RedRover) {
            g.body.yaw = pi;
            Order a;
            a.product = Rover;
            if (g.print(a)) {
                Order panel;
                panel.product = Collector;
                panel.parent = g.work.pieces.front().id;
                panel.socket = Roof;
                g.print(panel);
                g.body.pos += V(-5.92, 0., 1.46);
                g.body.pos.y = g.floorAt(g.body.pos);
                g.command(Command::Car);
                g.panSurface = .777;
                g.tiltSurface = .072;
                g.thirdPerson = true;
            }
        } else {
            auto centre =
                surveyTangent(g.location()).local(remoteFrame(2, g.earth).local(unit({-.055, -.485, -.873})));
            g.body.yaw = azimuth(centre);
            g.body.pitch = .345;
        }
        break;
    }
    case Exercise::MarsOrbit:
    case Exercise::MarsEntry:
    case Exercise::MarsFinal:
    case Exercise::MarsRover:
    case Exercise::MarsDusk:
        g.marsPractice(int(e) - int(Exercise::MarsOrbit));
        break;
    case Exercise::RelayDrive:
    case Exercise::CameraRun: {
        g.setFreeDrive(true);
        const auto a = g.traffic.vehicle(3);
        g.body = {a.pos - forward(a.yaw) * 9. + right(a.yaw) * 3., wrap(a.yaw - .32), -.095};
        g.body.pos.y = g.floorAt(g.body.pos);
        if (e == Exercise::CameraRun) {
            g.mode = Mode::Drone;
            g.drone = {a.centre() - forward(a.yaw) * 18. + V(0., 12., 0.), a.yaw, atan2(-12., 18.)};
            g.quad.start(g.drone);
            g.thirdPerson = false;
        }
        break;
    }
    case Exercise::BusStop: {
        g.setFreeDrive(true);
        auto b = busMotor(homeBerth());
        g.body.pos = b.pos + V(0., 0., 3.);
        if (!g.takeWheel({b}))
            throw std::runtime_error("bus departure");
        g.thirdPerson = true;
        g.tiltSurface = -.19;
        g.distanceFactor = 1.28;
        break;
    }
    case Exercise::TimeTrial:
        g.setFreeDrive(true);
        g.car = g.traffic.pose(0);
        g.traffic.withdrawn = (1u << Traffic::count) - 1;
        g.command(Command::Car);
        g.changeCoach(7);
        g.thirdPerson = true;
        g.tiltSurface = -.126;
        g.distanceFactor = 1.04;
        break;
    case Exercise::CourierYard:
        g.setFreeDrive(true);
        g.body = {{.11, .0, -7.26}, .55, -.41};
        g.body.pos.y = g.floorAt(g.body.pos);
        g.relay.connected = true;
        break;
    case Exercise::StreetScan:
        startExercise(g, Exercise::AvenueDay);
        g.setFreeDrive(true);
        if (auto message = g.chooseRide(MotorSkin::Inspection))
            throw std::runtime_error(message);
        break;
    case Exercise::ValleySurvey:
        startExercise(g, Exercise::AvenueFlight);
        g.setFreeDrive(true);
        break;
    case Exercise::NightWatch:
        startExercise(g, Exercise::AvenueNight);
        g.setFreeDrive(true);
        g.kit.mode = FieldKit::LowLight;
        g.kit.mount = 1;
        break;
    case Exercise::Woodland:
        startSurvey(g, 1, true);
        g.setFreeDrive(true);
        if (auto message = g.chooseRide(3, {.73, .372, .095}))
            throw std::runtime_error(message);
        break;
    case Exercise::SpotPark:
        startExercise(g, Exercise::AvenueDay);
        g.setFreeDrive(true);
        break;
    case Exercise::RainDrive:
    case Exercise::RainCab:
    case Exercise::RainSquare:
    case Exercise::RainBus:
    case Exercise::RainSky: {
        Exercise place = e == Exercise::RainDrive    ? Exercise::AvenueDay
                         : e == Exercise::RainCab    ? Exercise::AvenueNight
                         : e == Exercise::RainSquare ? Exercise::ShopWalk
                         : e == Exercise::RainBus    ? Exercise::Pass
                                                     : Exercise::AvenueWest;
        startExercise(g, place);
        g.setFreeDrive(true);
        g.rain.set(e == Exercise::RainSky   ? Rain::Clearing
                   : e == Exercise::RainBus ? Rain::Drizzle
                                            : Rain::Shower,
                   true);
        if (e == Exercise::RainCab)
            g.thirdPerson = false;
        if (e == Exercise::RainBus)
            if (auto msg = g.chooseRide(MotorSkin::Shuttle))
                throw std::runtime_error(msg);
        break;
    }
    case Exercise::EchoStrand:
        g.system = g.route = 1;
        g.trips = 1;
        g.dock();
        g.earth = g.proper = 0.;
        g.body = {{6.7, 0., 15.}, pi - .02, .23};
        g.body.pos.y = g.floorAt(g.body.pos);
        break;
    case Exercise::Swell:
        g.system = g.route = 1;
        g.trips = 1;
        g.dock();
        g.proper = 39.;
        g.earth = g.proper * g.ratio();
        g.body = {{1., 0., 104.}, pi, .13};
        g.body.pos.y = g.waterAt(g.body.pos) - 1.42;
        g.thirdPerson = true;
        g.distanceFactor = 1.79;
        break;
    default:
        return;
    }
    g.say(activity(e).controls);
}
} // namespace tide
