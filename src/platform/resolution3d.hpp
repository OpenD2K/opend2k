#pragma once
// "3D resolution: Auto" (Settings::resolution3d = 0; docs/3d-mode.md "Performance"): the share of
// the view's pixels per axis the 3D battlefield is rendered at (Renderer3D::Options::renderScale).
//
//   - cap: 100 % while the view has at most budgetMp() megapixels (MSAA 4x; more with 2x / off),
//     less on very large outputs: the 4480 x 2160 view of a 5120 x 2160 ultrawide (9.7 MP) starts at
//     0.60 (3.5 MP), a 3456 x 2234 built-in display's at 0.70, a 1920 x 1200 window stays at 100 %;
//   - dynamic: while the frames are GPU-bound (the frame interval clearly longer than the CPU's
//     own work) and slower than the target rate (the display's refresh rate or the frame limit),
//     it steps down (to kMin); after a few steady seconds at the target it probes a step up again,
//     waiting longer each time a probe had to be taken back (no ping-pong). Not while the frames are
//     throttled on purpose (an unfocused window, a paused game: measure = false);
//   - floor: never below half of the window's REAL pixels per axis. outputShare = the share of the
//     swapchain's pixels the whole drawing already has (Resolution (fullscreen) 50 % / Render: Half on
//     Windows = 0.5), so there the 3D pass stays at 100 % of the drawing instead of halving it again
//     (GitHub #7: Vulkan, fullscreen 50 % stepped down to a blurry 25 % of the screen);
//   - no blind stepping: when three steps down in a row bought no measurable gain (the frames are not
//     limited by the pixels: a present / vsync / driver limit), the scale goes back to where the run
//     started and stays there for a while (20 s, doubling to 2 min) instead of sinking to the floor.
// Fixed-step runs (screenshots, recordings) use the cap only: reproducible pictures.
// Pure logic (no SDL): game_test checks it.

#include <algorithm>
#include <cmath>

namespace d2k::platform {

class Resolution3D {
public:
    static constexpr float kStep = 0.05f;
    static constexpr float kMin = 0.5f;
    // Megapixels of the 3D pass at full rate before Auto scales down (per MSAA level). Measured on
    // an M4 Pro (2026-11-27, docs/3d-mode.md "Performance (2026-11-27)"): Reimagined with photo terrain,
    // ambient occlusion and the volumetric sandstorm costs ~2 ms per MP at 4x on top of ~4 ms that does
    // not scale with it, so 3.5 MP keeps a 100 Hz display fed with room to spare (was 6 MP before
    // those features: the GPU ran flat out and the dynamic part kept stepping down to its floor).
    // Phones, tablets and TV boxes get this share of it: their graphics chips are several times smaller, and get hot.
    static constexpr float kDeviceShare = 0.5f;
    // The older ones (no compressed model textures, render3d/gpu.hpp modelTextureCaps): half the screen's pixels per axis to begin
    // with. iPhone 12 Pro Max: 53 instead of 37 fps, and hardly another picture on a screen that small.
    static constexpr float kOldDeviceShare = 0.27f;
    static float budgetMp(int msaa) { return msaa >= 4 ? 3.5f : msaa >= 2 ? 4.5f : 5.5f; }

    // The lowest scale Auto uses: kMin of the window's real pixels (outputShare: the share of them the
    // drawing already has; 1 = the drawing is at the window's full pixels).
    static float floorFor(float outputShare) {
        if (!(outputShare > 0.0f) || outputShare >= 1.0f) return kMin;
        return std::min(1.0f, std::ceil(kMin / outputShare / kStep - 1e-3f) * kStep);
    }
    // The highest scale Auto uses for a view of w x h pixels. budgetShare: this view's part of the pixel budget (split
    // screen: one half each).
    static float cap(int w, int h, int msaa, float outputShare = 1.0f, float budgetShare = 1.0f) {
        const float mp = float(w) * float(h) / 1.0e6f;
        if (mp <= 0) return 1.0f;
        const float c = std::sqrt(budgetMp(msaa) * budgetShare / mp);
        return c >= 1.0f ? 1.0f : std::max(floorFor(outputShare), std::floor(c / kStep) * kStep);
    }

    // One frame. fixedPercent: Settings::resolution3d (0 = Auto). frameMs: the interval since the
    // last frame; cpuMs: this frame's own CPU work (update + render); targetMs: the wanted frame
    // interval (1000 / refresh rate, or the frame limit); measure = false: fixed-step runs, a
    // pause of the measuring (loading) - the scale stays at the cap / as it is. outputShare: see
    // floorFor (a fixed percentage is the player's choice and is used as it is).
    float update(int fixedPercent, int w, int h, int msaa, double frameMs, double cpuMs, double targetMs, bool measure,
                 float outputShare = 1.0f, float budgetShare = 1.0f) {
        if (fixedPercent > 0) {
            scale_ = std::clamp(float(fixedPercent) / 100.0f, 0.25f, 1.0f);
            return scale_;
        }
        const float c = cap(w, h, msaa, outputShare, budgetShare), lo = std::min(c, floorFor(outputShare));
        if (w != w_ || h != h_ || msaa != msaa_ || outputShare != share_ || scale_ <= 0) {  // a new view: start at the cap
            w_ = w;
            h_ = h;
            msaa_ = msaa;
            share_ = outputShare;
            scale_ = c;
            reset();
            holdWait_ = 20;
        }
        scale_ = std::clamp(scale_, lo, c);
        if (!measure || frameMs <= 0 || targetMs <= 0) return scale_;
        // One long frame is a hitch (loading); several in a row are the speed (iPhone, 2026-12-23: 14 fps at 95 %).
        huge_ = frameMs > 250 ? huge_ + 1 : 0;
        if (huge_ > 0 && huge_ < 3) return scale_;
        frameMs = std::min(frameMs, 250.0);
        ema_ = ema_ <= 0 ? frameMs : ema_ * 0.9 + frameMs * 0.1;
        cpuEma_ = cpuEma_ <= 0 ? cpuMs : cpuEma_ * 0.9 + cpuMs * 0.1;
        sinceChange_ += frameMs / 1000.0;
        hold_ = std::max(0.0, hold_ - frameMs / 1000.0);
        if (checkStep_ && sinceChange_ > 0.5) {  // the last step down has had its own frames: did it help?
            checkStep_ = false;
            if (ema_ < runEma_ * 0.97) {
                runSteps_ = 0;  // it did: a later step starts a new run
            } else if (runSteps_ >= 3) {  // three steps without a gain: the pixels are not the limit
                scale_ = std::min(c, runScale_);
                runSteps_ = 0;
                hold_ = holdWait_;
                holdWait_ = std::min(120.0, holdWait_ * 2);
                probing_ = false;
                changed();
                return scale_;
            }
        }
        const bool gpuBound = ema_ > cpuEma_ * 1.3 + 1.0;
        if (ema_ > targetMs * 1.06 && gpuBound) {
            slowFor_ += frameMs / 1000.0;
            fastFor_ = 0;
        } else if (ema_ < targetMs * 1.03) {
            fastFor_ += frameMs / 1000.0;
            slowFor_ = 0;
        } else {
            slowFor_ = fastFor_ = 0;
        }
        if (slowFor_ > 0.5 && sinceChange_ > 0.5 && hold_ <= 0 && !checkStep_ && scale_ > lo + 1e-3f) {
            if (runSteps_ == 0) {
                runEma_ = ema_;
                runScale_ = scale_;
            }
            ++runSteps_;
            checkStep_ = true;
            scale_ = std::max(lo, scale_ - (ema_ > targetMs * 3 ? 3 * kStep : kStep));  // (far too slow: not in ten small steps)
            if (probing_) probeWait_ = std::min(60.0, probeWait_ * 2);  // the probe did not hold
            probing_ = false;
            changed();
        } else if (fastFor_ > probeWait_ && sinceChange_ > probeWait_ && scale_ < c - 1e-3f) {
            scale_ = std::min(c, scale_ + kStep);
            runSteps_ = 0;
            checkStep_ = false;
            probing_ = true;
            changed();
        } else if (probing_ && sinceChange_ > 3) {
            probing_ = false;  // the step up held
            probeWait_ = std::max(3.0, probeWait_ * 0.75);
        }
        return scale_;
    }
    float scale() const { return scale_; }

private:
    int huge_ = 0;  // frames over 250 ms in a row
    void reset() {
        ema_ = cpuEma_ = 0;
        slowFor_ = fastFor_ = sinceChange_ = 0;
        probing_ = false;
        probeWait_ = 3;
        runSteps_ = 0;
        checkStep_ = false;
        hold_ = 0;
    }
    void changed() {
        sinceChange_ = slowFor_ = fastFor_ = 0;
        ema_ = 0;  // the new size's own times
    }
    int w_ = 0, h_ = 0, msaa_ = 0;
    float share_ = 1.0f;
    float scale_ = 0;
    double ema_ = 0, cpuEma_ = 0, slowFor_ = 0, fastFor_ = 0, sinceChange_ = 0, probeWait_ = 3;
    bool probing_ = false;
    // The current run of steps down: the frame time and scale before its first step, its length; checkStep_: the last
    // step's gain is still to be judged; hold_: seconds left without stepping down (holdWait_: the next hold).
    double runEma_ = 0, hold_ = 0, holdWait_ = 20;
    float runScale_ = 1.0f;
    int runSteps_ = 0;
    bool checkStep_ = false;
};

}  // namespace d2k::platform
