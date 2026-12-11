#include "render3d/shroud_haze3d.hpp"

#include "render3d/gpu.hpp"
#include "render3d/shader_blobs.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace d2k::render3d {

namespace {
// Fragment uniform buffer 1 of haze3d_fs (Haze3U in render3d/haze_msl.hpp / shaders.hlsl).
struct Haze3FU {
    float eye[4];
    float fwd[4];
    float right[4];
    float up[4];
    float view[4];
    float tex[4];
    float edge[4];
    float xtra[4];
};
// Uniform buffer 2 of the volumetric passes (Haze3VU in render3d/haze_msl.hpp / shaders.hlsl).
struct Haze3VFU {
    float region[4];
    float vol[4];
    float light[4];
    float misc[4];
    float sun[4];
    float noise[4];
    float prevEye[4];
    float prevFwd[4];
    float prevRight[4];
    float prevUp[4];
    float prevShift[4];
};
constexpr int kNoise3 = 64;  // the 3D noise's size (voxels a side)
// A tiling 3D value noise, three octaves (periods 16 / 8 / 4 voxels), 0..1 (R8).
std::vector<Uint8> bakeNoise3() {
    auto hash = [](int x, int y, int z) {
        Uint32 h = Uint32(x) * 374761393u + Uint32(y) * 668265263u + Uint32(z) * 2147483647u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return float((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
    };
    auto value = [&](float x, float y, float z, int period) {
        const int x0 = int(std::floor(x)), y0 = int(std::floor(y)), z0 = int(std::floor(z));
        const float fx = x - x0, fy = y - y0, fz = z - z0;
        const float sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy), sz = fz * fz * (3 - 2 * fz);
        auto at = [&](int i, int j, int k) {
            return hash(((x0 + i) % period + period) % period, ((y0 + j) % period + period) % period, ((z0 + k) % period + period) % period);
        };
        auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
        return lerp(lerp(lerp(at(0, 0, 0), at(1, 0, 0), sx), lerp(at(0, 1, 0), at(1, 1, 0), sx), sy),
                    lerp(lerp(at(0, 0, 1), at(1, 0, 1), sx), lerp(at(0, 1, 1), at(1, 1, 1), sx), sy), sz);
    };
    std::vector<Uint8> out(std::size_t(kNoise3) * kNoise3 * kNoise3);
    for (int z = 0; z < kNoise3; ++z)
        for (int y = 0; y < kNoise3; ++y)
            for (int x = 0; x < kNoise3; ++x) {
                float v = 0, w = 0, amp = 1;
                for (int o = 0, per = 4; o < 3; ++o, per *= 2, amp *= 0.5f) {
                    const float sc = float(per) / kNoise3;
                    v += amp * value(x * sc, y * sc, z * sc, per);
                    w += amp;
                }
                v /= w;
                v = std::clamp((v - 0.5f) * 1.6f + 0.5f, 0.0f, 1.0f);  // (more contrast: value noise sums flatten)
                out[(std::size_t(z) * kNoise3 + y) * kNoise3 + x] = Uint8(v * 255.0f + 0.5f);
            }
    return out;
}
// Fragment / vertex uniforms of the sand smoke (PuffVU / PuffFU / PuffCU in render3d/haze_msl.hpp / shaders.hlsl).
struct PuffVU {
    float eye[4], fwd[4], right[4], up[4], view[4], grid[4], wind[4], region[4], flags[4], size[4];
    float disc[24][4];
    float shift[4];
};
struct PuffFU {
    float sun[4], misc[4];
};
struct PuffCU {
    float scale[4], depth[4];
};
struct SmoothU {
    float k[4];
};
constexpr float kDustMargin = 256;  // the dust map's reach beyond the map (px; the storm is full from 224 px out)
constexpr int kDustMaxTexels = 1024;
}  // namespace

ShroudHaze3D::~ShroudHaze3D() {
    for (SDL_GPUGraphicsPipeline* p : {pipe_, mapPipe_, volPipe_, compPipe_, resPipe_, puffPipe_, puffCompPipe_, smPipe_, zloPipe_})
        if (p) SDL_ReleaseGPUGraphicsPipeline(dev_, p);
    for (SDL_GPUTexture* t : {dust_, vol_, noise3d_, height_, hist_[0].tex[0], hist_[0].tex[1], hist_[1].tex[0], hist_[1].tex[1], puffAccum_, puffReveal_, smooth_[0], smooth_[1], depthFull_, puffZlo_})
        if (t) SDL_ReleaseGPUTexture(dev_, t);
    if (repeat3_) SDL_ReleaseGPUSampler(dev_, repeat3_);
    for (SDL_GPUSampler* s : {nearest_, linear_})
        if (s) SDL_ReleaseGPUSampler(dev_, s);
    if (depth_) SDL_ReleaseGPUTexture(dev_, depth_);
}

SDL_GPUTexture* ShroudHaze3D::ensureDepth(int w, int h, SDL_GPUTextureFormat depthFmt) {
    if (depthFailed_) return nullptr;
    const int hw = std::max(1, (w + 1) / 2), hh = std::max(1, (h + 1) / 2);
    if (depth_ && hw == dw_ && hh == dh_ && depthFmt == depthFmt_) return depth_;
    if (depth_) SDL_ReleaseGPUTexture(dev_, depth_);
    depth_ = nullptr;
    const SDL_GPUTextureUsageFlags use = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (SDL_GPUTextureSupportsFormat(dev_, depthFmt, SDL_GPU_TEXTURETYPE_2D, use)) {
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = depthFmt;
        ci.usage = use;
        ci.width = Uint32(hw);
        ci.height = Uint32(hh);
        ci.layer_count_or_depth = 1;
        ci.num_levels = 1;
        depth_ = SDL_CreateGPUTexture(dev_, &ci);
    }
    if (!depth_) {
        SDL_Log("3D: sandstorm shroud depth not available (%s) - black shroud", SDL_GetError());
        depthFailed_ = true;
        return nullptr;
    }
    dw_ = hw;
    dh_ = hh;
    depthFmt_ = depthFmt;
    return depth_;
}

SDL_GPUTexture* ShroudHaze3D::ensureDepthFull(int w, int h, SDL_GPUTextureFormat depthFmt) {
    w = std::max(1, w), h = std::max(1, h);
    if (depthFull_ && w == dfW_ && h == dfH_ && depthFmt == dfFmt_) return depthFull_;
    if (depthFull_) SDL_ReleaseGPUTexture(dev_, depthFull_);
    depthFull_ = nullptr;
    const SDL_GPUTextureUsageFlags use = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (SDL_GPUTextureSupportsFormat(dev_, depthFmt, SDL_GPU_TEXTURETYPE_2D, use)) {
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = depthFmt;
        ci.usage = use;
        ci.width = Uint32(w);
        ci.height = Uint32(h);
        ci.layer_count_or_depth = 1;
        ci.num_levels = 1;
        depthFull_ = SDL_CreateGPUTexture(dev_, &ci);
    }
    if (!depthFull_) return nullptr;
    dfW_ = w, dfH_ = h, dfFmt_ = depthFmt;
    return depthFull_;
}

bool ShroudHaze3D::ready(SDL_GPUTextureFormat sceneFmt) {
    if (failed_) return false;
    if (!pipe_ || pipeFmt_ != sceneFmt) {
        if (pipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, pipe_);
        pipe_ = nullptr;
        SDL_GPUShader* vs = createShader(dev_, ShaderId::FxcVs, 0, 0);
        SDL_GPUShader* fs = createShader(dev_, ShaderId::Haze3dFs, 5, 2);
        if (vs && fs) {
            SDL_GPUColorTargetDescription ctd{};
            ctd.format = sceneFmt;
            ctd.blend_state.enable_blend = true;
            ctd.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;  // premultiplied: haze x darkness
            ctd.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            ctd.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
            ctd.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            ctd.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            ctd.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
            SDL_GPUGraphicsPipelineCreateInfo pi{};
            pi.vertex_shader = vs;
            pi.fragment_shader = fs;
            pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pi.target_info.color_target_descriptions = &ctd;
            pi.target_info.num_color_targets = 1;
            pipe_ = createPipeline(dev_, pi, "sandstorm shroud");
        }
        for (SDL_GPUShader* s : {vs, fs})
            if (s) SDL_ReleaseGPUShader(dev_, s);
        if (!nearest_) {
            SDL_GPUSamplerCreateInfo si{};
            si.min_filter = si.mag_filter = SDL_GPU_FILTER_NEAREST;
            si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
            si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            nearest_ = SDL_CreateGPUSampler(dev_, &si);
            si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
            linear_ = SDL_CreateGPUSampler(dev_, &si);
        }
        if (!noise_) noise_ = HazeTextures::create(dev_);
        if (!pipe_ || !nearest_ || !linear_ || !noise_) {
            SDL_Log("3D: sandstorm shroud not available (%s) - black shroud", SDL_GetError());
            failed_ = true;
            return false;
        }
        pipeFmt_ = sceneFmt;
    }
    return true;
}

bool ShroudHaze3D::draw(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* scene, SDL_GPUTextureFormat sceneFmt, SDL_GPUTexture* depth,
                        SDL_GPUTexture* mask, const render::HazeLook& look, const View& v, SDL_GPUTexture* eased) {
    if (!scene || !depth || !mask || !ready(sceneFmt)) return false;
    const Haze3FU u{{v.eye.x, v.eye.y, v.eye.z, v.planeY},
                    {v.fwd.x, v.fwd.y, v.fwd.z, v.tanX},
                    {v.right.x, v.right.y, v.right.z, v.tanY},
                    {v.up.x, v.up.y, v.up.z, v.zNear},
                    {v.viewW, v.viewH, v.zFar, v.depthScale},
                    {1.0f / v.depthTexW, 1.0f / v.depthTexH, v.voidDark, v.edgeFade ? 1.0f : 0.0f},
                    {v.edge[0], v.edge[1], v.edge[2], v.edge[3]},
                    {v.edgeHeightFall, v.edgeWiden, 0, v.ndcShiftX}};
    SDL_GPUColorTargetInfo cti{};
    cti.texture = scene;
    cti.load_op = SDL_GPU_LOADOP_LOAD;
    cti.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &cti, 1, nullptr);
    if (!pass) return false;
    const SDL_GPUViewport vpt{0, 0, v.viewW, v.viewH, 0, 1};
    const SDL_Rect sc{0, 0, int(v.viewW + 0.5f), int(v.viewH + 0.5f)};
    SDL_SetGPUViewport(pass, &vpt);
    SDL_SetGPUScissor(pass, &sc);
    SDL_BindGPUGraphicsPipeline(pass, pipe_);
    SDL_PushGPUFragmentUniformData(cmd, 0, &look, sizeof look);
    SDL_PushGPUFragmentUniformData(cmd, 1, &u, sizeof u);
    // (the noise textures in slots 1 / 2, as in the 2D shader: both share the HLSL declarations)
    const SDL_GPUTextureSamplerBinding sb[5] = {{depth, nearest_},
                                                {noise_->cloud(), noise_->sampler()},
                                                {noise_->wisp(), noise_->sampler()},
                                                {mask, linear_},
                                                {eased ? eased : mask, linear_}};
    SDL_BindGPUFragmentSamplers(pass, 0, sb, 5);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
    return true;
}

namespace {
SDL_GPUGraphicsPipeline* makeFullScreenPipe(SDL_GPUDevice* dev, ShaderId fsId, Uint32 samplers, SDL_GPUTextureFormat fmt, bool blend,
                                            const char* what) {
    SDL_GPUShader* vs = createShader(dev, ShaderId::FxcVs, 0, 0);
    SDL_GPUShader* fs = createShader(dev, fsId, samplers, 3);
    SDL_GPUGraphicsPipeline* p = nullptr;
    if (vs && fs) {
        SDL_GPUColorTargetDescription ctd{};
        ctd.format = fmt;
        if (blend) {  // (as draw(): premultiplied, the target's alpha kept)
            ctd.blend_state.enable_blend = true;
            ctd.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            ctd.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            ctd.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
            ctd.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            ctd.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            ctd.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        }
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = vs;
        pi.fragment_shader = fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.color_target_descriptions = &ctd;
        pi.target_info.num_color_targets = 1;
        p = createPipeline(dev, pi, what);
    }
    for (SDL_GPUShader* s : {vs, fs})
        if (s) SDL_ReleaseGPUShader(dev, s);
    return p;
}
}  // namespace

namespace {
SDL_GPUGraphicsPipeline* makeFullScreenPipeU(SDL_GPUDevice* dev, ShaderId fsId, Uint32 samplers, Uint32 uniforms, SDL_GPUTextureFormat fmt,
                                             const char* what) {
    SDL_GPUShader* vs = createShader(dev, ShaderId::FxcVs, 0, 0);
    SDL_GPUShader* fs = createShader(dev, fsId, samplers, uniforms);
    SDL_GPUGraphicsPipeline* p = nullptr;
    if (vs && fs) {
        SDL_GPUColorTargetDescription ctd{};
        ctd.format = fmt;
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = vs;
        pi.fragment_shader = fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.color_target_descriptions = &ctd;
        pi.target_info.num_color_targets = 1;
        p = createPipeline(dev, pi, what);
    }
    for (SDL_GPUShader* sh : {vs, fs})
        if (sh) SDL_ReleaseGPUShader(dev, sh);
    return p;
}
}  // namespace

bool ShroudHaze3D::readyVolume(SDL_GPUTextureFormat sceneFmt) {
    if (volFailed_ || !ready(sceneFmt)) return false;
    if (!mapPipe_) mapPipe_ = makeFullScreenPipe(dev_, ShaderId::Haze3dMapFs, 5, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, false, "storm dust map");
    if (!volPipe_) volPipe_ = makeFullScreenPipe(dev_, ShaderId::Haze3dVolFs, 6, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, false, "storm march");
    if (!resPipe_) resPipe_ = makeFullScreenPipe(dev_, ShaderId::Haze3dResFs, 6, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, false, "storm resolve");
    if (!compPipe_ || compFmt_ != sceneFmt) {
        if (compPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, compPipe_);
        compPipe_ = makeFullScreenPipe(dev_, ShaderId::Haze3dCompFs, 6, sceneFmt, true, "storm composite");
        compFmt_ = sceneFmt;
    }
    if (!mapPipe_ || !volPipe_ || !compPipe_ || !resPipe_) {
        SDL_Log("3D: volumetric sandstorm not available (%s) - the flat storm", SDL_GetError());
        volFailed_ = true;
        return false;
    }
    return true;
}

bool ShroudHaze3D::ensureVolumeTargets(int mapTexW, int mapTexH, int volW, int volH, int slot) {
    auto make = [this](SDL_GPUTexture*& t, int& tw, int& th, int w, int h, SDL_GPUTextureFormat fmt) {
        if (t && tw == w && th == h) return true;
        if (t) SDL_ReleaseGPUTexture(dev_, t);
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = fmt;
        ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = Uint32(w);
        ci.height = Uint32(h);
        ci.layer_count_or_depth = 1;
        ci.num_levels = 1;
        t = SDL_CreateGPUTexture(dev_, &ci);
        tw = w;
        th = h;
        return t != nullptr;
    };
    const bool volResized = !vol_ || volW_ != volW || volH_ != volH;
    if (make(dust_, dustW_, dustH_, mapTexW, mapTexH, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM) &&
        make(vol_, volW_, volH_, volW, volH, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT)) {
        if (volResized)
            for (History& hs : hist_) hs.valid = false;
        History& hs = hist_[slot];
        if (make(hs.tex[0], hs.w[0], hs.h[0], volW, volH, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT) &&
            make(hs.tex[1], hs.w[1], hs.h[1], volW, volH, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT))
            return true;
    }
    SDL_Log("3D: volumetric sandstorm targets failed (%s) - the flat storm", SDL_GetError());
    volFailed_ = true;
    return false;
}

bool ShroudHaze3D::uploadVolumeInputs(SDL_GPUCommandBuffer* cmd, const View& v, float originX, float originZ, int mapTexW, int mapTexH,
                                      float k) {
    // The height texture: the dust map's area at half its texel density (2 x k px per texel).
    const int hw = std::max(1, (mapTexW + 1) / 2), hh = std::max(1, (mapTexH + 1) / 2);
    const Uint64 now = SDL_GetTicksNS();
    const bool sizeChanged = !height_ || hw != heightW_ || hh != heightH_;
    const bool wantHeight = v.groundAt && (sizeChanged || (v.groundGen != heightGen_ && now - heightAt_ > 2000000000ull));
    const bool wantNoise = !noise3d_;
    if (!repeat3_) {
        SDL_GPUSamplerCreateInfo si{};
        si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
        si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        repeat3_ = SDL_CreateGPUSampler(dev_, &si);
        if (!repeat3_) return false;
    }
    if (!wantHeight && !wantNoise) return height_ && noise3d_;
    auto makeTex = [this](SDL_GPUTextureType type, SDL_GPUTextureFormat fmt, int w, int h, int d) {
        SDL_GPUTextureCreateInfo ci{};
        ci.type = type;
        ci.format = fmt;
        ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = Uint32(w);
        ci.height = Uint32(h);
        ci.layer_count_or_depth = Uint32(d);
        ci.num_levels = 1;
        return SDL_CreateGPUTexture(dev_, &ci);
    };
    std::vector<Uint8> noise;
    std::vector<Uint16> hgt;
    if (wantNoise) {
        noise = bakeNoise3();
        noise3d_ = makeTex(SDL_GPU_TEXTURETYPE_3D, SDL_GPU_TEXTUREFORMAT_R8_UNORM, kNoise3, kNoise3, kNoise3);
        if (!noise3d_) return false;
    }
    if (wantHeight) {
        if (sizeChanged) {
            if (height_) SDL_ReleaseGPUTexture(dev_, height_);
            height_ = makeTex(SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREFORMAT_R16_UNORM, hw, hh, 1);
            if (!height_) return false;
            heightW_ = hw;
            heightH_ = hh;
        }
        hgt.resize(std::size_t(hw) * hh);
        const float hk = 2 * k;
        for (int y = 0; y < hh; ++y)
            for (int x = 0; x < hw; ++x) {
                const float hv = v.groundAt(originX + (x + 0.5f) * hk, originZ + (y + 0.5f) * hk);
                hgt[std::size_t(y) * hw + x] = Uint16(std::clamp((hv + 64.0f) / 512.0f, 0.0f, 1.0f) * 65535.0f + 0.5f);
            }
        heightGen_ = v.groundGen;
        heightAt_ = now;
    }
    const Uint32 bytes = Uint32(noise.size() + hgt.size() * 2);
    SDL_GPUTransferBufferCreateInfo tci{};
    tci.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tci.size = bytes;
    SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(dev_, &tci);
    if (!tb) return false;
    if (auto* m = static_cast<Uint8*>(SDL_MapGPUTransferBuffer(dev_, tb, false))) {
        if (!noise.empty()) std::memcpy(m, noise.data(), noise.size());
        if (!hgt.empty()) std::memcpy(m + noise.size(), hgt.data(), hgt.size() * 2);
        SDL_UnmapGPUTransferBuffer(dev_, tb);
    }
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    if (!noise.empty()) {
        SDL_GPUTextureTransferInfo src{tb, 0, 0, 0};
        SDL_GPUTextureRegion dst{};
        dst.texture = noise3d_;
        dst.w = dst.h = dst.d = Uint32(kNoise3);
        SDL_UploadToGPUTexture(cp, &src, &dst, false);
    }
    if (!hgt.empty()) {
        SDL_GPUTextureTransferInfo src{tb, Uint32(noise.size()), 0, 0};
        SDL_GPUTextureRegion dst{};
        dst.texture = height_;
        dst.w = Uint32(hw);
        dst.h = Uint32(hh);
        dst.d = 1;
        SDL_UploadToGPUTexture(cp, &src, &dst, false);
    }
    SDL_EndGPUCopyPass(cp);
    SDL_ReleaseGPUTransferBuffer(dev_, tb);
    return true;
}

bool ShroudHaze3D::drawVolume(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* scene, SDL_GPUTextureFormat sceneFmt, SDL_GPUTexture* depth,
                              SDL_GPUTexture* mask, const render::HazeLook& look, const View& v) {
    if (!scene || !depth || !mask || !readyVolume(sceneFmt) || v.mapW <= 0 || v.mapH <= 0) return false;
    // The dust map: the map and kDustMargin round it, at least 4 px per texel, at most kDustMaxTexels a side.
    const float rw = v.mapW + 2 * kDustMargin, rh = v.mapH + 2 * kDustMargin;
    const float k = std::max(4.0f, std::max(rw, rh) / float(kDustMaxTexels));
    // (the texture is always kDustMaxTexels square - the same grid and look-up for every map size, so the storm under
    // the shroud never depends on it; only the part over the map and its margin is computed, the rest is cleared to the
    // full storm)
    const int uw = std::min(kDustMaxTexels, int(std::ceil(rw / k))), uh = std::min(kDustMaxTexels, int(std::ceil(rh / k)));
    const int mw = kDustMaxTexels, mh = kDustMaxTexels;
    const int vw = std::max(1, int(v.depthTexW)), vh = std::max(1, int(v.depthTexH));
    History& hs = hist_[v.slot == 1 ? 1 : 0];
    if (!ensureVolumeTargets(mw, mh, vw, vh, v.slot == 1 ? 1 : 0)) return false;
    if (!uploadVolumeInputs(cmd, v, -kDustMargin, -kDustMargin, mw, mh, k)) {
        SDL_Log("3D: volumetric sandstorm inputs failed (%s) - the flat storm", SDL_GetError());
        volFailed_ = true;
        return false;
    }
    const int steps = std::clamp(v.steps, 1, 32);
    ++hs.frame;
    Haze3VFU vu{{-kDustMargin, -kDustMargin, float(mw) * k, float(mh) * k},
                      {v.marchLo, v.marchHi, v.planeY, float(steps)},
                      {std::max(v.sunUp, 0.05f), 0.78f, 1.12f, v.jitter ? 1.0f + float(hs.frame % 64u) : 0.0f},
                      {1.0f / float(steps), v.scaleH, v.plumeExtra, v.gain},
                      {v.sunDir.x, v.sunDir.y, v.sunDir.z, v.shadowProbe},
                      {1.0f / v.noisePeriod, v.rise, v.warp, v.drift},
                      {},
                      {},
                      {},
                      {},
                      {}};
    // (heights relative to the camera's ground: planeY 0 - the same bits whatever the terrain under the camera; the
    // terrain's heights are shifted by vol.z in the shader)
    const double eyeRel = double(v.eyeAboveGround >= 0 ? v.eyeAboveGround : double(v.eye.y) - double(v.planeY));
    // The temporal resolve's last camera, in this frame's coordinates (y relative to this frame's ground). A camera cut
    // (a jump, a sharp turn) or a new view size starts the history again.
    const double groundW = double(v.eye.y) - eyeRel;
    const double jump = std::sqrt((v.eye.x - hs.prevEye[0]) * (v.eye.x - hs.prevEye[0]) + (v.eye.y - hs.prevEye[1]) * (v.eye.y - hs.prevEye[1]) +
                                  (v.eye.z - hs.prevEye[2]) * (v.eye.z - hs.prevEye[2]));
    const bool cut = jump > std::max(64.0, 0.5 * eyeRel) || dot(v.fwd, hs.prevFwd) < 0.97f;
    const bool useHist = v.temporal && hs.valid && !cut;
    vu.prevEye[0] = float(hs.prevEye[0]);
    vu.prevEye[1] = float(hs.prevEye[1] - groundW);
    vu.prevEye[2] = float(hs.prevEye[2]);
    vu.prevEye[3] = useHist ? 1.0f : 0.0f;
    vu.prevFwd[0] = hs.prevFwd.x, vu.prevFwd[1] = hs.prevFwd.y, vu.prevFwd[2] = hs.prevFwd.z, vu.prevFwd[3] = hs.prevTanX;
    vu.prevRight[0] = hs.prevRight.x, vu.prevRight[1] = hs.prevRight.y, vu.prevRight[2] = hs.prevRight.z, vu.prevRight[3] = hs.prevTanY;
    vu.prevShift[0] = hs.prevShift;
    vu.prevUp[0] = hs.prevUp.x, vu.prevUp[1] = hs.prevUp.y, vu.prevUp[2] = hs.prevUp.z, vu.prevUp[3] = std::clamp(v.historyWeight, 0.02f, 1.0f);
    hs.prevEye[0] = v.eye.x, hs.prevEye[1] = v.eye.y, hs.prevEye[2] = v.eye.z;
    hs.prevFwd = v.fwd, hs.prevRight = v.right, hs.prevUp = v.up, hs.prevTanX = v.tanX, hs.prevTanY = v.tanY, hs.prevShift = v.ndcShiftX;
    Haze3FU u{{v.eye.x, float(eyeRel), v.eye.z, 0.0f},
              {v.fwd.x, v.fwd.y, v.fwd.z, v.tanX},
              {v.right.x, v.right.y, v.right.z, v.tanY},
              {v.up.x, v.up.y, v.up.z, v.zNear},
              {v.viewW, v.viewH, v.zFar, v.depthScale},
              {1.0f / v.depthTexW, 1.0f / v.depthTexH, v.voidDark, v.edgeFade ? 1.0f : 0.0f},
              {v.edge[0], v.edge[1], v.edge[2], v.edge[3]},
              {0, 0, 0, v.ndcShiftX}};
    auto pass = [&](SDL_GPUTexture* target, int load, float w, float h, SDL_GPUGraphicsPipeline* pipe, const Haze3FU& uu,
                    const SDL_GPUTextureSamplerBinding* sb, Uint32 nsb, int scW = 0, int scH = 0) {
        SDL_GPUColorTargetInfo cti{};
        cti.texture = target;
        cti.load_op = load == 1 ? SDL_GPU_LOADOP_LOAD : load == 2 ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_DONT_CARE;
        cti.clear_color = {1.0f, 1.0f, 0.5f, 0.2f};  // (the dust map's full storm: coverage 1, pattern, mid plume, flat ground)
        cti.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* p = SDL_BeginGPURenderPass(cmd, &cti, 1, nullptr);
        if (!p) return false;
        const SDL_GPUViewport vpt{0, 0, w, h, 0, 1};
        const SDL_Rect sc{0, 0, scW > 0 ? scW : int(w + 0.5f), scH > 0 ? scH : int(h + 0.5f)};
        SDL_SetGPUViewport(p, &vpt);
        SDL_SetGPUScissor(p, &sc);
        SDL_BindGPUGraphicsPipeline(p, pipe);
        SDL_PushGPUFragmentUniformData(cmd, 0, &look, sizeof look);
        SDL_PushGPUFragmentUniformData(cmd, 1, &uu, sizeof uu);
        SDL_PushGPUFragmentUniformData(cmd, 2, &vu, sizeof vu);
        SDL_BindGPUFragmentSamplers(p, 0, sb, nsb);
        SDL_DrawGPUPrimitives(p, 3, 1, 0, 0);
        SDL_EndGPURenderPass(p);
        return true;
    };
    // 1 the dust map (view.xy: its texels).
    Haze3FU um = u;
    um.view[0] = float(mw);
    um.view[1] = float(mh);
    const SDL_GPUTextureSamplerBinding sbMap[5] = {{depth, nearest_},
                                                   {noise_->cloud(), noise_->sampler()},
                                                   {noise_->wisp(), noise_->sampler()},
                                                   {mask, linear_},
                                                   {height_, linear_}};
    if (!pass(dust_, 2, float(mw), float(mh), mapPipe_, um, sbMap, 5, uw, uh)) return false;
    // 2 the march over the half-size depth's viewport.
    const SDL_GPUTextureSamplerBinding sbVol[6] = {{depth, nearest_},
                                                   {noise_->cloud(), noise_->sampler()},
                                                   {noise_->wisp(), noise_->sampler()},
                                                   {mask, linear_},
                                                   {dust_, linear_},
                                                   {noise3d_, repeat3_}};
    if (!pass(vol_, 0, v.viewW * v.depthScale, v.viewH * v.depthScale, volPipe_, u, sbVol, 6)) return false;
    // 2b the temporal resolve: the march + last frame's resolved result -> the other history texture.
    const int prev = hs.cur, next = 1 - hs.cur;
    const SDL_GPUTextureSamplerBinding sbRes[6] = {{depth, nearest_},
                                                   {noise_->cloud(), noise_->sampler()},
                                                   {noise_->wisp(), noise_->sampler()},
                                                   {mask, linear_},
                                                   {vol_, nearest_},
                                                   {hs.tex[prev], linear_}};
    if (!pass(hs.tex[next], 0, v.viewW * v.depthScale, v.viewH * v.depthScale, resPipe_, u, sbRes, 6)) return false;
    hs.cur = next;
    hs.valid = true;
    // 3 the composite over the scene.
    const SDL_GPUTextureSamplerBinding sbComp[6] = {{depth, nearest_},
                                                    {noise_->cloud(), noise_->sampler()},
                                                    {noise_->wisp(), noise_->sampler()},
                                                    {mask, linear_},
                                                    {dust_, linear_},
                                                    {hs.tex[hs.cur], nearest_}};
    return pass(scene, 1, v.viewW, v.viewH, compPipe_, u, sbComp, 6);
}

bool ShroudHaze3D::readyPuffs(SDL_GPUTextureFormat sceneFmt) {
    if (puffFailed_ || !ready(sceneFmt)) return false;
    if (revealFmt_ == SDL_GPU_TEXTUREFORMAT_INVALID) {
        const SDL_GPUTextureUsageFlags use = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        revealFmt_ = SDL_GPUTextureSupportsFormat(dev_, SDL_GPU_TEXTUREFORMAT_R16_FLOAT, SDL_GPU_TEXTURETYPE_2D, use)
                         ? SDL_GPU_TEXTUREFORMAT_R16_FLOAT
                         : SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    }
    if (!puffPipe_) {
        SDL_GPUShader* vs = createShader(dev_, ShaderId::Haze3dPuffVs, 2, 1);
        SDL_GPUShader* fs = createShader(dev_, ShaderId::Haze3dPuffFs, 4, 3);
        if (vs && fs) {
            SDL_GPUColorTargetDescription ctd[2]{};
            ctd[0].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;  // (sum of premultiplied colour x weight, of weight)
            ctd[0].blend_state.enable_blend = true;
            ctd[0].blend_state.src_color_blendfactor = ctd[0].blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            ctd[0].blend_state.src_alpha_blendfactor = ctd[0].blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            ctd[0].blend_state.color_blend_op = ctd[0].blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
            ctd[1].format = revealFmt_;  // (the revealage: x (1 - a) per puff)
            ctd[1].blend_state.enable_blend = true;
            ctd[1].blend_state.src_color_blendfactor = ctd[1].blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            ctd[1].blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
            ctd[1].blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            ctd[1].blend_state.color_blend_op = ctd[1].blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
            SDL_GPUGraphicsPipelineCreateInfo pi{};
            pi.vertex_shader = vs;
            pi.fragment_shader = fs;
            pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pi.target_info.color_target_descriptions = ctd;
            pi.target_info.num_color_targets = 2;
            puffPipe_ = createPipeline(dev_, pi, "storm puffs");
        }
        for (SDL_GPUShader* sh : {vs, fs})
            if (sh) SDL_ReleaseGPUShader(dev_, sh);
    }
    if (!puffCompPipe_ || puffCompFmt_ != sceneFmt) {
        if (puffCompPipe_) SDL_ReleaseGPUGraphicsPipeline(dev_, puffCompPipe_);
        puffCompPipe_ = nullptr;
        SDL_GPUShader* vs = createShader(dev_, ShaderId::FxcVs, 0, 0);
        SDL_GPUShader* fs = createShader(dev_, ShaderId::Haze3dPuffcFs, 5, 3);
        if (vs && fs) {
            SDL_GPUColorTargetDescription ctd{};
            ctd.format = sceneFmt;
            ctd.blend_state.enable_blend = true;  // (premultiplied over the scene, its alpha kept)
            ctd.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            ctd.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            ctd.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
            ctd.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            ctd.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            ctd.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
            SDL_GPUGraphicsPipelineCreateInfo pi{};
            pi.vertex_shader = vs;
            pi.fragment_shader = fs;
            pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pi.target_info.color_target_descriptions = &ctd;
            pi.target_info.num_color_targets = 1;
            puffCompPipe_ = createPipeline(dev_, pi, "storm puffs composite");
        }
        for (SDL_GPUShader* sh : {vs, fs})
            if (sh) SDL_ReleaseGPUShader(dev_, sh);
        puffCompFmt_ = sceneFmt;
    }
    if (!smPipe_) smPipe_ = makeFullScreenPipeU(dev_, ShaderId::Haze3dSmFs, 2, 1, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, "storm puffs mask");
    if (!zloPipe_) zloPipe_ = makeFullScreenPipeU(dev_, ShaderId::Haze3dPfzFs, 4, 3, SDL_GPU_TEXTUREFORMAT_R32_FLOAT, "storm puffs depth");
    if (!puffPipe_ || !puffCompPipe_ || !smPipe_ || !zloPipe_) {
        SDL_Log("3D: sand smoke not available (%s) - the flat storm", SDL_GetError());
        puffFailed_ = true;
        return false;
    }
    return true;
}

// The shroud mask eased over time per texel (haze3dsm_fs): the sand smoke's puffs and (smoke4) its base read it - a reveal
// dissolves over 2 .. 3 s with ragged edges, a darkening comes back slowly for the puffs (the base takes the larger of the
// two, so it never shows less storm than the mask). Returns the eased texture for this frame, or `mask` when off.
SDL_GPUTexture* ShroudHaze3D::easeMask(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* mask, SDL_GPUTextureFormat sceneFmt, const View& v) {
    easedFrame_ = nullptr;
    if (!cmd || !mask || !readyPuffs(sceneFmt)) return mask;
    SDL_GPUTexture* out = mask;
    // The puffs' mask: the shroud mask eased over time per texel (haze3dsm_fs) - a reveal thins the smoke over about a
    // second, nothing flickers when a unit reveals cell after cell. (Only the puffs read it; the base keeps the real mask.)
    static const bool smoothOff = [] {  // (D2K_STORM_SMOOTH_OFF=1, A/B: the puffs read the shroud mask itself)
        const char* e = std::getenv("D2K_STORM_SMOOTH_OFF");
        return e && e[0] == '1';
    }();
    if (!smoothOff && v.maskW > 0 && v.maskH > 0) {
        if (!smooth_[0] || smW_ != v.maskW || smH_ != v.maskH) {
            for (SDL_GPUTexture*& t : smooth_) {
                if (t) SDL_ReleaseGPUTexture(dev_, t);
                SDL_GPUTextureCreateInfo ci{};
                ci.type = SDL_GPU_TEXTURETYPE_2D;
                ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
                ci.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
                ci.width = Uint32(v.maskW);
                ci.height = Uint32(v.maskH);
                ci.layer_count_or_depth = 1;
                ci.num_levels = 1;
                t = SDL_CreateGPUTexture(dev_, &ci);
            }
            smW_ = v.maskW, smH_ = v.maskH, smValid_ = false;
        }
        if (smooth_[0] && smooth_[1]) {
            const int next = 1 - smCur_;
            const float dt = std::clamp(v.dt, 0.0f, 0.25f);
            const SmoothU su{{dt, std::exp(-dt / 4.0f), smValid_ && !v.maskSnap ? 1.0f : 0.0f, dt * 0.02f}};
            SDL_GPUColorTargetInfo st{};
            st.texture = smooth_[next];
            st.load_op = SDL_GPU_LOADOP_DONT_CARE;
            st.store_op = SDL_GPU_STOREOP_STORE;
            if (SDL_GPURenderPass* sp = SDL_BeginGPURenderPass(cmd, &st, 1, nullptr)) {
                const SDL_GPUViewport sv{0, 0, float(v.maskW), float(v.maskH), 0, 1};
                SDL_SetGPUViewport(sp, &sv);
                SDL_BindGPUGraphicsPipeline(sp, smPipe_);
                SDL_PushGPUFragmentUniformData(cmd, 0, &su, sizeof su);
                const SDL_GPUTextureSamplerBinding sb[2] = {{mask, nearest_}, {smooth_[smCur_], nearest_}};
                SDL_BindGPUFragmentSamplers(sp, 0, sb, 2);
                SDL_DrawGPUPrimitives(sp, 3, 1, 0, 0);
                SDL_EndGPURenderPass(sp);
                smCur_ = next;
                smValid_ = true;
                out = smooth_[smCur_];
            }
        }
    }
    easedFrame_ = out != mask ? out : nullptr;
    return out;
}

bool ShroudHaze3D::drawPuffs(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* scene, SDL_GPUTextureFormat sceneFmt, SDL_GPUTexture* depth,
                             SDL_GPUTexture* depthFull, SDL_GPUTexture* mask, const render::HazeLook& look, const View& v) {
    puffCount_ = 0;
    if (!scene || !depth || !mask || !readyPuffs(sceneFmt) || v.mapW <= 0 || v.mapH <= 0) return false;
    // The terrain's height (the puffs' ground at the storm's edge) and the 3D noise (the blobs' shapes): the volume's inputs.
    const float rw = v.mapW + 2 * kDustMargin, rh = v.mapH + 2 * kDustMargin;
    const float k = std::max(4.0f, std::max(rw, rh) / float(kDustMaxTexels));
    if (!uploadVolumeInputs(cmd, v, -kDustMargin, -kDustMargin, kDustMaxTexels, kDustMaxTexels, k)) {
        SDL_Log("3D: sand smoke inputs failed (%s) - the flat storm", SDL_GetError());
        puffFailed_ = true;
        return false;
    }
    // The OIT targets: the half-size depth's size, smaller still when that is large (the soft quads' overdraw is the cost):
    // 1 / f of it, f = sqrt(half-size px / 0.35 M) in 1 .. 2 - set by the render size only, never by the camera.
    const float hw = v.viewW * v.depthScale, hh = v.viewH * v.depthScale;
    const float f = std::clamp(std::sqrt(hw * hh / 0.35e6f), 1.0f, 2.0f);
    static float loggedF = 0;
    if (std::fabs(f - loggedF) > 0.05f) {
        loggedF = f;
        SDL_Log("3D: sand smoke at 1/%.2f of the half-size view (%.0f x %.0f)", f, hw, hh);
    }
    const int vw = std::max(1, int(std::ceil(v.depthTexW / f))), vh = std::max(1, int(std::ceil(v.depthTexH / f)));
    if (!puffAccum_ || puffW_ != vw || puffH_ != vh) {
        if (puffAccum_) SDL_ReleaseGPUTexture(dev_, puffAccum_);
        if (puffReveal_) SDL_ReleaseGPUTexture(dev_, puffReveal_);
        if (puffZlo_) SDL_ReleaseGPUTexture(dev_, puffZlo_);
        puffAccum_ = puffReveal_ = puffZlo_ = nullptr;
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = Uint32(vw);
        ci.height = Uint32(vh);
        ci.layer_count_or_depth = 1;
        ci.num_levels = 1;
        ci.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        puffAccum_ = SDL_CreateGPUTexture(dev_, &ci);
        ci.format = revealFmt_;
        puffReveal_ = SDL_CreateGPUTexture(dev_, &ci);
        ci.format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
        puffZlo_ = SDL_CreateGPUTexture(dev_, &ci);
        if (!puffAccum_ || !puffReveal_ || !puffZlo_) {
            SDL_Log("3D: sand smoke targets failed (%s) - the flat storm", SDL_GetError());
            puffFailed_ = true;
            return false;
        }
        puffW_ = vw;
        puffH_ = vh;
    }
    SDL_GPUTexture* puffMask = easedFrame_ ? easedFrame_ : mask;
    // The depth the puffs are tested against and upsampled with: the full-size one when there is one (crisp silhouettes),
    // else the half-size one. dpx: its px per full-res px.
    SDL_GPUTexture* dTex = depthFull ? depthFull : depth;
    const float dpx = depthFull ? 1.0f : v.depthScale;
    const float dW = depthFull ? v.fullTexW : v.depthTexW, dH = depthFull ? v.fullTexH : v.depthTexH;
    // Coordinates relative to the camera's ground (as the volume: the same bits whatever the terrain under the camera).
    const float eyeRel = v.eyeAboveGround >= 0 ? v.eyeAboveGround : v.eye.y - v.planeY;
    // The puffs that can show: the slots under the ground the view's corner rays reach between the lowest ground and the
    // tallest puff's top, widened by a puff's reach and drift, within the map and its storm margin.
    const float S = std::max(8.0f, v.puffSpacing), rMax = v.puffRMax, rMin = v.puffRMin;
    float x0 = 1e30f, z0 = 1e30f, x1 = -1e30f, z1 = -1e30f;
    static const float kNdc[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}};
    for (const float py : {-64.0f, v.puffTop + 1.6f * rMax}) {
        for (int c = 0; c < 4; ++c) {
            const Vec3 r = v.fwd + v.right * ((kNdc[c][0] + v.ndcShiftX) * v.tanX) + v.up * (kNdc[c][1] * v.tanY);
            float t = r.y < -1e-4f ? (py - eyeRel) / r.y : v.zFar;
            t = std::clamp(t, 0.0f, v.zFar);
            const float px = v.eye.x + r.x * t, pz = v.eye.z + r.z * t;
            x0 = std::min(x0, px), x1 = std::max(x1, px), z0 = std::min(z0, pz), z1 = std::max(z1, pz);
        }
    }
    const float reach = rMax * 2.0f + 96.0f;  // (a grown puff's reach and its drift: the window's edge stays off screen)
    x0 = std::max(x0 - reach, -kDustMargin), z0 = std::max(z0 - reach, -kDustMargin);
    x1 = std::min(x1 + reach, v.mapW + kDustMargin), z1 = std::min(z1 + reach, v.mapH + kDustMargin);
    if (x1 <= x0 || z1 <= z0) return true;
    const int lives = std::clamp(v.puffLives, 1, 4);
    // (one fixed world grid at every zoom - never coarsened, so nothing re-shuffles when the camera moves: the map and its
    // margin are at most ~89 x 89 slots, under puffMax)
    const long ix0 = long(std::floor(x0 / S)), iz0 = long(std::floor(z0 / S));
    const long nx = long(std::floor(x1 / S)) - ix0 + 1, nz = long(std::floor(z1 / S)) - iz0 + 1;
    const long count = std::min<long>(nx * nz * lives, v.puffMax);
    PuffVU pv{{v.eye.x, eyeRel, v.eye.z, v.planeY},
                    {v.fwd.x, v.fwd.y, v.fwd.z, v.tanX},
                    {v.right.x, v.right.y, v.right.z, v.tanY},
                    {v.up.x, v.up.y, v.up.z, v.zNear},
                    {v.zFar, v.camDist, look.wind[2], v.puffTop},
                    {float(ix0), float(iz0), float(nx), S},
                    {look.wind[0], look.wind[1], v.mapW, v.mapH},
                    {-kDustMargin, -kDustMargin, float(kDustMaxTexels) * k, float(kDustMaxTexels) * k},
                    {v.edge[0] > 0.5f ? 1.0f : 0.0f, v.edgeFade ? 1.0f : 0.0f, float(lives), v.puffAlpha},
                    {rMin, rMax, v.puffLifeMin, v.puffLifeMax},
                    {},
                    {v.ndcShiftX, 0, 0, 0}};
    static_assert(sizeof(pv.disc) == sizeof(look.disc), "PuffVU::disc mirrors HazeLook::disc");
    std::memcpy(pv.disc, look.disc, sizeof pv.disc);
    const PuffFU pf{{v.sunDir.x, v.sunDir.y, v.sunDir.z, v.puffSoft}, {v.camDist, 16.0f, 0, 0}};
    // (the fragment's pixel -> the scene's: x f / depthScale; -> the depth texture: that x dpx / its size)
    const Haze3FU u{{v.eye.x, eyeRel, v.eye.z, 0.0f},
                    {v.fwd.x, v.fwd.y, v.fwd.z, v.tanX},
                    {v.right.x, v.right.y, v.right.z, v.tanY},
                    {v.up.x, v.up.y, v.up.z, v.zNear},
                    {v.viewW, v.viewH, v.zFar, v.depthScale / f},
                    {f / v.depthScale * dpx / dW, f / v.depthScale * dpx / dH, v.voidDark, v.edgeFade ? 1.0f : 0.0f},
                    {v.edge[0], v.edge[1], v.edge[2], v.edge[3]},
                    {0, 0, 0, v.ndcShiftX}};
    // 1 the puffs into the OIT targets.
    SDL_GPUColorTargetInfo cti[2]{};
    cti[0].texture = puffAccum_;
    cti[0].load_op = SDL_GPU_LOADOP_CLEAR;
    cti[0].clear_color = {0, 0, 0, 0};
    cti[0].store_op = SDL_GPU_STOREOP_STORE;
    cti[1].texture = puffReveal_;
    cti[1].load_op = SDL_GPU_LOADOP_CLEAR;
    cti[1].clear_color = {1, 1, 1, 1};
    cti[1].store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* p = SDL_BeginGPURenderPass(cmd, cti, 2, nullptr);
    if (!p) return false;
    const SDL_GPUViewport vpt{0, 0, hw / f, hh / f, 0, 1};
    const SDL_Rect sc{0, 0, std::min(vw, int(std::ceil(hw / f))), std::min(vh, int(std::ceil(hh / f)))};
    SDL_SetGPUViewport(p, &vpt);
    SDL_SetGPUScissor(p, &sc);
    SDL_BindGPUGraphicsPipeline(p, puffPipe_);
    SDL_PushGPUVertexUniformData(cmd, 0, &pv, sizeof pv);
    SDL_PushGPUFragmentUniformData(cmd, 0, &look, sizeof look);
    SDL_PushGPUFragmentUniformData(cmd, 1, &u, sizeof u);
    SDL_PushGPUFragmentUniformData(cmd, 2, &pf, sizeof pf);
    const SDL_GPUTextureSamplerBinding vsb[2] = {{puffMask, linear_}, {height_, linear_}};
    SDL_BindGPUVertexSamplers(p, 0, vsb, 2);
    const SDL_GPUTextureSamplerBinding fsb[4] = {{dTex, nearest_}, {noise3d_, repeat3_}, {noise3d_, repeat3_}, {mask, linear_}};
    SDL_BindGPUFragmentSamplers(p, 0, fsb, 4);
    SDL_DrawGPUPrimitives(p, 6, Uint32(count), 0, 0);
    SDL_EndGPURenderPass(p);
    puffCount_ = int(count);
    // 2 the resolve's depth per low-res texel (the storm's floor under full shroud), then the resolve over the scene.
    const PuffCU cz{{f / v.depthScale, f / v.depthScale, float(vw), float(vh)}, {dpx / dW, dpx / dH, v.zNear, v.zFar}};
    Haze3FU uz = u;
    uz.view[3] = 1.0f;
    {
        SDL_GPUColorTargetInfo zt{};
        zt.texture = puffZlo_;
        zt.load_op = SDL_GPU_LOADOP_DONT_CARE;
        zt.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* zp = SDL_BeginGPURenderPass(cmd, &zt, 1, nullptr);
        if (!zp) return false;
        const SDL_GPUViewport zv{0, 0, float(vw), float(vh), 0, 1};
        SDL_SetGPUViewport(zp, &zv);
        SDL_BindGPUGraphicsPipeline(zp, zloPipe_);
        SDL_PushGPUFragmentUniformData(cmd, 0, &look, sizeof look);
        SDL_PushGPUFragmentUniformData(cmd, 1, &uz, sizeof uz);
        SDL_PushGPUFragmentUniformData(cmd, 2, &cz, sizeof cz);
        const SDL_GPUTextureSamplerBinding zb[4] = {{dTex, nearest_}, {dTex, nearest_}, {dTex, nearest_}, {mask, linear_}};
        SDL_BindGPUFragmentSamplers(zp, 0, zb, 4);
        SDL_DrawGPUPrimitives(zp, 3, 1, 0, 0);
        SDL_EndGPURenderPass(zp);
    }
    SDL_GPUColorTargetInfo ct{};
    ct.texture = scene;
    ct.load_op = SDL_GPU_LOADOP_LOAD;
    ct.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* c = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
    if (!c) return false;
    const SDL_GPUViewport fv{0, 0, v.viewW, v.viewH, 0, 1};
    const SDL_Rect fsc{0, 0, int(v.viewW + 0.5f), int(v.viewH + 0.5f)};
    SDL_SetGPUViewport(c, &fv);
    SDL_SetGPUScissor(c, &fsc);
    SDL_BindGPUGraphicsPipeline(c, puffCompPipe_);
    const PuffCU cu{{f / v.depthScale, f / v.depthScale, float(vw), float(vh)}, {dpx / dW, dpx / dH, v.zNear, v.zFar}};
    // (the camera for the depth's world points: Haze3U in full-res px - view.xy the scene's size)
    Haze3FU uc = u;
    uc.view[3] = 1.0f;
    SDL_PushGPUFragmentUniformData(cmd, 0, &look, sizeof look);
    SDL_PushGPUFragmentUniformData(cmd, 1, &uc, sizeof uc);
    SDL_PushGPUFragmentUniformData(cmd, 2, &cu, sizeof cu);
    const SDL_GPUTextureSamplerBinding csb[5] = {{puffAccum_, nearest_}, {puffReveal_, nearest_}, {dTex, nearest_}, {mask, linear_},
                                                 {puffZlo_, nearest_}};
    SDL_BindGPUFragmentSamplers(c, 0, csb, 5);
    SDL_DrawGPUPrimitives(c, 3, 1, 0, 0);
    SDL_EndGPURenderPass(c);
    return true;
}

}  // namespace d2k::render3d
