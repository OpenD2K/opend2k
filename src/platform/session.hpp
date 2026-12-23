#pragma once
// One running game: the World plus camera, input (selection, orders, sidebar, minimap),
// rendering of the map/panel/overlays, positional sound, the pause menu and the game-end
// banner. Owned by the App while a mission/skirmish is being played.

#include "game/replay.hpp"
#include "game/campaign.hpp"
#include "game/fog.hpp"
#include "game/world.hpp"
#include "game/savegame.hpp"
#include "game/sound_system.hpp"
#include "platform/achievements.hpp"
#include "platform/game_data.hpp"
#include "platform/production_input.hpp"
#include "platform/ping_gesture.hpp"
#include "platform/ally_panel.hpp"
#include "platform/resolution3d.hpp"
#include "render3d/model_texture.hpp"
#include "platform/saves.hpp"
#include "platform/key_bindings_page.hpp"
#include "platform/mod_options.hpp"
#include "platform/keybindings.hpp"
#include "platform/settings.hpp"
#include "platform/touch_logic.hpp"
#include "render/control_groups.hpp"
#include "render/cursor.hpp"
#include "render/lighting.hpp"
#include "render/decor_props.hpp"
#include "render/decor_sprites.hpp"
#include "render/map_renderer.hpp"
#include "render/camera_smooth.hpp"
#include "render/pan_slide.hpp"
#include "render/scroll_input.hpp"
#include "render/flyer_fade.hpp"
#include "render/fog_fade.hpp"
#include "render/motion.hpp"
#include "render/order_feedback.hpp"
#include "render/production_menu.hpp"
#include "render/producer_shortcuts.hpp"
#include "render/vehicle_motion.hpp"
#include "render/weld_fx.hpp"
#include "render/wildlife.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <future>
#include <unordered_map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace d2k::render {
class ArtPack;
class TileAtlas;
class SpriteCache;
class Minimap;
class TextRenderer;
class Sidebar;
struct PanelCorner;
class UiSkin;
class CommandPanel;
struct CommandAction;
class ClassicSidebar;
class PhoneHud;
class SceneLights;
class Effects;
class Bloom;
class Hdr;
struct ClassicAction;
struct SidebarAction;
struct BuildRingItem;
enum class BuildRingPage;
}  // namespace d2k::render

namespace d2k::render3d {
class Renderer3D;
class Terrain;
class ModelRenderer;
class TerrainBaker;
class InfantryAtlas;
class MachineryAtlas;
}

namespace d2k::platform {

class Audio;
class SoundBank;
class ChannelOutput;
class InGamePages;
class CheatMenu;
class Ui;
struct PauseGrid;
class Movies;
}
namespace d2k::net {
class NetSession;
}
namespace d2k::platform {

// Debug/demo switches from the command line.
struct NetGame;  // platform/net_game.hpp: a networked game (socket + lockstep)
struct SplitState;  // platform/split_screen.hpp: what the two halves of a split screen share

struct SessionConfig {
    std::optional<std::pair<int, int>> at;  // tile to centre the view on
    float zoom = 1.0f;
    int ticks = 0;          // pre-simulated ticks
    bool battle = false;    // every armed unit attacks (demo)
    bool vfxDemo = false;   // --vfx-demo: weapons fire and explode in a gallery around --at (effects demo)
    bool autoSaves = false;  // Settings::autoSave may write autosaves (a normal run; never one-frame / record runs)
    bool selectAll = false; // select all own units
    bool waitForModels = false;  // one-frame runs and previews: a model that appears is read before the frame is drawn
    bool asyncModels = false;  // Graphics previews: 3D models load on a worker thread (Session::setAsyncModels)
    bool reveal = false;    // no shroud (debug / screenshots)
    int gameEnd = 0;        // --game-end won|lost (one-frame runs): myEndState() reports it (banner screenshots)
    int killX = -1, killY = -1;  // --kill-building: destroyed before the --ticks run (debug)
    int cursorMode = 0;     // initial click mode (debug: cursor screenshots of repair/sell/target)
    // Screenshot runs (--cursor-at): the mouse rests here (window output pixels), so hover
    // tooltips show in a one-frame capture (the original's 18-frame delay counts as passed).
    std::optional<std::pair<float, float>> mouseAt;
    std::string sidebarPage;  // "starport" / "upgrade": open that sidebar page (both UIs)
    std::optional<float> cameraTilt, cameraYaw;  // 3D mode: initial camera, degrees
    bool classicPeek = false;  // --classic-peek: the classic view (original 1998 graphics) held on
    bool tacticalPause = false;  // --tactical-pause: start tactically paused (Settings::tacticalPause forced on)
    // --safe-insets L,T,R,B (points): the phone layout's safe area for screenshots on the Mac.
    std::optional<std::array<float, 4>> safeInsets;
    // Options -> Graphics previews (platform/preset_previews.hpp): the curated scene is laid out
    // in createWorld (presetPreviewScene) and the frame is drawn for this output size (offscreen
    // target, 1 pixel per point) instead of the window's.
    bool presetPreview = false;
    // A real (windowed) game: "3D resolution: Auto" may follow the frame times; one-frame runs and
    // previews keep its cap (reproducible pictures).
    bool liveTiming = false;
    bool recordAchievements = false;  // live local play only
    int emperorMission = 0;
    int outputW = 0, outputH = 0;
    int mpView = -1;  // multiplayer: the human side this session shows (-1: the first local one)
    // A networked game (docs/multiplayer.md Phase B): the World ticks only through its lockstep;
    // the session shows the local player's side. Null: single player / hot-seat.
    std::shared_ptr<NetGame> net;
    // A replay to watch (docs/multiplayer.md "Replays"): the World is built from its start and fed its orders;
    // the session's own orders are dropped. Null: a game.
    std::shared_ptr<game::Replay> replay;
    // One half of a split screen (docs/split-screen.md): the World ticks only through splitTick(), the pause belongs to
    // both. Null: a normal game.
    SplitState* split = nullptr;
    int splitPlayer = 0;  // 0 = player 1 (left / top), 1 = player 2
};

// LoadGame: the pause menu picked a save slot (loadSlot()); the App replaces the session.
enum class SessionResult { None, QuitToMenu, QuitApp, LoadGame };

class Session {
public:
    // Play Music event (community extended events): track to switch to, consumed by the app.
    std::string takeMusicRequest() { std::string m; m.swap(musicRequest_); return m; }
    // "Next music track" (key / pause menu button; not original): true once per request, consumed by the app.
    bool takeNextTrack() { return std::exchange(nextTrack_, false); }
    // `audio`/`sounds` may be null (muted or headless).
    Session(SDL_Renderer* r, std::unique_ptr<GameData> data, Settings& settings, Audio* audio, SoundBank* sounds,
            const SessionConfig& cfg);
    ~Session();
    // The cutscene player (co-op, Cutscenes: Together: the end-of-mission movie). Null: no movies.
    void setMovies(Movies* m) { movies_ = m; }
    // The end movie plays or is waited for: the app keeps running the session (the lockstep must go on) under the movie.
    bool endMovieActive() const { return endMovie_ == EndMovie::Playing; }
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    void handleEvent(const SDL_Event& e);
    // Scrolling and fixed-step simulation for the time since the last call.
    void update();
    // One half of a split screen (session_split.cpp): SplitScreen owns the clock. splitTick() is one tick (its orders are
    // exchanged already); splitAfterTicks() once per frame after them, `phase` = the share of the next tick that has passed.
    void splitTick();
    void splitAfterTicks(double phase);
    void writeNetReplay();  // (also before a split screen restart, which drops the old connection)
    void setSplitSeed(std::uint32_t seed) { data_->start.mp->seed = seed; }  // before splitRestart
    void splitRestart();  // restart() on a new lockstep session: nothing of the old one stays on the screen
    const game::World& world() const { return *world_; }
    game::World& world() { return *world_; }
    net::NetSession& lockstep();
    // SDL's keyboard state, or all keys up for player 2's half (the keyboard is player 1's).
    const bool* keyboard(int* count) const;
    const render3d::Terrain* terrain3d() const;  // null: no 3D view
    SDL_FPoint viewCentre() const;  // world pixels
    void centreView(float wx, float wy);  // lays out for the current frame size first
    void dropPointer();  // ends a selection box, drags and a held click, without an order
    bool boxSelecting() const { return leftDown_; }  // the left button is held on the battlefield (a selection box or a click)
    void coopNotice(const std::string& text, Uint64 ms);  // a line for this player, bottom left
    // Recording (--record): every update advances exactly `dt` s and the render clock follows
    // it (0 = real time).
    void setFixedStep(double dt) { fixedStep_ = dt; }
    // Draws the frame; with the pause menu / end banner drawn and handled through `ui`.
    void render(Ui& ui);

    SessionResult result() const { return result_; }
    game::GameEnd endState() const;
    // The statistics the score page needs (CSide counters of every side, the player's side).
    game::ScoreInput scoreInput() const;
    const GameStart& start() const { return data_->start; }
    const GameData& data() const { return *data_; }
    bool paused() const { return paused_; }
    // A one-time message for the player (e.g. Graphics: 3D fell back to Enhanced after a GPU failure); empty when
    // none. The App shows it over the game.
    std::string takeNotice() { return std::exchange(notice_, std::string()); }
    void setPaused(bool p);
    // Tactical pause (not original; Settings::tacticalPause, docs/STATUS.md "Tactical pause"): the
    // simulation stops (no World::tick, the interpolation phase and the effect clocks hold) while all
    // the normal input works - the orders go into the world's order queue and run on the first tick
    // after the resume, exactly as if given at that tick. Separate from the Esc pause menu (paused_):
    // the menu opens over it and closing the menu returns to it. Space / the Pause key / the touch
    // Pause button toggle it; it ends by itself when the setting is turned off or the game ends.
    bool tacticallyPaused() const { return tacticalPaused_; }
    bool pauseSubPage() const { return paused_ && (pauseOptions_ || cheatsOpen_); }  // Options or a page below it
    bool tacticalPauseAvailable() const;
    float upgradePulse() const;
    void toggleTacticalPause();
    void showPauseOptions() { pauseOptions_ = true; }  // pause menu on its options page
    // Pause menu on its save (true) / load (false) slot page.
    void showPauseSlots(bool saving) { setPaused(true); openSlots(saving); }
    // Screenshot runs: open a pause page by its --menu-page name (Original graphics: the
    // original in-game pages "pause", "pause-save", "pause-load", "pause-delete", "pause-abort",
    // "pause-restart", "pause-briefing", "pause-options"; Enhanced: the modern pause menu).
    void showPausePage(const std::string& name);
    void restart();         // the same game from its start, now (rebuilds the World)
    void requestRestart();  // the same, at the start of the next update() (UI buttons)

    // Save games (platform/saves.hpp). saveToSlot writes the current state (between ticks);
    // applySave replaces the freshly created world of a session started with gameStartOf(meta)
    // by the saved state and restores the camera (throws game::SaveError).
    bool saveToSlot(int slot, std::string& error, const std::string& name = {}, bool quiet = false);
    void applySave(const game::SaveMeta& meta, std::span<const std::uint8_t> worldSection);
    int loadSlot() const { return loadSlot_; }
    // PlayMentatSound 0x46f900 from the UI (e.g. "GAMESAVED"): H_/O_/S_ + name by the
    // player's house through the speech queue (E_ for the Emperor: OpenD2K's own announcer).
    void mentatSpeech(const char* name, bool queue);
    const char* mentatPrefix() const;
    int mentatSample(const char* name) const;  // the advisor line's sample id (Emperor: E_, else H_ fallback)  // S_ / H_ / O_ / E_ by the player's house, nullptr = silent
    // FUN_004762f0: a UI sample by name on any channel (in-game menus: "BUTTON").
    void uiSound(const char* name);
    void runTicks(int n);  // simulate n model ticks now (command line: --load N --ticks M)
    // Graphics previews: centre the view on world pixel (x, y) at `zoom` (Enhanced / 3D; Original
    // keeps 1:1) with the 3D camera tilt / yaw in degrees; one model tick without input or sound.
    void previewCamera(float x, float y, float zoom, float tiltDeg, float yawDeg);
    void previewTick();
    // Graphics previews: the 3D models load on a worker thread (the menu keeps running, the scene shows
    // billboards meanwhile); modelsLoading() is true until they are in. Games load them synchronously.
    void setAsyncModels(bool on) { asyncModels_ = on; }
    bool modelsLoading() const { return modelsJob_.valid(); }
    SDL_Rect battlefieldRect() const;  // output pixels of the drawn battlefield

    // Mouse cursor for the mouse at (x, y) output pixels this frame (render/cursor.hpp), with
    // the scale it is drawn at: the original UI scale (Original) or a matching smooth scale
    // with the upscaled frames (Enhanced).
    struct CursorChoice {
        render::Cursor id = render::Cursor::Arrow;
        float scale = 1;
        bool hq = false;
    };
    CursorChoice cursorAt(float x, float y);

    // Touch input (platform/touch_controls.hpp). Points are window coordinates, like mouse
    // events; the gestures arrive as synthetic mouse events through handleEvent plus these.
    // Hud: the phone layout's top bar / tabs (tap = press, long press on a quick-build icon = its
    // menu, a horizontal swipe on the drawer tab or the drawer opens / closes the drawer).
    enum class TouchZone { Battlefield, Radar, Panel, Hud };
    TouchZone touchZone(float x, float y) const;
    bool zoomableRadar() const;
    void touchRadarPan(float x, float y, float dx, float dy);
    void touchRadarPinch(float factor, float x, float y, float dx, float dy);
    void cancelRadarDrag();
    // The battlefield's rectangle in window coordinates (the touch buttons sit inside it).
    SDL_FRect touchBattlefield() const;
    bool sitePlacing() const { return world_ && world_->onSite() && placingType_ >= 0; }
    bool placingWalls() const;            // a wall on the pointer, laid by dragging ("Construction: On site")
    bool touchPlacing() const;            // a building / cheat spawn follows the pointer
    bool touchInput() const { return touchInput_; }
    // The building being placed stands on the map, not on the finger (touch_controls.cpp "Placing"): the ground under a window
    // point; where a ground point is in the window, with the footprint's box there; whether it may be built there.
    void touchPlaceGround(float x, float y, float& wx, float& wy) const;
    bool touchPlaceScreen(float wx, float wy, float& x, float& y, SDL_FRect& foot) const;
    bool touchPlaceOk(float x, float y) const;
    void touchCancelPlacing();
    bool touchZoomable() const { return !classicUi(); }  // Original graphics: fixed scale
    // While on, clicks follow the Original mouse scheme whatever Settings::controls says
    // (the touch scheme is built on it: tap = select / move / attack).
    void setTouchInput(bool on) { touchInput_ = on; }
    void touchPan(float dx, float dy);    // the finger moved by (dx, dy): the map follows it
    void touchPanEnd(bool fling);         // the pan's finger lifted (Smooth camera: fling momentum)
    void touchZoom(float factor, float x, float y);  // pinch, around (x, y)
    void touchRotate(float radians);      // 3D: two-finger twist turns the camera
    // A tap that would do nothing (no own unit selected, nothing under it, no click mode):
    // deselects (also another side's object being viewed) and returns true.
    bool touchTapNothing(float x, float y);
    // "Long press: Attack-move" (platform/touch_logic.hpp): the game's part of the decision at window point (x, y).
    void touchLongPressFacts(float x, float y, LongPress& p) const;
    // Double tap / double-click on an own unit: every own unit of that type on screen (wholeMap: every one on the
    // map, added to the selection); false if no own unit.
    bool selectVisibleUnitsOfTypeAt(float x, float y, bool wholeMap = false);
    // AttackMove / Rally toggle the armed mode (the next tap on the battlefield is the order; not original, ModDB
    // foxtrot2novmbr 2026-12-08); ClearRally drops the selected factory's rally point.
    enum class TouchCommand { Stop, Deploy, Guard, Menu, Deselect, TacticalPause, AttackMove, Rally, ClearRally };
    void touchCommand(TouchCommand c);
    // The context buttons for the selection (platform/touch_logic.hpp): Attack-move, Rally point, Clear rally.
    CommandButtons commandButtons() const;
    // The factory rally point armed by the touch bar's Rally button / the gamepad ring: the next left click on the
    // battlefield sets it (on the factory itself: clears it), like Alt+left click with the Original mouse scheme.
    bool rallyArmed() const { return rallyArmed_; }
    bool armRally();                      // false when no rally factory is selected (or rally points are off)
    void touchGroup(int grp, bool assign) { controlGroup(grp, assign); }
    bool touchGroupUsed(int grp) const;   // any own unit in control group grp
    bool infantrySprites3d() const;      // Settings::infantry3d = Sprites with the art pack's models (3D)
    float infantryScaleDrawn() const;    // Settings::infantryScale as drawn (1 in Graphics: Original / the classic view)
    // 2D (Enhanced): a world point on an infantry unit drawn bigger (Settings::infantryScale) moves onto that unit's
    // position, so picking follows the drawn size; the units must be at their drawn positions.
    void snapToDrawnInfantry(float& wx, float& wy) const;
    int groupNumbersMode() const;        // Settings::groupNumbers as drawn (0 off in Graphics: Original)

    // Gamepad (platform/gamepad.hpp, docs/gamepad.md). The layer sends synthetic mouse events (output pixels) through
    // handleEvent plus these calls. While gamepad input is on, the left click follows the Original scheme (select /
    // smart order, as the touch scheme) whatever Settings::controls says - only for the clicks (the keys keep the mouse
    // scheme's table) - and the real pointer's fullscreen edge scrolling is off.
    void setGamepadInput(bool on) { gamepadInput_ = on; }
    bool gamepadInput() const { return gamepadInput_; }
    // The sidebar while a gamepad is the active device: 0 = as for the mouse, 1 = translucent (the PS1's map focus;
    // Enhanced panel and the classic sidebar alike), 2 = solid (panel focus). Presentation only.
    void setGamepadSidebar(int mode, bool panel = false) { padSidebar_ = mode; padPanel_ = panel; }
    // The ally call wheel. Touch supplies output pixels, a pad supplies a stick direction.
    bool mapPingsAvailable() const;
    bool humanPingsAvailable() const;
    bool allyOrdersAvailable() const;
    bool allyOrdersOpen() const { return allyMenu_.side >= 0; }
    bool openAllyOrders(float x, float y);
    void allyPanelDirection(int d);
    void allyPanelConfirm(bool confirm);
    void allyPanelTouch(const SDL_Event& ev, float x, float y);
    bool openPingWheel(float x, float y, bool pad);
    bool padPingOpen() const { return ping_.source == PingSource::Pad; }
    void movePingWheel(float x, float y);
    void stepPingWheel(int delta);
    void finishPingWheel(bool confirm);
    void gamepadCancel();            // B: placement / attack-move / click mode first, else deselect
    void gamepadCycleCursorMode();   // X: normal -> repair -> sell -> normal (PS1 Square)
    void gamepadKeyAction(KeyAction a);  // a KeyAction bound to a button (as its key; AttackMove arms it)
    bool gamepadArmAttackMove();     // the ring's Attack-move: as the A key (needs a selection)
    bool attackMoveArmed() const { return attackMoveArmed_; }
    void gamepadForceMove(float x, float y);  // the ring's Force move: the selected units move to that point
    bool gamepadRepeatBuild();       // R3 / the ring: +1 of the last picked unit (or building) type
    void gamepadScroll(float vx, float vy, double dt);  // right stick: -1..1 of the scroll speed for dt seconds
    // The radar highlighted in the gamepad's panel: the left stick moves the view at the map's scale (full tilt crosses
    // the whole map in about 2 s; at least 3x the normal scroll speed) - owner 2026-12-06: normal speed was too slow.
    void gamepadRadarScroll(float vx, float vy, double dt);
    void gamepadRadarFocus(bool on);
    void gamepadRadarZoom(bool in);
    void gamepadRadarConfirm();
    void gamepadZoom(float factor);  // triggers: around the battlefield's centre (Enhanced / 3D)
    bool gamepadOverObject(float x, float y);  // a unit or building drawn under the point (the cursor slows)
    void gamepadCentreSelection() { centreOnSelection(); }
    bool anyOwnUnitSelected() const { return anyUnitSelected(); }
    // Panel mode: the sidebar's items in output pixels (icons, buttons, tabs, the radar) as laid out last frame.
    struct PadItem {
        enum Kind { Icon, Button, Tab, Radar, Strip } kind = Icon;
        SDL_FRect r{};
        int strip = 0;  // Original: 0 the building strip, 1 the unit strip
    };
    std::vector<PadItem> gamepadPanelItems();
    int gamepadPanelTab() const;     // Enhanced: the open tab (0..3); Original: -1
    void gamepadSwitchTab(int dir);  // Enhanced: the next (1) / previous (-1) tab with something in it
    void gamepadScrollPanel(float x, float y, int dir);  // the list under (x, y) one row up (dir < 0) / down
    bool gamepadPlacing() const { return touchPlacing() || cursorMode_ != 0; }
    float gamepadUiScale() const;    // output pixels per UI point for the gamepad's overlays
    bool gamepadClassic() const { return classicUi(); }
    // The build ring (gamepad RB held; docs/gamepad.md "Build ring"): the sidebar's lists by page (render::Sidebar::
    // ringItems), a click on one of them / the starport's PURCHASE through the same dispatch as the panel's mouse click
    // (`mod` = the keyboard modifiers that click would carry: Ctrl = one fewer in the Extended queue), and one slot's
    // icon drawn like the panel's (Graphics: Original: the original strip's icon at the classic scale).
    bool gamepadFieldOrders() const { return fieldOrders(); }
    float gamepadRingTop() const;
    render::BuildRingSite gamepadRingFocus(int from, int dir) const;
    void gamepadMarkProducer(const render::BuildRingSite& site);
    std::string gamepadProducerTitle(const render::BuildRingSite& site, int unit, std::string& shared) const;
    bool gamepadCanSetPrimary(const render::BuildRingSite& site, int unit) const;
    void gamepadSetPrimary(const render::BuildRingSite& site, int unit);
    std::vector<render::BuildRingItem> gamepadRingItems(render::BuildRingPage p, const render::BuildRingSite& site = {});
    void gamepadRingClick(const render::BuildRingItem& it, int button, SDL_Keymod mod);
    bool gamepadRingPurchase();
    std::string gamepadStarportStatus() const;
    // RB released over a ready building: its placement starts (the panel's left click on it); false otherwise.
    bool gamepadRingBeginPlacement(const render::BuildRingItem& it);
    SDL_FPoint gamepadRingIconSize() const;  // output pixels
    void gamepadDrawRingIcon(const SDL_FRect& rc, const render::BuildRingItem& it, bool hot);
    std::string gamepadRingName(const render::BuildRingItem& it) const;  // UTF-8
    std::string gamepadRingCost(const render::BuildRingItem& it) const;
    int gamepadCredits() const;

    // Phone layout (Settings::touchLayout; render/phone_hud.hpp, docs/ios.md "Phone layout"):
    // decided per frame in layout() (Enhanced / 3D only).
    bool phoneLayout() const { return phone_; }
    bool phoneHidden() const { return phone_ && phoneHidden_; }  // Hide UI: only the show tab
    SDL_FRect phoneSafeArea() const { return safe_; }  // output pixels
    float phoneIconPx() const;                          // the UI size's icon size in output pixels
    float phoneAlpha() const;                           // HUD opacity (fades when idle)
    render::UiSkin* phoneSkin() const;
    void touchActivity();                               // a finger went down: the HUD wakes up
    int touchQuickType(float x, float y) const;         // a quick-build icon's unit type there, -1
    bool touchQuickPinned(int type) const;
    void touchTogglePin(int type);
    // A horizontal swipe from (x0, y0) by dx: on the drawer tab / right edge (left: open) or the
    // open drawer (right: close). True when it acted.
    bool touchSwipe(float x0, float y0, float dx, float dy);

    // Classic view (Settings::classicView, docs/enhanced-graphics.md "Classic view"): Enhanced /
    // 3D only - the battlefield drawn in the original 1998 graphics (original tiles, pixel-exact
    // sprites, Classic effects and shroud, the original selection overlay) while the key is held
    // (Hold) or until it is pressed again (Toggle). Render only: the world, camera, selection and
    // orders are untouched. press(true/false) = the Tab key / the touch "1998" button down / up.
    bool classicPeekAvailable() const {
        return appliedGraphics_ != Settings::Graphics::Original && settings_.classicView != Settings::ClassicView::Off;
    }
    void classicPeekPress(bool down);
    bool classicPeek() const;

private:
    // "Drag scrolling: Push" (Settings::dragScroll; C&C style): the right-button drag scrolls toward the pointer's offset.
    // "Health bars: Selected + hover" (Settings::HealthBars::Hover): the unit or building under the pointer on the
    // battlefield (picked as a click picks it; not under the shroud, no cloaked enemy); -1 / -1 = none.
    void hoveredObject(int& unitSide, int& unit, int& buildingSide, int& building) const;
    bool pushDragScroll() const { return settings_.dragScroll == Settings::DragScroll::Push; }
    // "Drag scrolling: Off": a right-button drag never moves the map and stays a click (deselect / order).
    bool noDragScroll() const { return settings_.dragScroll == Settings::DragScroll::Off; }
    bool originalControls() const { return touchInput_ || gamepadInput_ || settings_.controls == Settings::Controls::Original; }
    // Window point -> the battlefield coordinates handleEvent uses (Original: game pixels
    // below the options bar); false when (x, y) is not on the battlefield.
    bool toBattlefield(float& x, float& y) const;
    void zoomAround(float factor, float mx, float my);  // wheel / pinch zoom around a view point
    bool touchInput_ = false;
    bool gamepadInput_ = false;
    int padSidebar_ = 0;  // setGamepadSidebar
    bool padPanel_ = false;  // Y opens the full list even in Field orders
    SDL_Texture* padSideTex_ = nullptr;  // Original: the map under the sidebar column (translucent sidebar)
    int lastBuildType_ = -1;
    render::BuildRingSite lastFactory_;
    bool lastBuildBuilding_ = false;
    // Phone layout state (render/phone_hud.hpp).
    bool phoneWanted(int ptW, int ptH) const;
    void layoutPhone(int ptW, int ptH);
    void renderPhoneUi(game::World& world);
    void veteranInfo(const game::Unit* hover, float messageBottom);
    int veteranFocus_ = -1;
    std::uint32_t veteranBorn_ = 0;
    Uint64 veteranSince_ = 0;
    bool phoneMouseDown(float x, float y, int button, BuildInput input);  // true when the HUD took the press
    void phoneSidebarAction(int kind);                   // auto-close the drawer while placing / targeting
    bool sidebarLive(float x, float y) const;            // the sidebar is drawn (phone: drawer open) and under (x, y)
    void saveQuickBuild();
    std::unique_ptr<render::PhoneHud> hud_;
    bool phone_ = false, phoneHidden_ = false, phoneDrawer_ = false, phoneReopen_ = false;
    int phoneRadar_ = 0;  // 0 small, 1 large, 2 off
    SDL_FRect safe_{};
    Uint64 hudActiveNs_ = 0;
    bool hudIdleForced_ = false, hudAwakeForced_ = false;  // screenshots: --sidebar-page idle / awake
    bool placeForced_ = false;  // screenshots: --sidebar-page place (a footprint without a finished building)
    bool quickResort_ = false;    // re-sort the quick-build strip now (a pin changed)
    std::vector<int> quickPins_;
    std::unordered_map<int, int> quickCounts_;
    void createWorld();
    // Graphics mode (Settings::graphics): Original = 1x sprites/tiles, original selection
    // overlays and the original sidebar (ClassicSidebar); Enhanced = HQ sprites + modern panel.
    void syncGraphics();
    void logModelCoverage() const;  // Graphics: 3D: types without a model (syncModels)
    void syncVisuals();  // Enhanced art pack + effects (Settings::artPack / effects)
    void syncTerrain();  // the tile atlas + the Enhanced designed terrain (Settings::terrain2d)
    // 3D mode (docs/3d-mode.md): creates / drops the 3D renderer for Settings::graphics ThreeD;
    // without SDL_gpu the session stays Enhanced (logged once).
    void sync3d();
    void syncModels();
    float textureZoom() const;
    // The 3D renderer while it draws the battlefield (nullptr in 2D and during the classic view,
    // which shows the 2D original view; input then maps through the 2D camera too).
    render3d::Renderer3D* view3d() const { return classicPeek() ? nullptr : r3d_.get(); }
    bool use3d() const { return view3d() != nullptr; }
    // Battlefield view pixel -> world pixel: the 2D camera, or a 3D pick (units: snap to a unit
    // drawn under the point; else the terrain point).
    void screenToWorld(float sx, float sy, float& wx, float& wy, bool units = true) const;
    // World beyond the map (3D Reimagined; docs/3d-mode.md): shown? (the camera margin); the red cross.
    static constexpr float kSurroundScroll = 5 * 32.0f;  // world px the 3D view may go past a map edge
    bool surroundWanted() const;
    bool cameraBeyond() const;
    bool beyondMap(float sx, float sy) const;
    bool shroudFadeWanted() const;  // Shroud = Soft (Enhanced / 3D): the reveal dissolve (render/soft_shroud.hpp)
    bool naturalGradeWanted() const;  // Realistic grade (3D Reimagined; docs/3d-mode.md): shown?
    void markOutside(float sx, float sy, bool click);
    // Scrolls the view by (dx, dy) world pixels along the screen axes (3D: turned by the yaw).
    void panView(float dx, float dy, bool keepSpeed = false);  // keepSpeed: keys / edges / trackpad scroll slide along a 3D map edge at full speed
    bool mapScreenBox3d(float& minx, float& maxx, float& miny, float& maxy) const;
    void camera3dCentreRange(render::PanRange& rx, render::PanRange& ry) const;
    // Trackpad scrolling (issue #9; render/scroll_input.hpp). trackpadWheel: is this wheel event a trackpad's
    // (per Settings::scrollDevice; Auto classifies and logs changes at debug level). Two-finger scroll then pans
    // (panByScroll, view pixels of the event's x / y) and, with the right button held, zooms (a right button + scroll
    // is a gesture: no deselect / order on release). Pinch zooms around the cursor.
    bool trackpadWheel(const SDL_MouseWheelEvent& w);
    void panByScroll(const SDL_MouseWheelEvent& w);
    void pinchZoom(float scale);
    render::ScrollClassifier scrollClass_;
    void refreshBoxAnchor();
    // 3D: unit (pixel position) is inside the view-pixel box.
    bool unitInScreenBox(const game::Unit& u, float x0, float y0, float x1, float y1) const;
    bool classicUi() const { return appliedGraphics_ == Settings::Graphics::Original && classic_ != nullptr; }
    bool handleClassicEvent(SDL_Event& e);  // Original UI input; translates map events to map coords
    void classicAction(const render::ClassicAction& a, BuildInput input);
    void beginPlacement(int type);
    bool buildingIconClick(int type, bool cancel, BuildInput input = {});
    // A unit icon click from either sidebar: the original pick / cancel orders, or with
    // Settings::productionQueue Extended the counted queue (re/notes/economy.md §10).
    void unitIconClick(int type, bool cancel, int target, BuildInput input = {});
    void sidebarAction(const render::SidebarAction& act, int target = game::kNoIndex, BuildInput input = {});
    void commandAction(const render::CommandAction& action);
    void repairGroup(game::RepairGroup group, const SDL_FRect* box = nullptr);
    bool repairBoxEnabled() const { return cursorMode_ == 2 && (!originalControls() || touchInput_ || gamepadInput_); }
    void classicMapClick(float mx, float my);  // repair / sell / weapon-target cursor modes
    void drawPlacement(const game::World& world);
    // "Construction: On site" (session_sites.cpp). The rule brings its own building animation: the crane, by the work done.
    Settings::BuildingPlacement buildingAnimation() const {
        return world_ && world_->onSite() ? Settings::BuildingPlacement::Site : settings_.buildingPlacement;
    }
    void pressSite(float x, float y);
    void releaseSite(float x, float y);
    void sitePlaced();
    bool cancelSiteAt(float mx, float my);
    bool nothingSelected() const;
    void groundMark(float x0, float y0, float x1, float y1, SDL_FColor fill, SDL_FColor line);
    void groundLabel(Ui& ui, float x, float y, float above, const std::string& text, SDL_Color colour);
    void drawSites(Ui& ui, const game::World& world);
    void drawWallDrag(Ui& ui, const game::World& world);
    void onSiteDemo(game::World& world, bool beforeTicks);  // screenshots
    void onSiteInputCheck();                                 // D2K_INPUT_CHECK=onsite
    bool wallDrag_ = false;  // the button is held: a wall line from this cell to the pointer
    int wallX_ = 0, wallY_ = 0;
    bool rightPressIdle_ = false;  // nothing was selected when the right button went down
    void unitResponse(bool order);
    void unitVoice(int type, bool order);  // one unit type's select / order voice (speech queue)
    // Sounds (re/notes/audio.md): the original's channel rules through game::SoundSystem.
    int sfxVolume() const;                 // SFXVolume 0..100 from the settings
    int sampleOf(const game::SoundEvent& ev) const;
    void playSoundEvents(const game::World& world);
    void queueSpeech(int sample, bool queue, int throttle = 0, int priority = 0);
    game::SoundSystem& speech();  // the speech queue: the shared one in a half of a split screen, else snd_
    game::SoundView soundView() const;
    void playDropInSounds(const game::World& world, const render::Effects& fx);  // drop-in landings (3D)
    void selectInRect(float x0, float y0, float x1, float y1, bool additive);
    // Original mouse scheme (HandleBattlefieldClick 0x4433a0, left button released).
    void originalLeftClick(float sx, float sy);
    // skipEconomy: "Box select harvesters: No" (render/selection.hpp skipEconomyUnits; the touch / gamepad box only).
    bool originalBoxSelect(float x0, float y0, float x1, float y1, bool additive, bool skipEconomy = false);  // SelectAllUnitsInArea 0x4a5ae0
    void deselectAll();
    bool anyUnitSelected() const;
    // The battlefield hotkeys (keybindings.hpp, the one key table): the key's action; false = not handled here.
    KeyContext keyContext() const;
    // The in-game Key bindings page is waiting for a key / asking about a conflict: the battlefield keys stay quiet.
    bool keyCaptureActive() const { return pauseOptions_ && pauseKeysOpen_ && pauseKeyEditor_.busy(); }
    bool doHotkey(KeyAction a);
    void centreOnSelection();  // Home: the selected units (else buildings), CenterViewportOnSelectedUnits 0x4a5c00
    void centreOnBase();       // H: the primary construction yard, CSide_46CF10_HKEY_BattleFieldPos 0x46cf10
    void selectNextUnit();     // N: SelectNextUnit 0x4a5de0, then centre on it

    std::pair<int, int> placementTile(float sx, float sy) const;
    render3d::TexCaps modelCaps() const;
    bool centreFromMinimap(float sx, float sy);
    SDL_FRect radarToolRect(int button) const;
    int radarToolAt(float x, float y) const;
    void drawRadarTools();
    bool handleRadarEvent(const SDL_Event& e);
    bool minimapPoint(float sx, float sy, float& wx, float& wy) const;  // minimapLive + inside the minimap
    // The radar works (World::radarActive): the radar shows objects and takes orders.
    void updateMinimap(const game::World& world, int side, bool blank);
    bool radarOn() const;
    // The radar box moves the camera: a working radar, or Settings::minimapNav ("Minimap without
    // radar: Navigate", not original) - then the terrain alone is shown and orders stay radar-only.
    bool minimapLive() const;
    // Minimap without radar resolved for the current graphics mode (Settings::minimapNavigates).
    bool minimapNavigate() const;
    // Graphics: 3D: the ground footprint of the visible battlefield (0..viewW_ x 0..viewH_ seen by
    // the eased 3D camera, on the plane through the look-at point), world pixels, clipped to the
    // map - the minimap's view frame. False when not in 3D (the 2D rectangle applies).
    bool viewFootprint3D(std::vector<SDL_FPoint>& poly) const;
    // Places the 3D view so the ground point under the visible battlefield's centre is (wx, wy),
    // keeping zoom / yaw / tilt (2D: cam_ centred on it, as before).
    void centreViewOn(float wx, float wy);
    // The compact column always reserves camera clearance at the map edge.
    // Below short build lists, pointer input can also use the extra rendered strip.
    bool compactSidebar_ = false;
    bool fieldOrders() const { return compactSidebar_ && settings_.fieldOrders() && !padPanel_; }
    int mapInputWidth() const { return compactSidebar_ ? outW_ : viewW_; }
    bool inMapColumn(float x, float y) const { return x < mapInputWidth() && !productionMenu_.contains(x, y) && (!compactSidebar_ || !overUi(x, y)); }
    render::PanelCorner panelWorldCorner() const;  // 2D box selection
    bool overUi(float x, float y) const;  // Enhanced panels and top plates
    // Control group 1..10: select its units, or (assign) make the selection the group.
    void controlGroup(int grp, bool assign, bool add = false);  // add: Shift (Modern) - keep the selection
    void syncUiArt();
    void layout();
    // The Esc menu's pages on a phone (GitHub #109): the whole safe area at touch sizes, instead of the desktop box whose
    // sizes follow the window's pixels. d = output pixels per dp times the UI scale; sets the label size (16 dp).
    struct PhoneMenu {
        float d = 1;
        SDL_FRect box{};
    };
    PhoneMenu phoneMenu(Ui& ui) const;
    // Its panel with the title and a grid of n buttons (the first across, the others in two columns); returns their rects.
    std::vector<SDL_FRect> phoneMenuButtons(Ui& ui, const std::string& title, const std::string& sub, int n) const;
    void drawPauseMenu(Ui& ui);
    void drawPauseBox(Ui& ui, const PauseGrid& g);
    // Split screen (session_split.cpp): the menu of the player who opened it; the other half meanwhile.
    void drawSplitPauseMenu(Ui& ui);
    void drawSplitHeld(Ui& ui);
    void drawPadLost(Ui& ui);
    void drawSplitEnd(Ui& ui);
    double endClock_ = 0;   // split screen: seconds since this half's game ended, again from 0 when both have ended
    bool endBoth_ = false;
    // The battle stands still (menu, tactical pause; split screen: also the other half's).
    bool battleHeld() const;
    void drawPauseOptions(Ui& ui);
    // Live adjust mode ("Adjust on the battlefield", 0.0.4; not original): the in-game options hide, the paused
    // battlefield shows undimmed with a compact bar at the bottom (display adjustments, 3D colour grade, effects
    // intensity, Reset to the values on opening, Done / Esc back to the options page). Enhanced / 3D only.
    void openLiveAdjust();
    void drawLiveAdjust(Ui& ui);
    void drawPauseBriefing(Ui& ui);  // the mission briefing (the original's RECAP page)
    void openBriefing();
    void buildBriefing();
    bool hasBriefing();              // campaign / custom mission with briefing text
    std::string recapFile() const;   // IG<h><n>MIS, "" = none (skirmish)
    void openSlots(bool saving);
    void drawPauseSlots(Ui& ui);
    void drawEndPrompt(Ui& ui);
    // Original graphics: the original in-game pages (InGamePages) instead of the modern menu.
    void drawOriginalMenu(Ui& ui);
    void ensurePages(Ui& ui);

    SDL_Renderer* r_;
    std::unique_ptr<GameData> data_;
    Settings& settings_;
    Audio* audio_;
    SoundBank* sounds_;
    SessionConfig cfg_;
    game::SoundSystem snd_;
    void requestSpeech(int sample, bool queue, int throttle, int priority, std::uint32_t ticks);
    std::unique_ptr<ChannelOutput> out_;

    std::unique_ptr<render::ArtPack> artPack_;  // before the caches that point at it
    std::vector<std::uint8_t> redesignedTypes_;  // per building type: redesigned art (prepareLighting)
    std::vector<std::uint8_t> redesignedUnitTypes_;  // per unit type: the same
    std::string appliedArtPack_;
    // The rendered pack's fx_weld anchors (2D Enhanced: weld flashes in the redesigned works).
    render::PackAnchors packAnchors_;
    // Particle density of the Modern effects' continuous emitters by the Quality preset (Low: phones).
    float effectDetail() const {
        return settings_.msaa <= 1 && !settings_.hdr ? 0.45f : settings_.msaa == 2 ? 0.7f : 1.0f;
    }
    const render::EffectAnchors* packAnchors2D() const {
        return appliedGraphics_ == Settings::Graphics::Enhanced && !packAnchors_.empty() ? &packAnchors_ : nullptr;
    }
    // Enhanced production icons (syncUiArt): the chosen art pack, or the first installed one.
    std::unique_ptr<render::ArtPack> uiArtPack_;
    std::string appliedUiPack_ = "-";
    Settings::IconStyle appliedIcons_ = Settings::IconStyle::Redesign;
    std::unique_ptr<render::TileAtlas> atlas_;
    // Decoration props (docs/decoration-props.md): the map's props with art (syncTerrain), their 2D sprites.
    render::decor::Layer decor_;
    std::unique_ptr<render::decor::Sprites> decorSprites_;
    int decorMode_ = -1;  // 0 none (Original / off), 1 Enhanced 2D sprites, 2 3D models
    const game::World* decorWorld_ = nullptr;
    void syncDecor(bool enhanced, bool flat);
    std::unique_ptr<render::SpriteCache> sprites_;
    std::unique_ptr<render::MapRenderer> mapRenderer_;
    std::unique_ptr<render::Minimap> minimap_;
    std::unique_ptr<render::TextRenderer> text_;
    // Enhanced in-game UI (docs/enhanced-graphics.md "In-game UI"): materials, radar block and
    // top plates, production panel (icons from iconSprites_: HQ + the UI art pack).
    std::unique_ptr<render::UiSkin> skin_;
    std::unique_ptr<render::CommandPanel> command_;
    std::unique_ptr<render::SpriteCache> iconSprites_;
    std::unique_ptr<render::Sidebar> sidebar_;
    render::ProductionMenu productionMenu_;
    render::ProducerStrip producers_;
    SDL_FRect productionFootprint(const game::Building& b);
    void drawProductionMenu();
    // The one-time Field orders hint (Settings::fieldOrdersHintShown): the first game a player starts with Field orders.
    void drawFieldOrdersHint();
    bool fieldHintHit(float x, float y) const;
    std::unique_ptr<render::SpriteCache> uiSprites_;
    std::unique_ptr<render::ClassicSidebar> classic_;
    Settings::Graphics appliedGraphics_ = Settings::Graphics::Original;
    // Original UI click mode (DAT_00516438): 0 none, 2 repair, 3 sell, 4/5 pick a target for
    // the ornithopter / death hand (weaponBehaviour_).
    int cursorMode_ = 0, weaponBehaviour_ = -1;
    int mapTop_ = 0;  // battlefield top in output pixels (the original options bar)
    float rawMouseX_ = 0, rawMouseY_ = 0;
    std::unique_ptr<game::World> world_;
    // Cursor: last choice (kept while the left button is held) and this frame's view scroll
    // (direction -1/0/1 and whether the view is clamped at that edge) for the scroll arrows.
    render::Cursor lastCursor_ = render::Cursor::Arrow;
    int scrollDx_ = 0, scrollDy_ = 0;
    bool scrollBlockedX_ = false, scrollBlockedY_ = false;

    render::Camera cam_;
    // 3D mode: renderer + the wanted yaw / tilt (radians); the view centre and zoom come from cam_.
    std::unique_ptr<render3d::ModelRenderer> models3d_;  // before r3d_ (which points at it)
    std::string appliedModels_;
    // The art-pack folders behind the 3D choices (file system scans: looked up when the choice changes, not
    // every frame - a pack installed during a game is picked up by the next game).
    std::string modelPackKey_, modelPackPath_, modelOverlayPath_;
    std::string modelPrevKey_, modelPreviousPath_;  // Settings::modelVersion = Previous: the models-previous pack
    bool modelPrevWanted_ = false;
    std::string atlasPrevious_, prev2dPath_;
    bool prev2dKnown_ = false;  // the previous pack the Enhanced 2D model atlases were made with ("" = none)
    std::string threeDPackFor_, threeDPackName_;
    bool threeDPackKnown_ = false;
    std::unique_ptr<render3d::Renderer3D> r3d_;
    // setAsyncModels: the models being read (declared after models3d_ / r3d_: joined first on destruction).
    bool asyncModels_ = false;
    double lastCycleSeconds_ = 0;  // the day / night cycle clock at the last frame (Settings::cyclePhase)
    // (a shared_ptr: its deleter is made in session.cpp, where ModelRenderer is complete)
    std::future<std::shared_ptr<std::unique_ptr<render3d::ModelRenderer>>> modelsJob_;
    std::string modelsJobKey_;
    bool modelsAfterWorld_ = false;  // syncModels ran before the world existed: again after createWorld
    bool threeDFailed_ = false, snapCamera_ = true, middleDrag_ = false;
    // GPU failures (render3d/gpu.hpp, issue #3): render3d::gpuFailures() when the 3D renderer was made; more since
    // then (a failed submission) or the models' pipelines failing drop Graphics: 3D for this game (Enhanced) with a
    // one-time message (takeNotice).
    int gpuFailuresAt3d_ = 0;
    std::string notice_;
    // Enhanced "Terrain: Designed" (render3d/terrain_bake.*): the baked terrain chunks.
    std::unique_ptr<render3d::TerrainBaker> baker_;
    std::unique_ptr<render3d::InfantryAtlas> infantryAtlas_;
    std::unique_ptr<render3d::MachineryAtlas> machineryAtlas_;
    int machineryAtlasSamples_ = 0;
    int infantryAtlasSamples_ = 0;  // 0 until we try the current pack and quality
    bool bakerFailed_ = false;
    // Time of day / Modern lighting (render/lighting.hpp; Enhanced / 3D only): this frame's light,
    // the lamps on units and buildings, bloom. prepareLighting sets them up for the frame (view =
    // the ground rectangle shown, world px); false = the old light (nothing to do).
    render::SceneLight light_;
    std::unique_ptr<render::SceneLights> sceneLights_;
    std::unique_ptr<render::Bloom> bloom_;
    std::unique_ptr<render::Hdr> hdr_;  // the HDR tone map (Settings::hdr; render/hdr.*)
    render::Hdr* hdrIfOn();             // hdr_ when HDR rendering is on and available, else nullptr
    bool prepareLighting(const game::World& w, double& seconds);
    void prepareLamps(const game::World& w, double seconds, bool threeD, const float view[4]);
    std::string appliedTerrainKey_;
    float camYaw_ = 0, camTilt_ = 0.7f;
    bool tiltAbsolute_ = false;  // a scripted / explicit tilt: Tilt with zoom does not apply
    float tiltZoomDelta() const;
    float clampManualTilt(float t) const;
    // Zoom-out limit (Settings::zoomLimit; render/zoom_limit.hpp): the 3D tilt cap, the shown 3D tilt at a zoom, the
    // smallest zoom the limit allows (view px per world px; 0 = no limit), the player's zoom floor (the view's own
    // minimum and the limit) and the per-frame clamp (keeps the view centre).
    float maxShownTilt() const;
    float shownTiltAt(float zoom) const;
    float zoomLimitMin() const;
    float minZoom() const;
    void enforceZoomLimit();
    // Classic view: the original-graphics battlefield, built on first use and kept while the
    // session lives (instant afterwards): the original tile atlas, a 1x sprite cache (no art pack)
    // and a MapRenderer set up like Graphics: Original; drawn at 1 world pixel per texel into
    // peekTarget_, then scaled to the Enhanced zoom (nearest / pixel-art filtering).
    void ensureClassicPeek();
    void drawClassicPeek(const game::World& world, const game::Scenario& s, int viewW, int viewH);
    void drawClassicPeekLabel();
    std::unique_ptr<render::TileAtlas> peekAtlas_;
    std::unique_ptr<render::SpriteCache> peekSprites_;
    // Graphics: 3D with the PS1 models: the original sprites (no art pack, the built-in Scale2x like Enhanced's
    // "upscaled" art) for the types the disc has no model for (docs/3d-models.md); made on first use.
    std::unique_ptr<render::SpriteCache> originalSprites_;
    std::unique_ptr<render::MapRenderer> peekMap_;
    SDL_Texture* peekTarget_ = nullptr;
    bool peekHeld_ = false, peekToggled_ = false, peekWasOn_ = false;
    Uint64 lastRenderNs_ = 0;
    // 3D resolution (Settings::resolution3d; platform/resolution3d.hpp): the Auto scale, and this
    // frame's CPU work for it (update() start .. the 3D view drawn).
    Resolution3D res3d_;
    Uint64 updateStartNs_ = 0, frameCpuNs_ = 0;
    // Order feedback (render only): the original's cursor puffs (Graphics: Original) / modern
    // markers (Enhanced, 3D); flickerClock_ counts the attack-order flicker down at the original's
    // 60 drawn frames per second whatever the display rate.
    render::OrderFeedback orderFeedback_;
    double flickerClock_ = 0;
    enum class Feedback { Move, AttackGround, AttackUnit, AttackBuilding, RadarMove, AttackMove, RadarAttackMove };
    void orderFeedback(Feedback kind, float wx, float wy, int targetSide = -1, int targetIndex = -1);
    // Minimap / radar order (Original controls: left click with units selected, like the original
    // radar; Modern controls: right click; Ctrl: force attack). Returns true when an order went out.
    bool minimapOrder(float wx, float wy, bool smart);
    // Attack-move (not original; Settings::attackMove, game/attack_move.cpp): A held (both control
    // schemes) or pressed once before the click (Modern controls, like StarCraft; Esc / a right
    // click / the order click ends it). attackMoveClick: the order for a battlefield click at world
    // (wx, wy) - an enemy under the cursor is attacked as usual, anything else is an attack-move to
    // the cell. attackMoveHeld: the A key is down now (the keyboard state, so focus loss clears it).
    bool attackMoveArmed_ = false;
    bool rallyArmed_ = false;  // (rallyArmed())
    bool attackMoveHeld() const;
    bool attackMoveActive() const;
    bool attackMoveClick(float wx, float wy);
    // Shift-queued orders (not original; game/order_queue.cpp): Modern controls (mouse) + Settings::shiftQueue + Shift
    // held. queueOrdersFrom / queueOrdersEnd bracket an order click: the unit orders it queued become list steps.
    bool shiftQueueHeld() const;
    std::size_t queueOrdersFrom() const;
    void queueOrdersEnd(std::size_t from, bool queue);
    // Target lines (not original; render/target_lines.hpp; Settings::targetLines, Enhanced / 3D): drawn for the
    // selected units; full strength while Shift is held or a unit has a list, else for a moment after an order.
    Uint64 targetLinesOrderNs_ = 0;  // when the last order was given (the lines fade after it)
    void drawTargetLines(const std::function<bool(float, float, float&, float&)>& toScreen, float zoom);
    int playerSide_ = 0;  // the local viewer's side (multiplayer: one of the human sides)
    // Lobby rules (docs/multiplayer.md): a multiplayer game takes every option that changes the
    // simulation from its start (GameStart::mp / World::mpRules), never from this machine's
    // settings; single player reads the settings as before.
    bool mpGame() const { return world_ && world_->multiplayer(); }
    // The lobby rule "Sync day/night" of this network game / replay (game::kDayNightOff = each player's own setting).
    int syncedDayNight() const;
    // Networked game (Phase B): ticks via NetSession, local side only, chat, waiting / desync banner.
    bool netGame() const { return net_ != nullptr; }
public:
    std::uint32_t gameTicks() const { return world_ ? world_->gameTicks() : 0; }
    bool isNetGame() const { return net_ != nullptr; }
    std::shared_ptr<NetGame> netConnection() const { return net_; }  // (App: kept after the match for "Back to lobby")
    bool isReplay() const { return replay_ != nullptr; }
private:
    void stepSimulation(double dt);
    void simulateTick(game::World& world);  // one tick of it
    void netEvents();
    void updateEndMovie(net::NetSession& ns);  // Cutscenes: Together: the victory / defeat movie, then every human's "done" (session_net.cpp)
    void drawEndWaiting(Ui& ui);
    enum class EndMovie : std::uint8_t { None, Playing, Waiting, Done } endMovie_ = EndMovie::None;
    bool endMovieSent_ = false;
    Uint64 endMovieSince_ = 0;
    Movies* movies_ = nullptr;
    void drawNetOverlay(Ui& ui);
    bool handleChatEvent(const SDL_Event& e);
    // Phase C (session_net.cpp): stamped pause / resume (Space / Pause key, the menu), surrender, the
    // host's "drop player" button, co-op partner markers on the units a partner ordered, map pings
    // (Alt+click), and the network page of the Esc menu.
    void netRecordOrders();
    void drawNetMarkers(Ui& ui, const std::function<bool(float, float, float&, float&)>& toScreen, float zoom);
    bool handleNetClick(const SDL_Event& e);
    void netTogglePause();
    bool netPausedHard() const;  // paused without the tactical-pause rule: no orders
    void drawNetPauseMenu(Ui& ui);
    struct NetMarker {
        int side = 0, unit = -1, player = 0;
        Uint64 until = 0;
    };
    std::vector<NetMarker> netMarkers_;
    struct NetPing {
        float x = 0, y = 0;  // map pixels
        int player = 0;
        Uint64 since = 0;
        net::PingMark mark{};
    };
    std::vector<NetPing> netPings_;
    enum class PingSource { None, Key, Alt, Pad, Touch };
    struct PingGesture {
        PingSource source = PingSource::None;
        SDL_Scancode key = SDL_SCANCODE_UNKNOWN;
        Uint64 since = 0;
        float x = 0, y = 0;  // press in output pixels
        bool radar = false, drawing = false, dragged = false;
        net::PingPoint anchor{};
        net::PingKind choice = net::PingKind::Point;
        ping::Stroke stroke;
    } ping_;
    struct AllyMenu {
        int side = -1, tileX = 0, tileY = 0;
        float screenX = 0, screenY = 0;
        int choice = 0, pressed = -1;
        std::optional<SDL_FingerID> finger;
    } allyMenu_;
    int lastAlly_ = -1;
    std::vector<int> computerAllies() const;
    AllyPanelLayout allyLayout() const;
    bool handleAllyEvent(const SDL_Event& ev);
    void drawAllyPanel(Ui& ui);
    void switchAlly(int step);
    void allyPointer(float x, float y, int action);
    bool pingMapPosition(float x, float y, float& wx, float& wy, bool& radar) const;
    Uint64 lastPingSound_ = 0;
    bool handlePingEvent(const SDL_Event& ev);
    bool pingTarget(float x, float y, net::PingPoint& point, bool& radar) const;
    bool startPing(PingSource source, float x, float y, SDL_Scancode key = SDL_SCANCODE_UNKNOWN);
    void drawPingWheel(Ui& ui);
    void showPing(NetPing p);
    void drawPingMarks(Ui* ui, const std::function<bool(float, float, float&, float&)>& project, float scale);

    struct NetButton {
        SDL_FRect r{};
        int action = 0;  // 1 drop player, 2 resume, 3 pause
        int player = -1;
    };
    std::vector<NetButton> netButtons_;
    Uint64 restartArmed_ = 0, leaveArmed_ = 0;  // split screen: Restart and Quit to main menu ask again too
    Uint64 surrenderArmed_ = 0;  // the menu's Surrender asks again within 3 s
    void renderFrame(Ui& ui);
    // D2K_INPUT_CHECK=1 (debug, input_check.cpp): scripted end-to-end check of the enter orders (repair pad / refinery)
    // through handleEvent and the 3D picking, per camera pose and controls scheme; the result is logged.
    void inputCheck();
    std::shared_ptr<NetGame> net_;
    struct NetNotice {
        std::string text;
        Uint64 until = 0;  // SDL_GetTicks ms
    };
    std::vector<NetNotice> netNotices_;
    // Co-op (session_coop.cpp; strategyfun and MrChaser, YouTube co-op stream; the owner): "Transfers to allies" - the
    // receiving side (transferSide_; the first allowed one when it is not), the cycling Give key's pending gift, the
    // notices (netNotices_, drawn by drawCoopNotices without a network game).
    int transferSide_ = -1;
    Uint64 giveDue_ = 0;
    std::string sideOwnerName(int side) const;
    std::vector<int> transferTargets(bool credits) const;
    int transferTarget(bool credits) const;
    std::vector<int> selectedTransferable() const;
    bool giveSelectedTo(int side);
    bool sendCreditsTo(int side, int amount);
    void giveKey();
    bool coopDropGive(float x0, float y0, float x1, float y1);
    void coopFrame();
    void coopAfterTick(const game::World& world);
    void drawCoopNotices(Ui& ui);
    // Co-op awareness (session_coop.cpp; presentation only): the allies' views this frame.
    struct Partner {
        int player = 0, side = 0;
        std::string name;
        int placeType = -1, placeX = 0, placeY = 0;
        float camX = 0, camY = 0, camW = 0, camH = 0;
    };
    std::vector<Partner> partners_;
    bool demoPinged_ = false;
    SDL_Color sideRgb(int side) const;
    SDL_Color pingColour(int player) const;
    std::string pingName(int player) const;
    void updatePartners();
    void coopPing(float wx, float wy, const net::PingMark& mark = {});
    bool coopRadarPoint(float sx, float sy, float& wx, float& wy) const;  // the minimap / the original radar under a screen point
    void drawPartnerPlacements(Ui& ui, const game::World& world);
    void drawPartnerPings(Ui& ui, const std::function<bool(float, float, float&, float&)>& toScreen, float zoom);
    void drawPartnerMinimap(const std::function<bool(float, float, float&, float&)>& toMinimap, float scale);
    std::string netBanner_;  // persistent: desync / game over
    // Mesh / delay / pause rules / saves (session_net.cpp): Tab shows the players with their ping; a stamped save
    // is written by every peer after the same tick; the replay of the game is written when it ends.
    bool netBoard_ = false;
    void drawNetBoard(Ui& ui);
    void writeNetSave(int asker);
    std::vector<std::uint8_t> netStartWorld_;  // a resumed save: its world section (the replay's start)
    std::uint32_t netStartWorldVersion_ = 0;
    // The replay viewer (session_replay.cpp): speed (index into kReplaySpeeds; 0 = paused), reveal, the end.
    std::shared_ptr<game::Replay> replay_;
    std::unique_ptr<game::ReplayPlayer> replayPlayer_;
    int replaySpeed_ = 3;
    bool replayReveal_ = false;
    bool handleReplayEvent(const SDL_Event& e);
    void drawReplayBar(Ui& ui);
    double replaySpeedFactor() const;
    bool chatOpen_ = false;
    std::string chatText_;
    bool ruleExtendedQueue() const;
    bool ruleAttackMove() const;
    // The touch bar's Attack-move (coordinator 2026-12-10): always available in single player (Options -> Attack-move only
    // exists because the desktop A key collides with the original's alliance key); a multiplayer game keeps its lobby
    // rule (the World refuses the order otherwise).
    bool touchAttackMoveRule() const { return mpGame() ? ruleAttackMove() : true; }
    // Attack-move usable now: the rule, or an armed touch Attack-move under touchAttackMoveRule.
    bool attackMoveAllowed() const { return ruleAttackMove() || (touchInput_ && touchAttackMoveRule()); }
    // Modern mouse controls with "Attack-move confirm: Right click" (Settings::attackMoveConfirm; Slon, Discord 2026-12-18):
    // the attack-move (A then a click, or A held) is given by a right click (Shift: queued) and a left click cancels the
    // armed mode, like every other Modern order. Original controls, touch and gamepad (originalControls()) keep the left click.
    bool attackMoveOnRight() const {
        return !originalControls() && settings_.attackMoveConfirm == Settings::AttackMoveConfirm::RightClick;
    }
    bool ruleCheats() const;
    bool ruleTacticalPause() const;
    int ruleTicksPerSecond() const;
    // The outcome for the local viewer (multiplayer: its own side's).
    game::GameEnd myEndState() const;
    void cycleViewSide();  // F9 (multiplayer, all human sides local): show the next human side
    int placingType_ = -1;  // building type being placed (cursor footprint), -1 = none
    struct LogLine { std::string text; std::uint32_t until; };
    std::vector<LogLine> messageLog_;  // mission messages, shown ~400 ticks like the original
    double tickAccumulator_ = 0;  // model ticks owed (fraction = interpolation alpha)
    Uint64 last_ = 0;             // SDL_GetTicksNS of the previous update
    double fixedStep_ = 0;        // --record: fixed frame step (s), 0 = real time
    std::size_t artFillBytes_ = 0;  // the sprite cache's size up to which the art of the whole map is prepared (platform/sprite_budget.hpp)
    double cameraMoveT_ = 0;      // D2K_CAMERA_MOVE: seconds into the move
    std::uint64_t artPrefetchFrame_ = 0;  // render(): every few frames the world's art groups are queued
    float artPrefetchCamX_ = 0, artPrefetchCamY_ = 0;  // the camera at the last queueing (scroll-ahead prefetch)
    void applyCameraMove(double dt);
    void applyDemoClicks(double dt);  // D2K_DEMO_CLICKS (recordings, debug)
    double demoClickT_ = 0;
    // (mutable: the const picking helpers move the units to their drawn positions for a moment)
    mutable render::MotionInterpolator motion_;
    double flyerFadeClock_ = 0;
    render::FlyerFade flyerFade_;
    render::FogFade fogFade_;  // fog of war: enemy units / buildings fading in and out of sight (render/fog_fade.hpp)  // large maps: flights fade in / out (render/flyer_fade.hpp), stepped per drawn frame
    render::SmoothDrive drive_;  // Smooth driving (Settings::smoothDriving): drawn vehicle paths / facings
    // Smooth camera (Settings::smoothCamera; render/camera_smooth.hpp): inertia, eased zoom, glides.
    render::CameraSmoother camSmooth_;
    bool smoothCam() const { return settings_.smoothCamera; }
    bool touchPanning_ = false;
    render::ControlGroups groups_;  // Ctrl+N / N (multiplayer: this player's own, outside the World)
    int lastGroupKey_ = -1;      // Smooth camera: a control group key pressed twice centres on the group
    // Auto save (not original; GitHub #16): the game tick of the last autosave (UINT32_MAX = not yet counted), whether
    // the won-mission save was written.
    struct Awards {
        bool started = false, done = false;
        int localSide = -1;
        std::optional<awards::Battle> battle;
        std::filesystem::path file;
        awards::Mask announced, earned, kept;  // kept: written to the profile during the battle
        std::uint64_t until = 0;
        int notice = -1;
    } awards_;
    void beginAwards();
    void observeAwards();
    void drawAwards(Ui& ui);
    std::uint32_t lastAutoSaveTick_ = UINT32_MAX;
    bool autoSavedWon_ = false;
    void autoSaveTick();
    Uint64 lastGroupKeyNs_ = 0;
    // Minimap jumps / group centring: a short glide when near (Smooth camera, 2D), else a cut.
    void glideViewOn(float wx, float wy);
    // The units' drawn positions (render::MotionInterpolator::applyDrawn) while picking with them:
    // what is on screen is what gets selected (Enhanced / 3D).
    struct DrawnScope;
    bool pickDrawn() const { return appliedGraphics_ != Settings::Graphics::Original && settings_.smoothMotion; }
    // Fog of war (not original; game/fog.hpp, docs/fog-of-war.md): the viewer's sight of the last drawn frame, applied
    // to the World for each frame's draw only. On: a multiplayer game's lobby rule, else Settings::fogOfWar.
    game::FogOfWar fog_;
    bool fogDemo_ = false;  // D2K_FOG_DEMO
    bool fogOfWarOn() const;
    // What the fog of war hides at map pixel (wx, wy): an enemy unit out of sight, or an enemy building never seen as
    // it is. A click there acts as on the shroud (a move order; nothing selected, nothing targeted).
    bool fogHidesAt(int wx, int wy) const;
    void applyCameraSmoothing(double dt, float wantX, float wantY);
    void applyDemoInput(double dt);  // D2K_DEMO_INPUT (recordings, debug)
    double demoInputT_ = 0;
    std::uint8_t demoKeys_ = 0;      // D2K_DEMO_INPUT: held arrows (1 left, 2 right, 4 up, 8 down)
    std::FILE* cameraLog_ = nullptr; // D2K_CAMERA_LOG: per-frame camera CSV
    double cameraLogT_ = 0;
    // "Vehicle animation: Modern" (render-only hull motion, render/vehicle_motion.hpp); its clock in
    // game ticks (+ the fraction of the next one) as the effects' (-1 = restart).
    std::unique_ptr<render::VehicleMotion> vehicleMotion_;
    double vmClock_ = -1;
    // Wildlife (Settings::wildlife; render/wildlife.hpp): render-only animals; updateWildlife advances them for the
    // frame (view = the map rectangle seen, night = the lamps' strength, frameDt = real seconds since the last
    // frame) and returns them, nullptr when off. wildClock_: their clock (real seconds the battle has run).
    std::unique_ptr<render::Wildlife> wildlife_;
    double wildClock_ = 0;
    std::uint32_t wildTicks_ = 0;
    const render::Wildlife* updateWildlife(const game::World& w, const float view[4], float night, float frameDt);
    // Layout of the current frame.
    int outW_ = 0, outH_ = 0, viewW_ = 0, viewH_ = 0;
    float ppp_ = 1;  // output pixels per window point (layout(); >1 at Render resolution: Full on Retina)
    // Sets drawW_. In 3D the camera looks at the drawn area's centre and glides to a new look-at, so a width change (the
    // gamepad panel turning the sidebar solid / translucent) made the picture jump and slide back (owner, Apple TV):
    // a changed width snaps the 3D camera instead.
    void setDrawW(int w);
    int drawW_ = 0;  // drawn battlefield width: viewW_, or the whole window under a translucent panel  // outW_/outH_: the window's output pixels
    // Original graphics: the frame (battlefield + original UI) is drawn into classicTarget_ at
    // the game resolution (Settings::resolution) and scaled into present_ (window pixels).
    SDL_Texture* classicTarget_ = nullptr;
    // Enhanced minimap off: house logo fade-in counter (DAT_0051647c); starts faded in, fades in
    // again whenever the radar goes off.
    int radarFade_ = 0x41;
    int gameW_ = 640, gameH_ = 400;
    SDL_FRect present_{};
    void toGame(float& x, float& y) const;      // window output pixels -> game pixels
    void toGameEvent(SDL_Event& e) const;       // the same for a mouse event's coordinates
    SDL_FRect minimapArea_{};
    // Mouse interaction state: left = select (click or box), right = order (click) or pan (drag).
    bool dragging_ = false, rightMoved_ = false, leftDown_ = false, minimapDrag_ = false;
    bool repairDrag_ = false;  // the wrench owned this left press, even if its mode is cancelled mid-drag
    float rightPressX_ = 0, rightPressY_ = 0;  // where the right button went down (click vs drag tolerance)
    float leftX_ = 0, leftY_ = 0, mouseX_ = -10000, mouseY_ = -10000;  // map coordinates (below mapTop_)
    struct McvPress {
        int side = -1, index = -1;
        std::uint32_t born = 0;
        float x = 0, y = 0;
    } mcvPress_;
    float leftWX_ = 0, leftWY_ = 0;  // the selection box start on the ground (world px; refreshBoxAnchor)
    bool paused_ = false;
    bool testRestart_ = false;     // D2K_TEST_RESTART (renderFrame)
    Settings rulesRef_;            // the rules the running game uses (createWorld; the pause options tag differing rows)
    bool loadedFromSave_ = false;  // applySave ran: Restart keeps the save's rules
    bool restartPending_ = false;  // requestRestart()
    bool tacticalPaused_ = false;  // Settings::tacticalPause: the battle stopped, input live (tacticallyPaused)
    void drawTacticalPauseMark(float cx, float y, float scale);  // the "PAUSED" mark centred on cx
    // "Show last enemies" (not original; Settings::showLastEnemies, World::lastEnemyUnits; presentation only): the last
    // few units of computer sides without buildings, refreshed once per frame (empty when off / in a menu / game over).
    std::vector<game::World::LastEnemyUnit> lastEnemies_;
    // The Field orders hint: Pending until the first frame decides; Shown until clicked, a building of the player's is
    // selected or 40 s pass; D2K_FIELD_HINT=1 shows it in any run (check shots).
    enum class FieldHint { Pending, Shown, Done };
    FieldHint fieldHint_ = FieldHint::Pending;
    Uint64 fieldHintSince_ = 0;
    SDL_FRect fieldHintRect_{};
    bool lastEnemiesDemo_ = false;  // D2K_LAST_ENEMIES_DEMO (check shots): shown whatever the setting
    float lastEnemyPulse() const;   // 0..1 (D2K_LAST_ENEMIES_PHASE fixes it for shots)
    // Over the battlefield (map viewport coordinates, `area` = the visible part): a pulsing ring on each visible one and,
    // for the ones off screen, a marker at the edge of `area` pointing toward each group (toward its nearest unit).
    void drawLastEnemyMarkers(const std::function<bool(float, float, float&, float&)>& toScreen, const SDL_FRect& area,
                              float scale);
    // Pulsing rings on a minimap / radar: `toMinimap` maps world pixels to screen pixels (false: not on it).
    void drawLastEnemyBlips(const std::function<bool(float, float, float&, float&)>& toMinimap, float scale);
    bool pauseOpened_ = false;  // reset the menu focus on the next pause frame
    bool pauseOptions_ = false; // pause menu shows the in-game options page
    bool pauseKeysOpen_ = false;  // ... its Controls -> Key bindings page (platform/key_bindings_page.hpp)
    KeyEditorState pauseKeyEditor_;
    int pauseOptionsTab_ = 0;  // OptionsTab
    ModOptions modOptions_;
    float pauseOptionsScroll_ = 0;  // its rows scroll when the window is too small
    int pauseGraphicsRows_ = -1;  // the Graphics tab's rows as last drawn (its scroll range; -1: not drawn yet)
    bool liveAdjust_ = false;   // the options page is in its live adjust mode (drawLiveAdjust)
    struct LiveAdjustValues {
        int brightness = 0, contrast = 0, gamma = 100, saturation = 0;
        int stereoSeparation = 50, stereoConvergence = 100;
        bool naturalGrade = false;
        Settings::EffectsIntensity effectsIntensity = Settings::EffectsIntensity::Clean;
    } liveAdjustStart_;         // the values when the mode opened (its Reset)
    int pauseSlots_ = 0;        // pause menu shows the save (1) / load (2) slot page
    bool pauseBriefing_ = false;   // pause menu shows the mission briefing page
    bool briefingBuilt_ = false;
    float briefingScroll_ = 0;
    std::string briefingHeading_, briefingText_;  // UTF-8 (RECAP: "Mission 1", then the IG_ text)
    std::vector<SaveSlot> slots_;
    int slotSel_ = 0, loadSlot_ = -1;
    float slotScroll_ = 0;
    std::string slotStatus_;    // "Saved to slot 3" / error text on the slot page
    Uint64 endSeenAt_ = 0;  // SDL ticks when the game end was first drawn
    // Cheats page (platform/cheat_menu.hpp): Ctrl+Shift+C or the pause menu; its spawn
    // placement mode takes battlefield clicks while active.
    std::unique_ptr<CheatMenu> cheatMenu_;
    bool cheatsOpen_ = false, cheatsFromPause_ = false;
    void openCheats(bool fromPause);
    void drawCheats(Ui& ui);
    std::unique_ptr<InGamePages> pages_;  // original in-game pages (created on first use)
    std::string pendingPage_;   // screenshot: page to open instead of the menu
    bool replayShown_ = false;  // REPLAY_MISSION prompt opened for this game end
    SessionResult result_ = SessionResult::None;
    std::string musicRequest_;
    bool nextTrack_ = false;
};

// UI_ENG.R16 banner frames ("MISSION ACCOMPLISHED" 133x31, "MISSION FAILED" 67x31).
constexpr int kWonBannerFrame = 49, kLostBannerFrame = 50;

}  // namespace d2k::platform
