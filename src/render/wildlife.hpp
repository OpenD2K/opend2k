#pragma once
// Wildlife (not original; Settings::wildlife, docs/enhanced-graphics.md "Wildlife", docs/3d-mode.md "Wildlife"): a few
// small desert animals of OpenD2K's own design living on the battlefield, for the Enhanced 2D and 3D looks.
//   - Hopping mice (jerboa-like: big ears, long hind legs, a long tufted tail) on the open sand: they sit up, sniff
//     and look around, hop on their hind legs (crouch, push off, a ballistic arc, a landing squash), notice a unit
//     from a few cells away (standing tall, ears towards it), dart off in long low bounds when it comes within ~2.5
//     cells and dig themselves in (forepaws scrabbling, sand spraying back); new ones dig themselves out elsewhere.
//   - Desert hawks: one or two (by map size) soaring in thermals - banked circles on spread wings with fingered
//     tips, climbing, now and then a few wing beats -, gliding on to the next thermal on half-folded wings, flapping
//     away from fighting; a shadow on the ground. They leave over the map's edge at dusk and return at dawn.
//   - Bats: small groups out of the rock edges at dusk / night, a fast erratic flutter.
//   - Scorpions: by the rocks next to cliffs; an alternating eight-leg walk, the tail curled over the back, claws
//     open; they raise tail and claws at a unit and scuttle into the nearest crack when it comes close.
//
// Render only: never part of the simulation. It reads the World (cell flags, shroud, unit / explosion / bullet
// positions) and never writes it; no World objects, orders or saves; its own RNG (xorshift, seeded per map), never
// the game's. The clock is the session's (real seconds, standing still while the battle is paused: the animals
// keep their own pace at every game speed). Ground animals live only in
// and near the view (spawned on revealed cells as the view needs them, dropped when far outside), so their number
// on screen stays a handful and the cost is the same on any map size; the hawks are global (1 or 2 by map size).
// Nothing is drawn on a shrouded cell (ground animals: only on fully clear cells), under buildings / walls /
// concrete, or (mice) off the open sand.
//
// The animals are smooth meshes built in code every frame from their pose (render/wildlife_mesh.hpp: lofted
// bodies, limbs and tails, shells for ears and wings, feathers; render/wildlife_models.cpp). The 3D renderer draws
// them with the model shaders - sun, sky, shadow map (cast and received), ambient occlusion, the lights of the
// battle (render3d/wildlife3d.cpp); Enhanced 2D rasterises the same meshes into soft-edged sprites with their
// ground shadows (render/wildlife_raster.*, render/wildlife_2d.cpp) - one design for both looks.

#include "render/wildlife_mesh.hpp"

#include <cstdint>
#include <memory>
#include <vector>

struct SDL_Renderer;

namespace d2k::game {
class World;
}

namespace d2k::render {

struct Camera;

class Wildlife {
public:
    enum class Kind : std::uint8_t { Mouse, Hawk, Bat, Scorpion };
    // Ground animals: Emerge (out of the ground / the crack), Idle, Move, Alert (a unit in sight: watching it),
    // Flee, Burrow (into the ground / the crack). Hawks: Idle = soaring a thermal, Move = gliding to the next,
    // Flee = flapping away from fighting, Burrow = leaving over the map's edge for the night, Emerge = coming back.
    // Bats: Emerge = out of the crack, Move = hunting, Burrow = back into it.
    enum class State : std::uint8_t { Emerge, Idle, Move, Alert, Flee, Burrow };
    // A hop of a mouse: Crouch (anticipation), Push (the legs stretch, feet still planted), Air, Land (squash and
    // recovery; a mouse on the run pushes off again out of the squash).
    enum class Hop : std::uint8_t { None, Crouch, Push, Air, Land };
    // Pose channels (Critter::ch), per kind: what the mesh builders read (render/wildlife_models.cpp).
    enum MouseCh {
        kHipX, kHipH, kBodyPitch, kToeX, kToeY, kFootUp, kSquash, kHeadPitch, kHeadYaw, kEarL, kEarR, kEarTurn,
        kTailLift, kTailCurl, kTailSway, kArms, kDig, kTall, kKick, kMouseChannels
    };
    enum HawkCh { kFlapPhase, kFlapAmp, kFold, kTailSpread, kTailTwist, kHawkHeadYaw, kHawkHeadPitch, kTipFlex, kHawkChannels };
    enum BatCh { kBatPhase, kBatAmp, kBatGlide, kBatChannels };
    enum ScorpCh { kGait, kStride, kTailCurlS, kTailSwayS, kClawL, kClawR, kClawRaise, kBodyLift, kScorpChannels };
    struct Critter {
        Kind kind = Kind::Mouse;
        State state = State::Idle;
        Hop hop = Hop::None;
        bool chain = false;       // the next hop follows straight out of the landing
        float x = 0, y = 0;       // ground point (map px)
        float z = 0;              // height above the ground (a hop; a flyer's altitude)
        float heading = 0;        // radians, atan2(dy, dx) on the map
        float pitch = 0, bank = 0;  // flyers: nose up +, right wing down +
        float size = 1;           // this animal's size
        float sink = 0;           // 0 = out .. 1 = under the ground / in the crack (emerging, burrowing); bats: folded away
        float alpha = 1;          // 0 = gone (removed)
        float tx = 0, ty = 0;     // where it is going
        float timer = 0;          // time left in the state
        float pause = 0;          // until the next hop / decision
        float age = 0;            // seconds in the current state
        // Hops (mice): from (fx, fy) to (tx, ty); hopT 0..1 within the phase of hopDur seconds; hopH = the arc's height.
        float hopT = 0, hopDur = 0.1f, hopH = 3, fx = 0, fy = 0, airDur = 0.25f;
        // Flyers: speed (px/s), turn rate (rad/s), the thermal / hunting ground (cx, cy) and its radius, the circling
        // direction (+1 clockwise on the map), the wanted altitude; wing beats: flapT = phase (cycles), beats left.
        float speed = 0, turn = 0, cx = 0, cy = 0, radius = 100, dir = 1, cruiseZ = 110, flapT = 0, beats = 0, vz = 0;
        float vx = 0, vy = 0;     // bats: velocity
        // Attention: the point watched (Alert) and whether there is one.
        float lookX = 0, lookY = 0;
        // Little habits (idle): seconds until the next look-around, ear twitch, blink ...
        float habit[4] = {};
        float ch[24] = {};        // pose channels
        float chv[8] = {};        // velocities of the sprung channels (ears, tail, head)
        float hopDir = 0;         // the way the hop goes: the mouse turns into it as it takes off
        int group = -1;           // bats: their group; mice: how often it has been frightened
        std::uint8_t tag = 0;     // bit 0: the actor of the staging (D2K_WILDLIFE_DEBUG=3); bit 1: its burrow is marked
        std::uint32_t seed = 0;   // this animal for good: its identity (sprite caches), its markings, its rhythms
        std::uint32_t rng = 1;    // the state of its own little random numbers (habits)
    };
    // Sand in the air: grains thrown by digging paws and landing feet, soft dust puffs.
    struct Grain {
        float x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0;  // map px, z = height
        float age = 0, life = 0.5f, size = 0.4f;
        float tone = 1;         // brightness: sand dug up from below is darker than the bleached surface
        std::uint8_t puff = 0;  // 1 = a soft dust puff (drifts, grows), 0 = a grain (falls)
        std::uint8_t rock = 0;  // grey rock dust instead of sand
    };
    // Marks left on the ground for a while: a burrow (dark mouth, a low mound of thrown sand), hop prints.
    struct Mark {
        float x = 0, y = 0, heading = 0, age = 0, life = 20, size = 1;
        std::uint8_t kind = 0;  // 0 burrow (it grows as the mouse digs), 1 a pair of hind foot prints
    };

    // Once per frame (before drawing). seconds: the animals' clock (a smaller value = a load / restart: starts
    // over). view: the map rectangle the view sees (x0, y0, x1, y1; map px). night: 0 day .. 1 night (the time of
    // day's lamp strength, render::SceneLight::lamps). shroud: honour the local player's shroud.
    void update(const game::World& w, double seconds, const float view[4], float night, bool shroud);
    void reset();

    // Drawn now? (on the map, its cell revealed - ground animals: fully clear -, not gone).
    bool visible(const game::World& w, const Critter& c) const;
    // The ground point (a flyer's shadow, a puff) is revealed (or the shroud is off).
    bool groundVisible(const game::World& w, float x, float y, bool clearOnly) const;
    const std::vector<Critter>& critters() const { return c_; }
    const std::vector<Grain>& grains() const { return grains_; }
    const std::vector<Mark>& marks() const { return marks_; }
    float night() const { return night_; }
    double clock() const { return clock_; }  // the `seconds` of the last update()

    // The animal's posed mesh (appended to out) around its ground point: x east, y up, z south (world px). A flyer's
    // mesh is built round its own centre (the caller lifts it by Critter::z); a mouse's hop height is in the mesh.
    // detail: 1 = the full mesh, lower = fewer segments (small on screen).
    static void pose(const Critter& c, WildMesh& out, float detail = 1.0f);
    static bool flyer(Kind k) { return k == Kind::Hawk || k == Kind::Bat; }
    // The size it is drawn at (its own size x its kind's), and its reach from its ground point (world px): culling.
    static float scale(const Critter& c);
    static float reach(const Critter& c);
    // Ground animals: the half size (world px) of the soft contact shadow under them.
    static float blobRadius(const Critter& c);

    // The animation alone, without a World (the sheet tool; update() uses the same): a mouse's hop from where it
    // stands to (tx, ty), the motion of a hop in progress, and the pose channels following the animal's state.
    static void beginHop(Critter& c, float tx, float ty, float height, float airSeconds, bool chained);
    static bool stepHop(Critter& c, float dt);  // true while hopping
    static void animate(Critter& c, float dt, float time);
    // A critter of a kind at rest (its channels settled): spawning, the sheet tool.
    static Critter make(Kind k, std::uint32_t seed);

private:
    std::uint32_t rnd();
    float frand() { return float(rnd() & 0xFFFFFF) / float(0x1000000); }  // [0, 1)
    float frand(float a, float b) { return a + (b - a) * frand(); }
    bool openSand(const game::World& w, int cx, int cy) const;
    bool rockEdge(const game::World& w, int cx, int cy, int* crackX = nullptr, int* crackY = nullptr) const;
    bool clearCell(const game::World& w, int cx, int cy) const;
    bool blocked(const game::World& w, int cx, int cy) const;  // building / wall / concrete / worm / off the map
    float nearestThreat(float x, float y, float& tx, float& ty) const;
    void gatherThreats(const game::World& w);
    void spawn(const game::World& w, bool fill);
    void updateMouse(const game::World& w, Critter& c, float dt);
    void updateScorpion(const game::World& w, Critter& c, float dt);
    void updateHawk(const game::World& w, Critter& c, float dt);
    void updateBat(const game::World& w, Critter& c, float dt);
    bool hopTowards(const game::World& w, Critter& c, float dir, float len, float height, float air, bool chained);
    void addPuff(float x, float y, float z, float size, bool rock);
    void spray(const Critter& c, float back, int n, float power, bool rock);
    void addMark(float x, float y, float heading, float size, int kind, float life);
    bool inView(float x, float y, float margin) const;
    void pickThermal(const game::World& w, Critter& c, float awayX, float awayY, bool away);

    std::vector<Critter> c_;
    std::vector<Grain> grains_;
    std::vector<Mark> marks_;
    struct Pt { float x, y; };
    std::vector<Pt> threats_;  // units + blasts in and near the view (mice, scorpions)
    std::vector<Pt> combat_;   // blasts + shots on the whole map (hawks)
    std::uint32_t rng_ = 1;
    double clock_ = -1;
    float view_[4] = {0, 0, 0, 0};
    float night_ = 0;
    bool shroud_ = true;
    bool fill_ = true;          // populate the view at once (a new map, a jump of the view)
    float spawnTimer_ = 0;
    int mapW_ = 0, mapH_ = 0;
    int nextGroup_ = 0;
    float time_ = 0;            // seconds since the start
    float showT_ = 0;           // staging: seconds the actor has been on
    int debug_ = 0;             // D2K_WILDLIFE_DEBUG: 1 a crowd near the view's centre, 2 the mice in a ring round it,
                                // 3 one of each kind posed at the centre (close-ups)
};

class WildRaster;

// Enhanced 2D: the animals as sprites rasterised from their meshes every frame (render/wildlife_raster.hpp) into one
// streaming texture, drawn with the map's screen mapping (MapRenderer: x * zoom - round(cam.x * zoom)).
// pass 0 = on the ground (marks, the flyers' shadows, mice and scorpions with their own shadows, the sand in the
// air; before the objects); pass 1 = in the air (hawks, bats; after the flyers, before the time of day's grade,
// which lights them). sun: towards the sun (x east, y up, z south), for the shading and the shadows.
class WildlifeSprites {
public:
    explicit WildlifeSprites(SDL_Renderer* r);
    ~WildlifeSprites();
    WildlifeSprites(const WildlifeSprites&) = delete;
    WildlifeSprites& operator=(const WildlifeSprites&) = delete;
    void draw(const Wildlife& wl, const game::World& w, const Camera& cam, int viewW, int viewH, int pass, const float sun[3],
              float spec = 1.0f);

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

}  // namespace d2k::render
