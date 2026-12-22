#include "platform/mod_audio.hpp"
#include "formats/io.hpp"

#include <SDL3/SDL.h>

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <memory>

namespace d2k::platform {
namespace {
using formats::AudClip;

void checkFormat(int rate, int channels) {
    if (rate < 1000 || rate > 384000 || (channels != 1 && channels != 2))
        throw std::runtime_error("Expected mono or stereo audio at a supported sample rate");
}

AudClip wav(const std::string& path, std::size_t limit) {
    SDL_AudioSpec src{};
    Uint8* buf = nullptr;
    Uint32 length = 0;
    if (!SDL_LoadWAV(path.c_str(), &src, &buf, &length)) throw std::runtime_error(SDL_GetError());
    const std::unique_ptr<Uint8, decltype(&SDL_free)> input(buf, SDL_free);
    checkFormat(src.freq, src.channels);
    if (!length || length / SDL_AUDIO_BYTESIZE(src.format) > limit) throw std::runtime_error("Invalid WAV length");

    const SDL_AudioSpec dst{SDL_AUDIO_S16, src.channels, src.freq};
    Uint8* out = nullptr;
    int bytes = 0;
    if (!SDL_ConvertAudioSamples(&src, buf, static_cast<int>(length), &dst, &out, &bytes))
        throw std::runtime_error(SDL_GetError());
    const std::unique_ptr<Uint8, decltype(&SDL_free)> converted(out, SDL_free);
    if (bytes <= 0 || bytes % (src.channels * 2)) throw std::runtime_error("Incomplete WAV frame");
    AudClip clip{src.freq, src.channels, {}};
    clip.samples.resize(std::size_t(bytes) / 2);
    std::memcpy(clip.samples.data(), out, std::size_t(bytes));
    return clip;
}

AudClip vorbis(const std::string& path, std::size_t limit) {
    const auto data = formats::readFile(path);
    std::unique_ptr<stb_vorbis, decltype(&stb_vorbis_close)> stream(
        stb_vorbis_open_memory(data.data(), static_cast<int>(data.size()), nullptr, nullptr), stb_vorbis_close);
    if (!stream) throw std::runtime_error("Invalid Ogg Vorbis stream");
    const auto info = stb_vorbis_get_info(stream.get());
    checkFormat(int(info.sample_rate), info.channels);
    // Bound the *decoded* length too. Do not allocate based on a claimed sample count.
    AudClip clip{int(info.sample_rate), info.channels, {}};
    std::array<short, 8192> block;
    while (int frames = stb_vorbis_get_samples_short_interleaved(stream.get(), clip.channels, block.data(), int(block.size()))) {
        const auto count = std::size_t(frames * clip.channels);
        if (count > limit - clip.samples.size()) throw std::runtime_error("Ogg Vorbis clip too long");
        clip.samples.insert(clip.samples.end(), block.data(), block.data() + count);
    }
    if (clip.samples.empty() || stb_vorbis_get_error(stream.get()) != VORBIS__no_error)
        throw std::runtime_error("Could not decode Ogg Vorbis audio");
    return clip;
}
}  // namespace

formats::AudClip loadSoundFile(const std::string& path, bool music) {
    namespace fs = std::filesystem;
    auto ext = fs::path(path).extension().string();
    for (auto& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (ext == ".aud") return formats::loadAud(path);
    const auto bytes = fs::file_size(path);
    const std::size_t limit = (music ? 192u : 16u) * 1024u * 1024u;
    if (!bytes || bytes > 2 * limit) throw std::runtime_error("Invalid audio file size");
    if (ext == ".wav") return wav(path, limit);
    if (ext == ".ogg") return vorbis(path, limit);
    throw std::runtime_error("Expected an AUD, WAV or Ogg Vorbis file");
}
}  // namespace d2k::platform
