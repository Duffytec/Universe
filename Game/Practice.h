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
    Count
};
constexpr int exerciseCount = int(Exercise::Count), exercisesPerGroup = 5;
constexpr int exerciseGroups = exerciseCount / exercisesPerGroup;
struct Activity {
    const char* name;
    const char* site;
    const char* controls;
    const char* key;
};
const Activity& activity(Exercise);
void equipTrial(Game&);
void startSurvey(Game&, int region, bool onFoot);
void startExercise(Game&, Exercise, unsigned visit = 0, V* roadGoal = nullptr);
} // namespace tide
