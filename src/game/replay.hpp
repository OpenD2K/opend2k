#pragma once
// Multiplayer replays and multiplayer saves (docs/multiplayer.md "Saves and replays") - pure, no SDL, no files.
//
// A replay = the game start (MpStart, plus the save's world section when the game was resumed from a
// multiplayer save) + every order that ran (StampedOrder, with its tick) + the stamped records that change
// the World (surrender, AI takeover) + the sync hashes the game compared + the final tick and hash. Playing
// it = building the World exactly as every peer did, then feeding each tick its records and orders in the
// same order NetSession::step does (runMpTick). The hashes prove the playback is the game that was played.
//
// A multiplayer save = "D2KMPSAV" + the resume start (MpStart: the original start with startTick = the
// save's tick, the input delay then, each player's used pauses) + an ordinary save file (writeSaveFile).
// Every peer writes it after the same stamped tick, so the world sections are identical; the content hash
// (start + world section, not the save time) identifies it when the lobby loads it.

#include "game/lockstep.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace d2k::game {

// A stamped record that changes the World (net::NetControl kinds 2 and 3), as it was applied.
struct MpRecord {
    enum Kind : std::uint8_t { Surrender = 2, AiTakeover = 3 };
    std::uint32_t tick = 0;   // applied before that tick's orders
    std::uint8_t player = 0;  // who stamped it (player order = the application order within a tick)
    std::uint8_t kind = 0;
    std::uint8_t side = 0;
};

// One multiplayer tick as every peer and the replay run it: the records first (surrender, AI takeover),
// then the tick's orders (canonical order), then World::tick(). `records` are those of tick
// w.gameTicks() + 1, in player order.
void runMpTick(World& w, std::span<const MpRecord> records, std::vector<World::Order> orders);
// Applies one record (surrender of the record's side / the computer player takes a human side over).
// False when it does not apply (the side is not human any more): it then changes nothing.
bool applyMpRecord(World& w, const MpRecord& r);

inline constexpr std::uint32_t kReplayVersion = 1;

struct Replay {
    MpStart start;
    // start.startTick > 0: the world section of the save the game was resumed from (loadWorldState, of
    // format version startWorldVersion) - the World is built from `start`, then this is loaded.
    std::vector<std::uint8_t> startWorld;
    std::uint32_t startWorldVersion = 0;
    std::vector<StampedOrder> orders;  // every executed order, in tick order
    std::vector<MpRecord> records;     // in tick, player order
    std::vector<std::pair<std::uint32_t, std::uint64_t>> hashes;  // worldSyncHash after these ticks
    std::uint32_t endTick = 0;
    std::uint64_t endHash = 0;         // worldSyncHash after endTick (0 = not recorded)
    // Display only.
    std::string title;
    std::int64_t savedAt = 0;  // unix time
    int recordedBy = 0;        // the player whose machine wrote it
};
std::vector<std::uint8_t> encodeReplay(const Replay& r);
Replay decodeReplay(std::span<const std::uint8_t> data);  // throws SaveError

// Plays a replay into a World built from its start (and its startWorld loaded): step() runs the next
// tick. Hashes recorded for a tick are compared after it (mismatches() counts the differences).
class ReplayPlayer {
public:
    explicit ReplayPlayer(const Replay& r);
    bool done(const World& w) const { return w.gameTicks() >= endTick_; }
    void step(World& w);
    std::uint32_t endTick() const { return endTick_; }
    int checks() const { return checks_; }
    int mismatches() const { return mismatches_; }
    std::uint32_t firstMismatch() const { return firstMismatch_; }
    // After the last tick: the final hash compared with the recorded one (true when none was recorded).
    bool endMatches(const World& w) const;

private:
    const Replay& r_;
    OrderStream stream_;
    std::size_t nextRecord_ = 0, nextHash_ = 0;
    std::uint32_t endTick_ = 0;
    int checks_ = 0, mismatches_ = 0;
    std::uint32_t firstMismatch_ = 0;
};

// Runs a whole replay headless on `w` (built from r.start, startWorld loaded) and checks every hash.
struct ReplayCheck {
    bool ok = false;
    int checks = 0, mismatches = 0;
    std::uint32_t ticks = 0, firstMismatch = 0;
    std::uint64_t finalHash = 0;
};
ReplayCheck verifyReplay(World& w, const Replay& r);

// --- multiplayer saves ---------------------------------------------------------------------------------

struct MpSave {
    MpStart start;                      // the resume start (startTick = the save's tick)
    std::vector<std::uint8_t> file;     // the ordinary save file (readSaveFile / readSaveMeta)
    std::uint64_t contentHash = 0;      // mpSaveContentHash(start, world section)
};
std::uint64_t mpSaveContentHash(const MpStart& resume, std::span<const std::uint8_t> worldSection);
// `saveFile` = writeSaveFile(meta, w). The content hash goes into the resume start's saveHash only when the
// game is loaded (the lobby), not here.
std::vector<std::uint8_t> encodeMpSave(const MpStart& resume, const std::vector<std::uint8_t>& saveFile);
MpSave decodeMpSave(std::span<const std::uint8_t> data);  // throws SaveError (also on a bad inner save)
bool isMpSave(std::span<const std::uint8_t> data);

}  // namespace d2k::game
