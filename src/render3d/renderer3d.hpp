#pragma once
// The "3D" graphics mode, stage 1: a 2.5D battlefield (docs/3d-mode.md).
//
// Terrain: a lit heightfield mesh (render3d/terrain.hpp) textured top-down with the ORIGINAL
// tiles (the session's TileAtlas, i.e. the upscaled tiles or an art pack's, copied into a
// mip-mapped texture array; a per-cell tile-index texture follows spice / concrete / damage
// changes). Objects: the existing DATA.R16 sprite frames (SpriteCache, house colours, HQ / art
// pack) as camera-facing billboards standing on the terrain (units, turrets, flyers, bullets,
// explosions; the facing frame is chosen relative to the camera yaw) and ground-aligned decals
// (buildings on their footprint, crates, craters, unit shadows, flyer / projectile silhouettes,
// selection rings). Shroud: the soft shroud mask darkens terrain and objects.
//
// Rendering: SDL_gpu on the GPU renderer's own device (render3d/gpu.hpp), into an offscreen
// texture (4x MSAA where supported) that is drawn into the session's view with SDL_RenderTexture;
// the Enhanced UI is drawn on top by the session as usual. Render-only: the World is read, never
// changed (the session applies / restores the motion interpolation around render()).

#include "formats/bintables.hpp"
#include "formats/templates.hpp"
#include "render/barracks_exit.hpp"
#include "render/control_groups.hpp"
#include "render/crater_decals.hpp"
#include "render/flyer_fade.hpp"
#include "render/effect_anchors.hpp"
#include "render/scene_lights.hpp"
#include "render/storm_gusts.hpp"
#include "render/storm_lightning.hpp"
#include "render/wildlife.hpp"
#include "render3d/camera3d.hpp"
#include "render3d/factory_floor.hpp"
#include "render3d/flyer_ghosts.hpp"
#include "render3d/cinematic_fx.hpp"
#include "render3d/shroud_haze3d.hpp"
#include "render3d/ssao.hpp"
#include "render3d/sandworm_mesh.hpp"
#include "render3d/sandworm_fx.hpp"
#include "render3d/ground_cache.hpp"
#include "render3d/ground_clutter.hpp"
#include "render3d/light_buffer.hpp"
#include "render3d/lights.hpp"
#include "render3d/model_levels.hpp"
#include "render3d/surround.hpp"
#include "render3d/terrain.hpp"
#include "render3d/terrain_cache.hpp"
#include "render3d/terrain_v2.hpp"
#include "render3d/track_marks.hpp"
#include "render3d/wrecks.hpp"

#include <SDL3/SDL.h>

#include <cmath>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace d2k::game {
class World;
struct Unit;
struct Building;
}  // namespace d2k::game

namespace d2k::render {
class SpriteCache;
class TileAtlas;
class SoftShroud;
class Effects;
class Bloom;
class Hdr;
class UiSkin;
class VehicleMotion;
class SmoothDrive;
class Wildlife;
struct SceneLight;
struct Sprite;
}  // namespace d2k::render

namespace d2k::render::decor {
class Layer;
}

namespace d2k::render3d {

// Hook for real 3D models (src/render3d/models*, another module): when set, objects whose type
// has a model are left to it (Renderer3D skips their billboards / shadows) and, once the hook
// says models are in use, the camera may turn (yaw). Without it every object is a sprite and the
// camera is locked to the original north-up view (the pre-rendered sprites show one view only).
// What the model pass gets each frame (render3d/models.*): the world, the terrain, the camera,
// lighting / fog / shroud as the terrain uses them, and the render targets' formats.
struct ModelFrame {
    // The top-down model pass has a flat map rectangle instead of a
    // perspective camera. Its display list is still ordered by MapRenderer.
    struct MapView { float left = 0, top = 0, right = 0, bottom = 0, zoom = 0; };
    MapView mapView;
    const game::World* world = nullptr;
    const Terrain* terrain = nullptr;
    const Camera3D* camera = nullptr;
    // Stereo (rodion-dolin, GitHub #75 review): the draws are collected and sorted once per frame with the centre camera,
    // their horizontal screen margin widened by cullMarginX view px (Renderer3D's cullMarginPx_: the eyes' parallax), so
    // the one list holds every model either eye may see; each eye's pass (viewCull: camera = that eye) then skips the
    // draws outside its own view. Mono: 0 / false - the same draws as before.
    float cullMarginX = 0;
    bool viewCull = false;
    Mat4 viewProj;
    Vec3 eye, sun;
    float ambient = 0.62f, diffuse = 0.55f;
    float fogColor[3] = {}, fogStart = 0, fogEnd = 0;
    SDL_GPUTexture* shroud = nullptr;  // soft shroud mask (alpha = darkness), or a clear 1x1
    SDL_GPUSampler* linearClamp = nullptr;
    bool shroudOn = true;
    // The same mask on the CPU (nullptr = none): a flyer fades in / out at the edge of the shroud by the
    // darkness under its ground point (ModelRenderer::collect).
    const render::SoftShroud* shroudField = nullptr;
    bool stormBeyond = false;           // the Sandstorm covers the world beyond the map: flyers there fade into it (flyerFadeBeyond)
    const sandworm::Sequence* breaches = nullptr;  // swallowed units at their animated poses
    const FlyerGhosts* ghosts = nullptr;  // render-only ghost flyers: the simulation removed them, they fly on
    const render::FlyerFade* flyerFade = nullptr;  // large maps: flights fading in / out, and their ghosts (render/flyer_fade.hpp)
    float mapW = 0, mapH = 0;           // world pixels
    int playerSide = 0;
    SDL_GPUTextureFormat colorFormat = SDL_GPU_TEXTUREFORMAT_INVALID, depthFormat = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUSampleCount samples = SDL_GPU_SAMPLECOUNT_1;
    int aniso = 1;  // anisotropic filtering of the model textures (1 = off)
    // Sun shadow map (docs/3d-mode.md "Sun shadows"): always bound (a depth texture); shadow[0] says
    // whether it is in use this frame; shadow = (on, texel size in uv, diffuse kept in full
    // shadow, depth bias). Depth pass format: shadowFormat (no colour target, 1 sample).
    Mat4 lightViewProj;
    SDL_GPUTexture* shadowMap = nullptr;
    SDL_GPUSampler* shadowSampler = nullptr;
    SDL_GPUTextureFormat shadowFormat = SDL_GPU_TEXTUREFORMAT_INVALID;
    float shadow[4] = {};
    // drawShadowDepth only: skip models standing outside this world rectangle (x0, z0, x1, z1; x0 > x1 = off) -
    // the cinematic particles' half-resolution depth needs the models round the smoke only.
    float depthCull[4] = {1, 1, 0, 0};
    // Screen-space ambient occlusion (render3d/ssao.*; nullptr = none: PointLightsU::ssao is then 0 too).
    SDL_GPUTexture* ssao = nullptr;
    SDL_GPUSampler* ssaoSampler = nullptr;
    // drawShadowDepth only: the shadow map's depth bias (false: exact depth, e.g. seen from the camera).
    bool depthBias = true;
    // Dynamic lights (render3d/lights.hpp): fragment uniform buffer 1 of model_fs (nullptr = none) and the
    // light grid, fragment storage buffer 0 (nullptr = a stand-in; no lights are read then).
    const PointLightsU* lights = nullptr;
    SDL_GPUBuffer* lightGrid = nullptr;
    // Emission of the models' glowing surfaces (docs/3d-models.md "Emission"): the time of day's lamp
    // strength (render::SceneLight::lamps; 0 = none, Day + Classic) and the effect clock (s) for pulses.
    float lamps = 0;
    double time = 0;
    // Levels of detail (render3d/model_levels.hpp): real pixels per view pixel (the 3D resolution), and the shadow map's texels per
    // world pixel (0 = no shadow map).
    float pixelScale = 1, shadowScale = 0;
    // Building life (docs/3d-mode.md "Building life"; Reimagined + Modern effects): spinning parts by node name,
    // the idle turrets' scan. frameDt = real seconds since the last frame (frozen while the game is paused).
    bool buildingLife = false;
    bool paused = false;
    std::vector<factory::Weld>* welds = nullptr;
    float frameDt = 0;
};

// A World::crates() record drawn as the crate model: the pick-up crates (type 0..6, art images 0..3), not the spice
// blooms (type 7..10, images 4..7), which stay sprites / Modern effects.
inline bool crateHasModel(int type, int image) { return type < 7 && image < 4; }

class ModelHook {
public:
    virtual ~ModelHook() = default;
    virtual bool active() const = 0;                  // models are drawn (Settings: not "Sprites")
    // The PS1 disc's models (docs/3d-models.md "The PS1 models"): made for one fixed camera, so the yaw stays
    // at its default (tilt and zoom still work), and the types without a model are billboards of the
    // ORIGINAL sprites (the player's own data), not the redesigned art pack's frames.
    virtual bool fixedYaw() const { return false; }
    virtual bool originalFallback() const { return false; }
    virtual bool hasUnitModel(int unitType) const = 0;
    // Keep the ground ring and HUD over the same walk as the rig.
    virtual render::BarracksOffset barracksOffset(const game::World&, const game::Unit&) const { return {}; }
    virtual bool hasBuildingModel(int buildingType) const = 0;
    // The type has a model that is not on the GPU yet (it is read in the background): drawn as its billboard until then,
    // as the original sprite when the art pack has no frame for it.
    virtual bool modelComing(bool /*building*/, int /*type*/) const { return false; }
    // 0 = the type's own model; 1 = a house override drawn for this building instead (an Emperor-owned barracks:
    // EMPEROR_BARRACKS, docs/3d-models.md "Emperor barracks") - per-type caches (life anchors) key on it too.
    virtual int buildingModelVariant(const game::Building& /*b*/) const { return 0; }
    // The pick-up crate model (assets/models/prop/CRATE.glb; docs/3d-models.md "Crates"): crates (not blooms:
    // crateHasModel) are drawn by the model pass instead of the sprite decal.
    virtual bool hasCrateModel() const { return false; }
    // Height of the model's top above its ground point (world px), < 0 = no model: overlays
    // (health bars) go above it.
    virtual float unitModelHeight(int /*unitType*/) const { return -1; }
    // Same carried model and pose for the draw and its lamps. Never query a
    // possibly recycled unit slot for a vehicle in a worm's mouth.
    struct CarriedHull {
        Mat4 body, turret;
        Vec3 centre;
        float ground = 0, crush = 0;
    };
    virtual bool carriedHull(const Terrain&, const sandworm::Strike&, CarriedHull&, std::vector<render::LampMount>*) const {
        return false;
    }
    virtual float buildingModelHeight(int /*buildingType*/) const { return -1; }
    // Extra ground height at world point (wx, wy) from the deck of a building model standing there
    // (a refinery's dock pad, a repair pad): units on it stand on top of it, not inside. 0 = none.
    virtual float groundOffset(const game::World& /*w*/, float /*wx*/, float /*wy*/) const { return 0; }
    // Extra pull towards the eye (world px) for a unit billboard at (wx, wy) on a walkable cell of
    // a building model (its front row): drawn over that model's parts there, as the 2D game draws
    // units over the building sprite (docs/3d-models.md "Walkable cells"). 0 = none.
    virtual float walkableBias(const game::World& /*w*/, float /*wx*/, float /*wy*/) const { return 0; }
    // Named anchor points of the object's model in world space (x east, y = absolute height, z
    // south) with their size, the anchors whose name starts with `prefix` in name order
    // (docs/3d-models.md "Anchors"); false = no model / no such anchor.
    struct AnchorWorld {
        Vec3 pos;
        float size = 1;
        Vec3 fwd{};  // the model's forward axis (-z) through the same matrix (world; unit), 0 = unknown
    };
    virtual bool buildingAnchors(const game::World& /*w*/, const Terrain& /*terr*/, int /*side*/, int /*building*/,
                                 std::string_view /*prefix*/, std::vector<AnchorWorld>& /*out*/) const {
        return false;
    }
    virtual bool unitAnchors(const game::World& /*w*/, const Terrain& /*terr*/, int /*side*/, int /*unit*/,
                             std::string_view /*prefix*/, std::vector<AnchorWorld>& /*out*/) const {
        return false;
    }
    // The model's top surface near ground point (gx, gy) (render::EffectAnchors::buildingSurface):
    // moves (gx, gy) onto it, top = its absolute height (world y). False = no model there.
    virtual bool buildingSurface(const game::World& /*w*/, const Terrain& /*terr*/, int /*side*/, int /*building*/,
                                 float& /*gx*/, float& /*gy*/, float& /*top*/) const {
        return false;
    }
    // Picking (docs/3d-mode.md "Picking"): the ray parameter t (origin + t * dir, dir normalised)
    // where the ray first meets the object's model as drawn this frame (buildings: its triangles,
    // units: the model's box), < 0 = missed / no model.
    virtual float rayBuilding(const game::World& /*w*/, const Terrain& /*terr*/, int /*side*/, int /*building*/,
                              const Vec3& /*o*/, const Vec3& /*d*/) const {
        return -1;
    }
    virtual float rayUnit(const game::World& /*w*/, const Terrain& /*terr*/, int /*side*/, int /*unit*/,
                          const Vec3& /*o*/, const Vec3& /*d*/) const {
        return -1;
    }
    // models.ini glow = blink of the building type's model (render::EffectAnchors::buildingGlowBlink).
    virtual int buildingGlowBlink(int /*buildingType*/) const { return 0; }
    // Track marks (render3d/track_marks.hpp): the track / tyre bands of the unit type's model, from its
    // running gear. False = no model or no running gear found (the renderer falls back to its table).
    virtual bool unitTrackContact(int /*unitType*/, TrackContact& /*out*/) const { return false; }
    // "Vehicle animation: Modern" (render/vehicle_motion.hpp): the hull poses the unit models are
    // drawn (and their anchors placed) with this frame; nullptr = rigid.
    virtual void setVehicleMotion(const render::VehicleMotion* /*vm*/) {}
    // Modern effects (nullptr = Classic): the eased facings of ground vehicles (Effects::unitVisual)
    // the unit models are turned by, as the 2D sprites, headlights and muzzles are.
    virtual void setEffects(const render::Effects* /*fx*/) {}
    // Smooth driving (render/smooth_drive.hpp; nullptr = off): the drawn facings and the distance
    // driven (wheel nodes spin with it).
    virtual void setSmoothDrive(const render::SmoothDrive* /*d*/) {}
    // Smooth motion (render/motion.hpp): the time since the last tick in ticks (0..1; 0 = the tick's own state),
    // so the infantry's frame-map poses advance between the ticks as their positions do.
    virtual void setTickPhase(float /*phase*/) {}
    // Vehicle wrecks (render3d/wrecks.hpp; nullptr = off): the hulks of destroyed vehicles, drawn with their
    // own models; a dying unit a hulk was made of gives it its drawn pose and is not drawn itself.
    virtual void setWrecks(Wrecks* /*w*/) {}
    // Decoration props (render/decor_props.hpp): the map's props with a model, drawn with the objects.
    virtual void setDecor(const render::decor::Layer* /*layer*/) {}
    virtual void setLevelDetail(float /*k*/) {}  // models.hpp
    // Before the render pass (uploads, own copy pass on `cmd`), then inside it right after the
    // terrain (opaque, depth-writing meshes; the billboards follow). draw returns its draw calls.
    virtual void prepare(SDL_GPUDevice* /*dev*/, SDL_GPUCommandBuffer* /*cmd*/, const ModelFrame& /*f*/) {}
    virtual int draw(SDL_GPURenderPass* /*pass*/, SDL_GPUCommandBuffer* /*cmd*/, const ModelFrame& /*f*/) { return 0; }
    // Inside the sun shadow map's depth pass (after prepare): the meshes as casters.
    virtual int drawShadowDepth(SDL_GPURenderPass* /*pass*/, SDL_GPUCommandBuffer* /*cmd*/, const ModelFrame& /*f*/) {
        return 0;
    }
};

class Wildlife3D;

class Renderer3D final : public render::EffectAnchors {
public:
    // Quality (Settings::msaa / aniso / hdr; docs/enhanced-graphics.md "Quality"), fixed for the
    // renderer's life (the pipelines depend on it: the session recreates the renderer on a change).
    // msaa 1/2/4 (lowered to what the device supports), aniso 1 = off .. 16 (terrain tiles, the
    // designed materials, model textures), hdr = a half-float scene target (values above 1 kept;
    // drawn through render::Hdr's tone map, set with setHdr).
    struct Quality {
        int msaa = 4;
        int aniso = 16;
        bool hdr = false;
        bool operator==(const Quality&) const = default;
    };
    // nullptr (with a log line) when `r` is not the SDL GPU renderer or the pipelines fail.
    static std::unique_ptr<Renderer3D> create(SDL_Renderer* r, render::SpriteCache& sprites,
                                              const formats::Templates& templates, const Quality& quality);
    const Quality& quality() const { return quality_; }
    bool hdrScene() const { return colorFormat_ == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT; }
    ~Renderer3D() override;
    Renderer3D(const Renderer3D&) = delete;
    Renderer3D& operator=(const Renderer3D&) = delete;

    void setAtlas(render::TileAtlas& atlas);
    // Decoration props (render/decor_props.hpp; docs/decoration-props.md): the map's props with a model (nullptr =
    // none). A change rebuilds the terrain (no boulders / clutter under a prop); the models draw them.
    void setDecor(const render::decor::Layer* layer);
    // Terrain only, without camera-dependent lighting, objects or effects.
    SDL_Texture* radarTerrain() const { return radarDirty_ ? nullptr : radarSdl_; }
    std::uint64_t radarRevision() const { return radarRevision_; }

    struct Options {
        bool showShroud = true;
        bool detailedRadar = false;
        bool shroudFade = false;  // Shroud = Soft: newly revealed cells fade in (render::SoftShroud::setFrame)
        int playerSide = 0;
        int healthBars = 3;  // Settings::healthBars: 0 selected, 1 damaged buildings, 2 + damaged units, 3 always, 4 + hover
        // Mode 4 ("Selected + hover"): the object under the pointer (side, pool index; -1 = none).
        int hoverUnitSide = -1, hoverUnit = -1, hoverBuildingSide = -1, hoverBuilding = -1;
        int groupNumbers = 0;  // Settings::groupNumbers: 0 off, 1 selected units, 2 always (own units)
        // 0.0.7 map drawing (Settings::unitSilhouettes ... softMapEdge; docs/enhanced-graphics.md "Map readability"):
        // own unit models seen through what hides them (ModelRenderer::setSilhouettes), bold selection marks (outlined
        // bars, a wider ring), a ring under every visible soldier, a sandworm's health bar, a dark fade over the map's
        // outermost cells (without the world beyond the map).
        bool unitSilhouettes = false, boldSelection = false, infantryHalo = false, wormHealthBar = false, softMapEdge = false;
        const formats::HouseColours* colours = nullptr;  // the house colour rows (the soldiers' rings)
        const render::FlyerFade* flyerFade = nullptr;  // large maps: flights fading in / out (render/flyer_fade.hpp)
        render::UiSkin* badgeSkin = nullptr;  // control-group digits and the primary factory pin
        const render::ControlGroups* groups = nullptr;  // the local player's control groups (nullptr = Unit::groupId)
        // Settings::infantryScale (ROADMAP 0.0.4 "Infantry size"; render only): infantry billboards, their shadows,
        // selection rings, health bars and the radius picking this much bigger, about the feet (the infantry
        // models: ModelRenderer::setInfantryScale).
        float infantryScale = 1;
        // Settings::infantry3d = Sprites (GitHub issue #6; render only): infantry are billboards of the ORIGINAL
        // sprites (setOriginalSprites) whatever the models say, as with the PS1 models (ModelRenderer::
        // setInfantrySprites keeps the models off them).
        bool infantrySprites = false;
        bool snapCamera = false;  // jump to the wanted pose (first frame, screenshots, loads)
        // Modern effects (Settings::effects = Modern; nullptr = Classic): particles, lights,
        // tread marks in world space; shake is added to the look-at point.
        const render::Effects* effects = nullptr;
        // The modern craters (render/crater_decals.hpp) for the designed terrain, any effects setting (nullptr: the
        // original crater sprites).
        const render::CraterDecals* craters = nullptr;
        float shakeX = 0, shakeY = 0;
        // Settings "3D terrain": false = the original tiles on the heightfield, true = the designed
        // terrain (render3d/terrain_v2.*; falls back to the tiles when its assets are missing).
        bool designedTerrain = false;
        // With designedTerrain: "Designed (faithful)" - laid out after the original tiles
        // (docs/3d-mode.md "Terrain v3").
        bool faithfulTerrain = false;
        // Settings "Sun shadows": a real shadow map (terrain, rocks and models cast; everything
        // receives); false = the baked heightfield shadows of stage 1.
        bool shadowMap = true;
        // Settings "Reimagined (experimental)" (docs/3d-mode.md "Reimagined"): with the faithful terrain taller
        // cliffs, a lower sun, procedural terrain detail; with Modern effects the cinematic particles
        // (render3d/cinematic_fx.*).
        bool reimagined = false;
        // Modern particles, pose-driven gun flashes and workshop rigs also
        // work over Classic terrain with the updated OpenD2K model pack.
        bool modelEffects = false;
        // Settings "Ground detail" (docs/3d-mode.md "Ground clutter"; Reimagined only): 0 off, 1 low (half the
        // pieces), 2 high - the Reimagined ground clutter (render3d/ground_clutter.*).
        int groundDetail = 2;
        // Settings "Dust haze" (docs/3d-mode.md "Dust haze"; Reimagined only): drifting airborne dust veils that dim
        // and warm the light on the terrain, models and billboards (shaders: dustHaze, PointLightsU::haze).
        bool dustHaze = true;
        // Settings "Ground dust" (docs/3d-mode.md "Vehicle dust trails", "Placement dust ring"; Reimagined + Modern
        // effects): the cinematic particles' dust behind moving ground vehicles and round newly placed buildings.
        bool groundDust = true;
        // Settings "Aerial haze" (docs/3d-mode.md "Aerial haze"; Reimagined only): the far part of a tilted view fades
        // towards a warm desert-sky haze (by view distance; capped), and a gentle bloom on the brightest sand.
        bool aerialHaze = true;
        // Settings "Sand drift" (docs/3d-mode.md "Sand drift"; Reimagined terrain only): soft wind-driven sand
        // streamers skimming low over the open sand in passing gusts (terrain3_fs sandDrift, PointLightsU::drift).
        bool sandDrift = true;
        // Settings "Shroud look: Sandstorm" (docs/3d-mode.md "Sandstorm shroud"; render3d/shroud_haze3d.*): the unexplored
        // ground under an opaque drifting dust haze instead of black (minimap / radar keep the black shroud).
        bool sandstormShroud = false;
        // Settings "Storm lightning" (render/storm_lightning.hpp): rare soft flashes deep inside that storm.
        bool stormLightning = true;
        // Settings "World beyond the map" (docs/3d-mode.md; Reimagined only): a decorative landscape around the
        // battlefield instead of the black void (render3d/surround.*).
        bool mapSurroundings = true;
        bool mapSurroundingsFull = false;  // the whole landscape (else a band that fades to dark)
        // Settings "Realistic grade" (docs/3d-mode.md; Reimagined terrain only): the natural colour grade - calmer
        // ground palette, rust spice, darker models with sand dust, the filmic grade of the picture, ground
        // occlusion round buildings and under vehicles. D2K_GRADE_OFF=1 switches it off.
        bool naturalGrade = true;
        // Settings "Photo terrain" (docs/3d-mode.md "Photo terrain"; Reimagined terrain only): real photographed
        // ground (the photo terrain pack's CC0 scans) instead of the procedural detail; without the pack the
        // procedural look stays. D2K_PHOTO_OFF=1 switches it off.
        bool photoTerrain = true;
        // The Reimagined ground from tiles baked round the camera (docs/3d-mode.md "Ground cache"): the same picture, faster.
        // D2K_GROUND_CACHE=0 / 1 wins.
        bool groundCache = true;
        // Phones, tablets and TV boxes: ground whose tiles are not ready is soft for a moment instead of drawn the slow way.
        // D2K_GROUND_SOFT=0 / 1 wins.
        bool groundSoft = false;
        float modelDetail = 1.0f;  // ModelRenderer::setLevelDetail
        int shadowSize = 4096;     // texels of the sun's shadow map
        // Settings "Ambient occlusion" (docs/3d-mode.md "Ambient occlusion"; Reimagined terrain only): screen-space
        // ambient occlusion on the sky light of terrain, rocks and models. D2K_SSAO_OFF=1 switches it off.
        bool ambientOcclusion = true;
        // Reimagined + Modern effects + 3D models (docs/3d-mode.md "Vehicle wrecks"; Settings::vehicleWrecks): a
        // destroyed ground vehicle's model stays for a few seconds as a burning hulk (render only).
        bool vehicleWrecks = true;
        bool epicSandworm = true;
        bool paused = false;
        // Building placement: Drop-in with models (the landing raises its own dust: no placement ring).
        bool dropInPlacement = false;
        // Wildlife (Settings::wildlife; render/wildlife.hpp; nullptr = none): the animals as lit, shadow-casting
        // meshes (render3d/wildlife3d.hpp), their burrows, prints and thrown sand (Renderer3D::addWildlife).
        const render::Wildlife* wildlife = nullptr;
        // Time of day / Modern lighting (render/lighting.hpp; nullptr = the old light): the sun's
        // direction and colour, the sky, the haze; lamps (render/scene_lights.*: spot / point
        // lights + flare billboards); bloom over the picture (render/bloom.*).
        const render::SceneLight* light = nullptr;
        const render::SceneLights* lamps = nullptr;
        // Building sprites from a rendered art pack (no models): its fx_weld anchors in 2D art
        // coordinates (render/weld_fx.hpp PackAnchors) - weld flashes instead of the original overlay.
        const render::EffectAnchors* packAnchors = nullptr;
        render::Bloom* bloom = nullptr;
        render::Hdr* hdr = nullptr;  // the tone map of an HDR scene (Quality::hdr; render/hdr.*)
        // "Realistic grade" without an HDR scene: the same shader grades the 8-bit picture (render/hdr.hpp Grade;
        // nullptr = no GPU renderer shader: the picture is then drawn ungraded).
        render::Hdr* gradePass = nullptr;
        // 3D resolution (docs/3d-mode.md "Performance"): the 3D pass renders at this fraction of the
        // view's pixels per axis (0.25..1) and is scaled up (linear) into the view; the UI and the
        // overlays stay at the full resolution.
        float renderScale = 1.0f;
        // The largest renderScale expected for this view (the targets are allocated at it; a smaller
        // renderScale draws into their top-left part, so a dynamic scale never reallocates them).
        float renderScaleMax = 1.0f;
        // "3D upscale: Sharp" (Settings::upscale3d; render3d/upscale_mode.hpp): nearest pixels when the view is a whole
        // multiple of the rendered picture (50 %), else linear as with Smooth.
        bool sharpUpscale = false;
        // Stereo (the views drawView will be given: Camera3D::stereoEye with these): what prepareFrame culls to the
        // centre camera keeps the parallax margin of both eyes (stereoSeparation 0: none, mono).
        float stereoSeparation = 0, stereoConvergence = 1;
    };
    // Draws the battlefield into (0, 0, viewW, viewH) of the current render target: prepareFrame + drawView.
    void render(const game::World& w, const CameraPose& want, int viewW, int viewH, float dt, const Options& o);
    // The two halves of render(), for drawing more than one view of a frame (stereo). prepareFrame: everything that
    // steps with the frame time or is the frame's own state, once per drawn frame - the terrain, the camera's easing
    // (the centre camera), the collected objects and their sorted vertices, the particles, wrecks, flyers, the
    // shroud's fade, the models' clocks, the lights (picked and faded with the centre camera), the storm's clock,
    // lightning, gusts and its eased mask - the frame's uploads and the sun shadow map (one per frame: the same
    // shadows in every view); with the centre camera: the culled rocks / clutter / models, the sprites' vertices,
    // the particles' and the lights' picks. False: nothing to draw (no targets / GPU).
    // drawView: the passes seen from the camera - the view's depth pre-passes (ambient occlusion, the storm), the
    // scene, the particles' half-size pass, the storm, the submit and the picture into (0, 0, viewW, viewH) of the
    // current render target with its tone map / bloom / grade / refraction / sun glare. Any number of views of one
    // prepared frame: `view` = the camera (nullptr: the centre camera; a stereo eye: camera().stereoEye(...), the
    // same viewport), `slot` = the scene target (0 or 1) - the SDL_Renderer reads it only when it submits (present),
    // so two views of a frame that are both shown take one slot each (a slot drawn again in the same frame first waits
    // for the renderer: correct, but a stall). The first view records into prepareFrame's command buffer.
    bool prepareFrame(const game::World& w, const CameraPose& want, int viewW, int viewH, float dt, const Options& o);
    void drawView(const game::World& w, const Options& o, const Camera3D* view = nullptr, int slot = 0);
    // The camera that worldToScreen / fillGroundRect / drawOverlays project with (the view being drawn): the centre
    // camera, or a view's camera for the lifetime of a ViewScope (the overlays of an eye). Picking, screenToGround,
    // outsidePoint and camera() always use the centre camera.
    class ViewScope {
    public:
        ViewScope(Renderer3D& r, const Camera3D& view) : r_(r), prev_(r.rcam_) { r.rcam_ = &view; }
        ~ViewScope() { r_.rcam_ = prev_; }
        ViewScope(const ViewScope&) = delete;
        ViewScope& operator=(const ViewScope&) = delete;
    private:
        Renderer3D& r_;
        const Camera3D* prev_;
    };
    const Camera3D& viewCamera() const { return *rcam_; }
    // Health bars of the frame just rendered (SDL_Renderer, over the 3D picture; with the view camera).
    void drawOverlays(const game::World& w, const Options& o);

    // Picking with the camera of the last render(): view pixel -> world pixel on the terrain.
    // pick() snaps to a unit drawn under the cursor (its position), else the terrain point.
    bool screenToGround(float sx, float sy, float& wx, float& wy) const;
    bool pick(const game::World& w, float sx, float sy, float& wx, float& wy) const;
    // The World is replaced (Restart mission): drop every pointer to the old one (pick() read the last frame's
    // world for the shroud test - freed memory after a restart, a crash on Windows) and build the terrain anew
    // (the new World may even get the old one's address).
    void forgetWorld() {
        world_ = nullptr;
        frameWorld_ = nullptr;
        breaches_ = {};
        if (cine_) cine_->reset();
        wrecks_.reset();
    }
    // World beyond the map: is it drawn (last render())? Does the view pixel show land outside the map - then
    // its point there (world px; for the red cross: picking and orders never use it).
    bool surroundActive() const { return surroundOn_; }
    bool outsidePoint(float sx, float sy, float& wx, float& wy) const;
    // World pixel (+ height above the terrain) -> view pixel.
    bool worldToScreen(float wx, float wy, float above, float& sx, float& sy) const;
    // The health bar and any labels above it use one projection for models and billboards.
    struct BuildingBar { float x = 0, top = 0, halfW = 0, height = 0, scale = 0; };
    BuildingBar buildingBar(const game::Building& b) const;
    // A tinted cell-aligned rectangle lying on the terrain (placement footprint), SDL_Renderer.
    void fillGroundRect(float x0, float y0, float x1, float y1, SDL_FColor fill, SDL_FColor outline) const;
    const Camera3D& camera() const { return cam_; }
    // Stereo 3D: back to the mono camera after the eyes (picking, the HUD's world markers, the minimap footprint).
    // Camera limits of the current object mode: sprites = yaw locked to 0 (north up), tilt
    // kSpriteMinTilt..kSpriteMaxTilt; models = free yaw, the full tilt range; PS1 models
    // (ModelHook::fixedYaw) = the full tilt range, the yaw back at its default (the nearest whole
    // turn, so a turned camera eases back the short way). Clamps in place.
    void constrainPose(float& yaw, float& tilt) const;
    bool yawUnlocked() const { return models_ && models_->active() && !models_->fixedYaw(); }
    // PS1 models: the original sprite cache (no art pack) for the types without a model
    // (ModelHook::originalFallback; the session owns it), also the infantry's with Options::infantrySprites.
    // nullptr = none.
    void setOriginalSprites(render::SpriteCache* s) { originalSprites_ = s; }
    // render::EffectAnchors: the models' anchors as effect points (ground point + height above the
    // terrain there), from the placement of the last frame's terrain.
    bool buildingAnchors(const game::World& w, int side, int building, std::string_view prefix,
                         std::vector<render::EffectAnchor>& out) const override;
    bool unitAnchors(const game::World& w, int side, int unit, std::string_view prefix,
                     std::vector<render::EffectAnchor>& out) const override;
    bool buildingSurface(const game::World& w, int side, int building, float& gx, float& gy, float& z) const override;
    // The model's models.ini glow = blink; a building drawn as a pack sprite card: the pack's.
    int buildingGlowBlink(int buildingType) const override;
    bool wormSurfaced(int side, int unit) const override { return breaches_.surfaced(side, unit); }
    void setModelHook(ModelHook* hook) {
        models_ = hook;
        if (hook) hook->setDecor(decor_);  // (decoration props: the layer outlives a model reload)
    }
    // "Vehicle animation: Modern": hull poses for the unit models and sprite billboards this frame
    // (set before the effects' update, which asks for the models' muzzle anchors); nullptr = none.
    void setVehicleMotion(const render::VehicleMotion* vm) {
        vm_ = vm;
        if (models_) models_->setVehicleMotion(vm);
    }
    void setSmoothDrive(const render::SmoothDrive* d) {
        if (models_) models_->setSmoothDrive(d);
    }
    void setTickPhase(float phase) {
        if (models_) models_->setTickPhase(phase);
    }
    // A screen-space line / flag helper for overlays: view pixels per world pixel at a ground point.
    float pixelsPerWorld(float wx, float wy) const { return ppwAt(wx, wy, 0); }
    const Terrain& terrain() const { return terrain_; }
    bool ready() const { return terrainBuilt_; }
    // The designed terrain is drawn (asked for and its assets / pipelines are there).
    bool designedTerrainActive() const { return terrainBuilt_ && terrain_.designed(); }
    double lastCpuMs() const { return cpuMs_; }
    double lastShadowMs() const { return shadowMs_; }  // CPU time of the shadow pass setup + recording
    int lastDrawCalls() const { return drawCalls_; }
    int lastSprites() const { return int(insts_.size()); }
    // The size the last frame's 3D pass was rendered at (renderScale applied).
    int lastRenderW() const { return rw_; }
    int lastRenderH() const { return rh_; }

private:
    Renderer3D(SDL_Renderer* r, SDL_GPUDevice* dev, render::SpriteCache& sprites, const formats::Templates& t);
    bool init();
    bool ensureTargets(int w, int h);
    void releaseTargets();
    void buildTileArray();
    void collect(const game::World& w, const Options& o);
    void addUnit(const game::World& w, const game::Unit& u, const Options& o);
    int buildingFirstFrame(const game::World& w, const game::Building& b) const;
    void addBuilding(const game::World& w, const game::Building& b);
    void addFlyers(const game::World& w);
    // Shots and blasts at an aircraft (presentation only; docs/3d-mode.md "Flyers"): the simulation puts them at the
    // aircraft's 2D altitude over the plain ground, the 3D flyer is drawn higher (render3d/flight.hpp: flight ground).
    // noteAirborne() lists this frame's airborne flyers (and keeps the ones that just vanished for a moment, so a blast
    // at a shot-down craft stays up there); airLift() is the extra height for a point (x, y, z) near one (0 = none).
    struct AirPoint {
        float x = 0, y = 0, alt = 0, lift = 0;
        std::uint32_t key = 0;
        int age = 0;  // frames since it was last seen
    };
    void noteAirborne(const game::World& w);
    float airLift(float gx, float gy, float z, float reach = 48.0f) const;
    float bulletAirLift(const game::World& w, const game::Bullet& b, float z) const;
    std::vector<AirPoint> air_;

    // kEmit: straight alpha like kAlpha, but unlit (no sun shadow / time-of-day tint / point lights):
    // things that glow on their own (the Modern effects' flames, render::Effects::Blend::Glow).
    // kRelief: a lit relief decal (track marks): dst * 2 * src, the shader shades the texture's normals by the
    // sun given in the vertex colour (render3d/track_marks.hpp).
    enum Pipe : std::uint8_t { kAlpha, kAdd, kSub, kMul, kLight, kEmit, kRelief, kPipeCount };
    struct Inst {
        SDL_GPUTexture* tex = nullptr;
        Pipe pipe = kAlpha;
        bool billboard = false;  // camera-facing: the whole quad at the depth of `anchor`
        bool air = false;        // a flyer's card: sprite_fs keeps the lamps below it off its top
        Vec3 c[4];               // corners: top-left, top-right, bottom-left, bottom-right
        Vec3 anchor;             // billboards: depth anchor
        Vec3 s[4];               // per corner: the world point whose sun shadow applies
        float gx[4] = {}, gy[4] = {};  // per corner: the map point whose shroud darkness applies
        float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
        float r = 1, g = 1, b = 1, a = 1, flash = 0;
        float ka[4] = {1, 1, 1, 1};  // per corner: alpha multiplier
        float depth = 0;         // billboards: sort key (view depth)
        int seq = 0;
    };
    // Shroud / map visibility of a cell (2D rule: fully shrouded cells hide what is on them,
    // nothing outside the map is drawn).
    bool cellHidden(int cx, int cy) const;
    const render::FlyerFade* flyerFade_ = nullptr;  // Options::flyerFade of the frame being collected
    FlyerGhosts ghosts_;  // render-only flyers the simulation removed beyond the map, flown on until the storm hides them
    float frameDt_ = 0;
    bool stormBeyond3d_ = false;  // this frame: the Sandstorm covers the world beyond the map (flyers fade into it)
    bool pointHidden(float wx, float wy) const { return cellHidden(int(std::floor(wx / 32)), int(std::floor(wy / 32))); }
    bool buildingHidden(const game::Building& b) const;
    void addEffects(const render::Effects& fx);
    // Wildlife (render/wildlife.hpp; render3d/wildlife3d.*): the animals' meshes through the model shaders
    // (Wildlife3D: lit, receiving and - the ground animals - casting sun shadows, in the ambient occlusion's depth);
    // addWildlife: the frame's collect, and what lies on or drifts over the ground - burrows, prints, the flyers'
    // shadow silhouettes, a contact blot, the thrown sand - through the sprite pipeline.
    sandworm::Sequence breaches_;
    sandworm::Mesh wormMesh_;
    LevelMemory wormLevels_;
    sandworm::Spray wormSpray_;
    std::vector<render::wormsign::Channel> breachArcs_;
    std::vector<CinematicFx::Light> breachLights_;
    std::vector<render::Lamp> carriedLamps_;
    TerrainPatch wormSand_;
    std::vector<TerrainVertex> sandVerts_;
    std::vector<Uint32> sandIds_;
    SDL_GPUTransferBuffer* sandTB_ = nullptr;
    Uint32 sandCapacity_ = 0;
    void uploadWormSand(SDL_GPUCopyPass* cp, const render::Effects& fx);
    void addCarriedLamps(const Options& o, const sandworm::Strike& strike, const sandworm::Pose& pose, Vec3 root);
    void addSandworms(const game::World& w, const Options& o);
    void addWildlife(const game::World& w, const render::Wildlife* wl, bool shadowMap);
    std::unique_ptr<Wildlife3D> wild3d_;
    // Track marks (render3d/track_marks.hpp): the vehicles' trails as relief strips (kRelief decals).
    void addTrackMarks(const render::Effects& fx);
    // The frame's dynamic lights (the Modern effects' light list + the lamps of the time of day) binned into the
    // light grid and uploaded (its own copy pass; call before the main render pass). dt: frame seconds for the
    // lamps' fades; snap: no fades (loads, one-frame runs).
    void buildPointLights(const Options& o, int viewW, int viewH, SDL_GPUCommandBuffer* cmd, float dt, bool snap);
    PointLightsU lightsU_{};
    LightGridBuffer lightBuf_;  // fragment storage buffer 0 of the lit shaders
    LightGrid lightGrid_;
    LightGridBuffer lightFallback_;
    struct LightCand {
        float score;
        int src;  // 0 = effect light, 1 = lamp (index into the lamp list), 2 = cinematic light (cineLights_)
        int index;
    };
    std::vector<LightCand> lightCand_;
    std::vector<GridLight> gridLights_;
    // Lamps fading in / out when the budget drops / takes them (render::Lamp::id -> weight 0..1).
    std::unordered_map<std::uint32_t, float> lampFade_, lampFadeNext_;
    int lightStats_[4] = {};  // candidates, drawn, max per cell, dropped cell entries (D2K_LIGHT_LOG)
    // Sprite helpers: `level` picks the mip for the on-screen size; nullptr textures are skipped.
    const render::Sprite* sprite(int frame, int house);
    // An object's billboard frame (a type the model pack has no model for, docs/3d-mode.md "Objects"):
    // the redesigned art pack's frame. Logs each (kind, type) once - "3D fallback: ..." - with whether the
    // pack has the frame; a frame the pack lacks is not drawn (never the original sprite) unless
    // D2K_3D_ORIGINAL_FALLBACK=1. With PS1 models (originalObjects): the ORIGINAL sprite. kind: "unit",
    // "building", "crate", ...
    const render::Sprite* objectSprite(int frame, int house, const char* kind, int type, const char* name);
    std::unordered_set<long long> fallbackLogged_;
    // Non-object art drawn from the original frames (Classic explosions / projectiles the Modern effects do not
    // replace, crates): logged once per (kind, type) as "3D original art: ..." when the art pack lacks the frame.
    void noteOriginalArt(const char* kind, int type, int frame);
    SDL_GPUTexture* tex(SDL_Texture* t);
    float ppwAt(float wx, float wy, float z) const;
    // A sprite standing at ground point (gx, gy) + height z, image top-left at (ox, oy) world px
    // from it (image axes = screen axes); rot: clockwise degrees about the anchor (eased facing).
    // g2x/g2y: where the image's top-left lies in the 2D view (shroud darkness per pixel exactly
    // as the 2D shroud overlay); NAN = (gx + ox, gy - z + oy).
    void billboard(const render::Sprite* sp, float gx, float gy, float z, float ox, float oy, Pipe pipe,
                   float alpha = 1, float flash = 0, float bias = 0, float r = 1, float g = 1, float b = 1,
                   float rot = 0, float g2x = NAN, float g2y = NAN);
    // Generic camera-facing quad (also effects); returns false if culled. rayDepth: find the
    // depth that keeps the part below the anchor in front of the terrain with ray casts (sprites)
    // instead of the flat-ground estimate (small particles).
    bool pushBillboard(SDL_GPUTexture* t, const Vec3& base, float ox, float oy, float w, float h, float rot, Pipe pipe,
                       float r, float g, float b, float a, float flash, float bias, float g2x, float g2y, bool rayDepth,
                       float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1);
    void decal(const render::Sprite* sp, bool shadowMask, float x0, float y0, Pipe pipe, float flatY = -1, float alpha = 1,
               float flash = 0, float r = 1, float g = 1, float b = 1);
    void decalTex(SDL_GPUTexture* t, float x0, float y0, float w, float h, Pipe pipe, float flatY, float r, float g,
                  float b, float a);
    // A rotated rectangle lying on the terrain (centre, half sizes, angle in radians).
    // Both decalTex (on the terrain) and groundQuad go through pushGroundInst: the rectangle o + u s + v t
    // (s, t in 0..1; world x / z) `lift` px over the ground, split into an n x n grid of quads (each with its
    // part of the uv rect) where the ground under it is not flat, so it follows slopes and cliff edges instead of
    // spanning them as one plane of its four corners (docs/3d-mode.md "Ground marks on slopes").
    // fade: per corner Terrain::markFade against the centre's height (scorch / craters: none on steep faces or up
    // walls; not for shadows, selection rings or contact blots).
    void pushGroundInst(Inst& in, float ox, float oz, float ux, float uz, float vx, float vz, float lift, bool fade = false);
    void groundQuad(SDL_GPUTexture* t, float cx, float cy, float hw, float hh, float angle, Pipe pipe, float r, float g,
                    float b, float a, float u0, float v0, float u1, float v1, bool fade = true);
    // Depth along the eye ray through `p` of the first terrain hit, searching heights
    // [p.y - below, p.y + above]; false if none.
    bool terrainDepthThrough(const Vec3& p, float& depth) const;

    SDL_Renderer* r_;
    SDL_GPUDevice* dev_;
    render::SpriteCache& sprites_;
    render::SpriteCache* originalSprites_ = nullptr;  // setOriginalSprites
    // PS1 models: object billboards (and crates) from the original sprites (originalSprites_).
    bool originalObjects() const { return originalSprites_ && models_ && models_->active() && models_->originalFallback(); }
    const formats::Templates& t_;
    render::TileAtlas* atlas_ = nullptr;
    bool atlasDirty_ = true;
    std::unique_ptr<render::SoftShroud> shroud_;

    Camera3D cam_;
    Terrain terrain_;
    std::unique_ptr<DesignedTerrain> designed_;  // created on first use ("3D terrain: Designed")
    bool designedFailed_ = false;
    bool ensureDesigned();
    // The Reimagined ground's look, kept in tiles round the camera (nullptr: switched off or impossible here).
    std::unique_ptr<GroundCache> ground_;
    bool groundTried_ = false;
    int groundLook_ = -1;           // the settings the tiles were baked with
    std::vector<int> groundCells_;  // cells whose look changed
    bool updateGround(SDL_GPUCommandBuffer* cmd, const game::World& w, const Options& o, SDL_GPUTexture* shroudTex);
    bool groundFar() const;
    bool groundSoft_ = false;  // Options::groundSoft, this frame
    GroundCache::Meshes groundMeshes() const;
    // Reimagined ground clutter (created on first use; nullptr without its pack). Rebuilt with the terrain
    // (terrainGen_ counts the terrain builds) or a new Ground detail.
    std::unique_ptr<GroundClutter> clutter_;
    bool clutterFailed_ = false;
    int terrainGen_ = 0, clutterGen_ = -1, clutterDetail_ = -1;
    bool clutterOn_ = false;
    // Sun shadow map: an orthographic light frustum fitted to the visible ground every frame.
    int shadowSize_ = 4096;  // Options::shadowSize
    bool makeShadowMap();
    bool initShadows();
    Mat4 fitLight(float mapW, float mapH, float& depthRange) const;
    SDL_GPUTexture* shadowTex_ = nullptr;
    SDL_GPUTextureFormat shadowFmt_ = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    SDL_GPUSampler* shadowSampler_ = nullptr;
    SDL_GPUGraphicsPipeline* terrainDepthPipe_ = nullptr;
    // The same without the shadow map's slope bias: the ambient occlusion's depth seen from the camera (a slope
    // bias there offsets each triangle by its own screen slope - steps between triangles read as occluders).
    SDL_GPUGraphicsPipeline* terrainViewDepthPipe_ = nullptr;
    float terrainTop_ = 0;  // highest terrain vertex
    double shadowMs_ = 0;
    const game::World* world_ = nullptr;
    bool terrainBuilt_ = false, terrainDirty_ = false;
    const render::decor::Layer* decor_ = nullptr;
    int hazeGroundGen_ = 0;  // bumped with every terrain change: the volumetric storm's ground (ShroudHaze3D::View::groundGen)
    std::pair<int, int> terrainRows_{-1, -1};
    int terrainIndexGen_ = -1;  // Terrain::indexGen of the uploaded index buffer  // terrainDirty_ by the spice relief only: the vertex rows to upload
    Vec3 sun_ = Terrain::sunDirection();  // this frame's sun (the faithful terrain: from the south-west)
    Vec3 baseSun_ = Terrain::sunDirection();  // the terrain style's own sun (time of day turns it)
    float fogRgb_[3] = {};                    // this frame's haze colour
    const render::SceneLights* lamps_ = nullptr;
    void addLampFlares(const render::SceneLights& l);
    // Soft headlight beams' light shafts in the dusty air (docs/3d-mode.md "Headlight beams"): per soft cone lamp an
    // additive ribbon along the beam, turned to face the eye, widening and fading with the distance, dust drifting
    // through it. strength: 0 by day .. 1 at night (the time of day's lamps); time: effect seconds.
    void addHeadlightBeams(const render::SceneLights& l, float strength, double time);
    // Weld flashes at the building models' fx_weld anchors while they work (render/weld_fx.hpp).
    void addWeldFlashes(const game::World& w);
    SDL_Texture* weldTex_ = nullptr;
    const render::EffectAnchors* packAnchors_ = nullptr;  // this frame's Options::packAnchors
    std::vector<render::EffectAnchor> weldTmp_;
    Uint64 lastSpiceCheck_ = 0;

    // GPU objects.
    SDL_GPUGraphicsPipeline* terrainPipe_ = nullptr;
    SDL_GPUGraphicsPipeline* spritePipe_[kPipeCount] = {};
    SDL_GPUSampler* linearClamp_ = nullptr;
    SDL_GPUSampler* tileSampler_ = nullptr;
    SDL_GPUSampler* pointClamp_ = nullptr;
    SDL_GPUTexture* tileArray_ = nullptr;
    int tileArrayCount_ = 0;
    SDL_GPUTexture* tileMap_ = nullptr;
    std::vector<std::uint16_t> tileMapCpu_;
    bool tileMapDirty_ = true;
    SDL_GPUTexture* white_ = nullptr;
    SDL_GPUTexture* clearMask_ = nullptr;  // shroud off: alpha 0
    SDL_GPUTexture* ring_ = nullptr;
    SDL_GPUTexture* plume_ = nullptr;        // small billows and sand streaming off the worm
    SDL_GPUTexture* blob_ = nullptr;         // a soft round blot (Realistic grade: the contact shadow under ground units)
    // Realistic grade (docs/3d-mode.md "Realistic grade"): on this frame (the setting, a Reimagined terrain)?
    bool gradeOn_ = false;
    double driftClock_ = 0;  // Sand drift: the effect clock (real s, wrapped hourly)
    // Photo terrain / ambient occlusion (docs/3d-mode.md): on this frame?
    bool photoOn_ = false, ssaoWanted_ = false, ssaoOn_ = false;
    std::unique_ptr<Ssao> ssao_;
    std::unique_ptr<ShroudHaze3D> haze_;  // Sandstorm shroud (render3d/shroud_haze3d.*)
    double hazeClock_ = -1;               // its clock (real s, wrapped hourly; < 0: not started)
    render::StormLightning lightning_;    // its lightning
    render::StormGusts gusts_;            // the small gusts at its end
    // ... its contact shadows under the ground units: half width / half length (world px) of a unit type's blot
    // (from its model's running gear; looked up again every few seconds - models can arrive late).
    std::vector<float> blobSize_;
    int blobAge_ = 0;
    void addContactShadows(const game::World& w, const Options& o);
    SDL_GPUTexture* trackTex_ = nullptr;     // track marks relief (render3d/track_marks.hpp)
    SDL_GPUSampler* trackSampler_ = nullptr;  // linear, mipmapped, repeats along v
    int trackTexW_ = 0;
    std::vector<TrackContact> trackContacts_;     // per unit type (this frame)
    std::vector<std::uint8_t> trackContactSeen_;
    bool smallTexturesUploaded_ = false;
    // The rare uploads recorded into this frame's command buffer. They clear their dirty flags while recording, so a
    // frame that never reaches the GPU (or a missing staging buffer) hands them back: the next frame sends them again.
    struct RareUploads {
        bool small = false, terrain = false, surround = false, surroundNew = false, tileMap = false, quads = false;
        bool complete = true;  // no staging buffer was missing
    } rare_;
    void finishUploads(bool submitted);
    int designedFailures_ = 0;  // frames in a row whose ground textures could not be created / staged
    LayoutSettle bridges_;      // scripted bridge changes: one rebuild when the script is done
    // The world beyond the map (render3d/surround.*; docs/3d-mode.md): built with the terrain, re-stitched when
    // the map's heights change.
    Surround surround_;
    bool surroundOn_ = false, surroundNew_ = false, surroundDirty_ = false;
    int surroundGen_ = -1;
    int clutterBeyondGen_ = -2;  // the surround the clutter's scatter beyond the map was placed for (-1 none)
    SDL_GPUBuffer* surroundVB_ = nullptr;
    SDL_GPUBuffer* surroundIB_ = nullptr;
    SDL_GPUTexture* surroundTex_ = nullptr;
    SDL_GPUSampler* linearMirror_ = nullptr;
    SDL_GPUBuffer* terrainVB_ = nullptr;
    SDL_GPUBuffer* terrainIB_ = nullptr;
    std::uint32_t terrainIndexCount_ = 0;
    SDL_GPUBuffer* spriteVB_ = nullptr;
    SDL_GPUBuffer* quadIB_ = nullptr;
    std::uint32_t spriteCapacity_ = 0;  // quads
    std::uint32_t quadIndexCap_ = 0;    // quads the index buffer holds
    SDL_GPUTransferBuffer* spriteTB_ = nullptr;
    // Targets.
    SDL_GPUTextureFormat colorFormat_ = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    SDL_GPUTextureFormat depthFormat_ = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    SDL_GPUSampleCount samples_ = SDL_GPU_SAMPLECOUNT_1;
    Quality quality_;
    SDL_GPUTexture* sceneTex_ = nullptr;   // resolved colour, wrapped by sceneSdl_
    SDL_GPUTexture* msaaTex_ = nullptr;
    SDL_GPUTexture* depthTex_ = nullptr;
    SDL_Texture* sceneSdl_ = nullptr;
    void releaseRadar();
    void drawRadarTerrain(SDL_GPUCommandBuffer* cmd, int cellsW, int cellsH, bool designed, bool soft);
    void markRadar(float x0, float z0, float x1, float z1);
    void dirtyRadar() { radarDirty_ = true, radarFilling_ = false; }  // all of it again
    SDL_Texture* radarSdl_ = nullptr;
    SDL_GPUTexture *radarTex_ = nullptr, *radarMsaa_ = nullptr, *radarDepth_ = nullptr;
    std::vector<int> radarChanged_;
    std::vector<std::uint8_t> radarBlocks_;  // Terrain's blocks: 1 = to be drawn again
    int radarPending_ = 0;
    bool radarFilling_ = false;  // a new picture comes in parts
    std::uint64_t radarRevision_ = 0;
    bool radarDirty_ = true, radarPhoto_ = false, radarGrade_ = false;
    // drawView's slot 1 (a second view shown in the same frame): its own resolved colour, made on first use.
    SDL_GPUTexture* sceneTex2_ = nullptr;
    SDL_Texture* sceneSdl2_ = nullptr;
    SDL_Texture* wrapScene(SDL_GPUTexture* t, int w, int h);  // the SDL_Renderer's view of a scene texture
    int tw_ = 0, th_ = 0;
    int rw_ = 0, rh_ = 0;        // the part of the targets this frame renders (renderScale)

    ModelHook* models_ = nullptr;
    const render::VehicleMotion* vm_ = nullptr;
    const game::World* frameWorld_ = nullptr;  // the world collect() is drawing
    bool frameShroud_ = true;
    std::vector<Inst> insts_;
    std::vector<float> verts_;
    std::unordered_set<SDL_Texture*> seen_;
    bool newTextures_ = false;
    int yawSteps_ = 0;  // camera yaw in 1/32 turns, for the facing frames
    // Infantry size (Options::infantryScale, set by collect / drawOverlays; pick reads it). addUnit sets cardScale_
    // for a soldier: billboard() grows the card about the feet (render::MapRenderer::kInfantryFootY under the
    // anchor), decal() the ground shadow about (cardPivotX_, cardPivotY_).
    bool infSprites_ = false;  // Options::infantrySprites (collect)
    float infScale_ = 1, cardScale_ = 1, cardPivotX_ = 0, cardPivotY_ = 0;
    int decalJitterX_[16] = {}, decalJitterY_[16] = {};
    // Modern effects of this frame (collect): destroyed buildings collapse in addBuilding.
    const render::Effects* fx_ = nullptr;
    // Classic effects: the sonic shot's lens (Image__SetLensImage 0x42ada0), drawn after the scene
    // from the scene texture (its world point and its centre's offset / radius in world px: projected with the view's
    // camera); Modern: the beams' heat haze.
    struct Lens { Vec3 base; float dx, dy, half; };
    std::vector<Lens> lenses_;
    std::vector<SDL_Vertex> postV_;
    std::vector<int> postI_;
    void drawPostRefraction(int viewW, int viewH);
    // Sun glare (Modern lighting, a low sun: dawn / dusk; docs/3d-mode.md "Sun glare"): when the
    // camera faces towards the sun, a soft glow at the screen edge towards it and faint flare ghosts
    // along the axis through the centre, added over the finished picture. Returns the strength (0 =
    // nothing drawn; for the checks).
    float drawSunGlare(int viewW, int viewH, const Options& o);
    SDL_Texture* glareGlowTex_ = nullptr;
    SDL_Texture* glareGhostTex_ = nullptr;
    double cpuMs_ = 0;
    int drawCalls_ = 0;
    // "Reimagined" with Modern effects: the cinematic particles (render3d/cinematic_fx.*), created on first use.
    std::unique_ptr<CinematicFx> cine_;
    Wrecks wrecks_;                               // vehicle wrecks (Options::vehicleWrecks)
    bool cineFailed_ = false;
    bool cineActive_ = false;                     // the cinematic particles run this frame
    std::vector<CinematicFx::Light> cineLights_;  // their point lights (fireballs), for buildPointLights
    // Building life (docs/3d-mode.md "Building life"; Reimagined + Modern effects + models): spinning parts
    // (ModelFrame::buildingLife), the working stacks / vents / beacons found by the models' anchors (buildingLifeFx).
    bool buildingLifeOn_ = false;
    static bool buildingLifeOff() {
        static const bool off = [] {
            const char* e = std::getenv("D2K_BUILDING_LIFE_OFF");
            return e && e[0] == '1';
        }();
        return off;
    }
    void buildingLifeFx(const game::World& w, const Options& o);
    std::vector<std::int16_t> lifeMask_;  // per building type: which life anchors its model has (-1 = not looked yet)
    // Unit-ready signal of the snort / roar (render-side): the unit slots seen (side x 1000 + slot -> type + 1);
    // a slot newly holding a unit next to a building of its factory group = that building turned the unit out.
    std::vector<std::uint16_t> lifeUnitSeen_;
    bool lifeUnitPrimed_ = false;
    std::uint32_t lifeUnitTick_ = 0;
    std::vector<std::uint32_t> lifeReady_;  // this frame: side << 16 | building index
    const ModelHook* lifeMaskOf_ = nullptr;
    std::uint32_t lifeMaskTick_ = 0;
    std::vector<ModelHook::AnchorWorld> lifeAnchors_;
    std::vector<CinematicFx::LifeSource> lifeSrc_;
    // The frame prepareFrame made for drawView (values render() kept in locals before the split).
    struct FrameState {
        bool prepared = false;                  // drawView may draw it
        unsigned slotsDrawn = 0;                // drawView's scene slots used this frame (bit per slot)
        Uint64 t0 = 0;                          // prepareFrame's start (lastCpuMs, D2K_GPU_TIMING's CPU build time)
        int viewW = 0, viewH = 0;
        SDL_GPUCommandBuffer* cmd = nullptr;    // the frame's command buffer (prepareFrame's uploads; drawView submits)
        bool designed = false, aerial = false, cinematic = false;
        bool clutterAbOff = false;              // D2K_CLUTTER_AB: this frame in the "off" block
        SDL_GPUTexture* shroudTex = nullptr;    // the soft shroud mask (clearMask_: none)
        int shroudMaskW = 0, shroudMaskH = 0;
        std::uint32_t quads = 0;                // sprite quads uploaded (insts_)
        float fogStart = 0, fogEnd = 0;
        ModelFrame mf;                          // the models' / animals' frame (drawView adds the ambient occlusion)
        bool drawModels = false, drawWild = false;
        std::pair<std::uint32_t, std::uint32_t> terrainRange, surroundRange;  // (Terrain / Surround::drawRange)
        bool surroundDraw = false;
        bool ground = false;                    // the ground is drawn from its cached tiles
        Mat4 lightVP;                           // the sun shadow map's view (drawn in prepareFrame)
        float shadowU[4] = {};                  // its terrain / sprite uniforms (x 1: on)
        CinematicFx::Frame cf;                  // the cinematic particles' frame (prepared)
        bool hazeReady = false;                 // the storm's pass wanted and its pipeline made
        render::HazeLook look;                  // the storm's look: lightning, gusts and clear discs applied
        SDL_GPUTexture* easedMask = nullptr;    // the sand smoke's time-eased shroud mask (ShroudHaze3D::easeMask)
    };
    FrameState frame_;
    const Camera3D* rcam_ = &cam_;  // the view camera (ViewScope)
    // Stereo: the eyes' parallax margin round the centre camera's view, in view px (each side; 0 = mono) - for the
    // screen-space culls of prepareFrame (billboards, decals, tracks, lights, the shadow fit) - and in NDC x.
    float cullMarginPx_ = 0, cullMarginNdc_ = 0;
public:
    int lastCinematicParticles() const { return cine_ ? cine_->count() : 0; }
private:
};

}  // namespace d2k::render3d
