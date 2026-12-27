#include "World.h"

namespace tide {
namespace {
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
        double age = (p.z - tide.centre + 7. * sin(.029 * p.x) + 2.3 * sin(.081 * p.x)) / tide.speed;
        double shoal = 1. - smooth((p.z - 9.) / 78.);
        double front = 1. - smooth((age + .05) / (2.25 - 1.43 * shoal));
        double envelope = smooth((age + .17) / (3. - 1.98 * shoal)) *
                          smooth((11.1 - 6.8 * shoal - age) / (5.1 - 3. * shoal)) * smooth((p.z + 4.) / 31.);
        double drainage =
            envelope * (.29 - .038 * shoal) * tide.speed * tide.amplitude / (88. + tide.amplitude);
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
} // namespace
V Game::localLight() const {
    if (onMoon())
        return moonTangent(luna.anchor).local(moonFrame(earth).local(unit(-positionOf(moonId, earth))));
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
    if (onMoon())
        return -1.e7;
    return Sea(*this).level(p.x, p.z);
}
double Game::immersed() const {
    if (phase != Phase::Ground || site() > 1)
        return 0.;
    V pos = eye();
    return smooth((waterAt(pos) - pos.y + .15) / .42);
}
void Game::groundForces(const Control& in, double dt) {
    const Sea sea(*this);
    water = {};
    nearby.clear();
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
                      (body.pos - start) / dt - person.flow);
        if (walking && s.wet > .54 && s.depth < 1.86) {
            // Each hand impulse is opposite the power stroke. The resulting
            // short waves travel independently on the moving local mesh.
            for (int side : {-1, 1}) {
                double stroke = helm + (side > 0 ? pi : 0.);
                double hit = std::max(0., -cos(stroke)) * saturate(gait * 1.61 + .057);
                V p =
                    body.pos + right(body.yaw) * (.34 * side) + forward(body.yaw) * (.47 + .151 * sin(stroke));
                if (hit > .12)
                    water.add(eye(), p, .205, hit * .55, -forward(body.yaw) * 1.7 - V(0., .7, 0.));
            }
        }
        ++water.submerged;
    }
    nearby.add(-1, start + V(0, .88, 0), body.pos + V(0, .88, 0), {.33, .88, .33});
    if ((!site() || alpine) && !work.stripped) {
        Pilot& ev = work.pilot ? roadCar : car;
        V old = ev.pos;
        if ((driving && !work.pilot) || streetSpeed.Dot(streetSpeed) > .000001 || ev.pos.y < -.2) {
            Probe q = sample(sea, ev.pos + V(0, .76, 0), {1.92, 1.52, 4.52}, ev.yaw);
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
            integrate(streetSpeed, q, roadMass, roadDisplacement, {1.92, 1.52, 4.52}, dt);
            moveSurface(ev.pos, {streetSpeed.x * dt, 0, streetSpeed.z * dt}, Mode::Car);
            if (!site() && (!driving || work.pilot) &&
                traffic.contact(ev.pos, ev.yaw, 1.038, 2.314, 1.77, roadMass, streetSpeed) > 0.)
                ++water.contacts;
            ev.pos.y += streetSpeed.y * dt;
            if (!driving || work.pilot)
                park(ev.pos, streetSpeed, floorAt(ev.pos), dt, alpine ? 3.25 : 6.75);
            else
                restOn(ev.pos, streetSpeed, floorAt(ev.pos), dt);
            if (q.wet > .01)
                water.add(eye(), ev.pos, 1.4, .9, (ev.pos - old) / dt - q.flow);
        }
        nearby.add(-2, old + V(0, .76, 0), ev.pos + V(0, .76, 0), {1.7, .76, 1.7});
    }
    if (work.pieces.empty())
        return;
    V viewer = eye();
    auto& all = work.pieces;
    V light;
    bool sampledLight = false;
    for (int i = 0; i < int(all.size()); ++i) {
        Piece& p = all[i];
        if (p.site != site())
            continue;
        V from = p.p - body.pos;
        bool pilot = p.id == work.pilot;
        if (!pilot && from.Dot(from) > 122. * 122. && length(viewer - p.p) > 122.) {
            ++water.sleeping;
            continue;
        }
        if (p.order.product == Collector && length(from) < 8. && (charge < 100. || droneCharge < 100.)) {
            if (!sampledLight) {
                light = localLight();
                sampledLight = true;
            }
            double solar = panelFlux(p, light);
            charge = std::min(100., charge + solar * dt * 2.4);
            droneCharge = std::min(100., droneCharge + solar * dt * 2.9);
        }
        if (p.order.product == DroneBay && length(from) < 6.)
            droneCharge = std::min(100., droneCharge + dt * 7.);
        if (!p.root())
            continue;
        double r = .5 * std::max(p.size.x, p.size.z), half = p.foot;
        V old = p.p, extent(r, p.size.y * .5, r);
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
        if (p.fixed() || (!pilot && p.rest > .7 &&
                          (sea.site > 1 || (sea.site == 0 && p.p.y - half > -1.61) ||
                           (sea.site == 1 && p.p.y - half > sea.tide.height + sea.tide.amplitude + 2.7)))) {
            ++water.sleeping;
            registerGroup();
            continue;
        }
        ++water.moving;
        auto q = sample(sea, p.p, p.size, p.yaw);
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
            double tilt = q.pitch * lift, roll = q.bank * lift;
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
                projected += area(child.size) * s.wet;
                q.surface = std::max(q.surface, s.surface);
                if (std::abs(s.surface - child.p.y) < child.size.y * .5 + .31)
                    water.add(viewer, child.p, child.radius(), std::min(.86, .06 + .108 * length(p.v - s.flow)),
                              p.v - s.flow);
            }
            if (lift > 1.e-10) {
                q.wet = lift / litres;
                dragArea = projected / std::max(.000001, q.wet);
                V lever = moment / lift - p.centreMass;
                q.flow = flux / lift;
                double response = .41 * std::min(1., lift / p.mass()) / std::max(.2, p.reach);
                q.pitch = std::clamp(tilt / lift - response * lever.z, -.82, .82);
                q.bank = std::clamp(roll / lift + response * lever.x, -.82, .82);
            }
        }
        p.wet = q.wet;
        integrate(p.v, q, p.mass(), litres, p.size, dt, dragArea);
        p.p += p.v * dt;
        if (q.wet > .01) {
            ++water.submerged;
            if (q.surface - p.p.y < half + .39)
                water.add(viewer, p.p, r, std::min(1., .09 + length(p.v - q.flow) * .17 + length(p.v) * .071),
                          p.v - q.flow + p.v * .17);
        }
        if (auto boat = nearFerry(p.p)) {
            V keel = p.p - V(0., half, 0.);
            if (boat->contact(keel, p.v, p.radius(), p.foot + p.top)) {
                p.p = keel + V(0., half, 0.);
                ++water.contacts;
            }
        }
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
        double damp = 1. - exp(-dt * (p.rover() ? 7. : 4.3));
        p.pitch += (pitch - p.pitch) * damp;
        p.bank += (bank - p.bank) * damp;
        registerGroup();
    }

    nearby.resolve();
    if (!nearby.pairs.empty())
        poseRig(work.pieces, system, pad(), site());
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
            return {&ev.pos, &streetSpeed,  1.52,
                    .76,     1. / roadMass, driving && !work.pilot ? forward(ev.yaw) * velocity : V{}};
        }
        const auto& child = all[i];
        auto& p = all[child.base];
        return {&p.p,
                &p.v,
                std::max(.03, .5 * std::max(child.size.x, child.size.z)),
                .5 * child.size.y,
                p.fixed() ? 0. : 1. / p.mass(),
                work.pilot == p.id ? forward(p.yaw) * velocity : V{},
                child.p - p.p,
                p.foot,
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
    if (auto* p = work.find(work.pilot))
        car.pos = p->p - V(0, .5 * p->size.y, 0.);
    attach();
}
} // namespace tide
