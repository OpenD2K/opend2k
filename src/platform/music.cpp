#include "platform/music.hpp"

#include "formats/mod_layer.hpp"
#include "platform/mod_audio.hpp"
#include "formats/io.hpp"
#include "platform/audio.hpp"

#include <SDL3/SDL.h>

#include <cctype>
#include <exception>
#include <filesystem>
#include <vector>

namespace d2k::platform {

namespace {
std::string lower(std::string s) {
    for (auto& c : s) c = char(std::tolower((unsigned char)c));
    return s;
}
}  // namespace

MusicPlayer::MusicPlayer(const std::string& dataDir) {
    addTracks(dataDir, false);
    baseFiles_ = files_;
    seed_ = static_cast<std::uint32_t>(SDL_GetTicks() ^ 0x9E3779B9u);
}

void MusicPlayer::addTracks(const std::string& dataDir, bool mission) {
    auto layer = formats::userMods();
    formats::forEachGameEntry(formats::dataSubdir(dataDir, "Music"), [&](const std::filesystem::directory_entry& e) {
        const auto ext = lower(e.path().extension().string());
        if (ext == ".aud" || ((ext == ".wav" || ext == ".ogg") && (mission || layer->fromMod(e.path().string()))))
            files_[lower(e.path().stem().string()) + ".aud"] = e.path().string();
    });
}

void MusicPlayer::setOverlay(const std::string& missionData) {
    if (missionData == overlay_) return;
    overlay_ = missionData;
    files_ = baseFiles_;
    if (!missionData.empty()) addTracks(missionData, true);
}

bool MusicPlayer::trackForHouse(int house, const std::string& file) {
    const std::string f = lower(file);
    if (house == 0 && f == "atregain.aud") return true;
    if (house == 1 && (f == "hark_bat.aud" || f == "risehark.aud")) return true;
    if (house == 2 && f == "entordos.aud") return true;
    static const char* const kCommon[] = {"arakatak.aud", "fightpwr.aud", "fremen.aud",   "landsand.aud",
                                          "robotix.aud",  "spicesct.aud", "undercon.aud", "waitgame.aud",
                                          "soldappr.aud", "plotting.aud", "ambush.aud"};
    for (const char* c : kCommon)
        if (f == c) return true;
    return false;
}

void MusicPlayer::play(const std::string& track, int house) {
    current_ = lower(track);
    house_ = house;
    restart_ = true;
    // "*" = a random track (community patch: mission .ini Music=* / Play Music event, PlayRandomMusic).
    if (current_ == "*") {
        current_.clear();
        current_ = pickRandom();
    }
}

void MusicPlayer::stop() {
    current_.clear();
    restart_ = true;
}

std::string MusicPlayer::next() {
    if (files_.empty()) return {};
    const std::string before = current_;
    const std::string pick = pickRandom();
    if (pick.empty() || pick == before) return {};
    current_ = pick;
    restart_ = true;
    return currentName();
}

std::string MusicPlayer::prettyTrackName(const std::string& stem) {
    std::string s = stem;
    for (auto& c : s)
        if (c == '_') c = ' ';
    bool hasLower = false, hasUpper = false;
    for (const char c : s) {
        hasLower = hasLower || std::islower((unsigned char)c);
        hasUpper = hasUpper || std::isupper((unsigned char)c);
    }
    if (!(hasLower && hasUpper)) {  // ARAKATAK / arakatak -> Arakatak
        for (auto& c : s) c = char(std::tolower((unsigned char)c));
        if (!s.empty()) s[0] = char(std::toupper((unsigned char)s[0]));
    }
    return s;
}

std::string MusicPlayer::currentName() const {
    if (current_.empty()) return {};
    const auto it = files_.find(current_ + ".aud");
    const std::string stem = it == files_.end() ? current_ : std::filesystem::path(it->second).stem().string();
    return prettyTrackName(stem);
}

void MusicPlayer::silenceForMovie(Audio& audio, const char* what) {
    if (!silenced_) SDL_Log("Music: paused for movie %s (was %s)", what, current_.empty() ? "silent" : current_.c_str());
    silenced_ = true;
    stop();
    audio.stopMusic();  // the stream itself: update() is not reached while the movie plays
    restart_ = false;
}

// FUN_00481490: a random file of the house's list whose name does not start with the
// current track's.
std::string MusicPlayer::pickRandom() {
    std::vector<std::string> list;
    for (const auto& [name, path] : files_)
        if (trackForHouse(house_, name)) list.push_back(name);
    if (list.empty()) return current_;
    auto next = [&] {
        seed_ = seed_ * 0x343FD + 0x269EC3;
        return list[((seed_ >> 16) & 0x7fff) % list.size()];
    };
    std::string pick = next();
    for (int guard = 0; list.size() > 1 && pick.rfind(current_, 0) == 0 && guard < 100; ++guard) pick = next();
    return pick.substr(0, pick.size() - 4);
}

void MusicPlayer::update(Audio& audio, float volume) {
    silenced_ = false;
    if (!audio.ok()) return;
    if (volume != volume_) {
        audio.setMusicVolume(volume);
        volume_ = volume;
    }
    if (!restart_ && (current_.empty() || audio.musicPlaying())) return;
    if (!restart_ && house_ >= 0) current_ = pickRandom();  // the track ended (campaign)
    restart_ = false;
    audio.stopMusic();
    if (current_.empty() || files_.empty()) return;
    const auto it = files_.find(current_ + ".aud");
    if (it == files_.end()) {
        SDL_Log("Music: %s.aud not found", current_.c_str());
        current_.clear();
        return;
    }
    try {
        audio.playMusic(loadSoundFile(it->second, true), volume);
        SDL_Log("Music: %s%s", std::filesystem::path(it->second).filename().string().c_str(),
                house_ >= 0 ? " (then random house tracks)" : " (looped)");
    } catch (const std::exception& ex) {
        SDL_Log("Music: %s", ex.what());
        current_.clear();
    }
}

}  // namespace d2k::platform
