#include "platform/ui.hpp"
#include "platform/ui_line.hpp"
#include "platform/pad_glyphs.hpp"
#include "platform/key_routing.hpp"
static_assert(SDLK_ESCAPE == 0x1B && SDLK_BACKSPACE == 0x08, "key_routing.hpp mirrors these");
#include "platform/pointer.hpp"
#include "platform/split_logic.hpp"
#include "platform/option_clips.hpp"

#include "formats/language.hpp"
#include "render/ttf_font.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace d2k::platform {

namespace {
SDL_FColor fc(Colour c) { return {c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f}; }
Colour mix(Colour a, Colour b, float t) {
    auto m = [t](unsigned char x, unsigned char y) { return static_cast<unsigned char>(x + (y - x) * t); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}
// TrueType line height per text-scale unit: matches the original bitmap font's line box.
constexpr float kTtfPxPerScale = 12.5f;
}  // namespace

Ui::Ui(SDL_Renderer* r) : r_(r) {
    std::size_t n = 0;
    if (const unsigned char* d = render::embeddedFont("play_regular", n)) ttfRegular_ = std::make_unique<render::TtfFont>(r, d, n);
    if (const unsigned char* d = render::embeddedFont("play_bold", n)) ttfBold_ = std::make_unique<render::TtfFont>(r, d, n);
    if (ttfRegular_ && !ttfRegular_->ok()) ttfRegular_.reset();
    if (ttfBold_ && !ttfBold_->ok()) ttfBold_.reset();
}

Ui::~Ui() = default;

bool Ui::modernOn() const { return modern_ && ttfRegular_; }

render::TtfFont* Ui::ttf() const {
    if (!modernOn()) return nullptr;
    return bold_ && ttfBold_ ? ttfBold_.get() : ttfRegular_.get();
}

float Ui::ttfPx(float scale) const { return std::max(8.0f, std::round(kTtfPxPerScale * scale)); }

SDL_Point& Ui::fullWindow() {
    static SDL_Point p{0, 0};
    return p;
}

namespace {
float textScaleFor(int w, int h, float share) {
    // Auto text size: proportional to the output (height-limited), in quarter steps rounded up (never the old coarse integer
    // jumps: 1280x720 used to drop to half the 1280x800 size), crisp because the font is rasterised at this size. Issue #33.
    const auto of = [&](int ow, int oh) {
        return std::max(1.0f, std::ceil(std::min(ow / 640.0f, oh / 400.0f) * share * 4.0f - 0.001f) / 4.0f);
    };
    const SDL_Point full = Ui::fullWindow();
    return full.x > 0 ? splitScaleFloor(of(w, h), of(full.x, full.y)) : of(w, h);
}
}  // namespace

float Ui::labelScaleFor(int w, int h) { return textScaleFor(w, h, 0.8f); }
float Ui::bodyScaleFor(int w, int h) { return textScaleFor(w, h, 0.5f); }

// ---- input -------------------------------------------------------------------------------

namespace {
constexpr float kTouchSlop = 10;  // points a finger travels before a press becomes a drag
}

void Ui::handleEvent(const SDL_Event& e) {
    // Touch distances / speeds are in points; positions arrive in output pixels.
    const float ppp = (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_UP) ? pixelsPerPoint(r_) : 1.0f;
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION:
        mx_ = e.motion.x;
        my_ = e.motion.y;
        mouseMoved_ = true;
        if (touchDown_ && e.motion.which == SDL_TOUCH_MOUSEID) {
            const float dx = mx_ - tx0_, dy = my_ - ty0_;
            if (touchMode_ == TouchMode::Pending) {
                if (std::abs(dy) > kTouchSlop * ppp && std::abs(dy) >= std::abs(dx)) {
                    touchMode_ = TouchMode::Scroll;  // the press is cancelled: nothing activates
                    pressId_ = -1;
                    dragId_ = -1;
                    scrollDrag_ = false;
                    tLastY_ = my_;
                    touchVel_ = 0;
                } else if (std::abs(dx) > kTouchSlop * ppp) {
                    touchMode_ = TouchMode::Horizontal;
                }
            }
            if (touchMode_ == TouchMode::Scroll) {
                const Uint64 now = SDL_GetTicksNS();
                const float d = my_ - tLastY_;
                const double dt = tLastMove_ ? double(now - tLastMove_) / 1e9 : 0;
                if (dt > 0.0005) touchVel_ = 0.6f * touchVel_ + 0.4f * float(d / dt);  // pixels per second
                touchAccum_ += d;
                tLastY_ = my_;
                tLastMove_ = now;
            }
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        mx_ = e.button.x;
        my_ = e.button.y;
        if (e.button.button == SDL_BUTTON_LEFT) {
            mousePressed_ = true;
            mouseDown_ = true;
            touchDown_ = touchPress_ = e.button.which == SDL_TOUCH_MOUSEID;
            touchMode_ = TouchMode::Pending;
            touchScrolled_ = false;
            momentum_ = 0;  // a new touch stops a flick
            if (touchDown_) {
                tx0_ = mx_;
                ty0_ = my_;
                tLastMove_ = 0;
                touchUsed_ = true;
            }
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        mx_ = e.button.x;
        my_ = e.button.y;
        if (e.button.button == SDL_BUTTON_LEFT) {
            mouseReleased_ = true;
            mouseDown_ = false;
            if (touchDown_ && touchMode_ == TouchMode::Scroll) {
                touchScrolled_ = true;  // clicked() stays false for this release
                const bool fresh = tLastMove_ && SDL_GetTicksNS() - tLastMove_ < 100'000'000ull;
                momentum_ = fresh && std::abs(touchVel_) > 150 * ppp ? std::clamp(touchVel_, -4000.0f * ppp, 4000.0f * ppp) : 0;
            }
            touchDown_ = false;
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL: wheel_ += e.wheel.y; break;
    case SDL_EVENT_TEXT_INPUT:
        if (e.text.text) typed_ += e.text.text;
        break;
    case SDL_EVENT_KEY_DOWN:
        anyKey_ = true;
        if (!e.key.repeat) {  // the raw key (takeKeyPress: the key rebinding page)
            keySc_ = e.key.scancode;
            keyMod_ = e.key.mod;
        }
        switch (e.key.key) {
        case SDLK_UP: --vert_; break;
        case SDLK_DOWN: ++vert_; break;
        case SDLK_LEFT: --horiz_; break;
        case SDLK_RIGHT: ++horiz_; break;
        case SDLK_PAGEUP: page_ -= 1; break;
        case SDLK_PAGEDOWN: page_ += 1; break;
        case SDLK_TAB: tab_ += (e.key.mod & SDL_KMOD_SHIFT) ? -1 : 1; break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
        case SDLK_SPACE: activate_ = true; break;
        case SDLK_ESCAPE: back_ = true; break;
        case SDLK_BACKSPACE: {
            // Backspace is "back" only when no text field has the keyboard (SDL text input off); while
            // typing it edits the text, and must never leave the page / the game.
            SDL_Window* focus = SDL_GetKeyboardFocus();
            if (platform::keyIsBack(SDLK_BACKSPACE, focus && SDL_TextInputActive(focus))) back_ = true;
            ++backspaces_;
            break;
        }
        default: break;
        }
        break;
    default: break;
    }
}

void Ui::beginFrame() {
    count_ = 0;
    hoverId_ = -1;
    // D2K_TEST_HOVER=x,y (output pixels): the pointer stays there (screenshots of hover descriptions, no events needed).
    static const char* const testHover = std::getenv("D2K_TEST_HOVER");
    if (testHover && *testHover) {
        float hx = 0, hy = 0;
        if (std::sscanf(testHover, "%f,%f", &hx, &hy) == 2) mx_ = hx, my_ = hy;
    }
    // Touch scrolling this frame: the finger's travel since the last frame, or the flick's momentum.
    const Uint64 now = SDL_GetTicksNS();
    const float dt = lastFrameNs_ ? std::min(0.1f, float(double(now - lastFrameNs_) / 1e9)) : 0;
    lastFrameNs_ = now;
    touchPx_ = touchAccum_;
    touchAccum_ = 0;
    if (momentum_ != 0 && !touchDown_) {
        touchPx_ += momentum_ * dt;
        momentum_ *= std::exp(-3.5f * dt);
        if (std::abs(momentum_) < 30) momentum_ = 0;
    }
    if (lastCount_ > 0 && skipClamp_ == 0) focus_ = std::clamp(focus_, 0, lastCount_ - 1);
}

// The small (i) mark right after a row's label: its place (the label as drawn, unshortened).
SDL_FRect Ui::infoRect(const SDL_FRect& r, const std::string& label) const {
    const float s = textScale, d = std::round(textHeight(s) * 0.62f);
    return SDL_FRect{r.x + 10 * s + textWidth(label, s) + 6 * s, r.y + std::round((r.h - d) / 2), d, d};
}

// Over the label half of the row or the (i) mark (not the value: the tip would cover what is being chosen; owner
// 2026-12-05).
bool Ui::overDescribed(const SDL_FRect& r, const std::string& label, float valueLeft) const {
    if (hovered(SDL_FRect{r.x, r.y, describeZoneWidth(r.w, valueLeft - r.x), r.h})) return true;
    return !label.empty() && hovered(infoRect(r, label));
}

bool Ui::padDescribes(int id, const SDL_FRect& r) {
    if (!padDesc_ || focus_ != id) return false;
    if (!padHoldButton_) {  // (no button to hold: the footer line)
        tipFooter_ = true;
        return true;
    }
    if (!padHeld_) {
        padTipAvailable_ = true;
        return false;
    }
    tipRowX_ = r.x;
    return true;
}

void Ui::autoDescribe(const SDL_FRect& r, const std::string& label, float valueLeft) {
    if (inlineHelp_) {
        if (const render::OptionHelp* h = render::optionHelp(label)) setTip(r, h->text, h->clip);
        return;
    }
    if (padDesc_) {
        if (!render::optionHelp(label) || !padDescribes(count_ - 1, r)) return;
    } else if (!overDescribed(r, label, valueLeft)) {
        return;
    }
    if (const render::OptionHelp* h = render::optionHelp(label)) setTip(r, h->text, h->clip);
}

// Draws the (i) mark after the label of a row that has a description, when it fits before `maxX`.
void Ui::infoMark(const SDL_FRect& r, const std::string& label, float maxX) {
    if (!render::optionHelp(label)) return;
    const SDL_FRect m = infoRect(r, label);
    if (m.x + m.w > maxX) return;
    const bool on = hovered(m) || (!tip_.empty() && tipRowTop_ == r.y && tipRowBottom_ == r.y + r.h);
    const Colour c = on ? theme::kAccent : theme::kDim;
    // A small ring (triangle strip between two circles) with an "i" in it.
    const float cx = m.x + m.w / 2, cy = m.y + m.h / 2, ro = m.w / 2, ri = std::max(0.5f, ro - std::max(1.f, m.w * 0.11f));
    constexpr int kSeg = 20;
    SDL_Vertex v[(kSeg + 1) * 2];
    int idx[kSeg * 6];
    const SDL_FColor fc{c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
    for (int k = 0; k <= kSeg; ++k) {
        const float a = 6.2831853f * float(k) / kSeg, ca = std::cos(a), sa = std::sin(a);
        v[k * 2] = SDL_Vertex{{cx + ca * ro, cy + sa * ro}, fc, {0, 0}};
        v[k * 2 + 1] = SDL_Vertex{{cx + ca * ri, cy + sa * ri}, fc, {0, 0}};
    }
    for (int k = 0; k < kSeg; ++k) {
        const int b = k * 2;
        const int q[6] = {b, b + 1, b + 2, b + 1, b + 3, b + 2};
        for (int j = 0; j < 6; ++j) idx[k * 6 + j] = q[j];
    }
    SDL_RenderGeometry(r_, nullptr, v, (kSeg + 1) * 2, idx, kSeg * 6);
    const float w = std::max(1.f, std::round(m.w * 0.13f));
    fill(SDL_FRect{std::round(cx - w / 2), std::round(m.y + m.h * 0.22f), w, w}, c);                 // the dot
    fill(SDL_FRect{std::round(cx - w / 2), std::round(m.y + m.h * 0.42f), w, std::round(m.h * 0.36f)}, c);  // the stem
}

void Ui::describe(const SDL_FRect& r, const std::string& description, const char* clip) {
    if (inlineHelp_) {
        setTip(r, description, clip);
        return;
    }
    if (description.empty()) return;
    if (padDesc_) {
        if (!padDescribes(count_ - 1, r)) return;  // (the widget just drawn is the described row)
    } else if (!hovered(SDL_FRect{r.x, r.y, describeZoneWidth(r.w, r.w), r.h})) {
        return;
    }
    setTip(r, description, clip);
}

void Ui::setTip(const SDL_FRect& r, const std::string& description, const char* clip) {
    if (description.empty()) return;
    if (inlineHelp_) {
        const bool point = !padDesc_ && hovered(r);
        if (point || (!activeHelp_.underPointer && count_ - 1 == focus_)) activeHelp_ = {description, clip ? clip : "", point};
        return;
    }
    tip_ = description;
    tipClip_ = clip ? clip : "";
    tipScale_ = textScale;
    tipModern_ = modern_;
    tipRowTop_ = r.y;
    tipRowBottom_ = r.y + r.h;
    // A row inside a scroll area (the options panel): the tip should stay inside that panel too, not cover the
    // buttons under it (Back) - endFrame prefers the side of the row where it fits within the area.
    tipAreaTop_ = scrolling_ ? scrollView_.y : 0;
    tipAreaBottom_ = scrolling_ ? scrollView_.y + scrollView_.h : 0;
}

void Ui::rowNote(const SDL_FRect& r, const std::string& label, const std::string& note) {
    if (note.empty()) return;
    const float s = textScale, ns = s * 0.8f;
    float x = r.x + 10 * s + textWidth(label, s) + 8 * s;
    if (render::optionHelp(label)) x = infoRect(r, label).x + infoRect(r, label).w + 6 * s;  // after the (i) mark
    const float w = textWidth(note, ns);
    if (x + w > r.x + r.w * 0.47f) return;  // (a choice's value starts about half way along the row)
    text(note, x, r.y + (r.h - textHeight(ns)) / 2, theme::kDim, ns);
}

void Ui::extendDescription(const SDL_FRect& r, const std::string& extra) {
    if (tip_.empty() || extra.empty() || tipRowTop_ != r.y || tipRowBottom_ != r.y + r.h) return;
    tip_ += " " + extra;  // (only the row described this frame, checked above)
}

void Ui::endFrame() {
    if (!tip_.empty() && tipFooter_) {  // gamepad without a hold button: the focused row's description as a bottom line
        int ow = 0, oh = 0;
        SDL_GetCurrentRenderOutputSize(r_, &ow, &oh);
        const float s = textScale * 0.85f, pad = 8 * s, w = std::min(float(ow) - 32, 900 * textScale);
        const float th = wrapped(tip_, SDL_FRect{0, 0, w - 2 * pad, 4000}, theme::kText, s, 0, false);
        const SDL_FRect box{std::round((float(ow) - w) / 2), float(oh) - th - 2 * pad - 10 * textScale, w, th + 2 * pad};
        panel(box, Colour{20, 14, 10, 225});
        wrapped(tip_, SDL_FRect{box.x + pad, box.y + pad, w - 2 * pad, th + 2}, theme::kText, s);
        tip_.clear();
        tipClip_.clear();
    } else if (!tip_.empty()) {  // the hover description, over everything drawn this frame
        const bool prevModern = modern_;
        modern_ = tipModern_;
        int ow = 0, oh = 0;
        SDL_GetCurrentRenderOutputSize(r_, &ow, &oh);
        // The clip above the text (a looping sprite sheet; none when the file is missing): the box is as wide as the
        // clip's frame (at most 360 units: assets/option-clips are 360 x 225) plus the padding, the text below it.
        const OptionClipFrame clip = tipClip_.empty() ? OptionClipFrame{} : OptionClips::frame(r_, tipClip_, SDL_GetTicksNS());
        const float s = tipScale_, pad = 8 * s;
        const float clipUnits = clip.texture ? std::min(clip.width, 360.0f) : 0;
        const float w = std::min(float(ow) - 16, std::max(340.0f, clipUnits + 16) * s);
        const float th = wrapped(tip_, SDL_FRect{0, 0, w - 2 * pad, 4000}, theme::kText, s, 0, false);
        const float cw = clip.texture ? std::min(w - 2 * pad, std::floor(clipUnits * s)) : 0, ch = clip.texture ? std::floor(cw / clip.aspect) : 0;
        const float bh = th + 2 * pad + (clip.texture ? ch + pad : 0);
        // Below the described row; above it when there is no room below (a row near the bottom), never over it. The
        // height includes the clip. A row in a scroll area (the options panel) keeps its tip inside that area when one
        // side has room (so a tip with a clip does not run over the Back button under the panel); else the output.
        float by = tipRowBottom_ + 4 * s;
        const float above = tipRowTop_ - 4 * s - bh;
        const float areaTop = tipAreaBottom_ > 0 ? std::max(8.0f, tipAreaTop_) : 8.0f;
        const float areaBottom = tipAreaBottom_ > 0 ? std::min(float(oh) - 8, tipAreaBottom_) : float(oh) - 8;
        if (by + bh > areaBottom && above >= areaTop) by = above;
        else if (by + bh > float(oh) - 8 && above >= 8) by = above;
        const float anchorX = tipRowX_ >= 0 ? tipRowX_ + 24 * s : mx_ + 14 * s;  // gamepad: the focused row, not the pointer
        const SDL_FRect box{std::clamp(anchorX, 8.0f, std::max(8.0f, float(ow) - w - 8)),
                            std::clamp(by, 8.0f, std::max(8.0f, float(oh) - bh - 8)), w, bh};
        panel(box, Colour{20, 14, 10, 240});
        float ty = box.y + pad;
        if (clip.texture) {
            const SDL_FRect dst{box.x + (w - cw) / 2, ty, cw, ch};
            SDL_RenderTexture(r_, clip.texture, &clip.src, &dst);
            outline(dst, Colour{0, 0, 0, 220});
            ty += ch + pad;
        }
        wrapped(tip_, SDL_FRect{box.x + pad, ty, w - 2 * pad, th + 2}, theme::kText, s);
        modern_ = prevModern;
        tip_.clear();
        tipClip_.clear();
    } else if (padDesc_ && padTipAvailable_) {
        // Gamepad: the focused row has a description - a small hint at the bottom centre: "[Y] Hold: description".
        int ow = 0, oh = 0;
        SDL_GetCurrentRenderOutputSize(r_, &ow, &oh);
        const float s = textScale, gh = std::round(20 * s), gap = 6 * s, pad = 8 * s;
        const std::string label = render::tr("Hold: description");
        const float gw = padGlyphWidth(*this, SDL_GAMEPAD_BUTTON_NORTH, padType_, gh);
        const float tw = textWidth(label, s * 0.9f), w = pad + gw + gap + tw + pad, h = gh + 2 * pad;
        const SDL_FRect box{std::round(float(ow) - w - 16 * s), float(oh) - h - 10 * s, w, h};  // (bottom right, beside Back)
        panel(box, Colour{20, 14, 10, 220});
        drawPadGlyph(*this, SDL_GAMEPAD_BUTTON_NORTH, padType_, box.x + pad + gw / 2, box.y + h / 2, gh);
        text(label, box.x + pad + gw + gap, box.y + (h - textHeight(s * 0.9f)) / 2, theme::kText, s * 0.9f);
    }
    padTipAvailable_ = false;
    tipFooter_ = false;
    tipRowX_ = -1;
    const int n = count_;
    if (skipClamp_ > 0) --skipClamp_;
    keyFocusMoved_ = false;
    if (n > 0) {
        const int delta = vert_ + horiz_ + tab_;
        if (delta) {
            focus_ = ((focus_ + delta) % n + n) % n;
            keyFocusMoved_ = true;  // a scroll area brings the new focus into view next frame
        }
    }
    if (!mouseDown_) scrollDrag_ = false;
    lastCount_ = n;
    if (mouseReleased_) { pressId_ = -1; dragId_ = -1; }
    if (mouseReleased_) touchScrolled_ = false;
    if (!touchDown_ && mouseReleased_) touchPress_ = false;
    touchPx_ = 0;  // unconsumed travel is dropped
    mouseMoved_ = mousePressed_ = mouseReleased_ = false;
    wheel_ = 0;
    vert_ = horiz_ = tab_ = page_ = 0;
    activate_ = back_ = anyKey_ = false;
    keySc_ = SDL_SCANCODE_UNKNOWN;
    typed_.clear();
    backspaces_ = 0;
}

bool Ui::hovered(const SDL_FRect& r) const {
    if (scrolling_ && !(mx_ >= scrollView_.x && mx_ < scrollView_.x + scrollView_.w && my_ >= scrollView_.y &&
                        my_ < scrollView_.y + scrollView_.h))
        return false;
    return mx_ >= r.x && mx_ < r.x + r.w && my_ >= r.y && my_ < r.y + r.h;
}

float Ui::touchScroll(const SDL_FRect& r) {
    if (touchPx_ == 0) return 0;
    if (!(tx0_ >= r.x && tx0_ < r.x + r.w && ty0_ >= r.y && ty0_ < r.y + r.h)) return 0;
    if (scrolling_ && !(tx0_ >= scrollView_.x && tx0_ < scrollView_.x + scrollView_.w && ty0_ >= scrollView_.y &&
                        ty0_ < scrollView_.y + scrollView_.h))
        return 0;
    const float px = touchPx_;
    touchPx_ = 0;
    return px;
}

void Ui::noteFocus(int id, const SDL_FRect& r) {
    if (scrolling_ && focus_ == id) {
        scrollFocus_ = r;
        scrollFocusSeen_ = true;
    }
}

float Ui::beginScroll(const SDL_FRect& view, float& scroll, float contentH, float barW) {
    scrolling_ = true;
    scrollFocusSeen_ = false;
    scrollView_ = view;
    scrollRef_ = &scroll;
    scrollContentH_ = contentH;
    scrollBarW_ = barW;
    scroll = std::clamp(scroll, 0.f, std::max(0.f, contentH - view.h));
    scrollHadClip_ = SDL_RenderClipEnabled(r_);
    SDL_GetRenderClipRect(r_, &scrollOldClip_);
    // Focus rings are drawn 2 px outside a widget: keep them visible at the edges.
    const SDL_Rect clip{int(view.x) - 3, int(view.y), int(std::ceil(view.w)) + 6, int(std::ceil(view.h))};
    SDL_SetRenderClipRect(r_, &clip);
    return view.y - scroll;
}

void Ui::endScroll() {
    if (!scrolling_) return;
    SDL_SetRenderClipRect(r_, scrollHadClip_ ? &scrollOldClip_ : nullptr);
    scrolling_ = false;
    float& scroll = *scrollRef_;
    const SDL_FRect& v = scrollView_;
    const float maxScroll = std::max(0.f, scrollContentH_ - v.h);
    const bool in = mx_ >= v.x && mx_ < v.x + v.w + scrollBarW_ + 4 && my_ >= v.y && my_ < v.y + v.h;
    if (in && wheel_ != 0) {  // (lists inside the area take the wheel first)
        scroll -= wheel_ * std::max(24.f, v.h / 8);
        wheel_ = 0;
    }
    if (touchPx_ != 0 && tx0_ >= v.x && tx0_ < v.x + v.w + scrollBarW_ + 4 && ty0_ >= v.y && ty0_ < v.y + v.h) {
        scroll -= touchPx_;  // (lists inside took theirs already)
        touchPx_ = 0;
        if (scroll <= 0 || scroll >= maxScroll) momentum_ = 0;  // a flick stops at the ends
    }
    if (keyFocusMoved_ && scrollFocusSeen_) {  // keyboard focus: scroll it into view
        const float margin = 6;
        if (scrollFocus_.y < v.y) scroll -= v.y - scrollFocus_.y + margin;
        else if (scrollFocus_.y + scrollFocus_.h > v.y + v.h) scroll += scrollFocus_.y + scrollFocus_.h - (v.y + v.h) + margin;
    }
    if (maxScroll > 0) {
        const SDL_FRect track{v.x + v.w + 2, v.y, scrollBarW_, v.h};
        const float th = std::max(20.f, v.h * v.h / scrollContentH_);
        const bool overTrack = mx_ >= track.x - 2 && mx_ < track.x + track.w + 2 && my_ >= track.y && my_ < track.y + track.h;
        if (overTrack && mousePressed_) {
            scrollDrag_ = true;
            scrollDragOrigin_ = {track.x, track.y};
        }
        const bool dragging = scrollDrag_ && scrollDragOrigin_.x == track.x && scrollDragOrigin_.y == track.y;
        if (dragging && mouseDown_) scroll = (my_ - v.y - th / 2) / std::max(1.f, v.h - th) * maxScroll;
        scroll = std::clamp(scroll, 0.f, maxScroll);
        fill(track, Colour{0, 0, 0, 120});
        fill({track.x + 1, v.y + (v.h - th) * (scroll / maxScroll), track.w - 2, th},
             dragging || overTrack ? Colour{240, 184, 80, 230} : Colour{200, 140, 60, 200});
    }
    scroll = std::clamp(scroll, 0.f, maxScroll);
}

bool Ui::pressAndRelease(int id, bool hover) {
    if (hover && mouseMoved_) focus_ = id;
    if (hover && mousePressed_) { pressId_ = id; focus_ = id; }
    return hover && mouseReleased_ && pressId_ == id;
}

// ---- text --------------------------------------------------------------------------------

float Ui::textWidth(const std::string& s, float scale) const {
    if (render::TtfFont* f = ttf()) return f->width(s, ttfPx(scale));
    if (font_) return font_->width(s, scale);
    return float(s.size()) * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE * scale;
}

// D2K_UI_METRICS=1 (check): logs every text's height and every button's / row's height in output pixels
// (tools/phone_metrics.py compares two builds page by page: no page may get smaller on a phone, GitHub #109).
namespace {
void metric(const char* kind, const std::string& label, float h) {
    static const bool on = std::getenv("D2K_UI_METRICS") != nullptr;
    if (on && !label.empty()) SDL_Log("UIM|%s|%.1f|%s", kind, double(h), label.c_str());
}
}  // namespace

float Ui::textHeight(float scale) const {
    if (render::TtfFont* f = ttf()) return f->lineHeight(ttfPx(scale));
    if (font_) return font_->height(scale);
    return SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE * scale;
}

float Ui::text(const std::string& s, float x, float y, Colour c, float scale, Align a, bool shadow) {
    metric("text", s, textHeight(scale));
    const float w = textWidth(s, scale);
    if (a == Align::Centre) x -= w / 2;
    else if (a == Align::Right) x -= w;
    x = std::round(x);
    y = std::round(y);
    if (render::TtfFont* f = ttf()) {
        const float px = ttfPx(scale);
        if (shadow) {
            const float o = std::max(1.0f, std::round(px / 14));
            f->draw(s, x + o, y + o, px, Colour{0, 0, 0, static_cast<unsigned char>(c.a * 0.75f)});
        }
        return f->draw(s, x, y, px, c);
    }
    if (font_) return font_->draw(s, x, y, c, scale, shadow);
    float sx = 1, sy = 1;
    SDL_GetRenderScale(r_, &sx, &sy);
    SDL_SetRenderScale(r_, scale, scale);
    if (shadow) {
        SDL_SetRenderDrawColor(r_, 0, 0, 0, c.a * 3 / 4);
        SDL_RenderDebugText(r_, x / scale + 1, y / scale + 1, s.c_str());
    }
    SDL_SetRenderDrawColor(r_, c.r, c.g, c.b, c.a);
    SDL_RenderDebugText(r_, x / scale, y / scale, s.c_str());
    SDL_SetRenderScale(r_, sx, sy);
    return w;
}

void Ui::startText(SDL_Window* window) {
    if (window) SDL_StartTextInput(window);
    typed_.clear();
    backspaces_ = 0;
}

void Ui::textField(const SDL_FRect& r, const std::string& label, const std::string& value, bool editing, bool placeholder, LineEdit* edit,
                   float scale) {
    const float s = scale > 0 ? scale : textScale;
    const bool hover = hovered(r);
    fill(r, Colour{12, 8, 5, 210});
    outline(r, editing ? theme::kAccent : hover ? Colour{190, 140, 80, 255} : theme::kEdge, 1);
    float x = r.x + 6 * s;
    const float ty = r.y + (r.h - textHeight(s)) / 2;
    if (!label.empty() && placeholder) {  // no label column: the text starts at the field's edge; the label is a hint while empty
        if (value.empty() && !editing) text(label, x, ty, theme::kDim, s);
    } else if (!label.empty()) {
        text(label, x, ty, theme::kDim, s);
        x = r.x + std::max(r.w * 0.34f, textWidth(label, s) + 14 * s);
    }
    std::string shown = value;
    const bool caret = editing && (SDL_GetTicks() / 500) % 2 == 0;
    const float room = r.x + r.w - 6 * s - x;
    if (editing && edit) {
        const auto first = std::min(edit->anchor, edit->caret);
        auto before = value.substr(0, edit->caret);
        const float cursor = textWidth(before, s);
        const float tail = cursor + textWidth(edit->composition, s);
        const float inner = std::max(1.f, room - 2 * s);
        edit->scroll = std::clamp(edit->scroll, std::max(0.f, tail - inner), tail);
        if (textWidth(shown + edit->composition, s) <= inner) edit->scroll = 0;
        // A horizontally scrolled value must not paint over the field's label.
        const float clipLeft = x - 3 * s;
        x -= edit->scroll;
        const bool clipped = SDL_RenderClipEnabled(r_);
        SDL_Rect old{}, clip{int(clipLeft), int(r.y), std::max(1, int(r.x + r.w - 3 * s - clipLeft)), int(r.h)};
        SDL_GetRenderClipRect(r_, &old);
        if (clipped) {
            SDL_Rect both{};
            if (!SDL_GetRectIntersection(&old, &clip, &both)) return;
            clip = both;
        }
        SDL_SetRenderClipRect(r_, &clip);
        if (edit->caret != edit->anchor) {
            const float lead = textWidth(value.substr(0, first), s);
            fill({x + lead, ty, textWidth(edit->selection(), s), textHeight(s)}, {135, 85, 32, 235});
        }
        text(before, x, ty, theme::kText, s);
        if (!edit->composition.empty()) {
            text(edit->composition, x + cursor, ty, theme::kTitle, s);
            fill({x + cursor, ty + textHeight(s), tail - cursor, 1}, theme::kAccent);
        }
        text(value.substr(edit->caret), x + tail, ty, theme::kText, s);
        if (caret) fill({x + tail, ty, std::max(1.f, s), textHeight(s)}, theme::kTitle);
        SDL_SetRenderClipRect(r_, clipped ? &old : nullptr);
        return;
    }
    while (!shown.empty() && textWidth(shown + "_", s) > room) {
        const char* next = shown.data();
        std::size_t remaining = shown.size();
        SDL_StepUTF8(&next, &remaining);
        // SDL stops at an embedded NUL. Keep advancing through the display copy.
        shown.erase(0, std::max<std::size_t>(1, shown.size() - remaining));
    }
    text(shown + (caret ? "_" : ""), x, ty, theme::kText, s);
}

Ui::TextResult Ui::editLine(LineEdit& edit, const SDL_Event& event, bool allowBreaks) {
    if (event.type == SDL_EVENT_TEXT_INPUT) {
        if (event.text.text) edit.insert(event.text.text, allowBreaks);
        edit.composition.clear();
        typed_.clear();
        return TextResult::Handled;
    }
    if (event.type == SDL_EVENT_TEXT_EDITING) {
        edit.composition = event.edit.text ? event.edit.text : "";
        return TextResult::Handled;
    }
    if (event.type != SDL_EVENT_KEY_DOWN) return TextResult::None;
    // The App has already fed Ui the key. A space, Enter, Escape or an
    // arrow used for editing must not also move focus or activate a button.
    activate_ = back_ = false;
    vert_ = horiz_ = page_ = backspaces_ = 0;
    const bool shift = (event.key.mod & SDL_KMOD_SHIFT) != 0;
    const bool cmd = (event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
    if (!edit.composition.empty()) return TextResult::Handled;
    switch (event.key.key) {
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_TAB:
        return TextResult::Submit;
    case SDLK_ESCAPE:
        return TextResult::Cancel;
    case SDLK_HOME:
        edit.jump(0, shift);
        break;
    case SDLK_END:
        edit.jump(edit.value.size(), shift);
        break;
    case SDLK_LEFT:
        if (cmd) edit.jump(0, shift);
        else edit.move(-1, shift);
        break;
    case SDLK_RIGHT:
        if (cmd) edit.jump(edit.value.size(), shift);
        else edit.move(1, shift);
        break;
    case SDLK_BACKSPACE:
        edit.erase(true);
        break;
    case SDLK_DELETE:
        edit.erase(false);
        break;
    case SDLK_A:
        if (cmd) edit.all();
        break;
    case SDLK_C:
    case SDLK_X:
        if (cmd && edit.anchor != edit.caret && SDL_SetClipboardText(edit.selection().c_str()) && event.key.key == SDLK_X) edit.erase(true);
        break;
    case SDLK_V:
        if (cmd) {
            char* text = SDL_GetClipboardText();
            if (text) edit.insert(text, allowBreaks);
            SDL_free(text);
        }
        break;
    default: break;
    }
    return TextResult::Handled;
}

std::string Ui::takeTextInput(bool utf8) {
    std::string text;
    text.swap(typed_);
    if (utf8) return text;
    return formats::lang::toCodepage(text, formats::lang::activeCodepage());
}

std::vector<std::string> Ui::textLines(const std::string& s, float width, float scale) const {
    std::vector<std::string> lines;
    const bool chinese = render::TtfFont::hasCjk(s);
    auto wide = [](Uint32 ch) { return ch >= 0x3000 && ch <= 0x323AF; };
    const std::u32string_view opening = U"（〔［｛〈《「『【〖‘“(";
    const std::u32string_view closing = U"，。！？；：、％）〕］｝〉》」』】〗’”…,.!?;:%)";
    std::size_t start = 0;
    while (start <= s.size()) {
        std::size_t nl = s.find('\n', start);
        if (nl == std::string::npos) nl = s.size();
        std::string line, word;
        bool spaced = false;
        auto pushWord = [&]() {
            if (word.empty()) return;
            const std::string cand = line.empty() ? word : line + (spaced ? " " : "") + word;
            if (!line.empty() && textWidth(cand, scale) > width) {
                lines.push_back(std::move(line));
                line = word;
            } else {
                line = cand;
            }
            word.clear();
        };
        const char* p = s.data() + start;
        std::size_t remaining = nl - start;
        Uint32 previous = 0;
        while (remaining > 0) {
            const char* byte = p;
            Uint32 ch;
            if (chinese && *p != '\0') ch = SDL_StepUTF8(&p, &remaining);
            else {
                ch = static_cast<unsigned char>(*p++);
                --remaining;
            }
            if (ch == 0) continue;
            if (ch == ' ') {
                pushWord();
                spaced = true;
            } else {
                if (chinese && !word.empty() && (wide(previous) || wide(ch)) &&
                    opening.find(previous) == opening.npos && closing.find(ch) == closing.npos) {
                    pushWord();
                    spaced = false;
                }
                word.append(byte, p);
            }
            previous = ch;
        }
        pushWord();
        lines.push_back(line);
        start = nl + 1;
    }
    return lines;
}

float Ui::wrapped(const std::string& s, const SDL_FRect& r, Colour c, float scale, float scrollY, bool draw) {
    const float lineH = textHeight(scale) + 3 * scale;
    const auto lines = textLines(s, r.w, scale);
    if (!draw) return float(lines.size()) * lineH;
    SDL_Rect old;
    const bool hadClip = SDL_RenderClipEnabled(r_);
    SDL_GetRenderClipRect(r_, &old);
    SDL_Rect clip{int(r.x), int(r.y), int(std::ceil(r.w)) + 2, int(std::ceil(r.h))};
    // Stay inside an enclosing clip (a scroll region): intersect instead of replacing it.
    if (hadClip) {
        SDL_Rect inter;
        if (!SDL_GetRectIntersection(&clip, &old, &inter)) inter = SDL_Rect{clip.x, clip.y, 0, 0};
        clip = inter;
    }
    SDL_SetRenderClipRect(r_, &clip);
    float y = r.y - scrollY;
    for (const auto& l : lines) {
        if (y + lineH >= r.y && y < r.y + r.h) text(l, r.x, y, c, scale);
        y += lineH;
    }
    SDL_SetRenderClipRect(r_, hadClip ? &old : nullptr);
    return float(lines.size()) * lineH;
}

float Ui::fitScale(const std::string& s, const SDL_FRect& r, std::initializer_list<float> scales) {
    float last = 1;
    for (float sc : scales) {
        last = sc;
        if (wrapped(s, r, theme::kText, sc, 0, false) <= r.h) return sc;
    }
    return last;
}

std::string Ui::ellipsize(const std::string& s, float maxW, float scale) const {
    if (textWidth(s, scale) <= maxW) return s;
    std::string t = s;
    // UTF-8 (our labels): drop whole characters so the rest stays valid UTF-8.
    bool utf8 = true;
    for (std::size_t i = 0; i < s.size() && utf8;) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (n == 0 || i + n > s.size()) utf8 = false;
        for (int k = 1; k < n && utf8; ++k) utf8 = (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80;
        i += n ? n : 1;
    }
    if (utf8 && t.size() > 64) {
        const auto count = LineEdit::fit(t, maxW, [&](const std::string& prefix) { return textWidth(prefix + "...", scale); });
        return t.substr(0, count) + "...";
    }
    while (!t.empty() && textWidth(t + "...", scale) > maxW) {
        if (utf8 && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80) {
            while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80) t.pop_back();
        }
        if (!t.empty()) t.pop_back();  // the character (or its UTF-8 lead byte)
    }
    return t + "...";
}

// ---- shapes ------------------------------------------------------------------------------

void Ui::fill(const SDL_FRect& r, Colour c) {
    SDL_SetRenderDrawColor(r_, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(r_, &r);
}

void Ui::outline(const SDL_FRect& r, Colour c, float t) {
    fill({r.x, r.y, r.w, t}, c);
    fill({r.x, r.y + r.h - t, r.w, t}, c);
    fill({r.x, r.y + t, t, r.h - 2 * t}, c);
    fill({r.x + r.w - t, r.y + t, t, r.h - 2 * t}, c);
}

void Ui::gradient(const SDL_FRect& r, Colour top, Colour bottom) {
    const SDL_FColor a = fc(top), b = fc(bottom);
    const SDL_Vertex v[4] = {{{r.x, r.y}, a, {0, 0}},
                             {{r.x + r.w, r.y}, a, {0, 0}},
                             {{r.x + r.w, r.y + r.h}, b, {0, 0}},
                             {{r.x, r.y + r.h}, b, {0, 0}}};
    const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(r_, nullptr, v, 4, idx, 6);
}

void Ui::panel(const SDL_FRect& r, Colour bg) {
    gradient(r, bg, Colour{static_cast<unsigned char>(bg.r / 2), static_cast<unsigned char>(bg.g / 2),
                           static_cast<unsigned char>(bg.b / 2), bg.a});
    outline(r, Colour{0, 0, 0, 160}, 1);
    outline({r.x + 1, r.y + 1, r.w - 2, r.h - 2}, Colour{theme::kEdge.r, theme::kEdge.g, theme::kEdge.b, 150}, 1);
    fill({r.x + 2, r.y + 2, r.w - 4, 1}, Colour{255, 220, 160, 30});
}

void Ui::image(SDL_Texture* t, const SDL_FRect& dst, float alpha) {
    if (!t) return;
    SDL_SetTextureAlphaModFloat(t, alpha);
    SDL_RenderTexture(r_, t, nullptr, &dst);
    SDL_SetTextureAlphaModFloat(t, 1);
}

void Ui::focusRing(const SDL_FRect& r) {
    outline({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, Colour{theme::kAccent.r, theme::kAccent.g, theme::kAccent.b, 90}, 1);
    outline(r, theme::kAccent, 1);
}

// ---- widgets -----------------------------------------------------------------------------

bool Ui::button(const SDL_FRect& r, const std::string& label, ButtonStyle style, bool enabled, float ts) {
    metric("button", label, r.h);
    const int id = nextId();
    noteFocus(id, r);
    const bool hover = enabled && hovered(r);
    bool hit = enabled && pressAndRelease(id, hover);
    const bool focused = focus_ == id;
    if (focused && enabled && activate_) { hit = true; activate_ = false; }
    const bool down = hover && mouseDown_ && pressId_ == id;
    Colour top{58, 42, 28, 225}, bottom{30, 21, 14, 225};
    if (style == ButtonStyle::Primary) { top = {170, 104, 34, 240}; bottom = {104, 58, 18, 240}; }
    if (style == ButtonStyle::Subtle) { top = {30, 24, 18, 170}; bottom = {18, 14, 10, 170}; }
    if (focused || hover) { top = mix(top, Colour{255, 200, 120, 255}, 0.18f); bottom = mix(bottom, Colour{255, 190, 100, 255}, 0.12f); }
    if (down) std::swap(top, bottom);
    if (!enabled) { top = {34, 30, 27, 180}; bottom = {24, 21, 19, 180}; }
    gradient(r, top, bottom);
    outline(r, Colour{0, 0, 0, 180});
    fill({r.x + 1, r.y + 1, r.w - 2, 1}, Colour{255, 230, 180, static_cast<unsigned char>(enabled ? 50 : 15)});
    if (focused && enabled) {
        focusRing(r);
        // A Primary (orange) button: the accent ring alone vanishes into its fill, so add a light outer ring.
        if (style == ButtonStyle::Primary) outline({r.x - 3, r.y - 3, r.w + 6, r.h + 6}, Colour{255, 240, 210, 200}, 1);
    }
    const float scale = textScale * ts;
    const Colour tc = !enabled ? theme::kDisabled : (focused || hover) ? Colour{255, 240, 210, 255} : theme::kText;
    text(label, r.x + r.w / 2, r.y + (r.h - textHeight(scale)) / 2 + (down ? 1 : 0), tc, scale, Align::Centre);
    if (hit) ++clicks_;
    return hit;
}

bool Ui::hotspot(const SDL_FRect& r, bool* hot, bool drawRing) {
    const int id = nextId();
    noteFocus(id, r);
    const bool hover = hovered(r);
    bool hit = pressAndRelease(id, hover);
    if (focus_ == id && activate_) { hit = true; activate_ = false; }
    if (hot) *hot = hover || focus_ == id;
    if (drawRing && (focus_ == id || hover)) focusRing(r);
    if (hit) ++clicks_;
    return hit;
}

bool Ui::toggle(const SDL_FRect& r, const std::string& label, bool& value) {
    metric("row", label, r.h);
    const int id = nextId();
    noteFocus(id, r);
    const bool hover = hovered(r);
    bool hit = pressAndRelease(id, hover);
    const bool focused = focus_ == id;
    if (hover || padDesc_ || (inlineHelp_ && focus_ == count_ - 1))
        autoDescribe(
            r, label,
            r.x + r.w - 54 * textScale - 10 * textScale -
                std::max(textWidth(modern_ ? render::tr("On") : "On", textScale), textWidth(modern_ ? render::tr("Off") : "Off", textScale)) -
                8 * textScale);
    if (focused && activate_) { hit = true; activate_ = false; }
    if (hover) hoverId_ = id, hoverDir_ = 1;
    if (focused && horiz_) { hit = true; horiz_ = 0; }
    if (hit) {
        value = !value;
        ++clicks_;
    }
    if (focused || hover) fill(r, Colour{255, 200, 120, 22});
    if (focused) focusRing(r);
    const float s = textScale;
    // Switch on the right, "On"/"Off" left of it, the label (shortened to fit) left of that.
    const float sw = 44 * s, sh = std::min(r.h - 8, 20.f * s);
    const SDL_FRect track{r.x + r.w - sw - 10 * s, r.y + (r.h - sh) / 2, sw, sh};
    const char* onText = modern_ ? render::tr("On") : "On";
    const char* offText = modern_ ? render::tr("Off") : "Off";
    // setNextToggleNote: a small dim note ("(pack not installed)") in place of the word.
    const std::string note = std::move(nextToggleNote_);
    nextToggleNote_.clear();
    const float ns = s * 0.8f;
    const float valueW = note.empty() ? std::max(textWidth(onText, s), textWidth(offText, s)) : textWidth(note, ns);
    // A label too long for the row next to the "On"/"Off" word drops the word (the switch shows the state)
    // and takes that width, so half-width rows are not cut to "Factory ral...".
    const float labelRoom = track.x - 16 * s - valueW - (r.x + 10 * s);
    const bool showWord = textWidth(label, s) <= labelRoom;
    const float room = showWord ? labelRoom : track.x - 8 * s - (r.x + 10 * s);
    text(ellipsize(label, std::max(0.f, room), s), r.x + 10 * s,
         r.y + (r.h - textHeight(s)) / 2, theme::kText, s);
    infoMark(r, label, r.x + 10 * s + room);
    gradient(track, value ? Colour{190, 120, 40, 255} : Colour{50, 42, 36, 255},
             value ? Colour{130, 76, 22, 255} : Colour{34, 28, 24, 255});
    outline(track, Colour{0, 0, 0, 200});
    const SDL_FRect knob{value ? track.x + track.w - sh + 2 : track.x + 2, track.y + 2, sh - 4, sh - 4};
    gradient(knob, Colour{250, 236, 210, 255}, Colour{190, 170, 140, 255});
    if (showWord && !note.empty())
        text(note, track.x - 8 * s, r.y + (r.h - textHeight(ns)) / 2, theme::kDim, ns, Align::Right);
    else if (showWord)
        text(value ? onText : offText, track.x - 8 * s, r.y + (r.h - textHeight(s)) / 2, value ? theme::kAccent : theme::kDim, s,
             Align::Right);
    return hit;
}

bool Ui::slider(const SDL_FRect& r, const std::string& label, float& value) {
    char buf[16];
    SDL_snprintf(buf, sizeof buf, "%d%%", int(std::lround(value * 100)));
    return sliderImpl(r, label, value, 0.05f, buf);
}

bool Ui::slider(const SDL_FRect& r, const std::string& label, int& value, int lo, int hi, const std::string& valueText) {
    if (hi <= lo) return false;
    float t = float(std::clamp(value, lo, hi) - lo) / float(hi - lo);
    const int old = value;
    if (sliderImpl(r, label, t, 1.0f / float(hi - lo), valueText)) value = lo + int(std::lround(t * float(hi - lo)));
    return value != old;
}

bool Ui::sliderImpl(const SDL_FRect& r, const std::string& label, float& value, float keyStep, const std::string& valueText) {
    const int id = nextId();
    noteFocus(id, r);
    const bool hover = hovered(r);
    const float s = textScale;
    const float valueW = std::max(54 * s, textWidth(valueText, s) + 16 * s);
    const SDL_FRect track{r.x + r.w * 0.48f, r.y + r.h / 2 - 3 * s, std::max(8 * s, r.w * 0.52f - 10 * s - valueW), 6 * s};
    if (hover || padDesc_ || (inlineHelp_ && focus_ == count_ - 1)) autoDescribe(r, label, track.x - 4 * s);
    if (hover && mouseMoved_) focus_ = id;
    if (hover && mousePressed_) { focus_ = id; dragId_ = id; pressId_ = id; }
    const bool focused = focus_ == id;
    const float old = value;
    // Touch: the knob follows a horizontal drag, or jumps to a tap when the finger lifts (a
    // vertical drag scrolls the page instead).
    if (dragId_ == id && mouseDown_ && (!touchPress_ || touchMode_ == TouchMode::Horizontal))
        value = std::clamp((mx_ - track.x) / track.w, 0.f, 1.f);
    if (touchPress_ && mouseReleased_ && pressId_ == id && hover && touchMode_ != TouchMode::Scroll)
        value = std::clamp((mx_ - track.x) / track.w, 0.f, 1.f);
    if (focused && horiz_) { value = std::clamp(value + keyStep * float(horiz_), 0.f, 1.f); horiz_ = 0; }
    if (focused || hover) fill(r, Colour{255, 200, 120, 22});
    if (focused) focusRing(r);
    text(ellipsize(label, std::max(0.f, track.x - 12 * s - (r.x + 10 * s)), s), r.x + 10 * s,
         r.y + (r.h - textHeight(s)) / 2, theme::kText, s);
    infoMark(r, label, track.x - 12 * s);
    fill(track, Colour{30, 24, 20, 255});
    outline(track, Colour{0, 0, 0, 200});
    gradient({track.x, track.y, track.w * value, track.h}, Colour{230, 160, 60, 255}, Colour{160, 96, 30, 255});
    const float kx = track.x + track.w * value, kh = 16 * s;
    const SDL_FRect knob{kx - 4 * s, r.y + (r.h - kh) / 2, 8 * s, kh};
    gradient(knob, Colour{250, 236, 210, 255}, Colour{190, 170, 140, 255});
    outline(knob, Colour{0, 0, 0, 200});
    text(valueText, r.x + r.w - 10 * s, r.y + (r.h - textHeight(s)) / 2, theme::kAccent, s, Align::Right);
    return value != old;
}

bool Ui::choice(const SDL_FRect& r, const std::string& label, int& index, const std::vector<std::string>& options) {
    metric("row", label, r.h);
    const int id = nextId();
    noteFocus(id, r);
    const bool hover = hovered(r);
    const float s = textScale;
    const int n = int(options.size());
    if (n == 0) return false;
    const float bw = (r.w < 360 * s ? 17 : 22) * s;  // slimmer arrows in half-width rows
    const SDL_FRect right{r.x + r.w - bw - 6 * s, r.y + 4, bw, r.h - 8};
    // The value column is 38 % of the row (aligned across full rows); a narrow (half) row whose
    // label would not fit gives the label room first, down to what the widest value needs.
    float valueW = r.w * 0.38f;
    {
        const float room = right.x - bw - 8 * s - (r.x + 10 * s);  // label + value
        const float labelW = textWidth(label, s);
        if (labelW + valueW > room) {
            float widest = 0;
            for (const auto& o : options) widest = std::max(widest, textWidth(o, s) + 10 * s);
            valueW = std::min({valueW, widest, std::max(room - labelW, room * 0.42f)});
        }
        // A value that does not fit its column (e.g. "Original (no art pack)") may take the room the label leaves.
        float widestAll = 0;
        for (const auto& o : options) widestAll = std::max(widestAll, textWidth(o, s) + 10 * s);
        if (widestAll > valueW) valueW = std::min(widestAll, std::max(valueW, room - labelW - 4 * s));
    }
    const SDL_FRect left{right.x - valueW - bw, r.y + 4, bw, r.h - 8};
    if (hover || padDesc_ || (inlineHelp_ && focus_ == count_ - 1))
        autoDescribe(r, label, left.x - 2 * s);  // (never over the arrows or the value)
    int delta = 0;
    if (hover && mouseMoved_) focus_ = id;
    if (hover && mousePressed_) { focus_ = id; pressId_ = id; }
    if (mouseReleased_ && pressId_ == id && hover) {
        if (hovered(left)) delta = -1;
        else delta = +1;  // clicking the value or the right arrow advances
    }
    const bool focused = focus_ == id;
    if (focused && horiz_) { delta = horiz_; horiz_ = 0; }
    if (focused && activate_) { delta = 1; activate_ = false; }
    if (hover) hoverId_ = id, hoverDir_ = hovered(left) ? -1 : 1;
    const int old = index;
    if (delta) {
        index = ((index + delta) % n + n) % n;
        ++clicks_;
    }
    if (focused || hover) fill(r, Colour{255, 200, 120, 22});
    if (focused) focusRing(r);
    text(ellipsize(label, std::max(0.f, left.x - 8 * s - (r.x + 10 * s)), s), r.x + 10 * s,
         r.y + (r.h - textHeight(s)) / 2, theme::kText, s);
    infoMark(r, label, left.x - 8 * s);
    for (int k = 0; k < 2; ++k) {
        const SDL_FRect& b = k ? right : left;
        const bool bh = hovered(b);
        gradient(b, bh ? Colour{110, 72, 34, 255} : Colour{58, 42, 28, 255}, Colour{30, 21, 14, 255});
        outline(b, Colour{0, 0, 0, 180});
        text(k ? ">" : "<", b.x + b.w / 2, b.y + (b.h - textHeight(s)) / 2, theme::kText, s, Align::Centre);
    }
    const std::string v = ellipsize(options[std::clamp(index, 0, n - 1)], valueW - 8 * s, s);
    text(v, left.x + bw + valueW / 2, r.y + (r.h - textHeight(s)) / 2, theme::kAccent, s, Align::Centre);
    return index != old;
}

int Ui::list(const SDL_FRect& r, const std::vector<ListRow>& rows, int& selected, float& scroll, float ts) {
    const int id = nextId();
    noteFocus(id, r);
    const float s = bodyScale * ts;
    const float rowH = std::max(minRowH, std::round(textHeight(s) + 10 * bodyScale));
    const int n = int(rows.size());
    const bool hover = hovered(r);
    const bool focusedBefore = focus_ == id;
    int activated = -1;
    if (hover && mousePressed_) { focus_ = id; pressId_ = id; }
    const bool focused = focus_ == id;
    const int visible = std::max(1, int(r.h / rowH));
    if (scroll == kShowSelected) scroll = std::max(0.f, (selected - visible / 2) * rowH);
    bool keyMoved = false;  // follow the selection only when the keyboard moved it
    if (focused && n > 0) {
        int d = vert_ + page_ * visible;
        if (d) {
            keyMoved = true;
            selected = std::clamp(selected + d, 0, n - 1);
            vert_ = 0;
            page_ = 0;
        }
        if (activate_ && focusedBefore && selected >= 0 && selected < n) { activated = selected; activate_ = false; }
    }
    if (hover && wheel_ != 0) { scroll -= wheel_ * rowH * 2; wheel_ = 0; }
    const float maxScroll = std::max(0.f, n * rowH - r.h);
    if (const float t = touchScroll(r); t != 0) {
        scroll -= t;
        if (scroll <= 0 || scroll >= maxScroll) momentum_ = 0;
    }
    // Keep the selection visible after keyboard moves only: a finger/wheel scroll must not snap back to it.
    if (keyMoved && selected >= 0) {
        if (selected * rowH < scroll) scroll = selected * rowH;
        if ((selected + 1) * rowH > scroll + r.h) scroll = (selected + 1) * rowH - r.h;
    }
    scroll = std::clamp(scroll, 0.f, maxScroll);
    // Clicks on rows: a mouse selects on the press, a touch when it lifts without scrolling.
    if (hover && (touchPress_ ? mouseReleased_ && pressId_ == id && touchMode_ != TouchMode::Scroll : mousePressed_)) {
        const int row = int((my_ - r.y + scroll) / rowH);
        if (row >= 0 && row < n && rows[row].enabled) {
            const Uint64 now = SDL_GetTicks();
            if (row == lastClickRow_ && row == selected && now - lastClickTicks_ < 400) activated = row;
            selected = row;
            lastClickRow_ = row;
            lastClickTicks_ = now;
        }
    }
    fill(r, Colour{0, 0, 0, 110});
    SDL_Rect old;
    const bool hadClip = SDL_RenderClipEnabled(r_);
    SDL_GetRenderClipRect(r_, &old);
    const SDL_Rect clip{int(r.x), int(r.y), int(r.w), int(r.h)};
    SDL_SetRenderClipRect(r_, &clip);
    const float sbW = maxScroll > 0 ? 6 * bodyScale : 0;
    for (int i = int(scroll / rowH); i < n; ++i) {
        const float y = r.y + i * rowH - scroll;
        if (y > r.y + r.h) break;
        const SDL_FRect rr{r.x, y, r.w - sbW, rowH};
        const bool sel = i == selected;
        const bool rh = hover && my_ >= y && my_ < y + rowH;
        if (sel) gradient(rr, Colour{150, 92, 30, focused ? Uint8(235) : Uint8(170)}, Colour{100, 58, 18, focused ? Uint8(235) : Uint8(170)});
        else if (rh) fill(rr, Colour{255, 200, 120, 26});
        else if (i % 2) fill(rr, Colour{255, 255, 255, 8});
        const Colour tc = !rows[i].enabled ? theme::kDisabled : sel ? Colour{255, 244, 220, 255} : theme::kText;
        float detailW = rows[i].detail.empty() ? 0 : textWidth(rows[i].detail, s) + 16 * bodyScale;
        text(ellipsize(rows[i].text, rr.w - 20 * bodyScale - detailW, s), rr.x + 10 * bodyScale,
             y + (rowH - textHeight(s)) / 2, tc, s);
        if (!rows[i].detail.empty())
            text(rows[i].detail, rr.x + rr.w - 10 * bodyScale, y + (rowH - textHeight(s)) / 2,
                 sel ? Colour{255, 226, 170, 255} : theme::kDim, s, Align::Right);
    }
    SDL_SetRenderClipRect(r_, hadClip ? &old : nullptr);
    if (maxScroll > 0) {
        const SDL_FRect tr{r.x + r.w - sbW, r.y, sbW, r.h};
        fill(tr, Colour{0, 0, 0, 120});
        const float th = std::max(20.f, r.h * r.h / (n * rowH));
        fill({tr.x + 1, r.y + (r.h - th) * (scroll / maxScroll), sbW - 2, th}, Colour{200, 140, 60, 200});
    }
    outline(r, Colour{0, 0, 0, 200});
    if (focused) outline({r.x - 1, r.y - 1, r.w + 2, r.h + 2}, Colour{theme::kAccent.r, theme::kAccent.g, theme::kAccent.b, 140});
    return activated;
}

}  // namespace d2k::platform
