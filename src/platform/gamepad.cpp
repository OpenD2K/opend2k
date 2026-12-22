#include "platform/gamepad.hpp"

#include "platform/pad_glyphs.hpp"
#include "platform/pointer.hpp"
#include "platform/session.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace d2k::platform {

namespace {
constexpr int kRingSlices = 8;
// The ring's slices, clockwise from the top.
enum Slice { kGuard, kScatter, kAttackMove, kStop, kDeploy, kForceFire, kForceMove, kRepeat };
const char* const kSliceLabel[kRingSlices] = {"Guard", "Scatter", "Attack-move", "Stop", "Deploy", "Force fire", "Force move",
                                              "Repeat build"};
bool sliceNeedsUnits(int s) { return s != kRepeat; }

// The build ring (docs/gamepad.md "Build ring"): up to 8 of the page's items around the centre, more on D-pad left /
// right sub-pages; the pages in D-pad down order.
constexpr int kBuildSlots = 8;
constexpr int kBuildPages = int(render::BuildRingPage::Count);
const char* const kBuildPageName[kBuildPages] = {"Units", "Buildings", "Special", "Starport"};

float dist(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }

bool isDpad(int b) { return b >= SDL_GAMEPAD_BUTTON_DPAD_UP && b <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT; }
int dpadDir(int b) {
    switch (b) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return 0;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return 1;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return 2;
    default: return 3;
    }
}
}  // namespace

Gamepad::Gamepad(Settings& settings) : settings_(settings) {}

Gamepad::~Gamepad() {
    close();
    for (SDL_Gamepad* g : others_) SDL_CloseGamepad(g);
    others_.clear();
}

SDL_GamepadType Gamepad::type() const { return pad_ ? SDL_GetGamepadType(pad_) : SDL_GAMEPAD_TYPE_STANDARD; }

namespace {
// Apple TV (docs/tvos.md): SDL's mapping of the Siri Remote ("Remote": click = A, Menu = B, touch surface = left
// stick) leaves its Play/Pause button (joystick button 1) unmapped; it becomes Start (the in-game menu).
void mapSiriRemote(SDL_Gamepad* pad, SDL_JoystickID id) {
#if defined(SDL_PLATFORM_TVOS)
    SDL_Joystick* js = SDL_GetGamepadJoystick(pad);
    const char* name = SDL_GetGamepadName(pad);
    const bool remote = (name && std::strstr(name, "Remote")) ||
                        (js && SDL_GetNumJoystickButtons(js) == 3 && SDL_GetNumJoystickAxes(js) == 2 && SDL_GetNumJoystickHats(js) == 0);
    if (!remote) return;
    char* m = SDL_GetGamepadMapping(pad);
    if (!m) return;
    std::string mapping = m;
    SDL_free(m);
    if (mapping.find(",start:") != std::string::npos) return;
    if (!mapping.empty() && mapping.back() != ',') mapping += ',';
    mapping += "start:b1,";
    if (SDL_SetGamepadMapping(id, mapping.c_str())) SDL_Log("Gamepad: Siri Remote - Play/Pause = Start");
    else SDL_Log("Gamepad: Siri Remote mapping failed: %s", SDL_GetError());
#else
    (void)pad;
    (void)id;
#endif
}
}  // namespace

void Gamepad::open(SDL_JoystickID id) {
    if (id == padId_) return;
    for (SDL_Gamepad* g : others_)
        if (SDL_GetGamepadID(g) == id) return;
    SDL_Gamepad* g = SDL_OpenGamepad(id);
    if (!g) {
        SDL_Log("Gamepad: could not open %u: %s", unsigned(id), SDL_GetError());
        return;
    }
    mapSiriRemote(g, id);
    const char* name = SDL_GetGamepadName(g);
    SDL_Log("Gamepad: %s connected (type %d)%s", name ? name : "?", int(SDL_GetGamepadType(g)), pad_ ? " (standby)" : "");
    if (pad_) {
        others_.push_back(g);
        return;
    }
    pad_ = g;
    padId_ = id;
}

void Gamepad::switchTo(SDL_JoystickID id) {
    for (std::size_t i = 0; i < others_.size(); ++i) {
        if (SDL_GetGamepadID(others_[i]) != id) continue;
        SDL_Gamepad* g = others_[i];
        if (pad_) others_[i] = pad_;
        else others_.erase(others_.begin() + std::ptrdiff_t(i));
        pad_ = g;
        padId_ = id;
        held_.fill(false);
        pending_.clear();
        lx_ = ly_ = rx_ = ry_ = lt_ = rt_ = 0;
        const char* name = SDL_GetGamepadName(g);
        SDL_Log("Gamepad: switched to %s", name ? name : "?");
        return;
    }
}

void Gamepad::close() {
    if (!pad_) return;
    SDL_CloseGamepad(pad_);
    pad_ = nullptr;
    padId_ = 0;
    active_ = false;
    held_.fill(false);
    pending_.clear();
    lx_ = ly_ = rx_ = ry_ = lt_ = rt_ = 0;
}

void Gamepad::bind(SDL_JoystickID id, int player) {
    bound_ = true;
    for (SDL_Gamepad* g : others_) SDL_CloseGamepad(g);
    others_.clear();
    if (id != padId_ || !id) close();
    if (!id) return;
    open(id);
    if (!pad_) return;
    SDL_SetGamepadPlayerIndex(pad_, player);
    active_ = true;
}

std::vector<PadInfo> Gamepad::pads() const {
    std::vector<PadInfo> out;
    int n = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&n);
    for (int i = 0; ids && i < n; ++i) {
        SDL_Gamepad* g = SDL_OpenGamepad(ids[i]);  // (counted: usually open already)
        if (!g) continue;
        PadInfo p;
        p.id = ids[i];
        if (const char* name = SDL_GetGamepadName(g)) p.name = name;
        p.playable = SDL_GamepadHasAxis(g, SDL_GAMEPAD_AXIS_LEFTX) && SDL_GamepadHasAxis(g, SDL_GAMEPAD_AXIS_LEFTY);
        for (const SDL_GamepadButton b : {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
                                          SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER})
            p.playable = p.playable && SDL_GamepadHasButton(g, b);
        SDL_CloseGamepad(g);
        out.push_back(std::move(p));
    }
    SDL_free(ids);
    std::sort(out.begin(), out.end(), [](const PadInfo& a, const PadInfo& b) { return a.id < b.id; });
    return out;
}

bool Gamepad::takePause() {
    bool pause = false;
    for (const auto& [b, down] : pending_)
        pause |= down && resolvePad(settings_.pad, b, std::span<const bool>()).key == KeyAction::PauseMenu;
    pending_.clear();
    return pause;
}

bool Gamepad::takeAnyPress() {
    const bool any = std::any_of(pending_.begin(), pending_.end(), [](const auto& p) { return p.second; });
    pending_.clear();
    cursorShown_ = false;
    return any;
}

void Gamepad::updateCamera(Session& s, Ui& ui, double dt) {
    now_ += dt;
    ui.setPadDescriptions(false, false, SDL_GAMEPAD_TYPE_UNKNOWN);
    mode_ = Mode::Map;
    cursorShown_ = false;
    if (!active()) {
        pending_.clear();
        return;
    }
    if (takePause()) {
        s.setPaused(true);  // (the hotkey's way needs a running game)
        return;
    }
    float x = 0, y = 0, rx = 0, ry = 0;
    pad::shapeStick(lx_, ly_, x, y);
    pad::shapeStick(rx_, ry_, rx, ry);
    x = std::clamp(x + rx, -1.0f, 1.0f);
    y = std::clamp(y + ry, -1.0f, 1.0f);
    const float fast = actionHeld(PadAction::FastScroll) ? 2.0f : 1.0f;
    if (x != 0 || y != 0) s.gamepadScroll(x * fast, y * fast, dt);
    const float z = analog(PadAction::ZoomIn) - analog(PadAction::ZoomOut);
    if (std::abs(z) > 0.05f) s.gamepadZoom(std::exp(z * 1.6f * float(dt)));
}

void Gamepad::activate() {
    if (!active_) SDL_Log("Gamepad: active device");
    active_ = true;
}

void Gamepad::mouseUsed() {
    if (active_) SDL_Log("Gamepad: the mouse took over");
    active_ = false;
}

bool Gamepad::handleEvent(const SDL_Event& e) {
    static const bool log = std::getenv("D2K_PAD_LOG") != nullptr;
    if (log && (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_JOYSTICK_BUTTON_DOWN))
        SDL_Log("Gamepad event %#x which %u button %d", unsigned(e.type), unsigned(e.gbutton.which), int(e.gbutton.button));
    if (bound_) {  // one device only: no switching, nothing of the others
        switch (e.type) {
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (!padId_ || e.gdevice.which != padId_) return false;
            SDL_Log("Gamepad: disconnected");
            close();
            return true;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (!padId_ || e.gbutton.which != padId_) return false;
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (!padId_ || e.gaxis.which != padId_) return false;
            break;
        default: return false;
        }
    }
    switch (e.type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        open(e.gdevice.which);
        return true;
    case SDL_EVENT_GAMEPAD_REMOVED:
        if (e.gdevice.which == padId_) {
            SDL_Log("Gamepad: disconnected");
            close();
            if (!others_.empty()) {
                switchTo(SDL_GetGamepadID(others_.front()));
            } else {
                int n = 0;
                if (SDL_JoystickID* ids = SDL_GetGamepads(&n)) {
                    for (int i = 0; i < n && !pad_; ++i) open(ids[i]);
                    SDL_free(ids);
                }
            }
        } else {
            for (std::size_t i = 0; i < others_.size(); ++i)
                if (SDL_GetGamepadID(others_[i]) == e.gdevice.which) {
                    SDL_CloseGamepad(others_[i]);
                    others_.erase(others_.begin() + std::ptrdiff_t(i));
                    break;
                }
        }
        return true;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (e.gbutton.which != padId_ && e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) switchTo(e.gbutton.which);
        if (e.gbutton.which == padId_) buttonEvent(e.gbutton.button, e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
        return true;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (e.gaxis.which != padId_ && std::abs(float(e.gaxis.value) / 32767.0f) > pad::kActivateDeflection) switchTo(e.gaxis.which);
        if (e.gaxis.which == padId_) axisEvent(SDL_GamepadAxis(e.gaxis.axis), float(e.gaxis.value) / 32767.0f);
        return true;
    case SDL_EVENT_GAMEPAD_REMAPPED:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_UP:
    case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
    case SDL_EVENT_GAMEPAD_UPDATE_COMPLETE:
    case SDL_EVENT_GAMEPAD_STEAM_HANDLE_UPDATED: return true;
    default: return false;
    }
}

void Gamepad::buttonEvent(int b, bool down) {
    if (b < 0 || b >= int(held_.size())) return;
    if (held_[std::size_t(b)] == down) return;
    held_[std::size_t(b)] = down;
    static const bool log = std::getenv("D2K_PAD_LOG") != nullptr;
    if (log) SDL_Log("Gamepad: %s %s (t %.3f)", padButtonName(b).c_str(), down ? "down" : "up", now_);
    if (down) activate();
    if (PadCapture& cap = padCapture(); cap.wanted) {  // the Controls page waits for a button
        if (!mayCapture_) return;                      // (split screen: the other player's)
        if (down) {
            cap.got = {b, kPadNone};
            for (int i = 0; i < int(held_.size()); ++i)
                if (i != b && held_[std::size_t(i)]) cap.got.mod = i;
            cap.wanted = false;
        }
        return;
    }
    pending_.emplace_back(b, down);
}

void Gamepad::axisEvent(SDL_GamepadAxis axis, float v) {
    v = std::clamp(v, -1.0f, 1.0f);
    if (axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
        bool& waits = triggerWaits_[axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER ? 1 : 0];
        if (waits && v >= 0.3f) return;
        waits = false;
    }
    switch (axis) {
    case SDL_GAMEPAD_AXIS_LEFTX: lx_ = v; break;
    case SDL_GAMEPAD_AXIS_LEFTY: ly_ = v; break;
    case SDL_GAMEPAD_AXIS_RIGHTX: rx_ = v; break;
    case SDL_GAMEPAD_AXIS_RIGHTY: ry_ = v; break;
    case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:
        lt_ = std::max(0.0f, v);
        if (lt_ > 0.5f && !held(kPadLT)) buttonEvent(kPadLT, true);
        else if (lt_ < 0.3f && held(kPadLT)) buttonEvent(kPadLT, false);
        break;
    case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER:
        rt_ = std::max(0.0f, v);
        if (rt_ > 0.5f && !held(kPadRT)) buttonEvent(kPadRT, true);
        else if (rt_ < 0.3f && held(kPadRT)) buttonEvent(kPadRT, false);
        break;
    default: break;
    }
    if (std::abs(v) > pad::kActivateDeflection) activate();
}

bool Gamepad::actionHeld(PadAction a) const {
    const PadChord c = settings_.pad[a];
    return c.valid() && held(c.button) && (c.mod == kPadNone || held(c.mod));
}

float Gamepad::analog(PadAction a) const {
    const PadChord c = settings_.pad[a];
    if (!c.valid() || (c.mod != kPadNone && !held(c.mod))) return 0;
    if (c.button == kPadLT) return lt_ > 0.08f ? lt_ : 0.0f;
    if (c.button == kPadRT) return rt_ > 0.08f ? rt_ : 0.0f;
    return held(c.button) ? 1.0f : 0.0f;
}

bool Gamepad::tvMode(SDL_Window* win) const {
    switch (settings_.tvMode) {
    case Settings::TvMode::On: return true;
    case Settings::TvMode::Off: return false;
    default: break;
    }
    if (SDL_IsTV() || settings_.tvLayout()) return true;
    if (bound_) return false;  // (a half of a split screen: a wide window is not a TV)
    if (!active() || !win || !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN)) return false;
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(win, &w, &h);
    return w > 1600;
}

bool Gamepad::cursor(float& x, float& y) const {
    if (!active() || !cursorShown_ || mode_ == Mode::Panel || mode_ == Mode::Build || cx_ < 0) return false;
    x = cx_;
    y = cy_;
    return true;
}

void Gamepad::releaseAll() {
    // (added to: a second call in a row finds nothing held any more; the trigger's own return clears its flag)
    triggerWaits_[0] |= held(kPadLT);
    triggerWaits_[1] |= held(kPadRT);
    held_.fill(false);
    pending_.clear();
    lx_ = ly_ = rx_ = ry_ = lt_ = rt_ = 0;
    for (auto& p : press_) p = {};
    for (auto& t : groupTimers_) t.reset();
    confirmTimer_.reset();
    confirmDown_ = panelConfirm_ = brConfirm_ = menuConfirmDown_ = false;
    airPending_ = airRing_ = false;
    if (mode_ != Mode::Panel) mode_ = Mode::Map;
}

bool Gamepad::anyHeld() const {
    return !pending_.empty() || lx_ != 0 || ly_ != 0 || rx_ != 0 || ry_ != 0 || std::find(held_.begin(), held_.end(), true) != held_.end();
}

void Gamepad::reset() {
    mode_ = Mode::Map;
    armed_ = Armed::None;
    cx_ = cy_ = -1;
    confirmDown_ = panelConfirm_ = false;
    ringSlice_ = -1;
    brSlice_ = -1;
    brConfirm_ = false;
    brItems_.clear();
    hl_ = -1;
    hlX_ = hlY_ = -1;
    for (auto& t : groupTimers_) t.reset();
    for (auto& p : press_) p = {};
    toast_.clear();
}

void Gamepad::toast(const std::string& text) {
    toast_ = text;
    toastUntil_ = now_ + 1.4;
}

// --- synthetic events ---

void Gamepad::send(Session& s, Ui& ui, const SDL_Event& e) {
    s.handleEvent(e);
    if (e.type == SDL_EVENT_MOUSE_MOTION) ui.handleEvent(e);  // as the App does for the mouse in a game
}

void Gamepad::motion(Session& s, Ui& ui, float x, float y) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.timestamp = SDL_GetTicksNS();
    e.motion.which = kPadMouseId;
    e.motion.x = x;
    e.motion.y = y;
    send(s, ui, e);
}

void Gamepad::mouseButton(Session& s, Ui& ui, float x, float y, int b, bool down, SDL_Keymod mod) {
    const SDL_Keymod old = SDL_GetModState();
    if (mod != SDL_KMOD_NONE) SDL_SetModState(mod);
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.timestamp = SDL_GetTicksNS();
    e.button.which = kPadMouseId;
    e.button.button = Uint8(b);
    e.button.down = down;
    e.button.clicks = 1;
    e.button.x = x;
    e.button.y = y;
    send(s, ui, e);
    if (mod != SDL_KMOD_NONE) SDL_SetModState(old);
}

void Gamepad::click(Session& s, Ui& ui, float x, float y, int b, SDL_Keymod mod) {
    motion(s, ui, x, y);
    mouseButton(s, ui, x, y, b, true, mod);
    mouseButton(s, ui, x, y, b, false, mod);
}

void Gamepad::key(Ui& ui, Session* s, SDL_Keycode k, SDL_Scancode sc) {
    for (const bool down : {true, false}) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.timestamp = SDL_GetTicksNS();
        e.key.which = kPadKeyboardId;
        e.key.scancode = sc;
        e.key.key = k;
        e.key.mod = SDL_KMOD_NONE;
        e.key.down = down;
        e.key.repeat = false;
        ui.handleEvent(e);
        if (s) s->handleEvent(e);
    }
}

// --- battle ---

bool Gamepad::airMouseEvent(const SDL_Event& e, Session& s, Ui& ui) {
    static const bool on = SDL_IsTV() || std::getenv("D2K_AIRMOUSE") != nullptr;
    if (!on || active()) return false;
    const float slop = pad::kClickSlop * s.gamepadUiScale();
    switch (e.type) {
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (e.button.button != SDL_BUTTON_LEFT || airRing_ || s.gamepadPlacing()) return false;
        airPending_ = true;
        airX_ = e.button.x;
        airY_ = e.button.y;
        airAt_ = now_;
        return true;  // held back until it is a click, a drag or the ring
    case SDL_EVENT_MOUSE_MOTION:
        if (airRing_) {
            const float rad = 92 * s.gamepadUiScale();
            if (const int sl = pad::ringSlice((e.motion.x - ringX_) / rad, (e.motion.y - ringY_) / rad, 8); sl >= 0) ringSlice_ = sl;
            return true;
        }
        if (airPending_ && dist(e.motion.x, e.motion.y, airX_, airY_) > slop) {  // a drag: the press goes out now
            airPending_ = false;
            mouseButton(s, ui, airX_, airY_, SDL_BUTTON_LEFT, true);
        }
        return false;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.button != SDL_BUTTON_LEFT) return false;
        if (airRing_) {
            airRing_ = false;
            ringPick(s, ui, ringSlice_);
            return true;
        }
        if (airPending_) {
            airPending_ = false;
            mouseButton(s, ui, airX_, airY_, SDL_BUTTON_LEFT, true);
        }
        return false;  // the release itself goes on as usual
    default: return false;
    }
}

void Gamepad::updateGame(Session& s, Ui& ui, double dt) {
    now_ += dt;
    ui.setPadDescriptions(false, false, SDL_GAMEPAD_TYPE_UNKNOWN);  // (the battlefield: Y opens the build panel)
    if (airPending_ && now_ - airAt_ >= pad::kHoldSecs) {  // the air mouse's long OK: the ring
        airPending_ = false;
        airRing_ = true;
        mode_ = Mode::Ring;
        ringSlice_ = -1;
        ringX_ = airX_;
        ringY_ = airY_;
        ringUnits_ = s.anyOwnUnitSelected();
        ringRally_ = !ringUnits_ && s.commandButtons().rally;
    }
    if (airRing_) return;
    s.setGamepadInput(active());
    if (!active()) {
        if (s.padPingOpen()) s.finishPingWheel(false);
        s.setGamepadSidebar(0);
        s.gamepadRadarFocus(false);
        if (mode_ != Mode::Map) mode_ = Mode::Map;
        if (confirmDown_) {  // (the mouse took over mid-press: let the session's left button go)
            confirmDown_ = false;
            mouseButton(s, ui, cx_, cy_, SDL_BUTTON_LEFT, false);
        }
        pending_.clear();
        cursorShown_ = false;
        return;
    }
    const SDL_FRect bf = s.touchBattlefield();
    const float k = s.gamepadUiScale();
    if (cx_ < 0 || cx_ < bf.x || cy_ < bf.y || cx_ > bf.x + bf.w || cy_ > bf.y + bf.h) {
        cx_ = bf.x + bf.w / 2;
        cy_ = bf.y + bf.h / 2;
    }
    cursorShown_ = true;
    if (mode_ == Mode::Panel) {  // the item list of the last frame (the panel lays out while drawing)
        const auto items = s.gamepadPanelItems();
        items_.clear();
        itemKinds_.clear();
        itemStrips_.clear();
        for (const auto& it : items) {
            items_.push_back(it.r);
            itemKinds_.push_back(int(it.kind));
            itemStrips_.push_back(it.strip);
        }
        hl_ = -1;
        if (!items_.empty()) {
            if (hlX_ < 0) {  // the first icon (else the first item)
                for (int i = 0; i < int(items_.size()) && hl_ < 0; ++i)
                    if (itemKinds_[std::size_t(i)] == int(Session::PadItem::Icon)) hl_ = i;
                if (hl_ < 0) hl_ = 0;
            } else {
                float best = 1e30f;
                for (int i = 0; i < int(items_.size()); ++i) {
                    const SDL_FRect& r = items_[std::size_t(i)];
                    const float d = dist(r.x + r.w / 2, r.y + r.h / 2, hlX_, hlY_);
                    if (d < best) best = d, hl_ = i;
                }
            }
            const SDL_FRect& r = items_[std::size_t(hl_)];
            hlX_ = r.x + r.w / 2;
            hlY_ = r.y + r.h / 2;
        }
    }
    if (brTriggerHeld_ && lt_ < .08f && rt_ < .08f) brTriggerHeld_ = false;
    if (mode_ == Mode::Build) {
        brItems_ = s.gamepadRingItems(render::BuildRingPage(brPage_), brSite_);
        if (brItems_.empty() && brSite_.id >= 0) {
            // A destroyed producer must not redirect a held A to a different bay.
            brConfirm_ = false;
            brSlice_ = -1;
        }
    }
    // Buttons, in order.
    std::vector<std::pair<int, bool>> events;
    events.swap(pending_);
    for (const auto& [b, down] : events) gameButton(s, ui, b, down);
    // (split screen: the menu just opened; the cursor's motion below would move its highlight off Resume)
    if (bound_ && s.paused()) return;
    if (s.allyOrdersOpen()) return;

    float sx = 0, sy = 0;
    pad::shapeStick(lx_, ly_, sx, sy);
    const float mag = std::min(1.0f, std::hypot(sx, sy));
    stickHeld_ = mag > 0 ? stickHeld_ + dt : 0;

    if (mode_ == Mode::Ring || s.padPingOpen()) {
        float rx = 0, ry = 0;
        pad::shapeStick(rx_, ry_, rx, ry);
        const float px = std::hypot(rx, ry) >= mag ? rx : sx, py = std::hypot(rx, ry) >= mag ? ry : sy;
        if (s.padPingOpen()) {
            if (std::hypot(px, py) <= 0.3f) pingStickReady_ = true;
            if (pingStickReady_) s.movePingWheel(px, py);
        } else if (const int sl = pad::ringSlice(px, py, kRingSlices); sl >= 0) ringSlice_ = sl;
    } else if (mode_ == Mode::Build) {
        buildRingUpdate(s, ui, sx, sy);
    } else if (mode_ == Mode::Panel) {
        const bool onRadar = hl_ >= 0 && itemKinds_[std::size_t(hl_)] == int(Session::PadItem::Radar);
        if (onRadar && mag > 0) {
            s.gamepadRadarScroll(sx, sy, dt);  // the radar highlighted: the left stick moves the view (map scale)
        } else if (const int d = panelDir_.update(sx, sy, now_); d >= 0 && hl_ >= 0) {
            std::vector<pad::Rect> rs;
            for (const auto& r : items_) rs.push_back({r.x, r.y, r.w, r.h});
            const int n = pad::pickNeighbour(rs, hl_, d);
            if (n >= 0) {
                hl_ = n;
                hlX_ = items_[std::size_t(n)].x + items_[std::size_t(n)].w / 2;
                hlY_ = items_[std::size_t(n)].y + items_[std::size_t(n)].h / 2;
            } else if ((d == 0 || d == 2) && itemKinds_[std::size_t(hl_)] == int(Session::PadItem::Icon)) {
                s.gamepadScrollPanel(hlX_, hlY_, d == 0 ? -1 : 1);
            }
        }
        // Held A: repeats after kHoldSecs (unit icons: +1 each).
        if (panelConfirm_ && hl_ >= 0 && itemKinds_[std::size_t(hl_)] == int(Session::PadItem::Icon) && now_ >= repeatAt_) {
            panelActivate(s, ui, panelConfirmButton_, SDL_KMOD_NONE);
            repeatAt_ = now_ + pad::kRepeatSecs;
        }
        if (mode_ == Mode::Panel && hl_ >= 0) motion(s, ui, hlX_, hlY_);  // hover: the item's tooltip
    } else {
        // The virtual cursor. The D-pad moves it too while no group / action sits on it (PS1-style preset).
        float dx = sx, dy = sy;
        const auto dpadFree = [&](int b) { return held(b) && !resolvePad(settings_.pad, b, held_).any(); };
        if (mag == 0) {
            const float ddx = (dpadFree(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) ? 1.0f : 0.0f) - (dpadFree(SDL_GAMEPAD_BUTTON_DPAD_LEFT) ? 1.0f : 0.0f);
            const float ddy = (dpadFree(SDL_GAMEPAD_BUTTON_DPAD_DOWN) ? 1.0f : 0.0f) - (dpadFree(SDL_GAMEPAD_BUTTON_DPAD_UP) ? 1.0f : 0.0f);
            if (ddx != 0 || ddy != 0) {
                const float m = std::hypot(ddx, ddy);
                dx = ddx / m * 0.85f;
                dy = ddy / m * 0.85f;
                stickHeld_ += dt;
            }
        }
        const float dm = std::min(1.0f, std::hypot(dx, dy));
        if (dm > 0) {
            float speed = pad::cursorSpeed(dm, stickHeld_, bf.w);
            if (actionHeld(PadAction::Precision)) speed /= 3;
            else if (s.gamepadOverObject(cx_, cy_)) speed *= 0.5f;  // slows (not snaps) over units / buildings
            const float nx = cx_ + dx / dm * speed * float(dt), ny = cy_ + dy / dm * speed * float(dt);
            const float x0 = bf.x + 1, y0 = bf.y + 1, x1 = bf.x + bf.w - 2, y1 = bf.y + bf.h - 2;
            cx_ = std::clamp(nx, x0, x1);
            cy_ = std::clamp(ny, y0, y1);
            // Pushing at the battlefield's edge scrolls (the PS1's inner box).
            float ex = 0, ey = 0;
            if (nx < x0 && dx < 0) ex = dx;
            if (nx > x1 && dx > 0) ex = dx;
            if (ny < y0 && dy < 0) ey = dy;
            if (ny > y1 && dy > 0) ey = dy;
            if (ex != 0 || ey != 0) {
                const float pk = actionHeld(PadAction::Precision) ? 0.5f : 1.0f;
                s.gamepadScroll(ex * pk, ey * pk, dt);
            }
        }
        motion(s, ui, cx_, cy_);
        // Groups held: assign.
        for (int g = 0; g < int(groupTimers_.size()); ++g)
            if (groupTimers_[std::size_t(g)].poll(now_) == pad::ButtonTimer::Hold) {
                s.touchGroup(g + 1, true);
                toast(render::trf("Group %d assigned", g + 1));
            }
    }
    // Long Start: tactical pause (any mode).
    for (int b = 0; b < int(press_.size()); ++b) {
        Press& p = press_[std::size_t(b)];
        if (held(b) && !p.consumed && p.r.key == KeyAction::PauseMenu && now_ - p.t0 >= pad::kStartHoldSecs) {
            p.consumed = true;
            s.gamepadKeyAction(KeyAction::TacticalPause);
        }
    }
    // Right stick: scroll (L3 held: twice as fast); triggers: zoom.
    if (mode_ != Mode::Ring && mode_ != Mode::Build && !s.padPingOpen()) {  // (the right stick points in the rings)
        float rx = 0, ry = 0;
        pad::shapeStick(rx_, ry_, rx, ry);
        if (rx != 0 || ry != 0) s.gamepadScroll(rx * (actionHeld(PadAction::FastScroll) ? 2.0f : 1.0f),
                                                ry * (actionHeld(PadAction::FastScroll) ? 2.0f : 1.0f), dt);
        const float z = brTriggerHeld_ ? 0.f : analog(PadAction::ZoomIn) - analog(PadAction::ZoomOut);
        if (std::abs(z) > 0.05f) s.gamepadZoom(std::exp(z * 1.6f * float(dt)));
    }
    s.setGamepadSidebar(mode_ == Mode::Panel || solidSidebar_ ? 2 : 1, mode_ == Mode::Panel);
    s.gamepadRadarFocus(mode_ == Mode::Panel && hl_ >= 0 && hl_ < int(itemKinds_.size()) &&
                         itemKinds_[std::size_t(hl_)] == int(Session::PadItem::Radar));
    (void)k;
}

void Gamepad::gameButton(Session& s, Ui& ui, int b, bool down) {
    if (s.allyOrdersOpen()) {
        press_[std::size_t(b)] = {};
        if (down && isDpad(b)) s.allyPanelDirection(dpadDir(b));
        else if (down && b == settings_.pad[PadAction::Cancel].button) s.allyPanelConfirm(false);
        else if (down && b == settings_.pad[PadAction::Confirm].button) s.allyPanelConfirm(true);
        return;
    }
    if (s.padPingOpen()) {
        if (down && isDpad(b)) s.stepPingWheel(dpadDir(b) <= 1 ? 1 : -1);
        else if (down && b == settings_.pad[PadAction::Cancel].button) s.finishPingWheel(false);
        else if (down && b == settings_.pad[PadAction::Confirm].button) s.finishPingWheel(true);
        return;
    }
    if (mode_ == Mode::Ring) {
        if (down && isDpad(b)) ringSlice_ = dpadDir(b) * 2;
        const PadChord ring = settings_.pad[PadAction::Ring];
        if (down && b == settings_.pad[PadAction::Confirm].button && s.mapPingsAvailable()) {
            mode_ = Mode::Map;
            pingStickReady_ = true;
            s.openPingWheel(ringX_, ringY_, true);
            return;
        }
        if (!down && b == ring.button) ringPick(s, ui, ringSlice_);
        else if (down && b == settings_.pad[PadAction::Cancel].button) mode_ = Mode::Map;  // B: close without a pick
        return;
    }
    if (mode_ == Mode::Panel) {
        panelButton(s, ui, b, down);
        return;
    }
    if (mode_ == Mode::Build) {
        buildRingButton(s, ui, b, down);
        return;
    }
    if (down) {
        const PadResolved r = resolvePad(settings_.pad, b, held_);
        press_[std::size_t(b)] = {r, now_, false};
        mapPress(s, ui, r, b);
    } else {
        const Press p = press_[std::size_t(b)];
        press_[std::size_t(b)] = {};
        mapRelease(s, ui, p, b);
    }
}

void Gamepad::mapPress(Session& s, Ui& ui, const PadResolved& r, int b) {
    if (r.key != KeyAction::None) {
        if (r.key == KeyAction::PauseMenu) return;  // on the release (held: tactical pause)
        if (const int g = groupOf(r.key); g > 0 && g <= int(groupTimers_.size())) {
            groupTimers_[std::size_t(g - 1)].press(now_);
            return;
        }
        s.gamepadKeyAction(r.key);
        return;
    }
    switch (r.pad) {
    case PadAction::Confirm:
        confirmDown_ = true;
        pressX_ = cx_;
        pressY_ = cy_;
        confirmTimer_.press(now_);
        if (armed_ != Armed::ForceMove)
            mouseButton(s, ui, cx_, cy_, SDL_BUTTON_LEFT, true, armed_ == Armed::ForceFire ? SDL_KMOD_LCTRL : SDL_KMOD_NONE);
        break;
    case PadAction::Cancel:
        if (armed_ != Armed::None) armed_ = Armed::None;
        else s.gamepadCancel();
        break;
    case PadAction::CursorMode:
        armed_ = Armed::None;
        s.gamepadCycleCursorMode();
        break;
    case PadAction::Panel: openPanel(s, ui); break;
    case PadAction::Ring:
        mode_ = Mode::Ring;
        ringSlice_ = -1;
        ringX_ = cx_;
        ringY_ = cy_;
        ringUnits_ = s.anyOwnUnitSelected();
        ringRally_ = !ringUnits_ && s.commandButtons().rally;
        break;
    case PadAction::BuildRing: openBuildRing(s); break;
    case PadAction::PanelToggle:
        solidSidebar_ = !solidSidebar_;
        toast(solidSidebar_ ? render::tr("Sidebar: solid") : render::tr("Sidebar: translucent"));
        break;
    case PadAction::RepeatBuild:
        toast(s.gamepadRepeatBuild() ? render::tr("Repeat build: +1") : render::tr("Nothing to repeat"));
        break;
    default: break;
    }
    (void)b;
}

void Gamepad::mapRelease(Session& s, Ui& ui, const Press& p, int b) {
    (void)b;
    if (p.r.key == KeyAction::PauseMenu) {
        if (!p.consumed) s.setPaused(true);
        return;
    }
    if (const int g = groupOf(p.r.key); g > 0 && g <= int(groupTimers_.size())) {
        const auto ev = groupTimers_[std::size_t(g - 1)].release(now_);
        if (ev == pad::ButtonTimer::Tap || ev == pad::ButtonTimer::DoubleTap) {
            s.touchGroup(g, false);
            if (g == lastGroup_ && now_ - lastGroupAt_ <= pad::kGroupAgainSecs) {  // tapped again: centre the view
                s.gamepadCentreSelection();
                lastGroup_ = -1;
            } else {
                lastGroup_ = g;
                lastGroupAt_ = now_;
            }
        }
        return;
    }
    if (p.r.pad != PadAction::Confirm || !confirmDown_) return;
    confirmDown_ = false;
    const auto ev = confirmTimer_.release(now_);
    if (armed_ == Armed::ForceMove) {
        s.gamepadForceMove(cx_, cy_);
        armed_ = Armed::None;
        return;
    }
    const SDL_Keymod mod = armed_ == Armed::ForceFire ? SDL_KMOD_LCTRL : SDL_KMOD_NONE;
    armed_ = Armed::None;
    const float k = s.gamepadUiScale();
    if (dist(cx_, cy_, pressX_, pressY_) > pad::kClickSlop * k) {  // moved while held: the selection box
        mouseButton(s, ui, cx_, cy_, SDL_BUTTON_LEFT, false, mod);
        lastTapX_ = lastTapY_ = -1e4f;
        return;
    }
    motion(s, ui, pressX_, pressY_);
    mouseButton(s, ui, pressX_, pressY_, SDL_BUTTON_LEFT, false, mod);
    if (ev == pad::ButtonTimer::DoubleTap && mod == SDL_KMOD_NONE && dist(pressX_, pressY_, lastTapX_, lastTapY_) <= 24 * k)
        s.selectVisibleUnitsOfTypeAt(pressX_, pressY_);  // every own unit of that type on screen
    lastTapX_ = pressX_;
    lastTapY_ = pressY_;
}

void Gamepad::ringPick(Session& s, Ui& ui, int slice) {
    (void)ui;
    mode_ = Mode::Map;
    if (slice < 0 || slice >= kRingSlices) return;
    if (slice == kAttackMove && ringRally_) {  // one factory selected: the next A on the ground sets its rally point
        if (s.armRally()) toast(render::tr("Rally point: press A on the ground"));
        return;
    }
    if (!ringUnits_ && slice == kForceMove && s.mapPingsAvailable()) {
        pingStickReady_ = false;
        if (s.openPingWheel(ringX_, ringY_, true) && !active()) s.finishPingWheel(true);  // air mouse
        return;
    }
    if (!ringUnits_ && !s.gamepadClassic() && (slice == kGuard || slice == kDeploy)) {
        s.gamepadKeyAction(slice == kGuard ? KeyAction::RepairBuildings : KeyAction::RepairVehicles);
        return;
    }
    if (sliceNeedsUnits(slice) && !ringUnits_) return;
    switch (slice) {
    case kGuard: s.gamepadKeyAction(KeyAction::Guard); break;
    case kScatter: s.gamepadKeyAction(KeyAction::Scatter); break;
    case kAttackMove:
        if (!s.gamepadArmAttackMove()) toast(render::tr("Attack-move is off in this game"));
        break;
    case kStop: s.gamepadKeyAction(KeyAction::Stop); break;
    case kDeploy: s.gamepadKeyAction(KeyAction::Deploy); break;
    case kForceFire: armed_ = armed_ == Armed::ForceFire ? Armed::None : Armed::ForceFire; break;
    case kForceMove: armed_ = armed_ == Armed::ForceMove ? Armed::None : Armed::ForceMove; break;
    case kRepeat: toast(s.gamepadRepeatBuild() ? render::tr("Repeat build: +1") : render::tr("Nothing to repeat")); break;
    default: break;
    }
}

// --- build ring (RB held) ---

// Only borrow unbound triggers and the ordinary zoom bindings. Custom
// face-button or menu bindings on a trigger keep their normal behaviour.
bool Gamepad::producerTrigger(int button) const {
    if (button != kPadLT && button != kPadRT) return false;
    const auto r = resolvePad(settings_.pad, button, std::span<const bool>());
    return r.key == KeyAction::None && (r.pad == PadAction::None || r.pad == PadAction::ZoomIn || r.pad == PadAction::ZoomOut) &&
           button != settings_.pad[PadAction::BuildRing].button && button != settings_.pad[PadAction::BuildRing].mod;
}

bool Gamepad::focusProducer(Session& s, int dir) {
    const auto site = s.gamepadRingFocus(brSite_.id, dir);
    if (site.id < 0) return false;
    auto items = s.gamepadRingItems(site.page, site);
    if (items.empty()) return false;
    brSite_ = site;
    brPage_ = int(site.page);
    brSub_ = 0;
    brSlice_ = -1;
    brConfirm_ = false;
    brItems_ = std::move(items);
    static const bool log = std::getenv("D2K_PAD_LOG") != nullptr;
    if (log) SDL_Log("Gamepad: producer #%d %s, %zu orders", site.id, site.label.c_str(), brItems_.size());
    return true;
}

void Gamepad::openBuildRing(Session& s) {
    mode_ = Mode::Build;
    brSub_ = 0;
    brSlice_ = -1;
    brConfirm_ = false;
    brSite_ = {};
    if (s.gamepadFieldOrders() && focusProducer(s, 0)) return;
    brPage_ = int(render::BuildRingPage::Units);  // opens on Units (owner), else the next page with something in it
    brItems_ = s.gamepadRingItems(render::BuildRingPage(brPage_));
    if (brItems_.empty()) buildRingPage(s, brPage_, 1);
    static const bool log = std::getenv("D2K_PAD_LOG") != nullptr;
    if (log)
        SDL_Log("Gamepad: build ring - units %zu, buildings %zu, special %zu, starport %zu; page %s",
                s.gamepadRingItems(render::BuildRingPage::Units).size(), s.gamepadRingItems(render::BuildRingPage::Buildings).size(),
                s.gamepadRingItems(render::BuildRingPage::Special).size(), s.gamepadRingItems(render::BuildRingPage::Starport).size(),
                kBuildPageName[brPage_]);
}

bool Gamepad::buildRingPage(Session& s, int page, int dir) {
    for (int k = 1; k <= kBuildPages; ++k) {
        const int p = ((page + dir * k) % kBuildPages + kBuildPages) % kBuildPages;
        auto items = s.gamepadRingItems(render::BuildRingPage(p));
        if (items.empty()) continue;
        if (brSite_.id >= 0) {
            brSlice_ = -1;
            brSub_ = 0;
            brConfirm_ = false;
            brSite_ = {};
        }
        if (p != brPage_) brSlice_ = -1, brSub_ = 0;
        brPage_ = p;
        brItems_ = std::move(items);
        return true;
    }
    return false;
}

const render::BuildRingItem* Gamepad::buildRingHot() const {
    const int i = brSub_ * kBuildSlots + brSlice_;
    if (brSlice_ < 0 || i < 0 || i >= int(brItems_.size())) return nullptr;
    return &brItems_[std::size_t(i)];
}

void Gamepad::buildRingToMap(Session& s, Ui& ui) {
    const SDL_FRect bf = s.touchBattlefield();
    cx_ = bf.x + bf.w / 2;
    cy_ = bf.y + bf.h / 2;
    mode_ = Mode::Map;
    brConfirm_ = false;
    motion(s, ui, cx_, cy_);
}

void Gamepad::buildRingUpdate(Session& s, Ui& ui, float sx, float sy) {
    // The page may have emptied (the starport destroyed, the last item gone): the next page with items.
    if (brItems_.empty() && brSite_.id < 0 && !buildRingPage(s, brPage_, 1)) brSlice_ = -1;
    const int subs = std::max(1, (int(brItems_.size()) + kBuildSlots - 1) / kBuildSlots);
    brSub_ = std::clamp(brSub_, 0, subs - 1);
    const int n = std::min(kBuildSlots, int(brItems_.size()) - brSub_ * kBuildSlots);
    if (brSlice_ >= n) brSlice_ = n - 1;
    // Point with either stick (the one pushed further); the slot stays when the stick is let go.
    float rx = 0, ry = 0;
    pad::shapeStick(rx_, ry_, rx, ry);
    const bool right = std::hypot(rx, ry) >= std::hypot(sx, sy);
    if (n > 0)
        if (const int sl = pad::ringSlice(right ? rx : sx, right ? ry : sy, n); sl >= 0) brSlice_ = sl;
    // Held A: +1 again after kHoldSecs, then every kRepeatSecs (units and starport picks, like the panel).
    const render::BuildRingItem* it = buildRingHot();
    if (brConfirm_ && it && now_ >= brRepeatAt_ &&
        (it->kind == render::BuildRingItem::Unit || it->kind == render::BuildRingItem::Port)) {
        s.gamepadRingClick(*it, SDL_BUTTON_LEFT, SDL_KMOD_NONE);
        brRepeatAt_ = now_ + pad::kRepeatSecs;
        if (s.gamepadPlacing()) buildRingToMap(s, ui);
    }
}

void Gamepad::buildRingButton(Session& s, Ui& ui, int b, bool down) {
    const PadChord ringChord = settings_.pad[PadAction::BuildRing];
    if (b == ringChord.button) {
        if (down) return;
        // Released: a ready building pointed at starts its placement (as A on it), else the ring just closes.
        mode_ = Mode::Map;
        brConfirm_ = false;
        if (const render::BuildRingItem* it = buildRingHot(); it && it->kind == render::BuildRingItem::Building &&
                                                               s.gamepadRingBeginPlacement(*it))
            buildRingToMap(s, ui);
        return;
    }
    if (s.gamepadFieldOrders() && producerTrigger(b)) {
        if (down) {
            brTriggerHeld_ = true;
            focusProducer(s, b == kPadLT ? -1 : 1);
        }
        return;
    }
    if (isDpad(b)) {
        if (!down) return;
        const int d = dpadDir(b);
        if (d == 0 || d == 2) {  // up / down: the previous / next page
            buildRingPage(s, brPage_, d == 2 ? 1 : -1);
        } else {  // left / right: the page's previous / next 8
            const int subs = std::max(1, (int(brItems_.size()) + kBuildSlots - 1) / kBuildSlots);
            const int next = std::clamp(brSub_ + (d == 1 ? 1 : -1), 0, subs - 1);
            if (next != brSub_) brSub_ = next, brSlice_ = -1;
        }
        return;
    }
    const PadResolved r = resolvePad(settings_.pad, b, std::span<const bool>());
    if (r.key == KeyAction::PauseMenu) {  // Start: the ring closes, the in-game menu opens (on the release, as in the panel)
        if (!down) {
            mode_ = Mode::Map;
            brConfirm_ = false;
            s.setPaused(true);
        }
        return;
    }
    const render::BuildRingItem* it = buildRingHot();
    const bool ext = settings_.extendedQueue();
    switch (r.pad) {
    case PadAction::Confirm:
        if (!down) {
            brConfirm_ = false;
            return;
        }
        if (!it) return;
        s.gamepadRingClick(*it, SDL_BUTTON_LEFT, SDL_KMOD_NONE);  // the panel's A: a left click on the item
        brConfirm_ = true;
        brRepeatAt_ = now_ + pad::kHoldSecs;
        if (s.gamepadPlacing()) buildRingToMap(s, ui);  // a ready building / a palace weapon's target
        break;
    case PadAction::CursorMode:  // the panel's X: one fewer (Extended: Ctrl + right click) / hold, again = cancel
        if (down && it) s.gamepadRingClick(*it, SDL_BUTTON_RIGHT, ext ? SDL_KMOD_LCTRL : SDL_KMOD_NONE);
        break;
    case PadAction::Panel:  // Y: the starport's PURCHASE; Units (Extended queue): build forever (the panel's RB + A)
        if (!down) break;
        if (brPage_ == int(render::BuildRingPage::Starport)) {
            if (!s.gamepadRingPurchase()) toast(render::tr("Nothing picked"));
        } else if (ext && it && it->kind == render::BuildRingItem::Unit) {
            s.gamepadRingClick(*it, SDL_BUTTON_RIGHT, SDL_KMOD_NONE);
        }
        break;
    case PadAction::RepeatBuild:  // R3 in a specific bay, repeat the last order on the battlefield
        if (down && brSite_.id >= 0 && !brItems_.empty()) s.gamepadSetPrimary(brSite_, it ? it->type : brItems_.front().type);
        break;
    case PadAction::Cancel:  // B: closes without a pick (production goes on)
        if (down) mode_ = Mode::Map, brConfirm_ = false;
        break;
    default: break;
    }
}

void Gamepad::drawBuildRing(Session& s, Ui& ui, float k, bool classic) {
    SDL_Renderer* r = ui.renderer();
    const SDL_FRect bf = s.touchBattlefield();
    const bool field = s.gamepadFieldOrders();
    SDL_FPoint icon = s.gamepadRingIconSize();
    const float top = field ? s.gamepadRingTop() : 0.f;
    if (field) {
        const float fit = std::min({1.f, bf.w / (4.1f * icon.x), (bf.h - top - 40 * k) / (3.9f * icon.x)});
        if (fit > 0 && fit < 1.f) {
            k *= fit;
            icon.x = std::round(icon.x * fit);
            icon.y = std::round(icon.y * fit);
        }
    }
    const int n = std::max(0, std::min(kBuildSlots, int(brItems_.size()) - brSub_ * kBuildSlots));
    // Radius: 8 icons on the circle without touching (chord 2 r sin(pi / 8) >= the icon's width + a gap).
    float rad = std::round((icon.x + 10 * k) / 0.765f);
    const float hintH = std::round(18 * k);
    const float maxRad = std::max(icon.y, (bf.h - top - hintH - 40 * k) / 2 - icon.y / 2 - 6 * k);
    if (field) {
        // Leave room between the diagonal price rails and the centre
        // text without enlarging the portraits on smaller displays.
        rad = std::min(std::round(rad * 1.15f), (bf.w - icon.x) / 2 - 5 * k);
    }
    rad = std::min(rad, maxRad);
    const float cx = std::round(bf.x + bf.w / 2), cy = std::round(bf.y + (bf.h + top - hintH - 16 * k) / 2);
    if (!brItems_.empty() && brSite_.id >= 0) s.gamepadMarkProducer(brSite_);
    // Backdrop disc (as the command ring's).
    {
        const int segs = 48;
        std::vector<SDL_Vertex> v;
        std::vector<int> idx;
        const SDL_FColor c0{0, 0, 0, 0.6f}, c1{0, 0, 0, 0.3f};
        v.push_back({{cx, cy}, c0, {0, 0}});
        const float outer = rad + std::max(icon.x, icon.y) * 0.75f;
        for (int i = 0; i <= segs; ++i) {
            const float a = float(i) * 6.2831853f / segs;
            v.push_back({{cx + std::cos(a) * outer, cy + std::sin(a) * outer}, c1, {0, 0}});
        }
        for (int i = 1; i <= segs; ++i) idx.insert(idx.end(), {0, i, i + 1});
        SDL_RenderGeometry(r, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
    }
    const float pulse = 0.5f + 0.5f * std::sin(float(now_) * 6.0f);
    const int credits = s.gamepadCredits();
    const float ts = 12 * k / std::max(1.0f, ui.textHeight(1));
    for (int i = 0; i < n; ++i) {
        const render::BuildRingItem& it = brItems_[std::size_t(brSub_ * kBuildSlots + i)];
        const float a = float(i) * 6.2831853f / float(n);
        const float px = cx + std::sin(a) * (n == 1 ? 0.0f : rad), py = cy - std::cos(a) * (n == 1 ? 0.0f : rad);
        const SDL_FRect rc{std::round(px - icon.x / 2), std::round(py - icon.y / 2), std::round(icon.x), std::round(icon.y)};
        const bool hot = i == brSlice_;
        s.gamepadDrawRingIcon(rc, it, hot);
        SDL_SetRenderViewport(r, nullptr);
        SDL_SetRenderClipRect(r, nullptr);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        if (classic) {  // the original icons carry no price: a small one under the icon (red: not enough credits)
            if (it.cost > 0 && it.kind != render::BuildRingItem::Port) {
                const std::string price = "$" + std::to_string(it.cost);
                const float w = ui.textWidth(price, ts) + 6 * k, h = ui.textHeight(ts) + 2 * k;
                const SDL_FRect pb{std::round(rc.x + rc.w / 2 - w / 2), rc.y + rc.h + k, std::round(w), std::round(h)};
                ui.fill(pb, Colour{0, 0, 0, 190});
                ui.text(price, pb.x + pb.w / 2, pb.y + k, credits < it.cost ? theme::kBad : Colour{255, 255, 120, 255}, ts, Align::Centre);
            }
        }
        if (hot) {
            if (classic) {  // the PS1's pulsing double rectangle (as the panel highlight)
                const float t = std::max(1.0f, std::round(k));
                const Uint8 g = Uint8(180 + 75 * pulse);
                ui.outline({rc.x - t, rc.y - t, rc.w + 2 * t, rc.h + 2 * t}, Colour{255, 255, g, 255}, t);
                ui.outline({rc.x - 3 * t, rc.y - 3 * t, rc.w + 6 * t, rc.h + 6 * t}, Colour{255, 255, g, Uint8(120 + 100 * pulse)}, t);
            } else {
                const float t = std::max(2.0f, std::round(1.5f * k));
                ui.outline({rc.x - t, rc.y - t, rc.w + 2 * t, rc.h + 2 * t}, Colour{240, 180, 84, 255}, t);
                ui.outline({rc.x - 2 * t, rc.y - 2 * t, rc.w + 4 * t, rc.h + 4 * t}, Colour{255, 214, 140, Uint8(60 + 120 * pulse)},
                           std::max(1.0f, t / 2));
            }
        }
    }
    if (brSlice_ >= 0 && n > 1) {  // a pointer from the centre towards the slot
        const float a = float(brSlice_) * 6.2831853f / float(n);
        SDL_SetRenderDrawColor(r, 240, 180, 84, 220);
        for (int d = -1; d <= 1; ++d)
            SDL_RenderLine(r, cx + d, cy, cx + std::sin(a) * rad * 0.35f + d, cy - std::cos(a) * rad * 0.35f);
    }
    // The centre: the page (and which 8 of how many), the pointed item's name and price.
    {
        float tsTitle = 14 * k / std::max(1.0f, ui.textHeight(1));
        const int subs = std::max(1, (int(brItems_.size()) + kBuildSlots - 1) / kBuildSlots);
        std::string title = brItems_.empty() ? std::string(render::tr("NOTHING TO BUILD")) : std::string(render::tr(kBuildPageName[brPage_]));
        std::string shared;
        if (!brItems_.empty() && brSite_.id >= 0) {
            const auto& item = buildRingHot() ? *buildRingHot() : brItems_.front();
            title = s.gamepadProducerTitle(brSite_, item.type, shared);
        }
        if (subs > 1) title += "  " + std::to_string(brSub_ + 1) + "/" + std::to_string(subs);
        std::string name, price;
        bool poor = false;
        if (const render::BuildRingItem* it = buildRingHot()) {
            name = s.gamepadRingName(*it);
            price = s.gamepadRingCost(*it);
            poor = it->cost > credits && it->kind != render::BuildRingItem::Upgrade;
        }
        if (field && brPage_ == int(render::BuildRingPage::Starport)) {
            const auto cart = s.gamepadStarportStatus();
            if (!cart.empty()) title = cart;
        }
        // A long producer name plus a page number can be wider than
        // the centre. Fit the two lines independently between the icons.
        float tsName = ts, tsMode = ts * .89f;
        const float lh2 = ui.textHeight(ts);
        float labelW = std::max(60 * k, rad * 2 - icon.x - 8 * k);
        if (field) {
            const float height = ui.textHeight(tsTitle) + 10 * k + (shared.empty() ? 0 : ui.textHeight(tsMode) + 2 * k)
                                 + (name.empty() ? 0 : lh2 + 2 * k) + (price.empty() ? 0 : lh2 + 2 * k);
            labelW = pad::ringLabelWidth(n, rad, icon.x, icon.y, height, 4 * k + 1);
            const float available = std::max(40 * k, labelW - 16 * k);
            auto fit = [&](const std::string& value, float scale) {
                const auto w = ui.textWidth(value, scale);
                return w > available ? scale * available / w : scale;
            };
            tsTitle = fit(title, tsTitle);
            tsName = fit(name, ts);
            if (!shared.empty()) tsMode = fit(shared, tsMode);
        }
        const float lh = ui.textHeight(tsTitle);
        const float modeH = shared.empty() ? 0.f : ui.textHeight(tsMode) + 2 * k;
        float w = ui.textWidth(title, tsTitle);
        if (!shared.empty()) w = std::max(w, ui.textWidth(shared, tsMode));
        if (!name.empty()) w = std::max(w, ui.textWidth(name, tsName));
        const float priceW = ui.textWidth(price, ts);
        const float priceSpace = std::max(40 * k, labelW - 16 * k);
        const float tsPrice = priceW > priceSpace ? ts * priceSpace / priceW : ts;
        if (!price.empty()) w = std::max(w, std::min(priceSpace, priceW));
        const float boxW = std::min(w + 16 * k, labelW);
        const float boxH = lh + modeH + (name.empty() ? 0 : lh2 + 2 * k) + (price.empty() ? 0 : lh2 + 2 * k) + 10 * k;
        const float boxY = n == 1 && field ? cy + icon.y / 2 + 8 * k : cy - boxH / 2;
        const SDL_FRect box{std::round(cx - boxW / 2), std::round(boxY), std::round(boxW), std::round(boxH)};
        if (n != 1 || field) {
            if (classic) {
                ui.fill(box, Colour{20, 16, 10, 220});
                ui.outline(box, Colour{150, 120, 60, 255}, std::max(1.0f, std::round(k)));
            } else {
                ui.fill(box, Colour{30, 20, 13, 225});
                ui.outline(box, theme::kEdge, std::max(1.0f, std::round(k)));
            }
            float y = box.y + 5 * k;
            ui.text(title, cx, y, theme::kTitle, tsTitle, Align::Centre);
            y += lh + 2 * k;
            if (!shared.empty()) {
                ui.text(shared, cx, y, theme::kAccent, tsMode, Align::Centre);
                y += modeH;
            }
            if (!name.empty()) {
                ui.text(name, cx, y, theme::kText, tsName, Align::Centre);
                y += lh2 + 2 * k;
            }
            if (!price.empty()) ui.text(price, cx, y, poor ? theme::kBad : theme::kAccent, tsPrice, Align::Centre);
        } else {  // one item: its icon sits in the centre, the text above it
            ui.text(title, cx, cy - icon.y / 2 - lh - 6 * k, theme::kTitle, tsTitle, Align::Centre);
        }
    }
    // Hints along the battlefield's bottom.
    const PadMap& m = settings_.pad;
    const bool ext = settings_.extendedQueue();
    const bool port = brPage_ == int(render::BuildRingPage::Starport);
    const bool buildings = brPage_ == int(render::BuildRingPage::Buildings);
    const bool special = brPage_ == int(render::BuildRingPage::Special);
    struct H {
        int button, mod;
        std::string text;
    };
    std::vector<H> hs;
    auto add = [&](int button, const char* text) { hs.push_back(H{button, kPadNone, std::string(render::tr(text))}); };
    if (brItems_.empty()) hs.clear();
    else add(m[PadAction::Confirm].button, port ? "Pick" : buildings ? "Build" : special ? "Upgrade / launch" : ext ? "Build +1 (hold: more)" : "Build / resume");
    if (!brItems_.empty()) add(m[PadAction::CursorMode].button, port ? "Unpick" : buildings || special || !ext ? "Hold / cancel" : "One fewer");
    if (brItems_.empty()) {
    } else if (port) add(m[PadAction::Panel].button, "Purchase");
    else if (ext && brPage_ == int(render::BuildRingPage::Units)) add(m[PadAction::Panel].button, "Build forever");
    if (!brItems_.empty() && s.gamepadCanSetPrimary(brSite_, buildRingHot() ? buildRingHot()->type : brItems_.front().type))
        add(m[PadAction::RepeatBuild].button, "Make primary");
    if (s.gamepadFieldOrders()) {
        if (producerTrigger(kPadLT)) add(kPadLT, "Previous producer");
        if (producerTrigger(kPadRT)) add(kPadRT, "Next producer");
    }
    if (!brItems_.empty() || brSite_.id >= 0) add(SDL_GAMEPAD_BUTTON_DPAD_DOWN, "Page");
    if (brItems_.size() > std::size_t(kBuildSlots)) add(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, "More");
    add(m[PadAction::BuildRing].button, buildings ? "Release: close / place" : "Release: close");
    auto widthAt = [&](float h) {
        float w = 0;
        const float t = h * 0.62f / std::max(1.0f, ui.textHeight(1));
        for (const H& e : hs)
            if (e.button != kPadNone) w += padGlyphWidth(ui, e.button, type(), h) + h * 0.25f + ui.textWidth(e.text, t) + h * 0.7f;
        return w;
    };
    float h = hintH;
    const float avail = bf.w - 20 * k;
    if (const float w = widthAt(h); w > avail && w > 0) h = std::max(8.0f, std::floor(h * avail / w));
    float x = bf.x + 10 * k;
    const float y = bf.y + bf.h - h - 8 * k;
    ui.fill({bf.x, y - 5 * k, bf.w, h + 10 * k}, Colour{0, 0, 0, 150});
    for (const H& e : hs) drawHint(ui, x, y, h, e.button, e.mod, e.text);
}

// --- panel mode ---

void Gamepad::openPanel(Session& s, Ui& ui) {
    (void)ui;
    armed_ = Armed::None;
    if (s.attackMoveArmed()) s.gamepadKeyAction(KeyAction::AttackMove);  // (toggles it off)
    mode_ = Mode::Panel;
    panelDir_.reset();
    panelConfirm_ = false;
}

void Gamepad::closePanel(Session& s, Ui& ui) {
    mode_ = Mode::Map;
    panelConfirm_ = false;
    if (cx_ >= 0) motion(s, ui, cx_, cy_);
}

void Gamepad::panelActivate(Session& s, Ui& ui, int mb, SDL_Keymod mod) {
    if (hl_ < 0 || hl_ >= int(items_.size())) return;
    click(s, ui, hlX_, hlY_, mb, mod);
    if (s.gamepadPlacing()) {  // a ready building / a click mode: back to the map with it on the cursor
        const SDL_FRect bf = s.touchBattlefield();
        cx_ = bf.x + bf.w / 2;
        cy_ = bf.y + bf.h / 2;
        closePanel(s, ui);
    }
}

void Gamepad::panelButton(Session& s, Ui& ui, int b, bool down) {
    const bool radar = hl_ >= 0 && hl_ < int(itemKinds_.size()) && itemKinds_[std::size_t(hl_)] == int(Session::PadItem::Radar)
                       && s.zoomableRadar();
    if (isDpad(b)) {
        if (!down || hl_ < 0) return;
        std::vector<pad::Rect> rs;
        for (const auto& r : items_) rs.push_back({r.x, r.y, r.w, r.h});
        const int d = dpadDir(b);
        const int n = pad::pickNeighbour(rs, hl_, d);
        if (n >= 0) {
            hl_ = n;
            hlX_ = items_[std::size_t(n)].x + items_[std::size_t(n)].w / 2;
            hlY_ = items_[std::size_t(n)].y + items_[std::size_t(n)].h / 2;
        } else if ((d == 0 || d == 2) && itemKinds_[std::size_t(hl_)] == int(Session::PadItem::Icon)) {
            s.gamepadScrollPanel(hlX_, hlY_, d == 0 ? -1 : 1);
        }
        return;
    }
    if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
        const bool next = b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
        if (radar) {
            if (down) s.gamepadRadarZoom(next);
            if (next) rbUsed_ = true;
            return;
        }
        if (next && down) {
            rbUsed_ = false;
            return;
        }
        if (next && rbUsed_) return;  // RB was the modifier of RB + A
        if (!next && !down) return;
        if (s.gamepadClassic()) {  // the original sidebar: LB / RB = the building / unit strip
            const int strip = next ? 1 : 0;
            for (int i = 0; i < int(items_.size()); ++i)
                if (itemKinds_[std::size_t(i)] == int(Session::PadItem::Icon) && itemStrips_[std::size_t(i)] == strip) {
                    hl_ = i;
                    hlX_ = items_[std::size_t(i)].x + items_[std::size_t(i)].w / 2;
                    hlY_ = items_[std::size_t(i)].y + items_[std::size_t(i)].h / 2;
                    break;
                }
            return;
        }
        s.gamepadSwitchTab(next ? 1 : -1);
        hlX_ = hlY_ = -1;  // the new tab's first icon
        return;
    }
    // The face buttons as bound (plain bindings: LB / RB are the tab keys here).
    const PadResolved r = resolvePad(settings_.pad, b, std::span<const bool>());
    if (r.key == KeyAction::PauseMenu) {
        if (!down) s.setPaused(true);
        return;
    }
    switch (r.pad) {
    case PadAction::Confirm:
        if (!down) {
            panelConfirm_ = false;
            return;
        }
        if (radar) {
            s.gamepadRadarConfirm();
            return;
        }
        panelConfirmButton_ = held(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
        if (panelConfirmButton_ == SDL_BUTTON_RIGHT) rbUsed_ = true;
        panelConfirm_ = panelConfirmButton_ == SDL_BUTTON_LEFT;
        repeatAt_ = now_ + pad::kHoldSecs;
        panelActivate(s, ui, panelConfirmButton_, SDL_KMOD_NONE);
        break;
    case PadAction::CursorMode:
        if (down) panelActivate(s, ui, SDL_BUTTON_RIGHT, settings_.extendedQueue() ? SDL_KMOD_LCTRL : SDL_KMOD_NONE);
        break;
    case PadAction::Cancel:
    case PadAction::Panel:
        if (down) closePanel(s, ui);
        break;
    default: break;
    }
}

// --- menus ---

void Gamepad::updateMenu(Ui& ui, Session* s, double dt) {
    now_ += dt;
    if (s) s->setGamepadInput(false);
    if (mode_ != Mode::Map) mode_ = Mode::Map;
    confirmDown_ = panelConfirm_ = false;
    cursorShown_ = menuCursor_;
    // Descriptions follow the focus and show while the top face button (Y / Triangle) is held (Ui::setPadDescriptions).
    ui.setPadDescriptions(active(), active() && SDL_GetGamepadButton(pad_, SDL_GAMEPAD_BUTTON_NORTH), type(),
                          !active() || SDL_GamepadHasButton(pad_, SDL_GAMEPAD_BUTTON_NORTH));
    if (!active()) {
        pending_.clear();
        menuCursor_ = cursorShown_ = false;
        return;
    }
    int ow = 0, oh = 0;
    currentRenderOutputSize(ui.renderer(), &ow, &oh);
    if (cx_ < 0 || cx_ > ow || cy_ > oh) cx_ = ow / 2.0f, cy_ = oh / 2.0f;
    auto mouseEv = [&](int type, int b) {
        SDL_Event e{};
        e.type = Uint32(type);
        if (type == SDL_EVENT_MOUSE_MOTION) {
            e.motion.which = kPadMouseId;
            e.motion.x = cx_;
            e.motion.y = cy_;
        } else {
            e.button.which = kPadMouseId;
            e.button.button = Uint8(b);
            e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            e.button.clicks = 1;
            e.button.x = cx_;
            e.button.y = cy_;
        }
        ui.handleEvent(e);
        if (s) s->handleEvent(e);
    };
    std::vector<std::pair<int, bool>> events;
    events.swap(pending_);
    for (const auto& [b, down] : events) {
        if (isDpad(b)) continue;  // (menuDir_ below: press + repeat)
        if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
            if (down) key(ui, s, SDLK_PAGEUP, SDL_SCANCODE_PAGEUP);
            continue;
        }
        if (b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
            if (down) key(ui, s, SDLK_PAGEDOWN, SDL_SCANCODE_PAGEDOWN);
            continue;
        }
        const PadResolved r = resolvePad(settings_.pad, b, std::span<const bool>());
        if (r.pad == PadAction::Confirm) {
            if (down && menuCursor_) {
                mouseEv(SDL_EVENT_MOUSE_MOTION, 0);
                mouseEv(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT);
                menuConfirmDown_ = true;
            } else if (down) {
                key(ui, s, SDLK_RETURN, SDL_SCANCODE_RETURN);
            } else if (menuConfirmDown_) {
                mouseEv(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT);
                menuConfirmDown_ = false;
            }
        } else if (down && (r.pad == PadAction::Cancel || r.key == KeyAction::PauseMenu)) {
            key(ui, s, SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
        }
    }
    // D-pad: the focus keys (press, then repeat while held).
    const float dx = (held(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) ? 1.0f : 0.0f) - (held(SDL_GAMEPAD_BUTTON_DPAD_LEFT) ? 1.0f : 0.0f);
    const float dy = (held(SDL_GAMEPAD_BUTTON_DPAD_DOWN) ? 1.0f : 0.0f) - (held(SDL_GAMEPAD_BUTTON_DPAD_UP) ? 1.0f : 0.0f);
    if (const int d = menuDir_.update(dx, dy, now_); d >= 0) {
        menuCursor_ = false;
        static const SDL_Keycode keys[4] = {SDLK_UP, SDLK_RIGHT, SDLK_DOWN, SDLK_LEFT};
        static const SDL_Scancode scs[4] = {SDL_SCANCODE_UP, SDL_SCANCODE_RIGHT, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT};
        key(ui, s, keys[d], scs[d]);
    }
    // Left stick: the virtual cursor over the whole window.
    float sx = 0, sy = 0;
    pad::shapeStick(lx_, ly_, sx, sy);
    const float mag = std::min(1.0f, std::hypot(sx, sy));
    stickHeld_ = mag > 0 ? stickHeld_ + dt : 0;
    if (mag > 0) {
        const float speed = pad::cursorSpeed(mag, stickHeld_, float(ow)) * (actionHeld(PadAction::Precision) ? 0.34f : 1.0f);
        cx_ = std::clamp(cx_ + sx / mag * speed * float(dt), 0.0f, float(ow - 1));
        cy_ = std::clamp(cy_ + sy / mag * speed * float(dt), 0.0f, float(oh - 1));
        menuCursor_ = true;
    }
    if (menuCursor_) mouseEv(SDL_EVENT_MOUSE_MOTION, 0);
    // Right stick: the list under the cursor scrolls (as the wheel).
    float rx = 0, ry = 0;
    pad::shapeStick(rx_, ry_, rx, ry);
    if (std::abs(ry) > 0.3f) {
        double& acc = wheelAcc_;
        acc += double(-ry) * dt * 8.0;
        if (std::abs(acc) >= 1.0) {
            mouseEv(SDL_EVENT_MOUSE_MOTION, 0);  // (the Ui scrolls the list under its pointer)
            SDL_Event e{};
            e.type = SDL_EVENT_MOUSE_WHEEL;
            e.wheel.which = kPadMouseId;
            e.wheel.y = float(acc > 0 ? 1 : -1);
            e.wheel.mouse_x = cx_;
            e.wheel.mouse_y = cy_;
            ui.handleEvent(e);
            acc -= acc > 0 ? 1.0 : -1.0;
        }
    }
    cursorShown_ = menuCursor_;
}

// --- drawing ---

std::string Gamepad::glyphLabel(int button) const { return padGlyphName(button, type()); }

void Gamepad::drawHint(Ui& ui, float& x, float y, float h, int button, int modButton, const std::string& text) {
    if (button == kPadNone) return;
    const SDL_GamepadType t = type();
    if (modButton != kPadNone) {
        const float w = padGlyphWidth(ui, modButton, t, h);
        drawPadGlyph(ui, modButton, t, x + w / 2, y + h / 2, h);
        x += w + h * 0.1f;
        ui.text("+", x, y + h / 2 - ui.textHeight(h * 0.6f / ui.textHeight(1)) / 2, theme::kText, h * 0.6f / ui.textHeight(1));
        x += ui.textWidth("+", h * 0.6f / ui.textHeight(1)) + h * 0.1f;
    }
    const float w = padGlyphWidth(ui, button, t, h);
    drawPadGlyph(ui, button, t, x + w / 2, y + h / 2, h);
    x += w + h * 0.25f;
    const float ts = h * 0.62f / std::max(1.0f, ui.textHeight(1));
    x += ui.text(text, x, y + h / 2 - ui.textHeight(ts) / 2, theme::kText, ts);
    x += h * 0.7f;
}

void Gamepad::drawGame(Session& s, Ui& ui) {
    if (s.allyOrdersOpen() || (!active() && !airRing_)) return;
    SDL_Renderer* r = ui.renderer();
    SDL_SetRenderViewport(r, nullptr);
    SDL_SetRenderClipRect(r, nullptr);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const bool classic = s.gamepadClassic();
    Ui::ModernScope modern(ui, !classic);
    float k = s.gamepadUiScale();
    if (tvMode(SDL_GetRenderWindow(r))) k *= 1.3f;
    const float pulse = 0.5f + 0.5f * std::sin(float(now_) * 6.0f);
    const SDL_FRect bf = s.touchBattlefield();
    const float hintH = std::round(18 * k);
    if (mode_ == Mode::Panel && hl_ >= 0 && hl_ < int(items_.size())) {
        const SDL_FRect it = items_[std::size_t(hl_)];
        if (classic) {  // the PS1's pulsing double rectangle
            const float t = std::max(1.0f, std::round(k));
            const Uint8 g = Uint8(180 + 75 * pulse);
            ui.outline({it.x - t, it.y - t, it.w + 2 * t, it.h + 2 * t}, Colour{255, 255, g, 255}, t);
            ui.outline({it.x - 3 * t, it.y - 3 * t, it.w + 6 * t, it.h + 6 * t}, Colour{255, 255, g, Uint8(120 + 100 * pulse)}, t);
        } else {
            const float t = std::max(2.0f, std::round(1.5f * k));
            ui.outline({it.x - t, it.y - t, it.w + 2 * t, it.h + 2 * t}, Colour{240, 180, 84, 255}, t);
            ui.outline({it.x - 2 * t, it.y - 2 * t, it.w + 4 * t, it.h + 4 * t}, Colour{255, 214, 140, Uint8(60 + 120 * pulse)}, std::max(1.0f, t / 2));
        }
        // Hints along the battlefield's bottom (smaller when they would not fit).
        const PadMap& m = settings_.pad;
        const bool ext = settings_.extendedQueue();
        struct H {
            int button, mod;
            std::string text;
        };
        std::vector<H> hs;
        auto add = [&](int button, int mod, const char* text) { hs.push_back(H{button, mod, std::string(render::tr(text))}); };
        if (itemKinds_[std::size_t(hl_)] == int(Session::PadItem::Radar) && s.zoomableRadar()) {
            add(m[PadAction::Confirm].button, kPadNone, "Centre camera");
            add(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, kPadNone, "Zoom out");
            add(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, kPadNone, "Zoom in");
        } else {
            add(m[PadAction::Confirm].button, kPadNone, ext ? "Build +1 (hold: more)" : "Build / resume");
            add(m[PadAction::CursorMode].button, kPadNone, ext ? "One fewer" : "Hold / cancel");
            if (ext) add(m[PadAction::Confirm].button, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "Build forever");
            add(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, kPadNone, classic ? "Buildings" : "Tab");
            add(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, kPadNone, classic ? "Units" : "Tab");
        }
        add(m[PadAction::Cancel].button, kPadNone, "Close");
        auto widthAt = [&](float h) {
            float w = 0;
            const float ts = h * 0.62f / std::max(1.0f, ui.textHeight(1));
            for (const H& e : hs) {
                if (e.button == kPadNone) continue;
                if (e.mod != kPadNone) w += padGlyphWidth(ui, e.mod, type(), h) + h * 0.2f + ui.textWidth("+", h * 0.6f / ui.textHeight(1));
                w += padGlyphWidth(ui, e.button, type(), h) + h * 0.25f + ui.textWidth(e.text, ts) + h * 0.7f;
            }
            return w;
        };
        float h = hintH;
        const float avail = bf.w - 20 * k;
        if (const float w = widthAt(h); w > avail && w > 0) h = std::max(8.0f, std::floor(h * avail / w));
        float x = bf.x + 10 * k;
        const float y = bf.y + bf.h - h - 8 * k;
        ui.fill({bf.x, y - 5 * k, bf.w, h + 10 * k}, Colour{0, 0, 0, 150});
        for (const H& e : hs) drawHint(ui, x, y, h, e.button, e.mod, e.text);
    }
    if (mode_ == Mode::Build) drawBuildRing(s, ui, k, classic);
    if (mode_ == Mode::Ring) {
        const float rad = std::round(92 * k);
        const float cx = std::clamp(ringX_, bf.x + rad + 60 * k, bf.x + bf.w - rad - 60 * k);
        const float cy = std::clamp(ringY_, bf.y + rad + 20 * k, bf.y + bf.h - rad - 20 * k);
        // Backdrop disc.
        {
            const int n = 32;
            std::vector<SDL_Vertex> v;
            std::vector<int> idx;
            const SDL_FColor c0{0, 0, 0, 0.55f}, c1{0, 0, 0, 0.25f};
            v.push_back({{cx, cy}, c0, {0, 0}});
            for (int i = 0; i <= n; ++i) {
                const float a = float(i) * 6.2831853f / n;
                v.push_back({{cx + std::cos(a) * rad * 1.35f, cy + std::sin(a) * rad * 1.35f}, c1, {0, 0}});
            }
            for (int i = 1; i <= n; ++i) idx.insert(idx.end(), {0, i, i + 1});
            SDL_RenderGeometry(r, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
        }
        const float ts = 13 * k / std::max(1.0f, ui.textHeight(1));
        for (int i = 0; i < kRingSlices; ++i) {
            const float a = float(i) * 6.2831853f / kRingSlices;
            const float px = cx + std::sin(a) * rad, py = cy - std::cos(a) * rad;
            const bool rallySlice = i == kAttackMove && ringRally_;
            const bool repair = !ringUnits_ && !classic && (i == kGuard || i == kDeploy);
            const bool ping = i == kForceMove && !ringUnits_ && s.mapPingsAvailable();
            const std::string label = render::tr(ping ? (s.humanPingsAvailable() ? "Map ping" : "Ally orders") : repair ? (i == kGuard ? "Repair all buildings" : "Repair all vehicles")
                                                       : rallySlice ? "Rally point" : kSliceLabel[i]);
            const float w = ui.textWidth(label, ts) + 16 * k, h = ui.textHeight(ts) + 10 * k;
            const SDL_FRect box{std::round(px - w / 2), std::round(py - h / 2), std::round(w), std::round(h)};
            const bool on = i == ringSlice_;
            const bool usable = !sliceNeedsUnits(i) || ringUnits_ || rallySlice || repair || ping;
            const bool armedNow = (i == kForceFire && armed_ == Armed::ForceFire) || (i == kForceMove && armed_ == Armed::ForceMove);
            if (classic) {
                ui.fill(box, on ? Colour{90, 70, 20, 235} : Colour{20, 16, 10, 220});
                ui.outline(box, on ? Colour{255, 240, 120, 255} : Colour{150, 120, 60, 255}, std::max(1.0f, std::round(k)));
            } else {
                ui.fill(box, on ? Colour{120, 80, 30, 240} : Colour{30, 20, 13, 225});
                ui.outline(box, on ? theme::kAccent : theme::kEdge, std::max(1.0f, std::round(k * (on ? 2.0f : 1.0f))));
            }
            const Colour tc = !usable ? theme::kDisabled : on || armedNow ? theme::kTitle : theme::kText;
            ui.text(label, box.x + box.w / 2, box.y + (box.h - ui.textHeight(ts)) / 2, tc, ts, Align::Centre);
        }
        if (ringSlice_ >= 0) {  // a pointer from the centre to the slice
            const float a = float(ringSlice_) * 6.2831853f / kRingSlices;
            SDL_SetRenderDrawColor(r, 240, 180, 84, 220);
            for (int d = -1; d <= 1; ++d)
                SDL_RenderLine(r, cx + d, cy, cx + std::sin(a) * rad * 0.6f + d, cy - std::cos(a) * rad * 0.6f);
        }
        ui.fill({cx - 3 * k, cy - 3 * k, 6 * k, 6 * k}, theme::kAccent);
        if (!ringUnits_ || s.mapPingsAvailable()) {
            const std::string note = s.mapPingsAvailable() && active()
                    ? padButtonName(settings_.pad[PadAction::Confirm].button) + "  " + render::tr(s.humanPingsAvailable() ? "Map ping" : "Ally orders")
                    : render::tr("No units selected");
            ui.text(note, cx, cy + rad * 1.35f + 4 * k, theme::kDim, ts, Align::Centre);
        }
    }
    if (mode_ == Mode::Map && (armed_ != Armed::None || s.rallyArmed()) && cx_ >= 0) {
        const std::string label = armed_ == Armed::ForceFire ? render::tr("Force fire")
                                  : armed_ == Armed::ForceMove ? render::tr("Force move")
                                                               : render::tr("Rally point");
        const float ts = 12 * k / std::max(1.0f, ui.textHeight(1));
        const float w = ui.textWidth(label, ts) + 10 * k, h = ui.textHeight(ts) + 6 * k;
        const SDL_FRect box{cx_ + 18 * k, cy_ + 18 * k, w, h};
        ui.fill(box, Colour{0, 0, 0, 170});
        ui.text(label, box.x + 5 * k, box.y + 3 * k, armed_ == Armed::ForceFire ? theme::kBad : theme::kAccent, ts);
    }
    if (!toast_.empty() && now_ < toastUntil_) {
        const float ts = 14 * k / std::max(1.0f, ui.textHeight(1));
        const float w = ui.textWidth(toast_, ts) + 24 * k, h = ui.textHeight(ts) + 12 * k;
        const bool hints = mode_ == Mode::Panel || (mode_ == Mode::Build && s.gamepadFieldOrders());
        const float y = bf.y + bf.h - h - (hints ? hintH + 22 * k : 16 * k);
        const SDL_FRect box{std::round(bf.x + bf.w / 2 - w / 2), std::round(y), std::round(w), std::round(h)};
        ui.fill(box, Colour{0, 0, 0, 175});
        ui.text(toast_, box.x + box.w / 2, box.y + 6 * k, theme::kTitle, ts, Align::Centre);
    }
}

}  // namespace d2k::platform
