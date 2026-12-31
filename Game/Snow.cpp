#include "World.h"
#include "Landscape.h"
#include <atomic>
namespace tide {
namespace {
using Field = SnowField;
const V X(1., 0., 0.), Z(0., 0., 1.);
int slot(int v) {
    int k = v % Field::width;
    return k < 0 ? k + Field::width : k;
}
int slot(int x, int z) {
    return slot(z) * Field::width + slot(x);
}
uint64_t version() {
    static std::atomic<uint64_t> serial{1};
    return serial.fetch_add(1, std::memory_order_relaxed);
}
bool available(int id, V p) {
    if (id == 3 || id == 4)
        return true;
    if (id == 2)
        return p.y > 30.;
    return !id && p.y > 30. && p.y > regionAt(p.x, p.z).snow + 4. && !roadSample(p).paved(.18);
}
} // namespace
int SnowField::resident() const {
    int n = 0;
    for (auto& page : pages)
        if (page.version)
            ++n;
    return n;
}
void SnowField::follow(V p, int planet) {
    if (planet != site)
        clear();
    int cx = int(floor(.5 * p.x)), cz = int(floor(.5 * p.z));
    if (pages.empty()) {
        pages.resize(width * width);
        site = planet;
    }
    if (tx == cx && tz == cz)
        return;
    revision = version();
    tx = cx;
    tz = cz;
    // Trim before reusing a slot. Even a round trip over the same ground
    // cannot resurrect imprints from the other end of the map.
    for (auto& page : pages)
        if (page.version && (abs(tx - page.x) >= width / 2 || abs(tz - page.z) >= width / 2))
            page = {};
}
double SnowField::cut(V p) const {
    if (rubber || pages.empty())
        return 0.;
    int x = int(floor(.5 * p.x)), z = int(floor(.5 * p.z));
    auto& t = pages[slot(x, z)];
    if (!t.version || x != t.x || z != t.z)
        return 0.;
    int i = std::clamp(int((p.x - 2. * x) * pitch), 0, side - 1),
        j = std::clamp(int((p.z - 2. * z) * pitch), 0, side - 1);
    return t.cell[j * side + i] * (maxCut / 127.);
}
void SnowField::stamp(V p, double yaw, Contact type, double depth, double sweep, double phase) {
    if (pages.empty() || depth <= 0.)
        return;
    double fx = sin(yaw), fz = -cos(yaw);
    double w = type == Sole ? .092 : type == Blade ? .067 : .146;
    double l = type == Sole ? .17 : type == Blade ? .084 : .127;
    if (type == Rubber) {
        l = .088;
        w = .129;
    }
    if (type == Belt) {
        l = 1.329;
        w = .205;
    }
    l += .5 * std::clamp(sweep, 0., type == Rubber ? .98 : .43);
    double rx = fabs(fx) * l + fabs(fz) * w + .06, rz = fabs(fz) * l + fabs(fx) * w + .06;
    double pressure = std::clamp(depth, .15, 1.) * (type == Sole ? 92. : type == Blade ? 76. : 124.);
    for (int z = int(floor((p.z - rz) * .5)); z <= int(floor((p.z + rz) * .5)); ++z)
        for (int x = int(floor((p.x - rx) * .5)); x <= int(floor((p.x + rx) * .5)); ++x) {
            if (abs(tx - x) >= width / 2 || abs(tz - z) >= width / 2)
                continue;
            auto& t = pages[slot(x, z)];
            if (!t.version || t.x != x || t.z != z) {
                t.cell.assign(side * side, 0);
                t.x = x;
                t.z = z;
            }
            double u = p.x - 2. * x, v = p.z - 2. * z;
            int x0 = std::max(0, int(floor((u - rx) * pitch))),
                x1 = std::min(side - 1, int(floor((u + rx) * pitch)));
            int z0 = std::max(0, int(floor((v - rz) * pitch))),
                z1 = std::min(side - 1, int(floor((v + rz) * pitch)));
            bool changed = false;
            for (int j = z0; j <= z1; ++j)
                for (int i = x0; i <= x1; ++i) {
                    double dx = (i + .5) / pitch - u, dz = (j + .5) / pitch - v;
                    double a = fx * dx + fz * dz, b = fabs(fz * dx - fx * dz);
                    double widthM = w;
                    if (type == Sole)
                        widthM *= a > 0. ? 1. : a < -.063 ? .88 : .68;
                    double r = std::min(widthM * .66, l * .63);
                    double da = std::max(0., fabs(a) - l + r), db = std::max(0., b - widthM + r);
                    double dist = sqrt(da * da + db * db) - r;
                    if (dist > .057)
                        continue;
                    auto& sample = t.cell[j * side + i];
                    int old = sample, next = old;
                    if (dist <= .0) {
                        double pattern = 1.;
                        if (type == Sole)
                            pattern =
                                (fabs(a + .055) < .014 ? .5 : 1.) * (.912 + .088 * cos(109. * a + 15. * b));
                        if (type == Tread)
                            pattern = b > .045 && b < .067
                                          ? .61
                                          : .91 + .09 * cos(63. * (p.x * fx + p.z * fz + a - b * .6));
                        if (type == Belt) {
                            // Register ridges to the same 42-link phase as
                            // the rendered drive. Wheelspin smears the print.
                            double pitch = (a + phase) * (Crawler::links / Crawler::length);
                            double pad = std::abs(pitch - std::round(pitch));
                            pattern = .715 + .285 * (1. - smooth((pad - .077) / .171));
                        }
                        if (type == Rubber)
                            pattern =
                                (b > .039 && b < .065 ? .69 : 1.) * (.914 + .086 * cos(173.1 * dx + 71.7 * dz));
                        if (type == Blade)
                            pattern = .86 + .14 * smooth(b / .047);
                        int d = int(pressure * smooth(-dist / .046) * pattern + .5);
                        next = std::max(old, d);
                    } else if (old <= 0 && type != Rubber && !rubber) {
                        // Displaced powder piles up at the edges. The next pass
                        // can compact it, but overlapping stamps cannot fill a rut.
                        double rim = std::max(0., 1. - fabs(dist - .022) / .033);
                        next = std::min(old, -int(.28 * pressure * rim * rim));
                    }
                    if (old != next) {
                        sample = int8_t(next);
                        changed = true;
                    }
                }
            if (changed)
                t.version = revision = version();
        }
    ++marks;
}

bool Game::powder(V p) const {
    return available(site(), p);
}
void Game::changeSkis(bool lift, int route) {
    if (mode != Mode::Foot || phase != Phase::Ground || factory)
        return;
    if (lift && alpine) {
        constexpr double stations[] = {-178., -1320., -3450.};
        const double stop = stations[std::clamp(route, 0, 2)];
        double trip = 92. + .42 * hypot(body.pos.x, body.pos.z - stop);
        proper += trip;
        earth += trip;
        stepSatellites(trip);
        body = {{0., 0., stop}, pi, -.128};
        body.pos.y = floorAt(body.pos);
        swim = {};
        vertical = 0.;
        gait = 0.;
        ski = {};
        snowField.clear();
        thirdPerson = true;
        distanceFactor = 1.37;
    } else if (ski.on) {
        if (length(ski.v) > 1.4 || body.pos.y > floorAt(body.pos) + .08) {
            say("按住 S 犁式制动，停稳再卸板");
            return;
        }
        ski = {};
        panSurface = tiltSurface = 0.;
        snowField.connected = false;
        say("已卸下双板");
        return;
    }
    if (!powder(body.pos) || body.pos.y > floorAt(body.pos) + .16) {
        say("到积雪上再穿双板");
        return;
    }
    ski.on = true;
    panSurface = tiltSurface = 0.;
    snowField.connected = false;
    say(lift ? (route == 2   ? "主峰   3.5 km     A / D 刻滑   S 制动"
                : route == 1 ? "中站   1.4 km     A / D 刻滑   S 制动"
                             : "雪脊    W 撑杖   A / D 刻滑   S 刹车")
             : "穿好双板    W 撑杖    S 制动    空格 起跳");
}
void Game::stepSki(const Control& in, double dt, double floor) {
    auto& s = ski;
    V p = body.pos;
    bool contact = p.y - floor < .055 && vertical < 3.28 && s.air < .001;
    if (s.air > 0. && p.y - floor < .008 && vertical <= .1)
        contact = true;
    V d{(floorAt(p + X * .53) - floorAt(p - X * .53)) / 1.06, 0.,
        (floorAt(p + Z * .53) - floorAt(p - Z * .53)) / 1.06};
    if (length(d) > 1.1)
        d = unit(d) * 1.1;
    double speed = length(s.v);
    double turn = std::clamp(in.strafe + in.turn, -1., 1.);
    s.edge += (turn - s.edge) * (1. - exp(-dt * 6.73));
    s.brake += (std::max(0., -in.move) - s.brake) * (1. - exp(-dt * 8.7));
    double command = s.edge * (contact ? std::min(1.69, 14.2 / (speed + 2.)) : 1.38);
    s.headingRate += (command - s.headingRate) * (1. - exp(-dt * (contact ? 7.8 : 2.3)));
    body.yaw = wrap(body.yaw + dt * s.headingRate);
    V f = forward(body.yaw), r = right(body.yaw);
    s.pitch += ((contact ? atan(d.Dot(f)) : -.025) - s.pitch) * (1. - exp(-dt * 11.4));
    s.bank += ((contact ? atan(d.Dot(r)) : 0.) - s.bank) * (1. - exp(-dt * 10.3));
    s.powder *= exp(-dt * 6.);
    if (contact) {
        s.air = 0.;
        // Constrain gravity to the local tangent plane. The ski edge
        // damps lateral speed only up to the available contact force.
        double normal = 9.80665 / sqrt(1. + d.Dot(d));
        s.v -= d * (9.80665 * dt / (1. + d.Dot(d)));
        double push = std::max(0., in.move) * 4.2 * (1. - smooth((speed - 1.2) / 6.3));
        double skid = s.v.Dot(r);
        double hold = normal * (.76 + .69 * fabs(s.edge));
        s.v += f * (push * dt) -
               r * std::clamp(skid * (1. - exp(-dt * (12. + 10. * fabs(s.edge)))), -hold * dt, hold * dt);
        double friction = powder(p) ? (.035 + .027 * std::abs(s.edge)) : .68;
        double tension = normal * (friction + .81 * s.brake);
        s.v *= std::max(0., 1. - dt * tension / std::max(1e-6, length(s.v)));
        s.powder = std::max(s.powder, saturate(speed * .05) * saturate(.23 + s.brake + .45 * std::abs(s.edge) +
                                                                       .13 * std::abs(skid)));
        if (in.jump && !s.latch) {
            swim.v.y = d.Dot(s.v) + 4.3;
            s.air = dt;
        } else {
            swim.v.y = d.Dot(s.v);
        }
    } else
        s.air += dt;
    s.latch = in.jump;
    double drag = in.sprint ? .0017 : .00388;
    s.v *= 1. / (1. + dt * drag * speed);
    if (length(s.v) > 42.)
        s.v = unit(s.v) * 42.;
    moveGround(s.v * dt);
    if (fabs(body.pos.x - p.x) < .1 * fabs(s.v.x) * dt)
        s.v.x = 0.;
    if (fabs(body.pos.z - p.z) < .1 * fabs(s.v.z) * dt)
        s.v.z = 0.;
    s.run += flat(p, body.pos);
    s.drop += floor - floorAt(body.pos);
    if (!powder(p) && length(s.v) < .8) {
        s = {};
        panSurface = tiltSurface = 0.;
        say("离开积雪，已卸板");
    }
}
void Game::snowStep(V start, V startCar, double dt) {
    auto& field = snowField;
    const auto& a = active();
    // Rubber transfer and powder impressions share the same 48 m cache.
    // The road layer stays completely dormant without a loaded tyre
    // sliding against hard ground. No new scene geometry or decal list.
    const bool road = !site() && phase == Phase::Ground && mode == Mode::Car && !work.pilot && !cycling() &&
                      motion.paved && motion.initialized && motion.skid > .03;
    const bool crawler = roadSeat() && motion.initialized && roadSkin().plant();
    // A pivot leaves an arc even when centre speed is exactly zero.
    auto belts = [&](bool hard) {
        if (!crawler || car.pos.y > floorAt(car.pos) + .12 ||
            (flat(car.pos, startCar) < .00001 && std::abs(turnRate) < .006 &&
             std::max(std::abs(motion.tyres[0].surface), std::abs(motion.tyres[1].surface)) < .036))
            return false;
        if (field.marks && field.rubber == hard && proper - field.lastTrace < .049 &&
            flat(field.prev, car.pos) < 1.18 && std::abs(wrap(car.yaw - field.angle)) < .033)
            return true;
        V f = forward(car.yaw), r = right(car.yaw);
        bool made = false;
        for (int side = 0; side < 2; ++side) {
            const auto& belt = motion.tyres[side];
            const auto& heel = motion.tyres[side + 2];
            double rub = std::max(belt.rub, heel.rub);
            if (belt.normal + heel.normal < 1. || (hard && rub < .11))
                continue;
            if (!made) {
                if (hard && !field.rubber)
                    field.clear();
                field.follow(car.pos, site());
                field.rubber = hard;
                field.lastTrace = proper;
                field.elevation = car.pos.y;
                field.angle = car.yaw;
                field.prev = car.pos;
                made = true;
            }
            V mid = car.pos + f * .092 + r * (side ? Crawler::gauge : -Crawler::gauge);
            field.stamp(mid, car.yaw, Field::Belt, hard ? .91 * rub : 1., 0.,
                        belt.spin * Crawler::length / (2. * pi));
        }
        return made;
    };
    if (field.rubber || road) {
        if (phase != Phase::Ground || site() || powder(a.pos)) {
            if (field.rubber)
                field.clear();
        } else {
            double travel = flat(car.pos, startCar);
            bool moving = road && travel > .001 && travel < 1.15;
            bool trace = false;
            if (road && crawler)
                trace = belts(true);
            else if (moving) {
                const double yaw = car.yaw - .5 * turnRate * dt;
                const V mid = (startCar + car.pos) * .5;
                const V dir = forward(yaw), side = right(yaw);
                for (int i = 0; i < 4; ++i) {
                    const auto& tyre = motion.tyres[i];
                    if (tyre.normal < 1. || tyre.rub < .11)
                        continue;
                    if (!trace) {
                        if (!field.rubber)
                            field.clear();
                        field.follow(a.pos, site());
                        field.rubber = true;
                        field.lastTrace = proper;
                        field.elevation = car.pos.y;
                        trace = true;
                    }
                    V hub = runningGear().hub(i);
                    V contact = mid + side * hub.x - dir * hub.z;
                    V sweep = car.pos - startCar - (dir * hub.x + side * hub.z) * (turnRate * dt);
                    double pressure = std::min(1., .51 + .35 * tyre.normal / 3600.) * tyre.rub;
                    field.stamp(contact, azimuth(sweep), Field::Rubber, pressure, length(sweep));
                }
            }
            if (field.rubber && !trace) {
                uint64_t before = field.revision;
                field.follow(a.pos, site());
                if (proper - field.lastTrace > 68. || (before != field.revision && !field.resident()))
                    field.clear();
            }
            if (trace || field.rubber)
                return;
        }
    }
    if (field.pages.empty() &&
        (phase != Phase::Ground || (mode != Mode::Car && mode != Mode::Foot) || !powder(a.pos)))
        return;
    if (phase != Phase::Ground || (field.site != site() && !field.pages.empty()) ||
        (!alpine && !powder(a.pos) && flat(a.pos, field.anchor()) > 24.)) {
        field.clear();
        return;
    }
    field.follow(a.pos, site());
    const bool drive = mode == Mode::Car;
    const bool passive = mode == Mode::Foot && flat(startCar, car.pos) < 1. && flat(car.pos, body.pos) < 18. &&
                         flat(startCar, car.pos) > .00001;
    auto tread = [&](V old) {
        V dir = forward(car.yaw), side = right(car.yaw);
        double speed = flat(car.pos, old);
        if (!powder(car.pos) || speed < 1e-6 || speed > .56 || car.pos.y > floorAt(car.pos) + .12)
            return;
        V mid = (old + car.pos) * .5;
        for (int i = 0; i < (work.pilot ? 6 : 4); i += cycling() ? 2 : 1) {
            int end = i < 2 ? 1 : i < 4 ? -1 : 0;
            const V hub = runningGear().hub(i);
            V c = mid + side * hub.x - dir * hub.z;
            const auto& w = motion.tyres[i];
            bool active = drive && motion.initialized;
            if (active && w.normal < 1.)
                continue;
            double pressure =
                active ? std::clamp(.74 + .27 * std::abs(w.slip) + .13 * w.normal / 3800., .63, 1.) : .89;
            double amount = active ? std::max(speed, std::abs(w.surface) * dt) : speed;
            field.stamp(c, wrap(car.yaw + (active ? w.steer : (end > 0 ? wheelAngle : 0.))), Field::Tread,
                        pressure, amount);
        }
    };
    if (crawler && powder(car.pos))
        belts(false);
    else if (drive || passive)
        tread(startCar);
    if (mode != Mode::Foot || !powder(body.pos) || body.pos.y - floorAt(body.pos) > .067 ||
        (ski.on && ski.air > 0.)) {
        field.connected = false;
        return;
    }
    if (!field.connected) {
        field.prev = start;
        field.angle = body.yaw;
        field.connected = true;
        field.distance = .351;
    }
    double travel = flat(body.pos, field.prev), yaw = body.yaw;
    if (travel > 2.) {
        field.prev = body.pos;
        field.distance = 0.;
        return;
    }
    if (ski.on) {
        double turn = std::abs(wrap(yaw - field.angle));
        if (travel < .024 && turn < .02)
            return;
        // Sweep both blades. In parallel motion a short segment at the
        // shovel is sufficient. During a carve the tails skid as well.
        bool slide =
            turn > .009 || fabs((body.pos - field.prev).Dot(right(yaw))) > .013 || field.distance > .30;
        double len = slide ? 1.49 : .135;
        int n = std::clamp(int(ceil((turn * .86 + travel) / .068)), 1, 10);
        for (int j = 1; j <= n; j++) {
            double alpha = double(j) / n, ang = wrap(field.angle + wrap(yaw - field.angle) * alpha);
            V origin = mix(field.prev, body.pos, alpha);
            double along = (body.pos - field.prev).Dot(forward(ang));
            for (int sign : {-1, 1}) {
                double blade = wrap(ang - sign * ski.brake * .249);
                V base = origin + right(ang) * (.193 * sign);
                if (!slide)
                    base += forward(ang) * std::copysign(.675, along);
                double factor = .88 - .26 * sign * ski.edge;
                for (int k = 0; k < (slide ? 4 : 1); k++) {
                    V mark = base + forward(blade) * (slide ? (k - 1.5) * .365 : 0.);
                    field.stamp(mark, blade, Field::Blade, factor, slide ? .25 : len);
                }
            }
        }
        field.prev = body.pos;
        field.angle = yaw;
        field.distance = 0.;
    } else if (travel > .0001) {
        field.distance += travel;
        field.prev = body.pos;
        double pace = std::clamp(.51 + travel / std::max(.001, dt) * .04, .56, .93);
        if (field.distance >= pace) {
            field.foot = -field.foot;
            V contact = body.pos + right(yaw) * (.143 * field.foot) + forward(yaw) * .13;
            field.stamp(contact, wrap(yaw + field.foot * .129), Field::Sole);
            field.distance -= pace;
        }
    }
}
} // namespace tide
