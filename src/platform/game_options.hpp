#pragma once
// The gameplay option rows shared by the main Options page and the in-game options page of the
// pause menu (the original has the same game speed / scroll rate sliders in both places).

#include <SDL3/SDL.h>

#include <functional>
#include <string>

namespace d2k::platform {

class Ui;
struct Settings;

// Options (main menu and in game) are tabs: General | Controls | Game rules | Graphics. The first three are
// row lists shared by both places (row(i) gives the i-th row rect; each returns the number of rows used):
//   General  (generalGameRows): game speed, announcer | frame time, auto save. The page adds what only it has: the main menu
//            language, cutscenes, volumes, art pack / updates, folders; the pause menu the volumes.
//   Controls (controlsOptionRows): mouse controls | attack-move, scroll speed, scroll wheel / trackpad, tactical pause |
//            drag keeps selection, smooth unit motion | smooth camera, production queue | factory rally points,
//            upgrade reminder | cursor size, minimap without radar, Shift + group key adds (Modern controls), double-click
//            selects, box select harvesters | drag scrolling, the "Key bindings" button (platform/key_bindings_page.hpp)
//            when `openKeys` is set, show last enemies, and Shift queues orders (Modern controls) | target lines.
//   Game rules (rulesOptionRows, what a new game uses): unit movement, infantry turns, veterancy, factory queues, unit limit, order limit, starport retries,
//            build on the top row, cheats, AI, wall repair, starport order limit, last enemy units, worms eat thumpers, free harvester, co-op enemy strength.
//   Graphics: the Graphics page (presets / Custom) in the main menu; in game inGameGraphicsRows below.
//   Mods: user folders in priority order, shared with the pause menu.
enum class OptionsTab { General, Controls, Rules, Graphics, Mods };
constexpr int kOptionsTabCount = static_cast<int>(OptionsTab::Mods) + 1;
bool chooseSubtitles(Ui& ui, const SDL_FRect& row, std::string& code);
int soundOptionRows(Ui& ui, Settings& s, const std::function<SDL_FRect(int)>& row);
int generalGameRows(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row);
constexpr int kGeneralGameRows = 4;
int controlsOptionRows(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row,
                       const std::function<void()>& openKeys = {});
// Rows of the Controls tab: one more with a touch screen ("Long press: Attack-move").
int controlsOptionRowCount();
int rulesOptionRows(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row);
// Extra rows for Enhanced / 3D infantry turns and veterancy and for the 1998 CD's data.
int rulesOptionRowCount(const Settings& settings);
// The pause menu sets the running game's rules while its options are open (null = main menu): rows that differ get a
// "next game" tag (a game's rules are fixed when it starts; Restart and new games take the Options values).
void setRunningRules(const Settings* running, bool splitScreen = false);
void infantryTurnsChoice(Ui& ui, Settings& settings, const SDL_FRect& r);
void factoryQueuesChoice(Ui& ui, Settings& settings, const SDL_FRect& r);
void veterancyChoice(Ui& ui, Settings& settings, const SDL_FRect& r);
// "Starport order limit" (Duke Falcon, forum.dune2k.com): the choice values 6 / 10 / 15 / 20 / 0 = Unlimited /
// 255 = 6 per starport (0.0.7), their translated names ("Original (6)" ... "6 per starport") and the index of a value
// (unknown -> 0 = the original 6).
inline constexpr int kStarportLimitChoices[6] = {6, 10, 15, 20, 0, 255};
std::vector<std::string> starportLimitNames();
int starportLimitIndex(int limit);
// The display name of a starport limit value ("Original (6)", "10", "Unlimited", "6 per starport").
std::string starportLimitName(int limit);
// "Build speed" (0.0.7, DaveKing12345, GitHub #86): the choice values in percent and their names ("Original", "1.5x"...).
inline constexpr int kBuildSpeedChoices[4] = {100, 150, 200, 300};
std::vector<std::string> buildSpeedNames();
int buildSpeedIndex(int percent);
// The other 0.0.7 rules rows (Options -> Game rules; the lobby has its own rows): Build speed, Multiplayer-only units,
// Idle harvesters, Start positions and Wall placement (0.0.8). Returns the rows used (kRules007Rows).
inline constexpr int kRules007Rows = 5;
int rules007Choices(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row, int first);
// The tab names (untranslated), in OptionsTab order.
inline const char* optionsTabName(int tab) {
    static const char* const kNames[kOptionsTabCount] = {"General", "Controls", "Game rules", "Graphics", "Mods"};
    return kNames[tab < 0 ? 0 : tab >= kOptionsTabCount ? kOptionsTabCount - 1 : tab];
}
// The tab strip of the Enhanced options pages: `rect(i)` gives tab i's rect; returns the tab tapped (-1: none).
// `current` is drawn pressed (bold, Primary). Also used by the Graphics page (Graphics is its tab).
int optionsTabStrip(Ui& ui, int current, const std::function<SDL_FRect(int)>& rect);

// The Graphics tab of the in-game options (pause menu; unchanged by the graphics presets page): resolution (Original) /
// UI scale (Enhanced, 3D), render resolution | shroud look (3D: sun shadows), the Enhanced art | effects, health
// bars | shroud and (Enhanced / 3D only) the panel transparency | terrain, time of day | lighting, the classic view
// key, the touch layout | phone UI size, ... the display adjustments. No graphics-mode row: the mode is chosen in
// the main menu only; then the Stereo rows (every mode). Returns the rows drawn. A change to a preset value marks the
// graphics preset Custom.
int inGameGraphicsRows(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row);
// Stereo (platform/stereo.hpp): the output format row, then while it is on Eye separation, Convergence and Swap eyes (the
// Display group of the Graphics page, the in-game Graphics tab; `row` lays out and draws one full-width row); the two
// depth sliders alone (also the live adjust bar on the battlefield; outside 3D they note "3D only"). stereoRowCount: the
// rows stereoRows draws (1 while off, else 4).
int stereoRowCount(const Settings& s);
void stereoRows(Ui& ui, Settings& s, const std::function<void(const std::function<void(const SDL_FRect&)>&)>& row);
void stereoSeparationSlider(Ui& ui, Settings& s, const SDL_FRect& r);
void stereoConvergenceSlider(Ui& ui, Settings& s, const SDL_FRect& r);
constexpr int kInGameGraphicsRows = 27;  // the most rows (3D: shroud look | storm lightning (2D: storm lightning | zoom limit, then silhouettes | bold selection, infantry halo | unit names), Enhanced: + effects intensity / ground detail, 3D: dust haze / ground dust, aerial haze / world beyond the map, realistic grade / vehicle wrecks, photo terrain / ambient occlusion, sand drift / wildlife, infantry size, epic sandworm, minimap look, icons, Brightness, Contrast, Gamma, Saturation, Reset)
// The most rows of any in-game tab (the pause menu keeps one panel height for all of them).
constexpr int kInGameOptionRows = kInGameGraphicsRows;

// The Graphics page's Custom tab (main menu): every graphics value grouped under headers - Mode,
// Terrain, Art, Effects, Lighting, Quality, Shroud, Interface, 3D, Display, Classic view. `rect(y, h)` maps a
// content y / height (page units) to the full-width screen rect; rows are `rowH` high with `gap`
// between them, headers `headerH`. Draws from `y0`; returns the content height used. A change to
// a preset value marks the preset Custom. `window`: the Fullscreen row switches it.
// The setup guide visits the same rows in smaller groups.
enum class GraphicsGroup { All, Effects, Interface, ThreeD, Display };
struct OptionListLayout {
    std::function<SDL_FRect(float y, float h)> rect;
    float rowH = 20, gap = 1, headerH = 16;
    // Options -> Graphics: opens Options -> Art pack. Set: the "Art" header offers the art pack
    // ("Get the art pack") while no redesign pack is installed (the in-game options leave it unset).
    std::function<void()> getArtPack;
    GraphicsGroup group = GraphicsGroup::All;
};
// An installed redesign art pack (render::ArtPack::isRedesign; cached per ArtPack::generation()).
bool redesignArtPackInstalled();
void overrideRedesignArtPackInstalled(int v);  // screenshots (--menu-page welcome-graphics*): 0 / 1, -1 = the real state
// The Custom tab's rows that change the picture (the previews, platform/preset_previews.hpp).
enum class PictureOption { None, Mode, Terrain2D, Art, Effects, TimeOfDay, Lighting, Quality, Hdr, Msaa, Aniso, Shroud,
                           Panel, HealthBars, Terrain3D, Shadows, Models3D };
// The picture row under the mouse (else the one with the keyboard focus) and the step a click /
// Right key would make there (-1: the left arrow).
struct PictureProbe {
    PictureOption option = PictureOption::None;
    int dir = 1;
};
float graphicsOptionList(Ui& ui, Settings& settings, const OptionListLayout& layout, float y0, SDL_Window* window,
                         PictureProbe* probe = nullptr);
// `s` with option `o` stepped by `dir` like the row's choice / toggle would (false: no such row).
bool stepPictureOption(Settings& s, PictureOption o, int dir);
// `dst` with option `o` set to the value it has in `src` (only that row's fields; Quality: HDR / MSAA /
// filtering as `src` has them).
void setPictureOption(Settings& dst, const Settings& src, PictureOption o);
const char* pictureOptionLabel(PictureOption o);  // the row's label (untranslated)
std::string pictureOptionValue(const Settings& s, PictureOption o);  // its current value, translated
// Its height (for the scroll area before it is drawn; the menu then uses what graphicsOptionList returned): 11 headers,
// 29 rows (Mode 1, Terrain 1, Art 1, Effects 4, Lighting 1, Quality 2, Shroud 2, Interface 4, 3D 12 (+3D upscale), Classic view 1), the
// compact sidebar row on desktop, Display rows and the Stereo rows (stereoRowCount; excludes the PS1 models' note).
// Display rows (displayOptionList): resolution, fullscreen / render, touch, vsync / limit, HDR rendering / display,
// brightness, contrast, gamma, saturation, reset picture + test pattern; Windows: + graphics API. Not counted: the Stereo
// rows after HDR (stereoRowCount).
// (+1: "Resolution (fullscreen)" under fullscreen / render, not on touch devices)
#if defined(_WIN32)
inline constexpr int kDisplayOptionRows = 12;
#else
inline constexpr int kDisplayOptionRows = 11;
#endif
float graphicsOptionListHeight(const OptionListLayout& L, const Settings& s);
// The GPU backend this run uses ("vulkan", "direct3d12", ...; "" = none), for the graphics API row's label.
void setActiveGpuDriver(const char* driver);
// The Display rows alone (resolution / UI scale, fullscreen | render resolution, touch layout |
// phone UI size, VSync | frame limit, HDR, the display adjustments), also shown under
// the preset tabs: they are not part of a preset. Returns the content height used.
float displayOptionList(Ui& ui, Settings& settings, const OptionListLayout& layout, float y0, SDL_Window* window);

// Whether the running window has full pixel density (App, at window creation): the Render
// resolution row says "Restart to apply" while the setting differs.
void setRenderFullActive(bool full);
bool renderFullActive();
// The HDR output setting the renderer was created with (App): the row says "Restart to apply"
// while the setting differs; active = the display really gets extended range.
void setHdrOutputStart(bool requested, bool active);

// Main menu Options only: Language (one pick for text, voices and cutscenes), then the Advanced
// mix: Text | Voices, Cutscenes | a hint on what the pick lacks (platform/language.hpp).
// Entries without any source are left out. Returns the number of rows (kLanguageOptionRows).
int languageOptionRows(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row);
constexpr int kLanguageOptionRows = 4;

}  // namespace d2k::platform
