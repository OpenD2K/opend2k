#include "platform/stereo.hpp"

#include "render/hdr.hpp"

#include <algorithm>

namespace d2k::platform {

namespace {
StereoOutput* gStereo = nullptr;
}

StereoOutput* stereoFrame() { return gStereo; }
void setStereoFrame(StereoOutput* s) { gStereo = s; }

StereoOutput::~StereoOutput() {
    if (gStereo == this) gStereo = nullptr;
    release();
}

void StereoOutput::release() {
    if (flat_) SDL_DestroyTexture(flat_);
    flat_ = nullptr;
    for (SDL_Texture*& t : eye_) {
        if (t) SDL_DestroyTexture(t);
        t = nullptr;
    }
    if (ui_) SDL_DestroyTexture(ui_);
    ui_ = nullptr;
    w_ = h_ = 0;
}

SDL_Texture* StereoOutput::makeTarget(int w, int h) const {
    SDL_Texture* t = float_ ? render::Hdr::createTarget(r_, w, h)
                            : SDL_CreateTexture(r_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (!t) SDL_Log("Stereo: could not make a %dx%d target (%s)", w, h, SDL_GetError());
    return t;
}

bool StereoOutput::begin(Layout layout, int outW, int outH, bool floatTargets, float separation, float worldScale, float convergence,
                         bool swapEyes) {
    if (layout == Layout::Off || outW < 2 || outH < 2) {
        release();
        layout_ = Layout::Off;
        return false;
    }
    const SDL_Point size = frameSize(layout, outW, outH);
    const int w = size.x, h = size.y;
    if (!flat_ || w != w_ || h != h_ || floatTargets != float_ || layout != layout_) {
        release();
        float_ = floatTargets;
        flat_ = makeTarget(w, h);
        if (!flat_) {
            layout_ = Layout::Off;
            return false;
        }
        w_ = w;
        h_ = h;
        if (layout != layout_)
            SDL_Log("Stereo: %s, output %dx%d, each eye's frame %dx%d", stereoLayoutName(layout), outW, outH, w, h);
    }
    layout_ = layout;
    eyesUsed_ = uiUsed_ = false;
    separation_ = separation;
    worldScale_ = worldScale;
    convergence_ = convergence;
    swap_ = swapEyes;
    return true;
}

SDL_Texture* StereoOutput::eye(int e) {
    if (!flat_ || e < 0 || e > 1) return nullptr;
    if (!eye_[e]) eye_[e] = makeTarget(w_, h_);
    if (eye_[e]) eyesUsed_ = true;
    return eye_[e];
}

SDL_Texture* StereoOutput::uiLayer() {
    if (!float_ || !flat_) return flat_;
    if (!ui_) {
        ui_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w_, h_);
        if (!ui_) {
            SDL_Log("Stereo: could not make the %dx%d UI layer (%s)", w_, h_, SDL_GetError());
            return flat_;
        }
    }
    uiUsed_ = true;
    return ui_;
}

void StereoOutput::compose(int outW, int outH) {
    if (!flat_) return;
    SDL_SetRenderDrawColor(r_, 0, 0, 0, 255);
    SDL_RenderClear(r_);
    // Each eye's place shows the logical frame: at its own pixels when the sizes match (Full SBS / TB: nearest, an exact
    // copy), else scaled into it (Half SBS / TB squeezed along one axis, SBS aspect shrunk along both: linear).
    const bool eyes = eyesUsed_ && eye_[0] && eye_[1];
    for (int place = 0; place < 2; ++place) {
        const SDL_Rect d = eyeRect(layout_, place, outW, outH);
        const SDL_FRect dst{float(d.x), float(d.y), float(d.w), float(d.h)};
        const SDL_ScaleMode mode = d.w == w_ && d.h == h_ ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR;
        if (eyes) {  // the eye's world, the UI layer over it
            SDL_Texture* e = eye_[swap_ ? 1 - place : place];
            SDL_SetTextureScaleMode(e, mode);
            SDL_SetTextureBlendMode(e, SDL_BLENDMODE_NONE);
            SDL_RenderTexture(r_, e, nullptr, &dst);
        }
        SDL_Texture* const top = eyes && uiUsed_ ? ui_ : flat_;
        SDL_SetTextureScaleMode(top, mode);
        SDL_SetTextureBlendMode(top, eyes ? SDL_BLENDMODE_BLEND_PREMULTIPLIED : SDL_BLENDMODE_NONE);
        SDL_RenderTexture(r_, top, nullptr, &dst);
    }
}

}  // namespace d2k::platform
