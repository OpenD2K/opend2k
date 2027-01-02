#pragma once
// Which parts of a full-screen pass have anything to draw. A pass over every pixel of a 1440p view costs milliseconds on a
// slow graphics chip even where it adds nothing, so the Sandstorm shroud and the Dust haze draw only the screen blocks
// this finds. Pure (no SDL), tested by game_test.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace d2k::render {

// Counts of set texels in any rectangle of a grid in constant time (a summed-area table).
class BlockMask {
public:
    template <class Set>  // set(x, y): whether the texel holds anything
    void build(int w, int h, Set&& set) {
        w_ = std::max(0, w);
        h_ = std::max(0, h);
        sum_.assign(std::size_t(w_ + 1) * std::size_t(h_ + 1), 0);
        for (int y = 0; y < h_; ++y) {
            std::uint32_t row = 0;
            for (int x = 0; x < w_; ++x) {
                row += set(x, y) ? 1u : 0u;
                at(x + 1, y + 1) = at(x + 1, y) + row;
            }
        }
    }
    bool empty() const { return w_ == 0 || h_ == 0; }
    int width() const { return w_; }
    int height() const { return h_; }
    // Whether anything is set in texels x0..x1, y0..y1 (inclusive, clamped to the grid as clamped addressing does).
    bool any(int x0, int y0, int x1, int y1) const {
        if (empty()) return true;
        x0 = std::clamp(x0, 0, w_ - 1), x1 = std::clamp(x1, x0, w_ - 1);
        y0 = std::clamp(y0, 0, h_ - 1), y1 = std::clamp(y1, y0, h_ - 1);
        return at(x1 + 1, y1 + 1) + at(x0, y0) != at(x0, y1 + 1) + at(x1 + 1, y0);
    }
    // The same with both axes repeating (wrapped addressing).
    bool anyWrapped(int x0, int y0, int x1, int y1) const {
        if (empty()) return true;
        if (x1 - x0 + 1 >= w_) x0 = 0, x1 = w_ - 1;
        if (y1 - y0 + 1 >= h_) y0 = 0, y1 = h_ - 1;
        const auto wrap = [](int v, int n) { return ((v % n) + n) % n; };
        const int ax = wrap(x0, w_), bx = ax + (x1 - x0), ay = wrap(y0, h_), by = ay + (y1 - y0);
        const auto rows = [&](int ya, int yb) {
            return any(ax, ya, std::min(bx, w_ - 1), yb) || (bx >= w_ && any(0, ya, bx - w_, yb));
        };
        return rows(ay, std::min(by, h_ - 1)) || (by >= h_ && rows(0, by - h_));
    }

private:
    std::uint32_t& at(int x, int y) { return sum_[std::size_t(y) * std::size_t(w_ + 1) + std::size_t(x)]; }
    std::uint32_t at(int x, int y) const { return sum_[std::size_t(y) * std::size_t(w_ + 1) + std::size_t(x)]; }
    int w_ = 0, h_ = 0;
    std::vector<std::uint32_t> sum_;
};

struct BlockRect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // screen pixels, x1 / y1 exclusive
};

// The view (viewW x viewH) in blocks of kBlockPx: those for which wanted(x0, y0, x1, y1) holds, neighbours in a row joined.
// They never overlap and share whole-pixel edges, so a blended pass over them equals one over the whole view.
constexpr int kBlockPx = 64;
template <class Wanted>
void blocksWanted(int viewW, int viewH, std::vector<BlockRect>& out, Wanted&& wanted) {
    out.clear();
    for (int y = 0; y < viewH; y += kBlockPx) {
        const int y1 = std::min(y + kBlockPx, viewH);
        bool open = false;
        for (int x = 0; x < viewW; x += kBlockPx) {
            const int x1 = std::min(x + kBlockPx, viewW);
            if (!wanted(x, y, x1, y1)) {
                open = false;
            } else if (open) {
                out.back().x1 = x1;
            } else {
                out.push_back({x, y, x1, y1});
                open = true;
            }
        }
    }
}

// The Sandstorm shroud: whether the storm can show anything within the map-pixel rectangle. Its shader (haze2d_fs) leaves a
// point clear when the mask is clear there, at the look-up point its edge warp bends by at most kStormWarpPx per axis, and
// 64 / 128 px upwind of that. Near the map's edges and beyond them it is always storm.
constexpr float kStormWarpPx = 54.0f, kStormUpwindPx = 128.0f, kStormRimPx = 16.0f;
inline bool stormReaches(const BlockMask& mask, float texelPx, float mapW, float mapH, float windX, float windY, float x0,
                         float y0, float x1, float y1) {
    x0 -= kStormWarpPx + std::max(0.0f, windX * kStormUpwindPx);
    x1 += kStormWarpPx + std::max(0.0f, -windX * kStormUpwindPx);
    y0 -= kStormWarpPx + std::max(0.0f, windY * kStormUpwindPx);
    y1 += kStormWarpPx + std::max(0.0f, -windY * kStormUpwindPx);
    if (x0 <= kStormRimPx || y0 <= kStormRimPx || x1 >= mapW - kStormRimPx || y1 >= mapH - kStormRimPx) return true;
    // (one texel more on every side: the mask is stretched with linear filtering)
    return mask.any(int(x0 / texelPx) - 1, int(y0 / texelPx) - 1, int(x1 / texelPx) + 1, int(y1 / texelPx) + 1);
}

// The same, closer, where the range the warp bends by within the rectangle is known (ShroudHaze2D::warpRange). `any`: the
// mask's texels with anything in them, read at the point itself; `dark`: those of the storm, read at the bent points.
struct WarpRange {
    float x0 = -kStormWarpPx, y0 = -kStormWarpPx, x1 = kStormWarpPx, y1 = kStormWarpPx;
};
inline bool stormReaches(const BlockMask& any, const BlockMask& dark, const WarpRange& warp, float texelPx, float mapW, float mapH,
                         float windX, float windY, float x0, float y0, float x1, float y1) {
    const float rim = kStormWarpPx + kStormUpwindPx + kStormRimPx;
    if (x0 <= rim || y0 <= rim || x1 >= mapW - rim || y1 >= mapH - rim)  // near the map's edges, where the warp fades out
        return stormReaches(any, texelPx, mapW, mapH, windX, windY, x0, y0, x1, y1);
    const auto hit = [&](const BlockMask& m, float ax, float ay, float bx, float by) {
        return m.any(int(ax / texelPx) - 1, int(ay / texelPx) - 1, int(bx / texelPx) + 1, int(by / texelPx) + 1);
    };
    if (hit(any, x0, y0, x1, y1)) return true;
    for (int i = 0; i < 3; ++i) {
        const float ux = windX * 0.5f * kStormUpwindPx * float(i), uy = windY * 0.5f * kStormUpwindPx * float(i);
        if (hit(dark, x0 + warp.x0 - ux, y0 + warp.y0 - uy, x1 + warp.x1 - ux, y1 + warp.y1 - uy)) return true;
    }
    return false;
}

}  // namespace d2k::render
