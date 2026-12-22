#include "render/image.hpp"
#include "formats/mod_layer.hpp"

#include "formats/io.hpp"
#include "formats/tga.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <cstring>
#include <utility>
#include <vector>

namespace d2k::render {

Texture::~Texture() {
    if (tex_) SDL_DestroyTexture(tex_);
}

Texture& Texture::operator=(Texture&& o) noexcept {
    if (this != &o) {
        if (tex_) SDL_DestroyTexture(tex_);
        tex_ = std::exchange(o.tex_, nullptr);
        w_ = o.w_;
        h_ = o.h_;
    }
    return *this;
}

namespace {

// RGBA bytes: each opaque pixel keeps its HSV saturation and value and takes the hue `deg`.
void setHue(std::uint8_t* px, std::size_t count, float deg) {
    const float h6 = std::fmod(deg, 360.0f) / 60.0f;
    const int sector = static_cast<int>(h6) % 6;
    const float f = h6 - std::floor(h6);
    for (std::size_t i = 0; i < count; ++i, px += 4) {
        if (px[3] == 0) continue;
        const float r = px[0] / 255.0f, g = px[1] / 255.0f, b = px[2] / 255.0f;
        const float v = std::max({r, g, b}), mn = std::min({r, g, b});
        const float s = v > 0 ? (v - mn) / v : 0;
        const float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
        float o[3];
        switch (sector) {
        case 0: o[0] = v, o[1] = t, o[2] = p; break;
        case 1: o[0] = q, o[1] = v, o[2] = p; break;
        case 2: o[0] = p, o[1] = v, o[2] = t; break;
        case 3: o[0] = p, o[1] = q, o[2] = v; break;
        case 4: o[0] = t, o[1] = p, o[2] = v; break;
        default: o[0] = v, o[1] = p, o[2] = q; break;
        }
        for (int c = 0; c < 3; ++c) px[c] = static_cast<std::uint8_t>(std::lround(std::clamp(o[c], 0.0f, 1.0f) * 255));
    }
}

}  // namespace

Texture Texture::load(SDL_Renderer* r, const std::string& dir, const std::string& name, bool linear, bool magentaKey,
                      float hueDegrees) {
    Texture t;
    const std::string path = formats::findGameFile(dir, name);
    if (path.empty()) {
        SDL_Log("UI image %s not found", name.c_str());
        return t;
    }
    std::string ext = path.size() > 4 ? path.substr(path.size() - 4) : "";
    for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    try {
        if (ext == ".tga") {
            auto img = formats::loadTga(path);
            if (hueDegrees >= 0) setHue(reinterpret_cast<std::uint8_t*>(img.pixels.data()), std::size_t(img.width) * std::size_t(img.height), hueDegrees);
            t.tex_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, img.width, img.height);
            if (t.tex_) SDL_UpdateTexture(t.tex_, nullptr, img.pixels.data(), img.width * 4);
            t.w_ = img.width;
            t.h_ = img.height;
        } else {
            if (SDL_Surface* s = SDL_LoadBMP(path.c_str()); s && hueDegrees >= 0) {
                // Recoloured: as RGBA bytes, the magenta key made transparent by hand.
                if (SDL_Surface* c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32)) {
                    std::vector<std::uint8_t> px(std::size_t(c->w) * std::size_t(c->h) * 4);
                    for (int y = 0; y < c->h; ++y)
                        std::memcpy(px.data() + std::size_t(y) * std::size_t(c->w) * 4,
                                    static_cast<const std::uint8_t*>(c->pixels) + std::size_t(y) * std::size_t(c->pitch),
                                    std::size_t(c->w) * 4);
                    for (std::size_t i = 0; i < px.size(); i += 4)
                        if (magentaKey && px[i] == 255 && px[i + 1] == 0 && px[i + 2] == 255) px[i + 3] = 0;
                    setHue(px.data(), px.size() / 4, hueDegrees);
                    t.tex_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, c->w, c->h);
                    if (t.tex_) SDL_UpdateTexture(t.tex_, nullptr, px.data(), c->w * 4);
                    t.w_ = c->w;
                    t.h_ = c->h;
                    SDL_DestroySurface(c);
                }
                SDL_DestroySurface(s);
            } else if (s) {
                if (magentaKey) SDL_SetSurfaceColorKey(s, true, SDL_MapSurfaceRGB(s, 255, 0, 255));
                t.tex_ = SDL_CreateTextureFromSurface(r, s);
                t.w_ = s->w;
                t.h_ = s->h;
                SDL_DestroySurface(s);
            }
        }
    } catch (const std::exception& e) {
        SDL_Log("UI image %s: %s", path.c_str(), e.what());
    }
    if (t.tex_) {
        SDL_SetTextureBlendMode(t.tex_, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t.tex_, linear ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    } else {
        SDL_Log("UI image %s could not be loaded: %s", path.c_str(), SDL_GetError());
    }
    return t;
}

Texture Texture::loadFile(SDL_Renderer* r, const std::string& path, bool linear) {
    Texture t;
    std::error_code ec;
    if (path.empty() || !std::filesystem::exists(path, ec)) return t;
    std::string ext = path.size() > 4 ? path.substr(path.size() - 4) : "";
    for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    SDL_Surface* s = ext == ".png" ? SDL_LoadPNG(path.c_str()) : SDL_LoadBMP(path.c_str());
    if (!s) return t;
    t.tex_ = SDL_CreateTextureFromSurface(r, s);
    t.w_ = s->w;
    t.h_ = s->h;
    SDL_DestroySurface(s);
    if (t.tex_) {
        SDL_SetTextureBlendMode(t.tex_, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t.tex_, linear ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    }
    return t;
}

}  // namespace d2k::render
