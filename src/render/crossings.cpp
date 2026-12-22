#include "render/crossings.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <deque>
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

// At build time the guide already has a tile array. Later checks read the
// live cells directly, without copying the entire map every quarter second.
template <class TileAt>
std::vector<std::uint8_t> scan(std::string_view tileset, int w, int h, const TileAt& tileAt) {
    std::string name(tileset.substr(0, tileset.find('.')));
    for (char& c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
    const bool canyon = name == "BLOXBGBS";
    if ((!canyon && name != "BLOXXMAS") || w <= 0 || h <= 0) return {};
    std::vector<std::uint8_t> result;
    auto put = [&](int x, int y, int code) {
        if (result.empty()) result.resize(std::size_t(w) * h);
        result[std::size_t(y) * w + x] = std::uint8_t(code);
    };
    auto at = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < w && y < h ? tileAt(x, y) & 0x0fff : -1;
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
    if (!canyon && !result.empty()) {
        // A wide bridge may have a narrow, walkable landing cap one row
        // farther down the bank (6PLAY4). It belongs to the ground. End
        // both traffic lanes and both edge beams at the common threshold.
        for (int y = 1; y + 1 < h; ++y) {
            for (int x = 1; x + 2 < w; ++x) {
                if (at(x, y) != 368 || at(x + 1, y) != 368 || at(x - 1, y) != 367 || at(x + 2, y) != 369 ||
                    at(x, y + 1) != 387 || at(x + 1, y + 1) != 388 || at(x + 2, y + 1) != 389 ||
                    section(at(x + 1, y + 2)) == kVertical) continue;
                if (result[std::size_t(y) * w + x] != kVertical + 8) continue;
                put(x + 1, y, kVertical + 8);
                put(x + 2, y, kVertical + 10);
                put(x + 1, y + 1, 0);
                put(x + 2, y + 1, 0);
            }
        }
    }
    return result;
}

}  // namespace

std::vector<std::uint8_t> detect(std::string_view tileset, int w, int h, const std::vector<int>& tiles) {
    if (tiles.size() != std::size_t(w) * h) return {};
    return scan(tileset, w, h, [&](int x, int y) { return tiles[std::size_t(y) * w + x]; });
}

bool changed(std::string_view tileset, int w, int h, const std::vector<std::uint8_t>& built,
             const std::function<int(int, int)>& tileAt) {
    return pending(tileset, w, h, built, tileAt) != 0;
}

std::uint64_t pending(std::string_view tileset, int w, int h, const std::vector<std::uint8_t>& built,
                      const std::function<int(int, int)>& tileAt, int* cell) {
    const auto now = scan(tileset, w, h, tileAt);
    // markRaised records the 3D drawing budget. It is derived entirely
    // from the layout, so a flat rescan must ignore that bit. An empty list = no crossings at all.
    const std::size_t n = std::max(now.size(), built.size());
    std::uint64_t hash = 14695981039346656037ull;
    std::size_t first = n;
    for (std::size_t i = 0; i < n; ++i) {
        const int a = i < now.size() ? now[i] : 0, b = i < built.size() ? built[i] & ~kRaised : 0;
        if (a != b && first == n) first = i;
        hash = (hash ^ std::uint64_t(a)) * 1099511628211ull;
    }
    if (first == n) return 0;
    if (cell) *cell = int(first);
    return hash ? hash : 1;
}

std::vector<Span> spans(const std::vector<std::uint8_t>& codes, int w, int h) {
    std::vector<Span> result;
    if (w <= 0 || h <= 0 || codes.size() != std::size_t(w) * h) return result;
    auto code = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < w && y < h ? int(codes[std::size_t(y) * w + x] & ~kRaised) : 0;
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

            if (length > (vertical ? h - y : w - x) || width > (vertical ? w - x : h - y)) continue;
            result.push_back({x, y, length, width, c, vertical, brokenStart, brokenEnd});
        }
    }
    return result;
}

void markRaised(std::vector<std::uint8_t>& codes, int w, int h) {
    // Limit auxiliary geometry on very large hand-painted maps. Incomplete
    // kits and excess spans retain the same material as the overhead view.
    if (w <= 0 || h <= 0 || codes.size() != std::size_t(w)*h) return;
    for (auto& code : codes) code &= ~kRaised;  // A refresh gets the same budget.
    int budget = 2048;
    for (const auto& span : spans(codes, w, h)) {
        // The canyon kit has complete sides and no variable-size pieces.
        if (span.code == 16 && budget >= span.length && span.y && span.y+1 < h) {
            bool complete = true;
            for (int y = -1; y <= 1; ++y)
                for (int x = 0; x < 6; ++x)
                    if (codes[std::size_t(span.y+y)*w+span.x+x] != 16 + y*6+x) complete = false;
            if (complete) {
                for (int y = -1; y <= 1; ++y)
                    for (int x = 0; x < 6; ++x) codes[std::size_t(span.y+y)*w+span.x+x] |= kRaised;
                budget -= span.length;
            }
            continue;
        }
        if (span.code < kMetal || span.length < 3 || span.width * span.length > budget) continue;
        const int dx = span.vertical ? 0 : 1, dy = 1 - dx;
        const int axis = span.vertical ? kVertical : kMetal;
        const int margin = span.vertical ? span.x : span.y;
        if (!margin || margin + span.width >= (span.vertical ? w : h)) continue;
        auto at = [&](int i, int j) -> std::uint8_t& {
            return codes[std::size_t(span.y + i * dy + j * dx) * w + span.x + i * dx + j * dy];
        };
        bool intact = true;
        for (int i = 0; i < span.length && intact; ++i) {
            const int end = i == 0 ? (span.brokenStart ? 12 : 4) :
                            i == span.length - 1 ? (span.brokenEnd ? 16 : 8) : 0;
            if (at(i, -1) != axis + end + 1 || at(i, span.width) != axis + end + 2) intact = false;
            for (int j = 0; j < span.width; ++j)
                if (at(i, j) != axis + end) intact = false;
        }
        if (!intact) continue;
        budget -= span.width * span.length;
        for (int i = 0; i < span.length; ++i)
            for (int j = -1; j <= span.width; ++j) at(i, j) |= kRaised;
    }
}

void fit(const std::vector<std::uint8_t>& codes, int w, int h, int sub,
         std::vector<float>& heights, std::vector<float>& base,
         const std::vector<std::uint8_t>& drive, float ramp) {
    if (codes.empty() || w <= 0 || h <= 0 || sub < 2 || codes.size() != std::size_t(w) * h) return;
    const int stride = w * sub + 1;
    if (heights.size() != std::size_t(stride) * (h * sub + 1) || (!base.empty() && base.size() != heights.size())) return;
    const bool grade = drive.size() == codes.size() && ramp > 0;
    // At a shared vertex a drivable bank includes the edge of its cell.
    // The deck stays rigid even if two neighbouring approaches meet.
    auto bank = [&](int gx, int gy) {
        if (!grade || gx < 0 || gy < 0 || gx >= stride || gy > h * sub) return false;
        bool passable = false;
        for (int y = std::max(gy - 1, 0) / sub; y <= std::min(h - 1, gy / sub); ++y)
            for (int x = std::max(gx - 1, 0) / sub; x <= std::min(w - 1, gx / sub); ++x) {
                const auto k = std::size_t(y) * w + x;
                const int code = codes[k] & ~kRaised;
                if ((code >= 16 && code < 22) || (code >= kMetal && code % 4 == 0)) return false;
                passable |= drive[k] != 0;
            }
        return passable;
    };
    struct Point { int x, y; };
    std::vector<Point> rim;
    for (const auto& span : spans(codes, w, h)) {
        auto [x, y, length, width, code, vertical, brokenStart, brokenEnd] = span;
        // The entire upper row of a stair is a traversable landing.
        if (code == 2) {
            ++y;
            --length;
        }
        const bool stairs = code == 2, stone = code == 16;
        const int dx = vertical ? 0 : 1, dy = 1 - dx;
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
        for (int i = stairs ? 1 : 0; i <= n; ++i) {
            const float t = float(i) / float(n);
            const float deck = a + t * (b - a);
            const float tip = std::min(brokenStart ? t : 1.0f, brokenEnd ? 1.0f - t : 1.0f);
            const float strength = std::min(1.0f, tip * n * (2.0f / sub));
            for (int j = -reach; j <= m + reach; ++j) {
                const float outside = float(std::max(-j, j - m)) * (32.0f / sub);
                const float shoulder = stairs ? 11.0f : stone ? 6.0f : 5.0f;
                const float blend = std::clamp(1.0f - (outside - shoulder) / 11.0f, 0.0f, 1.0f);
                if (blend <= 0) continue;
                const int gx = x * sub + i * dx + j * dy, gy = y * sub + i * dy + j * dx;
                if (outside > 0 && bank(gx, gy)) continue;
                if (grade && !stairs && outside <= 0 && (i == 0 || i == n || j == 0 || j == m)) rim.push_back({gx, gy});
                const float rail = outside <= 0 ? 0.f : std::max(0.0f, 1.0f - std::abs(outside - (shoulder - 2.0f)) / 3.2f);
                const auto k = index(i, j);
                const float shift = (deck + rail * 1.4f - heights[k]) * blend * strength;
                heights[k] += shift;
                if (!base.empty()) base[k] += shift;
            }
        }
    }

    if (rim.empty()) return;
    // Extend the allowable grade out from the fixed deck edge. Only
    // displaced vertices propagate further, and never across a cliff.
    // Separate raising and lowering so competing banks cannot oscillate.
    const float rise = ramp * 32.f / sub;
    for (const float sign : {1.f, -1.f}) {
        std::deque<Point> queue(rim.begin(), rim.end());
        while (!queue.empty()) {
            const auto [x, y] = queue.front();
            queue.pop_front();
            const float limit = heights[std::size_t(y) * stride + x] + sign * rise;
            for (Point p : {Point{x - 1, y}, Point{x + 1, y}, Point{x, y - 1}, Point{x, y + 1}}) {
                if (!bank(p.x, p.y)) continue;
                const auto k = std::size_t(p.y) * stride + p.x;
                if (sign * (heights[k] - limit) <= 0) continue;
                if (!base.empty()) base[k] += limit - heights[k];
                heights[k] = limit;
                queue.push_back(p);
            }
        }
    }
}

}  // namespace d2k::render::crossings
