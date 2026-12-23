#pragma once
// Loading all original data one game session needs (map, mission, tileset, sprites, rules
// tables, font, strings), for a campaign mission or a skirmish map.

#include "formats/bintables.hpp"
#include "game/lockstep.hpp"
#include "game/map_policy.hpp"

#include <optional>
#include "formats/font.hpp"
#include "formats/map.hpp"
#include "formats/mission_ini.hpp"
#include "formats/mis.hpp"
#include "formats/r16.hpp"
#include "formats/techpos.hpp"
#include "formats/templates.hpp"
#include "formats/tileatr.hpp"
#include "formats/uib.hpp"
#include "formats/vars.hpp"
#include "game/scenario.hpp"
#include "game/world.hpp"
#include "render/guard_sprites.hpp"
#include "platform/split_logic.hpp"
#include "render/mod_art.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace d2k::platform {

// Lobby values for a skirmish start (mapped onto game::SkirmishSetup).
struct SkirmishOptions {
    int playerHouse = 0;  // 0 Atreides, 1 Harkonnen, 2 Ordos
    int aiPlayers = 1;
    int techLevel = 7;
    std::uint32_t startingCredits = 5000;
    int unitCount = 10;
    int worms = 1;
    int difficulty = 1;   // 0 easy, 1 normal, 2 hard (AI starting credits 7000 / 10500 / 14000;
                          // campaign games: gDifficultyLevel for the world too)
    bool crates = false;  // gNetCrates
    int playerColor = 0;  // gNetPlayerColour 0..7
    // Team skirmish (not original; Enhanced skirmish lobby): the player's team (0 none, 1..4; equal non-zero teams
    // are allies) and per computer player its house / colour / team / AI difficulty (-1 = the original's random
    // house and colour, the lobby-wide `difficulty`). Empty / all defaults = the original skirmish.
    struct Computer {
        int house = -1, color = -1, team = 0, difficulty = -1, spawn = -1, credits = -1;
    };
    int playerTeam = 0;
    std::vector<Computer> computers;
    int playerSpawn = -1;
};

// Split screen (docs/split-screen.md): player 2 of a skirmish on this machine.
struct SplitSecond {
    SplitRole role = SplitRole::Ally;
    int house = 1, color = 1, spawn = -1;
    bool swapped = false;  // player 1 takes the second gamepad (this start only, never saved)
};

// What to start: a map plus how (campaign mission rules or a skirmish lobby).
struct GameStart {
    std::string map;      // e.g. "A1V1.MAP" or "4PLAY1.MAP" (searched in maps/ then Missions/)
    std::string mapFile;  // --map-file: a map by path (skirmish; tileset and _SPAWN.MIS as for 8PLAY1.MAP); overrides `map`
    // What this machine plays (game/map_policy.hpp; App::startGame fills it): loadGameData refuses a larger map.
    game::MapLimits limits;
    std::string tileset;  // --tileset override (empty = from the mission / MP map table)
    bool skirmish = false;
    bool savedImperialOpponent = false;
    SkirmishOptions sk;
    std::optional<SplitSecond> split;  // two players on this screen; the rest of the lobby is in `sk`
    std::string title;    // shown in the pause menu
    // Where the menu returns after the game (campaign house 0..2 and mission index, or -1).
    int campaignHouse = -1, missionIndex = -1;
    std::string briefing;  // custom missions: the briefing text (in-game briefing page)
    std::string coopBriefing;  // co-op games: the mission's CoopBriefing= note, shown after the briefing (0.0.7)
    std::string communityCampaign;  // community campaign id (campaignHouse kCommunityHouse)
    // "Play as any side" (not original; docs/play-as.md): the side the human plays in a mission
    // (campaign / custom / community); -1 = the mission's own side (SideId). Chosen per start.
    int playAsSide = -1;
    // "Your house" (not original; docs/play-as.md "Your house"): 0..2 = the human side plays that house instead of
    // the mission's (a side that has it takes the human's house; house-only units follow); -1 = the mission's own.
    // Campaign / custom / community missions in single player; a campaign started with "Play as" passes it to
    // every mission (CampaignScreens). Saved (SaveMeta::yourHouse).
    int yourHouse = -1;
    // "Unit movement" (not original; game/modern_move.cpp): -1 = from Settings::modernMovement when
    // the game starts (App::startGame resolves it), 0 Original, 1 Modern. Saved (SaveMeta).
    int movement = -1;
    bool modernMovement() const { return movement == 1; }
    // "Infantry turns" (new games): -1 from settings, 0 Original, 1 On the move.
    int infantryTurnsRule = -1;
    bool infantryTurns() const { return infantryTurnsRule == 1; }
    int factoryQueuesRule = -1;
    bool factoryQueues() const { return factoryQueuesRule == 1; }
    int veterancyRule = -1;
    bool veterancy() const { return veterancyRule == 1; }
    // "Starport: retry blocked deliveries" / "Build on the top row of the map" (not original): -1 = from Settings
    // when the game starts (App::startGame), 0 off, 1 on. Saved (SaveMeta).
    int starportRetryRule = -1, buildTopRowRule = -1;
    bool starportRetry() const { return starportRetryRule == 1; }
    bool buildTopRow() const { return buildTopRowRule == 1; }
    // "AI: Modern" (not original, game/ai_modern.cpp): -1 = from Settings when the game starts, 0 off, 1 on. Saved.
    int modernAiRule = -1;
    bool modernAi() const { return modernAiRule == 1; }
    // "Wall repair" (not original, World::wallRepair): -1 = from Settings when the game starts, 0 off, 1 on. Saved.
    int wallRepairRule = -1;
    bool wallRepair() const { return wallRepairRule == 1; }
    // "Starport order limit" (not original, World::starportOrderLimit): -1 = from Settings when the game starts, else
    // 6 / 10 / 15 / 20 / 0 = Unlimited. Saved.
    int starportLimitRule = -1;
    // "Last enemy units" (not original, World::ignoreLastHarvesters): -1 = from Settings when the game starts, 0 Original,
    // 1 Ignore harvesters. Saved.
    int lastEnemiesRule = -1;
    bool ignoreLastHarvesters() const { return lastEnemiesRule == 1; }
    // "Worms eat thumpers" (not original, World::wormsEatThumpers): -1 = from Settings when the game starts, 0 Original,
    // 1 On. Saved.
    int thumperRule = -1;
    bool wormsEatThumpers() const { return thumperRule == 1; }
    // "Free harvester when none left" (not original, World::freeHarvester): -1 = from Settings when the game starts,
    // 0 Original, 1 On. Saved.
    int freeHarvesterRule = -1;
    bool freeHarvester() const { return freeHarvesterRule == 1; }
    // "Concrete" (not original option, Slon; first "Building decay"; World::noBuildingDecay): -1 = from Settings when the
    // game starts, 0 Original, 1 Not needed (full health, no decay, no concrete). Saved.
    int decayRule = -1;
    bool noBuildingDecay() const { return decayRule == 1; }
    // Single player / skirmish Restart: the per-game rules above go back to "from Settings" (-1), so the restarted game
    // takes the current Options -> Game rules (not the ones stamped when the first game started). Start positions and
    // the CD rules are decided during the setup and stay as they were.
    void takeRulesFromSettings() {
        infantryTurnsRule = factoryQueuesRule = veterancyRule = movement = starportRetryRule = buildTopRowRule = modernAiRule = -1;
        wallRepairRule = starportLimitRule = lastEnemiesRule = thumperRule = freeHarvesterRule = decayRule = fireMoveRule = -1;
        buildSpeedRule = mpUnitsRule = idleHarvestersRule = repairAirliftRule = smarterHarvestersRule = imperialGuardRule = -1;
        onSiteRule = -1;
    }
    // "Firing on the move" (not original, Slon; World::fireOnTheMove): -1 = from Settings, 0 Original, 1 On. Saved.
    int fireMoveRule = -1;
    bool fireOnTheMove() const { return fireMoveRule == 1; }
    // 0.0.7 rules (not original), -1 = from Settings when the game starts (App::startGame), all saved:
    // "Build speed" (DaveKing12345, GitHub #86; World::buildSpeedPercent): 100 Original / 150 / 200 / 300.
    int buildSpeedRule = -1;
    int buildSpeed() const { return buildSpeedRule < 0 ? 100 : buildSpeedRule; }
    // "Multiplayer-only units" (DaveKing12345, GitHub #88; World::noMpOnlyUnits): 0 On (Original), 1 Off.
    int mpUnitsRule = -1;
    bool noMpOnlyUnits() const { return mpUnitsRule == 1; }
    // "Idle harvesters" (MrChaser and strategyfun; World::idleHarvesters): 0 Original, 1 Back to work.
    int idleHarvestersRule = -1;
    bool idleHarvesters() const { return idleHarvestersRule == 1; }
    // "Start positions" (Pirate667, Discord; SkirmishSetup::sharedStarts): 0 Original, 1 Shared. Skirmish only.
    int sharedStartsRule = -1;
    bool sharedStarts() const { return sharedStartsRule == 1; }
    // "Building placement" (disorderforever-cmd, GitHub #90; World::pushInfantry): 0 Original, 1 Push infantry.
    int pushInfantryRule = -1;
    int repairAirliftRule = -1;  // option at start, carried in the world on load
    int smarterHarvestersRule = -1;
    int imperialGuardRule = -1;
    bool pushInfantry() const { return pushInfantryRule == 1; }
    // "Construction" (the owner; docs/on-site-construction.md; World::onSite): 0 Original, 1 On site. Carried in the world on load.
    int onSiteRule = -1;
    // "Ready bases" (not original; docs/map-generator.md, SkirmishSetup::readyBases): 0 none, 1 Outpost, 2 Base, 3 Full base.
    // Chosen by the host for skirmishes. Missions use their own objects.
    int readyBasesRule = 0;
    int starportLimit() const { return starportLimitRule < 0 ? 6 : starportLimitRule; }
    // "Game rules (1998 CD data)" (docs/cd-vs-106.md, formats/rules106.hpp): 1 = the 1998 CD's data is played with the
    // 1.06 rules; 0 = the data's own rules; -1 = from Settings (App::startGame; multiplayer: formats::cdRules106()).
    // Only ever 1 on the CD's data. Saved (SaveMeta::cdRules106).
    int cdRules106Rule = -1;
    // Multiplayer (docs/multiplayer.md): the game start every peer builds from - players, sides,
    // and the host's lobby rules. Set: the skirmish runs with several human sides and every
    // rule that changes the simulation comes from here, never from this machine's settings.
    std::optional<game::MpStart> mp;
    // A multiplayer game resumed from a save (mp->saveHash): this machine's copy of it (saves/mp/*.d2kmp).
    std::string mpSavePath;
    // Community files received in a multiplayer lobby (platform/mp_downloads.hpp): the download folder of the start's
    // fingerprint; when it holds the map / mission, its community files are read from there ("" = none).
    std::string contentOverlay;
    // The game's random seed (start positions, AI houses, crates, ...), single player only; multiplayer: mp->seed.
    // 0 = the fixed seed 1 (tests, one-frame runs). `freshSeed`: it came from the clock (App::startGame), so a restart
    // draws a new one, as in the original. Not saved: a save holds the state of the random stream itself.
    std::uint32_t seed = 0;
    bool freshSeed = false;
    bool replay = false;  // the replay viewer (the menu returns to the replays list)
    // A Test game from the map editor (docs/map-editor.md "Test"): the map is the editor's written test package
    // (`contentOverlay`); the pause menu's Quit reads "Back to editor", saving and autosaves are off, the cheat menu is
    // available whatever the setting says. The App returns to the editor when the session ends.
    bool editorTest = false;
};

// A side the player can take in a mission ("Play as"): sides that start with units or
// buildings on the map (the sandworm house excluded), the mission's own side first.
struct PlayAsOption {
    int side = 0;
    int house = 0;       // .MIS house of the side (0..7)
    int objects = 0;     // units + buildings on the map
    bool original = false;  // the mission's own side (SideId)
};
// Reads the mission's .ini, .MAP, .MIS and bin/TILEDATA.BIN; empty when something is missing or
// for skirmish maps. `map` as in GameStart::map.
std::vector<PlayAsOption> playAsOptions(const std::string& dataDir, const std::string& map, const std::string& overlay = {});
// "Your house" (not original): the houses offered for a side of house `own` - its own first, then the other great
// houses; empty when the side is not one of the three (Emperor, Fremen, ... sides keep their house).
std::vector<int> yourHouseChoices(int own);
// "Atreides", "Harkonnen", ..., "Sandworm" (bin/COLOURS order); "Side N" past the table.
const char* houseName(int house);

// All original data needed to show a scenario.
struct GameData {
    std::string dataDir;
    formats::R16File tiles;
    formats::R16File sprites;
    formats::Templates templates;
    // Keep render-only strips separate from the setup used by rulesOf(), save files and lockstep.
    std::shared_ptr<const formats::Templates> imperialArt;
    render::GuardFrames guardFrames;
    const formats::Templates& viewTemplates() const { return imperialArt ? *imperialArt : templates; }
    formats::TileData tileData;
    formats::HouseColours colours;
    formats::SpeedTable speed;
    formats::ArmourTable armour;
    formats::MisFile mission;
    formats::Font font;
    formats::StringTable text;   // UI_DATA/Text.UIB (mission messages by index)
    formats::R16File ui;         // UI_ENG.R16 (banners, sidebar buttons, power bar, radar logos)
    // Original in-game UI (Graphics: Original; re/notes/ui.md). Empty when the files are missing.
    std::vector<std::uint8_t> uibb;    // UIBB.R16: 640x400 RGB555 backdrop of the in-game frame
    formats::Font fontCol;             // FONTCOL.FNT (font 1: timer, messages, Ready/Hold)
    formats::FontPalette fontColPalette{};  // FONTCOL.FPL
    bool haveFontCol = false;
    formats::MapFile map;
    formats::TileAtr tileAtr;
    formats::TechPos techPos;    // bin/TECHPOS.BIN (skirmish starting units)
    bool haveTechPos = false;
    game::Scenario scenario;
    std::string tilesetName;
    game::BuildingArtSizes buildingArt;  // frame sizes the model reads (see game/world.hpp)
    std::vector<std::uint8_t> builExp;   // bin/BUILEXP.BIN: building damage smoke points
    formats::Vars vars;                  // bin/VARS.BIN: game-rule variables
    std::vector<std::uint8_t> circles;   // bin/CIRCLES.BIN: shroud reveal masks
    int playerSide = 0;                  // Missions/<map>.ini SideId (Gruntmods launcher data); 0 in skirmish;
                                         // the chosen side with GameStart::playAsSide
    int missionSide = 0;                 // the mission's own side (SideId), = playerSide unless playing as another
    bool playAs() const { return !start.skirmish && missionSide != playerSide; }
    // Mission music (re/notes/audio.md): the first track (Music/<track>.AUD) and whether the
    // campaign rule applies (GameType 0: a random house track after it ends; else it loops).
    std::string musicTrack;
    bool campaignMusic = false;
    GameStart start;
    // Community missions (Missions/<stem>.ini; docs/community-campaigns.md).
    std::string modsDataDir;                 // CustomCampaignData/<folder>/<mods>/data, or ""
    game::RulesExt rulesExt;                 // [Vars] patch rules the model implements
    std::map<int, std::string> missionText;  // [Text]: message strings replacing the table's
    std::array<std::string, 8> sideNames{};  // [Sides] / [Data] PlayersFile= names ("" = default)
    // What the mods folder's DATA.R16 / Templates.bin / tileset change in the art (render/mod_art.hpp):
    // those frames / types / tiles never take art-pack frames or 3D models. Inactive for vanilla data.
    render::ModArt modArt;
    // The 1998 CD's data played with the 1.06 rules (GameStart::cdRules106Rule): Templates / TECHPOS / TILEDATA with
    // the 1.06 table, DATA.R16 renumbered as 1.06's; `standInFrames` = its frames that 1.00 has no art for (copies of
    // similar frames: the Grenadier = tinted light infantry, ...; an art pack's own frames replace them).
    bool cdRules106 = false;
    std::vector<int> standInFrames;
};

// The tileset a stock skirmish map of the data folder plays on (_SPAWN.MIS's BLOXBGBS / TILEATR3, or the
// original's forced tileset for some maps by name): the map editor opens such a map with these names.
void stockMapTileset(const std::string& stem, std::string& tileset, std::string& tileAttributes);

// Throws std::runtime_error with a readable message when something required is missing.
GameData loadGameData(const std::string& dataDir, const GameStart& start);

// The received mission's INI, using a local translation for a matching built-in base INI.
formats::MissionIni loadDownloadedMissionIni(const std::string& dataDir, const std::string& overlay, const std::string& map);

game::Rules rulesOf(const GameData& g);
// A seed from the clock for a new single player game (never 0; two calls in a row differ).
std::uint32_t newGameSeed();
// Applies a [Vars] section (rules.ini or a mission .ini) to the VARS.BIN variables and the
// patch rules; `missionFile` = the mission's own .ini (InfiniteSpice is only read from it).
void applyMissionVars(const formats::IniSection& vars, formats::Vars& v, game::RulesExt& ext, bool missionFile);
game::SkirmishSetup skirmishSetupOf(const GameData& g);

// The simulation rate depends on the GameSpeed setting (Settings::gameTicksPerSecond,
// re/notes/timing.md). Game-time displays use the original's 25 ticks per "second"
// (mission timer: ticks / 1500 minutes, ticks / 25 % 60 seconds in FUN_004255e0).
constexpr int kTicksPerGameSecond = 25;

}  // namespace d2k::platform
