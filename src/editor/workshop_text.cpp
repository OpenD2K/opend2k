#include "editor/workshop_text.hpp"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

namespace d2k::editor::workshop {
namespace {

struct Range {
    char32_t first, last;
};
#include "editor/workshop_text_ranges.inc"

template <std::size_t N> bool in(const Range (&table)[N], char32_t c) {
    const auto* r = std::lower_bound(std::begin(table), std::end(table), c, [](const Range& a, char32_t v) { return a.last < v; });
    return r != std::end(table) && r->first <= c;
}

// False for anything that is not strict UTF-8 (overlong forms, surrogates, more than U+10FFFF).
bool decodeUtf8(std::string_view s, std::vector<char32_t>& out) {
    out.clear();
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        const auto b = static_cast<unsigned char>(s[i++]);
        if (b < 0x80) {
            out.push_back(b);
            continue;
        }
        if (b < 0xc2 || b > 0xf4) return false;
        const int n = b < 0xe0 ? 1 : b < 0xf0 ? 2 : 3;
        if (i + std::size_t(n) > s.size()) return false;
        char32_t c = b & (0x3f >> n);
        for (int j = 0; j < n; ++j) {
            const auto t = static_cast<unsigned char>(s[i++]);
            if ((t & 0xc0) != 0x80) return false;
            c = c << 6 | (t & 0x3f);
        }
        if ((n == 2 && c < 0x800) || (n == 3 && c < 0x10000) || (c >= 0xd800 && c < 0xe000) || c > 0x10ffff) return false;
        out.push_back(c);
    }
    return true;
}

bool word(char32_t c) { return c == '_' || in(kLetters, c) || in(kNumbers, c) || in(kMarks, c); }
char32_t lower(char32_t c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
bool space(char32_t c) {
    return c <= ' ' || c == 0x85 || c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f ||
           c == 0x205f || c == 0x3000;
}

}  // namespace

TextFault checkText(std::string_view text, std::size_t limit, bool lines) {
    if (text.size() > limit) return TextFault::Long;
    std::vector<char32_t> t;
    if (!decodeUtf8(text, t)) return TextFault::Hidden;
    int marks = 0;
    for (std::size_t i = 0; i < t.size(); ++i) {
        const char32_t c = t[i];
        if (c == '\n' && lines) continue;
        // The joiners belong between two letters or symbols (Persian, Indic scripts, emoji).
        if ((c == 0x200c || c == 0x200d) && i > 0 && i + 1 < t.size() &&
            (in(kLetters, t[i - 1]) || in(kMarks, t[i - 1]) || in(kSymbols, t[i - 1])) && (in(kLetters, t[i + 1]) || in(kSymbols, t[i + 1])))
            continue;
        if (in(kHidden, c)) return TextFault::Hidden;
        marks = in(kMarks, c) ? marks + 1 : 0;
        if (marks > 4) return TextFault::Hidden;
    }
    return TextFault::None;
}

bool plainText(std::string_view text, std::size_t limit, bool lines) {
    std::vector<char32_t> t;
    return text.size() <= limit && decodeUtf8(text, t) &&
           std::none_of(t.begin(), t.end(), [&](char32_t c) { return (c < ' ' && !(lines && c == '\n')) || c == 0x7f; });
}

TextFault checkTitle(std::string_view text) {
    if (const auto f = checkText(text, kTitleBytes); f != TextFault::None) return f;
    std::vector<char32_t> t;
    decodeUtf8(text, t);
    const bool seen = std::any_of(t.begin(), t.end(), [](char32_t c) {
        return in(kLetters, c) || in(kNumbers, c) || in(kPunctuation, c) || in(kSymbols, c);
    });
    return seen ? TextFault::None : TextFault::Empty;
}

bool hasLink(std::string_view text) {
    std::vector<char32_t> t;
    if (!decodeUtf8(text, t)) return false;
    const auto n = t.size();
    const auto starts = [&](std::size_t at, std::string_view s) {
        if (at + s.size() > n) return false;
        for (std::size_t i = 0; i < s.size(); ++i) if (lower(t[at + i]) != char32_t(s[i])) return false;
        return true;
    };
    static constexpr std::string_view kEndings[] = {"com", "net", "org", "info", "biz", "ru", "eu", "uk", "io", "gg", "cc", "tv", "xyz"};
    for (std::size_t i = 0; i < n; ++i) {
        if (starts(i, "://") || (starts(i, "www.") && (i == 0 || !word(t[i - 1])))) return true;
        if (t[i] != '.' || i == 0 || !(in(kLetters, t[i - 1]) || in(kNumbers, t[i - 1]))) continue;
        for (const auto e : kEndings)
            if (starts(i + 1, e) && (i + 1 + e.size() == n || !word(t[i + 1 + e.size()]))) return true;
        std::size_t j = i + 1;
        while (j < n && lower(t[j]) >= 'a' && lower(t[j]) <= 'z') ++j;
        if (j >= i + 3 && j + 1 < n && t[j] == '/' && !space(t[j + 1])) return true;
    }
    return false;
}

const char* textFaultMessage(TextFault f) {
    switch (f) {
    case TextFault::None: return "";
    case TextFault::Long: return "This text is too long. Please shorten it.";
    case TextFault::Hidden: return "This text has characters that can’t be seen. Please type it again.";
    case TextFault::Empty: return "Please enter a title.";
    case TextFault::Link: return "Please leave web addresses out of the title, author and description.";
    }
    return "";
}

}  // namespace d2k::editor::workshop
