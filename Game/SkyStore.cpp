#include "Render.h"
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
    : chart(cat, side), field(loadSidereal(path)) {
    if (side == 1) {
        rays = rayAtlas();
        bending = opticalTable();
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
    if (side == 1) {
        if (!nullOrbits) {
            nullOrbits =
                texture(GL_R32F, GL_FLOAT, GL_RED, lensWidth, lensHeight, upload.rays.data(), false, false);
            if (!required)
                return;
        }
        tex[3] = texture(GL_R16F, GL_FLOAT, GL_RED, columns, angles + 1, upload.bending.data(), false, false);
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
    if (skies[1].lastUse >= 0. || skies[2].lastUse >= 0.)
        retireSkies(requested, glfwGetTime());
}
} // namespace tide
