// Multiplayer saves and replays on disk (platform/mp_files.hpp).

#include "platform/mp_files.hpp"

#include "formats/io.hpp"
#include "platform/community_menu.hpp"
#include "platform/safe_fs.hpp"
#include "platform/saves.hpp"
#include "platform/settings.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>

#if defined(_WIN32)
#include <io.h>
#include <process.h>
#else
#include <unistd.h>
#endif

namespace d2k::platform {

namespace fs = std::filesystem;

std::string mpSavesDir() {
    const std::string s = savesDir();
    return s.empty() ? std::string() : (fs::path(s) / "mp").string();
}

std::string replaysDir() {
    if (const char* e = std::getenv("D2K_MP_REPLAY_DIR"); e && *e) return e;
    const std::string settings = Settings::path();
    if (settings.empty()) return {};
    return (fs::path(settings).parent_path() / "replays").string();
}

bool writeFileAtomic(const std::string& path, const std::vector<std::uint8_t>& bytes, std::string& error) {
    std::string why;
    if (safefs::writeFileVerified(safefs::u8(path), bytes, why)) return true;
    error = "cannot write " + path + ": " + why;
    return false;
}

namespace {

std::string stemOf(const std::string& map) {
    std::string s = fs::path(map).stem().string();
    for (char& c : s)
        if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
    return s;
}

std::vector<fs::path> filesWith(const std::string& dir, const char* ext) {
    std::vector<fs::path> out;
    if (dir.empty()) return out;
    std::error_code ec;
    formats::forEachDirEntry(dir, [&](const fs::directory_entry& e) {
        if (!e.is_regular_file(ec)) return;
        std::string x = e.path().extension().string();
        for (char& c : x) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (x == ext) out.push_back(e.path());
    });
    return out;
}

}  // namespace

std::string mpSaveFileName(const game::MpStart& resume) {
    char b[96];
    std::snprintf(b, sizeof b, "%s-%08x-t%06u.d2kmp", stemOf(resume.campaign() ? resume.mission : resume.map).c_str(), resume.seed,
                  resume.startTick);
    return b;
}

MpSaveEntry readMpSave(const std::string& path) {
    MpSaveEntry e;
    e.path = path;
    e.file = fs::path(path).filename().string();
    try {
        const auto bytes = formats::readFile(path);
        const game::MpSave s = game::decodeMpSave(bytes);
        e.start = s.start;
        e.meta = game::readSaveMeta(s.file);
        e.contentHash = s.contentHash;
        e.valid = true;
    } catch (const std::exception& x) {
        e.error = x.what();
    }
    return e;
}

std::vector<MpSaveEntry> listMpSaves() {
    std::vector<MpSaveEntry> out;
    for (const fs::path& p : filesWith(mpSavesDir(), ".d2kmp")) out.push_back(readMpSave(p.string()));
    std::sort(out.begin(), out.end(), [](const MpSaveEntry& a, const MpSaveEntry& b) {
        return a.meta.savedAt != b.meta.savedAt ? a.meta.savedAt > b.meta.savedAt : a.file > b.file;
    });
    return out;
}

std::string findMpSave(std::uint64_t contentHash, std::string& modBlock) {
    modBlock.clear();
    if (contentHash == 0) return {};
    for (const MpSaveEntry& e : listMpSaves()) {
        if (!e.valid || e.contentHash != contentHash) continue;
        const auto mods = saveModNotice(e.meta);
        if (mods.blocked) { modBlock = mods.text; continue; }
        modBlock.clear();
        return e.path;
    }
    return {};
}

std::string writeMpSave(const game::MpStart& resume, const std::vector<std::uint8_t>& saveFile, std::string& error) {
    const std::string dir = mpSavesDir();
    if (dir.empty()) {
        error = "no folder for save games";
        return {};
    }
    const std::string path = (fs::path(dir) / mpSaveFileName(resume)).string();
    return writeFileAtomic(path, game::encodeMpSave(resume, saveFile), error) ? path : std::string();
}

bool loadMpSaveWorld(game::World& w, const std::string& path, std::vector<std::uint8_t>& section, std::uint32_t& version, std::string& error,
                     std::string* warning) {
    try {
        if (path.empty()) throw std::runtime_error("this computer does not have the saved game");
        const game::MpSave sv = game::decodeMpSave(formats::readFile(path));
        std::span<const std::uint8_t> sec;
        const game::SaveMeta meta = game::readSaveFile(sv.file, sec);
        const auto mods = saveModNotice(meta);
        if (mods.blocked) { error = mods.text; return false; }
        if (warning && !mods.text.empty()) *warning = mods.text;
        game::loadWorldState(w, sec, meta.version);
        section.assign(sec.begin(), sec.end());
        version = meta.version;
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

game::Replay readReplayFile(const std::string& path) { return game::decodeReplay(formats::readFile(path)); }

std::vector<ReplayEntry> listReplays() {
    std::vector<ReplayEntry> out;
    for (const fs::path& p : filesWith(replaysDir(), ".d2krep")) {
        ReplayEntry e;
        e.path = p.string();
        e.file = p.filename().string();
        try {
            const game::Replay r = readReplayFile(e.path);
            e.title = r.title;
            e.map = r.start.campaign() ? r.start.mission : r.start.map;
            e.savedAt = r.savedAt;
            e.endTick = r.endTick;
            for (const game::MpPlayer& pl : r.start.players)
                if (pl.human) {
                    ++e.players;
                    e.names += (e.names.empty() ? "" : ", ") + uiUtf8(pl.name);
                }
            e.valid = true;
        } catch (const std::exception& x) {
            e.error = x.what();
        }
        out.push_back(std::move(e));
    }
    std::sort(out.begin(), out.end(), [](const ReplayEntry& a, const ReplayEntry& b) {
        return a.savedAt != b.savedAt ? a.savedAt > b.savedAt : a.file > b.file;
    });
    return out;
}

std::string writeReplayFile(const game::Replay& r, std::string& error, const std::string& pathIn) {
    std::string path = pathIn;
    if (path.empty()) {
        const std::string dir = replaysDir();
        if (dir.empty()) {
            error = "no folder for replays";
            return {};
        }
        const std::time_t t = r.savedAt ? static_cast<std::time_t>(r.savedAt) : std::time(nullptr);
        std::tm tm{};
#if defined(_WIN32)
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        char b[96];
        std::snprintf(b, sizeof b, "%04d-%02d-%02d_%02d%02d%02d-%s-p%d.d2krep", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min,
                      tm.tm_sec, stemOf(r.start.campaign() ? r.start.mission : r.start.map).c_str(), r.recordedBy + 1);
        path = (fs::path(dir) / b).string();
    }
    return writeFileAtomic(path, game::encodeReplay(r), error) ? path : std::string();
}

}  // namespace d2k::platform
