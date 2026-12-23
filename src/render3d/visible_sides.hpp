#pragma once
// What to draw of a model whose visible sides the pack knows (docs/3d-models.md "Visible sides"): formats::MeshPart::sides,
// written by tools/models/visible_sides.py. Without SDL (tests/model_sides_test.cpp).

#include <cstddef>
#include <cstdint>
#include <vector>

namespace d2k::render3d {

enum VisibleSide : std::uint8_t { kFrontSeen = 1, kBackSeen = 2 };

// Calls emit(corner, back) for the corners of a triangle list that back-face culling shall see, three calls a triangle: its
// front as it is, its back as a copy the other way round (the caller turns the normals too: the shaders light the back of a
// face so). A triangle nobody can see is left out. In the order of the list: of two parts in one plane the later one wins.
template <class Emit> void visibleCorners(const std::vector<std::uint8_t>& sides, Emit&& emit) {
    for (std::size_t t = 0; t < sides.size(); ++t) {
        if (sides[t] & kFrontSeen)
            for (const std::size_t k : {0, 1, 2}) emit(t * 3 + k, false);
        if (sides[t] & kBackSeen)
            for (const std::size_t k : {0, 2, 1}) emit(t * 3 + k, true);
    }
}

}  // namespace d2k::render3d
