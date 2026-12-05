#pragma once
// Lamps on units and buildings for the time of day (docs/enhanced-graphics.md "Lighting"):
// vehicle headlight cones and red tail lights, harvester work lamps and beacons, navigation lights
// on flyers, building lamps (beacons, lit doors / bays, refinery glow, starport landing lights,
// repair pad lights, base floodlights). Strong at dusk / night, faint at day (SceneLight::lamps).
//
// Render only: rebuilt every frame from the World (read, never written), timed by the effect
// clock (game ticks / 20), so screenshots stay reproducible. Lamps on fully shrouded cells, of
// cloaked units and of dying buildings are left out. A building model's "fx_light*" anchors
// (3D with models; docs/3d-models.md "Anchors") place its lamps; otherwise per-type points on the
// footprint (the original sprites and rendered packs).
//
// 2D draws them itself (pools / cones with the Light blend dst * (1 + c), then the lamps' own
// flares additively); 3D turns the pools / cones into point / spot lights (render3d/lights.hpp)
// and the flares into additive billboards (Renderer3D).

#include "formats/templates.hpp"
#include "render/lighting.hpp"
#include "render/work_lamp.hpp"

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>

struct SDL_Renderer;
struct SDL_Texture;
struct SDL_Vertex;
struct SDL_FRect;

namespace d2k::game {
class World;
}

namespace d2k::render {

struct Camera;
class Effects;
class EffectAnchors;
class DropInSource;

struct Lamp {
    enum Kind : std::uint8_t { Pool, Cone };
    Kind kind = Pool;
    float x = 0, y = 0;        // ground point under the source (world px)
    float z = 0;               // height of the source above the ground
    float reach = 0;           // pool: diameter on the ground; cone: length (world px)
    float dirX = 0, dirY = 1;  // cone: direction on the ground (unit)
    float dirZ = 0;            // cone: the beam's rise per unit of ground distance from the hull's pitch (3D model
                               // lamps: the lamp's forward axis; 0 = level, the usual downward aim is added on top)
    float spread = 0.45f;      // cone: half angle (radians)
    float r = 1, g = 1, b = 1, a = 0;  // colour, a = intensity
    float priority = 1;        // 3D light budget: higher first (with the lamp's screen coverage)
    std::uint32_t id = 0;      // stable while its object lives (object kind / side / index + the lamp's number on it):
                               // 3D fades a lamp in / out when the light budget takes / drops it
    bool air = false;          // a flyer's (or a carried unit's) own lamp: 2D draws it over the flyers drawn again
    // Soft headlight beam (SceneLights::setSoftBeams; docs/enhanced-graphics.md "Headlight beams"): a cone with a smooth
    // falloff over its angle and distance from the lamps (3D: GridLight colour w = 1, plus the light shaft in the air;
    // 2D: the soft cone texture); width = half the spacing of the vehicle's two lamps (world px).
    bool soft = false;
    float width = 0;
};

// The visible lamp itself: a small hot glow at (x, y - z) in 2D, a billboard in 3D.
struct Flare {
    float x = 0, y = 0, z = 0;  // ground point + height
    float size = 4;             // world px
    float r = 1, g = 1, b = 1, a = 0;
    float pull = 14;            // 3D: px the billboard is pulled towards the eye (lamps on a model's surface: less)
    bool air = false;           // on a flyer (see Lamp::air)
};

// Emission strength of a building's glowing surfaces (docs/3d-models.md "Emission": the redesigned models'
// lamps, cyan louvres, lit windows; 3D model_fs, 2D the frames' .glow.png): 0 without lamps (Day + Classic:
// unchanged), about 0.35 by day with Modern lighting, 1.2 at night; off while building up, being sold or
// destroyed, flickering below half health; off without power and flickering dim on low power, except the
// wind traps, whose cores pulse with the energy they make. time: effect seconds.
// dayPulse (3D models): the wind trap's pulse also reads by day - it follows the rhythm of the original's
// working animation (the building's animation counter) and adds up to ~0.5 on its peaks when the lamps
// are low (Day + Modern: 0.2 .. 0.84; night 0.66 .. 1.2); off while the side has no power at all.
// overlayBlink (models.ini `glow = blink`, EffectAnchors::buildingGlowBlink): instead of the steady glow the
// surfaces blink twice per cycle of the original's overlay animation, which the redesigned art does not draw.
float buildingGlow(const game::World& w, const formats::Templates& t, int side, int building, float lamps, double time,
                   bool dayPulse = false, int overlayBlink = 0);

// Star port landing lights (render only): while the CHOAM frigate carries a delivery to side `side`'s primary
// star port `building` (frigate flag 0x100, not leaving), how many of its `lamps` landing lamps are lit: the first
// one as soon as the frigate is inbound, one more each step of its last 14 tiles, all of them blinking (on) while
// it is over the pad (descending, unloading); lastOn: the pulse of the newest lamp on approach. False = none.
struct LandingLights {
    bool active = false;
    int lit = 0;
    float on = 1, lastOn = 1;
};
bool starportLanding(const game::World& w, const formats::Templates& t, int side, int building, double time, int lamps,
                     LandingLights& out);

class SceneLights {
public:
    SceneLights(SDL_Renderer* r, const formats::Templates& t);
    ~SceneLights();
    SceneLights(const SceneLights&) = delete;
    SceneLights& operator=(const SceneLights&) = delete;

    // Rebuilds the lamps. time: effect seconds; view: the ground rectangle to keep lamps for
    // (x0, y0, x1, y1 world px); fx: the Modern effects' eased vehicle facing (nullptr: the model
    // facing); anchors: 3D models' fx_light* points (nullptr: per-type points).
    // redesigned: per building type, non-zero = drawn from a redesigned art (a 3D model, or a 2D frame rendered
    // from one): its lamps are the model's own (fx_light* anchors, emissive surfaces), not the per-type points
    // measured on the original sprites (those floated beside / in front of the new buildings). nullptr = none.
    // redesignedUnits: the same per unit type: a vehicle / flyer drawn from a redesigned art gets only the lamps
    // its model has as fx_light_head* / _tail* / _beacon* / _work* / _port* / _starboard* / _strobe* anchors
    // (3D: the model's; 2D: the rendered pack's models.ini, PackAnchors), none at the original sprite's offsets.
    void update(const game::World& w, const SceneLight& light, double time, const float view[4], bool showShroud,
                const Effects* fx, const EffectAnchors* anchors, const std::vector<std::uint8_t>* redesigned = nullptr,
                const std::vector<std::uint8_t>* redesignedUnits = nullptr);
    // Drop-in build-up (render/building_dropin.hpp): a building dropping in gets its lamps only at
    // the end of its unfold, fading in (nullptr = the build-up rules). Set before update().
    void setDropIn(const DropInSource* s) { dropIn_ = s; }
    // Soft headlight beams (Enhanced 2D and the Reimagined 3D look with Modern effects; off = the older hard-edged warm
    // cones, as 3D Classic keeps them): cool-white beams that start at the lamps and fade smoothly with the distance
    // and the angle, Lamp::soft set on their cones. Set before update().
    void setSoftBeams(bool on) { soft_ = on; }
    bool softBeams() const { return soft_; }
    const std::vector<Lamp>& lamps() const { return lamps_; }
    const std::vector<Flare>& flares() const { return flares_; }
    bool empty() const { return lamps_.empty() && flares_.empty(); }

    // 2D: the pools and cones (Light blend), then the flares (additive), in the view. grade: the
    // time of day's 2D grade the map got (MapRenderer::lightingGrade); the lamps make up for it.
    void setGrade(const float grade[3]) {
        for (int i = 0; i < 3; ++i) boost_[i] = 1.0f / std::max(0.25f, grade[i]);
    }
    // which: All, or only the ground's (buildings, ground units) / the flyers' own lamps (Lamp::air) - 2D draws
    // the flyers again between the two where a ground light lies under them (MapRenderer, "Flyers cover the
    // lights below").
    enum Which { All, Ground, Air };
    void draw2D(const Camera& cam, int viewW, int viewH, Which which = All);
    // The screen rects (view px) the ground's (air = false) or the flyers' lamps draw2D would touch.
    void screenRects2D(const Camera& cam, int viewW, int viewH, bool air, std::vector<SDL_FRect>& out) const;
    // Textures for the 3D billboards: a soft round glow (premultiplied white).
    SDL_Texture* flareTexture() const { return flareTex_; }
    // The 3D light shaft of a soft beam (Renderer3D::addHeadlightBeams): straight-alpha white, v = across the beam (a
    // soft bell, 0 at both edges), u = along it - dust streaks that repeat every half of the texture (u and u + 0.5
    // look the same), so a drifting u offset in [0, 0.5) never shows a seam.
    SDL_Texture* beamTexture() const { return beamTex_; }

private:
    const DropInSource* dropIn_ = nullptr;
    bool air_ = false;  // the object being added flies / is carried (Lamp::air)
    void buildTextures();
    void shadeUnderFlyers(const game::World& w);  // 3D: ground pools under a low flyer moved under its hull
    void addVehicle(const game::World& w, int side, int index, float facing, float lampK, double time);
    void addFlyer(const game::World& w, int side, int index, float lampK, double time);
    // A unit drawn from a redesigned art: its model's fx_light* anchors (nothing without them).
    void addModelUnit(const game::World& w, int side, int index, float facing, float lampK, double time,
                      const EffectAnchors* anchors);
    void addBuilding(const game::World& w, int side, int index, float lampK, double time, const EffectAnchors* anchors,
                     int redesigned, const SceneLight& light);  // redesigned: 1 = art-pack frame, 2 = 3D model, 3 = PS1 disc model (none)
    void pool(float x, float y, float z, float reach, std::uint32_t rgb, float a, float prio = 1);
    void cone(float x, float y, float z, float len, float dx, float dy, float spread, std::uint32_t rgb, float a,
              float prio = 2, float width = 0, float dz = 0);
    void flare(float x, float y, float z, float size, std::uint32_t rgb, float a, float pull = 14);

    SDL_Renderer* r_;
    const formats::Templates& t_;
    SDL_Texture* poolTex_ = nullptr;   // round, premultiplied (Light blend)
    SDL_Texture* coneTex_ = nullptr;   // apex at the left middle, opening to the right
    SDL_Texture* flareTex_ = nullptr;  // hot core + soft halo (additive)
    SDL_Texture* coneSoftTex_ = nullptr;  // soft beam (2D): apex at the left middle, no rim
    SDL_Texture* beamTex_ = nullptr;      // 3D light shaft (beamTexture)
    bool soft_ = false;
    bool lightBlendOk_ = true;
    float boost_[3] = {1, 1, 1};
    std::vector<Lamp> lamps_;
    std::uint32_t curId_ = 0, ord_ = 0;  // Lamp::id of the object being added, its next lamp number
    void beginObject(std::uint32_t id) {
        curId_ = id;
        ord_ = 0;
    }
    std::vector<Flare> flares_;
    std::vector<SDL_Vertex> vPool_, vCone_, vConeAdd_, vFlare_, vConeSoft_, vConeSoftAdd_;
    // Per unit / building type: 0 none, else a kind (scene_lights.cpp).
    std::vector<std::uint8_t> unitKind_, buildingKind_;
    float view_[4] = {};
    bool showShroud_ = true;
    const game::World* world_ = nullptr;
    bool hidden(const game::World& w, float x, float y) const;
    // Work lamps of a harvester through a hold / fade (render/work_lamp.hpp; the game's Harvesting state flips).
    float workLampLevel(int side, int index, bool harvesting, double time);
    std::unordered_map<std::uint32_t, WorkLampHold> workLamps_;
    double workClock_ = 0;
};

}  // namespace d2k::render
