#include "World.h"
#include "Landscape.h"
#include "Forecourt.h"

namespace tide {
namespace {
// Damped suspension state. Frequency in rad/s, damping ratio dimensionless.
void strut(double& y, double& rate, double target, double frequency, double damping, double dt) {
    rate += dt * ((target - y) * frequency * frequency - 2. * damping * frequency * rate);
    rate = std::clamp(rate, -6., 6.);
    y += rate * dt;
}
struct Patch {
    double longitudinal = 0., lateral = 0., moment = 0.;
};
// The rotational degree of freedom is integrated in m/s at the tread.
// I / R^2 has units of kg. Solving the linear slip relation implicitly
// avoids the low-speed chatter of an explicit stiff torque feedback loop.
Patch tyre(Game::RoadMotion& d, Game::Tyre& w, double command, double mu, double alongX, double sideX, double u,
           double v, double r, double stiffness, double massEq, double radius, bool brake, double dt) {
    const double c = cos(w.steer), s = sin(w.steer);
    const double uf = u - r * sideX, vf = v + r * alongX;
    const double along = uf * c + vf * s, cross = vf * c - uf * s;
    const double scale = std::max(2.6, std::abs(along));
    if (!d.initialized)
        w.surface = along;
    w.rub = 0.;
    double prev = w.surface;
    double slip = (prev - along) / scale;
    double angle = atan2(cross, scale);
    double available = mu * w.normal * (1. - .218 * smooth((std::abs(slip) - .11) * 3.7));
    double fy = 0., fx = 0.;
    const double impulse = dt / massEq;
    if (d.handbrake && alongX < 0.) {
        // Both rear contact patches slide. Resolve kinetic friction
        // opposite the velocity at the patch, including chassis spin.
        // The front axle remains steerable and can still apply power.
        double speed = std::sqrt(uf * uf + vf * vf);
        double factor = -.72 * mu * w.normal / std::max(speed, .32);
        double x = uf * factor, y = vf * factor;
        w.surface = 0.;
        w.slip = -along / scale;
        if (w.normal > 1.) {
            w.rub = smooth((speed - 1.) * .29);
            d.skid = std::max(d.skid, w.rub);
            d.tireSlip = std::max(d.tireSlip, std::abs(angle));
            d.sliding = std::max(d.sliding, std::abs(w.slip));
        }
        return {x, y, y * alongX - x * sideX};
    }
    if (brake) {
        // Clamp brake torque at zero angular speed. A locked wheel can
        // still skid along the road, but the brake cannot propel it.
        double sign = std::abs(prev) > .02 ? prev : along;
        command = -std::copysign(std::abs(command), sign);
    }
    if (available > .05) {
        const double ky = stiffness * angle / available;
        double crossDemand = -available * std::tanh(ky);
        double reserve = std::sqrt(
            std::max(.0144 * available * available, available * available - crossDemand * crossDemand));
        if (d.assist && (!brake || std::abs(along) > .88)) {
            // Local torque limiter. No force is added to the car.
            // Give up drive/brake torque before losing lateral authority.
            double dir = command >= 0. ? 1. : -1.;
            double target = brake ? .115 : .097;
            double permitted = std::max(0., reserve + (target * scale - dir * (prev - along)) / impulse);
            if (permitted + .05 < std::abs(command)) {
                command = permitted * dir;
                d.intervention = .172;
            }
        }
        double free = prev + command * impulse;
        double invK = scale / (available * 14.);
        fx = (free - along) / (impulse + invK);
        // Slip at the end of the step sets the elastic lateral reserve.
        // Let a spinning or locked wheel lose some directional authority.
        double loss = 1. / std::sqrt(1. + 15. * slip * slip);
        fy = crossDemand * loss;
        fx = std::clamp(fx, -available, available);
        double m = available / std::max(available, std::sqrt(fx * fx + fy * fy));
        fy *= m;
        fx *= m;
        d.tireSlip = std::max(d.tireSlip, std::abs(angle));
    }
    double after = prev + (command - fx) * impulse;
    if (brake && after * (std::abs(prev) > .02 ? prev : along) < 0.)
        after = 0.;
    // Guard a free-spinning unloaded wheel without clipping road speed.
    w.surface = std::clamp(after, -216., 216.);
    w.spin = wrap(w.spin + .5 * (w.surface + prev) * dt / radius);
    w.slip = (w.surface - along) / std::max(scale, std::abs(w.surface));
    if (available > .05) {
        d.sliding = std::max(d.sliding, std::abs(w.slip));
        double scrub = std::max(std::abs(cross), std::abs(w.surface - along) - .08 * std::abs(along));
        w.rub = smooth((scrub - 1.75) * .206) * smooth((std::abs(angle) + std::abs(w.slip) - .159) * 5.37);
        d.skid = std::max(d.skid, smooth((scrub - .39) * .38));
    }
    double x = fx * c - fy * s, y = fy * c + fx * s;
    return {x, y, y * alongX - x * sideX};
}

// Two continuous belts. The four suspension samples also approximate
// ground pressure over the front and rear halves of each contact run.
// Forces at those patches, including lateral scrub, are the only source
// of chassis acceleration and yaw. No steering angle is applied to a shoe.
Patch tracks(Game::RoadMotion& d, double total, double track, double halfLength, double mu, double u, double v,
             double r, double yawGoal, double inertia, double demand, double cap, double motorPower, bool brake,
             double dt) {
    Patch net;
    double capacity[2]{}, normal[2]{};
    for (int i = 0; i < 4; ++i) {
        auto& w = d.tyres[i];
        w.steer = 0.;
        w.normal *= total;
        int side = i & 1;
        double z = (i < 2 ? .5 : -.5) * halfLength;
        double cross = v + z * r;
        double grip = mu * w.normal;
        // Soil is sheared sideways by the sliding length of each belt.
        // A friction circle reserves only the remaining grip for drive.
        // Grouser faces also oppose sideways motion of the whole track.
        // This part produces no extra yaw resistance in a neutral turn.
        double fy =
            -grip * (.63 * std::tanh(2.37 * cross / (1. + .094 * std::abs(u))) + .29 * std::tanh(5.7 * v));
        capacity[side] += sqrt(std::max(0., grip * grip - fy * fy));
        normal[side] += w.normal;
        net.lateral += fy;
        net.moment += fy * z;
        w.rub = smooth((std::abs(cross) - .14) / 1.1);
    }
    // Request opposite forces at the two final drives, countering the
    // measured scrub torque. Prioritise steering over full acceleration.
    double delta = ((yawGoal - r) * inertia * 7.64 - net.moment) * (.5 / track);
    // At parking pace reserve thrust against rollback before differential
    // steering consumes both motors, especially while crossing a slope.
    double spare =
        cap - (brake ? 0. : std::min(cap * .72, std::abs(demand)) * (1. - smooth(std::abs(u) / 1.8)));
    double differential = std::clamp(delta, -.5 * spare, .5 * spare);
    double common =
        brake ? demand * .5
              : std::clamp(demand * .5, -.5 * cap + std::abs(differential), .5 * cap - std::abs(differential));
    if (brake && std::abs(u) > std::abs(r) * track + .14) {
        // On a traverse the uphill belt may carry far less load. Keep the
        // braking sum within the two friction circles before allocating
        // yaw. Steering transfers force without weakening the total brake.
        double total = std::min(std::abs(demand), capacity[0] + capacity[1]);
        double lo = std::max(-capacity[0], total - capacity[1]),
               hi = std::min(total + capacity[1], capacity[0]);
        double left = std::clamp(.5 * total - (u > 0. ? differential : -differential), lo, std::max(lo, hi));
        common = .5 * total;
        differential = (u > 0. ? 1. : -1.) * (common - left);
    }
    for (int i = 0; i < 2; ++i) {
        auto& w = d.tyres[i];
        auto& rear = d.tyres[i + 2];
        double sign = i ? 1. : -1.;
        double ground = u - r * track * sign;
        double before = d.initialized ? w.surface : ground;
        // Keep each motor within its half of the electrical power budget,
        // even if an unloaded belt spins up while the vehicle stands still.
        double limit = motorPower * .5 / std::max(1., std::abs(before));
        double torque = std::clamp(common - sign * differential, -limit, limit);
        if (brake) {
            // Regenerative braking and an independent differential can
            // turn at once. A service brake alone cannot reverse a belt.
            double stopping = -std::copysign(std::abs(common), std::abs(before) > .012 ? before : ground);
            torque = stopping + std::clamp(-sign * differential, -limit, limit);
        }
        constexpr double beltMass = 184.;
        const double impulse = dt / beltMass;
        double reserve = capacity[i];
        double scale = std::max(1.5, std::abs(ground));
        if (d.assist && !brake && std::abs(torque) > reserve) {
            torque = std::clamp(torque, -reserve, reserve);
            d.intervention = .17;
        }
        double free = before + impulse * torque;
        double fx = reserve > .05
                        ? std::clamp((free - ground) / (impulse + scale / (20. * reserve)), -reserve, reserve)
                        : 0.;
        double after = std::clamp(free - impulse * fx, -180., 180.);
        if (brake && after * (std::abs(before) > .012 ? before : ground) < 0.)
            after = 0.;
        // Save phase as a full belt turn. The renderer only needs the
        // fractional part of one pitch for all 42 identical links.
        w.spin = rear.spin = wrap(w.spin + pi * dt * (after + before) / Crawler::length);
        w.surface = rear.surface = after;
        w.slip = rear.slip = (after - ground) / std::max(scale, std::abs(after));
        if (normal[i] > 1.) {
            d.sliding = std::max(d.sliding, std::abs(w.slip));
            double skid = smooth((std::abs(after - ground) - .17) / 2.);
            w.rub = rear.rub = std::max({w.rub, rear.rub, skid});
            d.skid = std::max(d.skid, w.rub);
        }
        net.longitudinal += fx;
        net.moment -= sign * track * fx;
    }
    return net;
}
} // namespace
void Game::driveGround(Pilot& seat, const Control& in, double wet, double power, double dt) {
    auto& d = motion;
    bool rover = work.pilot != 0 || luna.landed;
    const auto gear = runningGear();
    const auto skin = roadSkin();
    const bool direct = in.direct;
    const bool tracked = !rover && skin.plant();
    // An automatic driver requests calibrated forces. The manual direct
    // profile is restored as soon as a human takes the wheel.
    const auto tuning = direct && freeDrive && !rover ? setups[skin.body()] : RideSetup{};
    auto spec = skin.drive().tuned(tuning);
    const bool bike = cycling();
    const bool unrestricted = direct && !d.assist && !rover && !bike;
    d.handbrake = in.handbrake && !rover && !bike;
    const bool heavy = !rover && spec.kg > 3600.;
    double base = 2. * gear.halfBase, radius = gear.radius;
    // Centre the crawler mass between its two contact runs.
    double a = base * (tracked ? .5 : .478), b = base - a;
    double mass = luna.landed ? 582. : rover ? work.find(work.pilot)->mass() : spec.kg;
    double inertia = mass * (luna.landed ? 2.31
                             : rover     ? .935
                             : bike      ? .304
                             : heavy     ? (base * base * .33)
                                         : 1.72);
    double cg = luna.landed ? 1.07 : rover ? .60 : bike ? .835 : heavy ? 1.09 : .524;
    double command = std::clamp(in.strafe + in.turn, -1., 1.);
    double servo = direct ? (std::abs(command) > .01 ? 19.6 : 24.5) : (std::abs(command) > .01 ? 9.4 : 11.9);
    servo *= tuning.rack();
    steering += (command - steering) * (1. - exp(-dt * servo));
    double steer = steering *
                   (rover    ? .635
                    : direct ? .623
                             : .56) /
                   (1. + velocity * velocity * (direct ? .00347 : .0041));
    if (unrestricted)
        steer = steering * .623;
    else if (direct && d.drifting && steering * d.lateral > 0.) {
        // The high-speed rack assist is useful on straight roads but
        // cannot prevent a driver from catching a slide with opposite lock.
        double slide = smooth((std::abs(d.lateral) - 1.8) / 4.4);
        steer += (.588 * steering - steer) * slide;
    }
    double rack = (direct ? (heavy ? 2.34 : 3.34) : 1.43) * dt * tuning.rack();
    wheelAngle += std::clamp(steer - wheelAngle, -rack, rack);
    if (!rover && !bike)
        d.signals.advance(wheelAngle, velocity, in.indicator, dt);
    V dir = forward(seat.yaw), side = right(seat.yaw), p = seat.pos;
    const int n = rover ? 6 : 4;
    // Keep the same front/rear indices as larger vehicles. A bicycle
    // has one contact per axle and no transverse weight transfer.
    const int stride = bike ? 2 : 1;
    const double track = gear.halfTrack;
    // Sample under the actual wheel centres. The mean contact plane
    // determines the grade. Residuals change compression and wheel load.
    double y = floorAt(p), heights[6] = {};
    double left = 0., rightY = 0., mean = 0.;
    for (int i = 0; i < n; i += stride) {
        auto pos = gear.hub(i);
        double z = -pos.z, x = pos.x;
        heights[i] = floorAt(p + dir * z + side * x);
        if (bike)
            heights[i + 1] = heights[i];
        else
            ((i & 1) ? rightY : left) += heights[i] * 2. / n;
        mean += heights[i] * stride / n;
    }
    double front = .5 * (heights[0] + heights[1]), rear = .5 * (heights[2] + heights[3]);
    double contact = saturate((y + .225 - p.y) / .21) * (1. - smooth((wet - .03) / .79));
    double grade = std::clamp(atan2(front - rear, base), -.71, .71);
    double bank = bike ? 0. : std::clamp(atan2(rightY - left, 2. * track), -.74, .74);
    double follow = 1. - exp(-dt * 10.);
    roadPitch += (grade - roadPitch) * follow;
    roadBank += (bank - roadBank) * follow;
    bool tarmac = !site() && (roadSample(p).paved() ||
                              (p.x >= -6.9 && p.x < 129. && p.z > -114. && p.z < 88.) || hardstanding(p));
    d.paved = tarmac && wet < .15;
    bool snow = alpine || (!site() && !tarmac && y > regionAt(p.x, p.z).snow);
    double mu = tarmac ? .966 : snow ? (rover ? .44 : .33) : rover ? .818 : .643;
    if (rain.film > 0. && rainZone() && !snow)
        mu *= rain.grip(std::abs(velocity), tarmac);
    // Creeper reduction and snow chains. Engagement fades with wheel
    // speed. Human and automatic drivers command the same running gear.
    double lowGear = in.lowRange ? 1. - smooth((std::abs(velocity) - 5.) / 5.) : 0.;
    if (snow)
        mu += lowGear * .245;
    double gravity = luna.landed ? luna.groundGravity() : 9.80665;
    double normal = mass * gravity * contact * cos(grade) * cos(bank);
    double u = velocity, v = d.lateral, r = turnRate;
    double speed = std::abs(u);
    // A driveline can pull forward during slow rollback on a grade.
    // Holding the brake until exactly zero traps the motor on a ramp.
    bool changing = u * in.move < -.039 && (lowGear == 0. || speed > .69);
    double brake = (in.jump || (tracked && d.handbrake)) ? 1. : saturate(in.brake);
    bool braking = brake > 0. || changing;
    d.pedalBrake = braking || d.handbrake;
    bool coast = std::abs(in.move) < .001 && !braking;
    // Fixed reduction drive: torque-limited below base speed, then
    // power-limited; pedal input is a torque request, never a velocity.
    // Rolling resistance and aerodynamic load now find the terminal
    // speed. No forced cut at 34 m/s, including on a downhill grade.
    if (rover) {
        spec.wheelTorque = (luna.landed ? 142. : 101.) * 10.5 * .951;
        spec.kW = 57.;
    }
    const double overdrive = direct && in.sprint ? (rover ? 1.21 : 1.43) : 1.;
    double cap = spec.wheelForce(radius, speed, lowGear) * overdrive;
    double pedal = in.sprint ? 1. : direct ? .917 : .579;
    if (in.move < 0.)
        pedal *= direct ? .715 : .71;
    double requested = power * cap * pedal * in.move / mass;
    if (rover && !direct)
        requested *= 1. - smooth((speed - (in.move < 0. ? 4.95 : 15.48)) / (in.move < 0. ? .81 : 2.52));
    if (braking) {
        // A static brake must still oppose the component of gravity along
        // a hill as speed tends to zero. Never make more grip than N * mu.
        double slopeLoad = std::max(0., -gravity * sin(grade) * std::copysign(1., u));
        requested = -std::copysign(std::min(brake > 0. ? brake * 9.64
                                            : direct   ? 8.75
                                                       : 6.34,
                                            slopeLoad + std::max(.32, speed * 6.8)),
                                   u);
    } else if (coast)
        requested = -std::copysign((rover ? .66 : .39) * smooth(speed / .93), u);
    // Do not wind the motor controller up to full dry-road torque when
    // the traction limiter already knows only a fraction reaches the road.
    double achievable = 1.13 * normal * mu / mass;
    if (d.assist && d.intervention > 0.)
        requested = std::clamp(requested, -achievable, achievable);
    double slew = direct      ? (braking     ? 54.
                                 : coast     ? 36.
                                 : in.sprint ? 36.
                                             : 28.)
                  : braking   ? 26.
                  : coast     ? 12.25
                  : in.sprint ? 13.5
                              : 8.85;
    double step = std::clamp((requested - d.drive) * (1. - exp(-dt * (direct    ? 30.
                                                                      : braking ? 24.
                                                                                : 10.3))),
                             -dt * slew, dt * slew);
    d.drive += step;
    double frontShare = std::clamp(b / base - cg * longG / base, .22, .79);
    // A pedal change does not instantaneously reverse the axle torques.
    const bool retarding = d.drive * u < 0. || ((braking || coast) && speed < .001);
    double driveShare = retarding ? (coast ? .49 : .616) : bike ? 0. : tuning.forward();
    double traction = mass * d.drive;
    const double transfer = bike ? 0. : std::clamp(cg * lateralG / track, -.8, .8);
    double axleScale = rover ? 2. / 3. : 1.;
    const double bend = tan(wheelAngle) * (rover ? 2. : 1.) / base;
    double total = 0.;
    for (int i = 0; i < n; i += stride) {
        auto& w = d.tyres[i];
        double sign = (i & 1) ? 1. : -1.;
        const double z = -gear.hub(i).z / base;
        double tilt = heights[i] - mean - (front - rear) * z - (rightY - left) * sign * .5;
        w.compression += std::clamp(std::clamp(tilt, -.16, .13) - w.compression, -1.6 * dt, 1.6 * dt);
        double axle = i < 2 ? frontShare * axleScale : i < 4 ? (1. - frontShare) * axleScale : 1. / 3.;
        w.normal =
            .5 * axle * (1. - sign * transfer) * std::clamp(1. + w.compression * (rover ? 4.9 : 7.62), 0., 2.);
        total += w.normal;
        w.steer = (i < 2 ? 1. : i < 4 && rover ? -1. : 0.) * atan2(tan(wheelAngle), 1. - sign * track * bend);
    }
    Patch sum;
    d.tireSlip = d.sliding = 0.;
    d.intervention = std::max(0., d.intervention - dt);
    d.skid = std::max(0., d.skid - dt * 4.);
    d.shock = std::max(0., d.shock - dt * 5.8);
    const bool pivot = tracked && !braking && power > 0. && std::abs(steering) > .006 && speed < 1.91;
    if (tracked) {
        double aim = std::clamp(u * bend, -1.21, 1.21);
        if (pivot && coast) {
            double hold = smooth((1.91 - speed) / 1.46);
            aim += (steering * (direct ? 1.19 : .894) - aim) * hold;
            // Hold the average belt speed near zero during a neutral turn.
            traction += hold * std::clamp(mass * (gravity * sin(grade) * contact - 5.4 * u), -.43 * normal,
                                          .43 * normal);
            // The travel drive can use its low reduction in a neutral
            // turn. Per-motor power and the contact limits still apply.
            cap *= 1. + .45 * hold * (1. - lowGear);
        }
        sum = tracks(d, normal / std::max(1.e-6, total), track, .5 * base, mu, u, v, r, aim, inertia, traction,
                     cap * power, spec.kW * 1000. * overdrive * power,
                     braking || (coast && !pivot && speed > .14), dt);
    } else
        for (int i = 0; i < n; i += stride) {
            auto& w = d.tyres[i];
            w.normal *= normal / std::max(1.e-6, total);
            const V mount = gear.hub(i);
            const double arm = (a - b) * .5 - mount.z;
            const double sideArm = mount.x;
            double split = rover ? 1. / 6. : (.5 * stride) * (i < 2 ? driveShare : 1. - driveShare);
            double stiffness = mass * (i < 2 ? 53. : 57.) / double(n / (2 * stride));
            auto f = tyre(d, w, traction * split, mu, arm, sideArm, u, v, r, stiffness,
                          bike    ? 1.36
                          : rover ? 6.4
                                  : 11.3,
                          radius, retarding, dt);
            sum.longitudinal += f.longitudinal;
            sum.lateral += f.lateral;
            sum.moment += f.moment;
        }
    d.initialized = true;
    double drag = (luna.landed ? (luna.mars ? 1.25 * luna.radar.density / mass : 0.)
                   : rover     ? .00132
                               : spec.aero / mass) *
                  u * speed;
    double rolling = contact * (luna.landed ? .049 : tarmac ? .123 : snow ? .297 : .249) * std::tanh(u * 4.);
    double Fx = sum.longitudinal / mass;
    double Fy = sum.lateral / mass;
    double accel = Fx - rolling - gravity * sin(grade) * contact - drag;
    double ay = Fy - gravity * sin(bank) * contact;
    double moment = sum.moment;
    double grip = mu * gravity * contact;
    double yawLimit = std::min(2.25, grip / std::max(.001, speed));
    bool sliding =
        !rover && !bike && (std::abs(v) > std::max(1.4, .17 * speed) || std::abs(r) > yawLimit + .062);
    d.drifting = (d.handbrake || unrestricted || sliding) && u * u + v * v > 4.;
    if (d.drifting)
        yawLimit = 3.68;
    double rate = std::clamp(r + dt * moment / inertia, -yawLimit, yawLimit);
    double slipSpeed = std::clamp(v + dt * (ay - u * r), -32., 32.);
    // Near parking pace the no-slip constraint is better conditioned
    // than dividing the contact-patch velocity by nearly zero.
    double k = std::clamp(bend, -grip / std::max(.02, u * u), grip / std::max(.02, u * u));
    double low = tracked ? 1. : smooth((speed - 1.85) / 2.6);
    turnRate = (1. - low) * u * k + low * rate;
    d.lateral = ((1. - low) * u * (rover ? (b - base * .5) : b) * k + low * slipSpeed) * exp(-dt * wet * 2.);
    double measured = std::clamp(accel + r * v, -21., 21.);
    velocity = (u + measured * dt) * exp(-dt * wet * 1.21);
    if (d.drifting) {
        // A physical grip limit constrains tyre force, not the car's
        // angular momentum. Rotate the inertial velocity into the new
        // body axes exactly to avoid injecting energy in a long slide.
        double angle = dt * turnRate, c = cos(angle), s = sin(angle);
        double nextU = u + dt * accel;
        double nextV = v + dt * (ay - .00113 * v * std::abs(v));
        velocity = (nextU * c + nextV * s) * exp(-dt * wet * 1.21);
        d.lateral = (nextV * c - nextU * s) * exp(-dt * wet * 2.);
    }
    // At walking pace tyre slip alone no longer describes the stiction
    // of the brake. Settle the last few centimetres with a finite impulse,
    // not a one-tick snap from 5 cm/s (an artificial 6 m/s² at 120 Hz).
    bool holding = !pivot && !d.drifting && (braking || coast || d.handbrake) &&
                   std::abs(tan(grade)) < mu * contact &&
                   (brake <= 0. || std::abs(sin(grade)) * gravity < brake * 9.64);
    if (holding && speed < (braking ? .05 : .055) && velocity * u > 0.) {
        double stop = std::clamp(std::abs(d.accel), braking ? .52 : .29, 3.7);
        velocity = std::copysign(std::min(std::abs(velocity), std::max(0., speed - dt * stop)), u);
    }
    if (holding && (velocity * u <= 0. || speed < .0009)) {
        velocity = 0.;
        d.lateral = 0.;
        turnRate = 0.;
        if (brake > 0. || coast) {
            d.drive = 0.;
            if (contact > .05) {
                for (int i = 0; i < n; i += stride) {
                    auto& w = d.tyres[i];
                    if (std::abs(w.surface) < .16 || brake > .05)
                        w.surface = w.slip = 0.;
                }
            }
        }
    }
    if (contact < .001) {
        d.drive = 0.;
        turnRate = r * exp(-dt * .85);
    }
    double w = (u + velocity) * .5;
    double heading = seat.yaw + turnRate * dt * .5;
    V travel = forward(heading) * (w * dt * cos(grade)) + right(heading) * ((v + d.lateral) * .5 * dt);
    // The ground solver checks the centre in two axes. Probe the leading
    // bumper as well, with one extra test on clear road. Never pin a car
    // that was parked with its nose already over a kerb or inside a post.
    V allowed = travel;
    if (!rover && !site() && travel.Dot(travel) > 1.e-12) {
        double offset = bike ? .58 : heavy ? roadSkin().size().z * .5 - 1.16 : 1.12;
        // The centre and bumper sit on the same chassis plane, not the
        // same horizontal plane. At a coach's 5 m overhang a normal
        // 11% slope otherwise looks like a kerb taller than 57 cm.
        double arm = w >= 0. ? offset : -offset;
        V lead = p + dir * arm;
        lead.y += arm * std::tan(grade);
        if (!clearSurface(lead + travel, lead, Mode::Car) && clearSurface(lead, lead, Mode::Car)) {
            V clipped = lead;
            moveSurface(clipped, travel, Mode::Car);
            allowed = clipped - lead;
        }
    }
    moveGround(allowed);
    if (!site()) {
        V velocityNow = dir * velocity + side * d.lateral;
        double barrier = 0.;
        if (!rover) {
            // The component rejected by the sweep points into the barrier.
            // Preserve the tangential speed so a scrape does not stop the car.
            V rejected = travel - (seat.pos - p);
            V into{std::abs(rejected.x) > 1.e-6 ? velocityNow.x : 0., 0.,
                   std::abs(rejected.z) > 1.e-6 ? velocityNow.z : 0.};
            if (into.Dot(into) > 1.e-6) {
                barrier = length(into);
                V n = into / barrier;
                double x = n.Dot(side), z = n.Dot(dir);
                panels[coach].strike(barrier, x, z, x * 1.9, z * 1.42);
                velocityNow -= into * 1.041;
            }
        }
        auto box = roadSkin().size();
        double impact = traffic.contact(seat.pos, seat.yaw,
                                        rover             ? 1.147
                                        : (bike || heavy) ? .5 * box.x
                                                          : 1.038,
                                        rover             ? 1.998
                                        : (bike || heavy) ? .5 * box.z
                                                          : 2.314,
                                        bike    ? 1.92
                                        : rover ? 1.54
                                        : heavy ? box.y
                                                : 1.77,
                                        mass, velocityNow, &turnRate, rover ? nullptr : &panels[coach]);
        impact = std::max(impact, barrier);
        if (impact > .0) {
            // Couple the actual velocity change into the existing damped
            // struts, including the driver's eye, without a screen effect.
            if (!rover && impact > 1.25) {
                double dv = velocityNow.Dot(dir) - velocity, sideStep = velocityNow.Dot(side) - d.lateral;
                d.pitchRate = std::clamp(d.pitchRate + .043 * dv, -.91, .91);
                d.rollRate = std::clamp(d.rollRate - .056 * sideStep, -1.08, 1.08);
                d.shock = std::max(d.shock, saturate((std::hypot(dv, sideStep) - 1.25) / 12.));
            }
            velocity = velocityNow.Dot(dir);
            d.lateral = velocityNow.Dot(side);
            d.heaveRate = std::clamp(d.heaveRate + .027 * impact, -1.4, 1.4);
            d.skid = std::max(d.skid, saturate(impact * .137));
            ++water.contacts;
        }
    }
    double moved = flat(p, seat.pos);
    double progress = length(travel) > 1.e-6 ? saturate(moved / length(travel)) : 0.;
    if (tracked && std::abs(turnRate) > .0001) {
        // A neutral turn has no translational distance. Sweep the two
        // overhangs before admitting rotation at a standstill or on ice.
        progress = 1.;
        V sweep = forward(seat.yaw + turnRate * dt);
        for (double end : {-1.26, 1.26}) {
            V a = seat.pos + dir * end, b = seat.pos + sweep * end;
            a.y += end * std::tan(grade);
            b.y = a.y;
            if (!clearSurface(b, a, Mode::Car) && clearSurface(a, a, Mode::Car)) {
                turnRate = 0.;
                break;
            }
        }
    }
    seat.yaw = wrap(seat.yaw + turnRate * dt * progress);
    if (bike && !coast && !braking)
        d.crank = wrap(d.crank + dt * std::clamp((u + velocity) * (.5 / .89), -5., 10.7));
    wheelSpin = d.tyres[0].spin;
    if (moved < .25 * length(travel)) {
        velocity *= exp(-dt * 21.);
        d.lateral *= exp(-dt * 20.);
    }
    measured = std::clamp((velocity - u) / dt, -1100., 1100.);
    d.jerk = std::clamp((measured - d.accel) / dt, -12000., 12000.);
    d.accel = measured;
    lateralG += (std::clamp(Fy / gravity, -1., 1.) - lateralG) * follow;
    longG += (std::clamp(accel / gravity, -1.32, 1.32) - longG) * follow;
    double bump = std::clamp(mean - y, -.148, .148);
    strut(d.heave, d.heaveRate, bump, 15.2, .49, dt);
    strut(d.pitch, d.pitchRate, longG * .054, 10.4, .65, dt);
    // Counter lateral acceleration with the rider's lean, filtered at
    // body scale. Terrain grade drives frame pitch, not handlebar roll.
    if (bike)
        strut(d.roll, d.rollRate, -std::atan(lateralG) * smooth(speed / 1.62), 10.3, .83, dt);
    else
        strut(d.roll, d.rollRate, -lateralG * .083, 11.3, .58, dt);
}
} // namespace tide
