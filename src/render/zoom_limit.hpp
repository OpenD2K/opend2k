#pragma once
// "Zoom-out limit" (Settings::zoomLimit; not original - docs/enhanced-graphics.md / docs/3d-mode.md "Zoom-out limit";
// Nixon, Discord #suggestions 2026-12-04; Polf-h7t, YouTube; TAK02: an option): the most MAP the battlefield view may
// show when zoomed out, as a ground AREA in world pixels - the same number of cells on a laptop and on a 4K screen,
// whatever the window's shape, pixel density or UI scale. Pure math (no SDL, no session), tested by game_test.

#include <algorithm>
#include <cmath>

namespace d2k::render {

// The 1998 PC game's battlefield: its 640x400 game screen minus the 160 px sidebar and the 20 px options bar
// (re/notes/ui.md §2: BattleFieldWidth = GameWidth - 160, BattleFieldHeight = GameHeight - 20) at 1 world px per
// game px = 480 x 380 world px, 15 x 11.9 cells (178 cells).
constexpr float kOriginalViewW = 480.0f, kOriginalViewH = 380.0f;
// "Wider than original": 1.5 times the original view across (and down): 22.5 x 17.8 cells (2.25 times the area).
constexpr float kWiderViewScale = 1.5f;

// Levels as Settings::ZoomLimit: 0 Free, 1 Wider than original, 2 Original view.
// The largest ground area (world px^2) the view may show; 0 = no limit.
constexpr float zoomLimitArea(int level) {
    return level == 2   ? kOriginalViewW * kOriginalViewH
           : level == 1 ? kOriginalViewW * kOriginalViewH * kWiderViewScale * kWiderViewScale
                        : 0.0f;
}

// The 3D camera's tilt cap (radians from vertical) with a limit on - Nixon's "tighten the camera viewing angle": the
// camera cannot look far towards the horizon (where the far edge sees half the map). Original view: 45 degrees,
// Wider: 55 degrees (the default tilt is 35, Tilt with zoom's zoomed-in end 62). `freeMax` = the camera's own cap.
constexpr float zoomLimitMaxTilt(int level, float freeMax) {
    return level == 2 ? std::min(freeMax, 0.7854f) : level == 1 ? std::min(freeMax, 0.9599f) : freeMax;
}

// 2D: the smallest zoom (view px per world px) at which a viewW x viewH px view shows at most `area` world px^2.
inline float minZoomForArea(float viewW, float viewH, float area) {
    if (!(area > 0) || !(viewW > 0) || !(viewH > 0)) return 0.0f;
    return std::sqrt(viewW * viewH / area);
}

// 3D: the ground footprint of a perspective camera (render3d::Camera3D: vertical field of view 2 * halfFov, tilt from
// vertical, the screen's right vector level with the ground, so the footprint is a trapezoid; the yaw only turns it)
// in units of (viewH / zoom)^2 - the camera's distance follows the zoom so that the look-at point shows viewH / zoom
// world px vertically. Straight down (tilt 0) it is the aspect ratio, i.e. the 2D view's viewW x viewH / zoom^2.
// A view reaching the horizon has no finite footprint: a large number then.
inline float groundFootprintFactor(float tilt, float aspect, float halfFov) {
    const float a = halfFov, ht = std::tan(halfFov);
    const float tf = tilt + a, tn = tilt - a;
    if (tf >= 1.5533f) return 1e6f;  // the far edge within 1 degree of the horizon
    const float ct = std::cos(tilt);
    // Camera distance 1: the ground across the near / far screen edge and the ground depth between them.
    const float wNear = 2 * aspect * ht * ct * std::cos(a) / std::cos(tn);
    const float wFar = 2 * aspect * ht * ct * std::cos(a) / std::cos(tf);
    const float depth = ct * (std::tan(tf) - std::tan(tn));
    // distance = (viewH / zoom) / (2 ht).
    return (wNear + wFar) * 0.5f * depth / (4 * ht * ht);
}

// 3D: the smallest zoom at which a camera with `tilt` over a viewW x viewH px view sees at most `area` world px^2.
inline float minZoomForArea3D(float viewW, float viewH, float tilt, float halfFov, float area) {
    if (!(area > 0) || !(viewW > 0) || !(viewH > 0)) return 0.0f;
    return viewH * std::sqrt(groundFootprintFactor(tilt, viewW / viewH, halfFov) / area);
}

}  // namespace d2k::render
