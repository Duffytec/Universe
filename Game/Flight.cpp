#include "World.h"
namespace tide {
KeplerState Game::orbitState(double time) const {
    if (entering())
        return descent.p;
    if (powered())
        return launch.p;
    KeplerState p{(ship.pos - core) * orbitScale(), flight.velocity};
    if (flight.lunar)
        p.r -= lunarState(time < 0. ? earth : time, flight.epoch).r;
    if (!flight.valid) {
        V n = unit(p.r), along = unit(V(-1., 0., 0.).Cross(n));
        if (length(along) < .5)
            along = V(0, 0, -1);
        p.v = along * sqrt(gravityKm(system) / std::max(1., length(p.r)));
    }
    return p;
}
void Game::setParking(bool backwards) {
    flight.reset();
    auto p = orbitState();
    flight.epoch = earth;
    flight.valid = true;
    flight.velocity = p.v * (backwards ? -1. : 1.);
    velocity = length(flight.velocity);
    flight.attitude = Quaternion::view(ship.yaw, ship.pitch);
}
void Game::syncAttitude() {
    V dir = flight.attitude.turn({0, 0, -1});
    ship.yaw = azimuth(dir);
    ship.pitch = asin(std::clamp(dir.y, -1., 1.));
}
// Assisted terminal trajectories use the station's external transfer drive.
// In the degenerate case (occluded, too close or radial) use local guidance
// with limb avoidance. The pilot's propellant belongs to the free-flight stage.
void Game::setGuidance(bool enabled) {
    approach.requested = false;
    if (!flight.valid)
        setParking();
    if (enabled && flight.martian) {
        if (descendRock())
            landerControl(Lander::Guide);
        return;
    }
    if (enabled && !system && toGate && !flight.lunar) {
        pursueGate(true);
        return;
    }
    if (enabled && flight.lunar) {
        // The existing rescue drive always targets the Earth terminal.
        flight.velocity += lunarState(earth, flight.epoch).v;
        flight.lunar = false;
        toGate = false;
        velocity = length(flight.velocity);
    }
    flight.transferWarp = 0.;
    autoNav = enabled;
    flight.warp = 0;
    flight.plan.reset();
    flight.throttle = 0;
    flight.coastRate = 1.;
    flight.approach = false;
    flight.omega = flight.mouse = V{};
    if (!enabled)
        return;
    KeplerState p = orbitState();
    V end = ((toGate ? gate : landing) - core) * orbitalScale(system);
    double a = length(p.r), b = length(end);
    double theta = acos(std::clamp(unit(p.r).Dot(unit(end)), -1., 1.));
    if (theta < .08 || theta > 3.13)
        return;
    double r = .5 * (a + b), mu = gravityKm(system);
    double seconds = theta * sqrt(r * r * r / mu);
    if (seconds > 8.e4 || !lambert(p.r, end, seconds, mu, p.v))
        return;
    // Do not approve a transfer that would clip the globe or enter the
    // wormhole on the way back to the planet.
    V prev = ship.pos;
    for (int i = 1; i <= 64; i++) {
        auto q = kepler(p, seconds * i / 64., mu);
        double at;
        if (length(q.r) < bodies[home(system)].radiusKm + safeHeight(system))
            return;
        V pos = core + q.r / orbitalScale(system);
        if (system && !toGate && hitSphere(prev, pos, gate, throat + .01, at))
            return;
        prev = pos;
    }
    flight.approach = true;
    flight.velocity = p.v;
    velocity = length(p.v);
    flight.coastRate = seconds / (boost ? 5.1 : 6.5);
    flight.hold = 6;
}
bool Game::armPlan(bool continuous) {
    if (phase != Phase::Space || !flight.plan.count)
        return false;
    auto& plan = flight.plan;
    std::array<KeplerState, Route::limit> at{}, out{};
    if (continuous) {
        auto arc = flight.project(orbitState(), attractor(), boost);
        if (arc.status != Projection::Clear) {
            say(arc.status == Projection::OutOfFuel  ? "推进剂不足"
                : arc.status == Projection::Overlap  ? "点火时间重叠"
                : arc.status == Projection::TooEarly ? "请将首个节点向后移动"
                                                     : "轨迹与大气层相交");
            return false;
        }
        plan.program = arc.program;
    } else if (!plan.evaluate(orbitState(), gravityKm(attractor()),
                              bodies[home(attractor())].radiusKm + safeHeight(attractor()), at, out)) {
        say("点火前会进入大气层或离开近轨");
        return false;
    }
    if (plan.cost() > flight.budget(boost) + 1.e-6) {
        say("推进剂不足");
        return false;
    }
    autoNav = false;
    approach.requested = false;
    flight.approach = false;
    flight.throttle = 0;
    flight.burn = 0;
    flight.returning = false;
    flight.transferWarp = 0.;
    if (!system && !flight.martian && lunarData()) {
        auto predicted = predictMoon(*this, flight, continuous);
        if (predicted.patch.found)
            flight.transferWarp = predicted.event() + 3.;
        flight.returning = predicted.patch.found && predicted.leaving && predicted.floor < 100.;
    }
    plan.continuous = continuous;
    plan.armed = true;
    flight.warp = 0;
    flight.hold = 1;
    flight.omega = flight.mouse = V{};
    say("自动执行变轨   /   空格中止");
    return true;
}
void Game::manualAttitude(const Control& in, double dt) {
    auto state = orbitState();
    auto guide = rtn(state);
    // In an eccentric orbit the velocity vector includes radial motion.
    // The manoeuvre editor intentionally keeps orthogonal tangential axes.
    if (length(state.v) > .00001)
        guide.along = unit(state.v);
    flight.steer(in, dt, guide, (flight.hold == 6 || flight.hold == 9) ? aimingPoint() - ship.pos : V{},
                 freeLook);
    syncAttitude();
}
double Game::orbitalDelta(const Control& in, double dt) {
    if (!flight.valid)
        setParking();
    flight.burn = std::max(0., flight.burn - dt * 1.5);
    bool controls =
        in.move || in.strafe || in.jump || in.lift || in.roll || (!freeLook && (in.turn || in.tilt));
    if (controls || in.rcs)
        flight.transferWarp = 0.;
    if (autoNav && controls) {
        if (!flight.approach)
            setParking();
        setGuidance(false);
    }
    if (autoNav)
        return dt * (flight.approach ? flight.coastRate : 1.);
    auto& plan = flight.plan;
    if (plan.armed && controls) {
        plan.reset();
        flight.warp = 0;
        say("变轨已中止   /   保留当前速度");
    }
    if (plan.armed) {
        if (plan.continuous)
            return slewBurn(in, dt);
        double after = plan.burns[0].time;
        if (after <= 4.) {
            V aim = rtn(orbitState()).vector(plan.burns[0].dv);
            flight.hold = 6;
            if (length(aim) > .01)
                flight.steer({}, dt, rtn(orbitState()), aim, false);
        } else {
            auto p = kepler(orbitState(), after, gravityKm(attractor()));
            V aim = rtn(p).vector(plan.burns[0].dv);
            flight.hold = 6;
            flight.steer({}, dt, rtn(p), aim, false);
        }
        syncAttitude();
        double rate = std::clamp((after - 1.) * 1.85, 1., flight.warpLimit());
        return std::min(after, dt * rate);
    }
    manualAttitude(in, dt);
    if (!in.rcs) {
        if (in.jump)
            flight.throttle = 0.;
        else if (in.move)
            flight.throttle = saturate(flight.throttle + in.move * dt * (in.sprint ? 4. : .52));
    }
    if (flight.propellant < .0001)
        flight.throttle = 0;
    if (in.jump || in.move || flight.throttle > 0 || in.rcs)
        flight.warp = 0;
    if (flight.transferWarp > 0.)
        return std::min(dt * flight.warpLimit(), flight.transferWarp);
    const double rate = in.wait && flight.throttle == 0 && !in.rcs ? 120. : Orbit::rates[flight.warp];
    return dt * rate;
}
bool Game::orbitContact(V old, V q, bool managed) {
    double u;
    if (system && hitSphere(old, q, gate, throat, u)) {
        cross(mix(old, q, u), unit(q - old));
        return true;
    }
    if (!toGate && managed && hitSphere(old, q, landing, landingRange, u)) {
        if (approach.requested && system) {
            startVertical(false);
            return true;
        }
        entryNormal = unit(mix(old, q, u) - landing);
        if (length(entryNormal) < .5)
            entryNormal = {0, 1, 0};
        entryYaw = ship.yaw;
        entryPitch = ship.pitch;
        entrySpeed = velocity;
        phase = Phase::Descending;
        duration = 0;
        autoNav = false;
        velocity = 0;
        ship.pos = pads[system] + V(0, 6000, 0);
        observe(false);
        flight.reset();
        return true;
    }
    return false;
}
void Game::coast(const Control& in, double dt) {
    const double mu = gravityKm(attractor()), scale = orbitScale();
    // The clocks have advanced; the stored position is still at the start.
    auto p = orbitState(earth - dt * ratio());
    const double stepRate = autoNav ? flight.coastRate : 1.;
    if (autoNav) {
        V aim = unit(aimingPoint() - ship.pos);
        double s = 1. - exp(-6. * dt / std::max(.01, stepRate));
        ship.yaw = wrap(ship.yaw + wrap(azimuth(aim) - ship.yaw) * s);
        ship.pitch += (asin(std::clamp(aim.y, -1., 1.)) - ship.pitch) * s;
        flight.attitude = Quaternion::view(ship.yaw, ship.pitch);
    }
    // Split symmetric kicks around a Kepler drift. Main engine burns fuel at
    // constant mass flow; the velocity increment is the exact mass-ratio log.
    V kick{};
    flight.jets = 0.;
    if (!autoNav && !flight.plan.armed && flight.propellant > 0.) {
        double ve = flight.exhaust(boost);
        double thrust = flight.throttle * flight.thrust(boost);
        V force(0., 0., -thrust);
        if (in.rcs) {
            V jets = V(in.strafe, in.lift, -in.move) * Orbit::jetThrust * (in.sprint ? 4. : 1.);
            force += jets;
            flight.jets = (fabs(jets.x) + fabs(jets.y) + fabs(jets.z)) / Orbit::jetSpeed;
        }
        // Thrust adds as vectors, mass flow adds as nonnegative scalars.
        // Integrate F/m(t) even if counter-thrust cancels all acceleration.
        double flow = thrust / ve + flight.jets;
        double consumed = std::min(flight.propellant, flow * dt);
        if (consumed > 0.) {
            double integral = -std::log1p(-consumed / flight.mass()) / flow;
            flight.propellant -= consumed;
            kick = flight.attitude.turn(force) * (integral * .0005);
            flight.burn = std::max(flight.burn, thrust / flight.thrust(true));
        }
    }
    auto& plan = flight.plan;
    bool scheduled = !autoNav && plan.armed && plan.continuous;
    if (scheduled)
        executeBurn(p, dt);
    else {
        p.v += kick;
        p = kepler(p, dt, mu);
        p.v += kick;
    }
    if (!scheduled && !autoNav && plan.count) {
        for (int i = 0; i < plan.count; i++)
            plan.burns[i].time -= dt;
        if (plan.burns[0].time <= 1.e-8) {
            if (plan.armed) {
                V dv = plan.burns[0].dv;
                double used = flight.spend(length(dv), boost);
                p.v += rtn(p).vector(unit(dv)) * (.001 * used);
                flight.burn = 1.;
                flight.burnCost = used;
                plan.erase(0);
                flight.hold = 2;
                flight.warp = 0;
                say(plan.count ? "点火完成   /   前往下一节点" : "变轨完成   /   O 检查新轨道");
            } else
                plan.erase(0);
        }
    }
    flight.transferWarp = std::max(0., flight.transferWarp - dt);
    if (!system && !flight.martian && !autoNav && (flight.lunar || length(p.r) > 220000.) && applyPatch(p))
        return;
    velocity = length(p.v);
    V q = core + p.r / scale;
    flight.velocity = p.v;
    if (orbitContact(ship.pos, q, autoNav))
        return;
    ship.pos = q;
    if (flight.martian) {
        if (length(p.r) <= bodies[4].radiusKm + marsFloor) {
            flight.plan.reset();
            descendRock();
        } else if (length(p.r) >= marsBoundary)
            startCruise();
        return;
    }
    double altitude = length(p.r) - bodies[home(system)].radiusKm;
    if (!system && !autoNav && altitude <= safeHeight(0)) {
        startEntry(p);
        return;
    }
    if (altitude <= safeHeight(system)) {
        ship.pos = core + unit(p.r) * (radius + safeHeight(system) / scale);
        toGate = false;
        setGuidance(true);
        say("进入再入走廊   /   终端飞控接管");
    } else if (length(p.r) > 2.e6) {
        // startCruise preserves the parent body's translation as well as
        // our relative motion. Do not overwrite that vector with local v.
        startCruise();
        say("离开近轨计算区   /   深空巡航");
    }
}
} // namespace tide
