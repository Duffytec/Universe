#pragma once
#include "Optics.h"
#include "LunarLight.h"
#include "ScanTrail.h"
#include "Weather.h"
#define GLFW_INCLUDE_NONE
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include "Scene.h"
#include "StreetAtlas.h"
#include "Landscape.h"
#include <atomic>
#include <filesystem>
#include <functional>
#include <future>
#include <string>
#include <unordered_map>

namespace tide {
namespace fs = std::filesystem;
struct Program {
    double initTime = 0.;
    std::string context;
    void submit(const fs::path&, const char*, const char*, bool field = false, bool probeWater = false,
                const char* variant = nullptr);
    void link();
    bool pending() const;
    GLuint id = 0;
    std::unordered_map<std::string, GLint> uniforms;
    void init(fs::path path, const char* vs, const char* ps, bool field = false);
    void use() const { glUseProgram(id); }
    GLint get(const char* name) const {
        auto it = uniforms.find(name);
        return it == uniforms.end() ? -1 : it->second;
    }
    void set(const char* name, int v) const { glUniform1i(get(name), v); }
    void set(const char* name, float v) const { glUniform1f(get(name), v); }
    void set(const char* name, V v) const { glUniform3f(get(name), float(v.x), float(v.y), float(v.z)); }
    void set(const char* name, float x, float y) const { glUniform2f(get(name), x, y); }
    void frame(const char* name, V x, V y, V z) const;
    void atmosphere(const Weather& w) const {
        glUniform4f(get("cloudBank"), float(w.u), float(w.v), float(w.height), float(w.threshold));
        glUniform4f(get("airMass"), float(w.cover), float(w.mist), float(w.sediment), float(w.visible));
    }
    ~Program() {
        if (id)
            glDeleteProgram(id);
    }
};
void anchorElevation(const Program&, V n, bool mars = false);
void lunarLamps(const Program&, const Game&, V shift);
struct PlanetMaps {
    CloudAtlas cloudsAbove;
    GLuint resources[4]{};
    void earth(const Program& program, double elapsed) const;
    void init(const fs::path& data);
    static void assign(const Program& program);
    ~PlanetMaps() { glDeleteTextures(4, resources); }
};
struct TargetBuffer {
    GLuint fb = 0, tex = 0, depth = 0, colorOnly = 0;
    void bindColorOnly();
    int w = 0, h = 0;
    bool sampledDepth = false, coordinates = false;
    void resize(int width, int height, bool shadowOnly = false, bool readableDepth = false,
                bool compactDepth = false);
    void bind() const {
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        glViewport(0, 0, w, h);
    }
    ~TargetBuffer();
};
struct View {
    bool exterior = false, spherical = false, rear = false;
    V pos, x, y, z;
    double sx, sy, nx, ny;
    View(const Game& g, int width, int height, const Pilot* camera = nullptr);
    bool visible(V c, double radius) const;
    bool project(V p, double& x, double& y) const;
};
struct Reading {
    uint64_t picked = 0;
    V point{};
    int beams = 0, rings = 0, panels = 0;
    double metres = -1., travel = 0., rotationHz = 0.;
    int keyframes = 0;
    std::array<V, ScanTrail::slots + 1> route{};
    std::array<V, 4> body{};
    V pins[2]{};
    int marks = 0;
    bool missed = false;
    double distance = 0., rise = 0.;
    enum Export { Idle, Writing, Saved, Failed } status = Idle;
};
struct Stats {
    Reading sensor;
    double gpu = 0, cpu = 0, fps = 0, scale = 1;
    int visible = 0, total = 0, calls = 0, quality = 2;
    int terrainPatches = 0, celestialBodies = 0, tiles = 0, uploaded = 0;
    // Sum indexed triangle instances over all geometry passes, after culling.
    int selectedFaces = 0, fullFaces = 0;
    int clippedStreet = 0, occludedStreet = 0;
    int lightSources = 0, projectors = 0;
    float driverLights = 0.f, mainBeam = 0.f;
    V visibleDock{};
    MotorTarget vehicle;
};
struct Grove {
    GLuint textures[2]{}, vao[5]{}, geometry[4]{}, faces[4]{}, groups[5]{};
    int count[4]{};
    LeafDetail detail;
    std::vector<Plant> visible[5], stands;
    std::array<GLfloat, 63 * 4> rects{};
    // Quarter-metre local coverage for root contacts, refreshed on movement.
    GLuint roots = 0;
    V rootCentre{1.e9, 1.e9, 1.e9};
    bool rooted = false;
    void undergrowth(const Scene&, V eye);
    void gather(const Landscape::Tile&, const View&, V origin);
    void init(const fs::path& data, bool compressed);
    void draw(const View&, const Scene&, int pass, Stats&, const Program&, V lightCenter, double span,
              double level);
    ~Grove();
};
struct Render {
    struct Sensor {
        Program scan, cloud, lens, meter, guard;
        bool sparse = true;
        void prepare(const Game&, const View&, const TargetBuffer&, Stats&);
        void projection(const Game&, const View&, const Program&) const;
        void mask(const Game&, const View&, Stats&, GLuint) const;
        fs::path folder;
        struct Frame {
            V pos, right, up, forward;
            double sx = 0., sy = 0., earth = 0., proper = 0., floor = 0.;
            int width = 0, height = 0, beams = 0, rings = 0, site = 0, mount = 0;
            uint64_t panorama = 0;
            int captured = 0;
            int views() const { return panorama ? 4 : 1; }
            bool complete() const { return captured == views(); }
        } frame;
        ScanTrail trail;
        int views() const { return trail.count ? trail.count : frame.captured; }
        struct Readback {
            GLsync fence = nullptr;
            GLuint buffer = 0;
            const float* mapped = nullptr;
            void allocate(size_t);
            void submit();
            int ready(bool wait = false);
            void clear();
            ~Readback();
        } probe, photo, ruler;
        std::unique_ptr<TargetBuffer> tile;
        uint64_t click = 0;
        V anchors[2]{};
        int pinned = 0;
        double missed = -1.;
        void measure(const FieldKit&, Stats&, int w, int h);
        void disarm();
        struct Shot {
            Frame frame;
            fs::path to;
            size_t scanBytes = 0, imageBytes = 0;
            ScanTrail trail;
            bool write(std::vector<uint16_t> pixels) const;
        } pending;
        std::future<bool> writer;
        uint64_t sequence = 0;
        double lastProbe = -1., range = -1., noticeTill = 0.;
        int previous = 0, probeCount = 1;
        MotorID probeVehicle{};
        V probeEye{}, probeHeading{};
        double probeTime = -1., probeZoom = 0.;
        double expected = 0., padding = 0.;
        MotorID probing{}, tested{};
        Reading::Export result = Reading::Idle;
        GLuint fb = 0, points = 0;
        bool occluded = false;
        void sample(const Game&, const View&, const TargetBuffer&, Stats&, bool, GLuint);
        void draw(const Game&, const View&, const TargetBuffer&, Stats&, int w, int h, GLuint blank,
                  bool replay);
        bool complete() const { return frame.complete() && (!trail.rotary || trail.count >= trail.sectors); }
        bool frozen(const Game& g) const {
            return g.kit.mode == FieldKit::Cloud && g.kit.hold && points && frame.panorama == g.kit.panorama &&
                   trail.session == g.kit.path && frame.site == g.site() && frame.proper == g.proper &&
                   complete();
        }
        void exportFrame(const TargetBuffer&, bool);
        void pump(bool finish = false);
        void release();
        ~Sensor();
    } sensor;
    // A small shared image for all the mirrors in the active seat. It has
    // its own depth buffer; the main camera and instrument feed never
    // share an attachment or need a pixel readback.
    struct Rear {
        Program glass;
        TargetBuffer feed;
        struct Pane {
            V centre, dx, dy;
            float direction, radius;
        };
        std::array<Pane, 3> panes{};
        int count = 0, model = -1, passing = 0, turning = 0;
        uint64_t updates = 0;
        V pos{}, axis{};
        double time = -1., earth = -1.;
        void capture(Render&, const Game&, const View&);
        void display(Render&, const View&) const;
    } rear;
    Program showers, wetPost, glints, chassisAO;
    void tyreShadows(const Scene&, const View&);
    bool wetFrame = false;
    Program world, vehicle, shadow, shore, post, terrainProgram, terrainShadow, mist, leaves, jet, rotor, spray,
        running;
    bool specializeEarth = true;
    Program earthSolids, earthLand;
    bool earthView(const Game& g, int pass) const {
        return specializeEarth && pass == 0 && !g.site() && g.streaming() && !g.powered() && !g.entering();
    }
    const Program& groundShader(const Game& g, int pass) const {
        return pass == 2 ? terrainShadow : earthView(g, pass) ? earthLand : terrainProgram;
    }
    void runningLights(const Game&, const View&, double daylight);
    // Mutually exclusive skies share textures and uniform binding, but each
    // executable needs only the radiance paths visible in this view.
    struct Background {
        enum Kind { Earth, Night, Red, Orbit, Cruise, Tunnel, Gloss, Mars, PortPatch, Tide, Count };
        Program programs[Count];
        Program& screen(const Game& g) {
            return programs[g.transit()                 ? Tunnel
                            : g.deep()                  ? Cruise
                            : g.nearMars()              ? Mars
                            : (g.orbit() || g.onRock()) ? Orbit
                            : g.system == 1             ? Night
                            : g.system == 2             ? Red
                                                        : Earth];
        }
        Program& ocean(bool port) { return programs[port ? PortPatch : Tide]; }
        double waits = 0.;
        // A directional lookup only for water reflections in the basin.
        // Camera, mountain parallax and wave normals remain live.
        GLuint hemisphere = 0, target = 0;
        int samples = 0;
        double stamped = -1.e12, seen = -1.;
        void release();
        bool update(const Game&, int quality, GLuint triangle, const GLuint* sky);
        ~Background() { release(); }
    } background;
    Grove grove;
    GLuint oceanVAO = 0, oceanIndex = 0;
    int oceanIndices = 0, localIndices = 0;
    GLuint rippleField = 0, trackField = 0;
    std::array<uint64_t, SnowField::width * SnowField::width> trackTiles{};
    uint64_t snowTransfers = 0;
    uint64_t trackRevision = 0;
    void syncSnow(const SnowField& field, V shift, const Program& surface);
    uint64_t rippleUpdate = 0;
    double rippleTime = -1.;
    TargetBuffer primary, reflection, shade;
    PlanetMaps planets;
    Weather weather;
    struct CloudDome {
        Program program;
        CloudWindow cache;
        GLuint volume = 0;
        void createVolume(const std::vector<uint8_t>& voxels);
        GLuint image = 0, target = 0;
        double seen = -1.;
        bool update(const Weather&, V light, double seconds, int quality, GLuint triangle,
                    const TargetBuffer& dst);
        void bind(const Program&, const Weather&) const;
        void release();
        ~CloudDome() {
            release();
            glDeleteTextures(1, &volume);
        }
    } dome;
    Scene scenes[5];
    struct MoonMesh {
        Program shader, map;
        GLuint height = 0, vao = 0, indices = 0;
        int rows = 0;
        bool mars = false;
        bool ready() const { return rows == (mars ? molaRows : lolaRows); }
        void prepare(bool visible, bool immediate, bool red = false);
        ~MoonMesh();
    } moonMesh;
    void drawSelene(const Game&, const View&);
    Landscape land;
    GLuint landAtlas = 0, roadAtlas = 0;
    struct Topography {
        static constexpr int count = 6, coverN = 128;
        struct Page {
            struct Field {
                uint8_t x, z, h, kind;
            };
            std::vector<Field> cover;
            void plants(V centre, int dx, int dz, const std::atomic_bool* stop);
            V origin{1.e10, 0., 0.};
            std::vector<float> height;
            void fill(V centre, int step, int zone, const std::atomic_bool* stop = nullptr);
        };
        std::array<Page, count> pages;
        std::array<V, count> uploaded{};
        std::array<double, count> validAfter{};
        struct Coordinate {
            float x, z, pitch, weight;
        };
        std::array<Coordinate, count> metadata{};
        std::future<void> worker;
        std::atomic_bool obsolete{false};
        int pending = -1, site = 0;
        GLuint layers = 0, dem = 0, cover = 0;
        double lastUse = 0.;
        void releaseCold(double wall);
        void prepareDEM();
        void update(V centre, double span, double time, bool synchronous, int zone = 0);
        void submit(const Program&);
        ~Topography();
    } topo;
    void streamLand(const View&, int site = 0);
    void drawLand(const Game&, const View&, int pass, V lx, V ly);
    GLuint landMesh = 0, landIndex = 0, landVao = 0, landOrigins = 0, elevation[1]{};
    GLuint soil[2]{};
    void surfaceMaterials(const fs::path& assets);
    GLuint airTable = 0, overflight = 0;
    struct MoonTiles {
        fs::path path;
        GLuint handle = 0;
        int level = 12;
        bool fallback = false;
        size_t offset = 0;
        std::unique_ptr<LunarLight> stream;
        bool update(bool visible, bool wait = false);
    } lunarTiles;
    GLuint skins = 0;
    GLuint masonry[2]{};
    void shadeTown(const Scene::Urban&, V eye);
    V mappedTown{}, townAxis{}, townSun{}, shadowCentre{};
    double streetScale = 0.;
    std::vector<Instance> silhouettes;
    TargetBuffer districtShade;
    int skylineSize = 0;
    struct DistrictDraw {
        // DrawArraysIndirectCommand. The fourth word selects the first
        // instance; this path also requires base-instance support.
        struct Range {
            GLuint vertices, items, first, offset;
        };
        static_assert(sizeof(Range) == 16);
        bool enabled = false;
        GLuint array = 0, data = 0, commands = 0;
        uint64_t generation = 0;
        size_t uploaded = 0, represented = 0;
        unsigned submitted = 0;
        std::vector<Range> ranges;
        bool prepare(const Instance*, size_t count, uint64_t serial, GLuint mesh);
        void submit(int first, int count, int vertices);
        void dispatch(Render&, int pass, const Program& surface);
        ~DistrictDraw();
    } cityDraw, quayDraw;
    GLuint neighbourhood = 0;
    static constexpr int streetSpan = 7680;
    StreetAtlas streetAtlas;
    GLuint streetArea = 0, nightAtlas = 0;
    V nightCorner{};
    uint64_t nightSerial = 0;
    void projectLights(const Scene::Urban&);
    bool surroundings = false, streamStreets = true, useSight = true;
    YardWindow yardAtlas;
    V streetCentre{};
    void shadeStreets(const Scene::Urban&, V);
    GLuint skyline = 0, snow = 0, landscape = 0, atlas = 0, spectrum = 0;
    // One 16-bit pattern, reused at the base vertex of each visible patch.
    static constexpr int side = 16, grid = (terrainN - 1) / side, patches = grid * grid;
    static_assert((terrainN - 1) % side == 0 && (side + 1) * (side + 1) < 65536 && terrainN <= 65536);
    using GridPoint = std::array<GLushort, 2>;
    struct Patch {
        V center;
        double radius;
        GridPoint base;
    };
    std::array<Patch, patches> terrainBounds[1];
    std::vector<Instance> batch[Count];
    GLuint mesh[Count]{}, instances[Count]{}, vao[Count]{}, blank = 0;
    int meshCount[Count]{};
    struct Detail {
        int count = 0;
        size_t offset = 0;
        std::vector<Instance> objects;
    };
    struct Press {
        Program shader;
        GLuint source = 0, buffer[2]{}, array[2]{};
        int type = -1;
        Bodywork state;
        size_t bytes = 0;
        unsigned generations = 0;
        static constexpr int stride = 20;
        void release();
        ~Press() { release(); }
    } press;
    std::array<Press, 2> nearbyPress;
    void stampDamage(Press&, const std::array<Scene::CarPart, 2>&, const Bodywork&);
    std::array<uint16_t, FirstDesign - firstVehicle> vertexCount{};
    void updatePanels(const Game&, const Scene&);
    bool adaptiveMeshes = true;
    Detail reduced[Count][2];
    std::array<int, Scene::CycleRig::Parts> cycleRanges{};
    std::array<std::array<int, Scene::AxleRig::groups>, 2> axleRanges{};
    std::array<int, 2> shoeRanges{};
    int apexScuttle = 0;
    GLuint faces[Count]{};
    std::weak_ptr<const Geometry> cached[maxBlueprints];
    void installMesh(int index, const Geometry&);
    void loadFleet(const fs::path&);
    void loadVehicles(const fs::path&);
    bool useBptc = true, useDxt1 = false, useDxt5 = false;
    GLuint packedMap(const fs::path&, int, int, int, bool, int layers = 1);
    void loadWalls(const fs::path&);
    size_t design(int index, const Game&, size_t groups);
    GLuint repeats[maxBlueprints]{};
    bool reflected[maxBlueprints]{};
    size_t patternCapacity[maxBlueprints]{};
    unsigned designUploads = 0, patternUploads = 0;
    struct BenchMarks {
        V mass{}, buoyancy{};
    };
    BenchMarks displayPart(const Game&, int subject, Order, const std::vector<Piece>& assembly, double azimuth,
                           double tilt, double magnify, int x, int y, int w, int h,
                           const Loadout* choice = nullptr, int focus = -1, const Flotation* launch = nullptr);
    BenchMarks displayPrepared(const Game&, V centre, double span, double angle, double tilt, double magnify,
                               int x, int y, int w, int h, const Flotation* launch = nullptr);
    // Wall time on the submitting thread. This includes waits inside
    // the driver. The GPU timestamps below measure the actual device.
    using CpuTrace = std::array<double, 9>;
    CpuTrace* cpuTrace = nullptr;
    double cpuStart = 0.;
    void checkpoint(size_t stage) {
        if (!cpuTrace)
            return;
        double now = glfwGetTime();
        (*cpuTrace)[stage] = 1000. * (now - cpuStart);
        cpuStart = now;
    }
    // Optional pipelined GPU markers for the offline --passes diagnostic.
    // No objects allocated and no additional GL calls in a normal session.
    struct GpuMarkers {
        enum Step {
            Begin,
            Shadow,
            Mirror,
            Solids,
            Terrain,
            Canopy,
            Water,
            Sky,
            Overlay,
            Post,
            Interface,
            Steps
        };
        struct Stage {
            GLuint id[Steps]{};
            unsigned touched = 0;
            bool leavesFirst = false;
            void write(Step k) {
                if (k == Begin)
                    leavesFirst = false;
                glQueryCounter(id[k], GL_TIMESTAMP);
                touched |= 1u << k;
            }
        };
        Stage slots[8];
        Stage* active = nullptr;
        using Trace = std::array<double, Steps - 1>;
        void enable();
        Trace collect(int n) const;
        ~GpuMarkers();
    } gpuMarks;
    void mark(GpuMarkers::Step k) {
        if (gpuMarks.active)
            gpuMarks.active->write(k);
    }
    // An upper bound for all port waves is tested against opaque depth.
    // Discard old results as soon as the camera or projection has changed.
    struct ShoreTest {
        bool enabled = true;
        GLuint handles[4]{};
        struct Result {
            V eye, fwd, up;
            double sx = 0., sy = 0.;
            int w = 0, h = 0;
            uint64_t frame = 0;
        } slots[4], latest;
        bool visible = true;
        uint64_t frame = 0;
        int head = 0;
        bool needed(const View&, int w, int h);
        void issue(const View&, int w, int h, GLuint blank, const Program& program, Stats&);
        ~ShoreTest();
    } waterfront;
    // cat in Main outlives the renderer and every outstanding CPU job.
    const Catalog* skyCatalogue = nullptr;
    fs::path skyFolder;
    // Two RGBA16F layers per observer. The first is the escape direction
    // and capture angle, the second the first two intersections with the disk.
    struct KerrAtlas {
        static constexpr int width = 512, height = 320;
        Program shader;
        GLuint target = 0, rim = 0;
        V disk{};
        double radius = -1., latitude = 0.;
        unsigned updates = 0;
        void solve(GLuint& table, const EchoObserver&, V axis, GLuint triangle, bool mobile);
        ~KerrAtlas();
    } lightPaths;
    struct SkySlot {
        struct Transfer {
            SkyBands chart;
            Sidereal field, pixels;
            int strip = 0;
            Transfer(const Catalog&, const fs::path&, int side);
        };
        double lastUse = -1.;
        std::future<std::unique_ptr<Transfer>> task;
        std::unique_ptr<Transfer> adding;
        bool pending() const { return task.valid() || adding != nullptr; }
    } skies[3];
    void bindChartSky() const;
    void loadSky(int side, bool required);
    void selectSky(const Game&, double pixelAngle);
    void retireSkies(int keep, double now);
    GLuint tex[7]{}, queries[8]{}, nullOrbits = 0;
    bool pending[8]{};
    int current = 0, lastSystem = -1;
    SkyAdaptation pupil;
    V lightCenter, groundLight, shadowExtent{73., 73., 180.};
    double lastShadow = -100, waterline = -2., eyeDepth = -100.;
    bool drawQuery = false;
    Stats stats;
    void init(const fs::path& assets, const Catalog& catalog, const std::function<void(int)>& progress);
    void begin();
    void finish();
    // Built lazily, on the first explicit vehicle selection.
    Program pickProgram;
    fs::path shaderPath;
    void repeatSurface(const Game&, int w, int h);
    void draw(const Game& g, int width, int height, const Pilot* camera = nullptr, bool still = false);
    void geometry(const Game& g, const View& v, int pass);
    ~Render();
};
GLuint texture(GLint internal, GLenum type, GLenum format, int w, int h, const void* pixels, bool repeat,
               bool mip);
void sample(int slot, GLuint tex);
void bindRays(GLuint tex);
void setRayFrame(const Program& program);
void renderToVertexTexture();
void checkGL(const char* where);
} // namespace tide
