#pragma once
// DATA.R16 frame numbers of older game data onto the numbering the art packs use (GitHub #69).
// Pure arithmetic (no SDL), tested by game_test.
//
// DATA.R16 is laid out in sections sized from Templates.bin (formats/templates.cpp computeImageIndexes): technical
// entries, unit art, building art, projectiles, animations, unit icons (one per unit + 10 empty), building icons (one
// per building + 1), build-up art, building animations. The packs are rendered from 1.06 data (the 1999 patch, also
// the Gruntmods Edition). The 1998 CD (1.00, "Original CD / ISO..." import) has one unit art (34 x 8 frames), two
// projectiles, one animation and three unit types fewer - each section a prefix of 1.06's - so every frame from the
// building art on sits lower, and the pack drew other frames (often none) for the buildings. Mapped per section;
// data whose sections are not prefixes of 1.06's (a mod's own layout) is left alone.
#include <array>

namespace d2k::render::framelayout {

// Section starts + the end: unit art, building art, projectiles, animations, unit icons, building icons, build-up
// art, building animations, end.
using Layout = std::array<int, 9>;
enum : int { kUnitIcons = 4, kEmptyUnitIcons = 10 };

// 1.06, what the packs are numbered by (Templates.bin sha256 da347c3b...).
inline constexpr Layout kPack{206, 3057, 3912, 4273, 4922, 4962, 5025, 6150, 6555};
inline constexpr int kPackUnitCount = 30;
// 1.00, the 1998 US CD (Templates.bin sha256 4f9baba7...), for the tests and the log.
inline constexpr Layout kCd100{206, 2785, 3640, 3996, 4637, 4674, 4737, 5862, 6267};
inline constexpr int kCd100UnitCount = 27;

struct Map {
    Layout data{};
    int dataUnits = 0;
    bool active = false;  // false = the data is numbered as the packs (or unknown: left alone)
};

inline Map make(const Layout& data, int dataUnits) {
    Map m;
    m.data = data;
    m.dataUnits = dataUnits;
    if (data == kPack || data[0] != kPack[0] || dataUnits < 0 || dataUnits > kPackUnitCount) return m;
    for (int k = 0; k < 8; ++k) {
        const int len = data[k + 1] - data[k];
        if (len < 0 || len > kPack[k + 1] - kPack[k]) return m;
    }
    if (data[kUnitIcons + 1] - data[kUnitIcons] != dataUnits + kEmptyUnitIcons) return m;
    m.active = true;
    return m;
}

// A data frame number -> the pack's. Technical entries and unit art are the same; numbers past the data's last
// frame (pack-only frames) move with the end.
inline int toPack(const Map& m, int f) {
    if (!m.active || f < m.data[0]) return f;
    if (f >= m.data[8]) return f - m.data[8] + kPack[8];
    int k = 7;
    while (f < m.data[k]) --k;  // (the last section starting at or before f: empty sections are skipped)
    const int rel = f - m.data[k];
    if (k == kUnitIcons && rel >= m.dataUnits) return kPack[k] + kPackUnitCount + (rel - m.dataUnits);  // the empty icons
    return kPack[k] + rel;
}

}  // namespace d2k::render::framelayout
