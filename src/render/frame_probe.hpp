#pragma once
// D2K_FRAME_LOG=FILE (performance work): one line per frame with the frame's CPU time, its wall time
// (incl. present / vsync), the model ticks it ran, and the time spent in named sections
// (FrameProbe::Scope). Off (one bool test per scope) without the variable.

#include <SDL3/SDL.h>

#include <array>
#include <cstdio>

namespace d2k::render {

struct FrameProbe {
    static constexpr int kMax = 96;  // names beyond this are left out of the log without a word
    struct Section {
        const char* name = nullptr;
        Uint64 ns = 0;
    };
    static FrameProbe& get() {
        static FrameProbe p;
        return p;
    }
    bool on = false;
    std::array<Section, kMax> sections{};
    int count = 0;
    int ticks = 0;  // model ticks this frame

    void add(const char* name, Uint64 ns) {
        for (int i = 0; i < count; ++i)
            if (sections[std::size_t(i)].name == name) {
                sections[std::size_t(i)].ns += ns;
                return;
            }
        if (count < kMax) sections[std::size_t(count++)] = {name, ns};
    }
    void reset() {
        for (int i = 0; i < count; ++i) sections[std::size_t(i)].ns = 0;
        ticks = 0;
    }
    struct Scope {
        const char* name;
        Uint64 t0;
        explicit Scope(const char* n) : name(n), t0(FrameProbe::get().on ? SDL_GetTicksNS() : 0) {}
        ~Scope() {
            if (t0) FrameProbe::get().add(name, SDL_GetTicksNS() - t0);
        }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
    };
};

// D2K_GPU_TIMING=3 (measuring only, with D2K_FRAME_LOG): the GPU time of the renderer's drawing since the last mark, as
// "g:<name>". Reading one pixel submits what is queued and waits for it, so the frame itself gets slower.
inline void gpuPassMark(SDL_Renderer* r, const char* name) {
    static const bool on = [] { const char* e = SDL_getenv("D2K_GPU_TIMING"); return e && *e == '3'; }();
    if (!on || !FrameProbe::get().on) return;
    const Uint64 t0 = SDL_GetTicksNS();
    const SDL_Rect one{0, 0, 1, 1};
    if (SDL_Surface* px = SDL_RenderReadPixels(r, &one)) SDL_DestroySurface(px);
    FrameProbe::get().add(name, SDL_GetTicksNS() - t0);
}

}  // namespace d2k::render
