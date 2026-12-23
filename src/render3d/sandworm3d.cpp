#include "render3d/renderer3d.hpp"
#include "render/effects.hpp"
#include "render/side_colour.hpp"
#include "render/sprites.hpp"
#include "render3d/ab_test.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace d2k::render3d {

// A moving surface above the static height field. Using the terrain pipeline
// keeps the exact tile, sand and spice materials, sun, shadows and night lamps.
// Never move the underlying grid used by picking, ground units or pathfinding.
void Renderer3D::uploadWormSand(SDL_GPUCopyPass* cp, const render::Effects& fx) {
    if (terrain_.vertices().empty()) return;
    sandVerts_.clear();
    sandIds_.clear();
    fx.forWormSand([&](const render::wormsign::Sand& bank) {
        const auto first = Uint32(sandVerts_.size());
        for (int j = 0; j < bank.rows; ++j) {
            for (int i = 0; i < bank.width; ++i) {
                const float x = bank.x0 + i * bank.step, z = bank.y0 + j * bank.step;
                const float h = bank.at(i, j);
                const int ix = std::clamp(int(x / terrain_.step() + 0.5f), 0, terrain_.gridW() - 1);
                const int iy = std::clamp(int(z / terrain_.step() + 0.5f), 0, terrain_.gridH() - 1);
                const auto& base = terrain_.vertices()[std::size_t(iy * terrain_.gridW() + ix)];
                sandVerts_.push_back({x, terrain_.height(x, z) + h - 0.13f, z, base.nx, base.ny, base.nz, base.sun});
                if (!i || !j || std::max({h, bank.at(i - 1, j), bank.at(i, j - 1), bank.at(i - 1, j - 1)}) <= 0.10f) continue;
                const Uint32 d = Uint32(sandVerts_.size() - 1), b = d - bank.width;
                sandIds_.insert(sandIds_.end(), {b - 1, d - 1, b, b, d - 1, d});
            }
        }
        for (int j = 1; j + 1 < bank.rows; ++j)
            for (int i = 1; i + 1 < bank.width; ++i) {
                if (!bank.at(i, j)) continue;
                const auto a = first + j * bank.width + i;
                const float dx = sandVerts_[a - 1].y - sandVerts_[a + 1].y;
                const float dz = sandVerts_[a - bank.width].y - sandVerts_[a + bank.width].y;
                const Vec3 n = normalize({dx, float(2 * bank.step), dz});
                auto& v = sandVerts_[a];
                v.nx = n.x;
                v.ny = n.y;
                v.nz = n.z;
            }
    });
    if (sandIds_.empty()) return;
    // One small streaming allocation, shared by every worm and both eyes.
    const auto n = Uint32(sandVerts_.size());
    if (sandCapacity_ < n) {
        if (wormSand_.vb) SDL_ReleaseGPUBuffer(dev_, wormSand_.vb);
        if (wormSand_.ib) SDL_ReleaseGPUBuffer(dev_, wormSand_.ib);
        if (sandTB_) SDL_ReleaseGPUTransferBuffer(dev_, sandTB_);
        sandCapacity_ = 0;
        Uint32 capacity = 4096;
        while (capacity < n) capacity *= 2;
        SDL_GPUBufferCreateInfo vb{SDL_GPU_BUFFERUSAGE_VERTEX, Uint32(capacity * sizeof(TerrainVertex)), 0};
        SDL_GPUBufferCreateInfo ib{SDL_GPU_BUFFERUSAGE_INDEX, Uint32(capacity * 6 * sizeof(Uint32)), 0};
        SDL_GPUTransferBufferCreateInfo tb{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, vb.size + ib.size, 0};
        wormSand_.vb = SDL_CreateGPUBuffer(dev_, &vb);
        wormSand_.ib = SDL_CreateGPUBuffer(dev_, &ib);
        sandTB_ = SDL_CreateGPUTransferBuffer(dev_, &tb);
        if (!wormSand_.vb || !wormSand_.ib || !sandTB_) return;
        sandCapacity_ = capacity;
    }
    auto* bytes = static_cast<Uint8*>(SDL_MapGPUTransferBuffer(dev_, sandTB_, true));
    if (!bytes) return;
    const auto vb = Uint32(n * sizeof(TerrainVertex)), ib = Uint32(sandIds_.size() * sizeof(Uint32));
    std::memcpy(bytes, sandVerts_.data(), vb);
    std::memcpy(bytes + vb, sandIds_.data(), ib);
    SDL_UnmapGPUTransferBuffer(dev_, sandTB_);
    SDL_GPUTransferBufferLocation vsrc{sandTB_, 0}, isrc{sandTB_, vb};
    SDL_GPUBufferRegion vdst{wormSand_.vb, 0, vb}, idst{wormSand_.ib, 0, ib};
    SDL_UploadToGPUBuffer(cp, &vsrc, &vdst, true);
    SDL_UploadToGPUBuffer(cp, &isrc, &idst, true);
    wormSand_.count = Uint32(sandIds_.size());
}

void Renderer3D::addCarriedLamps(const Options& o, const sandworm::Strike& strike, const sandworm::Pose& pose, Vec3 root) {
    const auto& u = strike.meal.victim;
    const float power = pose.lampPower(u);
    if (!o.lamps || !o.light || power <= 0 || render::fxHideUnits()) return;
    ModelHook::CarriedHull carried;
    static thread_local std::vector<render::LampMount> mounts;
    mounts.clear();
    const bool model = models_ && models_->carriedHull(terrain_, strike, carried, &mounts);
    if (!model) {
        const float x = u.posX / 65536.f, z = u.posY / 65536.f;
        const Vec3 from = Vec3{x, terrain_.height(x, z), z} - root;
        const Vec3 at = root + pose.carry(from, 6);
        carried.body = pose.hull(at, 6, float(u.facing & 31) * (kPi / 16), 1, false);
    }
    const auto batch = o.lamps->vehicleLamps(u, model ? &mounts : nullptr, o.light->lamps);
    // Lamp coordinates are map x, map y, height. Transform both the mounting
    // point and its original downward aim, even as the vehicle tips past vertical.
    const auto transform = [&](float x, float y, float z, float w) {
        const auto v = carried.body * Vec4{x, z, y, w};
        return Vec3{v.x, v.y, v.z};
    };
    for (auto l : batch.lamps()) {
        const auto at = transform(l.x, l.y, l.z, 1);
        if (pointHidden(at.x, at.z)) continue;
        if (l.kind == render::Lamp::Cone) {
            const float down = (l.z + (l.soft ? 1 : 2)) / (l.reach * (l.soft ? 0.9f : 0.5f));
            const Vec3 aim = normalize(transform(l.dirX, l.dirY, l.dirZ - down, 0));
            l.dirX = aim.x;
            l.dirY = aim.z;
            l.dirZ = aim.y;
            l.worldAim = true;
        }
        l.x = at.x;
        l.y = at.z;
        l.z = at.y - terrain_.height(at.x, at.z);
        l.a *= power;
        l.id = 0x20000000u | ((strike.seed & 0x1fffffu) << 8) | (l.id & 255u);
        carriedLamps_.push_back(l);
    }
    auto* texture = tex(o.lamps->flareTexture());
    if (!texture) return;
    for (const auto& f : batch.flares()) {
        const auto at = transform(f.x, f.y, f.z, 1);
        if (pointHidden(at.x, at.z)) continue;
        const float s = f.size;
        pushBillboard(texture, at, -s, -s, 2 * s, 2 * s, 0, kAdd, f.r, f.g, f.b, f.a * power, 0, f.pull,
                      at.x - s, at.z - s, false);
    }
}

void Renderer3D::addSandworms(const game::World& w, const Options& o) {
    using FX = render::Effects;
    using Grain = sandworm::Grain;
    auto* atlas = tex(o.effects->atlasTexture());
    wormLevels_.nextFrame();
    for (const auto& strike : breaches_.active()) {
        if (strike.age >= sandworm::kDuration) continue;
        const float x = float(strike.meal.x), z = float(strike.meal.y);
        const Vec3 root{x, terrain_.height(x, z), z};
        const Vec3 centre = root + Vec3{0, 40, 0} + strike.dir * 36;
        float sx, sy;
        if (!cam_.project(centre, sx, sy)) continue;
        const float ppu = cam_.pixelsPerUnit(std::max(1.0f, cam_.depthOf(centre) - 80));
        const float margin = 180 * ppu + cullMarginPx_;
        if (sx < -margin || sx > cam_.viewW() + margin || sy < -margin || sy > cam_.viewH() + margin) continue;
        const auto pose = sandworm::pose(strike, strike.age);
        const auto& budget = o.effects->budget();
        // The mesh for its size in real pixels (render3d/model_levels.hpp).
        const LevelView view{cam_.viewW() > 0 && rw_ > 0 ? float(rw_) / float(cam_.viewW()) : 1.0f};
        int level = wormLevels_.pick(strike.seed, LevelMemory::Picture, 2, [](int l) { return l ? 0.9f : 1.8f; }, view.of(ppu));
        if (abTest("full")) level = ppu <= 1.8f;  // (as before 0.0.8)
        if (level == 0 && (o.effects->detail() < 0.7f || breaches_.active().size() > 2)) level = 1;
        const float t = strike.age;
        const auto& u = strike.meal.victim;
        const auto& tp = w.unitTemplate(u);
        if (pose.caught && !tp.isInfantry) addCarriedLamps(o, strike, pose, root);
        const auto start = wormMesh_.v.size();
        wormMesh_.rupture(strike, t, root);
        for (auto k = start; k < wormMesh_.v.size(); ++k) {
            auto& v = wormMesh_.v[k].p;
            const auto h = terrain_.height(v.x, v.z);
            v.y += std::min(h - root.y, 3.0f);
        }
        if (t >= 0 && t < 3.05f) wormMesh_.breach(pose, root, level);
        if (strike.visibleVictim && !tp.isInfantry && t > 1 && t < 1.8f && !render::fxHideUnits()) {
            const int house = std::clamp(render::sideColour(w, u.side), 0, formats::kColourRows - 1);
            const auto c = sprites_.colours()[std::size_t(house)][8];
            const Vec3 paint{float(c & 255) / 255, float((c >> 8) & 255) / 255, float((c >> 16) & 255) / 255};
            wormMesh_.wreckage(strike, t, root, paint, tp.isInfantry);
        }
        // Fallback when no 3D model is installed for the victim, including
        // players who selected sprite infantry in the 3D view.
        if (pose.caught && !render::fxHideUnits() && !(models_ && models_->hasUnitModel(u.type)) &&
            tp.unitArt >= 0 && tp.unitArt < formats::kMaxUnitArt) {
            const float ox = u.posX / 65536.f, oz = u.posY / 65536.f;
            const Vec3 from = Vec3{ox, terrain_.height(ox, oz), oz} - root;
            const Vec3 at = root + pose.carry(from, 6);
            const int dirs = t_.bin.unitArtDirectionFrames[tp.unitArt];
            const int dir = u.animType > 8 ? u.animType - 9 : tp.directionFrames[(u.facing - yawSteps_) & 31];
            const int frame = t_.unitArtFirstFrame[tp.unitArt] + u.animFrame * dirs + dir;
            const float opacity = ((u.flags & game::unit_flags::kCloaked) || u.stealthTimer) ? 0.5f : 1;
            if (const auto* sp = objectSprite(frame, render::sideColour(w, u.side), "unit", u.type, t_.bin.unitNames[u.type]))
                billboard(sp, at.x, at.z, at.y - terrain_.height(at.x, at.z) - 6, -float(sp->frame->x), -float(sp->frame->y),
                          kAlpha, opacity * (1 - pose.swallow), 0, 0, 1, 1, 1, -32 * pose.lift + 114 * pose.swallow);
        }
        if (t <= 0) continue;
        if (blob_) {
            const float weight = std::min({1.0f, t * 5, (sandworm::kDuration - t) * 0.9f});
            groundQuad(blob_, x, z, 63, 63, 0, kAlpha, 0.18f, 0.068f, 0.021f, 0.82f * weight, 0, 0, 1, 1);
            // Without a shadow map, keep the head grounded too.
            if (!o.shadowMap) {
                const auto h = pose.section(0).p;
                const Vec3 q = root + h - sun_ * (h.y / std::max(sun_.y, 0.55f));
                if (h.y > 0 && !pointHidden(q.x, q.z))
                    groundQuad(blob_, q.x, q.z, 67, 55, 0, kAlpha, 0.085f, 0.042f, 0.028f, 0.62f * weight, 0, 0, 1, 1);
            }
        }
        if (FX::hideParticles() || !atlas) continue;
        wormSpray_.sample(strike, t, tp.isInfantry, level == 0 && budget.level() < 0.5f);
        for (auto channel : wormSpray_.arcs) {
            for (int j = 0; j <= channel.n; ++j) {
                auto& v = channel.p[j];
                v.x += x;
                v.y += z;
                v.z += root.y - terrain_.height(v.x, v.y);
            }
            breachArcs_.push_back(channel);
        }
        for (const auto& light : wormSpray_.lights) {
            const auto v = root + light.p;
            const auto c = light.colour;
            breachLights_.push_back({v.x, v.z, v.y - terrain_.height(v.x, v.z), light.reach, c.x, c.y, c.z});
        }
        for (const auto& g : wormSpray_.grains) {
            Vec3 q = root + g.p;
            if (pointHidden(q.x, q.z)) continue;
            const float h = terrain_.height(q.x, q.z);
            const bool dust = g.kind == Grain::Dust || g.kind == Grain::Mist || g.kind == Grain::Puff;
            if (dust) q.y += (h - root.y) * std::clamp(1 - g.p.y / 35, 0.f, 1.f);
            else if (q.y < h) continue;
            const float height = dust ? g.size * budget.sizeMul() : g.size;
            const float alpha = dust ? g.alpha * budget.alphaMul() : g.alpha;
            float width = height, rot = degrees(g.angle);
            Pipe mode = kAlpha;
            auto texture = FX::kSmoke;
            switch (g.kind) {
            case Grain::Sand: texture = FX::kDebris; break;
            case Grain::Glow: texture = FX::kGlow; mode = kAdd; break;
            case Grain::Flame: texture = FX::kFire; mode = kEmit; break;
            case Grain::Mist: texture = FX::kGas; break;
            case Grain::Puff: texture = FX::kGas; break;
            case Grain::Dust: break;
            case Grain::Ember:
            case Grain::Stream: {
                const bool hot = g.kind == Grain::Ember;
                const float dx = dot(g.velocity, cam_.right()), dy = -dot(g.velocity, cam_.up());
                width += std::min(g.size * 5, (hot ? 0.037f : 0.049f) * std::hypot(dx, dy));
                rot = degrees(std::atan2(dy, dx));
                texture = hot ? FX::kStreak : FX::kSmoke;
                if (hot) mode = kAdd;
                break;
            }
            }
            float u0, v0, u1, v1;
            auto* sheet = atlas;
            if (plume_ && (dust || g.kind == Grain::Stream)) {
                const bool falling = g.kind == Grain::Stream;
                const auto cell = falling ? sandworm::kCloudCount - 1 : g.kind == Grain::Puff ? 0 : g.kind == Grain::Mist ? 1 : 2;
                const float inset = 0.5f / sandworm::kCloudSide;
                u0 = (cell + inset) / sandworm::kCloudCount;
                u1 = (cell + 1 - inset) / sandworm::kCloudCount;
                v0 = inset;
                v1 = 1 - inset;
                sheet = plume_;
                if (!falling) rot = 34 * std::sin(g.angle);
            } else {
                FX::texRect(texture, u0, v0, u1, v1);
            }
            // These are airborne grains. The usual offset for a sprite's
            // ground contact would bring the far cloud in front of the mouth.
            if (pushBillboard(sheet, q, -width / 2, -height / 2, width, height, rot, mode, g.rgb.x, g.rgb.y, g.rgb.z,
                              alpha, 0, 0, q.x - width / 2, q.z - height / 2, false, u0, v0, u1, v1))
                insts_.back().anchor = q;
        }
    }
}

}  // namespace d2k::render3d
