#pragma once
// Our own labels in the Enhanced UI (in-game panel, tooltips, the modern front-end menus, pause
// menu, options, cheats, community pages) in the current text language: English, French, German,
// Spanish, Russian, Ukrainian, Simplified Chinese, Dutch or Korean (docs/languages.md). The English text is the key; tr() returns UTF-8 (the
// TrueType UI font draws it, Cyrillic included) or the key itself when there is no translation.
// Game strings (Text.UIB) are not ours and stay as they are. The table lives in ui_text.cpp plus
// one ui_text_*.inc per area (menus, options, cheats, ...).

#include <string>
#include <vector>

namespace d2k::formats::lang { struct Resolved; }

namespace d2k::render {

// Settings language code: "en", "fr", "de", "es", "ru-ps1", "ru-pc", "ru-ai", "uk", "zh-CN", "nl", "ko-KR" (anything else = English).
void setUiLanguage(const std::string& code);
const char* tr(const char* english);
inline const char* tr(const std::string& english) { return tr(english.c_str()); }
// Money label for Skirmish.uil, or nullptr to use the installed page's text.
const char* skirmishCreditsOverride(const formats::lang::Resolved& language);
// printf-style: the translated pattern (same conversions, same order) formatted with the args.
std::string trf(const char* englishFormat, ...);
// The hover description of an option row (ui_text_option_help.inc), found by the row's label as shown (translated):
// `text` in the current language, `clip` the key of its looping clip (platform/option_clips.hpp; "" = none).
// nullptr when the row has no description.
struct OptionHelp {
    const char* text;
    const char* clip;
};
const OptionHelp* optionHelp(const std::string& translatedLabel);
// The current language index: 0 en, 1 fr, 2 de, 3 es, 4 ru, 5 uk, 6 zh-CN, 7 nl, 8 ko-KR.
int uiLanguage();
// Keeps the current language across a block that draws with another one (the Graphics page's preview game: a
// Session whose render sets ITS settings' language) and puts it back at the end. Without it the menu frame drawn
// after a preview step came out in the preview's language (English), the next one in the player's: the menus
// flickered between the two while previews rendered (TiberFCSL, ModDB, 2026-12-10).
class UiLanguageScope {
public:
    UiLanguageScope();
    ~UiLanguageScope();
    UiLanguageScope(const UiLanguageScope&) = delete;
    UiLanguageScope& operator=(const UiLanguageScope&) = delete;

private:
    int saved_;
};
// Coverage check (formats_test): the English keys (labels and hover descriptions) that have no Ukrainian row in
// ui_text_uk.inc, then "stale: <key>" for Ukrainian rows whose English key no table has any more. Empty = complete.
std::vector<std::string> ukrainianCoverageGaps();
// The same for "uk", "nl" (Dutch, ui_text_nl.inc, like Ukrainian; also "empty: <key>") or "zh-CN" (Simplified Chinese: ui_text_zh_cn.inc rows by the English label, the descriptions in
// ui_text_option_help_zh_cn.inc by the option's label: "help: <label>", "stale help: <label>", "empty: <key>").
std::vector<std::string> coverageGaps(const std::string& code);

}  // namespace d2k::render
