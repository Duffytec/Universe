#include "Relay.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>

namespace tide {
void Relay::set(Mode m) {
    if (mode() == m)
        return;
    enabled = m == Learn;
    automatic = m == Route;
    testing = m == Evaluate;
    steps = runs = 0;
    queued = last = -1;
    if (testing)
        trials = passed = 0;
}
void Relay::steer(int a) {
    if (a < 0 || a > 3)
        return;
    set(Manual);
    queued = a;
}
bool Relay::destination(int cell) {
    if (cell < 0 || cell >= cells || !open(cell % 4, cell / 4) || id(x, z) == cell)
        return false;
    if (cell != 0)
        stop = cell;
    tx = cell % 4;
    tz = cell / 4;
    steps = runs = 0;
    last = queued = -1;
    return true;
}
// These links are also drawn on the floor. Build the shortest path only
// on a decision or when displaying it, never cache an avatar's command.
int Relay::path(std::array<int, cells>& route) const {
    int here = id(x, z), target = id(tx, tz);
    std::array<int, cells> prev, q;
    prev.fill(-1);
    int end = 1;
    q[0] = target;
    prev[target] = target;
    for (int i = 0; i < end && prev[here] < 0; ++i) {
        int a = q[i];
        for (int k : {2, 3, 0, 1}) {
            int u = a % 4 + dx[k], v = a / 4 + dz[k], b = id(u, v);
            if (open(u, v) && prev[b] < 0) {
                q[end++] = b;
                prev[b] = a;
            }
        }
    }
    int count = 0;
    while (here != target && prev[here] >= 0 && count < cells)
        route[count++] = here = prev[here];
    return count;
}
void Relay::next() {
    flash = .67;
    int cell = id(tx, tz) == 0 ? stop : 0;
    tx = cell % 4;
    tz = cell / 4;
}
double Relay::yaw() const {
    static constexpr double pi = 3.141592653589793;
    constexpr double angle[] = {pi * .5, -pi * .5, 0., pi};
    double a = angle[turned], f = std::min(1., fraction * 2.4);
    return a + std::remainder(angle[face] - a, 2 * pi) * f * f * (3 - 2 * f);
}
void Relay::travel(int a) {
    px = x;
    pz = z;
    turned = face;
    face = a;
    last = a;
    if (open(x + dx[a], z + dz[a])) {
        x += dx[a];
        z += dz[a];
    } else
        bump = .23;
}
void Relay::step(double dt, int held) {
    if (!(dt > 0.) || !std::isfinite(dt))
        return;
    flash = std::max(0., flash - dt);
    bump = std::max(0., bump - dt);
    fraction += std::min(1., dt) * 4.;
    // A released arrow permits the current move to finish. At rest we
    // latch exactly one credit so the next tap responds on the next tick.
    while (fraction > 1.) {
        if (enabled || testing)
            decide();
        else {
            int a = queued >= 0 ? queued : held;
            if (automatic) {
                std::array<int, cells> route;
                if (!path(route)) {
                    fraction = 1.;
                    return;
                }
                int d = route[0] - id(x, z);
                a = d == 1 ? 0 : d == -1 ? 1 : d == 4 ? 2 : 3;
            }
            if (a < 0 || a > 3) {
                fraction = 1.;
                return;
            }
            queued = -1;
            travel(a);
            runs = std::min(999999999, runs + 1);
            if (x == tx && z == tz) {
                next();
                delivered = std::min(999999999, delivered + 1);
                runs = 0;
                last = -1;
            }
        }
        fraction -= 1.;
    }
}
void Relay::decide() {
    Features phi[4]{}, mean{};
    double prob[4], sum = 0;
    auto distance = [&](int a, int b) { return std::abs(tx - a) + std::abs(tz - b); };
    for (int a = 0; a < 4; a++) {
        int u = x + dx[a], v = z + dz[a];
        bool blocked = !open(u, v);
        phi[a] = {double(distance(x, z) - distance(u, v)), double(blocked), double(last == a),
                  double(last == (a ^ 1))};
        double logit = 0;
        for (int i = 0; i < 4; i++)
            logit += weights[i] * phi[a][i];
        prob[a] = std::exp(logit);
        sum += prob[a];
    }
    auto& rng = testing ? probe : seed;
    rng = rng * 1664525u + 1013904223u;
    double sample = ((rng >> 8) / 16777216.) * sum;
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
    travel(pick);
    t.reward = phi[pick][1] ? -.46 : .18 * phi[pick][0] - .032;
    bool done = x == tx && z == tz;
    if (!done && steps < horizon)
        return;
    if (done) {
        t.reward += 2.;
        next();
    }
    if (testing) {
        if (trials < 999999999) {
            passed += int(done);
            ++trials;
        }
        steps = 0;
        last = -1;
        return;
    }
    if (episodes >= 999999999) {
        set(Manual);
        return;
    }
    wins = (wins << 1) | uint32_t(done);
    success += int(done);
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

namespace tide {
namespace {
bool parameters(const Relay::Features& f, double limit = 4.) {
    return std::all_of(f.begin(), f.end(),
                       [limit](double v) { return std::isfinite(v) && std::abs(v) <= limit; });
}
bool vectorIn(std::istream& in, Relay::Features& f, double limit = 4.) {
    return (in >> f[0] >> f[1] >> f[2] >> f[3]) && parameters(f, limit);
}
} // namespace
bool Relay::recorded() const {
    return episodes || delivered || x || z || stop != 31 || tx != 3 || tz != 7 || weights != Features{};
}
void Relay::save(std::ostream& out) const {
    // Commit just the latest complete update. No implicitly enabled
    // training, remote-control state or partial policy trajectory on load.
    out << "YARD1 " << x << ' ' << z << ' ' << tx << ' ' << tz << ' ' << stop << ' ' << delivered << ' ' << seed
        << ' ' << episodes << ' ' << success << ' ' << wins;
    for (auto& v : {weights, before, gradient})
        for (double a : v)
            out << ' ' << a;
    out << '\n';
}
bool Relay::load(std::istream& in) {
    std::string tag;
    Relay r;
    if (!(in >> tag >> r.x >> r.z >> r.tx >> r.tz >> r.stop >> r.delivered >> r.seed >> r.episodes >>
          r.success >> r.wins) ||
        tag != "YARD1" || !open(r.x, r.z) || !open(r.tx, r.tz) || (r.x == r.tx && r.z == r.tz) || r.stop < 1 ||
        r.stop >= cells || !open(r.stop % 4, r.stop / 4) || (id(r.tx, r.tz) && id(r.tx, r.tz) != r.stop) ||
        r.delivered < 0 || r.delivered > 999999999 || r.episodes < 0 || r.episodes > 999999999 ||
        r.success < 0 || r.success > r.episodes || (r.episodes < 32 && (r.wins >> r.episodes)) ||
        !vectorIn(in, r.weights) || !vectorIn(in, r.before) || !vectorIn(in, r.gradient, 20.))
        return false;
    int count = 0;
    for (uint32_t bits = r.wins; bits; bits &= bits - 1)
        ++count;
    if (count > r.success || r.success - count > std::max(0, r.episodes - 32))
        return false;
    if (!r.episodes) {
        if (r.before != Features{} || r.gradient != Features{})
            return false;
    } else {
        for (int i = 0; i < 4; ++i)
            if (std::abs(std::clamp(r.before[i] + .38 * r.gradient[i], -4., 4.) - r.weights[i]) > 1.e-10)
                return false;
    }
    r.px = r.x;
    r.pz = r.z;
    *this = r;
    return true;
}
bool Relay::importWeights(const std::filesystem::path& file) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec) || ec || std::filesystem::file_size(file, ec) > 256 || ec)
        return false;
    std::ifstream f(file);
    std::string tag;
    Features v;
    if (!(f >> tag) || tag != "harbour-relay-v1" || !vectorIn(f, v) || !(f >> std::ws).eof())
        return false;
    set(Manual);
    steps = episodes = success = trials = passed = 0;
    last = queued = -1;
    wins = 0;
    before = gradient = {};
    weights = v;
    return true;
}
} // namespace tide
