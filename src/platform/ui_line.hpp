#pragma once
// UTF-8 line input from SDL. Cursor and selection are byte offsets, always
// at code point boundaries. The byte limit applies to new input only.
#include <algorithm>
#include <string>
#include <string_view>

namespace d2k::platform {
struct LineEdit {
    std::string value;
    std::string composition;
    float scroll = 0;
    std::size_t caret = 0, anchor = 0, limit = 0;

    static bool continuation(char c) { return (static_cast<unsigned char>(c) & 0xc0) == 0x80; }
    void start(const std::string& initial, std::size_t maxBytes = 4096) {
        value = initial;
        composition.clear();
        scroll = 0;
        limit = maxBytes;
        caret = anchor = value.size();
    }
    // Search on character boundaries so even a long pasted description needs
    // only logarithmically many measurements. Prefix widths need not be uniform.
    template <class Measure> static std::size_t fit(const std::string& str, float width, Measure measure) {
        std::size_t lo = 0, hi = str.size();
        while (lo < hi) {
            auto mid = lo + (hi - lo + 1) / 2;
            while (mid < str.size() && continuation(str[mid])) ++mid;
            if (measure(str.substr(0, mid)) <= width) lo = mid;
            else {
                hi = mid - 1;
                while (hi > lo && continuation(str[hi])) --hi;
            }
        }
        return lo;
    }
    template <class Measure> std::size_t closest(float x, Measure measure) const {
        if (x <= 0 || value.empty()) return 0;
        const auto first = fit(value, x, measure);
        if (first == value.size()) return first;
        auto next = first + 1;
        while (next < value.size() && continuation(value[next])) ++next;
        return x * 2 < measure(value.substr(0, first)) + measure(value.substr(0, next)) ? first : next;
    }
    void all() {
        anchor = 0;
        caret = value.size();
    }
    std::string selection() const {
        const auto first = std::min(caret, anchor);
        return value.substr(first, std::max(caret, anchor) - first);
    }
    void jump(std::size_t offset, bool extend = false) {
        caret = std::min(value.size(), offset);
        while (caret && caret < value.size() && continuation(value[caret])) --caret;
        if (!extend) anchor = caret;
    }
    void move(int direction, bool extend = false) {
        if (!extend && caret != anchor) return jump(direction < 0 ? std::min(caret, anchor) : std::max(caret, anchor));
        if (direction < 0) jump(caret ? caret - 1 : 0, extend);
        else if (caret < value.size()) {
            auto pos = caret + 1;
            while (pos < value.size() && continuation(value[pos])) ++pos;
            jump(pos, extend);
        }
    }
    void erase(bool backward) {
        if (caret == anchor) move(backward ? -1 : 1, true);
        const auto first = std::min(caret, anchor);
        value.erase(first, std::max(caret, anchor) - first);
        caret = anchor = first;
    }
    void insert(std::string_view text, bool allowBreaks = false) {
        const auto first = std::min(caret, anchor);
        const auto toReplace = std::max(caret, anchor) - first;
        const auto keep = value.size() - toReplace;
        std::string clean;
        for (std::size_t i = 0; i < text.size();) {
            const auto begin = i++;
            while (i < text.size() && continuation(text[i])) ++i;
            const auto c = static_cast<unsigned char>(text[begin]);
            if ((c < 32 && !(allowBreaks && c == '\n')) || c == 127) continue;
            if (keep + clean.size() + (i - begin) > limit) break;
            clean.append(text.substr(begin, i - begin));
        }
        if (clean.empty()) return;
        value.replace(first, toReplace, clean);
        caret = anchor = first + clean.size();
    }
};
}  // namespace d2k::platform
