#pragma once
// The 3D mode's shaders in every format this build carries, picked per GPU device:
//   MSL    (Metal: macOS / iPadOS)  - render3d/shaders_msl.hpp + models_msl.hpp + terrain_v2_msl.hpp + terrain_v3_msl.hpp +
//                                     clutter_msl.hpp + ssao_msl.hpp + haze_msl.hpp,
//                                     compiled by SDL at run time;
//   SPIR-V (Vulkan: Windows / Linux) - render3d/shaders_spirv.inc, from shaders.hlsl by tools/compile_shaders.sh;
//   DXIL   (Direct3D 12: Windows)   - <build>/generated/shaders_dxil.inc, from shaders.hlsl by dxc at build
//                                     time (cmake/CompileShadersDXIL.cmake), only when D2K_HAVE_DXIL.
// Preference: MSL, then DXIL, then SPIR-V (a device offers the formats its backend accepts).

#include <SDL3/SDL.h>

namespace d2k::render3d {

enum class ShaderId {
    TerrainVs, TerrainFs, SpriteVs, SpriteFs, ModelVs, ModelShadowVs, ModelFs, ShadowFs,
    Terrain2Fs, RockVs, RockFs,  // designed terrain (render3d/terrain_v2.*)
    DepthFs,                     // sun shadow map depth pass
    Terrain3Fs,                  // faithful designed terrain (render3d/terrain_v3_msl.hpp)
    TonemapFs,                   // HDR tone map, a custom shader of SDL's GPU renderer (render/hdr.*)
    FxVs, FxFs,                  // cinematic particles (render3d/cinematic_fx.*)
    FxcVs, FxcFs,                // their half-resolution composite
    ModelPbrFs,                  // Reimagined models with PBR maps (render3d/model_pbr_msl.hpp)
    ClutterVs, ClutterFs,        // Reimagined ground clutter (render3d/clutter_msl.hpp, render3d/ground_clutter.*)
    SsaoFs, SsaoBlurFs,          // screen-space ambient occlusion (render3d/ssao_msl.hpp, render3d/ssao.*; with FxcVs)
    Haze2dFs, Haze3dFs,          // the Sandstorm shroud (render3d/haze_msl.hpp): 2D a custom shader of SDL's GPU renderer,
                                 // 3D full screen (with FxcVs; render3d/shroud_haze3d.*)
    Haze3dMapFs, Haze3dVolFs, Haze3dCompFs,  // its volumetric 3D form (Reimagined): dust map, half-res march, composite
    Haze3dResFs,                 // ... and the march's temporal resolve
    Haze3dPuffVs, Haze3dPuffFs, Haze3dPuffcFs,  // the sand smoke (Reimagined default): puffs, their OIT resolve
    Haze3dSmFs,                                 // ... and its time-eased mask
    Haze3dPfzFs,                                // ... and the resolve's depth per low-res texel
    GroundFs, GroundBakeFs, GroundPackFs,       // the ground lit from its cached tiles; baking and packing them (terrain_v3_msl.hpp)
    ModelSolidFs, ModelPbrSolidFs,              // ModelFs, ModelPbrFs that cannot discard pixels (models_msl.hpp MODEL_SOLID)
    SilhouetteFs,                               // own unit models seen through what hides them (models_msl.hpp)
    BloomDownFs,                                // the bloom's first reduction in one pass (render/bloom.*), SDL's GPU renderer
    SheetSmoothFs,                              // smooths the edges of the Enhanced units' tiles (render3d/model_atlas.*)
    BloomMixFs,                                 // ... and the picture with the glow added in one pass
    Haze2dSlowFs, Haze2dBodyFs, Haze2dFineFs    // Haze2dFs in three steps (render/shroud_haze.*); no MSL
};

// Formats compiled into this build (MSL | SPIRV, + DXIL when built with dxc).
SDL_GPUShaderFormat builtShaderFormats();

// True when `dev` accepts one of the built formats (otherwise Graphics: 3D falls back to Enhanced).
bool deviceHasShaders(SDL_GPUDevice* dev);

// Lite MSL variants (docs/tvos.md "3D on the A10X"): some MSL sources have a reduced form under `#ifdef D2K_LITE` for
// older Apple GPUs whose shader compiler rejects or crashes on the full one (the A10X: SIMD-group functions, the model
// pass). Off by default - every desktop / newer GPU builds exactly the full shaders. createPipeline (render3d/gpu.hpp)
// turns it on when a pipeline fails on Metal and retries with the lite twins; from then on new shaders are lite.
// D2K_MSL_LITE=1 turns it on from the start (to look at the lite look on a Mac).
bool mslLite();
// Turns it on (logs `why`); false when it was on already.
bool enableMslLite(const char* why);
// The lite twin of a shader made by createShader on an MSL device - only when its source has a D2K_LITE form and the
// shader is not lite already (nullptr otherwise). The caller releases it.
SDL_GPUShader* liteTwin(SDL_GPUDevice* dev, SDL_GPUShader* shader);

// The built-in MSL source holding entry point `entry` (e.g. "model_fs"), nullptr if none (render3d/gpu_probe.*).
const char* builtinMslFor(const char* entry);

// Creates the shader in the best format for `dev`; logs and returns nullptr on failure.
SDL_GPUShader* createShader(SDL_GPUDevice* dev, ShaderId id, Uint32 samplers, Uint32 uniforms, Uint32 storageBuffers = 0);

}  // namespace d2k::render3d
