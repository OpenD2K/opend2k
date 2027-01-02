#include "render3d/machinery_atlas.hpp"

#include "game/world.hpp"
#include "render/frame_probe.hpp"
#include "render/map_renderer.hpp"
#include "render/mod_art.hpp"
#include "render3d/gpu.hpp"
#include "render3d/shader_blobs.hpp"

namespace d2k::render3d {

std::unique_ptr<MachineryAtlas> MachineryAtlas::create(SDL_Renderer* renderer, const formats::Templates& t,
                                                        const formats::HouseColours& colours, const render::ModArt& mod,
                                                        const std::string& pack, const std::string& overlay, int samples,
                                                        const std::string& previous, float zoom) {
    auto* dev = gpuDeviceOf(renderer);
    if (!dev || !deviceHasShaders(dev) || overlay.empty()) return {};
    std::unique_ptr<MachineryAtlas> atlas(new MachineryAtlas(renderer, dev, t, colours));
    // Spend the desktop budget on the resolution of the panels and
    // wheel treads. The sheet includes a second half for ground shadows.
    atlas->limit_ = 2048;
    if (!atlas->initTargets(std::min(samples, 2))) return {};
    auto& models = atlas->models_;
    models.sheet_ = &atlas->sheet_;
    models.machineryOnly_ = true;
    models.setModelKeys(mod.unitKeyName, mod.unitKeyGroup, mod.buildingKeyName, mod.buildingKeyGroup);
    models.setOverlayPack(overlay);
    models.setPreviousPack(previous);
    models.setTextureCaps(modelTextureCaps(dev));
    models.setTextureZoom(zoom);
    models.setWanted({});  // read only models that actually enter the game
    if (!models.load(ModelRenderer::Source::Pack, {}, pack)) return {};
    SDL_Log("Enhanced vehicles and workshops ready (sheet up to %dx%d)", 2 * atlas->limit_, atlas->limit_);
    return atlas;
}

const render::MachinerySheet* MachineryAtlas::prepare(const game::World& world, const render::Camera& cam, int width,
                                                       int height, int playerSide, float phase, float dt, float lamps,
                                                       bool shroud, bool paused, const render::SpriteShadowWarp& shadows,
                                                       const render::VehicleMotion* motion, const render::SmoothDrive* drive,
                                                       const render::Effects* fx, const render::EffectAnchors* fallback,
                                                       const sandworm::Sequence* breaches) {
    if (failed_ || cam.zoom <= 0 || width <= 0 || height <= 0) return nullptr;
    render::FrameProbe::Scope timer("machinery2d");
    fallback_ = fallback;
    ModelFrame f;
    PointLightsU lights;
    frame(f, lights, world, playerSide, phase, paused ? 0.f : dt);
    f.mapView = {cam.x, cam.y, cam.x + width / cam.zoom, cam.y + height / cam.zoom, cam.zoom};
    f.terrain = &flat_;
    f.breaches = breaches;
    f.shroudOn = shroud;
    f.lamps = lamps;
    f.paused = paused;
    f.buildingLife = fx != nullptr;
    f.time += double(phase) / 20.;
    welds_.clear();
    f.welds = &welds_;
    models_.setVehicleMotion(motion);
    models_.setSmoothDrive(drive);
    models_.setEffects(fx);
    // What is there at the start is read at once (the game waits anyway), the rest in the background.
    if (!models_.streaming_) models_.loadPending(world, breaches, shroud);
    if (gpuDeviceLost() || !models_.ensurePipelines(dev_, f) || (!models_.models_.empty() && !models_.upload(dev_))) {
        SDL_Log("Enhanced vehicles: model upload unavailable, using pack frames");
        failed_ = true;
        return nullptr;
    }
    if (streaming_) {
        models_.setStreaming(true);
        models_.stream(world, breaches, shroud);
        models_.sharpen(f);
    }
    if (models_.models_.empty()) return nullptr;
    if (!gather(f)) {
        if (sparks_ && sparks_->count()) sparks_->reset();
        return nullptr;
    }
    return renderTiles(f, sheet_, shadows) ? &sheet_ : nullptr;
}

bool MachineryAtlas::gather(const ModelFrame& f) {
    auto& m = models_;
    const auto& world = *f.world;
    m.draws_.clear();
    m.beginPalettes();
    m.levelMemory_.nextFrame();
    m.collect(f);

    // All parts emitted by factoryDraw precede their workshop, in one
    // contiguous group. Reserve tiles for the buildings before the units.
    sheet_.slots.clear();
    poses_.clear();
    for (std::size_t i = 0; i < m.draws_.size(); ++i) {
        const auto& d = m.draws_[i];
        if (d.tile < 0) return false;  // a draw without a map owner cannot be placed on the sheet
        if (i + 1 < m.draws_.size() && m.draws_[i + 1].tile == d.tile) continue;
        const int side = d.tile >> 16, id = d.tile & 0xffff;
        const auto& owner = world.sides()[side];
        auto& slot = sheet_.slots[d.tile];
        slot.cells = d.tileCells;
        if (d.tileCells > 1) {
            slot.x = d.bodyM.m[12];
            slot.ground = d.bodyM.m[14];
            const auto& b = owner.buildings[id];
            const auto& bt = m.t_.bin.buildings[b.type];
            const bool pad = bt.specialBehavior == game::building_behaviour::kRepairPad;
            // Keep the exit on the same square as the first frame of the
            // real vehicle. Only the local geometry is foreshortened.
            const float door = pad ? slot.ground : 32.f * (b.tileY + bt.exitPoint1Y) + 16.f;
            slot.y = slot.ground + (door - slot.ground) * (1 - sheet_.sine) + 3.5f;
            slot.iconY = sheet_.project(slot, slot.ground, .5f * m.gpu_[d.model].top);
        } else {
            const auto& u = owner.units[id];
            slot.pose = int(poses_.size());
            poses_.push_back({d.model, d.bodyM, d.turretM});
            slot.x = float(u.posX) / 65536.f;
            slot.ground = float(u.posY) / 65536.f;
            slot.y = slot.ground + std::clamp(m.gpu_[d.model].top * .30f, 2.8f, 5.f);
            slot.alpha = d.alpha;
        }
    }

    for (auto& [key, slot] : sheet_.slots) {
        if (slot.cells > 1) continue;
        const auto& u = world.sides()[key >> 16].units[key & 0xffff];
        int bs = -1, bi = -1;
        if (world.buildingAt(u.blockFromX, u.blockFromY, bs, bi)) {
            const auto* host = sheet_.find(bs, bi);
            if (host && host->cells > 1) {
                slot.host = Sheet::key(bs, bi);
                const auto& b = world.sides()[bs].buildings[bi];
                const auto& bt = m.t_.bin.buildings[b.type];
                const float dx = slot.x - (32 * (b.tileX + bt.exitPoint1X) + 16);
                const float dy = slot.ground - (32 * (b.tileY + bt.exitPoint1Y) + 16);
                sheet_.align(slot, *host, std::hypot(dx, dy));
            }
        }
    }
    const auto& view = f.mapView;
    // Keep an airborne vehicle on its own tile. Its original workshop and
    // ground unit (if either still exists) have no ownership of this pose.
    if (f.breaches && !render::fxHideUnits()) {
        int index = 0;
        for (const auto& strike : f.breaches->active()) {
            const int key = Sheet::key(Sheet::kPrey, index++);
            const auto& meal = strike.meal;
            if (!strike.visibleVictim || world.unitTemplate(meal.victim).isInfantry ||
                meal.x < view.left - 230 || meal.y < view.top - 230 ||
                meal.x > view.right + 230 || meal.y > view.bottom + 230) continue;
            const auto count = m.draws_.size();
            Vec3 centre;
            m.addSwallowed(f, strike, &centre);
            if (m.draws_.size() == count) continue;
            auto& d = m.draws_.back();
            d.tile = key;
            auto& slot = sheet_.slots[key];
            slot.x = centre.x;
            slot.ground = centre.z;
            slot.y = meal.y + (centre.z - meal.y) * sheet_.sine;
            slot.lift = centre.y;
            slot.alpha = d.alpha;
            slot.pose = int(poses_.size());
            poses_.push_back({d.model, d.bodyM, d.turretM});
        }
    }
    m.noteTextureNeed(f);
    const auto before = sheet_.slots.size();
    if (!sheet_.arrange(view.zoom, limit_, (view.left + view.right) * .5f, (view.top + view.bottom) * .5f)) return false;
    if (sheet_.slots.size() != before)
        std::erase_if(m.draws_, [&](const auto& draw) { return !sheet_.slots.contains(draw.tile); });

    shifts_.clear();
    shiftTile_.clear();
    for (auto& d : m.draws_) {
        auto slot = sheet_.slots.at(d.tile);
        float south = slot.ground;
        if (d.tileCells == 1) d.alpha = slot.meshAlpha();
        if (slot.host >= 0) {
            const auto& host = sheet_.slots.at(slot.host);
            // The map's ground has equal X/Y scale. Translate the pose in
            // the host's tile to keep its projected centre on the unit.
            south = slot.ground - sheet_.groundZ(slot.y - host.y);
            slot = host;
        }
        const float span = sheet_.cellSpan;
        const float x = (float(slot.tile % sheet_.grid) + .5f * slot.cells) * span - slot.x;
        const float z = sheet_.groundZ((float(slot.tile / sheet_.grid) + .5f * slot.cells) * span) - south;
        if (d.tileCells > 1) {
            const auto key = std::uint32_t((d.tile >> 16) * game::kMaxObjectsUnlimited + (d.tile & 0xffff));
            shifts_[key] = {x, 0, z};
            shiftTile_[key] = slot.tile;
        }
        for (auto* matrix : {&d.bodyM, &d.turretM, &d.shadowM}) {
            matrix->m[12] += x;
            matrix->m[13] -= slot.lift;
            matrix->m[14] += z;
        }
        d.plane[3] -= slot.lift;
        d.tile = slot.tile;
        d.tileCells = slot.cells;
    }
    m.sortDraws();
    return true;
}

// Welding lives in the same colour and depth targets as the gate and the
// vehicle. A flash behind a jamb can still light the floor in front of it.
void MachineryAtlas::prepareEffects(SDL_GPUCommandBuffer* cmd, ModelFrame& f, PointLightsU& lights) {
    if (!triedSparks_ && !welds_.empty()) {
        triedSparks_ = true;
        sparks_ = CinematicFx::create(dev_, f.colorFormat, f.depthFormat, f.samples);
    }
    if (!sparks_) return;
    auto& contacts = sparks_->welds();
    contacts.clear();
    for (auto weld : welds_) {
        const auto it = shifts_.find(weld.lamp ? weld.key : weld.key / 2);
        if (it == shifts_.end()) continue;
        weld.point += it->second;
        weld.tip += it->second;
        contacts.push_back(weld);
    }
    sparks_->advanceWorkshops(f.frameDt, shifts_);
    camera_.viewProj = f.viewProj;
    camera_.eye = f.eye;
    camera_.right = {1, 0, 0};
    camera_.up = {0, sheet_.cosine, -sheet_.sine};
    camera_.forward = {0, -sheet_.sine, -sheet_.cosine};
    camera_.sun = f.sun;
    camera_.fogStart = f.fogStart;
    camera_.fogEnd = f.fogEnd;
    sparks_->prepare(cmd, camera_, nullptr, flat_, [](float, float) { return false; });
    workLights_.clear();
    for (const auto& l : sparks_->workshopLights()) {
        GridLight bulb{{l.x, l.z, l.y, l.radius}, {l.r, l.g, l.b, 0}};
        bulb.boundSphere();
        workLights_.push_back(bulb);
    }
    if (workLights_.empty()) return;
    grid_.build(workLights_);
    if (!buffer_.buffer() && !buffer_.init(dev_, std::uint32_t(kLightBufferVec4) * 16u)) return;
    buffer_.upload(cmd, grid_.words.data(), std::uint32_t(grid_.words.size() * 4));
    if ((f.lightGrid = buffer_.buffer())) grid_.place(lights);
}

void MachineryAtlas::moveEffects(const std::vector<int>& to, const render::ModelSheet& sheet, const render::ModelSheet& bench) {
    for (const auto& [key, tile] : shiftTile_) {
        const int at = std::size_t(tile) < to.size() ? to[std::size_t(tile)] : -1;
        if (at < 0) {
            shifts_.erase(key);
            continue;
        }
        auto& by = shifts_[key];
        by.x += float(at % bench.grid - tile % sheet.grid) * sheet.cellSpan;
        by.z += sheet.groundZ(float(at / bench.grid - tile / sheet.grid) * sheet.cellSpan);
    }
}

void MachineryAtlas::drawEffects(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd) {
    if (sparks_) sparks_->draw(pass, cmd, camera_);
}

void MachineryAtlas::project(const Sheet::Slot& slot, std::vector<render::EffectAnchor>& out) const {
    for (const auto& a : points_)
        out.push_back({a.pos.x, sheet_.project(slot, a.pos.z), a.pos.y * sheet_.cosine, a.size,
                       a.fwd.x, a.fwd.z * sheet_.sine, a.fwd.y * sheet_.cosine});
}

bool MachineryAtlas::unitAnchors(const game::World& w, int side, int id, std::string_view prefix,
                                 std::vector<render::EffectAnchor>& out) const {
    if (const auto* slot = sheet_.find(side, id); slot && slot->pose >= 0) {
        // The effects clock can advance the visual facing after this pass.
        // Sample the transforms used for this image, including a service lift.
        const auto& pose = poses_[slot->pose];
        out.clear();
        points_.clear();
        models_.posedAnchors(pose.model, pose.body, pose.turret, prefix, points_);
        if (points_.empty()) return false;
        project(*slot, out);
        return true;
    }
    return fallback_ && fallback_->unitAnchors(w, side, id, prefix, out);
}

bool MachineryAtlas::buildingAnchors(const game::World& w, int side, int id, std::string_view prefix,
                                     std::vector<render::EffectAnchor>& out) const {
    if (const auto* slot = sheet_.find(side, id)) {
        if (prefix.starts_with("fx_weld")) return false;  // the arms supply live contacts
        points_.clear();
        if (!models_.buildingAnchors(w, flat_, side, id, prefix, points_)) return false;
        project(*slot, out);
        return true;
    }
    return fallback_ && fallback_->buildingAnchors(w, side, id, prefix, out);
}

bool MachineryAtlas::buildingSurface(const game::World& w, int side, int id, float& x, float& y, float& z) const {
    if (const auto* slot = sheet_.find(side, id)) {
        if (!models_.buildingSurface(w, flat_, side, id, x, y, z)) return false;
        y = sheet_.project(*slot, y);
        z *= sheet_.cosine;
        return true;
    }
    return fallback_ && fallback_->buildingSurface(w, side, id, x, y, z);
}

}  // namespace d2k::render3d
