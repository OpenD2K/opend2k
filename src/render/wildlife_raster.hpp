#pragma once
// Wildlife in Enhanced 2D (render/wildlife.hpp): a small software rasteriser that turns a posed animal mesh
// (render/wildlife_mesh.hpp) into a sprite of the 2D view every frame - an orthographic camera from the south at
// the original sprites' 45 degrees, a depth buffer, 2x2..4x4 supersampling (soft edges at a few pixels' size), the
// vertices lit like a pre-rendered sprite (sun + sky + a fill light from the viewer's side, a soft rim, highlights
// on glossy parts) and the animal's own soft shadow on the ground, cast along the frame's sun. What is under the
// ground (a burrowing animal) is cut off at the ground line. No SDL: plain pixels (the sheet tool uses it too).

#include "render/wildlife_mesh.hpp"

#include <cstdint>
#include <utility>
#include <vector>

namespace d2k::render {

struct WildView {
    float scale = 1;                        // output pixels per world px
    float elev = 0.78539816f;               // the camera's elevation over the horizon (radians)
    float sun[3] = {-0.45f, 0.75f, -0.48f};  // towards the sun (x east, y up, z south)
    float ambient = 0.62f, diffuse = 0.55f;  // the old light: flat sunlit ground = 1
    float fill = 0.20f;                     // the fill light from the viewer's side
    float rim = 0.20f;                      // sky light along the silhouette
    float spec = 1.0f;                      // highlights (the time of day's specular factor)
    float shadow = 0.42f;                   // the ground shadow's darkness (0 = none)
    float shadowBlur = 0.35f;               // its softness (world px)
    float shadowMax = 2.4f;                 // longest shadow per height (a low sun)
    bool clipGround = true;                 // cut what is below height 0
};

class WildRaster {
public:
    struct Sprite {
        int w = 0, h = 0;                     // pixels
        int ax = 0, ay = 0;                   // the pixel the mesh's origin (its ground point) falls into
        const std::uint8_t* rgba = nullptr;   // w * h * 4 bytes (R, G, B, A; straight alpha), valid until the next call
    };
    // The animal (with its ground shadow when view.shadow > 0) as a sprite. fracX / fracY: the sub-pixel position
    // of its ground point (0..1), so it moves smoothly although the sprite is placed on whole pixels. lift: world px
    // the whole mesh stands above the ground its shadow falls on (a flyer drawn without its shadow: irrelevant).
    // False when nothing would be drawn (or the sprite would exceed maxSide).
    bool body(const WildMesh& m, const WildView& view, float fracX, float fracY, Sprite& out, int maxSide = 1024);
    // Only the shadow, around the ground point the mesh's origin casts onto: each point is pushed along the sun by
    // its own height (round the mesh's origin - a flyer's centre -, so the caller places the sprite where the origin's
    // shadow falls). floorY: heights below it cast as if at it (0 for a ground animal: what is under the ground casts
    // nothing more; a large negative value for a flyer). blur in world px; view.elev = a quarter turn gives a map of
    // the ground seen from above (the 3D view's decals).
    bool shadow(const WildMesh& m, const WildView& view, float floorY, float fracX, float fracY, float darkness, float blur,
                Sprite& out, int maxSide = 1024);

    // The ground shadow's offset per world px of height (map px east, south), capped for a low sun.
    static void shadowSlope(const WildView& view, float& sx, float& sz);

private:
    struct PV {
        float x, y, d, h;  // sample-space position, depth towards the camera, height over the ground
        float r, g, b;
        float n[3], gloss;  // (the lit side's entry only: the highlights of glossy parts are found per pixel)
    };
    void shade(const WildMesh& m, const WildView& view);
    void fill(const WildMesh& m, int W, int H, bool clip);
    std::vector<PV> pv_;
    float half_[3] = {0, 1, 0}, sunDir_[3] = {0, 1, 0}, specK_ = 1;  // this sprite's half vector, sun, highlight strength
    std::vector<float> depth_;
    std::vector<std::uint8_t> col_;     // 3 bytes per sample
    std::vector<std::uint8_t> cover_;   // 1 = covered
    std::vector<float> sh_, shTmp_;     // the shadow's coverage (output resolution)
    std::vector<std::uint8_t> out_;
};

// Sprites kept between frames (Enhanced 2D: the animals; 3D: the flyers' shadow silhouettes): an animal that is small
// on screen does not need a new sprite every frame - an idle mouse 20 times a second, a flying bat 60. The users
// pick the refresh interval and clear the cache when the light or the zoom changes.
class WildSpriteCache {
public:
    struct Entry {
        std::uint32_t id = 0;   // Wildlife::Critter::seed
        int which = 0;          // 0 the animal, 1 its shadow
        double time = 0;        // the animals' clock when it was rasterised
        float scale = 0;        // WildView::scale it was made for
        float fx = 0, fy = 0;   // the sub-pixel position it was made for
        int w = 0, h = 0, ax = 0, ay = 0;
        std::vector<std::uint8_t> px;
        int unused = 0;         // frames since it was last asked for
        WildRaster::Sprite sprite() const { return {w, h, ax, ay, px.data()}; }
    };
    // The entry while it is fresh at `now` (asked for an interval of `every` seconds; 0 = every frame; a stopped
    // clock keeps everything), else nullptr.
    const Entry* fresh(std::uint32_t id, int which, double now, double every, float scale) {
        for (Entry& e : e_)
            if (e.id == id && e.which == which) {
                e.unused = 0;
                const double age = now - e.time;
                return e.scale == scale && e.w > 0 && (age == 0 || (age > 0 && age < every - 0.002)) ? &e : nullptr;
            }
        return nullptr;
    }
    const Entry& store(std::uint32_t id, int which, const WildRaster::Sprite& sp, double now, float scale, float fx, float fy) {
        Entry* e = nullptr;
        for (Entry& x : e_)
            if (x.id == id && x.which == which) e = &x;
        if (!e) {
            e_.emplace_back();
            e = &e_.back();
            e->id = id;
            e->which = which;
        }
        e->time = now;
        e->scale = scale;
        e->fx = fx, e->fy = fy;
        e->w = sp.w, e->h = sp.h, e->ax = sp.ax, e->ay = sp.ay;
        e->px.assign(sp.rgba, sp.rgba + std::size_t(sp.w) * std::size_t(sp.h) * 4);
        e->unused = 0;
        return *e;
    }
    // Once per frame: forgets the sprites nobody asked for in the last 90 frames (animals gone or out of view).
    void endFrame() {
        for (std::size_t i = 0; i < e_.size();) {
            if (++e_[i].unused > 90) {
                if (i + 1 != e_.size()) e_[i] = std::move(e_.back());
                e_.pop_back();
            } else {
                ++i;
            }
        }
    }
    void clear() { e_.clear(); }

private:
    std::vector<Entry> e_;
};

}  // namespace d2k::render
