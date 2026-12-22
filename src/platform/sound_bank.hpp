#pragma once
// Resolves the game's sample ids/names to decoded clips: UI_DATA/samples.uib maps
// sample index -> (name, file); files live in GAMESFX/SOUND.RS (*.wav) or as
// GAMESFX[Eng]/*.AUD. The speech language (platform/language.hpp) puts its own folder (GAMESFXFre,
// the Russian translation's GAMESFX) or the Russian PS1 disc's speech banks first. Clips are
// decoded lazily and cached; startPrefetch() decodes every sample of the table on a worker thread
// (a PS1 speech bank is a few MB read from the disc image - from an SD card that took 50-150 ms on
// the main thread the first time a unit answered an order, and froze the game and its cursor).

#include "formats/aud.hpp"
#include "formats/mod_layer.hpp"
#include "formats/ps1_sound.hpp"
#include "formats/soundrs.hpp"
#include "formats/uib.hpp"
#include "game/sound_system.hpp"

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace d2k::platform {

class SoundBank {
public:
    explicit SoundBank(const std::string& dataDir);
    ~SoundBank();
    SoundBank(const SoundBank&) = delete;
    SoundBank& operator=(const SoundBank&) = delete;
    // Decodes every sample of the current table (and overlay) in the background (~0.3-0.5 s, under
    // 20 MB of PCM). byId / byName meanwhile still work (a clip the worker has not reached yet is
    // decoded at once, as before).
    void startPrefetch();
    const formats::AudClip* byId(int id);
    const formats::AudClip* byName(const std::string& sampleName);  // e.g. "S_MANDYING1"
    // Where the sample's clip comes from (file path, "SOUND.RS", "ps1:<bank>#<slot>"; "" = missing).
    std::string sourceOf(const std::string& sampleName);
    int idOf(const std::string& sampleName) const;  // GetSoundTableID 0x48dd90 (-1: unknown)
    const std::string& nameOf(int id) const;
    // Community missions: a mods folder's data/ (GAMESFX*, UI_DATA/samples.uib) is searched
    // before the game's while set ("" = none; docs/community-campaigns.md). Clips stay cached
    // per folder, so sounds still playing keep their data.
    bool setOverlay(const std::string& modsData);  // true = changed
    // The Emperor house's announcer (not original; docs/emperor-campaign.md G7): OpenD2K's own generated lines
    // campaigns/emperor/voice/<EVENT>.AUD appended to the sample table as "E_<EVENT>" (after the game's own
    // entries, so their ids stay). PlayMentatSound has no prefix for house 3; the session uses this one.
    // The same folder holds the Emperor unit replies: crew VSEL1-3 / VCONF1-3 (E_VSELn / E_VCONFn) and infantry
    // ISEL1-3 / ICONF1-3 (E_ISELn / E_ICONFn; Session::unitVoice), and the territory announcements MAP1-10.
    // The speech language's campaign subfolder takes priority file by file.
    static constexpr const char* kEmperorPrefix = "E_";
    // When the game data has no stock speech in this language and OpenD2K ships the Emperor voice in it
    // (uk, zh-CN, nl), the Emperor's announcer E_ replaces the Harkonnen advisor (H_) and the
    // Sardaukar answers with the trooper lines E_ISELn / E_ICONFn instead of its own (English) replies.
    bool emperorAnnouncer() const { return emperorAnnouncer_; }

private:
    const formats::AudClip* resolve(const std::string& file);
    const formats::AudClip* resolveLocked(const std::string& file);
    std::string modFile(const std::string& name, std::size_t& priority) const;
    void stopPrefetch();
    void appendHouseVoices(formats::StringTable& table) const;
    std::recursive_mutex mutex_;  // everything below (the worker and the main thread)
    std::thread worker_;
    std::atomic<bool> stop_{false};
    std::string dataDir_;
    std::string voicesDir_;  // the speech language's GAMESFX folder (searched first; "" = none)
    std::unique_ptr<formats::ps1::SpeechBanks> ps1_;  // Русский (PS1): the disc's speech banks
    bool logFiles_ = false;
    bool emperorAnnouncer_ = false;  // D2K_SOUND_LOG: log which file each sample comes from
    formats::StringTable samples_;
    formats::StringTable baseSamples_;
    std::optional<formats::SoundArchive> archive_;
    std::shared_ptr<const formats::ModLayer> mods_;
    std::optional<formats::SoundArchive> modArchive_;
    std::size_t modArchivePriority_ = 0;
    std::string overlay_;
    std::vector<std::pair<std::string, std::string>> houseVoiceFiles_;  // ("E_EVENT", "*" + path)
    std::optional<formats::SoundArchive> overlayArchive_;
    std::map<std::string, std::optional<formats::AudClip>> cache_;
    std::map<std::string, std::string> sources_;  // cache key -> source (sourceOf, D2K_SOUND_LOG)
};

class Audio;

// game::SoundSystem's channels on the SDL device (sample ids resolved through the bank).
// D2K_SOUND_LOG=1 in the environment logs every started sample.
class ChannelOutput : public game::SoundOutput {
public:
    ChannelOutput(Audio* audio, SoundBank* bank);
    bool busy(int channel) const override;
    int sample(int channel) const override;
    int volume(int channel) const override;
    void start(int channel, int sample, int pan, int volume) override;
    bool ok() const { return audio_ && bank_; }
    SoundBank* bank() const { return bank_; }

private:
    Audio* audio_;
    SoundBank* bank_;
    bool log_ = false;
};

}  // namespace d2k::platform
