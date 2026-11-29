#pragma once
// Wildlife meshes (render/wildlife.hpp; docs/enhanced-graphics.md "Wildlife"): a posed animal as one smooth-shaded
// triangle mesh - position, normal, albedo and gloss per vertex -, and the small modelling kit the four animals are
// built with every frame (render/wildlife_models.cpp): lofted tubes along splines (bodies, limbs, tails: the spine
// itself bends, so nothing is skinned), ellipsoids (eyes, bulbs), thin sheets and shells (ears, wings, feathers,
// membranes). The 3D view draws the mesh through the model shaders (render3d/wildlife3d.cpp), Enhanced 2D
// rasterises the same mesh into small sprites (render/wildlife_raster.*): one design for both looks.
// No SDL, no World: pure geometry.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace d2k::render {

struct WildVertex {
    float p[3];    // x east, y up (height over the ground under the animal), z south; world px from its ground point
    float n[3];    // unit normal
    float rgb[3];  // albedo
    float gloss;   // 0 matte fur .. 1 wet / polished (eyes, chitin, beak): the sun's highlight
};
struct WildMesh {
    std::vector<WildVertex> v;
    std::vector<std::uint32_t> idx;  // triangles, counter-clockwise seen from outside
    void clear() {
        v.clear();
        idx.clear();
    }
};

namespace wild {

constexpr float kPi = 3.14159265358979f;

// The animal's own frame: x forward, y up, z to its right (right-handed).
struct V3 {
    float x = 0, y = 0, z = 0;
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline V3 operator-(V3 a) { return {-a.x, -a.y, -a.z}; }
inline V3& operator+=(V3& a, V3 b) {
    a.x += b.x, a.y += b.y, a.z += b.z;
    return a;
}
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float len(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 norm(V3 a, V3 fallback = {0, 1, 0}) {
    const float l = len(a);
    return l > 1e-7f ? a * (1.0f / l) : fallback;
}
inline V3 mix(V3 a, V3 b, float t) { return a + (b - a) * t; }
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline float sat(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
inline float smooth(float a, float b, float x) {
    const float t = sat((x - a) / (b - a));
    return t * t * (3 - 2 * t);
}
// 0 at 0 and 1, 1 in the middle.
inline float bump(float x) { return std::max(0.0f, std::sin(sat(x) * kPi)); }

// Rotation + translation: the columns are the images of the frame's axes.
struct Xf {
    V3 ex{1, 0, 0}, ey{0, 1, 0}, ez{0, 0, 1}, o{};
    V3 pt(V3 p) const { return o + ex * p.x + ey * p.y + ez * p.z; }
    V3 dir(V3 d) const { return ex * d.x + ey * d.y + ez * d.z; }
    Xf operator*(const Xf& b) const { return {dir(b.ex), dir(b.ey), dir(b.ez), pt(b.o)}; }
    static Xf at(V3 o) { return {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, o}; }
    // Nose up + (about the right axis).
    static Xf pitch(float a) {
        const float c = std::cos(a), s = std::sin(a);
        return {{c, s, 0}, {-s, c, 0}, {0, 0, 1}, {}};
    }
    // Turning right + (about the up axis; clockwise seen from above).
    static Xf yaw(float a) {
        const float c = std::cos(a), s = std::sin(a);
        return {{c, 0, s}, {0, 1, 0}, {-s, 0, c}, {}};
    }
    // Right side down + (about the forward axis).
    static Xf roll(float a) {
        const float c = std::cos(a), s = std::sin(a);
        return {{1, 0, 0}, {0, c, s}, {0, -s, c}, {}};
    }
};

struct Rgb {
    float r = 1, g = 1, b = 1;
};
inline Rgb operator*(Rgb a, float s) { return {a.r * s, a.g * s, a.b * s}; }
inline Rgb mix(Rgb a, Rgb b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
struct Paint {
    Rgb c;
    float gloss = 0.06f;
};

// Smooth value noise in [-1, 1] (mottling of fur, feathers, shell: the same pattern at every level of detail).
inline float hash2(int x, int y, std::uint32_t seed) {
    std::uint32_t h = std::uint32_t(x) * 0x9E3779B1u ^ std::uint32_t(y) * 0x85EBCA77u ^ seed * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return float(h & 0xFFFFu) / 32767.5f - 1.0f;
}
inline float noise2(float x, float y, std::uint32_t seed) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = int(fx), iy = int(fy);
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * (3 - 2 * tx);
    ty = ty * ty * (3 - 2 * ty);
    const float a = hash2(ix, iy, seed), b = hash2(ix + 1, iy, seed), c = hash2(ix, iy + 1, seed), d = hash2(ix + 1, iy + 1, seed);
    return mixf(mixf(a, b, tx), mixf(c, d, tx), ty);
}

// One cross-section of a loft: the point at angle a (0 = top, a quarter turn = the right side) is
// c + r * sin(a) + u * cos(a) (below the middle: u * cos(a) * dn - a flatter or deeper underside).
struct Ring {
    V3 c, r, u;
    float dn = 1;
};
// A control point of a tube: centre, half width, radius upwards and downwards.
struct Node {
    V3 p;
    float w = 0, up = 0, dn = 0;
};

class Builder {
public:
    // detail: 1 = the full mesh (close views), lower = fewer segments (the animals are a few pixels at gameplay zoom).
    Builder(WildMesh& m, float detail) : m_(m), detail_(std::clamp(detail, 0.25f, 1.0f)), first_(m.v.size()) {}

    int lod(int n, int least = 3) const { return std::max(least, int(std::lround(float(n) * detail_))); }
    float detail() const { return detail_; }

    // A lofted surface: `rings` cross-sections of `segs` points each; ring(j, Ring&) gives section j,
    // paint(t, ca, sa) the albedo / gloss at t = j / (rings - 1) and the angle's cosine (1 top, -1 underside) and
    // sine (+ = the right side). capA / capB close the ends (a section of zero size needs none).
    template <class RingFn, class PaintFn>
    void loft(int rings, int segs, RingFn&& ring, PaintFn&& paint, bool capA = true, bool capB = true) {
        if (rings < 2 || segs < 3) return;
        const std::uint32_t v0 = std::uint32_t(m_.v.size());
        const std::size_t i0 = m_.idx.size();
        cosSin(segs);
        Ring rg;
        const int row = segs + 1;
        for (int j = 0; j < rings; ++j) {
            ring(j, rg);
            const float t = float(j) / float(rings - 1);
            for (int k = 0; k <= segs; ++k) {
                const float ca = cs_[std::size_t(k) * 2], sa = cs_[std::size_t(k) * 2 + 1];
                const V3 p = rg.c + rg.r * sa + rg.u * (ca >= 0 ? ca : ca * rg.dn);
                push(p, paint(t, ca, sa));
            }
        }
        for (int j = 0; j + 1 < rings; ++j)
            for (int k = 0; k < segs; ++k) {
                const std::uint32_t a = v0 + std::uint32_t(j * row + k), b = a + std::uint32_t(row), c = b + 1, d = a + 1;
                tri(a, d, c);
                tri(a, c, b);
            }
        if (capA) {
            ring(0, rg);
            const std::uint32_t cv = std::uint32_t(m_.v.size());
            push(rg.c, paint(0.0f, 0.0f, 0.0f));
            for (int k = 0; k < segs; ++k) tri(cv, v0 + std::uint32_t(k + 1), v0 + std::uint32_t(k));
        }
        if (capB) {
            ring(rings - 1, rg);
            const std::uint32_t cv = std::uint32_t(m_.v.size()), l0 = v0 + std::uint32_t((rings - 1) * row);
            push(rg.c, paint(1.0f, 0.0f, 0.0f));
            for (int k = 0; k < segs; ++k) tri(cv, l0 + std::uint32_t(k), l0 + std::uint32_t(k + 1));
        }
        normals(v0, i0);
        // The seam: the first and the last point of a section are the same point.
        for (int j = 0; j < rings; ++j) {
            WildVertex& a = m_.v[v0 + std::size_t(j * row)];
            WildVertex& b = m_.v[v0 + std::size_t(j * row + segs)];
            for (int k = 0; k < 3; ++k) a.n[k] = b.n[k] = a.n[k] + b.n[k];
        }
        renorm(v0);
    }

    // A tube through control points (Catmull-Rom, also through their radii). upRef: where "up" of the sections
    // points (made perpendicular to the spine); transport: carry the first section's frame along the spine instead
    // (tails and legs that curl over).
    template <class PaintFn>
    void tube(const Node* nd, int count, int rings, int segs, V3 upRef, bool transport, PaintFn&& paint, bool capA = true,
              bool capB = true) {
        if (count < 2) return;
        V3 prevUp = upRef;
        bool have = false;
        loft(
            rings, segs,
            [&](int j, Ring& rg) {
                const float u = float(j) / float(rings - 1) * float(count - 1);
                int i = std::min(count - 2, int(u));
                const float f = u - float(i);
                auto P = [&](int k) -> V3 {
                    if (k < 0) return nd[0].p * 2.0f - nd[1].p;
                    if (k >= count) return nd[count - 1].p * 2.0f - nd[count - 2].p;
                    return nd[k].p;
                };
                auto R = [&](int k, int which) -> float {
                    const Node& n = nd[std::clamp(k, 0, count - 1)];
                    return which == 0 ? n.w : which == 1 ? n.up : n.dn;
                };
                const float f2 = f * f, f3 = f2 * f;
                const float b0 = -0.5f * f3 + f2 - 0.5f * f, b1 = 1.5f * f3 - 2.5f * f2 + 1.0f, b2 = -1.5f * f3 + 2.0f * f2 + 0.5f * f,
                            b3 = 0.5f * f3 - 0.5f * f2;
                const float d0 = -1.5f * f2 + 2.0f * f - 0.5f, d1 = 4.5f * f2 - 5.0f * f, d2 = -4.5f * f2 + 4.0f * f + 0.5f,
                            d3 = 1.5f * f2 - f;
                const V3 p0 = P(i - 1), p1 = P(i), p2 = P(i + 1), p3 = P(i + 2);
                const V3 c = p0 * b0 + p1 * b1 + p2 * b2 + p3 * b3;
                const V3 t = norm(p0 * d0 + p1 * d1 + p2 * d2 + p3 * d3, {1, 0, 0});
                float rad[3];
                for (int q = 0; q < 3; ++q) {
                    // (radii: monotone between the two control points - no overshoot into a neighbour's bulge)
                    const float lo = std::min(R(i, q), R(i + 1, q)), hi = std::max(R(i, q), R(i + 1, q));
                    rad[q] = std::clamp(R(i - 1, q) * b0 + R(i, q) * b1 + R(i + 1, q) * b2 + R(i + 2, q) * b3, lo, hi);
                }
                V3 upv = (transport && have ? prevUp : upRef);
                upv = upv - t * dot(upv, t);
                if (len(upv) < 1e-4f) upv = prevUp - t * dot(prevUp, t);
                upv = norm(upv, {0, 1, 0});
                // The callers ask for the sections in order (and once more for the caps: the frame then is the last one's).
                if (j == 0 || transport) prevUp = upv;
                have = true;
                const V3 right = cross(t, upv);
                rg.c = c;
                rg.r = right * rad[0];
                rg.u = upv * rad[1];
                rg.dn = rad[1] > 1e-6f ? rad[2] / rad[1] : 1.0f;
            },
            paint, capA, capB);
    }

    // An ellipsoid: centre, half axes (forward, up, right vectors).
    template <class PaintFn>
    void ball(V3 c, V3 ax, V3 ay, V3 az, int rings, int segs, PaintFn&& paint) {
        loft(
            rings, segs,
            [&](int j, Ring& rg) {
                const float th = kPi * float(j) / float(rings - 1);
                const float s = std::sin(th);
                rg.c = c + ax * std::cos(th);
                rg.r = az * s;
                rg.u = ay * s;
                rg.dn = 1;
            },
            paint, false, false);
    }
    void ball(V3 c, float r, int rings, int segs, Paint p) {
        ball(c, {r, 0, 0}, {0, r, 0}, {0, 0, r}, rings, segs, [&](float, float, float) { return p; });
    }

    // A thin surface over a w x h grid of points pos(i, j). thick = 0: one layer, lit from both sides, painted
    // paint(i, j, true). thick > 0: a closed shell of two layers thick * rim(i, j) apart (0 at the border: they meet
    // there), the layer facing topHint painted paint(i, j, true), the other paint(i, j, false).
    template <class PosFn, class PaintFn>
    void sheet(int w, int h, PosFn&& pos, PaintFn&& paint, V3 topHint, float thick = 0) {
        if (w < 2 || h < 2) return;
        grid_.resize(std::size_t(w) * h);
        gridN_.assign(std::size_t(w) * h, V3{0, 0, 0});
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i) grid_[std::size_t(j) * w + i] = pos(i, j);
        for (int j = 0; j + 1 < h; ++j)
            for (int i = 0; i + 1 < w; ++i) {
                const std::size_t a = std::size_t(j) * w + i, b = a + 1, c = a + w, d = c + 1;
                const V3 n1 = cross(grid_[b] - grid_[a], grid_[d] - grid_[a]), n2 = cross(grid_[d] - grid_[a], grid_[c] - grid_[a]);
                gridN_[a] += n1 + n2;
                gridN_[b] += n1;
                gridN_[d] += n1 + n2;
                gridN_[c] += n2;
            }
        V3 sum{};
        for (const V3& n : gridN_) sum += n;
        const float flip = dot(sum, topHint) < 0 ? -1.0f : 1.0f;  // (a, b, d) is counter-clockwise seen from sum's side
        for (V3& n : gridN_) n = norm(n) * flip;
        const int layers = thick > 0 ? 2 : 1;
        for (int layer = 0; layer < layers; ++layer) {
            const std::uint32_t v0 = std::uint32_t(m_.v.size());
            const std::size_t i0 = m_.idx.size();
            const float side = layer == 0 ? 1.0f : -1.0f;
            for (int j = 0; j < h; ++j)
                for (int i = 0; i < w; ++i) {
                    const std::size_t g = std::size_t(j) * w + i;
                    float off = 0;
                    if (thick > 0) {
                        const int e = std::min(std::min(i, w - 1 - i), std::min(j, h - 1 - j));
                        off = thick * 0.5f * side * (e == 0 ? 0.0f : e == 1 ? 0.7f : 1.0f);
                    }
                    push(grid_[g] + gridN_[g] * off, paint(i, j, layer == 0));
                }
            const bool ccw = (flip > 0) == (layer == 0);
            for (int j = 0; j + 1 < h; ++j)
                for (int i = 0; i + 1 < w; ++i) {
                    const std::uint32_t a = v0 + std::uint32_t(j * w + i), b = a + 1, c = a + std::uint32_t(w), d = c + 1;
                    if (ccw) {
                        tri(a, b, d);
                        tri(a, d, c);
                    } else {
                        tri(a, d, b);
                        tri(a, c, d);
                    }
                }
            normals(v0, i0);
            renorm(v0);
        }
    }

    // The animal is complete: darken what is close to the ground and faces down (a baked contact occlusion; ground
    // animals; lift = how high the animal's frame is above the ground), then turn it from its own frame onto the
    // map: rot's axes are (east, up, south) components, then the size, then the offset.
    void groundOcclusion(float h0, float h1, float k, float lift = 0) {
        for (std::size_t i = first_; i < m_.v.size(); ++i) {
            WildVertex& v = m_.v[i];
            const float low = 1.0f - smooth(h0, h1, v.p[1] + lift);
            const float f = 1.0f - low * (1.0f - k) * (0.55f + 0.45f * sat(-v.n[1] * 1.4f + 0.35f));
            v.rgb[0] *= f, v.rgb[1] *= f, v.rgb[2] *= f;
        }
    }
    void finish(const Xf& rot, float scale, V3 offset) {
        for (std::size_t i = first_; i < m_.v.size(); ++i) {
            WildVertex& v = m_.v[i];
            const V3 p = rot.dir({v.p[0], v.p[1], v.p[2]}) * scale + offset, n = rot.dir({v.n[0], v.n[1], v.n[2]});
            v.p[0] = p.x, v.p[1] = p.y, v.p[2] = p.z;
            v.n[0] = n.x, v.n[1] = n.y, v.n[2] = n.z;
        }
    }
    std::size_t firstVertex() const { return first_; }
    WildMesh& mesh() { return m_; }

private:
    void push(V3 p, const Paint& c) {
        WildVertex v;
        v.p[0] = p.x, v.p[1] = p.y, v.p[2] = p.z;
        v.n[0] = v.n[1] = v.n[2] = 0;
        v.rgb[0] = c.c.r, v.rgb[1] = c.c.g, v.rgb[2] = c.c.b;
        v.gloss = c.gloss;
        m_.v.push_back(v);
    }
    void tri(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        m_.idx.push_back(a);
        m_.idx.push_back(b);
        m_.idx.push_back(c);
    }
    // Area-weighted face normals summed into the vertices [v0, end) from the triangles [i0, end).
    void normals(std::uint32_t v0, std::size_t i0) {
        (void)v0;
        for (std::size_t i = i0; i + 2 < m_.idx.size(); i += 3) {
            WildVertex& a = m_.v[m_.idx[i]];
            WildVertex& b = m_.v[m_.idx[i + 1]];
            WildVertex& c = m_.v[m_.idx[i + 2]];
            const V3 e1{b.p[0] - a.p[0], b.p[1] - a.p[1], b.p[2] - a.p[2]}, e2{c.p[0] - a.p[0], c.p[1] - a.p[1], c.p[2] - a.p[2]};
            const V3 n = cross(e1, e2);
            for (WildVertex* q : {&a, &b, &c}) q->n[0] += n.x, q->n[1] += n.y, q->n[2] += n.z;
        }
    }
    void renorm(std::uint32_t v0) {
        for (std::size_t i = v0; i < m_.v.size(); ++i) {
            WildVertex& v = m_.v[i];
            const float l = std::sqrt(v.n[0] * v.n[0] + v.n[1] * v.n[1] + v.n[2] * v.n[2]);
            if (l > 1e-12f) {
                v.n[0] /= l, v.n[1] /= l, v.n[2] /= l;
            } else {
                v.n[0] = 0, v.n[1] = 1, v.n[2] = 0;
            }
        }
    }
    void cosSin(int segs) {
        if (csSegs_ == segs) return;
        csSegs_ = segs;
        cs_.resize(std::size_t(segs + 1) * 2);
        for (int k = 0; k <= segs; ++k) {
            const float a = 2 * kPi * float(k % segs) / float(segs);
            cs_[std::size_t(k) * 2] = std::cos(a);
            cs_[std::size_t(k) * 2 + 1] = std::sin(a);
        }
    }

    WildMesh& m_;
    float detail_;
    std::size_t first_;
    std::vector<float> cs_;
    int csSegs_ = 0;
    std::vector<V3> grid_, gridN_;
};

// Two-bone reach: the middle joint of a limb from `root` to `tip` with segment lengths l1, l2, bent towards
// `bend` (a direction; made perpendicular to the limb). The tip is pulled in when it is out of reach.
inline V3 midJoint(V3 root, V3& tip, float l1, float l2, V3 bend) {
    V3 d = tip - root;
    float dist = len(d);
    const float reach = (l1 + l2) * 0.999f;
    if (dist > reach) {
        tip = root + d * (reach / dist);
        d = tip - root;
        dist = reach;
    }
    dist = std::max(dist, std::abs(l1 - l2) + 1e-3f);
    const V3 a = d * (1.0f / dist);
    const float x = (l1 * l1 - l2 * l2 + dist * dist) / (2 * dist);
    const float h = std::sqrt(std::max(0.0f, l1 * l1 - x * x));
    V3 b = bend - a * dot(bend, a);
    b = norm(b, {0, 1, 0});
    return root + a * x + b * h;
}

}  // namespace wild
}  // namespace d2k::render
