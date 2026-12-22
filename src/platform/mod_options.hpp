#pragma once
// Shared by the main menu and the in-game Options screen.

#include "platform/mod_order.hpp"

struct SDL_FRect;

namespace d2k::platform {
class Ui;
struct Settings;

struct ModOptions {
    ModOrder order;
    float scroll = 0;
    bool scanned = false;
    bool folderError = false;

    void draw(Ui& ui, Settings& settings, const SDL_FRect& view, bool inGame);
};
}  // namespace d2k::platform
