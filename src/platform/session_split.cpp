// What a Session does differently as one half of a split screen (docs/split-screen.md; platform/split_screen.hpp).

#include "platform/community_menu.hpp"
#include "platform/net_game.hpp"
#include "platform/pad_glyphs.hpp"
#include "platform/pause_grid.hpp"
#include "platform/session.hpp"
#include "platform/split_screen.hpp"
#include "platform/ui.hpp"
#include "render/command_panel.hpp"
#include "render/ui_text.hpp"
#include "render3d/renderer3d.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace d2k::platform {

using render::tr;
using render::trf;

net::NetSession& Session::lockstep() { return *net_->session; }

const bool* Session::keyboard(int* count) const {
    if (!cfg_.split || cfg_.splitPlayer == 0) return SDL_GetKeyboardState(count);
    static const std::array<bool, SDL_SCANCODE_COUNT> up{};
    if (count) *count = int(up.size());
    return up.data();
}

const render3d::Terrain* Session::terrain3d() const { return r3d_ ? &r3d_->terrain() : nullptr; }

SDL_FPoint Session::viewCentre() const { return {cam_.x + viewW_ / (2 * cam_.zoom), cam_.y + viewH_ / (2 * cam_.zoom)}; }

void Session::centreView(float wx, float wy) {
    layout();
    camSmooth_.cancelGlide();
    camSmooth_.stop();
    cam_.x = wx - viewW_ / (2 * cam_.zoom);
    cam_.y = wy - viewH_ / (2 * cam_.zoom);
    snapCamera_ = true;
}

bool Session::battleHeld() const { return paused_ || tacticalPaused_ || (cfg_.split && cfg_.split->held()); }

// One pause menu for both halves, in the half of the player who opened it (docs/split-screen.md 4.7).
void Session::drawSplitPauseMenu(Ui& ui) {
    SplitState& st = *cfg_.split;
    net::NetSession& ns = lockstep();
    const bool running = ns.state() == net::NetSession::State::Running;
    const bool swap = st.seats.pad[0] && st.seats.pad[1];
    const float s = Ui::bodyScaleFor(outW_, outH_);
    ui.textScale = Ui::labelScaleFor(outW_, outH_);
    const PauseGrid grid = pauseGrid(float(outW_), float(outH_), s, swap ? 8 : 7);
    drawPauseBox(ui, grid);
    if (ui.takeBack()) { setPaused(false); return; }
    int i = 0;
    const auto button = [&](const std::string& label, ButtonStyle style = ButtonStyle::Normal, bool enabled = true) {
        const SDL_FRect r = grid.row(i++);
        const float w = ui.textWidth(label, ui.textScale), room = r.w - 16 * s;
        return ui.button(r, label, style, enabled, w > room ? room / w : 1.0f);  // (long labels shrink)
    };
    // The same button again within 3 seconds.
    const Uint64 now = SDL_GetTicks();
    const auto twice = [&](Uint64& armed, const char* label, const char* really, bool enabled = true) {
        const bool on = armed && now - armed < 3000;
        if (!button(tr(on ? really : label), on ? ButtonStyle::Primary : ButtonStyle::Normal, enabled)) return false;
        armed = on ? 0 : now;
        return on;
    };
    if (button(tr("Resume"), ButtonStyle::Primary)) { setPaused(false); return; }
    if (button(tr("Options"))) { pauseOptions_ = true; ui.resetFocus(0); }
    const bool side = settings_.splitLayout == SplitLayout::Side;
    if (button(std::string(tr("Split screen")) + ": " + tr(side ? "Left and right" : "Top and bottom")))
        settings_.splitLayout = side ? SplitLayout::Stacked : SplitLayout::Side;
    if (swap && button(tr("Swap gamepads"))) st.request = SplitRequest::SwapPads;
    if (twice(surrenderArmed_, "Surrender", "Really surrender?", running && myEndState() == game::GameEnd::None)) {
        ns.surrender();
        setPaused(false);
        return;
    }
    if (twice(restartArmed_, "Restart mission", "Really restart?")) st.request = SplitRequest::Restart;
    if (twice(leaveArmed_, "Quit to main menu", "Really leave?")) st.request = SplitRequest::QuitToMenu;
    if (button(tr("Quit game"))) st.request = SplitRequest::QuitApp;
}

// The half without the menu: dark, who paused and how to go on.
void Session::drawSplitHeld(Ui& ui) {
    const SplitState& st = *cfg_.split;
    Ui::ModernScope modern(ui, true);
    SDL_SetRenderViewport(r_, nullptr);
    SDL_SetRenderClipRect(r_, nullptr);
    ui.fill(SDL_FRect{0, 0, float(outW_), float(outH_)}, Colour{0, 0, 0, 150});
    const std::string line = trf("Paused by %s", uiUtf8(lockstep().playerName(st.menuOf)).c_str());
    const float ts = Ui::labelScaleFor(outW_, outH_) + 0.25f, s = Ui::bodyScaleFor(outW_, outH_), th = ui.textHeight(ts);
    const bool pad = st.seats.pad[std::size_t(cfg_.splitPlayer)] != 0;
    const bool desk = cfg_.splitPlayer == 0 && st.seats.desk;
    const bool hint = !st.menuDeep && (pad || desk);
    const std::string resume = tr("Resume");
    const float gh = std::round(th * 1.25f), hs = ts * 0.9f;
    const PadChord start = padChordOf(settings_.pad, KeyAction::PauseMenu);
    const SDL_GamepadType type = st.padType[std::size_t(cfg_.splitPlayer)];
    const float capW = pad ? padGlyphWidth(ui, start.button, type, gh) : ui.textWidth("Esc", hs) + 12 * s;
    const float hintW = capW + 8 * s + ui.textWidth(resume, hs);
    const float w = std::max(ui.textWidth(line, ts), hint ? hintW : 0.0f) + 48 * s;
    const float h = th + (hint ? gh + 14 * s : 0.0f) + 32 * s;
    const SDL_FRect box{std::round(outW_ / 2.0f - w / 2), std::round(outH_ / 2.0f - h / 2), w, h};
    ui.panel(box);
    ui.text(line, box.x + w / 2, box.y + 16 * s, theme::kTitle, ts, Align::Centre);
    if (!hint) return;
    const float x = box.x + (w - hintW) / 2, y = box.y + 16 * s + th + 14 * s;
    if (pad) {
        drawPadGlyph(ui, start.button, type, x + capW / 2, y + gh / 2, gh);
    } else {
        ui.outline({x, y, capW, gh}, theme::kDim, std::max(1.0f, s));
        ui.text("Esc", x + capW / 2, y + (gh - ui.textHeight(hs)) / 2, theme::kText, hs, Align::Centre);
    }
    ui.text(resume, x + capW + 8 * s, y + (gh - ui.textHeight(hs)) / 2, theme::kText, hs);
}

void Session::dropPointer() {
    peekHeld_ = false;  // (the classic view's key: its release goes to the half with the menu)
    leftDown_ = repairDrag_ = dragging_ = minimapDrag_ = middleDrag_ = false;
    ping_ = {};
    cancelRadarDrag();
    if (command_) command_->cancelPress();
}

// Somebody's gamepad is gone (docs/split-screen.md 4.11): what to do in that half, who is waited for in the other one.
void Session::drawPadLost(Ui& ui) {
    const SplitState& st = *cfg_.split;
    const bool mine = st.padLost[std::size_t(cfg_.splitPlayer)];
    Ui::ModernScope modern(ui, true);
    SDL_SetRenderViewport(r_, nullptr);
    SDL_SetRenderClipRect(r_, nullptr);
    ui.fill(SDL_FRect{0, 0, float(outW_), float(outH_)}, Colour{0, 0, 0, 150});
    std::vector<std::string> lines{trf("%s: reconnect the gamepad", trf("Player %d", (mine ? cfg_.splitPlayer : 1 - cfg_.splitPlayer) + 1).c_str())};
    if (mine) lines.push_back(tr("Or press a button on another gamepad."));
    if (mine && cfg_.splitPlayer == 0 && st.seats.desk) lines.push_back(tr("Click to go on with the mouse and keyboard."));
    const float s = Ui::bodyScaleFor(outW_, outH_), room = outW_ - 72 * s;
    float ts = Ui::labelScaleFor(outW_, outH_), widest = 1;
    for (const auto& l : lines) widest = std::max(widest, ui.textWidth(l, ts));
    if (widest > room) ts *= room / widest, widest = room;
    const float lh = ui.textHeight(ts) + 10 * s;
    const float w = widest + 48 * s, h = float(lines.size()) * lh + 26 * s;
    const SDL_FRect box{std::round(outW_ / 2.0f - w / 2), std::round(outH_ / 2.0f - h / 2), w, h};
    ui.panel(box);
    for (std::size_t i = 0; i < lines.size(); ++i)
        ui.text(lines[i], box.x + w / 2, box.y + 18 * s + float(i) * lh, i == 0 ? theme::kTitle : theme::kText, ts, Align::Centre);
}

void Session::splitRestart() {
    netNotices_.clear();
    netPings_.clear();
    netMarkers_.clear();
    netBanner_.clear();
    partners_.clear();
    surrenderArmed_ = restartArmed_ = leaveArmed_ = 0;
    pauseOptions_ = false;
    result_ = SessionResult::None;
    endClock_ = 0;
    endBoth_ = false;
    restart();
}

// This player's game is over (docs/split-screen.md 4.14, 4.15): one line while the other one plays on (the banner shows
// for 5 seconds, renderFrame), then the way to the common result page.
void Session::drawSplitEnd(Ui& ui) {
    SplitState& st = *cfg_.split;
    const bool back = ui.takeBack(), go = ui.takeActivate() || ui.clicked();
    Ui::ModernScope modern(ui, true);
    SDL_SetRenderViewport(r_, nullptr);
    SDL_SetRenderClipRect(r_, nullptr);
    const float ts = Ui::labelScaleFor(outW_, outH_), s = Ui::bodyScaleFor(outW_, outH_);
    const SDL_Rect bf = battlefieldRect();
    const auto line = [&](const std::string& text, float y, Colour c) {
        const float room = bf.w - 44 * s, tw = ui.textWidth(text, ts), k = tw > room ? room / tw : 1.0f;
        const SDL_FRect box{std::round(bf.x + bf.w / 2.0f - tw * k / 2 - 14 * s), y, tw * k + 28 * s, ui.textHeight(ts) + 14 * s};
        ui.panel(box);
        ui.text(text, box.x + box.w / 2, box.y + 7 * s, c, ts * k, Align::Centre);
    };
    if (!st.bothEnded()) {
        if (endClock_ < 5) return;
        const std::string name = uiUtf8(lockstep().playerName(1 - cfg_.splitPlayer));
        const float top = classicUi() ? bf.y + 34 * s : command_->topBarH() + skin_->px(8);
        line(std::string(tr(myEndState() == game::GameEnd::Won ? "Victory" : "Defeat")) + ".  " + trf("%s plays on", name.c_str()), top, theme::kText);
        return;
    }
    if (endClock_ < 1.5) {  // (orders still being given when the game ends: only a press after the line appears counts)
        st.anyPress = false;
        return;
    }
    const float pulse = 0.65f + 0.35f * std::sin(SDL_GetTicks() / 300.0f);
    line(tr("Click or press a button to see the result"), bf.y + bf.h * 0.62f, Colour{255, 226, 170, static_cast<unsigned char>(255 * pulse)});
    if (back || go || st.anyPress) st.request = SplitRequest::ShowResult;
}

game::SoundSystem& Session::speech() { return cfg_.split ? cfg_.split->sound : snd_; }

void Session::splitTick() {
    if (!awards_.started) beginAwards();
    simulateTick(*world_);
}

void Session::splitAfterTicks(double phase) {
    tickAccumulator_ = phase;
    coopFrame();
    updatePartners();
    netEvents();
}

}  // namespace d2k::platform
