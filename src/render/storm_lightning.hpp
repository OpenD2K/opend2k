#pragma once
// Lightning inside the "Sandstorm" shroud (Settings::stormLightning; docs/enhanced-graphics.md "Storm lightning"):
// now and then a soft flash deep inside the storm lights the dust from within, sometimes with a thin branching
// bolt that the haze mostly hides. Render only, pure (no SDL) and deterministic: every flash follows from the haze
// clock, the view and the shroud through hashes - never the simulation's RNG, nothing saved.
//
// Rules (photosensitivity in mind):
//   - at most one flash at a time, one per 1.87 s slot at a hashed moment: 1 .. 2.7 s between two flashes (owner
//     2026-11-27: 2.5 x more often than the first 8 .. 20 s; storm-v5: another 1.5 x, the v3 interval was 3 .. 8.2 s; then 2 x again, owner 2026-11-27 evening); two flashes in a row never in the same spot - the
//     slots take turns between the view's left and right part (u 0.06 .. 0.44 / 0.56 .. 0.94 of the view);
//   - one smooth pulse (60 ms rise, an exponential fall, gone after 0.46 s) - no flicker, no re-strikes;
//   - only deep in the storm: its ground point lies at least kMinCells cells from every cell that is not fully
//     shrouded, and its glow ends kMarginCells before the nearest one (re-checked every frame: ground revealed
//     meanwhile shrinks or ends it). A slot whose candidates all fail has no flash;
//   - a limited brightness (HazeLook::flashCol, render/shroud_haze.cpp; lowered by a quarter with the more frequent
//     flashes, so they never strobe).

#include <cstdint>
#include <functional>

namespace d2k::render {

struct HazeLook;

struct StormFlash {
    bool active = false;
    float x = 0, y = 0;     // its ground point (world px)
    float radius = 0;       // the glow's reach (world px)
    float glow = 0;         // the glow's strength now, 0..1
    float bolt = 0;         // the bolt's strength now, 0..1 (0: sheet lightning, a glow only)
    float pts[12][2] = {};  // the bolt (world px): 0..7 the channel, 8..11 a branch off it
};

class StormLightning {
public:
    static constexpr double kSlot = 5.6 / 3.0, kLead = 1.3 / 3.0, kJitter = 2.6 / 3.0;  // a flash at slot x 1.87 + 0.43 .. 1.3 s
    static constexpr double kDuration = 0.46;                          // s
    static constexpr int kMinCells = 6, kMarginCells = 2, kScanCells = 16;
    static constexpr float kMaxReach = 9.5f * 32.0f;                   // px

    // The frame's flash (inactive most of the time). clock: the haze clock (s). quad: the ground the view shows -
    // its four corners in order round the view (world px). cellsW / cellsH: the map; shrouded(x, y): that cell is
    // fully shrouded (asked for cells inside the map only; everything beyond the map is storm).
    const StormFlash& update(double clock, const float quad[4][2], int cellsW, int cellsH,
                             const std::function<bool(int, int)>& shrouded);
    const StormFlash& flash() const { return flash_; }
    // Into the look's uniforms (flash, flashCol.a, bolt); the glow x `gain`.
    void apply(HazeLook& look, float gain = 1.0f) const;

    // When slot k's flash starts (s) and whether it has a bolt.
    static double startOf(std::int64_t slot);
    static bool hasBolt(std::int64_t slot);
    // The strengths `age` seconds into a flash.
    static float glowAt(double age);
    static float boltAt(double age);
    // The distance (px) from a ground point to the nearest cell that is not fully shrouded, at most kScanCells cells.
    static float clearDistance(float x, float y, int cellsW, int cellsH, const std::function<bool(int, int)>& shrouded);

private:
    void place(std::int64_t slot, const float quad[4][2], int cellsW, int cellsH, const std::function<bool(int, int)>& shrouded);
    StormFlash flash_;
    std::int64_t slot_ = -1;  // the slot placed (its flash found or not)
    bool placed_ = false;     // that slot has a flash
    float reach_ = 0;         // its reach when placed
};

}  // namespace d2k::render
