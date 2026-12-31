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
    bool drawing = false;
    auto submit = [&] {
        if (!used)
            return;
        if (!drawing) {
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
                if (used == batch)
                    submit();
            }
        }
    }
    submit();
    if (drawing) {
        glDisable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_TRUE);
    }
}
} // namespace tide
