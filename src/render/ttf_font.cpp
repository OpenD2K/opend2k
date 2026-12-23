#include "render/ttf_font.hpp"

#include "formats/language.hpp"
#include "formats/sha256.hpp"
#include "platform/bundled_asset.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wsign-compare"
#pragma clang diagnostic ignored "-Wimplicit-fallthrough"
#pragma clang diagnostic ignored "-Wcast-qual"
#pragma clang diagnostic ignored "-Wunused-parameter"
#endif
#include "../../third_party/stb/stb_truetype.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace d2k::render {

namespace {
constexpr int kAtlasSize = 1024;

bool hangul(std::uint32_t cp) {
    return (cp >= 0xAC00 && cp <= 0xD7A3) || (cp >= 0x1100 && cp <= 0x11FF) ||
           (cp >= 0x3130 && cp <= 0x318F) || (cp >= 0xA960 && cp <= 0xA97F) ||
           (cp >= 0xD7B0 && cp <= 0xD7FF) || (cp >= 0xFFA0 && cp <= 0xFFDC);
}

bool cjk(std::uint32_t cp) {
    return hangul(cp) || (cp >= 0x3000 && cp <= 0x30FF) || (cp >= 0x3400 && cp <= 0x9FFF) ||
           (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFF00 && cp <= 0xFFEF) ||
           (cp >= 0x20000 && cp <= 0x323AF);
}

// The bundled Noto Sans SC (assets/lang/zh-CN, platform/bundled_asset.hpp), a subset made by tools/make_zh_font_subset.py
// (all of GB2312 + every character of our Chinese texts; 2.5 MB instead of 10.1 MB). Its size and SHA-256 are pinned:
// stb_truetype does not bounds-check damaged font data.
constexpr const char* kChineseFontPath = "assets/lang/zh-CN/NotoSansSC-Regular.ttf";
constexpr std::int64_t kChineseFontSize = 2466452;
constexpr const char* kChineseFontSha256 = "194f6cbeaff56e598ac489608e26bf1027f0616589f951a901985890c499a5a2";

// Rebuild with tools/make_ko_font_subset.py.
constexpr const char* kKoreanFontPath = "assets/lang/ko-KR/NotoSansKR-Regular.ttf";
constexpr std::int64_t kKoreanFontSize = 2697068;
constexpr const char* kKoreanFontSha256 = "67f9ccc82e55e20058b258628589dce51efdac7991b49f1d92f359d03ab763c6";

const std::string& koreanFontPath() {
    static const std::string path = platform::findBundledAsset(kKoreanFontPath);
    return path;
}

const std::string& chineseFontPath() {
    static const std::string path = platform::findBundledAsset(kChineseFontPath);
    return path;
}

// Load each subset on demand, including names and chat in other interface languages.
const stbtt_fontinfo* fallbackFont(std::uint32_t cp) {
    struct FontAsset {
        stbtt_fontinfo font{};
        std::unique_ptr<void, decltype(&SDL_free)> bytes{nullptr, SDL_free};
        bool ok = false;
        FontAsset(const std::string& path, const char* digest) {
            if (path.empty()) return;
            std::size_t size = 0;
            bytes.reset(SDL_LoadFile(path.c_str(), &size));
            const auto* data = static_cast<const unsigned char*>(bytes.get());
            if (data && formats::Sha256::hex(data, size) == digest)
                ok = stbtt_InitFont(&font, data, stbtt_GetFontOffsetForIndex(data, 0)) != 0;
            if (!ok) {
                SDL_Log("Could not load bundled font: %s", path.c_str());
                bytes.reset();
            }
        }
    };
    if (hangul(cp)) {
        static const FontAsset korean(koreanFontPath(), kKoreanFontSha256);
        return korean.ok ? &korean.font : nullptr;
    }
    static const FontAsset source(chineseFontPath(), kChineseFontSha256);
    return source.ok ? &source.font : nullptr;
}

}  // namespace

struct TtfFont::Info {
    stbtt_fontinfo f;
};

TtfFont::TtfFont(SDL_Renderer* r, const unsigned char* data, std::size_t size) : r_(r), info_(std::make_unique<Info>()) {
    ok_ = data && size > 0 && stbtt_InitFont(&info_->f, data, stbtt_GetFontOffsetForIndex(data, 0)) != 0;
}

TtfFont::~TtfFont() {
    for (auto& [px, a] : atlases_)
        for (const AtlasPage& page : a.pages)
            if (page.tex) SDL_DestroyTexture(page.tex);
}

bool TtfFont::hasCjk(std::string_view s) {
    const char* p = s.data();
    std::size_t n = s.size();
    while (n > 0) {
        if (*p == '\0') {
            // SDL treats NUL as a terminator even when bytes remain in the view.
            ++p;
            --n;
        } else if (cjk(SDL_StepUTF8(&p, &n))) {
            return true;
        }
    }
    return false;
}

bool TtfFont::needsBitmapFallback(const std::string& text) {
    namespace lang = formats::lang;
    return hasCjk(text) || (lang::activeCodepage() == lang::kUtf8 && lang::isUtf8(text) && !lang::encodable(text, 1252));
}

static bool fontAvailable(const std::string& path, Sint64 expected) {
    if (path.empty()) return false;
    SDL_IOStream* io = SDL_IOFromFile(path.c_str(), "rb");
    if (!io) return false;
    const Sint64 size = SDL_GetIOSize(io);
    SDL_CloseIO(io);
    return size == expected;
}

bool TtfFont::hasChineseFont() {
    static const bool found = fontAvailable(chineseFontPath(), kChineseFontSize);
    return found;
}

bool TtfFont::hasKoreanFont() {
    static const bool found = fontAvailable(koreanFontPath(), kKoreanFontSize);
    return found;
}

std::unique_ptr<TtfFont> TtfFont::makeRegular(SDL_Renderer* r) {
    std::size_t size = 0;
    const unsigned char* data = embeddedFont("play_regular", size);
    return std::make_unique<TtfFont>(r, data, size);
}

std::vector<std::uint32_t> TtfFont::decode(std::string_view s) {
    std::vector<std::uint32_t> out;
    out.reserve(s.size());
    // Text that is not valid UTF-8 as a whole is a game string in its code page.
    bool utf8 = true;
    for (std::size_t i = 0; i < s.size() && utf8;) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) { ++i; continue; }
        const int n = (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
        if (n < 0 || i + std::size_t(n) >= s.size()) { utf8 = false; break; }
        for (int k = 1; k <= n; ++k)
            if ((static_cast<unsigned char>(s[i + std::size_t(k)]) & 0xC0) != 0x80) utf8 = false;
        i += std::size_t(n) + 1;
    }
    // Game strings are code page bytes (CP1251 for the Russian text, else CP1252).
    std::string conv;
    if (!utf8) {
        const int cp = formats::lang::activeCodepage();
        conv = formats::lang::toUtf8(std::string(s), cp == formats::lang::kUtf8 ? 1252 : cp);
        s = conv;
    }
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            if (c != 0) out.push_back(c);
            ++i;
            continue;
        }
        const int n = (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : 3;
        std::uint32_t cp = c & (n == 1 ? 0x1F : n == 2 ? 0x0F : 0x07);
        for (int k = 1; k <= n; ++k) cp = cp << 6 | (static_cast<unsigned char>(s[i + k]) & 0x3F);
        out.push_back(cp);
        i += std::size_t(n) + 1;
    }
    return out;
}

std::vector<std::uint32_t> TtfFont::codepoints(std::string_view s) const {
    std::vector<std::uint32_t> cps = decode(s);
    auto has = [&](std::uint32_t cp) {
        if (stbtt_FindGlyphIndex(&info_->f, int(cp)) != 0) return true;
        const auto* fallback = fallbackFont(cp);
        return fallback && stbtt_FindGlyphIndex(fallback, int(cp)) != 0;
    };
    auto standIn = [](std::uint32_t cp) -> const char* {
        switch (cp) {
            case 0x2192: return "->";   // →
            case 0x2190: return "<-";   // ←
            case 0x2191: return "^";    // ↑
            case 0x2193: return "v";    // ↓
            case 0x2194: return "<->";  // ↔
            case 0x21D2: return "=>";   // ⇒
            case 0x2013: case 0x2014: case 0x2212: return "-";  // – — −
            case 0x2018: case 0x2019: case 0x201A: case 0x2032: return "'";
            case 0x201C: case 0x201D: case 0x201E: case 0x2033: return "\"";
            case 0x2026: return "...";  // …
            case 0x2022: case 0x00B7: return "*";  // • ·
            case 0x00D7: return "x";    // ×
            case 0x2264: return "<=";
            case 0x2265: return ">=";
            case 0x2260: return "!=";
            case 0x2248: return "~";
            case 0x00A0: case 0x2009: case 0x202F: return " ";
            default: return nullptr;
        }
    };
    bool any = false;
    for (std::uint32_t cp : cps)
        if (cp >= 0x80 && standIn(cp) && !has(cp)) any = true;
    if (!any) return cps;
    std::vector<std::uint32_t> out;
    out.reserve(cps.size() + 8);
    for (std::uint32_t cp : cps) {
        const char* sub = cp >= 0x80 ? standIn(cp) : nullptr;
        if (sub && !has(cp))
            for (const char* p = sub; *p; ++p) out.push_back(std::uint32_t(static_cast<unsigned char>(*p)));
        else out.push_back(cp);
    }
    return out;
}

TtfFont::Atlas& TtfFont::atlas(int px) {
    auto it = atlases_.find(px);
    if (it != atlases_.end()) return it->second;
    Atlas a;
    int asc = 0, desc = 0, gap = 0;
    stbtt_GetFontVMetrics(&info_->f, &asc, &desc, &gap);
    a.scale = float(px) / float(asc - desc);
    a.ascent = std::round(asc * a.scale);
    return atlases_.emplace(px, std::move(a)).first->second;
}

TtfFont::AtlasPage& TtfFont::addPage(Atlas& a) {
    AtlasPage& page = a.pages.emplace_back();
    page.tex = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, kAtlasSize, kAtlasSize);
    if (page.tex) {
        std::vector<std::uint32_t> clear(std::size_t(kAtlasSize) * kAtlasSize, 0x00FFFFFFu);
        SDL_UpdateTexture(page.tex, nullptr, clear.data(), kAtlasSize * 4);
        SDL_SetTextureBlendMode(page.tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(page.tex, SDL_SCALEMODE_NEAREST);
    }
    return page;
}

const TtfFont::Glyph* TtfFont::glyph(Atlas& a, int px, std::uint32_t cp) {
    if (auto it = a.glyphs.find(cp); it != a.glyphs.end()) return &it->second;
    Glyph g;
    const stbtt_fontinfo* font = &info_->f;
    float scale = a.scale;
    int idx = stbtt_FindGlyphIndex(font, int(cp));
    if (idx == 0 && cp >= 0x80) {
        if (const auto* fallback = fallbackFont(cp)) {
            if (const int glyph = stbtt_FindGlyphIndex(fallback, int(cp))) {
                font = fallback;
                idx = glyph;
                scale = stbtt_ScaleForMappingEmToPixels(font, float(px) * 0.9f);
            }
        }
    }
    if (idx == 0 && cp != ' ') idx = stbtt_FindGlyphIndex(font, '?');
    int adv = 0, lsb = 0;
    stbtt_GetGlyphHMetrics(font, idx, &adv, &lsb);
    g.adv = adv * scale;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    stbtt_GetGlyphBitmapBox(font, idx, scale, scale, &x0, &y0, &x1, &y1);
    const int w = x1 - x0, h = y1 - y0;
    if (w > 0 && h > 0 && w + 2 <= kAtlasSize && h + 2 <= kAtlasSize) {
        AtlasPage* page = a.pages.empty() ? &addPage(a) : &a.pages.back();
        if (page->penX + w + 1 > kAtlasSize) {
            page->penX = 1;
            page->penY += page->rowH + 1;
            page->rowH = 0;
        }
        if (page->penY + h + 1 > kAtlasSize) page = &addPage(a);
        if (page->tex) {
            std::vector<unsigned char> cov(std::size_t(w) * h);
            stbtt_MakeGlyphBitmap(font, cov.data(), w, h, w, scale, scale, idx);
            std::vector<std::uint32_t> rgba(cov.size());
            for (std::size_t i = 0; i < cov.size(); ++i) rgba[i] = std::uint32_t(cov[i]) << 24 | 0x00FFFFFFu;
            const SDL_Rect rc{page->penX, page->penY, w, h};
            SDL_UpdateTexture(page->tex, &rc, rgba.data(), w * 4);
            g.texture = page->tex;
            g.x = page->penX;
            g.y = page->penY;
            g.w = w;
            g.h = h;
            g.xoff = float(x0);
            g.yoff = float(y0);
            page->penX += w + 1;
            page->rowH = std::max(page->rowH, h);
        }
    }
    return &a.glyphs.emplace(cp, g).first->second;
}

float TtfFont::width(std::string_view s, float pxf) {
    if (!ok_) return 0;
    const int px = std::max(4, int(pxf + 0.5f));
    Atlas& a = atlas(px);
    float w = 0;
    std::uint32_t prev = 0;
    for (std::uint32_t cp : codepoints(s)) {
        if (prev) w += stbtt_GetCodepointKernAdvance(&info_->f, int(prev), int(cp)) * a.scale;
        w += glyph(a, px, cp)->adv;
        prev = cp;
    }
    return std::ceil(w);
}

float TtfFont::draw(std::string_view s, float x, float y, float pxf, Colour c) {
    if (!ok_) return 0;
    const int px = std::max(4, int(pxf + 0.5f));
    Atlas& a = atlas(px);
    SDL_Texture* texture = nullptr;
    float pen = std::round(x);
    const float base = std::round(y) + a.ascent;
    std::uint32_t prev = 0;
    for (std::uint32_t cp : codepoints(s)) {
        if (prev) pen += stbtt_GetCodepointKernAdvance(&info_->f, int(prev), int(cp)) * a.scale;
        const Glyph* g = glyph(a, px, cp);
        if (g->texture) {
            if (texture != g->texture) {
                texture = g->texture;
                SDL_SetTextureColorMod(texture, c.r, c.g, c.b);
                SDL_SetTextureAlphaMod(texture, c.a);
            }
            const SDL_FRect src{float(g->x), float(g->y), float(g->w), float(g->h)};
            const SDL_FRect dst{std::round(pen + g->xoff), base + g->yoff, float(g->w), float(g->h)};
            SDL_RenderTexture(r_, texture, &src, &dst);
        }
        pen += g->adv;
        prev = cp;
    }
    return pen - std::round(x);
}

}  // namespace d2k::render
