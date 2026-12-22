#pragma once
// Split screen (docs/split-screen.md): two players of one skirmish in one window. Two complete Sessions, each with its
// own World, joined by the normal lockstep over the in-memory transport (net/local_pair.hpp) and driven by one clock:
// every tick is exchanged and then run on both Worlds, so an order runs in the next tick.
//
// Every call into a half (constructor, events, update, drawing, cursor) runs inside a HalfScope: the half's size as the
// logical frame, its texture as the screen and, for player 2, no keyboard modifiers.

#include "game/lockstep.hpp"
#include "game/sound_system.hpp"
#include "platform/session.hpp"
#include "platform/split_logic.hpp"
#include "platform/ui.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace d2k::render {
class TextRenderer;
class CursorRenderer;
}
namespace d2k::net {
class LoopbackNetwork;
}

namespace d2k::platform {

class Gamepad;

enum class SplitRequest { None, ShowResult, Restart, SwapPads, QuitToMenu, QuitApp };

struct SplitState {  // what both halves share; owned by SplitScreen
    SplitSeats seats;
    int menuOf = -1;      // the half whose pause menu is open
    bool menuDeep = false;  // it shows Options or a page below: the other player cannot close it
    int tacticalBy = -1;  // who started the tactical pause
    std::array<bool, 2> padLost{};
    std::array<SplitEnd, 2> end{};
    SplitRequest request = SplitRequest::None;
    bool anyPress = false;  // both games are over: somebody pressed a button or clicked
    bool bothEnded() const { return end[0] != SplitEnd::Playing && end[1] != SplitEnd::Playing; }
    game::SoundSystem sound;                 // one speech queue for the one loudspeaker
    std::array<game::SoundView, 2> view{};   // what each half shows (Session::update)
    std::array<SDL_GamepadType, 2> padType{};  // for the button symbols
    bool stopped() const { return menuOf >= 0 || padLost[0] || padLost[1]; }  // nobody plays
    bool held() const { return stopped() || tacticalBy >= 0; }                // no ticks
};

class HalfScope {
public:
    HalfScope(SDL_Renderer* r, int player, SDL_Texture* target, SDL_Point window);
    ~HalfScope();
    HalfScope(const HalfScope&) = delete;
    HalfScope& operator=(const HalfScope&) = delete;

private:
    SDL_Renderer* r_;
    SDL_Point frame_;
    SDL_Point full_{0, 0};
    SDL_Texture* screen_;
    SDL_Texture* target_;
    SDL_Keymod mods_;
    bool clearMods_;
};

class SplitScreen {
public:
    struct Env {
        SDL_Window* window;
        SDL_Renderer* renderer;
        Settings& settings;
        Audio* audio;
        SoundBank* sounds;
        render::TextRenderer* font;
        render::CursorRenderer* cursor;
        std::function<float(float, int)> cursorScale;  // App::cursorSized
        Gamepad& devices;                              // App's object: knows every connected pad
        bool live;                                     // a normal run: replay, awards
        double fixedStep = 0;                          // --record-fps
        bool padsCount = false;                        // a missing gamepad stops the game (live, or scripted gamepads)
        int frames = 0;                                // --frames (D2K_SPLIT_CHECK)
    };
    SplitScreen(const Env& env, std::array<std::unique_ptr<GameData>, 2> data, SessionConfig cfg);  // throws as Session
    ~SplitScreen();
    SplitScreen(const SplitScreen&) = delete;
    SplitScreen& operator=(const SplitScreen&) = delete;

    void handleEvent(const SDL_Event& e);  // positions already in frame pixels
    void update();                         // pads, both Sessions, the clock
    void render(bool floatTargets);        // both halves and the divider into the frame's target
    void hold();  // the keyboard focus is gone, the app is in the background: the pause menu, nothing held
    SessionResult result() const;
    SplitOutcome outcome() const;
    Session& half(int k) { return *sessions_[std::size_t(k)]; }
    const SplitState& state() const { return state_; }
    int takeClickSounds();
    // The mouse pointer at (x, y) frame pixels: false = hidden (player 1 plays with a gamepad, or nobody has a mouse).
    bool pointerAt(float x, float y, Session::CursorChoice& c);
    std::optional<int> checkResult() const { return checkResult_; }  // D2K_SPLIT_CHECK finished: the exit code

private:
    HalfScope scope(int k);
    bool layoutHalves(bool floatTargets);  // the window's size and the layout; true when something changed
    void setMinimumSize();
    void seat(int k, SDL_JoystickID id);
    void updatePads();
    void swapPads();
    void connect();  // a new lockstep pair (start, restart)
    void restart();
    void noteStart();
    bool takeSeat(SDL_JoystickID id, bool pressed);
    void noteStop();
    void updatePointer();
    void routeMouse(SDL_Event e);
    void send(int k, const SDL_Event& e);
    bool runTick(std::uint64_t nowMs);
    std::string deviceName(int k) const;
    bool playing(int k) const { return sessions_[std::size_t(k)]->endState() == game::GameEnd::None; }

    // D2K_SPLIT_CHECK=<name> (platform/split_check.cpp): once per frame after render().
    void runCheck();
    int colours(const SplitRect& r) const;
    void checkMouse(Uint32 type, float x, float y);
    void checkCentre();
    bool replayGivesTheSameGame();

    Env env_;
    game::MpStart start_;
    SplitState state_;
    SplitClock clock_;
    SplitRects rects_;
    SDL_Point window_{0, 0};  // the frame's size
    bool float_ = false;
    std::optional<SplitLayout> minFor_;  // the layout the window's minimum size was set for
    SDL_Point oldMin_{0, 0};
    std::array<std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>, 2> targets_{{{nullptr, SDL_DestroyTexture}, {nullptr, SDL_DestroyTexture}}};
    std::array<std::unique_ptr<Ui>, 2> uis_;
    std::array<std::unique_ptr<Gamepad>, 2> pads_;
    std::unique_ptr<net::LoopbackNetwork> net_;
    std::array<std::shared_ptr<NetGame>, 2> games_;
    std::array<std::unique_ptr<Session>, 2> sessions_;  // (player 2's is destroyed first)
    Uint64 last_ = 0;
    bool wasStopped_ = false;
    int mouseOf_ = -1;            // the half that has the mouse while a button is down
    SDL_MouseButtonFlags mouseHeld_ = 0;
    std::array<int, 2> orders_{};  // orders run so far, per player
    int frame_ = 0;
    std::optional<int> checkResult_;
    std::string checkError_;
    bool checkDone_ = false;  // the scenario has seen everything it wanted
    std::vector<std::array<std::uint64_t, 2>> startHashes_;   // both Worlds before the first tick of every (re)start
    std::vector<std::array<std::uint32_t, 2>> ticks_;         // both Worlds' ticks per frame (D2K_SPLIT_CHECK)
    std::array<std::vector<SDL_FPoint>, 2> centres_;  // the cameras in the first frames (D2K_SPLIT_CHECK)
};

}  // namespace d2k::platform
