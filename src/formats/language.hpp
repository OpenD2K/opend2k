#pragma once
// Game languages: which of the player's files give the text, fonts, speech and cutscenes of each
// language, and the text encodings (docs/languages.md).
//
// Sources (all on the player's disk, loaded at runtime, never shipped):
//   English / French / German / Spanish — the Gruntmods data folder: UI_DATA/Text<Lng>.UIB,
//     FONT<Lng>.FNT / FONTCOL<Lng>.FNT / bin/FONT<Lng>.BIN, ui_<LNG>.r16 (sidebar art),
//     GAMESFX<Lng>/ (speech AUDs + SOUND.RS), movies *_<e|f|g|s>.VQA. This mirrors the community
//     patch's InitLanguage (dune2000.ini [Options] Language=Eng|Fre|Ger|Spa: "text%s.uib",
//     "font%s.fnt", "FontCol%s.fnt", "bin\font%s.bin", "GAMESFX%s", "Movies%s" when present) and
//     Setup__LoadUI_LanguageFile 0x460ec0 ("ui_%s.r16" with Text.UIB's "Language" value).
//   Russian (translation) — a Russian PC translation folder (e.g. game/ru-pc): the "Fargus" text
//     (Ui_data/Text.uib in CP1251, font.fnt / fontcol.fnt + Bin/Font.bin with Cyrillic glyphs, UI_gfx
//     title/button art), the "Stream" dub (GAMESFX/*.AUD) and its Russian-dubbed MOVIES/*_E.VQA.
//     Only text, fonts, art, speech and movies are used — never its old bin/ rules or maps.
//   Russian (PS1) — speech and cutscenes from the Russian PS1 disc image (formats/ps1_sound.hpp,
//     formats/ps1_str.hpp); text from the translation folder (the PS1 disc has only 192 strings).
//   Russian text "OpenD2K" — OpenD2K's own Russian text (assets/lang/ru/text_ru.tsv, UTF-8 key -> value, shipped
//     with the game since 0.0.6; the ru-ai voices download carries a copy for older builds): overlaid by key on the
//     English Text.UIB. Used with no translation folder (and when chosen); Graphics: Original draws it with OpenD2K's
//     own Cyrillic bitmap glyphs (formats/cyrillic_font.hpp) when the Fargus fonts are absent.
//   Ukrainian — text only: OpenD2K's own Ukrainian text (assets/lang/uk/text_uk.tsv, the same format as text_ru.tsv,
//     CP1251 covers і ї є ґ) over the English Text.UIB; English voices and cutscenes. No bitmap font has its letters, so
//     Graphics: Original shows English.
//   Russian ("ru"; "ru-ai" = Russian (AI voices) before 0.0.6) — always offered: the Russian text (OpenD2K's own, or the
//     translation's per the Russian text option), the speech from OpenD2K's generated AI voice set when present (the
//     optional ru-ai-voices download, or tools/voice/gen_ru_ai.py: <pref path>/Voices/ru-ai/GAMESFX/*.AUD, PC names;
//     docs/ai-voices.md), else / for lines it lacks English; the translation's Russian-dubbed movies, else English.
//   Polish (Polski) — UTF-8 text over Text.UIB. The Play font covers Polish letters in bitmap menus.
//     The optional pl-ai-voices pack adds stock and Emperor speech and Polish dialogue over English VQA movies.
//   Dutch (Nederlands) — OpenD2K's own Dutch text (assets/lang/nl/text_nl.tsv) over the English Text.UIB in CP1252.
//     The English bitmap fonts include its accents (ë é ï). Speech uses the Emperor's Dutch lines and the optional
//     nl-ai-voices pack for stock lines, with English fallback. Cutscenes use English.
//
// Text is kept as the bytes of the files: Latin text in CP1252 (Latin-1), Russian in CP1251. The
// bitmap fonts draw bytes through their FONT.BIN character map (formats/font.hpp), so a CP1251
// string needs the Cyrillic font + its map. Strings we write ourselves (UTF-8 literals, typed text)
// are converted with toCodepage().
//
// No SDL here: unit-tested by formats_test.

#include "formats/uib.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace d2k::formats::lang {

enum class Id { English, French, German, Spanish, RussianPs1, RussianPc, Russian, Ukrainian, ChineseSimplified, Dutch, Polish };
constexpr int kCount = 11;
// The order of the language lists: the plain Русский (always offered) before the entries that need the player's files.
constexpr std::array<Id, kCount> kAll = {Id::English, Id::French, Id::German, Id::Spanish, Id::Russian, Id::RussianPs1, Id::RussianPc,
                                        Id::Ukrainian, Id::ChineseSimplified, Id::Dutch, Id::Polish};

const char* code(Id id);                       // settings value: "en", "fr", "de", "es", "ru-ps1", "ru-pc", "ru", "uk", "zh-CN", "nl", "pl"
std::optional<Id> fromCode(const std::string& code);  // also "ua" = Ukrainian, "ru-ai" (before 0.0.6) = Russian
const char* nativeName(Id id);                 // UTF-8: "Français", "Русский (PS1)", ...
const char* englishName(Id id);                // ASCII: "French", "Russian (PS1)", ...
int codepageOf(Id textLanguage);               // 1252 (also Dutch), 1251 (Russian, Ukrainian) or UTF-8 (Simplified Chinese, Polish)
// The Russian languages: their text is the translation's (Fargus, + the fixes overlay).
bool isRussian(Id id);
// The file-name suffix of OpenD2K's own localized texts (campaigns/<name>/E1V1.<suffix>.ini): "" for English, "fr", "de", "es",
// "ru" (all the Russian languages), "uk", "zh-CN", "nl", "pl". docs/campaign-localization.md.
const char* campaignSuffix(Id id);
// The name as bytes for a font of `codepage`: the native name when it can be written in it,
// else the English one ("Русский (PS1)" in CP1251; "Russian (PS1)" for a Latin font).
std::string displayName(Id id, int codepage);

// ---- encodings ---------------------------------------------------------------------------
// UTF-8 -> CP1251 / CP1252 bytes (or UTF-8 unchanged). Unsupported characters are transliterated (é -> e in
// CP1251, Ж -> Zh in CP1252) or become '?'.
std::string toCodepage(const std::string& utf8, int codepage);
std::string toUtf8(const std::string& bytes, int codepage);
bool encodable(const std::string& utf8, int codepage);  // without transliteration
// Upper case of code page text (ASCII, Latin-1 accents / Cyrillic).
std::string upper(std::string s, int codepage);
// The code page of the text currently shown (set with the active language; default 1252).
int activeCodepage();
void setActiveCodepage(int cp);

// ---- per-source code pages ---------------------------------------------------------------
// Text from files that are not the active language's string table (community mission .ini
// names / briefings / [Text], their own TextUib, intel .txt, MultiplayerMaps.ini, Players/*.ini)
// has its own code page: Latin (CP1252) unless the file is UTF-8 or written in Russian. Such
// text is converted where it is loaded, never drawn as bytes of the active code page (that drew
// "Grâce" as "Grвce" with the Russian font).
constexpr int kUtf8 = 65001;
// Valid UTF-8 with at least one multi-byte character (pure ASCII is not "UTF-8" here).
bool isUtf8(const std::string& s);
// kUtf8 for UTF-8 text; 1251 when the letters are mostly CP1251 Cyrillic (0xC0..0xFF and ¸/¨
// outnumber the ASCII letters); else 1252.
int detectCodepage(const std::string& bytes);
// `bytes` in code page `cp` (kUtf8 = already UTF-8) as UTF-8.
std::string sourceToUtf8(const std::string& bytes, int cp);
// Decode the Text.UIB hard break (U+00AC) in the source encoding.
std::string expandUibBreaks(const std::string& text, int cp);
// `bytes` from code page `from` to code page `to` (either may be kUtf8); characters `to` lacks
// are transliterated (â -> a for CP1251).
std::string recode(const std::string& bytes, int from, int to);
// A string for a code-page bitmap font (FONT.FNT through its FONT.BIN map): UTF-8 text (our
// labels, the catalog's community text) is converted to `cp` (accented Latin letters fall back
// to the bare letter for the Cyrillic font); code page bytes stay as they are.
std::string forBitmapFont(const std::string& s, int cp);
// A string table's code page (detectCodepage over its values) / its values recoded in place.
int detectCodepage(const StringTable& t);
void recodeValues(StringTable& t, int from, int to);

// ---- Russian repacks (docs/languages.md "Russian repacks") ------------------------------
// Some Russian repacks replace the data folder's English UI_DATA/Text.UIB with a Russian one in CP1251 (and often
// FONT.FNT / bin/FONT.BIN with Cyrillic fonts). Such stock text is decoded as CP1251 whatever language is chosen.
// The stock Text.UIB is Russian: its values are mostly CP1251 Cyrillic (detectCodepage == 1251).
bool isStockTextRussian(const StringTable& stockText);
// A FONT.BIN character map draws CP1251 Cyrillic: each of А..я (0xC0..0xFF) has a glyph of its own (the Fargus map
// 0xC0..0xFF -> 128..191). The game's Latin map leaves several of these codes blank (0x20), so it does not.
bool fontMapCyrillic(const std::array<std::uint8_t, 256>& charMap);
// OpenD2K's own UI text language with the stock text: with a Russian stock text and no language chosen by the player
// (the settings default, never saved by a pick) Russian, so the screen is not half English; otherwise `chosen`.
Id uiLanguageFor(Id chosen, bool explicitChoice, bool stockRussian);

// ---- non-English original CDs (docs/languages.md "Non-English CDs") ---------------------
// A French / German / Spanish retail CD has plain file names: UI_DATA/Text.UIB in its language (CP1252), FONT.FNT,
// GAMESFX/ with its speech, ui_<FRE|GER|SPA>.r16 next to UI_ENG.R16 and *_<F|G|S>.VQA cutscenes. The language of such
// a stock Text.UIB: its "Language" value (the key Setup__LoadUI_LanguageFile 0x460ec0 builds "ui_%s.r16" from: ENG /
// FRE / GER / SPA), else (no or an unknown value) the most frequent of each language's common words in its values
// (textLanguageByWords). English for a Russian (CP1251) table and when nothing is clear.
Id stockTextLanguage(const StringTable& stockText);
// The common-word vote alone: English / French / German / Spanish when that language's short function words ("the",
// "le"/"les"/"des", "der"/"und", "el"/"los"...) occur at least 30 times and twice as often as any other's; else English.
Id textLanguageByWords(const StringTable& t);
// The data folder's stock language: stockTextLanguage(stockText) when it is French / German / Spanish AND the folder
// has that language's sidebar art ui_<LNG>.r16 (the original loads it from the same value); else English.
Id stockLanguage(const StringTable& stockText, const std::string& dataDir);

// ---- OpenD2K's own Russian text ----------------------------------------------------------
// Which Russian text the Russian entries use: the translation's (Fargus) text alone, with OpenD2K's fixes overlay,
// or OpenD2K's own text (text_ru.tsv over the English Text.UIB). Missing sources fall back (resolve()).
enum class RuText { Fargus, Fixes, OpenD2K };
const char* ruTextCode(RuText t);                        // settings value: "fargus", "fixes", "opend2k"
std::optional<RuText> ruTextFromCode(const std::string& code);

// text_ru.tsv: UTF-8 lines "key<TAB>value"; '#' starts a comment line; "key#n" = only the n-th occurrence (1-based)
// of a repeated key (CreditEntry), a plain key = every occurrence. Lines without a tab are ignored.
struct OwnText {
    struct Entry {
        std::string key;
        int occurrence = 0;  // 0 = every occurrence
        std::string value;   // UTF-8
    };
    std::vector<Entry> entries;
};
OwnText parseOwnText(const std::string& utf8);
// `english` (the English Text.UIB, values already in `codepage`) with our values converted to `codepage`. Keeps the
// table's order and size (mission messages index into it); keys we do not list, and keys the table lacks, are left
// as they are (nothing is appended).
StringTable applyOwnText(const StringTable& english, const OwnText& own, int codepage);

// Whether the bitmap fonts in use can draw Cyrillic: with CP1251 text always (the Fargus fonts, else OpenD2K's own
// glyphs added to the game's fonts, formats/cyrillic_font.hpp). Without it, CP1251 text drawn with a bitmap font is
// transliterated to Latin letters (render/text.cpp), never shown as Latin-1 accents. Set with the language.
bool bitmapFontsCyrillic();
void setBitmapFontsCyrillic(bool on);
// Ukrainian text: Cyrillic a code page lacks is transliterated by the Ukrainian national rules (г -> h, и -> y,
// і ї є ґ, word-start forms) instead of the Russian table. Set with the language.
void setTranslitUkrainian(bool on);

// ---- sources -----------------------------------------------------------------------------
// The parts found in a Russian translation folder (formats/language.cpp scanTranslation):
struct Translation {
    std::string root;
    std::string textDir;    // folder holding Ui_data/Text.uib + font.fnt ("" = none)
    std::string voicesDir;  // GAMESFX folder with the dubbed *.AUD ("" = none)
    std::string moviesDir;  // folder with *.VQA cutscenes ("" = none)
    bool any() const { return !textDir.empty() || !voicesDir.empty() || !moviesDir.empty(); }
};
// Looks (up to 4 levels deep) for "Ui_data/Text.uib" + "font.fnt", a "GAMESFX" folder with AUDs
// and a "MOVIES" folder with VQAs. Empty result when `root` is not a folder.
Translation scanTranslation(const std::string& root);

// The AI voice set's speech folder under `root` (e.g. <pref path>/Voices/ru-ai): "<root>/GAMESFX" when it
// holds AUDs, else `root` itself when it does ("" = none).
std::string findAiVoices(const std::string& root);

struct Sources {
    std::string dataDir;           // Gruntmods "Dune 2000/data"
    Translation translation;       // Russian PC translation (may be empty)
    std::string ruFixesDir;        // OpenD2K's Russian text fixes (a folder with Text.uib, CP1251) applied
                                   // over the translation's text ("" = none; findRuFixes)
    std::string ruOwnText;         // OpenD2K's own Russian text (text_ru.tsv shipped in assets/lang/ru, else the ru-ai
                                   // download's copy; "" = none; platform findOwnText)
    std::string ukOwnText;         // OpenD2K's own Ukrainian text (text_uk.tsv, "" = none)
    std::string ukVoicesDir;       // the Ukrainian AI voice set's GAMESFX folder (<pref>/Voices/uk-ai; "" = none)
    std::string zhVoicesDir;       // the Simplified Chinese AI voice set's GAMESFX folder (<pref>/Voices/zh-ai; "" = none)
    std::string zhOwnText;         // OpenD2K's bundled Simplified Chinese text (text_zh-CN.tsv, "" = none or no font)
    std::string nlOwnText;         // OpenD2K's own Dutch text (text_nl.tsv, "" = none)
    std::string nlVoicesDir;       // the Dutch AI voice set's GAMESFX folder (<pref>/Voices/nl-ai; "" = none)
    std::string ps1Image;          // PS1 disc image (.cue/.bin; "" = none)
    bool ps1Russian = false;       // the image is the Russian PS1 disc with speech banks
    std::string aiVoicesRoot;      // where the Russian AI voices are looked for (shown in hints; may not exist)
    std::string aiVoicesDir;       // their GAMESFX folder with AUDs ("" = none; findAiVoices)
    std::vector<std::string> movieDirs;  // folders searched for PC cutscenes (data/../movies, app Movies)
    // The data folder's own text and fonts (a Russian repack: isStockTextRussian / fontMapCyrillic).
    int stockTextCodepage = 1252;  // the code page of data/UI_DATA/Text.UIB: 1252, or 1251 for a Russian repack
    bool stockFontsCyrillic = false;  // data/bin/FONT.BIN maps CP1251 Cyrillic (a repack's Fargus-style fonts)
    bool stockTextRussian() const { return stockTextCodepage == 1251; }
    // The language of the data folder's plain files (a French / German / Spanish CD: stockLanguage): that language's
    // text, voices and sidebar art come from Text.UIB, GAMESFX/ and ui_<LNG>.r16, and it is the default language
    // while the player has not chosen one. English for the Gruntmods data and the US CD.
    Id stockLanguage = Id::English;
    std::string plOwnText;         // Polish text overlay (text_pl.tsv, UTF-8)
    std::string plVoicesDir;       // optional Polish speech in Voices/pl-ai/GAMESFX
    std::string plMovieDir;        // optional speech tracks for English VQAs
    std::string plEmperorDir;      // Voices/pl-ai/Emperor or bundled campaigns/emperor/voice/pl
};

// What a language can offer with the given sources. Missing parts fall back to English.
struct Availability {
    bool text = false, voices = false, movies = false;
    std::string needs;  // short hint when something is missing ("" = complete)
    bool any() const { return text || voices || movies; }
};
Availability availability(Id id, const Sources& s);

// The files of one selection (text / voices / cutscenes may come from different languages).
struct Selection {
    Id text = Id::English, voices = Id::English, movies = Id::English;
    RuText ruText = RuText::Fixes;  // Russian text: Fargus / Fargus + the fixes overlay (Sources::ruFixesDir) / OpenD2K's
};

struct Resolved {
    Selection sel;
    int codepage = 1252;
    // Text: the language's string table (merged over the base Text.UIB by key) and fonts.
    std::string textUib;     // "" = the base Text.UIB only
    std::string textOverlayUib;  // applied over textUib by key before the merge ("" = none): the
                                 // Russian text fixes (docs/russian-translation-review.md)
    std::string ownTextTsv;  // OpenD2K's own text (text_ru.tsv / text_uk.tsv / text_zh-CN.tsv / text_nl.tsv) instead of textUib ("" = none)
    RuText ruText = RuText::Fixes;  // the Russian text actually used (when sel.text is Russian)
    bool bitmapCyrillic = false;    // the bitmap fonts have Cyrillic glyphs (the Fargus fonts)
    std::string fontFnt, fontColFnt, fontBin;  // "" = the data folder's FONT.FNT / FONTCOL.FNT / bin/FONT.BIN
    std::string uiR16;       // ui_<lng>.r16 ("" = UI_ENG.R16)
    std::string uiGfxDir;    // folder searched before data/UI_GFX (Russian title / button art)
    // Speech: a GAMESFX-like folder searched first (AUDs, SOUND.RS) and/or the PS1 disc.
    std::string voicesDir;
    std::string emperorVoicesDir;  // optional Emperor speech outside the bundled languages
    std::string ps1Speech;   // PS1 image whose speech banks replace the PC speech ("" = none; voicesDir then
                             // holds the lines the disc lacks: the Russian PC dub)
    // Cutscenes: the language letter of the PC file names, folders searched first, PS1 first.
    char movieLetter = 'e';
    std::vector<std::string> movieDirs;
    std::string movieVoiceDir;     // optional speech-only AUDs and dialogue timings
    std::string ps1Movies;   // PS1 image preferred for movies ("" = PC files first)
};
// Unavailable parts fall back to English (text/voices) or to the default movie search.
Resolved resolve(const Selection& sel, const Sources& s);

// The base table with the values of `translated` for keys whose base value is `english`'s (all
// keys when base == english). Keeps the base table's order (mission messages index into it) and
// appends keys only the translation has. Empty `translated` keeps `base`.
// A key that occurs several times in the base table (CreditEntry, Barracks, "") takes the n-th
// translated value for its n-th occurrence when both tables have it equally often, else stays.
StringTable mergeTranslation(const StringTable& base, const StringTable& english, const StringTable& translated);

// `translated` with the values of `overlay` by key (every occurrence of the key; empty overlay
// values are ignored); keys only the overlay has are appended.
StringTable applyOverlay(const StringTable& translated, const StringTable& overlay);

// The Russian text fixes folder: the first "<root>/lang/ru-fixes" (or "<root>/ru-fixes") with a
// Text.uib, for each root in order ("" = none). Roots: the art pack folders, the translation folder.
std::string findRuFixes(const std::vector<std::string>& roots);

}  // namespace d2k::formats::lang
