#include "platform/subtitle_overlay.hpp"
#include "platform/pointer.hpp"
#include "platform/ui.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::platform::captions {
namespace {
SDL_FRect usable(SDL_Renderer* renderer) {
    int w = 0, h = 0;
    currentRenderOutputSize(renderer, &w, &h);
    SDL_Window* window = SDL_GetRenderWindow(renderer);
    SDL_Rect a{};
    if (!window || stereoPointer() || !SDL_GetWindowSafeArea(window, &a) || a.w <= 0 || a.h <= 0) return {0, 0, float(w), float(h)};
    const auto k = windowToFrame(window);
    return {a.x * k.x, a.y * k.y, a.w * k.x, a.h * k.y};
}
} // namespace

SDL_FRect draw(Ui& ui, const std::string& text, SDL_FRect safe) {
    if (text.empty()) return {};
    if (safe.w <= 0 || safe.h <= 0) safe = usable(ui.renderer());
    if (safe.w < 128 || safe.h < 60) return {};
    Ui::ModernScope modern(ui);
    Ui::BoldScope bold(ui);
    const float maxW = std::min(safe.w * .84f, safe.h * 1.38f);
    const float desired = std::max(14.f, std::min(safe.h * .049f, safe.w * .033f));
    float size = 1, dy = 0;
    std::vector<std::string> lines;
    auto fits = [&] {
        return std::all_of(lines.begin(), lines.end(), [&](const std::string& l) { return ui.textWidth(l, size) <= maxW; });
    };
    for (float factor : {1.f, .94f, .88f, .82f, .76f, .70f}) {
        size = desired * factor / std::max(1.f, ui.textHeight(1.f));
        dy = ui.textHeight(size);
        lines = ui.textLines(text, maxW, size);
        if (lines.size() <= 2 && fits()) break;
    }
    if (lines.empty()) return {};
    // Avoid a long first line followed by just a word. Use the same
    // Unicode break opportunities as the rest of the interface.
    if (lines.size() == 2 && fits()) {
        auto best = lines;
        float width = maxW;
        for (float f : {.95f, .89f, .83f, .77f, .71f, .65f, .59f, .53f}) {
            lines = ui.textLines(text, maxW * f, size);
            if (lines.size() != 2) break;
            const float candidate = std::max(ui.textWidth(lines[0], size), ui.textWidth(lines[1], size));
            if (candidate < width) {
                width = candidate;
                best = lines;
            }
        }
        lines = std::move(best);
    }
    // A manually edited track may contain an unbroken word or a
    // paragraph. It must not hide the rest of the picture.
    if (lines.size() > 3) {
        lines.resize(3);
        lines.back() += "...";
    }
    float width = 0;
    for (auto& line : lines) {
        line = ui.ellipsize(line, maxW, size);
        width = std::max(width, ui.textWidth(line, size));
    }
    const float padX = dy * .46f, padY = dy * .22f;
    const float centre = std::round(safe.x + safe.w * .5f);
    const float bottom = std::round(safe.y + safe.h * .942f);
    const float height = dy * float(lines.size()) + padY * 2;
    const SDL_FRect bounds{centre - width * .5f - padX, bottom - height, width + padX * 2, height};
    ui.fill(bounds, {7, 7, 9, 196});
    float y = bounds.y + padY - dy * .07f;
    for (const auto& line : lines) {
        ui.text(line, centre, std::round(y), {255, 249, 235, 255}, size, Align::Centre, true);
        y += dy;
    }
    return bounds;
}
} // namespace d2k::platform::captions
