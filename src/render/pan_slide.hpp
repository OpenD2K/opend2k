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
