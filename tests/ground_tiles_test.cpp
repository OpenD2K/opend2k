// The ground cache's bookkeeping (render3d/ground_tiles.hpp), without SDL or game data: every point of the ground in view must be
// found by the shader's rule or be reported as missing, whatever the camera does.
#include "render3d/camera3d.hpp"
#include "render3d/ground_tiles.hpp"

#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <tuple>

using namespace d2k::render3d;

namespace {

int failed = 0;
#define CHECK(c)                                                      \
    do {                                                              \
        if (!(c)) {                                                   \
            if (++failed < 20) std::printf("line %d: %s\n", __LINE__, #c); \
        }                                                             \
    } while (0)

constexpr float kMap = 128 * 32, kTop = 72;
constexpr int kTile = GroundTiles::kSize * GroundTiles::kSize + GroundTiles::kJobOverhead;

struct Rig {
    Camera3D cam;
    GroundTiles tiles;
    GroundTiles::Params p;
    int w = 1920, h = 1080;
    explicit Rig(int slots = 160) {
        tiles.reset(slots);
        p.domain = {-640, -640, kMap + 640, kMap + 640};
        p.budget = 6 * kTile;
    }
    float ground(float x, float z) const { return std::sin(x * 0.01f) * std::cos(z * 0.013f) > 0.5f ? kTop : 0.0f; }
    void look(float x, float y, float zoom, float tilt = 0.61f, float yaw = 0) {
        cam.setViewport(w, h);
        cam.update({x, y, zoom, yaw, tilt}, 0, 0, true);
        p.view = {cam.eye(), cam.forward(), cam.right(), cam.up(), 0, 0, cam.pixelsPerUnit(1)};
        p.view.tanY = float(h) * 0.5f / cam.pixelsPerUnit(1);
        p.view.tanX = p.view.tanY * float(w) / float(h);
    }
    template <class Lit>
    void frame(Lit&& lit) {
        tiles.update(p, [](const GroundRect&) { return std::pair(0.0f, kTop); }, lit);
        int texels = 0;
        std::set<int> slots;
        for (const auto& j : tiles.jobs()) {
            texels += (j.x1 - j.x0) * (j.y1 - j.y0);
            CHECK(j.x0 % 2 == 0 && j.y0 % 2 == 0 && j.x1 % 2 == 0 && j.y1 % 2 == 0);
            CHECK(j.x0 >= 0 && j.y0 >= 0 && j.x1 <= GroundTiles::kSize && j.y1 <= GroundTiles::kSize && j.x1 > j.x0 && j.y1 > j.y0);
            CHECK(slots.insert(j.slot).second);
        }
        CHECK(texels <= p.budget + kTile);
    }
    void frame() { frame([](const GroundRect&) { return true; }); }
    // terrain3_fs (GROUND_LIT): which tile a point reads; false = none. level: the one it wanted.
    bool lookup(float x, float y, float z, GroundTile& t, int& level) const {
        const float depth = dot(Vec3{x, y, z} - p.view.eye, p.view.fwd);
        level = GroundTiles::levelFor(p.view.ppu * p.sharp * tiles.bias(), depth);
        const int base = p.soft ? GroundTiles::baseLevel(level) : level;
        for (const int l : {level, level - 1, level + 1, level + 2, base}) {
            if (l < GroundTiles::kMinLevel || l > GroundTiles::kMaxLevel) continue;
            const float s = GroundTiles::worldSize(l);
            t = {l, int(std::floor(x / s)), int(std::floor(z / s))};
            const int px = t.x & 63, py = (t.y & 63) + 64 * (l - GroundTiles::kMinLevel);
            const std::uint32_t e = tiles.page()[std::size_t(py * 64 + px)];
            if ((e >> 24) < 128) continue;
            CHECK(tiles.slotAt(t) == int(e & 0xFFFF));  // (the entry is this tile's, not one 64 tiles away)
            return true;
        }
        return false;
    }
    // Points all over the picture: how many lack a tile, how many read a coarser one than they want.
    std::pair<int, int> scan() const {
        int none = 0, coarse = 0;
        for (int j = 0; j <= 24; ++j)
            for (int i = 0; i <= 40; ++i) {
                Vec3 o, d;
                cam.ray(float(w) * float(i) / 40, float(h) * float(j) / 24, o, d);
                for (const float y : {0.0f, kTop}) {
                    if (d.y > -1e-3f) continue;
                    const float t = (o.y - y) / -d.y, x = o.x + d.x * t, z = o.z + d.z * t;
                    if (x < p.domain.x0 || z < p.domain.z0 || x >= p.domain.x1 || z >= p.domain.z1) continue;
                    GroundTile tile;
                    int level = 0;
                    const bool found = lookup(x, y, z, tile, level);
                    if (!found) ++none;
                    else if (tile.level < level) ++coarse;
                    // Not there, and not said so: the picture would have a hole.
                    if (!found) CHECK(tiles.missing({x - 0.5f, z - 0.5f, x + 0.5f, z + 0.5f}));
                }
            }
        return {none, coarse};
    }
};

}  // namespace

int main() {
    // A level has between one and 1.42 texels per pixel.
    for (float z = 30; z < 60000; z *= 1.07f)
        for (const float ppu : {900.0f, 2015.0f, 4030.0f}) {
            const int l = GroundTiles::levelFor(ppu, z);
            const float per = GroundTiles::density(l) / (ppu / z);
            CHECK(l == GroundTiles::kMinLevel || l == GroundTiles::kMaxLevel || (per > 0.999f && per < 1.4146f));
        }
    // Every pose fills up, a few tiles per frame, and then rests.
    for (const auto& [x, y, zoom, tilt, yaw] : {std::tuple(2000.f, 1800.f, 1.f, 0.61f, 0.f), std::tuple(300.f, 300.f, 0.5f, 0.61f, 1.f), std::tuple(900.f, 3000.f, 3.f, 1.0f, 2.f),
                                                std::tuple(2100.f, 2100.f, 6.f, 0.3f, 4.f), std::tuple(2000.f, 2000.f, 1.3f, 0.0f, 0.5f), std::tuple(0.f, 4096.f, 2.f, 0.8f, 5.f)}) {
        Rig r;
        r.look(x, y, zoom, tilt, yaw);
        r.frame();
        CHECK(r.scan().first > 0);  // (not all in one frame)
        int frames = 1;
        for (; frames < 120 && !(r.tiles.complete() && r.tiles.jobs().empty()); ++frames) r.frame(), r.scan();
        CHECK(frames < 80);
        CHECK(r.tiles.complete());
        CHECK((r.scan() == std::pair(0, 0)));
        r.frame();
        CHECK(r.tiles.jobs().empty());
        CHECK(!r.tiles.takePageDirty() || !r.tiles.takePageDirty());
    }
    // Scrolling, turning and zooming at an ordinary speed: once it is full nothing is ever missing.
    {
        Rig r(200);
        for (int i = 0; i < 40; ++i) r.look(1200, 1200, 1.2f), r.frame();
        CHECK(r.tiles.complete());
        int none = 0;
        for (int i = 0; i < 240; ++i) {
            const float t = float(i) / 240;
            r.look(1200 + 1800 * t, 1200 + 900 * t, 1.2f + 0.8f * t, 0.61f + 0.2f * t, 0.6f * t);
            r.frame();
            none += r.scan().first;
            CHECK(r.tiles.jobs().size() < 9);
        }
        CHECK(none == 0);
    }
    // A jump: all of it missing for the moment, then there again. Dragged about: nothing is baked for places seen once.
    {
        Rig r;
        for (int i = 0; i < 40; ++i) r.look(700, 700, 1), r.frame();
        r.look(3300, 3300, 1);
        r.frame();
        CHECK(!r.tiles.complete());
        r.scan();
        for (int i = 0; i < 40; ++i) r.frame();
        CHECK(r.tiles.complete() && (r.scan() == std::pair(0, 0)));
        r.p.hold = true;
        r.look(700, 3300, 1);
        r.frame();
        CHECK(r.tiles.jobs().empty());
        r.scan();
    }
    // The ground changes: exactly there it is baked again, at once where it is in view, later where it is not.
    {
        Rig r;
        for (int i = 0; i < 40; ++i) r.look(2000, 2000, 1), r.frame();
        r.tiles.invalidate({2000, 2000, 2032, 2032});
        r.frame();
        CHECK(!r.tiles.jobs().empty() && r.tiles.jobs().size() <= 9);
        for (const auto& j : r.tiles.jobs()) {
            const GroundRect t = GroundTiles::rectOf(j.tile);
            const float d = GroundTiles::density(j.tile.level);
            CHECK(t.x0 + float(j.x0 - 8) / d <= std::max(2000.0f, t.x0 - 8 / d) + 0.01f && t.z0 + float(j.y0 - 8) / d <= std::max(2000.0f, t.z0 - 8 / d) + 0.01f);
            CHECK(t.x0 + float(j.x1 - 8) / d >= std::min(2032.0f, t.x1 + 8 / d) - 0.01f && t.z0 + float(j.y1 - 8) / d >= std::min(2032.0f, t.z1 + 8 / d) - 0.01f);
            CHECK((j.x1 - j.x0) * (j.y1 - j.y0) < 60 * 60);
        }
        CHECK(r.tiles.complete());  // (the old picture stays meanwhile)
        r.frame();
        CHECK(r.tiles.jobs().empty());
        r.tiles.invalidate({300, 300, 400, 400});
        r.frame();
        CHECK(r.tiles.jobs().empty());
    }
    // Too few tiles for the view: fewer texels per pixel until it fits, all of them again when it does.
    {
        Rig r(60);
        for (int i = 0; i < 80; ++i) r.look(2000, 2000, 1, 1.0f), r.frame(), r.scan();
        CHECK(r.tiles.bias() < 1 && r.tiles.complete());
        r.w = 640, r.h = 360;
        for (int i = 0; i < 400; ++i) r.look(2000, 2000, 1), r.frame(), r.scan();
        CHECK(r.tiles.bias() == 1 && r.tiles.complete());
    }
    // ... or more of them: what is there stays where it is, and the picture gets all its texels.
    {
        Rig r(60);
        std::map<int, GroundTile> in;
        for (int i = 0; i < 60; ++i) {
            r.look(2000, 2000, 1, 1.0f), r.frame(), r.scan();
            for (const auto& j : r.tiles.jobs()) in[j.slot] = j.tile;
        }
        CHECK(r.tiles.tight() > 10 && !in.empty());
        r.tiles.grow(240);
        for (const auto& [slot, tile] : in) CHECK(r.tiles.used(slot) && r.tiles.slotAt(tile) == slot);
        for (int i = 0; i < 80; ++i) r.frame(), r.scan();
        CHECK(r.tiles.slots() == 240 && r.tiles.bias() == 1 && r.tiles.tight() == 0 && r.tiles.complete());
        CHECK((r.scan() == std::pair(0, 0)));
    }
    // In the dark nothing is baked; what is uncovered later is.
    {
        Rig r;
        r.look(2000, 2000, 1);
        for (int i = 0; i < 5; ++i) {
            r.frame([](const GroundRect&) { return false; });
            CHECK(r.tiles.jobs().empty() && r.tiles.complete());
        }
        r.frame([](const GroundRect& q) { return q.overlaps({1900, 1900, 2100, 2100}); });
        CHECK(!r.tiles.jobs().empty() && r.tiles.jobs().size() <= 6);
    }
    // A picture that never reached the graphics chip, and another sun.
    {
        Rig r;
        r.look(2000, 2000, 1);
        r.frame();
        const auto lost = r.tiles.jobs();
        r.tiles.jobsLost();
        for (const auto& j : lost) CHECK(r.tiles.slotAt(j.tile) < 0);
        for (int i = 0; i < 60; ++i) r.frame();
        CHECK(r.tiles.complete());
        const int in = r.tiles.wanted();
        r.p.stamp = 7;
        std::set<int> again;
        for (int i = 0; i < in; ++i) {
            r.frame();
            CHECK(r.tiles.jobs().size() == 1 && r.tiles.complete());
            for (const auto& j : r.tiles.jobs()) again.insert(j.slot);
        }
        CHECK(int(again.size()) == in);
        r.frame();
        CHECK(r.tiles.jobs().empty());
    }
    // The base of the view (phones): nothing is ever missing, whatever the camera does, only soft, and it sharpens as usual.
    {
        for (int l = GroundTiles::kMinLevel; l <= GroundTiles::kMaxLevel; ++l) {
            const int b = GroundTiles::baseLevel(l);
            CHECK(b >= GroundTiles::kMinLevel && b <= l && l - b <= 5 && (b + 6) % 4 == 0 && (l - b >= 2 || b == GroundTiles::kMinLevel));
        }
        Rig r(200);
        r.p.soft = true;
        const auto soft = [&](int most) {
            r.tiles.update(r.p, [](const GroundRect&) { return std::pair(0.0f, kTop); }, [](const GroundRect&) { return true; });
            CHECK(r.tiles.complete());
            CHECK(r.scan().first == 0);
            CHECK(int(r.tiles.jobs().size()) <= most);
        };
        r.look(700, 700, 1);
        soft(40);
        for (int i = 0; i < 60; ++i) soft(8);
        CHECK((r.scan() == std::pair(0, 0)));
        for (int i = 0; i < 60; ++i) r.look(700, 700, 1 + 0.08f * float(i), 0.61f + 0.01f * float(i)), soft(16);  // a fast pinch
        for (int i = 0; i < 90; ++i) soft(8);
        CHECK((r.scan() == std::pair(0, 0)));
        for (int i = 0; i < 40; ++i) r.look(700, 700, std::max(0.3f, 5.7f - 0.2f * float(i))), soft(24);
        for (int i = 0; i < 12; ++i) r.look(i % 2 ? 3300.f : 700.f, 300.f * float(i), 0.6f + 0.5f * float(i % 5)), soft(60);  // jumps
        r.p.hold = true;
        r.look(2000, 900, 2);
        soft(40);
        // Few slots: still nothing missing.
        Rig f(60);
        f.p.soft = true;
        for (int i = 0; i < 80; ++i) {
            f.look(2000, 2000, 1, 1.0f);
            f.tiles.update(f.p, [](const GroundRect&) { return std::pair(0.0f, kTop); }, [](const GroundRect&) { return true; });
            CHECK(f.tiles.complete() && f.scan().first == 0);
        }
    }
    if (failed) std::printf("ground_tiles_test: %d checks failed\n", failed);
    else std::printf("ground_tiles_test: OK\n");
    return failed ? 1 : 0;
}
