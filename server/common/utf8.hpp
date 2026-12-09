#pragma once

#include <cstddef>
#include <string>

namespace opend2k {

// Keep the wire byte limit without cutting a UTF-8 sequence. Older peers can
// send single-byte text, which still follows the protocol's original byte limit.
inline std::string clipUtf8(std::string text, std::size_t limit) {
    if (text.size() <= limit) return text;
    std::size_t prefix = 0;
    for (std::size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        const std::size_t width = lead < 0x80 ? 1 : lead >= 0xC2 && lead <= 0xDF ? 2
                                                   : lead >= 0xE0 && lead <= 0xEF ? 3
                                                   : lead >= 0xF0 && lead <= 0xF4 ? 4 : 0;
        if (width == 0 || width > text.size() - i) return text.substr(0, limit);
        for (std::size_t j = 1; j < width; ++j) {
            const auto c = static_cast<unsigned char>(text[i + j]);
            if (c < 0x80 || c > 0xBF) return text.substr(0, limit);
        }
        if (width >= 3) {
            const auto second = static_cast<unsigned char>(text[i + 1]);
            if ((lead == 0xE0 && second < 0xA0) || (lead == 0xED && second >= 0xA0) ||
                (lead == 0xF0 && second < 0x90) || (lead == 0xF4 && second >= 0x90))
                return text.substr(0, limit);
        }
        i += width;
        if (i <= limit) prefix = i;
    }
    text.resize(prefix);
    return text;
}

}  // namespace opend2k
