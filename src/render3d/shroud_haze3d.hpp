#pragma once
// The 3D "Sandstorm" shroud (docs/3d-mode.md "Sandstorm shroud"; Settings::shroudLook, render/shroud_haze.hpp): after
// the scene pass, one full-screen pass (haze3d_fs, render3d/haze_msl.hpp) over the resolved scene. Each pixel's
// darkness is that of the surface it shows - from a half-size depth of the scene (terrain, rocks, models: the
// ambient occlusion's pre-pass when that runs, else the same draws into this class's own depth), its world position
// -> the shroud mask there with the lit shaders' own rule (shroudAt) - and the storm's pattern comes from where the
// view ray meets a flat plane, never from the terrain: no cliff, height or parallax can show through. While the pass
// runs (ready(), asked before the scene is drawn; PointLightsU::storm) the lit shaders darken only the innermost
// part of the shroud's soft band (shroudLit: black under full shroud as ever) and the pass's edge (hazeFront) covers
// the rest - lit ground between its dust: it keeps (1 - coverage) / (1 - that darkness) of the scene and adds the
// storm times its coverage; towards full darkness it replaces the scene (alpha 0 -> 1 over darkness 0.8 .. 0.98): a
// fully shrouded pixel is the storm alone. Objects on fully shrouded cells are not drawn at all (docs/3d-mode.md
// "Shroud and the map edge"), so they are in neither the scene nor the depth.

#include "render/shroud_haze.hpp"
#include "render3d/haze_textures.hpp"
#include "render3d/math3d.hpp"

#include <SDL3/SDL.h>

#include <functional>
#include <memory>

namespace d2k::render3d {

class ShroudHaze3D {
public:
    explicit ShroudHaze3D(SDL_GPUDevice* dev) : dev_(dev) {}
    ~ShroudHaze3D();
    ShroudHaze3D(const ShroudHaze3D&) = delete;
    ShroudHaze3D& operator=(const ShroudHaze3D&) = delete;

    // This class's own half-size depth for a scene target of w x h (used when the ambient occlusion's pre-pass does
    // not run), in depthFmt (the depth-only pipelines' format). nullptr when the device cannot sample it.
    SDL_GPUTexture* ensureDepth(int w, int h, SDL_GPUTextureFormat depthFmt);
    // smoke2: a full-size depth of the scene (w x h) for the sand smoke's joint upsampling and the base's silhouettes.
    SDL_GPUTexture* ensureDepthFull(int w, int h, SDL_GPUTextureFormat depthFmt);

    struct View {
        Vec3 eye, fwd, right, up;      // the camera
        float tanX = 1, tanY = 1;      // tan of half the horizontal / vertical field of view
        float ndcShiftX = 0;           // a stereo eye's off-axis projection: its NDC x shift (Camera3D::ndcShiftX; 0 mono)
        int slot = 0;                  // the view (Renderer3D::drawView's slot: 0 mono / the left eye, 1 the right eye)
        float zNear = 1, zFar = 1000;  // the projection's planes
        float viewW = 1, viewH = 1;    // the scene's viewport in its target (px)
        float depthTexW = 1, depthTexH = 1, depthScale = 0.5f;  // the depth texture's size, its px per scene px
        float planeY = 0;              // the haze plane's height (world px)
        float voidDark = 1;            // darkness where nothing was drawn (beyond the map's land)
        bool edgeFade = true;          // the terrain's 8 px fade into black at the map edge (no world beyond)
        float edge[4] = {};            // PointLightsU::edge (the world beyond the map; x 0 = off)
        float edgeHeightFall = 0;      // draw(): the edge's dust thins with the surface's height over planeY (px; 0 = off)
        float edgeWiden = 1;           // draw(), the sand smoke's base: the edge ramp's widening (shallow views)
        // The volumetric storm (drawVolume; docs/3d-mode.md "Volumetric sandstorm"):
        float mapW = 0, mapH = 0;      // the map's size (world px)
        // The terrain's height at world (x, z) and a counter that changes whenever it does (the dust map's ground; read
        // again at most every 2 s after a change).
        std::function<float(float, float)> groundAt;
        int groundGen = 0;
        float eyeAboveGround = -1;    // the camera's height over planeY when known exactly (else eye.y - planeY)
        float marchLo = -96, marchHi = 200;  // the march's slab round the camera's ground height (px)
        float scaleH = 34;             // the dust's scale height above the ground (px; ~1 cell)
        float plumeExtra = 1.2f;       // a plume's scale height: scaleH x (1 + this)
        float gain = 1.25f;            // density gain over v5's column coverage (the noise thins it on average)
        Vec3 sunDir{0, 1, 0};          // towards the light (unit)
        float shadowProbe = 22;        // the self-shadow probe's length towards it (px)
        float noisePeriod = 300;       // the 3D noise's period (px)
        float rise = 3.0f;             // the smoke's rise (px per second of the storm's local time)
        float warp = 1.3f;             // the noise's domain warp
        float drift = 8.0f;            // its drift with the storm's wind (px/s per unit of v5's drift)
        int steps = 12;                // the march's steps
        float sunUp = 0.64f;           // the light's height (sin of its elevation)
        bool jitter = true;            // the march's interleaved-gradient-noise jitter (a new offset every frame)
        bool temporal = true;          // the temporal resolve (reprojected history, neighbourhood clamp)
        float historyWeight = 0.12f;   // the new frame's weight in it
        // The sand smoke (drawPuffs; docs/3d-mode.md "Sand smoke"):
        float camDist = 1000;          // the camera's distance to its look-at point (px)
        float puffSpacing = 52;        // the world grid's slot spacing (px)
        int puffLives = 2;             // lifecycles per slot
        float puffRMin = 54, puffRMax = 108;  // a puff's radius (px; deep in the storm)
        float puffTop = 136;           // the tallest puff's height above its ground (px)
        float puffLifeMin = 14, puffLifeMax = 26;  // its life (s)
        float puffAlpha = 1.0f;        // the alpha gain
        float puffSoft = 0.5f;         // the soft-particle fade (x radius)
        // smoke2: the full-resolution depth (drawPuffs' depthFull; its size) and the shroud mask's texels + the frame's
        // time for the puffs' time-eased mask.
        float fullTexW = 0, fullTexH = 0;
        int maskW = 0, maskH = 0;
        float dt = 0;
        bool maskSnap = false;         // the shroud mask snapped this frame: the eased copy restarts from it
        int puffMax = 40000;           // the most puffs one frame draws (a safety cap: the largest map needs ~16000)
    };
    // Whether the pass can run on a scene of format sceneFmt (makes its pipeline, samplers and noise textures on the
    // first call). Asked BEFORE the scene is drawn: only then may the lit shaders leave the shroud's soft band to
    // this pass (PointLightsU::storm).
    bool ready(SDL_GPUTextureFormat sceneFmt);
    // The pass: blends the haze over `scene` (format sceneFmt). False when the pipeline is not available.
    // eased: the sand smoke's time-eased mask (easeMask) - its base's storm follows the larger of the two (nullptr: the mask).
    bool draw(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* scene, SDL_GPUTextureFormat sceneFmt, SDL_GPUTexture* depth,
              SDL_GPUTexture* mask, const render::HazeLook& look, const View& v, SDL_GPUTexture* eased = nullptr);
    // The sand smoke: this frame's time-eased copy of the mask (call before draw / drawPuffs; View::maskW / H / dt / maskSnap).
    SDL_GPUTexture* easeMask(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* mask, SDL_GPUTextureFormat sceneFmt, const View& v);

    // The volumetric storm (3D Reimagined): the dust map, the half-resolution march through the dust layer and the
    // full-resolution composite (render3d/haze_msl.hpp kHaze3dVol) instead of draw(). readyVolume() as ready(); false:
    // use draw(). `depth` must be the half-size depth draw() would use (its size: View::depthTexW / H).
    bool readyVolume(SDL_GPUTextureFormat sceneFmt);
    bool drawVolume(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* scene, SDL_GPUTextureFormat sceneFmt, SDL_GPUTexture* depth,
                    SDL_GPUTexture* mask, const render::HazeLook& look, const View& v);

    // The sand smoke (3D Reimagined default): world-anchored soft puffs over the shrouded ground, drawn after draw() (the
    // opaque flat base) - half-resolution impostors blended order-independently, then composited over `scene`. `depth`
    // as for drawVolume. False when unavailable (the flat base alone stays).
    bool readyPuffs(SDL_GPUTextureFormat sceneFmt);
    // depthFull: the full-size depth (View::fullTexW / H; nullptr: the half-size `depth` is used for everything).
    bool drawPuffs(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* scene, SDL_GPUTextureFormat sceneFmt, SDL_GPUTexture* depth,
                   SDL_GPUTexture* depthFull, SDL_GPUTexture* mask, const render::HazeLook& look, const View& v);
    int lastPuffCount() const { return puffCount_; }

private:
    bool ensureVolumeTargets(int mapTexW, int mapTexH, int volW, int volH, int slot);
    bool uploadVolumeInputs(SDL_GPUCommandBuffer* cmd, const View& v, float originX, float originZ, int mapTexW, int mapTexH, float k);
    SDL_GPUTexture* noise3d_ = nullptr;  // the smoke's tiling 3D noise (64^3 R8)
    SDL_GPUTexture* height_ = nullptr;   // the terrain's height over the dust map's area (R16: (h + 64) / 512)
    SDL_GPUSampler* repeat3_ = nullptr;
    int heightW_ = 0, heightH_ = 0, heightGen_ = -1;
    Uint64 heightAt_ = 0;
    SDL_GPUDevice* dev_;
    SDL_GPUGraphicsPipeline* mapPipe_ = nullptr;
    SDL_GPUGraphicsPipeline* volPipe_ = nullptr;
    SDL_GPUGraphicsPipeline* compPipe_ = nullptr;
    SDL_GPUTextureFormat compFmt_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTexture* dust_ = nullptr;  // the dust map (RGBA8, world space)
    SDL_GPUTexture* vol_ = nullptr;   // the march (RGBA16F, half resolution)
    // Its temporal resolve, one per view slot (View::slot): a stereo eye reprojects only its own history.
    struct History {
        SDL_GPUTexture* tex[2] = {};  // ping-pong (RGBA16F, half resolution)
        int w[2] = {}, h[2] = {};
        int cur = 0;
        bool valid = false;           // tex[cur] holds last frame's result for the same view size
        double prevEye[3] = {};       // last frame's camera (world; y absolute)
        Vec3 prevFwd{}, prevRight{}, prevUp{};
        float prevTanX = 1, prevTanY = 1, prevShift = 0;
        unsigned frame = 0;           // the march's jitter
    };
    History hist_[2];
    SDL_GPUGraphicsPipeline* resPipe_ = nullptr;
    int dustW_ = 0, dustH_ = 0, volW_ = 0, volH_ = 0;
    bool volFailed_ = false;
    // The sand smoke.
    SDL_GPUGraphicsPipeline* puffPipe_ = nullptr;
    SDL_GPUGraphicsPipeline* puffCompPipe_ = nullptr;
    SDL_GPUTextureFormat puffCompFmt_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTextureFormat revealFmt_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTexture* puffAccum_ = nullptr;   // OIT: premultiplied colour x weight, weight (RGBA16F, half resolution)
    SDL_GPUTexture* puffReveal_ = nullptr;  // OIT: the revealage (R16F)
    int puffW_ = 0, puffH_ = 0, puffCount_ = 0;
    SDL_GPUGraphicsPipeline* smPipe_ = nullptr;
    SDL_GPUGraphicsPipeline* zloPipe_ = nullptr;
    SDL_GPUTexture* puffZlo_ = nullptr;    // the resolve's depth per low-res texel (R32F)
    SDL_GPUTexture* smooth_[2] = {};       // the puffs' time-eased mask, ping-pong (RGBA16F, the mask's texels)
    int smW_ = 0, smH_ = 0, smCur_ = 0;
    bool smValid_ = false;
    SDL_GPUTexture* easedFrame_ = nullptr;  // this frame's eased mask (easeMask), nullptr = none
    SDL_GPUTexture* depthFull_ = nullptr;  // the full-size depth (ensureDepthFull)
    int dfW_ = 0, dfH_ = 0;
    SDL_GPUTextureFormat dfFmt_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    bool puffFailed_ = false;
    SDL_GPUGraphicsPipeline* pipe_ = nullptr;
    SDL_GPUTextureFormat pipeFmt_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUSampler* nearest_ = nullptr;
    SDL_GPUSampler* linear_ = nullptr;
    std::unique_ptr<HazeTextures> noise_;  // the pattern's noise textures (render3d/haze_textures.hpp)
    SDL_GPUTexture* depth_ = nullptr;
    SDL_GPUTextureFormat depthFmt_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    int dw_ = 0, dh_ = 0;
    bool failed_ = false, depthFailed_ = false;
};

}  // namespace d2k::render3d
