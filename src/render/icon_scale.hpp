#pragma once
// Local production portraits. Input and output use the R16 decoder's 0xAABBGGRR pixels.

#include <cstdint>
#include <filesystem>
#include <vector>

namespace d2k::render {

// Only the small R16 icons participate. Leave oversized custom frames at their supplied resolution.
inline bool canSharpenIcon(int width, int height) {
    return width > 0 && height > 0 && width <= 256 && height <= 256;
}

// Generate 4x pixels on the first request. The input already includes the house ramp or the disabled
// colours. An empty or unwritable cache directory is fine. Malformed input returns an empty image.
std::vector<std::uint32_t> sharpIcon4x(const std::vector<std::uint32_t>& src, int width, int height,
                                       const std::filesystem::path& cache = {}, bool* cacheHit = nullptr);

}  // namespace d2k::render
