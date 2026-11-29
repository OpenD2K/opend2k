#pragma once
// The "Sandstorm" shroud's noise on the GPU (render/haze_noise.hpp: cloud + wisp, RGBA8 with every mip level) and
// their repeating trilinear sampler. The 2D shader path (render/shroud_haze.*) and the 3D pass
// (render3d/shroud_haze3d.*) each own one. 2 x 1.4 MB.

#include <SDL3/SDL.h>

#include <memory>

namespace d2k::render3d {

class HazeTextures {
public:
    // nullptr (logged) when a texture or the sampler cannot be made.
    static std::unique_ptr<HazeTextures> create(SDL_GPUDevice* dev);
    ~HazeTextures();
    HazeTextures(const HazeTextures&) = delete;
    HazeTextures& operator=(const HazeTextures&) = delete;

    SDL_GPUTexture* cloud() const { return tex_[0]; }
    SDL_GPUTexture* wisp() const { return tex_[1]; }
    SDL_GPUSampler* sampler() const { return sampler_; }

private:
    explicit HazeTextures(SDL_GPUDevice* dev) : dev_(dev) {}
    SDL_GPUDevice* dev_;
    SDL_GPUTexture* tex_[2] = {};
    SDL_GPUSampler* sampler_ = nullptr;
};

}  // namespace d2k::render3d
