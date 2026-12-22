#pragma once
// Split screen (docs/split-screen.md): the rules that need no screen. Where the halves lie, who gets which gamepad, the
// common clock, the result, the lobby's teams and limits. Pure: no SDL, no World (tested by game_test).

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace d2k::platform {

enum class SplitLayout { Side, Stacked };      // settings.ini: side, stacked
enum class SplitRole { Ally, Rival, Shared };  // what player 2 is to player 1. settings.ini: ally, rival, shared
enum class SplitEnd { Playing, Won, Lost };    // the order of game::GameEnd
enum class SplitOutcome { None, Victory, Defeat, Player1Wins, Player2Wins };
enum class SplitGraphics { Original, EnhancedLite, Enhanced, ThreeD };

inline const char* splitLayoutName(SplitLayout l) { return l == SplitLayout::Stacked ? "stacked" : "side"; }
inline SplitLayout splitLayoutFrom(std::string_view s) { return s == "stacked" ? SplitLayout::Stacked : SplitLayout::Side; }
inline const char* splitRoleName(SplitRole r) {
    return r == SplitRole::Rival ? "rival" : r == SplitRole::Shared ? "shared" : "ally";
}
inline SplitRole splitRoleFrom(std::string_view s) {
    return s == "rival" ? SplitRole::Rival : s == "shared" ? SplitRole::Shared : SplitRole::Ally;
}

// --- layout (section 6) ---

struct SplitRect {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const {
        return px >= float(x) && py >= float(y) && px < float(x + w) && py < float(y + h);
    }
};
struct SplitRects {
    std::array<SplitRect, 2> half;
    SplitRect divider;  // drawn over the seam
};

// The second half ends at the window's edge: with an odd size one free row or column lies at the seam.
inline SplitRects splitRects(SplitLayout layout, int w, int h) {
    SplitRects r;
    const int t = 2 * std::max(1, h / 540);
    if (layout == SplitLayout::Side) {
        const int hw = std::max(1, w / 2);
        r.half = {SplitRect{0, 0, hw, h}, SplitRect{std::max(0, w - hw), 0, hw, h}};
        r.divider = {(w - t) / 2, 0, t, h};
    } else {
        const int hh = std::max(1, h / 2);
        r.half = {SplitRect{0, 0, w, hh}, SplitRect{0, std::max(0, h - hh), w, hh}};
        r.divider = {0, (h - t) / 2, w, t};
    }
    return r;
}

// Interface size of a half: what its own size gives, but at least 0.75 of the full window's, in quarter steps.
inline float splitScaleFloor(float halfScale, float fullScale) {
    const int quarters = static_cast<int>(fullScale * 0.75f * 4.0f + 0.5f);
    return std::max(halfScale, float(quarters) / 4.0f);
}

// Original graphics: the largest scale at which the 640 x 400 screen fits.
inline float splitOriginalFit(int w, int h) { return std::min(float(w) / 640.0f, float(h) / 400.0f); }

// The half a pointer at (x, y) works in, -1 none. While the game runs only player 1's; with a menu open (menuOf) only
// the menu's half.
inline int mouseHalf(const SplitRects& r, int menuOf, float x, float y) {
    const int k = menuOf >= 0 ? menuOf : 0;
    return r.half[std::size_t(k)].contains(x, y) ? k : -1;
}

// --- who gets which gamepad (sections 4.11, 5) ---

struct PadInfo {
    std::uint32_t id = 0;  // SDL's instance id: grows with every connection
    std::string name;
    bool playable = false;  // left stick, A / B / X / Y and both shoulder buttons (not the Siri Remote)
};
struct SplitSeats {
    std::array<std::uint32_t, 2> pad{};  // 0 = none
    bool desk = false;                   // mouse and keyboard are there (player 1's)
    bool ready() const { return pad[1] != 0 && (pad[0] != 0 || desk); }
};

inline SplitSeats assignSeats(std::vector<PadInfo> pads, bool desk, bool swapped) {
    std::erase_if(pads, [](const PadInfo& p) { return !p.playable || p.id == 0; });
    std::sort(pads.begin(), pads.end(), [](const PadInfo& a, const PadInfo& b) { return a.id < b.id; });
    SplitSeats s;
    s.desk = desk;
    if (pads.size() >= 2) {
        s.pad = {pads[0].id, pads[1].id};
        if (swapped) std::swap(s.pad[0], s.pad[1]);
    } else if (pads.size() == 1) {
        s.pad[desk ? 1 : 0] = pads[0].id;  // on a desk player 1 has the mouse
    }
    return s;
}

// The half a newly used gamepad goes to (-1 none): a place that lost its pad first (both: player 2's on a desk, else
// player 1's), then player 1's when only the mouse plays there.
inline int seatForPad(const SplitSeats& s, const std::array<bool, 2>& lost) {
    const int first = s.desk ? 1 : 0;
    if (lost[std::size_t(first)]) return first;
    if (lost[std::size_t(1 - first)]) return 1 - first;
    return s.desk && s.pad[0] == 0 ? 0 : -1;
}

// --- the clock both halves share (section 9) ---

struct SplitClock {
    double owed = 0;  // its fraction is the interpolation phase
    // Whole ticks to run now, at most 10; the rest of a long stop is dropped. Held (a pause): nothing, the phase stays.
    int advance(double dt, double ticksPerSecond, bool held) {
        if (held) return 0;
        owed += std::clamp(dt, 0.0, 0.25) * ticksPerSecond;
        const int due = static_cast<int>(owed);
        owed -= due;
        return std::min(due, 10);
    }
};

// --- result, teams, limits (sections 4.2, 4.15) ---

// The common result page; None until both games have ended.
inline SplitOutcome splitOutcome(bool rivals, SplitEnd a, SplitEnd b) {
    if (a == SplitEnd::Playing || b == SplitEnd::Playing) return SplitOutcome::None;
    const bool w1 = a == SplitEnd::Won, w2 = b == SplitEnd::Won;
    if (rivals && w1 != w2) return w1 ? SplitOutcome::Player1Wins : SplitOutcome::Player2Wins;
    return w1 || w2 ? SplitOutcome::Victory : SplitOutcome::Defeat;
}

// The teams of players 1 and 2. Allies without a team get the lowest of 1 to 4 no computer player uses (1: all used).
inline std::pair<int, int> splitTeams(SplitRole role, int team1, std::span<const int> computerTeams) {
    if (role == SplitRole::Rival) return {team1, 0};
    if (role == SplitRole::Ally && team1 == 0) {
        team1 = 1;
        for (int t = 1; t <= 4; ++t)
            if (std::find(computerTeams.begin(), computerTeams.end(), t) == computerTeams.end()) {
                team1 = t;
                break;
            }
    }
    return {team1, team1};
}

struct SplitRange {
    int min = 0, max = -1;
    bool offered() const { return max >= min; }
};
// How many computer players fit on a map for `mapPlayers`.
inline SplitRange splitOpponents(SplitRole role, int mapPlayers) {
    switch (role) {
    case SplitRole::Rival: return {0, mapPlayers - 2};
    case SplitRole::Shared: return {1, mapPlayers - 1};
    default: return {1, mapPlayers - 2};
    }
}

// The rows of the lobby's table: player 1, player 2 (split screen only), then the computer players.
struct SplitRow {
    enum Kind { Player1, Player2, Computer } kind = Player1;
    int computer = -1;
};
inline SplitRow splitRow(int row, bool split) {
    if (row <= 0) return {};
    if (split && row == 1) return {SplitRow::Player2, -1};
    return {SplitRow::Computer, row - (split ? 2 : 1)};
}

// Is there an enemy? team1: player 1's (allies: the common one, splitTeams).
inline bool splitHasEnemy(SplitRole role, int team1, std::span<const int> computerTeams) {
    if (role == SplitRole::Rival) return true;
    return std::any_of(computerTeams.begin(), computerTeams.end(), [&](int t) { return t == 0 || t != team1; });
}

// --- when it is offered (sections 4.1, 13) ---

// 3D graphics (section 13): on computers (Session, menus and TVs ask platform_info for that) with enough memory.
inline constexpr bool kSplit3d = false;

constexpr int splitMemoryMb(SplitGraphics g) {
    switch (g) {
    case SplitGraphics::Original: return 650;
    case SplitGraphics::EnhancedLite: return 2700;
    case SplitGraphics::Enhanced: return 4050;
    default: return 6300;
    }
}
// ramMb: SDL_GetSystemRAM, the memory the system can use. A computer sold with 8 GB reports 7700 to 8000 (the firmware and
// a built-in GPU keep some), so the comparison allows for a sixteenth less than the size on the box.
constexpr bool splitMemoryFits(SplitGraphics g, int ramMb) { return ramMb <= 0 || 2 * splitMemoryMb(g) <= ramMb + ramMb / 16; }

// Why a split screen game cannot start (a text for ui_text), nullptr = it can.
inline const char* splitBlockedReason(const SplitSeats& s, bool stereo, SplitGraphics g, int ramMb, bool allow3d) {
    if (g == SplitGraphics::ThreeD && !allow3d) return "Split screen works with Original and Enhanced graphics.";
    if (!splitMemoryFits(g, ramMb)) return "Not enough memory for two views with these graphics. Choose Original.";
    if (stereo) return "Turn Stereo off to play on a split screen.";
    if (s.ready()) return nullptr;
    return s.pad[0] == 0 && s.pad[1] == 0 ? "Connect a gamepad to play on a split screen."
                                          : "Connect a second gamepad to play on a split screen.";
}

}  // namespace d2k::platform
