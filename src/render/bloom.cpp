#include "render/bloom.hpp"

#include "render3d/gpu.hpp"
#include "render3d/shader_blobs.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace d2k::render {

namespace {
// dst + src (alpha untouched) and dst - src (the threshold).
SDL_BlendMode addMode() {
    static const SDL_BlendMode m = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD,
                                                              SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
    return m;
}
SDL_BlendMode subMode() {
    static const SDL_BlendMode m =
        SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_REV_SUBTRACT, SDL_BLENDFACTOR_ZERO,
                                   SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
    return m;
}
}  // namespace

Bloom::Bloom(SDL_Renderer* r) : r_(r) {}

Bloom::~Bloom() {
    release();
    if (white_) SDL_DestroyTexture(white_);
    if (state_) SDL_DestroyGPURenderState(state_);
    if (mixState_) SDL_DestroyGPURenderState(mixState_);
    if (dev_ && mixShader_) SDL_ReleaseGPUShader(dev_, mixShader_);
    if (dev_ && linear_) SDL_ReleaseGPUSampler(dev_, linear_);
    if (dev_ && shader_) SDL_ReleaseGPUShader(dev_, shader_);
}

bool Bloom::shaderReady() {
    if (!shaderTried_) {
        shaderTried_ = true;
        const char* off = std::getenv("D2K_BLOOM_NO_SHADER");  // (check: the blended taps on any renderer)
        dev_ = off && *off && *off != '0' ? nullptr : render3d::gpuDeviceOf(r_);
        if (dev_ && render3d::deviceHasShaders(dev_) && render3d::gpuRenderStateOk())
            shader_ = render3d::createShader(dev_, render3d::ShaderId::BloomDownFs, 1, 1);
        if (shader_) {
            SDL_GPURenderStateCreateInfo ci{};
            ci.fragment_shader = shader_;
            state_ = SDL_CreateGPURenderState(r_, &ci);
        }
    }
    return state_ != nullptr;
}

bool Bloom::reduce(SDL_Texture* scene, int srcW, int srcH, bool down, int texels, const float* weights, int n, const SDL_FRect& dst) {
    float tw = 0, th = 0;
    SDL_GetTextureSize(scene, &tw, &th);
    if (int(tw) != srcW || int(th) != srcH || !shaderReady()) return false;
    struct {
        float taps, texel, pad[2];
        float w[8];
    } u{float(n), 1.0f / float(texels), {down ? 1.0f : 0.0f, 0}, {}};
    for (int i = 0; i < n; ++i) u.w[i] = weights[i];
    if (!SDL_SetGPURenderStateFragmentUniforms(state_, 0, &u, sizeof u)) return false;
    SDL_SetTextureBlendMode(scene, SDL_BLENDMODE_NONE);
    SDL_SetGPURenderState(r_, state_);
    bool ok = true;
    if (parts_ && !down) {
        const float kx = dst.w / tw, ky = dst.h / th;
        for (const SDL_FRect& s : *parts_) {
            const SDL_FRect d{s.x * kx, s.y * ky, s.w * kx, s.h * ky};
            ok = ok && SDL_RenderTexture(r_, scene, &s, &d);
        }
    } else
        ok = SDL_RenderTexture(r_, scene, nullptr, &dst);
    SDL_SetGPURenderState(r_, nullptr);
    return ok;
}

// One pass instead of a copy, a blended draw of the glow and another multiply for the grade: each of them would read and write
// the whole picture again.
bool Bloom::mix(SDL_Texture* scene, int srcW, int srcH, const SDL_FRect& dst, float strength, float threshold,
                const std::vector<SDL_FRect>* parts, SDL_Texture* post) {
    static const bool off = std::getenv("D2K_BLOOM_TWO_DRAWS") != nullptr;  // (check: the copy, then apply)
    float tw = 0, th = 0;
    SDL_GetTextureSize(scene, &tw, &th);
    if (off || strength <= 0.001f || int(tw) != srcW || int(th) != srcH || !shaderReady()) return false;
    if (!ensure(srcW, srcH) ||
        SDL_GetNumberProperty(SDL_GetTextureProperties(tmp_[0]), SDL_PROP_TEXTURE_COLORSPACE_NUMBER, SDL_COLORSPACE_SRGB) != SDL_COLORSPACE_SRGB_LINEAR)
        return false;
    SDL_GPUTexture* const postGpu = post ? render3d::gpuTextureOf(post) : nullptr;
    if (post && !postGpu) return false;
    if (SDL_GPUTexture* glow = render3d::gpuTextureOf(tmp_[0]); !mixState_ || mixGlow_ != glow || mixPost_ != postGpu) {
        if (mixState_) SDL_DestroyGPURenderState(mixState_);
        mixState_ = nullptr;
        if (!mixTried_) {
            mixTried_ = true;
            mixShader_ = render3d::createShader(dev_, render3d::ShaderId::BloomMixFs, 3, 1);
            SDL_GPUSamplerCreateInfo si{};
            si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
            si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
            si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            linear_ = SDL_CreateGPUSampler(dev_, &si);
        }
        if (!glow || !mixShader_ || !linear_) return false;
        const SDL_GPUTextureSamplerBinding b[2] = {{glow, linear_}, {postGpu ? postGpu : glow, linear_}};
        SDL_GPURenderStateCreateInfo ci{};
        ci.fragment_shader = mixShader_;
        ci.num_sampler_bindings = 2;
        ci.sampler_bindings = b;
        mixState_ = SDL_CreateGPURenderState(r_, &ci);
        mixGlow_ = glow;
        mixPost_ = postGpu;
        if (!mixState_) return false;
    }
    parts_ = parts && dst.w == tw && dst.h == th ? parts : nullptr;  // (the rest is black: no glow comes from it)
    const bool glowing = compute(scene, srcW, srcH, threshold) != nullptr;
    parts_ = nullptr;
    if (!glowing) return false;
    const float u[20] = {0, 0, 0, strength, 1, 1, post ? 1.0f : 0.0f};  // (TmU)
    SDL_BlendMode blend = SDL_BLENDMODE_NONE;
    SDL_GetTextureBlendMode(scene, &blend);
    SDL_SetTextureBlendMode(scene, SDL_BLENDMODE_NONE);
    bool ok = SDL_SetGPURenderStateFragmentUniforms(mixState_, 0, u, sizeof u) && SDL_SetGPURenderState(r_, mixState_);
    if (parts && dst.w == tw && dst.h == th)
        for (const SDL_FRect& s : *parts) {
            const SDL_FRect d{dst.x + s.x, dst.y + s.y, s.w, s.h};
            ok = ok && SDL_RenderTexture(r_, scene, &s, &d);
        }
    else
        ok = ok && SDL_RenderTexture(r_, scene, nullptr, &dst);
    SDL_SetGPURenderState(r_, nullptr);
    SDL_SetTextureBlendMode(scene, blend);
    return ok;
}

void Bloom::nightTint(const float sun[3], float out[3]) {
    // Night as moonSilver (render3d/lights_msl.hpp): the sun colour bluer than it is red = the moon (1 at night, 0 by
    // day, at dawn and dusk; the Cycle passes smoothly between them). Only the channels the moon has more of than its
    // luminance (blue) get a higher threshold, so warm glows (lamps, headlights, fire) keep theirs. Small: the pale
    // moonlit ground sits right at the threshold (which acts on linear light: SDL takes the colour mod as sRGB on the
    // linear level), and +2.5 % on blue (0.06 x the moon's blue excess) is what turns its glow from blue (B - (R+G)/2
    // = 4.7 / 255 on the E5V1 gravel) to grey (~0.3) - measured 2026-11-26.
    const float ls = std::max(0.299f * sun[0] + 0.587f * sun[1] + 0.114f * sun[2], 1e-4f);
    const float night = std::clamp(((sun[2] - sun[0]) / ls - 0.2f) * 2.6f, 0.0f, 1.0f);
    constexpr float kK = 0.06f;
    for (int i = 0; i < 3; ++i) out[i] = 1.0f + night * kK * std::max(sun[i] / ls - 1.0f, 0.0f);
}

void Bloom::release() {
    for (int i = 0; i < kLevels; ++i) {
        if (lv_[i]) SDL_DestroyTexture(lv_[i]);
        if (tmp_[i]) SDL_DestroyTexture(tmp_[i]);
        lv_[i] = tmp_[i] = nullptr;
    }
    if (hTmp_) {
        SDL_DestroyTexture(hTmp_);
        hTmp_ = nullptr;
    }
    if (mixState_) SDL_DestroyGPURenderState(mixState_);  // (it holds on to tmp_[0])
    mixState_ = nullptr;
    w_ = h_ = 0;
}

bool Bloom::ensure(int w, int h) {
    if (failed_) return false;
    if (w == w_ && h == h_ && lv_[0]) return true;
    release();
    if (!white_) {
        white_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 1, 1);
        if (!white_) return false;
        const Uint32 px = 0xFFFFFFFFu;
        SDL_UpdateTexture(white_, nullptr, &px, 4);
    }
    // Half-float targets where the backend has them (no banding in the faint glow), else 8 bit.
    // Level 0 at a quarter of the view (an eighth on views over 3 Mpx): the glow is wide and soft,
    // so its first level need not be finer, and the fill cost stays small on Retina views.
    const int div = w * h > 3000000 ? 8 : 4;
    div_ = div;
    int lw = std::max(1, w / div), lh = std::max(1, h / div);
    // Half as high with the shader: the taps down the picture lie between two rows each, always the same pairs, so the pass
    // across can take both rows with one filtered read.
    hRows_ = shaderReady() && h % 2 == 0 ? h / 2 : h;
    hTmp_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_RGBA64_FLOAT, SDL_TEXTUREACCESS_TARGET, lw, hRows_);
    if (!hTmp_ && hRows_ != h) hRows_ = h;
    if (!hTmp_) hTmp_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, lw, h);
    if (hTmp_) SDL_SetTextureScaleMode(hTmp_, SDL_SCALEMODE_LINEAR);
    for (int i = 0; i < kLevels; ++i) {
        for (SDL_Texture** t : {&lv_[i], &tmp_[i]}) {
            *t = SDL_CreateTexture(r_, SDL_PIXELFORMAT_RGBA64_FLOAT, SDL_TEXTUREACCESS_TARGET, lw, lh);
            if (!*t) *t = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, lw, lh);
            if (!*t) {
                SDL_Log("Bloom: no render targets (%s) - off", SDL_GetError());
                failed_ = true;
                release();
                return false;
            }
            SDL_SetTextureScaleMode(*t, SDL_SCALEMODE_LINEAR);
        }
        lw_[i] = lw;
        lh_[i] = lh;
        lw = std::max(1, lw / 2);
        lh = std::max(1, lh / 2);
    }
    if (!SDL_SetTextureBlendMode(lv_[0], addMode()) || !SDL_SetTextureBlendMode(white_, subMode())) {
        SDL_Log("Bloom: no custom blend modes (%s) - off", SDL_GetError());
        failed_ = true;
        release();
        return false;
    }
    w_ = w;
    h_ = h;
    return true;
}

bool Bloom::apply(SDL_Texture* scene, int srcW, int srcH, const SDL_FRect& dst, float strength, float threshold,
                  const float* tint) {
    if (strength <= 0.001f) return false;
    if (!compute(scene, srcW, srcH, threshold, tint)) return false;
    float left = strength;
    while (left > 0.001f) {
        const float m = std::min(1.0f, left);
        SDL_SetTextureBlendMode(tmp_[0], addMode());
        SDL_SetTextureColorModFloat(tmp_[0], m, m, m);
        const SDL_FRect s{0, 0, float(lw_[0]), float(lh_[0])};
        SDL_RenderTexture(r_, tmp_[0], &s, &dst);
        left -= m;
    }
    SDL_SetTextureColorModFloat(tmp_[0], 1, 1, 1);
    return true;
}

SDL_Texture* Bloom::compute(SDL_Texture* scene, int srcW, int srcH, float threshold, const float* tint) {
    if (!scene || srcW < 16 || srcH < 16) return nullptr;
    if (!ensure(srcW, srcH)) return nullptr;
    SDL_Texture* target = SDL_GetRenderTarget(r_);
    SDL_Rect vp{}, clip{};
    const bool vpSet = SDL_RenderViewportSet(r_);
    SDL_GetRenderViewport(r_, &vp);
    const bool clipOn = SDL_RenderClipEnabled(r_);
    if (clipOn) SDL_GetRenderClipRect(r_, &clip);
    SDL_BlendMode sceneBlend = SDL_BLENDMODE_NONE;
    SDL_ScaleMode sceneScale = SDL_SCALEMODE_NEAREST;
    SDL_GetTextureBlendMode(scene, &sceneBlend);
    SDL_GetTextureScaleMode(scene, &sceneScale);

    // (whole: what is drawn next replaces every texel, nothing to clear)
    auto into = [&](SDL_Texture* t, bool whole = false) {
        SDL_SetRenderTarget(r_, t);
        SDL_SetRenderViewport(r_, nullptr);
        SDL_SetRenderClipRect(r_, nullptr);
        if (whole) return;
        SDL_SetRenderDrawColor(r_, 0, 0, 0, 255);
        SDL_RenderClear(r_);
    };
    auto draw = [&](SDL_Texture* src, int sw, int sh, int dw, int dh, SDL_BlendMode mode, float mod, float ox = 0,
                    float oy = 0) {
        SDL_SetTextureBlendMode(src, mode);
        SDL_SetTextureColorModFloat(src, mod, mod, mod);
        const SDL_FRect s{0, 0, float(sw), float(sh)};
        const SDL_FRect d{ox, oy, float(dw), float(dh)};
        SDL_RenderTexture(r_, src, &s, &d);
        SDL_SetTextureColorModFloat(src, 1, 1, 1);
    };
    // 1. Quarter/eighth size, minus the threshold. The copy is a separable tent filter twice a level-0 texel wide:
    // n horizontal taps into hTmp_ (lw_[0] x srcH), then n vertical taps into lv_[0] (lw_[0] x lh_[0]), reducing
    // n*n full-resolution reads (16 at 1080p, 64 at 1440p/4K) to 2*n passes with the identical separable weights.
    SDL_SetTextureScaleMode(scene, SDL_SCALEMODE_LINEAR);
    SDL_SetTextureBlendMode(scene, addMode());
    {
        const int n = std::clamp(div_, 1, 8);
        const bool linearTarget = SDL_GetNumberProperty(SDL_GetTextureProperties(lv_[0]), SDL_PROP_TEXTURE_COLORSPACE_NUMBER,
                                                        SDL_COLORSPACE_SRGB) == SDL_COLORSPACE_SRGB_LINEAR;
        auto encodeWeight = [&](float wgt) {
            return linearTarget ? (wgt <= 0.0031308f ? wgt * 12.92f : 1.055f * std::pow(wgt, 1.0f / 2.4f) - 0.055f) : wgt;
        };
        float axisW[8] = {}, sumW = 0;
        for (int i = 0; i < n; ++i) sumW += axisW[i] = float(n - std::abs(2 * i - n + 1));
        const SDL_FRect all{0, 0, float(lw_[0]), float(lh_[0])};
        if (hTmp_) {
            into(hTmp_, !parts_);
            const SDL_FRect hDst{0, 0, float(lw_[0]), float(hRows_)};
            float share[8] = {};
            for (int i = 0; i < n; ++i) share[i] = axisW[i] / sumW;
            const bool across = linearTarget && reduce(scene, srcW, srcH, false, srcW, share, n, hDst);
            if (!across) {
                into(hTmp_);
                SDL_SetTextureBlendMode(scene, addMode());
                for (int i = 0; i < n; ++i) {
                    const float wgt = encodeWeight(share[i]);
                    SDL_SetTextureColorModFloat(scene, wgt, wgt, wgt);
                    const SDL_FRect s{float(2 * i - n + 1), 0.0f, float(srcW), float(srcH)};
                    SDL_RenderTexture(r_, scene, &s, &hDst);
                }
                SDL_SetTextureColorModFloat(scene, 1, 1, 1);
            }
            into(lv_[0], across);
            if (!(across && reduce(hTmp_, lw_[0], hRows_, true, srcH, share, n, all))) {
                into(lv_[0]);
                SDL_SetTextureBlendMode(hTmp_, addMode());
                const float rows = float(hRows_) / float(srcH);
                for (int j = 0; j < n; ++j) {
                    const float wgt = encodeWeight(axisW[j] / sumW);
                    SDL_SetTextureColorModFloat(hTmp_, wgt, wgt, wgt);
                    const SDL_FRect s{0.0f, float(2 * j - n + 1) * rows, float(lw_[0]), float(hRows_)};
                    SDL_RenderTexture(r_, hTmp_, &s, &all);
                }
                SDL_SetTextureColorModFloat(hTmp_, 1, 1, 1);
            }
        } else {
            into(lv_[0]);
            for (int j = 0; j < n; ++j)
                for (int i = 0; i < n; ++i) {
                    const float wgt = encodeWeight(axisW[i] * axisW[j] / (sumW * sumW));
                    SDL_SetTextureColorModFloat(scene, wgt, wgt, wgt);
                    const SDL_FRect s{float(2 * i - n + 1), float(2 * j - n + 1), float(srcW), float(srcH)};
                    SDL_RenderTexture(r_, scene, &s, &all);
                }
            SDL_SetTextureColorModFloat(scene, 1, 1, 1);
        }
    }
    SDL_SetTextureBlendMode(scene, sceneBlend);
    SDL_SetTextureScaleMode(scene, sceneScale);
    {
        // (Per channel, times the tint: nightTint.)
        const float t = std::clamp(threshold, 0.0f, 1.0f);
        float c[3] = {t, t, t};
        if (tint)
            for (int i = 0; i < 3; ++i) c[i] = std::clamp(t * tint[i], 0.0f, 1.0f);
        SDL_SetTextureColorModFloat(white_, c[0], c[1], c[2]);
        const SDL_FRect all{0, 0, float(lw_[0]), float(lh_[0])};
        SDL_RenderTexture(r_, white_, nullptr, &all);
    }
    // 2. Down: a 4-tap blur at each level, then half size for the next. The taps sit 2/3 of a texel off the centre,
    // so each bilinear tap mixes two texels 1/3 : 2/3 and the four make a 3 x 3 box. (They sat a whole texel off: each
    // tap then copied single texels, the 'blur' stamped every bright texel as four dots two texels apart - a lattice
    // of crosses that crawled over the ground as the camera moved: the night's flickering headlight glow and gravel.)
    constexpr float kTap = 2.0f / 3.0f;
    for (int i = 0; i < kLevels; ++i) {
        into(tmp_[i]);
        for (int k = 0; k < 4; ++k)
            draw(lv_[i], lw_[i], lh_[i], lw_[i], lh_[i], addMode(), 0.25f, (k & 1) ? kTap : -kTap, (k & 2) ? kTap : -kTap);
        if (i + 1 < kLevels) {
            into(lv_[i + 1], true);
            draw(tmp_[i], lw_[i], lh_[i], lw_[i + 1], lh_[i + 1], SDL_BLENDMODE_NONE, 1);
        }
    }
    // 3. Up: each wider level added into the next finer one.
    for (int i = kLevels - 1; i > 0; --i) {
        SDL_SetRenderTarget(r_, tmp_[i - 1]);
        SDL_SetRenderViewport(r_, nullptr);
        SDL_SetRenderClipRect(r_, nullptr);
        draw(tmp_[i], lw_[i], lh_[i], lw_[i - 1], lh_[i - 1], addMode(), 0.85f);
    }
    // 4. Back to the caller's target (apply adds tmp_[0] over the view).
    SDL_SetRenderTarget(r_, target);
    SDL_SetRenderViewport(r_, vpSet ? &vp : nullptr);
    SDL_SetRenderClipRect(r_, clipOn ? &clip : nullptr);
    return tmp_[0];
}

}  // namespace d2k::render
