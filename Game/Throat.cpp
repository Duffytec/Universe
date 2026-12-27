#include "World.h"
#include <istream>
#include <ostream>
namespace tide {
double Passage::neck() {
    return sqrt(mouthKm * mouthKm - half * half);
}
double Passage::scale() const {
    return hypot(neck(), l);
}
Quaternion Passage::basis(V n) const {
    return Quaternion::view(azimuth(-n), asin(std::clamp(-n.y, -1., 1.)));
}
Quaternion Passage::transport(V n, bool far) const {
    auto frame = basis(n);
    auto tilt = Quaternion::axis(frame.turn({offset.y, -offset.x, 0.}) / scale());
    if (!far)
        return tilt;
    // Match the through-going tangent with the outward radial basis
    // across the equatorial section; carry the pilot's roll through as well.
    return Quaternion::axis(frame.turn({0., pi, 0.})) * tilt;
}
void Passage::save(std::ostream& o) const {
    o << "THROAT " << l << " " << speed << " " << load << " " << twist << " " << trim << " " << offset.x << " "
      << offset.y << " " << lateral.x << " " << lateral.y << "\n";
}
bool Passage::read(std::istream& i) {
    std::string tag;
    return (i >> tag >> l >> speed >> load >> twist >> trim >> offset.x >> offset.y >> lateral.x >>
            lateral.y) &&
           tag == "THROAT" && fabs(l) <= half && fabs(speed) <= 250.001 && load >= 0. && load < 300. &&
           fabs(twist) < 2. * pi && length(offset) < mouthKm && length(lateral) < 128.;
}
void Game::cross(V at, V heading) {
    entryNormal = unit(at - gate);
    if (length(entryNormal) < .5)
        entryNormal = -unit(heading);
    if (length(entryNormal) < .5)
        entryNormal = {0., 0., 1.};
    if (length(heading) < .5)
        heading = -entryNormal;
    heading = unit(heading);
    ship.pos = gate + entryNormal * throat;
    passage = {};
    auto frame = passage.basis(entryNormal);
    auto incoming = frame.local(heading);
    double approach = saturate(-incoming.z);
    // Match coordinate speeds across the mouth. This finite capture
    // potential is game physics; the two exterior charts use different clocks.
    entrySpeed = std::clamp(std::abs(velocity), 0., .95 * lightSpeed);
    passage.speed = 38. + 46. * tanh(entrySpeed * approach * .012);
    passage.lateral = V(incoming.x, incoming.y, 0.) * std::min(24., entrySpeed * .46);
    auto old = flight.attitude;
    bool hold = flight.valid;
    flight.reset();
    flight.valid = true;
    flight.epoch = earth;
    flight.attitude = hold ? old : Quaternion::view(azimuth(heading), asin(std::clamp(heading.y, -1., 1.)));
    syncAttitude();
    entryYaw = ship.yaw;
    entryPitch = ship.pitch;
    autoNav = false;
    drive.gateTarget = false;
    drive.warp = 0;
    observe(false);
    external = false;
    lookDown = false;
    phase = Phase::Transit;
    duration = 0.;
    velocity = passage.speed;
    toastTime = 0.;
}
void Game::through(double dt, const Control& input) {
    if (!transit())
        return;
    // Fixed upper bound protects the gradients at the neck in fast-forward.
    auto& p = passage;
    Quaternion basis = p.basis(entryNormal);
    V ahead = -entryNormal;
    V right = basis.turn({1., 0., 0.}), up = basis.turn({0., 1., 0.});
    if (input.tilt || input.turn || input.roll || input.move || input.strafe || input.lift ||
        length(flight.mouse) > .02)
        p.trim = false;
    double left = dt;
    while (left > 1.e-10) {
        double h = std::min(tick, left);
        left -= h;
        double r = p.scale(), r2 = r * r;
        double focus = saturate((mouthKm - r) / (mouthKm - Passage::neck()));
        double x = p.l / Passage::half;
        double yaw = .771 + 2.67 * x + .27 * duration;
        V shear(cos(yaw), sin(yaw), 0.), lift(-shear.y, shear.x, 0.);
        double coupling = p.speed * p.l / r2;
        // Geodesic terms + a weak, explicitly fictional attractive potential,
        // a rotating quadrupolar tide and bounded hull stabilisation. There is
        // no scheduled duration or prescribed centreline.
        V tide = (shear * p.offset.Dot(shear) - lift * p.offset.Dot(lift)) * (.196 * focus) +
                 shear * ((1.44 + 2.36 * focus) * cos(.93 * duration)) + lift * (1.7 * sin(.57 * duration));
        double edge = length(p.offset) / r;
        V transverse =
            tide - p.offset * (.124 + .924 * smooth((edge - .34) / .37)) - p.lateral * (.18 + coupling);
        double axial = -p.l / r2 * (1530. - p.lateral.Dot(p.lateral));
        V torque{.142 * sin(yaw + .619 * duration) + p.offset.y * .0026,
                 .133 * cos(1.64 * yaw) - p.offset.x * .0027,
                 .73 * sin(1.91 * yaw + .26 * duration) + .068 * p.lateral.Dot(shear)};
        torque *= focus + .08;
        if (p.trim) {
            flight.hold = 6;
            axial += std::clamp((87. - p.speed) * .61, -16., 16.);
            transverse -= p.offset * .33 + p.lateral * .81;
            torque *= .21;
        } else
            flight.hold = 1;
        flight.omega += torque * h;
        Control control = input;
        control.strafe = 0.;
        flight.steer(control, h, {}, ahead, freeLook);
        V body = flight.attitude.turn(
            {input.strafe * 14., input.lift * 14., -input.move * (input.sprint ? 36. : 23.)});
        body *=
            std::clamp(22200. / flight.mass() * (flight.thrust(boost) / (boost ? 615000. : 408000.)), .48, 1.6);
        axial += body.Dot(ahead);
        transverse += V(body.Dot(right), body.Dot(up), 0.);
        double next = std::clamp(p.speed + h * axial, -250., 250.);
        double dz = .5 * (next + p.speed) * h;
        V side = p.lateral + transverse * h;
        if (length(side) > 79.)
            side = unit(side) * 79.;
        p.offset += (side + p.lateral) * (.5 * h) + p.offset * (h * coupling);
        p.lateral = side;
        p.l = std::clamp(p.l + dz, -Passage::half, Passage::half);
        p.speed = next;
        if (length(p.offset) > p.scale() * .73) {
            V n = unit(p.offset);
            p.offset = n * (p.scale() * .73);
            p.lateral -= n * (1.36 * std::max(0., p.lateral.Dot(n)));
        }
        p.load = std::min(249., hypot(axial, length(transverse)));
        p.twist = wrap(p.twist + (.21 * focus + (.002 * p.lateral.Dot(lift))) * h);
        velocity = hypot(p.speed, length(p.lateral));
        duration += h;
        syncAttitude();
        if (fabs(p.l) >= Passage::half)
            break;
    }
    if (fabs(p.l) < Passage::half)
        return;
    bool passed = p.l > 0.;
    auto transport = p.transport(entryNormal, passed);
    auto attitude = transport * flight.attitude;
    attitude.normalize();
    V normal = transport.turn(passed ? ahead : -ahead);
    V side = transport.turn(right * p.lateral.x + up * p.lateral.y);
    if (passed) {
        system = destination();
        ++trips;
    }
    approach = {};
    focus = system ? central(system) : 3;
    toGate = autoNav = false;
    duration = 0.;
    flight.reset();
    if (!system) {
        phase = Phase::Cruise;
        cruisePos = saturnMouth(earth) + normal * (mouthKm + 2.);
        V drift = saturnMouth(earth + .5) - saturnMouth(earth - .5);
        cruiseVector = drift + normal * std::max(6., fabs(p.speed)) + side;
        velocity = length(cruiseVector);
        drive.command = 0.;
        drive.active = 1.;
        flight.epoch = earth;
        flight.valid = true;
    } else {
        phase = Phase::Space;
        ship.pos = gate + normal * (throat + .24);
        setParking(true);
        // Choose the outward tangent for the local capture burn, so that
        // coasting immediately after release cannot cross the same mouth.
        if (flight.velocity.Dot(normal) < 0.)
            flight.velocity = -flight.velocity;
        flight.velocity += normal * .115 + side * .0013;
        velocity = length(flight.velocity);
    }
    flight.attitude = attitude;
    syncAttitude();
    say(!passed       ? "已退回入口"
        : system == 2 ? "穿越完成   /   比邻星    L 手动着陆    F 快速着陆"
        : system      ? "穿越完成   /   回声星域    L 手动着陆    F 快速着陆"
                      : "土星近旁   /   F 返回地球轨道");
    passage = {};
}
} // namespace tide
