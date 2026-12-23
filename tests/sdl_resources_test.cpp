// Linux FD regression for the pinned SDL. PNG checks need no display; --vulkan
// additionally exercises a long texture-loading frame on a real Vulkan renderer.
#include <SDL3/SDL.h>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

static int descriptors() {
    DIR* dir = opendir("/proc/self/fd");
    if (!dir) return -1;
    int count = 0;
    while (auto* entry = readdir(dir))
        if (entry->d_name[0] != '.') ++count;
    closedir(dir);
    return count; // includes this function's temporary directory FD in every sample
}

static bool pngTest() {
    char path[] = "/tmp/d2k-sdl-png-XXXXXX";
    const int fd = mkstemp(path);
    if (fd < 0) return false;
    close(fd);
    auto* surface = SDL_CreateSurface(2, 2, SDL_PIXELFORMAT_RGBA32);
    if (!surface) { unlink(path); return false; }
    SDL_FillSurfaceRect(surface, nullptr, 0xff123456);
    const bool saved = SDL_SavePNG(surface, path);
    SDL_DestroySurface(surface);
    if (!saved) { unlink(path); return false; }
    const std::string bad = std::string(path) + ".bad", missing = std::string(path) + ".missing";
    { std::ofstream out(bad); out << "not a PNG"; }
    const int before = descriptors();
    std::atomic<bool> ok{true};
    std::vector<std::thread> workers;
    // Three prefetch workers plus the render thread's synchronous preparation.
    for (int n = 0; n < 4; ++n) workers.emplace_back([&] {
        for (int i = 0; i < 256; ++i) {
            auto* s = SDL_LoadPNG(path);
            if (!s || s->w != 2 || s->h != 2) ok = false;
            SDL_DestroySurface(s);
            for (const auto& file : {bad, missing}) {
                s = SDL_LoadPNG(file.c_str());
                if (s) ok = false;
                SDL_DestroySurface(s);
            }
        }
    });
    for (auto& worker : workers) worker.join();
    const int after = descriptors();
    unlink(path);
    unlink(bad.c_str());
    std::printf("PNG success / invalid / missing, four threads: FD %d -> %d\n", before, after);
    return ok && before >= 0 && before == after;
}

static bool vulkanTest() {
    if (!SDL_Init(SDL_INIT_VIDEO)) return false;
    auto* window = SDL_CreateWindow("SDL resource regression", 64, 64, SDL_WINDOW_HIDDEN);
    auto* device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan");
    auto* renderer = window && device ? SDL_CreateGPURenderer(device, window) : nullptr;
    if (!renderer) {
        std::fprintf(stderr, "Vulkan renderer: %s\n", SDL_GetError());
        if (device) SDL_DestroyGPUDevice(device);
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
        return false;
    }
    // Caller-owned fences must survive automatic recycling of their command buffer.
    auto* cmd = SDL_AcquireGPUCommandBuffer(device);
    auto* fence = cmd ? SDL_SubmitGPUCommandBufferAndAcquireFence(cmd) : nullptr;
    const int before = descriptors();
    bool ok = fence && before >= 0;
    std::array<Uint32, 16 * 16> pixels;
    pixels.fill(0xff563412);
    std::vector<SDL_Texture*> textures;
    const Uint64 start = SDL_GetTicksNS();
    int peak = before;
    for (int i = 0; ok && i < 4096; ++i) {
        auto* t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, 16, 16);
        if (!t) { ok = false; break; }
        textures.push_back(t);
        ok = SDL_UpdateTexture(t, nullptr, pixels.data(), 16 * 4);
        if (i % 64 == 63) {
            // Let even a slow GPU finish, but do NOT present, wait for fences, or
            // read pixels here: those explicitly trigger SDL's normal recycling.
            SDL_Delay(1);
            const int count = descriptors();
            if (count > peak) peak = count;
            // Fail before exhausting ordinary Linux limits on the broken SDL.
            if (count < 0 || count - before > 256) ok = false;
        }
    }
    std::printf("Vulkan: %zu textures without present, FD %d -> %d (peak %d), %.1f ms\n",
                textures.size(), before, descriptors(), peak, double(SDL_GetTicksNS() - start) / 1e6);
    if (ok) {
        ok = SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) && SDL_RenderClear(renderer) &&
             SDL_RenderTexture(renderer, textures.back(), nullptr, nullptr);
        auto* readback = ok ? SDL_RenderReadPixels(renderer, nullptr) : nullptr;
        Uint8 r = 0, g = 0, b = 0, a = 0;
        ok = readback && SDL_ReadSurfacePixel(readback, 0, 0, &r, &g, &b, &a) &&
             r == 0x12 && g == 0x34 && b == 0x56 && a == 255;
        SDL_DestroySurface(readback);
    }
    if (fence) {
        ok = SDL_WaitForGPUFences(device, true, &fence, 1) && ok;
        SDL_ReleaseGPUFence(device, fence);
    }
    for (auto* texture : textures) SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyGPUDevice(device);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return ok;
}

int main(int argc, char** argv) {
    bool ok = pngTest();
    if (argc > 1 && std::strcmp(argv[1], "--vulkan") == 0) ok = vulkanTest() && ok;
    if (!ok) std::fprintf(stderr, "SDL resource regression failed: %s\n", SDL_GetError());
    return ok ? 0 : 1;
}
