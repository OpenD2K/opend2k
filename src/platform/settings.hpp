#pragma once
// User settings persisted as key=value lines in SDL_GetPrefPath("OpenD2K", "Dune 2000")/settings.ini
// (~/Library/Application Support/OpenD2K/Dune 2000/settings.ini on macOS).

#include "platform/gamepad_bindings.hpp"
#include "platform/keybindings.hpp"
#include "platform/platform_info.hpp"
#include "platform/split_logic.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace d2k::platform {

struct Settings {
    std::vector<std::string> enabledMods;  // user mod folder names in priority order, empty on a clean install
    std::optional<std::vector<std::string>> modOverride;  // --mods or --no-mods, never written to disk
    const std::vector<std::string>& modsForRun() const { return modOverride ? *modOverride : enabledMods; }
    std::uint64_t modRevision = 0;  // apply on leaving the Mods page or returning from a game
    std::string dataDir;       // last working "Dune 2000/data" folder (empty = not chosen yet)
    // Presentation: Original = pixel-exact sprites/tiles (nearest scaling), the original selection
    // overlays and the original in-game sidebar/HUD (UIBB.R16 + UI_ENG.R16, integer-scaled);
    // Enhanced = Scale2x-upscaled, smoothed sprites/tiles with the modern panel and overlays.
    // ThreeD = the Enhanced UI over a 2.5D battlefield (docs/3d-mode.md; falls back to Enhanced
    // without SDL_gpu); everything that checks enhanced() treats it as Enhanced.
    // settings.ini key "graphics" (original|enhanced|3d); the old "hq=1" migrates to Enhanced.
    enum class Graphics { Original, Enhanced, ThreeD };
    // iPad (platform_info.hpp kTouchPlatform): Enhanced by default, the UI scaled up for touch.
    Graphics graphics = kDevicePlatform ? Graphics::Enhanced : Graphics::Original;
    bool enhanced() const { return graphics != Graphics::Original; }
    // Menu style is a personal preference. Presets only change its effective
    // value when the player chose to follow the battlefield.
    enum class MenuStyle { Auto, Enhanced, Original };
    MenuStyle menuStyle = MenuStyle::Auto;
    bool enhancedMenus() const { return menuStyle == MenuStyle::Auto ? enhanced() : menuStyle == MenuStyle::Enhanced; }
    static MenuStyle parseMenuStyle(const std::string& v) {
        return v == "original" ? MenuStyle::Original : v == "enhanced" ? MenuStyle::Enhanced : MenuStyle::Auto;
    }
    bool threeD() const { return graphics == Graphics::ThreeD; }
    static const char* graphicsName(Graphics g) {
        return g == Graphics::ThreeD ? "3d" : g == Graphics::Enhanced ? "enhanced" : "original";
    }
    static Graphics parseGraphics(const std::string& v) {
        return v == "3d" ? Graphics::ThreeD : v == "enhanced" ? Graphics::Enhanced : Graphics::Original;
    }
    // Enhanced only (docs/enhanced-graphics.md): artPack = "original" (unfiltered original
    // pixels), "upscaled" (the built-in Scale2x/4x, default) or an art-pack folder name
    // (artpacks/<name>/pack.ini); effects = Classic (the original presentation) or Modern
    // (particles, glows, treads, screen shake, smooth turning). settings.ini "artPack", "effects".
    std::string artPack = "upscaled";
    // Graphics: 3D only (docs/3d-models.md): what draws units / buildings. New = the glTF models of
    // the OpenD2K 3D art pack (modelPack = a folder name under artpacks/ with models/ and DATA/, "" =
    // the first installed, render::ArtPack::threeDPack; "new" = the built-in assets/models); PS1 = the
    // PS1 disc's 3D models (needs ps1Image). Types without a model are billboards of the 3D art pack's
    // redesigned frames - never the original sprites (owner, 2026-11-13: the original sprites do not
    // work in 3D; the old "sprites" value reads as New). settings.ini "models3d", "modelPack".
    enum class Models3D { New, Ps1 };
    Models3D models3d = Models3D::New;
    std::string modelPack;
    static const char* models3dName(Models3D m) { return m == Models3D::Ps1 ? "ps1" : "new"; }
    static Models3D models3dFrom(const std::string& v) { return v == "ps1" ? Models3D::Ps1 : Models3D::New; }
    // Graphics: 3D, the infantry (GitHub issue #6, ROADMAP 0.0.4 "Option: classic infantry sprites in 3D"):
    // Models = the art pack's 3D soldiers; Sprites = billboards of the original sprites standing in the 3D
    // scene, as the PS1 models draw them (the disc has no infantry models; PS1 keeps that whatever this
    // says), vehicles and buildings staying 3D - a "much enhanced PS1 port" look. Render only, not part of
    // a preset. settings.ini "infantry3d" (models|sprites); --infantry3d models|sprites for one run.
    enum class Infantry3D { Models, Sprites };
    Infantry3D infantry3d = Infantry3D::Models;
    static const char* infantry3dName(Infantry3D v) { return v == Infantry3D::Sprites ? "sprites" : "models"; }
    static Infantry3D infantry3dFrom(const std::string& v) {
        return v == "sprites" || v == "sprite" || v == "original" ? Infantry3D::Sprites : Infantry3D::Models;
    }
    // Graphics: 3D needs an installed OpenD2K 3D art pack (render::ArtPack::threeDPack); without one
    // the mode is not offered and a saved / --graphics 3d choice runs as Enhanced (App).
    static bool modelPackInstalled();
    // The short note shown where 3D is not offered (translated through render::tr; the place a
    // "Download" button can attach).
    static constexpr const char* kNeeds3dPackNote = "needs the OpenD2K 3D art pack";
    // Graphics: 3D only (docs/3d-mode.md "Terrain v2"): Tiles = the original tiles on the
    // heightfield; Designed = terrain v2, CC0 materials blended per cell + modelled rock cliffs
    // (needs assets/terrain, tools/fetch_terrain_assets.py; otherwise the tiles); Faithful =
    // terrain v3, "Designed (faithful)": the designed materials laid out after the original tiles
    // (docs/3d-mode.md "Terrain v3": the original's rock outlines, cliffs as relief, its concrete
    // slabs) - the terrain of the 3D preset since 2026-11-11. settings.ini "terrain3d". The
    // struct default stays Designed: one-frame / screenshot runs take their terrain from the
    // command line (--terrain3d), so their pictures do not change with the presets.
    enum class Terrain3D { Tiles, Designed, Faithful };
    Terrain3D terrain3d = Terrain3D::Designed;
    static const char* terrain3dName(Terrain3D t) {
        return t == Terrain3D::Designed ? "designed" : t == Terrain3D::Faithful ? "faithful" : "tiles";
    }
    static Terrain3D terrain3dFrom(const std::string& v) {
        return v == "tiles" ? Terrain3D::Tiles : v == "faithful" ? Terrain3D::Faithful : Terrain3D::Designed;
    }
    bool terrain3dDesigned() const { return terrain3d != Terrain3D::Tiles; }  // Designed or Faithful
    // Graphics: Enhanced (2D) only (docs/enhanced-graphics.md "Terrain"), independent of the art
    // pack and the effects: Original = the original tiles (unfiltered), Upscaled = the built-in
    // upscale or the art pack's tiles (the Enhanced look before this switch existed), Designed =
    // the designed terrain of Terrain v2 rendered from straight above (render3d/terrain_bake.*;
    // needs assets/terrain and the GPU renderer, otherwise silently Upscaled), Faithful =
    // "Designed (faithful)", terrain v3: the same bake, laid out after the original
    // tiles (docs/enhanced-graphics.md "Designed (faithful)") - the terrain of the Enhanced preset
    // (and so of new players) since 2026-11-11. settings.ini "terrain2d". The struct default stays
    // Designed (see terrain3d).
    enum class Terrain2D { Original, Upscaled, Designed, Faithful };
    Terrain2D terrain2d = Terrain2D::Designed;
    static const char* terrain2dName(Terrain2D t) {
        return t == Terrain2D::Designed ? "designed" : t == Terrain2D::Faithful ? "faithful"
               : t == Terrain2D::Original ? "original" : "upscaled";
    }
    static Terrain2D terrain2dFrom(const std::string& v) {
        return v == "original" ? Terrain2D::Original : v == "upscaled" ? Terrain2D::Upscaled
               : v == "faithful" ? Terrain2D::Faithful : Terrain2D::Designed;
    }
    bool terrain2dBaked() const { return terrain2d == Terrain2D::Designed || terrain2d == Terrain2D::Faithful; }
    // The Enhanced / 3D presets' 2D terrain: the baked Faithful terrain, except on "lite" devices (under 3.5 GB of RAM,
    // e.g. 2 GB Android TVs): its bake (render3d/terrain_bake.*, ~0.5 GB of GPU memory with the terrain materials)
    // ran them out of memory (Android 0.0.5; 0.0.4 had no terrain assets in the APK, so it drew the upscaled tiles).
    Terrain2D presetTerrain2d() const { return weakDevice() ? Terrain2D::Upscaled : Terrain2D::Faithful; }
    // Graphics: 3D only (docs/3d-mode.md "Sun shadows"): a real sun shadow map (terrain, rocks and
    // models cast; everything receives) instead of the baked heightfield shadows. settings.ini "shadows3d".
    bool shadows3d = true;
    // Graphics: 3D only, experimental (docs/3d-mode.md "Reimagined"): the modern-RTS look - taller cliffs,
    // a lower sun with long cast shadows, procedural terrain detail (Faithful terrain) and the cinematic
    // particle effects (Modern effects). Set by the 3D preset (owner 2026-11-16); since 2026-11-18 part of the
    // 3D / 3D Classic preset match (3D = Reimagined, 3D Classic = off). settings.ini "reimagined".
    bool reimagined = false;
    // With Reimagined (docs/3d-mode.md "Ground clutter"): the ground clutter - stones, gravel, rubble, dry scrub - Off,
    // Sparse (half of it) or Dense. settings.ini "groundDetail" off|sparse|dense.
    enum class GroundDetail { Off, Sparse, Dense };
    GroundDetail groundDetail = GroundDetail::Dense;
    // With Reimagined (docs/3d-mode.md "Dust haze"): wind-blown dust veils drifting across the map (render only, not
    // part of a preset). Enhanced 2D: the veils' soft shadows drifting over the map (render/wind_layer.*;
    // docs/enhanced-graphics.md "Dust haze and sand drift"). settings.ini "dustHaze" on|off.
    bool dustHaze = true;
    // With Reimagined + Modern effects (docs/3d-mode.md "Vehicle dust trails", "Placement dust ring"): dust behind
    // moving ground vehicles and round newly placed buildings, scaled by Effects intensity (render only, not part of
    // a preset). settings.ini "groundDust" on|off.
    bool groundDust = true;
    // With Reimagined (docs/3d-mode.md "Aerial haze"): aerial perspective - the far part of a tilted view fades towards
    // a warm desert-sky haze - and a gentle bloom on the brightest sand (render only, not part of a preset).
    // settings.ini "aerialHaze" on|off.
    bool aerialHaze = true;
    // 3D (docs/3d-mode.md "Tilt with zoom", Emperor: Battle for Dune; TAK02): the camera looks down steeply zoomed out and
    // lowers towards the horizon zoomed in; the manual tilt (Ctrl + wheel, middle drag, Page Up / Down) is an offset on
    // top. Render only. On in the 3D presets, off in Original / Enhanced (no effect there). settings.ini "tiltWithZoom".
    bool tiltWithZoom = true;
    // Zoom-out limit (docs/enhanced-graphics.md / docs/3d-mode.md "Zoom-out limit"; Nixon, Discord #suggestions
    // 2026-12-04; Polf-h7t, YouTube; an option, not a fixed change: TAK02): how much of the MAP the battlefield view may
    // show at most when zoomed out (Enhanced and 3D; Original graphics has no zoom). Free = no limit (as before);
    // Original view = the 1998 game's battlefield area (its 640x400 game screen minus the 160 px sidebar and the 20 px
    // options bar: 480 x 380 world px, 15 x 11.9 cells); Wider = 1.5 times that across (22.5 x 17.8 cells). The cap
    // is an AREA in map cells, so the window / display size, its pixel density and the UI scale do not change it; 3D:
    // the ground footprint of the view, and the tilt is capped too (render::zoomLimitMaxTilt). Render / camera only.
    // Free in the Enhanced / 3D presets, Wider in 3D Classic (not part of the preset match). settings.ini "zoomLimit".
    enum class ZoomLimit { Free, Wider, Original };
    ZoomLimit zoomLimit = ZoomLimit::Free;
    static const char* zoomLimitName(ZoomLimit v) {
        return v == ZoomLimit::Original ? "original" : v == ZoomLimit::Wider ? "wider" : "free";
    }
    static ZoomLimit zoomLimitFrom(const std::string& v) {
        return v == "original" ? ZoomLimit::Original : v == "wider" ? ZoomLimit::Wider : ZoomLimit::Free;
    }
    // With Reimagined (docs/3d-mode.md "Sand drift"): soft wind-driven sand drifting low over the open sand in passing
    // gusts (render only, not part of a preset). Enhanced 2D: the same rare gusts over the open sand cells
    // (render/wind_layer.*). settings.ini "sandDrift" on|off.
    bool sandDrift = true;
    // With Reimagined (docs/3d-mode.md "World beyond the map"): a decorative, non-playable desert around the
    // battlefield instead of the black void, and a few cells of camera travel past the map's edges (render
    // only, not part of a preset). settings.ini "mapSurroundings" on|off.
    bool mapSurroundings = true;
    // Its extent: false = only a band near the edge that fades to dark (default), true = the whole landscape to the
    // horizon. settings.ini "mapSurroundingsFull" on|off.
    bool mapSurroundingsFull = false;
    // With Reimagined (docs/3d-mode.md "Realistic grade"): the natural colour grade - a calmer, paler ground
    // palette with rust spice, darker models with sand dust on them, a filmic grade of the 3D picture and
    // ground occlusion round buildings and under vehicles (render only, not part of a preset). Off = the vivid
    // look, the default since 2026-11-21 (owner: with photo terrain and the new models vivid reads right for
    // Dune; Realistic is the optional Defcon-like look). settings.ini "naturalGrade" on|off.
    bool naturalGrade = false;
    // With Reimagined + Modern effects + 3D models (docs/3d-mode.md "Vehicle wrecks"): a destroyed ground vehicle's
    // model stays for a few seconds as a charred, burning hulk - turret blown off - then crumbles away; units
    // drive through it (render only: the unit is gone from the world as in the original; not part of a preset).
    // Enhanced 2D with Modern effects (docs/enhanced-graphics.md "Vehicle wrecks"): the vehicle's last sprite frame
    // stays as a charred hulk for the same few seconds, then fades (render/effects_hulks.cpp).
    // Off = the vehicle vanishes in its explosion as before. settings.ini "vehicleWrecks" on|off.
    bool vehicleWrecks = true;
    // 3D with Modern effects. The breach, lift and dive are local to the renderer
    // and independent of the "Worms eat thumpers" game rule and graphics presets.
    bool epicSandworm = true;
    // Headlights (not original; Enhanced 2D with Modern effects and Reimagined 3D; docs/3d-mode.md "Headlight beams"):
    // Warm = the warm cones on the ground in front of the vehicles (the look before 2026-11-27, owner's choice:
    // the default), Natural = soft cool-white beams with light shafts in the air and white-hot lamps. Both start at
    // the models' lamp anchors. 3D Classic and Original keep the warm cones. Not part of a preset.
    // settings.ini "headlights" (warm|natural); --headlights for one run.
    enum class Headlights { Warm, Natural };
    Headlights headlights = Headlights::Warm;
    // 0.0.4: Natural is hidden (buggy, back in 0.0.5). settings.ini still keeps whatever was saved, but it only takes
    // effect when this run flag is set by the development option --headlights natural (never saved).
    bool headlightsNaturalDev = false;
    static const char* headlightsName(Headlights v) { return v == Headlights::Natural ? "natural" : "warm"; }
    static Headlights headlightsFrom(const std::string& v) {
        return v == "natural" || v == "soft" ? Headlights::Natural : Headlights::Warm;
    }
    // With Reimagined (docs/3d-mode.md "Photo terrain"): real photographed ground - the CC0 scans of the photo
    // terrain pack (artpacks/photo-terrain, tools/fetch_photo_terrain.py) - instead of the procedural ripples,
    // gravel, cracks and strata; the palette stays. Without the pack the procedural ground is drawn whatever this
    // says (render only, not part of a preset). settings.ini "photoTerrain" on|off.
    bool photoTerrain = true;
    // With Reimagined (docs/3d-mode.md "Ambient occlusion"): screen-space ambient occlusion - soft darkening where
    // buildings meet the ground, between their parts, under hulls, in crevices - on the sky light only (render
    // only, not part of a preset). settings.ini "ambientOcclusion" on|off.
    bool ambientOcclusion = true;
    static const char* groundDetailName(GroundDetail v) {
        return v == GroundDetail::Off ? "off" : v == GroundDetail::Sparse ? "sparse" : "dense";
    }
    static GroundDetail groundDetailFrom(const std::string& v) {
        return v == "off" ? GroundDetail::Off : v == "sparse" ? GroundDetail::Sparse : GroundDetail::Dense;
    }
    enum class Effects { Classic, Modern };
    Effects effects = Effects::Modern;
    bool modernEffects() const { return enhanced() && effects == Effects::Modern; }
    // Modern effects only (Enhanced 2D, plain 3D, Reimagined; render/fx_budget.hpp, docs/enhanced-graphics.md
    // "Effects intensity"): Cinematic = the full look; Balanced = the effects scale down as the view gets busy,
    // only burning wrecks / buildings keep lasting smoke, smoke turns see-through over units; Clean = short
    // effects, minimal smoke. Not part of any preset. settings.ini "effectsIntensity" clean|balanced|cinematic.
    enum class EffectsIntensity { Clean, Balanced, Cinematic };
    EffectsIntensity effectsIntensity = EffectsIntensity::Clean;  // the default (owner 2026-11-16)
    static const char* effectsIntensityName(EffectsIntensity v) {
        return v == EffectsIntensity::Clean ? "clean" : v == EffectsIntensity::Cinematic ? "cinematic" : "balanced";
    }
    static EffectsIntensity effectsIntensityFrom(const std::string& v) {
        return v == "clean" ? EffectsIntensity::Clean : v == "cinematic" ? EffectsIntensity::Cinematic : v == "balanced" ? EffectsIntensity::Balanced : EffectsIntensity::Clean;
    }
    // Enhanced / 3D only (docs/enhanced-graphics.md "Vehicle animation"; render/vehicle_motion.hpp):
    // Modern = render-only hull motion of ground vehicles (squat / nose dip, roll in turns, suspension
    // bounce, engine tremble, recoil; dust when setting off with Modern effects); Original = the rigid
    // sprites. settings.ini "vehicleAnimation" original|modern; the Enhanced / 3D presets use Modern.
    enum class VehicleAnimation { Original, Modern };
    VehicleAnimation vehicleAnimation = VehicleAnimation::Modern;
    bool modernVehicles() const { return enhanced() && vehicleAnimation == VehicleAnimation::Modern; }
    static const char* effectsName(Effects e) { return e == Effects::Modern ? "modern" : "classic"; }
    // Enhanced only: the shroud edge. Classic = the original's tile edge pieces; Soft = a wide
    // blurred gradient into darkness (render/soft_shroud.hpp). settings.ini "shroud"; when the
    // key is absent it follows the effects (Modern -> Soft, Classic -> Classic).
    enum class Shroud { Classic, Soft };
    Shroud shroud = Shroud::Soft;
    bool softShroud() const { return enhanced() && shroud == Shroud::Soft; }
    static const char* shroudName(Shroud v) { return v == Shroud::Soft ? "soft" : "classic"; }
    // Enhanced / 3D only (docs/enhanced-graphics.md "Sandstorm shroud"; render/shroud_haze.hpp): what covers the
    // unexplored ground - Black (the original's darkness) or Sandstorm (the Enhanced / 3D presets) (an opaque, slowly drifting haze of wind-blown
    // dust, lit by the time of day; hides exactly what the black hides; the minimap / radar stay black). Enhanced 2D
    // draws it with Shroud = Soft only; Graphics: Original is always black. settings.ini "shroudLook" black|sandstorm.
    enum class ShroudLook { Black, Sandstorm };
    ShroudLook shroudLook = ShroudLook::Sandstorm;  // the Enhanced / 3D presets' look (2026-11-27)
    bool sandstormShroud() const { return enhanced() && shroudLook == ShroudLook::Sandstorm; }
    static const char* shroudLookName(ShroudLook v) { return v == ShroudLook::Sandstorm ? "sandstorm" : "black"; }
    // With the Sandstorm look (docs/enhanced-graphics.md "Storm lightning"; render/storm_lightning.hpp): now and then
    // a soft flash deep inside the storm, far from everything explored - one smooth pulse under half a second, at
    // most one every 8 s, of limited brightness; never a flicker. Off for anyone who would rather have no flashes at
    // all. Render only. settings.ini "stormLightning" on|off.
    bool stormLightning = true;
    // 0.0.7 map drawing (not original; Enhanced 2D and 3D, render only, not part of a preset; docs/enhanced-graphics.md
    // "Map readability"). Graphics: Original never draws any of them.
    // Own units hidden behind a building (2D: a building drawn over them; 3D: any nearer surface) show through it as a
    // thin outline in the house colour with a faint fill (Random Bystander, TAK02, Discord; the flat shape before it looked
    // like a blob, owner 2026-12-18). settings.ini "unitSilhouettes" on|off.
    bool unitSilhouettes = false;  // off by default (owner 2026-12-18)
    // Decoration props (docs/decoration-props.md; owner 2026-11-30, TAK02): Enhanced / 3D draw our own props (wrecks,
    // bones, ruins) where the original tiles paint them, over a clean ground; off = the painted tiles. Original
    // graphics always keeps the tiles. Render only. settings.ini "decorProps" on|off.
    bool decorProps = true;
    // Bold selection marks: thicker corner brackets with a dark outline and an outlined health bar (CTLN7, Discord:
    // the thin marks blended into the ground). Off = the thin marks of 0.0.6. settings.ini "boldSelection" on|off.
    bool boldSelection = true;
    // A soft ring on the ground under every visible soldier, in the house colour, so small infantry stand out against
    // dark ground (Module, Discord). settings.ini "infantryHalo" on|off.
    bool infantryHalo = true;
    // A health bar over a sandworm on a visible cell (MrChaser, strategyfun; ROADMAP 0.0.7). settings.ini "wormHealthBar".
    bool wormHealthBar = false;
    // The name of the unit under the pointer as a tooltip, as buildings already have (DaveKing12345, GitHub #96).
    // settings.ini "unitNames" on|off.
    bool unitNames = true;
    // Which version of the OpenD2K models (owner 2026-12-18; TAK02, Nixon, Discord asked for the lighter soldiers):
    // Latest = the art packs' current models; Previous = the optional pack models-previous over them (the factories,
    // repair pad and vehicles of 0.0.6 and the soldiers of 0.0.5: lighter), in both 3D presets and the Enhanced 2D
    // live models (docs/3d-models.md "Previous models"). Without that pack Previous changes nothing.
    // settings.ini "modelVersion" latest|previous; the 0.0.7 test key "lowPolySoldiers=on" reads as Previous.
    enum class ModelVersion { Latest, Previous };
    ModelVersion modelVersion = ModelVersion::Latest;
    static const char* modelVersionName(ModelVersion v) { return v == ModelVersion::Previous ? "previous" : "latest"; }
    static ModelVersion modelVersionFrom(const std::string& v) {
        return v == "previous" || v == "on" || v == "1" ? ModelVersion::Previous : ModelVersion::Latest;
    }
    // A soft dark fade over the outermost cells of the map instead of a hard cut (Nixon, Discord; the PS1 version's
    // vignette). settings.ini "softMapEdge" on|off.
    bool softMapEdge = true;
    // Enhanced only: when health bars are drawn (settings.ini "healthBars"). Buildings follow the
    // setting; units show theirs when selected, or always with Always.
    // Enhanced only (not original): the right-hand panel's background drawn translucent over the
    // battlefield, which then extends under it (settings.ini "panelTransparency"; icons, text and
    // buttons stay opaque). --panel-transparency off|light|medium.
    enum class PanelTransparency { Off, Light, Medium };
    PanelTransparency panelTransparency = PanelTransparency::Off;
    // Shared queues already have a sidebar. Auto keeps the ground beside the
    // producer clear for rally and movement unless queues are independent.
    enum class ProductionPopup { Auto, Off, On };
    // Default On for a new player (owner and Astra, 0.0.7); an existing settings.ini without the key keeps Auto
    // (Settings::read).
    ProductionPopup productionMenu = ProductionPopup::On;
    bool showProductionMenu(bool independent) const {
        return fieldOrders() || productionMenu == ProductionPopup::On ||
               (productionMenu == ProductionPopup::Auto && independent);
    }
    void setProductionMenu(std::string_view value) {
        if (value == "on" || value == "1" || value == "true") productionMenu = ProductionPopup::On;
        else if (value == "off" || value == "0" || value == "false") productionMenu = ProductionPopup::Off;
        else if (value == "auto") productionMenu = ProductionPopup::Auto;
    }
    // Personal production portraits in the modern interface. Independent of the battlefield art and presets.
    enum class IconStyle { Redesign, Sharp, Pixel };
    IconStyle iconStyle = IconStyle::Redesign;
    const char* iconStyleName() const {
        return iconStyle == IconStyle::Pixel ? "pixel" : iconStyle == IconStyle::Sharp ? "sharp" : "redesign";
    }
    void setIconStyle(std::string_view value) {
        if (value == "redesign") iconStyle = IconStyle::Redesign;
        else if (value == "sharp") iconStyle = IconStyle::Sharp;
        else if (value == "pixel") iconStyle = IconStyle::Pixel;
    }
    // Personal, preserved across presets. Field keeps the radar and shortcuts
    // and moves the order grid to the selected building.
    enum class SidebarLayout { Full, Compact, Field, Columns };
    // Field orders is a new player's layout (owner and Astra, 0.0.7: Enhanced / 3D; Original never shows it, as
    // fieldOrders() needs enhanced()). An existing settings.ini without the key keeps Full (Settings::read).
    SidebarLayout sidebarLayout = SidebarLayout::Field;
    bool compactSidebar() const { return sidebarLayout != SidebarLayout::Full; }
    bool fieldOrders() const { return sidebarLayout == SidebarLayout::Field && enhanced() && desktopSidebar(); }
    bool productionColumns() const { return sidebarLayout == SidebarLayout::Columns && enhanced() && desktopSidebar(); }
    const char* sidebarLayoutName() const {
        if (sidebarLayout == SidebarLayout::Columns) return "columns";
        return sidebarLayout == SidebarLayout::Field ? "field" : sidebarLayout == SidebarLayout::Compact ? "compact" : "full";
    }
    void setSidebarLayout(const std::string& v) {
        if (v == "columns") sidebarLayout = SidebarLayout::Columns;
        else if (v == "field") sidebarLayout = SidebarLayout::Field;
        else if (v == "compact") sidebarLayout = SidebarLayout::Compact;
        else if (v == "full") sidebarLayout = SidebarLayout::Full;
    }
    // Field orders only. The development preview can override the saved
    // location until the player explicitly chooses one in the options.
    enum class ProducerDock { Off, Services, Credits };
    // Quick orders: Below radar for a new player (0.0.7); an existing settings.ini without the key keeps Off.
    ProducerDock producerDock = ProducerDock::Services;
    // The one-time hint of the first game with Field orders (settings.ini "fieldOrdersHintShown").
    bool fieldOrdersHintShown = false;
    std::optional<ProducerDock> previewProducerDock;
    static std::optional<ProducerDock> parseProducerDock(const std::string& value) {
        if (value == "off") return ProducerDock::Off;
        if (value == "services") return ProducerDock::Services;
        if (value == "credits") return ProducerDock::Credits;
        return std::nullopt;
    }
    void setProducerDock(const std::string& value) {
        if (auto dock = parseProducerDock(value)) {
            producerDock = *dock;
            previewProducerDock.reset();
        }
    }
    const char* producerDockName() const {
        if (producerDock == ProducerDock::Services) return "services";
        return producerDock == ProducerDock::Credits ? "credits" : "off";
    }
    ProducerDock selectedProducerDock() const { return previewProducerDock.value_or(producerDock); }
    ProducerDock activeProducerDock() const { return fieldOrders() ? selectedProducerDock() : ProducerDock::Off; }
    // The compact layout starts translucent. Remember each layout's own setting
    // so choosing the narrow panel never changes the desktop or touch sidebar.
    PanelTransparency compactTransparency = PanelTransparency::Medium;
    PanelTransparency& activePanel() { return compactSidebar() && desktopSidebar() ? compactTransparency : panelTransparency; }
    PanelTransparency activePanel() const { return compactSidebar() && desktopSidebar() ? compactTransparency : panelTransparency; }
    bool detailedMinimap = true;  // Personal rendering choice, Enhanced and 3D only.
    static const char* panelTransparencyName(PanelTransparency v) {
        return v == PanelTransparency::Medium ? "medium" : v == PanelTransparency::Light ? "light" : "off";
    }
    static PanelTransparency panelTransparencyFrom(const std::string& v) {
        return v == "medium" ? PanelTransparency::Medium : v == "light" ? PanelTransparency::Light : PanelTransparency::Off;
    }
    // Enhanced / 3D only (not original): the "classic view" key (Tab; the touch "1998" button) shows
    // the battlefield in the original 1998 graphics - original tiles, pixel-exact sprites, Classic
    // effects and shroud - while held (Hold) or until pressed again (Toggle); render only
    // (docs/enhanced-graphics.md "Classic view"). settings.ini "classicView" off|hold|toggle.
    enum class ClassicView { Off, Hold, Toggle };
    ClassicView classicView = ClassicView::Hold;
    static const char* classicViewName(ClassicView v) {
        return v == ClassicView::Toggle ? "toggle" : v == ClassicView::Off ? "off" : "hold";
    }
    static ClassicView classicViewFrom(const std::string& v) {
        return v == "toggle" ? ClassicView::Toggle : v == "off" ? ClassicView::Off : ClassicView::Hold;
    }
    // Enhanced / 3D only (docs/enhanced-graphics.md "Lighting"; render/lighting.hpp): the time of
    // day - Day / Dawn / Dusk / Night (cool moonlight, vehicle and building lamps) / Cycle (a slow
    // loop over a long battle) - and the lighting style: Classic = the old light, Modern = the
    // daylight look (warm sun, more contrast, bloom, 3D specular glints). settings.ini
    // "timeOfDay" (day|dawn|dusk|night|cycle), "lighting" (classic|modern). The struct defaults
    // (Day, Classic) are the look from before; the Enhanced / 3D presets set Day + Modern.
    enum class TimeOfDay { Day, Dawn, Dusk, Night, Cycle };
    TimeOfDay timeOfDay = TimeOfDay::Day;
    // The day / night cycle carries over between games (owner 2026-11-13): where the last game left it,
    // in cycle seconds (render/lighting.hpp cycleLength). settings.ini "cyclePhase".
    double cyclePhase = 0;
    // The battlefield zoom of the last played game (Enhanced / 3D; owner 2026-11-14): the next game starts with
    // it. 0 = none yet. settings.ini "lastZoom" (in points, i.e. without the display's pixel density).
    float lastZoom = 0;
    static const char* timeOfDayName(TimeOfDay t) {
        return t == TimeOfDay::Dawn ? "dawn" : t == TimeOfDay::Dusk ? "dusk" : t == TimeOfDay::Night ? "night"
               : t == TimeOfDay::Cycle ? "cycle" : "day";
    }
    static TimeOfDay timeOfDayFrom(const std::string& v) {
        return v == "dawn" ? TimeOfDay::Dawn : v == "dusk" ? TimeOfDay::Dusk : v == "night" ? TimeOfDay::Night
               : v == "cycle" ? TimeOfDay::Cycle : TimeOfDay::Day;
    }
    enum class Lighting { Classic, Modern };
    Lighting lighting = Lighting::Classic;
    static const char* lightingName(Lighting l) { return l == Lighting::Modern ? "modern" : "classic"; }
    static Lighting lightingFrom(const std::string& v) { return v == "modern" ? Lighting::Modern : Lighting::Classic; }
    // Quality (Enhanced / 3D only; docs/enhanced-graphics.md "Quality"). Graphics: Original never
    // reads these (byte-identical). settings.ini keys in brackets.
    // - hdr ("hdr"): HDR rendering with Modern lighting - the battlefield drawn into a half-float
    //   target (values above 1 survive: lamps, fire, flashes), bloom from those values, then a
    //   filmic shoulder tone map (render/hdr.*). Off = the 8-bit path from before.
    // - hdrOutput ("hdrOutput"): extended range (EDR / Windows HDR) output on a display that has
    //   headroom: highlights above SDR white. Read when the renderer is created (restart), and only
    //   when the game starts in Enhanced / 3D: the renderer then blends in linear light (SDL), which
    //   would change the Original picture. Falls back to SDR silently.
    // - msaa ("msaa" 1|2|4): the 3D scene's multisampling; aniso ("aniso" 1|4|16): anisotropic
    //   filtering of the 3D terrain / model textures.
    // The struct defaults are close to the look from before (one-frame runs): no HDR, 4x MSAA (3D
    // had it fixed), 16x anisotropy (the designed terrain had a fixed 8x, the tiles none). The
    // Enhanced / 3D presets set High (applyQuality).
    bool hdr = false;
    bool hdrOutput = false;
    int msaa = 4;
    int aniso = 16;
    // 3D resolution ("resolution3d" auto|100|75|50; not part of Quality): the 3D battlefield is
    // rendered at this share of the view's pixels per axis and scaled up (the UI stays sharp).
    // Auto (docs/3d-mode.md "Performance"): 100 % up to a pixel budget, less on very large outputs
    // (a 5K ultrawide), lowered further while frames miss the display rate. 0 = Auto.
    int resolution3d = 0;
    static int resolution3dFrom(const std::string& v) { return v == "100" ? 100 : v == "75" ? 75 : v == "50" ? 50 : 0; }
    // 3D upscale ("upscale3d" smooth|sharp; GitHub #7, JacksonAllan): how a 3D pass below 100 % is scaled up into the
    // view. Smooth = linear filtering; Sharp = whole pixel blocks when the factor is a whole number (3D resolution 50 %),
    // linear otherwise (render3d/upscale_mode.hpp).
    enum class Upscale3D { Smooth, Sharp };
    Upscale3D upscale3d = Upscale3D::Smooth;
    // Quality levels (docs/enhanced-graphics.md "Quality"): High is the look every machine had before 0.0.8. `extras`: also what has
    // its own switch in Options (ambient occlusion, haze, sand drift, ground clutter): the player picked the level, not a preset.
    enum class Quality { Low, Medium, High, Ultra, Custom };
    void applyQuality(Quality q, bool extras = true);
    // What a level sets in 3D beyond the switches ("detail" low|medium|high|ultra). A level's own values: detailValues.
    enum class Detail { Low, Medium, High, Ultra };
    Detail detail = Detail::High;
    struct DetailValues {
        bool softGround;     // ground whose tiles are not ready: coarse at once, sharp a moment later (GroundTiles::Params::soft)
        float pixelShare;    // of Resolution3D::budgetMp, for 3D resolution: Auto
        float modelDetail;   // ModelRenderer::setLevelDetail
        int textureLimit;    // texels of a model texture's side, 0 = all of them (from the next game on)
        int shadowSize;      // texels of the sun's shadow map
    };
    DetailValues detailValues() const;
    static const char* detailName(Detail d) {
        return d == Detail::Low ? "low" : d == Detail::Medium ? "medium" : d == Detail::Ultra ? "ultra" : "high";
    }
    static Detail detailFrom(const std::string& v) {
        return v == "low" ? Detail::Low : v == "medium" ? Detail::Medium : v == "ultra" ? Detail::Ultra : Detail::High;
    }
    Quality quality() const;  // the level the values match, else Custom
    // Display (not part of a preset): VSync On / Off / Adaptive ("vsync" on|off|adaptive; Adaptive =
    // late frames tear instead of waiting, falls back to On) and a frame limit ("fpsLimit" 0 =
    // unlimited | 30 | 60 | 120; frames are then paced by hand, also under vsync).
    enum class VSync { On, Off, Adaptive };
    VSync vsync = VSync::On;
    static const char* vsyncName(VSync v) { return v == VSync::Off ? "off" : v == VSync::Adaptive ? "adaptive" : "on"; }
    static VSync vsyncFrom(const std::string& v) {
        return v == "off" || v == "0" ? VSync::Off : v == "adaptive" ? VSync::Adaptive : VSync::On;
    }
    // Frame rate limit: -1 = Display refresh (default), 0 = Unlimited, else 30 / 60 / 120 / 144 / 240 fps.
    int fpsLimit = -1;
    // Display adjustments (Enhanced / 3D only, render-only: the last colour pass of the frame,
    // render/hdr.hpp DisplayAdjust; Original stays byte-identical). Not part of a preset.
    // "brightness" / "contrast" / "saturation" -50..50 (0 = as rendered), "gamma" 80..140 (x100;
    // 100 = as rendered, higher = brighter mid tones). Defaults: the picture unchanged.
    int brightness = 0, contrast = 0, gamma = 100, saturation = 0;
    static constexpr int kMinDisplayAdjust = -50, kMaxDisplayAdjust = 50, kMinGamma = 80, kMaxGamma = 140;
    bool displayAdjusted() const { return brightness != 0 || contrast != 0 || gamma != 100 || saturation != 0; }
    void resetDisplayAdjust() { brightness = contrast = saturation = 0, gamma = 100; }
    // Windows: the GPU backend for the next start ("gpuDriver" auto | vulkan | direct3d12 | direct3d11 (SDL's plain renderer: 2D only, no 3D mode); Auto = Vulkan first,
    // Direct3D 12 when no Vulkan device can be made - render3d/gpu.cpp; a start that did not finish makes the next
    // one try the other, App::decideSafeMode). The SDL_GPU_DRIVER variable wins.
    std::string gpuDriver = "auto";
    // Windows, issues #3 / #7 (AMD GPUs froze in Vulkan fullscreen): "fullscreenStyle" auto | desktop | window - how
    // Fullscreen is made (platform/window_mode.hpp; auto = a borderless display-sized window on AMD, SDL's
    // fullscreen elsewhere) - and "cursorStyle" auto | system | game - who draws the mouse pointer (auto = the
    // game on AMD in fullscreen: no animated OS cursor). settings.ini only; no UI.
    std::string fullscreenStyle = "auto";
    std::string cursorStyle = "auto";
    // AMD test build 2 (issue #7: AMD + Vulkan hung in the blank present after a window size change): "resizeFlush"
    // auto | blank | idle | skip | wait | rebuild | hide - what App::flushAfterResize does after a size change (docs/3d-mode.md "AMD");
    // "presentMode" auto | vsync | immediate - the GPU swapchain's present mode (auto = vsync). settings.ini only; the
    // D2K_RESIZE_FLUSH / D2K_PRESENT_MODE variables win.
    std::string resizeFlush = "auto";
    std::string presentMode = "auto";
    // AMD test build 3 (issue #7: the first present after the switch to the emulated fullscreen hung): "fullscreenGap"
    // auto | 0 | 1 | 2 - the emulated fullscreen window is that many pixels shorter than the display (auto = 0 since test
    // build 4: the patched SDL disallows Vulkan exclusive fullscreen); "gpuSync3d" auto | off | fence - wait for the 3D command buffer's fence before the renderer composites it
    // (auto = fence on Windows + AMD + Direct3D 12). settings.ini only; D2K_FULLSCREEN_GAP / D2K_3D_SYNC win.
    std::string fullscreenGap = "auto";
    std::string gpuSync3d = "auto";
    // 3D Reimagined: the ground's look kept in tiles instead of worked out for every pixel of every frame (docs/3d-mode.md
    // "Ground cache"; the same picture, much faster, up to 90 MB more graphics memory): auto | on | off. auto = on, but not on
    // Android. settings.ini only; D2K_GROUND_CACHE=0 / 1 wins.
    std::string groundCache = "auto";
    // AMD test build 4 (all settings.ini only, logged in the "AMD test switches:" line): "vkExclusiveFullscreen"
    // auto | disallow | allow | default (the patched SDL's Vulkan full-screen-exclusive choice, env D2K_VK_FSE wins; auto =
    // disallow wherever VK_EXT_full_screen_exclusive exists), "vkMinImages" auto | 2 | 3 (swapchain images; auto =
    // max(2, minImageCount); env D2K_VK_MIN_IMAGES wins), "fullscreenTopmost" auto | off | on (always-on-top while the gapped
    // emulated fullscreen window has focus; auto = off; env D2K_FULLSCREEN_TOPMOST), "msaaAmdD3d12" auto | on | off (off =
    // 1x MSAA in 3D on Windows + AMD + Direct3D 12; auto = on, unchanged; env D2K_MSAA_AMD_D3D12). fullscreenGap also takes -1.
    std::string vkExclusiveFullscreen = "auto";
    std::string vkMinImages = "auto";
    std::string fullscreenTopmost = "auto";
    std::string msaaAmdD3d12 = "auto";
    // "uploadBands" auto | off | on (env D2K_UPLOAD_BANDS): on = textures over 1024 px tall are uploaded in 256-row bands (SDL's
    // Direct3D 11 makes a full-size staging copy per SDL_UpdateTexture); auto = on for direct3d11, off elsewhere. A failed
    // whole upload is always retried in bands (render/tex_upload.hpp).
    std::string uploadBands = "auto";
    // Damaged = damaged buildings (shown as "Buildings"); DamagedAll = damaged buildings AND units ("Damaged") (owner 2026-12-02, after
    // h01d-and-m0dify's co-op feedback); saved by name, so the numbers may change. Hover = "Selected + hover" (TAK02,
    // Discord): only selected objects and the unit / building under the pointer (render/selection.hpp healthBarShown).
    enum class HealthBars { Selected, Damaged, DamagedAll, Always, Hover };
    HealthBars healthBars = HealthBars::Selected;  // like the original
    static const char* healthBarsName(HealthBars h) {
        return h == HealthBars::Hover ? "hover" : h == HealthBars::Always ? "always" : h == HealthBars::DamagedAll ? "damaged-all" : h == HealthBars::Damaged ? "damaged" : "selected";
    }
    // Enhanced / 3D only (not original): the control-group number (1..9, 0) as a small badge left of
    // an own unit's health bar (settings.ini "groupNumbers"). Selected = only on selected units.
    // A UI aid, not part of a graphics preset. Graphics: Original keeps the original's digit (selected
    // units only, MapRenderer::drawClassicUnitSelection).
    enum class GroupNumbers { Off, Selected, Always };
    GroupNumbers groupNumbers = GroupNumbers::Always;
    static const char* groupNumbersName(GroupNumbers g) {
        return g == GroupNumbers::Always ? "always" : g == GroupNumbers::Selected ? "selected" : "off";
    }
    static GroupNumbers groupNumbersFrom(const std::string& v) {
        return v == "off" ? GroupNumbers::Off : v == "selected" ? GroupNumbers::Selected : GroupNumbers::Always;
    }
    // Enhanced / 3D only (not original; ROADMAP 0.0.4 "Infantry size"): infantry drawn smaller or bigger - 80
    // (GitHub issue #6: "infantry too big next to vehicles"), 100 (as the original), 125 or 150 percent - render only: sprites, 3D infantry models and billboards are scaled about the
    // soldier's feet; selection boxes, health bars and picking follow; the simulation is untouched. Graphics:
    // Original (and the classic view) always draws 100. Not part of a preset; default 125 (owner 2026-11-25).
    // 50 (0.5x: onewayplay7437 / WindzSkyz, YouTube 2026-12-07). settings.ini "infantryScale" 50|80|100|125|150;
    // --infantry-scale 0.5|0.8|1|1.25|1.5.
    int infantryScale = 125;
    static int infantryScaleFrom(const std::string& v) {
        const std::string s = v.empty() ? v : (v.back() == 'x' || v.back() == '%') ? v.substr(0, v.size() - 1) : v;
        return s == "125" || s == "1.25" ? 125 : s == "150" || s == "1.5" ? 150 : s == "80" || s == "0.8" ? 80
             : s == "50" || s == "0.5" ? 50 : 100;
    }
    // Graphics presets (Options -> Graphics; docs/enhanced-graphics.md "Presets"): one tap sets
    // every presentation value above to a known look. Original = graphics Original (the 1998
    // look; the Enhanced-only values are inert there and kept); Enhanced = our best 2D (terrain
    // Designed, Modern effects, soft shroud, health bars Selected, panel opaque, classic view
    // Hold, art = the chosen redesign pack or the original sprites - never an upscale);
    // ThreeD = the Enhanced values plus graphics 3D, 3D terrain Faithful, sun shadows, the art pack's
    // models and the Reimagined look ("3D (Reimagined)"; the "lite" iPads: Reimagined off);
    // ThreeDClassic = "3D Classic", the same with the original 1998 tiles on the heightfield
    // (terrain Tiles) and Reimagined off (owner decision 2026-11-18). Custom = anything else -
    // also the legacy 3D terrains (Designed, plain non-Reimagined Faithful), which get no new
    // upgrades. Display values (resolution, UI scale,
    // fullscreen, render resolution) are not part of a preset. settings.ini "graphicsPreset"
    // (original|enhanced|3d|3d-classic|custom); a stored preset whose values no longer match reads as the
    // preset the values match, else Custom. New players (no settings.ini) get Enhanced; the
    // struct defaults stay as they were (one-frame / screenshot / simtest runs use them).
    // The order is the Graphics page's tab order (menus index tabs / cards by it).
    enum class GraphicsPreset { Original, Enhanced, ThreeD, ThreeDClassic, Custom, Auto };  // Auto = not stored: detect
    GraphicsPreset graphicsPreset = GraphicsPreset::Auto;
    static const char* graphicsPresetName(GraphicsPreset p) {
        return p == GraphicsPreset::Original ? "original" : p == GraphicsPreset::Enhanced ? "enhanced"
             : p == GraphicsPreset::ThreeD ? "3d" : p == GraphicsPreset::ThreeDClassic ? "3d-classic"
             : p == GraphicsPreset::Custom ? "custom" : "";
    }
    static GraphicsPreset graphicsPresetFrom(const std::string& v) {
        return v == "original" ? GraphicsPreset::Original : v == "enhanced" ? GraphicsPreset::Enhanced
             : v == "3d" ? GraphicsPreset::ThreeD : v == "3d-classic" ? GraphicsPreset::ThreeDClassic
             : v == "custom" ? GraphicsPreset::Custom : GraphicsPreset::Auto;
    }
    // Whether the current values are exactly preset `p` (Original / Enhanced / ThreeD / ThreeDClassic).
    static bool isThreeDPreset(GraphicsPreset p) { return p == GraphicsPreset::ThreeD || p == GraphicsPreset::ThreeDClassic; }
    bool matchesPreset(GraphicsPreset p) const;
    // The preset shown as active: the stored one while it matches (Custom stays Custom), else the
    // first preset the values match, else Custom.
    GraphicsPreset activePreset() const;
    // Sets the values of preset `p` (Original / Enhanced / ThreeD / ThreeDClassic) and remembers it.
    void applyPreset(GraphicsPreset p);
    // The values a preset sets, for change detection: an option row that changes any of them
    // marks the preset Custom (noteGraphicsEdit).
    struct PresetValues {
        Graphics graphics;
        std::string artPack;
        Terrain2D terrain2d;
        Terrain3D terrain3d;
        bool shadows3d;
        Models3D models3d;
        Effects effects;
        Shroud shroud;
        ShroudLook shroudLook;
        HealthBars healthBars;
        PanelTransparency panelTransparency;
        ClassicView classicView;
        TimeOfDay timeOfDay;
        Lighting lighting;
        VehicleAnimation vehicleAnimation;
        bool reimagined;  // tells 3D (Reimagined) from the plain 3D looks (owner 2026-11-18)
        bool operator==(const PresetValues&) const = default;
    };
    PresetValues presetValues() const;
    // Call with the values from before an options frame: any change makes the preset Custom.
    void noteGraphicsEdit(const PresetValues& before) {
        if (!(presetValues() == before)) graphicsPreset = GraphicsPreset::Custom;
    }
    // <pref path>/previews: the Graphics page's rendered previews (platform/preset_previews.hpp);
    // empty without a pref path.
    static std::string previewCacheDir();
    bool fullscreen = kDevicePlatform;  // iPad: always full screen
    // "Resolution (fullscreen)" (GitHub issue #7; not part of a preset; settings.ini "fullscreenScale"): the share of the
    // desktop's pixels per axis the game renders at in fullscreen (100 = the desktop's resolution, 75 / 67 / 50), scaled
    // up to the display with linear filtering (SDL logical presentation). The UI is laid out for the lower resolution, so
    // it gets bigger; every internal render target (3D scene, shroud haze, bloom...) follows the smaller size.
    int fullscreenScale = 100;
    static int fullscreenScaleFrom(int v) { return v >= 88 ? 100 : v >= 71 ? 75 : v >= 58 ? 67 : 50; }
    static constexpr int kFullscreenScales[4] = {100, 75, 67, 50};
    // Stereo 3D output (not part of a preset, render only; platform/stereo.hpp; rodion-dolin, GitHub #75): side by side
    // or top-bottom for a VR headset's theatre / a 3D display / free viewing, the whole app (menus included). settings.ini
    // "stereo3d" off | sbs (Half SBS) | sbs-full | sbs-aspect | tb (Half TB) | tb-full - the names of the first stereo
    // step (0.0.6-test1: sbs / sbs-aspect / tb) keep their meaning. Full SBS / TB: each eye a half of the output at its
    // own pixels (the game lays itself out in it: W/2 x H, W x H/2); Half SBS / TB: each eye the whole frame (W x H)
    // squeezed into a half (the viewer stretches it back); SBS aspect: each eye the whole frame shrunk to W/2 x H/2, its
    // true aspect, letterboxed. The 3D view draws one picture per eye; the UI, menus, movies and the 2D views are flat
    // (the same in both eyes). The depth controls (render3d/camera3d.hpp Camera3D::stereoEye), in percent:
    //   "stereoSeparation"  Eye separation 0..400, default 50: the distance between the eyes' cameras, linear -
    //                       B = 0.06 * camera distance * separation (50 % = 3 % of the camera distance); 0 = a flat
    //                       picture in the stereo format. (It absorbed the first step's World scale, which divided the
    //                       same distance: a file with "stereoWorldScale" loads as separation * 100 / worldScale.)
    //   "stereoConvergence" Convergence 50..200, default 100: the screen-depth (zero-parallax) plane in percent of the
    //                       camera distance, moved by the projections' shift alone; the cameras' distance and the
    //                       objects' relative parallax stay;
    //   "stereoSwap"        the right eye's picture in the left / top place.
    enum class Stereo { Off, FullSbs, HalfSbs, SbsAspect, FullTb, HalfTb };  // (StereoOutput::Layout's order)
    Stereo stereo = Stereo::Off;
    int stereoSeparation = 50, stereoConvergence = 100;
    bool stereoSwap = false;
    static constexpr int kMinStereoSeparation = 0, kMaxStereoSeparation = 400, kMinStereoConvergence = 50,
                         kMaxStereoConvergence = 200;
    static const char* stereoName(Stereo v) {
        switch (v) {
        case Stereo::FullSbs: return "sbs-full";
        case Stereo::HalfSbs: return "sbs";
        case Stereo::SbsAspect: return "sbs-aspect";
        case Stereo::FullTb: return "tb-full";
        case Stereo::HalfTb: return "tb";
        default: return "off";
        }
    }
    // (also the names of the PR's preview builds: sbs-half / tb-half / full / half)
    static Stereo stereoFrom(const std::string& v) {
        if (v == "sbs-full" || v == "full") return Stereo::FullSbs;
        if (v == "sbs" || v == "sbs-half" || v == "half" || v == "on") return Stereo::HalfSbs;
        if (v == "sbs-aspect") return Stereo::SbsAspect;
        if (v == "tb-full") return Stereo::FullTb;
        if (v == "tb" || v == "tb-half") return Stereo::HalfTb;
        return Stereo::Off;
    }
    // The first step's World scale folded into Eye separation (see above): 25..400 %.
    static int stereoSeparationFromWorldScale(int separation, int worldScalePct) {
        const int ws = worldScalePct < 25 ? 25 : worldScalePct > 400 ? 400 : worldScalePct;
        const int v = (separation * 100 + ws / 2) / ws;
        return v < kMinStereoSeparation ? kMinStereoSeparation : v > kMaxStereoSeparation ? kMaxStereoSeparation : v;
    }
    float musicVolume = 0.35f; // 0..1
    // Skirmish music: false = the original (arakatak.aud, looped all game), true = not original: after
    // that track, a random other one of the house's list as in the campaign (music.hpp).
    // settings.ini "musicShuffle".
    bool musicShuffle = true;
    float soundVolume = 0.8f;  // 0..1
    // Original options (dune2000.ini [Options]; re/notes/timing.md):
    // GameSpeed 0..100 (default 75) picks the model tick rate (gameTicksPerSecond()),
    // ScrollRate 4..40 (default 20) = pixels the view scrolls per drawn frame.
    int gameSpeed = 75;
    int scrollRate = 20;
    // False until gameSpeed is read from settings.ini; then the original dune2000.ini is imported once.
    bool speedFromFile = false;
    // Mouse scheme: Original = left click selects / orders, right click deselects (0x4433a0);
    // Modern = left click selects, right click orders.
    enum class Controls { Original, Modern };
    Controls controls = Controls::Original;
    // A new installation follows the chosen preset until the player chooses
    // controls or leaves Setup. Existing settings keep the player's choice.
    bool controlsChosen = true;
    bool smoothMotion = true;
    // Frame-time overlay (fps, frame / CPU ms; App::drawPerfOverlay). iPad: four-finger tap;
    // Options "Frame time". settings.ini "perfOverlay".
    bool perfOverlay = false;
    // iPad: the device performance profile applied once to the defaults ("" = not yet; "lite" for
    // A10/A12-class iPads and under 3.5 GB of memory, "basic" for a small graphics chip, "standard" otherwise;
    // platform/device_class.hpp). "deviceProfile".
    std::string deviceProfile;
    // Render resolution (not original): Full = the window's real pixels on a Retina display
    // (SDL_WINDOW_HIGH_PIXEL_DENSITY: 2160x1620 on a 10.2" iPad, 2x on a Retina Mac), Half = the
    // point resolution (1080x810; a quarter of the pixels to fill), Auto = Half on the A10 /
    // A12-class iPads (platform_info.hpp DeviceTier::Low), Full everywhere else. Layout, map
    // zoom, UI scale and touch distances are in points times the density, so both look the same
    // size; Full is sharper. Read when the window is created: a change applies at the next start.
    // settings.ini "renderResolution" (auto|full|half); --render-resolution for one run.
    enum class RenderResolution { Auto, Full, Half };
    RenderResolution renderResolution = RenderResolution::Auto;
    static const char* renderResolutionName(RenderResolution v) {
        return v == RenderResolution::Full ? "full" : v == RenderResolution::Half ? "half" : "auto";
    }
    static RenderResolution renderResolutionFrom(const std::string& v) {
        return v == "full" ? RenderResolution::Full : v == "half" ? RenderResolution::Half : RenderResolution::Auto;
    }
    // Whether the window gets SDL_WINDOW_HIGH_PIXEL_DENSITY (resolves Auto with the device tier).
    bool fullPixelDensity() const;
    // The lighter defaults for a slow device: Classic effects, classic shroud, 3D -> Enhanced, the
    // built-in upscaled art (not a pack), panel transparency off (docs/ios.md "Performance").
    void applyLiteProfile();
    // The device class turned out to be "basic" (the graphics chip is known only after the renderer is made): a named preset
    // moves to what it means on such a device. A Custom mix, and everything the player changes afterwards, stays.
    // False: the player's own mix, left as it is.
    bool moveToBasicProfile();
    // A phone, tablet or TV with little memory ("lite") or a small graphics chip ("basic", platform/device_class.hpp). There
    // the Enhanced / 3D presets have the plain soft shroud instead of the sandstorm, and Quality Low (no half-float drawing).
    bool weakDevice() const { return deviceProfile == "lite" || deviceProfile == "basic"; }
    ShroudLook presetShroudLook() const { return weakDevice() ? ShroudLook::Black : ShroudLook::Sandstorm; }
    Quality presetQuality() const { return weakDevice() ? Quality::Low : Quality::High; }
    // Unit production clicks (not original; re/notes/economy.md §10): Original = the original's
    // pick / hold / cancel. Extended adds counts and repeating turns (Alt+left),
    // right cancels the type, Ctrl+right removes one. settings.ini "productionQueue" (original|extended).
    enum class ProductionQueue { Original, Extended };
    ProductionQueue productionQueue = ProductionQueue::Extended;
    bool extendedQueue() const { return productionQueue == ProductionQueue::Extended; }
    // "Unit ready announcement" (not original; Slovnoslon, YouTube 2026-12-08): EveryUnit = the mentat's "unit ready"
    // for every unit that comes out (original); OrderComplete = only when the factory's queue is empty, i.e. for the last
    // unit of an extended-queue order (World::unitOrderComplete; an infinite queue stays quiet). Speech only: the
    // simulation is untouched. settings.ini "unitReadySpeech" every|order.
    enum class UnitReadySpeech { EveryUnit, OrderComplete };
    UnitReadySpeech unitReadySpeech = UnitReadySpeech::EveryUnit;
    // The cheat menu (pause menu button, Ctrl+Shift+C). settings.ini "cheats".
    bool cheats = true;
    // Factory rally points (not original; game/rally.cpp): with an own factory selected, Original
    // controls Alt+left click / Modern controls right click on the ground sets its rally point.
    // settings.ini "rallyPoints".
    bool rallyPoints = true;
    // settings.ini "editorAiAssistant": the map editor's live link for AI assistants (docs/editor-mcp.md): while the
    // editor is open the game listens on 127.0.0.1 and shows a pairing code. Off by default (owner 2026-12-19).
    bool editorAiAssistant = false;
    // Attack-move (not original; game/attack_move.cpp): hold A and click the ground (Original
    // controls: left click; Modern: right click, or A then a click) - the selected units walk there
    // and fight what they meet. On in the Enhanced / 3D presets, off in Original (not part of the
    // preset match). settings.ini "attackMove".
    bool attackMove = false;
    // "Right-drag keeps selection" (not original; Original controls only): ON = a right click deselects on
    // the button RELEASE and only when the mouse did not move past the drag threshold, so a right-drag pan
    // keeps the selection; OFF = deselect on the press as in the 1998 game. Not part of the preset match
    // (ON in every preset). settings.ini "rightDragKeepsSelection".
    bool rightDragKeepsSelection = true;
    // "Scroll wheel / trackpad" (issue #9): what two-finger scrolling does. Auto tells the device per wheel event
    // (render/scroll_input.hpp); Trackpad: scroll pans the map, pinch / right button held + scroll zooms; Mouse: the
    // wheel zooms (the old behaviour). Input only, not part of the preset match. settings.ini "scrollDevice".
    enum class ScrollDevice { Auto, Trackpad, Mouse };
    ScrollDevice scrollDevice = ScrollDevice::Auto;
    static const char* scrollDeviceName(ScrollDevice v) {
        return v == ScrollDevice::Trackpad ? "trackpad" : v == ScrollDevice::Mouse ? "mouse" : "auto";
    }
    static ScrollDevice scrollDeviceFrom(const std::string& v) {
        return v == "trackpad" ? ScrollDevice::Trackpad : v == "mouse" ? ScrollDevice::Mouse : ScrollDevice::Auto;
    }
    // Tactical pause (not original; docs/STATUS.md "Tactical pause"): Space (or the touch Pause
    // button) stops the battle while every order, selection, build and placement still works; the
    // orders wait in the world's order queue and run on the first tick after the resume. Single-player
    // sessions only (there is no network play). On in the Enhanced / 3D presets, off in Original (not
    // part of the preset match). settings.ini "tacticalPause".
    bool tacticalPause = false;
    // Announcer (not original; game/sound_system.hpp "Modern announcer"): Original = the 1998 speech queue exactly
    // (a full ring drops the new line, so a BUILDREADY can be lost in a fight). Modern = "construction / unit /
    // upgrade ready" lines are never dropped (they replace the newest waiting warning, else wait for a free slot)
    // and a warning already waiting is not queued twice. Off in the Original preset, on in Enhanced / 3D (not part
    // of the preset match). settings.ini "announcer=original|modern".
    bool modernAnnouncer = false;
    // Minimap without radar (not original; a controls option, not part of the preset match): what the radar box
    // does while the radar is off (no outpost / low power, World::radarActive). Original = the house logo / "radar
    // offline" screen that takes no clicks (exact 1998). Navigate (like the PS1 version) = a black box with only the
    // camera rectangle (nothing revealed) and a left click / drag (touch: tap / drag) moves the camera; radar orders
    // still need a working radar.
    // Default Auto: Navigate when Graphics is Enhanced / 3D or on touch platforms (iPad / Android: no edge scrolling),
    // Original when Graphics is Original on desktop. Decided live (minimapNavigates()).
    // settings.ini "minimapWithoutRadar" (auto|original|navigate), --minimap-without-radar.
    enum class MinimapNav { Auto, Original, Navigate };
    MinimapNav minimapNav = MinimapNav::Auto;
    bool minimapNavigates() const {
        return minimapNav == MinimapNav::Navigate || (minimapNav == MinimapNav::Auto && (kTouchPlatform || graphics != Graphics::Original));
    }
    static MinimapNav minimapNavFrom(const std::string& v) {
        return v == "navigate" ? MinimapNav::Navigate : v == "original" ? MinimapNav::Original : MinimapNav::Auto;
    }
    static const char* minimapNavName(MinimapNav n) {
        return n == MinimapNav::Navigate ? "navigate" : n == MinimapNav::Original ? "original" : "auto";
    }
    // Wildlife (not original; render only - docs/enhanced-graphics.md "Wildlife", render/wildlife.*): a few small desert
    // animals of our own design on the battlefield - jumping mice on the open sand that dart away and burrow when a
    // unit comes near, a hawk or two circling high (drifting away from fighting), bats near the rock edges at dusk /
    // night, scorpions by the rocks that scuttle into cracks. Never part of the simulation (no World objects, no game
    // RNG, not saved); never on shrouded cells. Enhanced 2D and 3D. On in the Enhanced / 3D presets, off in Original
    // (not part of the preset match). settings.ini "wildlife" on|off.
    bool wildlife = false;
    // "Unit movement" (not original; game/modern_move.cpp, docs/modern-movement.md): a game rule
    // chosen per game - Original = the original's tile-by-tile MoveUnit (bit-exact), Modern =
    // free-angle driving with acceleration, smooth paths and group spreading for ground vehicles.
    // Used for new campaign / custom games and as the skirmish lobby's default; saved with each
    // game (GameStart / SaveMeta). Original everywhere by default (not part of any preset).
    // settings.ini "unitMovement" (original|modern).
    bool modernMovement = false;
    // Independent opt-in. Graphics changes never change the rule of a running game.
    bool infantryTurns = false;
    bool newGameInfantryTurns() const { return graphics != Graphics::Original && infantryTurns; }
    // Optional game rule. Retain the preference across graphics changes,
    // suppress it for a new Original game and respect saves and the host.
    bool factoryQueues = false;  // new games, independent of graphics and Extended queue
    bool veterancy = false;
    bool newGameVeterancy() const { return graphics != Graphics::Original && veterancy; }
    // "Starport: retry blocked deliveries" (PR #44) and "Build on the top row of the map" (issue #28): per-game rules
    // like modernMovement (GameStart / SaveMeta / mp_rules). On in the Enhanced / 3D presets, off in Original.
    // settings.ini "starportRetry" / "buildTopRow" (0|1).
    bool starportRetry = false, buildTopRow = false;
    // "Wall repair" (Wolfblade / TAK02, Discord 2026-12-07; game World::wallRepair): repair mode works on own walls
    // and a finished wall placed on an own damaged wall restores it. A per-game rule like starportRetry (GameStart /
    // SaveMeta / mp_rules::kWallRepair); on in the Enhanced / 3D presets, off in Original. settings.ini "wallRepair".
    bool wallRepair = false;
    // "Starport order limit" (Duke Falcon, forum.dune2k.com 2026-12-08; game World::starportOrderLimit): units per
    // starport order, 6 (original) / 10 / 15 / 20 / 0 = Unlimited (one frigate, 40). A per-game rule like modernAi
    // (GameStart / SaveMeta / mp_rules::kStarportLimitMask); it changes the balance, so no preset raises it (the
    // Original preset puts it back to 6). settings.ini "starportOrderLimit".
    int starportOrderLimit = 6;
    // "Last enemy units" (strategyfun and MrChaser, YouTube co-op stream; the owner, 2026-12-09; game World::ignoreLastHarvesters): Original / Ignore harvesters - a computer
    // side with no buildings left is not kept alive by its unarmed vehicles (a hidden last harvester). A per-game rule
    // like wallRepair (GameStart / SaveMeta / mp_rules::kIgnoreLastHarvesters); on in the Enhanced / 3D presets, off
    // in Original. settings.ini "ignoreLastHarvesters".
    bool ignoreLastHarvesters = false;
    // "Show last enemies" (owner 2026-12-09; presentation only, platform/last_enemies.*): when a computer side has no
    // buildings and at most 5 ground units left, they pulse on the minimap / radar and markers at the screen edge
    // point at them. Never for human opponents. On in the Enhanced / 3D presets. settings.ini "showLastEnemies".
    bool showLastEnemies = false;
    // "Skirmish timer" (mrcalhoun, CTLN7 and X3M, Discord; render/shown_timer.hpp): the countdown in skirmish and
    // multiplayer battles, which only serves as a reference. Presentation only; missions always show theirs. Shown in the
    // Original preset, hidden in Enhanced / 3D. settings.ini "skirmishTimer".
    bool skirmishTimer = true;
    // "Show partner's cursor / pings / camera" (co-op awareness; strategyfun and MrChaser, YouTube co-op stream; the owner;
    // presentation only, docs/multiplayer.md section 17): an allied player's building placement footprint, map pings and
    // camera frame on the minimap. On in every preset. settings.ini "showPartnerAwareness".
    bool showPartnerAwareness = true;
    // "Confine mouse" (not original; rodion-dolin, GitHub #75 review; App::updateMouseConfine): keeps the pointer inside the
    // window while the game has the focus - with stereo output inside the eye picture it is in, so it cannot jump to the
    // other picture and edge scrolling works at that picture's edges. Off by default, not part of a preset. settings.ini
    // "mouseConfine".
    bool mouseConfine = false;
    // "Worms eat thumpers" (X3M, Discord #general 2026-12-05; game World::wormsEatThumpers): Original / On - a worm that
    // reaches a deployed thumper eats it after a short wait (the original never eats infantry, so the worm only sits
    // there). A per-game rule (GameStart / SaveMeta / mp_rules::kWormsEatThumpers); on in the Enhanced / 3D presets,
    // off in Original. settings.ini "wormsEatThumpers".
    bool wormsEatThumpers = false;
    // "Free harvester when none left" (Module and TAK02, Discord #suggestions 2026-12-09; game World::freeHarvester):
    // every side that still owns a refinery but has lost every harvester gets one by carryall after about 20 s. A
    // per-game rule (GameStart / SaveMeta / mp_rules::kFreeHarvester); on in the Enhanced / 3D presets, off in
    // Original. settings.ini "freeHarvester".
    bool freeHarvester = false;
    // "Concrete" (Slon, Discord, ROADMAP 0.0.7; first "Building decay", completed by the owner 2026-12-19; game
    // World::noBuildingDecay): Original / Not needed - buildings start at full health without concrete, never decay, and
    // concrete is neither offered nor laid automatically. "Firing on the move" (Slon; World::fireOnTheMove): Original / On -
    // turreted vehicles fire while driving. Per-game rules (GameStart / SaveMeta / mp_rules::kNoBuildingDecay /
    // kFireOnTheMove); Original in every preset (no preset turns them on). settings.ini "noBuildingDecay",
    // "fireOnTheMove".
    bool noBuildingDecay = false;
    bool fireOnTheMove = false;
    // 0.0.7 per-game rules (GameStart / SaveMeta / mp_rules), Original in every preset (no preset changes them):
    // "Build speed" (DaveKing12345, GitHub #86; World::buildSpeedPercent): 100 Original / 150 / 200 / 300 percent.
    // "Multiplayer-only units" (DaveKing12345, GitHub #88; World::noMpOnlyUnits): On (Original) / Off.
    // "Idle harvesters" (MrChaser and strategyfun, YouTube; World::idleHarvesters): Original / Back to work.
    // "Start positions" (Pirate667, Discord; SkirmishSetup::sharedStarts): Original / Shared (skirmish setup).
    // settings.ini "buildSpeed", "noMpOnlyUnits", "idleHarvesters", "sharedStarts".
    int buildSpeed = 100;
    bool noMpOnlyUnits = false;
    bool idleHarvesters = false;
    bool sharedStarts = false;
    // "Building placement" (disorderforever-cmd, GitHub #90; World::pushInfantry): Original / Push infantry (own soldiers
    // walk off a building placed over them). New games; multiplayer: the lobby's rule (mp_rules2::kPushInfantry).
    // Original in every preset. settings.ini "pushInfantry".
    bool pushInfantry = false;
    // "Construction" (the owner, after X3M, TAK02, TheVekToR, CTLN7, Nanakio and Module, Discord; World::onSite): Original /
    // On site (placed first, then built on its place). New games; multiplayer: the lobby's rule. Original in every preset.
    bool onSite = false;
    bool repairAirlift = false;  // Repair Pad flag, optional return flight. Off in every preset.
    bool smarterHarvesters = false;
    bool imperialGuard = false;  // Skirmishes with an Imperial player only.
    // "Fog of war" (Mihail, Discord; snowgoos and strategyfun, YouTube; game/fog.hpp): single player and skirmish
    // (multiplayer: the lobby's rule mp_rules::kFogOfWar). Off in every preset. settings.ini "fogOfWar".
    bool fogOfWar = false;
    // "Co-op enemy strength" (the owner 2026-12-09, after strategyfun and MrChaser's co-op stream; game
    // World::coopScaleEnemies): the default of the co-op lobbies' "Enemy strength" rule (mp_rules::enemyStrengthOf):
    // 0 Normal, 1 Co-op (scaled), 2 Hard co-op. Only co-op games use it (versus and single player never). Co-op in
    // every preset. settings.ini "coopEnemyStrength" (0..2).
    int coopEnemyStrength = 1;
    // "AI: Modern" (not original; game/ai_modern.cpp): the computer players gather their armies and attack in
    // massed waves. A per-game rule (GameStart / SaveMeta / mp_rules::kModernAi). On in the Enhanced / 3D presets
    // since 2026-12-09 (the owner, after strategyfun and MrChaser's co-op stream saw few attacks), off in Original;
    // Custom keeps the player's choice. settings.ini "modernAi" (0|1), "modernAiRev" (the default migration marker).
    bool modernAi = false;
    // "AI strength: Scale to player" (not original; GitHub #90, disorderforever-cmd; World::setModernAiScaling, needs
    // "AI: Modern"): the computer players' waves follow the enemy's army, buildings and money instead of the fixed wave
    // size per difficulty. Single-player games only (no lobby rule yet); off in every preset. settings.ini
    // "aiScaleToPlayer" (0|1).
    bool aiScaleToPlayer = false;
    // "Game rules (1998 CD data)" (docs/cd-vs-106.md; formats/rules106.hpp): only with the CD's 1.00 data. Auto = 1.06 in
    // skirmish and multiplayer (so CD players can play online with 1.06 / Gruntmods players), the data's own 1.00 in the
    // campaign; Installed = 1.00 everywhere (the original CD experience); V106 = 1.06 everywhere. Saves keep what they
    // were started with (SaveMeta::cdRules106). settings.ini "cdRules" (auto|1.00|1.06).
    enum class CdRules : std::uint8_t { Auto, Installed, V106 };
    CdRules cdRules = CdRules::Auto;
    // A new game on 1.00 data uses the 1.06 rules (`multiplayerOrSkirmish`: the game's kind).
    bool cdRules106For(bool multiplayerOrSkirmish) const {
        return cdRules == CdRules::V106 || (cdRules == CdRules::Auto && multiplayerOrSkirmish);
    }
    // Smooth camera (not original; docs/STATUS.md "Smooth camera", platform/camera_smooth.hpp):
    // keyboard / edge scrolling accelerates and decelerates, a right-drag pan keeps a little
    // momentum when released, the wheel zoom glides to its target around the cursor, minimap jumps
    // glide when near, 3D turn / tilt keys ease, and vehicles' drawn positions ease their starts /
    // stops (render only). On in the Enhanced / 3D presets, off in Original (the original
    // scrolling; not part of the preset match). settings.ini "smoothCamera".
    bool smoothCamera = false;
    // Upgrade reminder (not original; render/command_panel.cpp): the whole UPGRADE button pulses softly while an
    // upgrade can be started. On in the Enhanced / 3D presets, off in Original (the classic sidebar shows no pulse
    // unless it is turned on there). Presentation only. settings.ini "upgradeReminder".
    bool upgradeReminder = false;
    // Cursor size (not original; GitHub #20, 4K / ultrawide players): "auto" | "100" | "150" | "200" | "300" - the pointer
    // in Enhanced / 3D (battlefield, menus, the system cursor); auto = today's size, at least 150 % from 1440p and
    // 200 % above 1600 px of output height; a percentage = that size in screen points everywhere. Graphics: Original keeps
    // its game-pixel cursor. settings.ini "cursorSize"; not part of a preset.
    std::string cursorSize = "auto";
    // Shift + a control group key adds that group to the selection (not original; GitHub #21, C&C style). Modern controls
    // only. settings.ini "shiftAddsGroup".
    bool shiftAddsGroup = true;
    // Shift-queued orders (not original; game/order_queue.cpp; LongJohnNova / CTLN7, Discord; DaveKing12345, GitHub #97):
    // with Modern controls, Shift + an order (right click, A + click, the minimap) appends it to each selected unit's
    // order list; a plain order clears the list. Original controls stay as in 1998. settings.ini "shiftQueue".
    bool shiftQueue = true;
    // "Attack-move confirm" (not original; Slon, Discord 2026-12-18): with Modern mouse controls, which button gives the
    // armed attack-move (A, then a click). Right click (the default) works like every other Modern order: the right
    // click (Shift + right click: queued) sends the units, a left click cancels the mode. Left click keeps the old
    // behaviour (A, then a left click; a right click drops the mode and gives a plain order). Holding A while clicking
    // follows the same button. Original controls, touch and gamepad are not affected. settings.ini
    // "attackMoveConfirm" right|left.
    enum class AttackMoveConfirm { RightClick, LeftClick };
    AttackMoveConfirm attackMoveConfirm = AttackMoveConfirm::RightClick;
    // Target lines (not original; render/target_lines.hpp): in Enhanced / 3D, lines from the selected units to their
    // targets and queued waypoints (green move, red attack, orange attack-move), shown while Shift is held or a unit has
    // a list, and for a moment after an order. Presentation only; Graphics: Original never draws them.
    // settings.ini "targetLines".
    // Three-way (owner 2026-12-18): Off / Brief (the default: a flash on each order, persistent for queued routes and
    // while Shift is held) / Always (every selected unit's line to its target and queued steps). The file also accepts
    // the old 1 / 0 (= Brief / Off); written as off / brief / always.
    enum class TargetLines { Off, Brief, Always };
    TargetLines targetLines = TargetLines::Brief;
    // "Double-click selects" (not original; TAK02, Discord - World in Conflict style): what a double-click / double tap
    // on an own unit selects besides it - every own unit of its type on the screen (0, the default and the behaviour
    // since PR #42) or only those within 5 / 10 / 15 cells of the clicked unit (render/selection.hpp
    // selectUnitsOfTypeNear). Shift + double-click still takes the whole map. Modern controls, touch and gamepad;
    // selection only. settings.ini "doubleClickSelect" screen|5|10|15.
    int doubleClickRadius = 0;
    // "Double-click selects type" (not original; Slovnoslon, YouTube 2026-12-08): the double-click type selection above
    // also with the Original mouse controls (the first click selects the unit as in 1998, the second adds its type; the
    // "Double-click selects" range applies). Off by default so the Original controls stay exact. settings.ini
    // "doubleClickOriginal".
    bool doubleClickOriginal = false;
    bool repairButtons = false;  // two group actions next to the wrench on the Enhanced sidebar
    static int doubleClickRadiusFrom(const std::string& v) { return v == "5" ? 5 : v == "10" ? 10 : v == "15" ? 15 : 0; }
    // "Box select harvesters" (not original; l0cal, Discord; Deimos_Fresh, YouTube): Yes = a selection box takes every
    // own unit in it (as before); No = a box that also holds other units leaves the harvesters and MCVs out (a box with
    // only harvesters / MCVs still takes them; render/selection.hpp skipEconomyUnits). Every selection box, Original controls
    // included since 0.0.7 (GitHub #92); the default Yes keeps the 1998 box. settings.ini "boxSelectHarvesters".
    bool boxSelectHarvesters = true;
    // "Long press: Attack-move" (not original; Tempgame, Discord 2026-12-22; platform/touch_logic.hpp): on a touch
    // screen, a long press released without dragging gives the selected armed units an attack-move there. The row shows
    // only with a touch screen. settings.ini "longPressAttackMove".
    bool longPressAttackMove = true;
    // "Drag scrolling" (not original; a ModDB guest 2026-12-07; older wishes "Reverse mouse scrolling" / "right-mouse
    // scrolling like C&C"): how a right-button drag moves the view. Grab = the map follows the pointer (as before);
    // Push = the view scrolls in the drag's direction, faster the farther the pointer is from where the button went
    // down (Command & Conquer style). Input only. settings.ini "dragScroll" grab|push|off.
    enum class DragScroll { Grab, Push, Off };  // Off (owner 2026-12-12, Slovnoslon YouTube): mouse buttons never move the map
    DragScroll dragScroll = DragScroll::Grab;
    // The battlefield keys the player changed (Options -> Controls -> Key bindings; platform/keybindings.hpp): settings.ini
    // "keys.base" and one "key.<action>" line per changed action. Empty = the built-in keys of the mouse scheme in use.
    KeyMap keys;
    // The gamepad's buttons (Options -> Controls -> Key bindings, the Gamepad column; platform/gamepad_bindings.hpp):
    // settings.ini "pad.preset" and one "pad.<action>" line per action that differs from the preset.
    PadMap pad = padPreset(PadPreset::Default);
    // TV mode (gamepad / TV remote, docs/gamepad.md): Auto = on for Android TV and for a fullscreen window wider than
    // 1600 px while a gamepad is the active device; On / Off forced. TV mode: the Enhanced UI one step larger, a larger
    // cursor and larger button hints. settings.ini "tvMode" (auto|off|on).
    enum class TvMode { Auto, Off, On };
    TvMode tvMode = TvMode::Auto;
    // Runtime only. A fullscreen desktop gamepad can select the TV panel
    // even with the screen layout on Auto. Options must edit that panel.
    bool autoTvActive = false;
    bool tvControls() const { return tvMode == TvMode::On || (tvMode == TvMode::Auto && autoTvActive); }
    // Auto save (not original; GitHub #16): minutes between automatic saves, 0 = off (0 / 5 / 10 / 15); 10 in the
    // Enhanced / 3D presets, off in Original. Three rotating autosave slots beside the ten manual ones, plus one after a
    // won mission; never in multiplayer or during the game-end sequence. settings.ini "autoSave".
    int autoSave = 0;
    // Smooth driving (not original; docs/STATUS.md "Smooth driving", render/smooth_drive.hpp): ground
    // vehicles are drawn driving round the corners of their route (curves through the tile centres,
    // creeping round while the original turns in place), facing where they drive, their turrets
    // slewing between the 32 steps; render only (needs Smooth unit motion; Enhanced / 3D). On in
    // the Enhanced / 3D presets, off in Original (not part of the preset match). settings.ini
    // "smoothDriving".
    bool smoothDriving = false;
    // Building placement (Graphics: 3D models or Enhanced with the redesign pack, docs/3d-mode.md "Drop-in
    // build-up", "Assemble build-up"): how a placed building's model appears during the original's
    // build-up time - Rise = up out of the rock (render/building_rise.hpp), DropIn = it
    // comes down folded, lands in a dust cloud and unfolds (render/building_dropin.hpp), Assemble = it
    // is built up from the ground part by part (render/building_assemble.hpp). Site adds the crane
    // and section assembly on redesigned 2D art (render/site_crane.hpp). Render only, same
    // duration. Assemble in the Enhanced / 3D presets, Rise in Original (not part of the preset match).
    // settings.ini "buildingPlacement" (rise|dropin|assemble|site); --building-placement for one run.
    enum class BuildingPlacement { Rise, DropIn, Assemble, Site };
    BuildingPlacement buildingPlacement = BuildingPlacement::Rise;
    static const char* buildingPlacementName(BuildingPlacement v) {
        if (v == BuildingPlacement::Site) return "site";
        return v == BuildingPlacement::DropIn ? "dropin" : v == BuildingPlacement::Assemble ? "assemble" : "rise";
    }
    static BuildingPlacement buildingPlacementFrom(const std::string& v) {
        if (v == "site") return BuildingPlacement::Site;
        if (v == "assemble") return BuildingPlacement::Assemble;
        return v == "dropin" || v == "drop-in" ? BuildingPlacement::DropIn : BuildingPlacement::Rise;
    }
    // Limits (not original when on; default Original in every preset). "Order limit": the
    // original gives one group order to at most 64 of the selected units (Generate*Order
    // 0x459450..; re/notes/limits.md), Unlimited = all of them - applies at once. "Unit limit":
    // the original's 1000 shared object slots per side, Unlimited = the pool grows (up to
    // game::kMaxObjectsUnlimited) - used by new games (saved with the game).
    // settings.ini "orderLimit" / "unitLimit" (original|unlimited).
    bool unlimitedOrders = false;
    bool unlimitedUnits = false;
    // Cutscenes (platform/movies.hpp): play the VQA movies where the original does (house
    // selection, briefings, endings, ...). settings.ini "cutscenes".
    bool cutscenes = true;
    // Local SubRip track to show. Empty leaves the movie untouched.
    std::string subtitleLanguage;
    // Startup movie: the original plays the full intro (MVE_INTRO1) the first time and the short
    // title movie (MVE_INTRO3 = mve_fast) on later starts. "introOnStartup", "introSeen".
    bool introOnStartup = true;
    bool introSeen = false;
    // PS1 disc image (.cue or .bin) used for movies that have no PC VQA file; the Russian disc
    // also gives the "Русский (PS1)" speech and cutscenes. "ps1Image".
    std::string ps1Image;
    // The local disc may have movies but no usable 3D models. Probe on startup / import and keep
    // the result in memory. Preset detection and drawing previews run every frame.
    std::string ps1Override;  // --ps1 applies to this run only
    const std::string& ps1ModelImage() const { return ps1Override.empty() ? ps1Image : ps1Override; }
    bool ps1ModelsReady = false;
    Models3D classicModels() const { return ps1ModelsReady ? Models3D::Ps1 : Models3D::New; }
    void setPs1ModelsReady(bool ready);
    void refreshPs1Models();
    bool setPs1Image(const std::string& image, bool requireModels = false);
    // Game language (platform/language.hpp, docs/languages.md): "en", "fr", "de", "es", "ru-ps1",
    // "ru-pc", "ru-ai" switches text, fonts, speech and cutscenes together; the Advanced overrides
    // languageText / languageVoices / languageMovies ("" = follow `language`) mix them.
    // translationDir: a Russian PC translation folder ("" = <Dune 2000>/../ru-pc when present).
    std::string language = "en";
    std::string languageText, languageVoices, languageMovies;
    // The player picked the language (Options / Language page / --language, or a saved language other than English):
    // "languageChosen". Without a pick a Russian repack's stock text (formats/language.hpp isStockTextRussian) also
    // switches OpenD2K's own UI text to Russian (lang::uiLanguageFor).
    bool languageChosen = false;
    // Data folders whose "your Russian translation is not the original" prompt got "Don't show again" (Menu
    // ruRepackPrompt; '|'-separated). "ruRepackDismissed".
    std::string ruRepackDismissed;
    std::string translationDir;
    // The Russian AI voice set (Русский (AI); the ru-ai-voices download or tools/voice/gen_ru_ai.py): a folder holding GAMESFX/*.AUD
    // ("" = <pref path>/Voices/ru-ai). "aiVoicesDir".
    std::string aiVoicesDir;
    // Russian text (formats/language.hpp RuText; docs/languages.md): "fixes" = the Fargus translation with OpenD2K's
    // fixes on top (artpacks/lang/ru-fixes/Text.uib, docs/russian-translation-review.md; default), "fargus" = the
    // Fargus text only, "opend2k" = OpenD2K's own Russian text (text_ru.tsv). Without a Fargus folder the text is
    // always OpenD2K's. "russianText" (the old "russianTextFixes=0" reads as "fargus").
    std::string russianText = "fixes";
    // Original graphics: the game resolution (the community high-res patch's GameWidth /
    // GameHeight): "auto" (largest integer scale with at least 640x400 game pixels, filling the
    // window), "native" (the window's pixel size at scale 1) or "WxH" (e.g. "1024x768"). The
    // battlefield grows with it; the sidebar keeps its pixel size at the right edge. The frame is
    // rendered at that size and scaled to the window (nearest neighbour, letterboxed).
    std::string resolution = "auto";
    // The values offered in the options (first "auto", last "native").
    static const std::vector<std::string>& resolutionChoices();
    static std::string resolutionLabel(const std::string& r);  // "Auto", "Native", "1024x768"
    // Enhanced / 3D graphics: the in-game UI scale (screen pixels per original UI pixel):
    // "auto" (window height / 540 in quarter steps: 1.5 at 800 rows, 2 at 1080) or a percentage
    // "100".."300" (100 = the original 640x400 UI size). The battlefield is not scaled (zoom).
    std::string uiScale = kTouchPlatform ? "175" : "auto";
    static const std::vector<std::string>& uiScaleChoices();
    static std::string uiScaleLabel(const std::string& v);  // "Auto", "125%"
    // The UI scale for a window (outW x outH pixels); auto = autoK. Kept below ~40 % of the width.
    static float uiScaleFor(const std::string& v, float autoK, int outW);
    // The same setting in the menus of a phone (GitHub #109): a factor on their dp sizes. Auto and up to 175 (the touch
    // default) = 1, 300 = the largest the page layouts take: as if the screen were only kPhoneMenuMinW x H dp large.
    static constexpr float kPhoneMenuMinW = 620, kPhoneMenuMinH = 300;
    static float phoneMenuScale(const std::string& v, float wDp, float hDp) {
        const float pct = v.empty() || v[0] < '1' || v[0] > '9' ? 175.0f : float(std::atoi(v.c_str()));  // ("auto")
        const float maxK = std::clamp(std::min(wDp / kPhoneMenuMinW, hDp / kPhoneMenuMinH), 1.0f, 1.5f);
        return 1.0f + (maxK - 1.0f) * std::clamp((pct - 175.0f) / 125.0f, 0.0f, 1.0f);
    }
    // Touch layout (Enhanced / 3D, not original; docs/ios.md "Phone layout"): Phone = the full-screen
    // battlefield with a slim top bar, a small transparent radar and the sidebar as a right-edge
    // drawer (Session::phoneLayout); Tablet = the iPad column; Auto = Phone on an iPhone or a screen
    // whose short side is under 500 points, Tablet elsewhere (a Mac stays Tablet: --phone-layout
    // forces Phone for one run). TV (owner 2026-12-06) = the normal layout for a TV: never the phone layout, no on-screen
    // touch buttons (unless the screen is actually touched), TV mode sizes (docs/gamepad.md); Auto picks it on Android TV
    // and Apple TV (tvLayout()). settings.ini "touchLayout" (auto|phone|tablet|tv).
    enum class TouchLayout { Auto, Phone, Tablet, Tv };
    TouchLayout touchLayout = TouchLayout::Auto;
    static const char* touchLayoutName(TouchLayout v) {
        return v == TouchLayout::Phone ? "phone" : v == TouchLayout::Tablet ? "tablet" : v == TouchLayout::Tv ? "tv" : "auto";
    }
    static TouchLayout touchLayoutFrom(const std::string& v) {
        return v == "phone" ? TouchLayout::Phone : v == "tablet" ? TouchLayout::Tablet : v == "tv" ? TouchLayout::Tv : TouchLayout::Auto;
    }
    // The TV layout is in use: chosen, or Auto on a TV (Android TV / Apple TV).
    bool tvLayout() const;
    bool desktopSidebar() const { return !kTouchPlatform && touchLayout == TouchLayout::Auto && !tvLayout() && !tvControls(); }
    // Phone layout UI size: the top bar icons ~22 / 26 / 30 points (touch areas stay >= 44).
    // settings.ini "phoneUiSize" (tiny|small|normal).
    enum class PhoneUiSize { Tiny, Small, Normal };
    PhoneUiSize phoneUiSize = PhoneUiSize::Small;
    static const char* phoneUiSizeName(PhoneUiSize v) {
        return v == PhoneUiSize::Tiny ? "tiny" : v == PhoneUiSize::Normal ? "normal" : "small";
    }
    static PhoneUiSize phoneUiSizeFrom(const std::string& v) {
        return v == "tiny" ? PhoneUiSize::Tiny : v == "normal" ? PhoneUiSize::Normal : PhoneUiSize::Small;
    }
    // Phone layout quick-build strip: pinned unit types ("12,5") and how often each type was
    // ordered ("12:30,5:4"; most-built first). settings.ini "quickBuildPins" / "quickBuildCounts".
    std::string quickBuildPins, quickBuildCounts;
    // Game resolution (>= 640x400) for an output size in pixels. half: one half of a split screen, "auto" is then the
    // largest scale at which 640 x 400 fits, fractional too.
    static void gameResolution(const std::string& r, int outW, int outH, int& gameW, int& gameH, bool half = false);  // interpolate unit/projectile positions between model ticks (render only)
    // Skirmish lobby choices, remembered between runs.
    std::string skirmishMap = "2PLAY1";
    int skirmishHouse = 0, skirmishAi = 1, skirmishTech = 7, skirmishCredits = 5000, skirmishDifficulty = 1;
    // The original skirmish page's other values (Skirmish.uil): gNetUnitCount 0..10, gNetWorms
    // 0..3, gNetCrates, gNetPlayerColour 0..7, gNetPlayerName. skirmishDifficulty doubles as the
    // campaign's gDifficultyLevel (one global in the original, set by skill.uil too).
    int skirmishKit = 0;  // 0 MCV + army, then Outpost, Base, Full base. Army size stays independent.
    int skirmishUnits = 10, skirmishWorms = 0, skirmishColour = 0;  // worms Off, crates Off: the original's first-run gNetWorms / gNetCrates (both 0 until its saved options load)
    // The player's free colour (the multiplayer lobby's colour picker, docs/multiplayer.md "Free colours"):
    // 0x00RRGGBB; 0 = the preset skirmishColour above.
    int customColour = 0;
    bool skirmishCrates = false;
    // Team skirmish (not original; the Enhanced skirmish lobby's Players table): the player's team (0 none, 1..4)
    // and per computer player (up to 7) house (-1 random), colour (-1 automatic), team and AI difficulty
    // (-1 = skirmishDifficulty). Optional fifth value for starting credits (-1 = difficulty).
    struct SkirmishAiSlot {
        int house = -1, color = -1, team = 0, difficulty = -1, credits = -1;
    };
    int skirmishTeam = 0;
    std::array<SkirmishAiSlot, 7> skirmishAiSlots{};
    // Split screen (not original; docs/split-screen.md section 10): the lobby's switch, the halves, what player 2 is to
    // player 1, player 2's house and colour, the computer players of a split screen game.
    bool splitScreen = false;
    SplitLayout splitLayout = SplitLayout::Side;
    SplitRole splitRole = SplitRole::Ally;
    int splitHouse = 1, splitColour = 1, splitOpponents = 1;
    std::string playerName = "Player";
    // Multiplayer page (docs/multiplayer.md Phase C): the last address joined, the host's port and mode
    // (0 Versus, 1 Co-op skirmish, 2 Co-op mission).
    std::string mpLastIp;
    int mpPort = 47100, mpMode = 0;
    // The host's last lobby per mode (net/lobby_memory.hpp; docs/multiplayer.md section 15): every value and rule, the
    // map / mission, the computer rows. Used when the next room is hosted (LAN or online); "" = nothing remembered (the
    // lobby then starts from the gameplay options, as before 0.0.6). settings.ini "mpLobbyVersus" / "mpLobbyCoop" /
    // "mpLobbyMission". mpLobby(mode) picks one by Settings::mpMode's numbering.
    std::string mpLobbyVersus, mpLobbyCoop, mpLobbyMission;
    std::string& mpLobby(int mode) { return mode == 2 ? mpLobbyMission : mode == 1 ? mpLobbyCoop : mpLobbyVersus; }
    const std::string& mpLobby(int mode) const { return mode == 2 ? mpLobbyMission : mode == 1 ? mpLobbyCoop : mpLobbyVersus; }
    // Internet play (docs/online-play.md): the online servers, one per region ("US=host:port,EU=...";
    // empty = the built-in list net::defaultRegions(), not live until the owner deploys server/deploy), the
    // hosting region ("" = automatic: the lowest ping), whether a hosted room is listed (public) or joined by
    // its code only (private), the last room code joined, and "Connection: Always use server relay"
    // (mpRelayOnly: no NAT punching, for players whose routers misbehave).
    std::string mpRegion;
    std::string mpServers;  // runtime only (--server): never read from or written to settings.ini; empty = the built-in regions
    // The website of the community workshop, for tests only (settings.ini "workshopServer", --workshop-server): https, or
    // http on this computer. Empty = opend2k.com. A signed-in game's key belongs to one address (workshop_account.hpp).
    std::string workshopServer, workshopServerRun;  // the second: --workshop-server, never saved
    const std::string& workshopAddress() const { return workshopServerRun.empty() ? workshopServer : workshopServerRun; }
    bool mpOnlinePublic = true;
    std::string mpRoomCode;
    bool mpRelayOnly = false;

    // ScrollRate was 4..40. Both menu styles now offer up to 150 (Slon and CTLN7 on Discord).
    static constexpr int kMinGameSpeed = 0, kMaxGameSpeed = 100, kMinScrollRate = 4, kMaxScrollRate = 150;
    // Model ticks per second for GameSpeed (RecalcModelRate 0x45b610).
    // Representative legacy slider positions, one per distinct tick rate.
    static constexpr std::array<int, 7> speedValues{0, 15, 30, 40, 75, 80, 100};
    static int speedStep(int gameSpeed);
    static const std::vector<std::string>& speedLabels();
    static int gameTicksPerSecond(int gameSpeed);
    int ticksPerSecond() const { return gameTicksPerSecond(gameSpeed); }
    // Scroll speed in screen pixels per second: ScrollRate pixels per frame of the original's
    // 60 fps (the frame cap of the community-patched game).
    float scrollPixelsPerSecond() const { return float(scrollRate) * 60.0f; }

    // The downloadable OpenD2K art pack (platform/artpack_download.*): look for an update when
    // the Options page opens (never at startup) - "artPackUpdateCheck"; the manifest URL for
    // testing ("" = the GitHub release, kArtPackManifestUrl) - "artPackManifestUrl".
    // The same switch also covers the app update check (platform/app_update.*: is a newer
    // OpenD2K release out?); "appUpdateUrl" overrides its release info URL for testing ("" =
    // the GitHub API, kAppReleaseInfoUrl).
    bool artPackUpdateCheck = true;
    std::string artPackManifestUrl;
    // The original welcome flag distinguishes fresh installs from upgrades.
    // load() clears it for new players. Legacy profiles count as welcomed.
    bool firstRunArtPackAsked = true;
    // Last release for which Setup guide was completed or skipped. Empty on upgrades from 0.0.6.
    std::string setupGuideVersion;
    int achievementNotices = 0;  // 0 auto (quiet in Original), 1 always, 2 off
    bool showAchievementNotices() const {
        return achievementNotices == 1 || (achievementNotices == 0 && graphics != Graphics::Original);
    }
    std::string appUpdateUrl;

    static std::string path();  // empty if SDL has no pref path
    static Settings load();
    static Settings newPlayer();        // what load() gives without a settings.ini
    // Options -> "Restore default settings" (nithanoz, Discord): a new player's settings for this device, with this
    // player's data folder, disc images, packs, mods, name, network addresses and language.
    Settings restoredDefaults() const;
    // The settings.ini text as load() reads it (the new-player defaults are load()'s; this is a file that exists).
    // newPlayer: the file is a first start's template (the portable settings-default.ini): a missing key takes the
    // new player's default instead of the behaviour an existing settings.ini had before that key.
    static Settings read(std::istream& in, bool newPlayer = false);
    bool save() const;
    void write(std::ostream& out) const;  // the settings.ini text (save(); the safe start mode compares it)
};

}  // namespace d2k::platform
