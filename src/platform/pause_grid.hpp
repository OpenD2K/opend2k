#pragma once
// The buttons of the pause menu (Session::drawPauseMenu, drawSplitPauseMenu): one column, or in short windows (phones in
// landscape, a half of a split screen) the first button across and the others in two columns, so they stay touch-sized
// instead of shrinking to thin strips. Pure (tested by game_test).

#include <SDL3/SDL_rect.h>

#include <algorithm>
#include <cmath>

namespace d2k::platform {

struct PauseGrid {
    SDL_FRect box{};
    float scale = 1, top = 0, bh = 0, gap = 0;  // top: from the box's top to the first button
    bool twoCols = false;
    SDL_FRect row(int i) const {
        const SDL_FRect b{box.x + 24 * scale, box.y + top, box.w - 48 * scale, bh};
        if (!twoCols || i == 0) return SDL_FRect{b.x, b.y + i * (bh + gap), b.w, bh};
        const float cw = (b.w - gap) / 2;
        return SDL_FRect{b.x + ((i - 1) % 2) * (cw + gap), b.y + (1 + (i - 1) / 2) * (bh + gap), cw, bh};
    }
};

inline PauseGrid pauseGrid(float outW, float outH, float scale, int rows) {
    PauseGrid g;
    const float s = g.scale = scale;
    g.gap = 10 * s;
    g.twoCols = (outH - 150 * s - (rows - 1) * g.gap) / rows < 32 * s && outW >= 560 * s;
    const int lines = g.twoCols ? 1 + rows / 2 : rows;
    const float w = g.twoCols ? std::min(620 * s, outW - 20.0f) : 360 * s;
    g.top = g.twoCols ? 80 * s : 110 * s;
    g.bh = std::min(44 * s, (outH - g.top - 40 * s - (lines - 1) * g.gap) / lines);
    const float h = g.top + lines * g.bh + (lines - 1) * g.gap + 24 * s;
    g.box = SDL_FRect{std::round(outW / 2.0f - w / 2), std::round(outH / 2.0f - h / 2), w, h};
    return g;
}

}  // namespace d2k::platform
