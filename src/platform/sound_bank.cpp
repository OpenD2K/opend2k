#include "platform/sound_bank.hpp"

#include "formats/content_transfer.hpp"
#include "formats/io.hpp"
#include "platform/mod_audio.hpp"
#include "platform/audio.hpp"
#include "platform/data_dir.hpp"
#include "platform/language.hpp"

#include <cstdlib>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace d2k::platform {

SoundBank::SoundBank(const std::string& dataDir) : dataDir_(dataDir) {
    using formats::findFileNoCase;
    const char* env = std::getenv("D2K_SOUND_LOG");
    logFiles_ = env && *env && *env != '0';
    try {
        const auto uib = formats::findGameFile(formats::dataSubdir(dataDir, "UI_DATA"), "samples.uib");
        if (!uib.empty()) samples_ = formats::loadUib(uib);
        // The speech language's folder (platform/language.hpp) first: its AUDs and SOUND.RS.
        voicesDir_ = activeLanguage().voicesDir;
        if (const std::string& img = activeLanguage().ps1Speech; !img.empty()) {
            ps1_ = std::make_unique<formats::ps1::SpeechBanks>();
            if (!ps1_->open(img)) SDL_Log("PS1 speech %s: %s", img.c_str(), ps1_->error().c_str());
        }
        auto rs = voicesDir_.empty() ? std::string() : findFileNoCase(voicesDir_, "SOUND.RS");
        if (rs.empty()) rs = findFileNoCase(formats::dataSubdir(dataDir, "GAMESFX"), "SOUND.RS");
        if (!rs.empty()) archive_ = formats::SoundArchive::load(rs);
    } catch (const std::exception& e) {
        SDL_Log("Sound data unavailable: %s", e.what());
    }
    auto layer = formats::userMods();
    if (layer->appliesTo(dataDir_)) {
        mods_ = std::move(layer);
        try {
            const auto rs = modFile("SOUND.RS", modArchivePriority_);
            if (!rs.empty()) modArchive_ = formats::SoundArchive::load(rs);
        } catch (const std::exception& e) {
            SDL_Log("Mod sounds: %s", e.what());
        }
    }
    // The Emperor announcer, unit replies and E_MAP1..10 all use campaigns/emperor/voice/<EVENT>.AUD.
    // A translated file under the selected speech language's subfolder overrides the English event.
    namespace fs = std::filesystem;
    std::error_code ec;
    if (const std::string camp = builtinCampaignsDir(); !camp.empty()) {
        const std::string emp = findFileNoCase(camp, "emperor");
        const std::string dir = emp.empty() ? std::string() : findFileNoCase(emp, "voice");
        std::map<std::string, std::string> files;  // "E_EVENT" -> "*" + path
        auto scan = [&](const std::string& folder) {
            std::size_t count = 0;
            if (folder.empty()) return count;
            formats::forEachDirEntry(folder, [&](const fs::directory_entry& e) {
                std::string ext = e.path().extension().string(), stem = e.path().stem().string();
                for (auto& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
                for (auto& c : stem) c = char(std::toupper(static_cast<unsigned char>(c)));
                if (ext == ".aud" && e.is_regular_file(ec)) {
                    files[kEmperorPrefix + stem] = "*" + e.path().string();
                    ++count;
                }
            });
            return count;
        };
        scan(dir);
        if (!dir.empty()) {
            using L = formats::lang::Id;
            const L v = activeLanguage().sel.voices;
            const char* sub = formats::lang::isRussian(v) ? "ru" : v == L::German ? "de" : v == L::French ? "fr"
                              : v == L::Spanish ? "es" : v == L::Ukrainian ? "uk" : v == L::Dutch ? "nl" : nullptr;
            // (voice/zh-CN exists but is off for 0.0.6: zhouyq, the Chinese translator, asked for the original English
            //  voices until the Mandarin takes are good enough - GitHub #72; Chinese speech plays the English set.)
            if (sub) {
                const std::size_t translated = scan(findFileNoCase(dir, sub));
                // Ukrainian / Chinese / Dutch: the original game has no speech in them, so the Emperor takes this
                // announcer instead of the (English) Harkonnen advisor (Session::mentatPrefix).
                emperorAnnouncer_ = (v == L::Ukrainian || v == L::ChineseSimplified || v == L::Dutch) && translated > 0;
            }
        }
        houseVoiceFiles_.assign(files.begin(), files.end());
    }
    appendHouseVoices(samples_);
    if (!houseVoiceFiles_.empty()) {
        const auto ru = std::count_if(houseVoiceFiles_.begin(), houseVoiceFiles_.end(), [](const auto& f) {
            const std::string parent = std::filesystem::path(f.second.substr(1)).parent_path().filename().string();
            return parent != "voice" && parent != "VOICE";
        });
        SDL_Log("Emperor voice: %zu lines (%d translated)", houseVoiceFiles_.size(), int(ru));
    }
    baseSamples_ = samples_;
}

void SoundBank::appendHouseVoices(formats::StringTable& table) const {
    for (const auto& [name, file] : houseVoiceFiles_) {
        if (table.index.count(name)) continue;  // a mod's own E_ sample wins
        std::string low = name;
        for (auto& c : low) c = char(std::tolower(static_cast<unsigned char>(c)));
        table.index.emplace(name, table.entries.size());
        table.lowerIndex.emplace(low, table.entries.size());
        table.entries.emplace_back(name, file);
    }
}

SoundBank::~SoundBank() { stopPrefetch(); }

void SoundBank::stopPrefetch() {
    if (!worker_.joinable()) return;
    stop_ = true;
    worker_.join();
    stop_ = false;
}

void SoundBank::startPrefetch() {
    stopPrefetch();
    std::vector<std::string> files;
    {
        std::lock_guard lock(mutex_);
        for (const auto& e : samples_.entries) files.push_back(e.second);
    }
    worker_ = std::thread([this, files = std::move(files)] {
        const Uint64 t0 = SDL_GetTicksNS();
        for (const std::string& f : files) {
            if (stop_) return;
            resolve(f);
        }
        SDL_Log("Sounds: %zu samples decoded in the background in %.0f ms", files.size(), double(SDL_GetTicksNS() - t0) / 1e6);
    });
}

bool SoundBank::setOverlay(const std::string& modsData) {
    if (modsData == overlay_) return false;
    stopPrefetch();
    std::lock_guard lock(mutex_);
    overlay_ = modsData;
    samples_ = baseSamples_;
    overlayArchive_.reset();
    if (modsData.empty()) return true;
    using formats::findGameFile;
    try {
        if (const auto ui = findGameFile(modsData, "UI_DATA"); !ui.empty())
            if (const auto uib = findGameFile(ui, "samples.uib"); !uib.empty()) {
                samples_ = formats::loadUib(uib);
                appendHouseVoices(samples_);
            }
        if (const auto sfx = findGameFile(modsData, "GAMESFX"); !sfx.empty())
            if (const auto rs = findGameFile(sfx, "SOUND.RS"); !rs.empty()) overlayArchive_ = formats::SoundArchive::load(rs);
    } catch (const std::exception& e) {
        SDL_Log("Mission sounds %s: %s", modsData.c_str(), e.what());
    }
    return true;
}

const formats::AudClip* SoundBank::resolve(const std::string& file) {
    std::lock_guard lock(mutex_);
    return resolveLocked(file);
}

std::string SoundBank::modFile(const std::string& name, std::size_t& priority) const {
    std::vector<std::string> files;
    const auto voice = std::filesystem::path(voicesDir_).filename().string();
    if (!voice.empty()) files.push_back("data/" + voice + "/" + name);
    files.push_back("data/GAMESFX/" + name);
    files.push_back("data/GAMESFXEng/" + name);
    return mods_->preferred(files, &priority);
}

const formats::AudClip* SoundBank::resolveLocked(const std::string& file) {
    const std::string key = overlay_.empty() ? file : overlay_ + "|" + file;
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second ? &*it->second : nullptr;
    std::optional<formats::AudClip> clip;
    std::string source;
    try {
        if (!file.empty() && file[0] == '*') {
            // OpenD2K's own generated speech (the Emperor voice): a file path, not a game sample file.
            // Only our appended table entries can refer directly to files. A samples.uib cannot.
            if (std::none_of(houseVoiceFiles_.begin(), houseVoiceFiles_.end(),
                             [&](const auto& entry) { return entry.second == file; })) return nullptr;
            clip = formats::loadAud(file.substr(1));
            source = file.substr(1);
        } else if (!formats::isSafeFileName(file)) {
            return nullptr;
        } else if (!overlay_.empty()) {
            if (overlayArchive_ && overlayArchive_->contains(file + ".wav")) {
                clip = overlayArchive_->clip(file + ".wav");
                source = "mods SOUND.RS";
            } else {
                for (const char* dir : {"GAMESFX", "GAMESFXEng"}) {
                    const auto d = formats::findGameFile(overlay_, dir);
                    if (d.empty()) continue;
                    for (const char* ext : {".aud", ".wav", ".ogg"}) {
                        const auto path = formats::findGameFile(d, file + ext);
                        if (!path.empty()) { clip = loadSoundFile(path); source = path; break; }
                    }
                    if (clip) break;
                }
            }
        }
        if (!clip && mods_) {
            // A loose replacement can override an effect packed in SOUND.RS. Respect the top mod
            // even across languages and formats. A broken replacement leaves the stock sound usable.
            std::size_t rank;
            const auto path = modFile(file + ".aud", rank);
            try {
                if (modArchive_ && (path.empty() || modArchivePriority_ < rank) && modArchive_->contains(file + ".wav")) {
                    clip = modArchive_->clip(file + ".wav");
                    source = "user SOUND.RS";
                } else if (!path.empty()) {
                    clip = loadSoundFile(path);
                    source = path;
                }
            } catch (const std::exception& e) {
                SDL_Log("Mod sample %s: %s", file.c_str(), e.what());
            }
        }
        if (!clip && ps1_ && ps1_->isOpen() && (clip = ps1_->clip(file))) {
            // Русский (PS1): the disc's speech for the PC file (formats/ps1_sound.hpp).
            std::string bank;
            int slot = -1;
            formats::ps1::speechSlotFor(file, bank, slot);
            source = "ps1:" + bank + "#" + std::to_string(slot);
        } else if (!clip && archive_ && archive_->contains(file + ".wav")) {
            clip = archive_->clip(file + ".wav");
            source = "SOUND.RS";
        } else if (!clip) {
            // Translation voices first, then the game's own. Some translations ship 1-second silent
            // placeholders (the Stream dub's *_MAP* and *_PRMRY lines): skip those so the original plays.
            auto silent = [](const formats::AudClip& c) {
                for (std::int16_t v : c.samples)
                    if (v > 64 || v < -64) return false;
                return true;
            };
            std::vector<std::string> candidates;
            if (!voicesDir_.empty()) candidates.push_back(formats::findFileNoCase(voicesDir_, file + ".aud"));
            for (const char* dir : {"GAMESFX", "GAMESFXEng"})
                candidates.push_back(formats::findFileNoCase(formats::dataSubdir(dataDir_, dir), file + ".aud"));
            for (const auto& path : candidates) {
                if (path.empty()) continue;
                auto c = formats::loadAud(path);
                if (silent(c) && &path != &candidates.back()) continue;
                clip = std::move(c);
                source = path;
                break;
            }
        }
    } catch (const std::exception& e) {
        SDL_Log("Sound %s: %s", file.c_str(), e.what());
    }
    if (logFiles_) SDL_Log("sound file: %s -> %s", file.c_str(), source.empty() ? "[missing]" : source.c_str());
    sources_[key] = source;
    auto [ins, _] = cache_.emplace(key, std::move(clip));
    return ins->second ? &*ins->second : nullptr;
}

const formats::AudClip* SoundBank::byId(int id) {
    if (id < 0 || id >= static_cast<int>(samples_.entries.size())) return nullptr;
    return resolve(samples_.entries[id].second);
}

const formats::AudClip* SoundBank::byName(const std::string& sampleName) {
    const std::string* file = samples_.find(sampleName);
    return file ? resolve(*file) : nullptr;
}

std::string SoundBank::sourceOf(const std::string& sampleName) {
    std::lock_guard lock(mutex_);
    const std::string* file = samples_.find(sampleName);
    if (!file) return {};
    resolve(*file);
    const std::string key = overlay_.empty() ? *file : overlay_ + "|" + *file;
    auto it = sources_.find(key);
    return it == sources_.end() ? std::string() : it->second;
}

int SoundBank::idOf(const std::string& sampleName) const {
    auto it = samples_.index.find(sampleName);
    return it == samples_.index.end() ? -1 : static_cast<int>(it->second);
}

const std::string& SoundBank::nameOf(int id) const {
    static const std::string none;
    return id >= 0 && id < static_cast<int>(samples_.entries.size()) ? samples_.entries[id].first : none;
}

ChannelOutput::ChannelOutput(Audio* audio, SoundBank* bank) : audio_(audio), bank_(bank) {
    const char* env = std::getenv("D2K_SOUND_LOG");
    log_ = env && *env && *env != '0';
}

bool ChannelOutput::busy(int channel) const { return audio_ && audio_->channelBusy(channel); }
int ChannelOutput::sample(int channel) const { return audio_ ? audio_->channelSample(channel) : -1; }
int ChannelOutput::volume(int channel) const { return audio_ ? audio_->channelVolume(channel) : 0; }

void ChannelOutput::start(int channel, int sample, int pan, int volume) {
    if (!audio_ || !bank_) return;
    const formats::AudClip* clip = bank_->byId(sample);
    if (log_)
        SDL_Log("sound: ch%d %s (#%d) vol %d pan %d%s", channel, bank_->nameOf(sample).c_str(), sample, volume, pan,
                clip ? "" : " [missing]");
    audio_->startChannel(channel, clip, sample, volume, pan);
}

}  // namespace d2k::platform
