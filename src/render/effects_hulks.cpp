// Vehicle hulks of the Enhanced 2D view (docs/enhanced-graphics.md "Vehicle wrecks"; render/effects.hpp
// VehicleHulk). The 2D counterpart of the Reimagined 3D hulks (render3d/wrecks.*): the same death test and about
// the same lifetimes; MapRenderer draws them (drawHulks). Render only: reads the World, never writes it.

#include "render/side_colour.hpp"
#include "render/cloak.hpp"
#include "render/effects.hpp"
#include "render/effects_internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace d2k::render {

namespace {

constexpr std::size_t kMaxHulks = 24;
constexpr float kHulkFade = 1.8f;  // s: the fade at the end of a hulk's life (3D: its sinking / crumbling)
constexpr float kCoverIn = 0.22f;  // s: a hulk a live unit drives into is gone this fast

float smooth01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The class of a vehicle type (as render3d/wrecks.cpp): 0 trike / quad / raider, 1 tanks, 2 harvester / MCV /
// Devastator. By what it carries / can crush, not by name (mods rename units).
int sizeClass(const formats::UnitTemplate& t) {
    using namespace game::behaviour;
    if (t.specialBehavior == kHarvester || t.specialBehavior == kMcv || t.specialBehavior == kDevastator) return 2;
    if (!t.canCrushInfantry) return 0;
    return 1;
}

}  // namespace

Effects::HulkLook Effects::hulkLook(const VehicleHulk& h, float time) {
    HulkLook k;
    const float t = std::max(0.0f, h.age);
    // Scorched at once under the fireball, the rest of the paint burns off in the first half second.
    k.shade = 0.55f - 0.33f * smooth01(t / 0.6f);
    const float fl = 0.8f + 0.2f * std::sin(time * 9.0f + h.seed * 40.0f) * std::sin(time * 5.3f + h.seed * 23.0f);
    const float end = std::clamp((t - (h.life - kHulkFade)) / kHulkFade, 0.0f, 1.0f);
    k.ember = (1.0f - smooth01(t / (h.life * 0.55f))) * (1.0f - end) * fl;
    k.alpha = (1.0f - smooth01(end)) * (1.0f - h.cover);
    return k;
}

void Effects::updateHulks(const game::World& w, float dt) {
    if (!hulksOn_) {
        hulkFlashes_.clear();
        return;
    }
    static const bool off = std::getenv("D2K_WRECKS_OFF") != nullptr;  // (as the 3D hulks)
    const auto& units = t_.bin.units;
    // This update's deaths: DestroyUnit's flash on the pixel of a ground vehicle in state Dead (a worm's meal, a
    // deviated / captured unit's old slot, a carried unit, a flyer and infantry never qualify).
    for (const auto& [fx, fy] : hulkFlashes_) {
        if (off) break;
        const game::Unit* dead = nullptr;
        for (const game::Side& side : w.sides()) {
            for (int i = side.firstUnit; i >= 0 && !dead; i = side.nextObject(i)) {
                const game::Unit& u = side.units[std::size_t(i)];
                if (!u.alive || u.state != game::UnitState::Dead || u.type < 0 || u.type >= int(std::size(units))) continue;
                if ((u.flags & (game::unit_flags::kNotDrawn | game::unit_flags::kExcluded)) || u.posZ != 0) continue;
                if (units[std::size_t(u.type)].isInfantry || units[std::size_t(u.type)].unitArt < 0) continue;
                if (std::abs(fx - float(u.posX) / 65536.0f) > 2.5f || std::abs(fy - float(u.posY) / 65536.0f) > 2.5f) continue;
                if (hulkOwns(u.side, u.index)) continue;
                dead = &u;
            }
            if (dead) break;
        }
        if (!dead) continue;
        VehicleHulk h;
        h.side = dead->side;
        h.index = dead->index;
        h.type = dead->type;
        h.house = sideColour(w, dead->side);
        h.x = float(dead->posX) / 65536.0f;
        h.y = float(dead->posY) / 65536.0f;
        h.facing = float(dead->facing & 31);
        h.turret = float(dead->facingTurret & 31);
        if (const UnitVisual* v = unitVisual(dead->side, dead->index)) {  // the eased facings it was drawn with
            h.facing = v->facing;
            h.turret = v->turret;
        }
        h.seed = rnd();
        const int sz = sizeClass(units[std::size_t(dead->type)]);
        h.life = (sz == 0 ? 7.0f : sz == 1 ? 8.5f : 10.0f) + rnd() * 0.8f;
        if (hulks_.size() >= kMaxHulks) {  // full: the one nearest its end goes
            auto it = std::min_element(hulks_.begin(), hulks_.end(), [](const VehicleHulk& a, const VehicleHulk& b) {
                return a.life - a.age < b.life - b.age;
            });
            *it = h;
        } else {
            hulks_.push_back(h);
        }
    }
    hulkFlashes_.clear();
    if (hulks_.empty()) return;
    // Age; past its life (or driven over) it is gone.
    for (std::size_t i = 0; i < hulks_.size();) {
        VehicleHulk& h = hulks_[i];
        h.age += dt;
        if (h.age >= h.life || h.cover >= 0.999f) {
            hulks_[i] = hulks_.back();
            hulks_.pop_back();
        } else {
            ++i;
        }
    }
    if (dt <= 0 || hulks_.empty()) return;
    // A live unit in a hulk: it fades out under it at once and never comes back (as 3D).
    for (VehicleHulk& h : hulks_) {
        bool in = false;
        const float rs = 3.0f * float(sizeClass(units[std::size_t(h.type)]));
        for (const game::Side& side : w.sides()) {
            for (int i = side.firstUnit; i >= 0 && !in; i = side.nextObject(i)) {
                const game::Unit& u = side.units[std::size_t(i)];
                if (!u.alive || u.type < 0 || u.state == game::UnitState::Dead ||
                    (u.flags & (game::unit_flags::kExcluded | game::unit_flags::kNotDrawn)) || cloakedFrom(u, w.viewSide()))
                    continue;
                const float r = (units[std::size_t(u.type)].isInfantry ? 11.0f : 25.0f) + rs;
                const float dx = float(u.posX) / 65536.0f - h.x, dy = float(u.posY) / 65536.0f - h.y;
                in = std::abs(dx) < r && std::abs(dy) < r && dx * dx + dy * dy < r * r;
            }
            if (in) break;
        }
        if (in) h.cover = std::min(1.0f, h.cover + dt / kCoverIn);
        else if (h.cover > 0) h.cover = std::min(1.0f, h.cover + dt / (kCoverIn * 3.0f));
    }
}

}  // namespace d2k::render
