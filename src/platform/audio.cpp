#include "platform/audio.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <vector>

namespace d2k::platform {

namespace {
// Open the default playback device. SDL's converter handles 1 to 8 channels, but a backend can report a device with
// more (PipeWire: a 12-channel audio interface as the default sink). Opening it with no spec takes that count, and the
// first stream played then fails SDL_IsSupportedChannelCount in ConvertAudio: an assertion in a debug SDL, a SIGSEGV
// in the mixing thread in a release one. Ask for stereo instead; the sound server mixes it to the device.
SDL_AudioDeviceID openDefaultPlayback() {
    SDL_AudioSpec spec{};
    if (SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr) && spec.channels > 8) {
        SDL_Log("Audio: the default device has %d channels (SDL converts at most 8) - opening it as stereo", spec.channels);
        spec.channels = 2;
        return SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
    }
    return SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
}
}  // namespace

Audio::Audio() {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("Audio init failed: %s", SDL_GetError());
        return;
    }
    device_ = openDefaultPlayback();
    if (!device_) SDL_Log("Audio device failed: %s", SDL_GetError());
}

Audio::~Audio() {
    stopAll();
    stopMovieAudio();
    if (music_) SDL_DestroyAudioStream(music_);
    if (device_) SDL_CloseAudioDevice(device_);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void Audio::setDevicePaused(bool paused) {
    paused_ = paused;
    if (!device_) return;
    if (paused) SDL_PauseAudioDevice(device_);
    else SDL_ResumeAudioDevice(device_);
}

namespace {
// A bound stream fed with `data` (bind first: SDL 3.4 rejects data put into a stream that has
// no destination format yet).
SDL_AudioStream* makeStream(unsigned device, const SDL_AudioSpec& spec, const void* data, int bytes, float gain) {
    SDL_AudioStream* s = SDL_CreateAudioStream(&spec, nullptr);
    if (!s) return nullptr;
    SDL_SetAudioStreamGain(s, gain);
    if (!SDL_BindAudioStream(device, s) || !SDL_PutAudioStreamData(s, data, bytes)) {
        SDL_Log("Audio: %s", SDL_GetError());
        SDL_DestroyAudioStream(s);
        return nullptr;
    }
    SDL_FlushAudioStream(s);
    return s;
}
}  // namespace

void Audio::startChannel(int channel, const formats::AudClip* clip, int sample, int volume, int pan) {
    if (channel < 0 || channel >= kChannels) return;
    Channel& c = ch_[channel];
    if (c.stream) SDL_DestroyAudioStream(c.stream);  // _AIL_stop_sample / end_sample
    c.stream = nullptr;
    c.sample = sample;
    c.volume = volume;
    if (!device_ || !clip || clip->samples.empty()) return;
    const float gain = std::clamp(volume, 0, 127) / 127.0f;
    if (clip->channels != 1) {
        const SDL_AudioSpec spec{SDL_AUDIO_S16LE, clip->channels, clip->sampleRate};
        c.stream = makeStream(device_, spec, clip->samples.data(), int(clip->samples.size() * sizeof(std::int16_t)), gain);
        return;
    }
    // Mono samples are panned into a stereo stream (AIL pan 0 = left, 64 = centre, 127 = right).
    const int p = std::clamp(pan, 0, 127);
    const float l = std::min(1.0f, (127 - p) / 63.5f), r = std::min(1.0f, p / 63.5f);
    std::vector<std::int16_t> st(clip->samples.size() * 2);
    for (std::size_t i = 0; i < clip->samples.size(); ++i) {
        st[2 * i] = std::int16_t(clip->samples[i] * l);
        st[2 * i + 1] = std::int16_t(clip->samples[i] * r);
    }
    const SDL_AudioSpec spec{SDL_AUDIO_S16LE, 2, clip->sampleRate};
    c.stream = makeStream(device_, spec, st.data(), int(st.size() * sizeof(std::int16_t)), gain);
}

bool Audio::channelBusy(int channel) const {
    if (channel < 0 || channel >= kChannels) return false;
    const SDL_AudioStream* s = ch_[channel].stream;
    return s && SDL_GetAudioStreamQueued(const_cast<SDL_AudioStream*>(s)) > 0;
}

void Audio::stopAll() {
    for (auto& c : ch_) {
        if (c.stream) SDL_DestroyAudioStream(c.stream);
        c = Channel{};
    }
}

void Audio::playMusic(const formats::AudClip& clip, float volume) {
    if (!device_ || clip.samples.empty()) return;
    if (music_) SDL_DestroyAudioStream(music_);
    const SDL_AudioSpec spec{SDL_AUDIO_S16LE, clip.channels, clip.sampleRate};
    music_ = makeStream(device_, spec, clip.samples.data(), int(clip.samples.size() * sizeof(std::int16_t)), volume);
}

bool Audio::musicPlaying() const { return music_ && SDL_GetAudioStreamQueued(music_) > 0; }

void Audio::setMusicVolume(float volume) {
    if (music_) SDL_SetAudioStreamGain(music_, volume);
}

void Audio::stopMusic() {
    if (music_) SDL_DestroyAudioStream(music_);
    music_ = nullptr;
}

bool Audio::startMovieAudio(int sampleRate, int channels, float volume) {
    stopMovieAudio();
    if (!device_ || sampleRate <= 0 || channels < 1) return false;
    const SDL_AudioSpec spec{SDL_AUDIO_S16LE, channels, sampleRate};
    movie_ = SDL_CreateAudioStream(&spec, nullptr);
    if (!movie_) return false;
    SDL_SetAudioStreamGain(movie_, volume);
    if (!SDL_BindAudioStream(device_, movie_)) {  // bind before the first put (SDL 3.4)
        SDL_Log("Audio: %s", SDL_GetError());
        SDL_DestroyAudioStream(movie_);
        movie_ = nullptr;
        return false;
    }
    return true;
}

void Audio::queueMovieAudio(const std::int16_t* samples, std::size_t count) {
    if (movie_ && count) SDL_PutAudioStreamData(movie_, samples, int(count * sizeof(std::int16_t)));
}

std::size_t Audio::movieAudioQueuedBytes() const {
    if (!movie_) return 0;
    const int q = SDL_GetAudioStreamQueued(movie_);
    return q > 0 ? std::size_t(q) : 0;
}

void Audio::stopMovieAudio() {
    if (movie_) SDL_DestroyAudioStream(movie_);
    movie_ = nullptr;
}

bool Audio::deviceHealthy() const {
    SDL_AudioSpec spec{};
    return device_ && SDL_GetAudioDeviceFormat(device_, &spec, nullptr);  // fails for a lost / invalid device
}

void Audio::dropStreams() {
    stopAll();
    stopMovieAudio();
    stopMusic();
}

// Reopen the default playback device and forget every stream (they were bound to the old one).
void Audio::reopen(const char* why) {
    SDL_Log("Audio: %s - reopening the audio device", why);
    dropStreams();
    if (device_) SDL_CloseAudioDevice(device_);
    device_ = openDefaultPlayback();
    if (!device_) {
        SDL_Log("Audio: reopen failed: %s (sound stays off until the next device event)", SDL_GetError());
        return;
    }
    if (paused_) SDL_PauseAudioDevice(device_);
    else SDL_ResumeAudioDevice(device_);
    stall_.reset();
    SDL_Log("Audio: device recovered");
}

void Audio::deviceEvent(bool removed) {
    SDL_Log("Audio: device %s", removed ? "removed" : "added");
    if (removed) reopen("a device was removed");
    else recheck_ = true;  // a new device: reopen only if ours is dead (update)
}

void Audio::foreground() {
    SDL_Log("Audio: back in the foreground");
    recheck_ = true;
    if (device_ && !paused_) SDL_ResumeAudioDevice(device_);
}

void Audio::update() {
    if (recheck_) {
        recheck_ = false;
        if (!deviceHealthy()) reopen(device_ ? "the device is no longer valid" : "no device");
    }
    if (device_) {
        std::int64_t queued = 0;
        for (const auto& c : ch_)
            if (c.stream) queued += std::max(0, SDL_GetAudioStreamQueued(c.stream));
        if (music_) queued += std::max(0, SDL_GetAudioStreamQueued(music_));
        if (stall_.update(SDL_GetTicks(), queued, paused_ || SDL_AudioDevicePaused(device_)))
            reopen("the device stopped playing (audio focus lost?)");
    }
    for (auto& c : ch_)
        if (c.stream && SDL_GetAudioStreamQueued(c.stream) == 0) {
            SDL_DestroyAudioStream(c.stream);  // also unbinds
            c.stream = nullptr;
        }
}

}  // namespace d2k::platform
