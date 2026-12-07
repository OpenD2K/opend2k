#pragma once

#include "formats/language.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <string>
#include <string_view>

namespace d2k::platform {

// Edit committed text while keeping the legacy code-page fields single-byte.
inline bool hasNonAscii(std::string_view value) {
    return std::any_of(value.begin(), value.end(), [](unsigned char ch) { return ch >= 0x80; });
}

inline bool legacyInput(const std::string& value) {
    return !formats::lang::isUtf8(value) && hasNonAscii(value);
}

inline std::size_t inputCharacterCount(std::string_view text) {
    return static_cast<std::size_t>(std::count_if(text.begin(), text.end(), [](unsigned char ch) { return (ch & 0xC0) != 0x80; }));
}

inline void eraseInputCharacter(std::string& value, bool legacy = false) {
    if (value.empty()) return;
    if (!legacy && formats::lang::isUtf8(value)) {
        const char* end = value.data() + value.size();
        SDL_StepBackUTF8(value.data(), &end);
        value.resize(end - value.data());
    } else {
        value.pop_back();
    }
}

template <typename Fits>
void appendInput(std::string& value, std::string_view input, std::size_t maxBytes, Fits fits,
                 bool classic = false, int codepage = formats::lang::activeCodepage(), bool legacy = false) {
    namespace lang = formats::lang;
    if (input.empty()) return;
    const bool valueIsUtf8 = !legacy && lang::isUtf8(value);
    const bool utf8 = codepage == lang::kUtf8 || valueIsUtf8;
    // Old names and save descriptions carry no code page. ASCII edits preserve their
    // original bytes. Once the old text is cleared, the field accepts all UTF-8 input.
    const bool legacyValue = utf8 && !value.empty() && (legacy || legacyInput(value));
    std::string convertedInput;
    if (utf8 && codepage != lang::kUtf8) {
        convertedInput = lang::toUtf8(std::string(input), codepage);
        input = convertedInput;
    }
    const char* end = input.data();
    std::size_t left = input.size();
    while (left > 0) {
        const char* start = end;
        const bool multibyte = utf8 && *end != '\0';
        const Uint32 ch = multibyte ? SDL_StepUTF8(&end, &left) : static_cast<unsigned char>(*end++);
        if (!multibyte) --left;
        if (ch < 32 || (legacyValue && ch >= 0x80) || (!utf8 && classic && ch >= 127 && ch < 0xC0)) continue;
        const auto size = std::size_t(end - start);
        if (value.size() + size > maxBytes) break;
        value.append(start, size);
        if (!fits(value)) {
            value.resize(value.size() - size);
            break;
        }
    }
}

inline void appendInputCharacters(std::string& value, std::string_view input, std::size_t maxCharacters,
                                  bool legacy = false) {
    auto fits = [maxCharacters, legacy](const std::string& text) {
        return (legacy ? text.size() : inputCharacterCount(text)) <= maxCharacters;
    };
    appendInput(value, input, 4 * maxCharacters, fits, false, formats::lang::kUtf8, legacy);
}

}  // namespace d2k::platform
