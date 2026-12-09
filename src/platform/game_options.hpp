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
//            selects, box select harvesters | drag scrolling, and the
//            "Key bindings" button (platform/key_bindings_page.hpp) when `openKeys` is set.
//   Game rules (rulesOptionRows, what a new game uses): unit movement, unit limit, order limit, starport retries,
//            build on the top row, cheats, AI, wall repair, starport order limit.
//   Graphics: the Graphics page (presets / Custom) in the main menu; in game inGameGraphicsRows below.
enum class OptionsTab { General, Controls, Rules, Graphics };
constexpr int kOptionsTabCount = 4;
int generalGameRows(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row);
constexpr int kGeneralGameRows = 3;
int controlsOptionRows(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row,
                       const std::function<void()>& openKeys = {});
constexpr int kControlsOptionRows = 12;
int rulesOptionRows(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row);
// 9, or 10 with the 1998 CD's data (the "Game rules (1998 CD data)" row; formats::installedDataIsCd).
int rulesOptionRowCount();
// "Starport order limit" (Duke Falcon, forum.dune2k.com): the choice values 6 / 10 / 15 / 20 / 0 = Unlimited, their
// translated names ("Original (6)" ... "Unlimited") and the index of a value (unknown -> 0 = the original 6).
inline constexpr int kStarportLimitChoices[5] = {6, 10, 15, 20, 0};
std::vector<std::string> starportLimitNames();
int starportLimitIndex(int limit);
// The tab names (untranslated), in OptionsTab order.
inline const char* optionsTabName(int tab) {
    static const char* const kNames[kOptionsTabCount] = {"General", "Controls", "Game rules", "Graphics"};
    return kNames[tab < 0 ? 0 : tab >= kOptionsTabCount ? kOptionsTabCount - 1 : tab];
}
// The tab strip of the Enhanced options pages: `rect(i)` gives tab i's rect; returns the tab tapped (-1: none).
// `current` is drawn pressed (bold, Primary). Also used by the Graphics page (Graphics is its tab).
int optionsTabStrip(Ui& ui, int current, const std::function<SDL_FRect(int)>& rect);

// The Graphics tab of the in-game options (pause menu; unchanged by the graphics presets page): resolution (Original) /
// UI scale (Enhanced, 3D), render resolution | shroud look (3D: sun shadows), the Enhanced art | effects, health
// bars | shroud and (Enhanced / 3D only) the panel transparency | terrain, time of day | lighting, the classic view
// key, the touch layout | phone UI size, ... the display adjustments. No graphics-mode row: the mode is chosen in
// the main menu only. A change to a preset value marks the graphics preset Custom.
int inGameGraphicsRows(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row);
constexpr int kInGameGraphicsRows = 22;  // the most rows (3D: shroud look | storm lightning (2D: storm lightning on its own row), Enhanced: + effects intensity / ground detail, 3D: dust haze / ground dust, aerial haze / world beyond the map, realistic grade / vehicle wrecks, photo terrain / ambient occlusion, sand drift / wildlife, infantry size, Brightness, Contrast, Gamma, Saturation, Reset)
// The most rows of any in-game tab (the pause menu keeps one panel height for all of them).
constexpr int kInGameOptionRows = kInGameGraphicsRows;

// The Graphics page's Custom tab (main menu): every graphics value grouped under headers - Mode,
// Terrain, Art, Effects, Lighting, Quality, Shroud, Interface, 3D, Display, Classic view. `rect(y, h)` maps a
// content y / height (page units) to the full-width screen rect; rows are `rowH` high with `gap`
// between them, headers `headerH`. Draws from `y0`; returns the content height used. A change to
// a preset value marks the preset Custom. `window`: the Fullscreen row switches it.
struct OptionListLayout {
    std::function<SDL_FRect(float y, float h)> rect;
    float rowH = 20, gap = 1, headerH = 16;
    // Options -> Graphics: opens Options -> Art pack. Set: the "Art" header offers the art pack
    // ("Get the art pack") while no redesign pack is installed (the in-game options leave it unset).
    std::function<void()> getArtPack;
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
// Its height (for the scroll area before it is drawn; the menu then uses what graphicsOptionList returned): 11 headers, 15 rows + the Display rows (Effects and
// Interface gained a row each - vehicle animation, group numbers - and the height had not followed).
// Display rows (displayOptionList): resolution, fullscreen / render, touch, vsync / limit, HDR rendering / display,
// brightness, contrast, gamma, saturation, reset picture + test pattern; Windows: + graphics API.
// (+1: "Resolution (fullscreen)" under fullscreen / render, not on touch devices)
#if defined(_WIN32)
inline constexpr int kDisplayOptionRows = 12;
#else
inline constexpr int kDisplayOptionRows = 11;
#endif
inline float graphicsOptionListHeight(const OptionListLayout& L) {
    return 11 * (L.headerH + L.gap) + (17 + kDisplayOptionRows) * (L.rowH + L.gap);  // (+1: the PS1 models' note row, +1: Infantry (3D))
}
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
