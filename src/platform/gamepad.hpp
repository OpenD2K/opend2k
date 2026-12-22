#pragma once
// Gamepad and TV remote input (docs/gamepad.md; design: docs/superpowers/specs/2026-12-06-gamepad-design.md; GitHub #35,
// edemirkan). Like TouchControls, a layer that turns another device into the existing mouse paths: synthetic mouse
// events (output pixels) for Session::handleEvent / Ui::handleEvent plus a few direct Session calls. Nothing new reaches
// the simulation: every action is an order the mouse or a key already gives (no save / protocol change).
//
// Battle (map mode): a virtual cursor (the game's own cursor sprite) confined to the battlefield, left stick (accelerates,
// slower over units and buildings), pushing at the battlefield's edge scrolls; right stick scrolls; LT /
// RT zoom; A click / hold + move = box / double tap = every unit of that type on screen; B deselect / cancel; X cursor
// mode (repair / sell); Y the build panel; LB held the command ring; RB held the build ring (the sidebar's items by
// page around the cursor: A +1, X one fewer, D-pad pages; releasing RB on a ready building starts its placement);
// D-pad control groups 1-4 (tap select, tap again centre, hold assign); Start the in-game menu (held 0.6 s: tactical pause); Back the sidebar solid / translucent; R3
// repeat the last build. The buttons come from Settings::pad (platform/gamepad_bindings.hpp; presets Default /
// PS1-style).
// Build panel (panel mode): a highlight walks the sidebar's items (Enhanced panel or the classic sidebar); A = left
// click (held: repeats), X = one fewer (Extended queue: Ctrl + right click) / hold-cancel (right click), RB + A = right
// click (build forever), LB / RB = tabs (Original: the two strips), B / Y close. Placing a building closes it.
// Menus: D-pad = the arrow keys (the Ui focus), A = Enter (or a click where the virtual cursor was moved last), B /
// Start = Esc, LB / RB = Page Up / Down (tabs); the left stick moves the virtual cursor (original .uil pages, campaign
// map).
// The last device used wins: a stick beyond 25 % or a button makes the gamepad active (the OS pointer hides, the
// sidebar turns translucent); a real mouse moving > 4 px or clicking hands control back.

#include "platform/gamepad_bindings.hpp"
#include "platform/gamepad_logic.hpp"
#include "platform/split_logic.hpp"
#include "render/sidebar.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <string>
#include <vector>

namespace d2k::platform {

class Session;
class Ui;
struct Settings;

// Synthetic events from the gamepad carry this mouse / keyboard id (the App does not treat them as the real mouse).
inline constexpr SDL_MouseID kPadMouseId = 0x7AD0;
inline constexpr SDL_KeyboardID kPadKeyboardId = 0x7AD0;

class Gamepad {
public:
    explicit Gamepad(Settings& settings);
    ~Gamepad();
    Gamepad(const Gamepad&) = delete;
    Gamepad& operator=(const Gamepad&) = delete;

    // SDL gamepad events (added / removed / buttons / axes): true when it was one.
    bool handleEvent(const SDL_Event& e);
    // A real mouse moved or clicked: the gamepad stops being the active device.
    void mouseUsed();
    bool active() const { return active_ && pad_ != nullptr; }
    bool connected() const { return pad_ != nullptr; }
    SDL_GamepadType type() const;

    // Per frame, after the events (dt in seconds): battle input while the game takes input, else the menus (the pause
    // menu, the end prompt, the front end). `s` may be null in menus.
    void updateGame(Session& s, Ui& ui, double dt);
    void updateMenu(Ui& ui, Session* s, double dt);
    // Air-mouse remotes (Android TV; D2K_AIRMOUSE=1 elsewhere): a real mouse event during a game. OK (the left button)
    // held 0.5 s without moving opens the command ring (the pointer's direction picks, the release chooses); a shorter
    // press is a normal click (sent on the release), a press that moves becomes a drag at once. True = consumed.
    bool airMouseEvent(const SDL_Event& e, Session& s, Ui& ui);
    // Overlays over the game frame (panel highlight, ring, hints, toasts) - before Ui::endFrame.
    void drawGame(Session& s, Ui& ui);
    // The virtual cursor to draw (output pixels); false in panel mode / while inactive / before it was used.
    bool cursor(float& x, float& y) const;
    // Drops the game state (a game started / ended): map mode, no ring, cursor recentred.
    void reset();
    // Nothing is held any more and no event waits: a button counts again at its next press, a trigger after it was let go.
    void releaseAll();
    bool anyHeld() const;
    // TV mode in effect (Settings::tvMode; Auto: Android TV, or fullscreen wider than 1600 px with the gamepad active).
    bool tvMode(SDL_Window* win) const;

    // Split screen (docs/split-screen.md section 5): this object works for one half and one device.
    void bind(SDL_JoystickID id, int player);  // from now on only this device (0 = none): no switching; sets SDL's player index
    bool bound() const { return bound_; }
    SDL_JoystickID device() const { return padId_; }  // the active device, 0 none
    // Every connected device by id; playable = left stick, A, B, X, Y, LB, RB (not the Siri Remote).
    std::vector<PadInfo> pads() const;
    void setCapture(bool on) { mayCapture_ = on; }  // the Controls page takes its button only from the menu's own pad
    // Drops the waiting button events; true when the in-game menu button went down.
    bool takePause();
    bool takeAnyPress();  // drops them too; true when any button went down
    // Instead of updateGame for a player who only looks on: the sticks scroll, the triggers zoom, the menu button opens the menu.
    void updateCamera(Session& s, Ui& ui, double dt);

private:
    enum class Mode { Map, Panel, Ring, Build };
    enum class Armed { None, ForceFire, ForceMove };
    struct Press {
        PadResolved r;
        double t0 = 0;
        bool consumed = false;
    };

    void open(SDL_JoystickID id);
    void close();
    void activate();
    void buttonEvent(int button, bool down);
    void axisEvent(SDL_GamepadAxis axis, float v);

    // Synthetic mouse events straight to the session (+ the Ui's pointer), as TouchControls does.
    void send(Session& s, Ui& ui, const SDL_Event& e);
    void motion(Session& s, Ui& ui, float x, float y);
    void mouseButton(Session& s, Ui& ui, float x, float y, int button, bool down, SDL_Keymod mod = SDL_KMOD_NONE);
    void click(Session& s, Ui& ui, float x, float y, int button, SDL_Keymod mod = SDL_KMOD_NONE);
    void key(Ui& ui, Session* s, SDL_Keycode k, SDL_Scancode sc);

    void gameButton(Session& s, Ui& ui, int button, bool down);
    void mapPress(Session& s, Ui& ui, const PadResolved& r, int button);
    void mapRelease(Session& s, Ui& ui, const Press& p, int button);
    void panelButton(Session& s, Ui& ui, int button, bool down);
    void panelActivate(Session& s, Ui& ui, int mouseButton, SDL_Keymod mod);
    void openPanel(Session& s, Ui& ui);
    void closePanel(Session& s, Ui& ui);
    void ringPick(Session& s, Ui& ui, int slice);
    // The build ring (RB held).
    void openBuildRing(Session& s);
    bool focusProducer(Session& s, int dir);
    bool producerTrigger(int button) const;
    void buildRingButton(Session& s, Ui& ui, int button, bool down);
    void buildRingUpdate(Session& s, Ui& ui, float sx, float sy);
    void buildRingToMap(Session& s, Ui& ui);  // a placement / target mode started: back to the map with it on the cursor
    bool buildRingPage(Session& s, int page, int dir);  // the next page from `page` in dir (+1 / -1) with items
    const render::BuildRingItem* buildRingHot() const;
    void drawBuildRing(Session& s, Ui& ui, float k, bool classic);
    void toast(const std::string& text);
    bool held(int button) const { return button >= 0 && button < int(held_.size()) && held_[std::size_t(button)]; }
    bool actionHeld(PadAction a) const;
    float analog(PadAction a) const;  // 0..1: a trigger's travel, a button's 0 / 1
    std::string glyphLabel(int button) const;
    void drawHint(Ui& ui, float& x, float y, float h, int button, int modButton, const std::string& text);

    void switchTo(SDL_JoystickID id);  // another opened device was used: it becomes the active one

    Settings& settings_;
    SDL_Gamepad* pad_ = nullptr;
    SDL_JoystickID padId_ = 0;
    // Further connected devices (e.g. the Apple TV's Siri Remote next to a paired controller): kept open so the one
    // used last takes over (switchTo).
    std::vector<SDL_Gamepad*> others_;
    bool active_ = false;
    bool bound_ = false;     // bind(): this device only
    bool mayCapture_ = true;
    std::array<bool, 2> triggerWaits_{};  // releaseAll(): LT / RT must come back first
    double wheelAcc_ = 0;    // the right stick over a list: wheel steps owed
    std::array<bool, 72> held_{};
    std::array<Press, 72> press_{};
    std::vector<std::pair<int, bool>> pending_;  // button events since the last update (button code, down)
    float lx_ = 0, ly_ = 0, rx_ = 0, ry_ = 0, lt_ = 0, rt_ = 0;  // raw axes
    double now_ = 0;      // the layer's clock (s)
    double stickHeld_ = 0;  // how long the left stick has been pushed
    // Map mode
    Mode mode_ = Mode::Map;
    Armed armed_ = Armed::None;
    float cx_ = -1, cy_ = -1;  // the virtual cursor (output pixels); -1 = not placed yet
    bool cursorShown_ = false;
    float pressX_ = 0, pressY_ = 0;
    bool confirmDown_ = false, boxing_ = false;
    pad::ButtonTimer confirmTimer_;
    float lastTapX_ = -1e4f, lastTapY_ = -1e4f;
    std::array<pad::ButtonTimer, 10> groupTimers_{};
    int lastGroup_ = -1;
    double lastGroupAt_ = -1e9;
    bool solidSidebar_ = false;  // Back: the sidebar solid while the map has focus
    // Panel mode
    std::vector<SDL_FRect> items_;
    std::vector<int> itemKinds_, itemStrips_;
    int hl_ = -1;
    float hlX_ = -1, hlY_ = -1;  // the highlighted item's centre (re-found when the list changes)
    pad::DirRepeat panelDir_, menuDir_;
    double repeatAt_ = 0;
    bool panelConfirm_ = false, rbUsed_ = false;
    int panelConfirmButton_ = SDL_BUTTON_LEFT;
    // Air mouse
    bool airPending_ = false, airRing_ = false;
    float airX_ = 0, airY_ = 0;
    double airAt_ = 0;
    // Ring
    int ringSlice_ = -1;
    bool pingStickReady_ = false;  // let the command-ring flick return to centre first
    float ringX_ = 0, ringY_ = 0;
    bool ringUnits_ = true;
    bool ringRally_ = false;  // no units, one own factory selected: the Attack-move slice is Rally point
    // Build ring
    int brPage_ = 0, brSub_ = 0, brSlice_ = -1;  // page (render::BuildRingPage), 8-item sub-page, slot on it
    render::BuildRingSite brSite_;
    bool brTriggerHeld_ = false;
    std::vector<render::BuildRingItem> brItems_;  // the page's items (refreshed every frame)
    bool brConfirm_ = false;  // A held: +1 repeats
    double brRepeatAt_ = 0;
    // Menus
    bool menuCursor_ = false;  // the stick moved the cursor since the last D-pad press: A clicks there
    bool menuConfirmDown_ = false;
    // Toast
    std::string toast_;
    double toastUntil_ = 0;
};

}  // namespace d2k::platform
