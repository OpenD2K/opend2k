#include "platform/colour_picker.hpp"

#include "render/ui_text.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace d2k::platform {
using render::tr;
namespace {

Colour colourOf(std::uint32_t rgb) { return Colour{std::uint8_t(rgb >> 16 & 255), std::uint8_t(rgb >> 8 & 255), std::uint8_t(rgb & 255), 255}; }

SDL_Texture* makeTexture(SDL_Renderer* r, int w, int h) {
    SDL_Texture* t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    return t;
}

}  // namespace

ColourPicker::~ColourPicker() {
    if (sv_) SDL_DestroyTexture(sv_);
    if (hue_) SDL_DestroyTexture(hue_);
}

void ColourPicker::setFromRgb(std::uint32_t rgb, int preset) {
    float h = h_, s = 0, v = 0;
    formats::rgbToHsv(rgb, h, s, v);
    h_ = h, s_ = s, v_ = v;
    preset_ = preset;
}

void ColourPicker::open(std::uint32_t rgb, int preset) {
    setFromRgb(rgb, preset);
    drag_ = 0;
}

void ColourPicker::ensureTextures(SDL_Renderer* r) {
    if (!hue_) {
        hue_ = makeTexture(r, 1, 360);
        if (hue_) {
            std::array<std::uint32_t, 360> px{};
            for (int i = 0; i < 360; ++i) px[std::size_t(i)] = formats::rgbToRgba(formats::hsvToRgb(float(i), 1, 1));
            SDL_UpdateTexture(hue_, nullptr, px.data(), 4);
        }
    }
    if (!sv_) sv_ = makeTexture(r, 64, 64);
    if (sv_ && std::fabs(svHue_ - h_) > 0.01f) {
        std::array<std::uint32_t, 64 * 64> px{};
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) px[std::size_t(y * 64 + x)] = formats::rgbToRgba(formats::hsvToRgb(h_, x / 63.0f, 1 - y / 63.0f));
        SDL_UpdateTexture(sv_, nullptr, px.data(), 64 * 4);
        svHue_ = h_;
    }
}

ColourPicker::Result ColourPicker::draw(Ui& ui, const Stage& st, float ts, const Check& check) {
    ensureTextures(ui.renderer());
    const SDL_FRect sq = st(30, 56, 200, 196), strip = st(240, 56, 20, 196);
    const float mx = ui.mouseX(), my = ui.mouseY();
    auto inside = [&](const SDL_FRect& r) { return mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h; };
    if (ui.mousePressed()) drag_ = inside(sq) ? 1 : inside(strip) ? 2 : 0;
    if (!ui.mouseDown()) drag_ = 0;
    if (drag_ == 1) {
        s_ = std::clamp((mx - sq.x) / sq.w, 0.0f, 1.0f);
        v_ = 1 - std::clamp((my - sq.y) / sq.h, 0.0f, 1.0f);
        preset_ = -1;
    } else if (drag_ == 2) {
        h_ = std::clamp((my - strip.y) / strip.h, 0.0f, 0.9999f) * 360.0f;
        preset_ = -1;
    }
    // The square and the strip.
    ui.fill({sq.x - 1, sq.y - 1, sq.w + 2, sq.h + 2}, Colour{0, 0, 0, 255});
    ui.fill({strip.x - 1, strip.y - 1, strip.w + 2, strip.h + 2}, Colour{0, 0, 0, 255});
    if (sv_) ui.image(sv_, sq);
    if (hue_) ui.image(hue_, strip);
    {
        const float cx = sq.x + s_ * sq.w, cy = sq.y + (1 - v_) * sq.h, k = 5 * ts;
        ui.outline({cx - k, cy - k, 2 * k, 2 * k}, Colour{0, 0, 0, 255}, 2);
        ui.outline({cx - k + 1, cy - k + 1, 2 * k - 2, 2 * k - 2}, Colour{255, 255, 255, 255}, 1);
        const float hy = strip.y + h_ / 360.0f * strip.h;
        ui.fill({strip.x - 3, hy - 2, strip.w + 6, 4}, Colour{0, 0, 0, 255});
        ui.fill({strip.x - 2, hy - 1, strip.w + 4, 2}, Colour{255, 255, 255, 255});
    }

    // Right column: the colour, its 16 shades, the sliders.
    const std::uint32_t cur = rgb();
    const SDL_FRect big = st(280, 56, 336, 30);
    ui.fill({big.x - 1, big.y - 1, big.w + 2, big.h + 2}, Colour{0, 0, 0, 255});
    ui.fill(big, colourOf(cur));
    char hex[16];
    std::snprintf(hex, sizeof hex, "#%06X", cur);
    const std::uint32_t lum = (cur >> 16 & 255) * 3 + (cur >> 8 & 255) * 6 + (cur & 255);
    ui.text(hex, big.x + 8, big.y + (big.h - ui.textHeight(ts)) / 2, lum > 1280 ? Colour{20, 14, 8, 255} : Colour{250, 240, 220, 255}, ts);
    const auto ramp = formats::makeColourRamp(cur);
    const SDL_FRect rampR = st(280, 92, 336, 22);
    for (int k = 0; k < 16; ++k) {
        const float x0 = rampR.x + rampR.w * float(k) / 16, x1 = rampR.x + rampR.w * float(k + 1) / 16;
        ui.fill({x0, rampR.y, x1 - x0, rampR.h}, colourOf(formats::rgbaToRgb(ramp[std::size_t(k)])));
    }
    ui.outline(rampR, Colour{0, 0, 0, 255}, 1);
    ui.text(tr("Shades of this colour (as units and buildings use them)"), rampR.x, rampR.y + rampR.h + 2 * ts, theme::kDim, ts * 0.9f);
    {
        float hn = h_ / 360.0f, sn = s_, vn = v_;
        bool slid = false;
        slid |= ui.slider(st(280, 134, 336, 20), tr("Hue"), hn);
        slid |= ui.slider(st(280, 156, 336, 20), tr("Saturation"), sn);
        slid |= ui.slider(st(280, 178, 336, 20), tr("Brightness"), vn);
        if (slid) {
            h_ = std::clamp(hn, 0.0f, 0.9999f) * 360.0f;
            s_ = sn;
            v_ = vn;
            preset_ = -1;
        }
    }
    // The originals as presets.
    ui.text(tr("Original colours"), st(280, 206, 0, 0).x, st(280, 206, 0, 0).y, theme::kDim, ts);
    for (int i = 0; i < 8; ++i) {
        const SDL_FRect c = st(280 + i * 42.5f, 222, 38, 28);
        bool hot = false;
        if (ui.hotspot(c, &hot)) setFromRgb(formats::presetRgb(i), i);
        ui.fill(c, colourOf(formats::presetRgb(i)));
        ui.outline(c, preset_ == i ? Colour{255, 235, 180, 255} : Colour{0, 0, 0, 255}, preset_ == i ? 2 : 1);
    }

    // The verdict.
    const std::uint32_t now = rgb();
    const Verdict v = check ? check(now, preset_) : Verdict{};
    const SDL_FRect noteR = st(30, 266, 586, 24);
    if (!v.ok) {
        ui.text(ui.ellipsize(tr(v.note), noteR.w, ts), noteR.x, noteR.y, theme::kBad, ts);
        if (v.suggestion) {
            const SDL_FRect sw = st(30, 292, 26, 22);
            ui.fill({sw.x - 1, sw.y - 1, sw.w + 2, sw.h + 2}, Colour{0, 0, 0, 255});
            ui.fill(sw, colourOf(v.suggestion));
            ui.text(tr("Nearest colour allowed"), st(62, 297, 0, 0).x, st(62, 297, 0, 0).y, theme::kText, ts);
            if (ui.button(st(300, 292, 110, 22), tr("Use it"), ButtonStyle::Normal, true)) setFromRgb(v.suggestion, -1);
        }
    } else {
        ui.text(tr("This colour is free."), noteR.x, noteR.y, Colour{140, 220, 120, 255}, ts);
    }

    Result res = Result::Open;
    if (ui.button(st(520, 367, 104, 22), tr("Apply"), ButtonStyle::Primary, v.ok) || (v.ok && ui.takeActivate())) res = Result::Apply;
    if (ui.button(st(20, 367, 100, 22), tr("Cancel")) || ui.takeBack()) res = Result::Cancel;
    return res;
}

}  // namespace d2k::platform
