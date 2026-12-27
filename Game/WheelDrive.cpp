#include "World.h"
#include "Landscape.h"

namespace tide {
namespace {
// Damped suspension state. Frequency in rad/s, damping ratio dimensionless.
void strut(double& y, double& rate, double target, double frequency, double damping, double dt) {
    rate += dt * ((target - y) * frequency * frequency - 2. * damping * frequency * rate);
    rate = std::clamp(rate, -6., 6.);
    y += rate * dt;
}
struct Axle {
    double forward = 0., lateral = 0., slip = 0.;
};
Axle tire(double fx, double normal, double grip, double forwardSpeed, double sideSpeed, double steer,
          double stiffness) {
    double c = cos(steer), s = sin(steer);
    double along = c * forwardSpeed + s * sideSpeed;
    double cross = c * sideSpeed - s * forwardSpeed;
    double alpha = atan2(cross, std::max(2.8, std::abs(along)));
    double force = normal * grip;
    if (force < .0001)
        return {};
    // Saturating slip-angle response and combined-slip friction circle.
    // Throttle and braking therefore take away available cornering force.
    double fy = -force * std::tanh(stiffness * alpha / force);
    double scale = force / std::max(force, hypot(fx, fy));
    return {(fx * c - fy * s) * scale, (fx * s + fy * c) * scale, alpha};
}
} // namespace
void Game::driveGround(Pilot& seat, const Control& in, double wet, double power, double dt) {
    auto& d = motion;
    bool rover = work.pilot != 0 || luna.landed;
    double base = rover ? 2.46 : 2.79, radius = rover ? .358 : .344;
    double a = base * .478, b = base - a;
    double mass = luna.landed ? 582. : rover ? work.find(work.pilot)->mass() : 1550.;
    double inertia = mass * (rover ? 1.31 : 1.72);
    double cg = rover ? .78 : .524;
    double command = std::clamp(in.strafe + in.turn, -1., 1.);
    steering += (command - steering) * (1. - exp(-dt * (std::abs(command) > .01 ? 9.4 : 11.9)));
    double steer = steering * (rover ? .635 : .56) / (1. + velocity * velocity * .0041);
    wheelAngle += std::clamp(steer - wheelAngle, -1.43 * dt, 1.43 * dt);
    V dir = forward(seat.yaw), side = right(seat.yaw), p = seat.pos;
    double front = floorAt(p + dir * a), rear = floorAt(p - dir * b), left = floorAt(p - side * .79),
           rightY = floorAt(p + side * .79);
    double y = floorAt(p);
    double contact = saturate((y + .225 - p.y) / .21) * (1. - smooth((wet - .03) / .79));
    double grade = std::clamp(atan2(front - rear, base), -.71, .71);
    double bank = std::clamp(atan2(rightY - left, 1.58), -.74, .74);
    double follow = 1. - exp(-dt * 10.);
    roadPitch += (grade - roadPitch) * follow;
    roadBank += (bank - roadBank) * follow;
    bool tarmac =
        !site() && (fabs(p.x - highway(p.z)) < 5.1 || (p.x >= -6.9 && p.x < 129. && p.z > -114. && p.z < 88.));
    bool snow = alpine || (!site() && !tarmac && y > regionAt(p.x, p.z).snow);
    double mu = tarmac ? .966 : snow ? (rover ? .44 : .33) : rover ? .818 : .643;
    double gravity = luna.landed ? lunarMu * 1.e9 / std::pow(seleneM + luna.radar.ground, 2.) : 9.80665;
    double normal = mass * gravity * contact * cos(grade) * cos(bank);
    double u = velocity, v = d.lateral, r = turnRate;
    double speed = std::abs(u);
    bool changing = u * in.move < -.039;
    double brake = in.jump ? 1. : saturate(in.brake);
    bool braking = brake > 0. || changing;
    bool coast = std::abs(in.move) < .001 && !braking;
    // Fixed reduction drive: torque-limited below base speed, then
    // power-limited; pedal input is a torque request, never a velocity.
    double torque = rover ? 179. : 458.;
    double ratio = rover ? 10.5 : 9.1;
    double kw = rover ? 57. : 193.;
    double top = (rover ? 18. : 34.) * (in.move < 0. ? .32 : 1.);
    double cap = std::min(.951 * ratio * torque / radius, 1000. * kw / std::max(1., speed));
    double pedal = in.sprint ? 1. : .579;
    double requested = power * cap * pedal * in.move * (1. - smooth((speed - .86 * top) / (.14 * top))) / mass;
    if (braking)
        requested = -std::copysign(std::min(brake > 0. ? brake * 9.64 : 6.34, std::max(.32, speed * 6.8)), u);
    else if (coast)
        requested = -std::copysign((rover ? .66 : .39) * smooth(speed / .93), u);
    double slew = braking ? 26. : coast ? 12.25 : in.sprint ? 13.5 : 8.85;
    double step =
        std::clamp((requested - d.drive) * (1. - exp(-dt * (braking ? 24. : 10.3))), -dt * slew, dt * slew);
    d.drive += step;
    double frontShare = std::clamp(b / base - cg * longG / base, .22, .79);
    double driveShare = braking ? .616 : coast ? .49 : .435;
    double traction = mass * d.drive;
    auto f = tire(traction * driveShare, normal * frontShare, mu, u, v + a * r, wheelAngle, mass * 53.);
    auto h = tire(traction * (1. - driveShare), normal * (1. - frontShare), mu, u, v - b * r, 0., mass * 57.);
    d.tireSlip = std::max(std::abs(f.slip), std::abs(h.slip));
    double drag = luna.landed ? 0. : (rover ? .00093 : .000278) * u * speed;
    double rolling = contact * (luna.landed ? .049 : tarmac ? .123 : snow ? .297 : .249) * std::tanh(u * 4.);
    double Fx = (f.forward + h.forward) / mass;
    double Fy = (f.lateral + h.lateral) / mass;
    double accel = Fx - rolling - gravity * sin(grade) * contact - drag;
    double ay = Fy - gravity * sin(bank) * contact;
    double moment = a * f.lateral - b * h.lateral;
    double grip = mu * gravity * contact;
    double yawLimit = std::min(2.25, grip / std::max(.001, speed));
    double rate = std::clamp(r + dt * moment / inertia, -yawLimit, yawLimit);
    double slipSpeed = std::clamp(v + dt * (ay - u * r), -32., 32.);
    // Near parking pace the no-slip constraint is better conditioned
    // than dividing the contact-patch velocity by nearly zero.
    double k = std::clamp(tan(wheelAngle) / base, -grip / std::max(.02, u * u), grip / std::max(.02, u * u));
    double low = smooth((speed - 1.85) / 2.6);
    turnRate = (1. - low) * u * k + low * rate;
    d.lateral = ((1. - low) * u * b * k + low * slipSpeed) * exp(-dt * wet * 2.);
    double measured = std::clamp(accel + r * v, -21., 21.);
    velocity = std::clamp((u + measured * dt) * exp(-dt * wet * 1.21), -19., 42.);
    if ((braking || coast) && (velocity * u < 0. || speed < (braking ? .05 : .055)) &&
        std::abs(sin(grade)) < mu) {
        velocity = 0.;
        d.lateral = 0.;
        turnRate = 0.;
        if (brake > 0. || coast)
            d.drive = 0.;
    }
    if (contact < .001) {
        d.drive = 0.;
        turnRate = r * exp(-dt * .85);
    }
    double w = (u + velocity) * .5;
    double heading = seat.yaw + turnRate * dt * .5;
    V travel = forward(heading) * (w * dt * cos(grade)) + right(heading) * ((v + d.lateral) * .5 * dt);
    moveGround(travel);
    double moved = flat(p, seat.pos);
    double progress = length(travel) > 1.e-6 ? saturate(moved / length(travel)) : 0.;
    seat.yaw = wrap(seat.yaw + turnRate * dt * progress);
    wheelSpin = wrap(wheelSpin + std::copysign(moved / radius, w));
    if (moved < .25 * length(travel)) {
        velocity *= exp(-dt * 21.);
        d.lateral *= exp(-dt * 20.);
    }
    d.jerk = std::clamp((measured - d.accel) / dt, -12000., 12000.);
    d.accel = measured;
    lateralG += (std::clamp(Fy / gravity, -1., 1.) - lateralG) * follow;
    longG += (std::clamp(accel / gravity, -1.32, 1.32) - longG) * follow;
    double bump = std::clamp((front + rear + rightY + left) * .25 - y, -.148, .148);
    strut(d.heave, d.heaveRate, bump, 15.2, .49, dt);
    strut(d.pitch, d.pitchRate, longG * .054, 10.4, .65, dt);
    strut(d.roll, d.rollRate, -lateralG * .083, 11.3, .58, dt);
}
} // namespace tide
