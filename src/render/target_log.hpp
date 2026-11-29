#pragma once
// Render-target allocation that never throws and never fails silently (GitHub issues #3 / #7: crashes at 4K fullscreen):
// every large target is logged (size, MB) to opend2k.log, a failure is logged once per size and the caller gets nullptr
// (each user of a target already skips its effect when it is missing).

#include <SDL3/SDL.h>

#include <cstdint>

namespace d2k::render {

// One line per allocation of at least `kLogMinBytes` (and every failure), e.g. "Target hazeTex 3840x2160 (31.6 MB)".
inline void logTarget(const char* what, int w, int h, int bytesPerPixel, bool ok) {
    const double mb = double(w) * double(h) * double(bytesPerPixel) / (1024.0 * 1024.0);
    static const char* lastBadWhat = nullptr;
    static int lastBadW = 0, lastBadH = 0;
    if (!ok) {
        if (lastBadWhat == what && lastBadW == w && lastBadH == h) return;  // (retried every frame: log once)
        lastBadWhat = what;
        lastBadW = w;
        lastBadH = h;
        SDL_Log("Target %s %dx%d (%.1f MB) FAILED: %s", what, w, h, mb, SDL_GetError());
    } else if (mb >= 4.0) {
        SDL_Log("Target %s %dx%d (%.1f MB)", what, w, h, mb);
    }
}

// An ARGB8888 render target of the renderer; nullptr (logged) when the allocation fails.
inline SDL_Texture* createTargetTexture(SDL_Renderer* r, int w, int h, const char* what) {
    SDL_Texture* t = (r && w > 0 && h > 0) ? SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h) : nullptr;
    logTarget(what, w, h, 4, t != nullptr);
    return t;
}

}  // namespace d2k::render
