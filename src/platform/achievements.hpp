#pragma once
// A profile is local to this player. Nothing here participates in a saved
// world, orders, replays or lockstep.
#include "game/battle_events.hpp"

#include <array>
#include <bitset>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace d2k::platform::awards {

enum class Award {
    Atreides,
    Harkonnen,
    Ordos,
    Emperor,
    Hard,
    YourHouse,
    Full,
    Convoy,
    Spice,
    Fortune,
    Power,
    Port,
    Builder,
    Walls,
    Army,
    Elite,
    Palace,
    Engineer,
    Sabotage,
    Deviate,
    Worm,
    Meals,
    PlayAs,
    Community,
    Win,
    Houses,
    Outnumbered,
    Rush,
    Hold,
    Untouched,
    Coop,
    Multiplayer,
    Original,
    Enhanced,
    Reimagined,
    Classic,
    Count
};
inline constexpr int kCount = int(Award::Count);
using Mask = std::bitset<kCount>;
struct Item {
    const char* id; // permanent profile key, independent of order and language
    const char* title;
    const char* hint;
};
inline constexpr std::array<Item, kCount> kList{{
    {"atreides", "Desert hawk", "Win all nine Atreides missions."},
    {"harkonnen", "Iron fist", "Win all nine Harkonnen missions."},
    {"ordos", "Silent blade", "Win all nine Ordos missions."},
    {"emperor", "The Hidden Hand", "Win all nine Emperor missions."},
    {"hard", "High command", "Win all nine missions of one campaign on Hard."},
    {"exchange", "New colours", "Use “Your house” to win a story mission as a different house."},
    {"full", "Full hold", "Fill a harvester with spice."},
    {"convoy", "Convoy", "Have three harvesters at the same time."},
    {"spice", "First shipment", "Unload 10,000 credits of spice in one battle."},
    {"fortune", "Spice fortune", "Unload 50,000 credits of spice in one battle."},
    {"power", "Power reserve", "Have 500 units of spare power at your base."},
    {"port", "Off-world trade", "Place an order at the Starport."},
    {"builder", "New settlement", "Place ten buildings in one battle. Walls and concrete do not count."},
    {"walls", "Stone by stone", "Place 50 wall sections in one battle."},
    {"army", "Muster", "Train or build 25 units in one battle."},
    {"elite", "Elite", "Have a unit reach the third veterancy rank."},
    {"palace", "By royal decree", "Use a Palace special ability."},
    {"engineer", "Change of hands", "Capture an enemy building with an engineer."},
    {"sabotage", "Inside job", "Destroy an enemy building with a saboteur."},
    {"deviate", "Turncoat", "Use a Deviator to take control of an enemy tank."},
    {"worm", "Back to sleep", "Drive a sandworm below half health with your weapons."},
    {"meals", "Feeding time", "Lose ten harvesters to sandworms across your battles."},
    {"play-as", "Other side", "Use “Play as” to win a mission as another side."},
    {"community", "New horizons", "Win a mission from a community campaign."},
    {"win", "First victory", "Win a skirmish against an opponent."},
    {"houses", "Four banners", "Win a skirmish as each Great House and the Emperor."},
    {"outnumbered", "Against the odds", "Win a solo skirmish against at least three Hard opponents."},
    {"rush", "Lightning raid", "Win a skirmish in under ten minutes on the game clock."},
    {"hold", "Hold the line", "Place a building and win a skirmish without losing any buildings."},
    {"untouched", "All accounted for", "Build a unit and win a skirmish without losing any units."},
    {"coop", "Shoulder to shoulder", "Win a co-op mission with another player."},
    {"multiplayer", "Rival commanders", "Win a multiplayer skirmish against a human opponent."},
    {"original", "Old school", "Play one game minute using the Original preset."},
    {"enhanced", "Fresh paint", "Play one game minute using the Enhanced preset."},
    {"reimagined", "Beyond the dunes", "Play one game minute using the 3D Reimagined preset."},
    {"classic", "New perspective", "Play one game minute using the 3D Classic preset."},
}};

std::filesystem::path profileFile(const std::filesystem::path& prefs, std::string_view player);
std::string localDate();
bool validDate(std::string_view s);

struct Book {
    std::array<std::string, kCount> dates{};
    std::array<int, 4> story{}, hard{}; // bits 0..8, missions 1..9, either variant
    int skirmish = 0, meals = 0;
    bool has(Award a) const { return !date(a).empty(); }
    const std::string& date(Award a) const { return dates[std::size_t(a)]; }
    int unlocked() const;
    bool operator==(const Book&) const = default;
    std::string serialize() const;
    bool parse(const std::string& data);
    bool read(const std::filesystem::path& path, std::string& error);
};

// Only the local side and its result belong here, including when a
// connected host simulates several other players and AI opponents.
struct Context {
    int campaign = -1, mission = 0, house = -1;
    int opponents = 0, hardEnemies = 0, allies = 0;
    bool skirmish = false, humanEnemy = false, multiplayer = false, coop = false;
    bool exchanged = false, alternate = false, hard = false, community = false;
};
struct Sample {
    std::uint32_t ticks = 0;
    int preset = -1, spice = 0, harvesters = 0, sparePower = 0;
    int unitsLost = 0, buildingsLost = 0;
    bool elite = false, cheats = false;
    game::BattleEvents events{};
};

class Battle {
  public:
    Battle(const Book& prior, Context ctx, std::uint32_t startTick = 0) : original_(prior), context_(ctx), lastTick_(startTick) {}
    void watch(const Sample& now);
    Mask pending() const { return pending_; }
    bool disqualified() const { return cheated_; }
    Book complete(bool win, const std::string& today) const;
    // Writes the awards earned so far to the profile at once (the owner, 2026-12-22: leaving a battle must not lose them).
    // Goals that need the battle's result and the counters across battles wait for save().
    bool keep(const std::filesystem::path& path, const std::string& today, std::string& error) const;
    bool save(const std::filesystem::path& path, bool win, const std::string& today, std::string& error) const;

  private:
    Book original_;
    Context context_;
    Sample latest_;
    std::uint32_t lastTick_;
    std::array<unsigned, 4> played_{};
    Mask pending_;
    bool cheated_ = false;
    void apply(Book& book, bool win, const std::string& today) const;
};

} // namespace d2k::platform::awards
