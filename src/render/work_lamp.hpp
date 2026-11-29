// Pure (no SDL): the level of a harvester's work lamps. The game's Harvesting state is not steady while a
// harvester works: World::updateHarvesting sends it to MovingToHarvest and back every tick when a better spice
// cell is nearby but blocked by another harvester (the original's behaviour), so a lamp lit by the raw state
// blinked on for one tick in three (owner recording owner-2104, two harvesters at the storm edge). The lamps
// follow it through a hold, a fade out and a rise instead. Render only; the simulation is untouched.
#pragma once

#include <algorithm>

namespace d2k::render {

struct WorkLampHold {
    static constexpr double kHold = 0.6, kFadeOut = 0.5, kRise = 0.25;
    double lastOn = -1e9, onSince = -1e9;

    // Call once per frame with the unit's state and the effect clock; returns 0..1.
    float level(bool harvesting, double time) {
        if (harvesting) {
            if (time - lastOn > kHold + kFadeOut) onSince = time;  // was fully off: rise again
            lastOn = time;
        }
        const double since = time - lastOn;
        const float out = since <= kHold ? 1.0f : std::max(0.0f, 1.0f - float((since - kHold) / kFadeOut));
        return out * std::clamp(float((time - onSince) / kRise), 0.0f, 1.0f);
    }
};

}  // namespace d2k::render
