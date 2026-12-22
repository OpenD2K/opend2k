#pragma once
// One bounded, path-free community package. Only the classic grids and the mission records are binary.
// The viewer creates its own safe filenames and INI sections. See docs/workshop.md.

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
inline constexpr std::size_t kMaxPackage = 16 * 1024 * 1024, kMaxHeader = 1024 * 1024;
inline constexpr std::array<const char*, kTextLanguages> kLanguages{"en", "fr", "de", "es", "ru", "uk", "zh-CN", "nl"};
enum class Kind { Map, Mission, Campaign };
const char* kindId(Kind kind);
bool parseKind(std::string_view name, Kind& kind);
bool validText(std::string_view s, std::size_t limit, bool lines = false);
int languageIndex(std::string_view language);

struct Text {
    std::string title, briefing, coop;
    std::map<int, std::string> messages;
};

struct Chapter {
    Bytes map, mis;
    int side = 0, players = 1;
    bool basic = false;
    std::array<Text, kTextLanguages> texts;
    std::vector<int> next;  // 0-based slots, forward only. A win opens all these alternatives.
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

bool fromEditor(const ClassicFiles& files, Package& out, std::string& error);
bool encode(const Package& package, Bytes& out, std::string& error);
bool decode(std::span<const std::uint8_t> bytes, Package& out, std::string& error);
ClassicFiles gameFiles(const Package& package, int chapter);
std::string briefing(const Chapter& chapter, int language);
std::string title(const Chapter& chapter, int language);
bool append(Package& package, Chapter chapter);
bool move(Package& package, int from, int to);  // swap the two missions, preserve the routes between slots
bool remove(Package& package, int chapter);
bool unlocked(const Package& package, int chapter, const std::set<int>& won);
bool canShare(const Package& package, const std::string& dataDir, std::string& error);

// A small tactical diagram using only our terrain classes, never a bitmap from the game.
struct Overview {
    int width = 0, height = 0;
    std::string cells;
};
Overview overview(const Chapter& chapter, int limit = 64);

}  // namespace d2k::editor::workshop
