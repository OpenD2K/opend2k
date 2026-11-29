#include "render/storm_gusts.hpp"

#include "render/haze_look.hpp"
#include "render/storm_motion.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::render {

namespace {

std::uint32_t mix32(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
// 0..1 from the channel, the slot and a salt.
float hash01(int c, std::int64_t slot, std::uint32_t salt) {
    const std::uint32_t h = mix32(std::uint32_t(slot) * 0x9E3779B9U ^ mix32(std::uint32_t(slot >> 32) + salt * 0x85EBCA6BU + std::uint32_t(c) * 0xC2B2AE35U + 0x165667B1U));
    return float(h >> 8) / 16777216.0f;
}
float smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

}  // namespace

double StormGusts::slotLength(int c) { return 6.5 + 0.9 * double(c); }
float StormGusts::lifeOf(int c, std::int64_t slot) { return 3.0f + 2.5f * hash01(c, slot, 2); }
float StormGusts::speedOf(int c, std::int64_t slot) { return 22.0f + 12.0f * hash01(c, slot, 3); }
double StormGusts::startOf(int c, std::int64_t slot) {
    // (anywhere in the slot that leaves the whole life inside it)
    return double(slot) * slotLength(c) + (slotLength(c) - double(lifeOf(c, slot))) * double(hash01(c, slot, 1));
}
float StormGusts::envelope(float u) {
    if (u <= 0 || u >= 1) return 0;
    return smooth(0.0f, 0.2f, u) * (1.0f - smooth(0.45f, 1.0f, u));
}

bool StormGusts::place(Channel& ch, int c, std::int64_t slot, const float quad[4][2], float wx, float wy, int cellsW, int cellsH,
                       const std::function<bool(int, int)>& shrouded) {
    ch.slot = slot;
    ch.placed = false;
    // The storm at a ground point: every fully shrouded cell, and everything beyond the map.
    auto storm = [&](float x, float y) {
        const int cx = int(std::floor(x / 32.0f)), cy = int(std::floor(y / 32.0f));
        return cx < 0 || cy < 0 || cx >= cellsW || cy >= cellsH || shrouded(cx, cy);
    };
    constexpr float kStep = 16.0f;
    constexpr int kSteps = 40;  // (20 cells either way along the wind)
    for (std::uint32_t k = 0; k < 8; ++k) {
        const float u = 0.05f + 0.9f * hash01(c, slot, 10 + k * 2), v = 0.05f + 0.9f * hash01(c, slot, 11 + k * 2);
        const float ax = quad[0][0] + (quad[1][0] - quad[0][0]) * u, ay = quad[0][1] + (quad[1][1] - quad[0][1]) * u;
        const float bx = quad[3][0] + (quad[2][0] - quad[3][0]) * u, by = quad[3][1] + (quad[2][1] - quad[3][1]) * u;
        float x = ax + (bx - ax) * v, y = ay + (by - ay) * v;
        // Along the wind to the storm's edge: from clear ground upwind until the storm begins, from inside the storm
        // downwind until it ends - the first clear point with the storm upwind of it.
        bool found = false;
        if (!storm(x, y)) {
            for (int i = 0; i < kSteps && !found; ++i) {
                if (storm(x - wx * kStep, y - wy * kStep)) found = true;
                else x -= wx * kStep, y -= wy * kStep;
            }
        } else {
            for (int i = 0; i < kSteps && !found; ++i) {
                x += wx * kStep, y += wy * kStep;
                found = !storm(x, y);
            }
        }
        if (!found) continue;
        ch.placed = true;
        ch.x0 = x;
        ch.y0 = y;
        return true;
    }
    return false;
}

const StormPuff* StormGusts::update(double realClock, const float quad[4][2], float windX, float windY, int cellsW, int cellsH,
                                    const std::function<bool(int, int)>& shrouded) {
    // (storm-v5: the puffs live on the storm's slower clock, at the mean speed; each also runs at the speed factor
    // of the area it starts in, so a puff over a creeping area creeps)
    const double clock = realClock * double(storm_motion::kSlowMean);
    for (int c = 0; c < kPuffs; ++c) {
        StormPuff& p = puff_[c];
        p = StormPuff{};
        if (clock < 0) continue;
        const std::int64_t slot = std::int64_t(std::floor(clock / slotLength(c)));
        const float life = lifeOf(c, slot);
        const double age = clock - startOf(c, slot);
        if (age <= 0 || age >= double(life)) continue;
        Channel& ch = ch_[c];
        if (ch.slot != slot) place(ch, c, slot, quad, windX, windY, cellsW, cellsH, shrouded);
        if (!ch.placed) continue;
        const float local = storm_motion::speedAt(ch.x0, ch.y0, realClock) / storm_motion::kSlowMean;  // (0.8 .. 1.2)
        const float u = float(age) / life, travel = 14.0f + speedOf(c, slot) * float(age) * local;
        p.travel = travel;
        p.x = ch.x0 + windX * travel;
        p.y = ch.y0 + windY * travel;
        p.size = (34.0f + 22.0f * hash01(c, slot, 4)) * (1.0f + 1.2f * u);  // (it stretches as it goes)
        p.alpha = envelope(u) * (0.72f + 0.28f * hash01(c, slot, 5)) * kMaxAlpha;
    }
    return puff_;
}

void StormGusts::apply(HazeLook& look) const {
    for (int c = 0; c < kPuffs; ++c) {
        look.puff[c][0] = puff_[c].x;
        look.puff[c][1] = puff_[c].y;
        look.puff[c][2] = std::max(1.0f, puff_[c].size);
        look.puff[c][3] = puff_[c].alpha;
    }
}

}  // namespace d2k::render
