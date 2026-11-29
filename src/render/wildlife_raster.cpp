// Wildlife sprites for Enhanced 2D (render/wildlife_raster.hpp): a posed animal mesh rasterised on the CPU.

#include "render/wildlife_raster.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace d2k::render {

namespace {

inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

// Two box blurs (a tent) of radius r over a w x h float image.
void blur(std::vector<float>& img, std::vector<float>& tmp, int w, int h, int r) {
    if (r < 1 || w < 2 || h < 2) return;
    tmp.resize(img.size());
    const float inv = 1.0f / float(2 * r + 1);
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < h; ++y) {  // rows: img -> tmp
            const float* s = &img[std::size_t(y) * w];
            float* d = &tmp[std::size_t(y) * w];
            float acc = 0;
            for (int x = -r; x <= r; ++x) acc += s[std::clamp(x, 0, w - 1)];
            for (int x = 0; x < w; ++x) {
                d[x] = acc * inv;
                acc += s[std::min(w - 1, x + r + 1)] - s[std::max(0, x - r)];
            }
        }
        for (int x = 0; x < w; ++x) {  // columns: tmp -> img
            float acc = 0;
            for (int y = -r; y <= r; ++y) acc += tmp[std::size_t(std::clamp(y, 0, h - 1)) * w + x];
            for (int y = 0; y < h; ++y) {
                img[std::size_t(y) * w + x] = acc * inv;
                acc += tmp[std::size_t(std::min(h - 1, y + r + 1)) * w + x] - tmp[std::size_t(std::max(0, y - r)) * w + x];
            }
        }
    }
}

// Small sprites need the most samples per pixel (an ear is a pixel wide); large ones are smooth with fewer.
int supersampling(int side) { return side <= 26 ? 4 : side <= 76 ? 3 : 2; }

constexpr float kGlossy = 0.3f;  // from this gloss on the sun's highlight is worked out per pixel

}  // namespace

void WildRaster::shadowSlope(const WildView& view, float& sx, float& sz) {
    // Along the sun's ground direction, as long as the sun's height says, capped (a low sun).
    const float ly = std::max(0.05f, view.sun[1]);
    const float hx = view.sun[0] / ly, hz = view.sun[2] / ly, l = std::sqrt(hx * hx + hz * hz);
    const float cap = l > view.shadowMax ? view.shadowMax / l : 1.0f;
    sx = -hx * cap;
    sz = -hz * cap;
}

// Per vertex: its place on the sprite and its lit colour - one for the side its normal faces and one for the
// other side (thin one-layer surfaces seen from behind; picked per triangle by its facing).
void WildRaster::shade(const WildMesh& m, const WildView& view) {
    pv_.resize(m.v.size() * 2);
    float L[3] = {view.sun[0], std::max(0.12f, view.sun[1]), view.sun[2]};
    {
        const float l = std::sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
        for (float& c : L) c /= l;
    }
    const float se = std::sin(view.elev), ce = std::cos(view.elev);
    const float V[3] = {0, se, ce};
    float F[3] = {0.25f, 0.5f, 1.0f};  // the fill: from the viewer's side, a little from the east and above
    {
        const float l = std::sqrt(F[0] * F[0] + F[1] * F[1] + F[2] * F[2]);
        for (float& c : F) c /= l;
    }
    float Hh[3] = {L[0] + V[0], L[1] + V[1], L[2] + V[2]};
    {
        const float l = std::max(1e-4f, std::sqrt(Hh[0] * Hh[0] + Hh[1] * Hh[1] + Hh[2] * Hh[2]));
        for (float& c : Hh) c /= l;
    }
    const float flat = view.ambient + view.diffuse * L[1];
    for (int k = 0; k < 3; ++k) half_[k] = Hh[k], sunDir_[k] = L[k];
    specK_ = view.spec;
    for (std::size_t i = 0; i < m.v.size(); ++i) {
        const WildVertex& v = m.v[i];
        for (int side = 0; side < 2; ++side) {
            const float sg = side == 0 ? 1.0f : -1.0f;
            const float n[3] = {v.n[0] * sg, v.n[1] * sg, v.n[2] * sg};
            const float nl = n[0] * L[0] + n[1] * L[1] + n[2] * L[2];
            const float nv = n[0] * V[0] + n[1] * V[1] + n[2] * V[2];
            const float nf = n[0] * F[0] + n[1] * F[1] + n[2] * F[2];
            // A soft terminator (the sprites are softly lit), the sky brighter from above, the fill.
            const float dif = clamp01((nl + 0.22f) / 1.22f);
            const float amb = view.ambient * (0.74f + 0.26f * n[1]);
            float lit = (amb + view.diffuse * dif) / flat + view.fill * std::max(0.0f, nf);
            // Sky light grazing the silhouette: lifts the outline off busy ground without drawing one.
            const float graze = 1.0f - clamp01(nv);
            lit += view.rim * graze * graze * graze * clamp01(0.45f + 0.55f * n[1]);
            // Broad highlights (a sheen) here; the sharp ones of glossy parts per pixel (fill).
            float spec = 0;
            if (v.gloss > 0.1f && v.gloss < kGlossy && nl > 0) {
                const float nh = std::max(0.0f, n[0] * Hh[0] + n[1] * Hh[1] + n[2] * Hh[2]);
                spec = std::pow(nh, 6.0f + 90.0f * v.gloss * v.gloss) * v.gloss * 0.75f * view.spec;
            }
            PV& o = pv_[i * 2 + std::size_t(side)];
            if (side == 0) {
                o.n[0] = v.n[0], o.n[1] = v.n[1], o.n[2] = v.n[2];
                o.gloss = v.gloss;
            }
            o.r = std::min(255.0f, (v.rgb[0] * lit + spec) * 255.0f);
            o.g = std::min(255.0f, (v.rgb[1] * lit + spec) * 255.0f);
            o.b = std::min(255.0f, (v.rgb[2] * lit + spec) * 255.0f);
        }
    }
}

// Depth-buffered triangles into the W x H sample buffers (positions in pv_[i * 2]).
void WildRaster::fill(const WildMesh& m, int W, int H, bool clip) {
    for (std::size_t t = 0; t + 2 < m.idx.size(); t += 3) {
        const std::size_t ia = m.idx[t], ib = m.idx[t + 1], ic = m.idx[t + 2];
        const PV& a = pv_[ia * 2];
        const PV& b = pv_[ib * 2];
        const PV& c = pv_[ic * 2];
        if (clip && a.h < 0 && b.h < 0 && c.h < 0) continue;
        const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (std::abs(area) < 1e-7f) continue;
        const int x0 = std::max(0, int(std::floor(std::min(a.x, std::min(b.x, c.x)))));
        const int x1 = std::min(W - 1, int(std::ceil(std::max(a.x, std::max(b.x, c.x)))));
        const int y0 = std::max(0, int(std::floor(std::min(a.y, std::min(b.y, c.y)))));
        const int y1 = std::min(H - 1, int(std::ceil(std::max(a.y, std::max(b.y, c.y)))));
        if (x1 < x0 || y1 < y0) continue;
        // Counter-clockwise seen from outside = a negative area on the screen (y down): the lit side's colours.
        const std::size_t side = area < 0 ? 0 : 1;
        const PV& ca = pv_[ia * 2 + side];
        const PV& cb = pv_[ib * 2 + side];
        const PV& cc = pv_[ic * 2 + side];
        const float inv = 1.0f / area;
        const bool glossy = a.gloss >= kGlossy || b.gloss >= kGlossy || c.gloss >= kGlossy;
        const float flip = side == 0 ? 1.0f : -1.0f;
        // Weights of a, b at (px, py): linear, stepped along x.
        const float wa_dx = (b.y - c.y) * inv, wb_dx = (c.y - a.y) * inv;
        for (int y = y0; y <= y1; ++y) {
            const float py = float(y) + 0.5f, px0 = float(x0) + 0.5f;
            float wa = ((b.x - px0) * (c.y - py) - (c.x - px0) * (b.y - py)) * inv;
            float wb = ((c.x - px0) * (a.y - py) - (a.x - px0) * (c.y - py)) * inv;
            std::size_t o = std::size_t(y) * W + std::size_t(x0);
            for (int x = x0; x <= x1; ++x, ++o, wa += wa_dx, wb += wb_dx) {
                const float wc = 1.0f - wa - wb;
                if (wa < -1e-5f || wb < -1e-5f || wc < -1e-5f) continue;
                const float d = wa * a.d + wb * b.d + wc * c.d;
                if (d <= depth_[o]) continue;
                if (clip && wa * a.h + wb * b.h + wc * c.h < 0) continue;
                depth_[o] = d;
                cover_[o] = 1;
                std::uint8_t* q = &col_[o * 3];
                float r = wa * ca.r + wb * cb.r + wc * cc.r, g = wa * ca.g + wb * cb.g + wc * cc.g,
                      bl = wa * ca.b + wb * cb.b + wc * cc.b;
                if (glossy) {
                    float n[3];
                    for (int k = 0; k < 3; ++k) n[k] = (wa * a.n[k] + wb * b.n[k] + wc * c.n[k]) * flip;
                    const float nn = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
                    const float nh = n[0] * half_[0] + n[1] * half_[1] + n[2] * half_[2];
                    if (nn > 1e-8f && nh > 0 && n[0] * sunDir_[0] + n[1] * sunDir_[1] + n[2] * sunDir_[2] > 0) {
                        const float gl = wa * a.gloss + wb * b.gloss + wc * c.gloss;
                        const float sp = std::pow(nh / std::sqrt(nn), 6.0f + 90.0f * gl * gl) * gl * 0.75f * specK_ * 255.0f;
                        r = std::min(255.0f, r + sp), g = std::min(255.0f, g + sp), bl = std::min(255.0f, bl + sp);
                    }
                }
                q[0] = std::uint8_t(std::max(0.0f, r));
                q[1] = std::uint8_t(std::max(0.0f, g));
                q[2] = std::uint8_t(std::max(0.0f, bl));
            }
        }
    }
}

bool WildRaster::body(const WildMesh& m, const WildView& view, float fracX, float fracY, Sprite& out, int maxSide) {
    out = Sprite{};
    if (m.v.empty() || m.idx.size() < 3 || view.scale <= 0) return false;
    const float s = view.scale, se = std::sin(view.elev), ce = std::cos(view.elev);
    const bool withShadow = view.shadow > 0.001f;
    float shx = 0, shz = 0;
    shadowSlope(view, shx, shz);
    // Bounds (output px from the ground point).
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
    bool any = false;
    for (const WildVertex& v : m.v) {
        const float h = view.clipGround ? std::max(0.0f, v.p[1]) : v.p[1];
        if (view.clipGround && v.p[1] < -0.5f) continue;
        const float X = v.p[0] * s, Y = (v.p[2] * se - h * ce) * s;
        minX = std::min(minX, X), maxX = std::max(maxX, X), minY = std::min(minY, Y), maxY = std::max(maxY, Y);
        if (withShadow) {
            const float hh = std::max(0.0f, v.p[1]);
            const float GX = (v.p[0] + shx * hh) * s, GY = (v.p[2] + shz * hh) * se * s;
            minX = std::min(minX, GX), maxX = std::max(maxX, GX), minY = std::min(minY, GY), maxY = std::max(maxY, GY);
        }
        any = true;
    }
    if (!any) return false;
    const int blurR = withShadow ? std::max(1, int(std::lround(view.shadowBlur * s))) : 0;
    const int pad = 2 + 2 * blurR;
    const int ox = int(std::floor(minX + fracX)) - pad, oy = int(std::floor(minY + fracY)) - pad;
    const int w = int(std::ceil(maxX + fracX)) + pad - ox + 1, h = int(std::ceil(maxY + fracY)) + pad - oy + 1;
    if (w <= 0 || h <= 0 || w > maxSide || h > maxSide) return false;
    const int ss = supersampling(std::max(w, h));
    const int W = w * ss, H = h * ss;

    shade(m, view);
    for (std::size_t i = 0; i < m.v.size(); ++i) {
        const WildVertex& v = m.v[i];
        PV& p = pv_[i * 2];
        p.x = (v.p[0] * s + fracX - float(ox)) * float(ss);
        p.y = ((v.p[2] * se - v.p[1] * ce) * s + fracY - float(oy)) * float(ss);
        p.d = v.p[2] * ce + v.p[1] * se;
        p.h = v.p[1];
    }
    depth_.assign(std::size_t(W) * H, -1e30f);
    cover_.assign(std::size_t(W) * H, 0);
    col_.resize(std::size_t(W) * H * 3);
    fill(m, W, H, view.clipGround);

    // The ground shadow: the mesh pushed along the sun onto the ground, its coverage blurred.
    sh_.assign(std::size_t(w) * h, 0.0f);
    if (withShadow) {
        std::vector<std::uint8_t>& sc = out_;  // (borrowed as the sample coverage; resized again below)
        sc.assign(std::size_t(W) * H, 0);
        for (std::size_t t = 0; t + 2 < m.idx.size(); t += 3) {
            float x[3], y[3];
            bool under = true;
            for (int q = 0; q < 3; ++q) {
                const WildVertex& v = m.v[m.idx[t + std::size_t(q)]];
                const float hh = std::max(0.0f, v.p[1]);
                under = under && v.p[1] < 0;
                x[q] = ((v.p[0] + shx * hh) * s + fracX - float(ox)) * float(ss);
                y[q] = ((v.p[2] + shz * hh) * se * s + fracY - float(oy)) * float(ss);
            }
            if (under && view.clipGround) continue;
            const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
            if (std::abs(area) < 1e-7f) continue;
            const int x0 = std::max(0, int(std::floor(std::min(x[0], std::min(x[1], x[2])))));
            const int x1 = std::min(W - 1, int(std::ceil(std::max(x[0], std::max(x[1], x[2])))));
            const int y0 = std::max(0, int(std::floor(std::min(y[0], std::min(y[1], y[2])))));
            const int y1 = std::min(H - 1, int(std::ceil(std::max(y[0], std::max(y[1], y[2])))));
            const float inv = 1.0f / area;
            for (int yy = y0; yy <= y1; ++yy) {
                const float py = float(yy) + 0.5f;
                for (int xx = x0; xx <= x1; ++xx) {
                    const float px = float(xx) + 0.5f;
                    const float wa = ((x[1] - px) * (y[2] - py) - (x[2] - px) * (y[1] - py)) * inv;
                    const float wb = ((x[2] - px) * (y[0] - py) - (x[0] - px) * (y[2] - py)) * inv;
                    if (wa < -1e-5f || wb < -1e-5f || 1.0f - wa - wb < -1e-5f) continue;
                    sc[std::size_t(yy) * W + std::size_t(xx)] = 1;
                }
            }
        }
        const float invN = 1.0f / float(ss * ss);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                int n = 0;
                for (int j = 0; j < ss; ++j)
                    for (int i = 0; i < ss; ++i) n += sc[std::size_t(y * ss + j) * W + std::size_t(x * ss + i)];
                sh_[std::size_t(y) * w + x] = float(n) * invN;
            }
        blur(sh_, shTmp_, w, h, blurR);
    }

    // Resolve: the samples' mean colour, coverage as alpha, over the shadow.
    out_.assign(std::size_t(w) * h * 4, 0);
    const float invN = 1.0f / float(ss * ss);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int n = 0, r = 0, g = 0, b = 0;
            for (int j = 0; j < ss; ++j) {
                const std::size_t row = std::size_t(y * ss + j) * W + std::size_t(x * ss);
                for (int i = 0; i < ss; ++i)
                    if (cover_[row + std::size_t(i)]) {
                        const std::uint8_t* q = &col_[(row + std::size_t(i)) * 3];
                        r += q[0], g += q[1], b += q[2];
                        ++n;
                    }
            }
            const float ab = float(n) * invN;
            const float as = withShadow ? clamp01(sh_[std::size_t(y) * w + x] * 1.15f) * view.shadow : 0.0f;
            const float A = ab + as * (1.0f - ab);
            if (A <= 0.002f) continue;
            std::uint8_t* q = &out_[(std::size_t(y) * w + x) * 4];
            if (n > 0) {
                const float kc = ab / (A * float(n));  // (the shadow is black: it only adds alpha)
                q[0] = std::uint8_t(std::min(255.0f, float(r) * kc));
                q[1] = std::uint8_t(std::min(255.0f, float(g) * kc));
                q[2] = std::uint8_t(std::min(255.0f, float(b) * kc));
            }
            q[3] = std::uint8_t(std::lround(clamp01(A) * 255.0f));
        }
    out.w = w;
    out.h = h;
    out.ax = -ox;
    out.ay = -oy;
    out.rgba = out_.data();
    return true;
}

bool WildRaster::shadow(const WildMesh& m, const WildView& view, float floorY, float fracX, float fracY, float darkness,
                        float blurPx, Sprite& out, int maxSide) {
    out = Sprite{};
    if (m.v.empty() || m.idx.size() < 3 || view.scale <= 0 || darkness <= 0.001f) return false;
    const float s = view.scale, se = std::sin(view.elev);
    float shx = 0, shz = 0;
    shadowSlope(view, shx, shz);
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
    for (const WildVertex& v : m.v) {
        const float hh = std::max(floorY, v.p[1]);
        const float GX = (v.p[0] + shx * hh) * s, GY = (v.p[2] + shz * hh) * se * s;
        minX = std::min(minX, GX), maxX = std::max(maxX, GX), minY = std::min(minY, GY), maxY = std::max(maxY, GY);
    }
    const int blurR = std::max(1, int(std::lround(blurPx * s)));
    const int pad = 2 + 2 * blurR;
    const int ox = int(std::floor(minX + fracX)) - pad, oy = int(std::floor(minY + fracY)) - pad;
    const int w = int(std::ceil(maxX + fracX)) + pad - ox + 1, h = int(std::ceil(maxY + fracY)) + pad - oy + 1;
    if (w <= 0 || h <= 0 || w > maxSide || h > maxSide) return false;
    const int ss = w * h > 40000 ? 1 : 2;
    const int W = w * ss, H = h * ss;
    cover_.assign(std::size_t(W) * H, 0);
    for (std::size_t t = 0; t + 2 < m.idx.size(); t += 3) {
        float x[3], y[3];
        for (int q = 0; q < 3; ++q) {
            const WildVertex& v = m.v[m.idx[t + std::size_t(q)]];
            const float hh = std::max(floorY, v.p[1]);
            x[q] = ((v.p[0] + shx * hh) * s + fracX - float(ox)) * float(ss);
            y[q] = ((v.p[2] + shz * hh) * se * s + fracY - float(oy)) * float(ss);
        }
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        if (std::abs(area) < 1e-7f) continue;
        const int x0 = std::max(0, int(std::floor(std::min(x[0], std::min(x[1], x[2])))));
        const int x1 = std::min(W - 1, int(std::ceil(std::max(x[0], std::max(x[1], x[2])))));
        const int y0 = std::max(0, int(std::floor(std::min(y[0], std::min(y[1], y[2])))));
        const int y1 = std::min(H - 1, int(std::ceil(std::max(y[0], std::max(y[1], y[2])))));
        const float inv = 1.0f / area;
        for (int yy = y0; yy <= y1; ++yy) {
            const float py = float(yy) + 0.5f;
            for (int xx = x0; xx <= x1; ++xx) {
                const float px = float(xx) + 0.5f;
                const float wa = ((x[1] - px) * (y[2] - py) - (x[2] - px) * (y[1] - py)) * inv;
                const float wb = ((x[2] - px) * (y[0] - py) - (x[0] - px) * (y[2] - py)) * inv;
                if (wa < -1e-5f || wb < -1e-5f || 1.0f - wa - wb < -1e-5f) continue;
                cover_[std::size_t(yy) * W + std::size_t(xx)] = 1;
            }
        }
    }
    sh_.assign(std::size_t(w) * h, 0.0f);
    const float invN = 1.0f / float(ss * ss);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int n = 0;
            for (int j = 0; j < ss; ++j)
                for (int i = 0; i < ss; ++i) n += cover_[std::size_t(y * ss + j) * W + std::size_t(x * ss + i)];
            sh_[std::size_t(y) * w + x] = float(n) * invN;
        }
    blur(sh_, shTmp_, w, h, blurR);
    out_.assign(std::size_t(w) * h * 4, 0);
    for (std::size_t i = 0; i < std::size_t(w) * h; ++i)
        out_[i * 4 + 3] = std::uint8_t(std::lround(clamp01(sh_[i]) * darkness * 255.0f));
    out.w = w;
    out.h = h;
    out.ax = -ox;
    out.ay = -oy;
    out.rgba = out_.data();
    return true;
}

}  // namespace d2k::render
