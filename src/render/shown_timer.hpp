#pragma once
// The mission timer on the screen. A skirmish counts down from the .MIS time limit too, but nothing happens at zero: it
// is only a reference for agreements such as "no rush" (feda, Discord). Settings::skirmishTimer hides it there. The
// World's timer keeps running either way (it is saved and in the sync hash); missions always show theirs.

#include "game/world.hpp"

namespace d2k::render {

inline bool& skirmishTimerHidden() {
    static bool hidden = false;  // set by the session every frame
    return hidden;
}

// The value to draw, negative = none.
inline int shownMissionTimer(const game::World& w) { return w.skirmish && skirmishTimerHidden() ? -1 : int(w.missionTimer()); }

}  // namespace d2k::render
