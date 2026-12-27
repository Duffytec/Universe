#include "World.h"
namespace tide {
Drive::Leg Drive::advance(V v, V force, double proper, double speedLimit, bool brake) {
    const double c = lightSpeed;
    double a = length(force), speed = length(v);
    double gamma = gammaOf(speed / c);
    auto coast = [&]() { return Leg{v, v * (proper * gamma), proper * gamma}; };
    if (proper <= 0. || a < 1.e-12 || (brake && speed < 1.e-10))
        return coast();
    V axis = brake ? -unit(v) : force / a;
    // u = gamma*v/c. Projecting u on the force axis leaves its two
    // transverse components constant. With q² = 1+|u_perp|², both the
    // distance (cosh) and coordinate time (sinh) have closed forms.
    V u = v * (gamma / c);
    double parallel = u.Dot(axis);
    V side = u - axis * parallel;
    double q = sqrt(1. + side.Dot(side));
    double start = asinh(parallel / q);
    double maxB = std::min(.95, std::max(speed, speedLimit) / c);
    double cap = maxB * gammaOf(maxB);
    double stop = brake ? 0. : asinh(sqrt(std::max(0., cap * cap - side.Dot(side))) / q);
    double angle = std::clamp(stop - start, 0., proper * a / c);
    if (angle < 1.e-15)
        return coast();
    double end = start + angle, mid = start + .5 * angle;
    double powered = angle * c / a, drift = std::max(0., proper - powered);
    double span = q * (2. * c / a) * sinh(angle * .5);
    double coord = span * cosh(mid), after = q * cosh(end);
    V result = (side + axis * (q * sinh(end))) * (c / after);
    if (brake && fabs(end) < 1.e-13)
        result = {};
    V displacement = side * (c * powered) + axis * (c * span * sinh(mid));
    return {result, displacement + result * (drift * after), coord + drift * after};
}
Drive::Leg Drive::approach(V v, V desired, double force, double proper) {
    const double c = lightSpeed;
    double a = length(desired);
    if (a > .95 * c)
        desired *= .95 * c / a;
    V u = v * (gammaOf(length(v) / c) / c), w = desired * (gammaOf(length(desired) / c) / c);
    V delta = w - u;
    if (force <= 0. || length(delta) < 1.e-15)
        return advance(v, {}, proper, .95 * c, false);
    V axis = delta / length(delta);
    double parallel = u.Dot(axis);
    V side = u - axis * parallel;
    double q = sqrt(1. + side.Dot(side));
    double until = (asinh(w.Dot(axis) / q) - asinh(parallel / q)) * c / force;
    double powered = std::clamp(until, 0., proper);
    Leg initial = advance(v, axis * force, powered, .95 * c, false);
    if (proper >= until) {
        double drift = gammaOf(length(desired) / c) * (proper - powered);
        initial.v = desired;
        initial.km += desired * drift;
        initial.seconds += drift;
    }
    return initial;
}
Drive::Leg Drive::bend(V v, V direction, double acceleration, double proper) {
    // A nozzle perpendicular to v does no work. The momentum magnitude
    // is gamma*v, so d(theta)/d(tau) = |F|/(m*v). Integrate the arc and
    // any straight coast analytically instead of cutting a chord.
    double speed = length(v), gamma = gammaOf(speed / lightSpeed);
    if (speed < 1.e-7 || acceleration <= 0. || length(direction) < 1.e-7)
        return {v, v * (proper * gamma), proper * gamma};
    V f = v / speed, goal = unit(direction);
    V side = f.Cross(goal).Cross(f);
    double s = length(side), delta = atan2(s, goal.Dot(f));
    if (delta < 1.e-13)
        return {v, v * (proper * gamma), proper * gamma};
    if (s > 1.e-13)
        side /= s;
    else
        side = unit(f.Cross(fabs(f.y) < .91 ? V(0., 1., 0.) : V(1., 0., 0.)));
    double rate = acceleration / speed, turn = std::min(delta, proper * rate);
    double coast = std::max(0., proper - turn / rate);
    V end = (turn >= delta ? goal : unit(f * cos(turn) + side * sin(turn))) * speed;
    double sinc = sin(turn * .5);
    V displacement = (f * sin(turn) + side * (2. * sinc * sinc)) * (speed / rate);
    return {end, (displacement + end * coast) * gamma, proper * gamma};
}
Drive::Leg Drive::slow(V v, double multiplier, double dt, bool emergency) const {
    // The high-speed brake force is proportional to v. In proper time
    // the spatial four-velocity u = gamma*v/c then decays exponentially.
    // Integrate to the fixed-force crossover, then use the ordinary engine
    // law to stop without reversing. The reticle uses this same function.
    if (multiplier < 1.e-10)
        return advance(v, {}, dt, top(), false);
    const double c = lightSpeed, k = emergency ? .69 : .18, b = emergency ? 2.6 : 1.47;
    const double speed = length(v), a = force[gear] * multiplier * b, critical = force[gear] / k;
    V axis = unit(v);
    if (critical >= c || speed <= critical)
        return advance(v, axis * a, dt, top(), true);
    const double gamma = gammaOf(speed / c), u = gamma * speed / c, rate = k * multiplier * b;
    double low = gammaOf(critical / c) * critical / c;
    double interval = std::min(dt, log(u / low) / rate);
    double change = -u * expm1(-rate * interval);
    double to = u - change, g = sqrt(1. + to * to);
    double travel = c * change / rate;
    double seconds = interval + (gamma - g + log((g + 1.) / (gamma + 1.))) / rate;
    Leg tail = advance(axis * (c * to / g), axis * a, dt - interval, top(), true);
    return {tail.v, tail.km + axis * travel, tail.seconds + seconds};
}
} // namespace tide
