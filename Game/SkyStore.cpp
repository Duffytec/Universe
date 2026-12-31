#include "Render.h"
#include "Kerr.h"
#include <chrono>
#include <stdexcept>
#include <thread>
namespace tide {
namespace {
int slotFor(int side) {
    return side == 2 ? 4 : 1 + side;
}
void discard(GLuint& id) {
    if (id)
        glDeleteTextures(1, &id);
    id = 0;
}
} // namespace
Render::SkySlot::Transfer::Transfer(const Catalog& cat, const fs::path& path, int side)
    : chart(cat, side), field(loadSidereal(path)) {}
void Render::bindChartSky() const {
    for (int i = 0; i < 3; ++i)
        sample(i, tex[i]);
    bindRays(tex[3]);
}
void bindRays(GLuint tex) {
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
}
void setRayFrame(const Program& program) {
    program.set("bending", 3);
    EchoObserver f(V(echoRadius, 0., 0.));
    ShadowExtent edge(f);
    RayCone aim = observedCone(edge.axis, cos(edge.radius), f.spin);
    program.set("diskMetric", V(echoSpin, stableOrbit, 65536. / massTime));
    program.set("seaFrame", V(f.lapse, f.drag, f.radius * f.eastScale));
    program.set("seaAim", V(aim.axis.x, aim.axis.z, -f.spin.z));
}
Render::KerrAtlas::~KerrAtlas() {
    glDeleteFramebuffers(1, &target);
    glDeleteTextures(1, &rim);
}
void Render::KerrAtlas::solve(GLuint& table, const EchoObserver& f, V axis, GLuint triangle, bool mobile) {
    double r = f.radius, mu = f.normal.y;
    if (table && (!mobile || (std::abs(radius - r) < .00016 * r && std::abs(latitude - mu) < .00014 &&
                              (axis - disk).GetSquaredLength() < 1.6e-8)))
        return;
    // One analytic double root per azimuth. At a new location upload only
    // 1.25 KiB, never any full-screen result. Escape and both disk surfaces
    // are integrated together in a single render pass.
    if (!target)
        glGenFramebuffers(1, &target);
    if (!table) {
        glGenTextures(1, &table);
        bindRays(table);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA16F, width, height, 2, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    bindRays(0);
    glActiveTexture(GL_TEXTURE0);
    if (!rim)
        rim = texture(GL_R32F, GL_FLOAT, GL_RED, height, 1, nullptr, false, false);
    else
        glBindTexture(GL_TEXTURE_2D, rim);
    // Rotation about the pole changes the tilted disk but leaves the
    // capture boundary invariant. Northern and southern cuts also match.
    if (!mobile || radius < 0. || std::abs(radius - r) > .0000001 || std::abs(latitude - mu) > .0000001) {
        std::array<float, height> critical;
        static_assert(height % 4 == 0);
        for (int j = 0; j < height / 4; ++j) {
            double ray = sin((j + .5) * 2. * pi / height);
            critical[j] = critical[height / 2 - 1 - j] = float(CriticalCurve(f, ray).angle);
            critical[height / 2 + j] = critical[height - 1 - j] = float(CriticalCurve(f, -ray).angle);
        }
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, height, 1, GL_RED, GL_FLOAT, critical.data());
    }
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    const GLenum outputs[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    for (int k = 0; k < 2; ++k)
        glFramebufferTextureLayer(GL_FRAMEBUFFER, outputs[k], table, 0, k);
    glDrawBuffers(2, outputs);
    if (!updates && glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Kerr light path layers");
    glViewport(0, 0, width, height);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    shader.use();
    shader.set("rim", 0);
    shader.set("observer", V(r, mu, f.a));
    shader.set("axis", axis);
    shader.set("frame", V(f.lapse, f.drag, r * f.eastScale));
    glBindVertexArray(triangle);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    for (auto id : outputs)
        glFramebufferTextureLayer(GL_FRAMEBUFFER, id, 0, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    ++updates;
    if (!mobile)
        radius = -1.;
    if (mobile) {
        radius = r;
        latitude = mu;
        disk = axis;
    }
}
void Render::loadSky(int side, bool required) {
    if (side < 0 || side > 2)
        throw std::runtime_error("Unknown sky");
    auto& entry = skies[side];
    auto& layer = tex[slotFor(side)];
    entry.lastUse = glfwGetTime();
    if (!entry.pending()) {
        if (layer)
            return;
        // Preparing the sky doesn't touch GL or mutate the catalogue.
        // Flight can request one CPU job in advance of a visible portal.
        auto policy = side == 0 && std::thread::hardware_concurrency() < 4
                          ? std::launch::deferred
                          : std::launch::async | std::launch::deferred;
        entry.task = std::async(policy, [cat = skyCatalogue, path = skyFolder, side] {
            return std::make_unique<SkySlot::Transfer>(*cat, path, side);
        });
        if (!required)
            return;
    }
    GLenum format = side ? GL_RGB : GL_RGBA, storage = side ? GL_RGB8 : GL_RGBA8;
    if (!entry.adding) {
        if (!required && entry.task.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        entry.adding = entry.task.get();
        auto& chart = entry.adding->chart;
        glActiveTexture(GL_TEXTURE0);
        // Immutable storage avoids a second complete driver-side copy
        // on cards that shadow a sequence of glTexSubImage calls.
        if ((GLEW_VERSION_4_2 || GLEW_ARB_texture_storage) && glTexStorage2D) {
            glGenTextures(1, &layer);
            glBindTexture(GL_TEXTURE_2D, layer);
            glTexStorage2D(GL_TEXTURE_2D, 1, storage, chart.width(), chart.height());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        } else
            layer =
                texture(storage, GL_UNSIGNED_BYTE, format, chart.width(), chart.height(), nullptr, true, false);
    }
    auto& upload = *entry.adding;
    auto& chart = upload.chart;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, layer);
    // One strip per preflight frame. A cross-system save, a chart or a
    // visible mouth must get a complete image even on its very first draw.
    while (upload.strip < chart.count()) {
        int j = upload.strip++;
        chart.compose(upload.field, j, upload.pixels);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, j * SkyBands::rows, chart.width(), SkyBands::rows, format,
                        GL_UNSIGNED_BYTE, upload.pixels.data());
        if (!required)
            return;
    }
    // The sea, map icon and both wormhole mouths share one sky.
    if (side == 1 && !tex[3]) {
        lightPaths.solve(tex[3], EchoObserver(V(orbitM * massKm, 0., 0.)), unit(V(.13, 1., .093)), blank,
                         false);
    }
    entry.adding.reset();
    checkGL("observer sky");
}
void Render::retireSkies(int keep, double now) {
    // Keep the home sky. Don't thrash when toggling a map or a trial.
    for (int i = 1; i <= 2; ++i) {
        auto& slot = skies[i];
        if (i == keep || slot.lastUse < 0. || now - slot.lastUse <= 8.)
            continue;
        // A discarded future must never block the interactive frame.
        if (slot.task.valid() && slot.task.wait_for(std::chrono::seconds(0)) == std::future_status::timeout)
            continue;
        slot = SkySlot{};
        discard(tex[slotFor(i)]);
        if (i == 1) {
            discard(tex[3]);
            discard(nullOrbits);
        }
    }
}
void Render::selectSky(const Game& g, double pixelAngle) {
    int requested = 0;
    if (g.system || g.orbit() || g.powered() || g.mode == Mode::Ship) {
        requested = g.system ? g.system : g.destination();
        bool visible = g.system || g.transit();
        if (!visible && g.deep()) {
            // Same angular cutoff as saturnGate, with a guard band.
            double distance = length(saturnMouth(g.earth) - g.cruisePos);
            visible = distance * (.1 * pixelAngle) <= mouthKm;
        }
        if (requested)
            loadSky(requested, visible);
    }
    if (g.system == 1 && g.deep()) {
        EchoObserver frame(g.cruisePos);
        // Rotate to the meridian of this observer. The spin axis remains
        // vertical. The emissive sheet has a small fixed inclination.
        V east = frame.east;
        if (east.Dot(east) < .5)
            east = {0., 0., -1.};
        V disk = unit(V(.113, 1., -.218));
        V axis = {disk.Dot(east.Cross(V(0., 1., 0.))), disk.y, -disk.Dot(east)};
        lightPaths.solve(nullOrbits, frame, axis, blank, true);
    }
    if (skies[1].lastUse >= 0. || skies[2].lastUse >= 0.)
        retireSkies(requested, glfwGetTime());
}
} // namespace tide
