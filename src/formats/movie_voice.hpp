#pragma once
// A speech-only mono AUD synchronized to one VQA. Its TSV lists original dialogue intervals
// in milliseconds. Keep the player's soundtrack at normal volume outside these intervals.
#include "formats/aud.hpp"
#include "formats/io.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <span>
#include <sstream>
#include <string>
#include <vector>

namespace d2k::formats {

class MovieVoice {
public:
    bool prepare(AudClip speech, const std::string& cues, int rate, int durationMs) {
        if (rate < 8000 || rate > 48000 || speech.sampleRate != rate || speech.channels != 1 ||
            durationMs <= 0 || durationMs > 600000 || speech.samples.empty()) return false;
        const int length = int(1000ull * speech.samples.size() / rate);
        if (length < durationMs - 100 || length > durationMs + 100) return false;
        std::vector<float> gains(durationMs + 1, 1.f);
        std::istringstream input(cues);
        int start, end, count = 0;
        while (input >> std::ws && !input.eof()) {
            if (!(input >> start >> end) || start < 0 || end <= start || end > durationMs || ++count > 500)
                return false;
            constexpr int fade = 150;
            for (int t = std::max(0, start - fade); t <= std::min(durationMs, end + fade); ++t) {
                const float f = float(std::max({start - t, t - end, 0})) / fade;
                gains[t] = std::min(gains[t], .032f + .968f * f * f * (3.f - 2.f * f));
            }
        }
        if (!count) return false;
        gains_ = std::move(gains);
        speech_ = std::move(speech);
        background_.clear();
        pos_ = 0;
        return true;
    }

    bool load(const std::string& dir, const std::string& stem, int rate, int durationMs) {
        const auto audio = findFileNoCase(dir, stem + ".AUD");
        const auto timings = findFileNoCase(dir, stem + ".tsv");
        if (audio.empty() || timings.empty()) return false;
        const auto bytes = readFile(timings);
        if (!prepare(loadAud(audio), std::string(bytes.begin(), bytes.end()), rate, durationMs)) return false;
        // An optional background reconstructed from this user's VQA. Never part of the speech pack.
        const auto local = (std::filesystem::path(dir) / "Background").string();
        if (const auto path = findFileNoCase(local, stem + ".AUD"); !path.empty()) {
            try {
                auto bg = loadAud(path);
                if (bg.sampleRate == rate && bg.channels == 1 && bg.samples.size() == speech_.samples.size())
                    background_ = std::move(bg.samples);
            } catch (const std::exception&) {
                // A missing or unreadable local background still permits speech over the original.
            }
        }
        return true;
    }

    // Audio chunks have variable length and may arrive several frames before the picture.
    void mix(std::span<std::int16_t> pcm, int channels) {
        if (speech_.samples.empty() || channels < 1) return;
        for (std::size_t i = 0; i + channels <= pcm.size() && pos_ < speech_.samples.size(); i += channels, ++pos_) {
            const auto ms = std::min(pos_ * 1000ull / speech_.sampleRate, 1ull * (gains_.size() - 1));
            const float gain = background_.empty() ? gains_[ms] : (gains_[ms] - .032f) / .968f;
            const int bed = background_.empty() ? 0 : int((1.f - gain) * background_[pos_]);
            for (int c = 0; c < channels; ++c) {
                const int mixed = int(pcm[i + c] * gain) + bed + speech_.samples[pos_];
                pcm[i + c] = std::int16_t(std::clamp(mixed, -32768, 32767));
            }
        }
    }

private:
    AudClip speech_;
    std::vector<float> gains_;
    std::vector<std::int16_t> background_;
    std::size_t pos_ = 0;
};

}  // namespace d2k::formats
