#pragma once
// The gameplay option rows shared by the main Options page and the in-game options page of the
// pause menu (the original has the same game speed / scroll rate sliders in both places).

#include "platform/option_sections.hpp"

#include <SDL3/SDL.h>

#include <functional>
#include <string>
#include <vector>

namespace d2k::platform {

class Ui;
struct Settings;

// Shared by the main menu and the pause screen. The setup guide requests All.
// Draw only the selected rows, returning their actual count for the scroll area.
OptionSection optionSectionStrip(Ui& ui, OptionNavigation& nav, OptionsTab tab, bool inGame, bool enhanced,
                                 const SDL_FRect& area);
int soundOptionRows(Ui& ui, Settings& s, const std::function<SDL_FRect(int)>& row);
int generalGameRows(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row);
constexpr int kGeneralGameRows = 5;
int controlsOptionRows(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row,
                       const std::function<void()>& openKeys = {}, OptionSection section = OptionSection::All);
int rulesOptionRows(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row,
                    OptionSection section = OptionSection::All);
// The pause menu sets the running game's rules while its options are open (null = main menu): rows that differ get a
// "next game" tag (a game's rules are fixed when it starts; Restart and new games take the Options values).
void setRunningRules(const Settings* running);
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
// Idle harvesters and Start positions. Returns the rows used (kRules007Rows).
inline constexpr int kRules007Rows = 4;
int rules007Choices(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row, int first);
// The tab names (untranslated), in OptionsTab order.
inline const char* optionsTabName(int tab) {
    static const char* const kNames[kOptionsTabCount] = {"General", "Controls", "Game rules", "Graphics"};
    return kNames[tab < 0 ? 0 : tab >= kOptionsTabCount ? kOptionsTabCount - 1 : tab];
}
// The tab strip of the Enhanced options pages: `rect(i)` gives tab i's rect; returns the tab tapped (-1: none).
// `current` is drawn pressed (bold, Primary). Also used by the Graphics page (Graphics is its tab).
int optionsTabStrip(Ui& ui, int current, const std::function<SDL_FRect(int)>& rect);

// Live options use the same section identifiers but cannot switch graphics mode mid-game.
int inGameGraphicsRows(Ui& ui, Settings& settings, const std::function<SDL_FRect(int)>& row, OptionSection section);
// Stereo (platform/stereo.hpp): the output format row, then while it is on Eye separation, Convergence and Swap eyes (the
// Display group of the Graphics page, the in-game Graphics tab; `row` lays out and draws one full-width row); the two
// depth sliders alone (also the live adjust bar on the battlefield; outside 3D they note "3D only"). stereoRowCount: the
// rows stereoRows draws (1 while off, else 4).
int stereoRowCount(const Settings& s);
void stereoRows(Ui& ui, Settings& s, const std::function<void(const std::function<void(const SDL_FRect&)>&)>& row);
void stereoSeparationSlider(Ui& ui, Settings& s, const SDL_FRect& r);
void stereoConvergenceSlider(Ui& ui, Settings& s, const SDL_FRect& r);
// Rows are in page units. The setup guide groups the scene and effects into one step.
struct OptionListLayout {
    std::function<SDL_FRect(float y, float h)> rect;
    float rowH = 20, gap = 1, headerH = 16;
    // Options -> Graphics: opens Options -> Art pack. Set: the "Art" header offers the art pack
    // ("Get the art pack") while no redesign pack is installed (the in-game options leave it unset).
    std::function<void()> getArtPack;
    OptionSection group = OptionSection::All;
    bool setup = false;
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
// The GPU backend this run uses ("vulkan", "direct3d12", ...; "" = none), for the graphics API row's label.
void setActiveGpuDriver(const char* driver);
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
