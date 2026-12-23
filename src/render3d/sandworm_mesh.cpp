#include "render3d/sandworm_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace d2k::render3d::sandworm {
namespace {
constexpr float tau = 2 * kPi;
constexpr int kSides = 160;

float sample(unsigned i) {
    i ^= i >> 16;
    i *= 0x7feb352du;
    i ^= i >> 15;
    i *= 0x846ca68bu;
    return float((i ^ (i >> 16)) & 65535) / 65535;
}

float sat(float v) { return std::clamp(v, 0.0f, 1.0f); }
float sq(float v) { return v * v; }
Vec3 mix(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }

// The little overhangs change in depth around the mouth. Each one bears down on the
// next as the lumen contracts. A thick upper hood and a shorter lower jaw break symmetry.
struct Meridian {
    float a, ca, sa, ridge, fold, size, overhang, cleft, hood, lip;
    explicit Meridian(float theta = 0) : a(theta), ca(std::cos(a)), sa(std::sin(a)) {
        // Broad flattened brow, cheek notches and two lower pads. The hinge
        // between pads is deeper than the furrow between adjoining scutes.
        const float jaws = std::cos(3 * (a - 1.53f) + 0.24f * std::sin(a + 0.6f));
        cleft = sq(sq(sq(0.5f - 0.5f * jaws)));
        hood = sat((sa - 0.08f) * 2.45f);
        const float cheek = 1 - std::cos(4 * a + 0.26f);
        size = 0.991f + 0.012f * cheek + 0.012f * jaws + 0.068f * ca * ca + 0.009f * std::sin(7 * a + 1.8f);
        lip = cheek * 0.48f + 1.67f * hood - 0.65f * cleft;
        overhang = 1.38f * jaws + 3.8f * sa + 5.2f * hood + 0.46f * std::sin(8 * a)
                   + 12.7f * sat((-sa - 0.14f) * 1.94f) - 3.6f * cleft;
        fold = 1.04f * std::sin(5 * a + 0.4f) + 0.66f * std::sin(12 * a + 1.2f) + 0.29f * std::cos(27 * a);
        ridge = 0.22f * std::sin(31 * a + 1.3f) + 0.19f * std::sin(21 * a) + 0.09f * std::cos(47 * a);
    }
    Vec3 radial(const Section& f) const { return f.side * ca + f.crown * sa; }
};

struct Throat {
    float depth, radius, value;
};
Throat throat(float d, const Meridian& m, const Pose& pose) {
    const float gape = pose.gape;
    const float squeeze = pose.grip * sat(1 - sq((d - 9.5f) / 9.5f));
    const float flare = sat(1 - d / 54);
    const float pulse = 0.78f * std::sin(34 * m.a + d * 0.37f) + 0.54f * std::cos(19 * m.a - d * 0.51f);
    const float ring = std::cos(d * 0.94f + 0.3f * m.fold);
    const float r = (28.4f - 6.35f * squeeze - 0.21f * d - 0.32f * std::max(0.0f, d - 30) + ring * 0.93f + pulse) *
                    (1 + (m.size - 1) * flare) * (0.006f + 0.994f * gape);
    return {d - m.overhang * flare * gape - 3.2f * squeeze, std::max(0.1f, r), sq(flare) * (0.76f + 0.17f * ring + 0.1f * pulse)};
}

// Slightly crooked hooks set in staggered whorls. Broad dark sockets, fine polished tips.
// Their bases follow the same soft tissue as the mesh. The points fold back when it shuts.
void teeth(Mesh& dst, const Pose& pose, Vec3 root, int level) {
    const int sides = level == 0 ? 6 : level == 1 ? 4 : 3;
    const int arcs = level == 0 ? 4 : level == 1 ? 3 : 2;
    if (pose.gape < 0.05f) return;
    for (int row = 0; row < (level == 0 ? 6 : level == 1 ? 4 : 3); ++row) {
        const int n = 52 - row * 4;
        const float depth = sq(1 - row * 0.164f);
        const float flex = pose.grip * (row == 1 ? 1 : row == 0 ? 0.56f : row == 2 ? 0.71f : 0.0f);
        const float curve = 0.53f + 0.84f * flex;
        for (int k = 0; k < n; ++k) {
            const unsigned id = unsigned(1717 + row * 739 + k * 23);
            const float a = tau * (k + (row & 1) * 0.47f + 0.4f * sample(id)) / n + row * 0.18f;
            const Meridian m(a);
            const auto inner = throat(2.65f + row * 5.85f + 1.5f * sample(id + 1), m, pose);
            const Section f = pose.section(inner.depth);
            const Vec3 out = m.radial(f), across = cross(out, f.axis);
            const float r = pose.gape * (0.69f + 0.52f * sample(id + 2)) * (1 - 0.065f * row);
            const float reach = (5.8f + 3.56f * flex + 4.75f * sample(id + 3) + (k % 3 == 0 ? 1.7f : 0)) * (1 - 0.075f * row);
            const float skew = sample(id + 4) * 2.9f - 1.45f;
            const Vec3 base = root + f.p + out * (inner.radius + 1.1f * pose.gape);
            const Vec3 tip = Vec3{0.78f, 0.693f, 0.54f} * ((0.75f + 0.25f * sample(id + 5)) * depth);
            const auto start = std::uint32_t(dst.v.size());
            for (int s = 0; s <= arcs; ++s) {
                const float t = float(s) / arcs;
                const Vec3 q = base - out * (t * reach * pose.gape * (1.29f - 0.29f * t))
                               + f.axis * (t * reach * (curve - 0.85f * t) * pose.gape) + across * (t * skew * pose.gape);
                const Vec3 along = normalize(out * (0.58f * t - 1.29f) + f.axis * (curve - 1.7f * t));
                const Vec3 front = cross(along, across);
                const Vec3 shade = mix(Vec3{0.245f, 0.12f, 0.066f} * depth, tip, sat(1.12f * t));
                const float radius = r * (1.02f - t) * (1.08f - 0.25f * t);
                for (int j = 0; j < sides; ++j) {
                    const float b = tau * j / sides;
                    const Vec3 side = across * std::cos(b) + front * std::sin(b);
                    dst.v.push_back({q + side * radius, normalize(side + along * 0.11f), shade, 0, 0, 0.035f + 0.385f * depth});
                    if (s == 0) continue;
                    const auto i = start + (s - 1) * sides + j, l = start + (s - 1) * sides + (j + 1) % sides;
                    dst.idx.insert(dst.idx.end(), {i, l, l + sides, i, l + sides, i + sides});
                }
            }
        }
    }
}

}  // namespace

// A tile of wind-scoured hide. Wind-polished flakes separated by split, folded
// tissue, with softer transverse creases and grit on their edges. The pigment and
// broad folds come from the actual mesh. This detail stays in the material's UVs.
std::vector<std::uint8_t> makeHide() {
    auto field = [](float x, float y, int nx, int ny, unsigned seed) {
        const float u = x * nx, v = y * ny;
        const int i = int(std::floor(u)), j = int(std::floor(v));
        auto at = [&](int a, int b) {
            return sample((unsigned(a) & (nx - 1)) + (unsigned(b) & (ny - 1)) * 1319 + seed);
        };
        const float tx = sq(u - i) * (3 - 2 * (u - i)), ty = sq(v - j) * (3 - 2 * (v - j));
        return ((1 - tx) * at(i, j) + tx * at(i + 1, j)) * (1 - ty) +
               ((1 - tx) * at(i, j + 1) + tx * at(i + 1, j + 1)) * ty;
    };
    std::vector<std::uint8_t> out(kSkin * kSkin * 4);
    std::vector<float> height(kSkin * kSkin);
    for (int j = 0; j < kSkin; ++j) {
        for (int i = 0; i < kSkin; ++i) {
            float u = float(i) / kSkin, v = float(j) / kSkin;
            const float broad = field(u, v, 8, 4, 754);
            const float mottling = field(u, v, 16, 16, 44246);
            const float grit = field(u, v, 128, 128, 843);
            u += 0.041f * broad + 0.009f * field(u, v, 32, 16, 584) + 0.004f * grit;
            v += 0.054f * field(u, v, 4, 4, 18454) + 0.017f * mottling + 0.002f * grit;
            const float a = field(u, v, 128, 32, 723);
            const float b = field(u + 0.035f * a, v + 0.007f * a, 16, 128, 3451);
            // Distance to the nearest two cells gives branching, tapering cracks.
            const float x = u * 32, y = v * 16;
            float first = 9, second = 9;
            for (int r = int(y) - 1; r <= int(y) + 1; ++r)
                for (int c = int(x) - 1; c <= int(x) + 1; ++c) {
                    const unsigned id = (c & 31) + (r & 15) * 32;
                    const float d = sq(x - c - sample(id)) + sq(y - r - sample(id + 1299));
                    second = std::min(second, std::max(first, d));
                    first = std::min(first, d);
                }
            const float crack = sat(1 - (second - first) * 12) * sat(1.7f * broad + 0.6f * a - 0.37f);
            const float fold = sq(1 - std::abs(2 * b - 1)) * (0.32f + mottling * 0.57f);
            const float groove = sat(1 - 5 * std::abs(a - 0.51f));
            height[j * kSkin + i] = 0.1f * mottling + 0.27f * broad + 0.12f * grit +
                                    0.12f * a - 0.32f * fold - 0.14f * groove - 0.41f * crack;
        }
    }
    for (int j = 0; j < kSkin; ++j) {
        for (int i = 0; i < kSkin; ++i) {
            const int k = j * kSkin + i;
            const float h = height[k], slope = height[j * kSkin + (i + 1) % kSkin] - height[(j + 1) % kSkin * kSkin + i];
            const float g = sample(k + 1551) - 0.5f;
            const float value = 0.761f + 0.72f * h + 0.78f * slope + 0.237f * g;
            out[4 * k] = std::uint8_t(255 * sat(value + 0.03f));
            out[4 * k + 1] = std::uint8_t(255 * sat(value));
            out[4 * k + 2] = std::uint8_t(255 * sat(value + 0.13f * (h - 0.21f)));
            out[4 * k + 3] = 255;
        }
    }
    return out;
}

void Mesh::breach(const Pose& pose, Vec3 root, int level) {
    const int n = kSides >> level;
    const int stride = n + 1;  // split the UV seam
    const auto first = std::uint32_t(v.size());
    std::array<Meridian, kSides + 1> mer;
    for (int i = 0; i < n; ++i) mer[i] = Meridian(tau * i / n);
    mer[n] = mer[0];
    const float gape = pose.gape;
    const auto layer = [&](float distance, float radius, float value, int zone, float texV) {
        // 0 pharynx, 1 lip, 2 hood, 3 body. Sample the centre line before adding local wrinkles.
        const auto f = pose.section(distance);
        for (int i = 0; i <= n; ++i) {
            const Meridian& m = mer[i];
            const float a = m.a, d = distance;
            const Vec3 out = m.radial(f);
            const float u = float(i) / n;
            if (zone == 0) {
                auto h = throat(d, m, pose);
                const auto inner = pose.section(h.depth);
                const Vec3 colour = Vec3{0.033f, 0.011f, 0.007f} + Vec3{0.53f, 0.215f, 0.106f} * h.value;
                const float r = d >= 52 ? 0.0f : h.radius;
                v.push_back({root + inner.p + m.radial(inner) * r, {}, colour, u * 3, texV, 0.014f + 0.26f * h.value, true});
                continue;
            }
            const float face = zone <= 2 ? 1.0f : sat(1 - (d - 9) / 35);
            const float line = 0.31f * std::sin(16 * a + 0.16f * d + 2 * std::sin(3 * a + 0.22f * d)) +
                               0.29f * std::cos(6 * a - 0.19f * d) + 0.23f * std::sin(29 * a - 0.13f * d);
            const float seam = sq(sq(sq(0.5f + 0.5f * std::cos(7 * a + 0.77f * std::sin(3 * a) + 0.026f * d))));
            const float ripple = std::sin(43 * a + 0.071f * d + m.fold * 1.13f);
            const float flute = sq(sq(sat(0.55f + 0.5f * std::sin(21 * a + std::sin(d * 0.17f) - 0.94f * m.fold))));
            // The sliding edges where the tougher dorsal plates meet the softer
            // bands on the underside run lengthwise down either flank.
            const float edge = m.sa - 0.08f * std::sin(0.057f * d + m.ca) - 0.024f * line + 0.14f;
            const float lateral = sat(1 - sq(edge * 10)) * sat((d - 9) / 18);
            const float cord = sat(1 - sq(5 * (edge - 0.09f))) * sat((d - 4) / 17);
            // The mouth puckers into the hood, which stays broad even as the worm
            // burrows. Fold the softer underside under the upper part of the face.
            const float pinch = zone == 1 ? 0.98f - 0.063f * (radius - 29) :
                                zone == 2 ? 0.74f - 0.09f * (radius - 33.2f) :
                                0.21f * sat(1 - (d - 9) / 26);
            const float scale = 1 - (1 - gape) * std::max(0.f, pinch);
            const float lump = 4.1f * sat(1 - sq((d - (pose.age - 1.31f) * 154) / 23)) * sat((pose.age - 1.15f) * 4);
            const float contour = zone == 1 ? 0.0f : face * (m.lip + 0.59f * line - 0.68f * m.cleft);
            const float r = (radius * (1 + face * (m.size - 1)) + contour + (m.fold * 0.24f + m.ridge + line) * (1 - 0.75f * face)
                              + 0.13f * ripple - 0.37f * flute - seam * 0.39f - lateral * 1.86f + cord * 1.64f + lump) * scale;
            const float wobble = 1.1f * std::sin(2 * a + d * 0.081f) + 0.77f * std::sin(6 * a + 0.044f * d);
            const float shift = face * m.overhang + (1 - face) * wobble + m.fold * 0.25f + 0.23f * line;
            const float tuck = (1 - gape) * face;
            const Vec3 p = f.p + out * std::max(0.12f, r) + f.axis * (shift * (1 - 0.66f * tuck) + (4 - 9 * m.cleft) * tuck);
            const float tone = value * (1.0f + 0.054f * line + 0.041f * ripple + 0.05f * m.ridge - 0.09f * seam
                                        - face * m.cleft * 0.34f - 0.54f * lateral + 0.09f * cord - 0.059f * flute);
            const Vec3 sand = mix({0.84f, 0.56f, 0.314f}, {1.0f, 0.815f, 0.532f}, sat(0.55f + 0.36f * m.sa + 0.19f * line));
            const Vec3 pigment = zone == 1 ? Vec3{0.427f, 0.191f, 0.115f} : mix({0.41f, 0.238f, 0.133f}, sand, sat(value * 1.47f));
            const auto colour = pigment * (tone * (1.245f + 0.099f * m.sa));
            v.push_back({root + p, {}, colour, u * 3 + 0.001f * d, texV + m.fold * 0.007f, 0.075f, true});
        }
    };
    for (int j = 40 >> level; j >= 0; --j) {
        const float d = j * 1.3f * float(1 << level);
        layer(d, 0, 0, 0, -d / 61);
    }
    // Thin dark inner edge, a groove where the membrane attaches, then
    // the overhanging sand-worn brow, bevelled on its outer face.
    layer(-1.25f, 29.0f, 0.64f, 1, 0.025f);
    layer(-1.8f, 30.2f, 0.8f, 1, 0.045f);
    layer(-1.5f, 31.7f, 0.69f, 1, 0.066f);
    layer(-1.1f, 32.7f, 0.39f, 1, 0.09f);
    layer(-2.2f, 33.2f, 0.63f, 2, 0.105f);
    layer(-3.2f, 34.6f, 0.9f, 2, 0.136f);
    layer(-3.15f, 35.8f, 1.07f, 2, 0.157f);
    layer(-2.7f, 36.3f, 0.98f, 2, 0.17f);
    layer(-0.2f, 37.2f, 0.98f, 2, 0.20f);
    layer(2.6f, 37.7f, 0.91f, 2, 0.23f);
    layer(4.5f, 37.9f, 0.85f, 2, 0.259f);
    layer(5.3f, 37.5f, 0.72f, 2, 0.269f);
    layer(6.6f, 37.9f, 0.91f, 2, 0.288f);
    layer(8.9f, 38.2f, 0.93f, 2, 0.313f);
    // Each broad scute ends in a raised rim over a dark flexible fold. Narrow secondary
    // growth ridges and different plate widths keep the flank readable at playing distance.
    constexpr float x[] = {0, 0.06f, 0.13f, 0.17f, 0.23f, 0.31f, 0.41f, 0.53f, 0.7f, 0.8f, 0.87f, 0.94f};
    constexpr float r[] = {1.04f, 0.96f, -1.11f, -1.06f, -0.27f, 0.52f, 0.37f, 0.64f, 0.81f, 0.46f, 0.93f, 1.29f};
    constexpr float t[] = {0.94f, 0.73f, 0.32f, 0.49f, 0.78f, 0.95f, 0.89f, 0.93f, 1.0f, 0.85f, 0.97f, 1.03f};
    float s = 9.7f;
    for (int j = 0; j < 17; ++j) {
        if (pose.section(s).p.y < -47 && s > 62) break;
        const float pitch = 14.2f + 7.9f * sample(301 + j) + (j < 2 ? 1 : 0);
        const float hue = 0.96f + 0.12f * sample(344 + j);
        for (int k = 0; k < 12; ++k) {
            if (level >= 1 && (k == 1 || k == 3 || k == 5 || k == 7 || k == 8 || k == 10)) continue;
            if (level >= 2 && (k == 6 || k == 11)) continue;
            const float d = s + x[k] * pitch;
            const float radius = 30.6f + 6.4f * sat((84 - d) / 73) + 0.65f * std::sin(0.087f * d);
            layer(d, radius + r[k], t[k] * hue, 3, 0.34f + (d - 9.7f) / 64);
        }
        s += pitch;
    }
    const auto last = std::uint32_t(v.size());
    const auto strideU = std::uint32_t(stride);
    for (std::uint32_t offset = first; offset < last; offset += strideU) {
        for (int i = 0; i < n; ++i) {
            const auto p = offset + i;
            const Vec3 tangent = v[offset + (i + 1) % n].p - v[offset + (i + n - 1) % n].p;
            const Vec3 longitudinal = v[offset + strideU < last ? p + strideU : p].p - v[offset > first ? p - strideU : p].p;
            v[p].n = normalize(cross(longitudinal, tangent));
            if (offset + strideU < last)
                idx.insert(idx.end(), {p, p + strideU, p + strideU + 1, p, p + strideU + 1, p + 1});
        }
        v[offset + n].n = v[offset].n;
    }
    teeth(*this, pose, root, level);
}

namespace {
// Terrain crust and scraps have hard edges, unlike the skin.
void facet(Mesh& dst, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 colour, bool sand = false) {
    const auto i = std::uint32_t(dst.v.size());
    const Vec3 n = normalize(cross(b - a, c - a) + cross(c - a, d - a));
    for (Vec3 p : {a, b, c, d}) dst.v.push_back({p, n, colour, p.x / 47, p.z / 47, sand ? 0.02f : 0.36f, sand});
    dst.idx.insert(dst.idx.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
}

// Low, fractured wedges of wind-packed sand. The points in a shared seam use
// the same noise seed on each side so the crack itself can be opened up.
void heave(Mesh& dst, unsigned seed, float age, float strength, Vec3 centre, float radius) {
    if (strength <= 0) return;
    constexpr int n = 39;
    const float rupture = sat((age - 0.08f) * 5.2f);
    const float roll = sat((age - 0.24f) * 2.4f);
    for (int i = 0; i < n; ++i) {
        const unsigned id = seed + i * 367u;
        const float h = strength * (1.3f + 6.3f * sample(id));
        const float split = strength * (0.002f + 0.098f * sq(sample(id + 7)));
        const Vec3 base = Vec3{1.12f, 0.88f, 0.55f} * (0.89f + 0.21f * sample(id + 41));
        Vec3 edges[2][6];
        for (int j = 0; j < 2; ++j) {
            const int corner = (i + j) % n;
            const unsigned key = seed + corner * 2591u;
            const float a = tau * (corner + 0.54f * sample(key) + (j ? -split : split)) / n;
            const float w = radius * (0.86f + 0.25f * sample(key + 1));
            const Vec3 dir{std::cos(a), 0, std::sin(a)};
            const Vec3 side{-dir.z, 0, dir.x};
            const float depth = 1.4f + 4.6f * roll;
            const float height = h * (0.65f + 0.65f * sample(key + 2));
            const float spread = 0.49f + 0.83f * sample(key + 3);
            const float u = w * (0.3f + 0.64f * rupture);
            const float b = 4.8f * (sample(key + 4) - 0.5f);
            const float sink = (1 - strength) * (3 + sample(id + 6) * 8);
            auto at = [&](float r, float y, float lateral) { return centre + dir * r + Vec3{0, y - sink, 0} + side * lateral; };
            edges[j][0] = at(u * 0.79f, -depth, 0);
            edges[j][1] = at(u, height * 0.54f, 0);
            edges[j][2] = at(u + 3 * spread, height, b);
            edges[j][3] = at(u + 7 * spread, height * 0.68f, b * -0.63f);
            edges[j][4] = at(u + 12 * spread, height * 0.26f, b);
            edges[j][5] = at(u + 20 * spread, -1.5f, b * 1.4f);
        }
        constexpr float tint[] = {0.52f, 0.92f, 1.06f, 1.0f, 0.98f};
        for (int k = 0; k < 5; ++k) {
            const auto a = edges[0][k], b = edges[1][k], c = edges[1][k + 1], d = edges[0][k + 1];
            facet(dst, a, b, c, d, base * tint[k], true);
            const Vec3 down{0, h + 4, 0};
            facet(dst, a, d, d - down, a - down, base * 0.52f, true);
            facet(dst, c, b, b - down, c - down, base * 0.43f, true);
        }
    }
}

void sheet(Mesh& dst, Vec3 p, Vec3 x, Vec3 y, Vec3 z, Vec3 colour) {
    const Vec3 a = p - x - y, b = p + x - y, c = p + x + y, d = p - x + y;
    facet(dst, a + z, b + z, c + z, d + z, colour);
    facet(dst, d - z, c - z, b - z, a - z, colour * 0.56f);
    facet(dst, a - z, b - z, b + z, a + z, colour * 0.83f);
    facet(dst, b - z, c - z, c + z, b + z, colour * 0.78f);
    facet(dst, c - z, d - z, d + z, c + z, colour * 0.83f);
    facet(dst, d - z, a - z, a + z, d + z, colour * 0.78f);
}
}  // namespace

void Mesh::rupture(const Strike& strike, float age, Vec3 root) {
    const float initial = sat(age * 9.0f) * sat((2.96f - age) * 1.63f);
    const float dive = sat((age - 2.22f) * 4.7f) * sat((3.57f - age) * 1.4f);
    heave(*this, strike.seed, age, initial * (1 - 0.25f * sat(1.7f * (age - 0.36f))), root, 32);
    heave(*this, strike.seed ^ 52377u, age - 2.19f, dive, root + strike.dir * 105, 30);
}

void Mesh::wreckage(const Strike& strike, float age, Vec3 root, Vec3 paint, bool infantry) {
    if (infantry || !strike.visibleVictim || age < kImpact || age > kImpact + 0.68f) return;
    const Pose p = pose(strike, age);
    for (unsigned j = 0; j < 11; ++j) {
        const auto id = strike.seed + 199u * j;
        const float birth = kImpact + 0.145f * sample(id);
        const float t = age - birth;
        if (t <= 0 || t >= 0.53f) continue;
        const auto release = pose(strike, birth);
        const auto f = release.section(0);
        const float a = j * 2.4f + sample(id + 4) * 0.75f;
        const Vec3 dir = f.side * std::cos(a) + f.crown * std::sin(a);
        const Vec3 vel = dir * (55 + 42 * sample(id + 2)) + f.axis * (72 + 105 * sample(id + 3)) + Vec3{0, 27, 0};
        const Vec3 ballistic = release.prey(8) + dir * 4 + f.crown * 5 + vel * t - Vec3{0, 112 * t * t, 0};
        const float drag = sat((t - 0.075f) / 0.35f);
        const auto throat = p.section(48 * drag);
        const Vec3 at = root + mix(ballistic, throat.p, drag * drag * (3 - 2 * drag));
        const float pitch = 13 * t + a, yaw = 23 * t + a;
        const Vec3 x = f.side * std::cos(yaw) + f.crown * std::sin(yaw);
        const Vec3 y = cross(f.axis, x) * std::cos(pitch) + f.axis * std::sin(pitch);
        const Vec3 z = cross(x, y);
        const float k = (0.73f + 0.37f * sample(id + 9)) * sat(t * 40) * (1 - 0.7f * drag);
        const auto metal = Vec3{0.42f, 0.38f, 0.34f} * (1 - 0.65f * drag);
        if (j % 4 == 0) {
            // Rim with a black rubber surround, bright edges and a recessed hub.
            for (int i = 0; i < 10; ++i) {
                auto spoke = [&](int n) { return x * std::cos(tau * n / 10) + y * std::sin(tau * n / 10); };
                const Vec3 a0 = spoke(i) * (3.4f * k), a1 = spoke(i + 1) * (3.4f * k);
                const Vec3 d = z * (1.66f * k);
                facet(*this, at + a0 - d, at + a1 - d, at + a1 + d, at + a0 + d, metal * (i % 2 ? 0.21f : 0.32f));
                for (int back = 0; back < 2; ++back) {
                    const Vec3 b = back ? a1 : a0, c = back ? a0 : a1;
                    const Vec3 hub = back ? at - d : at + d;
                    facet(*this, hub + b, hub + c, hub + c * 0.62f, hub + b * 0.62f, metal * 0.25f);
                    facet(*this, hub + b * 0.62f, hub + c * 0.62f, hub + c * 0.19f, hub + b * 0.19f, metal);
                }
            }
        } else {
            const bool panel = j % 3 == 1;
            const Vec3 tint = panel ? paint * (1 - 0.6f * drag) : metal;
            sheet(*this, at, x * (k * (panel ? 4.2f : 3.3f)), y * (k * (panel ? 2.5f : 0.68f)), z * (k * 0.48f), tint);
            sheet(*this, at + y * (k * (panel ? 1.68f : 0.21f)), x * (k * 3.8f), y * (k * 0.36f), z * (k * 0.82f), metal * 0.52f);
        }
    }
}

}  // namespace d2k::render3d::sandworm
