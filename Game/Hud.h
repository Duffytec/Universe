#pragma once
#include <future>
#include "Render.h"
#include "Roads.h"
#include "MapMove.h"
#include "RoadPilot.h"
#include "ParkingSense.h"
#include "ScoutPilot.h"
#include "Survey.h"
#include "Preview.h"
#include "Practice.h"
#include "Stick.h"
#include "SkyInk.h"
#include <string_view>
namespace tide {
struct HotArea {
    double x, y, w, h;
    int action;
    bool has(double u, double v) const { return u >= x && v >= y && u <= x + w && v <= y + h; }
};
constexpr int ascentLever = 5100, ascentGoal = 5101, ascentSAS = 5102, ascentWarp = 5103;
constexpr int townResult = 130000, townPin = 131000, portMark = 132000;
constexpr int pickMouth = 1097, chartTime = 1095, chartNow = 1096;
constexpr int pickBody = 1100, pickStar = 2000, switchA = 1060, switchB = 1061;
inline double localSpan(const Game& g) {
    return g.site() == 1 ? 112. : g.site() ? 440. : 263.;
}
constexpr int plotTime = 1300, plotSlider = 1301, plotMinus = 1320, plotPlus = 1330, plotPick = 1340,
              plotAxis = 1350, plotAim = 1360;
constexpr int designChoice = 4000, nearChoice = 4100, feedChoice = 4500, fitChoice = 4600;
struct Printer {
    bool active = false, library = false, reveal = false;
    int subject = 0, stage = 0;
    double spin = -.62, tilt = .43, magnify = 1.;
    std::string report;
    Order order;
    int interval = 2;
    double increment() const {
        constexpr double steps[] = {.001, .01, .05, .1};
        return steps[interval];
    }
    mutable std::vector<Piece> assembly;
    mutable Flotation launch;
    mutable const char* conflict = nullptr;
    mutable Piece selected;
    mutable bool dirty = true;
    void preview(const Game&) const;
    void begin(Game&, int focus = 0);
    void select(const Game&, int design, int item = 0);
    void destination(const Game&, bool next = false);
    void action(Game&, int key);
    void imported(Game&, Blueprint);
};
enum DeckKey {
    lever = 5000,
    engineCut,
    navBank,
    translationBank,
    angleBank,
    holdKey = 5020,
    thrustKey = 5040,
    stickKey = 5060,
    cruiseKey = 5080,
    moonHand = 5085,
    moonTrim,
    moonLeft,
    moonRight
};
struct Console : DeckPlate {
    int bank = 0, pressed = 0;
    void action(Game&, int key, double y, double h);
    void input(Control&) const;
};
constexpr int knotId = 7000;
struct CurveEditor {
    bool active = false, held = false, dirty = false, edited = false;
    int index = 3;
    double span = 400.;
    TurnProgram path;
    Ascent::Trial result;
    void begin(const Game&);
    void action(Game&, int);
    void drag(double, double, double, double);
    void project(const Game&);
};
constexpr int shipSlot = 7200, shipVariant = 7210, shipFamily = 7220, shipHatch = 7221;
struct Hangar {
    bool active = false, open = false;
    int slot = 0;
    double spin = .79, tilt = .34, magnify = 1.04;
    Loadout kit;
    Orbit draft;
    Ascent tower;
    void begin(const Game&);
    void action(Game&, int key);
    void update(const Game&);
    void choose(int i);
};
constexpr int bindPad = 7360, alignPad = 7364, cyclePad = 7365, flipPad = 7370, settingPad = 7380,
              endPad = 7388;
constexpr int workStep = 7280, workDrive = 7290;
constexpr int practiceGroup = 7420, practicePick = 7450, practiceBegin = 7599, yardCell = 7600;
static_assert(practicePick + exerciseCount <= practiceBegin && practiceGroup + exerciseGroups <= practicePick);
struct Worktable {
    int selection = -1;
    bool boost = false;
    double spin = 2.38, tilt = .34, magnify = 1.32;
    void select(int i);
    void action(Game&, int key);
};
struct Display;
// Built once from the current seat on press. A gesture refers to that
// exact vehicle, even if the GPU finishes a new reticle query meanwhile.
struct QuickWheel {
    struct Option {
        int key = 0;
        const char* caption = "";
        const char* explanation = "";
    };
    std::array<Option, 8> choices{};
    MotorTarget focus;
    bool active = false, dirty = false;
    int index = -1, width = 0, height = 0;
    double x = 0., y = 0.;
    void start(const Game&, const Display&, MotorTarget);
    void shift(double dx, double dy);
    void select(int choice);
    void close() { *this = {}; }
};
// Local to a practice visit. No timings, targets or transient input state
// are shared with the suspended voyage.
struct Drill {
    Exercise kind = Exercise::Count;
    struct Gate {
        V p, axis;
    };
    std::array<Gate, 12> gates{};
    std::array<double, 12> marks{}, record{};
    MotorID first{}, vehicle{};
    V target{}, last{};
    double now = 0., previous = 0., best = 0., progress = 0., since = 0.;
    int stage = 0, laps = 0;
    bool done = false, pinned = false, assisted = false, previousAssisted = false;
    bool active() const { return kind != Exercise::Count; }
    void begin(Exercise, const Game&, RoadPlan&);
    void update(const Game&, const Display&, double dt);
};
constexpr int vehicleChoice = 7660, vehicleGroup = 7690, vehiclePaint = 7700;
constexpr int tunePosition = 7720;
struct GarageMenu {
    bool active = false;
    int selected = 0, paint = -1;
    Game::Setups draft{};
    bool adjusting = false, edited = false;
    int control = 0, factoryPaint = -1;
    int controls() const { return selected == MotorSkin::Plant || selected == MotorSkin::Bike ? 3 : 4; }
    static constexpr int finishCount = 8;
    std::array<int, 3> recent{0, MotorSkin::Shuttle, MotorSkin::Count};
    double spin = 2.24, tilt = .272, magnify = 1.;
    std::string notice;
    int group() const { return selected >= MotorSkin::Count ? 2 : selected >= MotorSkin::Inspection ? 1 : 0; }
    bool tintable() const {
        return group() == 0 || selected == MotorSkin::Inspection || selected == MotorSkin::Shuttle;
    }
    V finish() const;
    void begin(const Game&);
    void select(int);
    void action(int);
};
struct VehiclePick {
    static constexpr int side = 16;
    struct Mark {
        MotorTarget motor;
        double x0 = 1., y0 = 1., x1 = 0., y1 = 0.;
        double x = .5, y = .5;
        double anchorX = .5, anchorY = .5;
        uint16_t mask[side]{};
    };
    std::vector<Mark> marks;
    bool active = false, dirty = false;
    int width = 0, height = 0, index = -1;
    void open() {
        marks.clear();
        width = height = 0;
        index = -1;
        active = dirty = true;
    }
    void close() {
        active = false;
        index = -1;
        marks.clear();
    }
    void sampleRoad(Render&, const Game&, int w, int h, MotorID preferred = {});
    const Mark* selected() const { return index >= 0 && index < int(marks.size()) ? &marks[index] : nullptr; }
    void placeMarkers();
    int hit(double x, double y, bool pointer = true) const;
    void point(double x, double y);
    void cycle(int step);
};
struct Display {
    Drill drill;
    QuickWheel wheelMenu;
    VehiclePick vehicles;
    GarageMenu garage;
    bool choosing() const { return wheelMenu.active || vehicles.active; }
    RoadPlan road;
    RoadPilot driver;
    ScoutPilot scout;
    const char* scoutNote = "";
    bool scoutMap(const Game& g) const {
        return (ScoutPilot::available(g) || scout.current(g)) &&
               (layer(g) == 10 || layer(g) == 1 || (layer(g) == 0 && g.streaming()));
    }
    bool moonWaypoint(const Game& g) const { return moonNormal({angle, incline}).Dot(g.luna.anchor) > .05; }
    V scoutPoint(const Game& g) const {
        if (g.luna.landed) {
            MoonGround ground(g.luna.anchor, g.luna.mars);
            V t = ground.frame.local(moonNormal({angle, incline}));
            if (t.y <= .05)
                return g.active().pos;
            return V{t.x, 0., t.z} * (ground.centre / t.y);
        }
        return g.streaming() ? g.mapPoint(destination(g)) : V{panX, 0., panZ};
    }
    // A click selects a stop. A drag only pans the chart. Keep a rejected
    // pick explicit so that pressing J cannot silently start a random trip.
    bool mapTap = false, streetPick = false;
    bool streetTap(const Game& g) const {
        return roadMode(g) && g.mode == Mode::Car && pointAway && globeSpan(g) < 5000. &&
               flat(g.active().pos, g.mapPoint(destination(g))) >= 8. &&
               flat(g.active().pos, g.mapPoint(destination(g))) <= 2500.;
    }
    mutable std::vector<V> roadPins;
    V roadFocus{1.e9, 0., 1.e9};
    bool cancelRoad(V p, V car) const {
        return road.active() && (road.pinned || flat(p, car) < 260. || flat(p, road.line.back()) < 230. ||
                                 flat(p, roadFocus) < 4.);
    }
    double roadFailed = -100.;
    bool roadLimited = false;
    const char* roadNote = "";
    bool roadMode(const Game& g) const {
        return g.phase == Phase::Ground && !g.site() &&
               ((g.mode == Mode::Car && !g.work.pilot && !scout.current(g)) ||
                (g.mode == Mode::Foot && !g.sailing()));
    }
    Stick stick;
    Worktable table;
    Hangar hangar;
    CurveEditor curve;
    Console deck;
    Printer printer;
    bool surveying = false, pointAway = false, gatePlot = false;
    double refusedAt = -100.;
    Geo destination(const Game& g) const {
        if (layer(g) == 1 && g.streaming()) {
            V p = pointAway ? g.mapPoint({angle, incline}) : g.active().pos;
            return g.mapGeo(p + V(panX, 0., panZ));
        }
        return {angle, incline};
    }
    double wheel = 0.;
    double globeSpan(const Game&) const;
    void frameRoute(const Game& g);
    void slideChart(const Game&, double dx, double dy);
    void updateChart(const Game&, double dt);
    void zoomChart(const Game&, double);
    bool planning = false;
    int node = 0, handle = -1, handleSign = 1;
    mutable double timeSpan = 7200., hoverTime = -1.;
    bool continuous = true, groundTrack = false;
    bool lunarCourse = false, moonError = false, earthCourse = false;
    double returnHeight = 62.;
    void homePreset(Game&);
    double lunarAltitude = 140.;
    void lunarPreset(Game&);
    double trackLon = 0., trackLat = 0., trackMag = 1.;
    double transferHeight = 4000., editStep = 10.;
    mutable V handles[3]{};
    int row = 1;
    void beginPlan(Game&, bool preset = false);
    void planAction(Game&, int key);
    void planDrag(Game&, double dx, double dy);
    void planAdjust(Game&, int component, double amount);
    void scroll(Game&, double y);
    double timelineTime() const {
        return saturate((pointerX * canvasX - 47.) / (canvasX - 318. - 94.)) * timeSpan;
    }

    // Glance is momentary. Only the user's preferred instrument layout is saved.
    bool glance = false, detailed = false;
    bool expanded() const { return glance || detailed; }
    bool title = false, hasSave = false, guided = false;
    bool exploring = false, hasExploration = false;
    bool movePending = false;
    const char* moveIssue = nullptr;
    double moveFailed = -100.;
    bool canRelocate(const Game& g) const {
        if (!map || !exploring || title || search || !MapMove::allowed(g))
            return false;
        int view = layer(g);
        return view == 0 || view == 1 || view == 6;
    }
    static constexpr std::array<int, 7> startKeys = {GLFW_KEY_ENTER, GLFW_KEY_E,  GLFW_KEY_TAB, GLFW_KEY_R,
                                                     GLFW_KEY_F10,   GLFW_KEY_F1, GLFW_KEY_Q};
    bool practiceOpen = false, roaming = false;
    StreetTour tour;
    struct RoadPreview {
        bool choose = false, pending = false;
        int target = -1;
        bool selected() const { return target != -1; }
        RoadPlan plan;
        RouteChart chart;
        std::vector<int> nearby;
        std::array<double, 5> estimate{};
    } journey;
    const std::vector<int>& tourChoices() const {
        return journey.choose && query.empty() ? journey.nearby : matchPlace(query);
    }

    int tourChoice = 0;
    double tourFail = -100.;
    bool parkMiss = false;
    // Stable scene identifiers, independent of how groups are arranged.
    static constexpr int directory[] = {0, 1, 2, 12, 11, 8, 4, 3, 5, 7, 6, 9, 10, 13, 14, 15};
    static_assert(std::size(directory) == exerciseGroups);
    int directoryIndex() const {
        for (int j = 0; j < exerciseGroups; ++j)
            if (directory[j] == group())
                return j;
        return 0;
    }
    void page(int by) { selectGroup(directory[(directoryIndex() + by + exerciseGroups) % exerciseGroups]); }
    int exercise = 0;
    int group() const { return exercise / exercisesPerGroup; }
    int choice() const { return exercise % exercisesPerGroup; }
    void selectGroup(int n) { exercise = ((n + exerciseGroups) % exerciseGroups) * exercisesPerGroup; }
    void selectRow(int n) {
        exercise = group() * exercisesPerGroup + ((n + exercisesPerGroup) % exercisesPerGroup);
    }
    int titleItem = 0;
    bool keyFocus = false;
    int guide = 0;
    int soundLevel = 8, sensitivity = 10;
    bool preferencesDirty = false;
    bool screenFull = false, soundAvailable = true;
    int guideFor(const Game& g) const {
        return g.onRock()                    ? 6
               : g.powered() || g.entering() ? 3
               : g.deep() || g.transit()     ? 5
               : g.orbit()                   ? 4
               : g.mode == Mode::Foot        ? 0
                                             : 1;
    }
    bool saveOptions(const std::filesystem::path& file);
    bool readOptions(const std::filesystem::path& file);
    // Unlike the navigation atlas the live launch plot never owns the
    // simulation clock, physical axes, stage lock or held throttle keys.
    struct LaunchPlot {
        bool open = false;
        double zoom = 1., angle = -.79, tilt = .58;
        bool touched = false;
        int horizon = 1;
        void home() {
            zoom = 1.;
            touched = true;
            angle = -.79;
            tilt = .58;
        }
    } plot;
    bool livePlot(const Game& g) const { return g.powered() && plot.open && !g.atPanel(); }
    struct PadGesture {
        int drag = 0;
        bool left = false, right = false;
    } pad;
    double powerPosition() const {
        double dx = std::max(1., canvasX * (.5 - pointerX)), dy = canvasY * (1. - pointerY) - 122.;
        double power = saturate(.5 + atan2(dy, dx) / 2.04);
        return power < .00001 ? 0. : power > .99999 ? 1. : power;
    }
    double goalPosition() const {
        return 180. + 20. * std::clamp(round((pointerX * canvasX - 30.) / 15.2), 0., 16.);
    }
    bool menuStill = false, comfort = false, driveLidar = false;
    bool lunarPractice = false;
    bool trial = false, muted = false, hidden = false, paused = false, map = false, perf = false,
         automatic = true, reset = false;
    double angle = .28, incline = .38, zoom = 1, pointerX = .5, pointerY = .5;
    int quality = 2;
    bool flatMap = false, alternate = false, detail = false, drag = false, search = false, lunar = false;
    bool forecast = false;
    double epochFraction = 0.;
    bool settingEpoch = false;
    static constexpr double epochStart = 213., epochEnd = 367.;
    void selectEpoch() {
        epochFraction = saturate((pointerX * canvasX - epochStart) / (canvasX - epochStart - epochEnd));
        if (epochFraction < .001)
            epochFraction = 0.;
    }
    double chartTimeOffset(const Game& g) const;
    int orbitScale = 0; // 0 compact overview, 1 inner 2 AU, 2 full 31 AU
    bool solarChart(const Game& g) const { return g.orbit() && !g.system && !lunar && layer(g) == 2; }
    double fraction = 0.;
    void pickTime() { fraction = saturate((pointerX * canvasX - 76.) / (canvasX - 318. - 152.)); }
    int shownBody(const Game& g) const {
        if (g.system)
            return inSystem(g.system, g.focus) ? g.focus : central(g.system);
        if (lunar)
            return g.focus == 3 ? 3 : moonId;
        return g.focus >= 0 && g.focus <= 8 ? g.focus : 3;
    }
    int star = -1;
    double panX = 0, panZ = 0, dragX = 0, dragY = 0, uiTime = 0;
    std::string query;
    mutable std::vector<HotArea> actions;
    mutable SkyInk ink;
    mutable double canvasX = 1280., canvasY = 720.;
    mutable int starMatch = -1;
    bool siteKnown(const Game& g) const {
        return !g.system || g.satellites[g.system] >= scanTime * (Mapper::firstImage(g.location()) + .00001);
    }
    double moonScale() const { return canvasY * .393 * (zoom <= 1. ? zoom : std::pow(zoom, 8.55)); }
    bool rockChart(const Game& g) const {
        return g.onRock() || (surveying && !planning && (g.flight.martian || g.flight.lunar));
    }
    Geo surveyCenter(const Game& g) const {
        if (!g.onRock() && (g.flight.martian || g.flight.lunar))
            return moonGeo(
                rockFrame(g.earth, g.flight.martian)
                    .local(unit(g.flight.martian ? g.orbitState().r
                                                 : earthFrame(g.parkingEpoch()).global(g.orbitState().r))));
        return g.location();
    }
    int layer(const Game& g) const {
        if (rockChart(g))
            return 10;
        if (planning)
            return 8;
        if (surveying)
            return g.mapped() ? 0 : 5;
        if (!g.orbit())
            return !g.mapped() && !(alternate && siteKnown(g)) ? 5
                   : forecast && g.system == 1                 ? 7
                   : alternate                                 ? 1
                   : flatMap && !g.system                      ? 6
                                                               : 0;
        return alternate ? 3 : detail ? 4 : 2;
    }
    void resetView(const Game& g) {
        zoom = 1.;
        panX = panZ = fraction = wheel = epochFraction = 0;
        mapTap = false;
        ink.pending = -1;
        ink.lines.clear();
        settingEpoch = false;
        drag = false;
        search = false;
        query.clear();
        star = -1;
        starMatch = -1;
        pointAway = false;
        refusedAt = -100.;
        Geo place = rockChart(g) ? surveyCenter(g) : g.location();
        angle = g.orbit() && !rockChart(g) ? .37 : place.lon;
        incline = g.orbit() && !rockChart(g) ? .74 : place.lat;
        if (layer(g) == 6) {
            angle = .38;
            incline = 0.;
        }
        if (lunar) {
            angle = .18;
            incline = 1.06;
        }
        if (layer(g) == 4) {
            int id = shownBody(g);
            incline = id == 3 ? .45 : id == 6 ? .293 : .22;
            if (id == moonId) {
                angle = 0.;
                incline = .023;
            }
        }
    }
    int hit() const {
        double x = pointerX * canvasX, y = pointerY * canvasY;
        double distance = 1.e30;
        int closest = 0;
        for (auto i = actions.rbegin(); i != actions.rend(); ++i) {
            if (!i->has(x, y))
                continue;
            // At conjunction, the two minimum-size pointer targets can
            // overlap. Pick the nearer disc instead of the last drawn.
            if (i->action >= pickBody && i->action <= pickBody + moonId && i->w == i->h) {
                double dx = x - i->x - i->w * .5, dy = y - i->y - i->h * .5;
                double r = dx * dx + dy * dy;
                if (r < distance) {
                    distance = r;
                    closest = i->action;
                }
            } else
                return closest ? closest : i->action;
        }
        return closest;
    }
};
struct Hud {
    struct Color {
        float r, g, b, a;
    };
    struct Point {
        float x, y;
        int16_t u, v;
        uint8_t r, g, b, a;
        static uint8_t byte(float c) { return uint8_t(std::clamp(c, 0.f, 1.f) * 255.f + .5f); }
        Point(float px, float py, float s, float t, Color c)
            : x(px), y(py), u(int16_t(s * 32766.f)), v(int16_t(t * 32766.f)), r(byte(c.r)), g(byte(c.g)),
              b(byte(c.b)), a(byte(c.a)) {}
    };
    static_assert(sizeof(Point) == 16);
    // The map freezes the ephemeris. Only the observer basis changes while dragging.
    static constexpr int pathSteps = 180;
    struct EphemerisCache {
        double epoch = -1.;
        int system = -1, scale = -1;
        std::array<std::array<V, pathSteps + 1>, 8> path;
        std::array<V, 9> points;
        V echoStart{}, echoVelocity{};
        int echoSamples = 0;
    };
    EphemerisCache tracks;
    Preview pathPreview;
    std::future<Footprint> coastJob;
    Footprint footprint;
    bool synchronous = false;
    struct StarCandidate {
        V offset;
        Color color;
        double radius;
        int index;
    };
    struct StarCache {
        int selected = -2, system = -1;
        double radius = -1.;
        std::vector<StarCandidate> points;
    } skyCache;
    struct Glyph {
        float u, v, advance;
    };
    std::unordered_map<uint32_t, Glyph> glyph;
    std::vector<Point> points;
    Program program, chart, roadGlass, proximityProgram;
    Render* engine = nullptr;
    const Display* panelState = nullptr;
    void button(double x, double y, double w, double h, const std::string& label, int code,
                bool chosen = false);
    bool hotspot(double x, double y, double w, double h, int code);
    void dot(double x, double y, double r, Color color, int steps = 20);
    void drawYard(const Game&, const Display&);
    void drawTransfer(const Game&, const Display&);
    void lunarMap(const Game&, const Display&);
    void lunarDeck(const Game&, const View&, const Display&);
    void atmosphericDeck(const Game&, const Display&);
    void insertionRing(const Ascent&, const Apsides&, double x, double y);
    void drawEntry(const Game&, const Display&);
    void drawLaunch(const Game&, const Display&);
    void drawLaunchPlot(const Game&, const Display&);
    struct LaunchPrediction {
        KeplerState p{};
        double age = -1., elapsed = 0., throttle = 0., at = -1.;
        V initial{};
        int mode = -1, level = -1, horizon = -1;
        bool failed = false;
    } burnPrediction;
    void drawCurve(const Game&, const Display&);
    void drawHangar(const Game&, const Display&);
    void drawScope(const Game&, const View&, const Display&, const Stats&);
    void edgeLights(double hi, double lo);
    void drawCompass(const Game&, const View&, bool);
    void drawDrive(const Game&, const View&, const std::string&, bool detail);
    void dial(double x, double y, double r, double level, Color c);
    void drawDeck(const Game&, const View&, const Display&, bool);
    void drawPilot(const Game&, const View&, const Display&);
    void drawConsole(const Game&, const Display&);
    void drawAttitude(double x, double y, Quaternion q, V up, V velocity, V north, V aim, bool mark,
                      double radius = 104.);
    void glowLine(V a, V b, double size, Color c);
    void mapLink(double x, double y, double w, const std::string& s, int action, bool on = false);
    void drawOrrery(const Game&, const Display&);
    void drawAtlas(const Game&, const Catalog&, const Display&);
    void drawStars(const Game&, const Catalog&, const Display&, double, double, double);
    struct DistrictChart {
        V centre{1.e9, 0., 1.e9};
        double range = 0., error = 0.;
        std::vector<Town> areas;
        std::vector<Link> roads, local;
        std::vector<std::shared_ptr<const CityPage>> blocks;
        bool detailed = false;
        static constexpr int edge = 768;
        double inverse = 0.;
        std::vector<uint8_t> lots;
        void bakeLots();
    } streets;
    GLuint lotMap = 0;
    std::future<DistrictChart> chartJob;
    std::vector<V> routeShape;
    void mapStroke(V a, V b, double thick, Color color, double pane);
    // True when the close-range plan also painted the streets.
    bool neighbourhoodPlan(V origin, double span, double cx, double cy, double pane);
    void roadChart(V origin, double span, double cx, double cy, double pane, const Display& ui, const Game& g,
                   double morph, double globeRadius, V east, V north, V front);
    // All readouts share the existing monochrome atlas and HUD batch.
    enum class Symbol {
        Bolt,
        Bearing,
        Launch,
        Down,
        Wheel,
        Rotor,
        Anchor,
        Risk,
        Eye,
        Wave,
        Time,
        Goal,
        Ski,
        Cargo,
        Route,
        Radio,
        Planet,
        Settings,
        Exit,
        Arrow,
        Compass,
        Ship,
        Pause
    };
    void arc(double x, double y, double r, double start, double sweep, double thick, Color color,
             int steps = 0);
    void haze(double x, double y, double w, double h, double alpha = .95);
    void icon(Symbol icon, double x, double y, double r, Color color);
    void label(std::string_view s, double x, double y, double size, Color c, double align = 0.);
    double digits(std::string_view s, double x, double y, double h, Color c, double align = 1.,
                  double lean = 0.);
    void ribbon(Symbol sym, std::string_view a, std::string_view b, double x, double y, Color c, bool right);
    void controls(std::string_view s, double y, double fade = 1.);
    void notification(const Game&, double y);
    void battery(double x, double y, double fraction, bool charge);
    void legend(const Game&, const Display&, double y);
    void surfacePanel(const Game&, const View&, const Display&, const Goal&, const Goal&);
    void groundVehicle(const Game&, const View&, const Display&);
    void quadPanel(const Game&, const View&, const Display&);
    void watercraft(const Game&, const Display&);
    void shorePanel(const Game&, const Display&);
    void clockPanel(const Game&, const Display&);
    void speedDial(double speed, double maximum, double drive, char gear, bool brake);
    struct LocalPlan {
        V centre{1.e9, 0., 1.e9};
        std::vector<Link> lines;
        // Relative to centre, preserving metre precision far from the harbour.
        struct Roof {
            float x, z, dx, dz, depth;
        };
        std::vector<Roof> roofs;
    } inset;
    std::future<LocalPlan> insetTask;
    bool proximity(const Game&, const View&, const Display&);
    void roadInset(const Game&, const RoadPlan&, const RoadCue&);
    void projectRoad(const Game&, const View&, const RoadPlan&, const RoadCue&);
    void roadCue(const Game& g, const RoadPlan& trip, const RoadCue& cue);
    void headingMarker(V centre, double yaw);
    void compass(double x, double y, double north, double radius);
    void mapCompass(double pane, double north);
    void drawTerrainMap(const Game&, const Display&, double, double, double);
    GLuint vao = 0, buffer = 0, atlas = 0, routeTile = 0;
    std::vector<uint8_t> routeTone;
    double width = 0, height = 0, scale = 1;
    float du = 0, dv = 0;
    void init(const fs::path& assets, Render& render);
    void linkChart();
    void drawStartup(int w, int h, int stage, double now);
    void flush();
    void render(const Game& g, const Catalog& stars, const Display& ui, const Stats& stats, int w, int h);
    void drawMap(const Game& g, const Catalog& stars, const Display& ui);
    void drawWheel(const Game&, const Display&);
    void drawVehicles(const Game&, const Display&);
    void drawGarage(const Game&, const Display&);
    void tuningPanel(const GarageMenu&, const MotorSkin&, const QuadProfile&);
    ParkingSense parkingScan;
    void parkingClearance(const Game&);
    void drawField(const Game&, const View&, const Display&, const Stats&);
    void drawDrill(const Game&, const View&, const Display&);
    void drawPlay(const Game& g, const View& v, const Display& ui, const Stats& stats);
    void plinth(double left, double right, double shelf);
    void drawFabricator(const Game&, const Display&);
    void drawPrinter(const Game&, const Display&);
    void drawPause(const Display& ui, const Game& game);
    void drawStick(const Stick&, double x, double y);
    void drawTitle(const Game&, const Display&);
    void drawTour(const Display&);
    void drawJourney(const Display&, double edge);
    void drawPractice(const Display&);
    void wordmark(double x, double y, double s, double phase);
    void option(double x, double y, double w, std::string_view title, std::string_view keyName, bool active,
                bool hover);
    void shadeEdge(double x, double y, double w, double h, Color left, Color right, bool vertical = false);
    void marker(double x, double y, double r, Color c);
    void line(double x, double y, double x2, double y2, double size, Color c);
    void tile(double x, double y, double w, double h, Color c, float u = -1, float v = 0, float su = 0,
              float sv = 0);
    void circle(double x, double y, double r, Color c, double stroke = 1, int sides = 40);
    void diamond(double x, double y, double r, Color c);
    double measure(std::string_view s, double size);
    void text(std::string_view s, double x, double y, double size, Color c, double align = 0);
    void key(const char* s, double x, double y);
    void panel(double x, double y, double w, double h);
    ~Hud();
};
} // namespace tide
