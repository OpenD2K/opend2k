#include "formats/mission_ini.hpp"
#include "formats/utf8_bom.hpp"

#include "formats/io.hpp"
#include "formats/mod_layer.hpp"
#include "formats/content_transfer.hpp"
#include "formats/language.hpp"

#include <cctype>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <string_view>

namespace d2k::formats {

namespace {

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

// A sub folder / file of `dir` by name, ignoring case; "" if missing.
std::string child(const std::string& dir, const std::string& name) {
    if (dir.empty() || name.empty()) return {};
    return isSafeFileName(name) ? findGameFile(dir, name) : std::string();
}

}  // namespace

IniFile parseIni(const std::string& text) {
    if (text.compare(0, kUtf8Bom.size(), kUtf8Bom) == 0) return parseIni(text.substr(kUtf8Bom.size()));  // utf8_bom.hpp
    IniFile out;
    std::string cur;
    std::size_t i = 0;
    while (i <= text.size()) {
        std::size_t e = text.find('\n', i);
        if (e == std::string::npos) e = text.size();
        std::string l = trim(text.substr(i, e - i));
        i = e + 1;
        if (l.empty() || l[0] == ';' || l[0] == '#') continue;
        if (l.front() == '[' && l.back() == ']') {
            cur = lower(trim(l.substr(1, l.size() - 2)));
            out[cur];
            continue;
        }
        const auto eq = l.find('=');
        if (eq == std::string::npos) continue;
        out[cur].push_back({trim(l.substr(0, eq)), trim(l.substr(eq + 1))});
    }
    return out;
}

IniFile readIni(const std::string& path) {
    if (path.empty()) return {};
    try {
        const auto bytes = readFile(path);
        return parseIni(std::string(bytes.begin(), bytes.end()));
    } catch (const std::exception&) {
        return {};
    }
}

const IniSection* iniSection(const IniFile& ini, const std::string& section) {
    auto it = ini.find(lower(section));
    return it == ini.end() ? nullptr : &it->second;
}

std::string iniGet(const IniFile& ini, const std::string& section, const std::string& key, const std::string& def) {
    if (const IniSection* s = iniSection(ini, section)) {
        const std::string k = lower(key);
        for (const auto& [kk, v] : *s)
            if (lower(kk) == k) return v;  // first one wins (GetPrivateProfileString)
    }
    return def;
}

MissionIni parseMissionIni(const IniFile& ini) {
    MissionIni m;
    m.present = true;
    m.name = iniGet(ini, "Basic", "Name");
    m.author = iniGet(ini, "Basic", "Author");
    m.music = iniGet(ini, "Basic", "Music");
    if (const std::string s = iniGet(ini, "Basic", "SideId"); !s.empty()) m.sideId = std::atoi(s.c_str());
    m.missionNumber = std::atoi(iniGet(ini, "Basic", "MissionNumber").c_str());
    m.textUib = iniGet(ini, "Basic", "TextUib");
    m.textUibBriefingKey = iniGet(ini, "Basic", "TextUibBriefingKey");
    m.briefing = iniGet(ini, "Basic", "Briefing");
    m.coopBriefing = iniGet(ini, "Basic", "CoopBriefing");
    m.baseMap = iniGet(ini, "Basic", "BaseMap");
    m.campaignFolder = iniGet(ini, "Data", "CampaignFolder");
    m.modsFolder = iniGet(ini, "Data", "ModsFolder");
    m.coloursFile = iniGet(ini, "Data", "ColoursFile");
    m.playersFile = iniGet(ini, "Data", "PlayersFile");
    m.intelId = iniGet(ini, "Data", "IntelId");
    if (const IniSection* s = iniSection(ini, "Vars")) m.vars = *s;
    if (const IniSection* s = iniSection(ini, "Text")) {
        for (const auto& [k, v] : *s) {
            if (k.empty() || !std::isdigit(static_cast<unsigned char>(k[0]))) continue;
            m.text.emplace(std::atoi(k.c_str()), v);  // first one wins
        }
    }
    if (const IniSection* s = iniSection(ini, "Sides")) {
        for (const auto& [k, v] : *s) {
            const int i = k.size() == 1 && std::isdigit(static_cast<unsigned char>(k[0])) ? k[0] - '0' : -1;
            if (i >= 0 && i < 8 && m.sides[std::size_t(i)].empty()) m.sides[std::size_t(i)] = v;
        }
    }
    // The code page of the text values (keys and numbers are ASCII and would outweigh them).
    std::string all = m.name + ' ' + m.author + ' ' + m.briefing;
    for (const auto& [k, v] : m.text) all += ' ' + v;
    for (const auto& v : m.sides) all += ' ' + v;
    m.codepage = lang::detectCodepage(all);
    return m;
}

MissionIni loadMissionIni(const std::string& path) {
    if (path.empty()) return {};
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return {};
    return parseMissionIni(readIni(path));
}

namespace {
constexpr const char* kLocalizedSuffixes[] = {"fr", "de", "es", "ru", "uk", "zh-cn", "nl"};

// Every value of the file as UTF-8 (the file's own code page: UTF-8 or Latin / Cyrillic).
IniFile ini8(const IniFile& in) {
    std::string all;
    for (const auto& [name, sec] : in)
        for (const auto& [k, v] : sec) all += v + ' ';
    const int cp = lang::detectCodepage(all);
    IniFile out;
    for (const auto& [name, sec] : in) {
        IniSection& o = out[name];
        for (const auto& [k, v] : sec) o.emplace_back(k, lang::sourceToUtf8(v, cp));
    }
    return out;
}
}  // namespace

IniFile mergeLocalizedIni(const IniFile& baseIn, const IniFile& overlayIn) {
    IniFile base = ini8(baseIn);
    const IniFile overlay = ini8(overlayIn);
    for (const char* name : {"basic", "text"}) {
        const auto it = overlay.find(name);
        if (it == overlay.end()) continue;
        IniSection& dst = base[name];
        for (const auto& [k, v] : it->second) {
            if (v.empty()) continue;
            const auto key = lower(k);
            if (std::string_view(name) == "basic" && key != "name" && key != "briefing" && key != "coopbriefing") continue;
            bool done = false;
            for (auto& [bk, bv] : dst)
                if (lower(bk) == key) {
                    bv = v;
                    done = true;
                    break;
                }
            if (!done) dst.emplace_back(k, v);
        }
    }
    return base;
}

std::string localizedIniPath(const std::string& path, const std::string& suffix) {
    if (path.empty() || suffix.empty()) return {};
    const std::filesystem::path p(path);
    return findGameFile(p.parent_path().string(), p.stem().string() + "." + suffix + ".ini");
}

bool isLocalizedIniName(const std::string& fileName) {
    const std::string n = lower(fileName);
    if (!n.ends_with(".ini")) return false;
    for (const char* s : kLocalizedSuffixes)
        if (n.ends_with(std::string(".") + s + ".ini")) return true;
    return false;
}

MissionIni loadMissionIni(const std::string& path, const std::string& suffix) {
    if (path.empty()) return {};
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return {};
    const std::string loc = localizedIniPath(path, suffix);
    if (loc.empty()) return parseMissionIni(readIni(path));
    return parseMissionIni(mergeLocalizedIni(readIni(path), readIni(loc)));
}

std::string missionBriefingText(const std::string& raw) {
    std::string out = raw;
    for (auto& c : out)
        if (c == '_') c = '\n';
    while (!out.empty() && (out.front() == '\n' || out.front() == ' ')) out.erase(out.begin());
    return out;
}

std::string missionBriefingUtf8(const MissionIni& mission) {
    const auto text = missionBriefingText(lang::expandUibBreaks(mission.briefing, mission.codepage));
    return lang::sourceToUtf8(text, mission.codepage);
}

std::string missionCoopBriefingUtf8(const MissionIni& mission) {
    if (mission.coopBriefing.empty()) return {};
    const auto text = missionBriefingText(lang::expandUibBreaks(mission.coopBriefing, mission.codepage));
    return lang::sourceToUtf8(text, mission.codepage);
}

std::string customCampaignDir(const std::string& dataDir, const std::string& campaignFolder) {
    if (dataDir.empty() || !isSafeFileName(campaignFolder)) return {};
    std::filesystem::path d(dataDir);
    if (!d.has_filename()) d = d.parent_path();  // "…/data/"
    const std::string root = d.parent_path().string();
    // Keep an installed mission's folder as the anchor. A user mod may supplement it.
    if (auto p = child(child(root, "CustomCampaignData"), campaignFolder); !p.empty()) return p;
    const auto layer = userMods();
    return layer->appliesTo(dataDir) ? layer->folder("CustomCampaignData/" + campaignFolder) : std::string();
}

std::string missionModsDataDir(const std::string& dataDir, const MissionIni& ini) {
    if (!isSafeFileName(ini.modsFolder)) return {};
    return child(child(customCampaignDir(dataDir, ini.campaignFolder), ini.modsFolder), "data");
}

std::string findOverlayFile(const std::string& modsData, const std::string& dataDir, const std::string& sub,
                            const std::string& name) {
    if (const auto layer = userMods(); layer->appliesTo(dataDir)) {
        if (!isSafeFileName(name) || (!sub.empty() && !isSafeRelativePath(sub))) return {};
        return layer->resolve("data/" + (sub.empty() ? sub : sub + "/") + name, modsData);
    }
    auto look = [&](const std::string& root) -> std::string {
        if (root.empty()) return {};
        const std::string dir = sub.empty() ? root : child(root, sub);
        return dir.empty() || !isSafeFileName(name) ? std::string() : findGameFile(dir, name);
    };
    if (std::string p = look(modsData); !p.empty()) return p;
    return look(dataDir);
}

std::array<std::string, 8> loadPlayersFile(const std::string& path) {
    std::array<std::string, 8> names{};
    const IniFile ini = readIni(path);
    std::string all;
    for (int i = 0; i < 8; ++i) {
        names[std::size_t(i)] = iniGet(ini, "Player" + std::to_string(i), "name");
        all += names[std::size_t(i)] + ' ';
    }
    const int cp = lang::detectCodepage(all);
    for (auto& n : names) n = lang::sourceToUtf8(n, cp);
    return names;
}

std::string findDataMap(const std::string& dataDir, const std::string& name) {
    if (dataDir.empty() || name.empty()) return {};
    std::string p = findGameFile(dataSubdir(dataDir, "maps"), name);
    if (p.empty()) p = findGameFile(missionsDir(dataDir), name);
    return p;
}

std::string missionsDir(const std::string& dataDir) {
    std::error_code ec;
    const std::string in = findFileNoCase(dataDir, "Missions");
    if (!in.empty() && std::filesystem::is_directory(in, ec)) return in;
    const std::string parent = std::filesystem::path(dataDir).parent_path().string();
    const std::string beside = parent.empty() ? std::string() : findFileNoCase(parent, "Missions");
    if (!beside.empty() && std::filesystem::is_directory(beside, ec)) return beside;
    return (std::filesystem::path(dataDir) / "Missions").string();
}

int originalCampaignHouse(const std::string& stem) {
    if (stem.size() != 4) return -1;
    const char h = static_cast<char>(std::toupper(static_cast<unsigned char>(stem[0])));
    const int house = h == 'A' ? 0 : h == 'H' ? 1 : h == 'O' ? 2 : -1;
    if (house < 0 || !std::isdigit(static_cast<unsigned char>(stem[1])) || std::toupper(static_cast<unsigned char>(stem[2])) != 'V' ||
        !std::isdigit(static_cast<unsigned char>(stem[3])))
        return -1;
    return house;
}

MissionFiles findBuiltinMission(const std::string& dataDir, const std::vector<std::string>& builtinDirs,
                                const std::string& stem) {
    MissionFiles f;
    if (stem.empty()) return f;
    for (const std::string& dir : builtinDirs) {
        const std::string ini = findGameFile(dir, stem + ".ini");
        if (ini.empty()) continue;
        f.dir = dir;
        f.ini = ini;
        f.mis = findGameFile(dir, stem + ".MIS");
        f.baseMap = iniGet(readIni(ini), "Basic", "BaseMap");
        // "H5V1" or "H5V1.MAP" - never a path: the map always comes from the player's data folder.
        if (lower(f.baseMap).ends_with(".map")) f.baseMap.resize(f.baseMap.size() - 4);
        // A map of our own next to the .ini (authored with tools/mission/map_tool.py) wins.
        f.map = findGameFile(dir, stem + ".MAP");
        f.ownMap = !f.map.empty();
        if (!f.ownMap && f.baseMap.find_first_of("/\\") == std::string::npos) f.map = findDataMap(dataDir, f.baseMap + ".MAP");
        return f;
    }
    return f;
}

}  // namespace d2k::formats
