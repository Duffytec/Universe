#include "Render.h"
#include "RearLens.h"
#include <chrono>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>

namespace tide {
namespace {
void bindSensor(int slot, GLuint tex) {
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, tex);
}
void optics(const Program& pr, const Game& g, const View& v) {
    if (RearLens::live(g)) {
        RearLens camera(g);
        glUniform4f(pr.get("parking"), float(camera.height), float(camera.halfWidth), float(camera.bend),
                    float(camera.overhang));
        glUniform4f(pr.get("mounting"), float(sin(RearLens::pitch)), float(cos(RearLens::pitch)),
                    float(camera.clearance), float(RearLens::offset));
        pr.set("tangent", float(v.sx), float(v.sy));
    } else
        glUniform4f(pr.get("parking"), 0.f, 0.f, 0.f, 0.f);
    pr.set("lunarProjection", int(g.onRock()));
    pr.set("rayHeight", V{v.x.y * v.sx, v.y.y * v.sy, v.z.y});
    pr.set("seaDrop", float(g.site() == 0 ? v.pos.y + 2. : g.site() == 1 ? v.pos.y - g.ocean().height : -1.));
}
void little(std::ostream& out, uint32_t x, int n = 4) {
    for (int i = 0; i < n; ++i)
        out.put(char(x >> (i * 8)));
}
void writeFloat(std::ostream& out, float x) {
    uint32_t n;
    static_assert(sizeof(n) == sizeof(x));
    std::memcpy(&n, &x, sizeof(x));
    little(out, n);
}
void vectorTo(std::ostream& out, const char* name, V v) {
    out << name << ' ' << v.x << ' ' << v.y << ' ' << v.z << '\n';
}
} // namespace
// Only an explicit shutter request transfers the complete scan. For live
// ranging the vertex shader writes two distances into a separate small buffer.
void Render::Sensor::Readback::allocate(size_t bytes) {
    if (!buffer)
        glGenBuffers(1, &buffer);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
    glBufferData(GL_PIXEL_PACK_BUFFER, GLsizeiptr(bytes), nullptr, GL_STREAM_READ);
}
void Render::Sensor::Readback::submit() {
    fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
}
int Render::Sensor::Readback::ready(bool wait) {
    if (!fence)
        return 0;
    GLenum state =
        glClientWaitSync(fence, wait ? GL_SYNC_FLUSH_COMMANDS_BIT : 0, wait ? GL_TIMEOUT_IGNORED : 0);
    if (state == GL_TIMEOUT_EXPIRED)
        return 0;
    glDeleteSync(fence);
    fence = nullptr;
    return state == GL_WAIT_FAILED ? -1 : 1;
}
void Render::Sensor::Readback::clear() {
    if (fence)
        glDeleteSync(fence);
    if (buffer)
        glDeleteBuffers(1, &buffer);
    fence = nullptr;
    buffer = 0;
    mapped = nullptr;
}
Render::Sensor::Readback::~Readback() {
    clear();
}

bool Render::Sensor::Shot::write(std::vector<uint16_t> pixels) const {
    // A temporary directory is only published after the entire synchronous
    // pair is closed. Never silently mix captures or overwrite an old one.
    try {
        auto time = std::chrono::system_clock::now().time_since_epoch();
        auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(time).count();
        auto stem = std::string("scan-") + std::to_string(stamp);
        auto dir = to / (stem + ".part");
        fs::create_directories(to);
        if (fs::exists(to / stem) || !fs::create_directory(dir))
            return false;
        auto start = [&](const char* name) {
            std::ofstream out;
            out.exceptions(std::ios_base::failbit | std::ios_base::badbit);
            out.open(dir / name, std::ios::binary);
            return out;
        };
        const auto& f = frame;
        int count = 0;
        std::array<int, ScanTrail::slots> counts{};
        const size_t words = size_t(f.beams) * f.rings * 4;
        auto keep = [&](size_t i) {
            return pixels[i + 2] && (!trail.count || trail.retain(int(i / words), pixels[i]));
        };
        for (size_t i = 0; i < scanBytes / 2; i += 4)
            if (keep(i)) {
                ++count;
                ++counts[i / words];
            }
        auto ply = start("cloud.ply");
        ply << "ply\nformat binary_little_endian 1.0\ncomment metres, right up back, camera at origin\n"
               "element vertex "
            << count
            << "\nproperty float x\nproperty float y\nproperty float z\n"
               "property uchar red\nproperty uchar green\nproperty uchar blue\nend_header\n";
        for (size_t i = 0; i < scanBytes / 2; i += 4) {
            if (!keep(i))
                continue;
            const size_t face = i / words;
            V p;
            if (trail.count) {
                auto& a = trail.samples[face];
                p = trail.base.axes(a.centre - trail.base.centre +
                                    a.point(pixels[i], pixels[i + 1], pixels[i + 2]));
            } else {
                double z = pixels[i + 2] / 256.;
                double x = ((pixels[i] + .5) * 2. / f.width - 1.) * f.sx * z;
                double y = ((pixels[i + 1] + .5) * 2. / f.height - 1.) * f.sy * z;
                p = {x, y, z};
                if (face == 1)
                    p = {z, y, -x};
                if (face == 2)
                    p = {-x, y, -z};
                if (face == 3)
                    p = {-z, y, x};
            }
            writeFloat(ply, float(p.x));
            writeFloat(ply, float(p.y));
            writeFloat(ply, float(-p.z));
            auto rgb = pixels[i + 3];
            ply.put(char(((rgb >> 11) * 255 + 15) / 31));
            ply.put(char((((rgb >> 5) & 63) * 255 + 31) / 63));
            ply.put(char(((rgb & 31) * 255 + 15) / 31));
        }
        ply.close();
        if (imageBytes) {
            // Top and bottom row conventions of GL and positive-height
            // DIBs coincide. Copy RGB only, without HUD or lens effects.
            auto bmp = start("camera.bmp");
            unsigned pitch = (f.width * 3u + 3u) & ~3u;
            bmp << "BM";
            for (unsigned x : {54u + pitch * f.height, 0u, 54u, 40u, unsigned(f.width), unsigned(f.height)})
                little(bmp, x);
            little(bmp, 1, 2);
            little(bmp, 24, 2);
            for (unsigned x : {0u, pitch * f.height, 2835u, 2835u, 0u, 0u})
                little(bmp, x);
            const auto* first = reinterpret_cast<const uint8_t*>(pixels.data()) + scanBytes;
            std::vector<char> row(pitch);
            for (int y = 0; y < f.height; ++y) {
                auto s = first + size_t(y) * f.width * 4;
                for (int x = 0; x < f.width; ++x) {
                    row[x * 3] = char(s[x * 4 + 2]);
                    row[x * 3 + 1] = char(s[x * 4 + 1]);
                    row[x * 3 + 2] = char(s[x * 4]);
                }
                bmp.write(row.data(), pitch);
            }
            bmp.close();
        }
        auto txt = start("calibration.txt");
        txt << std::setprecision(17) << "universe 1\nsite " << f.site << "\nmount " << f.mount << "\nearth_s "
            << f.earth << "\nproper_s " << f.proper << "\nimage_px " << f.width << ' ' << f.height
            << "\ncolour_frame " << (imageBytes ? "camera.bmp" : "none")
            << "\n# Pinhole fx fy cx cy in pixels, origin at top-left pixel centre, u right v down\n"
               "intrinsics "
            << f.width / (2. * f.sx) << ' ' << f.height / (2. * f.sy) << ' ' << (f.width - 1) * .5 << ' '
            << (f.height - 1) * .5 << "\nangular_grid " << f.beams * f.views() << ' ' << f.rings
            << "\nrange_m 248\nz_step_m 0.00390625\nreturns " << count << '\n';
        vectorTo(txt, "origin_m", f.pos);
        vectorTo(txt, "right", f.right);
        vectorTo(txt, "up", f.up);
        vectorTo(txt, "forward", f.forward);
        txt << "# local_world_m = origin_m + right*x + up*y - forward*z\n";
        if (trail.count) {
            if (trail.rotary)
                txt << "rotation_quadrants 4\nrotation_hz " << trail.hertz() << "\nvertical_deg -30 30\n"
                    << "angular_steps " << f.beams * 4 << "\n";
            if (trail.rotary && trail.sectors == 5)
                txt << "nadir_cone_deg 60\n";
            txt << "strip " << trail.count << "\ncurrent " << trail.head
                << "\n# Sequential blocks in cloud.ply follow station number, not time."
                   "\n# station id count proper_s mount width height sx sy ox oy oz right.xyz up.xyz "
                   "forward.xyz"
                   "\n# Positions and axes here use local_world_m. See origin_m above for the PLY frame.\n";
            for (int i = 0; i < trail.count; ++i) {
                auto& p = trail.samples[i];
                txt << "station " << i << ' ' << counts[i] << ' ' << p.time << ' ' << p.mount << ' ' << p.width
                    << ' ' << p.height << ' ' << p.sx << ' ' << p.sy;
                for (auto v : {p.centre, p.x, p.y, p.z})
                    txt << ' ' << v.x << ' ' << v.y << ' ' << v.z;
                txt << '\n';
            }
        } else if (f.panorama)
            txt << "views 4\nsector_yaw_deg 0 90 180 270\nvertical_deg -30 30\n"
                   "# Intrinsics are per quadrant. PLY coordinates use the front frame for all quadrants.\n";
        else
            txt << "# u=cx+fx*x/(-z), v=cy-fy*y/(-z). Visible surfaces only. RGB565 in PLY.\n";
        txt.close();
        fs::rename(dir, to / stem);
        return true;
    } catch (...) {
        return false;
    }
}
void Render::Sensor::pump(bool finish) {
    // Consume last frame's ranges before submitting any new geometry. On
    // GL 4.4 the mapping stays valid for the lifetime of the probe buffer.
    // The GL 3.3 path also reads only after the fence has completed.
    if (probe.ready() > 0) {
        float z[2 * RearLens::probes];
        const size_t bytes = 2 * sizeof(float) * probeCount;
        if (probe.mapped)
            std::memcpy(z, probe.mapped, bytes);
        else {
            glBindBuffer(GL_COPY_READ_BUFFER, probe.buffer);
            glGetBufferSubData(GL_COPY_READ_BUFFER, 0, bytes, z);
            glBindBuffer(GL_COPY_READ_BUFFER, 0);
        }
        tested = probing;
        occluded = z[1] + padding < expected;
        for (int i = 1; i < probeCount; ++i)
            z[0] = std::min(z[0], z[2 * i]);
        range = z[0] > .0 && z[0] <= 248. ? z[0] : -1.;
    }
    using namespace std::chrono;
    auto done = [&](bool ok) {
        result = ok ? Reading::Saved : Reading::Failed;
        noticeTill = glfwGetTime() + 3.;
    };
    if (int ready = photo.ready(finish)) {
        try {
            if (ready < 0)
                throw std::runtime_error("capture fence");
            std::vector<uint16_t> words((pending.scanBytes + pending.imageBytes) / 2);
            glBindBuffer(GL_PIXEL_PACK_BUFFER, photo.buffer);
            glGetBufferSubData(GL_PIXEL_PACK_BUFFER, 0, GLsizeiptr(words.size() * 2), words.data());
            glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
            writer =
                std::async(std::launch::async, [s = std::move(pending), data = std::move(words)]() mutable {
                    return s.write(std::move(data));
                });
        } catch (...) {
            done(false);
        }
        photo.clear();
    }
    if (writer.valid() && (finish || writer.wait_for(milliseconds(0)) == std::future_status::ready)) {
        try {
            done(writer.get());
        } catch (...) {
            done(false);
        }
    }
}
void Render::Sensor::exportFrame(const TargetBuffer& src, bool held) {
    if (photo.fence || writer.valid())
        return;
    const auto& f = frame;
    const size_t bytes = size_t(f.width) * f.height * 4;
    if (folder.empty() || (!held && bytes > 64u * 1024u * 1024u)) {
        result = Reading::Failed;
        noticeTill = glfwGetTime() + 3.;
        return;
    }
    pending = {f, folder, size_t(f.beams) * f.rings * views() * 8, held ? 0 : bytes, trail};
    photo.allocate(pending.scanBytes + pending.imageBytes);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fb);
    glReadPixels(0, 0, f.beams, f.rings * views(), GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, nullptr);
    if (!held) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, src.fb);
        glReadPixels(0, 0, f.width, f.height, GL_RGBA, GL_UNSIGNED_BYTE,
                     reinterpret_cast<void*>(pending.scanBytes));
    }
    photo.submit();
    result = Reading::Writing;
}
void Render::Sensor::disarm() {
    pinned = 0;
    missed = -1.;
    click = 0;
    if (ruler.buffer)
        ruler.clear();
    tile.reset();
}
void Render::Sensor::measure(const FieldKit& k, Stats& stats, int w, int h) {
    // The cloud program is still bound. Rasterize the same points with a
    // shifted viewport, retaining their true 3D position in a 13x13 patch.
    // No full-frame colour attachment, CPU ray traversal or blocking read.
    constexpr int radius = 6, side = radius * 2 + 1;
    constexpr size_t bytes = side * side * 4 * sizeof(float);
    if (k.click != click && k.pointerX < 0.) {
        disarm();
        click = k.click;
        return;
    }
    if (auto done = ruler.ready()) {
        int best = radius * radius + 1;
        V near{};
        if (done > 0) {
            std::array<float, side * side * 4> area{};
            glBindBuffer(GL_PIXEL_PACK_BUFFER, ruler.buffer);
            glGetBufferSubData(GL_PIXEL_PACK_BUFFER, 0, bytes, area.data());
            glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
            for (int y = 0; y < side; ++y)
                for (int x = 0; x < side; ++x) {
                    auto sample = &area[(y * side + x) * 4];
                    int d = (x - radius) * (x - radius) + (y - radius) * (y - radius);
                    if (sample[3] < .5f || d >= best)
                        continue;
                    best = d;
                    near = {sample[0], sample[1], sample[2]};
                }
        }
        if (best <= radius * radius) {
            if (pinned == 2)
                pinned = 0;
            anchors[pinned++] = near;
            missed = -1.;
        } else
            missed = glfwGetTime() + 1.37;
    }
    if (k.click == click || ruler.fence || !frame.complete())
        return;
    click = k.click;
    if (!tile) {
        tile = std::make_unique<TargetBuffer>();
        tile->coordinates = true;
        tile->resize(side, side);
    }
    tile->bind();
    glViewport(radius - int(k.pointerX * w), radius - int((1. - k.pointerY) * h), w, h);
    const float zero[] = {0.f, 0.f, 0.f, 0.f}, one = 1.f;
    glClearBufferfv(GL_COLOR, 0, zero);
    glClearBufferfv(GL_DEPTH, 0, &one);
    cloud.set("probe", 1);
    bindSensor(2, points);
    glDrawArrays(GL_POINTS, 0, frame.beams * frame.rings * views());
    ++stats.calls;
    cloud.set("probe", 0);
    ruler.allocate(bytes);
    glReadPixels(0, 0, side, side, GL_RGBA, GL_FLOAT, nullptr);
    ruler.submit();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
}
void Render::Sensor::release() {
    disarm();
    probe.clear();
    if (points)
        glDeleteTextures(1, &points);
    if (fb)
        glDeleteFramebuffers(1, &fb);
    points = fb = 0;
    frame = {};
    trail = {};
}
Render::Sensor::~Sensor() {
    pump(true);
    release();
}

void Render::Sensor::sample(const Game& g, const View& v, const TargetBuffer& src, Stats& stats, bool active,
                            GLuint blank) {
    const auto id = stats.vehicle.unit.skin.key;
    double x = 0., y = 0.;
    if (stats.vehicle && !v.project(stats.vehicle.unit.centre(), x, y) && stats.vehicle.distance > 5.6)
        stats.vehicle = {};
    const bool checkCar = stats.vehicle && stats.vehicle.distance > 5.6;
    bool parking = active && RearLens::live(g);
    int slot = active ? int(g.kit.mode) + 8 * g.kit.mount + (parking ? 64 : 0) : 0;
    // The small result is produced by ordered GPU commands. If the
    // player changes targets, abandon just the old completion token.
    // The same buffer may receive the new sample immediately; the CPU
    // reads neither result until the newest command has completed.
    auto discard = [&] {
        if (probe.fence) {
            glDeleteSync(probe.fence);
            probe.fence = nullptr;
        }
        tested = probing = {};
        lastProbe = -1.;
    };
    // Never retain a return across boarding, viewpoint jumps or zoom.
    bool shifted = parking && (probeVehicle != g.traffic.fleet.current.key || g.kit.zoom != probeZoom ||
                               g.proper < probeTime || g.proper - probeTime > .31 ||
                               (v.pos - probeEye).GetSquaredLength() > 1. || probeHeading.Dot(v.z) < .98);
    if (previous != slot || shifted) {
        range = -1.;
        previous = slot;
        discard();
    }
    if (!active && !checkCar) {
        discard();
        return;
    }
    if (checkCar && probe.fence && probing != id)
        discard();
    double now = glfwGetTime();
    if (!probe.fence && (now - lastProbe > (parking ? .048 : .086) || (checkCar && id != tested))) {
        probing = checkCar ? id : MotorID{};
        if (parking) {
            probeVehicle = g.traffic.fleet.current.key;
            probeEye = v.pos;
            probeHeading = v.z;
            probeTime = g.proper;
            probeZoom = g.kit.zoom;
        }
        if (checkCar) {
            const auto& a = stats.vehicle.unit;
            expected = (a.centre() - v.pos).Dot(v.z);
            padding = .54 * length(a.skin.size()) + .72;
        }
        if (!probe.buffer) {
            glGenBuffers(1, &probe.buffer);
            glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER, probe.buffer);
            if (GLEW_ARB_buffer_storage || GLEW_VERSION_4_4) {
                constexpr GLbitfield flags = GL_MAP_READ_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
                glBufferStorage(GL_TRANSFORM_FEEDBACK_BUFFER, 2 * RearLens::probes * sizeof(float), nullptr,
                                flags);
                probe.mapped = static_cast<const float*>(glMapBufferRange(
                    GL_TRANSFORM_FEEDBACK_BUFFER, 0, 2 * RearLens::probes * sizeof(float), flags));
            } else
                glBufferData(GL_TRANSFORM_FEEDBACK_BUFFER, 2 * RearLens::probes * sizeof(float), nullptr,
                             GL_STREAM_READ);
        }
        glBindVertexArray(blank);
        renderToVertexTexture();
        meter.use();
        bindSensor(0, src.depth);
        meter.set("depthMap", 0);
        meter.set("target", float(x), float(y));
        optics(meter, g, v);
        glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, probe.buffer);
        glEnable(GL_RASTERIZER_DISCARD);
        glBeginTransformFeedback(GL_POINTS);
        probeCount = parking ? RearLens::probes : 1;
        glDrawArrays(GL_POINTS, 0, probeCount);
        glEndTransformFeedback();
        glDisable(GL_RASTERIZER_DISCARD);
        glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
        ++stats.calls;
        probe.submit();
        lastProbe = now;
    }
    if (checkCar && ((tested == id && occluded) || (tested != id && stats.vehicle.distance > 19.)))
        stats.vehicle = {};
    stats.sensor.metres = range;
}
// Reserve the next station before drawing its scene. Both shader stages
// receive the same slot and optics, even across a rollover or lens change.
void Render::Sensor::prepare(const Game& g, const View& v, const TargetBuffer& src, Stats& stats) {
    const auto& k = g.kit;
    if (!k.lidar() && (!k.capture || k.capture == sequence))
        return;
    const int faces = (g.airborneCamera() || g.mode == Mode::Drone) ? 5 : 4;
    int beams = stats.quality == 2 ? 640 : stats.quality ? 512 : 384;
    int rings = stats.quality == 2 ? 128 : stats.quality ? 96 : 64;
    if (k.panorama) {
        // Bound a full parked survey to 2 MiB on the high preset.
        beams = stats.quality == 2 ? 512 : stats.quality ? 384 : 256;
        if (points && frame.panorama == k.panorama) {
            beams = frame.beams;
            rings = frame.rings;
        }
    }
    if (k.path) {
        beams = ScanTrail::beams(stats.quality);
        rings = ScanTrail::rings(stats.quality);
    }
    if (!points || frame.beams != beams || frame.panorama != k.panorama || trail.session != k.path ||
        (k.path && frame.site != g.site()) || (k.rotary && trail.sectors != faces)) {
        release();
        glGenFramebuffers(1, &fb);
        glGenTextures(1, &points);
        bindSensor(2, points);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16UI, beams,
                     rings * (k.rotary     ? ScanTrail::ringSlots(stats.quality, faces)
                              : k.path     ? ScanTrail::capacity(stats.quality)
                              : k.panorama ? 4
                                           : 1),
                     0, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, points, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Scan target");
        bindSensor(2, 0);
        glActiveTexture(GL_TEXTURE0);
    }
    if (!k.panorama || !frame.captured)
        frame = {v.pos,      v.x,      v.y,
                 v.z,        v.sx,     v.sy,
                 g.earth,    g.proper, std::max(.25, v.pos.y - g.floorAt(v.pos)),
                 src.w,      src.h,    beams,
                 rings,      g.site(), k.mount,
                 k.panorama, 0};
    if (k.path) {
        ScanTrail::Pose pose{v.pos, v.x, v.y, v.z, v.sx, v.sy, g.proper, src.w, src.h, k.mount};
        if (k.rotary)
            trail.expose(k.path, stats.quality, pose, faces);
        else
            trail.sample(k.path, stats.quality, pose, (g.airborneCamera() ? g.drone.yaw : g.active().yaw));
        frame.right = trail.base.x;
        frame.up = trail.base.y;
        frame.forward = trail.base.z;
    }
}
void Render::Sensor::projection(const Game& g, const View& v, const Program& shader) const {
    const auto& k = g.kit;
    shader.set("slope", float(v.sx), float(v.sy));
    shader.set("panorama", k.rotary ? (v.z.y < -.99 ? 3 : 2) : int(k.panorama != 0));
    shader.set("trail", k.path ? trail.head + 1 : 0);
    if (k.path)
        shader.set("rowPitch", float((k.rotary ? pi / 3. : 2. * atan(v.sy)) / frame.rings));
}
// Leave depth closed outside the angular grid, so early Z skips material
// work there. A 2x2 footprint covers subpixel raster rounding at a pixel
// boundary. Include any potential alternate ray rejected by the bonnet.
void Render::Sensor::mask(const Game& g, const View& v, Stats& stats, GLuint blank) const {
    glClearDepth(0.);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glClearDepth(1.);
    guard.use();
    projection(g, v, guard);
    guard.set("grid", float(frame.beams), float(frame.rings));
    const bool bonnet = g.kit.path && !g.kit.rotary && g.mode == Mode::Car && !g.airborneCamera() &&
                        (g.kit.mount == 1 || g.kit.mount == 2);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthFunc(GL_ALWAYS);
    glEnable(GL_PROGRAM_POINT_SIZE);
    glBindVertexArray(blank);
    glDrawArraysInstanced(GL_POINTS, 0, frame.beams * frame.rings, bonnet ? 2 : 1);
    ++stats.calls;
    glDisable(GL_PROGRAM_POINT_SIZE);
    glDepthFunc(GL_LEQUAL);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}
void Render::Sensor::draw(const Game& g, const View& v, const TargetBuffer& src, Stats& stats, int w, int h,
                          GLuint blank, bool replay) {
    const auto& k = g.kit;
    const bool held = frozen(g);
    if (!k.hold && (click || tile))
        disarm();
    const bool save = k.capture && k.capture != sequence;
    if (k.lidar() || save) {
        if (!held && !replay) {
            int rings = frame.rings, beams = frame.beams;
            glBindFramebuffer(GL_FRAMEBUFFER, fb);
            glViewport(0, rings * (k.path ? trail.head : frame.captured), beams, rings);
            scan.use();
            bindSensor(0, src.tex);
            bindSensor(1, src.depth);
            scan.set("image", 0);
            scan.set("depthMap", 1);
            optics(scan, g, v);
            projection(g, v, scan);
            if (k.path) {
                if (k.rotary) {
                    const auto side = right(g.car.yaw);
                    scan.set("sideAxis", float(side.Dot(v.x)), float(side.Dot(v.z)));
                }
                V footprint{};
                if (g.mode == Mode::Car && !g.airborneCamera() && (k.mount == 1 || k.mount == 2)) {
                    footprint =
                        (g.roadSeat() ? g.roadSkin().size() : stock(g.luna.landed ? Sev : Prospector).span) *
                            .5 +
                        V{.08, 0., .17};
                }
                scan.set("vehicle", float(footprint.x), float(footprint.z));
            }
            glBindVertexArray(blank);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            ++stats.calls;
            if (k.lidar())
                renderToVertexTexture();
            ++frame.captured;
        }
        if (save && complete()) {
            sequence = k.capture;
            exportFrame(src, held || k.panorama || k.path);
        }
    } else if (points)
        release();
    auto& info = stats.sensor;
    info.beams = frame.beams * (trail.rotary ? 4 : frame.views());
    info.rotationHz = trail.hertz();
    info.panels = frame.captured;
    info.rings = frame.rings;
    info.keyframes = trail.count;
    info.travel = trail.travel();
    if (photo.fence || writer.valid())
        info.status = Reading::Writing;
    else if (noticeTill > glfwGetTime())
        info.status = result;
    const bool orbit = k.mode == FieldKit::Cloud;
    if (orbit)
        stats.vehicle = {};
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    glBindVertexArray(blank);
    // Work entirely in metres relative to the optical centre. The numerical
    // precision of the scan is unchanged at opposite ends of the planet.
    double a = orbit ? k.yaw : 0., b = orbit ? k.tilt : 0.;
    V right{cos(a), 0., -sin(a)}, up{sin(a) * sin(b), cos(b), cos(a) * sin(b)};
    V ahead{sin(a) * cos(b), -sin(b), cos(a) * cos(b)};
    V aim{0., 0., k.panorama ? 0. : 11.};
    if (trail.count) {
        // Keep altitude stable while driving through the surveyed patch.
        aim = trail.base.axes(trail.samples[trail.source(0)].centre - trail.base.centre) * .38;
        aim.y = -std::min(frame.floor, k.distance * .65);
    }
    V pos = orbit ? aim - ahead * k.distance : V{};
    double sy = orbit ? .53 : v.sy, sx = orbit ? sy * w / h : v.sx;
    if (trail.count) {
        auto project = [&](V p) {
            auto rel = trail.base.axes(p - trail.base.centre) - pos;
            double z = rel.Dot(ahead);
            double x = rel.Dot(right) / (std::max(.18, z) * sx);
            double y = rel.Dot(up) / (std::max(.18, z) * sy);
            return V{(x + 1.) * .5, (1. - y) * .5, z};
        };
        if (trail.rotary && !g.airborneCamera() && g.mode == Mode::Car && !g.cycling() && !g.work.pilot) {
            // Homogeneous frame for a HUD-only chassis outline. It never
            // enters the depth buffer, a measurement or the PLY.
            auto axes = [&](V rel) {
                auto local = trail.base.axes(rel);
                return V{local.Dot(right) / sx, -local.Dot(up) / sy, local.Dot(ahead)};
            };
            auto h = (g.roadSeat() ? g.roadSkin().size() : stock(g.luna.landed ? Sev : Prospector).span) * .5;
            V f = forward(g.car.yaw, g.roadPitch + g.motion.pitch);
            V x = tide::right(g.car.yaw);
            double roll = g.roadBank + g.motion.roll;
            x = x * std::cos(roll) + x.Cross(f) * std::sin(roll);
            V p = g.car.pos + V(0., g.motion.heave, 0.) - trail.base.centre;
            auto& shell = info.body;
            shell[0] = axes(p) - V{pos.Dot(right) / sx, -pos.Dot(up) / sy, pos.Dot(ahead)};
            shell[1] = axes(x * h.x);
            shell[2] = axes(x.Cross(f) * (2. * h.y));
            shell[3] = axes(f * h.z);
        }
        for (int i = 0; i < trail.count; ++i)
            info.route[i] = project(trail.samples[trail.source(i)].centre);
        info.route[trail.count] =
            project(trail.base.centre + forward((g.airborneCamera() ? g.drone.yaw : g.active().yaw)) * 2.);
    }
    auto camera = [&](const Program& shader) {
        shader.frame("view", right, up, ahead);
        shader.set("eye", pos);
        shader.set("tangent", float(sx), float(sy));
        shader.set("mode", int(k.mode));
        shader.set("time", float(std::fmod(g.proper, 512.)));
    };
    lens.use();
    bindSensor(0, src.tex);
    bindSensor(1, src.depth);
    lens.set("image", 0);
    lens.set("depthMap", 1);
    optics(lens, g, v);
    lens.set("floorLevel", float(frame.floor));
    lens.set("normal", V{frame.right.y, frame.up.y, frame.forward.y});
    camera(lens);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++stats.calls;
    if (k.lidar()) {
        cloud.use();
        bindSensor(2, points);
        cloud.set("rays", 2);
        cloud.set("rows", frame.rings);
        cloud.set("probe", 0);
        cloud.set("latest", trail.count ? trail.head : -1);
        if (trail.count) {
            cloud.set("liveMask", trail.liveMask());
            std::array<float, ScanTrail::slots * 16> transforms;
            for (int i = 0; i < trail.count; ++i)
                trail.samples[i].matrix(trail.base, transforms.data() + i * 16);
            glUniformMatrix4fv(cloud.get("toBase[0]"), trail.count, GL_FALSE, transforms.data());
            cloud.set("natural", int(k.trueColour));
            cloud.set("groundDrop", float(frame.floor));
        }
        cloud.set("source", float(frame.width), float(frame.height));
        cloud.set("slope", float(frame.sx), float(frame.sy));
        cloud.set("density", float(std::clamp(double(h) / frame.rings, 3.5, 16.)));
        camera(cloud);
        glEnable(GL_PROGRAM_POINT_SIZE);
        if (orbit) {
            glDepthMask(GL_TRUE);
            glClear(GL_DEPTH_BUFFER_BIT);
            glEnable(GL_DEPTH_TEST);
        }
        glDrawArrays(GL_POINTS, 0, frame.beams * frame.rings * views());
        ++stats.calls;
        if (orbit && k.hold && complete()) {
            measure(k, stats, w, h);
            info.marks = pinned;
            info.missed = missed > glfwGetTime();
            // Only a completed return from the latest click is eligible.
            // Keep the point valid while orbiting the frozen data. A
            // pending or missed sample must never steer to an older hit.
            if (pinned && click == k.click && missed < 0. && !ruler.fence) {
                V p = anchors[pinned - 1];
                info.picked = click;
                info.point = frame.pos + frame.right * p.x + frame.up * p.y + frame.forward * p.z;
            }
            for (int i = 0; i < pinned; ++i) {
                V rel = anchors[i] - pos;
                double z = rel.Dot(ahead);
                double x = rel.Dot(right) / (std::max(.18, z) * sx);
                double y = rel.Dot(up) / (std::max(.18, z) * sy);
                info.pins[i] = {(x + 1.) * .5, (1. - y) * .5, z};
            }
            if (pinned == 2) {
                V delta = anchors[1] - anchors[0];
                info.distance = length(delta);
                info.rise = delta.Dot(V{frame.right.y, frame.up.y, frame.forward.y});
            }
        }
        if (orbit)
            glDisable(GL_DEPTH_TEST);
        glDisable(GL_PROGRAM_POINT_SIZE);
        bindSensor(2, 0);
    }
    glActiveTexture(GL_TEXTURE0);
}
} // namespace tide
