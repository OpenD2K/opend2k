#pragma once
// Flyers in 3D (docs/3d-mode.md "Flyers"): the ground a flyer's altitude is measured from. Render only.
//
// The simulation flies carryalls / ornithopters / frigates at the original's 2D altitude (Unit::posZ low
// byte, 60 px cruising) over a flat map. Over the 3D relief (Reimagined cliffs up to ~72 px) the plain
// terrain height under the flyer's centre would let a big model (a carryall with a harvester under it)
// sink into a cliff next to it and jump up / down by a cliff's height at every cliff edge. Instead the
// altitude is measured from a "flight ground": the highest terrain around the flyer, where terrain
// farther than kFlightFootprint counts lower by kFlightGlide px per px - a glide slope, so the flyer
// climbs before a cliff and comes down after it. The samples sit on a fixed world lattice (not around
// the flyer), so the result moves continuously with the flyer; terms enter at a distance where they
// cannot be the maximum yet (kFlightRelief), so nothing pops. Low down (landing on / lifting off a drop or
// pickup cell, the sim's 10 px) it blends to the plain ground under the centre, so the flyer still touches
// down exactly where the 2D game puts it.
// Cruising height (owner's report: flyers bobbed up and down at every hill): above the glide slope's
// local ground the flyer is held at one map-wide level, flightCeiling = the 98th percentile of the
// terrain heights (cached per terrain), so a cruising flyer keeps the same height over sand and
// plateaus alike; the glide slope only matters over the rare spikes higher than that. Landing and
// lift-off still blend down to the plain ground from 50 px sim altitude.
#include "game/world.hpp"
#include "render3d/terrain.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <unordered_map>
#include <vector>

namespace d2k::render3d {

inline constexpr float kFlightFootprint = 36.0f;  // px: a carryall + cargo's half size and a margin
inline constexpr float kFlightGlide = 0.8f;       // px of climb per px of approach
inline constexpr float kFlightRelief = 100.0f;    // px: more than any terrain's height range
inline constexpr float kFlightLattice = 16.0f;    // px: sample spacing (world-fixed)

struct FlightCeiling {
    float height = 0;
    std::size_t verts = 0;
    bool known = false;
};
FlightCeiling& flightCeilingOf(const Terrain& t);  // (of its FlightState, terrain.cpp)

// The flight ground at world px (gx, gy) for a flyer `alt` px above it (the carrier's altitude for a
// carried unit / cargo, so both use the same ground).
// The map-wide cruising floor: the 98th percentile of the terrain height (cell corners and centres),
// computed once per built terrain (rebuilt when the terrain object or its vertex count changes).
inline float flightCeiling(const Terrain& t) {
    FlightCeiling& c = flightCeilingOf(t);
    if (c.known && c.verts == t.vertices().size()) return c.height;
    std::vector<float> hs;
    const int w = t.cellsW(), h = t.cellsH();
    hs.reserve(std::size_t(std::max(0, w * h * 2)));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            hs.push_back(t.height(float(x) * 32.0f, float(y) * 32.0f));
            hs.push_back(t.height(float(x) * 32.0f + 16.0f, float(y) * 32.0f + 16.0f));
        }
    float v = 0;
    if (!hs.empty()) {
        const std::size_t k = std::min(hs.size() - 1, hs.size() * 98 / 100);
        std::nth_element(hs.begin(), hs.begin() + std::ptrdiff_t(k), hs.end());
        v = hs[k];
    }
    c = {v, t.vertices().size(), true};
    return v;
}

// Smoothed cruising ground (owner 2026-11-27: carriers "jump over the hills" again). The stateless flight ground above
// still follows terrain spikes at the glide slope's pace, which at a carryall's speed reads as a pop. Each drawn flyer
// instead keeps a per-flyer spring state: the target is the highest terrain over a footprint ring slid along the
// heading from 0 to kLookAhead px ahead (and around, when it hangs still), and the height eases to it through a
// critically damped spring (quick up - it starts before the cliff, thanks to the look-ahead - gentle down), with a
// rate limit and a floor at the footprint's current maximum so it never sinks into a cliff. Cargo (a carried unit)
// takes its carrier's value. Render only; the simulation is not read for anything but the unit's position.
class FlightSmoother {
public:
    static constexpr float kLookAhead = 112.0f;  // px (3.5 cells) along the heading
    static constexpr float kStep = 24.0f;        // px between the ring centres
    static constexpr float kOmegaUp = 3.4f;      // rad/s
    static constexpr float kOmegaDown = 1.3f;    // rad/s
    static constexpr float kMaxUp = 70.0f, kMaxDown = 32.0f;  // px/s

    void beginFrame(float dt) {
        ++frame_;
        dt_ = std::clamp(dt, 0.0f, 0.1f);
        for (auto it = st_.begin(); it != st_.end();) it = it->second.frame + 3 < frame_ ? st_.erase(it) : std::next(it);
    }
    // The state of a craft handed to another key (a ghost flyer takes its craft's).
    void adopt(std::uint32_t from, std::uint32_t to) {
        const auto f = st_.find(from);
        if (f != st_.end() && st_.find(to) == st_.end()) st_[to] = f->second;
    }
    // The smoothed cruising ground (the flight ground's `m`) for the flyer / cargo `u`, stepped once per frame.
    float cruise(const Terrain& t, const game::Unit& u) {
        const float gx = float(u.posX) / 65536.0f, gy = float(u.posY) / 65536.0f;
        const std::uint32_t key = std::uint32_t(u.side) << 16 | std::uint32_t(u.index);
        const bool cargo = (u.flags & 0x140) == 0x100;
        if (cargo) {  // a carried unit: its carrier's value (the nearest craft of its side, last stepped)
            const S* best = nullptr;
            float bd = 24.0f * 24.0f;
            for (const auto& kv : st_)
                if ((kv.first >> 16) == std::uint32_t(u.side) && !kv.second.cargo && kv.second.frame + 1 >= frame_) {
                    const float d = (kv.second.px - gx) * (kv.second.px - gx) + (kv.second.py - gy) * (kv.second.py - gy);
                    if (d < bd) bd = d, best = &kv.second;
                }
            if (best) return best->g;
        }
        S& s = st_[key];
        if (s.frame == frame_ && s.init) return s.g;
        const bool fresh = !s.init || s.frame + 1 < frame_ || std::abs(gx - s.px) > 96 || std::abs(gy - s.py) > 96;
        if (fresh) s = S{};
        // Heading from the drawn motion (low-passed); none while it hangs still (then only the ring around it).
        float hx = s.hx, hy = s.hy;
        if (!fresh && dt_ > 0) {
            const float k = 1.0f - std::exp(-dt_ / 0.15f);
            hx += ((gx - s.px) / dt_ - hx) * k;
            hy += ((gy - s.py) / dt_ - hy) * k;
        }
        const float sp = std::hypot(hx, hy);
        float target = flightCeiling(t), floorH = target;
        floorH = ringMax(t, gx, gy, 0);  // the footprint now (never sink into it)
        const int n = sp > 12.0f ? int(kLookAhead / kStep) : 0;
        float m = floorH;
        for (int i = 1; i <= n; ++i) m = std::max(m, ringMax(t, gx + hx / sp * kStep * float(i), gy + hy / sp * kStep * float(i), 0));
        target = std::max(target, m);
        if (fresh || dt_ <= 0) {
            if (fresh) s.g = target, s.v = 0;
        } else {
            const float w = target > s.g ? kOmegaUp : kOmegaDown;
            const int steps = std::max(1, int(std::ceil(dt_ / 0.008f)));
            const float h = dt_ / float(steps);
            for (int i = 0; i < steps; ++i) {
                s.v += (w * w * (target - s.g) - 2 * w * s.v) * h;
                s.v = std::clamp(s.v, -kMaxDown, kMaxUp);
                s.g += s.v * h;
            }
        }
        if (s.g < floorH) s.g = floorH, s.v = std::max(s.v, 0.0f);
        s.px = gx, s.py = gy, s.hx = hx, s.hy = hy, s.frame = frame_, s.init = true, s.cargo = cargo;
        if (static const bool log = std::getenv("D2K_FLIGHT_LOG") != nullptr; log && !cargo)
            std::fprintf(stderr, "FLIGHT f=%u key=%u x=%.1f y=%.1f plain=%.1f old=%.1f smooth=%.1f target=%.1f\n", frame_, key, gx, gy,
                         t.height(gx, gy), oldGround(t, gx, gy), s.g, target);
        return s.g;
    }

private:
    struct S {
        float g = 0, v = 0, px = 0, py = 0, hx = 0, hy = 0;
        std::uint32_t frame = 0;
        bool init = false, cargo = false;
    };
    // Highest terrain over a ring (and its centre) of kFlightFootprint around (x, y).
    static float ringMax(const Terrain& t, float x, float y, float) {
        float m = t.height(x, y);
        for (int i = 0; i < 8; ++i) {
            const float a = float(i) * 0.7853982f;
            m = std::max(m, t.height(x + std::cos(a) * kFlightFootprint, y + std::sin(a) * kFlightFootprint));
        }
        return m;
    }
    static float oldGround(const Terrain& t, float gx, float gy);  // (log only: the stateless value)
    std::unordered_map<std::uint32_t, S> st_;
    std::uint32_t frame_ = 0;
    float dt_ = 0;
};
// What a terrain keeps for its flyers (Terrain::flight()).
struct FlightState {
    FlightCeiling ceiling;
    FlightSmoother smoother;
};

// `base`: added to the plain ground under the centre, which a landing flyer comes down to (a building's deck under
// a delivery's drop cell: the ground a unit is drawn on there).
inline float flightGround(const Terrain& t, float gx, float gy, float alt, float base = 0, const float* cruise = nullptr) {
    const float h0 = t.height(gx, gy) + base;
    // Blend: plain ground at the sim's touch-down height (10 px) .. the flight ground from 50 px up.
    const float k = std::clamp((alt - 10.0f) / 40.0f, 0.0f, 1.0f), w = k * k * (3 - 2 * k);
    if (w <= 0) return h0;
    if (cruise) return h0 + w * (std::max(*cruise, h0) - h0);  // the smoothed cruising ground (FlightSmoother)
    const float reach = kFlightFootprint + kFlightRelief / kFlightGlide;
    float m = h0;
    const int x0 = int(std::ceil((gx - reach) / kFlightLattice)), x1 = int(std::floor((gx + reach) / kFlightLattice));
    const int y0 = int(std::ceil((gy - reach) / kFlightLattice)), y1 = int(std::floor((gy + reach) / kFlightLattice));
    for (int iy = y0; iy <= y1; ++iy)
        for (int ix = x0; ix <= x1; ++ix) {
            const float px = float(ix) * kFlightLattice, py = float(iy) * kFlightLattice;
            const float d = std::hypot(px - gx, py - gy);
            if (d > reach) continue;
            const float v = t.height(px, py) - kFlightGlide * std::max(0.0f, d - kFlightFootprint);
            m = std::max(m, v);
        }
    m = std::max(m, flightCeiling(t));  // cruise at one level (see the header)
    return h0 + w * (m - h0);
}

inline float FlightSmoother::oldGround(const Terrain& t, float gx, float gy) { return flightGround(t, gx, gy, 60.0f); }

// A unit drawn as a flyer (flags 0x140: flying 0x40 or carried 0x100): its altitude (the sim's low byte)
// and the ground it is measured from. A carried unit hangs 10 px under its carryall (dragCargo): it
// uses the carryall's altitude for the ground, so the two stay together.
// The altitude keeps its fraction (posZ as the tick interpolation draws it, render/motion.hpp): whole pixels made a
// landing carryall come down in 1 px steps at the tick rate.
inline float flyerAltitude(const game::Unit& u) { return float(std::uint32_t(u.posZ) & 0xffffffu) / 65536.0f; }
inline float flyerGround(const Terrain& t, const game::Unit& u, float base = 0) {
    const float cr = t.flight().smoother.cruise(t, u);
    const float gx = float(game::fixToPixel(u.posX)), gy = float(game::fixToPixel(u.posY));
    const float carrier = flyerAltitude(u) + ((u.flags & 0x40) ? 0.0f : 10.0f);
    return flightGround(t, gx, gy, carrier, base, &cr);
}
// How much higher than the plain terrain under its centre a flyer is drawn (0 for ground units).
inline float flyerLift(const Terrain& t, const game::Unit& u) {
    if (!(u.flags & 0x140)) return 0;
    return flyerGround(t, u) - t.height(float(game::fixToPixel(u.posX)), float(game::fixToPixel(u.posY)));
}

}  // namespace d2k::render3d
