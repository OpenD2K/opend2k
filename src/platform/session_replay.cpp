// The replay viewer (docs/multiplayer.md "Replays"): a Session whose World is built from a replay's start and
// fed the replay's orders tick by tick (game::ReplayPlayer). The viewer chooses the speed, whose view it shows
// (that side's shroud and sounds), a free camera (the usual scrolling / zoom) and a reveal toggle (no shroud);
// its own clicks give no orders. At the end it says whether the playback reproduced the recorded hashes.

#include "platform/session.hpp"
#include "platform/community_menu.hpp"
#include "platform/pointer.hpp"
#include "platform/ui.hpp"
#include "render/ui_text.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

namespace d2k::platform {

namespace {
using render::tr;
using render::trf;
constexpr double kReplaySpeeds[] = {0.0, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0};
constexpr int kReplaySpeedCount = 7;
}  // namespace

double Session::replaySpeedFactor() const { return kReplaySpeeds[std::clamp(replaySpeed_, 0, kReplaySpeedCount - 1)]; }

bool Session::handleReplayEvent(const SDL_Event& e) {
    if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat) return false;
    static int lastSpeed = 3;
    switch (e.key.key) {
    case SDLK_ESCAPE: result_ = SessionResult::QuitToMenu; return true;
    case SDLK_SPACE:
    case SDLK_PAUSE:
        if (replaySpeed_ == 0) replaySpeed_ = lastSpeed;
        else {
            lastSpeed = replaySpeed_;
            replaySpeed_ = 0;
        }
        return true;
    case SDLK_EQUALS:
    case SDLK_PLUS:
    case SDLK_KP_PLUS:
    case SDLK_RIGHTBRACKET:
        replaySpeed_ = std::min(replaySpeed_ + 1, kReplaySpeedCount - 1);
        return true;
    case SDLK_MINUS:
    case SDLK_KP_MINUS:
    case SDLK_LEFTBRACKET:
        replaySpeed_ = std::max(replaySpeed_ - 1, 1);
        return true;
    case SDLK_F9: cycleViewSide(); return true;  // whose view: the next human side (its shroud, its sounds)
    case SDLK_R:
        replayReveal_ = !replayReveal_;
        mapRenderer_->showShroud = !replayReveal_ && !cfg_.reveal;
        return true;
    default: return false;
    }
}

void Session::drawReplayBar(Ui& ui) {
    if (!replay_ || !replayPlayer_ || !world_) return;
    Ui::ModernScope modern(ui, true);
    SDL_Rect vp{}, clip{};
    SDL_GetRenderViewport(r_, &vp);
    const bool clipped = SDL_RenderClipEnabled(r_);
    if (clipped) SDL_GetRenderClipRect(r_, &clip);
    float rsx = 1, rsy = 1;
    SDL_GetRenderScale(r_, &rsx, &rsy);
    SDL_SetRenderViewport(r_, nullptr);
    SDL_SetRenderClipRect(r_, nullptr);
    SDL_SetRenderScale(r_, 1, 1);
    int ow = 0, oh = 0;
    d2k::platform::currentRenderOutputSize(r_, &ow, &oh);
    const float s = std::max(1.0f, Ui::bodyScaleFor(ow, oh));
    const float oldScale = ui.textScale;
    ui.textScale = s;
    const game::Replay& r = *replay_;
    const int tps = std::max(1, ruleTicksPerSecond());
    const std::uint32_t t = world_->gameTicks(), end = replayPlayer_->endTick();
    auto clock = [&](std::uint32_t ticks) {
        const unsigned sec = ticks / unsigned(tps);
        return trf("%u:%02u", sec / 60, sec % 60);
    };
    std::string viewing = "?";
    for (int p = 0; p < static_cast<int>(r.start.players.size()); ++p)
        if (r.start.players[static_cast<std::size_t>(p)].human && r.start.sideOf(p) == playerSide_) {
            viewing = uiUtf8(r.start.players[static_cast<std::size_t>(p)].name);
            break;
        }
    const double sp = replaySpeedFactor();
    std::string line1 = std::string(tr("REPLAY")) + "  " + uiUtf8(r.title) + "   " + clock(t) + " / " + clock(end) + "   " +
                        (sp == 0 ? std::string(tr("paused")) : trf("speed x%g", sp)) + "   " + trf("View: %s", viewing.c_str()) +
                        (replayReveal_ ? "   " + std::string(tr("whole map")) : std::string());
    std::string line2;
    Colour c2 = theme::kDim;
    if (replayPlayer_->done(*world_)) {
        const bool ok = replayPlayer_->mismatches() == 0 && replayPlayer_->endMatches(*world_);
        line2 = ok ? trf("Replay finished: it reproduces the recorded game (%d checks, final hash matches)", replayPlayer_->checks() + 1)
                   : trf("Replay finished: it differs from the recorded game (first at tick %u)", replayPlayer_->firstMismatch());
        c2 = ok ? Colour{140, 220, 120, 255} : theme::kBad;
    } else {
        line2 = tr("Space pause   - / + speed   F9 whose view   R reveal the map   Esc back to the menu");
    }
    const float lineH = ui.textHeight(s) + 6 * s, pad = 8 * s;
    const float w = std::min(float(ow) - 24 * s, std::max(ui.textWidth(line1, s), ui.textWidth(line2, s)) + 2 * pad);
    const SDL_FRect box{std::round((ow - w) / 2), std::round(oh * 0.07f), w, pad * 2 + lineH * 2};  // (below the top HUD)
    ui.panel(box);
    ui.outline(box, theme::kAccent, 1);
    ui.text(ui.ellipsize(line1, w - 2 * pad, s), box.x + w / 2, box.y + pad, theme::kTitle, s, Align::Centre);
    ui.text(ui.ellipsize(line2, w - 2 * pad, s), box.x + w / 2, box.y + pad + lineH, c2, s, Align::Centre);
    // The progress.
    const SDL_FRect bar{box.x + pad, box.y + box.h - 4 * s, (w - 2 * pad) * std::clamp(float(t) / std::max(1u, end), 0.0f, 1.0f), 2 * s};
    ui.fill(bar, theme::kAccent);
    ui.textScale = oldScale;
    SDL_SetRenderScale(r_, rsx, rsy);
    SDL_SetRenderViewport(r_, &vp);
    if (clipped) SDL_SetRenderClipRect(r_, &clip);
}

}  // namespace d2k::platform
