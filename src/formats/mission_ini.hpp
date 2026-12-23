#pragma once
// Mission .ini files next to a map in data/Missions (community-patch / Gruntmods launcher
// extension, docs/community-campaigns.md): [Basic] name, author, music, player side, briefing,
// text table; [Data] the CustomCampaignData links (campaign folder, mods folder, colours file,
// players file, intel id); [Vars] rule overrides; [Text] message strings by index; [Sides]
// side names. Key names are case-insensitive (GetPrivateProfileString).
// Field list cross-checked with D2kEditor _missionini.pas (MIT) and the launcher's strings.

#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace d2k::formats {

// Minimal INI reader: lower-case section name -> (key, value) list in file order. Lines are
// trimmed; ';' / '#' start comments; bytes are kept as they are (Latin-1 in these files).
using IniSection = std::vector<std::pair<std::string, std::string>>;
using IniFile = std::map<std::string, IniSection>;
IniFile parseIni(const std::string& text);
IniFile readIni(const std::string& path);  // empty when the file is missing
std::string iniGet(const IniFile& ini, const std::string& section, const std::string& key, const std::string& def = {});
const IniSection* iniSection(const IniFile& ini, const std::string& section);

struct MissionIni {
    bool present = false;  // the file existed
    // [Basic]
    std::string name, author, music;
    int sideId = -1;        // -1 = not set
    int missionNumber = 0;  // >0: the game uses IG<side><n>MIS.UIL for the in-game briefing
    std::string textUib;              // replacement for UI_DATA/Text.UIB (mods folder UI_DATA first)
    std::string textUibBriefingKey;   // briefing entry in that table
    std::string briefing;             // raw Briefing= ('_' = line break)
    std::string coopBriefing;         // raw CoopBriefing= (0.0.7): extra text for co-op games, shown after the briefing
    // Not original (OpenD2K's own missions, see findBuiltinMission): the stem of the map of the
    // player's own data the mission runs on - the mission folder holds no .MAP.
    std::string baseMap;
    // [Data] (MissionLauncher 1.2+: CustomCampaignData/<campaignFolder>/...)
    std::string campaignFolder, modsFolder, coloursFile, playersFile, intelId;
    IniSection vars;                  // [Vars] as written
    std::map<int, std::string> text;  // [Text] message index -> text
    std::array<std::string, 8> sides; // [Sides] side names (editor data; "" = default)
    // Code page of the text values above (bytes are kept as in the file): CP1252 unless the file
    // is UTF-8 (lang::kUtf8) or Russian (1251) — formats/language.hpp detectCodepage.
    int codepage = 1252;
};

MissionIni parseMissionIni(const IniFile& ini);
MissionIni loadMissionIni(const std::string& path);

// Localized campaign texts (OpenD2K's own missions, docs/campaign-localization.md): next to <stem>.ini a
// <stem>.<suffix>.ini ("fr", "de", "es", "ru", "uk", "zh-CN", "nl", "ko-KR", UTF-8) holds the same keys in another language. Its
// Name/Briefing in [Basic] and its messages in [Text] replace the base file's values, key by key (other [Basic] keys
// are ignored: a translation never changes how the mission plays); every key it lacks stays as the base file has it.
// The merged text is UTF-8 (MissionIni::codepage = kUtf8 when any non-ASCII text is in it).
// `suffix` "" = the base file alone.
MissionIni loadMissionIni(const std::string& path, const std::string& suffix);
// The path of the localized file for `path` ("<dir>/E5V1.ini" + "de" -> "<dir>/E5V1.de.ini", found case-
// insensitively), "" when there is none.
std::string localizedIniPath(const std::string& path, const std::string& suffix);
// A file name that is a localized text file, not a mission: "E5V1.de.ini" (any of the language suffixes).
bool isLocalizedIniName(const std::string& fileName);
// The overlay applied: base values replaced by the overlay's, both given as parsed files whose text is converted
// to UTF-8 first.
IniFile mergeLocalizedIni(const IniFile& base, const IniFile& overlay);

// "Briefing=" text: '_' is a line break (the launcher / in-game-briefing.c replace it with the
// font's 0xAC line break). Returns '\n'-separated text.
std::string missionBriefingText(const std::string& raw);
std::string missionBriefingUtf8(const MissionIni& mission);
std::string missionCoopBriefingUtf8(const MissionIni& mission);  // CoopBriefing= (empty: none)

// Paths in the game folder (the parent of the data folder). Empty when missing.
//   CustomCampaignData/<campaignFolder>
std::string customCampaignDir(const std::string& dataDir, const std::string& campaignFolder);
//   CustomCampaignData/<campaignFolder>/<modsFolder>/data: files that replace data/... for the
//   mission (the launcher copies them over data/ before starting the game).
std::string missionModsDataDir(const std::string& dataDir, const MissionIni& ini);
// Overlay lookup: <modsData>/<sub>/<name> if it exists, else <dataDir>/<sub>/<name>
// (case-insensitive; sub may be "" or e.g. "bin", "UI_DATA").
std::string findOverlayFile(const std::string& modsData, const std::string& dataDir, const std::string& sub,
                            const std::string& name);

// Players/<file>.ini: [Player0..7] name= / short= (side display names), as UTF-8.
std::array<std::string, 8> loadPlayersFile(const std::string& path);

// --- OpenD2K's own missions (not original; docs/emperor-campaign.md "Mission files") -----------
// A built-in mission folder (campaigns/<name>/, shipped with the app, read-only) holds <stem>.ini
// and <stem>.MIS, and either <stem>.MAP - a map of our own, authored with tools/mission/map_tool.py
// (tile numbers of the player's tileset, never a copy of an original map) - or [Basic]
// BaseMap=<stem>, which names a map of the player's own game data, loaded unmodified with our
// .MIS / .ini on top. No original map is ever shipped.
struct MissionFiles {
    std::string ini, mis, map;  // paths ("" = missing)
    std::string dir;            // the built-in folder the mission is in ("" = not a built-in mission)
    std::string baseMap;        // its BaseMap= stem
    bool ownMap = false;        // `map` is the folder's own <stem>.MAP
    bool builtin() const { return !dir.empty(); }
};
// The map `name` ("A1V1.MAP") in the data folder: maps/ then Missions/ (case-insensitive).
std::string findDataMap(const std::string& dataDir, const std::string& name);
// The campaign missions folder as spelled on disk: data/Missions (any case), else a Missions folder
// next to data/ (some original installs, see D2kEditor _settings.pas), else data/Missions.
std::string missionsDir(const std::string& dataDir);
// An original campaign stem "A1V1" / "h9v2" (house letter, mission digit, V, variant digit): the house
// 0..2 (Atreides / Harkonnen / Ordos), else -1. The original takes the player's side from the house
// (CUIManager__LoadMission 0x4752c0); the Gruntmods .ini files only restate it (SideId=).
int originalCampaignHouse(const std::string& stem);
// The built-in mission `stem` in `builtinDirs` (the first folder with <stem>.ini). `map` is its
// own <stem>.MAP, else its BaseMap in `dataDir`: "" when the player's data does not have it (or
// BaseMap= is missing).
// Not a built-in mission: an empty result. Built-in stems are reserved - callers ask here first.
MissionFiles findBuiltinMission(const std::string& dataDir, const std::vector<std::string>& builtinDirs,
                                const std::string& stem);

}  // namespace d2k::formats
