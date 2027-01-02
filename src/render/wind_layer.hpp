#pragma once
// Enhanced 2D wind (docs/enhanced-graphics.md "Dust haze and sand drift"): the 2D twins of the Reimagined 3D
// "Dust haze" (soft shadows of high wind-blown dust veils drifting over the map) and "Sand drift" (rare passing
// gusts of sand skimming low over the open sand), drawn with SDL_Renderer from procedural textures made once.
//
// Render only: reads World cell flags (sand / concrete / building / spice), never writes the World; its clock is
// the effect clock (game ticks / 20, frozen while paused); no game RNG (its own hashes). The same wind as 3D
// (CinematicFx::kWindX / kWindZ: 13, -6 px/s; 2D y = 3D z) and the same speeds / scales / gust rarity.

#include <SDL3/SDL.h>

#include "render/block_mask.hpp"

#include <cstdint>
#include <functional>
#include <vector>

namespace d2k::game {
class World;
}

namespace d2k::render {

struct Camera;

class WindLayer {
public:
    explicit WindLayer(SDL_Renderer* r);
    ~WindLayer();
    WindLayer(const WindLayer&) = delete;
    WindLayer& operator=(const WindLayer&) = delete;

    // Effect seconds (game ticks / 20; a smaller value = a load or restart, accepted as is) and the night share
    // (0 day .. 1 night: the time of day's lamps), once per frame before the draws.
    void update(double seconds, float night);
    // Sand drift over the open sand cells in view; part of the ground (drawn after the terrain, before objects).
    void drawDrift(const game::World& w, const Camera& cam, int viewW, int viewH);
    // Dust haze shadows over the view (terrain and objects; before the explosions / lights).
    // covered(x0, y0, x1, y1): whether the shroud will hide that part of the view completely.
    void drawHaze(const Camera& cam, int viewW, int viewH, const std::function<bool(int, int, int, int)>& covered = {});
    // The haze and a tint over the whole view (but what is covered) in one pass instead of two: the same picture as drawHaze
    // and then a multiply by `tint` (0..1). False: nothing drawn.
    bool drawHazeTinted(const Camera& cam, int viewW, int viewH, const std::function<bool(int, int, int, int)>& covered, const float tint[3]);

    // The gusts' overall activity now (0..1; D2K_SAND_DRIFT_ACT fixes it).
    float activity() const { return act_; }

private:
    bool makeTextures();

    SDL_Renderer* r_;
    SDL_Texture* haze_ = nullptr;    // premultiplied haze tint (SDL_BLENDMODE_MUL), wind-aligned, tiles
    SDL_Texture* hazeLeft_ = nullptr;  // the same as what is left of the light (SDL_BLENDMODE_MOD)
    std::vector<std::uint32_t> hazePx_;
    int leftFor_ = -1;
    const float* tint_ = nullptr;      // drawHazeTinted, for drawHaze
    SDL_Texture* ribbon_ = nullptr;  // pale sand ribbons, alpha
    SDL_Texture* grain_ = nullptr;   // broken sheets of flowing sand grain, alpha
    bool failed_ = false;
    double t_ = 0;
    float act_ = 0, night_ = 0;
    std::vector<float> cell_, sand_;   // open sand per map cell / per cell corner (the least of its four cells)
    int sandW_ = 0, sandH_ = 0, sandAge_ = 0;
    std::vector<float> coarse_;        // the gust noise every 4th corner in view
    std::vector<float> corner_;        // per corner in view: gust x open sand (this frame)
    std::vector<int> vid_, used_;      // corner in view -> vertex, and back
    std::vector<SDL_Vertex> v_[3];     // low ribbons, high ribbons, grain
    std::vector<int> idx_;
    BlockMask veils_;                  // the haze texture's texels that are not empty
    std::vector<BlockRect> blocks_;    // the view's blocks with a veil
    std::vector<SDL_Vertex> hv_;
    std::vector<int> hi_;
};

}  // namespace d2k::render
