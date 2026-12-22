#include "platform/catalog.hpp"
#include "formats/mod_layer.hpp"

#include "editor/package.hpp"
#include "editor/share_rule.hpp"
#include "formats/content_transfer.hpp"
#include "formats/ini_doc.hpp"
#include "formats/content_manifest.hpp"
#include "formats/map.hpp"
#include "platform/game_data.hpp"
#include "render/ui_text.hpp"

#include "platform/data_dir.hpp"
#include "platform/language.hpp"

#include "formats/io.hpp"
#include "formats/language.hpp"
#include "formats/mission_ini.hpp"
#include "game/map_policy.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

namespace d2k::platform {

const char* const kHouseNames[3] = {"Atreides", "Harkonnen", "Ordos"};

const char* skirmishHouseName(int house) { return house == 3 ? "Emperor (OpenD2K)" : kHouseNames[std::clamp(house, 0, 2)]; }

int nextSkirmishHouse(int house, bool random) {
    if (house < 0 || house > 3) return 0;
    if (house == 3) return random ? -1 : 0;
    return house + 1;
}

// Text.UIB uses '¬' (0xAC in Latin-1) as a line break; Gruntmods inline briefings use "__".
std::string uibBriefingUtf8(const std::string& text, int codepage) {
    const std::string s = formats::lang::expandUibBreaks(text, codepage);
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == '_' && i + 1 < s.size() && s[i + 1] == '_') { out += "\n\n"; ++i; }
        else out += static_cast<char>(c);
    }
    while (!out.empty() && (out.front() == '\n' || out.front() == ' ')) out.erase(out.begin());
    return formats::lang::sourceToUtf8(out, codepage);
}

namespace {

namespace fs = std::filesystem;

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

using formats::IniFile;
using formats::iniGet;
using formats::readIni;

// Case-insensitive compare with digit runs compared as numbers ("Mission 2" < "Mission 10").
bool naturalLess(const std::string& a, const std::string& b) {
    std::size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        const unsigned char ca = static_cast<unsigned char>(a[i]), cb = static_cast<unsigned char>(b[j]);
        if (std::isdigit(ca) && std::isdigit(cb)) {
            std::size_t i2 = i, j2 = j;
            while (i2 < a.size() && std::isdigit(static_cast<unsigned char>(a[i2]))) ++i2;
            while (j2 < b.size() && std::isdigit(static_cast<unsigned char>(b[j2]))) ++j2;
            const long na = std::atol(a.substr(i, i2 - i).c_str()), nb = std::atol(b.substr(j, j2 - j).c_str());
            if (na != nb) return na < nb;
            i = i2;
            j = j2;
            continue;
        }
        const int la = std::tolower(ca), lb = std::tolower(cb);
        if (la != lb) return la < lb;
        ++i;
        ++j;
    }
    return a.size() - i < b.size() - j;
}

bool isCampaignStem(const std::string& stem) {
    // [AHO]<digit>V<digit>
    return stem.size() == 4 && (stem[0] == 'A' || stem[0] == 'H' || stem[0] == 'O') && std::isdigit((unsigned char)stem[1]) &&
           (stem[2] == 'V' || stem[2] == 'v') && std::isdigit((unsigned char)stem[3]);
}

}  // namespace

Catalog Catalog::load(const std::string& dataDir) {
    Catalog c;
    using formats::findGameFile;
    // Text.UIB with the active language's values (platform/language.hpp).
    try { c.text = loadGameText(dataDir); } catch (const std::exception& e) { SDL_Log("Text.UIB: %s", e.what()); }
    const int gameCp = formats::lang::activeCodepage();  // c.text (the language's table)
    const std::string missions = formats::missionsDir(dataDir), maps = formats::dataSubdir(dataDir, "maps");

    // Index the folders once (case-insensitive lookups).
    std::map<std::string, std::string> missionFiles, mapFiles;
    struct MissionText {
        formats::StringTable table;
        bool unverified = false;
    };
    std::map<std::string, MissionText> uibCache;
    std::error_code ec;
    formats::forEachGameEntry(missions, [&](const fs::directory_entry& e) { missionFiles[lower(e.path().filename().string())] = e.path().filename().string(); });
    formats::forEachGameEntry(maps, [&](const fs::directory_entry& e) { mapFiles[lower(e.path().filename().string())] = e.path().filename().string(); });

    for (const auto& [lname, fname] : missionFiles) {
        if (lname.size() < 5 || lname.substr(lname.size() - 4) != ".ini") continue;
        const std::string stem = fname.substr(0, fname.size() - 4);
        const std::string lstem = lower(stem);
        auto mapIt = missionFiles.find(lstem + ".map");
        if (mapIt == missionFiles.end()) continue;
        const bool hasMis = missionFiles.count(lstem + ".mis") || missionFiles.count("_" + lstem + ".mis") ||
                            mapFiles.count("_" + lstem + ".mis");
        if (!hasMis) continue;
        const formats::MissionIni mi = formats::loadMissionIni(findGameFile(missions, fname));
        MissionInfo m;
        m.map = mapIt->second;
        m.stem = stem;
        // Catalog text is UTF-8: each string converted from its own file's code page (a
        // community .ini is Latin unless it is UTF-8 or Russian), drawn right by the Play font
        // and, converted to the active code page, by the bitmap fonts (render/text.cpp).
        const int iniCp = mi.codepage;
        m.name = formats::lang::sourceToUtf8(mi.name, iniCp);
        if (m.name.empty()) m.name = stem;
        m.author = formats::lang::sourceToUtf8(mi.author, iniCp);
        m.side = std::max(mi.sideId, 0) & 7;
        m.number = mi.missionNumber;
        m.campaignFolder = mi.campaignFolder;
        m.modsFolder = mi.modsFolder;
        m.intelId = mi.intelId;
        // Briefing: Briefing= wins (the launcher ignores the key then), else TextUibBriefingKey
        // in the mission's TextUib (mods folder UI_DATA first) or Text.UIB.
        if (!mi.briefing.empty()) m.briefing = formats::missionBriefingUtf8(mi);
        m.coopBriefing = formats::missionCoopBriefingUtf8(mi);
        if (m.briefing.empty() && !mi.textUibBriefingKey.empty()) {
            const formats::StringTable* table = &c.text;
            int tableCp = gameCp;
            if (!mi.textUib.empty() || !mi.modsFolder.empty()) {
                const std::string key = lower(mi.campaignFolder + "/" + mi.modsFolder + "/" + mi.textUib);
                auto it = uibCache.find(key);
                if (it == uibCache.end()) {
                    MissionText text;
                    const std::string mods = formats::missionModsDataDir(dataDir, mi);
                    std::string p;
                    if (!mi.textUib.empty()) {
                        p = formats::findOverlayFile(mods, {}, "UI_DATA", mi.textUib);
                        text.unverified = p.empty() && SDL_strcasecmp(mi.textUib.c_str(), "Text.UIB") != 0;
                        if (p.empty()) p = formats::findOverlayFile({}, dataDir, "UI_DATA", mi.textUib);
                    }
                    if (p.empty()) p = formats::findOverlayFile(mods, {}, "UI_DATA", "Text.UIB");
                    if (!p.empty()) {
                        try {
                            text.table = loadGameText(dataDir, p, formats::lang::kUtf8);
                        } catch (const std::exception& e) { SDL_Log("%s: %s", p.c_str(), e.what()); }
                    }
                    it = uibCache.emplace(key, std::move(text)).first;
                }
                m.briefingNeedsUnverifiedUib = it->second.unverified;
                if (!it->second.table.entries.empty()) {
                    table = &it->second.table;
                    tableCp = formats::lang::kUtf8;
                }
            }
            if (const std::string* t = table->find(mi.textUibBriefingKey))
                m.briefing = uibBriefingUtf8(*t, tableCp);
            else if (const std::string* t2 = c.text.find(mi.textUibBriefingKey))
                m.briefing = uibBriefingUtf8(*t2, gameCp);
        }
        // Intel entries (MissionLauncher: CustomCampaignData/<folder>/Intel/Entries/<id>_<n>.txt).
        if (!mi.intelId.empty()) {
            const std::string dir = formats::customCampaignDir(dataDir, mi.campaignFolder);
            const std::string intel = dir.empty() ? std::string() : formats::findGameFile(dir, "Intel");
            const std::string entries = intel.empty() ? std::string() : formats::findGameFile(intel, "Entries");
            for (int k = 1; k <= 4 && !entries.empty(); ++k) {
                const std::string p = formats::findGameFile(entries, mi.intelId + "_" + std::to_string(k) + ".txt");
                if (p.empty()) continue;
                try {
                    const auto bytes = formats::readFile(p);
                    std::string t(bytes.begin(), bytes.end());
                    std::string clean;
                    for (char ch : t)
                        if (ch != '\r') clean += ch;
                    if (!clean.empty()) m.intel.push_back(formats::lang::sourceToUtf8(clean, formats::lang::detectCodepage(clean)));
                } catch (const std::exception&) {}
            }
        }
        // Extended .MIS (1.06p+ event system): more than the original 68066 bytes.
        {
            std::string misName = missionFiles.count(lstem + ".mis") ? missionFiles[lstem + ".mis"] : std::string();
            if (misName.empty() && missionFiles.count("_" + lstem + ".mis")) misName = missionFiles["_" + lstem + ".mis"];
            std::error_code fec;
            const auto size = misName.empty() ? 0 : fs::file_size(findGameFile(missions, misName), fec);
            if (!fec && size >= 68066 + 4) {
                m.extendedMis = true;
                std::ifstream in(findGameFile(missions, misName), std::ios::binary);
                in.seekg(68066);
                unsigned char b[2] = {0, 0};
                in.read(reinterpret_cast<char*>(b), 2);
                m.extendedEvents = b[0] | (b[1] << 8);
            }
        }
        const auto dash = m.name.rfind(" - ");
        m.shortName = dash == std::string::npos ? m.name : m.name.substr(dash + 3);
        std::string ustem = stem;
        for (auto& ch : ustem) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        if (isCampaignStem(ustem)) {
            m.house = ustem[0] == 'A' ? 0 : ustem[0] == 'H' ? 1 : 2;
            // "Atreides Mission 1a" -> "Mission 1a"
            if (const auto at = m.shortName.find("Mission"); at != std::string::npos) m.shortName = m.shortName.substr(at);
            const std::string base = "Mission " + std::string(1, ustem[1]);
            const bool standardShort = m.shortName == base ||
                ((ustem[3] == '1' || ustem[3] == '2') && m.shortName == base + char('a' + ustem[3] - '1'));
            const std::string standardFull = std::string(kHouseNames[m.house]) + " " + m.shortName;
            m.standardName = standardShort && (m.name == standardFull || m.name == "Original Campaign - " + standardFull);
            c.campaign[m.house].push_back(std::move(m));
        } else {
            m.house = m.side <= 2 ? m.side : -1;
            c.custom.push_back(std::move(m));
        }
    }
    // An original install (the 1998 CD, a plain 1.06 patch) has the campaign's .MAP + .MIS but not the
    // Gruntmods launcher's Missions/<stem>.ini: list those missions as the original game knows them -
    // the house by the letter, the number by the digit, the briefing <H>M<n>Text2 in Text.UIB
    // (what the Gruntmods files restate; CUIManager__LoadMission 0x4752c0).
    for (const auto& [lname, fname] : missionFiles) {
        if (lname.size() != 8 || lname.substr(4) != ".map") continue;
        const std::string lstem = lname.substr(0, 4);
        const int house = formats::originalCampaignHouse(lstem);
        if (house < 0 || missionFiles.count(lstem + ".ini")) continue;
        if (!missionFiles.count(lstem + ".mis") && !missionFiles.count("_" + lstem + ".mis") && !mapFiles.count("_" + lstem + ".mis"))
            continue;
        std::string ustem = lstem;
        for (auto& ch : ustem) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        MissionInfo m;
        m.map = fname;
        m.stem = fname.substr(0, 4);
        m.house = m.side = house;
        m.number = ustem[1] - '0';
        // "Mission 1a" / "Mission 1b" where the mission has two variants (V1 / V2), else "Mission 4".
        const char other = ustem[3] == '1' ? '2' : '1';
        const bool variants = missionFiles.count(lstem.substr(0, 3) + std::string(1, other) + ".map") > 0;
        m.shortName = "Mission " + std::string(1, ustem[1]) + (variants ? std::string(1, char('a' + (ustem[3] - '1'))) : std::string());
        m.name = std::string(kHouseNames[house]) + " " + m.shortName;
        m.standardName = true;
        const std::string key = std::string(1, "AHO"[house]) + "M" + ustem[1] + "Text2";
        if (const std::string* t = c.text.find(key)) m.briefing = uibBriefingUtf8(*t, gameCp);
        c.campaign[house].push_back(std::move(m));
    }
    // OpenD2K's own missions (not original; formats::findBuiltinMission, docs/emperor-campaign.md):
    // campaigns/<folder>/<stem>.ini + <stem>.MIS, listed when the player's data has the map they run
    // on (BaseMap=). They join the custom list and - by their names, like the community ones - a
    // campaign. campaign.ini [Campaign] AllMissionsOpen=Yes: no mission is locked (play-testing).
    std::map<std::string, bool> allOpen;  // built-in folder name -> AllMissionsOpen
    std::set<std::string> reserved;
    for (const std::string& dir : builtinMissionDirs()) {
        const std::string folder = fs::path(dir).filename().string();
        const std::string open = lower(iniGet(readIni(findGameFile(dir, "campaign.ini")), "Campaign", "AllMissionsOpen"));
        allOpen[folder] = open == "yes" || open == "true" || open == "1";
        std::vector<std::string> stems;
        formats::forEachGameEntry(dir, [&](const fs::directory_entry& e) {
            const std::string name = e.path().filename().string();
            if (lower(e.path().extension().string()) == ".ini" && lower(name) != "campaign.ini" && !formats::isLocalizedIniName(name))
                stems.push_back(e.path().stem().string());
        });
        std::sort(stems.begin(), stems.end());
        for (const std::string& stem : stems) {
            const formats::MissionFiles files = formats::findBuiltinMission(dataDir, {dir}, stem);
            if (files.mis.empty()) continue;
            if (files.map.empty()) {
                SDL_Log("Built-in mission %s/%s: the map %s.MAP it runs on is not in this game data", folder.c_str(), stem.c_str(),
                        files.baseMap.c_str());
                continue;
            }
            if (!reserved.insert(lower(stem)).second) continue;  // A higher-priority campaign supplied this stem.
            // Built-in stems are reserved (loadGameData asks the built-in folders first).
            std::erase_if(c.custom, [&](const MissionInfo& o) { return lower(o.stem) == lower(stem); });
            const formats::MissionIni mi = formats::loadMissionIni(files.ini, campaignTextSuffix());
            MissionInfo m;
            m.map = stem + ".MAP";  // a name only (loadGameData finds the file through the built-in folders)
            m.stem = stem;
            m.builtin = folder;
            m.baseMap = files.ownMap ? stem : files.baseMap;
            m.name = formats::lang::sourceToUtf8(mi.name, mi.codepage);
            if (m.name.empty()) m.name = stem;
            m.author = formats::lang::sourceToUtf8(mi.author, mi.codepage);
            m.side = std::max(mi.sideId, 0) & 7;
            m.number = mi.missionNumber;
            m.house = m.side <= 2 ? m.side : -1;
            if (!mi.briefing.empty()) m.briefing = formats::missionBriefingUtf8(mi);
            m.coopBriefing = formats::missionCoopBriefingUtf8(mi);
            std::error_code fec;
            if (const auto size = fs::file_size(files.mis, fec); !fec && size >= 68066 + 4) {
                m.extendedMis = true;
                std::ifstream in(files.mis, std::ios::binary);
                in.seekg(68066);
                unsigned char b[2] = {0, 0};
                in.read(reinterpret_cast<char*>(b), 2);
                m.extendedEvents = b[0] | (b[1] << 8);
            }
            const auto dash = m.name.rfind(" - ");
            m.shortName = dash == std::string::npos ? m.name : m.name.substr(dash + 3);
            c.custom.push_back(std::move(m));
        }
    }
    for (auto& list : c.campaign)
        std::sort(list.begin(), list.end(), [](const MissionInfo& a, const MissionInfo& b) { return lower(a.map) < lower(b.map); });
    std::sort(c.custom.begin(), c.custom.end(), [](const MissionInfo& a, const MissionInfo& b) { return naturalLess(a.name, b.name); });
    {
        std::vector<formats::CommunityMissionRef> refs;
        refs.reserve(c.custom.size());
        for (const auto& m : c.custom) refs.push_back({m.stem, m.name, m.author, m.side, m.campaignFolder, m.builtin});
        c.community = formats::buildCommunityCampaigns(refs, dataDir);
        for (auto& cc : c.community)
            if (!cc.builtin.empty()) cc.allOpen = allOpen[cc.builtin];
    }

    // Use the translated Text.UIB label for stock names. An INI can name its maps independently.
    formats::StringTable english;
    {
        const std::string path = findGameFile(formats::dataSubdir(dataDir, "UI_DATA"), "Text.UIB");
        if (!path.empty()) {
            try { english = formats::loadUib(path); } catch (const std::exception& e) { SDL_Log("Text.UIB: %s", e.what()); }
        }
    }
    const auto setMapName = [&](SkirmishMap& m, const std::string* name) {
        const std::string key = "map_" + m.stem;
        if (const auto* original = english.findNoCase(key); original && (!name || *name == *original)) {
            m.stockName = formats::lang::sourceToUtf8(*original, languageSources().stockTextCodepage);  // (1251: a Russian repack)
            if (const auto* translated = c.text.findNoCase(key);
                !activeLanguage().ownTextTsv.empty() && translated && !translated->empty()) {
                m.name = formats::lang::sourceToUtf8(*translated, gameCp);
                m.localizedName = true;
                return;
            }
        }
        m.name = name ? formats::lang::sourceToUtf8(*name, formats::lang::detectCodepage(*name)) : m.stem;
    };
    const auto mp = readIni(findGameFile(maps, "MultiplayerMaps.ini"));
    if (auto it = mp.find("maps"); it != mp.end()) {
        for (const auto& [stem, name] : it->second) {
            auto f = mapFiles.find(lower(stem) + ".map");
            if (f == mapFiles.end()) continue;
            SkirmishMap m;
            m.stem = stem;
            setMapName(m, &name);
            m.file = f->second;
            // "(MED 2-4 player)" -> 4; else the digit in "<n>PLAY" (0 = unknown -> 8).
            m.maxPlayers = std::isdigit((unsigned char)stem[0]) ? stem[0] - '0' : 0;
            if (const auto p = name.find(" player"); p != std::string::npos) {
                std::size_t q = p;
                while (q > 0 && std::isdigit((unsigned char)name[q - 1])) --q;
                if (q < p) m.maxPlayers = std::atoi(name.c_str() + q);
            }
            if (m.maxPlayers < 2) m.maxPlayers = 8;
            c.skirmish.push_back(std::move(m));
        }
    } else {
        // No MultiplayerMaps.ini (the original 1998 CD install, a plain 1.06): every maps/<n>PLAY*.MAP,
        // named by its file name, sorted by players then number ("2PLAY2" before "2PLAY10").
        for (const auto& [lname, file] : mapFiles) {
            if (lname.size() < 10 || !std::isdigit((unsigned char)lname[0]) || lname.compare(1, 4, "play") != 0) continue;
            SkirmishMap m;
            m.file = file;
            m.stem = std::filesystem::path(file).stem().string();
            setMapName(m, nullptr);
            m.maxPlayers = std::max(2, lname[0] - '0');
            c.skirmish.push_back(std::move(m));
        }
        auto key = [](const SkirmishMap& m) { return std::pair{m.maxPlayers, std::atoi(m.stem.c_str() + 5)}; };
        std::sort(c.skirmish.begin(), c.skirmish.end(), [&](const SkirmishMap& a, const SkirmishMap& b) { return key(a) < key(b); });
    }
    // A standalone large map from the editor needs no entry in the installed
    // map list. Preserve its order and leave the stock map selection unchanged.
    const auto inspect = [&](const std::string& file) {
        const auto path = findGameFile(maps, file);
        auto info = formats::inspectMap(path, false);
        // A mod can add an ordinary-sized map without replacing MultiplayerMaps.ini.
        if (info.complete && (game::mapClassOf(info.width, info.height) != game::MapClass::Original ||
                              formats::userMods()->fromMod(path)))
            info = formats::inspectMap(path);
        return info;
    };
    for (auto& m : c.skirmish) {
        m.info = inspect(m.file);
        if (m.info.starts >= 2) m.maxPlayers = std::min(m.maxPlayers, m.info.starts);
        mapFiles.erase(lower(m.file));
    }
    for (const auto& [lname, file] : mapFiles) {
        if (!lname.ends_with(".map")) continue;
        const auto info = inspect(file);
        if (info.starts < 2) continue;
        SkirmishMap m;
        m.file = file;
        m.name = m.stem = std::filesystem::path(file).stem().string();
        m.maxPlayers = info.starts;
        m.info = info;
        c.skirmish.push_back(std::move(m));
    }
    SDL_Log("Catalog: %zu/%zu/%zu campaign missions, %zu custom missions, %zu community campaigns, %zu skirmish maps",
            c.campaign[0].size(), c.campaign[1].size(), c.campaign[2].size(), c.custom.size(), c.community.size(),
            c.skirmish.size());
    return c;
}

std::vector<UserMap> loadUserMaps(const std::string& userMapsDir, const std::string& dataDir) {
    std::vector<UserMap> out;
    for (const editor::PackageInfo& p : editor::listPackages(userMapsDir)) {
        // Do not let an incomplete package or a manually renamed directory
        // claim a name already resolved by the installed game.
        if (!p.playable || p.tileset.empty() || !formats::isSafeFileName(p.stem + ".MAP") ||
            !formats::findDataMap(dataDir, p.stem + ".MAP").empty())
            continue;
        UserMap m;
        m.stem = p.stem;
        m.name = p.name;
        m.author = p.author;
        m.description = p.description;
        m.dir = p.dir;
        m.width = p.width;
        m.height = p.height;
        m.players = p.players;
        m.mission = p.mission;
        m.starts = p.starts;
        m.mapPath = p.mapFile;
        m.tileset = p.tileset;
        try {
            const auto dir = std::filesystem::path(p.mapFile).parent_path().string();
            const auto suffix = campaignTextSuffix();
            const auto ini = formats::findFileNoCase(dir, p.stem + ".ini");
            const auto mi = formats::loadMissionIni(ini, suffix);
            if (!mi.name.empty()) m.name = formats::lang::sourceToUtf8(mi.name, mi.codepage);
            if (!mi.author.empty()) m.author = formats::lang::sourceToUtf8(mi.author, mi.codepage);
            if (m.mission) {
                m.description = formats::missionBriefingUtf8(mi);
                m.side = std::max(mi.sideId, 0) & 7;
                const auto mis = formats::loadMis(formats::findFileNoCase(dir, "_" + p.stem + ".MIS"));
                m.house = mis.houseId[std::size_t(m.side)];
            } else if (!suffix.empty()) {
                const auto local = formats::localizedIniPath(ini, suffix);
                if (!local.empty()) {
                    auto bytes = formats::readFile(local);
                    const formats::IniDoc doc(std::string(bytes.begin(), bytes.end()));
                    m.description = doc.get("OpenD2K", "Description", m.description);
                }
            }
        } catch (const std::exception&) {
            continue;
        }
        try {
            const auto info = formats::inspectMap(p.mapFile, false);
            if (!info.complete || std::max(info.width, info.height) > game::kFlatMapMax) continue;
            const auto bytes = formats::readFile(p.mapFile);
            const editor::CopyCheck c = editor::checkAgainstOriginals(formats::parseMap(bytes), dataDir);
            // The lobby hashes the same raw bytes, including any map trailer.
            m.checkedMapHash = formats::contentHashBytes(bytes.data(), bytes.size());
            if (formats::isOriginalGameFileName(m.stem + ".MAP")) m.shareable = false;
            if (c.refused) {
                m.shareable = false;
                m.shareNote = render::trf(editor::nearCopyMessagePattern(), c.changedPercent, c.neededPercent);
            }
        } catch (...) {
            m.shareable = false;
        }
        out.push_back(std::move(m));
    }
    return out;
}

GameStart userMapStart(const UserMap& m) {
    GameStart s;
    s.map = m.stem + ".MAP";
    s.contentOverlay = m.dir;
    s.skirmish = !m.mission;
    s.title = m.name;
    if (m.mission) s.briefing = m.description;
    return s;
}

}  // namespace d2k::platform
