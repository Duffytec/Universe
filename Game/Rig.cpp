#include "World.h"

namespace tide {
namespace {
const V rise(0, 1, 0);
V yawed(V v, double yaw) {
    return right(yaw) * v.x + rise * v.y - forward(yaw) * v.z;
}
double support(const Piece& p, V n) {
    return .5 * (p.size.x * std::abs(n.Dot(right(p.twist))) + p.size.z * std::abs(n.Dot(forward(p.twist))));
}
bool intersect(const Piece& a, const Piece& b) {
    V d = b.offset - a.offset;
    // Half a millimetre of tolerance at a flush seam. The enclosing box
    // is intentionally conservative for imported hollow or concave parts.
    if (std::abs(d.y) + .0005 >= .5 * (a.size.y + b.size.y))
        return false;
    for (auto n : {right(a.twist), forward(a.twist), right(b.twist), forward(b.twist)})
        if (std::abs(d.Dot(n)) + .0005 >= support(a, n) + support(b, n))
            return false;
    return true;
}
const char* connection(Piece& p, const Piece& b) {
    auto& a = p.order;
    double c = std::abs(cos(a.yaw)), s = std::abs(sin(a.yaw));
    double dx = (b.size.x + c * p.size.x + s * p.size.z) * .5;
    double dz = (b.size.z + c * p.size.z + s * p.size.x) * .5;
    double dy = (b.size.y + p.size.y) * .5;
    bool lateral = a.socket == Port || a.socket == Starboard;
    bool deck = a.socket == Roof || a.socket == Belly;
    double width = .5 * (lateral ? b.size.z : b.size.x);
    double height = .5 * (deck ? b.size.z : b.size.y);
    if (std::abs(a.along) > width + .0001 || std::abs(a.across) > height + .0001)
        return "安装点已移出接触面";
    V local;
    if (deck)
        local = {a.along, a.socket == Belly ? -dy : dy - (b.rover() ? .53 : 0.), -a.across};
    else if (lateral)
        local = {a.socket == Port ? -dx : dx, a.across, -a.along};
    else
        local = {a.along, a.across, a.socket == Nose ? -dz : dz};
    p.offset = b.offset + yawed(local, b.twist);
    p.twist = wrap(b.twist + a.yaw);
    return nullptr;
}
} // namespace
const char* const orientations[faces] = {"Y+", "Z+", "X+", "Y-", "Z-", "X-"};
bool orientable(int product) {
    return product == Float || product == Plate || product == Girder || product >= Custom;
}
V mountSize(V size, int face) {
    if (face == 1 || face == 4)
        std::swap(size.z, size.y);
    if (face == 2 || face == 5)
        std::swap(size.x, size.y);
    return size;
}
bool Workshop::contains(int parent, int id) const {
    if (!parent)
        return false;
    auto* p = find(id);
    for (int depth = 0; p && depth <= maxDepth; depth++) {
        if (p->id == parent)
            return true;
        p = p->link < 0 ? nullptr : &pieces[p->link];
    }
    return false;
}
const char* composeRig(std::vector<Piece>& parts, bool validate) {
    const int n = int(parts.size());
    if (n > maxObjects)
        return "先回收闲置部件";
    std::array<unsigned char, maxObjects> seen{};
    auto resolve = [&](auto&& visit, int i, int depth) -> const char* {
        if (depth > maxDepth)
            return "最多十二层连接";
        if (seen[i] == 2)
            return nullptr;
        if (seen[i] == 1)
            return "不能将组件安装到自身";
        seen[i] = 1;
        Piece& p = parts[i];
        auto& a = p.order;
        if (a.socket < Loose || a.socket >= Sockets || a.face < 0 || a.face >= faces ||
            (!orientable(a.product) && a.face) ||
            !(std::abs(a.along) <= 6. && std::abs(a.across) <= 6. && std::abs(a.yaw) <= pi + .00001))
            return "安装参数无效";
        p.first = p.next = p.link = -1;
        p.helm = -1;
        p.obstructed = false;
        p.inertia = {};
        p.top = p.foot = p.size.y * .5;
        p.reach = .5 * std::max(p.size.x, p.size.z);
        p.load = 0.;
        p.depth = 0;
        p.centreMass = {};
        p.volume = p.displaced;
        if (a.socket >= Roof) {
            for (int j = 0; j < n; ++j)
                if (parts[j].id == a.parent) {
                    p.link = j;
                    break;
                }
            if (p.link < 0 || parts[p.link].site != p.site)
                return "请先选择同一区域的安装件";
            if (auto reason = visit(visit, p.link, depth + 1))
                return reason;
            auto& b = parts[p.link];
            p.depth = b.depth + 1;
            if (p.depth > maxDepth)
                return "最多十二层连接";
            if (p.rover())
                return "勘探车需要可移动底盘";
            p.base = b.base;
            if (auto reason = connection(p, b))
                return reason;
        } else if (a.parent)
            return "根部不应有上级";
        else if (a.socket == Hull) {
            p.base = -1;
            p.offset = {a.along, .5 * p.size.y, -a.across};
            p.twist = a.yaw;
        } else {
            p.base = i;
            p.offset = {};
            p.twist = 0.;
            if (a.along != 0. || a.across != 0.)
                return "地面放置无需安装偏移";
        }
        seen[i] = 2;
        return nullptr;
    };
    for (int i = 0; i < n; ++i)
        if (auto reason = resolve(resolve, i, 0))
            return reason;
    double cargo = 0.;
    for (int i = 0; i < n; ++i) {
        auto& p = parts[i];
        for (int j = p.link; j >= 0; j = parts[j].link)
            parts[j].load += p.kg;
        // The battery and pumps sit inside the two submerged runners.
        if (!p.onboard() && p.order.product == JetPod)
            parts[p.base].centreMass.y -= p.kg * .244;
        if (p.onboard()) {
            cargo += p.kg;
            V a = p.offset;
            if (cargo > 6200. + 1.e-6)
                return "超出货架 6200 kg 承重";
            if (validate && (std::abs(a.x) + support(p, {1., 0., 0.}) > 1.9001 ||
                             std::abs(a.z) + support(p, {0., 0., 1.}) > 2.3001 ||
                             a.y + .5 * p.size.y > 2.3001 || a.y - .5 * p.size.y < -.0001))
                return "超出货架 3.8 x 2.3 x 4.6 m";
        } else if (p.base != i) {
            auto& base = parts[p.base];
            p.next = base.first;
            base.first = i;
            base.volume += p.displaced;
            base.top = std::max(base.top, p.offset.y + .5 * p.size.y);
            base.foot = std::max(base.foot, -p.offset.y + .5 * p.size.y);
            base.centreMass += p.offset * p.kg;
            base.reach = std::max(base.reach, hypot(p.offset.x, p.offset.z) + .5 * hypot(p.size.x, p.size.z));
            if (base.reach > 15. || base.foot + base.top > 18.)
                return "组合件超出操作范围";
            if (validate && base.rover() && base.foot > base.size.y * .5 + .001)
                return "部件低于车轮接地点";
        }
        if (validate) {
            for (int j = 0; j < i; j++) {
                const auto& q = parts[j];
                if (p.base != q.base || i == q.link || j == p.link)
                    continue;
                if (intersect(p, q))
                    return "部件相交，调整安装偏移";
            }
        }
    }
    for (auto& p : parts) {
        if (p.root())
            p.centreMass *= 1. / p.mass();
        if (p.link >= 0 && p.mass() > 5000.00001)
            return "连接件载荷超过 5000 kg";
    }
    // Cache the diagonal of the inertia tensor in root coordinates. Rebuild
    // only on assembly edits. Include the rotated size of imported parts and
    // the parallel-axis contribution from off-centre payloads.
    for (int i = 0; i < n; ++i) {
        auto& p = parts[i];
        if (p.onboard())
            continue;
        auto& b = parts[p.base];
        if (p.order.product == JetPod) {
            if (b.rover() || b.fixed())
                return "喷泵需要可漂浮的底盘";
            if (b.helm >= 0)
                return "同一船体已有驾驶台";
            b.helm = i;
            // Reserve the seated torso, helmet and the handlebar sweep. A
            // blocked mount can still be printed, towed, salvaged or moved.
            Piece suit;
            suit.size = {.77, 1.113, 1.023};
            suit.offset = p.offset + yawed({0., .781, .054}, p.twist);
            suit.twist = p.twist;
            for (const auto& other : parts)
                if (other.base == p.base && other.id != p.id && intersect(other, suit)) {
                    p.obstructed = true;
                    break;
                }
        }
        V d = p.offset - b.centreMass;
        if (p.order.product == JetPod)
            d.y -= .244;
        double c = cos(p.twist), s = sin(p.twist);
        double x = p.size.x * p.size.x / 12., z = p.size.z * p.size.z / 12.;
        double xx = d.x * d.x + x * c * c + z * s * s;
        double yy = d.y * d.y + p.size.y * p.size.y / 12.;
        double zz = d.z * d.z + x * s * s + z * c * c;
        b.inertia += V(yy + zz, xx + zz, xx + yy) * p.kg;
    }
    return nullptr;
}
V riderOffset(const Piece& pod) {
    return pod.offset + V(-sin(pod.twist) * .235, .427, cos(pod.twist) * .235);
}
Flotation flotation(const std::vector<Piece>& parts) {
    const Piece *base = nullptr, *seat = nullptr;
    for (const auto& p : parts)
        if (p.order.product == JetPod && p.base >= 0) {
            seat = &p;
            break;
        }
    Flotation out;
    if (!seat)
        return out;
    for (const auto& p : parts)
        if (p.root() && p.base == seat->base) {
            base = &p;
            break;
        }
    if (!base || base->helm < 0)
        return out;
    out.obstructed = seat->obstructed;
    out.capacity = 1.025 * base->volume;
    out.mass = base->mass() + PumpDrive::pilotMass;
    out.centre = (base->centreMass * base->mass() + riderOffset(*seat) * PumpDrive::pilotMass) / out.mass;
    if (!out.floats())
        return out;
    // Match footprint()'s columns, including the two hollow runners. The
    // pilot and the foam above the saddle do not increase sealed volume.
    auto columns = [&](double y, auto&& add) {
        for (const auto& p : parts) {
            if (p.base != seat->base || p.displaced <= 0.)
                continue;
            bool pump = p.order.product == JetPod;
            double h = pump ? .56 : p.size.y;
            double low = p.offset.y - (pump ? .20 : 0.) - .5 * h;
            double wet = saturate((y - low) / h);
            double kg = p.displaced * 1.025;
            add(p, kg * wet, low + .5 * h * wet, wet > 0. && wet < 1. ? kg / h : 0.);
        }
    };
    double low = -base->foot, high = base->top;
    for (int i = 0; i < 32; ++i) {
        double y = .5 * (low + high), carried = 0.;
        columns(y, [&](const Piece&, double kg, double, double) { carried += kg; });
        (carried >= out.mass ? high : low) = y;
    }
    out.waterline = .5 * (low + high);
    out.draft = out.waterline + base->foot;
    V beam = right(seat->twist);
    double area = 0., first = 0., second = 0.;
    columns(out.waterline, [&](const Piece& p, double kg, double y, double slope) {
        out.buoyancy += V(p.offset.x, y, p.offset.z) * kg;
        // d(weight displaced)/dy = density * waterplane area. The central
        // second moment about the longitudinal flotation axis gives BM.
        double arm = beam.Dot(p.offset);
        double c = beam.Dot(right(p.twist)), s = beam.Dot(forward(p.twist));
        double xx = p.order.product == JetPod ? .411 * .411 : p.size.x * p.size.x / 12.;
        double zz = p.size.z * p.size.z / 12.;
        area += slope;
        first += arm * slope;
        second += slope * (arm * arm + xx * c * c + zz * s * s);
    });
    out.buoyancy *= 1. / out.mass;
    double bm = area > 0. ? std::max(0., second - first * first / area) / out.mass : 0.;
    out.gm = bm + out.buoyancy.y - out.centre.y;
    out.offset = (out.centre - out.buoyancy).Dot(beam);
    return out;
}
bool Workshop::recount() {
    return composeRig(pieces, false) == nullptr;
}
Game::Rack Game::rackFor(const std::vector<Piece>& parts) const {
    const auto& kit = flight.kit;
    Rack out;
    out.inside = kit.orbiter();
    for (const auto& p : parts) {
        if (!p.onboard())
            continue;
        out.loaded = true;
        // Inscribe the *entire* assembly in the measured curved bay. Leave
        // a gap both at the door liner and where the cradle meets the floor.
        if (out.inside &&
            (std::abs(p.offset.x) + support(p, {1., 0., 0.}) > .606 || p.offset.y + .5 * p.size.y > .906 ||
             std::abs(p.offset.z) + support(p, {0., 0., 1.}) > 2.31))
            out.inside = false;
    }
    out.dorsal = out.loaded && kit.imported() && !out.inside;
    if (out.inside)
        out.deck = {0., -1.294, -.216};
    else if (out.dorsal)
        out.deck = kit.orbiter() ? V(0., .317, -.426) : V(0., kit.body().span.y * .5 + .11, -.12);
    else
        out.deck = {0., 3.02 - lunarCabin(), .954};
    return out;
}
void Game::placeRig(std::vector<Piece>& parts, const Rack& rack) const {
    int site = this->site();
    V anchor = rack.deck + V(0., lunarCabin(), onMoon() ? 0. : -.094);
    for (auto& p : parts) {
        if (p.root())
            continue;
        if (p.onboard()) {
            p.site = system;
            if (system == 1 && wash.free) {
                V arm = wash.pose.turn(anchor + p.offset - rise * lunarCabin());
                p.p = pad() + rise * lunarCabin() + arm;
                p.v = wash.velocity + wash.spin.Cross(arm);
            } else {
                p.p = pad() + yawed(anchor + p.offset, hullYaw());
                p.v = {};
            }
            p.yaw = p.twist;
            p.pitch = p.bank = 0.;
            continue;
        }
        if (p.base < 0)
            continue;
        const Piece& b = parts[p.base];
        if (b.site != site)
            continue;
        p.site = b.site;
        V f = forward(b.yaw, b.pitch), x = right(b.yaw);
        V side = x * cos(b.bank) + x.Cross(f) * sin(b.bank), up = side.Cross(f);
        p.p = b.p + side * p.offset.x + up * p.offset.y - f * p.offset.z;
        p.v = b.v;
        const double c = cos(p.twist), s = sin(p.twist);
        V face = f * c + side * s, across = side * c - f * s;
        p.pitch = asin(std::clamp(face.y, -1., 1.));
        p.yaw = azimuth(face);
        p.bank = atan2(across.y, up.y);
    }
}
} // namespace tide
