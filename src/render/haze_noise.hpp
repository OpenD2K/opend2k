#pragma once
// The tiling noise of the "Sandstorm" shroud (render/shroud_haze.hpp; docs/enhanced-graphics.md "Sandstorm shroud"):
// two small RGBA8 textures baked once on the CPU. The haze shaders (render3d/haze_msl.hpp, shaders.hlsl) sample them
// at several scales, speeds and stretches along the wind - a few mip-mapped fetches instead of many procedural
// octaves, so the fine detail fades by itself where a screen pixel covers many texels (zoomed out, far away in 3D) -
// and the shader-free 2D path bakes its layers from the same arrays. Pure (no SDL), deterministic.
//
// Each texture is a height field with its slopes, so one fetch lights it from any direction:
//   r = height 0..1, g / b = d height / d u, d height / d v (height per tile; code 128 = flat, see slope()),
//   a = cloud: a second, independent smooth noise (its own low octaves); wisp: sparse soft specks (blowing sand).
// cloud: billowy dust (a warped gradient-noise fbm rounded by cell noise: domes with creases between them).
// wisp: stringy dust (a ridged fbm), meant to be stretched along the wind into streaks and strands.

#include <cstdint>
#include <vector>

namespace d2k::render {

struct HazeNoise {
    static constexpr int kCloudSize = 256, kWispSize = 512;  // texels per side; both tile
    // The slope code: byte = 128 + slope x 127 / kSlopeRange (clamped); slope in height per tile.
    static constexpr float kSlopeRange = 32.0f;
    std::vector<std::uint8_t> cloud, wisp;  // RGBA8, row-major

    static float slope(std::uint8_t code) { return (float(code) - 128.0f) * (kSlopeRange / 127.0f); }
};

// Baked once (~60 ms in a Release build, several times that in a Debug one) on a worker thread:
// hazeNoisePrewarm() starts it (cheap; call it when a game with the Sandstorm look starts), hazeNoise() waits for it.
void hazeNoisePrewarm();
const HazeNoise& hazeNoise();

// The next mip level of an n x n RGBA8 image (2 x 2 box filter; n even).
std::vector<std::uint8_t> hazeNoiseHalf(const std::vector<std::uint8_t>& px, int n);

}  // namespace d2k::render
