#include "render/tileset.hpp"
#include "render/tex_upload.hpp"

#include "render/art_pack.hpp"
#include "render/upscale.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

namespace d2k::render {

TileAtlas::TileAtlas(SDL_Renderer* renderer, const formats::R16File& tiles, bool hq, const ArtPack* pack,
                     const std::string& tileset, const std::vector<int>* remap)
    : tileset_(tileset), renderer_(renderer), tiles_(tiles), pack_(pack), count_(static_cast<int>(tiles.frames.size())), scale_(hq ? 4 : 1) {
    usePack_ = pack && !tileset.empty() && pack->tileCount(tileset) > 0;
    if (usePack_) scale_ = std::clamp(pack->scale(), 1, 8);
    if (remap) remap_ = *remap;
    pixels_.assign(static_cast<std::size_t>(count_) * kTileSize * kTileSize, 0xFF000000u);
    for (int i = 0; i < count_; ++i) {
        const auto& f = tiles.frames[std::size_t(source(i))];
        const auto px = formats::decodeFrame(tiles, f, /*zeroIsTransparent=*/false);  // opaque terrain: colour 0 is black
        for (int y = 0; y < std::min(f.height, kTileSize); ++y)
            for (int x = 0; x < std::min(f.width, kTileSize); ++x)
                pixels_[(static_cast<std::size_t>(i) * kTileSize + y) * kTileSize + x] =
                    px[static_cast<std::size_t>(y) * f.width + x];
    }
    if (scale_ == 1) build();  // small, and always drawn from
}

int TileAtlas::source(int i) const {
    return i < int(remap_.size()) && remap_[std::size_t(i)] >= 0 && remap_[std::size_t(i)] < count_ ? remap_[std::size_t(i)] : i;
}

std::vector<formats::Rgba> TileAtlas::sheet() const {
    const int w = kColumns * kStride, h = (count_ + kColumns - 1) / kColumns * kStride;
    std::vector<formats::Rgba> atlas(static_cast<std::size_t>(w) * h, 0xFF000000u);
    for (int i = 0; i < count_; ++i) {
        const auto& f = tiles_.frames[std::size_t(source(i))];
        const int ox = (i % kColumns) * kStride + kPad, oy = (i / kColumns) * kStride + kPad;
        // The tile plus a border that repeats its edge pixels (clamped lookup).
        for (int y = -kPad; y < kTileSize + kPad; ++y)
            for (int x = -kPad; x < kTileSize + kPad; ++x)
                atlas[static_cast<std::size_t>(oy + y) * w + ox + x] =
                    pixel(i, std::clamp(x, 0, std::min(f.width, kTileSize) - 1), std::clamp(y, 0, std::min(f.height, kTileSize) - 1));
    }
    return atlas;
}

// The original tiles at 1x, nearest: MapRenderer composes the zoomed-in view from these and magnifies it as one
// block (render/terrain_composite.hpp: no 4x4 blocks, no seams).
SDL_Texture* TileAtlas::baseTexture() const {
    if (base_ || scale_ == 1 || usePack_) return base_;
    const int w = kColumns * kStride, h = (count_ + kColumns - 1) / kColumns * kStride;
    const auto atlas = sheet();
    base_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (base_) {
        uploadTextureLogged(base_, atlas.data(), w, h, "tile atlas (1x)");
        SDL_SetTextureScaleMode(base_, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(base_, SDL_BLENDMODE_NONE);
    }
    return base_;
}

void TileAtlas::build() const {
    if (texture_) return;
    const Uint64 t0 = SDL_GetTicks();
    const int w = kColumns * kStride, h = (count_ + kColumns - 1) / kColumns * kStride;
    std::vector<formats::Rgba> atlas = sheet();
    packTiles_ = 0;
    int tw = w, th = h;
    if (scale_ > 1) {
        // Upscale each padded tile block separately so tiles never bleed into each other.
        const int bs = kStride * scale_;
        std::vector<formats::Rgba> big(static_cast<std::size_t>(w) * h * scale_ * scale_);
        std::vector<formats::Rgba> block(static_cast<std::size_t>(kStride) * kStride);
        for (int i = 0; i < count_; ++i) {
            const int bx = (i % kColumns) * kStride, by = (i / kColumns) * kStride;
            std::vector<formats::Rgba> up;
            ArtImage img;
            if (usePack_ && pack_->loadTile(tileset_, source(i), img)) {
                // Replacement: fit to 32*scale, then extrude the edge texels into the padding.
                const int ts = kTileSize * scale_, pad = kPad * scale_;
                std::vector<formats::Rgba> t = (img.w == ts && img.h == ts) ? img.px : resample(img.px, img.w, img.h, ts, ts);
                up.assign(static_cast<std::size_t>(bs) * bs, 0);
                for (int y = 0; y < bs; ++y)
                    for (int x = 0; x < bs; ++x) {
                        const int sx = std::clamp(x - pad, 0, ts - 1), sy = std::clamp(y - pad, 0, ts - 1);
                        up[static_cast<std::size_t>(y) * bs + x] = t[static_cast<std::size_t>(sy) * ts + sx] | 0xFF000000u;
                    }
                ++packTiles_;
            } else {
                for (int y = 0; y < kStride; ++y)
                    for (int x = 0; x < kStride; ++x) block[y * kStride + x] = atlas[static_cast<std::size_t>(by + y) * w + bx + x];
                if (scale_ == 2) up = scale2x(block, kStride, kStride);
                else if (scale_ == 4) up = scale4x(block, kStride, kStride);
                else if (scale_ == 8) up = scale2x(scale4x(block, kStride, kStride), kStride * 4, kStride * 4);
                else up = resample(scale4x(block, kStride, kStride), kStride * 4, kStride * 4, bs, bs);
            }
            for (int y = 0; y < bs; ++y)
                for (int x = 0; x < bs; ++x)
                    big[static_cast<std::size_t>(by * scale_ + y) * w * scale_ + bx * scale_ + x] = up[static_cast<std::size_t>(y) * bs + x];
        }
        atlas.swap(big);
        tw = w * scale_;
        th = h * scale_;
    }
    texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, tw, th);
    if (!texture_) throw std::runtime_error(std::string("atlas texture: ") + SDL_GetError());
    uploadTextureLogged(texture_, atlas.data(), tw, th, "tile atlas");
    SDL_SetTextureScaleMode(texture_, scale_ > 1 ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    if (scale_ >= 4) {
        // One mip level: zoomed-out views sample a 2x box-filtered copy instead of skipping texels.
        int hw = 0, hh = 0;
        const auto small = downsample2(atlas, tw, th, hw, hh);
        half_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, hw, hh);
        if (half_) {
            uploadTextureLogged(half_, small.data(), hw, hh, "tile atlas (half)");
            SDL_SetTextureScaleMode(half_, SDL_SCALEMODE_LINEAR);
        }
    }
    if (packTiles_) SDL_Log("Art pack: %d %s tiles replaced (atlas scale %d)", packTiles_, tileset_.c_str(), scale_);
    if (scale_ > 1) SDL_Log("Tile sheet: %dx%d made in %llu ms", tw, th, (unsigned long long)(SDL_GetTicks() - t0));
}

void TileAtlas::releaseTextures() {
    if (scale_ == 1) return;
    for (SDL_Texture** t : {&texture_, &half_, &base_}) {
        if (*t) SDL_DestroyTexture(*t);
        *t = nullptr;
    }
}

TileAtlas::~TileAtlas() {
    if (texture_) SDL_DestroyTexture(texture_);
    if (half_) SDL_DestroyTexture(half_);
    if (base_) SDL_DestroyTexture(base_);
}

formats::Rgba TileAtlas::pixel(int tile, int x, int y) const {
    if (tile < 0 || tile >= count_ || x < 0 || y < 0 || x >= kTileSize || y >= kTileSize) return 0xFF000000u;
    return pixels_[(static_cast<std::size_t>(tile) * kTileSize + y) * kTileSize + x];
}

SDL_FRect TileAtlas::rectAt(int tile, float scale) const {
    // Smoothed atlases: inset half a source texel so linear filtering stays inside the tile.
    const float inset = scale_ > 1 ? 0.5f : 0.0f;
    return SDL_FRect{float((tile % kColumns) * kStride + kPad) * scale + inset,
                     float((tile / kColumns) * kStride + kPad) * scale + inset, float(kTileSize) * scale - 2 * inset,
                     float(kTileSize) * scale - 2 * inset};
}

SDL_FRect TileAtlas::sourceRect(int tile) const { return rectAt(tile, float(scale_)); }

SDL_FRect TileAtlas::baseRect(int tile) const {
    return SDL_FRect{float((tile % kColumns) * kStride + kPad), float((tile / kColumns) * kStride + kPad), float(kTileSize),
                     float(kTileSize)};
}

SDL_FRect TileAtlas::sourceRect(int tile, float zoom) const {
    return rectAt(tile, useHalf(zoom) ? float(scale_) * 0.5f : float(scale_));
}

}  // namespace d2k::render
