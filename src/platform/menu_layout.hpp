#pragma once

#include <SDL3/SDL_rect.h>

#include <algorithm>
#include <cmath>

namespace d2k::platform {

// Main menu and single-view desktop pause options use the same 640 x 400 stage.
struct MenuStage {
    float x = 0, y = 0, s = 1;
    float wide = 1;  // phoneText(): x and widths stretched to the screen's width

    static MenuStage fit(int w, int h) {
        const float scale = std::min(w / 640.f, h / 400.f);
        return {std::round((w - 640 * scale) / 2), std::round((h - 400 * scale) / 2), scale};
    }

    SDL_FRect r(float x0, float y0, float w, float h) const { return {x + x0 * s * wide, y + y0 * s, w * s * wide, h * s}; }

    // Keep the 16:9 panel, tabs and footer independent of the active page and in-game HUD width.
    static constexpr float left = 40, top = 56, width = 560, height = width * 9 / 16;
    SDL_FRect optionsPanel() const { return r(left, top, width, height); }
    SDL_FRect optionsTab(int i, int count) const {
        const float tab = (width - 16 - (count - 1) * 2) / count;
        return r(left + 8 + i * (tab + 2), top + 4, tab, 22);
    }
    SDL_FRect optionsView() const { return r(left + 4, top + 29, width - 14, height - 32); }
    SDL_FRect optionsBack() const { return r(left, 377, 110, 22); }
    SDL_FRect optionsMiddle() const { return r(left + 120, 377, 200, 22); }
    SDL_FRect optionsRight() const { return r(left + width - 230, 377, 230, 22); }
};

}  // namespace d2k::platform
