#pragma once
// Runtime corrections of spelling errors drawn into the original language UI art (ui_<lng>.r16).
// The player's own file is patched in memory after loading; game files are never edited or shipped.
// Each fix checks the exact original frame (size + FNV-1a of its pixels), so other versions / mods stay untouched.

#include "formats/r16.hpp"

namespace d2k::formats {

// ui_SPA.r16 frame 49 (the mission-won banner) reads "MISIÒN COMPLIDA": the O of COMPLIDA becomes a U
// ("CUMPLIDA"; GitHub #74, corral1976). Returns the number of frames corrected.
int fixUiArt(R16File& ui);

}  // namespace d2k::formats
