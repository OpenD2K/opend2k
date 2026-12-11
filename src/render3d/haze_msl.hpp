#pragma once
// MSL of the "Sandstorm" shroud look (Settings::shroudLook; docs/enhanced-graphics.md "Sandstorm shroud",
// docs/3d-mode.md "Sandstorm shroud"). HLSL twin: the "sandstorm shroud" block of render3d/shaders.hlsl -
// change both together.
//
// The unexplored ground is covered by an opaque storm of wind-blown dust instead of black. hazePattern() is the
// look itself, a pure function of a point on the ground plane (world px; 2D: the map pixel, 3D: where the view
// ray meets a flat plane - never the terrain, so no relief can show through), the wind, the clock, the light and
// the time of day's three dust tones. A haboob, not sky clouds (owner 2026-11-27: "the clouds look like normal
// clouds, which is not possible on Arrakis", "this white wind animation is so off and very fast"): the dust's
// density - big slow masses and dust walls (procedural: they never repeat), three sizes of soft billows and a fine
// turbulence from two small noise textures (render/haze_noise.hpp: height + slopes per texel, mip-mapped, so the
// fine layers fade by themselves where a screen pixel covers many texels) - gives its colour: dark brown curtains
// where it is thick, a lighter ochre where it thins, only a slight light from the sun's / moon's side. Inside it the
// sand's grain: granular mottling and dark specks. Everything drifts slowly; no streaks, nothing pale. Plus rare
// slow surges, warm / cool patches, and the storm's lightning (render/storm_lightning.hpp).
//
// The edge - how the storm ends over the explored ground - is the block after it (hazeFront / hazeOver): stages
// from the full storm through a thinning body, a broken zone of clumps, veils and loose sand, measured from the
// shroud mask's darkness, with the small gusts' puffs (render/storm_gusts.hpp).
//
// haze2d_fs (Enhanced 2D): a custom fragment shader of SDL's GPU renderer (SDL_GPURenderState, like
//   tonemap_fs) drawing the soft shroud mask (render/soft_shroud.*) over the view: the storm with the edge's
//   coverage as alpha (fully opaque wherever the black overlay was black), and beyond the map's edges the storm
//   alone.
// haze3d_fs (3D): a full-screen pass over the resolved scene (vertex shader fxc_vs). The darkness of the
//   surface each pixel shows comes from a half-size depth of the scene (terrain, rocks, models - the ambient
//   occlusion's pre-pass, render3d/ssao.*): its world position -> the shroud mask there (shroudAt, the lit
//   shaders' own rule). While this pass runs the lit shaders darken only the innermost part of the mask's soft
//   band (shroudLit in lights_msl.hpp: black under full shroud as ever), so the pass keeps (1 - coverage) /
//   (1 - that darkness) of the scene and adds the storm times its coverage: lit ground between the dust, never
//   a dark rim; towards full darkness it also covers the scene (alpha 0 -> 1 over d 0.8 .. 0.98), so at full
//   darkness the pixel is the storm alone whatever was drawn there.
// (Split into pieces: MSVC caps one string literal piece at ~16 KB - tools/check_msvc_literals.py.)

namespace d2k::render3d::msl {

// The shared part: uniforms + noise + hazePattern + the edge (prepended to both sources).
inline constexpr const char* kHazeCommon = R"MSL(
#include <metal_stdlib>
using namespace metal;

// render::HazeLook (render/haze_look.hpp). lo / mid / hi: rgb the dust's shadowed folds / body / lit tops and pale
// streaks (sRGB-coded, lit for the time of day); lo.a the relief's strength, mid.a the overall detail strength,
// hi.a the streaks' strength. wind: xy direction (world x, z = 2D y; unit), z clock (s), w world px per screen px
// (2D; the 3D pass measures its own). map: xy map size (px), z 1 = the storm goes on beyond the map (2D).
// sun: xy the ground direction towards the light, z night 0..1. warm: rgb the warm patches' tint.
// flash: the lightning - xy its ground point, z its reach (px), w its glow now; flashCol: rgb its light, a the
// bolt's strength now; bolt: 12 points (xy, zw), 0..7 the channel, 8..11 a branch. puff: the small gusts at the
// storm's end (render/storm_gusts.hpp) - xy a puff's centre, z half its length along the wind, w its strength now.
struct HazeU {
    float4 lo;
    float4 mid;
    float4 hi;
    float4 wind;
    float4 map;
    float4 sun;
    float4 warm;
    float4 flash;
    float4 flashCol;
    float4 bolt[6];
    float4 puff[4];
    float4 disc[24];
};
static float hazeHash(float2 p) {
    float3 p3 = fract(float3(p.x, p.y, p.x) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
static float hazeNoise(float2 p) {
    const float2 i = floor(p), f = p - i;
    const float2 s = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    const float a = hazeHash(i), b = hazeHash(i + float2(1.0, 0.0)), c = hazeHash(i + float2(0.0, 1.0)), d = hazeHash(i + float2(1.0, 1.0));
    return mix(mix(a, b, s.x), mix(c, d, s.x), s.y);
}
// The same value noise with its slope: x = the noise 0..1, yz = d noise / d p.
static float3 hazeNoiseD(float2 p) {
    const float2 i = floor(p), f = p - i;
    const float2 s = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    const float2 ds = 30.0 * f * f * (f * (f - 2.0) + 1.0);
    const float a = hazeHash(i), b = hazeHash(i + float2(1.0, 0.0)), c = hazeHash(i + float2(0.0, 1.0)), d = hazeHash(i + float2(1.0, 1.0));
    const float k1 = b - a, k2 = c - a, k4 = a - b - c + d;
    return float3(a + k1 * s.x + k2 * s.y + k4 * s.x * s.y, ds * (float2(k1, k2) + k4 * s.yx));
}
// One layer of a noise texture (render/haze_noise.hpp) laid over the ground: `pos` the ground point as the layer
// sees it (world px: drifted, warped), `ax` its first axis (unit; the second is its normal), `inv` 1 / its periods
// along them (px), `lod` the mip level. x = height 0..1, yz = the height's slope in the world (per px), w = alpha.
static float4 hzLayer(texture2d<float> T, sampler S, float2 pos, float2 ax, float2 inv, float lod) {
    const float2 cx = float2(-ax.y, ax.x);
    const float4 s = T.sample(S, float2(dot(pos, ax), dot(pos, cx)) * inv, level(lod));
    const float2 g = (s.yz - 0.50196) * 64.25 * inv;  // (the slope code: HazeNoise::kSlopeRange 32 x 255 / 127)
    return float4(s.x, ax * g.x + cx * g.y, s.w);
}
static float hzSeg(float2 p, float2 a, float2 b) {
    const float2 pa = p - a, ba = b - a;
    return length(pa - ba * clamp(dot(pa, ba) / max(dot(ba, ba), 1e-4), 0.0, 1.0));
}
static float2 hzBoltPt(constant HazeU& u, int i) {
    const float4 v = u.bolt[i >> 1];
    return (i & 1) != 0 ? v.zw : v.xy;
}
// The own units' clear discs (render/storm_clear.hpp): how much the storm is faded at ground point p, 0 .. 1 (full inside
// a disc's inner radius z, soft out to its outer radius w).
static float hzClear(float2 p, constant HazeU& u) {
    float k = 0.0;
    for (int i = 0; i < 24; ++i) {
        const float4 q = u.disc[i];
        if (q.w <= 0.0) break;
        const float2 d = p - q.xy;
        if (dot(d, d) < q.w * q.w) k = max(k, 1.0 - smoothstep(q.z, q.w, length(d)));
    }
    return k;
}
// The lightning's light at ground point p (H: the dust top's height there, G its slope): a soft glow from inside
// the dust - weaker under the thick billows, brighter in the folds, the slopes that face the strike a little
// brighter still - and the bolt: a thin jagged line of which the dust hides most, leaving broken pieces and a
// diffuse glow along the rest.
static float3 hzLightning(float2 p, float fp, float H, float2 G, constant HazeU& u) {
    const float2 dl = p - u.flash.xy;
    const float r2 = dot(dl, dl) / (u.flash.z * u.flash.z);
    if (u.flash.w <= 0.0 || r2 >= 1.0) return float3(0.0);
    const float win = (1.0 - r2) * (1.0 - r2);
    const float thin = clamp(1.75 - 1.9 * H, 0.25, 1.6);
    const float face = 1.0 + clamp(dot(G, dl) * rsqrt(dot(dl, dl) + 64.0) * 1.8, -0.6, 1.0);
    float3 c = u.flashCol.rgb * (u.flash.w * win * exp(-1.9 * r2) * thin * face);
    if (u.flashCol.a > 0.0) {
        // (the channel's fine kinks: the point wobbles before its distance to the polyline is taken)
        const float2 pb = p + (float2(hazeNoise(p * (1.0 / 13.0) + 3.7), hazeNoise(p * (1.0 / 13.0) + 41.2)) - 0.5) * 11.0 +
                          (float2(hazeNoise(p * (1.0 / 37.0) + 9.1), hazeNoise(p * (1.0 / 37.0) + 77.7)) - 0.5) * 22.0;
        float dm = 1e9;
        for (int i = 0; i < 7; ++i) dm = min(dm, hzSeg(pb, hzBoltPt(u, i), hzBoltPt(u, i + 1)));
        float db = 1e9;
        for (int i = 8; i < 11; ++i) db = min(db, hzSeg(pb, hzBoltPt(u, i), hzBoltPt(u, i + 1)));
        const float wd = max(1.0 * fp, 1.2);  // the core's half width (px): about one screen px
        const float core = exp(-dm * dm / (wd * wd)) + 0.55 * exp(-db * db / (wd * wd * 0.6));
        const float halo = exp(-min(dm, db * 1.4) / (12.0 + 5.0 * fp));
        // (how much dust lies over it here: most of the bolt stays hidden)
        const float cover = smoothstep(0.27, 0.50, H + (hazeNoise(p * (1.0 / 45.0) + 5.5) - 0.5) * 0.5);
        c += (u.flashCol.rgb * 2.4 + 0.3) * (u.flashCol.a * win * (core * (1.0 - 0.93 * cover) + halo * 0.3));
    }
    return c;
}
)MSL" R"MSL(
// The storm's motion at ground point p (twin of render/storm_motion.hpp - change together): x = the local time (s) every
// drift and evolution of the storm runs on, yz = the extra drift of this area's own wind (px per unit of speed, to
// add to the main wind's w * x). v3 ran on the clock itself; the local time runs at 1/3 .. 1/2 of that: a speed field
// that is a slow wave in time with a phase from large smooth noise (~30 cells), so some areas creep at a third while
// others roll at a half, and the field moves on over minutes. The wind itself turns from area to area: a circular
// deviation of the drift (radius 0.26 and 0.14 of the speed, periods ~100 / ~170 s, phases from noise at ~25 / ~60
// cells), whose displacement stays bounded (no ever-growing shear, nothing smears out over the minutes).
static float3 hzMotion(float2 p, constant HazeU& u) {
    const float t = u.wind.z;
    const float x1 = t * 0.029920 + hazeNoise(p * (1.0 / 980.0) + float2(11.3, 5.7)) * 6.2832;
    const float x2 = t * 0.018644 + hazeNoise(p * (1.0 / 1450.0) + float2(29.1, 3.3)) * 6.2832;
    const float te = 0.416667 * t + 0.0416667 * (33.42 * sin(x1) + 53.64 * sin(x2));
    const float y1 = t * 0.062832 + hazeNoise(p * (1.0 / 800.0) + float2(7.9, 41.3)) * 6.2832;
    const float y2 = t * 0.036960 + hazeNoise(p * (1.0 / 1920.0) + float2(53.1, 17.7)) * 6.2832;
    const float2 dv = 4.138 * float2(sin(y1), -cos(y1)) + 3.788 * float2(sin(y2), -cos(y2));
    return float3(te, dv);
}
// The storm at ground point p (world px); fp = world px per screen px there.
// A haboob seen from above, not sky clouds: a dense, low mass of suspended sand and earth that drifts slowly and
// heavily. Its colour follows its density - dark brown curtains where the dust is thick, a lighter ochre where it
// thins - with only a slight light from the sun's side (no lit tops, nothing pale), and a fine grain of sand inside
// it: granular mottling and dark specks.
static float3 hazePattern(float2 p, float fp, float3 mo, constant HazeU& u, texture2d<float> cloudT, texture2d<float> wispT, sampler ns) {
    const float t = mo.x;  // the local time (hzMotion): the storm's own, slower clock here
    const float2 w = u.wind.xy, n = float2(-w.y, w.x);
    const float2 wd = w * t + mo.yz;  // the drift in "px per unit of speed": the main wind plus this area's own turning
    const float lf = log2(max(fp, 0.03125));
    const float det = u.mid.a;
    const float al = dot(p, w), ac = dot(p, n);
    // A slow, large warp of the layers' look-ups (nothing tiles: no period shows).
    const float2 wpq = (p - wd * 3.0) * (1.0 / 1100.0);
    const float2 wp = (float2(hazeNoise(wpq + float2(5.3, 9.1)), hazeNoise(wpq + float2(41.7, 23.9))) - 0.5) * 320.0;
    // The big shapes (procedural, so they never repeat): slow masses of dust ~1250 px across that drift with the
    // wind (2.5 px/s) and slowly change, mH their density and mD its slope ...
    const float2 q = (p - wd * 2.5) * (1.0 / 1250.0);
    const float3 n0 = hazeNoiseD(q + float2(t * 0.0025, -t * 0.0017));
    const float3 n1 = hazeNoiseD(float2(0.8 * q.x - 0.6 * q.y, 0.6 * q.x + 0.8 * q.y) * 2.07 + float2(17.1 - t * 0.0045, 5.3));
    const float mH = n0.x * 0.64 + n1.x * 0.36;
    const float2 mD = n0.yz * 0.64 + float2(0.8 * n1.y + 0.6 * n1.z, -0.6 * n1.y + 0.8 * n1.z) * 0.745;
    // ... dust walls: now and then a denser, darker bank of dust lying across the wind, and between them thinner,
    // lighter stretches ...
    const float3 nd = hazeNoiseD(float2((al - dot(wd, w) * 4.0) * (1.0 / 2100.0), (ac - dot(wd, n) * 4.0) * (1.0 / 5200.0) + t * 0.0006) + 31.7);
    const float wx = clamp((nd.x - 0.52) / 0.28, 0.0, 1.0);
    const float wall = wx * wx * (3.0 - 2.0 * wx);
    const float2 wallG = (w * (nd.y / 2100.0) + n * (nd.z / 5200.0)) * (6.0 * wx * (1.0 - wx) / 0.28);
    const float thin = 1.0 - smoothstep(0.16, 0.44, nd.x);
    // ... and the gusts: rare, slow surges of heavier air rolling downwind (70 px/s) that thicken the dust a little.
    const float gust = smoothstep(0.62, 0.9, hazeNoise(float2((al - dot(wd, w) * 70.0) * (1.0 / 1800.0), (ac - dot(wd, n) * 70.0) * (1.0 / 2600.0) - t * 0.004) + 71.3));
    // Everything smaller flows along the big shapes' contours (the dust streams round the masses, not through them).
    const float2 flow = float2(-mD.y, mD.x);
    // Billows of dust in three sizes (~1900, ~760 and ~290 px tiles of the cloud noise; 4 / 8 / 13 px/s), each carried
    // by the flow and nudged by the next bigger one, so they roll and change instead of sliding. (Read one mip level
    // up: soft-edged.)
    const float4 c1 = hzLayer(cloudT, ns, p - wd * 4.0 + n * (t * 0.5) + flow * 60.0 + wp, w, float2(1.0 / 1900.0), max(lf - 2.89, 0.0) + 1.0);
    const float2 a2 = float2(0.9397 * w.x - 0.3420 * w.y, 0.3420 * w.x + 0.9397 * w.y);
    const float4 c2 = hzLayer(cloudT, ns, p - wd * 8.0 + flow * 80.0 + wp * 0.5 + c1.yz * 8000.0 + float2(311.0, 173.0), a2, float2(1.0 / 760.0), max(lf - 1.57, 0.0) + 1.0);
    const float2 a3 = float2(0.8192 * w.x + 0.5736 * w.y, -0.5736 * w.x + 0.8192 * w.y);
    const float4 c3 = hzLayer(cloudT, ns, p - wd * 13.0 + flow * 50.0 + float2(97.0, 541.0), a3, float2(1.0 / 290.0), max(lf - 0.18, 0.0) + 1.0);
    // A fine turbulence of the dust (the wisp noise, not stretched; 18 px/s).
    const float2 a4 = float2(0.7660 * w.x - 0.6428 * w.y, 0.6428 * w.x + 0.7660 * w.y);
    const float4 f4 = hzLayer(wispT, ns, p - wd * 18.0 + flow * 40.0 + c2.yz * 5000.0 + float2(419.0, 67.0), a4, float2(1.0 / 430.0), lf + 0.25);
    // The dust's density (0..1) and the slope of its surface - the big shapes carry most of the slope.
    const float H = mH * 0.34 + wall * 0.14 + c1.x * 0.26 + c2.x * 0.17 + c3.x * 0.09;
    const float2 G = mD * (250.0 / 1250.0) + wallG * 220.0 + c1.yz * 190.0 + c2.yz * 48.0 + c3.yz * 8.0;
    // The colour from the density: thick dust towards the dark tone, thin dust towards the lighter one (an ochre,
    // never pale); a slight light from the sun's / moon's side on top.
    float lit = -dot(G, u.sun.xy) * (u.lo.a * det * 0.9);
    lit *= rsqrt(1.0 + lit * lit);
    const float dens = smoothstep(0.38, 0.66, H + wall * 0.06 + gust * 0.04);
    float3 c = u.mid.rgb + (u.hi.rgb - u.mid.rgb) * (saturate((1.0 - dens) * 0.9 + max(lit, 0.0) * 0.35) * det) +
               (u.lo.rgb - u.mid.rgb) * (min(dens * 0.8 + max(-lit, 0.0) * 0.35, 1.0) * det);
    // Warmer (rust) and cooler (earthier) patches; the walls a denser, darker curtain, the thin stretches lighter.
    const float3 cool = 1.0 + (1.0 - u.warm.rgb) * 0.2;
    c *= mix(cool, u.warm.rgb, smoothstep(0.32, 0.68, c1.w) * u.warm.a);
    c *= 1.0 - wall * 0.14;
    c = mix(c, u.hi.rgb, thin * 0.10);
    c *= 1.0 + (f4.x - 0.5) * (0.10 * det);
    // The sand inside it: a granular mottling at two scales (the wisp noise at ~150 / ~60 px tiles: grains of a few
    // px) and dark specks of coarser sand at two depths (the wisp noise's specks), all drifting with the dust.
    // (Darker only, or signed around the dust's own tone - nothing lighter than the dust is ever added.) Faded where
    // a screen pixel covers many world px (the mip levels average them out).
    const float2 pg = p - wd * 13.0 + flow * 50.0;
    const float g1 = wispT.sample(ns, float2(dot(pg, a4), dot(pg, float2(-a4.y, a4.x))) * (1.0 / 150.0) + float2(0.41, 0.13), level(lf + 1.77)).x;
    const float g2 = wispT.sample(ns, float2(dot(pg, a2), dot(pg, float2(-a2.y, a2.x))) * (1.0 / 62.0) + float2(0.07, 0.59), level(lf + 3.05)).x;
    c *= 1.0 + ((g1 - 0.5) * 0.20 + (g2 - 0.5) * 0.24) * det * (1.0 + 0.3 * gust);
    // (the specks ~1 .. 2 px: more of them where the dust is dense)
    const float k1 = wispT.sample(ns, (pg + n * ((mH - 0.5) * 60.0)) * (1.0 / 150.0) + float2(0.13, 0.71), level(lf + 1.77)).w;
    const float k2 = wispT.sample(ns, (p - wd * 21.0) * (1.0 / 210.0) + float2(0.57, 0.29), level(lf + 1.29)).w;
    c *= 1.0 - saturate(smoothstep(0.3, 0.8, k1) * 0.22 + smoothstep(0.35, 0.85, k2) * 0.14) * (0.4 + 0.6 * dens) * det;
    c += hzLightning(p, fp, H, G, u);
    return max(c, float3(0.0));
}

)MSL" R"MSL(
// ---- The edge (separate from the pattern above): how the storm ends over the explored ground. ----
// Not a line: the tail end of a storm passing. From the full storm outwards the dust goes through stages, each
// with its own noise, scale and speed, so they run into each other without rings:
//   1 the full storm (wherever the shroud mask is black: opaque, whatever the rest of this block does);
//   2 its end: the body thinning out in rolling billows;
//   3 a broken zone: separate clumps and strands of dust with the ground showing between them;
//   4 thin veils and long streamers;
//   5 loose sand grains and faint streams low over the ground;
//   and now and then a small gust: a puff of dust that breaks off and drifts a few cells in (render/storm_gusts.hpp).
// Everything is measured from the mask: it is 1 - smoothstep(q) of the distance D to the nearest fully shrouded
// cell, q = (D - 16) / 80 (render/shroud_field.hpp), so its darkness gives D back - within its three-cell band; two
// more look-ups 64 / 128 px upwind follow the dust up to seven cells downwind of the storm. The look-up point is
// first bent by a slow noise (hazeEdgeWarp), so nothing follows the mask's round, cell-built outline. On the storm's
// lee and its sides the stages are squeezed into the band (a sharper, denser end); where the wind carries the
// dust over the ground they trail off in long veils.
static float hazeDist(float d) {  // px from the nearest fully shrouded cell: 16 at d = 1 .. 96 at d = 0
    return 56.0 - 80.0 * sin(asin(2.0 * saturate(d) - 1.0) / 3.0);
}
// How far the edge's look-ups are bent at ground point p (px; +-26, ~500 px wide lobes drifting slowly).
static float2 hazeEdgeWarp(float2 p, float3 mo, constant HazeU& u, texture2d<float> cloudT, sampler ns) {
    const float4 c = cloudT.sample(ns, (p - (u.wind.xy * mo.x + mo.yz) * 4.0) * (1.0 / 540.0) + float2(0.21, 0.67), level(0.0));
    // (none at the map's own edges - the mask's clamped look-ups would run along them -, full again a few cells
    // beyond them, where the world beyond the map thickens into the storm)
    const float2 e = min(p, u.map.xy - p);
    return (c.xw - 0.5) * (2.7 * 40.0 * smoothstep(8.0, 72.0, abs(min(e.x, e.y))));
}
// The world beyond the map (3D with its surroundings, Enhanced 2D with its extended ground): a permanent, distant
// storm that thickens with the distance o (px) from the map's edge - clear at the edge, full ~7 cells out. The lit 3D
// shaders' shroudAt uses the same ramp (lights_msl.hpp / SHROUD_AT). As a darkness for the edge's stages (hazeFront),
// so the storm there breaks up in the same billows, clumps and veils as at the shroud's edge; `hazeBeyondVeil`: the
// thin airlight over that land, rising from nothing at the edge.
static float hazeBeyond(float o) {
    return smoothstep(16.0, 224.0, o);
}
static float hazeBeyondVeil(float o) {
    return 0.3 * smoothstep(0.0, 160.0, o);
}
// The darkness the scene already has where the mask's darkness is d (the lit 3D shaders' shroudLit; 2D: the same
// floor): the storm covers at least this much, so the innermost band is never thinner than the black shroud was.
static float hazeFloor(float d) {
    const float x = saturate((1.0 - d) * 5.0);
    return 1.0 - x * x;
}
struct HzFront {
    float dense;  // stages 2 + 3: the storm's dense dust here (the pattern's colour), 0..1
    float veil;   // stage 4 and the gusts' puffs: thin dust over the ground, 0 .. ~0.5
    float sand;   // stage 5: sand grains and streams (pale), 0 .. ~0.45
};
// The edge at ground point p. dw: the mask's darkness at the bent look-up point, m1 / m2: 64 / 128 px upwind of it.
// widen (smoke4, the sand smoke's base only; 1 elsewhere): the dense dust's ramp stretched - a shallow view sees the band
// edge-on, so its few cells are a few screen px: a gentler ramp keeps the edge soft there.
static HzFront hazeFront(float2 p, float fp, float3 mo, float dw, float m1, float m2, constant HazeU& u, texture2d<float> cloudT,
                         texture2d<float> wispT, sampler ns, float widen = 1.0) {
    const float t = mo.x;
    const float2 w = u.wind.xy, n = float2(-w.y, w.x);
    const float2 wd = w * t + mo.yz;
    const float lf = log2(max(fp, 0.03125));
    const float al = dot(p, w), ac = dot(p, n);
    // X: px from the full storm. Within the band from the mask here - rising steeply towards the band's end, so on the
    // lee and the sides everything is over before it -, further out from the upwind look-ups (the storm upwind of
    // this ground); `up`: how squarely the storm lies upwind (1: its dust blows straight over here).
    const bool here = dw > 0.002;
    const float xb = hazeDist(dw) - 16.0;
    const float xu = min(m1 > 0.002 ? hazeDist(m1) + 48.0 : 1e3, m2 > 0.002 ? hazeDist(m2) + 112.0 : 1e3);
    const float X = min(here ? xb + 220.0 * smoothstep(58.0, 80.0, xb) : 1e3, xu);
    const float up = here ? saturate(1.0 - (xu - xb) / 128.0) : 1.0;
    // The air: the gusts' waves (the pattern's own), soft veils drifting with the wind, broad streamers, low drifting
    // sand, the billows' lobes, the clumps - all slow and heavy, none of it drawn into thin streaks.
    const float gust = smoothstep(0.62, 0.9, hazeNoise(float2((al - dot(wd, w) * 70.0) * (1.0 / 1800.0), (ac - dot(wd, n) * 70.0) * (1.0 / 2600.0) - t * 0.004) + 71.3));
    const float4 vq = wispT.sample(ns, float2(al - dot(wd, w) * 25.0, ac - dot(wd, n) * 25.0) * float2(1.0 / 1100.0, 1.0 / 340.0) + float2(0.31, 0.77), level(lf + 0.98));
    const float vn = vq.x;
    const float sr = wispT.sample(ns, float2(al - dot(wd, w) * 34.0, ac - dot(wd, n) * 34.0 + (vn - 0.5) * 50.0) * float2(1.0 / 1800.0, 1.0 / 520.0) + float2(0.55, 0.08), level(lf + 0.5)).x;
    const float sn = wispT.sample(ns, float2(al - dot(wd, w) * 30.0, ac - dot(wd, n) * 30.0 + (vn - 0.5) * 36.0) * float2(1.0 / 520.0, 1.0 / 200.0) + float2(0.83, 0.19), level(lf + 1.4)).x;
    const float curl = cloudT.sample(ns, (p - wd * 8.0 + n * (t * 1.0)) * (1.0 / 330.0) + float2(0.47, 0.61), level(max(lf - 0.37, 0.0))).x;
    const float lump = cloudT.sample(ns, (p - wd * 12.0 - n * (t * 0.7) + n * ((vn - 0.5) * 30.0)) * (1.0 / 190.0) + float2(0.09, 0.35), level(max(lf + 0.43, 0.0))).x;
    HzFront f;
    // 2 + 3: the storm's end. Its dust thins with the distance - a soft ramp over about three cells - and three
    // noises move that ramp to and fro: rolling billows (lobes ~110 px, 8 px/s), clumps (~60 px, 12 px/s) and
    // soft veils. Near the storm that leaves a body with thin spots, further out separate soft clumps and
    // strands with the ground between them, then nothing - no line anywhere. A gust pushes it out a little.
    // (puffs that grow and thin out in place, each at its own phase and rate: the edge changes shape with the dust
    // itself instead of a pattern sliding under a fixed outline; owner 2026-11-27: "the edges feel just cut")
    const float ph1 = cloudT.sample(ns, (p - wd * 3.0) * (1.0 / 420.0) + float2(0.71, 0.27), level(0.0)).w;
    const float ph2 = cloudT.sample(ns, (p - wd * 5.0 + n * (t * 1.5)) * (1.0 / 230.0) + float2(0.13, 0.89), level(0.0)).w;
    const float grow = (sin(t * 0.31 + ph1 * 25.0) * 0.5) * 0.9 + (sin(t * 0.47 + ph2 * 31.0) * 0.5) * 0.6;
    // (the dense dust is over within about a cell and a half of the full storm - the dissolve sits on the storm's
    // side, so small explored pockets stay readable; owner 2026-11-27)
    const float cov = 1.3 - 1.35 * (X / (44.0 * widen)) + (curl - 0.5) * 1.4 + (lump - 0.5) * 1.1 + (vn - 0.5) * 0.4 + grow * 1.2 + up * gust * 0.2 +
                      0.8 * (1.0 - smoothstep(0.0, 16.0, X));  // (the innermost half cell stays dense: the rim next to full shroud)
    // (a wide soft range: the dust thins out in volume - translucent, lighter puffs - instead of ending along a line)
    f.dense = smoothstep(-0.15, 1.05, cov);
    // 4: thin veils (~340 px across, 25 px/s) and broad streamers (34 px/s): a faint halo all round within the band,
    // out to six cells where the wind carries the dust.
    const float f4 = 1.0 - smoothstep(16.0, 140.0 * (0.9 + 0.1 * gust), X);
    const float halo = here ? 1.0 - smoothstep(6.0, 46.0, xb) : 0.0;
    float veil = max(f4 * (0.02 + 0.12 * smoothstep(0.4, 0.78, vn) + 0.08 * smoothstep(0.62, 0.86, sr)) * (0.6 + 0.8 * saturate(grow + 0.5)),
                     halo * (0.02 + 0.16 * smoothstep(0.4, 0.74, (lump + vn) * 0.5)));
    // The small gusts: ragged tongues of dust (their head downwind, a tail behind), let out as far as stage 5.
    const float f5 = 1.0 - smoothstep(24.0, 150.0, X);
    float puff = 0.0;
    for (int i = 0; i < 4; ++i) {
        const float4 q = u.puff[i];
        const float2 dl = p - q.xy;
        const float pa = dot(dl, w) / q.z, pc = dot(dl, n) / (q.z * 0.42);
        const float r2 = pa * pa * (pa > 0.0 ? 1.7 : 0.75) + pc * pc;
        puff = max(puff, q.w * saturate(1.0 - r2));
    }
    veil = 1.0 - (1.0 - veil) * (1.0 - puff * (0.35 + 0.65 * smoothstep(0.25, 0.7, (vn + lump) * 0.5)) * smoothstep(0.0, 0.35, f5) * 1.4);
    f.veil = min(veil, 0.5);
    // 5: loose sand - darker grains drifting along (50 px/s) and faint soft drifts low over the ground (30 px/s).
    const float grain = wispT.sample(ns, float2(al - dot(wd, w) * 50.0, ac - dot(wd, n) * 50.0) * float2(1.0 / 420.0, 1.0 / 260.0) + float2(0.13, 0.71), level(lf + 0.8)).w;
    f.sand = f5 * min(smoothstep(0.55, 0.84, sn) * (0.10 + 0.04 * gust) + smoothstep(0.1, 0.55, grain) * (0.08 + 0.05 * gust), 0.3);
    return f;
}
// The storm over its dust over the ground, at least `lowest` of it (the scene's own darkness: hazeFloor). The dense
// dust is veil-coloured where thin - the dust's lighter ochre, never a dark muddy ring - and the pattern where dense;
// the veils and the sand keep that earthy tone (nothing pale).
struct HzOver {
    float3 rgb;  // the colour times its coverage
    float a;     // the coverage
};
static HzOver hazeOver(HzFront f, float lowest, float3 pattern, constant HazeU& u) {
    const float3 veil = mix(u.mid.rgb, u.hi.rgb, 0.4);
    // (the veils and the sand belong to the open ground: none of them left where the floor reaches 1 - there the
    // storm is its pattern alone)
    const float fv = f.veil * (1.0 - lowest), fs = f.sand * (1.0 - lowest);
    const float aD = 1.0 - (1.0 - fv) * (1.0 - fs);
    HzOver o;
    o.rgb = mix(veil, pattern, smoothstep(0.08, 0.6, f.dense)) * f.dense +
            (mix(u.mid.rgb, u.hi.rgb, 0.5) * fs + mix(u.mid.rgb, u.hi.rgb, 0.55) * (fv * (1.0 - fs))) * (1.0 - f.dense);
    o.a = f.dense + (1.0 - f.dense) * aD;
    const float more = max(lowest - o.a, 0.0);  // (the innermost band: the pattern up to the floor)
    o.rgb += pattern * more;
    o.a += more;
    return o;
}
// Fades the storm by k (hzClear) but never below `lowest` - the black shroud's own darkness there: shrouded ground
// stays covered (a disc reaching over it changes nothing), only the dust over revealed ground thins.
static HzOver hazeClearOver(HzOver o, float k, float lowest) {
    if (k > 0.0) {
        const float a2 = max(o.a * (1.0 - k), lowest);
        o.rgb *= a2 / max(o.a, 1e-4);
        o.a = a2;
    }
    return o;
}
)MSL";

// haze2d_fs: SDL's GPU-renderer vertex stage (colour at location 0, uv at location 1; the drawn texture - the soft
// shroud mask, its uv 0..1 over the map and beyond for the view outside it - in slot 0, the noise textures in
// slots 1 / 2, uniforms in buffer 0).
inline constexpr const char* kHaze2d = R"MSL(
struct Hz2In {
    float4 color [[user(locn0)]];
    float2 uv [[user(locn1)]];
};
// The mask's darkness at map pixel q. Beyond the map with u.map.z 2 (the ground beyond drawn under the storm:
// MapRenderer::drawBeyondGround - only explored cells of the map, mirrored / repeated): the edge's darkness (an
// unexplored edge's storm goes on) over the distant storm's ramp (hazeBeyond). With u.map.z 1 (the storm alone beyond the map): full
// darkness there, rising over the map's last 16 px - the edge's stages within half a cell.
static float hz2Dark(float2 q, float k, constant HazeU& u, texture2d<float> mask, sampler maskSamp) {
    const float2 m = u.map.xy;
    float d = mask.sample(maskSamp, clamp(q / m, 0.0, 1.0), level(0.0)).a * k;
    if (u.map.z > 1.5) {
        const float2 o = max(max(-q, q - m), float2(0.0));
        if (o.x + o.y > 0.0) d = 1.0 - (1.0 - d) * (1.0 - hazeBeyond(length(o)));
    } else if (u.map.z > 0.5) {
        const float2 e = min(q, u.map.xy - q);
        d = max(d, 1.0 - smoothstep(0.0, 16.0, min(e.x, e.y)));
    }
    return d;
}
fragment float4 haze2d_fs(Hz2In in [[stage_in]], constant HazeU& u [[buffer(0)]], texture2d<float> mask [[texture(0)]],
                          sampler maskSamp [[sampler(0)]], texture2d<float> cloudT [[texture(1)]], sampler ns [[sampler(1)]],
                          texture2d<float> wispT [[texture(2)]], sampler ns2 [[sampler(2)]]) {
    const float2 p = in.uv * u.map.xy;
    const float d = hz2Dark(p, in.color.a, u, mask, maskSamp);
    const bool deep = d >= 0.999;  // deep in the storm: the pattern alone
    const float3 mo = hzMotion(p, u);
    HzFront f;
    f.dense = 1.0;
    f.veil = f.sand = 0.0;
    if (!deep) {
        // The edge: the mask at the bent point and 64 / 128 px upwind of it; clear ground with no storm near is left.
        const float2 pw = p + hazeEdgeWarp(p, mo, u, cloudT, ns);
        const float dw = hz2Dark(pw, in.color.a, u, mask, maskSamp);
        const float m1 = hz2Dark(pw - u.wind.xy * 64.0, in.color.a, u, mask, maskSamp);
        const float m2 = hz2Dark(pw - u.wind.xy * 128.0, in.color.a, u, mask, maskSamp);
        if (max(max(d, dw), max(m1, m2)) < 0.002) return float4(0.0);
        f = hazeFront(p, u.wind.w, mo, dw, m1, m2, u, cloudT, wispT, ns);
        // (the ground beyond the map: the storm's thin airlight over it)
        if (u.map.z > 1.5) f.veil = max(f.veil, hazeBeyondVeil(length(max(max(-p, p - u.map.xy), float2(0.0)))));
    }
    const float lowest = hazeFloor(d);
    float3 pat = u.mid.rgb;
    if (max(f.dense, lowest) > 0.003) pat = hazePattern(p, u.wind.w, mo, u, cloudT, wispT, ns);
    if (deep) return float4(pat, 1.0);
    const HzOver o = hazeClearOver(hazeOver(f, lowest, pat, u), hzClear(p, u), lowest);
    return float4(o.rgb / max(o.a, 1e-4), o.a);
}
)MSL";

// haze3d_fs: full screen over the scene target (fxc_vs). Slot 0 = the half-size scene depth, slots 1 / 2 = the noise
// textures (as in haze2d_fs), slot 3 = the shroud mask (linear clamp). Uniform buffer 0 = HazeU, 1 = Haze3U.
inline constexpr const char* kHaze3d = R"MSL(
struct Hz3In {
    float4 pos [[position]];
};
struct Haze3U {
    float4 eye;    // xyz the camera, w the haze plane's height (world px)
    float4 fwd;    // xyz view direction (unit), w tan of half the horizontal field of view
    float4 right;  // xyz screen right (unit), w tan of half the vertical field of view
    float4 up;     // xyz screen up (unit), w near plane
    float4 view;   // xy the scene viewport (px), z far plane, w the depth's scale (its px per scene px)
    float4 tex;    // xy 1 / the depth texture's size, z darkness where nothing was drawn (the void), w the map edge fade on
    float4 edge;   // the world beyond the map (PointLightsU::edge; x 0 = off)
    float4 xtra;   // x the edge's dust thins with the surface's height over the storm's floor: its scale (px; 0 = off - v5 / 3D Classic;
                   // > 0 also: the sand smoke's base - eased mask in slot 4, no veils beyond the band), y the edge ramp's widening,
                   // w the stereo eye's NDC x shift (Camera3D::ndcShiftX: its off-axis projection; 0 mono)
};
// The shroud at world point p (xz px) - twin of shroudAt in lights_msl.hpp (the lit shaders' rule): x = its darkness
// (the storm's), y = the darkness the lit shaders gave the surface there (shroudLit: with this pass on they darken
// only the innermost band; the map's edge fade as it is).
static float2 hz3Shroud(float2 p, constant HazeU& u, constant Haze3U& v, texture2d<float> T, sampler S) {
    const float2 m = u.map.xy;
    const float2 o = max(max(-p, p - m), float2(0.0));
    float s;
    if (v.edge.x < 0.5 || o.x + o.y <= 0.0) {
        s = T.sample(S, p / m).a;
    } else if (dot(o, o) >= 224.0 * 224.0) {
        s = 1.0;  // (the world beyond the map: the full storm from 7 cells out, whatever the edge shows)
    } else {
        const float d = length(o);
        const float2 e = clamp(p, float2(0.0), m);
        const float r = 80.0 * smoothstep(0.0, 96.0, d);
        const float wgt = o.x / (o.x + o.y);
        float a = 0.0, sum = 0.0;
        for (int i = -3; i <= 3; ++i) {
            const float k = exp(-float(i * i) / 5.0), of = float(i) * (r / 3.0);
            float val = 0.0;
            if (wgt > 0.0) val += wgt * T.sample(S, float2(e.x, clamp(e.y + of, 0.0, m.y)) / m, level(0.0)).a;
            if (wgt < 1.0) val += (1.0 - wgt) * T.sample(S, float2(clamp(e.x + of, 0.0, m.x), e.y) / m, level(0.0)).a;
            a += k * val;
            sum += k;
        }
        // (the lit shaders' storm rule, both modes: the edge's darkness - an unexplored edge's storm goes on - over
        // the distant storm's ramp)
        s = 1.0 - (1.0 - a / sum) * (1.0 - hazeBeyond(d));
    }
    float lit = hazeFloor(s);
    if (v.tex.w > 0.5) {  // (no world beyond the map: the terrain's thin fade into the black at the map edge)
        const float2 e = min(p, m - p);
        const float fade = 1.0 - smoothstep(0.0, 8.0, min(e.x, e.y));
        s = max(s, fade);
        lit = max(lit, fade);
    }
    return float2(s, lit);
}
static float3 hz3Ray(float2 px, constant Haze3U& v) {
    const float2 ndc = float2(px.x / v.view.x * 2.0 - 1.0, 1.0 - px.y / v.view.y * 2.0);
    return v.fwd.xyz + v.right.xyz * ((ndc.x + v.xtra.w) * v.fwd.w) + v.up.xyz * (ndc.y * v.right.w);
}
// The surface the depth texel q (its px) shows: xy = hz3Shroud there, zw = its ground point (world xz; where nothing
// was drawn: full darkness at the haze plane's point g).
static float4 hz3Dark(float2 q, float2 g, constant HazeU& u, constant Haze3U& v, depth2d<float> D, sampler DS, texture2d<float> T, sampler S) {
    const float z = D.sample(DS, q * v.tex.xy, level(0));
    if (z >= 0.99999) return float4(v.tex.z, v.tex.z, g);
    const float n = v.up.w, f = v.view.z;
    const float dist = n * f / (f - z * (f - n));
    const float3 P = v.eye.xyz + hz3Ray(q / v.view.w, v) * dist;
    return float4(hz3Shroud(P.xz, u, v, T, S), P.xz);
}
// The mask's darkness at ground point q for the edge's other look-ups (hazeFront): the mask, and beyond the map
// the distant storm (hazeBeyond; none: the stages within the map's last 16 px).
static float hz3Upwind(float2 q, constant HazeU& u, constant Haze3U& v, texture2d<float> T, sampler S) {
    const float2 m = u.map.xy;
    float s = T.sample(S, clamp(q, float2(0.0), m) / m, level(0.0)).a;
    if (v.edge.x > 0.5) s = max(s, hazeBeyond(length(max(max(-q, q - m), float2(0.0)))));
    if (v.tex.w > 0.5) {  // (the map's edge: the stages in its last 16 px; the scene's own 8 px fade is the floor)
        const float2 e = min(q, m - q);
        s = max(s, 1.0 - smoothstep(0.0, 16.0, min(e.x, e.y)));
    }
    return s;
}
fragment float4 haze3d_fs(Hz3In in [[stage_in]], constant HazeU& u [[buffer(0)]], constant Haze3U& v [[buffer(1)]],
                          depth2d<float> depth [[texture(0)]], sampler ds [[sampler(0)]], texture2d<float> cloudT [[texture(1)]],
                          sampler ns [[sampler(1)]], texture2d<float> wispT [[texture(2)]], sampler ns2 [[sampler(2)]],
                          texture2d<float> mask [[texture(3)]], sampler ms [[sampler(3)]], texture2d<float> eased [[texture(4)]],
                          sampler es [[sampler(4)]]) {
    const float2 px = in.pos.xy;
    // The haze's ground point: where the view ray meets the flat haze plane (never the terrain: no relief shows).
    // (Its footprint from the derivatives: before any early return.)
    const float3 r = hz3Ray(px, v);
    const float t = r.y < -1e-4 ? min((v.eye.w - v.eye.y) / r.y, v.view.z) : v.view.z;
    const float2 g = v.eye.xz + r.xz * t;
    const float fp = max(length(dfdx(g)), length(dfdy(g)));
    // The darkness: the four nearest depth texels' surfaces, blended bilinearly (smooth at the half-size depth's
    // silhouettes; the darkness of each texel is exact for the surface it holds) - and so their ground point.
    // (a full-size depth - the sand smoke's base, smoke2 - is read half a texel off: its four taps make a 2 x 2 box, a
    // one-pixel soft edge beside the multisampled geometry instead of stairs; the half-size depth as before)
    const float2 h = px * v.view.w - (v.view.w > 0.99 ? 1.0 : 0.5);
    const float2 b = floor(h), f = h - b;
    const float4 d00 = hz3Dark(b + float2(0.5, 0.5), g, u, v, depth, ds, mask, ms);
    const float4 d10 = hz3Dark(b + float2(1.5, 0.5), g, u, v, depth, ds, mask, ms);
    const float4 d01 = hz3Dark(b + float2(0.5, 1.5), g, u, v, depth, ds, mask, ms);
    const float4 d11 = hz3Dark(b + float2(1.5, 1.5), g, u, v, depth, ds, mask, ms);
    const float4 dm = mix(mix(d00, d10, f.x), mix(d01, d11, f.x), f.y);
    // (smoke4, the sand smoke's base - xtra.x > 0: the storm's darkness is the larger of the mask's and its time-eased copy's
    // (slot 4): a reveal dissolves over 2 .. 3 s with ragged edges, a darkening shows at once, and the coverage is never
    // below the real mask's; the lit shaders' floor stays the real mask's)
    const bool smoke = v.xtra.x > 0.0;
    float d = saturate(dm.x);
    const float lit = saturate(dm.y);
    // (the eased copy only matters on the map and where the mask is not full already: one look-up there)
    if (smoke && d < 0.999 && all(dm.zw >= float2(0.0)) && all(dm.zw <= u.map.xy))
        d = max(d, eased.sample(es, dm.zw / u.map.xy, level(0.0)).a);
    const bool deep = d >= 0.999;  // deep in the storm: the pattern alone
    const float3 mo = hzMotion(g, u);
    HzFront e;
    e.dense = 1.0;
    e.veil = e.sand = 0.0;
    if (!deep) {
        // The edge (hazeFront): the mask at the surface's bent point and 64 / 128 px upwind of it; clear ground with
        // no storm near is left as it is.
        const float2 pw = dm.zw + hazeEdgeWarp(g, mo, u, cloudT, ns);
        float dw = hz3Upwind(pw, u, v, mask, ms);
        float m1 = hz3Upwind(pw - u.wind.xy * 64.0, u, v, mask, ms), m2 = hz3Upwind(pw - u.wind.xy * 128.0, u, v, mask, ms);
        if (smoke) {
            dw = max(dw, hz3Upwind(pw, u, v, eased, es));
            m1 = max(m1, hz3Upwind(pw - u.wind.xy * 64.0, u, v, eased, es));
            m2 = max(m2, hz3Upwind(pw - u.wind.xy * 128.0, u, v, eased, es));
        }
        if (max(max(d, dw), max(m1, m2)) < 0.002) return float4(0.0);
        e = hazeFront(g, fp, mo, dw, m1, m2, u, cloudT, wispT, ns, smoke ? v.xtra.y : 1.0);
        // (smoke4: no veils or loose sand beyond the shroud's band - no flat patches left on revealed ground)
        if (smoke) {
            const float kb = smoothstep(0.02, 0.3, dw);
            e.veil *= kb;
            e.sand *= kb;
        }
        // (smoke3: dust hugs the ground - on a surface standing above the storm's floor, a cliff face, the edge's billows
        // and veils thin with its height; the floor below - the black shroud's own darkness - stays)
        if (v.xtra.x > 0.0) {
            const float zc = depth.sample(ds, px * v.view.w * v.tex.xy, level(0));
            if (zc < 0.99999) {
                const float zd = v.up.w * v.view.z / (v.view.z - zc * (v.view.z - v.up.w));
                const float hs = max(v.eye.y + r.y * zd - v.eye.w, 0.0);
                const float fall0 = exp(-hs / v.xtra.x);
                // (none towards full darkness - exactly none from 0.98: no hidden surface's height shapes the opaque storm)
                const float kd = smoothstep(0.8, 0.98, d);
                const float fall = kd >= 1.0 ? 1.0 : mix(fall0, 1.0, kd);
                e.dense *= fall;
                e.veil *= fall;
                e.sand *= fall;
            }
        }
        // (the world beyond the map: its thin airlight over the land)
        if (v.edge.x > 0.5) e.veil = max(e.veil, hazeBeyondVeil(length(max(max(-dm.zw, dm.zw - u.map.xy), float2(0.0)))));
    }
    float3 pat = u.mid.rgb;
    if (max(e.dense, lit) > 0.003) pat = hazePattern(g, fp, mo, u, cloudT, wispT, ns);
    if (deep) return float4(pat, 1.0);
    float kc = hzClear(dm.zw, u);
    // (smoke4: the own units' clear zones get a ragged, storm-like rim instead of a circle - fixed world noise)
    if (smoke && kc > 0.0)
        kc = saturate(kc * 1.5 + (hazeNoise(dm.zw * (1.0 / 23.0) + 7.1) * 0.65 + hazeNoise(dm.zw * (1.0 / 9.0) + 2.3) * 0.35 - 0.5) * 0.9);
    const HzOver o = hazeClearOver(hazeOver(e, lit, pat, u), kc, lit);
    // The scene is already lit x (1 - lit) - the lit shaders' own darkness there -, so keeping (1 - coverage) /
    // (1 - lit) of it leaves lit x (1 - coverage); towards full darkness it is covered whatever was drawn (alpha -> 1
    // over d 0.8 .. 0.98).
    return float4(o.rgb, max(1.0 - (1.0 - o.a) / max(1.0 - lit, 1e-3), smoothstep(0.8, 0.98, d)));
}
)MSL";

// The volumetric storm (3D Reimagined; docs/3d-mode.md "Volumetric sandstorm"), three passes after kHaze3d (its helpers):
//   haze3dmap_fs  - the dust map: a world-space texture over the map and 256 px round it (k world px per texel), each texel
//                   the storm's column there as v5 drew it over the ground - r = its coverage (hazeOver's alpha: the edge's
//                   stages, the world beyond the map's veil, the shroud's floor; 1 where the mask is black), g = the share of
//                   the storm's pattern in its colour (the rest the veils' tone), b = the dust top's height (0..1, from the
//                   pattern's big masses: thick dust stands higher), a = the shroud's darkness there;
//   haze3dvol_fs  - half resolution (the half-size scene depth's texels): each view ray marched through the dust layer
//                   (y yLo .. its top) in N jittered steps up to the surface it shows - or, where that surface is under
//                   full shroud, up to the ground plane, so nothing hidden shapes the result. Density = the column's optical
//                   depth -ln(1 - coverage) spread over the column as 4 (1 - y / top)^3 / top: dense at the ground, thinning
//                   to nothing at its billowing top, and a vertical ray over flat ground gets exactly v5's coverage. Out:
//                   r opacity, g the pattern's share, b the light (single scattering towards the light: the dust above a
//                   point shades it), a where the dust is seen (its weighted distance / far);
//   haze3dcomp_fs - full resolution over the scene: the march upsampled (bilinear, weighted by depth likeness to the nearest
//                   texel), the storm's pattern (hazePattern, unchanged) at the point where the dust is seen, and v5's floor
//                   and blend: at least the shroud's own darkness at the surface (hazeFloor), opaque towards full darkness.
inline constexpr const char* kHaze3dVol = R"MSL(
struct Haze3VU {
    float4 region;  // xy the dust map's world origin (px), zw its world size (px)
    float4 vol;     // x the march's floor below the camera's ground (px, < 0), y its top above it (px), z -, w the steps
    float4 light;   // x the light's height (sin of its elevation), y / z the darkest / brightest light, w 0 = no jitter, else 1 + frame
    float4 misc;    // x 1 / steps, y the dust's scale height H (px), z a plume's extra (x H), w the density gain
    float4 sun;     // xyz towards the light (unit), w the self-shadow probe's length (px)
    float4 noise;   // x 1 / the 3D noise's period (per px), y its rise (px/s), z the warp's strength, w the drift scale
    float4 prevEye;    // the temporal resolve: last frame's camera in this frame's coordinates - xyz eye, w 1 = history valid
    float4 prevFwd;    // xyz, w tan of half the horizontal field of view
    float4 prevRight;  // xyz, w tan of half the vertical field of view
    float4 prevUp;     // xyz, w the new frame's weight
    float4 prevShift;  // x last frame's NDC x shift (the same eye's: Camera3D::ndcShiftX; 0 mono)
};
// The ground the dust lies on at p (world px): the terrain's height (slot 4 of the map pass, R16: (h + 64) / 512) - but the
// camera's flat ground (planeY) where the shroud is full, so nothing hidden ever shapes the dust.
static float hzGroundRaw(float2 p, constant Haze3VU& vu, texture2d<float> hgt, sampler hs) {
    return hgt.sample(hs, (p - vu.region.xy) / vu.region.zw, level(0.0)).r * 512.0 - 64.0 - vu.vol.z;  // (relative to planeY)
}
static float hzGround(float2 p, float s, constant Haze3U& v, constant Haze3VU& vu, texture2d<float> hgt, sampler hs) {
    const float k = smoothstep(0.8, 0.98, s);
    return k >= 1.0 ? v.eye.w : mix(hzGroundRaw(p, vu, hgt, hs), v.eye.w, k);
}
// Where the dust rises in plumes (0..1): slow large noise drifting with the storm.
static float hzPlume(float2 p, float3 mo, constant HazeU& u, texture2d<float> cloudT, sampler ns) {
    const float2 wd = u.wind.xy * mo.x + mo.yz;
    const float2 q = (p - wd * 5.0) * (1.0 / 520.0);
    const float a = hazeNoise(q + float2(3.1, 7.7) + mo.x * 0.004);
    const float c = cloudT.sample(ns, (p - wd * 8.0) * (1.0 / 700.0) + float2(0.37, 0.11), level(1.0)).w;
    return smoothstep(0.55, 0.85, a * 0.6 + c * 0.5);
}
fragment float4 haze3dmap_fs(Hz3In in [[stage_in]], constant HazeU& u [[buffer(0)]], constant Haze3U& v [[buffer(1)]],
                             constant Haze3VU& vu [[buffer(2)]], texture2d<float> cloudT [[texture(1)]], sampler ns [[sampler(1)]],
                             texture2d<float> wispT [[texture(2)]], sampler ns2 [[sampler(2)]], texture2d<float> mask [[texture(3)]],
                             sampler ms [[sampler(3)]], texture2d<float> hgt [[texture(4)]], sampler hs [[sampler(4)]]) {
    const float k = vu.region.z / v.view.x;  // world px per texel (view.xy: the map's texels here)
    const float2 p = vu.region.xy + in.pos.xy * k;
    const float3 mo = hzMotion(p, u);
    const float pl = hzPlume(p, mo, u, cloudT, ns);
    const float2 sh = hz3Shroud(p, u, v, mask, ms);
    const float d = saturate(sh.x), lowest = saturate(sh.y);
    const float hG = hzGround(p, d, v, vu, hgt, hs);
    const float gEnc = saturate((hG - v.eye.w + 64.0) / 320.0);
    // b: the dust's height scale, / (1 + plume extra): plumes rise only deep in the storm, and near revealed ground the
    // dust stays low (0.4 x H at the band's open end) - units on revealed cells next to the storm are not buried.
    const float hm = (0.4 + 0.6 * d * d) * (1.0 + vu.misc.z * pl * d * d * d * d) / (1.0 + vu.misc.z);
    if (d >= 0.999) return float4(1.0, 1.0, hm, gEnc);
    // Low ground (lower than the ground 64 px round it: hollows, the foot of a cliff) holds more dust.
    float avg = 0.0;
    for (int i = 0; i < 4; ++i) {
        const float2 o = float2(i == 0 ? 64.0 : i == 1 ? -64.0 : 0.0, i == 2 ? 64.0 : i == 3 ? -64.0 : 0.0);
        avg += hzGround(p + o, hz3Upwind(p + o, u, v, mask, ms), v, vu, hgt, hs);
    }
    const float low = saturate((avg * 0.25 - hG) / 40.0);
    const float2 pw = p + hazeEdgeWarp(p, mo, u, cloudT, ns);
    const float dw = hz3Upwind(pw, u, v, mask, ms);
    const float m1 = hz3Upwind(pw - u.wind.xy * 64.0, u, v, mask, ms), m2 = hz3Upwind(pw - u.wind.xy * 128.0, u, v, mask, ms);
    const float beyond = v.edge.x > 0.5 ? hazeBeyondVeil(length(max(max(-p, p - u.map.xy), float2(0.0)))) : 0.0;
    if (max(max(d, dw), max(m1, m2)) < 0.002 && beyond <= 0.0) return float4(0.0, 1.0, hm, gEnc);
    HzFront e = hazeFront(p, k, mo, dw, m1, m2, u, cloudT, wispT, ns);
    e.veil = max(e.veil, beyond);
    // (the column's colour is linear in the pattern's: its share from two evaluations)
    const HzOver o1 = hazeOver(e, lowest, float3(1.0), u), o0 = hazeOver(e, lowest, float3(0.0), u);
    const float a = saturate(o1.a);
    const float aLow = 1.0 - pow(1.0 - min(a, 0.999), 1.0 + 0.8 * low);
    return float4(aLow, saturate((o1.rgb.g - o0.rgb.g) / max(a, 1e-4)), hm, gEnc);
}
)MSL" R"MSL(
// The march's jitter: interleaved gradient noise, a new offset every frame (Jimenez' animated form) - the temporal resolve
// (haze3dres_fs) averages it out, so no screen-space pattern is left to crawl when the camera moves.
static float hzIgn(float2 q, float frame) {
    q += 5.588238 * frame;
    return fract(52.9829189 * fract(dot(q, float2(0.06711056, 0.00583715))));
}
// The smoke's 3D structure at q (noise space): two octaves of the tiling 3D noise, warped by a third.
static float hzSmoke(float3 q, float warp, texture3d<float> N, sampler S) {
    const float w = N.sample(S, q * 0.43 + float3(0.31, 0.17, 0.73), level(0.0)).r;
    q += (w - 0.5) * warp;
    return N.sample(S, q, level(0.0)).r * 0.62 + N.sample(S, q * 2.03 + float3(0.5, 0.2, 0.9), level(0.0)).r * 0.38;
}
fragment float4 haze3dvol_fs(Hz3In in [[stage_in]], constant HazeU& u [[buffer(0)]], constant Haze3U& v [[buffer(1)]],
                             constant Haze3VU& vu [[buffer(2)]], depth2d<float> depth [[texture(0)]], sampler ds [[sampler(0)]],
                             texture2d<float> mask [[texture(3)]], sampler ms [[sampler(3)]], texture2d<float> dust [[texture(4)]],
                             sampler dsm [[sampler(4)]], texture3d<float> nz [[texture(5)]], sampler nzs [[sampler(5)]]) {
    const float2 q = in.pos.xy;
    const float3 r = hz3Ray(q / v.view.w, v);
    const float rl = length(r);
    const float z = depth.sample(ds, q * v.tex.xy, level(0));
    const float n = v.up.w, f = v.view.z;
    float tHit = f, dHit = v.tex.z;
    if (z < 0.99999) {
        tHit = n * f / (f - z * (f - n));
        dHit = hz3Shroud((v.eye.xyz + r * tHit).xz, u, v, mask, ms).x;
    }
    // Where the surface is under full shroud the ray goes on to the camera's flat ground: nothing hidden shapes the dust.
    const float tFloor = r.y < -1e-4 ? (v.eye.w - v.eye.y) / r.y : f;
    const float kEnd = smoothstep(0.8, 0.98, dHit);
    const float tEnd = min(kEnd >= 1.0 ? tFloor : mix(tHit, tFloor, kEnd), f);  // (exactly tFloor: not a rounding of the hidden depth)
    // A ray to revealed ground keeps its dust thinner (0.6 of it), and one to an own unit / building at the storm's edge
    // (its clear disc, render/storm_clear.hpp) passes through a clear cylinder: the dust in front of it thins by 90 %.
    // (Full shroud at the surface: 1 - such a ray is opaque storm whatever its dust.)
    const float kc = (z < 0.99999 && dHit < 0.8) ? hzClear((v.eye.xyz + r * tHit).xz, u) : 0.0;
    const float thin = mix(0.6, 1.0, smoothstep(0.3, 0.9, dHit)) * (1.0 - 0.9 * kc);
    const float yLo = v.eye.w + vu.vol.x, yHi = v.eye.w + vu.vol.y;
    float tA = 0.0, tB = tEnd;
    if (abs(r.y) > 1e-5) {
        const float ta = (yHi - v.eye.y) / r.y, tb = (yLo - v.eye.y) / r.y;
        tA = max(min(ta, tb), 0.0);
        tB = min(max(ta, tb), tEnd);
    } else if (v.eye.y > yHi || v.eye.y < yLo) {
        tB = 0.0;
    }
    if (tB <= tA) return float4(0.0, 1.0, 1.0, tEnd / f);
    // The smoke drifts with the storm's wind at v5's mean speed (5/12 of its clock) and rises slowly - one offset for
    // the whole world, so its structure is anchored in the world and never moves with the camera.
    const float te = u.wind.z * 0.416667;
    const float2 wd = u.wind.xy * te * vu.noise.w;
    const float3 o3 = float3(-wd.x, -te * vu.noise.y - v.eye.w, -wd.y);
    const int N = int(vu.vol.w);
    const float span = tB - tA;
    const float j = vu.light.w > 0.5 ? hzIgn(q, vu.light.w - 1.0) : 0.5;
    const float2 inv = 1.0 / vu.region.zw;
    const float3 sunP = vu.sun.xyz * vu.sun.w;
    float T = 1.0, sF = 0.0, sL = 0.0, sT = 0.0;
    for (int i = 0; i < N; ++i) {
        // (the steps crowd towards the ray's end, where it meets the ground and the dust is densest)
        const float s = (float(i) + j) * vu.misc.x;
        const float t = tA + span * (1.0 - (1.0 - s) * (1.0 - s));
        const float dl = span * 2.0 * (1.0 - s) * vu.misc.x * rl;
        const float3 P = v.eye.xyz + r * t;
        const float4 m = dust.sample(dsm, (P.xz - vu.region.xy) * inv, level(0.0));
        if (m.r <= 0.0) continue;
        const float hG = m.a * 320.0 - 64.0 + v.eye.w;
        const float H = vu.misc.y * (1.0 + vu.misc.z) * max(m.b, 0.05);
        const float h = max(P.y - hG, 0.0);
        const float prof = exp(-h / H);
        if (prof < 0.004) continue;
        const float3 nq = (P + o3) * vu.noise.x;
        const float sm = hzSmoke(nq, vu.noise.z, nz, nzs);
        // Dense at the ground, ragged higher up: only the thick pockets and wisps of the noise survive up there.
        const float shape = smoothstep(0.30, 0.78, sm + 0.42 * prof);
        const float tc = -log(1.0 - min(m.r, 0.999));
        const float rho = tc / H * prof * shape * vu.misc.w * thin;
        const float a = 1.0 - exp(-rho * dl);
        if (a <= 0.0) continue;
        // Smoke light: the density a short way towards the light shades it (lit edges, dark undersides).
        const float profS = exp(-max(h + sunP.y, 0.0) / H);
        const float shS = smoothstep(0.30, 0.78, hzSmoke(nq + sunP * vu.noise.x, vu.noise.z, nz, nzs) + 0.42 * profS);
        const float occ = tc / H * profS * shS * vu.misc.w * vu.sun.w;
        const float lt = mix(vu.light.y, vu.light.z, exp(-occ * 0.9)) * (0.92 + 0.12 * (1.0 - prof));
        const float wgt = T * a;
        sF += wgt * m.g;
        sL += wgt * lt;
        sT += wgt * t;
        T *= 1.0 - a;
        if (T < 0.003) break;
    }
    const float A = 1.0 - T;
    if (A < 1e-4) return float4(0.0, 1.0, 1.0, tEnd / f);
    return float4(A, sF / A, sL / A, sT / A / f);
}
// The temporal resolve (half resolution): this frame's march blended into last frame's resolved result, found where the
// dust it shows was last frame (the seen point reprojected with last frame's camera), clamped to this frame's 3x3
// neighbourhood (no ghosting) - the jitter's noise averages out, nothing stays fixed on the screen. Slot 4 = this frame's
// march, slot 5 = the history (linear).
fragment float4 haze3dres_fs(Hz3In in [[stage_in]], constant HazeU& u [[buffer(0)]], constant Haze3U& v [[buffer(1)]],
                             constant Haze3VU& vu [[buffer(2)]], texture2d<float> cur [[texture(4)]], sampler cs [[sampler(4)]],
                             texture2d<float> hist [[texture(5)]], sampler hs [[sampler(5)]]) {
    const float2 q = in.pos.xy;
    const float4 c = cur.sample(cs, q * v.tex.xy, level(0.0));
    if (vu.prevEye.w < 0.5) return c;
    float4 mn = c, mx = c;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) {
            if (x == 0 && y == 0) continue;
            const float4 s = cur.sample(cs, (q + float2(x, y)) * v.tex.xy, level(0.0));
            mn = min(mn, s);
            mx = max(mx, s);
        }
    const float3 P = v.eye.xyz + hz3Ray(q / v.view.w, v) * (c.a * v.view.z);
    const float3 dp = P - vu.prevEye.xyz;
    const float zf = dot(dp, vu.prevFwd.xyz);
    if (zf <= 1.0) return c;
    const float2 ndc = float2(dot(dp, vu.prevRight.xyz) / (zf * vu.prevFwd.w) - vu.prevShift.x, dot(dp, vu.prevUp.xyz) / (zf * vu.prevRight.w));
    const float2 qp = float2((ndc.x + 1.0) * 0.5 * v.view.x, (1.0 - ndc.y) * 0.5 * v.view.y) * v.view.w;
    if (any(qp < float2(0.0)) || any(qp > v.view.xy * v.view.w)) return c;
    const float4 h = clamp(hist.sample(hs, qp * v.tex.xy, level(0.0)), mn, mx);
    return mix(h, c, vu.prevUp.w);
}
fragment float4 haze3dcomp_fs(Hz3In in [[stage_in]], constant HazeU& u [[buffer(0)]], constant Haze3U& v [[buffer(1)]],
                              constant Haze3VU& vu [[buffer(2)]], depth2d<float> depth [[texture(0)]], sampler ds [[sampler(0)]],
                              texture2d<float> cloudT [[texture(1)]], sampler ns [[sampler(1)]], texture2d<float> wispT [[texture(2)]],
                              sampler ns2 [[sampler(2)]], texture2d<float> mask [[texture(3)]], sampler ms [[sampler(3)]],
                              texture2d<float> volT [[texture(5)]], sampler vs [[sampler(5)]]) {
    const float2 px = in.pos.xy;
    // v5's footprint (where the ray meets the flat plane), scaled to where the dust is seen; before any early return.
    const float3 r = hz3Ray(px, v);
    const float tP = r.y < -1e-4 ? min((v.eye.w - v.eye.y) / r.y, v.view.z) : v.view.z;
    const float2 g = v.eye.xz + r.xz * tP;
    const float fpP = max(length(dfdx(g)), length(dfdy(g)));
    // The surface's darkness as v5 (the four nearest depth texels, bilinear) ...
    const float2 h = px * v.view.w - 0.5;
    const float2 b = floor(h), f = h - b;
    const float4 d00 = hz3Dark(b + float2(0.5, 0.5), g, u, v, depth, ds, mask, ms);
    const float4 d10 = hz3Dark(b + float2(1.5, 0.5), g, u, v, depth, ds, mask, ms);
    const float4 d01 = hz3Dark(b + float2(0.5, 1.5), g, u, v, depth, ds, mask, ms);
    const float4 d11 = hz3Dark(b + float2(1.5, 1.5), g, u, v, depth, ds, mask, ms);
    const float4 dm = mix(mix(d00, d10, f.x), mix(d01, d11, f.x), f.y);
    const float d = saturate(dm.x), lit = saturate(dm.y);
    // ... and the march, weighted by how like the nearest texel's depth each texel's is (no dust across silhouettes).
    const float2 o4[4] = {float2(0.5, 0.5), float2(1.5, 0.5), float2(0.5, 1.5), float2(1.5, 1.5)};
    const float bw[4] = {(1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y};
    float zl[4];
    for (int i = 0; i < 4; ++i) {
        const float zz = depth.sample(ds, (b + o4[i]) * v.tex.xy, level(0));
        zl[i] = v.up.w * v.view.z / (v.view.z - zz * (v.view.z - v.up.w));
    }
    // (towards full darkness plain bilinear: the depths there are of hidden ground and must not shape anything)
    const int ni = (f.x < 0.5 ? 0 : 1) + (f.y < 0.5 ? 0 : 2);
    const float kh = smoothstep(0.8, 0.98, d);
    float4 vm = float4(0.0);
    float ws = 0.0;
    for (int i = 0; i < 4; ++i) {
        const float wgt = bw[i] * (kh >= 1.0 ? 1.0 : mix(exp(-abs(zl[i] - zl[ni]) / (0.03 * zl[ni])), 1.0, kh)) + 1e-5;
        vm += wgt * volT.sample(vs, (b + o4[i]) * v.tex.xy, level(0.0));
        ws += wgt;
    }
    vm /= ws;
    const float A = saturate(vm.r);
    if (A < 0.002 && lit < 0.002 && d < 0.002) return float4(0.0);
    // The pattern where the dust is seen (it billows with the dust's top: the view's tilt shows its depth).
    const float tc = max(vm.a * v.view.z, 1.0);
    // (moved along the view's ground direction by its height: on the dust's steep faces the pattern still changes
    // with height instead of smearing into vertical streaks)
    const float2 fh = normalize(v.fwd.xz + float2(1e-5, 0.0));
    const float2 pv = v.eye.xz + r.xz * tc + fh * (v.eye.y - v.eye.w + r.y * tc);
    const float2 pc = mix(g, pv, 0.5);  // (half way to v5's plane point: the march's steps leave no contour bands)
    // (tilted, the pattern's fine grain is read a little softer: soft sand smoke, not a grainy sheet; top down as v5)
    const float fp = fpP * clamp(tc / max(tP, 1.0), 0.25, 4.0) * mix(2.2, 1.0, abs(v.fwd.y));
    const float3 pat = hazePattern(pc, fp, hzMotion(pc, u), u, cloudT, wispT, ns);
    const float3 veil = mix(u.mid.rgb, u.hi.rgb, 0.45);
    HzOver o;
    o.rgb = (pat * vm.g + veil * (1.0 - vm.g)) * (vm.b * A);
    o.a = A;
    const float more = max(lit - o.a, 0.0);  // (v5's floor: at least the shroud's own darkness, the pattern up to it)
    o.rgb += pat * more;
    o.a += more;
    if (d >= 0.999 && o.a >= 0.999) return float4(o.rgb / o.a, 1.0);
    o = hazeClearOver(o, hzClear(dm.zw, u), lit);
    return float4(o.rgb, max(1.0 - (1.0 - o.a) / max(1.0 - lit, 1e-3), smoothstep(0.8, 0.98, d)));
}
)MSL";

// The sand smoke (3D Reimagined default since smoke 2026-11-27; docs/3d-mode.md "Sand smoke"): over v5's flat storm (the
// opaque base, haze3d_fs) many large soft puffs placed in the WORLD over shrouded ground, drawn as camera-facing impostors
// of round dust blobs at half resolution and blended order-independently (weighted blended OIT: no sorting, nothing pops
// when the camera turns), then composited over the scene.
//   haze3dpuff_vs - one puff per instance (6 vertices from vertex_id, no vertex buffer): instance -> a slot of a world grid
//                   (spacing grid.w, the grid's first slot grid.xy, nx = grid.z) and one of K lifecycles per slot. Each
//                   lifecycle is born, drifts with v5's local wind (hzMotion's twin pfMotion), grows, turns and fades, then
//                   starts again elsewhere in its slot: everything from a hash of the slot, the lifecycle and its
//                   incarnation - the same storm every frame, anchored in the world, independent of the camera. The mask
//                   (slot 0) at the puff and round it gives where it may stand, how big, how high and how thick it is: none
//                   over explored ground, small and low at the storm's edge, tall and dense deep inside it. Its ground: the
//                   terrain's height (slot 1) at the edge, the camera's flat ground under full shroud (nothing hidden
//                   shapes a puff). The quad's axes: a world-horizontal direction turned by the puff's spin, projected onto
//                   the plane facing the eye - so a puff turns with the world, never with the camera.
//   haze3dpuff_fs - the blob's density from the tiling 3D noise (slot 1) on the sphere the impostor stands for, in the
//                   puff's own frame (it turns with the puff, never with the camera), a soft-particle fade against the scene's
//                   half-size depth (slot 0) - which, where the surface is under full shroud, is replaced by the camera's
//                   flat ground (exactly as the march did: nothing hidden shapes the result) -, the own units' clear discs
//                   (at the puff's centre: by its place in the world),
//                   and smoke light from the impostor's sphere normal: lit towards the sun, dark undersides, bright thin
//                   edges, darker low down, the storm's lightning. Out: target 0 premultiplied colour x weight, target 1 the
//                   coverage (the blend multiplies the revealage by 1 - a).
//   haze3dpuffc_fs - full resolution over the scene (fxc_vs): the two targets resolved (colour / weight sum, coverage = 1 -
//                   revealage), premultiplied over the scene; the target's alpha kept.
inline constexpr const char* kHaze3dPuff = R"MSL(
struct PuffVU {
    float4 eye;     // xyz the camera (y relative to the camera's ground), w the camera's ground (world y, for the height texture)
    float4 fwd;     // xyz, w tan of half the horizontal field of view
    float4 right;   // xyz, w tan of half the vertical field of view
    float4 up;      // xyz, w near plane
    float4 view;    // x far plane, y the camera's distance, z the storm's clock (s), w the tallest puff's height (px)
    float4 grid;    // xy the grid's first slot, z its slots per row, w the spacing (px)
    float4 wind;    // xy the wind (unit), zw the map's size (px)
    float4 region;  // the height texture: xy its world origin, zw its world size (px)
    float4 flags;   // x the world beyond the map on, y the map edge fade on, z lifecycles per slot, w the alpha gain
    float4 size;    // x / y the smallest / largest radius (px), z / w the shortest / longest life (s)
    float4 disc[24];  // the own units' clear discs (HazeU's: render/storm_clear.hpp)
    float4 shift;     // x the stereo eye's NDC x shift (Camera3D::ndcShiftX; 0 mono)
};
struct PfOut {
    float4 pos [[position]];
    float2 q;      // the quad's corner -1..1
    float4 sd;     // x the puff's spin (rad), yz its noise seed, w its erosion
    float4 dat;    // x the impostor plane's view depth, y radius, z alpha, w height 0..1
    float3 ax;     // the quad's world axes (unit)
    float3 ay;
    float3 ctr;    // its centre (world, y relative)
    float tint;
};
static float4 pfHash4(float2 c, float k) {
    float4 p4 = fract(float4(c.x, c.y, k, c.x + c.y * 1.37 + k * 3.11) * float4(0.1031, 0.1030, 0.0973, 0.1099));
    p4 += dot(p4, p4.wzxy + 33.33);
    return fract((p4.xxyz + p4.yzzw) * p4.zywx);
}
// hzMotion's twin (render/storm_motion.hpp) at clock t: x the local time, yz the area's own drift.
static float3 pfMotion(float2 p, float t) {
    const float x1 = t * 0.029920 + hazeNoise(p * (1.0 / 980.0) + float2(11.3, 5.7)) * 6.2832;
    const float x2 = t * 0.018644 + hazeNoise(p * (1.0 / 1450.0) + float2(29.1, 3.3)) * 6.2832;
    const float te = 0.416667 * t + 0.0416667 * (33.42 * sin(x1) + 53.64 * sin(x2));
    const float y1 = t * 0.062832 + hazeNoise(p * (1.0 / 800.0) + float2(7.9, 41.3)) * 6.2832;
    const float y2 = t * 0.036960 + hazeNoise(p * (1.0 / 1920.0) + float2(53.1, 17.7)) * 6.2832;
    return float3(te, 4.138 * float2(sin(y1), -cos(y1)) + 3.788 * float2(sin(y2), -cos(y2)));
}
// The storm's darkness at ground point q (hz3Upwind's rule, explicit level: vertex stage).
static float pfDark(float2 q, constant PuffVU& u, texture2d<float> T, sampler S) {
    const float2 m = u.wind.zw;
    float s = T.sample(S, clamp(q, float2(0.0), m) / m, level(0.0)).a;
    if (u.flags.x > 0.5) s = max(s, hazeBeyond(length(max(max(-q, q - m), float2(0.0)))));
    if (u.flags.y > 0.5) {
        const float2 e = min(q, m - q);
        s = max(s, 1.0 - smoothstep(0.0, 16.0, min(e.x, e.y)));
    }
    return s;
}
vertex PfOut haze3dpuff_vs(uint vid [[vertex_id]], uint iid [[instance_id]], constant PuffVU& u [[buffer(0)]],
                           texture2d<float> mask [[texture(0)]], sampler ms [[sampler(0)]], texture2d<float> hgt [[texture(1)]],
                           sampler hs [[sampler(1)]]) {
    const float2 corners[6] = {float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1)};
    const float2 c = corners[vid % 6];
    PfOut o;
    o.pos = float4(2.0, 2.0, 2.0, 1.0);  // (culled: outside the clip volume)
    o.q = c;
    o.sd = float4(0.0);
    o.dat = float4(0.0);
    o.ax = o.ay = o.ctr = float3(0.0);
    o.tint = 1.0;
    const uint K = uint(u.flags.z), nx = uint(u.grid.z);
    const uint slot = iid / K, k = iid - slot * K;
    const float2 cell = u.grid.xy + float2(float(slot % nx), float(slot / nx));
    const float S = u.grid.w, t = u.view.z;
    const float4 h0 = pfHash4(cell, float(k));
    const float life = mix(u.size.z, u.size.w, h0.x);
    const float ph = t / life + h0.y + float(k) / float(K);
    const float inc = floor(ph), age = ph - inc;
    const float4 s1 = pfHash4(cell + float2(inc * 0.6180, inc * 0.3819), float(k) + 11.0);
    const float4 s2 = pfHash4(cell.yx + float2(inc * 0.4142, inc * 0.7320), float(k) + 23.0);
    // Born somewhere in its slot, carried by the storm's local wind since (6 px per unit of v5's drift: the billows' pace).
    const float2 base = (cell + 0.5 + (s1.xy - 0.5) * 0.9) * S;
    const float3 mN = pfMotion(base, t), mB = pfMotion(base, t - age * life);
    const float2 pos = base + (u.wind.xy * (mN.x - mB.x) + (mN.yz - mB.yz)) * 6.0;
    const float d = pfDark(pos, u, mask, ms);
    if (d < 0.85) return o;  // (smoke4: well on the storm's side of the soft band - no puff at a cliff on explored ground)
    // How deep in the storm: the mask round it (2.5 and 5 cells out) - tall, big, dense puffs only well inside.
    const float e1 = 80.0, e2 = 160.0;
    const float r1 = min(min(pfDark(pos + float2(e1, 0.0), u, mask, ms), pfDark(pos - float2(e1, 0.0), u, mask, ms)),
                         min(pfDark(pos + float2(0.0, e1), u, mask, ms), pfDark(pos - float2(0.0, e1), u, mask, ms)));
    const float r2 = min(min(pfDark(pos + float2(e2, e2) * 0.7071, u, mask, ms), pfDark(pos - float2(e2, e2) * 0.7071, u, mask, ms)),
                         min(pfDark(pos + float2(e2, -e2) * 0.7071, u, mask, ms), pfDark(pos - float2(e2, -e2) * 0.7071, u, mask, ms)));
    const float deep = smoothstep(0.6, 1.0, min(d, r1));
    const float tall = mix(0.25, 1.0, deep) * mix(0.4, 1.0, smoothstep(0.75, 1.0, r2));
    // Billow towers and valleys: a slow world-space field (~8 cells, drifting with the wind, read at the puff's birth point)
    // piles the puffs into tall columns with lower, darker dust between them - the tops lit, the valleys in shadow.
    const float2 tq = (base - u.wind.xy * (mB.x * 6.0)) * (1.0 / 270.0);
    const float tower = smoothstep(0.3, 0.75, hazeNoise(tq + float2(13.7, 4.1)) * 0.7 + hazeNoise(tq * 2.3 + float2(2.9, 8.3)) * 0.3);
    const float env = smoothstep(0.0, 0.22, age) * (1.0 - smoothstep(0.6, 1.0, age));
    float alpha = env * smoothstep(0.85, 0.99, d) * mix(0.55, 1.15, deep) * mix(0.55, 1.0, mix(tower, 1.0, 1.0 - deep)) * mix(0.7, 1.0, s2.z) * u.flags.w;
    if (alpha < 0.004) return o;
    const float R = mix(u.size.x, u.size.y, s1.z) * mix(0.6, 1.0, deep) * mix(0.75, 1.15, tower * deep) * (0.78 + mix(0.45, 0.3, deep) * age);
    // Its ground: the terrain at the edge, the camera's flat ground under full shroud.
    const float kG = smoothstep(0.8, 0.98, d);
    const float hT = hgt.sample(hs, (pos - u.region.xy) / u.region.zw, level(0.0)).r * 512.0 - 64.0 - u.eye.w;
    const float gy = kG >= 1.0 ? 0.0 : mix(hT, 0.0, kG);
    const float hf = (0.12 + 0.88 * tower) * (0.35 + 0.65 * s1.w) * tall;
    const float3 ctr = float3(pos.x, gy + R * 0.3 + u.view.w * hf + age * mix(0.45, 0.15, deep) * R, pos.y);
    const float3 vdir = ctr - u.eye.xyz;
    const float zc = dot(vdir, u.fwd.xyz);
    {   // A puff standing at an own unit's clear disc (render/storm_clear.hpp) mostly clear - by its own place in the world,
        // never by what lies behind it on the screen (that would change it as the camera turns).
        float kc = 0.0;
        for (int di = 0; di < 24; ++di) {
            const float4 dq = u.disc[di];
            if (dq.w <= 0.0) break;
            const float2 dd = pos - dq.xy;
            if (dot(dd, dd) < dq.w * dq.w) kc = max(kc, 1.0 - smoothstep(dq.z, dq.w, length(dd)));
        }
        alpha *= 1.0 - 0.9 * kc;
    }
    if (zc < u.up.w) return o;
    alpha *= smoothstep(u.up.w + 0.3 * R, u.up.w + 1.5 * R, zc);  // (right in front of the eye: faded, never cut)
    if (alpha < 0.004) return o;
    const float3 vd = normalize(vdir);
    const float spin = s2.x * 6.2832 + t * (s2.y - 0.5) * mix(0.22, 0.05, deep);
    const float3 a = float3(cos(spin), 0.0, sin(spin));
    float3 ax = a - dot(a, vd) * vd;
    ax = dot(ax, ax) > 1e-6 ? normalize(ax) : u.right.xyz;
    const float3 ay = cross(vd, ax);
    const float3 W = ctr + (ax * c.x + ay * c.y) * R;
    const float3 rel = W - u.eye.xyz;
    const float z = max(dot(rel, u.fwd.xyz), u.up.w);
    o.pos = float4(dot(rel, u.right.xyz) / u.fwd.w - u.shift.x * z, dot(rel, u.up.xyz) / u.right.w, 0.5 * z, z);
    o.sd = float4(spin, s2.w * 7.31, s1.y * 5.17, age * (1.0 - deep) * 0.5);  // (edge puffs erode into wisps as they age)
    o.dat = float4(zc, R, alpha, saturate((ctr.y - gy) / (u.view.w + u.size.y)));
    o.ax = ax;
    o.ay = ay;
    o.ctr = ctr;
    o.tint = 0.93 + 0.14 * s1.y;
    return o;
}
)MSL" R"MSL(
struct PuffFU {
    float4 sun;   // xyz towards the light (unit), w the soft-particle fade (x radius)
    float4 misc;  // x the camera's distance, y the OIT weight's depth scale (px per factor e)
};
struct PfTargets {
    float4 accum [[color(0)]];
    float4 reveal [[color(1)]];
};
fragment PfTargets haze3dpuff_fs(PfOut in [[stage_in]], constant HazeU& u [[buffer(0)]], constant Haze3U& v [[buffer(1)]],
                                 constant PuffFU& pu [[buffer(2)]], depth2d<float> depth [[texture(0)]], sampler ds [[sampler(0)]],
                                 texture3d<float> nz [[texture(1)]], sampler nzs [[sampler(1)]], texture2d<float> mask [[texture(3)]],
                                 sampler ms [[sampler(3)]]) {
    PfTargets o;
    o.accum = float4(0.0);
    o.reveal = float4(0.0);
    const float r2 = dot(in.q, in.q);
    if (r2 >= 1.0) return o;
    const float rr = sqrt(r2), bulge = sqrt(1.0 - r2);
    // The blob's shape from 3D noise on the sphere the impostor stands for, read in the puff's own frame (it turns with
    // the puff's spin, never with the camera): turning or tilting the view shows another side of the same blob.
    const float3 vd = normalize(in.ctr - v.eye.xyz);
    const float3 sp = in.ax * in.q.x + in.ay * in.q.y - vd * bulge;
    const float cs = cos(in.sd.x), sn = sin(in.sd.x);
    const float3 lp = float3(cs * sp.x - sn * sp.z, sp.y, sn * sp.x + cs * sp.z);
    const float3 sd3 = float3(in.sd.y, in.sd.z, in.sd.y + in.sd.z);
    const float nA = nz.sample(nzs, lp * 0.2 + sd3, level(0.0)).r;
    const float nB = nz.sample(nzs, lp * 0.42 + sd3 * 1.7 + 0.37, level(0.0)).r;
    const float edge = rr * (1.0 + (nA - 0.5) * 1.2 + (nB - 0.5) * 0.5);
    const float core = 1.0 - smoothstep(0.30, 0.90, edge - (nB - 0.5) * 0.25);
    float den = core * (0.7 + 0.45 * nB) + (1.0 - core) * smoothstep(0.58, 0.8, nB * 0.65 + nA * 0.35) * 0.3 * (1.0 - smoothstep(0.7, 0.95, rr));
    den *= 1.0 - smoothstep(0.82, 0.98, rr);
    den = saturate((den - in.sd.w) / max(1.0 - in.sd.w, 0.05));  // (edge puffs erode into wisps as they age)
    if (den < 0.004) return o;
    const float R = in.dat.y;
    // (the impostor's front 0.4 x radius before its centre: a puff whose centre lies behind a hill does not show over its crest)
    const float zf = in.dat.x - R * 0.25 * bulge;
    // The scene behind it - the camera's flat ground where that surface is under full shroud.
    const float2 q = in.pos.xy;
    const float3 r = hz3Ray(q / v.view.w, v);
    const float zd = depth.sample(ds, q * v.tex.xy, level(0));
    const float n = v.up.w, f = v.view.z;
    float zs = f, dHit = v.tex.z;
    float2 P = float2(0.0);
    if (zd < 0.99999) {
        zs = n * f / (f - zd * (f - n));
        P = v.eye.xz + r.xz * zs;
        dHit = hz3Shroud(P, u, v, mask, ms).x;
    }
    const float zFloor = r.y < -1e-4 ? (v.eye.w - v.eye.y) / r.y : f;
    const float kEnd = smoothstep(0.8, 0.98, dHit);
    const float zEnd = min(kEnd >= 1.0 ? zFloor : mix(zs, zFloor, kEnd), f);
    const float soft = saturate((zEnd - zf) / (pu.sun.w * R * 0.6 + 6.0));
    const float a = saturate(den * in.dat.z * soft);
    if (a < 0.002) return o;
    // Smoke light: the impostor's sphere normal - lit towards the sun (wrapped), dark undersides, the thin edges bright
    // (light through the dust), the thick core and the low puffs darker.
    // (the billows' relief: the noise's slope across the blob bends the sphere's normal - lumps lit on their sun side)
    // (the noise's slope across the quad from the screen derivatives - chain rule through q's own: no extra samples)
    const float2 nq = float2(dfdx(nB), dfdy(nB));
    const float2 qx = dfdx(in.q), qy = dfdy(in.q);
    const float det = qx.x * qy.y - qx.y * qy.x;
    const float2 gq = abs(det) > 1e-8 ? float2(qy.y * nq.x - qx.y * nq.y, -qy.x * nq.x + qx.x * nq.y) / det : float2(0.0, 0.0);
    const float gx = clamp(gq.x * 0.6, -2.5, 2.5), gy = clamp(gq.y * 0.6, -2.5, 2.5);
    const float3 nrm = normalize(sp - vd * 0.15 - (in.ax * gx + in.ay * gy) * 0.35);
    const float dif = saturate(dot(nrm, pu.sun.xyz) * 0.55 + 0.45);
    const float under = saturate(-nrm.y);
    const float Lb = saturate(0.70 * dif + 0.45 * in.dat.w - 0.12 - 0.25 * under);
    // (thin dust - a puff's rim, the gaps between puffs where only rims overlap - takes a light mid tone: never dark lines)
    const float L = mix(0.56, Lb, smoothstep(0.12, 0.65, den));
    // (the dust's tones by the light, and a brightness range of its own: the dusk / night tones lie close together)
    float3 col = (L < 0.5 ? mix(u.lo.rgb, u.mid.rgb, L * 2.0) : mix(u.mid.rgb, u.hi.rgb, (L - 0.5) * 2.0)) * (0.62 + 0.62 * L);
    col *= in.tint;
    // The storm's lightning lights the puffs round its strike, the thin ones most.
    if (u.flash.w > 0.0) {
        // Lit from inside: the puffs round the strike glow, the thin dust most (light through it).
        const float2 dl = in.ctr.xz - u.flash.xy;
        const float rf = dot(dl, dl) / (u.flash.z * u.flash.z);
        if (rf < 1.0) col += u.flashCol.rgb * (u.flash.w * (1.0 - rf) * (1.0 - rf) * exp(-1.9 * rf) * (0.7 + 0.9 * (1.0 - den)) * (0.7 + 0.3 * dif) * 1.3);
        // The bolt seen through the dust: its channel where this pixel's view ray meets the storm's floor (the base draws
        // it there, with the same wobble), soft and diffused by the dust in front - never hidden behind the puffs.
        if (u.flashCol.a > 0.0) {
            const float2 g = v.eye.xz + r.xz * zFloor;
            const float2 dg = g - u.flash.xy;
            const float rg = dot(dg, dg) / (u.flash.z * u.flash.z);
            if (rg < 1.0) {
                const float2 pb = g + (float2(hazeNoise(g * (1.0 / 13.0) + 3.7), hazeNoise(g * (1.0 / 13.0) + 41.2)) - 0.5) * 11.0 +
                                  (float2(hazeNoise(g * (1.0 / 37.0) + 9.1), hazeNoise(g * (1.0 / 37.0) + 77.7)) - 0.5) * 22.0;
                float dm = 1e9, db = 1e9;
                for (int k = 0; k < 7; ++k) dm = min(dm, hzSeg(pb, hzBoltPt(u, k), hzBoltPt(u, k + 1)));
                for (int k = 8; k < 11; ++k) db = min(db, hzSeg(pb, hzBoltPt(u, k), hzBoltPt(u, k + 1)));
                const float core = exp(-dm * dm / 36.0) + 0.55 * exp(-db * db / 22.0);
                const float halo = exp(-min(dm, db * 1.4) / 20.0);
                col += (u.flashCol.rgb * 2.4 + 0.3) * (u.flashCol.a * (1.0 - rg) * (1.0 - rg) * (core * 0.8 + halo * 0.35) * (0.5 + 0.5 * (1.0 - den)));
            }
        }
    }
    // (weighted blended OIT: the nearer a puff is to the eye than the surface behind it, the more it weighs - e per
    // misc.y px: nearly sorted, front billows in front, yet nothing to sort and nothing that pops)
    const float wgt = exp(clamp((zEnd - zf) / pu.misc.y, 0.0, 6.0)) * a;
    o.accum = float4(col * a, a) * wgt;
    o.reveal = float4(a);
    return o;
}
)MSL" R"MSL(
// The resolve over the scene, upsampled jointly with the full-resolution depth (smoke2: a plain bilinear upsample let the
// puffs bleed over nearer hills in coarse steps): each of the four nearest low-res texels weighs by its bilinear share
// times how well the depth it was drawn against (the full-res depth at its centre, as the puff pass read it) matches this
// pixel's own - at a hill's silhouette the hill's pixels take the hill's texels (no smoke there), the sky behind takes
// the storm's: a crisp, correct edge, no halo, no stairs.
struct PuffCU {
    float4 scale;  // xy a low-res texel's size in full-res px, zw the low-res targets' size (texels)
    float4 depth;  // xy 1 / the full-res depth's size, z near plane, w far plane
};
// The depth at full-res px q as the puffs see it: the surface's view depth - but the storm's floor where that surface lies
// under full shroud (the hidden relief must never weigh anything; as haze3dpuff_fs).
static float pfDepthAt(float2 q, constant PuffCU& c, constant HazeU& u, constant Haze3U& v, depth2d<float> D, sampler DS,
                       texture2d<float> M, sampler MS) {
    const float z = D.sample(DS, q * c.depth.xy, level(0));
    const float3 r = hz3Ray(q, v);
    const float f = c.depth.w;
    const float zFloor = r.y < -1e-4 ? min((v.eye.w - v.eye.y) / r.y, f) : f;
    if (z >= 0.99999) return zFloor;
    const float zs = c.depth.z * f / (f - z * (f - c.depth.z));
    const float k = smoothstep(0.8, 0.98, hz3Shroud(v.eye.xz + r.xz * zs, u, v, M, MS).x);
    return k >= 1.0 ? zFloor : mix(zs, zFloor, k);
}
// That depth at each low-res texel's centre, once per frame (the resolve then reads it instead of computing it nine times).
fragment float4 haze3dpfz_fs(Hz3In in [[stage_in]], constant HazeU& u [[buffer(0)]], constant Haze3U& v [[buffer(1)]],
                             constant PuffCU& c [[buffer(2)]], depth2d<float> dfull [[texture(2)]], sampler ds [[sampler(2)]],
                             texture2d<float> mask [[texture(3)]], sampler ms [[sampler(3)]]) {
    return float4(pfDepthAt((floor(in.pos.xy) + 0.5) * c.scale.xy, c, u, v, dfull, ds, mask, ms));
}
fragment float4 haze3dpuffc_fs(Hz3In in [[stage_in]], constant HazeU& u [[buffer(0)]], constant Haze3U& v [[buffer(1)]],
                               constant PuffCU& c [[buffer(2)]], texture2d<float> accum [[texture(0)]], sampler as [[sampler(0)]],
                               texture2d<float> reveal [[texture(1)]], sampler rs [[sampler(1)]], depth2d<float> dfull [[texture(2)]],
                               sampler ds [[sampler(2)]], texture2d<float> mask [[texture(3)]], sampler ms [[sampler(3)]],
                               texture2d<float> zlo [[texture(4)]], sampler zs [[sampler(4)]]) {
    const float2 px = in.pos.xy;
    const float zp = pfDepthAt(px, c, u, v, dfull, ds, mask, ms);
    // (the 3 x 3 low-res texels round the pixel, a soft spatial falloff: at a silhouette some texel always lies on this
    // pixel's own side - with only the four nearest, a pixel next to a hill could find none and take the hill's, in steps)
    const float2 h = px / c.scale.xy - 0.5;
    const float2 b = floor(h + 0.5);
    float4 sum = float4(0.0);
    float ws = 0.0;
    for (int k = 0; k < 9; ++k) {
        const float2 o = float2(float(k % 3) - 1.0, float(k / 3) - 1.0);
        const float2 t = clamp(b + o, float2(0.0), c.scale.zw - 1.0);
        const float zl = zlo.read(uint2(t)).r;
        const float2 dd = t - h;
        const float w = exp(-dot(dd, dd) * 1.6) * (exp(-abs(zl - zp) / (0.015 * zp + 1.0)) + 1e-6);
        const float cov = 1.0 - reveal.read(uint2(t)).r;
        const float4 A = accum.read(uint2(t));
        sum += w * float4(A.rgb / max(A.a, 1e-5) * cov, cov);
        ws += w;
    }
    const float4 r = sum / max(ws, 1e-12);
    if (r.a < 0.002) return float4(0.0);
    return r;
}
// The puffs' mask (smoke2): the shroud mask eased over time per texel - a reveal thins the smoke over about a second
// (exp. ease-out, tau 0.33 s), a darkening that is not a full re-shroud (a unit's light moving on) brings it back only
// slowly (tau 4 s), a fully shrouded texel (load / restart) at once. In time only, per world texel: nothing follows the
// camera. Only the puffs read it - the opaque base keeps the real mask, so what is hidden stays hidden.
struct SmoothU {
    float4 k;  // x the frame's time (s), y the slow return factor, z 1 = history valid, w a linear step
};
fragment float4 haze3dsm_fs(Hz3In in [[stage_in]], constant SmoothU& s [[buffer(0)]], texture2d<float> cur [[texture(0)]],
                            sampler cs [[sampler(0)]], texture2d<float> prev [[texture(1)]], sampler ps [[sampler(1)]]) {
    const uint2 q = uint2(in.pos.xy);
    const float c = cur.read(q).a;
    if (s.k.z < 0.5 || c >= 0.999) return float4(c);
    const float p = prev.read(q).a;
    // (smoke4: a reveal eases out over 2 .. 3 s, its speed varied per texel by fixed noise - the clearing edge breaks up into
    // ragged lobes instead of following the sight radius's circle)
    const float2 fq = float2(q);
    const float nz = hazeNoise(fq * (1.0 / 5.3) + 3.1) * 0.65 + hazeNoise(fq * (1.0 / 1.9) + 8.7) * 0.35;
    const float kx = exp(-s.k.x / (0.75 * (0.45 + 1.1 * nz)));
    const float d = c < p ? max(c, c + (p - c) * kx - s.k.w) : min(c, c + (p - c) * s.k.y + s.k.w * 0.1);
    return float4(d);
}
)MSL";

}  // namespace d2k::render3d::msl
