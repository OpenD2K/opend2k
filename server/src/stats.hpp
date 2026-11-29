#pragma once
// Aggregate game statistics of one region server (docs/online-play.md "Stats"): counters only - no player names,
// IDs, keys or addresses are ever kept. Saved as a small JSON file (atomic write) so a restart keeps them.
// "Today" / "this week" are UTC day / ISO week (Monday-based) buckets.

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace opend2k {

inline constexpr std::size_t kStatsMaxKeys = 300;  // distinct map / mission names kept (the rarest is dropped beyond this)

struct GameStats {
    std::uint64_t total = 0;
    std::int64_t day = -1, week = -1;  // the UTC day number / Monday-based week number the two counters below belong to
    std::uint64_t today = 0, thisWeek = 0;
    std::uint64_t modes[3] = {0, 0, 0};          // versus, co-op skirmish, co-op campaign
    std::uint64_t houses[4] = {0, 0, 0, 0};      // Atreides, Harkonnen, Ordos, other (one pick per human player)
    std::map<std::string, std::uint64_t> maps;      // started games per map (versus + co-op skirmish)
    std::map<std::string, std::uint64_t> missions;  // started games per co-op campaign mission
    std::uint64_t durationS = 0, timedGames = 0;     // finished games: summed length and count (for the average)

    // A game started (utcSeconds = wall clock). `houses` = the humans' houses as the host reported (may be empty: an old client).
    void gameStarted(std::int64_t utcSeconds, int mode, const std::string& map, const std::vector<std::uint8_t>& houses);
    void gameEnded(std::uint64_t seconds);  // kept for the average only when it was a real game (>= 30 s)
    std::uint64_t gamesToday(std::int64_t utcSeconds) const;
    std::uint64_t gamesThisWeek(std::int64_t utcSeconds) const;
    std::uint64_t averageGameS() const { return timedGames ? durationS / timedGames : 0; }

    // The `n` most played, most first (ties by name).
    static std::vector<std::pair<std::string, std::uint64_t>> top(const std::map<std::string, std::uint64_t>& m, std::size_t n);

    std::string toJson() const;
    static bool fromJson(const std::string& text, GameStats& out);  // false: not our file (out untouched)
};

// Writes `text` to `path` through a temporary file + rename (a crash never leaves half a file). False on failure.
bool writeFileAtomic(const std::string& path, const std::string& text);
bool readFile(const std::string& path, std::string& text);

}  // namespace opend2k
