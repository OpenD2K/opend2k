// Wildlife in Enhanced 2D (render/wildlife.hpp WildlifeSprites): every visible animal's posed mesh is rasterised into
// a sprite of the view (render/wildlife_raster.hpp: the original sprites' 45 degree camera, supersampled, softly lit
// by the frame's sun, with its own ground shadow), the sprites of a frame packed into one streaming texture and
// drawn with the map's screen mapping. Small sprites are kept for a few frames (WildSpriteCache). The burrows and hop prints, the flyers' shadows and the ground animals go
// under the objects (pass 0), hawks and bats over them (pass 1); the time of day's grade, drawn by MapRenderer
// afterwards, lights them like the rest of the battlefield. Sand grains and dust puffs are small soft discs.

#include "render/frame_probe.hpp"
#include "render/map_renderer.hpp"
#include "render/wildlife.hpp"
#include "render/wildlife_raster.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace d2k::render {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr int kAtlas = 1024;
constexpr float kCos45 = 0.70710678f;

struct Batch {
    std::vector<SDL_Vertex> v;
    // A filled ellipse (n segments) with a soft rim: the centre colour fading to nothing.
    void ellipse(float cx, float cy, float rx, float ry, float ang, SDL_FColor c, int n = 10, float core = 0.0f) {
        const float ca = std::cos(ang), sa = std::sin(ang);
        SDL_FColor rim = c;
        rim.a = 0;
        for (int i = 0; i < n; ++i) {
            const float a0 = 2 * kPi * float(i) / float(n), a1 = 2 * kPi * float(i + 1) / float(n);
            const float ex0 = std::cos(a0) * rx, ey0 = std::sin(a0) * ry, ex1 = std::cos(a1) * rx, ey1 = std::sin(a1) * ry;
            auto at = [&](float ex, float ey, float k) { return SDL_FPoint{cx + (ex * ca - ey * sa) * k, cy + (ex * sa + ey * ca) * k}; };
            if (core > 0) {  // a flat core, then the fade
                v.push_back({{cx, cy}, c, {0, 0}});
                v.push_back({at(ex0, ey0, core), c, {0, 0}});
                v.push_back({at(ex1, ey1, core), c, {0, 0}});
                v.push_back({at(ex0, ey0, core), c, {0, 0}});
                v.push_back({at(ex0, ey0, 1), rim, {0, 0}});
                v.push_back({at(ex1, ey1, 1), rim, {0, 0}});
                v.push_back({at(ex0, ey0, core), c, {0, 0}});
                v.push_back({at(ex1, ey1, 1), rim, {0, 0}});
                v.push_back({at(ex1, ey1, core), c, {0, 0}});
            } else {
                v.push_back({{cx, cy}, c, {0, 0}});
                v.push_back({at(ex0, ey0, 1), rim, {0, 0}});
                v.push_back({at(ex1, ey1, 1), rim, {0, 0}});
            }
        }
    }
    void flush(SDL_Renderer* r) {
        if (!v.empty()) SDL_RenderGeometry(r, nullptr, v.data(), int(v.size()), nullptr, 0);
        v.clear();
    }
};

}  // namespace

struct WildlifeSprites::Impl {
    SDL_Renderer* r = nullptr;
    SDL_Texture* atlas = nullptr;
    std::vector<std::uint8_t> px;  // the atlas's pixels (RGBA), rebuilt every frame
    WildRaster raster;
    WildMesh mesh;
    WildSpriteCache cache;
    float lastZoom = 0, lastSpec = 0, lastSun[3] = {0, 0, 0};
    struct Quad {
        int ax, ay, w, h;   // in the atlas
        float sx, sy;       // on the screen (top-left)
        float alpha;
    };
    std::vector<Quad> ground, shadows, air;
    int penX = 0, penY = 0, rowH = 0;
    std::vector<SDL_Vertex> geo;
    // Each animal's sprite (seed, which) keeps its place in the atlas across frames: its pixels are copied - and that
    // rectangle uploaded - only when the sprite was made anew (WildSpriteCache holds most for a few frames). A slot
    // holds the last sprite stored for its key. A full atlas starts over (every slot free, the frame packed again).
    struct Slot {
        int x, y, w, h;  // the reserved rectangle (a newer, not bigger sprite reuses it)
    };
    std::unordered_map<std::uint64_t, Slot> slots;
    int dirtyX0 = kAtlas, dirtyY0 = kAtlas, dirtyX1 = 0, dirtyY1 = 0;
    void resetSlots() {
        slots.clear();
        penX = penY = rowH = 0;
    }

    // The sprite into its slot (a shelf packer for new slots): copied when `fresh` is false (made this frame) or the
    // slot is new / too small; false when the atlas is full.
    bool pack(std::uint64_t key, const WildRaster::Sprite& s, bool fresh, Quad& q) {
        if (s.w + 1 > kAtlas || s.h + 1 > kAtlas) return false;
        auto it = slots.find(key);
        const bool fits = it != slots.end() && s.w <= it->second.w && s.h <= it->second.h;
        if (!fits) {
            if (penX + s.w + 1 > kAtlas) penX = 0, penY += rowH + 1, rowH = 0;
            if (penY + s.h + 1 > kAtlas) return false;
            it = slots.insert_or_assign(key, Slot{penX, penY, s.w, s.h}).first;
            penX += s.w + 1;
            rowH = std::max(rowH, s.h);
        }
        const Slot& sl = it->second;
        q.ax = sl.x, q.ay = sl.y, q.w = s.w, q.h = s.h;
        if (!fresh || !fits) {
            for (int y = 0; y < s.h; ++y)
                std::memcpy(&px[(std::size_t(sl.y + y) * kAtlas + std::size_t(sl.x)) * 4], s.rgba + std::size_t(y) * s.w * 4, std::size_t(s.w) * 4);
            dirtyX0 = std::min(dirtyX0, sl.x), dirtyY0 = std::min(dirtyY0, sl.y);
            dirtyX1 = std::max(dirtyX1, sl.x + s.w), dirtyY1 = std::max(dirtyY1, sl.y + s.h);
        }
        return true;
    }
    void drawQuads(const std::vector<Quad>& qs) {
        if (qs.empty() || !atlas) return;
        geo.clear();
        const float inv = 1.0f / float(kAtlas);
        for (const Quad& q : qs) {
            const SDL_FColor c{1, 1, 1, q.alpha};
            const float x0 = q.sx, y0 = q.sy, x1 = q.sx + float(q.w), y1 = q.sy + float(q.h);
            const float u0 = float(q.ax) * inv, v0 = float(q.ay) * inv, u1 = float(q.ax + q.w) * inv, v1 = float(q.ay + q.h) * inv;
            geo.push_back({{x0, y0}, c, {u0, v0}});
            geo.push_back({{x1, y0}, c, {u1, v0}});
            geo.push_back({{x1, y1}, c, {u1, v1}});
            geo.push_back({{x0, y0}, c, {u0, v0}});
            geo.push_back({{x1, y1}, c, {u1, v1}});
            geo.push_back({{x0, y1}, c, {u0, v1}});
        }
        SDL_RenderGeometry(r, atlas, geo.data(), int(geo.size()), nullptr, 0);
    }
};

WildlifeSprites::WildlifeSprites(SDL_Renderer* r) : d_(std::make_unique<Impl>()) { d_->r = r; }

WildlifeSprites::~WildlifeSprites() {
    if (d_->atlas) SDL_DestroyTexture(d_->atlas);
}

void WildlifeSprites::draw(const Wildlife& wl, const game::World& w, const Camera& cam, int viewW, int viewH, int pass,
                           const float sunIn[3], float spec) {
    Impl& d = *d_;
    SDL_Renderer* r = d.r;
    if (pass == 1) {  // the flyers, rasterised with the rest in pass 0
        d.drawQuads(d.air);
        return;
    }
    d.ground.clear();
    d.shadows.clear();
    d.air.clear();
    if (wl.critters().empty() && wl.grains().empty() && wl.marks().empty()) return;
    const float z = cam.zoom, ox = std::round(cam.x * z), oy = std::round(cam.y * z);
    auto sx = [&](float wx) { return wx * z - ox; };
    auto sy = [&](float wy) { return wy * z - oy; };
    SDL_BlendMode prev;
    SDL_GetRenderDrawBlendMode(r, &prev);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    Batch b;
    const float margin = 64;
    auto onScreen = [&](float px, float py, float reach) {
        return px > -margin - reach && py > -margin - reach && px < float(viewW) + margin + reach && py < float(viewH) + margin + reach;
    };

    // Marks on the ground: burrows (a dark mouth, the fan of sand thrown out behind it), hop prints.
    for (const auto& m : wl.marks()) {
        if (!wl.groundVisible(w, m.x, m.y, true) || !onScreen(sx(m.x), sy(m.y), 0)) continue;
        const float t = m.age / m.life, fade = (1.0f - t * t * t) * std::min(1.0f, m.age * (m.kind == 0 ? 1.1f : 4.0f));
        const float ch = std::cos(m.heading), sh = std::sin(m.heading);
        if (m.kind == 0) {
            const float fx = m.x - ch * 1.9f * m.size, fy = m.y - sh * 1.9f * m.size;
            b.ellipse(sx(fx), sy(fy), 2.1f * m.size * z, 1.2f * m.size * z, m.heading, {0.95f, 0.83f, 0.60f, 0.32f * fade}, 12);
            b.ellipse(sx(m.x), sy(m.y), 0.95f * m.size * z, 0.62f * m.size * z, 0, {0.13f, 0.09f, 0.06f, 0.62f * fade}, 12, 0.45f);
        } else if (z >= 2.5f) {
            for (float sg : {-1.0f, 1.0f}) {
                const float px = m.x - sh * sg * 0.62f * m.size, py = m.y + ch * sg * 0.62f * m.size;
                b.ellipse(sx(px), sy(py), 0.62f * m.size * z, 0.26f * m.size * z, m.heading, {0.20f, 0.13f, 0.07f, 0.26f * fade}, 6);
            }
        }
    }
    b.flush(r);

    // The animals: pose, rasterise, pack.
    if (!d.atlas) {
        d.atlas = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, kAtlas, kAtlas);
        if (d.atlas) {
            SDL_SetTextureBlendMode(d.atlas, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(d.atlas, SDL_SCALEMODE_NEAREST);
        }
        d.px.assign(std::size_t(kAtlas) * kAtlas * 4, 0);
        d.resetSlots();
    }
    d.dirtyX0 = d.dirtyY0 = kAtlas, d.dirtyX1 = d.dirtyY1 = 0;
    WildView view;
    view.scale = z;
    for (int i = 0; i < 3; ++i) view.sun[i] = sunIn[i];
    view.spec = spec;
    float shx = 0, shz = 0;
    WildRaster::shadowSlope(view, shx, shz);
    // Fewer segments while the animals are a few pixels across.
    const float detail = std::clamp(0.14f + z * 0.11f, 0.3f, 1.0f);
    // A new sprite every frame only in close views; smaller ones are kept for a few frames (WildSpriteCache): a
    // hopping or running animal gets 60 a second, a bat 40, a soaring hawk 20, a sitting animal 12. Sprites made for
    // another zoom or another light are no use.
    const double now = wl.clock();
    // (the light moves all the time with Time of day: Cycle - only a real change counts, about a degree of the sun;
    // running animals get new sprites often enough anyway, this is for a paused battle)
    const float sunDot = sunIn[0] * d.lastSun[0] + sunIn[1] * d.lastSun[1] + sunIn[2] * d.lastSun[2];
    if (z != d.lastZoom || std::abs(spec - d.lastSpec) > 0.03f || sunDot < 0.99985f) {
        d.cache.clear();
        d.resetSlots();
        d.lastZoom = z;
        d.lastSpec = spec;
        for (int i = 0; i < 3; ++i) d.lastSun[i] = sunIn[i];
    }
    auto every = [&](const Wildlife::Critter& c) -> double {
        if (z > 5.0f) return 0.0;
        using S = Wildlife::State;
        if (c.kind == Wildlife::Kind::Hawk) return c.beats > 0 ? 1.0 / 40 : 1.0 / 20;
        if (c.kind == Wildlife::Kind::Bat) return 1.0 / 40;
        const bool busy = c.hop != Wildlife::Hop::None || c.state == S::Flee || c.state == S::Burrow || c.state == S::Emerge ||
                          (c.kind == Wildlife::Kind::Scorpion && c.state == S::Move);
        return busy ? 1.0 / 60 : 1.0 / 12;
    };
    const Wildlife::Critter* posed = nullptr;
    auto mesh = [&](const Wildlife::Critter& c) -> const WildMesh& {
        if (posed != &c) {
            d.mesh.clear();
            Wildlife::pose(c, d.mesh, detail);
            posed = &c;
        }
        return d.mesh;
    };
    // The sprite `which` of an animal at screen point (px, py) into `out`: the kept one while it is fresh, else
    // made now by raster(fx, fy, sprite).
    bool atlasFull = false;
    auto place = [&](const Wildlife::Critter& c, int which, float px, float py, std::vector<Impl::Quad>& out, auto&& raster) {
        WildRaster::Sprite sp;
        float fx = 0, fy = 0;
        bool fresh = false;
        // (a shadow is a soft shape: half as often)
        if (const WildSpriteCache::Entry* e = d.cache.fresh(c.seed, which, now, every(c) * (which == 1 ? 2.0 : 1.0), z)) {
            sp = e->sprite();
            fx = e->fx, fy = e->fy;
            fresh = true;
        } else {
            fx = px - std::floor(px), fy = py - std::floor(py);
            if (!raster(fx, fy, sp)) return;
            sp = d.cache.store(c.seed, which, sp, now, z, fx, fy).sprite();
        }
        Impl::Quad q;
        if (!d.pack((std::uint64_t(c.seed) << 1) | std::uint64_t(which), sp, fresh, q)) {
            atlasFull = true;
            return;
        }
        q.sx = std::round(px - fx) - float(sp.ax);
        q.sy = std::round(py - fy) - float(sp.ay);
        q.alpha = c.alpha;
        out.push_back(q);
    };
    // (once more after a full atlas: every slot free, everything copied again)
    for (int pass = 0; pass < 2; ++pass) {
    if (pass == 1) {
        if (!atlasFull) break;
        atlasFull = false;
        d.resetSlots();
        d.ground.clear(), d.shadows.clear(), d.air.clear();
    }
    for (const auto& c : wl.critters()) {
        if (!wl.visible(w, c) || !d.atlas) continue;
        const bool fly = Wildlife::flyer(c.kind);
        const float reach = Wildlife::reach(c) * z;
        if (fly) {
            // (2D draws a flyer up the screen by its height, as the game's own)
            const float bx = sx(c.x), by = sy(c.y - c.z);
            const float gx = c.x + shx * c.z, gy = c.y + shz * c.z;
            if (onScreen(sx(gx), sy(gy), reach) && wl.groundVisible(w, gx, gy, false)) {
                const bool hawk = c.kind == Wildlife::Kind::Hawk;
                if (!hawk && z <= 5.0f) {
                    // A bat's shadow in a wide view is a smudge of a few pixels: a soft ellipse across its wings.
                    const float k = Wildlife::scale(c) * z * (1.0f - c.sink);
                    b.ellipse(sx(gx), sy(gy), 1.1f * k, 2.9f * k * std::max(0.35f, std::cos(c.bank)), c.heading, {0, 0, 0, 0.2f * c.alpha}, 8);
                } else {
                    place(c, 1, sx(gx), sy(gy), d.shadows, [&](float fx, float fy, WildRaster::Sprite& sp) {
                        return d.raster.shadow(mesh(c), view, -1e9f, fx, fy, hawk ? 0.27f : 0.24f, hawk ? 0.8f : 0.45f, sp, kAtlas - 2);
                    });
                }
            }
            if (onScreen(bx, by, reach))
                place(c, 0, bx, by, d.air, [&](float fx, float fy, WildRaster::Sprite& sp) {
                    WildView v2 = view;
                    v2.shadow = 0;
                    v2.clipGround = false;
                    return d.raster.body(mesh(c), v2, fx, fy, sp, kAtlas - 2);
                });
        } else {
            const float px = sx(c.x), py = sy(c.y);
            if (!onScreen(px, py, reach)) continue;
            place(c, 0, px, py, d.ground,
                  [&](float fx, float fy, WildRaster::Sprite& sp) { return d.raster.body(mesh(c), view, fx, fy, sp, kAtlas - 2); });
        }
    }
    }  // (the passes)
    d.cache.endFrame();
    if (d.atlas && d.dirtyX1 > d.dirtyX0 && d.dirtyY1 > d.dirtyY0) {
        FrameProbe::Scope ps("wildUpload");
        // (only what changed: nothing when no animal is in view or every sprite is a kept one)
        const SDL_Rect rc{d.dirtyX0, d.dirtyY0, d.dirtyX1 - d.dirtyX0, d.dirtyY1 - d.dirtyY0};
        if (!SDL_UpdateTexture(d.atlas, &rc, &d.px[(std::size_t(rc.y) * kAtlas + std::size_t(rc.x)) * 4], kAtlas * 4)) {
            static unsigned wfail = 0;
            if (++wfail <= 30 || wfail % 200 == 0) SDL_Log("Texture upload failed: wildlife atlas %dx%d at %d,%d: %s", rc.w, rc.h, rc.x, rc.y, SDL_GetError());
        }
    }
    b.flush(r);  // (the bats' soft shadows: under the animals)
    d.drawQuads(d.shadows);
    d.drawQuads(d.ground);

    // Sand in the air: thrown grains (small pale specks with height), soft dust puffs.
    for (const auto& g : wl.grains()) {
        if (!wl.groundVisible(w, g.x, g.y, true)) continue;
        const float px = sx(g.x), py = sy(g.y) - g.z * kCos45 * z;
        if (!onScreen(px, py, 0)) continue;
        const float t = g.age / g.life;
        if (g.puff) {
            const float a = (1 - t) * (1 - t) * 0.4f, rr = g.size * (0.7f + 1.5f * t) * z;
            const SDL_FColor col = g.rock ? SDL_FColor{0.62f, 0.56f, 0.50f, a} : SDL_FColor{0.93f, 0.81f, 0.60f, a};
            b.ellipse(px, py, rr, rr * 0.8f, 0, col, 10);
        } else {
            const float a = (1.0f - t * t) * std::min(1.0f, 0.35f + g.size * z * 0.35f), rr = std::max(0.8f, g.size * z * 1.3f);
            const SDL_FColor col = g.rock ? SDL_FColor{0.55f * g.tone, 0.48f * g.tone, 0.42f * g.tone, a}
                                          : SDL_FColor{0.98f * g.tone, 0.86f * g.tone, 0.64f * g.tone, a};
            b.ellipse(px, py, rr, rr, 0, col, 6, 0.4f);
        }
    }
    b.flush(r);
    SDL_SetRenderDrawBlendMode(r, prev);
}

}  // namespace d2k::render
