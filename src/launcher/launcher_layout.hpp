// Window sizes and events use SDL window coordinates. Text and shapes use renderer
// pixels. The two have the same size on Windows even at 200% desktop scaling.
#pragma once

#include <algorithm>
#include <cmath>

namespace d2k::launcher {

struct WindowSize {
    int w, h, minW, minH;
};

inline WindowSize windowSize(int usableW, int usableH, float contentScale, float width = 760, float height = 540) {
    const float s = contentScale > 0 ? contentScale : 1.f;
    auto units = [s](float pt) { return std::max(1, int(std::lround(s * pt))); };
    // Usable bounds exclude the task bar but include the window frame and title.
    const int minW = units(560), minH = units(420);
    const int w = std::max(minW, units(width)), h = std::max(minH, units(height));
    const int fitW = usableW > 0 ? std::min(w, std::max(1, usableW - units(24))) : w;
    const int fitH = usableH > 0 ? std::min(h, std::max(1, usableH - units(52))) : h;
    return {fitW, fitH, std::min(minW, fitW), std::min(minH, fitH)};
}

struct Layout {
    float scale, width, height;   // pixels per UI unit, then size in UI units
    float mouseScaleX, mouseScaleY;
    bool twoRows() const { return width < 24 * 2 + 150 * 4 + 10 * 3; }
};

// Called for a drawable window only. On a small work area, fit the minimum layout
// into the available pixels instead of cutting off the bottom row.
inline Layout layout(int pixelW, int pixelH, int windowW, int windowH, float displayScale) {
    const float density = float(pixelW) / float(windowW);
    const float scale = std::min({displayScale > 0 ? displayScale : density, pixelW / 560.f, pixelH / 420.f});
    const float w = pixelW / scale, h = pixelH / scale;
    return {scale, w, h, w / windowW, h / windowH};
}

}  // namespace d2k::launcher
