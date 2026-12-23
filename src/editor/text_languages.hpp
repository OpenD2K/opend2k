#pragma once

#include <array>

namespace d2k::editor {

// Language indices are shared by the document, the two editor interfaces and MCP.
// English lives in the base .ini, so it alone has an empty filename suffix.
inline constexpr std::array kLanguageSuffix = {"", "fr", "de", "es", "ru", "uk", "zh-CN", "nl", "ko-KR"};
inline constexpr std::array kLanguageTabs = {"EN", "FR", "DE", "ES", "RU", "UK", "ZH", "NL", "KO"};
static_assert(kLanguageTabs.size() == kLanguageSuffix.size());
inline constexpr int kTextLanguages = int(kLanguageSuffix.size());

constexpr const char* textLanguageCode(int index) {
    return index == 0 ? "en" : kLanguageSuffix[index];
}

}  // namespace d2k::editor
