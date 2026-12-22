// Terrain detail residency, without SDL or game data.
#include "render3d/terrain_cache.hpp"

#include <array>
#include <cstdio>

int main() {
    using namespace d2k::render3d;
    constexpr std::size_t mib = 1u << 20;
    // At 107 pixels per cell a 4x4 tile costs 1 MiB. The view and
    // prefetch ring exceed 32 MiB, but the visible 7x4 tiles fit.
    if (mobileDetailBudget(2400, 1080, 107, 128, 4) != 32 * mib) return 1;
    if (mobileDetailBudget(3200, 1440, 107, 128, 4) != 45 * mib) return 2;
    if (mobileDetailBudget(7680, 4320, 107, 128, 4) != 64 * mib) return 3;
    if (mobileDetailBudget(3200, 1440, 60, 64, 4) < 15 * 7 * mib / 4) return 4;

    std::array<DetailUse, 32> cache{};
    for (auto& t : cache) t.pin(1);
    // Scroll by one column. 24 visible tiles remain. The other
    // eight are still in the ring and four new ones need space.
    for (unsigned i = 0; i < cache.size(); ++i) {
        if (i < 24) cache[i].pin(2);
        else cache[i].prefetch(2);
    }
    int admitted = 0;
    for (auto& t : cache) {
        if (t.evictable(2, false)) return 5;  // no churn for another prefetch
        if (admitted < 4 && t.evictable(2, true)) {
            t.pin(2);
            ++admitted;
        }
    }
    if (admitted != 4) return 6;
    for (unsigned i = 0; i < cache.size(); ++i)
        if (cache[i].evictable(2, true) != (i >= 28)) return 7;
    // A queued job in the ring is pinned even when it is off screen.
    cache[30].pin(2);
    cache[30].prefetch(2);
    if (cache[30].evictable(2, true) || !cache[30].evictable(3, false)) return 8;
    // 4K output on Android: 10 x 7 tiles of 1 MiB do not fit into 64 MiB, so the whole view takes the next lower level.
    constexpr int ppc[] = {64, 96, 128, 192, 256};
    if (fitDetailLevel(2, ppc, 32, 3840, 2160, 107, 4, mobileDetailBudget(3840, 2160, 107, 128, 4)) != 1) return 9;
    if (fitDetailLevel(2, ppc, 32, 2400, 1080, 107, 4, mobileDetailBudget(2400, 1080, 107, 128, 4)) != 2) return 10;
    if (fitDetailLevel(2, ppc, 32, 3200, 1440, 107, 4, mobileDetailBudget(3200, 1440, 107, 128, 4)) != 2) return 11;
    if (fitDetailLevel(4, ppc, 64, 2560, 1600, 256, 4, 160 * mib) != 4) return 12;  // the desktop budget
    if (fitDetailLevel(2, ppc, 96, 7680, 4320, 107, 4, 8 * mib) != 2) return 13;    // nothing sharper than the chunks fits
    if (fitDetailLevel(2, ppc, 32, 30000, 20000, 107, 4, 8 * mib) != 0) return 14;
    if (fitDetailLevel(-1, ppc, 32, 3840, 2160, 107, 4, mib) != -1) return 15;
    // A failure pauses the work, longer each time, and one success forgets it.
    RetryAfter retry;
    if (retry.failing() || retry.paused(0)) return 16;
    retry.failed(10);
    if (!retry.paused(12.9) || retry.paused(13.1) || !retry.failing()) return 17;
    retry.failed(13.1);
    if (!retry.paused(19) || retry.paused(19.2)) return 18;
    for (int i = 0; i < 10; ++i) retry.failed(100);
    if (!retry.paused(159) || retry.paused(161)) return 19;
    retry.succeeded();
    if (retry.failing() || retry.paused(101)) return 20;
    // A bridge repainted in steps: one rebuild, a second after the last step.
    LayoutSettle settle;
    if (settle.ready(0, 0) || settle.ready(7, 1) || settle.ready(7, 1.9) || settle.ready(8, 1.95) || settle.ready(8, 2.9)) return 21;
    if (!settle.ready(8, 3) || settle.ready(0, 3.25) || settle.ready(8, 10)) return 22;
    if (settle.ready(0, 10.5) || settle.ready(8, 11) || !settle.ready(8, 12)) return 23;  // back to the old layout: nothing to do
    bool built = false;  // a layout that never rests is still shown after five seconds
    LayoutSettle busy;
    for (int i = 0; i <= 20; ++i) built = busy.ready(std::uint64_t(i) + 1, i * 0.25);
    if (!built) return 24;
    std::puts("terrain cache tests passed");
}
