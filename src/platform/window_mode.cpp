#include "platform/window_mode.hpp"

#include <cstdlib>
#include <cstring>

namespace d2k::platform::window_mode {
namespace {
Style gStyle = Style::Desktop;
bool gTopmost = false;   // fullscreenTopmost
int gGap = 0;            // pixels the emulated window is shorter than the display (fullscreenGap)
bool gEmulated = false;  // the window is currently in the emulated (borderless, display-sized) fullscreen
SDL_Rect gSaved{0, 0, 0, 0};
bool gSavedMaximized = false;
}  // namespace

const char* styleName(Style s) { return s == Style::Window ? "window (borderless, display-sized)" : "desktop (SDL fullscreen)"; }

Style resolveStyle(const std::string& setting, bool amdGpu) {
    std::string v = setting;
    if (const char* e = std::getenv("D2K_FULLSCREEN_STYLE"); e && *e) v = e;
#ifdef _WIN32
    if (v == "window") return Style::Window;
    if (v == "desktop") return Style::Desktop;
    return amdGpu ? Style::Window : Style::Desktop;  // auto
#else
    (void)amdGpu;
    return v == "window" ? Style::Window : Style::Desktop;  // (auto = desktop: only Windows + AMD showed the hang)
#endif
}

int resolveGap(const std::string& setting, bool amdGpu) {
    std::string v = setting;
    if (const char* e = std::getenv("D2K_FULLSCREEN_GAP"); e && *e) v = e;
    if (v == "-1") return -1;  // one pixel TALLER than the display
    if (v == "0") return 0;
    if (v == "1") return 1;
    if (v == "2") return 2;
    // auto = 0: the patched SDL (cmake/patches/sdl-vulkan-fse-disallowed.patch) keeps Vulkan out of exclusive fullscreen
    // (AMD test build 4), so the emulated window can be exactly the monitor's size again. 1 / 2 stay for testers.
    (void)amdGpu;
    return 0;
}

void setGap(int g) { gGap = g < -1 ? -1 : g > 8 ? 8 : g; }

bool resolveTopmost(const std::string& setting) {
    std::string v = setting;
    if (const char* e = std::getenv("D2K_FULLSCREEN_TOPMOST"); e && *e) v = e;
    return v == "on" || v == "1";  // auto = off
}
void setTopmost(bool on) { gTopmost = on; }
bool topmost() { return gTopmost; }
void onFocus(SDL_Window* w, bool gained) {
    if (!w || !gTopmost || !gEmulated || gGap == 0) return;
    SDL_SetWindowAlwaysOnTop(w, gained);
    SDL_Log("Window: always-on-top %s (fullscreenTopmost, focus %s)", gained ? "on" : "off", gained ? "gained" : "lost");
}
int gap() { return gGap; }

void setStyle(Style s) { gStyle = s; }
Style style() { return gStyle; }

bool isFullscreen(SDL_Window* w) { return gEmulated || (w && (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN) != 0); }

void logWindowState(SDL_Window* w, const char* why) {
    if (!w) return;
    int pw = 0, ph = 0, ww = 0, wh = 0, x = 0, y = 0;
    SDL_GetWindowSizeInPixels(w, &pw, &ph);
    SDL_GetWindowSize(w, &ww, &wh);
    SDL_GetWindowPosition(w, &x, &y);
    const SDL_WindowFlags f = SDL_GetWindowFlags(w);
    const SDL_DisplayID d = SDL_GetDisplayForWindow(w);
    SDL_Rect b{0, 0, 0, 0};
    SDL_GetDisplayBounds(d, &b);
    const SDL_DisplayMode* fm = SDL_GetWindowFullscreenMode(w);  // nullptr = borderless desktop fullscreen (never exclusive)
    SDL_Log("Window (%s): %dx%d points at %d,%d, %dx%d pixels, display %d bounds %dx%d at %d,%d scale %.2f, flags:%s%s%s%s%s, "
            "fullscreen mode: %s, style %s%s, fullscreenGap %d",
            why, ww, wh, x, y, pw, ph, int(d), b.w, b.h, b.x, b.y, double(SDL_GetWindowDisplayScale(w)),
            (f & SDL_WINDOW_FULLSCREEN) ? " fullscreen" : "", (f & SDL_WINDOW_BORDERLESS) ? " borderless" : "",
            (f & SDL_WINDOW_MAXIMIZED) ? " maximized" : "", (f & SDL_WINDOW_HIGH_PIXEL_DENSITY) ? " hidpi" : "",
            (f & SDL_WINDOW_HIDDEN) ? " hidden" : "",
            fm ? "exclusive display mode" : "desktop (none set)", styleName(gStyle), gEmulated ? ", emulated on" : "", gGap);
}

void setFullscreen(SDL_Window* w, bool on) {
    if (!w) return;
    if (gStyle == Style::Window) {
        if (on && !gEmulated) {
            if (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN) SDL_SetWindowFullscreen(w, false);  // (an SDL fullscreen from before)
            gSavedMaximized = (SDL_GetWindowFlags(w) & SDL_WINDOW_MAXIMIZED) != 0;
            if (gSavedMaximized) {
                SDL_RestoreWindow(w);
                SDL_SyncWindow(w);
            }
            SDL_GetWindowPosition(w, &gSaved.x, &gSaved.y);
            SDL_GetWindowSize(w, &gSaved.w, &gSaved.h);
            SDL_Rect b{0, 0, 0, 0};
            if (SDL_GetDisplayBounds(SDL_GetDisplayForWindow(w), &b) && b.w > 0 && b.h > 0) {
                SDL_SetWindowResizable(w, false);  // (a fixed size: no frame to drag)
                SDL_SetWindowBordered(w, false);
                SDL_SetWindowPosition(w, b.x, b.y);
                const int h = b.h > gGap + 64 ? b.h - gGap : b.h;  // (fullscreenGap: not exactly the monitor's size, so the driver keeps it a window)
                SDL_SetWindowSize(w, b.w, h);
                SDL_SyncWindow(w);
                gEmulated = true;
                if (gTopmost && gGap != 0) SDL_SetWindowAlwaysOnTop(w, true);
            } else {
                SDL_Log("Window: display bounds unavailable (%s) - SDL fullscreen instead", SDL_GetError());
                SDL_SetWindowFullscreen(w, true);
            }
        } else if (!on && gEmulated) {
            if (gTopmost) SDL_SetWindowAlwaysOnTop(w, false);
            SDL_SetWindowBordered(w, true);
            SDL_SetWindowResizable(w, true);
            if (gSaved.w > 0 && gSaved.h > 0) {
                SDL_SetWindowSize(w, gSaved.w, gSaved.h);
                SDL_SetWindowPosition(w, gSaved.x, gSaved.y);
            }
            if (gSavedMaximized) SDL_MaximizeWindow(w);
            SDL_SyncWindow(w);
            gEmulated = false;
        } else if (!on) {
            SDL_SetWindowFullscreen(w, false);
        }
    } else {
        SDL_SetWindowFullscreen(w, on);
    }
    logWindowState(w, on ? "fullscreen requested" : "windowed requested");
}

}  // namespace d2k::platform::window_mode
