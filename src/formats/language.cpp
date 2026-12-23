#include "formats/language.hpp"

#include "formats/io.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

namespace d2k::formats::lang {

namespace fs = std::filesystem;

namespace {

struct Info {
    Id id;
    const char* code;
    const char* native;
    const char* english;
    const char* suffix;  // Gruntmods file suffix ("Fre": TextFre.UIB, GAMESFXFre, ui_FRE.r16)
    char movie;          // cutscene file letter
};
constexpr Info kInfo[kCount] = {
    {Id::English, "en", "English", "English", "Eng", 'e'},
    {Id::French, "fr", "Fran\xC3\xA7" "ais", "French", "Fre", 'f'},
    {Id::German, "de", "Deutsch", "German", "Ger", 'g'},
    {Id::Spanish, "es", "Espa\xC3\xB1ol", "Spanish", "Spa", 's'},
    {Id::RussianPs1, "ru-ps1", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9 (PS1)", "Russian (PS1)", "Rus", 'e'},
    {Id::RussianPc, "ru-pc",
     "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9 (\xD0\xBF\xD0\xB5\xD1\x80\xD0\xB5\xD0\xB2\xD0\xBE\xD0\xB4)",
     "Russian (translation)", "Rus", 'e'},
    // The plain Russian entry (0.0.6; "ru-ai" before: Русский (AI, оригинальные голоса)): always offered with OpenD2K's own
    // shipped text, the AI voices when downloaded.
    {Id::Russian, "ru", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9", "Russian", "Rus", 'e'},
    {Id::Ukrainian, "uk", "\xD0\xA3\xD0\xBA\xD1\x80\xD0\xB0\xD1\x97\xD0\xBD\xD1\x81\xD1\x8C\xD0\xBA\xD0\xB0", "Ukrainian", "Ukr", 'e'},
    {Id::ChineseSimplified, "zh-CN", "简体中文", "Simplified Chinese", "", 'e'},
    {Id::Dutch, "nl", "Nederlands", "Dutch", "", 'e'},
    {Id::Polish, "pl", "Polski", "Polish", "", 'e'},
};
const Info& info(Id id) { return kInfo[static_cast<int>(id)]; }

// Bytes 0x80..0xFF -> Unicode (0 = undefined), generated from Python's cp1251 / cp1252 codecs.
constexpr std::uint16_t kCp1251[128] = {
    0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021, 0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
    0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0,      0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
    0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7, 0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
    0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7, 0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457,
    0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
    0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427, 0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
    0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
    0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447, 0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F,
};
constexpr std::uint16_t kCp1252[32] = {
    0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
    0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178,
};

std::uint32_t decodeByte(unsigned char b, int cp) {
    if (b < 0x80) return b;
    if (cp == 1251) return kCp1251[b - 0x80];
    if (b < 0xA0) return kCp1252[b - 0x80];
    return b;  // CP1252 0xA0..0xFF = Latin-1
}

int encodeChar(std::uint32_t u, int cp) {
    if (u < 0x80) return int(u);
    for (int b = 0x80; b < 0x100; ++b)
        if (decodeByte(static_cast<unsigned char>(b), cp) == u) return b;
    return -1;
}

// Transliteration for characters a code page lacks.
std::string translit(std::uint32_t u) {
    // Latin-1 letters -> base letter (for CP1251 fonts).
    static const char* const kLatin = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    if (u >= 0xC0 && u <= 0xFF) {
        if (u == 0xC6) return "AE";
        if (u == 0xE6) return "ae";
        if (u == 0xDF) return "ss";
        return std::string(1, kLatin[u - 0xC0]);
    }
    if (u == 0x0152) return "OE";
    if (u == 0x0153) return "oe";
    // Russian -> Latin (for CP1252 fonts).
    static const char* const kCyr[32] = {"A", "B", "V", "G", "D", "E", "Zh", "Z", "I", "J", "K", "L", "M", "N", "O", "P",
                                         "R", "S", "T", "U", "F", "Kh", "Ts", "Ch", "Sh", "Shch", "\"", "Y", "'", "E", "Yu", "Ya"};
    if (u >= 0x0410 && u <= 0x042F) return kCyr[u - 0x0410];
    if (u >= 0x0430 && u <= 0x044F) {
        std::string s = kCyr[u - 0x0430];
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }
    if (u == 0x0401) return "Yo";
    if (u == 0x0451) return "yo";
    if (u == 0x2018 || u == 0x2019) return "'";
    if (u == 0x201C || u == 0x201D || u == 0x00AB || u == 0x00BB) return "\"";
    if (u == 0x2013 || u == 0x2014) return "-";
    if (u == 0x2026) return "...";
    return "?";
}

bool gTranslitUkrainian = false;

bool isLetter(std::uint32_t u) {
    return (u < 0x80 && std::isalpha(int(u))) || (u >= 0xC0 && u <= 0x24F && u != 0xD7 && u != 0xF7) || (u >= 0x0400 && u <= 0x04FF);
}

// Ukrainian -> Latin, the national transliteration (Cabinet of Ministers resolution 55, 2010): Є Ї Й Ю Я are
// Ye Yi Y Yu Ya at the start of a word and ie i i iu ia elsewhere, Ь is dropped, "зг" is "zgh". nullopt: not Cyrillic.
std::optional<std::string> translitUk(std::uint32_t u, bool wordStart, std::uint32_t prev) {
    const bool up = (u >= 0x0410 && u <= 0x042F) || u == 0x0404 || u == 0x0406 || u == 0x0407 || u == 0x0490;
    const std::uint32_t l = u >= 0x0410 && u <= 0x042F ? u + 0x20 : u == 0x0490 ? 0x0491 : up ? u + 0x50 : u;
    static const char* const kUk[32] = {"a", "b", "v", "h", "d", "e", "zh", "z", "y", "", "k", "l", "m", "n", "o", "p",
                                        "r", "s", "t", "u", "f", "kh", "ts", "ch", "sh", "shch", "", "y", "", "e", "", ""};
    std::string t;
    switch (l) {
        case 0x0439: t = wordStart ? "y" : "i"; break;    // й
        case 0x044E: t = wordStart ? "yu" : "iu"; break;  // ю
        case 0x044F: t = wordStart ? "ya" : "ia"; break;  // я
        case 0x0454: t = wordStart ? "ye" : "ie"; break;  // є
        case 0x0457: t = wordStart ? "yi" : "i"; break;   // ї
        case 0x0456: t = "i"; break;                      // і
        case 0x0491: t = "g"; break;                      // ґ
        case 0x0433: t = prev == 0x0437 || prev == 0x0417 ? "gh" : "h"; break;  // г (зг -> zgh)
        default:
            if (l >= 0x0430 && l <= 0x044F) t = kUk[l - 0x0430];
            else return std::nullopt;
    }
    if (up && !t.empty()) t[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(t[0])));
    return t;
}

// UTF-8 decoding (invalid bytes become U+FFFD).
template <class F>
void forEachCodePoint(const std::string& s, F&& f) {
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        std::uint32_t u = 0xFFFD;
        int n = 1;
        if (c < 0x80) u = c;
        else if ((c & 0xE0) == 0xC0) { u = c & 0x1F; n = 2; }
        else if ((c & 0xF0) == 0xE0) { u = c & 0x0F; n = 3; }
        else if ((c & 0xF8) == 0xF0) { u = c & 0x07; n = 4; }
        if (n > 1) {
            if (i + std::size_t(n) > s.size()) { u = 0xFFFD; n = 1; }
            else
                for (int k = 1; k < n; ++k) {
                    const unsigned char d = static_cast<unsigned char>(s[i + std::size_t(k)]);
                    if ((d & 0xC0) != 0x80) { u = 0xFFFD; n = 1; break; }
                    u = (u << 6) | (d & 0x3F);
                }
        }
        f(u);
        i += std::size_t(n);
    }
}

void appendUtf8(std::string& out, std::uint32_t u) {
    if (u < 0x80) out += static_cast<char>(u);
    else if (u < 0x800) {
        out += static_cast<char>(0xC0 | (u >> 6));
        out += static_cast<char>(0x80 | (u & 0x3F));
    } else {
        out += static_cast<char>(0xE0 | (u >> 12));
        out += static_cast<char>(0x80 | ((u >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (u & 0x3F));
    }
}

int gActiveCodepage = 1252;

std::string lowerStr(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool isDir(const std::string& p) {
    std::error_code ec;
    return !p.empty() && fs::is_directory(p, ec);
}

// A sub-folder of `dir`, any case ("" when missing).
std::string subDir(const std::string& dir, const std::string& name) {
    const std::string p = findFileNoCase(dir, name);
    return isDir(p) ? p : std::string();
}

bool hasFileWithExt(const std::string& dir, const std::string& ext) {
    std::error_code ec;
    bool found = false;
    forEachDirEntry(dir, [&](const fs::directory_entry& e) {
        if (e.is_regular_file(ec) && e.file_size(ec) > 0 && lowerStr(e.path().extension().string()) == ext) found = true;
        return found;
    });
    return found;
}

// Any non-empty "<stem>_<letter>.vqa" in the folders.
bool hasMovies(const std::vector<std::string>& dirs, char letter) {
    const std::string tail = std::string("_") + letter + ".vqa";
    for (const std::string& d : dirs) {
        std::error_code ec;
        bool found = false;
        forEachDirEntry(d, [&](const fs::directory_entry& e) {
            if (!e.is_regular_file(ec) || e.file_size(ec) == 0) return false;
            const std::string n = lowerStr(e.path().filename().string());
            found = n.size() > tail.size() && n.compare(n.size() - tail.size(), tail.size(), tail) == 0;
            return found;
        });
        if (found) return true;
    }
    return false;
}

std::string gruntmodsText(const std::string& dataDir, Id id) {
    const std::string ui = subDir(dataDir, "UI_DATA");
    return ui.empty() ? std::string() : findFileNoCase(ui, std::string("Text") + info(id).suffix + ".UIB");
}

std::string gruntmodsVoices(const std::string& dataDir, Id id) { return subDir(dataDir, std::string("GAMESFX") + info(id).suffix); }

}  // namespace

const char* code(Id id) { return info(id).code; }
const char* nativeName(Id id) { return info(id).native; }
const char* englishName(Id id) { return info(id).english; }

std::optional<Id> fromCode(const std::string& c) {
    // Aliases: "ua" (the country code) = Ukrainian; "ru-ai" (the Russian AI-voices entry before 0.0.6) = Russian.
    std::string l = lowerStr(c);
    if (l == "ua") l = "uk";
    else if (l == "ru-ai") l = "ru";
    for (const Info& i : kInfo)
        if (l == lowerStr(i.code)) return i.id;  // ("zh-CN", "zh-cn")
    return std::nullopt;
}

bool isRussian(Id id) { return id == Id::RussianPs1 || id == Id::RussianPc || id == Id::Russian; }

const char* campaignSuffix(Id id) {
    switch (id) {
        case Id::French: return "fr";
        case Id::German: return "de";
        case Id::Spanish: return "es";
        case Id::Polish:
        case Id::ChineseSimplified: return code(id);
        case Id::English: return "";
        case Id::Ukrainian: return "uk";
        case Id::Dutch: return "nl";
        default: return "ru";
    }
}

int codepageOf(Id id) {
    if (id == Id::ChineseSimplified || id == Id::Polish) return kUtf8;
    return isRussian(id) || id == Id::Ukrainian ? 1251 : 1252;
}

std::string displayName(Id id, int cp) {
    const char* n = nativeName(id);
    return encodable(n, cp) ? toCodepage(n, cp) : std::string(englishName(id));
}

std::string toCodepage(const std::string& utf8, int cp) {
    if (cp == kUtf8) return utf8;
    std::vector<std::uint32_t> cps;
    forEachCodePoint(utf8, [&](std::uint32_t u) { cps.push_back(u); });
    auto upperCyr = [](std::uint32_t u) { return (u >= 0x0400 && u <= 0x042F) || u == 0x0490; };
    std::string out;
    for (std::size_t i = 0; i < cps.size(); ++i) {
        const std::uint32_t u = cps[i];
        const int b = encodeChar(u, cp);
        if (b >= 0) { out += static_cast<char>(b); continue; }
        const std::uint32_t prev = i ? cps[i - 1] : 0;
        const bool inWord = isLetter(prev) || prev == '\'' || prev == 0x2019 || prev == 0x02BC;
        const auto uk = gTranslitUkrainian ? translitUk(u, !inWord, prev) : std::nullopt;
        if (!uk) { out += translit(u); continue; }
        std::string t = *uk;
        // a word in capitals stays in capitals (ЩУКА -> SHCHUKA, not ShchUKA)
        if (t.size() > 1 && upperCyr(u) && ((i + 1 < cps.size() && upperCyr(cps[i + 1])) || upperCyr(prev)))
            for (char& c : t) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        out += t;
    }
    return out;
}

bool encodable(const std::string& utf8, int cp) {
    if (cp == kUtf8) return true;
    bool ok = true;
    forEachCodePoint(utf8, [&](std::uint32_t u) { ok = ok && encodeChar(u, cp) >= 0; });
    return ok;
}

std::string toUtf8(const std::string& bytes, int cp) {
    if (cp == kUtf8) return bytes;
    std::string out;
    for (unsigned char b : bytes) {
        const std::uint32_t u = decodeByte(b, cp);
        appendUtf8(out, u ? u : 0xFFFD);
    }
    return out;
}

std::string upper(std::string s, int cp) {
    if (cp == kUtf8) {
        // Each Polish letter and its capital take two bytes, so other UTF-8 sequences stay untouched.
        constexpr std::string_view lower = "ąćęłńóśźż", capitals = "ĄĆĘŁŃÓŚŹŻ";
        for (std::size_t i = 0; i + 1 < s.size(); ++i) {
            const auto lead = static_cast<unsigned char>(s[i]);
            if (lead < 0xC3 || lead > 0xC5) continue;
            const auto j = lower.find(std::string_view(s).substr(i, 2));
            if (j != lower.npos) s.replace(i, 2, capitals.substr(j, 2));
            ++i;
        }
    }
    for (auto& ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c >= 'a' && c <= 'z') ch = static_cast<char>(c - 32);
        else if (c >= 0xE0 && (cp == 1251 || (cp == 1252 && c != 0xF7 && c != 0xFF))) ch = static_cast<char>(c - 32);
        else if (cp == 1251 && c == 0xB8) ch = static_cast<char>(0xA8);                 // ё
    }
    return s;
}

int activeCodepage() { return gActiveCodepage; }
void setActiveCodepage(int cp) { gActiveCodepage = cp == 1251 || cp == kUtf8 ? cp : 1252; }

namespace {
bool gBitmapFontsCyrillic = false;
}
bool bitmapFontsCyrillic() { return gBitmapFontsCyrillic; }
void setTranslitUkrainian(bool on) { gTranslitUkrainian = on; }
void setBitmapFontsCyrillic(bool on) { gBitmapFontsCyrillic = on; }

const char* ruTextCode(RuText t) {
    switch (t) {
    case RuText::Fargus: return "fargus";
    case RuText::Fixes: return "fixes";
    case RuText::OpenD2K: return "opend2k";
    }
    return "fixes";
}

std::optional<RuText> ruTextFromCode(const std::string& code) {
    const std::string c = lowerStr(code);
    if (c == "fargus") return RuText::Fargus;
    if (c == "fixes") return RuText::Fixes;
    if (c == "opend2k" || c == "own") return RuText::OpenD2K;
    return std::nullopt;
}

OwnText parseOwnText(const std::string& utf8) {
    OwnText t;
    std::size_t pos = 0;
    if (utf8.rfind("\xEF\xBB\xBF", 0) == 0) pos = 3;  // BOM
    while (pos < utf8.size()) {
        std::size_t end = utf8.find('\n', pos);
        if (end == std::string::npos) end = utf8.size();
        std::string line = utf8.substr(pos, end - pos);
        pos = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const std::size_t tab = line.find('\t');
        if (tab == std::string::npos || tab == 0) continue;
        OwnText::Entry e;
        e.key = line.substr(0, tab);
        e.value = line.substr(tab + 1);
        if (const std::size_t h = e.key.rfind('#'); h != std::string::npos && h > 0 && h + 1 < e.key.size()) {
            const std::string n = e.key.substr(h + 1);
            if (std::all_of(n.begin(), n.end(), [](char c) { return c >= '0' && c <= '9'; }) && n.size() < 6) {
                e.occurrence = std::stoi(n);
                e.key.resize(h);
                if (e.occurrence <= 0) continue;
            }
        }
        t.entries.push_back(std::move(e));
    }
    return t;
}

StringTable applyOwnText(const StringTable& english, const OwnText& own, int codepage) {
    StringTable out = english;
    if (own.entries.empty()) return out;
    // key -> positions of its occurrences in the table.
    std::unordered_map<std::string, std::vector<std::size_t>> pos;
    for (std::size_t i = 0; i < out.entries.size(); ++i) pos[out.entries[i].first].push_back(i);
    for (const OwnText::Entry& e : own.entries) {
        const auto it = pos.find(e.key);
        if (it == pos.end()) continue;
        const std::string v = toCodepage(e.value, codepage);
        if (e.occurrence == 0) {
            for (std::size_t i : it->second) out.entries[i].second = v;
        } else if (static_cast<std::size_t>(e.occurrence) <= it->second.size()) {
            out.entries[it->second[static_cast<std::size_t>(e.occurrence) - 1]].second = v;
        }
    }
    return out;
}

bool isUtf8(const std::string& s) {
    bool multi = false;
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) { ++i; continue; }
        const int n = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        if (n == 0 || c == 0xC0 || c == 0xC1 || i + std::size_t(n) > s.size()) return false;
        for (int k = 1; k < n; ++k)
            if ((static_cast<unsigned char>(s[i + std::size_t(k)]) & 0xC0) != 0x80) return false;
        multi = true;
        i += std::size_t(n);
    }
    return multi;
}

int detectCodepage(const std::string& bytes) {
    if (isUtf8(bytes)) return kUtf8;
    std::size_t ascii = 0, cyr = 0;
    for (unsigned char c : bytes) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) ++ascii;
        else if (c >= 0xC0 || c == 0xA8 || c == 0xB8) ++cyr;
    }
    // French / German / Spanish text has a few accented letters among many ASCII ones; Russian
    // text is mostly 0xC0..0xFF.
    return cyr > 0 && cyr >= ascii ? 1251 : 1252;
}

std::string sourceToUtf8(const std::string& bytes, int cp) {
    return toUtf8(bytes, cp);
}

std::string expandUibBreaks(const std::string& text, int cp) {
    std::string expanded = text;
    const std::string marker = cp == kUtf8 ? "\xC2\xAC" : "\xAC";
    for (std::size_t pos = expanded.find(marker); pos != std::string::npos; pos = expanded.find(marker, pos + 1))
        expanded.replace(pos, marker.size(), 1, '\n');
    return expanded;
}

std::string recode(const std::string& bytes, int from, int to) {
    if (from == to) return bytes;
    bool ascii = true;
    for (unsigned char c : bytes) ascii = ascii && c < 0x80;
    if (ascii) return bytes;
    const std::string u = sourceToUtf8(bytes, from);
    return to == kUtf8 ? u : toCodepage(u, to);
}

std::string forBitmapFont(const std::string& s, int cp) { return isUtf8(s) ? toCodepage(s, cp) : s; }

int detectCodepage(const StringTable& t) {
    std::string all;
    for (const auto& [k, v] : t.entries) {
        all += v;
        all += ' ';
    }
    return detectCodepage(all);
}

bool isStockTextRussian(const StringTable& stockText) { return detectCodepage(stockText) == 1251; }

bool fontMapCyrillic(const std::array<std::uint8_t, 256>& charMap) {
    bool used[256] = {};
    for (int c = 0xC0; c <= 0xFF; ++c) {
        const std::uint8_t g = charMap[std::size_t(c)];
        if (g == 0x20 || g == 0 || used[g]) return false;  // blank or shared with another letter
        used[g] = true;
    }
    // ASCII letters keep their own glyphs (a map of only Cyrillic would not be a game font).
    for (int c = 'A'; c <= 'Z'; ++c)
        if (used[charMap[std::size_t(c)]]) return false;
    return true;
}

Id uiLanguageFor(Id chosen, bool explicitChoice, bool stockRussian) {
    return stockRussian && !explicitChoice ? Id::Russian : chosen;
}

Id textLanguageByWords(const StringTable& t) {
    // Short function words that are common in one language and rare in the others (game text: briefings, messages,
    // option labels). Words that two of them share ("a", "de", "en", "la", "die"...) are left out.
    static const std::array<std::pair<Id, std::array<const char*, 8>>, 4> kWords = {{
        {Id::English, {"the", "and", "you", "your", "of", "to", "is", "with"}},
        {Id::French, {"le", "les", "des", "du", "et", "vous", "votre", "est"}},
        {Id::German, {"der", "und", "das", "ist", "nicht", "mit", "sie", "den"}},
        {Id::Spanish, {"el", "los", "las", "del", "y", "su", "por", "para"}},
    }};
    std::array<int, 4> score{};
    auto vote = [&](const std::string& w) {
        for (std::size_t i = 0; i < kWords.size(); ++i)
            for (const char* k : kWords[i].second)
                if (w == k) ++score[i];
    };
    for (const auto& [k, v] : t.entries) {
        std::string w;
        for (unsigned char c : v + " ") {
            // CP1252 letters: ASCII and the Latin-1 accents (0xC0..0xFF except × ÷); everything else ends a word.
            const bool letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xC0 && c != 0xD7 && c != 0xF7);
            if (letter) w += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
            else if (!w.empty()) {
                vote(w);
                w.clear();
            }
        }
    }
    std::size_t best = 0;
    for (std::size_t i = 1; i < score.size(); ++i)
        if (score[i] > score[best]) best = i;
    for (std::size_t i = 0; i < score.size(); ++i)
        if (i != best && score[best] < 2 * score[i]) return Id::English;
    return score[best] >= 30 ? kWords[best].first : Id::English;
}

Id stockTextLanguage(const StringTable& stockText) {
    if (stockText.entries.empty() || detectCodepage(stockText) == 1251) return Id::English;  // (a Russian repack)
    if (const std::string* v = stockText.findNoCase("Language")) {
        std::string value;
        for (unsigned char c : *v)
            if (c > ' ') value += static_cast<char>(std::toupper(c));
        for (Id id : {Id::English, Id::French, Id::German, Id::Spanish}) {
            std::string suf = info(id).suffix;
            for (char& c : suf) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (value == suf) return id;
        }
    }
    return textLanguageByWords(stockText);
}

Id stockLanguage(const StringTable& stockText, const std::string& dataDir) {
    const Id id = stockTextLanguage(stockText);
    if (id != Id::French && id != Id::German && id != Id::Spanish) return Id::English;
    std::string lng = info(id).suffix;
    for (char& c : lng) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return findFileNoCase(dataDir, "ui_" + lng + ".r16").empty() ? Id::English : id;
}

void recodeValues(StringTable& t, int from, int to) {
    if (from == to) return;
    for (auto& [k, v] : t.entries) v = recode(v, from, to);
}

Translation scanTranslation(const std::string& root) {
    Translation t;
    if (!isDir(root)) return t;
    t.root = root;
    std::function<void(const fs::path&, int)> walk = [&](const fs::path& dir, int depth) {
        const std::string d = dir.string();
        const std::string name = lowerStr(dir.filename().string());
        if (t.textDir.empty()) {
            const std::string ui = subDir(d, "Ui_data");
            if (!ui.empty() && !findFileNoCase(ui, "Text.uib").empty() && !findFileNoCase(d, "font.fnt").empty()) t.textDir = d;
        }
        if (t.voicesDir.empty() && name == "gamesfx" && hasFileWithExt(d, ".aud")) t.voicesDir = d;
        if (t.moviesDir.empty() && name == "movies" && hasFileWithExt(d, ".vqa")) t.moviesDir = d;
        if (depth >= 4) return;
        std::error_code ec;
        std::vector<fs::path> subs;
        forEachDirEntry(dir, [&](const fs::directory_entry& e) {
            if (e.is_directory(ec)) subs.push_back(e.path());
        });
        std::sort(subs.begin(), subs.end());
        for (const auto& s : subs) walk(s, depth + 1);
    };
    walk(fs::path(root), 0);
    return t;
}

std::string findAiVoices(const std::string& root) {
    if (!isDir(root)) return {};
    if (const std::string g = subDir(root, "GAMESFX"); !g.empty() && hasFileWithExt(g, ".aud")) return g;
    return hasFileWithExt(root, ".aud") ? root : std::string();
}

Availability availability(Id id, const Sources& s) {
    Availability a;
    switch (id) {
    case Id::English:
        a.text = !s.dataDir.empty();
        a.voices = !s.dataDir.empty();
        a.movies = true;
        // A French / German / Spanish CD has no English text or speech: English keeps the CD's (only the sidebar art and
        // OpenD2K's own labels are English).
        if (s.stockLanguage != Id::English)
            a.needs = std::string("the game data is the ") + englishName(s.stockLanguage) + " CD: its text and voices stay " +
                      englishName(s.stockLanguage);
        break;
    case Id::ChineseSimplified:
        // Voices as Ukrainian: the Chinese AI set (zhVoicesDir) when present, file by file, else the English speech;
        // the Emperor announcer and replies are Chinese either way (campaigns/emperor/voice/zh-CN, SoundBank).
        a.text = !s.zhOwnText.empty();
        a.voices = a.text;
        break;
    case Id::French:
    case Id::German:
    case Id::Spanish:
        // The Gruntmods files (TextFre.UIB, GAMESFXFre), or the plain files of a CD in this language (stockLanguage).
        a.text = !gruntmodsText(s.dataDir, id).empty() || (s.stockLanguage == id && !s.dataDir.empty());
        a.voices = !gruntmodsVoices(s.dataDir, id).empty() || (s.stockLanguage == id && !subDir(s.dataDir, "GAMESFX").empty());
        a.movies = hasMovies(s.movieDirs, info(id).movie);
        if (!a.text || !a.voices) a.needs = "needs the Gruntmods data (Text" + std::string(info(id).suffix) + ".UIB, GAMESFX" + info(id).suffix + ")";
        else if (!a.movies) a.needs = std::string("no ") + englishName(id) + " cutscenes (English ones play)";
        break;
    case Id::RussianPc:
        // OpenD2K's own text counts only with the folder: without it this entry is not offered (plain Русский is).
        a.text = !s.translation.textDir.empty() || (s.translation.any() && !s.ruOwnText.empty());
        a.voices = !s.translation.voicesDir.empty();
        a.movies = !s.translation.moviesDir.empty();
        if (!a.any()) a.needs = "needs the Russian translation folder (ru-pc)";
        else if (!a.text) a.needs = "no Russian text in the translation folder";
        else if (!a.voices) a.needs = "no Russian voices in the translation folder";
        break;
    case Id::RussianPs1:
        a.voices = s.ps1Russian;
        a.movies = s.ps1Russian;
        a.text = !s.translation.textDir.empty() || (s.ps1Russian && !s.ruOwnText.empty());  // (as Русский (перевод))
        if (!s.ps1Russian) a.needs = "needs the Russian PS1 disc image";
        else if (!a.text) a.needs = "text needs the Russian translation folder (ru-pc)";
        break;
    case Id::Russian:
        // Always offered (0.0.6): OpenD2K's own text (text_ru.tsv, shipped with the game) or the translation folder's
        // text (the Russian text option). Voices as Ukrainian: the Russian AI set (aiVoicesDir, the optional
        // ru-ai-voices download) when present, else the English speech; it counts as a voice language either way, so
        // the Emperor announcer and replies are Russian (campaigns/emperor/voice/ru, SoundBank). Cutscenes: the
        // translation folder's Russian-dubbed ones when present, else English.
        a.text = !s.translation.textDir.empty() || !s.ruOwnText.empty();
        a.voices = a.text || !s.aiVoicesDir.empty();
        a.movies = !s.translation.moviesDir.empty();
        // (No hint without the AI voices: they are optional, like the Ukrainian set; the Original Language page names
        // their folder and the download.)
        if (!a.text) a.needs = "no Russian text (assets/lang/ru/text_ru.tsv)";
        break;
    case Id::Polish:
        a.text = !s.plOwnText.empty();
        a.voices = !s.plVoicesDir.empty() || !s.plEmperorDir.empty();
        a.movies = !s.plMovieDir.empty();
        if (!a.text) a.needs = "no Polish text (assets/lang/pl/text_pl.tsv)";
        break;
    case Id::Dutch:
        // The bundled Dutch text enables the Emperor's Dutch speech. Stock lines use the optional AI pack.
        a.text = !s.nlOwnText.empty();
        a.voices = a.text;
        if (!a.text) a.needs = "no Dutch text (assets/lang/nl/text_nl.tsv)";
        break;
    case Id::Ukrainian:
        // OpenD2K's own text_uk.tsv. Voices: the Ukrainian AI set (ukVoicesDir) when present, file by file, else the
        // English speech; the Emperor announcer is Ukrainian either way (campaigns/emperor/voice/uk, SoundBank).
        // Cutscenes: English.
        a.text = !s.ukOwnText.empty();
        a.voices = a.text;
        if (!a.text) a.needs = "no Ukrainian text (assets/lang/uk/text_uk.tsv)";
        break;
    }
    return a;
}

Resolved resolve(const Selection& sel, const Sources& s) {
    Resolved r;
    r.sel = sel;
    // Text + fonts.
    const Availability at = availability(sel.text, s);
    // A Russian entry whose source is gone (no translation folder / PS1 disc any more) keeps Russian text: plain Русский.
    const Id text = at.text ? sel.text : isRussian(sel.text) && availability(Id::Russian, s).text ? Id::Russian : Id::English;
    r.sel.text = text;
    r.codepage = codepageOf(text);
    if (isRussian(text)) {
        const std::string& d = s.translation.textDir;
        const std::string fargus = findFileNoCase(subDir(d, "Ui_data"), "Text.uib");
        // The game's fonts with Cyrillic glyphs exist only in the translation folder (Fargus); OpenD2K's text uses them
        // too when present.
        r.fontFnt = findFileNoCase(d, "font.fnt");
        r.fontColFnt = findFileNoCase(d, "fontcol.fnt");
        r.fontBin = findFileNoCase(subDir(d, "Bin"), "Font.bin");
        r.bitmapCyrillic = !r.fontFnt.empty() && !r.fontBin.empty();
        // Which text: the chosen one, else whichever exists (no Fargus folder -> OpenD2K's own).
        RuText rt = sel.ruText;
        if (rt != RuText::OpenD2K && fargus.empty()) rt = RuText::OpenD2K;
        if (rt == RuText::OpenD2K && s.ruOwnText.empty()) rt = RuText::Fixes;
        r.ruText = rt;
        if (rt == RuText::OpenD2K) r.ownTextTsv = s.ruOwnText;
        else r.textUib = fargus;
        if (rt == RuText::Fixes && !r.textUib.empty() && !s.ruFixesDir.empty())
            r.textOverlayUib = findFileNoCase(s.ruFixesDir, "Text.uib");
        // (Its UI_gfx has no Russian art — English Easy/Normal/Hard, the plain title without the
        // Gruntmods credit — so data/UI_GFX stays; uiGfxDir remains for translations that have some.)
        // The Gruntmods data has a Russian sidebar art file too (Setup__LoadUI_LanguageFile "ui_%s.r16").
        r.uiR16 = findFileNoCase(s.dataDir, "UI_RUS.R16");
        // Without the Fargus fonts the bitmap fonts (Graphics: Original) get OpenD2K's own Cyrillic glyphs
        // (formats/cyrillic_font.hpp, added by platform::loadGameFont), unless the data folder's own fonts are a
        // Russian repack's Cyrillic ones.
        if (!r.bitmapCyrillic && s.stockFontsCyrillic) {
            r.fontFnt.clear();
            r.fontColFnt.clear();
            r.fontBin.clear();
            r.bitmapCyrillic = true;
        }
    } else if (text == Id::English && s.stockTextRussian()) {
        // A Russian repack: the data folder's "English" Text.UIB is Russian (CP1251). There is no English text to show,
        // so it is decoded as what it is and drawn with Cyrillic glyphs (the repack's fonts when they have them, else
        // OpenD2K's own; docs/languages.md "Russian repacks").
        r.codepage = 1251;
        r.bitmapCyrillic = s.stockFontsCyrillic;
    } else if (text == Id::Ukrainian) {
        // English fonts and sidebar art; Graphics: Original draws the Ukrainian letters with OpenD2K's own Cyrillic
        // bitmap glyphs (formats/cyrillic_font.hpp).
        r.ownTextTsv = s.ukOwnText;
    } else if (text == Id::Polish) {
        r.ownTextTsv = s.plOwnText;
    } else if (text == Id::Dutch) {
        // CP1252 with the English fonts and sidebar art: the game's English FONT.BIN maps the Latin-1 accents (ë é ï ...)
        // to glyphs (the French / German / Spanish fonts are the same files), so Graphics: Original draws Dutch as is.
        r.ownTextTsv = s.nlOwnText;
    } else if (text == Id::ChineseSimplified) {
        // UTF-8 text (codepageOf = kUtf8): the bitmap fonts keep their Latin glyphs, the Chinese characters are drawn
        // with Noto Sans SC over them (render::TtfFont::needsBitmapFallback, render/text.cpp, classic_sidebar.cpp).
        r.ownTextTsv = s.zhOwnText;
    } else if (text != Id::English) {
        // The Gruntmods files (TextFre.UIB, FONTFre.FNT...), else (a CD in this language, stockLanguage) the plain
        // Text.UIB and fonts, which are this language's: textUib / fonts stay "" = the data folder's own.
        const std::string suf = info(text).suffix;
        r.textUib = gruntmodsText(s.dataDir, text);
        r.fontFnt = findFileNoCase(s.dataDir, "FONT" + suf + ".FNT");
        r.fontColFnt = findFileNoCase(s.dataDir, "FONTCOL" + suf + ".FNT");
        r.fontBin = findFileNoCase(subDir(s.dataDir, "bin"), "FONT" + suf + ".BIN");
        std::string lng = suf;
        for (char& c : lng) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        r.uiR16 = findFileNoCase(s.dataDir, "ui_" + lng + ".r16");
    }
    // Speech.
    const Availability av = availability(sel.voices, s);
    const Id voices = av.voices ? sel.voices : Id::English;
    r.sel.voices = voices;
    if (voices == Id::RussianPc) r.voicesDir = s.translation.voicesDir;
    // The AI set alone: lines it lacks play in English (SoundBank's next folders), never the Stream dub. No set: English.
    else if (voices == Id::Russian) r.voicesDir = s.aiVoicesDir.empty() ? gruntmodsVoices(s.dataDir, Id::English) : s.aiVoicesDir;
    else if (voices == Id::Ukrainian) r.voicesDir = s.ukVoicesDir.empty() ? gruntmodsVoices(s.dataDir, Id::English) : s.ukVoicesDir;
    else if (voices == Id::ChineseSimplified)
        r.voicesDir = s.zhVoicesDir.empty() ? gruntmodsVoices(s.dataDir, Id::English) : s.zhVoicesDir;
    else if (voices == Id::Dutch)
        r.voicesDir = s.nlVoicesDir.empty() ? gruntmodsVoices(s.dataDir, Id::English) : s.nlVoicesDir;
    else if (voices == Id::Polish) {
        r.voicesDir = s.plVoicesDir.empty() ? gruntmodsVoices(s.dataDir, Id::English) : s.plVoicesDir;
        r.emperorVoicesDir = s.plEmperorDir;
    } else if (voices == Id::RussianPs1) {
        r.ps1Speech = s.ps1Image;
        // Lines the disc lacks (campaign-map briefings, game saved/loaded, Ordos saboteur): the
        // Russian PC dub when present, else English.
        r.voicesDir = s.translation.voicesDir;
    }
    else {
        r.voicesDir = gruntmodsVoices(s.dataDir, voices);
        // A CD in this language: its plain GAMESFX folder is this language's speech.
        if (r.voicesDir.empty() && voices != Id::English && voices == s.stockLanguage) r.voicesDir = subDir(s.dataDir, "GAMESFX");
    }
    // Cutscenes.
    const bool fallback = sel.movies == Id::ChineseSimplified ||
                          (sel.movies == Id::Polish && s.plMovieDir.empty());
    const Id movies = fallback ? Id::English : sel.movies;
    if (movies == Id::Polish) r.movieVoiceDir = s.plMovieDir;
    r.sel.movies = movies;
    r.movieLetter = info(movies).movie;
    if ((movies == Id::RussianPc || movies == Id::Russian) && !s.translation.moviesDir.empty())
        r.movieDirs.push_back(s.translation.moviesDir);
    if (movies == Id::RussianPs1 && s.ps1Russian) r.ps1Movies = s.ps1Image;
    return r;
}

namespace {

void appendKey(StringTable& t, const std::string& k, const std::string& v) {
    t.index.emplace(k, t.entries.size());
    t.lowerIndex.emplace(lowerStr(k), t.entries.size());
    t.entries.emplace_back(k, v);
}

// key -> the values of all its occurrences, in file order.
std::unordered_map<std::string, std::vector<const std::string*>> occurrences(const StringTable& t) {
    std::unordered_map<std::string, std::vector<const std::string*>> m;
    for (const auto& [k, v] : t.entries) m[k].push_back(&v);
    return m;
}

}  // namespace

StringTable mergeTranslation(const StringTable& base, const StringTable& english, const StringTable& translated) {
    if (translated.entries.empty()) return base;
    StringTable out = base;
    const auto tOcc = occurrences(translated);
    const auto bOcc = occurrences(base);
    const bool standardTable = &base == &english;
    const auto eOcc = standardTable ? decltype(occurrences(english)){} : occurrences(english);
    std::unordered_map<std::string, std::size_t> seen;
    for (auto& [k, v] : out.entries) {
        const std::size_t n = seen[k]++;
        if (k == "VersionNumber" || k == "Language") continue;  // the data's version ("V 1.06"), not the translation's
        const auto t = tOcc.find(k);
        if (t == tOcc.end()) continue;  // missing in the translation: keep (English)
        // Repeated keys (the credits are 348 x "CreditEntry"): positional, and only when both
        // tables repeat the key equally often; otherwise every line would get the first value.
        const std::size_t nb = bOcc.at(k).size();
        if (nb > 1 && t->second.size() != nb) continue;
        const std::string& tv = *t->second[nb > 1 ? n : 0];
        if (tv.empty() && !v.empty()) continue;  // empty in the translation: keep
        const auto e = eOcc.find(k);
        // With a mission-specific table, compare the same occurrence. If the count changed,
        // we cannot know which original occurrence the mission author kept.
        if (standardTable || (e != eOcc.end() && e->second.size() == nb && *e->second[n] == v)) v = tv;
    }
    for (const auto& [k, v] : translated.entries)
        if (!out.index.count(k)) appendKey(out, k, v);
    return out;
}

StringTable applyOverlay(const StringTable& translated, const StringTable& overlay) {
    if (overlay.entries.empty()) return translated;
    StringTable out = translated;
    for (auto& [k, v] : out.entries)
        if (const std::string* o = overlay.find(k); o && !o->empty()) v = *o;
    for (const auto& [k, v] : overlay.entries)
        if (!v.empty() && !out.index.count(k)) appendKey(out, k, v);
    return out;
}

std::string findRuFixes(const std::vector<std::string>& roots) {
    for (const auto& root : roots) {
        if (root.empty()) continue;
        for (const std::string& d : {subDir(subDir(root, "lang"), "ru-fixes"), subDir(root, "ru-fixes")})
            if (!d.empty() && !findFileNoCase(d, "Text.uib").empty()) return d;
    }
    return {};
}

}  // namespace d2k::formats::lang
