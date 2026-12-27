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
} // namespace tide
