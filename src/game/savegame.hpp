#pragma once
// Save games: a versioned binary snapshot of the complete mutable World state plus the session
// metadata the frontend needs to rebuild the static parts (map, mission, tileset, rules).
// Pure logic: no SDL / OS calls (the frontend does the file I/O).
//
// File layout (all integers little-endian):
//   "D2KSAVE\0"  8 bytes magic
//   u32          format version (kSaveVersion)
//   u32 + bytes  metadata section (SaveMeta, see writeMeta)
//   u32 + bytes  world section (saveWorldState)
//   u64          FNV-1a 64 of everything before it
//
// Loading a game: the frontend constructs the World exactly as for a new game (same map,
// mission, rules and setup: that restores everything static such as Rules pointers and the
// default VARS), then loadWorldState() overwrites every mutable field. The world section is a
// field-by-field dump: every struct has one io() visitor in savegame.cpp that lists its
// fields, shared by saving, loading and a compile-time field counter. Static assertions
// compare that count with the struct's real member count (aggregates) and pin sizeof (libc++,
// 64-bit), so adding a member to Unit/Side/World/... without updating savegame.cpp fails to
// compile. Determinism round trips (tests/game_test.cpp, --simtest) check the result.

#include "formats/mod_stamp.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace d2k::game {

class World;

inline constexpr char kSaveMagic[8] = {'D', '2', 'K', 'S', 'A', 'V', 'E', '\0'};
inline constexpr std::uint32_t kSaveVersion = 45;
                                                  // 46 is reserved for the replay work after 0.0.8
                                                  // 45: 0.0.8. "Construction: On site": the SITE world tail, only
                                                  //     when the rule is on; the WALL tail of 44 is gone (read and
                                                  //     dropped)
                                                  // 44: 0.0.8, test build 4. The optional MODS metadata (the active mods), the bit 32
                                                  //     of the third rules byte (a computer Emperor), and marked world
                                                  //     tails, each written only when it is used: LIFT "Repair Pad
                                                  //     airlift", SPCE "Smarter harvesters", PLAY the Play as commander,
                                                  //     HFLT house exchanges in extended missions, ALLY orders to
                                                  //     computer allies, IGRD "Imperial Guard tank", WALL "Wall
                                                  //     placement: Line" with the planned walls
                                                  // 36..43: test builds of 0.0.8 (each with only some of these tails);
                                                  //     refused with a message of their own (testBuildSave)
                                                  // 35: Astra 0.0.7 combined (optional FUND / KIT1 metadata: per-AI credits, start kit); 34: the PUSH tail (Building placement: Push infantry, GitHub #90); 33: Modern movement corners on large maps (LRGE tail); 32: "AI: Modern" 0.0.7 (ModernAiArmy); 31: the large-map tail (LRGE); 30: Shift-queued orders (SHQU tail), 0.0.7 rules tail; 2: cheat state (World::cheats_); 3: Side::autoQueue;
                                                  // 4: community extended events (World::ext_, tags);
                                                  // 5: cheat reinforcements, rally points, Order payload
                                                  // 6: play as any side (World::scriptSide_, SaveMeta::playAsSide)
                                                  // 7: campaign-map saves (SaveMeta::kind, missionNumber);
                                                  //    version 6 files still load (same world section)
                                                  // 8: "Unit limit" (World::unlimitedObjects_) and the
                                                  //    pool slots past 1000, appended to the world
                                                  //    section (versions 6/7 load as 1000-slot pools)
                                                  // 9: attack-moves (World::attackMoves_), at the end of
                                                  //    the world section and only when there are any
                                                  //    (older saves and unused: identical bytes)
                                                  // 10: "Unit movement: Modern" (World::modernMovement_,
                                                  //    Unit::mm) in a tail only Modern games have;
                                                  //    SaveMeta::modernMovement. Original games save
                                                  //    the same world section as version 9
                                                  // 11: several human sides (World::MpState) in a
                                                  //    tail only multiplayer games have; single-
                                                  //    player games save the same world section
                                                  // 12: Unit::bornTick at the end of the multiplayer
                                                  //    tail (the players' own control groups do not
                                                  //    pass to a unit that reuses a slot); single-
                                                  //    player world sections are unchanged; older
                                                  //    saves load it as 0
                                                  // 13: optional per-game rules "Starport: retry blocked
                                                  //    deliveries" (World::starportRetry_) and "Build on the
                                                  //    top row" (World::buildTopRow_) in a marked bit-mask tail
                                                  //    written only when one is on (both off: the same bytes
                                                  //    as version 12); SaveMeta::starportRetry / buildTopRow
                                                  // 14: the extended unit queue in click order (issue #24):
                                                  //    Side::autoQueue may hold a type in several runs. Same
                                                  //    bytes as version 13 (older saves hold one run per type,
                                                  //    which is a valid click-order queue: they load as is);
                                                  //    bumped so an older build refuses a newer save
                                                  // 15: "AI: Modern" (World::modernAi_, bit 4 of the rules
                                                  //    tail, then World::modernArmies_), only when it is on;
                                                  //    SaveMeta::modernAi (bit 4 of the v13 meta byte)
                                                  // 16: ModernAiArmy::wpX / wpY / stageTick (AI: Modern v2)
                                                  // 17: per-side AI difficulty (World::sideDifficulty_, the
                                                  //    offline team skirmish) in a marked tail at the end,
                                                  //    written only when a side has its own level (else the
                                                  //    same bytes as version 16)
                                                  // 18: SaveMeta::cdRules106 (bit 8 of the v13 meta byte:
                                                  //    the 1998 CD's data played with the 1.06 rules,
                                                  //    docs/cd-vs-106.md); world section unchanged
                                                  // 19: "Your house" (World::houseSwapped_) in a marked tail
                                                  //    written only when a house was changed (else the same
                                                  //    bytes as version 18); SaveMeta::yourHouse
                                                  // 20: "Wall repair" (World::wallRepair_, bit 8 of the rules
                                                  //    tail, only when it is on); SaveMeta::wallRepair (bit
                                                  //    16 of the v13 meta byte)
                                                  // 21: "Starport order limit" (World::starportOrderLimit_, bit
                                                  //    16 of the rules tail + a byte, only when it is not 6);
                                                  //    SaveMeta::starportOrderLimit (bit 32 of the v13 meta
                                                  //    byte + a byte after yourHouse, only when not 6)
                                                  // 22: "Last enemy units: Ignore harvesters" (World::
                                                  //    ignoreLastHarvesters_, bit 32 of the rules tail, only
                                                  //    when on); SaveMeta::ignoreLastHarvesters (bit 64 of the
                                                  //    v13 meta byte)
                                                  // 23: "Worms eat thumpers" (World::wormsEatThumpers_, bit 64 of
                                                  //    the rules tail, only when on); SaveMeta::wormsEatThumpers
                                                  //    (bit 128 of the v13 meta byte)
                                                  // 24: "Free harvester when none left" (World::freeHarvester_,
                                                  //    bit 128 of the rules tail + freeHarvesterSince_, only
                                                  //    when on); SaveMeta::freeHarvester (bit 1 of a second
                                                  //    meta rules byte, always written from v24)
                                                  // 25: no field change; a skirmish / multiplayer Emperor's unit queue
                                                  //    may hold the Sardaukar drop (a template World appends when it
                                                  //    is built from the setup), which older builds cannot read
                                                  // 26: optional infantry turns marker and SaveMeta::infantryTurns
                                                  //    (mask 2 in the second rules byte)
                                                  // 27: optional veterancy, live unit experience and SaveMeta bit 4
                                                  // 28: independent factory production and SaveMeta bit 8,
                                                  //     repeating unit turns and optional waiting buildings (YARD)
                                                  // 29: the optional "SLON" rules tail ("Building decay: Off" /
                                                  //     "Firing on the move: On") and SaveMeta bits 16 / 32 (sim-007)
                                                  // 32: "AI: Modern" 0.0.7 (ai-007, kModernAi007Version):
                                                  //     ModernAiArmy flank attacks, fallbacks, home defence,
                                                  //     allied waves, raids, "AI: Scale to player" (only in the
                                                  //     armies of a game with "AI: Modern" on)
inline constexpr std::uint32_t kOldestSaveVersion = 6;
// The 0.0.7 rules ("Build speed", "Multiplayer-only units: Off", "Idle harvesters", "Starport order limit: 6 per
// starport", "Start positions: Shared"; savegame.cpp kRules007Version): their save data is written and read only once
// kSaveVersion reaches this number, so until then every save stays byte-identical to dev's.
// (Assigned at the merge, 2026-12-18: v30, shared with the Shift-queued orders tail.)
inline constexpr std::uint32_t kRules007SaveVersion = 30;
// "Building placement: Push infantry" (GitHub #90; savegame.cpp kPushInfantryMagic): the rule and the pending placements
// in an optional "PUSH" world tail. Written and read only once kSaveVersion reaches this number, so until then every
// save stays byte-identical to dev's (and a game with the rule on saves it off).
inline constexpr std::uint32_t kPushInfantrySaveVersion = 34;  // (v34)
// All that 0.0.8 added (the list at kSaveVersion): one step, so a file has every tail or none of them.
inline constexpr std::uint32_t kRules008SaveVersion = 44;
// Saves of the test builds between 0.0.7 (35) and 0.0.8. The same tails came in another order and under other numbers
// there, so such a file is refused, never guessed at.
constexpr bool testBuildSave(std::uint32_t version) { return version > 35 && version < kRules008SaveVersion; }
inline constexpr const char* kTestBuildSaveText = "This save comes from a test version of OpenD2K 0.0.8 and can't be loaded";

struct SaveError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Little-endian byte writer / bounds-checked reader.
class SaveWriter {
public:
    void u8(std::uint8_t v) { buf_.push_back(v); }
    void u16(std::uint16_t v) { le(v, 2); }
    void u32(std::uint32_t v) { le(v, 4); }
    void u64(std::uint64_t v) { le(v, 8); }
    void i32(std::int32_t v) { u32(static_cast<std::uint32_t>(v)); }
    void i64(std::int64_t v) { u64(static_cast<std::uint64_t>(v)); }
    void f32(float v);
    void bytes(const void* p, std::size_t n);
    void str(const std::string& s);
    const std::vector<std::uint8_t>& data() const { return buf_; }
    std::vector<std::uint8_t>& data() { return buf_; }

private:
    void le(std::uint64_t v, int n) {
        const std::size_t at = buf_.size();
        buf_.resize(at + static_cast<std::size_t>(n));
        if constexpr (std::endian::native == std::endian::little) {
            std::memcpy(buf_.data() + at, &v, static_cast<std::size_t>(n));
        } else {
            for (int i = 0; i < n; ++i) buf_[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (8 * i));
        }
    }
    std::vector<std::uint8_t> buf_;
};

class SaveReader {
public:
    explicit SaveReader(std::span<const std::uint8_t> d) : d_(d) {}
    std::uint8_t u8() { need(1); return d_[pos_++]; }
    std::uint16_t u16() { return static_cast<std::uint16_t>(le(2)); }
    std::uint32_t u32() { return static_cast<std::uint32_t>(le(4)); }
    std::uint64_t u64() { return le(8); }
    std::int32_t i32() { return static_cast<std::int32_t>(u32()); }
    std::int64_t i64() { return static_cast<std::int64_t>(u64()); }
    float f32();
    void bytes(void* p, std::size_t n);
    std::string str();
    std::span<const std::uint8_t> take(std::size_t n);  // sub-range, advances
    std::size_t pos() const { return pos_; }
    bool atEnd() const { return pos_ == d_.size(); }
    std::uint32_t peekU32() const {
        need(4);
        return std::uint32_t(d_[pos_]) | std::uint32_t(d_[pos_ + 1]) << 8 | std::uint32_t(d_[pos_ + 2]) << 16 |
               std::uint32_t(d_[pos_ + 3]) << 24;
    }

private:
    void need(std::size_t n) const {
        if (d_.size() - pos_ < n) throw SaveError("save file truncated");
    }
    std::uint64_t le(int n) {
        need(static_cast<std::size_t>(n));
        std::uint64_t v = 0;
        if constexpr (std::endian::native == std::endian::little) {
            std::memcpy(&v, d_.data() + pos_, static_cast<std::size_t>(n));
            pos_ += static_cast<std::size_t>(n);
        } else {
            for (int i = 0; i < n; ++i) v |= std::uint64_t(d_[pos_++]) << (8 * i);
        }
        return v;
    }
    std::span<const std::uint8_t> d_;
    std::size_t pos_ = 0;
};

// What a slot holds. The original's save header (FUN_004414d0, 0xd8 bytes) has an "in battle"
// byte: UISaveGame FUN_00474e20 called from the territory map (GameState != 2) writes only the
// header and the campaign globals (MissionNumber, MySideID, GameType, gDifficultyLevel, the
// sound track and the options), no world; loading one returns to the territory map
// (re/notes/campaign-flow.md section 2.1).
enum class SaveKind : std::uint8_t { Battle = 0, CampaignMap = 1 };

// What the frontend needs to recreate the session (mirrors platform::GameStart) plus display
// data for the slot list and the camera.
struct SaveMeta {
    SaveKind kind = SaveKind::Battle;
    // CampaignMap: MissionNumber (1..9) of the territory map; the house is campaignHouse (0..2; 3 = OpenD2K's Emperor)
    // and gDifficultyLevel is difficulty. The territory owners are not stored: CreateGlobe
    // 0x42bc60 derives them from the house and MissionNumber (game/campaign.hpp globeState).
    int missionNumber = 0;
    std::string name;           // shown in the slot list (mission title)
    std::int64_t savedAt = 0;   // unix time (seconds), set by the frontend
    std::string map;            // e.g. "H5V1.MAP"
    std::string tileset;        // tileset override ("" = from the mission / MP map table)
    bool skirmish = false;
    bool imperialOpponent = false;  // v42, load the Imperial roster even when only a computer plays the Emperor
    int playerHouse = 0, aiPlayers = 1, techLevel = 7;
    std::uint32_t startingCredits = 5000;
    int unitCount = 10, worms = 1, difficulty = 1;
    int readyBases = 0;  // Skirmish start kit, independent of the army size (game/start_kit.hpp).
    int campaignHouse = -1, missionIndex = -1;  // where the menu returns after the game
    int playerSide = 0;
    int playAsSide = -1;  // GameStart::playAsSide ("Play as any side"; -1 = the mission's own side)
    int yourHouse = -1;   // GameStart::yourHouse ("Your house" 0..2; -1 = the mission's / campaign's; v19). CampaignMap
                          // saves: the house the whole campaign is played with
    bool starportRetry = false;   // GameStart::starportRetry (v13)
    bool buildTopRow = false;     // GameStart::buildTopRow (v13)
    bool modernAi = false;        // GameStart::modernAi ("AI: Modern"; v15, bit 4 of the v13 rules byte)
    bool wallRepair = false;      // GameStart::wallRepair ("Wall repair"; v20, bit 16 of the v13 rules byte)
    bool ignoreLastHarvesters = false;  // GameStart::lastEnemiesRule ("Last enemy units: Ignore harvesters"; v22, bit 64)
    bool wormsEatThumpers = false;      // GameStart::thumperRule ("Worms eat thumpers"; v23, bit 128)
    bool freeHarvester = false;         // GameStart::freeHarvesterRule ("Free harvester when none left"; v24, byte 2 bit 1)
    int starportOrderLimit = 6;   // GameStart::starportLimitRule ("Starport order limit" 6/10/15/20, 0 Unlimited; v21)
    bool cdRules106 = false;      // GameStart::cdRules106Rule (the CD's data with the 1.06 rules; v18, bit 8)
    bool infantryTurns = false;   // GameStart::infantryTurnsRule (v26)
    bool veterancy = false;       // GameStart::veterancyRule (v27)
    bool factoryQueues = false;   // GameStart::factoryQueuesRule (v28)
    bool noBuildingDecay = false; // GameStart::decayRule ("Building decay: Off"; bit 16 of the second rules byte)
    bool fireOnTheMove = false;   // GameStart::fireMoveRule ("Firing on the move: On"; bit 32 of the second rules byte)
    // 0.0.7 rules (savegame.cpp kRules007Version: bit 64 of the second rules byte, then a third rules byte):
    int buildSpeed = 100;         // GameStart::buildSpeedRule ("Build speed" 100 / 150 / 200 / 300 percent)
    bool noMpOnlyUnits = false;   // GameStart::mpUnitsRule ("Multiplayer-only units: Off")
    bool idleHarvesters = false;  // GameStart::idleHarvestersRule ("Idle harvesters: Back to work")
    bool sharedStarts = false;    // GameStart::sharedStartsRule ("Start positions: Shared"; only the setup)
    bool modernMovement = false;  // GameStart::modernMovement ("Unit movement: Modern"; v10)
    float cameraX = 0, cameraY = 0, cameraZoom = 1;
    std::uint32_t gameTicks = 0;  // informational (also in the world section)
    // The frontend's on-screen mission message log (text already resolved, shown until `until`).
    struct Message {
        std::string text;
        std::uint32_t until = 0;
    };
    std::vector<Message> messages;
    std::vector<formats::ModStamp> mods;  // enabled Rules and Content, top first
    // Not stored: the format version of the file it was read from (readSaveFile / readSaveMeta),
    // passed on to loadWorldState.
    std::uint32_t version = kSaveVersion;
};

// The world section alone (also the input of the state hash).
std::vector<std::uint8_t> saveWorldState(const World& w);
// Overwrites every mutable field of `w` (constructed for the same map/mission/setup).
// Throws SaveError on malformed data or a map size mismatch.
// `version`: the file's format version (SaveMeta::version) - older world sections lack the
// later additions.
void loadWorldState(World& w, std::span<const std::uint8_t> data, std::uint32_t version = kSaveVersion);
// FNV-1a 64 of saveWorldState(w): equal hashes = equal simulation state.
std::uint64_t worldStateHash(const World& w);
// The multiplayer desync check (docs/multiplayer.md): worldStateHash without the per-peer
// presentation state kept in the model (selection, flicker, unit response, message queue).
std::uint64_t worldSyncHash(const World& w);
std::uint64_t worldSyncHash(const World& w, SaveWriter& scratch);
void writeSyncAndSnapshot(const World& w, SaveWriter& canonical, SaveWriter& snapshot);
std::uint64_t fnv1a64(std::span<const std::uint8_t> data);

// Whole save file.
std::vector<std::uint8_t> writeSaveFile(const SaveMeta& meta, const World& w);
// A campaign-map save (meta.kind = CampaignMap): the same file with an empty world section.
std::vector<std::uint8_t> writeCampaignSaveFile(const SaveMeta& meta);
// Header + metadata only (slot lists); throws SaveError.
SaveMeta readSaveMeta(std::span<const std::uint8_t> file);
// Metadata and the world section (a sub-span of `file`); throws SaveError (bad magic,
// unsupported version, checksum mismatch, truncation).
SaveMeta readSaveFile(std::span<const std::uint8_t> file, std::span<const std::uint8_t>& worldSection);

}  // namespace d2k::game
