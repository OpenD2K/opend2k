#include "platform/watchdog.hpp"

#include "render3d/gpu.hpp"

#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>

namespace d2k::platform::watchdog {
namespace {
std::atomic<long long> gBeatNs{0};
std::atomic<const char*> gPhase{"start"};
std::atomic<bool> gRun{false};
std::thread gThread;
std::mutex gInfoMutex;
std::string gInfo;

long long nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
}  // namespace

void beat() { gBeatNs.store(nowNs(), std::memory_order_relaxed); }
void phase(const char* what) { gPhase.store(what, std::memory_order_relaxed); }

void setInfo(const std::string& info) {
    std::lock_guard<std::mutex> l(gInfoMutex);
    gInfo = info;
}

void start() {
    if (gRun.exchange(true)) return;
    beat();
    gThread = std::thread([] {
        double nextLog = 4.0;  // seconds without a finished frame: 4, 8, 16, 32 ...
        while (gRun.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            const double idle = double(nowNs() - gBeatNs.load(std::memory_order_relaxed)) / 1e9;
            if (idle < 1.0) {
                nextLog = 4.0;
                continue;
            }
            if (idle >= nextLog) {
                std::string info;
                {
                    std::lock_guard<std::mutex> l(gInfoMutex);
                    info = gInfo;
                }
                SDL_Log("WATCHDOG: no frame finished for %.0f s - main thread phase: %s; last GPU call: %s%s; %s", idle,
                        gPhase.load(), render3d::gpuLastCall(), render3d::gpuDeviceLost() ? " (device lost)" : "", info.c_str());
                nextLog *= 2;
            }
        }
    });
}

void stop() {
    if (!gRun.exchange(false)) return;
    if (gThread.joinable()) gThread.join();
}

}  // namespace d2k::platform::watchdog
