#include "render/crossings.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace d2k::render::crossings {
namespace {

// Horizontal and vertical bridge kits share a sheet with two pairs of broken ends.
// The damaged span ends on 4PLAY9 must never join across the sand between them.
int section(int tile) {
    if (tile == 297 || tile == 316) return kMetal;
    if (tile < 340 || tile > 394 || tile % 20 > 14) return 0;
    const int col = tile % 20;
    if (col >= 4 && col <= 12) {
        const int edge = (col - 4) % 3;
        return kVertical + (edge == 1 ? 0 : edge == 0 ? 1 : 2);
    }
    return kMetal + (tile < 360 ? 1 : tile >= 380 ? 2 : 0);
}

}  // namespace

std::vector<std::uint8_t> detect(std::string_view tileset, int w, int h, const std::vector<int>& tiles) {
    std::string name(tileset.substr(0, tileset.find('.')));
    for (char& c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
    const bool canyon = name == "BLOXBGBS";
    if ((!canyon && name != "BLOXXMAS") || w <= 0 || h <= 0 || tiles.size() != std::size_t(w) * h) return {};
    std::vector<std::uint8_t> result;
    auto put = [&](int x, int y, int code) {
        if (result.empty()) result.resize(tiles.size());
        result[std::size_t(y) * w + x] = std::uint8_t(code);
    };
    auto at = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < w && y < h ? tiles[std::size_t(y) * w + x] & 0x0fff : -1;
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int tile = at(x, y);
            if (canyon) {
                if (tile != 340 && tile != 349) continue;
                // Require the whole crossing. A map author may use any of its corner
                // pieces in a cliff, without wanting a path through it.
                const int width = tile == 340 ? 3 : 6, first = tile == 340 ? 1 : 10;
                bool complete = true;
                for (int j = 0; j < 3; ++j)
                    for (int i = 0; i < width; ++i)
                        if (at(x + i, y + j) != tile + j * 20 + i) complete = false;
                if (complete)
                    for (int j = 0; j < 3; ++j)
                        for (int i = 0; i < width; ++i) put(x + i, y + j, first + j * width + i);
                continue;
            }

            const int part = section(tile);
            if (!part) continue;
            const int axis = part & ~3;
            const int dx = axis == kMetal ? 1 : 0, dy = 1 - dx;
            const int side = part - axis;
            if (side) {
                // A support must touch the actual road on its inner side.
                const int sign = side == 1 ? 1 : -1;
                if (section(at(x + sign * dy, y + sign * dx)) != axis) continue;
            }
            const bool before = section(at(x - dx, y - dy)) == part;
            const bool after = section(at(x + dx, y + dy)) == part;
            if (!before && !after) continue;
            int end = !before ? 1 : !after ? 2 : 0;
            if (axis == kVertical) {
                if (tile >= 347 && tile <= 349) end = 3;
                if (tile >= 390 && tile <= 392) end = 4;
            } else if (tile == 297 || tile == 316 || tile % 20 >= 13) {
                end = tile == 297 || tile % 20 == 13 ? 3 : 4;
            }
            put(x, y, part + 4 * end);
        }
    }
    return result;
}

void fit(const std::vector<std::uint8_t>& codes, int w, int h, int sub,
         std::vector<float>& heights, std::vector<float>& base) {
    if (codes.empty() || w <= 0 || h <= 0 || sub < 2 || codes.size() != std::size_t(w) * h) return;
    const int stride = w * sub + 1;
    if (heights.size() != std::size_t(stride) * (h * sub + 1) || (!base.empty() && base.size() != heights.size())) return;
    auto code = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < w && y < h ? int(codes[std::size_t(y) * w + x]) : 0;
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int c = code(x, y);
            const bool stairs = c == 2, stone = c == 16;
            const bool vertical = stairs || c >= kVertical;
            const int dx = vertical ? 0 : 1, dy = 1 - dx;
            const int axis = vertical ? kVertical : kMetal;
            int length = stairs ? 3 : 6, width = 1;
            bool brokenStart = false, brokenEnd = false;
            if (!stairs && !stone) {
                // Start at the first road cell of a span, not the supports or
                // the other lanes. Broken ends can touch without forming a span.
                if (c != axis + 4 && c != axis + 12) continue;
                if (code(x - dy, y - dx) == c) continue;
                auto along = [&](int i, int j) { return code(x + i * dx + j * dy, y + i * dy + j * dx); };
                // The lanes may be staggered at the far bank (6PLAY4). Fit
                // their common span as one surface, leaving the extra landing
                // on the rock. Never change a cell beyond a damaged end.
                brokenStart = c == axis + 12;
                width = 0;
                length = std::max(w, h);
                while (along(0, width) == c) {
                    int i = 1;
                    while (along(i, width) == axis) ++i;
                    if (along(i, width) != axis + 8 && along(i, width) != axis + 16) break;
                    brokenEnd = brokenEnd || along(i, width) == axis + 16;
                    length = std::min(length, i + 1);
                    ++width;
                }
                if (!width) continue;
            }

            // Fit to the central bank vertices. The same geometry is used for
            // rendering, height queries, track marks, shadows and mouse picking.
            const int n = length * sub, m = width * sub;
            const int reach = std::min({sub - 1, (vertical ? x : y) * sub,
                                        ((vertical ? w - x : h - y) - width) * sub});
            auto index = [&](int i, int j) {
                return std::size_t(y * sub + i * dy + j * dx) * stride + x * sub + i * dx + j * dy;
            };
            float a = heights[index(0, m / 2)], b = heights[index(n, m / 2)];
            if (brokenStart && !brokenEnd) a = std::max(a, b - 8.0f);
            if (brokenEnd && !brokenStart) b = std::max(b, a - 8.0f);
            for (int i = 0; i <= n; ++i) {
                const float t = float(i) / float(n);
                const float deck = a + t * (b - a);
                const float tip = std::min(brokenStart ? t : 1.0f, brokenEnd ? 1.0f - t : 1.0f);
                const float strength = std::min(1.0f, tip * n * (2.0f / sub));
                for (int j = -reach; j <= m + reach; ++j) {
                    const float outside = float(std::max(-j, j - m)) * (32.0f / sub);
                    const float shoulder = stairs ? 11.0f : stone ? 6.0f : 5.0f;
                    const float blend = std::clamp(1.0f - (outside - shoulder) / 11.0f, 0.0f, 1.0f);
                    if (blend <= 0) continue;
                    const float rail = std::max(0.0f, 1.0f - std::abs(outside - (shoulder - 2.0f)) / 3.2f);
                    const auto k = index(i, j);
                    const float shift = (deck + rail * 1.4f - heights[k]) * blend * strength;
                    heights[k] += shift;
                    if (!base.empty()) base[k] += shift;
                }
            }
        }
    }
}

}  // namespace d2k::render::crossings
