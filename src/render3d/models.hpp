#pragma once
// Real 3D models in Graphics: 3D (docs/3d-models.md): Settings "3D models" = Sprites (billboards
// only), PS1 (the PS1 disc's own models, read from the player's disc image at runtime:
// formats/ps1_models.*) or New (glTF models of a model pack: render3d/model_gltf.*). Units and
// buildings whose type has a model are drawn here as lit, textured meshes oriented by their facing
// (+ turret facing), with the PS1 shadow polygons / house markers or the art pack's house mask;
// Renderer3D skips their billboards (ModelHook). Everything else stays a billboard. Render-only:
// the World is read, never changed.

#include "formats/bintables.hpp"
#include "formats/model3d.hpp"
#include "formats/templates.hpp"
#include "render/building_assemble.hpp"
#include "render/building_dropin.hpp"
#include "render/building_rise.hpp"
#include "render3d/model_levels.hpp"
#include "render3d/model_assembly.hpp"
#include "render3d/factory_floor.hpp"
#include "render3d/repair_service.hpp"
#include "render3d/flyer_motion.hpp"
#include "render3d/infantry_motion.hpp"
#include "render3d/house_unit_model.hpp"
#include "render3d/model_drive.hpp"
#include "render3d/model_gltf.hpp"
#include "render3d/pose_cache.hpp"
#include "render3d/renderer3d.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <initializer_list>
#include <SDL3/SDL.h>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace d2k::render {
struct ModelSheet;
}

namespace d2k::render3d {

class ModelRenderer final : public ModelHook, public render::DropInSource, public render::AssemblySource,
                            public render::RiseSource {
public:
    enum class Source { Sprites, Ps1, Pack };
    // Building life (docs/3d-mode.md "Building life"): how a named node moves (models_life.cpp lifeKind).
    enum LifeKind : std::uint8_t { kLifePower, kLifeWind, kLifeVane, kLifeDish, kLifeFlag, kLifeSearch };
    ModelRenderer(const formats::Templates& t, const formats::HouseColours& colours);
    ~ModelRenderer() override;
    ModelRenderer(const ModelRenderer&) = delete;
    ModelRenderer& operator=(const ModelRenderer&) = delete;

    // Loads the models of a source (ps1Image: .cue/.bin; packDir: a folder with models/unit and
    // models/building). False (with a log line) when nothing could be loaded: active() is false.
    bool load(Source s, const std::string& ps1Image, const std::string& packDir);
    // A community campaign's Templates.bin (render::ModArt): per type, the name and group the models
    // are looked up by - the base type's it matches - instead of the template's own; both empty = the
    // campaign's own art: no model (Renderer3D draws its billboard). Empty vectors = the templates'
    // names. Call before load().
    void setModelKeys(std::vector<std::string> unitNames, std::vector<std::string> unitGroups,
                      std::vector<std::string> buildingNames, std::vector<std::string> buildingGroups) {
        keyUnitName_ = std::move(unitNames);
        keyUnitGroup_ = std::move(unitGroups);
        keyBldName_ = std::move(buildingNames);
        keyBldGroup_ = std::move(buildingGroups);
    }
    // Graphics: 3D + Reimagined look (docs/3d-models.md "Reimagined models"): a second pack whose models
    // replace the main pack's of the same key (its models.ini section / pose variants when it has them,
    // else the main pack's), with PBR maps (model_pbr_fs) and a simplified KEY_lod1.glb for small views.
    // Empty = none (the default: everything exactly as before). Call before load().
    void setOverlayPack(std::string dir) { overlayDir_ = std::move(dir); }
    // The texture formats the GPU samples (render3d/gpu.hpp modelTextureCaps): glTF textures are
    // block-compressed for it on the loader threads. Default: RGBA8. Call before load().
    void setTextureCaps(const TexCaps& c) { texCaps_ = c; }
    // How sharp the textures need to be: pixelsPerWorldPx = the zoom (screen px per world px) the game starts at. With
    // setStreaming they follow the camera from then on (sharpen). Call before load(); without it every level is loaded.
    void setTextureZoom(float pixelsPerWorldPx) { texCaps_.detail = pixelsPerWorldPx > 0 ? kTexelsPerPixel * pixelsPerWorldPx : 0; }
    // A model has more than one texel per pixel somewhere and less elsewhere; on average one is as sharp as all levels
    // (62 dB and more against them, docs/performance.md).
    static constexpr float kTexelsPerPixel = 1.0f;
    // Levels of detail (docs/3d-models.md "Levels of detail"): 1 = every model as simple as its size on the screen allows without a
    // visible difference; below 1 simpler models earlier (0.7: Low), above 1 later (1.4: Ultra). Any time.
    void setLevelDetail(float k) override { detail_ = std::clamp(k, 0.1f, 10.0f); }
    // View pixels per world pixel at the closest zoom: there the full models are drawn whatever the 3D resolution is.
    void setClosestZoom(float viewPixels) { closest_ = viewPixels; }
    static constexpr const char* kReimaginedPack = "models-reimagined";
    // Settings::modelVersion = Previous (owner 2026-12-18; docs/3d-models.md "Previous models"): the optional pack
    // models-previous holds the models of 0.0.6 that 0.0.7 replaced, lighter ones: <dir>/models/<kind>/KEY.glb
    // stand for the main pack's (the soldiers of 0.0.5), <dir>/reimagined/models/<kind>/KEY.glb (+ _lod1) for the
    // Reimagined overlay's (used only while an overlay is: the factories, the repair pad, the Atreides vehicles), and
    // <dir>/reimagined/base-only.txt names the keys the overlay had no model of then (drawn with the main pack's).
    // Each part has its own models.ini (its sections win, else the main pack's). Empty = none. Call before load().
    static constexpr const char* kPreviousPack = "models-previous";
    void setPreviousPack(std::string dir) { previousDir_ = std::move(dir); }
    int previousModels() const { return previousModels_; }
    int overlayModels() const { return overlayModels_; }
    Source source() const { return source_; }
    int unitModels() const;
    int buildingModels() const;
    // The model pack folders found (art-pack search dirs with a models/ subfolder): names, or the
    // full path of `name` ("" when none).
    // "new" = the built-in pack (assets/models: our own procedural models, tools/models/), listed
    // first and used when no pack is named.
    static constexpr const char* kBuiltInPack = "new";
    static std::vector<std::string> availablePacks();
    static std::string packPath(const std::string& name);

    bool active() const override { return source_ != Source::Sprites && (!models_.empty() || anyPending_); }
    bool fixedYaw() const override { return source_ == Source::Ps1; }
    bool originalFallback() const override { return source_ == Source::Ps1; }
    // A pipeline failed to create (ensurePipelines): nothing can be drawn (Session falls back to Enhanced).
    bool pipelinesFailed() const { return pipelineFailed_; }
    // glTF packs (docs/memory.md, docs/performance.md "Models read when they are needed"): load() reads the types the
    // player can see now, or is building. The others follow in the background (setStreaming) when their production
    // starts, or for the other sides when something comes near ground the player sees. Without setStreaming a type is
    // read the first frame it appears, and the frame waits (one-frame runs). Without setWanted load() reads every type.
    struct Wanted {
        std::vector<std::uint8_t> units, buildings;  // per type: read at load
    };
    static Wanted wantedFor(const formats::Templates& t, const game::World& w, bool shroud);
    void setStreaming(bool on) { streaming_ = on; }
    bool modelComing(bool building, int type) const override;
    void setWanted(Wanted w) {
        wantSet_ = true;
        wantUnit_ = std::move(w.units);
        wantBld_ = std::move(w.buildings);
    }
    bool hasUnitModel(int unitType) const override;
    render::BarracksOffset barracksOffset(const game::World& w, const game::Unit& u) const override;
    bool hasBuildingModel(int buildingType) const override;
    int buildingModelVariant(const game::Building& b) const override { return usesEmperorBarracks(b) ? 1 : 0; }
    bool hasCrateModel() const override { return crateModel_ >= 0 && std::size_t(crateModel_) < gpu_.size(); }
    int buildingGlowBlink(int buildingType) const override;
    bool unitTrackContact(int unitType, TrackContact& out) const override;
    void setVehicleMotion(const render::VehicleMotion* vm) override { vm_ = vm; }
    void setEffects(const render::Effects* fx) override { fx_ = fx; }
    void setSmoothDrive(const render::SmoothDrive* d) override { drive_ = d; }
    void setTickPhase(float phase) override { tickPhase_ = std::clamp(phase, 0.0f, 1.0f); }
    // Flyer motion (render3d/flyer_motion.hpp; docs/3d-mode.md "Flyer motion"): the flyers bank, pitch and hover,
    // the ornithopter's wings beat fast and continuously. The session sets it for the Reimagined look with
    // Modern vehicle animation and effects; off (3D Classic, Original effects / animation) = the original's rigid
    // flight and 3 wing poses. Never with the PS1 models.
    // running = the game is not paused (the motion and the wings hold while it is).
    void setFlyerMotion(bool on, bool running = true) {
        flyerMotionOn_ = on;
        flyRunning_ = running;
    }
    bool flyerMotion() const { return flyerMotionOn_ && source_ != Source::Ps1; }
    // Infantry size (Settings::infantryScale, ROADMAP 0.0.4; render only): infantry models drawn - and picked
    // (rayUnit), their anchors and health bars placed (unitModelHeight) - this much bigger about their feet.
    void setInfantryScale(float s) { infantryScale_ = std::clamp(s, 0.5f, 2.0f); }
    float infantryScale() const { return infantryScale_; }
    void setMotionSmoothing(bool smooth) { smoothMotion_ = smooth; }
    // Infantry: original sprites (Settings::infantry3d, GitHub issue #6; render only): the infantry types count
    // as having no model (hasUnitModel / unitPlacement say no), so Renderer3D draws, shadows and picks them as
    // billboards of the original sprites, like the PS1 models' soldiers.
    void setInfantrySprites(bool on) { infantrySprites_ = on; }
    // Settings::unitSilhouettes (Random Bystander, TAK02, Discord; docs/enhanced-graphics.md "Map readability"): the
    // ground units of `side` are drawn after everything else, after a pass that paints them flat in their house colour
    // where something nearer (a building, a hill) hides them (silPipe_: depth GREATER, no depth write).
    void setSilhouettes(bool on, int side) { silOn_ = on, silSide_ = side; }
    bool infantrySprites() const { return infantrySprites_; }
    void setWrecks(Wrecks* w) override { wrecks_ = w; }
    void setDecor(const render::decor::Layer* layer) override;
    float unitModelHeight(int unitType) const override;
    float buildingModelHeight(int buildingType) const override;
    float groundOffset(const game::World& w, float wx, float wy) const override;
    float walkableBias(const game::World& w, float wx, float wy) const override;
    bool buildingAnchors(const game::World& w, const Terrain& terr, int side, int building, std::string_view prefix,
                         std::vector<AnchorWorld>& out) const override;
    bool carriedHull(const Terrain& terrain, const sandworm::Strike& strike, CarriedHull& out,
                     std::vector<render::LampMount>* lamps) const override;
    bool unitAnchors(const game::World& w, const Terrain& terr, int side, int unit, std::string_view prefix,
                     std::vector<AnchorWorld>& out) const override;
    bool buildingSurface(const game::World& w, const Terrain& terr, int side, int building, float& gx, float& gy,
                         float& top) const override;
    float rayBuilding(const game::World& w, const Terrain& terr, int side, int building, const Vec3& o,
                      const Vec3& d) const override;
    float rayUnit(const game::World& w, const Terrain& terr, int side, int unit, const Vec3& o, const Vec3& d) const override;
    // Building placement: Drop-in (render/building_dropin.hpp; Settings::buildingPlacement): building
    // models in build-up come down folded, land and unfold instead of rising behind the cut plane.
    void setDropIn(bool on) { dropIn_ = on; }
    bool dropIn() const { return dropIn_; }
    // Also the lamp fade of an assembling building (the same curve) and 1 for a settled one.
    float buildingDropIn(const game::World& w, int side, int building) const override;
    // Building placement: Assemble (render/building_assemble.hpp): building models in build-up are
    // built up from the ground part by part (render3d/model_assembly.*). Buildings that stand when the
    // renderer first sees a world, or after settle(), are drawn finished (mission start, a loaded save).
    // Building placement: Rise from rock (render/building_rise.hpp): building models in build-up push up out of
    // the ground through a clip at ground level (model_fs), shaking, with rock dust on the walls.
    void setRise(bool on) { rise_ = on; }
    bool rise() const { return rise_; }
    float buildingRise(const game::World& w, int side, int building, float* height = nullptr) const override;
    void setAssemble(bool on, bool site = false) { assemble_ = on || site; onSite_ = site; }
    bool assemble() const { return assemble_; }
    // Every building in build-up at the next frame stands finished (call after a new world / a load).
    void settle() {
        settleNext_ = true;
        infantryYaw_.clear();
        if (wrecks_) wrecks_->reset();  // (a loaded game: the old battle's hulks are not its own)
    }
    float buildingAssembly(const game::World& w, int side, int building,
                           std::vector<render::AssemblyPartWorld>* parts) const override;
    // Puts the models read so far on the GPU (once; prepare() does it too): right after load() it keeps
    // their full CPU copies from living alongside the 3D terrain's build at the first frame (docs/memory.md).
    bool upload(SDL_GPUDevice* dev);
    void prepare(SDL_GPUDevice* dev, SDL_GPUCommandBuffer* cmd, const ModelFrame& f) override;
    int draw(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const ModelFrame& f) override;
    int drawShadowDepth(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const ModelFrame& f) override;

private:
    // The 2D capture owns a separate renderer with just the compatible infantry rigs.
    friend class InfantryAtlas;
    friend class ModelAtlas;
    friend class MachineryAtlas;
    const render::ModelSheet* sheet_ = nullptr;
    bool machineryOnly_ = false;
    void posedAnchors(int model, const Mat4& body, const Mat4& turret, std::string_view prefix,
                       std::vector<AnchorWorld>& out) const;
    // Indices into ib_ (first index, index count); verts = the vertices behind them (only counted, D2K_FRAME_LOG).
    struct Range { std::uint32_t first = 0, count = 0, verts = 0; };
    struct GpuModel {
        formats::Model3D::Anchor anchor = formats::Model3D::Anchor::Centre;
        Range body, turret, shadow, house;
        // The Enhanced sheets only (sheet_), which draw every model anew in every frame: a drawn range's triangles for the flat
        // shadow. That needs the places alone, so corners that differ only in their look share one vertex there.
        std::vector<std::pair<Range, Range>> casts;  // (drawn range, the same as a caster)
        struct Chunk { Range mesh; float low = 1e5f, high = -1e5f; };
        std::vector<Chunk> scrap;  // Devastator only, indices into the same vertex buffer
        std::vector<Range> bodyPoses;  // Model3D::bodyPoses
        float pivot[3] = {};
        bool point = false;
        bool houseOnTurret = false;
        bool projectShadow = false;  // no shadow polygons (glTF): the mesh is flattened along the sun
        bool emissive = false;       // the texture alpha carries emission (Model3D::emissiveInAlpha)
        float top = 0;               // the highest vertex (model space y, px above the origin)
        float radius = 0;            // horizontal reach about the model origin, for view and sunlight culling
        float bottom = 0;            // the lowest vertex (model space y; a flyer's belly)
        struct Box {
            float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
        };
        Box bodyBox, turretBox;      // the corners that hang on no joint
        std::vector<Box> jointBox;   // ... and those of each joint, in the rest pose
        // Height profile (unit models; carried cargo, hangExtra): per kProfileRes px column of the model seen from
        // above (model space x, z from profX0 / profZ0), the lowest (under) and the highest (over) surface point of
        // the rest pose; +inf / -inf = no surface in that column.
        static constexpr float kProfileRes = 2.0f;
        float profX0 = 0, profZ0 = 0;
        int profW = 0, profH = 0;
        std::vector<float> under, over;
        SDL_GPUTexture* tex = nullptr;  // null = white
        SDL_GPUBuffer* vb = nullptr;    // the page (vertex / index buffers) its ranges are in
        SDL_GPUBuffer* ib = nullptr;
        // Reimagined models: PBR maps (both set = drawn with model_pbr_fs) and the simplified parts.
        SDL_GPUTexture* pbrTex = nullptr;
        SDL_GPUTexture* nrmTex = nullptr;
        Range lodBody, lodTurret, lodHouse;
        // What is loaded of the three textures (sharpen / soften): size, levels, and the first one's texels per world px.
        struct Map { int w = 0, h = 0, levels = 0; SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID; };
        std::array<Map, 3> maps;
        float texDensity = 0;     // 0 = unknown: left as it is
        bool texFuller = false;   // the file has more
        float texNeed = 0;        // the most any draw needed since the last look (texels per world px)
        std::uint32_t texFar = 0;  // looks in a row that needed much less than there is
        bool hasLod = false;
        // Only the sides the camera can see (MeshPart::sides), for back-face culling; count 0 = the pack does not say.
        Range shellBody, shellTurret, lodShellBody, lodShellTurret;
        bool uncut = false;  // the texture has no holes
        bool solid = false;  // nothing is cut out: drawn as its visible sides it needs no shader that can discard pixels
        // Levels of detail (Model3D::levels), the finest first: [0, ownLevels) the model's, then those of the body poses with a mesh
        // of their own (poseLevels: the first one and how many). Each with its own small textures.
        struct Level {
            float size = 0;
            Range body, turret;
            SDL_GPUTexture* tex = nullptr;
            SDL_GPUTexture* pbrTex = nullptr;
            SDL_GPUTexture* nrmTex = nullptr;
        };
        std::vector<Level> levels;
        int ownLevels = 0;
        std::vector<int> growing;  // joints that can be much larger than in the rest pose: then the soldier's full model is drawn
        int firstSoldier = 0, soldierLevels = 0;  // in levels: made here (addSoldierLevels), on the model's own textures
        std::vector<std::pair<int, int>> poseLevels;
    };
    std::vector<unsigned char> viewSkip_;  // draw(): this view's skipped draws (ModelFrame::viewCull)
    struct Draw {
        int model = -1;
        int tile = -1;  // 2D capture only
        int tileCells = 1;
        Mat4 bodyM, turretM, shadowM;
        float plane[4] = {0, 1, 0, 0};  // ground plane for projected shadows (normal, dot(normal, point))
        float house[3] = {1, 1, 1};
        float ps1Amb[4] = {};  // PS1 disc models: the house ambient (rgb, GTE back colour / 4096), [3] = 1 on (ps1Light)
        float flash = 0, alpha = 1;
        float emit = 0;     // emission strength (render::buildingGlow), 0 = the texture alpha is not emission
        // Build-up / selling (render/buildup_fx.hpp): cut height (world y), glow band (px; 0 = complete),
        // scan-line drift; buildK = how much stands (its shadow-map caster is squashed by it).
        float build[3] = {};
        float buildK = 1;
        float riseSink = 0;  // Rise from rock (render/building_rise.hpp): px the matrices are lowered (the shadows undo it)
        // Drop-in (render/building_dropin.hpp): model_vs skin.y = 1 + unfold (0 = off), skin.z = model height;
        // Assemble (render/building_assemble.hpp): skin.w = 1 + progress (0 = off).
        float unfold[3] = {0, 0, 0};
        bool turret = false;
        int palette = -1;   // first joint palette entry of the body / house parts (-1 = rest pose)
        int bodyPose = -1;  // GpuModel::bodyPoses index replacing the body (-1 = the body)
        // Walkable front rows (docs/3d-models.md "Walkable cells"): the stencil reference of this
        // draw, 1..255 = a building with units on its walkable cells / such a unit, 0 = none; a
        // building's walk = (x0, z0 of its top-left cell, mask of its walkable cells, min height).
        int walkRef = 0;
        float walk[4] = {};
        bool lod = false;  // GpuModel::lod* instead of the full parts (small on screen)
        // Running gear (render3d/model_drive.hpp): model_vs drive = (1 = on, odometer px, spin radians, 0).
        float drive[3] = {0, 0, 0};
        // Realistic grade (docs/3d-mode.md): the height (px) of the sand dust band over the model's foot, above
        // its ground plane (0 = none: flyers, cargo).
        float dustBand = 0;
        // The screen margin (view px) its collect cull used around its body matrix's origin (ModelFrame::viewCull).
        float cullReach = 400;
        // Vehicle wrecks (render3d/wrecks.hpp): a hulk's draw - model_fs dust.zw = (how charred 0..1; the ember
        // glow 0..1, or -(the share crumbled away)); 0, 0 = a live model. parts: 1 = body (+ house), 2 = turret
        // (a hulk's blown-off turret is a draw of its own).
        float wreck[2] = {0, 0};
        std::uint8_t parts = 3;
        Range piece;       // a fragment or workshop module in place of the whole body
        bool ghost = false;  // flyer motion's faint wing (body pose only: no house, no turret, no shadow)
        // A flyer or its cargo: model_fs reads the shroud where the view ray through each pixel meets the
        // flight ground (FU light.w 2), not straight below - the ground it is seen against, as in 2D.
        bool air = false;
        // A caster outside the camera, or a flyer over a shrouded cell (and its cargo).
        // The shroud on the receiving surface still decides where its shadow shows.
        bool shadowOnly = false;
        // setSilhouettes: an own ground unit - drawn last, its hidden parts painted flat first.
        bool silhouette = false;
        bool whole = false;  // it may show any side: carried, swallowed, falling
        bool shell = false;  // drawn as its shell* parts with back-face culling (sortDraws)
        bool intact = false;  // nothing of it is open, folded, cut away or see-through (sortDraws): a level can be culled too
        // Levels of detail (chooseLevel): 0 = the full model, k = GpuModel::levels[k - 1]; in the picture, the shadow map and the
        // camera's depth.
        std::int16_t level = 0, shadowLevel = 0, depthLevel = 0;
    };
    // Only the Reimagined workshops with a complete named rig opt in.
    // The animation belongs to this renderer. No visual unit goes into the world.
    struct BayRig {
        struct Joint { int node = -1; Vec3 pivot; };
        std::array<Joint, 29> joints{};
        bool heavy = false;
    };
    struct Bay {
        factory::Line line;
        factory::WorkLight lamp;
        std::uint32_t added = 0, last = 0;
        int building = -1;
        bool staged = false;
        float offset = 0;
    };
    struct Departure {
        int type = -1;
        Vec3 origin, forward;
        float offset = 0, length = 0, wide = 0;
        std::uint32_t born = 0;
    };
    struct ServiceRig {
        std::array<int, 12> nodes{};
        std::array<repair::Mount, 2> arms;
        std::array<BayRig::Joint, 8> fixtures;  // lamps W N E S, rails L R, anemometer and vane
    };
    struct ServiceBay {
        std::uint32_t added = 0, last = 0;
        int model = -1, palette = -1;
        Vec3 origin;
        std::array<float, 6> lower{}, request{};
        repair::Cycle cycle;
        repair::Visit visit;
        std::vector<repair::Traffic> traffic;
        std::array<repair::Points, 2> targets{};
    };
    struct ServiceOffset {
        std::uint32_t born;
        Vec3 offset;
    };
    std::unordered_map<int, ServiceOffset> serviceOffsets_;
    std::unordered_map<int, ServiceRig> serviceRigs_;
    std::unordered_map<int, std::array<repair::Surface, 2>> surfaces_;
    std::unordered_map<int, ServiceBay> serviceBays_;
    void sampleServices(std::size_t firstModel);
    void servicePad(const ModelFrame& f, const game::Building& b, const Draw& d);
    void serviceTraffic(const ModelFrame& f);
    void serviceUnit(const game::World& w, const game::Unit& u, const Draw& d);
    void finishServices(const ModelFrame& f);
    bool serviceLamp(const game::Building& b, int model, std::string_view name, Vec4& point) const;
    std::unordered_map<int, BayRig> workshop_;            // model -> glTF nodes
    std::unordered_map<int, std::array<factory::Layouts, 2>> modules_;  // model -> full/distant
    std::unordered_map<int, Bay> bays_;                     // building -> live order
    std::unordered_map<int, Departure> departures_;         // unit -> position on the launch ramp
    std::unordered_map<int, factory::Order> orders_;
    const game::World* factoryWorld_ = nullptr;
    std::uint32_t factoryTick_ = 0, factoryFrame_ = 0;
    void uploadFactory(int model, const GpuModel& g, bool unit, std::vector<std::uint32_t>& indices);
    bool equipped(const game::World& w, const game::Building& b) const;
    void beginFactories(const ModelFrame& f);
    void factoryDraw(const ModelFrame& f, const game::Building& b, Draw& d);
    bool leaveBay(const game::Unit& u, float& x, float& z, float& ground) const;
    // Animation (docs/3d-models.md "Animation"): per model, how the simulation's animation state
    // picks a pose.
    struct AnimInfo {
        std::unique_ptr<InfantryRig> rig;  // compatible infantry_kit skeletons only
        FrameMap frameMap;          // infantry: original art frame -> glTF animation / time / turn
        std::vector<int> frameAnim; // frameMap entries' animation indices (-1 = missing)
        int poseAnim = -1;          // the "pose" animation (pose k at time k / 24 s), -1 none
        int poseCount = 0;          // poses of poseAnim / bodyPoses
        struct Launch {
            std::array<int, 3> nodes{};
            std::vector<float> lift;  // per pose, rocket centre above the hatch in model pixels
        };
        std::unique_ptr<Launch> launch;  // extra key at the missile handoff
        std::vector<int> animFrames, levels;  // pose spec: building overlay frame / silo level -> pose
        // Unit art animation rows (the ornithopter's wing beat): pose = the row the 2D frame is
        // taken from (Unit::animFrame), from KEY_rowNN.glb variants, or through the spec's "rows"
        // (row -> pose of KEY_poseNN.glb; -1 = rest).
        bool rows = false;
        std::vector<int> rowPoses;
        // Flyer motion's wing beat (buildWingBeat): bodyPoses[beatFirst + k] = WingBeat phase k (blended
        // from rows 0 / 1 / 2), bodyPoses[ghostFirst + 0 / 1] = only the wing triangles at row 0's / row 2's
        // stroke end (the faint blur wings). -1 = none.
        int beatFirst = -1, ghostFirst = -1;
    };
    // How a unit's model is posed this frame (from the same state that picks its 2D frame).
    struct UnitPose {
        int anim = -1;      // skeleton animation, -1 = rest
        float time = 0;     // s
        int bodyPose = -1;  // body mesh variant
        bool framed = false;  // a frame-map entry: turn / shift / scale below replace the facing
        float actionFrame = -1;  // continuous timing before pose cache quantisation
        float yaw = 0, shiftE = 0, shiftN = 0, scale = 1, alpha = 1;
    };
    UnitPose unitPose(const game::Unit& u, int type, int model) const;
    // Flyer motion: the blended wing-beat poses of a model with unit art rows 0 / 2 as body mesh variants
    // (the ornithopter; loadVariants), appended to its bodyPoses.
    void buildWingBeat(int model);
    // Steps every drawn flyer's FlyerMotion once per frame (collect, before the draws).
    void updateFlyers(const ModelFrame& f, const game::World& w);
    // The flyer motion applied to a placement: body = translate(at) * yaw * (pivot) roll * pitch (pivot), + bob /
    // drift; nullptr = none for this unit.
    const FlyerMotion* flyerState(const game::Unit& u) const;
    // A carried unit's carryall (World::dragCargo), nullptr = none.
    const game::Unit* carrierOf(const game::World& w, const game::Unit& u) const;
    // Return the marked headroom and half-width, or zeroes on open ground.
    float doorHeight(const game::World& w, int side, float x, float z, float trail, float& halfWidth) const;
    // Step the displayed facing and return the per-soldier motion for a compatible infantry rig.
    InfantryMotion* easeInfantryYaw(const ModelFrame& f, const game::Unit& u, int type, int model, const UnitPose& pose);
    Mat4 framedPlacement(const game::Unit& u, int type, const UnitPose& p, const Vec3& at) const;
    void poseUnit(Draw& d, int mi, const UnitPose& p, InfantryMotion* motion,
                  const InfantryRig::Ground& ground, const InfantryRig::Ground& paving = {});
    void ageFacings();
    int buildingPose(const game::World& w, const game::Building& b, int model) const;
    // False when the pack has no variants for the key (the overlay pack then falls back to the main pack's).
    bool loadVariants(int model, const std::string& packDir, const std::string& key, const std::string& glbPath,
                      const GltfAdjust& adj);
    // The joint palette of (model, animation, time) in this frame's palette buffer (first entry);
    // poses are quantised to the original frames, so each is computed once and cached.
    int paletteFor(int model, int anim, float time);
    Mat4 missilePivot(int mi, float scale) const;
    void drawLaunch(Draw& palace, int side, float frame);
    // Smooth driving: the palette of a unit whose wheel nodes (wheel_* / sprocket_* / idler_*) are
    // turned by the distance it drove (on top of its animation pose, anim < 0 = rest); -1 = no wheels.
    // spin = the drawn heading turned so far (radians, + clockwise): wheels left / right of the
    // centre line turn by odometer -/+ spin * their lateral offset (they counter-turn on the spot).
    void buildWheels(int model);
    int wheelPalette(int model, int anim, float time, float odometer, float spin = 0);
    struct Wheels {
        bool built = false;
        std::vector<int> node;
        std::vector<float> rest, restInv;  // 16 floats per wheel: node space -> model space (rest) and back
        std::vector<float> radius;         // px
    };
    std::vector<Wheels> wheels_;  // per model (built on first use)
    // Building life (docs/3d-mode.md "Building life"; models_life.cpp): building nodes named turbine* / fan* /
    // rotor* / propeller* (spun by the building's power and health), anemometer* (spun by the wind), vane* (turned
    // into the wind, swinging gently), dish* / radar* (turning while the radar works), searchlight* (sweeping at night) and flag* (cloth strips chained
    // parent -> child, each hinged at its origin: a wave runs along the chain, the root leans downwind) turn about
    // their own axis (node local +Y by convention). Prepared at the upload (reads the body's vertices: the axis check, the vane's
    // tail); posed per frame through the joint palette, as the wheels.
    struct Spinner {
        int node = -1;
        int outer = -1;  // the spinner this one sits on (index into Life::spin), -1 none
        LifeKind kind = kLifePower;
        int axis = 1;       // node local axis 0 x, 1 y, 2 z
        float rate = 0;     // rad/s at full speed
        float phase = 0;    // rad (spinners of one building do not line up; a vane / root flag strip: its downwind turn)
        int depth = 0;      // flag strips: the position in its chain (0 = the root strip on the pole)
        float chain = 0;    // flag strips: the chain's wave phase (rad; shared by its strips)
        float rest[16] = {}, restInv[16] = {};  // node space -> model space (rest) and back
    };
    struct Life {
        bool built = false;
        bool dish = false;  // has a dish* / radar* spinner (replaces the original animation's stepped pose)
        std::vector<Spinner> spin;  // outer spinners first
        std::vector<int> owner;     // per node: the spinner moving it (itself or an ancestor), -1 none
    };
    std::vector<Life> life_;  // per model
    void buildLife(int model);
    // Per building (side * kLifePool + index): the integrated turn of its spinners and its turret's scan.
    static constexpr int kLifePool = 1000;
    struct LifeState {
        int type = -1;
        std::uint32_t timeAdded = 0;
        double phi = 0, phiW = 0, phiD = 0;  // integrated speed (s at full speed): power / wind spinners, dish
        float speed = 0, speedW = 0, speedD = 0;  // 0..1
        float turret = 0, idle = 0;   // turret scan offset (rad), seconds its game facing has not changed
        int facing = -1;
        // searchlight* (docs/3d-mode.md "Building life"): 0..1 sweeping (night), and its pose this frame in model
        // space (the palette entry; the anchors under it - fx_beam - move with it: buildingAnchors).
        float speedS = 0;
        bool searchValid = false;
        float searchM[16] = {};
    };
    std::vector<LifeState> lifeState_;
    bool lifeOff_ = false;    // D2K_BUILDING_LIFE_OFF=1
    double lifeClock_ = 0;    // real seconds of building life (frozen while paused)
    float lifeDt_ = 0;        // this frame's step
    float lifeNight_ = 0;     // 0 by day .. 1 at night (the time of day's lamp strength: the searchlights)
    std::uint32_t lifeTick_ = 0;
    float lifeStall_ = 0;
    void lifeFrame(const ModelFrame& f);
    // A building's life this frame: its palette (spinners; -1 none / not animated) and its turret's scan
    // offset (rad, added to the game facing). building = in build-up / selling / dropping in / assembling.
    int buildingLife(const game::World& w, int side, int index, const game::Building& b, int model, bool building,
                     bool turret, float& turretOff);
    std::vector<std::vector<DriveContact>> contacts_;  // per model: ground wheels / track loops (track marks)
    bool uploadPalette(SDL_GPUCommandBuffer* cmd);
    // Lazy reading (glTF packs): file / adjustment of a key, the parallel pre-read, one model, one type.
    std::string fileFor(const char* kind, const std::string& key) const;
    bool isOverlay(const std::string& file) const;
    GltfAdjust adjustFor(const std::string& file, const std::string& key) const;
    void readAhead(const std::vector<std::pair<std::string, std::string>>& want);
    void addDamaged(std::vector<std::pair<std::string, std::string>>& want) const;
    // adjustKey: the models.ini section (default: key; a damaged variant takes its intact model's).
    int getModel(const char* kind, const std::string& key, const std::string& adjustKey = {});
    void resolveUnit(int type);
    void resolveBuilding(int type);
    void finishModels(std::size_t first);
    // The types a world shows that are not read yet (needed), what loadPending reads at once and stream() in the background.
    struct Need {
        std::vector<int> units, buildings;
        int barracks = -1;  // a barracks type owned by an Emperor side, before EMPEROR_BARRACKS was looked for
        bool tank = false;  // the same for EMPEROR_COMBAT_TANK
        bool empty() const { return units.empty() && buildings.empty() && barracks < 0 && !tank; }
    };
    Need needed(const game::World& w, const sandworm::Sequence* breaches, bool shroud) const;
    void resolveNeed(const Need& n);
    // Reads the pending types the world shows now; true when models were added (uploaded next).
    bool loadPending(const game::World& w, const sandworm::Sequence* breaches, bool shroud = false);
    // The same without waiting. A batch of a few types is read and prepared by a private ModelRenderer on a worker
    // thread, sent to the GPU a few MB per frame, and then its models join this one's (adopt).
    void stream(const game::World& w, const sandworm::Sequence* breaches, bool shroud);
    struct Batch;
    std::unique_ptr<Batch> batch_;
    void adopt(Batch& b);
    bool streaming_ = false;
    std::uint32_t streamFrame_ = 0;
    bool part_ = false;                 // this is a batch's private loader
    std::atomic<bool> cancel_{false};   // (the game is closed: a batch stops reading)
    // upload() in three steps: the models read since the last page become vertices and texture levels (no GPU calls:
    // on the worker for a batch), go to the GPU (true = all of it is there), and leave only what picking needs.
    // Textures by zoom: sharpen() looks at the drawn models every few frames; those too coarse are read again from their
    // file on the worker and swapped in when all of their levels are there, those much too fine lose their top levels.
    void noteTextureNeed(const ModelFrame& f);
    // Is a world pixel so few real pixels wide that only the simpler versions of the model are drawn, also a little closer?
    bool farFromFull(const GpuModel& g, float px) const { return g.ownLevels && px * detail_ < kNearFull * g.levels[0].size; }
    // (The sheet of the soldiers is drawn once and kept: always from the full models.)
    bool drawsLevels() const { return !sheet_ || machineryOnly_; }
    void sharpen(const ModelFrame& f);
    void soften(GpuModel& g, int levels);
    std::vector<std::pair<std::string, std::string>> origin_;  // per model: its file and models.ini key
    struct Sharper;
    std::unique_ptr<Sharper> sharper_;
    struct Staged;
    static void stagePieces(Staged& st);
    std::unique_ptr<Staged> staged_;
    void buildPage();
    bool sendPage(std::uint32_t maxBytes, bool wait);
    bool wantedUnit(int i) const { return !wantSet_ || (std::size_t(i) < wantUnit_.size() && wantUnit_[std::size_t(i)]); }
    bool wantedBuilding(int i) const { return !wantSet_ || (std::size_t(i) < wantBld_.size() && wantBld_[std::size_t(i)]); }
    struct PreRead {
        bool ok = false, done = false;
        formats::Model3D m;
        std::string err;
    };
    std::map<std::string, PreRead> pre_;
    std::map<std::string, int> loadedFiles_;  // file -> model index (-1 = failed)
    std::string packDir_, root_, overlayRoot_;
    std::map<std::string, GltfAdjust> baseAdjust_, overlayAdjust_;
    // setPreviousPack: its main-pack part (prevRoot_) and Reimagined part (prevOverlayRoot_, only with an overlay).
    std::string prevRoot_, prevOverlayRoot_;
    std::map<std::string, GltfAdjust> prevAdjust_, prevOverlayAdjust_;
    std::set<std::string> prevBaseOnly_;
    bool underDir(const std::string& file, const std::string& root) const;
    std::vector<std::string> rUnitName_, rUnitKey_, rBldName_, rBldGroup_;  // the keys types are looked up by
    std::vector<std::uint8_t> unitPending_, bldPending_;  // in the pack, not read yet
    bool anyPending_ = false;
    std::vector<bool> fitted_;
    std::vector<std::array<float, 3>> fit_;  // per model: the footprint fit applied (scale, tx, tz)
    bool wantSet_ = false;
    std::vector<std::uint8_t> wantUnit_, wantBld_;
    std::size_t uploadedModels_ = 0;  // models_ [0, this) are on the GPU
    struct Page {
        SDL_GPUBuffer* vb = nullptr;
        SDL_GPUBuffer* ib = nullptr;
    };
    std::vector<Page> pages_;  // one per upload (the first frame, then each lazily read batch)
    void releaseGpu();
    // Memory accounting (render/mem_stats.hpp): re-counts the CPU copies (models_) and the GPU
    // textures / buffers into the global counters (the difference to what was counted before).
    void account();
    std::int64_t countedCpuGeom_ = 0, countedCpuImg_ = 0, countedGpuTex_ = 0, countedGpuBuf_ = 0;
    std::int64_t gpuTexBytes_ = 0, gpuBufBytes_ = 0;
    bool ensurePipelines(SDL_GPUDevice* dev, const ModelFrame& f);
    SDL_GPUTexture* makeWhite();
    void drawSite(const game::Building& b, const Draw& d, float p);
    void collect(const ModelFrame& f);
    // The scene pass's draw groups: 0 opaque, 1 blended (holograms, lift wells, or no opaque pipeline),
    // 2 translucent (stealth). sortDraws (once per frame, after collect) puts the draws in group order - draw() relies
    // on it - with the opaque ones grouped by (PBR maps, model) for fewer pipeline and buffer binds; the blended ones
    // keep their collect order.
    int drawGroup(const Draw& d) const {
        if (d.alpha < 1) return 2;
        return d.build[1] > 0 || (d.piece.count && d.build[2] < 0) || !meshOpaquePipe_ ? 1 : 0;
    }
    void sortDraws();
    // Can only the visible sides show (docs/3d-models.md "Visible sides")? A standing building, a unit on its own. Not what
    // is built up or sold, burning, in pieces, posed as another mesh or see-through: that is drawn whole, from both sides.
    bool shellOnly(const Draw& d) const;
    bool sheetSolid(const Draw& d) const;
    bool culled(const Draw& d, int level) const { return level ? d.intact : d.shell; }
    // How far (world px) any point of a draw can be from where another one drew it, 1e30 = it looks different. The joints are the
    // two draws' palettes, jointCount matrices each; gear: how far limbs, wheels and tracks have moved on the body (ModelAtlas::keepTiles).
    float drawnApart(const Draw& a, const float* jointsA, const Draw& b, const float* jointsB, float& gear) const;
    std::size_t jointCount(const Draw& d) const;
    // The part of an Enhanced sheet (world px from its corner; the shadow: of its right half) a draw can reach. False = not known.
    bool sheetBounds(const Draw& d, bool shadow, float lo[2], float hi[2]) const;
    // The Enhanced soldiers' level for a sheet with px texels per world px (kSoldierError in models.cpp).
    void chooseSoldierLevel(Draw& d, float px) const;
    // The caster of a drawn range (GpuModel::casts), or the range itself.
    static const Range& castRange(const GpuModel& g, const Range& drawn) {
        for (const auto& [from, cast] : g.casts)
            if (from.first == drawn.first && from.count == drawn.count) return cast;
        return drawn;
    }
    bool solid(const Draw& d) const { return d.level || gpu_[std::size_t(d.model)].solid; }  // (a level's sheet has no cut-outs)
    // (level: one of the draw's three)
    const Range& bodyRange(const GpuModel& g, const Draw& d, bool shell, int level) const {
        if (d.piece.count) return d.piece;
        if (level) return g.levels[std::size_t(level - 1)].body;
        if (shell) return d.lod ? g.lodShellBody : g.shellBody;
        return d.lod ? g.lodBody : d.bodyPose >= 0 ? g.bodyPoses[std::size_t(d.bodyPose)] : g.body;
    }
    const Range& turretRange(const GpuModel& g, const Draw& d, bool shell, int level) const {
        if (level) return g.levels[std::size_t(level - 1)].turret;
        if (shell) return d.lod ? g.lodShellTurret : g.shellTurret;
        return d.lod ? g.lodTurret : g.turret;
    }
    // The walkable cells of a building (tilesOccupiedAll but not tilesOccupiedSolid: units drive
    // over them), bit y * 4 + x; 0 for a building without a model.
    std::uint32_t walkMask(int buildingType) const;
    void addUnit(const ModelFrame& f, const game::World& w, int side, const game::Unit& u, int type, float height,
                 bool flying);
    // Vehicle wrecks: the hulks' draws (collect), and the pose a dying unit hands its hulk.
    void addWrecks(const ModelFrame& f);
    void addDevastators(const ModelFrame& f);
    void addSwallowed(const ModelFrame& f, const sandworm::Strike& strike, Vec3* sheetCentre = nullptr);
    // Pick-up crates (docs/3d-models.md "Crates"): the model "prop/CRATE" (built-in pack, an art pack may override
    // it), a little above the ground with a slow bob, a yaw per cell and the crate colour of its art image.
    void addCrates(const ModelFrame& f);
    int crateModel_ = -1;
    // Decoration props (render/decor_props.hpp; docs/decoration-props.md): the map's layer and the model per prop id.
    void addDecor(const ModelFrame& f);
    const render::decor::Layer* decor_ = nullptr;
    std::map<std::string, int> decorModel_;
    void poseWreck(const ModelFrame& f, const game::World& w, Wrecks::Hulk& h, const game::Unit* u);
    bool smallOnScreen(const ModelFrame& f, const GpuModel& g, const Vec3& at) const;
    // The level (or, for packs without .lods files, the simplified version) a draw at `at` uses. key: the object, the same every frame.
    void chooseLevel(const ModelFrame& f, Draw& d, const Vec3& at, std::uint64_t key);
    enum class Kind : std::uint8_t { Unit, Building, Prop, Hulk, Workshop };
    static std::uint64_t objectKey(Kind kind, int model, int side, int index) {
        return std::uint64_t(std::uint32_t(model)) << 32 | std::uint64_t(kind) << 28 | std::uint64_t(side & 15) << 24 | std::uint64_t(index & 0xFFFFFF);
    }
    // Which of a vehicle's levels is assembled in a workshop seen from afar.
    static int workshopLevel(const GpuModel& g) { return std::min(1, g.ownLevels - 1); }
    LevelMemory levelMemory_;
    float detail_ = 1, closest_ = 0;
    // Placement of an object's model this frame (also for the anchors): body / turret matrices.
    struct Walkout;
    bool unitPlacement(const Terrain& terr, const game::World& w, const game::Unit& u, int type, float height,
                       bool flying, Mat4& body, Mat4& turret, Mat4& tilt, Vec3& at, Walkout* path = nullptr) const;
    // Carried cargo (docs/3d-models.md "Carried cargo"): the simulation hangs a carryall's cargo 10 px under it,
    // less than a model's height, so the meshes overlapped. Render-only extra height (px) for a flyer drawn at
    // `height`: the carrier is lifted near the ground and the cargo lowered in the air, so the cargo's top stays
    // kHangGap under the carrier's belly. hangExtra = the separation missing for that carrier / cargo pair.
    float flyerHang(const game::World& w, const game::Unit& u, int type, float height) const;
    float hangExtra(int carrierType, int cargoType) const;
    float landingGround(const Terrain& terr, const game::World& w, const game::Unit& u, float& gx, float& gy) const;
    static void buildProfile(GpuModel& g, std::initializer_list<const formats::MeshPart*> parts);
    mutable std::unordered_map<std::uint32_t, float> hangPair_;  // hangExtra per carrier << 16 | cargo model
    mutable std::unordered_map<std::uint32_t, float> hangExtra_;  // per carrier: its last cargo's (lift-off)
    bool buildingPlacement(const Terrain& terr, const game::Building& b, Mat4& body, Mat4& turret, float& groundY) const;
    // Per building model: its low surfaces seen from above (groundOffset), model space.
    struct Deck {
        static constexpr float kRes = 2.0f;   // px per cell
        static constexpr float kCap = 8.0f;   // px: surfaces up to this high are walked / driven on
        float x0 = 0, z0 = 0;
        int w = 0, h = 0;
        std::vector<float> y;  // highest surface <= kCap per cell, -1 none
        // At boot scale a cell is as wide as the foot. Keep the actual
        // projected faces of a marked path, including any diagonal cut.
        struct Paver {
            float x, z, ux, uz, vx, vz;  // origin and inverse basis in plan
            float top, y, ay, by;         // highest point, origin and two rises
        };
        std::vector<std::vector<Paver>> paving;  // indexed by deck row, only for marked exits
        float step(float x, float z) const;
    };
    struct Walkout {
        const Terrain& terrain;
        const Deck* deck = nullptr;
        Vec3 origin{};
        float top(float x, float z) const;
    };
    // Per model: model-space boxes of the parts drawn with the body matrix (body + house) and with
    // the turret matrix (picking; built lazily). Empty box: lo > hi.
    struct PickBox {
        bool built = false;
        Vec3 bodyLo{1e30f, 1e30f, 1e30f}, bodyHi{-1e30f, -1e30f, -1e30f};
        Vec3 turretLo{1e30f, 1e30f, 1e30f}, turretHi{-1e30f, -1e30f, -1e30f};
        // Runs of consecutive triangles with their boxes (meshes are spatially coherent in file
        // order): the ray tests only the triangles of the runs whose box it crosses.
        struct Run {
            std::uint8_t part = 0;  // 0 body, 1 house, 2 turret
            std::uint32_t first = 0, count = 0;  // triangle (not vertex) indices
            Vec3 lo, hi;
        };
        std::vector<Run> runs;
    };
    mutable std::vector<PickBox> pickBoxes_;
    const PickBox& pickBox(int model) const;
    std::vector<Deck> decks_;  // per model (buildings only)
    // Per building model: its top surface seen from above (buildingSurface), model space; built lazily
    // (Deck layout, every surface, no cap; maxY = the tallest).
    struct Roof {
        static constexpr float kRes = 3.0f;
        float x0 = 0, z0 = 0, maxY = 0;
        int w = 0, h = 0;
        bool built = false;
        std::vector<float> y;  // highest surface per cell, -1 none
    };
    mutable std::vector<Roof> roofs_;
    const Roof& roof(int model) const;
    void buildDeck(int model);
    // The deck under (wx, wy) of the building on cell (cx, cy), only on the cells where the original
    // puts units on a building: a refinery's dock, a repair pad, a factory's exit cell (0 elsewhere).
    float deckAt(const game::World& w, float wx, float wy, int cx, int cy, Walkout* path = nullptr, float sole = 0,
                 bool* serviceDeck = nullptr) const;
    // Docking harvester (docs/3d-models.md "Docking"): the plan shift (px) that brings its unloading
    // pipe's nozzle (unit model anchor fx_nozzle, else the rear-most point of its last pose) onto the
    // refinery model's inlet (anchor fx_inlet*), eased in over the docking frames. False = none.
    bool dockOffset(const game::World& w, const game::Unit& u, int model, float gx, float gy, float& ox, float& oz) const;
    struct DockTip {
        bool valid = false;
        float x = 0, y = 0, z = 0;  // model px (facing 0)
    };
    std::vector<DockTip> dockTip_;  // per model (units with unloading poses)

    const formats::Templates& t_;
    const render::VehicleMotion* vm_ = nullptr;  // setVehicleMotion
    const render::Effects* fx_ = nullptr;         // setEffects
    const render::SmoothDrive* drive_ = nullptr;  // setSmoothDrive
    Wrecks* wrecks_ = nullptr;                    // setWrecks
    // The drawn body / turret facing of a unit in 32nds of a turn: eased between the simulation's
    // steps (Modern effects' Effects::unitVisual; ground vehicles), else the step itself.
    void drawnFacing(const game::Unit& u, int type, float& body, float& turret) const;
    const formats::HouseColours& colours_;
    Source source_ = Source::Sprites;
    std::vector<formats::Model3D> models_;   // CPU copies until uploaded
    std::vector<float> modelTop_;            // per model: highest vertex (world px above its ground)
    std::vector<int> unitModel_, buildingModel_;  // template -> model index, -1 none
    // Damaged models (docs/3d-models.md "Damaged models"): per building template, the Reimagined pack's
    // KEY_damaged.glb (-1 none); modelOf = the model drawn for a building now (damaged below half health).
    std::vector<int> buildingDamaged_;
    int modelOf(const game::Building& b) const;
    // House model overrides (docs/3d-models.md "Emperor barracks"): a barracks owned by an Emperor side (house 3)
    // draws the Reimagined pack's EMPEROR_BARRACKS (+ _damaged) when the pack has it - render only. Read the first
    // time such a barracks is seen (loadPending); houseOf_ = the sides' houses as of the last frame.
    std::array<int, 2> empBarracks_{-1, -1};  // intact, damaged (-1 none)
    // PS1 walls: the model per link frame (wall_f0 .. wall_f15; -1 none) and the world the frame is read from
    // (set by collect; re/notes/ps1-house-colour.md "Walls").
    std::array<int, 16> ps1Wall_{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    const game::World* frameWorld_ = nullptr;
    bool empTried_ = false;
    static constexpr int kEmperorHouse = 3;
    HouseUnitModel empTank_{kEmperorHouse};  // EMPEROR_COMBAT_TANK uses the Harkonnen rig and attachments
    int unitModelFor(int type, int side) const {
        if (type < 0 || type >= int(unitModel_.size())) return -1;
        return empTank_.select(type, side, houseOf_, unitModel_[type]);
    }
    std::array<int, 8> houseOf_{-1, -1, -1, -1, -1, -1, -1, -1};
    bool isBarracksType(int type) const;
    bool usesEmperorBarracks(const game::Building& b) const;
    bool resolveEmperorBarracks(int type);
    bool isBuildingModel(int mi) const {
        return mi >= 0 && (std::find(buildingModel_.begin(), buildingModel_.end(), mi) != buildingModel_.end() ||
                           std::find(buildingDamaged_.begin(), buildingDamaged_.end(), mi) != buildingDamaged_.end() ||
                           mi == empBarracks_[0] || mi == empBarracks_[1]);
    }
    std::vector<std::string> keyUnitName_, keyUnitGroup_, keyBldName_, keyBldGroup_;  // setModelKeys
    // GPU.
    SDL_GPUDevice* dev_ = nullptr;
    SDL_GPUTextureFormat colorFmt_ = SDL_GPU_TEXTUREFORMAT_INVALID, depthFmt_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUSampleCount samples_ = SDL_GPU_SAMPLECOUNT_1;
    int aniso_ = 1;
    SDL_GPUGraphicsPipeline* meshPipe_ = nullptr;
    // The same without blending (opaque draws: no stealth, no build-up hologram) - blended
    // fragments are never hidden-surface-removed on tile GPUs (Apple): what lies under an opaque
    // model would be shaded too.
    SDL_GPUGraphicsPipeline* meshOpaquePipe_ = nullptr;
    SDL_GPUGraphicsPipeline* shadowPipe_ = nullptr;
    SDL_GPUGraphicsPipeline* projShadowPipe_ = nullptr;
    SDL_GPUGraphicsPipeline* silPipe_ = nullptr;  // setSilhouettes (null: the shader or pipeline failed - none drawn)
    bool silOn_ = false;
    int silSide_ = -1;
    // The cells within two of a building's art box (collect, with silOn_): only units there get a silhouette - the
    // pass is meant for what buildings hide, not for a hull sunk into rocks or clutter.
    std::vector<std::uint8_t> silNear_;
    int silNearW_ = 0;
    SDL_GPUGraphicsPipeline* depthPipe_ = nullptr;  // sun shadow map casters (created on first use)
    SDL_GPUGraphicsPipeline* viewDepthPipe_ = nullptr;  // the same without the depth bias (camera depth)
    SDL_GPUGraphicsPipeline* walkPipe_ = nullptr;   // walkable cells' parts, stencil != the unit's (null: no stencil)
    // With back-face culling, for Draw::shell: as meshOpaquePipe_, pbrOpaquePipe_, depthPipe_ and viewDepthPipe_.
    SDL_GPUGraphicsPipeline* meshShellPipe_ = nullptr;
    SDL_GPUGraphicsPipeline* pbrShellPipe_ = nullptr;
    SDL_GPUGraphicsPipeline* depthShellPipe_ = nullptr;
    SDL_GPUGraphicsPipeline* viewDepthShellPipe_ = nullptr;
    SDL_GPUGraphicsPipeline* walkShellPipe_ = nullptr;  // the same for walkPipe_ and pbrWalkPipe_ (Draw::level)
    SDL_GPUGraphicsPipeline* pbrWalkShellPipe_ = nullptr;
    // The first two with shaders that cannot discard pixels, for GpuModel::solid (tile GPUs then skip all that lies under
    // such a model, the others test the depth before they shade).
    SDL_GPUGraphicsPipeline* meshSolidPipe_ = nullptr;
    SDL_GPUGraphicsPipeline* pbrSolidPipe_ = nullptr;
    // The same three with model_pbr_fs (Reimagined models with PBR maps; created with the others).
    SDL_GPUGraphicsPipeline* pbrPipe_ = nullptr;
    SDL_GPUGraphicsPipeline* pbrOpaquePipe_ = nullptr;
    SDL_GPUGraphicsPipeline* pbrWalkPipe_ = nullptr;
    bool pbrBuilt_ = false;   // the pipelines were made for models with PBR maps
    std::string overlayDir_;  // setOverlayPack
    std::string previousDir_;  // setPreviousPack
    int previousModels_ = 0;   // models taken from the previous pack by the last load()
    TexCaps texCaps_;         // setTextureCaps
    int overlayModels_ = 0;   // models taken from the overlay pack by the last load()
    float lodPxPerTile_ = 44.0f;  // a model with a simplified version uses it below this many screen px per tile
    // model_pbr_fs tuning (D2K_PBR="normal green spec env ao"): see models.cpp ModelPbrU.
    float pbrK_[8] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0, 0, 0};
    SDL_GPUTextureFormat depthPipeFmt_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUSampler* nearest_ = nullptr;
    SDL_GPUSampler* linear_ = nullptr;
    SDL_GPUTexture* white_ = nullptr;
    // Indexed meshes (pages_): the glTF loader gives triangle lists with every corner its own vertex; the
    // upload shares equal corners (a ~13k-triangle tank: ~3x fewer vertices to shade, twice a frame).
    std::vector<GpuModel> gpu_;
    bool pipelineFailed_ = false;
    std::vector<Draw> draws_;
    bool dropIn_ = false;
    bool rise_ = false;  // setRise
    float riseProgress(const game::Building& b) const;  // Rise from rock: build-up / sale progress, else < 0
    // The time into the next tick of the last collected frame (the drop-in pose between ticks).
    mutable float tickFrac_ = 0;
    // The share of the current simulation tick that has passed in real time (the frame time against the measured
    // tick period): a building's death fade moves every frame, not once per tick.
    float smoothTickFrac_ = 0;
    double tickClock_ = 0, tickStart_ = 0, tickPeriod_ = 0.05;
    std::uint32_t tickSeen_ = 0xFFFFFFFFu;
    // collect(): the fade of the flyer being added at the edge of the shroud (addUnit multiplies the alpha).
    float flyerFade_ = 1;
    // smoke3: each world flyer's fade eased over time (no pops when it crosses the shroud's / storm's edge) and its shadow
    // switched with hysteresis. Key: side << 16 | unit index.
    struct FlyerFadeState {
        float v = 0, t = 0;
        bool shadow = false;
    };
    std::unordered_map<std::uint32_t, FlyerFadeState> flyerFades_;
    // Drop-in progress of a building (buildupProgress at tickFrac_) when its model drops in, else < 0.
    float dropInProgress(const game::Building& b) const;
    // Assemble: the parts per model (buildings), the setting, the buildings drawn finished although in
    // build-up (they stood when the renderer first saw the world / after settle()).
    std::vector<AssemblyPlan> assembly_;
    bool assemble_ = false, onSite_ = false;
    int siteKit_ = -1;
    bool settleNext_ = true;
    struct Settled {
        int side = 0, index = 0, type = 0, tileX = 0, tileY = 0;
    };
    std::vector<Settled> settled_;
    bool isSettled(int side, int index, const game::Building& b) const;
    void updateSettled(const game::World& w);
    // Assemble progress of building (side, index) when its model assembles this frame, -2 when it is
    // settled (drawn finished), else -1.
    float assembleProgress(int side, int index, const game::Building& b) const;
    // Animation.
    std::vector<AnimInfo> anim_;  // per model
    std::vector<std::uint8_t> dying_;  // per side x kMaxObjectsUnlimited slots: a building seen in its death (state 17, timer >= 2)
    std::vector<std::uint8_t> glowBlink_;  // per model: models.ini glow = blink (1) | pulse (2)
    // Infantry frame-map poses blend towards the next frame of their strip by the 3-tick frame counter and the
    // tick phase (setTickPhase): the walk cycle runs continuously at any GameSpeed. D2K_MODERN_ANIM=0: the
    // original's steps (one pose per 2D frame).
    bool smoothAnim_ = true;
    bool smoothMotion_ = true, gaitOn_ = true;  // Smooth motion and D2K_INFANTRY_GAIT
    float tickPhase_ = 0;         // setTickPhase
    float infantryScale_ = 1;     // setInfantryScale
    bool infantrySprites_ = false;  // setInfantrySprites
    bool spriteInfantry(int type) const;  // infantrySprites_ and an infantry type: drawn as a sprite
    // Infantry: the drawn yaw per unit (side << 16 | index), eased towards the frame map's (8 directions: a
    // turn was a 45 degree snap). Updated by addUnit, read by unitPlacement.
    struct InfantryYaw {
        std::unique_ptr<InfantryMotion> motion;
        float east = 0, north = 0, scale = 1;
        float yaw = 0;
        double time = 0;
        int type = -1;
        std::uint32_t seen = 0;
    };
    std::uint32_t facingFrame_ = 0;
    std::unordered_map<std::uint32_t, InfantryYaw> infantryYaw_;
    // Flyer motion (setFlyerMotion): per flyer (side << 16 | index) its motion state; the render clock it runs on
    // (seconds, stands still while the game is paused) and the game clock it last saw.
    struct FlyerEntry {
        FlyerMotion m;
        int type = -1;
        std::uint32_t frame = 0;
    };
    std::unordered_map<std::uint32_t, FlyerEntry> flyers_;
    bool flyerMotionOn_ = false;
    bool flyRunning_ = true;
    double flyClock_ = 0;
    std::uint32_t flyFrame_ = 0;
    bool animOff_ = false;        // D2K_ANIM_OFF=1: rest poses only (measurements)
    PoseCache poses_;  // (model, anim, time) -> palette
    std::int64_t countedPoses_ = 0;
    void beginPalettes();  // a new frame: no palette is uploaded yet, poses nobody uses any more go
    std::unordered_map<std::uint64_t, int> frameSlots_;                // this frame: key -> first entry
    // Changes with everything a model is drawn from: a page or a texture that came, was replaced or is still on its way.
    std::uint32_t lookEpoch_ = 0;
    std::vector<float> paletteData_;                                   // this frame's palette (16 floats each)
    SDL_GPUBuffer* palette_ = nullptr;                                 // vertex storage buffer 0
    LightGridBuffer lightFallback_;  // fragment storage buffer 0 when the frame has no light grid
    SDL_GPUTransferBuffer* paletteTb_ = nullptr;
    std::uint32_t paletteCap_ = 0;  // matrices
};

}  // namespace d2k::render3d
