#include "render/wind_layer.hpp"

#include "game/world.hpp"
#include "render/map_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace d2k::render {

namespace {

// The one wind (render3d CinematicFx::kWindX / kWindZ; 2D y = 3D z, south): east-north-east.
constexpr float kWindX = 13.0f, kWindY = -6.0f;
// Dust haze (docs/3d-mode.md "Dust haze"): veils drift at 15 world px per effect second; the texture spans
// kHazeA px along the wind and kHazeB across it, then repeats.
constexpr float kHazeSpeed = 15.0f;
constexpr int kHazeW = 512, kHazeH = 256;
constexpr double kHazeA = 4096.0, kHazeB = 1024.0;
// Sand drift (docs/3d-mode.md "Sand drift"): ribbon texture = 512 px along x 256 across (low layer at 1x, the
// high layer at 2x), grain texture = 256 x 256 px.
constexpr int kTex = 256;
constexpr double kRibA = 512.0, kRibB = 256.0, kGrainA = 256.0, kGrainB = 256.0;

std::uint32_t mix32(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
float hash2(int x, int y, std::uint32_t seed) {
    return float(mix32(std::uint32_t(x) * 0x8da6b343U ^ std::uint32_t(y) * 0xd8163841U ^ seed) & 0xFFFFFF) / float(0xFFFFFF);
}
float smooth01(float f) { return f * f * (3.0f - 2.0f * f); }
float smoothstep(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
// Value noise 0..1; the lattice repeats every px x py cells (0 = no repeat).
float vnoise(double x, double y, int px, int py, std::uint32_t seed) {
    const double fx0 = std::floor(x), fy0 = std::floor(y);
    const float fx = smooth01(float(x - fx0)), fy = smooth01(float(y - fy0));
    long long ix = (long long)fx0, iy = (long long)fy0;
    auto wrap = [](long long v, int p) { return p > 0 ? int(((v % p) + p) % p) : int(v); };
    const int x0 = wrap(ix, px), x1 = wrap(ix + 1, px), y0 = wrap(iy, py), y1 = wrap(iy + 1, py);
    const float a = hash2(x0, y0, seed), b = hash2(x1, y0, seed), c = hash2(x0, y1, seed), d = hash2(x1, y1, seed);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

SDL_Texture* makeTexture(SDL_Renderer* r, int w, int h, const std::vector<std::uint32_t>& px, SDL_BlendMode blend) {
    SDL_Texture* t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!t) return nullptr;
    SDL_UpdateTexture(t, nullptr, px.data(), w * 4);
    SDL_SetTextureBlendMode(t, blend);
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    return t;
}
std::uint32_t rgba(float r, float g, float b, float a) {
    auto c = [](float v) { return std::uint32_t(std::clamp(std::lround(v * 255.0f), 0L, 255L)); };
    return c(r) | c(g) << 8 | c(b) << 16 | c(a) << 24;  // ABGR8888 = bytes R, G, B, A
}

// Open sand for the drift (0..1): sand / dunes, spice thinning it out, never concrete, buildings or walls.
float openSand(const game::World& w, int cx, int cy) {
    if (cx < 0 || cy < 0 || cx >= w.width() || cy >= w.height()) return 0.0f;
    const std::uint32_t f = w.cell(cx, cy).flags;
    namespace cf = game::cell_flags;
    if (!(f & cf::kSand) || (f & (cf::kConcrete | cf::kBuilding | cf::kWall))) return 0.0f;
    const int spice = int((f & cf::kSpiceMask) >> cf::kSpiceShift);
    return std::max(0.0f, 1.0f - float(spice) / 3.0f);
}

int driftMode() {  // D2K_SAND_DRIFT_MODE=ribbons|ground|both (as 3D; default both): bit 1 ribbons, 2 ground
    const char* e = std::getenv("D2K_SAND_DRIFT_MODE");
    const std::string m = e ? e : "both";
    return m == "ribbons" ? 1 : m == "ground" ? 2 : 3;
}

}  // namespace

WindLayer::WindLayer(SDL_Renderer* r) : r_(r) {}

WindLayer::~WindLayer() {
    for (SDL_Texture* t : {haze_, hazeLeft_, ribbon_, grain_})
        if (t) SDL_DestroyTexture(t);
}

bool WindLayer::makeTextures() {
    if (haze_ || failed_) return !failed_;
    std::vector<std::uint32_t> px;
    // Dust haze (the 3D dustHaze function on a repeating lattice): meandering streaks, long along the wind; the
    // light under a veil x (0.92, 0.86, 0.75) at the core. Premultiplied for SDL_BLENDMODE_MUL:
    // dst = dst * (tint * k + 1 - k).
    px.resize(std::size_t(kHazeW) * kHazeH);
    for (int j = 0; j < kHazeH; ++j)
        for (int i = 0; i < kHazeW; ++i) {
            const double a = (i + 0.5) / kHazeW, b0 = (j + 0.5) / kHazeH;  // 0..1 of a period
            const double b = b0 + (vnoise(a * 5, b0 * 2, 5, 2, 11) - 0.5) * (200.0 / kHazeB);
            const float v = vnoise(a * 4, b * 4, 4, 4, 1) * 0.6f + vnoise(a * 10, b * 8, 10, 8, 2) * 0.28f +
                            vnoise(a * 24, b * 16, 24, 16, 3) * 0.12f;
            const float k = smoothstep(0.47f, 0.7f, v);
            px[std::size_t(j) * kHazeW + i] = rgba(0.92f * k, 0.86f * k, 0.75f * k, k);
        }
    haze_ = makeTexture(r_, kHazeW, kHazeH, px, SDL_BLENDMODE_MUL);
    hazePx_ = px;
    veils_.build(kHazeW, kHazeH, [&](int x, int y) { return px[std::size_t(y) * kHazeW + std::size_t(x)] != 0; });
    // Ribbons (the 3D driftLayer at its low layer's scale: 12.8 px apart, ~2.8 px half width): streamlines across
    // the wind bent by noise that changes far more along the wind than across it, each ribbon its own width and
    // strength, broken into long wisps. 2 px per texel along, 1 across.
    px.assign(std::size_t(kTex) * kTex, 0);
    constexpr int kRibbons = 20;
    const double gap = kRibB / kRibbons;
    for (int j = 0; j < kTex; ++j)
        for (int i = 0; i < kTex; ++i) {
            const double a = (i + 0.5) / kTex, bpx = j + 0.5, b = bpx / kRibB;
            // (A little more bend than 3D's: the 2D ribbons only scroll, so the snaking has to be in the texture.)
            const double bend = vnoise(a * 2, b * 2, 2, 2, 21) * 2.2 + vnoise(a * 5, b * 2, 5, 2, 22) * 1.6 +
                                vnoise(a * 11, b * 3, 11, 3, 23) * 0.7;
            const double n = bpx / gap + bend;
            const double id = std::floor(n);
            const int idm = int(((long long)id % kRibbons + kRibbons) % kRibbons);
            const float c = float(std::abs((n - id) - 0.5) * gap);
            const float h = hash2(idm, 7, 24);
            const float wdt = 2.8f * (0.6f + 0.8f * h);
            const float lc = 1.0f - smoothstep(0.0f, wdt, c);
            const float seg = smoothstep(0.48f, 0.82f, vnoise(a * 6 + h * 37.0, 0.5, 6, 0, 25u + std::uint32_t(idm) * 131u));
            const float al = lc * lc * seg * (0.55f + 0.45f * h);
            px[std::size_t(j) * kTex + i] = rgba(0.98f, 0.93f, 0.81f, al);
        }
    ribbon_ = makeTexture(r_, kTex, kTex, px, SDL_BLENDMODE_BLEND);
    // The ground's own sand flowing: sheets (85 x 24 px) broken by a 40 x 52 px noise, filled with a fine grain of
    // sand colour a little lighter than the ground. 1 px per texel.
    for (int j = 0; j < kTex; ++j)
        for (int i = 0; i < kTex; ++i) {
            const double a = (i + 0.5) / kTex, b = (j + 0.5) / kTex;
            const float sh = smoothstep(0.38f, 0.74f, vnoise(a * 3, b * 11, 3, 11, 31)) *
                             smoothstep(0.26f, 0.68f, vnoise(a * 6, b * 5, 6, 5, 32));
            const float g = hash2(i, j, 33), g2 = hash2(i, j, 34);
            const float l = 0.86f + 0.26f * g;
            px[std::size_t(j) * kTex + i] = rgba(0.93f * l, 0.8f * l, 0.62f * l, sh * (0.5f + 0.5f * g2));
        }
    grain_ = makeTexture(r_, kTex, kTex, px, SDL_BLENDMODE_BLEND);
    failed_ = !haze_ || !ribbon_ || !grain_;
    if (failed_) SDL_Log("Wind layer: textures could not be created: %s", SDL_GetError());
    return !failed_;
}

void WindLayer::update(double seconds, float night) {
    t_ = seconds;
    night_ = std::clamp(night, 0.0f, 1.0f);
    // The gusts' overall activity (as 3D): incommensurate slow waves - long calm lulls and busier spells.
    const double a = 0.42 + 0.28 * std::sin(t_ * 0.21 + 1.0) + 0.24 * std::sin(t_ * 0.077 + 4.0) + 0.14 * std::sin(t_ * 0.533 + 2.0);
    static const char* actEnv = std::getenv("D2K_SAND_DRIFT_ACT");  // (tuning: a fixed activity 0..1)
    act_ = actEnv ? float(std::clamp(std::atof(actEnv), 0.0, 1.0)) : float(std::clamp(a, 0.0, 1.0));
}

bool WindLayer::drawHazeTinted(const Camera& cam, int viewW, int viewH, const std::function<bool(int, int, int, int)>& covered, const float tint[3]) {
    if (!makeTextures()) return false;
    // The texture holds what the veils leave of the light; anew when the night has thinned them by another 1/100.
    const int k = int(std::lround((1.0f - 0.5f * night_) * 100.0f));
    if (k != leftFor_) {
        leftFor_ = k;
        std::vector<std::uint32_t> left(hazePx_);
        for (std::uint32_t& p : left) {
            const auto ch = [&](int s) { return 255u - std::min(255u, ((p >> 24) - std::min(p >> 24, p >> s & 255u)) * std::uint32_t(k) / 100u); };
            p = ch(0) | ch(8) << 8 | ch(16) << 16 | 0xff000000u;
        }
        if (!hazeLeft_) hazeLeft_ = makeTexture(r_, kHazeW, kHazeH, left, SDL_BLENDMODE_MOD);
        else SDL_UpdateTexture(hazeLeft_, nullptr, left.data(), kHazeW * 4);
    }
    if (!hazeLeft_) return false;
    tint_ = tint;
    drawHaze(cam, viewW, viewH, covered);
    tint_ = nullptr;
    return true;
}

void WindLayer::drawHaze(const Camera& cam, int viewW, int viewH, const std::function<bool(int, int, int, int)>& covered) {
    if (!makeTextures() || viewW <= 0 || viewH <= 0) return;
    const float wl = std::sqrt(kWindX * kWindX + kWindY * kWindY);
    const double wx = kWindX / wl, wy = kWindY / wl;
    const float z = cam.zoom;
    const double ox = std::round(cam.x * z), oy = std::round(cam.y * z);
    const double drift = double(kHazeSpeed) * t_;
    const auto texU = [&](double sx, double sy) { return ((sx + ox) / z * wx + (sy + oy) / z * wy - drift) / kHazeA; };
    const auto texV = [&](double sx, double sy) { return (-(sx + ox) / z * wy + (sy + oy) / z * wx) / kHazeB; };
    const double vw = viewW, vh = viewH;
    const double u0 = std::floor(std::min({texU(0, 0), texU(vw, 0), texU(vw, vh), texU(0, vh)}));
    const double w0 = std::floor(std::min({texV(0, 0), texV(vw, 0), texV(vw, vh), texV(0, vh)}));
    const float s = 1.0f - 0.5f * night_;  // half as strong at night (as 3D)
    // Only the blocks a veil reaches: between them the texture is empty and the blend would leave the picture as it is.
    static const bool whole = std::getenv("D2K_HAZE_WHOLE_VIEW") != nullptr;  // check: every pixel, as before
    blocksWanted(viewW, viewH, blocks_, [&](int x0, int y0, int x1, int y1) {
        if (whole) return true;
        if (covered && covered(x0, y0, x1, y1)) return false;
        if (tint_) return true;
        const double us[4] = {texU(x0, y0), texU(x1, y0), texU(x1, y1), texU(x0, y1)};
        const double vs[4] = {texV(x0, y0), texV(x1, y0), texV(x1, y1), texV(x0, y1)};
        const auto [ua, ub] = std::minmax_element(us, us + 4);
        const auto [va, vb] = std::minmax_element(vs, vs + 4);
        // (one texel more on every side: linear filtering)
        return veils_.anyWrapped(int(std::floor((*ua - u0) * kHazeW)) - 1, int(std::floor((*va - w0) * kHazeH)) - 1,
                                 int(std::floor((*ub - u0) * kHazeW)) + 1, int(std::floor((*vb - w0) * kHazeH)) + 1);
    });
    hv_.clear();
    hi_.clear();
    for (const BlockRect& b : blocks_) {
        const int base = int(hv_.size());
        const float xs[4] = {float(b.x0), float(b.x1), float(b.x1), float(b.x0)}, ys[4] = {float(b.y0), float(b.y0), float(b.y1), float(b.y1)};
        for (int k = 0; k < 4; ++k)
            hv_.push_back({SDL_FPoint{xs[k], ys[k]}, tint_ ? SDL_FColor{tint_[0], tint_[1], tint_[2], 1} : SDL_FColor{s, s, s, s},
                           SDL_FPoint{float(texU(xs[k], ys[k]) - u0), float(texV(xs[k], ys[k]) - w0)}});
        for (int k : {0, 1, 2, 0, 2, 3}) hi_.push_back(base + k);
    }
    if (!hi_.empty()) SDL_RenderGeometry(r_, tint_ ? hazeLeft_ : haze_, hv_.data(), int(hv_.size()), hi_.data(), int(hi_.size()));
}

void WindLayer::drawDrift(const game::World& w, const Camera& cam, int viewW, int viewH) {
    if (!makeTextures() || viewW <= 0 || viewH <= 0 || w.width() <= 0) return;
    const float z = cam.zoom;
    // Faded out far zoomed out (2 .. 4.5 world px per screen px, as 3D).
    const float zoomFade = 1.0f - smoothstep(2.0f, 4.5f, 1.0f / std::max(z, 0.01f));
    const float strength = (1.0f - 0.45f * night_) * zoomFade;
    if (strength <= 0.004f) return;
    const double ox = std::round(cam.x * z), oy = std::round(cam.y * z);
    // The cell corners in view (one cell of margin).
    const int cx0 = std::max(0, int(std::floor(ox / z / 32)) - 1), cy0 = std::max(0, int(std::floor(oy / z / 32)) - 1);
    const int cx1 = std::min(w.width(), int(std::ceil((ox + viewW) / z / 32)) + 1);
    const int cy1 = std::min(w.height(), int(std::ceil((oy + viewH) / z / 32)) + 1);
    if (cx1 <= cx0 || cy1 <= cy0) return;
    const int gw = cx1 - cx0 + 1, gh = cy1 - cy0 + 1;  // corners
    const float wl = std::sqrt(kWindX * kWindX + kWindY * kWindY);
    const double wx = kWindX / wl, wy = kWindY / wl;
    const double t = t_;
    // Gusts (as 3D): one value-noise field in wind-aligned coordinates (~560 px along, ~330 across) travelling
    // with the wind at 38 px/s; rare - a smoothstep near the top of the noise, wider when the activity is up.
    // D2K_SAND_DRIFT_FORCE=1 (screenshots): broad gusts wherever the noise is above its middle.
    static const bool force = [] {
        const char* e = std::getenv("D2K_SAND_DRIFT_FORCE");
        return e && *e && *e != '0';
    }();
    const float lo = 0.84f - 0.14f * act_, hi = 0.97f - 0.08f * act_;
    // Open sand per cell corner, the whole map: refreshed every 32 frames (spice / concrete change slowly).
    const int mw = w.width(), mh = w.height();
    if (sandW_ != mw + 1 || sandH_ != mh + 1 || --sandAge_ <= 0) {
        sandW_ = mw + 1;
        sandH_ = mh + 1;
        sandAge_ = 32;
        cell_.resize(std::size_t(mw) * mh);
        for (int cy = 0; cy < mh; ++cy)
            for (int cx = 0; cx < mw; ++cx) cell_[std::size_t(cy) * mw + cx] = openSand(w, cx, cy);
        // A corner = the least of its four cells: the drift fades out inside the sand cell next to rock /
        // concrete and never reaches onto them.
        sand_.assign(std::size_t(sandW_) * sandH_, 0.0f);
        for (int y = 1; y < mh; ++y)
            for (int x = 1; x < mw; ++x) {
                const float* r0 = &cell_[std::size_t(y - 1) * mw + x - 1];
                const float* r1 = r0 + mw;
                sand_[std::size_t(y) * sandW_ + x] = std::min(std::min(r0[0], r0[1]), std::min(r1[0], r1[1]));
            }
    }
    // The gust noise on a coarse grid (every 4th corner, 128 px: the gusts are 330 - 560 px), bilinear between;
    // nothing more when no gust reaches the view (most frames).
    constexpr int kStep = 4;
    const int qw = (gw - 1) / kStep + 2, qh = (gh - 1) / kStep + 2;
    coarse_.resize(std::size_t(qw) * qh);
    float gmax = 0.0f;
    for (int qy = 0; qy < qh; ++qy)
        for (int qx = 0; qx < qw; ++qx) {
            const double px = (cx0 + qx * kStep) * 32.0, py = (cy0 + qy * kStep) * 32.0;
            const double a = px * wx + py * wy, b = -px * wy + py * wx;
            const float gv = vnoise((a - 38.0 * t) / 560.0, (b + 3.0 * t) / 330.0 + 21.0, 0, 0, 41);
            coarse_[std::size_t(qy) * qw + qx] = gv;
            gmax = std::max(gmax, gv);
        }
    if (gmax <= (force ? 0.38f : lo)) return;
    corner_.assign(std::size_t(gw) * gh, 0.0f);
    bool any = false;
    for (int gy = 0; gy < gh; ++gy) {
        const int qy = gy / kStep;
        const float fy = float(gy % kStep) / kStep;
        const float* c0 = &coarse_[std::size_t(qy) * qw];
        const float* c1 = c0 + qw;
        for (int gx = 0; gx < gw; ++gx) {
            const float m = sand_[std::size_t(cy0 + gy) * sandW_ + cx0 + gx];
            if (m <= 0.0f) continue;
            const int qx = gx / kStep;
            const float fx = float(gx % kStep) / kStep;
            const float top = c0[qx] + (c0[qx + 1] - c0[qx]) * fx, bot = c1[qx] + (c1[qx + 1] - c1[qx]) * fx;
            const float gv = top + (bot - top) * fy;
            float g = smoothstep(lo, hi, gv);
            if (force) g = std::max(g, smoothstep(0.38f, 0.62f, gv));
            const float k = g * m * strength;
            corner_[std::size_t(gy) * gw + gx] = k;
            any = any || k > 0.004f;
        }
    }
    if (!any) return;
    // The quads with some drift, over a compact list of the corners they use.
    idx_.clear();
    vid_.assign(std::size_t(gw) * gh, -1);
    used_.clear();
    auto vtx = [&](int i) {
        int& id = vid_[std::size_t(i)];
        if (id < 0) {
            id = int(used_.size());
            used_.push_back(i);
        }
        return id;
    };
    for (int gy = 0; gy + 1 < gh; ++gy)
        for (int gx = 0; gx + 1 < gw; ++gx) {
            const int i0 = gy * gw + gx;
            const float mx = std::max(std::max(corner_[std::size_t(i0)], corner_[std::size_t(i0 + 1)]),
                                      std::max(corner_[std::size_t(i0 + gw)], corner_[std::size_t(i0 + gw + 1)]));
            if (mx <= 0.004f) continue;
            const int a = vtx(i0), b = vtx(i0 + 1), c = vtx(i0 + gw + 1), d = vtx(i0 + gw);
            idx_.insert(idx_.end(), {a, b, c, a, c, d});
        }
    if (idx_.empty()) return;
    static const int mode = driftMode();
    // Layers: the low ribbons (74 px/s, the texture at 1x), the high ones (52 px/s, 2x: broader, 26 px apart,
    // softer), the ground's grain flowing (50 px/s). Their weights in the vertex alpha.
    struct Layer { SDL_Texture* tex; double speed, spanA, spanB, offB; float weight; bool on; };
    const Layer layers[3] = {
        {ribbon_, 74.0, kRibA, kRibB, 0.0, 0.5f, (mode & 1) != 0},
        {ribbon_, 52.0, kRibA * 2, kRibB * 2, 37.0, 0.3f, (mode & 1) != 0},
        {grain_, 50.0, kGrainA, kGrainB, 0.0, 0.5f, (mode & 2) != 0},
    };
    const double a0 = cx0 * 32.0 * wx + cy0 * 32.0 * wy, b0 = -cx0 * 32.0 * wy + cy0 * 32.0 * wx;
    const std::size_t nv = used_.size();
    for (int li = 0; li < 3; ++li) {
        const Layer& L = layers[li];
        if (!L.on) continue;
        auto& v = v_[li];
        v.resize(nv);
        const double u0 = std::floor((a0 - L.speed * t) / L.spanA), w0 = std::floor((b0 + L.offB) / L.spanB);
        for (std::size_t k = 0; k < nv; ++k) {
            const int i = used_[k], gx = i % gw, gy = i / gw;
            const double px = (cx0 + gx) * 32.0, py = (cy0 + gy) * 32.0;
            const double a = px * wx + py * wy, b = -px * wy + py * wx;
            SDL_Vertex& q = v[k];
            q.position = SDL_FPoint{float(px * z - ox), float(py * z - oy)};
            q.color = SDL_FColor{1, 1, 1, std::min(corner_[std::size_t(i)] * L.weight, 0.65f)};
            q.tex_coord = SDL_FPoint{float((a - L.speed * t) / L.spanA - u0), float((b + L.offB) / L.spanB - w0)};
        }
        SDL_RenderGeometry(r_, L.tex, v.data(), int(nv), idx_.data(), int(idx_.size()));
    }
}

}  // namespace d2k::render
