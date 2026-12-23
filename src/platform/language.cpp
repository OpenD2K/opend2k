#include "platform/language.hpp"

#include "formats/cyrillic_font.hpp"
#include "formats/io.hpp"
#include "formats/ps1_disc.hpp"
#include "platform/bundled_asset.hpp"
#include "platform/data_dir.hpp"
#include "platform/safe_fs.hpp"
#include "platform/settings.hpp"
#include "platform/user_data.hpp"
#include "render/art_pack.hpp"
#include "render/ttf_font.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>

namespace d2k::platform {

namespace fs = std::filesystem;
namespace lang = formats::lang;

namespace {

lang::Sources gSources;
lang::Resolved gResolved;

lang::Id idOr(const std::string& code, lang::Id def) {
    if (code.empty()) return def;
    const auto id = lang::fromCode(code);
    return id ? *id : def;
}

lang::OwnText readOwnText(const std::string& path, bool requireUtf8) {
    std::size_t size = 0;
    const std::unique_ptr<char, decltype(&SDL_free)> bytes(
        static_cast<char*>(SDL_LoadFile(path.c_str(), &size)), SDL_free);
    if (!bytes) throw std::runtime_error(SDL_GetError());
    const std::string text(bytes.get(), size);
    if (requireUtf8) {
        const char* next = text.data();
        std::size_t remaining = text.size();
        while (remaining > 0) {
            const char* start = next;
            const auto codepoint = SDL_StepUTF8(&next, &remaining);
            // SDL consumes a single byte for invalid input, and three bytes for an actual U+FFFD.
            if (codepoint == 0 || (codepoint == SDL_INVALID_UNICODE_CODEPOINT && next - start == 1))
                throw std::runtime_error("invalid UTF-8");
        }
    }
    return lang::parseOwnText(text);
}

// The data folder's own Text.UIB code page and whether its FONT.BIN maps Cyrillic (a Russian repack; formats/language.hpp
// isStockTextRussian / fontMapCyrillic). Cached per file (path, size, time): applyLanguage runs on every language change.
struct StockInfo {
    int textCodepage = 1252;
    bool fontsCyrillic = false;
    lang::Id language = lang::Id::English;  // lang::stockLanguage: a French / German / Spanish CD
};
StockInfo detectStock(const std::string& dataDir) {
    StockInfo info;
    if (dataDir.empty()) return info;
    using formats::findFileNoCase;
    const std::string text = findFileNoCase(findFileNoCase(dataDir, "UI_DATA"), "Text.UIB");
    const std::string bin = findFileNoCase(findFileNoCase(dataDir, "bin"), "FONT.BIN");
    auto stamp = [](const std::string& p) {
        std::error_code ec;
        if (p.empty()) return std::string();
        const auto size = fs::file_size(safefs::u8(p), ec);
        const auto time = fs::last_write_time(safefs::u8(p), ec).time_since_epoch().count();
        return p + "|" + std::to_string(ec ? 0 : size) + "|" + std::to_string(static_cast<long long>(time));
    };
    const std::string key = stamp(text) + "#" + stamp(bin);
    static std::mutex m;
    static std::map<std::string, StockInfo> cache;
    std::lock_guard lock(m);
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    try {
        if (!text.empty()) {
            const formats::StringTable table = formats::loadUib(text);
            if (lang::isStockTextRussian(table)) info.textCodepage = 1251;
            // A French / German / Spanish CD (docs/languages.md "Non-English CDs").
            info.language = lang::stockLanguage(table, dataDir);
            if (info.language != lang::Id::English)
                SDL_Log("Stock language: the data folder is the %s CD (Text.UIB %s, ui_%s.r16)", lang::englishName(info.language),
                        table.findNoCase("Language") ? ("Language=" + *table.findNoCase("Language")).c_str() : "by its words",
                        info.language == lang::Id::French ? "FRE" : info.language == lang::Id::German ? "GER" : "SPA");
        }
    } catch (const std::exception& e) {
        SDL_Log("Text.UIB %s: %s", text.c_str(), e.what());
    }
    if (!bin.empty()) {
        std::size_t size = 0;
        const std::unique_ptr<char, decltype(&SDL_free)> bytes(static_cast<char*>(SDL_LoadFile(bin.c_str(), &size)), SDL_free);
        if (bytes && size >= 256) {
            std::array<std::uint8_t, 256> map{};
            std::memcpy(map.data(), bytes.get(), 256);
            info.fontsCyrillic = lang::fontMapCyrillic(map);
        }
    }
    if (info.textCodepage == 1251 || info.fontsCyrillic)
        SDL_Log("Russian repack: the data folder's Text.UIB is %s, its fonts %s Cyrillic", info.textCodepage == 1251 ? "Russian (CP1251)" : "Latin",
                info.fontsCyrillic ? "have" : "lack");
    cache[key] = info;
    return info;
}

}  // namespace

std::string languageCode(const Settings& s) {
    // A French / German / Spanish CD's own language until the player picks one (languageChosen; a saved non-English pick
    // counts as chosen).
    if (!s.languageChosen && gSources.stockLanguage != lang::Id::English) return lang::code(gSources.stockLanguage);
    return s.language;
}

lang::Selection languageSelection(const Settings& s) {
    lang::Selection sel;
    const lang::Id base = idOr(languageCode(s), lang::Id::English);
    sel.text = idOr(s.languageText, base);
    sel.voices = idOr(s.languageVoices, base);
    sel.movies = idOr(s.languageMovies, base);
    sel.ruText = lang::ruTextFromCode(s.russianText).value_or(lang::RuText::Fixes);
    return sel;
}

namespace {
std::atomic<int> gAiVoicesGeneration{0};
}

void noteAiVoicesChanged() { ++gAiVoicesGeneration; }
int aiVoicesGeneration() { return gAiVoicesGeneration.load(); }

std::string languageKey(const Settings& s) {
    const int voicesGen = aiVoicesGeneration();  // (only after a download this run: keeps the preview cache keys)
    return s.language + "|" + s.languageText + "|" + s.languageVoices + "|" + s.languageMovies + "|" + s.translationDir + "|" + s.aiVoicesDir + "|" +
           s.ps1Image + "|" + s.russianText + (voicesGen ? "|voices" + std::to_string(voicesGen) : std::string());
}

std::string defaultTranslationDir(const std::string& dataDir) {
    if (dataDir.empty()) return {};
    // data -> "Dune 2000" -> its parent.
    const fs::path game = fs::path(dataDir).lexically_normal().parent_path();
    const fs::path parent = game.parent_path();
    std::error_code ec;
    for (const char* name : {"ru-pc", "ru_pc", "Russian"}) {
        const std::string p = formats::findFileNoCase(parent.string(), name);
        if (!p.empty() && fs::is_directory(p, ec)) return p;
    }
    return {};
}

std::string translationDir(const Settings& s, const std::string& dataDir) {
    return s.translationDir.empty() ? defaultTranslationDir(dataDir) : s.translationDir;
}

std::string defaultAiVoicesDir(const char* set) {
    if (const std::string p = portablePath(std::string("Voices/") + set); !p.empty()) return p;  // a portable build
    const std::string pref = prefPath();
    return pref.empty() ? std::string() : (fs::path(pref) / "Voices" / set).string();
}

std::string aiVoicesDir(const Settings& s) { return s.aiVoicesDir.empty() ? defaultAiVoicesDir() : s.aiVoicesDir; }

std::string findOwnText(const std::string& code, const std::string& extraDir) {
    std::error_code ec;
    auto file = [&](const fs::path& p) { return fs::is_regular_file(p, ec) && fs::file_size(p, ec) > 0; };
    const std::string name = "text_" + code + ".tsv";
    // 1. The game's own copy, assets/lang/<code> (installed with every build since 0.0.6; the repository in development
    //    builds, the app's Resources/assets when bundled): next to the executable / up to 5 parents, then the working
    //    directory. It is preferred over a download's copy, which may be older (docs/languages.md "Packaging").
    const fs::path rel = fs::path("assets") / "lang" / code / name;
    if (const char* base = SDL_GetBasePath()) {
        fs::path p = safefs::u8(base).lexically_normal();
        if (p.filename().empty()) p = p.parent_path();
        for (int up = 0; up < 6 && !p.empty(); ++up) {
            if (file(p / rel)) return safefs::toUtf8(p / rel);
            if (p == p.parent_path()) break;
            p = p.parent_path();
        }
    }
    if (const fs::path c = fs::current_path(ec) / rel; file(c)) return safefs::toUtf8(c);
#if defined(__ANDROID__)
    //    Android: an APK asset lang/<code>/text_<code>.tsv (android/app/build.gradle copyD2kAssets), which is no file:
    //    copied to <pref>/lang/<code>/ (rewritten when the APK's copy differs). Not in the adb command-line build
    //    (no Java VM for SDL's asset reads; data_dir.cpp).
    if (!std::getenv("D2K_ANDROID_CLI")) {
        std::size_t n = 0;
        if (void* data = SDL_LoadFile(("lang/" + code + "/" + name).c_str(), &n)) {
            const fs::path out = fs::path(prefPath()) / "lang" / code / name;
            bool same = false;
            if (std::size_t m = 0; void* old = SDL_LoadFile(out.string().c_str(), &m)) {
                same = m == n && std::memcmp(old, data, n) == 0;
                SDL_free(old);
            }
            fs::create_directories(out.parent_path(), ec);
            const bool ok = same || SDL_SaveFile(out.string().c_str(), data, n);
            SDL_free(data);
            if (ok && n) return safefs::toUtf8(out);
        }
    }
#endif
    // 2. A download that carries the text (the ru-ai voices: <ru-ai>/text_ru.tsv): only when the game has none.
    if (!extraDir.empty() && file(fs::path(extraDir) / name)) return safefs::toUtf8(fs::path(extraDir) / name);
    return {};
}

bool ps1DiscIsRussian(const std::string& image) {
    if (image.empty()) return false;
    static std::mutex m;
    static std::map<std::string, bool> cache;
    std::lock_guard lock(m);
    if (auto it = cache.find(image); it != cache.end()) return it->second;
    bool ru = false;
    formats::ps1::Disc d;
    formats::ps1::Disc::DirEntry mix;
    if (d.open(image) && d.find("DATA.MIX", mix)) {
        bool banks = false;
        const formats::ps1::FatEntry* text = nullptr;
        for (const auto& e : d.fat()) {
            if (e.xa) continue;
            std::string n = e.name;
            for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (n == "satr.dat") banks = true;
            if (n == "d2ktext.dat") text = &e;
        }
        if (banks && text && text->size < 1u << 20) {
            // d2ktext.dat: the Russian disc writes Russian with Latin look-alike codes for its
            // hacked font ("XAPKOHHEH" = ХАРКОННЕН); the English one says "HARKONNEN".
            const auto bytes = d.readForm1(mix.lba + text->sector, text->size);
            const std::string s(bytes.begin(), bytes.end());
            ru = s.find("XAPKOHHEH") != std::string::npos;
        }
    }
    cache[image] = ru;
    return ru;
}

void applyLanguage(const Settings& s, const std::string& dataDir, const std::string& ps1Override,
                   const std::string& appMoviesDir) {
    lang::Sources src;
    src.dataDir = dataDir;
    {
        const StockInfo stock = detectStock(dataDir);
        src.stockTextCodepage = stock.textCodepage;
        src.stockFontsCyrillic = stock.fontsCyrillic;
        src.stockLanguage = stock.language;
    }
    src.translation = lang::scanTranslation(translationDir(s, dataDir));
    // The Russian text fixes (docs/russian-translation-review.md): artpacks/lang/ru-fixes (the art
    // pack folders: pref path, next to the executable, the working directory) or <translation>/ru-fixes.
    {
        std::vector<std::string> roots = render::ArtPack::searchDirs();
        roots.push_back(src.translation.root);
        src.ruFixesDir = lang::findRuFixes(roots);
    }
    src.ps1Image = ps1Override.empty() ? s.ps1Image : ps1Override;
    src.aiVoicesRoot = aiVoicesDir(s);
    src.aiVoicesDir = lang::findAiVoices(src.aiVoicesRoot);
    src.ruOwnText = findOwnText("ru", src.aiVoicesRoot);
    src.ukOwnText = findOwnText("uk");
    src.nlOwnText = findOwnText("nl");
    src.ukVoicesDir = lang::findAiVoices(defaultAiVoicesDir("uk-ai"));
    src.zhVoicesDir = lang::findAiVoices(defaultAiVoicesDir("zh-ai"));
    src.nlVoicesDir = lang::findAiVoices(defaultAiVoicesDir("nl-ai"));
    if (const std::string pack = defaultAiVoicesDir("pl-ai"); !pack.empty()) {
        src.plVoicesDir = lang::findAiVoices(pack);
        src.plMovieDir = lang::findAiVoices((fs::path(pack) / "Movies").string());
        src.plEmperorDir = lang::findAiVoices((fs::path(pack) / "Emperor").string());
    }
    if (src.plEmperorDir.empty()) {
        if (const std::string camp = builtinCampaignsDir(); !camp.empty())
            src.plEmperorDir = lang::findAiVoices((fs::path(camp) / "emperor" / "voice" / "pl").string());
    }
    auto bundledUtf8 = [](const char* path) -> std::string {
        const auto text = findBundledAsset(path);
        if (!text.empty()) {
            try {
                if (!readOwnText(text, true).entries.empty()) return text;
                SDL_Log("Language text %s: no entries", text.c_str());
            } catch (const std::exception& e) {
                SDL_Log("Language text %s: %s", text.c_str(), e.what());
            }
        }
        return {};
    };
    if (render::TtfFont::hasChineseFont()) src.zhOwnText = bundledUtf8("assets/lang/zh-CN/text_zh-CN.tsv");
    src.plOwnText = bundledUtf8("assets/lang/pl/text_pl.tsv");
    src.ps1Russian = ps1DiscIsRussian(src.ps1Image);
    if (!dataDir.empty()) src.movieDirs.push_back((fs::path(dataDir).parent_path() / "movies").string());
    if (!appMoviesDir.empty()) src.movieDirs.push_back(appMoviesDir);
    if (const std::string p = portableMoviesDir(); !p.empty()) src.movieDirs.push_back(p);
    gSources = src;
    gResolved = lang::resolve(languageSelection(s), src);
    lang::setActiveCodepage(gResolved.codepage);
    // CP1251 text: the Fargus fonts, else the game's fonts with OpenD2K's own Cyrillic glyphs (loadGameFont).
    lang::setBitmapFontsCyrillic(gResolved.codepage == 1251);
    lang::setTranslitUkrainian(gResolved.sel.text == lang::Id::Ukrainian);
    SDL_Log("Language: text %s, voices %s, cutscenes %s%s%s%s%s%s%s", lang::code(gResolved.sel.text), lang::code(gResolved.sel.voices),
            lang::code(gResolved.sel.movies), src.translation.root.empty() ? "" : "; translation folder ",
            src.translation.root.c_str(), gResolved.textOverlayUib.empty() ? "" : "; text fixes ", gResolved.textOverlayUib.c_str(),
            gResolved.ownTextTsv.empty() ? "" : "; OpenD2K text ", gResolved.ownTextTsv.c_str());
    if ((gResolved.sel.voices == lang::Id::Russian && !src.aiVoicesDir.empty()) || (gResolved.sel.voices == lang::Id::Ukrainian && !src.ukVoicesDir.empty()) ||
        (gResolved.sel.voices == lang::Id::ChineseSimplified && !src.zhVoicesDir.empty()) ||
        (gResolved.sel.voices == lang::Id::Dutch && !src.nlVoicesDir.empty()) ||
        (gResolved.sel.voices == lang::Id::Polish && !src.plVoicesDir.empty()))
        SDL_Log("Language: AI voices %s", gResolved.voicesDir.c_str());
}

const lang::Resolved& activeLanguage() { return gResolved; }
const lang::Sources& languageSources() { return gSources; }
std::string campaignTextSuffix() { return lang::campaignSuffix(gResolved.sel.text); }

std::string uiTextLanguage(const Settings& settings) {
    // A Russian repack's stock text without a language pick: our labels in Russian too (formats/language.hpp uiLanguageFor).
    const auto text = lang::uiLanguageFor(languageSelection(settings).text, settings.languageChosen, gSources.stockTextRussian());
    if ((text == lang::Id::ChineseSimplified && gSources.zhOwnText.empty()) ||
        (text == lang::Id::Polish && gSources.plOwnText.empty()))
        return lang::code(lang::Id::English);
    return lang::code(text);
}

formats::StringTable loadGameText(const std::string& dataDir, const std::string& basePath, int outputCodepage) {
    using formats::findFileNoCase;
    const std::string ui = findFileNoCase(dataDir, "UI_DATA");
    const std::string textPath = ui.empty() ? std::string() : findFileNoCase(ui, "Text.UIB");
    formats::StringTable base;
    const std::string bp = basePath.empty() ? textPath : basePath;
    if (!bp.empty()) base = formats::loadUib(bp);
    const lang::Resolved& r = gResolved;
    const int cp = outputCodepage == 0 ? r.codepage : outputCodepage;
    // Text.UIB is Latin (CP1252), or CP1251 in a Russian repack (Sources::stockTextCodepage); a mission's own table may be
    // anything (formats/language.hpp detectCodepage). Its values are kept in the language's code page, so the
    // untranslated ones draw right with the language's font ("Grâce" not "Grвce" with the Cyrillic one).
    const int stockCp = gSources.stockTextCodepage;
    const int baseCp = basePath.empty() || basePath == textPath ? stockCp : lang::detectCodepage(base);
    lang::recodeValues(base, baseCp, cp);
    if (r.textUib.empty() && r.ownTextTsv.empty()) return base;
    try {
        formats::StringTable translated;
        if (!r.ownTextTsv.empty()) {
            // OpenD2K's own text: our values over the English Text.UIB (same keys, order and repeats), then merged
            // like a translation (a mission's own table gets only the keys equal to the English text).
            formats::StringTable english = textPath.empty() ? formats::StringTable{} : formats::loadUib(textPath);
            lang::recodeValues(english, stockCp, cp);
            translated = lang::applyOwnText(english, readOwnText(r.ownTextTsv, r.codepage == lang::kUtf8), cp);
            if (basePath.empty() || basePath == textPath) return lang::mergeTranslation(base, base, translated);
            return lang::mergeTranslation(base, english, translated);
        }
        translated = formats::loadUib(r.textUib);
        if (!r.textOverlayUib.empty()) {
            try {
                translated = lang::applyOverlay(translated, formats::loadUib(r.textOverlayUib));
            } catch (const std::exception& e) {
                SDL_Log("Language text fixes %s: %s", r.textOverlayUib.c_str(), e.what());
            }
        }
        lang::recodeValues(translated, r.codepage, cp);
        // The base table's English: Text.UIB itself, or (for a mission's own table) Text.UIB.
        if (basePath.empty() || basePath == textPath) return lang::mergeTranslation(base, base, translated);
        formats::StringTable english = textPath.empty() ? formats::StringTable{} : formats::loadUib(textPath);
        lang::recodeValues(english, stockCp, cp);  // compared with the recoded base values
        return lang::mergeTranslation(base, english, translated);
    } catch (const std::exception& e) {
        SDL_Log("Language text %s: %s", r.ownTextTsv.empty() ? r.textUib.c_str() : r.ownTextTsv.c_str(), e.what());
        return base;
    }
}

formats::Font loadGameFont(const std::string& dataDir, bool col) {
    using formats::findFileNoCase;
    const lang::Resolved& r = gResolved;
    std::string fnt = col ? r.fontColFnt : r.fontFnt;
    if (fnt.empty()) fnt = findFileNoCase(dataDir, col ? "FONTCOL.FNT" : "FONT.FNT");
    std::string bin = r.fontBin;
    if (bin.empty()) bin = findFileNoCase(findFileNoCase(dataDir, "bin"), "FONT.BIN");
    if (fnt.empty()) throw std::runtime_error(col ? "FONTCOL.FNT not found" : "FONT.FNT not found");
    formats::Font f = formats::loadFont(fnt, bin);
    // The Russian map draws 0x92 (CP1251 right quote, used as an apostrophe in the text) as a
    // space; draw it as the apostrophe.
    if (r.codepage == 1251 && f.charMap[0x92] == 0x20) f.charMap[0x92] = f.charMap[static_cast<unsigned char>('\'')];
    // CP1251 text with fonts that have no Cyrillic letters (no Fargus folder; Ukrainian): OpenD2K's own glyphs.
    if (r.codepage == 1251 && !r.bitmapCyrillic) formats::addOwnCyrillic(f, col);
    return f;
}

std::string uiR16Path(const std::string& dataDir) {
    if (!gResolved.uiR16.empty()) return gResolved.uiR16;
    return formats::findFileNoCase(dataDir, "UI_ENG.R16");
}

const std::string& uiGfxOverlayDir() { return gResolved.uiGfxDir; }

}  // namespace d2k::platform
