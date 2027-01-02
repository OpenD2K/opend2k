#include "render/soft_shroud.hpp"

#include "game/world.hpp"
#include "render/fog_view.hpp"
#include "render/map_renderer.hpp"
#include "render/shroud_haze.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace d2k::render {

namespace {

// Reveal dissolve: snap everything during the first game ticks (the initial reveal: a skirmish
// reveals its units over the first 8 ticks) and after a jump of the game clock (a load).
constexpr std::uint32_t kStartTicks = 12, kJumpTicks = 200;

// Debug / comparison overrides: D2K_SHROUD_EDGE=<tiles> (the edge's width), D2K_SHROUD_SMOOTH=<px>,
// D2K_SHROUD_GAIN=<x> (the unit light's strength), D2K_SHROUD_CHAIN=0 (no chained linear fades).
ShroudField::Tuning tuning() {
    ShroudField::Tuning t;
    auto num = [](const char* name, float& v) {
        if (const char* e = std::getenv(name); e && *e) v = float(std::atof(e));
    };
    num("D2K_SHROUD_EDGE", t.edgeTiles);
    num("D2K_SHROUD_SMOOTH", t.smoothPx);
    num("D2K_SHROUD_GAIN", t.unitGain);
    num("D2K_SHROUD_TARGET", t.unitTarget);
    num("D2K_SHROUD_OUTER", t.unitOuter);
    if (const char* e = std::getenv("D2K_SHROUD_CHAIN"); e && e[0] == '0') t.chain = false;
    return t;
}

}  // namespace

SoftShroud::SoftShroud(SDL_Renderer* r) : r_(r) {}

SoftShroud::~SoftShroud() {
    if (tex_) SDL_DestroyTexture(tex_);
}

// The light sources (render/soft_shroud.hpp). Called inside the map draw, so the units stand
// at their drawn positions.
void SoftShroud::collectSources(const game::World& w) {
    sources_.clear();
    if (!lightOn_) return;
    const auto& sides = w.sides();
    const int me = w.viewSide() & 7;
    for (int s = 0; s < int(sides.size()); ++s) {
        if (w.diplomacy(s, me) != 0) continue;
        const auto& sd = sides[std::size_t(s)];
        const std::uint32_t base = std::uint32_t(std::size_t(s) * pool_);
        for (int i = sd.firstUnit; i != -1; i = sd.nextObject(i)) {
            const game::Unit& u = sd.units[std::size_t(i)];
            if ((u.flags & (game::unit_flags::kExcluded | game::unit_flags::kNotDrawn)) || w.unitTemplate(u).sightRadius == 0) continue;
            const float x = float(double(u.posX) / 65536.0), y = float(double(u.posY) / 65536.0);
            sources_.push_back({base + std::uint32_t(i), x, y, x, y});
        }
        if (s != me) continue;
        for (int i = sd.firstBuilding; i != -1; i = sd.nextObject(i)) {
            const game::Building& b = sd.buildings[std::size_t(i)];
            const auto& t = w.buildingTemplate(b);
            sources_.push_back({base + std::uint32_t(i), float(b.tileX * 32), float(b.tileY * 32), float(b.tileX * 32 + t.artWidth),
                                float(b.tileY * 32 + t.artHeight)});
        }
    }
}

void SoftShroud::sync(const game::World& w, bool sandstorm) {
    const int cw = w.width(), ch = w.height();
    const auto& sides = w.sides();
    std::size_t pool = 0;
    for (const auto& sd : sides) pool = std::max({pool, sd.units.size(), sd.buildings.size()});
    bool snap = false;
    if (&w != world_ || cw != cw_ || ch != ch_ || pool != pool_ || !tex_) {
        world_ = &w;
        cw_ = cw;
        ch_ = ch;
        pool_ = pool;
        if (tex_) SDL_DestroyTexture(tex_);
        tex_ = nullptr;
        if (cw <= 0 || ch <= 0) return;
        const char* e = std::getenv("D2K_SHROUD_UNIT_LIGHT");
        lightOn_ = !(e && e[0] == '0');
        field_.reset(cw, ch, pool * sides.size(), tuning());
        tex_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, field_.width(), field_.height());
        if (!tex_) return;
        SDL_SetTextureBlendMode(tex_, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(tex_, SDL_SCALEMODE_LINEAR);
        bytes_.assign(std::size_t(cw) * std::size_t(ch), 0);
        pendingDt_ = 0;
        lastTicks_ = w.gameTicks();
        snap = true;
    }
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) bytes_[std::size_t(y) * std::size_t(cw) + std::size_t(x)] = w.cell(x, y).shroud;
    collectSources(w);
    // Snap big or unnatural changes (see kStartTicks / kJumpTicks; ShroudField::kSnapCells).
    const std::uint32_t ticks = w.gameTicks();
    const bool fresh = snap;
    snap = snap || ticks < kStartTicks || ticks < lastTicks_ || ticks - lastTicks_ > kJumpTicks;
    lastTicks_ = ticks;
    const float dt = pendingDt_;
    pendingDt_ = 0;
    field_.update(bytes_.data(), sources_, dt, fade_, snap);
    const int tw = field_.width();
    const std::uint32_t* px = field_.pixels().data();
    // Fog of war: the sight mask over the field (render/fog_view.hpp).
    std::vector<ShroudField::Rect> dirty = field_.dirty();
    const game::FogOfWar* fog = currentFog();
    if (fog && (fog->width() != cw || fog->height() != ch)) fog = nullptr;
    if (fog || fogOn_) {
        if (fog) {
            const bool fogSnap = !fogOn_ || snap || !fade_;
            if (fogShown_.size() != std::size_t(cw) * std::size_t(ch)) fogShown_.assign(std::size_t(cw) * std::size_t(ch), 0.0f);
            const std::vector<std::uint8_t>& cells = fog->fogCells();
            const float step = fogSnap ? 2.0f : dt / kFogFadeSeconds;
            int cx0 = cw, cy0 = ch, cx1 = -1, cy1 = -1;
            for (int y = 0; y < ch; ++y)
                for (int x = 0; x < cw; ++x) {
                    const std::size_t i = std::size_t(y) * std::size_t(cw) + std::size_t(x);
                    const float target = cells[i] ? 1.0f : 0.0f, was = fogShown_[i];
                    const float now = was < target ? std::min(target, was + step) : std::max(target, was - step);
                    if (now == was) continue;
                    fogShown_[i] = now;
                    cx0 = std::min(cx0, x), cy0 = std::min(cy0, y), cx1 = std::max(cx1, x), cy1 = std::max(cy1, y);
                }
            if (!fogOn_ || sandstorm != sandstorm_) {  // First frame or switching between separate and combined masks.
                sandstorm_ = sandstorm;
                fogOn_ = true;
                dirty.assign(1, ShroudField::Rect{0, 0, tw, field_.height()});
            } else if (cx1 >= 0) {  // (a cell's fog reaches a cell into its neighbours: the bilinear blend)
                const int k = kTexelsPerCell;
                dirty.push_back({std::max(0, (cx0 - 1) * k), std::max(0, (cy0 - 1) * k), std::min(tw, (cx1 + 2) * k),
                                 std::min(field_.height(), (cy1 + 2) * k)});
            }
        } else {  // the fog went off: the field alone again, everywhere
            fogOn_ = false;
            fogShown_.clear();
            out_.clear();
            dirty.assign(1, ShroudField::Rect{0, 0, tw, field_.height()});
        }
        if (fogOn_) {
            composeFog(px, dirty);
            px = out_.data();
        }
    }
    if (fresh || !dirty.empty()) stormStale_ = litStale_ = true;
    if (fresh) {  // a new texture: everything
        SDL_UpdateTexture(tex_, nullptr, px, tw * 4);
    } else {
        for (const ShroudField::Rect& d : dirty) {
            if (d.x1 <= d.x0 || d.y1 <= d.y0) continue;
            const SDL_Rect rect{d.x0, d.y0, d.x1 - d.x0, d.y1 - d.y0};
            SDL_UpdateTexture(tex_, &rect, px + std::size_t(d.y0) * std::size_t(tw) + std::size_t(d.x0), tw * 4);
        }
    }
    // D2K_SHROUD_DUMP=<file.pgm>: the mask (255 = black) as it is now, rewritten every 60 frames.
    if (static const char* dump = std::getenv("D2K_SHROUD_DUMP"); dump && *dump) {
        static int frame = 0;
        if (frame++ % 60 == 59)
            if (std::FILE* f = std::fopen(dump, "wb")) {
                std::fprintf(f, "P5\n%d %d\n255\n", tw, field_.height());
                for (std::size_t i = 0; i < field_.pixels().size(); ++i) std::fputc(int(px[i] >> 24), f);
                std::fclose(f);
            }
    }
}

// Fade bilinearly between sight samples. For black, combine the two darknesses.
// The storm needs a separate channel so a remembered dune never raises a billow.
void SoftShroud::composeFog(const std::uint32_t* field, std::vector<ShroudField::Rect>& dirty) {
    const int tw = field_.width(), th = field_.height(), k = kTexelsPerCell;
    if (out_.size() != std::size_t(tw) * std::size_t(th)) {
        out_.assign(std::size_t(tw) * std::size_t(th), 0);
        dirty.assign(1, ShroudField::Rect{0, 0, tw, th});
    }
    auto grey = [&](int cx, int cy) {
        cx = std::clamp(cx, 0, cw_ - 1);
        cy = std::clamp(cy, 0, ch_ - 1);
        return fogShown_[std::size_t(cy) * std::size_t(cw_) + std::size_t(cx)];
    };
    for (const ShroudField::Rect& d : dirty)
        for (int ty = std::max(0, d.y0); ty < std::min(th, d.y1); ++ty) {
            const float v = (float(ty) + 0.5f) / float(k) - 0.5f;
            const int cy = int(std::floor(v));
            const float fy = v - float(cy);
            for (int tx = std::max(0, d.x0); tx < std::min(tw, d.x1); ++tx) {
                const float u = (float(tx) + 0.5f) / float(k) - 0.5f;
                const int cx = int(std::floor(u));
                const float fx = u - float(cx);
                const float g = (grey(cx, cy) * (1 - fx) + grey(cx + 1, cy) * fx) * (1 - fy) +
                                (grey(cx, cy + 1) * (1 - fx) + grey(cx + 1, cy + 1) * fx) * fy;
                const std::size_t i = std::size_t(ty) * std::size_t(tw) + std::size_t(tx);
                out_[i] = fogTexel(field[i], g, sandstorm_);
            }
        }
}

bool SoftShroud::anyDark(float x0, float y0, float x1, float y1) const {
    const int tw = cw_ * kTexelsPerCell, th = ch_ * kTexelsPerCell;
    const auto& px = fogOn_ ? out_ : field_.pixels();
    if (!tex_ || tw <= 0 || th <= 0 || px.size() != std::size_t(tw) * std::size_t(th)) return true;
    // (one texel more on every side: the mask is stretched with linear filtering)
    const float k = 1.0f / ShroudField::kTexelPx;
    const int i0 = std::max(0, int(std::floor(x0 * k)) - 1), i1 = std::min(tw - 1, int(std::floor(x1 * k)) + 1);
    const int j0 = std::max(0, int(std::floor(y0 * k)) - 1), j1 = std::min(th - 1, int(std::floor(y1 * k)) + 1);
    for (int j = j0; j <= j1; ++j) {
        const std::uint32_t* row = px.data() + std::size_t(j) * std::size_t(tw);
        for (int i = i0; i <= i1; ++i)
            if (row[i]) return true;  // Alpha (unexplored) or red (last seen).
    }
    return false;
}

bool SoftShroud::anyLit(float x0, float y0, float x1, float y1) const {
    const int tw = cw_ * kTexelsPerCell, th = ch_ * kTexelsPerCell;
    const auto& px = fogOn_ ? out_ : field_.pixels();
    if (!tex_ || tw <= 0 || th <= 0 || px.size() != std::size_t(tw) * std::size_t(th)) return true;
    const float k = 1.0f / ShroudField::kTexelPx;
    const int i0 = std::max(0, int(std::floor(x0 * k)) - 1), i1 = std::min(tw - 1, int(std::floor(x1 * k)) + 1);
    const int j0 = std::max(0, int(std::floor(y0 * k)) - 1), j1 = std::min(th - 1, int(std::floor(y1 * k)) + 1);
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i)
            if ((px[std::size_t(j) * std::size_t(tw) + std::size_t(i)] >> 24) < 255) return true;
    return false;
}

SoftShroud::Covered SoftShroud::covered(const game::World& w, const Camera& cam, bool sandstorm, bool beyond) {
    sync(w, sandstorm);
    const auto& px = fogOn_ ? out_ : field_.pixels();
    const int tw = field_.width(), th = field_.height();
    if (!tex_ || tw <= 0 || th <= 0 || px.size() != std::size_t(tw) * std::size_t(th)) return {};
    if (litStale_) {
        lit_.build(tw, th, [&](int x, int y) { return (px[std::size_t(y) * std::size_t(tw) + std::size_t(x)] >> 24) < 255; });
        litStale_ = false;
    }
    const double z = cam.zoom, ox = std::round(cam.x * z), oy = std::round(cam.y * z);  // (as draw)
    const double kx = cw_ * 32 / std::round(cw_ * 32 * z) / ShroudField::kTexelPx, ky = ch_ * 32 / std::round(ch_ * 32 * z) / ShroudField::kTexelPx;
    return [this, ox, oy, kx, ky, beyond, tw, th](int x0, int y0, int x1, int y1) {
        const double u0 = (x0 + ox) * kx, v0 = (y0 + oy) * ky, u1 = (x1 + ox) * kx, v1 = (y1 + oy) * ky;
        if (beyond && (u1 <= 0 || v1 <= 0 || u0 >= tw || v0 >= th)) return true;
        if (!beyond && (u0 < 0 || v0 < 0 || u1 > tw || v1 > th)) return false;
        // (one texel more on every side: the mask is stretched with linear filtering)
        return !lit_.any(int(std::floor(u0)) - 1, int(std::floor(v0)) - 1, int(std::floor(u1)) + 1, int(std::floor(v1)) + 1);
    };
}

bool SoftShroud::draw(const game::World& w, const Camera& cam, int viewW, int viewH, ShroudHaze2D* haze, const HazeLook* look) {
    sync(w, haze && look);
    if (!tex_) return false;
    // The same origin snapping as the terrain (MapRenderer::drawTerrain), so the mask cannot
    // drift against the tiles at any zoom or fractional camera position.
    const double z = cam.zoom;
    const double ox = std::round(cam.x * z), oy = std::round(cam.y * z);
    const SDL_FRect dst{float(-ox), float(-oy), float(std::round(cw_ * 32 * z)), float(std::round(ch_ * 32 * z))};
    if (haze && look) {
        const SDL_FRect view{0, 0, float(viewW), float(viewH)};
        auto frame = *look;
        if (fogOn_) {
            if (haze->shaderPath()) frame.map[3] = 1;
            else if (!haze->drawExplored(out_, field_.width(), field_.height(), dst, view, frame))
                sync(w, false);  // no space for the dust layer, use the combined mask
        }
        const std::vector<BlockRect>* blocks = nullptr;
        static const bool whole = std::getenv("D2K_STORM_WHOLE_VIEW") != nullptr;  // check: every pixel, as before
        if (!whole && frame.map[2] > 0.5f && haze->shaderPath()) {
            if (stormStale_) {
                const std::uint32_t* px = fogOn_ ? out_.data() : field_.pixels().data();
                const int tw = field_.width();
                storm_.build(tw, field_.height(), [&](int x, int y) { return px[std::size_t(y) * std::size_t(tw) + std::size_t(x)] != 0; });
                dark_.build(tw, field_.height(), [&](int x, int y) { return (px[std::size_t(y) * std::size_t(tw) + std::size_t(x)] >> 24) != 0; });
                stormStale_ = false;
            }
            static const bool wide = std::getenv("D2K_STORM_WIDE_BLOCKS") != nullptr;  // check: without the closer test
            const float sx = frame.map[0] / dst.w, sy = frame.map[1] / dst.h;  // map px per screen px (as the shader's uv)
            blocksWanted(viewW, viewH, blocks_, [&](int x0, int y0, int x1, int y1) {
                const float mx0 = (float(x0) - dst.x) * sx, my0 = (float(y0) - dst.y) * sy;
                const float mx1 = (float(x1) - dst.x) * sx, my1 = (float(y1) - dst.y) * sy;
                // (the wide test first: most of what it leaves out needs no closer look)
                if (!stormReaches(storm_, ShroudField::kTexelPx, frame.map[0], frame.map[1], frame.wind[0], frame.wind[1], mx0, my0, mx1, my1))
                    return false;
                return wide || stormReaches(storm_, dark_, ShroudHaze2D::warpRange(frame, mx0, my0, mx1, my1), ShroudField::kTexelPx,
                                            frame.map[0], frame.map[1], frame.wind[0], frame.wind[1], mx0, my0, mx1, my1);
            });
            blocks = &blocks_;
        }
        Covered deep;
        if (blocks) deep = covered(w, cam, true, true);
        if (haze->draw(tex_, dst, view, frame, blocks, deep)) return true;
        // A backend without either storm path still needs black shroud.
        if (fogOn_ && sandstorm_) SDL_SetTextureColorMod(tex_, 0, 0, 0);
    }
    SDL_RenderTexture(r_, tex_, nullptr, &dst);
    if (fogOn_ && sandstorm_) SDL_SetTextureColorMod(tex_, 255, 255, 255);
    return false;
}

}  // namespace d2k::render
