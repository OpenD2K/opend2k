#pragma once
// Top level of the executable: window/renderer, settings, data folder, shared audio and music,
// and the state machine main menu <-> game session. Also the headless/one-frame modes
// (--simtest, --screenshot/--smoke, --menu-screenshot).

#include "formats/font.hpp"
#include "game/replay.hpp"
#include "platform/frame_report.hpp"
#include "platform/frame_pacing.hpp"
#include "platform/game_data.hpp"
#include "platform/music.hpp"
#include "platform/options.hpp"
#include "platform/settings.hpp"
#include "game/sound_system.hpp"
#include "render/hdr.hpp"

#include <SDL3/SDL.h>

#include <atomic>
#include <memory>
#include <string>

namespace d2k::render {
class TextRenderer;
class CursorRenderer;
class Hdr;
}

namespace d2k::platform {

class Audio;
class SoundBank;
class Ui;
class Menu;
class Movies;
class Session;
class SplitScreen;
struct SessionConfig;
class NetConnect;
class TouchControls;
class Gamepad;
class PadScript;
class GraphicsPreviews;
class StereoOutput;
class EditorScreen;

class App {
public:
    explicit App(Options opt);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    int run();  // returns the process exit code

private:
    int runSimTest();
    int runSoundTest();
    int runInstallFrom();
    bool initVideo();
    void shutdownVideo();
    void selectMods(const std::string& dir);
    std::string toolDataDir();
    bool loadData(const std::string& dir);
    bool loadMenuData(const std::string& dir);
    std::uint64_t loadedModRevision_ = 0;
    bool startGame(const GameStart& start);
    bool loadSavedGame(int slot, std::string& error);  // platform/saves.hpp slot -> new session
    void drawLoading(const std::string& what);
    void drawLoadingPicture(const std::string& what);  // (without the frame around it: --menu-page loading)
    bool saveScreenshot(const std::string& path);
    // The Graphics page's previews, rendered offscreen from the data (platform/preset_previews.hpp).
    std::unique_ptr<GraphicsPreviews> previews_;
    std::string previewStage_;  // --render-previews: the temporary art pack folder (removed at exit)
    void persistSettings();
    // Safe start mode (GitHub issue #7): a "starting.marker" file in the pref folder lives from before the window / GPU device
    // is created until ~5 s of frames were drawn (or a clean exit). Found at the next start = that start crashed / hung:
    // start once windowed, Graphics API auto, no 3D, no HDR output, render scale 100 (also Shift held at start, --safe-mode).
    // The overrides are in memory only: settings.ini is not written until the player changes something.
    void decideSafeMode();
    void startMarker(bool on);
    bool safeMode_ = false, markerActive_ = false;
    std::string safeReason_;
    std::string safeDriver_;  // Windows safe mode after a start that did not finish: the other Graphics API (this start only)
    std::string safeBaseline_;  // settings text after the overrides (persistSettings: unchanged = do not write)
    Uint64 markerSinceNs_ = 0;
    // Settings::fullscreenScale: the whole drawing at that share of the output, scaled up (SDL logical presentation).
    void applyRenderScale();
    float appliedScale_ = 1.0f;
    int backbufferW_ = 0, backbufferH_ = 0;  // the GPU renderer's backbuffer size as far as we know (flushAfterResize)
    void flushAfterResize();
    // AMD test build 2 (docs/3d-mode.md "AMD"): what flushAfterResize does (blank | idle | skip | wait; auto resolved), the
    // frames still to skip (no drawing, no present), and the swapchain's present mode (settings / D2K_PRESENT_MODE).
    const char* resizeFlushMode() const;
    int skipFrames_ = 0;
    void applyPresentMode();
    std::string presentModeName_ = "vsync (renderer default)";
    void updateWatchdogInfo();
    int appliedOutW_ = 0, appliedOutH_ = 0;
    // Fullscreen shortcut (not original; 0.0.4): Alt+Enter everywhere on the desktop, Ctrl+Cmd+F on macOS.
    // Toggles Settings::fullscreen like Options -> Graphics -> Display "Fullscreen" and saves it. true = the
    // event was the shortcut (consumed: no game hotkey / menu sees it). macOS: SDL's own Window menu item
    // "Toggle Full Screen" (Ctrl+Cmd+F) and the green button also follow into the setting (window events).
    bool handleFullscreenShortcut(const SDL_Event& e);
    void setFullscreen(bool on);
    void finishFullscreenShortcut();  // after an event batch: the deferred macOS Ctrl+Cmd+F
    bool macFsRequest_ = false, macFsEventSeen_ = false;
    void drawCursor();
    // Settings::mouseConfine: SDL_SetWindowMouseRect to the window (mono) or the eye picture the pointer is in (stereo)
    // while the window has the focus; cleared when off. Once a frame (not in one-frame runs).
    void updateMouseConfine();
    SDL_Rect confineRect_{0, 0, 0, 0};
    bool confineOn_ = false;
    float cursorSized(float base, int outputH) const;  // Settings::cursorSize applied (Enhanced / 3D)
    bool systemCursorFailed_ = false;  // SDL could not make the game's cursor a system cursor: drawn instead
    // Frame-time overlay (Settings::perfOverlay; iPad: four-finger tap): the last second's fps,
    // frame and CPU (update + render, before present) times, the output size and the device.
    void drawPerfOverlay();
    // A session's one-time message (Session::takeNotice, e.g. Graphics: 3D fell back to Enhanced): a banner over the
    // game for a few seconds.
    void drawGameNotice();
    void drawMusicToast();
    // GPU device lost (render3d::gpuDeviceLost, issue #3): nothing draws any more - a message box, Graphics: 3D
    // switched to Enhanced for the next start when it was on (Android also
    // avoids the terrain bake). True when the loop should stop.
    bool handleLostGpu();
    std::vector<float> perfFrameMs_, perfCpuMs_;  // ring buffers (last 120 frames)
    std::size_t perfAt_ = 0;
    Uint64 perfLast_ = 0, perfCpuEnd_ = 0;

    Options opt_;
    Settings settings_;
    bool persist_ = true;  // one-frame/screenshot runs never write the settings file
    int recordFrame_ = 0;  // --record: next frame number
    std::string dataDir_;
    int musicHouse(const GameData& g) const;
    std::string startError_;   // why the last startGame() failed (shown in a menu notice)
    std::string musicToast_;   // "Music: <track>" after Next track (drawGameNotice draws it, 3 s)
    Uint64 musicToastSince_ = 0;
    std::string gameNotice_;   // drawGameNotice
    Uint64 gameNoticeSince_ = 0;
    std::string languageKey_;  // platform/language.hpp languageKey() of the loaded front end
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    bool vsync_ = false;       // presents wait for the display; else frames are paced by hand
    // Display settings in effect (Settings::vsync / fpsLimit): applySync() when they change.
    Settings::VSync appliedVsync_ = Settings::VSync::On;
    bool syncApplied_ = false;
    FrameReport frameReport_;  // the battle's frame times in opend2k.log
    const Session* reportOf_ = nullptr;
    void reportFrame(double frameMs, double cpuMs, double presentMs);
    void applySync();
    int fpsLimitNow(float refreshHz) const;  // Settings::fpsLimit as this platform applies it (frame_pacing.hpp)
    std::uint64_t presentErrors_ = 0;        // failed presents (opend2k.log)
    // EDR / HDR display output (Settings::hdrOutput, render/hdr.hpp): the frame is drawn into
    // canvas_ and presentFrame() decodes it into the half-float backbuffer.
    bool hdrExtended_ = false;
    float hdrHeadroom_ = 1.0f;
    int hdrCheckFrames_ = 0;  // frames until the backbuffer format is checked
    std::unique_ptr<render::Hdr> hdrOut_;
    SDL_Texture* canvas_ = nullptr;
    bool hdrWanted_ = false;  // EDR output asked for and possible (the swapchain follows the display)
    int restoreHeight_ = 0;
    std::uint64_t presents_ = 0;   // retargetHdr: the window height to restore after one frame
    bool setHdrSwapchain(bool hdr);
    bool edrDisplay(bool log);
    void retargetHdr();
    void updateHdrHeadroom(bool log);
    void beginFrame();
    void resolveFrame();
    void presentFrame();
    bool canvasFrame_ = false;    // this frame is drawn into canvas_ (EDR, or SDR with display adjustments)
    // Stereo side-by-side output (Settings::stereo, platform/stereo.hpp): the frame is drawn into its flat layer at the
    // logical size and composed into both halves of the output (composeStereo: in resolveFrame, before the canvas).
    std::unique_ptr<StereoOutput> stereo_;
    bool stereoFrame_ = false, stereoComposed_ = false;
    void beginStereo();
    Settings::Stereo stereoLayoutWanted() const;
    // Horizon OS stereo composition (platform/horizon_stereo.hpp): Stereo Off / On.
    bool horizonWanted() const;
    void syncHorizonStereo();
    void composeStereo();
    bool frameResolved_ = false;  // canvas_ already drawn into the backbuffer (resolveFrame)
    render::DisplayAdjust displayAdjust() const;
    bool renderFull_ = false;  // window created with SDL_WINDOW_HIGH_PIXEL_DENSITY (Settings::fullPixelDensity)
    FrameClock frameClock_;    // the frame cap's clock (frame_pacing.hpp paceStep)
    std::unique_ptr<Ui> ui_;
    formats::Font font_;
    std::unique_ptr<render::TextRenderer> text_;
    std::unique_ptr<render::CursorRenderer> cursor_;  // MOUSE.R16 (null: the system cursor stays)
    std::unique_ptr<Audio> audio_;
    std::unique_ptr<SoundBank> sounds_;
    MusicPlayer music_;
    // Which screen the music was picked for (re/notes/audio.md): a session, else a menu page.
    const Session* musicSession_ = nullptr;
    int musicMenuPage_ = -1;
    void updateSound();  // music per screen + the UI's "BUTTON" clicks
    game::SoundSystem menuSpeech_;  // QueueAudioToPlay in the front end (campaign pages)
    std::unique_ptr<Menu> menu_;
    std::unique_ptr<Session> session_;
    // Split screen (docs/split-screen.md; app_split.cpp): the other kind of running game; never together with session_.
    std::unique_ptr<SplitScreen> split_;
    Session* gameSession() const;  // session_ or player 1's half: music, notices
    bool drawsFreshSeed() const;  // new games take their random seed from the clock (not with --seed, in tests or recordings)
    bool prepareSplit(GameStart& start);
    void startSplit(std::unique_ptr<GameData> first, const SessionConfig& cfg);
    void closeSplit();
    bool splitFrame();
    bool splitResult();
    bool splitAfterCheck(int& rc);
    // The map editor (docs/map-editor.md): the third state next to the menu and a game; it stays alive (with its
    // document and history) while one of its Test games runs.
    std::unique_ptr<EditorScreen> editor_;
    bool openEditor(const std::string& map);
    void editorFrame();
    std::string editorTestEnd_;  // how the last Test game ended (shown back in the editor)
    // Networked multiplayer (docs/multiplayer.md Phase B): --host / --join connection phase.
    std::unique_ptr<NetConnect> netConnect_;
    std::shared_ptr<game::Replay> pendingReplay_;  // startGame: the replay viewer for this game
    bool startReplay(const std::string& path, std::string& error);
    bool netConnectStart(std::string& error);  // from opt_ (--host / --join)
    void netConnectFrame();                     // the waiting screen + polling (no session yet)
    int runMpHeadlessMode();                    // --mp-headless
    int runReplayVerify();                      // --replay FILE --replay-verify
    // Cutscenes (platform/movies.hpp): while one plays it owns the screen and the input.
    std::unique_ptr<Movies> movies_;
    bool swallowMouseUp_ = false;  // a click skipped a movie: its release is not a UI click
    void startupMovie();  // --movie, else the intro on startup (Settings::introOnStartup)
    // iPad (docs/ios.md): touch gestures during a game (platform/touch_controls.hpp); the game
    // cursor is only drawn for a real mouse / trackpad.
    std::unique_ptr<TouchControls> touch_;
    // Gamepads and TV remotes (platform/gamepad.hpp): the virtual cursor, panel mode, ring menu, menus.
    std::unique_ptr<Gamepad> gamepad_;
    std::vector<std::unique_ptr<PadScript>> padScripts_;  // --gamepad-script
    Uint64 padLastNs_ = 0;
    bool padWasActive_ = false;
    void noteRealMouse(const SDL_Event& e);
    bool realMouse_ = !kDevicePlatform;
    // iPad: set from an SDL event watch when the app goes to the background (no drawing, audio
    // paused, the game paused) and back.
    std::atomic<bool> background_{false};
    bool pauseMenuWasOpen_ = false;  // the pause menu in the last frame: its options are saved when it closes
    bool inBackground_ = false;
    static bool SDLCALL appEventWatch(void* self, SDL_Event* e);
    void enterBackground(bool bg);
};

}  // namespace d2k::platform
