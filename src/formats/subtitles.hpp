#pragma once
// Local tracks only. No movie audio or dialogue lives in this format code.
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace d2k::formats::subtitles {
struct Cue {
    int start = 0, end = 0; // [start, end), milliseconds on the decoder's playback clock
    std::string text;
    bool operator==(const Cue&) const = default;
};
using Track = std::vector<Cue>;
inline constexpr std::size_t kMaxFile = 1024 * 1024;
inline constexpr int kMaxCues = 4096;
inline constexpr int kMaxCueBytes = 1024;

// UTF-8 SubRip. Keep one cue visible at a time and fail closed on partial files.
Track parse(std::string_view srt);
std::string encode(std::span<const Cue> cues);
const Cue* active(std::span<const Cue> cues, int ms);

// Keep tracks for PC, PS1 and differently dubbed edits separate. A movie
// name is a display hint only. The caller supplies a sampled source digest.
std::string movieId(bool ps1, std::string_view name, std::string_view digest);
bool supportedLanguage(std::string_view code);
std::string fileName(std::string_view id, std::string_view code);

struct Recognition {
    std::string language;
    Track cues;
};
struct Speech {
    int start, end;
};
// Quiet gaps between separate utterances are timing anchors.
std::vector<Speech> speechSections(std::string_view speechLog, int durationMs);
// Convert word-level whisper.cpp timestamps into caption-sized utterances.
// If the CLI emitted voice spans, use them to avoid showing words over silence.
Recognition fromWhisper(const std::string& json, std::string_view speechLog, int durationMs, bool requireSpeechEvidence = false);
// Only for automatically recognised cues, before any translation.
void giveReadingTime(Track& track, int durationMs, bool compact);

// A translation supplies text only. Local speech recognition owns the timing.
bool replaceText(std::span<Cue> cues, const std::string& list);
} // namespace d2k::formats::subtitles
