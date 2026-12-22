#pragma once

#include <cstdint>
#include <vector>

namespace d2k::render3d {
struct TerrainVertex;

// Opaque decks, masonry and steelwork share the Reimagined terrain and shadow passes.
// The ground grid drawn underneath is separate from the heightfield used for
// vehicles, decals and picking. No extra storage on maps without metal spans.
struct BridgeMesh {
    std::vector<std::uint32_t> close, distant;
    void build(const std::vector<std::uint8_t>& codes, int w, int h, int sub, const std::vector<float>& road,
               std::vector<TerrainVertex>& vertices, const std::vector<std::uint8_t>& drive = {});
    void applyBed(std::vector<TerrainVertex>& vertices) const;

  private:
    struct Bed {
        std::uint32_t index;
        float y, nx, ny, nz;
    };
    std::vector<Bed> bed;
};
} // namespace d2k::render3d
