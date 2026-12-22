#pragma once
// GPU texture atlas built from a BLOX*.R16 tileset (32x32 tiles).
// Each tile is stored with a 1px extruded border so filtering/rounding can never
// sample a neighbouring tile (prevents seams between tiles).

#include "formats/r16.hpp"

#include <string>
#include <vector>

struct SDL_Renderer;
struct SDL_Texture;
struct SDL_FRect;

namespace d2k::render {

class ArtPack;

class TileAtlas {
public:
    static constexpr int kTileSize = 32;
    static constexpr int kPad = 1;
    static constexpr int kStride = kTileSize + 2 * kPad;
    static constexpr int kColumns = 40;

    // hq: tiles upscaled 4x with Scale2x and sampled linearly (HQ mode). pack (Enhanced): tiles
    // from <pack>/<tileset>/<tile>.png replace the originals; the atlas is built at the pack's
    // scale and the other tiles are upscaled to match.
    // remap (decoration props, render/decor_props.hpp): remap[i] >= 0 = tile i is drawn with tile remap[i]'s
    // pixels (the clean ground under a prop), everywhere the atlas is read (tiles, bake, 3D guide, effects).
    TileAtlas(SDL_Renderer* renderer, const formats::R16File& tiles, bool hq = false, const ArtPack* pack = nullptr,
              const std::string& tileset = {}, const std::vector<int>* remap = nullptr);
    ~TileAtlas();
    TileAtlas(const TileAtlas&) = delete;
    TileAtlas& operator=(const TileAtlas&) = delete;

    // The sheet's textures are made the first time they are drawn from (docs/performance.md "The tile sheet"): Enhanced's
    // baked ground and the 3D views read only pixel() and the counts, and the sheet is 73 MB. The tiles and the art pack
    // of the constructor must live as long as this.
    SDL_Texture* texture() const { return build(), texture_; }
    int tileCount() const { return count_; }
    const std::string& tileset() const { return tileset_; }
    bool hq() const { return scale_ > 1; }
    int scale() const { return scale_; }
    int packTiles() const {  // (counted while the sheet is made)
        if (usePack_) build();
        return packTiles_;
    }
    // The big textures are not needed any more (3D copied them); made again when somebody asks.
    void releaseTextures();
    // Source rectangle (inside the padding) of a tile in the atlas texture.
    SDL_FRect sourceRect(int tile) const;
    // Mip-aware variants: the half-resolution atlas when the full one would be minified > 2x.
    SDL_Texture* texture(float zoom) const { return build(), useHalf(zoom) ? half_ : texture_; }
    SDL_FRect sourceRect(int tile, float zoom) const;
    // The original tiles at 1x (nearest, no blending) next to an upscaled built-in atlas; nullptr for a
    // scale-1 atlas or an art pack's tiles. baseRect = a tile's 32x32 rectangle in it.
    SDL_Texture* baseTexture() const;
    SDL_FRect baseRect(int tile) const;
    // Original-resolution tile pixel (RGBA8 decoded from RGB555), for effects that sample the
    // terrain colour (sandworm particles, FUN_0045d650). Out of range -> opaque black.
    formats::Rgba pixel(int tile, int x, int y) const;

private:
    std::string tileset_;
    std::vector<formats::Rgba> pixels_;  // count_ x 32 x 32
    SDL_Renderer* renderer_;
    const formats::R16File& tiles_;
    const ArtPack* pack_;
    std::vector<int> remap_;
    bool usePack_ = false;
    mutable SDL_Texture* texture_ = nullptr;
    mutable SDL_Texture* half_ = nullptr;  // 2x box downsample (scale >= 4)
    mutable SDL_Texture* base_ = nullptr;  // the original tiles at 1x (upscaled built-in atlas only)
    int count_ = 0;
    int scale_ = 1;
    mutable int packTiles_ = 0;
    int source(int tile) const;  // the tile whose pixels this one shows (remap)
    std::vector<formats::Rgba> sheet() const;  // the original tiles at 1x, each with its padding
    void build() const;  // texture_ + half_, once
    bool useHalf(float zoom) const { return scale_ >= 4 && (!texture_ || half_) && float(scale_) > 2.0f * zoom + 1e-3f; }
    SDL_FRect rectAt(int tile, float scale) const;
};

}  // namespace d2k::render
