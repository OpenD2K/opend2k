#pragma once

#include <SDL3/SDL.h>
#include "render/hud_bounds.hpp"

namespace d2k::platform {

class Ui;
struct Settings;

// One draft per options screen. Only Apply writes to Settings. In a mission
// Session::layout reads the draft so the instruments follow the handles.
struct HudWidthEditor {
    bool active = false;
    int aspect = 0, ratio = 0;
    int dragging = 0, hover = 0;
    float handleRadius = 0, grabOffset = 0;
    SDL_FRect bounds{};
    bool full = false;

    void open(const Settings& settings);
    void draw(Ui& ui, Settings& settings, int outW, int outH, SDL_FRect frame, int gameW, int gameH);
    void drawInMenu(Ui& ui, Settings& settings);
};

}  // namespace d2k::platform
