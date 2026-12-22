// Word-level timestamps from the local whisper.cpp CLI. No process,
// download or game-data dependency in the timing code.
#include "formats/subtitles.hpp"

#include "formats/json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>

namespace d2k::formats::subtitles {
namespace {
using View = std::string_view;
using Span = Speech;

int milliseconds(View s) {
    // Voice detector timings are decimal seconds, independent of the OS locale.
    std::int64_t n = 0;
    int places = -1;
    if (s.empty() || s.size() > 10 || s.front() == '.') return -1;
    for (char c : s) {
        if (c == '.' && places < 0) {
            places = 0;
            continue;
        }
        if (c < '0' || c > '9' || places >= 3) return -1;
        n = n * 10 + c - '0';
        if (places >= 0) ++places;
    }
    if (places <= 0) return -1;
    while (places++ < 3) n *= 10;
    return n <= 36002000 ? int(n) : -1;
}
std::vector<Span> detector(View log, int duration) {
    std::vector<Span> out;
    while (!log.empty() && out.size() < kMaxCues) {
        auto n = log.find('\n');
        auto row = log.substr(0, n);
        log = n == View::npos ? View{} : log.substr(n + 1);
        if (row.find("VAD segment ") == View::npos) continue;
        auto at = row.find(": start = ");
        if (at == View::npos) continue;
        row.remove_prefix(at + 10);
        auto sep = row.find(", end = ");
        if (sep == View::npos) continue;
        const int start = milliseconds(row.substr(0, sep));
        row.remove_prefix(sep + 8);
        const int end = milliseconds(row.substr(0, row.find_first_of(" \t\r")));
        if (start < 0 || start >= duration || end <= start || end > duration + 2000) continue;
        if (!out.empty() && start < out.back().end + 480)
            out.back().end = std::max(out.back().end, end);
        else
            out.push_back({start, end});
    }
    return out;
}
int offset(const json::Value& row, const char* key) {
    const auto* value = json::field(row, key);
    if (!value || value->kind != json::Value::Number || !std::isfinite(value->num) || value->num < 0 || value->num > 36000000)
        return -1;
    return int(value->num);
}
std::size_t letters(View s) {
    return std::count_if(s.begin(), s.end(), [](unsigned char c) { return (c & 0xc0) != 0x80; });
}
bool sentence(View s) {
    return s.ends_with(".") || s.ends_with("!") || s.ends_with("?") || s.ends_with("。") || s.ends_with("？") || s.ends_with("！");
}
} // namespace

std::vector<Speech> speechSections(View log, int duration) {
    std::vector<Speech> parts;
    if (duration <= 0 || duration > 36000000) return {};
    for (auto s : detector(log, duration)) {
        s.end = std::min(s.end, duration);
        if (!parts.empty() && s.start - parts.back().end < 1120 && s.end - parts.back().start <= 14000)
            parts.back().end = std::max(parts.back().end, s.end);
        else
            parts.push_back(s);
    }
    return parts;
}

void giveReadingTime(Track& track, int duration, bool compact) {
    // A final word just before a long pause can get a fraction of a
    // second on screen. Use up to half a second of quiet, then a small
    // amount of the next line's spare reading time for fast dialogue.
    // These are already validated recognition times, never authored SRT.
    if (duration <= 0 || duration > 36000000 || track.empty() || track.back().end > duration) return;
    auto target = [&](const Cue& c) {
        const int charsPerSecond = compact ? 11 : 22;
        const int n = int(std::min<std::size_t>(letters(c.text), kMaxCueBytes));
        return std::clamp((1000 * n + charsPerSecond - 1) / charsPerSecond, 900, 6200);
    };
    int limit = duration;
    std::vector<int> latest(track.size());
    for (std::size_t i = track.size(); i > 0; --i) {
        const auto& c = track[i - 1];
        latest[i - 1] = std::min(c.end + 500, limit);
        limit = std::clamp(latest[i - 1] - target(c), c.start, c.start + 250);
    }
    int previous = 0;
    for (std::size_t i = 0; i < track.size(); ++i) {
        auto& c = track[i];
        const int length = target(c);
        c.start = std::max(c.start, previous);
        c.end = std::max(c.end, std::min(c.start + length, latest[i]));
        if (c.end - c.start < length) c.start = std::max({previous, c.start - 120, c.end - length});
        previous = c.end;
    }
}

Recognition fromWhisper(const std::string& data, View log, int duration, bool requireSpeechEvidence) {
    json::Value result;
    std::string err;
    if (duration <= 0 || duration > 36000000 || data.size() > 8 * kMaxFile || !json::parse(data, result, err)) return {};
    const auto* info = json::field(result, "result");
    const auto* words = json::field(result, "transcription");
    if (!info || !words || words->kind != json::Value::Array || words->arr.size() > 65536) return {};
    Recognition rec;
    rec.language = json::str(*info, "language");
    if (rec.language == "zh") rec.language = "zh-CN";
    if (rec.language.empty() || rec.language.size() > 12) return {};

    const auto speech = detector(log, duration);
    const bool cjk = rec.language == "zh-CN";
    const std::size_t limit = cjk ? 28 : 64;
    std::size_t voice = 0;
    Cue line;
    auto flush = [&]() {
        if (line.text.empty()) return;
        // A word before a pause often inherits the start of the next
        // word as its end. Prefer the actual end of the voice, with a
        // short reading tail. Also bound durations on older CLI versions
        // that don't emit detector spans.
        const int reading = std::clamp(int(letters(line.text)) * (cjk ? 155 : 87) + 580, 1200, 6200);
        line.end = std::clamp(line.end + 140, line.start + 920, line.start + reading);
        if (!speech.empty()) line.end = std::min(line.end, std::max(line.start + 920, speech[voice].end + 250));
        line.end = std::min(line.end, duration);
        if (line.start >= line.end) {
            line = {};
            return;
        }
        if (!rec.cues.empty()) rec.cues.back().end = std::min(rec.cues.back().end, line.start);
        rec.cues.push_back(std::move(line));
        line = {};
    };
    int previous = 0;
    int tokens = 0;
    double confidence = 0;
    for (const auto& w : words->arr) {
        if (requireSpeechEvidence) {
            auto* values = json::field(w, "tokens");
            if (!values || values->kind != json::Value::Array) return {};
            for (const auto& token : values->arr) {
                const int id = offset(token, "id");
                if (id < 0 || id >= 50256) continue; // Exclude timestamps and other control tokens.
                const auto* probability = json::field(token, "p");
                if (!probability || probability->kind != json::Value::Number || !std::isfinite(probability->num) ||
                    probability->num < 0 || probability->num > 1)
                    return {};
                ++tokens;
                confidence += probability->num;
            }
        }
        const auto* offsets = json::field(w, "offsets");
        if (!offsets) return {};
        const int start = offset(*offsets, "from"), end = offset(*offsets, "to");
        if (start < previous || end < start || start > duration + 2000) return {};
        previous = start;
        const auto text = json::str(w, "text");
        auto a = text.find_first_not_of(" \t\r\n");
        if (a == std::string::npos || start >= duration) continue;
        auto word = View(text).substr(a, text.find_last_not_of(" \t\r\n") - a + 1);
        if (word.size() > kMaxCueBytes) return {};
        std::size_t at = voice;
        while (at + 1 < speech.size() && start > speech[at].end + 170) ++at;
        // If a recognizer token straddles the gap, start it at the
        // detected voice onset. Keep a little lead for reading.
        int onset = start;
        if (!speech.empty()) onset = std::max(onset, speech[at].start - 60);
        bool newLine = !line.text.empty() && onset > line.start &&
                       (at != voice || onset - line.end >= 700 || onset - line.start > 5150 ||
                        letters(line.text) + letters(word) + 1 > limit || (sentence(line.text) && onset - line.start >= 1000));
        if (newLine) flush();
        voice = at;
        if (line.text.empty())
            line.start = onset;
        else if (a > 0 && !cjk)
            line.text += ' ';
        line.text += word;
        line.end = std::max(line.end, end);
        if (line.text.size() > kMaxCueBytes || rec.cues.size() >= kMaxCues) return {};
    }
    flush();
    // Reject invalid model output (including invalid UTF-8) before it
    // can be saved, translated or rendered.
    if (rec.cues.empty() || parse(encode(rec.cues)) != rec.cues) return {};
    if (requireSpeechEvidence) {
        // Music and mechanical noise can prompt a recognizer to repeat
        // short stock phrases. Only rescue sustained, varied dialogue.
        if (tokens < 24 || confidence < .70 * tokens || rec.cues.size() < 4 || rec.cues.back().end - rec.cues.front().start < 8000)
            return {};
        std::set<View> distinct;
        for (const auto& c : rec.cues) distinct.insert(c.text);
        if (distinct.size() * 4 < rec.cues.size() * 3) return {};
    }
    return rec;
}
} // namespace d2k::formats::subtitles
