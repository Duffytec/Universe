#pragma once
#include "Basis.h"
namespace tide {
struct Game;
// All practice scenes use an ordinary, independent game state. These are
// starting conditions only. The next control sample belongs to the pilot.
enum class Exercise {
    Drive,
    Quad,
    Ski,
    Skiff,
    Print,
    Launch,
    Orbit,
    Entry,
    Descent,
    Rover,
    Saturn,
    Passage,
    Hole,
    Approach,
    Swell,
    Causeway,
    Channel,
    Gorge,
    EastBank,
    Escarpment,
    DockFlight,
    PortRoad,
    Mooring,
    HarbourWalk,
    WorldPorts,
    Lakes,
    Polders,
    Delta,
    Pass,
    Country,
    Arcades,
    Crossroads,
    Esplanade,
    Rooftops,
    Backstreet,
    Bay,
    Bends,
    Verge,
    Parks,
    FirstLight,
    Prairie,
    Forest,
    Dunes,
    Summit,
    Foothills,
    Boulevard,
    Gardens,
    Metropolis,
    NightStreet,
    Roam,
    AvenueDay,
    AvenueWest,
    AvenueNight,
    AvenueFlight,
    ShopWalk,
    RangeWalk,
    RedTwilight,
    RedRover,
    RedDark,
    EchoStrand,
    MarsOrbit,
    MarsEntry,
    MarsFinal,
    MarsRover,
    MarsDusk,
    RelayDrive,
    BusStop,
    TimeTrial,
    CameraRun,
    SpotPark,
    CourierYard,
    StreetScan,
    ValleySurvey,
    NightWatch,
    Woodland,
    RainDrive,
    RainCab,
    RainSquare,
    RainBus,
    RainSky,
    Count
};
constexpr bool avenueDrive(Exercise e) {
    return e >= Exercise::AvenueDay && e <= Exercise::AvenueNight;
}
constexpr int exerciseCount = int(Exercise::Count), exercisesPerGroup = 5;
static_assert(exerciseCount % exercisesPerGroup == 0);
constexpr int exerciseGroups = exerciseCount / exercisesPerGroup;
struct Activity {
    const char* name;
    const char* site;
    const char* controls;
    const char* key;
};
const Activity& activity(Exercise);
// Hold only the selected site and settings. The preview game becomes the
// playing state at entry, while the saved game remains suspended.
struct StreetStop {
    V centre{};
    double yaw = 0., hour = 12.;
    V foot{}, look{};
};
struct StreetTour {
    enum Ride { Walk, Drive, Fly };
    StreetStop stop;
    V park{};
    int place = -1, light = 0;
    Ride ride = Walk;
    struct Aim {
        double yaw = 0., pitch = 0.;
        bool changed = false;
    };
    bool overhead = false;
    std::array<Aim, 4> views{};
    unsigned camera() const { return ride == Fly && overhead ? 3u : unsigned(ride); }
    void turn(Game&, double yaw, double pitch);
    // A negative place samples the globe. Failed searches retain the previous view.
    bool select(int requested, unsigned seed);
    bool selectPark(unsigned seed);
    static constexpr int localRoad = -2;
    std::vector<int> nearbyGoals(std::array<double, 5>* estimate = nullptr) const;
    double hour() const;
    void start(Game& fresh) const;
};
void equipTrial(Game&);
void shoreTrial(Game&, bool broadside, bool capsule = false);
void startSurvey(Game&, int region, bool onFoot);
void startExercise(Game&, Exercise, unsigned visit = 0, V* roadGoal = nullptr);
} // namespace tide
