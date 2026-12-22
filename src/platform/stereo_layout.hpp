#pragma once
// The stereo output's layouts (platform/stereo.hpp StereoOutput): the logical frame each eye is drawn at and where each
// eye goes in the output. Pure (no SDL): tested by game_test.

namespace d2k::platform {

// (The order of Settings::Stereo: App maps one onto the other.)
enum class StereoLayout { Off, FullSbs, HalfSbs, SbsAspect, FullTb, HalfTb };

struct StereoSize {
    int w = 0, h = 0;
};
struct StereoRect {
    int x = 0, y = 0, w = 0, h = 0;
};

// The logical frame of a layout at an outW x outH output: Full SBS W/2 x H, Full TB W x H/2, the others W x H.
inline StereoSize stereoFrameSize(StereoLayout layout, int outW, int outH) {
    switch (layout) {
    case StereoLayout::FullSbs: return {outW / 2, outH};
    case StereoLayout::FullTb: return {outW, outH / 2};
    default: return {outW, outH};
    }
}

// Where eye place e (0 = the left / top one, 1 = the right / bottom one) lies in an outW x outH output: SBS the left /
// right half, SBS aspect a W/2 x H/2 picture centred in that half (black above and below), TB the top / bottom half.
// (An odd size leaves the last column / row black.)
inline StereoRect stereoEyeRect(StereoLayout layout, int e, int outW, int outH) {
    const int hw = outW / 2, hh = outH / 2;
    switch (layout) {
    case StereoLayout::SbsAspect: return {e * hw, (outH - hh) / 2, hw, hh};
    case StereoLayout::FullTb:
    case StereoLayout::HalfTb: return {0, e * hh, outW, hh};
    default: return {e * hw, 0, hw, outH};
    }
}

// The half formats in fullscreen: the viewer (SteamVR Theater, a 3D display) stretches each half back over the whole
// screen and may draw its own pointer there, at the system pointer's place in the WHOLE frame. The mouse then maps the
// whole window onto the logical frame, so the game's cursor is drawn at that same place (GitHub #107); mapping the eye
// picture under the pointer instead put the two apart. The full formats keep the eye mapping (whole-window would halve
// the mouse speed along the split axis), and so does the true aspect one (free viewing on a monitor).
inline bool stereoMouseWholeWindow(StereoLayout layout, bool fullscreen) {
    return fullscreen && (layout == StereoLayout::HalfSbs || layout == StereoLayout::HalfTb);
}

inline const char* stereoLayoutName(StereoLayout layout) {
    switch (layout) {
    case StereoLayout::FullSbs: return "Full SBS";
    case StereoLayout::HalfSbs: return "Half SBS";
    case StereoLayout::SbsAspect: return "SBS true aspect";
    case StereoLayout::FullTb: return "Full TB";
    case StereoLayout::HalfTb: return "Half TB";
    default: return "off";
    }
}

}  // namespace d2k::platform
