#pragma once

#include "render/machinery_sheet.hpp"
#include "render3d/cinematic_fx.hpp"
#include "render3d/model_atlas.hpp"

#include <unordered_map>
#include <utility>
#include <vector>

namespace d2k::render3d {

// Animated ground vehicles and workshops for Enhanced. The manufacturing
// display is grouped with its building so one depth buffer resolves the
// doors, chassis, moving parts, hoist and the departing vehicle.
class MachineryAtlas final : private ModelAtlas, public render::EffectAnchors {
public:
    static std::unique_ptr<MachineryAtlas> create(SDL_Renderer* renderer, const formats::Templates& t,
                                                  const formats::HouseColours& colours, const render::ModArt& mod,
                                                  const std::string& pack, const std::string& overlay, int samples,
                                                  const std::string& previous = {},  // ModelRenderer::setPreviousPack
                                                  float zoom = 0);  // ModelRenderer::setTextureZoom
    const render::MachinerySheet* prepare(const game::World& world, const render::Camera& cam, int width, int height,
                                          int playerSide, float phase, float dt, float lamps, bool shroud, bool paused,
                                          const render::SpriteShadowWarp& shadows, const render::VehicleMotion* motion,
                                          const render::SmoothDrive* drive, const render::Effects* fx,
                                          const render::EffectAnchors* fallback, const sandworm::Sequence* breaches);
    bool drawsUnit(int type) const { return models_.hasUnitModel(type) || models_.modelComing(false, type); }
    // Vehicles that appear later are read in the background; their frames from the pack are drawn until then.
    void setStreaming(bool on) { streaming_ = on; }
    // Only the opt-in look replaces the normal sheet's rise.
    void setOnSite(bool on) { models_.setAssemble(false, on); }
    void reset() {
        models_.settle();
        if (sparks_) sparks_->reset();
    }
    bool liveVehicle(int side, int id) const override {
        const auto* slot = sheet_.find(side, id);
        return slot && slot->pose >= 0;
    }
    bool buildingAnchors(const game::World& w, int side, int id, std::string_view prefix,
                         std::vector<render::EffectAnchor>& out) const override;
    bool unitAnchors(const game::World& w, int side, int id, std::string_view prefix,
                     std::vector<render::EffectAnchor>& out) const override;
    bool buildingSurface(const game::World& w, int side, int id, float& x, float& y, float& z) const override;
    bool buildingOverlayKeep(int t) const override { return fallback_ && fallback_->buildingOverlayKeep(t); }
    bool buildingOverlayOff(int t) const override { return fallback_ && fallback_->buildingOverlayOff(t); }
    int buildingGlowBlink(int t) const override { return fallback_ ? fallback_->buildingGlowBlink(t) : 0; }

private:
    using ModelAtlas::ModelAtlas;
    bool gather(const ModelFrame& f);
    void prepareEffects(SDL_GPUCommandBuffer* cmd, ModelFrame& f, PointLightsU& lights) override;
    void moveEffects(const std::vector<int>& to, const render::ModelSheet& sheet, const render::ModelSheet& bench) override;
    void drawEffects(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd) override;
    // (one frame longer than there are sparks: to draw over the last ones)
    bool effectsLive() const override {
        const bool now = !welds_.empty() || (sparks_ && sparks_->count());
        return std::exchange(hadEffects_, now) || now;
    }
    mutable bool hadEffects_ = false;
    using Sheet = render::MachinerySheet;
    void project(const Sheet::Slot& slot, std::vector<render::EffectAnchor>& out) const;
    Sheet sheet_;
    struct Pose { int model; Mat4 body, turret; };
    std::vector<Pose> poses_;
    Terrain flat_;
    std::vector<factory::Weld> welds_;
    CinematicFx::WorkshopTiles shifts_;
    std::unordered_map<std::uint32_t, int> shiftTile_;  // shifts_: the tile
    std::unique_ptr<CinematicFx> sparks_;
    bool triedSparks_ = false;
    bool streaming_ = false;
    CinematicFx::Frame camera_;
    std::vector<GridLight> workLights_;
    LightGrid grid_;
    LightGridBuffer buffer_;
    mutable std::vector<ModelHook::AnchorWorld> points_;
    const render::EffectAnchors* fallback_ = nullptr;
};

}  // namespace d2k::render3d
