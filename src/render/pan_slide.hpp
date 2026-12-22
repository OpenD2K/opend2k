#pragma once
// Edge sliding for the 3D camera pan (issue #19): the pan is turned by the camera's yaw, so with the view rotated
// a little, a key / edge scroll that runs ALONG a map edge also has a component pointing out of the map. Clamping
// per world axis alone leaves only cos(yaw) of the speed along the edge. slidePan() drops the blocked axis and
// gives the free one back the speed the player asked for. Pure math (no SDL), tested by game_test.
#include <algorithm>
#include <cmath>

namespace d2k::render {

struct PanRange {
    float lo = 0, hi = 0;  // allowed [lo, hi] of the view centre on one world axis
};

// In the 3D sandstorm the camera can look at any tile, plus a strip of fog.
// When the map is small, allow it to move across the spare space without
// changing modes at the zoom where the last corner comes into view.
inline void stormPanRanges(float mapW, float mapH, float hw, float hh, float c, float s,
                           float margin, PanRange& rx, PanRange& ry) {
    if (hw <= 0 || hh <= 0) {
        rx = {0, mapW};
        ry = {0, mapH};
        return;
    }
    c = std::abs(c);
    s = std::abs(s);
    // Keep some playable ground visible even at maximum zoom in a small window.
    const float pad = std::clamp(margin, 0.f, 0.5f * std::min(hw, hh));
    const float extraX = std::max(0.f, hw * c * c + hh * s * s - mapW - pad);
    const float extraY = std::max(0.f, hh * c * c + hw * s * s - mapH - pad);
    // At a diagonal the nearest corner can slip below the screen. Allow for
    // perspective on the near side: tan(FOV/2) * sin(max tilt) < 0.25 (Camera3D).
    // Keep that corner inside the frame, scaling only the extra overview travel.
    const float u = (extraX * c + extraY * s) / hw, v = (extraX * s + extraY * c) / hh;
    const float inset = pad * (c + s);
    const float scale = std::max({1.f, v / (0.90f - inset / hh),
                                 (u + 0.25f * v) / (0.95f - inset / hw - 0.25f * inset / hh)});
    const float x = pad + extraX / scale, y = pad + extraY / scale;
    rx = {-x, mapW + x};
    ry = {-y, mapH + y};
}

// (dx, dy) = the world move requested, (cx, cy) = the current centre. Returns the move to apply (the result
// stays inside the ranges, up to float rounding). keepSpeed: a blocked axis hands its speed to the free one.
// Only when the requested direction is within ~45 degrees of the free axis (fully) fading out to 60 degrees (raw
// projection): pushing straight into the edge does not make the view run sideways.
inline void slidePan(float dx, float dy, float cx, float cy, PanRange rx, PanRange ry, bool keepSpeed, float& outX, float& outY) {
    const float eps = 0.001f;
    const float nx = std::clamp(cx + dx, rx.lo, rx.hi) - cx, ny = std::clamp(cy + dy, ry.lo, ry.hi) - cy;
    outX = nx;
    outY = ny;
    if (!keepSpeed) return;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-6f) return;
    const bool blockX = std::abs(dx) > eps && std::abs(nx - dx) > eps;
    const bool blockY = std::abs(dy) > eps && std::abs(ny - dy) > eps;
    if (blockX == blockY) return;  // free, or a corner: nothing to slide along
    const float freeD = blockX ? dy : dx;
    const float c = std::abs(freeD) / len;                              // cosine to the free axis
    const float t = std::clamp((c - 0.5f) / (0.70710678f - 0.5f), 0.0f, 1.0f);
    const float mag = len * (c + (1.0f - c) * t);
    const float want = freeD < 0 ? -mag : mag;
    if (blockX) {
        outX = nx;
        outY = std::clamp(cy + want, ry.lo, ry.hi) - cy;
    } else {
        outY = ny;
        outX = std::clamp(cx + want, rx.lo, rx.hi) - cx;
    }
}

}  // namespace d2k::render
