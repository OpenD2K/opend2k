#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace d2k::render3d {

// Off-screen prefetch keeps a tile warm, but must yield to the visible area.
// A bake job holds a pointer, so even off screen it pins the tile until submit.
struct DetailUse {
    std::uint64_t lastUsed = 0, pinned = 0;
    void pin(std::uint64_t frame) { lastUsed = pinned = frame; }
    void prefetch(std::uint64_t frame) { lastUsed = frame; }
    bool evictable(std::uint64_t frame, bool visibleRequest) const {
        return pinned < frame && (visibleRequest || lastUsed < frame);
    }
};

// Android shares memory with the CPU. Reserve only the visible working set,
// including a partial tile on each edge at the worst pan alignment. Keep
// the same limit for a whole pan and bound the cost on oversized displays.
constexpr std::size_t kMobileDetailBytes = 32u << 20;
inline std::size_t mobileDetailBudget(int width, int height, float cellPixels, int ppc, int cellsPerTile) {
    const double tilePixels = double(cellPixels) * cellsPerTile;
    const auto count = [=](int n) { return std::size_t(std::ceil(n / tilePixels)) + 1; };
    const std::size_t side = std::size_t(ppc) * cellsPerTile;
    const std::size_t visible = count(width) * count(height) * side * side * 4;
    return std::clamp(visible, kMobileDetailBytes, 2 * kMobileDetailBytes);
}

}  // namespace d2k::render3d
