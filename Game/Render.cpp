#include "ArtInput.h"
#include "Render.h"
#include "RearLens.h"
#include "Windscreen.h"
#include "TextureUpload.h"
#include "NightStreets.h"
#include "StreetSight.h"
#include "Suburbs.h"
#include "Wharf.h"
#include "Forecourt.h"
#include <cstring>
#include "Spectrum.h"
#include "Optics.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <sstream>
#include <thread>

#include "RangeDeck.h"
namespace tide {
void renderToVertexTexture() {
    // llvmpipe 26 can fetch last frame's depth in a vertex shader after an
    // FBO switch. The fragment sampler already observes the new image.
    // Explicitly order the affected resources only on that software path.
    static const bool software = [] {
        const auto* id = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        return id && std::strstr(id, "llvmpipe");
    }();
    if (!software)
        return;
    if ((GLEW_VERSION_4_2 || GLEW_ARB_shader_image_load_store) && glMemoryBarrier)
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
    else if ((GLEW_VERSION_4_5 || GLEW_ARB_texture_barrier) && glTextureBarrier)
        glTextureBarrier();
}
void checkGL(const char* where) {
    auto e = glGetError();
    if (e != GL_NO_ERROR)
        throw std::runtime_error(std::string(where) + " GL error " + std::to_string(e));
}
void Program::init(fs::path dir, const char* vs, const char* ps, bool field) {
    submit(dir, vs, ps, field);
    link();
}
void Program::submit(const fs::path& dir, const char* vs, const char* ps, bool field, bool probeWater,
                     const char* variant) {
    context = std::string(vs) + " / " + ps;
    if (variant)
        context += std::string(" / ") + variant;
    double startTime = glfwGetTime();
    auto compile = [&](GLenum type, const char* name) {
        std::ifstream in(dir / name);
        if (!in)
            throw std::runtime_error("Missing shader: " + std::string(name));
        std::ostringstream buf;
        buf << in.rdbuf();
        auto s = buf.str();
        if (variant && type == GL_FRAGMENT_SHADER)
            s.insert(s.find('\n') + 1, std::string("#define ") + variant + "\n");
        if (field)
            s.insert(s.find('\n') + 1, "#define HEIGHTFIELD\n");
        if (type == GL_FRAGMENT_SHADER && std::string(vs) == "water.vert")
            s.insert(s.find('\n') + 1, "#define TIDAL_GRID\n");
        for (const std::string include :
             {"nearby.glsl",      "beam.glsl",    "stellar.glsl",   "planet_color.glsl", "mars.glsl",
              "optics.glsl",      "waves.glsl",   "swash.glsl",     "ocean.glsl",        "air.glsl",
              "throat.glsl",      "lola.glsl",    "altimeter.glsl", "survey.glsl",       "facade.glsl",
              "lettering.glsl",   "avenue.glsl",  "skyline.glsl",   "lamps.glsl",        "depth.glsl",
              "measurement.glsl", "horizon.glsl", "gantry.glsl",    "rain.glsl",         "parking.glsl"}) {
            std::string marker = "#include \"" + include + "\"";
            auto at = s.find(marker);
            if (at == std::string::npos)
                continue;
            std::ifstream common(dir / include);
            if (!common)
                throw std::runtime_error("Missing " + include);
            std::ostringstream body;
            body << common.rdbuf();
            s.replace(at, marker.size(), body.str());
        }
        const char* p = s.c_str();
        GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &p, nullptr);
        glCompileShader(shader);
        return shader;
    };
    id = glCreateProgram();
    GLuint v = compile(GL_VERTEX_SHADER, vs), p = compile(GL_FRAGMENT_SHADER, ps);
    glAttachShader(id, v);
    glAttachShader(id, p);
    if (std::string(vs) == "meter.vert") {
        const char* variables[] = {"distances"};
        glTransformFeedbackVaryings(id, 1, variables, GL_INTERLEAVED_ATTRIBS);
    } else if (std::string(vs) == "press.vert") {
        const char* variables[] = {"pressed", "coating"};
        glTransformFeedbackVaryings(id, 2, variables, GL_INTERLEAVED_ATTRIBS);
    } else if (probeWater && std::string(vs) == "world.vert") {
        const char* variables[] = {"P", "N"};
        glTransformFeedbackVaryings(id, 2, variables, GL_INTERLEAVED_ATTRIBS);
    } else if (probeWater && std::string(vs) == "regolith.vert") {
        const char* variables[] = {"pos"};
        glTransformFeedbackVaryings(id, 1, variables, GL_INTERLEAVED_ATTRIBS);
    } else if (probeWater) {
        const char* variables[] = {"wavePos", "breaker"};
        glTransformFeedbackVaryings(id, 2, variables, GL_INTERLEAVED_ATTRIBS);
    }
    glLinkProgram(id);
    glDeleteShader(v);
    glDeleteShader(p);
    initTime = glfwGetTime() - startTime;
}
bool Program::pending() const {
    if (!GLEW_ARB_parallel_shader_compile)
        return false;
    GLint ready = GL_FALSE;
    glGetProgramiv(id, GL_COMPLETION_STATUS_ARB, &ready);
    return !ready;
}
void Program::link() {
    double startTime = glfwGetTime();
    GLint ok = 0;
    glGetProgramiv(id, GL_LINK_STATUS, &ok);
    GLuint shaders[2]{};
    GLsizei count = 0;
    glGetAttachedShaders(id, 2, &count, shaders);
    if (!ok) {
        std::string error = context;
        for (int j = 0; j < count; ++j) {
            char reason[4096]{};
            glGetShaderInfoLog(shaders[j], sizeof reason, nullptr, reason);
            error += "\n";
            error += reason;
        }
        char log[4096]{};
        glGetProgramInfoLog(id, sizeof log, nullptr, log);
        throw std::runtime_error(error + "\n" + log);
    }
    for (int j = 0; j < count; ++j)
        glDetachShader(id, shaders[j]);
    GLint n = 0;
    glGetProgramiv(id, GL_ACTIVE_UNIFORMS, &n);
    for (int i = 0; i < n; i++) {
        char symbol[128];
        GLsizei size;
        GLenum type;
        glGetActiveUniform(id, i, 128, nullptr, &size, &type, symbol);
        uniforms[symbol] = glGetUniformLocation(id, symbol);
    }
    initTime += glfwGetTime() - startTime;
}
void Program::frame(const char* name, V x, V y, V z) const {
    F a[] = {floats(x), floats(y), floats(z)};
    glUniformMatrix3fv(get(name), 1, GL_FALSE, &a[0].x);
}
GLuint texture(GLint internal, GLenum type, GLenum format, int w, int h, const void* pixels, bool repeat,
               bool mip) {
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, format, type, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    if (mip)
        glGenerateMipmap(GL_TEXTURE_2D);
    return id;
}
void sample(int slot, GLuint tex) {
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, tex);
}
// The local sky of the remote mouth must rotate even when seen from
// Saturn. The deep-flight ray is already in the catalogue frame.
static void remoteSky(const Program& program, const Game& g) {
    int side = g.system ? g.system : g.destination();
    if (!side || program.get("remoteBasis") < 0)
        return;
    auto axes = remoteFrame(side, g.earth);
    if (side == 2 && g.system == 2 && !g.orbit()) {
        const auto tangent = surveyTangent(g.skyLocation());
        axes = {axes.global(tangent.x), axes.global(tangent.y), axes.global(tangent.z)};
    }
    program.frame("remoteBasis", axes.x, axes.y, axes.z);
    if (side == 2)
        program.set("localDwarf", axes.local(unit(-positionOf(12, g.earth))));
}
void Render::Background::release() {
    if (target)
        glDeleteFramebuffers(1, &target);
    if (hemisphere)
        glDeleteTextures(1, &hemisphere);
    samples = 0;
    hemisphere = target = 0;
    stamped = -1.e12;
}
bool Render::Background::update(const Game& g, int quality, GLuint triangle, const GLuint* sky) {
    // Keep the high-water mark until we leave the shoreline. Adaptive quality can oscillate.
    int n = std::max(samples, quality == 2 ? 2048 : quality ? 1536 : 1024);
    seen = glfwGetTime();
    bool refresh = false;
    if (!hemisphere || samples != n) {
        release();
        samples = n;
        glActiveTexture(GL_TEXTURE5);
        hemisphere = texture(GL_R11F_G11F_B10F, GL_UNSIGNED_INT_10F_11F_11F_REV, GL_RGB, n, n / 4, nullptr,
                             false, false);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glGenFramebuffers(1, &target);
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hemisphere, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Incomplete sea reflection atlas");
    }
    // At the inner edge the bright gas moves less than half a texel
    // in four seconds at 2048 samples per revolution.
    if (std::abs(stamped - g.earth) >= 4.) {
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        glViewport(0, 0, n, n / 4);
        for (int i = 0; i < 3; i++)
            sample(i, sky[i]);
        bindRays(sky[3]);
        sample(5, 0);
        glDisable(GL_CULL_FACE);
        auto& map = programs[Gloss];
        map.use();
        map.set("diskPhase", float(fmod(g.earth / 65536., 1.)));
        remoteSky(map, g);
        glBindVertexArray(triangle);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glEnable(GL_CULL_FACE);
        stamped = g.earth;
        refresh = true;
    }
    return refresh;
}
void PlanetMaps::assign(const Program& program) {
    program.set("planetLuma", 10);
    program.set("planetChroma", 11);
    program.set("rings", 12);
    program.set("earthLayers", 14);
    // All variants using air.glsl, including transform-feedback probes,
    // must move the array off the default 2D sampler on unit zero.
    program.set("overflight", 15);
}
void PlanetMaps::init(const fs::path& data) {
    // Slots 10..12 stay bound for the lifetime of the renderer. Each array
    // shares one mip chain across the chart and the flight programs.
    ArtInput in(data / "planets.bin");
    auto read = [&](void* to, size_t count) {
        if (!in.read(static_cast<char*>(to), std::streamsize(count)))
            throw std::runtime_error("Missing or incomplete planets.bin");
    };
    char magic[8];
    read(magic, 8);
    if (std::string(magic, 8) != "FTPLAN02")
        throw std::runtime_error("Incorrect planet atlas");
    GLint unpack;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpack);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    constexpr int layers = 9;
    std::vector<uint8_t> buffer;
    glGenTextures(2, resources);
    for (int channel = 0; channel < 2; ++channel) {
        constexpr auto target = GL_TEXTURE_2D_ARRAY;
        glActiveTexture(GL_TEXTURE10 + channel);
        glBindTexture(target, resources[channel]);
        glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        int width = channel ? 384 : 1536, height = width / 2;
        for (int level = 0;; ++level) {
            size_t bytes = layers * (channel ? width * height * 2 : ((width + 3) / 4) * ((height + 3) / 4) * 8);
            buffer.resize(bytes);
            read(buffer.data(), bytes);
            if (channel)
                glTexImage3D(target, level, GL_RG8, width, height, layers, 0, GL_RG, GL_UNSIGNED_BYTE,
                             buffer.data());
            else
                glCompressedTexImage3D(target, level, GL_COMPRESSED_RED_RGTC1, width, height, layers, 0,
                                       GLsizei(bytes), buffer.data());
            if (width == 1 && height == 1)
                break;
            width = std::max(1, width / 2);
            height = std::max(1, height / 2);
        }
    }
    glActiveTexture(GL_TEXTURE12);
    buffer.resize(2048 * 4);
    read(buffer.data(), buffer.size());
    resources[2] = texture(GL_RGBA8, GL_UNSIGNED_BYTE, GL_RGBA, 2048, 1, buffer.data(), false, true);
    glPixelStorei(GL_UNPACK_ALIGNMENT, unpack);
    glActiveTexture(GL_TEXTURE0);
    if (in.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Unexpected planet atlas length");
    // Share the same RGTC1 storage across charts, cruise, air and lunar views.
    // Upload one image at a time. No second full 4K staging area.
    constexpr GLenum target = GL_TEXTURE_2D_ARRAY;
    ArtInput lights(data / "night.bin");
    std::ifstream clouds(data / "clouds.bin", std::ios::binary);
    glActiveTexture(GL_TEXTURE14);
    glGenTextures(1, &resources[3]);
    glBindTexture(target, resources[3]);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    for (int i = 0; i <= 12; ++i) {
        int w = 4096 >> i, h = std::max(1, 2048 >> i);
        GLsizei size = ((w + 3) / 4) * ((h + 3) / 4) * 8;
        buffer.resize(size);
        glCompressedTexImage3D(target, i, GL_COMPRESSED_RED_RGTC1, w, h, 2, 0, 2 * size, nullptr);
        for (int layer = 0; layer < 2; ++layer) {
            std::istream& source =
                layer ? static_cast<std::istream&>(clouds) : static_cast<std::istream&>(lights);
            if (!source.read(reinterpret_cast<char*>(buffer.data()), size))
                throw std::runtime_error(layer ? "Missing or incomplete clouds.bin"
                                               : "Missing or incomplete night.bin");
            if (layer == 1 && i == CloudAtlas::level)
                cloudsAbove.initialise(buffer);
            glCompressedTexSubImage3D(target, i, 0, 0, layer, w, h, 1, GL_COMPRESSED_RED_RGTC1, size,
                                      buffer.data());
        }
    }
    if (lights.peek() != EOF || clouds.peek() != EOF)
        throw std::runtime_error("Unexpected Earth overlay length");
    glActiveTexture(GL_TEXTURE0);
    checkGL("Planet maps");
}
void PlanetMaps::earth(const Program& program, double elapsed) const {
    // Slot 14 is also used for the lunar material pass. Rebind for each view.
    glActiveTexture(GL_TEXTURE14);
    glBindTexture(GL_TEXTURE_2D_ARRAY, resources[3]);
    glActiveTexture(GL_TEXTURE0);
    // 11.6 m/s at the equator. Keep the period independent of the short shader clock.
    program.set("cloudPhase", float(Weather::phase(elapsed)));
}
void TargetBuffer::resize(int width, int height, bool shadowOnly, bool readableDepth, bool compactDepth) {
    if (w == width && h == height)
        return;
    w = width;
    h = height;
    if (colorOnly) {
        glDeleteFramebuffers(1, &colorOnly);
        colorOnly = 0;
    }
    if (!fb)
        glGenFramebuffers(1, &fb);
    bind();
    glDeleteTextures(1, &tex);
    if (shadowOnly) {
        tex = texture(compactDepth ? GL_DEPTH_COMPONENT16 : GL_DEPTH_COMPONENT24, GL_UNSIGNED_INT,
                      GL_DEPTH_COMPONENT, w, h, nullptr, false, false);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, tex, 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
    } else {
        tex = texture(coordinates ? GL_RGBA32F : GL_RGBA8, coordinates ? GL_FLOAT : GL_UNSIGNED_BYTE, GL_RGBA,
                      w, h, nullptr, false, false);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        sampledDepth = readableDepth;
        if (readableDepth) {
            glDeleteTextures(1, &depth);
            depth =
                texture(GL_DEPTH_COMPONENT24, GL_UNSIGNED_INT, GL_DEPTH_COMPONENT, w, h, nullptr, false, false);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
        } else {
            if (!depth)
                glGenRenderbuffers(1, &depth);
            glBindRenderbuffer(GL_RENDERBUFFER, depth);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        }
    }
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Incomplete render target");
}
// A second attachment for the same color texture. Lit pixels can consult
// the resolved surface depth without sampling an active depth attachment.
void TargetBuffer::bindColorOnly() {
    if (!colorOnly) {
        glGenFramebuffers(1, &colorOnly);
        glBindFramebuffer(GL_FRAMEBUFFER, colorOnly);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Incomplete light target");
    } else
        glBindFramebuffer(GL_FRAMEBUFFER, colorOnly);
}
TargetBuffer::~TargetBuffer() {
    glDeleteFramebuffers(1, &colorOnly);
    glDeleteFramebuffers(1, &fb);
    if (sampledDepth)
        glDeleteTextures(1, &depth);
    else
        glDeleteRenderbuffers(1, &depth);
    glDeleteTextures(1, &tex);
}
View::View(const Game& g, int w, int h, const Pilot* camera) {
    auto p = camera ? *camera : g.observer();
    pos = p.pos;
    // The pilot eye is also the fallback when the camera boom hits a wall.
    // A micro quad's entire tracking boom is shorter than half a metre.
    exterior = g.airborneCamera() || g.relay.connected ||
               (g.following() && length(pos - g.eye()) > (g.mode == Mode::Drone ? .001 : .45));
    x = right(p.yaw);
    z = forward(p.yaw, p.pitch);
    y = x.Cross(z);
    if ((g.mode == Mode::Car || g.sailing()) && !exterior) {
        double bank = g.sailing() ? g.helmPod()->bank * .72 * cos(g.panSurface)
                                  : (g.roadBank * .68 + g.motion.roll * .9) * cos(g.panSurface);
        V side = x * cos(bank) + y * sin(bank);
        y = side.Cross(z);
        x = side;
    }
    if (((g.mode == Mode::Drone && !exterior) || g.airborneCamera()) && g.quad.live) {
        auto& d = g.quad;
        double a = d.fpv ? d.cameraPitch() : g.drone.pitch;
        auto q = d.optics(a);
        if (d.impact > .001) {
            double e = d.impact * d.impact * .047;
            q = q * Quaternion::axis({e * sin(g.proper * 63.), 0., e * sin(g.proper * 87.)});
        }
        x = q.turn({1, 0, 0});
        y = q.turn({0, 1, 0});
        z = q.turn({0, 0, -1});
    }
    if (g.onThrusters() ||
        ((g.powered() || g.entering() || g.deep() || g.transit() || g.phase == Phase::Space) &&
         g.flight.valid)) {
        x = g.flight.attitude.turn({1, 0, 0});
        y = g.flight.attitude.turn({0, 1, 0});
        z = g.flight.attitude.turn({0, 0, -1});
    }
    if (g.tracking()) {
        auto t = g.trackingView();
        x = t.x;
        y = t.y;
        z = t.z;
    }
    if (g.orbit() && g.freeLook) {
        auto [yaw, tilt] = g.sightAngles();
        V horizontal = x * sin(yaw) + z * cos(yaw);
        x = x * cos(yaw) - z * sin(yaw);
        z = horizontal * cos(tilt) + y * sin(tilt);
        y = x.Cross(z);
    }
    if (g.atPanel()) {
        z = z * cos(DeckPlate::pitch) - y * sin(DeckPlate::pitch);
        y = x.Cross(z);
    }
    if (g.transit()) {
        double u = g.pathPhase(), e = g.vibration();
        double r = e * (.026 * sin(7 * pi * u) + .0021 * sin(g.proper * 39.));
        V a = x * cos(r) + y * sin(r);
        y = y * cos(r) - x * sin(r);
        x = a;
    }
    double ground = g.sailing() && !exterior ? 41.5 : g.system == 1 ? 41. : 33.;
    if (!camera && g.roadSeat() && g.cycling() && !exterior && !g.sensing())
        ground = 42.;
    if (g.mode == Mode::Drone && g.quad.fpv && !exterior)
        ground = 43.;
    double orbit = g.orbit() ? 1. : g.mode == Mode::Ship ? smooth((pos.y - 160.) / 4800.) : 0.;
    sy = tan(pi / 180. * (ground + (35. - ground) * orbit));
    if (!camera && ((g.mode == Mode::Drone && !exterior) || g.airborneCamera()) && g.quad.blend > 0. &&
        !g.quad.fpv && (!g.sensing() || (g.airborneCamera() && !g.kit.mount)))
        sy /= 1. + (g.quad.focal - 1.) * smooth(g.quad.blend);
    // The finder can contain a shadow larger than a cockpit window.
    // Stereographic projection preserves circles even beyond a 180° field.
    spherical = g.system == 1 && g.deep() && g.freeLook;
    if (spherical) {
        double shadow = acos(std::clamp(g.shadowCone().cosine, -1., 1.));
        double field = std::clamp(shadow * 1.48, 35. * pi / 180., 2.71);
        sy = tan(.5 * field) / g.magnification;
    } else if (g.orbit() && g.freeLook)
        sy /= g.magnification;
    if (!camera && g.sensing()) {
        sy /= g.kit.zoom;
        if (RearLens::live(g)) {
            const RearLens unit(g);
            pos = unit.pos;
            x = -unit.rightAxis;
            z = unit.back * cos(RearLens::pitch) - unit.up * sin(RearLens::pitch);
            y = x.Cross(z);
            sy = 1.08 / g.kit.zoom;
            exterior = true;
        } else if (g.kit.mount) {
            // Stabilized roof, rear and downward lenses share the actual
            // view and visibility pass. No hidden second camera render.
            const auto& a = g.airborneCamera() ? g.drone : g.active();
            pos = g.eye();
            double pitch = -.11, reach = 1.03;
            if (g.airborneCamera())
                pitch = g.drone.pitch;
            else if (g.roadSeat()) {
                auto size = g.roadSkin().size();
                pos = a.pos + V{0., std::max(2.05, size.y + .24) + g.motion.heave, 0.};
                if (g.roadSkin().survey()) {
                    V head = forward(a.yaw, g.roadPitch + g.motion.pitch), axle = right(a.yaw);
                    double roll = g.roadBank + g.motion.roll;
                    V up = axle.Cross(head) * cos(roll) - axle * sin(roll);
                    pos = a.pos + up * 1.892 + V{0., g.motion.heave, 0.};
                }
                reach = size.z * .54 + .18;
                pitch += g.roadPitch;
            } else if (g.mode == Mode::Car) {
                // The SEV roof is above a seated navigator. Put the stabilized
                // head above the shell and the nadir lens beyond the bumper.
                const auto& shell = stock(g.luna.landed ? Sev : Prospector);
                double roof = shell.centre.y + .5 * shell.span.y;
                pos = a.pos + V{0., std::max(2.18, roof + .34) + g.motion.heave, 0.};
                reach = std::abs(shell.centre.z) + .5 * shell.span.z + .35;
            } else if (g.mode == Mode::Drone)
                pitch = g.drone.pitch;
            else if (g.sailing())
                pos.y += .86;
            else
                pitch = a.pitch;
            if (g.kit.mount != 3 && g.mode == Mode::Car && !g.airborneCamera()) {
                // The same wide lens is available in RGB and mobile scans.
                double wide = g.kit.path ? 1. : saturate((1. - g.kit.zoom) * 4.);
                pitch -= .169 * wide;
                if (g.kit.path)
                    sy /= .75;
            }
            const double yaw = a.yaw + (g.kit.mount == 2 ? pi : 0.);
            if (g.kit.mount == 3) {
                pitch = -pi * .5;
                if (g.mode != Mode::Drone && !g.airborneCamera())
                    pos += forward(a.yaw) * reach;
            }
            x = right(yaw);
            z = forward(yaw, pitch);
            y = x.Cross(z);
            exterior = g.mode != Mode::Foot && g.mode != Mode::Drone;
        }
    }
    sx = sy * double(w) / h;
    nx = sqrt(1 + sx * sx);
    ny = sqrt(1 + sy * sy);
}
bool View::visible(V c, double r) const {
    V v = c - pos;
    double d = v.Dot(z);
    if (spherical) {
        double limit = 2. * atan(hypot(sx, sy)) + asin(saturate(r / std::max(r + .00001, length(v))));
        return limit >= pi || d >= length(v) * cos(limit);
    }
    if (d < -r || (rear && d > 315. + r))
        return false;
    return std::abs(v.Dot(x)) <= d * sx + r * nx && std::abs(v.Dot(y)) <= d * sy + r * ny;
}
bool View::project(V p, double& u, double& v) const {
    V d = p - pos;
    double f = d.Dot(z);
    if (spherical)
        f += length(d);
    u = d.Dot(x) / (std::max(f, .01) * sx);
    v = d.Dot(y) / (std::max(f, .01) * sy);
    return f > .05 && std::abs(u) < .97 && std::abs(v) < .95;
}
void Render::installMesh(int k, const Geometry& data) {
    glBindVertexArray(vao[k]);
    glBindBuffer(GL_ARRAY_BUFFER, mesh[k]);
    glBufferData(GL_ARRAY_BUFFER, data.vertices.size() * sizeof(PackedVertex), data.vertices.data(),
                 GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_SHORT, GL_TRUE, sizeof(PackedVertex), nullptr);
    glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, sizeof(PackedVertex), reinterpret_cast<void*>(6));
    glVertexAttribPointer(7, 3, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(PackedVertex), reinterpret_cast<void*>(9));
    for (auto id : {0, 1, 7})
        glEnableVertexAttribArray(id);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, faces[k]);
    size_t total = data.indices.size() + data.detail[0].size() + data.detail[1].size();
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, total * 2,
                 total == data.indices.size() ? data.indices.data() : nullptr, GL_STATIC_DRAW);
    if (k >= FirstDesign) {
        size_t pos = data.indices.size() * 2;
        if (total > data.indices.size())
            glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, pos, data.indices.data());
        for (int i = 0; i < 2; ++i) {
            const auto& elements = data.detail[i];
            auto& level = reduced[k][i];
            level.offset = pos;
            level.count = int(elements.size());
            if (level.count)
                glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, pos, elements.size() * 2, elements.data());
            pos += 2 * elements.size();
        }
    }
    meshCount[k] = int(data.indices.size());
}
void Render::surfaceMaterials(const fs::path& assets) {
    std::ifstream file(assets / "data" / "soil.bin", std::ios::binary);
    constexpr auto surface = GL_TEXTURE_2D_ARRAY;
    constexpr int layers = 7;
    char head[8];
    if (!file.read(head, 8) || std::string(head, 8) != "FTSOIL02")
        throw std::runtime_error("Missing surface layers");
    glGenTextures(2, soil);
    TextureUpload upload;
    for (int channel = 0; channel < 2; ++channel) {
        glActiveTexture(GL_TEXTURE13 + channel);
        glBindTexture(surface, soil[channel]);
        glTexParameteri(surface, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(surface, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        if (GLEW_EXT_texture_filter_anisotropic)
            glTexParameterf(surface, GL_TEXTURE_MAX_ANISOTROPY_EXT, 2.f);
        for (int lod = 0; lod < 10; ++lod) {
            auto storage = channel   ? GL_COMPRESSED_RG_RGTC2
                           : useDxt1 ? GL_COMPRESSED_RGB_S3TC_DXT1_EXT
                                     : GL_RGB8;
            upload.load(file, storage, lod, 512 >> lod, layers);
        }
    }
    if (file.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Unexpected surface material data");
    glActiveTexture(GL_TEXTURE0);
    checkGL("surface materials");
}
void Render::loadFleet(const fs::path& assets) {
    ArtInput f(assets / "data" / "fleet.bin");
    char header[4];
    uint32_t count = 0;
    auto read = [&](uint32_t& n) { return bool(f.read(reinterpret_cast<char*>(&n), 4)); };
    if (!f.read(header, 4) || !read(count) || count != firstVehicle - Sedan)
        throw std::runtime_error("Invalid fleet");
    bool levels = std::string(header, 4) == "FTM2";
    if (!levels && std::string(header, 4) != "FTM1")
        throw std::runtime_error("Missing or invalid fleet.bin");
    Geometry d;
    for (int k = Sedan; k < firstVehicle; ++k) {
        uint32_t nv = 0, ni = 0;
        if (!read(nv) || !read(ni) || nv > 65535 || ni > 200000 || ni % 3 || nv < 3 || ni < 3)
            throw std::runtime_error("Invalid model counts");
        uint32_t n = ni;
        if (levels) {
            for (auto& level : reduced[k]) {
                uint32_t size;
                if (!read(size) || size > ni || size % 3u != 0)
                    throw std::runtime_error("Invalid detail level");
                level.offset = sizeof(uint16_t) * n;
                level.count = int(size);
                n += size;
            }
        }
        d.vertices.resize(nv);
        d.indices.resize(n);
        if (!f.read(reinterpret_cast<char*>(d.vertices.data()), nv * sizeof(PackedVertex)) ||
            !f.read(reinterpret_cast<char*>(d.indices.data()), n * 2) ||
            *std::max_element(d.indices.begin(), d.indices.end()) >= nv)
            throw std::runtime_error("Corrupt fleet mesh");
        installMesh(k, d);
        meshCount[k] = int(ni);
    }
    if (f.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Unexpected trailing geometry");
}
size_t Render::design(int k, const Game& g, size_t groups) {
    const int slot = k - FirstDesign;
    const auto& item = g.work.library.at(slot).mesh;
    const auto& pattern = item->pattern;
    const auto copies = item->copies();
    if (cached[slot].lock() != item) {
        installMesh(k, *item);
        ++designUploads;
        cached[slot] = item;
        patternCapacity[slot] = 0;
        reflected[slot] = std::any_of(pattern.begin(), pattern.end(), [](const auto& offset) {
            int id = offset[3] / 2;
            return id == 1 || id == 2 || id == 4 || id == 7;
        });
        for (int j = 2; j <= 6; ++j)
            glVertexAttribDivisor(j, GLuint(copies));
        if (pattern.empty()) {
            glDisableVertexAttribArray(10);
            glBindBuffer(GL_ARRAY_BUFFER, repeats[slot]);
            glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_STATIC_DRAW);
        }
    }
    if (!pattern.empty() && patternCapacity[slot] < groups) {
        // ax..material advance once per assembly. A single static offset
        // stream repeats for its sub-parts. Grow only on increased visibility.
        std::vector<Geometry::Offset> offsets;
        offsets.reserve(groups * copies);
        for (size_t j = 0; j < groups; ++j)
            offsets.insert(offsets.end(), pattern.begin(), pattern.end());
        glBindVertexArray(vao[k]);
        glBindBuffer(GL_ARRAY_BUFFER, repeats[slot]);
        glBufferData(GL_ARRAY_BUFFER, offsets.size() * sizeof(Geometry::Offset), offsets.data(),
                     GL_STATIC_DRAW);
        glVertexAttribPointer(10, 4, GL_SHORT, GL_FALSE, sizeof(Geometry::Offset), nullptr);
        glVertexAttribDivisor(10, 1);
        glEnableVertexAttribArray(10);
        patternCapacity[slot] = groups;
        ++patternUploads;
    }
    return copies;
}
void Render::init(const fs::path& assets, const Catalog& catalog, const std::function<void(int)>& progress) {
    fs::path path = assets / "shaders";
    shaderPath = path;
    // Finish the weather tables before requesting the home sky so the
    // shader compiler has at most one other CPU job to contend with.
    const auto policy = std::thread::hardware_concurrency() >= 4 ? std::launch::async | std::launch::deferred
                                                                 : std::launch::deferred;
    struct Tables {
        Sidereal noise, sources, clouds;
    };
    auto tables =
        std::async(policy, [&catalog] { return Tables{waves(512), sharpSources(catalog), cloudCells()}; });
    static constexpr const char* skyMode[] = {"SKY_EARTH",      "SKY_NIGHT",  "SKY_RED",   "SKY_ORBIT",
                                              "SKY_CRUISE",     "SKY_TUNNEL", "SKY_GLOSS", "SKY_MARS",
                                              "SKY_PORT_PATCH", "SKY_TIDE"};
    static_assert(std::size(skyMode) == Background::Count);
    for (int i = 0; i < Background::Count; ++i)
        background.programs[i].submit(path, i >= Background::PortPatch ? "water.vert" : "screen.vert",
                                      "sky.frag", false, false, skyMode[i]);
    lightPaths.shader.submit(path, "screen.vert", "kerr.frag");
    dome.program.submit(path, "screen.vert", "cloud.frag");
    mist.submit(path, "mist.vert", "mist.frag");
    moonMesh.map.submit(path, "screen.vert", "luna_map.frag");
    moonMesh.shader.submit(path, "regolith.vert", "regolith.frag");
    jet.submit(path, "exhaust.vert", "exhaust.frag");
    running.submit(path, "running.vert", "running.frag");
    spray.submit(path, "spray.vert", "spray.frag");
    rotor.submit(path, "rotor.vert", "rotor.frag");
    // The added links only narrow the fragment program. Geometry,
    // textures, shadow shaders and material parameters stay shared.
    if (specializeEarth) {
        earthSolids.submit(path, "world.vert", "world.frag", false, false, "EARTH_VIEW");
        earthLand.submit(path, "world.vert", "world.frag", true, false, "EARTH_VIEW");
    }
    world.submit(path, "world.vert", "world.frag");
    vehicle.submit(path, "world.vert", "vehicle.frag");
    press.shader.submit(path, "press.vert", "depth.frag");
    leaves.submit(path, "grove.vert", "grove.frag");
    shadow.submit(path, "world.vert", "depth.frag");
    shore.submit(path, "shore.vert", "depth.frag");
    post.submit(path, "screen.vert", "post.frag");
    wetPost.submit(path, "screen.vert", "post.frag", false, false, "WET_GLASS");
    showers.submit(path, "shower.vert", "shower.frag");
    rear.glass.submit(path, "mirror.vert", "mirror.frag");
    chassisAO.submit(path, "contact.vert", "contact.frag");
    glints.submit(path, "glints.vert", "glints.frag");
    sensor.meter.submit(path, "meter.vert", "depth.frag");
    sensor.scan.submit(path, "screen.vert", "scan.frag");
    sensor.guard.submit(path, "guard.vert", "depth.frag");
    sensor.lens.submit(path, "screen.vert", "field.frag");
    sensor.cloud.submit(path, "returns.vert", "returns.frag");
    terrainProgram.submit(path, "world.vert", "world.frag", true);
    terrainShadow.submit(path, "world.vert", "depth.frag", true);
    progress(2);
    {
        auto data = meshes();
        for (int i = 0; i < 4; i++)
            scenes[i].build(i);
        scenes[4].system = 4;
        skyline = texture(GL_R8, GL_UNSIGNED_BYTE, GL_RED, 512, 512, scenes[0].skyline().data(), false, true);
        glGenVertexArrays(1, &blank);
        glGenBuffers(Count, mesh);
        glGenBuffers(Count, faces);
        glGenBuffers(Count, instances);
        glGenBuffers(maxBlueprints, repeats);
        glGenVertexArrays(Count, vao);
        for (int i = 0; i < Count; i++) {
            batch[i].reserve(i < Sedan ? 2048 : 24);
            glBindVertexArray(vao[i]);
            glBindBuffer(GL_ARRAY_BUFFER, mesh[i]);
            meshCount[i] = int(data[i].size());
            glBufferData(GL_ARRAY_BUFFER, meshCount[i] * sizeof(Vertex), data[i].data(), GL_STATIC_DRAW);
            for (int j = 0; j < 2; j++) {
                glVertexAttribPointer(j, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                      reinterpret_cast<void*>(sizeof(F) * j));
                glEnableVertexAttribArray(j);
            }
            glBindBuffer(GL_ARRAY_BUFFER, instances[i]);
            for (int j = 0; j < 5; j++) {
                glVertexAttribPointer(2 + j, j == 4 ? 4 : 3, GL_FLOAT, GL_FALSE, sizeof(Instance),
                                      reinterpret_cast<void*>(sizeof(F) * j));
                glEnableVertexAttribArray(j + 2);
                glVertexAttribDivisor(j + 2, 1);
            }
        }
    }
    loadFleet(assets);
    loadVehicles(assets);
    loadWalls(assets);
    grove.init(assets / "data", useDxt5);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    {
        const auto maps = tables.get();
        tex[0] = texture(GL_RGBA8, GL_UNSIGNED_BYTE, GL_RGBA, 512, 512, maps.noise.data(), true, true);
        tex[6] = texture(GL_RGBA8, GL_UNSIGNED_BYTE, GL_RGBA, cellCount, cellCount / 2, maps.sources.data(),
                         true, false);
        dome.createVolume(maps.clouds);
    }
    skyCatalogue = &catalog;
    skyFolder = assets / "data";
    loadSky(0, false);
    // All three local landscapes reuse the same indexed patch for depth and colour.
    struct Sample {
        float height;
        F normal;
    };
    static_assert(sizeof(Sample) == 4 * sizeof(float));
    std::array<GLushort, side * side * 6> index;
    int at = 0;
    for (int z = 0; z < side; ++z)
        for (int x = 0; x < side; ++x) {
            int i = z * (side + 1) + x, j = i + side + 1;
            for (int k : {i, j, i + 1, i + 1, j, j + 1})
                index[at++] = GLushort(k);
        }
    std::array<GridPoint, (side + 1) * (side + 1)> local;
    for (int j = 0; j <= side; ++j)
        for (int i = 0; i <= side; ++i)
            local[j * (side + 1) + i] = {GLushort(i), GLushort(j)};
    {
        constexpr int site = 1;
        std::vector<Sample> terrain(terrainN * terrainN);
        // Sample the extra border once, so normals match at shared edges.
        {
            constexpr int stride = terrainN + 2;
            std::vector<double> height(stride * stride);
            auto metres = [](int i) { return (i - terrainN / 2) * spacing; };
            for (int z = -1; z <= terrainN; ++z)
                for (int x = -1; x <= terrainN; ++x)
                    height[(z + 1) * stride + x + 1] = surfaceHeight(site, metres(x), metres(z));
            for (int z = 0; z < terrainN; ++z)
                for (int x = 0; x < terrainN; ++x) {
                    int i = (z + 1) * stride + x + 1;
                    V n(height[i - 1] - height[i + 1], 2 * spacing, height[i - stride] - height[i + stride]);
                    terrain[z * terrainN + x] = {float(height[i]), floats(unit(n))};
                }
        }
        for (int v = 0; v < grid; ++v) {
            for (int u = 0; u < grid; ++u) {
                int base = side * (v * terrainN + u);
                float lo = terrain[base].height, hi = lo;
                for (int z = 0; z <= side; ++z)
                    for (int x = 0; x <= side; ++x) {
                        float h = terrain[base + z * terrainN + x].height;
                        lo = std::min(lo, h);
                        hi = std::max(hi, h);
                    }
                constexpr double half = side * spacing * .5;
                double x = (side * u - terrainN / 2) * spacing, z = (side * v - terrainN / 2) * spacing;
                terrainBounds[site - 1][v * grid + u] = {{x + half, (double(lo) + hi) * .5, z + half},
                                                         length({half, (double(hi) - lo) * .5, half}) + .001,
                                                         {GLushort(side * u), GLushort(side * v)}};
            }
        }
        elevation[site - 1] =
            texture(GL_RGBA32F, GL_FLOAT, GL_RGBA, terrainN, terrainN, terrain.data(), false, false);
    }
    constexpr int page = Landscape::samples * Landscape::rows;
    landAtlas = texture(GL_RGBA32F, GL_FLOAT, GL_RGBA, page, page, nullptr, false, false);
    roadAtlas = texture(GL_RGBA8_SNORM, GL_BYTE, GL_RGBA, page, page, nullptr, false, false);
    streamLand(View(Game{}, 1280, 720));
    glGenVertexArrays(1, &landVao);
    glBindVertexArray(landVao);
    glGenBuffers(1, &landMesh);
    glBindBuffer(GL_ARRAY_BUFFER, landMesh);
    glBufferData(GL_ARRAY_BUFFER, sizeof(local), local.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_UNSIGNED_SHORT, GL_FALSE, sizeof(GridPoint), nullptr);
    glEnableVertexAttribArray(0);
    glGenBuffers(1, &landOrigins);
    glBindBuffer(GL_ARRAY_BUFFER, landOrigins);
    glVertexAttribPointer(1, 2, GL_UNSIGNED_SHORT, GL_FALSE, sizeof(GridPoint), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribDivisor(1, 1);
    // Curved spacing puts most samples near the observer and the breaking zone.
    glGenVertexArrays(1, &oceanVAO);
    glBindVertexArray(oceanVAO);
    glGenBuffers(1, &oceanIndex);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, oceanIndex);
    std::vector<GLushort> sea;
    for (int z = 0; z < 224; z++)
        for (int x = 0; x < 192; x++) {
            int p = z * 193 + x;
            for (int v : {p, p + 193, p + 1, p + 1, p + 193, p + 194})
                sea.push_back(GLushort(v));
        }
    oceanIndices = int(sea.size());
    for (int z = 0; z < 96; z++)
        for (int x = 0; x < 96; x++) {
            int p = z * 97 + x;
            for (int v : {p, p + 97, p + 1, p + 1, p + 97, p + 98})
                sea.push_back(GLushort(v));
        }
    localIndices = int(sea.size()) - oceanIndices;
    rippleField = texture(GL_RG16F, GL_FLOAT, GL_RG, Ripples::side, Ripples::side, nullptr, false, false);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sea.size() * sizeof(GLushort), sea.data(), GL_STATIC_DRAW);
    progress(3);
    planets.init(assets / "data");
    surfaceMaterials(assets);
    snow = packedMap(assets / "data" / "snow.bc7", 1024, 1024, 11, true);
    spectrum = texture(GL_RGBA16F, GL_FLOAT, GL_RGBA, thermalSamples, 1, makeSpectrum().data(), false, false);
    landscape = packedMap(assets / "data" / "range.bc7", 3072, 512, 3, false);
    atlas = packedMap(assets / "data" / "earth.bc7", 2048, 1024, 12, false);
    {
        std::ifstream f(assets / "data" / "air.bin", std::ios::binary);
        std::vector<unsigned short> table(320 * 160 * 4);
        if (!f.read(reinterpret_cast<char*>(table.data()), table.size() * 2) || f.peek() != EOF)
            throw std::runtime_error("Incomplete air column table");
        airTable = texture(GL_RGBA16F, GL_HALF_FLOAT, GL_RGBA, 320, 160, table.data(), false, false);
        glActiveTexture(GL_TEXTURE15);
        overflight = packedMap(assets / "data" / "overflight.bin", 512, 512, 10, false, 4);
        glActiveTexture(GL_TEXTURE0);
        lunarTiles.path = assets / "data" / "selene.bin";
    }
    glBindVertexArray(landVao);
    glGenBuffers(1, &landIndex);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, landIndex);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, index.size() * sizeof(GLushort), index.data(), GL_STATIC_DRAW);
    auto verifyMesh = [](GLuint vao, GLuint index, int count) {
        glBindVertexArray(vao);
        GLint id = 0, size = 0;
        glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &id);
        if (GLuint(id) != index)
            throw std::runtime_error("Missing mesh indices");
        glGetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &size);
        if (size != int(sizeof(GLushort)) * count)
            throw std::runtime_error("Inconsistent mesh index count");
    };
    verifyMesh(landVao, landIndex, int(index.size()));
    verifyMesh(oceanVAO, oceanIndex, oceanIndices + localIndices);
    glBindVertexArray(blank);
    progress(4);
    loadSky(0, true);
    {
        std::vector<uint8_t> land(2048 * 1024);
        std::ifstream src(assets / "data" / "earth.spans", std::ios::binary);
        if (!src)
            throw std::runtime_error("Missing coastline data");
        uint16_t s[3];
        size_t count = 0;
        while (src.read(reinterpret_cast<char*>(s), sizeof(s))) {
            if (s[0] >= 1024 || s[1] > s[2] || s[2] > 2048)
                throw std::runtime_error("Invalid coastline");
            auto first = land.begin() + 2048 * s[0];
            std::fill(first + s[1], first + s[2], 255);
            ++count;
        }
        if (count != 5921)
            throw std::runtime_error("Short coast data");
        tex[5] = texture(GL_R8, GL_UNSIGNED_BYTE, GL_RED, 2048, 1024, land.data(), true, true);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    progress(5);
    // Queue all shader jobs before doing any blocking status queries. This
    // lets the driver link in parallel with terrain and starfield generation.
    auto link = [&](Program& p) {
        while (p.pending()) {
            progress(5);
            glfwWaitEventsTimeout(.008);
        }
        p.link();
    };
    double queueStart = glfwGetTime();
    for (Program* p : {&moonMesh.map, &moonMesh.shader,   &rotor,          &jet,         &spray,
                       &running,      &terrainShadow,     &terrainProgram, &leaves,      &world,
                       &vehicle,      &press.shader,      &shadow,         &shore,       &post,
                       &mist,         &dome.program,      &sensor.scan,    &sensor.lens, &sensor.cloud,
                       &sensor.meter, &lightPaths.shader, &wetPost,        &showers,     &glints,
                       &rear.glass,   &sensor.guard,      &chassisAO})
        link(*p);
    if (specializeEarth) {
        link(earthSolids);
        link(earthLand);
    }
    for (auto& shader : background.programs)
        link(shader);
    background.waits = glfwGetTime() - queueStart;
    for (auto* pr : {&world, &terrainProgram, &vehicle, &earthSolids, &earthLand}) {
        if (!pr->id)
            continue;
        pr->use();
        pr->set("sunBlocks", 5);
        pr->set("shadow", 1);
        pr->set("noiseMap", 0);
        pr->set("skyline", 6);
        if (pr == &vehicle) {
            pr->set("skin", 7);
            continue;
        }
        pr->set("snowMap", 3);
        pr->set("trackField", 15);
        pr->set("streetGlow", 10);
        pr->set("soilColor", 13);
        pr->set("soilSlope", 14);
        if (pr == &terrainProgram || pr == &earthLand) {
            pr->set("elevation", 2);
            pr->set("spacing", float(spacing));
            pr->set("horizonLeaves", 4);
            pr->set("roads", 8);
            pr->set("pavingMap", 11);
            pr->set("rootMap", 9);
        } else {
            pr->set("wallColor", 8);
            pr->set("wallGlass", 9);
        }
    }
    terrainShadow.use();
    terrainShadow.set("elevation", 2);
    terrainShadow.set("spacing", float(spacing));
    leaves.use();
    leaves.set("shadow", 1);
    leaves.set("noiseMap", 0);
    leaves.set("leaf", 4);
    leaves.set("crown", 5);
    glUniform4fv(leaves.get("bounds[0]"), 63, grove.rects.data());
    auto configure = [](Program& backdrop) {
        backdrop.use();
        backdrop.set("noiseMap", 0);
        backdrop.set("skyA", 1);
        backdrop.set("skyB", 2);
        setRayFrame(backdrop);
        backdrop.set("mirrorMap", 4);
        backdrop.set("skyC", 5);
        backdrop.set("coast", 6);
        backdrop.set("planet", core);
        backdrop.set("rad", float(radius));
        backdrop.set("throat", float(throat));
        backdrop.set("hole", blackHole);
        backdrop.set("mouth", gate);
        backdrop.set("relief", 7);
        backdrop.set("terrain", 7);
        backdrop.set("earthRaster", 8);
        auto ref = earthFrame(0.);
        backdrop.frame("portAxes", ref.geographic(ref.x), ref.geographic(ref.y), ref.geographic(ref.z));
        backdrop.set("airProfile", 13);
        backdrop.set("spectrumTable", 9);
        PlanetMaps::assign(backdrop);
        backdrop.set("rippleField", 9);
    };
    dome.program.use();
    dome.program.set("noiseMap", 0);
    dome.program.set("sculpture", 1);
    configure(mist);
    for (auto& shader : background.programs)
        configure(shader);
    mark(GpuMarkers::Overlay);
    for (auto* p : {&post, &wetPost}) {
        p->use();
        p->set("image", 0);
        p->set("depthMap", 1);
    }

    glGenQueries(8, queries);
    checkGL("Renderer startup");
}
// Moon detail shares the harbour overflight slot. The two local regions
// never overlap. Read off-thread, then upload at most 512 KiB per frame in
// 4-row aligned stripes. A lower mip remains visible until all layers of the
// next level are complete. Tests may wait explicitly for a settled view.
bool Render::MoonTiles::update(bool visible, bool wait) {
    if (fallback)
        return false;
    auto release = [&] {
        if (handle)
            glDeleteTextures(1, &handle);
        handle = 0;
        level = 12;
        offset = 0;
    };
    // Drop the GPU allocation immediately, but let an in-flight strip
    // finish in the background. Never join a running producer in play.
    if (!visible || (stream && stream->cancelled())) {
        release();
        if (stream) {
            stream->cancel();
            if (!wait && !stream->exhausted())
                return false;
            stream.reset();
        }
        if (!visible)
            return false;
    }
    if (level < 0) {
        if (stream && (wait || stream->exhausted()))
            stream.reset();
        return true;
    }
    if (!stream)
        stream = std::make_unique<LunarLight>(path, lolaBlocks());
    do {
        auto packet = stream->poll(wait);
        if (!packet) {
            if (stream->exhausted()) {
                // A truncated file cannot leave a partially defined texture
                // in use on a later visit.
                stream.reset();
                release();
                fallback = true;
                return false;
            }
            break;
        }
        glActiveTexture(GL_TEXTURE15);
        constexpr GLenum target = GL_TEXTURE_2D_ARRAY;
        if (!handle) {
            glGenTextures(1, &handle);
            glBindTexture(target, handle);
            glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, 12);
            glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        } else
            glBindTexture(target, handle);
        for (int i = 0; i < packet->count; ++i) {
            auto& s = packet->spans[i];
            const int pitch = (s.w + 3) / 4 * 8;
            if (!s.y && !s.layer)
                glCompressedTexImage3D(target, s.level, GL_COMPRESSED_RED_RGTC1, s.w, s.h, 3, 0,
                                       pitch * ((s.h + 3) / 4) * 3, nullptr);
            glCompressedTexSubImage3D(target, s.level, 0, s.y, s.layer, s.w, s.rows, 1, GL_COMPRESSED_RED_RGTC1,
                                      GLsizei(s.size), packet->pixels.data() + s.offset);
            offset += s.size;
            if (s.y + s.rows == s.h && s.layer == 2) {
                glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, s.level);
                level = s.level - 1;
            }
        }
        glActiveTexture(GL_TEXTURE0);
        stream->consume();
        if (level < 0) {
            if (wait || stream->exhausted())
                stream.reset();
            break;
        }
    } while (wait);
    return level < 7;
}
void Render::GpuMarkers::enable() {
    for (auto& item : slots)
        glGenQueries(Steps, item.id);
}
Render::GpuMarkers::Trace Render::GpuMarkers::collect(int n) const {
    Trace t{};
    auto& s = slots[n];
    GLuint64 last = 0;
    for (int j = 0; j < Steps; ++j)
        if ((s.touched >> j) & 1u) {
            GLuint64 current = 0;
            glGetQueryObjectui64v(s.id[j], GL_QUERY_RESULT, &current);
            if (j > 0 && current >= last)
                t[j - 1] = double(current - last) * 1.e-6;
            last = current;
        }
    if (s.leavesFirst)
        std::swap(t[Terrain - 1], t[Canopy - 1]);
    return t;
}
Render::GpuMarkers::~GpuMarkers() {
    for (auto& s : slots)
        if (s.id[0])
            glDeleteQueries(Steps, s.id);
}
void Render::begin() {
    // A blueprinted mesh may be shared across games suspended for a
    // trial. Release buffers once the last library drops its reference.
    for (int i = 0; i < maxBlueprints; ++i) {
        int k = FirstDesign + i;
        if (!meshCount[k] || !cached[i].expired())
            continue;
        glBindVertexArray(vao[k]);
        for (GLuint buffer : {mesh[k], faces[k], repeats[i]}) {
            glBindBuffer(GL_ARRAY_BUFFER, buffer);
            glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_STATIC_DRAW);
        }
        glDisableVertexAttribArray(10);
        glBindVertexArray(blank);
        patternCapacity[i] = meshCount[k] = 0;
        for (auto& lod : reduced[k])
            lod.count = 0;
        cached[i].reset();
    }
    stats.projectors = 0;
    stats.driverLights = stats.mainBeam = 0.f;
    cityDraw.represented = cityDraw.uploaded = 0;
    quayDraw.represented = quayDraw.uploaded = 0;
    if (topo.dem || topo.layers)
        topo.releaseCold(glfwGetTime());
    if (pending[current]) {
        GLint ready = 0;
        glGetQueryObjectiv(queries[current], GL_QUERY_RESULT_AVAILABLE, &ready);
        if (ready) {
            GLuint64 ns;
            glGetQueryObjectui64v(queries[current], GL_QUERY_RESULT, &ns);
            stats.gpu = double(ns) * 1.e-6;
            pending[current] = false;
        }
    }
    drawQuery = !pending[current];
    if (drawQuery)
        glBeginQuery(GL_TIME_ELAPSED, queries[current]);
}
void Render::finish() {
    if (drawQuery) {
        glEndQuery(GL_TIME_ELAPSED);
        pending[current] = true;
    }
    current = (current + 1) % 8;
}
// A texel covers 8 metres. Road edges, yards and extruded roof silhouettes
// are rasterised when the camera leaves this half-kilometre neighbourhood.
// There is no entry per building in the terrain shader.
void Render::shadeStreets(const Scene::Urban& cache, V eye) {
    if (cache.pages.empty() && (!cache.yard[7] || flat(eye, {}) < 3800.)) {
        surroundings = false;
        return;
    }
    surroundings = true;
    auto stale = [&](V p, double extent) {
        return std::max(std::abs(p.x - eye.x), std::abs(p.z - eye.z)) >= extent;
    };
    const bool far = !streetArea || stale(streetCentre, 471.);
    const bool close = !yardAtlas.live || stale(yardAtlas.centre, 88.);
    if (!far && !close)
        return;
    constexpr int edge = StreetAtlas::edge, base = StreetAtlas::rows;
    static_assert(edge == streetSpan / 8 && base == 962 && YardCover::side == 576, "pavingMap UV layout");
    glActiveTexture(GL_TEXTURE11);
    if (!streetArea) {
        streetArea =
            texture(GL_RG8, GL_UNSIGNED_BYTE, GL_RG, edge, base + YardWindow::extent, nullptr, false, false);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    } else
        glBindTexture(GL_TEXTURE_2D, streetArea);
    if (close) {
        V focus{std::round(eye.x / 64.) * 64., 0., std::round(eye.z / 64.) * 64.};
        yardAtlas.update(cache.pages, focus, [](int x, int y, int w, int h, const YardCover::Pixel* data) {
            glTexSubImage2D(GL_TEXTURE_2D, 0, x, base + y, w, h, GL_RG, GL_UNSIGNED_BYTE, data);
        });
    }
    if (!far) {
        glActiveTexture(GL_TEXTURE0);
        return;
    }
    streetCentre = {std::round(eye.x / 384.) * 384., 0.,
                    std::round((eye.z - townOffset) / 384.) * 384. + townOffset};
    Junctions crossings;
    for (auto& page : cache.pages)
        crossings.project(*page, streetCentre);
    crossings.markings(streetCentre);
    static_assert(YardWindow::extent + Junctions::side <= edge);
    glTexSubImage2D(GL_TEXTURE_2D, 0, YardWindow::extent, base, Junctions::side, Junctions::side, GL_RG,
                    GL_UNSIGNED_BYTE, crossings.grid.data());
    streetAtlas.update(cache.pages, streetCentre,
                       [](int x, int y, int w, int h, const StreetAtlas::Pixel* data) {
                           glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RG, GL_UNSIGNED_BYTE, data);
                       });
    glActiveTexture(GL_TEXTURE0);
}
// The town map contains roof elevation and a filtered description of streets
// for distant terrain pixels. It depends on the town, never the camera origin.
// Build coarse shadow casters in town coordinates at the same time.
void Render::shadeTown(const Scene::Urban& cache, V eye) {
    const auto& t = cache.district;
    const bool wide = stats.quality > 0 && !cache.pages.empty();
    if (!t.exists() && !wide) {
        townSun = {};
        streetScale = 0.;
        return;
    }
    const double width =
        std::max(1024., 2. * std::max(t.halfX(), t.halfZ()) + (residential(t) ? 2. * fringeWidth : 56.));
    if (t.exists() && (!neighbourhood || mappedTown != t.p)) {
        mappedTown = t.p;
        townAxis = t.u / width;
        townSun = {};
        silhouettes.clear();
        using Cell = std::array<uint8_t, 2>;
        int edge = width > 1520. ? 1024 : 512;
        std::vector<Cell> pixels(edge * edge);
        auto bin = [&](double p) { return std::clamp(int(std::round(edge * (.5 + p / width))), 0, edge); };
        auto slab = [&](double l, double r, double s, double e, uint8_t surface) {
            int left = bin(l), right = bin(r), bottom = bin(e);
            for (int z = bin(s); z < bottom; ++z) {
                auto* row = pixels.data() + z * edge;
                for (int k = left; k < right; ++k)
                    row[k][1] = surface;
            }
        };
        for (int j = -t.nz; j < t.nz; ++j)
            for (int i = -t.nx; i < t.nx; ++i) {
                if (!t.occupied(i, j))
                    continue;
                auto plan = blockPlan(t, i, j);
                double left = t.xStreet(i), right = t.xStreet(i + 1), north = t.zStreet(j),
                       south = t.zStreet(j + 1);
                double along = t.mainWidth(j);
                double l = !i ? along : 3.58, r = i == -1 ? along : 3.58;
                double n = !j ? 4.84 : 3.51, s = j == -1 ? 4.84 : 3.51;
                // Shared edges end at the same texel. Code 255 is tarmac, 144
                // stone, 61 planted land. Zero means leave the relief untouched.
                slab(left - l, right + r, north - n, south + s, 255);
                slab(left + l, right - r, north + n, south - s, 144);
                bool lawn =
                    std::none_of(plan.lots.begin(), plan.lots.begin() + plan.count, [](const Parcel& lot) {
                        return lot.use != Use::House && lot.use != Use::Park;
                    });
                if (lawn)
                    slab(left + l + 2.5, right - r - 2.5, north + n + 2.5, south - s - 2.5, 61);
                for (int k = 0; k < plan.count; ++k) {
                    const auto& lot = plan.lots[k];
                    V p = t.local(lot.base);
                    if (lot.use == Use::Park) {
                        slab(p.x - lot.size.x * .5, p.x + lot.size.x * .5, p.z - lot.size.z * .5,
                             p.z + lot.size.z * .5, parking(lot) ? 217 : 61);
                        continue;
                    }
                    auto shape = structure(lot);
                    for (int m = 0; m < shape.count(); ++m) {
                        const auto& seg = shape.masses[m];
                        V mid = p + seg.base, half = seg.size * .5;
                        int x = bin(mid.x - half.x), x1 = bin(mid.x + half.x);
                        int z0 = bin(mid.z - half.z), z1 = bin(mid.z + half.z);
                        uint8_t value = uint8_t(std::clamp(int(std::round(seg.roof())), 0, 255));
                        for (int z = z0; z < z1; ++z) {
                            for (int u = x; u < x1; ++u)
                                pixels[z * edge + u][0] =
                                    lot.shell == Exterior::Ordinary
                                        ? value
                                        : uint8_t(round(roofHeight(lot, ((u + .5) / edge - .5) * width - p.x,
                                                                   ((z + .5) / edge - .5) * width - p.z)));
                        }
                        V a = t.u * mid.x + t.v * mid.z + V(0., mid.y + half.y, 0.);
                        silhouettes.push_back({floats(a),
                                               floats(t.u * seg.size.x),
                                               {0.f, float(seg.size.y), 0.f},
                                               floats(t.v * seg.size.z),
                                               {},
                                               0.f});
                    }
                }
            }
        if (residential(t)) {
            auto edgeMap = suburbs(t);
            const double pixel = width / edge;
            for (const auto& garden : edgeMap->plots) {
                const auto& lot = garden.lot;
                V c = t.local(lot.base);
                V u = garden.u, v = garden.v;
                V p = lot.base - t.p + V(0., lot.size.y * .5, 0.);
                silhouettes.push_back({floats(p),
                                       floats(u * lot.size.x),
                                       {0.f, float(lot.size.y), 0.f},
                                       floats(v * lot.size.z),
                                       {},
                                       0.f});
                int right = bin(c.x + 16.), bottom = bin(c.z + 16.);
                for (int y = bin(c.z - 16.); y < bottom; ++y)
                    for (int x = bin(c.x - 16.); x < right; ++x) {
                        V d = t.u * ((x + .5) * pixel - .5 * width - c.x) +
                              t.v * ((y + .5) * pixel - .5 * width - c.z);
                        double a = std::abs(d.Dot(u)) - .5 * lot.size.x;
                        double b = std::abs(d.Dot(v)) - .5 * lot.size.z;
                        if (std::max(a, b) > 4.)
                            continue;
                        auto& mask = pixels[y * edge + x];
                        if (mask[1] < 128)
                            mask[1] = lot.use == Use::House ? 54 : 99;
                        if (a < 0. && b < 0.) {
                            double height = roofHeight(lot, d.Dot(u), d.Dot(v), pixel * .41);
                            if (height > 0.)
                                mask[0] = uint8_t(std::clamp(c.y + height, 1., 254.));
                        }
                    }
            }
            for (const auto& st : edgeMap->streets)
                for (size_t k = 1; k < st.path.size(); ++k) {
                    V a = t.local(st.path[k - 1]), b = t.local(st.path[k]);
                    V axis = b - a;
                    axis.y = 0.;
                    double factor = 1. / std::max(.001, axis.Dot(axis));
                    int right = bin(std::max(a.x, b.x) + 6.), bottom = bin(std::max(a.z, b.z) + 6.);
                    for (int y = bin(std::min(a.z, b.z) - 6.); y < bottom; ++y)
                        for (int x = bin(std::min(a.x, b.x) - 6.); x < right; ++x) {
                            V d((x + .5) * pixel - .5 * width - a.x, 0., (y + .5) * pixel - .5 * width - a.z);
                            d -= axis * saturate(d.Dot(axis) * factor);
                            auto& surface = pixels[y * edge + x][1];
                            if (d.Dot(d) < laneWidth * laneWidth)
                                surface = 255;
                            else if (d.Dot(d) < 26.)
                                surface = std::max(surface, uint8_t(141));
                        }
                }
        }
        glActiveTexture(GL_TEXTURE6);
        if (!neighbourhood || edge != skylineSize) {
            glDeleteTextures(1, &neighbourhood);
            skylineSize = edge;
            neighbourhood = texture(GL_RG8, GL_UNSIGNED_BYTE, GL_RG, edge, edge, pixels.data(), false, true);
        } else {
            glBindTexture(GL_TEXTURE_2D, neighbourhood);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, edge, edge, GL_RG, GL_UNSIGNED_BYTE, pixels.data());
            glGenerateMipmap(GL_TEXTURE_2D);
        }
    }
    // In a measured city many streets lie outside the rotated town plan.
    // Reuse the same 16-bit depth texture and sampler for both groups of
    // buildings. The dynamic inset still handles cars, trees and fittings.
    const V s = groundLight;
    if (s.y < .047) {
        townSun = {};
        return;
    }
    const int edge = wide ? (stats.quality == 2 ? 1536 : 1024) : skylineSize * 3 / 2;
    const bool shifted =
        wide && (std::abs(eye.x - shadowCentre.x) > 278. || std::abs(eye.z - shadowCentre.z) > 278.);
    if (!shifted && wide == (streetScale > 0.) && edge == districtShade.w &&
        (s - townSun).GetSquaredLength() < .00000196)
        return;
    townSun = s;
    const V up(0., 1., 0.);
    const V u = wide ? V(1., 0., 0.) : t.u, v = wide ? V(0., 0., 1.) : t.v;
    V x = u - up * (s.Dot(u) / s.y), y = -v + up * (s.Dot(v) / s.y);
    const double span = wide ? edge * 1.75 : width;
    const auto townCount = silhouettes.size(), first = t.exists() ? size_t(0) : townCount;
    const V reference = t.exists() ? t.p : cache.origin;
    if (wide) {
        // Snap to an integral number of texels. Moving the camera a few
        // metres or crossing a floating origin cannot move a shadow edge.
        if (shifted || !streetScale) {
            double x0 = std::round(eye.x / 112.) * 112., z0 = std::round(eye.z / 112.) * 112.;
            shadowCentre = {x0, std::round(std::max(0., naturalElevation(x0, z0)) / 32.) * 32. + 64., z0};
        }
        streetScale = 1. / span;
        // Use the published stream only. Walking into a loaded page must
        // never make a synchronous request for more distant scenery.
        // Project both bounds. Buildings below the reference plane cast
        // toward the sun in this chart even on a perfectly flat street.
        const V slope = s / s.y;
        const V delta = cache.origin - reference;
        for (auto& group : cache.blocks) {
            if (group.shape != Box)
                continue;
            V d = group.midpoint() - shadowCentre;
            V half = group.rx ? group.extents() : V(group.radius);
            if (std::abs(d.y) > 384. + half.y ||
                std::abs(d.x - d.y * slope.x) > span * .5 + half.x + std::abs(slope.x) * half.y ||
                std::abs(d.z - d.y * slope.z) > span * .5 + half.z + std::abs(slope.z) * half.y)
                continue;
            for (int i = group.first; i < group.first + group.count; ++i) {
                const auto& a = cache.parts[i];
                if (a.mat < float(Masonry) || a.mat >= float(GravelRoof) || a.y.y < 2.9f)
                    continue;
                // Skip the town cells already covered by their full plan.
                auto centre = V(a.center.x, a.center.y, a.center.z) + delta;
                if (t.exists() && std::abs(centre.Dot(t.u)) < t.halfX() &&
                    std::abs(centre.Dot(t.v)) < t.halfZ())
                    continue;
                silhouettes.push_back(a);
                silhouettes.back().center = floats(centre);
            }
        }
    } else {
        shadowCentre = t.p;
        streetScale = 0.;
    }
    glActiveTexture(GL_TEXTURE5);
    districtShade.resize(edge, edge, true, false, true);
    districtShade.bind();
    glClear(GL_DEPTH_BUFFER_BIT);
    shadow.use();
    shadow.frame("lightFrame", x, y, -up);
    shadow.set("shadowExtent", V(span * .5, span * .5, 384.));
    shadow.set("lightCenter", shadowCentre - reference);
    shadow.set("pass", 2);
    shadow.set("world", 0);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.19f, 1.8f);
    glBindVertexArray(vao[Box]);
    glBindBuffer(GL_ARRAY_BUFFER, instances[Box]);
    if (silhouettes.size() > first) {
        glBufferData(GL_ARRAY_BUFFER, (silhouettes.size() - first) * sizeof(Instance),
                     silhouettes.data() + first, GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLES, 0, meshCount[Box], GLsizei(silhouettes.size() - first));
    }
    silhouettes.resize(townCount);
    glDisable(GL_POLYGON_OFFSET_FILL);
    ++stats.calls;
}
// One compact list of ranges per view. A street, its reflection and
// the sun each see different blocks but use the same instance storage.
bool Render::DistrictDraw::prepare(const Instance* parts, size_t count, uint64_t serial, GLuint mesh) {
    submitted = 0;
    ranges.clear();
    if (!enabled || count < 1190 || count > 49152)
        return false;
    if (generation == serial && data)
        return true;
    if (!data) {
        glGenVertexArrays(1, &array);
        glGenBuffers(1, &data);
        glGenBuffers(1, &commands);
        glBindVertexArray(array);
        glBindBuffer(GL_ARRAY_BUFFER, mesh);
        for (int j = 0; j < 2; ++j) {
            glVertexAttribPointer(j, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                  reinterpret_cast<void*>(sizeof(F) * j));
            glEnableVertexAttribArray(j);
        }
        glBindBuffer(GL_ARRAY_BUFFER, data);
        for (int j = 0; j < 5; ++j) {
            glVertexAttribPointer(2 + j, j == 4 ? 4 : 3, GL_FLOAT, GL_FALSE, sizeof(Instance),
                                  reinterpret_cast<void*>(sizeof(F) * j));
            glEnableVertexAttribArray(2 + j);
            glVertexAttribDivisor(2 + j, 1);
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, data);
    const auto n = count * sizeof(Instance);
    glBufferData(GL_ARRAY_BUFFER, n, nullptr, GL_STREAM_DRAW);
    constexpr size_t strip = 65536 / sizeof(Instance);
    for (size_t i = 0; i < count; i += strip)
        glBufferSubData(GL_ARRAY_BUFFER, i * sizeof(Instance), std::min(count - i, strip) * sizeof(Instance),
                        parts + i);
    uploaded += n;
    generation = serial;
    return true;
}
void Render::DistrictDraw::submit(int start, int size, int vertices) {
    unsigned first = unsigned(start), count = unsigned(size);
    if (!ranges.empty() && ranges.back().offset + ranges.back().items == first)
        ranges.back().items += count;
    else
        ranges.push_back({unsigned(vertices), count, 0, first});
    submitted += count;
}
void Render::DistrictDraw::dispatch(Render& render, int pass, const Program& surface) {
    if (!submitted)
        return;
    glBindVertexArray(array);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, commands);
    const size_t n = ranges.size() * sizeof(Range);
    glBufferData(GL_DRAW_INDIRECT_BUFFER, n, ranges.data(), GL_STREAM_DRAW);
    uploaded += n;
    represented += size_t(submitted) * sizeof(Instance);
    auto draw = [&] {
        glMultiDrawArraysIndirect(GL_TRIANGLES, nullptr, GLsizei(ranges.size()), 0);
        ++render.stats.calls;
    };
    if (pass < 2 && submitted >= 176) {
        render.shadow.use();
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        draw();
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        surface.use();
    }
    draw();
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
    if (!pass)
        render.stats.visible += submitted;
}
Render::DistrictDraw::~DistrictDraw() {
    if (!data)
        return;
    glDeleteBuffers(1, &data);
    glDeleteBuffers(1, &commands);
    glDeleteVertexArrays(1, &array);
}

void Render::geometry(const Game& g, const View& v, int pass) {
    const auto& s = scenes[g.site()];
    const bool earth = earthView(g, pass);
    const Program& surfaceProgram = earth ? earthSolids : world;
    const Program& terrainMaterial = earth ? earthLand : terrainProgram;
    V shift = s.moving.origin;
    bool localMap = !g.site() && g.streaming() && s.urban.district.exists() && neighbourhood;
    bool streets = !g.site() && g.streaming() && streetScale > 0. && !s.urban.pages.empty();
    V light = groundLight;
    V ly = unit(light.Cross(V(1, 0, 0))), lx = ly.Cross(light);
    // Near-field contact occlusion anchors the wheels, boots and lander even
    // in diffuse light. Inverse oriented radii are constant across the pass.
    float contacts[64]{};
    int footprints = 0;
    auto stamp = [&](V base, double yaw, double width, double depth, double weight) {
        if (footprints >= 8 || (base - v.pos).GetSquaredLength() > 42. * 42.)
            return;
        float* p = contacts + 8 * footprints++;
        base -= shift;
        p[0] = float(base.x);
        p[1] = float(base.z);
        p[2] = float(base.y);
        p[3] = float(weight);
        p[4] = float(cos(yaw) / width);
        p[5] = float(sin(yaw) / width);
        p[6] = float(-sin(yaw) / depth);
        p[7] = float(cos(yaw) / depth);
    };
    if (pass < 2 && g.phase == Phase::Ground) {
        if ((!g.site() || g.alpine) && !g.work.stripped && (pass || v.rear || g.site() || !g.streaming())) {
            const auto& car = g.work.pilot ? g.roadCar : g.car;
            const V box = g.roadSkin().size();
            if (g.roadSkin().bicycle()) {
                for (double end : {-.56, .56})
                    stamp(car.pos + forward(car.yaw) * end, car.yaw, .122, .271, .55);
            } else if (g.roadSkin().plant()) {
                // A single analytic pair of belt contacts in the same
                // footprint slot as an ordinary car.
                stamp(car.pos + forward(car.yaw) * .092, car.yaw, Crawler::gauge, 1.854, -2.);
            } else if (g.roadSkin().bus()) {
                stamp(car.pos + forward(car.yaw) * .30, car.yaw, 1.58, 6.0, -.66);
            } else if (g.roadSkin().body() == MotorSkin::Flatbed) {
                stamp(car.pos + forward(car.yaw) * .11, car.yaw, 1.14, 2.706, -.66);
            } else
                stamp(car.pos, car.yaw, .65 * box.x, .603 * box.z, -.66);
        }
        if (g.mode != Mode::Car || flat(g.body.pos, g.car.pos) > 1.6)
            stamp(g.body.pos, g.body.yaw, .55, .47, .62);
        if (g.stage >= 3 && g.site() != 3) {
            if (g.site() == 1) {
                auto span = g.flight.kit.body().span;
                V feet = g.pad();
                if (g.wash.free && g.wash.quiet > .025)
                    feet.y = g.floorAt(feet);
                stamp(feet, g.approach.yaw, .64 * span.x, .60 * span.z, .81);
            } else
                stamp(g.pad(), 0., 3.62, 3.48, .68);
        }
        if (g.mode == Mode::Drone && g.quad.live && v.exterior) {
            const auto& quad = g.quad.spec();
            stamp(g.drone.pos - V{0., quad.skids, 0.}, g.drone.yaw, quad.clearance * 1.09,
                  quad.clearance * 1.26, .742);
        }
        for (const auto& part : g.work.pieces) {
            if (footprints >= (g.site() == 1 ? 8 : 4))
                break;
            if (part.site == g.site() && part.root() && part.radius() > .16)
                stamp(part.p - V(0., .5 * part.size.y, 0.), part.yaw, .62 * part.size.x + .09,
                      .62 * part.size.z + .09, .65);
        }
    }
    // One six-float lamp pair per nearby vehicle, packed into two vec4s.
    // No full-scene light pass for traffic, and no draw lists for far cars.
    std::array<float, 40> motors{};
    float drivenHalfWidth = .723f, drivenHalfLength = 2.32f;
    int numPoles = 0;
    float lantern = !g.site() && g.streaming() ? NightStreets::power(light.y) : 0.f;
    bool streetGlow =
        lantern > 0.f && !pass && !s.urban.lights.empty() && nightAtlas && nightSerial == s.urban.serial;
    std::array<F, 10> lights;
    if (!pass && lantern > 0.f) {
        F observer = floats(v.pos - shift);
        std::array<float, 10> ranks{};
        int limit = stats.quality == 2 ? 10 : stats.quality == 1 ? 6 : 3;
        for (auto pos : s.urban.lights) {
            auto d = pos - observer;
            float r = d.Dot(d);
            if (r > 103.f * 103.f || (numPoles == limit && r >= ranks[limit - 1]))
                continue;
            int slot = std::min(numPoles, limit - 1);
            while (slot && ranks[slot - 1] > r) {
                lights[slot] = lights[slot - 1];
                ranks[slot] = ranks[slot - 1];
                --slot;
            }
            ranks[slot] = r;
            lights[slot] = pos;
            numPoles = std::min(limit, numPoles + 1);
        }
    }
    // Dipped beams are short and wide. The long lobe is a separate
    // fraction, attenuated continuously rather than switched at one range.
    int lamps = 0;
    float swivel = 0.f, high = 0.f;
    std::array<float, 4> beamMask{};
    if (pass == 0 && g.phase == Phase::Ground && g.streaming() && (g.site() == 0 || g.mode == Mode::Car)) {
        const double darkness = 1. - smooth((light.y + .09) / .26);
        const double rain = g.rainZone() ? g.rain.rate : 0.;
        const double dim = std::max(darkness, .62 * smooth((rain - .045) / .44));
        const bool road = g.roadSeat() && !g.cycling();
        const auto setting = road ? g.lamps : Game::Lamps::Adaptive;
        const double active = setting == Game::Lamps::Adaptive ? dim : setting == Game::Lamps::Marker ? 0. : 1.;
        const bool driving = g.mode == Mode::Car;
        // Daytime running lights live in the shared body material. In
        // clear daylight skip every traffic search and lighting uniform.
        auto headlights = [&](const Pilot& car, double pitch, double intensity, double rear) {
            V p = car.pos - shift;
            V d = forward(car.yaw, pitch);
            auto* out = motors.data() + lamps * 8;
            out[0] = float(p.x);
            out[1] = float(p.y + .738);
            out[2] = float(p.z);
            out[3] = float(intensity);
            out[4] = float(d.x);
            out[5] = float(d.y);
            out[6] = float(d.z);
            out[7] = float(rear);
            ++lamps;
        };
        if (driving && (active > .003 || dim > .003)) {
            auto box = g.work.pilot ? V{2.25, 1.9, 3.79} : g.roadSkin().size();
            drivenHalfLength = float(.5 * box.z);
            drivenHalfWidth = g.cycling() ? 0.f : float(.355 * box.x);
            // First slot is the driver, even on marker lights. Its sign
            // marks the socket geometry. Brake/tail spill is independent.
            headlights(g.car, g.roadPitch + g.motion.pitch,
                       -std::max(.00001, active * (g.cycling() ? .73 : 1.24)),
                       dim * (g.brakeLights() ? 1. : .16) * (g.cycling() ? .43 : 1.));
            motors[1] += float(g.cycling() ? .27 : std::clamp(box.y * .41 - .61, 0., .42));
            if (road) {
                swivel = float(std::clamp(g.wheelAngle * .69, -.265, .265));
                high = setting == Game::Lamps::Main ? 1.f : 0.f;
                if (setting == Game::Lamps::Adaptive && darkness > .012 && g.velocity > 7.) {
                    high =
                        float(smooth((g.velocity - 7.) / 8.) * darkness * (1. - smooth((rain - .075) / .467)));
                    // In a pool of street light let the lamps cover the
                    // shoulder, and clear the high beam before oncoming cars.
                    if (high > .001f && numPoles) {
                        auto d = lights[0] - floats(g.car.pos - shift);
                        high *= float(smooth((d.Dot(d) - 256.) / 1089.));
                    }
                }
            }
        }
        const bool automatic = setting == Game::Lamps::Adaptive && high > .001f;
        const V ahead = forward(g.car.yaw, g.roadPitch);
        auto dip = [&](V p) {
            if (!automatic || high <= 0.f)
                return;
            V delta = p - g.car.pos;
            double z = ahead.Dot(delta);
            if (z < 0. || z > 166. || std::abs(delta.y - ahead.y * z) > 4. + .045 * z)
                return;
            double across = delta.x * (-ahead.z) + delta.z * ahead.x;
            double w = std::abs(across - swivel * z);
            double cover = smooth((166. - z) / 53.) * smooth((7.8 + .14 * z - w) / 3.4);
            high = std::min(high, float(1. - cover));
        };
        if (automatic)
            for (const auto& parked : g.traffic.fleet.rest)
                dip(parked.car.pos);
        if (!g.site() && dim > .003 && (flat(v.pos, initial) < 252. || g.traffic.total() > Traffic::count)) {
            std::array<std::pair<double, int>, Traffic::capacity> list;
            int n = 0;
            constexpr double radius = 62.;
            for (int i = flat(v.pos, initial) < 252. ? 0 : Traffic::count; i < g.traffic.total(); i++) {
                if (!g.traffic.available(i))
                    continue;
                auto p = g.traffic.pose(i);
                dip(p.pos);
                double dist = (p.pos - v.pos).GetSquaredLength();
                if (dist < radius * radius)
                    list[n++] = {dist, i};
            }
            int visible = std::min(n, (stats.quality == 2 ? 5 : stats.quality == 1 ? 3 : 2) - lamps);
            std::partial_sort(list.begin(), list.begin() + visible, list.begin() + n);
            for (int j = 0; j < visible; j++) {
                int id = list[j].second;
                auto car = g.traffic.pose(id);
                double fade = dim * (1. - smooth((sqrt(list[j].first) / radius - .69) / .31));
                headlights(car, car.pitch, fade * .92, fade * (g.traffic.braking(id) ? 1.2 : .14));
            }
        }
        if (driving && !g.site() && active > .003 && !v.rear) {
            // Fit the nearest projected vehicle silhouette in the lamp
            // frame. One shared vec4 for both headlights, never a depth
            // map or second render per light. Ignore the occupied car.
            double best = 1.e9;
            const V lateral = right(g.car.yaw);
            for (const auto& other : s.contactCars) {
                V delta = other.pos - g.car.pos;
                double z = delta.Dot(ahead);
                if (z < drivenHalfLength + 1. || z > (high > .01f ? 125. : 66.))
                    continue;
                double height = delta.y - z * ahead.y;
                double x = delta.Dot(lateral);
                if (std::abs(height) > 1.06 + .028 * z || std::abs(x - swivel * z) > 5. + .18 * z)
                    continue;
                auto size = other.skin.size();
                V axis = forward(other.yaw);
                double ax = std::abs(axis.Dot(lateral)), az = std::abs(axis.Dot(ahead));
                double half = .5 * (az * size.x + ax * size.z);
                double behind = .5 * (az * size.z + ax * size.x);
                double distance = z - drivenHalfLength + .24;
                double gap = std::max(0., std::abs(x - swivel * z) - half);
                double score = distance + gap * 6.;
                if (score >= best || gap > .279 * distance + .58)
                    continue;
                // Fade at both the horizontal and vertical coverage edges.
                double weight = (1. - smooth(gap / (.29 * distance + .58))) *
                                (1. - smooth((std::abs(height) - .42) / (.64 + .028 * z)));
                if (weight < .01)
                    continue;
                best = score;
                beamMask = {float(std::max(.38, distance - behind * .83)), float(x), float(half),
                            float(weight)};
            }
        }
        if (!v.rear) {
            stats.projectors = lamps;
            stats.driverLights = driving ? float(active) : 0.f;
            stats.mainBeam = high;
        }
    }
    auto bindPass = [&](const Program& pr) {
        pr.use();
        if (pass == 0 && (&pr == &terrainMaterial || (&pr == &surfaceProgram && g.snowField.rubber)))
            syncSnow(g.snowField, shift, pr);
        else if (&pr == &surfaceProgram)
            pr.set("hasTracks", 0);
        if (pass == 1 && &pr == &terrainMaterial)
            pr.set("hasTracks", 0);
        pr.frame("lightFrame", lx, ly, -light);
        pr.set("lightCenter", lightCenter - shift);
        pr.set("shadowExtent", shadowExtent);
        pr.set("seaLevel", float(waterline));
        if (g.site() == 1 && pr.uniforms.count("tide")) {
            auto water = g.ocean();
            pr.set("tide", V(water.centre, water.amplitude, water.speed));
            pr.set("time", float(fmod(g.proper, 8192.)));
        }
        if (g.site() == 2 || g.site() == 3)
            pr.set("geoShift", float(shift.x), float(shift.z));
        // The shadow-only link may optimize away all non-depth uniforms.
        if (pr.uniforms.count("pass"))
            pr.set("pass", pass);
        if (pr.uniforms.count("camera")) {
            if (pass == 3) {
                pr.frame("camera", {1, 0, 0}, {0, 1, 0}, {0, 0, -1});
                pr.set("eye", V{});
                pr.set("fov", g.tracking() ? float(v.sx) : 1.f, g.tracking() ? float(v.sy) : 1.f);
                const double strain = g.powered() && !g.external && g.launch.running
                                          ? .21 * g.launch.power() + .20 * saturate(g.launch.q / 34000.)
                                          : g.vibration(),
                             t = g.proper;
                pr.set("cabinShift", float(strain * .00141 * sin(t * 55.7)),
                       float(strain * .00275 * sin(t * 76.1)));
                V key = g.deep() ? unit(-g.cruisePos) : light;
                pr.set("cabinLight", V(key.Dot(v.x), key.Dot(v.y), -key.Dot(v.z)));
                double illumination = 1.;
                if (g.onThrusters())
                    illumination = .06 + .94 * smooth((light.y + .034) * 16.);
                else if (g.tracking() && !g.deep()) {
                    V r = g.entering()  ? V(0., bodies[3].radiusKm + g.descent.altitude * .001, 0.)
                          : g.powered() ? g.launch.p.r
                                        : g.orbitState().r;
                    double t = r.Dot(key), b = length(r - key * t);
                    if (t < 0.)
                        illumination = smooth((b - bodies[home(g.system)].radiusKm + 33.) / 66.);
                }
                pr.set("eclipse", float(illumination));
                if (&pr == &vehicle) {
                    // The reflected daylight reaches the shaded side of the
                    // tank from below. Fall off with solid angle and phase.
                    V up(0., 1., 0.);
                    double bounce = 0.;
                    if (g.tracking() && !g.deep() && !g.onThrusters()) {
                        double radius = bodies[home(g.system)].radiusKm;
                        V r = g.entering()  ? V(0., radius + g.descent.altitude * .001, 0.)
                              : g.powered() ? g.launch.p.r
                                            : g.orbitState().r;
                        double size = radius / std::max(radius, length(r));
                        up = unit(r);
                        bounce = .246 * size * size * smooth((up.Dot(key) + .242) / .955);
                    }
                    pr.set("planetDirection", V(-up.Dot(v.x), -up.Dot(v.y), up.Dot(v.z)));
                    pr.set("planetFlux", float(bounce));
                }
                V ram{};
                if (g.entering() && g.tracking()) {
                    double a = g.descent.attack * pi / 180.;
                    V wind = g.vessel().turn({0., sin(a), cos(a)});
                    ram = V(wind.Dot(v.x), wind.Dot(v.y), -wind.Dot(v.z)) *
                          smooth((g.descent.heat - 40000.) / 1.37e6);
                }
                pr.set("ram", ram);
                if (g.mode == Mode::Car) {
                    pr.set("dial", V(saturate(std::abs(g.velocity) / (g.work.pilot ? 18. : 34.)),
                                     .5 + g.wheelAngle * .91, 0.));
                } else {
                    double power = g.engineSetting();
                    pr.set("dial",
                           V(power, g.transit() ? g.pathPhase() : std::clamp(.5 + g.ship.pitch / pi, 0., 1.),
                             strain));
                }
            } else {
                pr.frame("camera", v.x, v.y, v.z);
                pr.set("eye", v.pos - shift);
                pr.set("fov", float(v.sx), float(v.sy));
            }
        }
        if (pass == 2 && &pr == &terrainShadow)
            pr.set("world", g.site());
        if (pass != 2) {
            if (&pr == &surfaceProgram || &pr == &terrainMaterial || &pr == &vehicle) {
                if (&pr == &vehicle)
                    pr.set("streetDetail", v.rear ? 0 : stats.quality);
                else
                    pr.set("rainFilm", float(g.rainZone() ? g.rain.film : 0.),
                           int(!pass && !g.sensing()) ? 1.f : 0.f);
                bool projected = (localMap || streets) && pass != 3 && townSun.y > .04 && groundLight.y >= .047;
                pr.set("townVector", projected
                                         ? V(townSun.x / townSun.y, localMap ? 1. : 0., townSun.z / townSun.y)
                                         : V(0., localMap ? -1. : 0., 0.));
                V centre = shadowCentre - shift;
                glUniform4f(pr.get("streetShade"), float(centre.x), float(centre.y), float(centre.z),
                            streets && projected ? float(streetScale) : 0.f);
                pr.set("skylineOrigin", (localMap ? mappedTown : V{}) - shift);
                pr.set("skylineAxis", localMap ? float(townAxis.x) : 1.f / 1024.f,
                       localMap ? float(townAxis.z) : 0.f);
            }
            if (&pr == &surfaceProgram) {
                pr.set("streetDetail", v.rear ? 0 : stats.quality);
                pr.set("crossingTime", float(fmod(g.earth, 48.)));
                for (int i = 0; i < 2; ++i) {
                    glActiveTexture(GL_TEXTURE8 + i);
                    glBindTexture(GL_TEXTURE_2D_ARRAY, masonry[i]);
                }
                glActiveTexture(GL_TEXTURE0);
            }
            pr.set("sun", light);
            if ((&pr == &surfaceProgram || &pr == &vehicle) && pass < 2) {
                V p = g.powered() ? g.launch.port().deck - shift : V{};
                float on = g.powered() ? float((1. - smooth((light.y + .091) / .276)) *
                                               (1. - smooth((g.launch.altitude() - .04) / .04)))
                                       : 0.f;
                if (!g.site() && g.phase == Phase::Ground && light.y < .185)
                    if (int id = RangeDeck::near(v.pos, 150.)) {
                        p = spaceport(id).deck - shift;
                        on = float(1. - smooth((light.y + .091) / .276));
                    }
                glUniform4f(pr.get("padLight"), float(p.x), float(p.y), float(p.z), on);
            }
            if (&pr == &surfaceProgram || &pr == &terrainMaterial || &pr == &vehicle || &pr == &leaves) {
                pr.atmosphere(weather);
                pr.set("homePort", int(!g.site() && std::abs(shift.x) < 1. && std::abs(shift.z) < 1.));
            }
            if (&pr == &surfaceProgram || &pr == &terrainMaterial || &pr == &vehicle) {
                static const std::array<float, 8> dark{};
                auto& spot = !g.site() && g.streaming() && pass < 2 && light.y < .178 ? s.urban.yard : dark;
                glUniform4fv(pr.get("yardLight[0]"), 2, spot.data());
                if (&pr != &vehicle) {
                    V delta = nightCorner - shift;
                    constexpr double span = NightStreets::side * NightStreets::step;
                    glUniform4f(pr.get("lampGrid"), float(delta.x), float(delta.z), float(1. / span),
                                streetGlow ? float(NightStreets::reach(s.urban.quality)) : 0.f);
                }
                pr.set("lantern", lantern);
                pr.set("poleCount", numPoles);
                if (numPoles)
                    glUniform3fv(pr.get("streetPoles[0]"), numPoles, &lights[0].x);
            }
            if (&pr == &surfaceProgram || &pr == &terrainMaterial || &pr == &vehicle) {
                if (&pr == &vehicle)
                    pr.set("streetDetail", v.rear ? 0 : stats.quality);
                pr.set("streetLamps", lamps);
                if (lamps) {
                    glUniform4fv(pr.get("streetCars[0]"), lamps * 2, motors.data());
                    if (motors[3] < 0.f) {
                        glUniform4f(pr.get("drivenExtent"), drivenHalfWidth, drivenHalfLength, swivel, high);
                        glUniform4fv(pr.get("lampMask"), 1, beamMask.data());
                    }
                }
            }
            GLint pos = pr.get("contacts[0]");
            if (pos >= 0) {
                pr.set("footprints", footprints);
                if (footprints)
                    glUniform4fv(pos, footprints * 2, contacts);
            }
            pr.set("world", g.site());
            if (g.onRock() && pass == 0)
                lunarLamps(pr, g, shift);
            if (pr.uniforms.count("subsea"))
                pr.set("subsea", int(pass == 0 && eyeDepth > .035 && !g.site()));
            pr.set("ascending", int(g.powered() || g.entering()));
            pr.set("clearance", float(g.entering() ? g.descent.clearance : v.pos.y));
        }
    };
    bindPass(pass == 2 ? shadow : surfaceProgram);
    if (pass != 2) {
        if (pass < 2) {
            // Sky and chart views leave the night lights/cloud array on unit 14.
            // Restore normals for ground views and mirrors, not the cockpit.
            glActiveTexture(GL_TEXTURE14);
            glBindTexture(GL_TEXTURE_2D_ARRAY, soil[1]);
        }
        sample(0, tex[0]);
        sample(1, shade.tex);
        sample(3, snow);
        sample(5, (localMap || streets) && districtShade.tex ? districtShade.tex : shade.tex);
        if (g.site() == 1 && !pass)
            sample(10, background.hemisphere);
        else if (streetGlow)
            sample(10, nightAtlas);
        sample(6, localMap ? neighbourhood : skyline);
    }
    for (auto& b : batch)
        b.clear();
    // Screen-space radius. Mirrors and the orthographic sun buffer use
    // their own pixel footprints. Cockpit and inspection keep full geometry.
    const double pixels = pass == 2 ? .5 * shade.w / std::max(.01, shadowExtent.x)
                                    : .5 *
                                          (pass == 1 ? reflection.h
                                           : v.rear  ? rear.feed.h
                                                     : primary.h) /
                                          std::max(.01, v.sy);
    const double scale2 = 4. * pixels * pixels;
    auto detailFor = [&](int k, V p, double radius) -> Detail* {
        if (adaptiveMeshes && k >= Sedan && pass != 3 && (reduced[k][0].count || reduced[k][1].count)) {
            double size2 = radius * radius * scale2;
            double range2 = pass == 2 ? 1. : std::max(.01, (p - v.pos).GetSquaredLength());
            auto& far = reduced[k][1];
            auto& mid = reduced[k][0];
            if (far.count && size2 < range2 * 57. * 57.)
                return &far;
            if (mid.count && size2 < range2 * 189. * 189.)
                return &mid;
        }
        return nullptr;
    };
    auto submit = [&](int k, const Instance& obj, V p, double radius) {
        auto* level = detailFor(k, p, radius);
        (level ? level->objects : batch[k]).push_back(obj);
    };
    // The starting quay is immutable. One copy serves all cameras,
    // while the selected offsets still follow the per-object culler.
    // Rebased views and GL 3.3 drivers use the original direct batch.
    const V origin = pass == 2 ? lightCenter : v.pos;
    const double limit = pass == 2 ? s.staticRadius + 1.74 * shadowExtent.x : s.staticReach;
    const bool nearby = pass != 3 && origin.x * origin.x + origin.z * origin.z <= limit * limit;
    // The night ocean is opaque. Even at neap tide the analytic wind and
    // displacement field cannot open a gap this far below mean water.
    const bool aboveSea = g.site() == 1 && v.pos.y > waterline + .62 && pass != 3 && eyeDepth <= 0.;
    const bool port = nearby && !g.site() && shift == V{} &&
                      quayDraw.prepare(s.staticObjects.data(), s.staticBoxes, 1, mesh[Box]);
    if (nearby)
        for (auto& chunk : s.chunks) {
            auto c = chunk.center;
            if (pass == 2) {
                const double extent = chunk.radius + 1.74 * shadowExtent.x;
                if ((c - lightCenter).GetSquaredLength() > extent * extent)
                    continue;
            } else {
                if (pass == 1)
                    c.y = 2. * waterline - c.y;
                const double extent = chunk.limit + chunk.radius;
                if ((c - v.pos).GetSquaredLength() > extent * extent || !v.visible(c, chunk.radius))
                    continue;
            }
            for (int i = chunk.first; i < chunk.first + chunk.count; i++) {
                const auto& bound = s.bounds[i];
                V p(bound.p.x, bound.p.y, bound.p.z);
                if (pass == 2) {
                    V rel = p - lightCenter;
                    if (std::abs(rel.Dot(lx)) > shadowExtent.x + bound.radius ||
                        std::abs(rel.Dot(ly)) > shadowExtent.x + bound.radius)
                        continue;
                } else {
                    if (pass == 1)
                        p.y = 2. * waterline - p.y;
                    if (!v.visible(p, bound.radius))
                        continue;
                    double maxD = chunk.limit + bound.radius;
                    if ((p - v.pos).GetSquaredLength() > maxD * maxD)
                        continue;
                }
                if (aboveSea && (chunk.shape == Stone || chunk.shape == Basalt) &&
                    p.y + .51 * s.staticObjects[i].y.y < waterline - 1.67)
                    continue;
                if (port && chunk.shape == Box) {
                    quayDraw.submit(i, 1, meshCount[Box]);
                    continue;
                }
                auto obj = s.staticObjects[i];
                obj.center -= floats(shift);
                submit(chunk.shape, obj, p, bound.radius);
            }
        }
    bool staticCity = false;
    if (!g.site() && g.streaming() && pass != 3) {
        staticCity = flat(v.pos, initial) > 718. &&
                     cityDraw.prepare(s.urban.parts.data(), s.urban.parts.size(), s.urban.serial, mesh[Box]);
        StreetSight view;
        if (!pass && !v.rear && useSight && eyeDepth < .0)
            view.prepare(s.urban, v);
        for (auto& block : s.urban.blocks) {
            if (block.shape == Cable && pass != 0)
                continue;
            auto c = block.center;
            if (pass == 2) {
                if (length(c - lightCenter) > block.radius + 1.74 * shadowExtent.x)
                    continue;
            } else {
                if (pass == 1)
                    c.y = 2. * waterline - c.y;
                if (!v.visible(c, block.radius) || (pass == 1 && length(c - v.pos) > 535. + block.radius))
                    continue;
            }
            if (view.active) {
                auto reject = view.test(block);
                if (reject != StreetSight::Draw) {
                    (reject == StreetSight::Hidden ? stats.occludedStreet : stats.clippedStreet) += block.count;
                    continue;
                }
            }
            if (staticCity && block.shape == Box) {
                cityDraw.submit(block.first, block.count, meshCount[Box]);
                continue;
            }
            const auto first = s.urban.parts.begin() + block.first;
            if (detailed(block.shape)) {
                if (pass == 2 && stock(block.shape).glass)
                    continue;
                for (int n = 0; n < block.count; ++n) {
                    const auto& obj = first[n];
                    V p = V(obj.center.x, obj.center.y, obj.center.z) + shift;
                    if (pass == 1)
                        p.y = 2. * waterline - p.y;
                    float radius = .5f * sqrtf(obj.x.Dot(obj.x) + obj.y.Dot(obj.y) + obj.z.Dot(obj.z));
                    if (pass < 2 && !v.visible(p, radius))
                        continue;
                    if (pass == 2 && length(p - lightCenter) > shadowExtent.x * 1.74 + radius)
                        continue;
                    // Static windows do not need the pixel budget of a flying cockpit.
                    double scale = pass || v.rear       ? .34
                                   : stats.quality == 2 ? .632
                                   : stats.quality == 1 ? .478
                                                        : .287;
                    submit(block.shape, obj, p, radius * scale);
                }
            } else {
                auto& list = batch[block.shape];
                list.insert(list.end(), first, first + block.count);
            }
        }
    }
    if (pass < 2 && g.site() < 2 && (pass == 1 || eyeDepth < -.03 || (!g.site() && eyeDepth > .035)))
        glEnable(GL_CLIP_DISTANCE0);
    glFrontFace(pass == 1 ? GL_CW : GL_CCW);
    if (staticCity && cityDraw.submitted) {
        if (pass < 2 && cityDraw.submitted >= 176)
            bindPass(shadow);
        cityDraw.dispatch(*this, pass, surfaceProgram);
    }
    if (port && quayDraw.submitted) {
        if (pass < 2 && quayDraw.submitted >= 176)
            bindPass(shadow);
        quayDraw.dispatch(*this, pass, surfaceProgram);
    }
    bool models = false, glass = false;
    const bool classify = !pass && g.kit.path && g.sensing();
    bool movingAlpha = false, glassAlpha = false;
    for (int k : drawOrder) {
        if (pass == 2 && detailed(k) && vehicleInfo[k - firstVehicle].glass)
            continue;
        auto& b = batch[k];
        // Select exceptions by draw-list index. The rest of the road
        // fleet still shares one draw per mesh and detail level.
        struct Exception {
            size_t index;
            GLuint array;
            const Instance* item;
            const Detail* lod;
        };
        Exception changed[3];
        int changes = 0;
        auto match = [&](const auto& parts, const Press& buffers) {
            int slot = parts[0].shape == k ? 0 : parts[1].shape == k ? 1 : -1;
            if (slot >= 0)
                changed[changes++] = {parts[slot].at, buffers.array[slot], nullptr, nullptr};
        };
        if (detailed(k)) {
            match(s.bent, press);
            if (k == s.bareScuttle.shape && !changes)
                changed[changes++] = {s.bareScuttle.at, vao[k], nullptr, nullptr};
            if (k == s.axles.body.shape && !changes)
                changed[changes++] = {s.axles.body.at, vao[k], nullptr, nullptr};
            for (unsigned i = 0; i < s.nearbyCount; ++i)
                match(s.nearbyDents[i].parts, nearbyPress[i]);
        }
        bool dented = false;
        size_t copies = 1;
        bool needDesign = k >= FirstDesign;
        for (auto& obj : s.moving[k]) {
            V c = V(obj.center.x, obj.center.y, obj.center.z) + shift;
            if (pass == 1)
                c.y = 2. * waterline - c.y;
            float radius = .5f * sqrtf(obj.x.Dot(obj.x) + obj.y.Dot(obj.y) + obj.z.Dot(obj.z));
            if (pass < 2 && !v.visible(c, radius))
                continue;
            if (pass == 2 && length(c - lightCenter) > shadowExtent.x * 1.78)
                continue;
            if (needDesign) {
                copies = design(k, g, s.moving[k].size());
                needDesign = false;
            }
            bool special = false;
            for (int i = 0; i < changes; ++i) {
                auto& d = changed[i];
                if (&obj == s.moving[k].data() + d.index) {
                    d.item = &obj;
                    d.lod = detailFor(k, c, radius);
                    dented = special = true;
                    break;
                }
            }
            if (!special)
                submit(k, obj, c,
                       copies > 1 ? radius / std::min(8., std::sqrt(double(copies)) * .65 + 1.) : radius);
        }
        const bool rider = k == StreetCycle && s.cycle.active;
        if (!dented && !rider && b.empty() && reduced[k][0].objects.empty() && reduced[k][1].objects.empty())
            continue;
        if (pass != 2 && detailed(k)) {
            if (!models) {
                bindPass(vehicle);
                vehicle.set("pilotCar", int(g.mode == Mode::Car && !g.work.pilot));
                vehicle.set("cruise", float(g.orbit() || g.deep() ? 1.
                                            : g.powered()         ? smooth(g.launch.altitude() / 70.)
                                                                  : 0.));
                models = true;
            }
            if (!glass && vehicleInfo[k - firstVehicle].glass) {
                glEnable(GL_BLEND);
                glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                glass = true;
            }
        }
        if (classify) {
            // The scan reads the spare alpha channel, so visible vehicle
            // samples can age out without a second render or object-ID buffer.
            // Keep RGB identical to the normal opaque/transparent passes.
            const bool tagged = (k >= Sedan && k <= Digger) || k == RailCab || k == RailCar || k == Tender ||
                                k == TenderFar || k == CourierEV || k == RoadWheel ||
                                (k >= SurveyQuad && k <= SurveyRotor) || (k >= ParcelVan && k <= Manta) ||
                                (k >= firstVehicle && k <= SevPair) || (k >= RailPower && k <= RailAxle) ||
                                (k >= EarthMover && k <= DonorEV) || (k >= WamFloats && k <= SurveyorBlade) ||
                                k == StreetCycle || (k >= G1Body && k <= TidyBase) || k == FeederVessel ||
                                k == HarbourTug || k == LowFloorBus;
            if (tagged != movingAlpha || glass != glassAlpha) {
                if (tagged || glass) {
                    glEnable(GL_BLEND);
                    glBlendFuncSeparate(glass ? GL_SRC_ALPHA : GL_ONE, glass ? GL_ONE_MINUS_SRC_ALPHA : GL_ZERO,
                                        tagged ? GL_ZERO : GL_ONE, tagged ? GL_ZERO : GL_ONE_MINUS_SRC_ALPHA);
                } else
                    glDisable(GL_BLEND);
                movingAlpha = tagged;
                glassAlpha = glass;
            }
        }
        // The CC0 corrugated storage walls are authored as two-sided
        // panels. Keep back-face rejection on the other opaque meshes.
        bool twoSided = (k == DockStack && !b.empty()) || (copies > 1 && reflected[k - FirstDesign]);
        if (twoSided)
            glDisable(GL_CULL_FACE);
        glBindVertexArray(vao[k]);
        glBindBuffer(GL_ARRAY_BUFFER, instances[k]);
        auto draw = [&](const Instance* group, size_t count, int n, size_t offset) {
            if (!count)
                return;
            glBufferData(GL_ARRAY_BUFFER, count * sizeof(Instance), group, GL_STREAM_DRAW);
            // Most opaque occluders in port share one instanced box buffer.
            // A single cheap depth fill rejects covered room and road pixels
            // before the material shader runs. Reuse this exact upload.
            bool prime = k == Box && pass < 2 && !g.site() && count >= 176;
            if (prime) {
                bindPass(shadow);
                glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
                glDrawArraysInstanced(GL_TRIANGLES, 0, n, GLsizei(count));
                glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
                surfaceProgram.use();
                ++stats.calls;
            }
            if (k >= Sedan) {
                glDrawElementsInstanced(GL_TRIANGLES, n, GL_UNSIGNED_SHORT, reinterpret_cast<void*>(offset),
                                        GLsizei(count * copies));
                stats.selectedFaces += int(count * copies) * (n / 3);
                stats.fullFaces += int(count * copies) * (meshCount[k] / 3);
            } else
                glDrawArraysInstanced(GL_TRIANGLES, 0, n, GLsizei(count));
            if (!pass)
                stats.visible += int(count);
            ++stats.calls;
        };
        draw(b.data(), b.size(), meshCount[k], 0);
        if (rider) {
            int first = 0;
            for (int part = 0; part < Scene::CycleRig::Parts; ++part) {
                int count = cycleRanges[part] - first;
                if (count > 0) {
                    draw(&s.cycle.part[part], 1, count, size_t(first) * 2);
                    stats.fullFaces -= (meshCount[k] - count) / 3;
                }
                first = cycleRanges[part];
            }
        }
        for (auto& level : reduced[k]) {
            draw(level.objects.data(), level.objects.size(), level.count, level.offset);
            level.objects.clear();
        }
        if (copies > 1)
            glVertexAttrib3f(10, 0, 0, 0);
        for (int i = 0; i < changes; ++i) {
            const auto& d = changed[i];
            if (!d.item)
                continue;
            glBindVertexArray(d.array);
            if (k == s.bareScuttle.shape && d.index == s.bareScuttle.at && apexScuttle > 0) {
                draw(d.item, 1, apexScuttle, 0);
                continue;
            }
            if (!d.lod && k == s.axles.body.shape && d.index == s.axles.body.at) {
                if (k == EarthMover) {
                    if (shoeRanges[1]) {
                        draw(d.item, 1, shoeRanges[0], 0);
                        if (d.array != vao[k])
                            glBindVertexArray(vao[k]);
                        draw(s.axles.shoes.data(), s.axles.shoes.size(), shoeRanges[1],
                             size_t(shoeRanges[0]) * 2);
                        stats.fullFaces -= int(s.axles.shoes.size()) * (meshCount[k] / 3);
                    } else
                        draw(d.item, 1, meshCount[k], 0);
                    continue;
                }
                // Dents apply to the body. The bearings and tyres stay
                // round even if the corresponding wheel arch is crushed.
                auto& ranges = axleRanges[Scene::AxleRig::index(k)];
                int first = 0;
                for (int j = 0; j < Scene::AxleRig::groups; ++j) {
                    if (j == 1 && d.array != vao[k])
                        glBindVertexArray(vao[k]);
                    int n = ranges[j] - first;
                    if (n > 0) {
                        draw(j == 0 ? d.item : &s.axles.wheels[j - 1], 1, n, size_t(first) * 2);
                        stats.fullFaces -= (meshCount[k] - n) / 3;
                    }
                    first = ranges[j];
                }
            } else
                draw(d.item, 1, d.lod ? d.lod->count : meshCount[k], d.lod ? d.lod->offset : 0);
        }
        if (twoSided)
            glEnable(GL_CULL_FACE);
    }
    if (glass || movingAlpha)
        glDisable(GL_BLEND);
    if (movingAlpha)
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    if (models)
        surfaceProgram.use();
    if (!pass && !v.rear)
        mark(GpuMarkers::Solids);
    if (g.streaming() && pass != 3) {
        // In dense woodland, the visible crowns cover most of the floor.
        // Let their opaque texels reject hidden terrain before shading it.
        auto groundPass = [&] {
            bindPass(pass == 2 ? terrainShadow : terrainMaterial);
            drawLand(g, v, pass, lx, ly);
        };
        const bool canopy = !pass && !v.rear && !g.site() && grove.stands.size() >= 285;
        if (!canopy) {
            groundPass();
            if (!pass && !v.rear)
                mark(GpuMarkers::Terrain);
        }
        if (!s.plants.empty() || (!pass && !grove.stands.empty())) {
            bindPass(leaves);
            leaves.set("sun", light);
            leaves.set("site", g.site());
            leaves.set("wind", float(std::fmod(g.proper, 2048.)));
            leaves.set("boom",
                       !pass && v.exterior && g.mode == Mode::Car ? g.car.pos + V{0., 1.38, 0.} - v.pos : V{});
            if (pass == 2)
                sample(1, 0);
            grove.draw(v, s, pass, stats, leaves, lightCenter, shadowExtent.x, waterline);
        }
        if (canopy) {
            if (gpuMarks.active)
                gpuMarks.active->leavesFirst = true;
            mark(GpuMarkers::Terrain);
            groundPass();
        }
    }
    if (g.site() == 1 && pass != 3) {
        std::array<GridPoint, patches> base;
        int count = 0;
        for (const auto& patch : terrainBounds[0]) {
            if (pass == 2) {
                // Off-camera terrain can cast a shadow. Cull against the
                // light's orthographic volume independently of the viewer.
                V d = patch.center - lightCenter;
                if (std::abs(d.Dot(lx)) > 73 + patch.radius || std::abs(d.Dot(ly)) > 73 + patch.radius ||
                    std::abs(d.Dot(light)) > 180 + patch.radius)
                    continue;
            } else if (!v.visible(patch.center, patch.radius))
                continue;
            base[count++] = patch.base;
        }
        if (!pass)
            stats.terrainPatches = count;
        if (count) {
            bindPass(pass == 2 ? terrainShadow : terrainMaterial);
            (pass == 2 ? terrainShadow : terrainMaterial).set("streamed", 0);
            sample(2, elevation[0]);
            glBindVertexArray(landVao);
            glVertexAttrib4f(6, .62f, .34f, .206f, float(Dust));
            glBindBuffer(GL_ARRAY_BUFFER, landOrigins);
            glVertexAttribPointer(1, 2, GL_UNSIGNED_SHORT, GL_FALSE, sizeof(GridPoint), nullptr);
            glBufferData(GL_ARRAY_BUFFER, count * sizeof(GridPoint), base.data(), GL_STREAM_DRAW);
            glDrawElementsInstanced(GL_TRIANGLES, side * side * 6, GL_UNSIGNED_SHORT, nullptr, count);
            stats.calls++;
        }
        if (!pass)
            mark(GpuMarkers::Terrain);
    }
    glFrontFace(GL_CCW);
    glDisable(GL_CLIP_DISTANCE0);
}
void Render::syncSnow(const SnowField& field, V shift, const Program& surface) {
    using S = SnowField;
    bool active = !field.pages.empty() && field.marks;
    surface.set("hasTracks", active ? (field.rubber ? 2 : 1) : 0);
    if (active && field.rubber)
        surface.set("trackHeight", float(field.elevation - shift.y));
    if (!active) {
        if (trackField && field.pages.empty()) {
            glDeleteTextures(1, &trackField);
            trackField = 0;
            trackTiles.fill(0);
            trackRevision = 0;
        }
        return;
    }
    // 3.125 cm per sample. Unoccupied slots are zero and stay untouched.
    glActiveTexture(GL_TEXTURE0 + 15);
    if (!trackField) {
        std::vector<int8_t> flat(size_t(S::dim) * S::dim);
        trackField = texture(GL_R8_SNORM, GL_BYTE, GL_RED, S::dim, S::dim, flat.data(), true, false);
    }
    glBindTexture(GL_TEXTURE_2D, trackField);
    static constexpr int8_t empty[S::side * S::side] = {};
    if (!field.revision || trackRevision != field.revision) {
        trackRevision = field.revision;
        for (int i = 0; i < int(field.pages.size()); i++) {
            auto& t = field.pages[i];
            if (t.version == trackTiles[i])
                continue;
            glTexSubImage2D(GL_TEXTURE_2D, 0, (i % S::width) * S::side, (i / S::width) * S::side, S::side,
                            S::side, GL_RED, GL_BYTE, t.version ? t.cell.data() : empty);
            trackTiles[i] = t.version;
            ++snowTransfers;
        }
    }
    V d = field.anchor() - shift;
    surface.set("trackCenter", float(d.x), float(d.z));
    surface.set("trackOffset", float(std::remainder(shift.x, double(S::span))),
                float(std::remainder(shift.z, double(S::span))));
}
void Render::projectLights(const Scene::Urban& city) {
    if (city.lights.empty() || (nightAtlas && city.serial == nightSerial))
        return;
    NightStreets field(city.lights, city.centre, city.origin);
    constexpr int side = NightStreets::side;
    glActiveTexture(GL_TEXTURE10);
    if (!nightAtlas)
        nightAtlas = texture(GL_R8, GL_UNSIGNED_BYTE, GL_RED, side, side, field.image.data(), false, false);
    else {
        glBindTexture(GL_TEXTURE_2D, nightAtlas);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, side, side, GL_RED, GL_UNSIGNED_BYTE, field.image.data());
    }
    glActiveTexture(GL_TEXTURE0);
    nightCorner = field.corner;
    nightSerial = city.serial;
}

void Render::streamLand(const View& v, int site) {
    sample(2, landAtlas);
    constexpr int d = Landscape::samples;
    land.update(
        v.pos,
        [&](int slot, const Landscape::Pixels& tile) {
            glTexSubImage2D(GL_TEXTURE_2D, 0, (slot % Landscape::rows) * d, (slot / Landscape::rows) * d, d, d,
                            GL_RGBA, GL_FLOAT, tile.data());
            if (!site) {
                glBindTexture(GL_TEXTURE_2D, roadAtlas);
                glTexSubImage2D(GL_TEXTURE_2D, 0, (slot % Landscape::rows) * d, (slot / Landscape::rows) * d, d,
                                d, GL_RGBA, GL_BYTE, tile.roads.data());
                glBindTexture(GL_TEXTURE_2D, landAtlas);
            }
        },
        site);
}
void Render::drawLand(const Game& g, const View& v, int pass, V lx, V ly) {
    using Address = std::array<float, 4>;
    std::array<Address, Landscape::capacity> patches;
    int count = 0;
    for (int slot : land.active) {
        auto& tile = land.cache[slot];
        auto p = tile.centre;
        if (!g.site() && tile.top < waterline - .24 && v.pos.y >= waterline)
            continue;
        if (pass == 2) {
            V delta = p - lightCenter;
            if (std::abs(delta.Dot(lx)) > shadowExtent.x + tile.radius ||
                std::abs(delta.Dot(ly)) > shadowExtent.x + tile.radius ||
                length(delta) > shadowExtent.z * 1.25 + tile.radius)
                continue;
        } else {
            if (pass == 1)
                p.y = 2. * waterline - p.y;
            if (!v.visible(p, tile.radius) ||
                length(v.pos - p) > (v.rear                                       ? 330.
                                     : pass == 1                                  ? 680.
                                     : !g.site() && !g.powered() && !g.entering() ? 21100.
                                                                                  : 2220.) +
                                        tile.radius)
                continue;
        }
        auto [x, z, step] = tile.origin;
        const auto origin = scenes[g.site()].moving.origin;
        patches[count++] = {float(x - origin.x), float(z - origin.z), float(step), float(slot)};
    }
    if (!pass)
        stats.terrainPatches = count;
    if (count == 0)
        return;
    auto& pr = groundShader(g, pass);
    pr.set("streamed", 1);
    V relative = land.anchor - scenes[g.site()].moving.origin;
    pr.set("terrainCentre", float(relative.x), float(relative.z));
    auto region = regionAt(v.pos.x, v.pos.z);
    pr.set("climate", float(region.snow), float(region.surfaceDryness()));
    pr.set("habitat", float(region.forest), float(region.conifer));
    auto shift = scenes[g.site()].moving.origin;
    if (pass != 2) {
        V delta = streetCentre - shift;
        bool active = !g.site() && surroundings;
        pr.set("streetGrid", active ? V(delta.x, delta.z, 1. / streetSpan) : V{});
        pr.set("yardGrid", float(yardAtlas.centre.x - shift.x), float(yardAtlas.centre.z - shift.z));
        pr.set("yardPhase", float(yardAtlas.x), float(yardAtlas.z));
        pr.set("streetPhase", streetAtlas.phaseX(), streetAtlas.phaseZ());
        sample(11, active ? streetArea : 0);
        V root = grove.rootCentre - shift;
        pr.set("rootGrid", !g.site() && grove.rooted ? V(root.x, root.z, 1. / 64.) : V{});
        sample(9, grove.roots);
    }
    if (!g.site() && pass != 2) {
        double u = shift.x * .918 + shift.z * .391, v = shift.z * .918 - shift.x * .391;
        double a = floor(u / 586.), b = floor(v / 586.);
        pr.set("holdingOrigin", float(u - a * 586.), float(v - b * 586.));
        pr.set("holdingBase", float(a), float(b));
    }
    pr.set("geoShift", float(shift.x), float(shift.z));
    if (!pass || pass == 1)
        sample(8, roadAtlas);
    sample(2, landAtlas);
    glBindVertexArray(landVao);
    if (g.site())
        glVertexAttrib4f(6, .62f, .34f, .206f, float(Dust));
    else
        glVertexAttrib4f(6, .5f, .48f, .3f, 15.f);
    glBindBuffer(GL_ARRAY_BUFFER, landOrigins);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Address), nullptr);
    glBufferData(GL_ARRAY_BUFFER, count * sizeof(Address), patches.data(), GL_STREAM_DRAW);
    glDrawElementsInstanced(GL_TRIANGLES, side * side * 6, GL_UNSIGNED_SHORT, nullptr, count);
    ++stats.calls;
}
bool Render::ShoreTest::needed(const View& v, int w, int h) {
    for (int i = 0; i < 4; ++i) {
        auto& s = slots[i];
        if (!s.frame)
            continue;
        GLint ready = 0;
        glGetQueryObjectiv(handles[i], GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready)
            continue;
        if (s.frame > latest.frame) {
            GLint any = 0;
            glGetQueryObjectiv(handles[i], GL_QUERY_RESULT, &any);
            latest = s;
            visible = any != 0;
        }
        s.frame = 0;
    }
    // A failed depth test cannot remove water geometry. For a close match
    // use the sky fallback only, and re-evaluate visibility again this frame.
    return visible || frame - latest.frame > 4 || latest.w != w || latest.h != h || latest.sx != v.sx ||
           latest.sy != v.sy || length(latest.eye - v.pos) > .39 || latest.fwd.Dot(v.z) < .99982 ||
           latest.up.Dot(v.y) < .99982;
}
void Render::ShoreTest::issue(const View& v, int w, int h, GLuint blank, const Program& program, Stats& stats) {
    if (!handles[0])
        glGenQueries(4, handles);
    int slot = head;
    head = (head + 1) % 4;
    if (slots[slot].frame)
        return;
    slots[slot] = {v.pos, v.z, v.y, v.sx, v.sy, w, h, frame};
    program.use();
    // The water phase terms sum to .187 m. The ripple field is clamped
    // to .19 m. Bound them by a .7 m allowance in the port.
    program.set("slope", V(v.x.y * v.sx, v.y.y * v.sy, v.z.y));
    program.set("inverseHeight", float(.160006 / (v.pos.y + 1.3)));
    glBindVertexArray(blank);
    glEnable(GL_CLIP_DISTANCE0);
    glDepthMask(GL_FALSE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glBeginQuery(GL_ANY_SAMPLES_PASSED, handles[slot]);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEndQuery(GL_ANY_SAMPLES_PASSED);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glDisable(GL_CLIP_DISTANCE0);
    ++stats.calls;
}
Render::ShoreTest::~ShoreTest() {
    if (handles[0])
        glDeleteQueries(4, handles);
}
// Share the rain draw with a limited set of visible wheel wakes. Each
// source is a pair of wheel contacts and a tangent, independent of axle LOD.
static int wheelSpray(const Game& g, const View& v, const Program& drops, int quality) {
    if (quality == 0 || g.rain.film < .045)
        return 0;
    float sources[6][8];
    int count = 0, maxSources = quality == 2 ? 6 : 3;
    auto axle = [&](V center, double yaw, double pitch, double speed, double width, double back) {
        if (std::abs(speed) < 2. || count == maxSources || !v.visible(center, 6.))
            return;
        V p = center - v.pos;
        if (p.Dot(p) > 52. * 52.)
            return;
        V facing = forward(yaw, pitch) * (speed < 0. ? -1. : 1.);
        p -= facing * back;
        auto& s = sources[count++];
        s[0] = float(p.x);
        s[1] = float(p.y + .048);
        s[2] = float(p.z);
        s[3] = float(width);
        s[4] = float(facing.x);
        s[5] = float(facing.y);
        s[6] = float(facing.z);
        s[7] = float(std::min(std::abs(speed), 51.));
    };
    if (g.mode == Mode::Car && g.motion.paved) {
        auto type = g.roadSkin();
        V extent = type.size();
        axle(g.car.pos, g.car.yaw, g.roadPitch, g.velocity, g.cycling() ? 0. : extent.x * .412,
             extent.z * .312);
    }
    int first = flat(v.pos, initial) > 282. ? Traffic::count : 0;
    for (int i = first; i < g.traffic.total() && count < maxSources; ++i) {
        if (!g.traffic.available(i))
            continue;
        auto vehicle = g.traffic.pose(i);
        axle(vehicle.pos, vehicle.yaw, vehicle.pitch, g.traffic.speed(i), .837, 1.41);
    }
    if (count)
        glUniform4fv(drops.get("wheels[0]"), count * 2, &sources[0][0]);
    return count;
}
void Render::draw(const Game& g, int width, int height, const Pilot* camera, bool still) {
    if (cpuTrace)
        cpuStart = glfwGetTime();
    View v(g, width, height, camera);
    const bool instruments = !camera && g.sensing();
    sensor.pump();
    stats.sensor = Reading{};
    stats.lightSources = 0;
    const bool spin = instruments && g.kit.rotary;
    const bool aligned = spin && sensor.frame.site == g.site() &&
                         sensor.trail.linked(g.kit.path, stats.quality, v.pos, g.proper,
                                             (g.airborneCamera() || g.mode == Mode::Drone) ? 5 : 4);
    const bool between = aligned && !g.kit.hold && g.proper + 1.e-8 < sensor.trail.nextExposure;
    if (!instruments) {
        if (sensor.points)
            sensor.release();
    } else if (between || sensor.frozen(g)) {
        // Between exposures and when paused, reuse the stored returns.
        // Export also reads this exact sweep without advancing the head.
        // Rotate the stored samples alone, leaving
        // terrain generation, physics, city uploads and lighting idle.
        stats.calls = stats.visible = stats.total = stats.terrainPatches = stats.selectedFaces =
            stats.fullFaces = 0;
        stats.vehicle = {};
        stats.sensor.metres = sensor.range;
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        sensor.draw(g, v, primary, stats, width, height, blank, between);
        return;
    }
    int w = std::max(1, int(width * stats.scale)), h = std::max(1, int(height * stats.scale));
    if (spin) {
        // Render just the current sector instead of a full-size colour
        // view. Keep a fixed angular grid across screen and window resizes.
        w = h = ScanTrail::raster(stats.quality);
        const double yaw = (g.airborneCamera() ? g.drone.yaw : g.active().yaw);
        const double az = aligned ? sensor.trail.bearing(yaw) : yaw;
        v.x = right(az);
        v.z = forward(az);
        v.y = {0., 1., 0.};
        v.sx = v.sy = 1.;
        v.nx = v.ny = std::sqrt(2.);
        if (aligned && (sensor.trail.head + 1) % sensor.trail.sectors == 4) {
            // A real downward exposure covers the 60-degree cone between
            // the bottom of the four side sweeps and the aerial nadir.
            v.x = sensor.trail.base.x;
            v.y = sensor.trail.base.z;
            v.z = {0., -1., 0.};
            v.sx = v.sy = std::sqrt(3.);
            v.nx = v.ny = 2.;
        }
    }
    if (instruments && g.kit.panorama) {
        // Acquire one quadrant per normal frame, all at the same world time.
        // A resize mid-sweep restarts it to keep the four calibrations identical.
        auto& seen = sensor.frame;
        if (seen.panorama != g.kit.panorama || seen.width != w || seen.height != h || seen.proper != g.proper ||
            seen.site != g.site())
            sensor.release();
        double yaw = (g.airborneCamera() ? g.drone.yaw : g.active().yaw) + seen.captured * (pi * .5);
        v.x = right(yaw);
        v.z = forward(yaw);
        v.y = {0., 1., 0.};
        v.sx = v.sy = 1.;
        v.nx = v.ny = std::sqrt(2.);
    }
    int dim = stats.quality == 2 ? 2048 : stats.quality ? 1024 : 512;
    unsigned solver = lightPaths.updates;
    selectSky(g, v.sy / h);
    primary.resize(w, h, false, true);
    if (shade.w != dim) {
        shade.resize(dim, dim, true);
        lastSystem = -1;
    }
    double level = (g.onRock() || g.lowFlight())          ? 0.
                   : g.entering()                         ? smooth((g.descent.clearance - 105.) / 610.)
                   : g.powered()                          ? smooth((g.launch.altitude() - .08) / .65)
                   : (!g.orbit() && g.mode == Mode::Ship) ? smooth((v.pos.y - 160) / 4800.)
                                                          : 0;
    stats.tiles = stats.uploaded = 0;
    stats.visible = stats.total = stats.terrainPatches = 0;
    stats.calls = int(lightPaths.updates - solver);
    stats.visibleDock = {};
    stats.vehicle = {};
    stats.selectedFaces = stats.fullFaces = 0;
    stats.clippedStreet = stats.occludedStreet = 0;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glClearColor(0, 0, 0, 0);
    bool ground = !g.orbit() && level < .999;
    const bool earthView = !g.system || g.mode == Mode::Ship;
    EarthFrame earth = earthView ? earthFrame(g.earth, g.alpine) : EarthFrame{};
    if (!g.system && g.streaming() && (g.entering() || g.phase == Phase::Ground))
        earth = earthFrame(g.earth, g.location(), gridNorth(g.alpine ? valleyOrigin() + v.pos : v.pos));
    if (earthView && !g.system && (g.powered() || g.phase == Phase::Space) && g.flight.valid) {
        auto inertial = g.flightFrame();
        earth.x = inertial.x;
        earth.y = inertial.y;
        earth.z = inertial.z;
    }
    if (g.onRock()) {
        auto rot = rockFrame(g.earth, g.luna.mars);
        auto local = moonTangent(g.luna.anchor);
        earth.x = rot.global(local.x);
        earth.y = rot.global(local.y);
        earth.z = rot.global(local.z);
    }
    V localSun = g.onRock()         ? g.localLight()
                 : g.flight.martian ? unit(-positionOf(4, g.earth))
                 : earthView        ? earth.local(unit(-positionOf(3, g.earth)))
                                    : V{};
    groundLight = g.system ? g.localLight() : localSun;
    weather = ground && g.site() == 0 ? planets.cloudsAbove.site(v.pos, g.earth) : Weather{};
    if (ground && g.rainZone() && g.rain.cover > 0.) {
        const double amount = g.rain.cover;
        weather.cover += (1. - weather.cover) * amount;
        weather.threshold += (.185 - weather.threshold) * amount;
        weather.mist += (1. - weather.mist) * amount;
    }
    Tide tide = g.system == 1 ? g.ocean() : Tide{};
    waterline = g.system == 1 ? tide.height : -2.;
    eyeDepth = ground && g.site() < 2 && (g.site() == 1 || v.pos.y < -.9) ? g.waterAt(v.pos) - v.pos.y : -100.;
    bool below = eyeDepth > .035;
    bool patchVisible =
        !below && g.site() == 0 && ground && v.pos.y < 25. && v.pos.y > -2.5 && v.z.y < v.sy + .43;
    bool mirrored = !below && g.site() < 2 && ground && stats.quality && v.pos.y < 200 && v.z.y < v.sy + .12;
    // Below the skyline, the inland blocks occlude the waterfront.
    if (!g.system && v.pos.x > 2. && v.pos.x < 96 && v.pos.y < 4 && v.z.x > std::abs(v.x.x) * v.sx + .2 &&
        std::abs(v.pos.z + 10) < 62.)
        mirrored = false;
    ++waterfront.frame;
    const bool queryWater = mirrored && waterfront.enabled && !g.site() && v.pos.y > -.46 && v.pos.y < 25. &&
                            portDeck(v.pos.x, v.pos.z);
    if (queryWater)
        mirrored = waterfront.needed(v, w, h);
    bool lunarDraw = g.onRock() && v.pos.y < (g.onMars() ? 220000. : 240000.);
    moonMesh.prepare(g.nearMars() || lunarDraw || (g.flight.lunar && length(g.orbitState().r) < 6000.),
                     lunarDraw && v.pos.y < 18000., g.nearMars());
    if (ground) {
        auto& s = scenes[g.site()];
        s.update(g, v.exterior);
        if (g.site() && !camera && g.canTransfer())
            stats.vehicle = g.aimVehicle({}, v.pos, v.z);
        updatePanels(g, s);
        checkpoint(0);
        const bool smoothTrees = streamStreets && !still && !g.kit.panorama;
        double pace = g.mode == Mode::Car     ? std::abs(g.velocity)
                      : g.mode == Mode::Drone ? length(g.quad.velocity)
                                              : 0.;
        const double plantTime = glfwGetTime();
        grove.detail.begin(stats.quality, pace, plantTime, smoothTrees);
        grove.stands.clear();
        if (g.streaming()) {
            streamLand(v, g.site());
            checkpoint(1);
            if (!g.site()) {
                s.streets(v.pos, stats.quality, streamStreets && !still, smoothTrees ? plantTime : -1.);
                s.showBays(g.traffic.fleet);
                if (g.canTransfer() && !camera)
                    stats.vehicle = g.aimVehicle(s.urban.bays, v.pos, v.z);
                if (NightStreets::power(groundLight.y) > 0.f)
                    projectLights(s.urban);
                if (g.mode == Mode::Drone && g.quad.live) {
                    // Only advertise one pad in the camera cone. This uses
                    // the published street batch, never a second town query.
                    double range = 132. * 132.;
                    for (V p : s.urban.roofDocks) {
                        double r = (p - v.pos).GetSquaredLength();
                        if (r >= range || v.pos.y <= p.y + .5)
                            continue;
                        double u, h;
                        if (!v.project(p, u, h) || std::abs(u) > .792 || std::abs(h) > .571)
                            continue;
                        range = r;
                        stats.visibleDock = p;
                    }
                }
                checkpoint(2);
                shadeTown(s.urban, v.pos);
                shadeStreets(s.urban, v.pos);
                checkpoint(3);
            }
            stats.tiles = int(land.active.size());
            stats.uploaded = land.generated;
            bool wet = false;
            bool oceanVisible = flat(v.pos, initial) < 297.;
            for (int slot : land.active) {
                auto& tile = land.cache[slot];
                if (patchVisible && !wet && tile.bottom < waterline + .4 &&
                    flat(tile.centre, v.pos) < tile.radius + 24.)
                    wet = true;
                if (mirrored && !oceanVisible && tile.bottom < waterline) {
                    V shore(tile.centre.x, waterline, tile.centre.z);
                    if (v.visible(shore, tile.radius) && length(shore - v.pos) - tile.radius < 585.)
                        oceanVisible = true;
                }
                if (!tile.forest.empty())
                    grove.gather(tile, v, s.moving.origin);
                if ((!tile.props.empty() || !tile.grass.empty()) &&
                    length(tile.centre - v.pos) < tile.radius + 470. &&
                    (v.visible(tile.centre, tile.radius + 16.) ||
                     length(tile.centre - v.pos) < tile.radius + 292.))
                    s.scatter(tile, v.pos, grove.detail);
            }
            if (!g.site())
                grove.undergrowth(s, v.pos);
            mirrored = mirrored && oceanVisible;
            patchVisible = patchVisible && wet;
        }
        stats.total = int(s.staticObjects.size() + s.plants.size() + grove.stands.size());
        if (!g.site() && g.streaming())
            stats.total += int(s.urban.parts.size());
        for (auto& a : s.moving)
            stats.total += int(a.size());
        // No sunlight reaches Earth's night side. The matching shader branch
        // does not sample the depth texture until it has been refreshed.
        checkpoint(4);
        const V shadowTarget = g.padStack() ? g.ship.pos + V(0., 27., 0.) : v.pos;
        if ((!g.system && groundLight.y <= -.151) || (g.onRock() && v.pos.y > 254.))
            lastSystem = -1;
        else if (lastSystem != g.site() || length(lightCenter - shadowTarget) > 14 ||
                 std::abs(g.proper - lastShadow) > .08) {
            lightCenter = shadowTarget;
            double expand = g.site() ? 0. : smooth((flat(v.pos, initial) - 237.) / 210.);
            shadowExtent = mix({73., 73., 180.}, {197., 197., 441.}, expand);
            // A low chase camera needs tyre-scale shadows. At altitude the
            // same depth buffer can instead cover neighbouring faces of
            // the range. No second cascade, geometry pass or draw target.
            if (!g.site() && g.streaming() && g.mode == Mode::Drone && v.pos.y > 1400.) {
                auto plateau = regionAt(v.pos.x, v.pos.z);
                if (plateau.roughness > .15 && v.pos.y > plateau.snow - 120.) {
                    double clearance = v.pos.y - g.floorAt(v.pos);
                    double span = smooth((clearance - 24.) / 193.) * smooth((plateau.roughness - .15) / .262);
                    if (span > .001)
                        shadowExtent = mix(shadowExtent, {1430., 1430., 3250.}, span);
                }
            }
            lastShadow = g.proper;
            lastSystem = g.site();
            shade.bind();
            glClear(GL_DEPTH_BUFFER_BIT);
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(1.5f, 2.f);
            if (g.onThrusters() && g.luna.radar.clearance < 118.) {
                // The visible craft is drawn in camera coordinates. Include
                // its world-space geometry only during a shadow refresh.
                std::array<size_t, Count> sizes;
                for (int i = 0; i < Count; ++i)
                    sizes[i] = s.moving[i].size();
                s.landingShadow(g);
                geometry(g, v, 2);
                for (int i = 0; i < Count; ++i)
                    s.moving[i].resize(sizes[i]);
            } else
                geometry(g, v, 2);
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
        checkpoint(5);
        mark(GpuMarkers::Shadow);
        if (mirrored) {
            int div = stats.quality == 2 ? 2 : 3;
            reflection.resize(std::max(1, w / div), std::max(1, h / div));
            reflection.bind();
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            geometry(g, v, 1);
            mark(GpuMarkers::Mirror);
        }
    }
    checkpoint(6);
    const bool waterVisible = !below && ground && g.system == 1 && level < .25 && v.z.y < v.sy + .47;
    if (waterVisible) {
        // Share the existing sea lookup with wet basalt in the opaque pass.
        if (background.update(g, stats.quality, blank, tex))
            ++stats.calls;
    } else if (background.hemisphere && glfwGetTime() - background.seen > 6.)
        background.release();
    rear.capture(*this, g, v);
    if (instruments)
        sensor.prepare(g, v, primary, stats);
    primary.bind();
    bool survey = instruments && (g.kit.path || g.kit.panorama);
    if (sensor.sparse && survey)
        sensor.mask(g, v, stats, blank);
    else
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (ground) {
        geometry(g, v, 0);
        rear.display(*this, v);
        if (g.phase == Phase::Ground && !g.site() && g.streaming())
            tyreShadows(scenes[0], v);
        if (queryWater)
            waterfront.issue(v, w, h, blank, shore, stats);
        mark(GpuMarkers::Canopy);
        checkpoint(7);
    }
    glDisable(GL_CULL_FACE);
    for (int i = 0; i < 3; ++i)
        sample(i, tex[i]);
    bindRays(g.system == 1 && g.deep() ? nullOrbits : tex[3]);
    // Water reflections and the orbital optical finder are mutually exclusive.
    sample(4, mirrored                                                   ? reflection.tex
              : (g.onRock() || (g.orbit() && !g.system && !g.transit())) ? tex[6]
                                                                         : 0);
    sample(5, tex[4]);
    sample(6, tex[5]);
    sample(7, landscape);
    sample(8, atlas);
    sample(9, spectrum);
    sample(13, airTable);
    bool nearby =
        !g.system && !g.flight.martian && g.phase == Phase::Space &&
        (g.flight.lunar || ((g.ship.pos - core).GetSquaredLength() > 1.6e8 &&
                            length(moonOffset(g.earth) - earth.global((g.ship.pos - core) * orbitalScale(0))) <
                                (lunarTiles.handle ? 182000. : 156000.)));
    bool detail = lunarTiles.update(nearby || g.onMoon());
    glActiveTexture(GL_TEXTURE15);
    glBindTexture(GL_TEXTURE_2D_ARRAY, detail ? lunarTiles.handle : overflight);
    glActiveTexture(GL_TEXTURE0);
    if (lunarDraw && moonMesh.ready())
        drawSelene(g, v);
    const auto shift = ground ? scenes[g.site()].moving.origin : V{};
    int vessels = 0;
    GLfloat launches[12], tracks[12];
    if (ground && !g.site() && !below && stats.quality && v.pos.y < 143. &&
        flat(v.pos, {-70, 0, -7.5}) < 366.) {
        auto& sea = g.ferries();
        for (int j = 0; j < SeaTraffic::count; ++j) {
            const auto& ship = sea.ships[j];
            V p = ship.centre - shift;
            if (ship.speed < .15 || length(ship.centre - v.pos) > 283. ||
                !v.visible(ship.centre + ship.Z * 9., 27.))
                continue;
            auto xy = launches + vessels * 4;
            xy[0] = float(p.x);
            xy[1] = float(p.z);
            xy[2] = float(-ship.Z.x);
            xy[3] = float(-ship.Z.z);
            // Recent waterline points lie on the analytic route. No wake
            // histories, particles, vertex allocation or readback.
            for (int k = 0; k < 3; ++k) {
                ShuttleBoat old;
                old.steer(j, g.earth - 10. * (k + 1) / ShuttleBoat::cruise);
                tracks[vessels * 4 + k] = float((old.centre - ship.centre).Dot(ship.R));
            }
            tracks[vessels * 4 + 3] = float(ship.speed / ShuttleBoat::cruise);
            ++vessels;
        }
    }
    auto viewSky = [&](const Program& prog) {
        prog.use();
        prog.set("eye", v.pos - shift);
        prog.set("portDistance", float(flat(v.pos, initial)));
        prog.atmosphere(weather);
        dome.bind(prog, weather);
        prog.set("cirrus", float(weather.highU), float(weather.highV));
        prog.set("selene", detail ? lunarTiles.level + 1 : -1);
        prog.frame("camera", v.x, v.y, v.z);
        prog.set("fov", float(v.sx), float(v.sy));
        prog.set("time", float(fmod(g.proper, 8192.)));
        prog.set("diskPhase", float(fmod(g.earth / 65536., 1.)));
        prog.set("world", g.system);
        prog.set("other", g.destination());
        prog.set("space", int(g.orbit()));
        prog.set("quality", mirrored ? stats.quality : 0);
        prog.set("alt", float(level));
        prog.set("sun", groundLight);
        prog.set("site", g.site());
        prog.set("seaLevel", float(waterline));
        WindSea wind(shift, g.proper);
        prog.set("oceanPhase", wind.phase);
        prog.set("oceanWarp", wind.warp);
        prog.set("localPatch", int(patchVisible));
        auto& wave = g.ripples;
        bool dynamic = wave.site == g.site();
        prog.set("field", V(wave.center.x - shift.x, wave.center.z - shift.z,
                            dynamic ? 1. / (Ripples::spacing * Ripples::side) : 0.));
        prog.set("tide", V(tide.centre, tide.amplitude, tide.speed));
        prog.set("resolution", float(w), float(h));
        int n = ground ? std::min(g.water.count, stats.quality ? 8 : g.mode == Mode::Drone ? 5 : 3) : 0;
        prog.set("boatCount", vessels);
        if (vessels && prog.get("launches[0]") >= 0) {
            glUniform4fv(prog.get("launches[0]"), vessels, launches);
            glUniform4fv(prog.get("runout[0]"), vessels, tracks);
        }
        prog.set("wakeCount", n);
        if (n && prog.get("wake[0]") >= 0) {
            GLfloat foam[32], velocities[16], marks[32];
            for (int j = 0; j < n; ++j) {
                auto& a = g.water.wakes[j];
                V source = a.p;
                double radius = a.source == WaterFrame::Downwash ? -a.width : a.width;
                if (a.source == WaterFrame::Bow) {
                    radius = g.site() == 1 ? std::clamp(.85 * a.width, .525, 1.55) : .525;
                    source += a.speed * std::min(.21, .74 / std::max(.01, length(a.speed)));
                }
                foam[j * 4] = float(source.x - shift.x);
                foam[j * 4 + 1] = float(source.z - shift.z);
                foam[j * 4 + 2] = float(radius);
                foam[j * 4 + 3] = float(a.source == WaterFrame::Nozzle ? -a.level : a.level);
                velocities[j * 2] = float(a.speed.x);
                velocities[j * 2 + 1] = float(a.speed.z);
                marks[j * 4] = a.footprint.x;
                marks[j * 4 + 1] = a.footprint.y;
                marks[j * 4 + 2] = a.footprint.z;
                marks[j * 4 + 3] = float(a.surface);
            }
            glUniform4fv(prog.get("wake[0]"), n, foam);
            glUniform2fv(prog.get("wakeFlow[0]"), n, velocities);
            if (g.site() == 1 && prog.get("keel[0]") >= 0)
                glUniform4fv(prog.get("keel[0]"), n, marks);
        }
    };
    if (weather.visible > 0.) {
        if (dome.update(weather, groundLight, g.earth, stats.quality, blank, primary))
            ++stats.calls;
    } else if (dome.image && glfwGetTime() - dome.seen > 6.)
        dome.release();
    if (waterVisible)
        sample(5, background.hemisphere);
    if (waterVisible || patchVisible) {
        sample(9, rippleField);
        const auto& ring = g.ripples;
        if (ring.site == g.site() &&
            (rippleUpdate != ring.sequence || std::abs(rippleTime - g.proper) > .053)) {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, Ripples::side, Ripples::side, GL_RG, GL_FLOAT,
                            ring.cells.data());
            rippleUpdate = ring.sequence;
            rippleTime = g.proper;
        }
        // Night Sea's existing height-and-normal map reuses the Earth raster
        // slot during the water pass. Neither world needs the other map here.
        if (waterVisible)
            sample(8, elevation[0]);
        auto& swell = background.ocean(patchVisible);
        viewSky(swell);
        if (patchVisible) {
            swell.set("solarAxis", localSun);
            auto phase = [&](double rate) { return float(std::fmod(rate * g.earth, 1.)); };
            glUniform4f(swell.get("weather"), phase(.00086), phase(.00086 * .56), phase(.00033),
                        phase(.00086 * 2.51));
            swell.set("fogDrift", phase(.00064));
            swell.frame("starBasis", catalogueRay(earth.x), catalogueRay(earth.y), catalogueRay(earth.z));
            V moon = earth.local(moonOffset(g.earth)) - V(0, bodies[3].radiusKm + v.pos.y * .001, 0);
            V n = unit(moon);
            glUniform4f(swell.get("groundMoon"), float(n.x), float(n.y), float(n.z),
                        float(bodies[moonId].radiusKm / length(moon)));
        }
        glBindVertexArray(oceanVAO);
        glDrawElements(GL_TRIANGLES, patchVisible ? localIndices : oceanIndices, GL_UNSIGNED_SHORT,
                       patchVisible ? reinterpret_cast<void*>(sizeof(GLushort) * oceanIndices) : nullptr);
        sample(9, spectrum);
        if (waterVisible) {
            sample(8, atlas);
            sample(5, tex[4]);
        }
        stats.calls++;
        mark(GpuMarkers::Water);
    }
    glBindVertexArray(blank);
    auto& sky = background.screen(g);
    viewSky(sky);
    remoteSky(sky, g);
    sky.set("skyPosition", float(v.pos.x), float(v.pos.z));
    V dive(0., eyeDepth, 0.);
    if (eyeDepth > -.2) {
        auto slope = [&](V d) {
            return std::clamp((g.waterAt(v.pos - d) - g.waterAt(v.pos + d)) / .8, -.84, .84);
        };
        dive.x = slope({.4, 0., 0.});
        dive.z = slope({0., 0., .4});
    }
    planets.earth(sky, g.earth);
    sky.set("dive", dive);
    if (earthView) {
        sky.set("solarAxis", localSun);
        sky.set("redPlanet", int(g.nearMars()));
        if (g.nearMars() || (!g.system && g.deep())) {
            auto r = marsFrame(g.earth);
            auto map = [&](V d) { return g.deep() ? d : earth.local(d); };
            sky.frame("marsBasis", map(r.x), map(r.y), map(r.z));
            if (g.nearMars()) {
                V observer = g.flight.martian ? (v.pos - core) * g.orbitScale()
                                              : (v.pos + V(0., marsM + marsHeight(g.luna.anchor), 0.)) * .001;
                sky.set("marsEye", observer);
                sky.set("poles", float(marsRelief({0., pi * .5})), float(marsRelief({0., -pi * .5})));
                sky.set("marsGround", int(moonMesh.ready()));
                sample(7, moonMesh.height);
                glActiveTexture(GL_TEXTURE0);
                sky.set("lunarFar", int(!lunarDraw || !moonMesh.ready()));
            }
        }
        // Wrap each octave separately. A fast-forward crossing a large time
        // boundary must not replace the cloud field in a single frame.
        auto phase = [&](double rate) { return float(std::fmod(rate * g.earth, 1.)); };
        glUniform4f(sky.get("weather"), phase(.00086), phase(.00086 * .56), phase(.00033),
                    phase(.00086 * 2.51));
        sky.set("fogDrift", phase(.00064));
        sky.frame("starBasis", catalogueRay(earth.x), catalogueRay(earth.y), catalogueRay(earth.z));
        sky.frame("earthBasis", earth.meridian, earth.pole, earth.west);
        sky.frame("toGeo", earth.geographic(earth.x), earth.geographic(earth.y), earth.geographic(earth.z));
        if (!g.system && !g.deep() && !g.nearMars()) {
            V eyeKm = g.powered() ? g.launch.p.r
                      : g.orbit() ? (v.pos - core) * (bodies[3].radiusKm / radius)
                                  : V(0, bodies[3].radiusKm + v.pos.y * .001, 0);
            V offset = moonOffset(g.earth);
            if (g.onRock()) {
                V radial = v.pos + V(0., seleneM + moonHeight(g.luna.anchor), 0.);
                eyeKm = earth.local(offset) + radial * .001;
                sky.set("earthDisc", -eyeKm / orbitalScale(0));
                sky.set("lunarFar", int(!lunarDraw || moonMesh.rows < lolaRows));
            }
            V moon = earth.local(offset) - eyeKm;
            V side = -unit(offset), west = unit(side.Cross({0., 1., 0.}));
            sky.frame("lunarBasis", earth.local(side), earth.local(west.Cross(side)), earth.local(west));
            V normal = unit(moon);
            glUniform4f(sky.get("groundMoon"), float(normal.x), float(normal.y), float(normal.z),
                        float(bodies[moonId].radiusKm / length(moon)));
        }
    }
    sky.set("inThroat", g.transit() ? float(g.pathPhase()) : -1.f);
    if (g.transit()) {
        auto& p = g.passage;
        auto q = p.basis(g.entryNormal);
        sky.frame("throatFrame", q.turn({1., 0., 0.}), q.turn({0., 1., 0.}), q.turn({0., 0., 1.}));
        auto tilt = Quaternion::axis(V(p.offset.y, -p.offset.x, 0.) / p.scale());
        sky.frame("throatTilt", tilt.turn({1., 0., 0.}), tilt.turn({0., 1., 0.}), tilt.turn({0., 0., 1.}));
        glUniform4f(sky.get("tubeState"), float(p.l / Passage::neck()), float(p.offset.x / p.scale()),
                    float(p.offset.y / p.scale()), float(p.twist));
        sky.set("tubeDrift", {p.lateral.x * .062, p.lateral.y * .062, fmod(g.duration * .624, 2. * pi)});
    }
    if (g.orbit() && (g.system || g.transit() || g.deep())) {
        V sat = positionOf(6, g.earth), mouth = saturnMouth(g.earth);
        V host = sat - mouth, n = unit(host);
        glUniform4f(sky.get("hostDisc"), float(n.x), float(n.y), float(n.z),
                    float(bodies[6].radiusKm / length(host)));
        sky.set("hostLight", unit(-sat));
        if (!g.system && g.deep()) {
            V rel = mouth - g.cruisePos, dir = unit(rel);
            double r = mouthKm / std::max(mouthKm, length(rel));
            if (r < .13 * v.sy / h)
                r = 0.;
            double q;
            if (r > 0. && hitSphere(g.cruisePos, mouth, sat, bodies[6].radiusKm, q))
                r = 0.;
            glUniform4f(sky.get("saturnGate"), float(dir.x), float(dir.y), float(dir.z), float(r));
        }
    }
    V localCamera(0, level * orbitEntry, 0);
    if (g.powered())
        localCamera = core + g.launch.cameraKm(v.pos - g.ship.pos) / orbitalScale(0);
    if (g.phase == Phase::Descending)
        localCamera = mix(landing + g.entryNormal * landingRange, localCamera, smooth(g.duration / 2.17));
    if (g.entering())
        localCamera = core + V(0., (bodies[3].radiusKm + std::max(.001, v.pos.y * .001)) / orbitalScale(0), 0.);
    sky.set("mouth",
            g.entering() ? core + earth.local(earthFrame(g.parkingEpoch()).global(gate - core)) : gate);
    sky.set("localObserver", localCamera);
    sky.set("inCruise", int(g.deep()));
    const V beta = g.course() * g.beta();
    sky.set("boostVelocity", beta);
    sky.set("wideFinder", int(v.spherical));
    if (!g.system && !g.transit() && (!ground || level > .001 || g.entering() || g.onRock())) {
        V eyeKm = ((g.orbit() ? v.pos : localCamera) - core) * orbitalScale(0);
        if (g.nearMars())
            eyeKm = g.flight.martian ? (v.pos - core) * g.orbitScale()
                                     : (v.pos + V(0., marsM + marsHeight(g.luna.anchor), 0.)) * .001;
        else if (g.onRock())
            eyeKm = earth.local(moonOffset(g.earth)) +
                    (v.pos + V(0., seleneM + moonHeight(g.luna.anchor), 0.)) * .001;
        auto m = meterSun(g, earth, eyeKm, v.x, v.y, v.z, v.sx, v.sy, beta);
        glUniform4f(sky.get("flareSource"), float(m.axis.x), float(m.axis.y), float(m.axis.z),
                    float(m.angular));
        sky.set("metering", float(m.visible), float(m.glare));
        sky.set("darkGain", float(pupil.update(g.proper, m.reflected + .06 * m.glare)));
    }
    stats.celestialBodies = 0;
    if (g.deep()) {
        struct Body {
            V dir, light;
            double radius, range;
            int id;
        };
        std::array<Body, 10> list{};
        int count = 0;
        if (g.system == 1) {
            EchoObserver a(g.cruisePos);
            sky.set("hole", -a.normal);
            sky.set("circular", a.spin);
            sky.set("orbitView",
                    V(a.lapse, a.drag, a.radius * a.eastScale * std::hypot(a.normal.x, a.normal.z)));
        } else
            sky.set("hole", blackHole);
        for (int j = 0; j < systemSize(g.system); ++j) {
            int i = systemMember(g.system, j);
            if (i == 9)
                continue;
            V p = positionOf(i, g.earth), to = p - g.cruisePos, dir = unit(to);
            double range = std::max(1., length(to)), r = bodies[i].radiusKm / range;
            if (g.system == 1) {
                // Do not draw a straight-line planet through the shadow.
                double hit;
                if (hitSphere(g.cruisePos, p, {}, 3. * massKm, hit))
                    continue;
            }
            if (!v.spherical) {
                double extent = i == central(g.system) ? 5.5 : i == 6 ? 2.4 : 1.03;
                double disk = std::max(8. * v.sy / h, extent * r);
                auto cone = observedCone(dir, sqrt(std::max(0., 1. - disk * disk)), beta);
                double c = cone.cosine;
                if (c > 0. && !v.visible(v.pos + cone.axis * c, sqrt(std::max(0., 1. - c * c)) + .0001))
                    continue;
            }
            // Back to front makes transits and occultations work for any ID.
            int index = count++;
            while (index > 0 && list[index - 1].range < range) {
                list[index] = list[index - 1];
                --index;
            }
            list[index] = {dir, unit(-p), r, range, i};
        }
        GLfloat data[40]{}, suns[40]{};
        for (int j = 0; j < count; ++j) {
            auto& item = list[j];
            for (int k = 0; k < 3; ++k) {
                data[4 * j + k] = float(item.dir[k]);
                suns[4 * j + k] = float(item.light[k]);
            }
            data[4 * j + 3] = float(item.radius);
            suns[4 * j + 3] = float(item.id);
        }
        stats.celestialBodies = count;
        sky.set("bodyCount", count);
        glUniform4fv(sky.get("systemBody[0]"), count, data);
        glUniform4fv(sky.get("bodySun[0]"), count, suns);
        if (!g.system) {
            V nearSide = -unit(moonOffset(g.earth)), west = unit(nearSide.Cross({0, 1, 0}));
            sky.frame("lunarBasis", nearSide, west.Cross(nearSide), west);
        }
    }
    glDepthMask(GL_FALSE);
    // Blend the already depth-resolved town over the four ground caches.
    // Destination alpha stores the fade of the closest visible surface.
    bool coastBlend = (g.powered() || g.entering()) && ground && level > 0.;
    // Source alpha fades the last rings into the distant panorama. Stop the
    // fullscreen triangle against nearby opaque geometry before sky shading.
    bool mountainBlend = ground && (g.site() == 2 || g.site() == 3);
    if (coastBlend || mountainBlend) {
        if (mountainBlend)
            glDepthRange(0., .99986);
        else
            glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE_MINUS_DST_ALPHA, GL_DST_ALPHA);
    }
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (coastBlend || mountainBlend) {
        if (mountainBlend)
            glDepthRange(0., 1.);
        else
            glEnable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    mark(GpuMarkers::Sky);
    if (waterVisible && stats.quality > 0 && tide.amplitude > 8. && tide.centre > -268. && tide.centre < 546.) {
        bool forwardSheet = v.visible({0., waterline + tide.amplitude, std::max(-29., tide.centre)}, 303.);
        if (forwardSheet) {
            viewSky(mist);
            bool broken = tide.centre < 104.;
            if (broken)
                sample(8, elevation[0]);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDrawArraysInstanced(GL_TRIANGLES, 0, 6, broken ? 640 : 384);
            if (broken)
                sample(8, atlas);
            glDisable(GL_BLEND);
            ++stats.calls;
        }
    }
    if ((waterVisible || patchVisible) && g.ripples.bursts &&
        (g.ripples.site == g.site() || (g.site() == 1 && !g.ripples.active()))) {
        // Batch the entire near field in one draw. Transfer only origins and
        // launch properties. The GPU reconstructs all trajectories analytically.
        const auto& ring = g.ripples;
        static_assert(Ripples::capacity == 64);
        GLfloat data[8 * Ripples::capacity];
        int count = 0;
        for (int j = 0; j < ring.bursts; ++j) {
            const auto& burst = ring.spray[j];
            if (!v.visible(burst.p, 3.2))
                continue;
            V d = burst.p - v.pos;
            if (d.Dot(d) > (waterVisible ? 35. * 35. : 22. * 22.))
                continue;
            auto a = data + 8 * count++;
            a[0] = float(d.x);
            a[1] = float(d.y);
            a[2] = float(d.z);
            a[3] = float(burst.age * Ripples::interval + ring.time);
            a[4] = float(burst.v.x);
            a[5] = float(burst.v.z);
            a[6] = waterVisible ? burst.amount * 1.42f : burst.amount;
            a[7] = waterVisible && burst.amount > .54 ? -float(burst.seed + 1u) : float(burst.seed);
        }
        if (count) {
            spray.use();
            spray.frame("camera", v.x, v.y, v.z);
            spray.set("fov", float(v.sx), float(v.sy));
            spray.set("light", float(.24 + .75 * smooth((groundLight.y + .09) * 4.6)));
            glUniform4fv(spray.get("emission[0]"), count * 2, data);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDrawArraysInstanced(GL_TRIANGLES, 0, 6, count * 16);
            glDisable(GL_BLEND);
            ++stats.calls;
        }
    }
    if (v.exterior && g.mode == Mode::Drone && g.quad.live && ground &&
        *std::max_element(g.quad.speed.begin(), g.quad.speed.end()) >= 70.) {
        const auto& q = g.quad;
        auto cameraSpace = [&](V d) { return V(d.Dot(v.x), d.Dot(v.y), d.Dot(v.z)); };
        rotor.use();
        rotor.frame("body", cameraSpace(q.q.turn({1., 0., 0.})), cameraSpace(q.top()), cameraSpace(-q.nose()));
        rotor.set("relative", cameraSpace(g.drone.pos - v.pos));
        const F hubs[] = {floats(q.spec().hub(0)), floats(q.spec().hub(1)), floats(q.spec().hub(2)),
                          floats(q.spec().hub(3))};
        static_assert(sizeof(F) == 3 * sizeof(float));
        glUniform3fv(rotor.get("hubs[0]"), 4, &hubs[0].x);
        rotor.set("radius", float(q.spec().radius));
        rotor.set("micro", int(q.type == Quad::Micro));
        rotor.set("fov", float(v.sx), float(v.sy));
        rotor.set("illumination", float(.31 + .47 * smooth((groundLight.y + .03) * 6.) +
                                        .25 * saturate(q.top().Dot(groundLight))));
        glUniform4f(rotor.get("phases"), float(q.theta[0]), float(q.theta[1]), float(q.theta[2]),
                    float(q.theta[3]));
        glUniform4f(rotor.get("omega"), float(q.speed[0]), float(q.speed[1]), float(q.speed[2]),
                    float(q.speed[3]));
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glBindVertexArray(blank);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, 4);
        glDisable(GL_BLEND);
        ++stats.calls;
    }
    if ((g.mode == Mode::Ship && !g.freeLook) || (g.mode == Mode::Car && !v.exterior && !g.roadSeat())) {
        glDepthMask(GL_TRUE);
        glDepthRange(0., g.padStack() ? 1. : .04);
        glEnable(GL_CULL_FACE);
        if (!g.padStack()) {
            if (g.tracking())
                scenes[g.site()].vehicleView(g);
            else
                scenes[g.site()].console(g, width, height);
            geometry(g, v, 3);
        }
        double power = g.onThrusters() ? g.luna.nozzle
                       : g.entering()  ? g.descent.throttle
                       : g.powered()   ? g.launch.power()
                       : g.deep()      ? g.beta()
                                       : g.flight.burn;
        double plasma = g.entering() ? smooth((g.descent.heat - 40000.) / 1.37e6) : 0.;
        if (g.tracking() && (power > .002 || plasma > .002)) {
            glDisable(GL_CULL_FACE);
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE);
            jet.use();
            glBindVertexArray(blank);
            sample(0, tex[0]);
            jet.set("noiseMap", 0);
            jet.set("fov", float(v.sx), float(v.sy));
            auto t = g.trackingView();
            auto cam = [&](V local) {
                V d = g.vessel().turn(local);
                return V(v.x.Dot(d), v.y.Dot(d), v.z.Dot(d));
            };
            V axis = cam({0., 0., 1.}), center = V(0., t.rise, t.distance) - axis * t.offset - cam(t.focus);
            jet.set("axis", axis);
            jet.set("power", V(fmod(g.proper * .89, 24.), sqrt(saturate(power)),
                               g.powered() ? g.launch.level * .69 : 1.));
            // All nozzles of each cluster share a shader and one draw.
            // The ambient pressure is already in the air-column solver.
            double expansion =
                g.powered() ? smooth(saturate(
                                  log(101326. / (1. + atmosphere(g.launch.altitude() * 1000.).pressure)) / 8.5))
                : g.entering() || (g.onThrusters() && g.lowFlight()) ? 0.
                                                                     : 1.;
            jet.set("expansion", float(expansion));
            GLfloat ports[14 * 3]{}, directions[14 * 3]{};
            jet.set("individual", 0);
            int count = 0;
            auto port = [&](V p) {
                V start = center + cam(p);
                for (int k = 0; k < 3; k++)
                    ports[3 * count + k] = float(start[k]);
                count++;
            };
            auto cluster = [&](double distance, double size, double spread) {
                glEnable(GL_CULL_FACE);
                glUniform3fv(jet.get("ports[0]"), count, ports);
                jet.set("settings", V(distance * (.21 + .79 * power), size, spread));
                glDrawArraysInstanced(GL_TRIANGLES, 0, 16 * 12, count);
                ++stats.calls;
                count = 0;
            };
            if (g.onThrusters()) {
                // Four belly nozzles use the same ports as the landing rig.
                jet.set("axis", cam({0., -1., 0.}));
                double length = std::clamp(g.luna.radar.clearance + .28, .3, g.lowFlight() ? 3.75 : 2.51);
                for (int i : {-1, 1})
                    for (int k : {-1, 1})
                        port({i * 1.45, -g.flight.kit.body().span.y * .5 + .29, k * 1.36});
                cluster(length, .227, .325 + .83 * expansion);
            } else if (g.entering()) {
                V up = g.vessel().local(V(0., 1., 0.));
                center -= cam(up) * (10. * g.descent.canopy);
                if (plasma > .002) {
                    V flow = {0., sin(g.descent.attack * pi / 180.), cos(g.descent.attack * pi / 180.)};
                    jet.set("axis", cam(flow));
                    auto span = g.flight.kit.body().span;
                    jet.set("wing", cam({1., 0., 0.}));
                    jet.set("start", center + cam({0., -.16, .0}));
                    jet.set("power", V(fmod(g.proper, 512.), sqrt(plasma), -1.));
                    jet.set("settings", span);
                    // A detached shock and a dimmer outer envelope in
                    // wind coordinates. Depth tested against the real hull.
                    glDrawArrays(GL_TRIANGLES, 0, 48 * 28 * 6 * 2);
                    ++stats.calls;
                } else {
                    jet.set("axis", cam(-up));
                    for (int s : {1, -1})
                        for (int k : {-1, 1})
                            port({s * 1.24, -.93, k * 1.64});
                    cluster(5.1, .35, .65);
                }
            } else if (!g.powered()) {
                const auto& kit = g.flight.kit;
                for (int i = 0; i < kit.mainCount(); ++i)
                    port(kit.exhaustPoint(i));
                const double aperture = kit.imported()     ? kit.engineRadius() * .928
                                        : kit.pick[1] == 1 ? .593
                                                           : .456;
                cluster(5.8 * sqrt(kit.thrust(g.boost) / 408000. * (2. / kit.mainCount())), aperture, 2.11);
            } else {
                auto& kit = g.launch.kit;
                int level = g.launch.level;
                double size = kit.bellSize(level);
                if (!level) {
                    const auto mean = unit(g.launch.exhaustMean);
                    jet.set("axis", cam(mean));
                    port(V(0., 0., kit.firstEnd() + 1.5) + mean * 1.64);
                    cluster(26., 3.4 * kit.stack(0).width, 4.3 + 13. * expansion);
                }
                for (int i = 0; i < kit.stack(level).bells; i++) {
                    V n = g.launch.nozzleAxis(i), v = cam(n);
                    port(kit.stagePort(level, i) + n * (1.388 * size));
                    for (int k = 0; k < 3; ++k)
                        directions[3 * i + k] = float(v[k]);
                }
                jet.set("individual", 1);
                glUniform3fv(jet.get("directions[0]"), count, directions);
                if (level)
                    cluster(16., size, kit.stack(1).bells == 2 ? 9. : 12.);
                else
                    cluster(7., size * .82, 1.5 + 4. * expansion);
            }
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }
        glDepthRange(0., 1.);
        glDisable(GL_CULL_FACE);
    }
    const bool shelter =
        g.rainZone() && g.roadSeat() && !g.cycling() && !v.exterior && !g.airborneCamera() && !instruments;
    const bool rainPass = ground && g.rainZone() && g.rain.active() && !below && !v.spherical;
    if (rainPass && (g.rain.rate > .001 || g.rain.film > .045) && weather.visible > .001) {
        // Analytic world-space streaks in two wrapping volumes. Use the
        // ordinary depth buffer for coverage, never write a false range.
        V travel{};
        if (g.airborneCamera() || g.mode == Mode::Drone)
            travel = g.quad.velocity;
        else if (g.mode == Mode::Car)
            travel = forward(g.car.yaw) * g.velocity + right(g.car.yaw) * g.motion.lateral;
        showers.use();
        showers.frame("camera", v.x, v.y, v.z);
        showers.set("fov", float(v.sx), float(v.sy));
        showers.set("motion", travel);
        showers.set("origin", V{std::remainder(v.pos.x, 32.), std::remainder(v.pos.y, 32.),
                                std::remainder(v.pos.z, 32.)});
        double density = g.rain.rate * weather.visible;
        glUniform4f(showers.get("weather"), float(std::fmod(g.proper, 256.)),
                    float(smooth((groundLight.y + .14) / .36)), shelter ? 1.27f : .48f, float(h));
        glBindVertexArray(blank);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        int streaks = int((stats.quality == 2 ? 13100 : stats.quality ? 8100 : 4100) * density);
        int pairs = wheelSpray(g, v, showers, stats.quality);
        showers.set("rainCount", streaks);
        showers.set("film", float(g.rain.film));
        if (streaks || pairs) {
            glDrawArraysInstanced(GL_TRIANGLES, 0, 6, streaks + pairs * 160);
            ++stats.calls;
        }
        glDisable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    glDisable(GL_DEPTH_TEST);
    // A registered survey colours actual surfaces. Lens flares are a
    // screen-space optical effect. Their centroids can also be outside
    // the footprint of the sampled beams. Keep them on optical views.
    if (ground && g.streaming() && (!g.site() || g.alpine) && g.phase == Phase::Ground && !v.spherical &&
        !survey)
        runningLights(g, v, smooth((groundLight.y + .096) / .29));
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    mark(GpuMarkers::Overlay);
    if (!survey)
        sensor.sample(g, v, primary, stats, instruments, blank);
    if (instruments) {
        sensor.draw(g, v, primary, stats, width, height, blank, false);
        mark(GpuMarkers::Post);
        return;
    }
    wetFrame = rainPass;
    auto& screen = wetFrame ? wetPost : post;
    screen.use();
    if (wetFrame) {
        glUniform4f(screen.get("drizzle"), float(g.rain.rate * weather.visible), float(g.rain.film),
                    float(std::fmod(g.proper, 256.)), float(shelter ? 1. : 0.));
        if (shelter) {
            auto pane = Windscreen::fit(g);
            auto rig = Windscreen::at(g);
            const auto& blades = g.rain.blades;
            screen.frame("carView", rig.local(v.x * v.sx), rig.local(v.y * v.sy), rig.local(v.z));
            screen.set("head", rig.local(v.pos - g.driverEye()));
            glUniform4f(screen.get("sill"), float(pane.centre), float(pane.halfWidth), float(pane.drop),
                        float(pane.slant() / pane.rise));
            glUniform4f(screen.get("rake"), float(pane.run / pane.rise), float(pane.base), float(pane.slant()),
                        float(saturate(std::abs(g.velocity) / 32.)));
            glUniform4f(screen.get("arms"), float(pane.pivot(0)), float(pane.pivot(1)), float(pane.parked()),
                        float(1. / (pane.park() - pane.end())));
            screen.set("sweep", V{pane.extension(), pane.recess(), double(blades.serial)});
            glUniform4f(screen.get("stroke"), float(blades.elapsed < 0. ? 10. : blades.elapsed),
                        float(blades.span), float(blades.previous), float(blades.gap));
        }
        screen.set("offset", float(std::remainder(v.pos.x, 1024.)), float(std::remainder(v.pos.z, 1024.)));
    }
    sample(0, primary.tex);
    sample(1, primary.depth);
    screen.set("surface", int(ground));
    screen.set("flash", float(g.flash));
    screen.set("glow", float(g.entering() && !g.tracking() ? smooth((g.descent.heat - 40000.) / 1.37e6) : 0.));
    screen.set("immersion", V(eyeDepth, g.mode == Mode::Foot && !g.following() ? g.swim.splash : 0.,
                              std::fmod(g.proper, 512.)));
    screen.frame("waterView", v.x * v.sx, v.y * v.sy, v.z);
    screen.set("waterLight", groundLight);
    screen.set("quality", stats.quality);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (g.deep() && g.system == 1)
        bindRays(tex[3]);
    stats.calls += 2;
    mark(GpuMarkers::Post);
}
void Render::repeatSurface(const Game& g, int width, int height) {
    // Wheel interaction freezes the simulation. Keep the original depth,
    // colour and post uniforms on the GPU. No second snapshot allocation.
    stats.calls = stats.visible = stats.total = stats.terrainPatches = stats.selectedFaces = stats.fullFaces =
        stats.uploaded = stats.lightSources = 0;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glBindVertexArray(blank);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    if (g.sensing()) {
        sensor.draw(g, View(g, width, height), primary, stats, width, height, blank, true);
        return;
    }
    (wetFrame ? wetPost : post).use();
    sample(0, primary.tex);
    sample(1, primary.depth);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++stats.calls;
}
Render::BenchMarks Render::displayPart(const Game& g, int id, Order order, const std::vector<Piece>& assembly,
                                       double angle, double tilt, double magnify, int x, int y, int w, int h,
                                       const Loadout* choice, int focus, const Flotation* launch) {
    V centre;
    double span = scenes[g.site()].exhibit(g, id, order, assembly, choice, focus, centre);
    return displayPrepared(g, centre, span, angle, tilt, magnify, x, y, w, h, launch);
}
Render::BenchMarks Render::displayPrepared(const Game& g, V centre, double span, double angle, double tilt,
                                           double magnify, int x, int y, int w, int h,
                                           const Flotation* launch) {
    auto& stage = scenes[g.site()];
    updatePanels(g, stage);
    glViewport(x, y, w, h);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    world.use();
    V z = forward(angle, -tilt), side = right(angle);
    world.frame("camera", side, side.Cross(z), z);
    world.set("eye", z * (-2.42));
    auto f = float(.244 / magnify);
    world.set("fov", f * w / h, f);
    world.set("world", 0);
    world.set("pass", 4);
    world.set("draft", launch && launch->floats() ? float((launch->waterline - centre.y) / span) : -2.f);
    bool models = false, glass = false;
    for (int k : drawOrder) {
        auto& list = stage.moving[k];
        if (list.empty())
            continue;
        if (detailed(k)) {
            if (!models) {
                vehicle.use();
                vehicle.frame("camera", side, side.Cross(z), z);
                vehicle.set("eye", z * (-2.42));
                vehicle.set("fov", f * w / h, f);
                vehicle.set("world", 0);
                vehicle.set("pass", 4);
                vehicle.set("draft",
                            launch && launch->floats() ? float((launch->waterline - centre.y) / span) : -2.f);
                models = true;
            }
            if (!glass && vehicleInfo[k - firstVehicle].glass) {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glass = true;
            }
        }
        size_t copies = k >= FirstDesign ? design(k, g, list.size()) : 1;
        const bool twoSided = copies > 1 && reflected[k - FirstDesign];
        if (twoSided)
            glDisable(GL_CULL_FACE);
        int shell = stage.bent[0].shape == k ? 0 : stage.bent[1].shape == k ? 1 : -1;
        glBindVertexArray(shell < 0 ? vao[k] : press.array[shell]);
        glBindBuffer(GL_ARRAY_BUFFER, instances[k]);
        glBufferData(GL_ARRAY_BUFFER, list.size() * sizeof(Instance), list.data(), GL_STREAM_DRAW);
        if (k >= Sedan)
            glDrawElementsInstanced(GL_TRIANGLES, meshCount[k], GL_UNSIGNED_SHORT, nullptr,
                                    GLsizei(list.size() * copies));
        else
            glDrawArraysInstanced(GL_TRIANGLES, 0, meshCount[k], GLsizei(list.size()));
        if (copies > 1)
            glVertexAttrib3f(10, 0, 0, 0);
        if (twoSided)
            glEnable(GL_CULL_FACE);
        ++stats.calls;
    }
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    if (glass)
        glDisable(GL_BLEND);
    if (!launch)
        return {};
    auto project = [&](V p) {
        V v = (p - centre) / span + z * 2.42;
        double d = v.Dot(z);
        return V(.5 + (.5 * h / w) * v.Dot(side) / (f * d), .5 - .5 * v.Dot(side.Cross(z)) / (f * d), d);
    };
    return {project(launch->centre), project(launch->buoyancy)};
}
Render::~Render() {
    glDeleteTextures(1, &landAtlas);
    glDeleteTextures(1, &roadAtlas);
    glDeleteTextures(1, elevation);
    glDeleteTextures(1, &skins);
    glDeleteTextures(2, masonry);
    glDeleteTextures(1, &nightAtlas);
    glDeleteTextures(1, &streetArea);
    glDeleteTextures(1, &skyline);
    glDeleteTextures(1, &neighbourhood);
    glDeleteTextures(1, &snow);
    glDeleteTextures(2, soil);
    glDeleteTextures(1, &landscape);
    glDeleteTextures(1, &overflight);
    glDeleteTextures(1, &airTable);
    glDeleteTextures(1, &lunarTiles.handle);
    glDeleteTextures(1, &atlas);
    glDeleteTextures(1, &spectrum);
    glDeleteTextures(1, &rippleField);
    glDeleteTextures(1, &trackField);
    glDeleteBuffers(1, &oceanIndex);
    glDeleteVertexArrays(1, &oceanVAO);
    glDeleteBuffers(1, &landOrigins);
    glDeleteBuffers(1, &landMesh);
    glDeleteBuffers(1, &landIndex);
    glDeleteVertexArrays(1, &landVao);
    glDeleteTextures(7, tex);
    glDeleteTextures(1, &nullOrbits);
    glDeleteBuffers(Count, mesh);
    glDeleteBuffers(Count, faces);
    glDeleteBuffers(Count, instances);
    glDeleteBuffers(maxBlueprints, repeats);
    glDeleteVertexArrays(Count, vao);
    glDeleteVertexArrays(1, &blank);
    glDeleteQueries(8, queries);
}
} // namespace tide
