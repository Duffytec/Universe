#include "Relay.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>

namespace tide {
void Relay::step(double dt) {
    if (!enabled)
        return;
    fraction += dt * 4;
    if (fraction >= 1.) {
        fraction -= 1.;
        decide();
    }
}
void Relay::decide() {
    constexpr int dx[] = {1, -1, 0, 0}, dz[] = {0, 0, 1, -1};
    Features phi[4]{}, mean{};
    double prob[4], sum = 0;
    auto distance = [&](int a, int b) { return std::abs(tx - a) + std::abs(tz - b); };
    for (int a = 0; a < 4; a++) {
        int u = x + dx[a], v = z + dz[a];
        bool blocked = u < 0 || v < 0 || u > 3 || v > 7 || (u == 1 && v == 3);
        phi[a] = {double(distance(x, z) - distance(u, v)), double(blocked), double(last == a),
                  double(last == (a ^ 1))};
        double logit = 0;
        for (int i = 0; i < 4; i++)
            logit += weights[i] * phi[a][i];
        prob[a] = std::exp(logit);
        sum += prob[a];
    }
    seed = seed * 1664525u + 1013904223u;
    double sample = ((seed >> 8) / 16777216.) * sum;
    int pick = 0;
    while (pick < 3 && sample >= prob[pick]) {
        sample -= prob[pick];
        ++pick;
    }
    for (int a = 0; a < 4; a++)
        for (int i = 0; i < 4; i++)
            mean[i] += prob[a] * phi[a][i] / sum;
    Transition& t = history[steps++];
    for (int i = 0; i < 4; i++)
        t.score[i] = phi[pick][i] - mean[i]; // grad log pi(a|s)
    px = x;
    pz = z;
    last = pick;
    if (phi[pick][1])
        t.reward = -.46;
    else {
        x += dx[pick];
        z += dz[pick];
        t.reward = .18 * phi[pick][0] - .032;
    }
    bool done = x == tx && z == tz;
    if (!done && steps < horizon)
        return;
    if (done) {
        t.reward += 2.;
        ++success;
        tx = 3 - tx;
        tz = 7 - tz;
    }
    // Discounted episodic REINFORCE. Keep the last complete update for manual export.
    double ret = 0;
    gradient.fill(0);
    before = weights;
    for (int s = steps - 1; s >= 0; s--) {
        ret = history[s].reward + .89 * ret;
        for (int i = 0; i < 4; i++)
            gradient[i] += ret * history[s].score[i] / steps;
    }
    for (int i = 0; i < 4; i++)
        weights[i] = std::clamp(before[i] + .38 * gradient[i], -4., 4.);
    ++episodes;
    steps = 0;
    last = -1;
}
bool Relay::write(const std::filesystem::path& file) const {
    if (!episodes)
        return false;
    std::ofstream f(file);
    if (!f)
        return false;
    auto list = [&](Features values) {
        f << "[";
        for (int i = 0; i < 4; i++)
            f << (i ? ", " : "") << values[i];
        f << "]";
    };
    f << std::setprecision(17) << "{\n  \"policy\": \"harbour-relay-v1\",\n"
      << "  \"algorithm\": \"REINFORCE\", \"gamma\": 0.89, \"step_size\": 0.38,\n"
      << "  \"features\": [\"progress\", \"blocked\", \"continue\", \"reverse\"],\n"
      << "  \"episodes\": " << episodes << ", \"deliveries\": " << success << ",\n"
      << "  \"before\": ";
    list(before);
    f << ",\n  \"gradient\": ";
    list(gradient);
    f << ",\n  \"after\": ";
    list(weights);
    f << "\n}\n";
    f.close();
    return bool(f);
}
} // namespace tide
