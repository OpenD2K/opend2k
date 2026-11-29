#pragma once
// The sandstorm's motion field (storm-v5; docs/enhanced-graphics.md "Storm motion"): the CPU twin of hzMotion in
// render3d/haze_msl.hpp / shaders.hlsl (change together). Pure, no SDL. The storm's local time runs at 1/3 .. 1/2 of
// the haze clock's speed (v3 ran on the clock itself), the speed a slow wave in time whose phase comes from large smooth
// noise (~30 cells), so some areas creep at a third while others roll at a half; the drift also turns from area to area
// (bounded: no ever-growing shear).
#include <cmath>

namespace d2k::render::storm_motion {

constexpr float kSlowMean = 5.0f / 12.0f;  // the mean speed: 1/2.4 of v3's
constexpr float kSlowSwing = 1.0f / 12.0f; // the speed lies in kSlowMean +- this: 1/3 .. 1/2

inline float fract(float x) { return x - std::floor(x); }
// The shaders' hazeHash / hazeNoise (value noise, quintic).
inline float hash2(float x, float y) {
    float p[3] = {fract(x * 0.1031f), fract(y * 0.1031f), fract(x * 0.1031f)};
    const float d = p[0] * (p[1] + 33.33f) + p[1] * (p[2] + 33.33f) + p[2] * (p[0] + 33.33f);
    for (float& v : p) v += d;
    return fract((p[0] + p[1]) * p[2]);
}
inline float noise(float x, float y) {
    const float ix = std::floor(x), iy = std::floor(y), fx = x - ix, fy = y - iy;
    const float sx = fx * fx * fx * (fx * (fx * 6.0f - 15.0f) + 10.0f), sy = fy * fy * fy * (fy * (fy * 6.0f - 15.0f) + 10.0f);
    const float a = hash2(ix, iy), b = hash2(ix + 1, iy), c = hash2(ix, iy + 1), d = hash2(ix + 1, iy + 1);
    const float u = a + (b - a) * sx, v = c + (d - c) * sx;
    return u + (v - u) * sy;
}

// The speed factor (against v3) at ground point (x, y) px, clock t s: kSlowMean +- kSlowSwing.
inline float speedAt(float x, float y, double t) {
    const float tf = float(t);
    const float x1 = tf * 0.029920f + noise(x * (1.0f / 980.0f) + 11.3f, y * (1.0f / 980.0f) + 5.7f) * 6.2832f;
    const float x2 = tf * 0.018644f + noise(x * (1.0f / 1450.0f) + 29.1f, y * (1.0f / 1450.0f) + 3.3f) * 6.2832f;
    return kSlowMean + kSlowSwing * 0.5f * (std::cos(x1) + std::cos(x2));
}
// The area's own wind at (x, y), clock t: the drift's velocity (against v3's speed), main wind (wx, wy) included.
inline void velocityAt(float x, float y, double t, float wx, float wy, float out[2]) {
    const float tf = float(t);
    const float s = speedAt(x, y, t);
    const float y1 = tf * 0.062832f + noise(x * (1.0f / 800.0f) + 7.9f, y * (1.0f / 800.0f) + 41.3f) * 6.2832f;
    const float y2 = tf * 0.036960f + noise(x * (1.0f / 1920.0f) + 53.1f, y * (1.0f / 1920.0f) + 17.7f) * 6.2832f;
    out[0] = wx * s + 0.26f * std::cos(y1) + 0.14f * std::cos(y2);
    out[1] = wy * s + 0.26f * std::sin(y1) + 0.14f * std::sin(y2);
}

}  // namespace d2k::render::storm_motion
