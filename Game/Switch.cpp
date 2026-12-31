#include "Palette.h"
#include <cstdio>

namespace tide {
namespace {
// A sparse screen-space query, only on entry or resize. Gather 256 bytes
// per candidate in one read (up to 128 vehicles). No full-frame CPU depth
// image and no object-id attachment during normal play.
constexpr int tileSide = VehiclePick::side, across = 16, down = 8;
constexpr int batchSize = across * down, pitch = across * tileSide;
struct Probe {
    float extent[4];
    F origin, radii, x, y, z;
};
static_assert(sizeof(Probe) == 19 * sizeof(float));
struct Scratch {
    GLuint coverage, fb, stream, vao;
    uint8_t mask[batchSize * tileSide * tileSide];
    Scratch() {
        glActiveTexture(GL_TEXTURE0);
        coverage = texture(GL_R8, GL_UNSIGNED_BYTE, GL_RED, pitch, down * tileSide, nullptr, false, false);
        glGenFramebuffers(1, &fb);
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, coverage, 0);
        glViewport(0, 0, pitch, down * tileSide);
        glDisable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &stream);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, stream);
        for (unsigned k = 0; k < 6; ++k) {
            glEnableVertexAttribArray(k);
            const auto offset = k == 0 ? 0 : (1 + 3 * k) * sizeof(float);
            glVertexAttribPointer(k, k == 0 ? 4 : 3, GL_FLOAT, GL_FALSE, sizeof(Probe),
                                  reinterpret_cast<void*>(offset));
            glVertexAttribDivisor(k, 1);
        }
    }
    void submit(const Probe* tests, int count) {
        glBufferData(GL_ARRAY_BUFFER, count * sizeof(Probe), tests, GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, count);
        glReadPixels(0, 0, pitch, tileSide * ((count + across - 1) / across), GL_RED, GL_UNSIGNED_BYTE, mask);
    }
    ~Scratch() {
        glBindVertexArray(0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteBuffers(1, &stream);
        glDeleteVertexArrays(1, &vao);
        glDeleteFramebuffers(1, &fb);
        glDeleteTextures(1, &coverage);
    }
};
bool box(const View& v, VehiclePick::Mark& m, Probe& test) {
    const auto& a = m.motor.unit;
    V r = a.skin.size() * .5, rel = a.pos - v.pos + a.up * r.y;
    if (!v.visible(v.pos + rel, length(r)))
        return false;
    V up = unit(a.up), front = unit(up.Cross(right(a.yaw))), side = unit(front.Cross(up));
    for (int k = 0; k < 8; ++k) {
        V pt = rel + side * (k & 1 ? r.x : -r.x) + up * (k & 2 ? r.y : -r.y) + front * (k & 4 ? r.z : -r.z);
        double d = .5 / std::max(.08, v.z.Dot(pt));
        double x = saturate(.5 + v.x.Dot(pt) * d / v.sx);
        double y = saturate(.5 - v.y.Dot(pt) * d / v.sy);
        m.x0 = std::min(x, m.x0);
        m.x1 = std::max(x, m.x1);
        m.y0 = std::min(y, m.y0);
        m.y1 = std::max(y, m.y1);
    }
    if (m.x0 >= m.x1 || m.y0 >= m.y1)
        return false;
    test = {{float(m.x0), float(m.y0), float(m.x1), float(m.y1)},
            floats(rel),
            floats(r),
            floats(side),
            floats(up),
            floats(front)};
    return true;
}
bool resolve(const Scratch& atlas, int i, VehiclePick::Mark& m, double aspect) {
    const auto* start = atlas.mask + ((i / across) * pitch + i % across) * tileSide;
    double x = 0., y = 0.;
    int count = 0;
    for (int j = 0; j < tileSide; ++j)
        for (int k = 0; k < tileSide; ++k) {
            if (start[pitch * j + k] < 128)
                continue;
            m.mask[j] |= uint16_t(1u << k);
            x += k + .5;
            y += j + .5;
            ++count;
        }
    if (count < (m.motor.unit.skin.bicycle() ? 1 : 3))
        return false;
    // A centroid can fall in a gap between two exposed pieces of a car.
    // End the leader on the nearest sampled piece of that same vehicle.
    x /= count;
    y /= count;
    if (!(m.mask[int(y)] & (1u << int(x)))) {
        double best = 1e30, u = x, v = y;
        for (int j = 0; j < tileSide; ++j)
            for (int k = 0; k < tileSide; ++k) {
                if (!(m.mask[j] & (1u << k)))
                    continue;
                double dx = (k + .5 - x) * (m.x1 - m.x0) * aspect;
                double dy = (j + .5 - y) * (m.y1 - m.y0);
                double gap = dx * dx + dy * dy;
                if (gap < best) {
                    best = gap;
                    u = k + .5;
                    v = j + .5;
                }
            }
        x = u;
        y = v;
    }
    m.x = m.x0 + (m.x1 - m.x0) * x / tileSide;
    m.y = m.y0 + (m.y1 - m.y0) * y / tileSide;
    return true;
}
} // namespace

void VehiclePick::sampleRoad(Render& render, const Game& g, int w, int h, MotorID preferred) {
    View v(g, w, h);
    marks.clear();
    width = w;
    height = h;
    index = -1;
    auto targets = g.streetTargets(render.scenes[0].urban.bays, v.pos);
    std::vector<Probe> projected;
    for (const auto& t : targets) {
        Mark m{t};
        Probe test;
        if (!box(v, m, test))
            continue;
        marks.push_back(m);
        projected.push_back(test);
    }
    if (projected.empty())
        return;
    auto& shader = render.pickProgram;
    if (!shader.id)
        shader.init(render.shaderPath, "inspect.vert", "inspect.frag");
    {
        Scratch atlas;
        shader.use();
        sample(0, render.primary.depth);
        shader.set("surface", 0);
        shader.frame("rays", v.x * v.sx, v.y * v.sy, v.z);
        size_t visible = 0;
        for (size_t base = 0; base < marks.size(); base += batchSize) {
            int count = int(std::min(size_t(batchSize), marks.size() - base));
            atlas.submit(projected.data() + base, count);
            ++render.stats.calls;
            for (int k = 0; k < count; ++k)
                if (resolve(atlas, k, marks[base + k], double(w) / h))
                    marks[visible++] = marks[base + k];
        }
        marks.resize(visible);
    }
    glViewport(0, 0, w, h);
    // Left to right for arrows, nearest to centre on initial entry.
    placeMarkers();
    const int reticle = hit(.5, .5, false);
    double best = 1.e30;
    for (int i = 0; i < int(marks.size()); ++i) {
        const auto& m = marks[i];
        double cost = std::hypot((m.anchorX - .5) * w, (m.anchorY - .5) * h) + m.motor.distance * .25;
        if (reticle == i)
            cost = -1.;
        if (m.motor.unit.skin.key == preferred)
            cost = -2.;
        if (cost < best) {
            index = i;
            best = cost;
        }
    }
}
// Only run when the view is frozen or resized. Keep the world target and
// the pointer target separate. In a queue the nearer car keeps its marker;
// the others get a short leader, clear of the buttons and each other.
void VehiclePick::placeMarkers() {
    if (marks.empty() || width <= 0 || height <= 0)
        return;
    const double scale = std::min(width / 1160., height / 720.);
    const double w = width / scale, h = height / scale;
    constexpr double step = 19.;
    std::stable_sort(marks.begin(), marks.end(),
                     [](auto& a, auto& b) { return a.motor.distance < b.motor.distance; });
    for (auto& m : marks) {
        m.anchorX = m.x;
        m.anchorY = m.y;
        const double ax = std::clamp(m.x * w, 12., w - 12.);
        const double ay = std::clamp(m.y * h, 72., h - 88.);
        auto clear = [&](double x, double y) {
            if (x < 12. || x > w - 12. || y < 72. || y > h - 88.)
                return false;
            for (const auto& other : marks) {
                if (&other == &m)
                    break;
                const double dx = x - other.x * w, dy = y - other.y * h;
                if (dx * dx + dy * dy < 18. * 18.)
                    return false;
            }
            return true;
        };
        double x = ax, y = ay;
        if (!clear(ax, ay)) {
            // Test small rings first. In a line of traffic, putting the
            // second mark just above the first usually points down the road.
            double best = 1e30;
            for (int ring = 1; ring * step <= std::max(w, h) && best == 1e30; ++ring) {
                auto offer = [&](int i, int j) {
                    double score = i * i + j * j + (j < 0 ? 0. : j == 0 ? .12 : .28);
                    double u = ax + step * i, v = ay + step * j;
                    if (score < best && clear(u, v)) {
                        x = u;
                        y = v;
                        best = score;
                    }
                };
                for (int k = -ring; k <= ring; ++k) {
                    offer(k, -ring);
                    offer(k, ring);
                    if (std::abs(k) < ring) {
                        offer(-ring, k);
                        offer(ring, k);
                    }
                }
            }
        }
        m.x = x / w;
        m.y = y / h;
    }
    std::stable_sort(marks.begin(), marks.end(), [](auto& a, auto& b) { return a.anchorX < b.anchorX; });
}
int VehiclePick::hit(double x, double y, bool pointer) const {
    const double scale = std::min(width / 1160., height / 720.);
    if (pointer && scale > 0.) {
        // Hovering a command must not pick a different car through the button.
        double right = (1. - x) * width / scale, top = y * height / scale;
        if ((right < 111. && top < 61.) ||
            (right >= 25. && right <= 407. && std::abs(height / scale - top - 47.) < 23.))
            return -1;
    }
    const double snap = std::max(10., scale * 13.);
    int result = -1;
    double best = 1.e30;
    for (int k = 0; k < int(marks.size()); ++k) {
        const auto& m = marks[k];
        const double dx = (x - (pointer ? m.x : m.anchorX)) * width;
        const double dy = (y - (pointer ? m.y : m.anchorY)) * height;
        const double d2 = dx * dx + dy * dy;
        // Only the visible ring takes priority over a nearer vehicle.
        // The initial reticle still resolves against the physical surface.
        const double radius = scale * (m.motor.distance > 96. ? 5. : 7.);
        if (pointer && d2 <= radius * radius)
            return k;
        bool solid = false;
        if (x >= m.x0 && x < m.x1 && y >= m.y0 && y < m.y1) {
            int u = std::min(side - 1, int((x - m.x0) * side / (m.x1 - m.x0)));
            int v = std::min(side - 1, int((y - m.y0) * side / (m.y1 - m.y0)));
            solid = (m.mask[v] & (1u << u)) != 0;
        }
        if (!solid && d2 > snap * snap)
            continue;
        // Beyond the rings, prefer a visible body to a snap target.
        double cost = solid ? m.motor.distance : d2 + 10000.;
        if (cost < best) {
            result = k;
            best = cost;
        }
    }
    return result;
}
void VehiclePick::point(double x, double y) {
    int k = hit(x, y);
    if (k != -1 && k != index) {
        index = k;
        dirty = true;
    }
}
void VehiclePick::cycle(int step) {
    int n = int(marks.size());
    if (n) {
        index = (index + n + step) % n;
        dirty = true;
    }
}

void Hud::drawVehicles(const Game& g, const Display& ui) {
    using namespace palette;
    const auto& p = ui.vehicles;
    const auto* current = p.selected();
    shadeEdge(0., 0., width, 111., fade(night, .61), fade(night, 0.), true);
    shadeEdge(0., height - 156., width, 156., fade(night, 0.), fade(night, .95), true);
    tile(27., 29., 3., 17., ice);
    char desc[160];
    std::snprintf(desc, sizeof(desc), "接管车辆    /    %02u", unsigned(p.marks.size()));
    text(desc, 41., 38., 16.6, white);
    text("Esc   返回", width - 29., 38., 15.4, white, 1.);
    for (auto& m : p.marks) {
        double x = width * m.anchorX, y = height * m.anchorY;
        double u = width * m.x, v = height * m.y;
        if (std::hypot(x - u, y - v) < 1.)
            continue;
        line(x, y, u, v, 2.75, fade(night, .46));
        line(x, y, u, v, 1.15, &m == current ? ice : fade(white, .54));
        dot(x, y, 1.7, &m == current ? ice : fade(white, .75), 10);
    }
    if (!current) {
        text("视野内没有可接管的车辆", width * .5, height - 55., 18.5, white, .5);
        return;
    }
    const auto& m = *current;
    auto& a = m.motor.unit.skin;
    double x = width * m.anchorX, y = height * m.anchorY;
    double lx = std::max(5., std::min(x - 15., m.x0 * width - 5.));
    double rx = std::min(width - 5., std::max(x + 15., m.x1 * width + 5.));
    double ty = std::max(5., std::min(y - 13., m.y0 * height - 5.));
    double by = std::min(height - 5., std::max(y + 13., m.y1 * height + 5.));
    double b = std::clamp(std::min(rx - lx, by - ty) * .28, 6., 16.);
    for (double u : {lx, rx})
        for (double v : {ty, by}) {
            for (int pass = 0; pass < 2; ++pass) {
                double stroke = pass ? 2. : 4.;
                auto c = pass ? ice : fade(night, .63);
                line(u, v, u + (u == lx ? b : -b), v, stroke, c);
                line(u, v, u, v + (v == ty ? b : -b), stroke, c);
            }
        }
    std::snprintf(desc, sizeof(desc), "%.0f m", m.motor.distance);
    double cx = std::clamp((lx + rx) * .5, 43., width - 43.);
    auto freeLabel = [&](double u, double v) {
        return v > 68. && v < height - 86. &&
               std::none_of(
                   p.marks.begin(), p.marks.end(),
                   [&](auto& other) {
                       return std::abs(u - other.x * width) < 51. && std::abs(v - other.y * height) < 19.;
                   });
    };
    if (freeLabel(cx, ty - 16.))
        label(desc, cx, ty - 16., 14.5, ice, .5);
    else if (freeLabel(cx, by + 16.))
        label(desc, cx, by + 16., 14.5, ice, .5);
    for (auto& other : p.marks) {
        if (&other == current)
            continue;
        double x = width * other.x, y = height * other.y;
        bool distant = other.motor.distance > 96.;
        double r = distant ? 4.3 : 6.8;
        dot(x, y, r + 1.8, fade(night, distant ? .47 : .61), 18);
        circle(x, y, r, fade(white, distant ? .68 : .92), 1.4, 18);
        dot(x, y, r * .38, other.motor.speed > .25 ? ice : white, 12);
    }
    dot(width * m.x, height * m.y, 5., fade(night, .7), 16);
    dot(width * m.x, height * m.y, 3., ice, 16);
    auto spec = a.drive();
    if (a.printed())
        if (auto* root = g.work.find(int(a.key.id)))
            spec.kg = root->mass();
    icon(Symbol::Wheel, 44., height - 51., 15., ice);
    text(a.name(), 75., height - 65., 24., white);
    std::snprintf(desc, sizeof(desc), "%.0f kg    /    %.3g kW    /    %.0f km/h", spec.kg, spec.kW,
                  std::abs(m.motor.speed) * 3.6);
    text(desc, 75., height - 32., 15.2, muted);
    const bool chase = ScoutPilot::canTrack(g, m.motor);
    text("滚轮    换车", width - (chase ? 536. : 401.), height - 47., 15.5, white);
    if (chase)
        text("V    跟车航拍", width - 401., height - 47., 15.5, white);
    text(a.printed() || g.alpine ? "J    地形巡航" : "J    自动驾驶", width - 264., height - 47., 15.5, ice);
    tile(width - 149., height - 68., 121., 42., ice);
    text("F    接管", width - 88.5, height - 47., 17., night, .5);
}
} // namespace tide
