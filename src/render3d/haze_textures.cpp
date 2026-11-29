#include "render3d/haze_textures.hpp"

#include "render/haze_noise.hpp"
#include "render3d/gpu.hpp"

#include <cstdint>
#include <cstring>
#include <vector>

namespace d2k::render3d {

HazeTextures::~HazeTextures() {
    for (SDL_GPUTexture* t : tex_)
        if (t) SDL_ReleaseGPUTexture(dev_, t);
    if (sampler_) SDL_ReleaseGPUSampler(dev_, sampler_);
}

std::unique_ptr<HazeTextures> HazeTextures::create(SDL_GPUDevice* dev) {
    if (!dev) return nullptr;
    const Uint64 t0 = SDL_GetTicksNS();
    const render::HazeNoise& noise = render::hazeNoise();
    std::unique_ptr<HazeTextures> h(new HazeTextures(dev));
    SDL_GPUCommandBuffer* cmd = gpuAcquire(dev, "sandstorm noise upload");
    if (!cmd) return nullptr;
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    std::vector<SDL_GPUTransferBuffer*> temps;
    bool ok = true;
    for (int k = 0; k < 2 && ok; ++k) {
        const int size = k == 0 ? render::HazeNoise::kCloudSize : render::HazeNoise::kWispSize;
        int levels = 1;
        for (int n = size; n > 1; n /= 2) ++levels;
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = ci.height = Uint32(size);
        ci.layer_count_or_depth = 1;
        ci.num_levels = Uint32(levels);
        h->tex_[k] = SDL_CreateGPUTexture(dev, &ci);
        if (!h->tex_[k]) {
            ok = false;
            break;
        }
        std::vector<std::uint8_t> px = k == 0 ? noise.cloud : noise.wisp;
        int n = size;
        for (int l = 0; l < levels && ok; ++l) {
            SDL_GPUTransferBufferCreateInfo tbi{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, Uint32(px.size()), 0};
            SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(dev, &tbi);
            void* dst = tb ? SDL_MapGPUTransferBuffer(dev, tb, false) : nullptr;
            if (!dst) {
                if (tb) SDL_ReleaseGPUTransferBuffer(dev, tb);
                ok = false;
                break;
            }
            std::memcpy(dst, px.data(), px.size());
            SDL_UnmapGPUTransferBuffer(dev, tb);
            temps.push_back(tb);
            SDL_GPUTextureTransferInfo ti{tb, 0, Uint32(n), Uint32(n)};
            SDL_GPUTextureRegion reg{};
            reg.texture = h->tex_[k];
            reg.mip_level = Uint32(l);
            reg.w = reg.h = Uint32(n);
            reg.d = 1;
            SDL_UploadToGPUTexture(cp, &ti, &reg, false);
            if (n > 1) {
                px = render::hazeNoiseHalf(px, n);
                n /= 2;
            }
        }
    }
    SDL_EndGPUCopyPass(cp);
    gpuSubmit(cmd, "sandstorm noise upload");
    for (SDL_GPUTransferBuffer* tb : temps) SDL_ReleaseGPUTransferBuffer(dev, tb);
    if (ok) {
        SDL_GPUSamplerCreateInfo si{};
        si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
        si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
        si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        si.max_lod = 16;
        h->sampler_ = SDL_CreateGPUSampler(dev, &si);
        ok = h->sampler_ != nullptr;
    }
    if (!ok) {
        SDL_Log("Sandstorm shroud: noise textures not available (%s)", SDL_GetError());
        return nullptr;
    }
    SDL_Log("Sandstorm shroud: noise textures %d + %d px, in %.0f ms", render::HazeNoise::kCloudSize, render::HazeNoise::kWispSize,
            double(SDL_GetTicksNS() - t0) / 1e6);
    return h;
}

}  // namespace d2k::render3d
