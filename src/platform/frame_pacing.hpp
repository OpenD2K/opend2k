#pragma once
// The main loop's frame cap (Settings::fpsLimit + VSync; docs/3d-mode.md "Performance (2026-11-27)").
// Pure logic (no SDL): game_test checks it.
//
// Under VSync the present is expected to wait for the display, but it does not always: on macOS a
// window's frames go through the compositor, which keeps only the newest one per refresh, so the
// drawables come back early and the loop ran at ~120 fps on a 100 Hz display (one frame in six drawn
// for nothing - heat and fan noise in 3D); D3D12 / Vulkan presents can behave alike. So under VSync
// the frames are always capped just above the display's rate (kVsyncMargin: a rate reported a little
// low still never makes the cap the slower clock, which would drop a refresh now and then), also when
// the frame limit setting is higher than the display can show. That cap only sleeps (no spinning):
// the present does the real pacing.

#include <algorithm>
#include <cstdint>

namespace d2k::platform {

struct FramePace {
    float hz = 0;          // the cap (frames per second); 0 = none
    bool precise = false;  // pace precisely (SDL_DelayPrecise: sleep, then spin the last < 1 ms) - else just sleep
    enum class Why { None, Limit, VsyncCap, Display, Unknown } why = Why::None;
};

inline constexpr float kVsyncMargin = 1.02f;

// fpsLimit: Settings::fpsLimit (-1 display refresh, 0 unlimited, else fps); vsync: VSync is in effect;
// refreshHz: the window's display rate (<= 0: unknown).
inline FramePace framePace(int fpsLimit, bool vsync, float refreshHz) {
    const bool known = refreshHz > 0;
    const float hz = known ? refreshHz : 60.0f;
    FramePace p;
    if (fpsLimit == 0) return p;  // Unlimited: VSync alone (if on)
    if (fpsLimit > 0 && (!vsync || float(fpsLimit) < hz - 1.0f)) {
        p.hz = float(fpsLimit);  // a limit below the display's rate (or without vsync): paced by hand
        p.precise = true;
        p.why = FramePace::Why::Limit;
    } else if (vsync) {
        p.hz = hz * kVsyncMargin;
        p.why = FramePace::Why::VsyncCap;
    } else {
        p.hz = known ? hz : 144.0f;
        p.precise = true;
        p.why = known ? FramePace::Why::Display : FramePace::Why::Unknown;
    }
    return p;
}

// Phones, tablets and TVs: a frame rate limit above the display's rate, or none, means the display's rate. They always run
// with VSync (App::applySync): without it SDL's Vulkan present mode there is mailbox, and on an Adreno 619 the picture then
// stayed frozen while the game ran on (Tempgame, Discord); extra pictures only cost battery and heat.
inline int devicePlatformLimit(int fpsLimit, float refreshHz) {
    return fpsLimit > 0 && float(fpsLimit) < (refreshHz > 0 ? refreshHz : 60.0f) - 1.0f ? fpsLimit : -1;
}

// The present mode SDL 3.4's GPU renderer takes for a VSync setting (SDL_render_gpu.c ChoosePresentMode), for the log: the
// renderer does not tell.
inline const char* rendererPresentMode(bool vsync, bool mailbox, bool immediate) {
    return vsync ? "vsync" : mailbox ? "mailbox" : immediate ? "immediate" : "vsync";
}

// The pacing clock of the main loop: when the next frame may start.
struct FrameClock {
    std::uint64_t nextNs = 0;  // the earliest start of the next frame (SDL_GetTicksNS)
    float hz = 0;              // the cap the clock runs at (0 = none)
};

// One frame of pacing: how long to wait (ns; 0 = none) before the next frame at `paceHz` (<= 0: no cap), given the
// time now; advances the clock past that wait. The caller sleeps the result.
// The clock is never more than one frame ahead, and restarts when the cap changes (PKgamer425, GitHub #89: the
// throttles - 10 Hz minimized, 30 Hz unfocused / menus / paused - left it up to 100 / 33 ms ahead; back at the
// 60 Hz limit that was more than one frame, so the loop skipped the wait, yet still added a frame each time while
// the frames came at the display rate (or uncapped): the gap only grew and the limit was gone until a restart).
inline std::uint64_t paceStep(FrameClock& c, float paceHz, std::uint64_t nowNs) {
    if (paceHz <= 0) {
        c = FrameClock{nowNs, 0};
        return 0;
    }
    const auto frame = static_cast<std::uint64_t>(1e9 / double(paceHz));
    if (paceHz != c.hz) c = FrameClock{nowNs, paceHz};  // a new rate: its clock starts now
    c.nextNs = std::min(c.nextNs, nowNs + frame);        // never more than one frame ahead
    const std::uint64_t wait = c.nextNs > nowNs ? c.nextNs - nowNs : 0;
    c.nextNs = std::max(c.nextNs + frame, nowNs + wait);
    return wait;
}

inline const char* framePaceName(FramePace::Why w) {
    switch (w) {
        case FramePace::Why::Limit: return "frame limit setting";
        case FramePace::Why::VsyncCap: return "display rate x1.02 (VSync)";
        case FramePace::Why::Display: return "display rate";
        case FramePace::Why::Unknown: return "144 (display rate unknown)";
        default: return "none (Unlimited)";
    }
}

}  // namespace d2k::platform
