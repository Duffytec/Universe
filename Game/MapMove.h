#pragma once
#include "World.h"

namespace tide {
// The controller only offers this inside the independent exploration
// session. Keep the simulation guard as well, including for restored games.
struct MapMove {
    static bool allowed(const Game& g) {
        return g.freeDrive && !g.site() && g.canBrowseGarage() &&
               (g.roadSeat() || g.mode == Mode::Foot || g.mode == Mode::Drone) && !g.relay.connected;
    }
    // Run on a private copy, returning a short reason on failure. Only
    // publish the result from the main thread while the map is still open.
    static const char* place(Game& copy, Geo destination, bool fly);
};
} // namespace tide
