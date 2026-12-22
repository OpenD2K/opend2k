#pragma once

// Materials on the existing terrain, independent of the decoration pack.
// No gameplay state. An empty result means the map has no crossings.
#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

namespace d2k::render::crossings {

// terrain3_fs in terrain_v3_msl.hpp and shaders.hlsl consumes these cell codes.
// 1..9 timber stairs (3x3), 10..27 stone bridge (6x3), both in row-major order.
// Metal spans have variable widths and lengths. Low two bits mark a side support
// (1 left/top, 2 right/bottom). Bits 2..4 mark an end (1 near, 2 far, 3/4 broken).
inline constexpr int kMetal = 32, kVertical = 64;
std::vector<std::uint8_t> detect(std::string_view tileset, int w, int h, const std::vector<int>& tiles);

// Compare the current tiles with an existing flat or raised guide.
// A scripted edit can add a new crossing as well as remove one.
bool changed(std::string_view tileset, int w, int h, const std::vector<std::uint8_t>& built,
             const std::function<int(int, int)>& tileAt);
// The same comparison for a caller that waits until a script has finished: 0 = as built, else a hash of the
// current layout (it stays the same once the tiles stop changing). cell: a cell that differs (y * w + x).
std::uint64_t pending(std::string_view tileset, int w, int h, const std::vector<std::uint8_t>& built,
                      const std::function<int(int, int)>& tileAt, int* cell = nullptr);

struct Span {
    int x, y, length, width, code;  // first road cell, extent (cells), material
    bool vertical, brokenStart, brokenEnd;
};
std::vector<Span> spans(const std::vector<std::uint8_t>& codes, int w, int h);
// Reimagined only. A complete stone or metal kit can be lifted off the terrain.
// Codes with the high bit set have their material on the deck itself.
inline constexpr int kRaised = 128;
// The sand beneath a metal span must stay visible between the two banks.
// The approaches themselves include real cliff faces, unlike a severed end.
inline bool overSand(int code) {
    code &= ~kRaised;
    const int end = (code % kMetal) / 4;
    return code >= kMetal && (end == 0 || end >= 3);
}
void markRaised(std::vector<std::uint8_t>& codes, int w, int h);

// Fit a heightfield with (w * sub + 1) by (h * sub + 1) vertices to the spans.
// Where present the base for future spice refreshes gets the same adjustment.
// A cell drive mask limits the grade at a bridge approach without filling ravines.
void fit(const std::vector<std::uint8_t>& codes, int w, int h, int sub,
         std::vector<float>& heights, std::vector<float>& base,
         const std::vector<std::uint8_t>& drive = {}, float ramp = .35f);

}  // namespace d2k::render::crossings
