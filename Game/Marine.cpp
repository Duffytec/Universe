#include "World.h"
namespace tide {
namespace {
constexpr double noDeck = -1.e6, deck = .739, roof = 3.024;
bool cabin(V q, double extra = 0.) {
    return fabs(q.x) < 1.674 + extra && q.z < 1.53 + extra && q.z > -3.23 - extra;
}
bool seats(V q, double extra = 0.) {
    return std::abs(q.x) > 1.42 - extra && q.z > 1.82 - extra && q.z < 3.9 + extra;
}
double top(V q) {
    if (cabin(q))
        return roof;
    return seats(q) ? 1.188 : deck;
}
bool plan(V q, double r = 0.) {
    return std::abs(q.x) < 1.968 + r && std::abs(q.z) < 4.75 + r;
}
} // namespace
// Integrate a cubic speed profile exactly in arclength. Speed and
// acceleration both match at the pier and at the start of cruise.
double ShuttleBoat::schedule(double t) {
    double step = circuit / SeaTraffic::count;
    double phase = fmod(t - firstStop, step);
    if (phase < 0.)
        phase += step;
    return phase <= dwell ? phase - dwell : step - phase;
}
double ShuttleBoat::pierHeight(double x) {
    return std::max(-1.196, (x + 7.) * .076);
}
bool ShuttleBoat::atPier(V p) {
    return overPier(p) && p.y >= pierHeight(p.x) - .34 && p.y < pierHeight(p.x) + 2.1;
}
void ShuttleBoat::steer(int id, double t) {
    double phase = fmod(t - firstStop + id * (circuit / SeaTraffic::count), circuit);
    if (phase < 0.)
        phase += circuit;
    double s = 0.;
    speed = 0.;
    if (phase > dwell) {
        double age = phase - dwell, left = circuit - phase;
        double edge = std::min(age, left);
        if (edge < accelTime) {
            double u = edge / accelTime;
            speed = cruise * smooth(u);
            double ds = cruise * accelTime * u * u * u * (1. - .5 * u);
            s = left < age ? lengthM - ds : ds;
        } else {
            speed = cruise;
            s = cruise * (age - .5 * accelTime);
        }
    }
    // Integer shaft turns per lap avoid a phase jump at the berth.
    shaft = 2. * pi * (s / lengthM) * 1403.;
    s += trackZ + .5 * straight - berthZ;
    if (s >= lengthM)
        s -= lengthM;
    onTrack(s);
}
// The chart and physics share the same arclength parameter in [0,lengthM).
void ShuttleBoat::onTrack(double s) {
    bool far = s >= lengthM * .5;
    if (far)
        s -= lengthM * .5;
    double bend = std::max(0., s - straight) / radius;
    course = wrap(-bend + (far ? pi : 0.));
    rate = s > straight ? -speed / radius : 0.;
    double dx = radius * cos(bend);
    double dz = straight * .5 - std::min(s, straight) - radius * sin(bend);
    centre = {trackX + (far ? -dx : dx), -2., trackZ + (far ? -dz : dz)};
    R = right(course);
    Z = -forward(course);
    x = R;
    y = {0., 1., 0.};
    z = Z;
}
void ShuttleBoat::trim(const WindSea& swell, const Ripples& ring) {
    // Fit the hydrostatic water plane to six columns through the two
    // waterplanes. Least-squares moments suppress short chop along the hull.
    double heave = 0., roll = 0., pitch = 0.;
    for (int s : {-1, 1}) {
        V a = centre + R * (1.55 * s);
        for (int k : {-1, 0, 1}) {
            V p = a + Z * (3.26 * k);
            double eta = swell.height(p.x, p.z);
            if (!ring.site)
                eta += ring.sample(p.x, p.z);
            heave += eta;
            roll += eta * s;
            pitch += eta * k;
        }
    }
    centre.y += heave / 6.;
    x = unit(R + V(0., roll / (6. * 1.55), 0.));
    y = unit((Z + V(0., pitch / (4. * 3.26), 0.)).Cross(x));
    z = x.Cross(y);
}
void ShuttleBoat::wake(WaterFrame& water, V eye) const {
    if (speed < .25 || (eye - centre).GetSquaredLength() > 20. * 20.)
        return;
    for (int s : {-1, 1}) {
        V p = toWorld({s * 1.55, 0., -3.68});
        water.add(eye, p, .68, .798 * speed / cruise, speedAt(p) + V(0., .71, 0.));
        V q = toWorld(screw(s) + V(0., screwDepth, 0.));
        water.add(eye, q, .58, .75 * speed / cruise, speedAt(q) * 1.55 + V(0., -.54, 0.));
    }
}
double ShuttleBoat::surface(V p) const {
    // Solve the inclined deck plane using world XZ. Only report a landing
    // surface to probes arriving from above. Swimmers can pass under the keel.
    V d = p - centre;
    double h = (deck - d.x * y.x - d.z * y.z) / y.y;
    V local = toLocal({p.x, centre.y + h, p.z});
    if (!plan(local))
        return noDeck;
    double result = centre.y + h + (top(local) - deck) / y.y;
    return p.y >= result - .23 ? result : noDeck;
}
bool ShuttleBoat::aboard(V foot) const {
    double h = surface(foot);
    return std::abs(h - foot.y) < .094;
}
bool ShuttleBoat::ladder(V foot) const {
    V q = toLocal(foot + V(0., 1.27, 0.));
    return q.z > 3.99 && q.z < 7.65 && std::abs(q.x) < 1.62 && q.y > -1.54 && q.y < 1.42;
}
bool ShuttleBoat::blocked(V p, double r) const {
    V q = toLocal(p);
    if (!plan(q, r) || q.y < -2.58 || q.y > 4.13)
        return false;
    if (q.y < .519)
        return q.y > -1.13 || (r > .3 && q.y > -2.36);
    if (q.y < 2.86 && cabin(q, r))
        return true;
    if (q.y < 1.16 && q.z > 4.48 - r && std::abs(std::abs(q.x) - 1.392) < .29 + r)
        return true;
    if (q.y < 1.053 && seats(q, r))
        return true;
    return q.y > 2.85 && std::abs(q.z + 2.14) < .18 + r && std::abs(q.x) < 1.46 + r && q.y < 4.;
}
bool ShuttleBoat::contact(V& p, V& velocity, double r, double height) const {
    // Rounded horizontal contact. Solve relative to the local moving
    // boundary so a passing bow can push a swimmer or a loose printed part.
    V d = p - centre;
    if (std::abs(d.x) > 7. + r || std::abs(d.z) > 7. + r)
        return false;
    double a = d.Dot(R), b = d.Dot(Z);
    if (d.y + height < -.74 || d.y > .79 + .112 * (std::abs(a) + std::abs(b)))
        return false;
    if (toLocal(p).y > deck - .2)
        return false;
    double w = halfBeam - .162 * std::max(0., -b - 3.);
    double u = w + r - std::abs(a), v = halfLength + r - std::abs(b);
    if (u <= 0. || v <= 0.)
        return false;
    V n = u < v ? R * (a < 0. ? -1. : 1.) : Z * (b < 0. ? -1. : 1.);
    p += n * (std::min(u, v) + .001);
    double relative = (velocity - speedAt(p)).Dot(n);
    if (relative < 0.)
        velocity -= n * (1.016 * relative);
    return true;
}
void SeaTraffic::sample(double earth, double proper, const Ripples& ring) {
    if (last == earth && waves == proper)
        return;
    prior = last;
    previous = ships;
    last = earth;
    waves = proper;
    WindSea swell({}, proper);
    for (int k = 0; k < count; ++k) {
        ships[k].steer(k, earth);
        ships[k].trim(swell, ring);
    }
}
const ShuttleBoat* SeaTraffic::at(V p) const {
    for (auto& ship : ships) {
        auto d = p - ship.centre;
        if (d.x * d.x + d.z * d.z < 100.)
            return &ship;
    }
    return nullptr;
}
const SeaTraffic& Game::ferries() const {
    boats.sample(earth, proper, ripples);
    return boats;
}
const ShuttleBoat* Game::nearFerry(V p) const {
    if (!SeaTraffic::channel(p) || site())
        return nullptr;
    return ferries().at(p);
}
void Game::boardFerry() {
    auto vessel = nearFerry(body.pos);
    if (!vessel || mode != Mode::Foot)
        return;
    if (vessel->aboard(body.pos) && vessel->moored()) {
        body.pos = {-27.1, ShuttleBoat::pierHeight(-27.1), ShuttleBoat::dockZ};
        body.yaw = pi * .5;
        body.pitch = -.071;
        swim = {};
        vertical = 0.;
        say("已抵达渡口");
    } else if (vessel->aboard(body.pos)) {
        body.pos = vessel->toWorld({0., -.977, 5.914});
        swim.v = vessel->speedAt(body.pos) * .74;
        vertical = swim.v.y = .21;
        say("离开渡船");
    } else if (vessel->ladder(body.pos) ||
               (vessel->moored() && ShuttleBoat::atPier(body.pos) && body.pos.x < -25.62)) {
        body.pos = vessel->toWorld({0., deck, 3.214});
        swim = {};
        vertical = 0.;
        body.yaw = wrap(vessel->course + pi);
        body.pitch = -.143;
        say("已登船     T 快进");
    }
}
void Game::moveDeck(double dt) {
    if (site() || !(SeaTraffic::channel(body.pos) || SeaTraffic::channel(active().pos)))
        return;
    const auto& now = ferries();
    V view = eye();
    for (const auto& boat : now.ships)
        boat.wake(water, view);
    // Transport contacts in the old local frame. No accumulated platform
    // displacement or path replay is required when a saved trip is resumed.
    auto carry = [&](V& p, double foot, double& yaw) {
        const auto* ship = nearFerry(p);
        if (!ship)
            return 0.;
        int index = int(ship - now.ships.data());
        ShuttleBoat prev = now.previous[index];
        if (std::abs(now.prior - (earth - dt)) > 1.e-7) {
            prev.steer(index, earth - dt);
            prev.trim(WindSea({}, proper - dt), ripples);
        }
        V q = p - V(0., foot, 0.);
        if (!prev.aboard(q))
            return 0.;
        V l = prev.toLocal(q);
        l.y = top(l);
        p = ship->toWorld(l) + V(0., foot, 0.);
        double a = wrap(ship->course - prev.course);
        yaw = wrap(yaw + a);
        return a;
    };
    if (swim.v.y < .26)
        carry(body.pos, 0., body.yaw);
    if (mode == Mode::Drone && quad.stopped) {
        double a = carry(drone.pos, quad.spec().skids, drone.yaw);
        if (a != 0.) {
            quad.heading = wrap(quad.heading + a);
            quad.q = Quaternion::view(a, 0.) * quad.q;
        }
    }
    for (auto& p : work.pieces)
        if (p.site == 0 && p.root() && !p.fixed() && p.v.y < .26 && SeaTraffic::channel(p.p))
            carry(p.p, p.foot, p.yaw);
}
} // namespace tide
