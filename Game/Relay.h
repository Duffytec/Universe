#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <iosfwd>

namespace tide {
// One 4 x 8 yard. Planning, demonstrations and evaluation never contribute
// to the gradient. Only the explicitly enabled stochastic policy learns.
struct Relay {
    using Features = std::array<double, 4>;
    static constexpr int horizon = 28, cells = 32, recent = 32;
    struct Transition {
        Features score;
        double reward;
    };
    enum Mode { Manual, Route, Learn, Evaluate };
    static constexpr int dx[] = {1, -1, 0, 0}, dz[] = {0, 0, 1, -1};
    static bool open(int u, int v) { return u >= 0 && u <= 3 && v >= 0 && v <= 7 && !(u == 1 && v == 3); }
    static constexpr int id(int u, int v) { return u + 4 * v; }
    bool enabled = false, automatic = false, testing = false, connected = false, chase = false;
    int x = 0, z = 0, tx = 3, tz = 7, px = 0, pz = 0, stop = 31;
    int last = -1, steps = 0, episodes = 0, success = 0, runs = 0, delivered = 0;
    int trials = 0, passed = 0, queued = -1, face = 2, turned = 2;
    double fraction = 1., flash = 0., bump = 0.;
    uint32_t seed = 5731, probe = 17923, wins = 0;
    std::array<Transition, horizon> history{};
    Features weights{}, gradient{}, before{};
    Mode mode() const { return enabled ? Learn : automatic ? Route : testing ? Evaluate : Manual; }
    void set(Mode);
    void steer(int);
    bool destination(int cell);
    int path(std::array<int, cells>& route) const;
    void step(double dt, int held = -1);
    void decide();
    double yaw() const;
    double blend() const { return fraction * fraction * (3. - 2. * fraction); }
    double u() const { return px + (x - px) * blend(); }
    double v() const { return pz + (z - pz) * blend(); }
    bool recorded() const;
    bool write(const std::filesystem::path& file) const;
    bool importWeights(const std::filesystem::path&);
    void save(std::ostream&) const;
    bool load(std::istream&);

  private:
    void travel(int direction);
    void next();
};
} // namespace tide
