#include "platform/split_screen.hpp"

#include "net/local_pair.hpp"
#include "net/loopback.hpp"
#include "platform/gamepad.hpp"
#include "platform/net_game.hpp"
#include "platform/pointer.hpp"
#include "platform/user_data.hpp"
#include "render/cursor.hpp"
#include "render/frame_probe.hpp"
#include "render/hdr.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include <utility>

namespace d2k::platform {

// --- one half ------------------------------------------------------------------------------

HalfScope::HalfScope(SDL_Renderer* r, int player, SDL_Texture* target, SDL_Point window)
    : r_(r), frame_(logicalFrameOverride()), screen_(render::screenTarget()), target_(SDL_GetRenderTarget(r)), mods_(SDL_GetModState()),
      clearMods_(player == 1) {
    full_ = std::exchange(Ui::fullWindow(), window);
    float w = 0, h = 0;
    SDL_GetTextureSize(target, &w, &h);
    logicalFrameOverride() = SDL_Point{int(w), int(h)};
    render::setScreenTarget(target);
    if (target_ != target) SDL_SetRenderTarget(r_, target);
    if (clearMods_) SDL_SetModState(SDL_KMOD_NONE);
}

HalfScope::~HalfScope() {
    if (clearMods_) SDL_SetModState(mods_);
    if (SDL_GetRenderTarget(r_) != target_) SDL_SetRenderTarget(r_, target_);
    render::setScreenTarget(screen_);
    logicalFrameOverride() = frame_;
    Ui::fullWindow() = full_;
}

HalfScope SplitScreen::scope(int k) { return HalfScope(env_.renderer, k, targets_[std::size_t(k)].get(), window_); }

// --- start and end -------------------------------------------------------------------------

SplitScreen::SplitScreen(const Env& env, std::array<std::unique_ptr<GameData>, 2> data, SessionConfig cfg)
    : env_(env) {
    if (!data[0] || !data[1] || !data[0]->start.mp) throw std::runtime_error("split screen: no game start");
    start_ = *data[0]->start.mp;
    state_.seats = assignSeats(env_.devices.pads(), !kDevicePlatform, data[0]->start.split && data[0]->start.split->swapped);
    if (!layoutHalves(false) && !targets_[1]) throw std::runtime_error("split screen: no size");

    connect();

    const int ticks = std::exchange(cfg.ticks, 0);  // --ticks: the pair runs them (below)
    cfg.autoSaves = false;
    if (std::exchange(cfg.tacticalPause, false)) state_.tacticalBy = 0;  // --tactical-pause
    cfg.split = &state_;
    for (std::size_t k = 0; k < 2; ++k) {
        const HalfScope s = scope(int(k));
        SessionConfig c = cfg;
        c.splitPlayer = int(k);
        c.net = games_[k];
        if (k == 1) {
            c.recordAchievements = false;
            c.mouseAt.reset();
        }
        uis_[k] = std::make_unique<Ui>(env_.renderer);
        uis_[k]->setFont(env_.font);
        sessions_[k] = std::make_unique<Session>(env_.renderer, std::move(data[k]), env_.settings, env_.audio, env_.sounds, c);
        if (env_.fixedStep > 0) sessions_[k]->setFixedStep(env_.fixedStep);
        pads_[k] = std::make_unique<Gamepad>(env_.settings);
    }
    for (int k = 0; k < 2; ++k) {
        seat(k, state_.seats.pad[std::size_t(k)]);
        half(k).coopNotice(render::trf("Player %d", k + 1) + ": " + deviceName(k), 5000);
    }
    noteStart();
    if (env_.padsCount) state_.padLost = {!state_.seats.desk && !state_.seats.pad[0], !state_.seats.pad[1]};
    for (int i = 0; i < ticks && runTick(SDL_GetTicks()); ++i) {}
    last_ = SDL_GetTicksNS();
    SDL_Log("Split screen: %s, %dx%d and %dx%d of %dx%d, player 1: %s, player 2: %s", splitLayoutName(env_.settings.splitLayout), rects_.half[0].w,
            rects_.half[0].h, rects_.half[1].w, rects_.half[1].h, window_.x, window_.y, deviceName(0).c_str(), deviceName(1).c_str());
}

void SplitScreen::connect() {
    for (auto& g : games_) {
        if (!g) g = std::make_shared<NetGame>();  // (the Sessions keep theirs over a restart)
        g->session.reset();                       // before its transport
    }
    for (auto& g : games_) g->transport.reset();
    net_ = std::make_unique<net::LoopbackNetwork>();
    std::array<std::unique_ptr<net::LoopbackTransport>, 2> wire;
    for (auto& w : wire) w = std::make_unique<net::LoopbackTransport>(*net_);
    const std::array<int, 2> node{wire[0]->node(), wire[1]->node()};
    const auto tps = std::uint32_t(std::max(1, Settings::gameTicksPerSecond(start_.gameSpeed)));
    for (std::size_t k = 0; k < 2; ++k) {
        games_[k]->session = std::make_unique<net::NetSession>(*wire[k], net::localPairConfig(start_, int(k), node[1 - k], tps), SDL_GetTicks());
        games_[k]->transport = std::move(wire[k]);
        games_[k]->reportDir = prefPath() + "desync";
    }
}

void SplitScreen::noteStart() {
    startHashes_.push_back({game::worldSyncHash(half(0).world()), game::worldSyncHash(half(1).world())});
}

// "Restart mission": the same game (map, sides, rules; a new random seed) with the art that is loaded.
void SplitScreen::restart() {
    SDL_Log("Split screen: restart after %u ticks", half(0).world().gameTicks());
    {   // The game played so far keeps its replay: its orders go with the old connection.
        const HalfScope s = scope(0);
        half(0).writeNetReplay();
    }
    // Another random seed, as a solo Restart draws one: the same for both halves.
    if (half(0).start().freshSeed) {
        start_.seed = newGameSeed();
        for (int k = 0; k < 2; ++k) half(k).setSplitSeed(start_.seed);
        SDL_Log("Random seed: %u", start_.seed);
    }
    connect();
    for (int k = 0; k < 2; ++k) {
        const HalfScope s = scope(k);
        half(k).splitRestart();
        pads_[std::size_t(k)]->reset();
        pads_[std::size_t(k)]->releaseAll();
    }
    clock_ = {};
    state_.menuOf = state_.tacticalBy = -1;
    state_.menuDeep = state_.anyPress = wasStopped_ = false;
    state_.end = {};
    state_.request = SplitRequest::None;
    orders_ = {};
    mouseOf_ = -1;
    mouseHeld_ = 0;
    noteStart();
}

SplitScreen::~SplitScreen() {
    halfPointerRect() = {0, 0, 0, 0};
    if (minFor_) SDL_SetWindowMinimumSize(env_.window, oldMin_.x, oldMin_.y);
    for (const int k : {1, 0}) {
        if (!sessions_[std::size_t(k)]) continue;
        const HalfScope s = scope(k);
        sessions_[std::size_t(k)].reset();
    }
}

// --- layout --------------------------------------------------------------------------------

bool SplitScreen::layoutHalves(bool floatTargets) {
    int w = 0, h = 0;
    outputDrawingSize(env_.renderer, w, h);
    if (w <= 0 || h <= 0) return false;
    setMinimumSize();
    const SplitRects r = splitRects(env_.settings.splitLayout, w, h);
    const bool same = targets_[0] && targets_[1] && floatTargets == float_ && r.half[0].w == rects_.half[0].w && r.half[0].h == rects_.half[0].h;
    // Another size: both cameras keep their centre.
    std::array<SDL_FPoint, 2> centre{};
    const bool resized = r.half[0].w != rects_.half[0].w || r.half[0].h != rects_.half[0].h;
    const bool keep = resized && sessions_[0] && sessions_[1];
    if (keep)
        for (std::size_t k = 0; k < 2; ++k) centre[k] = sessions_[k]->viewCentre();
    rects_ = r;
    window_ = {w, h};
    if (same) return false;
    float_ = floatTargets;
    for (std::size_t k = 0; k < 2; ++k) {
        SDL_Texture* t = floatTargets ? render::Hdr::createTarget(env_.renderer, r.half[k].w, r.half[k].h)
                                      : SDL_CreateTexture(env_.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, r.half[k].w, r.half[k].h);
        if (!t) throw std::runtime_error(std::string("split screen: ") + SDL_GetError());
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
        targets_[k].reset(t);
    }
    if (keep)
        for (int k = 0; k < 2; ++k) {
            const HalfScope s = scope(k);
            half(k).centreView(centre[std::size_t(k)].x, centre[std::size_t(k)].y);
        }
    return true;
}

// The window stays large enough for two halves while the game runs (section 4.12).
void SplitScreen::setMinimumSize() {
    if (!sessions_[1] || !env_.live || kDevicePlatform || minFor_ == env_.settings.splitLayout) return;
    if (!minFor_) SDL_GetWindowMinimumSize(env_.window, &oldMin_.x, &oldMin_.y);
    minFor_ = env_.settings.splitLayout;
    int w = *minFor_ == SplitLayout::Side ? 1280 : 800, h = *minFor_ == SplitLayout::Side ? 500 : 800;
    SDL_Rect use{};
    if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(env_.window), &use)) {
        int top = 0, left = 0, bottom = 0, right = 0;
        SDL_GetWindowBordersSize(env_.window, &top, &left, &bottom, &right);
        w = std::min(w, use.w - left - right);
        h = std::min(h, use.h - top - bottom);
    }
    SDL_SetWindowMinimumSize(env_.window, std::max(1, w), std::max(1, h));
}

// --- gamepads ------------------------------------------------------------------------------

std::string SplitScreen::deviceName(int k) const {
    const SDL_JoystickID id = state_.seats.pad[std::size_t(k)];
    if (id)
        for (const PadInfo& p : env_.devices.pads())
            if (p.id == id) return p.name;
    return k == 0 && state_.seats.desk ? render::tr("Mouse and keyboard") : "-";
}

void SplitScreen::seat(int k, SDL_JoystickID id) {
    state_.seats.pad[std::size_t(k)] = id;
    pads_[std::size_t(k)]->bind(id, k);
    state_.padType[std::size_t(k)] = pads_[std::size_t(k)]->type();
}

// "Swap gamepads" in the menu: until the game ends.
void SplitScreen::swapPads() {
    const auto [a, b] = state_.seats.pad;
    if (!a || !b) return;
    seat(0, 0);
    seat(1, 0);
    seat(0, b);
    seat(1, a);
    for (int k = 0; k < 2; ++k) half(k).coopNotice(render::trf("Player %d", k + 1) + ": " + deviceName(k), 5000);
}

// A gamepad without a place: connected, or one of its buttons was pressed (that press does nothing else).
bool SplitScreen::takeSeat(SDL_JoystickID id, bool pressed) {
    if (!id || id == state_.seats.pad[0] || id == state_.seats.pad[1]) return false;
    const int k = seatForPad(state_.seats, state_.padLost);
    if (k < 0) return false;
    const auto pads = env_.devices.pads();
    const auto it = std::find_if(pads.begin(), pads.end(), [&](const PadInfo& p) { return p.id == id; });
    if (it == pads.end() || !it->playable) return false;
    const bool lost = std::exchange(state_.padLost[std::size_t(k)], false);
    seat(k, id);
    // It joins the mouse: that one keeps the half until the pad is used.
    if (!lost && !pressed) pads_[std::size_t(k)]->mouseUsed();
    half(k).coopNotice(render::trf("Player %d", k + 1) + ": " + it->name, 5000);
    SDL_Log("Split screen: player %d: %s", k + 1, it->name.c_str());
    return true;
}

// The game stopped (a menu, a missing gamepad): nothing stays held in the halves without a menu.
void SplitScreen::noteStop() {
    const bool stopped = state_.stopped();
    if (stopped && !wasStopped_) {
        for (int k = 0; k < 2; ++k) {
            if (half(k).paused()) continue;
            pads_[std::size_t(k)]->releaseAll();
            half(k).dropPointer();
            if (mouseOf_ == k) mouseOf_ = -1, mouseHeld_ = 0;
        }
    }
    wasStopped_ = stopped;
}

void SplitScreen::hold() {
    if (state_.menuOf < 0 && (playing(0) || playing(1))) half(0).setPaused(true);
    // A slider or button held with the mouse in the open menu: its Ui must see the release, the real one is dropped below.
    if (mouseOf_ >= 0 && (mouseHeld_ & SDL_BUTTON_LMASK)) {
        SDL_Event up{};
        up.type = SDL_EVENT_MOUSE_BUTTON_UP;
        up.button.button = SDL_BUTTON_LEFT;
        const SplitRect& h = rects_.half[std::size_t(mouseOf_)];
        float x = 0, y = 0;
        SDL_GetMouseState(&x, &y);
        const float px = windowToPixels(env_.window);
        up.button.x = std::clamp(x * px - float(h.x), 0.0f, float(h.w - 1));
        up.button.y = std::clamp(y * px - float(h.y), 0.0f, float(h.h - 1));
        const HalfScope s = scope(mouseOf_);
        uis_[std::size_t(mouseOf_)]->handleEvent(up);
    }
    for (int k = 0; k < 2; ++k) {
        pads_[std::size_t(k)]->releaseAll();
        half(k).dropPointer();
    }
    mouseOf_ = -1;
    mouseHeld_ = 0;
    noteStop();
}

void SplitScreen::updatePads() {
    const Uint64 now = SDL_GetTicksNS();
    const double dt = env_.fixedStep > 0 ? 1.0 / 60.0 : std::clamp(double(now - last_) / 1e9, 0.0, 0.1);  // (scripts: a fixed clock)
    env_.settings.autoTvActive = env_.settings.tvMode == Settings::TvMode::Auto && pads_[0]->tvMode(env_.window);
    for (int k = 0; k < 2; ++k) {
        const HalfScope s = scope(k);
        Gamepad& pad = *pads_[std::size_t(k)];
        Session& me = half(k);
        Ui& ui = *uis_[std::size_t(k)];
        if (me.paused()) pad.updateMenu(ui, &me, dt);
        else if (state_.menuOf >= 0) {  // the other player's menu is open: Start closes it, not out of Options
            if (pad.takePause() && !half(state_.menuOf).pauseSubPage()) half(state_.menuOf).setPaused(false);
        }
        else if (state_.stopped()) {  // a gamepad is missing: only the menu
            if (pad.takePause()) me.setPaused(true);
        } else if (playing(k)) pad.updateGame(me, ui, dt);
        else if (playing(1 - k)) pad.updateCamera(me, ui, dt);  // out of the game: looks on
        else if (pad.takeAnyPress()) state_.anyPress = true;  // both games are over
    }
}

// --- the frame -----------------------------------------------------------------------------

void SplitScreen::handleEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_GAMEPAD_ADDED: takeSeat(e.gdevice.which, false); return;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (takeSeat(e.gbutton.which, true)) return;
        [[fallthrough]];
    case SDL_EVENT_GAMEPAD_REMOVED:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        for (int k = 0; k < 2; ++k) pads_[std::size_t(k)]->setCapture(k == state_.menuOf);
        for (int k = 0; k < 2; ++k) {
            const bool used = pads_[std::size_t(k)]->active();
            if (!pads_[std::size_t(k)]->handleEvent(e) || e.type != SDL_EVENT_GAMEPAD_REMOVED) continue;
            state_.seats.pad[std::size_t(k)] = 0;
            // (player 1 with the mouse in hand does not miss it)
            // (after the end nobody needs it: the way to the result page stays open)
            state_.padLost[std::size_t(k)] = env_.padsCount && !state_.bothEnded() && (used || k == 1 || !state_.seats.desk);
            SDL_Log("Split screen: player %d's gamepad is gone", k + 1);
        }
        noteStop();
        return;
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL: routeMouse(e); return;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT: {
        // The keyboard is player 1's, or works in the open menu.
        const int k = state_.menuOf >= 0 ? state_.menuOf : state_.seats.desk ? 0 : -1;
        if (k < 0) return;
        if (state_.menuOf < 0 && state_.stopped()) {  // a gamepad is missing: player 1 goes on without, Esc opens the menu
            if (e.type != SDL_EVENT_KEY_DOWN || e.key.repeat) return;
            if (state_.padLost[0]) state_.padLost[0] = false;
            else if (e.key.key == SDLK_ESCAPE) half(k).setPaused(true);
            return;
        }
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE && !half(k).paused() && !playing(k) && playing(1 - k))
            half(k).setPaused(true);  // (looking on: Esc still opens the menu)
        else send(k, e);
        return;
    }
    case SDL_EVENT_PINCH_BEGIN:
    case SDL_EVENT_PINCH_UPDATE:
    case SDL_EVENT_PINCH_END: {  // a trackpad pinch zooms player 1's half around the pointer
        float x = 0, y = 0;
        SDL_GetMouseState(&x, &y);
        const float k = windowToPixels(env_.window);
        if (state_.seats.desk && state_.menuOf < 0 && mouseHalf(rects_, -1, x * k, y * k) == 0) send(0, e);
        return;
    }
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        if (env_.live && SDL_GetKeyboardFocus() != env_.window) hold();  // (gamepads are silent without the focus)
        for (int k = 0; k < 2; ++k) send(k, e);
        return;
    default: return;
    }
}

// As the App does it for a normal game: the battlefield gets the events, menus and prompts through the Ui.
void SplitScreen::send(int k, const SDL_Event& e) {
    const HalfScope s = scope(k);
    Session& me = half(k);
    const bool input = !me.paused() && playing(k);
    if (!input || e.type == SDL_EVENT_MOUSE_MOTION) uis_[std::size_t(k)]->handleEvent(e);
    me.handleEvent(e);
}

// The mouse belongs to player 1's half, or to the half with the open menu. A drag that leaves its half goes on there,
// clamped to the edge; the release always goes where the press went.
void SplitScreen::routeMouse(SDL_Event e) {
    float *x = &e.motion.x, *y = &e.motion.y;
    SDL_MouseID which = e.motion.which;
    if (e.type == SDL_EVENT_MOUSE_WHEEL) x = &e.wheel.mouse_x, y = &e.wheel.mouse_y, which = e.wheel.which;
    else if (e.type != SDL_EVENT_MOUSE_MOTION) x = &e.button.x, y = &e.button.y, which = e.button.which;
    const bool menu = state_.menuOf >= 0;
    const bool up = e.type == SDL_EVENT_MOUSE_BUTTON_UP;
    int k = mouseOf_;
    if (k < 0) {
        if (up || (!menu && (!state_.seats.desk || which == SDL_TOUCH_MOUSEID))) return;  // (touch: menus only)
        k = mouseHalf(rects_, state_.menuOf, *x, *y);
        if (k < 0 && !menu && state_.bothEnded() && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) state_.anyPress = true;
        if (k < 0) return;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        mouseOf_ = k;
        mouseHeld_ |= SDL_BUTTON_MASK(e.button.button);
    } else if (up) {
        mouseHeld_ &= ~SDL_BUTTON_MASK(e.button.button);
        if (!mouseHeld_) mouseOf_ = -1;
    }
    if (!menu && state_.stopped() && e.type != SDL_EVENT_MOUSE_MOTION) {  // a gamepad is missing
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) state_.padLost[0] = false;
        mouseOf_ = -1;
        mouseHeld_ = 0;
        return;
    }
    const SplitRect& h = rects_.half[std::size_t(k)];
    if (!menu && state_.bothEnded() && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) state_.anyPress = true;
    *x = std::clamp(*x - float(h.x), 0.0f, float(h.w - 1));
    *y = std::clamp(*y - float(h.y), 0.0f, float(h.h - 1));
    // The last device used wins inside player 1's half (as App does it for a normal game) and in the open menu.
    if ((k == 0 || menu) && (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                   (e.type == SDL_EVENT_MOUSE_MOTION && std::abs(e.motion.xrel) + std::abs(e.motion.yrel) > 4)))
        pads_[std::size_t(k)]->mouseUsed();
    const bool looksOn = !half(k).paused() && !playing(k) && playing(1 - k);
    if (looksOn && e.type != SDL_EVENT_MOUSE_MOTION && e.type != SDL_EVENT_MOUSE_WHEEL) return;
    send(k, e);
}

// Where the pointer is held (App::updateMouseConfine) and scrolls (screenEdges): player 1's half while the game runs.
void SplitScreen::updatePointer() {
    SDL_FRect r{0, 0, 0, 0};
    if (state_.seats.desk && state_.menuOf < 0 && !state_.padLost[0] && !state_.padLost[1] && (playing(0) || playing(1))) {
        const float k = 1.0f / std::max(0.01f, windowToPixels(env_.window));
        const SplitRect& h = rects_.half[0];
        r = {h.x * k, h.y * k, h.w * k, h.h * k};
    }
    halfPointerRect() = r;
}

bool SplitScreen::pointerAt(float x, float y, Session::CursorChoice& c) {
    if (state_.menuOf < 0 && (!state_.seats.desk || pads_[0]->active())) return false;
    c = {};
    const int k = mouseOf_ >= 0 ? mouseOf_ : mouseHalf(rects_, state_.menuOf, x, y);
    const HalfScope s = scope(std::max(k, 0));
    if (k < 0) {  // over the other half: an arrow of the same size
        c.scale = half(0).cursorAt(-1, -1).scale;
        c.hq = env_.settings.enhanced();
        return true;
    }
    const SplitRect& h = rects_.half[std::size_t(k)];
    c = half(k).cursorAt(x - float(h.x), y - float(h.y));
    return true;
}

bool SplitScreen::runTick(std::uint64_t nowMs) {
    game::World &a = half(0).world(), &b = half(1).world();
    net_->setTime(nowMs);
    if (!net::exchangeLocalPair(*games_[0]->session, *games_[1]->session, a, b, nowMs)) return false;
    for (int k = 0; k < 2; ++k) {
        const HalfScope s = scope(k);
        half(k).splitTick();
    }
    for (const game::StampedOrder& o : games_[0]->session->lastTickOrders())
        if (o.player < 2) ++orders_[o.player];
    return true;
}

void SplitScreen::update() {
    layoutHalves(float_);
    if (state_.request == SplitRequest::SwapPads) {
        state_.request = SplitRequest::None;
        swapPads();
    } else if (state_.request == SplitRequest::Restart) {
        restart();
    }
    if (!playing(0) && !playing(1)) state_.tacticalBy = -1;
    updatePointer();
    noteStop();
    updatePads();
    noteStop();
    state_.menuDeep = state_.menuOf >= 0 && half(state_.menuOf).pauseSubPage();
    for (int k = 0; k < 2; ++k) {
        const HalfScope s = scope(k);
        half(k).update();
    }
    const Uint64 now = SDL_GetTicksNS();
    const double dt = env_.fixedStep > 0 ? env_.fixedStep : double(now - last_) / 1e9;
    last_ = now;
    const std::uint64_t nowMs = SDL_GetTicks();
    const int due = clock_.advance(dt, Settings::gameTicksPerSecond(start_.gameSpeed), state_.held());
    int ran = 0;
    while (ran < due && runTick(nowMs)) ++ran;
    if (ran == 0) {  // no tick in this frame: the partner's cursor, pings
        net_->setTime(nowMs);
        net::pumpLocalPair(*games_[0]->session, *games_[1]->session, nowMs);
    }
    for (int k = 0; k < 2; ++k) {
        const HalfScope s = scope(k);
        half(k).splitAfterTicks(clock_.owed);
        state_.end[std::size_t(k)] = SplitEnd(int(half(k).endState()));
    }
    if (state_.bothEnded()) state_.padLost = {};
}

void SplitScreen::render(bool floatTargets) {
    layoutHalves(floatTargets);
    SDL_Renderer* r = env_.renderer;
    for (int k = 0; k < 2; ++k) {
        const HalfScope s = scope(k);
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        SDL_RenderClear(r);
        Ui& ui = *uis_[std::size_t(k)];
        Gamepad& pad = *pads_[std::size_t(k)];
        Session& me = half(k);
        ui.beginFrame();
        me.render(ui);
        if (!me.paused() && playing(k) && !state_.stopped()) pad.drawGame(me, ui);
        ui.endFrame();
        if (float x = 0, y = 0; env_.cursor && (me.paused() || !state_.stopped()) && pad.cursor(x, y)) {
            SDL_SetRenderViewport(r, nullptr);
            SDL_SetRenderClipRect(r, nullptr);
            const Session::CursorChoice c = me.cursorAt(x, y);
            float scale = c.scale;
            if (env_.settings.enhanced()) scale = env_.cursorScale(scale, window_.y);
            if (pad.tvMode(env_.window)) scale *= 1.5f;
            env_.cursor->draw(c.id, x, y, scale, c.hq);
        }
    }
    SDL_SetRenderViewport(r, nullptr);
    SDL_SetRenderClipRect(r, nullptr);
    for (std::size_t k = 0; k < 2; ++k) {
        const SplitRect& h = rects_.half[k];
        const SDL_FRect dst{float(h.x), float(h.y), float(h.w), float(h.h)};
        SDL_RenderTexture(r, targets_[k].get(), nullptr, &dst);
    }
    const SDL_FRect seam{float(rects_.divider.x), float(rects_.divider.y), float(rects_.divider.w), float(rects_.divider.h)};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);  // (the App's; menus and dimming rely on it)
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_RenderFillRect(r, &seam);
    ++frame_;
    static const bool check = [] { const char* e = std::getenv("D2K_SPLIT_CHECK"); return e && *e; }();
    if (check && !checkResult_) runCheck();
}

// --- the outcome ---------------------------------------------------------------------------

SessionResult SplitScreen::result() const {
    for (const auto& s : sessions_)
        if (s->result() == SessionResult::QuitApp) return SessionResult::QuitApp;
    if (state_.request == SplitRequest::QuitApp) return SessionResult::QuitApp;
    for (const auto& s : sessions_)
        if (s->result() == SessionResult::QuitToMenu) return SessionResult::QuitToMenu;
    return state_.request == SplitRequest::QuitToMenu || state_.request == SplitRequest::ShowResult ? SessionResult::QuitToMenu
                                                                                                     : SessionResult::None;
}

SplitOutcome SplitScreen::outcome() const {
    const auto& split = sessions_[0]->start().split;
    return splitOutcome(split && split->role == SplitRole::Rival, state_.end[0], state_.end[1]);
}

int SplitScreen::takeClickSounds() {
    int n = 0;
    for (auto& ui : uis_) n += ui->takeClickSounds();
    return n;
}

}  // namespace d2k::platform
