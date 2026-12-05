#include "platform/saves.hpp"

#include "platform/safe_fs.hpp"
#include "platform/settings.hpp"
#include "render/ui_text.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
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
        error = "cannot open " + path + (why.empty() ? "" : " (" + why + ")");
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
// calls on Windows). A failure leaves the old save as it was and reports "Could not save to <path>: <reason>".
bool writeSaveSlot(int slot, const std::vector<std::uint8_t>& bytes, std::string& error) {
    const std::string path = slotPath(slot);
    if (path.empty()) {
        error = "no folder for save games";
        return false;
    }
    std::string why;
    if (safefs::writeFileVerified(safefs::u8(path), bytes, why)) return true;
    error = "Could not save to " + path + ": " + why;
    SDL_Log("%s", error.c_str());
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
    return n + (s.meta.name.empty() ? s.meta.map : s.meta.name);
}

std::string slotDetail(const SaveSlot& s) {
    if (!s.used) return {};
    if (!s.valid) return s.error;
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
    static const char* const kHouse[3] = {"Atreides", "Harkonnen", "Ordos"};
    game::SaveMeta m;
    m.kind = game::SaveKind::CampaignMap;
    m.campaignHouse = house;
    m.missionNumber = missionNumber;
    m.difficulty = difficulty;
    m.playerHouse = house;
    m.playerSide = house;
    m.name = name.empty() ? std::string(kHouse[house < 0 || house > 2 ? 0 : house]) + " - territory map " +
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
    g.sk.playerHouse = m.playerHouse;
    g.sk.aiPlayers = m.aiPlayers;
    g.sk.techLevel = m.techLevel;
    g.sk.startingCredits = m.startingCredits;
    g.sk.unitCount = m.unitCount;
    g.sk.worms = m.worms;
    g.sk.difficulty = m.difficulty;
    g.title = m.name;
    g.campaignHouse = m.campaignHouse;
    g.missionIndex = m.missionIndex;
    g.playAsSide = m.playAsSide;
    g.movement = m.modernMovement ? 1 : 0;
    g.starportRetryRule = m.starportRetry ? 1 : 0;
    g.buildTopRowRule = m.buildTopRow ? 1 : 0;
    g.modernAiRule = m.modernAi ? 1 : 0;
    return g;
}

game::SaveMeta saveMetaOf(const GameStart& start, int playerSide) {
    game::SaveMeta m;
    m.name = start.title.empty() ? start.map : start.title;
    m.map = start.map;
    m.tileset = start.tileset;
    m.skirmish = start.skirmish;
    m.playerHouse = start.sk.playerHouse;
    m.aiPlayers = start.sk.aiPlayers;
    m.techLevel = start.sk.techLevel;
    m.startingCredits = start.sk.startingCredits;
    m.unitCount = start.sk.unitCount;
    m.worms = start.sk.worms;
    m.difficulty = start.sk.difficulty;
    m.campaignHouse = start.campaignHouse;
    m.missionIndex = start.missionIndex;
    m.playerSide = playerSide;
    m.playAsSide = start.playAsSide;
    m.modernMovement = start.modernMovement();
    m.starportRetry = start.starportRetry();
    m.buildTopRow = start.buildTopRow();
    m.modernAi = start.modernAi();
    return m;
}

}  // namespace d2k::platform
