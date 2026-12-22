#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <span>

namespace d2k::render {

namespace house_mark {
struct BadgeTriangle {
    int colour;
    int x0, y0, x1, y1, x2, y2;
};
#include "render/house_marks.inc"
inline constexpr std::span<const BadgeTriangle> badges[]{eagle, bull, serpent, lion};
}  // namespace house_mark

// A single set of insignia for the player table, results and the Emperor's
// inactive radar. The large crest can take light from the upper left.
inline void drawHouseMark(SDL_Renderer* renderer, int house, float x, float y, float size, bool shaded = false) {
    using namespace house_mark;
    if (house < 0 || house >= int(std::size(badges))) return;
    constexpr SDL_FColor tones[]{{1, .96f, .83f, 1}, {1, .74f, .35f, 1}, {.12f, .09f, .07f, 1}};
    constexpr auto capacity = std::max({std::size(eagle), std::size(bull), std::size(serpent), std::size(lion)});
    SDL_Vertex vertices[3 * capacity];
    const float k = size / 240.f;
    int count = 0;
    for (const auto& t : badges[house]) {
        const auto c = tones[t.colour];
        auto vertex = [&](int px, int py) {
            const float light = shaded ? std::clamp(.78f - py / 380.f - px / 700.f, .34f, 1.f) : 1.f;
            const SDL_FColor paint{c.r * light, c.g * light, c.b * light, 1};
            vertices[count++] = {{x + px * k, y + py * k}, paint, {}};
        };
        vertex(t.x0, t.y0);
        vertex(t.x1, t.y1);
        vertex(t.x2, t.y2);
    }
    SDL_RenderGeometry(renderer, nullptr, vertices, count, nullptr, 0);
}

}  // namespace d2k::render
