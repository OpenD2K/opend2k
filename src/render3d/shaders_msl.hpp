#pragma once
// Metal Shading Language sources of the 3D mode, compiled at runtime by SDL_gpu's Metal backend
// (SDL_GPU_SHADERFORMAT_MSL). Resource slots follow SDL_CreateGPUShader's MSL rules: uniform
// buffers at [[buffer(0..)]], sampled textures at [[texture(0..)]] with the matching
// [[sampler(0..)]]; vertex buffers come in through [[stage_in]].
//
// Vulkan / D3D12: src/render3d/shaders.hlsl holds the same shaders in HLSL, compiled offline to
// SPIR-V (tools/compile_shaders.sh -> shaders_spirv.inc) and on Windows to DXIL (dxc at build
// time); render3d/shader_blobs.* picks the format per device. Change both files together.

#include "render3d/lights_msl.hpp"
#include "join.hpp"

namespace d2k::render3d::msl {

inline constexpr auto kTerrainBuffer = join( FIXSTR(R"MSL(
#include <metal_stdlib>
using namespace metal;
)MSL"), FIXSTR<D2K_MSL_POINT_LIGHTS.size()>(D2K_MSL_POINT_LIGHTS), FIXSTR( R"MSL(

struct VIn {
    float3 pos [[attribute(0)]];
    float3 nrm [[attribute(1)]];
    float sun [[attribute(2)]];
};
struct VOut {
    float4 pos [[position]];
    float3 wpos;
    float3 nrm;
    float sun;
};
struct VU {
    float4x4 viewProj;
};
vertex VOut terrain_vs(VIn in [[stage_in]], constant VU& u [[buffer(0)]]) {
    VOut o;
    o.pos = u.viewProj * float4(in.pos, 1.0);
    o.wpos = in.pos;
    o.nrm = in.nrm;
    o.sun = in.sun;
    return o;
}

struct FU {
    float4 sunDir;    // xyz towards the sun
    float4 light;     // ambient, diffuse, 1 / flat-ground light, darkest shadow factor
    float4 fogColor;  // rgb, a = unused
    float4 fog;       // eye xyz, fog start
    float4 fog2;      // fog end, map width px, map height px, shroud on
    float4x4 lightVP; // sun shadow map
    float4 shadow;    // on, texel (uv), -, depth bias
};
// Sun shadow map (docs/3d-mode.md "Sun shadows"): lp = position in the light's clip space,
// sh = (on, texel size in uv, -, depth bias). 3x3 PCF of hardware 2x2 compares: soft edges.
float shadowPCF(depth2d<float> sm, sampler ss, float3 lp, float4 sh) {
    const float2 uv = float2(lp.x * 0.5 + 0.5, 0.5 - lp.y * 0.5);
    if (sh.x < 0.5 || any(uv <= float2(0.0)) || any(uv >= float2(1.0)) || lp.z >= 1.0) return 1.0;
    const float ref = lp.z - sh.w;
    float s = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
            s += sm.sample_compare(ss, uv + float2(float(i), float(j)) * sh.y * 1.25, ref, level(0));
    return s / 9.0;
}

fragment float4 terrain_fs(VOut in [[stage_in]], constant FU& u [[buffer(0)]], constant PointLights& pl [[buffer(1)]], const device uint4* plg [[buffer(2)]],
                           texture2d_array<float> tiles [[texture(0)]],
                           texture2d<float> tileMap [[texture(1)]],
                           texture2d<float> shroud [[texture(2)]],
                           depth2d<float> shadowMap [[texture(3)]],
                           sampler tileSamp [[sampler(0)]], sampler mapSamp [[sampler(1)]],
                           sampler shroudSamp [[sampler(2)]], sampler shadowSamp [[sampler(3)]]) {
    const float2 g = in.wpos.xz / 32.0;
    const uint2 msize = uint2(tileMap.get_width(), tileMap.get_height());
    const uint2 cell = uint2(clamp(floor(g), float2(0.0), float2(msize) - 1.0));
    const uint tile = uint(tileMap.read(cell).r + 0.5);  // exact integer in R32_FLOAT
    const float2 uv = clamp(g - float2(cell), 0.0, 1.0);
    // Gradients from the continuous coordinate: no mip seams at the tile borders.
    float4 c = tiles.sample(tileSamp, uv, tile, gradient2d(dfdx(g), dfdy(g)));
    const float3 n = normalize(in.nrm);
    const float ndl = max(dot(n, u.sunDir.xyz), 0.0);
    // Sun: the shadow map, else the baked soft heightfield shadow.
    const float sm = u.shadow.x > 0.5 ? shadowPCF(shadowMap, shadowSamp, (u.lightVP * float4(in.wpos, 1.0)).xyz, u.shadow) : in.sun;
    const float vis = mix(u.light.w, 1.0, sm);
    const float3 shade = sunAmb(pl, u.light.x, u.light.y * ndl * vis) * u.light.z;
    float3 rgb = satur(pl, c.rgb) * shade + c.rgb * pointLights(pl, plg, in.wpos, n, 0.3);
    rgb = moonSilver(pl, rgb);  // night: pale ground moonlit silver, not lilac (lights_msl.hpp)
    rgb *= dustHaze(pl, in.wpos);  // Reimagined: drifting dust veils (0 strength = off)
    // Darkness: the shroud mask, and a thin fade into the black beyond the map edge. The haze
    // is darkened too, so shrouded ground stays black at any distance.
    float s = 0.0;
    if (u.fog2.w > 0.5) s = shroudLit(pl, shroud.sample(shroudSamp, in.wpos.xz / u.fog2.yz).a);
    const float2 e = min(in.wpos.xz, u.fog2.yz - in.wpos.xz);
    s = max(s, 1.0 - smoothstep(0.0, 8.0, min(e.x, e.y)));
    const float d = distance(in.wpos, u.fog.xyz);
    const float f = smoothstep(u.fog.w, u.fog2.x, d) * aerialK(pl);
    rgb = mix(rgb, u.fogColor.rgb, f) * (1.0 - s);
    return float4(rgb, 1.0);
}
)MSL"));

inline constexpr const char* kTerrain = kTerrainBuffer.data();

inline constexpr auto kSpriteBuffer = join( FIXSTR(R"MSL(
#include <metal_stdlib>
using namespace metal;
)MSL"), FIXSTR<D2K_MSL_POINT_LIGHTS.size()>(D2K_MSL_POINT_LIGHTS), FIXSTR( R"MSL(

struct VIn {
    float3 pos [[attribute(0)]];     // corner, world
    float3 anchor [[attribute(1)]];  // depth anchor, world (billboards: the whole quad gets its depth)
    float2 uv [[attribute(2)]];
    float4 color [[attribute(3)]];
    float4 params [[attribute(4)]];  // x: 1 = billboard depth (2: a flyer's), y: flash (added grey), zw: ground xz (shroud)
    float3 spos [[attribute(5)]];    // world point whose sun shadow applies (billboards: their ground point)
};
struct VOut {
    float4 pos [[position]];
    float2 uv;
    float4 color;
    float flash;
    float2 ground;
    float fog;
    float3 lpos;
    float3 wpos;
    float air;  // a flyer's card (params.x 2): the lights below it do not reach its top
};
struct VU {
    float4x4 viewProj;
    float4 eye;   // xyz, w = fog start
    float4 fog;   // x = fog end
    float4x4 lightVP;
};
vertex VOut sprite_vs(VIn in [[stage_in]], constant VU& u [[buffer(0)]]) {
    VOut o;
    float4 p = u.viewProj * float4(in.pos, 1.0);
    if (in.params.x > 0.5) {
        const float4 a = u.viewProj * float4(in.anchor, 1.0);
        if (a.w > 1e-4) p.z = clamp(a.z / a.w, 0.0, 1.0) * p.w;
    }
    o.pos = p;
    o.uv = in.uv;
    o.color = in.color;
    o.flash = in.params.y;
    o.ground = in.params.zw;
    o.fog = smoothstep(u.eye.w, u.fog.x, distance(in.anchor, u.eye.xyz));
    o.lpos = (u.lightVP * float4(in.spos, 1.0)).xyz;
    o.wpos = in.pos;
    o.air = in.params.x > 1.5 ? 1.0 : 0.0;
    // A flyer's card is lit as the plane it flies in (spos = its point + 3 up): its lower half hangs below
    // that point, down to the ground, where the lamps under the flyer would light it from above.
    if (o.air > 0.5) o.wpos.y = in.spos.y - 3.0;
    return o;
}

struct FU {
    float4 mode;      // x: 0 alpha, 1 additive / subtractive, 2 multiply; y: shroud on; zw: map size px
    float4 fogColor;
    float4 shadow;    // on, texel (uv), brightness in full shadow, depth bias
};
// Sun shadow map (docs/3d-mode.md "Sun shadows"): lp = position in the light's clip space,
// sh = (on, texel size in uv, -, depth bias). 3x3 PCF of hardware 2x2 compares: soft edges.
float shadowPCF(depth2d<float> sm, sampler ss, float3 lp, float4 sh) {
    const float2 uv = float2(lp.x * 0.5 + 0.5, 0.5 - lp.y * 0.5);
    if (sh.x < 0.5 || any(uv <= float2(0.0)) || any(uv >= float2(1.0)) || lp.z >= 1.0) return 1.0;
    const float ref = lp.z - sh.w;
    float s = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
            s += sm.sample_compare(ss, uv + float2(float(i), float(j)) * sh.y * 1.25, ref, level(0));
    return s / 9.0;
}

fragment float4 sprite_fs(VOut in [[stage_in]], constant FU& u [[buffer(0)]], constant PointLights& pl [[buffer(1)]], const device uint4* plg [[buffer(2)]],
                          texture2d<float> tex [[texture(0)]], texture2d<float> shroud [[texture(1)]],
                          depth2d<float> shadowMap [[texture(2)]],
                          sampler texSamp [[sampler(0)]], sampler shroudSamp [[sampler(1)]],
                          sampler shadowSamp [[sampler(2)]]) {
    float4 c = tex.sample(texSamp, in.uv);
    const float fogA = in.fog * aerialK(pl);  // the fog at the anchor (Aerial haze: capped)
    if (u.mode.x > 2.5) {
        // Relief decal (track marks, render3d/track_marks.hpp; blend dst * 2 * src): the texture's normal
        // (rg: x across, y along) lit by the sun given in the strip's frame in the vertex colour, relative
        // to flat ground (the same ambient + sun split as the terrain), times its tone (b); coverage in a.
        const float2 nxy = c.rg * 2.0 - 1.0;
        const float3 n = float3(nxy, sqrt(saturate(1.0 - dot(nxy, nxy))));
        const float3 L = normalize(in.color.rgb * 2.0 - 1.0);
        float sunVis = 1.0;
        if (u.shadow.x > 0.5) sunVis = shadowPCF(shadowMap, shadowSamp, in.lpos, u.shadow);
        const float amb = 0.62, dif = 0.55 * sunVis;
        const float lit = (amb * (0.55 + 0.45 * n.z) + dif * max(dot(n, L), 0.0)) / (amb + dif * max(L.z, 0.0));
        float dark = 0.0;
        if (u.mode.y > 0.5) dark = shroudAt(pl, shroud, shroudSamp, in.ground, u.mode.zw);
        const float k = c.a * in.color.a * (1.0 - dark) * (1.0 - fogA);
        const float f = mix(1.0, clamp(lit * c.b * 2.0, 0.0, 2.0), k);
        return float4(float3(0.5 * f), 1.0);
    }
    c *= in.color;
    c.rgb = min(c.rgb + in.flash * c.a, 1.0);
    // Darkness of the map point this pixel covers in the 2D view (decals: the ground under it);
    // nothing outside the map is ever visible.
    float dark = 0.0;
    if (u.mode.y > 0.5) dark = shroudAt(pl, shroud, shroudSamp, in.ground, u.mode.zw);
    if (any(in.ground < float2(0.0)) || any(in.ground >= u.mode.zw)) dark = 1.0;
    if (u.mode.x < 0.5) {
        if (c.a < 0.004 || dark > 0.996) discard_fragment();
        // Sprites receive the sun shadow at their ground point (units in a cliff's shade), in the
        // light of the time of day.
        const float3 alb = c.rgb;
        if (u.shadow.x > 0.5) c.rgb *= mix(u.shadow.z, 1.0, shadowPCF(shadowMap, shadowSamp, in.lpos, u.shadow));
        c.rgb = satur(pl, c.rgb) * pl.spriteTint.rgb;
        // Dynamic lights (explosions, muzzle flashes, fires, lamps) on units, buildings and smoke. A flyer's
        // card is seen from above: the lamps under it (a star port's under the landing frigate) do not light it.
        c.rgb += alb * pointLights(pl, plg, in.wpos, float3(0.0, 1.0, 0.0), in.air > 0.5 ? 0.4 : 0.8);
        c.rgb *= dustHaze(pl, float3(in.ground.x, 0.0, in.ground.y));  // Reimagined: drifting dust veils
        c.rgb = mix(c.rgb, u.fogColor.rgb, fogA) * (1.0 - dark);
    } else if (u.mode.x < 1.5) {
        c.rgb *= (1.0 - dark) * (1.0 - fogA);
    } else {
        c.rgb = mix(c.rgb, float3(1.0), max(dark, fogA));
    }
    return c;
}
)MSL"));

inline constexpr const char* kSprite = kSpriteBuffer.data();

// HDR tone map (render/hdr.*; docs/enhanced-graphics.md "Quality"): a custom fragment shader of
// SDL's GPU renderer (SDL_GPURenderState) - the vertex stage is SDL's own (colour at location 0,
// uv at location 1; the drawn texture in slot 0, our bloom texture in slot 1, uniforms in buffer 0).
// tonemap_fs in render3d/shaders.hlsl is the twin - change both together.
inline constexpr const char* kTonemap = R"MSL(
#include <metal_stdlib>
using namespace metal;
struct TmIn {
    float4 color [[user(locn0)]];
    float2 uv [[user(locn1)]];
};
// a = (exposure, peak, knee, bloom strength), b = (bloom uv scale x, y, input linear, output linear),
// c = (highlight desaturation, display adjustments on, -, -),
// d = display adjustments (brightness -0.5..0.5, contrast -0.5..0.5, gamma 0.8..1.4, saturation -0.5..0.5),
// e = the Reimagined "Realistic grade" (render/hdr.hpp Grade): desaturation (0 = off), toe, cooler shadows, highlight lift
struct TmU { float4 a; float4 b; float4 c; float4 d; float4 e; };
static float3 toLin(float3 c) {
    c = max(c, float3(0.0));
    return select(pow((c + 0.055) / 1.055, float3(2.4)), c / 12.92, c <= float3(0.04045));
}
static float3 toSrgb(float3 c) {
    c = max(c, float3(0.0));
    return select(1.055 * pow(c, float3(1.0 / 2.4)) - 0.055, c * 12.92, c <= float3(0.0031308));
}
// Display adjustments (Options -> Display; render/hdr.hpp DisplayAdjust), on linear light: saturation
// around the luminance, then gamma / contrast / brightness on the sRGB-coded value. 0 and 1 stay fixed
// (nothing clips); EDR values above 1 keep their distance above SDR white.
static float3 displayAdjust(float3 c, float4 d) {
    const float y = dot(c, float3(0.2126, 0.7152, 0.0722));
    c = max(float3(y) + (c - float3(y)) * (1.0 + d.w), float3(0.0));
    const float3 over = max(c - float3(1.0), float3(0.0));
    float3 e = toSrgb(min(c, float3(1.0)));
    e = pow(e, float3(1.0 / d.z));
    // contrast: a symmetric power curve around mid grey (p < 1 lifts the shadows and lowers the highlights)
    const float p = d.y >= 0.0 ? 1.0 + 2.0 * d.y : 1.0 / (1.0 - 2.0 * d.y);
    const float3 lo = 0.5 * pow(2.0 * e, float3(p)), hi = 1.0 - 0.5 * pow(2.0 * (1.0 - e), float3(p));
    e = select(hi, lo, e < float3(0.5));
    // brightness: lifts towards white (keeps white) or scales towards black (keeps black)
    e = d.x >= 0.0 ? e + d.x * (1.0 - e) : e * (1.0 + d.x);
    return toLin(e) + over;
}
// The Reimagined "Realistic grade" (docs/3d-mode.md "Realistic grade"; render/hdr.hpp Grade), on the tone-mapped
// linear light of the 3D picture: less saturation, a filmic toe (the darks sink: y (y + 0.35 t) / (y + t); the mids
// and the lights keep their place), the shadows a little cooler, the highlights lifted a little. Hue-preserving
// (one luminance curve); values above SDR white (EDR) keep their ratio.
static float3 naturalGrade(float3 c, float4 g) {
    const float y = dot(c, float3(0.2126, 0.7152, 0.0722));
    c = max(float3(y) + (c - float3(y)) * (1.0 - g.x), float3(0.0));
    const float yt = y * (y + 0.35 * g.y) / (y + g.y) * (1.0 + g.w * smoothstep(0.2, 0.85, y));
    c *= yt / max(y, 1e-5);
    const float sh = (1.0 - smoothstep(0.0, 0.2, y)) * g.z;
    return c * float3(1.0 - 0.07 * sh, 1.0 - 0.015 * sh, 1.0 + 0.07 * sh);
}
fragment float4 tonemap_fs(TmIn in [[stage_in]], constant TmU& u [[buffer(0)]], texture2d<float> scene [[texture(0)]],
                           sampler sceneSamp [[sampler(0)]], texture2d<float> bloom [[texture(1)]],
                           sampler bloomSamp [[sampler(1)]]) {
    const float3 s = scene.sample(sceneSamp, in.uv).rgb * in.color.rgb;
    const float3 bl = max(bloom.sample(bloomSamp, in.uv * u.b.xy).rgb, float3(0.0)) * u.a.w;
    // Gamma-encoded input (the usual sRGB renderer): the bloom is added as the 8-bit path adds it
    // (SDL encodes the linear bloom texture to sRGB), then everything goes to linear light.
    float3 c = u.b.z > 0.5 ? max(s, float3(0.0)) + bl : toLin(s + toSrgb(bl));
    c *= u.a.x;
    // Hue-preserving filmic shoulder: identity up to the knee, then an exponential roll-off that
    // approaches the peak (1 = SDR white; the display's headroom with EDR output). Very hot
    // pixels drift towards white (fire cores, flashes), as film does: towards the same shoulder
    // per channel, so the brightest channel saturates first and the others catch up (fire:
    // orange -> yellow -> white). Drifting towards the grey max instead passed red-orange
    // through salmon pink (fires read pink / purple).
    const float m = max(c.r, max(c.g, c.b));
    const float knee = u.a.z, peak = u.a.y, room = peak - knee;
    if (m > knee) {
        if (room <= 1e-4) {
            c = min(c, float3(peak));
        } else {
            const float mm = knee + room * (1.0 - exp(-(m - knee) / room));
            const float3 t = c * (mm / m);
            const float w = clamp((m - peak) / (3.0 * peak), 0.0, 1.0) * u.c.x;
            const float3 pc = min(c, float3(knee)) + room * (1.0 - exp(-max(c - knee, float3(0.0)) / room));
            c = mix(t, pc, w);
        }
    }
    if (u.e.x > 0.0) c = naturalGrade(c, u.e);
    if (u.c.y > 0.5) c = displayAdjust(c, u.d);
    return float4(u.b.w > 0.5 ? c : toSrgb(c), 1.0);
}
// The bloom's first reduction in one pass (render/bloom.cpp; bloomdown_fs in shaders.hlsl, where it is explained).
struct BdU { float4 a; float4 w[2]; };
fragment float4 bloomdown_fs(TmIn in [[stage_in]], constant BdU& u [[buffer(0)]], texture2d<float> scene [[texture(0)]],
                             sampler sceneSamp [[sampler(0)]]) {
    float3 c = float3(0.0);
    const int n = int(u.a.x);
    for (int k = 0; k < n; ++k) {
        const float o = float(2 * k - n + 1) * u.a.y;
        const float at = u.a.z > 0.5 ? in.uv.y : in.uv.x;
        const float x = o < 0.0 ? at * (1.0 + o) : o + at * (1.0 - o);
        c += scene.sample(sceneSamp, u.a.z > 0.5 ? float2(in.uv.x, x) : float2(x, in.uv.y), level(0.0)).rgb * u.w[k >> 2][k & 3];
    }
    return float4(c, 1.0);
}
// Smooths the edges of the Enhanced units' tiles (sheetsmooth_fs in shaders.hlsl).
static float smLook(float4 c) { return dot(c.rgb, float3(0.299, 0.587, 0.114)) + 0.35 * c.a; }
fragment float4 sheetsmooth_fs(float4 pos [[position]], constant float4& smA [[buffer(0)]], texture2d<float> from [[texture(0)]],
                               sampler fromSamp [[sampler(0)]]) {
    const float2 at = pos.xy + smA.xy;
#define SM(p) from.sample(fromSamp, (p) * smA.zw, level(0.0))
#define AT(x, y) from.read(uint2(clamp(int2(at) + int2(x, y), int2(0), int2(from.get_width(), from.get_height()) - 1)))
#define STEPS(a, b, c, d, e, f) {a, b, c, d, e, f}
    const float4 m = AT(0, 0), n = AT(0, -1), s = AT(0, 1), w = AT(-1, 0), e = AT(1, 0);
    const float lm = smLook(m), ln = smLook(n), ls = smLook(s), lw = smLook(w), le = smLook(e);
    const float lo = min(lm, min(min(ln, ls), min(lw, le))), hi = max(lm, max(max(ln, ls), max(lw, le)));
    const float range = hi - lo;
    if (range < max(0.05, hi * 0.125)) return m;
    const float lnw = smLook(AT(-1, -1)), lne = smLook(AT(1, -1)), lsw = smLook(AT(-1, 1)), lse = smLook(AT(1, 1));
    const float across = abs(lnw + lsw - 2.0 * lw) + 2.0 * abs(ln + ls - 2.0 * lm) + abs(lne + lse - 2.0 * le);
    const float down = abs(lnw + lne - 2.0 * ln) + 2.0 * abs(lw + le - 2.0 * lm) + abs(lsw + lse - 2.0 * ls);
    const bool flat = across >= down;  // the edge runs along x
    const float la = flat ? ln : lw, lb = flat ? ls : le;
    const bool first = abs(la - lm) >= abs(lb - lm);
    const float grad = 0.25 * max(abs(la - lm), abs(lb - lm)), mid = 0.5 * (lm + (first ? la : lb)), way = first ? -1.0 : 1.0;
    const float2 off = flat ? float2(0.0, way) : float2(way, 0.0), dir = flat ? float2(1.0, 0.0) : float2(0.0, 1.0);
    // Along the edge to both of its ends.
    const float2 on = at + 0.5 * off;
    const float steps[6] = STEPS(1.0, 2.0, 3.5, 5.5, 8.0, 12.0);
    float da = 12.0, db = 12.0, ea = 0.0, eb = 0.0;
    bool fa = false, fb = false;
    for (int k = 0; k < 6 && !(fa && fb); ++k) {
        if (!fa) { ea = smLook(SM(on - dir * steps[k])) - mid; if (abs(ea) >= grad) fa = true, da = steps[k]; }
        if (!fb) { eb = smLook(SM(on + dir * steps[k])) - mid; if (abs(eb) >= grad) fb = true, db = steps[k]; }
    }
    const float near = min(da, db);
    const bool turns = ((da < db ? ea : eb) < 0.0) != (lm - mid < 0.0);
    float push = turns ? 0.5 - near / (da + db) : 0.0;
    // Single specks: a little towards their surroundings.
    const float mean = (2.0 * (ln + ls + lw + le) + lnw + lne + lsw + lse) / 12.0;
    const float speck = smoothstep(0.0, 1.0, saturate(abs(mean - lm) / range));
    push = max(push, speck * speck * 0.5);
    return SM(at + push * off);
#undef SM
#undef AT
#undef STEPS
}
// The scene with its glow added in one pass (bloommix_fs in shaders.hlsl).
fragment float4 bloommix_fs(TmIn in [[stage_in]], constant TmU& u [[buffer(0)]], texture2d<float> scene [[texture(0)]],
                            sampler sceneSamp [[sampler(0)]], texture2d<float> bloom [[texture(1)]], sampler bloomSamp [[sampler(1)]],
                            texture2d<float> post [[texture(2)]], sampler postSamp [[sampler(2)]]) {
    float3 c = scene.sample(sceneSamp, in.uv).rgb + toSrgb(bloom.sample(bloomSamp, in.uv * u.b.xy).rgb) * u.a.w;
    if (u.b.z > 0.5) c = saturate(c) * post.sample(postSamp, in.uv).rgb;
    return float4(c, 1.0);
}
)MSL";

}  // namespace d2k::render3d::msl
