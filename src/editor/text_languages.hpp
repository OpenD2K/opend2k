#pragma once

#include <array>

namespace d2k::editor {

// Both editor layouts use the same order as the document overlays (index 0 is the base text).
inline constexpr std::array kTextLanguageLabels = {"EN", "FR", "DE", "ES", "RU", "UK", "ZH", "NL", "PL"};
inline constexpr int kTextLanguages = int(kTextLanguageLabels.size());

}  // namespace d2k::editor
