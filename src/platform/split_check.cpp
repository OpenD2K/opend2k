// The scenarios of D2K_SPLIT_CHECK=<name> (ctest split_<name>, CMakeLists.txt d2k_split_check): a split screen game runs
// in a hidden window with scripted gamepads, one line at the end says how it went. Called once per frame after
// SplitScreen::render(), while the finished frame is still the render target.

#include "game/replay.hpp"
#include "net/net_session.hpp"
#include "platform/gamepad.hpp"
#include "platform/gamepad_bindings.hpp"
#include "platform/net_game.hpp"
#include "platform/split_screen.hpp"
#include "render/mem_stats.hpp"
#include "render3d/flight.hpp"
#include "render3d/gpu.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>
#include <string>
#include <string_view>

namespace d2k::platform {

// Different colours on a 64 x 64 grid over the rectangle.
int SplitScreen::colours(const SplitRect& r) const {
    const SDL_Rect area{r.x, r.y, r.w, r.h};
    SDL_Surface* s = SDL_RenderReadPixels(env_.renderer, &area);
    if (!s) return 0;
    std::set<Uint32> seen;
    for (int j = 0; j < 64; ++j)
        for (int i = 0; i < 64; ++i) {
            Uint8 cr = 0, cg = 0, cb = 0, ca = 0;
            SDL_ReadSurfacePixel(s, i * s->w / 64, j * s->h / 64, &cr, &cg, &cb, &ca);
            seen.insert(Uint32(cr) << 16 | Uint32(cg) << 8 | cb);
        }
    SDL_DestroySurface(s);
    return int(seen.size());
}

bool SplitScreen::replayGivesTheSameGame() {
    game::Replay r = games_[0]->session->replay();
    if (r.endTick != half(0).world().gameTicks() || r.orders.empty()) return false;
    r.endHash = game::worldSyncHash(half(0).world());
    const auto w = makeMpWorld(half(0).data(), r.start);
    const game::ReplayCheck c = game::verifyReplay(*w, r);
    return c.ok && c.checks > 0;
}

// A mouse event of a scenario, in frame pixels.
void SplitScreen::checkMouse(Uint32 type, float x, float y) {
    SDL_Event e{};
    e.type = type;
    if (type == SDL_EVENT_MOUSE_MOTION) e.motion.x = x, e.motion.y = y;
    else e.button.x = x, e.button.y = y, e.button.button = SDL_BUTTON_LEFT, e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    handleEvent(e);
}

// Both cameras to the middle of the map.
void SplitScreen::checkCentre() {
    const auto& w = half(0).world();
    for (int k = 0; k < 2; ++k) {
        const HalfScope s = scope(k);
        half(k).previewCamera(w.width() * 16.0f, w.height() * 16.0f, 1.0f, 0, 0);
    }
}

#define EXPECT(cond)                                    \
    do {                                                \
        if (!(cond) && checkError_.empty())             \
            checkError_ = "frame " + std::to_string(frame_) + ": " #cond; \
    } while (0)

void SplitScreen::runCheck() {
    static const std::string name = std::getenv("D2K_SPLIT_CHECK");
    if (name.starts_with("after")) return;  // (App::splitAfterCheck)
    const auto& w0 = half(0).world();
    const auto& w1 = half(1).world();
    const int last = std::max(2, env_.frames * 89 / 100);
    if (frame_ % 5000 == 0) render::mem::checkpoint("split screen");
    ticks_.resize(std::size_t(frame_) + 1);
    ticks_.back() = {w0.gameTicks(), w1.gameTicks()};
    const auto ticksAt = [&](int f) { return ticks_[std::size_t(f)][0]; };
    const auto sameWorlds = [&] { return w0.gameTicks() == w1.gameTicks() && game::worldSyncHash(w0) == game::worldSyncHash(w1); };
    if (name == "play" || name == "shared") {
        if (frame_ == last) {
            EXPECT(w0.gameTicks() == w1.gameTicks() && int(w0.gameTicks()) + 10 >= frame_);  // 1 tick per frame at 20 fps / 20 ticks
            EXPECT(game::worldSyncHash(w0) == game::worldSyncHash(w1));
            EXPECT(half(0).lockstep().syncChecks() >= 8 && half(1).lockstep().syncChecks() >= 8);
            EXPECT(orders_[0] > 0 && orders_[1] > 0);
            EXPECT(colours(rects_.half[0]) > 50 && colours(rects_.half[1]) > 50);
            EXPECT(colours(rects_.divider) == 1);
            EXPECT(replayGivesTheSameGame());
        }
    } else if (name == "input") {
        // Each device reaches only its half: pad 1 scrolls in frames 100..140, pad 2 in 200..240.
        if (frame_ == 50) checkCentre();
        if (frame_ < 256)
            for (int k = 0; k < 2; ++k) {
                centres_[std::size_t(k)].resize(256);
                centres_[std::size_t(k)][std::size_t(frame_)] = half(k).viewCentre();
            }
        const auto distance = [&](int k, int a, int b) {
            const SDL_FPoint p = centres_[std::size_t(k)][std::size_t(a)], q = centres_[std::size_t(k)][std::size_t(b)];
            return std::hypot(q.x - p.x, q.y - p.y);
        };
        if (frame_ == 150) EXPECT(distance(0, 99, 150) > 32 && distance(1, 99, 150) == 0);
        if (frame_ == 250) {
            EXPECT(distance(1, 199, 250) > 32 && distance(0, 199, 250) == 0);
            // Player 2's half does not know the keyboard.
            const SDL_Keymod before = SDL_GetModState();
            SDL_SetModState(SDL_KMOD_SHIFT);
            {
                const HalfScope s = scope(1);
                EXPECT(SDL_GetModState() == SDL_KMOD_NONE);
            }
            {
                const HalfScope s = scope(0);
                EXPECT(SDL_GetModState() == SDL_KMOD_SHIFT);
            }
            EXPECT(SDL_GetModState() == SDL_KMOD_SHIFT);
            SDL_SetModState(before);
            int n = 0;
            const bool* keys = half(1).keyboard(&n);
            EXPECT(n > SDL_SCANCODE_LSHIFT && std::none_of(keys, keys + n, [](bool b) { return b; }));
            EXPECT(half(0).keyboard(nullptr) == SDL_GetKeyboardState(nullptr));
            // The mouse: half 1 is 480 wide; over half 2 nothing moves, a drag from half 1 stays in it.
            const auto mouse = [&](Uint32 type, float x, float y) { checkMouse(type, x, y); };
            const auto at = [&](int k) { return SDL_FPoint{uis_[std::size_t(k)]->mouseX(), uis_[std::size_t(k)]->mouseY()}; };
            const SDL_FPoint second = at(1);
            mouse(SDL_EVENT_MOUSE_MOTION, 200, 120);
            EXPECT(at(0).x == 200 && at(0).y == 120);
            mouse(SDL_EVENT_MOUSE_MOTION, 700, 100);
            EXPECT(at(0).x == 200 && at(0).y == 120);
            mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 200, 120);
            mouse(SDL_EVENT_MOUSE_MOTION, 700, 100);
            EXPECT(at(0).x == 479 && at(0).y == 100);
            mouse(SDL_EVENT_MOUSE_BUTTON_UP, 700, 100);
            EXPECT(at(1).x == second.x && at(1).y == second.y);
            // Player 2's menu is open: the mouse works there, in that half's own positions.
            half(1).setPaused(true);
            EXPECT(state_.menuOf == 1);
            mouse(SDL_EVENT_MOUSE_MOTION, 700, 100);
            EXPECT(at(1).x == 220 && at(1).y == 100);
            mouse(SDL_EVENT_MOUSE_MOTION, 300, 60);
            EXPECT(at(1).x == 220 && at(0).x == 479);
            half(0).setPaused(true);
            EXPECT(state_.menuOf == 1 && !half(0).paused());
            half(1).setPaused(false);
            EXPECT(state_.menuOf == -1);
            checkDone_ = checkError_.empty();
        }
    } else if (name == "layout") {
        // Sizes, both layouts, a resized window; a selection box and an open menu meanwhile.
        const auto size = [&](int k, int w, int h) {
            float tw = 0, th = 0;
            SDL_GetTextureSize(targets_[std::size_t(k)].get(), &tw, &th);
            return int(tw) == w && int(th) == h && rects_.half[std::size_t(k)].w == w && rects_.half[std::size_t(k)].h == h;
        };
        const auto centreKept = [&](int k) {
            const SDL_FPoint c = half(k).viewCentre();
            return std::abs(c.x - float(w0.width()) * 16.0f) <= 2 && std::abs(c.y - float(w0.height()) * 16.0f) <= 2;
        };
        const auto cursorScale = [&](int k) {
            const HalfScope s = scope(k);
            return half(k).cursorAt(10, 10).scale;
        };
        const auto near = [](float a, float b) { return std::abs(a - b) < 0.002f; };
        if (frame_ == 50) checkCentre();
        if (frame_ == 60) EXPECT(near(cursorScale(0), 0.75f) && near(cursorScale(1), 0.75f));  // 480 x 540: 640 x 400 fits 0.75 times
        if (frame_ == 90) {
            checkMouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 100, 100);
            checkMouse(SDL_EVENT_MOUSE_MOTION, 200, 200);
        }
        if (frame_ == 95) EXPECT(half(0).boxSelecting() && !half(1).boxSelecting());
        if (frame_ == 100) env_.settings.splitLayout = SplitLayout::Stacked;
        if (frame_ == 102) {
            EXPECT(size(0, 960, 270) && size(1, 960, 270));
            EXPECT(centreKept(0) && centreKept(1));
            EXPECT(near(cursorScale(0), 0.675f));
        }
        if (frame_ == 110) checkMouse(SDL_EVENT_MOUSE_BUTTON_UP, 200, 200);
        if (frame_ == 112) EXPECT(!half(0).boxSelecting());
        if (frame_ == 150) half(1).setPaused(true);  // a menu is open while the window changes
        // (Vulkan: a hidden window gets no swapchain image, so the renderer's backbuffer would keep its old size, and reading
        // the new size back below would lose the device.)
        if (frame_ == 190 && render3d::gpuDeviceOf(env_.renderer) &&
            std::string_view(SDL_GetGPUDeviceDriver(render3d::gpuDeviceOf(env_.renderer))) == "vulkan") {
            SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
            SDL_ShowWindow(env_.window);
        }
        if (frame_ == 200) SDL_SetWindowSize(env_.window, 1200, 700);
        if (frame_ == 205) EXPECT(size(0, 1200, 350) && colours(rects_.half[1]) > 50 && state_.menuOf == 1);
        if (frame_ == 250) half(1).setPaused(false);
        if (frame_ == 300) env_.settings.splitLayout = SplitLayout::Side;
        if (frame_ == 305) EXPECT(size(1, 600, 700) && w0.gameTicks() == w1.gameTicks() && centreKept(1));
        if (frame_ == 310) {
            {
                const HalfScope s = scope(0);
                EXPECT(Ui::labelScaleFor(600, 700) == 1.25f);
            }
            EXPECT(Ui::labelScaleFor(600, 700) == 1.0f);  // outside a half: as ever
            checkDone_ = checkError_.empty();
        }
    } else if (name == "pause") {
        // One menu for both: pad 2's Start opens it (frames 100..103), pad 1's closes it (200..203).
        const auto key = [](SDL_Scancode sc, bool down) { const_cast<bool*>(SDL_GetKeyboardState(nullptr))[sc] = down; };
        if (frame_ < 512) {
            centres_[0].resize(512);
            centres_[0][std::size_t(frame_)] = half(0).viewCentre();
        }
        if (frame_ == 50) checkCentre();
        if (frame_ == 109) EXPECT(state_.menuOf == 1 && uis_[1]->focus() == 0);  // Resume is highlighted
        if (frame_ == 115) key(SDL_SCANCODE_RIGHT, true);  // the arrow keys work in player 2's menu, not on player 1's map
        if (frame_ == 125) {
            key(SDL_SCANCODE_RIGHT, false);
            EXPECT(centres_[0][114].x == centres_[0][125].x);
            padCapture() = {};
            padCapture().wanted = true;  // player 2 binds a button; pad 1's A (130) is not it, pad 2's X (145) is
        }
        if (frame_ == 140) EXPECT(padCapture().wanted);
        if (frame_ == 149) EXPECT(!padCapture().wanted && padCapture().got.button == SDL_GAMEPAD_BUTTON_WEST);
        if (frame_ == 160) checkMouse(SDL_EVENT_MOUSE_BUTTON_DOWN, float(rects_.half[1].x) + 5, 7);  // after pad 2's stick (110)
        if (frame_ == 162) {
            EXPECT(uis_[1]->mouseX() == 5 && uis_[1]->mouseY() == 7);
            checkMouse(SDL_EVENT_MOUSE_BUTTON_UP, float(rects_.half[1].x) + 5, 7);
        }
        if (frame_ == 150)
            EXPECT(state_.menuOf == 1 && state_.held() && !half(0).paused() && ticksAt(150) == ticksAt(110) && w1.gameTicks() == w0.gameTicks());
        if (frame_ == 250) EXPECT(state_.menuOf == -1 && ticksAt(250) >= ticksAt(150) + 40 && sameWorlds());
        if (frame_ == 260) {
            half(0).setPaused(true);
            half(1).setPaused(true);
        }
        if (frame_ == 262) {
            EXPECT(state_.menuOf == 0 && half(0).paused() && !half(1).paused());
            half(0).setPaused(false);
            key(SDL_SCANCODE_RIGHT, true);
        }
        if (frame_ == 268) {
            key(SDL_SCANCODE_RIGHT, false);
            EXPECT(centres_[0][268].x > centres_[0][262].x + 16);
        }
        // Out of the game, player 1's Start (330) still opens the menu.
        if (frame_ == 270) half(0).lockstep().surrender();
        if (frame_ == 340) {
            EXPECT(state_.end[0] == SplitEnd::Lost && state_.end[1] == SplitEnd::Playing && state_.menuOf == 0);
            checkDone_ = checkError_.empty();
        }
    } else if (name == "tactical") {
        // --tactical-pause: orders wait, player 2 ends it, the order runs on both.
        if (frame_ == 50) {
            EXPECT(w0.gameTicks() == 0 && half(0).tacticallyPaused() && half(1).tacticallyPaused());
            const int side = w1.viewSide();
            const auto& me = w1.sides()[std::size_t(side)];
            const auto& u = me.units[std::size_t(me.firstUnit)];
            half(1).world().orderMove(side, me.firstUnit, u.tileX() + 2, u.tileY() + 2);
        }
        if (frame_ == 60) EXPECT(w0.gameTicks() == 0 && w1.gameTicks() == 0 && w1.pendingOrderCount() == 1 && orders_[1] == 0);
        if (frame_ == 70) half(1).gamepadKeyAction(KeyAction::TacticalPause);
        if (frame_ == 72) {
            EXPECT(!state_.held() && w0.gameTicks() > 0 && orders_[1] == 1 && w1.pendingOrderCount() == 0 && sameWorlds());
            checkDone_ = checkError_.empty();
        }
    } else if (name == "3d") {
        if (frame_ == last) {
            const auto* a = half(0).terrain3d();
            const auto* b = half(1).terrain3d();
            EXPECT(a && b);  // (null: the game fell back to 2D, its log says why)
            EXPECT(checkError_.empty() && &a->flight() != &b->flight());
            EXPECT(colours(rects_.half[0]) > 50 && colours(rects_.half[1]) > 50 && sameWorlds());
            checkDone_ = checkError_.empty();
        }
    } else if (name == "end") {
        // Rivals without computer players: player 2 surrenders (the units take about 60 ticks to go); pad 1's A (230) opens the result page.
        // A press in the first moment after the end does not count, and a gamepad that switches off then stops nothing.
        static bool ended = false;
        if (frame_ == 100) half(1).lockstep().surrender();
        if (!std::exchange(ended, ended || state_.bothEnded()) && ended) state_.anyPress = true;
        if (frame_ == 212) {
            SDL_Event gone{};
            gone.type = SDL_EVENT_GAMEPAD_REMOVED;
            gone.gdevice.which = state_.seats.pad[1];
            handleEvent(gone);
            EXPECT(state_.seats.pad[1] == 0 && !state_.stopped());
        }
        if (frame_ == 180)
            EXPECT(state_.end[0] == SplitEnd::Won && state_.end[1] == SplitEnd::Lost && outcome() == SplitOutcome::Player1Wins);
        if (frame_ == 225) EXPECT(result() == SessionResult::None);
        if (frame_ == 235) {
            EXPECT(result() == SessionResult::QuitToMenu && state_.request == SplitRequest::ShowResult);
            checkDone_ = checkError_.empty();
        }
    } else if (name == "spectator") {
        // Player 1 is out and looks on: the camera moves, no orders, the game goes on for player 2.
        static int before = 0;
        static SDL_FPoint at{};
        if (frame_ == 100) half(0).lockstep().surrender();
        if (frame_ == 130) {
            EXPECT(state_.end[0] == SplitEnd::Lost && state_.end[1] == SplitEnd::Playing && outcome() == SplitOutcome::None);
            before = orders_[0];
        }
        if (frame_ == 140) at = half(0).viewCentre();
        if (frame_ == 215) {
            const SDL_FPoint c = half(0).viewCentre();
            EXPECT(result() == SessionResult::None && std::hypot(c.x - at.x, c.y - at.y) > 32 && orders_[0] == before);
            EXPECT(ticksAt(215) > ticksAt(130) + 50 && sameWorlds());
            checkDone_ = checkError_.empty();
        }
    } else if (name == "restart") {
        if (frame_ == 200) {
            EXPECT(orders_[0] > 0 && startHashes_.size() == 1);
            half(1).setPaused(true);
            state_.request = SplitRequest::Restart;
        }
        if (frame_ == 201) {
            EXPECT(startHashes_.size() == 2 && (startHashes_[1] == startHashes_[0]) == !half(0).start().freshSeed && startHashes_[1][0] == startHashes_[1][1]);
            EXPECT(ticksAt(201) <= 1);
        }
        if (frame_ == 400) {
            EXPECT(ticksAt(400) >= 190 && ticksAt(400) < 205 && sameWorlds() && half(0).lockstep().syncChecks() >= 1);
            EXPECT(!half(0).paused() && !half(1).paused() && orders_[0] > 0 && orders_[1] > 0);
            checkDone_ = checkError_.empty();
        }
    } else if (name == "lost") {
        // Pad 2 disappears (100) and comes back with a new id (200).
        static SDL_JoystickID firstId = 0, oldId = 0;
        if (frame_ == 90) {
            firstId = state_.seats.pad[0];
            oldId = state_.seats.pad[1];
            EXPECT(firstId != 0 && oldId > firstId);
        }
        if (frame_ == 150) EXPECT(state_.padLost[1] && !state_.padLost[0] && ticksAt(150) == ticksAt(110) && w1.gameTicks() == w0.gameTicks());
        if (frame_ == 260)
            EXPECT(!state_.held() && state_.seats.pad[1] != 0 && state_.seats.pad[1] != oldId && ticksAt(260) > ticksAt(150));
        if (frame_ == 310) {
            EXPECT(state_.seats.pad[0] == firstId && sameWorlds());
            checkDone_ = checkError_.empty();
        }
    } else if (name == "join") {
        // Player 1 on a desk: the pad disappears (10), a click goes on with the mouse, the pad joins again (100) and does
        // not take a selection box out of the mouse's hand, its button (150) takes over.
        const auto mouse = [&] { return SDL_FPoint{uis_[0]->mouseX(), uis_[0]->mouseY()}; };
        if (frame_ == 20) EXPECT(state_.seats.desk && state_.padLost[0] && !state_.padLost[1] && ticksAt(20) == ticksAt(12));
        if (frame_ == 30) {
            checkMouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 100, 100);
            checkMouse(SDL_EVENT_MOUSE_BUTTON_UP, 100, 100);
        }
        if (frame_ == 40) EXPECT(!state_.held() && ticksAt(40) > ticksAt(30) && !half(0).boxSelecting() && orders_[0] == 0);
        if (frame_ == 90) {
            checkMouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 100, 100);
            checkMouse(SDL_EVENT_MOUSE_MOTION, 200, 200);
        }
        if (frame_ == 120) {
            EXPECT(state_.seats.pad[0] != 0 && !pads_[0]->active() && half(0).boxSelecting() && mouse().x == 200 && mouse().y == 200);
            checkMouse(SDL_EVENT_MOUSE_BUTTON_UP, 200, 200);
        }
        if (frame_ == 160) {
            EXPECT(pads_[0]->active() && !state_.held() && sameWorlds());
            checkDone_ = checkError_.empty();
        }
    } else if (name == "focus") {
        // Pad 2 holds A (95) and pushes the stick: a selection box. The focus goes at 100, A is let go at 200.
        static int before = 0;
        if (frame_ == 95) before = orders_[1];
        if (frame_ == 99) EXPECT(half(1).boxSelecting());
        if (frame_ == 100) hold();
        if (frame_ == 150) EXPECT(state_.menuOf == 0 && w1.gameTicks() == ticksAt(110) && !half(1).boxSelecting());
        if (frame_ == 160) half(0).setPaused(false);
        if (frame_ == 180) EXPECT(!half(1).boxSelecting());  // still held on the pad, but counts as released
        if (frame_ == 230) {
            EXPECT(orders_[1] == before && !half(1).paused() && ticksAt(230) > ticksAt(160));
            checkDone_ = checkError_.empty();
        }
    } else {
        checkError_ = "unknown scenario";
    }
    if (frame_ < last && checkError_.empty() && !checkDone_) return;
    checkResult_ = checkError_.empty() ? 0 : 1;
    if (checkError_.empty()) SDL_Log("SPLIT RESULT: PASS %s", name.c_str());
    else SDL_Log("SPLIT RESULT: FAIL %s: %s", name.c_str(), checkError_.c_str());
}

}  // namespace d2k::platform
