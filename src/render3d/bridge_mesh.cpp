#include "render3d/bridge_mesh.hpp"

#include "render/crossings.hpp"
#include "render3d/terrain.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::render3d {
namespace {
namespace cr = render::crossings;

// Material numbers travel on the negative half of TerrainVertex::sun. A face
// has one material on all its vertices. Positive values keep their usual
// baked visibility. Deck faces use the same tags as the Enhanced bake.
enum Surface { Web = 1, Iron, Rust, Trim, Sandstone, Lamp, Scar, Ashlar, Coping };

struct SpanBuilder {
    const cr::Span& span;
    BridgeMesh& out;
    std::vector<TerrainVertex>& verts;
    float run, width, start, slope;

    // The full-size Harvester measures 48.125 px across at the wheels.
    // Include a service strip in the two blocked support cells. A vehicle
    // centred on the last lane has just under 2 px clearance at the kerb.
    static constexpr float ledge = 10.f;

    // Longitudinal distance, height relative to the deck, transverse distance.
    Vec3 point(float u, float h, float v) const {
        const float y = start + u * slope + h;
        if (span.vertical) return {span.x * 32.f + width - v, y, span.y * 32.f + u};
        return {span.x * 32.f + u, y, span.y * 32.f + v};
    }
    void face(int tag, bool both, Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
        const auto i = std::uint32_t(verts.size());
        const auto n = normalize(cross(b - a, c - a));
        for (auto v : {a, b, c, d}) verts.push_back({v.x, v.y, v.z, n.x, n.y, n.z, -float(tag)});
        out.close.insert(out.close.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
        if (both) out.distant.insert(out.distant.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
    }
    // A pitched member. The different top tag lets the wheels roll over a
    // worn drive surface with a dark steel lip and a closed underside.
    void beam(int tag, float a, float b, float l, float r, float low, float high, bool both = true, float rise = 0.f, int top = 0,
              float rakeStart = 0, float rakeEnd = 0) {
        const auto A = point(a, low, l), B = point(a + rakeStart, low, r);
        const auto C = point(b + rakeEnd, low + rise, r), D = point(b, low + rise, l);
        const Vec3 dy{0, high - low, 0};
        face(top ? top : tag, both, A + dy, B + dy, C + dy, D + dy);
        face(tag, both, A, D, C, B);
        face(tag, both, A, B, B + dy, A + dy);
        face(tag, both, D, D + dy, C + dy, C);
        face(tag, both, A, A + dy, D + dy, D);
        face(tag, both, B, C, C + dy, B + dy);
    }

    void roadway() {
        for (int i = 0; i < span.length; ++i) {
            const float a = i * 32.f, b = a + 32.f;
            const int axis = span.vertical ? cr::kVertical : cr::kMetal;
            const bool startTorn = i == 0 && span.brokenStart;
            const bool endTorn = i + 1 == span.length && span.brokenEnd;
            const int cap = i == 0 ? (startTorn ? 12 : 4) : i + 1 == span.length ? (endTorn ? 16 : 8) : 0;
            if (!startTorn && !endTorn) {
                beam(Web, a, b, 0, width, -3.2f, 0, true, 0, axis + cap);
                continue;
            }
            // The explosion cuts the joists long after peeling back the top
            // plates. Preserve the centre of the last passable cell and keep
            // every bent end inside it. The two banks failed in different ways.
            constexpr float breaks[2][4][2] = {{{12, 14}, {10, 4}, {8, 11}, {15, 13}}, {{7, 4}, {10, 11}, {14, 8}, {6, 9}}};
            for (int lane = 0; lane < span.width; ++lane) {
                const int cell = span.vertical ? span.x + span.width - lane - 1 : span.y + lane;
                const bool reverse = (cell & 1) != 0;
                for (int j = 0; j < 4; ++j) {
                    const int part = reverse ? 3 - j : j;
                    const float l = lane * 32.f + j * 8.f, r = l + 8.f;
                    const auto& pair = breaks[startTorn ? 0 : 1][part];
                    const float cut[] = {pair[reverse], pair[!reverse]};
                    beam(Scar, startTorn ? a + cut[0] : a, endTorn ? b - cut[0] : b, l, r, -3.28f, 0, true, 0, axis + cap,
                         startTorn ? cut[1] - cut[0] : 0, endTorn ? cut[0] - cut[1] : 0);
                }
                const float v = lane * 32.f;
                const auto bent = [&](float strip, float thick, float reach, float drop, float rib, Surface mat) {
                    const float l = v + (reverse ? 32.f - strip - thick : strip), r = l + thick;
                    if (reverse) {
                        reach += rib;
                        rib = -rib;
                    }
                    if (startTorn)
                        beam(mat, a + reach, a + 17.f, l, r, -2.95f - drop, -1.02f - drop, true, drop, 0, rib);
                    else
                        beam(mat, b - 17.f, b - reach, l, r, -2.95f, -1.02f, true, -drop, 0, 0, -rib);
                };
                if (startTorn) {
                    bent(1.f, 4.7f, 4.3f, 10.4f, -2.f, Iron);
                    bent(6.f, 1.6f, 1.2f, 2.4f, .8f, Rust);
                    bent(23.f, 5.2f, 2.5f, 3.8f, 3.7f, Iron);
                } else {
                    bent(9.f, 2.2f, 2.4f, 1.7f, .4f, Rust);
                    bent(14.f, 6.7f, 5.6f, 13.4f, -4.f, Iron);
                    bent(28.f, 1.7f, 1.1f, 4.8f, .8f, Rust);
                }
            }
        }
        // The two transverse end plates anchor the raised roadway on the rock.
        for (int end = 0; end < 2; ++end) {
            if (end ? span.brokenEnd : span.brokenStart) continue;
            const float a = end ? run - 13.f : .2f;
            beam(Iron, a, a + 12.8f, -ledge - 4.7f, width + ledge + 4.7f, -12.f, -.15f);
            beam(Trim, a + 5.3f, a + 6.6f, -ledge - 3.2f, width + ledge + 3.2f, -.3f, .29f, false);
        }
    }

    void truss(bool right) {
        const float v = right ? width + ledge + 2.45f : -ledge - 2.45f;
        const float a = span.brokenStart ? (right ? 13.f : 7.f) : 5.f;
        const float b = run - (span.brokenEnd ? (right ? 4.7f : 11.f) : 5.f);
        // The small overlap with the web seals the joint. Bridge local
        // width runs westward when the span runs north to south.
        const int axis = span.vertical ? cr::kVertical : cr::kMetal;
        const int side = (right != span.vertical) ? 2 : 1;
        const float l = right ? width : -ledge - .18f;
        beam(Web, span.brokenStart ? a : 0.f, span.brokenEnd ? b : run, l, l + ledge + .18f, -3.2f, 0.f, true, 0.f, axis + side);
        // Rolled upper and lower flanges with an open cross-braced web.
        beam(Web, a, b, v - 2.36f, v + 2.36f, -3.10f, .98f);
        beam(Trim, a, b, v - 1.92f, v + 1.92f, .87f, 1.39f, false);
        beam(Rust, a + .33f, b - .33f, v - 1.76f, v + 1.76f, -10.16f, -8.45f);
        const int bays = std::max(2, int((b - a) / 18.f + .5f));
        for (int j = 0; j <= bays; ++j) {
            const float u = a + (b - a) * float(j) / float(bays);
            const bool post = j % 2 == 0 || j == bays;
            beam(Iron, u - 1.25f, u + 1.25f, v - 1.29f, v + 1.29f, -9.93f, 1.30f, post);
            if (j < bays) {
                const float end = a + (b - a) * float(j + 1) / float(bays);
                beam(Rust, u + .67f, end - .67f, v - .94f, v + .94f, post ? -9.12f : -3.63f, post ? -7.47f : -1.98f, false,
                     post ? 5.49f : -5.49f);
            }
            if (!post) continue;
            const bool outer = j == 0 || j == bays;
            if ((j == 0 && span.brokenStart) || (j == bays && span.brokenEnd)) continue;
            beam(Web, u - 1.59f, u + 1.59f, v - 1.41f, v + 1.41f, 1.29f, 6.23f, outer);
            beam(Iron, u - 2.03f, u + 2.03f, v - 1.75f, v + 1.75f, 5.75f, 7.09f, outer);
            beam(outer ? Lamp : Trim, u - 1.67f, u + 1.67f, v - 1.42f, v + 1.42f, 7.07f, 7.71f, outer);
        }
        const float ra = span.brokenStart ? a + 20.f : a;
        const float rb = span.brokenEnd ? b - 20.f : b;
        beam(Rust, ra, rb, v - .96f, v + .96f, 4.66f, 5.73f);
        beam(Trim, ra, rb, v - .58f, v + .58f, 5.67f, 5.91f, false);
        if (span.brokenStart) {
            const float dy = right ? -6.4f : 4.6f;
            beam(Rust, a, ra, v - .96f, v + .96f, 4.66f + dy, 5.73f + dy, true, -dy);
        }
        if (span.brokenEnd) {
            beam(Rust, rb, b, v - .96f, v + .96f, 4.66f, 5.73f, true, right ? 2.35f : -4.1f);
        }
    }

    // Dressed stone over the canyon. The barrel vault is a series of
    // wedges in the length-height plane extruded across the whole road.
    void course(int tag, float l, float r, float x0, float x1, float lo0, float lo1, float hi0, float hi1, bool both) {
        const auto a = point(x0, lo0, l), b = point(x0, lo0, r);
        const auto c = point(x1, lo1, r), d = point(x1, lo1, l);
        const Vec3 dy0{0, hi0 - lo0, 0}, dy1{0, hi1 - lo1, 0};
        face(tag, both, a + dy0, b + dy0, c + dy1, d + dy1);
        face(tag, both, a, d, c, b);
        face(tag, both, a, b, b + dy0, a + dy0);
        face(tag, both, d, d + dy1, c + dy1, c);
        face(tag, both, a, a + dy0, d + dy1, d);
        face(tag, both, b, c, c + dy1, b + dy0);
    }

    void stonework(bool ravine) {
        // Six tiles long, one playable tile across. Wrap the contact strip
        // into the two side tiles, so it has the same width as the iron span.
        for (int i = 0; i < span.length; ++i) {
            const float a = std::max(13.f, i * 32.f), b = std::min(run - 13.f, (i + 1) * 32.f);
            beam(Ashlar, a, b, -ledge, 0, -6, 0, true, 0, 10 + i);
            beam(Ashlar, a, b, 0, width, -6, 0, true, 0, 16 + i);
            beam(Ashlar, a, b, width, width + ledge, -6, 0, true, 0, 22 + i);
        }
        for (const float v : {-ledge - 1.96f, width + ledge + 1.96f}) {
            beam(Ashlar, 14, run - 14, v - 1.9f, v + 1.9f, -5.7f, 2.1f);
            beam(Coping, 14.4f, run - 14.4f, v - 1.95f, v + 1.95f, 1.9f, 2.8f);
            beam(Rust, 16, run - 16, v - 2.12f, v + 2.12f, -4.1f, -2.8f, false);
            beam(Coping, 33, run - 33, v - 2.74f, v + 2.74f, -7.f, -5.7f, true);
            for (float x : {26.f, 48.f, run * .5f, run - 48.f, run - 26.f}) {
                beam(Ashlar, x - 2.2f, x + 2.2f, v - 1.95f, v + 1.95f, 2.8f, 4.7f, false);
                beam(Trim, x - 1.88f, x + 1.88f, v - 1.93f, v + 1.93f, 4.65f, 5.14f, false);
                if (x != run * .5f) {
                    const float outside = v < 0 ? v - 1.05f : v + 1.05f;
                    beam(Web, x - 1.62f, x + 1.62f, outside - 1.06f, outside + 1.06f, 2.4f, 4.43f, false);
                    beam(Lamp, x - 1.12f, x + 1.12f, outside - 1.12f, outside + 1.12f, 3.21f, 3.96f, false);
                }
            }
        }
        if (!ravine) return;
        // Deep springers reach below the sand. The top of the arch always
        // leaves room for the slightly pitched six-panel roadway above.
        const float middle = run * .5f;
        const float bottom = -std::max(start, start + run * slope) - 4.f;
        constexpr float radius = 48.f, rim = 7.f;
        for (const float x : {middle - radius - 10.f, middle + radius + 10.f}) {
            beam(Ashlar, x - 10.f, x + 10.f, -11.8f, width + 11.8f, bottom, -5.9f);
            beam(Coping, x - 11.2f, x + 11.2f, -13.1f, width + 13.1f, bottom, bottom + 11.f);
            for (const float z : {-43.f, -26.f, -13.f})
                beam(Coping, x - 10.4f, x + 10.4f, -12.6f, width + 12.6f, z, z + 1.68f, false);
            for (const float v : {-12.4f, width + 12.4f}) {
                beam(Ashlar, x - 4.8f, x + 4.8f, v - 2.1f, v + 2.1f, bottom, -7.2f);
                beam(Trim, x - 5.3f, x + 5.3f, v - 2.42f, v + 2.42f, -10.4f, -8.7f, false);
            }
        }
        // A continuous dark lining under individual projecting stones keeps
        // the joints closed at oblique angles. The lining is the far LOD.
        constexpr int count = 15;
        const auto underside = [](float d) { return -15.f - 28.f * d * d; };
        for (int j = 0; j < count; ++j) {
            const float t0 = 2.f * j / count - 1.f, t1 = 2.f * (j + 1) / count - 1.f;
            const float x0 = middle + radius * t0, x1 = middle + radius * t1;
            const float z0 = underside(t0), z1 = underside(t1);
            course(Ashlar, -11.7f, width + 11.7f, x0, x1, z0, z1, -5.9f, -5.9f, true);
            const bool key = j == count / 2;
            const float cap = key ? 14.15f : 13.41f;
            course(key ? Trim : Coping, -cap, width + cap, x0 + .19f, x1 - .19f, z0 - .52f, z1 - .52f, z0 + rim, z1 + rim, false);
        }
    }

    void foundations() {
        // Tapered stone feet capped by a transverse steel lintel at both
        // abutments and at regular intervals on a long crossing.
        const int cuts = std::max(1, int(run / 104.f + .5f));
        for (int j = 0; j <= cuts; ++j) {
            if ((!j && span.brokenStart) || (j == cuts && span.brokenEnd)) continue;
            const float inset = std::min(run * .25f, 27.f);
            const float u = inset + float(j) / float(cuts) * (run - 2 * inset);
            beam(Iron, u - 5, u + 5, -ledge - 5.3f, width + ledge + 5.3f, -12.02f, -3.09f);
            beam(Rust, u - 5.22f, u + 5.22f, -ledge - 5.55f, width + ledge + 5.55f, -12.87f, -11.65f);
            const float bottom = -std::max(15.f, start + u * slope + 3.f);
            for (float v : {-2.6f, width + 2.6f}) {
                beam(Sandstone, u - 4.34f, u + 4.34f, v - 4.9f, v + 4.9f, bottom, -12.08f);
                beam(Iron, u - 4.77f, u + 4.77f, v - 5.5f, v + 5.5f, bottom, bottom + 6.f, false);
            }
        }
    }
};
} // namespace

void BridgeMesh::build(const std::vector<std::uint8_t>& codes, int w, int h, int sub, const std::vector<float>& road,
                       std::vector<TerrainVertex>& vertices, const std::vector<std::uint8_t>& drive) {
    close.clear();
    distant.clear();
    bed.clear();
    const int stride = w * sub + 1;
    if (codes.empty() || sub != 8 || road.size() != std::size_t(stride) * (h * sub + 1) || vertices.size() != road.size()) return;
    for (const auto& span : cr::spans(codes, w, h)) {
        if (!(codes[std::size_t(span.y) * w + span.x] & cr::kRaised)) continue;
        const int before = span.vertical ? span.x : span.y;
        const bool stone = span.code == 16;
        if (span.length < 3 || (!stone && span.code < cr::kMetal) || !before || before + span.width >= (span.vertical ? w : h))
            continue;
        const int n = span.length * sub, m = span.width * sub;
        const float run = 4.f * n;
        auto at = [&](int i, int j) {
            return std::uint32_t((span.y * sub + (span.vertical ? i : j)) * stride + span.x * sub + (span.vertical ? j : i));
        };
        // Take two inboard samples. A broken end drops steeply over its last few vertices.
        const float a = road[at(4, m / 2)], b = road[at(n - 4, m / 2)];
        const float slope = (b - a) / (run - 32.f);
        SpanBuilder builder{span, *this, vertices, run, float(m * 4), a - slope * 16.f, slope};
        if (stone) {
            // Map authors can put this kit on a flat plateau. Only cut an
            // opening where the dry floor is low at both mouths.
            const float clearance = std::min(a, b) - std::max(road[at(n / 2, -sub)], road[at(n / 2, m + sub)]);
            builder.stonework(clearance > 45.f);
            if (clearance <= 45.f) continue;
        } else {
            builder.roadway();
            builder.truss(false);
            builder.truss(true);
            builder.foundations();
        }

        // Leave the actual heightfield alone. In the draw grid the passable
        // causeway becomes a dry bed beneath the road. Taper to the two rock
        // banks and to the outer support tiles, including the torn ends.
        const int border = stone ? sub : 6;
        for (int i = 1; i < n; ++i) {
            const float bank = std::min(span.brokenStart ? 1.f : float(i - 1) / 5.f, span.brokenEnd ? 1.f : float(n - i - 1) / 5.f);
            const float fade = stone ? std::clamp((float(std::min(i, n - i)) - 9.f) / 4.f, 0.f, 1.f) : std::clamp(bank, 0.f, 1.f);
            for (int j = -border + 1; j < m + border; ++j) {
                // Some supports sit on a driveable part of the bank. Keep
                // that ground visible under vehicles beside the steelwork.
                if (drive.size() == codes.size() && (j <= 0 || j >= m)) {
                    auto support = [&](int u) {
                        const int v = j <= 0 ? -1 : span.width;
                        const int x = span.x + (span.vertical ? v : u), y = span.y + (span.vertical ? u : v);
                        return drive[std::size_t(y) * w + x];
                    };
                    if (support(i / sub) || support((i - 1) / sub)) continue;
                }
                const auto k = at(i, j);
                const float taper = std::clamp(float(border - std::max(-j, j - m)) / 3.f, 0.f, 1.f);
                const float amount = fade * taper;
                if (amount <= 0.f) continue;
                auto& v = vertices[k];
                const float sand = .4f + .2f * std::sin(v.x * .12f + v.z * .055f);
                const float z = road[k] + (std::min(sand, road[k]) - road[k]) * amount;
                v.y = z;
                bed.push_back({k, z, 0, 1, 0});
            }
        }
    }
    for (auto& b : bed) {
        const auto k = b.index;
        const auto n = normalize(Vec3{vertices[k - 1].y - vertices[k + 1].y, 8.f, vertices[k - stride].y - vertices[k + stride].y});
        b.nx = n.x;
        b.ny = n.y;
        b.nz = n.z;
    }
    applyBed(vertices);
}

void BridgeMesh::applyBed(std::vector<TerrainVertex>& vertices) const {
    for (const auto& b : bed) {
        auto& v = vertices[b.index];
        v.y = b.y;
        v.nx = b.nx;
        v.ny = b.ny;
        v.nz = b.nz;
    }
}
} // namespace d2k::render3d
