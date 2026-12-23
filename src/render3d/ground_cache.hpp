#pragma once
// The ground cache of the Reimagined 3D view (docs/3d-mode.md "Ground cache"): the look of the ground - what terrain3_fs works
// out per pixel from the guide, the scans, spice and concrete - is baked once into tiles seen from above and only lit per
// frame. Which tiles, and when: render3d/ground_tiles.hpp. This class owns the textures, records the baking into the frame's
// command buffer and draws the ground: blocks of 8 x 8 cells from the tiles, blocks whose tiles are not there yet the old way.

#include "render3d/ground_tiles.hpp"
#include "render3d/terrain_v2.hpp"

#include <SDL3/SDL.h>

#include <memory>
#include <vector>

namespace d2k::render {
class SoftShroud;
}

namespace d2k::render3d {

class Camera3D;
class Surround;

class GroundCache {
public:
    // nullptr where the device cannot (a pipeline or a texture failed): draw the old way.
    static std::unique_ptr<GroundCache> create(SDL_GPUDevice* dev, DesignedTerrain& look);
    ~GroundCache();
    GroundCache(const GroundCache&) = delete;
    GroundCache& operator=(const GroundCache&) = delete;

    // The ground's meshes (Renderer3D's buffers). surround: nullptr without the world beyond the map.
    struct Meshes {
        const Terrain* terrain = nullptr;
        SDL_GPUBuffer *vb = nullptr, *ib = nullptr;
        const Surround* surround = nullptr;
        SDL_GPUBuffer *surroundVb = nullptr, *surroundIb = nullptr;
        bool far = false;  // Terrain::drawRange
    };
    struct Update {
        Meshes meshes;
        // The frames the map and the land beyond it are drawn with (their light does not matter here).
        DesignedTerrain::Frame map, beyond;
        const Camera3D* camera = nullptr;
        float marginNdc = 0;            // stereo: how much wider than the centre camera's the view is
        int renderW = 0, renderH = 0;   // pixels of the picture this frame, and at most (the size of the pool)
        int maxW = 0, maxH = 0;
        const render::SoftShroud* shroud = nullptr;  // nullptr: everything is visible
        bool beyondAll = false;         // the land beyond the map is lit however far out
        bool sync = false;              // bake everything in view now (checks)
        bool soft = false;              // GroundTiles::Params::soft
        int budget = -1;                // texels per frame, -1 = the default
    };
    // Once per frame, after the meshes' and the terrain textures' uploads are recorded into cmd. False: nothing usable.
    bool update(SDL_GPUCommandBuffer* cmd, const Update& u);
    void finish(bool submitted);        // whether cmd reached the graphics chip
    void clear() {                      // another map or another look (grade, scans)
        tiles_.clear();
        cellY_.clear();
    }
    void invalidate(const GroundRect& r);  // the ground changed there (map px); its mirror image beyond the edge follows

    // The index ranges of the blocks in view (update's camera), for a depth-only pass; false: not known, draw everything.
    using Ranges = std::vector<std::pair<std::uint32_t, std::uint32_t>>;
    bool inView(const Meshes& m, Ranges& map, Ranges& beyond) const;
    // The ground, inside the scene's render pass, seen from f.viewProj. Returns the draw calls.
    int draw(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const Meshes& m, const DesignedTerrain::Frame& map, const DesignedTerrain::Frame& beyond);

    const GroundTiles& tiles() const { return tiles_; }

private:
    GroundCache(SDL_GPUDevice* dev, DesignedTerrain& look) : dev_(dev), look_(look) {}
    bool init();
    bool ensurePool(SDL_GPUCommandBuffer* cmd, int w, int h);
    void growPool(SDL_GPUCommandBuffer* cmd, int want);
    void release();
    void measureHeights(const Meshes& m);
    bool record(SDL_GPUCommandBuffer* cmd, const Update& u);

    static constexpr int kSlotsX = 4, kSlotsY = 2;  // tiles baked in one pass

    SDL_GPUDevice* dev_;
    DesignedTerrain& look_;
    GroundTiles tiles_;
    // Two texture arrays, one layer per tile (terrain_v3_msl.hpp kGroundPack: brightness and normal; colour, gloss and glow at half
    // the size). A tile is baked and packed in work textures of kSlotsX x kSlotsY tiles, then copied into its layer.
    SDL_GPUTextureFormat fine_ = SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM;
    static constexpr SDL_GPUTextureFormat kCoarse = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, kRaw = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    SDL_GPUTexture* pool_[2] = {};
    SDL_GPUTexture *raw_[2] = {}, *packed_[2] = {};
    SDL_GPUGraphicsPipeline* packPipe_[2] = {};
    SDL_GPUSampler* nearest_ = nullptr;
    static std::int64_t bytesPerTile() { return std::int64_t(GroundTiles::kSize) * GroundTiles::kSize * 5; }
    SDL_GPUTexture* page_ = nullptr;
    SDL_GPUTransferBuffer* pageUp_ = nullptr;
    SDL_GPUSampler* sampler_ = nullptr;
    int most_ = 0, limit_ = 1 << 20, failed_ = 0;               // tiles: what the pool may grow to, what there was memory for
    bool usable_ = false, recorded_ = false;
    float u_[2][4] = {};                                        // F3U::tiles for ground_fs
    float zero_ = 0, one_ = 1;                                  // the codes of 0 and 1 in a tile's normal
    std::vector<std::pair<float, float>> cellY_, blockY_;       // lowest and highest ground per cell / block of the map
    const Terrain* heightsOf_ = nullptr;
    int cw_ = 0, ch_ = 0;
    float low_ = 0, high_ = 0;
    std::vector<GroundRect> heightsDirty_;
    Vec3 sun_{0, 0, 0};
    std::uint32_t stamp_ = 0;
    Vec3 lastAt_{};
    bool lastValid_ = false;
    GroundView view_;
};

}  // namespace d2k::render3d
