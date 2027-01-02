#pragma once
// The "Sandstorm" shroud look (Settings::shroudLook; docs/enhanced-graphics.md "Sandstorm shroud"): Enhanced 2D and
// 3D draw the unexplored ground under an opaque storm of wind-blown dust instead of black (a haboob's brown wall of
// sand and dust, slow and heavy - not sky clouds, no pale streaks: owner 2026-11-27). Render only, never in
// Graphics: Original; the minimap / radar keep the black shroud.
//
// The look is one shader function (hazePattern in render3d/haze_msl.hpp / shaders.hlsl) of a point on the ground
// plane, fed by two small noise textures (render/haze_noise.hpp); this file holds its parameters (HazeLook: the
// time of day's dust tones and light, the one wind, the clock; the lightning and the small gusts are added by
// render/storm_lightning.hpp / storm_gusts.hpp) and the 2D draw: the soft shroud mask (render/soft_shroud.*) drawn
// through a custom fragment shader of SDL's GPU renderer (haze2d_fs) over the whole view - the storm with the edge's
// coverage as alpha (the shaders' edge block, kept apart from the pattern: the storm ends in stages - a thinning
// body, a broken zone of clumps, veils, loose sand - measured from the mask's darkness), so it covers fully where
// the black overlay was black (nothing under it shows), thins out over the mask's soft band and a few cells
// downwind, and goes on beyond the map's edges. The 3D pass is render3d/shroud_haze3d.*.
//
// Without the GPU renderer's custom shaders (another renderer, Direct3D 12 with SDL 3.4: render3d/gpu.hpp
// gpuRenderStateOk; or forced with D2K_HAZE_NO_SHADER=1) it draws the shader-free twin instead: the pattern's parts
// as tiling textures baked on the CPU from the same noise (the big shapes' and the medium clouds' tone from their
// density - re-baked when the light turns -, warm patches, the fine turbulence, the sand's granular mottling and dark
// specks, the slow surges), scrolled along the wind at their own speeds, tinted by the vertex colour, composed in a view-sized target
// that first receives the edge's coverage as its alpha - the storm's body (the mask to the fourth power: 1 only
// where the mask is 1), over it a soft threshold of the mask times a clump noise (the body thinning out, then
// separate clumps) and the veils blown downwind (copies of the mask shifted along the wind, broken into streaks; the
// small gusts' puffs), both prepared in a second, scratch target - and is then built up with ADD / MUL only - modes
// that keep the destination alpha on every SDL renderer (GPU, D3D11/12, Metal, OpenGL, Vulkan, software) - plus the
// edge's veil tone (a custom blend with the target's alpha, where supported), and finally drawn
// over the view with plain alpha blending: storm x coverage + scene x (1 - coverage), as the shader (fully dark: the
// storm alone). Pattern (initTextures / bakeRelief / drawPattern) and edge (drawTextures) are kept apart. draw
// returns false (the caller draws black) only if even that cannot be set up.

#include "render/block_mask.hpp"
#include "render/haze_look.hpp"

#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace d2k::render3d {
class HazeTextures;
}

namespace d2k::render {

struct SceneLight;

// The look for the frame: dust colours for the light (nullptr / identity = Classic day), the wind, the clock
// (seconds; wrapped by the caller), the map's size in px. baseSun: the view's own sun (unit, towards it; x east,
// y up, z south) that the light's time of day turns - nullptr = the 2D art's (north-west, 40 degrees up).
HazeLook hazeLook(const SceneLight* light, double clock, float mapW, float mapH, const float* baseSun = nullptr);
// D2K_HAZE_CLOCK=<s> (tuning, recordings, lightning stills): where the haze clocks start; 0 without it.
double hazeClockStart();

class ShroudHaze2D {
public:
    explicit ShroudHaze2D(SDL_Renderer* r);
    ~ShroudHaze2D();
    ShroudHaze2D(const ShroudHaze2D&) = delete;
    ShroudHaze2D& operator=(const ShroudHaze2D&) = delete;

    // Draws `mask` (alpha = darkness, linear filtering; the whole texture covers the map, `dst` on screen) as the
    // haze: through the haze shader, or without it the texture twin (see above). `view`: the battlefield's rect -
    // with look.map[2] set the storm fills all of it, also beyond the map's edges (the clip rect is lifted to the
    // view for the draw); else only the map is drawn. False (nothing drawn): neither path is available.
    // blocks: the parts of the view the storm can show in (render/block_mask.hpp); null = all of it. Only the shader path
    // uses them, and only with the storm beyond the map.
    // deep(x0, y0, x1, y1): whether the mask is fully dark all over that part of the view: the storm is opaque there and is
    // drawn without blending.
    bool draw(SDL_Texture* mask, const SDL_FRect& dst, const SDL_FRect& view, const HazeLook& look,
              const std::vector<BlockRect>* blocks = nullptr, const std::function<bool(int, int, int, int)>& deep = {});
    // The texture the finished view is multiplied by (Effects::postTexture), for the next draw() to do over the storm; only
    // where takesPost() (the shader in steps, as of the last draw).
    void setPost(SDL_Texture* post);
    bool takesPost() const { return stepped_; }
    // How far the shader's edge warp (hazeEdgeWarp) bends the look-up point within the map-pixel rectangle: bounds.
    static WarpRange warpRange(const HazeLook& look, float x0, float y0, float x1, float y1);
    // Whether the haze shader runs (decided on the first call): the ground beyond the map (MapRenderer::
    // drawBeyondGround, look.map[2] = 2) needs the shader's distance-thickening storm.
    bool shaderPath();

    // Shader-free path only. Read the red channel of the same CPU mask,
    // tint remembered ground first and then lay the dense storm on top.
    bool drawExplored(const std::vector<std::uint32_t>& pixels, int tw, int th, const SDL_FRect& dst, const SDL_FRect& view,
                      const HazeLook& look);

private:
    struct Mips {
        SDL_Texture* t[4] = {};  // a fine layer and its half-size levels
    };
    bool init();
    bool initTextures();
    void bakeRelief(const HazeLook& look);
    bool makeMips(Mips& m, std::vector<std::uint32_t> px, int n);
    static void freeMips(Mips& m);
    static SDL_Texture* level(const Mips& m, double texelsPerPx, const HazeLook& look);
    bool drawTextures(SDL_Texture* mask, const SDL_FRect& dst, const SDL_FRect& view, const HazeLook& look);
    void drawPattern(const SDL_FRect& area, const SDL_FRect& dst, const HazeLook& look);
    void drawLayer(SDL_Texture* tex, const SDL_FRect& area, const SDL_FRect& dst, const HazeLook& look, const double ax[2], double perA,
                   double perC, double drift, SDL_BlendMode blend, const float rgb[3], float alpha, double offU = 0, double offV = 0);
    SDL_Renderer* r_;
    SDL_GPUDevice* dev_ = nullptr;
    SDL_GPUShader* shader_ = nullptr;
    SDL_GPURenderState* state_ = nullptr;
    std::unique_ptr<render3d::HazeTextures> noise_;  // the shader's noise textures
    bool tried_ = false, ok_ = false;
    // The shader in steps (haze2dslow_fs, haze2dbody_fs, haze2dfine_fs in render3d/shaders.hlsl): the storm's slow fields at
    // an eighth of the view, its body at a quarter, the edge and the grain per pixel. False: not available, haze2d_fs does
    // it all.
    static constexpr int kSlowDiv = 8, kBodyDiv = 4;
    bool prepareSlow(SDL_Texture* mask, const SDL_FRect& dst, const SDL_FRect& view, const HazeLook& look,
                     const std::vector<BlockRect>* blocks);
    void freeSlow();
    SDL_GPUShader *slowShader_ = nullptr, *bodyShader_ = nullptr, *fineShader_ = nullptr;
    SDL_GPURenderState *slowState_ = nullptr, *bodyState_ = nullptr, *fineState_ = nullptr;
    SDL_GPUSampler* clamp_ = nullptr;
    static constexpr int kSlowTargets = 6;
    SDL_Texture* slow_[kSlowTargets] = {};  // two of the slow fields, two of the body, the edge, the clear discs
    // What haze2dfine_fs takes from its vertices at map px (x, y): the twin of hzMotion, HzSlow's mH and hazeGust.
    struct SlowVertex {
        SDL_FColor motion;  // xyz (x without the clock's mean)
        SDL_FPoint shape;   // the height, the surges
    };
    static SlowVertex slowAt(const HazeLook& look, float x, float y);
    std::vector<SlowVertex> grid_;
    int slowW_ = 0, slowH_ = 0;
    bool stepped_ = false;  // the last draw went in steps (or there was nothing to draw)
    SDL_Texture* post_ = nullptr;
    SDL_GPUTexture* boundPost_ = nullptr;  // in fineState_
    bool slowTried_ = false, slowOk_ = false;
    std::vector<SDL_Vertex> verts_;
    std::vector<int> index_, deepIndex_;
    std::vector<BlockRect> nearRects_;
    std::vector<std::uint8_t> near_;  // prepareSlow: the squares the targets are needed in
    // The shader-free path: the baked layers (shroud_haze.cpp initTextures / bakeRelief) and the view-sized target.
    SDL_Texture* bigPos_ = nullptr;     // the big shapes' lighter tone (thin dust, the lit side; added)
    SDL_Texture* bigNeg_ = nullptr;     // ... and their darker tone (dense dust, the shadowed side; multiplied in)
    SDL_Texture* cloudTone_ = nullptr;  // the medium clouds' tone: lighter in rgb, darker in alpha
    SDL_Texture* patch_ = nullptr;      // the warm patches
    SDL_Texture* gust_ = nullptr;       // the slow surges' soft waves (rgb = alpha: a darkening multiply)
    SDL_Texture* glow_ = nullptr;       // the lightning's glow
    SDL_Texture* clump_ = nullptr;      // the edge's clumps (alpha)
    SDL_Texture* blob_ = nullptr;       // a soft round blob (alpha): the small gusts' puffs
    Mips stria_, grain_;                // the wisp noise as a signed tone (turbulence, grain), the dark sand specks
    Mips veilStreak_;                   // the streaks of the dust blown out over the ground (alpha)
    std::vector<float> bigH_, bigGu_, bigGv_;  // the big shapes' height and slope (the wind's frame), for bakeRelief
    int bakedLight_ = -1000000;         // the light the relief layers were baked for
    SDL_Texture* explored_ = nullptr;
    std::vector<std::uint32_t> exploredPixels_;
    SDL_Texture* target_ = nullptr;   // the view-sized target: the storm with the edge's coverage as alpha
    SDL_Texture* scratch_ = nullptr;  // a second one: the edge's dust before it is broken up (not on the software renderer)
    int targetW_ = 0, targetH_ = 0;
    bool texTried_ = false, texOk_ = false;
    bool noWrap_ = false;  // the software renderer: no texture wrap for geometry, layers drawn as tiles; fewer layers
};

}  // namespace d2k::render
