// Render-only "ghost" flyers (3D, Sandstorm beyond the map). The simulation deletes a delivery craft a few cells beyond the
// map's edge; the storm there is not yet dense, so the craft would pop. FlyerGhosts watches the world's flyers each frame,
// remembers the last pose / heading / speed of those beyond the map that are still visible (fade > 0) and, when the
// simulation removes one, keeps a copy of its Unit that flies on (same heading and speed, last animation pose) until the
// storm has faded it out. The copies are only drawn: never in the World, never pickable, no gameplay effect.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>
#include <cstdio>
#include <cstdlib>

#include "game/world.hpp"

namespace d2k::render3d {

class FlyerGhosts {
public:
    // The Unit copies to draw this frame (index = 2000 + slot, never a pool slot).
    const std::vector<d2k::game::Unit>& units() const { return units_; }
    // The pool slot the k-th ghost's craft had (its render state - flyer motion - is handed over from that slot).
    int origIndex(std::size_t k) const { return ghosts_[k].orig; }

    // Once per drawn frame, before the flyers are collected. fade(x, y): the flyer fade at a ground point in world pixels
    // (SoftShroud::flyerFadeBeyond); nullptr = no storm beyond the map: nothing is tracked and the ghosts are dropped.
    void update(const d2k::game::World& w, float dt, const std::function<float(float, float)>& fade) {
        if (&w != world_ || w.gameTicks() < lastTick_) clear();
        world_ = &w;
        lastTick_ = w.gameTicks();
        if (!fade) {
            clear();
            return;
        }
        dt = std::clamp(dt, 0.0f, 0.1f);
        ++frame_;
        for (const auto& side : w.sides())
            for (int i = side.firstUnit; i >= 0; i = side.nextObject(i)) {
                const d2k::game::Unit& u = side.units[std::size_t(i)];
                if (!u.alive || !(u.flags & 0x140) || (u.flags & 0x200000)) continue;
                const float x = float(u.posX) / 65536.0f, y = float(u.posY) / 65536.0f;
                const std::uint32_t key = std::uint32_t(u.side) << 16 | std::uint32_t(i);
                Track& t = tracks_[key];
                if (t.frame + 1 != frame_ || t.u.type != u.type) {  // new (or a reused slot)
                    t = Track{};
                    t.px = x;
                    t.py = y;
                }
                t.acc += dt;
                if (x != t.px || y != t.py) {
                    if (t.acc > 0.0f) {
                        const float vx = (x - t.px) / t.acc, vy = (y - t.py) / t.acc;
                        t.vx = t.have ? t.vx + (vx - t.vx) * 0.4f : vx;
                        t.vy = t.have ? t.vy + (vy - t.vy) * 0.4f : vy;
                        t.have = true;
                        t.px = x;
                        t.py = y;
                        t.acc = 0.0f;
                    }
                }
                t.frame = frame_;
                t.u = u;
                const bool beyond = !w.inBounds(int(std::floor(x / 32)), int(std::floor(y / 32)));
                t.alpha = beyond ? fade(x, y) : 0.0f;
            }
        // Craft the simulation removed this frame, still visible beyond the map: become ghosts.
        for (auto it = tracks_.begin(); it != tracks_.end();) {
            const Track& t = it->second;
            if (t.frame == frame_) {
                ++it;
                continue;
            }
            const float sp = std::hypot(t.vx, t.vy);
            if (t.frame + 1 == frame_ && t.alpha > 0.0f && t.have && sp > 4.0f &&
                t.u.health > 0 && ghosts_.size() < 24) {  // (the sim's removal beyond the edge runs through state Dead with full health; a shot-down craft has none)
                Ghost g;
                g.u = t.u;
                g.u.flags &= ~0x20000000u;  // (no cargo: it was delivered)
                g.orig = t.u.index;
                g.u.index = 2000 + nextSlot_++ % 1000;
                g.x = float(t.u.posX) / 65536.0f;
                g.y = float(t.u.posY) / 65536.0f;
                g.vx = t.vx;
                g.vy = t.vy;
                if (std::getenv("D2K_GHOST_LOG")) std::fprintf(stderr, "GHOST born type %d at %.0f,%.0f v %.1f,%.1f alpha %.2f tick %u\n", t.u.type, g.x, g.y, g.vx, g.vy, t.alpha, w.gameTicks());
                ghosts_.push_back(g);
            }
            it = tracks_.erase(it);
        }
        // Ghosts fly on until the storm has faded them out.
        for (std::size_t k = 0; k < ghosts_.size();) {
            Ghost& g = ghosts_[k];
            g.x += g.vx * dt;
            g.y += g.vy * dt;
            g.age += dt;
            const bool beyond = !w.inBounds(int(std::floor(g.x / 32)), int(std::floor(g.y / 32)));
            if (!beyond || g.age > 12.0f || fade(g.x, g.y) <= 0.0f) {
                if (std::getenv("D2K_GHOST_LOG")) std::fprintf(stderr, "GHOST gone at %.0f,%.0f age %.2f fade %.2f\n", g.x, g.y, g.age, fade(g.x, g.y));
                ghosts_.erase(ghosts_.begin() + std::ptrdiff_t(k));
                continue;
            }
            g.u.posX = std::int32_t(std::lround(double(g.x) * 65536.0));
            g.u.posY = std::int32_t(std::lround(double(g.y) * 65536.0));
            ++k;
        }
        units_.clear();
        for (const Ghost& g : ghosts_) units_.push_back(g.u);
    }

    void clear() {
        tracks_.clear();
        ghosts_.clear();
        units_.clear();
    }

private:
    struct Track {
        d2k::game::Unit u;
        float px = 0, py = 0, vx = 0, vy = 0, acc = 0, alpha = 0;
        bool have = false;
        std::uint64_t frame = 0;
    };
    struct Ghost {
        d2k::game::Unit u;
        float x = 0, y = 0, vx = 0, vy = 0, age = 0;
        int orig = -1;
    };
    const d2k::game::World* world_ = nullptr;
    std::uint32_t lastTick_ = 0;
    std::uint64_t frame_ = 0;
    int nextSlot_ = 0;
    std::unordered_map<std::uint32_t, Track> tracks_;
    std::vector<Ghost> ghosts_;
    std::vector<d2k::game::Unit> units_;
};

}  // namespace d2k::render3d
