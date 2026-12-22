// Before 3D is switched on on a weak phone, tablet or TV (Settings::weakDevice): a question that says what to expect and
// offers 3D Classic. On such a device 3D Reimagined can lose the graphics device, which ends the game (Tempgame, Discord:
// Adreno 619). It covers every page that can choose 3D: frame() compares the settings before and after the page.

#include "platform/menu.hpp"
#include "platform/pointer.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "render/ui_text.hpp"

#include <SDL3/SDL.h>

#include <algorithm>

namespace d2k::platform {

using render::tr;

// 0 = 2D, 1 = 3D, 2 = 3D with the Reimagined look.
int Menu::load3d(const Settings& s) { return !s.threeD() ? 0 : s.reimagined ? 2 : 1; }

void Menu::ask3d(const Settings& before) {
    warn3dWanted_ = static_cast<int>(settings_.graphicsPreset);
    warn3dFull_ = settings_.reimagined;
    // As before the choice; an art pack that was just installed stays the chosen one.
    const std::string art = settings_.artPack, models = settings_.modelPack;
    settings_ = before;
    settings_.artPack = art;
    settings_.modelPack = models;
    warn3dOpen_ = true;
    SDL_Log("3D on a weak device (%s): asking first", settings_.deviceProfile.c_str());
}

void Menu::drawWarn3d() {
    Ui::ModernScope modern(ui_, true);
    int wi = 0, hi = 0;
    d2k::platform::currentRenderOutputSize(r_, &wi, &hi);
    const float w = float(wi), h = float(hi), s = std::max(1.0f, ui_.textScale), pad = 14 * s, ts = std::max(ui_.bodyScale, ui_.textScale);
    const float bw = std::min(w - 24, 560 * s), textW = bw - 2 * pad;
    const char* body = warn3dFull_ ? "This device has a small graphics chip or little memory. 3D can be very slow here, and the graphics driver can stop "
                                     "and close the game. 3D Classic is lighter. Enhanced runs best."
                                   : "This device has a small graphics chip or little memory. 3D can be slow here. Enhanced runs best.";
    const float head = ui_.textHeight(ts * 1.2f) + pad * 0.6f, btnH = std::max(26 * s, phoneUi() ? 40 * s * 0.8f : 0.f);
    // A long translation on a small screen: smaller, never cut off.
    float scale = ts;
    const float room = h - 24 - 3 * pad - head - btnH;
    while (scale > ts * 0.6f && ui_.wrapped(tr(body), {0, 0, textW, 10000}, theme::kText, scale, 0, false) > room) scale *= 0.94f;
    const float textH = ui_.wrapped(tr(body), {0, 0, textW, 10000}, theme::kText, scale, 0, false);
    const float bh = pad + head + textH + pad + btnH + pad;
    const SDL_FRect box{std::round((w - bw) / 2), std::round((h - bh) / 2), bw, bh};
    ui_.fill({0, 0, w, h}, Colour{0, 0, 0, 140});
    ui_.panel(box);
    ui_.outline(box, theme::kBad, 1);
    ui_.text(tr("3D on this device"), box.x + pad, box.y + pad, theme::kTitle, ts * 1.2f);
    ui_.wrapped(tr(body), {box.x + pad, box.y + pad + head, textW, textH + 4}, theme::kText, scale);
    const int n = warn3dFull_ ? 3 : 2;
    const float gap = pad * 0.6f, each = (textW - gap * float(n - 1)) / float(n), by = box.y + bh - pad - btnH;
    const auto button = [&](int i, const char* label) {
        const float fit = std::min(1.f, 0.92f * each / std::max(1.f, ui_.textWidth(tr(label), ui_.textScale)));
        return ui_.button({box.x + pad + float(i) * (each + gap), by, each, btnH}, tr(label), ButtonStyle::Normal, true, fit);
    };
    // Cancel comes first: it has the focus.
    bool close = button(0, "Cancel") || ui_.takeBack();
    if (warn3dFull_ && button(1, "Use 3D Classic")) {
        settings_.applyPreset(Settings::GraphicsPreset::ThreeDClassic);
        wantSave = close = true;
    }
    if (button(n - 1, "Use 3D anyway")) {
        if (const auto p = static_cast<Settings::GraphicsPreset>(warn3dWanted_); Settings::isThreeDPreset(p)) {
            settings_.applyPreset(p);
        } else {  // (the Custom page's rows)
            settings_.graphics = Settings::Graphics::ThreeD;
            settings_.reimagined = warn3dFull_;
            settings_.graphicsPreset = Settings::GraphicsPreset::Custom;
        }
        wantSave = close = true;
    }
    if (close) {
        warn3dOpen_ = false;
        graphicsTab_ = static_cast<int>(settings_.activePreset());
        ui_.resetFocus(0);
    }
}

}  // namespace d2k::platform
