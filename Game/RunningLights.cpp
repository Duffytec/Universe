#include "Render.h"

namespace tide {
namespace {
// Socket positions in metres, located on the full-resolution housings.
// The low meshes omit several lens faces altogether. Keep these positions
// independent of whichever indices the visibility pass picked this frame.
struct Socket {
    Shape body;
    V front, back;
};
const Socket sockets[] = {
    {Apex, {.574, .60, -2.098}, {.576, .67, 1.973}},    {Hybrid, {.615, .774, -2.109}, {.844, .908, 2.166}},
    {Saloon, {.6, .696, -1.917}, {.69, .92, 2.101}},    {Estate, {.647, .75, -2.235}, {.833, .749, 2.369}},
    {Scout, {.63, .81, -2.164}, {.744, .97, 2.312}},    {CargoVan, {.669, 1., -2.258}, {.8, 1.07, 2.316}},
    {Minibus, {.76, .91, -2.08}, {.85, 1.05, 2.158}},   {Fastback, {.62, .69, -2.213}, {.75, .70, 2.397}},
    {CityCar, {.62, .71, -2.237}, {.75, .71, 2.247}},   {LowFloorBus, {1.12, .81, -5.98}, {1.124, 1.05, 5.98}},
    {DonorEV, {.67, .65, -2.232}, {.67, .57, 2.294}},   {EarthMover, {.54, 1.69, -2.02}, {.54, 1.6, 1.928}},
    {FlatTruck, {.815, .67, -2.63}, {.819, .60, 2.665}}};
static_assert(std::size(sockets) == Game::coachCount + 4);
V vec(F f) {
    return {f.x, f.y, f.z};
}
} // namespace
void Render::runningLights(const Game& g, const View& v, double daylight) {
    // At most 3 KiB of uniforms, no streaming VBO or colour/depth copies.
    // The vertex shader checks each light once against opaque scene depth.
    constexpr int batch = 96;
    float lamps[batch][8];
    int used = 0;
    // Reuse the actual bulb sockets. In rain, reflect sources in a thin
    // screen-aligned strip. The road film in destination alpha gates the
    // light, so it cannot spill onto a vehicle, wall or the sky.
    bool wet = g.rainZone() && g.rain.film > .015 && !g.sensing() && stats.quality > 0 && eyeDepth < 0.;
    if (wet)
        daylight *= 1. - .49 * g.rain.rate;
    float streak[batch][8];
    int rays = 0;
    auto gleam = [&](double x, double y, double z, double up, V rgb, double strength) {
        if (rays == batch || strength < .006 || z > 137. || z < .72 || std::abs(x) > 1.03 || std::abs(y) > 1.01)
            return;
        auto& p = streak[rays++];
        p[0] = float(x);
        p[1] = float(y);
        p[2] = float(z);
        p[3] = float(up);
        p[4] = float(rgb.x);
        p[5] = float(rgb.y);
        p[6] = float(rgb.z);
        p[7] = float(strength * (1. - smooth((z - 93.) / 44.)));
    };
    bool drawing = false;
    auto submit = [&] {
        if (!used)
            return;
        if (!drawing) {
            renderToVertexTexture();
            primary.bindColorOnly();
            glBindVertexArray(blank);
            glDepthMask(GL_FALSE);
            glDisable(GL_CULL_FACE);
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
            running.use();
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, primary.depth);
            running.set("surfaceDepth", 0);
            running.set("pixelSize", 2.f / primary.w, 2.f / primary.h);
            drawing = true;
        }
        glUniform4fv(running.get("emit[0]"), used * 2, &lamps[0][0]);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, used);
        stats.lightSources += used;
        ++stats.calls;
        used = 0;
    };
    const auto& s = scenes[g.site()];
    V eye = v.pos - s.moving.origin;
    double pixels = .5 * primary.h / v.sy;
    for (const auto& anchor : sockets) {
        const auto& bodies = s.moving[anchor.body];
        const auto& part = stock(anchor.body);
        for (size_t index = 0; index < bodies.size(); ++index) {
            const auto& car = bodies[index];
            int mode = int(-car.mat - .5f);
            if (mode == Parked)
                continue;
            V delta = vec(car.center) - eye;
            double z = delta.Dot(v.z);
            if (z < -3. || z > 307. || std::abs(delta.Dot(v.x)) > v.sx * z + 8. ||
                std::abs(delta.Dot(v.y)) > v.sy * z + 8.)
                continue;
            double range = length(delta);
            if (range < 1. || range > 305.)
                continue;
            V axis = unit(vec(car.z));
            double cosView = axis.Dot(delta) / range;
            bool front = cosView > 0.;
            double visibility = smooth((std::abs(cosView) - .128) / .428) * (1. - smooth((range - 206.) / 99.));
            if (visibility < .0005)
                continue;
            bool brake = !front && (mode == StopLights || mode == ReverseBrake);
            bool reverse = !front && (mode == Backing || mode == ReverseBrake);
            bool signal = s.blinker.shape == anchor.body && s.blinker.at == index;
            // Existing daytime running lights already cover a near shell.
            if (daylight > .999 && !brake && !reverse && !signal && range < 15.)
                continue;
            V location = front ? anchor.front : anchor.back;
            for (int side : {-1, 1}) {
                bool blink = signal && (g.motion.signals.side() == side || g.motion.signals.side() == 2);
                V q = location;
                q.x *= side;
                q -= part.centre;
                V p = delta + vec(car.x) * (q.x / part.span.x) + vec(car.y) * (q.y / part.span.y) +
                      vec(car.z) * (q.z / part.span.z);
                double depth = p.Dot(v.z);
                if (depth < .29)
                    continue;
                double x = p.Dot(v.x) / (v.sx * depth), y = p.Dot(v.y) / (v.sy * depth);
                if (std::abs(x) > 1.001 || std::abs(y) > 1.001)
                    continue;
                double distant = smooth((range - 8.) / 31.);
                double night = 1. - daylight;
                double power = blink     ? 1.15
                               : brake   ? 1.1
                               : reverse ? .79
                               : front   ? .078 + .84 * night
                                         : .026 + .434 * night;
                power *= (1. + .418 * distant * night) * visibility * (1. - .38 * smooth((range - 72.) / 205.));
                if (!blink && !brake && !reverse)
                    power *= night + (1. - night) * distant;
                if (power < .005)
                    continue;
                auto& out = lamps[used++];
                out[0] = float(x);
                out[1] = float(y);
                out[2] = float(depth);
                out[3] = float(std::clamp(pixels * (front ? .056 : .046) / depth, 1.09, 12.));
                out[4] = float(power);
                out[5] = float(blink ? .458 : front ? .936 : reverse ? .78 : .061);
                out[6] = float(blink ? .035 : front ? 1. : reverse ? .69 : .024);
                out[7] = float((.17 + .83 * night) * (brake || blink ? 1.18 : 1.));
                if (wet)
                    gleam(x, y, depth, location.y, {front ? .79 : 1., out[5], out[6]}, power * 1.31);
                if (used == batch)
                    submit();
            }
        }
    }
    submit();
    if (wet && daylight < .82) {
        for (auto point : s.urban.lights) {
            auto p = vec(point) - eye;
            double depth = p.Dot(v.z);
            if (depth < 5. || depth > 137. || rays == batch)
                continue;
            double x = p.Dot(v.x) / (depth * v.sx);
            double y = p.Dot(v.y) / (depth * v.sy);
            gleam(x, y, depth, 6.37, {1., .684, .402}, (.82 - daylight) * 1.72);
        }
    }
    if (rays) {
        if (!drawing)
            renderToVertexTexture();
        primary.bindColorOnly();
        glBindVertexArray(blank);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_ONE_MINUS_DST_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
        glints.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, primary.depth);
        glints.set("surfaceDepth", 0);
        glints.set("pixelSize", 2.f / primary.w, 2.f / primary.h);
        glints.set("vertical", V{v.x.y / v.sx, v.y.y / v.sy, v.z.y});
        glUniform4fv(glints.get("emit[0]"), rays * 2, &streak[0][0]);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, rays);
        ++stats.calls;
        drawing = true;
    }
    if (drawing) {
        glDisable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_TRUE);
    }
}

// Reuse the already resolved camera depth. Each instance shades only the
// projected footprint. Work per road pixel no longer grows linearly with
// the number of occupied bays in the surrounding district.
void Render::tyreShadows(const Scene& scene, const View& v) {
    constexpr int slots = 48;
    float data[slots][16];
    int count = 0;
    bool touched = false;
    const double cutoff = stats.quality == 2 ? 97. : stats.quality == 1 ? 76. : 55.;
    const double fadeFrom = .68 * cutoff;
    auto submit = [&] {
        if (!count)
            return;
        if (!touched) {
            primary.bindColorOnly();
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_CULL_FACE);
            glEnable(GL_BLEND);
            // Preserve the wet-road and moving-body classification in A.
            glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
            sample(0, primary.depth);
            glBindVertexArray(blank);
            chassisAO.use();
            chassisAO.set("roadDepth", 0);
            chassisAO.set("slope", float(v.sx), float(v.sy));
            touched = true;
        }
        glUniform4fv(chassisAO.get("car[0]"), count * 4, data[0]);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, count);
        ++stats.calls;
        count = 0;
    };
    auto stamp = [&](const StreetMotor& a) {
        V d = a.pos - v.pos;
        const double distance2 = d.Dot(d);
        if (distance2 >= cutoff * cutoff)
            return;
        const auto& skin = a.skin;
        const bool bus = skin.bus(), cycle = skin.bicycle(), tracks = skin.plant();
        if (!v.visible(a.pos, bus ? 7.25 : cycle ? 1.4 : 4.1))
            return;
        auto gear = Game::roadGear(skin);
        V box = skin.size();
        V side = unit(a.up.Cross(-forward(a.yaw)));
        V travel = a.up.Cross(side);
        // Road handling uses idealised axles. The mesh in the salvage yard
        // includes an open door in its bounding box. Centre the contact
        // patch on the actual tyres, including the asymmetric service rigs.
        if (bus) {
            V front = Scene::AxleRig::hub(LowFloorBus, 1), rear = Scene::AxleRig::hub(LowFloorBus, 3);
            d -= travel * ((front.z + rear.z) * .5);
            gear.halfTrack = .5 * (front.x + rear.x);
            gear.halfBase = .5 * (rear.z - front.z);
            gear.radius = front.y;
        } else if (tracks) {
            d += travel * .092;
        } else if (!skin.survey() && skin.body() == MotorSkin::Inspection) {
            d += side * .22 + travel * .11;
            gear.halfTrack = .532;
            gear.halfBase = 1.318;
            gear.radius = .309;
            box.x = 1.42;
            box.z = 4.24;
        } else if (skin.body() == MotorSkin::Flatbed) {
            d += travel * .11;
            gear.halfTrack = .716;
            gear.halfBase = 1.354;
            gear.radius = .355;
        }
        auto* row = data[count++];
        auto store = [&](V p, double k) {
            *row++ = float(p.Dot(v.x));
            *row++ = float(p.Dot(v.y));
            *row++ = float(p.Dot(v.z));
            *row++ = float(k);
        };
        store(d, smooth((cutoff - sqrt(distance2)) / (cutoff - fadeFrom)));
        store(side, box.x * .5);
        store(travel, box.z * .5);
        *row++ = float(gear.halfTrack);
        *row++ = float(gear.halfBase);
        *row++ = float(gear.radius);
        *row = tracks ? 2.f : cycle ? 1.f : 0.f;
        if (count == slots)
            submit();
    };
    for (const auto& a : scene.contactCars)
        stamp(a);
    const auto& bays = scene.urban.bays;
    for (size_t i = 0; i < bays.size(); ++i)
        if (!scene.stalls.empty[i])
            stamp(bays[i]);
    submit();
    if (touched) {
        glDisable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_DEPTH_TEST);
        sample(0, 0);
        primary.bind();
    }
}
} // namespace tide
