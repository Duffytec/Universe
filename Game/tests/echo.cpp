#include "World.h"
#include "Kerr.h"
#include <iostream>
#include <stdexcept>
#include <random>
using namespace tide;
void need(bool x, const char* msg) {
    if (!x)
        throw std::runtime_error(msg);
}
void metric() {
    constexpr double c = lightSpeed;
    need(std::abs(bodies[10].periodDays * 86400. - nightPeriod) < 1.e-8 &&
             std::abs(bodies[9].radiusKm / massKm - horizonM) < 1.e-12 &&
             std::isfinite(length(positionOf(10, 0.))),
         "Kerr ephemeris initialized");
    double returnError = 0., clockError = 0.;
    need(std::abs(kerrISCO(0.) - 6.) < 1.e-12 && std::abs(stableOrbit - 3.39312847018163) < 1.e-12 &&
             std::abs(kerrISCO(-echoSpin) - 8.14296546483431) < 1.e-10,
         "prograde and retrograde ISCO");
    for (double a : {0., echoSpin})
        for (double r : rings) {
            V p(r * massKm, 0., 0.);
            EchoObserver o(p, a);
            double period = 2. * pi * massTime * (pow(r, 1.5) + a);
            double j = a / pow(r, 1.5);
            double k = sqrt(1. - 3. / r + 2. * j) / (1. + j);
            need(fabs(o.ratio({}) * k - 1.) < 1.e-12, "orbit time dilation");
            need(fabs(length(o.coordinate({})) / c - r / (pow(r, 1.5) + a)) < 1.e-12, "Kepler rate");
            if (!a)
                need(fabs(sin(o.shadow()) * r / o.lapse - 3. * sqrt(3.)) < 1.e-10, "shadow");
            EchoObserver::Motion q{p, {}, 0.};
            double elapsed = 0.;
            int arc = r < kerrISCO(a) ? 120 : 720; // unstable circular orbits: test a sixth of a turn
            for (int i = 0; i < arc; i++) {
                q = EchoObserver(q.p, a).coast(q.v, k * period / 720.);
                elapsed += q.seconds;
            }
            double phase = arc * 2. * pi / 720.;
            V expected = V(cos(phase), 0., -sin(phase)) * length(p);
            returnError = std::max(returnError, length(q.p - expected) / length(p));
            clockError = std::max(clockError, fabs(elapsed / period - arc / 720.));
            std::cout << "a=" << a << " r=" << r << " M  t/tau " << o.ratio({}) << "  shadow "
                      << o.shadow() * 180. / pi << " deg  error " << length(q.p - expected) / length(p) << "\n";
        }
    std::cout << "Circular relative errors  position " << returnError << "  clock " << clockError << "\n";
    need(returnError < 1.e-9 && clockError < 1.e-11, "circular drift");
    // A counter-rotating circular orbit needs the other root of the
    // Kerr circular equation, not simply the opposite local speed.
    for (double r : {8.5, 12., 24.}) {
        V origin(r * massKm, 0., 0.);
        EchoObserver o(origin);
        const auto duration = 2. * pi * massTime * (r * sqrt(r) - echoSpin);
        const auto omega = -1. / (r * sqrt(r) - echoSpin);
        auto speed = o.relative(o.east * (r * o.eastScale * (omega - o.drag) * c / o.lapse));
        auto period = duration / kerrClock(r, -echoSpin);
        auto p = origin;
        for (int k = 0; k < 360; ++k) {
            auto leg = EchoObserver(p).coast(speed, period / 360.);
            p = leg.p;
            speed = leg.v;
        }
        need(length(p - origin) / length(origin) < 1.e-8, "retrograde orbit drift");
    }
    double maxZero = 0., maxSlope = 0.;
    for (double radius : rings)
        for (double angle : {-pi * .5, -1.51, -.8, 0., .7, 1.52, pi * .5}) {
            EchoObserver o(V(cos(angle), sin(angle), 0.) * (radius * massKm));
            double prev = 0.;
            for (int k = 0; k <= 96; ++k) {
                double along = k / 48. - 1.;
                CriticalCurve edge(o, along);
                double s = edge.sphere, l = edge.lambda, C = edge.carter + (l - o.a) * (l - o.a);
                double P = s * s + o.a * o.a - o.a * l;
                double val = P * P - (s * s - 2. * s + o.a * o.a) * C;
                double slope = 4. * s * P - (2. * s - 2.) * C;
                double observed = o.eastScale * radius * cos(angle) * along * sin(edge.angle);
                double expected = -observed / (o.lapse - o.drag * observed);
                need(std::abs(expected - l) < 2.e-7 && edge.angle >= prev - 1.e-8 && edge.angle < pi,
                     "local shadow position");
                maxZero = std::max(maxZero, std::abs(val));
                maxSlope = std::max(maxSlope, std::abs(slope));
                prev = edge.angle;
            }
        }
    std::cout << "Spherical photon orbits max R " << maxZero << ", dR/dr " << maxSlope << "\n";
    need(maxZero < 1.e-9 && maxSlope < 1.e-9, "critical photon orbits");
    std::mt19937 rng(4519);
    auto random = [&] { return 2. * double(rng()) / rng.max() - 1.; };
    double dm = 0., dl = 0., de = 0., dr = 0., di = 0., dq = 0., zero = 0.;
    for (int i = 0; i < 12000; i++) {
        V p = unit(V(random(), random(), random())) * ((17. + 13.57 * random()) * massKm);
        V v = unit(V(random(), random(), random())) * (.95 * c * random());
        if (i < 6)
            p = {0., (i & 1 ? 1. : -1.) * (5. + i) * massKm, 0.};
        auto conserved = [](V point, V speed) {
            EchoObserver o(point);
            V u = o.stationary(speed) / lightSpeed;
            double gamma = gammaOf(length(u));
            u *= gamma;
            const V n = o.normal;
            double r = o.radius, a = echoSpin;
            // Direct evaluation of E, Lz and Carter Q using metric
            // coefficients. Avoid a 0/0 at the spin axis.
            double sigma = r * r + a * a * n.y * n.y;
            double ell =
                V(n.z, 0., -n.x).Dot(u) * sqrt((r * r + a * a) + 2. * a * a * r * (1. - n.y * n.y) / sigma);
            double e = gamma * o.lapse + o.drag * ell;
            double q = sigma * n.Cross(u).Dot(n.Cross(u)) - ell * ell + a * a * n.y * n.y * (1. - e * e) +
                       (1. + 2. * r / sigma) * a * a * V(n.z, 0., -n.x).Dot(u) * V(n.z, 0., -n.x).Dot(u);
            return V(e, ell, q);
        };
        // Zero spin regains full conservation of angular momentum.
        EchoObserver sch(p, 0.);
        auto s = sch.coast(v, std::min(30., sch.maxStep(v)));
        auto L = [](V p, V v) {
            auto us = EchoObserver(p, 0.).stationary(v);
            return p.Cross(us) * gammaOf(length(us) / lightSpeed);
        };
        zero = std::max(zero, length(L(p, v) - L(s.p, s.v)) / (c * length(p)));
        EchoObserver a(p);
        dm = std::max(dm, length(a.relative(a.stationary(v)) - v) / c);
        auto first = conserved(p, v);
        double dt = std::min(30., a.maxStep(v));
        auto q = a.coast(v, dt);
        auto last = conserved(q.p, q.v);
        auto back = EchoObserver(q.p).coast(q.v, -dt);
        dr = std::max(dr, length(back.p - p) / length(p));
        de = std::max(de, std::abs(first.x / last.x - 1.));
        dl = std::max(dl, std::abs(first.y - last.y) / a.radius);
        dq = std::max(dq, std::abs(first.z - last.z) / (a.radius * a.radius));
        auto leg = Drive::advance(v, {}, dt, .95 * c, false);
        auto drift = a.propagate(leg.v, leg.km, leg.seconds);
        need(length(q.p - drift.p) / length(p) < 1.e-12 && length(q.v - drift.v) < 1.e-6, "engine-off drift");
        V d = unit(V(random(), random(), random()));
        V tracking = a.coordinate({}) + V(random(), random(), random()) * (.01 * c);
        V aim = a.intercept(tracking, d, .6 * c);
        di = std::max(di, length(unit(a.coordinate(aim) - tracking) - d));
    }
    std::cout << "12k trajectories  boost " << dm << "  reverse " << dr << "  energy " << de << "  momentum "
              << dl << "  Carter " << dq << "  zero spin " << zero << "  guidance " << di << "\n";
    need(dm < 1.e-12 && di < 1.e-11, "frame transform");
    need(de < 1.e-8 && dl < 1.e-8 && dq < 1.e-7 && zero < 1.e-8 && dr < 1.e-9, "geodesic integrals");
}
Game depart(double start) {
    Game g;
    g.system = g.route = 1;
    g.earth = start;
    g.stage = 5;
    g.board();
    g.phase = Phase::Space;
    g.ship.pos = landing;
    g.setParking();
    g.startCruise();
    g.targetBody(9);
    return g;
}
bool mission(int i, double time, double warp, bool verbose) {
    Game g = depart(time);
    auto out = length(g.cruisePos);
    g.chooseRing(i - g.drive.ring);
    g.command(Command::Pilot);
    g.drive.warp = int(warp);
    int n = 0;
    auto run = [&] {
        while (g.deep() && g.autoNav && ++n < 45000) {
            g.step({});
            if (verbose && (n < 6 || n % 1000 == 0)) {
                std::cout << n << " r " << length(g.cruisePos) / massKm << " d " << g.lead().travel << " v "
                          << g.velocity << " cmd " << g.drive.command << " warp " << g.drive.active << "\n";
            }
        }
    };
    run();
    bool ok =
        !g.autoNav && g.deep() && std::abs(length(g.cruisePos) - g.orbitTarget()) < 3. && g.velocity < .125;
    if (!ok || verbose)
        std::cout << (ok ? "arrived" : "miss") << " r " << rings[i] << " in " << n << " ticks gamma "
                  << g.ratio() << " d " << length(g.cruisePos) - g.orbitTarget() << " v " << g.velocity
                  << " message " << g.message << "\n";
    if (!ok)
        return false;
    double t = g.earth, tau = g.proper;
    g.drive.warp = 4;
    for (int k = 0; k < 12; ++k)
        g.step({});
    double loss = std::abs((g.earth - t) / (g.proper - tau) - kerrClock(rings[i]));
    if (verbose)
        std::cout << "coast clock error " << loss << " drift " << length(g.cruisePos) - g.orbitTarget() << "\n";
    if (loss > .0001 || !std::isfinite(out))
        return false;
    g.command(Command::Recall);
    g.drive.warp = int(warp);
    n = 0;
    run();
    ok = !g.deep() && g.phase == Phase::Space;
    if (!ok || verbose)
        std::cout << (ok ? "returned" : "failed") << " from " << rings[i] << " after " << n << " ticks r "
                  << length(g.cruisePos) / massKm << " d " << length(g.cruisePos - positionOf(10, g.earth))
                  << " v " << g.velocity << " msg " << g.message << "\n";
    return ok;
}
void fastCoast() {
    // Unpowered inward flight gains speed in the local circular frame,
    // even if the pilot began at the highest powered speed.
    Game g = depart(0.);
    g.cruisePos = {0., 0., 9. * massKm};
    g.cruiseVector = unit(V(-.25, 0., -1.)) * g.drive.top();
    g.velocity = length(g.cruiseVector);
    g.drive.warp = 4;
    auto energy = [&] {
        EchoObserver frame(g.cruisePos);
        return frame.energy(g.cruiseVector);
    };
    double initial = energy(), err = 0., high = 0.;
    for (int i = 0; i < 164 && length(g.cruisePos) > 5. * massKm; i++) {
        g.step({});
        high = std::max(high, g.velocity / lightSpeed);
        err = std::max(err, std::abs(energy() / initial - 1.));
    }
    std::cout << "Unpowered fall max speed " << high << " c  energy drift " << err << "\n";
    need(err < 2.e-8 && high > .951 && high < 1., "coasting through fourth gear");
    auto path = std::filesystem::path("test-echo-fast.sav");
    Game copy;
    need(g.save(path) && copy.load(path) && std::abs(g.velocity - copy.velocity) < .0001,
         "fast free-fall save");
    std::filesystem::remove(path);
    EchoObserver f(g.cruisePos);
    auto pro = f.spin * (.32 * lightSpeed / length(f.spin));
    need(f.ratio(pro) > f.ratio(-pro), "prograde vs retrograde time");
    double error = 0.;
    for (double s : {-.92, -.45, .0, .35, .9}) {
        V v = unit(f.spin) * (s * lightSpeed);
        double reference = gammaOf(length(f.stationary(v)) / lightSpeed) / f.lapse;
        error = std::max(error, std::abs(reference - f.ratio(v)));
    }
    need(error < 1.e-10, "composition of clock rates");
}
void freeOrbit() {
    auto g = depart(16793.);
    g.chooseRing(0);
    need(g.drive.ring == 4, "default observer");
    g.command(Command::Pilot);
    g.drive.warp = 4;
    int ticks = 0;
    while (g.deep() && g.autoNav && ++ticks < 1200)
        g.step({});
    need(g.deep() && !g.autoNav && g.drive.warp == 0, "insert and release");
    double radius = length(g.cruisePos);
    double t = g.earth, tau = g.proper;
    double phase = 0., drift = 0.;
    g.drive.warp = 4;
    while (phase < 2. * pi) {
        auto prev = g.cruisePos;
        g.step({});
        need(g.deep() && !g.autoNav && g.drive.command == 0. && g.drive.warp == 4, "no engine or pilot");
        phase += acos(std::clamp(unit(prev).Dot(unit(g.cruisePos)), -1., 1.));
        drift = std::max(drift, std::abs(radius - length(g.cruisePos)));
        need(g.proper < tau + 100000., "actual angular travel");
    }
    std::cout << "Engine off 3600x full orbit. Earth " << g.earth - t << " s, pilot " << g.proper - tau
              << " s, max radial drift " << drift << " km\n";
    need(drift < .001 * massKm && std::abs((g.earth - t) / (g.proper - tau) - kerrClock(rings[4])) < .001,
         "closed");
    auto start = g.cruiseVector;
    g.chooseRing(-3);
    need(length(g.cruiseVector - start) == 0. && !g.autoNav, "no impulse on target change");
    auto file = std::filesystem::path("test-echoship.sav");
    Game saved;
    need(g.save(file) && saved.load(file) && saved.deep() && saved.drive.ring == 1, "orbit save");
    std::filesystem::remove(file);
    need(length(saved.cruisePos - g.cruisePos) < 1.e-6, "position restore");
    Control fire;
    fire.move = 1.;
    for (int i = 0; i < 60; i++)
        g.step(fire);
    need(!g.autoNav && !g.drive.warp && g.velocity > 12000., "manual acceleration");
    g.command(Command::Pilot);
    Control intercept;
    intercept.tilt = .8;
    g.step(intercept);
    need(!g.autoNav && g.velocity > 12000., "manual override");
    // Displace two nearly circular trajectories by the same radial impulse.
    for (double r : {3.25, 4.5, 8.}) {
        Game ship = depart(0.);
        ship.cruisePos = V(0., 0., r * massKm);
        ship.cruiseVector = V(0., 0., -1.);
        ship.velocity = 1.;
        ship.drive.warp = 4;
        // Observe a common 16 h on-board interval. Compare the small
        // perturbation to the analytic radial epicyclic frequency.
        double then = ship.proper;
        double stretch = EchoObserver(ship.cruisePos).radialScale;
        for (int i = 0; i < 1920; i++)
            ship.step({});
        double shift = std::abs(length(ship.cruisePos) / massKm - r);
        std::cout << "r=" << r << " M  1 km/s perturbation, divergence " << shift << " M\n";
        double r3 = r * sqrt(r);
        double factor = 1. - 6. / r + 8. * echoSpin / r3 - 3. * echoSpin * echoSpin / (r * r);
        double kappa = sqrt(std::abs(factor)) * kerrClock(r) / (r3 + echoSpin);
        double phase = kappa * (ship.proper - then) / massTime;
        double linear = std::abs(factor < 0. ? sinh(phase) : sin(phase)) / (kappa * stretch * lightSpeed);
        std::cout << "first-order radial displacement " << linear << " M\n";
        need(std::abs(shift - linear) < std::max(1.e-7, linear * .054), "radial epicycle");
        need(r < stableOrbit ? shift > .003 : shift < .001, "stability boundary");
    }
}
int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    need(argc > 1, "data directory");
    loadLunarStates(argv[1]);
    if (argc > 2 && std::string(argv[2]) == "sample") {
        int count = argc > 3 ? atoi(argv[3]) : 16;
        int success = 0;
        for (int j = 0; j < count; ++j)
            for (int i = 0; i < ringCount; ++i) {
                double epoch = nightPeriod * (j + .302) / count;
                if (mission(i, epoch, 4, false))
                    ++success;
                else
                    std::cout << "case " << i << " at " << epoch << "\n";
            }
        std::cout << success << " / " << count * ringCount << " missions\n";
        return success == count * ringCount ? 0 : 1;
    }
    if (argc > 2)
        return mission(atoi(argv[2]), argc > 3 ? atof(argv[3]) : 0., 4, true) ? 0 : 1;
    metric();
    fastCoast();
    freeOrbit();
    for (int j = 0; j < ringCount; ++j)
        need(mission(j, 0., 4, false), "round trip");
}
