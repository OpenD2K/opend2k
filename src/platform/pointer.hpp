#pragma once
// Mouse pointer helpers that also work while the real pointer is outside the window's content
// area in fullscreen, e.g. in the menu-bar band around a MacBook's camera notch: there SDL stops
// reporting the pointer to the window, so these read the global pointer and the display bounds.
// Header-only; harmless on platforms without a notch (the safe area is the whole window).

#include "platform/platform_info.hpp"
#include "platform/stereo_layout.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

namespace d2k::platform {

// Window points -> output pixels. Mouse / touch positions arrive in window points; everything
// in the app (layout, hit tests, drawing) works in render output pixels. They differ on a Retina
// display when the window has SDL_WINDOW_HIGH_PIXEL_DENSITY (Settings "Render resolution": Full
// on an iPad / Retina Mac; 1 at Half = point resolution). The App converts every mouse event
// with eventToFrame() as it arrives; code that reads SDL_GetMouseState() scales by windowToFrame() itself.
// windowToPixels: SDL window coordinates (events, SDL_GetMouseState, window size, safe area) -> output
// pixels. pixelsPerPoint: output pixels per UI point (layout sizes). The same everywhere except Android,
// where SDL's window coordinates ARE pixels and the screen density (pixels per dp) is only the display
// scale: there windowToPixels = 1 and pixelsPerPoint = the density, so the UI keeps its physical size.
// Settings "Resolution (fullscreen)" (issue #7): the app draws at this share of the output's pixels per axis (an SDL logical
// presentation scaled up to the window). Mouse positions then map to the smaller drawing (windowToPixels), while the UI
// keeps the display's pixels per point (pixelsPerPoint): its layout is simply chosen for the smaller screen.
inline float& renderScaleFactor() {
    static float f = 1.0f;
    return f;
}
inline float nativePixelsPerPoint(SDL_Window* win) {
    if (!win) return 1.0f;
    int ww = 0, wh = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(win, &ww, &wh);
    SDL_GetWindowSizeInPixels(win, &pw, &ph);
    return ww > 0 && pw > 0 ? float(pw) / float(ww) : 1.0f;
}
inline float windowToPixels(SDL_Window* win) { return nativePixelsPerPoint(win) * renderScaleFactor(); }
// Stereo side-by-side output (platform/stereo.hpp): the frame every screen lays itself out in and draws (one eye's
// picture: Full SBS half the output's width, Full TB half its height) while stereo is on; {0, 0} = the output itself (mono). Set by the App.
inline SDL_Point& logicalFrameOverride() {
    static SDL_Point p{0, 0};
    return p;
}
// The stereo layout of that frame (StereoLayout::Off while mono), set by the App with logicalFrameOverride: which part of
// the window each eye's picture fills (the pointer mapping below).
inline StereoLayout& stereoLayoutOverride() {
    static StereoLayout v = StereoLayout::Off;
    return v;
}
// The output's drawing size in pixels: the renderer's output scaled by renderScaleFactor (= the logical presentation's
// size) - what the App presents (with SBS: both eyes).
inline void outputDrawingSize(SDL_Renderer* r, int& w, int& h) {
    w = h = 0;
    SDL_GetRenderOutputSize(r, &w, &h);
    const float k = renderScaleFactor();
    if (k != 1.0f) {
        w = std::max(1, int(std::lround(float(w) * k)));
        h = std::max(1, int(std::lround(float(h) * k)));
    }
}
// The frame's size in pixels: the output's drawing size, or with SBS the logical frame (logicalFrameOverride).
inline void scaledOutputSize(SDL_Renderer* r, int& w, int& h) {
    if (const SDL_Point& l = logicalFrameOverride(); l.x > 0 && l.y > 0) {
        w = l.x;
        h = l.y;
        return;
    }
    outputDrawingSize(r, w, h);
}
// SDL_GetCurrentRenderOutputSize that follows the fullscreen render scale (SDL's GPU renderer reports the full output even
// with a logical presentation set) and the SBS logical frame: a render target's own size, else the frame's size.
inline bool currentRenderOutputSize(SDL_Renderer* r, int* w, int* h) {
    if (!r) return false;
    if ((renderScaleFactor() == 1.0f && logicalFrameOverride().x <= 0) || SDL_GetRenderTarget(r))
        return SDL_GetCurrentRenderOutputSize(r, w, h);
    int ww = 0, hh = 0;
    scaledOutputSize(r, ww, hh);
    if (w) *w = ww;
    if (h) *h = hh;
    return true;
}
inline float windowToPixels(SDL_Renderer* r) { return r ? windowToPixels(SDL_GetRenderWindow(r)) : 1.0f; }
// --phone-menus D (screenshots on a desktop): the density a phone would report, D output pixels per dp; 0 = the real one.
inline float& forcedPixelsPerPoint() {
    static float f = 0;
    return f;
}
inline float pixelsPerPoint(SDL_Window* win) {
    if (forcedPixelsPerPoint() > 0) return forcedPixelsPerPoint();
    if constexpr (kAndroid) {
        const float s = win ? SDL_GetWindowDisplayScale(win) : 0.0f;
        return s > 0.0f ? s : 1.0f;
    }
    return nativePixelsPerPoint(win);
}
inline float pixelsPerPoint(SDL_Renderer* r) { return r ? pixelsPerPoint(SDL_GetRenderWindow(r)) : 1.0f; }

// Window coordinates -> the frame's pixels. Mono: x * windowToPixels, y * windowToPixels. Stereo (logicalFrameOverride +
// stereoLayoutOverride): eye-relative - a point maps from the eye picture it lies in (the left / right half for the SBS
// layouts, the top / bottom half for TB; SBS aspect: the letterboxed picture in that half) onto the one logical frame
// both eyes show, so the pointer drawn into the flat / UI layer appears exactly under the real pointer in either eye
// and a tap on a button drawn in either picture hits it. frame = (window - origin) * scale per axis; the scale is the
// same for both eyes (Full SBS / TB: windowToPixels, as mono; Half: twice that along the squeezed axis). Crossing the
// middle the pointer jumps from one picture's edge to the other's (Settings::mouseConfine keeps it in one eye).
struct FrameMap {
    float ox = 0, oy = 0;  // the eye picture's origin, window coordinates
    float kx = 1, ky = 1;  // frame pixels per window coordinate
};
// Eye place e's picture in window coordinates (stereo only; e 0 = left / top).
inline SDL_FRect stereoEyeWindowRect(SDL_Window* win, int e) {
    const SDL_Point& l = logicalFrameOverride();
    const StereoLayout layout = stereoLayoutOverride();
    if (!win || l.x <= 0 || l.y <= 0 || layout == StereoLayout::Off) return SDL_FRect{0, 0, 0, 0};
    int ww = 0, wh = 0;
    SDL_GetWindowSize(win, &ww, &wh);
    if constexpr (kAndroid) SDL_GetWindowSizeInPixels(win, &ww, &wh);  // (Android: window coordinates are pixels)
    if (ww <= 0 || wh <= 0) return SDL_FRect{0, 0, 0, 0};
    // The eye rects are laid out in the output's drawing pixels (StereoOutput::compose): the same rounding here.
    int ow = 0, oh = 0;
    if (SDL_Renderer* r = SDL_GetRenderer(win)) outputDrawingSize(r, ow, oh);
    if (ow <= 0 || oh <= 0) ow = ww, oh = wh;
    const StereoRect er = stereoEyeRect(layout, e, ow, oh);
    const float sx = float(ww) / float(ow), sy = float(wh) / float(oh);
    return SDL_FRect{float(er.x) * sx, float(er.y) * sy, std::max(1.0f, float(er.w) * sx), std::max(1.0f, float(er.h) * sy)};
}
// The eye place a window point belongs to (stereo): the half it lies in.
inline int stereoEyeAt(SDL_Window* win, float wx, float wy) {
    int ww = 0, wh = 0;
    if (win) SDL_GetWindowSize(win, &ww, &wh);
    if constexpr (kAndroid) { if (win) SDL_GetWindowSizeInPixels(win, &ww, &wh); }
    const StereoLayout layout = stereoLayoutOverride();
    const bool tb = layout == StereoLayout::FullTb || layout == StereoLayout::HalfTb;
    return tb ? (wy >= float(wh) * 0.5f ? 1 : 0) : (wx >= float(ww) * 0.5f ? 1 : 0);
}
inline FrameMap frameMapOfEye(SDL_Window* win, int e) {
    const float k = windowToPixels(win);
    const SDL_Point& l = logicalFrameOverride();
    const SDL_FRect r = stereoEyeWindowRect(win, e);
    if (r.w <= 0 || r.h <= 0) return FrameMap{0, 0, k, k};
    return FrameMap{r.x, r.y, float(l.x) / r.w, float(l.y) / r.h};
}
inline bool stereoPointer() { return logicalFrameOverride().x > 0 && stereoLayoutOverride() != StereoLayout::Off; }
// The mouse maps the whole window onto the frame instead of one eye's picture (stereo_layout.hpp stereoMouseWholeWindow;
// set by App::beginStereo). Off while the last pointer event was a touch: a finger hits what the eye picture under it shows.
inline bool& stereoWholeWindow() {
    static bool v = false;
    return v;
}
inline bool& stereoTouchLast() {
    static bool v = false;
    return v;
}
inline bool stereoMouseWhole() { return stereoPointer() && stereoWholeWindow() && !stereoTouchLast(); }
inline FrameMap frameMapWhole(SDL_Window* win) {
    int ww = 0, wh = 0;
    SDL_GetWindowSize(win, &ww, &wh);
    const SDL_Point& l = logicalFrameOverride();
    return FrameMap{0, 0, float(l.x) / float(std::max(1, ww)), float(l.y) / float(std::max(1, wh))};
}
// Settings::mouseConfine in effect (set by App::updateMouseConfine): the pointer is held in the window / one eye picture.
inline bool& mouseConfined() {
    static bool v = false;
    return v;
}
// The mapping for a point (window coordinates): mono the plain scale; stereo the eye picture under it.
inline FrameMap frameMapAt(SDL_Window* win, float wx, float wy) {
    if (!stereoPointer() || !win) {
        const float k = windowToPixels(win);
        return FrameMap{0, 0, k, k};
    }
    if (stereoMouseWhole()) return frameMapWhole(win);
    return frameMapOfEye(win, stereoEyeAt(win, wx, wy));
}
inline void windowPointToFrame(SDL_Window* win, float& x, float& y) {
    const FrameMap m = frameMapAt(win, x, y);
    x = (x - m.ox) * m.kx;
    y = (y - m.oy) * m.ky;
}
inline void windowPointToFrame(SDL_Renderer* r, float& x, float& y) { windowPointToFrame(r ? SDL_GetRenderWindow(r) : nullptr, x, y); }
// The inverse (a warp): into the eye picture the real pointer is in now (it stays in that eye).
inline void framePointToWindow(SDL_Window* win, float& x, float& y) {
    FrameMap m{0, 0, windowToPixels(win), windowToPixels(win)};
    if (stereoPointer() && win) {
        float mx = 0, my = 0;
        SDL_GetMouseState(&mx, &my);
        m = frameMapAt(win, mx, my);
    }
    x = x / m.kx + m.ox;
    y = y / m.ky + m.oy;
}
inline void framePointToWindow(SDL_Renderer* r, float& x, float& y) { framePointToWindow(r ? SDL_GetRenderWindow(r) : nullptr, x, y); }
// The scale alone (motion deltas, wheel / scroll units, sizes): frame pixels per window coordinate, per axis.
inline SDL_FPoint windowToFrame(SDL_Window* win) {
    const FrameMap m = win && stereoMouseWhole() ? frameMapWhole(win) : stereoPointer() && win ? frameMapOfEye(win, 0) : FrameMap{0, 0, windowToPixels(win), windowToPixels(win)};
    return SDL_FPoint{m.kx, m.ky};
}
inline SDL_FPoint windowToFrame(SDL_Renderer* r) { return r ? windowToFrame(SDL_GetRenderWindow(r)) : SDL_FPoint{1.0f, 1.0f}; }

inline void eventToPixels(SDL_Event& e, float kx, float ky) {
    if (kx == 1.0f && ky == 1.0f) return;
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION:
        e.motion.x *= kx;
        e.motion.y *= ky;
        e.motion.xrel *= kx;
        e.motion.yrel *= ky;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        e.button.x *= kx;
        e.button.y *= ky;
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        e.wheel.mouse_x *= kx;
        e.wheel.mouse_y *= ky;
        break;
    default: break;
    }
}
inline void eventToPixels(SDL_Event& e, float k) { eventToPixels(e, k, k); }
// A mouse event's positions (window coordinates) -> the frame's pixels: mono eventToPixels(windowToPixels) exactly as
// before; stereo each position from the eye picture it lies in (frameMapAt), the motion deltas by the scale.
inline void eventToFrame(SDL_Event& e, SDL_Window* win) {
    if (!stereoPointer() || !win) {
        eventToPixels(e, windowToPixels(win));
        return;
    }
    if (e.type == SDL_EVENT_MOUSE_MOTION) stereoTouchLast() = e.motion.which == SDL_TOUCH_MOUSEID;
    else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) stereoTouchLast() = e.button.which == SDL_TOUCH_MOUSEID;
    auto point = [&](float& x, float& y) { windowPointToFrame(win, x, y); };
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const FrameMap m = frameMapAt(win, e.motion.x, e.motion.y);
        point(e.motion.x, e.motion.y);
        e.motion.xrel *= m.kx;
        e.motion.yrel *= m.ky;
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: point(e.button.x, e.button.y); break;
    case SDL_EVENT_MOUSE_WHEEL: point(e.wheel.mouse_x, e.wheel.mouse_y); break;
    default: break;
    }
}

// Edge scrolling against the DISPLAY edges (fullscreen): a pointer at or beyond the content
// edge, including inside the notch / menu-bar band above it, scrolls that way. The scroll zone
// starts at the visible content edge (SDL_GetWindowSafeArea). Needs the keyboard focus (the game
// is the active app). Returns false when the window is not focused.
struct ScreenEdges {
    bool left = false, right = false, up = false, down = false;
};
// Windowed (not fullscreen): the pointer must be inside the window (it has the mouse) and within a few
// points of its inner edge; leaving the window stops the scroll (issue #7).
inline bool screenEdges(SDL_Window* win, ScreenEdges& e, bool fullscreen = true) {
    e = {};
    // Stereo with the pointer confined to one eye picture (App::updateMouseConfine): that picture's edges scroll (the
    // pointer cannot reach the window's other edges).
    if (stereoPointer() && !stereoMouseWhole() && mouseConfined() && !kDevicePlatform) {
        if (!win || SDL_GetKeyboardFocus() != win || SDL_GetMouseFocus() != win) return false;
        float mx = 0, my = 0;
        SDL_GetMouseState(&mx, &my);
        const SDL_FRect r = stereoEyeWindowRect(win, stereoEyeAt(win, mx, my));
        if (r.w <= 0 || r.h <= 0) return false;
        constexpr float kBand = 3.0f;  // window coordinates
        e.left = mx < r.x + kBand;
        e.right = mx >= r.x + r.w - kBand;
        e.up = my < r.y + kBand;
        e.down = my >= r.y + r.h - kBand;
        return true;
    }
    if (!fullscreen) {
        if (kDevicePlatform || !win || SDL_GetKeyboardFocus() != win || SDL_GetMouseFocus() != win) return false;
        float mx = 0, my = 0;
        SDL_GetMouseState(&mx, &my);
        int ww = 0, wh = 0;
        SDL_GetWindowSize(win, &ww, &wh);
        if (mx < 0 || my < 0 || mx >= float(ww) || my >= float(wh)) return true;  // outside: no scroll
        constexpr float kBand = 3.0f;  // points
        e.left = mx < kBand;
        e.right = mx >= float(ww) - kBand;
        e.up = my < kBand;
        e.down = my >= float(wh) - kBand;
        return true;
    }
    // iPad: the "pointer" is mostly the last touch (a finger on the sidebar is at the right
    // edge); touch scrolls with gestures instead (platform/touch_controls.hpp).
    if (kDevicePlatform) return false;
    if (!win || SDL_GetKeyboardFocus() != win) return false;
    float gx = 0, gy = 0;
    SDL_GetGlobalMouseState(&gx, &gy);
    int wx = 0, wy = 0, ww = 0, wh = 0;
    SDL_GetWindowPosition(win, &wx, &wy);
    SDL_GetWindowSize(win, &ww, &wh);
    SDL_Rect safe{0, 0, ww, wh};
    if (!SDL_GetWindowSafeArea(win, &safe) || safe.w <= 0 || safe.h <= 0) safe = {0, 0, ww, wh};
    // Content edges in global points.
    const float l = float(wx + safe.x), t = float(wy + safe.y);
    const float r = float(wx + safe.x + safe.w), b = float(wy + safe.y + safe.h);
    e.left = gx < l + 1;
    e.right = gx >= r - 1;
    e.up = gy < t + 1;
    e.down = gy >= b - 1;
    return true;
}

// Mouse position in window points for drawing the game cursor: the window's own position when it
// has the mouse; in fullscreen, while the pointer is outside the content area (the notch band),
// the global position clamped to the content. False when there is nothing to draw.
inline bool cursorPosition(SDL_Window* win, bool fullscreen, float& x, float& y) {
    if (!win) return false;
    // Touch platforms (Android, iPad): a connected mouse does not always give the window the "mouse focus"
    // (Android sends no enter event), so the cursor was never drawn although the mouse worked. The App only
    // calls this while realMouse_ (a real, non-touch mouse event was seen), so SDL's last mouse position is right.
    if (SDL_GetMouseFocus() == win || kDevicePlatform) {
        SDL_GetMouseState(&x, &y);
        return true;
    }
    if (!fullscreen || SDL_GetKeyboardFocus() != win) return false;
    float gx = 0, gy = 0;
    SDL_GetGlobalMouseState(&gx, &gy);
    int wx = 0, wy = 0, ww = 0, wh = 0;
    SDL_GetWindowPosition(win, &wx, &wy);
    SDL_GetWindowSize(win, &ww, &wh);
    SDL_Rect safe{0, 0, ww, wh};
    if (!SDL_GetWindowSafeArea(win, &safe) || safe.w <= 0 || safe.h <= 0) safe = {0, 0, ww, wh};
    x = std::clamp(gx - float(wx), float(safe.x), float(safe.x + safe.w - 1));
    y = std::clamp(gy - float(wy), float(safe.y), float(safe.y + safe.h - 1));
    return true;
}

}  // namespace d2k::platform
