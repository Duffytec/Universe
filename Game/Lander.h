#pragma once
#include "Regolith.h"
#include "Lunar.h"
namespace tide {
// SI readouts in the moving local east / zenith / south frame. The stored
// Kepler state is body-centred, J2000 ecliptic, kilometres and seconds.
// Analytic bulk atmosphere for Mars. Density in kg/m^3, elevation above datum in metres.
inline double marsDensity(double h) {
    if (h >= 125000.)
        return 0.;
    return .016 * exp(-std::max(-9600., h) / 11000.) * smooth((125000. - h) / 22000.);
}
struct Radar {
    V speed{}, radial{}, normal{};
    double clearance = 0., height = 0., ground = 0., gravity = 0., lateral = 0., grade = 0.;
    MoonAxes local;
    double datum = seleneM, density = 0., q = 0.;
    double radius() const { return height + datum; }
};
struct Lander {
    enum Program { Hand, Retrograde, Guide };
    enum Leg { Approach, Lower, Drift, Brake, Rise, CoastUp, Insert };
    KeplerState p{}, restore{};
    double fuel = 0., epoch = 0., time = 0., throttle = 0., nozzle = 0., pitch = 0., bank = 0., heading = 0.,
           exitAngle = 0., lastImpact = 0., lastDrift = 0., rate = 1.;
    int warp = 0;
    Program program = Hand;
    Leg leg = Approach;
    bool landed = false, seated = false, crash = false, mars = false;
    V anchor{1., 0., 0.}, target{};
    bool inflate = false;
    double skirt = 0., decel = 0.;
    double muKm() const { return mars ? marsMu : lunarMu; }
    double datum() const { return rockRadius(mars); }
    double boundary() const { return mars ? marsBoundary : lunarBoundary; }
    double groundGravity() const { return muKm() * 1.e9 / std::pow(datum() + radar.ground, 2.); }
    static constexpr double skirtRadius = 8.25;
    double ridge = 0.;
    // A folded buggy belongs to this lander only. Surface positions are
    // measured in the touchdown tangent frame and stowed on boarding.
    V drift{};
    double suspension = 0.;
    Radar radar;
    Quaternion attitude() const { return Quaternion::view(heading, pitch) * Quaternion::axis({0., 0., -bank}); }
    static constexpr double rates[] = {1., 5., 20., 120., 600., 2400.};
    void measure(double now);
    void start(KeplerState state, double now, double tank, bool isMars = false);
    double limit(const Control&, double delta) const;
    V impulse(const Control&, double dt, Orbit&, bool boost, V demand, V retro);
    void advance(const Control&, double dt, Orbit&, bool boost);
    void setProgram(Program which);
    bool safe() const;
    void save(std::ostream&) const;
    bool load(std::istream&, double now);
};
} // namespace tide
