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
