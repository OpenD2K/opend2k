#pragma once

#include "render/model_sheet.hpp"
#include "render3d/models.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace d2k::render {
struct Camera;
struct ModArt;
struct SpriteShadowWarp;
}

namespace d2k::render3d {

// GPU targets shared by the two Enhanced sprite passes. Both render on
// the SDL device, with premultiplied colour and a separate shadow tile.
class ModelAtlas {
protected:
    ModelAtlas(SDL_Renderer* r, SDL_GPUDevice* dev, const formats::Templates& t, const formats::HouseColours& colours);
    virtual ~ModelAtlas();
    ModelAtlas(const ModelAtlas&) = delete;
    ModelAtlas& operator=(const ModelAtlas&) = delete;
    bool initTargets(int samples);
    void frame(ModelFrame& f, PointLightsU& lights, const game::World& world, int playerSide, float phase, float dt);
    bool renderTiles(ModelFrame& f, render::ModelSheet& sheet, const render::SpriteShadowWarp& shadows);
    SDL_Renderer* renderer_;
    SDL_GPUDevice* dev_;
    ModelRenderer models_;
    int limit_ = 1024;
    bool failed_ = false;
private:
    virtual void prepareEffects(SDL_GPUCommandBuffer*, ModelFrame&, PointLightsU&) {}
    virtual void drawEffects(SDL_GPURenderPass*, SDL_GPUCommandBuffer*) {}
    // Sparks in the workshops: then their tiles are drawn anew in every frame.
    virtual bool effectsLive() const { return false; }
    // The tiles are drawn at to[tile] of the bench (-1 = not in this round): the effects go with them.
    virtual void moveEffects(const std::vector<int>& to, const render::ModelSheet& sheet, const render::ModelSheet& bench) {
        (void)to, (void)sheet, (void)bench;
    }
    bool allocate(int size);
    void freeTargets();
    bool draw(const ModelFrame& f, const render::ModelSheet& sheet);
    // Most units stand still, or stir by far less than a texel. A tile whose draws are within kStill texels of those it was last
    // drawn from keeps its picture (always measured from that picture, so nothing drifts): its draws are put aside (all_) while
    // the others are cleared and drawn. False = draw the whole sheet.
    static constexpr float kStill = 0.06f;
    // One that stirs by up to kSoon texels, or only moves its limbs, wheels and tracks, can wait for the next frame: about half
    // of the moving units are drawn in each. (Where a unit stands on the map is always up to date: the tile moves with it.)
    static constexpr float kSoon = 3.0f;
    bool keepTiles(const ModelFrame& f, const render::ModelSheet& sheet);
    bool smoothPipeline();
    int drawApart(SDL_GPUCommandBuffer* cmd, const ModelFrame& f, const render::ModelSheet& sheet);  // draw calls, < 0: failed
    bool submit(SDL_GPUCommandBuffer* cmd);
    static void lookAt(ModelFrame& f, const render::ModelSheet& sheet);
    SDL_Texture* texture_ = nullptr;
    SDL_GPUTexture* colour_ = nullptr;
    struct Targets {
        SDL_GPUTexture *msaa = nullptr, *depth = nullptr, *resolved = nullptr;
        int size = 0;
        void free(SDL_GPUDevice* dev);
        bool make(SDL_GPUDevice* dev, int h, SDL_GPUTextureFormat depthFormat, SDL_GPUSampleCount samples, bool own);
    };
    Targets whole_, bench_;  // for all workshops at once while sparks fly; and small, for a few tiles at a time (drawApart)
    int wholeIdle_ = 0;
    static constexpr int kBench = 640;  // (its height; twice as wide)
    bool live_ = false;  // effectsLive() in this frame
    SDL_GPUTexture* dummyShadow_ = nullptr;
    SDL_GPUSampler* comparison_ = nullptr;
    SDL_GPUTextureFormat depthFormat_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUSampleCount samples_ = SDL_GPU_SAMPLECOUNT_1;
    int allocated_ = 0;
    SDL_GPUGraphicsPipeline* smooth_ = nullptr;  // a tile from the bench into the sheet, its edges smoothed
    SDL_GPUSampler* linear_ = nullptr;
    bool triedSmooth_ = false;
    std::uint64_t sheetLook_ = 0;              // the sheet's layout and light the tiles were drawn with
    std::vector<int> cells_;                   // per cell of the grid: the tile whose picture it holds (-1 = none)
    std::vector<ModelRenderer::Draw> all_;     // the frame's draws while only some are drawn
    struct Tile {
        int cells = 1;
        int waited = 0;  // frames it has been a little behind
        bool wanted = false, stale = false;
        std::vector<int> now;  // this frame's draws in it
        std::vector<ModelRenderer::Draw> draws;  // what it was drawn from
        std::vector<float> joints;
        std::array<render::ModelSheet::Part, 2> part;  // what they take up of it: the models, their shadows
    };
    std::vector<Tile> tiles_;  // per cell of the grid, used at a tile's first
};

}  // namespace d2k::render3d
