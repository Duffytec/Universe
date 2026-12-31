#include "World.h"
#include <optional>
#include "Regolith.h"
#include "Gravity.h"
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
    // The navigator circularises before handing off to the Mars planner.
    if (!s && id == 4)
        return bodies[4].radiusKm + 310.;
    // Keep vessels outside the photosphere, ring plane or station perimeter.
    return bodies[id].radiusKm * (id == 6 ? 3.7 : id == home(s) ? 1.3 : id == central(s) ? 3.8 : 2.55);
}
} // namespace
RemoteFrame surveyTangent(Geo p) {
    double sl = sin(p.lon), cl = cos(p.lon), sp = sin(p.lat), cp = cos(p.lat);
    return {{cl, -sl, 0.}, {sl * cp, cl * cp, -sp}, {sl * sp, cl * sp, cp}};
}
RemoteFrame remoteFrame(int system, double earth) {
    Frame from(lightSource(system)), to(targetDir(system, earth));
    auto change = [&](V d) { return to.apply(from.inv(d)); };
    return {change({1., 0., 0.}), change({0., 1., 0.}), change({0., 0., 1.})};
}
// Ecliptic (X,Z,-Y) -> the HYG sky raster's (equatorial X,Z,Y).
constexpr double obliquity = 23.4392911 * deg;
const V eqY(0, -sin(obliquity), -cos(obliquity)), eqNorth(0, cos(obliquity), -sin(obliquity));
V catalogueRay(V ray) {
    return V(ray.x, ray.Dot(eqNorth), ray.Dot(eqY));
}
// Solar observer: aberration acts on the physical ray before the chart
// conversion. The permutation used by catalogueRay is its own inverse.
V Game::catalogueAxis(V measured) const {
    V d = sourceRay(measured, course() * beta());
    if (system == 2 && !orbit())
        d = surveyTangent(skyLocation()).global(d);
    if (system)
        return deep() ? d : remoteFrame(system, earth).global(d);
    return catalogueRay(deep() || flight.martian ? d : earthFrame(parkingEpoch()).global(d));
}
V Game::observedAxis(V eq) const {
    V d = system ? (deep() ? eq : remoteFrame(system, earth).local(eq)) : catalogueRay(eq);
    if (!system && !deep() && !flight.martian)
        d = earthFrame(parkingEpoch()).local(d);
    if (system == 2 && !orbit())
        d = surveyTangent(skyLocation()).local(d);
    return sourceRay(d, -course() * beta());
}
void Game::pointScope(V eq, const std::string& label) {
    if (system || !orbit() || transit() || length(eq) < .001)
        return;
    if (!freeLook)
        observe(true);
    sightTarget = unit(eq);
    sightLabel = label;
}
void Game::nextField(int step) {
    if (system || !orbit() || transit())
        return;
    struct Field {
        const char* title;
        double ra, dec;
    };
    constexpr Field fields[] = {{"银心   /   人马座", 266.41683, -29.00781},
                                {"天鹅座   /   银河暗带", 314.8214, 44.52878},
                                {"M 31   /   仙女座星系", 10.68479, 41.26906},
                                {"M 33   /   三角座星系", 23.46204, 30.66022},
                                {"大麦哲伦云", 84.6765, -69.10089},
                                {"小麦哲伦云", 13.1866, -72.82861},
                                {"猎户座", 83.81867, -5.38967},
                                {"银河北极", 192.85948, 27.12825}};
    if (!freeLook)
        observe(true);
    const int n = int(std::size(fields));
    sightIndex = (sightIndex < 0 ? (step < 0 ? n - 1 : 0) : (sightIndex + step + n) % n);
    auto& field = fields[sightIndex];
    double a = field.ra * deg, d = field.dec * deg;
    pointScope({cos(a) * cos(d), sin(d), sin(a) * cos(d)}, field.title);
}
std::pair<double, double> Game::sightAngles() const {
    if (sightLabel.empty())
        return {gazeYaw, gazePitch};
    V d = vessel().local(deep() && system == 1 ? shadowCone().axis : observedAxis(sightTarget));
    return {azimuth(d), asin(std::clamp(d.y, -1., 1.))};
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
MoonAxes marsFrame(double earth) {
    // IAU Mars body-fixed frame. JPL NAIF PCK00011, BODY499 and the
    // planet's terms of BODY4, with the prime meridian advancing east.
    double d = 14610. + (earth + epochOffset) / day;
    double t = d / 36525.;
    auto angle = [t](double a, double b) { return (a + b * t) * deg; };
    double ra = angle(317.269202, -.10927547) + deg * (.000068 * sin(angle(198.991226, 19139.4819985)) +
                                                       .000238 * sin(angle(226.292679, 38280.8511281)) +
                                                       .000052 * sin(angle(249.663391, 57420.7251593)) +
                                                       .000009 * sin(angle(266.183510, 76560.6367950)) +
                                                       .419057 * sin(angle(79.398797, .5042615)));
    double dec =
        angle(54.432516, -.05827105) +
        deg * (.000051 * cos(angle(122.433576, 19139.9407476)) +
               .000141 * cos(angle(43.058401, 38280.8753272)) + .000031 * cos(angle(57.663379, 57420.7517205)) +
               .000005 * cos(angle(79.476401, 76560.6495004)) + 1.591274 * cos(angle(166.325722, .5042615)));
    double w =
        std::remainder(d * marsOmega * day, 2 * pi) +
        deg * (176.049863 + .000145 * sin(angle(129.071773, 19140.0328244)) +
               .000157 * sin(angle(36.352167, 38281.0473591)) + .000040 * sin(angle(56.668646, 57420.9295360)) +
               .000001 * sin(angle(67.364003, 76560.2552215)) +
               .000001 * sin(angle(104.792680, 95700.4387578)) + .584542 * sin(angle(95.391654, .5042615)));
    V X(1., 0., 0.);
    V N = (X * cos(ra) + eqY * sin(ra)) * cos(dec) + eqNorth * sin(dec);
    V I = eqY * cos(ra) - X * sin(ra), Q = N.Cross(I);
    return {I * cos(w) + Q * sin(w), N, I * sin(w) - Q * cos(w)};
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
    mapAltimeter(data);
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
                              {"卡冈图雅", (1. + sqrt(1. - echoSpin * echoSpin)) * massKm, 0.},
                              {"夜海", 6371., kerrPeriod(orbitM) / day},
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
    drive.gateTarget = false;
    if (deep())
        autoNav = false;
    return true;
}
V Game::positionKm() const {
    if (deep())
        return cruisePos;
    if (flight.martian)
        return positionOf(4, earth) + (ship.pos - core) * orbitScale();
    if (onRock()) {
        auto frame = rockFrame(earth, luna.mars);
        return positionOf(luna.mars ? 4 : moonId, earth) +
               (luna.landed ? frame.global(luna.anchor) * ((rockRadius(luna.mars) + luna.radar.ground) * .001)
                            : luna.p.r);
    }
    if (!system)
        return positionOf(3, earth) +
               earthFrame(parkingEpoch()).global(ship.pos - core) * (bodies[3].radiusKm / radius);
    return positionOf(home(system), earth) +
           remoteFrame(system, earth).global(ship.pos - core) * orbitalScale(system);
}
V saturnMouth(double seconds) {
    // Fictional 463,000 km circular orbit. A changing orbital phase is
    // essential for a return that may occur years later on Earth's clock.
    constexpr double r = 463000., mu = 37931207.8;
    V saturn = positionOf(6, seconds);
    const V x = unit(V(.929, -.217, .300));
    const V z = unit(x.Cross({.26, .919, .294}));
    double w = -.108 + seconds * sqrt(mu / (r * r * r));
    return saturn + (x * cos(w) + z * sin(w)) * r;
}
void Game::pursueGate(bool assisted) {
    if (system || (!deep() && phase != Phase::Space))
        return;
    if (!deep())
        startCruise();
    focus = 6;
    drive.gateTarget = true;
    autoNav = assisted;
    if (assisted) {
        flight.mouse = flight.omega = {};
        flight.hold = 1;
    }
    say(assisted ? "飞向土星虫洞   /   T 加速航程   F 接管" : "目标   /   土星虫洞");
}
void Game::startCruise() {
    approach.requested = false;
    if (phase != Phase::Space)
        return;
    observe(false);
    cruisePos = positionKm();
    auto park = parkingEpoch();
    auto local = [&](V v) {
        return flight.martian ? v : !system ? earthFrame(park).global(v) : remoteFrame(system, earth).global(v);
    };
    V aim = local(forward(ship.yaw, ship.pitch));
    V right = local(vessel().turn({1., 0., 0.}));
    V bodyRate = flight.omega;
    // Preserve the orbital tangent and the reference body's translation.
    // Echo coordinates already co-move with the water planet.
    int originId = flight.martian ? 4 : home(system);
    cruiseVector = flight.valid ? local(flight.velocity) : V{};
    if (flight.lunar)
        cruiseVector += local(lunarState(earth, park).v);
    if (system != 1)
        cruiseVector += positionOf(originId, earth + .5) - positionOf(originId, earth - .5);
    flight.reset();
    flight.valid = true;
    phase = Phase::Cruise;
    flight.omega = bodyRate;
    drive.gateTarget = false;
    drive.warp = 0;
    drive.active = 1.;
    drive.command = 0.;
    autoNav = false;
    velocity = length(cruiseVector);
    if (!inSystem(system, focus))
        focus = central(system);
    ship.yaw = azimuth(aim);
    ship.pitch = asin(std::clamp(aim.y, -1., 1.));
    flight.attitude = Quaternion::view(ship.yaw, ship.pitch);
    V horizontal = flight.attitude.local(right);
    if (hypot(horizontal.x, horizontal.y) > .999)
        flight.attitude = flight.attitude * Quaternion::axis({0., 0., atan2(horizontal.y, horizontal.x)});
    say("深空巡航    1–4 换挡    W 加速    S 减速    F 领航");
}
Game::LocalOrbit Game::localOrbit() const {
    LocalOrbit out;
    if (!deep())
        return out;
    int planet = home(system);
    V from = cruisePos - positionOf(planet, earth);
    if (!system && length(from) > 2.e6) {
        planet = 4;
        from = cruisePos - positionOf(planet, earth);
        if (length(from) > marsBoundary)
            return out;
    }
    if (length(from) > 2.e6)
        return out;
    V relative = cruiseVector;
    if (system != 1)
        relative -= positionOf(planet, earth + .5) - positionOf(planet, earth - .5);
    auto local = [&](V u) {
        return planet == 4 ? u : !system ? earthFrame(earth).local(u) : remoteFrame(system, earth).local(u);
    };
    out.p = {local(from), local(relative)};
    out.primary = system;
    if (planet == 4) {
        out.primary = marsGravity;
    } else if (!system) {
        auto moon = lunarState(earth, earth);
        if (length(out.p.r - moon.r) < lunarBoundary) {
            out.primary = moonGravity;
            out.p.r -= moon.r;
            out.p.v -= moon.v;
        }
    }
    out.altitude = length(out.p.r) - bodies[home(out.primary)].radiusKm;
    out.status = length(out.p.v) > 100.                   ? LocalOrbit::AboveLimit
                 : out.altitude < safeHeight(out.primary) ? LocalOrbit::Low
                                                          : LocalOrbit::Ready;
    return out;
}
bool Game::resumeOrbit() {
    // A coordinate change only. This must never insert a parking orbit,
    // spend propellant, align the nose or advance either clock.
    if (!deep())
        return false;
    auto link = localOrbit();
    if (link.status != LocalOrbit::Ready) {
        say(link.status == LocalOrbit::Far   ? "距本地行星超过 200 万公里"
            : link.status == LocalOrbit::Low ? "低于当地轨道高度下限"
                                             : "相对速度超过 100 km/s    S 减速后再接入");
        return false;
    }
    auto local = [&](V u) {
        return link.primary == marsGravity ? u
               : !system                   ? earthFrame(earth).local(u)
                                           : remoteFrame(system, earth).local(u);
    };
    V dir = local(vessel().turn({0., 0., -1.})), horizontal = local(vessel().turn({1., 0., 0.}));
    auto q = Quaternion::view(azimuth(dir), asin(std::clamp(dir.y, -1., 1.)));
    V right = q.local(horizontal);
    auto bodyRate = flight.omega;
    observe(false);
    flight.reset();
    flight.valid = true;
    flight.epoch = earth;
    flight.attitude = q * Quaternion::axis({0., 0., atan2(right.y, right.x)});
    flight.omega = bodyRate;
    flight.attitude.normalize();
    syncAttitude();
    flight.lunar = link.primary == moonGravity;
    flight.martian = link.primary == marsGravity;
    flight.velocity = link.p.v;
    velocity = length(link.p.v);
    ship.pos = core + (link.p.r + (flight.lunar ? lunarState(earth, earth).r : V{})) / orbitScale();
    phase = Phase::Space;
    if (flight.lunar)
        focus = moonId;
    if (flight.martian)
        focus = 4;
    toGate = !flight.lunar && !flight.martian && drive.gateTarget;
    autoNav = drive.gateTarget = false;
    drive.warp = 0;
    drive.command = 0.;
    drive.active = 1.;
    cruiseVector = {};
    return true;
}
void Game::leaveCruise() {
    if (!deep())
        return;
    observe(false);
    V rel = cruisePos - positionOf(home(system), earth);
    V n = unit(!system ? earthFrame(earth).local(rel) : remoteFrame(system, earth).local(rel));
    ship.pos = core + n * (radius + 58.);
    if (system && length(ship.pos - gate) < throat + 1.)
        ship.pos = gate + unit(ship.pos - gate) * (throat + 2.);
    V d = unit(landing - ship.pos);
    ship.yaw = azimuth(d);
    ship.pitch = asin(std::clamp(d.y, -1., 1.));
    velocity = 0.;
    toGate = autoNav = drive.gateTarget = false;
    drive.warp = 0;
    drive.command = 0.;
    phase = Phase::Space;
    cruiseVector = {};
    setParking(true);
    say("已接入近轨导航   /   F 着陆   G 切换虫洞");
}
double Game::driveFactor() const {
    return std::clamp(22200. / flight.mass() * flight.thrust(boost) / (boost ? 615000. : 408000.), .34, 2.);
}
Drive::Sight Game::lead(const GravityField* snapshot) const {
    Drive::Sight s;
    const bool gate = drive.gateTarget && !system;
    if (system == 1) {
        V planet = snapshot ? snapshot->bodiesAt[10] : positionOf(10, earth);
        EchoRoute plot(cruisePos, planet, focus == 9 ? orbitTarget() : 0., earth);
        s.radius = focus == 9 ? orbitTarget() : bodies[10].radiusKm;
        s.obstacle = plot.avoid;
        s.travel = plot.remaining;
        s.aim = unit(plot.course(std::max(.01, std::min(.91 * lightSpeed, drive.top()))));
        s.radial = plot.direction.Dot(
            mix(cruiseVector, plot.observer.coordinate(cruiseVector) - plot.tracking, plot.blend));
        s.brake = length(drive.slow(cruiseVector, driveFactor(), 240., true).km);
        return s;
    }
    auto location = [&](double after) {
        double epoch = earth + after;
        V p = gate ? saturnMouth(epoch) : positionOf(focus, epoch);
        return p - cruisePos;
    };
    V now = location(0.);
    s.aim = unit(now);
    s.radius = gate ? mouthKm : bodies[focus].radiusKm * (focus == 6 ? 2.45 : 1.);
    s.travel = length(now) - s.radius;
    s.radial = (cruiseVector - (location(.5) - location(-.5))).Dot(s.aim);
    double speed = length(cruiseVector);
    s.brake = length(drive.slow(cruiseVector, driveFactor(), 240., true).km);
    auto safeBearing = [&]() {
        // Project the nearest blocking limb into the pilot's flight
        // director. A Z lock may point at its tangent. Steering alone
        // still cannot apply engine force or change the velocity vector.
        double nearest = length(now);
        V intended = s.aim;
        for (int j = 0; j < systemSize(system); ++j) {
            int id = systemMember(system, j);
            if (!gate && id == focus)
                continue;
            V p = snapshot ? snapshot->bodiesAt[id] : positionOf(id, earth);
            V line = p - cruisePos;
            double along = intended.Dot(line);
            if (along <= 0. || along >= nearest)
                continue;
            double safe = bodies[id].radiusKm * (id == 6 ? 2.75 : 1.055);
            if (length(line - intended * along) >= safe)
                continue;
            nearest = along;
            s.obstacle = id;
            V out = -unit(line);
            V tangent = unit(intended - out * intended.Dot(out));
            if (length(tangent) < .9)
                tangent = unit(out.Cross(fabs(out.y) < .9 ? V(0., 1., 0.) : V(1., 0., 0.)));
            double dist = length(line);
            double sine = saturate((safe * 1.026) / dist);
            double cos = dist < safe * 1.026 ? .29 : -sqrt(std::max(0., 1. - sine * sine));
            s.aim = unit(tangent * sine + out * cos);
        }
        return s;
    };
    if (speed < 1.e-4 || length(now) < 1.)
        return safeBearing();
    // Fixed-point intercept for a moving celestial body, assuming the
    // pilot holds inertial speed. Only iterate where the target is
    // substantially slower, never extrapolate over a long orbital coast.
    double eta = length(now) / speed;
    if (eta > 5.e6 || speed < 55.)
        return safeBearing();
    for (int i = 0; i < 5; ++i) {
        V at = location(eta);
        double t = length(at) / speed;
        if (t > 5.e6)
            return safeBearing();
        s.aim = unit(at);
        if (std::abs(t - eta) < 1.e-7)
            break;
        eta = t;
    }
    V at = location(eta);
    s.closing = s.radial > 0.;
    // Closest approach along the uncorrected tangent. Use actual planetary
    // positions at the estimated encounter, not the current bearing.
    V dir = cruiseVector / speed;
    double near = eta;
    for (int n = 0; n < 3; ++n) {
        near = std::clamp(at.Dot(dir) / speed, 0., 5.e6);
        at = location(near);
    }
    s.miss = length(at - cruiseVector * near);
    s.time = near;
    return safeBearing();
}
void Game::cruise(const Control& in, double dt) {
    if (dt <= 0.)
        return;
    if (in.move || (!freeLook && (in.turn || in.tilt || in.roll || in.strafe)) || in.jump || in.lift)
        autoNav = false;
    if (!flight.valid) {
        flight.attitude = Quaternion::view(ship.yaw, ship.pitch);
        flight.valid = true;
    }
    bool portal = drive.gateTarget && !system;
    const GravityField initial(system, earth);
    double factor = Drive::rates[drive.warp];
    if (in.wait)
        factor = std::max(factor, 72.);
    if (!autoNav && (in.move || in.jump || in.lift || in.turn || in.tilt || in.roll || in.strafe) && !in.wait) {
        drive.warp = 0;
        factor = 1.;
    }
    double near = system ? 1.e20 : length(cruisePos - initial.mouth) - mouthKm;
    if (portal || near < 1.e5) {
        // Bring the pilot back to local time for the final optical approach.
        double ratio = std::max(0., near) / (std::max(1., velocity) + 360.);
        factor = std::min(factor, std::max(1., ratio * 3.));
        if (near < 2500.)
            factor = 1.;
    }
    double elapsed = dt * factor;
    // A 3600x coast in low orbit is still 3600x. Limit the angle per
    // substep rather than slowing the player's clocks near every planet.
    double step = elapsed > tick
                      ? initial.stepCap(cruisePos, cruiseVector, !autoNav && !in.move && !in.jump && !in.lift)
                      : elapsed;
    int n = 1;
    if (!autoNav && !in.move && !in.jump && !in.lift && step < elapsed) {
        n = std::clamp(int(std::ceil(elapsed / step)), 1, 48);
        elapsed = std::min(elapsed, step * n);
    } else if (elapsed > step)
        elapsed = step;
    int speedScale = drive.warp;
    cruiseSlice(in, dt / n, elapsed / n, initial);
    double amount = drive.active;
    for (int k = 1; k < n && deep() && drive.warp == speedScale; ++k) {
        cruiseSlice(in, dt / n, elapsed / n, GravityField(system, earth));
        amount += drive.active;
    }
    if (deep() && n > 1)
        drive.active = std::max(1., amount / n);
}
void Game::cruiseSlice(const Control& in, double dt, double elapsed, const GravityField& initial) {
    bool portal = drive.gateTarget && !system;
    V toward = (portal ? initial.mouth : initial.bodiesAt[focus]) - cruisePos;
    double stop = portal ? mouthKm : safeDistance(system, focus), remaining = length(toward) - stop;
    V d = forward(ship.yaw, ship.pitch);
    if (length(cruiseVector) < 1.e-8 && velocity > 0.)
        cruiseVector = d * velocity;
    V old = cruisePos;
    double before = earth;
    Drive::Leg leg;
    double boostFactor = driveFactor();
    if (autoNav) {
        d = unit(toward);
        double allowance = std::max(0., remaining);
        double nearest = 2.;
        // Find the first obscuring limb, including Saturn itself on a
        // far-side pass. Steering here is opt-in, never applied in manual.
        std::optional<EchoRoute> echo;
        if (system == 1) {
            echo.emplace(old, initial.bodiesAt[10], focus == 9 ? orbitTarget() : 0., earth);
            d = echo->direction;
            remaining = echo->remaining;
            allowance = std::max(0., remaining);
            if (echo->avoid >= 0) {
                nearest = .5;
                allowance = std::min(allowance, .5 * length(old - initial.bodiesAt[echo->avoid]));
            }
        }
        for (int j = (!system && !portal) ? -1 : 0; !echo && j < systemSize(system); ++j) {
            int i = j < 0 ? -1 : systemMember(system, j);
            if (!portal && i == focus)
                continue;
            V c = j < 0 ? initial.mouth : initial.bodiesAt[i], rel = old - c;
            double dst = length(rel),
                   r = j < 0 ? mouthKm * 1.115 : bodies[i].radiusKm * (i == 6 ? 2.78 : 1.082), f;
            if (rel.Dot(toward) > 0. || !hitSphere(old, old + toward, c, r, f) || f >= nearest)
                continue;
            nearest = f;
            V n = unit(rel), t = unit(toward - n * n.Dot(toward));
            if (length(t) < .9)
                t = unit(n.Cross(std::abs(n.y) < .9 ? V(0, 1, 0) : V(1, 0, 0)));
            if (dst > r * 2.5) {
                d = unit(c + n * (r * 1.5) + t * (r * 1.8) - old);
                allowance = dst - r * 1.9;
            } else {
                d = unit(n * std::max(.1 * r, 1.35 * r - dst) + t * (.9 * r));
                allowance = .55 * r;
            }
        }
        // Match the translating target in its own frame for final approach.
        // Far away, aim at the current waypoint. No position or velocity
        // is changed here, including when the pilot switches targets.
        V drift{};
        double arrival = std::clamp(stop * .00025, 95., 1000.);
        if (echo && focus == 9)
            arrival = 1.5;
        bool final = !portal && remaining < arrival && nearest >= 1.;
        if (!echo && nearest >= 1. && remaining < 8.e6) {
            if (portal)
                drift = saturnMouth(earth + .5) - saturnMouth(earth - .5);
            else
                drift = positionOf(focus, earth + .5) - positionOf(focus, earth - .5);
            drift *= smooth((8.e6 - remaining) / 6.e6);
        }
        // Accelerate towards the local circular tangent during approach.
        // The drive stays force-limited and the pilot can interrupt at any tick.
        const bool mars = !portal && !system && focus == 4;
        if (mars && nearest >= 1. && remaining < 5000.) {
            V outward = -unit(toward);
            V track = marsFrame(earth).y.Cross(outward);
            if (length(track) < .0001)
                track = marsFrame(earth).x.Cross(outward);
            drift += unit(track) * (sqrt(marsMu / std::max(length(toward), bodies[4].radiusKm)) *
                                    smooth((5000. - remaining) / 3600.));
        }
        const double accel = Drive::force[drive.gear] * 1.51 * boostFactor;
        double brake = 1. + allowance * .72 * accel / (lightSpeed * lightSpeed);
        double wanted = std::min(
            {.91 * lightSpeed, drive.top(), lightSpeed * sqrt(std::max(0., 1. - 1. / (brake * brake)))});
        double terminal = portal ? std::max(86., allowance * .525) : allowance * .96;
        wanted = final ? 0. : std::min(wanted, terminal);
        if (nearest < 1.)
            wanted = std::min(wanted, sqrt(.28 * allowance * accel));
        V desired = echo ? echo->course(wanted) : d * wanted + drift;
        if (echo && wanted > 0.)
            d = unit(desired);
        if (length(desired) > drive.top() && !final)
            desired = unit(desired) * drive.top();
        if (final && length(cruiseVector - drift) < (mars ? .008 : .12)) {
            drive.active = 1.;
            drive.warp = 0;
            drive.command = 0.;
            autoNav = false;
            if (focus == home(system))
                leaveCruise();
            else if (mars)
                say("已进入火星环绕轨道   /   O 变轨   L 下降   R 返航");
            else if (system == 1 && focus == 9)
                say(rings[drive.ring] < stableOrbit ? "进入不稳定轨道   /   注意径向速度"
                                                    : "已进入观测轨道   /   R 返回夜海");
            else
                say("已到达观测距离   /   M 换目标   R 返航");
            return;
        }
        // Finite thrust requires resolving the stopping manoeuvre even if
        // the selected warp could otherwise cover the whole remaining leg.
        double fast = std::max(length(cruiseVector), length(desired));
        double travel = fast * gammaOf(fast / lightSpeed);
        if (travel > .001)
            elapsed = std::min(elapsed, std::max(dt, (terminal * .96 <= wanted && nearest >= 1. ? .265 : .092) *
                                                         allowance / travel));
        V v = initial.kick(old, cruiseVector, .5 * elapsed);
        leg = Drive::approach(v, desired, accel, elapsed);
        drive.command = length(leg.v) < length(v) - 1.e-6 ? -.65 : length(leg.v - v) > 1.e-6 ? .94 : 0.;
        // Bounded gimbal slew leaves a continuous horizon when the
        // pilot takes over or turns to face a new planet.
        V bore = flight.attitude.turn({0., 0., -1.});
        V axle = bore.Cross(d);
        double separation = acos(std::clamp(bore.Dot(d), -1., 1.));
        V axis = length(axle) > 1.e-8 ? unit(axle) : flight.attitude.turn({0., 1., 0.});
        flight.attitude = Quaternion::axis(axis * std::min(separation, 1.83 * elapsed)) * flight.attitude;
        flight.attitude.normalize();
        flight.mouse = flight.omega = {};
        syncAttitude();
    } else {
        bool trim = in.lift < 0. && !in.rcs && !in.move && !in.jump;
        V reference = flight.hold == 6 || trim ? lead(&initial).aim : unit(toward);
        flight.steer(in, dt, {}, reference, freeLook);
        syncAttitude();
        d = flight.attitude.turn({0., 0., -1.});
        double a = Drive::force[drive.gear] * boostFactor;
        auto v = initial.kick(old, cruiseVector, .5 * elapsed);
        if (in.rcs) {
            // Fine translation uses the current vehicle axes, irrespective
            // of the turret and lookout cameras.
            V demand(in.strafe, in.lift, -in.move);
            if (length(demand) > 1.)
                demand = unit(demand);
            V force = flight.attitude.turn(demand) * (a * (in.sprint ? .025 : .0035));
            drive.command = length(demand) * .12;
            leg = Drive::advance(v, force, elapsed, drive.top(), false);
        } else if (in.jump || in.move < 0.) {
            double brake = in.jump ? 1. : saturate(-in.move);
            drive.command = -brake;
            leg = drive.slow(v, boostFactor * brake, elapsed, in.jump);
        } else if (trim) {
            // Hold Ctrl to cancel cross-track velocity. The endpoint has
            // the same speed, and the actuator is still force limited.
            leg = Drive::bend(v, reference, a * .41, elapsed);
            drive.command = length(leg.v - v) > .00001 ? .27 : 0.;
        } else {
            double cmd = saturate(in.move) * (in.sprint ? 1.8 : 1.);
            if (velocity >= drive.top() - 1.e-7 && cruiseVector.Dot(d) > 0.)
                cmd = 0.;
            drive.command = saturate(cmd);
            leg = Drive::advance(v, d * (a * cmd), elapsed, drive.top(), false);
        }
    }
    // Sweep in moving body frames. No close pass can step over a body
    // or over the mouth, even if a warp step covers millions of km.
    double end = before + leg.seconds;
    V next = old + leg.km;
    drive.active = elapsed / dt;
    if (system == 1) {
        double blend = patchWeight(length(old - initial.bodiesAt[10]));
        double seconds = leg.seconds * nightRatio;
        if (blend > 0.) {
            auto arc = EchoObserver(old).propagate(leg.v, leg.km, leg.seconds);
            seconds = seconds * (1. - blend) + arc.seconds * blend;
            next = mix(next, arc.p, blend);
            leg.v = mix(leg.v, arc.v, blend);
        }
        end = before + seconds;
        if (blend < 1.)
            next += (positionOf(10, end) - initial.bodiesAt[10]) * (1. - blend);
    }
    const GravityField finish(system, end);
    leg.v = finish.kick(next, leg.v, .5 * elapsed);
    int blocked = -1;
    double first = 1.;
    for (int j = 0; j < systemSize(system); ++j) {
        int i = systemMember(system, j);
        V from = initial.bodiesAt[i], to = finish.bodiesAt[i];
        double bound = bodies[i].radiusKm * (i == 6 ? 2.45 : 1.004);
        if (i == 9)
            bound = minOrbit * massKm;
        double q = 0.;
        if (length(old - from) < bound) {
            if (length(next - to) < bound) {
                next = to + unit(next - to) * bound;
                leg.v = {};
            }
        } else if (hitSphere(old - from, next - to, {}, bound, q) && q < first) {
            first = q;
            blocked = i;
        }
    }
    if (!system) {
        V a = old - initial.mouth, b = next - finish.mouth;
        double q;
        if (hitSphere(a, b, {}, mouthKm, q) && q <= first) {
            first = q;
            blocked = -2;
        }
    }
    proper += elapsed * first;
    earth = before + (end - before) * first;
    stepSatellites(elapsed * first);
    if (blocked == -2) {
        V normal = unit(mix(old, next, first) - saturnMouth(earth));
        if (length(normal) < .5)
            normal = -d;
        cruisePos = saturnMouth(earth) + normal * mouthKm;
        drive.gateTarget = false;
        drive.warp = 0;
        cruiseVector = {};
        V relative = leg.v - (saturnMouth(earth + .5) - saturnMouth(earth - .5));
        velocity = length(relative);
        cross(gate + normal * throat, velocity > .001 ? unit(relative) : -normal);
        return;
    }
    if (blocked >= 0) {
        next = mix(old, next, std::max(0., first - .0000001));
        autoNav = false;
        leg.v = {};
        drive.warp = 0;
        say("安全制动   /   天体近界");
    }
    const V centre{};
    double limit = system == 1 ? maxOrbit * massKm : system == 2 ? .21 * au : 37. * au;
    if (length(next - centre) > limit) {
        next = centre + unit(next - centre) * limit;
        leg.v = {};
        drive.warp = 0;
        autoNav = false;
        say("巡航边界   /   R 返航");
    }
    cruiseVector = leg.v;
    velocity = length(cruiseVector);
    cruisePos = next;
}
} // namespace tide
