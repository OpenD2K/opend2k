#include "platform/saves.hpp"
#include "formats/mod_layer.hpp"

#include "platform/community_menu.hpp"
#include "platform/safe_fs.hpp"
#include "platform/settings.hpp"
#include "render/ui_text.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string_view>
#include <system_error>

#if defined(_WIN32)
#include <io.h>
#include <process.h>
#else
#include <unistd.h>
#endif

namespace d2k::platform {

namespace {
std::string gOverride;
}

SaveModNotice saveModNotice(const game::SaveMeta& meta) {
    const auto current = formats::userMods();
    const auto change = formats::compareMods(meta.mods, current->stamps());
    if (change == formats::ModChange::None) return {};
    const bool blocked = change == formats::ModChange::Rules;
    std::string list;
    for (const auto& m : meta.mods) {
        if (m.kind != (blocked ? formats::ModKind::Rules : formats::ModKind::Content)) continue;
        if (!list.empty()) list += ", ";
        list += uiUtf8(m.folder);
        if (!m.version.empty()) list += " " + uiUtf8(m.version);
        if (list.size() > 200) {
            std::size_t n = 200;
            while (n && (list[n] & 0xc0) == 0x80) --n;
            list.resize(n);
            list += "...";
            break;
        }
    }
    if (blocked) {
        if (list.empty()) return {true, render::tr("This save used no rules mods. Disable them in Options > Mods to load it.")};
        return {true, render::trf("This save used %s. Match the rules mods, versions and order in Options > Mods.", list.c_str())};
    }
    if (list.empty()) return {false, render::tr("This save used no content mods. Some maps or missions may differ.")};
    return {false, render::trf("This save used %s. Some maps or missions may differ.", list.c_str())};
}

void setSavesDirOverride(const std::string& dir) { gOverride = dir; }

std::string savesDir() {
    if (!gOverride.empty()) return gOverride;
    const std::string settings = Settings::path();
    if (settings.empty()) return {};
    return (std::filesystem::path(settings).parent_path() / "saves").string();
}

std::string slotPath(int slot) {
    const std::string dir = savesDir();
    if (dir.empty()) return {};
    char name[32];
    if (isAutoSaveSlot(slot)) std::snprintf(name, sizeof name, "AUTOSAVE%d.SAV", slot - kSaveSlots + 1);
    else std::snprintf(name, sizeof name, "SAVE%d.SAV", slot);
    return (std::filesystem::path(dir) / name).string();
}

std::vector<std::uint8_t> readSaveSlot(int slot, std::string& error) {
    const std::string path = slotPath(slot);
    std::vector<std::uint8_t> bytes;
    std::string why;
    if (!safefs::readAll(safefs::u8(path), bytes, &why)) {
        error = why.empty() ? "cannot open " + path : why;
        return {};
    }
    if (bytes.empty()) error = path + " is empty";
    return bytes;
}

std::vector<SaveSlot> listSaveSlots(bool withAutoSaves) {
    const int n = kSaveSlots + (withAutoSaves ? kAutoSaveSlots : 0);
    std::vector<SaveSlot> out(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        SaveSlot& s = out[i];
        s.index = i;
        const std::string path = slotPath(i);
        if (path.empty() || !safefs::exists(safefs::u8(path))) continue;
        s.used = true;
        std::string err;
        const auto bytes = readSaveSlot(i, err);
        if (bytes.empty()) {
            s.error = err;
            continue;
        }
        try {
            s.meta = game::readSaveMeta(bytes);
            s.valid = true;
        } catch (const std::exception& e) {
            s.error = e.what();
        }
    }
    return out;
}

// Atomic and verified (2026-11-25: the owner once found a 122-byte SAVE3.SAV, the first bytes of a
// battle save; 2026-11-28: a Windows 7 player could not save at all): the bytes go to a temporary file of this
// process, flushed to the disk with every error checked, READ BACK and compared, moved over the slot, and the slot
// is read back and compared again (platform/safe_fs.hpp: it judges the result, not only error codes, and uses Win32
// calls on Windows). A failure keeps the old save and places the reason first in the UI message.
bool writeSaveSlot(int slot, const std::vector<std::uint8_t>& bytes, std::string& error) {
    const std::string path = slotPath(slot);
    if (path.empty()) {
        error = render::tr("no folder for save games");
        return false;
    }
    std::string why;
    if (safefs::writeFileVerified(safefs::u8(path), bytes, why)) return true;
    SDL_Log("Could not save to %s: %s", path.c_str(), why.c_str());
    error = render::trf("%s (save file: %s)", saveErrorText(why).c_str(), uiUtf8(path).c_str());
    return false;
}

bool deleteSaveSlot(int slot, std::string& error) {
    const std::string path = slotPath(slot);
    if (path.empty()) {
        error = "no saves folder";
        return false;
    }
    std::error_code ec;
    std::filesystem::remove(safefs::u8(path), ec);
    if (safefs::exists(safefs::u8(path))) {  // judged by the result
        error = "cannot remove " + path + (ec ? ": " + ec.message() : std::string());
        return false;
    }
    return true;
}

int nextAutoSaveSlot() {
    const std::vector<SaveSlot> all = listSaveSlots(true);
    int best = kSaveSlots;
    std::int64_t oldest = INT64_MAX;
    for (int i = kSaveSlots; i < kSaveSlots + kAutoSaveSlots; ++i) {
        const SaveSlot& s = all[static_cast<std::size_t>(i)];
        if (!s.used || !s.valid) return i;
        if (s.meta.savedAt < oldest) {
            oldest = s.meta.savedAt;
            best = i;
        }
    }
    return best;
}

std::string slotTitle(const SaveSlot& s, bool translated) {
    const std::string n = isAutoSaveSlot(s.index)
                              ? std::string(translated ? render::tr("Autosave") : "Autosave") + " " +
                                    std::to_string(s.index - kSaveSlots + 1) + ". "
                              : std::to_string(s.index + 1) + ". ";
    if (!s.used) return n + (translated ? render::tr("(empty)") : "(empty)");
    if (!s.valid) return n + (translated ? render::tr("(unreadable save)") : "(unreadable save)");
    const auto& name = s.meta.name.empty() ? s.meta.map : s.meta.name;
    return n + (translated ? uiUtf8(name) : name);
}

std::string saveErrorText(const std::string& error) {
    if (error == game::kTestBuildSaveText) return render::tr(game::kTestBuildSaveText);
    constexpr std::string_view prefix = "unsupported save game version ";
    constexpr std::string_view separator = " (expected ";
    if (error.starts_with(prefix) && error.ends_with(')')) {
        const auto split = error.find(separator, prefix.size());
        if (split != std::string::npos) {
            const auto version = error.substr(prefix.size(), split - prefix.size());
            const auto expected = error.substr(split + separator.size(), error.size() - split - separator.size() - 1);
            return render::trf("unsupported save game version %s (expected %s)", version.c_str(), expected.c_str());
        }
    }
    constexpr std::string_view openPrefix = "cannot open ", readPrefix = "read error in ";
    if (error.starts_with(openPrefix))
        return render::trf("cannot open %s", uiUtf8(error.substr(openPrefix.size())).c_str());
    if (error.starts_with(readPrefix))
        return render::trf("read error in %s", uiUtf8(error.substr(readPrefix.size())).c_str());
    constexpr std::string_view createFolder = "cannot create the folder ", createFile = "cannot create ", replace = "cannot replace ";
    if (error.starts_with(createFolder))
        return render::trf("cannot create the folder %s", uiUtf8(error.substr(createFolder.size())).c_str());
    if (error.starts_with(createFile))
        return render::trf("cannot create %s", uiUtf8(error.substr(createFile.size())).c_str());
    if (error.starts_with(replace))
        return render::trf("cannot replace %s", uiUtf8(error.substr(replace.size())).c_str());
    constexpr std::string_view mapPrefix = "map ", missingSuffix = " not found";
    if (error.starts_with(mapPrefix) && error.ends_with(missingSuffix) && error.size() > mapPrefix.size() + missingSuffix.size()) {
        const auto map = error.substr(mapPrefix.size(), error.size() - mapPrefix.size() - missingSuffix.size());
        return render::trf("map %s not found", uiUtf8(map).c_str());
    }
    constexpr std::string_view emptySuffix = " is empty";
    if (error.ends_with(emptySuffix))
        return render::trf("%s is empty", uiUtf8(error.substr(0, error.size() - emptySuffix.size())).c_str());
    const char* text = render::tr(error.c_str());
    return text == error.c_str() ? uiUtf8(error) : text;
}

std::string slotDetail(const SaveSlot& s) {
    if (!s.used) return {};
    if (!s.valid) return saveErrorText(s.error);
    const std::time_t t = static_cast<std::time_t>(s.meta.savedAt);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", &tm);
    return buf;
}

bool isCampaignMapSave(const SaveSlot& s) { return s.valid && s.meta.kind == game::SaveKind::CampaignMap; }

std::string slotKindLabel(const SaveSlot& s, bool translated) {
    if (!s.valid) return {};
    const char* k = isCampaignMapSave(s) ? "Campaign map" : "Battle";
    return translated ? render::tr(k) : std::string(k);
}

game::SaveMeta campaignSaveMeta(int house, int missionNumber, int difficulty, const std::string& name) {
    static const char* const kHouse[4] = {"Atreides", "Harkonnen", "Ordos", "Emperor"};
    game::SaveMeta m;
    m.mods = formats::userMods()->stamps();
    m.kind = game::SaveKind::CampaignMap;
    m.campaignHouse = house;
    m.missionNumber = missionNumber;
    m.difficulty = difficulty;
    m.playerHouse = house;
    m.playerSide = house;
    m.name = name.empty() ? std::string(kHouse[house < 0 || house > 3 ? 0 : house]) + " - territory map " +
                                std::to_string(missionNumber)
                          : name;
    m.savedAt = static_cast<std::int64_t>(std::time(nullptr));
    return m;
}

GameStart gameStartOf(const game::SaveMeta& m) {
    GameStart g;
    g.map = m.map;
    g.tileset = m.tileset;
    g.skirmish = m.skirmish;
    g.savedImperialOpponent = m.imperialOpponent;
    g.sk.playerHouse = m.playerHouse;
    g.sk.aiPlayers = m.aiPlayers;
    g.sk.techLevel = m.techLevel;
    g.sk.startingCredits = m.startingCredits;
    g.sk.unitCount = m.unitCount;
    g.readyBasesRule = m.skirmish ? m.readyBases : 0;
    g.sk.worms = m.worms;
    g.sk.difficulty = m.difficulty;
    g.title = m.name;
    g.campaignHouse = m.campaignHouse;
    g.missionIndex = m.missionIndex;
    g.playAsSide = m.playAsSide;
    g.yourHouse = m.yourHouse;
    g.movement = m.modernMovement ? 1 : 0;
    g.infantryTurnsRule = m.infantryTurns ? 1 : 0;
    g.factoryQueuesRule = m.factoryQueues ? 1 : 0;
    g.veterancyRule = m.veterancy ? 1 : 0;
    g.starportRetryRule = m.starportRetry ? 1 : 0;
    g.buildTopRowRule = m.buildTopRow ? 1 : 0;
    g.modernAiRule = m.modernAi ? 1 : 0;
    g.wallRepairRule = m.wallRepair ? 1 : 0;
    g.starportLimitRule = m.starportOrderLimit;
    g.lastEnemiesRule = m.ignoreLastHarvesters ? 1 : 0;
    g.thumperRule = m.wormsEatThumpers ? 1 : 0;
    g.freeHarvesterRule = m.freeHarvester ? 1 : 0;
    g.decayRule = m.noBuildingDecay ? 1 : 0;
    g.fireMoveRule = m.fireOnTheMove ? 1 : 0;
    g.buildSpeedRule = m.buildSpeed;
    g.mpUnitsRule = m.noMpOnlyUnits ? 1 : 0;
    g.idleHarvestersRule = m.idleHarvesters ? 1 : 0;
    g.sharedStartsRule = m.sharedStarts ? 1 : 0;
    g.cdRules106Rule = m.cdRules106 ? 1 : 0;
    return g;
}

game::SaveMeta saveMetaOf(const GameStart& start, int playerSide) {
    game::SaveMeta m;
    m.mods = formats::userMods()->stamps();
    m.name = start.title.empty() ? start.map : start.title;
    m.map = start.map;
    m.tileset = start.tileset;
    m.skirmish = start.skirmish;
    m.playerHouse = start.sk.playerHouse;
    m.aiPlayers = start.sk.aiPlayers;
    m.techLevel = start.sk.techLevel;
    m.startingCredits = start.sk.startingCredits;
    m.unitCount = start.sk.unitCount;
    m.readyBases = start.skirmish ? start.readyBasesRule : 0;
    m.worms = start.sk.worms;
    m.difficulty = start.sk.difficulty;
    m.campaignHouse = start.campaignHouse;
    m.missionIndex = start.missionIndex;
    m.playerSide = playerSide;
    m.playAsSide = start.playAsSide;
    m.yourHouse = start.yourHouse;
    m.modernMovement = start.modernMovement();
    m.infantryTurns = start.infantryTurns();
    m.factoryQueues = start.factoryQueues();
    m.veterancy = start.veterancy();
    m.starportRetry = start.starportRetry();
    m.buildTopRow = start.buildTopRow();
    m.modernAi = start.modernAi();
    m.wallRepair = start.wallRepair();
    m.starportOrderLimit = start.starportLimit();
    m.ignoreLastHarvesters = start.ignoreLastHarvesters();
    m.wormsEatThumpers = start.wormsEatThumpers();
    m.freeHarvester = start.freeHarvester();
    m.noBuildingDecay = start.noBuildingDecay();
    m.fireOnTheMove = start.fireOnTheMove();
    m.buildSpeed = start.buildSpeed();
    m.noMpOnlyUnits = start.noMpOnlyUnits();
    m.idleHarvesters = start.idleHarvesters();
    m.sharedStarts = start.sharedStarts();
    m.cdRules106 = start.cdRules106Rule == 1;
    return m;
}

}  // namespace d2k::platform
