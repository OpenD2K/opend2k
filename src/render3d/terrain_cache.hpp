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


// The level (index into ppc[], texels per cell) whose visible tiles fit the budget: when the wanted one does not
// (4K output on Android), the next lower one for the whole view, so no visible tile is left at the chunks'
// stretched picture while the camera rests. Never below a level sharper than the chunks (basePpc): then `want` stays.
inline int fitDetailLevel(int want, const int* ppc, int basePpc, int width, int height, float cellPixels, int cellsPerTile,
                          std::size_t budget) {
    if (want < 0 || cellPixels <= 0) return want;
    const double tilePixels = double(cellPixels) * cellsPerTile;
    const auto count = [=](int n) { return std::size_t(std::ceil(n / tilePixels)) + 1; };
    const std::size_t tiles = count(width) * count(height);
    int level = want;
    for (; level >= 0 && ppc[level] > basePpc; --level) {
        const std::size_t side = std::size_t(ppc[level]) * cellsPerTile;
        if (tiles * side * side * 4 <= budget) return level;
    }
    return std::min(want, level + 1);  // none fits: the lowest one that is still sharper than the chunks
}

// Work that failed for lack of graphics memory (or one lost submission) while the device lives: tried again after a
// pause that doubles, so a phone never spends every frame on it. Times in seconds.
class RetryAfter {
public:
    void failed(double now) {
        until_ = now + pause_;
        pause_ = std::min(pause_ * 2, 60.0);
        waiting_ = true;
    }
    void succeeded() { *this = {}; }
    bool failing() const { return waiting_; }
    bool paused(double now) const { return waiting_ && now < until_; }

private:
    double until_ = 0, pause_ = 3;
    bool waiting_ = false;
};

// A script may repaint a bridge in several steps: the terrain is rebuilt once, when the layout has been the same for a
// second (at the latest five seconds after the first change). layout: crossings::pending, 0 = nothing to do.
class LayoutSettle {
public:
    bool ready(std::uint64_t layout, double now) {
        if (!layout) {
            layout_ = 0;
            return false;
        }
        if (!layout_) first_ = now;
        if (layout != layout_) since_ = now;
        layout_ = layout;
        if (now - since_ < 1.0 && now - first_ < 5.0) return false;
        layout_ = 0;
        return true;
    }

private:
    std::uint64_t layout_ = 0;
    double since_ = 0, first_ = 0;
};

}  // namespace d2k::render3d
