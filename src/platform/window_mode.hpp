#pragma once
// Fullscreen switching in one place (issues #3 / #7: AMD + Vulkan froze in SDL's desktop fullscreen).
//
// Two styles:
//   Desktop - SDL_SetWindowFullscreen (a borderless fullscreen window at the desktop resolution; never an exclusive
//             display mode: we never call SDL_SetWindowFullscreenMode), the default everywhere;
//   Window  - "emulated": a borderless window placed over the display's bounds, SDL's fullscreen state NOT set. It
//             avoids the OS fullscreen transition (flip-model / fullscreen-optimisation switch) that hung on AMD
//             drivers; the picture is identical. Settings::fullscreenStyle (auto | desktop | window) and the
//             D2K_FULLSCREEN_STYLE environment variable choose; auto = Window on Windows with an AMD GPU, else Desktop.
// Every fullscreen change of the game goes through setFullscreen; "is the window fullscreen" through isFullscreen.

#include <SDL3/SDL.h>

#include <string>

namespace d2k::platform::window_mode {

enum class Style { Desktop, Window };

// The style for this run: `setting` is Settings::fullscreenStyle; `amdGpu` the detected GPU (auto only).
Style resolveStyle(const std::string& setting, bool amdGpu);
// Emulated fullscreen only: the window is `gap` pixels shorter than the display (AMD test build 3: a borderless window
// exactly covering the monitor may be promoted to independent-flip / exclusive fullscreen by the driver, whose Vulkan
// present then hangs). Settings::fullscreenGap (auto | 0 | 1 | 2; D2K_FULLSCREEN_GAP wins); auto = 0 since test build 4 (patched SDL, D2K_VK_FSE).
int resolveGap(const std::string& setting, bool amdGpu);
void setGap(int gap);  // -1 = one pixel taller than the display (test build 4; the Legion: taskbar hides, Alt+Tab works)
// fullscreenTopmost (auto | off | on, D2K_FULLSCREEN_TOPMOST wins; auto = off): SDL_SetWindowAlwaysOnTop while the gapped
// emulated fullscreen window has focus; dropped on focus loss and when leaving fullscreen (onFocus: from the event loop).
bool resolveTopmost(const std::string& setting);
void setTopmost(bool on);
bool topmost();
void onFocus(SDL_Window* w, bool gained);
int gap();
// The style used by later setFullscreen calls (set once the GPU is known).
void setStyle(Style s);
Style style();
const char* styleName(Style s);

bool isFullscreen(SDL_Window* w);
// Enter / leave fullscreen in the current style; logs what it did (flags, display bounds, sizes) to opend2k.log.
void setFullscreen(SDL_Window* w, bool on);
// One line with the window's fullscreen state (flags, fullscreen mode, sizes, display) for the log.
void logWindowState(SDL_Window* w, const char* why);

}  // namespace d2k::platform::window_mode
