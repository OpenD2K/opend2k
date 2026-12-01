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
