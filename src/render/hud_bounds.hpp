#pragma once

#include <algorithm>

namespace d2k::render {

// Horizontal limits for desktop instruments, in output pixels. These limits
// never scale the world or remap mouse coordinates. Right is exclusive.
struct HudBounds {
    int left = 0, right = 0;

    static constexpr long long spanFor(int h, int aspect) {
        return (1LL * h * aspect + 4) / 9;
    }
    // Use the same pixel rounding for the selector and the battlefield.
    static constexpr bool fits(int w, int h, int aspect) {
        return aspect == 0 || (w > 0 && h > 0 && (aspect == 16 || aspect == 21 || aspect == 32)
                               && spanFor(h, aspect) <= w);
    }
    // Custom widths are stored relative to height, so they survive density
    // and resolution changes. Named ratios from older settings stay exact.
    static constexpr int kRatioScale = 100000;
    static constexpr int minimum(int w, int h) { return std::min(w, std::max(640, h)); }
    static constexpr int ratioOf(int width, int height) {
        if (width <= 0 || height <= 0) return 0;
        return int(std::min(1000LL * kRatioScale, (1LL * width * kRatioScale + height / 2) / height));
    }
    static constexpr HudBounds centered(int w, int h, int aspect, int ratio = 0) {
        if (w <= 0 || h <= 0 || !fits(w, h, aspect)) return {0, w};
        const auto requested = aspect ? spanFor(h, aspect) :
            ratio > 0 ? (1LL * ratio * h + kRatioScale / 2) / kRatioScale : w;
        const int span = std::clamp(int(std::min<long long>(w, requested)), minimum(w, h), w);
        const int x = (w - span) / 2;
        return {x, x + span};
    }

    constexpr int width() const { return right - left; }
    constexpr int panelStart(int panelWidth) const { return left + std::max(64, width() - panelWidth); }
};

// The game can be letterboxed inside a window with a different aspect ratio.
// Use the same available stops for dragging, the guide marks and the buttons.
struct HudWidthStops {
    int w, h, outW, outH;
    static constexpr int aspects[] = {16, 21, 32};

    constexpr bool available(int a) const {
        return a && HudBounds::fits(w, h, a) && HudBounds::fits(outW, outH, a)
            && HudBounds::spanFor(h, a) >= HudBounds::minimum(w, h);
    }

    // Distances are whole widths in game pixels. Allow a little more travel
    // to leave a stop than to enter it. A zero radius keeps arrow keys precise.
    constexpr void choose(int wanted, int radius, int& aspect, int& ratio) const {
        wanted = std::clamp(wanted, HudBounds::minimum(w, h), w);
        const int previous = aspect;
        aspect = ratio = 0;
        for (int a : aspects) {
            if (!available(a)) continue;
            const int width = int(HudBounds::spanFor(h, a));
            const int tolerance = a == previous ? radius + radius / 2 : radius;
            if (wanted == w && width < w) continue;
            if (width - tolerance <= wanted && wanted <= width + tolerance) {
                aspect = a;
                return;
            }
        }
        // An exact native 16:9, 21:9 or 32:9 remains a named preference.
        // Full follows the whole window when its aspect changes.
        if (wanted < w - radius / 2) ratio = HudBounds::ratioOf(wanted, h);
    }
};

}  // namespace d2k::render
