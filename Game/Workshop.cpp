#include "Workshop.h"
#include "vendor/meshoptimizer/meshoptimizer.h"
#include "Landscape.h"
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
// Bulk volumes are an inventory estimate. They exclude voids and are
// intentionally independent of the outside dimensions used for contact.
const std::array<Constituent, 7> roadMaterials{{{Feed::Steel, 91.},
                                                {Feed::Aluminium, 62.},
                                                {Feed::Circuit, 76.},
                                                {Feed::Frame, 74.},
                                                {Feed::Glass, 21.},
                                                {Feed::Carbon, 21.},
                                                {Feed::Polymer, 25.}}};
namespace {
Node depot(V position, const char* name, V size, double scale) {
    Node vehicle{position, 0., 0., name, pi, size, .024, Feed::Steel, 0.};
    vehicle.roadRatio = scale;
    return vehicle;
}
Node roof(int lot, const char* name, V dim, Feed feed, double L) {
    CityLot t = harbourLot(lot);
    V pos = t.centre + V(2.923, t.size.y + 1.8, 5.68);
    return {pos, 4., 13., name, pi * .5, dim, .113, feed, L};
}
} // namespace
const std::array<Node, donorCount> nodes{
    {{{4.05, 0., 33.7}, 38., 2.8, "检修车桥", .08, {1.97, .49, .63}, .663, Feed::Steel, 8.},
     {{-5.22, 0., 6.8}, 3.5, 2., "故障光伏组件", pi * .5, {2.10, .76, 1.14}, .554, Feed::Glass, 4.3},
     {{3.75, 0., -21.3}, 232., 62., "报废巡检车", -.09, roadSize(), .022, Feed::Polymer, 32.},
     {{-4.3, 0., -54.6}, 2010., 59., "退役货运舱", 0., {3.21, 2.49, 7.49}, .096, Feed::Aluminium, 122.},
     {{-4.58, 0., -81.}, 827., 269., "轨道备用电机", pi * .5, {2.74, 2.36, 2.54}, .105, Feed::Copper, 33.},
     {{-15.92, 9.48, -78.36}, 6., 18., "桥面天线", 1.2, {1.76, 1.65, 1.76}, 0., Feed::Carbon, 1.87},
     {{45., 0., 31.5}, 3380., 219., "拆解中的矿船", 1.64, {4.54, 2.2, 7.72}, .127, Feed::Titanium, 132.},
     {{99., 0., -12.2}, 762., 114., "废弃工程车", .35, {2.61, 2.76, 4.63}, 0., Feed::Steel, 92.5},
     // The supply run ends in these service stalls, away from the player spawn.
     depot({29.9, 0., -57.66}, "停运通勤车", {1.85, 1.46, 4.32}, .81),
     depot({33.3, 0., -57.66}, "退役越野车", {1.98, 1.68, 4.48}, 1.12),
     depot({40.1, 0., -57.66}, "无人配送厢车", {1.97, 2.32, 4.76}, 1.24),
     depot({43.5, 0., -57.66}, "检修平板车", {1.98, 1.68, 4.48}, 1.31),
     roof(3, "屋顶光伏板", {2.1, .76, 1.14}, Feed::Glass, 5.8),
     roof(10, "微波中继天线", {1.76, 1.65, 1.76}, Feed::Copper, 2.3),
     roof(2, "储能逆变单元", {1.51, 1.37, 1.43}, Feed::Aluminium, 12.6)}};
Inputs Node::materials() const {
    if (roadRatio > 0.) {
        auto out = roadMaterials;
        for (auto& m : out)
            m.litres *= roadRatio;
        return out;
    }
    return {{{Feed::Frame, frame}, {Feed::Circuit, electronics}, {stream, extra}}};
}
double Node::litres() const {
    double total = 0.;
    for (auto& m : materials())
        total += m.litres;
    return total;
}
Matter Node::yield() const {
    Matter mass;
    for (auto& m : materials())
        if (m.litres > 0.)
            mass.add(material(m.feed, m.litres));
    return mass;
}
// Each 12 m cell contains at most the donors touching it plus a 1.2 m halo.
// Masking off recovered items is cheaper than rebuilding collision lists.
uint32_t donorMask(V p, uint32_t taken) {
    if (p.x < -24. || p.x >= 120. || p.z < -96. || p.z >= 60. || p.y > 51.)
        return 0;
    struct Lots {
        uint32_t bins[13][12]{};
        Lots() {
            for (int i = 0; i < donorCount; i++) {
                const auto& n = nodes[i];
                double r = .5 * std::hypot(n.size.x, n.size.z) + 1.21;
                for (int z = int(floor((n.pos.z + 96. - r) / 12.)); z <= int(floor((n.pos.z + 96. + r) / 12.));
                     ++z)
                    for (int x = int(floor((n.pos.x + 24. - r) / 12.));
                         x <= int(floor((n.pos.x + 24. + r) / 12.)); ++x)
                        if (x >= 0 && x < 12 && z >= 0 && z < 13)
                            bins[z][x] |= 1u << i;
            }
        }
    };
    static const Lots index;
    return index.bins[std::min(12, int((p.z + 96.) / 12.))][std::min(11, int((p.x + 24.) / 12.))] & ~taken;
}
bool blockedByDonor(V p, double radius, double height, uint32_t taken) {
    uint32_t mask = radius <= 1.2 ? donorMask(p, taken) : (allDonors & ~taken);
    for (int i = 0; mask; ++i, mask >>= 1)
        if ((mask & 1u) && nodes[i].blocks(p, radius, height))
            return true;
    return false;
}
double Node::distance(V p) const {
    V a = p - centre();
    double x = std::max(0., std::abs(a.Dot(right(yaw))) - size.x * .5);
    double z = std::max(0., std::abs(a.Dot(forward(yaw))) - size.z * .5);
    double y = std::max(0., std::abs(a.y) - size.y * .5);
    return sqrt(x * x + y * y + z * z);
}
bool Node::blocks(V p, double radius, double height) const {
    if (p.y + height < pos.y + base || p.y >= pos.y + base + size.y)
        return false;
    V a = p - pos;
    if (fabs(a.x) > 5. + radius || fabs(a.z) > 5. + radius)
        return false;
    double x = std::max(0., std::abs(a.Dot(right(yaw))) - size.x * .5);
    double z = std::max(0., std::abs(a.Dot(forward(yaw))) - size.z * .5);
    return x * x + z * z <= radius * radius;
}
const Plan plans[5] = {{"道路接管器", .32, .5},
                       {"勘探无人机", 2.4, 1.2},
                       {"飞船骨架", 1250, 0},
                       {"密封舱", 750, 60},
                       {"推进器", 640, 180}};
Matter Plan::bill(bool boost) const {
    return components(frame - (boost ? 10 : 0), electronics + (boost ? 15 : 0));
}
const char* const fittings[] = {"放置", "锚固", "货架", "顶面", "左侧", "右侧", "前端", "尾端", "底面"};
bool Blueprint::valid() const {
    if (!mesh || !faces || name.empty() || name.size() > 128 || name.find('\0') != std::string::npos ||
        faces > maxSourceFacets || mesh->indices.size() % 3 || mesh->indices.size() > 3 * maxFacets ||
        mesh->vertices.size() > 3 * maxFacets || mesh->indices.size() < 12 || mesh->vertices.size() < 4)
        return false;
    for (int i = 0; i < 3; ++i)
        if (!(size[i] > 0. && size[i] <= 250.))
            return false;
    if (!(litres >= 1.e-7 && litres <= size.x * size.y * size.z * 1000.001))
        return false;
    if (mesh->pattern.size() > Geometry::maxCopies || mesh->pattern.size() == 1 ||
        mesh->indices.size() * mesh->copies() > Geometry::drawBudget * 3)
        return false;
    if (!mesh->pattern.empty()) {
        for (auto& p : mesh->pattern)
            if (p[3] < 0 || p[3] > 14 || (p[3] & 1))
                return false;
        for (int k = 0; k < 3; k++) {
            int low = 0, high = 0;
            for (auto& v : mesh->vertices) {
                low = std::min(low, int(v.p[k]));
                high = std::max(high, int(v.p[k]));
            }
            for (auto& offset : mesh->pattern) {
                const bool flip = offset[3] & (2 << k);
                if ((flip ? -high : low) + offset[k] < -32769 || (flip ? -low : high) + offset[k] > 32769)
                    return false;
            }
        }
    }
    for (auto* range : {&mesh->indices, &mesh->detail[0], &mesh->detail[1]}) {
        if (range->size() > mesh->indices.size() || range->size() % 3)
            return false;
        for (auto i : *range)
            if (i >= mesh->vertices.size())
                return false;
    }
    return true;
}
int Workshop::addDesign(Blueprint d) {
    if (!d.valid())
        return -1;
    for (int k = 0; k < int(library.size()); ++k) {
        auto& b = library[k];
        if (b.name == d.name && b.faces == d.faces && b.litres == d.litres &&
            length(b.size - d.size) < 1.e-10 && b.mesh->pattern == d.mesh->pattern &&
            b.mesh->indices == d.mesh->indices && b.mesh->vertices.size() == d.mesh->vertices.size() &&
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
        case JetPod:
            r = {"双泵水上底盘", {1.06, .96, 2.52}, 30., 356., components(18., 12.), V(1.)};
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
void Workshop::migrate(int metal, int cells, int stage) {
    store = components(metal * 700., cells * 90.);
    // Remaining ports in old saves had different yields. Preserve the
    // assembly capability of players already holding all required materials.
    if (stage < 5 && metal && cells)
        store.add(components(1., 2.));
}

namespace {
using Buffer = std::vector<unsigned char>;
// Store transmitted vertex order exactly. The arbitrary index-sequence codec
// keeps triangle order even when a save is loaded and the design is reimported.
void writeGeometry(std::ostream& f, const Geometry& mesh) {
    size_t nv = mesh.vertices.size(), ni = mesh.indices.size();
    auto& mid = mesh.detail[0];
    auto& far = mesh.detail[1];
    Buffer vertices(meshopt_encodeVertexBufferBound(nv, sizeof(PackedVertex)));
    size_t vb = meshopt_encodeVertexBuffer(vertices.data(), vertices.size(), mesh.vertices.data(), nv,
                                           sizeof(PackedVertex));
    std::vector<unsigned> indices;
    indices.reserve(ni + mid.size() + far.size());
    for (auto* r : {&mesh.indices, &mid, &far})
        indices.insert(indices.end(), r->begin(), r->end());
    Buffer encoded(meshopt_encodeIndexSequenceBound(indices.size(), nv));
    size_t ib = meshopt_encodeIndexSequence(encoded.data(), encoded.size(), indices.data(), indices.size());
    if (!vb || !ib) {
        f.setstate(std::ios::failbit);
        return;
    }
    f << ' ' << mid.size() << ' ' << far.size() << ' ' << vb << ' ' << ib << ' ' << mesh.pattern.size() << '\n';
    if (!mesh.pattern.empty())
        f.write(reinterpret_cast<const char*>(mesh.pattern.data()),
                sizeof(Geometry::Offset) * mesh.pattern.size());
    f.write(reinterpret_cast<const char*>(vertices.data()), vb);
    f.write(reinterpret_cast<const char*>(encoded.data()), ib);
}
bool readGeometry(std::istream& f, Geometry& mesh, size_t nv, size_t ni, bool modern) {
    if (nv < 4 || ni < 12 || ni % 3 || nv > 3 * maxFacets || ni > 3 * maxFacets)
        return false;
    mesh.vertices.resize(nv);
    mesh.indices.resize(ni);
    if (!modern) {
        return f.get() == '\n' &&
               f.read(reinterpret_cast<char*>(mesh.vertices.data()), nv * sizeof(PackedVertex)) &&
               f.read(reinterpret_cast<char*>(mesh.indices.data()), ni * sizeof(uint16_t));
    }
    size_t a, b, vb, ib, copies;
    if (!(f >> a >> b >> vb >> ib >> copies) || copies > Geometry::maxCopies || f.get() != '\n' || a > ni ||
        b > ni || a % 3 || b % 3 || !vb || !ib ||
        vb > meshopt_encodeVertexBufferBound(nv, sizeof(PackedVertex)) ||
        ib > meshopt_encodeIndexSequenceBound(ni + a + b, nv))
        return false;
    mesh.pattern.resize(copies);
    if (copies && !f.read(reinterpret_cast<char*>(mesh.pattern.data()), sizeof(Geometry::Offset) * copies))
        return false;
    Buffer bytes(std::max(vb, ib));
    if (!f.read(reinterpret_cast<char*>(bytes.data()), vb) ||
        meshopt_decodeVertexBuffer(mesh.vertices.data(), nv, sizeof(PackedVertex), bytes.data(), vb))
        return false;
    std::vector<unsigned> indices(ni + a + b);
    if (!f.read(reinterpret_cast<char*>(bytes.data()), ib) ||
        meshopt_decodeIndexSequence(indices.data(), indices.size(), sizeof(unsigned), bytes.data(), ib) ||
        *std::max_element(indices.begin(), indices.end()) >= nv)
        return false;
    auto it = indices.begin();
    mesh.indices.assign(it, it + ni);
    mesh.detail[0].assign(it + ni, it + ni + a);
    mesh.detail[1].assign(it + ni + a, indices.end());
    return true;
}
} // namespace
// Binary only for bounded packed vertex/index blocks, never native object or
// pointer representations. A complete save is portable with no OBJ path dependency.
void Workshop::save(std::ostream& f) const {
    f << (library.empty() ? "REFINERY3 " : "REFINERY4 ") << next << " " << pilot << " " << skipper << " "
      << stripped << " " << turbo << " " << library.size() << " " << pieces.size() << " " << mined.size()
      << "\n";
    for (auto x : store.kg)
        f << x << ' ';
    f << '\n';
    for (auto id : mined)
        f << id << " ";
    f << '\n';
    for (auto& d : library) {
        auto& mesh = *d.mesh;
        f << std::quoted(d.name) << ' ' << d.litres << ' ' << d.faces << " " << d.size.x << " " << d.size.y
          << " " << d.size.z << " " << mesh.vertices.size() << " " << mesh.indices.size();
        writeGeometry(f, mesh);
        f << '\n';
    }
    for (auto& p : pieces) {
        auto& a = p.order;
        f << p.id << " " << p.site << " " << a.product << " " << int(a.feed) << " " << a.scale << " " << a.yaw
          << " " << int(a.socket) << " " << a.parent << " " << a.face << " " << a.along << " " << a.across
          << " ";
        f << p.p.x << " " << p.p.y << " " << p.p.z << " " << p.v.x << " " << p.v.y << " " << p.v.z << " "
          << p.yaw << " " << p.pitch << " " << p.bank << '\n';
        if (a.product == JetPod) {
            auto& h = p.drive;
            f << h.energy << " " << h.port << " " << h.starboard << " " << h.turn << " " << h.trim << " "
              << h.roll << '\n';
        }
    }
}
bool Workshop::load(std::istream& f) {
    std::string s;
    size_t n, m, b;
    skipper = 0;
    if (!(f >> s >> next >> pilot) || ((s == "REFINERY3" || s == "REFINERY4") && !(f >> skipper)) ||
        !(f >> stripped >> turbo >> n >> m >> b) ||
        (s != "REFINERY" && s != "REFINERY2" && s != "REFINERY3" && s != "REFINERY4") || next < 1 ||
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
        if (!(f >> std::quoted(d.name) >> d.litres >> d.faces >> d.size.x >> d.size.y >> d.size.z >> nv >> ni))
            return false;
        auto mesh = std::make_shared<Geometry>();
        if (!readGeometry(f, *mesh, nv, ni, s == "REFINERY4"))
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
        if (!(f >> p.id >> p.site >> a.product >> feed >> a.scale >> a.yaw >> socket >> a.parent) ||
            (s != "REFINERY" && !(f >> a.face >> a.along >> a.across)) ||
            !(f >> p.p.x >> p.p.y >> p.p.z >> p.v.x >> p.v.y >> p.v.z >> p.yaw >> p.pitch >> p.bank) ||
            p.id < 1 || p.id >= next || find(p.id) || p.site < 0 || p.site > 3 || feed < 0 ||
            feed >= printable || socket < 0 || socket >= Sockets || a.product < 0 || a.product >= count() ||
            !(length(p.p) < 1.e8 && length(p.v) < 200. && std::abs(a.yaw) <= 2 * pi &&
              std::abs(p.yaw) <= 2 * pi && std::abs(p.bank) <= pi && std::abs(p.pitch) <= pi))
            return false;
        // Before the first waterjet, blueprint 0 occupied this index.
        if (s != "REFINERY3" && s != "REFINERY4" && a.product >= JetPod) {
            if (++a.product >= count())
                return false;
        }
        if (a.product == JetPod) {
            auto& h = p.drive;
            if (!(f >> h.energy >> h.port >> h.starboard >> h.turn >> h.trim >> h.roll) ||
                !(h.energy >= 0. && h.energy <= 1. && std::abs(h.port) <= 1. && std::abs(h.starboard) <= 1. &&
                  std::abs(h.turn) <= 4. && std::abs(h.trim) <= 6. && std::abs(h.roll) <= 6.))
                return false;
        }
        a.feed = Feed(feed);
        a.socket = Socket(socket);
        auto r = recipe(a);
        p.kg = r.bill.mass();
        p.size = mountSize(r.size, a.face);
        p.displaced = r.displacement;
        if (!(p.kg >= 1.e-7 && p.kg <= 500000. && length(p.size) <= 12.))
            return false;
        pieces.push_back(p);
    }
    if (composeRig(pieces, s != "REFINERY"))
        return false;
    if (skipper) {
        auto* p = find(skipper);
        if (pilot || !p || p->order.product != JetPod || p->base < 0 || pieces[p->base].fixed())
            return false;
    }
    return !pilot || (find(pilot) && find(pilot)->rover() && find(pilot)->order.socket == Loose);
}
} // namespace tide
