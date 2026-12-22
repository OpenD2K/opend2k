// The App's part of a split screen game (docs/split-screen.md; platform/split_screen.hpp): start, frame, end. App holds
// either session_ or split_, never both.

#include "platform/app.hpp"

#include "platform/gamepad.hpp"
#include "platform/menu.hpp"
#include "platform/mp_start.hpp"
#include "platform/net_game.hpp"
#include "platform/pointer.hpp"
#include "platform/split_screen.hpp"
#include "platform/touch_controls.hpp"
#include "platform/ui.hpp"
#include "platform/watchdog.hpp"
#include "render/frame_probe.hpp"
#include "render/ui_text.hpp"
#include "render3d/gpu.hpp"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <string_view>

namespace d2k::platform {

Session* App::gameSession() const { return session_ ? session_.get() : split_ ? &split_->half(0) : nullptr; }

// The lobby's choices -> the game start both halves (and the replay) use.
bool App::drawsFreshSeed() const { return !opt_.seed && persist_ && !opt_.fixedStep; }

bool App::prepareSplit(GameStart& start) {
    // (memory and devices: the lobby's row; here only what cannot work at all)
    if (settings_.threeD() && !(kSplit3d && !kDevicePlatform) && !std::getenv("D2K_SPLIT_3D")) {  // (D2K_SPLIT_3D: tests, measurements)
        startError_ = render::tr("Split screen works with Original and Enhanced graphics.");
        return false;
    }
    try {
        const std::array<std::string, 2> names{render::trf("Player %d", 1), render::trf("Player %d", 2)};
        // A new seed for every new game and for "Play again" (Restart mission: SplitScreen::restart), as in a solo skirmish.
        const bool fresh = drawsFreshSeed() || std::getenv("D2K_SPLIT_CHECK");
        const std::uint32_t seed = opt_.seed ? opt_.seed : fresh ? newGameSeed() : 1u;
        SDL_Log("Random seed: %u%s", seed, fresh ? "" : " (fixed)");
        game::MpStart m = splitStartOf(start, settings_, seed, 0, names);
        // (a map of the player's own: with its folder, as Menu::resolveUserMap finds it again for the replay)
        m.dataHash = start.contentOverlay.empty() ? mpDataHash(dataDir_, m)
                                                  : mpContent(dataDir_, false, m.map, m.campaignId, start.contentOverlay).lobbyHash();
        GameStart g = gameStartOf(m);
        g.title = start.title;
        g.mapFile = start.mapFile;
        g.contentOverlay = start.contentOverlay;
        g.limits = start.limits;
        g.sk = start.sk;
        g.split = start.split;
        g.freshSeed = fresh && !opt_.seed;
        start = std::move(g);
    } catch (const std::exception& e) {
        SDL_Log("Split screen: %s", e.what());
        startError_ = e.what();
        return false;
    }
    return true;
}

// `first` = the loaded game data of player 1's half. Throws as a Session does.
void App::startSplit(std::unique_ptr<GameData> first, const SessionConfig& cfg) {
    // Every Session owns its data (nobody has checked whether a copy is safe); loading takes about 25 ms.
    auto second = std::make_unique<GameData>(loadGameData(dataDir_, first->start));
    const SplitScreen::Env env{window_,
                               renderer_,
                               settings_,
                               audio_.get(),
                               sounds_.get(),
                               text_.get(),
                               cursor_.get(),
                               [this](float base, int outputH) { return cursorSized(base, outputH); },
                               *gamepad_,
                               persist_,
                               !opt_.recordDir.empty() || opt_.fixedStep ? 1.0 / double(opt_.recordFps) : 0.0,
                               persist_ || !padScripts_.empty(),
                               opt_.frames};
    gamepad_->reset();
    gamepad_->releaseAll();  // (the release of the button that started the game goes to split_)
    gamepad_->mouseUsed();   // (the menus' object only tracks the devices from here on)
    split_ = std::make_unique<SplitScreen>(env, std::array<std::unique_ptr<GameData>, 2>{std::move(first), std::move(second)}, cfg);
}

void App::closeSplit() {
    split_.reset();
    SDL_FlushRenderer(renderer_);
    if (SDL_GPUDevice* dev = render3d::gpuDeviceOf(renderer_)) SDL_WaitForGPUIdle(dev);
    if (touch_) touch_->reset();
    if (gamepad_) {
        gamepad_->reset();
        gamepad_->releaseAll();
    }
}

// False: the game stopped in a one-frame run.
bool App::splitFrame() {
    std::string error;
    try {
        {
            render::FrameProbe::Scope ps("update");
            split_->update();
        }
        render::FrameProbe::Scope ps("render");
        split_->render(hdrExtended_);
    } catch (const std::exception& e) {
        error = e.what();
    }
    if (error.empty()) return true;
    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "The game stopped: %s", error.c_str());
    const GameStart& st = split_->half(0).start();
    const std::string title = st.title.empty() ? st.map : st.title;
    closeSplit();
    if (opt_.smoke || !opt_.menuScreenshot.empty() || !opt_.screenshot.empty()) return false;
    menu_->open(MenuPage::Main);
    menu_->showNotice(render::trf("%s stopped: %s", uiUtf8(title).c_str(), uiUtf8(error).c_str()));
    return true;
}

// D2K_SPLIT_CHECK=after (ctest split_after): a normal game with its pause menu open looks the same before and after a
// split screen game, and no renderer or pointer state is left behind. Called with the finished frame as the target.
// True: done, `rc` is the exit code.
bool App::splitAfterCheck(int& rc) {
    static int phase = 0, frame = 0;
    static GameStart start;
    static SDL_Surface* before = nullptr;
    // after-pad: a button and a stick held when the split screen game starts are not held in the menus afterwards.
    static const bool pad = std::string_view(std::getenv("D2K_SPLIT_CHECK")) == "after-pad";
    std::string error;
    struct State {
        SDL_BlendMode blend = 0;
        SDL_Rect viewport{};
        bool clip = false;
        float sx = 0, sy = 0;
    };
    static State first;
    const auto state = [&] {
        State s;
        SDL_GetRenderDrawBlendMode(renderer_, &s.blend);
        SDL_GetRenderViewport(renderer_, &s.viewport);
        s.clip = SDL_RenderClipEnabled(renderer_);
        SDL_GetRenderScale(renderer_, &s.sx, &s.sy);
        return s;
    };
    ++frame;
    if (frame == 20) (split_ ? &split_->half(0) : session_.get())->setPaused(true);
    if (frame < 25) return false;
    frame = 0;
    if (pad && phase == 0 && !gamepad_->anyHeld()) error = "the script holds nothing";
    if (pad && phase == 3 && gamepad_->anyHeld()) error = "a button or a stick is still held";
    if (phase == 0) {
        first = state();
        before = SDL_RenderReadPixels(renderer_, nullptr);
        start = session_->start();
        GameStart two = start;
        two.split = SplitSecond{};
        session_.reset();
        if (!startGame(two)) error = "split start: " + startError_;
    } else if (phase == 1) {  // "Play again" on the result page: the start this game had, once more
        const GameStart again = split_->half(0).start();
        closeSplit();
        if (!startGame(again)) error = "play again: " + startError_;
        else if (const GameStart& st = split_->half(0).start(); !st.split || !st.mp || !again.mp || st.mp->players.size() != again.mp->players.size() ||
                 st.mp->map != again.mp->map || st.mp->rules != again.mp->rules)
            error = "play again: another game";
    } else if (phase == 2) {
        closeSplit();
        if (Ui::fullWindow().x || logicalFrameOverride().x || halfPointerRect().w > 0) error = "a half's sizes are left";
        if (!startGame(start)) error = "second start: " + startError_;
    } else {
        const State s = state();
        if (s.blend != first.blend) error = "blend mode";
        else if (SDL_memcmp(&s.viewport, &first.viewport, sizeof s.viewport) != 0 || s.clip != first.clip || s.sx != first.sx || s.sy != first.sy)
            error = "viewport, clip or scale";
        SDL_Surface* now = SDL_RenderReadPixels(renderer_, nullptr);
        int differ = 0;
        if (!before || !now || before->w != now->w || before->h != now->h) error = "no picture";
        else
            for (int y = 0; y < now->h; ++y) {
                // (up to 2 of 255 levels are the GPU's rounding: the ground of Enhanced is baked anew for every game)
                const auto *a = static_cast<const Uint8*>(before->pixels) + y * before->pitch, *b = static_cast<const Uint8*>(now->pixels) + y * now->pitch;
                bool row = false;
                for (int i = 0; i < now->w * 4 && !row; ++i) row = std::abs(int(a[i]) - int(b[i])) > 2;
                differ += row;
            }
        if (error.empty() && differ && !pad) error = std::to_string(differ) + " rows of the picture differ";
        if (const char* out = std::getenv("D2K_SPLIT_SHOTS"); out && before && now) {  // (to look at the difference)
            SDL_SaveBMP(before, (std::string(out) + "-before.bmp").c_str());
            SDL_SaveBMP(now, (std::string(out) + "-after.bmp").c_str());
        }
        SDL_DestroySurface(before);
        SDL_DestroySurface(now);
    }
    if (++phase < 4 && error.empty()) return false;
    rc = error.empty() ? 0 : 1;
    if (error.empty()) SDL_Log("SPLIT RESULT: PASS %s", pad ? "after-pad" : "after");
    else SDL_Log("SPLIT RESULT: FAIL after: %s", error.c_str());
    return true;
}

// Both games are over, or a player left: back to the menu. False: the program quits.
bool App::splitResult() {
    const SessionResult r = split_->result();
    if (r == SessionResult::QuitApp) return false;
    if (r != SessionResult::QuitToMenu) return true;
    const Session& one = split_->half(0);
    const GameStart start = one.start();
    const SplitOutcome outcome = split_->outcome();
    const game::ScoreInput score = one.scoreInput();
    closeSplit();
    persistSettings();
    if (!dataDir_.empty()) menu_->returnFromSplit(start, outcome, outcome != SplitOutcome::None ? &score : nullptr);
    return true;
}

}  // namespace d2k::platform
