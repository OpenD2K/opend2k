#pragma once

#include <array>
#include <cmath>
#include <vector>

struct SDL_Texture;

namespace d2k::render {

// Each model has a premultiplied colour tile on the left and a ground
// shadow on the right. All positions are in world pixels until compositing.
struct ModelSheet {
    struct Cell { int x, y; };
    SDL_Texture* texture = nullptr;
    int grid = 0, pitch = 0, edge = 0;
    float cellSpan = 44, pivot = .60f, castHeight = 8;
    float sine = .65605903f, cosine = .75470958f;
    float castX = .585f, castY = .151f;
    float offsetX(int cells = 1) const { return float(cells) * castHeight * castX; }
    float offsetY(int cells = 1) const { return float(cells) * castHeight * castY; }
    float groundZ(float y) const { return y / sine; }
    float bearing(float yaw) const { return std::atan2(sine * std::sin(yaw), std::cos(yaw)); }
    // What a tile's model and its shadow take up of it (0..1). Most of a tile is empty, and drawing nothing costs as much as
    // drawing something: the shadow alone goes over the ground five times.
    struct Part { float x0 = 0, y0 = 0, x1 = 1, y1 = 1; };
    std::vector<std::array<Part, 2>> parts;  // per tile: the model, the shadow
    Part part(int i, bool shadow) const { return std::size_t(i) < parts.size() ? parts[std::size_t(i)][shadow] : Part{}; }
    Cell source(int i, bool shadow) const {
        return {i % grid * pitch + (shadow ? edge : 0), i / grid * pitch};
    }
};

}  // namespace d2k::render
