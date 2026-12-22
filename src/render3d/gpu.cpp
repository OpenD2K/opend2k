#include "render3d/gpu.hpp"

#include "render/frame_probe.hpp"
#include "render3d/shader_blobs.hpp"

#include <atomic>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace d2k::render3d {

namespace {

// GPU failures (gpu.hpp "GPU failures").
std::atomic<int> gFailures{0};
std::atomic<bool> gDeviceLost{false};
std::mutex gFailMutex;
std::string gFailText;
int gFailLogged = 0;  // (under gFailMutex) the first few failures are logged, not one per frame

bool namesLostDevice(const char* s) {
    return s && (std::strstr(s, "DEVICE_LOST") || std::strstr(s, "DEVICE_REMOVED") || std::strstr(s, "DEVICE_RESET") ||
                 std::strstr(s, "DEVICE_HUNG"));
}

void noteFailure(const char* what, const char* err, bool lost, bool log = true) {
    gFailures.fetch_add(1);
    if (lost) gDeviceLost.store(true);
    std::lock_guard lock(gFailMutex);
    const std::string line = std::string(what) + ": " + (err && *err ? err : "unknown error");
    if (gFailText.empty()) gFailText = line;
    if (log && gFailLogged < 5) {
        ++gFailLogged;
        SDL_LogError(SDL_LOG_CATEGORY_GPU, "GPU failure: %s%s", line.c_str(), lost ? " (device lost)" : "");
    }
}

// D2K_GPU_FAIL=submit:N / lost:N: the N-th checked 3D submission fails (tests of the fallback paths).
bool injectedFailure(bool& lost) {
    static const char* e = std::getenv("D2K_GPU_FAIL");
    if (!e || !*e) return false;
    static std::atomic<int> n{0};
    const char* colon = std::strchr(e, ':');
    const int at = colon ? std::atoi(colon + 1) : 1;
    if (n.fetch_add(1) + 1 != at) return false;
    if (std::strncmp(e, "sdllost", 7) == 0) {  // the GPU renderer's own error line (through the log hook)
        SDL_LogError(SDL_LOG_CATEGORY_RENDER, "Failed to acquire swapchain texture: vkWaitForFences VK_ERROR_DEVICE_LOST (D2K_GPU_FAIL)");
        return false;
    }
    lost = std::strncmp(e, "lost", 4) == 0;
    return true;
}

// SDL's own GPU errors (the GPU renderer logs a failed swapchain acquisition with SDL_GetError's text, e.g.
// "vkWaitForFences VK_ERROR_DEVICE_LOST"): the device-lost ones mark the device lost. Chains the previous output.
SDL_LogOutputFunction gPrevLogFn = nullptr;
void* gPrevLogData = nullptr;
void gpuLogHook(void* userdata, int category, SDL_LogPriority priority, const char* message) {
    (void)userdata;
    if (gPrevLogFn) gPrevLogFn(gPrevLogData, category, priority, message);
    if (priority >= SDL_LOG_PRIORITY_ERROR && !gDeviceLost.load() && namesLostDevice(message) &&
        !std::strstr(message, "GPU failure:"))  // (ours, already counted)
        noteFailure("SDL", message, true, false);  // (no log line from inside the log hook: the message is the log)
}

void installGpuLogHook() {
    static bool done = false;
    if (done) return;
    done = true;
    SDL_GetLogOutputFunction(&gPrevLogFn, &gPrevLogData);
    SDL_SetLogOutputFunction(gpuLogHook, nullptr);
}

std::atomic<const char*> gLastCall{"none yet"};
bool gAmd = false;
std::string gDescription;

// Case-insensitive "contains" for the vendor check.
bool containsNoCase(const char* hay, const char* needle) {
    if (!hay) return false;
    const std::size_t n = std::strlen(needle);
    for (; *hay; ++hay) {
        std::size_t i = 0;
        while (i < n && hay[i] && std::tolower(static_cast<unsigned char>(hay[i])) == std::tolower(static_cast<unsigned char>(needle[i]))) ++i;
        if (i == n) return true;
    }
    return false;
}

// The GPU / driver as SDL reports it (opend2k.log: the first thing a graphics report needs) and what the formats
// our passes use do on it (a missing one is the usual cause of a pass that draws nothing on one vendor).
void describeDevice(SDL_GPUDevice* dev, SDL_Window* window) {
    const SDL_PropertiesID p = SDL_GetGPUDeviceProperties(dev);
    const char* name = SDL_GetStringProperty(p, SDL_PROP_GPU_DEVICE_NAME_STRING, "?");
    const char* drvName = SDL_GetStringProperty(p, SDL_PROP_GPU_DEVICE_DRIVER_NAME_STRING, "?");
    const char* drvVer = SDL_GetStringProperty(p, SDL_PROP_GPU_DEVICE_DRIVER_VERSION_STRING, "?");
    const char* drvInfo = SDL_GetStringProperty(p, SDL_PROP_GPU_DEVICE_DRIVER_INFO_STRING, "");
    gAmd = containsNoCase(name, "AMD") || containsNoCase(name, "Radeon") || containsNoCase(name, "ATI ") ||
           containsNoCase(drvName, "AMD") || containsNoCase(drvName, "Radeon");
    if (const char* f = std::getenv("D2K_FORCE_AMD"); f && *f) gAmd = f[0] == '1';  // (tests of the AMD paths on other GPUs)
    gDescription = std::string(name) + ", driver " + drvName + " " + drvVer + (*drvInfo ? std::string(" (") + drvInfo + ")" : "");
    SDL_Log("GPU: %s%s", gDescription.c_str(), gAmd ? " [AMD: compatibility defaults on]" : "");
    auto fmt = [&](SDL_GPUTextureFormat f, SDL_GPUTextureUsageFlags u) { return SDL_GPUTextureSupportsFormat(dev, f, SDL_GPU_TEXTURETYPE_2D, u) ? 1 : 0; };
    const SDL_GPUTextureUsageFlags ds = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    const SDL_GPUTextureUsageFlags ct = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    SDL_Log("GPU formats: depth D32S8 %d D24S8 %d D32 %d D16 %d; shadow D32 sampled %d; colour RGBA8 %d RGBA16F %d; MSAA4 on RGBA8 %d / D32S8 %d / D24S8 %d; "
            "BC1 %d BC3 %d BC5 %d",
            fmt(SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT, ds), fmt(SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT, ds), fmt(SDL_GPU_TEXTUREFORMAT_D32_FLOAT, ds),
            fmt(SDL_GPU_TEXTUREFORMAT_D16_UNORM, ds), fmt(SDL_GPU_TEXTUREFORMAT_D32_FLOAT, ds | SDL_GPU_TEXTUREUSAGE_SAMPLER),
            fmt(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, ct), fmt(SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, ct),
            SDL_GPUTextureSupportsSampleCount(dev, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_SAMPLECOUNT_4) ? 1 : 0,
            SDL_GPUTextureSupportsSampleCount(dev, SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT, SDL_GPU_SAMPLECOUNT_4) ? 1 : 0,
            SDL_GPUTextureSupportsSampleCount(dev, SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT, SDL_GPU_SAMPLECOUNT_4) ? 1 : 0,
            fmt(SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER), fmt(SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER),
            fmt(SDL_GPU_TEXTUREFORMAT_BC5_RG_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER));
    if (window)
        SDL_Log("GPU swapchain: composition SDR %d, HDR extended linear %d; present modes: vsync %d, immediate %d, mailbox %d",
                SDL_WindowSupportsGPUSwapchainComposition(dev, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR) ? 1 : 0,
                SDL_WindowSupportsGPUSwapchainComposition(dev, window, SDL_GPU_SWAPCHAINCOMPOSITION_HDR_EXTENDED_LINEAR) ? 1 : 0,
                SDL_WindowSupportsGPUPresentMode(dev, window, SDL_GPU_PRESENTMODE_VSYNC) ? 1 : 0,
                SDL_WindowSupportsGPUPresentMode(dev, window, SDL_GPU_PRESENTMODE_IMMEDIATE) ? 1 : 0,
                SDL_WindowSupportsGPUPresentMode(dev, window, SDL_GPU_PRESENTMODE_MAILBOX) ? 1 : 0);
}

bool gDepthClamp = false;
bool gAnisotropy = false;
bool gHdrOk = true;
bool gRenderStateOk = true;

// SDL_CreateGPURenderer with options. `ourFormats`: ask only for a GPU device that accepts the
// shader formats this build carries for the 3D mode (render3d/shader_blobs.*). On Windows without
// DXIL (no dxc at build time) that skips Direct3D 12 and picks Vulkan; on macOS it is Metal as
// before. SDL_GPU_DRIVER (environment / hint) still overrides the driver. `features`: also ask for
// depth clamping + anisotropic filtering (gpuDepthClamp / gpuAnisotropy); a Vulkan device without
// them fails, so the caller retries without. `driver`: a preferred SDL_gpu backend ("vulkan"), nullptr = SDL's
// own choice; SDL_GPU_DRIVER (hint / environment) still wins (SDL_GPUSelectBackend reads the hint first).
SDL_Renderer* createGpuRenderer(SDL_Window* window, bool ourFormats, bool features, const char* driver = nullptr) {
    const SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_RENDERER_CREATE_WINDOW_POINTER, window);
    SDL_SetStringProperty(p, SDL_PROP_RENDERER_CREATE_NAME_STRING, "gpu");
    if (driver) SDL_SetStringProperty(p, SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING, driver);
    if (ourFormats) {
        const SDL_GPUShaderFormat f = builtShaderFormats();
        SDL_SetBooleanProperty(p, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_SPIRV_BOOLEAN, (f & SDL_GPU_SHADERFORMAT_SPIRV) != 0);
        SDL_SetBooleanProperty(p, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_DXIL_BOOLEAN, (f & SDL_GPU_SHADERFORMAT_DXIL) != 0);
        SDL_SetBooleanProperty(p, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_MSL_BOOLEAN, (f & SDL_GPU_SHADERFORMAT_MSL) != 0);
    }
    // D2K_GPU_FEATURES=clamp / aniso: only that one (diagnosing a driver that breaks with the other).
    const char* only = std::getenv("D2K_GPU_FEATURES");
    const bool clamp = features && !(only && std::strcmp(only, "aniso") == 0);
    const bool aniso = features && !(only && std::strcmp(only, "clamp") == 0);
    SDL_SetBooleanProperty(p, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_DEPTH_CLAMPING_BOOLEAN, clamp);
    SDL_SetBooleanProperty(p, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_ANISOTROPY_BOOLEAN, aniso);
    SDL_Renderer* r = SDL_CreateRendererWithProperties(p);
    SDL_DestroyProperties(p);
    if (r) {
        gDepthClamp = clamp;
        gAnisotropy = aniso;
    }
    return r;
}

}  // namespace

bool createWindowAndRenderer(const char* title, int w, int h, SDL_WindowFlags flags, SDL_Window** window,
                             SDL_Renderer** renderer) {
    *window = nullptr;
    // D2K_DISPLAY=N (measurements): the window on display N (0 = the first SDL lists) instead of the main one.
    if (const char* d = std::getenv("D2K_DISPLAY"); d && *d) {
        int n = 0;
        SDL_DisplayID* ids = SDL_GetDisplays(&n);
        const int i = std::atoi(d);
        if (ids && i >= 0 && i < n) {
            const SDL_PropertiesID p = SDL_CreateProperties();
            SDL_SetStringProperty(p, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title);
            SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_X_NUMBER, SDL_WINDOWPOS_CENTERED_DISPLAY(ids[i]));
            SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_Y_NUMBER, SDL_WINDOWPOS_CENTERED_DISPLAY(ids[i]));
            SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, w);
            SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, h);
            SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, Sint64(flags));
            *window = SDL_CreateWindowWithProperties(p);
            SDL_DestroyProperties(p);
        }
        SDL_free(ids);
    }
    if (!*window) *window = SDL_CreateWindow(title, w, h, flags);
    if (!*window) return false;
    *renderer = nullptr;
    const char* pref = std::getenv("D2K_RENDERER");
    const bool wantGpu = !(pref && std::strcmp(pref, "sdl") == 0) && !SDL_GetHint(SDL_HINT_RENDER_DRIVER);
    if (wantGpu) {
        // D2K_GPU_FEATURES=0: skip the optional features (tests the fallback path); =clamp / =aniso: only that one.
        const char* feat = std::getenv("D2K_GPU_FEATURES");
        const bool features = !(feat && std::strcmp(feat, "0") == 0);
        auto create = [&](const char* driver) {
            SDL_Renderer* r = nullptr;
            if (features) r = createGpuRenderer(*window, true, true, driver);
            if (!r) {
                if (features) SDL_Log("GPU renderer with depth clamp + anisotropy unavailable (%s): trying without", SDL_GetError());
                r = createGpuRenderer(*window, true, false, driver);
            }
            return r;
        };
#ifdef _WIN32
        // Windows Auto: Vulkan first, Direct3D 12 only when no Vulkan device can be made. (0.0.4 had Direct3D 12
        // first for a player's "black / checkered terrain" - that was the 3D Classic tile layer bug, fixed in the
        // shader - and Direct3D 12 stalls after texture uploads in SDL 3.4: 20+ ms hitches while scrolling, and it
        // has no custom renderer shaders, below.) SDL_GPU_DRIVER / Options > Graphics API / safe mode override.
        if (const char* hint = SDL_GetHint(SDL_HINT_GPU_DRIVER); !hint) {
            *renderer = create("vulkan");
            if (*renderer) {
                SDL_Log("GPU driver: vulkan (Graphics API Auto: Vulkan first)");
            } else {
                SDL_Log("Vulkan GPU renderer unavailable (%s): trying Direct3D 12", SDL_GetError());
                *renderer = create("direct3d12");
                if (*renderer) SDL_Log("GPU driver: direct3d12 (Graphics API Auto: Vulkan unavailable)");
            }
        } else {
            *renderer = create(nullptr);
            if (*renderer) SDL_Log("GPU driver: %s (asked for: %s)", hint, hint);
        }
        if (!*renderer)
#endif
        *renderer = create(nullptr);
        if (!*renderer) {
            // No device for our 3D shaders (e.g. no Vulkan driver on a Windows build without DXIL):
            // any GPU device still runs Original / Enhanced through the GPU renderer.
            SDL_Log("GPU renderer for the 3D shaders unavailable (%s): trying any GPU device", SDL_GetError());
            *renderer = createGpuRenderer(*window, false, false);
        }
        if (!*renderer) SDL_Log("GPU renderer unavailable (%s): using the default renderer (no 3D mode)", SDL_GetError());
    }
    if (!*renderer) *renderer = SDL_CreateRenderer(*window, nullptr);
    if (!*renderer) {
        SDL_DestroyWindow(*window);
        *window = nullptr;
        return false;
    }
    if (SDL_GPUDevice* dev = gpuDeviceOf(*renderer)) {
        installGpuLogHook();
        describeDevice(dev, *window);
        // Direct3D 12 (SDL 3.4.20): anisotropic samplers in the 3D mode break the device - every later
        // texture / buffer creation fails (DXGI_ERROR_INVALID_CALL) and the game crashes; depth clamping is
        // fine. Vulkan (the Windows default) keeps anisotropy. D2K_D3D12_ANISO=1 tries it anyway.
        const char* a = std::getenv("D2K_D3D12_ANISO");
        const bool d3d12 = std::strcmp(SDL_GetGPUDeviceDriver(dev), "direct3d12") == 0;
        if (gAnisotropy && d3d12 && !(a && a[0] == '1')) gAnisotropy = false;
        const char* h = std::getenv("D2K_D3D12_HDR");
        gHdrOk = !d3d12 || (h && h[0] == '1');
        if (!gHdrOk) SDL_Log("Direct3D 12: HDR (half-float 3D scene, extended-range output) off - 8-bit / SDR");
        // Direct3D 12 (SDL 3.4.20): the pipeline for our custom fragment shader of SDL's GPU renderer
        // (SDL_GPURenderState: render/hdr.* tone map / grade / display adjustments) fails to create
        // (CreateGraphicsPipelineState E_INVALIDARG, every frame), so whatever it draws is lost: a dark
        // Reimagined battlefield (Realistic grade), a black screen with a brightness / contrast / gamma /
        // saturation adjustment. Its signature, root signature and signing match SDL's own shaders; the cause
        // is not known. Off there - the callers draw without it. D2K_D3D12_RENDERSTATE=1 retests it.
        const char* rs = std::getenv("D2K_D3D12_RENDERSTATE");
        gRenderStateOk = !d3d12 || (rs && rs[0] == '1');
        if (!gRenderStateOk) SDL_Log("Direct3D 12: custom renderer shaders off (no Realistic grade, no display adjustments)");
        SDL_Log("Renderer: SDL GPU renderer on %s (depth clamp %s, anisotropy %s)", SDL_GetGPUDeviceDriver(dev),
                gDepthClamp ? "on" : "off", gAnisotropy ? "on" : "off");
    }
    else
        SDL_Log("Renderer: %s", SDL_GetRendererName(*renderer));
    return true;
}

SDL_GPUGraphicsPipeline* createPipeline(SDL_GPUDevice* dev, const SDL_GPUGraphicsPipelineCreateInfo& info, const char* name) {
    if (!dev) return nullptr;
    // Lite MSL variants (render3d/shader_blobs.hpp): once on, a pipeline whose shaders have a lite form is built from
    // those; a full pipeline that fails on Metal turns them on and is tried again with them.
    auto withLite = [&](SDL_GPUGraphicsPipeline*& out) {
        SDL_GPUShader* v = liteTwin(dev, info.vertex_shader);
        SDL_GPUShader* f = liteTwin(dev, info.fragment_shader);
        if (!v && !f) return false;
        SDL_GPUGraphicsPipelineCreateInfo li = info;
        if (v) li.vertex_shader = v;
        if (f) li.fragment_shader = f;
        out = SDL_CreateGPUGraphicsPipeline(dev, &li);
        if (v) SDL_ReleaseGPUShader(dev, v);
        if (f) SDL_ReleaseGPUShader(dev, f);
        return true;
    };
    SDL_GPUGraphicsPipeline* p = nullptr;
    if (!(mslLite() && withLite(p)) || !p) p = SDL_CreateGPUGraphicsPipeline(dev, &info);
    if (!p) {
        SDL_LogError(SDL_LOG_CATEGORY_GPU, "3D: pipeline '%s' failed to create on %s: %s", name, SDL_GetGPUDeviceDriver(dev), SDL_GetError());
        if (std::strcmp(SDL_GetGPUDeviceDriver(dev), "metal") == 0 && enableMslLite(name) && withLite(p))
            SDL_Log("3D: pipeline '%s' with the lite shaders: %s", name, p ? "ok" : SDL_GetError());
    }
    return p;
}

SDL_GPUCommandBuffer* gpuAcquire(SDL_GPUDevice* dev, const char* what) {
    if (!dev || gpuDeviceLost()) return nullptr;
    gLastCall.store(what, std::memory_order_relaxed);
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(dev);
    if (!cmd) gpuNoteFailure(what);
    return cmd;
}

bool gpuSubmit(SDL_GPUCommandBuffer* cmd, const char* what) {
    if (!cmd) return false;
    gLastCall.store(what, std::memory_order_relaxed);
    bool lost = false;
    if (injectedFailure(lost)) {
        SDL_CancelGPUCommandBuffer(cmd);
        noteFailure(what, lost ? "D2K_GPU_FAIL: simulated VK_ERROR_DEVICE_LOST" : "D2K_GPU_FAIL: simulated failure", lost);
        return false;
    }
    if (SDL_SubmitGPUCommandBuffer(cmd)) return true;
    gpuNoteFailure(what);
    return false;
}

SDL_GPUFence* gpuSubmitWithFence(SDL_GPUCommandBuffer* cmd, const char* what) {
    if (!cmd) return nullptr;
    gLastCall.store(what, std::memory_order_relaxed);
    bool lost = false;
    if (injectedFailure(lost)) {
        SDL_CancelGPUCommandBuffer(cmd);
        noteFailure(what, lost ? "D2K_GPU_FAIL: simulated VK_ERROR_DEVICE_LOST" : "D2K_GPU_FAIL: simulated failure", lost);
        return nullptr;
    }
    SDL_GPUFence* f = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!f) gpuNoteFailure(what);
    return f;
}

int gpuTimingLevel() {
    static const int level = [] {
        const char* e = std::getenv("D2K_GPU_TIMING");
        return e ? std::atoi(e) : 0;
    }();
    return level;
}

bool gpuTimingMark(SDL_GPUDevice* dev, SDL_GPUCommandBuffer*& cmd, const char* part) {
    if (gpuTimingLevel() < 2 || !cmd) return cmd != nullptr;
    const Uint64 t0 = SDL_GetTicksNS();
    if (SDL_GPUFence* fence = gpuSubmitWithFence(cmd, part)) {
        SDL_WaitForGPUFences(dev, true, &fence, 1);
        SDL_ReleaseGPUFence(dev, fence);
    }
    if (render::FrameProbe::get().on) render::FrameProbe::get().add(part, SDL_GetTicksNS() - t0);
    cmd = gpuAcquire(dev, part);
    return cmd != nullptr;
}

namespace {
bool gSync3dFence = false;
}
void gpuResolveSync3d(const std::string& setting, SDL_GPUDevice* dev) {
    std::string v = setting;
    if (const char* e = std::getenv("D2K_3D_SYNC"); e && *e) v = e;
    const bool d3d12 = dev && std::strcmp(SDL_GetGPUDeviceDriver(dev), "direct3d12") == 0;
    bool win = false;
#ifdef _WIN32
    win = true;
#endif
    if (v == "fence") gSync3dFence = dev != nullptr;
    else if (v == "off") gSync3dFence = false;
    else gSync3dFence = dev && win && gAmd && d3d12;  // auto
    SDL_Log("3D sync: %s (gpuSync3d=%s%s)", gSync3dFence ? "fence (submit, wait for the fence before the renderer composites)" : "off",
            v == "fence" || v == "off" ? v.c_str() : "auto", dev ? "" : ", no GPU device");
}
bool gpuSync3dFence() { return gSync3dFence; }

namespace {
bool gForceMsaa1 = false;
}
void gpuResolveMsaaAmdD3d12(const std::string& setting, SDL_GPUDevice* dev) {
    std::string v = setting;
    if (const char* e = std::getenv("D2K_MSAA_AMD_D3D12"); e && *e) v = e;
    const bool d3d12 = dev && std::strcmp(SDL_GetGPUDeviceDriver(dev), "direct3d12") == 0;
    bool win = false;
#ifdef _WIN32
    win = true;
#endif
    gForceMsaa1 = v == "off" && win && gAmd && d3d12;
    SDL_Log("3D MSAA: %s (msaaAmdD3d12=%s)", gForceMsaa1 ? "forced to 1x on Windows + AMD + Direct3D 12" : "as set in Options (not overridden)",
            v == "on" || v == "off" ? v.c_str() : "auto");
}
bool gpuForceMsaa1() { return gForceMsaa1; }

void gpuNoteFailure(const char* what) {
    const char* err = SDL_GetError();
    noteFailure(what, err, namesLostDevice(err));
}

int gpuFailures() { return gFailures.load(); }
bool gpuDeviceLost() { return gDeviceLost.load(); }

bool gpuAndroidLimits() {
#ifdef __ANDROID__
    return true;
#else
    static const bool test = [] {
        const char* e = std::getenv("D2K_TEST_ANDROID_GPU");
        return e && std::strcmp(e, "1") == 0;
    }();
    return test;
#endif
}

std::string gpuFailureText() {
    std::lock_guard lock(gFailMutex);
    return gFailText;
}

void gpuBreadcrumb(const char* what) { gLastCall.store(what, std::memory_order_relaxed); }
const char* gpuLastCall() { return gLastCall.load(std::memory_order_relaxed); }
bool gpuIsAmd() { return gAmd; }
const std::string& gpuDescription() { return gDescription; }

bool gpuDepthClamp() { return gDepthClamp; }
bool gpuAnisotropy() { return gAnisotropy; }
bool gpuHdrOk() { return gHdrOk; }
bool gpuRenderStateOk() { return gRenderStateOk; }

namespace {
int gTexLimit = 0;
}

void setModelTextureLimit(int maxDim) { gTexLimit = maxDim; }

TexCaps modelTextureCaps(SDL_GPUDevice* dev) {
    TexCaps c;
    if (!dev) return c;
    c.bc = !(std::getenv("D2K_TEX_BC") && std::getenv("D2K_TEX_BC")[0] == '0');
    for (SDL_GPUTextureFormat f : {SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM, SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM,
                                   SDL_GPU_TEXTUREFORMAT_BC5_RG_UNORM})
        c.bc = c.bc && SDL_GPUTextureSupportsFormat(dev, f, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    if (!c.bc) c.maxDim = gTexLimit;
    if (const char* e = std::getenv("D2K_TEX_MAX"); e && *e) c.maxDim = std::atoi(e);
    return c;
}

SDL_GPUDevice* gpuDeviceOf(SDL_Renderer* r) {
    if (!r) return nullptr;
    return static_cast<SDL_GPUDevice*>(SDL_GetPointerProperty(SDL_GetRendererProperties(r), SDL_PROP_RENDERER_GPU_DEVICE_POINTER, nullptr));
}

SDL_GPUTexture* gpuTextureOf(SDL_Texture* t) {
    if (!t) return nullptr;
    return static_cast<SDL_GPUTexture*>(SDL_GetPointerProperty(SDL_GetTextureProperties(t), SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr));
}

constexpr const char* kPictureDevice = "opend2k.picture.device";

SDL_Texture* PictureBatch::add(const void* data, int w, int h, TexFormat format) {
    if (!dev_ || !data || w <= 0 || h <= 0) return nullptr;
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = format == TexFormat::BC1   ? SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM
                : format == TexFormat::BC3 ? SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM
                                           : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = Uint32(w);
    ci.height = Uint32(h);
    ci.layer_count_or_depth = ci.num_levels = 1;
    SDL_GPUTexture* g = SDL_CreateGPUTexture(dev_, &ci);
    if (!g) return nullptr;
    const SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, g);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_ABGR8888);  // (what the shaders read)
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, SDL_TEXTUREACCESS_STATIC);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, w);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, h);
    SDL_Texture* t = SDL_CreateTextureWithProperties(r_, p);
    SDL_DestroyProperties(p);
    if (!t) {
        SDL_ReleaseGPUTexture(dev_, g);
        return nullptr;
    }
    SDL_SetPointerProperty(SDL_GetTextureProperties(t), kPictureDevice, dev_);
    const std::size_t blocks = std::size_t((w + 3) / 4) * std::size_t((h + 3) / 4);
    const std::size_t bytes = format == TexFormat::BC1 ? blocks * 8 : format == TexFormat::BC3 ? blocks * 16 : std::size_t(w) * std::size_t(h) * 4;
    items_.push_back({g, data, Uint32(bytes), w, h});
    return t;
}

bool PictureBatch::send() {
    if (items_.empty()) return true;
    const auto align = [](Uint32 x) { return (x + 511u) & ~511u; };  // (D3D12's placement alignment)
    Uint32 size = 0;
    for (const Item& i : items_) size = align(size) + i.bytes;
    SDL_GPUTransferBufferCreateInfo ti{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size, 0};
    SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(dev_, &ti);
    SDL_GPUCommandBuffer* cmd = tb ? gpuAcquire(dev_, "Pictures") : nullptr;
    auto* p = cmd ? static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(dev_, tb, false)) : nullptr;
    bool ok = p != nullptr;
    if (p) {
        Uint32 off = 0;
        for (const Item& i : items_) off = align(off), std::memcpy(p + off, i.data, i.bytes), off += i.bytes;
        SDL_UnmapGPUTransferBuffer(dev_, tb);
        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
        off = 0;
        for (const Item& i : items_) {
            off = align(off);
            SDL_GPUTextureTransferInfo src{tb, off, 0, 0};
            SDL_GPUTextureRegion reg{};
            reg.texture = i.tex;
            reg.w = Uint32(i.w);
            reg.h = Uint32(i.h);
            reg.d = 1;
            SDL_UploadToGPUTexture(cp, &src, &reg, false);
            off += i.bytes;
        }
        SDL_EndGPUCopyPass(cp);
        ok = gpuSubmit(cmd, "Pictures");
    } else if (cmd) {
        SDL_CancelGPUCommandBuffer(cmd);
    }
    if (tb) SDL_ReleaseGPUTransferBuffer(dev_, tb);
    items_.clear();
    return ok;
}

bool isBatchPicture(SDL_Texture* t) {
    return t && SDL_GetPointerProperty(SDL_GetTextureProperties(t), kPictureDevice, nullptr);
}

void destroyPicture(SDL_Texture* t) {
    if (!t) return;
    auto* dev = static_cast<SDL_GPUDevice*>(SDL_GetPointerProperty(SDL_GetTextureProperties(t), kPictureDevice, nullptr));
    SDL_GPUTexture* g = dev ? gpuTextureOf(t) : nullptr;
    SDL_DestroyTexture(t);  // (draws the renderer has queued with it go first)
    if (g) SDL_ReleaseGPUTexture(dev, g);
}

void submitRendererWork(SDL_Renderer* r) {
    gpuBreadcrumb("submitRendererWork (SDL_RenderReadPixels: submit + wait)");
    const SDL_Rect one{0, 0, 1, 1};
    if (SDL_Surface* s = SDL_RenderReadPixels(r, &one)) SDL_DestroySurface(s);
}

}  // namespace d2k::render3d
