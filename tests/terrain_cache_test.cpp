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
    std::puts("terrain cache tests passed");
}
