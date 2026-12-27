#include "Render.h"
#include "Optics.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <sstream>

namespace tide {
void checkGL(const char* where) {
    auto e = glGetError();
    if (e != GL_NO_ERROR)
        throw std::runtime_error(std::string(where) + " GL error " + std::to_string(e));
}
void Program::init(fs::path dir, const char* vs, const char* ps, bool field) {
    auto compile = [&](GLenum type, const char* name) {
        std::ifstream in(dir / name);
        if (!in)
            throw std::runtime_error("Missing shader: " + std::string(name));
        std::ostringstream buf;
        buf << in.rdbuf();
        auto s = buf.str();
        if (field && type == GL_VERTEX_SHADER)
            s.insert(s.find('\n') + 1, "#define HEIGHTFIELD\n");
        const char* p = s.c_str();
        GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &p, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[4096] = {};
            glGetShaderInfoLog(shader, sizeof log, nullptr, log);
            throw std::runtime_error(std::string(name) + "\n" + log);
        }
        return shader;
    };
    id = glCreateProgram();
    GLuint v = compile(GL_VERTEX_SHADER, vs), p = compile(GL_FRAGMENT_SHADER, ps);
    glAttachShader(id, v);
    glAttachShader(id, p);
    glLinkProgram(id);
    glDeleteShader(v);
    glDeleteShader(p);
    GLint ok = 0;
    glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096] = {};
        glGetProgramInfoLog(id, sizeof log, nullptr, log);
        throw std::runtime_error(std::string(ps) + " link\n" + log);
    }
    GLint n = 0;
    glGetProgramiv(id, GL_ACTIVE_UNIFORMS, &n);
    for (int i = 0; i < n; i++) {
        char symbol[128];
        GLsizei size;
        GLenum type;
        glGetActiveUniform(id, i, 128, nullptr, &size, &type, symbol);
        uniforms[symbol] = glGetUniformLocation(id, symbol);
    }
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
void TargetBuffer::resize(int width, int height, bool shadowOnly, bool readableDepth) {
    if (w == width && h == height)
        return;
    w = width;
    h = height;
    if (!fb)
        glGenFramebuffers(1, &fb);
    bind();
    glDeleteTextures(1, &tex);
    if (shadowOnly) {
        tex = texture(GL_DEPTH_COMPONENT24, GL_UNSIGNED_INT, GL_DEPTH_COMPONENT, w, h, nullptr, false, false);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, tex, 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
    } else {
        tex = texture(GL_RGBA8, GL_UNSIGNED_BYTE, GL_RGBA, w, h, nullptr, false, false);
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
TargetBuffer::~TargetBuffer() {
    glDeleteFramebuffers(1, &fb);
    if (sampledDepth)
        glDeleteTextures(1, &depth);
    else
        glDeleteRenderbuffers(1, &depth);
    glDeleteTextures(1, &tex);
}
View::View(const Game& g, int w, int h) {
    auto& p = g.active();
    pos = g.eye();
    x = right(p.yaw);
    z = forward(p.yaw, p.pitch);
    y = x.Cross(z);
    sy = tan(pi / 180. * (g.system == 1 && !g.orbit() ? 41. : g.orbit() ? 35. : 33.));
    sx = sy * double(w) / h;
    nx = sqrt(1 + sx * sx);
    ny = sqrt(1 + sy * sy);
}
bool View::visible(V c, double r) const {
    V v = c - pos;
    double d = v.Dot(z);
    if (d < -r)
        return false;
    return std::abs(v.Dot(x)) <= d * sx + r * nx && std::abs(v.Dot(y)) <= d * sy + r * ny;
}
bool View::project(V p, double& u, double& v) const {
    V d = p - pos;
    double f = d.Dot(z);
    u = d.Dot(x) / (std::max(f, .01) * sx);
    v = d.Dot(y) / (std::max(f, .01) * sy);
    return f > .05 && std::abs(u) < .97 && std::abs(v) < .95;
}
void Render::init(const fs::path& assets, const Catalog& catalog) {
    fs::path path = assets / "shaders";
    world.init(path, "world.vert", "world.frag");
    shadow.init(path, "world.vert", "depth.frag");
    sky.init(path, "screen.vert", "sky.frag");
    post.init(path, "screen.vert", "post.frag");
    terrainProgram.init(path, "world.vert", "world.frag", true);
    terrainShadow.init(path, "world.vert", "depth.frag", true);
    for (Program* p : {&terrainProgram, &terrainShadow}) {
        p->use();
        p->set("elevation", 2);
        p->set("spacing", float(spacing));
    }
    terrainProgram.use();
    terrainProgram.set("shadow", 1);
    terrainProgram.set("noiseMap", 0);
    world.use();
    world.set("shadow", 1);
    world.set("noiseMap", 0);
    sky.use();
    sky.set("noiseMap", 0);
    sky.set("skyA", 1);
    sky.set("skyB", 2);
    sky.set("bending", 3);
    sky.set("mirrorMap", 4);
    sky.set("skyC", 5);
    sky.set("coast", 6);
    sky.set("planet", core);
    sky.set("rad", float(radius));
    sky.set("throat", float(throat));
    sky.set("hole", blackHole);
    sky.set("mouth", gate);
    post.use();
    post.set("image", 0);
    post.set("depthMap", 1);
    auto data = meshes();
    Game seed;
    for (int i = 0; i < 3; i++)
        scenes[i].build(i, seed);
    glGenVertexArrays(1, &blank);
    glGenBuffers(Count, mesh);
    glGenBuffers(Count, instances);
    glGenVertexArrays(Count, vao);
    for (int i = 0; i < Count; i++) {
        batch[i].reserve(scenes[0].staticObjects.size() + 2048);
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
    // One indexed height field, shared by the depth and colour passes of Proxima b.
    struct Sample {
        float height;
        F normal;
    };
    static_assert(sizeof(Sample) == 4 * sizeof(float));
    std::vector<Sample> terrain(terrainN * terrainN);
    // Sample the extra border once, so normals match at shared edges.
    {
        constexpr int stride = terrainN + 2;
        std::vector<double> height(stride * stride);
        auto metres = [](int i) { return (i - terrainN / 2) * spacing; };
        for (int z = -1; z <= terrainN; ++z)
            for (int x = -1; x <= terrainN; ++x)
                height[(z + 1) * stride + x + 1] = groundHeight(metres(x), metres(z));
        for (int z = 0; z < terrainN; ++z)
            for (int x = 0; x < terrainN; ++x) {
                int i = (z + 1) * stride + x + 1;
                V n(height[i - 1] - height[i + 1], 2 * spacing, height[i - stride] - height[i + stride]);
                terrain[z * terrainN + x] = {float(height[i]), floats(unit(n))};
            }
    }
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
    for (int v = 0; v < grid; ++v)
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
            terrainBounds[v * grid + u] = {{x + half, (double(lo) + hi) * .5, z + half},
                                           length({half, (double(hi) - lo) * .5, half}) + .001,
                                           {GLushort(side * u), GLushort(side * v)}};
        }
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
    elevation = texture(GL_RGBA32F, GL_FLOAT, GL_RGBA, terrainN, terrainN, terrain.data(), false, false);
    glGenBuffers(1, &landIndex);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, landIndex);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, index.size() * sizeof(GLushort), index.data(), GL_STATIC_DRAW);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    tex[0] = texture(GL_RGBA8, GL_UNSIGNED_BYTE, GL_RGBA, 512, 512, waves(512).data(), true, true);
    for (int i = 0; i < 2; i++)
        tex[i + 1] = texture(GL_RGB8, GL_UNSIGNED_BYTE, GL_RGB, 3072, 1536,
                             celestial(catalog, i, 3072, 1536).data(), true, false);
    tex[4] = texture(GL_RGB8, GL_UNSIGNED_BYTE, GL_RGB, 2048, 1024, celestial(catalog, 2, 2048, 1024).data(),
                     true, false);
    tex[3] = texture(GL_R16F, GL_FLOAT, GL_RED, columns, angles + 1, opticalTable().data(), false, false);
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
    glGenQueries(8, queries);
    checkGL("Renderer startup");
}
void Render::begin() {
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
void Render::geometry(const Game& g, const View& v, int pass) {
    const auto& s = scenes[g.system];
    V light = lightSource(g.system);
    V ly = unit(light.Cross(V(1, 0, 0))), lx = ly.Cross(light);
    auto bindPass = [&](const Program& pr) {
        pr.use();
        pr.frame("lightFrame", lx, ly, -light);
        pr.set("lightCenter", lightCenter);
        // The shadow-only link may optimize away all non-depth uniforms.
        if (pr.uniforms.count("pass"))
            pr.set("pass", pass);
        if (pr.uniforms.count("camera")) {
            if (pass == 3) {
                pr.frame("camera", {1, 0, 0}, {0, 1, 0}, {0, 0, -1});
                pr.set("eye", V{});
                pr.set("fov", 1.f, 1.f);
            } else {
                pr.frame("camera", v.x, v.y, v.z);
                pr.set("eye", v.pos);
                pr.set("fov", float(v.sx), float(v.sy));
            }
        }
        if (pass != 2) {
            pr.set("sun", light);
            pr.set("world", g.system);
        }
    };
    bindPass(pass == 2 ? shadow : world);
    if (pass != 2) {
        sample(0, tex[0]);
        sample(1, shade.tex);
    }
    for (auto& b : batch)
        b.clear();
    if (pass != 3)
        for (auto& chunk : s.chunks) {
            auto c = chunk.center;
            if (pass == 2) {
                if (length(c - lightCenter) > chunk.radius + 128)
                    continue;
            } else {
                if (pass == 1)
                    c.y = -4. - c.y;
                if (length(c - v.pos) > chunk.limit + chunk.radius || !v.visible(c, chunk.radius))
                    continue;
            }
            auto& b = batch[chunk.shape];
            for (int i = chunk.first; i < chunk.first + chunk.count; i++) {
                const auto& bound = s.bounds[i];
                V p(bound.p.x, bound.p.y, bound.p.z);
                if (pass == 2) {
                    V rel = p - lightCenter;
                    if (std::abs(rel.Dot(lx)) > 73 + bound.radius || std::abs(rel.Dot(ly)) > 73 + bound.radius)
                        continue;
                } else {
                    if (pass == 1)
                        p.y = -4. - p.y;
                    if (!v.visible(p, bound.radius))
                        continue;
                    double maxD = chunk.limit + bound.radius;
                    if ((p - v.pos).GetSquaredLength() > maxD * maxD)
                        continue;
                }
                b.push_back(s.staticObjects[i]);
            }
        }
    if (pass < 2 && g.system != 2)
        glEnable(GL_CLIP_DISTANCE0);
    glFrontFace(pass == 1 ? GL_CW : GL_CCW);
    for (int k = 0; k < Count; k++) {
        auto& b = batch[k];
        for (auto& obj : s.moving[k]) {
            V c(obj.center.x, obj.center.y, obj.center.z);
            if (pass == 1)
                c.y = -4. - c.y;
            if (pass < 2) {
                float radius = .5f * sqrtf(obj.x.Dot(obj.x) + obj.y.Dot(obj.y) + obj.z.Dot(obj.z));
                if (!v.visible(c, radius))
                    continue;
            }
            if (pass == 2 && length(c - lightCenter) > 130)
                continue;
            b.push_back(obj);
        }
        if (b.empty())
            continue;
        glBindVertexArray(vao[k]);
        glBindBuffer(GL_ARRAY_BUFFER, instances[k]);
        glBufferData(GL_ARRAY_BUFFER, b.size() * sizeof(Instance), b.data(), GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLES, 0, meshCount[k], GLsizei(b.size()));
        if (!pass)
            stats.visible += int(b.size());
        stats.calls++;
    }
    if (g.system == 2 && pass != 3) {
        std::array<GridPoint, patches> base;
        int count = 0;
        for (const auto& patch : terrainBounds) {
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
            bindPass(pass == 2 ? terrainShadow : terrainProgram);
            sample(2, elevation);
            glBindVertexArray(landVao);
            glVertexAttrib4f(6, .62f, .34f, .206f, float(Dust));
            glBindBuffer(GL_ARRAY_BUFFER, landOrigins);
            glBufferData(GL_ARRAY_BUFFER, count * sizeof(GridPoint), base.data(), GL_STREAM_DRAW);
            glDrawElementsInstanced(GL_TRIANGLES, side * side * 6, GL_UNSIGNED_SHORT, nullptr, count);
            stats.calls++;
        }
    }
    glFrontFace(GL_CCW);
    glDisable(GL_CLIP_DISTANCE0);
}
void Render::draw(const Game& g, int width, int height) {
    View v(g, width, height);
    int w = std::max(1, int(width * stats.scale)), h = std::max(1, int(height * stats.scale));
    int dim = stats.quality == 2 ? 2048 : stats.quality ? 1024 : 512;
    primary.resize(w, h, false, true);
    if (shade.w != dim) {
        shade.resize(dim, dim, true);
        lastSystem = -1;
    }
    double level = (!g.orbit() && g.mode == Mode::Ship) ? smooth((v.pos.y - 160) / 4800.) : 0;
    stats.calls = stats.visible = stats.total = stats.terrainPatches = 0;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glClearColor(0, 0, 0, 0);
    bool ground = !g.orbit() && level < .999;
    bool mirrored = g.system != 2 && ground && stats.quality && v.pos.y < 200 && v.z.y < v.sy + .12;
    // Below the skyline, the inland blocks occlude the waterfront.
    if (!g.system && v.pos.x > 2. && v.pos.x < 96 && v.pos.y < 4 && v.z.x > std::abs(v.x.x) * v.sx + .2 &&
        std::abs(v.pos.z + 10) < 62.)
        mirrored = false;
    if (ground) {
        auto& s = scenes[g.system];
        s.update(g);
        stats.total = int(s.staticObjects.size());
        for (auto& a : s.moving)
            stats.total += int(a.size());
        if (lastSystem != g.system || length(lightCenter - v.pos) > 14 ||
            std::abs(g.proper - lastShadow) > .08) {
            lightCenter = v.pos;
            lastShadow = g.proper;
            lastSystem = g.system;
            shade.bind();
            glClear(GL_DEPTH_BUFFER_BIT);
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(1.5f, 2.f);
            geometry(g, v, 2);
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
        if (mirrored) {
            int div = stats.quality == 2 ? 2 : 3;
            reflection.resize(std::max(1, w / div), std::max(1, h / div));
            reflection.bind();
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            geometry(g, v, 1);
        }
    }
    primary.bind();
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (ground)
        geometry(g, v, 0);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(blank);
    sky.use();
    sky.set("eye", v.pos);
    sky.frame("camera", v.x, v.y, v.z);
    sky.set("fov", float(v.sx), float(v.sy));
    sky.set("time", float(fmod(g.proper, 8192.)));
    sky.set("world", g.system);
    sky.set("other", g.destination());
    sky.set("space", int(g.orbit()));
    sky.set("quality", mirrored ? stats.quality : 0);
    sky.set("alt", float(level));
    sky.set("sun", lightSource(g.system));
    for (int i = 0; i < 4; i++)
        sample(i, tex[i]);
    sample(4, mirrored ? reflection.tex : 0);
    sample(5, tex[4]);
    sample(6, tex[5]);
    glDepthMask(GL_FALSE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (g.mode == Mode::Ship || g.mode == Mode::Car) {
        glDepthMask(GL_TRUE);
        glDepthRange(0., .04);
        glEnable(GL_CULL_FACE);
        scenes[g.system].console(g);
        geometry(g, v, 3);
        glDepthRange(0., 1.);
        glDisable(GL_CULL_FACE);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glDisable(GL_DEPTH_TEST);
    post.use();
    sample(0, primary.tex);
    sample(1, primary.depth);
    post.set("surface", int(ground));
    post.set("flash", float(g.flash));
    post.set("quality", stats.quality);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    stats.calls += 2;
}
Render::~Render() {
    glDeleteTextures(1, &elevation);
    glDeleteBuffers(1, &landOrigins);
    glDeleteBuffers(1, &landMesh);
    glDeleteBuffers(1, &landIndex);
    glDeleteVertexArrays(1, &landVao);
    glDeleteTextures(6, tex);
    glDeleteBuffers(Count, mesh);
    glDeleteBuffers(Count, instances);
    glDeleteVertexArrays(Count, vao);
    glDeleteVertexArrays(1, &blank);
    glDeleteQueries(8, queries);
}
} // namespace tide
