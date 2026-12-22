#pragma once

#include <algorithm>
#include <string_view>

namespace d2k::render {

struct BarracksOffset {
    float east = 0, south = 0;
};

// In map pixels from the spawn spot. The walk on the installed 2x3 models
// starts just inside the hall. The ram and snake faces open towards the
// south-east. The eagle's working passage runs straight under the main arch.
// Use distance so a slow or blocked soldier waits inside, even after a load.
inline BarracksOffset barracksExit(std::string_view name, float across, float along) {
    if (along >= 28) return {};
    const bool ram = name == "HARKONNEN BARRACKS", coil = name == "ORDOS BARRACKS";
    if (!ram && !coil && name != "ATREIDES BARRACKS") return {};
    auto smooth = [](float t) {
        t = std::clamp(t, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    };
    // Shoulders stay between the jambs. Fan out to the game's chosen spot
    // only after clearing them. Even the shortest exit takes 32 pixels.
    const float join = smooth((along - 12) / 16);
    const float arc = coil ? 3.9f : ram ? 2.6f : 0.f;
    const float entry = arc ? -1.6f : 0.f;
    const float lane = entry + (arc - entry) * smooth(along / 14);
    const float inside = std::clamp(1 - along / 22, 0.f, 1.f);
    return {(lane - across) * (1 - join), -(coil ? 8.f : ram ? 5.f : 3.f) * inside * inside};
}

}  // namespace d2k::render
