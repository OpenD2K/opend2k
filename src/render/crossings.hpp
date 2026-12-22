#pragma once

// Materials on the existing terrain, independent of the decoration pack.
// No gameplay state. An empty result means the map has no crossings.
#include <cstdint>
#include <string_view>
#include <vector>

namespace d2k::render::crossings {

// terrain3_fs in terrain_v3_msl.hpp and shaders.hlsl consumes these cell codes.
// 1..9 timber stairs (3x3), 10..27 stone bridge (6x3), both in row-major order.
// Metal spans have variable widths and lengths. Low two bits mark a side support
// (1 left/top, 2 right/bottom). Bits 2..4 mark an end (1 near, 2 far, 3/4 broken).
inline constexpr int kMetal = 32, kVertical = 64;
std::vector<std::uint8_t> detect(std::string_view tileset, int w, int h, const std::vector<int>& tiles);

// Fit a heightfield with (w * sub + 1) by (h * sub + 1) vertices to the spans.
// Where present the base for future spice refreshes gets the same adjustment.
void fit(const std::vector<std::uint8_t>& codes, int w, int h, int sub,
         std::vector<float>& heights, std::vector<float>& base);

}  // namespace d2k::render::crossings
