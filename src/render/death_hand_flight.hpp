#pragma once
// The Death Hand missile's flight as the 3D views draw it (docs/3d-models.md "Death Hand"). Render only.
//
// The simulation (World::deathHandFlight, FUN_00494cd0) flies the missile in the 2D screen plane: from the palace
// straight "up" the screen (posY decreasing) at the constant 60 px altitude until 2 tiles above the map, then over
// the target column it comes "down" the screen (posY increasing) and explodes over the target row. On the flat 2D
// map that reads as a climb and a dive; drawn literally in 3D it was a missile lying flat, cruising north at
// 60 px over the sand and back south again. The 3D views map each point of that path onto an arc instead: the
// distance flown since the launch point (climb) or still to fly to the target row (dive) becomes height (kRise
// px per px) with a little ground travel (kLean px per px) along the sim's direction, so the missile rises out of
// the palace's silo almost vertically, nose up, and drops onto the target nose down. The ends of the path are
// unchanged (it starts and explodes exactly where the simulation has it); the missile's smoke trail (EX_DHM, one
// per flight tick) is mapped the same way. The simulation itself is not touched.
#include "game/world.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace d2k::render {

inline constexpr float kDeathHandRise = 1.0f;   // px of height per px of the simulation's flight
inline constexpr float kDeathHandLean = 0.25f;  // px of ground travel per px of it (the arc's lean)

// One leg of the flight: the climb from the launch point (refY = its row in px) or the dive onto the target row.
struct DeathHandLeg {
    bool climb = true;
    float refY = 0;
};

inline bool isDeathHand(const game::Unit& u) { return u.alive && (u.flags & game::unit_flags::kDeathHand) != 0; }

// D2K_DEATH_HAND_FLAT=1 (before / after checks): the old literal drawing - the 2D path at 60 px, lying flat.
inline bool deathHandFlat() {
    static const bool flat = [] {
        const char* e = std::getenv("D2K_DEATH_HAND_FLAT");
        return e && e[0] == '1';
    }();
    return flat;
}

// The leg a Death Hand unit is on (false: not a Death Hand, or D2K_DEATH_HAND_FLAT).
inline bool deathHandLeg(const game::World& w, const game::Unit& u, DeathHandLeg& leg) {
    if (!isDeathHand(u) || deathHandFlat()) return false;
    if ((u.facing & 0xff) == 0) {
        // The launch point (World::launchDeathHand: addUnit at the primary palace's tile + its exit point 2).
        float y0 = float(u.blockFromY) * 32 + 16;
        const auto& S = w.sides()[std::size_t(u.side & 7)];
        if (const int pi = S.primaryBuilding[9]; pi >= 0 && std::size_t(pi) < S.buildings.size() && S.buildings[std::size_t(pi)].alive)
            y0 += float(w.buildingTemplate(S.buildings[std::size_t(pi)]).exitPoint2Y);
        leg = {true, y0};
    } else {
        leg = {false, float(u.targetY & 0xff) * 32};
    }
    return true;
}

// A point (x, y, z: world px, z the height) of the simulation's path on `leg` -> the drawn point: ground (gx, gy)
// and the height above it.
inline void deathHandPoint(const DeathHandLeg& leg, float x, float y, float z, float& gx, float& gy, float& h) {
    const float s = std::max(0.0f, leg.refY - y);  // climb: flown since the launch; dive: still to fly
    gx = x;
    gy = leg.refY - s * kDeathHandLean;
    h = z + s * kDeathHandRise;
}

// The missile's pitch (radians, + = nose up along its heading): climbing nose up, diving nose down.
inline float deathHandPitch(const DeathHandLeg& leg) {
    const float a = std::atan2(kDeathHandRise, kDeathHandLean);
    return leg.climb ? a : -a;
}

// A trail puff (EX_DHM) the simulation put at (x, y) on side `side`: mapped as the missile it belongs to (the
// live Death Hand of that side in the same column, the puff behind it); false = none found (left as it is - the
// last puffs of a dive that already exploded lie near the target, where the arc meets the path anyway).
inline bool deathHandTrailPoint(const game::World& w, int side, float x, float y, float z, float& gx, float& gy, float& h) {
    if (side < 0 || side >= int(w.sides().size())) return false;
    const auto& S = w.sides()[std::size_t(side)];
    for (int i = S.firstUnit; i >= 0; i = S.nextObject(i)) {
        const game::Unit& u = S.units[std::size_t(i)];
        DeathHandLeg leg;
        if (!deathHandLeg(w, u, leg)) continue;
        const float ux = float(u.posX) / 65536.0f, uy = float(u.posY) / 65536.0f;
        if (std::abs(ux - x) > 1.5f) continue;
        if (leg.climb ? y < uy - 1 : y > uy + 1) continue;  // (behind the missile)
        deathHandPoint(leg, x, y, z, gx, gy, h);
        return true;
    }
    return false;
}

}  // namespace d2k::render
