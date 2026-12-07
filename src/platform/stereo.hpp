#pragma once
// Stereo output (Settings::stereo): two pictures in one output frame - side by side or top-bottom - for a VR headset's
// theatre / desktop view or a 3D display that splits the frame into the eyes, or free (cross-eye) viewing.
//
// The game draws one logical frame - the size every screen lays itself out in (pointer.hpp logicalFrameOverride) - into
// the "flat" layer, which is the frame's screen target (render/hdr.hpp screenTarget) while stereo is on. The layouts
// (platform/stereo_layout.hpp):
//   Full SBS     frame W/2 x H, each eye a half of the output's width at its own pixels;
//   Half SBS     frame W x H,   each eye squeezed into a half of the width (the viewer stretches it back);
//   SBS aspect   frame W x H,   each eye shrunk to W/2 x H/2 - its true aspect - centred in a half, black above / below
//                (free viewing);
//   Full TB      frame W x H/2, each eye a half of the output's height at its own pixels (left eye on top);
//   Half TB      frame W x H,   each eye squeezed into a half of the height.
// compose() then draws that layer into both eyes' places of the output (App::resolveFrame, before the display
// adjustments / the EDR decode). The flat layer is the same picture in both eyes: the menus, the movies, the 2D views
// and the UI lie in the plane of the screen.
//
// The 3D view (Session) draws the world once per eye into the eye layers (eye(): the world seen by that eye - the 3D
// picture, its health bars, order markers, placement footprint) and the UI into the UI layer (uiLayer(), cleared
// transparent): compose() then shows each eye's layer with the UI layer over it (premultiplied alpha - SDL's BLEND onto
// a transparent target leaves premultiplied colour, so the UI looks as if drawn straight over the world).
//
// The pointer: the whole window maps onto ONE eye's logical frame, continuously, per axis (pointer.hpp windowToFrame -
// Full SBS x / 2, Full TB y / 2, the others as mono): the mouse events, SDL_GetMouseState readers, warps and the safe
// area all go through it. The game draws its cursor into the flat / UI layer, so it shows in both eyes at screen depth;
// the system cursor hides (App::drawCursor).

#include "platform/stereo_layout.hpp"

#include <SDL3/SDL.h>

namespace d2k::platform {

class StereoOutput {
public:
    using Layout = StereoLayout;
    explicit StereoOutput(SDL_Renderer* r) : r_(r) {}
    ~StereoOutput();
    StereoOutput(const StereoOutput&) = delete;
    StereoOutput& operator=(const StereoOutput&) = delete;

    // A frame of an outW x outH output (the drawing size: App's canvas / the window): the logical frame's size from the
    // layout, the flat layer (re)made at it - half float when floatTargets (the frame goes through the EDR / display
    // adjustment canvas), else 8-bit. separation / worldScale / convergence: the 3D view's eyes (Camera3D::stereoEye: fractions, 1 = 100 %); swapEyes: the
    // right eye's picture in the first place (left / top). False (Off, or no target could be made): a mono frame.
    bool begin(Layout layout, int outW, int outH, bool floatTargets, float separation, float worldScale, float convergence,
               bool swapEyes);
    // The logical frame of a layout at an output's size, eye place e's rect in it (platform/stereo_layout.hpp).
    static SDL_Point frameSize(Layout layout, int outW, int outH) {
        const StereoSize z = stereoFrameSize(layout, outW, outH);
        return SDL_Point{z.w, z.h};
    }
    static SDL_Rect eyeRect(Layout layout, int e, int outW, int outH) {
        const StereoRect r = stereoEyeRect(layout, e, outW, outH);
        return SDL_Rect{r.x, r.y, r.w, r.h};
    }
    int width() const { return w_; }   // the logical frame
    int height() const { return h_; }
    SDL_Texture* flat() const { return flat_; }
    float separation() const { return separation_; }
    float worldScale() const { return worldScale_; }
    float convergence() const { return convergence_; }
    bool swapEyes() const { return swap_; }
    // Eye e's world layer for this frame (0 left, 1 right; the logical size and the flat layer's format), made on the
    // first use. Asking for it makes this frame a stereo one: compose() draws the UI layer over the eyes' layers.
    SDL_Texture* eye(int e);
    bool eyesUsed() const { return eyesUsed_; }
    // The layer for the UI over the eyes (the rest of the frame is drawn into it: make it the render / screen target):
    // the flat layer, or with half-float layers an 8-bit one - SDL's GPU renderer samples only 8-bit RGBA textures with
    // their alpha (others as opaque RGB), and the UI never goes above SDR white.
    SDL_Texture* uiLayer();
    // Both eyes into (0, 0, outW, outH) of the current render target (cleared black first: the gaps of SBS aspect / an
    // odd size), at eyeRect; Swap eyes exchanges the places.
    void compose(int outW, int outH);
    void release();

private:
    SDL_Texture* makeTarget(int w, int h) const;
    SDL_Texture* eye_[2] = {};
    SDL_Texture* ui_ = nullptr;  // (half-float layers: uiLayer)
    bool eyesUsed_ = false, uiUsed_ = false;
    SDL_Renderer* r_;
    Layout layout_ = Layout::Off;
    int w_ = 0, h_ = 0;
    bool float_ = false;
    SDL_Texture* flat_ = nullptr;
    float separation_ = 0.5f, worldScale_ = 1, convergence_ = 1;
    bool swap_ = false;
};

// The SBS output of the frame being drawn (the App's, set while SBS is on), else nullptr: a mono frame.
StereoOutput* stereoFrame();
void setStereoFrame(StereoOutput* s);

}  // namespace d2k::platform
