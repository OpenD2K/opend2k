// Wildlife (render/wildlife.hpp): the four animals' meshes, built from their pose channels every frame with the
// modelling kit of render/wildlife_mesh.hpp. Our own designs - generic desert animals (a jerboa-like hopping mouse,
// a buzzard-like hawk, a small bat, a pale desert scorpion), nothing taken from films, book covers or other games.
// Units: world px in the animal's own frame (x forward, y up, z to its right), the origin on the ground under it.

#include "render/wildlife.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::render {

namespace {

using namespace wild;
using Critter = Wildlife::Critter;
using State = Wildlife::State;

Paint paint(Rgb c, float gloss = 0.06f) { return Paint{c, gloss}; }

// ---- the hopping mouse ----------------------------------------------------------------------------------------------
// About 5 px from nose to rump, a 7 px tail, ears to ~4.5 px: sandy grey-buff above, white below, a dark and white
// flag at the tail's end, large dark eyes.
void poseMouse(const Critter& c, WildMesh& out, float detail) {
    Builder b(out, detail);
    const float* ch = c.ch;
    const std::uint32_t seed = c.seed;
    // (A shade darker and greyer than the sand: a mouse of the sand's own colour is invisible from a battlefield's
    // height. The white underside and hip stripe, the dark eyes and the black-and-white flag mark it.)
    const Rgb fur{0.64f, 0.53f, 0.40f}, furDark{0.43f, 0.34f, 0.25f}, white{0.98f, 0.96f, 0.92f}, earOut{0.58f, 0.47f, 0.37f},
        earIn{0.88f, 0.64f, 0.56f}, pink{0.84f, 0.57f, 0.53f}, eye{0.035f, 0.028f, 0.024f}, pale{0.91f, 0.85f, 0.74f},
        tailC{0.72f, 0.61f, 0.46f}, flagDark{0.13f, 0.10f, 0.09f}, flagTip{0.98f, 0.97f, 0.94f};

    const float sq = ch[Wildlife::kSquash];
    const float kLen = 1.0f - 0.13f * sq, kRad = 1.0f + 0.085f * sq;
    // Burrowing / emerging: the whole animal slides along its slanted body into / out of the ground.
    V3 root{0, 0, 0};
    if (c.sink > 0) {
        if (c.state == State::Emerge) root = V3{-1.7f * c.sink, -4.9f * c.sink, 0};
        else root = V3{3.0f * c.sink, -8.0f * c.sink, 0};  // (deep enough for the whole tail to follow)
    }
    const V3 hip = root + V3{ch[Wildlife::kHipX], ch[Wildlife::kHipH], 0};
    const Xf spine = Xf::at(hip) * Xf::pitch(ch[Wildlife::kBodyPitch]);

    // Body: rump, the big haunches, belly, chest, neck.
    {
        Node nd[7] = {{{-1.0f, 0.04f, 0}, 0.30f, 0.30f, 0.28f},  {{-0.58f, 0.12f, 0}, 1.00f, 0.98f, 0.86f},
                      {{0.18f, 0.20f, 0}, 1.26f, 1.20f, 1.02f},  {{0.98f, 0.14f, 0}, 1.17f, 1.08f, 0.95f},
                      {{1.68f, 0.04f, 0}, 0.98f, 0.90f, 0.84f},  {{2.2f, 0.0f, 0}, 0.78f, 0.72f, 0.68f},
                      {{2.6f, 0.0f, 0}, 0.5f, 0.48f, 0.46f}};
        for (Node& n : nd) {
            n.p.x *= kLen;
            n.p = spine.pt(n.p);
            n.w *= kRad, n.up *= kRad, n.dn *= kRad;
        }
        b.tube(nd, 7, b.lod(18, 7), b.lod(18, 7), spine.ey, false, [&](float t, float ca, float sa) {
            // white from the belly up to a line that rises at the chest and throat; a darker band along the spine
            const float line = mixf(0.1f, 0.3f, smooth(0.5f, 0.95f, t)) + 0.05f * noise2(t * 9.0f, sa * 2.0f, seed);
            const float wb = smooth(line + 0.13f, line - 0.1f, ca);
            const float dorsal = smooth(0.72f, 1.0f, ca) * (0.7f - 0.35f * smooth(0.7f, 1.0f, t));
            const float mot = 1.0f + 0.10f * noise2(t * 17.0f + sa * 4.1f, ca * 6.0f + sa * 2.3f, seed + 7);
            Rgb col = mix(mix(fur, furDark, dorsal) * mot, white, wb);
            // a pale stripe across the hip, as on many jerboas
            col = mix(col, white, 0.75f * (1.0f - wb) * bump((t - 0.12f) / 0.22f) * smooth(0.1f, 0.5f, std::abs(sa)) * smooth(0.85f, 0.3f, ca));
            return paint(col, 0.08f);
        });
    }

    // Head: level whatever the body does (the eyes stay steady), turned by the look channels.
    const V3 neck = spine.pt({2.5f * kLen, 0.1f, 0});
    const Xf head = Xf::at(neck) * Xf::yaw(ch[Wildlife::kHeadYaw]) * Xf::pitch(ch[Wildlife::kHeadPitch]);
    {
        Node nd[6] = {{{-0.72f, 0.04f, 0}, 0.30f, 0.30f, 0.30f}, {{-0.26f, 0.13f, 0}, 0.81f, 0.77f, 0.65f},
                      {{0.30f, 0.11f, 0}, 0.81f, 0.71f, 0.60f},  {{0.80f, 0.0f, 0}, 0.57f, 0.49f, 0.45f},
                      {{1.12f, -0.09f, 0}, 0.35f, 0.31f, 0.28f}, {{1.3f, -0.13f, 0}, 0.16f, 0.15f, 0.14f}};
        for (Node& n : nd) n.p = head.pt(n.p);
        b.tube(nd, 6, b.lod(15, 6), b.lod(16, 7), head.ey, false, [&](float t, float ca, float sa) {
            const float wb = smooth(0.22f, -0.12f, ca - 0.25f * smooth(0.55f, 0.9f, t));  // white cheeks, chin and muzzle
            const float crown = smooth(0.55f, 1.0f, ca) * 0.5f;
            Rgb col = mix(mix(fur, furDark, crown), white, wb);
            // a pale ring round the eye
            const float er = (t - 0.47f) * (t - 0.47f) * 30.0f + (ca - 0.38f) * (ca - 0.38f) * 5.0f;
            col = mix(col, pale, 0.75f * smooth(1.0f, 0.3f, er) * smooth(0.3f, 0.6f, std::abs(sa)));
            col = mix(col, pink, smooth(0.9f, 0.97f, t));  // the nose
            return paint(col, t > 0.93f ? 0.35f : 0.08f);
        });
        // Eyes: big, dark, glossy.
        for (float sg : {-1.0f, 1.0f}) {
            const V3 ec = head.pt({0.40f, 0.27f, sg * 0.63f});
            b.ball(ec, head.dir({0.25f, 0, 0}), head.dir({0, 0.25f, 0}), head.dir({0, 0, 0.2f}), b.lod(8, 4), b.lod(12, 6),
                   [&](float, float, float) { return paint(eye, 0.95f); });
        }
    }

    // Ears: long, cupped, pink inside; they lie back in a hop and swing forward on landing.
    for (float sg : {-1.0f, 1.0f}) {
        const float back = ch[sg < 0 ? Wildlife::kEarL : Wildlife::kEarR];
        const float turn = ch[Wildlife::kEarTurn];
        const float splay = 0.42f - 0.2f * turn + 0.25f * sat(back - 0.6f);
        // the ear's own frame in the head: x = its long axis, y = the way its opening faces, z = across it
        const float cb = std::cos(back), sb = std::sin(back), ss = std::sin(splay);
        const V3 axis = head.dir(norm(V3{-sb * 0.92f, cb, sg * ss * cb}));
        const float open = 0.75f - 0.6f * turn;  // how far the opening is turned outwards
        V3 face = head.dir(norm(V3{std::cos(open), 0.15f, sg * std::sin(open)}));
        face = norm(face - axis * dot(face, axis));
        const V3 across = cross(axis, face) * sg;
        const V3 base = head.pt({-0.34f, 0.52f, sg * 0.44f});
        const int W = b.lod(9, 3) | 1, H = b.lod(11, 4);
        const float len = 1.95f, half = 0.62f;
        b.sheet(
            W, H,
            [&](int i, int j) {
                const float s = float(i) / float(W - 1) * 2.0f - 1.0f, v = float(j) / float(H - 1);
                const float wv = half * std::pow(std::max(0.0f, std::sin(kPi * (0.1f + 0.885f * v))), 0.62f) * (0.5f + 0.5f * smooth(0.0f, 0.3f, v));
                const float cup = 0.4f * wv / half * (1.0f - s * s);
                return base + axis * (len * v) + across * (s * wv * sg) - face * (cup + 0.22f * v * v);
            },
            [&](int i, int j, bool top) {
                const float s = std::abs(float(i) / float(W - 1) * 2.0f - 1.0f), v = float(j) / float(H - 1);
                if (!top) return paint(mix(earOut, furDark, 0.3f * smooth(0.6f, 1.0f, v)), 0.08f);
                const float rim = std::max(smooth(0.5f, 1.0f, s), smooth(0.82f, 1.0f, v));
                return paint(mix(earIn, earOut, rim) * (0.82f + 0.18f * smooth(0.0f, 0.35f, v)), 0.1f);
            },
            face, 0.07f);
    }

    // Hind legs: a heavy thigh along the flank, a thin shin, a long foot.
    const float thigh = 1.12f, shin = 1.5f, foot = 1.42f;
    for (float sg : {-1.0f, 1.0f}) {
        const V3 hj = spine.pt({0.1f * kLen, -0.28f, sg * 0.8f});
        V3 toe = root + V3{ch[Wildlife::kToeX], ch[Wildlife::kToeY], sg * 0.66f};
        float fp = ch[Wildlife::kFootUp];
        if (c.state == State::Burrow && c.sink > 0.05f) {  // kicking the sand back, one foot after the other
            const float k = std::sin(2 * kPi * (ch[Wildlife::kKick] + (sg > 0 ? 0.5f : 0.0f)));
            toe = toe + V3{-0.9f - 0.8f * k, 0.25f + 0.35f * std::max(0.0f, k), 0};
            fp = 0.5f + 0.4f * k;
        }
        const V3 fd{-std::cos(fp), std::sin(fp), 0};
        V3 heel = toe + fd * foot;
        const V3 knee = midJoint(hj, heel, thigh, shin, V3{1.0f, 0.55f, sg * 0.35f});
        toe = heel - fd * foot;
        const V3 outw{0, 0, sg};
        {
            const Node nd[3] = {{hj, 0.50f, 0.62f, 0.62f}, {mix(hj, knee, 0.55f), 0.40f, 0.50f, 0.46f}, {knee, 0.22f, 0.25f, 0.25f}};
            b.tube(nd, 3, b.lod(6, 3), b.lod(9, 5), outw, false, [&](float t, float ca, float) {
                return paint(mix(mix(white, pale, 0.4f), mix(fur, pale, 0.35f * t), smooth(-0.35f, 0.3f, ca)), 0.08f);
            });
        }
        {
            const Node nd[2] = {{knee, 0.20f, 0.22f, 0.22f}, {heel, 0.12f, 0.13f, 0.13f}};
            b.tube(nd, 2, b.lod(4, 2), b.lod(7, 4), outw, false, [&](float, float, float) { return paint(pale, 0.08f); });
        }
        {
            const V3 up = norm(cross(V3{0, 0, 1}, fd * -1.0f));
            const Node nd[4] = {{heel + fd * 0.06f, 0.12f, 0.10f, 0.10f}, {mix(heel, toe, 0.4f), 0.15f, 0.085f, 0.07f},
                                {mix(heel, toe, 0.85f), 0.21f, 0.075f, 0.06f}, {toe - fd * 0.06f, 0.10f, 0.04f, 0.04f}};
            b.tube(nd, 4, b.lod(6, 3), b.lod(7, 4), up, false,
                   [&](float t, float, float) { return paint(mix(pale, pink, 0.35f * smooth(0.6f, 1.0f, t)), 0.1f); });
        }
    }

    // Forelimbs: tiny, held under the chin; they reach down to land and dig.
    for (float sg : {-1.0f, 1.0f}) {
        const V3 sh = spine.pt({2.02f * kLen, -0.52f, sg * 0.46f});
        const float arms = ch[Wildlife::kArms];
        V3 paw = mix(sh + spine.dir({0.5f, -0.42f, -sg * 0.2f}), V3{neck.x + 0.55f, std::max(root.y + 0.08f, neck.y - 1.9f), sg * 0.34f}, arms);
        if (c.state == State::Burrow) {
            const float k = 2 * kPi * (ch[Wildlife::kDig] + (sg > 0 ? 0.5f : 0.0f));
            paw = paw + V3{0.45f * std::sin(k), 0.3f * std::max(0.0f, std::cos(k)), 0} * arms;
        }
        const V3 elbow = midJoint(sh, paw, 0.55f, 0.62f, V3{-1.0f, -0.4f, sg * 0.6f});
        const Node nd[3] = {{sh, 0.17f, 0.17f, 0.17f}, {elbow, 0.12f, 0.12f, 0.12f}, {paw, 0.1f, 0.09f, 0.09f}};
        b.tube(nd, 3, b.lod(5, 3), b.lod(6, 4), V3{0, 1, 0}, true,
               [&](float t, float, float) { return paint(mix(white, pink, 0.5f * smooth(0.75f, 1.0f, t)), 0.08f); });
    }

    // Tail: long and thin, lying on the ground behind a sitting mouse, streaming and swinging in a hop; a flat
    // dark-and-white flag at its end.
    {
        constexpr int N = 10;
        Node nd[N];
        V3 p = spine.pt({-1.0f * kLen, 0.08f, 0});
        const V3 d0 = spine.dir({-1, 0, 0});
        const float el0 = std::asin(std::clamp(d0.y, -1.0f, 1.0f));
        const float lift = ch[Wildlife::kTailLift], curl = ch[Wildlife::kTailCurl], sway = ch[Wildlife::kTailSway];
        const float total = 7.3f, step = total / float(N - 1);
        const float surface = 0.14f - c.z;  // lying on the ground
        // Digging itself in, the tail goes down the hole after the body: up the tunnel to its mouth, then along the sand.
        const bool digging = c.state == State::Burrow && c.sink > 0.02f;
        for (int i = 0; i < N; ++i) {
            const float s = float(i) / float(N - 1);
            float w = mixf(0.17f, 0.075f, smooth(0.0f, 0.7f, s)), hgt = w;
            const float fl = bump((s - 0.7f) / 0.33f);  // the flag
            w += 0.36f * std::pow(fl, 0.8f);
            hgt += 0.03f * fl;
            if (i == N - 1) w = 0.05f, hgt = 0.03f;
            nd[i] = Node{p, w, hgt, hgt};
            float el = mixf(el0, lift, smooth(0.0f, 0.4f, s)) + curl * s * s * 1.1f;
            if (digging) {
                const float h = p.y - surface;
                el = h < 0 ? mixf(1.12f, 0.0f, smooth(-0.7f, 0.0f, h)) : mixf(0.0f, -0.6f, smooth(0.0f, 0.6f, h));
            }
            const float az = sway * std::sin(s * 4.3f + 0.5f) * (0.2f + 0.8f * s);
            p = p + V3{-std::cos(el) * std::cos(az), std::sin(el), std::cos(el) * std::sin(az)} * step;
            if (!digging) p.y = std::max(p.y, std::min(root.y, 0.0f) + surface);
            else if (p.y > surface - 0.3f) p.y = std::max(p.y, surface);
        }
        b.tube(nd, N, b.lod(26, 10), b.lod(7, 4), V3{0, 1, 0}, false, [&](float t, float ca, float) {
            Rgb col = mix(tailC, white, 0.45f * smooth(0.2f, -0.6f, ca));
            col = mix(col, flagDark, smooth(0.70f, 0.75f, t));
            col = mix(col, flagTip, smooth(0.885f, 0.91f, t));
            return paint(col, 0.08f);
        });
    }

    // Whiskers (close views only).
    if (detail > 0.85f)
        for (float sg : {-1.0f, 1.0f})
            for (int k = 0; k < 3; ++k) {
                const V3 from = head.pt({1.02f, -0.06f - 0.05f * float(k), sg * 0.3f});
                const V3 dir = head.dir(norm(V3{0.25f - 0.3f * float(k), 0.12f - 0.14f * float(k), sg}));
                const V3 wide = head.dir({0.016f, 0, 0});
                b.sheet(
                    2, 4,
                    [&](int i, int j) {
                        const float v = float(j) / 3.0f;
                        return from + dir * (1.25f * v) + V3{0, -0.18f * v * v, 0} + wide * ((i ? 1.0f : -1.0f) * (1.0f - 0.8f * v));
                    },
                    [&](int, int, bool) { return paint(Rgb{0.84f, 0.78f, 0.66f}, 0.1f); }, V3{0, 1, 0});
            }

    b.groundOcclusion(0.0f, 1.1f, 0.6f, c.z);
    const float h = c.heading;
    b.finish(Xf{{std::cos(h), 0, std::sin(h)}, {0, 1, 0}, {-std::sin(h), 0, std::cos(h)}, {}}, Wildlife::scale(c), V3{0, c.z, 0});
}

// A wing drawn flat (x forward, d = the distance out from the shoulder) curled about the body's long axis: at
// distance d it has turned up by a0 + a1 q + a2 q^2 (q = d / span) - a flap from the shoulder with the outer wing
// lagging or flexing. map(): the point `lift` above the flat wing's point at distance d.
struct Bend {
    static constexpr int kN = 20;
    float span = 1, a0 = 0, a1 = 0, a2 = 0;
    float Y[kN + 1] = {}, Z[kN + 1] = {};
    Bend(float span_, float a0_, float a1_, float a2_) : span(span_), a0(a0_), a1(a1_), a2(a2_) {
        const float h = span / float(kN);
        for (int i = 0; i < kN; ++i) {
            const float a = angle((float(i) + 0.5f) * h);
            Y[i + 1] = Y[i] + std::sin(a) * h;
            Z[i + 1] = Z[i] + std::cos(a) * h;
        }
    }
    float angle(float d) const {
        const float q = sat(d / span);
        return a0 + a1 * q + a2 * q * q;
    }
    void map(float d, float lift, float& y, float& z) const {
        const float q = std::clamp(d / span, 0.0f, 1.0f) * float(kN);
        const int i = std::min(kN - 1, int(q));
        const float f = q - float(i), a = angle(d), over = std::max(0.0f, d - span) + std::min(0.0f, d);
        y = mixf(Y[i], Y[i + 1], f) + std::sin(a) * over + lift * std::cos(a);
        z = mixf(Z[i], Z[i + 1], f) + std::cos(a) * over - lift * std::sin(a);
    }
};

// ---- the desert hawk ------------------------------------------------------------------------------------------------
// A buzzard-like soaring hawk, ~21 px across the wings: brown above with a paler band over the wing coverts and a
// pale rump, a rufous fanned tail with a dark band near its tip, dark fingered primaries; pale below.
void poseHawk(const Critter& c, WildMesh& out, float detail) {
    Builder b(out, detail);
    const float* ch = c.ch;
    const std::uint32_t seed = c.seed;
    const Rgb brown{0.40f, 0.29f, 0.19f}, brownDark{0.25f, 0.18f, 0.12f}, tawny{0.60f, 0.46f, 0.30f}, cream{0.90f, 0.82f, 0.66f},
        buff{0.74f, 0.62f, 0.44f}, rufous{0.66f, 0.36f, 0.18f}, tipDark{0.13f, 0.10f, 0.08f}, yellow{0.90f, 0.72f, 0.22f},
        hornDark{0.14f, 0.12f, 0.11f}, eye{0.05f, 0.035f, 0.02f};
    const float phase = ch[Wildlife::kFlapPhase], amp = ch[Wildlife::kFlapAmp];
    const float beat = std::sin(2 * kPi * phase), beatV = std::cos(2 * kPi * phase);
    // The body rides the beats (up as the wings press down).
    const float bob = 0.28f * amp * std::sin(2 * kPi * (phase - 0.55f));

    // Body.
    {
        const Node nd[6] = {{{2.2f, 0.12f, 0}, 0.36f, 0.34f, 0.32f},   {{1.45f, 0.12f, 0}, 0.74f, 0.62f, 0.62f},
                            {{0.5f, 0.05f, 0}, 0.98f, 0.76f, 0.84f},   {{-0.7f, 0.0f, 0}, 0.86f, 0.64f, 0.74f},
                            {{-1.9f, 0.02f, 0}, 0.56f, 0.36f, 0.44f},  {{-2.75f, 0.06f, 0}, 0.34f, 0.12f, 0.16f}};
        b.tube(nd, 6, b.lod(14, 6), b.lod(14, 6), V3{0, 1, 0}, false, [&](float t, float ca, float sa) {
            const float under = smooth(0.1f, -0.35f, ca);
            const float mot = noise2(t * 16.0f + sa * 3.0f, ca * 5.0f + sa * 2.0f, seed + 3);
            Rgb top = mix(brown, tawny, 0.35f * sat(mot + 0.3f)) * (0.93f + 0.07f * mot);
            top = mix(top, cream, 0.75f * smooth(0.78f, 0.9f, t) * smooth(0.2f, 0.8f, ca));  // the pale rump
            // cream below with a band of dark streaks across the belly
            const float streak = smooth(0.15f, 0.55f, noise2(t * 30.0f, sa * 9.0f, seed + 9)) * bump((t - 0.3f) / 0.4f);
            const Rgb low = mix(cream, brown, 0.6f * streak);
            return paint(mix(top, low, under), 0.1f);
        });
    }
    // Head: turns on its own (it watches the ground), a hooked beak, dark eyes under a brow.
    {
        const Xf head = Xf::at({2.05f, 0.16f, 0}) * Xf::yaw(ch[Wildlife::kHawkHeadYaw]) * Xf::pitch(ch[Wildlife::kHawkHeadPitch]);
        Node nd[4] = {{{-0.6f, 0.0f, 0}, 0.44f, 0.42f, 0.4f},   {{0.05f, 0.08f, 0}, 0.62f, 0.57f, 0.48f},
                      {{0.6f, 0.03f, 0}, 0.48f, 0.42f, 0.38f},  {{0.94f, -0.05f, 0}, 0.23f, 0.2f, 0.2f}};
        for (Node& n : nd) n.p = head.pt(n.p);
        b.tube(nd, 4, b.lod(10, 5), b.lod(12, 6), head.ey, false, [&](float t, float ca, float sa) {
            Rgb col = mix(tawny, brown, 0.55f * smooth(0.3f, 0.9f, ca));
            col = mix(col, cream, 0.8f * smooth(0.0f, -0.5f, ca));  // the throat
            col = mix(col, brownDark, 0.6f * bump((t - 0.35f) / 0.4f) * smooth(0.5f, 0.85f, std::abs(sa)) * smooth(-0.2f, 0.3f, ca));  // eye stripe
            return paint(col, 0.1f);
        });
        Node bk[3] = {{{0.88f, -0.02f, 0}, 0.2f, 0.19f, 0.17f}, {{1.26f, -0.1f, 0}, 0.13f, 0.14f, 0.12f}, {{1.4f, -0.4f, 0}, 0.03f, 0.035f, 0.035f}};
        for (Node& n : bk) n.p = head.pt(n.p);
        b.tube(bk, 3, b.lod(7, 4), b.lod(8, 5), head.ey, true,
               [&](float t, float, float) { return paint(mix(yellow, hornDark, smooth(0.2f, 0.5f, t)), 0.55f); });
        for (float sg : {-1.0f, 1.0f})
            b.ball(head.pt({0.4f, 0.17f, sg * 0.45f}), 0.115f, b.lod(6, 4), b.lod(8, 5), paint(eye, 0.95f));
    }
    // Feet, tucked up under the tail.
    for (float sg : {-1.0f, 1.0f})
        b.ball(V3{-1.7f, -0.42f, sg * 0.3f}, {0.42f, 0, 0}, {0, 0.13f, 0}, {0, 0, 0.16f}, b.lod(6, 4), b.lod(7, 4),
               [&](float, float, float) { return paint(yellow * 0.9f, 0.3f); });

    // Tail: a fan of feathers, spread wide in a slow circle, twisted into the turn.
    {
        const float spread = mixf(0.22f, 0.6f, sat(ch[Wildlife::kTailSpread]));
        const Xf tail = Xf::at({-2.45f, 0.05f, 0}) * Xf::roll(ch[Wildlife::kTailTwist]) * Xf::pitch(0.06f + 0.05f * amp * beatV);
        const int n = 9, L = b.lod(8, 4);
        for (int f = 0; f < n; ++f) {
            const float k = float(f - 4) / 4.0f;  // -1 .. 1 across the fan
            const float a = k * spread, len = 3.75f - 0.35f * std::abs(k), wid = 0.46f;
            const V3 dir{-std::cos(a), 0, std::sin(a)}, side{std::sin(a), 0, std::cos(a)};
            const float under = -0.014f * std::abs(k) * 4.0f;  // the middle pair lies on top
            b.sheet(
                3, L,
                [&](int i, int j) {
                    const float s = float(j) / float(L - 1), e = float(i - 1);
                    const float w = wid * std::min(1.0f, 0.35f + s * 2.2f) * (1.0f - 0.55f * smooth(0.86f, 1.0f, s));
                    return tail.pt(dir * (len * s) + side * (e * w) + V3{0, under - 0.03f * std::abs(e) + 0.05f * s, 0});
                },
                [&](int i, int j, bool) {
                    const float s = float(j) / float(L - 1);
                    Rgb col = mix(buff, rufous, smooth(0.08f, 0.4f, s));
                    col = mix(col, brownDark, 0.35f * bump((s - 0.38f) / 0.08f) + 0.35f * bump((s - 0.56f) / 0.08f));
                    col = mix(col, tipDark, 0.85f * smooth(0.7f, 0.76f, s) * (1.0f - smooth(0.9f, 0.93f, s)));
                    col = mix(col, cream, smooth(0.9f, 0.95f, s));
                    return paint(col * (i == 1 ? 1.0f : 0.92f), 0.14f);
                },
                V3{0, 1, 0});
        }
    }

    // Wings. Flat plan first (per side), then curled by the beat: the arm rises and falls from the shoulder, the
    // hand lags behind it; in the upstroke the wing half folds; soaring, the tips flex up under the load.
    const float fold = sat(ch[Wildlife::kFold] + 0.3f * amp * std::max(0.0f, beatV));
    const float tip = ch[Wildlife::kTipFlex];
    const float a0 = 0.07f + 0.05f * tip + amp * 0.62f * beat;
    const float a1 = 0.10f * tip + amp * 0.5f * std::sin(2 * kPi * phase - 1.15f) - 0.25f * fold * (1.0f - amp);
    const float a2 = 0.22f * tip;
    for (float sg : {-1.0f, 1.0f}) {
        // The spar: shoulder, elbow, wrist, the hand's end. Angles: swept back +.
        const float h1 = mixf(0.12f, 0.95f, fold), h2 = mixf(-0.22f, -0.8f, fold), h3 = mixf(0.34f, 1.3f, fold);
        const V3 S{0.95f, 0.3f, 0.72f};
        const V3 E = S + V3{-std::sin(h1), 0, std::cos(h1)} * 2.1f;
        const V3 W = E + V3{-std::sin(h2), 0, std::cos(h2)} * 2.8f;
        const V3 Hd = W + V3{-std::sin(h3), 0, std::cos(h3)} * 1.8f;
        const float span = 9.4f;
        const Bend bend(span, a0, a1, a2);
        auto place = [&](V3 p, float lift) {  // a flat-plan point (z = out from the body's middle) onto the beating wing
            float y, z;
            bend.map(p.z - S.z, lift + (p.y - S.y), y, z);
            return V3{p.x, S.y + y + bob, sg * (S.z + z)};
        };
        // The arm: coverts and secondaries as one thin shell from the body to the middle of the hand.
        {
            const int J = b.lod(16, 6), I = b.lod(8, 4);
            const V3 path[5] = {V3{S.x - 0.15f, S.y, 0.35f}, S, E, W, mix(W, Hd, 0.55f)};
            b.sheet(
                I, J,
                [&](int i, int j) {
                    const float v = float(j) / float(J - 1) * 4.0f, u = float(i) / float(I - 1);
                    const int k = std::min(3, int(v));
                    const float f = v - float(k);
                    const V3 p = mix(path[k], path[k + 1], f);
                    const float vv = v / 4.0f;
                    const float chord = mixf(4.0f, 3.5f, vv) * (1.0f - 0.12f * fold) * (0.9f + 0.1f * smooth(0.0f, 0.2f, vv));
                    const float out2 = 0.5f * smooth(0.55f, 1.0f, vv);  // the outer secondaries lean outwards
                    const V3 cd{-std::cos(out2), 0, std::sin(out2)};
                    const float le = 0.62f;
                    const float camber = 0.2f * std::pow(4.0f * u * (1.0f - u), 0.8f) * (1.0f - 0.4f * vv) + 0.06f * (1.0f - u);
                    return place(p + V3{le, 0, 0} + cd * (u * chord), camber);
                },
                [&](int i, int j, bool top) {
                    const float vv = float(j) / float(J - 1), u = float(i) / float(I - 1);
                    const float mot = noise2(vv * 19.0f, u * 7.0f, seed + 21);
                    if (!top) {
                        Rgb col = mix(cream, buff, 0.3f + 0.3f * mot);
                        col = mix(col, brownDark, 0.75f * smooth(0.82f, 0.97f, u));  // the dark trailing edge
                        col = mix(col, brownDark, 0.7f * bump((vv - 0.72f) / 0.2f) * bump((u - 0.2f) / 0.35f));  // the wrist patch
                        return paint(col, 0.1f);
                    }
                    // coverts (the front half): brown, a paler band across them; the flight feathers behind darker, barred
                    Rgb cov = mix(brown, tawny, 0.4f * sat(mot + 0.4f));
                    cov = mix(cov, buff, 0.55f * bump((u - 0.3f) / 0.3f) * smooth(0.15f, 0.5f, vv));
                    Rgb fl = mix(brownDark, brown, 0.45f + 0.25f * std::sin(u * 30.0f));
                    fl = fl * (0.9f + 0.1f * std::sin(vv * 70.0f));  // the feathers' edges
                    return paint(mix(cov, fl, smooth(0.42f, 0.55f, u)) * (0.94f + 0.06f * mot), 0.12f);
                },
                V3{0, 1, 0}, 0.2f);
        }
        // The primaries: a fan from the hand, the outer ones spread into "fingers" (closed when the wing folds).
        {
            const int n = 8, L = b.lod(9, 4);
            const V3 hdir = norm(Hd - W);
            const float hang = std::atan2(-hdir.x, hdir.z);  // the hand's sweep
            for (int f = 0; f < n; ++f) {
                const float k = float(f) / float(n - 1);  // 0 innermost .. 1 the leading finger
                const V3 base = mix(W, Hd, 0.2f + 0.8f * k) + V3{0.12f, 0, 0};
                const float open = mixf(1.0f, 0.3f, fold);
                const float a = hang + mixf(1.05f, -0.06f, std::pow(k, 0.85f)) * open + 0.12f * (1.0f - open);
                const float len = mixf(3.9f, 4.5f, std::sin(k * kPi * 0.62f)) * (0.97f + 0.03f * hash2(f, 3, seed));
                const float wid = mixf(0.62f, 0.31f, smooth(0.25f, 0.8f, k));
                const V3 dir{-std::sin(a), 0, std::cos(a)}, side{std::cos(a), 0, std::sin(a)};
                const float under = -0.05f - 0.012f * float(f);
                b.sheet(
                    3, L,
                    [&](int i, int j) {
                        const float s = float(j) / float(L - 1), e = float(i - 1);
                        const float w = wid * std::min(1.0f, 0.5f + s * 1.5f) * (1.0f - 0.7f * smooth(0.8f, 1.0f, s));
                        // the fingers bend up towards their tips
                        const V3 p = base + dir * (len * s) + side * (e * w);
                        return place(p, under - 0.035f * std::abs(e) + 0.25f * tip * s * s * smooth(0.3f, 0.9f, k));
                    },
                    [&](int i, int j, bool) {
                        const float s = float(j) / float(L - 1);
                        Rgb col = mix(brown, brownDark, 0.5f + 0.3f * std::sin(s * 22.0f));
                        col = mix(col, tipDark, smooth(0.45f, 0.8f, s) * (0.6f + 0.4f * k));
                        return paint(col * (i == 1 ? 1.0f : 0.9f), 0.16f);
                    },
                    V3{0, 1, 0});
            }
        }
    }
    b.finish(Xf::yaw(c.heading) * Xf::pitch(c.pitch) * Xf::roll(c.bank), Wildlife::scale(c), V3{0, 0, 0});
}

// ---- the bat ----------------------------------------------------------------------------------------------------------
// A small insect hunter, ~8.5 px across: dark fur, big ears, skin wings stretched over long fingers with a scalloped
// trailing edge; a quick, deep wing beat that half folds the hand on the way up.
void poseBat(const Critter& c, WildMesh& out, float detail) {
    Builder b(out, detail);
    const float* ch = c.ch;
    const Rgb fur{0.36f, 0.27f, 0.21f}, furLow{0.55f, 0.44f, 0.35f}, skin{0.24f, 0.18f, 0.16f}, skinThin{0.4f, 0.28f, 0.24f},
        bone{0.58f, 0.43f, 0.36f}, eye{0.03f, 0.02f, 0.02f}, earC{0.31f, 0.23f, 0.2f};
    const float phase = ch[Wildlife::kBatPhase], amp = ch[Wildlife::kBatAmp];
    const float beat = std::sin(2 * kPi * phase), beatV = std::cos(2 * kPi * phase);
    const float bob = 0.3f * amp * std::sin(2 * kPi * (phase - 0.55f));
    const Xf body = Xf::at({0, bob, 0}) * Xf::pitch(0.12f + 0.1f * amp * beatV);
    {
        Node nd[6] = {{{-1.0f, 0.0f, 0}, 0.1f, 0.1f, 0.1f},     {{-0.55f, 0.02f, 0}, 0.4f, 0.36f, 0.33f},  {{0.1f, 0.05f, 0}, 0.5f, 0.45f, 0.4f},
                      {{0.62f, 0.08f, 0}, 0.4f, 0.37f, 0.33f},   {{0.98f, 0.1f, 0}, 0.36f, 0.33f, 0.28f},  {{1.3f, 0.02f, 0}, 0.13f, 0.12f, 0.12f}};
        for (Node& n : nd) n.p = body.pt(n.p);
        b.tube(nd, 6, b.lod(11, 5), b.lod(10, 5), body.ey, false, [&](float t, float ca, float sa) {
            const float mot = 1.0f + 0.1f * noise2(t * 14.0f + sa * 3.0f, ca * 4.0f, c.seed);
            return paint(mix(fur * mot, furLow, smooth(0.0f, -0.6f, ca)), 0.1f);
        });
        for (float sg : {-1.0f, 1.0f}) {
            b.ball(body.pt({1.08f, 0.2f, sg * 0.24f}), 0.055f, 4, 5, paint(eye, 0.9f));
            // ears: tall, rounded, turned forward
            const V3 base = body.pt({0.86f, 0.3f, sg * 0.2f});
            const V3 ax = body.dir(norm(V3{0.22f, 1.0f, sg * 0.45f})), across = body.dir(norm(V3{0.35f, 0, sg * 1.0f}));
            const V3 face = cross(across, ax) * sg;
            const int H = b.lod(6, 3);
            b.sheet(
                3, H,
                [&](int i, int j) {
                    const float v = float(j) / float(H - 1), e = float(i - 1);
                    const float w = 0.3f * std::pow(std::max(0.0f, std::sin(kPi * (0.15f + 0.835f * v))), 0.6f);
                    return base + ax * (0.8f * v) + across * (e * w) - face * (0.12f * (1.0f - e * e));
                },
                [&](int, int, bool) { return paint(earC, 0.1f); }, face);
        }
    }
    // Wings: the plan (spread, and folded for the upstroke), then the beat's curl.
    const float fold = sat((0.62f * std::max(0.0f, beatV) + 0.08f) * amp);
    // (a short glide between two spells of flapping: the wings held up in a shallow V)
    const float a0 = 0.12f + 0.22f * ch[Wildlife::kBatGlide] + amp * 0.85f * beat, a1 = amp * 0.75f * std::sin(2 * kPi * phase - 1.0f) + 0.1f, a2 = 0.0f;
    for (float sg : {-1.0f, 1.0f}) {
        auto P = [&](float x0, float z0, float x1, float z1) { return V3{mixf(x0, x1, fold), 0.22f, mixf(z0, z1, fold)}; };
        const V3 S{0.38f, 0.22f, 0.32f};
        const V3 E = P(0.05f, 1.45f, -0.3f, 0.95f), W = P(0.9f, 2.55f, 0.75f, 1.4f), T3 = P(-0.3f, 4.25f, -1.15f, 1.75f),
                 T4 = P(-1.25f, 3.1f, -1.4f, 1.35f), T5 = P(-1.5f, 1.9f, -1.5f, 0.95f);
        const V3 A{-1.2f, 0.12f, 0.42f}, Tt{-1.75f, 0.08f, 0.0f}, hipJ{-0.75f, 0.1f, 0.26f};
        const Bend bend(4.0f, a0, a1, a2);
        auto place = [&](V3 p, float lift) {
            float y, z;
            bend.map(p.z - S.z, lift + (p.y - S.y), y, z);
            return body.pt(V3{p.x, S.y + y, sg * (S.z + z)});
        };
        const int R = b.lod(6, 3), K = b.lod(5, 3);
        // Between two fingers: rays from the wrist, the edge between the tips pulled in (a scallop).
        auto fan = [&](V3 ta, V3 tb) {
            b.sheet(
                R, K,
                [&](int i, int j) {
                    const float a = float(i) / float(R - 1), s = float(j) / float(K - 1);
                    const V3 tipP = mix(mix(ta, tb, a), W, 0.2f * std::sin(kPi * a));
                    return place(mix(W, tipP, s), -0.02f * std::sin(kPi * a) * s);
                },
                [&](int i, int j, bool) {
                    const float a = float(i) / float(R - 1), s = float(j) / float(K - 1);
                    return paint(mix(skin, skinThin, 0.8f * std::sin(kPi * a) * s), 0.2f);
                },
                V3{0, 1, 0});
        };
        fan(T3, T4);
        fan(T4, T5);
        // From the arm back to the trailing edge between the fifth finger and the ankle.
        b.sheet(
            R, K,
            [&](int i, int j) {
                const float a = float(i) / float(R - 1), s = float(j) / float(K - 1);
                const V3 top = a < 0.5f ? mix(S, E, a * 2.0f) : mix(E, W, a * 2.0f - 1.0f);
                const V3 low = mix(mix(A, T5, a), top, 0.16f * std::sin(kPi * a));
                return place(mix(top, low, s), -0.03f * std::sin(kPi * a) * std::sin(kPi * s));
            },
            [&](int i, int j, bool) {
                const float a = float(i) / float(R - 1), s = float(j) / float(K - 1);
                return paint(mix(skin, skinThin, 0.7f * std::sin(kPi * a) * std::sin(kPi * s)), 0.2f);
            },
            V3{0, 1, 0});
        // The tail membrane between leg and tail.
        b.sheet(
            3, 3,
            [&](int i, int j) {
                const float a = float(i) / 2.0f, s = float(j) / 2.0f;
                return place(mix(mix(hipJ, V3{-0.95f, 0.08f, 0.0f}, a), mix(A, Tt, a), s), 0.0f);
            },
            [&](int, int, bool) { return paint(skin, 0.2f); }, V3{0, 1, 0});
        // Bones: arm, fingers, leg.
        auto boneTube = [&](V3 p0, V3 p1, float r0, float r1) {
            const Node nd[2] = {{place(p0, 0.02f), r0, r0, r0}, {place(p1, 0.02f), r1, r1, r1}};
            b.tube(nd, 2, 2, 4, V3{0, 1, 0}, true, [&](float, float, float) { return paint(bone, 0.2f); }, false, false);
        };
        boneTube(S, E, 0.085f, 0.07f);
        boneTube(E, W, 0.07f, 0.055f);
        if (detail > 0.45f) {
            boneTube(W, T3, 0.045f, 0.02f);
            boneTube(W, T4, 0.04f, 0.02f);
            boneTube(W, T5, 0.04f, 0.02f);
            boneTube(hipJ, A, 0.05f, 0.03f);
        }
    }
    b.finish(Xf::yaw(c.heading) * Xf::pitch(c.pitch) * Xf::roll(c.bank), Wildlife::scale(c) * std::max(0.0f, 1.0f - c.sink), V3{0, 0, 0});
}

// ---- the scorpion ---------------------------------------------------------------------------------------------------
// A pale desert scorpion, ~5 px from claws to the tail's bend: straw-amber armour with darker bands, eight arched
// legs in an alternating gait, the segmented tail curled over the back, the claws held open ahead.
void poseScorpion(const Critter& c, WildMesh& out, float detail) {
    Builder b(out, detail);
    const float* ch = c.ch;
    const std::uint32_t seed = c.seed;
    const Rgb amber{0.77f, 0.57f, 0.30f}, band{0.45f, 0.29f, 0.15f}, pale{0.86f, 0.73f, 0.47f}, claw{0.62f, 0.36f, 0.16f},
        dark{0.27f, 0.13f, 0.07f}, sting{0.14f, 0.07f, 0.05f}, eye{0.03f, 0.02f, 0.02f};
    const float lift = 0.14f * ch[Wildlife::kBodyLift];
    const float gloss = 0.42f;
    // Sliding into / out of a crack: forwards and down.
    const V3 root = c.sink > 0 ? V3{1.6f * c.sink, -1.5f * c.sink, 0} : V3{0, 0, 0};
    const Xf body = Xf::at(root + V3{0, 0.36f + lift, 0});

    // The body: head shield, then seven plates widening and narrowing to the tail's root.
    {
        Node nd[7] = {{{1.6f, 0.0f, 0}, 0.6f, 0.16f, 0.13f},    {{1.25f, 0.02f, 0}, 0.8f, 0.3f, 0.2f},   {{0.45f, 0.04f, 0}, 0.94f, 0.4f, 0.24f},
                      {{-0.4f, 0.04f, 0}, 0.9f, 0.4f, 0.24f},   {{-1.15f, 0.02f, 0}, 0.66f, 0.32f, 0.2f}, {{-1.65f, 0.0f, 0}, 0.4f, 0.24f, 0.17f},
                      {{-1.92f, 0.0f, 0}, 0.22f, 0.18f, 0.14f}};
        for (Node& n : nd) n.p = body.pt(n.p);
        b.tube(nd, 7, b.lod(26, 9), b.lod(12, 6), V3{0, 1, 0}, false, [&](float t, float ca, float sa) {
            // plates: a dark band and a fine ridge where each overlaps the next
            const float seg = t < 0.22f ? 0.0f : (t - 0.22f) / 0.78f * 7.0f;
            const float f = seg - std::floor(seg);
            const float edge = t < 0.22f ? 0.0f : smooth(0.6f, 0.95f, f);
            Rgb col = mix(amber, band, 0.75f * edge * smooth(-0.3f, 0.3f, ca));
            col = mix(col, pale, 0.5f * smooth(0.0f, -0.6f, ca));
            col = col * (1.0f + 0.06f * noise2(t * 20.0f, sa * 5.0f, seed));
            return paint(col, gloss);
        });
        // the eyes: two dark beads on top of the head shield
        for (float sg : {-1.0f, 1.0f}) b.ball(body.pt({1.12f, 0.31f, sg * 0.14f}), 0.06f, 4, 5, paint(eye, 0.9f));
    }

    // The tail: five beads and the sting, curled up and forwards over the back.
    {
        const float curl = ch[Wildlife::kTailCurlS], sway = ch[Wildlife::kTailSwayS];
        static const float kBendAt[5] = {0.78f, 0.62f, 0.56f, 0.62f, 0.74f};
        static const float kLen[5] = {0.52f, 0.56f, 0.6f, 0.64f, 0.7f};
        Node nd[11];
        V3 p = body.pt({-1.88f, 0.02f, 0});
        float th = 0.22f;  // the direction's angle from straight back, turning up and over
        float r = 0.2f;
        for (int i = 0; i < 5; ++i) {
            th += kBendAt[i] * curl;
            const float az = sway * (0.15f + 0.3f * float(i));
            const V3 d{-std::cos(th) * std::cos(az), std::sin(th), std::sin(az) * std::cos(th) + std::sin(az) * 0.3f};
            const V3 q = p + norm(d) * kLen[i];
            nd[i * 2] = Node{p, r * 0.74f, r * 0.74f, r * 0.74f};
            nd[i * 2 + 1] = Node{mix(p, q, 0.5f), r, r, r};
            p = q;
            r *= 0.95f;
        }
        nd[10] = Node{p, r * 0.7f, r * 0.7f, r * 0.7f};
        b.tube(nd, 11, b.lod(31, 11), b.lod(8, 5), V3{0, 1, 0}, true, [&](float t, float, float) {
            const float f = t * 5.0f - std::floor(t * 5.0f);
            return paint(mix(amber, band, 0.5f * smooth(0.75f, 1.0f, std::abs(f * 2.0f - 1.0f)) + 0.25f * t), gloss);
        });
        // the sting: a bulb and a curved needle, pointing on round the curl
        th += 0.75f * curl;
        const V3 d{-std::cos(th), std::sin(th), 0};
        const V3 nrm{std::sin(th), std::cos(th), 0};
        const Node st[4] = {{p, 0.12f, 0.12f, 0.12f}, {p + d * 0.26f, 0.2f, 0.19f, 0.19f}, {p + d * 0.5f - nrm * 0.03f, 0.1f, 0.1f, 0.1f},
                            {p + d * 0.86f - nrm * 0.26f, 0.015f, 0.015f, 0.015f}};
        b.tube(st, 4, b.lod(9, 5), b.lod(8, 5), V3{0, 1, 0}, true,
               [&](float t, float, float) { return paint(mix(amber, sting, smooth(0.5f, 0.78f, t)), 0.6f); });
    }

    // The claws: an arm out and forwards, a swollen hand, two fingers that open and close.
    for (float sg : {-1.0f, 1.0f}) {
        const float open = ch[sg < 0 ? Wildlife::kClawL : Wildlife::kClawR], raise = ch[Wildlife::kClawRaise];
        const V3 sh = body.pt({1.32f, 0.02f, sg * 0.5f});
        const V3 el = body.pt({1.9f, 0.1f + 0.5f * raise, sg * (1.18f + 0.25f * raise)});
        const V3 wr = body.pt({2.42f, 0.04f + 0.95f * raise, sg * (0.92f + 0.35f * raise)});
        const Node arm[3] = {{sh, 0.17f, 0.14f, 0.13f}, {el, 0.2f, 0.17f, 0.16f}, {wr, 0.16f, 0.15f, 0.14f}};
        b.tube(arm, 3, b.lod(7, 4), b.lod(7, 4), V3{0, 1, 0}, false, [&](float, float, float) { return paint(amber, gloss); });
        const V3 fwd = norm(V3{1.0f, 0.25f * raise, -sg * 0.22f}), sideV = norm(cross(fwd, V3{0, 1, 0})) * sg;
        const V3 palm = wr + fwd * 0.55f;
        const Node hand[3] = {{wr - fwd * 0.06f, 0.17f, 0.15f, 0.14f}, {wr + fwd * 0.27f, 0.4f, 0.27f, 0.25f}, {palm + fwd * 0.1f, 0.26f, 0.17f, 0.17f}};
        b.tube(hand, 3, b.lod(7, 4), b.lod(9, 5), V3{0, 1, 0}, false, [&](float, float, float) { return paint(mix(amber, claw, 0.6f), gloss); });
        for (int f = 0; f < 2; ++f) {
            // the inner finger is fixed, the outer one swings out
            const float a = f == 0 ? -0.1f : 0.16f + 0.62f * open;
            const V3 dir = norm(fwd * std::cos(a) + sideV * std::sin(a));
            const V3 from = palm + sideV * (f == 0 ? -0.12f : 0.13f);
            const V3 curve = sideV * (f == 0 ? 0.12f : -0.17f);
            const Node fg[3] = {{from, 0.12f, 0.1f, 0.1f}, {from + dir * 0.5f + curve * 0.6f, 0.08f, 0.07f, 0.07f},
                                {from + dir * 0.98f, 0.015f, 0.015f, 0.015f}};
            b.tube(fg, 3, b.lod(6, 3), b.lod(6, 4), V3{0, 1, 0}, false,
                   [&](float t, float, float) { return paint(mix(claw, dark, smooth(0.2f, 0.9f, t)), 0.6f); });
        }
    }

    // Eight legs: arched up from the body's side and down to the ground; each foot planted while the body passes
    // over it, then lifted and swung forward - two alternating sets of four.
    {
        static const float kCx[4] = {0.9f, 0.45f, 0.0f, -0.42f};
        static const float kFx[4] = {1.85f, 0.95f, -0.2f, -1.45f}, kFz[4] = {1.55f, 2.0f, 2.1f, 1.72f};
        static const float kL1[4] = {0.76f, 0.83f, 0.85f, 0.87f}, kL2[4] = {0.94f, 1.02f, 1.04f, 1.04f};
        const float gait = ch[Wildlife::kGait], strideK = ch[Wildlife::kStride];
        constexpr float duty = 0.62f, stride = 0.95f;
        for (int side = 0; side < 2; ++side)
            for (int i = 0; i < 4; ++i) {
                const float sg = side == 0 ? -1.0f : 1.0f;
                float ph = gait + ((i + side) % 2 == 0 ? 0.0f : 0.5f) + 0.07f * float(i);
                ph -= std::floor(ph);
                float fx = 0, fy = 0;
                if (ph < duty) {
                    fx = stride * (0.5f - ph / duty);
                } else {
                    const float q = (ph - duty) / (1.0f - duty);
                    fx = stride * (-0.5f + q);
                    fy = 0.32f * std::sin(kPi * q);
                }
                const V3 hipJ = body.pt({kCx[i], -0.02f, sg * 0.56f});
                V3 footP = root + V3{kFx[i] + fx * strideK, std::max(0.0f, fy * strideK) + 0.03f, sg * kFz[i]};
                const V3 knee = midJoint(hipJ, footP, kL1[i], kL2[i], V3{0, 1.0f, sg * 0.6f});
                const Node up[2] = {{hipJ, 0.12f, 0.12f, 0.12f}, {knee, 0.1f, 0.1f, 0.1f}};
                const Node low[2] = {{knee, 0.095f, 0.095f, 0.095f}, {footP, 0.035f, 0.035f, 0.035f}};
                b.tube(up, 2, 2, b.lod(5, 3), V3{0, 1, 0}, true, [&](float, float, float) { return paint(pale, gloss); }, false, false);
                b.tube(low, 2, b.lod(3, 2), b.lod(5, 3), V3{0, 1, 0}, true,
                       [&](float t, float, float) { return paint(mix(pale, band, 0.5f * t), gloss); }, false, true);
            }
    }

    b.groundOcclusion(0.0f, 0.5f, 0.62f);
    const float h = c.heading;
    b.finish(Xf{{std::cos(h), 0, std::sin(h)}, {0, 1, 0}, {-std::sin(h), 0, std::cos(h)}, {}}, Wildlife::scale(c), V3{0, 0, 0});
}

}  // namespace

void Wildlife::pose(const Critter& c, WildMesh& out, float detail) {
    switch (c.kind) {
    case Kind::Mouse: poseMouse(c, out, detail); break;
    case Kind::Hawk: poseHawk(c, out, detail); break;
    case Kind::Bat: poseBat(c, out, detail); break;
    case Kind::Scorpion: poseScorpion(c, out, detail); break;
    }
}

// The animals are drawn larger than life (a real jerboa would be less than a pixel long): readable at gameplay zoom,
// still small beside a soldier.
float Wildlife::scale(const Critter& c) {
    switch (c.kind) {
    case Kind::Mouse: return c.size;
    case Kind::Hawk: return 0.82f * c.size;
    case Kind::Bat: return 0.85f * c.size;
    case Kind::Scorpion: return 0.85f * c.size;
    }
    return c.size;
}

float Wildlife::reach(const Critter& c) {
    const float k = scale(c);
    switch (c.kind) {
    case Kind::Mouse: return 10.5f * k;
    case Kind::Hawk: return 13.0f * k;
    case Kind::Bat: return 5.5f * k;
    case Kind::Scorpion: return 6.5f * k;
    }
    return 8.0f;
}

float Wildlife::blobRadius(const Critter& c) {
    return (c.kind == Kind::Scorpion ? 3.0f : 2.4f) * scale(c) * std::max(0.0f, 1.0f - c.sink);
}

}  // namespace d2k::render
