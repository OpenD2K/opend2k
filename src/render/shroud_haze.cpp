#include "render/shroud_haze.hpp"
#include "render/target_log.hpp"

#include "render/haze_noise.hpp"
#include "render/hdr.hpp"
#include "render/lighting.hpp"
#include "render/storm_motion.hpp"
#include "render3d/gpu.hpp"
#include "render3d/haze_textures.hpp"
#include "render3d/shader_blobs.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace d2k::render {

namespace {

// The one wind (render3d CinematicFx::kWindX / kWindZ, render/wind_layer.cpp; 2D y = 3D z): east-north-east.
constexpr float kWindX = 13.0f, kWindY = -6.0f;

// The dust by day (sRGB-coded): earth, not cloud - an ochre-brown darker and calmer than the lit sand, so the
// explored ground always reads as the brighter, sharper layer; its dense curtains a dark brown with a touch of rust,
// its thin stretches a lighter ochre (never cream or white: owner 2026-11-27, "get rid of the white things"). Night:
// a dark brown-grey with a little blue, its thin stretches only slightly lighter.
constexpr float kDayLo[3] = {0.33f, 0.23f, 0.15f}, kDayMid[3] = {0.52f, 0.40f, 0.27f}, kDayHi[3] = {0.60f, 0.46f, 0.31f};
constexpr float kNightLo[3] = {0.052f, 0.050f, 0.062f}, kNightMid[3] = {0.125f, 0.118f, 0.142f},
                kNightHi[3] = {0.182f, 0.172f, 0.204f};
// The warm (red ochre) patches' tint by day / at night, and the lightning's light (added at a flash's centre).
constexpr float kDayWarm[3] = {1.10f, 0.94f, 0.80f}, kNightWarm[3] = {1.03f, 1.0f, 0.96f};
constexpr float kDayFlash[3] = {0.27f, 0.255f, 0.27f}, kNightFlash[3] = {0.15f, 0.19f, 0.27f};  // (a quarter less with the more frequent flashes)
// The 2D art's sun (towards it; x east, y up, z south): north-west, 40 degrees up.
constexpr float kArtSun[3] = {-0.5417f, 0.6428f, -0.5417f};

float smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// --- The shader-free path's layers (render/shroud_haze.hpp): hazePattern's parts baked from the same noise. ---

// The layers' frames, periods (world px) and drifts (px/s along the wind), as in hazePattern:
constexpr int kBigN = 512;             // the big shapes' texture (texels) ...
constexpr double kBigP = 4096.0;       // ... over this many px: the slow masses once, the billows twice (~1900 there)
constexpr double kBigV = 3.5;          // (the shader's masses 2.5, its billows 4)
constexpr double kCloudP = 760.0, kCloudV = 8.0;                 // the medium clouds, their frame 20 degrees off the wind
constexpr double kCloudAx[2] = {0.9397, 0.3420};                 // (cos, sin of that turn)
constexpr double kFineAx[2] = {0.7660, 0.6428};                  // the fine turbulence: 40 degrees off
constexpr float kMacroGain = 1.2f;     // the slow masses from the cloud noise's alpha: its spread up to the shader's

// Channel c of an n x n RGBA8 noise at (u, v) tiles: wrapped, bilinear.
float noiseAt(const std::vector<std::uint8_t>& px, int n, double u, double v, int c) {
    const double x = u * n - 0.5, y = v * n - 0.5;
    const double xf = std::floor(x), yf = std::floor(y);
    const float fx = float(x - xf), fy = float(y - yf);
    auto wrap = [n](long long k) { return std::size_t(((k % n) + n) % n); };
    const std::size_t x0 = wrap((long long)xf), x1 = wrap((long long)xf + 1), y0 = wrap((long long)yf), y1 = wrap((long long)yf + 1);
    auto at = [&](std::size_t i, std::size_t j) { return float(px[(j * std::size_t(n) + i) * 4 + std::size_t(c)]) / 255.0f; };
    const float a = at(x0, y0), b = at(x1, y0), cc = at(x0, y1), d = at(x1, y1);
    return a + (b - a) * fx + (cc - a) * fy + (a - b - cc + d) * fx * fy;
}
// One ABGR8888 pixel from 0..1 channels.
std::uint32_t rgba(float r, float g, float b, float a) {
    auto q = [](float v) { return std::uint32_t(std::clamp(std::lround(v * 255.0f), 0L, 255L)); };
    return q(r) | q(g) << 8 | q(b) << 16 | q(a) << 24;
}
SDL_Texture* makeTexture(SDL_Renderer* r, const std::vector<std::uint32_t>& px, int n) {
    SDL_Texture* t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, n, n);
    if (!t) return nullptr;
    SDL_UpdateTexture(t, nullptr, px.data(), n * 4);
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    return t;
}
// The next level of an n x n image (2 x 2 box filter per channel).
std::vector<std::uint32_t> halve(const std::vector<std::uint32_t>& px, int n) {
    const int m = n / 2;
    std::vector<std::uint32_t> out(std::size_t(m) * std::size_t(m));
    for (int j = 0; j < m; ++j)
        for (int i = 0; i < m; ++i) {
            std::uint32_t v = 0;
            for (int c = 0; c < 32; c += 8) {
                const std::size_t a = std::size_t(2 * j) * std::size_t(n) + std::size_t(2 * i), b = a + std::size_t(n);
                v |= ((((px[a] >> c) & 255u) + ((px[a + 1] >> c) & 255u) + ((px[b] >> c) & 255u) + ((px[b + 1] >> c) & 255u) + 2u) / 4u) << c;
            }
            out[std::size_t(j) * std::size_t(m) + std::size_t(i)] = v;
        }
    return out;
}

}  // namespace

double hazeClockStart() {
    static const double start = [] {
        const char* e = std::getenv("D2K_HAZE_CLOCK");
        return e && *e ? std::clamp(std::atof(e), 0.0, 3599.0) : 0.0;
    }();
    return start;
}

HazeLook hazeLook(const SceneLight* l, double clock, float mapW, float mapH, const float* baseSun) {
    HazeLook h;
    // The time of day: the dust lit like the ground (the sky's light and the sun's, by the light's own colours;
    // the night's desaturation) - its shadowed folds mostly by the sky, its lit tops mostly by the sun -, then
    // towards the night's blue-grey once the lamps are mostly on (not at dusk).
    float amb[3] = {1, 1, 1}, sunC[3] = {1, 1, 1};
    float sat = 1, night = 0, sunK = 1;
    float sun[3] = {kArtSun[0], kArtSun[1], kArtSun[2]};
    const float* base = baseSun ? baseSun : kArtSun;
    if (l) l->sunDirection(base, sun);
    else std::memcpy(sun, base, sizeof sun);
    if (l && !l->identity) {
        // (a low sun lights the airborne dust less: dusk / dawn darker, not brighter than the ground they light)
        sunK = std::clamp(l->elK, 0.0f, 1.0f);
        for (int i = 0; i < 3; ++i) {
            amb[i] = l->amb[i];
            sunC[i] = l->sun[i];
        }
        night = smooth(0.62f, 1.0f, l->lamps);
        // (a low sun's light glows warmer in the dust - dusk / dawn orange; the night's own palette takes over after)
        sat = 1.0f + 0.6f * (1.0f - sunK) * (1.0f - night);
    }
    // skyShare: how much of the tone's light is the sky's; sunPow: how much the low sun's weakness counts (the lit
    // tops keep more of it: long glowing sides at dusk).
    auto colour = [&](const float day[3], const float nite[3], float skyShare, float sunPow, float out[4]) {
        float c[3];
        for (int i = 0; i < 3; ++i) c[i] = day[i] * (skyShare * amb[i] + (1.0f - skyShare) * sunC[i] * std::pow(sunK, sunPow));
        const float y = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
        for (int i = 0; i < 3; ++i) {
            c[i] = y + (c[i] - y) * sat;
            out[i] = c[i] + (nite[i] - c[i]) * night;
        }
    };
    colour(kDayLo, kNightLo, 0.70f, 1.0f, h.lo);
    colour(kDayMid, kNightMid, 0.45f, 1.0f, h.mid);
    colour(kDayHi, kNightHi, 0.25f, 0.7f, h.hi);
    // The relief: the lower the light, the stronger its lit / shadowed sides (1 at the 2D art's 40 degrees).
    const float hl = std::hypot(sun[0], sun[2]);
    h.lo[3] = std::clamp(hl / std::max(0.2f, sun[1]) / 1.19f, 0.8f, 1.5f);
    h.mid[3] = 1.0f;
    h.hi[3] = 1.0f - 0.25f * night;  // (the pale streaks fainter in the dark)
    // D2K_HAZE_DETAIL=<0..2> (tuning): the relief's / streaks' / grain's contrast (1 = default).
    if (const char* e = std::getenv("D2K_HAZE_DETAIL"); e && *e) h.mid[3] = std::clamp(float(std::atof(e)), 0.0f, 2.0f);
    const float wl = std::sqrt(kWindX * kWindX + kWindY * kWindY);
    h.wind[0] = kWindX / wl;
    h.wind[1] = kWindY / wl;
    h.wind[2] = float(clock);
    h.wind[3] = 1;
    h.map[0] = mapW;
    h.map[1] = mapH;
    h.sun[0] = hl > 1e-3f ? sun[0] / hl : -0.7071f;
    h.sun[1] = hl > 1e-3f ? sun[2] / hl : -0.7071f;
    h.sun[2] = night;
    for (int i = 0; i < 3; ++i) {
        h.warm[i] = kDayWarm[i] + (kNightWarm[i] - kDayWarm[i]) * night;
        h.flashCol[i] = kDayFlash[i] + (kNightFlash[i] - kDayFlash[i]) * night;
    }
    h.warm[3] = 1.0f;
    return h;
}

ShroudHaze2D::ShroudHaze2D(SDL_Renderer* r) : r_(r) {}

ShroudHaze2D::~ShroudHaze2D() {
    for (SDL_Texture* t : {bigPos_, bigNeg_, cloudTone_, patch_, gust_, glow_, clump_, blob_, target_, scratch_, explored_})
        if (t) SDL_DestroyTexture(t);
    for (Mips* m : {&stria_, &grain_, &veilStreak_}) freeMips(*m);
    freeSlow();
    for (SDL_GPURenderState* s : {state_, slowState_})
        if (s) SDL_DestroyGPURenderState(s);
    for (SDL_GPUShader* s : {shader_, slowShader_, bodyShader_, fineShader_})
        if (dev_ && s) SDL_ReleaseGPUShader(dev_, s);
    if (dev_ && clamp_) SDL_ReleaseGPUSampler(dev_, clamp_);
}

bool ShroudHaze2D::init() {
    dev_ = render3d::gpuDeviceOf(r_);
    if (!dev_ || !render3d::deviceHasShaders(dev_) || !render3d::gpuRenderStateOk()) return false;
    shader_ = render3d::createShader(dev_, render3d::ShaderId::Haze2dFs, 3, 1);
    if (!shader_) return false;
    noise_ = render3d::HazeTextures::create(dev_);
    if (!noise_) return false;
    // (the drawn mask is slot 0; the noise textures follow in slots 1 / 2)
    const SDL_GPUTextureSamplerBinding b[2] = {{noise_->cloud(), noise_->sampler()}, {noise_->wisp(), noise_->sampler()}};
    SDL_GPURenderStateCreateInfo ci{};
    ci.fragment_shader = shader_;
    ci.num_sampler_bindings = 2;
    ci.sampler_bindings = b;
    state_ = SDL_CreateGPURenderState(r_, &ci);
    return state_ != nullptr;
}

bool ShroudHaze2D::shaderPath() {
    if (!tried_) {
        tried_ = true;
        const char* e = std::getenv("D2K_HAZE_NO_SHADER");  // (testing: the shader-free path on any renderer)
        ok_ = !(e && *e && e[0] != '0') && init();
        if (!ok_) SDL_Log("Sandstorm shroud: no custom shader on this renderer (%s) - texture haze", e && *e ? "forced" : SDL_GetError());
    }
    return ok_;
}

void ShroudHaze2D::freeSlow() {
    for (SDL_GPURenderState** s : {&bodyState_, &fineState_}) {  // (they hold the targets)
        if (*s) SDL_DestroyGPURenderState(*s);
        *s = nullptr;
    }
    for (SDL_Texture*& t : slow_) {
        if (t) SDL_DestroyTexture(t);
        t = nullptr;
    }
    slowW_ = slowH_ = 0;
    boundPost_ = nullptr;
}

ShroudHaze2D::SlowVertex ShroudHaze2D::slowAt(const HazeLook& look, float x, float y) {
    const auto fract = [](float v) { return v - std::floor(v); };
    const auto hash = [&](float hx, float hy) {
        float a = fract(hx * 0.1031f), b = fract(hy * 0.1031f), c = a;
        const float d = a * (b + 33.33f) + b * (c + 33.33f) + c * (a + 33.33f);
        a += d, b += d, c += d;
        return fract((a + b) * c);
    };
    const auto noise = [&](float nx, float ny) {
        const float ix = std::floor(nx), iy = std::floor(ny), fx = nx - ix, fy = ny - iy;
        const float sx = fx * fx * fx * (fx * (fx * 6 - 15) + 10), sy = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
        return std::lerp(std::lerp(hash(ix, iy), hash(ix + 1, iy), sx), std::lerp(hash(ix, iy + 1), hash(ix + 1, iy + 1), sx), sy);
    };
    // hzMotion
    constexpr float kTurn = 6.2832f;
    const float clock = look.wind[2];
    const float x1 = clock * 0.029920f + noise(x / 980 + 11.3f, y / 980 + 5.7f) * kTurn;
    const float x2 = clock * 0.018644f + noise(x / 1450 + 29.1f, y / 1450 + 3.3f) * kTurn;
    const float vary = 0.0416667f * (33.42f * std::sin(x1) + 53.64f * std::sin(x2));
    const float y1 = clock * 0.062832f + noise(x / 800 + 7.9f, y / 800 + 41.3f) * kTurn;
    const float y2 = clock * 0.036960f + noise(x / 1920 + 53.1f, y / 1920 + 17.7f) * kTurn;
    const float dx = 4.138f * std::sin(y1) + 3.788f * std::sin(y2), dy = -4.138f * std::cos(y1) - 3.788f * std::cos(y2);
    // hazeSlow's mH, hazeGust
    const float t = 0.416667f * clock + vary, wx = look.wind[0], wy = look.wind[1];
    const float wdx = wx * t + dx, wdy = wy * t + dy;
    const float qx = (x - wdx * 2.5f) / 1250, qy = (y - wdy * 2.5f) / 1250;
    const float height = 0.64f * noise(qx + t * 0.0025f, qy - t * 0.0017f) +
                         0.36f * noise((0.8f * qx - 0.6f * qy) * 2.07f + 17.1f - t * 0.0045f, (0.6f * qx + 0.8f * qy) * 2.07f + 5.3f);
    const float al = x * wx + y * wy, ac = y * wx - x * wy, dal = wdx * wx + wdy * wy, dac = wdy * wx - wdx * wy;
    const float g = std::clamp((noise((al - dal * 70) / 1800 + 71.3f, (ac - dac * 70) / 2600 - t * 0.004f + 71.3f) - 0.62f) / 0.28f, 0.0f, 1.0f);
    return {{vary, dx, dy, 1}, {height, g * g * (3 - 2 * g)}};
}

void ShroudHaze2D::setPost(SDL_Texture* post) { post_ = post; }

WarpRange ShroudHaze2D::warpRange(const HazeLook& look, float x0, float y0, float x1, float y1) {
    // The least and most of the cloud noise's r and a in squares of 8 texels.
    constexpr int kN = HazeNoise::kCloudSize / 8;
    struct Cell {
        std::uint8_t lo[2] = {255, 255}, hi[2] = {0, 0};
    };
    static const std::vector<Cell> cells = [] {
        std::vector<Cell> out(std::size_t(kN) * kN);
        const auto& px = hazeNoise().cloud;
        for (int y = 0; y < HazeNoise::kCloudSize; ++y)
            for (int x = 0; x < HazeNoise::kCloudSize; ++x)
                for (int c = 0; c < 2; ++c) {
                    const std::uint8_t v = px[(std::size_t(y) * HazeNoise::kCloudSize + std::size_t(x)) * 4 + std::size_t(c) * 3];
                    Cell& cell = out[std::size_t(y / 8) * kN + std::size_t(x / 8)];
                    cell.lo[c] = std::min(cell.lo[c], v);
                    cell.hi[c] = std::max(cell.hi[c], v);
                }
        return out;
    }();
    float u0 = 1e9f, v0 = 1e9f, u1 = -1e9f, v1 = -1e9f;
    for (int k = 0; k < 4; ++k) {
        const float x = k & 1 ? x1 : x0, y = k & 2 ? y1 : y0;
        const SDL_FColor m = slowAt(look, x, y).motion;
        const float t = 0.416667f * look.wind[2] + m.r;
        const float u = (x - (look.wind[0] * t + m.g) * 4) / 540 + 0.21f, v = (y - (look.wind[1] * t + m.b) * 4) / 540 + 0.67f;
        u0 = std::min(u0, u), u1 = std::max(u1, u), v0 = std::min(v0, v), v1 = std::max(v1, v);
    }
    // (two texels more: linear filtering, and the motion bends a little between the corners)
    const auto cell = [](float u, int more) { return int(std::floor((u * HazeNoise::kCloudSize + float(more)) / 8)); };
    const int i0 = cell(u0, -2), i1 = std::min(cell(u1, 2), i0 + kN - 1), j0 = cell(v0, -2), j1 = std::min(cell(v1, 2), j0 + kN - 1);
    int lo[2] = {255, 255}, hi[2] = {0, 0};
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            const Cell& q = cells[std::size_t(((j % kN) + kN) % kN) * kN + std::size_t(((i % kN) + kN) % kN)];
            for (int k = 0; k < 2; ++k) lo[k] = std::min(lo[k], int(q.lo[k])), hi[k] = std::max(hi[k], int(q.hi[k]));
        }
    // c.xw -> x takes r, y takes a; a px more for rounding.
    const auto px = [](int v, float more) { return (float(v) / 255.0f - 0.5f) * 108.0f + more; };
    return {px(lo[0], -1), px(lo[1], -1), px(hi[0], 1), px(hi[1], 1)};
}

bool ShroudHaze2D::prepareSlow(SDL_Texture* mask, const SDL_FRect& dst, const SDL_FRect& view, const HazeLook& look,
                               const std::vector<BlockRect>* blocks) {
    if (!slowTried_) {
        slowTried_ = true;
        const char* e = std::getenv("D2K_HAZE_ONE_PASS");  // (check: haze2d_fs alone)
        if ((e && *e && *e != '0') || (SDL_GetGPUShaderFormats(dev_) & SDL_GPU_SHADERFORMAT_MSL)) return false;
        slowShader_ = render3d::createShader(dev_, render3d::ShaderId::Haze2dSlowFs, 1, 1);
        fineShader_ = render3d::createShader(dev_, render3d::ShaderId::Haze2dFineFs, 10, 2);
        bodyShader_ = render3d::createShader(dev_, render3d::ShaderId::Haze2dBodyFs, 5, 2);
        SDL_GPUSamplerCreateInfo si{};
        si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
        si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        clamp_ = SDL_CreateGPUSampler(dev_, &si);
        if (slowShader_) {
            SDL_GPURenderStateCreateInfo ci{};
            ci.fragment_shader = slowShader_;
            slowState_ = SDL_CreateGPURenderState(r_, &ci);
        }
        slowOk_ = slowState_ && bodyShader_ && fineShader_ && clamp_;
        if (!slowOk_) SDL_Log("Sandstorm shroud: one pass (%s)", SDL_GetError());
    }
    float scX = 1, scY = 1;
    SDL_GetRenderScale(r_, &scX, &scY);
    SDL_RendererLogicalPresentation logical = SDL_LOGICAL_PRESENTATION_DISABLED;
    SDL_GetRenderLogicalPresentation(r_, nullptr, nullptr, &logical);
    SDL_Texture* const prev = SDL_GetRenderTarget(r_);
    // (To a linear target SDL converts the vertex colours, which are no colours here.)
    const SDL_PropertiesID props = prev ? SDL_GetTextureProperties(prev) : SDL_GetRendererProperties(r_);
    const bool linear = SDL_GetNumberProperty(props, prev ? SDL_PROP_TEXTURE_COLORSPACE_NUMBER : SDL_PROP_RENDERER_OUTPUT_COLORSPACE_NUMBER,
                                              SDL_COLORSPACE_SRGB) == SDL_COLORSPACE_SRGB_LINEAR;
    if (!slowOk_ || linear || scX != 1 || scY != 1 || logical != SDL_LOGICAL_PRESENTATION_DISABLED || view.w < 1 || view.h < 1) return false;
    const int w = (int(std::ceil(view.w)) + kSlowDiv - 1) / kSlowDiv, h = (int(std::ceil(view.h)) + kSlowDiv - 1) / kSlowDiv;
    SDL_GPUTexture* const postGpu = post_ ? render3d::gpuTextureOf(post_) : nullptr;
    if (w != slowW_ || h != slowH_ || postGpu != boundPost_) {
        freeSlow();
        SDL_GPUTextureSamplerBinding b[9] = {{noise_->cloud(), noise_->sampler()}, {noise_->wisp(), noise_->sampler()}};
        for (int i = 0; i < kSlowTargets; ++i) {
            const int k = i < 2 ? 1 : kSlowDiv / kBodyDiv;
            // (sRGB-tagged: SDL converts no colour on the way in. Bytes where they will do: a slow chip reads half floats at
            // half the speed.)
            if (i == 2 || i >= 4) slow_[i] = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_TARGET, w * k, h * k);
            else slow_[i] = Hdr::createTarget(r_, w * k, h * k);
            SDL_GPUTexture* t = slow_[i] ? render3d::gpuTextureOf(slow_[i]) : nullptr;
            if (!t) {
                freeSlow();
                return slowOk_ = false;
            }
            SDL_SetTextureBlendMode(slow_[i], SDL_BLENDMODE_NONE);
            b[2 + i] = {t, clamp_};
        }
        SDL_GPURenderStateCreateInfo ci{};
        ci.sampler_bindings = b;
        ci.fragment_shader = bodyShader_;
        ci.num_sampler_bindings = 4;
        bodyState_ = SDL_CreateGPURenderState(r_, &ci);
        ci.fragment_shader = fineShader_;
        ci.num_sampler_bindings = 3 + kSlowTargets;
        b[2 + kSlowTargets] = {postGpu ? postGpu : b[2].texture, clamp_};
        boundPost_ = postGpu;
        fineState_ = SDL_CreateGPURenderState(r_, &ci);
        if (!bodyState_ || !fineState_) {
            freeSlow();
            return slowOk_ = false;
        }
        slowW_ = w;
        slowH_ = h;
    }
    // The targets' texels lie kSlowDiv / kBodyDiv screen px apart, the first in the middle of the view's first block of them.
    const bool vpSet = SDL_RenderViewportSet(r_), clipOn = SDL_RenderClipEnabled(r_);
    SDL_Rect vp{}, clip{};
    SDL_GetRenderViewport(r_, &vp);
    if (clipOn) SDL_GetRenderClipRect(r_, &clip);
    SDL_BlendMode maskBlend = SDL_BLENDMODE_BLEND;
    SDL_GetTextureBlendMode(mask, &maskBlend);
    SDL_TextureAddressMode au = SDL_TEXTURE_ADDRESS_AUTO, av = SDL_TEXTURE_ADDRESS_AUTO;
    SDL_GetRenderTextureAddressMode(r_, &au, &av);
    SDL_SetRenderTextureAddressMode(r_, SDL_TEXTURE_ADDRESS_CLAMP, SDL_TEXTURE_ADDRESS_CLAMP);
    SDL_SetTextureBlendMode(mask, SDL_BLENDMODE_NONE);
    SDL_SetGPURenderStateFragmentUniforms(slowState_, 0, &look, sizeof look);
    const float fw = float(w), fh = float(h), u0 = (view.x - dst.x) / dst.w, v0 = (view.y - dst.y) / dst.h;
    const float u1 = u0 + fw * kSlowDiv / dst.w, v1 = v0 + fh * kSlowDiv / dst.h;
    // (both sizes cover the same piece of the view: one mapping)
    // (the pixel position counts from the target's corner, the view from the viewport's)
    const float low[12] = {dst.w / (look.map[0] * fw * kSlowDiv), dst.h / (look.map[1] * fh * kSlowDiv),
                          (dst.x - view.x) / (fw * kSlowDiv), (dst.y - view.y) / (fh * kSlowDiv),
                          look.map[0] / dst.w, look.map[1] / dst.h, -(dst.x + float(vp.x)) * look.map[0] / dst.w,
                          -(dst.y + float(vp.y)) * look.map[1] / dst.h,
                          postGpu ? 1.0f / view.w : 0.0f, 1.0f / view.h, -(view.x + float(vp.x)) / view.w, -(view.y + float(vp.y)) / view.h};
    SDL_SetGPURenderStateFragmentUniforms(bodyState_, 0, &look, sizeof look);
    SDL_SetGPURenderStateFragmentUniforms(bodyState_, 1, low, sizeof low);
    // Only where the storm will be drawn, in squares of kNearPx, and one of them around it: the targets are read with linear
    // filtering, the body's reading the slow fields'.
    constexpr int kNearPx = 2 * kSlowDiv;
    const int nw = (w * kSlowDiv + kNearPx - 1) / kNearPx, nh = (h * kSlowDiv + kNearPx - 1) / kNearPx;
    near_.assign(std::size_t(nw) * std::size_t(nh), blocks ? 0 : 1);
    if (blocks)
        for (const BlockRect& b : *blocks)
            for (int y = std::max(0, b.y0 / kNearPx - 1); y < std::min(nh, (b.y1 - 1) / kNearPx + 2); ++y)
                std::fill_n(near_.begin() + std::ptrdiff_t(y) * nw + std::max(0, b.x0 / kNearPx - 1),
                            std::min(nw, (b.x1 - 1) / kNearPx + 2) - std::max(0, b.x0 / kNearPx - 1), std::uint8_t(1));
    nearRects_.clear();
    for (int y = 0; y < nh;) {
        const auto row = near_.begin() + std::ptrdiff_t(y) * nw;
        int y1 = y + 1;
        while (y1 < nh && std::equal(row, row + nw, near_.begin() + std::ptrdiff_t(y1) * nw)) ++y1;
        for (int x = 0; x < nw;) {
            int x1 = x;
            while (x1 < nw && row[x1]) ++x1;
            if (x1 > x) nearRects_.push_back({x, y, x1, y1});
            x = x1 + 1;
        }
        y = y1;
    }
    for (int i = 0; i < kSlowTargets; ++i) {
        if (i == kSlowTargets - 1 && look.disc[0][3] <= 0) break;  // no discs: not read
        SDL_SetRenderTarget(r_, slow_[i]);
        SDL_SetRenderViewport(r_, nullptr);
        SDL_SetRenderClipRect(r_, nullptr);
        SDL_SetGPURenderState(r_, i < 2 ? slowState_ : bodyState_);
        const SDL_FColor which{i < 2 ? 0.5f * float(i) : 0.25f + 0.25f * float(i - 2), 0, 0, 1};
        const float tw = i < 2 ? fw : fw * kSlowDiv / kBodyDiv, th = i < 2 ? fh : fh * kSlowDiv / kBodyDiv;
        verts_.clear();
        index_.clear();
        for (const BlockRect& b : nearRects_) {
            const int base = int(verts_.size());
            for (int k = 0; k < 4; ++k) {
                const float x = std::min(1.0f, float((k == 1 || k == 2 ? b.x1 : b.x0) * kNearPx) / (fw * kSlowDiv));
                const float y = std::min(1.0f, float((k >= 2 ? b.y1 : b.y0) * kNearPx) / (fh * kSlowDiv));
                verts_.push_back({{tw * x, th * y}, which, {u0 + (u1 - u0) * x, v0 + (v1 - v0) * y}});
            }
            for (int k : {0, 1, 2, 0, 2, 3}) index_.push_back(base + k);
        }
        if (i == kSlowTargets - 1) {  // the clear discs: only round them
            verts_.clear();
            index_.clear();
            SDL_SetGPURenderState(r_, nullptr);
            SDL_SetRenderDrawColor(r_, 0, 0, 0, 0);
            SDL_RenderClear(r_);
            SDL_SetGPURenderState(r_, bodyState_);
            for (const auto& q : look.disc) {
                if (q[3] <= 0) break;
                float a[2], b[2];
                const float u[2] = {u0, v0}, du[2] = {u1 - u0, v1 - v0}, n[2] = {tw, th};
                for (int k = 0; k < 2; ++k) {  // (in whole texels)
                    a[k] = std::clamp(std::floor(((q[k] - q[3]) / look.map[k] - u[k]) / du[k] * n[k]), 0.0f, n[k]);
                    b[k] = std::clamp(std::ceil(((q[k] + q[3]) / look.map[k] - u[k]) / du[k] * n[k]), 0.0f, n[k]);
                }
                if (b[0] <= a[0] || b[1] <= a[1]) continue;
                const int base = int(verts_.size());
                for (int k = 0; k < 4; ++k) {
                    const float x = k == 1 || k == 2 ? b[0] : a[0], y = k >= 2 ? b[1] : a[1];
                    verts_.push_back({{x, y}, which, {u0 + (u1 - u0) * x / tw, v0 + (v1 - v0) * y / th}});
                }
                for (int k : {0, 1, 2, 0, 2, 3}) index_.push_back(base + k);
            }
        }
        if (!index_.empty()) SDL_RenderGeometry(r_, mask, verts_.data(), int(verts_.size()), index_.data(), int(index_.size()));
        SDL_SetGPURenderState(r_, nullptr);
    }
    SDL_SetTextureBlendMode(mask, maskBlend);
    SDL_SetRenderTextureAddressMode(r_, au, av);
    SDL_SetRenderTarget(r_, prev);
    SDL_SetRenderViewport(r_, vpSet ? &vp : nullptr);
    SDL_SetRenderClipRect(r_, clipOn ? &clip : nullptr);
    SDL_SetGPURenderStateFragmentUniforms(fineState_, 0, &look, sizeof look);
    SDL_SetGPURenderStateFragmentUniforms(fineState_, 1, low, sizeof low);
    return true;
}

bool ShroudHaze2D::draw(SDL_Texture* mask, const SDL_FRect& dst, const SDL_FRect& view, const HazeLook& look,
                        const std::vector<BlockRect>* blocks, const std::function<bool(int, int, int, int)>& deep) {
    shaderPath();
    if (!mask) return false;
    if (!ok_) return drawTextures(mask, dst, view, look);
    const bool beyond = look.map[2] > 0.5f && dst.w > 0 && dst.h > 0;
    if (beyond && blocks && blocks->empty()) {  // no storm in view
        stepped_ = true;  // (nothing of it that could miss the post texture)
        return true;
    }
    const bool steps = beyond && prepareSlow(mask, dst, view, look, blocks);
    stepped_ = steps;
    if (steps) {
        SDL_SetGPURenderState(r_, fineState_);
    } else {
        SDL_SetGPURenderStateFragmentUniforms(state_, 0, &look, sizeof look);
        SDL_SetGPURenderState(r_, state_);
    }
    if (beyond) {
        // The whole view, the mask's uv running on beyond 0..1 outside the map (the shader: full darkness there);
        // clamped addressing, the clip lifted to the view.
        const bool clipOn = SDL_RenderClipEnabled(r_);
        SDL_Rect clip{};
        if (clipOn) SDL_GetRenderClipRect(r_, &clip);
        const SDL_Rect vclip{int(std::floor(view.x)), int(std::floor(view.y)), int(std::ceil(view.w)), int(std::ceil(view.h))};
        SDL_SetRenderClipRect(r_, &vclip);
        SDL_TextureAddressMode au = SDL_TEXTURE_ADDRESS_AUTO, av = SDL_TEXTURE_ADDRESS_AUTO;
        SDL_GetRenderTextureAddressMode(r_, &au, &av);
        SDL_SetRenderTextureAddressMode(r_, SDL_TEXTURE_ADDRESS_CLAMP, SDL_TEXTURE_ADDRESS_CLAMP);
        verts_.clear();
        index_.clear();
        deepIndex_.clear();
        auto quad = [&](float x0, float y0, float x1, float y1) {
            const float x[2] = {x0, x1}, y[2] = {y0, y1};
            const int base = int(verts_.size());
            for (int k = 0; k < 4; ++k) {
                const float px = x[k == 1 || k == 2], py = y[k >= 2];
                verts_.push_back({SDL_FPoint{px, py}, SDL_FColor{1, 1, 1, 1}, SDL_FPoint{(px - dst.x) / dst.w, (py - dst.y) / dst.h}});
            }
            for (int k : {0, 1, 2, 0, 2, 3}) index_.push_back(base + k);
        };
        if (steps) {
            // Blocks of kBlockPx with the slow fields at their corners.
            const int vw = int(std::ceil(view.w)), vh = int(std::ceil(view.h));
            const int nx = (vw + kBlockPx - 1) / kBlockPx, ny = (vh + kBlockPx - 1) / kBlockPx;
            grid_.resize(std::size_t(nx + 1) * std::size_t(ny + 1));
            for (int j = 0; j <= ny; ++j)
                for (int i = 0; i <= nx; ++i)
                    grid_[std::size_t(j) * std::size_t(nx + 1) + std::size_t(i)] =
                        slowAt(look, (view.x + float(std::min(i * kBlockPx, vw)) - dst.x) * look.map[0] / dst.w,
                               (view.y + float(std::min(j * kBlockPx, vh)) - dst.y) * look.map[1] / dst.h);
            auto cells = [&](const BlockRect& b) {
                for (int x = b.x0; x < b.x1; x += kBlockPx) {
                    const int base = int(verts_.size()), i = x / kBlockPx, j = b.y0 / kBlockPx;
                    for (int k = 0; k < 4; ++k) {
                        const int gi = i + (k == 1 || k == 2), gj = j + (k >= 2);
                        const SlowVertex& g = grid_[std::size_t(gj) * std::size_t(nx + 1) + std::size_t(gi)];
                        verts_.push_back({SDL_FPoint{view.x + float(std::min(gi * kBlockPx, vw)), view.y + float(std::min(gj * kBlockPx, vh))},
                                          g.motion, g.shape});
                    }
                    const bool opaque = deep && deep(i * kBlockPx, j * kBlockPx, std::min((i + 1) * kBlockPx, vw), std::min((j + 1) * kBlockPx, vh));
                    for (int k : {0, 1, 2, 0, 2, 3}) (opaque ? deepIndex_ : index_).push_back(base + k);
                }
            };
            if (blocks)
                for (const BlockRect& b : *blocks) cells(b);
            else
                for (int y = 0; y < vh; y += kBlockPx) cells({0, y, vw, std::min(y + kBlockPx, vh)});
        } else if (blocks)
            for (const BlockRect& b : *blocks) quad(view.x + float(b.x0), view.y + float(b.y0), view.x + float(b.x1), view.y + float(b.y1));
        else
            quad(view.x, view.y, view.x + view.w, view.y + view.h);
        if (!index_.empty()) SDL_RenderGeometry(r_, mask, verts_.data(), int(verts_.size()), index_.data(), int(index_.size()));
        if (!deepIndex_.empty()) {  // (opaque: without blending the chip need not read what is there already)
            SDL_BlendMode blend = SDL_BLENDMODE_BLEND;
            SDL_GetTextureBlendMode(mask, &blend);
            SDL_SetTextureBlendMode(mask, SDL_BLENDMODE_NONE);
            SDL_RenderGeometry(r_, mask, verts_.data(), int(verts_.size()), deepIndex_.data(), int(deepIndex_.size()));
            SDL_SetTextureBlendMode(mask, blend);
        }
        SDL_SetRenderTextureAddressMode(r_, au, av);
        SDL_SetRenderClipRect(r_, clipOn ? &clip : nullptr);
    } else {
        SDL_RenderTexture(r_, mask, nullptr, &dst);
    }
    SDL_SetGPURenderState(r_, nullptr);
    return true;
}

// ---- The shader-free twin of haze2d_fs (render/shroud_haze.hpp). ----

// The same low moving sheets as hzExplored. Evaluate one sample per
// visible mask texel, never over the whole map or the full output image.
bool ShroudHaze2D::drawExplored(const std::vector<std::uint32_t>& pixels, int tw, int th, const SDL_FRect& dst, const SDL_FRect& view,
                                const HazeLook& look) {
    if (tw <= 0 || th <= 0 || dst.w <= 0 || dst.h <= 0) return false;
    const float sx = dst.w / tw, sy = dst.h / th;
    const int x0 = std::max(0, int(std::floor((view.x - dst.x) / sx)) - 1);
    const int y0 = std::max(0, int(std::floor((view.y - dst.y) / sy)) - 1);
    const int w = std::min(tw, int(std::ceil((view.x + view.w - dst.x) / sx)) + 1) - x0;
    const int h = std::min(th, int(std::ceil((view.y + view.h - dst.y) / sy)) + 1) - y0;
    if (w <= 0 || h <= 0) return true;
    const auto& noise = hazeNoise();
    const float wx = look.wind[0], wy = look.wind[1], t = look.wind[2] / 3600.f;
    const float dx = look.map[0] / tw, dy = look.map[1] / th;
    const float glow[3] = {look.hi[0] * std::lerp(1.04f, 1.41f, look.sun[2]), look.hi[1] * std::lerp(1.06f, 1.69f, look.sun[2]),
                           look.hi[2] * std::lerp(1.08f, 1.82f, look.sun[2])};
    exploredPixels_.resize(std::size_t(w) * h);
    bool drawn = false;
    for (int j = 0; j < h; ++j) {
        const float y = (y0 + j + .5f) * dy;
        for (int i = 0; i < w; ++i) {
            const float g = float(pixels[std::size_t(y0 + j) * tw + x0 + i] & 255) / 255.f;
            auto& out = exploredPixels_[std::size_t(j) * w + i];
            if (g <= 0.f) {
                out = 0;
                continue;
            }
            drawn = true;
            const float x = (x0 + i + .5f) * dx;
            const float u = wx * x + wy * y, v = wx * y - wy * x;
            const float cloud = noiseAt(noise.cloud, HazeNoise::kCloudSize, u / 640 - 82 * t, v / 352 - 4 * t, 0);
            const float billow = noiseAt(noise.cloud, HazeNoise::kCloudSize, u / 640 - 82 * t, v / 352 - 4 * t, 3);
            const float veil =
                noiseAt(noise.cloud, HazeNoise::kCloudSize, u / 492 - 149 * t + billow * .18f, v / 285 - 9 * t + cloud * .18f, 3);
            const float wisp = noiseAt(noise.wisp, HazeNoise::kWispSize, u / 612 - 207 * t + cloud * .29f, v / 258 - 11 * t + veil * .29f, 0);
            const auto ease = [](float k) {
                k = std::clamp(k, 0.f, 1.f);
                return k * k * (3 - 2 * k);
            };
            const float body = std::clamp(.5f + (billow + veil - 1.f) * 1.1f + (cloud - .5f) * .61f, 0.f, 1.f);
            const float wisps = ease((wisp - .19f) / .63f);
            const float rim = g + g * (1 - g) * (cloud - .5f) * 1.6f;
            const float light = std::min(1.f, .06f + .55f * body + .43f * wisps);
            const float alpha = ease(rim) * (.36f + .16f * body + .09f * wisps);
            const auto channel = [&](int k) { return std::lerp(look.lo[k] * .42f, glow[k], light * light) * alpha; };
            out = rgba(channel(0), channel(1), channel(2), alpha);
        }
    }
    if (!drawn) return true;
    if (!explored_ || explored_->w < w || explored_->h < h) {
        if (explored_) SDL_DestroyTexture(explored_);
        explored_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, (w + 31) & ~31, (h + 31) & ~31);
        if (!explored_) return false;
        SDL_SetTextureScaleMode(explored_, SDL_SCALEMODE_LINEAR);
        if (!SDL_SetTextureBlendMode(explored_, SDL_BLENDMODE_BLEND_PREMULTIPLIED)) {
            SDL_DestroyTexture(explored_);
            explored_ = nullptr;
            return false;
        }
    }
    const SDL_Rect region{0, 0, w, h};
    const SDL_FRect src{0, 0, float(w), float(h)}, area{dst.x + sx * x0, dst.y + sy * y0, sx * w, sy * h};
    return SDL_UpdateTexture(explored_, &region, exploredPixels_.data(), w * 4) && SDL_RenderTexture(r_, explored_, &src, &area);
}

void ShroudHaze2D::freeMips(Mips& m) {
    for (SDL_Texture*& t : m.t) {
        if (t) SDL_DestroyTexture(t);
        t = nullptr;
    }
}

// A fine layer with its own half-size levels (SDL's textures have no mip chain): level() picks the one whose texels
// are about a screen pixel, so a zoomed-out view neither shimmers nor aliases.
bool ShroudHaze2D::makeMips(Mips& m, std::vector<std::uint32_t> px, int n) {
    for (SDL_Texture*& t : m.t) {
        t = makeTexture(r_, px, n);
        if (!t) return false;
        if (n > 8) {
            px = halve(px, n);
            n /= 2;
        }
    }
    return true;
}
SDL_Texture* ShroudHaze2D::level(const Mips& m, double texelsPerPx, const HazeLook& look) {
    const double k = std::log2(std::max(1.0, texelsPerPx * double(look.wind[3])));
    return m.t[std::clamp(int(std::floor(k + 0.35)), 0, 3)];
}

// Baked once on first use (~40 ms in a Debug build once the noise is there): everything that does not depend on the
// light.
bool ShroudHaze2D::initTextures() {
    const HazeNoise& nz = hazeNoise();
    const int C = HazeNoise::kCloudSize, W = HazeNoise::kWispSize, N = kBigN;
    // The big shapes (kBigP x kBigP px in the wind's frame: u along it, v across): the slow masses - the cloud noise's
    // alpha once over the period - and the billows - the cloud noise twice. Kept as height + slope (rise per px, the
    // layers at the shader's own heights) for bakeRelief.
    std::vector<float> M(std::size_t(N) * N);
    for (int j = 0; j < N; ++j)
        for (int i = 0; i < N; ++i)
            M[std::size_t(j) * N + std::size_t(i)] = 0.5f + (noiseAt(nz.cloud, C, (i + 0.5) / N, (j + 0.5) / N, 3) - 0.5f) * kMacroGain;
    bigH_.resize(M.size());
    bigGu_.resize(M.size());
    bigGv_.resize(M.size());
    // (The cloud noise one level up, as the shader reads it: soft shapes and soft slopes, no creases.)
    const std::vector<std::uint8_t> soft = hazeNoiseHalf(nz.cloud, C);
    const int S = C / 2;
    const float texel = float(kBigP / N), billow = float(kBigP / 2.0);
    for (int j = 0; j < N; ++j)
        for (int i = 0; i < N; ++i) {
            auto m = [&](int x, int y) { return M[std::size_t((y + N) % N) * N + std::size_t((x + N) % N)]; };
            const double u = (i + 0.5) / N * 2.0, v = (j + 0.5) / N * 2.0;  // (the billows: twice over the period)
            const std::size_t o = std::size_t(j) * N + std::size_t(i);
            auto slope = [&](int c) { return (noiseAt(soft, S, u, v, c) * 255.0f - 128.0f) * (HazeNoise::kSlopeRange / 127.0f); };
            bigH_[o] = M[o] * 0.34f + noiseAt(soft, S, u, v, 0) * 0.26f + 0.15f;  // (+ the smaller layers at their mean)
            bigGu_[o] = (m(i + 1, j) - m(i - 1, j)) / (2 * texel) * 250.0f + slope(1) / billow * 190.0f;
            bigGv_[o] = (m(i, j + 1) - m(i, j - 1)) / (2 * texel) * 250.0f + slope(2) / billow * 190.0f;
        }
    std::vector<std::uint32_t> px(std::size_t(N) * N, 0);
    bigPos_ = makeTexture(r_, px, N);
    bigNeg_ = makeTexture(r_, px, N);
    px.assign(std::size_t(S) * S, 0);
    cloudTone_ = makeTexture(r_, px, S);
    px.assign(std::size_t(C) * C, 0);
    // Warm / cool patches (the cloud noise's alpha at the billows' scale), the gusts' waves (the same alpha, low).
    for (std::size_t k = 0; k < px.size(); ++k) {
        const float m = smooth(0.32f, 0.68f, float(nz.cloud[k * 4 + 3]) / 255.0f);
        px[k] = rgba(m, m, m, m);
    }
    patch_ = makeTexture(r_, px, C);
    for (std::size_t k = 0; k < px.size(); ++k) {
        const float g = smooth(0.55f, 0.9f, float(nz.cloud[k * 4 + 3]) / 255.0f);
        px[k] = rgba(g, g, g, g);
    }
    gust_ = makeTexture(r_, px, C);
    // From the wisp noise: a signed tone (lighter in rgb, darker in alpha: one signed multiply) - the fine turbulence
    // and the sand's granular mottling -, the dark specks of coarser sand (rgb = alpha: a darkening multiply), and
    // the veils' streaks (alpha: what is left of the dust blown out over the ground).
    std::vector<std::uint32_t> st(std::size_t(W) * W), gr(st.size()), vs(st.size());
    for (std::size_t k = 0; k < st.size(); ++k) {
        const float h = float(nz.wisp[k * 4]) / 255.0f, v = (h - 0.5f) * 2.0f, a = float(nz.wisp[k * 4 + 3]) / 255.0f;
        const float pos = std::clamp(v, 0.0f, 1.0f), g = smooth(0.3f, 0.8f, a);
        st[k] = rgba(pos, pos, pos, std::clamp(-v, 0.0f, 1.0f));
        gr[k] = rgba(g, g, g, g);
        vs[k] = rgba(0, 0, 0, 0.16f + 0.84f * smooth(0.3f, 0.7f, h));
    }
    const bool fine = makeMips(stria_, std::move(st), W) && makeMips(grain_, std::move(gr), W) && makeMips(veilStreak_, std::move(vs), W);
    // The edge's clumps (alpha: what the broken zone keeps; the cloud noise one level up) and a round soft blob (alpha:
    // the small gusts' puffs).
    px.assign(std::size_t(S) * S, 0);
    for (std::size_t k = 0; k < px.size(); ++k) px[k] = rgba(0, 0, 0, 0.1f + 0.9f * smooth(0.34f, 0.7f, float(soft[k * 4]) / 255.0f));
    clump_ = makeTexture(r_, px, S);
    // The lightning's glow: hzLightning's fall-off.
    const int L = 64;
    px.assign(std::size_t(L) * L, 0);
    std::vector<std::uint32_t> blob(px.size());
    for (int j = 0; j < L; ++j)
        for (int i = 0; i < L; ++i) {
            const float x = (float(i) + 0.5f) / float(L) * 2 - 1, y = (float(j) + 0.5f) / float(L) * 2 - 1, r2 = x * x + y * y;
            const float g = r2 < 1 ? (1 - r2) * (1 - r2) * std::exp(-1.9f * r2) : 0.0f;
            px[std::size_t(j) * L + std::size_t(i)] = rgba(g, g, g, 1);
            blob[std::size_t(j) * L + std::size_t(i)] = rgba(1, 1, 1, std::max(0.0f, 1.0f - r2));
        }
    glow_ = makeTexture(r_, px, L);
    blob_ = makeTexture(r_, blob, L);
    return bigPos_ && bigNeg_ && cloudTone_ && patch_ && gust_ && glow_ && clump_ && blob_ && fine;
}

// The layers that depend on the light - the big shapes' and the medium clouds' lit / shadowed tone (hazePattern's
// `lit`, `top`, `fold`) - for the look's light: re-baked when it has turned 3 degrees or its height changed (a fixed
// time of day: once; the Cycle: every few seconds, ~2 ms in a Release build).
void ShroudHaze2D::bakeRelief(const HazeLook& look) {
    const float wx = look.wind[0], wy = look.wind[1];
    const float la = look.sun[0] * wx + look.sun[1] * wy, lc = -look.sun[0] * wy + look.sun[1] * wx;  // the light in the wind's frame
    const int key = int(std::lround(std::atan2(lc, la) * (180.0f / 3.14159265f) / 3.0f)) * 64 + int(std::lround(look.lo[3] * 12.0f));
    if (key == bakedLight_) return;
    bakedLight_ = key;
    const float relief = look.lo[3] * 0.9f;
    auto soft = [](float v) { return v / std::sqrt(1.0f + v * v); };
    // The big shapes: the lit tone (added) and the shadowed tone (multiplied in) apart - they overlap.
    const int N = kBigN;
    std::vector<std::uint32_t> pos(bigH_.size()), neg(bigH_.size());
    for (std::size_t k = 0; k < bigH_.size(); ++k) {
        const float lit = soft(-(bigGu_[k] * la + bigGv_[k] * lc) * relief);
        const float dens = smooth(0.38f, 0.66f, bigH_[k] + 0.15f);  // (thin dust lighter, dense dust darker; + the walls and the finer layers the bake leaves out, matched by eye / mean)
        const float p = std::clamp((1.0f - dens) * 0.9f + std::max(lit, 0.0f) * 0.35f, 0.0f, 1.0f);
        const float n = std::min(dens * 0.8f + std::max(-lit, 0.0f) * 0.35f, 1.0f) / 1.15f;
        pos[k] = rgba(p, p, p, 1);
        neg[k] = rgba(n, n, n, n);
    }
    SDL_UpdateTexture(bigPos_, nullptr, pos.data(), N * 4);
    SDL_UpdateTexture(bigNeg_, nullptr, neg.data(), N * 4);
    // The medium clouds, in their own frame (the wind's turned 20 degrees): one signed tone, lit in rgb, shadowed in
    // alpha.
    const int S = HazeNoise::kCloudSize / 2;
    const std::vector<std::uint8_t> half = hazeNoiseHalf(hazeNoise().cloud, HazeNoise::kCloudSize);  // (one level up: soft)
    const float l2a = float(la * kCloudAx[0] + lc * kCloudAx[1]), l2c = float(-la * kCloudAx[1] + lc * kCloudAx[0]);
    std::vector<std::uint32_t> tone(std::size_t(S) * S);
    for (std::size_t k = 0; k < tone.size(); ++k) {
        const float gu = HazeNoise::slope(half[k * 4 + 1]), gv = HazeNoise::slope(half[k * 4 + 2]);
        const float v = soft(-(gu * l2a + gv * l2c) * float(48.0 / kCloudP) * relief) * 0.35f - (float(half[k * 4]) / 255.0f - 0.5f) * 0.9f;
        const float p = std::clamp(v, 0.0f, 1.0f) * 0.9f;
        tone[k] = rgba(p, p, p, std::clamp(-v, 0.0f, 1.0f));
    }
    SDL_UpdateTexture(cloudTone_, nullptr, tone.data(), S * 4);
}

// One baked layer over `area`: the texture's u axis along `ax` (unit, in the map's px; v along its normal), its periods
// perA x perC px, drifted `drift` px along the wind, tinted by the vertex colour (SDL_RenderGeometry ignores the
// texture's colour / alpha mod). The texture repeats: with UVs outside 0..1 (SDL's automatic wrap) or, on the
// software renderer (no wrap), as one quad per texture tile with UVs inside 0..1, clipped to the area.
void ShroudHaze2D::drawLayer(SDL_Texture* tex, const SDL_FRect& area, const SDL_FRect& dst, const HazeLook& look, const double ax[2],
                             double perA, double perC, double drift, SDL_BlendMode blend, const float rgb[3], float alpha, double offU,
                             double offV) {
    if (!tex || !SDL_SetTextureBlendMode(tex, blend)) return;
    const SDL_FColor col{std::clamp(rgb[0], 0.0f, 1.0f), std::clamp(rgb[1], 0.0f, 1.0f), std::clamp(rgb[2], 0.0f, 1.0f),
                         std::clamp(alpha, 0.0f, 1.0f)};
    const double wx = look.wind[0], wy = look.wind[1], cx[2] = {-ax[1], ax[0]};
    const double kx = double(look.map[0]) / dst.w, ky = double(look.map[1]) / dst.h;  // map px per screen px
    // u = a0 + a1 sx + a2 sy, v = b0 + b1 sx + b2 sy (the screen point's map pixel, less the drift, in the layer's frame).
    const double a1 = kx * ax[0] / perA, a2 = ky * ax[1] / perA;
    const double a0 = (-dst.x * kx * ax[0] - dst.y * ky * ax[1] - drift * (wx * ax[0] + wy * ax[1])) / perA + offU;
    const double b1 = kx * cx[0] / perC, b2 = ky * cx[1] / perC;
    const double b0 = (-dst.x * kx * cx[0] - dst.y * ky * cx[1] - drift * (wx * cx[0] + wy * cx[1])) / perC + offV;
    const float sx[4] = {area.x, area.x + area.w, area.x + area.w, area.x};
    const float sy[4] = {area.y, area.y, area.y + area.h, area.y + area.h};
    double u[4], v[4];
    for (int k = 0; k < 4; ++k) {
        u[k] = a0 + a1 * sx[k] + a2 * sy[k];
        v[k] = b0 + b1 * sx[k] + b2 * sy[k];
    }
    const double u0 = std::floor(std::min({u[0], u[1], u[2], u[3]})), v0 = std::floor(std::min({v[0], v[1], v[2], v[3]}));
    static const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_Vertex vert[4];
    if (!noWrap_) {
        for (int k = 0; k < 4; ++k) vert[k] = {SDL_FPoint{sx[k], sy[k]}, col, SDL_FPoint{float(u[k] - u0), float(v[k] - v0)}};
        SDL_RenderGeometry(r_, tex, vert, 4, idx, 6);
        return;
    }
    const double u1 = std::ceil(std::max({u[0], u[1], u[2], u[3]})), v1 = std::ceil(std::max({v[0], v[1], v[2], v[3]}));
    const double det = a1 * b2 - a2 * b1;
    if (std::abs(det) < 1e-12 || (u1 - u0) * (v1 - v0) > 4096) return;
    auto screen = [&](double uu, double vv) {  // the inverse mapping
        const double du = uu - a0, dv = vv - b0;
        return SDL_FPoint{float((du * b2 - dv * a2) / det), float((dv * a1 - du * b1) / det)};
    };
    // (each tile split into pieces of at most ~256 screen px: the software rasteriser refuses big triangles)
    auto len = [&](double du, double dv) {
        const SDL_FPoint p0 = screen(0, 0), p1 = screen(du, dv);
        return std::hypot(double(p1.x - p0.x), double(p1.y - p0.y));
    };
    const int nu = std::clamp(int(std::ceil(len(1, 0) / 256.0)), 1, 32), nv = std::clamp(int(std::ceil(len(0, 1) / 256.0)), 1, 32);
    for (double tu = u0; tu < u1; tu += 1)
        for (double tv = v0; tv < v1; tv += 1)
            for (int i = 0; i < nu; ++i)
                for (int j = 0; j < nv; ++j) {
                    const float s0 = float(i) / float(nu), s1 = float(i + 1) / float(nu);
                    const float t0 = float(j) / float(nv), t1 = float(j + 1) / float(nv);
                    vert[0] = {screen(tu + s0, tv + t0), col, SDL_FPoint{s0, t0}};
                    vert[1] = {screen(tu + s1, tv + t0), col, SDL_FPoint{s1, t0}};
                    vert[2] = {screen(tu + s1, tv + t1), col, SDL_FPoint{s1, t1}};
                    vert[3] = {screen(tu + s0, tv + t1), col, SDL_FPoint{s0, t1}};
                    SDL_RenderGeometry(r_, tex, vert, 4, idx, 6);
                }
}

// The pattern (the twin of hazePattern; the edge is not part of it), built with ADD / MUL only - both keep the target's
// alpha, the edge's coverage. MUL is dst x (src rgb + 1 - src a): with a texture of rgb = a = n and the vertex colour
// (A - k, A) it multiplies by 1 - k n per channel; with rgb = lighter, a = darker it is one signed tone.
void ShroudHaze2D::drawPattern(const SDL_FRect& area, const SDL_FRect& dst, const HazeLook& look) {
    const double t = look.wind[2] * double(storm_motion::kSlowMean), w[2] = {look.wind[0], look.wind[1]};  // (the storm-v5 speed)
    const float det = look.mid[3], fp = look.wind[3];
    float body[3], lift[3], dark[3], gain[3], warmUp[3], darkA = 0, warmA = 0;
    for (int i = 0; i < 3; ++i) {
        const float mid = std::max(look.mid[i], 1e-3f);
        const float cool = 1.0f + (1.0f - look.warm[i]) * 0.2f;
        body[i] = look.mid[i] * cool;                            // the body in the cool patches' tint
        lift[i] = std::max(0.0f, look.hi[i] - look.mid[i]);      // towards the lit tone
        dark[i] = 1.15f * std::max(0.0f, 1.0f - look.lo[i] / mid);  // towards the shadowed tone: x (1 - dark n)
        gain[i] = std::clamp(look.hi[i] / mid - 1.0f, 0.0f, 1.0f);
        warmUp[i] = look.warm[i] / cool - 1.0f;                  // the warm patches against the cool ones
        darkA = std::max(darkA, dark[i]);
        warmA = std::max(warmA, -warmUp[i]);
    }
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_ADD);
    SDL_SetRenderDrawColorFloat(r_, body[0], body[1], body[2], 1.0f);
    SDL_RenderFillRect(r_, &area);
    // Warm (red ochre) patches: x (1 + warmUp m) per channel.
    const float warm[3] = {warmUp[0] + warmA, warmUp[1] + warmA, warmUp[2] + warmA};
    if (!noWrap_) drawLayer(patch_, area, dst, look, w, kBigP / 2, kBigP / 2, kBigV * t, SDL_BLENDMODE_MUL, warm, warmA);
    // The big shapes: their shadowed sides and folds, then their lit sides and tops.
    const float shade[3] = {darkA - dark[0], darkA - dark[1], darkA - dark[2]};
    drawLayer(bigNeg_, area, dst, look, w, kBigP, kBigP, kBigV * t, SDL_BLENDMODE_MUL, shade, darkA);
    drawLayer(bigPos_, area, dst, look, w, kBigP, kBigP, kBigV * t, SDL_BLENDMODE_ADD, lift, 1.0f);
    // The medium clouds rolling over them (one signed tone: lighter by the lit tone's share, darker evenly).
    // (the shader's smaller layers fade into their mip levels when zoomed out: here they are weakened instead)
    const float midK = 1.0f - 0.35f * smooth(1.2f, 3.0f, fp);
    const float meanDark = (dark[0] + dark[1] + dark[2]) / 3.0f / 1.15f * 0.85f * midK;
    const float tone[3] = {gain[0] * 0.85f * midK, gain[1] * 0.85f * midK, gain[2] * 0.85f * midK};
    if (!noWrap_) drawLayer(cloudTone_, area, dst, look, kCloudAx, kCloudP, kCloudP, kCloudV * t, SDL_BLENDMODE_MUL, tone, meanDark, 0.41, 0.23);
    // The fine turbulence and the sand's granular mottling at two scales (signed, around the dust's own tone), the
    // dark specks of coarser sand at two depths (darker only), the rare slow surges (a little denser): nothing lighter
    // than the dust is added. The finest layers all but gone when zoomed out (the shader's mip levels).
    if (!noWrap_) {
        auto grey = [](float v, float out[3]) { out[0] = out[1] = out[2] = v; };
        float g[3];
        const float fineK = 1.0f - 0.6f * smooth(1.2f, 3.0f, fp);
        grey(0.05f * det, g);
        drawLayer(level(stria_, 512.0 / 430.0, look), area, dst, look, kFineAx, 430, 430, 18 * t, SDL_BLENDMODE_MUL, g, g[0], 0.97, 0.16);
        grey(0.10f * det * fineK, g);
        drawLayer(level(stria_, 512.0 / 150.0, look), area, dst, look, kFineAx, 150, 150, 13 * t, SDL_BLENDMODE_MUL, g, g[0], 0.41, 0.13);
        grey(0.12f * det * fineK, g);
        drawLayer(level(stria_, 512.0 / 62.0, look), area, dst, look, kCloudAx, 62, 62, 13 * t, SDL_BLENDMODE_MUL, g, g[0], 0.07, 0.59);
        grey(1.0f - 0.24f * det * fineK, g);
        drawLayer(level(grain_, 512.0 / 150.0, look), area, dst, look, w, 150, 150, 13 * t, SDL_BLENDMODE_MUL, g, 1.0f, 0.13, 0.71);
        grey(1.0f - 0.15f * det * fineK, g);
        drawLayer(level(grain_, 512.0 / 210.0, look), area, dst, look, w, 210, 210, 21 * t, SDL_BLENDMODE_MUL, g, 1.0f, 0.57, 0.29);
        grey(1.0f - 0.06f, g);
        drawLayer(gust_, area, dst, look, w, 3000, 5200, 70 * t, SDL_BLENDMODE_MUL, g, 1.0f);
    }
    // The lightning: its glow alone (no bolt, not shaped by the dust).
    if (look.flash[3] > 0.002f && glow_) {
        const float zx = dst.w / std::max(1.0f, look.map[0]), zy = dst.h / std::max(1.0f, look.map[1]);
        const SDL_FRect r{dst.x + (look.flash[0] - look.flash[2]) * zx, dst.y + (look.flash[1] - look.flash[2]) * zy,
                          2 * look.flash[2] * zx, 2 * look.flash[2] * zy};
        SDL_SetTextureBlendMode(glow_, SDL_BLENDMODE_ADD);
        SDL_SetTextureColorModFloat(glow_, look.flashCol[0] * look.flash[3], look.flashCol[1] * look.flash[3], look.flashCol[2] * look.flash[3]);
        SDL_RenderTexture(r_, glow_, nullptr, &r);
    }
}

bool ShroudHaze2D::drawTextures(SDL_Texture* mask, const SDL_FRect& dst, const SDL_FRect& view, const HazeLook& look) {
    if (!texTried_) {
        texTried_ = true;
        const char* name = SDL_GetRendererName(r_);
        noWrap_ = name && std::strcmp(name, SDL_SOFTWARE_RENDERER) == 0;
        texOk_ = initTextures();
        if (!texOk_) SDL_Log("Sandstorm shroud: texture haze unavailable (%s) - black shroud", SDL_GetError());
    }
    if (!texOk_ || dst.w <= 0 || dst.h <= 0) return false;
    bakeRelief(look);
    // The view: the target is a copy of the current viewport (scale 1, as the map draws).
    float scX = 1, scY = 1;
    SDL_GetRenderScale(r_, &scX, &scY);
    SDL_Rect vp{};
    SDL_GetRenderViewport(r_, &vp);
    if (scX != 1 || scY != 1 || vp.w <= 0 || vp.h <= 0) return false;
    if (!target_ || targetW_ != vp.w || targetH_ != vp.h) {
        for (SDL_Texture** t : {&target_, &scratch_}) {
            if (*t) SDL_DestroyTexture(*t);
            *t = nullptr;
        }
        target_ = createTargetTexture(r_, vp.w, vp.h, "shroudHaze");
        targetW_ = vp.w;
        targetH_ = vp.h;
        if (!target_) return false;
        SDL_SetTextureBlendMode(target_, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(target_, SDL_SCALEMODE_NEAREST);
        // (a second one for the edge's stages: its dust is broken up there before it joins the storm's body)
        if (!noWrap_) scratch_ = createTargetTexture(r_, vp.w, vp.h, "shroudHazeScratch");
        if (scratch_) SDL_SetTextureScaleMode(scratch_, SDL_SCALEMODE_NEAREST);
    }
    SDL_Texture* const scratch = scratch_;
    SDL_Texture* prev = SDL_GetRenderTarget(r_);
    const bool vpSet = SDL_RenderViewportSet(r_), clipOn = SDL_RenderClipEnabled(r_);
    SDL_Rect clip{};
    if (clipOn) SDL_GetRenderClipRect(r_, &clip);
    SDL_BlendMode drawBlend = SDL_BLENDMODE_NONE;
    SDL_GetRenderDrawBlendMode(r_, &drawBlend);
    SDL_FColor drawCol{};
    SDL_GetRenderDrawColorFloat(r_, &drawCol.r, &drawCol.g, &drawCol.b, &drawCol.a);

    // The area to fill: the map on screen, or with the storm beyond the map the whole view (the caller's clip - the
    // map's rect - then does not apply; the software path's tiles are clipped to the area).
    const bool beyond = look.map[2] > 0.5f;
    const float vw = float(vp.w), vh = float(vp.h);
    const SDL_FRect lim = beyond ? view : dst;
    const float ax0 = std::max(0.0f, lim.x), ay0 = std::max(0.0f, lim.y);
    const SDL_FRect area{ax0, ay0, std::min(vw, lim.x + lim.w) - ax0, std::min(vh, lim.y + lim.h) - ay0};
    SDL_Rect areaClip{int(std::floor(area.x)), int(std::floor(area.y)), int(std::ceil(area.x + area.w)) - int(std::floor(area.x)),
                      int(std::ceil(area.y + area.h)) - int(std::floor(area.y))};
    if (clipOn && !beyond) SDL_GetRectIntersection(&areaClip, &clip, &areaClip);
    if (area.w <= 0 || area.h <= 0) return true;  // (nothing of the map / the view to cover)
    {
        // 1. The edge's coverage as the target's alpha (rgb stays 0). Everything is made of copies of the mask: BLEND
        // ones (alpha s + a (1 - s)) raise it and leave 1 where the mask is 1; `shift` px downwind; beyond the map the
        // mask counts as fully dark.
        const float zoom = dst.w / std::max(1.0f, look.map[0]);  // screen px per map px
        const float t = look.wind[2] * storm_motion::kSlowMean;
        const double w[2] = {look.wind[0], look.wind[1]};
        static const float none[3] = {0, 0, 0};
        SDL_SetTextureColorMod(mask, 0, 0, 0);
        auto outside = [&](const SDL_FRect& r, float alpha, SDL_BlendMode blend) {  // the view outside the map's rect r
            if (!beyond) return;
            SDL_SetRenderDrawBlendMode(r_, blend);
            SDL_SetRenderDrawColorFloat(r_, 0, 0, 0, alpha);
            const float x0 = std::clamp(r.x, area.x, area.x + area.w), x1 = std::clamp(r.x + r.w, area.x, area.x + area.w);
            const float y0 = std::clamp(r.y, area.y, area.y + area.h), y1 = std::clamp(r.y + r.h, area.y, area.y + area.h);
            const SDL_FRect out[4] = {{area.x, area.y, x0 - area.x, area.h},
                                      {x1, area.y, area.x + area.w - x1, area.h},
                                      {x0, area.y, x1 - x0, y0 - area.y},
                                      {x0, y1, x1 - x0, area.y + area.h - y1}};
            for (const SDL_FRect& o : out)
                if (o.w > 0 && o.h > 0) SDL_RenderFillRect(r_, &o);
        };
        auto cover = [&](float shift, float alpha) {
            const SDL_FRect r{dst.x + look.wind[0] * shift * zoom, dst.y + look.wind[1] * shift * zoom, dst.w, dst.h};
            SDL_SetTextureBlendMode(mask, SDL_BLENDMODE_BLEND);
            SDL_SetTextureAlphaModFloat(mask, alpha);
            SDL_RenderTexture(r_, mask, nullptr, &r);
            outside(r, alpha, SDL_BLENDMODE_BLEND);
        };
        auto begin = [&](SDL_Texture* tgt) {
            SDL_SetRenderTarget(r_, tgt);
            SDL_SetRenderViewport(r_, nullptr);
            SDL_SetRenderClipRect(r_, nullptr);
            SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_NONE);
            SDL_SetRenderDrawColor(r_, 0, 0, 0, 0);
            SDL_RenderClear(r_);
            SDL_SetRenderClipRect(r_, &areaClip);
        };
        // (dst alpha x src alpha, colour untouched: breaks a coverage up / thins it. A custom blend: not on the
        // software renderer.)
        static const SDL_BlendMode kAlphaMul = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD,
                                                                          SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_SRC_ALPHA,
                                                                          SDL_BLENDOPERATION_ADD);
        SDL_Texture* streak = noWrap_ ? nullptr : level(veilStreak_, 512.0 / 340.0, look);
        const bool staged = streak && scratch && SDL_SetTextureBlendMode(streak, kAlphaMul) && SDL_SetTextureBlendMode(clump_, kAlphaMul) &&
                            SDL_SetTextureBlendMode(mask, kAlphaMul);
        const float sway = 1.0f + 0.14f * std::sin(t * 0.15f) * std::sin(t * 0.05f + 1.0f);  // (the reach breathes a little)
        if (staged) {
            // The storm's end in stages (twin of the shaders' hazeFront).
            // Stages 2 + 3 - the body thinning out, then the broken zone: in the scratch target the mask times the
            // clump noise at the billows' scale (d x c), blended into the target three times: 1 - (1 - d c)^3 - a soft
            // threshold. Where the mask is dark nearly everything is covered (thin spots, no holes), further out only
            // the noise's peaks are: separate clumps with the ground between them.
            // (the mask twice - d^2 c: the dense dust stays on the storm's side, small explored pockets readable - and
            // two clump layers drifting apart, so the puffs grow and thin out instead of only sliding; owner
            // 2026-11-27)
            begin(scratch_);
            cover(0.0f, 1.0f);
            SDL_SetTextureBlendMode(mask, kAlphaMul);
            SDL_RenderTexture(r_, mask, nullptr, &dst);  // (beyond the map: alpha stays as cover set it)
            drawLayer(clump_, area, dst, look, w, 330, 330, 8 * double(t), kAlphaMul, none, 1.0f, 0.57, 0.21);
            const double cw[2] = {-look.wind[1], look.wind[0]};
            drawLayer(clump_, area, dst, look, cw, 470, 470, 3 * double(t), kAlphaMul, none, 1.0f, 0.23, 0.81);
            // The target: the body itself as the mask to the fourth power (1 only where the mask is 1: the hard rule),
            // then those stages over what is left.
            begin(target_);
            SDL_SetTextureBlendMode(mask, SDL_BLENDMODE_NONE);
            SDL_SetTextureAlphaModFloat(mask, 1.0f);
            SDL_RenderTexture(r_, mask, nullptr, &dst);
            outside(dst, 1.0f, SDL_BLENDMODE_NONE);
            SDL_SetTextureBlendMode(mask, kAlphaMul);
            for (int k = 0; k < 3; ++k) SDL_RenderTexture(r_, mask, nullptr, &dst);
            const SDL_FRect all{0, 0, vw, vh};
            SDL_SetTextureBlendMode(scratch_, SDL_BLENDMODE_BLEND);
            for (int k = 0; k < 3; ++k) SDL_RenderTexture(r_, scratch_, nullptr, &all);
            // Stage 4 - the veils: in the scratch target again, the mask and its copies further and further downwind,
            // fainter each (long veils where the wind carries the dust), and the small gusts' puffs - all of it broken
            // into wind-drawn streaks and clumps -, then over the target.
            begin(scratch_);
            cover(132.0f * sway, 0.10f);
            cover(88.0f * sway, 0.15f);
            cover(44.0f * sway, 0.22f);
            cover(0.0f, 0.40f);
            SDL_SetTextureBlendMode(blob_, SDL_BLENDMODE_BLEND);
            for (const auto& q : look.puff) {
                if (q[3] <= 0.002f) continue;
                // (a tongue along the wind: the blob turned into the wind's frame, its head downwind)
                const float cx = dst.x + q[0] * zoom, cy = dst.y + q[1] * zoom, la = q[2] * zoom, lc = q[2] * 0.42f * zoom;
                const float ux = look.wind[0], uy = look.wind[1];
                const SDL_FColor col{0, 0, 0, std::min(1.0f, q[3] * 1.6f)};
                const SDL_Vertex v[4] = {{{cx - ux * la * 1.15f + uy * lc, cy - uy * la * 1.15f - ux * lc}, col, {0, 0}},
                                         {{cx + ux * la * 0.77f + uy * lc, cy + uy * la * 0.77f - ux * lc}, col, {1, 0}},
                                         {{cx + ux * la * 0.77f - uy * lc, cy + uy * la * 0.77f + ux * lc}, col, {1, 1}},
                                         {{cx - ux * la * 1.15f - uy * lc, cy - uy * la * 1.15f + ux * lc}, col, {0, 1}}};
                static const int idx[6] = {0, 1, 2, 0, 2, 3};
                SDL_RenderGeometry(r_, blob_, v, 4, idx, 6);
            }
            drawLayer(streak, area, dst, look, w, 1100, 340, 25 * double(t), kAlphaMul, none, 1.0f, 0.31, 0.77);
            drawLayer(clump_, area, dst, look, w, 190, 190, 12 * double(t), kAlphaMul, none, 1.0f, 0.09, 0.35);
            SDL_SetRenderTarget(r_, target_);  // (back to the target, as it is)
            SDL_SetRenderViewport(r_, nullptr);
            SDL_SetRenderClipRect(r_, &areaClip);
            SDL_SetTextureBlendMode(scratch_, SDL_BLENDMODE_BLEND);
            SDL_RenderTexture(r_, scratch_, nullptr, &all);
        } else {
            // Without custom blends (the software renderer): an even veil downwind under the mask's own soft band.
            begin(target_);
            cover(132.0f * sway, 0.11f);
            cover(88.0f * sway, 0.15f);
            cover(44.0f * sway, 0.19f);
            cover(0.0f, 1.0f);
            cover(0.0f, 0.3f);
        }
        if (beyond) {  // the map's last half cell rises into the storm beyond it
            const float e = 16.0f * zoom;
            const float x0 = dst.x, y0 = dst.y, x1 = dst.x + dst.w, y1 = dst.y + dst.h;
            const SDL_FColor in{0, 0, 0, 0}, rim{0, 0, 0, 1};
            const SDL_Vertex v[16] = {{{x0, y0}, rim, {}},      {{x1, y0}, rim, {}},      {{x1 - e, y0 + e}, in, {}}, {{x0 + e, y0 + e}, in, {}},
                                      {{x1, y0}, rim, {}},      {{x1, y1}, rim, {}},      {{x1 - e, y1 - e}, in, {}}, {{x1 - e, y0 + e}, in, {}},
                                      {{x1, y1}, rim, {}},      {{x0, y1}, rim, {}},      {{x0 + e, y1 - e}, in, {}}, {{x1 - e, y1 - e}, in, {}},
                                      {{x0, y1}, rim, {}},      {{x0, y0}, rim, {}},      {{x0 + e, y0 + e}, in, {}}, {{x0 + e, y1 - e}, in, {}}};
            static const int idx[24] = {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7, 8, 9, 10, 8, 10, 11, 12, 13, 14, 12, 14, 15};
            SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
            SDL_RenderGeometry(r_, nullptr, v, 16, idx, 24);
        }
        SDL_SetTextureBlendMode(mask, SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaModFloat(mask, 1.0f);
        SDL_SetTextureColorMod(mask, 255, 255, 255);
        // 2. The pattern.
        drawPattern(area, dst, look);
        // 3. The edge's colour: thin dust takes the dust's lighter ochre (no dark ring, the dense curtains do not show
        // through the veils): the pattern mixed towards the veil's tone by 1 - coverage (the shaders' hazeOver) -
        // unchanged where the coverage is 1. A custom blend (the target's alpha as a factor): skipped where the
        // renderer has none (software). (No sand strands any more: owner 2026-11-27, no pale streaks at all.)
        static const SDL_BlendMode kVeilMix = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE_MINUS_DST_ALPHA, SDL_BLENDFACTOR_DST_ALPHA,
                                                                         SDL_BLENDOPERATION_ADD, SDL_BLENDFACTOR_ZERO,
                                                                         SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
        if (SDL_SetRenderDrawBlendMode(r_, kVeilMix)) {
            float veil[3];
            for (int i = 0; i < 3; ++i) veil[i] = look.mid[i] + 0.4f * (look.hi[i] - look.mid[i]);
            SDL_SetRenderDrawColorFloat(r_, veil[0], veil[1], veil[2], 1.0f);
            SDL_RenderFillRect(r_, &area);
        }
    }
    // 4. Back to the map: haze x coverage + scene x (1 - coverage); where the mask is fully dark, the haze alone.
    // (With the storm beyond the map the clip is the view's for this draw, then the caller's again.)
    SDL_SetRenderTarget(r_, prev);
    SDL_SetRenderViewport(r_, vpSet ? &vp : nullptr);
    SDL_SetRenderClipRect(r_, beyond ? &areaClip : clipOn ? &clip : nullptr);
    SDL_SetRenderDrawBlendMode(r_, drawBlend);
    SDL_SetRenderDrawColorFloat(r_, drawCol.r, drawCol.g, drawCol.b, drawCol.a);
    const SDL_FRect all{0, 0, vw, vh};
    SDL_RenderTexture(r_, target_, nullptr, &all);
    if (beyond) SDL_SetRenderClipRect(r_, clipOn ? &clip : nullptr);
    return true;
}

}  // namespace d2k::render
