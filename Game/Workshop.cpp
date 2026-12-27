#include "Workshop.h"
#include <istream>
#include <cstring>
#include <ostream>
#include <iomanip>
#include <numeric>
#include <utility>

namespace tide {
const char* const symbol[] = {"Fe", "Al", "C", "H", "O", "N", "Si", "Cu", "Li", "Ti", "Ni", "Mg"};
// Engineering estimates, not an assay of a particular make of vehicle.
// Feed fractions are by mass, normalized below. A structural litre includes
// fasteners and liners, a circuit litre includes its wiring and cells.
const Mix feeds[] = {{"低碳钢", 7.85, {.48, .53, .56}, {997, 0, 3}},
                     {"铝合金", 2.70, {.76, .83, .84}, {0, 980, 0, 0, 0, 0, 6, 0, 0, 0, 0, 14}},
                     {"闭孔泡沫", .135, {.92, .57, .12}, {0, 0, 6, 1}},
                     {"尼龙", 1.14, {.82, .78, .61}, {0, 0, 72, 11, 16, 14}},
                     {"纯铜", 8.96, {.78, .34, .17}, {0, 0, 0, 0, 0, 0, 0, 1}},
                     {"碳纤维", 1.55, {.13, .19, .22}, {0, 0, 925, 18, 40, 17}},
                     {"石英玻璃", 2.20, {.32, .73, .8}, {0, 0, 0, 0, 32, 0, 28}},
                     {"钛合金", 4.43, {.56, .59, .68}, {0, 6, 0, 0, 0, 0, 0, 0, 0, 94}},
                     {"结构件", 4.5, {.6, .67, .69}, {526, 287, 45, 6, 27, 3, 16, 12, 0, 38, 22, 18}},
                     {"机电件", 3.0, {.29, .63, .61}, {223, 171, 80, 13, 117, 4, 93, 186, 17, 7, 76, 13}},
                     {"富铁岩", 3.26, {.53, .28, .16}, {351, 85, 13, 3, 339, 1, 136, 14, 2, 9, 16, 31}},
                     {"木质纤维", .64, {.5, .39, .23}, {0, 0, 492, 63, 429, 12, 4}},
                     {"液态水", .998, {.28, .57, .8}, {0, 0, 0, 2, 16}}};
static_assert(sizeof(feeds) / sizeof(Mix) == int(Feed::End));
double Matter::mass() const {
    return std::accumulate(kg.begin(), kg.end(), 0.);
}
Matter& Matter::add(const Matter& m) {
    for (int k = 0; k < Elements; ++k)
        kg[k] += m.kg[k];
    return *this;
}
int Matter::shortOf(const Matter& m) const {
    int missing = -1;
    double fraction = 0.;
    for (int k = 0; k < Elements; ++k)
        if (m.kg[k] > kg[k] && m.kg[k] - kg[k] > m.kg[k] * 1.e-11) {
            double gap = 1. - kg[k] / m.kg[k];
            if (gap > fraction) {
                fraction = gap;
                missing = k;
            }
        }
    return missing;
}
bool Matter::take(const Matter& m) {
    if (!can(m))
        return false;
    for (int k = 0; k < Elements; ++k)
        kg[k] = std::max(0., kg[k] - m.kg[k]);
    return true;
}
int Matter::batches(const Matter& m) const {
    double b = 1.e9;
    for (int k = 0; k < Elements; ++k)
        if (m.kg[k] > 0.)
            b = std::min(b, kg[k] / m.kg[k]);
    return int(b + 1.e-9);
}
Matter material(Feed f, double litres) {
    Matter m;
    if (int(f) >= int(Feed::End) || !(litres > 0.) || !std::isfinite(litres))
        return m;
    const auto& profile = feeds[int(f)];
    double factor =
        litres * profile.density / std::accumulate(profile.weight.begin(), profile.weight.end(), 0.);
    for (int k = 0; k < Elements; ++k)
        m.kg[k] = factor * profile.weight[k];
    return m;
}
Matter components(double a, double b) {
    return material(Feed::Frame, a).add(material(Feed::Circuit, b));
}
Matter battery() {
    return material(Feed::Circuit, .5);
}
const std::array<Node, 8> nodes{{{{4.05, 0, 33.7}, 46, 2.8, "拆车后桥", .23, 1.03},
                                 {{-5.22, 0, 6.8}, 3.5, 6.3, "退役光伏板", pi * .49, .78},
                                 {{3.75, 0, -21.3}, 264, 62, "报废巡检车", -.09, 1.18},
                                 {{-4.3, 0, -54.6}, 2010, 59, "退役货运舱", 0, 1.62},
                                 {{-4.58, 0, -81.}, 827, 269, "轨道备用电机", pi * .5, 1.4},
                                 {{-15.92, 8.84, -81.2}, 6, 18, "桥面天线", 1.2, 1.0},
                                 {{45, 0, 31.5}, 3380, 219, "拆解中的矿船", 1.64, 1.94},
                                 {{99., 0, -12.2}, 762, 114, "废弃工程车", .35, 1.63}}};
const Plan plans[5] = {{"道路接管器", .32, .5},
                       {"勘探无人机", 2.4, 1.2},
                       {"飞船骨架", 1250, 0},
                       {"密封舱", 750, 60},
                       {"推进器", 640, 180}};
Matter Plan::bill(bool boost) const {
    return components(frame - (boost ? 10 : 0), electronics + (boost ? 15 : 0));
}
const char* const fittings[] = {"地面放置", "地面锚固", "飞船货架", "上方", "左侧", "右侧", "前端"};
bool Blueprint::valid() const {
    if (!mesh || !faces || name.empty() || name.size() > 128 || name.find('\0') != std::string::npos ||
        faces > 1000000 || mesh->indices.size() % 3 || mesh->indices.size() > 3 * maxFacets ||
        mesh->vertices.size() > 3 * maxFacets || mesh->indices.size() < 12 || mesh->vertices.size() < 4)
        return false;
    for (int i = 0; i < 3; ++i)
        if (!(size[i] > 0. && size[i] <= 250.))
            return false;
    if (!(litres >= 1.e-7 && litres <= size.x * size.y * size.z * 1000.001))
        return false;
    for (auto i : mesh->indices)
        if (i >= mesh->vertices.size())
            return false;
    return true;
}
int Workshop::addDesign(Blueprint d) {
    if (!d.valid())
        return -1;
    for (int k = 0; k < int(library.size()); ++k) {
        auto& b = library[k];
        if (b.name == d.name && b.faces == d.faces && b.litres == d.litres &&
            length(b.size - d.size) < 1.e-10 && b.mesh->indices == d.mesh->indices &&
            b.mesh->vertices.size() == d.mesh->vertices.size() &&
            std::memcmp(b.mesh->vertices.data(), d.mesh->vertices.data(),
                        d.mesh->vertices.size() * sizeof(PackedVertex)) == 0)
            return Custom + k;
    }
    if (library.size() >= maxBlueprints)
        return -1;
    library.push_back(std::move(d));
    return Custom + int(library.size()) - 1;
}
Part Workshop::recipe(const Order& a) const {
    if (a.product < 0 || a.product >= count() || int(a.feed) >= printable ||
        !(a.scale >= .00001 && a.scale <= 10000.))
        return {};
    Part r;
    r.color = feeds[int(a.feed)].color;
    if (a.product >= Custom) {
        auto& d = library[a.product - Custom];
        r.name = d.name;
        r.size = d.size;
        r.litres = d.litres;
    } else
        switch (a.product) {
        case Float:
            r.name = "浮筒";
            r.size = {.52, .52, 1.24};
            r.litres = .26 * .26 * pi * 1240.;
            break;
        case Girder:
            r.name = "工字梁";
            r.size = {.18, .24, 1.8};
            r.litres = (.18 * .022 * 2 + .016 * .196) * 1800;
            break;
        case Plate:
            r.name = "安装板";
            r.size = {.76, .044, .52};
            r.litres = .76 * .044 * .52 * 1000;
            break;
        case Collector:
            r = {"太阳能板", {1.52, .57, .86}, 7.4, 10., components(3.6, 3.8), V(1.)};
            return r;
        case Rover:
            r = {"六轮勘探车", {2.15, 1.62, 3.34}, 162., 520., components(124, 38), V(1.)};
            return r;
        case DroneBay:
            r = {"移动充电站", {.85, 1.12, .74}, 34., 76., components(14, 20), V(1.)};
            return r;
        default:
            return {};
        }
    r.size *= a.scale;
    r.litres *= a.scale * a.scale * a.scale;
    r.displacement = r.litres;
    r.bill = material(a.feed, r.litres);
    return r;
}
Piece* Workshop::find(int id) {
    return const_cast<Piece*>(std::as_const(*this).find(id));
}
const Piece* Workshop::find(int id) const {
    if (id > 0)
        for (auto& p : pieces)
            if (p.id == id)
                return &p;
    return nullptr;
}
double Workshop::payload() const {
    double k = 0.;
    for (auto& p : pieces)
        if (p.order.socket == Hull)
            k += p.mass();
    return k;
}
bool Workshop::has(int parent, Socket s) const {
    for (auto& p : pieces)
        if (p.order.parent == parent && p.order.socket == s)
            return true;
    return false;
}
void Workshop::recount() {
    for (auto& p : pieces)
        p.load = 0.;
    for (auto it = pieces.rbegin(); it != pieces.rend(); ++it)
        if (auto* root = find(it->order.parent))
            root->load += it->mass();
}
void Workshop::migrate(int metal, int cells, int stage) {
    store = components(metal * 700., cells * 90.);
    // Remaining ports in old saves had different yields. Preserve the
    // assembly capability of players already holding all required materials.
    if (stage < 5 && metal && cells)
        store.add(components(1., 2.));
}

// Binary only for bounded packed vertex/index blocks, never native object or
// pointer representations. A complete save is portable with no OBJ path dependency.
void Workshop::save(std::ostream& f) const {
    f << "REFINERY " << next << " " << pilot << " " << stripped << " " << turbo << " " << library.size() << " "
      << pieces.size() << " " << mined.size() << "\n";
    for (auto x : store.kg)
        f << x << ' ';
    f << '\n';
    for (auto id : mined)
        f << id << " ";
    f << '\n';
    for (auto& d : library) {
        auto& mesh = *d.mesh;
        f << std::quoted(d.name) << ' ' << d.litres << ' ' << d.faces << " " << d.size.x << " " << d.size.y
          << " " << d.size.z << " " << mesh.vertices.size() << " " << mesh.indices.size() << '\n';
        f.write(reinterpret_cast<const char*>(mesh.vertices.data()),
                mesh.vertices.size() * sizeof(PackedVertex));
        f.write(reinterpret_cast<const char*>(mesh.indices.data()), mesh.indices.size() * sizeof(uint16_t));
        f << '\n';
    }
    for (auto& p : pieces) {
        auto& a = p.order;
        f << p.id << " " << p.site << " " << a.product << " " << int(a.feed) << " " << a.scale << " " << a.yaw
          << " " << int(a.socket) << " " << a.parent << " ";
        f << p.p.x << " " << p.p.y << " " << p.p.z << " " << p.v.x << " " << p.v.y << " " << p.v.z << " "
          << p.yaw << " " << p.pitch << " " << p.bank << '\n';
    }
}
bool Workshop::load(std::istream& f) {
    std::string s;
    size_t n, m, b;
    if (!(f >> s >> next >> pilot >> stripped >> turbo >> n >> m >> b) || s != "REFINERY" || next < 1 ||
        next > 1000000000 || n > maxBlueprints || m > maxObjects || b > 65536)
        return false;
    for (auto& k : store.kg)
        if (!(f >> k) || !(k >= 0 && k < 1.e10))
            return false;
    mined.resize(b);
    for (auto& id : mined)
        if (!(f >> id))
            return false;
    if (!std::is_sorted(mined.begin(), mined.end()))
        return false;
    for (size_t i = 0; i < n; ++i) {
        Blueprint d;
        size_t nv, ni;
        if (!(f >> std::quoted(d.name) >> d.litres >> d.faces >> d.size.x >> d.size.y >> d.size.z >> nv >>
              ni) ||
            nv > maxFacets * 3 || ni > maxFacets * 3 || f.get() != '\n')
            return false;
        auto mesh = std::make_shared<Geometry>();
        mesh->vertices.resize(nv);
        mesh->indices.resize(ni);
        if (!f.read(reinterpret_cast<char*>(mesh->vertices.data()), nv * sizeof(PackedVertex)) ||
            !f.read(reinterpret_cast<char*>(mesh->indices.data()), ni * sizeof(uint16_t)))
            return false;
        d.mesh = mesh;
        if (!d.valid())
            return false;
        library.push_back(std::move(d));
    }
    for (size_t i = 0; i < m; ++i) {
        Piece p;
        auto& a = p.order;
        int feed, socket;
        if (!(f >> p.id >> p.site >> a.product >> feed >> a.scale >> a.yaw >> socket >> a.parent >> p.p.x >>
              p.p.y >> p.p.z >> p.v.x >> p.v.y >> p.v.z >> p.yaw >> p.pitch >> p.bank) ||
            p.id < 1 || p.id >= next || find(p.id) || p.site < 0 || p.site > 3 || feed < 0 ||
            feed >= printable || socket < 0 || socket >= Sockets || a.product < 0 || a.product >= count() ||
            !(length(p.p) < 1.e8 && length(p.v) < 200. && std::abs(a.yaw) <= 2 * pi &&
              std::abs(p.yaw) <= 2 * pi && std::abs(p.bank) <= pi && std::abs(p.pitch) <= pi))
            return false;
        a.feed = Feed(feed);
        a.socket = Socket(socket);
        if (socket >= Roof) {
            auto* parent = find(a.parent);
            if (!parent || !parent->root() || p.site != parent->site || has(a.parent, a.socket))
                return false;
        } else if (a.parent || (socket == Hull && has(0, Hull)))
            return false;
        auto r = recipe(a);
        p.kg = r.bill.mass();
        p.size = r.size;
        p.displaced = r.displacement;
        if (!(p.kg >= 1.e-7 && p.kg <= 500000. && length(p.size) <= 12.))
            return false;
        pieces.push_back(p);
    }
    recount();
    return !pilot || (find(pilot) && find(pilot)->rover() && find(pilot)->order.socket == Loose);
}
} // namespace tide
