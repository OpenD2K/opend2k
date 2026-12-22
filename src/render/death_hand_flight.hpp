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
// the palace's silo almost vertically, nose up, and drops onto the target nose down. With a moving hatch the
// climb begins at its anchor. Timing, simulation and target stay unchanged. EX_DHM puffs follow the same path.
#include "game/world.hpp"
#include "render/effect_anchors.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>

namespace d2k::render {

inline constexpr float kDeathHandRise = 1.0f;   // px of height per px of the simulation's flight
inline constexpr float kDeathHandLean = 0.25f;  // px of ground travel per px of it (the arc's lean)

// One leg of the flight: the climb from the launch point (refY = its row in px) or the dive onto the target row.
struct DeathHandLeg {
    bool climb = true;
    float refY = 0;
    float refX = 0;
    int palace = -1;
    std::optional<EffectAnchor> hatch;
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

// The palace template stores its exit on the lower edge of the occupied
// rectangle. Once fired, blockFrom still identifies that edge, even if the
// player chooses a different primary palace while the missile climbs.
inline int launchPalace(const game::Side& side, const game::Unit& u) {
    auto fired = [&](int index) {
        if (index < 0 || std::size_t(index) >= side.buildings.size()) return false;
        const auto& b = side.buildings[std::size_t(index)];
        return b.alive && game::fixToTile(b.posX) == u.blockFromX && game::fixToTile(b.posY) == u.blockFromY;
    };
    if (fired(side.primaryBuilding[9])) return side.primaryBuilding[9];
    for (int i = side.firstBuilding; i >= 0; i = side.nextObject(i))
        if (fired(i)) return i;
    return -1;
}

inline constexpr std::string_view kDeathHandHatch = "fx_launch_hatch";

// The leg a Death Hand unit is on (false: not a Death Hand, or D2K_DEATH_HAND_FLAT).
inline bool deathHandLeg(const game::World& w, const game::Unit& u, DeathHandLeg& leg,
                         const EffectAnchors* anchors = nullptr) {
    if (!isDeathHand(u) || deathHandFlat()) return false;
    leg = {};
    if ((u.facing & 0xff) == 0) {
        const auto& side = w.sides()[std::size_t(u.side & 7)];
        leg.refX = float(u.posX) / 65536.f;
        leg.refY = float(u.blockFromY) * 32 + 16;
        leg.palace = launchPalace(side, u);
        if (leg.palace >= 0) {
            leg.refY += float(w.buildingTemplate(side.buildings[std::size_t(leg.palace)]).exitPoint2Y);
            if (anchors) {
                std::vector<EffectAnchor> points;
                if (anchors->buildingAnchors(w, u.side, leg.palace, kDeathHandHatch, points) && !points.empty())
                    leg.hatch = points.front();
            }
        }
    } else {
        leg.climb = false;
        leg.refY = float(w.coords().t8(u.targetY)) * 32;  // (byte on maps up to 255)
    }
    return true;
}

// The first visible frame follows the last pose in the silo. Blend back into
// the ordinary flight path over six tiles, well before the missile turns.
inline float hatchWeight(const DeathHandLeg& leg, float s) {
    if (!leg.hatch || !leg.climb) return 0.f;
    float t = std::clamp(s / 192.f, 0.f, 1.f);
    return 1.f - t * t * (3.f - 2.f * t);
}

// The last launch pose is 37.02 px above the hatch. One tick later
// the missile has risen a further 4.77 px. Scale that step and the mesh
// with the palace until the missile is clear of its own exhaust.
inline constexpr float kDeathHandRelease = 41.79f;
inline constexpr float kDeathHandLaunchStep = 4.77f;
inline constexpr float kDeathHandExhaust = 22.5f;

inline float deathHandScale(const DeathHandLeg& leg, float y) {
    return leg.hatch ? 1.f + (leg.hatch->size - 1.f) * hatchWeight(leg, (leg.refY - y) * 3.f) : 1.f;
}

struct DeathHandSprite {
    float x, y, heightScale;
};

// Animated Enhanced frames are seen at 45 degrees. The flyer sheet is seen
// head-on with a centreline 1.2 px left of its hotspot. Ease the transition.
inline DeathHandSprite deathHandSprite(const DeathHandLeg& leg, float x, float y, float z) {
    const float k = hatchWeight(leg, (leg.refY - y) * 3.f);
    if (!k) return {x, y - z, 1};
    constexpr float projection = .70710678f;
    const auto& p = *leg.hatch;
    const float offset = (p.y - p.z - kDeathHandRelease * projection) - (leg.refY - z);
    return {x + k * (p.x + 1.2f - leg.refX), y - z + k * offset, 1.f + k * (projection - 1.f)};
}

// A point (x, y, z: world px, z the height) of the simulation's path on `leg` -> the drawn point: ground (gx, gy)
// and the height above it.
inline void deathHandPoint(const DeathHandLeg& leg, float x, float y, float z, float& gx, float& gy, float& h,
                           float phase = 1.f) {
    const float s = std::max(0.0f, leg.refY - y);  // climb: flown since the launch; dive: still to fly
    gx = x;
    gy = leg.refY - s * kDeathHandLean;
    h = z + s * kDeathHandRise;
    if (const float k = hatchWeight(leg, s); k > 0) {
        gx += (leg.hatch->x - leg.refX) * k;
        gy += (leg.hatch->y - leg.refY) * k;
        // The unveiling tick has no horizontal travel to interpolate. It
        // covers the last vertical step from the hatch's penultimate key.
        const float lift = kDeathHandRelease - (s == 0 ? (1.f - phase) * kDeathHandLaunchStep : 0.f);
        h += (leg.hatch->z + lift * leg.hatch->size - z) * k;
    }
}

// The missile's pitch (radians, + = nose up along its heading): climbing nose up, diving nose down.
inline float deathHandPitch(const DeathHandLeg& leg, float y) {
    const float t = leg.hatch ? std::clamp((leg.refY - y) / 48.f, 0.f, 1.f) : 1.f;
    const float a = std::atan2(kDeathHandRise, kDeathHandLean * t);
    return leg.climb ? a : -a;
}

// A trail puff (EX_DHM) the simulation put at (x, y) on side `side`: mapped as the missile it belongs to (the
// live Death Hand of that side in the same column, the puff behind it); false = none found (left as it is - the
// last puffs of a dive that already exploded lie near the target, where the arc meets the path anyway).
inline bool deathHandTrailPoint(const game::World& w, int side, float x, float y, float z, float& gx, float& gy, float& h,
                                const EffectAnchors* anchors = nullptr, bool flat = false) {
    if (side < 0 || side >= int(w.sides().size())) return false;
    const auto& S = w.sides()[std::size_t(side)];
    for (int i = S.firstUnit; i >= 0; i = S.nextObject(i)) {
        const game::Unit& u = S.units[std::size_t(i)];
        DeathHandLeg leg;
        if (!deathHandLeg(w, u, leg, anchors)) continue;
        const float ux = float(u.posX) / 65536.0f, uy = float(u.posY) / 65536.0f;
        if (std::abs(ux - x) > 1.5f) continue;
        if (leg.climb ? y < uy - 1 : y > uy + 1) continue;  // (behind the missile)
        if (flat) {
            if (!leg.hatch) return false;
            const auto body = deathHandSprite(leg, x, y, z);
            gx = body.x - 1.2f;
            gy = y;
            h = y - body.y - kDeathHandExhaust * body.heightScale;
            return true;
        }
        deathHandPoint(leg, x, y, z, gx, gy, h);
        if (leg.hatch) {
            // The trail leaves the exhaust bells, 22.5 px behind the axis origin.
            const float pitch = deathHandPitch(leg, y);
            const float length = kDeathHandExhaust * deathHandScale(leg, y);
            gy += length * std::cos(pitch);
            h -= length * std::sin(pitch);
        }
        return true;
    }
    return false;
}

}  // namespace d2k::render
