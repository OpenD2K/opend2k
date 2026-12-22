#pragma once

namespace d2k::formats {
struct R16File;
struct Templates;
} // namespace d2k::formats

namespace d2k::render {

// Run-time numbers depend on the imported data. Every edition and language uses the
// same pack numbers for the new unit, outside the two banks of house variants.
struct GuardFrames {
    static constexpr int kPack = 2'000'000, kDirections = 32, kLength = 2 * kDirections;
    int first = -1;
    int icon = -1;

    bool valid() const { return first >= 0 && icon >= 0; }
    int packFrame(int frame) const {
        if (!valid()) return -1;
        if (frame == icon) return kPack + kLength;
        if (frame >= first && frame - first < kLength) return kPack + frame - first;
        return -1;
    }
};

// Only on a presentation copy of the Imperial roster. No changes to the game data
// on disk, the world's definitions, or the offsets of existing unit and building art.
GuardFrames installGuardSprites(formats::Templates& t, int guard, formats::R16File& art);

// Data without room for the new strips (a mod with a short DATA.R16): the Guard is drawn with the Emperor's own
// Combat Tank, so the unit the simulation builds is never invisible. False: no such tank either.
bool borrowGuardArt(formats::Templates& t, int guard);

} // namespace d2k::render
