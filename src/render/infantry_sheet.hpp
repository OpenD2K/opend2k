#pragma once

#include "render/model_sheet.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace d2k::render {

// A single frame's animated infantry. Each soldier occupies a square in the left half, with
// the matching projected shadow in the right half. Unlisted units keep their normal sprites.
// Positions are in screen pixels and the pivot is always the point between the feet.
struct InfantrySheet : ModelSheet {
    static constexpr float span = 44.0f;  // world pixels, including transparent padding
    static constexpr float foot = 0.60f;
    // The barracks art covers the back of the exit cell. Begin the walk half a tile
    // inside it and blend the last step into the displayed path at matching speed.
    struct Door {
        float remaining;
        float lintel;  // map Y at the bottom of the visible lintel (0 for an uncut tile)
        float inset() const { return 16.f * remaining * remaining; }
        float light() const { return 1.f - .72f * remaining * remaining * (3.f - 2.f * remaining); }
    };
    static Door arch(std::string_view name, float y, float centre) {
        // Measured on the Enhanced images relative to the 2x3 footprint.
        // The eagle's working arch sits further forward than the other two.
        const bool eagle = name == "ATREIDES BARRACKS", ram = name == "HARKONNEN BARRACKS";
        if (!eagle && !ram && name != "ORDOS BARRACKS") return {};
        const float distance = y - (centre - 2);
        // At the eagle gate the feet reach the front step six pixels
        // into the walk. Ease the clip above the helmet as it passes
        // in front of the arch, including at the largest infantry size.
        const float out = eagle ? std::clamp((distance - 6.f) / 6.f, 0.f, 1.f) : 0.f;
        const float lift = 16.f * out * out * (3.f - 2.f * out);
        return {(eagle ? .75f : 1.f) * std::clamp(1.f - distance / 16.f, 0.f, 1.f),
                centre - (eagle ? 3.8f : ram ? 11.f : 12.f) - lift};
    }
    static Door leaving(std::uint32_t ticks, float phase) {
        const float age = float(ticks) + std::clamp(phase, 0.f, 1.f);
        return {std::max(0.f, 1.f - age / 16.f), 0};
    }
    // The effect renderer expects a map position and a separate height.
    // Apply the sheet projection before subtracting the height on screen.
    struct Offset { float x, y, z; };
    Offset project(float x, float y, float z, float scale, float pivot, Door door) const {
        return {scale * x, pivot - door.inset() + scale * sine * z, scale * cosine * y};
    }
    struct Slot { int tile = -1; float alpha = 1.f; Door door{}; std::optional<Offset> tip; };
    struct Rect { float x, y, size; };

    // Known from the pack before the asynchronous sprite prefetch runs.
    std::vector<std::uint8_t> rigged;
    bool supports(int type, int action) const {
        return std::size_t(type) < rigged.size() && rigged[std::size_t(type)] && unsigned(action) < 16 && action != 13;
    }
    static int capacity(int limit) { return (limit / 32) * (limit / 32); }
    bool layout(int count, float pixelsPerUnit, int limit) {
        slots_.clear();
        texture = nullptr;
        if (count < 1 || count > capacity(limit)) return false;
        grid = int(std::ceil(std::sqrt(double(count))));
        // Keep subpixel detail at normal zoom and spend fewer texels per soldier in large armies.
        const float ideal = std::clamp(pixelsPerUnit * span * 1.18f, 48.0f, 448.0f);
        pitch = std::min(int(std::ceil(ideal / 8.0f)) * 8, (limit / grid) & ~1);
        edge = grid * pitch;
        return true;
    }
    static Rect target(float x, float y, float scale) {
        const float w = scale * span;
        return {x - .5f * w, y - foot * w, w};
    }
    void assign(int side, int index, int i, float alpha = 1.f, Door door = {}, std::optional<Offset> tip = {}) {
        slots_[key(side, index)] = {i, alpha, door, tip};
    }
    Slot slot(int side, int index) const {
        const auto it = slots_.find(key(side, index));
        return it == slots_.end() ? Slot{} : it->second;
    }

private:
    static std::uint32_t key(int side, int index) { return std::uint32_t(side) << 16 | std::uint32_t(index); }
    std::unordered_map<std::uint32_t, Slot> slots_;
};

}  // namespace d2k::render
