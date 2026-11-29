#pragma once
// A cloaked unit (Ordos stealth raider, a stealth crate, Fremen with the community patch's stealth) is
// drawn for its own side only (re/notes/rendering.md: the original fades it out for everyone else). The
// effects around units (Enhanced / 3D: tread marks, dust, smoke see-through, wildlife, hulks, picking)
// must skip it the same way, or they show where the invisible unit is.

#include "game/world.hpp"

namespace d2k::render {

inline bool cloakedFrom(const game::Unit& u, int viewerSide) {
    return (u.flags & game::unit_flags::kCloaked) != 0 && u.side != viewerSide;
}

}  // namespace d2k::render
