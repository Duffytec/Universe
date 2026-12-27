#include "World.h"
#include "Landscape.h"
namespace tide {
// The wheelbase, torque, steering rate and tyre limits describe the fictional
// vehicles. The signed single-track model remains well defined at zero speed.
void Game::driveGround(Pilot& seat, const Control& in, double wet, double power, double dt) {
    bool rover = work.pilot != 0;
    double base = rover ? 2.16 : 2.79, radius = rover ? .358 : .344;
    double cmd = std::clamp(in.strafe + in.turn, -1., 1.);
    steering += (cmd - steering) * (1. - exp(-dt * 14.));
    double angle = steering * (rover ? .635 : .56) / (1. + velocity * velocity * .0035);
    wheelAngle += std::clamp(angle - wheelAngle, -1.68 * dt, 1.68 * dt);
    auto dir = forward(seat.yaw);
    auto side = right(seat.yaw);
    V p = seat.pos;
    double front = floorAt(p + dir * (base * .5)), behind = floorAt(p - dir * (base * .5));
    double left = floorAt(p - side * .79), rightY = floorAt(p + side * .79);
    double grip = saturate((floorAt(p) + .225 - p.y) / .21) * (1. - smooth((wet - .03) / .79));
    double grade = std::clamp(atan2(front - behind, base), -.71, .71);
    double bank = std::clamp(atan2(rightY - left, 1.58), -.74, .74);
    double follow = 1. - exp(-dt * 11.);
    roadPitch += (grade - roadPitch) * follow;
    roadBank += (bank - roadBank) * follow;
    bool tarmac =
        !site() && (fabs(p.x - highway(p.z)) < 5.1 || (p.x >= -6.9 && p.x < 129. && p.z > -114. && p.z < 88.));
    double friction = (tarmac ? .96 : rover ? .84 : .65) * 9.81 * grip;
    double target = in.jump ? 0. : in.move * ((in.move < 0. ? 8. : in.sprint ? 28. : 17.) * power);
    double maxDrive = power * 8.4 / (1. + .00083 * velocity * velocity);
    double limit = in.jump || target * velocity < 0. ? 10.2 : in.move == 0. ? 3.15 : maxDrive;
    double motor = std::clamp((target - velocity) * (in.jump ? 14. : 2.14), -limit, limit);
    double rolling = (fabs(velocity) > .08 ? std::copysign(.111, velocity) : 0.);
    double slope = 9.81 * sin(grade) * grip;
    // Reserve lateral traction first, then share the remaining friction
    // circle with the electric drive. Soft brakes hold the vehicle on grades.
    double curvature = tan(wheelAngle) / base;
    double lateral = std::clamp(velocity * velocity * curvature, -friction, friction);
    double available = sqrt(std::max(0., friction * friction - lateral * lateral));
    double accel =
        std::clamp(motor - rolling, -available, available) - slope - .00052 * velocity * fabs(velocity);
    if ((in.jump || in.move == 0.) && fabs(velocity) < .14 && fabs(slope) < available) {
        velocity = 0.;
        accel = 0.;
    }
    double previous = velocity;
    velocity = std::clamp((velocity + accel * dt) * exp(-dt * wet * 1.31), -19., 36.);
    double speed = (previous + velocity) * .5;
    double k = std::clamp(curvature, -friction / std::max(.02, speed * speed),
                          friction / std::max(.02, speed * speed));
    double beta = atan(base * .49 * k);
    double rot = speed * cos(beta) * k;
    turnRate = rot;
    double travel = speed * dt * cos(grade);
    moveGround(forward(seat.yaw + beta + dt * rot * .5) * travel);
    double moved = flat(p, seat.pos);
    double progress = fabs(travel) > .000001 ? saturate(moved / fabs(travel)) : 0.;
    seat.yaw = wrap(seat.yaw + dt * rot * progress);
    wheelSpin = wrap(wheelSpin + std::copysign(moved / radius, speed));
    if (moved < .25 * fabs(travel))
        velocity *= exp(-dt * 21.);
    lateralG += (lateral / 9.81 - lateralG) * follow;
    longG += (std::clamp(accel / 9.81, -1.32, 1.32) - longG) * follow;
}
} // namespace tide
