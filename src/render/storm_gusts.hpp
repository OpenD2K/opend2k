#pragma once
// Small gusts at the end of the "Sandstorm" shroud's storm (docs/enhanced-graphics.md "The edge"): now and then a
// puff of dust breaks off the storm where the wind carries it into the explored ground, travels a few cells
// downwind - stretching, thinning - and is gone. Render only, pure (no SDL) and deterministic: every puff follows
// from the haze clock, the view and the shroud through hashes - never the simulation's RNG, nothing saved.
//
// Four channels, each with its own slot length (6.5 .. 9.2 s, so they never fall in step) and at most one puff per
// slot: a hashed point of the view is followed along the wind to the storm's edge (the last clear cell with the
// storm upwind of it: beyond the map counts as storm); the puff starts there, lives 3 .. 5.5 s and drifts slowly,
// 22 .. 34 px/s, with the wind (owner 2026-11-27: slow and heavy) - at most about six cells, fading over the second
// half. The shaders draw it as a ragged tongue of
// dust of low opacity and let it out only as far as the storm's other dust reaches (hazeFront).

#include <cstdint>
#include <functional>

namespace d2k::render {

struct HazeLook;

struct StormPuff {
    float x = 0, y = 0;  // its centre now (world px)
    float size = 0;      // half its length along the wind (px); across: 0.42 of it
    float alpha = 0;     // its strength now, 0 = none
    float travel = 0;    // how far along the wind it has come from where it began (px; storm-v5: at its area's own speed)
};

class StormGusts {
public:
    static constexpr int kPuffs = 4;
    static constexpr float kMaxAlpha = 0.32f;

    // The frame's puffs. clock: the haze clock (s). quad: the ground the view shows (its corners in order, world
    // px). wind: the wind's unit direction. cellsW / cellsH: the map; shrouded(x, y): that cell is fully shrouded
    // (asked for cells inside the map only).
    const StormPuff* update(double clock, const float quad[4][2], float windX, float windY, int cellsW, int cellsH,
                            const std::function<bool(int, int)>& shrouded);
    const StormPuff* puffs() const { return puff_; }
    // Into the look's uniforms (HazeLook::puff).
    void apply(HazeLook& look) const;

    // Channel c: its slot length (s); in slot k: when the puff starts (s), how long it lives (s), its speed (px/s).
    static double slotLength(int c);
    static double startOf(int c, std::int64_t slot);
    static float lifeOf(int c, std::int64_t slot);
    static float speedOf(int c, std::int64_t slot);
    // The strength `u` (0..1) of the way through a puff's life, of 1.
    static float envelope(float u);

private:
    struct Channel {
        std::int64_t slot = -1;  // the slot placed (its puff found or not)
        bool placed = false;
        float x0 = 0, y0 = 0;    // where it broke off
    };
    bool place(Channel& ch, int c, std::int64_t slot, const float quad[4][2], float wx, float wy, int cellsW, int cellsH,
               const std::function<bool(int, int)>& shrouded);
    Channel ch_[kPuffs];
    StormPuff puff_[kPuffs];
};

}  // namespace d2k::render
