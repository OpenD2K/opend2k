#include "platform/session.hpp"
#include "platform/split_screen.hpp"
#include "platform/pause_grid.hpp"

#include "render/shown_timer.hpp"
#include "render/decor_assets.hpp"
#include "platform/language.hpp"

#include "render/fog_fade.hpp"
#include "render/fog_view.hpp"
#include "render/side_colour.hpp"
#include "render/target_lines.hpp"
#include "platform/audio.hpp"
#include "platform/cheat_menu.hpp"
#include "platform/community_menu.hpp"
#include "platform/campaign_screens.hpp"
#include "platform/net_game.hpp"
#include "platform/mp_files.hpp"
#include "game/map_policy.hpp"
#include "game/save_check.hpp"
#include "platform/game_options.hpp"
#include "platform/gamepad.hpp"
#include "platform/option_clips.hpp"
#include "platform/pointer.hpp"
#include "platform/preset_previews.hpp"
#include "platform/rally_ui.hpp"
#include "platform/ingame_pages.hpp"
#include "platform/settings.hpp"
#include "platform/user_data.hpp"
#include "platform/sim_test.hpp"
#include "platform/stereo.hpp"
#include "platform/sound_bank.hpp"
#include "platform/sprite_budget.hpp"
#include "platform/ui.hpp"
#include "render/art_pack.hpp"
#include "render/art_pack_layout.hpp"
#include "render/mem_stats.hpp"
#include "render/frame_probe.hpp"
#include "render/haze_noise.hpp"
#include "render/bloom.hpp"
#include "render/hdr.hpp"
#include "render/build_icons.hpp"
#include "render/classic_sidebar.hpp"
#include "render/zoom_limit.hpp"
#include "render/effects.hpp"
#include "render/compact_hud.hpp"
#include "render/compact_style.hpp"
#include "render/command_panel.hpp"
#include "render/ui_text.hpp"
#include "render/minimap.hpp"
#include "render/large_radar.hpp"
#include "render/phone_hud.hpp"
#include "render/scene_lights.hpp"
#include "render/selection.hpp"
#include "render/scroll_input.hpp"
#include "render/sidebar.hpp"
#include "render/ui_skin.hpp"
#include "render/veterancy_ui.hpp"
#include "render/sprites.hpp"
#include "render/text.hpp"
#include "render/tileset.hpp"
#include "render3d/gpu.hpp"
#include "render3d/models.hpp"
#include "render3d/renderer3d.hpp"
#include "render3d/infantry_atlas.hpp"
#include "render3d/machinery_atlas.hpp"
#include "render3d/terrain_bake.hpp"

#include <algorithm>
#include <filesystem>
#include <array>
#include <cmath>
#include <cstdlib>
#include "render/lighting.hpp"
#include <cstdio>
#include <ctime>
#include <sstream>

namespace d2k::platform {

// Settings::EffectsIntensity maps onto render::FxIntensity by value (Session sets it on the effects every frame).
static_assert(int(Settings::EffectsIntensity::Clean) == int(render::FxIntensity::Clean) &&
              int(Settings::EffectsIntensity::Balanced) == int(render::FxIntensity::Balanced) &&
              int(Settings::EffectsIntensity::Cinematic) == int(render::FxIntensity::Cinematic));

// D2K_RECORD_CLEAN=1 (recordings for videos): Enhanced / 3D without the sidebar, the readouts and the messages.
static bool recordClean() {
    static const bool on = std::getenv("D2K_RECORD_CLEAN") != nullptr;
    return on;
}

namespace {

BuildInput buildInput(SDL_MouseID id) {
    return {SDL_GetModState(), id == SDL_TOUCH_MOUSEID || id == kPadMouseId};
}

// The allowed camera range on one axis (world px): the map's [0, world - view]; with `beyond` (Enhanced 2D, Sandstorm
// shroud: the storm goes on past the map's edges): a map that fits on screen may be moved anywhere inside it (its
// edges touch the screen's edges at most: [world - view, 0]); a bigger map scrolls a small margin (3 cells) past its edges.
void cameraRange(float world, float view, bool beyond, float& lo, float& hi) {
    if (!beyond) {
        lo = 0.0f;
        hi = std::max(0.0f, world - view);
    } else if (world <= view) {
        lo = world - view;
        hi = 0.0f;
    } else {
        lo = -3 * 32.0f;
        hi = world - view + 3 * 32.0f;
    }
}

void clampCamera(render::Camera& cam, const game::Scenario& s, int viewW, int viewH, bool beyond = false) {
    float lx, hx, ly, hy;
    cameraRange(s.width * 32.0f, viewW / cam.zoom, beyond, lx, hx);
    cameraRange(s.height * 32.0f, viewH / cam.zoom, beyond, ly, hy);
    cam.x = std::clamp(cam.x, lx, hx);
    cam.y = std::clamp(cam.y, ly, hy);
}

// Screenshots of the production UI (--sidebar-page demo-base; debug, uses the cheat orders):
// tech level 9, 20000 credits, every buildable structure once (walls / concrete / turrets / yards
// left out) plus extra power, spawned around the player's first building, then a few units queued.
void demoBase(game::World& w, int side) {
    w.orderCheatTechLevel(side, 9);
    w.orderCheatSetCredits(side, 20000);
    {  // the house's palace weapons / air strike on the sidebar (the specials slot)
        const auto& U = w.rules().templates->bin.units;
        const int bit = 1 << w.sides()[side].house;
        for (int t = 0; t < int(std::size(U)); ++t)
            if (render::specialBuildUnit(U[t].specialBehavior) && (U[t].ownerHouse & bit))
                w.orderCheatUnitOverride(side, t, game::BuildOverride::Allowed);
    }
    w.tick();
    const auto& me = w.sides()[side];
    if (me.firstBuilding < 0) return;
    const auto& T = w.rules().templates->bin;
    const int cx = me.buildings[me.firstBuilding].tileX, cy = me.buildings[me.firstBuilding].tileY;
    std::vector<int> done;
    int power = -1;
    auto spawn = [&](int type) {
        bool placed = false;
        for (int r = 3; r < 30 && !placed; ++r)
            for (int dy = -r; dy <= r && !placed; dy += 1)
                for (int dx = -r; dx <= r && !placed; dx += 1) {
                    if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                    const int tx = cx + dx, ty = cy + dy;
                    // One free tile around the footprint so the base stays walkable.
                    if (!w.canCheatSpawnBuilding(type, tx, ty) || !w.canCheatSpawnBuilding(type, tx - 1, ty - 1) ||
                        !w.canCheatSpawnBuilding(type, tx + 1, ty + 1))
                        continue;
                    placed = w.orderCheatSpawnBuilding(side, type, tx, ty, true);
                }
        w.tick();
    };
    // Rounds: each new structure may unlock more (prerequisites).
    for (int round = 0; round < 8; ++round) {
        bool any = false;
        for (const auto& o : w.buildableBuildings(side)) {
            const int beh = T.buildings[o.type].specialBehavior;
            if (beh == game::building_behaviour::kWall || beh == game::building_behaviour::kConcrete ||
                beh == game::building_behaviour::kTurret || beh == game::building_behaviour::kConstructionYard ||
                std::find(done.begin(), done.end(), o.type) != done.end())
                continue;
            if (power < 0) {  // the first in sidebar order: the windtrap, three more of it
                power = o.type;
                for (int i = 0; i < 3; ++i) spawn(o.type);
            }
            done.push_back(o.type);
            spawn(o.type);
            any = true;
        }
        if (!any) break;
    }
    for (int i = 0; i < 10 && power >= 0 && w.economy(side).powerPercent < 130; ++i) spawn(power);
    SDL_Log("demo-base: %d structures, power %u%%, %zu unit icons", int(done.size()), w.economy(side).powerPercent,
            w.buildableUnits(side).size());
    int queued = 0;
    for (const auto& o : w.buildableUnits(side)) {
        if (render::specialBuildUnit(T.units[o.type].specialBehavior)) continue;
        if (queued == 0) w.orderAutoAdd(side, o.type, 3);
        else if (queued == 2) w.orderAutoInfinite(side, o.type);
        else if (queued < 4) w.orderAutoAdd(side, o.type, 1);
        ++queued;
    }
    w.tick();
}

}  // namespace

namespace {
// D2K_SPAWN_AT="tick:side:type:tx:ty[;...]" (check): cheat-spawn a building at that game tick (sticky pad shots);
// type 1000 + N = unit type N (the 1.06 units on CD data, docs/cd-vs-106.md). Logs where each side's first
// unit stands at tick 1 (to aim the spawns). Live ticks and the --ticks pre-ticks of one-frame runs.
void spawnAtHook(game::World& world) {
    if (const char* sp = std::getenv("D2K_SPAWN_AT")) {
        if (world.gameTicks() == 1)
            for (int s = 0; s < 8; ++s)
                if (world.sides()[std::size_t(s)].firstUnit != -1) {
                    const auto& u = world.sides()[std::size_t(s)].units[std::size_t(world.sides()[std::size_t(s)].firstUnit)];
                    SDL_Log("D2K_SPAWN_AT: side %d first unit at %d,%d", s, int(u.blockFromX), int(u.blockFromY));
                }
        int st = 0, ss = 0, sty = 0, sx = 0, sy = 0, used = 0;
        while (std::sscanf(sp, "%d:%d:%d:%d:%d%n", &st, &ss, &sty, &sx, &sy, &used) == 5) {
            if (world.gameTicks() == static_cast<std::uint32_t>(st)) {
                const bool ok = sty >= 1000 ? world.orderCheatSpawnUnit(ss, sty - 1000, sx, sy)
                                            : world.orderCheatSpawnBuilding(ss, sty, sx, sy, false);
                SDL_Log("D2K_SPAWN_AT: type %d at %d,%d: %s", sty, sx, sy, ok ? "ordered" : "refused");
            }
            sp += used;
            if (*sp == ';') ++sp;
        }
    }
}
}  // namespace

Session::Session(SDL_Renderer* r, std::unique_ptr<GameData> data, Settings& settings, Audio* audio, SoundBank* sounds,
                 const SessionConfig& cfg)
    : r_(r), data_(std::move(data)), settings_(settings), audio_(audio), sounds_(sounds), cfg_(cfg) {
    asyncModels_ = cfg.asyncModels;
    tacticalPaused_ = cfg.tacticalPause;  // --tactical-pause (screenshots)
    const GameData& g = *data_;
    out_ = std::make_unique<ChannelOutput>(audio_ && audio_->ok() ? audio_ : nullptr, sounds_);
    if (sounds_) {
        speech().setMoneyTick(sounds_->idOf("S_MONEYTICK"));
        // The Modern announcer's line classes (game/sound_system.hpp): "ready" lines are never dropped, repeated
        // warnings give way to them. Same lines as the original's, only their handling differs.
        for (const char* pre : {"S_", "H_", "O_"}) {
            for (const char* n : {"BUILDREADY", "UNITREADY", "DEATHREADY", "NEWOPTIONS"})
                speech().setLineClass(sounds_->idOf(std::string(pre) + n), game::SoundSystem::LineClass::Essential);
            for (const char* n : {"UNDERATTACK", "HARVATTACK", "UNITLOST", "BUILDINGLOST", "WORMATTACK", "LOWPOWER", "LOWMONEY", "SILOSNEEDED"})
                speech().setLineClass(sounds_->idOf(std::string(pre) + n), game::SoundSystem::LineClass::Warning);
        }
    }
    // The session plays as the mission's side (Missions/<map>.ini SideId); skirmish: side 0;
    // multiplayer: --mp-view (or the first player's side).
    playerSide_ = g.start.skirmish ? 0 : g.playerSide;
    if (g.start.mp) playerSide_ = cfg.mpView >= 0 && cfg.mpView < g.start.mp->humanSideCount() ? cfg.mpView : g.start.mp->sideOf(0);
    net_ = cfg.net;
    if (net_ && net_->session) playerSide_ = net_->session->localSide();  // each machine views its own side
    replay_ = cfg.replay;
    SDL_Log("Playing as side %d (house %d)", playerSide_,
            g.start.skirmish ? g.start.sk.playerHouse : int(g.mission.houseId[playerSide_]));

    // Free player colours: the ramps of the lobby's custom colours go into the colour table's spare rows first.
    if (replay_) render::fillCustomColours(data_->colours, replay_->start);
    else if (g.start.mp) render::fillCustomColours(data_->colours, *g.start.mp);

    // A resumed skirmish can enable the Guard even when the current menu setting is off.
    // Install its sprites before any cache takes references to the original frames.
    const auto* start = replay_ ? &replay_->start : g.start.mp ? &*g.start.mp : nullptr;
    const bool imperial = start ? !start->campaign() && game::skirmishSetupOf(*start, nullptr).hasEmperor()
                                : g.start.skirmish && skirmishSetupOf(g).hasEmperor();
    if (imperial && !g.imperialArt) {
        auto roster = game::makeImperialRoster(g.templates, true);
        if (roster && roster->guard >= 0) {
            data_->guardFrames = render::installGuardSprites(roster->data, roster->guard, data_->sprites);
            const bool own = data_->guardFrames.valid();
            if (!own) SDL_Log("Could not initialise Imperial Guard sprites: drawing it as a Combat Tank");
            if (own || render::borrowGuardArt(roster->data, roster->guard))
                data_->imperialArt = std::make_shared<formats::Templates>(std::move(roster->data));
        }
    }

    appliedGraphics_ = settings_.graphics;
    const bool enhanced = settings_.enhanced();
    atlas_ = std::make_unique<render::TileAtlas>(r_, g.tiles, enhanced);
    sprites_ = std::make_unique<render::SpriteCache>(r_, g.sprites, g.colours);
    if (enhanced) sprites_->setHq(true);
    mapRenderer_ = std::make_unique<render::MapRenderer>(r_, *atlas_, *sprites_, g.viewTemplates());
    mapRenderer_->enableArtPrefetch();  // art-pack frames prepared on worker threads (render/sprites.hpp)
    {
        // Sprite texture memory (platform/sprite_budget.hpp). D2K_SPRITE_BUDGET_MB (0 = no limit, and the whole map
        // prepared), D2K_SPRITE_FILL_MB and D2K_SPRITE_RADIUS override it for measurements.
        const SpriteBudget b = spriteBudget(kDevicePlatform, isPhoneDevice(), cfg_.split != nullptr, SDL_GetSystemRAM());
        std::size_t mb = std::size_t(b.mb), fill = std::size_t(b.fillMb);
        int radius = b.neighbours;
        if (const char* e = std::getenv("D2K_SPRITE_BUDGET_MB"); e && *e) {
            mb = std::size_t(std::max(0, std::atoi(e)));
            fill = mb ? mb * 6 / 10 : SIZE_MAX >> 20;
            radius = mb ? 1 : render::SpriteCache::kNeighbours;
        }
        if (const char* e = std::getenv("D2K_SPRITE_FILL_MB"); e && *e) fill = std::size_t(std::max(0, std::atoi(e)));
        if (const char* e = std::getenv("D2K_SPRITE_RADIUS"); e && *e) radius = std::atoi(e);
        artFillBytes_ = fill << 20;
        sprites_->setMemoryBudget(mb << 20, radius);
    }
    vehicleMotion_ = std::make_unique<render::VehicleMotion>(g.viewTemplates());
    mapRenderer_->playerSide = playerSide_;
    if (cfg.reveal) mapRenderer_->showShroud = false;
    mapRenderer_->classicSelection = !enhanced;
    mapRenderer_->healthBars = enhanced ? static_cast<int>(settings_.healthBars) : 0;
    {  // the cursor puff: EX_PUFF = Templates.bin groupIds[57] (AddCursorPuffAnimationToQueue 0x456d50)
        const int gid = g.templates.bin.groupIds[57];
        if (gid >= 0 && gid < int(g.templates.animationArtFirstFrame.size()) && gid < int(g.templates.animationArtFrames.size()))
            orderFeedback_.setPuffArt(g.templates.animationArtFirstFrame[std::size_t(gid)],
                                      g.templates.animationArtFrames[std::size_t(gid)]);
    }
    appliedArtPack_ = enhanced ? "upscaled" : "";
    appliedTerrainKey_ = enhanced ? "hq|" : "classic";
    syncVisuals();
    minimap_ = std::make_unique<render::Minimap>(r_, g.tiles, g.colours);
    text_ = std::make_unique<render::TextRenderer>(r_, g.font);
    skin_ = std::make_unique<render::UiSkin>(r_, *text_, g.colours);
    command_ = std::make_unique<render::CommandPanel>(*skin_);
    iconSprites_ = std::make_unique<render::SpriteCache>(r_, g.sprites, g.colours);
    iconSprites_->setHq(true);
    sidebar_ = std::make_unique<render::Sidebar>(*skin_, *iconSprites_);
    sidebar_->setStrings(&g.text);
    hud_ = std::make_unique<render::PhoneHud>(*skin_, *iconSprites_);
    {  // the phone layout's quick-build pins and order counts (Settings::quickBuildPins / Counts)
        std::stringstream pins(settings_.quickBuildPins), counts(settings_.quickBuildCounts);
        for (std::string t; std::getline(pins, t, ',');)
            if (!t.empty()) quickPins_.push_back(std::atoi(t.c_str()));
        for (std::string t; std::getline(counts, t, ',');)
            if (const auto c = t.find(':'); c != std::string::npos) quickCounts_[std::atoi(t.c_str())] = std::atoi(t.c_str() + c + 1);
    }
    hudActiveNs_ = SDL_GetTicksNS();
    syncUiArt();
    uiSprites_ = std::make_unique<render::SpriteCache>(r_, g.ui, g.colours);
    if (g.ui.frames.size() >= 55) {
        render::ClassicSidebar::Assets a{g.ui, g.uibb, g.haveFontCol ? &g.fontCol : nullptr, g.fontColPalette,
                                         g.sprites, g.colours, g.viewTemplates()};
        if (const std::string* t = g.text.find("Ready")) a.readyText = *t;
        if (const std::string* t = g.text.find("Hold")) a.holdText = *t;
        a.text = &g.text;
        a.tileAtr = &g.tileAtr;
        classic_ = std::make_unique<render::ClassicSidebar>(r_, std::move(a));
    } else {
        SDL_Log("UI_ENG.R16 missing or incomplete: the Original graphics mode uses the modern panel");
    }

    // The zoom of the last played game (Settings::lastZoom; owner 2026-11-14), unless --zoom asked for another:
    // here at the start of every game (syncGraphics only runs when the graphics mode changes). The display's
    // pixel density is applied by layout() (ppp_ starts at 1). Previews / one-frame runs: lastZoom is 0.
    cam_.zoom = !cfg_.presetPreview && cfg_.zoom == 1.0f && settings_.lastZoom > 0.1f && !classicUi()
                    ? std::clamp(settings_.lastZoom, render::kMinZoom, render::kMaxZoom3D) : cfg_.zoom;
    const bool savedZoom = cam_.zoom != cfg_.zoom;
    tiltAbsolute_ = cfg_.cameraTilt.has_value();  // an explicit start tilt is the camera tilt itself (reproducible screenshots)
    camTilt_ = cfg_.cameraTilt ? render3d::radians(std::clamp(*cfg_.cameraTilt, 0.0f, 66.0f)) : render3d::Camera3D::kDefaultTilt;
    camYaw_ = cfg_.cameraYaw ? render3d::radians(*cfg_.cameraYaw) : 0.0f;
    sync3d();
    if (savedZoom) {  // the saved zoom within this view's range (3D goes closer than 2D)
        cam_.zoom = render::clampZoom(cam_.zoom, r3d_ != nullptr);
        SDL_Log("Zoom: %.2f (from the last game)", cam_.zoom);
    }
    if (classicPeekAvailable()) ensureClassicPeek();  // the classic view key: instant from the first press
    last_ = SDL_GetTicksNS();
    createWorld();
    if (modelsAfterWorld_) {  // (syncModels in sync3d above waited for the world)
        modelsAfterWorld_ = false;
        syncModels();
        last_ = SDL_GetTicksNS();  // the game starts after the models are read
    }
    cursorMode_ = cfg_.cursorMode;
    // Phone layout screenshots: "drawer", "hide-ui", "radar-large", "radar-off", "idle", "awake", "place"
    // (the first buildable building follows --cursor-at), comma-separated.
    auto page = [&](const char* name) { return ("," + cfg_.sidebarPage + ",").find("," + std::string(name) + ",") != std::string::npos; };
    phoneDrawer_ = page("drawer") || page("starport") || page("upgrade");
    phoneHidden_ = page("hide-ui");
    phoneRadar_ = page("radar-large") ? 1 : page("radar-off") ? 2 : 0;
    hudIdleForced_ = page("idle");
    hudAwakeForced_ = page("awake");  // never fades (Simulator screenshots taken a while after the start)
    onSiteDemo(*world_, false);  // (D2K_ONSITE_DEMO, screenshots)
    if (page("place")) {
        const auto b = world_->buildableBuildings(playerSide_);
        if (!b.empty()) placingType_ = b.size() > 2 ? b[2].type : b.front().type;
        placeForced_ = true;
        phoneReopen_ = phoneDrawer_;
        phoneDrawer_ = false;
    }
    if (cfg_.sidebarPage == "starport") {
        if (classic_) classic_->showStarportPage();
        sidebar_->showStarport(true);
    } else if (cfg_.sidebarPage == "upgrade") {
        if (classic_) classic_->showUpgradePage();
        sidebar_->showUpgrades(true);
    } else if (cfg_.sidebarPage == "select-building" || cfg_.sidebarPage == "select-buildings") {
        // Screenshots of the selected-building overlay: the first / every selectable own building.
        auto& me = world_->sides()[playerSide_];
        for (int i = me.firstBuilding; i != -1; i = me.nextObject(i))
            if (g.templates.bin.buildings[me.buildings[i].type].flags & game::building_flags::kSelectable) {
                me.buildings[i].selected = true;
                if (cfg_.sidebarPage == "select-building") break;
            }
    } else if (cfg_.sidebarPage == "select-upgradable") {  // a building the UPGRADE page can upgrade
        auto& me = world_->sides()[playerSide_];
        const auto ups = world_->upgradableBuildings(playerSide_);
        for (int i = me.firstBuilding; i != -1 && !ups.empty(); i = me.nextObject(i))
            if (g.templates.bin.buildings[me.buildings[i].type].buildingGroup == ups.front().group) {
                me.buildings[i].selected = true;
                break;
            }
    }
    if (cfg_.at) {
        int vw = 0, vh = 0;
        d2k::platform::currentRenderOutputSize(r_, &vw, &vh);
        cam_.x = cfg_.at->first * 32.0f - vw / (2 * cam_.zoom);
        cam_.y = cfg_.at->second * 32.0f - vh / (2 * cam_.zoom);
    }
}

Session::~Session() {
    writeNetReplay();  // a network game: its replay (replays/ in the user data folder)
    // The day / night cycle continues in the next game from here (Settings::cyclePhase); previews and
    // one-frame runs never write settings (App::persist_), so only played games move it.
    // The zoom carries over to the next game too (Enhanced / 3D; the Original view has no zoom).
    if (!cfg_.presetPreview && !cfg_.split && !classicUi() && ppp_ > 0)
        settings_.lastZoom = (camSmooth_.zooming() ? camSmooth_.zoomTarget() : cam_.zoom) / ppp_;  // (a zoom glide: its end)
    if (cameraLog_) std::fclose(cameraLog_);
    if (!cfg_.presetPreview && !cfg_.split && settings_.timeOfDay == Settings::TimeOfDay::Cycle && lastCycleSeconds_ > 0)
        settings_.cyclePhase = std::fmod(lastCycleSeconds_, render::cycleLength());
    // D2K_LOG_HASH: the world's state hash at the end (render-only features must not change it).
    if (std::getenv("D2K_LOG_HASH") && world_)
        SDL_Log("world hash at tick %u: %016llx", world_->gameTicks(), (unsigned long long)game::worldStateHash(*world_));
    if (classicTarget_) SDL_DestroyTexture(classicTarget_);
    if (padSideTex_) SDL_DestroyTexture(padSideTex_);
    if (peekTarget_) SDL_DestroyTexture(peekTarget_);
}

void Session::toGame(float& x, float& y) const {
    if (present_.w <= 0 || present_.h <= 0) return;
    x = (x - present_.x) * float(gameW_) / present_.w;
    y = (y - present_.y) * float(gameH_) / present_.h;
}

void Session::toGameEvent(SDL_Event& e) const {
    const float sx = present_.w > 0 ? float(gameW_) / present_.w : 1.0f, sy = present_.h > 0 ? float(gameH_) / present_.h : 1.0f;
    switch (e.type) {
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: toGame(e.button.x, e.button.y); break;
    case SDL_EVENT_MOUSE_MOTION:
        toGame(e.motion.x, e.motion.y);
        e.motion.xrel *= sx;
        e.motion.yrel *= sy;
        break;
    case SDL_EVENT_MOUSE_WHEEL: toGame(e.wheel.mouse_x, e.wheel.mouse_y); break;
    default: break;
    }
}


void Session::createWorld() {
    awards_ = {};
    allyMenu_ = {};
    ping_ = {};
    const GameData& g = *data_;
    game::Rules rules = rulesOf(g);
    // "Unit limit" (not original): chosen for new games; a loaded game keeps its own (applySave).
    rules.unlimitedObjects = settings_.unlimitedUnits;
    // "Concrete: Not needed" (not original; Slon): known before the map objects spawn (no start concrete, full health).
    rules.onSite = g.start.onSiteRule < 0 ? settings_.onSite : g.start.onSiteRule == 1;
    rules.concreteNotNeeded = g.start.decayRule < 0 ? settings_.noBuildingDecay : g.start.noBuildingDecay();
    // A restart replaces the World: the renderers that remember the last one (by address) forget it first - the
    // 3D picking read the freed World's cells right after "Restart mission" (a crash to the desktop on Windows).
    mcvPress_ = {};
    if (r3d_) r3d_->forgetWorld();
    if (baker_) baker_->forgetWorld();
    if (mapRenderer_) mapRenderer_->forgetWorld();
    if (peekMap_) peekMap_->forgetWorld();
    if (replay_) {  // a replay: the game's start (and the save it resumed), then its orders tick by tick
        world_ = makeMpWorld(g, replay_->start);
        if (!replay_->startWorld.empty()) game::loadWorldState(*world_, replay_->startWorld, replay_->startWorldVersion);
        replayPlayer_ = std::make_unique<game::ReplayPlayer>(*replay_);
    } else if (g.start.mp) {  // multiplayer (skirmish or co-op mission): the same construction on every peer
        world_ = makeMpWorld(g, *g.start.mp);
        if (g.start.mp->saveHash) {  // a resumed multiplayer save: this machine's copy over the new World
            std::string err;
            if (!loadMpSaveWorld(*world_, g.start.mpSavePath, netStartWorld_, netStartWorldVersion_, err, &notice_))
                throw std::runtime_error("cannot load the saved multiplayer game: " + err);
        }
    }
    else if (g.start.skirmish)
        world_ = std::make_unique<game::World>(g.map, g.mission, g.tileAtr, g.tileData, rules, skirmishSetupOf(g));
    else
        world_ = std::make_unique<game::World>(g.map, g.mission, g.tileAtr, g.tileData, rules, playerSide_,
                                               g.playAs() ? g.missionSide : -1, g.start.sk.difficulty, g.start.yourHouse);
    game::World& world = *world_;
    // (repeat a game from a bug report with --seed N; a loaded save goes on with its own random stream)
    if (!g.start.mp && !replay_) SDL_Log("Random seed: %u%s", g.start.seed ? g.start.seed : 1u, g.start.freshSeed ? "" : " (fixed)");
    if (world.multiplayer()) world.setViewSide(playerSide_);  // the local viewer (presentation)
    groups_.setUseWorld(!world.multiplayer());  // multiplayer: this player's own groups, never World state
    groups_.clear();
    // "Unit movement" (not original): a rule of this game (GameStart; a load overwrites it from the save).
    world.setInfantryTurns(g.start.infantryTurnsRule < 0 ? settings_.newGameInfantryTurns() : g.start.infantryTurns());
    world.setFactoryQueues(g.start.factoryQueuesRule < 0 ? settings_.factoryQueues : g.start.factoryQueues());
    world.setVeterancy(g.start.veterancyRule < 0 ? settings_.newGameVeterancy() : g.start.veterancy());
    world.setModernMovement(g.start.movement < 0 ? settings_.modernMovement : g.start.modernMovement());
    world.setStarportRetry(g.start.starportRetryRule < 0 ? settings_.starportRetry : g.start.starportRetry());
    world.setBuildTopRow(g.start.buildTopRowRule < 0 ? settings_.buildTopRow : g.start.buildTopRow());
    world.setModernAi(g.start.modernAiRule < 0 ? settings_.modernAi : g.start.modernAi());
    world.setModernAiScaling(settings_.aiScaleToPlayer);  // (GitHub #90; off in multiplayer; a loaded game keeps its own)
    world.setWallRepair(g.start.wallRepairRule < 0 ? settings_.wallRepair : g.start.wallRepair());
    world.setStarportOrderLimit(g.start.starportLimitRule < 0 ? settings_.starportOrderLimit : g.start.starportLimit());
    world.setIgnoreLastHarvesters(g.start.lastEnemiesRule < 0 ? settings_.ignoreLastHarvesters : g.start.ignoreLastHarvesters());
    world.setWormsEatThumpers(g.start.thumperRule < 0 ? settings_.wormsEatThumpers : g.start.wormsEatThumpers());
    world.setFreeHarvester(g.start.freeHarvesterRule < 0 ? settings_.freeHarvester : g.start.freeHarvester());
    world.setNoBuildingDecay(g.start.decayRule < 0 ? settings_.noBuildingDecay : g.start.noBuildingDecay());  // (Slon)
    world.setFireOnTheMove(g.start.fireMoveRule < 0 ? settings_.fireOnTheMove : g.start.fireOnTheMove());     // (Slon)
    // 0.0.7 rules (not original; DaveKing12345 #86 / #88, MrChaser and strategyfun). Start positions act in the setup.
    world.setBuildSpeedPercent(g.start.buildSpeedRule < 0 ? settings_.buildSpeed : g.start.buildSpeed());
    world.setNoMpOnlyUnits(g.start.mpUnitsRule < 0 ? settings_.noMpOnlyUnits : g.start.noMpOnlyUnits());
    world.setIdleHarvesters(g.start.idleHarvestersRule < 0 ? settings_.idleHarvesters : g.start.idleHarvesters());
    world.setRepairAirlift(g.start.repairAirliftRule < 0 ? settings_.repairAirlift : g.start.repairAirliftRule == 1);
    world.setSmarterHarvesters(g.start.smarterHarvestersRule < 0 ? settings_.smarterHarvesters : g.start.smarterHarvestersRule == 1);
    world.setOnSite(g.start.onSiteRule < 0 ? settings_.onSite : g.start.onSiteRule == 1);
    world.setPushInfantry(g.start.pushInfantryRule < 0 ? settings_.pushInfantry : g.start.pushInfantry());  // (GitHub #90)
    // The rules this game runs with (the pause options tag the rows whose Options value differs: "next game").
    rulesRef_ = settings_;
    rulesRef_.infantryTurns = world.infantryTurns();
    rulesRef_.factoryQueues = g.start.factoryQueuesRule < 0 ? settings_.factoryQueues : g.start.factoryQueues();
    rulesRef_.veterancy = g.start.veterancyRule < 0 ? settings_.newGameVeterancy() : g.start.veterancy();
    rulesRef_.modernMovement = g.start.movement < 0 ? settings_.modernMovement : g.start.modernMovement();
    rulesRef_.starportRetry = g.start.starportRetryRule < 0 ? settings_.starportRetry : g.start.starportRetry();
    rulesRef_.buildTopRow = g.start.buildTopRowRule < 0 ? settings_.buildTopRow : g.start.buildTopRow();
    rulesRef_.modernAi = g.start.modernAiRule < 0 ? settings_.modernAi : g.start.modernAi();
    rulesRef_.wallRepair = g.start.wallRepairRule < 0 ? settings_.wallRepair : g.start.wallRepair();
    rulesRef_.starportOrderLimit = g.start.starportLimitRule < 0 ? settings_.starportOrderLimit : g.start.starportLimit();
    rulesRef_.ignoreLastHarvesters = g.start.lastEnemiesRule < 0 ? settings_.ignoreLastHarvesters : g.start.ignoreLastHarvesters();
    rulesRef_.wormsEatThumpers = g.start.thumperRule < 0 ? settings_.wormsEatThumpers : g.start.wormsEatThumpers();
    rulesRef_.freeHarvester = g.start.freeHarvesterRule < 0 ? settings_.freeHarvester : g.start.freeHarvester();
    rulesRef_.noBuildingDecay = world.noBuildingDecay();
    rulesRef_.fireOnTheMove = world.fireOnTheMove();
    rulesRef_.buildSpeed = g.start.buildSpeedRule < 0 ? settings_.buildSpeed : g.start.buildSpeed();
    rulesRef_.noMpOnlyUnits = world.noMpOnlyUnits();
    rulesRef_.idleHarvesters = world.idleHarvesters();
    rulesRef_.sharedStarts = g.start.sharedStartsRule < 0 ? settings_.sharedStarts : g.start.sharedStarts();
    rulesRef_.unlimitedUnits = rules.unlimitedObjects;
    rulesRef_.aiScaleToPlayer = settings_.aiScaleToPlayer;
    rulesRef_.pushInfantry = world.pushInfantry();
    rulesRef_.repairAirlift = world.repairAirlift();
    if (world.sardaukarDropType() >= 0) rulesRef_.imperialGuard = world.imperialGuardType() >= 0;
    rulesRef_.smarterHarvesters = world.smarterHarvesters();
    rulesRef_.onSite = world.onSite();
    // Screenshot runs use default settings. Force sight memory either
    // across the map (1) or only where explored (local + D2K_REVEAL_AT).
    if (const char* e = std::getenv("D2K_FOG_DEMO"); e && *e && *e != '0') {
        fogDemo_ = true;
        if (std::string(e) != "local") world.revealMap(playerSide_);
    }
    if (cfg_.battle) orderBattle(world);
    if (cfg_.selectAll) {
        // D2K_SELECT=infantry|vehicles (check): only those units, e.g. to hear each Emperor reply set.
        const char* only = std::getenv("D2K_SELECT");
        const std::string kind = only ? only : "";
        auto& me = world.sides()[playerSide_];
        for (int i = me.firstUnit; i != -1; i = me.nextObject(i)) {
            const bool inf = g.viewTemplates().bin.units[me.units[i].type].isInfantry != 0;
            me.units[i].selected = render::unitSelectable(world, me.units[i]) &&
                                   (kind.empty() || (kind == "infantry" ? inf : kind == "vehicles" ? !inf : true));
        }
        for (int i = me.firstBuilding; i != -1; i = me.nextObject(i)) me.buildings[i].selected = true;
        // D2K_SELECT=factory (check): only the first own factory, no units (the touch bar's Rally point buttons);
        // D2K_RALLY_AT=X,Y also gives it a rally point at that cell.
        if (kind == "factory") {
            for (int i = me.firstUnit; i != -1; i = me.nextObject(i)) me.units[i].selected = false;
            bool first = true;
            for (int i = me.firstBuilding; i != -1; i = me.nextObject(i)) {
                me.buildings[i].selected = first && world.canHaveRallyPoint(playerSide_, i);
                if (me.buildings[i].selected) {
                    first = false;
                    SDL_Log("D2K_SELECT=factory: building %d (type %d) at %d,%d", i, me.buildings[i].type,
                            me.buildings[i].tileX, me.buildings[i].tileY);
                    int rx = 0, ry = 0;
                    if (const char* at = std::getenv("D2K_RALLY_AT"); at && std::sscanf(at, "%d,%d", &rx, &ry) == 2) {
                        world.orderSetRallyPoint(playerSide_, i, rx, ry);
                        world.tick();  // (the order runs on the next tick)
                    }
                }
            }
        }
        // D2K_TOUCH_ARM=attack|rally (check): the touch bar's Attack-move / Rally point armed, as after a tap on it.
        if (const char* arm = std::getenv("D2K_TOUCH_ARM")) {
            if (std::string(arm) == "attack") attackMoveArmed_ = touchAttackMoveRule();
            else if (std::string(arm) == "rally") rallyArmed_ = settings_.rallyPoints;
        }
    }
    if (cfg_.killX >= 0 && !std::getenv("D2K_KILL_AT_TICK")) {
        if (std::getenv("D2K_LIST_BUILDINGS"))
            for (std::size_t si = 0; si < world.sides().size(); ++si)
                for (int bi = world.sides()[si].firstBuilding; bi >= 0; bi = world.sides()[si].nextObject(bi))
                    SDL_Log("BLD side %zu type %d beh %d at %d %d", si, int(world.sides()[si].buildings[bi].type), int(world.buildingTemplate(world.sides()[si].buildings[bi]).specialBehavior), int(world.sides()[si].buildings[bi].tileX), int(world.sides()[si].buildings[bi].tileY));
        int ks = -1, ki = -1;
        if (world.buildingAt(cfg_.killX, cfg_.killY, ks, ki)) world.destroyBuilding(world.sides()[ks].buildings[ki], false);
        SDL_Log("--kill-building %d %d: %s", cfg_.killX, cfg_.killY, ks >= 0 ? "destroyed" : "no building there");
    }
    // D2K_REVEAL_AT="x y r[;x y r...]" (check): reveal circles of cells, e.g. explored ground at a map edge for the
    // shots of the ground / storm beyond the map (docs/enhanced-graphics.md "Sandstorm shroud").
    if (const char* e = std::getenv("D2K_REVEAL_AT")) {
        for (const char* p = e; p && *p;) {
            int x = 0, y = 0, r = 0;
            if (std::sscanf(p, "%d %d %d", &x, &y, &r) == 3) world.revealCircle(x, y, std::clamp(r, 0, 7));
            p = std::strchr(p, ';');
            if (p) ++p;
        }
    }
    // D2K_WALL_DEMO="percent[,repair]" (check; "Wall repair" shots): the player's walls drop to that share of their health,
    // with ",repair" also in repair mode (the rule must be on), so --ticks shows them mending.
    if (const char* e = std::getenv("D2K_WALL_DEMO")) {
        const int pct = std::clamp(std::atoi(e), 1, 100);
        const bool repair = std::strstr(e, "repair") != nullptr;
        game::Side& me = world.sides()[static_cast<std::size_t>(playerSide_)];
        for (int i = me.firstBuilding; i != -1; i = me.nextObject(i)) {
            game::Building& b = me.buildings[i];
            const auto& t = world.buildingTemplate(b);
            if (t.specialBehavior != game::building_behaviour::kWall) continue;
            b.health = std::max(1, static_cast<int>(t.hitPoints) * pct / 100);
            const bool ordered = repair && world.orderRepairBuilding(playerSide_, i);
            SDL_Log("D2K_WALL_DEMO: wall at %d %d: %d / %u HP, cost %u, repair %s", int(b.tileX), int(b.tileY), int(b.health),
                    unsigned(t.hitPoints), unsigned(world.buildingCost(b.type, 0, playerSide_)), ordered ? "ordered" : "no");
        }
    }
    onSiteDemo(world, true);
    // D2K_LAST_ENEMIES_DEMO="n" (check; "Show last enemies" shots, with --ticks 40+ so the buildings' death sequence ends):
    // every computer side hostile to the player loses its buildings, its MCVs and all but its first n other ground
    // units; the markers are shown whatever the setting.
    if (const char* e = std::getenv("D2K_LAST_ENEMIES_DEMO")) {
        const int keep = std::clamp(std::atoi(e), 0, 20);
        lastEnemiesDemo_ = true;
        const auto& T = world.rules().templates->bin;
        const int mcv = static_cast<std::uint8_t>(T.groupIds[game::group_ids::kMcv]);
        for (int s = 0; s < game::kMaxSides; ++s) {
            if (s == playerSide_ || world.isHuman(s) || world.diplomacy(s, playerSide_) == 0) continue;
            game::Side& sd = world.sides()[static_cast<std::size_t>(s)];
            std::vector<int> bs, us;
            for (int i = sd.firstBuilding; i != -1; i = sd.nextObject(i)) bs.push_back(i);
            int kept = 0, keptX = -1, keptY = -1;
            for (int i = sd.firstUnit; i != -1; i = sd.nextObject(i)) {
                const game::Unit& u = sd.units[i];
                if (T.units[u.type].specialBehavior == game::behaviour::kSandworm) continue;
                if ((u.flags & game::unit_flags::kFlying) || u.type == mcv || kept >= keep) us.push_back(i);
                else if (++kept == 1) keptX = u.tileX(), keptY = u.tileY();
            }
            for (int i : bs) world.destroyBuilding(sd.buildings[i], true);
            for (int i : us) world.destroyUnit(sd.units[i]);
            if (kept > 0 || !bs.empty())
                SDL_Log("D2K_LAST_ENEMIES_DEMO: side %d: %zu buildings and %zu units removed, %d kept (first at %d %d)", s, bs.size(),
                        us.size(), kept, keptX, keptY);
        }
    }
    // D2K_FLYOUT_DEMO="x y edge unitType" (check; storm-v5 review clips): a carryall brings one unit of that type to tile (x, y)
    // from the map edge (0 N, 1 E, 2 S, 3 W) and flies off again - over the map's edge into the storm.
    // D2K_STARPORT_DEMO="limit,picks" (check; "Starport order limit" shots, with --sidebar-page starport --ticks 1+):
    // the rule set to `limit` (0 = Unlimited), a starport next to the player's base when there is none, every starport
    // type in stock (5) and `picks` pick orders queued in slot order (they run in the first tick).
    if (const char* e = std::getenv("D2K_STARPORT_DEMO")) {
        int limit = 6, picks = 0;
        std::sscanf(e, "%d,%d", &limit, &picks);
        world.setStarportOrderLimit(limit);
        game::Side& me = world.sides()[static_cast<std::size_t>(playerSide_)];
        if (!world.starportOpen(playerSide_)) {
            const auto& T = world.rules().templates->bin;
            int type = -1;
            for (int t = 0; t < T.buildingCount && type < 0; ++t)
                if (T.buildings[t].specialBehavior == game::building_behaviour::kStarport &&
                    (T.buildings[t].ownerHouse & (1u << (me.house & 7))) != 0)
                    type = t;
            for (int y = 1; type >= 0 && y < world.height() - 3 && !world.starportOpen(playerSide_); ++y)
                for (int x = 1; x < world.width() - 3 && !world.starportOpen(playerSide_); ++x)
                    if (world.canPlaceBuilding(playerSide_, type, x, y)) world.addBuilding(playerSide_, type, x, y, true, true);
        }
        me.cash += 60000;
        me.starportPriceTimer = me.starportStockTimer = 100000;
        for (int t : me.starportTypes)
            if (t >= 0) {
                me.starportStock[static_cast<std::size_t>(t)] = 5;
                if (me.starportPrice[static_cast<std::size_t>(t)] == 0)  // (not rolled yet at the start: the build cost)
                    me.starportPrice[static_cast<std::size_t>(t)] = static_cast<std::int32_t>(world.rules().templates->bin.units[t].cost);
            }
        int k = 0;
        for (int t : me.starportTypes)
            for (int j = 0; t >= 0 && j < 5 && k < picks; ++j, ++k) world.orderStarportPick(playerSide_, t);
        int nb = 0;
        for (int i = me.firstBuilding; i != -1; i = me.nextObject(i)) ++nb;
        SDL_Log("D2K_STARPORT_DEMO: limit %d (cap %d), starport %s, %d picks queued (%d buildings)", world.starportOrderLimit(),
                world.starportOrderCap(playerSide_), world.starportOpen(playerSide_) ? "open" : "missing", k, nb);
    }
    // D2K_HOVER_AT=X,Y (check): the pointer at that window point (the hover tooltips, e.g. Settings::unitNames).
    if (const char* h = std::getenv("D2K_HOVER_AT")) std::sscanf(h, "%f,%f", &mouseX_, &mouseY_);
    if (const char* e = std::getenv("D2K_FLYOUT_DEMO")) {
        int x = 0, y = 0, edge = 0, type = 0;
        if (std::sscanf(e, "%d %d %d %d", &x, &y, &edge, &type) == 4)
            world.orderCheatReinforce(playerSide_, {std::uint8_t(type)}, 0, x, y, edge);
    }
    if (cfg_.sidebarPage == "demo-factories") demoFactories(world, playerSide_);
    if (("," + cfg_.sidebarPage + ",").find(",demo-base,") != std::string::npos) demoBase(world, playerSide_);
    // D2K_PREVIEW_SCENE (check): the Graphics previews' scene (a base, tanks, infantry) on this map too.
    if (cfg_.presetPreview || std::getenv("D2K_PREVIEW_SCENE")) presetPreviewScene(world, playerSide_);
    if (std::getenv("D2K_ATTACK_MOVE_DEMO"))
        attackMoveDemoScene(world, playerSide_, cfg_.at ? cfg_.at->first - 8 : 4, cfg_.at ? cfg_.at->second : 4);
    if (std::getenv("D2K_INFANTRY_DEMO")) {
        // Screenshots of the infantry size (Settings::infantryScale): full sub-cell groups - five soldiers on the five
        // spots of a cell (movement.cpp kSpotOffset) - in a row of cells at --at.
        static const int kSpot[5][2] = {{16, 21}, {23, 14}, {23, 26}, {7, 26}, {7, 14}};
        static const char* kTypes[] = {"LIGHT INF", "TROOPER", "LIGHT INF"};
        const auto& T = world.rules().templates->bin;
        const int x0 = cfg_.at ? cfg_.at->first - 1 : 4, y0 = cfg_.at ? cfg_.at->second : 4;
        for (int c = 0; c < 3; ++c) {
            int ty = -1;
            for (int i = 0; i < int(T.unitCount) && ty < 0; ++i)
                if (std::string(kTypes[c]) == T.unitNames[i]) ty = i;
            if (ty < 0) continue;
            for (const auto& sp : kSpot)
                world.addUnit(playerSide_, ty, x0 + c, y0, x0 + c, y0, sp[0] - 16, sp[1] - 16);
        }
    }
    if (const char* fd = std::getenv("D2K_FACING_DEMO"))
        facingDemoScene(world, playerSide_, fd, cfg_.at ? cfg_.at->first - 10 : 4, cfg_.at ? cfg_.at->second - 3 : 4);
    if (("," + cfg_.sidebarPage + ",").find(",demo-groups,") != std::string::npos) {
        // Screenshots of the group badges: own units into groups 1..9, 0 by type (a few per group).
        auto& me = world.sides()[playerSide_];
        for (int grp = 1; grp <= 10; ++grp) {
            int n = 0;
            for (int i = me.firstUnit; i != -1; i = me.nextObject(i)) me.units[i].selected = 1 + (n++ / 3) % 10 == grp;
            groups_.assign(world, playerSide_, grp);
        }
        for (int i = me.firstUnit; i != -1; i = me.nextObject(i)) me.units[i].selected = false;
    }
    // D2K_START_ORDERS="k:tx:ty;..." (recordings, checks): move orders for the player's k-th unit (in its list order) when
    // the game starts - e.g. a unit exploring along the storm's edge for a clip.
    if (const char* o = std::getenv("D2K_START_ORDERS")) {
        int k = 0, ox = 0, oy = 0, used = 0;
        auto& me = world.sides()[playerSide_];
        while (std::sscanf(o, "%d:%d:%d%n", &k, &ox, &oy, &used) == 3) {
            int i = me.firstUnit;
            for (int n = 0; i != -1 && n < k; ++n) i = me.nextObject(i);
            if (i != -1) world.orderMove(playerSide_, i, ox, oy);
            o += used;
            if (*o == ';') ++o;
        }
    }
    for (int t = 0; t < cfg_.ticks; ++t) {
        // --vfx-demo --ticks N: the demo's scene runs in the pre-ticks too (screenshots at a fixed tick).
        if (cfg_.vfxDemo)
            vfxDemoTick(world, cfg_.at ? cfg_.at->first * 32 : world.width() * 16, cfg_.at ? cfg_.at->second * 32 : world.height() * 16);
        if (replayPlayer_) {  // a replay (--replay FILE --ticks N --screenshot): its own orders
            if (replayPlayer_->done(world)) break;
            replayPlayer_->step(world);
        } else {
            // D2K_DEMO_GIVE=T (screenshots of "Transfers to allies"): at pre-tick T an allied player gives this player its
            // first few ground units and 1000 credits (orders like any other; the notices show in the frame).
            static const int demoGive = std::getenv("D2K_DEMO_GIVE") ? std::atoi(std::getenv("D2K_DEMO_GIVE")) : -1;
            if (demoGive >= 0 && world.gameTicks() == static_cast<std::uint32_t>(demoGive))
                for (int s = 0; s < game::kMaxSides; ++s) {
                    if (!world.canGiveUnits(s, playerSide_)) continue;
                    std::vector<int> v;
                    const game::Side& sd = world.sides()[std::size_t(s)];
                    for (int i = sd.firstUnit; i != -1 && v.size() < 4; i = sd.nextObject(i))
                        if (world.unitTransferable(s, i)) v.push_back(i);
                    world.orderGiveUnits(s, playerSide_, v);
                    world.orderSendCredits(s, playerSide_, 1000);
                    break;
                }
            spawnAtHook(world);  // D2K_SPAWN_AT (check)
            world.tick();
            coopAfterTick(world);
        }
    }
    // Check of the build-up look (render/buildup_fx.hpp): D2K_BUILDUP=<0..1>[s] puts every building
    // at that point of its build-up (s: of its sale). Debug, before the first frame.
    if (const char* bu = std::getenv("D2K_BUILDUP")) {
        const float p = std::clamp(float(std::atof(bu)), 0.0f, 1.0f);
        const bool sell = std::strchr(bu, 's') != nullptr;
        const auto& T = world.rules().templates->bin;
        if (std::strchr(bu, 'g')) {  // g: a gallery from cell (2, 2): a row of buildings per house (sides 0..2)
            static const char* kHouse[] = {"ATREIDES ", "HARKONNEN ", "ORDOS "};
            static const char* kRow[] = {"CONSTRUCTION YARD", "REFINERY", "BARRACKS", "WIND TRAP", "HEAVY FACTORY", "PALACE"};
            // D2K_BUILDUP_AT=x,y moves the gallery; D2K_BUILDUP_ROW="REFINERY,HEAVY FACTORY" picks its buildings,
            // D2K_BUILDUP_HOUSES=n its rows (drop-in recordings, docs/3d-mode.md "Drop-in build-up").
            int gx = 2, gy = 2, houses = 3;
            if (const char* at = std::getenv("D2K_BUILDUP_AT")) std::sscanf(at, "%d,%d", &gx, &gy);
            if (const char* hs = std::getenv("D2K_BUILDUP_HOUSES")) houses = std::clamp(std::atoi(hs), 1, 3);
            std::vector<std::string> row(std::begin(kRow), std::end(kRow));
            if (const char* r = std::getenv("D2K_BUILDUP_ROW")) {
                row.clear();
                std::string s = r;
                for (std::size_t a = 0; a <= s.size();) {
                    const std::size_t e = std::min(s.find(',', a), s.size());
                    if (e > a) row.push_back(s.substr(a, e - a));
                    a = e + 1;
                }
            }
            for (int h = 0; h < houses; ++h) {
                world.sides()[std::size_t(h)].house = h;
                int x = gx;
                for (const std::string& n : row)
                    for (int ty = 0; ty < int(T.buildingCount); ++ty)
                        if (std::string(kHouse[h]) + n == T.buildingNames[ty]) {
                            demoAddBuilding(world, h, ty, x, gy + h * 5, true, true, true);  // (on buildable ground only)
                            x += std::max(1, int(T.buildings[ty].artWidth) / 32) + 1;
                            break;
                        }
            }
        }
        for (auto& sd : world.sides())
            for (int i = sd.firstBuilding; i >= 0; i = sd.nextObject(i)) {
                auto& b = sd.buildings[std::size_t(i)];
                const auto& bt = T.buildings[b.type];
                const int n = bt.buildupArt < formats::kMaxBuildingTypes ? T.buildupArtFrames[bt.buildupArt] : 0;
                if (n <= 0 || bt.specialBehavior == game::building_behaviour::kWall ||
                    bt.specialBehavior == game::building_behaviour::kConcrete)
                    continue;
                b.flags |= sell ? game::building_flags::kSelling : game::building_flags::kBuildup;
                b.buildupCounter = std::uint8_t(std::clamp(int(std::lround(p * 3 * n)), sell ? 1 : 0, 3 * n - 1));
                SDL_Log("D2K_BUILDUP: %s at %d %d (side %d)", T.buildingNames[b.type], b.tileX, b.tileY, b.side);
            }
    }
    if (!cfg_.split || cfg_.splitPlayer == 0) speech().reset();  // FUN_0046f980 at mission start
    if (cfg_.selectAll) unitResponse(false);  // --select: the selection answers, as after a select click
    // D2K_MOVE_DEMO=1 with --select (screenshot of the target lines): every selected unit gets one plain move order, 6 cells
    // east. D2K_TARGET_LINES=off|brief|always sets the lines mode and D2K_RULE_DEMO=1 turns "Concrete: Not needed" on in the
    // Options after the game started (screenshot of the pause menu's "next game" tags). One-frame runs never save settings.
    if (const char* e = std::getenv("D2K_TARGET_LINES"))
        settings_.targetLines = std::string(e) == "off" ? Settings::TargetLines::Off : std::string(e) == "always" ? Settings::TargetLines::Always : Settings::TargetLines::Brief;
    if (std::getenv("D2K_RULE_DEMO")) {
        settings_.noBuildingDecay = !rulesRef_.noBuildingDecay;
        settings_.modernMovement = !rulesRef_.modernMovement;
        settings_.veterancy = !rulesRef_.veterancy;
    }
    if (cfg_.selectAll && std::getenv("D2K_MOVE_DEMO")) {
        auto& me = world.sides()[playerSide_];
        for (int i = me.firstUnit; i != -1; i = me.nextObject(i))
            if (me.units[i].selected) world.orderMove(playerSide_, i, std::clamp(me.units[i].blockFromX + 6, 0, world.width() - 1), me.units[i].blockFromY);
        world.tick();
    }
    // D2K_SHIFT_QUEUE_DEMO=1 with --select (check / screenshot of the target lines): every selected unit gets a
    // Shift-queued list (move 6 cells east, attack-move 6 south, move back west) and the world runs one tick.
    if (cfg_.selectAll && std::getenv("D2K_SHIFT_QUEUE_DEMO")) {
        auto& me = world.sides()[playerSide_];
        const std::size_t from = world.pendingOrderCount();
        for (int i = me.firstUnit; i != -1; i = me.nextObject(i)) {
            const game::Unit& u = me.units[i];
            if (!u.selected) continue;
            const int x = std::clamp(u.blockFromX + 6, 0, world.width() - 1), y = std::clamp(u.blockFromY + 6, 0, world.height() - 1);
            world.orderMove(playerSide_, i, x, u.blockFromY);
            world.orderAttackMove(playerSide_, i, x, y);
            world.orderMove(playerSide_, i, u.blockFromX, y);
        }
        world.queueOrdersSince(from);
        world.tick();
    }
    if (cfg_.selectAll && std::getenv("D2K_SELECT") && std::string(std::getenv("D2K_SELECT")) == "factory")
        centreOnSelection();  // (check: the selected factory in view)
    if (infantryAtlas_) infantryAtlas_->reset();
    if (machineryAtlas_) machineryAtlas_->reset();
    if (models3d_) models3d_->settle();  // Assemble: the buildings that stand at the start do not assemble
    motion_.reset();
    drive_.reset();
    camSmooth_.reset();
    vmClock_ = -1;
    minimap_->reset(world, playerSide_);
    // Open the view on the player's first building or unit (unless --at is given).
    if (!cfg_.at) {
        const auto& me = world.sides()[playerSide_];
        int tx = -1, ty = -1;
        if (me.firstBuilding != -1) { tx = me.buildings[me.firstBuilding].tileX + 1; ty = me.buildings[me.firstBuilding].tileY + 1; }
        else if (me.firstUnit != -1) { tx = me.units[me.firstUnit].tileX(); ty = me.units[me.firstUnit].tileY(); }
        if (tx >= 0) {
            layout();
            cam_.x = tx * 32.0f - viewW_ / (2 * cam_.zoom);
            cam_.y = ty * 32.0f - viewH_ / (2 * cam_.zoom);
        }
    }
    tickAccumulator_ = 0;
    messageLog_.clear();
    placingType_ = -1;
    endSeenAt_ = 0;
    leftDown_ = repairDrag_ = dragging_ = minimapDrag_ = false;
    cursorMode_ = 0;
    snapCamera_ = true;
    orderFeedback_.clear();
    flickerClock_ = 0;
}

// The pause menu / end prompt buttons: the World is replaced at the start of the next update(), never in the middle
// of a frame that still holds references to the old one (renderFrame's `world`, the multiplayer shroud view).
void Session::requestRestart() { restartPending_ = true; }

void Session::restart() {
    restartPending_ = false;
    SDL_Log("Restarting %s", data_->start.map.c_str());
    // Not a multiplayer game, a replay or a loaded save: the restart takes the current Options -> Game rules.
    if (!data_->start.mp && !replay_ && !loadedFromSave_) {
        data_->start.takeRulesFromSettings();
        data_->start.imperialGuardRule = settings_.imperialGuard ? 1 : 0;  // (part of the skirmish setup: no "from settings" there)
    }
    if (data_->start.freshSeed && !data_->start.mp) data_->start.seed = newGameSeed();  // (the original seeds again on a restart too)
    createWorld();
    SDL_Log("Restart rules: concrete %s, unit movement %s", world_->noBuildingDecay() ? "Not needed" : "Original", world_->modernMovement() ? "Modern" : "Original");
    paused_ = false;
    tacticalPaused_ = false;
    endSeenAt_ = 0;
    replayShown_ = false;
    last_ = SDL_GetTicksNS();
}

void Session::showPausePage(const std::string& name) {
    setPaused(true);
    if (name == "pause-hud-width") {
        showPauseOptions();
        hudEditor_.open(settings_);
        return;
    }
    if (name.rfind("pause-cheats", 0) == 0 && !settings_.enhancedMenus()) {
        openCheats(false);
        if (name.size() > 13) cheatMenu_->setTab(name.substr(13));
        return;
    }
    if (!settings_.enhancedMenus() && !cfg_.split && name.rfind("pause-options", 0) != 0 && name != "pause-keys" && name != "pause-adjust") {
        pendingPage_ = name;
        return;
    }
    if (name == "pause-adjust") {  // the live adjust mode of the options page (screenshots)
        showPauseOptions();
        openLiveAdjust();
    }
    else if (name == "pause-keys") {  // the in-game Controls -> Key bindings page
        showPauseOptions();
        pauseOptionsTab_ = 1;
        pauseKeysOpen_ = true;
    }
    else if (name.rfind("pause-options", 0) == 0) {
        // pause-options[-general|-controls|-rules|-graphics]: that tab; -end: the Graphics tab scrolled to the bottom (the
        // display rows), -mid: its middle.
        showPauseOptions();
        if (name == "pause-options-controls") pauseOptionsTab_ = 1;
        else if (name == "pause-options-rules") pauseOptionsTab_ = 2;
        else if (openControlsTopic(name.substr(std::min(name.size(), std::size_t(14))))) pauseOptionsTab_ = 1;  // pause-options-orders ...
        else if (openRulesTopic(name.substr(std::min(name.size(), std::size_t(14))))) pauseOptionsTab_ = 2;     // pause-options-economy ...
        else if (name == "pause-options-interface") pauseOptionsTab_ = int(OptionsTab::Interface);
        else if (name == "pause-options-mods") pauseOptionsTab_ = int(OptionsTab::Mods);
        else if (name == "pause-options-graphics" || name == "pause-options-end" || name == "pause-options-mid") pauseOptionsTab_ = 3;
        else pauseOptionsTab_ = 0;
        if (name == "pause-options-end") pauseOptionsScroll_ = 1e6f;
        if (name == "pause-options-mid") pauseOptionsScroll_ = 280.0f;
    }
    else if (name == "pause-briefing" || name == "pause-briefing-end") {  // -end: scrolled to the bottom
        if (hasBriefing()) openBriefing();
        if (name == "pause-briefing-end") briefingScroll_ = 1e6f;
    }
    else if (name == "pause-save") showPauseSlots(true);
    else if (name == "pause-load") showPauseSlots(false);
    else if (name.rfind("pause-cheats", 0) == 0) {  // pause-cheats[-money|-tech|-build|-deliver|-spawn|-toggles]
        openCheats(true);
        if (name.size() > 13) cheatMenu_->setTab(name.substr(13));
    }
}

// The in-game briefing page of this game (CInterface__Create: IG<h><n>MIS.UID), "" = none:
// skirmish (INGAME_SKIRMISH has no Briefing button).
std::string Session::recapFile() const {
    const GameStart& st = data_->start;
    int house = 0, mission = 0;
    // (campaignHouse 3 = custom missions, 4 = community campaigns: platform/community_menu.hpp)
    if (!st.skirmish && st.campaignHouse < 3 && CampaignScreens::parseCampaignMap(st.map, house, mission))
        return std::string("IG") + "AHO"[house] + std::to_string(mission) + "MIS";
    if (!st.skirmish && st.campaignHouse >= 3) {
        // Custom missions: the patch's IG<house>0MIS page with the mission's own briefing.
        const int h = std::clamp(world_->sides()[std::size_t(std::clamp(playerSide_, 0, 7))].house, 0, 2);
        return std::string("IG") + "AHO"[h] + "0MIS";
    }
    return {};
}

// The text of the RECAP page for the Enhanced pause menu: its list box's "EnterText" keys in
// order (Text.UIB in the current language: "Mission 1", then the IG_ text with the objective);
// a key without text (custom missions) is the mission's own briefing.
void Session::buildBriefing() {
    if (briefingBuilt_) return;
    briefingBuilt_ = true;
    briefingHeading_.clear();
    briefingText_.clear();
    const GameStart& st = data_->start;
    if (st.skirmish) return;
    bool usedOwn = false;
    auto add = [&](std::string t) {
        const auto blank = [](char ch) { return ch == ' ' || ch == '\n' || ch == '\r'; };
        while (!t.empty() && blank(t.back())) t.pop_back();
        std::size_t lead = 0;
        while (lead < t.size() && blank(t[lead])) ++lead;
        t.erase(0, lead);
        if (t.empty()) return;
        if (!briefingText_.empty()) briefingText_ += "\n\n";
        briefingText_ += t;
    };
    if (const std::string recap = recapFile(); !recap.empty()) {
        OriginalUi res(r_);
        res.setData(data_->dataDir, &data_->text);
        if (const formats::UilPage* p = res.page(recap)) {
            bool first = true;
            for (const auto& w : p->widgets) {
                if (w.kind != "LISTBOX") continue;
                for (const auto& c : w.commands()) {
                    if (c.rfind("EnterText ", 0) != 0) continue;
                    std::string t = uiUtf8(res.text(c.substr(10)));
                    if (t.empty() && !usedOwn) { t = st.briefing; usedOwn = true; }
                    if (first && !t.empty() && t.find('\n') == std::string::npos && t.size() < 40) briefingHeading_ = t;
                    else add(t);
                    first = false;
                }
            }
        }
    }
    if (!usedOwn && briefingText_.empty()) add(st.briefing);
    // Co-op: the mission's co-op note (CoopBriefing=, 0.0.7) after the briefing.
    if (!st.coopBriefing.empty()) add(std::string(render::tr("Co-op")) + ": " + st.coopBriefing);
}

bool Session::hasBriefing() {
    buildBriefing();
    return !briefingText_.empty();
}

void Session::ensurePages(Ui& ui) {
    if (pages_) return;
    pages_ = std::make_unique<InGamePages>(r_, ui, settings_);
    const GameStart& st = data_->start;
    pages_->setup(data_->dataDir, &data_->text, st.skirmish, recapFile(), st.briefing);
    pages_->saveGame = [this](int slot, const std::string& name, std::string& err) { return saveToSlot(slot, err, name); };
}

// HandleBattlefieldClick 0x4433a0: INGAME / INGAME_SKIRMISH over the battlefield.
void Session::drawOriginalMenu(Ui& ui) {
    ensurePages(ui);
    if (pauseOpened_ || pages_->empty()) {  // never an empty stack while paused (no way out)
        pauseOpened_ = false;
        if (pendingPage_.empty() || !pages_->openByName(pendingPage_)) pages_->openMenu();
        pendingPage_.clear();
    }
    pages_->canSave = myEndState() == game::GameEnd::None && !savesDir().empty() && !data_->start.editorTest;
    pages_->gameRunning = myEndState() == game::GameEnd::None;
    const InGameAction a = pages_->frame();
    for (const MenuSound& m : pages_->takeSounds()) uiSound(m.name.c_str());
    switch (a.kind) {
    case InGameAction::None: break;
    case InGameAction::Options:
        showPauseOptions();
        ui.resetFocus(0);
        break;
    case InGameAction::Cheats: if (ruleCheats()) openCheats(true); break;
    case InGameAction::Resume: setPaused(false); break;
    case InGameAction::Load:
        if (!a.loadBlock.empty()) { notice_ = a.loadBlock; break; }
        loadSlot_ = a.slot;
        result_ = SessionResult::LoadGame;
        break;
    case InGameAction::Abort: result_ = SessionResult::QuitToMenu; break;
    case InGameAction::Restart: requestRestart(); break;
    }
}

// Upgrade reminder (Settings::upgradeReminder): the UPGRADE button's glow this frame, 0..1 (a smooth sine, one
// breath per 1.8 s), or -1 when the reminder is off. D2K_UPGRADE_PULSE_PHASE=0..1 holds it (screenshots).
float Session::upgradePulse() const {
    if (!settings_.upgradeReminder) return -1;
    if (const char* e = std::getenv("D2K_UPGRADE_PULSE_PHASE"); e && *e) return std::clamp(float(std::atof(e)), 0.0f, 1.0f);
    return 0.5f - 0.5f * std::cos(float(SDL_GetTicks() % 1800) / 1800.0f * 6.2831853f);
}

// "Show last enemies" (not original; owner 2026-12-09; presentation only).
float Session::lastEnemyPulse() const {
    if (const char* e = std::getenv("D2K_LAST_ENEMIES_PHASE"); e && *e) return std::clamp(float(std::atof(e)), 0.0f, 1.0f);
    return 0.5f - 0.5f * std::cos(float(SDL_GetTicks() % 1400) / 1400.0f * 6.2831853f);
}

namespace {
// A ring of radius `rad` (screen pixels) as a line loop, `t` lines thick.
void lastEnemyRing(SDL_Renderer* r, float cx, float cy, float rad, float t) {
    constexpr int kSeg = 28;
    SDL_FPoint pts[kSeg + 1];
    for (int k = 0; k < std::max(1, int(std::lround(t))); ++k) {
        const float rr = rad + float(k);
        for (int i = 0; i <= kSeg; ++i) {
            const float a = float(i) / kSeg * 6.2831853f;
            pts[i] = SDL_FPoint{cx + std::cos(a) * rr, cy + std::sin(a) * rr};
        }
        SDL_RenderLines(r, pts, kSeg + 1);
    }
}
}  // namespace

void Session::drawLastEnemyBlips(const std::function<bool(float, float, float&, float&)>& toMinimap, float scale) {
    if (lastEnemies_.empty()) return;
    const float p = lastEnemyPulse();
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    for (const auto& e : lastEnemies_) {
        float sx = 0, sy = 0;
        if (!toMinimap(e.x, e.y, sx, sy)) continue;
        SDL_SetRenderDrawColor(r_, 255, 70, 40, Uint8(255 - 150 * p));
        lastEnemyRing(r_, sx, sy, (3.0f + 6.0f * p) * scale, std::max(1.0f, 1.5f * scale));
        SDL_SetRenderDrawColor(r_, 255, 230, 120, 255);
        const float d = std::max(1.0f, 1.5f * scale);  // (a bright core over the unit's dot)
        const SDL_FRect dot{sx - d, sy - d, 2 * d, 2 * d};
        SDL_RenderFillRect(r_, &dot);
    }
}

void Session::drawLastEnemyMarkers(const std::function<bool(float, float, float&, float&)>& toScreen, const SDL_FRect& area,
                                   float scale) {
    if (lastEnemies_.empty() || area.w <= 0 || area.h <= 0) return;
    const float p = lastEnemyPulse();
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    const float cx = area.x + area.w / 2, cy = area.y + area.h / 2;
    struct Off {
        float wx, wy, sx, sy, d;
    };
    std::vector<Off> off;
    for (const auto& e : lastEnemies_) {
        float sx = 0, sy = 0;
        if (!toScreen(e.x, e.y, sx, sy)) continue;
        if (sx >= area.x && sx < area.x + area.w && sy >= area.y && sy < area.y + area.h) {
            // On screen: a pulsing ring around the unit.
            SDL_SetRenderDrawColor(r_, 255, 70, 40, Uint8(230 - 140 * p));
            lastEnemyRing(r_, sx, sy, (18.0f + 8.0f * p) * scale, std::max(1.0f, 1.5f * scale));
            continue;
        }
        off.push_back({e.x, e.y, sx, sy, (sx - cx) * (sx - cx) + (sy - cy) * (sy - cy)});
    }
    // Off screen: one marker per group, nearest first; a group = the units within 8 cells of its nearest one, which
    // the marker points at.
    std::sort(off.begin(), off.end(), [](const Off& a, const Off& b) { return a.d < b.d; });
    std::vector<bool> used(off.size(), false);
    const float m = 22 * scale;  // the markers' distance from the edge
    for (std::size_t i = 0; i < off.size(); ++i) {
        if (used[i]) continue;
        int n = 0;
        for (std::size_t j = i; j < off.size(); ++j)
            if (!used[j] && std::hypot(off[j].wx - off[i].wx, off[j].wy - off[i].wy) <= 8 * 32.0f) used[j] = true, ++n;
        float dx = off[i].sx - cx, dy = off[i].sy - cy;
        const float len = std::hypot(dx, dy);
        const float hw = area.w / 2 - m, hh = area.h / 2 - m;
        if (len < 1 || hw <= 0 || hh <= 0) continue;
        dx /= len, dy /= len;
        // Where the ray from the centre leaves the inset area.
        const float t = std::min(std::abs(dx) > 1e-4f ? hw / std::abs(dx) : 1e30f, std::abs(dy) > 1e-4f ? hh / std::abs(dy) : 1e30f);
        const float ax = cx + dx * t, ay = cy + dy * t;
        const float sz = (18.0f + 4.0f * p) * scale;
        const float nx = -dy, ny = dx;  // the arrow's sideways axis
        const SDL_FColor fill{1.0f, 0.30f, 0.16f, 0.95f - 0.35f * p}, dark{0.08f, 0.02f, 0.0f, 0.75f};
        // A notched dart (tip, two wings, the notch between them): reads as a direction at any angle.
        auto dart = [&](float tipX, float tipY, float back, float half, SDL_FColor c) {
            const SDL_FPoint tip{tipX, tipY}, l{tipX - dx * back + nx * half, tipY - dy * back + ny * half},
                notch{tipX - dx * back * 0.62f, tipY - dy * back * 0.62f}, r{tipX - dx * back - nx * half, tipY - dy * back - ny * half};
            const SDL_Vertex v[6] = {{tip, c, {0, 0}}, {l, c, {0, 0}}, {notch, c, {0, 0}},
                                     {tip, c, {0, 0}}, {notch, c, {0, 0}}, {r, c, {0, 0}}};
            SDL_RenderGeometry(r_, nullptr, v, 6, nullptr, 0);
        };
        const float tipX = ax + dx * sz * 0.7f, tipY = ay + dy * sz * 0.7f;
        dart(tipX + dx * 2.5f * scale, tipY + dy * 2.5f * scale, sz * 1.4f + 4 * scale, sz * 0.62f + 2.5f * scale, dark);  // outline
        dart(tipX, tipY, sz * 1.4f, sz * 0.55f, fill);
        // A pulsing ring behind the arrow, and the group's size when it holds more than one unit.
        SDL_SetRenderDrawColor(r_, 255, 90, 50, Uint8(200 - 150 * p));
        lastEnemyRing(r_, ax - dx * sz * 0.2f, ay - dy * sz * 0.2f, sz * (0.9f + 0.5f * p), std::max(1.0f, scale));
        if (n > 1 && text_) {
            const std::string label = std::to_string(n);
            const float ts = std::max(1.0f, std::round(1.5f * scale));
            const float lx = ax - dx * sz * 1.7f - text_->width(label, ts) / 2, ly = ay - dy * sz * 1.7f - text_->height(ts) / 2;
            text_->draw(label, lx + ts, ly + ts, render::Colour{0, 0, 0, 200}, ts);
            text_->draw(label, lx, ly, render::Colour{255, 225, 170, 255}, ts);
        }
    }
}

bool Session::tacticalPauseAvailable() const {
    // Single-player only - every session is one today (no network play); a running game.
    if (cfg_.split) return ruleTacticalPause() && world_ && !(cfg_.split->end[0] != SplitEnd::Playing && cfg_.split->end[1] != SplitEnd::Playing);
    return ruleTacticalPause() && world_ && !net_ && myEndState() == game::GameEnd::None;  // (network pause: Phase C)
}

void Session::toggleTacticalPause() {
    if (cfg_.split) tacticalPaused_ = cfg_.split->tacticalBy >= 0;  // (one for both halves)
    if (!tacticalPaused_ && !tacticalPauseAvailable()) return;
    tacticalPaused_ = !tacticalPaused_;
    if (cfg_.split) cfg_.split->tacticalBy = tacticalPaused_ ? cfg_.splitPlayer : -1;
    last_ = SDL_GetTicksNS();  // the resume starts from the held phase (update() takes no dt for the pause)
    SDL_Log("Tactical pause %s (tick %u)", tacticalPaused_ ? "on" : "off", world_->gameTicks());
}

void Session::setPaused(bool p) {
    if (cfg_.split) {  // one pause menu for both halves
        int& menuOf = cfg_.split->menuOf;
        if (p && menuOf >= 0 && menuOf != cfg_.splitPlayer) return;
        if (p) menuOf = cfg_.splitPlayer;
        else if (menuOf == cfg_.splitPlayer) menuOf = -1;
    }
    if (p) {
        ping_ = {};
        cancelRadarDrag();
    }
    if (command_) command_->cancelPress();
    if (!p) hudEditor_.active = false;
    if (p && !paused_) { pauseOpened_ = true; pauseOptions_ = false; liveAdjust_ = false; pauseSlots_ = 0; pauseBriefing_ = false; }
    if (!p) OptionClips::release();  // the options' hover clips
    paused_ = p;
    attackMoveArmed_ = rallyArmed_ = false;
    leftDown_ = repairDrag_ = dragging_ = minimapDrag_ = false;
    last_ = SDL_GetTicksNS();
}

game::GameEnd Session::endState() const { return myEndState(); }

bool Session::ruleExtendedQueue() const {
    return mpGame() ? (world_->mpRules() & game::mp_rules::kExtendedQueue) != 0 : settings_.extendedQueue();
}
bool Session::ruleAttackMove() const {
    return mpGame() ? (world_->mpRules() & game::mp_rules::kAttackMove) != 0 : settings_.attackMove;
}
// Never in multiplayer; always in a map editor Test game (docs/map-editor.md: reveal, instant build, spawn).
bool Session::ruleCheats() const { return !mpGame() && (settings_.cheats || data_->start.editorTest); }
bool Session::ruleTacticalPause() const {
    return mpGame() ? (world_->mpRules() & game::mp_rules::kTacticalPause) != 0 : settings_.tacticalPause;
}
int Session::ruleTicksPerSecond() const {
    return data_->start.mp ? Settings::gameTicksPerSecond(data_->start.mp->gameSpeed) : settings_.ticksPerSecond();
}
game::GameEnd Session::myEndState() const {
    if (cfg_.gameEnd) return cfg_.gameEnd == 1 ? game::GameEnd::Won : game::GameEnd::Lost;  // --game-end (screenshots)
    return mpGame() ? world_->gameEndState(playerSide_) : world_->gameEndState();
}

void Session::cycleViewSide() {
    if (!mpGame()) return;
    for (int k = 1; k <= game::kMaxSides; ++k) {
        const int s = (playerSide_ + k) % game::kMaxSides;
        if (!world_->isHuman(s)) continue;
        for (auto& side : world_->sides()) {  // selection is per viewer: start the new view clean
            for (int i = side.firstUnit; i != -1; i = side.nextObject(i)) side.units[i].selected = false;
            for (int i = side.firstBuilding; i != -1; i = side.nextObject(i)) side.buildings[i].selected = false;
        }
        playerSide_ = s;
        world_->setViewSide(s);
        mapRenderer_->playerSide = playerSide_;
        minimap_->reset(*world_, playerSide_);
        placingType_ = -1;
        SDL_Log("Multiplayer: now viewing side %d", s);
        return;
    }
}

game::ScoreInput Session::scoreInput() const {
    game::ScoreInput in;
    for (int i = 0; i < game::kMaxSides; ++i) {
        const game::Side& s = world_->sides()[static_cast<std::size_t>(i)];
        in.sides[i] = {s.participates, s.house, s.unitsLost, s.buildingsLost, s.spiceHarvested,
                       s.unitsKilled, s.buildingsKilled, std::max(0, world_->playerColor(i))};
    }
    in.mySide = playerSide_;
    in.myHouse = std::clamp(world_->sides()[static_cast<std::size_t>(std::clamp(playerSide_, 0, game::kMaxSides - 1))].house, 0, 2);
    in.lost = endState() == game::GameEnd::Lost;
    return in;
}

bool Session::saveToSlot(int slot, std::string& error, const std::string& name, bool quiet) {
    game::SaveMeta m = saveMetaOf(data_->start, playerSide_);
    if (!name.empty()) m.name = name;
    m.savedAt = static_cast<std::int64_t>(std::time(nullptr));
    m.cameraX = cam_.x;
    m.cameraY = cam_.y;
    m.cameraZoom = cam_.zoom / ppp_;  // in points: the same view at either render resolution
    m.gameTicks = world_->gameTicks();
    for (const LogLine& l : messageLog_) m.messages.push_back({l.text, l.until});
    if (!writeSaveSlot(slot, game::writeSaveFile(m, *world_), error)) return false;
    if (!quiet) mentatSpeech("GAMESAVED", true);  // FUN_00474e20 (autosaves are silent)
    SDL_Log("Saved %s (tick %u) to %s", m.name.c_str(), m.gameTicks, slotPath(slot).c_str());
    return true;
}

// Auto save (not original; GitHub #16): every Settings::autoSave minutes of game time (at the chosen game speed) into
// the next of the three rotating autosave slots, and once when the mission is won ("<mission> - won"). Single player
// only (not multiplayer, not a replay), never during the game-end sequence, only in a normal run (cfg_.autoSaves).
// Uses the normal save writer (no format change); silent (no "game saved" speech), one log line.
void Session::autoSaveTick() {
    if (!cfg_.autoSaves || !world_ || world_->multiplayer() || replayPlayer_) return;
    const game::GameEnd end = myEndState();
    const std::uint32_t now = world_->gameTicks();
    auto write = [&](const std::string& name) {
        const int slot = nextAutoSaveSlot();
        std::string err;
        if (saveToSlot(slot, err, name, true)) SDL_Log("Auto save: slot %d%s%s", slot - kSaveSlots + 1, name.empty() ? "" : " - ", name.c_str());
        else SDL_Log("Auto save failed: %s", err.c_str());
    };
    if (end == game::GameEnd::Won) {
        if (!autoSavedWon_) {
            autoSavedWon_ = true;
            const game::SaveMeta m = saveMetaOf(data_->start, playerSide_);
            const std::string& name = m.name.empty() ? m.map : m.name;
            const bool chinese = formats::lang::activeCodepage() == formats::lang::kUtf8;
            write((chinese ? uiUtf8(name) : name) + " - " + render::tr("won"));
        }
        return;
    }
    // D2K_AUTOSAVE_EVERY=N (tests): an autosave every N game ticks, whatever the setting says.
    static const int testEvery = [] { const char* e = std::getenv("D2K_AUTOSAVE_EVERY"); return e ? std::atoi(e) : 0; }();
    if (end != game::GameEnd::None || (settings_.autoSave <= 0 && testEvery <= 0)) return;
    if (lastAutoSaveTick_ == UINT32_MAX || now < lastAutoSaveTick_) lastAutoSaveTick_ = now;  // (start / load / restart)
    const std::uint32_t every = testEvery > 0 ? std::uint32_t(testEvery)
                                              : std::uint32_t(settings_.autoSave) * 60u * std::uint32_t(std::max(1, settings_.ticksPerSecond()));
    if (now - lastAutoSaveTick_ < every) return;
    lastAutoSaveTick_ = now;
    write({});
}

void Session::applySave(const game::SaveMeta& meta, std::span<const std::uint8_t> worldSection) {
    loadedFromSave_ = true;
    game::loadWorldState(*world_, worldSection, meta.version);
    awards_ = {};
    allyMenu_ = {};
    ping_ = {};
    rulesRef_.repairAirlift = world_->repairAirlift();
    if (world_->sardaukarDropType() >= 0) rulesRef_.imperialGuard = world_->imperialGuardType() >= 0;
    rulesRef_.smarterHarvesters = world_->smarterHarvesters();
    rulesRef_.onSite = world_->onSite();
    // (These rules live in the world section, not in the save's header: Restart keeps the save's rules.)
    data_->start.onSiteRule = world_->onSite() ? 1 : 0;
    data_->start.repairAirliftRule = world_->repairAirlift() ? 1 : 0;
    data_->start.smarterHarvestersRule = world_->smarterHarvesters() ? 1 : 0;
    if (world_->sardaukarDropType() >= 0) data_->start.imperialGuardRule = world_->imperialGuardType() >= 0 ? 1 : 0;
    groups_.setUseWorld(!world_->multiplayer());
    groups_.clear();  // (single player: the groups come with the save, in Unit::groupId)
    if (infantryAtlas_) infantryAtlas_->reset();
    if (machineryAtlas_) machineryAtlas_->reset();
    if (models3d_) models3d_->settle();  // Assemble: a loaded game's buildings stand finished
    if (world_->multiplayer()) world_->setViewSide(playerSide_);  // the viewer stays (multiplayer)
    else playerSide_ = world_->mySide();
    mapRenderer_->playerSide = playerSide_;
    cam_.x = meta.cameraX;
    cam_.y = meta.cameraY;
    if (meta.cameraZoom > 0.1f && settings_.enhanced()) cam_.zoom = meta.cameraZoom * ppp_;
    if (cfg_.at) {  // --load N --at X Y (checks): look at that cell instead of the saved camera
        int vw = 0, vh = 0;
        d2k::platform::currentRenderOutputSize(r_, &vw, &vh);
        cam_.x = cfg_.at->first * 32.0f - vw / (2 * cam_.zoom);
        cam_.y = cfg_.at->second * 32.0f - vh / (2 * cam_.zoom);
    }
    motion_.reset();
    drive_.reset();
    camSmooth_.reset();
    vmClock_ = -1;
    snapCamera_ = true;
    minimap_->reset(*world_, playerSide_);
    tickAccumulator_ = 0;
    messageLog_.clear();
    placingType_ = -1;
    cursorMode_ = 0;
    endSeenAt_ = 0;
    leftDown_ = repairDrag_ = dragging_ = minimapDrag_ = false;
    orderFeedback_.clear();
    last_ = SDL_GetTicksNS();
    speech().reset();                       // FUN_0046f980 (LoadGame 0x4418b0)
    mentatSpeech("GAMELOADED", true);   // Game__MainLoopFrame 0x448bfa after a load
    SDL_Log("Loaded %s at tick %u (side %d)", meta.name.c_str(), world_->gameTicks(), playerSide_);
}

// Tilt with zoom (Settings::tiltWithZoom; docs/3d-mode.md): how far the zoom's tilt is from the default tilt, which the
// manual tilt (camTilt_, default kDefaultTilt) is added to. 0 when off, in 2D or with a scripted / explicit tilt.
float Session::tiltZoomDelta() const {
    if (!settings_.tiltWithZoom || tiltAbsolute_ || !view3d()) return 0.0f;
    return render3d::Camera3D::tiltForZoom(cam_.zoom / std::max(ppp_, 0.01f)) - render3d::Camera3D::kDefaultTilt;
}

// A manual tilt kept so that the shown tilt (with the zoom's) stays within the camera's range.
float Session::clampManualTilt(float t) const {
    const float d = tiltZoomDelta();
    return std::clamp(t, render3d::Camera3D::kMinTilt - d, maxShownTilt() - d);
}

// Zoom-out limit (Settings::zoomLimit; docs/3d-mode.md "Zoom-out limit"): the camera may not look as far towards the
// horizon with a limit on (Free: the camera's own range). Previews frame their own shots.
float Session::maxShownTilt() const {
    if (cfg_.presetPreview) return render3d::Camera3D::kMaxTilt;
    return render::zoomLimitMaxTilt(static_cast<int>(settings_.zoomLimit), render3d::Camera3D::kMaxTilt);
}

// The tilt the 3D camera shows at `zoom` (view px per world px): the manual tilt, Tilt with zoom's curve, the caps
// (as the pose in render() and Renderer3D::constrainPose).
float Session::shownTiltAt(float zoom) const {
    float t = camTilt_;
    if (settings_.tiltWithZoom && !tiltAbsolute_)
        t += render3d::Camera3D::tiltForZoom(zoom / std::max(ppp_, 0.01f)) - render3d::Camera3D::kDefaultTilt;
    t = std::clamp(t, render3d::Camera3D::kMinTilt, maxShownTilt());
    if (const render3d::Renderer3D* v = view3d()) {
        float yaw = camYaw_;
        v->constrainPose(yaw, t);
    }
    return t;
}

// The smallest zoom the Zoom-out limit allows: the view (the visible battlefield, viewW_ x viewH_) shows at most the
// limit's ground area (render/zoom_limit.hpp) - in 3D the camera's ground footprint at the tilt it would show there.
// 0 = no limit (Free, Original graphics, previews). Never above the view's zoom-in end.
float Session::zoomLimitMin() const {
    if (cfg_.presetPreview || classicUi() || viewW_ <= 0 || viewH_ <= 0) return 0.0f;
    const float area = render::zoomLimitArea(static_cast<int>(settings_.zoomLimit));
    if (!(area > 0)) return 0.0f;
    const float vw = float(viewW_), vh = float(viewH_);
    if (!view3d()) return std::min(render::minZoomForArea(vw, vh, area), render::kMaxZoom2D * ppp_);
    // 3D: Tilt with zoom lowers the camera as it zooms in (a larger footprint): from the view's zoom-out end, step to
    // the zoom whose footprint fits at its own tilt (rising; settles within a few steps).
    const float halfFov = render3d::Camera3D::kFovY * 0.5f, hi = render::kMaxZoom3D * ppp_;
    float z = render::kMinZoom3D * ppp_;
    for (int i = 0; i < 8; ++i) {
        const float n = std::min(hi, render::minZoomForArea3D(vw, vh, shownTiltAt(z), halfFov, area));
        if (n <= z * 1.0005f) break;
        z = n;
    }
    return z;
}

float Session::minZoom() const {
    return std::max((view3d() ? render::kMinZoom3D : render::kMinZoom) * ppp_, zoomLimitMin());
}

// The view zoomed in to the Zoom-out limit if it shows more (a saved / --zoom start zoom, the limit or the tilt just
// changed, a window resize), around the view's centre.
void Session::enforceZoomLimit() {
    const float zmin = zoomLimitMin();
    if (zmin > 0 && cam_.zoom < zmin) setCentredZoom(zmin);
}

void Session::setCentredZoom(float zoom) {
    if (zoom == cam_.zoom) return;
    const float w = float(view3d() ? drawW_ : viewW_), h = float(viewH_);  // (3D: the camera looks at the drawn area's centre)
    const float cx = cam_.x + w / (2 * cam_.zoom), cy = cam_.y + h / (2 * cam_.zoom);
    cam_.zoom = zoom;
    cam_.x = cx - w / (2 * zoom);
    cam_.y = cy - h / (2 * zoom);
}

void Session::previewCamera(float x, float y, float zoom, float tiltDeg, float yawDeg) {
    layout();
    if (!classicUi()) cam_.zoom = zoom;
    camTilt_ = render3d::radians(std::clamp(tiltDeg, 0.0f, 66.0f));
    tiltAbsolute_ = true;
    camYaw_ = render3d::radians(yawDeg);
    cam_.x = x - viewW_ / (2 * cam_.zoom);
    cam_.y = y - viewH_ / (2 * cam_.zoom);
    if (!r3d_) clampCamera(cam_, data_->scenario, panWidth2D(), viewH_, cameraBeyond());
    snapCamera_ = true;
}

void Session::previewTick() {
    motion_.beforeTick(*world_);
    world_->tick();
    world_->clearMessages();
    tickAccumulator_ = 0;
}

SDL_Rect Session::battlefieldRect() const {
    if (classicUi()) {
        const SDL_Rect bf = classic_->battlefield();
        const float k = gameW_ > 0 ? present_.w / float(gameW_) : 1.0f;
        return SDL_Rect{int(present_.x + bf.x * k), int(present_.y + bf.y * k), int(bf.w * k), int(bf.h * k)};
    }
    return SDL_Rect{0, mapTop_, viewW_, viewH_};
}

// D2K_UNIT_DUMP=<file> (debug, not original): with --load N --ticks M, writes every ground unit's
// state every D2K_UNIT_DUMP_EVERY ticks (default 1; 0 = only before and after) as CSV.
static void dumpUnits(const game::World& w, std::FILE* f) {
    for (int s = 0; s < game::kMaxSides; ++s) {
        const game::Side& side = w.sides()[static_cast<std::size_t>(s)];
        for (int i = side.firstUnit; i != -1; i = side.nextObject(i)) {
            const game::Unit& u = side.units[static_cast<std::size_t>(i)];
            std::fprintf(f, "%u,%d,%d,%d,%d,%d,%d,%d,%d,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%.4f,%d,%d,%d,%d,%d,%d,%d,%.4f,%d,%d,%d,%d,%d,%d,%d,%.4f,%d,%d,%u,%x,%d\n",
                         w.gameTicks(), s, i, u.type, static_cast<int>(u.state), u.health, u.tileX(), u.tileY(),
                         u.facing, u.posX / 65536.0, u.posY / 65536.0, u.targetX, u.targetY, u.blockToX, u.blockToY,
                         u.posSteps, u.posStepsMax, u.speed / 65536.0, u.routeMode, u.routeSteps,
                         u.routeRetryDelay, static_cast<int>(u.routeBlocked), u.mm.heading, u.mm.goalTileX,
                         u.mm.goalTileY, u.mm.speed / 65536.0, u.mm.wpCount, u.mm.wpIndex, u.mm.stall, u.mm.repath,
                         u.mm.flags, u.enemyIndex, static_cast<int>(u.byte29), w.unitTemplate(u).speed / 65536.0,
                         static_cast<int>(w.unitTemplate(u).speedType), static_cast<int>(w.unitTemplate(u).hitPoints),
                         w.cell(u.tileX(), u.tileY()).flags, u.flags, static_cast<int>(u.oldState));
        }
    }
}

void Session::runTicks(int n) {
    std::FILE* dump = nullptr;
    int every = 1;
    // D2K_FORCE_MOVEMENT=original (debug, test runs only): continue a Modern save under the Original
    // rules - every modern vehicle is put back on its cell's centre at rest (no step in progress, its
    // modern state cleared), then the original MoveUnit drives it. For original-vs-Modern comparisons.
    if (const char* fm = std::getenv("D2K_FORCE_MOVEMENT"); fm && std::string(fm) == "original" && world_->modernMovement()) {
        for (game::Side& side : world_->sides())
            for (int i = side.firstUnit; i != -1; i = side.nextObject(i)) {
                game::Unit& u = side.units[static_cast<std::size_t>(i)];
                if (!world_->isModernVehicle(u)) continue;
                u.posX = (u.blockFromX * 32 + 16) << 16;
                u.posY = (u.blockFromY * 32 + 16) << 16;
                u.blockToX = u.blockFromX;
                u.blockToY = u.blockFromY;
                u.posSteps = u.posStepsMax = 0;
                u.routeSteps = 0;
                u.mm = game::ModernMotion{};
            }
        world_->setModernMovement(false);
        std::fprintf(stderr, "movement forced to Original\n");
    }
    if (const char* p = std::getenv("D2K_UNIT_DUMP"); p && *p) {
        dump = std::fopen(p, "w");
        if (const char* e = std::getenv("D2K_UNIT_DUMP_EVERY")) every = std::atoi(e);
        if (dump) std::fprintf(dump, "tick,side,idx,type,state,hp,tx,ty,facing,px,py,tgx,tgy,btx,bty,steps,stepsMax,speed,rmode,rsteps,rdelay,rblocked,mmHead,mmGx,mmGy,mmSpeed,wpN,wpI,stall,repath,mmFlags,enemy,b29,tSpeed,sType,maxHp,cflags,uflags,old\n");
        for (int sd = 0; dump && sd < game::kMaxSides; ++sd)
            std::fprintf(stderr, "unit dump: side %d house %d\n", sd, world_->sides()[static_cast<std::size_t>(sd)].house);
        if (const formats::Templates* tp = world_->rules().templates; dump && tp)
            for (int ty = 0; ty < static_cast<int>(tp->bin.unitCount); ++ty)
                std::fprintf(stderr, "unit type %d %s\n", ty, tp->unitName(ty).c_str());
        // D2K_CELL_DUMP="x0:y0:x1:y1" prints those cells' flags (debug).
        if (const char* c = std::getenv("D2K_CELL_DUMP")) {
            int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            if (std::sscanf(c, "%d:%d:%d:%d", &x0, &y0, &x1, &y1) == 4)
                for (int y = y0; y <= y1; ++y) {
                    std::fprintf(stderr, "cells y=%2d:", y);
                    for (int x = x0; x <= x1; ++x) std::fprintf(stderr, " %08x", world_->cell(x, y).flags);
                    std::fprintf(stderr, "\n");
                }
        }
        if (dump) dumpUnits(*world_, dump);
        // D2K_UNIT_ORDERS="side:idx:tx:ty;..." move orders given before the ticks (debug).
        if (const char* o = std::getenv("D2K_UNIT_ORDERS")) {
            int sd = 0, ix = 0, ox = 0, oy = 0, used = 0;
            while (std::sscanf(o, "%d:%d:%d:%d%n", &sd, &ix, &ox, &oy, &used) == 4) {
                world_->orderMove(sd, ix, ox, oy);
                o += used;
                if (*o == ';') ++o;
            }
        }
    }
    for (int t = 0; t < n; ++t) {
        world_->tick();
        if (dump && every > 0 && (t + 1) % every == 0) dumpUnits(*world_, dump);
    }
    if (dump) {
        if (every <= 0) dumpUnits(*world_, dump);
        std::fclose(dump);
    }
    motion_.reset();
    drive_.reset();
    camSmooth_.reset();
    vmClock_ = -1;
    minimap_->reset(*world_, playerSide_);
}

void Session::syncGraphics() {
    if (appliedGraphics_ == settings_.graphics) {
        syncVisuals();
        sync3d();
        return;
    }
    // Enhanced: Scale2x-upscaled sprites and tiles with smooth filtering and the modern panel.
    // Original: pixel-exact sprites, the original selection overlay and sidebar.
    appliedGraphics_ = settings_.graphics;
    const bool enhanced = settings_.enhanced();
    sprites_->setHq(enhanced);
    atlas_ = std::make_unique<render::TileAtlas>(r_, data_->tiles, enhanced);
    mapRenderer_->setAtlas(*atlas_);
    mapRenderer_->classicSelection = !enhanced;
    mapRenderer_->healthBars = enhanced ? static_cast<int>(settings_.healthBars) : 0;
    cursorMode_ = 0;
    placingType_ = -1;
    leftDown_ = repairDrag_ = dragging_ = minimapDrag_ = false;
    // The zoom of the last played game (Settings::lastZoom), unless --zoom asked for another; previews and
    // one-frame runs never load saved settings, so lastZoom is 0 there.
    const float startZoom = !cfg_.presetPreview && cfg_.zoom == 1.0f && settings_.lastZoom > 0.1f
                                ? std::clamp(settings_.lastZoom, render::kMinZoom, render::kMaxZoom3D) : cfg_.zoom;
    if (enhanced) cam_.zoom = startZoom * ppp_;
    // Options stays open across graphics changes. Reopen other pause pages in the appropriate style.
    pauseOpened_ = paused_ && !pauseOptions_;
    if (!enhanced) liveAdjust_ = false;
    pauseSlots_ = 0;
    pauseBriefing_ = false;
    SDL_Log("Graphics: %s", Settings::graphicsName(settings_.graphics));
    appliedArtPack_ = enhanced ? "upscaled" : "";  // the textures just built
    appliedTerrainKey_ = enhanced ? "hq|" : "classic";
    syncVisuals();
    sync3d();
    // 3D zooms closer than 2D (render::maxZoom): leaving 3D brings a close zoom back into the 2D range.
    if (enhanced) cam_.zoom = std::min(cam_.zoom, render::maxZoom(r3d_ != nullptr) * ppp_);
    snapCamera_ = true;
    // The classic view's original-graphics resources live only while Enhanced / 3D is active.
    peekHeld_ = peekToggled_ = false;
    if (!enhanced) {
        peekMap_.reset();
        peekSprites_.reset();
        peekAtlas_.reset();
    } else if (classicPeekAvailable()) {
        ensureClassicPeek();
    }
}

render::Hdr* Session::hdrIfOn() {
    if (!settings_.hdr || appliedGraphics_ == Settings::Graphics::Original) return nullptr;
    // Direct3D 12 (SDL 3.4.20): the half-float lighting composite of Enhanced breaks like the 3D scene does
    // (a black battlefield with modern lighting) - 8-bit lighting there (render3d::gpuHdrOk).
    if (!render3d::gpuHdrOk()) return nullptr;
    if (!hdr_) hdr_ = std::make_unique<render::Hdr>(r_);
    return hdr_->available() ? hdr_.get() : nullptr;
}

void Session::sync3d() {
    const bool want = appliedGraphics_ == Settings::Graphics::ThreeD;
    if (!want) {
        r3d_.reset();
        return;
    }
    // Quality (MSAA, anisotropy, HDR scene): the pipelines depend on it - a change rebuilds the 3D renderer.
    render3d::Renderer3D::Quality q;
    q.msaa = render3d::gpuForceMsaa1() ? 1 : settings_.msaa;  // (msaaAmdD3d12=off: AMD test build 4)
    q.aniso = settings_.aniso;
    q.hdr = hdrIfOn() != nullptr;
    q.androidLow = render3d::gpuAndroidLimits() && settings_.lowQuality();
    if (r3d_ && !(r3d_->quality() == q)) {
        SDL_Log("Graphics: 3D quality changed - rebuilding the 3D renderer");
        r3d_.reset();
    }
    // A GPU failure since the 3D renderer was made (a failed submission: device lost / out of memory, issue #3) or
    // model pipelines that failed to create: Enhanced for the rest of this game, said once on screen.
    if (r3d_ && (render3d::gpuFailures() > gpuFailuresAt3d_ || (models3d_ && models3d_->pipelinesFailed()))) {
        const std::string why = models3d_ && models3d_->pipelinesFailed() ? std::string("the 3D model shaders failed to load on this GPU")
                                                                          : render3d::gpuFailureText();
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Graphics: 3D stopped (%s) - showing the Enhanced battlefield instead", why.c_str());
        r3d_.reset();
        threeDFailed_ = true;
        notice_ = render::trf("Graphics: 3D stopped working on this GPU (%s). This game continues with the Enhanced "
                              "battlefield; Options > Graphics can switch to Enhanced for good.",
                              why.c_str());
        snapCamera_ = true;
        return;
    }
    if (!r3d_ && !threeDFailed_) {
        r3d_ = render3d::Renderer3D::create(r_, *sprites_, data_->viewTemplates(), q);
        gpuFailuresAt3d_ = render3d::gpuFailures();
        if (!r3d_) {
            threeDFailed_ = true;
            SDL_Log("Graphics: 3D is not available here - showing the Enhanced battlefield instead");
#ifdef _WIN32
            // Windows (sebastiannowak8443, YouTube 2026-12-02, Windows 7): 3D runs on Vulkan or Direct3D 12 only; Windows 7 /
            // 8.1 have no Direct3D 12, so there it is Vulkan or nothing - say what to do instead of only "not available".
            if (settings_.gpuDriver == "direct3d11")
                notice_ = render::tr("Graphics: 3D does not run with Graphics API: Direct3D 11. Choose Vulkan (or Auto) in "
                                     "Options > Graphics and restart. Showing the Enhanced battlefield instead.");
            else
                notice_ = render::tr("Graphics: 3D needs Vulkan or Direct3D 12, and neither started on this PC (see "
                                     "opend2k.log). On Windows 7 / 8.1 (no Direct3D 12): update the graphics driver and "
                                     "choose Graphics API: Vulkan in Options > Graphics. Showing the Enhanced battlefield instead.");
#else
            notice_ = render::tr("Graphics: 3D is not available on this GPU (see opend2k.log). Showing the Enhanced "
                                 "battlefield instead.");
#endif
        }
        snapCamera_ = true;
    }
    if (r3d_) r3d_->setAtlas(*atlas_);
    if (r3d_) r3d_->setDecor(decorMode_ == 2 && !decor_.empty() ? &decor_ : nullptr);
    syncModels();
}

// Graphics: 3D "3D models" (Settings::models3d, docs/3d-models.md): (re)load the PS1 disc's
// models or the 3D art pack's glTF files when the choice changes; types without a model (and failures)
// are billboards of the 3D art pack's redesigned frames (syncVisuals) - with the PS1 models, of the
// ORIGINAL sprites (originalSprites_, Renderer3D::objectSprite).
// The zoom the models' textures are read for at first (ModelRenderer::setTextureZoom); they follow the camera from there.
float Session::textureZoom() const {
    static const bool all = std::getenv("D2K_TEX_ALL") != nullptr;  // A/B checks: every level at once, as before 0.0.8
    // (Zoom limit: Original, 3D Classic's: the first layout brings the camera at least this close.)
    return all ? 0 : std::max({cam_.zoom, 0.5f, viewW_ > 0 && viewH_ > 0 ? minZoom() : 0.0f});
}

void Session::syncModels() {
    if (!r3d_) return;
    // (Also "Infantry: Original sprites", Settings::infantry3d: the soldiers are billboards of those same sprites.)
    const bool wantOriginal = settings_.models3d == Settings::Models3D::Ps1 || infantrySprites3d();
    if (wantOriginal && !originalSprites_) {
        originalSprites_ = std::make_unique<render::SpriteCache>(r_, data_->sprites, data_->colours);
        originalSprites_->setHq(true);
    }
    r3d_->setOriginalSprites(wantOriginal ? originalSprites_.get() : nullptr);
    // The models a game needs depend on its world (render3d::ModelRenderer::wantedFor): read once it exists.
    if (!world_) {
        modelsAfterWorld_ = true;
        return;
    }
    using M = Settings::Models3D;
    const M src = settings_.models3d;
    // The pack folders: file system lookups (ArtPack::searchDirs, directory scans), so only when the choice
    // changes - this runs every frame (they cost ~1 ms a frame and spiked to 15 ms on a slow disk).
    const bool tiles = settings_.terrain3d == Settings::Terrain3D::Tiles;
    const std::string packKey = std::string(Settings::models3dName(src)) + "|" + settings_.modelPack +
                                (settings_.reimagined ? "|r" : tiles ? "|tiles" : "");
    if (packKey != modelPackKey_) {
        modelPackKey_ = packKey;
        modelPackPath_ = src == M::New ? render3d::ModelRenderer::packPath(settings_.modelPack) : std::string();
        // Classic keeps its tiled terrain and lighting. The official pack uses
        // the updated models in both views. Respect explicit mod and PS1 art.
        modelOverlayPath_.clear();
        const bool classic = tiles && std::filesystem::path(modelPackPath_).filename() == render::packlayout::kMain;
        if (src == M::New && (settings_.reimagined || classic) && !modelPackPath_.empty()) {
            modelOverlayPath_ = render3d::ModelRenderer::packPath(render3d::ModelRenderer::kReimaginedPack);
            if (modelOverlayPath_ == modelPackPath_) modelOverlayPath_.clear();
        }
    }
    const std::string& pack = modelPackPath_;
    const std::string& overlay = modelOverlayPath_;
    std::string key = std::string(Settings::models3dName(src)) + "|" + (src == M::Ps1 ? settings_.ps1ModelImage() : pack);
    if (!overlay.empty()) key += "|" + overlay;
    // Settings::modelVersion = Previous (docs/3d-models.md "Previous models"): the models-previous pack's models over
    // the current ones (a reload). Looked up with the other pack folders, when the choice changes.
    const bool wantPrev = settings_.modelVersion == Settings::ModelVersion::Previous && src == M::New;
    if (wantPrev != modelPrevWanted_ || packKey != modelPrevKey_) {
        modelPrevWanted_ = wantPrev;
        modelPrevKey_ = packKey;
        modelPreviousPath_ = wantPrev ? render3d::ModelRenderer::packPath(render3d::ModelRenderer::kPreviousPack) : std::string();
    }
    const std::string& previous = modelPreviousPath_;
    if (!previous.empty()) key += "|prev:" + previous;
    if (key == appliedModels_ && models3d_) {
        r3d_->setModelHook(models3d_.get());  // a re-created Renderer3D
        return;
    }
    const auto rs = src == M::Ps1 ? render3d::ModelRenderer::Source::Ps1 : render3d::ModelRenderer::Source::Pack;
    // A removable disc may disappear between the menu's probe and the model read.
    // Retry the named preset with the installed pack, keeping explicit Custom choices intact.
    auto lostDisc = [&] {
        if (src != M::Ps1 || settings_.graphicsPreset != Settings::GraphicsPreset::ThreeDClassic || models3d_->active())
            return false;
        settings_.setPs1ModelsReady(false);
        appliedModels_.clear();
        syncModels();
        return true;
    };
    if (asyncModels_) {
        if (modelsJob_.valid() && modelsJobKey_ != key) modelsJob_.wait(), modelsJob_ = {};  // a stale choice: dropped
        if (!modelsJob_.valid()) {
            if (src == M::New && pack.empty()) SDL_Log("3D models: no model pack found (artpacks/<name>/models)");
            modelsJobKey_ = key;
            r3d_->setModelHook(nullptr);  // billboards until the models are in
            modelsJob_ = std::async(std::launch::async, [t = &data_->viewTemplates(), c = &data_->colours, ma = &data_->modArt, rs,
                                                         ps1 = settings_.ps1ModelImage(), pack, overlay, previous,
                                                         want = render3d::ModelRenderer::wantedFor(data_->viewTemplates(), *world_, mapRenderer_->showShroud),
                                                         stream = !cfg_.waitForModels, zoom = textureZoom(),
                                                         caps = modelCaps()] {
                const Uint64 t0 = SDL_GetTicks();
                auto m = std::make_unique<render3d::ModelRenderer>(*t, *c);
                m->setModelKeys(ma->unitKeyName, ma->unitKeyGroup, ma->buildingKeyName, ma->buildingKeyGroup);  // (as below)
                m->setOverlayPack(overlay);
                m->setPreviousPack(previous);
                m->setTextureCaps(caps);
                m->setTextureZoom(zoom);
                m->setWanted(want);
                m->setStreaming(stream);
                m->load(rs, ps1, pack);
                SDL_Log("3D models: %d unit + %d building models read in %llu ms (background)", m->unitModels(), m->buildingModels(),
                        (unsigned long long)(SDL_GetTicks() - t0));
                return std::make_shared<std::unique_ptr<render3d::ModelRenderer>>(std::move(m));
            });
            return;
        }
        if (modelsJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        models3d_ = std::move(*modelsJob_.get());  // valid() is false from here
        if (lostDisc()) return;
        models3d_->upload(render3d::gpuDeviceOf(r_));
        appliedModels_ = key;
        r3d_->setModelHook(models3d_.get());
        snapCamera_ = true;
        logModelCoverage();
        return;
    }
    appliedModels_ = key;
    if (!models3d_) {
        models3d_ = std::make_unique<render3d::ModelRenderer>(data_->viewTemplates(), data_->colours);
        // A community campaign's templates: models by the matching base type; its own art: no model
        // (billboards of its sprites; render/mod_art.hpp).
        const render::ModArt& ma = data_->modArt;
        models3d_->setModelKeys(ma.unitKeyName, ma.unitKeyGroup, ma.buildingKeyName, ma.buildingKeyGroup);
    }
    if (src == M::New && pack.empty()) SDL_Log("3D models: no model pack found (artpacks/<name>/models)");
    const Uint64 t0 = SDL_GetTicks();
    models3d_->setOverlayPack(overlay);
    models3d_->setPreviousPack(previous);
    models3d_->setTextureCaps(modelCaps());
    models3d_->setTextureZoom(textureZoom());
    models3d_->setWanted(render3d::ModelRenderer::wantedFor(data_->viewTemplates(), *world_, mapRenderer_->showShroud));
    models3d_->setStreaming(!cfg_.waitForModels);
    if (std::getenv("D2K_MODEL_LATE")) models3d_->setWanted({});  // (check: every model arrives while the game runs)
    models3d_->load(rs, settings_.ps1ModelImage(), pack);
    if (lostDisc()) return;
    SDL_Log("3D models: %d unit + %d building models read in %llu ms", models3d_->unitModels(), models3d_->buildingModels(),
            (unsigned long long)(SDL_GetTicks() - t0));
    render::mem::checkpoint("3D models read");
    models3d_->upload(render3d::gpuDeviceOf(r_));
    r3d_->setModelHook(models3d_.get());
    snapCamera_ = true;
    logModelCoverage();
}

// Which unit / building types have no model and so stand as billboards of the 3D art pack's frames
// (docs/3d-mode.md "Objects"): a summary line, and with D2K_3D_COVERAGE=1 one line per such type.
void Session::logModelCoverage() const {
    const auto& T = data_->viewTemplates();
    const render::ArtPack* art = sprites_->artPack();
    const char* e = std::getenv("D2K_3D_COVERAGE");
    const bool each = e && e[0] == '1';
    int noModel = 0, noArt = 0, campaign = 0;
    const render::ModArt& ma = data_->modArt;
    const bool original = models3d_->originalFallback();  // PS1 models: the original sprites (Renderer3D::objectSprite)
    auto note = [&](const char* kind, int type, const char* name, int frame) {
        ++noModel;
        if (original) {
            if (each) SDL_Log("3D coverage: %s %d %s: no model, billboard of the original sprite", kind, type, name);
            return;
        }
        const bool has = art && frame >= 0 && art->hasFrame(frame);
        // (Renderer3D::objectSprite: a type / frame of a campaign's own art is its sprite's billboard)
        const bool own = !has && ma.active && (ma.ownFrame(frame) || (kind[0] == 'b' ? ma.touchedBuilding(type) : ma.touchedUnit(type)));
        if (own) ++campaign;
        else if (!has) ++noArt;
        if (each)
            SDL_Log("3D coverage: %s %d %s: no model, %s", kind, type, name,
                    has ? "billboard of the redesigned frame" : own ? "billboard of the campaign's own sprite"
                                                                : "no redesigned frame either (not drawn)");
    };
    for (int i = 0; i < int(T.bin.unitCount) && i < formats::kMaxUnitTypes; ++i) {
        const auto& u = T.bin.units[i];
        if (models3d_->hasUnitModel(i) || u.specialBehavior == 5) continue;  // (sandworms draw no sprite)
        const int a = u.unitArt;
        note("unit", i, T.bin.unitNames[i], a >= 0 && a < formats::kMaxUnitArt ? T.unitArtFirstFrame[std::size_t(a)] : -1);
    }
    for (int i = 0; i < int(T.bin.buildingCount) && i < formats::kMaxBuildingTypes; ++i) {
        if (models3d_->hasBuildingModel(i) || T.bin.buildings[i].specialBehavior == game::building_behaviour::kConcrete)
            continue;  // (concrete becomes cells, never an object)
        const int a = T.bin.buildings[i].buildingArt;
        note("building", i, T.bin.buildingNames[i],
             a >= 0 && a < formats::kMaxBuildingArt ? T.buildingArtFirstFrame[std::size_t(a)] + 1 : -1);
    }
    if (original) SDL_Log("3D coverage: %d unit / building types without a PS1 model: billboards of the original sprites", noModel);
    else
        SDL_Log("3D coverage: %d unit / building types without a model, %d of them without a redesigned frame (art: %s)", noModel,
                noArt, art ? art->folder().c_str() : "none");
    if (campaign) SDL_Log("3D coverage: %d types drawn with the campaign's own sprites (render/mod_art.hpp)", campaign);
}

// Enhanced 2D with the Sandstorm shroud: the camera may scroll past the map's edges (clampCamera); Black shroud and
// Graphics: Original keep the original clamp.
bool Session::cameraBeyond() const {
    return !r3d_ && !classicUi() && settings_.sandstormShroud() && !std::getenv("D2K_SANDSTORM_OFF");
}

// The point lies on the storm beyond the map (2D only; 3D has its own picking): clicks there do nothing.
bool Session::beyondMap(float sx, float sy) const {
    if (view3d() || !world_) return false;
    const float wx = cam_.x + sx / cam_.zoom, wy = cam_.y + sy / cam_.zoom;
    return wx < 0 || wy < 0 || wx >= world_->width() * 32.0f || wy >= world_->height() * 32.0f;
}

bool Session::surroundWanted() const {
    static const bool off = std::getenv("D2K_SURROUND_OFF") != nullptr;
    return view3d() && settings_.reimagined && settings_.mapSurroundings && !off &&
           settings_.terrain3d == Settings::Terrain3D::Faithful;
}

// Realistic grade (Graphics: 3D, Reimagined; docs/3d-mode.md "Realistic grade"): is it shown?
// Shroud reveal dissolve (docs/enhanced-graphics.md "Soft shroud"): with Shroud = Soft, newly
// revealed cells fade in over real frame time; it keeps running through the tactical pause and the
// pause menu (nothing new is revealed there, so a running fade simply finishes). Classic shroud
// and Original graphics: at once. D2K_SHROUD_FADE_OFF=1 turns it off (comparisons).
bool Session::shroudFadeWanted() const {
    static const bool off = std::getenv("D2K_SHROUD_FADE_OFF") != nullptr;
    // A settings preview restarts the same battle for each option. Its warm-up advances game
    // ticks faster than real time. Show the final visibility so the storm never hides the subject.
    return !cfg_.presetPreview && !off && appliedGraphics_ != Settings::Graphics::Original &&
           settings_.shroud == Settings::Shroud::Soft;
}

bool Session::naturalGradeWanted() const {
    static const bool off = std::getenv("D2K_GRADE_OFF") != nullptr;
    return view3d() && settings_.reimagined && settings_.naturalGrade && !off &&
           settings_.terrain3d == Settings::Terrain3D::Faithful;
}

// A red cross where a click (or the moving pointer) lies on the land beyond the map. Feedback only: the
// click's own handling (orders, selection, placement) is not touched.
void Session::markOutside(float sx, float sy, bool click) {
    const render3d::Renderer3D* v = view3d();
    if (!v || !v->ready() || !v->surroundActive() || paused_) return;
    float wx = 0, wy = 0;
    if (!v->outsidePoint(sx, sy, wx, wy)) return;
    if (click) orderFeedback_.addOutside(wx, wy);
    else orderFeedback_.hoverOutside(wx, wy);
}

void Session::screenToWorld(float sx, float sy, float& wx, float& wy, bool units) const {
    // Units are picked where they are drawn (interpolated / eased, render::MotionInterpolator), and
    // the point is then moved by that unit's drawn -> simulated offset (Enhanced / 3D).
    const bool drawn = units && pickDrawn();
    if (view3d() && view3d()->ready()) {
        if (drawn) motion_.applyDrawn(*world_);
        const bool hit = units ? view3d()->pick(*world_, sx, sy, wx, wy) : view3d()->screenToGround(sx, sy, wx, wy);
        if (drawn) motion_.restoreDrawn(*world_);
        if (hit) {
            if (drawn) motion_.toSim(*world_, wx, wy);
            return;
        }
    }
    wx = cam_.x + sx / cam_.zoom;
    wy = cam_.y + sy / cam_.zoom;
    if (units && !view3d() && infantryScaleDrawn() > 1.0f) {  // infantry drawn bigger: picked where drawn
        if (drawn) motion_.applyDrawn(*world_);
        snapToDrawnInfantry(wx, wy);
        if (drawn) motion_.restoreDrawn(*world_);
    }
    if (drawn) motion_.toSim(*world_, wx, wy);
}

// A selection box keeps its start point on the battlefield while the view scrolls (owner 2026-11-14:
// the box moved with the map): the anchor is a ground point, mapped back to the screen each frame.
void Session::refreshBoxAnchor() {
    if (!leftDown_) return;
    float sx = 0, sy = 0;
    if (view3d() && view3d()->ready()) {
        if (view3d()->worldToScreen(leftWX_, leftWY_, 0, sx, sy)) leftX_ = sx, leftY_ = sy;
        return;
    }
    leftX_ = (leftWX_ - cam_.x) * cam_.zoom;
    leftY_ = (leftWY_ - cam_.y) * cam_.zoom;
}

void Session::panView(float dx, float dy, bool keepSpeed) {
    if (view3d()) {
        const float yaw = view3d()->camera().pose().yaw, c = std::cos(yaw), s = std::sin(yaw);
        const float x = c * dx - s * dy, y = s * dx + c * dy;
        dx = x;
        dy = y;
        // Slide along a map edge at the asked speed (issue #19): the clamp below only ever removes the blocked axis.
        render::PanRange rx, ry;
        camera3dCentreRange(rx, ry);
        const float hw = viewW_ / (2 * cam_.zoom), hh = viewH_ / (2 * cam_.zoom);
        render::slidePan(dx, dy, cam_.x + hw, cam_.y + hh, rx, ry, keepSpeed, dx, dy);
    }
    cam_.x += dx;
    cam_.y += dy;
}

// The same world-space limits apply to direct panning, minimap jumps and zoom.
void Session::camera3dCentreRange(render::PanRange& rx, render::PanRange& ry) const {
    const float c = std::cos(camYaw_), sn = std::sin(camYaw_), hw = viewW_ / (2 * cam_.zoom), hh = viewH_ / (2 * cam_.zoom);
    const float mapW = data_->scenario.width * 32.0f, mapH = data_->scenario.height * 32.0f;
    float m = surroundWanted() ? kSurroundScroll : 0.0f;
    if (const char* e = std::getenv("D2K_CAM_MARGIN")) m = std::atof(e) * 32.0f;
    if (settings_.sandstormShroud() && !std::getenv("D2K_SANDSTORM_OFF")) {
        // The 3D camera looks at the centre of the drawn area, which can extend
        // under the sidebar. Callers use the centre of the unobstructed view.
        const float drawnHalfW = drawW_ / (2 * cam_.zoom);
        render::stormPanRanges(mapW, mapH, drawnHalfW, hh, c, sn, m, rx, ry);
        rx.lo -= drawnHalfW - hw;
        rx.hi -= drawnHalfW - hw;
        return;
    }
    // With black shroud, keep the old viewport-based limits.
    auto axis = [m](float map, float e) {
        if (e * 2 < map + 2 * m) return render::PanRange{e - m, map - e + m};
        return render::PanRange{map / 2, map / 2};
    };
    rx = axis(mapW, hw * c * c + hh * sn * sn);
    ry = axis(mapH, hh * c * c + hw * sn * sn);
}

bool Session::unitInScreenBox(const game::Unit& u, float x0, float y0, float x1, float y1) const {
    float sx = 0, sy = 0;
    if (!view3d() || !view3d()->worldToScreen(float(game::fixToPixel(u.posX)), float(game::fixToPixel(u.posY)),
                                      float(game::fixToPixel(u.posZ) & 0xff), sx, sy))
        return false;
    if ((compactSidebar_ || insetHud()) && sx >= panelX_ && sx < hudBounds_.right && sy < sidebar_->bottom()) return false;
    return std::min(x0, x1) < sx && sx < std::max(x0, x1) && std::min(y0, y1) < sy && sy < std::max(y0, y1);
}

// Enhanced: the art pack ("original" = unfiltered original pixels, "upscaled" = the built-in
// Scale2x/4x, else artpacks/<name>, falling back to "upscaled" frames) and the Modern effects.
// Original graphics: neither (pixel-exact).
void Session::syncVisuals() {
    const bool enhanced = appliedGraphics_ != Settings::Graphics::Original;
    mapRenderer_->setModernEffects(enhanced && settings_.effects == Settings::Effects::Modern);
    mapRenderer_->softShroud = enhanced && settings_.shroud == Settings::Shroud::Soft;
    mapRenderer_->sandstormShroud = enhanced && settings_.shroudLook == Settings::ShroudLook::Sandstorm;
    mapRenderer_->stormLightning = settings_.stormLightning;
    // 0.0.7 map drawing (docs/enhanced-graphics.md "Map readability"): Enhanced 2D only (Original: none).
    mapRenderer_->unitSilhouettes = enhanced && settings_.unitSilhouettes;
    mapRenderer_->boldSelection = enhanced && settings_.boldSelection;
    mapRenderer_->infantryHalo = enhanced && settings_.infantryHalo;
    mapRenderer_->wormHealthBar = enhanced && settings_.wormHealthBar;
    mapRenderer_->softMapEdge = enhanced && settings_.softMapEdge;
    if (settings_.sandstormShroud()) render::hazeNoisePrewarm();  // (its noise bakes on a worker thread meanwhile)
    mapRenderer_->healthBars = enhanced ? static_cast<int>(settings_.healthBars) : 0;
    std::string want = enhanced ? (settings_.artPack.empty() ? std::string("upscaled") : settings_.artPack) : "";
    // Graphics: 3D: the objects' art is the 3D art pack's redesigned frames (whatever the 2D "Art" row says;
    // App only enters 3D with one installed), so a type without a model never shows an original sprite.
    if (appliedGraphics_ == Settings::Graphics::ThreeD) {
        if (!threeDPackKnown_ || threeDPackFor_ != settings_.modelPack) {  // (a directory scan: not every frame)
            threeDPackKnown_ = true;
            threeDPackFor_ = settings_.modelPack;
            threeDPackName_ = render::ArtPack::threeDPack(settings_.modelPack);
        }
        if (!threeDPackName_.empty()) want = threeDPackName_;
    }
    if (skin_) syncUiArt();
    if (want != appliedArtPack_) {
        appliedArtPack_ = want;
        machineryAtlas_.reset();
        machineryAtlasSamples_ = 0;
        infantryAtlas_.reset();
        infantryAtlasSamples_ = 0;
        sprites_->setArtPack(nullptr);
        artPack_.reset();
        appliedTerrainKey_.clear();  // (the tile sheet reads the pack when it is first drawn from)
        if (enhanced) {  // (Original: syncGraphics built the Original textures)
            if (want != "original" && want != "upscaled") artPack_ = render::ArtPack::open(want);
            // A community mission's own art never takes the pack's frames / tiles (render/mod_art.hpp).
            if (artPack_ && data_->modArt.active) artPack_->setModArt(&data_->modArt);
            if (artPack_) artPack_->setDataLayout(data_->templates, data_->guardFrames);
            const bool hq = want != "original";
            sprites_->setHq(hq);
            sprites_->setArtPack(artPack_.get());
            mapRenderer_->resetEffects();
            SDL_Log("Art: %s", want.c_str());
        }
        packAnchors_.load(artPack_.get(), data_->viewTemplates());
    }
    // Smooth motion in Enhanced: the selected redesign pack supplies both the frames
    // and the rigs. Original, the classic peek and packs without rigs stay on frames.
    const char* live = std::getenv("D2K_INFANTRY_2D");
    const int samples = render3d::gpuForceMsaa1() ? 1 : settings_.msaa;
    const char* machinery = std::getenv("D2K_MACHINERY_2D");
    // Settings::modelVersion = Previous: the atlases draw the previous models too (made again when it changes).
    std::string prev2d;
    if (appliedGraphics_ == Settings::Graphics::Enhanced && artPack_ && settings_.modelVersion == Settings::ModelVersion::Previous) {
        if (!prev2dKnown_) prev2dKnown_ = true, prev2dPath_ = render3d::ModelRenderer::packPath(render3d::ModelRenderer::kPreviousPack);
        prev2d = prev2dPath_;
    } else {
        prev2dKnown_ = false;  // (looked up again next time: a pack installed meanwhile)
    }
    if (prev2d != atlasPrevious_) {
        atlasPrevious_ = prev2d;
        machineryAtlas_.reset();
        machineryAtlasSamples_ = 0;
        infantryAtlas_.reset();
        infantryAtlasSamples_ = 0;
    }
    if (appliedGraphics_ != Settings::Graphics::Enhanced || !artPack_ || want != render::packlayout::kMain ||
        (machinery && *machinery == '0')) {
        machineryAtlas_.reset();
        machineryAtlasSamples_ = 0;
    } else if (samples != machineryAtlasSamples_) {
        machineryAtlasSamples_ = samples;
        const auto overlay = render3d::ModelRenderer::packPath(render3d::ModelRenderer::kReimaginedPack);
        machineryAtlas_ = render3d::MachineryAtlas::create(r_, data_->viewTemplates(), data_->colours, data_->modArt,
                                                           artPack_->root(), overlay, samples, prev2d, textureZoom());
        if (machineryAtlas_) machineryAtlas_->setStreaming(!cfg_.waitForModels);
    }
    if (appliedGraphics_ != Settings::Graphics::Enhanced || !settings_.smoothMotion || !artPack_ ||
        (live && *live == '0')) {
        infantryAtlas_.reset();
        infantryAtlasSamples_ = 0;
    } else if (samples != infantryAtlasSamples_) {
        infantryAtlas_.reset();
        infantryAtlasSamples_ = samples;
        if (render::ArtPack::isRedesign(want))
            infantryAtlas_ = render3d::InfantryAtlas::create(r_, data_->templates, data_->colours, data_->modArt,
                                                              artPack_->root(), samples, prev2d);
    }
    syncTerrain();
}

// The terrain's look, independent of the unit / building art and the effects. Enhanced (2D):
// Settings::terrain2d - Original = the original tiles (unfiltered), Upscaled = the built-in
// upscale or the chosen art pack's tiles, Designed = the designed terrain baked from above
// (render3d/terrain_bake.*; the upscaled atlas stays for its colour lock and as the fallback),
// Designed (faithful) = the same bake laid out after the original tiles.
// 3D keeps its tiles following the art setting (its own "3D terrain" row picks the style).
// Original graphics: the original tiles (syncGraphics).
// Decoration props (docs/decoration-props.md; owner 2026-11-30, TAK02): Enhanced draws the sprites, 3D the models of
// our own props where the original tiles paint wrecks / bones / ruins; the atlas then shows clean ground under them.
// Original (and Settings::decorProps off) keeps the painted tiles. Render only: the World's cells are untouched.
void Session::syncDecor(bool enhanced, bool flat) {
    const int mode = !enhanced || !settings_.decorProps || !world_ ? 0 : flat ? 1 : 2;
    if (mode == decorMode_ && decorWorld_ == world_.get()) return;
    decorMode_ = mode;
    decorWorld_ = world_.get();
    decor_.clear();
    std::string first;
    if (mode == 1 && artPack_) first = artPack_->root();
    if (mode == 2) first = render3d::ModelRenderer::packPath(settings_.modelPack);
    if (mode) {
        const game::World& w = *world_;
        const std::string tileset = std::filesystem::path(data_->tilesetName).stem().string();
        decor_.build(tileset, w.width(), w.height(), [&w](int x, int y) { return int(w.cell(x, y).tile & 0x0FFF); },
                     [&](const std::string& id) {
                         return mode == 1 ? !render::decor::propSpritePath(id, first).empty()
                                          : !render::decor::propModelPath(id, first).empty();
                     });
        SDL_Log("Decoration props: %zu on the map, %zu with %s", decor_.all().size(), decor_.instances().size(),
                mode == 1 ? "sprites" : "models");
    }
    if (!decorSprites_) decorSprites_ = std::make_unique<render::decor::Sprites>(r_);
    decorSprites_->setLayer(mode == 1 && !decor_.empty() ? &decor_ : nullptr, first);
    mapRenderer_->decorSprites = mode == 1 && !decor_.empty() ? decorSprites_.get() : nullptr;
    if (r3d_) {
        r3d_->setDecor(nullptr);  // (the same layer object, rebuilt: re-apply)
        r3d_->setDecor(mode == 2 && !decor_.empty() ? &decor_ : nullptr);
    }
    if (baker_) baker_->setPropMask(mode == 1 && !decor_.empty() ? &decor_.propMask() : nullptr);
}

void Session::syncTerrain() {
    const bool enhanced = appliedGraphics_ != Settings::Graphics::Original;
    const bool flat = appliedGraphics_ == Settings::Graphics::Enhanced;
    bool hq = enhanced;
    const render::ArtPack* pack = artPack_.get();
    if (flat) {
        hq = settings_.terrain2d != Settings::Terrain2D::Original;
        if (!hq) pack = nullptr;
    } else if (enhanced) {  // 3D: the tiles follow the "Art" row (the objects' 3D art pack has no say)
        hq = settings_.artPack != "original";
        if (!hq || settings_.artPack != appliedArtPack_) pack = nullptr;
    }
    syncDecor(enhanced, flat);
    const std::string key = !enhanced ? std::string("classic")
                                      : std::string(hq ? "hq|" : "orig|") + (pack ? appliedArtPack_ : "") + "|decor" +
                                            std::to_string(decorMode_) + ":" + std::to_string(decor_.instances().size());
    if (key != appliedTerrainKey_) {
        appliedTerrainKey_ = key;
        if (enhanced) {
            const std::string tileset = std::filesystem::path(data_->tilesetName).stem().string();
            // Decoration props: the tiles under a drawn prop show clean ground (render/decor_props.hpp).
            const std::vector<int> remap = decor_.tileRemap(int(data_->tiles.frames.size()));
            atlas_ = std::make_unique<render::TileAtlas>(r_, data_->tiles, hq, pack, tileset, decor_.empty() ? nullptr : &remap);
            mapRenderer_->setAtlas(*atlas_);
            if (r3d_) r3d_->setAtlas(*atlas_);
        }
    }
    // Large maps (docs/large-maps.md): the baked 2D terrain only up to 255 x 255 (above, its chunks pass the memory
    // budget: 3 GB at 1024); larger maps draw the upscaled tiles, as lite devices do.
    const bool designed = flat && settings_.terrain2dBaked() &&
                          std::max(data_->map.width, data_->map.height) <= game::kByteMapMax;
    if (!designed) {
        mapRenderer_->terrainLayer = nullptr;
        baker_.reset();
        return;
    }
    if (!baker_ && !bakerFailed_) {
        baker_ = render3d::TerrainBaker::create(r_);
        if (!baker_) bakerFailed_ = true;  // logged; the upscaled tiles stay
        if (baker_ && decorMode_ == 1 && !decor_.empty()) baker_->setPropMask(&decor_.propMask());
    }
    if (baker_)
        baker_->setStyle(settings_.terrain2d == Settings::Terrain2D::Faithful ? render3d::TerrainStyle::Faithful
                                                                               : render3d::TerrainStyle::Designed);
}

// Only the modern interface has a portrait choice. Keep the pack and its house-specific variants
// for Redesign. For the other choices, use the active game's own R16 frames on every input layout.
void Session::syncUiArt() {
    using Style = Settings::IconStyle;
    using Filter = render::SpriteCache::IconFilter;
    const bool modern = appliedGraphics_ != Settings::Graphics::Original;
    const auto style = modern ? settings_.iconStyle : Style::Redesign;
    std::string want;
    if (modern && style == Style::Redesign)
        want = settings_.artPack.empty() || settings_.artPack == "upscaled" || settings_.artPack == "original"
                   ? std::string("*") : settings_.artPack;
    if (want == appliedUiPack_ && appliedIcons_ == style) return;
    appliedUiPack_ = want;
    appliedIcons_ = style;
    iconSprites_->setArtPack(nullptr);
    uiArtPack_.reset();
    const auto filter = style == Style::Sharp ? Filter::Sharp : style == Style::Pixel ? Filter::Pixel : Filter::Normal;
    const std::string profile = style == Style::Sharp ? prefPath() : std::string{};
    iconSprites_->setIconFilter(filter, profile.empty() ? std::string{} : profile + "cache/build-icons");
    if (want == "*") {
        for (const auto& name : render::ArtPack::available()) {
            auto p = render::ArtPack::open(name);
            if (p && p->frameCount() > 0) {
                uiArtPack_ = std::move(p);
                break;
            }
        }
    } else if (!want.empty()) {
        uiArtPack_ = render::ArtPack::open(want);
    }
    if (uiArtPack_ && data_->modArt.active) uiArtPack_->setModArt(&data_->modArt);  // (campaign icons stay theirs)
    if (uiArtPack_) uiArtPack_->setDataLayout(data_->templates, data_->guardFrames);
    iconSprites_->setArtPack(uiArtPack_.get());
    if (uiArtPack_) SDL_Log("Icon art: %s", uiArtPack_->title().c_str());
    else if (modern) SDL_Log("Icon art: local game data (%s)", style == Style::Redesign ? "fallback" : settings_.iconStyleName());
}

// ---- Classic view (Settings::classicView; docs/enhanced-graphics.md "Classic view") ----

void Session::classicPeekPress(bool down) {
    if (minimap_ && minimap_->large()) cancelRadarDrag();
    if (!classicPeekAvailable()) {
        peekHeld_ = false;
        return;
    }
    if (settings_.classicView == Settings::ClassicView::Toggle) {
        if (down) peekToggled_ = !peekToggled_;
        peekHeld_ = false;
    } else {
        peekHeld_ = down;
    }
}

bool Session::classicPeek() const {
    if (!classicPeekAvailable()) return false;
    if (cfg_.classicPeek) return true;
    return settings_.classicView == Settings::ClassicView::Toggle ? peekToggled_ : peekHeld_;
}

// The original-graphics battlefield resources, made once per session (Enhanced / 3D with the key
// enabled: at the start, so the first press is instant) and kept: the original tile atlas (the
// only sizeable part, tiles x 34 x 34 RGBA texels + its 32 x 32 RGBA CPU copy) and a 1x sprite
// cache whose (small) textures are built on the first frame that shows each sprite.
void Session::ensureClassicPeek() {
    if (peekMap_) return;
    const Uint64 t0 = SDL_GetTicksNS();
    const GameData& g = *data_;
    peekAtlas_ = std::make_unique<render::TileAtlas>(r_, g.tiles, false);
    peekSprites_ = std::make_unique<render::SpriteCache>(r_, g.sprites, g.colours);
    peekMap_ = std::make_unique<render::MapRenderer>(r_, *peekAtlas_, *peekSprites_, g.viewTemplates());
    // As in Graphics: Original (Session(), syncGraphics): the original selection overlay,
    // whole-pixel unit positions, no Modern effects, the original shroud edge pieces.
    peekMap_->classicSelection = true;
    peekMap_->softShroud = false;
    const int n = peekAtlas_->tileCount();
    const double mb = n * (double(render::TileAtlas::kStride) * render::TileAtlas::kStride + 32.0 * 32.0) * 4 / (1024.0 * 1024.0);
    double all = 0;  // every DATA.R16 frame once at 1x RGBA (the sprite cache's lazy upper bound, per house)
    for (const auto& f : g.sprites.frames) all += double(f.width) * f.height * 4;
    SDL_Log("Classic view: original tiles ready (%d tiles, ~%.1f MB texture + CPU copy) in %.1f ms; 1x sprites lazy "
            "(all frames once: %.1f MB)", n, mb, double(SDL_GetTicksNS() - t0) / 1e6, all / (1024.0 * 1024.0));
}

// The classic view: the battlefield drawn like Graphics: Original - one world pixel per texel at a
// whole-pixel camera into peekTarget_ - then scaled onto the Enhanced view at its zoom (whole
// factors nearest, others pixel-art filtering) and shifted by the camera's sub-pixel part, so it
// lines up with the Enhanced overlays (placement, rally flag, selection box) and the input mapping.
void Session::drawClassicPeek(const game::World& world, const game::Scenario& s, int viewW, int viewH) {
    ensureClassicPeek();
    const float z = std::max(0.05f, cam_.zoom);
    const float fx = std::floor(cam_.x), fy = std::floor(cam_.y);
    const int tw = int(std::ceil(viewW / z)) + 2, th = int(std::ceil(viewH / z)) + 2;
    float cw = 0, ch = 0;
    if (peekTarget_) SDL_GetTextureSize(peekTarget_, &cw, &ch);
    if (!peekTarget_ || int(cw) != tw || int(ch) != th) {
        if (peekTarget_) SDL_DestroyTexture(peekTarget_);
        peekTarget_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, tw, th);
        if (!peekTarget_) return;
        SDL_SetTextureBlendMode(peekTarget_, SDL_BLENDMODE_NONE);
    }
    peekMap_->playerSide = playerSide_;
    peekMap_->showShroud = mapRenderer_->showShroud;
    peekMap_->showMarkers = mapRenderer_->showMarkers;
    peekMap_->healthBars = static_cast<int>(settings_.healthBars);
    hoveredObject(peekMap_->hoverUnitSide, peekMap_->hoverUnit, peekMap_->hoverBuildingSide, peekMap_->hoverBuilding);
    SDL_Texture* prev = SDL_GetRenderTarget(r_);
    SDL_Rect vp{}, clip{};
    const bool vpSet = SDL_RenderViewportSet(r_);
    if (vpSet) SDL_GetRenderViewport(r_, &vp);
    const bool clipOn = SDL_RenderClipEnabled(r_);
    if (clipOn) SDL_GetRenderClipRect(r_, &clip);
    SDL_SetRenderTarget(r_, peekTarget_);
    SDL_SetRenderViewport(r_, nullptr);
    SDL_SetRenderClipRect(r_, nullptr);
    SDL_SetRenderDrawColor(r_, 0, 0, 0, 255);
    SDL_RenderClear(r_);
    peekMap_->orderFeedback = &orderFeedback_;
    peekMap_->draw(world, s, render::Camera{fx, fy, 1.0f}, tw, th);
    SDL_SetRenderTarget(r_, prev);
    SDL_SetRenderViewport(r_, vpSet ? &vp : nullptr);
    SDL_SetRenderClipRect(r_, clipOn ? &clip : nullptr);
    SDL_SetTextureScaleMode(peekTarget_, z < 1.0f ? SDL_SCALEMODE_LINEAR
                                         : std::abs(z - std::round(z)) < 1e-3f ? SDL_SCALEMODE_NEAREST
                                                                               : SDL_SCALEMODE_PIXELART);
    // The original's screen shake (gScreenShakeOffset: the frame shifted by -2..2 pixels).
    const float shake = float(world.screenShakeOffset());
    const SDL_FRect dst{(fx - cam_.x) * z, (fy - cam_.y + shake) * z, tw * z, th * z};
    SDL_RenderTexture(r_, peekTarget_, nullptr, &dst);
}

// "Original 1998 graphics": a small caption at the top centre of the battlefield while the
// classic view is on.
void Session::drawClassicPeekLabel() {
    const std::string t = render::tr("Original 1998 graphics");
    const float ts = skin_->ts();
    const float w = skin_->textW(t, ts), h = skin_->textH(ts);
    const float padX = skin_->px(6), padY = skin_->px(2);
    const float x = std::round(viewW_ / 2.0f - w / 2), y = std::round(command_->topBarH() + skin_->px(6));
    skin_->fill(SDL_FRect{x - padX, y - padY, w + 2 * padX, h + 2 * padY}, render::Colour{0, 0, 0, 150});
    skin_->label(t, x, y, render::Colour{240, 225, 190, 255}, ts);
}

// Tactical pause: a bold "PAUSED" in a dark plate with the house accent, centred on cx with its top at
// y, and a smaller hint below (the key only when the last input was not touch). scale = UI text scale.
void Session::drawTacticalPauseMark(float cx, float y, float scale) {
    const std::string t = render::tr("PAUSED");
    const std::string hint = render::tr(touchInput_ ? "Orders run when the game resumes" : "Orders run when the game resumes (Space)");
    const float big = scale * 2.0f, small = scale;
    const float w = skin_->textW(t, big, true), h = skin_->textH(big);
    const float hw = skin_->textW(hint, small), hh = skin_->textH(small);
    const float padX = std::round(h * 0.6f), padY = std::round(h * 0.25f), gap = std::round(hh * 0.3f);
    const float boxW = std::max(w, hw) + 2 * padX, boxH = h + gap + hh + 2 * padY;
    const SDL_FRect box{std::round(cx - boxW / 2), std::round(y), std::round(boxW), std::round(boxH)};
    skin_->fill(box, render::Colour{0, 0, 0, 165});
    const render::Colour a = skin_->accent();
    skin_->outline(box, render::Colour{a.r, a.g, a.b, 220}, std::max(1.0f, std::round(scale)));
    skin_->label(t, std::round(cx - w / 2), box.y + padY, render::Colour{255, 236, 200, 255}, big, true);
    skin_->label(hint, std::round(cx - hw / 2), box.y + padY + h + gap, render::Colour{220, 205, 175, 255}, small);
}

// PlayUnitResponse 0x49f240: the selected unit with the highest voice priority speaks
// voices[(order ? 9 : 0) + house*3 + gameTicks%3] (house clamped to the three playable; Emperor: unitVoice),
// queued on the speech channel only while nothing else waits (QueueAudioToPlay(id, 0, 0, 0)).
void Session::unitResponse(bool order) {
    const GameData& g = *data_;
    const auto& me = world_->sides()[playerSide_];
    int best = -1;
    std::uint32_t prio = 0;
    for (int i = me.firstUnit; i != -1; i = me.nextObject(i)) {
        const auto& u = me.units[i];
        if (!u.selected) continue;
        const std::uint32_t p = g.viewTemplates().bin.units[u.type].voicePriority;
        if (prio <= p) { prio = p; best = u.type; }
    }
    if (best >= 0) unitVoice(best, order);
}

// Not original (docs/emperor-campaign.md G7): Emperor (house 3) units don't take the clamped house's (Ordos) voices.
// The Sardaukar keeps its own replies from the player's data (its house-0 column) in languages with stock speech.
// Every other Emperor unit answers with OpenD2K's replies over the radio (campaigns/emperor/voice, same variant pick): infantry (incl. engineers)
// the trooper lines E_ISELn / E_ICONFn, vehicles and aircraft the crew lines E_VSELn / E_VCONFn. Without those
// files, they fall back to the Sardaukar's replies (the first unit type with the Sardaukar behaviour).
void Session::unitVoice(int type, bool order) {
    const auto& me = world_->sides()[playerSide_];
    const auto& bin = data_->viewTemplates().bin;
    int house = std::min(2, std::max(0, int(me.house)));
    const int variant = int(world_->gameTicks() % 3);
    if (me.house == 3) {
        house = 0;
        // The Sardaukar keeps its own replies from the game data - unless the speech language has no speech there
        // (Ukrainian, Chinese, Dutch), then it takes the trooper lines in that language.
        const bool ownSpeech = sounds_ && sounds_->emperorAnnouncer();
        if (bin.units[type].specialBehavior != game::behaviour::kSardaukar || ownSpeech) {
            const char* set = bin.units[type].isInfantry ? (order ? "ICONF" : "ISEL") : (order ? "VCONF" : "VSEL");
            const int id = sounds_ ? sounds_->idOf(std::string(SoundBank::kEmperorPrefix) + set + char('1' + variant)) : -1;
            if (id >= 0) return queueSpeech(id, false);
            for (int t = 0; t < int(bin.unitCount) && t < formats::kMaxUnitTypes; ++t)
                if (bin.units[t].specialBehavior == game::behaviour::kSardaukar) {
                    type = t;
                    break;
                }
        }
    }
    queueSpeech(int(bin.units[type].voices[(order ? 9 : 0) + house * 3 + variant]), false);
}

// ---------------------------------------------------------------------------------------
// Sound (re/notes/audio.md)

int Session::sfxVolume() const { return int(std::lround(std::clamp(settings_.soundVolume, 0.0f, 1.0f) * 100)); }

// The battlefield view in map pixels (BattleFieldPosX/Y, BattleFieldWidth/Height).
game::SoundView Session::soundView() const {
    return {int(cam_.x), int(cam_.y), int(viewW_ / cam_.zoom), int(viewH_ / cam_.zoom)};
}

void Session::queueSpeech(int sample, bool queue, int throttle, int priority) {
    if (!out_->ok() || sample < 0) return;
    requestSpeech(sample, queue, throttle, priority, world_->gameTicks());
}

// QueueAudioToPlay with the optional D2K_SPEECH_LOG=1 trace: every request, its flags and what became of it.
void Session::requestSpeech(int sample, bool queue, int throttle, int priority, std::uint32_t ticks) {
    static const bool log = [] {
        const char* e = std::getenv("D2K_SPEECH_LOG");
        return e && *e && *e != '0';
    }();
    speech().setModern(settings_.modernAnnouncer);
    const auto r = speech().queueEx(*out_, sample, queue, throttle, priority, ticks);
    if (log)
        SDL_Log("speech: tick %u %s always=%d throttle=%d prio=%d -> %s (waiting %d+%d)", ticks, out_->bank()->nameOf(sample).c_str(),
                int(queue), throttle, priority, game::SoundSystem::resultName(r), speech().queued(0), speech().queued(1));
}

void Session::mentatSpeech(const char* name, bool queue) {
    if (!sounds_) return;
    queueSpeech(mentatSample(name), queue);
}

// The player's house advisor line `name` (-1 = none). An Emperor announcer line OpenD2K has no file for falls back
// to the Harkonnen advisor's.
int Session::mentatSample(const char* name) const {
    const char* prefix = mentatPrefix();
    if (!prefix || !sounds_) return -1;
    const int id = sounds_->idOf(std::string(prefix) + name);
    if (id >= 0 || std::string(prefix) != SoundBank::kEmperorPrefix) return id;
    return sounds_->idOf(std::string(game::mentatPrefixForHouse(world_->sides()[playerSide_].house)) + name);
}

// PlayMentatSound's house prefix (game::mentatPrefixForHouse): S_ / H_ / O_; the Emperor takes the Harkonnen advisor and
// the Mercenaries the Ordos one (not original).
const char* Session::mentatPrefix() const {
    // The Emperor's announcer: the Harkonnen advisor from the player's own game data (owner 2026-11-27: the generated
    // English announcer E_<event> sounded off), except in a speech language the game data has no speech in
    // (Ukrainian, Chinese, Dutch), which takes the Emperor's own announcer in that language (SoundBank::emperorAnnouncer).
    return game::mentatPrefixForHouse(world_->sides()[playerSide_].house, sounds_ && sounds_->emperorAnnouncer());
}

void Session::uiSound(const char* name) {
    if (out_->ok()) game::SoundSystem::playUi(*out_, sounds_->idOf(name), sfxVolume());
}

// Sample id of a world sound event (GetSoundTableID of its name; "%s%d" for numbered ones;
// PlayMentatSound's house prefix).
int Session::sampleOf(const game::SoundEvent& ev) const {
    if (!ev.name) return ev.id;
    if (!sounds_) return -1;
    if (ev.house) return mentatSample(ev.name);
    if (ev.variant != 0) return sounds_->idOf(std::string(ev.name) + std::to_string(ev.variant));
    return sounds_->idOf(ev.name);
}

void Session::playSoundEvents(const game::World& world) {
    if (!out_->ok()) return;
    const game::SoundView view = soundView();
    const int sfx = sfxVolume();
    const SplitState* two = cfg_.split;
    const bool shared = two && data_->start.mp && data_->start.mp->humanSideCount() == 1;
    for (const auto& ev : world.soundEvents()) {
        if (ev.wormElectricity && !settings_.wormElectricity) continue;
        if (ev.side >= 0 && ev.side != world.viewSide()) continue;  // another player's speech / sounds
        if (two && cfg_.splitPlayer != 0 && (ev.side < 0 || shared)) continue;  // (both Worlds report them: played once)
        // "Unit ready announcement: When the order is complete" (Settings::unitReadySpeech; not original): quiet while the
        // factory still has units of the order to build.
        if (ev.unitType >= 0 && settings_.unitReadySpeech == Settings::UnitReadySpeech::OrderComplete &&
            !world.unitOrderComplete(ev.side >= 0 ? ev.side : world.viewSide(), ev.unitType, ev.factory))
            continue;
        // Multiplayer: a fight out of sight gives nothing away (MrChaser and strategyfun, 2026-12-24). Split screen: what
        // either half has uncovered is heard.
        if (world.multiplayer() && mapRenderer_ && mapRenderer_->showShroud) {
            bool heard = !game::soundOutOfSight(world, ev, world.viewSide(), !two && fogOfWarOn() ? &fog_ : nullptr);
            for (int o = 0; two && !heard && o < game::kMaxSides; ++o)
                heard = world.isHuman(o) && !game::soundOutOfSight(world, ev, o, nullptr);
            if (!heard) continue;
        }
        const int id = sampleOf(ev);
        if (id < 0) continue;
        if (ev.onScreen && !view.contains(ev.spotX, ev.spotY) && !(two && ev.side < 0 && two->view[1].contains(ev.spotX, ev.spotY))) continue;
        if (ev.tileX >= 0) {
            if (ev.unique && game::SoundSystem::playing(*out_, id)) continue;
            if (two && ev.side < 0) {  // split screen: as the half hears it that hears it louder
                int pan = 0, volume = 0;
                game::SoundSystem::louderMix(ev.tileX, ev.tileY, two->view[0], two->view[1], world.width(), sfx, pan, volume);
                game::SoundSystem::startSample(*out_, id, pan, volume, 1, 5, 2);
            } else {
                game::SoundSystem::playAt(*out_, id, ev.tileX, ev.tileY, view, world.width(), sfx);
            }
        } else {
            requestSpeech(id, ev.queue, ev.throttle, ev.priority, world.gameTicks());
        }
    }
}

// Drop-in build-up (render/building_dropin.hpp): the landing thud - the original's concrete placement
// sound (S_BUILDCONC) at the building, one per frame, only for landings in view (Effects reports those).
void Session::playDropInSounds(const game::World& world, const render::Effects& fx) {
    if (fx.dropInImpacts().empty() || !out_->ok() || !sounds_) return;
    static const int kThud = sounds_->idOf("S_BUILDCONC");
    if (kThud < 0) return;
    const auto& im = fx.dropInImpacts().front();
    if (cfg_.split && cfg_.splitPlayer != 0 && cfg_.split->view[0].contains(int(im.x0 + im.x1) / 2, int(im.y0 + im.y1) / 2)) return;  // half 1 plays it
    game::SoundSystem::playAt(*out_, kThud, int(im.x0 + im.x1) / 64, int(im.y0 + im.y1) / 64, soundView(), world.width(),
                              sfxVolume());
}

// Top-left tile of the placement footprint, centred on the cursor. Concrete keeps the
// original anchor (Display__DrawConcretePlacementMarkers 0x4288d0: the cursor cell is the
// top-left of the 4x4 tilesOccupiedSolid mask).
std::pair<int, int> Session::placementTile(float sx, float sy) const {
    float wx = 0, wy = 0;
    screenToWorld(sx, sy, wx, wy, false);
    const auto& t = data_->templates.bin.buildings[std::max(0, placingType_)];
    if (t.specialBehavior == game::building_behaviour::kConcrete) return {int(wx) / 32, int(wy) / 32};
    const int fw = std::max(1, t.artWidth / 32), fh = std::max(1, t.artHeight / 32);
    return {int(wx) / 32 - (fw - 1) / 2, int(wy) / 32 - (fh - 1) / 2};
}

// Picking / box selection with the units where they are drawn (Session::pickDrawn), for one call.
struct Session::DrawnScope {
    const Session& s;
    bool on;
    explicit DrawnScope(const Session& ss) : s(ss), on(ss.pickDrawn() && ss.world_) {
        if (on) s.motion_.applyDrawn(*s.world_);
    }
    ~DrawnScope() {
        if (on) s.motion_.restoreDrawn(*s.world_);
    }
};

render::PanelCorner Session::panelWorldCorner() const {
    if ((!compactSidebar_ && !insetHud()) || view3d()) return {};
    const float bottom = classicUi() ? float(viewH_) : sidebar_->bottom();
    return {cam_.x + panelX_ / cam_.zoom, cam_.y + bottom / cam_.zoom,
            cam_.x + hudBounds_.right / cam_.zoom};
}

// HandleBattlefieldClick (0x4433a0) needs four pixels on both axes to start a box.
static bool selectionBox(float x0, float y0, float x1, float y1) {
    return std::abs(x1 - x0) >= 4 && std::abs(y1 - y0) >= 4;
}

void Session::selectInRect(float x0, float y0, float x1, float y1, bool additive) {
    const DrawnScope drawn(*this);
    const bool click = !selectionBox(x0, y0, x1, y1);
    if (click) {  // A thin drag is a single click at release, never a long strip of units.
        x0 = x1;
        y0 = y1;
    }
    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);
    // "Box select harvesters: No" (Settings::boxSelectHarvesters; not original): a box with other units in it leaves the
    // harvesters / MCVs out (render/selection.hpp skipEconomyUnits). Only this (Modern) box: Original controls use
    // originalBoxSelect.
    const bool skipEconomy = !click && !settings_.boxSelectHarvesters;
    if (view3d() && !click) {  // 3D: the box is a screen rectangle, not a world one
        if (!additive) deselectAll();
        auto& me3 = world_->sides()[playerSide_];
        std::vector<int> boxed;
        for (int i = me3.firstUnit; i != -1; i = me3.nextObject(i))
            if (render::unitSelectable(*world_, me3.units[i]) && unitInScreenBox(me3.units[i], x0, y0, x1, y1)) boxed.push_back(i);
        render::skipEconomyUnits(*world_, playerSide_, boxed, skipEconomy);
        for (int i : boxed) me3.units[i].selected = true;
        return;
    }
    if (view3d()) {  // 3D click: the picked world point as a tiny box
        float px = 0, py = 0;
        screenToWorld((x0 + x1) / 2, (y0 + y1) / 2, px, py);
        x0 = x1 = (px - cam_.x) * cam_.zoom;
        y0 = y1 = (py - cam_.y) * cam_.zoom;
    } else if (click && infantryScaleDrawn() > 1.0f) {  // 2D, infantry drawn bigger: a click on one picks it
        float px = cam_.x + (x0 + x1) / 2 / cam_.zoom, py = cam_.y + (y0 + y1) / 2 / cam_.zoom;
        snapToDrawnInfantry(px, py);
        x0 = x1 = (px - cam_.x) * cam_.zoom;
        y0 = y1 = (py - cam_.y) * cam_.zoom;
    }
    float wx0 = cam_.x + x0 / cam_.zoom, wy0 = cam_.y + y0 / cam_.zoom;
    float wx1 = cam_.x + x1 / cam_.zoom, wy1 = cam_.y + y1 / cam_.zoom;
    if (click) { wx0 -= 12; wy0 -= 12; wx1 += 12; wy1 += 12; }
    auto& me = world_->sides()[playerSide_];
    if (!additive) deselectAll();
    // Own selectable units only: never a carryall / frigate / ornithopter, a carried or dead one (render/selection.hpp).
    const bool any = render::selectUnitsInWorldBox(*world_, playerSide_, wx0, wy0, wx1, wy1, click, skipEconomy,
                                                   click ? render::PanelCorner{} : panelWorldCorner());
    if (click && !any) {
        // Clicked no unit: select an own building on that tile (GetBuildingOnTile_0).
        int bs = -1, bi = -1;
        const float cx = cam_.x + (x0 + x1) / 2 / cam_.zoom, cy = cam_.y + (y0 + y1) / 2 / cam_.zoom;
        int us = -1, ui = -1;
        if (world_->buildingAt(int(cx) / 32, int(cy) / 32, bs, bi) && bs == playerSide_) {
            me.buildings[bi].selected = !game::isSite(me.buildings[bi]);  // (a site: a right click cancels it)
        } else if (!additive) {
            // Another side's unit or building: select it for viewing only (as in the original).
            const game::Unit* u = world_->unitAt(int(cx), int(cy), us, ui);
            // (a cloaked enemy is not there for us: as the original click, 0x4433a0)
            if (u && (u->flags & game::unit_flags::kCloaked) && world_->diplomacy(playerSide_, us) != 0) u = nullptr;
            if (u && !(u->flags & game::unit_flags::kExcluded)) world_->sides()[us].units[ui].selected = true;
            else if (bs >= 0 && !game::isSite(world_->sides()[bs].buildings[bi])) world_->sides()[bs].buildings[bi].selected = true;
        }
    }
}

// DeselectAllForAllSides: other sides' objects can be selected for viewing too.
void Session::deselectAll() {
    for (auto& sd : world_->sides()) {
        for (auto& u : sd.units) u.selected = false;
        for (auto& b : sd.buildings) b.selected = false;
    }
}

bool Session::anyUnitSelected() const {
    const auto& me = world_->sides()[playerSide_];
    for (int i = me.firstUnit; i != -1; i = me.nextObject(i))
        if (me.units[i].selected) return true;
    return false;
}

// SelectAllUnitsInArea 0x4a5ae0: own units whose pixel position lies strictly inside the box
// (not carried/flying 0x140, not still leaving a factory, not state 0x11). Only when there is
// at least one does it replace the selection. Shift adds instead (not original).
bool Session::originalBoxSelect(float x0, float y0, float x1, float y1, bool additive, bool skipEconomy) {
    const DrawnScope drawn(*this);
    const int wx0 = int(cam_.x + std::min(x0, x1) / cam_.zoom), wx1 = int(cam_.x + std::max(x0, x1) / cam_.zoom);
    const int wy0 = int(cam_.y + std::min(y0, y1) / cam_.zoom), wy1 = int(cam_.y + std::max(y0, y1) / cam_.zoom);
    auto& me = world_->sides()[playerSide_];
    const auto panel = panelWorldCorner();
    auto inBox = [&](const game::Unit& u) {
        if ((u.state == game::UnitState::LeavingBuilding && u.posSteps == 0) || int(u.state) == 0x11) return false;
        if (u.flags & 0x140) return false;
        if (render::unitNeverSelectable(*world_, u)) return false;  // (all flying: 0x40 above; kept explicit)
        if (view3d()) return unitInScreenBox(u, x0, y0, x1, y1);
        const int px = game::fixToPixel(u.posX), py = game::fixToPixel(u.posY);
        return wx0 < px && px < wx1 && wy0 < py && py < wy1 && !panel.covers(px, py);
    };
    std::vector<int> boxed;
    for (int i = me.firstUnit; i != -1; i = me.nextObject(i))
        if (inBox(me.units[i])) boxed.push_back(i);
    if (boxed.empty()) return false;
    if (!additive) deselectAll();
    render::skipEconomyUnits(*world_, playerSide_, boxed, skipEconomy);  // (not original; off with the default "Yes")
    for (int i : boxed) me.units[i].selected = true;
    return true;
}

// D2K_PICK_LOG=1 (debug, with Renderer3D::pick's log): the battlefield order a click gave.
static void logOrder(const char* how, game::SmartOrder r, int wx, int wy) {
    static const bool on = [] {
        const char* e = std::getenv("D2K_PICK_LOG");
        return e && *e && *e != '0';
    }();
    if (!on) return;
    static const char* const kNames[] = {"None",       "Move",     "AttackUnit",       "AttackBuilding",
                                         "AttackTile", "Friendly", "TurretAttackUnit", "TurretAttackBuilding", "Enter"};
    SDL_Log("order (%s): %s at cell (%d,%d)", how, kNames[int(r)], wx >> 5, wy >> 5);
}

// How far (px, on both axes) from a selected deployer's centre a click that hits no unit cell still means it.
constexpr int kDeployPickRadius = 20;

// A selected unit the deploy command applies to. An MCV counts even without room: World::orderDeploy then
// refuses it with the original's CANTDEPLOY speech (issue #10: the key/click used to do nothing at all).
static bool deployable(const game::World& world, int side, int unitIndex) {
    const game::Unit* u = world.sides()[side].units[unitIndex].alive ? &world.sides()[side].units[unitIndex] : nullptr;
    if (!u) return false;
    return world.unitTemplate(*u).specialBehavior == game::behaviour::kMcv || world.canDeploy(side, unitIndex);
}

// Modern deploy clicks use the drawn body as well as the occupied cell
// (X3M, Discord). Never look through a different vehicle or a building.
static int selectedDeployerAt(const game::World& world, int side, int x, int y) {
    int owner = -1, index = -1;
    if (const auto* u = world.unitAt(x, y, owner, index)) {
        if (owner != side || !u->selected || (u->flags & game::unit_flags::kExcluded)) return -1;
    } else {
        if (world.buildingAt(x >> 5, y >> 5, owner, index)) return -1;
        index = world.selectedUnitNear(side, x, y, kDeployPickRadius);
    }
    return index >= 0 && deployable(world, side, index) ? index : -1;
}

// (The gamepad's Original clicks do not change the key table: only touch and the mouse scheme do.)
KeyContext Session::keyContext() const {
    return {!(touchInput_ || settings_.controls == Settings::Controls::Original), view3d() != nullptr, &settings_.keys};
}

// The hotkeys' camera helpers. The original places the view in whole pixels (BattleFieldPos); glideViewOn is a cut
// without Smooth camera.
void Session::centreOnSelection() {
    auto& me = world_->sides()[playerSide_];
    double sx = 0, sy = 0;
    int n = 0;
    for (int i = me.firstUnit; i != -1; i = me.nextObject(i))
        if (me.units[i].selected) {
            sx += game::fixToPixel(me.units[i].posX);
            sy += game::fixToPixel(me.units[i].posY);
            ++n;
        }
    if (n == 0) {  // CenterViewportOnSelectedBuildings 0x4a5cd0: the footprints' centres
        for (int i = me.firstBuilding; i != -1; i = me.nextObject(i))
            if (me.buildings[i].selected) {
                const auto& bt = data_->templates.bin.buildings[me.buildings[i].type];
                sx += me.buildings[i].tileX * 32.0 + bt.artWidth / 2.0;
                sy += me.buildings[i].tileY * 32.0 + bt.artHeight / 2.0;
                ++n;
            }
    }
    if (n > 0) glideViewOn(float(sx / n), float(sy / n));
}

void Session::centreOnBase() {
    auto& me = world_->sides()[playerSide_];
    int bi = me.primaryBuilding[0];  // the primary construction yard
    if (bi < 0 || bi >= int(me.buildings.size()) || me.buildings[bi].type < 0 || !me.buildings[bi].alive) {
        bi = -1;
        for (int i = me.firstBuilding; i != -1; i = me.nextObject(i)) { bi = i; break; }
    }
    if (bi >= 0) {
        const auto& b = me.buildings[bi];
        const auto& bt = data_->templates.bin.buildings[b.type];
        glideViewOn(b.tileX * 32.0f + bt.artWidth / 2.0f, b.tileY * 32.0f + bt.artHeight / 2.0f);
        return;
    }
    for (int i = me.firstUnit; i != -1; i = me.nextObject(i))  // no building: the MCV (selected too, as the original)
        if (world_->unitTemplate(me.units[i]).specialBehavior == game::behaviour::kMcv) {
            deselectAll();
            me.units[i].selected = true;
            glideViewOn(float(game::fixToPixel(me.units[i].posX)), float(game::fixToPixel(me.units[i].posY)));
            return;
        }
}

void Session::selectNextUnit() {
    auto& me = world_->sides()[playerSide_];
    auto eligible = [&](const game::Unit& u) {  // not leaving a building / dead / hidden (0x140)
        return u.state != game::UnitState::LeavingBuilding && u.state != game::UnitState::Dead && !(u.flags & 0x140) &&
               !render::unitNeverSelectable(*world_, u);
    };
    int cur = -1;  // the first selected unit in list order
    for (int i = me.firstUnit; i != -1 && cur < 0; i = me.nextObject(i))
        if (me.units[i].selected && eligible(me.units[i])) cur = i;
    deselectAll();
    int pick = -1;
    if (cur >= 0)
        for (int i = me.nextObject(cur); i != -1 && pick < 0; i = me.nextObject(i))
            if (eligible(me.units[i])) pick = i;
    for (int i = me.firstUnit; i != -1 && pick < 0; i = me.nextObject(i))  // wrap round to the first one
        if (eligible(me.units[i])) pick = i;
    if (pick < 0) return;
    me.units[pick].selected = true;
    centreOnSelection();
}

// One hotkey action (the table: keybindings.cpp). The same effects as the command buttons / clicks, no speech beyond
// what 0x445e90 plays (guard / retreat).
bool Session::doHotkey(KeyAction a) {
    game::World& world = *world_;
    const int side = playerSide_;
    const bool ended = myEndState() != game::GameEnd::None;
    auto& me = world.sides()[side];
    switch (a) {
    case KeyAction::Stop:  // GenerateStopOrder 0x459c40 (max 64)
        for (int i : world.orderGroup(side)) world.orderStop(side, i);
        return true;
    case KeyAction::Deploy:
        for (int i = me.firstUnit; i != -1; i = me.nextObject(i))
            if (me.units[i].selected && deployable(world, side, i)) world.orderDeploy(side, i);
        return true;
    case KeyAction::Scatter:
        if (!ended) world.orderScatterSelected(side);
        return true;
    case KeyAction::Guard:
        if (!ended && world.orderGuardSelected(side)) mentatSpeech("GUARDING", false);
        return true;
    case KeyAction::Retreat:
        if (!ended && world.orderRetreatSelected(side)) mentatSpeech("RETREAT", false);
        return true;
    case KeyAction::RecallHarvesters:
        if (!ended && world.orderRecallHarvesters(side)) mentatSpeech("RETREAT", false);
        return true;
    case KeyAction::RetreatArmed:
        if (!ended && world.orderRetreatArmed(side)) mentatSpeech("RETREAT", false);
        return true;
    case KeyAction::RepairBuildings:
    case KeyAction::RepairVehicles:
        if (!ended) repairGroup(a == KeyAction::RepairBuildings ? game::RepairGroup::Buildings : game::RepairGroup::Vehicles);
        return true;
    case KeyAction::Repair:  // 0x445e90: cursor mode 2 (the button toggles; the key sets it)
        if (!ended) cursorMode_ = 2, placingType_ = -1;
        return true;
    case KeyAction::Sell:
        if (!ended) cursorMode_ = 3, placingType_ = -1;
        return true;
    case KeyAction::SetPrimary:
        if (!ended) world.orderSetPrimarySelected(side);
        return true;
    case KeyAction::NextTrack: nextTrack_ = true; return true;  // the App skips the music track (App::updateSound)
    case KeyAction::GiveToPartner:  // "Transfers to allies" (session_coop.cpp)
        if (!ended) giveKey();
        return true;
    case KeyAction::PingMap: {  // co-op awareness: a ping at the cursor (map or minimap)
        if (!humanPingsAvailable()) {
            float x = mouseX_, y = mouseY_;
            if (classicUi() && gameW_ && gameH_) {
                x = present_.x + rawMouseX_ * present_.w / gameW_;
                y = present_.y + rawMouseY_ * present_.h / gameH_;
            }
            openAllyOrders(x, y);
            return true;
        }
        float wx = 0, wy = 0;
        if (coopRadarPoint(mouseX_, mouseY_, wx, wy)) {
            coopPing(wx, wy);
        } else if (inMapColumn(mouseX_, mouseY_) && mouseY_ >= 0 && mouseY_ < viewH_) {
            screenToWorld(mouseX_, mouseY_, wx, wy, false);
            coopPing(wx, wy);
        }
        return true;
    }
    case KeyAction::SendCredits:
        if (!ended) {
            const int to = transferTarget(true);
            if (to >= 0) sendCreditsTo(to, 1000);
            else if (world.multiplayer()) coopNotice(render::tr("Sending credits is off in this game (or no ally plays here)"), 3000);
        }
        return true;
    case KeyAction::CentreBase: centreOnBase(); return true;
    case KeyAction::NextUnit:
        if (!ended) selectNextUnit();
        return true;
    case KeyAction::SelectAllOnScreen:  // SelectAllUnitsInArea over the visible map
        if (!ended && originalBoxSelect(0, 0, mapInputWidth(), viewH_, false)) unitResponse(false);
        return true;
    case KeyAction::CentreSelection: centreOnSelection(); return true;
    case KeyAction::PauseMenu:
        if (!ended) setPaused(true);
        return true;
    case KeyAction::ResetCamera:  // 3D: north up, default tilt
        if (view3d()) {
            camYaw_ = std::round(camYaw_ / (2 * render3d::kPi)) * 2 * render3d::kPi;
            camTilt_ = render3d::Camera3D::kDefaultTilt;
        }
        return true;
    default: return false;
    }
}

// Left click on the battlefield in the original scheme (HandleBattlefieldClick 0x4433a0, mode 0,
// left button released; re/notes/timing.md §Input). Ctrl = force attack, Shift = toggle an own
// unit in the selection.
void Session::originalLeftClick(float sx, float sy) {
    game::World& world = *world_;
    const int side = playerSide_;
    auto& me = world.sides()[side];
    float fx = 0, fy = 0;
    screenToWorld(sx, sy, fx, fy);
    const int wx = int(fx), wy = int(fy);
    const int tx = wx >> 5, ty = wy >> 5;
    if (tx < 0 || ty < 0 || tx >= data_->scenario.width || ty >= data_->scenario.height) return;
    const SDL_Keymod mod = SDL_GetModState();
    const bool ctrl = (mod & SDL_KMOD_CTRL) != 0, shift = (mod & SDL_KMOD_SHIFT) != 0;
    const bool alt = (mod & SDL_KMOD_ALT) != 0;  // force move (crushers onto infantry)
    const bool anySel = anyUnitSelected();
    // World::smartOrder = the order part of 0x4433a0 (units, or a selected own turret when no
    // units are selected). Unit orders play the unit response; turret orders are silent.
    auto order = [&] {
        const game::SmartOrder r = world.smartOrder(side, wx, wy, ctrl, alt);
        logOrder("left click", r, wx, wy);
        if (r == game::SmartOrder::Move || r == game::SmartOrder::AttackUnit || r == game::SmartOrder::AttackBuilding ||
            r == game::SmartOrder::AttackTile)
            unitResponse(true);
        return r;
    };
    // Shrouded cell: move there (GenerateUnitMoveOrder) if anything is selected.
    if ((mapRenderer_->showShroud && ((world.shroudOf(world.viewSide(), tx, ty) & 0xF) == 1)) || fogHidesAt(wx, wy)) {
        if (anySel) {
            for (int i : world.orderGroup(side)) world.orderMove(side, i, tx, ty);  // max 64 (Order limit)
            unitResponse(true);
            orderFeedback(Feedback::Move, fx, fy);  // + AddCursorPuffAnimationToQueue
        }
        return;
    }
    int us = -1, ui = -1;
    // Not original (Enhanced / 3D presentation or Modern movement): a click that hits no unit and no building cell but
    // the body of a selected deployer - drawn over the next cell, or holding one cell while it drives - deploys it, as
    // a click on its cell does. The exact cell test made such a click a move order next to it (X3M, Discord 2026-12-05).
    // Graphics: Original with the original movement keeps the exact 1998 rule: only the cell under the pointer counts.
    if (!ctrl && !shift && !alt && (pickDrawn() || view3d() || world.modernMovement()) && !world.unitAt(wx, wy, us, ui)) {
        int bs = -1, bi = -1;
        const int di = world.buildingAt(tx, ty, bs, bi) ? -1 : world.selectedUnitNear(side, wx, wy, kDeployPickRadius);
        if (di >= 0 && deployable(world, side, di)) {
            world.orderDeploy(side, di);
            return;
        }
    }
    if (const game::Unit* u = world.unitAt(wx, wy, us, ui); u && !(u->flags & game::unit_flags::kExcluded)) {
        if (us == side && !ctrl) {
            game::Unit& own = me.units[ui];
            // Not original (owner 2026-11-26): Alt + click on own infantry with units selected moves them onto that
            // cell, so a soldier joins a group of 1..4 (the original's click only selects there and ignores Alt -
            // re/notes/movement.md §4.3; the move itself is the original's: CanUnitUseSquare lets own infantry join
            // while a sub-cell is free). Modern controls get the same from the right click (SmartOrder::Friendly).
            if (alt && !shift && anySel && !own.selected && world.unitTemplate(own).isInfantry) {
                for (int i : world.orderGroup(side)) world.orderMove(side, i, tx, ty);  // max 64 (Order limit)
                unitResponse(true);
                orderFeedback(Feedback::Move, fx, fy);
                return;
            }
            if (shift) {  // SelectUnit(.., toggle)
                own.selected = !own.selected;
            } else if (own.selected && deployable(world, side, ui)) {  // second click on a selected deployer (MCV, Devastator, thumper, saboteur)
                world.orderDeploy(side, ui);  // an MCV with no room says CANTDEPLOY (cursor 13 in the original)
                return;
            } else {  // SelectUnit(.., 0): deselect everything, select this one
                deselectAll();
                own.selected = true;
            }
            unitResponse(false);
            return;
        }
        // Another side's unit (or Ctrl): allied without Ctrl -> select it; with own units selected
        // attack it (Alt + enemy infantry + a crusher: drive over it); with none, a selected own
        // turret in reach fires at it, else select it for viewing only (0x4433a0).
        const game::SmartOrder r = order();
        if (r == game::SmartOrder::AttackUnit || r == game::SmartOrder::TurretAttackUnit)
            orderFeedback(Feedback::AttackUnit, fx, fy, us, ui);  // SetUnitToFlicker
        const bool hidden = (u->flags & game::unit_flags::kCloaked) && world.diplomacy(side, us) != 0;
        if (r == game::SmartOrder::Friendly || (r == game::SmartOrder::None && !anySel && !hidden)) {
            deselectAll();
            world.sides()[us].units[ui].selected = true;
        }
        return;
    }
    int bs = -1, bi = -1;
    if (const game::Building* b = world.buildingAt(tx, ty, bs, bi)) {
        const auto& bt = data_->templates.bin.buildings[b->type];
        if (bs == side && !ctrl) {
            // Refinery + only harvesters: dock; repair pad + a vehicle: repair (0x4433a0 -> 0x459540 / 0x4595e0).
            if (world.orderEnterBuilding(side, bi)) {
                unitResponse(true);
                return;
            }
            if (bt.flags & game::building_flags::kSelectable) {
                // A second click on a selected production building makes it primary.
                if (b->selected) {
                    if (world.orderPrimaryClick(side, tx, ty)) mentatSpeech("PRIMARY", false);
                }
                else if (!(b->flags & (game::building_flags::kBuildup | game::building_flags::kSelling | game::building_flags::kSite))) {
                    deselectAll();
                    me.buildings[bi].selected = true;
                }
            }
            return;
        }
        // Another side's building (or Ctrl): allied without Ctrl -> select it; a selected own turret
        // fires at it when in range (checked before the units), else units attack it; when nothing
        // is ordered and no units (or a turret) are selected, select it (template flag 0x200).
        const game::SmartOrder r = order();
        if (r == game::SmartOrder::AttackBuilding || r == game::SmartOrder::TurretAttackBuilding)
            orderFeedback(Feedback::AttackBuilding, fx, fy, bs, bi);  // SetBuildingToFlicker
        const bool selectIt = r == game::SmartOrder::Friendly ||
                              (r == game::SmartOrder::None && (!anySel || world.selectedBarrelBuilding(side)));
        if (selectIt && (bt.flags & game::building_flags::kSelectable) &&
            !(b->flags & (game::building_flags::kBuildup | game::building_flags::kSelling | game::building_flags::kSite))) {
            deselectAll();
            world.sides()[bs].buildings[bi].selected = true;
        }
        return;
    }
    // Open ground: move (Ctrl: attack the ground), both with a cursor puff at the click point.
    const game::SmartOrder r = order();
    if (r == game::SmartOrder::Move) orderFeedback(Feedback::Move, fx, fy);
    else if (r == game::SmartOrder::AttackTile) orderFeedback(Feedback::AttackGround, fx, fy);
}

// Order feedback (render only, render/order_feedback.hpp). Graphics: Original reproduces the
// original: a cursor puff for a move / attack-ground order on the battlefield (0x4433a0 ->
// AddCursorPuffAnimationToQueue 0x456d50; not for radar orders), the attacked target's blink is
// its flicker counter (set by the World orders). Enhanced / 3D: modern ground rings.
void Session::orderFeedback(Feedback kind, float wx, float wy, int targetSide, int targetIndex) {
    const bool original = mapRenderer_->classicSelection;
    switch (kind) {
    case Feedback::Move:
    case Feedback::AttackGround:
        if (original) orderFeedback_.addPuff(int(wx), int(wy));
        else orderFeedback_.addMove(wx, wy, kind == Feedback::AttackGround);
        break;
    case Feedback::RadarMove:
        if (!original) orderFeedback_.addMove(wx, wy, false);
        break;
    case Feedback::AttackMove:  // not original: the puff like a move (Original), an orange ring (Enhanced / 3D)
        if (original) orderFeedback_.addPuff(int(wx), int(wy));
        else orderFeedback_.addAttackMove(wx, wy);
        break;
    case Feedback::RadarAttackMove:
        if (!original) orderFeedback_.addAttackMove(wx, wy);
        break;
    case Feedback::AttackUnit:
    case Feedback::AttackBuilding:
        // Only the target's blink (its flicker counter, as in the original; Enhanced draws it as a brief
        // brightening) - no red ring around it (owner 2026-11-14: "I don't like this red circle").
        break;
    }
}

// Attack-move input (not original; Settings::attackMove, game/attack_move.cpp).
bool Session::attackMoveHeld() const {
    int n = 0;
    const bool* keys = keyboard(&n);
    // The physical A key (scancode), so it works with any keyboard layout (a Russian layout has no "a"
    // keycode - the owner's attack-move did nothing there). Same for the other letter hotkeys.
    if (!actionHeld(KeyAction::AttackMove, keys, n, keyContext())) return false;
    return (SDL_GetModState() & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_ALT)) == 0;
}

// Shift-queued orders (not original; Settings::shiftQueue, game/order_queue.cpp). Modern mouse controls only: the
// Original controls keep Shift + click as the 1998 selection toggle; touch and gamepad have no Shift.
bool Session::shiftQueueHeld() const {
    if (originalControls() || !settings_.shiftQueue) return false;
    return (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
}

std::size_t Session::queueOrdersFrom() const { return world_->pendingOrderCount(); }

// After an order click: with Shift (queue) the unit orders it queued become steps of the units' lists (a plain order
// clears them in the simulation). Either way the target lines show for a moment.
void Session::queueOrdersEnd(std::size_t from, bool queue) {
    if (world_->pendingOrderCount() <= from) return;  // (no order was given)
    if (queue) world_->queueOrdersSince(from);
    targetLinesOrderNs_ = SDL_GetTicksNS();
}

// Target lines (not original; Settings::targetLines): the selected units' lines, full strength while Shift is held (Modern
// controls) or for the units that have a list, else only for a moment after an order (fading out).
void Session::drawTargetLines(const std::function<bool(float, float, float&, float&)>& toScreen, float zoom) {
    if (settings_.targetLines == Settings::TargetLines::Off || !world_) return;
    const bool always = settings_.targetLines == Settings::TargetLines::Always;
    constexpr double kShowS = 1.4, kFadeS = 0.6;
    const double since = targetLinesOrderNs_ ? double(SDL_GetTicksNS() - targetLinesOrderNs_) / 1e9 : 1e9;
    float flash = since < kShowS ? 1.0f : since < kShowS + kFadeS ? float(1.0 - (since - kShowS) / kFadeS) : 0.0f;
    const bool shift = !originalControls() && (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
    if (shift || always) flash = 1.0f;
    const float queued = world_->queuedOrders().empty() ? 0.0f : 0.85f;
    render::drawTargetLines(r_, *world_, playerSide_, 0.85f * flash, std::max(queued, 0.85f * flash),
                            std::max(1.0f, zoom) * std::max(1.0f, Ui::bodyScaleFor(outW_, outH_) * 0.75f), toScreen);
}

bool Session::attackMoveActive() const {
    // (Touch: only the armed mode - the touch bar's Attack-move button; a held A key needs a keyboard.)
    if (cursorMode_ != 0 || placingType_ >= 0) return false;
    return (attackMoveArmed_ && attackMoveAllowed()) || (ruleAttackMove() && !touchInput_ && attackMoveHeld());
}

bool Session::attackMoveClick(float wx, float wy) {
    attackMoveArmed_ = false;
    game::World& world = *world_;
    const int side = playerSide_;
    const int tx = int(wx) >> 5, ty = int(wy) >> 5;
    if (!world.inBounds(tx, ty) || !anyUnitSelected()) return false;
    // A visible enemy under the cursor: the ordinary attack order on it.
    if (!(mapRenderer_->showShroud && ((world.shroudOf(world.viewSide(), tx, ty) & 0xF) == 1)) && !fogHidesAt(int(wx), int(wy))) {
        int os = -1, oi = -1;
        bool enemy = false;
        if (const game::Unit* u = world.unitAt(int(wx), int(wy), os, oi))
            enemy = os != side && world.diplomacy(side, os) != 0 && !(u->flags & game::unit_flags::kExcluded) &&
                    !(u->flags & game::unit_flags::kCloaked);
        if (!enemy && world.buildingAt(tx, ty, os, oi)) enemy = os != side && world.diplomacy(side, os) != 0;
        if (enemy) {
            const game::SmartOrder r = world.smartOrder(side, int(wx), int(wy), false, false);
            logOrder("attack-move click", r, int(wx), int(wy));
            if (r == game::SmartOrder::AttackUnit || r == game::SmartOrder::TurretAttackUnit)
                orderFeedback(Feedback::AttackUnit, wx, wy, os, oi);
            else if (r == game::SmartOrder::AttackBuilding || r == game::SmartOrder::TurretAttackBuilding)
                orderFeedback(Feedback::AttackBuilding, wx, wy, os, oi);
            if (r == game::SmartOrder::AttackUnit || r == game::SmartOrder::AttackBuilding) unitResponse(true);
            if (r != game::SmartOrder::None) return true;
        }
    }
    if (world.orderGroupAttackMove(side, tx, ty) == 0) return false;  // the selected units (Order limit)
    orderFeedback(Feedback::AttackMove, wx, wy);
    unitResponse(true);
    return true;
}

// An order through the radar / minimap at world point (wx, wy). Plain: GenerateUnitMoveOrder to
// the cell for every selected unit (0x4433a0 radar branch: outpost with power, units selected; the
// orderGroup keeps the original 64-unit Order limit) + the order response. Smart (Modern controls'
// right click): the same as a right click on that cell of the battlefield - attack what is there
// (Ctrl: force attack, Alt: force move), else move; a shrouded cell is always a plain move.
bool Session::minimapOrder(float wx, float wy, bool smart) {
    game::World& world = *world_;
    const int side = playerSide_;
    // Shift (Modern controls): the orders go to the end of the units' lists (not original; game/order_queue.cpp).
    struct QueueScope {
        Session& s;
        std::size_t from;
        bool queue;
        ~QueueScope() { s.queueOrdersEnd(from, queue); }
    } queueScope{*this, queueOrdersFrom(), shiftQueueHeld()};
    if (!anyUnitSelected()) return false;
    const int tx = int(wx) >> 5, ty = int(wy) >> 5;
    if (!world.inBounds(tx, ty)) return false;
    const float cx = tx * 32.0f + 16, cy = ty * 32.0f + 16;
    if (attackMoveActive()) {  // not original: attack-move there
        attackMoveArmed_ = false;
        if (world.orderGroupAttackMove(side, tx, ty) == 0) return false;
        unitResponse(true);
        orderFeedback(Feedback::RadarAttackMove, cx, cy);
        return true;
    }
    if (smart && !(mapRenderer_->showShroud && ((world.shroudOf(world.viewSide(), tx, ty) & 0xF) == 1)) &&
        !fogHidesAt(int(cx), int(cy))) {
        const SDL_Keymod mod = SDL_GetModState();
        game::SmartOrder r =
            world.smartOrder(side, int(cx), int(cy), (mod & SDL_KMOD_CTRL) != 0, (mod & SDL_KMOD_ALT) != 0);
        if (r == game::SmartOrder::Friendly) {
            for (int i : world.orderGroup(side)) world.orderMove(side, i, tx, ty);
            r = game::SmartOrder::Move;
        }
        int ts = -1, ti = -1;
        switch (r) {
        case game::SmartOrder::Move: orderFeedback(Feedback::RadarMove, cx, cy); break;
        case game::SmartOrder::AttackTile: if (!mapRenderer_->classicSelection) orderFeedback_.addMove(cx, cy, true); break;
        case game::SmartOrder::AttackUnit:
            if (world.unitAt(int(cx), int(cy), ts, ti)) orderFeedback(Feedback::AttackUnit, cx, cy, ts, ti);
            break;
        case game::SmartOrder::AttackBuilding:
            if (world.buildingAt(tx, ty, ts, ti)) orderFeedback(Feedback::AttackBuilding, cx, cy, ts, ti);
            break;
        default: return false;
        }
        unitResponse(true);
        return true;
    }
    for (int i : world.orderGroup(side)) world.orderMove(side, i, tx, ty);  // GenerateUnitMoveOrder (max 64)
    unitResponse(true);
    orderFeedback(Feedback::RadarMove, cx, cy);
    return true;
}

void Session::updateMinimap(const game::World& world, int side, bool blank) {
    if (minimap_->large()) return;
    render::FrameProbe::Scope ps("minimap");
    const bool detailed = settings_.detailedMinimap && settings_.enhanced() && !classicPeek() && !cfg_.presetPreview && !blank;
    render::Minimap::Ground ground;
    if (detailed) {
        ground.atlas = atlas_.get();
        if (auto* scene = view3d()) {
            ground.overhead = scene->radarTerrain();
            ground.revision = scene->radarRevision();
        } else if ((ground.layer = mapRenderer_->terrainLayer)) {
            ground.revision = ground.layer->overviewRevision();
        }
    }
    minimap_->rebuild(world, side, blank, detailed ? &ground : nullptr);
}

bool Session::radarOn() const { return world_->radarActive(playerSide_); }
bool Session::minimapNavigate() const { return settings_.minimapNavigates(); }
bool Session::minimapLive() const { return minimapNavigate() || radarOn(); }

bool Session::minimapPoint(float sx, float sy, float& wx, float& wy) const {
    if (!minimapLive()) return false;  // no radar: the logo takes no clicks (Minimap without radar: Original)
    const SDL_FPoint p{sx, sy};
    if (!SDL_PointInRectFloat(&p, &minimapArea_)) return false;  // (phone: the radar may be hidden)
    return minimap_->screenToWorld(sx, sy, wx, wy);
}

bool Session::centreFromMinimap(float sx, float sy) {
    float wx = 0, wy = 0;
    if (!minimapPoint(sx, sy, wx, wy)) return false;
    glideViewOn(wx, wy);
    return true;
}

void Session::glideViewOn(float wx, float wy) {
    if (!smoothCam() || view3d() || classicUi() || !world_) {  // 3D: render3d::Camera3D eases the jump itself
        camSmooth_.cancelGlide();
        centreViewOn(wx, wy);
        return;
    }
    render::Camera to = cam_;
    to.x = wx - viewW_ / (2 * cam_.zoom);
    to.y = wy - viewH_ / (2 * cam_.zoom);
    clampCamera(to, data_->scenario, panWidth2D(), viewH_, cameraBeyond());
    camSmooth_.cancelZoom();
    // Near (within ~1.5 views): a quick glide; farther: a cut (a long glide only smears the map).
    const float vw = viewW_ / cam_.zoom, vh = viewH_ / cam_.zoom;
    if (std::abs(to.x - cam_.x) <= 1.5f * vw && std::abs(to.y - cam_.y) <= 1.5f * vh) {
        camSmooth_.glideTo(to.x, to.y);
    } else {
        camSmooth_.cancelGlide();
        camSmooth_.stop();
        cam_.x = to.x;
        cam_.y = to.y;
    }
}

void Session::setDrawW(int w) {
    if (w != drawW_ && drawW_ > 0) snapCamera_ = true;  // (3D: no glide from the old look-at; 2D ignores it)
    drawW_ = w;
}

void Session::centreViewOn(float wx, float wy) {
    cam_.x = wx - viewW_ / (2 * cam_.zoom);
    cam_.y = wy - viewH_ / (2 * cam_.zoom);
    const render3d::Renderer3D* v = view3d();
    if (!v || !v->ready()) return;
    // 3D: the camera looks at the centre of the drawn area (drawW_: the whole window under a
    // translucent panel), so the visible centre's ground point sits off the look-at point. That
    // offset depends only on zoom / yaw / tilt (ground plane), so subtract it.
    const render3d::Camera3D& c = v->camera();
    float gx = 0, gy = 0;
    c.groundPoint(viewW_ * 0.5f, viewH_ * 0.5f, gx, gy);
    const float lookX = wx - (gx - c.pose().cx), lookY = wy - (gy - c.pose().cy);
    cam_.x = lookX - drawW_ / (2 * cam_.zoom);
    cam_.y = lookY - viewH_ / (2 * cam_.zoom);
}

bool Session::viewFootprint3D(std::vector<SDL_FPoint>& poly) const {
    poly.clear();
    const render3d::Renderer3D* v = view3d();
    if (!v || !v->ready() || !world_) return false;
    const render3d::Camera3D& c = v->camera();
    // The four screen edges, sampled (a ray clamped at the far plane bends an edge).
    constexpr int kSteps = 8;
    const float w = float(viewW_), h = float(viewH_);
    const SDL_FPoint corner[5] = {{0, 0}, {w, 0}, {w, h}, {0, h}, {0, 0}};
    for (int e = 0; e < 4; ++e)
        for (int i = 0; i < kSteps; ++i) {
            const float t = float(i) / kSteps;
            float gx = 0, gy = 0;
            c.groundPoint(corner[e].x + (corner[e + 1].x - corner[e].x) * t,
                          corner[e].y + (corner[e + 1].y - corner[e].y) * t, gx, gy);
            poly.push_back({gx, gy});
        }
    // Sutherland-Hodgman against the map rectangle.
    const float mapW = world_->width() * 32.0f, mapH = world_->height() * 32.0f;
    auto clip = [&](auto inside, auto cut) {
        std::vector<SDL_FPoint> out;
        for (std::size_t i = 0; i < poly.size(); ++i) {
            const SDL_FPoint a = poly[i], b = poly[(i + 1) % poly.size()];
            const bool ia = inside(a), ib = inside(b);
            if (ia) out.push_back(a);
            if (ia != ib) out.push_back(cut(a, b));
        }
        poly.swap(out);
    };
    auto atX = [](SDL_FPoint a, SDL_FPoint b, float x) {
        const float t = (x - a.x) / (b.x - a.x);
        return SDL_FPoint{x, a.y + (b.y - a.y) * t};
    };
    auto atY = [](SDL_FPoint a, SDL_FPoint b, float y) {
        const float t = (y - a.y) / (b.y - a.y);
        return SDL_FPoint{a.x + (b.x - a.x) * t, y};
    };
    clip([](SDL_FPoint p) { return p.x >= 0; }, [&](SDL_FPoint a, SDL_FPoint b) { return atX(a, b, 0); });
    clip([&](SDL_FPoint p) { return p.x <= mapW; }, [&](SDL_FPoint a, SDL_FPoint b) { return atX(a, b, mapW); });
    clip([](SDL_FPoint p) { return p.y >= 0; }, [&](SDL_FPoint a, SDL_FPoint b) { return atY(a, b, 0); });
    clip([&](SDL_FPoint p) { return p.y <= mapH; }, [&](SDL_FPoint a, SDL_FPoint b) { return atY(a, b, mapH); });
    return true;
}

void Session::layout() {
    scaledOutputSize(r_, outW_, outH_);  // the window (at the fullscreen render scale), also while classicTarget_ is bound
    if (cfg_.outputW > 0 && cfg_.outputH > 0) outW_ = cfg_.outputW, outH_ = cfg_.outputH;  // offscreen (previews)
    // Output pixels per window point (Render resolution: Full on a Retina display; also changes
    // when the window moves to another display). Sizes below are chosen in points and drawn in
    // pixels, so Full looks the same size as Half, only sharper. The map zoom is in pixels.
    if (const float ppp = cfg_.outputW > 0 ? 1.0f : pixelsPerPoint(r_); ppp != ppp_) {
        if (!classicUi()) {  // keep the view centre
            const float oz = cam_.zoom, nz = oz * ppp / ppp_;
            cam_.x += outW_ / (2 * oz) - outW_ / (2 * nz);
            cam_.y += outH_ / (2 * oz) - outH_ / (2 * nz);
            cam_.zoom = nz;
        }
        ppp_ = ppp;
    }
    const int ptW = std::max(1, int(std::lround(outW_ / ppp_))), ptH = std::max(1, int(std::lround(outH_ / ppp_)));
    phone_ = false;
    compactSidebar_ = false;
    hudBounds_ = {0, outW_};
    panelX_ = outW_;
    if (classicUi()) {
        // Original frame at the game resolution (scale 1), scaled to the window: an integer
        // factor when that fills most of it, else the exact fit (letterboxed either way).
        Settings::gameResolution(settings_.resolution, ptW, ptH, gameW_, gameH_, cfg_.split != nullptr);  // the same game size at either density
        const float fit = std::min(float(outW_) / float(gameW_), float(outH_) / float(gameH_));
        float s = fit;
        if (fit >= 1.0f && std::floor(fit) / fit >= 0.85f) s = std::floor(fit);
        // The auto game size is rounded up (Settings::gameResolution): when an integer factor covers the window with
        // less than one game pixel to spare, use it and let the overshoot be cropped (no black bars on 20:9 phones).
        if (const float r = std::round(fit); r >= 1.0f && gameW_ * r >= outW_ && gameW_ * r < outW_ + r &&
                                              gameH_ * r >= outH_ && gameH_ * r < outH_ + r)
            s = r;
        // A half of a split screen: the fractional scale; what the rounded-up game size has too much is cropped.
        if (cfg_.split && settings_.resolution == "auto") s = std::max(float(outW_) / float(gameW_), float(outH_) / float(gameH_));
        present_ = SDL_FRect{std::floor((outW_ - gameW_ * s) / 2), std::floor((outH_ - gameH_ * s) / 2), gameW_ * s, gameH_ * s};
        hudBounds_ = cfg_.presetPreview ? render::HudBounds{0, gameW_} : overlayBounds(gameW_, gameH_);
        panelX_ = hudBounds_.right - render::ClassicSidebar::kSidebarW;
        classic_->layout(gameW_, gameH_, hudBounds_);
        const SDL_Rect bf = classic_->battlefield();
        viewW_ = bf.w;
        viewH_ = bf.h;
        // gamepad: the map under the translucent sidebar too; 3D keeps drawing under it while the panel makes it solid,
        // so the camera's look-at (the drawn area's centre) and the picture do not move (owner, Apple TV: Triangle jumped)
        setDrawW(padSidebar_ == 1 || (padSidebar_ == 2 && view3d()) ? gameW_ : viewW_);
        mapTop_ = bf.y;
        cam_.zoom = 1.0f;
        return;
    }
    mapTop_ = 0;
    phone_ = world_ && phoneWanted(ptW, ptH);
    if (phone_) {
        layoutPhone(ptW, ptH);
        return;
    }
    // Settings::uiScale (Enhanced / 3D): auto = UiSkin::scaleFor, else a fixed percentage; read
    // every frame, so a change in the pause options applies at once.
    if (!cfg_.presetPreview) hudBounds_ = overlayBounds(outW_, outH_);
    const int hudPtW = std::max(1, int(std::lround(hudBounds_.width() / ppp_)));
    float autoScale = render::UiSkin::scaleFor(hudPtW, ptH);
    if (const SDL_Point full = Ui::fullWindow(); cfg_.split && full.x > 0)  // a half: not much smaller than in the full window
        autoScale = splitScaleFloor(autoScale, render::UiSkin::scaleFor(int(std::lround(full.x / ppp_)), int(std::lround(full.y / ppp_))));
    float scale = Settings::uiScaleFor(settings_.uiScale, autoScale, hudPtW) * ppp_ * (settings_.tvControls() ? 1.25f : 1.0f);
    // The panel needs 432 of its px in height for the radar, the buttons and two rows of cards (1080 rows: 2.5, a TV's own size).
    // Above that the cards were gone: 175 % from a phone's settings on a TV (the owner's TCL, 2026-12-23).
    if (!cfg_.split) scale = std::max(std::min(scale, float(outH_) / 432.0f), 1.0f);
    compactSidebar_ = settings_.compactSidebar() && settings_.desktopSidebar() && !cfg_.presetPreview;
    const auto compact = render::CompactHud::layout(hudBounds_.width(), outH_, scale);
    skin_->setScale(compactSidebar_ ? compact.scale : scale);
    panelX_ = hudBounds_.panelStart(compactSidebar_ ? compact.width : int(skin_->px(160)));
    // An inset panel floats over the battlefield. Both outer strips receive
    // world clicks and remain in the camera footprint on the radar.
    viewW_ = insetHud() || recordClean() ? outW_ : std::max(64, panelX_);
    viewH_ = outH_;
    // Settings "Panel transparency" (Enhanced, not original): the column is translucent and the
    // battlefield is drawn under it as well (drawW_). The compact column also
    // exposes playable ground beneath its last row. viewW_ remains the width
    // of the unobstructed view for camera limits and centring.
    const auto pt = compactSidebar_ ? settings_.compactTransparency : settings_.panelTransparency;
    float opacity = pt == Settings::PanelTransparency::Medium ? 0.4f : pt == Settings::PanelTransparency::Light ? 0.65f : 1.0f;
    // Gamepad (docs/gamepad.md): half transparent while the map has focus, as the PS1's sidebar; solid in panel mode.
    if (padSidebar_ == 1) opacity = std::min(opacity, 0.5f);
    else if (padSidebar_ == 2) opacity = 1.0f;
    skin_->setPanelOpacity(opacity, opacity >= 1.0f ? 1.0f : opacity + 0.05f);
    setDrawW(compactSidebar_ || opacity < 1.0f || (padSidebar_ == 2 && view3d()) ? outW_ : viewW_);  // (3D: as above)
    command_->layout(float(panelX_), hudBounds_.right, outH_, compactSidebar_, settings_.repairButtons,
                     minimap_ && minimap_->large(), hudBounds_.left);
    command_->setRepairBoxHint(!originalControls() || touchInput_ || gamepadInput_);
    minimapArea_ = command_->radarRect();
}

// Include the roof at shallow angles and ignore buildings behind the camera.
SDL_FRect Session::productionFootprint(const game::Building& b) {
    const auto& t = data_->templates.bin.buildings[b.type];
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < 4; ++i) {
        const float wx = b.tileX * 32.f + (i & 1 ? t.artWidth : 0);
        const float wy = b.tileY * 32.f + (i & 2 ? t.artHeight : 0);
        float sx = (wx - cam_.x) * cam_.zoom, sy = (wy - cam_.y) * cam_.zoom;
        if (view3d() && !view3d()->worldToScreen(wx, wy, 0, sx, sy)) return {};
        x0 = std::min(x0, sx); x1 = std::max(x1, sx);
        y0 = std::min(y0, sy); y1 = std::max(y1, sy);
    }
    if (view3d()) {
        const auto bar = view3d()->buildingBar(b);
        if (bar.halfW > 0) y0 = std::min(y0, bar.top);
    } else {
        const float top = float(mapRenderer_->buildingTopsFor(*world_, b).bar);
        const float z = std::round(std::clamp(std::sqrt(cam_.zoom), 1.f, 2.f) * 2) / 2;
        y0 = std::min(y0, std::round(top * cam_.zoom - std::round(cam_.y * cam_.zoom)) - std::round(3 * z) * 2);
    }
    return {x0, y0, x1 - x0, y1 - y0};
}

void Session::drawProductionMenu() {
    const auto& w = *world_;
    const bool field = fieldOrders();
    if (!settings_.desktopSidebar() || !settings_.showProductionMenu(w.factoryQueues()) || cfg_.presetPreview ||
        rallyArmed_ || attackMoveActive() ||
        cursorMode_ != 0 || placingType_ >= 0 || touchPlacing() || padSidebar_ || leftDown_ || middleDrag_ ||
        sidebar_->drawerOpen() || (cheatMenu_ && cheatMenu_->placing())) return productionMenu_.hide();
    const auto* pinned = field ? producers_.find(producers_.open.id) : nullptr;
    const int id = pinned ? pinned->site.id : render::selectedSite(w, playerSide_, field);
    if (id < 0 || (!pinned && anyUnitSelected())) return productionMenu_.hide();
    const float pad = std::max(5.f, skin_->px(4));
    float top = std::max(command_->topBarH(), sidebar_->fieldBottom()) + pad;
    if (settings_.activeProducerDock() == Settings::ProducerDock::Credits && !producers_.tiles.empty()) {
        const auto& last = producers_.tiles.back().area;
        top = std::max({top, last.y + last.h + pad, producers_.next.y + producers_.next.h + pad});
    }
    const SDL_FRect view{hudBounds_.left + pad, top, panelX_ - hudBounds_.left - 2 * pad, viewH_ - top - pad};
    const bool keyboard = !gamepadInput_ && !touchInput_ && !kTouchPlatform && !settings_.tvControls();
    if (pinned) {
        // Keep the battlefield selection and the camera while choosing a
        // remote order. A click carries this producer's explicit identity.
        productionMenu_.draw(*skin_, *sidebar_, w, playerSide_, id, view, pinned->area, {}, mouseX_, mouseY_, keyboard);
        return;
    }
    const auto& s = w.sides()[playerSide_];
    const auto object = productionFootprint(s.buildings[id]);
    // A site below the radar can still open its menu to the left.
    auto visible = view;
    if (insetHud() || (field && object.y + object.h > sidebar_->bottom())) {
        visible.x = pad;
        visible.w = outW_ - 2 * pad;
    }
    if (!SDL_HasRectIntersectionFloat(&object, &visible)) return productionMenu_.hide();
    std::vector<render::ProductionSite> neighbours;
    for (int i = s.firstBuilding; i != -1; i = s.nextObject(i)) {
        if (i == id || render::sitePage(w, playerSide_, i, field) == render::BuildRingPage::Count) continue;
        const auto r = productionFootprint(s.buildings[i]);
        if (SDL_HasRectIntersectionFloat(&r, &view)) neighbours.push_back({i, r});
    }
    productionMenu_.draw(*skin_, *sidebar_, w, playerSide_, id, view, object, neighbours, mouseX_, mouseY_, keyboard);
}

namespace {
// Greedy word wrap to `width` (at spaces; text without spaces, as Chinese, at any character).
std::vector<std::string> wrapHintText(render::UiSkin& skin, const std::string& text, float width) {
    std::vector<std::string> lines;
    std::string line;
    std::size_t i = 0;
    while (i < text.size()) {
        // The next piece: a word with its trailing space, or one UTF-8 character of a run without spaces.
        std::size_t j = i;
        const bool spaced = text.find(' ') != std::string::npos;
        if (spaced) {
            while (j < text.size() && text[j] != ' ') ++j;
            if (j < text.size()) ++j;
        } else {
            ++j;
            while (j < text.size() && (static_cast<unsigned char>(text[j]) & 0xC0) == 0x80) ++j;
        }
        const std::string piece = text.substr(i, j - i);
        if (!line.empty() && skin.textW(line + piece) > width) {
            while (!line.empty() && line.back() == ' ') line.pop_back();
            lines.push_back(line);
            line.clear();
        }
        line += piece;
        i = j;
    }
    while (!line.empty() && line.back() == ' ') line.pop_back();
    if (!line.empty()) lines.push_back(line);
    return lines;
}
}  // namespace

bool Session::fieldHintHit(float x, float y) const {
    const SDL_FPoint p{x, y};
    return fieldHint_ == FieldHint::Shown && SDL_PointInRectFloat(&p, &fieldHintRect_);
}

// The first game with Field orders (owner and Astra, 0.0.7): a small one-time hint how to build. Never in Graphics:
// Original (fieldOrders() needs Enhanced / 3D), a replay, a preview or a one-frame / test run (cfg_.autoSaves is only
// set for a normal run); D2K_FIELD_HINT=1 shows it anyway for check shots. Shown once: settings.ini
// "fieldOrdersHintShown" is set the moment it appears.
void Session::drawFieldOrdersHint() {
    const auto& w = *world_;
    if (fieldHint_ == FieldHint::Pending) {
        const char* forced = std::getenv("D2K_FIELD_HINT");
        const bool force = forced && std::string_view(forced) == "1";
        const bool normal = cfg_.autoSaves && !settings_.fieldOrdersHintShown;
        if (fieldOrders() && !cfg_.presetPreview && !replayPlayer_ && (force || normal)) {
            fieldHint_ = FieldHint::Shown;
            fieldHintSince_ = SDL_GetTicks();
            if (normal) settings_.fieldOrdersHintShown = true;
        } else {
            fieldHint_ = FieldHint::Done;
        }
    }
    if (fieldHint_ != FieldHint::Shown) return;
    // Done once the player has found it: a building of theirs selected (the production list opens), or after 40 s.
    if (!fieldOrders() || render::selectedSite(w, playerSide_, true) >= 0 || SDL_GetTicks() - fieldHintSince_ > 40000) {
        fieldHint_ = FieldHint::Done;
        return;
    }
    auto& skin = *skin_;
    const auto dock = settings_.activeProducerDock();
    std::string body = render::tr("Select a building to build with it: click your Construction Yard, Barracks or Factory.");
    if (dock == Settings::ProducerDock::Services) body += std::string(" ") + render::tr("Or use Quick orders below the radar.");
    else if (dock == Settings::ProducerDock::Credits) body += std::string(" ") + render::tr("Or use Quick orders below your credits.");
    const float pad = skin.px(6), gap = skin.px(4), lh = skin.lineH() + skin.px(2);
    const float width = std::min(float(panelX_ - hudBounds_.left) - 2 * gap, std::max(skin.px(150), 330 * skin.ts()));
    const float close = std::round(lh);
    const auto lines = wrapHintText(skin, body, width - 2 * pad);
    const float h = std::round(2 * pad + lh * float(lines.size() + 1));
    const SDL_FRect box{std::round(float(panelX_) - width - gap), std::round(command_->topBarH() + gap), std::round(width), h};
    fieldHintRect_ = box;
    skin.fill({box.x + skin.px(1), box.y + skin.px(2), box.w, box.h}, render::Colour{0, 0, 0, 120});  // drop shadow (tooltip style)
    skin.fill(box, render::Colour{30, 20, 13, 236});
    const float one = std::max(1.0f, std::round(skin.k() * 0.6f));
    skin.outline(box, render::Colour{232, 168, 80, 220}, one);
    float y = box.y + pad;
    skin.label(render::tr("Field orders"), box.x + pad, y, render::UiSkin::kGold, 0, true);
    const SDL_FRect x{box.x + box.w - pad - close, box.y + pad * 0.5f, close, close};
    const SDL_FPoint m{mouseX_, mouseY_};
    skin.glyph(x, render::UiSkin::Icon::Close, SDL_PointInRectFloat(&m, &box) ? render::UiSkin::kSand : render::UiSkin::kDim, true);
    for (const auto& line : lines) {
        y += lh;
        skin.label(line, box.x + pad, y, render::UiSkin::kSand);
    }
}

bool Session::overUi(float x, float y) const {
    if (classicUi()) return insetHud() && x >= panelX_ && x < hudBounds_.right;
    if (phone_) {
        const SDL_FPoint p{x, y};
        return hud_->contains(x, y) || hud_->inDrawer(x, y) || SDL_PointInRectFloat(&p, &minimapArea_) || radarToolAt(x, y) >= 0;
    }
    return x >= mapInputWidth() || command_->contains(x, y) || sidebar_->contains(x, y) || productionMenu_.contains(x, y) ||
           fieldHintHit(x, y) ||
           (fieldOrders() && producers_.contains(x, y));
}

// Control groups (render/control_groups.hpp): single player Unit::groupId as the original; multiplayer this
// player's own table - the UI never changes simulated World state outside the order stream.
void Session::controlGroup(int grp, bool assign, bool add) {
    if (assign) {
        groups_.assign(*world_, playerSide_, grp);
        return;
    }
    if (!add) deselectAll();  // also another side's object being viewed (add: Shift+N keeps the selection)
    groups_.select(*world_, playerSide_, grp, add);
}

// Original UI input (HandleBattlefieldClick 0x4433a0): clicks outside the battlefield go to the
// sidebar / options bar; battlefield events are moved into map coordinates and handled by the
// common code (repair/sell/target modes first).
bool Session::handleClassicEvent(SDL_Event& e) {
    game::World& world = *world_;
    classic_->navigateWithoutRadar = minimapNavigate();  // (the pause menu may have changed it)
    const bool ended = myEndState() != game::GameEnd::None;
    switch (e.type) {
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const float x = e.button.x, y = e.button.y;
        if (e.button.button == SDL_BUTTON_RIGHT) cursorMode_ = 0;  // right press clears the click mode
        if (!classic_->inBattlefield(x, y)) {
            if (ended) return true;
            if (e.button.button == SDL_BUTTON_RIGHT) placingType_ = -1;
            // Modern controls on the original radar: left = camera (also with units selected), right =
            // order there (minimapOrder smart). Original controls: the original's radar (left with units
            // selected = move there, else centre the view; right = deselect), in ClassicSidebar.
            int rwx = 0, rwy = 0;
            if (!originalControls() && classic_->radarToWorld(x, y, world, playerSide_, rwx, rwy)) {
                // (Minimap without radar: Navigate - radar off: the camera only, no orders.)
                if (e.button.button == SDL_BUTTON_RIGHT) {
                    if (radarOn()) minimapOrder(rwx + 16.0f, rwy + 16.0f, true);
                    return true;
                }
                // (Attack-move confirm: Right click - the right click above gives it; the left click stays the camera.)
                if (e.button.button == SDL_BUTTON_LEFT && radarOn() && attackMoveActive() && !attackMoveOnRight() &&
                    anyUnitSelected()) {
                    minimapOrder(rwx + 16.0f, rwy + 16.0f, false);  // attack-move (not original)
                    return true;
                }
                if (e.button.button == SDL_BUTTON_LEFT) {
                    cam_.x = rwx - viewW_ / (2 * cam_.zoom);
                    cam_.y = rwy - viewH_ / (2 * cam_.zoom);
                    minimapDrag_ = true;
                    return true;
                }
            }
            const auto act = classic_->mouseDown(x, y, e.button.button, world, playerSide_, anyUnitSelected());
            classicAction(act, buildInput(e.button.which));
            for (const auto& name : classic_->takeSounds())  // QueueAudioToPlay(id, 0, 0, 0)
                if (sounds_) queueSpeech(sounds_->idOf(name), false);
            return true;
        }
        e.button.y -= float(mapTop_);
        if (!ended && e.button.button == SDL_BUTTON_LEFT && cursorMode_ != 0 && !repairBoxEnabled() && placingType_ < 0) {
            classicMapClick(e.button.x, e.button.y);
            return true;
        }
        return false;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP:
        classic_->mouseUp(e.button.button);
        if (e.button.button == SDL_BUTTON_LEFT) minimapDrag_ = false;
        e.button.y -= float(mapTop_);
        return false;
    case SDL_EVENT_MOUSE_MOTION:
        rawMouseX_ = e.motion.x;
        rawMouseY_ = e.motion.y;
        if (minimapDrag_) {
            int wx = 0, wy = 0;
            if (classic_->radarToWorld(e.motion.x, e.motion.y, world, playerSide_, wx, wy)) {
                cam_.x = wx - viewW_ / (2 * cam_.zoom);
                cam_.y = wy - viewH_ / (2 * cam_.zoom);
            }
        }
        e.motion.y -= float(mapTop_);
        return false;
    case SDL_EVENT_MOUSE_WHEEL: {
        const bool trackpad = trackpadWheel(e.wheel);
        if (trackpad && classic_->inBattlefield(e.wheel.mouse_x, e.wheel.mouse_y)) {
            if (dragging_) rightMoved_ = true;  // right button + scroll is a gesture, not a click
            panByScroll(e.wheel);  // (the original view has a fixed scale: no zoom to give the right button)
            return true;
        }
        classic_->wheel(e.wheel.mouse_x, e.wheel.mouse_y, e.wheel.y, world, playerSide_);
        return true;  // the original view has a fixed scale
    }
    default: return false;
    }
}

// The building is on the pointer until it is placed (or a right click / Esc drops it).
void Session::beginPlacement(int type) {
    placingType_ = type;
    cursorMode_ = 0;
    if (world_->onSite()) {  // ("Repeat build": the click on the card was the whole order)
        lastBuildType_ = type;
        lastBuildBuilding_ = true;
    }
}

bool Session::buildingIconClick(int type, bool cancel, BuildInput input) {
    auto& w = *world_;
    const int side = playerSide_;
    if (w.onSite()) {  // not original: placed first (a click gives BeginPlacement); cancelled from the last one placed on
        if (cancel) {
            if (placingType_ == type) placingType_ = -1;
            return w.orderCancelSiteType(side, type);
        }
        beginPlacement(type);
        return true;
    }
    const auto q = w.buildingQueue(side);
    const int waiting = w.buildingCountQueued(side, type);
    const auto click = input.yard(ruleExtendedQueue(), cancel, q.active && q.type == type && q.onHold, waiting > 0);
    bool ordered = false;
    switch (click) {
    case YardClick::Pick: ordered = w.orderBuildBuilding(side, type); break;
    case YardClick::One: ordered = w.orderQueueBuilding(side, type); break;
    case YardClick::Ten: ordered = w.orderQueueBuilding(side, type, 10); break;
    case YardClick::Remove:
        // Use the existing waiting-only order for each visible copy. A
        // delayed click can never cancel the building currently being paid for.
        for (int i = input.waitingToRemove(waiting); i > 0; --i)
            if (!w.orderUnqueueBuilding(side, type)) return false;
        return true;
    case YardClick::Cancel:
        if (!(ruleExtendedQueue() ? w.orderUnqueueBuilding(side, type, true) : w.orderCancelBuilding(side, type))) return false;
        placingType_ = -1;
        return true;
    }
    if (ordered) {
        lastBuildType_ = type;
        lastBuildBuilding_ = true;
    }
    return ordered;
}

// Extended queue gestures are translated at the input boundary. Every peer
// sees the resulting command and producer, regardless of the input device.
void Session::unitIconClick(int type, bool cancel, int target, BuildInput input) {
    game::World& world = *world_;
    const int side = playerSide_;
    // Encode the local selection here. Other peers consume only the resulting building ID.
    if (target != game::kNoIndex && (!world.factoryQueues() || !world.canProduceAt(side, type, target))) return;
    const int factory = target != game::kNoIndex ? target : world.selectedProducer(side, type);
    if (!cancel) {
        lastBuildType_ = type;
        lastBuildBuilding_ = false;
        lastFactory_ = {};
        if (target != game::kNoIndex) {
            const auto& b = world.sides()[side].buildings[target];
            lastFactory_ = {target, b.type, b.tileX, b.tileY, render::BuildRingPage::Units, {}};
        }
    }
    if (!ruleExtendedQueue()) {
        if (cancel) world.orderCancelUnit(side, type, factory);
        else if (world.orderBuildUnit(side, type, factory)) {
            ++quickCounts_[type];
            saveQuickBuild();
        }
        return;
    }
    const auto click = input.unit(cancel);
    bool queued = false;
    switch (click) {
    case UnitClick::One: queued = world.orderAutoAdd(side, type, 1, factory); break;
    case UnitClick::Ten: queued = world.orderAutoAdd(side, type, 10, factory); break;
    case UnitClick::Cycle: queued = world.orderAutoCycle(side, type, factory); break;
    case UnitClick::Cancel: queued = world.orderAutoCancel(side, type, factory); break;
    case UnitClick::RemoveOne: queued = world.orderAutoRemove(side, type, factory); break;
    case UnitClick::Toggle: queued = world.orderAutoInfinite(side, type, factory); break;
    }
    if (queued && !cancel) {  // the phone layout's quick-build strip puts the most ordered types first
        quickCounts_[type] += click == UnitClick::Ten ? 10 : 1;
        saveQuickBuild();
    }
    if (!queued) {  // not a queueable type (special weapons): the original orders
        if (cancel) world.orderCancelUnit(side, type, factory);
        else world.orderBuildUnit(side, type, factory);
    }
}

// The Enhanced panel's click result (render::Sidebar::click; the gamepad's build ring: Sidebar::ringClick).
void Session::sidebarAction(const render::SidebarAction& act, int target, BuildInput input) {
    game::World& world = *world_;
    const int side = playerSide_;
    using A = render::SidebarAction;
    if (fieldOrders() && (act.kind == A::BeginPlacement || act.kind == A::TargetWeapon)) sidebar_->closeDrawer();
    switch (act.kind) {
    case A::BuildBuilding: buildingIconClick(act.type, false, input); break;
    case A::CancelBuilding: buildingIconClick(act.type, true, input); break;
    case A::BeginPlacement: beginPlacement(act.type); break;
    case A::BuildUnit: unitIconClick(act.type, false, target, input); break;
    case A::CancelUnit: unitIconClick(act.type, true, target, input); break;
    case A::SpecialWeapon: world.orderSpecialWeapon(side, act.type); break;
    case A::TargetWeapon:
        if (fieldOrders()) {
            placingType_ = -1;
            if ((cursorMode_ == 4 || cursorMode_ == 5) && weaponBehaviour_ == act.type) {
                cursorMode_ = 0;
                break;
            }
        }
        cursorMode_ = act.type == game::behaviour::kOrnithopter ? 4 : 5;
        weaponBehaviour_ = act.type;
        placingType_ = -1;
        break;
    case A::StarportPick: world.orderStarportPick(side, act.type); break;
    case A::StarportUnpick: world.orderStarportUnpick(side, act.type); break;
    case A::StarportPurchase: world.orderStarportPurchase(side); break;
    case A::StarportCancel: world.orderStarportCancel(side); break;
    case A::Upgrade: world.orderUpgrade(side, act.type); break;
    case A::CancelUpgrade: world.orderCancelUpgrade(side, act.type); break;
    default: break;
    }
}

void Session::classicAction(const render::ClassicAction& a, BuildInput input) {
    game::World& world = *world_;
    const int side = playerSide_;
    using A = render::ClassicAction;
    switch (a.kind) {
    case A::BuildBuilding: buildingIconClick(a.type, false, input); break;
    case A::CancelBuilding: buildingIconClick(a.type, true, input); break;
    case A::BeginPlacement: beginPlacement(a.type); break;
    case A::BuildUnit: unitIconClick(a.type, false, game::kNoIndex, input); break;
    case A::CancelUnit: unitIconClick(a.type, true, game::kNoIndex, input); break;
    case A::SpecialWeapon: world.orderSpecialWeapon(side, a.type); break;
    case A::TargetWeapon: cursorMode_ = a.type == game::behaviour::kOrnithopter ? 4 : 5; weaponBehaviour_ = a.type; break;
    case A::Upgrade: world.orderUpgrade(side, a.type); break;
    case A::CancelUpgrade: world.orderCancelUpgrade(side, a.type); break;
    case A::RepairMode: cursorMode_ = cursorMode_ == 2 ? 0 : 2; placingType_ = -1; break;
    case A::SellMode: cursorMode_ = cursorMode_ == 3 ? 0 : 3; placingType_ = -1; break;
    // 0x4433a0: the mentat confirms guard / retreat (QueueAudioToPlay flag 0), no unit voice.
    case A::Guard: if (world.orderGuardSelected(side)) mentatSpeech("GUARDING", false); break;
    case A::Retreat: if (world.orderRetreatSelected(side)) mentatSpeech("RETREAT", false); break;
    case A::Options: setPaused(true); break;
    case A::RadarCentre:
        cam_.x = a.x - viewW_ / (2 * cam_.zoom);
        cam_.y = a.y - viewH_ / (2 * cam_.zoom);
        minimapDrag_ = true;
        break;
    case A::RadarMove: minimapOrder(a.x * 32.0f + 16, a.y * 32.0f + 16, false); break;  // GenerateUnitMoveOrder (max 64)
    case A::Deselect: deselectAll(); break;
    case A::StarportPick: world.orderStarportPick(side, a.type); break;
    case A::StarportUnpick: world.orderStarportUnpick(side, a.type); break;
    case A::StarportPurchase: world.orderStarportPurchase(side); break;
    case A::StarportCancel: world.orderStarportCancel(side); break;
    case A::None: break;
    }
}

// Left click on the battlefield in a click mode (0x4433a0 modes 2..5).
void Session::classicMapClick(float mx, float my) {
    game::World& world = *world_;
    const int side = playerSide_;
    float fx = 0, fy = 0;
    screenToWorld(mx, my, fx, fy);
    const int wx = int(fx), wy = int(fy);
    const int tx = wx >> 5, ty = wy >> 5;
    if (!world.inBounds(tx, ty)) return;
    if (cursorMode_ == 4 || cursorMode_ == 5) {
        world.orderSpecialWeapon(side, weaponBehaviour_, tx, ty);
        cursorMode_ = 0;
        return;
    }
    // (not original: a site is cancelled. Not by the sell order, which would sell it if it is finished meanwhile.)
    if (cursorMode_ == 3 && cancelSiteAt(mx, my)) return;
    int bs = -1, bi = -1;
    if (world.buildingAt(tx, ty, bs, bi)) {  // (a building on the tile: only it counts, as in 0x4433a0)
        if (bs != side) return;
        if (cursorMode_ == 2) world.orderRepairBuilding(side, bi);
        else world.orderSellBuilding(side, bi);
        return;
    }
    if (cursorMode_ == 2) {  // own damaged vehicle with a repair pad: GenerateRepairSingleUnitOrder (nearest pad / carryall)
        const int type = world.orderRepairModeUnit(side, wx, wy);
        if (type >= 0) {
            unitVoice(type, true);
            return;
        }
    }
    // A Modern left click on empty terrain puts the tool down. Retain the
    // mode on a unit, including a full-health vehicle or one without a pad.
    if (!originalControls() && !world.unitAt(wx, wy, bs, bi)) cursorMode_ = 0;
}

void Session::repairGroup(game::RepairGroup group, const SDL_FRect* box) {
    auto& w = *world_;
    const int side = playerSide_;
    std::vector<int> skip;
    if (net_ && net_->session) skip = net_->session->pendingRepairs(side, group);
    if (box) {
        const auto& s = w.sides()[side];
        for (int i = s.firstBuilding; i >= 0; i = s.nextObject(i)) {
            const auto& b = s.buildings[i];
            const auto& t = w.buildingTemplate(b);
            const float x = b.tileX * 32.f + t.artWidth * 0.5f, y = b.tileY * 32.f + t.artHeight * 0.5f;
            // Test the footprint centre in screen space, including camera rotation.
            SDL_FPoint p{(x - cam_.x) * cam_.zoom, (y - cam_.y) * cam_.zoom};
            if ((view3d() && !view3d()->worldToScreen(x, y, 0, p.x, p.y)) || !SDL_PointInRectFloat(&p, box))
                skip.push_back(i);
        }
    }
    const int n = w.orderRepairs(side, group, skip);
    const auto text = n ? render::trf("Repair orders sent: %d", n) : render::tr("No new repairs");
    if (messageLog_.empty() || messageLog_.back().text != text)
        messageLog_.push_back({text, w.gameTicks() + 55});
}

void Session::commandAction(const render::CommandAction& ca) {
    using C = render::CommandAction;
    auto& world = *world_;
    const int side = playerSide_;
    switch (ca.kind) {
    case C::Options: setPaused(true); return;
    case C::RepairMode: cursorMode_ = cursorMode_ == 2 ? 0 : 2; placingType_ = -1; break;
    case C::RepairBuildings: repairGroup(game::RepairGroup::Buildings); break;
    case C::RepairVehicles: repairGroup(game::RepairGroup::Vehicles); break;
    case C::SellMode: cursorMode_ = cursorMode_ == 3 ? 0 : 3; placingType_ = -1; break;
    // 0x4433a0: the mentat confirms guard / retreat (QueueAudioToPlay flag 0), no unit voice.
    case C::Guard: if (world.orderGuardSelected(side)) mentatSpeech("GUARDING", false); break;
    case C::Retreat: if (world.orderRetreatSelected(side)) mentatSpeech("RETREAT", false); break;
    case C::Upgrade: sidebar_->showUpgrades(true); break;
    case C::Starport: sidebar_->showStarport(true); break;
    case C::GiveUnits: if (ca.recipient == transferTarget(false)) giveSelectedTo(ca.recipient); break;
    case C::SendCredits: if (ca.recipient == transferTarget(true)) sendCreditsTo(ca.recipient, ca.amount); break;
    case C::None: return;
    }
    producers_.open = {};
    if (fieldOrders() && ca.kind != C::Upgrade && ca.kind != C::Starport) sidebar_->closeDrawer();
}

void Session::handleEvent(const SDL_Event& ev) {
    // Only a press that reaches the map with nothing selected may cancel a site on its release, never an earlier one.
    if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_RIGHT) rightPressIdle_ = false;
    if (allyOrdersOpen() && handleAllyEvent(ev)) return;
    if (hudEditor_.active && ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) hudEditor_.dragging = 0;
    if (hudEditor_.active && ev.type == SDL_EVENT_KEY_DOWN) return;
    if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) cancelRadarDrag();
    if (keyCaptureActive() && (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP)) return;  // the key is the page's
    if (net_ && !cfg_.split && handleChatEvent(ev)) {
        ping_ = {};
        return;  // network chat (Enter)
    }
    if (replay_ && handleReplayEvent(ev)) return;  // the replay viewer's keys (session_replay.cpp)
    // Network game: Tab (held) shows the players with their ping, the input delay and the pauses left.
    if (net_ && !cfg_.split && (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) && ev.key.key == SDLK_TAB && result_ == SessionResult::None) {
        netBoard_ = ev.type == SDL_EVENT_KEY_DOWN;
        return;
    }
    // Ctrl+Shift+C: the cheats page (also while paused; again closes it). Off with Settings::cheats.
    if (ruleCheats() && ev.type == SDL_EVENT_KEY_DOWN && ev.key.scancode == SDL_SCANCODE_C && !ev.key.repeat && (ev.key.mod & SDL_KMOD_CTRL) &&
        (ev.key.mod & SDL_KMOD_SHIFT) && result_ == SessionResult::None) {
        if (cheatsOpen_) {
            cheatsOpen_ = false;
            if (!cheatsFromPause_) setPaused(false);
        } else if (myEndState() == game::GameEnd::None) {
            openCheats(paused_);
        }
        return;
    }
    // Tab: the classic view (Enhanced / 3D; Settings::classicView Hold / Toggle). Also while paused
    // (the pause menu shows the battlefield behind it). The original binds no action to Tab; its
    // Space opens the in-game menu like Esc (Game__MainLoopFrame 0x448550, KeyIsDown1[VK_SPACE]).
    if ((ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) && actionKey(KeyAction::ClassicView, ev.key.scancode, keyContext()) &&
        result_ == SessionResult::None && (classicPeekAvailable() || peekHeld_) && !keyCaptureActive()) {
        if (ev.type == SDL_EVENT_KEY_UP) classicPeekPress(false);
        else if (!ev.key.repeat) classicPeekPress(true);
        if (!paused_) return;  // paused: the menu's Ui moves its focus with Tab too
    }
    if (net_ && handleNetClick(ev)) return;  // the network overlay's buttons (drop player, resume)
    if ((net_ || (world_ && world_->skirmish && world_->modernAi())) && handlePingEvent(ev)) return;
    if (paused_ || result_ != SessionResult::None) return;  // the pause menu handles input via Ui
    // Network pause (Phase C): Space / Pause asks every peer to pause after the same tick, or resumes.
    if (net_ && !cfg_.split && ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat && actionKey(KeyAction::TacticalPause, ev.key.scancode, keyContext()) &&
        !(ev.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_ALT))) {
        netTogglePause();
        return;
    }
    if (netPausedHard() && !(ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) &&
        (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP || ev.type == SDL_EVENT_KEY_DOWN))
        return;  // paused without the tactical-pause rule: no orders (Esc still opens the menu)
    syncGraphics();
    layout();
    // Tactical pause (not original; Settings::tacticalPause): Space or the Pause key, both mouse
    // schemes. Space is otherwise unbound here (the original's Space opened its in-game menu, which
    // P / Esc do); with the setting off it stays unbound, as before.
    if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat && actionKey(KeyAction::TacticalPause, ev.key.scancode, keyContext()) &&
        !(ev.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_ALT)) && (tacticalPaused_ || tacticalPauseAvailable())) {
        toggleTacticalPause();
        return;
    }
    SDL_Event e = ev;
    if (classicUi()) toGameEvent(e);
    if (classicUi() && handleClassicEvent(e)) return;
    game::World& world = *world_;
    const int side = playerSide_;
    const bool ended = myEndState() != game::GameEnd::None;
    if (!ended && !classicUi() && handleRadarEvent(e)) return;
    const auto plainDeploy = [&] {
        return !ended && !cursorMode_ && placingType_ < 0 && !attackMoveActive() &&
               !(SDL_GetModState() & (SDL_KMOD_SHIFT | SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI));
    };
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
        if (e.key.key == SDLK_ESCAPE && attackMoveArmed_) {  // Esc first drops a pending attack-move
            attackMoveArmed_ = false;
            break;
        }
        if (actionKey(KeyAction::NextViewSide, e.key.scancode, keyContext()) && !e.key.repeat && mpGame() && !net_) {  // hot-seat: next human side
            cycleViewSide();
            break;
        }
        // Attack-move (not original): A toggles the armed mode in both schemes (A, click, or A again to
        // cancel; the original has no A hotkey); holding A while clicking works too (attackMoveHeld).
        if (actionKey(KeyAction::AttackMove, e.key.scancode, keyContext()) && !e.key.repeat && ruleAttackMove() &&
            !(e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_ALT))) {
            if (attackMoveArmed_) attackMoveArmed_ = false;
            else if (anyUnitSelected() && placingType_ < 0 && cursorMode_ == 0) attackMoveArmed_ = true;
        }
        if (e.key.key == SDLK_ESCAPE) {
            if (cheatMenu_ && cheatMenu_->placing()) cheatMenu_->cancelPlacing();
            else if (placingType_ >= 0) placingType_ = -1;
            else if (fieldOrders() && (cursorMode_ == 4 || cursorMode_ == 5)) cursorMode_ = 0;
            else if (fieldOrders() && producers_.open.id >= 0) {
                producers_.open = {};
                productionMenu_.hide();
            }
            else if (fieldOrders() && sidebar_->drawerOpen()) sidebar_->closeDrawer();
            else if (!ended) setPaused(true);
            break;
        }
        // (M debug markers / F shroud view are cheats now: the Cheats page's Toggles - owner 2026-11-15.)
        // The table's keys (keybindings.cpp); not while the cheats page is up.
        if (!cheatsOpen_) {
            const KeyAction ka = resolveKey(e.key.scancode, SDL_GetModState(), keyContext());
            // (resolveKey leaves out the held camera keys and the group keys; attack-move is handled above)
            if (ka != KeyAction::None && ka != KeyAction::AttackMove && (!e.key.repeat || ka == KeyAction::Stop) && doHotkey(ka))
                break;
        }
        {
            auto& me = world.sides()[side];
            // Control group keys (keybindings.cpp; default the digit row): the physical key, so Shift+1 ('!' on many
            // layouts) and layouts whose digit row types other characters (AZERTY) work alike.
            const SDL_Keymod gmod = SDL_GetModState();
            int grpKey = groupForKey(e.key.scancode, keyContext());
            if (grpKey == 0) grpKey = -1;
            if (grpKey > 0) {
                // Control groups (UI-side): Ctrl+N assigns, N selects; 0 is group 10. Not original: with Modern controls
                // Shift+N adds group N to the selection (GitHub #21, C&C style; Options -> Controls).
                const int grp = grpKey;
                const bool assign = (gmod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
                const bool add = !assign && (gmod & SDL_KMOD_SHIFT) && !originalControls() && settings_.shiftAddsGroup;
                controlGroup(grp, assign, add);
                // Smooth camera (not original): the same group key twice within 0.4 s centres the
                // view on the group (a glide when near).
                const Uint64 nowNs = SDL_GetTicksNS();
                if (!assign && !e.key.repeat && smoothCam() && grp == lastGroupKey_ && nowNs - lastGroupKeyNs_ < 400000000ull) {
                    double sx = 0, sy = 0;
                    int n = 0;
                    for (int i = me.firstUnit; i != -1; i = me.nextObject(i))
                        if (me.units[i].alive && me.units[i].selected) {
                            sx += game::fixToPixel(me.units[i].posX);
                            sy += game::fixToPixel(me.units[i].posY);
                            ++n;
                        }
                    if (n > 0) glideViewOn(float(sx / n), float(sy / n));
                    lastGroupKey_ = -1;
                } else if (!e.key.repeat) {
                    lastGroupKey_ = assign ? -1 : grp;
                    lastGroupKeyNs_ = nowNs;
                }
            }
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (view3d() && e.button.button == SDL_BUTTON_MIDDLE && inMapColumn(e.button.x, e.button.y)) { middleDrag_ = true; break; }
        if (ended) break;  // the end prompt takes clicks
        // World beyond the map: a click on the land out there shows a red cross (the click itself goes on as ever).
        if (fieldHintHit(e.button.x, e.button.y)) {  // a click on the Field orders hint closes it (and only that)
            fieldHint_ = FieldHint::Done;
            break;
        }
        if (!overUi(e.button.x, e.button.y)) markOutside(e.button.x, e.button.y, true);
        if (!classicUi()) {
            const float x = e.button.x, y = e.button.y;
            const int button = e.button.button;
            // Every right press clears the repair / sell click mode (0x4433a0).
            if (button == SDL_BUTTON_RIGHT && (cursorMode_ == 2 || cursorMode_ == 3)) {
                cursorMode_ = 0;
                rightMoved_ = true;  // absorb the release too, without issuing a move
                if (repairDrag_) leftDown_ = repairDrag_ = false;
                break;
            }
            hudActiveNs_ = SDL_GetTicksNS();
            const auto input = buildInput(e.button.which);
            if (phone_ && phoneMouseDown(x, y, button, input)) break;
            if (!phone_) {
                const auto action = command_->mouseDown(x, y, button, world, side);
                if (command_->waitingForRelease()) break;
                if (action.kind != render::CommandAction::None) {
                    commandAction(action);
                    break;
                }
            }
            // The minimap (Enhanced / 3D; radar active). Original controls = the original radar: left
            // with units selected moves them there, else centres the view (drag keeps centring); right
            // deselects. Modern controls: left = camera (drag), right = order there (minimapOrder).
            // Minimap without radar (Navigate, radar off): left = camera only; no radar orders.
            if (float mwx = 0, mwy = 0; minimapPoint(x, y, mwx, mwy)) {
                if (button == SDL_BUTTON_LEFT) {
                    // (Attack-move confirm: Right click - the right click below gives it, the armed mode stays while the
                    // left click moves the camera.)
                    if (radarOn() && (originalControls() || (attackMoveActive() && !attackMoveOnRight())) && anyUnitSelected()) {
                        minimapOrder(mwx, mwy, false);
                    } else {
                        glideViewOn(mwx, mwy);
                        minimapDrag_ = true;
                    }
                } else if (button == SDL_BUTTON_RIGHT) {
                    if (originalControls()) deselectAll();
                    else if (radarOn()) minimapOrder(mwx, mwy, true);
                }
                break;
            }
            if (fieldOrders() && producers_.contains(x, y)) {
                if (placingType_ >= 0 || cursorMode_ != 0 || phone_ || settings_.tvControls()) break;
                if (button != SDL_BUTTON_LEFT && button != SDL_BUTTON_RIGHT) break;
                if (const auto* tile = producers_.hit(x, y)) {
                    const int repeat = producers_.activate(world, side, *tile, button == SDL_BUTTON_RIGHT);
                    if (repeat >= 0) unitIconClick(repeat, false, world.factoryQueues() ? tile->site.id : game::kNoIndex);
                    if (repeat < 0 || producers_.open.id < 0) productionMenu_.hide();
                } else {
                    producers_.turn(producers_.arrow(x, y));
                    productionMenu_.hide();
                }
                break;
            }
            if (productionMenu_.contains(x, y) && !phone_ && placingType_ < 0 && cursorMode_ == 0) {
                const auto* pin = fieldOrders() && producers_.open.id >= 0 ? &producers_.open : nullptr;
                const auto choice = productionMenu_.click(x, y, button, *sidebar_, world, side, pin);
                if (choice.select >= 0) {
                    deselectAll();
                    world.sides()[side].buildings[choice.select].selected = true;
                    productionMenu_.hide();
                }
                if (choice.primary >= 0 && world.orderSetPrimary(side, choice.primary)) mentatSpeech("PRIMARY", false);
                sidebarAction(choice.action, pin && world.factoryQueues() ? pin->id : game::kNoIndex, input);
                break;
            }
            if (producers_.open.id >= 0) {
                producers_.open = {};
                productionMenu_.hide();
            }
            if (sidebarLive(x, y)) {
                const auto act = sidebar_->click(x, y, button, world, side);
                if (phone_) phoneSidebarAction(act.kind);
                sidebarAction(act, game::kNoIndex, input);
                break;
            }
            if (overUi(x, y)) break;  // the panels' frames take the click
            if (fieldOrders()) sidebar_->closeDrawer();
            if ((cursorMode_ == 2 || cursorMode_ == 3) && !repairBoxEnabled() && button == SDL_BUTTON_LEFT && placingType_ < 0) {
                classicMapClick(x, y);  // repair / sell a building
                break;
            }
        }
        if ((cursorMode_ == 4 || cursorMode_ == 5) && e.button.x < mapInputWidth()) {  // air strike / Death Hand target
            if (e.button.button == SDL_BUTTON_LEFT) classicMapClick(e.button.x, e.button.y);
            else cursorMode_ = 0;
            break;
        }
        if (cheatMenu_ && cheatMenu_->placing() && e.button.x < mapInputWidth()) {  // cheat spawn placement
            if (e.button.button == SDL_BUTTON_LEFT && beyondMap(e.button.x, e.button.y)) {
                mentatSpeech("CANTBUILD", true);
            } else if (e.button.button == SDL_BUTTON_LEFT) {
                const bool keep = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
                float cwx = 0, cwy = 0;
                screenToWorld(e.button.x, e.button.y, cwx, cwy, false);
                if (!cheatMenu_->click(world, cwx, cwy, keep))
                    mentatSpeech("CANTBUILD", true);
            } else if (e.button.button == SDL_BUTTON_RIGHT) {
                cheatMenu_->cancelPlacing();
            }
            break;
        }
        if (placingType_ >= 0 && e.button.x < mapInputWidth()) {
            if (e.button.button == SDL_BUTTON_LEFT && beyondMap(e.button.x, e.button.y)) {
                mentatSpeech("CANTBUILD", true);
            } else if (e.button.button == SDL_BUTTON_LEFT && world.onSite()) {
                pressSite(e.button.x, e.button.y);
            } else if (e.button.button == SDL_BUTTON_LEFT) {
                const auto [px, py] = placementTile(e.button.x, e.button.y);
                if (world.canPlaceBuilding(side, placingType_, px, py) && world.orderPlaceBuilding(side, placingType_, px, py))
                    placingType_ = -1;
                else
                    mentatSpeech("CANTBUILD", true);  // 0x4433a0 placement mode
            } else if (e.button.button == SDL_BUTTON_RIGHT) {
                placingType_ = -1;
                wallDrag_ = false;
            }
            break;
        }
        if (e.button.button == SDL_BUTTON_RIGHT) {
            dragging_ = true;
            rightMoved_ = false;
            camSmooth_.dragBegin();  // (also stops a glide / coasting view: the hand holds the map)
            camSmooth_.cancelGlide();
            rightPressX_ = e.button.x;
            rightPressY_ = e.button.y;
            rightPressIdle_ = nothingSelected();
            // Original controls: a right click on the battlefield deselects (HandleBattlefieldClick 0x4433a0).
            // "Right-drag keeps selection" ON: on the RELEASE, and only when the pointer did not move past the
            // drag threshold (a right-drag pan keeps the selection; issue #7), see MOUSE_BUTTON_UP. OFF: on the
            // press (owner 2026-11-14), the pan still works while the button is held.
            if (originalControls() && !settings_.rightDragKeepsSelection && e.button.x < mapInputWidth() && !ended) deselectAll();
        }
        if (e.button.button == SDL_BUTTON_LEFT) {
            if (!classicUi() && centreFromMinimap(e.button.x, e.button.y)) minimapDrag_ = true;
            else if (e.button.x < mapInputWidth()) {
                leftDown_ = true;
                repairDrag_ = repairBoxEnabled();
                leftX_ = e.button.x;
                leftY_ = e.button.y;
                screenToWorld(leftX_, leftY_, leftWX_, leftWY_, false);  // the box's anchor on the ground
                // The Deploy cursor refers to the MCV under the press. The
                // vehicle or pointer can cross a cell edge before release.
                mcvPress_ = {};
                if (plainDeploy()) {
                    float wx = 0, wy = 0;
                    screenToWorld(leftX_, leftY_, wx, wy);
                    int owner = -1, index = -1;
                    if (const auto* u = world.unitAt(int(wx), int(wy), owner, index);
                        u && owner == side && u->selected && !(u->flags & game::unit_flags::kExcluded) &&
                        world.unitTemplate(*u).specialBehavior == game::behaviour::kMcv)
                        mcvPress_ = {side, index, u->bornTick, leftX_, leftY_};
                }
            }
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.button == SDL_BUTTON_MIDDLE) middleDrag_ = false;
        if (wallDrag_ && e.button.button == SDL_BUTTON_LEFT) {
            if (ended) wallDrag_ = false;
            else releaseSite(e.button.x, e.button.y);
            break;
        }
        if (!classicUi()) {
            const auto action = command_->mouseUp(e.button.x, e.button.y);
            if (!ended && !phone_ && e.button.button == SDL_BUTTON_LEFT && action.kind != render::CommandAction::None)
                commandAction(action);
            sidebar_->mouseUp();
        }
        if (e.button.button == SDL_BUTTON_RIGHT) {
            // Smooth camera: a drag pan let go while moving keeps some of its speed (a flick).
            if (dragging_ && rightMoved_ && smoothCam() && !pushDragScroll())
                camSmooth_.dragRelease(double(SDL_GetTicksNS()) / 1e9, 6000.0f / cam_.zoom);
            dragging_ = false;
            if (!rightMoved_ && inMapColumn(e.button.x, e.button.y) && !ended && !beyondMap(e.button.x, e.button.y)) {
                if (rightPressIdle_ && cancelSiteAt(e.button.x, e.button.y)) {
                    // "Construction: On site" (not original): the site is cancelled
                } else if (originalControls()) {
                    // Original: a plain right click (no drag-scroll) deselects (already done on the press if the
                    // "Right-drag keeps selection" setting is off)
                    if (settings_.rightDragKeepsSelection) deselectAll();
                } else {
                    // Modern: smart order for the selected units (or a selected own turret):
                    // attack the enemy unit/building under the cursor, else move there. Ctrl =
                    // force attack (any unit/building, else the tile), Alt = force move (crushers
                    // drive over enemy infantry). Own/allied objects: move onto them. A selected
                    // own factory (no units): set its rally point (platform/rally_ui.hpp).
                    float wx = 0, wy = 0;
                    screenToWorld(e.button.x, e.button.y, wx, wy);
                    const SDL_Keymod mod = SDL_GetModState();
                    // Attack-move confirm: Right click (the default; Slon, Discord 2026-12-18): A then right click, or A +
                    // right click, gives the attack-move. Left click: only A held + right click; a right click drops "A then click".
                    const bool attackMove = attackMoveOnRight() ? attackMoveActive()
                                                                : ruleAttackMove() && attackMoveHeld() && cursorMode_ == 0;
                    attackMoveArmed_ = false;
                    // Shift: the orders go to the end of the units' lists (not original; game/order_queue.cpp).
                    const std::size_t queueFrom = queueOrdersFrom();
                    const bool queue = shiftQueueHeld();
                    if (attackMove && attackMoveClick(wx, wy)) {
                        // A (then) + right click: attack-move (not original)
                    } else if (settings_.rallyPoints && rallyClick(world, side, int(wx), int(wy))) {
                        uiSound("BUTTON");
                    } else {
                        // (A hidden enemy base must not answer the click: MrChaser and strategyfun, 2026-12-24.)
                        const int cellX = int(wx) >> 5, cellY = int(wy) >> 5;
                        const bool unseen = (mapRenderer_->showShroud && world.inBounds(cellX, cellY) &&
                                             (world.shroudOf(world.viewSide(), cellX, cellY) & 0xF) == 1) || fogHidesAt(int(wx), int(wy));
                        game::SmartOrder r = world.smartOrder(side, int(wx), int(wy), (mod & SDL_KMOD_CTRL) != 0,
                                                              (mod & SDL_KMOD_ALT) != 0, unseen);
                        logOrder("right click", r, int(wx), int(wy));
                        if (r == game::SmartOrder::Friendly && anyUnitSelected()) {
                            const int tx = int(wx) >> 5, ty = int(wy) >> 5;
                            for (int i : world.orderGroup(side)) world.orderMove(side, i, tx, ty);
                            r = game::SmartOrder::Move;
                        }
                        int ts = -1, ti = -1;
                        if (r == game::SmartOrder::Move) orderFeedback(Feedback::Move, wx, wy);
                        else if (r == game::SmartOrder::AttackTile) orderFeedback(Feedback::AttackGround, wx, wy);
                        else if ((r == game::SmartOrder::AttackUnit || r == game::SmartOrder::TurretAttackUnit) &&
                                 world.unitAt(int(wx), int(wy), ts, ti))
                            orderFeedback(Feedback::AttackUnit, wx, wy, ts, ti);
                        else if ((r == game::SmartOrder::AttackBuilding || r == game::SmartOrder::TurretAttackBuilding) &&
                                 world.buildingAt(int(wx) >> 5, int(wy) >> 5, ts, ti))
                            orderFeedback(Feedback::AttackBuilding, wx, wy, ts, ti);
                        if (r == game::SmartOrder::Move || r == game::SmartOrder::AttackUnit ||
                            r == game::SmartOrder::AttackBuilding || r == game::SmartOrder::AttackTile ||
                            r == game::SmartOrder::Enter)
                            unitResponse(true);
                    }
                    queueOrdersEnd(queueFrom, queue);
                }
            }
        }
        if (e.button.button == SDL_BUTTON_LEFT) {
            minimapDrag_ = false;
            const bool plainClick = !selectionBox(leftX_, leftY_, e.button.x, e.button.y);
            if (leftDown_ && repairDrag_) {
                refreshBoxAnchor();
                leftDown_ = repairDrag_ = false;
                if (ended || cursorMode_ != 2 || placingType_ >= 0) break;
                const float x = e.button.x, y = e.button.y;
                const SDL_FRect box{std::min(leftX_, x), std::min(leftY_, y), std::abs(x - leftX_), std::abs(y - leftY_)};
                if (selectionBox(leftX_, leftY_, x, y)) repairGroup(game::RepairGroup::Buildings, &box);
                else if (inMapColumn(x, y) && !overUi(x, y) && !beyondMap(x, y)) classicMapClick(x, y);
                break;
            }
            if (leftDown_ && !(plainClick && beyondMap(e.button.x, e.button.y))) {  // (a click beyond the map does nothing)
                // "Transfers to allies": Alt + drag from an own selected unit onto an ally's unit or building gives the selection.
                if (!plainClick && (SDL_GetModState() & SDL_KMOD_ALT) && coopDropGive(leftX_, leftY_, e.button.x, e.button.y)) {
                    leftDown_ = false;
                    break;
                }
                // Attack-move confirm: Right click (Modern controls; Slon, Discord 2026-12-18): a plain left click while the
                // attack-move is armed (A, then a click) cancels the mode, as for every other Modern order. Nothing else.
                if (plainClick && attackMoveArmed_ && attackMoveOnRight()) {
                    attackMoveArmed_ = false;
                    leftDown_ = false;
                    break;
                }
                // A quick select then deploy may arrive as a double-click.
                // Honour a plain click on that selected MCV before type
                // selection. Never apply this shortcut to a self-destruct.
                if (mcvPress_.side == side && plainDeploy() && inMapColumn(e.button.x, e.button.y) &&
                    std::abs(e.button.x - mcvPress_.x) < 4 && std::abs(e.button.y - mcvPress_.y) < 4) {
                    bool releasedOnMcv = true;
                    // (1998: the cell at release decides. Not with Unit movement: Modern, where the body of a driving
                    // MCV deploys it as well: originalLeftClick.)
                    if (originalControls() && appliedGraphics_ == Settings::Graphics::Original && !world.modernMovement()) {
                        float wx = 0, wy = 0;
                        screenToWorld(e.button.x, e.button.y, wx, wy);
                        int owner = -1, index = -1;
                        releasedOnMcv = world.unitAt(int(wx), int(wy), owner, index) && owner == side && index == mcvPress_.index;
                    }
                    if (const auto* u = world.unit(side, mcvPress_.index);
                        releasedOnMcv && u && u->bornTick == mcvPress_.born && u->alive && u->selected && u->state != game::UnitState::Dead &&
                        !(u->flags & game::unit_flags::kExcluded) && world.unitTemplate(*u).specialBehavior == game::behaviour::kMcv) {
                        world.orderDeploy(side, mcvPress_.index);
                        leftDown_ = false;
                        break;
                    }
                }
                // The same release that deploys on a single click must beat type
                // selection on a Modern double-click, including a one-axis slip.
                // Keep this priority exclusive to MCVs, never self-destruct.
                if (!originalControls() && plainClick && ev.button.clicks == 2 && plainDeploy() &&
                    inMapColumn(e.button.x, e.button.y)) {
                    float wx = 0, wy = 0;
                    screenToWorld(e.button.x, e.button.y, wx, wy);
                    const int index = selectedDeployerAt(world, side, int(wx), int(wy));
                    if (index >= 0 && world.unitTemplate(world.sides()[side].units[index]).specialBehavior == game::behaviour::kMcv) {
                        world.orderDeploy(side, index);
                        leftDown_ = false;
                        break;
                    }
                }
                // Modern controls (not original; PR #42 by morfidon): double-click an own unit = every own unit of its type
                // on screen; Shift + double-click = every one on the map, added to the selection (Ctrl / Alt / Cmd: the
                // click's own meaning). Original mouse controls too with "Double-click selects type" (Slovnoslon,
                // YouTube; Settings::doubleClickOriginal, off by default): the first click already selected the unit.
                const SDL_Keymod dblMods = SDL_GetModState();
                const bool dblOriginal = originalControls() && settings_.doubleClickOriginal && !touchInput_ && !gamepadInput_;
                if ((!originalControls() || dblOriginal) && plainClick && ev.button.clicks == 2 && !attackMoveActive() &&
                    !(dblMods & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
                    // Original controls: a double-click that is not on an own unit keeps its original meaning (a second
                    // move / attack order for the selection), so the selection is restored when nothing was type-selected.
                    std::vector<std::uint8_t> keep;
                    if (dblOriginal)
                        for (const auto& sd : world.sides()) {
                            for (const auto& u : sd.units) keep.push_back(u.selected);
                            for (const auto& b : sd.buildings) keep.push_back(b.selected);
                        }
                    if (selectVisibleUnitsOfTypeAt(ev.button.x, ev.button.y, (dblMods & SDL_KMOD_SHIFT) != 0)) {
                        leftDown_ = false;
                        break;
                    }
                    if (dblOriginal) {
                        std::size_t k = 0;
                        for (auto& sd : world.sides()) {
                            for (auto& u : sd.units) u.selected = keep[k++] != 0;
                            for (auto& b : sd.buildings) b.selected = keep[k++] != 0;
                        }
                    }
                }
                refreshBoxAnchor();
                const bool shift = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
                if (originalControls()) {
                    // A box needs >= 4 px in both directions (0x4433a0), else it is a click.
                    const bool box = selectionBox(leftX_, leftY_, e.button.x, e.button.y);
                    // Alt (or the touch bar's / gamepad ring's armed Rally point): factory rally point (not original)
                    const bool alt = (SDL_GetModState() & SDL_KMOD_ALT) != 0 || rallyArmed_;
                    if (!box) rallyArmed_ = false;  // one point per arming
                    float rwx = 0, rwy = 0;
                    if (!box && alt) screenToWorld(e.button.x, e.button.y, rwx, rwy, false);
                    float awx = 0, awy = 0;
                    const bool attackMove = !box && attackMoveActive();  // A + left click (not original)
                    if (attackMove) screenToWorld(e.button.x, e.button.y, awx, awy);
                    if (!box && alt && settings_.rallyPoints && rallyClick(world, side, int(rwx), int(rwy)))
                        uiSound("BUTTON");
                    else if (attackMove && attackMoveClick(awx, awy)) {
                    } else if (!box) originalLeftClick(e.button.x, e.button.y);
                    // "Box select harvesters: No" (not original) applies to this box too, mouse included (zutmkr, GitHub
                    // #92: with Original controls the option did nothing). The default "Yes" keeps the 1998 box exactly.
                    else if (originalBoxSelect(leftX_, leftY_, e.button.x, e.button.y, shift, !settings_.boxSelectHarvesters))
                        unitResponse(false);
                } else {
                    // A then left click / A + left click: attack-move (not original); a drag still selects. Attack-move
                    // confirm: Right click - the right click gives it and a left click only cancels the armed mode (above).
                    const bool box = selectionBox(leftX_, leftY_, e.button.x, e.button.y);
                    float awx = 0, awy = 0;
                    const bool attackMove = !box && !attackMoveOnRight() && attackMoveActive();
                    if (attackMove) screenToWorld(e.button.x, e.button.y, awx, awy);
                    attackMoveArmed_ = false;
                    float pwx = 0, pwy = 0;
                    // Not original (Modern's click used to only re-select it; issue #4): a click on an already selected
                    // deployer (MCV, Devastator, thumper, saboteur) deploys it, as the original's second click does.
                    bool deployClick = false;
                    if (!box && !shift && !attackMove && !(SDL_GetModState() & SDL_KMOD_CTRL)) {
                        float dwx = 0, dwy = 0;
                        screenToWorld(e.button.x, e.button.y, dwx, dwy);
                        const int di = selectedDeployerAt(world, side, int(dwx), int(dwy));
                        if (di >= 0) {
                            world.orderDeploy(side, di);
                            deployClick = true;
                        }
                    }
                    const bool primaryClick = !deployClick && !box && !shift && !attackMove && !anyUnitSelected();
                    if (primaryClick) screenToWorld(e.button.x, e.button.y, pwx, pwy);
                    // Not original (Modern's click used to re-select the building): a click on an already selected own
                    // production building makes it primary, as the original's click does (0x4433a0).
                    if (deployClick) {
                    } else if (primaryClick && world_->orderPrimaryClick(side, int(pwx) >> 5, int(pwy) >> 5)) {
                        mentatSpeech("PRIMARY", false);
                    } else if (attackMove) {  // (Shift: queued, game/order_queue.cpp)
                        const std::size_t queueFrom = queueOrdersFrom();
                        const bool done = attackMoveClick(awx, awy);
                        queueOrdersEnd(queueFrom, shift && shiftQueueHeld());
                        if (!done) {
                            selectInRect(leftX_, leftY_, e.button.x, e.button.y, shift);
                            unitResponse(false);
                        }
                    } else {
                        selectInRect(leftX_, leftY_, e.button.x, e.button.y, shift);
                        unitResponse(false);
                    }
                }
            }
            leftDown_ = false;
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        mouseX_ = e.motion.x;
        mouseY_ = e.motion.y;
        if (!dragging_ && !minimapDrag_ && !middleDrag_ && !ended && !overUi(e.motion.x, e.motion.y))
            markOutside(e.motion.x, e.motion.y, false);  // the pointer over the land beyond the map
        if (minimapDrag_ && !classicUi()) centreFromMinimap(e.motion.x, e.motion.y);
        if (dragging_) {
            // A right click that wobbles a few px is still a click (deselect / order), not a pan: only a
            // move of more than ~6 points from the press turns it into a drag (owner 2026-11-14: right click
            // often failed to deselect during fast play). Event coordinates are output pixels.
            const float tol = 6.0f * std::max(1.0f, pixelsPerPoint(r_));
            if (!noDragScroll() && (std::abs(e.motion.x - rightPressX_) > tol || std::abs(e.motion.y - rightPressY_) > tol))
                rightMoved_ = true;
            // Drag scrolling: Grab (the map follows the pointer); Push scrolls in Session::update (pushDragScroll); Off: never.
            if (!pushDragScroll() && !noDragScroll()) {
                panView(-e.motion.xrel / cam_.zoom, -e.motion.yrel / cam_.zoom);
                if (rightMoved_) camSmooth_.dragSample(-e.motion.xrel / cam_.zoom, -e.motion.yrel / cam_.zoom, double(SDL_GetTicksNS()) / 1e9);
            }
        }
        if (middleDrag_ && view3d()) {  // 3D: middle drag turns (x) and tilts (y) the camera
            camYaw_ += e.motion.xrel * 0.006f;
            camTilt_ = clampManualTilt(camTilt_ - e.motion.yrel * 0.005f);
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL: {
        // eventToFrame already converted this position, including in stereo.
        // A later cursor position may be over the other column or the map.
        const float mx = e.wheel.mouse_x, my = e.wheel.mouse_y;
        if (fieldOrders() && producers_.contains(mx, my)) {
            if (producers_.pages > 1 && e.wheel.y != 0) {
                producers_.turn(e.wheel.y < 0 ? 1 : -1);
                productionMenu_.hide();
            }
            break;
        }
        if (productionMenu_.scroll(mx, my, e.wheel.y)) break;
        if (sidebarLive(mx, my)) { sidebar_->scroll(mx, my, e.wheel.y); break; }
        if (overUi(mx, my)) break;
        if (view3d() && (SDL_GetModState() & SDL_KMOD_CTRL)) {  // 3D: Ctrl+wheel tilts
            camTilt_ = clampManualTilt(camTilt_ - e.wheel.y * 0.06f);
            break;
        }
        if (trackpadWheel(e.wheel)) {
            if (dragging_) {  // right button held: vertical scroll zooms (not a click any more)
                rightMoved_ = true;
                const float f = std::exp(std::clamp(e.wheel.y, -10.0f, 10.0f) * 0.06f);
                if (smoothCam() && !view3d()) {
                    camSmooth_.cancelGlide();
                    camSmooth_.zoomBy(f, cam_.zoom, mx, my, minZoom(), render::kMaxZoom2D * ppp_);
                } else {
                    zoomAround(f, mx, my);
                }
            } else {
                camSmooth_.cancelGlide();
                panByScroll(e.wheel);
            }
            break;
        }
        if (smoothCam() && !view3d() && !classicUi()) {
            // Smooth camera: the wanted zoom moves, the shown one glides there around the cursor
            // (applyCameraSmoothing). 3D eases its own camera (render3d::Camera3D).
            camSmooth_.cancelGlide();
            camSmooth_.zoomBy(e.wheel.y > 0 ? 1.1f : 1 / 1.1f, cam_.zoom, mx, my, minZoom(), render::kMaxZoom2D * ppp_);
            break;
        }
        zoomAround(e.wheel.y > 0 ? 1.1f : 1 / 1.1f, mx, my);
        break;
    }
    case SDL_EVENT_PINCH_BEGIN:
    case SDL_EVENT_PINCH_END: scrollClass_.pinch(double(SDL_GetTicksNS()) / 1e9); break;
    case SDL_EVENT_PINCH_UPDATE:
        scrollClass_.pinch(double(SDL_GetTicksNS()) / 1e9);
        if (!classicUi()) pinchZoom(e.pinch.scale);
        break;
    default: break;
    }
}

bool Session::trackpadWheel(const SDL_MouseWheelEvent& w) {
    using D = Settings::ScrollDevice;
    if (settings_.scrollDevice == D::Trackpad) return true;
    if (settings_.scrollDevice == D::Mouse) return false;
    const render::ScrollKind before = scrollClass_.kind();
    const render::ScrollKind now = scrollClass_.wheel(w.x, w.y, double(SDL_GetTicksNS()) / 1e9);
    if (now != before) SDL_LogDebug(SDL_LOG_CATEGORY_INPUT, "scroll device: %s", now == render::ScrollKind::Trackpad ? "trackpad" : "mouse");
    return now == render::ScrollKind::Trackpad;
}

// Pan by a two-finger scroll. SDL already applies the OS scroll direction (natural scrolling) to x / y: y > 0
// is "content moves down", so the view goes up; x > 0 moves the view right. One unit of the precise delta is
// about 10 points of finger travel.
void Session::panByScroll(const SDL_MouseWheelEvent& w) {
    const SDL_FPoint k = windowToFrame(r_);  // (points -> the frame's pixels per axis, as the pointer's motion)
    const float unitX = 10.0f * k.x * (float(settings_.scrollRate) / 20.0f), unitY = 10.0f * k.y * (float(settings_.scrollRate) / 20.0f);
    const float zoom = classicUi() ? 1.0f : cam_.zoom;
    const render::PanStep p = render::trackpadPan(w.x, w.y, settings_.invertTrackpadScroll);  // (GitHub #131)
    panView(p.x * unitX / zoom, p.y * unitY / zoom, true);
}

// A pinch: `scale` is the change since the last update (> 1 zoom in), around the mouse cursor.
void Session::pinchZoom(float scale) {
    if (!(scale > 0.0f)) return;
    const float f = std::clamp(scale, 0.5f, 2.0f);
    float mx = 0, my = 0;
    SDL_GetMouseState(&mx, &my);
    windowPointToFrame(r_, mx, my);
    if (smoothCam() && !view3d()) {
        camSmooth_.cancelGlide();
        camSmooth_.zoomBy(f, cam_.zoom, mx, my, minZoom(), render::kMaxZoom2D * ppp_);
    } else {
        zoomAround(f, mx, my);
    }
}

// Zoom by `factor` keeping the point under (mx, my) (view pixels) in place.
void Session::zoomAround(float factor, float mx, float my) {
    if (view3d()) {
        // Zoom towards the terrain point under the cursor.
        const float oz = cam_.zoom, nz = std::clamp(oz * factor, minZoom(), render::kMaxZoom3D * ppp_);
        float cx = cam_.x + viewW_ / (2 * oz), cy = cam_.y + viewH_ / (2 * oz), px = 0, py = 0;
        if (view3d()->screenToGround(mx, my, px, py)) {
            cx = px + (cx - px) * (oz / nz);
            cy = py + (cy - py) * (oz / nz);
        }
        cam_.zoom = nz;
        cam_.x = cx - viewW_ / (2 * nz);
        cam_.y = cy - viewH_ / (2 * nz);
        return;
    }
    const float wx = cam_.x + mx / cam_.zoom, wy = cam_.y + my / cam_.zoom;
    const float oldVW = viewW_ / cam_.zoom, oldVH = viewH_ / cam_.zoom;
    cam_.zoom = std::clamp(cam_.zoom * factor, minZoom(), render::kMaxZoom2D * ppp_);
    cam_.x = wx - mx / cam_.zoom;
    cam_.y = wy - my / cam_.zoom;
    if (cameraBeyond() && data_) {  // zooming out past the fit: centre the map once (it can be moved off afterwards)
        const float mw = data_->scenario.width * 32.0f, mh = data_->scenario.height * 32.0f;
        const float vw = viewW_ / cam_.zoom, vh = viewH_ / cam_.zoom;
        if (oldVW < mw && vw >= mw) cam_.x = (mw - vw) * 0.5f;
        if (oldVH < mh && vh >= mh) cam_.y = (mh - vh) * 0.5f;
    }
}

// Smooth camera (render/camera_smooth.hpp): one frame of the eased scrolling (want = the held keys'
// / edges' velocity, view-aligned world px per second), the wheel zoom's glide (re-anchored at the
// cursor point every step) and a minimap / group glide. The map-edge clamp in update() follows.
void Session::applyCameraSmoothing(double dt, float wantX, float wantY) {
    const float fdt = float(dt);
    if (wantX != 0 || wantY != 0) camSmooth_.cancelGlide();  // the keys take over
    float dx = 0, dy = 0;
    camSmooth_.scroll(wantX, wantY, fdt, dx, dy);
    if (dx != 0 || dy != 0) panView(dx, dy, true);
    if (camSmooth_.zooming()) {
        if (view3d() || classicUi()) {
            camSmooth_.cancelZoom();
        } else {
            const float z = camSmooth_.zoomStep(cam_.zoom, fdt);
            if (z != cam_.zoom) zoomAround(z / cam_.zoom, camSmooth_.anchorX(), camSmooth_.anchorY());
        }
    }
    if (camSmooth_.gliding()) {
        if (view3d() || classicUi()) camSmooth_.cancelGlide();
        else camSmooth_.glideStep(cam_.x, cam_.y, fdt);
    }
}

// D2K_DEMO_INPUT (recordings, debug): scripted camera input, e.g.
// "0.5:wheel:1:640:400;1.5:keys:right:0.8;3:drag:900:400:500:400:0.25;4.5:minimap:x:y" -
// seconds since the game started : wheel:<notches, + = in>:<x>:<y> (output pixels; the notches
// arrive together) | keys:<left|right|up|down>[+...]:<seconds held> | drag:<x0>:<y0>:<x1>:<y1>:<seconds>
// (a right-button drag at an even speed, released at the end) | minimap:<x>:<y> (a left click
// there). D2K_CAMERA_LOG=<file.csv>: one line per frame (t, dt, camera x / y / zoom, 3D yaw / tilt).
void Session::applyDemoInput(double dt) {
    struct Item { double t; int kind; float a, b, c, d, e; int keys; };
    static const std::vector<Item> items = [] {
        std::vector<Item> v;
        const char* env = std::getenv("D2K_DEMO_INPUT");
        if (!env) return v;
        std::stringstream ss(env);
        std::string it;
        while (std::getline(ss, it, ';')) {
            double t = 0;
            char kind[16] = {}, rest[128] = {};
            if (std::sscanf(it.c_str(), "%lf:%15[^:]:%127s", &t, kind, rest) < 2) continue;
            Item x{t, 0, 0, 0, 0, 0, 0, 0};
            const std::string k = kind;
            if (k == "wheel" && std::sscanf(rest, "%f:%f:%f", &x.a, &x.b, &x.c) == 3) {
                x.kind = 1;
            } else if (k == "keys") {
                char names[64] = {};
                if (std::sscanf(rest, "%63[^:]:%f", names, &x.a) == 2) {
                    const std::string n = names;
                    x.keys = (n.find("left") != std::string::npos ? 1 : 0) | (n.find("right") != std::string::npos ? 2 : 0) |
                             (n.find("up") != std::string::npos ? 4 : 0) | (n.find("down") != std::string::npos ? 8 : 0);
                    x.kind = 2;
                }
            } else if (k == "drag" && std::sscanf(rest, "%f:%f:%f:%f:%f", &x.a, &x.b, &x.c, &x.d, &x.e) == 5) {
                x.kind = 3;
            } else if (k == "minimap" && std::sscanf(rest, "%f:%f", &x.a, &x.b) == 2) {
                x.kind = 4;
            }
            if (x.kind) v.push_back(x);
        }
        SDL_Log("D2K_DEMO_INPUT: %d items", int(v.size()));
        return v;
    }();
    if (!cameraLog_ && cameraLogT_ == 0) {
        if (const char* f = std::getenv("D2K_CAMERA_LOG")) {
            cameraLog_ = std::fopen(f, "w");
            if (cameraLog_) std::fprintf(cameraLog_, "t,dt,x,y,zoom,yaw,tilt\n");
        }
    }
    if (cameraLog_) {
        std::fprintf(cameraLog_, "%.4f,%.4f,%.3f,%.3f,%.4f,%.4f,%.4f\n", cameraLogT_, dt, double(cam_.x), double(cam_.y),
                     double(cam_.zoom / ppp_), double(camYaw_), double(camTilt_));
        std::fflush(cameraLog_);
    }
    cameraLogT_ += dt;
    if (items.empty()) return;
    const double before = demoInputT_, now = demoInputT_ + dt;
    demoInputT_ = now;
    demoKeys_ = 0;
    for (const Item& it : items) {
        SDL_Event ev{};
        if (it.kind == 2 && now > it.t && before < it.t + it.a) demoKeys_ |= std::uint8_t(it.keys);
        if (it.kind == 1 && it.t >= before && it.t < now) {
            float wx = it.b, wy = it.c;
            framePointToWindow(r_, wx, wy);
            SDL_WarpMouseInWindow(SDL_GetRenderWindow(r_), wx, wy);
            const int n = int(std::lround(std::abs(it.a)));
            ev.type = SDL_EVENT_MOUSE_WHEEL;
            ev.wheel.y = it.a > 0 ? 1.0f : -1.0f;
            ev.wheel.mouse_x = it.b;
            ev.wheel.mouse_y = it.c;
            for (int i = 0; i < std::max(1, n); ++i) handleEvent(ev);
        }
        if (it.kind == 3 && now > it.t && before < it.t + it.e) {
            auto at = [&](double t) {
                const float u = float(std::clamp((t - it.t) / it.e, 0.0, 1.0));
                return std::pair<float, float>{it.a + (it.c - it.a) * u, it.b + (it.d - it.b) * u};
            };
            if (before <= it.t) {
                ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
                ev.button.button = SDL_BUTTON_RIGHT;
                ev.button.down = true;
                ev.button.x = it.a;
                ev.button.y = it.b;
                handleEvent(ev);
            }
            const auto [px, py] = at(std::max(before, it.t));
            const auto [nx, ny] = at(now);
            ev = {};
            ev.type = SDL_EVENT_MOUSE_MOTION;
            ev.motion.x = nx;
            ev.motion.y = ny;
            ev.motion.xrel = nx - px;
            ev.motion.yrel = ny - py;
            handleEvent(ev);
            if (now >= it.t + it.e) {
                ev = {};
                ev.type = SDL_EVENT_MOUSE_BUTTON_UP;
                ev.button.button = SDL_BUTTON_RIGHT;
                ev.button.x = nx;
                ev.button.y = ny;
                handleEvent(ev);
            }
        }
        if (it.kind == 4 && it.t >= before && it.t < now) {
            ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            ev.button.button = SDL_BUTTON_LEFT;
            ev.button.down = true;
            ev.button.x = it.a;
            ev.button.y = it.b;
            handleEvent(ev);
            ev.type = SDL_EVENT_MOUSE_BUTTON_UP;
            ev.button.down = false;
            handleEvent(ev);
        }
    }
}

// ---- Touch (platform/touch_controls.hpp) ----

bool Session::toBattlefield(float& x, float& y) const {
    if (classicUi()) {
        toGame(x, y);
        if (!classic_->inBattlefield(x, y)) return false;
        y -= float(mapTop_);
        return true;
    }
    return x >= 0 && y >= 0 && x < mapInputWidth() && y < viewH_ && !overUi(x, y);
}

Session::TouchZone Session::touchZone(float x, float y) const {
    if (classicUi()) {
        float gx = x, gy = y;
        toGame(gx, gy);
        if (classic_->inBattlefield(gx, gy)) return TouchZone::Battlefield;
        int wx = 0, wy = 0;
        if (classic_->radarToWorld(gx, gy, *world_, playerSide_, wx, wy)) return TouchZone::Radar;
        return TouchZone::Panel;
    }
    const SDL_FPoint p{x, y};
    if (SDL_PointInRectFloat(&p, &minimapArea_)) return TouchZone::Radar;
    if (radarToolAt(x, y) >= 0) return TouchZone::Hud;
    if (phone_) {
        if (hud_->inDrawer(x, y) && !hud_->contains(x, y)) return TouchZone::Panel;
        if (hud_->contains(x, y)) return TouchZone::Hud;
        return TouchZone::Battlefield;
    }
    if (overUi(x, y) || x >= mapInputWidth()) return TouchZone::Panel;
    return TouchZone::Battlefield;
}

SDL_FRect Session::touchBattlefield() const {
    if (classicUi() && gameW_ > 0 && gameH_ > 0) {
        const SDL_Rect bf = classic_->battlefield();
        const float kx = present_.w / float(gameW_), ky = present_.h / float(gameH_);
        return {present_.x + bf.x * kx, present_.y + bf.y * ky, bf.w * kx, bf.h * ky};
    }
    return {0, 0, float(viewW_), float(viewH_)};
}

// How large the models' textures may be: the device's limit and the quality level's, the smaller one.
render3d::TexCaps Session::modelCaps() const {
    render3d::TexCaps c = render3d::modelTextureCaps(render3d::gpuDeviceOf(r_));
    if (const int most = settings_.detailValues().textureLimit; most > 0) c.maxDim = c.maxDim > 0 ? std::min(c.maxDim, most) : most;
    return c;
}

bool Session::touchPlacing() const { return placingType_ >= 0 || (cheatMenu_ && cheatMenu_->placing()); }

void Session::touchPlaceGround(float x, float y, float& wx, float& wy) const {
    if (classicUi()) {
        toGame(x, y);
        y -= float(mapTop_);
    }
    screenToWorld(x, y, wx, wy, false);
}

bool Session::touchPlaceScreen(float wx, float wy, float& x, float& y, SDL_FRect& foot) const {
    const auto at = [&](float px, float py, float& sx, float& sy) {
        sx = (px - cam_.x) * cam_.zoom;
        sy = (py - cam_.y) * cam_.zoom;
        if (view3d() && view3d()->ready()) return view3d()->worldToScreen(px, py, 0, sx, sy);
        if (classicUi() && gameW_ > 0 && gameH_ > 0) {
            sx = present_.x + sx * present_.w / float(gameW_);
            sy = present_.y + (sy + float(mapTop_)) * present_.h / float(gameH_);
        }
        return true;
    };
    if (!at(wx, wy, x, y)) return false;
    int tx = int(wx) / 32, ty = int(wy) / 32, w = 1, h = 1;
    if (placingType_ >= 0) {
        float gx = x, gy = y;
        if (classicUi()) {
            toGame(gx, gy);
            gy -= float(mapTop_);
        }
        std::tie(tx, ty) = placementTile(gx, gy);
        const auto& t = data_->templates.bin.buildings[placingType_];
        w = std::max(1, t.artWidth / 32);
        h = std::max(1, t.artHeight / 32);
    }
    float x0 = x, y0 = y, x1 = x, y1 = y;
    for (int i = 0; i < 4; ++i) {
        float sx = 0, sy = 0;
        if (!at(float(tx + ((i & 1) ? w : 0)) * 32, float(ty + ((i & 2) ? h : 0)) * 32, sx, sy)) continue;
        x0 = std::min(x0, sx), x1 = std::max(x1, sx), y0 = std::min(y0, sy), y1 = std::max(y1, sy);
    }
    foot = {x0, y0, x1 - x0, y1 - y0};
    return true;
}

bool Session::touchPlaceOk(float x, float y) const {
    if (placingType_ < 0) return true;
    if (classicUi()) {
        toGame(x, y);
        y -= float(mapTop_);
    }
    if (beyondMap(x, y)) return false;
    const auto [px, py] = placementTile(x, y);
    return world_->canPlaceBuilding(playerSide_, placingType_, px, py);
}

void Session::touchCancelPlacing() {
    if (cheatMenu_ && cheatMenu_->placing()) cheatMenu_->cancelPlacing();
    placingType_ = -1;
    wallDrag_ = false;
}

void Session::touchPan(float dx, float dy) {
    if (classicUi()) {  // window pixels -> game pixels (the original view is 1:1 with the world)
        if (present_.w > 0) dx *= float(gameW_) / present_.w;
        if (present_.h > 0) dy *= float(gameH_) / present_.h;
        panView(-dx, -dy);
        return;
    }
    if (!touchPanning_) {
        touchPanning_ = true;
        camSmooth_.dragBegin();
        camSmooth_.cancelGlide();
    }
    panView(-dx / cam_.zoom, -dy / cam_.zoom);
    camSmooth_.dragSample(-dx / cam_.zoom, -dy / cam_.zoom, double(SDL_GetTicksNS()) / 1e9);
}

void Session::touchPanEnd(bool fling) {
    if (touchPanning_ && fling && smoothCam()) camSmooth_.dragRelease(double(SDL_GetTicksNS()) / 1e9, 6000.0f / cam_.zoom);
    touchPanning_ = false;
}

void Session::touchZoom(float factor, float x, float y) {
    if (classicUi() || !(factor > 0)) return;
    camSmooth_.cancelZoom();  // a pinch follows the fingers 1:1 (direct manipulation)
    zoomAround(factor, x, y);
}

void Session::touchRotate(float radians) {
    // `radians` = the change of the fingers' angle in screen coordinates (y down), positive = clockwise on the screen.
    // A positive camYaw_ turns the CAMERA clockwise, i.e. the world appears to turn counter-clockwise; the fingers
    // grab the map (as in map apps), so a clockwise twist must turn the world clockwise: subtract (was reversed).
    if (view3d()) camYaw_ -= radians;
}

bool Session::touchTapNothing(float x, float y) {
    if (myEndState() != game::GameEnd::None || cursorMode_ != 0 || touchPlacing() || anyUnitSelected() || rallyArmed_)
        return false;
    if (!toBattlefield(x, y)) return false;
    float fx = 0, fy = 0;
    screenToWorld(x, y, fx, fy);
    const int wx = int(fx), wy = int(fy);
    int us = -1, ui = -1, bs = -1, bi = -1;
    if (world_->inBounds(wx >> 5, wy >> 5) &&
        (world_->unitAt(wx, wy, us, ui) || world_->buildingAt(wx >> 5, wy >> 5, bs, bi)))
        return false;
    deselectAll();
    return true;
}

void Session::touchLongPressFacts(float x, float y, LongPress& p) const {
    p.option = settings_.longPressAttackMove;
    p.rule = touchAttackMoveRule();
    p.mode = myEndState() != game::GameEnd::None || cursorMode_ != 0 || touchPlacing() || attackMoveArmed_ || rallyArmed_;
    p.armed = commandButtons().attackMove;  // the bar button's own rule: own armed units selected
    p.battlefield = false;
    if (!world_ || touchZone(x, y) != TouchZone::Battlefield || !toBattlefield(x, y) || beyondMap(x, y)) return;
    float fx = 0, fy = 0;
    screenToWorld(x, y, fx, fy);
    const game::World& world = *world_;
    const int wx = int(fx), wy = int(fy), tx = wx >> 5, ty = wy >> 5;
    if (!world.inBounds(tx, ty)) return;
    p.battlefield = true;
    p.under = LongPressUnder::Ground;
    int us = -1, ui = -1, bs = -1, bi = -1;
    const game::Unit* u = world.unitAt(wx, wy, us, ui);
    const bool building = world.buildingAt(tx, ty, bs, bi);
    if ((u && us == playerSide_) || (building && bs == playerSide_)) {
        p.under = LongPressUnder::Own;
        return;
    }
    // As attackMoveClick: only an enemy the player can see.
    if ((mapRenderer_->showShroud && (world.shroudOf(world.viewSide(), tx, ty) & 0xF) == 1) || fogHidesAt(wx, wy)) return;
    if ((u && world.diplomacy(playerSide_, us) != 0 && !(u->flags & (game::unit_flags::kExcluded | game::unit_flags::kCloaked))) ||
        (building && world.diplomacy(playerSide_, bs) != 0))
        p.under = LongPressUnder::Enemy;
}

void Session::hoveredObject(int& unitSide, int& unit, int& buildingSide, int& building) const {
    unitSide = unit = buildingSide = building = -1;
    if (settings_.healthBars != Settings::HealthBars::Hover || !world_ || touchInput_ || paused_) return;
    const float x = mouseX_, y = mouseY_;
    if (x < 0 || y < 0 || x >= mapInputWidth() || y >= viewH_ || overUi(x, y)) return;
    float wx = 0, wy = 0;
    screenToWorld(x, y, wx, wy);
    const int tx = int(wx) >> 5, ty = int(wy) >> 5;
    if (wx < 0 || wy < 0 || !world_->inBounds(tx, ty)) return;
    if (mapRenderer_ && mapRenderer_->showShroud && (world_->shroudOf(playerSide_, tx, ty) & 0xF) == 1) return;
    if (fogHidesAt(int(wx), int(wy))) return;  // (fog of war: nothing there to pick)
    int us = -1, ui = -1;
    if (const game::Unit* u = world_->unitAt(int(wx), int(wy), us, ui);
        u && !(u->flags & game::unit_flags::kExcluded) &&
        !((u->flags & game::unit_flags::kCloaked) && world_->diplomacy(playerSide_, us) != 0)) {
        unitSide = us;
        unit = ui;
        return;
    }
    int bs = -1, bi = -1;
    if (world_->buildingAt(tx, ty, bs, bi)) {
        buildingSide = bs;
        building = bi;
    }
}

bool Session::selectVisibleUnitsOfTypeAt(float x, float y, bool wholeMap) {
    if (myEndState() != game::GameEnd::None || cursorMode_ != 0 || touchPlacing()) return false;
    if (!toBattlefield(x, y)) return false;
    // The unit is picked exactly as a single click picks it (selectInRect: the drawn position, a 12 px margin, the
    // bigger infantry, 3D picking); an exact unitAt() test missed most double-clicks (owner 2026-12-05).
    auto& me = world_->sides()[playerSide_];
    std::vector<int> before;
    if (wholeMap)
        for (int i = me.firstUnit; i != -1; i = me.nextObject(i))
            if (me.units[i].selected) before.push_back(i);
    selectInRect(x, y, x, y, false);
    int ui = -1;
    for (int i = me.firstUnit; i != -1 && ui < 0; i = me.nextObject(i))
        if (me.units[i].alive && me.units[i].selected) ui = i;
    if (ui < 0 || !render::unitSelectable(*world_, me.units[ui])) return false;  // (the click selected nothing / a building)
    const int type = me.units[ui].type;
    if (wholeMap)  // Shift + double-click: added to the selection
        for (int i : before) me.units[i].selected = true;
    const DrawnScope drawn(*this);
    // "Double-click selects: within N cells" (Settings::doubleClickRadius; not original; TAK02): the units of that type
    // around the clicked one (off screen too), instead of those on the screen. Shift (wholeMap) still takes the map.
    if (!wholeMap && settings_.doubleClickRadius > 0) {
        render::selectUnitsOfTypeNear(*world_, playerSide_, type, float(game::fixToPixel(me.units[ui].posX)),
                                      float(game::fixToPixel(me.units[ui].posY)), settings_.doubleClickRadius);
        me.units[ui].selected = true;
        unitResponse(false);
        return true;
    }
    const auto panel = panelWorldCorner();
    const float x0 = cam_.x, y0 = cam_.y, x1 = cam_.x + mapInputWidth() / cam_.zoom, y1 = cam_.y + viewH_ / cam_.zoom;
    for (int i = me.firstUnit; i != -1; i = me.nextObject(i)) {
        game::Unit& u = me.units[i];
        if (u.type != type || !render::unitSelectable(*world_, u)) continue;
        bool on = false;
        if (view3d()) on = unitInScreenBox(u, 0, 0, float(mapInputWidth()), float(viewH_));
        else {
            const float px = float(game::fixToPixel(u.posX)), py = float(game::fixToPixel(u.posY));
            on = px >= x0 && px < x1 && py >= y0 && py < y1 && !panel.covers(px, py);
        }
        if (on || wholeMap || i == ui) u.selected = true;
    }
    unitResponse(false);
    return true;
}

void Session::touchCommand(TouchCommand c) {
    if (result_ != SessionResult::None) return;
    game::World& world = *world_;
    const int side = playerSide_;
    const bool ended = myEndState() != game::GameEnd::None;
    auto& me = world.sides()[side];
    switch (c) {
    case TouchCommand::Stop:
        for (int i : world.orderGroup(side)) world.orderStop(side, i);
        break;
    case TouchCommand::Deploy:
        for (int i = me.firstUnit; i != -1; i = me.nextObject(i))
            if (me.units[i].selected && deployable(world, side, i)) world.orderDeploy(side, i);
        break;
    case TouchCommand::Guard:
        if (world.orderGuardSelected(side)) mentatSpeech("GUARDING", false);
        break;
    case TouchCommand::Deselect:  // three-finger tap / the X button: the original's right click
        attackMoveArmed_ = rallyArmed_ = false;
        if (!ended) {
            cursorMode_ = 0;
            deselectAll();
        }
        break;
    case TouchCommand::TacticalPause:
        toggleTacticalPause();
        break;
    case TouchCommand::AttackMove:  // as the A key: a tap arms, a second tap disarms
        rallyArmed_ = false;
        if (attackMoveArmed_) attackMoveArmed_ = false;
        else if (!ended && touchAttackMoveRule() && anyUnitSelected() && placingType_ < 0) {
            cursorMode_ = 0;
            attackMoveArmed_ = true;
        }
        break;
    case TouchCommand::Rally:
        attackMoveArmed_ = false;
        if (rallyArmed_) rallyArmed_ = false;
        else if (!ended) armRally();
        break;
    case TouchCommand::ClearRally:
        rallyArmed_ = false;
        if (const int bi = settings_.rallyPoints ? selectedRallyFactory(world, side) : -1; bi >= 0 && !ended) {
            world.orderClearRallyPoint(side, bi);
            uiSound("BUTTON");
        }
        break;
    case TouchCommand::Menu:
        if (cheatMenu_ && cheatMenu_->placing()) cheatMenu_->cancelPlacing();
        else if (placingType_ >= 0) placingType_ = -1;
        else if (attackMoveArmed_ || rallyArmed_) attackMoveArmed_ = rallyArmed_ = false;
        else if (cursorMode_ != 0) cursorMode_ = 0;
        else if (!ended) setPaused(true);
        break;
    }
}

CommandButtons Session::commandButtons() const {
    if (!world_ || myEndState() != game::GameEnd::None) return {};
    // (Attack-move: the touch bar's rule; the gamepad ring reads only `rally` from here.)
    return platform::commandButtons(*world_, playerSide_, touchAttackMoveRule(), settings_.rallyPoints);
}

bool Session::armRally() {
    if (!world_ || myEndState() != game::GameEnd::None || !settings_.rallyPoints) return false;
    if (selectedRallyFactory(*world_, playerSide_) < 0) return false;
    attackMoveArmed_ = false;
    placingType_ = -1;
    cursorMode_ = 0;
    rallyArmed_ = true;
    productionMenu_.hide();
    return true;
}

// --- Gamepad (platform/gamepad.hpp, docs/gamepad.md) ---

void Session::gamepadCancel() {
    if (result_ != SessionResult::None || myEndState() != game::GameEnd::None) return;
    if (cheatMenu_ && cheatMenu_->placing()) cheatMenu_->cancelPlacing();
    else if (placingType_ >= 0) placingType_ = -1;
    else if (attackMoveArmed_ || rallyArmed_) attackMoveArmed_ = rallyArmed_ = false;
    else if (cursorMode_ != 0) cursorMode_ = 0;
    else deselectAll();  // (also another side's object being viewed)
}

void Session::gamepadCycleCursorMode() {
    if (result_ != SessionResult::None || myEndState() != game::GameEnd::None) return;
    placingType_ = -1;
    attackMoveArmed_ = rallyArmed_ = false;
    cursorMode_ = cursorMode_ == 0 ? 2 : cursorMode_ == 2 ? 3 : 0;  // (the target modes 4 / 5 end too)
}

void Session::gamepadKeyAction(KeyAction a) {
    if (result_ != SessionResult::None || paused_) return;
    if (a == KeyAction::AttackMove) {
        if (attackMoveArmed_) attackMoveArmed_ = false;
        else gamepadArmAttackMove();
        return;
    }
    if (a == KeyAction::TacticalPause) {
        if (net_ && !cfg_.split) netTogglePause();
        else if (tacticalPaused_ || tacticalPauseAvailable()) toggleTacticalPause();
        return;
    }
    if (a == KeyAction::NextViewSide) {
        if (mpGame() && !net_) cycleViewSide();
        return;
    }
    if (a == KeyAction::ClassicView) {
        if (classicPeekAvailable() || peekHeld_) {
            classicPeekPress(true);
            classicPeekPress(false);
        }
        return;
    }
    if (const int g = groupOf(a); g > 0) {
        controlGroup(g, false);
        return;
    }
    doHotkey(a);
}

bool Session::gamepadArmAttackMove() {
    if (!ruleAttackMove() || myEndState() != game::GameEnd::None) return false;
    if (!anyUnitSelected() || placingType_ >= 0 || cursorMode_ != 0) return false;
    attackMoveArmed_ = true;
    return true;
}

void Session::gamepadForceMove(float x, float y) {
    if (myEndState() != game::GameEnd::None || !anyUnitSelected()) return;
    if (!toBattlefield(x, y) || beyondMap(x, y)) return;
    float wx = 0, wy = 0;
    screenToWorld(x, y, wx, wy, false);
    const int tx = int(wx) >> 5, ty = int(wy) >> 5;
    if (!world_->inBounds(tx, ty)) return;
    for (int i : world_->orderGroup(playerSide_)) world_->orderMove(playerSide_, i, tx, ty);
    orderFeedback(Feedback::Move, wx, wy);
    unitResponse(true);
}

bool Session::gamepadRepeatBuild() {
    if (lastBuildType_ < 0 || myEndState() != game::GameEnd::None || result_ != SessionResult::None) return false;
    if (lastBuildBuilding_) {
        const auto list = world_->buildableBuildings(playerSide_);
        if (std::none_of(list.begin(), list.end(), [&](const game::BuildOption& o) { return o.type == lastBuildType_; })) return false;
        return buildingIconClick(lastBuildType_, false);
    }
    const auto list = world_->buildableUnits(playerSide_);
    if (std::none_of(list.begin(), list.end(), [&](const game::BuildOption& o) { return o.type == lastBuildType_; })) return false;
    const int target = lastFactory_.id;
    if (target >= 0 && (!world_->canProduceAt(playerSide_, lastBuildType_, target) ||
                        !lastFactory_.matches(world_->sides()[playerSide_].buildings[target]))) return false;
    unitIconClick(lastBuildType_, false, target >= 0 ? target : game::kNoIndex);
    return true;
}

void Session::gamepadScroll(float vx, float vy, double dt) {
    if (vx == 0 && vy == 0) return;
    const float rate = settings_.scrollPixelsPerSecond() / (classicUi() ? 1.0f : cam_.zoom / ppp_);  // world px / s
    camSmooth_.cancelGlide();
    panView(vx * rate * float(dt), vy * rate * float(dt), true);
}

void Session::gamepadRadarScroll(float vx, float vy, double dt) {
    if ((vx == 0 && vy == 0) || !world_) return;
    if (zoomableRadar()) {
        auto& radar = *minimap_->large();
        radar.aim.move(radar.view, vx, vy, dt);
        return;
    }
    const float normal = settings_.scrollPixelsPerSecond() / (classicUi() ? 1.0f : cam_.zoom / ppp_);  // world px / s
    const float mapPx = float(std::max(world_->width(), world_->height())) * 32.0f;
    const float rate = std::max(3.0f * normal, mapPx / 2.0f);
    camSmooth_.cancelGlide();
    panView(vx * rate * float(dt), vy * rate * float(dt), true);
}

void Session::gamepadZoom(float factor) {
    if (classicUi() || !(factor > 0)) return;
    zoomAround(factor, viewW_ / 2.0f, viewH_ / 2.0f);
}

bool Session::gamepadOverObject(float x, float y) {
    if (!toBattlefield(x, y)) return false;
    float fx = 0, fy = 0;
    screenToWorld(x, y, fx, fy);
    const int wx = int(fx), wy = int(fy);
    if (!world_->inBounds(wx >> 5, wy >> 5)) return false;
    if (mapRenderer_->showShroud && (world_->shroudOf(playerSide_, wx >> 5, wy >> 5) & 0xF) == 1) return false;  // (as pickCursor)
    if (fogHidesAt(wx, wy)) return false;
    int s1 = -1, i1 = -1;
    return world_->unitAt(wx, wy, s1, i1) || world_->buildingAt(wx >> 5, wy >> 5, s1, i1);
}

std::vector<Session::PadItem> Session::gamepadPanelItems() {
    std::vector<PadItem> v;
    if (!world_) return v;
    if (classicUi()) {
        if (gameW_ <= 0 || gameH_ <= 0) return v;
        const float kx = present_.w / float(gameW_), ky = present_.h / float(gameH_);
        for (const auto& n : classic_->navRects(*world_, playerSide_)) {
            PadItem it;
            it.kind = n.kind == 0 ? PadItem::Icon : n.kind == 1 ? PadItem::Button : PadItem::Radar;
            it.r = {present_.x + n.r.x * kx, present_.y + n.r.y * ky, n.r.w * kx, n.r.h * ky};
            it.strip = n.strip;
            v.push_back(it);
        }
        return v;
    }
    if (phone_) return v;  // (the phone layout is touch only)
    if (minimapArea_.w > 0) v.push_back({PadItem::Radar, minimapArea_, 0});
    for (const SDL_FRect& r : command_->navButtons(*world_, playerSide_)) v.push_back({PadItem::Button, r, 0});
    for (const auto& n : sidebar_->navRects()) v.push_back({n.kind == 1 ? PadItem::Tab : PadItem::Icon, n.r, 0});
    return v;
}

int Session::gamepadPanelTab() const { return classicUi() || phone_ ? -1 : sidebar_->tabIndex(); }

void Session::gamepadSwitchTab(int dir) {
    if (classicUi() || phone_ || !world_) return;
    const int cur = sidebar_->tabIndex();
    for (int k = 1; k < 4; ++k) {
        const int t = ((cur + dir * k) % 4 + 4) % 4;
        if (!sidebar_->tabUsable(t, *world_, playerSide_)) continue;
        if (sidebar_->selectTab(t, *world_, playerSide_).kind == render::SidebarAction::StarportCancel)
            world_->orderStarportCancel(playerSide_);
        uiSound("BUTTON");
        return;
    }
}

void Session::gamepadScrollPanel(float x, float y, int dir) {
    if (!world_) return;
    if (classicUi()) {
        float gx = x, gy = y;
        toGame(gx, gy);
        classic_->wheel(gx, gy, dir < 0 ? 1.0f : -1.0f, *world_, playerSide_);
        for (const auto& name : classic_->takeSounds())
            if (sounds_) queueSpeech(sounds_->idOf(name), false);
        return;
    }
    if (sidebarLive(x, y)) sidebar_->scroll(x, y, dir < 0 ? 1.0f : -1.0f);
}

float Session::gamepadUiScale() const {
    if (classicUi() && cfg_.split) return gameW_ > 0 ? present_.w / float(gameW_) : 1.0f;
    if (classicUi()) return gameW_ > 0 ? std::max(1.0f, std::floor(present_.w / float(gameW_))) : 1.0f;
    return std::max(1.0f, skin_->px(1));
}

// --- the build ring (gamepad RB held; platform/gamepad.hpp, docs/gamepad.md "Build ring") ---

float Session::gamepadRingTop() const {
    return std::max(command_->topBarH(), sidebar_->fieldBottom()) + skin_->px(4);
}

render::BuildRingSite Session::gamepadRingFocus(int from, int dir) const {
    if (!world_ || !fieldOrders()) return {};
    const auto& w = *world_;
    const auto& s = w.sides()[playerSide_];
    const int selected = render::selectedSite(w, playerSide_);
    if (!dir && selected < 0) return {};
    // Put identical buildings next to each other. Within a type the order
    // runs north to south, then west to east, independent of camera yaw.
    std::vector<int> sites;
    for (int i = s.firstBuilding; i != -1; i = s.nextObject(i))
        if (render::sitePage(w, playerSide_, i) != render::BuildRingPage::Count) sites.push_back(i);
    std::sort(sites.begin(), sites.end(), [&](int a, int b) {
        return render::siteBefore(s.buildings[a], s.buildings[b]);
    });
    int id = dir ? render::nextSite(sites, from, dir) : selected;
    for (std::size_t k = 0; id >= 0 && k < sites.size(); ++k) {
        if (!render::siteItems(*sidebar_, w, playerSide_, id).empty()) {
            const auto& b = s.buildings[id];
            return {id, b.type, b.tileX, b.tileY, render::sitePage(w, playerSide_, id), sidebar_->buildingName(w, b.type)};
        }
        if (!dir) break;
        id = render::nextSite(sites, id, dir);
    }
    return {};
}

std::vector<render::BuildRingItem> Session::gamepadRingItems(render::BuildRingPage p, const render::BuildRingSite& site) {
    if (!world_ || phone_) return {};
    if (site.id < 0) return sidebar_->ringItems(p, *world_, playerSide_);
    if (!fieldOrders() || site.page != p || render::sitePage(*world_, playerSide_, site.id) != p ||
        !site.matches(world_->sides()[playerSide_].buildings[site.id])) return {};
    return render::siteItems(*sidebar_, *world_, playerSide_, site.id);
}

std::string Session::gamepadProducerTitle(const render::BuildRingSite& site, int unit, std::string& shared) const {
    const auto& w = *world_;
    const auto number = render::siteNumber(w, playerSide_, site.id);
    // Shared production follows the primary even if the player is
    // browsing a different factory with the triggers.
    if (!w.factoryQueues() && site.page == render::BuildRingPage::Units) {
        const auto id = w.primaryProducer(playerSide_, unit);
        if (id != game::kNoIndex && (id != site.id || !number.empty())) {
            const auto& b = w.sides()[playerSide_].buildings[id];
            shared = render::tr("Shared");
            shared += "  /  ";
            shared += b.type == site.type ? render::tr("Primary") : sidebar_->buildingName(w, b.type);
            const auto primary = render::siteNumber(w, playerSide_, id);
            if (!primary.empty()) shared += " " + primary;
        }
    }
    return number.empty() ? site.label : site.label + " " + number;
}

bool Session::gamepadCanSetPrimary(const render::BuildRingSite& site, int unit) const {
    return world_ && fieldOrders() && site.page == render::BuildRingPage::Units &&
           world_->canProduceAt(playerSide_, unit, site.id) && site.matches(world_->sides()[playerSide_].buildings[site.id]) &&
           world_->primaryProducer(playerSide_, unit) != site.id;
}

void Session::gamepadSetPrimary(const render::BuildRingSite& site, int unit) {
    if (gamepadCanSetPrimary(site, unit) && world_->orderSetPrimary(playerSide_, site.id)) mentatSpeech("PRIMARY", false);
}

void Session::gamepadMarkProducer(const render::BuildRingSite& site) {
    if (!world_ || !fieldOrders() || site.id < 0 ||
        render::sitePage(*world_, playerSide_, site.id) != site.page) return;
    const auto& b = world_->sides()[playerSide_].buildings[site.id];
    if (!site.matches(b)) return;
    // Amber marks the producer in focus even while a green
    // selection outline remains on a different building or group of units.
    const SDL_FRect footprint = productionFootprint(b);
    const float d = std::max(1.f, skin_->px(1));
    const auto amber = render::compact::kAmber;
    const auto shadow = render::Colour{18, 12, 9, 212};
    const float top = std::max(command_->topBarH(), sidebar_->fieldBottom()) + 3 * d;
    SDL_FRect shown;
    const auto right = footprint.y >= sidebar_->bottom() ? outW_ : viewW_;
    const SDL_FRect map{3 * d, top, right - 6 * d, viewH_ - top - skin_->px(34)};
    if (SDL_GetRectIntersectionFloat(&footprint, &map, &shown) && shown.w > 8 * d && shown.h > 8 * d) {
        const float arm = std::min({skin_->px(14), shown.w * .28f, shown.h * .28f});
        for (int i = 0; i < 4; ++i) {
            const float x = std::round(shown.x + (i & 1 ? shown.w : 0));
            const float y = std::round(shown.y + (i & 2 ? shown.h : 0));
            const float x0 = i & 1 ? x - arm : x;
            const float y0 = i & 2 ? y - arm : y;
            skin_->fill({x0 - d, y - 2 * d, arm + 2 * d, 4 * d}, shadow);
            skin_->fill({x - 2 * d, y0 - d, 4 * d, arm + 2 * d}, shadow);
            skin_->fill({x0, y - d, arm, 2 * d}, amber);
            skin_->fill({x - d, y0, 2 * d, arm}, amber);
        }
    }
    if (!minimapLive()) return;
    const auto& t = data_->templates.bin.buildings[b.type];
    float x = 0, y = 0;
    if (!minimap_->worldToScreen(b.tileX * 32.f + t.artWidth * .5f, b.tileY * 32.f + t.artHeight * .5f, x, y)) return;
    const float r = std::max(4.f, skin_->px(5));
    const auto m = minimapArea_;
    if (m.w < 2 * (r + d) || m.h < 2 * (r + d)) return;
    x = std::clamp(std::round(x), m.x + r + d, m.x + m.w - r - d);
    y = std::clamp(std::round(y), m.y + r + d, m.y + m.h - r - d);
    skin_->outline({x - r - d, y - r - d, 2 * (r + d), 2 * (r + d)}, {13, 10, 8, 230}, 3 * d);
    skin_->outline({x - r, y - r, 2 * r, 2 * r}, render::compact::kAmber, d);
}

void Session::gamepadRingClick(const render::BuildRingItem& it, int button, SDL_Keymod mod) {
    if (!world_ || result_ != SessionResult::None || paused_ || myEndState() != game::GameEnd::None) return;
    const render::SidebarAction act = sidebar_->ringClick(it, button, *world_, playerSide_);
    sidebarAction(act, it.factory, {mod, true});
    static const bool log = std::getenv("D2K_PAD_LOG") != nullptr;
    if (log && it.kind == render::BuildRingItem::Unit) {
        const game::AutoQueueState st = world_->autoQueueFor(playerSide_, it.type,
            it.factory == game::kNoIndex ? world_->selectedProducer(playerSide_, it.type) : it.factory);
        SDL_Log("Gamepad: build ring click type %d button %d mod %#x -> action %d; queued before it runs %d%s", it.type, button,
                unsigned(mod), int(act.kind), st.count, st.infinite ? " (infinite)" : "");
    } else if (log) {
        SDL_Log("Gamepad: build ring click kind %d type %d button %d -> action %d", int(it.kind), it.type, button, int(act.kind));
    }
}

std::string Session::gamepadStarportStatus() const {
    if (!world_) return {};
    if (world_->starportBusy(playerSide_)) return render::tr("FRIGATE ON ITS WAY");
    const int picks = world_->starportPickedTotal(playerSide_);
    if (!picks) return {};
    return std::to_string(picks) + "/" + std::to_string(world_->starportOrderCap(playerSide_)) + "   $" +
           std::to_string(world_->starportOrderValue(playerSide_));
}

bool Session::gamepadRingPurchase() {
    if (!world_ || result_ != SessionResult::None || paused_ || myEndState() != game::GameEnd::None) return false;
    const render::SidebarAction act = sidebar_->ringPurchase(*world_, playerSide_);
    if (act.kind == render::SidebarAction::None) return false;
    sidebarAction(act);
    return true;
}

bool Session::gamepadRingBeginPlacement(const render::BuildRingItem& it) {
    if (!world_ || result_ != SessionResult::None || paused_ || myEndState() != game::GameEnd::None) return false;
    const render::SidebarAction act = sidebar_->ringClick(it, SDL_BUTTON_LEFT, *world_, playerSide_);
    if (act.kind != render::SidebarAction::BeginPlacement) return false;
    sidebarAction(act);
    return true;
}

SDL_FPoint Session::gamepadRingIconSize() const {
    if (classicUi()) {
        const float kx = gameW_ > 0 ? present_.w / float(gameW_) : 1.0f, ky = gameH_ > 0 ? present_.h / float(gameH_) : 1.0f;
        return {render::ClassicSidebar::kRingIconW * kx, render::ClassicSidebar::kRingIconH * ky};
    }
    return {std::round(skin_->px(64)), std::round(skin_->px(64.0f * 47 / 60))};
}

void Session::gamepadDrawRingIcon(const SDL_FRect& rc, const render::BuildRingItem& it, bool hot) {
    if (!world_) return;
    if (!classicUi()) {
        sidebar_->drawRingIcon(rc, it, *world_, playerSide_, hot, fieldOrders());
        return;
    }
    if (gameW_ <= 0 || gameH_ <= 0) return;
    // The original icon at the classic scale (game pixels scaled like the frame; nearest neighbour).
    const float kx = present_.w / float(gameW_), ky = present_.h / float(gameH_);
    float ox = 0, oy = 0;
    SDL_GetRenderScale(r_, &ox, &oy);
    SDL_SetRenderScale(r_, kx, ky);
    classic_->drawRingIcon(it, int(std::lround(rc.x / kx)), int(std::lround(rc.y / ky)), *world_, playerSide_);
    SDL_SetRenderScale(r_, ox, oy);
}

std::string Session::gamepadRingName(const render::BuildRingItem& it) const {
    if (!world_ || it.type < 0) return {};
    const bool building = it.kind == render::BuildRingItem::Building || it.kind == render::BuildRingItem::Upgrade;
    return building ? sidebar_->buildingName(*world_, it.type) : sidebar_->unitName(*world_, it.type);
}

std::string Session::gamepadRingCost(const render::BuildRingItem& it) const {
    using Item = render::BuildRingItem;
    if (world_ && !classicUi() && (it.kind == Item::Building || it.kind == Item::Unit))
        return sidebar_->buildCostLine(*world_, playerSide_, it.type, it.kind == Item::Building, it.cost);
    return it.cost > 0 ? "$" + std::to_string(it.cost) : std::string{};
}

int Session::gamepadCredits() const { return world_ ? int(world_->economy(playerSide_).credits) : 0; }

// Settings::groupNumbers for the renderers (0 off, 1 selected, 2 always); Graphics: Original never
// (the original draws its own digit on selected units). D2K_GROUP_NUMBERS=off|selected|always
// overrides it (screenshots: one-frame runs use the struct default).
int Session::groupNumbersMode() const {
    if (appliedGraphics_ == Settings::Graphics::Original) return 0;
    if (const char* e = std::getenv("D2K_GROUP_NUMBERS")) return static_cast<int>(Settings::groupNumbersFrom(e));
    return static_cast<int>(settings_.groupNumbers);
}

// Settings::infantryScale for the renderers and the picking (ROADMAP 0.0.4 "Infantry size"; render only): 1 in
// Graphics: Original and while the classic view shows the original picture. D2K_INFANTRY_SCALE=1|1.25|1.5 overrides it.
// Graphics: 3D "Infantry: Original sprites" (Settings::infantry3d, GitHub issue #6): the art pack's models stay on
// the vehicles and buildings, the soldiers are billboards of the original sprites. (The PS1 models draw them that
// way anyway: their disc has no infantry.)
bool Session::infantrySprites3d() const {
    return settings_.infantry3d == Settings::Infantry3D::Sprites && settings_.models3d == Settings::Models3D::New;
}

float Session::infantryScaleDrawn() const {
    if (appliedGraphics_ == Settings::Graphics::Original || classicPeek()) return 1.0f;
    if (const char* e = std::getenv("D2K_INFANTRY_SCALE")) return float(Settings::infantryScaleFrom(e)) / 100.0f;
    return float(settings_.infantryScale) / 100.0f;
}

void Session::snapToDrawnInfantry(float& wx, float& wy) const {
    const float s = infantryScaleDrawn();
    if (s <= 1.0f || view3d() || !world_ || !mapRenderer_) return;
    // What the cell under the pointer holds (cloaked enemies are not there for us; soldiers compete by distance below).
    auto under = render::UnderPointer::Ground;
    int us = -1, ui = -1;
    if (const auto* o = world_->unitAt(int(wx), int(wy), us, ui);
        o && !world_->unitTemplate(*o).isInfantry && !(o->flags & game::unit_flags::kExcluded) &&
        !((o->flags & game::unit_flags::kCloaked) && us != playerSide_))
        under = render::UnderPointer::Vehicle;
    else if (world_->buildingAt(int(wx) >> 5, int(wy) >> 5, us, ui))
        under = render::UnderPointer::Building;
    // Share the overlay's foot anchor, including the first steps out of the doorway.
    float best = 1e30f, bx = wx, by = wy;
    for (const auto& side : world_->sides())
        for (int i = side.firstUnit; i >= 0; i = side.nextObject(i)) {
            const auto& u = side.units[std::size_t(i)];
            if (!u.alive || (u.flags & 0x1200140) || !world_->unitTemplate(u).isInfantry) continue;
            if ((u.flags & game::unit_flags::kCloaked) && u.side != playerSide_) continue;  // not there for us
            const auto box = render::infantryBox(float(u.posX) / 65536.0f, mapRenderer_->infantryAnchorY(u), s);
            if (!render::infantryHit(box, s, wx, wy, under)) continue;
            const float dx = wx - box.cx, dy = wy - box.cy;
            const float d = dx * dx + dy * dy;
            if (d < best) best = d, bx = float(game::fixToPixel(u.posX)), by = float(game::fixToPixel(u.posY));
        }
    wx = bx, wy = by;
}

int Session::syncedDayNight() const {
    if (!mpGame()) return game::kDayNightOff;
    const game::MpStart* m = replay_ ? &replay_->start : data_->start.mp ? &*data_->start.mp : nullptr;
    return m ? m->dayNight : game::kDayNightOff;
}

bool Session::touchGroupUsed(int grp) const { return groups_.used(*world_, playerSide_, grp); }

// ---- Phone layout (render/phone_hud.hpp, docs/ios.md "Phone layout") ----

bool Session::phoneWanted(int ptW, int ptH) const {
    if (classicUi() || cfg_.split) return false;
    switch (settings_.touchLayout) {
    case Settings::TouchLayout::Phone: return true;
    case Settings::TouchLayout::Tablet: return false;
    case Settings::TouchLayout::Tv: return false;
    case Settings::TouchLayout::Auto: break;
    }
    if (settings_.tvLayout()) return false;  // (Auto on a TV)
    return kTouchPlatform && (isPhoneDevice() || std::min(ptW, ptH) < 500);
}

float Session::phoneIconPx() const {
    const auto z = settings_.phoneUiSize;
    return std::round((z == Settings::PhoneUiSize::Tiny ? 22.0f : z == Settings::PhoneUiSize::Normal ? 30.0f : 26.0f) * ppp_);
}

void Session::layoutPhone(int ptW, int ptH) {
    // The drawer is the Sidebar's 160-pixel column at a scale that follows the UI size.
    const auto z = settings_.phoneUiSize;
    const float k = z == Settings::PhoneUiSize::Tiny ? 1.15f : z == Settings::PhoneUiSize::Normal ? 1.45f : 1.3f;
    skin_->setScale(k * ppp_);
    viewW_ = outW_;  // the battlefield is the whole screen
    viewH_ = outH_;
    drawW_ = outW_;
    const auto pt = settings_.panelTransparency;
    const float opacity = pt == Settings::PanelTransparency::Medium ? 0.4f : pt == Settings::PanelTransparency::Light ? 0.65f : 1.0f;
    skin_->setPanelOpacity(opacity, opacity >= 1.0f ? 1.0f : opacity + 0.05f);
    // Safe area (notch / Dynamic Island / home indicator), window points -> output pixels.
    // SDL's safe area is in window coordinates (windowToPixels: = points except on Android, where they are pixels).
    SDL_Rect sa{0, 0, ptW, ptH};
    SDL_FPoint saScale{ppp_, ppp_};
    if (SDL_Window* win = SDL_GetRenderWindow(r_); win && SDL_GetWindowSafeArea(win, &sa) && sa.w > 0 && sa.h > 0)
        saScale = windowToFrame(win);
    else
        sa = SDL_Rect{0, 0, ptW, ptH};
    if (stereoPointer()) {  // stereo: the whole logical frame (a notch inset does not map onto both eye pictures)
        sa = SDL_Rect{0, 0, ptW, ptH};
        saScale = SDL_FPoint{ppp_, ppp_};
    }
    if (cfg_.safeInsets) {
        const auto& in = *cfg_.safeInsets;
        sa = SDL_Rect{int(in[0]), int(in[1]), std::max(1, ptW - int(in[0] + in[2])), std::max(1, ptH - int(in[1] + in[3]))};
        saScale = SDL_FPoint{ppp_, ppp_};
    }
    safe_ = SDL_FRect{sa.x * saScale.x, sa.y * saScale.y, sa.w * saScale.x, sa.h * saScale.y};
    render::PhoneHud::Params p;
    p.outW = outW_;
    p.outH = outH_;
    p.ppp = ppp_;
    p.safe = safe_;
    p.iconPt = phoneIconPx() / ppp_;
    p.maxQuick = z == Settings::PhoneUiSize::Normal ? 5 : 6;
    p.hidden = phoneHidden_;
    p.drawerOpen = phoneDrawer_ && !phoneHidden_;
    p.radarMode = phoneRadar_;
    p.radarActive = world_->radarActive(playerSide_);
    p.radarNavigate = minimapNavigate();
    p.mapW = data_->scenario.width;
    p.mapH = data_->scenario.height;
    p.drawerW = skin_->px(160);
    p.pinned = quickPins_;
    p.counts = &quickCounts_;
    p.cursorMode = cursorMode_;
    p.placing = touchPlacing();
    p.freezeOrder = !quickResort_ && SDL_GetTicksNS() - hudActiveNs_ < 4'000'000'000ull;
    quickResort_ = false;
    hud_->layout(p, *world_, playerSide_);
    minimapArea_ = hud_->radarRect();
    if (minimapArea_.w > 0 && !minimap_->large()) minimapArea_ = minimap_->placement(minimapArea_, settings_.detailedMinimap && !classicPeek());  // the frame hugs the map
}

float Session::phoneAlpha() const {
    constexpr float kIdle = 0.5f;  // semi-transparent, fading further after 4 s without input
    if (hudIdleForced_) return kIdle;
    if (hudAwakeForced_) return 1.0f;
    const double idle = double(SDL_GetTicksNS() - hudActiveNs_) / 1e9;
    if (idle < 4) return 1.0f;
    if (idle > 5) return kIdle;
    return 1.0f - (1.0f - kIdle) * float(idle - 4);
}

render::UiSkin* Session::phoneSkin() const { return phone_ ? skin_.get() : nullptr; }

void Session::touchActivity() {
    hudActiveNs_ = SDL_GetTicksNS();
    hudIdleForced_ = false;
}

int Session::touchQuickType(float x, float y) const { return phone_ && !phoneHidden_ ? hud_->quickTypeAt(x, y) : -1; }

bool Session::touchQuickPinned(int type) const { return std::find(quickPins_.begin(), quickPins_.end(), type) != quickPins_.end(); }

void Session::touchTogglePin(int type) {
    if (type < 0) return;
    if (const auto f = std::find(quickPins_.begin(), quickPins_.end(), type); f != quickPins_.end()) quickPins_.erase(f);
    else quickPins_.push_back(type);
    quickResort_ = true;  // pins apply at once
    saveQuickBuild();
}

void Session::saveQuickBuild() {
    std::string pins, counts;
    for (int t : quickPins_) pins += (pins.empty() ? "" : ",") + std::to_string(t);
    for (const auto& [t, n] : quickCounts_) counts += (counts.empty() ? "" : ",") + std::to_string(t) + ":" + std::to_string(n);
    settings_.quickBuildPins = pins;
    settings_.quickBuildCounts = counts;
}

bool Session::touchSwipe(float x0, float y0, float dx, float dy) {
    if (!phone_ || phoneHidden_ || std::abs(dx) < 24 * ppp_ || std::abs(dx) < std::abs(dy)) return false;
    if (!phoneDrawer_ && dx < 0 && hud_->onDrawerTab(x0, y0)) {
        phoneDrawer_ = true;
        phoneReopen_ = false;
        return true;
    }
    if (phoneDrawer_ && dx > 0 && (hud_->inDrawer(x0, y0) || hud_->onDrawerTab(x0, y0))) {
        phoneDrawer_ = false;
        phoneReopen_ = false;
        return true;
    }
    return false;
}

bool Session::sidebarLive(float x, float y) const { return (!phone_ || hud_->inDrawer(x, y)) && sidebar_->contains(x, y); }

void Session::phoneSidebarAction(int kind) {
    // The drawer covers the right part of the map: it closes while a building is being placed
    // (and comes back afterwards) and when a palace weapon / air strike wants its target.
    if (kind == render::SidebarAction::BeginPlacement && phoneDrawer_) {
        phoneDrawer_ = false;
        phoneReopen_ = true;
    } else if (kind == render::SidebarAction::TargetWeapon) {
        phoneDrawer_ = false;
    }
}

bool Session::phoneMouseDown(float x, float y, int button, BuildInput input) {
    using A = render::PhoneHudAction;
    const A a = hud_->hit(x, y, button);
    game::World& world = *world_;
    const int side = playerSide_;
    const bool ended = myEndState() != game::GameEnd::None;
    switch (a.kind) {
    case A::None: return false;
    case A::Absorb: break;
    case A::Menu:
        if (!ended) setPaused(true);
        break;
    case A::CancelMode:
        if (cheatMenu_ && cheatMenu_->placing()) cheatMenu_->cancelPlacing();
        else if (placingType_ >= 0) placingType_ = -1;
        else cursorMode_ = 0;
        break;
    case A::HideUi: phoneHidden_ = true; break;
    case A::ShowUi: phoneHidden_ = false; break;
    case A::Radar: phoneRadar_ = (phoneRadar_ + 1) % 3; break;
    case A::Drawer:
        phoneDrawer_ = !phoneDrawer_;
        phoneReopen_ = false;
        break;
    case A::BuildUnit: unitIconClick(a.type, false, game::kNoIndex, input); break;
    case A::CancelUnit: unitIconClick(a.type, true, game::kNoIndex, input); break;
    case A::Special: {
        // As the sidebar's palace icons: launched when charged; the air strike / Death Hand pick a target.
        const int beh = world.rules().templates->bin.units[a.type].specialBehavior;
        if (!world.unitQueueFor(side, a.type, world.selectedProducer(side, a.type)).ready) break;
        if (game::palacePowerTargets(beh)) {
            cursorMode_ = beh == game::behaviour::kOrnithopter ? 4 : 5;
            weaponBehaviour_ = beh;
            placingType_ = -1;
            phoneDrawer_ = false;
        } else if (game::isPalacePower(beh)) {
            world.orderSpecialWeapon(side, beh);
        }
        break;
    }
    case A::Repair:
    case A::Sell: {
        const int mode = a.kind == A::Repair ? 2 : 3;
        cursorMode_ = cursorMode_ == mode ? 0 : mode;
        placingType_ = -1;
        if (cursorMode_) phoneDrawer_ = false;  // the buildings are on the map (the chip cancels the mode)
        break;
    }
    case A::Guard:
        if (world.orderGuardSelected(side)) mentatSpeech("GUARDING", false);
        break;
    case A::Retreat:
        if (world.orderRetreatSelected(side)) mentatSpeech("RETREAT", false);
        break;
    case A::Upgrades:
        if (!world.upgradableBuildings(side).empty() || world.upgradeQueue(side).active) sidebar_->showUpgrades(true);
        break;
    case A::Starport:
        if (world.starportOpen(side)) sidebar_->showStarport(true);
        break;
    }
    return true;
}

// Mouse hover uses the same drawn-to-world conversion as selection.
// A single selection is the equivalent on a touch screen or gamepad.
void Session::veteranInfo(const game::Unit* hover, float messageBottom) {
    const auto& w = *world_;
    const bool docked = phone_ || touchInput_ || gamepadInput_;
    if (paused_ || classicPeek() || phoneHidden() || (phone_ && phoneDrawer_) ||
        cursorMode_ || touchPlacing() || dragging_ || middleDrag_) {
        veteranFocus_ = -1;
        return;
    }
    const game::Unit* focus = hover;
    if (docked) {
        focus = nullptr;
        const auto& side = w.sides()[playerSide_];
        for (int i = side.firstUnit; i >= 0; i = side.nextObject(i)) {
            const auto& u = side.units[i];
            if (!u.selected || !render::unitSelectable(w, u)) continue;
            if (focus) { veteranFocus_ = -1; return; }
            focus = &u;
        }
    }
    if (!focus || focus->side != playerSide_ || !render::unitSelectable(w, *focus) || !w.veteranStep(*focus)) {
        veteranFocus_ = -1;
        return;
    }
    const auto now = SDL_GetTicks();
    if (veteranFocus_ != focus->index || veteranBorn_ != focus->bornTick) {
        veteranFocus_ = focus->index;
        veteranBorn_ = focus->bornTick;
        veteranSince_ = now;
    }
    // Avoid flashing cards as a mouse crosses a formation.
    if (!docked && now - veteranSince_ < 300) return;
    const float pad = skin_->px(6);
    const float top = std::max(phone_ ? hud_->barBottom() : command_->topBarH(), messageBottom) + pad;
    SDL_FRect area{hudBounds_.left + pad, top, float(panelX_ - hudBounds_.left) - 2 * pad, float(viewH_) - top - pad};
    if (phone_) {
        const auto radar = hud_->radarRect();
        area.x = std::max(safe_.x + pad, radar.x + radar.w + pad);
        area.w = safe_.x + safe_.w - pad - area.x;
        area.h = safe_.y + safe_.h - top - pad;
    }
    render::drawVeteranCard(r_, *skin_, w, *focus, sidebar_->unitName(w, focus->type), area, mouseX_, mouseY_, docked);
}

void Session::renderPhoneUi(game::World& world) {
    const int side = playerSide_;
    if (phoneReopen_ && placingType_ < 0) {  // placed or cancelled: the drawer comes back
        phoneDrawer_ = true;
        phoneReopen_ = false;
        layout();
    }
    const float a = phoneAlpha();
    // The radar: small, see-through, always on with a working radar (World::radarActive); without one,
    // Minimap without radar: Navigate keeps the box black with the camera rectangle (taps / drags move the view).
    if (minimapArea_.w > 0) {
        updateMinimap(world, side, !radarOn());  // radar off (Minimap without radar: Navigate): black
        const float ra = (phoneRadar_ == 1 ? 0.72f : 0.52f) * (0.6f + 0.4f * a);
        skin_->fill(minimapArea_, render::Colour{0, 0, 0, Uint8(80 * ra)});
        std::vector<SDL_FPoint> footprint;
        // Phone layout already fitted this frame. Keep the same tap area on
        // Navigate's black screen, including the frame when power changes.
        minimap_->draw(minimapArea_, cam_, viewW_, viewH_, ra, false, viewFootprint3D(footprint) ? &footprint : nullptr, true);
        // "Show last enemies"
        drawLastEnemyBlips([&](float x, float y, float& sx, float& sy) { return minimap_->worldToScreen(x, y, sx, sy); }, ppp_);
        drawPartnerMinimap([&](float x, float y, float& sx, float& sy) { return minimap_->worldToScreen(x, y, sx, sy); }, ppp_);
        skin_->outline(minimapArea_, render::Colour{255, 236, 200, Uint8(110 * ra)}, std::max(1.0f, std::round(ppp_)));
        drawRadarTools();
    }
    if (hud_->drawerRect().w > 0) {
        hud_->drawDrawer(world, side, sidebar_->upgradesShown(), sidebar_->starportShown(), mouseX_, mouseY_);
        sidebar_->extendedQueue = ruleExtendedQueue();
        sidebar_->buildTicksPerSecond = ruleTicksPerSecond();
        sidebar_->draw(hud_->sidebarArea(), world, side, mouseX_, mouseY_);
    }
    hud_->draw(world, side, a, ruleExtendedQueue());
    if (!paused_ && myEndState() == game::GameEnd::None && sidebarLive(mouseX_, mouseY_))
        sidebar_->drawTooltip(mouseX_, mouseY_, world, side, float(outW_), float(outH_), true);
}

// D2K_CAMERA_MOVE (recordings, debug): a scripted camera move over the first seconds of the game,
// e.g. "secs=8,yaw=-30:30,tilt=40:55,zoom=2:2.6,at=10:9:14:12" (wait=S: start after S seconds) - each key optional, from:to eased
// (smoothstep); at = view centre in cells (x0:y0:x1:y1); zoom is ignored by Graphics: Original.
// tour=x0:y0:x1:y1:x2:y2...: the view centre goes from point to point at one even speed; hops=... the same
// points, but it jumps from one to the next, as a click on the minimap does (both: tools/perf/measure.py).
void Session::applyCameraMove(double dt) {
    static const struct Move {
        bool on = false;
        double secs = 10, wait = 0;
        bool yaw = false, tilt = false, zoom = false, at = false;
        float yaw0 = 0, yaw1 = 0, tilt0 = 0, tilt1 = 0, zoom0 = 1, zoom1 = 1, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        std::vector<std::pair<float, float>> tour;
        float length = 0;  // of the tour, in cells
        bool hops = false;
    } mv = [] {
        Move m;
        const char* e = std::getenv("D2K_CAMERA_MOVE");
        if (!e) return m;
        m.on = true;
        std::string s = e;
        std::size_t p = 0;
        while (p < s.size()) {
            std::size_t q = s.find(',', p);
            if (q == std::string::npos) q = s.size();
            const std::string kv = s.substr(p, q - p);
            p = q + 1;
            const std::size_t eq = kv.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
            float a = 0, b = 0, c = 0, d = 0;
            if (k == "secs") m.secs = std::max(0.01, std::atof(v.c_str()));
            else if (k == "wait") m.wait = std::max(0.0, std::atof(v.c_str()));
            else if (k == "yaw" && std::sscanf(v.c_str(), "%f:%f", &a, &b) == 2) { m.yaw = true; m.yaw0 = a; m.yaw1 = b; }
            else if (k == "tilt" && std::sscanf(v.c_str(), "%f:%f", &a, &b) == 2) { m.tilt = true; m.tilt0 = a; m.tilt1 = b; }
            else if (k == "zoom" && std::sscanf(v.c_str(), "%f:%f", &a, &b) == 2) { m.zoom = true; m.zoom0 = a; m.zoom1 = b; }
            else if (k == "at" && std::sscanf(v.c_str(), "%f:%f:%f:%f", &a, &b, &c, &d) == 4) {
                m.at = true; m.x0 = a; m.y0 = b; m.x1 = c; m.y1 = d;
            } else if (k == "tour" || k == "hops") {
                m.hops = k == "hops";
                std::stringstream ss(v);
                for (char colon = 0; ss >> a >> colon >> b; ss >> colon) {
                    if (!m.tour.empty()) m.length += std::hypot(a - m.tour.back().first, b - m.tour.back().second);
                    m.tour.emplace_back(a, b);
                }
            }
        }
        SDL_Log("D2K_CAMERA_MOVE: %s", e);
        return m;
    }();
    if (!mv.on) return;
    cameraMoveT_ += dt;
    if (cameraMoveT_ < mv.wait) return;  // wait=S: the camera stays as it starts for S seconds
    const float t = float(std::clamp((cameraMoveT_ - mv.wait) / mv.secs, 0.0, 1.0)), u = t * t * (3 - 2 * t);
    auto lerp = [u](float a, float b) { return a + (b - a) * u; };
    if (mv.yaw) camYaw_ = render3d::radians(lerp(mv.yaw0, mv.yaw1));
    if (mv.tilt) { camTilt_ = render3d::radians(std::clamp(lerp(mv.tilt0, mv.tilt1), 0.0f, 66.0f)); tiltAbsolute_ = true; }
    const float cx = cam_.x + viewW_ / (2 * cam_.zoom), cy = cam_.y + viewH_ / (2 * cam_.zoom);
    if (mv.zoom && !classicUi()) cam_.zoom = lerp(mv.zoom0, mv.zoom1) * ppp_;
    float nx = mv.at ? lerp(mv.x0, mv.x1) * 32.0f : cx, ny = mv.at ? lerp(mv.y0, mv.y1) * 32.0f : cy;
    if (mv.hops && !mv.tour.empty()) {
        const auto [x, y] = mv.tour[std::min(mv.tour.size() - 1, std::size_t(t * float(mv.tour.size())))];
        nx = x * 32.0f;
        ny = y * 32.0f;
    } else if (mv.tour.size() > 1) {
        float left = t * mv.length;
        for (std::size_t i = 1; i < mv.tour.size(); ++i) {
            const auto [ax, ay] = mv.tour[i - 1];
            const auto [bx, by] = mv.tour[i];
            const float leg = std::hypot(bx - ax, by - ay);
            const float f = leg > 0 ? std::min(1.0f, left / leg) : 1.0f;
            nx = (ax + (bx - ax) * f) * 32.0f;
            ny = (ay + (by - ay) * f) * 32.0f;
            if (left <= leg) break;
            left -= leg;
        }
    }
    cam_.x = nx - viewW_ / (2 * cam_.zoom);
    cam_.y = ny - viewH_ / (2 * cam_.zoom);
}

// D2K_DEMO_CLICKS (recordings, debug): scripted mouse clicks through handleEvent, e.g.
// "0.5:L:400:300;1.2:R:900:120:ctrl" = seconds since the game started : L / R : output-pixel
// position : optional ctrl / alt / shift / amove (amove: the attack-move key, as if A was
// pressed just before) / dbl (the second click of a double-click: SDL's clicks = 2). Each is a press and a release at the same point.
void Session::applyDemoClicks(double dt) {
    struct Click { double t; int button; float x, y; SDL_Keymod mod; bool attackMove; Uint8 clicks; };
    static std::vector<Click> clicks = [] {
        std::vector<Click> v;
        const char* e = std::getenv("D2K_DEMO_CLICKS");
        if (!e) return v;
        std::stringstream ss(e);
        std::string item;
        while (std::getline(ss, item, ';')) {
            double t = 0;
            char b = 'L';
            float x = 0, y = 0;
            char mods[32] = {};
            const int n = std::sscanf(item.c_str(), "%lf:%c:%f:%f:%31s", &t, &b, &x, &y, mods);
            if (n < 4) continue;
            SDL_Keymod m = SDL_KMOD_NONE;
            const std::string ms = n == 5 ? mods : "";
            if (ms.find("ctrl") != std::string::npos) m |= SDL_KMOD_LCTRL;
            if (ms.find("alt") != std::string::npos) m |= SDL_KMOD_LALT;
            if (ms.find("shift") != std::string::npos) m |= SDL_KMOD_LSHIFT;
            v.push_back({t, b == 'R' ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT, x, y, m, ms.find("amove") != std::string::npos,
                         Uint8(ms.find("dbl") != std::string::npos ? 2 : 1)});
        }
        SDL_Log("D2K_DEMO_CLICKS: %d clicks", int(v.size()));
        return v;
    }();
    if (clicks.empty()) return;
    const double before = demoClickT_;
    demoClickT_ += dt;
    for (const Click& c : clicks) {
        if (!(c.t >= before && c.t < demoClickT_)) continue;
        const SDL_Keymod old = SDL_GetModState();
        SDL_SetModState(c.mod);
        SDL_Event ev{};
        ev.type = SDL_EVENT_MOUSE_MOTION;
        ev.motion.x = c.x;
        ev.motion.y = c.y;
        handleEvent(ev);
        ev = {};
        if (c.attackMove && ruleAttackMove()) attackMoveArmed_ = true;
        ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        ev.button.button = Uint8(c.button);
        ev.button.down = true;
        ev.button.clicks = c.clicks;
        ev.button.x = c.x;
        ev.button.y = c.y;
        handleEvent(ev);
        ev.type = SDL_EVENT_MOUSE_BUTTON_UP;
        ev.button.down = false;
        handleEvent(ev);
        SDL_SetModState(old);
    }
}

void Session::update() {
    if (restartPending_) {  // requestRestart(): between frames
        restart();
        // D2K_TEST_RESTART: the pointer over the battlefield right away, before any frame is drawn with the new
        // World (the 3D picking once read the freed one here: Renderer3D::forgetWorld).
        if (std::getenv("D2K_TEST_RESTART")) {
            // No frame of the new world has been drawn yet. Effects left
            // here include long-lived blast marks on the previous ground.
            const int fx = mapRenderer_ ? mapRenderer_->effectParticles() : 0;
            const int cine = r3d_ ? r3d_->lastCinematicParticles() : 0;
            if (fx || cine) SDL_Log("Restart left old effects (2D %d, 3D %d)", fx, cine);
            for (int i = 1; i < 8; ++i)
                for (int j = 1; j < 8; ++j) cursorAt(float(viewW_) * float(i) / 8.0f, float(viewH_) * float(j) / 8.0f);
        }
    }
    updateStartNs_ = SDL_GetTicksNS();
    syncGraphics();
    layout();
    // The armed attack-move ends with the selection, a menu, or the rule going off.
    if (attackMoveArmed_ && (paused_ || cheatsOpen_ || !attackMoveAllowed() || !anyUnitSelected())) attackMoveArmed_ = false;
    // The armed rally point (touch / gamepad) ends the same way: the factory deselected, units selected, the option off.
    if (rallyArmed_ && (paused_ || cheatsOpen_ || !settings_.rallyPoints || selectedRallyFactory(*world_, playerSide_) < 0))
        rallyArmed_ = false;
    // Placement mode ends when the finished building is gone from the queue: in co-op the partner shares the side's
    // queue and may place (or cancel) it first; the World already refuses a second placement, but the footprint stayed
    // on the cursor (a co-op stream, 2026-12-09).
    if (placingType_ >= 0 && world_ && !placeForced_) {
        const auto q = world_->buildingQueue(playerSide_);
        const auto& icons = world_->sides()[playerSide_].buildingIcons;
        if (world_->onSite() ? std::find(icons.begin(), icons.end(), placingType_) == icons.end()
                             : !q.active || !q.ready || q.type != placingType_) placingType_ = -1;
    }
    if (placingType_ < 0 || paused_) wallDrag_ = false;
    if (world_ && !world_->multiplayer()) {  // (multiplayer: lobby rules, kept by the World)
        world_->rallyPointsEnabled = settings_.rallyPoints;  // "Factory rally points" (not original)
        // "Order limit" (not original): applies to the next order at once.
        world_->setOrderUnitLimit(settings_.unlimitedOrders ? 0 : game::kOrderUnitsOriginal);
    }
    const Uint64 now = SDL_GetTicksNS();
    // Long stalls (window drag, breakpoints) are not caught up.
    const double dt = fixedStep_ > 0 ? fixedStep_ : std::min(0.25, double(now - last_) / 1e9);
    last_ = now;
    if (render::FrameProbe::get().on) render::FrameProbe::get().add("dt", Uint64(dt * 1e9) + 1);
    if (out_->ok() && (!cfg_.split || cfg_.splitPlayer == 0)) speech().update(*out_, sfxVolume());  // FUN_0046faa0: next queued speech
    if (cfg_.split) {
        tacticalPaused_ = cfg_.split->tacticalBy >= 0;
        if (myEndState() != game::GameEnd::None) {
            if (cfg_.split->bothEnded() && !std::exchange(endBoth_, true)) endClock_ = 0;
            if (!cfg_.split->stopped()) endClock_ += dt;  // (a menu or a missing gamepad does not use up the banner's time)
        }
        if (cfg_.split->stopped()) return;  // the menu or a missing gamepad stops both halves, this camera too
    }
    if (paused_) {
        if (net_) stepSimulation(dt);  // a network game runs on behind the local pause menu
        return;
    }
    const GameData& g = *data_;
    const bool* keys = keyboard(nullptr);
    // ScrollRate px per original frame, scaled to real time (0x4433a0 scrolls by ScrollRate per
    // frame when the cursor touches a screen edge (fullscreen) or a scroll key is held).
    // Original UI: ScrollRate is in game pixels (= world pixels at its 1:1 scale), so the integer
    // display scale must not slow the scroll down; Enhanced keeps screen pixels at any zoom.
    const float rate = settings_.scrollPixelsPerSecond() / (classicUi() ? 1.0f : cam_.zoom / ppp_);  // world px / s
    const float speed = rate * float(dt);
    auto space = spaceMouse_.step(dt, settings_.spaceMouseSpeed, settings_.spaceMouseInvertZoom, smoothCam());
    if (!view3d()) space.yaw = space.tilt = 0;
    if (classicUi()) space.zoomFactor = 1;
    // Fullscreen edge scrolling against the display edges (platform/pointer.hpp): also works
    // with the pointer in the notch / menu-bar band above the content area. A parked
    // pointer at an edge should not fight the SpaceMouse while it moves the view.
    ScreenEdges se;
    const bool edges = !gamepadInput_ && !space.moving() && !(cfg_.split && cfg_.splitPlayer != 0) && ping_.source == PingSource::None && !allyOrdersOpen() && screenEdges(SDL_GetRenderWindow(r_), se, settings_.fullscreen, devicePointer_);  // (gamepad: its own)
    applyDemoInput(dt);  // D2K_DEMO_INPUT (recordings): wheel / held arrows / drags
    // The scroll keys (keybindings.cpp: the arrows, or W A S D with that preset); not while typing a chat line.
    int nScrollKeys = 0;
    keyboard(&nScrollKeys);
    const KeyContext skc = keyContext();
    auto scrollKey = [&](KeyAction a) { return !chatOpen_ && !allyOrdersOpen() && actionHeld(a, keys, nScrollKeys, skc); };
    const bool kl = scrollKey(KeyAction::ScrollLeft) || (demoKeys_ & 1), kr = scrollKey(KeyAction::ScrollRight) || (demoKeys_ & 2);
    const bool ku = scrollKey(KeyAction::ScrollUp) || (demoKeys_ & 4), kd = scrollKey(KeyAction::ScrollDown) || (demoKeys_ & 8);
    const bool el = edges && se.left, er = edges && se.right, eu = edges && se.up, ed = edges && se.down;
    const float wantX = ((kr || er) ? 1.0f : 0.0f) - ((kl || el) ? 1.0f : 0.0f), wantY = ((kd || ed) ? 1.0f : 0.0f) - ((ku || eu) ? 1.0f : 0.0f);
    if (space.moving()) {
        camSmooth_.cancelGlide();
        if (space.right != 0 || space.down != 0) panView(space.right * rate, space.down * rate, true);
        if (space.zoomFactor != 1) {
            camSmooth_.cancelZoom();
            setCentredZoom(std::clamp(cam_.zoom * space.zoomFactor, minZoom(), render::maxZoom(use3d()) * ppp_));
        }
    }
    if (smoothCam()) {
        applyCameraSmoothing(dt, wantX * rate, wantY * rate);
    } else {
        camSmooth_.reset();
        panView(wantX * speed, wantY * speed, true);
    }
    // "Drag scrolling: Push" (Settings::dragScroll; not original; C&C style): while the right button is held past the drag
    // threshold the view scrolls toward the pointer's offset from the press point, faster the farther it is (outside a
    // small dead zone); the scroll speed setting scales it.
    if (pushDragScroll() && dragging_ && rightMoved_) {
        const float tol = 6.0f * std::max(1.0f, pixelsPerPoint(r_));
        const float ox = mouseX_ - rightPressX_, oy = mouseY_ - rightPressY_, d = std::hypot(ox, oy);
        if (d > tol) {
            const float k = render::pushScrollSpeed(d - tol, ppp_, float(settings_.scrollRate)) / d;  // screen px / s per px
            panView(ox * k * float(dt) / cam_.zoom, oy * k * float(dt) / cam_.zoom, true);
        }
    }
    applyCameraMove(dt);  // D2K_CAMERA_MOVE (recordings)
    applyDemoClicks(dt);  // D2K_DEMO_CLICKS (recordings)
    if (r3d_) {  // 3D: turn / tilt keys (keybindings.cpp; Smooth camera: the rates ease in / out)
        const float fdt = float(dt);
        // (not while typing a chat line / on the cheats page)
        int nKeys = 0;
        keyboard(&nKeys);
        const KeyContext kc = keyContext();
        const bool typing = chatOpen_ || cheatsOpen_;
        auto held = [&](KeyAction a) { return !typing && actionHeld(a, keys, nKeys, kc); };
        const float turn = (held(KeyAction::TurnRight) ? 1.6f : 0.0f) - (held(KeyAction::TurnLeft) ? 1.6f : 0.0f);
        const float tilt = (held(KeyAction::TiltDown) ? 0.8f : 0.0f) - (held(KeyAction::TiltUp) ? 0.8f : 0.0f);
        camYaw_ += space.yaw + (smoothCam() ? camSmooth_.turn(turn, fdt) : turn * fdt);
        camTilt_ = clampManualTilt(camTilt_ + space.tilt + (smoothCam() ? camSmooth_.tilt(tilt, fdt) : tilt * fdt));
        r3d_->constrainPose(camYaw_, camTilt_);  // sprites: north up, modest tilt (docs/3d-mode.md)
    }
    enforceZoomLimit();  // Zoom-out limit (Settings::zoomLimit): before the edge clamp below
    render::PanRange rx, ry;
    if (view3d()) {
        camera3dCentreRange(rx, ry);
        const float hw = viewW_ / (2 * cam_.zoom), hh = viewH_ / (2 * cam_.zoom);
        // Clamp the requested centre once. Re-projecting the previous frame here
        // would pull a new target back when zooming or turning near the map edge.
        cam_.x = std::clamp(cam_.x + hw, rx.lo, rx.hi) - hw;
        cam_.y = std::clamp(cam_.y + hh, ry.lo, ry.hi) - hh;
        // Judged with the pose asked for, not the one last drawn, so zooming and turning never pull the target back.
        if (settings_.sandstormShroud()) {
            const float mw = g.scenario.width * 32.0f, mh = g.scenario.height * 32.0f, drawnHalfW = drawW_ / (2 * cam_.zoom);
            render3d::Camera3D probe;
            probe.setViewport(drawW_, viewH_);
            const float tilt = std::clamp(camTilt_ + tiltZoomDelta(), render3d::Camera3D::kMinTilt, maxShownTilt());
            float cx = cam_.x + hw, cy = cam_.y + hh;
            render::holdWhole(cx, cy, mw / 2, mh / 2, [&](float x, float y) {
                probe.update({x - hw + drawnHalfW, y, cam_.zoom, camYaw_, tilt}, 0, 0, true);
                for (int i = 0; i < 4; ++i) {
                    float sx = 0, sy = 0;
                    if (!probe.project({(i & 1) ? mw : 0.0f, 0, (i & 2) ? mh : 0.0f}, sx, sy) || sx < 0 || sy < 0 || sx > viewW_ || sy > viewH_) return false;
                }
                return true;
            });
            cam_.x = cx - hw;
            cam_.y = cy - hh;
        }
    } else {
        const float bx = cam_.x, by = cam_.y;
        clampCamera(cam_, g.scenario, panWidth2D(), viewH_, cameraBeyond());
        if (cam_.x != bx) camSmooth_.stopX();
        if (cam_.y != by) camSmooth_.stopY();
    }
    // Scroll arrows (0x4433a0): the screen edge (fullscreen, or the window's inner edge), the scroll keys;
    // the crossed-out arrow when the view is already at that edge.
    {
        scrollDy_ = (ed || kd) ? 1 : (eu || ku) ? -1 : 0;
        scrollDx_ = (er || kr) ? 1 : (el || kl) ? -1 : 0;
        if (view3d()) {
            // The scroll arrows follow screen axes, just like panView().
            const float yaw = view3d()->camera().pose().yaw, c = std::cos(yaw), s = std::sin(yaw);
            const float cx = cam_.x + viewW_ / (2 * cam_.zoom), cy = cam_.y + viewH_ / (2 * cam_.zoom);
            auto blocked = [&](float dx, float dy) {
                float x, y;
                render::slidePan(dx, dy, cx, cy, rx, ry, false, x, y);
                return std::abs(x) < 0.001f && std::abs(y) < 0.001f;
            };
            scrollBlockedX_ = scrollDx_ && blocked(c * scrollDx_, s * scrollDx_);
            scrollBlockedY_ = scrollDy_ && blocked(-s * scrollDy_, c * scrollDy_);
        } else {
            float minX, maxX, minY, maxY;
            cameraRange(g.scenario.width * 32.0f, panWidth2D() / cam_.zoom, cameraBeyond(), minX, maxX);
            cameraRange(g.scenario.height * 32.0f, viewH_ / cam_.zoom, cameraBeyond(), minY, maxY);
            scrollBlockedX_ = scrollDx_ > 0 ? cam_.x >= maxX : cam_.x <= minX;
            scrollBlockedY_ = scrollDy_ > 0 ? cam_.y >= maxY : cam_.y <= minY;
        }
    }

    // Tactical pause (not original): the camera above keeps moving, the simulation holds - no tick,
    // and the accumulator (the interpolation phase, the effect / lighting clocks) keeps its value.
    if (tacticalPaused_ && !tacticalPauseAvailable() && !cfg_.split) tacticalPaused_ = false;  // turned off / the game ended
    if (tacticalPaused_) return;

    stepSimulation(dt);
}

// The model ticks owed for `dt` seconds. Networked (Phase B): the local orders go into the
// lockstep and a tick runs only when every player's orders for it are here; the frame keeps
// drawing while it waits.
void Session::stepSimulation(double dt) {
    if (cfg_.split) cfg_.split->view[std::size_t(cfg_.splitPlayer)] = soundView();
    if (cfg_.split) return;  // (SplitScreen owns the clock: splitTick)
    game::World& world = *world_;
    net::NetSession* ns = net_ ? net_->session.get() : nullptr;
    const std::uint64_t nowMs = SDL_GetTicks();
    if (ns) {
        ns->poll(nowMs);
        ns->collect(world);
    }
    // Fixed-timestep simulation at the GameSpeed tick rate (RecalcModelRate 0x45b610 spreads
    // that many ticks evenly over each second of frames).
    // A network game paces itself: a little slower when this machine runs ahead of the slowest peer (no stop-and-go).
    // A replay runs at the viewer's speed.
    if (!awards_.started) beginAwards();
    tickAccumulator_ += dt * ruleTicksPerSecond() * (ns ? ns->paceFactor(nowMs) : 1.0) * (replayPlayer_ ? replaySpeedFactor() : 1.0);
    for (int n = 0; tickAccumulator_ >= 1.0 && n < (replayPlayer_ ? 80 : 10); ++n) {
        if (replayPlayer_ && replayPlayer_->done(world)) {
            tickAccumulator_ = 0;
            break;
        }
        if (ns && !ns->canTick(world)) {
            tickAccumulator_ = std::min(tickAccumulator_, 1.5);  // waiting: at most a one-tick catch-up afterwards, no burst
            break;
        }
        simulateTick(world);
        tickAccumulator_ -= 1.0;
    }
    coopFrame();
    updatePartners();
    if (ns) {
        ns->flush(nowMs);
        netEvents();  // (a stamped save is written here, before the next tick)
        updateEndMovie(*ns);
        if (ns->canTick(world) || ns->state() != net::NetSession::State::Running) {
            if (tickAccumulator_ >= 1.0) tickAccumulator_ -= std::floor(tickAccumulator_);
        }
        return;
    }
    if (tickAccumulator_ >= 1.0) tickAccumulator_ -= std::floor(tickAccumulator_);  // fell behind: drop
}

// One tick: the motion snapshot, the orders and the model, messages, viewport / music requests, the sounds.
void Session::simulateTick(game::World& world) {
    const GameData& g = *data_;
    net::NetSession* ns = net_ ? net_->session.get() : nullptr;
    motion_.beforeTick(world);
    if (cfg_.vfxDemo)
        vfxDemoTick(world, cfg_.at ? cfg_.at->first * 32 : world.width() * 16, cfg_.at ? cfg_.at->second * 32 : world.height() * 16);
    {
        render::FrameProbe::Scope ps("tick");
        ++render::FrameProbe::get().ticks;
        if (ns) {
            // D2K_MP_SCRIPT=1 (screenshots / checks of windowed network games): scripted orders for this player's
            // side (the co-op partner script for a second player on a shared side); D2K_MP_PING=T: a ping at tick T.
            static const bool mpScript = std::getenv("D2K_MP_SCRIPT") != nullptr;
            static const int mpPingAt = std::getenv("D2K_MP_PING") ? std::atoi(std::getenv("D2K_MP_PING")) : -1;
            if (mpScript) {
                if (ns->localPlayer() > 0 && ns->start().sideOf(0) == playerSide_) game::coopPartnerOrders(world, playerSide_, world.gameTicks());
                else game::mpScriptedOrders(world, playerSide_, world.gameTicks());
            }
            if (mpPingAt >= 0 && world.gameTicks() == static_cast<std::uint32_t>(mpPingAt)) {
                float wx = 0, wy = 0;
                screenToWorld(viewW_ * 0.5f, viewH_ * 0.45f, wx, wy, false);
                ns->sendPing(int(wx), int(wy));
                netPings_.push_back({wx, wy, ns->localPlayer(), SDL_GetTicks()});
            }
            ns->step(world);
            netRecordOrders();
        } else if (replayPlayer_) {
            (void)world.takeOrders();  // (the viewer's clicks give no orders)
            replayPlayer_->step(world);
        } else {
            if (cfg_.killX >= 0)  // D2K_KILL_AT_TICK=N (check): destroy --kill-building's target at tick N, mid-run
                if (const char* kt = std::getenv("D2K_KILL_AT_TICK"))
                    if (world.gameTicks() == static_cast<std::uint32_t>(std::atoi(kt))) {
                        int ks = -1, ki = -1;
                        if (world.buildingAt(cfg_.killX, cfg_.killY, ks, ki)) {
                            if (std::getenv("D2K_KILL_SELL")) world.orderSellBuilding(ks, ki);  // sell instead of destroy
                            else world.destroyBuilding(world.sides()[ks].buildings[ki], false);
                        }
                        SDL_Log("--kill-building %d %d at tick %d: %s", cfg_.killX, cfg_.killY, std::atoi(kt), ks >= 0 ? "destroyed" : "no building there");
                    }
            spawnAtHook(world);  // D2K_SPAWN_AT (check)
            world.tick();
            autoSaveTick();  // (single player only)
        }
    }
    for (const auto& m : world.messages()) {
        // A mission .ini [Text] entry replaces the string (show-message-event.c).
        const auto custom = g.missionText.find(m.textId);
        const std::string* limit = m.textId == game::kTextReachedUnitLimit ? g.text.findNoCase("ReachedUnitLimit") : nullptr;
        const std::string txt = m.textId == game::kTextReachedUnitLimit
                                    ? (limit ? *limit : std::string("You may not build any more units or buildings at this time."))
                                : custom != g.missionText.end() ? custom->second
                                : m.textId >= 0 && m.textId < int(g.text.entries.size())
                                    ? g.text.entries[m.textId].second
                                    : "(message " + std::to_string(m.textId) + ")";
        messageLog_.push_back({txt, world.gameTicks() + 400});
    }
    world.clearMessages();
    // Community extended events: Change Viewport / Play Music requests.
    if (auto& req = world.extUiRequests(); req.viewport || !req.music.empty()) {
        if (req.viewport) {
            const float vw = viewW_ / cam_.zoom, vh = viewH_ / cam_.zoom;
            cam_.x = req.viewportCentred ? req.viewportX - vw / 2 : float(req.viewportX);
            cam_.y = req.viewportCentred ? req.viewportY - vh / 2 : float(req.viewportY);
            cam_.x = std::clamp(cam_.x, 0.0f, std::max(0.0f, g.scenario.width * 32.0f - vw));
            cam_.y = std::clamp(cam_.y, 0.0f, std::max(0.0f, g.scenario.height * 32.0f - vh));
        }
        if (!req.music.empty()) musicRequest_ = req.music;
        req = {};
    }
    coopAfterTick(world);  // (what the allies gave: session_coop.cpp)
    if (awards_.battle && !awards_.done) observeAwards();
    if (settings_.activeProducerDock() != Settings::ProducerDock::Off)
        producers_.observe(world, playerSide_);
    playSoundEvents(world);
}

// Placement cursor: per footprint cell, the original DATA.R16 markers (Display__DrawPlacementMarkers
// 0x4285c0: buildable / non-buildable stripes) in Original mode, tinted squares in Enhanced.
void Session::drawPlacement(const game::World& world) {
    if (placingType_ < 0 || !inMapColumn(mouseX_, mouseY_) || mouseY_ < 0 || placingWalls()) return;  // (walls: drawWallDrag)
    const GameData& g = *data_;
    const auto [px, py] = placementTile(mouseX_, mouseY_);
    std::array<bool, 16> ok{};
    world.canPlaceBuilding(playerSide_, placingType_, px, py, &ok);
    // Concrete slabs lay their tilesOccupiedSolid cells (2x2 / 3x3); the generic
    // footprint mask is a single tile for them (0x428ca0 passes template +0x594 for both).
    const auto& pt = g.templates.bin.buildings[placingType_];
    const std::uint32_t mask =
        pt.specialBehavior == game::building_behaviour::kConcrete ? pt.tilesOccupiedSolid : pt.tilesOccupiedAll;
    const float camX = classicUi() ? std::floor(cam_.x) : cam_.x, camY = classicUi() ? std::floor(cam_.y) : cam_.y;
    for (int i = 0; i < 16; ++i) {
        if (!((mask >> i) & 1)) continue;
        const float tx = (px + i % 4) * 32.0f, ty = (py + i / 4) * 32.0f;
        if (view3d()) {  // 3D: the cell lying on the terrain
            const SDL_FColor fill = ok[i] ? SDL_FColor{0.24f, 0.86f, 0.35f, 0.35f} : SDL_FColor{0.9f, 0.2f, 0.16f, 0.43f};
            view3d()->fillGroundRect(tx, ty, tx + 32, ty + 32, fill, SDL_FColor{1, 1, 1, 0.47f});
            continue;
        }
        const SDL_FRect rc{std::round((tx - camX) * cam_.zoom), std::round((ty - camY) * cam_.zoom), 32 * cam_.zoom,
                           32 * cam_.zoom};
        if (classicUi()) {
            // _image_placement_marker_buildable (frame 0) / _nonbuildable (frame 1).
            if (const render::Sprite* sp = sprites_->get(ok[i] ? 0 : 1, -1)) SDL_RenderTexture(r_, sp->texture, nullptr, &rc);
            continue;
        }
        if (ok[i]) SDL_SetRenderDrawColor(r_, 60, 220, 90, 90);
        else SDL_SetRenderDrawColor(r_, 230, 50, 40, 110);
        SDL_RenderFillRect(r_, &rc);
        SDL_SetRenderDrawColor(r_, 255, 255, 255, 120);
        SDL_RenderRect(r_, &rc);
    }
}

// Time of day / Modern lighting (docs/enhanced-graphics.md "Lighting"): this frame's light from the
// settings (Cycle: from the game clock, so it is reproducible), the lamps for the view, bloom.
// Enhanced / 3D only; Original graphics and the classic view keep the old light.
// Wildlife (Settings::wildlife; render/wildlife.hpp, docs/enhanced-graphics.md "Wildlife"): render-only animals in
// the Enhanced 2D / 3D views; never touches the World or the game's RNG. Their clock is real time - a mouse hops at
// a mouse's pace at every GameSpeed (the game clock runs three times as fast at GameSpeed 100) - and stands still
// while the battle does (the Esc menu, the tactical pause); recordings step it by their fixed frame time. A load
// or a restart (the game clock jumps back) starts them over.
const render::Wildlife* Session::updateWildlife(const game::World& w, const float view[4], float night, float frameDt) {
    if (!settings_.wildlife || !settings_.enhanced()) {
        wildlife_.reset();
        return nullptr;
    }
    if (!wildlife_) wildlife_ = std::make_unique<render::Wildlife>();
    if (w.gameTicks() < wildTicks_) {
        wildlife_->reset();
        wildClock_ = 0;
    }
    wildTicks_ = w.gameTicks();
    if (!battleHeld()) wildClock_ += double(frameDt);
    render::FrameProbe::Scope ps("wildlifeUpd");
    wildlife_->update(w, wildClock_, view, night, mapRenderer_ ? mapRenderer_->showShroud : true);
    return wildlife_.get();
}

bool Session::prepareLighting(const game::World& w, double& seconds) {
    light_ = render::SceneLight{};
    if (appliedGraphics_ == Settings::Graphics::Original) return false;
    // D2K_CYCLE_START (recordings, debug): game seconds added to the clock of the day / night cycle.
    static const double cycleStart = std::getenv("D2K_CYCLE_START") ? std::atof(std::getenv("D2K_CYCLE_START")) : 0.0;
    // Multiplayer "Sync day/night" (lobby rule): the shared Cycle clock from the game tick, whatever this player's
    // Time of day setting; Lighting stays this player's choice.
    const int synced = syncedDayNight();
    seconds =
        synced ? render::syncedCycleSeconds(synced, w.gameTicks(), tickAccumulator_)
               : (cfg_.presetPreview ? 0.0 : settings_.cyclePhase) + cycleStart + (double(w.gameTicks()) + tickAccumulator_) / 20.0;
    if (!synced) lastCycleSeconds_ = seconds;  // (the shared clock never moves this player's own cycle)
    const bool lite = settings_.deviceProfile == "lite";
    light_ = render::sceneLight(synced ? render::TimeOfDay::Cycle : static_cast<render::TimeOfDay>(settings_.timeOfDay),
                                static_cast<render::LightingStyle>(settings_.lighting), seconds, lite);
    if (light_.identity) return false;
    if (light_.bloom > 0 && !bloom_) bloom_ = std::make_unique<render::Bloom>(r_);
    return true;
}

void Session::prepareLamps(const game::World& w, double seconds, bool threeD, const float view[4]) {
    if (light_.lamps > 0) {
        if (!sceneLights_) sceneLights_ = std::make_unique<render::SceneLights>(r_, data_->viewTemplates());
        // Building types drawn from a redesigned art: a 3D model, or an art-pack frame rendered from one (its own
        // hotspot, docs/enhanced-graphics.md "Alignment"): their lamps come from the model (scene_lights.hpp).
        const auto& T = data_->viewTemplates();
        redesignedTypes_.assign(formats::kMaxBuildingTypes, 0);
        const bool models = threeD && models3d_ && models3d_->active();
        for (int ty = 0; ty < int(T.bin.buildingCount) && ty < formats::kMaxBuildingTypes; ++ty) {
            if (models && models3d_->hasBuildingModel(ty)) {
                // 2 = a 3D model (its build-up band lights the ground at night); 3 = a PS1 disc model: no glow, no lamps
                // (the PS1 has none; the pack's glow rules are for the pack's own models)
                redesignedTypes_[std::size_t(ty)] = models3d_->source() == render3d::ModelRenderer::Source::Ps1 ? 3 : 2;
                continue;
            }
            const int art = T.bin.buildings[ty].buildingArt;
            if (!artPack_ || art < 0 || art >= formats::kMaxBuildingArt) continue;
            const int first = T.buildingArtFirstFrame[art];
            int hx = 0, hy = 0;
            if (artPack_->hotspot(first + 1, hx, hy) || artPack_->hotspot(first, hx, hy)) redesignedTypes_[std::size_t(ty)] = 1;
        }
        // Units the same (a 3D model, or pack frames with their own hotspot): lamps only at the model's fx_light anchors.
        redesignedUnitTypes_.assign(formats::kMaxUnitTypes, 0);
        for (int ty = 0; ty < int(T.bin.unitCount) && ty < formats::kMaxUnitTypes; ++ty) {
            if (models && models3d_->hasUnitModel(ty)) {
                redesignedUnitTypes_[std::size_t(ty)] = 1;
                continue;
            }
            const int art = T.bin.units[ty].unitArt;
            if (!artPack_ || art < 0 || std::size_t(art) >= T.unitArtFirstFrame.size()) continue;
            int hx = 0, hy = 0;
            if (artPack_->hotspot(T.unitArtFirstFrame[std::size_t(art)], hx, hy)) redesignedUnitTypes_[std::size_t(ty)] = 1;
        }
        packAnchors_.setEffects(mapRenderer_->effects());
        sceneLights_->setDropIn(threeD && models3d_ && models3d_->active() ? models3d_.get() : nullptr);
        // Soft headlight beams (docs/enhanced-graphics.md "Headlight beams"): Headlights: Natural with Modern effects in
        // Enhanced 2D, and in 3D with the Reimagined look (3D Classic keeps the older hard-edged warm cones); Warm (the
        // default) = those warm cones everywhere.
        // HIDDEN in 0.0.4: a saved "natural" is ignored; only --headlights natural (development) turns it on.
        sceneLights_->setSoftBeams(settings_.headlights == Settings::Headlights::Natural && settings_.headlightsNaturalDev &&
                                   settings_.effects == Settings::Effects::Modern && (!threeD || settings_.reimagined));
        sceneLights_->update(w, light_, seconds, view, mapRenderer_->showShroud, mapRenderer_->effects(),
                             threeD ? static_cast<const render::EffectAnchors*>(view3d()) : mapRenderer_->packAnchors, &redesignedTypes_,
                             &redesignedUnitTypes_);
    } else if (sceneLights_) {
        sceneLights_->update(w, light_, seconds, view, mapRenderer_->showShroud, nullptr, nullptr);  // clears
    }
}

bool Session::fogOfWarOn() const {
    if (!world_ || !mapRenderer_ || !mapRenderer_->showShroud) return false;  // (no shroud: everything is in sight)
    if (world_->multiplayer()) return (world_->mpRules() & game::mp_rules::kFogOfWar) != 0 || fogDemo_;
    return settings_.fogOfWar || fogDemo_;
}

bool Session::fogHidesAt(int wx, int wy) const {
    if (!fogOfWarOn() || !fog_.ready()) return false;
    const game::World& w = *world_;
    int s = -1, i = -1;
    if (const game::Unit* u = w.unitAt(wx, wy, s, i); u && fog_.hidesUnit(w, *u)) return true;
    if (const game::Building* b = w.buildingAt(wx >> 5, wy >> 5, s, i); b && fog_.hidesBuilding(w, *b)) return true;
    return false;
}

void Session::render(Ui& ui) {
    renderFrame(ui);
    if (render3d::gpuDeviceLost() || recordClean()) return;
    static const bool inputCheckOn = [] { const char* e = std::getenv("D2K_INPUT_CHECK"); return e && *e && *e != '0'; }();
    static const bool onSiteOn = inputCheckOn && std::string_view(std::getenv("D2K_INPUT_CHECK")) == "onsite";
    if (onSiteOn) onSiteInputCheck();
    else if (inputCheckOn) inputCheck();
    // (split screen: no notices over the own open menu)
    if (net_ && !(cfg_.split && paused_ && net_->session->state() == net::NetSession::State::Running)) drawNetOverlay(ui);
    else if (!net_) drawCoopNotices(ui);
    if (net_ && netBoard_) drawNetBoard(ui);
    if (ping_.source != PingSource::None) drawPingWheel(ui);
    if (replay_) drawReplayBar(ui);
    if (allyOrdersOpen()) drawAllyPanel(ui);
    else if (awards_.battle && !paused_) drawAwards(ui);
    if (cfg_.split) {
        const auto& lost = cfg_.split->padLost;
        if (lost[std::size_t(cfg_.splitPlayer)] || (!paused_ && lost[std::size_t(1 - cfg_.splitPlayer)] && cfg_.split->menuOf < 0)) drawPadLost(ui);
        else if (!paused_ && cfg_.split->menuOf >= 0) drawSplitHeld(ui);
    }
}

void Session::renderFrame(Ui& ui) {
    syncGraphics();
    if (modelsJob_.valid()) syncModels();  // setAsyncModels: swap the models in once they are read
    layout();
    // D2K_TEST_RESTART=N[,M...] (check): at render frame N the pause menu opens, 10 frames later it "restarts" the mission, from inside
    // drawPauseMenu like the real buttons (Enhanced "Restart mission", Original REALLY_RESTART).
    if (static const char* tr = std::getenv("D2K_TEST_RESTART"); tr) {
        for (const char* p = tr; p && *p;) {
            const std::uint64_t at = std::strtoull(p, nullptr, 10);
            if (at == artPrefetchFrame_) setPaused(true);  // the pause menu is drawn for a while first
            if (at + 10 == artPrefetchFrame_) { paused_ = true; testRestart_ = true; }
            p = std::strchr(p, ',');
            if (p) ++p;
        }
    }
    // D2K_TEST_TILES=frame:x0:y0:x1:y1:tile[,...] (check): paints these cells at that render frame, as a mission script
    // does when a bridge breaks (the drawing only: the cells' flags stay).
    if (static const char* tt = std::getenv("D2K_TEST_TILES"); tt) {
        for (const char* p = tt; p && *p;) {
            unsigned long long at = 0;
            int x0 = 0, y0 = 0, x1 = 0, y1 = 0, tile = 0;
            if (std::sscanf(p, "%llu:%d:%d:%d:%d:%d", &at, &x0, &y0, &x1, &y1, &tile) == 6 && at == artPrefetchFrame_)
                for (int y = y0; y <= y1; ++y)
                    for (int x = x0; x <= x1; ++x)
                        if (world_->inBounds(x, y)) world_->cell(x, y).tile = std::uint16_t(tile);
            p = std::strchr(p, ',');
            if (p) ++p;
        }
    }
    game::World& world = *world_;
    const GameData& g = *data_;
    // Fog of war (not original; game/fog.hpp, render/fog_view.hpp): the viewer's sight of this frame (from its own
    // shroud plane: before the swap below), applied to the World for the frame's draw and undone at every return (no
    // tick runs inside render), and handed to the renderers.
    struct FogView {
        game::FogOfWar& fog;
        game::World& w;
        FogView(game::FogOfWar& f, game::World& world, bool on) : fog(f), w(world) {
            if (!on) {
                if (fog.ready()) fog.reset();
                return;
            }
            fog.update(w, w.viewSide());
            fog.apply(w);
        }
        ~FogView() { fog.restore(w); }
    } fogView(fog_, world, fogOfWarOn());
    const render::FogScope fogScope(fog_.applied() ? &fog_ : nullptr);
    if (auto* large = minimap_->large()) {
        render::FrameProbe::Scope ps("overview");
        large->prepare(world, playerSide_, g.colours, render::currentFog(), radarOn());
    }
    // Multiplayer: the renderers read Cell::shroud - show the local viewer's plane for this frame
    // (swapped back on every return; no tick runs inside render).
    struct ShroudView {
        game::World& w;
        bool on;
        explicit ShroudView(game::World& world) : w(world), on(world.multiplayer()) { if (on) w.swapViewShroud(); }
        ~ShroudView() { if (on) w.swapViewShroud(); }
    } shroudView(world);
    {
        // Art frames prepared in the background: queue the groups of the objects in play (a few times
        // a second), upload what is ready within a small budget (render/sprites.hpp).
        render::FrameProbe::Scope ps("artPump");
        sprites_->setZoom(cam_.zoom * (view3d() ? 1.5f : 1.0f));  // (3D: what is near the eye is larger)
        if (artPrefetchFrame_++ % 8 == 0) {
            render::FrameProbe::Scope ps2("artQueue");
            // What the view shows; the tilted 3D view sees about twice as far (as the effects' rectangle below).
            const float vw = viewW_ / cam_.zoom, vh = viewH_ / cam_.zoom, k = view3d() ? 0.5f : 0.0f;
            const float view[4] = {cam_.x - vw * k, cam_.y - vh * k, cam_.x + vw * (1 + k), cam_.y + vh * (1 + k)};
            const auto* poses = infantryAtlas_ ? infantryAtlas_->sources() : nullptr;
            // Not for what is drawn as a 3D model: its frames were prepared for every unit of the map and never drawn.
            const auto asModel = [this](bool building, int type) {
                if (view3d())
                    return models3d_ && (models3d_->modelComing(building, type) || (building ? models3d_->hasBuildingModel(type) : models3d_->hasUnitModel(type)));
                // (a small sheet leaves some vehicles of a crowded view to their frames)
                return !building && !kDevicePlatform && machineryAtlas_ && machineryAtlas_->drawsUnit(type);
            };
            // The queue takes the newest first, so the least urgent comes first: the rest of the map while there is room
            // (a jump of the camera), then what the camera moves into - its movement over these 8 frames x 4 (about half a
            // second at 60 fps), at most a screen - so the art is ready before it scrolls in, then the view itself.
            // (Not in 3D on a phone or TV: a hundred MB of pictures for the few things without a model.)
            if (!(kDevicePlatform && view3d()) && artFillBytes_ > sprites_->textureBytes()) mapRenderer_->prefetchArt(world, nullptr, poses, asModel);
            const float dx = cam_.x - artPrefetchCamX_, dy = cam_.y - artPrefetchCamY_;
            artPrefetchCamX_ = cam_.x, artPrefetchCamY_ = cam_.y;
            if (dx != 0.0f || dy != 0.0f) {
                const float ax = std::clamp(dx * 4.0f, -vw, vw), ay = std::clamp(dy * 4.0f, -vh, vh);
                const float ahead[4] = {view[0] + ax, view[1] + ay, view[2] + ax, view[3] + ay};
                mapRenderer_->prefetchArt(world, ahead, poses, asModel);
            }
            mapRenderer_->prefetchArt(world, view, poses, asModel);
        }
        sprites_->pump(1.0);
    }
    const int viewW = drawW_, viewH = viewH_;  // the drawn battlefield (under a translucent panel too)
    const bool classic = classicUi();
    const bool peek = classicPeek();
    if (peekWasOn_ && !peek) snapCamera_ = true;  // 3D: back to the 3D camera without a glide
    peekWasOn_ = peek;
    render::skirmishTimerHidden() = !settings_.skirmishTimer;
    // "Show last enemies" (not original; presentation only): this frame's stragglers of computer sides without a base.
    lastEnemies_.clear();
    if ((settings_.showLastEnemies || lastEnemiesDemo_) && myEndState() == game::GameEnd::None)
        lastEnemies_ = world.lastEnemyUnits(playerSide_);
    // D2K_CAM_LOCK="tx ty" (check): the camera centred on that tile every frame, no glide (building-death shots).
    if (static const char* lock = std::getenv("D2K_CAM_LOCK"); lock) {
        float lx = 0, ly = 0;
        if (std::sscanf(lock, "%f %f", &lx, &ly) == 2) {
            cam_.x = lx * 32.0f - float(viewW_) / (2 * cam_.zoom);
            cam_.y = ly * 32.0f - float(viewH_) / (2 * cam_.zoom);
            snapCamera_ = true;
        }
    }
    // D2K_CAM_FOLLOW=carryall|ornithopter|frigate (the flyer checks, docs/3d-mode.md "Flyer motion"): the camera
    // centred on the player's first flyer of that kind (a carryall: one that carries / delivers a unit or comes
    // down for one).
    if (static const char* follow = std::getenv("D2K_CAM_FOLLOW"); follow) {
        const std::string want = follow;
        const int sb = want == "ornithopter" ? game::behaviour::kOrnithopter
                       : want == "frigate"   ? game::behaviour::kFrigate
                                             : game::behaviour::kCarryall;
        const game::World& fw = world;
        if (playerSide_ >= 0 && playerSide_ < int(fw.sides().size())) {
            const auto& sd = fw.sides()[std::size_t(playerSide_)];
            for (int i = sd.firstUnit; i >= 0; i = sd.nextObject(i)) {
                const game::Unit& u = sd.units[std::size_t(i)];
                if (!u.alive || !(u.flags & 0x40) || fw.unitTemplate(u).specialBehavior != sb) continue;
                if (sb == game::behaviour::kCarryall && !(u.flags & 0x20000100) && u.enemyIndex == game::kNoIndex) continue;
                cam_.x = float(u.posX) / 65536.0f - float(viewW_) / (2 * cam_.zoom);
                cam_.y = float(u.posY) / 65536.0f - float(game::fixToPixel(u.posZ) & 0xff) * 0.5f - float(viewH_) / (2 * cam_.zoom);
                snapCamera_ = true;
                break;
            }
        }
    }
    if (cfg_.mouseAt) {  // screenshot: a resting mouse at the requested point
        float x = cfg_.mouseAt->first, y = cfg_.mouseAt->second;
        if (classic) {
            toGame(x, y);
            rawMouseX_ = x;
            rawMouseY_ = y;
            if (classic_) classic_->forceTooltipRest();
        }
        mouseX_ = x;
        mouseY_ = y - float(mapTop_);
        // D2K_TEST_BOX=x,y (screenshots of the selection box): the left button held since that window point, so
        // the box runs from there to the --cursor-at point.
        float bx = 0, by = 0;
        if (const char* b = std::getenv("D2K_TEST_BOX"); b && std::sscanf(b, "%f,%f", &bx, &by) == 2 && !leftDown_) {
            if (classic) toGame(bx, by);
            leftDown_ = true;
            leftX_ = bx;
            leftY_ = by - float(mapTop_);
            screenToWorld(leftX_, leftY_, leftWX_, leftWY_, false);
        }
    }
    if (classic) {  // draw the original frame into the game-resolution target
        float tw = 0, th = 0;
        if (classicTarget_) SDL_GetTextureSize(classicTarget_, &tw, &th);
        if (!classicTarget_ || int(tw) != gameW_ || int(th) != gameH_) {
            if (classicTarget_) SDL_DestroyTexture(classicTarget_);
            classicTarget_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, gameW_, gameH_);
        }
        if (classicTarget_) SDL_SetRenderTarget(r_, classicTarget_);
    }
    // Stereo SBS (platform/stereo.hpp): the 3D view is drawn once per eye into the eye layers - the world (the 3D picture,
    // its overlays, the world-anchored markers) - and the rest of the frame into the UI layer, cleared transparent, which
    // lies over both. The classic peek and an offscreen preview stay flat.
    StereoOutput* eyes = view3d() && !peek && !classic && cfg_.outputW <= 0 ? stereoFrame() : nullptr;
    if (eyes && (!eyes->eye(0) || !eyes->eye(1))) eyes = nullptr;
    if (eyes) {  // the UI layer is the frame's target from here on
        SDL_Texture* ui = eyes->uiLayer();
        render::setScreenTarget(ui);
        SDL_SetRenderTarget(r_, ui);
    }
    SDL_SetRenderDrawColor(r_, 0, 0, 0, eyes ? 0 : 255);
    // (Not where the 2D ground is about to cover the whole frame: MapRenderer::groundCovers. The margin is more than the
    // explosions' shake moves the view.)
    int frameW = 0, frameH = 0;
    d2k::platform::currentRenderOutputSize(r_, &frameW, &frameH);
    const bool covered = !eyes && !view3d() && !classic && !peek && mapTop_ == 0 && viewW == frameW && viewH == frameH &&
                         mapRenderer_ && mapRenderer_->groundOrStormCovers(world, cam_, viewW, viewH, 64);
    if (!covered) SDL_RenderClear(r_);
    if (eyes) SDL_SetRenderDrawColor(r_, 0, 0, 0, 255);  // (as in a mono frame from here)
    // One eye's pass: its layer as the render target (and as the "screen" of code that returns to it), the battlefield's
    // clip; the frame's target back afterwards.
    struct EyePass {
        SDL_Renderer* r;
        SDL_Texture* prevTarget;
        SDL_Texture* prevScreen;
        EyePass(SDL_Renderer* rr, SDL_Texture* eye, const SDL_Rect& clip, bool clear)
            : r(rr), prevTarget(SDL_GetRenderTarget(rr)), prevScreen(render::screenTarget()) {
            render::setScreenTarget(eye);
            SDL_SetRenderTarget(r, eye);
            if (clear) {  // black, as a mono frame's battlefield (the draw colour kept)
                Uint8 cr = 0, cg = 0, cb = 0, ca = 0;
                SDL_GetRenderDrawColor(r, &cr, &cg, &cb, &ca);
                SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
                SDL_RenderClear(r);
                SDL_SetRenderDrawColor(r, cr, cg, cb, ca);
            }
            SDL_SetRenderClipRect(r, &clip);
        }
        ~EyePass() {
            render::setScreenTarget(prevScreen);
            SDL_SetRenderTarget(r, prevTarget);
        }
        EyePass(const EyePass&) = delete;
        EyePass& operator=(const EyePass&) = delete;
    };
    render3d::Camera3D eyeCam[2];  // SBS: the eyes' cameras of this frame (eyeCams: made from the prepared centre camera)
    bool eyeCams = false;
    if (classic) {
        SDL_Rect bf = classic_->battlefield();
        if (padSidebar_ == 1) bf.w = gameW_;  // gamepad: the map goes on under the translucent sidebar
        SDL_SetRenderViewport(r_, &bf);
    }
    // Original: whole world pixels at an integer scale, like BattleFieldPosX/Y.
    const render::Camera cam = classic ? render::Camera{std::floor(cam_.x), std::floor(cam_.y), cam_.zoom} : cam_;
    // 2D: clip to the map itself as well - a view larger than a small map (zoomed out) must not
    // show what lies beyond its right / bottom edge (arriving carryalls and frigates, effects,
    // shadows hanging off the edge), which no shroud covers. 3D hides those itself.
    SDL_Rect mapClip{0, 0, viewW, viewH};
    // (Enhanced 2D with the Sandstorm: no clip - the storm beyond the map is opaque, and aircraft / projectiles over the
    // edge fly into it under it, dimmed by its soft edge band, instead of being cut at the border.)
    const bool stormBeyondMap = cameraBeyond() && mapRenderer_->showShroud && mapRenderer_->softShroud && !std::getenv("D2K_STORM_MAP_ONLY");
    if (!view3d() && !stormBeyondMap) {
        mapClip.w = std::clamp(int(std::ceil((g.scenario.width * 32.0f - cam.x) * cam.zoom)), 0, viewW);
        mapClip.h = std::clamp(int(std::ceil((g.scenario.height * 32.0f - cam.y) * cam.zoom)), 0, viewH);
    }
    SDL_SetRenderClipRect(r_, &mapClip);
    // Smooth motion: units/projectiles drawn between the last two ticks (render only; restored
    // right after the draw so the simulation keeps its exact positions).
    const bool smooth = settings_.smoothMotion;
    const Uint64 nowNs = SDL_GetTicksNS();  // monotonic
    const float frameDt = fixedStep_ > 0 ? float(fixedStep_)
                          : lastRenderNs_ ? std::min(0.1f, float(double(nowNs - lastRenderNs_) / 1e9)) : 0.0f;
    lastRenderNs_ = nowNs;
    // Smooth camera (Enhanced / 3D): the ground units' drawn positions also ease their starts / stops.
    const bool easeUnits = smoothCam() && appliedGraphics_ != Settings::Graphics::Original && !peek;
    // Smooth driving (Enhanced / 3D; render/smooth_drive.hpp): vehicles drive round their route's corners.
    // Modern movement: always on there - it draws the vehicles' true heading between the ticks
    // (no path faking: the simulation drives the curves itself).
    const bool driveOn = smooth && (settings_.smoothDriving || world.modernMovement()) &&
                         appliedGraphics_ != Settings::Graphics::Original && !peek;
    if (driveOn) drive_.beginFrame(double(world.gameTicks()) + tickAccumulator_, float(tickAccumulator_), frameDt);
    if (smooth) motion_.apply(world, float(tickAccumulator_), easeUnits ? frameDt : -1.0f, driveOn ? &drive_ : nullptr,
                              appliedGraphics_ != Settings::Graphics::Original && !peek);
    const render::SmoothDrive* drive = driveOn ? &drive_ : nullptr;
    if (render::Effects* fx = mapRenderer_ ? mapRenderer_->effects() : nullptr) fx->setDrive(drive);
    // Large maps: flights start / end on the map and fade in / out there (render/flyer_fade.hpp; drawn positions, wall time).
    // (Its clock: the frames' seconds - wall time in play, the fixed step in recordings, so those are reproducible.)
    if (!peek) {
        flyerFadeClock_ += double(frameDt);
        flyerFade_.update(world, flyerFadeClock_);
    }
    // Fog of war (Enhanced / 3D; Original keeps the instant switch): enemy units and buildings fade in and out of sight,
    // a unit gone out of sight frozen where it was last drawn (render/fog_fade.hpp; drawn positions, the same clock).
    // D2K_FOG_FADE_DEMO=0.5 (checks): every fade at that alpha in one frame, a ghost for every hidden enemy unit.
    static const float fogFadeDemo = [] { const char* e = std::getenv("D2K_FOG_FADE_DEMO"); return e ? std::clamp(float(std::atof(e)), 0.0f, 1.0f) : 0.0f; }();
    const bool fogFadeOn = fog_.applied() && appliedGraphics_ != Settings::Graphics::Original;
    if (!fogFadeOn) fogFade_.clear();
    else if (!peek) fogFade_.update(world, fog_, flyerFadeClock_, fogFadeDemo);
    const render::FogFadeScope fogFadeScope(fogFadeOn ? &fogFade_ : nullptr);
    // Vehicle animation: Modern (Enhanced / 3D): the hulls' render-only pose, from the drawn positions.
    const render::VehicleMotion* vm = nullptr;
    if (vehicleMotion_ && appliedGraphics_ != Settings::Graphics::Original &&
        settings_.vehicleAnimation == Settings::VehicleAnimation::Modern) {
        const double clock = double(world.gameTicks()) + tickAccumulator_;
        float vdt = vmClock_ < 0 ? 0.0f : float(std::clamp((clock - vmClock_) / 20.0, 0.0, 0.1));
        if (vmClock_ < 0 || clock < vmClock_ - 1) {  // a new game, a load: start over
            vehicleMotion_->reset();
            vdt = 0;
        }
        vmClock_ = clock;
        vehicleMotion_->update(world, vdt, drive, view3d() != nullptr);
        vm = vehicleMotion_.get();
    } else {
        vmClock_ = -1;
    }
    // The same presentation clock as the 3D breach, including a paused
    // battle and a running Enhanced view hidden under a classic peek.
    mapRenderer_->feedSandworms(world, !view3d() && settings_.enhanced() && settings_.epicSandworm != Settings::Sandworm::Off,
                                settings_.epicSandworm == Settings::Sandworm::ThreeJaws, battleHeld() ? 0.f : frameDt);
    render3d::Renderer3D::Options o3;
    if (view3d()) {  // 3D mode (docs/3d-mode.md): the 2.5D battlefield instead of the 2D map
        o3.craters = mapRenderer_->craterDecals();
        o3.showShroud = mapRenderer_->showShroud;
        o3.detailedRadar = !minimap_->large() && settings_.detailedMinimap && radarOn() && !cfg_.presetPreview;
        o3.shroudFade = shroudFadeWanted();
        o3.playerSide = playerSide_;
        o3.healthBars = static_cast<int>(settings_.healthBars);
        hoveredObject(o3.hoverUnitSide, o3.hoverUnit, o3.hoverBuildingSide, o3.hoverBuilding);
        o3.groupNumbers = groupNumbersMode();
        // 0.0.7 map drawing (docs/enhanced-graphics.md "Map readability")
        o3.unitSilhouettes = settings_.unitSilhouettes;
        o3.boldSelection = settings_.boldSelection;
        o3.infantryHalo = settings_.infantryHalo;
        o3.wormHealthBar = settings_.wormHealthBar;
        o3.softMapEdge = settings_.softMapEdge;
        o3.colours = &data_->colours;
        o3.flyerFade = &flyerFade_;
        if (models3d_) models3d_->setSilhouettes(settings_.unitSilhouettes, playerSide_);
        o3.infantryScale = infantryScaleDrawn();
        if (models3d_) {
            models3d_->setInfantryScale(o3.infantryScale);  // also read by the model picking
            models3d_->setClosestZoom(render::kMaxZoom3D * ppp_);
            models3d_->setMotionSmoothing(smooth);
        }
        o3.infantrySprites = infantrySprites3d();
        if (models3d_) models3d_->setInfantrySprites(o3.infantrySprites);  // (before the model pass and the picking)
        o3.badgeSkin = skin_.get();
        o3.groups = &groups_;
        o3.designedTerrain = settings_.terrain3dDesigned();
        o3.faithfulTerrain = settings_.terrain3d == Settings::Terrain3D::Faithful;
        o3.shadowMap = settings_.shadows3d;
        o3.reimagined = settings_.reimagined;
        o3.modelEffects = o3.reimagined || !modelOverlayPath_.empty();
        o3.groundDetail = static_cast<int>(settings_.groundDetail);  // (Off, Sparse, Dense = 0, 1, 2)
        o3.dustHaze = settings_.dustHaze;
        o3.groundDust = settings_.groundDust;
        o3.aerialHaze = settings_.aerialHaze;
        o3.sandDrift = settings_.sandDrift;
        o3.sandstormShroud = settings_.sandstormShroud();
        o3.stormLightning = settings_.stormLightning;
        o3.mapSurroundings = settings_.mapSurroundings;
        o3.mapSurroundingsFull = settings_.mapSurroundingsFull;
        o3.naturalGrade = naturalGradeWanted();
        // Photo terrain / ambient occlusion (docs/3d-mode.md; the renderer applies them on a Reimagined terrain only
        // and reads D2K_PHOTO_OFF / D2K_SSAO_OFF itself).
        o3.photoTerrain = settings_.photoTerrain;
        // The quality level (Settings::detailValues); phones, tablets and TV boxes never go above their own limits.
        const Settings::DetailValues level = settings_.detailValues();
        o3.groundSoft = kDevicePlatform || level.softGround;
        o3.modelDetail = kDevicePlatform ? std::min(level.modelDetail, 0.7f) : level.modelDetail;
        o3.shadowSize = kDevicePlatform ? std::min(level.shadowSize, 2048) : level.shadowSize;
        o3.groundCache = settings_.groundCache != "off";  // (Android too since groundSoft)
        o3.ambientOcclusion = settings_.ambientOcclusion;
        o3.epicSandworm = settings_.epicSandworm != Settings::Sandworm::Off;
        o3.sandwormJaws = settings_.epicSandworm == Settings::Sandworm::ThreeJaws;
        {  // Vehicle wrecks (docs/3d-mode.md "Vehicle wrecks"; D2K_WRECKS_OFF=1: off whatever the setting says)
            static const bool wrecksOff = std::getenv("D2K_WRECKS_OFF") != nullptr;
            o3.vehicleWrecks = settings_.vehicleWrecks && !wrecksOff;
        }
        o3.paused = battleHeld();
        o3.dropInPlacement = models3d_ && models3d_->active() && buildingAnimation() == Settings::BuildingPlacement::DropIn;
        o3.packAnchors = packAnchors_.empty() ? nullptr : &packAnchors_;  // building sprites from the pack
        o3.snapCamera = snapCamera_;
        snapCamera_ = false;
        {  // 3D resolution (Settings::resolution3d; Auto: platform/resolution3d.hpp)
            const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(SDL_GetRenderWindow(r_)));
            double targetMs = 1000.0 / double(mode && mode->refresh_rate > 0 ? mode->refresh_rate : 60.0f);
            if (settings_.fpsLimit > 0) targetMs = std::max(targetMs, 1000.0 / settings_.fpsLimit);
            // (not while the app throttles the frames on purpose - an unfocused or minimized window runs at 30 / 10 fps,
            // which Auto would read as a GPU too slow and step down to its floor)
            const SDL_WindowFlags wf = SDL_GetWindowFlags(SDL_GetRenderWindow(r_));
            const bool throttled = (wf & SDL_WINDOW_MINIMIZED) || !(wf & SDL_WINDOW_INPUT_FOCUS);
            const bool measure = cfg_.liveTiming && fixedStep_ <= 0 && !paused_ && !snapCamera_ && !throttled;
            // (the share of the window's real pixels the whole drawing already has - Resolution (fullscreen) / Render: Half
            // on Windows: Auto's floor is half of the REAL pixels, so it does not halve an already halved drawing; #7)
            static const bool oldGpu = kAndroid ? deviceTier() != DeviceTier::Standard : !render3d::modelTextureCaps(render3d::gpuDeviceOf(r_)).bc;
            const float share = renderScaleFactor(), budget = (cfg_.split ? 0.5f : 1.0f) * level.pixelShare * (!kDevicePlatform ? 1.0f : oldGpu ? Resolution3D::kOldDeviceShare : Resolution3D::kDeviceShare);
            if constexpr (kDevicePlatform) targetMs = std::max(targetMs, 1000.0 / 60);  // (a 120 Hz phone would only get blurry and hot)
            o3.renderScale = res3d_.update(settings_.resolution3d, viewW, viewH, settings_.msaa, double(frameDt) * 1000.0,
                                           double(frameCpuNs_) / 1e6, targetMs, measure, share, budget);
            o3.renderScaleMax =
                settings_.resolution3d > 0 ? o3.renderScale : Resolution3D::cap(viewW, viewH, settings_.msaa, share, budget);
            o3.sharpUpscale = settings_.upscale3d == Settings::Upscale3D::Sharp;
        }
        view3d()->constrainPose(camYaw_, camTilt_);
        view3d()->setVehicleMotion(vm);
        view3d()->setSmoothDrive(drive);
        view3d()->setTickPhase(smooth ? float(tickAccumulator_) : 0.0f);
        // Building placement: Drop-in (render/building_dropin.hpp): the models fall, land and unfold.
        // Assemble (render/building_assemble.hpp): they are built up from the ground part by part.
        if (models3d_) {
            // Flyer motion (render3d/flyer_motion.hpp; docs/3d-mode.md "Flyer motion"): the Reimagined look with
            // Modern vehicle animation and Modern effects (3D Classic / Original animation: the rigid original flight).
            models3d_->setFlyerMotion(settings_.reimagined && settings_.vehicleAnimation == Settings::VehicleAnimation::Modern &&
                                          settings_.effects == Settings::Effects::Modern,
                                      !battleHeld());
            models3d_->setDropIn(buildingAnimation() == Settings::BuildingPlacement::DropIn);
            models3d_->setAssemble(buildingAnimation() == Settings::BuildingPlacement::Assemble,
                                   buildingAnimation() == Settings::BuildingPlacement::Site);
            models3d_->setRise(false);  // the new rise (render/building_rise.hpp) waits for 0.0.7 (owner 2026-12-11): Rise = the 0.0.5 look
        }
        const float shownTilt = camTilt_ + tiltZoomDelta();  // Tilt with zoom: the zoom's curve, the manual tilt on top
        const render3d::CameraPose pose{cam_.x + viewW / (2 * cam_.zoom), cam_.y + viewH / (2 * cam_.zoom), cam_.zoom, camYaw_,
                                        std::clamp(shownTilt, render3d::Camera3D::kMinTilt, maxShownTilt())};
        {  // time of day / lighting: the ground rectangle the 3D view sees (about twice the 2D one)
            float view[4] = {pose.cx - viewW / cam_.zoom, pose.cy - viewH / cam_.zoom, pose.cx + viewW / cam_.zoom,
                             pose.cy + viewH / cam_.zoom};
            // ... grown to the camera's whole ground footprint (last frame's camera): a wide (21:9) or tilted view
            // sees further to the sides / the far edge than that rectangle, and lamps there went dark.
            if (const render3d::Renderer3D* v = view3d(); v && v->ready()) {
                const render3d::Camera3D& c = v->camera();
                const float w = float(c.viewW()), h = float(c.viewH());
                const float mapW = world.width() * 32.0f, mapH = world.height() * 32.0f;
                const float pts[8][2] = {{0, 0}, {0.5f, 0}, {1, 0}, {0, 0.5f}, {1, 0.5f}, {0, 1}, {0.5f, 1}, {1, 1}};
                for (const auto& p : pts) {
                    float gx = 0, gy = 0;
                    c.groundPoint(p[0] * w, p[1] * h, gx, gy);
                    view[0] = std::min(view[0], std::max(gx, -64.0f));
                    view[1] = std::min(view[1], std::max(gy, -64.0f));
                    view[2] = std::max(view[2], std::min(gx, mapW + 64));
                    view[3] = std::max(view[3], std::min(gy, mapH + 64));
                }
            }
            double seconds = 0;
            const bool lit3d = prepareLighting(world, seconds);
            if (lit3d) prepareLamps(world, seconds, true, view);
            o3.wildlife = updateWildlife(world, view, lit3d ? light_.lamps : 0.0f, frameDt);  // (render/wildlife.hpp)
            if (lit3d) {
                // Realistic grade: the Modern day's warm cast held back (the graded ground is paler, not oranger).
                if (naturalGradeWanted()) render::calmDayCast(light_);
                o3.light = &light_;
                o3.lamps = sceneLights_ && light_.lamps > 0 ? sceneLights_.get() : nullptr;
                o3.bloom = bloom_.get();
            }
            // Aerial haze (Reimagined; docs/3d-mode.md "Aerial haze"): its gentle day bloom on the brightest sand, also
            // with the Classic lighting (the renderer picks the strength; not on the lite profile).
            if (settings_.reimagined && settings_.aerialHaze && !o3.bloom && settings_.deviceProfile != "lite") {
                if (!bloom_) bloom_ = std::make_unique<render::Bloom>(r_);
                o3.bloom = bloom_.get();
            }
            o3.hdr = hdrIfOn();
            // Realistic grade without the HDR scene: the tone map's shader grades the 8-bit picture.
            if (o3.naturalGrade && !o3.hdr) {
                if (!hdr_) hdr_ = std::make_unique<render::Hdr>(r_);
                o3.gradePass = hdr_->available() ? hdr_.get() : nullptr;
            }
        }
        if (render::Effects* fx = mapRenderer_->effects()) {  // Modern effects, drawn in world space
            // Emitters cull to a ground rectangle: the 3D view sees about twice the 2D one.
            const render::Camera wide{pose.cx - viewW / cam_.zoom, pose.cy - viewH / cam_.zoom, cam_.zoom * 0.5f};
            mapRenderer_->setEffectClock(double(world.gameTicks()) + tickAccumulator_);
            fx->setDetail(effectDetail());
            fx->setIntensity(static_cast<render::FxIntensity>(settings_.effectsIntensity));  // (same order: Clean, Balanced, Cinematic)
            fx->setCardTilt(pose.tilt);  // effects on building art stand on the cards (render3d)
            fx->setAnchors(view3d());   // ... or leave the models' anchors (refinery flues)
            fx->setVehicleAnimation(vm != nullptr);
            fx->recordEvents(o3.modelEffects);  // the cinematic particles (render3d/cinematic_fx.*)
            fx->setVehicleHulks(o3.vehicleWrecks, true);  // (3D draws its own: render3d/wrecks.*)
            {  // Aircraft crashes (with the vehicle wrecks: docs/3d-mode.md "Aircraft crashes")
                static const bool wrecksOff = std::getenv("D2K_WRECKS_OFF") != nullptr;
                fx->airCrashes(settings_.reimagined && settings_.vehicleWrecks && !wrecksOff && models3d_ && models3d_->active());
            }
            fx->setDropInDust(!o3.modelEffects);  // the cinematic particles already raise the landing dust
            const bool modelsOn = models3d_ && models3d_->active();
            fx->setDropIn(modelsOn && models3d_->dropIn() ? models3d_.get() : nullptr);        // landing dust
            fx->setAssembly(modelsOn && models3d_->assemble() ? models3d_.get() : nullptr);  // outline, dust, sparks
            fx->setRise(modelsOn && models3d_->rise() ? models3d_.get() : nullptr);           // cracks, dust, falling rocks
            fx->setEpicSandworm(o3.epicSandworm);
            render::FrameProbe::Scope ps("fxUpdate3d");
            mapRenderer_->updateEffects(world, wide, viewW, viewH);
            fx->setEpicSandworm(false);
            fx->airCrashes(false);
            fx->setCardTilt(-1);
            fx->setAnchors(nullptr);
            fx->setDropIn(nullptr);
            fx->setAssembly(nullptr);
            fx->setRise(nullptr);
            playDropInSounds(world, *fx);
            o3.effects = fx;
            o3.shakeX = fx->shakeX();
            o3.shakeY = fx->shakeY();
        }
        if (!eyes) {
            {
                render::FrameProbe::Scope ps("3dRender");
                view3d()->render(world, pose, viewW, viewH, frameDt, o3);
            }
            {
                render::FrameProbe::Scope ps("3dOverlays");
                view3d()->drawOverlays(world, o3);
            }
            frameCpuNs_ = updateStartNs_ ? SDL_GetTicksNS() - updateStartNs_ : 0;
            if (render::FrameProbe::get().on) render::FrameProbe::get().add("3dScale%", Uint64(o3.renderScale * 100.0f * 1e6f));
            if (render::Effects* fx = mapRenderer_->effects()) fx->drawPost(viewW, viewH);
        } else {
            // SBS: the frame prepared once (everything that steps with the frame time, picked with the centre camera, culled
            // with both eyes' margin), then drawn by each eye with its camera into its layer (slot = the eye's scene target).
            o3.stereoSeparation = eyes->separation();
            o3.stereoConvergence = eyes->convergence();
            {
                render::FrameProbe::Scope ps("3dRender");
                eyeCams = view3d()->prepareFrame(world, pose, viewW, viewH, frameDt, o3);
            }
            for (int e = 0; eyeCams && e < 2; ++e)
                eyeCam[e] = view3d()->camera().stereoEye(e ? 1 : -1, o3.stereoSeparation, o3.stereoConvergence);
            for (int e = 0; e < 2; ++e) {
                EyePass pass(r_, eyes->eye(e), mapClip, true);
                if (eyeCams) {
                    render::FrameProbe::Scope ps("3dRender");
                    view3d()->drawView(world, o3, &eyeCam[e], e);
                }
                {
                    render::FrameProbe::Scope ps("3dOverlays");
                    render3d::Renderer3D::ViewScope vs(*view3d(), eyeCams ? eyeCam[e] : view3d()->camera());
                    view3d()->drawOverlays(world, o3);
                }
                if (render::Effects* fx = mapRenderer_->effects()) fx->drawPost(viewW, viewH);
            }
            frameCpuNs_ = updateStartNs_ ? SDL_GetTicksNS() - updateStartNs_ : 0;
            if (render::FrameProbe::get().on) render::FrameProbe::get().add("3dScale%", Uint64(o3.renderScale * 100.0f * 1e6f));
        }
    } else if (peek) {
        // Classic view: the original-graphics battlefield. The Modern effects keep running unseen
        // (so they do not jump when the view returns); the designed terrain chunks stay baked.
        if (mapRenderer_->effects()) {
            mapRenderer_->setEffectClock(double(world.gameTicks()) + tickAccumulator_);
            mapRenderer_->updateEffects(world, cam, viewW, viewH);
        }
        mapRenderer_->wildlife = nullptr;
        drawClassicPeek(world, g.scenario, viewW, viewH);
    } else {
        mapRenderer_->setEffectClock(double(world.gameTicks()) + tickAccumulator_);
        // Time of day / lighting (Enhanced only): the grade over the map, the lamps, bloom, and the
        // light the terrain is baked under.
        const float view[4] = {cam.x, cam.y, cam.x + viewW / cam.zoom, cam.y + viewH / cam.zoom};
        bool lit = false;
        double lightSeconds = 0;
        {
            render::FrameProbe::Scope ps("lighting");
            lit = prepareLighting(world, lightSeconds);
        }
        mapRenderer_->wildlife = mapRenderer_->classicSelection ? nullptr : updateWildlife(world, view, lit ? light_.lamps : 0.0f, frameDt);
        mapRenderer_->lighting = lit ? &light_ : nullptr;
        mapRenderer_->bloom = lit ? bloom_.get() : nullptr;
        mapRenderer_->hdr = lit ? hdrIfOn() : nullptr;
        {
            // The sun of this view (the faithful bake: west-south-west; else north-west).
            const bool faithful = baker_ && baker_->style() == render3d::TerrainStyle::Faithful;
            const render3d::Vec3 b = faithful ? render3d::DesignedTerrain::faithfulBakeSun() : render3d::Terrain::sunDirection();
            const float base[3] = {b.x, b.y, b.z};
            float sunNow[3];
            light_.sunDirection(base, sunNow);
            light_.grade(0.62f, 0.55f, sunNow[1], mapRenderer_->lightingGrade);
            for (int i = 0; i < 3; ++i) mapRenderer_->wildlifeSun[i] = sunNow[i];
            mapRenderer_->shadowBaseBearing = std::atan2(-b.x, b.z) * 180.0f / 3.14159265f;  // where the base sun's shadows fall
            if (baker_) {
                // Baked under the light divided by the grade (Cycle: the Day light; the grade then
                // follows the clock over the baked picture).
                const render::SceneLight bl =
                    (settings_.timeOfDay == Settings::TimeOfDay::Cycle || syncedDayNight()) && lit
                        ? render::sceneLight(render::TimeOfDay::Day, static_cast<render::LightingStyle>(settings_.lighting))
                        : light_;
                render3d::TerrainBaker::Light L;
                if (lit && !bl.identity) {
                    float sunB[3], g[3];
                    bl.sunDirection(base, sunB);
                    bl.grade(0.46f, 0.78f, sunB[1], g);  // the bake's own ambient / diffuse
                    L.dAz = bl.dAz;
                    L.elK = bl.elK;
                    L.sat = bl.sat;
                    for (int i = 0; i < 3; ++i) {
                        L.sun[i] = bl.sun[i] / std::max(0.05f, g[i]);
                        L.amb[i] = bl.amb[i] / std::max(0.05f, g[i]);
                    }
                }
                baker_->setLight(L);
            }
        }
        // Enhanced "Terrain: Designed": the baked chunks instead of the tiles (built on the first
        // frame, then only the chunks whose spice / concrete changed).
        {
            render::FrameProbe::Scope ps("bakeUpd");
            mapRenderer_->terrainLayer = baker_ && baker_->update(world, atlas_.get()) ? baker_.get() : nullptr;
            // Do not upload the tile fallback or any model textures to a lost
            // device. App::handleLostGpu owns the recovery and notification.
            if (render3d::gpuDeviceLost()) {
                if (smooth) motion_.restore(world);
                return;
            }
        }
        mapRenderer_->onSite = settings_.enhanced() && buildingAnimation() == Settings::BuildingPlacement::Site;
        mapRenderer_->packAnchors = packAnchors2D();  // weld flashes / sparks in the redesigned works
        if (render::Effects* fx = mapRenderer_->effects()) {
            fx->recordEvents(false);
            fx->setDetail(effectDetail());
            fx->setIntensity(static_cast<render::FxIntensity>(settings_.effectsIntensity));  // (same order: Clean, Balanced, Cinematic)
            fx->setVehicleAnimation(vm != nullptr);
            // Vehicle wrecks, 2D: charred sprite hulks (render/effects_hulks.cpp; docs/enhanced-graphics.md "Vehicle wrecks").
            static const bool wrecksOff = std::getenv("D2K_WRECKS_OFF") != nullptr;
            fx->setVehicleHulks(settings_.vehicleWrecks && !wrecksOff);
        }
        {  // Enhanced 2D wind (render/wind_layer.hpp; docs/enhanced-graphics.md "Dust haze and sand drift"): the same
           // settings as the Reimagined 3D dust haze / sand drift (and the same env switches).
            static const bool hazeOff = std::getenv("D2K_HAZE_OFF") != nullptr;
            static const bool driftOff = std::getenv("D2K_SAND_DRIFT_OFF") != nullptr;
            const bool enhanced2d = settings_.enhanced() && !mapRenderer_->classicSelection;
            mapRenderer_->dustHaze2d = enhanced2d && settings_.dustHaze && !hazeOff;
            mapRenderer_->sandDrift2d = enhanced2d && settings_.sandDrift && !driftOff;
        }
        mapRenderer_->vehicleMotion = vm;
        mapRenderer_->flyerFade = &flyerFade_;
        mapRenderer_->shroudFadeDt = frameDt;
        mapRenderer_->shroudFade = shroudFadeWanted();
        mapRenderer_->orderFeedback = &orderFeedback_;
        mapRenderer_->groupNumbers = mapRenderer_->classicSelection ? 0 : groupNumbersMode();
        hoveredObject(mapRenderer_->hoverUnitSide, mapRenderer_->hoverUnit, mapRenderer_->hoverBuildingSide, mapRenderer_->hoverBuilding);
        mapRenderer_->infantryScale = mapRenderer_->classicSelection ? 1.0f : infantryScaleDrawn();
        mapRenderer_->badgeSkin = skin_.get();
        mapRenderer_->groups = &groups_;
        render::gpuPassMark(r_, "g:before");
        if ((infantryAtlas_ || machineryAtlas_) && !mapRenderer_->classicSelection) {
            const auto shadow = lit && !std::getenv("D2K_NO_SHADOW_WARP")
                                    ? render::spriteShadowWarp(light_, mapRenderer_->shadowBaseBearing)
                                    : render::SpriteShadowWarp{};
            if (infantryAtlas_)
                mapRenderer_->infantrySheet = infantryAtlas_->prepare(world, cam, viewW, viewH, playerSide_,
                                                                      mapRenderer_->infantryScale, float(tickAccumulator_),
                                                                      frameDt, shadow);
            render::gpuPassMark(r_, "g:soldiers");
            if (machineryAtlas_) {
                machineryAtlas_->setOnSite(mapRenderer_->onSite);
                mapRenderer_->machinerySheet = machineryAtlas_->prepare(
                    world, cam, viewW, viewH, playerSide_, float(tickAccumulator_), frameDt, lit ? light_.lamps : 0.f,
                    mapRenderer_->showShroud, battleHeld(), shadow, vm, drive, mapRenderer_->effects(),
                    mapRenderer_->packAnchors, mapRenderer_->breaches2D());
                if (mapRenderer_->machinerySheet) mapRenderer_->packAnchors = machineryAtlas_.get();
            }
        }
        // Headlights must use the exact same body and suspension as the sheet.
        if (lit) prepareLamps(world, lightSeconds, false, view);
        mapRenderer_->sceneLights = lit && light_.lamps > 0 ? sceneLights_.get() : nullptr;
        {
            if (auto* fx = mapRenderer_->effects())
                fx->setAnchors(mapRenderer_->packAnchors, mapRenderer_->infantrySheet, mapRenderer_->infantryScale);
            render::FrameProbe::Scope ps("mapDraw");
            mapRenderer_->draw(world, g.scenario, cam, viewW, viewH);
        }
        mapRenderer_->keepInfantryInsets(world);  // for the clicks until the next draw
        mapRenderer_->infantrySheet = nullptr;
        mapRenderer_->machinerySheet = nullptr;
        mapRenderer_->vehicleMotion = nullptr;
        if (render::Effects* fx = mapRenderer_->effects()) fx->setAnchors(nullptr);
        mapRenderer_->packAnchors = nullptr;
    }
    if (static const char* logPath = std::getenv("D2K_DRIVE_LOG"); logPath && *logPath) {
        // Debug (Smooth driving): per frame the drawn position / body / turret facing of side 0's
        // first units (t = game ticks + the fraction into the next one).
        static std::FILE* f = std::fopen(logPath, "w");
        const render::Effects* fx = mapRenderer_ ? mapRenderer_->effects() : nullptr;
        const game::Side& sd = world.sides()[0];
        int n = 0;
        for (int i = sd.firstUnit; i >= 0 && f && n < 4; i = sd.nextObject(i), ++n) {
            const game::Unit& u = sd.units[std::size_t(i)];
            const render::Effects::UnitVisual* v = fx ? fx->unitVisual(0, i) : nullptr;
            std::fprintf(f, "%.4f,%d,%.3f,%.3f,%.3f,%.3f,%d,%d,%d\n", double(world.gameTicks()) + tickAccumulator_, i,
                         double(u.posX) / 65536.0, double(u.posY) / 65536.0, v ? double(v->facing) : double(u.facing),
                         v ? double(v->turret) : double(u.facingTurret), u.facing, u.facingTurret, int(u.posSteps));
        }
    }
    if (smooth) motion_.restore(world);
    if (render3d::gpuDeviceLost()) return;
    // The world's markers: SBS - drawn in each eye (projected with its camera); the order feedback stepped once after.
    auto worldMarkers = [&] {
        if (!mapRenderer_->classicSelection && !peek) {  // Enhanced / 3D order markers (Original: puffs in MapRenderer)
            // Target lines (not original; render/target_lines.hpp), under the order rings.
            if (view3d())
                drawTargetLines([&](float x, float y, float& sx, float& sy) { return view3d()->worldToScreen(x, y, 0, sx, sy); }, 1.0f);
            else
                drawTargetLines([&](float x, float y, float& sx, float& sy) {
                    sx = (x - cam.x) * cam.zoom;
                    sy = (y - cam.y) * cam.zoom;
                    return true;
                }, cam.zoom);
            if (view3d())
                orderFeedback_.drawModern(r_, world, [&](float x, float y, float& sx, float& sy) {
                    return view3d()->worldToScreen(x, y, 0, sx, sy);
                });
            else
                orderFeedback_.drawModern(r_, world, [&](float x, float y, float& sx, float& sy) {
                    sx = (x - cam.x) * cam.zoom;
                    sy = (y - cam.y) * cam.zoom;
                    return true;
                });
            if (net_) {  // co-op partner markers and map pings
                if (view3d())
                    drawNetMarkers(ui, [&](float x, float y, float& sx, float& sy) { return view3d()->worldToScreen(x, y, 0, sx, sy); }, 1.0f);
                else
                    drawNetMarkers(ui, [&](float x, float y, float& sx, float& sy) {
                        sx = (x - cam.x) * cam.zoom;
                        sy = (y - cam.y) * cam.zoom;
                        return true;
                    }, cam.zoom);
            }
        }
    };
    auto groundMarkers = [&] {
        drawPlacement(world);
        drawSites(ui, world);
        // Co-op awareness (session_coop.cpp): the allies' placement footprints and the map pings, in every graphics mode.
        drawPartnerPlacements(ui, world);
        if (!peek) {
            const float pcx = classicUi() ? std::floor(cam_.x) : cam_.x, pcy = classicUi() ? std::floor(cam_.y) : cam_.y;
            if (view3d())
                drawPartnerPings(ui, [&](float x, float y, float& sx, float& sy) { return view3d()->worldToScreen(x, y, 0, sx, sy); }, 1.0f);
            else
                drawPartnerPings(ui, [&](float x, float y, float& sx, float& sy) {
                    sx = (x - pcx) * cam_.zoom;
                    sy = (y - pcy) * cam_.zoom;
                    return true;
                }, cam_.zoom);
        }
        if (settings_.rallyPoints && view3d()) {  // 3D: the same flag, projected onto the terrain
            drawRallyPoint(
                r_, world, playerSide_,
                [&](float x, float y, float& sx, float& sy) { return view3d()->worldToScreen(x, y, 0, sx, sy); },
                std::max(1.0f, view3d()->pixelsPerWorld(cam_.x + viewW / (2 * cam_.zoom), cam_.y + viewH / (2 * cam_.zoom))));
        }
        if (cheatMenu_ && cheatMenu_->placing() && inMapColumn(mouseX_, mouseY_) && mouseY_ >= 0 && view3d()) {
            float wx = 0, wy = 0;
            screenToWorld(mouseX_, mouseY_, wx, wy, false);
            cheatMenu_->drawPlacement(
                ui, world, wx, wy,
                [&](int tx, int ty, SDL_FColor fill, SDL_FColor outline) {
                    view3d()->fillGroundRect(tx * 32.0f, ty * 32.0f, tx * 32.0f + 32, ty * 32.0f + 32, fill, outline);
                },
                [&](float x, float y, float& sx, float& sy) { return view3d()->worldToScreen(x, y, 0, sx, sy); });
        }
    };
    if (!eyes) {
        worldMarkers();
        if (!paused_) orderFeedback_.update(frameDt);
        groundMarkers();
    } else {
        for (int e = 0; e < 2; ++e) {
            EyePass pass(r_, eyes->eye(e), mapClip, false);
            render3d::Renderer3D::ViewScope vs(*view3d(), eyeCams ? eyeCam[e] : view3d()->camera());
            worldMarkers();
            groundMarkers();
            if (!lastEnemies_.empty()) {  // "Show last enemies" (below): its rings sit on the ground too
                const float top = phone_ ? hud_->barBottom() : command_->topBarH();
                drawLastEnemyMarkers([&](float x, float y, float& sx, float& sy) { return view3d()->worldToScreen(x, y, 0, sx, sy); },
                                     SDL_FRect{0, top, float(viewW_), float(viewH) - top}, ppp_);
            }
        }
        if (!paused_) orderFeedback_.update(frameDt);
    }
    if (settings_.rallyPoints && !view3d())  // selected factory's rally point (not original)
        drawRallyPoint(r_, world, playerSide_, classic ? std::floor(cam_.x) : cam_.x, classic ? std::floor(cam_.y) : cam_.y,
                       cam_.zoom);
    // "Show last enemies": rings on the visible stragglers, markers at the edge toward the others (below the top bar).
    if (!lastEnemies_.empty() && !peek && !eyes) {  // (stereo: drawn in each eye above)
        const float top = classic ? 0.0f : phone_ ? hud_->barBottom() : command_->topBarH();
        const SDL_FRect area{0, top, float(classic ? viewW : viewW_), float(viewH) - top};
        const float camX = classic ? std::floor(cam_.x) : cam_.x, camY = classic ? std::floor(cam_.y) : cam_.y;
        if (view3d())
            drawLastEnemyMarkers([&](float x, float y, float& sx, float& sy) { return view3d()->worldToScreen(x, y, 0, sx, sy); },
                                 area, ppp_);
        else
            drawLastEnemyMarkers([&](float x, float y, float& sx, float& sy) {
                sx = (x - camX) * cam_.zoom;
                sy = (y - camY) * cam_.zoom;
                return true;
            }, area, classic ? 0.6f : ppp_);  // (classic: game pixels, the frame is scaled up)
    }
    if (cheatMenu_ && cheatMenu_->placing() && inMapColumn(mouseX_, mouseY_) && mouseY_ >= 0 && !view3d()) {
        const float camX = classic ? std::floor(cam_.x) : cam_.x, camY = classic ? std::floor(cam_.y) : cam_.y;
        cheatMenu_->drawPlacement(r_, ui, world, cam_.x + mouseX_ / cam_.zoom, cam_.y + mouseY_ / cam_.zoom, camX, camY,
                                  cam_.zoom, classic ? sprites_.get() : nullptr);
    }
    // The original counts the attack-order flicker down once per drawn frame at 60 fps (BlitVehicles
    // 0x428e30): 7 frames, grey on 7, 6, 3, 2 = two short blinks in ~0.12 s. Here at 60 steps per
    // second whatever the display rate (a 120 Hz display used to halve it).
    if (!battleHeld()) {
        flickerClock_ = std::min(flickerClock_ + double(frameDt), 8.0 / 60.0);
        for (; flickerClock_ >= 1.0 / 60.0; flickerClock_ -= 1.0 / 60.0) world.decayFlicker();
    }
    refreshBoxAnchor();
    if (leftDown_ && (std::abs(mouseX_ - leftX_) > 3 || std::abs(mouseY_ - leftY_) > 3)) {
        const SDL_FRect box{std::min(leftX_, mouseX_), std::min(leftY_, mouseY_), std::abs(mouseX_ - leftX_),
                            std::abs(mouseY_ - leftY_)};
        const bool repair = repairDrag_ && cursorMode_ == 2;
        // Graphics: Original and the classic view: the original's outline only (Display__DrawSelectionRect 0x423c50
        // draws the rectangle's four edges). The Enhanced translucent fill turned the black shroud inside the box into
        // a flat grey area with stair-step edges (Slon, Discord 2026-12-18).
        const bool originalBox = classic || peek;
        if (!originalBox) {
            SDL_SetRenderDrawColor(r_, repair ? 111 : 255, 255, repair ? 151 : 255, 40);
            SDL_RenderFillRect(r_, &box);
        }
        SDL_SetRenderDrawColor(r_, repair ? 111 : 255, 255, repair ? 151 : 255, originalBox ? 255 : 220);
        SDL_RenderRect(r_, &box);
    }
    if (peek) drawClassicPeekLabel();
    if (recordClean() && !classic) {
        SDL_SetRenderClipRect(r_, nullptr);
        return;
    }
    // Overlays: mission messages (top-left), mission timer (top centre), game end banner.
    messageLog_.erase(std::remove_if(messageLog_.begin(), messageLog_.end(),
                                     [&](const LogLine& l) { return l.until <= world.gameTicks(); }),
                      messageLog_.end());
    float my = classic ? 10 : phone_ ? hud_->barBottom() + 6 * ppp_ : command_->topBarH() + skin_->px(8);
    float mx = hudBounds_.left + 12 * ppp_;
    if (phone_ && minimapArea_.w > 0) mx = minimapArea_.x + minimapArea_.w + 8 * ppp_;
    else if (phone_) mx = safe_.x + 8 * ppp_;
    for (const auto& l : messageLog_) {
        if (classic) break;  // drawn by the original UI
        // One font pixel per window point (2x2 output pixels at Render resolution: Full on Retina).
        text_->draw(l.text, mx, my, render::Colour{240, 225, 190, 255}, ppp_);
        my += text_->height(ppp_) + 3 * ppp_;
    }
    const auto end = myEndState();
    if (end != game::GameEnd::None && !(cfg_.split && !cfg_.split->bothEnded() && endClock_ > 5)) {  // (split screen: the other one plays on)
        // UI_ENG.R16 banners: frames with "MISSION ACCOMPLISHED" / "MISSION FAILED".
        const int frame = end == game::GameEnd::Won ? kWonBannerFrame : kLostBannerFrame;
        if (const auto* sp = uiSprites_->get(frame, -1)) {
            const float sc = classic ? cam_.zoom : 3 * ppp_;
            const SDL_FRect dst{viewW_ / 2.0f - sp->width * sc / 2, viewH / 3.0f, sp->width * sc, sp->height * sc};
            SDL_RenderTexture(r_, sp->texture, nullptr, &dst);
        } else {
            const char* msg = end == game::GameEnd::Won ? "MISSION ACCOMPLISHED" : "MISSION FAILED";
            text_->draw(msg, viewW_ / 2.0f - text_->width(msg, 3 * ppp_) / 2, viewH / 3.0f, render::Colour{255, 200, 90, 255}, 3 * ppp_);
        }
    }
    SDL_SetRenderClipRect(r_, nullptr);
    if (classic) {
        SDL_SetRenderViewport(r_, nullptr);
        std::vector<std::string> lines;  // the original keeps at most 5 message slots
        for (std::size_t i = messageLog_.size() > 5 ? messageLog_.size() - 5 : 0; i < messageLog_.size(); ++i)
            lines.push_back(messageLog_[i].text);
        // The repair/sell modes show as mouse cursors (cursorAt), not as a marker.
        classic_->extendedQueue = ruleExtendedQueue();
        classic_->navigateWithoutRadar = minimapNavigate();  // Minimap without radar
        // Game__MainLoopFrame: no tooltips while a page (pause menu, cheats) is open.
        classic_->tooltips = !paused_ && end == game::GameEnd::None;
        classic_->shroudShown = mapRenderer_->showShroud;
        classic_->skirmish = data_->start.skirmish;
        classic_->upgradePulse = upgradePulse();
        // Gamepad (docs/gamepad.md, the PS1's sidebar while the map has focus): the map drawn under the sidebar column
        // is kept and laid over the drawn sidebar at 50 % (= the sidebar at 50 % over the map).
        const SDL_Rect padCol{panelX_, render::ClassicSidebar::kOptionsBarH,
                              render::ClassicSidebar::kSidebarW, gameH_ - render::ClassicSidebar::kOptionsBarH};
        const bool padSee = padSidebar_ == 1 && classicTarget_ && padCol.w > 0 && padCol.h > 0;
        if (padSee) {
            float tw = 0, th = 0;
            if (padSideTex_) SDL_GetTextureSize(padSideTex_, &tw, &th);
            if (!padSideTex_ || int(tw) != padCol.w || int(th) != padCol.h) {
                if (padSideTex_) SDL_DestroyTexture(padSideTex_);
                padSideTex_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, padCol.w, padCol.h);
            }
            if (padSideTex_) {
                SDL_SetRenderTarget(r_, padSideTex_);
                const SDL_FRect src{float(padCol.x), float(padCol.y), float(padCol.w), float(padCol.h)};
                SDL_BlendMode was = SDL_BLENDMODE_BLEND;
                SDL_GetTextureBlendMode(classicTarget_, &was);
                SDL_SetTextureBlendMode(classicTarget_, SDL_BLENDMODE_NONE);
                SDL_RenderTexture(r_, classicTarget_, &src, nullptr);
                SDL_SetTextureBlendMode(classicTarget_, was);
                SDL_SetRenderTarget(r_, classicTarget_);
                SDL_SetRenderViewport(r_, nullptr);
            }
        }
        classic_->draw(world, playerSide_, cam.x, cam.y, lines, 0, rawMouseX_, rawMouseY_, minimap_->large());
        if (padSee && padSideTex_) {
            SDL_SetRenderViewport(r_, nullptr);
            SDL_SetRenderClipRect(r_, nullptr);
            SDL_SetRenderScale(r_, 1.0f, 1.0f);
            SDL_SetTextureBlendMode(padSideTex_, SDL_BLENDMODE_BLEND);
            SDL_SetTextureAlphaMod(padSideTex_, 128);
            const SDL_FRect dst{float(padCol.x), float(padCol.y), float(padCol.w), float(padCol.h)};
            SDL_RenderTexture(r_, padSideTex_, nullptr, &dst);
        }
        if (classicTarget_) {
            SDL_SetRenderTarget(r_, render::screenTarget());  // the window, or the EDR canvas (render/hdr.hpp)
            SDL_SetRenderViewport(r_, nullptr);
            SDL_SetRenderClipRect(r_, nullptr);
            SDL_SetRenderDrawColor(r_, 0, 0, 0, 255);
            SDL_RenderClear(r_);
            // Whole multiples: nearest; other factors: pixel-art filtering (sharp, even pixels);
            // smaller than the game resolution: linear.
            const float s = present_.w / float(gameW_);
            SDL_SetTextureScaleMode(classicTarget_, s < 1.0f    ? SDL_SCALEMODE_LINEAR
                                                    : s == std::floor(s) ? SDL_SCALEMODE_NEAREST
                                                                         : SDL_SCALEMODE_PIXELART);
            // Screen shake (0x42f800 called with gScreenShakeOffset): the whole frame is copied
            // shifted vertically by -2..2 game pixels; the exposed rows stay black.
            const int o = std::clamp(world.screenShakeOffset(), -gameH_ + 1, gameH_ - 1);
            if (o == 0) {
                SDL_RenderTexture(r_, classicTarget_, nullptr, &present_);
            } else {
                const float k = present_.h / float(gameH_);
                const SDL_FRect src{0, float(o < 0 ? -o : 0), float(gameW_), float(gameH_ - std::abs(o))};
                const SDL_FRect dst{present_.x, present_.y + (o > 0 ? o * k : 0.0f), present_.w,
                                    (gameH_ - std::abs(o)) * k};
                SDL_RenderTexture(r_, classicTarget_, &src, &dst);
            }
        }
        if (!lastEnemies_.empty() || !partners_.empty() || !netPings_.empty() || ping_.drawing) {  // "Show last enemies" and the co-op marks
            SDL_SetRenderViewport(r_, nullptr);                                    // on the original radar (window pixels)
            SDL_SetRenderClipRect(r_, nullptr);
            SDL_SetRenderScale(r_, 1.0f, 1.0f);
            const float k = gameW_ > 0 ? present_.w / float(gameW_) : 1.0f;
            const auto toRadar = [&](float x, float y, float& sx, float& sy) {
                float gx = 0, gy = 0;
                if (!classic_->worldToRadar(x, y, world, playerSide_, gx, gy)) return false;
                sx = present_.x + gx * k;
                sy = present_.y + gy * k;
                return true;
            };
            drawLastEnemyBlips(toRadar, std::max(1.0f, k));
            drawPartnerMinimap(toRadar, std::max(1.0f, k));
        }
        if (tacticalPaused_ && !paused_) {  // Original look: the same mark over the battlefield's top
            const SDL_Rect bf = battlefieldRect();
            const float k = gameW_ > 0 ? present_.w / float(gameW_) : 1.0f;
            drawTacticalPauseMark(bf.x + bf.w / 2.0f, bf.y + 24 * k, std::max(1.0f, k * 0.5f));
        }
        if (paused_) drawPauseMenu(ui);
        else if (end != game::GameEnd::None) drawEndPrompt(ui);
        return;
    }

    // Enhanced in-game UI (docs/enhanced-graphics.md "In-game UI"): the right-hand column (minimap,
    // command buttons, production panel) and the top readouts.
    skin_->setHouse(compactSidebar_ ? render::sideColour(world, playerSide_) : world.sides()[playerSide_].house);
    render::setUiLanguage(uiTextLanguage(settings_));
    if (phone_) {
        renderPhoneUi(world);
        if (world.veterancy() && end == game::GameEnd::None) veteranInfo(nullptr, my);
        if (tacticalPaused_ && !paused_)
            drawTacticalPauseMark(safe_.x + safe_.w / 2, hud_->barBottom() + 8 * ppp_, skin_->ts());
        if (paused_) drawPauseMenu(ui);
        else if (end != game::GameEnd::None) drawEndPrompt(ui);
        return;
    }
    command_->setUpgradePulse(upgradePulse());
    command_->drawBlock(world, playerSide_, cursorMode_, sidebar_->upgradesShown(), sidebar_->starportShown(), mouseX_,
                        mouseY_);
    // The radar follows the original's rule (outpost and power >= 100 %, World::radarActive);
    // off: a "radar offline" screen fading in over 64 frames (the original fades its house logo
    // in, FUN_00425fa0).
    if (minimapLive()) {
        // Minimap without radar: Navigate (not original, like the PS1 version): with the radar off a black
        // box with only the camera rectangle - nothing revealed; clicks move the camera only.
        radarFade_ = 0;
        updateMinimap(world, playerSide_, !world.radarActive(playerSide_));
        skin_->fill(minimapArea_, render::Colour{4, 4, 4, 255});
        std::vector<SDL_FPoint> footprint;
        minimap_->draw(minimapArea_, cam_, viewW_, viewH, 1.0f, true, viewFootprint3D(footprint) ? &footprint : nullptr,
                       compactSidebar_);
        if (compactSidebar_) render::compact::radarGrid(*skin_, minimap_->placement(minimapArea_, true));
        // "Show last enemies": also in the Navigate box without a radar (finding them is the point).
        drawLastEnemyBlips([&](float x, float y, float& sx, float& sy) { return minimap_->worldToScreen(x, y, sx, sy); }, ppp_);
        drawPartnerMinimap([&](float x, float y, float& sx, float& sy) { return minimap_->worldToScreen(x, y, sx, sy); }, ppp_);
    } else {
        if (radarFade_ == 0) radarFade_ = 1;
        skin_->radarOff(minimapArea_, float(std::min(radarFade_, 64)) / 64.0f, render::tr("RADAR OFFLINE"));
        if (radarFade_ < 0x41) ++radarFade_;
    }
    sidebar_->extendedQueue = ruleExtendedQueue();
    sidebar_->buildTicksPerSecond = ruleTicksPerSecond();
    drawRadarTools();
    const float blockBottom = command_->blockBottom();
    sidebar_->draw(SDL_FRect{float(panelX_), blockBottom, float(hudBounds_.right - panelX_), float(outH_) - blockBottom}, world, playerSide_,
                   mouseX_, mouseY_, compactSidebar_, fieldOrders(), settings_.productionColumns() && !padPanel_);
    command_->drawTopBar(world, playerSide_, mouseX_, mouseY_);
    if (fieldOrders()) {
        const int target = cursorMode_ == 4 || cursorMode_ == 5 ? weaponBehaviour_ : -1;
        sidebar_->drawFieldStrip(command_->creditsRect(), world, playerSide_, mouseX_, mouseY_, target);
    }
    const auto dock = settings_.activeProducerDock();
    if (fieldOrders() && dock != Settings::ProducerDock::Off && !phone_ &&
        !padSidebar_ && placingType_ < 0 && cursorMode_ == 0 && !sidebar_->drawerOpen() && !cfg_.presetPreview) {
        const float gap = skin_->px(4);
        const float width = hudBounds_.right - panelX_ - 2 * gap;
        const auto cash = command_->creditsRect();
        const bool money = dock == Settings::ProducerDock::Credits;
        const float x = money ? cash.x + cash.w - width : panelX_ + gap;
        const float y = (money ? std::max(cash.y + cash.h, sidebar_->fieldBottom()) : blockBottom) + gap;
        producers_.layout(world, playerSide_, {x, y, width, outH_ - y - gap});
        producers_.draw(*skin_, *sidebar_, world, playerSide_, mouseX_, mouseY_);
    } else producers_.hide();
    if (tacticalPaused_ && !paused_)  // below the classic view's caption
        drawTacticalPauseMark(viewW_ / 2.0f, command_->topBarH() + skin_->px(peek ? 26 : 8), skin_->ts());
    if (!paused_ && end == game::GameEnd::None) drawProductionMenu();
    else productionMenu_.hide();
    if (!paused_ && end == game::GameEnd::None) drawFieldOrdersHint();
    // Hover tooltips (panel icons / buttons); not over menus.
    if (!paused_ && end == game::GameEnd::None) {
        const game::Unit* focus = nullptr;
        if (fieldOrders() && producers_.contains(mouseX_, mouseY_)) {
            const auto* hot = producers_.hit(mouseX_, mouseY_);
            producers_.tooltip(*skin_, *sidebar_, world, playerSide_, mouseX_, mouseY_,
                               hot ? std::min(float(panelX_), hot->area.x) : float(panelX_), float(outH_));
        } else if (sidebar_->contains(mouseX_, mouseY_)) {
            sidebar_->drawTooltip(mouseX_, mouseY_, world, playerSide_, float(compactSidebar_ ? panelX_ : hudBounds_.right), float(outH_),
                                  gamepadInput_ || kTouchPlatform || settings_.tvControls());
        } else if (auto tip = command_->tooltipAt(mouseX_, mouseY_, world, playerSide_); !tip.empty()) {
            const int right = compactSidebar_ && mouseX_ >= panelX_ ? panelX_ : hudBounds_.right;
            skin_->tooltip(tip, mouseX_, mouseY_, float(right), float(outH_));
        } else if (!touchInput_ && !leftDown_ && !dragging_ && !middleDrag_ && !touchPlacing() && cursorMode_ == 0 &&
                   mouseX_ >= 0 && mouseY_ >= 0 && mouseY_ < viewH_ && !overUi(mouseX_, mouseY_)) {
            float wx, wy;
            screenToWorld(mouseX_, mouseY_, wx, wy);
            const int tx = int(std::floor(wx / 32)), ty = int(std::floor(wy / 32));
            int side, index;
            if (world.inBounds(tx, ty) && (!mapRenderer_->showShroud || (world.shroudOf(world.viewSide(), tx, ty) & 0xF) != 1) &&
                !fogHidesAt(int(wx), int(wy))) {
                if (world.veterancy()) focus = world.unitAt(int(wx), int(wy), side, index);
                // Unit names on hover (Settings::unitNames; DaveKing12345, GitHub #96): as the buildings' names below.
                const game::Unit* named = settings_.unitNames && !focus ? world.unitAt(int(wx), int(wy), side, index) : nullptr;
                if (named && !(named->flags & game::unit_flags::kExcluded) &&
                    !((named->flags & game::unit_flags::kCloaked) && world.diplomacy(world.viewSide(), side) != 0))
                    skin_->tooltip({{sidebar_->unitName(world, named->type), render::UiSkin::kGold}}, mouseX_, mouseY_,
                                   float(viewW_), float(viewH_));
                else if (const auto* b = world.buildingAt(tx, ty, side, index);
                    b && !focus && !(side == playerSide_ && productionMenu_.shows(index)))
                    skin_->tooltip({{sidebar_->buildingName(world, b->type), render::UiSkin::kGold}}, mouseX_, mouseY_,
                                   float(viewW_), float(viewH_));
            }
        }
        if (world.veterancy()) veteranInfo(focus, my);
    }

    if (paused_) drawPauseMenu(ui);
    else if (end != game::GameEnd::None) drawEndPrompt(ui);
}

Session::CursorChoice Session::cursorAt(float x, float y) {
    layout();
    CursorChoice c;
    const bool classic = classicUi();
    if (classic) {
        toGame(x, y);
        c.scale = present_.w > 0 ? present_.w / float(gameW_) : 1.0f;  // one game pixel
    } else {
        // Enhanced: the original cursor size in screen points (one original pixel per point,
        // like a system cursor), independent of the window size and the map zoom.
        SDL_Window* win = SDL_GetRenderWindow(r_);
        c.scale = win ? std::max(1.0f, SDL_GetWindowPixelDensity(win)) : 1.0f;
        c.hq = true;
    }
    game::World& world = *world_;
    if (paused_ || myEndState() != game::GameEnd::None) {  // menus / prompts: the pointer
        lastCursor_ = render::Cursor::Arrow;
        return c;
    }
    // While the left button is held on the battlefield (DAT_00516458) the cursor stays as it was.
    if (leftDown_) {
        c.id = lastCursor_;
        return c;
    }
    render::CursorQuery q;
    q.side = playerSide_;
    q.mode = placingType_ >= 0 || (cheatMenu_ && cheatMenu_->placing()) ? 1 : cursorMode_;
    q.modernControls = settings_.controls == Settings::Controls::Modern && !gamepadInput_;
    q.shroud = mapRenderer_->showShroud;
    const SDL_Keymod mod = SDL_GetModState();
    q.ctrl = (mod & SDL_KMOD_CTRL) != 0;
    q.shift = (mod & SDL_KMOD_SHIFT) != 0;
    q.alt = (mod & SDL_KMOD_ALT) != 0;
    q.attackMove = attackMoveActive();
    float mx = x, my = y;
    if (classic) {
        q.overBattlefield = classic_->inBattlefield(x, y);
        my -= float(mapTop_);
        int wx = 0, wy = 0;
        if (!q.overBattlefield) q.overRadar = radarOn() && classic_->radarToWorld(x, y, world, playerSide_, wx, wy);
    } else {
        q.overBattlefield = x >= 0 && y >= 0 && x < mapInputWidth() && y < viewH_ && !overUi(x, y);
        // The minimap stands for the original radar: the small radar-move ring while units are
        // selected and a click / right click there sends them (0x4433a0 off the battlefield: id 6).
        float mwx = 0, mwy = 0;
        if (!q.overBattlefield) q.overRadar = radarOn() && minimapPoint(x, y, mwx, mwy);  // (Navigate: the arrow)
    }
    if (q.overBattlefield) {
        float wx = 0, wy = 0;
        screenToWorld(mx, my, wx, wy);
        q.worldX = int(wx);
        q.worldY = int(wy);
    }
    c.id = render::pickCursor(world, q);
    if (q.mode == 0) c.id = render::scrollCursor(c.id, scrollDx_, scrollDy_, scrollBlockedX_, scrollBlockedY_);
    lastCursor_ = c.id;
    return c;
}

void Session::drawEndPrompt(Ui& ui) {
    if (cfg_.split) { drawSplitEnd(ui); return; }  // session_split.cpp
    if (endMovie_ == EndMovie::Waiting) {  // Cutscenes: Together: the result waits for every human's movie
        drawEndWaiting(ui);
        return;
    }
    Ui::ModernScope modern(ui);
    const Uint64 now = SDL_GetTicks();
    if (!endSeenAt_) endSeenAt_ = now;
    if (now - endSeenAt_ < 1500) {
        ui.takeBack();
        ui.takeActivate();
        return;
    }
    // Game__MainLoopFrame 0x448550: a lost skirmish asks REPLAY_MISSION (Replay.uil) over the
    // battlefield: Yes restarts, No leaves (LOADMISSION -> the result page).
    if (classicUi() && data_->start.skirmish && myEndState() == game::GameEnd::Lost) {
        ensurePages(ui);
        if (!replayShown_) {
            replayShown_ = true;
            pages_->openReplayPrompt();
        }
        const InGameAction a = pages_->frame();
        if (a.kind == InGameAction::Restart) requestRestart();
        else if (a.kind == InGameAction::Abort || a.kind == InGameAction::Resume) result_ = SessionResult::QuitToMenu;
        return;
    }
    ui.textScale = Ui::labelScaleFor(outW_, outH_);
    if (phone_) phoneMenu(ui);
    const std::string msg = render::tr("Click or press Enter to return to the menu");
    const float s = ui.textScale;
    const float w = ui.textWidth(msg, s) + 40, h = ui.textHeight(s) + 18;
    const SDL_FRect box{viewW_ / 2.0f - w / 2, viewH_ / 3.0f + 31 * 3 + 30, w, h};
    ui.panel(box);
    const float pulse = 0.65f + 0.35f * std::sin(now / 300.0f);
    ui.text(msg, box.x + w / 2, box.y + 9, Colour{255, 226, 170, static_cast<unsigned char>(255 * pulse)}, s, Align::Centre);
    if (ui.clicked() || ui.takeActivate() || ui.takeBack()) result_ = SessionResult::QuitToMenu;
}

void Session::openCheats(bool fromPause) {
    if (!cheatMenu_) cheatMenu_ = std::make_unique<CheatMenu>(data_->templates, &data_->colours);
    cheatMenu_->setViewFlags(&mapRenderer_->showMarkers, &mapRenderer_->showShroud);
    cheatMenu_->open(*world_, playerSide_);
    cheatMenu_->setTicksPerSecond(ruleTicksPerSecond());
    cheatsFromPause_ = fromPause;
    cheatsOpen_ = true;
    setPaused(true);
}

void Session::drawCheats(Ui& ui) {
    auto* portraits = appliedGraphics_ == Settings::Graphics::Original ? sprites_.get() : iconSprites_.get();
    switch (cheatMenu_->frame(ui, *world_, playerSide_, portraits, outW_, outH_)) {
    case CheatMenu::Result::None: break;
    case CheatMenu::Result::Close:
        cheatsOpen_ = false;
        if (cheatsFromPause_) pauseOpened_ = true;
        else setPaused(false);
        break;
    case CheatMenu::Result::Place:
        cheatsOpen_ = false;
        placingType_ = -1;
        cursorMode_ = 0;
        setPaused(false);
        break;
    }
}

Session::PhoneMenu Session::phoneMenu(Ui& ui) const {
    PhoneMenu m;
    m.d = ppp_ * Settings::phoneMenuScale(settings_.uiScale, float(outW_) / ppp_, float(outH_) / ppp_);
    const float in = std::round(6 * ppp_);
    m.box = SDL_FRect{std::round(safe_.x + in), std::round(safe_.y + in), std::round(safe_.w - 2 * in), std::round(safe_.h - 2 * in)};
    ui.textScale = std::ceil(16 * m.d / 12.5f * 4 - 0.01f) / 4;
    ui.bodyScale = std::ceil(14 * m.d / 12.5f * 4 - 0.01f) / 4;
    return m;
}

std::vector<SDL_FRect> Session::phoneMenuButtons(Ui& ui, const std::string& title, const std::string& sub, int n) const {
    const PhoneMenu m = phoneMenu(ui);
    const float d = m.d, pad = 10 * d, gap = 7 * d, ts = ui.textScale * 1.2f;
    const int lines = 1 + n / 2;
    const float head = ui.textHeight(ts) + 4 * d + ui.textHeight(ui.bodyScale) + 8 * d;
    const float bh = std::floor(std::min(48 * d, (m.box.h - 2 * pad - head - (lines - 1) * gap) / lines));
    const float w = std::min(m.box.w, 640 * d), h = 2 * pad + head + lines * bh + (lines - 1) * gap;
    const SDL_FRect box{std::round(m.box.x + (m.box.w - w) / 2), std::round(m.box.y + (m.box.h - h) / 2), w, h};
    ui.panel(box);
    ui.text(title, box.x + w / 2, box.y + pad, theme::kTitle, ts, Align::Centre);
    ui.text(ui.ellipsize(sub, w - 2 * pad, ui.bodyScale), box.x + w / 2, box.y + pad + ui.textHeight(ts) + 4 * d, theme::kDim, ui.bodyScale,
            Align::Centre);
    std::vector<SDL_FRect> out;
    const float x = box.x + pad, y = box.y + pad + head, full = w - 2 * pad, half = (full - gap) / 2;
    for (int i = 0; i < n; ++i)
        out.push_back(i == 0 ? SDL_FRect{x, y, full, bh}
                             : SDL_FRect{x + float((i - 1) % 2) * (half + gap), y + float(1 + (i - 1) / 2) * (bh + gap), half, bh});
    return out;
}

// The menu's panel with "PAUSED" and the game's name.
void Session::drawPauseBox(Ui& ui, const PauseGrid& g) {
    const float s = g.scale;
    const std::string title = data_->start.title.empty() ? data_->start.map : data_->start.title;
    ui.panel(g.box);
    const float ts = ui.textScale + 1;
    ui.text(render::tr("PAUSED"), g.box.x + g.box.w / 2, g.box.y + 18 * s, theme::kTitle, ts, Align::Centre);
    ui.text(ui.ellipsize(title, g.box.w - 30 * s, s), g.box.x + g.box.w / 2, g.box.y + 22 * s + ui.textHeight(ts) + 6 * s, theme::kDim, s,
            Align::Centre);
}

void Session::drawPauseMenu(Ui& ui) {
    // Our own pages (Enhanced pause menu / options / slots, the cheat menu in any mode) use the
    // TrueType UI font. The Original single-player menus use the bitmap font.
    const bool modernPage = settings_.enhancedMenus() || net_ || pauseOptions_;
    Ui::ModernScope modern(ui, modernPage || (cheatsOpen_ && cheatMenu_));
    if (testRestart_) {  // D2K_TEST_RESTART: the button's request (update() restarts, then probes the picking)
        testRestart_ = false;
        requestRestart();
        return;
    }
    if (cheatsOpen_ && cheatMenu_) { drawCheats(ui); return; }
    if (!modernPage) { drawOriginalMenu(ui); return; }
    if (pauseOpened_) {
        ui.resetFocus(0);
        pauseOpened_ = false;
    }
    if (pauseOptions_ && hudEditor_.active) {
        const SDL_FRect frame = classicUi() ? present_ : SDL_FRect{0, 0, float(outW_), float(outH_)};
        hudEditor_.draw(ui, settings_, outW_, outH_, frame, classicUi() ? gameW_ : outW_, classicUi() ? gameH_ : outH_);
        if (!hudEditor_.active) ui.resetFocus(pauseOptionsTab_);
        return;
    }
    if (pauseOptions_ && liveAdjust_) { drawLiveAdjust(ui); return; }  // undimmed: the picture is what it adjusts
    ui.fill(SDL_FRect{0, 0, float(outW_), float(outH_)}, Colour{0, 0, 0, 150});
    if (pauseOptions_) { drawPauseOptions(ui); return; }
    if (pauseSlots_) { drawPauseSlots(ui); return; }
    if (pauseBriefing_) { drawPauseBriefing(ui); return; }
    if (cfg_.split) { drawSplitPauseMenu(ui); return; }  // session_split.cpp
    if (net_ && net_->session) { drawNetPauseMenu(ui); return; }  // a network game: its own Esc menu (session_net.cpp)
    const float s = Ui::bodyScaleFor(outW_, outH_);
    ui.textScale = Ui::labelScaleFor(outW_, outH_);
    const bool briefing = hasBriefing();  // campaign / custom missions (not skirmish: INGAME_SKIRMISH)
    const int kRows = 7 + (ruleCheats() ? 1 : 0) + (briefing ? 1 : 0);
    const PauseGrid grid = pauseGrid(float(outW_), float(outH_), s, kRows);
    std::vector<SDL_FRect> phoneRows;
    if (phone_) phoneRows = phoneMenuButtons(ui, render::tr("PAUSED"), data_->start.title.empty() ? data_->start.map : data_->start.title, kRows);
    else drawPauseBox(ui, grid);
    auto row = [&](int i) { return phone_ ? phoneRows[std::size_t(i)] : grid.row(i); };
    if (ui.takeBack()) { setPaused(false); return; }
    if (ui.button(row(0), render::tr("Resume"), ButtonStyle::Primary)) setPaused(false);
    if (ui.button(row(1), render::tr("Options"))) { pauseOptions_ = true; ui.resetFocus(0); }
    // The original's in-game menu has a Briefing button (INGAME -> RECAP; not in INGAME_SKIRMISH).
    const int o = briefing ? 1 : 0;
    if (briefing && ui.button(row(2), render::tr("Mission briefing"))) { openBriefing(); ui.resetFocus(0); }
    // The original's in-game menu offers Save / Load as well (UISaveGame FUN_00474e20).
    const bool canSave = myEndState() == game::GameEnd::None && !savesDir().empty() && !data_->start.editorTest;  // (off in an editor Test)
    if (ui.button(row(2 + o), render::tr("Save game"), ButtonStyle::Normal, canSave)) { openSlots(true); ui.resetFocus(0); }
    if (ui.button(row(3 + o), render::tr("Load game"))) { openSlots(false); ui.resetFocus(0); }
    if (ui.button(row(4 + o), render::tr("Restart mission"))) requestRestart();
    if (ui.button(row(5 + o), render::tr(data_->start.editorTest ? "Back to editor" : "Quit to main menu"))) result_ = SessionResult::QuitToMenu;
    if (ui.button(row(6 + o), render::tr("Quit game"))) result_ = SessionResult::QuitApp;
    if (ruleCheats() &&
        ui.button(row(7 + o), render::tr("Cheats"), ButtonStyle::Subtle, myEndState() == game::GameEnd::None))
        openCheats(true);
}

void Session::openSlots(bool saving) {
    pauseSlots_ = saving ? 1 : 2;
    pauseOptions_ = false;
    slots_ = listSaveSlots(!saving);  // loading: the autosaves too (never written by hand)
    slotStatus_.clear();
    slotScroll_ = 0;
    // Saving: the first empty slot (else the oldest); loading: the newest save.
    slotSel_ = 0;
    std::int64_t best = saving ? INT64_MAX : INT64_MIN;
    bool foundEmpty = false;
    for (const SaveSlot& sl : slots_) {
        if (saving && !sl.used && !foundEmpty) { slotSel_ = sl.index; foundEmpty = true; }
        if (!sl.valid || foundEmpty) continue;
        if (saving ? sl.meta.savedAt < best : sl.meta.savedAt > best) { best = sl.meta.savedAt; slotSel_ = sl.index; }
    }
}

// Save / load slot page of the pause menu.
void Session::drawPauseSlots(Ui& ui) {
    const bool saving = pauseSlots_ == 1;
    float s = Ui::bodyScaleFor(outW_, outH_);
    ui.textScale = Ui::labelScaleFor(outW_, outH_);
    ui.bodyScale = ui.textScale;
    PhoneMenu pm;
    if (phone_) {
        pm = phoneMenu(ui);
        s = pm.d;
    }
    const float w = phone_ ? pm.box.w : std::min(620 * s, outW_ - 20.0f), bh = 40 * s;
    const float rowH = std::round(ui.textHeight(ui.bodyScale) + 10 * ui.bodyScale);  // Ui::list row height
    // (a phone: the panel fills the screen, title and buttons closer to its edges)
    const float listTop = phone_ ? 12 * s + ui.textHeight(ui.textScale * 1.2f) : 80 * s;
    const float listH = phone_ ? pm.box.h - listTop - bh - 14 * s : std::min(kSaveSlots * rowH + 8 * s, outH_ - 220 * s);
    const float h = 80 * s + listH + 16 * s + ui.textHeight(ui.textScale) + 16 * s + bh + 24 * s;
    const SDL_FRect box = phone_ ? pm.box : SDL_FRect{std::round(outW_ / 2.0f - w / 2), std::round(outH_ / 2.0f - h / 2), w, h};
    ui.panel(box);
    const float ts = phone_ ? ui.textScale * 1.2f : ui.textScale + 1;
    ui.text(render::tr(saving ? "SAVE GAME" : "LOAD GAME"), box.x + w / 2, box.y + (phone_ ? 6 : 18) * s, theme::kTitle, ts, Align::Centre);
    std::vector<ListRow> rows;
    for (const SaveSlot& sl : slots_) rows.push_back({slotTitle(sl, true),
                        sl.used && !sl.valid
                            ? std::string(render::tr(sl.error.find("version") != std::string::npos ? "incompatible version"
                                                                                                    : "unreadable"))
                            : slotDetail(sl),
                        saving || sl.valid});
    const SDL_FRect listR{box.x + 20 * s, box.y + listTop, w - 40 * s, listH};
    const float oldMinRow = ui.minRowH;
    if (phone_) ui.minRowH = std::round(40 * ppp_);
    const int activated = ui.list(listR, rows, slotSel_, slotScroll_);
    ui.minRowH = oldMinRow;
    const bool selValid = slotSel_ >= 0 && slotSel_ < int(slots_.size());
    const SaveSlot* sel = selValid ? &slots_[slotSel_] : nullptr;
    const float statusW = phone_ ? w - 420 * s : w - 40 * s;  // (a phone: between the two buttons)
    const float statusY = phone_ ? listR.y + listR.h + 7 * s + (bh - ui.textHeight(ui.textScale)) / 2 : listR.y + listR.h + 12 * s;
    if (!slotStatus_.empty())
        ui.text(ui.ellipsize(slotStatus_, statusW, ui.textScale), box.x + w / 2, statusY, theme::kAccent, ui.textScale,
                Align::Centre);
    else if (saving && sel && sel->used)
        ui.text(phone_ ? ui.ellipsize(render::tr("This overwrites the selected save"), statusW, ui.textScale)
                       : std::string(render::tr("This overwrites the selected save")),
                box.x + w / 2, statusY, theme::kDim, ui.textScale, Align::Centre);
    const float by = phone_ ? listR.y + listR.h + 7 * s : statusY + ui.textHeight(ui.textScale) + 16 * s;
    const bool back = ui.button(SDL_FRect{box.x + 20 * s, by, 180 * s, bh}, render::tr("Back"));
    const bool canAct = sel && (saving || sel->valid);
    const char* label = render::tr(saving ? (sel && sel->used ? "Overwrite" : "Save") : "Load");
    const bool act = ui.button(SDL_FRect{box.x + w - 200 * s, by, 180 * s, bh}, label, ButtonStyle::Primary, canAct) ||
                     (activated >= 0 && canAct);
    if (back || ui.takeBack()) {
        pauseSlots_ = 0;
        ui.resetFocus((saving ? 2 : 3) + (hasBriefing() ? 1 : 0));
        return;
    }
    if (!act) return;
    if (saving) {
        std::string err;
        if (saveToSlot(slotSel_, err)) {
            slots_ = listSaveSlots();
            slotStatus_ = render::trf("Saved to slot %d", slotSel_ + 1);
        } else {
            slotStatus_ = std::string(render::tr("Save failed:")) + " " + err;
        }
    } else {
        const auto mods = saveModNotice(sel->meta);
        if (mods.blocked) { notice_ = mods.text; return; }
        loadSlot_ = slotSel_;
        result_ = SessionResult::LoadGame;
    }
}

void Session::openBriefing() {
    pauseBriefing_ = true;
    pauseOptions_ = false;
    pauseSlots_ = 0;
    briefingScroll_ = 0;
}

// Mission briefing page of the Enhanced pause menu (the original's RECAP page, in our style):
// the mission title, the briefing text (wrapped, scrolls by wheel / drag / scroll bar / Up-Down).
void Session::drawPauseBriefing(Ui& ui) {
    buildBriefing();
    float s = Ui::bodyScaleFor(outW_, outH_);
    ui.textScale = Ui::labelScaleFor(outW_, outH_);
    ui.bodyScale = ui.textScale;
    PhoneMenu pm;
    if (phone_) {
        pm = phoneMenu(ui);
        s = pm.d;
        ui.bodyScale = ui.textScale;
    }
    const float w = phone_ ? pm.box.w : std::min(680 * s, outW_ - 20.0f), bh = 40 * s, pad = (phone_ ? 8 : 20) * s;
    const float h = phone_ ? pm.box.h : std::min(560 * s, outH_ - 20.0f);
    const SDL_FRect box = phone_ ? pm.box : SDL_FRect{std::round(outW_ / 2.0f - w / 2), std::round(outH_ / 2.0f - h / 2), w, h};
    ui.panel(box);
    const float ts = phone_ ? ui.textScale * 1.2f : ui.textScale + 1;
    float y = box.y + 6 * s;
    if (!phone_) {  // (a phone: the room goes to the text)
        ui.text(render::tr("MISSION BRIEFING"), box.x + w / 2, box.y + 14 * s, theme::kAccent, ui.textScale, Align::Centre);
        y = box.y + 14 * s + ui.textHeight(ui.textScale) + 6 * s;
    }
    const std::string title = uiUtf8(data_->start.title.empty() ? data_->start.map : data_->start.title);
    ui.text(ui.ellipsize(title, w - 2 * pad, ts), box.x + w / 2, y, theme::kTitle, ts, Align::Centre);
    y += ui.textHeight(ts) + 4 * s;
    if (!phone_ && !briefingHeading_.empty() && title.find(briefingHeading_) == std::string::npos) {
        ui.text(ui.ellipsize(briefingHeading_, w - 2 * pad, ui.textScale), box.x + w / 2, y, theme::kDim, ui.textScale,
                Align::Centre);
        y += ui.textHeight(ui.textScale) + 4 * s;
    }
    y += 6 * s;
    ui.fill({box.x + pad, y, w - 2 * pad, 1}, Colour{theme::kEdge.r, theme::kEdge.g, theme::kEdge.b, 180});
    y += 10 * s;
    const float bottom = box.y + h - bh - 2 * pad;
    const SDL_FRect view{box.x + pad, y, w - 2 * pad - 10 * s, std::max(20.f, bottom - y)};
    const std::string txt = briefingText_.empty() ? std::string(render::tr("(No briefing text.)")) : briefingText_;
    const float scale = ui.bodyScale;
    const float textH = ui.wrapped(txt, {view.x, view.y, view.w, 1e6f}, theme::kText, scale, 0, false) + 6 * s;
    briefingScroll_ += float(ui.vertical()) * (ui.textHeight(scale) + 2) * 2;  // Up / Down (Back is the only widget)
    // (wheel, drag / flick, scroll bar via the scroll area; Ui::wrapped clips to the view itself)
    ui.beginScroll(view, briefingScroll_, textH, std::max(4.0f, 5 * s));
    ui.wrapped(txt, view, theme::kText, scale, briefingScroll_);
    ui.endScroll();
    const SDL_FRect back{box.x + w / 2 - 100 * s, box.y + h - bh - pad, 200 * s, bh};
    if (briefingScroll_ + view.h < textH - 1 && box.x + w - pad - ui.textWidth(render::tr("(scroll for more)"), ui.textScale) >
                                                    back.x + back.w + 8 * s)
        ui.text(render::tr("(scroll for more)"), box.x + w - pad, back.y + (bh - ui.textHeight(ui.textScale)) / 2,
                theme::kDim, ui.textScale, Align::Right);
    if (ui.button(back, render::tr("Back"), ButtonStyle::Primary) || ui.takeBack()) {
        pauseBriefing_ = false;
        ui.resetFocus(2);
    }
}

// In-game options (the original's Esc menu has game speed and scroll rate sliders too). The rows
// scroll (wheel, scroll bar, keyboard focus) when the window is too small; Back stays fixed below.
void Session::drawPauseOptions(Ui& ui) {
    float s = Ui::bodyScaleFor(outW_, outH_);
    ui.textScale = Ui::labelScaleFor(outW_, outH_);
    PhoneMenu pm;
    if (phone_) {
        pm = phoneMenu(ui);
        s = pm.d;
    }
    const float w = phone_ ? pm.box.w : std::min(880 * s, outW_ - 20.0f), rh = phone_ ? 42 * ppp_ : 34 * s, gap = (phone_ ? 3 : 6) * s;
    const float bh = 40 * (phone_ ? ppp_ : s), tabH = phone_ ? 38 * ppp_ : 34 * s, tabGap = (phone_ ? 4 : 10) * s;
    // The title's height above the tabs and the margin below Back (a phone: no title line, the tabs name the page).
    const float tabTop = (phone_ ? 6 : 70) * s, foot = (phone_ ? 6 : 24) * s;
    constexpr int kRows = kInGameOptionRows;  // the tallest tab (Graphics) sets the panel's height for all of them
    const float rowsH = kRows * (rh + gap) - gap + 8 * s;
    const float chrome = tabTop + 10 * s + tabH + tabGap + (phone_ ? 0 : 16) * s + bh + foot;  // title, tabs, gap, Back, bottom margin
    const float h = phone_ ? pm.box.h : std::min(chrome + rowsH, outH_ - 20.0f);
    const SDL_FRect box = phone_ ? pm.box : SDL_FRect{std::round(outW_ / 2.0f - w / 2), std::round(outH_ / 2.0f - h / 2), w, h};
    ui.panel(box);
    const float ts = ui.textScale + 1;
    if (!phone_) ui.text(render::tr("Options"), box.x + w / 2, box.y + 18 * s, theme::kTitle, ts, Align::Centre);
    // The tabs (the same set as the main menu's Options): General | Controls | Game rules | Graphics | Mods.
    {
        const float tw = (w - 46 * s - (kOptionsTabCount - 1) * 6 * s) / kOptionsTabCount;
        const int t = optionsTabStrip(ui, pauseOptionsTab_, [&](int i) { return SDL_FRect{box.x + 20 * s + i * (tw + 6 * s), box.y + tabTop, tw, tabH}; });
        if (t >= 0 && t != pauseOptionsTab_) {
            pauseOptionsTab_ = t;
            modOptions_ = {};
            pauseOptionsScroll_ = 0;
            ui.resetFocus(t);
        }
    }
    const int tab = std::clamp(pauseOptionsTab_, 0, kOptionsTabCount - 1);
    const SDL_FRect view{box.x + 14 * s, box.y + tabTop + 6 * s + tabH + tabGap, w - 34 * s, h - chrome + 4 * s};
    // Controls -> Key bindings: the editor over the tab's area; Back returns to the Controls tab.
    if (pauseKeysOpen_ && tab == static_cast<int>(OptionsTab::Controls)) {
        keyBindingsEditor(ui, settings_, pauseKeyEditor_, SDL_FRect{box.x + 20 * s, view.y, w - 40 * s, view.h}, rh, gap / 2);
        const SDL_FRect back{box.x + w / 2 - 100 * s, box.y + h - bh - foot, 200 * s, bh};
        if (!pauseKeyEditor_.busy() && (ui.button(back, render::tr("Back"), ButtonStyle::Primary) || ui.takeBack())) {
            pauseKeysOpen_ = false;
            ui.resetFocus(1);
        }
        return;
    }
    pauseKeysOpen_ = false;
    if (tab == static_cast<int>(OptionsTab::Mods)) {
        modOptions_.draw(ui, settings_, view, true);
    } else {
        // The scroll range is this tab's own rows (not the tallest tab's): no scroll bar when they fit.
        const int tabRows = tab == static_cast<int>(OptionsTab::General) ? kGeneralGameRows + 5
                            : tab == static_cast<int>(OptionsTab::Controls) ? controlsOptionRowCount(settings_)
                            : tab == static_cast<int>(OptionsTab::Rules) ? rulesOptionRowCount(settings_) + 1
                            : tab == static_cast<int>(OptionsTab::Interface) ? interfaceOptionRowCount(settings_)
                                                                               : pauseGraphicsRows_ >= 0 ? pauseGraphicsRows_  // (as last drawn: Stereo adds rows)
                                                                                               : kRows + stereoRowCount(settings_);
        const float tabContentH = tabRows * (rh + gap) - gap + 8 * s;
        const float y = ui.beginScroll(view, pauseOptionsScroll_, tabContentH, std::max(4.0f, 5 * s)) + 4 * s;
        auto row = [&](int i) { return SDL_FRect{box.x + 20 * s, y + i * (rh + gap), w - 46 * s, rh}; };
        if (tab == static_cast<int>(OptionsTab::General)) {
            const int n = generalGameRows(ui, settings_, row);
            ui.slider(row(n), render::tr("Music volume"), settings_.musicVolume);
            ui.slider(row(n + 1), render::tr("Sound volume"), settings_.soundVolume);
            ui.toggle(row(n + 2), render::tr("Sandworm electricity"), settings_.wormElectricity);
            int shuffle = settings_.musicShuffle ? 1 : 0;
            if (ui.choice(row(n + 3), render::tr("Skirmish music"), shuffle, {render::tr("Original (one track)"), render::tr("Shuffle")}))
                settings_.musicShuffle = shuffle == 1;
            if (ui.button(row(n + 4), render::tr("Next track"))) nextTrack_ = true;  // (not original; the key: Controls -> Next music track)
        } else if (tab == static_cast<int>(OptionsTab::Controls)) {
            controlsOptionRows(ui, settings_, row, [&] {
                pauseKeysOpen_ = true;
                pauseKeyEditor_ = KeyEditorState{};
            });
        } else if (tab == static_cast<int>(OptionsTab::Rules)) {
            // A game's rules are fixed when it starts: say so, and tag the rows that differ from the running game.
            // (a split screen game keeps its rules on Restart)
            if (!cfg_.split) ui.text(render::tr("Changes apply when the next game starts (also Restart)"), row(0).x + 4 * s, row(0).y + (rh - ui.textHeight(ui.textScale)) / 2,
                    theme::kAccent, ui.textScale);
            setRunningRules(&rulesRef_, cfg_.split != nullptr);
            rulesOptionRows(ui, settings_, [&](int i) { return row(i + 1); });
            setRunningRules(nullptr);
        } else if (tab == static_cast<int>(OptionsTab::Interface)) {
            interfaceOptionRows(ui, settings_, row);
        } else {
            setRunningRules(&rulesRef_, cfg_.split != nullptr);  // ("Building animation" with "Construction: On site")
            pauseGraphicsRows_ = inGameGraphicsRows(ui, settings_, row, hudEditor_);
            setRunningRules(nullptr);
        }
        ui.endScroll();
    }
    // Enhanced / 3D, Graphics tab: "Adjust on the battlefield" (the live adjust mode) beside Back.
    const bool adjust = settings_.enhanced() && tab == static_cast<int>(OptionsTab::Graphics);
    const float adjW = adjust ? std::min(w - 48 * s - 200 * s - 10 * s,
                                         std::max(200 * s, ui.textWidth(render::tr("Adjust on the battlefield"), ui.textScale) + 28 * s))
                              : 0.0f;
    const float pairW = adjust ? adjW + 10 * s + 200 * s : 200 * s;
    const SDL_FRect back{box.x + w / 2 - pairW / 2 + (adjust ? adjW + 10 * s : 0), box.y + h - bh - foot, 200 * s, bh};
    if (adjust && ui.button(SDL_FRect{back.x - 10 * s - adjW, back.y, adjW, bh}, render::tr("Adjust on the battlefield"))) {
        openLiveAdjust();
        return;
    }
    if (ui.button(back, render::tr("Back"), ButtonStyle::Primary) || ui.takeBack()) {
        pauseOptions_ = false;
        modOptions_ = {};
        // A style change may have left an old dialog on the Original stack.
        pauseOpened_ = !net_ && !settings_.enhancedMenus();
        OptionClips::release();
        ui.resetFocus(1);
    }
}

void Session::openLiveAdjust() {
    if (!settings_.enhanced()) return;  // the display adjustments are Enhanced / 3D only
    pauseOptions_ = true;
    liveAdjust_ = true;
    liveAdjustStart_ = LiveAdjustValues{settings_.brightness,       settings_.contrast,          settings_.gamma,
                                        settings_.saturation,       settings_.stereoSeparation, settings_.stereoConvergence,
                                        settings_.naturalGrade,     settings_.effectsIntensity};
    pauseOpened_ = true;  // the focus starts on the first control
}

// The live adjust bar: the battlefield above it is the frame itself (paused, undimmed), so every change shows at
// once. One row when everything fits, else the sliders in rows of as many as fit (4: a 2 x 2 grid on narrow screens),
// then the rest. Stereo 3D on (platform/stereo.hpp): Eye separation and Convergence too, after the picture sliders.
void Session::drawLiveAdjust(Ui& ui) {
    if (pauseOpened_) {
        ui.resetFocus(0);
        pauseOpened_ = false;
    }
    const auto close = [&] {
        liveAdjust_ = false;
        ui.resetFocus(0);
    };
    if (!settings_.enhanced()) { close(); return; }
    float s = Ui::bodyScaleFor(outW_, outH_);
    ui.textScale = Ui::labelScaleFor(outW_, outH_);
    if (phone_) {  // (one step smaller than the other pages: the bar must leave the battlefield visible)
        s = phoneMenu(ui).d;
        ui.textScale = ui.bodyScale;
    }
    const Settings::PresetValues before = settings_.presetValues();
    // The display adjustments need the half-float canvas pass, which Direct3D 12 does not get (render3d::gpuHdrOk).
    const bool picture = render3d::gpuHdrOk();
    const bool grade = settings_.threeD();
    const bool depth = settings_.threeD() && settings_.stereo != Settings::Stereo::Off && stereoFrame() != nullptr;
    const int nSliders = (picture ? 4 : 0) + (depth ? 2 : 0), nChoices = 1 + (grade ? 1 : 0);
    const float rh = 34 * s, gap = 8 * s, pad = 10 * s;
    // The battlefield's part of the screen (the Enhanced sidebar stays as it is; phones: the safe area).
    const float x0 = phone_ ? safe_.x : float(hudBounds_.left), x1 = phone_ ? safe_.x + safe_.w : float(std::max(panelX_, 64));
    const float bottom = phone_ ? safe_.y + safe_.h : float(outH_);
    const float avail = x1 - x0 - 2 * pad - 2 * 8 * s;
    // (Ui::slider gives the label about half the cell: a slider cell narrower than ~400 px leaves a stub track.)
    const float sliderMin = 400 * s, choiceMin = 230 * s, buttonW = 110 * s;
    const float oneRow = nSliders * sliderMin + nChoices * choiceMin + 2 * buttonW + (nSliders + nChoices + 1) * gap;
    const bool single = oneRow <= avail;
    // Slider rows: the fewest whose rows fit (at most two sliders a row on the narrowest screens).
    int sliderRows = nSliders == 0 ? 0 : 1;
    const int maxSliderRows = std::max(1, (nSliders + 1) / 2);
    while (!single && sliderRows > 0 && sliderRows < maxSliderRows) {
        const int perRow = (nSliders + sliderRows - 1) / sliderRows;
        if (perRow * sliderMin + (perRow - 1) * gap <= avail) break;
        ++sliderRows;
    }
    const int perSliderRow = sliderRows > 0 ? (nSliders + sliderRows - 1) / sliderRows : 0;
    const int rows = single ? 1 : sliderRows + 1;
    const float barH = rows * rh + (rows - 1) * gap + 2 * pad;
    const SDL_FRect bar{std::round(x0 + 8 * s), std::round(bottom - barH - 8 * s), std::round(x1 - x0 - 16 * s), std::round(barH)};
    ui.panel(bar);
    const float ix = bar.x + pad, iw = bar.w - 2 * pad;
    auto rowY = [&](int r) { return bar.y + pad + r * (rh + gap); };
    // Lays out n cells of the given weights across [ix, ix + iw) on row r.
    std::vector<SDL_FRect> cells;
    auto layoutRow = [&](int r, const std::vector<float>& weights) {
        float total = 0;
        for (float w : weights) total += w;
        const float room = iw - gap * float(weights.size() - 1);
        float x = ix;
        for (float w : weights) {
            const float cw = std::floor(room * w / total);
            cells.push_back(SDL_FRect{x, rowY(r), cw, rh});
            x += cw + gap;
        }
    };
    if (single) {
        std::vector<float> wts;
        for (int i = 0; i < nSliders; ++i) wts.push_back(sliderMin);
        for (int i = 0; i < nChoices; ++i) wts.push_back(choiceMin);
        wts.push_back(buttonW);
        wts.push_back(buttonW);
        layoutRow(0, wts);
    } else {
        for (int r = 0, left = nSliders; r < sliderRows; ++r, left -= perSliderRow)
            layoutRow(r, std::vector<float>(std::size_t(std::min(perSliderRow, left)), 1.0f));
        std::vector<float> wts(std::size_t(nChoices), choiceMin);
        wts.push_back(buttonW);
        wts.push_back(buttonW);
        layoutRow(sliderRows, wts);
    }
    std::size_t c = 0;
    if (picture) {
        ui.slider(cells[c++], render::tr("Brightness"), settings_.brightness, Settings::kMinDisplayAdjust,
                  Settings::kMaxDisplayAdjust, settings_.brightness > 0 ? "+" + std::to_string(settings_.brightness) : std::to_string(settings_.brightness));
        ui.slider(cells[c++], render::tr("Contrast"), settings_.contrast, Settings::kMinDisplayAdjust,
                  Settings::kMaxDisplayAdjust, settings_.contrast > 0 ? "+" + std::to_string(settings_.contrast) : std::to_string(settings_.contrast));
        char g[16];
        std::snprintf(g, sizeof g, "%.2f", double(settings_.gamma) / 100.0);
        ui.slider(cells[c++], render::tr("Gamma"), settings_.gamma, Settings::kMinGamma, Settings::kMaxGamma, g);
        ui.slider(cells[c++], render::tr("Saturation"), settings_.saturation, Settings::kMinDisplayAdjust,
                  Settings::kMaxDisplayAdjust, settings_.saturation > 0 ? "+" + std::to_string(settings_.saturation) : std::to_string(settings_.saturation));
    }
    if (depth) {  // the stereo depth: live on the 3D view behind the bar
        stereoSeparationSlider(ui, settings_, cells[c++]);
        stereoConvergenceSlider(ui, settings_, cells[c++]);
    }
    if (grade) {  // docs/3d-mode.md "Realistic grade" (Reimagined)
        int g = settings_.naturalGrade ? 1 : 0;
        if (ui.choice(cells[c++], render::tr("Colour grade"), g, {render::tr("Vivid"), render::tr("Realistic")})) settings_.naturalGrade = g == 1;
    }
    {
        int v = static_cast<int>(settings_.effectsIntensity);
        if (ui.choice(cells[c++], render::tr("Effects intensity"), v,
                      {render::tr("Clean"), render::tr("Balanced"), render::tr("Cinematic")}))
            settings_.effectsIntensity = static_cast<Settings::EffectsIntensity>(v);
    }
    const LiveAdjustValues& a = liveAdjustStart_;
    const bool changed = settings_.brightness != a.brightness || settings_.contrast != a.contrast || settings_.gamma != a.gamma ||
                         settings_.saturation != a.saturation || settings_.stereoSeparation != a.stereoSeparation ||
                         settings_.stereoConvergence != a.stereoConvergence || settings_.naturalGrade != a.naturalGrade ||
                         settings_.effectsIntensity != a.effectsIntensity;
    if (ui.button(cells[c++], render::tr("Reset"), ButtonStyle::Normal, changed)) {
        settings_.brightness = a.brightness, settings_.contrast = a.contrast, settings_.gamma = a.gamma;
        settings_.saturation = a.saturation, settings_.naturalGrade = a.naturalGrade, settings_.effectsIntensity = a.effectsIntensity;
        settings_.stereoSeparation = a.stereoSeparation, settings_.stereoConvergence = a.stereoConvergence;
    }
    settings_.noteGraphicsEdit(before);
    if (ui.button(cells[c++], render::tr("Done"), ButtonStyle::Primary) || ui.takeBack()) close();
}

}  // namespace d2k::platform
