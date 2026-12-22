#include "formats/subtitles.hpp"

#include "formats/json.hpp"

#include <algorithm>
#include <array>
#include <cstdio>

namespace d2k::formats::subtitles {
namespace {
using View = std::string_view;

View trim(View s) {
    constexpr View space = " \t\r\n";
    const auto first = s.find_first_not_of(space);
    return first == View::npos ? View{} : s.substr(first, s.find_last_not_of(space) - first + 1);
}
View line(View& src) {
    const auto pos = src.find('\n');
    const auto part = trim(src.substr(0, pos));
    src = pos == View::npos ? View{} : src.substr(pos + 1);
    return part;
}
bool digits(View s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}
int timestamp(View t) {
    t = trim(t);
    if (t.size() != 12 || t[2] != ':' || t[5] != ':' || (t[8] != ',' && t[8] != '.') || !digits(t.substr(0, 2)) ||
        !digits(t.substr(3, 2)) || !digits(t.substr(6, 2)) || !digits(t.substr(9)))
        return -1;
    auto two = [&](int k) { return (t[k] - '0') * 10 + t[k + 1] - '0'; };
    if (two(3) >= 60 || two(6) >= 60) return -1;
    return ((two(0) * 60 + two(3)) * 60 + two(6)) * 1000 + two(9) * 10 + t[11] - '0';
}
std::string stamp(int n) {
    char part[24];
    std::snprintf(part, sizeof(part), "%02d:%02d:%02d,%03d", n / 3600000, n / 60000 % 60, n / 1000 % 60, n % 1000);
    return part;
}

// Keep plain UTF-8 only. Reject surrogates, overlong encodings, controls
// and partial codepoints before the string reaches either font renderer.
bool valid(View text) {
    for (std::size_t n = 0; n < text.size();) {
        auto b = static_cast<unsigned char>(text[n++]);
        if (b < 0x80) {
            if (b < 0x20 || b == 0x7f) return false;
            continue;
        }
        if (b < 0xc2 || b > 0xf4) return false;
        int left = b < 0xe0 ? 1 : b < 0xf0 ? 2 : 3;
        if (text.size() - n < std::size_t(left)) return false;
        const auto first = static_cast<unsigned char>(text[n]);
        if ((b == 0xe0 && first < 0xa0) || (b == 0xed && first > 0x9f) || (b == 0xf0 && first < 0x90) ||
            (b == 0xf4 && first > 0x8f))
            return false;
        while (left-- > 0)
            if ((static_cast<unsigned char>(text[n++]) & 0xc0) != 0x80) return false;
    }
    return true;
}
std::string plain(View s) {
    if (s.size() > kMaxCueBytes) return {};
    std::string out;
    bool gap = false;
    while (!s.empty()) {
        if (s[0] == '<') {
            const auto part = s.substr(0, std::min<std::size_t>(4, s.size()));
            const bool close = part.starts_with("</");
            const int pos = close ? 2 : 1;
            if (int(part.size()) > pos + 1 && part[pos + 1] == '>' && View("bBiIuU").find(part[pos]) != View::npos) {
                s.remove_prefix(pos + 2);
                continue;
            }
        }
        const char c = s.front();
        s.remove_prefix(1);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            gap = !out.empty();
            continue;
        }
        if (gap) out += ' ';
        out += c;
        gap = false;
    }
    if (!valid(out)) return {};
    return out;
}
bool safe(char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
}
} // namespace

Track parse(View raw) {
    if (raw.size() > kMaxFile) return {};
    if (raw.starts_with("\xef\xbb\xbf")) raw.remove_prefix(3);
    Track out;
    while (!raw.empty()) {
        auto header = line(raw);
        if (header.empty()) continue;
        if (digits(header)) header = line(raw);
        const auto arrow = header.find("-->");
        if (arrow == View::npos || out.size() >= kMaxCues) return {};
        const int start = timestamp(header.substr(0, arrow)), end = timestamp(header.substr(arrow + 3));
        if (start < 0 || end <= start) return {};
        std::string text;
        while (!raw.empty()) {
            auto part = line(raw);
            if (part.empty()) break;
            if (part.find("-->") != View::npos || part.size() + text.size() > kMaxCueBytes) return {};
            if (!text.empty()) text += ' ';
            text += part;
        }
        text = plain(text);
        if (text.empty()) return {};
        if (!out.empty()) {
            if (start <= out.back().start) return {};
            out.back().end = std::min(out.back().end, start);
        }
        out.push_back({start, end, std::move(text)});
    }
    return out;
}
std::string encode(std::span<const Cue> cues) {
    if (cues.size() > kMaxCues) return {};
    std::string out;
    int number = 0, prev = 0;
    for (const auto& cue : cues) {
        const auto text = plain(cue.text);
        if (cue.start < prev || cue.end <= cue.start || cue.end >= 360000000 || text.empty() || text.find("-->") != View::npos)
            return {};
        out += std::to_string(++number) + "\n" + stamp(cue.start) + " --> " + stamp(cue.end) + "\n" + text + "\n\n";
        if (out.size() > kMaxFile) return {};
        prev = cue.end;
    }
    return out;
}
const Cue* active(std::span<const Cue> cues, int ms) {
    auto it = std::upper_bound(cues.begin(), cues.end(), ms, [](int t, const Cue& c) { return t < c.start; });
    if (it == cues.begin()) return nullptr;
    --it;
    return it->end > ms ? &*it : nullptr;
}

std::string movieId(bool ps1, View name, View digest) {
    if (digest.size() != 64 || digest.find_first_not_of("0123456789abcdef") != View::npos) return {};
    const auto pos = name.find_last_of("/\\:");
    if (pos != View::npos) name.remove_prefix(pos + 1);
    name = name.substr(0, name.find_last_of('.'));
    std::string result = ps1 ? "ps1-" : "pc-";
    for (char c : name.substr(0, 42)) {
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        result += safe(c) ? c : '_';
    }
    result += '-';
    result += digest.substr(0, 20);
    return result;
}
bool supportedLanguage(View code) {
    constexpr std::array<View, 8> list{"en", "fr", "de", "es", "ru", "nl", "uk", "zh-CN"};
    return std::find(list.begin(), list.end(), code) != list.end();
}
std::string fileName(View id, View code) {
    if (id.empty() || id.size() > 80 || !std::all_of(id.begin(), id.end(), safe) || !supportedLanguage(code)) return {};
    return std::string(id) + "." + std::string(code) + ".srt";
}

bool replaceText(std::span<Cue> cues, const std::string& list) {
    json::Value v;
    std::string error;
    if (cues.empty() || cues.size() > kMaxCues || list.size() > kMaxFile || !json::parse(list, v, error) ||
        v.kind != json::Value::Object || v.obj.size() != cues.size())
        return false;
    std::vector<std::string> translated;
    translated.reserve(cues.size());
    for (std::size_t i = 0; i < cues.size(); ++i) {
        const auto it = v.obj.find(std::to_string(i + 10));
        if (it == v.obj.end() || it->second.kind != json::Value::String) return false;
        auto text = plain(it->second.str);
        if (text.empty() || text.find("-->") != View::npos) return false;
        // A model that merged two lines can start repeating itself to
        // fill the remaining keys. Retry a smaller batch in that case.
        if (i >= 2 && text == translated[i - 1] && text == translated[i - 2] &&
            (cues[i].text != cues[i - 1].text || cues[i].text != cues[i - 2].text))
            return false;
        translated.push_back(std::move(text));
    }
    for (std::size_t i = 0; i < cues.size(); ++i) cues[i].text = std::move(translated[i]);
    return true;
}
} // namespace d2k::formats::subtitles
