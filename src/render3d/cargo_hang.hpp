#pragma once
// Carried cargo's hang (docs/3d-models.md "Carried cargo"): pure helpers, tested by game_test.
//  - hangSeparation: the height separation the carrier / cargo pair needs, from the per-column (cargo top - carrier
//    underside) values of the columns the two share. The old fit took the maximum: one thin spike of the cargo (the
//    harvester's beacon) against the lowest part of the carryall's belly set the hang for the whole pair, so the
//    cargo hung ~18 px lower than it needs to and looked detached from the clamps (owner 2026-11-28). A high
//    quantile lets the last few columns (the spike) poke up into the carrier's fuselage instead - hidden inside it.
//  - cargoMatrix: the cargo's transform from its carrier's: the carrier's matrix then straight down (hang px): same
//    position, heading, bank and pitch, only lower - rigid.
#include <algorithm>
#include <cmath>
#include <vector>

namespace d2k::render3d {

constexpr float kHangQuantile = 0.95f;

inline float hangSeparation(std::vector<float> columns, float quantile = kHangQuantile) {
    if (columns.empty()) return 0.0f;
    std::sort(columns.begin(), columns.end());
    const float q = std::clamp(quantile, 0.0f, 1.0f);
    return columns[std::size_t(q * float(columns.size() - 1))];
}

// A column-major 4x4 matrix times translate(0, -hang, 0) on the right (the carrier's local up axis).
inline void cargoMatrix(const float carrier[16], float hang, float out[16]) {
    for (int i = 0; i < 16; ++i) out[i] = carrier[i];
    for (int k = 0; k < 3; ++k) out[12 + k] = carrier[12 + k] - carrier[4 + k] * hang;
}

}  // namespace d2k::render3d
