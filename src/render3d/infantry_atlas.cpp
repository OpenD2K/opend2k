#include "render3d/infantry_atlas.hpp"

#include "game/world.hpp"
#include "render/frame_probe.hpp"
#include "render/lighting.hpp"
#include "render/map_renderer.hpp"
#include "render/mod_art.hpp"
#include "render/side_colour.hpp"
#include "render3d/gpu.hpp"
#include "render3d/lights.hpp"
#include "render3d/shader_blobs.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::render3d {
namespace {
}  // namespace

std::unique_ptr<InfantryAtlas> InfantryAtlas::create(SDL_Renderer* renderer, const formats::Templates& t,
                                                     const formats::HouseColours& colours, const render::ModArt& mod,
                                                     const std::string& pack, int samples, const std::string& previous) {
    SDL_GPUDevice* dev = gpuDeviceOf(renderer);
    if (!dev || !deviceHasShaders(dev)) return {};
    std::unique_ptr<InfantryAtlas> p(new InfantryAtlas(renderer, dev, t, colours));
    if (!p->init(mod, pack, samples, previous)) return {};
    return p;
}

bool InfantryAtlas::init(const render::ModArt& mod, const std::string& pack, int samples, const std::string& previous) {
    if (!initTargets(samples)) return false;
    ModelRenderer::Wanted wanted;
    const auto& t = models_.t_.bin;
    wanted.units.resize(t.unitCount);
    for (int i = 0; i < t.unitCount; ++i) wanted.units[i] = t.units[i].isInfantry != 0;
    models_.sheet_ = &sheet_;
    models_.setWanted(std::move(wanted));
    models_.setModelKeys(mod.unitKeyName, mod.unitKeyGroup, {}, {});
    models_.setTextureCaps(modelTextureCaps(dev_));
    models_.setPreviousPack(previous);  // (no overlay here: only its soldiers count)
    if (!models_.load(ModelRenderer::Source::Pack, {}, pack)) return false;
    sheet_.rigged.reserve(models_.unitModel_.size());
    for (int mi : models_.unitModel_)
        sheet_.rigged.push_back(std::size_t(mi) < models_.anim_.size() && models_.anim_[std::size_t(mi)].rig);
    int rigs = 0;
    for (const auto& anim : models_.anim_) rigs += bool(anim.rig);
    if (!rigs) return false;
    SDL_Log("Enhanced infantry atlas: %d rigs, %dx MSAA, maximum %dx%d", rigs, samples, 2 * limit_, limit_);
    return true;
}

bool InfantryAtlas::gather(const ModelFrame& f, const render::Camera& cam, int width, int height) {
    auto& m = models_;
    const auto& w = *f.world;
    m.ageFacings();
    m.draws_.clear();
    m.beginPalettes();
    constexpr float span = render::InfantrySheet::span;
    const float margin = span * m.infantryScale_;
    const float farX = cam.x + width / cam.zoom + margin, farY = cam.y + height / cam.zoom + margin;
    for (const auto& side : w.sides())
        for (int i = side.firstUnit; i >= 0; i = side.nextObject(i)) {
            const auto& u = side.units[i];
            // Match the normal ground pass. The separate pass under vehicles keeps the
            // pack's flattened frames. Fidgets and falls use the same rig as the walk.
            if (int(m.draws_.size()) >= render::InfantrySheet::capacity(limit_)) break;
            if (!u.alive || (u.flags & 0x1200140) || !sheet_.supports(u.type, u.animType) ||
                ((u.flags & 4) && u.side != f.playerSide)) continue;
            const int mi = m.unitModel_[std::size_t(u.type)];
            if (std::size_t(mi) >= m.gpu_.size() || !m.gpu_[std::size_t(mi)].body.count) continue;
            const float x = float(u.posX) / 65536.f, y = float(u.posY - u.posZ) / 65536.f;
            if (x < cam.x - margin || x > farX || y < cam.y - margin || y > farY) continue;
            const auto pose = m.unitPose(u, u.type, mi);
            if (!pose.framed || pose.anim < 0 || !std::isfinite(pose.alpha)) continue;
            const auto& map = m.anim_[std::size_t(mi)].frameMap;
            if (!(std::abs(map.anchorX) < span / 2 && std::abs(map.anchorY) < span / 2)) continue;
            // The Enhanced paintings have front-facing cut-outs over the
            // path. Start behind the lintel and walk into daylight. For the
            // three houses follow distance, so a blocked exit stays inside.
            render::InfantrySheet::Door door{};
            if (u.state == game::UnitState::LeavingBuilding && u.animType <= 1 && !u.posZ && u.targetY > 0 &&
                u.targetX == u.blockFromX && (u.targetY == u.blockFromY + 1 || u.targetY == u.blockFromY)) {
                int owner = -1, index = -1;
                const auto* b = w.buildingAt(u.targetX, u.targetY - 1, owner, index);
                if (b && owner == u.side && m.isBarracksType(b->type)) {
                    if (game::looksImperial(*b, w.sides()[std::size_t(owner)].house)) {
                        if (u.targetY == u.blockFromY + 1)
                            door = render::InfantrySheet::leaving(w.gameTicks() - u.bornTick, m.tickPhase_);
                    } else if (u.targetX == b->tileX + 1 && u.targetY == b->tileY + 2)
                        door = render::InfantrySheet::arch(m.rBldName_[std::size_t(b->type)], y, float(b->tileY * 32 + 48));
                }
            }
            // Drive the planted feet by the very same distance as the sheet. No
            // movement is written to the world, even during interpolation or replay.
            auto* motion = [&] {
                if (door.remaining <= 0) return m.easeInfantryYaw(f, u, u.type, mi, pose);
                auto walker = u;
                walker.posY -= int(std::round(door.inset() * 65536.f));
                walker.animType = 1;
                return m.easeInfantryYaw(f, walker, u.type, mi, pose);
            }();
            if (!motion) continue;
            ModelRenderer::Draw d;
            d.model = mi;
            d.tile = int(m.draws_.size());
            // Keep the frame-map hotspot while growing about MapRenderer's foot pivot.
            const Vec3 origin{-map.anchorX, 0, -sheet_.groundZ(map.anchorY + render::MapRenderer::kInfantryFootY)};
            d.bodyM = m.framedPlacement(u, u.type, pose, origin);
            m.poseUnit(d, mi, pose, motion, [](float, float) { return 0.f; });
            const int house = std::clamp(render::sideColour(w, u.side), 0, formats::kColourRows - 1);
            const auto paint = m.colours_[std::size_t(house)][8];
            for (int ch = 0; ch < 3; ++ch) d.house[ch] = float((paint >> (8 * ch)) & 255) / 255;
            // Help the small patches of house paint survive the final filter.
            const float avg = .299f * d.house[0] + .587f * d.house[1] + .114f * d.house[2];
            for (float& channel : d.house) channel = std::clamp(1.13f * (avg + 1.36f * (channel - avg)), .018f, 1.f);
            d.flash = (u.flicker & 2) ? .43f : 0.f;
            m.draws_.push_back(d);
            // Project the same posed point as in 3D, before packing the tile.
            Occupant id{u.side, u.index, door, {}};
            const auto& rig = m.anim_[std::size_t(mi)].rig;
            const auto key = std::uint32_t(u.side) << 16 | std::uint32_t(u.index);
            Vec3 tip;
            if (rig && rig->effectPoint(*motion, key ^ u.bornTick, tip)) {
                const Vec4 p = d.bodyM * Vec4{tip.x, tip.y, tip.z, 1};
                id.tip = sheet_.project(p.x, p.y, p.z, m.infantryScale_, render::MapRenderer::kInfantryFootY, door);
            }
            units_.push_back(id);
        }
    if (!sheet_.layout(int(m.draws_.size()), cam.zoom * m.infantryScale_, limit_)) return false;
    for (auto& d : m.draws_) {
        const auto id = units_[std::size_t(d.tile)];
        // Composite fades once in MapRenderer, including the ground shadow.
        sheet_.assign(id.side, id.index, d.tile, std::clamp(d.alpha, 0.f, 1.f), id.door, id.tip);
        d.alpha = 1;
        d.bodyM.m[12] += (float(d.tile % sheet_.grid) + .5f) * span;
        d.bodyM.m[14] += (float(d.tile / sheet_.grid) + render::InfantrySheet::foot) * span / sheet_.sine;
        d.turretM = d.bodyM;
        m.chooseSoldierLevel(d, float(sheet_.pitch) / span);
    }
    m.sortDraws();
    return true;
}

const render::InfantrySheet* InfantryAtlas::prepare(const game::World& world, const render::Camera& cam, int width,
                                                     int height, int playerSide, float scale, float phase, float dt,
                                                     const render::SpriteShadowWarp& shadows) {
    if (failed_ || cam.zoom <= 0 || width <= 0 || height <= 0) return nullptr;
    render::FrameProbe::Scope timer("infantry2d");
    ModelFrame f;
    PointLightsU lights;
    frame(f, lights, world, playerSide, phase, dt);
    models_.setInfantryScale(scale);
    if (gpuDeviceLost() || !models_.ensurePipelines(dev_, f) || !models_.upload(dev_)) {
        SDL_Log("Enhanced infantry: model upload unavailable, using pack frames");
        failed_ = true;
        return nullptr;
    }
    units_.clear();
    if (!gather(f, cam, width, height)) return nullptr;
    return renderTiles(f, sheet_, shadows) ? &sheet_ : nullptr;
}

}  // namespace d2k::render3d
