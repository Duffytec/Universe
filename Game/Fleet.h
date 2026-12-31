#pragma once
#include "Basis.h"
#include "Bodywork.h"
#include "RideSetup.h"
#include <iosfwd>

namespace tide {
// Never use a draw-list offset as an identity. Street batches are built on
// another thread. Lanes and intercity services also reorder while driving.
enum class MotorSource : uint8_t {
    None,
    Personal,
    Harbour,
    Street,
    Service,
    Bay,
    Terminal,
    Salvage,
    Cycle,
    Printed
};
struct MotorID {
    MotorSource source = MotorSource::None;
    uint64_t id = 0;
    bool operator==(MotorID b) const { return source == b.source && id == b.id; }
    bool operator!=(MotorID b) const { return !(*this == b); }
    bool traffic() const { return source >= MotorSource::Harbour && source <= MotorSource::Service; }
    bool bay() const { return source == MotorSource::Bay || source == MotorSource::Terminal; }
    static MotorID bicycle(V p) { return {MotorSource::Cycle, stationary(p).id}; }
    static MotorID stationary(V p, bool bus = false) {
        auto cell = [](double x) { return uint64_t(uint32_t(int64_t(std::round(x * 16.)))); };
        return {bus ? MotorSource::Terminal : MotorSource::Bay, (cell(p.x) << 32) | cell(p.z)};
    }
};
// Left / right are -1 / +1. Re-centering cancels a completed manual
// turn. Hazards stay on. The automatic request comes from the route,
// independent of the small steering corrections made between junctions.
struct Indicators {
    int manual = 0, planned = 0;
    bool armed = false;
    double phase = 0.;
    int side() const { return manual ? manual : planned; }
    bool lit() const { return side() && phase < .34; }
    void toggle(int direction) {
        manual = direction == manual ? 0 : direction;
        armed = false;
        phase = 0.;
    }
    void advance(double wheel, double speed, int request, double dt) {
        int before = side();
        planned = request;
        if (manual == 1 || manual == -1) {
            if (wheel * manual > .136 && std::abs(speed) > .43)
                armed = true;
            if (armed && wheel * manual < .039)
                toggle(manual);
        }
        if (!side() || before != side())
            phase = 0.;
        else {
            phase += dt;
            if (phase >= .68)
                phase = std::fmod(phase, .68);
        }
    }
};
struct DriveSpec {
    // Gameplay parameters for the converted EVs, not manufacturer ratings.
    double kg, kW, wheelTorque, aero;
    DriveSpec tuned(const RideSetup& map) const {
        return {kg, kW * map.power(), wheelTorque * map.torque(), aero};
    }
    // Force at the contact patch before tyre saturation. Shared by the
    // drive, cruise controller and the curve shown on the workbench.
    double wheelForce(double radius, double speed, double lowGear = 0.) const {
        return std::min(wheelTorque * (1. + lowGear * 1.18) / radius, 1000. * kW / std::max(1., speed));
    }
};
struct MotorSkin {
    MotorID key;
    int model = 0;
    V finish{};
    // The three salvage machines and the full-length terminal bus retain
    // their own mesh, dimensions and centres of mass when driven.
    // The traffic identity is never repurposed as a body number. The
    // native model stays available for the original salvage bill.
    enum Type : int8_t { Inspection = 9, Plant, Flatbed, Shuttle, Bike, Count };
    int8_t native = -1, replacement = -1;
    int body() const;
    MotorSkin factory() const;
    MotorSkin fitted(int type, V colour) const;
    bool printed() const { return key.source == MotorSource::Printed; }
    bool bicycle() const { return body() == Bike; }
    bool bus() const { return body() == Shuttle; }
    bool plant() const { return body() == Plant; }
    int donor() const;
    bool survey() const { return replacement == Inspection; }
    bool special() const { return body() >= Inspection && body() <= Shuttle; }
    bool sealed() const { return special() && !survey(); }
    V size() const;
    V paint() const;
    DriveSpec drive() const;
    const char* name() const;
};
struct StreetMotor {
    MotorSkin skin;
    V pos{};
    double yaw = 0.;
    V up{0., 1., 0.};
    V centre() const { return pos + V{0., .52 * skin.size().y, 0.}; }
};
struct MotorTarget {
    StreetMotor unit;
    double distance = 0., speed = 0.;
    explicit operator bool() const { return unit.skin.key.source != MotorSource::None; }
};
struct ParkedMotor {
    StreetMotor car;
    Bodywork damage;
    V coast{};
    double spin = 0.;
    // Only aligned vehicles released on a through lane have a live
    // service. No path ownership, physics world or driver per parked car.
    struct Run {
        uint32_t service = 0;
        float steer = 0.;
        double s = 0., accel = 0.;
    } run{};
};
struct Fleet {
    // Only cars actually used by the player have independent state. They
    // sleep when parked or outside the active district. An arbitrary city adds no persistent allocations.
    static constexpr int limit = 64;
    MotorSkin current{{MotorSource::Personal, 0}};
    std::vector<ParkedMotor> rest;
    // Sparse records only for AI cars with a real impact. Reuse the
    // stable transfer identity even if a street cell is resubscribed.
    struct Strike {
        MotorID key;
        Bodywork panels;
    };
    static constexpr int history = 16;
    std::vector<Strike> marks;
    const Bodywork* damage(MotorID key) const;
    void strike(MotorID key, double speed, double across, double along, double x, double z);
    void saveMarks(std::ostream&) const;
    bool loadMarks(std::istream&);
    bool aboard = false;
    bool has(MotorID key) const;
    bool moved(V p, bool bus = false) const { return has(MotorID::stationary(p, bus)); }
    bool cycled(V p) const { return has(MotorID::bicycle(p)); }
    bool blocks(V p, double margin) const;
    void save(std::ostream& out) const;
    bool customized() const;
    bool load(std::istream& in, bool allowCustom = true);
};
V coachPaint(int index);
StreetMotor bayMotor(V pos, double yaw, V up, int model);
StreetMotor cycleMotor(V pos, double yaw);
StreetMotor busMotor(const struct Berth& berth);
StreetMotor salvageMotor(int id);
bool motorDonor(int id);
} // namespace tide
