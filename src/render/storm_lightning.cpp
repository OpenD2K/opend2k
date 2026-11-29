#include "render/storm_lightning.hpp"

#include "render/haze_look.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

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
// 0..1 from the slot and a salt.
float hash01(std::int64_t slot, std::uint32_t salt) {
    const std::uint32_t h = mix32(std::uint32_t(slot) * 0x9E3779B9U ^ mix32(std::uint32_t(slot >> 32) + salt * 0x85EBCA6BU + 0x27d4eb2fU));
    return float(h >> 8) / 16777216.0f;
}
float smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

}  // namespace

double StormLightning::startOf(std::int64_t slot) { return double(slot) * kSlot + kLead + kJitter * double(hash01(slot, 1)); }
bool StormLightning::hasBolt(std::int64_t slot) { return hash01(slot, 2) < 0.30f; }

float StormLightning::glowAt(double age) {
    if (age <= 0 || age >= kDuration) return 0;
    const float t = float(age);
    return smooth(0.0f, 0.06f, t) * std::exp(-std::max(0.0f, t - 0.06f) / 0.11f) * (1.0f - smooth(0.30f, float(kDuration), t));
}
float StormLightning::boltAt(double age) {
    if (age <= 0 || age >= 0.18) return 0;
    const float t = float(age);
    return smooth(0.0f, 0.035f, t) * (1.0f - smooth(0.07f, 0.18f, t));
}

float StormLightning::clearDistance(float x, float y, int cellsW, int cellsH, const std::function<bool(int, int)>& shrouded) {
    const int cx = int(std::floor(x / 32.0f)), cy = int(std::floor(y / 32.0f));
    float best = float(kScanCells) * 32.0f;
    for (int j = std::max(0, cy - kScanCells); j <= std::min(cellsH - 1, cy + kScanCells); ++j)
        for (int i = std::max(0, cx - kScanCells); i <= std::min(cellsW - 1, cx + kScanCells); ++i) {
            if (shrouded(i, j)) continue;
            const float dx = std::max({float(i) * 32.0f - x, x - float(i + 1) * 32.0f, 0.0f});
            const float dy = std::max({float(j) * 32.0f - y, y - float(j + 1) * 32.0f, 0.0f});
            best = std::min(best, std::sqrt(dx * dx + dy * dy));
        }
    return best;
}

namespace {

// D2K_STORM_FLASH=<cell x>,<cell y>[,<bolt 0|1>[,hold]] (stills, clips, the leak check): every flash strikes that
// cell whatever the shroud (the full reach), with / without the bolt; "hold" keeps it at its peak.
struct Forced {
    bool on = false, bolt = false, hold = false;
    float x = 0, y = 0;
};
const Forced& forced() {
    static const Forced f = [] {
        Forced o;
        const char* e = std::getenv("D2K_STORM_FLASH");
        if (!e || !*e) return o;
        char* end = nullptr;
        const float cx = std::strtof(e, &end);
        if (end == e || *end != ',') return o;
        const char* s2 = end + 1;
        const float cy = std::strtof(s2, &end);
        if (end == s2) return o;
        o.on = true;
        o.x = (cx + 0.5f) * 32.0f;
        o.y = (cy + 0.5f) * 32.0f;
        if (*end == ',') {
            o.bolt = end[1] == '1';
            const char* c = end + 1;
            while (*c && *c != ',') ++c;
            o.hold = *c == ',' && c[1] == 'h';
        }
        return o;
    }();
    return f;
}

}  // namespace

void StormLightning::place(std::int64_t slot, const float quad[4][2], int cellsW, int cellsH,
                           const std::function<bool(int, int)>& shrouded) {
    slot_ = slot;
    placed_ = false;
    if (forced().on) {
        placed_ = true;
        flash_.x = forced().x;
        flash_.y = forced().y;
        reach_ = kMaxReach;
    }
    // Hashed points of the view until one lies deep enough in the storm - in the view's left part in even slots, its
    // right part in odd ones, so two flashes in a row are never in the same spot.
    const float u0 = (slot & 1) != 0 ? 0.56f : 0.06f;
    for (std::uint32_t k = 0; k < 12 && !placed_; ++k) {
        const float u = u0 + 0.38f * hash01(slot, 10 + k * 2), v = 0.06f + 0.88f * hash01(slot, 11 + k * 2);
        const float ax = quad[0][0] + (quad[1][0] - quad[0][0]) * u, ay = quad[0][1] + (quad[1][1] - quad[0][1]) * u;
        const float bx = quad[3][0] + (quad[2][0] - quad[3][0]) * u, by = quad[3][1] + (quad[2][1] - quad[3][1]) * u;
        const float x = ax + (bx - ax) * v, y = ay + (by - ay) * v;
        const float d = clearDistance(x, y, cellsW, cellsH, shrouded);
        if (d < float(kMinCells) * 32.0f) continue;
        placed_ = true;
        flash_.x = x;
        flash_.y = y;
        reach_ = std::min(kMaxReach, d - float(kMarginCells) * 32.0f) * (0.8f + 0.2f * hash01(slot, 40));
    }
    if (!placed_) return;
    // The bolt: a jagged channel through the middle of the glow and one branch off it.
    const float r = reach_;
    const float ang = 6.2831853f * hash01(slot, 50);
    const float dx = std::cos(ang), dy = std::sin(ang);
    const float half = r * (0.42f + 0.16f * hash01(slot, 51));
    float off = 0;
    for (int i = 0; i < 8; ++i) {
        const float s = (float(i) / 7.0f - 0.5f) * 2.0f * half;
        // (a random walk across the channel, pulled back to the line; the ends a little calmer)
        off = off * 0.55f + (hash01(slot, 60 + std::uint32_t(i)) - 0.5f) * r * 0.20f;
        const float step = (hash01(slot, 80 + std::uint32_t(i)) - 0.5f) * half * 0.12f;
        flash_.pts[i][0] = flash_.x + dx * (s + step) - dy * off;
        flash_.pts[i][1] = flash_.y + dy * (s + step) + dx * off;
    }
    const int from = 2 + int(hash01(slot, 52) * 3.99f);  // 2..5
    const float turn = (hash01(slot, 53) < 0.5f ? -1.0f : 1.0f) * (0.55f + 0.5f * hash01(slot, 54));
    const float sgn = hash01(slot, 55) < 0.5f ? -1.0f : 1.0f;  // (towards either end of the channel)
    const float bx = (dx * std::cos(turn) - dy * std::sin(turn)) * sgn, by = (dx * std::sin(turn) + dy * std::cos(turn)) * sgn;
    flash_.pts[8][0] = flash_.pts[from][0];
    flash_.pts[8][1] = flash_.pts[from][1];
    float boff = 0;
    for (int i = 1; i < 4; ++i) {
        boff = boff * 0.5f + (hash01(slot, 70 + std::uint32_t(i)) - 0.5f) * r * 0.14f;
        const float s = r * 0.17f * float(i);
        flash_.pts[8 + i][0] = flash_.pts[8][0] + bx * s - by * boff;
        flash_.pts[8 + i][1] = flash_.pts[8][1] + by * s + bx * boff;
    }
}

const StormFlash& StormLightning::update(double clock, const float quad[4][2], int cellsW, int cellsH,
                                         const std::function<bool(int, int)>& shrouded) {
    flash_.active = false;
    flash_.glow = flash_.bolt = 0;
    if (clock < 0) return flash_;
    const Forced& f = forced();
    const std::int64_t slot = std::int64_t(std::floor(clock / kSlot));
    const double age = f.hold ? 0.065 : clock - startOf(slot);
    if (age <= 0 || age >= kDuration) return flash_;
    if (slot != slot_) place(slot, quad, cellsW, cellsH, shrouded);
    if (!placed_) return flash_;
    if (f.on) {
        flash_.radius = reach_;
        flash_.glow = glowAt(age);
        flash_.bolt = f.bolt ? boltAt(age) : 0.0f;
        flash_.active = true;
        return flash_;
    }
    // Ground revealed since: the glow keeps its margin (shrinks), and ends when the point is no longer deep enough.
    const float d = clearDistance(flash_.x, flash_.y, cellsW, cellsH, shrouded);
    const float room = d - float(kMarginCells) * 32.0f;
    if (room < 64.0f) return flash_;
    flash_.radius = std::min(reach_, room);
    flash_.glow = glowAt(age) * std::clamp(flash_.radius / std::max(1.0f, reach_), 0.0f, 1.0f);
    flash_.bolt = hasBolt(slot) && flash_.radius > reach_ * 0.8f ? boltAt(age) : 0.0f;
    flash_.active = flash_.glow > 0.002f;
    return flash_;
}

void StormLightning::apply(HazeLook& look, float gain) const {
    look.flash[0] = flash_.x;
    look.flash[1] = flash_.y;
    look.flash[2] = std::max(1.0f, flash_.radius);
    look.flash[3] = flash_.active ? flash_.glow * gain : 0.0f;
    look.flashCol[3] = flash_.active ? flash_.bolt * gain : 0.0f;
    for (int i = 0; i < 12; ++i) {
        look.bolt[i / 2][(i % 2) * 2] = flash_.pts[i][0];
        look.bolt[i / 2][(i % 2) * 2 + 1] = flash_.pts[i][1];
    }
}

}  // namespace d2k::render
