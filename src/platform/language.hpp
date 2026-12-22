#pragma once
// The active game language (formats/language.hpp; docs/languages.md): built from the settings
// (Settings::language + the Advanced text / voices / cutscenes overrides, the translation folder,
// the PS1 disc image) and the data folder. App applies it at startup and whenever the language
// settings change in the front end (then the menu font, texts, sounds and movies are reloaded);
// every loader of text, fonts, sidebar art, speech and cutscenes asks it for its files.

#include "formats/font.hpp"
#include "formats/language.hpp"
#include "formats/uib.hpp"

#include <string>

namespace d2k::platform {

struct Settings;

// The language in effect: Settings::language, or the data folder's stock language (a French / German / Spanish CD,
// formats::lang::Sources::stockLanguage) while the player has not chosen one (Settings::languageChosen).
std::string languageCode(const Settings& s);
// The language parts chosen in the settings (Advanced overrides "" = follow the language).
formats::lang::Selection languageSelection(const Settings& s);
// Changes whenever anything that applyLanguage() depends on changes (incl. aiVoicesGeneration()).
std::string languageKey(const Settings& s);
// An AI voice folder's content changed (the in-app download installed a voice set): the
// next languageKey() differs, so App rebuilds the language sources. Thread-safe.
void noteAiVoicesChanged();
int aiVoicesGeneration();

// <Dune 2000>/../ru-pc next to the game folder (discovery when no folder is set), or "".
std::string defaultTranslationDir(const std::string& dataDir);
// The translation folder in use: Settings::translationDir, else defaultTranslationDir().
std::string translationDir(const Settings& s, const std::string& dataDir);
// AI voice sets live in Voices/<set> below the portable or preference folder (ru-ai, uk-ai, zh-ai, nl-ai).
// The Russian set can also be selected through Settings::aiVoicesDir.
std::string defaultAiVoicesDir(const char* set = "ru-ai");
std::string aiVoicesDir(const Settings& s);
// OpenD2K's own text of language `code` ("ru", "uk"): the game's assets/lang/<code>/text_<code>.tsv (installed / bundled
// with every build; the repository in development), else text_<code>.tsv in `extraDir` (the ru-ai download carries a
// copy of text_ru.tsv for builds before 0.0.6) ("" = none).
std::string findOwnText(const std::string& code, const std::string& extraDir = {});
// True when the image is the Russian PS1 disc with its speech banks.
bool ps1DiscIsRussian(const std::string& image);

// Builds the sources and resolves the selection. `ps1Override` = --ps1, `appMoviesDir` = the app's
// Movies folder (overridable with --game-data-root).
void applyLanguage(const Settings& s, const std::string& dataDir, const std::string& ps1Override = {},
                   const std::string& appMoviesDir = {});
const formats::lang::Resolved& activeLanguage();
const formats::lang::Sources& languageSources();
// The suffix of OpenD2K's localized campaign texts for the active TEXT language ("" English, "fr", "de", "es", "ru", "uk";
// Russian only when it can be drawn: Graphics: Original without Cyrillic bitmap fonts is English text already,
// formats::lang::resolve). formats::loadMissionIni(path, suffix), docs/campaign-localization.md.
std::string campaignTextSuffix();
std::string uiTextLanguage(const Settings& settings);

// Loaders in the active language:
// Text.UIB (or a mission's TextUib at `basePath`) with the language's values merged by key (for
// Russian: the Fargus text with the fixes overlay applied first, Settings::russianTextFixes).
// Pass an output code page for Unicode previews that can render the author's text directly.
formats::StringTable loadGameText(const std::string& dataDir, const std::string& basePath = {},
                                  int outputCodepage = 0);
// FONT.FNT (col = false) / FONTCOL.FNT (col = true) with the language's character map.
formats::Font loadGameFont(const std::string& dataDir, bool col, const std::string& missionData = {});
// UI_ENG.R16 or the language's ui_<lng>.r16.
std::string uiR16Path(const std::string& dataDir);
// The language's UI_GFX folder searched before data/UI_GFX ("" = none).
const std::string& uiGfxOverlayDir();

}  // namespace d2k::platform
