#include "render/icon_scale.hpp"

#include "formats/sha256.hpp"
#include "platform/safe_fs.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace d2k::render {
namespace {

using Pixel = std::uint32_t;
using Pixels = std::vector<Pixel>;
namespace fs = std::filesystem;

// Stronger than a colour equality test. A painted slope has small changes from one shade to
// the next. Treat the two sides as separate if their difference dominates that local variation.
int distance(Pixel a, Pixel b) {
    if (a == b) return 0;
    const int alpha = std::min(a >> 24, b >> 24);
    const int dAlpha = std::abs(int(a >> 24) - int(b >> 24));
    if (alpha == 0) return dAlpha;
    const int r = std::abs(int(a & 255) - int(b & 255));
    const int g = std::abs(int((a >> 8) & 255) - int((b >> 8) & 255));
    const int bl = std::abs(int((a >> 16) & 255) - int((b >> 16) & 255));
    return dAlpha + (3 * r + 4 * g + bl + 4 * std::max({r, g, bl})) * alpha / (12 * 255);
}

// Integer, alpha-weighted interpolation. Transparent RGB cannot creep into the silhouette.
Pixel blend(Pixel c, Pixel a, Pixel b, int wa, int wb) {
    const int wc = 256 - wa - wb;
    const int x = wc * int(c >> 24), y = wa * int(a >> 24), z = wb * int(b >> 24);
    const int sum = x + y + z;
    if (sum < 128) return 0;
    if (wc == 256) return c;
    Pixel result = Pixel((sum + 128) >> 8) << 24;
    for (int shift = 0; shift < 24; shift += 8) {
        const int n = int((c >> shift) & 255) * x + int((a >> shift) & 255) * y + int((b >> shift) & 255) * z;
        result |= Pixel((n + sum / 2) / sum) << shift;
    }
    return result;
}

Pixels scale(const Pixels& src, int w, int h) {
    Pixels dst(src.size() * 16);
    const auto at = [&](int x, int y) { return src[std::clamp(y, 0, h - 1) * w + std::clamp(x, 0, w - 1)]; };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const Pixel c = at(x, y);
            // Each quadrant of the 4x4 destination covers one corner of the source pixel.
            for (int sy : {-1, 1}) for (int sx : {-1, 1}) {
                const Pixel a = at(x + sx, y), b = at(x, y + sy);
                const int da = distance(c, a), db = distance(c, b);
                const int contrast = std::min(da, db);
                int slope = 0;
                if (contrast > 20) {
                    const int across = distance(a, b);
                    // Both axes must cross the edge, with support one step farther along the
                    // diagonal. Reject dots, right angles, checkerboards and thin straight lines.
                    const int support = std::max(distance(c, at(x - sx, y)), distance(c, at(x, y - sy)));
                    const int along = std::min(distance(c, at(x + sx, y - sy)), distance(c, at(x - sx, y + sy)));
                    const int noise = std::max({across, support, along});
                    slope = std::clamp((contrast - 2 * noise - 12) * 64 / std::max(40, contrast / 2), 0, 64) * 4;
                }
                // On subtle ramps only, interpolate towards the adjacent shade. Keep the centre
                // of a high-contrast feature sharp. For a supported diagonal the outer sample
                // is on the other side, the two middle samples straddle it.
                const int rampX = std::clamp(54 - da, 0, 32);
                const int rampY = std::clamp(54 - db, 0, 32);
                for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
                    const int side = (i + j) * slope / 2;
                    const int wx = i == j ? side / 2 : i ? (side * 3 + 2) / 4 : (side + 2) / 4;
                    const int wy = side - wx;
                    const int u = x * 4 + (sx > 0 ? 2 + i : 1 - i);
                    const int v = y * 4 + (sy > 0 ? 2 + j : 1 - j);
                    dst[v * (w * 4) + u] = blend(c, a, b, wx + (2 * i + 1) * rampX * (256 - side) / 256,
                                                           wy + (2 * j + 1) * rampY * (256 - side) / 256);
                }
            }
        }
    }
    return dst;
}

// File name binds width, height, scaler version and every input pixel. A second digest binds the
// output to that name. Never trust a size or a dimension from a file in the user's profile.
std::string cacheKey(const Pixels& src, int w, int h) {
    const std::string header = "build-icon-v1/" + std::to_string(w) + "/" + std::to_string(h) + "/";
    formats::Sha256 hash;
    hash.update(header.data(), header.size());
    hash.update(src.data(), src.size() * sizeof(Pixel));
    return hash.finishHex();
}

auto checksum(const Pixels& out, const std::string& key) {
    formats::Sha256 hash;
    hash.update(key.data(), key.size());
    hash.update(out.data(), out.size() * sizeof(Pixel));
    return hash.finish();
}

}  // namespace

std::vector<std::uint32_t> sharpIcon4x(const std::vector<std::uint32_t>& src, int w, int h, const fs::path& cache,
                                       bool* cacheHit) {
    if (cacheHit) *cacheHit = false;
    if (!canSharpenIcon(w, h) || src.size() != std::size_t(w) * h) return {};
    if (cache.empty()) return scale(src, w, h);
    const auto key = cacheKey(src, w, h);
    const auto path = cache / (key + ".rgba");
    const auto count = src.size() * 16;
    const std::size_t n = count * sizeof(Pixel);
    std::array<std::uint8_t, 32> stored{};
    std::error_code ec;
    if (fs::is_regular_file(fs::symlink_status(path, ec)) && fs::file_size(path, ec) == stored.size() + n) {
        std::ifstream in(path, std::ios::binary);
        Pixels out(count);
        if (in.read(reinterpret_cast<char*>(stored.data()), stored.size()) &&
            in.read(reinterpret_cast<char*>(out.data()), std::streamsize(n)) && checksum(out, key) == stored) {
            if (cacheHit) *cacheHit = true;
            return out;
        }
    }
    auto out = scale(src, w, h);
    stored = checksum(out, key);
    std::vector<std::uint8_t> bytes(stored.size() + n);
    std::memcpy(bytes.data(), stored.data(), stored.size());
    std::memcpy(bytes.data() + stored.size(), out.data(), n);
    std::string ignored;
    platform::safefs::writeFileVerified(path, bytes, ignored);
    return out;
}

}  // namespace d2k::render
