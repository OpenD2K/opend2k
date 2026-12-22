#pragma once
// The same physical hit boxes drive mouse, touch and D-pad navigation.
// Keep the target visible on the opposite side of the screen when possible.
#include "game/world.hpp"
#include <SDL3/SDL_rect.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace d2k::platform {
struct AllyPanelLayout {
    using C = game::AllyCommand;
    static constexpr std::array<C, 12> commands{C::Defend, C::Attack,  C::GuardBase, C::Retreat, C::Escort, C::Follow,
                                                C::Tanks,  C::AntiAir, C::Units,     C::Credits, C::Cancel, C::None};
    SDL_FRect box{};
    float k = 1;
    bool transfers = false, selectorVisible = false;

    AllyPanelLayout(SDL_FRect safe, float anchor, float size, bool gifts, bool many) : transfers(gifts), selectorVisible(many) {
        const float h = 104.f + rows() * 44.f;
        const float space = std::max(anchor - safe.x, safe.x + safe.w - anchor);
        const float beside = std::max(.97f, (space - 7) / 450.f);
        k = std::max(0.f, std::min({(safe.w - 12) / 428.f, (safe.h - 12) / h, size, beside}));
        const float left = safe.x + 6, right = safe.x + safe.w - 6 - 428 * k;
        const float gap = 22 * k;
        float x = anchor > safe.x + safe.w * .5f ? anchor - 428 * k - gap : anchor + gap;
        box = {std::clamp(x, left, std::max(left, right)), safe.y + (safe.h - h * k) * .5f, 428 * k, h * k};
    }
    SDL_FRect rect(float x, float y, float w, float h) const { return {box.x + x * k, box.y + y * k, w * k, h * k}; }
    int rows() const { return transfers ? 6 : 5; }
    int cells() const { return 2 * rows(); }
    SDL_FRect selector() const { return rect(12, 6, 404, 42); }
    SDL_FRect cell(int i) const { return rect(12.f + (i % 2) * 204, 53.f + (i / 2) * 44, 200, 41); }
    C command(int i) const {
        if (i < 0 || i >= cells()) return C::None;
        return commands[i + (!transfers && i >= 8 ? 2 : 0)];
    }
    int hit(float x, float y) const {
        auto contains = [=](SDL_FRect r) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; };
        if (selectorVisible && contains(selector())) return cells();
        for (int i = 0; i < cells(); ++i)
            if (contains(cell(i))) return i;
        return -1;
    }
    int step(int i, int d) const {
        if (i >= cells()) return d == 0 ? cells() - 2 : (d == 2 ? 0 : cells());
        if (d == 1 || d == 3) return i ^ 1;
        const int to = i + (d == 0 ? -2 : 2);
        if (to >= 0 && to < cells()) return to;
        return selectorVisible ? cells() : (to + cells()) % cells();
    }
};
} // namespace d2k::platform
