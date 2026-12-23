#pragma once
// Measurements only (docs/performance.md): D2K_MODEL_TEST=name,name draws something another way. Models: skip-scene, skip-shadow,
// skip-depth (left out of that pass), simple / full (always the simplest / never a simpler version), whole (no visible sides, no culling).
// Ground: direct-ground (every pixel worked out anew, no cached tiles). D2K_MODEL_AB=1: only in every second frame, so that both
// ways are timed in one run with the same view and the same clock of the graphics chip (tools/perf/measure.py --ab).

#include "render/frame_probe.hpp"

#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace d2k::render3d {

inline std::uint32_t abFrame = 0;

inline void abNextFrame() {
    ++abFrame;
    if (render::FrameProbe::get().on) render::FrameProbe::get().add("ab", (abFrame & 1) * 1000000);
}

inline bool abTest(const char* what) {
    static const char* const e = std::getenv("D2K_MODEL_TEST");
    static const bool ab = std::getenv("D2K_MODEL_AB") != nullptr;
    return e && std::strstr(e, what) && (!ab || (abFrame & 1));
}

}  // namespace d2k::render3d
