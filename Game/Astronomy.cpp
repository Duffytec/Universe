#include "World.h"
#include <fstream>
#include <stdexcept>

namespace tide {
namespace {
// JPL approximate positions, table 1. a,e,I,L,longitude of perihelion,
// ascending node in AU and degrees. Second row is rates per Julian century.
struct Elements {
    double start[6], rate[6];
};
constexpr Elements jpl[8] = {{{0.38709927, 0.20563593, 7.00497902, 252.2503235, 77.45779628, 48.33076593},
                              {3.7e-7, 0.00001906, -0.00594749, 149472.67411175, 0.16047689, -0.12534081}},
                             {{0.72333566, 0.00677672, 3.39467605, 181.9790995, 131.60246718, 76.67984255},
                              {0.0000039, -0.00004107, -0.0007889, 58517.81538729, 0.00268329, -0.27769418}},
                             {{1.00000261, 0.01671123, -0.00001531, 100.46457166, 102.93768193, 0},
                              {0.00000562, -0.00004392, -0.01294668, 35999.37244981, 0.32327364, 0}},
                             {{1.52371034, 0.0933941, 1.84969142, -4.55343205, -23.94362959, 49.55953891},
                              {0.00001847, 0.00007882, -0.00813131, 19140.30268499, 0.44441088, -0.29257343}},
                             {{5.202887, 0.04838624, 1.30439695, 34.39644051, 14.72847983, 100.47390909},
                              {-0.00011607, -0.00013253, -0.00183714, 3034.74612775, 0.21252668, 0.20469106}},
                             {{9.53667594, 0.05386179, 2.48599187, 49.95424423, 92.59887831, 113.66242448},
                              {-0.0012506, -0.00050991, 0.00193609, 1222.49362201, -0.41897216, -0.28867794}},
                             {{19.18916464, 0.04725744, 0.77263783, 313.23810451, 170.9542763, 74.01692503},
                              {-0.00196176, -0.00004397, -0.00242939, 428.48202785, 0.40805281, 0.04240589}},
                             {{30.06992276, 0.00859048, 1.77004347, -55.12002969, 44.96476227, 131.78422574},
                              {0.00026291, 0.00005105, 0.00035372, 218.45945325, -0.32241464, -0.00508664}}};
constexpr double deg = pi / 180.;
constexpr double massTime = 492.54909476; // GM/c^3, imaginary 100 million solar mass primary
constexpr double echoRadius = orbitM * massTime * lightSpeed;
constexpr double day = 86400.;
constexpr double year = 36525. * day;
using MoonState = std::array<int32_t, 9>;
// Daily (position, velocity, acceleration) in metres and TDB days.
std::array<MoonState, 4019> lunarStates{};
bool loaded = false;
V component(int index, int start) {
    const auto& state = lunarStates[index];
    return V(double(state[start]), double(state[start + 2]), -double(state[start + 1])) * .001;
}

struct Frame {
    V x, y, z;
    explicit Frame(V f) : z(unit(f)) {
        x = unit(z.Cross(std::abs(z.y) < .98 ? V(0, 1, 0) : V(0, 0, 1)));
        y = x.Cross(z);
    }
    V apply(V p) const { return x * p.x + y * p.y + z * p.z; }
    V inv(V p) const { return {x.Dot(p), y.Dot(p), z.Dot(p)}; }
};
V targetDir(int s, double t) {
    return unit(positionOf(central(s), t) - positionOf(home(s), t));
}
double safeDistance(int s, int id) {
    // Keep vessels outside the photosphere, ring plane or station perimeter.
    if (id == 9)
        return echoRadius * .985;
    return bodies[id].radiusKm * (id == 6 ? 3.7 : id == home(s) ? 1.3 : id == central(s) ? 3.8 : 2.55);
}
} // namespace
// Ecliptic (X,Z,-Y) -> the HYG sky raster's (equatorial X,Z,Y).
constexpr double obliquity = 23.4392911 * deg;
const V eqY(0, -sin(obliquity), -cos(obliquity)), eqNorth(0, cos(obliquity), -sin(obliquity));
V catalogueRay(V ray) {
    return V(ray.x, ray.Dot(eqNorth), ray.Dot(eqY));
}
EarthFrame earthFrame(double elapsed, bool alpine) {
    return earthFrame(elapsed, alpine ? valleyGeo : harbour, gridAngle);
}
EarthFrame earthFrame(double elapsed, Geo place, double heading) {
    // Approximate mean sidereal angle. UTC/UT1 vs TDB, precession, polar
    // motion and refraction are intentionally below this scene's fidelity.
    double days = 14610. + (elapsed + epochOffset) / day;
    double gmst = std::remainder(18.697375 + 24.065709824279 * days, 24.) * (pi / 12.);
    double phi = place.lat, lon = place.lon;
    V X(1, 0, 0);
    V prime = X * cos(gmst) + eqY * sin(gmst), west = X * sin(gmst) - eqY * cos(gmst);
    V mid = prime * cos(lon) - west * sin(lon), east = mid.Cross(eqNorth) * -1.;
    V up = mid * cos(phi) + eqNorth * sin(phi), north = eqNorth * cos(phi) - mid * sin(phi);
    return {east * cos(heading) + north * sin(heading),
            up,
            east * sin(heading) - north * cos(heading),
            prime,
            eqNorth,
            west};
}
bool lunarData() {
    return loaded;
}
void loadLunarStates(const std::filesystem::path& data) {
    std::ifstream in(data / "luna.bin", std::ios::binary);
    char name[8];
    if (!in.read(name, 8) || std::string(name, 8) != "FTLUNA01" ||
        !in.read(reinterpret_cast<char*>(lunarStates.data()), sizeof(lunarStates)) ||
        in.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Missing or malformed luna.bin");
    loaded = true;
}
V moonOffset(double earth) {
    if (!loaded)
        throw std::logic_error("Lunar states have not been loaded");
    const double days = (earth + epochOffset) / day;
    constexpr int last = int(lunarStates.size() - 1);
    if (days < 0 || days >= last) {
        // Beyond the ephemeris interval, continue its terminal position and
        // velocity with a bounded harmonic orbit. Never wrap to the first row.
        int i = days < 0 ? 0 : last;
        double a = 2 * pi / bodies[moonId].periodDays;
        return component(i, 0) * cos((days - i) * a) + component(i, 3) * (sin((days - i) * a) / a);
    }
    int i = int(days);
    double u = days - i, w = 1. - u, u3 = u * u * u, w3 = w * w * w;
    double s = u3 * (10. - 15. * u + 6. * u * u);
    return mix(component(i, 0), component(i + 1, 0), s) + component(i, 3) * (u * w3 * (1. + 3. * u)) -
           component(i + 1, 3) * (w * u3 * (1. + 3. * w)) +
           (component(i, 6) * (w3 * u * u) + component(i + 1, 6) * (u3 * w * w)) * .5;
}
const Celestial bodies[14] = {{"太阳", 695700., 0.},
                              {"水星", 2439.7, 87.969},
                              {"金星", 6051.8, 224.701},
                              {"地球", 6371., 365.256},
                              {"火星", 3389.5, 686.98},
                              {"木星", 69911., 4332.59},
                              {"土星", 58232., 10759.22},
                              {"天王星", 25362., 30688.5},
                              {"海王星", 24622., 60182.},
                              {"卡冈图雅", 2. * massTime * lightSpeed, 0.},
                              {"夜海", 6371., 2 * pi * massTime * std::pow(orbitM, 1.5) / day},
                              {"比邻星", 107280., 0.},
                              {"比邻星 b", 6850., 11.186},
                              {"月球", 1737.4, 27.321661}};
V positionOf(int id, double earth, double add) {
    if (id == moonId)
        return positionOf(3, earth) + moonOffset(earth + add * bodies[moonId].periodDays * day / (2 * pi));
    if (id < 1 || id == 9 || id == 11 || id > 12)
        return {};
    if (id == 10 || id == 12) {
        double a = 2 * pi * earth / (day * bodies[id].periodDays) + add + (id == 10 ? 1.72 : .61);
        double r = id == 10 ? echoRadius * (1. - .00029 * cos(a - 1.72)) : .04856 * au;
        return V(cos(a), 0., -sin(a)) * r;
    }
    const auto& el = jpl[id - 1];
    // Use the same epoch as the lunar states. Table 1 expires in 2050.
    double t = .4 + (earth + epochOffset) / year;
    double e[6];
    for (int k = 0; k < 6; ++k)
        e[k] = el.start[k] + t * el.rate[k];
    double M = wrap((e[3] - e[4]) * deg + add), E = M;
    for (int j = 0; j < 5; ++j)
        E -= (E - e[1] * sin(E) - M) / (1 - e[1] * cos(E));
    double x = e[0] * (cos(E) - e[1]), y = e[0] * sqrt(1 - e[1] * e[1]) * sin(E);
    double w = (e[4] - e[5]) * deg, node = e[5] * deg, inc = e[2] * deg;
    double u = x * cos(w) - y * sin(w), v = x * sin(w) + y * cos(w);
    V p = V(u * cos(node) - v * cos(inc) * sin(node), v * sin(inc), -u * sin(node) - v * cos(inc) * cos(node)) *
          au;
    // Row three describes the Earth-Moon barycentre. Recover Earth's centre
    // for the vehicle, while the plotted annual orbit follows the barycentre.
    return id == 3 && add == 0. ? p - moonOffset(earth) * lunaFraction : p;
}
double gammaOf(double b) {
    return 1. / sqrt(std::max(1.e-10, 1. - b * b));
}
double doppler(double b, double mu) {
    return 1. / (gammaOf(b) * (1. - b * mu));
}
V sourceRay(V ray, V beta) {
    double b2 = beta.Dot(beta);
    if (b2 < 1.e-15)
        return ray;
    double gamma = gammaOf(sqrt(b2)), p = ray.Dot(beta);
    return unit(ray + beta * ((gamma - 1.) * p / b2 - gamma));
}
RayCone observedCone(V source, double cosine, V beta) {
    // Apply inverse aberration to dot(restRay, source) >= cos(angle).
    // A circle on the celestial sphere stays a circle. Its centre generally
    // differs from the transformed centre ray, especially at high speed.
    double gamma = gammaOf(length(beta)), b = source.Dot(beta);
    V normal = source + beta * (gamma * (cosine + gamma * b / (gamma + 1.)));
    double k = 1. / length(normal);
    return {normal * k, std::clamp(gamma * (cosine + b) * k, -1., 1.)};
}
bool Game::targetBody(int id) {
    if (!inSystem(system, id) || transit())
        return false;
    focus = id;
    if (deep())
        autoNav = false;
    return true;
}
V Game::positionKm() const {
    if (deep())
        return cruisePos;
    if (!system)
        return positionOf(3, earth) +
               earthFrame(parkingEpoch()).global(ship.pos - core) * (bodies[3].radiusKm / radius);
    Frame from(lightSource(system)), to(targetDir(system, earth));
    return positionOf(home(system), earth) +
           to.apply(from.inv(ship.pos - core)) * (bodies[home(system)].radiusKm / radius);
}
void Game::startCruise() {
    if (phase != Phase::Space)
        return;
    observe(false);
    cruisePos = positionKm();
    cruiseVector = {};
    flight.reset();
    phase = Phase::Cruise;
    velocity = 0.;
    autoNav = false;
    if (!inSystem(system, focus))
        focus = central(system);
    V dir = unit(positionOf(focus, earth) - cruisePos);
    ship.yaw = azimuth(dir);
    ship.pitch = asin(std::clamp(dir.y, -1., 1.));
    say("深空巡航   /   W 加速   S 减速   F 领航   R 返航");
}
void Game::leaveCruise() {
    if (!deep())
        return;
    observe(false);
    V rel = cruisePos - positionOf(home(system), earth);
    V n = unit(!system ? earthFrame(earth).local(rel)
                       : Frame(lightSource(system)).apply(Frame(targetDir(system, earth)).inv(rel)));
    ship.pos = core + n * (radius + 58.);
    if (length(ship.pos - gate) < throat + 1.)
        ship.pos = gate + unit(ship.pos - gate) * (throat + 2.);
    V d = unit(landing - ship.pos);
    ship.yaw = azimuth(d);
    ship.pitch = asin(std::clamp(d.y, -1., 1.));
    velocity = 0.;
    toGate = false;
    autoNav = false;
    phase = Phase::Space;
    cruiseVector = {};
    setParking(true);
    say("已接入近轨导航   /   F 着陆   G 切换虫洞");
}
void Game::cruise(const Control& in, double dt) {
    if (in.move || (!freeLook && (in.turn || in.tilt)) || in.jump || in.lift || in.strafe)
        autoNav = false;
    V toward = positionOf(focus, earth) - cruisePos;
    double stop = safeDistance(system, focus), remaining = length(toward) - stop;
    V d = forward(ship.yaw, ship.pitch);
    if (autoNav) {
        d = unit(toward);
        double allowance = std::max(0., remaining);
        double nearest = 2.;
        // A destination on the opposite side of the departure planet needs a
        // short limb-clearing leg. Choose a waypoint outside the tangent cone.
        for (int j = 0; j < systemSize(system); ++j) {
            int i = systemMember(system, j);
            if (i == focus)
                continue;
            V c = positionOf(i, earth), rel = cruisePos - c;
            double dst = length(rel), r = bodies[i].radiusKm * (i == 6 ? 2.78 : 1.082), f;
            if (i == 9)
                r = echoRadius * .982;
            if (rel.Dot(toward) > 0. || !hitSphere(cruisePos, cruisePos + toward, c, r, f) || f >= nearest)
                continue;
            nearest = f;
            V n = unit(rel), t = unit(toward - n * n.Dot(toward));
            if (length(t) < .9)
                t = unit(n.Cross(std::abs(n.y) < .9 ? V(0, 1, 0) : V(1, 0, 0)));
            if (dst > r * 2.5) {
                d = unit(c + n * (r * 1.5) + t * (r * 1.8) - cruisePos);
                allowance = dst - r * 1.9;
            } else {
                d = unit(n * std::max(.1 * r, 1.35 * r - dst) + t * (.9 * r));
                allowance = .55 * r;
            }
        }
        ship.yaw = azimuth(d);
        ship.pitch = asin(std::clamp(d.y, -1., 1.));
        double v = std::min(.91 * lightSpeed, allowance * std::min(.9, .94 / std::max(dt, 1.e-8)));
        velocity = std::min(v, velocity + .15 * lightSpeed * dt);
        if (remaining < std::max(95., stop * .00025)) {
            velocity = 0.;
            cruiseVector = {};
            autoNav = false;
            if (focus == home(system))
                leaveCruise();
            else
                say("已到达观测距离   /   M 换目标   R 返航");
            return;
        }
    } else {
        const double rate = in.jump ? -.74 : in.move * (in.move < 0 ? .27 : in.sprint ? .19 : .09);
        if (length(cruiseVector) < .000001 && velocity > 0.)
            cruiseVector = d * velocity;
        if (rate < 0.)
            cruiseVector = unit(cruiseVector) * std::max(0., length(cruiseVector) + rate * lightSpeed * dt);
        else
            cruiseVector += d * (rate * lightSpeed * dt);
        velocity = std::min(length(cruiseVector), lightSpeed * .95);
        if (velocity > 1.e-8)
            d = unit(cruiseVector);
    }
    V old = cruisePos;
    V next = old + d * (velocity * dt);
    // Time-warped steps can cross an entire planet. Sweep, do not test just the end point.
    int blocked = -1;
    double first = 1.;
    for (int j = 0; j < systemSize(system); ++j) {
        int i = systemMember(system, j);
        V c = positionOf(i, earth);
        double limit = bodies[i].radiusKm * (i == 6 ? 2.45 : 1.004);
        if (i == 9)
            limit = echoRadius * .981;
        double q = 0.;
        if (length(old - c) < limit) {
            if (length(next - c) < limit) {
                next = c + unit(next - c) * limit;
                velocity = 0;
            }
        } else if (hitSphere(old, next, c, limit, q) && q < first) {
            first = q;
            blocked = i;
        }
    }
    if (blocked >= 0) {
        next = mix(old, next, std::max(0., first - .00001));
        autoNav = false;
        velocity = 0.;
        say("安全制动   /   天体近界");
    }
    const V centre = system == 1 ? positionOf(10, earth) : V{};
    double limit = system == 1 ? echoRadius * .018 : system == 2 ? .21 * au : 37. * au;
    if (length(next - centre) > limit) {
        next = centre + unit(next - centre) * limit;
        velocity = 0.;
        autoNav = false;
        say("巡航边界   /   R 返航");
    }
    cruiseVector = d * velocity;
    cruisePos = next;
}
} // namespace tide
