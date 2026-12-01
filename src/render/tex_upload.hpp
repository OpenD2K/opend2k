#pragma once
// SDL_UpdateTexture for big textures (AMD test build 4, issue #7). SDL 3.4.20's Direct3D 11 renderer makes a full-size
// STAGING texture for every SDL_UpdateTexture; for a 1944x1944 building frame that is ~15 MB per layer per level and the
// staging create / map can fail on AMD, which left sprites empty (transparent) with no log. So: the result is checked,
// and a failed (or, with Settings::uploadBands, every big) upload is retried in horizontal bands of 256 rows, each with a
// small staging copy.
#include <SDL3/SDL.h>

#include <cstdint>

namespace d2k::render {

inline bool& uploadBandsAlways() {  // Settings::uploadBands resolved (on, or auto on direct3d11); set by the app
    static bool v = false;
    return v;
}

// Rows of `h` uploaded in bands of 256; true when every band went in. `px` is w*h 4-byte pixels (pitch w * 4).
inline bool uploadTextureBands(SDL_Texture* t, const void* px, int w, int h) {
    const auto* base = static_cast<const std::uint8_t*>(px);
    for (int y = 0; y < h; y += 256) {
        const SDL_Rect rc{0, y, w, h - y < 256 ? h - y : 256};
        if (!SDL_UpdateTexture(t, &rc, base + std::size_t(y) * std::size_t(w) * 4, w * 4)) return false;
    }
    return true;
}

// Whole upload first (bands first when uploadBandsAlways() and the texture is over 1024 px tall), the other way on a failure.
// Quiet: the caller logs (SDL_GetError() still holds the last error).
inline bool uploadTexture(SDL_Texture* t, const void* px, int w, int h) {
    if (!t || !px || w <= 0 || h <= 0) return false;
    const bool bandsFirst = uploadBandsAlways() && h > 1024;
    if (bandsFirst) {
        if (uploadTextureBands(t, px, w, h)) return true;
        return SDL_UpdateTexture(t, nullptr, px, w * 4);
    }
    if (SDL_UpdateTexture(t, nullptr, px, w * 4)) return true;
    return h > 256 && uploadTextureBands(t, px, w, h);
}

// Same, logging a failure ("Texture upload failed: what, WxH: error"; the first 30, then every 200th).
inline bool uploadTextureLogged(SDL_Texture* t, const void* px, int w, int h, const char* what) {
    if (uploadTexture(t, px, w, h)) return true;
    static unsigned n = 0;
    ++n;
    if (n <= 30 || n % 200 == 0) SDL_Log("Texture upload failed: %s, %dx%d: %s (%u failed so far)", what, w, h, SDL_GetError(), n);
    return false;
}

}  // namespace d2k::render
