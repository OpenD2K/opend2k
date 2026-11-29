// Wildlife in the 3D view (render3d/wildlife3d.hpp; render/wildlife.hpp, docs/3d-mode.md "Wildlife").
// Wildlife3D: the animals' meshes through the model shaders (lit, shadowed, the ground animals casting) and the
// flyers' shadow silhouettes. Renderer3D::addWildlife: what lies on or drifts over the ground - burrows and prints
// (soft decals), those silhouettes, a faint contact blot under the ground animals, the thrown sand (small soft
// billboards) - through the sprite pipeline. Render only.

#include "render3d/wildlife3d.hpp"

#include "game/world.hpp"
#include "render3d/camera3d.hpp"
#include "render3d/gpu.hpp"
#include "render3d/renderer3d.hpp"
#include "render3d/shader_blobs.hpp"
#include "render3d/terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace d2k::render3d {

namespace {

// The model shaders' vertex (render3d/models.cpp VertexLayout: pos3 nrm3 uv2 rgba4 params4 pbr2, joints and weights
// as 4 bytes each, the Assemble part 4 floats + 4 bytes) and uniform blocks (models_msl.hpp VU / FU) - the same
// layouts: the animals are drawn with model_vs / model_fs. Keep in step with models.cpp.
constexpr int kVertexFloats = 25;
struct ModelVU {
    float viewProj[16];
    float model[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float sun[4] = {};
    float plane[4] = {};
    float skin[4] = {-1, 0, 0, 0};  // not skinned
    float drive[4] = {};
};
struct ModelFU {
    float house[4];
    float sunDir[4];
    float light[4];
    float fogColor[4];
    float fog[4];
    float map[4];
    float lightVP[16];
    float shadow[4];
    float walk[4];
    float walkMode[4];
    float gplane[4];
    float dust[4];
};
static_assert(sizeof(ModelVU) == 48 * 4 && sizeof(ModelFU) == 60 * 4, "model_vs / model_fs uniform blocks");

struct VertexLayout {
    SDL_GPUVertexBufferDescription vbd{0, kVertexFloats * 4, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
    SDL_GPUVertexAttribute at[10] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0},
                                    {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 12},
                                    {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 24},
                                    {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 32},
                                    {4, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 48},
                                    {5, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 64},
                                    {6, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, 72},
                                    {7, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, 76},
                                    {8, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 80},
                                    {9, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, 96}};
    SDL_GPUVertexInputState state() const { return {&vbd, 1, at, 10}; }
};

std::uint32_t grow(std::uint32_t have, std::uint32_t need) {
    std::uint32_t cap = std::max<std::uint32_t>(have, 64 * 1024);
    while (cap < need) cap *= 2;
    return cap;
}

}  // namespace

Wildlife3D::~Wildlife3D() { release(); }

void Wildlife3D::release() {
    if (!dev_) return;
    for (SDL_GPUGraphicsPipeline** p : {&pipe_, &blendPipe_, &depthPipe_, &viewDepthPipe_}) {
        if (*p) SDL_ReleaseGPUGraphicsPipeline(dev_, *p);
        *p = nullptr;
    }
    for (SDL_GPUBuffer** b : {&vb_, &ib_, &palette_}) {
        if (*b) SDL_ReleaseGPUBuffer(dev_, *b);
        *b = nullptr;
    }
    for (SDL_GPUTransferBuffer** t : {&tb_, &shadowTb_}) {
        if (*t) SDL_ReleaseGPUTransferBuffer(dev_, *t);
        *t = nullptr;
    }
    if (shadowTex_) SDL_ReleaseGPUTexture(dev_, shadowTex_);
    shadowTex_ = nullptr;
    lightFallback_.release();
}

bool Wildlife3D::ensurePipelines(const ModelFrame& f) {
    if (failed_) return false;
    if (pipe_ && f.colorFormat == colorFmt_ && f.depthFormat == depthFmt_ && f.samples == samples_) return true;
    for (SDL_GPUGraphicsPipeline** p : {&pipe_, &blendPipe_}) {
        if (*p) SDL_ReleaseGPUGraphicsPipeline(dev_, *p);
        *p = nullptr;
    }
    colorFmt_ = f.colorFormat;
    depthFmt_ = f.depthFormat;
    samples_ = f.samples;
    SDL_GPUShader* vs = createShader(dev_, ShaderId::ModelVs, 0, 1, 1);
    SDL_GPUShader* fs = createShader(dev_, ShaderId::ModelFs, 4, 2, 1);
    if (vs && fs) {
        SDL_GPUColorTargetDescription ctd{};
        ctd.format = colorFmt_;
        // (opaque: the scene's alpha stays as it is, as the opaque models')
        ctd.blend_state.enable_color_write_mask = true;
        ctd.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = vs;
        pi.fragment_shader = fs;
        const VertexLayout layout;
        pi.vertex_input_state = layout.state();
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;  // (thin wings, feathers and ears are seen from both sides)
        pi.rasterizer_state.enable_depth_clip = gpuDepthClip();
        pi.multisample_state.sample_count = samples_;
        pi.depth_stencil_state.enable_depth_test = true;
        pi.depth_stencil_state.enable_depth_write = true;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        pi.target_info.color_target_descriptions = &ctd;
        pi.target_info.num_color_targets = 1;
        pi.target_info.depth_stencil_format = depthFmt_;
        pi.target_info.has_depth_stencil_target = true;
        pipe_ = createPipeline(dev_, pi, "wildlife3d pipe");
        ctd.blend_state = {};
        ctd.blend_state.enable_blend = true;
        ctd.blend_state.color_blend_op = ctd.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        ctd.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        ctd.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        ctd.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        ctd.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        blendPipe_ = createPipeline(dev_, pi, "wildlife3d blendPipe");
        if (!pipe_ || !blendPipe_) SDL_Log("3D wildlife: pipeline failed: %s", SDL_GetError());
    }
    for (SDL_GPUShader* s : {vs, fs})
        if (s) SDL_ReleaseGPUShader(dev_, s);
    if (!pipe_ || !blendPipe_) {
        failed_ = true;
        return false;
    }
    return true;
}

bool Wildlife3D::ensureDepthPipelines(SDL_GPUTextureFormat format) {
    if (depthFailed_) return false;
    if (depthPipe_ && viewDepthPipe_ && depthPipeFmt_ == format) return true;
    for (SDL_GPUGraphicsPipeline** p : {&depthPipe_, &viewDepthPipe_}) {
        if (*p) SDL_ReleaseGPUGraphicsPipeline(dev_, *p);
        *p = nullptr;
    }
    depthPipeFmt_ = format;
    SDL_GPUShader* vs = createShader(dev_, ShaderId::ModelVs, 0, 1, 1);
    SDL_GPUShader* fs = createShader(dev_, ShaderId::DepthFs, 0, 0);
    if (vs && fs) {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = vs;
        pi.fragment_shader = fs;
        const VertexLayout layout;
        pi.vertex_input_state = layout.state();
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.rasterizer_state.enable_depth_clip = gpuDepthClip();
        // (a smaller bias than the models': the animals are a few px tall, their shadows must start at their feet)
        pi.rasterizer_state.enable_depth_bias = true;
        pi.rasterizer_state.depth_bias_constant_factor = 1.0f;
        pi.rasterizer_state.depth_bias_slope_factor = 1.5f;
        pi.depth_stencil_state.enable_depth_test = true;
        pi.depth_stencil_state.enable_depth_write = true;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        pi.target_info.num_color_targets = 0;
        pi.target_info.depth_stencil_format = format;
        pi.target_info.has_depth_stencil_target = true;
        depthPipe_ = createPipeline(dev_, pi, "wildlife3d depthPipe");
        pi.rasterizer_state.enable_depth_bias = false;
        pi.rasterizer_state.depth_bias_constant_factor = 0;
        pi.rasterizer_state.depth_bias_slope_factor = 0;
        viewDepthPipe_ = createPipeline(dev_, pi, "wildlife3d viewDepthPipe");
        if (!depthPipe_ || !viewDepthPipe_) SDL_Log("3D wildlife: depth pipeline failed: %s", SDL_GetError());
    }
    for (SDL_GPUShader* s : {vs, fs})
        if (s) SDL_ReleaseGPUShader(dev_, s);
    if (!depthPipe_ || !viewDepthPipe_) {
        depthFailed_ = true;
        return false;
    }
    return true;
}

void Wildlife3D::collect(const game::World& w, const render::Wildlife& wl, const Terrain& terrain, const Camera3D& cam,
                         const Vec3& sun, float ceiling, float albedo, bool groundShadows) {
    verts_.clear();
    idx_.clear();
    faded_.clear();
    decals_.clear();
    groundCount_ = opaqueCount_ = 0;
    animals_ = 0;
    uploaded_ = false;
    penX_ = penY_ = rowH_ = 0;
    const float vw = float(cam.viewW()), vh = float(cam.viewH());
    auto onScreen = [&](const Vec3& p, float reach) {
        float sx = 0, sy = 0;
        const float depth = cam.depthOf(p);
        if (depth <= 1 || !cam.project(p, sx, sy)) return false;
        const float m = reach * cam.pixelsPerUnit(std::max(1.0f, depth)) + 16;
        return sx > -m && sy > -m && sx < vw + m && sy < vh + m;
    };
    // Where a point h px over the ground casts its shadow.
    render::WildView sv;
    sv.elev = kPi * 0.5f;  // from straight above: a map of the ground
    sv.sun[0] = sun.x, sv.sun[1] = sun.y, sv.sun[2] = sun.z;
    sv.shadowMax = 4.0f;
    float shX = 0, shZ = 0;
    render::WildRaster::shadowSlope(sv, shX, shZ);
    const double now = wl.clock();
    // (Time of day: Cycle moves the sun all the time - only about a degree counts; this is for a paused battle)
    if (dot(sun, lastSun_) < 0.99985f) {
        shadowCache_.clear();
        lastSun_ = sun;
    }
    // The animal's mesh: posed now, or the one kept from a few frames ago while it is small on screen (every =
    // seconds between two poses; 0 = every frame; a stopped clock keeps them all).
    auto pose = [&](const render::Wildlife::Critter& c, float detail, double every) -> const render::WildMesh& {
        Posed* p = nullptr;
        for (Posed& x : posed_)
            if (x.id == c.seed) p = &x;
        if (!p) {
            posed_.emplace_back();
            p = &posed_.back();
            p->id = c.seed;
            p->time = -1e9;
        }
        p->unused = 0;
        const double age = now - p->time;
        if (p->detail == detail && (age == 0 || (age > 0 && age < every - 0.002))) return p->mesh;
        p->mesh.clear();
        render::Wildlife::pose(c, p->mesh, detail);
        p->time = now;
        p->detail = detail;
        return p->mesh;
    };
    auto poseEvery = [&](const render::Wildlife::Critter& c, float ppu) -> double {
        if (ppu > 5.0f) return 0.0;  // close: every frame
        using S = render::Wildlife::State;
        if (c.kind == render::Wildlife::Kind::Hawk) return c.beats > 0 ? 1.0 / 40 : 1.0 / 20;
        if (c.kind == render::Wildlife::Kind::Bat) return 1.0 / 40;
        const bool busy = c.hop != render::Wildlife::Hop::None || c.state == S::Flee || c.state == S::Burrow || c.state == S::Emerge ||
                          (c.kind == render::Wildlife::Kind::Scorpion && c.state == S::Move);
        return busy ? 1.0 / 60 : 1.0 / 12;
    };
    // The animal's shadow silhouette into the atlas and its decal: gx, gz = the ground point its sprite is laid
    // round, floorY = the lowest height that still casts (the mesh's own units). The silhouette is kept for a few
    // frames (a soaring hawk's changes slowly; the decal itself moves every frame).
    auto shadow = [&](const render::Wildlife::Critter& c, float detail, float gx, float gz, float ppu, float blur, float darkness, float floorY) {
        if (darkness <= 0.01f) return;
        sv.scale = ppu < 3.0f ? 1.5f : ppu < 5.0f ? 2.0f : ppu < 8.0f ? 3.0f : 4.0f;  // (steps: a kept sprite stays valid)
        const double every = ppu > 10.0f ? 0.0 : c.kind == render::Wildlife::Kind::Hawk && c.beats <= 0 ? 1.0 / 20 : 1.0 / 40;
        render::WildRaster::Sprite sp;
        if (const render::WildSpriteCache::Entry* e = shadowCache_.fresh(c.seed, 1, now, every, sv.scale)) {
            sp = e->sprite();
        } else {
            if (!raster_.shadow(pose(c, detail, poseEvery(c, ppu)), sv, floorY, 0, 0, 1.0f, blur, sp, kShadowAtlas - 2)) return;
            sp = shadowCache_.store(c.seed, 1, sp, now, sv.scale, 0, 0).sprite();
        }
        if (shadowPx_.empty()) shadowPx_.assign(std::size_t(kShadowAtlas) * kShadowAtlas * 4, 0);
        if (penX_ + sp.w + 1 > kShadowAtlas) penX_ = 0, penY_ += rowH_ + 1, rowH_ = 0;
        if (penY_ + sp.h + 1 > kShadowAtlas) return;
        for (int y = 0; y < sp.h; ++y) {
            std::uint8_t* row = &shadowPx_[(std::size_t(penY_ + y) * kShadowAtlas + std::size_t(penX_)) * 4];
            std::memcpy(row, sp.rgba + std::size_t(y) * sp.w * 4, std::size_t(sp.w) * 4);
            // (a clear pixel after each sprite, so bilinear sampling never reads a neighbour)
            std::memset(row + std::size_t(sp.w) * 4, 0, 4);
        }
        std::memset(&shadowPx_[(std::size_t(penY_ + sp.h) * kShadowAtlas + std::size_t(penX_)) * 4], 0, std::size_t(sp.w + 1) * 4);
        ShadowDecal d;
        const float inv = 1.0f / sv.scale;
        d.hw = float(sp.w) * 0.5f * inv;
        d.hh = float(sp.h) * 0.5f * inv;
        d.cx = gx - float(sp.ax) * inv + d.hw;
        d.cy = gz - float(sp.ay) * inv + d.hh;
        // (half a texel in from the sprite's border: bilinear sampling never reaches a neighbour in the atlas)
        d.u0 = (float(penX_) + 0.5f) / float(kShadowAtlas);
        d.v0 = (float(penY_) + 0.5f) / float(kShadowAtlas);
        d.u1 = (float(penX_ + sp.w) - 0.5f) / float(kShadowAtlas);
        d.v1 = (float(penY_ + sp.h) - 0.5f) / float(kShadowAtlas);
        d.alpha = darkness;
        decals_.push_back(d);
        penX_ += sp.w + 1;
        rowH_ = std::max(rowH_, sp.h);
    };
    // 0: opaque ground animals (the shadow map's casters), 1: opaque flyers, 2: the fading ones.
    for (int pass = 0; pass < 3; ++pass) {
        for (const auto& c : wl.critters()) {
            const bool fly = render::Wildlife::flyer(c.kind), faded = c.alpha < 0.99f;
            if ((faded ? 2 : fly ? 1 : 0) != pass || !wl.visible(w, c)) continue;
            const float gh = terrain.height(c.x, c.y);
            const float baseY = fly ? std::min(gh + c.z, ceiling) : gh;
            const Vec3 at{c.x, baseY + (fly ? 0.0f : 1.5f), c.y};
            const float reach = render::Wildlife::reach(c);
            // A flyer's shadow: where the sun puts it on the ground there (one step of looking the ground up).
            float sgx = c.x, sgz = c.y, over = 0;
            if (fly) {
                over = baseY - gh;
                for (int k = 0; k < 2; ++k) {
                    sgx = c.x + shX * over;
                    sgz = c.y + shZ * over;
                    over = std::max(0.0f, baseY - terrain.height(sgx, sgz));
                }
            }
            const bool seen = onScreen(at, reach);
            const bool shadowSeen = fly ? onScreen(Vec3{sgx, baseY - over, sgz}, reach * 1.5f) : seen || onScreen(Vec3{c.x + shX * 3.0f, gh, c.y + shZ * 3.0f}, reach * 1.5f);
            if (!seen && !shadowSeen) continue;
            // Fewer segments while it is a few pixels across.
            const float ppu = cam.pixelsPerUnit(std::max(1.0f, cam.depthOf(at)));
            const float detail = std::clamp(0.14f + ppu * 0.1f, 0.3f, 1.0f);
            if (fly && shadowSeen) {
                // Soft, and softer the higher it flies; the mesh's heights are round its own centre.
                const bool hawk = c.kind == render::Wildlife::Kind::Hawk;
                shadow(c, detail, sgx, sgz, cam.pixelsPerUnit(std::max(1.0f, cam.depthOf(Vec3{sgx, baseY - over, sgz}))),
                       std::clamp(0.4f + over * 0.008f, 0.45f, 1.5f), c.alpha * (1.0f - c.sink) * (hawk ? 0.44f : 0.36f), -1e9f);
            } else if (!fly && groundShadows) {
                shadow(c, detail, c.x, c.y, ppu, 0.4f, 0.4f, 0.0f);
            }
            if (fly && !seen) continue;  // (only its shadow is in view: a decal; a ground animal still casts into the shadow map)
            const render::WildMesh& mesh = pose(c, detail, poseEvery(c, ppu));
            if (mesh.idx.empty()) continue;
            // Ground animals stand on the slope under them.
            float gx = 0, gz = 0;
            if (!fly) {
                gx = std::clamp((terrain.height(c.x + 2.5f, c.y) - terrain.height(c.x - 2.5f, c.y)) / 5.0f, -1.2f, 1.2f);
                gz = std::clamp((terrain.height(c.x, c.y + 2.5f) - terrain.height(c.x, c.y - 2.5f)) / 5.0f, -1.2f, 1.2f);
            }
            const std::uint32_t v0 = std::uint32_t(verts_.size() / kVertexFloats), i0 = std::uint32_t(idx_.size());
            verts_.resize(verts_.size() + mesh.v.size() * kVertexFloats, 0.0f);
            float* o = &verts_[std::size_t(v0) * kVertexFloats];
            for (const render::WildVertex& v : mesh.v) {
                o[0] = c.x + v.p[0];
                o[1] = baseY + v.p[1] + gx * v.p[0] + gz * v.p[2];
                o[2] = c.y + v.p[2];
                float nx = v.n[0] - gx * v.n[1], ny = v.n[1], nz = v.n[2] - gz * v.n[1];
                const float nl = std::sqrt(nx * nx + ny * ny + nz * nz);
                if (nl > 1e-6f) nx /= nl, ny /= nl, nz /= nl;
                o[3] = nx, o[4] = ny, o[5] = nz;
                // The colours as painted for the 2D sprites, a little more saturated and warmer: the 3D light's sky
                // share is cool and the Realistic grade takes saturation away - fur would turn grey, amber olive.
                const float luma = 0.299f * v.rgb[0] + 0.587f * v.rgb[1] + 0.114f * v.rgb[2];
                o[8] = std::max(0.0f, luma + (v.rgb[0] - luma) * 1.3f) * albedo * 1.05f;
                o[9] = std::max(0.0f, luma + (v.rgb[1] - luma) * 1.3f) * albedo;
                o[10] = std::max(0.0f, luma + (v.rgb[2] - luma) * 1.3f) * albedo * 0.93f;
                o[11] = 1.0f;
                o[13] = 1.0f;                        // params: lit (no house colour, no texture, two-sided)
                o[16] = std::max(0.03f, v.gloss);    // pbr.x > 0: the models' sky + fill light and the sun's highlight
                o += kVertexFloats;
            }
            idx_.resize(std::size_t(i0) + mesh.idx.size());
            std::uint32_t* q = &idx_[i0];
            for (std::uint32_t i : mesh.idx) *q++ = v0 + i;
            if (faded) faded_.push_back(Range{i0, std::uint32_t(mesh.idx.size()), c.alpha});
            ++animals_;
        }
        if (pass == 0) groundCount_ = std::uint32_t(idx_.size());
        if (pass == 1) opaqueCount_ = std::uint32_t(idx_.size());
    }
    shadowCache_.endFrame();
    for (std::size_t i = 0; i < posed_.size();) {  // (animals gone or out of view for 90 frames)
        if (++posed_[i].unused > 90) {
            if (i + 1 != posed_.size()) std::swap(posed_[i], posed_.back());
            posed_.pop_back();
        } else {
            ++i;
        }
    }
    // The texture exists from the first shadow on (the renderer's decals name it before prepare() fills it).
    if (!decals_.empty() && !shadowTex_) {
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = ci.height = Uint32(kShadowAtlas);
        ci.layer_count_or_depth = 1;
        ci.num_levels = 1;
        shadowTex_ = SDL_CreateGPUTexture(dev_, &ci);
        SDL_GPUTransferBufferCreateInfo ti{};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = Uint32(kShadowAtlas * kShadowAtlas * 4);
        shadowTb_ = SDL_CreateGPUTransferBuffer(dev_, &ti);
        if (!shadowTex_ || !shadowTb_) decals_.clear();
    }
}

void Wildlife3D::prepare(SDL_GPUCommandBuffer* cmd) {
    const bool shadows = !decals_.empty() && shadowTex_ && shadowTb_;
    if (idx_.empty() && paletteReady_ && !shadows) return;
    const std::uint32_t vbytes = std::uint32_t(verts_.size() * 4), ibytes = std::uint32_t(idx_.size() * 4);
    if (vbytes > vbCap_ || !vb_) {
        if (vb_) SDL_ReleaseGPUBuffer(dev_, vb_);
        vbCap_ = grow(vbCap_, vbytes);
        SDL_GPUBufferCreateInfo bi{};
        bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        bi.size = vbCap_;
        vb_ = SDL_CreateGPUBuffer(dev_, &bi);
    }
    if (ibytes > ibCap_ || !ib_) {
        if (ib_) SDL_ReleaseGPUBuffer(dev_, ib_);
        ibCap_ = grow(ibCap_, ibytes);
        SDL_GPUBufferCreateInfo bi{};
        bi.usage = SDL_GPU_BUFFERUSAGE_INDEX;
        bi.size = ibCap_;
        ib_ = SDL_CreateGPUBuffer(dev_, &bi);
    }
    const std::uint32_t need = vbytes + ibytes + 64;
    if (need > tbCap_ || !tb_) {
        if (tb_) SDL_ReleaseGPUTransferBuffer(dev_, tb_);
        tbCap_ = grow(tbCap_, need);
        SDL_GPUTransferBufferCreateInfo ti{};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = tbCap_;
        tb_ = SDL_CreateGPUTransferBuffer(dev_, &ti);
    }
    if (!palette_) {
        SDL_GPUBufferCreateInfo bi{};
        bi.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
        bi.size = 64;
        palette_ = SDL_CreateGPUBuffer(dev_, &bi);
    }
    if (!vb_ || !ib_ || !tb_ || !palette_) return;
    auto* p = static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(dev_, tb_, true));
    if (!p) return;
    static const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    std::memcpy(p, kIdentity, 64);
    if (vbytes) std::memcpy(p + 64, verts_.data(), vbytes);
    if (ibytes) std::memcpy(p + 64 + vbytes, idx_.data(), ibytes);
    SDL_UnmapGPUTransferBuffer(dev_, tb_);
    // The shadow atlas: the rows this frame's silhouettes reach.
    const int rows = std::min(kShadowAtlas, penY_ + rowH_ + 1);
    bool shadowReady = false;
    if (shadows && rows > 0) {
        if (void* sp = SDL_MapGPUTransferBuffer(dev_, shadowTb_, true)) {
            std::memcpy(sp, shadowPx_.data(), std::size_t(rows) * kShadowAtlas * 4);
            SDL_UnmapGPUTransferBuffer(dev_, shadowTb_);
            shadowReady = true;
        }
    }
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    if (!cp) return;
    if (!paletteReady_) {
        SDL_GPUTransferBufferLocation src{tb_, 0};
        SDL_GPUBufferRegion reg{palette_, 0, 64};
        SDL_UploadToGPUBuffer(cp, &src, &reg, false);
        paletteReady_ = true;
    }
    if (vbytes && ibytes) {
        SDL_GPUTransferBufferLocation vs{tb_, 64};
        SDL_GPUBufferRegion vr{vb_, 0, vbytes};
        SDL_UploadToGPUBuffer(cp, &vs, &vr, true);
        SDL_GPUTransferBufferLocation is{tb_, 64 + vbytes};
        SDL_GPUBufferRegion ir{ib_, 0, ibytes};
        SDL_UploadToGPUBuffer(cp, &is, &ir, true);
        uploaded_ = true;
    }
    if (shadowReady) {
        SDL_GPUTextureTransferInfo src{shadowTb_, 0, Uint32(kShadowAtlas), Uint32(rows)};
        SDL_GPUTextureRegion reg{};
        reg.texture = shadowTex_;
        reg.w = Uint32(kShadowAtlas);
        reg.h = Uint32(rows);
        reg.d = 1;
        SDL_UploadToGPUTexture(cp, &src, &reg, true);
    }
    SDL_EndGPUCopyPass(cp);
}

int Wildlife3D::draw(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const ModelFrame& f, SDL_GPUTexture* white) {
    if (!uploaded_ || idx_.empty() || !white || !f.shadowMap || !f.linearClamp || !ensurePipelines(f)) return 0;
    {  // the frame's lights (fragment uniform buffer 1 of model_fs), as the models push them
        static const PointLightsU none{};
        SDL_PushGPUFragmentUniformData(cmd, 1, f.lights ? f.lights : &none, sizeof(PointLightsU));
    }
    ModelVU vu;
    std::memcpy(vu.viewProj, f.viewProj.m, sizeof vu.viewProj);
    ModelFU fu{};
    fu.sunDir[0] = f.sun.x, fu.sunDir[1] = f.sun.y, fu.sunDir[2] = f.sun.z, fu.sunDir[3] = 1.0f;
    fu.light[0] = f.ambient;
    fu.light[1] = f.diffuse;
    fu.light[2] = 1.0f / (f.ambient + f.diffuse * f.sun.y);
    fu.light[3] = f.shroudOn ? 1.0f : 0.0f;
    fu.fogColor[0] = f.fogColor[0], fu.fogColor[1] = f.fogColor[1], fu.fogColor[2] = f.fogColor[2], fu.fogColor[3] = f.fogStart;
    fu.fog[0] = f.eye.x, fu.fog[1] = f.eye.y, fu.fog[2] = f.eye.z, fu.fog[3] = f.fogEnd;
    fu.map[0] = f.mapW, fu.map[1] = f.mapH, fu.map[2] = 0.45f;
    std::memcpy(fu.lightVP, f.lightViewProj.m, sizeof fu.lightVP);
    std::memcpy(fu.shadow, f.shadow, sizeof fu.shadow);
    fu.gplane[1] = 1.0f;  // (no sand dust on them: dust stays 0)
    const SDL_GPUBufferBinding vb{vb_, 0}, ib{ib_, 0};
    const bool ao = f.ssao && f.ssaoSampler;
    const SDL_GPUTextureSamplerBinding sb[4] = {{white, f.linearClamp},
                                                {f.shroud ? f.shroud : white, f.linearClamp},
                                                {f.shadowMap, f.shadowSampler},
                                                {ao ? f.ssao : white, ao ? f.ssaoSampler : f.linearClamp}};
    auto bind = [&](SDL_GPUGraphicsPipeline* p) {
        SDL_BindGPUGraphicsPipeline(pass, p);
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        SDL_BindGPUVertexStorageBuffers(pass, 0, &palette_, 1);
        bindLightGrid(pass, f.lightGrid, lightFallback_, dev_);
        SDL_BindGPUFragmentSamplers(pass, 0, sb, 4);
        SDL_PushGPUVertexUniformData(cmd, 0, &vu, sizeof vu);
    };
    int calls = 0;
    if (opaqueCount_ > 0) {
        bind(pipe_);
        SDL_PushGPUFragmentUniformData(cmd, 0, &fu, sizeof fu);
        SDL_DrawGPUIndexedPrimitives(pass, opaqueCount_, 1, 0, 0, 0);
        ++calls;
    }
    if (!faded_.empty()) {
        bind(blendPipe_);
        for (const Range& r : faded_) {
            fu.sunDir[3] = r.alpha;
            SDL_PushGPUFragmentUniformData(cmd, 0, &fu, sizeof fu);
            SDL_DrawGPUIndexedPrimitives(pass, r.count, 1, r.first, 0, 0);
            ++calls;
        }
    }
    return calls;
}

int Wildlife3D::drawDepth(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const Mat4& viewProj, SDL_GPUTextureFormat format,
                          bool shadowCasters) {
    const std::uint32_t count = shadowCasters ? groundCount_ : opaqueCount_;
    if (!uploaded_ || count == 0 || !ensureDepthPipelines(format)) return 0;
    SDL_BindGPUGraphicsPipeline(pass, shadowCasters ? depthPipe_ : viewDepthPipe_);
    const SDL_GPUBufferBinding vb{vb_, 0}, ib{ib_, 0};
    SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
    SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    SDL_BindGPUVertexStorageBuffers(pass, 0, &palette_, 1);
    ModelVU vu;
    std::memcpy(vu.viewProj, viewProj.m, sizeof vu.viewProj);
    SDL_PushGPUVertexUniformData(cmd, 0, &vu, sizeof vu);
    SDL_DrawGPUIndexedPrimitives(pass, count, 1, 0, 0, 0);
    return 1;
}

// The frame's animals (Wildlife3D::collect: meshes and shadow silhouettes) and what lies on or drifts over the
// ground (the sprite pipeline: lit by the time of day's tint, in the sun shadow map's shade, under the shroud):
// burrows and prints, the flyers' shadows, a faint contact blot under the ground animals, the thrown sand.
// shadowMap: the sun shadow map is on - the ground animals cast real shadows; without it they get silhouettes too.
void Renderer3D::addWildlife(const game::World& w, const render::Wildlife& wl, bool shadowMap) {
    if (!wild3d_) wild3d_ = std::make_unique<Wildlife3D>(dev_);
    // The flyers stay under 45 % of the camera's height over the ground: in a close view a hawk passes well below
    // the eye instead of filling the screen.
    const float lookY = terrain_.height(cam_.pose().cx, cam_.pose().cy);
    const float ceiling = lookY + std::max(30.0f, 0.45f * (cam_.eye().y - lookY));
    // (Realistic grade: the models' albedo is scaled down in the shader - worn machines on paler ground; the
    // animals keep their own colours.)
    wild3d_->collect(w, wl, terrain_, cam_, sun_, ceiling, gradeOn_ && lightsU_.grade[0] > 0 ? 1.0f / lightsU_.grade[0] : 1.0f, !shadowMap);
    if (!blob_) return;
    // Burrows (a dark mouth, the fan of sand thrown out behind it) and hop prints.
    for (const auto& m : wl.marks()) {
        if (pointHidden(m.x, m.y) || !wl.groundVisible(w, m.x, m.y, true)) continue;
        const float t = m.age / m.life, fade = (1.0f - t * t * t) * std::min(1.0f, m.age * (m.kind == 0 ? 1.1f : 4.0f));
        const float ch = std::cos(m.heading), sh = std::sin(m.heading);
        if (m.kind == 0) {
            groundQuad(blob_, m.x - ch * 1.9f * m.size, m.y - sh * 1.9f * m.size, 2.3f * m.size, 1.35f * m.size, m.heading, kAlpha, 1.0f,
                       0.88f, 0.66f, 0.3f * fade, 0, 0, 1, 1, false);
            groundQuad(blob_, m.x, m.y, 1.15f * m.size, 0.85f * m.size, m.heading, kAlpha, 0.08f, 0.055f, 0.04f, 0.7f * fade, 0, 0, 1, 1, false);
        } else {
            for (float sg : {-1.0f, 1.0f})
                groundQuad(blob_, m.x - sh * sg * 0.62f * m.size, m.y + ch * sg * 0.62f * m.size, 0.7f * m.size, 0.3f * m.size, m.heading,
                           kAlpha, 0.12f, 0.08f, 0.05f, 0.3f * fade, 0, 0, 1, 1, false);
        }
    }
    // The shadow silhouettes (flyers; ground animals too without the shadow map).
    if (SDL_GPUTexture* st = wild3d_->shadowTexture())
        for (const Wildlife3D::ShadowDecal& d : wild3d_->shadowDecals()) {
            if (pointHidden(d.cx, d.cy) || !wl.groundVisible(w, d.cx, d.cy, false)) continue;
            groundQuad(st, d.cx, d.cy, d.hw, d.hh, 0, kAlpha, 0, 0, 0, d.alpha, d.u0, d.v0, d.u1, d.v1, false);
        }
    // A faint blot under the ground animals: a touch of contact (the shadow map and the ambient occlusion do the rest).
    for (const auto& c : wl.critters()) {
        if (render::Wildlife::flyer(c.kind) || !wl.visible(w, c)) continue;
        const float br = render::Wildlife::blobRadius(c);
        if (br > 0.1f) groundQuad(blob_, c.x + 0.2f, c.y + 0.2f, br * 1.1f, br * 0.75f, c.heading, kAlpha, 0, 0, 0, 0.11f, 0, 0, 1, 1, false);
    }
    // Sand in the air: thrown grains, soft puffs of dust.
    for (const auto& g : wl.grains()) {
        if (pointHidden(g.x, g.y) || !wl.groundVisible(w, g.x, g.y, true)) continue;
        const float t = g.age / g.life, gh = terrain_.height(g.x, g.y);
        float s, a, cr, cg, cb;
        if (g.puff) {
            s = g.size * (0.7f + 1.5f * t) * 2.6f;
            a = (1 - t) * (1 - t) * 0.42f;
            cr = g.rock ? 0.62f : 0.95f, cg = g.rock ? 0.56f : 0.84f, cb = g.rock ? 0.50f : 0.64f;
        } else {
            s = g.size * 2.4f;
            a = (1.0f - t * t) * 0.95f;
            cr = (g.rock ? 0.55f : 1.0f) * g.tone, cg = (g.rock ? 0.48f : 0.88f) * g.tone, cb = (g.rock ? 0.42f : 0.66f) * g.tone;
        }
        pushBillboard(blob_, Vec3{g.x, gh + g.z + 0.25f, g.y}, -s * 0.5f, -s * 0.5f, s, s, 0, kAlpha, cr, cg, cb, a, 0, 0.5f, g.x - s * 0.5f,
                      g.y - s * 0.5f, false);
    }
}

}  // namespace d2k::render3d
