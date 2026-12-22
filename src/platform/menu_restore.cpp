// Options -> General -> "Restore default settings" (nithanoz, Discord): asks first, then sets every option and binding to
// what a new player starts with on this device (Settings::restoredDefaults says what stays).

#include "platform/menu.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "platform/window_mode.hpp"
#include "render/ui_text.hpp"

#include <SDL3/SDL.h>

#include <algorithm>

namespace d2k::platform {

using render::tr;

MenuResult Menu::pageRestoreDefaults() {
    MenuResult res;
    backdrop(back_, 0.25f);
    title(tr("Options"), 50, 30);
    const bool phone = phoneUi();
    const SDL_FRect box = st_.r(100, 90, 440, phone ? 230 : 190);
    ui_.panel(box);
    const float pad = 16 * st_.s, bh = (phone ? 34 : 24) * st_.s, ts = ui_.textScale, line = ui_.textHeight(ts);
    ui_.text(tr("Restore default settings"), box.x + pad, box.y + pad, theme::kTitle, ts * 1.2f);
    const float top = box.y + pad + line * 2.2f, bottom = box.y + box.h - pad - bh;
    const std::string text =
        std::string(tr("All options, key bindings and controller buttons go back to what a new player starts with on this device.")) + "\n\n" +
        tr("Kept: the game data folder, disc images, art packs, mods, saves, achievements, player name and language.");
    // A long translation on a small screen: smaller, never cut off.
    float scale = ts;
    const SDL_FRect area{box.x + pad, top, box.w - 2 * pad, bottom - top - 6 * st_.s};
    while (scale > ts * 0.6f && ui_.wrapped(text, area, theme::kText, scale, 0, false) > area.h) scale *= 0.94f;
    ui_.wrapped(text, area, theme::kText, scale);
    const float bw = (box.w - 3 * pad) / 2;
    // Cancel comes first: it has the focus when the question opens, so Enter / A pressed twice changes nothing.
    if (ui_.button({box.x + pad, bottom, bw, bh}, tr("Cancel")) || ui_.takeBack()) restoreAsk_ = false;
    if (ui_.button({box.x + 2 * pad + bw, bottom, bw, bh}, tr("Restore defaults"))) {
        const bool fullscreen = settings_.fullscreen;
        settings_ = settings_.restoredDefaults();
        SDL_Log("Settings: restored to a new player's defaults");
        if (settings_.fullscreen != fullscreen && window_) window_mode::setFullscreen(window_, settings_.fullscreen);
        restoredAt_ = SDL_GetTicks();
        wantSave = true;
        restoreAsk_ = false;
    }
    if (!restoreAsk_) ui_.resetFocus(0);
    return res;
}

}  // namespace d2k::platform
