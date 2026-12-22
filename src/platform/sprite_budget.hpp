#pragma once
// How much memory the prepared sprite textures of one game may take (render/sprites.hpp setMemoryBudget;
// docs/performance.md "The sprite cache"). Pure logic (no SDL): game_test checks it.

#include <algorithm>

namespace d2k::platform {

struct SpriteBudget {
    int mb = 512;             // over it the sprites not drawn for the longest time are freed
    int fillMb = 0;           // below it the rest of the map is prepared too, so a jump of the camera finds its art ready
    int neighbours = 1;       // frames prepared on each side of a frame drawn for the first time
};

// ramMb: SDL_GetSystemRAM (0 = unknown). split: two caches run side by side.
inline SpriteBudget spriteBudget(bool devicePlatform, bool phone, bool split, int ramMb) {
    if (devicePlatform) return {phone ? 256 : 384, 0, 1};
    if (split) return {512, 0, 1};
    // 512 MB up to 16 GB of memory, 768 MB from 24 GB.
    const int mb = ramMb <= 0 ? 512 : std::clamp(ramMb / 32, 512, 768);
    return {mb, mb * 6 / 10, 1};
}

}  // namespace d2k::platform
