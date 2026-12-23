// Visible vehicle production in 3D Reimagined. The order and eventual unit stay
// entirely in World. The work in progress is a short-lived draw in the building.
#include "render3d/models.hpp"

#include "game/world.hpp"
#include "render3d/model_anim.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace d2k::render3d {
namespace {

Mat4 at(Vec3 p) {
    Mat4 m;
    m.m[12] = p.x;
    m.m[13] = p.y;
    m.m[14] = p.z;
    return m;
}
Vec3 point(const Mat4& basis, Vec3 p) {
    const auto v = basis * Vec4{p.x, p.y, p.z, 1};
    return {v.x, v.y, v.z};
}
float ease(float p) {
    p = std::clamp(p, 0.f, 1.f);
    return p * p * (3.f - 2.f * p);
}
int slot(int side, int index) { return side * game::kMaxObjectsUnlimited + index; }

bool maySeeOrder(const game::World& w, int side) {
    const int viewer = w.viewSide();
    return viewer == side || (!w.diplomacy(viewer, side) && !w.diplomacy(side, viewer));
}

}  // namespace

void ModelRenderer::uploadFactory(int mi, const GpuModel& g, bool unit, std::vector<std::uint32_t>& idx) {
    const auto& m = models_[std::size_t(mi)];
    const auto& bin = t_.bin;
    if (unit) {
        for (int type = 0; type < bin.unitCount && type < int(unitModel_.size()); ++type) {
            const auto& u = bin.units[type];
            if (u.isInfantry || (unitModel_[type] != mi && !(type == empTank_.type && mi == empTank_.model))) continue;
            const auto group = u.prereq1BuildingGroup;
            if (group < 0 || (group != bin.groupIds[game::group_ids::kHeavyFactoryQueue] &&
                              group != bin.groupIds[game::group_ids::kLightFactoryQueue])) continue;
            auto& kit = modules_[mi];
            kit[0] = factory::layouts({{{&m.body, g.body.first}, {&m.house, g.house.first, g.houseOnTurret},
                                           {&m.turret, g.turret.first, true}}}, idx);
            if (g.ownLevels) {  // the level for about 1.6 px per world px, in the same steps
                const auto& l = m.levels[std::size_t(workshopLevel(g))];
                formats::MeshPart soup[2];
                for (int k = 0; k < 2; ++k)
                    for (const std::uint32_t i : k ? l.turret : l.body) {
                        const std::uint32_t from = l.corners[i].from;
                        soup[k].tris.push_back((from & formats::Model3D::Level::kTurret ? m.turret : m.body).tris[from & ~formats::Model3D::Level::kTurret]);
                    }
                const auto& r = g.levels[std::size_t(workshopLevel(g))];
                kit[1] = factory::layouts({{{&soup[0], r.body.first}, {}, {&soup[1], r.turret.first, true}}}, idx);
                factory::matchDelivery(kit[0].split, kit[1].split);
            } else if (g.hasLod) {
                kit[1] = factory::layouts({{{&m.lodBody, g.lodBody.first}, {&m.lodHouse, g.lodHouse.first, g.houseOnTurret},
                                               {&m.lodTurret, g.lodTurret.first, true}}}, idx);
                factory::matchDelivery(kit[0].split, kit[1].split);
            }
            if (kit[0].solid.width <= 0) modules_.erase(mi);
            break;
        }
        return;
    }
    if (m.skeleton.empty() || !isBuildingModel(mi)) return;
    constexpr const char* names[] = {
        "bay_car_l", "bay_arm_l", "bay_link_l", "bay_wrist_l", "bay_jaw0_l", "bay_jaw1_l",
        "bay_car_r", "bay_arm_r", "bay_link_r", "bay_wrist_r", "bay_jaw0_r", "bay_jaw1_r",
        "bay_visor", "bay_header", "bay_jamb_l", "bay_jamb_r", "bay_lift", "bay_jacks", "bay_hoist", "bay_cables",
        "bay_return_l", "bay_return_r", "bay_pier_l", "bay_stop_l",
        "bay_apron", "bay_floor_l", "bay_floor_r", "bay_rack_l", "bay_rack_r"
    };
    BayRig rig;
    const auto& nodes = m.skeleton.nodes;
    std::vector<float> world;
    auto jointAt = [&](const char* name, BayRig::Joint& joint, bool optional = false) {
        auto found = std::find_if(nodes.begin(), nodes.end(), [&](const auto& n) { return n.name == name; });
        if (found == nodes.end()) return optional;
        if (world.empty()) restWorld(m.skeleton, world);
        joint.node = int(found - nodes.begin());
        if (joint.node >= 255) return false;
        float transform[16];
        mat4Mul(m.skeleton.place, &world[16 * joint.node], transform);
        joint.pivot = {transform[12], transform[13], transform[14]};
        return true;
    };
    if (std::any_of(nodes.begin(), nodes.end(), [](const auto& n) { return n.name == "svc_yoke_l"; })) {
        constexpr const char* parts[] = {
            "svc_yoke_l", "svc_boom_l", "svc_link_l", "svc_probe_l", "svc_a_l", "svc_b_l",
            "svc_yoke_r", "svc_boom_r", "svc_link_r", "svc_probe_r", "svc_a_r", "svc_b_r"
        };
        ServiceRig service;
        static_assert(std::size(parts) == std::tuple_size_v<decltype(service.nodes)>);
        for (std::size_t i = 0; i < service.nodes.size(); ++i) {
            if (!jointAt(parts[i], rig.joints[i])) return;
            service.nodes[i] = rig.joints[i].node;
        }
        for (int side = 0; side < 2; ++side) {
            const auto* j = rig.joints.data() + side * 6;
            const auto arm = repair::mount(j[1].pivot, j[2].pivot, j[3].pivot);
            if (!arm) return;
            service.arms[side] = *arm;
        }
        constexpr const char* fixtures[] = {
            "svc_lamp_w", "svc_lamp_n", "svc_lamp_e", "svc_lamp_s",
            "svc_rail_l", "svc_rail_r", "anemometer", "vane"
        };
        static_assert(std::size(fixtures) == std::tuple_size_v<decltype(service.fixtures)>);
        for (std::size_t i = 0; i < service.fixtures.size(); ++i)
            if (!jointAt(fixtures[i], service.fixtures[i])) return;
        serviceRigs_[mi] = service;
        return;
    }
    const bool shutter = std::any_of(nodes.begin(), nodes.end(), [](const auto& n) { return n.name == "bay_visor"; });
    static_assert(std::size(names) == std::tuple_size_v<decltype(rig.joints)>);
    for (std::size_t i = 0; i < rig.joints.size(); ++i) {
        if (!shutter && ((i >= 12 && i < 16) || (i >= 20 && i < 24))) continue;
        // The travelling pier, apron, light hoist and sliding floor are optional.
        if (!jointAt(names[i], rig.joints[i], i >= 22 || (!shutter && i >= 18))) return;
    }
    rig.heavy = rig.joints[12].node >= 0;
    workshop_[mi] = rig;
}

bool ModelRenderer::equipped(const game::World& w, const game::Building& b) const {
    const int mi = modelOf(b);
    return maySeeOrder(w, b.side) && (workshop_.contains(mi) || serviceRigs_.contains(mi));
}

void ModelRenderer::beginFactories(const ModelFrame& f) {
    static const bool off = std::getenv("D2K_FACTORY_OFF") != nullptr;
    const auto& w = *f.world;
    const bool active = !off && f.buildingLife && !lifeOff_ && !animOff_ && (!workshop_.empty() || !serviceRigs_.empty());
    orders_.clear();
    if (!active || factoryWorld_ != &w || w.gameTicks() < factoryTick_) {
        bays_.clear();
        serviceBays_.clear();
        serviceOffsets_.clear();
        departures_.clear();
        factoryWorld_ = active ? &w : nullptr;
        if (!active) return;
    }
    ++factoryFrame_;
    factoryTick_ = w.gameTicks();
    serviceOffsets_.clear();
    std::erase_if(serviceBays_, [&](const auto& entry) { return entry.second.last + 1 != factoryFrame_; });
    std::erase_if(bays_, [&](const auto& entry) { return entry.second.last + 1 != factoryFrame_; });
    std::erase_if(departures_, [&](const auto& entry) {
        const auto& side = w.sides()[entry.first / game::kMaxObjectsUnlimited];
        const auto& u = side.units[entry.first % game::kMaxObjectsUnlimited];
        const auto& d = entry.second;
        if (!u.alive || u.type != d.type || d.born != u.bornTick || (u.flags & game::unit_flags::kCarried)) return true;
        if (u.state == game::UnitState::LeavingBuilding) return false;
        return !d.wide || std::abs(u.posX / 65536.f - d.origin.x) >= 96 || std::abs(u.posY / 65536.f - d.origin.z) >= 96;
    });
    if (workshop_.empty()) return;
    // The active production slots alone contain work in progress. Waiting runs,
    // infinite repeats and Starport orders never create extra vehicles.
    for (const auto& side : w.sides()) {
        if (!maySeeOrder(w, side.id)) continue;
        auto expose = [&](const game::ProductionSlot& q, int factory) {
            if (q.type < 0 || q.type >= int(unitModel_.size()) || !modules_.contains(unitModelFor(q.type, side.id))) return;
            const auto* b = factory == game::kNoIndex ? w.unitProducer(side.id, q.type) : &side.buildings[factory];
            if (!b || !workshop_.contains(modelOf(*b))) return;
            orders_[slot(b->side, b->index)] = {q.type, float(q.progress) / game::kBuildDone, q.onHold};
        };
        for (const auto& q : side.unitQueue) expose(q, game::kNoIndex);
        for (const auto& line : w.factoryLines(side.id)) expose(line.head, line.factory);
    }
}

// Match only vehicles the renderer has actually drawn to visible, friendly
// pads. Keep the last contact positions while a departing vehicle clears.
void ModelRenderer::sampleServices(std::size_t firstModel) {
    for (int type = 0; type < t_.bin.unitCount && type < int(unitModel_.size()); ++type) {
        if (t_.bin.units[type].isInfantry) continue;
        auto sample = [&](int mi) {
            if (mi < int(firstModel) || mi >= int(gpu_.size()) || surfaces_.contains(mi)) return;
            const auto& m = models_[mi];
            auto& surface = surfaces_[mi];
            surface[0] = repair::sample(m.body, m.houseOnTurret ? nullptr : &m.house);
            if (gpu_[mi].hasLod)
                surface[1] = repair::sample(m.lodBody, m.houseOnTurret ? nullptr : &m.lodHouse);
        };
        sample(unitModel_[type]);
        if (type == empTank_.type) sample(empTank_.model);
    }
}

void ModelRenderer::servicePad(const ModelFrame& f, const game::Building& b, const Draw& d) {
    const auto& w = *f.world;
    if (!factoryWorld_ || !maySeeOrder(w, b.side)) return;
    const auto& bt = t_.bin.buildings[b.type];
    if (bt.specialBehavior != game::building_behaviour::kRepairPad) return;
    const int x = b.tileX + bt.exitPoint1X, y = b.tileY + bt.exitPoint1Y;
    if (!w.inBounds(x, y) || (f.shroudOn && (w.cell(x, y).shroud & 15) == 1)) return;
    auto& bay = serviceBays_[slot(b.side, b.index)];
    if (bay.model != d.model || bay.added != b.timeAdded) bay = {};
    bay.added = b.timeAdded;
    bay.last = factoryFrame_;
    bay.model = d.model;
    bay.palette = d.palette;
    bay.origin = {d.bodyM.m[12], d.bodyM.m[13], d.bodyM.m[14]};
    bay.visit = {};
    bay.request.fill(0);
    bay.traffic.clear();
}

// The visitors must see each other's position before drawing any unit.
// Apply the same offset to the body, shadows, model picking and anchors.
void ModelRenderer::serviceTraffic(const ModelFrame& f) {
    for (const auto& side : f.world->sides()) {
        if (!maySeeOrder(*f.world, side.id)) continue;
        for (int i = side.firstUnit; i >= 0; i = side.nextObject(i)) {
            const auto& u = side.units[i];
            if (!u.alive || u.repairPadIndex == game::kNoIndex || (u.flags & 0x200140) || u.type < 0 ||
                u.type >= int(unitModel_.size()) || u.state == game::UnitState::Dead) continue;
            const auto found = serviceBays_.find(slot(u.side, u.repairPadIndex));
            if (found == serviceBays_.end() || found->second.last != factoryFrame_) continue;
            auto& bay = found->second;
            const float x = u.posX / 65536.f, z = u.posY / 65536.f;
            const Vec3 delta{x - bay.origin.x, 0, z - bay.origin.z};
            if (dot(delta, delta) >= 100 * 100) continue;
            const int cx = int(std::floor(x / 32)), cy = int(std::floor(z / 32));
            if (!f.world->inBounds(cx, cy) || (f.shroudOn && (f.world->cell(cx, cy).shroud & 15) == 1)) continue;
            const auto skin = surfaces_.find(unitModelFor(u.type, u.side));
            if (skin == surfaces_.end() || !skin->second[0].valid) continue;
            bay.traffic.push_back({delta, skin->second[0].radius, i});
        }
    }
    for (auto& [id, bay] : serviceBays_) {
        if (bay.last != factoryFrame_ || bay.traffic.size() < 2) continue;
        repair::separate(bay.traffic);
        const auto& side = f.world->sides()[id / game::kMaxObjectsUnlimited];
        for (auto& car : bay.traffic) {
            const auto& u = side.units[car.index];
            const int key = slot(u.side, u.index);
            if (dot(car.shift, car.shift) > 0) serviceOffsets_[key] = {u.bornTick, car.shift};
        }
    }
}

void ModelRenderer::serviceUnit(const game::World& w, const game::Unit& u, const Draw& d) {
    if (u.flags & game::unit_flags::kCarried) return;
    for (auto& [id, bay] : serviceBays_) {
        if (bay.last != factoryFrame_ || std::abs(d.bodyM.m[12] - bay.origin.x) >= 100 ||
            std::abs(d.bodyM.m[14] - bay.origin.z) >= 100) continue;
        const auto model = surfaces_.find(d.model);
        const auto* skin = model == surfaces_.end() ? nullptr : &model->second[d.lod ? 1 : 0];
        if (skin && !skin->valid) skin = nullptr;
        const auto& rig = serviceRigs_.at(bay.model);
        const auto body = at(bay.origin * -1.f) * d.bodyM;
        const float scale = rig.arms[0].scale;
        auto lower = [&](int station, Vec3 centre, float radius) {
            radius *= scale;
            const Vec3 delta{centre.x - body.m[12], 0, centre.z - body.m[14]};
            if (dot(delta, delta) > 65 * 65) return;
            const float need = skin ? skin->retract(body, centre, radius) : 1 - ease((length(delta) - radius - 4) / 14);
            // Once parked, keep only the steps physically under the unit
            // stowed. Don't leave a neighbouring machine half underground.
            const float clear = u.posSteps == 0 ? (need > .965f ? 1.f : 0.f) : need;
            bay.request[station] = std::max(bay.request[station], clear);
        };
        for (int i = 0; i < 4; ++i) lower(i, rig.fixtures[i].pivot, i == 1 ? 8.6f : 4.f);
        lower(1, rig.fixtures[6].pivot, 5.2f);  // the weather mast descends with the north signal
        for (int i = 0; i < 2; ++i) {
            const auto& arm = rig.arms[i];
            for (float distance : {-3.f, 4.f, 11.f, 18.f})
                lower(i + 4, arm.base + arm.tangent * (distance * scale), 5.f);
        }
        // An idle vehicle on the adjacent exit square still keeps a post
        // down, but only a stationary vehicle being serviced can move the arms.
        if (!skin || u.state != game::UnitState::Repairing || u.posSteps != 0) continue;
        int side, index;
        if (!w.buildingAt(u.blockFromX, u.blockFromY, side, index) || u.side != side || slot(side, index) != id)
            continue;
        bay.visit = {u.index, u.bornTick, u.health, int(t_.bin.units[u.type].hitPoints)};
        for (int i = 0; i < 2; ++i) bay.targets[i] = skin->targets(body, rig.arms[i].base, scale);
    }
}

namespace {
float recess(int i, float scale) {
    return scale * (i >= 4 ? 17.8f : i == 1 ? 17.2f : 9.5f);
}
}  // namespace

bool ModelRenderer::serviceLamp(const game::Building& b, int model, std::string_view name, Vec4& point) const {
    const auto it = serviceBays_.find(slot(b.side, b.index));
    if (it == serviceBays_.end() || it->second.model != model || it->second.last != factoryFrame_) return true;
    const auto& rig = serviceRigs_.at(model);
    const float s = rig.arms[0].scale;
    int i;
    if (name == "fx_beacon_0") i = 1;
    else if (name == "fx_light_0") i = 5;
    else if (name.size() == 9 && name.starts_with("fx_work_") && name[8] >= '0' && name[8] <= '3') {
        i = name[8] - '0';
        const Vec3 v = rig.fixtures[i].pivot;
        point = {v.x, v.y + s * (i == 1 ? 4.7f : 2.8f), v.z, 1};
    } else return true;
    const float lower = it->second.lower[i];
    point.y -= (i >= 4 ? repair::rail(lower).drop : lower) * recess(i, s);
    return point.y > s * 2.7f;
}

void ModelRenderer::finishServices(const ModelFrame& f) {
    const float dt = f.paused ? 0.f : std::clamp(f.frameDt, 0.f, .1f);
    for (auto& [id, bay] : serviceBays_) {
        if (bay.last != factoryFrame_) continue;
        bay.cycle.update(bay.visit, factoryTick_, dt);
        const auto& rig = serviceRigs_.at(bay.model);
        auto palette = [&](int node) -> float* {
            const auto base = std::size_t(bay.palette + node) * 16;
            return base + 16 <= paletteData_.size() ? &paletteData_[base] : nullptr;
        };
        for (int i = 0; i < 6; ++i)
            bay.lower[i] = std::max(bay.request[i], bay.lower[i] - 3.8f * dt);
        for (int i = 0; i < 8; ++i) {
            const int rack = i < 6 ? i : 1;
            const float drop = rack >= 4 ? repair::rail(bay.lower[rack]).drop : bay.lower[rack];
            if (auto* m = palette(rig.fixtures[i].node))
                m[13] -= drop * recess(rack, rig.arms[0].scale);
        }
        for (int i = 0; i < 2; ++i) {
            const auto& arm = rig.arms[i];
            const auto rail = repair::rail(bay.lower[4 + i]);
            const float drop = rail.drop * recess(4 + i, arm.scale);
            auto cycle = bay.cycle;
            cycle.travel *= rail.extension;
            if (cycle.travel <= 0 && !drop) continue;
            const auto p = repair::pose(arm, cycle, bay.targets[i], i);
            for (std::size_t j = 0; j < p.transforms.size(); ++j) {
                if (auto* m = palette(rig.nodes[i * 6 + j])) {
                    std::copy_n(p.transforms[j].m, 16, m);
                    m[13] -= drop;
                }
            }
            if (f.welds && p.arc > .001f && !drop)
                f.welds->push_back({bay.origin + p.contact, bay.origin + p.tip, p.outward, p.arc, arm.scale,
                                    bay.origin.y + 2.6f * arm.scale, std::uint32_t(id * 2 + i), bay.cycle.clock, dt});
        }
    }
}

bool ModelRenderer::leaveBay(const game::Unit& u, float& x, float& z, float& ground) const {
    const auto it = departures_.find(slot(u.side, u.index));
    if (it == departures_.end() || it->second.type != u.type) return false;
    const auto& d = it->second;
    const float dist = (x - d.origin.x) * d.forward.x + (z - d.origin.z) * d.forward.z;
    if (d.wide) {
        const Vec3 delta = factory::apronTurn(x - d.origin.x, z - d.origin.z, d.wide);
        x += delta.x;
        z += delta.z;
    }
    if (u.state != game::UnitState::LeavingBuilding || dist < -1 || dist > d.length) return false;
    const float extra = factory::lead(d.offset, dist, d.length);
    x += extra * d.forward.x;
    z += extra * d.forward.z;
    ground += (d.origin.y - ground) * (1 - ease((dist / d.length - .54f) * 2.2f));
    return true;
}

void ModelRenderer::factoryDraw(const ModelFrame& f, const game::Building& b, Draw& d) {
    const auto& w = *f.world;
    if (!factoryWorld_ || !maySeeOrder(w, b.side)) return;
    const auto& bt = t_.bin.buildings[b.type];
    const BayRig& rig = workshop_.at(d.model);
    const bool heavy = rig.heavy;
    namespace bb = game::building_behaviour;
    if (bt.specialBehavior != (heavy ? bb::kHeavyFactory : bb::kLightFactory)) return;
    const int sx = b.tileX + bt.exitPoint1X, sy = b.tileY + bt.exitPoint1Y;
    if (!w.inBounds(sx, sy) || (f.shroudOn && (w.cell(sx, sy).shroud & 15) == 1)) return;
    const Vec3 origin{float(32 * sx + 16), d.bodyM.m[13], float(32 * sy + 16)};
    const Vec3 lane{32.f * (bt.exitPoint2X - bt.exitPoint1X), 0, 32.f * (bt.exitPoint2Y - bt.exitPoint1Y)};
    if (length(lane) < 1.f) return;
    const Vec3 forward = normalize(lane);
    const Vec3 across{forward.z, 0, -forward.x};
    const Mat4 world{{across.x, 0, across.z, 0, 0, 1, 0, 0, forward.x, 0, forward.z, 0, origin.x, origin.y, origin.z, 1}};
    const int id = slot(b.side, b.index);
    Bay& bay = bays_[id];
    if (bay.building != b.type || bay.added != b.timeAdded) {
        bay = {};
        bay.added = b.timeAdded;
        bay.building = b.type;
    }
    bay.last = factoryFrame_;
    factory::Order order;
    if (const auto it = orders_.find(id); it != orders_.end()) order = it->second;
    auto& line = bay.line;
    // The outlet is a real lane. Do not retract through a parked harvester
    // or let the next order occupy the same space as the one that just left.
    const auto& side = w.sides()[b.side];
    float free = 100.f;
    float deck = heavy ? .92f : .76f;
    const bool ended = line.type >= 0 && !line.dismantling &&
                       (line.type != order.type || line.progress > order.progress);
    const int tx = b.tileX + bt.exitPoint2X, ty = b.tileY + bt.exitPoint2Y;
    auto busy = [&](int x, int y) { return w.inBounds(x, y) && (w.cell(x, y).flags & game::cell_flags::kVehicle); };
    const bool observe = line.type >= 0 || order.type >= 0 || line.open > .001f || busy(sx, sy) || busy(tx, ty);
    for (int i = observe ? side.firstUnit : -1; i >= 0; i = side.nextObject(i)) {
        const auto& u = side.units[std::size_t(i)];
        if (!u.alive || u.type < 0 || u.type >= int(unitModel_.size()) ||
            (u.flags & (game::unit_flags::kNotDrawn | game::unit_flags::kExcluded))) continue;
        const Vec3 r{u.posX / 65536.f - origin.x, 0, u.posY / 65536.f - origin.z};
        if (std::abs(r.x) > 76 || std::abs(r.z) > 76) continue;
        const float distance = dot(r, forward);
        if (distance < -2 || distance > 79 || std::abs(dot(r, across)) > 22) continue;
        const int model = unitModelFor(u.type, u.side);
        const auto kit = modules_.find(model);
        if (kit == modules_.end()) continue;
        const auto& profile = kit->second[0].solid;
        if (u.state == game::UnitState::LeavingBuilding && distance < length(lane) &&
            std::abs(dot(r, across)) < 2 && u.type == line.type && ended) {
            Vec3 here = origin;
            here.y += deck + std::max(0.f, -gpu_[model].bottom);
            departures_[slot(u.side, u.index)] = {
                u.type, here, forward, bay.staged ? bay.offset : 0.f, length(lane),
                heavy && profile.width > 16 && forward.x < 0 && forward.z > 0 ? profile.width : 0, u.bornTick};
            order.released = true;
        }
        free = std::min(free, distance - profile.rear - 1.f);
        if (distance - profile.rear < (heavy ? 41.f : 28.5f) && (u.state == game::UnitState::LeavingBuilding ||
                                              profile.width > 14 || profile.height > 15))
            order.occupied = true;
    }
    if (ended && !order.released && !w.factoryQueues()) {
        // The player picked a different primary while paying for the same order.
        // Transfer directly rather than dismantling a second copy.
        for (const auto& [key, active] : orders_) {
            if (key != id && key / game::kMaxObjectsUnlimited == b.side && active.type == line.type) {
                order.released = true;  // leave the gate and lamp to close normally
                break;
            }
        }
    }
    const float dt = f.paused ? 0.f : std::clamp(f.frameDt, 0.f, .1f);
    const bool sliding = rig.joints[24].node >= 0 && rig.joints[25].node >= 0 && rig.joints[26].node >= 0 &&
                         rig.joints[27].node >= 0 && rig.joints[28].node >= 0;
    line.update(order, dt, heavy && sliding);
    const int unit = unitModelFor(line.type, b.side);
    auto found = modules_.find(unit);
    const factory::Plan* plan = found == modules_.end() ? nullptr : &found->second[0].forFloor(sliding);
    const auto position = plan ? factory::staging(*plan, free, heavy) : std::nullopt;
    if (position) {
        if (!bay.staged || bay.offset > *position) bay.offset = *position;
        else bay.offset = std::min(*position, bay.offset + 13 * dt);
        deck += std::max(0.f, -gpu_[unit].bottom);
    } else {
        plan = nullptr;
        bay.offset = 0;
    }
    bay.staged = position.has_value();
    const float offset = bay.offset;
    bay.lamp.update(position ? std::optional{offset} : std::nullopt, line.dismantling || order.held, dt);
    const Mat4 local = at({origin.x - d.bodyM.m[12], 0, origin.z - d.bodyM.m[14]}) *
                       Mat4{{across.x, 0, across.z, 0, 0, 1, 0, 0, forward.x, 0, forward.z, 0, 0, 0, 0, 1}};
    auto move = [&](int k, const Mat4& transform) {
        const auto& joint = rig.joints[k];
        const Mat4 bone = transform * at(joint.pivot * -1.f);
        const std::size_t start = std::size_t(d.palette + joint.node) * 16;
        if (start + 16 <= paletteData_.size()) std::copy(bone.m, bone.m + 16, paletteData_.begin() + start);
    };
    if (heavy) {
        // The small leaves at the sill unlock first, then the upper pair folds
        // out into a canopy. All six panels stay on the outside of the building.
        auto swing = [&](int fixed, int mid, Vec3 track, float travel) {
            const auto hinges = factory::fold(rig.joints[fixed].pivot, rig.joints[mid].pivot, track, travel);
            move(fixed, hinges.first);
            move(mid, hinges.second);
        };
        swing(13, 12, {0, -1, 0}, (line.open - .085f) / .915f);
        swing(14, 20, across, line.open * 1.35f);
        swing(15, 21, across * -1.f, line.open * 1.35f);
        // The capped pier clears the opening on its own track, behind the
        // small gates. The pack supplies both endpoints in model space.
        const auto& rail = rig.joints[22];
        const auto& stop = rig.joints[23];
        if (rail.node >= 0 && stop.node >= 0) {
            move(22, at(stop.pivot + (rail.pivot - stop.pivot) * ease(line.open * 1.65f)));
        }
    }
    const auto doors = factory::shutters(line, plan, heavy);
    // The parking depth is part of each building. All lifts share one
    // service position when extended, even when the aprons differ in length.
    const float home = heavy ? 17.7f : 31.7f;
    const float parked = dot(rig.joints[16].pivot - rig.joints[24].pivot, forward);
    const float stroke = sliding && !heavy ? std::clamp(home - parked, 0.f, 12.f) : 0;
    const Vec3 extension = forward * (stroke * (1 - doors.retract));
    if (sliding) {
        move(24, at(rig.joints[24].pivot + extension));
        for (int s = 0; s < 2; ++s) {
            const Vec3 side = across * (s ? 1.f : -1.f);
            for (int k : {25 + s, 27 + s})
                move(k, at(rig.joints[k].pivot + extension) * doors.plate(side, heavy, k >= 27));
        }
    }
    const float driveway = deck;
    const auto lift = factory::platform(plan, line.progress, deck, heavy);
    const Vec3 slide = extension + (plan ? forward * ((offset - home) * ease(line.progress * 12)) : Vec3{});
    auto pin = [&](int k, float height) {
        Vec3 pivot = rig.joints[k].pivot + slide;
        pivot.y = height;
        return at(pivot);
    };
    // Both halves of the lift stay inside the gap between the running
    // assemblies. Set the width while the platform is under the floor.
    Mat4 table;
    table.at(0, 0) = table.at(2, 2) = lift.span;
    Mat4 rods = table;
    rods.at(1, 1) = std::max(.05f, lift.top - (heavy ? 1.f : .53f) - .1f);
    move(16, pin(16, sliding && !plan ? .12f : lift.top) * table);
    move(17, pin(17, .12f) * rods);
    deck += lift.raise;
    if (rig.joints[18].node >= 0 && rig.joints[19].node >= 0) {
        const auto g = factory::hoist(plan, line.progress, offset, sliding ? driveway : deck, heavy, sliding);
        Vec3 pos = rig.joints[18].pivot + forward * (g.depth - (heavy ? 12.1f : 27.7f));
        pos.y = g.height;
        move(18, at(pos));
        pos.y += heavy ? 1.93f : .96f;
        Mat4 cables;
        cables.at(1, 1) = std::max(.12f, (heavy ? 35.42f : 16.15f) - pos.y);
        move(19, at(pos) * cables);
    }
    for (int s = 0; s < 2; ++s) {
        const factory::Arm a = factory::pose(line, plan, s, offset, deck, heavy, sliding);
        const int base = 6 * s;
        move(base, local * a.base());
        move(base + 1, local * a.upper());
        move(base + 2, local * a.forearm());
        move(base + 3, local * a.tool());
        move(base + 4, local * a.tool(-1));
        move(base + 5, local * a.tool(1));
        if (f.welds && a.arc > .001f)
            f.welds->push_back({point(world, a.contact), point(world, a.tip), across * (s ? 1.f : -1.f),
                                a.arc, a.scale, origin.y + .8f, std::uint32_t(id * 2 + s), line.clock, dt});
    }
    if (f.welds && bay.lamp.power > .001f) {
        const Vec3 light = point(world, {0, heavy ? 23.f : 13.87f, bay.lamp.depth + 3});
        const float k = ease(line.open) * ease(bay.lamp.power);
        f.welds->push_back({light, {}, {}, k, heavy ? 1.f : .66f, origin.y, std::uint32_t(id), 0, dt, true});
    }
    if (!plan) return;
    const auto& vehicle = gpu_[unit];
    const Mat4 frame = world * at({0, deck, offset}) * Mat4{{-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1}};
    Draw work;
    work.model = unit;
    work.parts = 1;
    work.plane[3] = origin.y + .83f;
    if (sliding) {
        // Cut the moving assembly at the lip of the open floor. The
        // submerged part is visible through the opening from above.
        work.build[0] = origin.y + .62f;
        work.build[1] = -.01f;
        const Vec3 centre = origin + forward * (heavy ? 10.53f : 23.035f - stroke * doors.retract);
        const float radius = heavy ? 24.30f : 11.22f;
        work.walk[0] = centre.x;
        work.walk[1] = centre.z;
        work.walk[2] = radius * forward.x;
        work.walk[3] = radius * forward.z;
    }
    std::copy(d.house, d.house + 3, work.house);
    work.emit = vehicle.emissive ? .67f * f.lamps * ease((line.progress - .837f) / .094f) : 0;
    work.dustBand = std::clamp(.15f * vehicle.top, 2.5f, 6.f);
    work.cullReach = d.cullReach;
    // Both detail levels have the same station timings and material maps.
    const auto& distant = found->second[1].forFloor(sliding);
    if (vehicle.ownLevels) {
        Draw as;
        as.model = unit;
        chooseLevel(f, as, origin, objectKey(Kind::Workshop, unit, b.side, b.index));
        if (as.level > workshopLevel(vehicle) && distant.width > 0) {
            plan = &distant;
            work.level = work.shadowLevel = work.depthLevel = std::int16_t(workshopLevel(vehicle) + 1);  // (its sheet)
        }
    } else if (vehicle.hasLod && distant.width > 0 && smallOnScreen(f, vehicle, origin)) {
        plan = &distant;
    }
    Range seated{plan->parts[0].first, 0};
    for (const auto& part : plan->parts) {
        if (!part.count) continue;
        const float k = part.seat(line.progress);
        if (k >= 1) {
            seated.count += part.count;
        } else {
            // The upper assembly is already hung from the bridge at the
            // start of an order. It travels with the beam, never the lift.
            const bool hung = sliding && plan->hoisted >= 0 &&
                              &part == &plan->parts[plan->hoisted];
            if (!hung && k <= 0) continue;
            Vec3 shift = plan->travel(part, k, offset, heavy);
            if (hung) shift.y -= lift.raise;
            work.piece = {part.first, part.count};
            work.bodyM = frame * at(shift);
            work.alpha = sliding ? 1.f : ease(k * 7.6f);
            if (sliding) {
                // Negative final component requests the well pass. Limit
                // visibility to the free depth over a stowed module, even
                // while the chassis is jacked up. The top uses the hoist.
                const bool below = part.shift.y < 0 && shift.y < -.02f && doors.floor >= .999f;
                work.build[1] = below ? -(heavy ? 27.97f : 13.16f) : -.01f;
                work.build[2] = below ? -std::clamp(4.77f - deck + .62f, .1f, 4.f) : 0.f;
            }
            draws_.push_back(work);
        }
    }
    if (seated.count) {
        work.piece = seated;
        work.bodyM = frame;
        work.alpha = 1;
        if (sliding) {
            work.build[1] = -.01f;
            work.build[2] = 0;
        }
        draws_.push_back(work);
    }
}

}  // namespace d2k::render3d
