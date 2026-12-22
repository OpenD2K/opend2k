#pragma once
// SDL_gpu plumbing shared by the app and the 3D mode (docs/3d-mode.md "SDL_gpu + SDL_Renderer").
//
// The whole app draws through ONE SDL_Renderer. When possible that is SDL 3.4's GPU renderer
// (SDL_CreateGPURenderer): it renders the 2D UI with SDL_gpu, so the 3D mode can use the same
// SDL_GPUDevice, sample every SDL_Texture the 2D code already made (sprites, tiles, the soft
// shroud mask) through SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, and hand its frame back as an
// SDL_Texture wrapping its own SDL_GPUTexture. Original / Enhanced draw exactly as with SDL's
// default (Metal) renderer. Without the GPU renderer (SDL_RENDER_DRIVER set, D2K_RENDERER=sdl,
// or creation failed) the app uses SDL's default renderer and the 3D mode falls back to Enhanced.

#include "render3d/model_texture.hpp"

#include <SDL3/SDL.h>

#include <string>

namespace d2k::render3d {

// SDL_CreateWindowAndRenderer replacement: the GPU renderer if available, else the default.
bool createWindowAndRenderer(const char* title, int w, int h, SDL_WindowFlags flags, SDL_Window** window,
                             SDL_Renderer** renderer);

// The SDL_GPUDevice of a GPU renderer (nullptr for other renderers).
SDL_GPUDevice* gpuDeviceOf(SDL_Renderer* r);
// The SDL_GPUTexture behind a GPU renderer's texture (nullptr otherwise).
SDL_GPUTexture* gpuTextureOf(SDL_Texture* t);
// The GPU renderer records texture uploads into its own command buffer and submits it only at
// SDL_RenderPresent. Work submitted by the 3D mode in between runs BEFORE those uploads, so a
// texture created this frame would be sampled empty. This forces the renderer to submit now
// (via a 1x1 SDL_RenderReadPixels, which submits and waits): call it only when new textures
// were created since the last call (first frames, new sprite frames, a rebuilt atlas).
void submitRendererWork(SDL_Renderer* r);

// Pictures for the SDL_Renderer sent to the GPU in a command buffer of our own, all of one batch together: the 3D frame can
// sample them at once, where a texture of SDL's own only arrives with the renderer's next submission (submitRendererWork
// waits for the whole GPU). They can also be block-compressed. The pixels must stay until send().
class PictureBatch {
public:
    explicit PictureBatch(SDL_Renderer* r) : r_(r), dev_(gpuDeviceOf(r)) {}
    ~PictureBatch() { send(); }
    PictureBatch(const PictureBatch&) = delete;
    PictureBatch& operator=(const PictureBatch&) = delete;
    bool available() const { return dev_ != nullptr; }
    SDL_Texture* add(const void* data, int w, int h, TexFormat format);  // nullptr = failed (SDL_GetError)
    bool send();

private:
    struct Item { SDL_GPUTexture* tex; const void* data; Uint32 bytes; int w, h; };
    SDL_Renderer* r_;
    SDL_GPUDevice* dev_;
    std::vector<Item> items_;
};
// Is it one of those? And the way to free any texture, theirs included.
bool isBatchPicture(SDL_Texture* t);
void destroyPicture(SDL_Texture* t);

// Optional SDL_gpu device features. SDL's GPU renderer turns them off unless asked, and with them
// off a pipeline must clip depth and a sampler must not be anisotropic (SDL_RENDER_GPU_DEBUG=1
// asserts; Vulkan / D3D12 get an invalid pipeline or sampler). createWindowAndRenderer asks for
// both and falls back without them; the 3D code reads what the device got:
//   depth clamp: depth-clamped pipelines (as before) when available, else depth clip;
//   anisotropy: anisotropic samplers only when available.
bool gpuDepthClamp();
bool gpuAnisotropy();
// HDR (a half-float 3D scene, extended-range output): not on Direct3D 12 with SDL 3.4.20 - a pipeline for
// the half-float scene fails to create (black battlefield) and the extended swapchain crashes; Vulkan /
// Metal keep it. D2K_D3D12_HDR=1 retests it.
bool gpuHdrOk();
// Custom fragment shaders of SDL's GPU renderer (SDL_GPURenderState; render/hdr.*): not on Direct3D 12 with
// SDL 3.4.20 - their pipeline fails to create (gpu.cpp). D2K_D3D12_RENDERSTATE=1 retests it.
bool gpuRenderStateOk();
// The model texture formats the device samples (render3d/model_texture.hpp): BC1 + BC3 + BC5 as sampled
// 2D textures (desktop GPUs, Apple silicon Macs; not most phones / tablets). D2K_TEX_BC=0 turns it off
// (tests the RGBA8 fallback). nullptr = none.
TexCaps modelTextureCaps(SDL_GPUDevice* dev);
// Low-memory devices (the A10X Apple TV / A10 iPads: ~2-3 GB, no BC formats, model textures as RGBA8): the largest
// model texture size kept when the device has no BC formats (0 = no limit, the default). With the full textures the
// OpenD2K art pack took ~850 MB and the OS then killed the GPU shader compiler service (docs/tvos.md "3D on the A10X").
// D2K_TEX_MAX=N overrides it (any device, also with BC).
void setModelTextureLimit(int maxDim);
// enable_depth_clip for a 3D pipeline's rasterizer state.
inline bool gpuDepthClip() { return !gpuDepthClamp(); }

// GPU failures (issue #3: Linux, Mesa on Intel). SDL 3.4.20 does not recover from a failed submission: with the
// device lost every later frame's command buffer fails too, its resources are never recycled, the screen keeps
// the last picture (a dead menu with the music playing) and SDL's Vulkan backend finally crashes on a NULL
// uniform buffer once memory runs out. The 3D code submits through these, which log the first failures with
// SDL_GetError and count them:
//   gpuAcquire / gpuSubmit / gpuSubmitWithFence: SDL_AcquireGPUCommandBuffer / SDL_SubmitGPUCommandBuffer[AndAcquireFence]
//     plus the bookkeeping (`what` names the work in the log);
//   gpuFailures(): failed submissions so far (Session drops Graphics: 3D for the game when it grows);
//   gpuDeviceLost(): the device is gone (an error naming VK_ERROR_DEVICE_LOST / DXGI_ERROR_DEVICE_REMOVED, also
//     the GPU renderer's own "Failed to acquire swapchain texture" errors, seen through the SDL log hook that
//     createWindowAndRenderer installs). Nothing draws any more: the App says so and closes.
// D2K_GPU_FAIL=submit:N / lost:N / sdllost:N (tests): the N-th checked submission fails / reports a lost device /
// logs the GPU renderer's device-lost error line (the log hook's path).
// SDL_CreateGPUGraphicsPipeline that logs a failure with the pipeline's name and SDL_GetError (every 3D pipeline is
// made through it; callers skip the draws of a pipeline that is nullptr - binding one and drawing crashes SDL).
SDL_GPUGraphicsPipeline* createPipeline(SDL_GPUDevice* dev, const SDL_GPUGraphicsPipelineCreateInfo& info, const char* name);
SDL_GPUCommandBuffer* gpuAcquire(SDL_GPUDevice* dev, const char* what);
bool gpuSubmit(SDL_GPUCommandBuffer* cmd, const char* what);
SDL_GPUFence* gpuSubmitWithFence(SDL_GPUCommandBuffer* cmd, const char* what);
// Measuring (docs/performance.md; the CPU waits for the GPU, so never use the frame times of such a run).
// D2K_GPU_TIMING=1: the 3D frame's GPU time ("gpu:3D") and the 2D drawing's ("gpu:2D", platform/app.cpp presentFrame).
// D2K_GPU_TIMING=2: also the 3D frame's parts. SDL_gpu has no timestamps, so gpuTimingMark() submits what was recorded,
// waits for it, adds the time to the frame log as "gpu:<part>" and goes on in a new command buffer. Below 2 it does nothing.
// False: there is no command buffer any more (the device was lost).
int gpuTimingLevel();
bool gpuTimingMark(SDL_GPUDevice* dev, SDL_GPUCommandBuffer*& cmd, const char* part);
// AMD test build 3: the 3D command buffer is submitted with a fence and waited on before SDL's renderer composites the
// 3D image (Settings::gpuSync3d auto | off | fence, D2K_3D_SYNC wins; auto = fence on Windows + AMD + Direct3D 12).
// gpuResolveSync3d is called once the device exists and logs the mode; gpuSync3dFence() says which one runs.
void gpuResolveSync3d(const std::string& setting, SDL_GPUDevice* dev);
bool gpuSync3dFence();
// AMD test build 4: Settings::msaaAmdD3d12 auto | on | off (D2K_MSAA_AMD_D3D12 wins): off = the 3D mode uses 1x MSAA on
// Windows + AMD + Direct3D 12 (auto = on = unchanged). Logs the decision; gpuForceMsaa1() says if it applies.
void gpuResolveMsaaAmdD3d12(const std::string& setting, SDL_GPUDevice* dev);
bool gpuForceMsaa1();
// Diagnostics (opend2k.log): the name of the last GPU call the 3D code / the app made (a hang report says where
// it stood: platform/watchdog.cpp), the GPU the renderer got, and whether it is an AMD one (the AMD
// compatibility defaults: docs/3d-mode.md "AMD"). D2K_FORCE_AMD=1 / 0 overrides the detection (tests).
void gpuBreadcrumb(const char* what);
const char* gpuLastCall();
bool gpuIsAmd();
const std::string& gpuDescription();
// A failure found elsewhere (logged with SDL_GetError(), counted, device-lost text detected).
void gpuNoteFailure(const char* what);
int gpuFailures();
bool gpuDeviceLost();
// Limit menu previews and the Enhanced terrain workload on Android. Desktop tests
// exercise the same paths with D2K_TEST_ANDROID_GPU=1.
bool gpuAndroidLimits();
// The first failure's log line ("3D frame: vkQueueSubmit VK_ERROR_DEVICE_LOST"), empty without one.
std::string gpuFailureText();

}  // namespace d2k::render3d
