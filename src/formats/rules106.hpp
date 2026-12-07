#pragma once
// The 1998 CD's data (version 1.00) played with the 1.06 rules (docs/cd-vs-106.md, ROADMAP "1998 CD (1.00) players").
//
// OpenD2K's own table of the field values in which 1.06 differs from 1.00 (formats/rules106_table.inc: numbers and names,
// facts - no file of the game is copied): the trike / raider / quad / light factory build speeds, the Fremen weapons,
// Devastator range, Sardaukar death damage, the 1.06 multiplayer units (Grenadier, Stealth Raider, MP Sardaukar) with
// their weapons and explosion, the skirmish starting units (TECHPOS) and - so that CD players match what is played
// online - the Gruntmods Edition's extra map-special entries of TILEDATA.BIN (credit: the Gruntmods Edition team).
// Applied to exactly the CD's files (recognised by their FNV-1a hash), the result is byte for byte the Gruntmods 1.6.7
// rule set (game_test / the Legion check). Pure (no SDL).
#include "formats/bintables.hpp"
#include "formats/techpos.hpp"
#include "formats/templates.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace d2k::formats::rules106 {

// FNV-1a 64 of the files (as content_manifest's file hashes).
inline constexpr std::uint64_t kCdTemplates = 0xfa21c5ccbc880b1eull, kCdTechPos = 0x4861dbb491f838b9ull,
                               kCdTileData = 0x7ada75e809b1c39bull;
inline constexpr std::uint64_t kGmTemplates = 0xdf3c77ddfc6ddbe4ull, kGmTechPos = 0x5e744cc6030075d6ull,
                               kGmTileData = 0x3c272917ae775f15ull;
// Gruntmods' TILEATR7.BIN (the BLOXXMAS tileset of 7 of 1.06's extra maps, which the CD does not have): its size and
// hash stand in for the missing file in the effective fingerprint - CD players never get those maps (the lobby's
// map check), so the file is never read in their games.
inline constexpr std::uint64_t kGmTileAtr7Size = 6400, kGmTileAtr7 = 0xeab0fee57f8a22bcull;

// maps/_PRAC.MIS (the CD; identical in Gruntmods) and the community patch's maps/_SPAWN.MIS (Gruntmods' skirmish mission).
inline constexpr std::uint64_t kPracMis = 0x0c7292740e76a0b0ull, kSpawnMis = 0x3bfb1ecab2ab4325ull;

std::uint64_t fnv1a(std::span<const std::uint8_t> bytes);

// _SPAWN.MIS from _PRAC.MIS (the table's values; the CD has no _SPAWN.MIS): what CD data with the 1.06 rules plays
// skirmish / multiplayer on, as Gruntmods players do. Empty when `prac` is not that _PRAC.MIS.
std::vector<std::uint8_t> spawnMisFromPrac(std::span<const std::uint8_t> prac);

// Templates.bin of the 1998 CD (1.00)?
bool isCdTemplates(std::span<const std::uint8_t> file);
bool isCdTemplates(const TemplatesBin& b);

// Apply the 1.06 values (and recompute the derived tables: frame numbers, house versions, explosion lists).
void applyTemplates(Templates& t);
void applyTechPos(TechPos& t);
void applyTileData(TileData& t);

// The files' bytes again (lossless: the effective rules hashed like files).
std::vector<std::uint8_t> templatesBytes(const Templates& t);
std::vector<std::uint8_t> techPosBytes(const TechPos& t);
std::vector<std::uint8_t> tileDataBytes(const TileData& t);

}  // namespace d2k::formats::rules106
