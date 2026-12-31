#pragma once
#include "Basis.h"
#include "Geography.h"
#include "Orbit.h"
#include "Drive.h"
#include "Crawler.h"
#include "Bodywork.h"
#include "Fleet.h"
#include "FieldKit.h"
#include "Rain.h"
#include "Echo.h"
#include "Throat.h"
#include "Quad.h"
#include "Ascent.h"
#include "Lunar.h"
#include "Lander.h"
#include "Entry.h"
#include "Relay.h"
#include "Patrol.h"
#include "Workshop.h"
#include "Ripples.h"
#include "Marine.h"
#include "Snow.h"
#include <memory>
#include <atomic>

namespace tide {
// Metres on the ground, kilometres in local flight, parsecs on the map.
// Never add a metre-sized displacement to the galactic position on the GPU.
inline const V origin[3] = {{0, 0, 0}, {-3.68, 6.35, 2.1}, {-.472264, -.361451, -1.151219}}; // HYG 70666
inline const V redDwarf = unit(V(.21, .14, 1.));
inline V lightSource(int id) {
    return id == 2 ? redDwarf : id == 1 ? unit(V(-.19, .39, 1)) : unit(V(-.54, .31, -1));
}
inline const V gate(0, 675. * std::cos(.67) - 550., -675. * std::sin(.67));
inline const V core(0, -550, 0);
constexpr double radius = 550., throat = 44., landingRange = 9., orbitEntry = 60.;
constexpr double au = 149597870.7, scanTime = 18.;
// Solar-system portal follows Saturn, with its own inclined circular
// station orbit outside the main rings. Distances in kilometres.
constexpr double mouthKm = throat * 6371. / radius;
V saturnMouth(double seconds);
constexpr int central(int system) {
    return !system ? 0 : system == 1 ? 9 : 11;
}
constexpr int home(int system) {
    if (system == moonGravity)
        return 13;
    if (system == marsGravity)
        return 4;
    return !system ? 3 : central(system) + 1;
}
struct Celestial {
    const char* name;
    double radiusKm, periodDays;
};
constexpr int moonId = 13;
constexpr int systemSize(int s) {
    return s ? 2 : 10;
}
constexpr int systemMember(int s, int index) {
    return !s && index == 9 ? moonId : central(s) + index;
}
constexpr bool inSystem(int s, int id) {
    return s ? id == central(s) || id == home(s) : (id >= 0 && id <= 8) || id == moonId;
}
extern const Celestial bodies[14];
constexpr double lunaFraction = 4902.800118 / (398600.435507 + 4902.800118);
void loadLunarStates(const std::filesystem::path& data);
// Ephemeris day zero is 2040-01-01 12:00 TDB. The mission starts the
// following afternoon at the harbour, 2040-01-02 07:30 TDB.
constexpr double epochOffset = 19.5 * 3600.;
constexpr double gridAngle = 101. * pi / 180.; // local grid axes relative to east and south
struct EarthFrame {
    V x, y, z;              // port (or valley) local axes in the J2000 ecliptic
    V meridian, pole, west; // Earth-fixed texture basis, +Z west
    V local(V p) const { return {x.Dot(p), y.Dot(p), z.Dot(p)}; }
    V global(V p) const { return x * p.x + y * p.y + z * p.z; }
    V geographic(V p) const { return {meridian.Dot(p), pole.Dot(p), -west.Dot(p)}; }
};
EarthFrame earthFrame(double elapsed, Geo place, double heading);
EarthFrame earthFrame(double elapsed, bool alpine = false);
V catalogueRay(V ecliptic);
// Tangent frame at the survey meridian. The two extra-solar landings
// face their primary throughout each orbit (synchronous spin in this model).
// x/y/z map local directions into the same axes used by interplanetary flight.
struct RemoteFrame {
    V x, y, z;
    V global(V d) const { return x * d.x + y * d.y + z * d.z; }
    V local(V d) const { return {x.Dot(d), y.Dot(d), z.Dot(d)}; }
};
RemoteFrame remoteFrame(int system, double earth);
RemoteFrame surveyTangent(Geo location);
V moonOffset(double earth);
V positionOf(int body, double earth, double addAnomaly = 0.);
double gammaOf(double beta);
double doppler(double beta, double cameraCosine);
V sourceRay(V observed, V beta);
struct RayCone {
    V axis;
    double cosine;
};
RayCone observedCone(V source, double cosine, V beta);
inline const V landing(0, orbitEntry, 0);
inline const V fabricator(-5.5, 0, -7.);
inline const V pads[3] = {{-0.5, 0, -32}, {0, 0, -12}, {0, 0, -12}};
inline const V launchDeck(-78., 4., -54.);
inline const V beacon(-3, 0, 12);
inline const V lookout(-19., 0., -13.);
inline const V initial(0, 0, 16);
inline const V blackHole = lightSource(1);
constexpr double spacing = 2.;
constexpr int terrainN = 257;
double groundHeight(double x, double z);
double surfaceHeight(int site, double x, double z);
struct Tide {
    double height, amplitude, until, centre, speed, period, range;
    double phaseDistance(double x, double z) const;
    double level(double x, double z) const;
};
constexpr double breakerInterval = 92.;
Tide tideAt(double local);
double nextBreaker(double local);
V surveySite(int index);

struct Body {
    V center, half;
};
struct DeckPlate {
    // Screen-space projection of the three instrument bays at the down stop.
    static constexpr double width = 1048., height = 364., pitch = .451;
    static double center(double h) { return h * .62; }
    static double top(double h) { return center(h) - height * .5; }
    static double leverPower(double y, double h) { return saturate((top(h) + 270. - y) / 182.); }
};
struct Control {
    double move = 0, strafe = 0, lift = 0, turn = 0, tilt = 0;
    bool sprint = false, jump = false, wait = false;
    double roll = 0;
    bool rcs = false;
    double brake = 0., collective = -1.;
    // Human input uses the direct pedal map. Route controllers request
    // a calibrated force instead, irrespective of the driver's preference.
    bool direct = false;
    bool lowRange = false;
    bool handbrake = false;
    int indicator = 0;
    bool bodyAxes = false; // pilot/joystick axes rotate with the rocket
    V subject{}; // relative sight vector for automatic aerial photography (zero releases)
};
enum class Mode { Foot, Car, Drone, Ship, Skiff };
enum class Phase { Ground, Climbing, Space, Descending, Transit, Cruise, Ascent, Entry, Lander, Vertical };
enum class Target { Node, Station, Ship, Beacon, Gate, Land, Survey, Part, Ferry, Skiff, None };
struct Goal {
    Target type;
    V pos;
    const char* name;
    int id = -1;
};
enum class Command {
    Use,
    Drone,
    Car,
    Pilot,
    Build,
    BoostBuild,
    Recall,
    Alternate,
    Battery,
    Satellite,
    Peaks,
    Drive,
    TideWait,
    Collect,
    Reclaim
};
struct Pilot {
    V pos;
    double yaw = 0, pitch = 0;
};
// West and east stops share one single-track harbour span. One analytic
// schedule drives the train, contact checks and both directions of wheel spin.
struct RailLine {
    double x = 0., speed = 0.;
    static RailLine at(double seconds);
    bool occupied(V v, double clearance) const {
        return v.y > 8.22 && v.y < 12.82 && std::abs(v.z + 81.) < 1.49 + clearance &&
               std::abs(v.x - x) < 29.73 + clearance;
    }
};
struct ServiceRoute;
struct Traffic {
    struct Vehicle {
        double arcLength = 0., speed = 0., accel = 0.;
        double shift(double dt) const {
            if (accel < 0. && speed + accel * dt < 0.)
                dt = -speed / accel;
            return dt * (speed + .5 * dt * accel);
        }
    };
    static constexpr int count = 24;
    static constexpr double period = .1;
    std::array<Vehicle, count> cars;
    double accumulator = 0.;
    Fleet fleet;
    // Bitsets retain the stable ordinal of adjacent traffic after a transfer.
    uint32_t withdrawn = 0;
    Traffic();
    MotorID key(int index) const;
    bool available(int index) const {
        if (index < count)
            return !(withdrawn & (1u << index));
        return index >= localEnd() || !(routes[circuit(index)].withdrawn & (1u << ordinal(index)));
    }
    StreetMotor vehicle(int index) const;
    void excludeClaimed();
    int leader(int index) const;
    void update(double dt, V walker, V remote, V remoteVel = {}, double yaw = 0., V walkerVel = {},
                bool enteringLane = false);
    // Delivery circuits around the observer share steering, gaps and impact response.
    // A distant district has no agents and consumes no simulation steps.
    struct Lane {
        uint32_t circuit = 0, withdrawn = 0;
        V p{}, u{}, v{};
        double x = 0., z = 0., yaw = 0., phase = 0.;
        static constexpr int normalCars = 3, capacity = 15;
        int first = 0, active = normalCars;
        struct Crossing {
            double s;
            bool alongX;
        };
        std::array<Crossing, 16> stops{};
        int intersections = 0;
        double clock = 0.;
        double signalGap(double s, double v) const;
        std::array<Vehicle, capacity> cars{};
        double lap() const;
        double arc(double d) const;
        double nextTurn(double d) const;
        bool neighbourhood = false;
        struct Bed {
            double level, pitch;
        };
        std::array<Bed, normalCars> bed{};
        Pilot plan(double d) const;
        Pilot pose(double d) const;
        Pilot frame(int car, double dt) const;
        void seat(int car);
    };
    // At most three additional pairs of local circuits feed an avenue.
    // The broad phase assigns one bit to a circuit, then tests only
    // its contiguous group of vehicles close to the swept rectangle.
    static constexpr int localLimit = 8, routeLimit = localLimit + 6;
    std::array<Lane, routeLimit> routes{};
    V seen{1.e9, 0., 1.e9};
    uint32_t settlement = 0;
    int used = 0;
    double localStep = 0.;
    // A few open-road services cross the boundary of the active district.
    // Routes are immutable and can be shared by a copied simulation state.
    static constexpr int highwayLimit = 22;
    static constexpr int localCars = localLimit * Lane::normalCars + 6 * Lane::capacity;
    static constexpr int capacity = count + localCars + highwayLimit;
    std::array<uint8_t, localCars> membership{};
    int circuit(int i) const { return membership[i - count]; }
    int ordinal(int i) const { return i - routes[circuit(i)].first; }
    struct Motor {
        Vehicle motion;
        std::shared_ptr<const ServiceRoute> path;
        Pilot station;
        uint32_t token = 0;
        double distance(double dt) const { return motion.arcLength + motion.shift(dt); }
    };
    std::array<Motor, highwayLimit> motors{};
    int cruising = 0;
    std::array<std::shared_ptr<const ServiceRoute>, 2> services{};
    V serviceCentre{1.e9, 0., 1.e9};
    int supply = 0;
    double roadStep = 0.;
    int localEnd() const { return used ? routes[used - 1].first + routes[used - 1].active : count; }
    int total() const { return localEnd() + cruising; }
    uint32_t identity(int i) const {
        if (i < count)
            return i;
        if (i >= localEnd())
            return motors[i - localEnd()].token;
        auto& loop = routes[circuit(i)];
        return loop.circuit * unsigned(loop.active) + unsigned(i - loop.first);
    }
    void neighbourhood(double dt, double epoch, V eye, V walker, V remote, V velocity, double yaw, V walkerVel);
    double speed(int i) const;
    double travel(int i) const;
    double steer(int i) const;
    bool braking(int i) const;
    Pilot pose(int i) const;
    Pilot along(int i, double s) const;
    double clearView(V pivot, double yaw, double pitch, double reach) const;
    // Harbour broad phase reads a 12 m cell. Other towns test only nearby street edges.
    double contact(V& p, double yaw, double width, double depth, double height, double mass, V& velocity,
                   double* spin = nullptr, Bodywork* panels = nullptr);
    void save(std::ostream& f) const;
    bool load(std::istream& f);

  private:
    static constexpr int columns = 13, rows = 21;
    std::array<uint32_t, columns * rows> field{};
    void refresh();
    bool deliveries(V eye, double epoch, V walker, V remote);
    void intercity(double dt, double epoch, V eye, V walker, V remote, V velocity, double yaw, V walkerVel);
};
struct Sea;
struct Game {
    Game();
    Relay relay;
    bool atYard() const {
        return phase == Phase::Ground && mode == Mode::Foot && !site() && !ski.on &&
               flat(body.pos, {3., 0., -12.}) < 90. && !factory;
    }
    Workshop work;
    Neighbours nearby;
    Immersion swim;
    WaterFrame water;
    Ripples ripples;
    mutable SeaTraffic boats;
    const SeaTraffic& ferries() const;
    const ShuttleBoat* nearFerry(V p) const;
    void boardFerry();
    void waterTrial();
    void boardSkiff(int station);
    void leaveSkiff(bool soaked = false);
    void rideSkiff();
    const Piece* helmPod() const { return work.find(work.skipper); }
    bool sailing() const { return mode == Mode::Skiff; }
    void moveDeck(double dt);
    Pilot roadCar{{14, 0, 11}};
    V streetSpeed{};
    Quad quad;
    void flyQuad(const Control&, double dt);
    void quadMode(bool recover);
    bool quadTouchdown() const;
    bool chargingQuad() const;
    void switchMotors();
    void changeQuad(int delta);
    bool canBuild(bool upgrade = false) const {
        return stage < 5 && work.store.can(plans[stage].bill(upgrade));
    }
    const Piece* closestPart(bool rootsOnly = false, bool roversOnly = false, double distance = 5.) const;
    const char* prepare(const Order&, Piece& out, std::vector<Piece>* draft = nullptr) const;
    bool print(const Order&);
    bool dismantle(int piece);
    bool relocate(int piece, const Order& order);
    // Positions are local to the craft's visual centre. Rebuild the rack
    // on an assembly or airframe change, never as part of the render loop.
    struct Rack {
        V deck{0., 1.5345, .954};
        bool loaded = false, inside = false, dorsal = false;
    } rack;
    Rack rackFor(const std::vector<Piece>& parts) const;
    void placeRig(std::vector<Piece>& parts, const Rack& r) const;
    double hullYaw() const { return onRock() ? luna.heading : system ? approach.yaw : 0.; }
    bool hullBlocks(V v, double margin) const;
    void attach();
    void collect();
    std::vector<int> inspectable() const;
    Part inspect(int id) const;
    bool reclaim(int id);
    bool canRefit() const;
    Matter shipBill(const Loadout& choice) const;
    bool refit(const Loadout& choice);
    void groundForces(const Control&, double dt);
    void cargoForces(const Sea&, const Control&, double dt, V start, bool waiting);
    double waterAt(V p) const;
    V localLight() const;
    double panelFlux(const Piece&, V light) const;
    double immersed() const;
    bool clearSurface(V v, V from, Mode mode) const;
    void moveSurface(V& p, V diff, Mode type);
    Orbit flight;
    Ascent launch;
    Entry descent;
    Lander luna;
    bool moonBeacon = true;
    double lunarCabin() const { return flight.kit.body().span.y * .5 + .04; }
    bool landingRock() const { return phase == Phase::Lander; }
    bool lowFlight() const { return phase == Phase::Vertical; }
    bool onThrusters() const { return landingRock() || lowFlight(); }
    // Non-lunar powered flight in the local surface frame, SI units.
    // The moon and low-altitude modes share the same four-axis cockpit.
    struct Approach {
        V parking = pads[1];
        double yaw = 0.;
        bool requested = false, wet = false, unstable = false, occupied = false;
        double stop = 0.;
        bool unsafe() const { return wet || unstable || occupied; }
    } approach;
    // Local SI frame, only active once a wave reaches the landed ship.
    // parking is the mass centre projected down by lunarCabin() metres.
    struct HullMotion {
        Quaternion pose{};
        V velocity{}, spin{};
        double quiet = 0., wet = 0.;
        bool free = false;
        V up() const { return pose.turn({0., 1., 0.}); }
        bool tipped() const { return free && up().y < .3; }
    } wash;
    bool touchdownHold = false;
    bool recoverShore();
    // Only installed in a detached preview. A cancelled wait is discarded.
    std::shared_ptr<const std::atomic_bool> tideAbort;
    void passBreakers(double elapsed);
    void requestApproach();
    void startVertical(bool rising);
    void stepVertical(const Control&, double dt);
    void verticalCommand(Command);
    void syncVertical();
    void finishVertical();
    V landingGround(V p, double yaw, double& grade, bool& unstable) const;
    void parkVertical();
    bool onRock() const { return landingRock() || luna.landed; }
    bool onMoon() const { return onRock() && !luna.mars; }
    bool landingMoon() const { return landingRock() && !luna.mars; }
    bool onMars() const { return onRock() && luna.mars; }
    bool nearMars() const { return flight.martian || onMars(); }
    void moonTrial(double altitude = 100.);
    void moonPractice(int preset);
    void marsPractice(int preset);
    void parkRock();
    bool descendRock();
    bool exitLander();
    void syncLander();
    void approachRock(const Control&, double dt);
    void exploreRock(const Control&, double dt);
    void boardRock(Command);
    void landerControl(Lander::Program);
    void retryTouchdown();
    V earthPad = pads[0];
    V pad() const { return onRock() ? V{} : system ? approach.parking : earthPad; }
    bool outpost() const { return !onRock() && !system && flat(earthPad, pads[0]) > 1.; }
    bool entering() const { return phase == Phase::Entry; }
    void planReturn();
    void startEntry(KeplerState);
    struct AirAxes {
        V up, pole, wind;
    };
    AirAxes airAxes() const;
    void syncEntry();
    void stepEntry(const Control&, double dt);
    void touchDown();
    Entry::Result advanceEntry(const Control&, double dt);
    void returnPad();
    bool powered() const { return phase == Phase::Ascent; }
    bool padStack() const { return powered() && tracking() && launch.altitude() <= .08; }
    bool external = false;
    // Focus is transient. The flight computer and simulation keep running.
    bool lookDown = false;
    bool hasDeck() const {
        return mode == Mode::Ship &&
               (onThrusters() || powered() || entering() || phase == Phase::Space || deep());
    }
    bool atPanel() const { return lookDown && hasDeck() && !external && !freeLook; }
    double engineSetting() const {
        if (onThrusters())
            return luna.nozzle;
        if (powered())
            return launch.throttle;
        if (entering())
            return descent.throttle;
        if (deep())
            return std::max(0., drive.command);
        if (transit())
            return pathPhase();
        if (phase == Phase::Space) {
            auto& route = flight.plan;
            bool firing = route.armed && route.continuous && route.program[0].wait <= 1.e-9;
            return firing ? 1. : flight.throttle;
        }
        return saturate(std::abs(velocity) / (boost ? 110. : 72.));
    }
    bool tracking() const {
        return external && !freeLook &&
               (onThrusters() || powered() || entering() || phase == Phase::Space || deep());
    }
    struct Tracking {
        V x, y, z;
        double distance, offset, rise;
        V focus{};
    };
    Tracking trackingView() const;
    double panShip = 0., tiltShip = 0., zoomShip = 1., released = 0.;
    Quaternion vessel() const {
        return deep() && !flight.valid ? Quaternion::view(ship.yaw, ship.pitch) : flight.attitude;
    }
    int selectedRange() const { return launch.rangeId ? launch.rangeId : 1; }
    double rangeTime(int index) const;
    bool chooseRange(int index);
    void moveStack(int index);
    void startLaunch(bool guided = false);
    void syncLaunch();
    void stepLaunch(const Control&, double dt);
    void fireStage();
    void releaseStage();
    V cruiseVector{};
    bool toEarth() const {
        return phase == Phase::Space && !system && flight.returning && flight.transferWarp > 0.;
    }
    bool toMoon() const {
        return phase == Phase::Space && !system && !flight.lunar && !flight.returning &&
               flight.transferWarp > 0.;
    }
    V aimingPoint() const {
        if (toEarth() || flight.martian)
            return core;
        if (toMoon())
            return core + lunarState(earth, flight.epoch).r / orbitalScale(0);
        if (flight.lunar)
            return toGate ? core : core + lunarState(earth, flight.epoch).r / orbitalScale(0);
        return toGate
                   ? (!system
                          ? core + earthFrame(parkingEpoch()).local(saturnMouth(earth) - positionOf(3, earth)) /
                                       orbitalScale(0)
                          : gate)
                   : landing;
    }
    int attractor() const { return flight.martian ? marsGravity : flight.lunar ? moonGravity : system; }
    // The Earth-Moon patch uses a shared scene centred on Earth. The
    // independent Mars scene is aligned with the J2000 ecliptic axes.
    double orbitScale() const { return orbitalScale(flight.martian ? marsGravity : system); }
    // The lunar instrument reference is the instantaneous plane of
    // the Moon's orbit, transformed into the ship's parking coordinates.
    V orbitPole() const {
        if (flight.martian)
            return marsFrame(earth).y;
        if (flight.lunar) {
            auto s = lunarState(earth, parkingEpoch());
            return unit(s.r.Cross(s.v));
        }
        return system ? V(-1., 0., 0.) : unit(powered() ? launch.port().spin : groundSpin());
    }
    double tiltToPrimary(V normal) const { return acos(std::clamp(normal.Dot(orbitPole()), -1., 1.)); }
    KeplerState orbitState(double time = -1.) const;
    double limitPatch(double elapsed) const;
    void changePrimary(KeplerState p, KeplerState moon, bool inMoon);
    bool applyPatch(KeplerState p);
    void setParking(bool backwards = false);
    void syncAttitude();
    void setGuidance(bool enable);
    bool armPlan(bool continuous = true);
    double slewBurn(const Control&, double dt);
    void executeBurn(KeplerState&, double dt);
    double orbitalDelta(const Control&, double dt);
    void coast(const Control&, double dt);
    void manualAttitude(const Control&, double dt);
    bool orbitContact(V prev, V q, bool managed);
    EarthFrame flightFrame() const {
        if (flight.martian)
            return {{1., 0., 0.}, {0., 1., 0.}, {0., 0., 1.}, {}, {}, {}};
        if (powered())
            return earthFrame(parkingEpoch(), launch.port().place, launch.port().north);
        return earthFrame(parkingEpoch());
    }
    double parkingEpoch() const {
        return (phase == Phase::Space || powered() || entering()) && flight.valid ? flight.epoch : earth;
    }
    V course() const {
        if (deep() && length(cruiseVector) > .000001)
            return unit(cruiseVector);
        if (phase == Phase::Space && flight.valid)
            return unit(flight.velocity);
        return forward(ship.yaw, ship.pitch);
    }
    Traffic traffic;
    Patrol patrol;
    // Satellite ages are local mission seconds. -1 means still stowed.
    // Only the current close release needs an inertial bus. Once out of
    // visual range the coverage clock alone represents its survey.
    struct SurveyDrop {
        int primary = 0;
        bool bay = false, orbital = false;
        double age = -1.;
        V mount{};
        Quaternion frame{};
        KeplerState seed{};
        bool interlock() const { return bay && age < 1.78; }
    } drop;
    bool dropView = false;
    void sendSurvey(int primary);
    void releaseSurvey();
    void stepHatch(double dt);
    bool surveyPosition(V& relative) const;
    double lunarSurvey = -1., marsSurvey = -1.;
    std::array<double, 3> satellites{scanTime, -1., -1.};
    V entryNormal{0, 0, 1}, cruisePos{0, 0, 0};
    double entryYaw = 0, entryPitch = 0, entrySpeed = 0;
    bool alpine = false;
    // Transient camera offsets in the accelerating ship's orthonormal frame.
    // Looking out a side or aft window never alters the vessel's velocity.
    bool freeLook = false;
    // Transient inertial optical axis. Never forms part of guidance or the save state.
    int sightIndex = -1;
    V sightTarget{};
    std::string sightLabel;
    V catalogueAxis(V measured) const;
    V observedAxis(V sidereal) const;
    void pointScope(V eq, const std::string& label);
    void nextField(int step);
    void centreShadow();
    RayCone shadowCone() const;
    double skyShift(V measured) const;
    std::pair<double, double> sightAngles() const;
    double gazeYaw = 0, gazePitch = 0, magnification = 1.;
    void magnify(double turns) {
        if (freeLook)
            magnification = std::clamp(magnification * exp(.159 * turns), 1., 6.);
    }
    void observe(bool enable, bool aft = false) {
        freeLook = enable && (phase == Phase::Space || deep());
        sightIndex = -1;
        sightLabel.clear();
        gazeYaw = freeLook && aft ? pi : 0.;
        gazePitch = 0.;
        magnification = 1.;
    }
    int focus = 0;
    // A planet keeps orbiting while the player is travelling elsewhere.
    double nightTime() const { return earth / nightRatio; }
    Tide ocean() const { return tideAt(nightTime()); }
    int site() const { return onRock() ? 4 : alpine ? 3 : system; }
    bool streaming() const { return site() == 0 || site() == 2 || site() == 3; }
    int surveyBody() const { return onRock() ? (luna.mars ? marsGravity : moonGravity) : attractor(); }
    double surveyClock(int primary) const {
        return primary == marsGravity ? marsSurvey : primary == moonGravity ? lunarSurvey : satellites[primary];
    }
    bool mapped() const { return surveyClock(surveyBody()) >= scanTime; }
    bool transit() const { return phase == Phase::Transit; }
    bool deep() const { return phase == Phase::Cruise; }
    Passage passage;
    double pathPhase() const { return transit() ? passage.phase() : 0.; }
    double vibration() const { return sin(pi * pathPhase()) * (.82 + .18 * saturate(passage.load * .041)); }
    double beta() const { return orbit() && !transit() ? velocity / lightSpeed : 0.; }
    double floorAt(V p) const;
    void stepSatellites(double dt, bool chart = false);
    void waitOnShore(double localSeconds);
    bool targetBody(int id);
    void cruise(const Control& in, double dt);
    void cruiseSlice(const Control&, double dt, double elapsed, const struct GravityField&);
    V positionKm() const;
    Drive drive;
    Drive::Sight lead(const GravityField* snapshot = nullptr) const;
    double driveFactor() const;
    double orbitTarget() const { return massKm * rings[drive.ring]; }
    void chooseRing(int step);
    V cruiseGoal() const { return drive.gateTarget && !system ? saturnMouth(earth) : positionOf(focus, earth); }
    const char* cruiseName() const { return drive.gateTarget && !system ? "土星虫洞" : bodies[focus].name; }
    void pursueGate(bool assisted);
    void startCruise();
    struct LocalOrbit {
        enum Status { Ready, Far, AboveLimit, Low };
        Status status = Far;
        int primary = 0;
        KeplerState p{};
        double altitude = 0.;
    };
    LocalOrbit localOrbit() const;
    bool resumeOrbit();
    void leaveCruise();
    void through(double dt, const Control& in = {});
    void enterPeaks();
    void switchValley();
    Pilot valleyCar{{6., 0., -3.}, pi, 0.};
    V valleyDrift;
    SkiState ski;
    SnowField snowField;
    bool powder(V p) const;
    void changeSkis(bool lift = false, int route = 0);
    void stepSki(const Control& in, double dt, double floor);
    void snowStep(V start, V startCar, double dt);
    Geo mapGeo(V p) const {
        if (alpine)
            return geography(valleyOrigin() + p);
        if (system == 2) {
            double r = bodies[home(system)].radiusKm * 1000.;
            return {wrap(p.x / r), std::clamp(-p.z / r, -.5 * pi, .5 * pi)};
        }
        return system ? Geo{0., 0.} : geography(p);
    }
    V mapPoint(Geo p) const {
        if (alpine)
            return groundPoint(p) - valleyOrigin();
        if (system == 2)
            return V(p.lon, 0., -p.lat) * (bodies[home(system)].radiusKm * 1000.);
        return system ? V{} : groundPoint(p);
    }
    Geo location() const {
        if (powered())
            return launch.port().place;
        if (onRock())
            return moonGeo(landingRock()
                               ? luna.radar.normal
                               : MoonGround(luna.anchor, luna.mars).normal(active().pos.x, active().pos.z));
        return mapGeo(phase == Phase::Ground ? active().pos : (entering() || lowFlight()) ? ship.pos : initial);
    }
    Geo skyLocation() const {
        if (phase == Phase::Ground || lowFlight())
            return location();
        if (phase == Phase::Climbing || phase == Phase::Descending) {
            // The short transfer joins the fixed parking view. Keep the
            // launch site's tangent until clear of the local heightfield.
            Geo p = mapGeo(ship.pos);
            double k = 1. - smooth((ship.pos.y - pad().y - 120.) / 4440.);
            return {p.lon * k, p.lat * k};
        }
        return {0., 0.};
    }
    bool expedition(Geo site);
    int64_t lastDelivery = 0;
    int pendingCells() const { return int(std::clamp<int64_t>(int64_t(earth / 3600.) - lastDelivery, 0, 4)); }
    int system = 0, route = 1, survey = 0, stage = 0, trips = 0;
    uint32_t taken = 0;
    bool sampled = false, returned = false, boost = false, autoNav = false, toGate = true, factory = false;
    double earth = 0, proper = 0, charge = 100, droneCharge = 100;
    double duration = 0, velocity = 0, bob = 0, vertical = 0, toastTime = 0, flash = 0, scanned = 0;
    Mode mode = Mode::Foot;
    Phase phase = Phase::Ground;
    Pilot body{initial, -.35, .046}, car{{14, 0, 11}}, drone{}, ship{};
    std::string message;
    std::vector<Body> blocks;
    const Pilot& active() const;
    Pilot& active();
    void say(const char* s);
    Goal goal() const;
    Goal interact() const;
    void command(Command c);
    bool selectRoute(int id, bool trial = false);
    int destination() const { return system == 0 ? route : 0; }
    void step(const Control& in, double dt = tick);
    void look(double dx, double dy);
    void moveGround(V diff);
    void fly(const Control& in, double dt);
    void dock();
    void board();
    void cross(V at, V heading);
    double ratio() const;
    bool orbit() const { return phase == Phase::Space || deep() || transit(); }
    V eye() const;
    // A live car and quad share one viewpoint. The link and both
    // controllers are transient. A save always restores manual driving.
    enum class Wing { Off, Launch, Tracking, Free };
    Wing wing = Wing::Off;
    bool paired() const { return wing != Wing::Off && roadSeat() && phase == Phase::Ground; }
    bool airborneCamera() const { return paired() && wing != Wing::Launch; }
    bool flyingCamera() const { return airborneCamera() && wing == Wing::Free; }
    void recallCamera() {
        if (wing == Wing::Off)
            return;
        wing = Wing::Off;
        // A scan strip must never fuse the two different instruments,
        // including on a radio dropout or a depleted flight battery.
        if (kit.path)
            kit.close();
        quad.live = quad.stopped = false;
        quad.blend = 0.;
    }
    bool thirdPerson = false;
    FieldKit kit;
    Rain rain;
    // As with the wiper stalk, always start a restored session on Auto.
    enum class Lamps { Adaptive, Dipped, Main, Marker };
    Lamps lamps = Lamps::Adaptive;
    void cycleLamps() {
        lamps = Lamps((int(lamps) + 1) % 4);
        constexpr const char* names[]{"车灯    自动", "车灯    近光", "车灯    远光", "车灯    示宽灯"};
        say(names[int(lamps)]);
    }

    bool rainZone() const { return phase == Phase::Ground && !site(); }
    bool fieldView() const { return phase == Phase::Ground && mode != Mode::Ship && !factory; }
    bool sensing() const { return kit.mode != FieldKit::Off && fieldView(); }
    bool freeDrive = false; // Independent of progression and craft mass.
    bool touring = false;   // Only exercises, never set by a save or campaign.
    double distanceFactor = 1., panSurface = 0., tiltSurface = 0., gait = 0., helm = 0., steering = 0.;
    // These road bodies share one wheelbase, drivetrain and collision frame.
    static constexpr int coachCount = 9;
    int coach = 0;
    std::array<Bodywork, coachCount> panels{};
    // The render thread publishes the small list of on-screen bays. Moving
    // vehicles are resolved against the live simulation again at transfer.
    bool canTransfer() const;
    MotorTarget aimVehicle(const std::vector<StreetMotor>& bays, V eye, V ray, const V* sample = nullptr) const;
    std::vector<MotorTarget> streetTargets(const std::vector<StreetMotor>& bays, V eye) const;
    bool takeWheel(const MotorTarget&);
    void switchSeat(bool wantCar, bool leaving, const Piece* rover);
    void leaveVehicle();
    void settleVehicles(double dt);
    MotorSkin roadSkin() const {
        auto s = traffic.fleet.current;
        s.model = coach;
        return s;
    }
    void repairCoach();
    // Select the physical platform in free exploration. Does not unlock or
    // debit a blueprint. Empty on success, otherwise keep the old vehicle.
    static constexpr int garageCount = MotorSkin::Count + Quad::Count;
    using Setups = std::array<RideSetup, garageCount>;
    Setups setups{};
    const char* chooseRide(int type, V colour = {});
    bool canBrowseGarage() const {
        return fieldView() && !onRock() && (!site() || alpine) && !sailing() && !work.pilot;
    }
    bool hatchOpen = false;
    double hatch = 0.;
    bool hatchAvailable() const {
        return stage == 5 && flight.kit.orbiter() && !rack.dorsal &&
               (phase == Phase::Space || (phase == Phase::Ground && mode == Mode::Foot));
    }
    const char* coachName() const;
    V driverEye() const;
    bool roadSeat() const { return mode == Mode::Car && !work.pilot && !system && !onRock(); }
    bool cycling() const { return !work.pilot && !luna.landed && traffic.fleet.current.bicycle(); }
    void changeCoach(int delta);
    double wheelAngle = 0., wheelSpin = 0., turnRate = 0., lateralG = 0., longG = 0., roadPitch = 0.,
           roadBank = 0.;
    // For each axle, left followed by right. Front pair, rear pair,
    // then the fixed centre pair on the six-wheel exploration vehicle.
    struct RunningGear {
        // Axle geometry also drives the shadows, suspension and tracks.
        double halfBase, halfTrack, radius, middleTrack, middleZ;
        V hub(int i) const {
            return {(i & 1 ? 1. : -1.) * (i < 4 ? halfTrack : middleTrack), radius,
                    i < 2   ? -halfBase
                    : i < 4 ? halfBase
                            : middleZ};
        }
    };
    static constexpr RunningGear gearFor(bool lunar, bool printed) {
        return lunar     ? RunningGear{1.23, 1.23036, .276797, 1.23036, 0.}
               : printed ? RunningGear{.904, .849934, .210136, .947592, .044}
                         : RunningGear{1.395, .839, .344, .839, 0.};
    }
    static RunningGear roadGear(const MotorSkin& skin) {
        if (skin.bicycle())
            return {.56, 0., .351, 0., 0.};
        if (skin.bus())
            return {3.08, 1.02, .51, 0., 0.};
        if (skin.plant())
            return {1.49, Crawler::gauge, .352, 0., 0.};
        return gearFor(false, false);
    }
    RunningGear runningGear() const {
        return !luna.landed && !work.pilot ? roadGear(traffic.fleet.current)
                                           : gearFor(luna.landed, work.pilot != 0);
    }
    struct Tyre {
        double rub = 0.;
        double surface = 0., spin = 0., steer = 0., compression = 0., normal = 0., slip = 0.;
    };
    struct RoadMotion {
        Indicators signals;
        // Transient hand controls. Neither a held key nor old tyre marks
        // should reappear when a saved session resumes.
        bool handbrake = false, drifting = false, paved = false;
        std::array<Tyre, 6> tyres{};
        bool initialized = false, assist = true, pedalBrake = false;
        double intervention = 0., sliding = 0., skid = 0., shock = 0.;
        double crank = 0.;
        double drive = 0., lateral = 0., accel = 0., jerk = 0., heave = 0., heaveRate = 0., pitch = 0.,
               pitchRate = 0., roll = 0., rollRate = 0., tireSlip = 0.;
    } motion;
    bool brakeLights() const {
        return motion.pedalBrake ||
               (std::abs(velocity) > .16 && motion.drive * std::copysign(1., velocity) < -1.28);
    }
    void driveGround(Pilot&, const Control&, double wet, double power, double dt);
    bool following() const { return thirdPerson && phase == Phase::Ground; }
    Pilot observer() const;
    bool save(const std::filesystem::path& path, bool verify = false) const;
    void setFreeDrive(bool enabled);
    bool load(const std::filesystem::path& path);
};
bool hitSphere(V a, V b, V center, double r, double& t);
inline bool inside(const Body& b, V p, double d) {
    return std::abs(b.center.x - p.x) < b.half.x + d && std::abs(b.center.z - p.z) < b.half.z + d;
}
struct Star {
    float x, y, z, absmag, ci;
    uint32_t id;
};
static_assert(sizeof(Star) == 24);
struct Named {
    unsigned index;
    std::string name;
};
struct Catalog {
    std::vector<Star> stars;
    std::vector<Named> names;
    // A separate packed lookup avoids expanding render-side star records.
    std::vector<uint16_t> spectrum;
    std::vector<std::array<char, 16>> types;
    bool hasColor(size_t i) const { return i < spectrum.size() && !(spectrum[i] & 0x8000); }
    const char* spectralClass(size_t i) const {
        unsigned k = i < spectrum.size() ? (spectrum[i] & 0x7fff) : 0;
        return k && k < types.size() ? types[k].data() : "";
    }
    double colorTemperature(size_t i) const;
    void read(const std::filesystem::path& data);
    int lookup(std::string query) const;
    static const char* localName(const std::string& name);
};
} // namespace tide
