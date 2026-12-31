#include "World.h"
#include "Viaduct.h"
#include "Wharf.h"

namespace tide {
constexpr double dry = -1.e7, gravity = 9.81;
struct Sea {
    int site;
    Tide tide;
    const Ripples& ring;
    WindSea wind;
    double t;
    Sea(const Game& g)
        : site(g.site()), tide(site == 1 ? g.ocean() : Tide{}), ring(g.ripples), wind({}, g.proper),
          t(std::fmod(g.proper, 8192.)) {}
    double level(double x, double z) const {
        if (site > 1)
            return dry;
        double d = ring.site == site ? ring.sample(x, z) : 0.;
        if (!site)
            return d - 2. + wind.height(x, z);
        double h = tide.level(x, z);
        double crest = saturate((h - tide.height) / tide.amplitude);
        double a = sin(x * .131 + z * .092 - t * 1.26);
        double b = .55 * sin(-.072 * x + .237 * z - t * 1.58);
        double scallop = sin(.4 * x + .11 * z - .46 * t + .24 * a) + .38 * sin(1.15 * x - t * .75);
        return h + d + (a + b) * (.146 + .54 * crest) + crest * (.94 * scallop + .27 * sin(z * .971 + t));
    }
    // Depth-averaged velocity from mass continuity in a translating bore.
    // The damped return flow is a local approximation on the shallow shelf.
    V current(V p, double h, double& lift) const {
        double rate = ring.site == site ? ring.sample(p.x, p.z, true) : 0.;
        double depth = std::max(0., h - p.y);
        if (!site)
            return wind.flow(p.x, p.z, depth) + V(.038, rate * exp(-2. * depth), .014 * sin(t + p.z * .31));
        double wave = tide.level(p.x, p.z);
        double eta = wave - tide.height;
        double q = tide.speed * eta / (88. + eta);
        Tide next = tide;
        next.centre -= tide.speed * .025;
        // The vertical boundary velocity is the material derivative,
        // not the rate at a fixed location. This term matters at run-up.
        // On the beach the advancing bore is dissipative. Water stored
        // on the shelf drains seaward behind the crest; its impulse scales
        // with incident transport, and vanishes between crests.
        double age = tide.phaseDistance(p.x, p.z) / tide.speed;
        double shoal = 1. - smooth((p.z - 9.) / 78.);
        double swash = 1. - smooth((p.z - 5.) / 43.);
        // Shallower depth increases the horizontal flow under the lip.
        // Cap transport at the local propagation speed on the run-up.
        double c = tide.speed / (1. + 2. * std::max(0., 57. - p.z) / 53.);
        q += swash * (std::min(c * .516, tide.speed * eta / (49. + eta)) - q);
        double front = 1. - smooth((age + .05) / (2.25 - 1.43 * shoal));
        double envelope = smooth((age + .17) / (3. - 1.98 * shoal)) *
                          smooth((11.1 - 6.8 * shoal - age) / (5.1 - 3. * shoal)) * smooth((p.z + 37.) / 26.);
        double drainage = envelope * (.29 - .038 * shoal + .213 * swash) * tide.speed * tide.amplitude /
                          (88. + tide.amplitude);
        double transport = drainage - q * (.09 + .91 * front);
        double atten = exp(-.014 * depth);
        double vx = .18 * transport * cos(.059 * p.x) + .09 * sin(t);
        double dy = (next.level(p.x + vx * .025, p.z + transport * .025) - wave) / .025;
        // Vertical pressure-gradient force on the displaced water. A
        // centered material derivative avoids a remembered velocity impulse
        // after loading a save. Skip outside the wave's footprint.
        if (eta > .14) {
            Tide back = tide;
            back.centre += tide.speed * .025;
            double a = (wave - back.level(p.x - vx * .025, p.z - transport * .025)) / .025;
            lift = std::clamp((dy - a) / .025, -9., 10.) * atten;
        }
        return V(vx, std::clamp(rate + .986 * dy, -14., 19.), transport) * atten;
    }
};
namespace {
// Analytic incident waves and rigid-body response are separate. A light
// submerged volume quadrature only runs while water can reach this ship.
// The same world-space velocity is used by swimmers and floating cargo.
void landedShip(Game& g, const Sea& sea, double dt) {
    if (sea.site != 1 || g.stage != 5)
        return;
    auto& m = g.wash;
    const auto& kit = g.flight.kit;
    V dims = kit.body().span;
    const V up(0., 1., 0.);
    const double r = g.lunarCabin(), kg = g.flight.mass();
    V centre = g.pad() + up * r;
    // Until wet, sample neither the contact hull nor the ground between
    // breakers. This bound includes wind and the local disturbance mesh.
    if (!m.free || m.quiet > .71) {
        if (sea.tide.height + sea.tide.amplitude + 2.9 < centre.y - length(dims) * .56 ||
            sea.tide.centre > centre.z + 205. || sea.tide.centre < -335.)
            return;
        double probe = .5 * std::max(dims.x, dims.z);
        double level = std::max({sea.level(centre.x, centre.z + probe), sea.level(centre.x, centre.z - probe),
                                 sea.level(centre.x, centre.z)});
        if (level + .48 < g.pad().y)
            return;
    }
    Quaternion q = m.free ? m.pose : Quaternion::view(g.approach.yaw, 0.);
    const double sx = dims.x, sy = dims.y, sz = dims.z;
    // The wings and engine bells are open to water. Only the sealed cabin
    // and tanks contribute volume. Cargo changes inertia and draft.
    const double litres = sx * sy * sz * (kit.orbiter() ? 174. : kit.imported() ? 368. : 322.);
    const double displaced = 1.025 * litres / kg;
    V inertia{.060 * (sy * sy + sz * sz), .052 * (sx * sx + sz * sz), .061 * (sx * sx + sy * sy)};
    auto angular = [&](V moment) {
        V d = q.local(moment);
        return q.turn({d.x / inertia.x, d.y / inertia.y, d.z / inertia.z});
    };
    const double width = (kit.orbiter() ? .21 : .307) * sx;
    const double step = 1. / 12.;
    V acceleration{}, torque{};
    V hit{}, slip{};
    double wet = 0., spray = 0., waterline = 0.;
    for (int i : {-1, 1})
        for (int j : {-1, 1})
            for (int k : {-1, 0, 1}) {
                V arm = q.turn({i * width, sy * .235 * j, sz * .342 * k});
                V p = centre + arm;
                double h = sea.level(p.x, p.z);
                double part = saturate(.5 + (h - p.y) / (.495 * sy));
                if (part <= 0.)
                    continue;
                wet += part * step;
                double lift = 0.;
                V flow = sea.current(p, h, lift);
                V u = flow - m.velocity - m.spin.Cross(arm);
                double speed = length(u);
                V dir = q.local(u) / std::max(.01, speed);
                double area =
                    (std::abs(dir.z) * sx * sy + std::abs(dir.y) * sx * sz + std::abs(dir.x) * sy * sz) * .69;
                double drag = .5 * 1025. * 1.08 * area * speed / kg;
                V a = (up * (displaced * std::max(0., gravity + .68 * lift)) + u * (drag / (1. + drag * dt))) *
                      (part * step);
                acceleration += a;
                torque += arm.Cross(a);
                double energy = std::min(1.5, speed * .145) * saturate(1. - std::abs(h - p.y) / sy);
                if (energy > spray) {
                    hit = p;
                    slip = -u;
                    spray = energy;
                    waterline = h;
                }
            }
    if (wet <= 0. && (!m.free || m.quiet > .71))
        return;
    bool first = m.wet < .047 && wet >= .047;
    m.free = true;
    m.wet = wet;
    if (spray > .08)
        g.water.add(g.eye(), hit, std::clamp(width, .8, 2.), spray, slip, WaterFrame::Bow, waterline,
                    F{float(1. / std::max(.61, width)), 0.f, 1.f});
    m.velocity += (acceleration - up * gravity) * dt;
    m.spin = (m.spin + angular(torque) * dt) * std::exp(-dt * (.087 + 1.2 * wet));
    double speed = length(m.velocity), rate = length(m.spin);
    if (speed > 38.)
        m.velocity *= 38. / speed;
    if (rate > 4.8)
        m.spin *= 4.8 / rate;
    centre += m.velocity * dt;
    q = Quaternion::axis(m.spin * dt) * q;
    q.normalize();
    // Contact points on the gear and the cabin roof make over-centre
    // rotation possible. Never use the triangle meshes for impact tests.
    std::array<V, 8> contacts;
    int count = 0;
    double penetrate = 0.;
    for (int i : {-1, 1})
        for (int j : {-1, 1})
            for (int k : {-1, 1}) {
                V arm = q.turn({i * (j > 0 ? .33 : .36) * sx, j * r, k * (j > 0 ? .36 : .411) * sz});
                V p = centre + arm;
                double dz = surfaceHeight(1, p.x, p.z) - p.y;
                if (dz < -.014)
                    continue;
                penetrate = std::max(penetrate, dz);
                contacts[count++] = arm;
            }
    centre.y += penetrate;
    auto impulse = [&](V arm, V dir, double speed) {
        auto a = angular(arm.Cross(dir));
        double j = speed / std::max(1., 1. + dir.Dot(a.Cross(arm)));
        m.velocity += dir * j;
        m.spin += a * j;
        return j;
    };
    double normal = 0.;
    for (int pass = 0; pass < 3; ++pass)
        for (int i = 0; i < count; ++i) {
            auto arm = contacts[pass == 1 ? count - 1 - i : i];
            V slip = m.velocity + m.spin.Cross(arm);
            if (slip.y >= 0.)
                continue;
            double j = impulse(arm, up, -slip.y * (pass == 0 && slip.y < -2. ? 1.07 : 1.));
            normal += j;
            slip = m.velocity + m.spin.Cross(arm);
            slip.y = 0.;
            double v = length(slip);
            if (v > 1.e-6) {
                V t = -slip / v;
                double eff = 1. + t.Dot(angular(arm.Cross(t)).Cross(arm));
                impulse(arm, t, std::min(v, (.59 - .25 * wet) * j * eff));
            }
        }
    if (normal > 1.4)
        ++g.water.contacts;
    if (count && !wet && length(m.velocity) < .105 && length(m.spin) < .051) {
        m.quiet = std::min(.72, m.quiet + dt);
        if (m.quiet > .71)
            m.velocity = m.spin = V{};
    } else
        m.quiet = 0.;
    if (first)
        g.say("浪已冲上岸    R 撤到高地");
    if (m.pose.turn(up).y >= .3 && q.turn(up).y < .3)
        g.say("飞船倾覆    退浪后按 R 扶正回收");
    m.pose = q;
    g.approach.parking = centre - up * r;
    V face = q.turn({0., 0., -1.});
    if (std::abs(face.y) < .9999)
        g.approach.yaw = azimuth(face);
}
struct Probe {
    double wet = 0., surface = dry, pitch = 0., bank = 0., lift = 0.;
    V flow{};
};
Probe sample(const Sea& sea, V center, V size, double heading) {
    Probe r;
    if (sea.site > 1 || (!sea.site && center.y - .5 * size.y > -1.61))
        return r;
    double h = r.surface = sea.level(center.x, center.z);
    if (h < center.y - size.y * .5 - std::max(size.x, size.z) * 1.2)
        return r;
    auto fraction = [&](double y) { return saturate(.5 + (y - center.y) / std::max(.002, size.y)); };
    r.wet = fraction(h);
    if (std::max(size.x, size.z) > .56) {
        double x = std::max(size.x * .36, .01), z = std::max(size.z * .36, .01);
        V lateral = right(heading) * x, along = forward(heading) * z;
        auto height = [&](V b) { return sea.level(center.x + b.x, center.z + b.z); };
        double a = height(lateral), b = height(-lateral), c = height(along), d = height(-along);
        r.wet = .2 * (r.wet + fraction(a) + fraction(b) + fraction(c) + fraction(d));
        r.pitch = std::clamp(atan((c - d) / (2 * z)), -.88, .88);
        r.bank = std::clamp(atan((a - b) / (2 * x)), -.86, .86);
    }
    if (r.wet > 0.)
        r.flow = sea.current(center, h, r.lift);
    return r;
}
// Exact scalar decay over dt for a constant fluid velocity and quadratic
// resistance. It cannot reverse a light object even at the steep wave front.
double area(V size) {
    return std::max(.0001, (size.x * size.z + size.y * (size.x + size.z)) / 3.);
}
void integrate(V& v, const Probe& q, double kg, double litres, V size, double dt, double footprint = -1.) {
    double displaced = 1.025 * litres * q.wet;
    v.y +=
        dt * (gravity * std::clamp(displaced / kg - 1., -1., 14.) + .8 * q.lift * std::min(1., displaced / kg));
    if (q.wet > 0.) {
        V u = v - q.flow;
        double wetArea = footprint >= 0. ? footprint : area(size);
        double k = .5 * 1025. * .83 * wetArea * q.wet / kg;
        v = q.flow + u / (1. + k * dt * length(u));
    }
    double speed = length(v);
    if (speed > 63.)
        v *= 63. / speed;
}
// For isolated upright prints the projected box rotates with the part.
// Hinged and welded objects already have a hydrostatic righting model.
bool uprightPrint(const Piece& p) {
    return p.site == 1 && p.order.socket == Loose && p.first < 0 && !p.rover() && p.helm < 0 &&
           p.size.y > 1.16 * std::max(p.size.x, p.size.z);
}
V waterBox(const Piece& p) {
    if (!uprightPrint(p))
        return p.size;
    double c = std::abs(cos(p.pitch)), s = std::abs(sin(p.pitch));
    double a = std::abs(cos(p.bank)), b = std::abs(sin(p.bank));
    double y = a * p.size.y + b * p.size.x;
    return {a * p.size.x + b * p.size.y, c * y + s * p.size.z, c * p.size.z + s * y};
}
// Overdamped tipping around the down-current edge. Compare the moment of
// drag at mid-draft with the righting moment of the net weight. Once the
// centre crosses the pivot the print comes to rest on the other face;
// pitch and bank are also the persistent state, including mid-roll saves.
void topple(const Piece& p, const Probe& q, V slip, double& pitch, double& bank) {
    if (!uprightPrint(p))
        return;
    double x = right(p.yaw).Dot(slip), z = forward(p.yaw).Dot(slip);
    double side = std::abs(x) * p.size.z, bow = std::abs(z) * p.size.x;
    const bool across = std::abs(p.bank) > .74 || (std::abs(p.pitch) < .74 && side > bow);
    double width = across ? p.size.x : p.size.z, along = across ? p.size.z : p.size.x;
    double a = across ? p.bank : p.pitch, flow = across ? x : z;
    double& desired = across ? bank : pitch;
    if (std::abs(a) > .74) {
        desired = std::copysign(.5 * pi, a) + .41 * desired;
        return;
    }
    if (q.wet < .025 || std::abs(flow) < .75)
        return;
    double draft = std::min(.87, q.wet) * p.size.y;
    double moment = .25 * 1025. * 1.12 * along * draft * draft * flow * flow;
    double load = gravity * std::max(.08 * p.kg, p.kg - 1.025 * p.displaced * q.wet);
    double over = moment / (.5 * load * width) - 1.;
    if (over > 0.)
        desired = -std::copysign(std::min(5.8, over + .88), flow);
}
void restOn(V& p, V& v, double floor, double dt, double grip = 6.) {
    if (p.y > floor)
        return;
    p.y = floor;
    v.y = std::max(v.y, 0.);
    double fade = exp(-dt * grip);
    v.x *= fade;
    v.z *= fade;
}
// Parking brake on remote link release. Keep the last momentum on water.
void park(V& p, V& v, double floor, double dt, double brake) {
    restOn(p, v, floor, dt, 0.);
    if (p.y > floor + .0001)
        return;
    double decay = std::max(0., 1. - dt * brake / std::max(.0001, hypot(v.x, v.z)));
    v.x *= decay;
    v.z *= decay;
}
V safeUnit(V delta) {
    return length(delta) < 1.e-6 ? V(1, 0, 0) : unit(delta);
}
// Distributed hydrostatics for a joined watercraft. The craft is the only
// object with rotational state. Each submerged footprint contributes a
// displaced mass, its first moment and drag areas along the body axes.
// No mesh faces, global fluid grid or per-attachment solver are required.
struct Draft {
    V flow{};
    double lifted = 0., up = 0., pitch = 0., roll = 0., drag = 0., side = 0., deck = 0., turn = 0.;
    double surface = dry;
};
struct RigBasis {
    V f, x, y;
    explicit RigBasis(const Piece& q) {
        f = forward(q.yaw, q.pitch);
        auto right0 = right(q.yaw);
        x = right0 * cos(q.bank) + right0.Cross(f) * sin(q.bank);
        y = x.Cross(f);
    }
    V rotate(V d) const { return x * d.x + y * d.y - f * d.z; }
};
// Resolve each actual hull or pontoon footprint separately. A pole inside
// the gap between two outriggers is not a hit on the convex envelope.
bool contactPiles(Piece& hull, const std::vector<Piece>& all) {
    if (auto dock = nearbyBerth(hull.p, hull.radius())) {
        RigBasis basis(hull);
        auto contact = [&](const Piece& item) {
            V d = basis.rotate(item.offset), centre = hull.p + d;
            if (!dock->contact(centre, hull.v, item.yaw, item.size))
                return false;
            hull.p = centre - d;
            return true;
        };
        bool hit = contact(hull);
        for (int i = hull.first; i >= 0; i = all[i].next)
            hit |= contact(all[i]);
        if (hit)
            return true;
    }
    std::array<Pier, 8> piles;
    auto n = crossingPiles(hull.p, hull.radius() + .29, piles);
    if (!n)
        return false;
    RigBasis basis(hull);
    bool hit = false;
    auto collide = [&](const Piece& part) {
        V offset = basis.rotate(part.offset);
        V rightAxis = right(part.yaw), front = forward(part.yaw);
        for (int j = 0; j < n; ++j) {
            V centre = hull.p + offset, d = piles[j].centre - centre;
            if (centre.y - part.size.y * .5 >= piles[j].centre.y - 1.24)
                continue;
            double x = d.Dot(rightAxis), z = d.Dot(front);
            double dx = std::clamp(x, -.5 * part.size.x, .5 * part.size.x) - x;
            double dz = std::clamp(z, -.5 * part.size.z, .5 * part.size.z) - z;
            double gap = dx * dx + dz * dz;
            if (gap >= piles[j].radius * piles[j].radius)
                continue;
            double length = std::sqrt(gap);
            V normal;
            double depth = piles[j].radius + .001 - length;
            if (length < 1.e-7) {
                double a = part.size.x * .5 - std::abs(x), b = part.size.z * .5 - std::abs(z);
                normal = a < b ? rightAxis * (x > 0. ? -1. : 1.) : front * (z > 0. ? -1. : 1.);
                depth += std::min(a, b);
            } else
                normal = (rightAxis * dx + front * dz) * (1. / length);
            hull.p += normal * depth;
            double speed = normal.Dot(hull.v);
            if (speed < 0.) {
                V tangent{-normal.z, 0., normal.x};
                double drag = std::clamp(hull.v.Dot(tangent), .21 * speed, -.21 * speed);
                hull.v -= normal * (speed * 1.14) + tangent * drag;
            }
            hit = true;
        }
    };
    collide(hull);
    for (int i = hull.first; i >= 0; i = all[i].next)
        collide(all[i]);
    return hit;
}
void footprint(const Sea& sea, Piece& item, Draft& sum, V centre, V x, V f) {
    auto size = item.size;
    bool pod = item.order.product == JetPod;
    RigBasis axes(item);
    // The driver and the exposed part of the saddle are not sealed volume.
    V origin = item.p;
    if (pod) {
        size.y = .56;
        origin -= axes.y * .20;
    }
    double range = length(size) * .5;
    if (sea.site > 1 || (!sea.site && origin.y - range > -1.61)) {
        item.wet = 0.;
        return;
    }
    double mid = sea.level(origin.x, origin.z);
    sum.surface = std::max(mid, sum.surface);
    if (mid + range * 1.8 < origin.y - .38) {
        item.wet = 0.;
        return;
    }
    V arm = origin - centre;
    // Tensor product of two-point Gauss rules. A quarter of the enclosed
    // volume follows each column. Tilt changes the fraction in each one.
    double wet = 0.;
    V moment{};
    if (mid - origin.y > 1.65 * range + .43) {
        wet = 1.;
        moment = arm;
    } else {
        const double height = std::max(.002, size.y * std::abs(axes.y.y));
        for (int k : {-1, 1})
            for (int j : {-1, 1}) {
                // The two slender sealed sponsons carry volume near the outboard edges.
                V offset = axes.x * (pod ? .411 : .28867513459481287 * size.x) * k +
                           axes.f * (.28867513459481287 * size.z * j);
                V p = origin + offset;
                double h = sea.level(p.x, p.z);
                double r = saturate(.5 + (h - p.y) / height);
                wet += .25 * r;
                moment += (arm + offset - axes.y * ((1. - r) * size.y * .5)) * (r * .25);
            }
    }
    item.wet = wet;
    if (wet <= 0.)
        return;
    double kg = item.displaced * 1.025;
    double accel = 0.;
    sum.flow += sea.current(origin, mid, accel) * (kg * wet);
    sum.up += kg * wet * accel;
    sum.lifted += kg * wet;
    sum.pitch += kg * moment.Dot(f);
    sum.roll += kg * moment.Dot(x);
    double width = std::abs(x.Dot(axes.x)) * size.x + std::abs(x.Dot(axes.f)) * size.z;
    double lengthM = std::abs(f.Dot(axes.f)) * size.z + std::abs(f.Dot(axes.x)) * size.x;
    double c = pod ? .147 : item.order.product == Float ? .25 : .68;
    sum.drag += width * size.y * wet * c;
    sum.side += lengthM * size.y * wet * .85;
    sum.deck += size.x * size.z * wet * .68;
    sum.turn += wet * size.y *
                (lengthM * (lengthM * lengthM / 12. + std::pow(arm.Dot(f), 2)) +
                 width * c * (width * width / 12. + std::pow(arm.Dot(x), 2)));
}
double resist(double speed, double c, double inverseMassTime) {
    return speed / (1. + inverseMassTime * c * (.16 + std::abs(speed)));
}
Probe skiffMotion(Game& g, const Sea& sea, Piece& hull, const Control& keys, double dt, V viewer, bool& sampled,
                  V& light) {
    auto& all = g.work.pieces;
    auto& pod = all[hull.helm];
    auto& h = pod.drive;
    bool aboard = pod.id == g.work.skipper;
    double rider = aboard ? PumpDrive::pilotMass : 0.;
    auto mass = hull.mass() + rider;
    V passenger = riderOffset(pod);
    V d = passenger - hull.centreMass;
    V cm = hull.centreMass + d * (rider / mass);
    V inertia = hull.inertia +
                V(d.y * d.y + d.z * d.z + .082, d.x * d.x + d.z * d.z + .053, d.x * d.x + d.y * d.y + .123) *
                    (rider * hull.mass() / mass);
    RigBasis pose(hull);
    V centre = hull.p + pose.rotate(cm);
    V x = right(hull.yaw), f = forward(hull.yaw);
    Draft load;
    auto sample = [&](Piece& part) {
        footprint(sea, part, load, centre, x, f);
        if (h.energy < 1. && part.order.product == Collector) {
            if (!sampled) {
                light = g.localLight();
                sampled = true;
            }
            h.solar += 275. * g.panelFlux(part, light);
        }
    };
    h.solar = 0.;
    sample(hull);
    for (int j = hull.first; j >= 0; j = all[j].next)
        sample(all[j]);
    Probe q;
    q.wet = saturate(load.lifted / (1.025 * hull.volume));
    q.surface = load.surface;
    if (load.lifted > 1.e-8)
        q.flow = load.flow / load.lifted;
    V relative = hull.v - q.flow;
    double u = relative.Dot(f), v = relative.Dot(x);
    double pedal = aboard ? std::clamp(keys.move, -1., 1.) : 0.;
    double steering = aboard ? std::clamp(keys.strafe + keys.turn, -1., 1.) : 0.;
    double brake = aboard ? (keys.jump ? 1. : keys.brake) : 0.;
    double drive = brake > .01 ? -std::clamp(u * 1.17, -1., 1.) * brake
                               : pedal * (keys.sprint   ? 1.
                                          : keys.direct ? .925
                                                        : .675);
    // Speed-sensitive jet deflectors. Preserve pivot turns at a standstill,
    // reduce maximum lateral acceleration at speed and avoid lever reversal.
    steering *= 1. / (1. + (keys.direct ? .043 : .068) * u * u);
    h.vane = steering;
    double differential = steering * (.615 - .219 * std::abs(drive));
    // Water jet thrust goes as shaft speed squared. A rate-limited impeller
    // crosses zero before the reversing bucket starts producing reverse force.
    auto spool = [&](double& rpm, double target) {
        target = h.energy > 0. ? std::clamp(target, -1., 1.) : 0.;
        rpm += (target - rpm) * (1. - exp(-dt * (keys.direct ? 11.3 : target * rpm < 0. ? 7.5 : 5.1)));
        if (std::abs(rpm) < 1.e-5)
            rpm = 0.;
    };
    spool(h.port, drive + differential);
    spool(h.starboard, drive - differential);
    RigBasis sled(pod);
    double torque = 0., thrust = 0., lateral = 0.;
    h.wet = h.watts = 0.;
    auto jet = [&](int sign, double rpm) {
        V local = PumpDrive::outlet(sign);
        V pos = pod.p + sled.x * local.x - sled.f * local.z + sled.y * local.y;
        double head = sea.level(pos.x, pos.z) - pos.y;
        double prime = smooth((head + .024) / .156);
        h.wet += .5 * prime;
        if (!rpm || h.energy <= 0.)
            return;
        double watts = 14700. * std::abs(rpm) * rpm * rpm * (.07 + .93 * prime);
        double fraction = std::min(1., std::max(0., h.energy * PumpDrive::joules - h.watts * dt) /
                                           std::max(.00001, watts * dt));
        h.watts += watts * fraction;
        double force = (rpm > 0. ? 1090. : 740.) * rpm * std::abs(rpm) * prime * fraction;
        V vec = (sled.f - sled.x * (steering * .165)) * force;
        V arm = pos - centre;
        double surge = vec.Dot(f), sway = vec.Dot(x);
        thrust += surge;
        lateral += sway;
        torque += arm.Dot(f) * sway - arm.Dot(x) * surge;
        if (std::abs(force) > 18. && head < 1.11)
            g.water.add(viewer, pos, .36, std::min(.95, std::abs(force) * .00133), -vec * .008,
                        WaterFrame::Nozzle, pos.y + head);
    };
    jet(-1, h.port);
    jet(1, h.starboard);
    h.energy = g.freeDrive && aboard ? 1. : saturate(h.energy + dt * (h.solar - h.watts) / PumpDrive::joules);
    // Planar drag is relative to the water, not the shoreline. Resolve
    // quadratic damping implicitly to avoid velocity flips in the large bore.
    double contact = std::min(1., load.lifted / mass);
    double dtU = dt / (mass * (1. + .11 * contact)), dtV = dt / (mass * (1. + .54 * contact));
    u = resist(u + thrust * dtU, 512.5 * load.drag, dtU);
    v = resist(v + lateral * dtV, 512.5 * load.side, dtV);
    double vertical = gravity * (load.lifted - mass) + .79 * load.up;
    double dv = dt * vertical / (mass + .21 * load.lifted);
    double heave = resist(relative.y + std::clamp(dv, -22. * dt, 78. * dt), 512.5 * load.deck,
                          dt / (mass + .21 * load.lifted));
    hull.v = q.flow + f * u + x * v + V(0., heave, 0.);
    if (length(hull.v) > 62.)
        hull.v = unit(hull.v) * 62.;
    double yawJ = std::max(1., inertia.y * (1. + .32 * contact));
    h.turn =
        resist(h.turn + torque * dt / yawJ, 391. * load.turn, dt / yawJ) * exp(-dt * (.17 + .58 * contact));
    h.turn = std::clamp(h.turn, -2.41, 2.41);
    auto tilt = [&](double& value, double& rate, double moment, double inertia, double bound) {
        double acceleration = std::clamp(moment / std::max(3., inertia), -71., 71.);
        rate = std::clamp((rate + dt * acceleration) * exp(-dt * (1.21 + 3.94 * contact)), -4.25, 4.25);
        value = std::clamp(value + dt * rate, -bound, bound);
        if (std::abs(value) >= bound && value * rate > 0.)
            rate = 0.;
    };
    // The thrust line runs below the centre of mass. Rising onto the wetted
    // planing area reduces the effective trim arm as speed builds.
    tilt(hull.pitch, h.trim, load.pitch * gravity + .124 * thrust * (1. - .58 * smooth(std::abs(u) * .15)),
         inertia.x, 1.04);
    tilt(hull.bank, h.roll, load.roll * gravity + .178 * lateral - .083 * mass * h.turn * u * contact,
         inertia.z, 1.13);
    hull.yaw = wrap(hull.yaw + dt * h.turn);
    // Move the reference point as the assembly rotates around its mass centre.
    hull.p = centre - RigBasis(hull).rotate(cm);
    return q;
}
} // namespace
V Game::localLight() const {
    if (onRock())
        return moonTangent(luna.anchor)
            .local(rockFrame(earth, luna.mars).local(unit(-positionOf(luna.mars ? 4 : moonId, earth))));
    if (system == 2 && !orbit())
        return surveyTangent(skyLocation()).local(redDwarf);
    if (system)
        return lightSource(system);
    auto frame =
        earthFrame(earth, location(), gridNorth(alpine ? valleyOrigin() + active().pos : active().pos));
    return frame.local(unit(-positionOf(3, earth)));
}
double Game::panelFlux(const Piece& p, V light) const {
    if (light.y <= 0. || p.order.product != Collector || p.order.socket == Belly || waterAt(p.p) > p.p.y + .08)
        return 0.;
    // The panel's inclined cover faces the forward edge of its base.
    V f = forward(p.yaw, p.pitch), x = right(p.yaw);
    V normal = (x * cos(p.bank) + x.Cross(f) * sin(p.bank)).Cross(f);
    V collector = normal * .906307787 + f * .422618262;
    double exposure = std::max(0., collector.Dot(light));
    double power = system == 1 ? .14 : system == 2 ? .55 : 1.;
    return power * smooth(light.y / .09) * (.21 + .79 * exposure);
}
double Game::waterAt(V p) const {
    if (onRock())
        return -1.e7;
    return Sea(*this).level(p.x, p.z);
}
double Game::immersed() const {
    if (phase != Phase::Ground || site() > 1)
        return 0.;
    V pos = eye();
    return smooth((waterAt(pos) - pos.y + .15) / .42);
}
// A time jump must not tunnel through a breaker. Integrate just the
// shore window at the fixed tick near a steep front. Far from water
// we only poll for a possible hit. No avatar, rendering or economy steps.
// A whole orbital wait can cover over a thousand swells. Bound its work
// to the current encounter, largest high water and last encounter.
void Game::passBreakers(double elapsed) {
    if (system != 1 || phase != Phase::Ground || !(elapsed > 0.))
        return;
    double start = nightTime(), end = start + elapsed;
    Tide now = tideAt(start);
    double first = start + now.until;
    if (now.centre < 99. && now.centre > -625.)
        first -= (99. - now.centre) / now.speed + now.until;
    if (first > end + 4.)
        return;
    ripples.stop();
    water = {};
    double last = first, tallest = first, high = -1.e9;
    for (double t = first; t <= end + 4.; t += breakerInterval) {
        Tide peak = tideAt(t);
        if (peak.amplitude + peak.height > high) {
            high = peak.amplitude + peak.height;
            tallest = t;
        }
        last = t;
    }
    double previous = start;
    Sea sea(*this);
    auto setTime = [&](double t) {
        sea.t = std::fmod(proper + (t - start), 8192.);
        sea.tide = tideAt(t);
    };
    for (double centre : {first, tallest, last}) {
        double begin = std::max(previous, centre - 4.), finish = std::min(end, centre + 17.);
        if (finish <= begin)
            continue;
        previous = finish;
        auto peak = tideAt(centre);
        bool ship =
            stage == 5 && (peak.height + peak.amplitude + 2.9 > pad().y || (wash.free && wash.quiet < .71));
        bool cargo = std::any_of(work.pieces.begin(), work.pieces.end(), [&](const Piece& p) {
            return p.site == 1 && p.root() && !p.fixed() && flat(p.p, lookout) <= 123. &&
                   (p.rest < .71 || p.p.y - p.foot < peak.height + peak.amplitude + 2.7);
        });
        if (!ship && !cargo)
            continue;
        // Skip the quiet interval, not the actual wet contacts. Use the same
        // group buoyancy, jet, tilt and collision solver as a normal tick.
        // Fixed pieces still take part as obstacles, but the observer does not.
        bool active = true;
        for (double t = begin; t < finish;) {
            if (tideAbort && tideAbort->load(std::memory_order_relaxed))
                return;
            double dt = std::min(finish - t, active ? tick : 1. / 20.);
            t += dt;
            setTime(t);
            water = {};
            if (ship)
                landedShip(*this, sea, dt);
            if (cargo) {
                nearby.clear();
                cargoForces(sea, {}, dt, lookout, true);
            }
            active = (ship && wash.free && wash.quiet < .71) || water.moving || water.contacts ||
                     (sea.tide.centre < 224. && sea.tide.centre > -336.);
            if (!active && sea.tide.centre < -336.)
                break;
        }
    }
    placeRig(work.pieces, rack);
    water = {};
}
void Game::groundForces(const Control& in, double dt) {
    const Sea sea(*this);
    water = {};
    nearby.clear();
    if (sea.site == 1)
        landedShip(*this, sea, dt);
    if (!sailing())
        moveDeck(dt);
    bool walking = mode == Mode::Foot, driving = mode == Mode::Car;
    V start = body.pos;
    auto& s = swim;
    double support = floorAt(start);
    auto person = sample(sea, start + V(0, .91, 0), {.51, 1.82, .44}, body.yaw);
    s.splash *= exp(-dt * 2.9);
    if (person.wet > s.wet)
        s.splash = std::min(1., s.splash + (person.wet - s.wet) * 2.);
    s.wet = person.wet;
    s.depth = person.surface - start.y;
    if (s.depth > 1.69)
        s.air = std::max(0., s.air - dt);
    else
        s.air = std::min(36., s.air + dt * 4.);
    if (s.air <= 0.) {
        command(Command::Recall);
        charge = std::max(10., charge - 30.);
        say("氧气耗尽   /   已紧急回收");
        return;
    }
    s.v.y = vertical;
    if (walking && ski.on)
        stepSki(in, dt, support);
    else if (walking) {
        if (in.jump && start.y <= support + .002 && s.wet < .55)
            s.v.y = 4.9;
        V delta = forward(body.yaw) * in.move + right(body.yaw) * in.strafe;
        if (length(delta) > 1.)
            delta = unit(delta);
        double afloat = smooth((s.wet - .24) / .44);
        if (afloat > 0.) {
            double force = (in.sprint ? 10.7 : 4.62) * (.97 - .17 * cos(2. * helm));
            s.v += (delta * force + V(0., in.lift * 12.5, 0.)) * (afloat * dt);
        }
        if (afloat < 1.)
            moveGround(delta * (dt * (in.sprint ? 7.5 : 4.2) * (1. - afloat) * (1. - .64 * s.wet)));
    }
    if (!sailing() && !traffic.fleet.aboard) {
        // Suit and occupant with an inflated collar displace 111 L at 91 kg.
        integrate(s.v, person, 91., 111., {.51, 1.82, .44}, dt);
        moveSurface(body.pos, {s.v.x * dt, 0., s.v.z * dt}, Mode::Foot);
        if (!site()) {
            if (auto boat = nearFerry(body.pos); boat && boat->contact(body.pos, s.v, .32, 1.82))
                ++water.contacts;
            V pace = (body.pos - start) / dt;
            if (traffic.contact(body.pos, body.yaw, .302, .302, 1.8, 91., pace) > 0.)
                ++water.contacts;
        }
        body.pos.y += s.v.y * dt;
        restOn(body.pos, s.v, floorAt(body.pos), dt);
        vertical = s.v.y;
        if (s.wet > .001) {
            V flow = person.flow;
            double speed = length((body.pos - start) / dt - flow);
            s.splash =
                std::max(s.splash, saturate(.21 * speed) * smooth(s.wet / .64) * smooth((2.08 - s.depth) / .5));
        }
        bob += flat(start, body.pos) * (2.1 - 1.8 * s.wet);
        gait += (saturate(flat(start, body.pos) / (.01 + dt * 3.5)) - gait) * (1. - exp(-15. * dt));
        helm += dt * (3.2 + 4.7 * gait);
        if (s.wet > .01) {
            if (s.depth < 2.26)
                water.add(eye(), body.pos, .36, std::min(1., s.splash + .18 * flat(start, body.pos) / dt + .05),
                          (body.pos - start) / dt - person.flow, WaterFrame::Contact, person.surface);
            if (walking && s.wet > .54 && s.depth < 1.86) {
                // Each hand impulse is opposite the power stroke. The resulting
                // short waves travel independently on the moving local mesh.
                for (int side : {-1, 1}) {
                    double stroke = helm + (side > 0 ? pi : 0.);
                    double hit = std::max(0., -cos(stroke)) * saturate(gait * 1.61 + .057);
                    V p = body.pos + right(body.yaw) * (.34 * side) +
                          forward(body.yaw) * (.47 + .151 * sin(stroke));
                    if (hit > .12)
                        water.add(eye(), p, .205, hit * .55, -forward(body.yaw) * 1.7 - V(0., .7, 0.),
                                  WaterFrame::Contact, person.surface);
                }
            }
            ++water.submerged;
        }
        nearby.add(-1, start + V(0, .88, 0), body.pos + V(0, .88, 0), {.33, .88, .33});
    }
    if ((!site() || alpine) && !work.stripped) {
        Pilot& ev = work.pilot ? roadCar : car;
        V old = ev.pos;
        const auto skin = roadSkin();
        const bool mounted = driving && !work.pilot;
        const double mass = skin.bicycle() && !mounted ? 29. : skin.drive().kg;
        const V box = skin.special() || skin.bicycle() ? skin.size() : V{1.92, 1.52, 4.52};
        const V mid(0., .5 * box.y, 0.);
        if ((driving && !work.pilot) || streetSpeed.Dot(streetSpeed) > .000001 || ev.pos.y < -.2) {
            Probe q = sample(sea, ev.pos + mid, box, ev.yaw);
            if (driving && !work.pilot) {
                bool grounded = ev.pos.y - floorAt(ev.pos) < .018 && streetSpeed.y < .06 && q.wet < .06;
                driveGround(ev, in, q.wet, 1., dt);
                if (grounded) {
                    // Use the axle slope as the tangent velocity at release
                    // so a downhill car does not free-fall from each metre.
                    double tangent = velocity * sin(roadPitch) + motion.lateral * sin(roadBank);
                    streetSpeed.y = std::clamp(tangent, -22., 22.);
                }
            }
            integrate(streetSpeed, q, mass, roadDisplacement * mass / roadMass, box, dt,
                      skin.bicycle() ? (mounted ? .378 : .129) : -1.);
            moveSurface(ev.pos, {streetSpeed.x * dt, 0, streetSpeed.z * dt}, Mode::Car);
            if (!site() && (!driving || work.pilot) &&
                traffic.contact(ev.pos, ev.yaw, skin.bicycle() || skin.special() ? .5 * box.x : 1.038,
                                skin.bicycle() || skin.special() ? .5 * box.z : 2.314,
                                skin.bicycle() || skin.special() ? box.y : 1.77, mass, streetSpeed, nullptr,
                                &panels[coach]) > 0.)
                ++water.contacts;
            ev.pos.y += streetSpeed.y * dt;
            if (!driving || work.pilot)
                park(ev.pos, streetSpeed, floorAt(ev.pos), dt, alpine ? 3.25 : 6.75);
            else
                restOn(ev.pos, streetSpeed, floorAt(ev.pos), dt);
            if (q.wet > .01)
                water.add(eye(), ev.pos, 1.4, .9, (ev.pos - old) / dt - q.flow, WaterFrame::Contact, q.surface);
        }
        double r = skin.bicycle() ? .72 : skin.special() ? .5 * box.z : 1.7;
        nearby.add(-2, old + mid, ev.pos + mid, {r, mid.y, r});
    }
    cargoForces(sea, in, dt, start, false);
}
void Game::cargoForces(const Sea& sea, const Control& in, double dt, V start, bool waiting) {
    if (work.pieces.empty())
        return;
    bool driving = mode == Mode::Car;
    auto& s = swim;
    V viewer = waiting ? start : eye();
    auto& all = work.pieces;
    V light;
    bool sampledLight = false;
    for (int i = 0; i < int(all.size()); ++i) {
        Piece& p = all[i];
        if (p.site != site())
            continue;
        V from = p.p - (waiting ? start : body.pos);
        bool pilot = p.id == work.pilot;
        bool boat = p.helm >= 0;
        bool ridden = boat && all[p.helm].id == work.skipper;
        if (!pilot && !ridden && from.Dot(from) > 122. * 122. && length(viewer - p.p) > 122.) {
            ++water.sleeping;
            continue;
        }
        if (!waiting && p.order.product == Collector && length(from) < 8. &&
            (charge < 100. || droneCharge < 100.)) {
            if (!sampledLight) {
                light = localLight();
                sampledLight = true;
            }
            double solar = panelFlux(p, light);
            charge = std::min(100., charge + solar * dt * 2.4);
            droneCharge = std::min(100., droneCharge + solar * dt * 2.9);
        }
        if (!waiting && p.order.product == DroneBay && length(from) < 6.)
            droneCharge = std::min(100., droneCharge + dt * 7.);
        if (!p.root())
            continue;
        auto box = waterBox(p);
        double r = .5 * std::max(box.x, box.z), half = uprightPrint(p) ? box.y * .5 : p.foot;
        V old = p.p, extent(r, box.y * .5, r);
        V before = p.v;
        auto registerGroup = [&]() {
            nearby.add(i, old, p.p, extent);
            V d = p.p - old;
            for (int j = p.first; j >= 0; j = all[j].next) {
                auto& child = all[j];
                double radius = .5 * std::max(child.size.x, child.size.z);
                nearby.add(j, child.p, child.p + d, {radius, child.size.y * .5, radius});
            }
        };
        // A deck can sail out from under an inactive piece when the player
        // leaves the area or advances time. Keep its sleep state only while
        // a support still exists there. Static quays need no extra updates.
        if (!sea.site && p.rest > .7 && SeaTraffic::channel(p.p) && p.p.y - half > floorAt(p.p) + .035)
            p.rest = 0.;
        if (p.fixed() ||
            (!pilot && !ridden && p.rest > .7 &&
             (sea.site > 1 || (sea.site == 0 && p.p.y - half > -1.61) ||
              (sea.site == 1 && (p.p.y - half > sea.tide.height + sea.tide.amplitude + 2.7 ||
                                 (p.p.y - half > sea.tide.height + 1.15 &&
                                  (sea.tide.centre > p.p.z + 225. || sea.tide.centre < -336.))))))) {
            ++water.sleeping;
            registerGroup();
            continue;
        }
        ++water.moving;
        Probe q;
        if (boat) {
            q = skiffMotion(*this, sea, p, in, dt, viewer, sampledLight, light);
            p.wet = q.wet;
        } else {
            q = sample(sea, p.p, box, p.yaw);
            p.wet = q.wet;
            if (pilot) {
                car.pos = p.p - V(0., half, 0.);
                driveGround(car, in, q.wet, .74 * sqrt(p.kg / p.mass()), dt);
                p.yaw = car.yaw;
                p.p = car.pos + V(0., half, 0.);
            }
            // A flat list on the root contains all welded descendants, in any
            // print order. Sample each wet shape once. A pontoon can supply lift
            // even while its parent is completely clear of the water.
            double litres = p.volume;
            double dragArea = -1.;
            if (p.first >= 0 && sea.site <= 1) {
                double lift = p.displaced * q.wet;
                V moment{}, flux = q.flow * lift;
                double projected = area(p.size) * q.wet;
                double tilt = q.pitch * lift, roll = q.bank * lift, heave = q.lift * lift;
                for (int j = p.first; j >= 0; j = all[j].next) {
                    Piece& child = all[j];
                    auto s = sample(sea, child.p, child.size, child.yaw);
                    child.wet = s.wet;
                    if (s.wet <= 0.)
                        continue;
                    double displaced = child.displaced * s.wet;
                    lift += displaced;
                    moment += child.offset * displaced;
                    flux += s.flow * displaced;
                    tilt += s.pitch * displaced;
                    roll += s.bank * displaced;
                    heave += s.lift * displaced;
                    projected += area(child.size) * s.wet;
                    q.surface = std::max(q.surface, s.surface);
                    if (std::abs(s.surface - child.p.y) < child.size.y * .5 + .31)
                        water.add(viewer, child.p, child.radius(),
                                  std::min(.86, .06 + .108 * length(p.v - s.flow)), p.v - s.flow);
                }
                if (lift > 1.e-10) {
                    q.wet = lift / litres;
                    dragArea = projected / std::max(.000001, q.wet);
                    V lever = moment / lift - p.centreMass;
                    q.flow = flux / lift;
                    q.lift = heave / lift;
                    double response = .41 * std::min(1., lift / p.mass()) / std::max(.2, p.reach);
                    q.pitch = std::clamp(tilt / lift - response * lever.z, -.82, .82);
                    q.bank = std::clamp(roll / lift + response * lever.x, -.82, .82);
                }
            }
            p.wet = q.wet;
            integrate(p.v, q, p.mass(), litres, box, dt, dragArea);
        }
        p.p += p.v * dt;
        if (q.wet > .01) {
            ++water.submerged;
            if (!waiting && q.surface - p.p.y < half + .39) {
                F mark{};
                if (sea.site == 1 && flat(viewer, p.p) < 65.) {
                    double w = .53 * box.x + .05, d = .53 * box.z + .05;
                    mark = F{float(cos(p.yaw) / w), float(sin(p.yaw) / w), float(w / d)};
                }
                water.add(viewer, p.p, r, std::min(1., .09 + length(p.v - q.flow) * .17 + length(p.v) * .071),
                          p.v - q.flow + p.v * .17, p.helm >= 0 ? WaterFrame::Bow : WaterFrame::Contact,
                          q.surface, mark);
            }
        }
        if (auto boat = nearFerry(p.p)) {
            V keel = p.p - V(0., half, 0.);
            if (boat->contact(keel, p.v, p.radius(), p.foot + p.top)) {
                p.p = keel + V(0., half, 0.);
                ++water.contacts;
            }
        }
        if (!sea.site && contactPiles(p, all))
            ++water.contacts;
        double ground = floorAt(p.p) + half;
        restOn(p.p, p.v, ground, dt, 4.6);
        double pitch = q.pitch, bank = q.bank;
        if (p.p.y <= ground + .003) {
            auto slope = [&](V direction) {
                return std::clamp(
                    atan((floorAt(p.p + direction) - floorAt(p.p - direction)) / (2. * length(direction))),
                    -.62, .62);
            };
            if (site() || ground != half) {
                pitch = slope(forward(p.yaw) * (.37 * p.size.z));
                bank = slope(right(p.yaw) * (.37 * p.size.x));
            }
            if (length(p.v) < .014 && !pilot && p.wet < .01)
                p.rest += dt;
            else
                p.rest = 0.;
        } else
            p.rest = 0.;
        topple(p, q, q.flow - before, pitch, bank);
        double damp = 1. - exp(-dt * (p.rover() ? 7. : 4.3));
        if (!boat || p.p.y <= ground + .003) {
            p.pitch += std::clamp((pitch - p.pitch) * damp, -7.4 * dt, 7.4 * dt);
            p.bank += std::clamp((bank - p.bank) * damp, -7.4 * dt, 7.4 * dt);
            if (boat) {
                auto& drive = all[p.helm].drive;
                drive.turn *= exp(-dt * 5.);
                drive.vane = 0.;
                drive.trim *= exp(-dt * 7.);
                drive.roll *= exp(-dt * 7.);
            }
        }
        registerGroup();
    }

    nearby.resolve();
    if (!nearby.pairs.empty())
        placeRig(work.pieces, rack);
    struct Contact {
        V* pos;
        V* speed;
        double radius, height, inverse;
        V input;
        V offset{};
        double bottom = 0.;
        int owner = -1;
    };
    auto proxy = [&](int i) -> Contact {
        if (i == -1)
            return {&body.pos, &s.v, .33, .88, 1. / 91., (body.pos - start) / dt - s.v};
        if (i == -2) {
            Pilot& ev = work.pilot ? roadCar : car;
            auto skin = roadSkin();
            bool ride = driving && !work.pilot;
            return {&ev.pos,
                    &streetSpeed,
                    skin.bicycle()   ? .65
                    : skin.special() ? .37 * skin.size().z
                                     : 1.52,
                    skin.bicycle() || skin.special() ? .5 * skin.size().y : .76,
                    1. / (skin.bicycle() && !ride ? 29. : skin.drive().kg),
                    ride ? forward(ev.yaw) * velocity : V{}};
        }
        const auto& child = all[i];
        auto& p = all[child.base];
        auto box = waterBox(child);
        return {&p.p,
                &p.v,
                std::max(.03, .5 * std::max(box.x, box.z)),
                .5 * box.y,
                p.fixed() ? 0.
                          : 1. / (p.mass() +
                                  (p.helm >= 0 && all[p.helm].id == work.skipper ? PumpDrive::pilotMass : 0.)),
                work.pilot == p.id ? forward(p.yaw) * velocity : V{},
                child.p - p.p,
                uprightPrint(p) ? box.y * .5 : p.foot,
                child.base};
    };
    for (auto pair : nearby.pairs) {
        auto a = proxy(pair.a), b = proxy(pair.b);
        if (a.pos == b.pos || a.inverse + b.inverse == 0.)
            continue;
        V centerA = *a.pos + a.offset, centerB = *b.pos + b.offset;
        if (pair.a < 0)
            centerA.y += a.height;
        if (pair.b < 0)
            centerB.y += b.height;
        V delta = centerB - centerA;
        if (std::abs(delta.y) >= a.height + b.height)
            continue;
        delta.y = 0.;
        double depth = a.radius + b.radius - length(delta);
        if (depth <= 0.)
            continue;
        V axis = safeUnit(delta);
        double normal = axis.Dot(*b.speed + b.input - *a.speed - a.input);
        double reduced = 1. / (a.inverse + b.inverse);
        double impulse = std::min(24., std::max(0., -normal * 1.09)) * reduced;
        auto resolve = [&](Contact& c, int id, double sign) {
            if (c.inverse == 0.)
                return;
            *c.pos += axis * (sign * c.inverse * reduced * std::min(.45, depth));
            *c.speed += axis * (sign * c.inverse * impulse);
            c.pos->y = std::max(c.pos->y, floorAt(*c.pos) + c.bottom);
            if (id >= 0)
                all[c.owner].rest = 0.;
        };
        resolve(a, pair.a, -1.);
        resolve(b, pair.b, 1.);
        ++water.contacts;
    }
    if (waiting) {
        if (water.moving || water.contacts)
            placeRig(work.pieces, rack);
        return;
    }
    if (auto* p = work.find(work.pilot))
        car.pos = p->p - V(0, .5 * p->size.y, 0.);
    attach();
    if (sailing()) {
        rideSkiff();
        const auto& seat = *helmPod();
        if (std::abs(seat.bank) > 1.01 || std::abs(seat.pitch) > .952 ||
            sea.level(seat.p.x, seat.p.z) > seat.p.y + .91)
            leaveSkiff(true);
    }
}
} // namespace tide
