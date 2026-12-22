// Reimagined crossings. Run without game data or a GPU.
#include "render/crossings.hpp"
#include "render3d/terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
using namespace d2k::render3d;
namespace cr = d2k::render::crossings;
int errors = 0;
#define CHECK(q)                                                                                                                   \
    do {                                                                                                                           \
        if (!(q)) {                                                                                                                \
            std::fprintf(stderr, "line %d: %s\n", __LINE__, #q);                                                                   \
            ++errors;                                                                                                              \
        }                                                                                                                          \
    } while (false)

// A vertical bridge ends on a driveable row that extends under both
// buttresses. The next row is the sloping bank. Check the collision
// heightfield and the mesh drawn beneath the bridge independently.
void landing(bool vertical) {
    constexpr int n = 6, sub = 8, stride = n * sub + 1;
    auto cell = [&](int x, int y) { return vertical ? y * n + x : x * n + y; };
    auto grid = [&](int x, int y) { return vertical ? y * stride + x : x * stride + y; };
    std::vector<std::uint8_t> codes(n * n), drive(n * n);
    for (int j = 0; j < 4; ++j)
        for (int i = 1; i <= 4; ++i) {
            codes[cell(i, j)] = std::uint8_t((vertical ? cr::kVertical : cr::kMetal) +
                                             (j == 0 ? 4 : j == 3 ? 8 : 0) + (i == 1 ? 1 : i == 4 ? 2 : 0));
            drive[cell(i, j)] = i == 2 || i == 3;
        }
    for (int j = 3; j < n; ++j)
        for (int i = 1; i <= 4; ++i) drive[cell(i, j)] = 1;
    cr::markRaised(codes, n, n);
    std::vector<float> z(stride * stride);
    for (int y = 0; y < stride; ++y)
        for (int x = 0; x < stride; ++x) z[grid(x, y)] = 30.f + (x - 24) * 1.25f;
    auto base = z;
    cr::fit(codes, n, n, sub, z, base, drive);
    CHECK(z == base);
    float steepest = 0;
    for (int y = 24; y < stride - 1; ++y)
        for (int x = 8; x < 40; ++x) {
            const float p = z[grid(x, y)];
            steepest = std::max({steepest, std::abs(p - z[grid(x + 1, y)]), std::abs(p - z[grid(x, y + 1)])});
        }
    CHECK(steepest <= 4.f * .35f + .001f);
    CHECK(z[grid(16, 29)] == 30.f && z[grid(32, 29)] == 30.f);
    CHECK(z[grid(3, 10)] == 30.f - 21 * 1.25f);
    std::vector<TerrainVertex> vertices(z.size());
    for (int y = 0; y < stride; ++y)
        for (int x = 0; x < stride; ++x) vertices[y * stride + x] = {4.f * x, z[y * stride + x], 4.f * y, 0, 1, 0, 1};
    BridgeMesh mesh;
    mesh.build(codes, n, n, sub, z, vertices, drive);
    CHECK(vertices[grid(12, 28)].y == z[grid(12, 28)] && vertices[grid(36, 28)].y == z[grid(36, 28)]);
    // Do not open a crack along the shared deck/support edge.
    CHECK(vertices[grid(16, 24)].y == z[grid(16, 24)] && vertices[grid(32, 24)].y == z[grid(32, 24)]);
    CHECK(vertices[grid(24, 16)].y < 1.f);
}

void repaint() {
    // A mission cuts the middle of a vertical bridge, then restores it.
    const std::vector<int> intact = {350,351,352, 370,371,372, 370,371,372, 370,371,372,
                                     370,371,372, 370,371,372, 387,388,389};
    auto tiles = intact;
    const auto at = [&](int x, int y) { return tiles[y * 3 + x]; };
    auto codes = cr::detect("BLOXXMAS.R8", 3, 7, tiles);
    const auto flat = codes;
    cr::markRaised(codes, 3, 7);
    CHECK(!codes.empty() && codes != flat);
    CHECK(!cr::changed("bloxxmas.r8", 3, 7, codes, at));
    tiles[4] |= 0xf000;
    CHECK(!cr::changed("BLOXXMAS", 3, 7, flat, at));
    tiles = {350,351,352, 370,371,372, 390,391,392, 48,50,70, 347,348,349, 367,368,369, 387,388,389};
    CHECK(cr::changed("BLOXXMAS", 3, 7, flat, at) && cr::changed("BLOXXMAS", 3, 7, codes, at));
    auto broken = cr::detect("BLOXXMAS", 3, 7, tiles);
    cr::markRaised(broken, 3, 7);
    CHECK(!cr::changed("BLOXXMAS", 3, 7, broken, at));
    tiles[10] = 45;   // sand in the gap
    CHECK(!cr::changed("BLOXXMAS", 3, 7, broken, at));
    tiles = intact;
    CHECK(cr::changed("BLOXXMAS", 3, 7, broken, at));
    tiles.assign(21, 0);
    CHECK(cr::changed("BLOXXMAS", 3, 7, codes, at));
    CHECK(!cr::changed("BLOXXMAS", 3, 7, {}, at));
    tiles = {340,341,342,360,361,362,380,381,382};
    CHECK(cr::changed("BLOXBGBS", 3, 3, {}, at));
    const auto stairs = cr::detect("BLOXBGBS", 3, 3, tiles);
    tiles[4] = 10;
    CHECK(cr::changed("BLOXBGBS", 3, 3, stairs, at));
    // Other tilesets need no periodic scan, even on a very large map.
    int reads = 0;
    CHECK(!cr::changed("BLOXBAT", 4096, 4096, {}, [&](int, int) { return ++reads; }));
    CHECK(reads == 0);
}

void check(const std::vector<int>& tiles, int w, int h, int expected, bool broken = false, bool plateau = false) {
    const bool canyon = tiles[0] == 349;
    auto codes = cr::detect(canyon ? "BLOXBGBS" : "BLOXXMAS", w, h, tiles);
    const auto flat = codes;
    cr::markRaised(codes, w, h);
    CHECK(codes.size() == flat.size());
    const auto spans = cr::spans(codes, w, h);
    CHECK(std::count_if(spans.begin(), spans.end(), [&](const auto& s) { return codes[s.y * w + s.x] & cr::kRaised; }) == expected);
    constexpr int sub = 8;
    const int stride = w * sub + 1;
    const auto grid = std::size_t(stride) * (h * sub + 1);
    std::vector<TerrainVertex> vertices(grid);
    std::vector<float> z(grid), base;
    for (int j = 0; j < h * sub + 1; ++j)
        for (int i = 0; i < stride; ++i) {
            const int k = j * stride + i;
            z[k] = 27.0f + i * .04f + j * .08f;
            if (canyon) z[k] = !plateau && i >= 14 && i <= 34 && (j < 5 || j > 19) ? .3f : 71.f;
            vertices[k] = {i * 4.0f, z[k], j * 4.0f, 0, 1, 0, .8f};
        }
    auto same = z;
    cr::fit(codes, w, h, sub, z, base);
    cr::fit(flat, w, h, sub, same, base);
    CHECK(z == same);
    for (std::size_t i = 0; i < grid; ++i) vertices[i].y = z[i];
    BridgeMesh mesh;
    mesh.build(codes, w, h, sub, z, vertices);
    if (!expected) {
        CHECK(vertices.size() == grid && mesh.close.empty() && mesh.distant.empty());
        return;
    }
    CHECK(vertices.size() > grid);
    CHECK(!mesh.distant.empty() && mesh.close.size() > mesh.distant.size());
    CHECK(mesh.close.size() % 3 == 0 && mesh.distant.size() % 3 == 0);
    int lowered = 0, raised = 0, wear = 0, railContacts = 0;
    for (std::size_t i = 0; i < grid; ++i) {
        if (vertices[i].y < z[i] - 3) ++lowered;
        CHECK(vertices[i].sun >= 0);
    }
    CHECK(plateau ? lowered == 0 : lowered > 0);
    if (canyon && !plateau) {
        const auto middle = 12 * stride + 24;
        CHECK(vertices[middle].y < 1.f && z[middle] >= 70.f);
        CHECK(vertices[12 * stride + 3].y >= 70.f);
        for (std::size_t k = grid; k < vertices.size(); ++k) {
            const auto& v = vertices[k];
            // The centre of the vault stays hollow. The flat approach
            // and its rails fit the same wheel envelope as the steel deck.
            if (v.x >= 90 && v.x <= 102) CHECK(v.y > 50.f);
        }
    }
    for (std::size_t i = grid; i < vertices.size(); ++i) {
        const auto& v = vertices[i];
        CHECK(std::abs(v.nx * v.nx + v.ny * v.ny + v.nz * v.nz - 1) < .001f);
        CHECK(v.x >= -.001f && v.x <= w * 32 + .001f && v.z >= -.001f && v.z <= h * 32 + .001f);
        CHECK(std::isfinite(v.y) && v.sun < 0);
        if (v.sun <= -10) ++raised;
        if (v.y > 28) ++wear;
        // The largest standard Harvester is 48.125 world pixels wide.
        // On either outer lane the wheels need a shoulder beyond the
        // centre's 16 px half-cell. Check the near and far railings here.
        for (const auto& s : spans) {
            const float dx = v.x - s.x * 32.f, dz = v.z - s.y * 32.f;
            const float t = s.vertical ? dz : dx;
            const float l = s.vertical ? dx : dz;
            if (t <= 0 || t >= s.length * 32 || l <= -10 || l >= s.width * 32 + 10) continue;
            const float deck = canyon ? 71.f : 27.0f + v.x * .01f + v.z * .02f;
            // A broken end slopes down. Use a generous tolerance for slope
            // surface trim. Posts stand over six pixels above the deck.
            if (v.y > deck + 2.f) ++railContacts;
        }
        if (broken) CHECK(v.z <= 96 || v.z >= 128);
    }
    CHECK(raised && wear);
    CHECK(railContacts == 0);
    for (const auto* indices : {&mesh.close, &mesh.distant}) {
        for (auto v : *indices) CHECK(v >= grid && v < vertices.size());
        for (std::size_t i = 0; i + 2 < indices->size(); i += 3) {
            const auto& a = vertices[(*indices)[i]];
            const auto& b = vertices[(*indices)[i + 1]];
            const auto& c = vertices[(*indices)[i + 2]];
            CHECK(a.sun == b.sun && a.sun == c.sun);
            auto P = [](const TerrainVertex& v) { return Vec3{v.x, v.y, v.z}; };
            CHECK(dot(cross(P(b) - P(a), P(c) - P(a)), {a.nx, a.ny, a.nz}) > .001f);
        }
    }
    // A spice refresh can rewrite a row of terrain vertices. The bed stays below the deck,
    // the height queries and the road surface used by moving objects are unchanged.
    const auto before = vertices;
    for (std::size_t i = 0; i < grid; ++i) vertices[i].y = z[i];
    mesh.applyBed(vertices);
    for (std::size_t i = 0; i < grid; ++i) CHECK(vertices[i].y == before[i].y);
    CHECK(z == same);
    std::printf("  %dx%d  %zu vertices  %zu / %zu triangles  %d bed vertices\n", w, h, vertices.size() - grid,
                mesh.close.size() / 3, mesh.distant.size() / 3, lowered);
}
} // namespace

int main() {
    repaint();
    landing(true);
    landing(false);
    const std::vector<int> canyon = {349, 350, 351, 352, 353, 354, 369, 370, 371, 372, 373, 374, 389, 390, 391, 392, 393, 394};
    check(canyon, 6, 3, 1);
    check(canyon, 6, 3, 1, false, true);
    check({349, 350, 351, 352, 353, 354, 369, 370, 371, 372, 373, 374, 389, 390, 391, 48, 393, 394}, 6, 3, 0);
    // The old grate and its diagonal braces are ink on sand. If they feed
    // the rock classifier the deck permanently acquires a second outline.
    for (int extra : {0, cr::kRaised}) {
        for (int axis : {cr::kMetal, cr::kVertical})
            for (int edge : {0, 1, 2}) {
                CHECK(cr::overSand(axis + edge + extra));
                CHECK(cr::overSand(axis + edge + extra + 12));
                CHECK(cr::overSand(axis + edge + extra + 16));
                CHECK(!cr::overSand(axis + edge + extra + 4));
                CHECK(!cr::overSand(axis + edge + extra + 8));
            }
    }
    for (int code = 0; code <= 27; ++code) CHECK(!cr::overSand(code));

    check({340, 341, 342, 343, 360, 362, 361, 363, 360, 361, 362, 363, 380, 381, 382, 383}, 4, 4, 1);
    check({350, 351, 351, 352, 370, 371, 371, 372, 344, 385, 345, 346, 364, 365,
           365, 366, 384, 345, 385, 386, 367, 368, 368, 369, 556, 387, 388, 389},
          4, 7, 1);
    check({350, 351, 352, 370, 371, 372, 390, 391, 392, 48, 50, 70, 347, 348, 349, 367, 368, 369, 387, 388, 389}, 3, 7, 2, true);
    check({360, 363}, 2, 1, 0);
    check({340, 341, 342, 343, 360, 362, 361, 363, 380, 381, 48, 383}, 4, 3, 0);
    // On a very crowded custom map we still keep the surface material
    // of every crossing, and stop between complete kits.
    std::vector<std::uint8_t> crowded;
    constexpr int row = 10, count = 80;
    for (int j = 0; j < count; ++j) {
        for (int side : {1, 0, 0, 0, 2}) {
            for (int i = 0; i < row; ++i) crowded.push_back(cr::kMetal + side + (!i ? 4 : i + 1 == row ? 8 : 0));
        }
    }
    const auto original = crowded;
    cr::markRaised(crowded, row, count * 5);
    int parts = 0;
    for (int i = 0; i < count; ++i) {
        const int offset = i * row * 5;
        const int lifted = crowded[offset] & cr::kRaised;
        if (lifted) parts += 3 * row;
        for (int k = offset; k < offset + row * 5; ++k) CHECK(crowded[k] == (original[k] | lifted));
    }
    CHECK(parts <= 2048 && parts >= 2048 - 3 * row);
    auto again = crowded;
    cr::markRaised(again, row, count * 5);
    CHECK(again == crowded);
    return errors ? 1 : 0;
}
