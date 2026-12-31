#include "Render.h"
namespace tide {
namespace {
constexpr int around = 320, bands = 368;
}
Render::MoonMesh::~MoonMesh() {
    prepare(false, false);
}
void Render::MoonMesh::prepare(bool visible, bool immediate, bool red) {
    if (!visible || mars != red) {
        if (height) {
            glDeleteTextures(1, &height);
            glDeleteBuffers(1, &indices);
            glDeleteVertexArrays(1, &vao);
            height = indices = vao = rows = 0;
        }
        if (!visible)
            return;
        mars = red;
    }
    const int width = mars ? molaWidth : lolaWidth, total = mars ? molaRows : lolaRows;
    if (ready())
        return;
    glActiveTexture(GL_TEXTURE7);
    if (!height) {
        glGenTextures(1, &height);
        glBindTexture(GL_TEXTURE_2D, height);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R32UI, width, total, 0, GL_RED_INTEGER, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        // Every ring reuses vertex results. No vertex buffer or CPU mesh
        // rebuild. The program computes radius in camera-relative metres.
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glGenBuffers(1, &indices);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices);
        std::vector<unsigned> data;
        data.reserve(6 * bands * around);
        for (unsigned j = 0; j < bands; j++)
            for (unsigned i = 0; i < around; i++) {
                unsigned a = j * around + i, b = j * around + (i + 1) % around;
                data.insert(data.end(), {a, b, a + around, a + around, b, b + around});
            }
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, data.size() * sizeof(unsigned), data.data(), GL_STATIC_DRAW);
        glBindVertexArray(0);
    } else
        glBindTexture(GL_TEXTURE_2D, height);
    int count = std::min(immediate ? total : (mars ? 90 : 60), total - rows);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, rows, width, count, GL_RED_INTEGER, GL_UNSIGNED_INT,
                    (mars ? molaBlocks() : lolaBlocks()) + 4 * size_t(width) * rows);
    rows += count;
    glActiveTexture(GL_TEXTURE0);
}
void anchorElevation(const Program& pr, V n, bool mars) {
    pr.set("redPlanet", int(mars));
    pr.set("R", float(rockRadius(mars)));
    pr.set("duneStart", float(mars ? std::remainder(n.Dot(duneWave) * marsM, 2. * pi) : 0.));
    // Evaluate small displacements before adding a 1,737 km radius, on
    // both the surface and the chart. Each octave receives a lattice cell
    // and its own sub-cell fraction to keep centimetric detail continuous.
    constexpr double steps[9] = {532., 95., 14., 2.45, 1398., 247., 69., 15., 3.7};
    F base[9]{}, sub[9]{};
    for (int j = 0; j < 9; ++j) {
        V q = n * (rockRadius(mars) / steps[j]);
        V integer(floor(q.x), floor(q.y), floor(q.z));
        base[j] = floats(integer);
        sub[j] = floats(q - integer);
    }
    glUniform3fv(pr.get("lattice[0]"), 9, &base[0].x);
    glUniform3fv(pr.get("offsets[0]"), 9, &sub[0].x);
    auto geo = moonGeo(n);
    double x = geo.lon * (2880. / pi) + 2879.5, y = -geo.lat * (2880. / pi) + 1439.5;
    pr.set("zero", float(geo.lon), float(geo.lat));
    glUniform4f(pr.get("demCell"), float(floor(x)), float(floor(y)), float(x - floor(x)), float(y - floor(y)));
    auto heights = mars ? marsRelief : moonRelief;
    pr.set("poles", float(heights({0., pi * .5})), float(heights({0., -pi * .5})));
}
void lunarLamps(const Program& pr, const Game& g, V shift) {
    V origin, axis, filter, fire{0., -1.e6, 0.};
    if (g.landingRock()) {
        auto q = g.vessel();
        origin = g.ship.pos + V(0., g.lunarCabin(), 0.);
        axis = q.turn({0., -.957826285, -.287347885});
        filter = {.28, .94, 2.74};
        if (g.luna.nozzle > .01 && g.ship.pos.y < 35.)
            fire = g.ship.pos + V(0., .68, 0.);
    } else if (g.mode == Mode::Car) {
        origin = g.car.pos + forward(g.car.yaw) * 2.36 + V(0., 1.08, 0.);
        axis = forward(g.car.yaw, g.roadPitch - .124);
        filter = {.782, .977, 3.72};
    } else {
        origin = g.body.pos + forward(g.body.yaw) * .31 + V(0., 1.65, 0.);
        axis = forward(g.body.yaw, g.body.pitch - .089);
        filter = {.703, .961, 1.361};
    }
    if (!g.moonBeacon)
        filter.z = 0.;
    pr.set("workOrigin", origin - shift);
    pr.set("workAxis", axis);
    pr.set("workBeam", filter);
    pr.set("jetFlash", fire - shift);
}
void Render::drawSelene(const Game& g, const View& v) {
    auto& pr = moonMesh.shader;
    auto loc = g.luna.anchor;
    auto base = moonTangent(loc);
    bool mars = g.luna.mars;
    double ground = rockHeight(loc, mars);
    double height = std::max(.24, v.pos.y - g.floorAt(v.pos));
    double horizon = std::min(2.5e6, 265000. + 1.45 * sqrt(height * (2. * rockRadius(mars) + height)));
    double radius = std::max(.12, height * .037);
    double pitch = stats.quality == 2 ? .036 : stats.quality ? .043 : .057;
    int rings = std::min(bands, int(ceil(log1p(horizon / radius) / pitch)) + 1);
    pr.use();
    pr.frame("toMoon", base.x, base.y, base.z);
    pr.frame("camera", v.x, v.y, v.z);
    pr.set("eye", v.pos);
    pr.set("fov", float(v.sx), float(v.sy));
    pr.set("terrain", 7);
    pr.set("source", float(ground), float(height));
    pr.set("ring", float(radius), float(pitch));
    pr.set("limit", float(horizon));
    pr.set("around", around);
    anchorElevation(pr, loc, mars);
    pr.set("planetLuma", 10);
    pr.set("planetChroma", 11);
    pr.set("observerHeight", float((v.pos.y + ground) * .001));
    pr.set("sourceTex", 15);
    pr.set("detail", lunarTiles.handle ? lunarTiles.level + 1 : -1);
    pr.set("noiseTex", 0);
    pr.set("rock", 13);
    pr.set("slope", 14);
    pr.set("sun", groundLight);
    lunarLamps(pr, g, {});
    MoonPatch patch(loc, mars);
    glUniform4f(pr.get("plane"), float(patch.xx.x), float(patch.xx.z), float(patch.zz.x), float(patch.zz.z));
    auto phase = [&](const char* name, double scale, bool rotate) {
        V p = patch.origin;
        if (rotate)
            p = {.848 * p.x + .53 * p.z, 0., -.53 * p.x + .848 * p.z};
        pr.set(name, float(fmod(p.x * scale, 1.)), float(fmod(p.z * scale, 1.)));
    };
    phase("macroUV", .000235, false);
    phase("fineUV", .0055, false);
    phase("chipUV", .21, false);
    phase("flakeUV", .0463, true);
    phase("grainUV", 1.52, true);
    V ly = unit(groundLight.Cross(V(1., 0., 0.))), lx = ly.Cross(groundLight);
    pr.frame("lightFrame", lx, ly, -groundLight);
    pr.set("lightCenter", lightCenter);
    pr.set("shadowExtent", shadowExtent);
    pr.set("lunarShadows", int(lastSystem == 4));
    pr.set("shadow", 1);
    syncSnow(g.snowField, {}, pr);
    pr.set("trackField", 6);
    pr.set("lander", g.luna.landed ? V{} : g.ship.pos);
    pr.set("buggy", g.luna.landed ? g.car.pos : V(1.e6));
    pr.set("walker", g.luna.landed && g.mode == Mode::Foot ? g.body.pos : V(1.e6));
    auto bind = [](int n, GLuint id) {
        glActiveTexture(GL_TEXTURE0 + n);
        glBindTexture(GL_TEXTURE_2D, id);
    };
    bind(7, moonMesh.height);
    bind(1, shade.tex);
    bind(6, trackField);
    glActiveTexture(GL_TEXTURE13);
    glBindTexture(GL_TEXTURE_2D_ARRAY, soil[0]);
    glActiveTexture(GL_TEXTURE14);
    glBindTexture(GL_TEXTURE_2D_ARRAY, soil[1]);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(moonMesh.vao);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    glDrawElements(GL_TRIANGLES, 6 * rings * around, GL_UNSIGNED_INT, nullptr);
    ++stats.calls;
    stats.terrainPatches = rings;
    glBindVertexArray(blank);
    bind(1, tex[1]);
    bind(6, tex[5]);
    bind(7, landscape);
    glActiveTexture(GL_TEXTURE0);
}
} // namespace tide
