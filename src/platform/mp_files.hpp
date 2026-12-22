#pragma once
// Multiplayer saves and replays on disk (docs/multiplayer.md "Saves and replays"). The formats are
// game/replay.hpp; this is only the folders, the file names and the lists the menus show.
//   saves/mp/<map>-<seed>-t<tick>.d2kmp   (next to the save slots; every peer writes the same file name)
//   replays/<date>-<time>-<map>.d2krep    (next to settings.ini; D2K_MP_REPLAY_DIR overrides)

#include "game/replay.hpp"
#include "game/savegame.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace d2k::platform {

std::string mpSavesDir();
std::string replaysDir();

struct MpSaveEntry {
    std::string path, file;
    bool valid = false;
    std::string error;
    game::MpStart start;  // the resume start
    game::SaveMeta meta;
    std::uint64_t contentHash = 0;
};
// Newest first.
std::vector<MpSaveEntry> listMpSaves();
// The save with that content hash in saves/mp ("" when there is none).
std::string findMpSave(std::uint64_t contentHash, std::string& modBlock);
MpSaveEntry readMpSave(const std::string& path);
// The same name on every peer: the map, the game's seed and the tick.
std::string mpSaveFileName(const game::MpStart& resume);
// Writes encodeMpSave(resume, saveFile) to saves/mp (atomically). Returns the path, "" + `error` on failure.
std::string writeMpSave(const game::MpStart& resume, const std::vector<std::uint8_t>& saveFile, std::string& error);

struct ReplayEntry {
    std::string path, file;
    bool valid = false;
    std::string error;
    std::string title, map;
    std::int64_t savedAt = 0;
    std::uint32_t endTick = 0;
    int players = 0;
    std::string names;  // "Ann, Bob"
};
std::vector<ReplayEntry> listReplays();  // newest first
// Writes the replay (to `path`, or a new file in replays/). Returns the path, "" + `error` on failure.
std::string writeReplayFile(const game::Replay& r, std::string& error, const std::string& path = {});
// Reads a replay file; throws game::SaveError / std::runtime_error.
game::Replay readReplayFile(const std::string& path);

// Loads a multiplayer save's world over `w` (built from its start as for a new game): the world section and its
// format version are returned too (a replay of the resumed game starts from them). False + `error`.
bool loadMpSaveWorld(game::World& w, const std::string& path, std::vector<std::uint8_t>& section, std::uint32_t& version, std::string& error,
                     std::string* warning = nullptr);

// Writes bytes atomically (temporary file + rename).
bool writeFileAtomic(const std::string& path, const std::vector<std::uint8_t>& bytes, std::string& error);

}  // namespace d2k::platform
