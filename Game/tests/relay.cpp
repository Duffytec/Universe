#include "Relay.h"
#include <iostream>
#include <cmath>
using namespace tide;
int main() {
    int wins = 0, trial = 0;
    for (unsigned i = 0; i < 32; i++) {
        Relay bot;
        bot.seed = 39529u + i * 237u;
        bot.step(1.);
        if (bot.steps || bot.episodes)
            return 1;
        bot.enabled = true;
        for (int k = 0; k < 6000; k++) {
            bot.step(.25);
            if (bot.x < 0 || bot.x > 3 || bot.z < 0 || bot.z > 7 || (bot.x == 1 && bot.z == 3))
                return 2;
            if (k == 2999) {
                wins -= bot.success;
                trial -= bot.episodes;
            }
        }
        wins += bot.success;
        trial += bot.episodes;
        if (!std::isfinite(bot.weights[0]) || bot.weights[0] <= 0)
            return 3;
        if (i == 0 && !bot.write("relay-test.json"))
            return 4;
    }
    std::cout << "successful late episodes " << wins << "/" << trial << "\n";
    return 10 * wins >= 8 * trial ? 0 : 5;
}
