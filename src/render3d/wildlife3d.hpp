#pragma once
// Wildlife in the 3D view (render/wildlife.hpp, docs/3d-mode.md "Wildlife"): the animals' posed meshes
// (render/wildlife_mesh.hpp: position, normal, albedo, gloss per vertex) drawn as real lit geometry through the 3D
// models' own shaders (model_vs / model_fs: the frame's sun and sky, the sun shadow map, ambient occlusion, the
// battle's lights, haze, shroud), with depth - the ground animals also as casters in the sun shadow map, all of
// them in the ambient occlusion's depth. Nothing of the model renderer itself is used: the animals also show with
// "3D models: Sprites". One dynamic vertex / index buffer for all of them, rebuilt every frame.
// The flyers' shadows are soft silhouettes on the ground instead (the Reimagined terrain's shadow filter is made for
// cliffs and loses a wing's thin shadow): each flyer's mesh is rasterised from above along the sun
// (render/wildlife_raster.hpp, as Enhanced 2D does) into a small atlas texture, which the renderer lays on the
// terrain as a decal. Render only.

#include "render/wildlife.hpp"
#include "render/wildlife_raster.hpp"
#include "render3d/light_buffer.hpp"
#include "render3d/math3d.hpp"

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

namespace d2k::game {
class World;
}

namespace d2k::render3d {

class Camera3D;
class Terrain;
struct ModelFrame;

class Wildlife3D {
public:
    explicit Wildlife3D(SDL_GPUDevice* dev) : dev_(dev) {}
    ~Wildlife3D();
    Wildlife3D(const Wildlife3D&) = delete;
    Wildlife3D& operator=(const Wildlife3D&) = delete;

    // A shadow silhouette to lay on the ground: the world rectangle (centre, half sizes; u along east, v along
    // south), its part of shadowTexture(), its darkness.
    struct ShadowDecal {
        float cx = 0, cy = 0, hw = 0, hh = 0;
        float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
        float alpha = 0;
    };

    // The CPU side of the frame (once the frame's camera and sun are known): poses the visible animals (and those
    // whose shadow is in view) at a level of detail by their size on screen, stands the ground animals on the
    // terrain, writes the vertices, rasterises the shadow silhouettes. sun: towards the sun; ceiling: the greatest
    // height (world y) a flyer is drawn at; albedo: a factor on the animals' colours (the Realistic grade's shader
    // darkens every model: they get it back); groundShadows: also silhouettes for the ground animals (no sun
    // shadow map this frame).
    void collect(const game::World& w, const render::Wildlife& wl, const Terrain& terrain, const Camera3D& cam, const Vec3& sun,
                 float ceiling, float albedo, bool groundShadows);
    const std::vector<ShadowDecal>& shadowDecals() const { return decals_; }
    SDL_GPUTexture* shadowTexture() const { return shadowTex_; }  // alpha = coverage (nullptr until the first shadow)
    // Uploads what collect() made (its own copy pass on `cmd`; call outside a render pass).
    void prepare(SDL_GPUCommandBuffer* cmd);
    // In the scene pass, after the terrain and the models: lit, depth-tested and depth-writing.
    int draw(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const ModelFrame& f, SDL_GPUTexture* white);
    // In a depth-only pass: the sun shadow map (shadowCasters = true: the ground animals, with the depth bias) or a
    // depth seen from the camera (false: all of them, exact).
    int drawDepth(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const Mat4& viewProj, SDL_GPUTextureFormat format,
                  bool shadowCasters);
    int animals() const { return animals_; }
    std::uint32_t triangles() const { return std::uint32_t(idx_.size() / 3); }

private:
    struct Range {
        std::uint32_t first = 0, count = 0;
        float alpha = 1;
    };
    static constexpr int kShadowAtlas = 512;
    bool ensurePipelines(const ModelFrame& f);
    bool ensureDepthPipelines(SDL_GPUTextureFormat format);
    void release();

    SDL_GPUDevice* dev_;
    render::WildRaster raster_;
    render::WildSpriteCache shadowCache_;  // the silhouettes are kept for a few frames (a decal moves freely)
    Vec3 lastSun_{};
    // The posed meshes are kept for a few frames as well while an animal is small on screen (an idle mouse is posed
    // 12 times a second, not 120): per animal (Critter::seed) its mesh round its own ground point.
    struct Posed {
        std::uint32_t id = 0;
        double time = 0;
        float detail = 0;
        int unused = 0;
        render::WildMesh mesh;
    };
    std::vector<Posed> posed_;
    std::vector<float> verts_;
    std::vector<std::uint32_t> idx_;
    // The index buffer's order: opaque ground animals, opaque flyers, then the fading ones (one range each).
    std::uint32_t groundCount_ = 0, opaqueCount_ = 0;
    std::vector<Range> faded_;
    int animals_ = 0;
    std::vector<ShadowDecal> decals_;
    std::vector<std::uint8_t> shadowPx_;  // the atlas's pixels (RGBA), rebuilt every frame
    int penX_ = 0, penY_ = 0, rowH_ = 0;
    SDL_GPUTexture* shadowTex_ = nullptr;
    SDL_GPUTransferBuffer* shadowTb_ = nullptr;
    SDL_GPUBuffer* vb_ = nullptr;
    SDL_GPUBuffer* ib_ = nullptr;
    SDL_GPUTransferBuffer* tb_ = nullptr;
    std::uint32_t vbCap_ = 0, ibCap_ = 0, tbCap_ = 0;  // bytes
    bool uploaded_ = false;
    SDL_GPUBuffer* palette_ = nullptr;  // the model shaders' joint palette: one identity matrix (nothing is skinned)
    bool paletteReady_ = false;
    LightGridBuffer lightFallback_;
    SDL_GPUGraphicsPipeline* pipe_ = nullptr;       // opaque
    SDL_GPUGraphicsPipeline* blendPipe_ = nullptr;  // fading in / out
    SDL_GPUGraphicsPipeline* depthPipe_ = nullptr;  // sun shadow map casters
    SDL_GPUGraphicsPipeline* viewDepthPipe_ = nullptr;  // the same without the depth bias
    SDL_GPUTextureFormat colorFmt_ = SDL_GPU_TEXTUREFORMAT_INVALID, depthFmt_ = SDL_GPU_TEXTUREFORMAT_INVALID,
                         depthPipeFmt_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUSampleCount samples_ = SDL_GPU_SAMPLECOUNT_1;
    bool failed_ = false, depthFailed_ = false;
};

}  // namespace d2k::render3d
