#pragma once
// One bounded, path-free community package (.d2kwork, format 2). Only the classic grids and the mission records are
// binary, compressed chapter by chapter. The viewer creates its own safe filenames and INI sections. The layout is
// shared with the website (docs/workshop.md, website/workshop.md).

#include "editor/package.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace d2k::editor::workshop {

using Bytes = std::vector<std::uint8_t>;
inline constexpr int kMaxChapters = 64;
inline constexpr std::size_t kMiB = 1024 * 1024;
inline constexpr std::size_t kMaxPackage = 32 * kMiB, kMaxHeader = kMiB;               // the file, its JSON header
inline constexpr std::size_t kMaxSingle = 6 * kMiB, kMaxCampaign = 100 * kMiB;         // unpacked
inline constexpr int kMaxStarts = 8;
inline constexpr std::array<const char*, kTextLanguages> kLanguages{"en", "fr", "de", "es", "ru", "uk", "zh-CN", "nl"};
inline constexpr std::array<const char*, kTextLanguages> kLanguageNames{"English", "Français", "Deutsch", "Español",
                                                                        "Русский", "Українська", "简体中文", "Nederlands"};
enum class Kind { Map, Mission, Campaign };
const char* kindId(Kind kind);
bool parseKind(std::string_view name, Kind& kind);
int languageIndex(std::string_view language);
// The name players know a tileset by (an English key for tr), the same as on the website; the file name when unknown.
std::string terrainName(const std::string& tileset);

struct Text {
    std::string title, briefing, coop;
    std::map<int, std::string> messages;
};

// The map grid and the mission record of one chapter, unpacked.
struct Records {
    Bytes map, mis;
};

struct Chapter {
    int side = 0, players = 1;
    bool basic = false;
    std::array<Text, kTextLanguages> texts;
    std::vector<int> next;  // 0-based slots, forward only. A win opens all these alternatives.
    // The records stay compressed, as in the file: a campaign may unpack to 100 MB. See pack() and unpack().
    Bytes packed;
    std::size_t mapBytes = 0, misBytes = 0;
    // Derived from the binary records, never accepted as metadata from the sender.
    std::string terrain;
    int width = 0, height = 0;
};

struct Package {
    Kind kind = Kind::Map;
    std::string title, author, description;
    int cover = 0, palette = 0;
    std::vector<Chapter> chapters;
};

// Where in a package something is wrong, for a message the player can act on.
struct Place {
    int chapter = -1;         // 0-based, -1: the package itself
    const char* field = "";   // an English key: "Author", "Briefing", ...
    int language = 0;         // of a chapter's text
    int x = -1, y = -1;       // a cell of the map
};

// Checks the records, clears the areas of the mission the game never reads, and compresses both into the chapter.
bool pack(Chapter& chapter, Kind kind, Bytes map, Bytes mis, std::string& error, Place* place = nullptr);
Records unpack(const Chapter& chapter);  // empty when the chapter holds none
// Zero in every area that must be empty in a package (stale events behind the used ones, unknown bytes...).
void clearUnused(Bytes& mis);

bool fromEditor(const ClassicFiles& files, Package& out, std::string& error, Place* place = nullptr);
bool encode(const Package& package, Bytes& out, std::string& error, Place* place = nullptr);
// Checks everything, one chapter at a time. Also reads format 1 (local files of the 0.0.8 test versions).
// `coverOnly`: unpacks and checks only the cover, for a file whose digest says that it was checked before. The other
// chapters need inspect() before their size, terrain or records are used.
bool decode(std::span<const std::uint8_t> bytes, Package& out, std::string& error, bool coverOnly = false);
bool inspect(Chapter& chapter, Kind kind, std::string& error);  // nothing to do when it was checked already
bool isOldFormat(std::span<const std::uint8_t> bytes);
ClassicFiles gameFiles(const Package& package, int chapter);
std::string briefing(const Chapter& chapter, int language);
std::string title(const Chapter& chapter, int language);
bool append(Package& package, Chapter chapter);
bool move(Package& package, int from, int to);  // swap the two missions, preserve the routes between slots
bool remove(Package& package, int chapter);
bool unlocked(const Package& package, int chapter, const std::set<int>& won);
bool canShare(const Package& package, const std::string& dataDir, std::string& error, Place* place = nullptr);

// A small tactical diagram using only our terrain classes, never a bitmap from the game.
struct Overview {
    int width = 0, height = 0;
    std::string cells;
};
Overview overview(const Chapter& chapter, int limit = 64);
// s sand, d dunes, r rock, c cliffs: the class of a tile (the four high bits are ignored).
char terrainClass(std::uint16_t tile);

}  // namespace d2k::editor::workshop
