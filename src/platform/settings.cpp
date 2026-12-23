#include "platform/safe_fs.hpp"
#include "platform/settings.hpp"
#include "game/start_kit.hpp"
#include "formats/content_transfer.hpp"
#include "formats/language.hpp"
#include "formats/ps1_disc.hpp"
#include "formats/ps1_models.hpp"
#include "formats/utf8_bom.hpp"
#include "formats/subtitles.hpp"
#include "platform/user_data.hpp"
#include "platform/platform_info.hpp"

#include "render/art_pack.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace d2k::platform {

namespace {
// A known language code in its canonical form ("ua" -> "uk", "ru-ai" -> "ru"); anything else as written.
std::string canonicalLanguage(const std::string& v) {
    const auto id = formats::lang::fromCode(v);
    return id ? std::string(formats::lang::code(*id)) : v;
}
}  // namespace

std::string Settings::path() {
    const std::string p = prefPath();  // platform/user_data.hpp: the same folder in every build
    return p.empty() ? std::string() : p + "settings.ini";
}

// RecalcModelRate 0x45b610: GameSpeed thresholds 7/23/39/59/78/94 select 8/10/12/15/20/25 ticks
// per second (floats at 0x4c942c..); above 94 the rate is LimitedModelRate, which stays at its
// initial 60 (0x45a7a0) in single player (only network games overwrite it). The tick slots also
// cap the rate at the measured frame rate, i.e. 60 ticks/s needs >= 60 fps.
int Settings::gameTicksPerSecond(int gameSpeed) {
    if (gameSpeed <= 7) return 8;
    if (gameSpeed <= 23) return 10;
    if (gameSpeed <= 39) return 12;
    if (gameSpeed <= 59) return 15;
    if (gameSpeed <= 78) return 20;
    if (gameSpeed <= 94) return 25;
    return 60;
}

int Settings::speedStep(int gameSpeed) {
    const int rate = gameTicksPerSecond(gameSpeed);
    for (int i = 0; i < int(speedValues.size()); ++i)
        if (gameTicksPerSecond(speedValues[i]) == rate) return i;
    return 4;  // normal speed
}

const std::vector<std::string>& Settings::speedLabels() {
    static const auto labels = [] {
        std::vector<std::string> values;
        for (int speed : speedValues)
            values.push_back(std::to_string(gameTicksPerSecond(speed) * 100 / 20) + "%");
        return values;
    }();
    return labels;
}

const std::vector<std::string>& Settings::resolutionChoices() {
    // The community launcher's list (Gruntmods Dune2000Config) plus the original 640x400.
    static const std::vector<std::string> k = {"auto",     "640x400",  "640x480",   "800x600",  "1024x768", "1280x720",
                                               "1280x1024", "1366x768", "1600x900", "1920x1080", "native"};
    return k;
}

const std::vector<std::string>& Settings::uiScaleChoices() {
    static const std::vector<std::string> k = {"auto", "100", "125", "150", "175", "200", "250", "300"};
    return k;
}

std::string Settings::uiScaleLabel(const std::string& v) { return v == "auto" ? std::string("Auto") : v + "%"; }

float Settings::uiScaleFor(const std::string& v, float autoK, int outW) {
    float k = autoK;
    if (v != "auto") {
        try {
            k = std::stof(v) / 100.0f;
        } catch (...) { k = autoK; }
    }
    // The 160-px panel takes at most ~40 % of the window.
    const float maxK = std::floor(float(outW) * 0.4f / 160.0f * 4.0f) / 4.0f;
    return std::clamp(std::min(k, maxK), 1.0f, 4.0f);
}

std::string Settings::resolutionLabel(const std::string& r) {
    if (r == "auto") return "Auto";
    if (r == "native") return "Native";
    return r;
}

void Settings::gameResolution(const std::string& r, int outW, int outH, int& gameW, int& gameH, bool half) {
    outW = std::max(1, outW);
    outH = std::max(1, outH);
    int w = 0, h = 0;
    if (r == "native") {
        w = outW;
        h = outH;
    } else if (const auto x = r.find('x'); r != "auto" && x != std::string::npos) {
        try {
            w = std::stoi(r.substr(0, x));
            h = std::stoi(r.substr(x + 1));
        } catch (...) { w = h = 0; }
    }
    if ((w <= 0 || h <= 0) && half) {
        const float k = splitOriginalFit(outW, outH);
        w = static_cast<int>(std::ceil(float(outW) / k - 0.01f));
        h = static_cast<int>(std::ceil(float(outH) / k - 0.01f));
    }
    if (w <= 0 || h <= 0) {  // auto (or unparsable): the integer scale that fits 640x400
        const int k = std::max(1, std::min(outW / 640, outH / 400));
        w = (outW + k - 1) / k;  // rounded UP: the last partial game pixel overshoots the window (cropped), never a black bar
        h = (outH + k - 1) / k;
    }
    gameW = std::clamp(w, 640, 8192);
    gameH = std::clamp(h, 400, 8192);
}

Settings Settings::load() {
    const std::string file = path();
    if (file.empty()) return Settings{};
    std::ifstream in(file);
    return in ? read(in) : newPlayer();
}

Settings Settings::newPlayer() {
    // Portable build (platform/user_data.hpp): its settings-default.ini starts a new player.
    if (const std::string def = portablePath("settings-default.ini"); !def.empty())
        if (std::ifstream in(def); in) {
            SDL_Log("Portable mode: first start with %s", def.c_str());
            return read(in, true);
        }
    // A new player (no settings.ini yet): the Enhanced preset (owner decision 2026-11-09), with
    // EDR output where the display has it.
    Settings s;
    s.applyPreset(GraphicsPreset::Enhanced);
    s.hdrOutput = true;
    s.firstRunArtPackAsked = false;  // run the setup guide once the game data is there
    s.controlsChosen = false;        // the Controls step follows the chosen preset
    return s;
}

Settings Settings::restoredDefaults() const {
    Settings d = newPlayer();
    // As at the first start on this device (App::App): the lighter profile of a slow one.
    if (deviceProfile == "basic") d.moveToBasicProfile();  // (sets the profile itself: it compares with the preset before)
    else d.deviceProfile = deviceProfile;
    if (deviceProfile == "lite") d.applyLiteProfile();
    d.autoTvActive = autoTvActive;
    // The player's files and what they are made of. (A new setting is reset unless it is added here.)
    d.dataDir = dataDir;
    d.enabledMods = enabledMods;
    d.modOverride = modOverride;
    d.modRevision = modRevision;
    d.ps1Image = ps1Image;
    d.ps1Override = ps1Override;
    d.ps1ModelsReady = ps1ModelsReady;
    d.modelPack = modelPack;
    if (render::ArtPack::isRedesign(artPack)) d.artPack = artPack;
    // The language with its sources.
    d.language = language;
    d.languageText = languageText;
    d.languageVoices = languageVoices;
    d.languageMovies = languageMovies;
    d.languageChosen = languageChosen;
    d.ruRepackDismissed = ruRepackDismissed;
    d.translationDir = translationDir;
    d.aiVoicesDir = aiVoicesDir;
    d.russianText = russianText;
    // Who plays, and the addresses typed in.
    d.playerName = playerName;
    d.mpLastIp = mpLastIp;
    d.mpServers = mpServers;
    d.workshopServer = workshopServer;
    d.workshopServerRun = workshopServerRun;
    d.mpRoomCode = mpRoomCode;
    d.artPackManifestUrl = artPackManifestUrl;
    d.appUpdateUrl = appUpdateUrl;
    // Not a new player: no setup guide, intro or first-time hint again.
    d.firstRunArtPackAsked = true;
    d.setupGuideVersion = setupGuideVersion;
    d.controlsChosen = true;
    d.speedFromFile = true;
    d.introSeen = introSeen;
    d.fieldOrdersHintShown = fieldOrdersHintShown;
    return d;
}

Settings Settings::read(std::istream& in, bool newPlayer) {
    Settings s;
    formats::skipUtf8Bom(in);  // Notepad / PowerShell 5 "UTF-8" (formats/utf8_bom.hpp)
    std::string line;
    bool sawGraphics = false, legacyHq = false, sawDetail = false, sawShroud = false, sawLighting = false, sawQuality = false, sawCycleDefault = false, sawLimits = false, sawAttackMove = false, sawTacticalPause = false, sawAnnouncer = false, sawSmoothCamera = false, sawUpgradeReminder = false, sawSmoothDriving = false, sawPlacement = false, sawPlacementRev = false, sawReimagined = false, sawMovement = false, sawStarportRetry = false, sawBuildTopRow = false, sawWallRepair = false, sawLastHarvesters = false, sawShowLastEnemies = false, sawWormsEatThumpers = false, sawFreeHarvester = false, sawModernAiRev = false, sawWildlife = false, sawWildlifeRev = false, sawInfantryRev = false, sawFpsRev = false, sawMinimapRev = false, sawAutoSave = false, sawSkirmishTimer = false;
    bool sawSidebarLayout = false, sawProducerDock = false, sawProductionMenu = false;
    int legacyWorldScale = 0;  // "stereoWorldScale" (0.0.6-test1), folded into stereoSeparation at the end
    auto toF = [](const std::string& v, float def) {
        try { return std::clamp(std::stof(v), 0.0f, 1.0f); } catch (...) { return def; }
    };
    auto toI = [](const std::string& v, int def) {
        try { return std::stoi(v); } catch (...) { return def; }
    };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos || line[0] == '#') continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        // (Own checks, not in the long chain below: MSVC stops at 128 nested blocks.)
        if (k == "enabledMod") {
            if (formats::isSafeFileName(v) && std::find(s.enabledMods.begin(), s.enabledMods.end(), v) == s.enabledMods.end())
                s.enabledMods.push_back(v);
            continue;
        }
        if (k == "mpLobbyVersus") { s.mpLobbyVersus = v; continue; }
        if (k == "mpLobbyCoop") { s.mpLobbyCoop = v; continue; }
        if (k == "mpLobbyMission") { s.mpLobbyMission = v; continue; }
        if (k == "cursorSize") { s.cursorSize = v == "100" || v == "150" || v == "200" || v == "300" ? v : std::string("auto"); continue; }
        if (k == "shiftAddsGroup") { s.shiftAddsGroup = v != "0"; continue; }
        if (k == "shiftQueue") { s.shiftQueue = v != "0"; continue; }
        if (k == "attackMoveConfirm") { s.attackMoveConfirm = v == "left" ? Settings::AttackMoveConfirm::LeftClick : Settings::AttackMoveConfirm::RightClick; continue; }
        if (k == "targetLines") { s.targetLines = v == "0" || v == "off" ? Settings::TargetLines::Off : v == "always" ? Settings::TargetLines::Always : Settings::TargetLines::Brief; continue; }
        if (k == "doubleClickSelect") { s.doubleClickRadius = doubleClickRadiusFrom(v); continue; }
        if (k == "doubleClickOriginal") { s.doubleClickOriginal = v == "1"; continue; }
        if (k == "repairButtons") { s.repairButtons = v == "1"; continue; }
        if (k == "boxSelectHarvesters") { s.boxSelectHarvesters = v != "0"; continue; }
        if (k == "longPressAttackMove") { s.longPressAttackMove = v != "0"; continue; }
        if (k == "dragScroll") { s.dragScroll = v == "push" ? DragScroll::Push : v == "off" ? DragScroll::Off : DragScroll::Grab; continue; }
        if (parseKeySetting(s.keys, k, v)) continue;  // keys.base / key.<action> (platform/keybindings.hpp)
        if (parsePadSetting(s.pad, k, v)) continue;  // pad.preset / pad.<action> (platform/gamepad_bindings.hpp)
        if (k == "tvMode") { s.tvMode = v == "on" ? Settings::TvMode::On : v == "off" ? Settings::TvMode::Off : Settings::TvMode::Auto; continue; }
        if (false) continue;  // keys.base / key.<action> (platform/keybindings.hpp)
        if (k == "autoSave") { const int m = toI(v, 0); s.autoSave = m == 5 || m == 10 || m == 15 ? m : 0; sawAutoSave = true; continue; }
        bool rest = false;
        if (k == "dataDir") s.dataDir = expandPortablePath(v);
        else if (k == "menuStyle") s.menuStyle = parseMenuStyle(v);
        else if (k == "graphics") { s.graphics = parseGraphics(v); sawGraphics = true; }
        else if (k == "graphicsPreset") s.graphicsPreset = graphicsPresetFrom(v);
        else if (k == "hq") legacyHq = v == "1";  // before the Original/Enhanced switch
        else if (k == "artPack") s.artPack = v.empty() ? "upscaled" : v;
        else if (k == "models3d") s.models3d = models3dFrom(v);
        else if (k == "infantry3d") s.infantry3d = infantry3dFrom(v);
        else if (k == "modelPack") s.modelPack = v;
        else if (k == "artPackUpdateCheck") s.artPackUpdateCheck = v != "0";
        else if (k == "artPackManifestUrl") s.artPackManifestUrl = v;
        else if (k == "firstRunArtPackAsked") s.firstRunArtPackAsked = v != "0";
        else if (k == "setupGuideVersion") s.setupGuideVersion = v.substr(0, 64);
        else if (k == "achievementNotices") s.achievementNotices = v == "1" ? 1 : v == "2" ? 2 : 0;
        else if (k == "appUpdateUrl") s.appUpdateUrl = v;
        else if (k == "terrain3d") s.terrain3d = terrain3dFrom(v);
        else if (k == "terrain2d") s.terrain2d = terrain2dFrom(v);
        else if (k == "classicView") s.classicView = classicViewFrom(v);
        else if (k == "shadows3d") s.shadows3d = v != "0" && v != "off";
        else if (k == "reimagined") { s.reimagined = v == "on" || v == "1"; sawReimagined = true; }
        else if (k == "groundDetail") s.groundDetail = groundDetailFrom(v);
        else if (k == "dustHaze") s.dustHaze = v == "on" || v == "1";
        else if (k == "groundDust") s.groundDust = v == "on" || v == "1";
        else if (k == "tiltWithZoom") s.tiltWithZoom = v == "on" || v == "1";
        else if (k == "zoomLimit") s.zoomLimit = zoomLimitFrom(v);
        else if (k == "aerialHaze") s.aerialHaze = v == "on" || v == "1";
        else if (k == "sandDrift") s.sandDrift = v == "on" || v == "1";
        else if (k == "mapSurroundings") s.mapSurroundings = v == "on" || v == "1";
        else if (k == "mapSurroundingsFull") s.mapSurroundingsFull = v == "on" || v == "1";
        else if (k == "naturalGrade") s.naturalGrade = v == "on" || v == "1";
        else if (k == "epicSandworm") s.epicSandworm = v == "on" || v == "1";
        else if (k == "vehicleWrecks") s.vehicleWrecks = v == "on" || v == "1";
        else if (k == "headlights") s.headlights = headlightsFrom(v);
        else if (k == "photoTerrain") s.photoTerrain = v == "on" || v == "1";
        else if (k == "detail") s.detail = detailFrom(v), sawDetail = true;
        else if (k == "ambientOcclusion") s.ambientOcclusion = v == "on" || v == "1";
        else if (k == "timeOfDay") s.timeOfDay = timeOfDayFrom(v);
        else if (k == "lighting") { s.lighting = lightingFrom(v); sawLighting = true; }
        else if (k == "cycleDefault") sawCycleDefault = true;
        else if (k == "cyclePhase") s.cyclePhase = std::atof(v.c_str());
        else if (k == "lastZoom") s.lastZoom = float(std::atof(v.c_str()));
        else if (k == "hdr") s.hdr = v == "on" || v == "1";
        else if (k == "hdrOutput") s.hdrOutput = v == "on" || v == "1";
        else if (k == "msaa") { const int m = toI(v, 4); s.msaa = m >= 4 ? 4 : m >= 2 ? 2 : 1; sawQuality = true; }
        else if (k == "resolution3d") s.resolution3d = resolution3dFrom(v);
        else if (k == "upscale3d") s.upscale3d = v == "sharp" ? Upscale3D::Sharp : Upscale3D::Smooth;
        else if (k == "aniso") { const int a = toI(v, 1); s.aniso = a >= 16 ? 16 : a >= 4 ? 4 : 1; }
        else if (k == "vsync") s.vsync = vsyncFrom(v);
        else if (k == "gpuDriver") s.gpuDriver = v == "vulkan" || v == "direct3d12" || v == "direct3d11" ? v : std::string("auto");
        else if (k == "fullscreenStyle") s.fullscreenStyle = v == "desktop" || v == "window" ? v : std::string("auto");
        else if (k == "resizeFlush") s.resizeFlush = v == "blank" || v == "idle" || v == "skip" || v == "wait" || v == "rebuild" || v == "hide" ? v : std::string("auto");
        else if (k == "presentMode") s.presentMode = v == "vsync" || v == "immediate" ? v : std::string("auto");
        else if (k == "fullscreenGap") s.fullscreenGap = v == "-1" || v == "0" || v == "1" || v == "2" ? v : std::string("auto");
        else if (k == "vkExclusiveFullscreen") s.vkExclusiveFullscreen = v == "disallow" || v == "allow" || v == "default" ? v : std::string("auto");
        else if (k == "vkMinImages") s.vkMinImages = v == "2" || v == "3" ? v : std::string("auto");
        else if (k == "fullscreenTopmost") s.fullscreenTopmost = v == "on" || v == "off" ? v : std::string("auto");
        else if (k == "uploadBands") s.uploadBands = v == "on" || v == "off" ? v : std::string("auto");
        else if (k == "msaaAmdD3d12") s.msaaAmdD3d12 = v == "on" || v == "off" ? v : std::string("auto");
        else if (k == "gpuSync3d") s.gpuSync3d = v == "off" || v == "fence" ? v : std::string("auto");
        else if (k == "groundCache") s.groundCache = v == "off" || v == "on" ? v : std::string("auto");
        else if (k == "cursorStyle") s.cursorStyle = v == "system" || v == "game" ? v : std::string("auto");
        else if (k == "fpsLimit") { const int f = toI(v, -1); s.fpsLimit = f < 0 ? -1 : f >= 240 ? 240 : f >= 144 ? 144 : f >= 120 ? 120 : f >= 60 ? 60 : f >= 30 ? 30 : 0; }
        else if (k == "fpsLimitRev") sawFpsRev = true;
        else if (k == "minimapRev") sawMinimapRev = true;
        else if (k == "brightness") s.brightness = std::clamp(toI(v, 0), kMinDisplayAdjust, kMaxDisplayAdjust);
        else if (k == "contrast") s.contrast = std::clamp(toI(v, 0), kMinDisplayAdjust, kMaxDisplayAdjust);
        else if (k == "gamma") s.gamma = std::clamp(toI(v, 100), kMinGamma, kMaxGamma);
        else if (k == "saturation") s.saturation = std::clamp(toI(v, 0), kMinDisplayAdjust, kMaxDisplayAdjust);
        else if (k == "effects") s.effects = v == "classic" ? Effects::Classic : Effects::Modern;
        else if (k == "effectsIntensity") s.effectsIntensity = effectsIntensityFrom(v);
        else if (k == "vehicleAnimation") s.vehicleAnimation = v == "original" ? VehicleAnimation::Original : VehicleAnimation::Modern;
        else if (k == "shroudLook") s.shroudLook = v == "sandstorm" ? ShroudLook::Sandstorm : ShroudLook::Black;
        else if (k == "stormLightning") s.stormLightning = v == "on" || v == "1";
        else if (k == "unitSilhouettes") s.unitSilhouettes = v == "on" || v == "1";
        else if (k == "decorProps") s.decorProps = v == "on" || v == "1";
        else if (k == "boldSelection") s.boldSelection = v == "on" || v == "1";
        else if (k == "infantryHalo") s.infantryHalo = v == "on" || v == "1";
        else if (k == "wormHealthBar") s.wormHealthBar = v == "on" || v == "1";
        else if (k == "unitNames") s.unitNames = v == "on" || v == "1";
        else if (k == "modelVersion") s.modelVersion = modelVersionFrom(v);
        else if (k == "lowPolySoldiers") { if (v == "on" || v == "1") s.modelVersion = ModelVersion::Previous; }  // (0.0.7 dev builds)
        else if (k == "softMapEdge") s.softMapEdge = v == "on" || v == "1";
        else if (k == "shroud") { s.shroud = v == "classic" ? Shroud::Classic : Shroud::Soft; sawShroud = true; }
        else if (k == "productionMenu") { s.setProductionMenu(v); sawProductionMenu = true; }
        else if (k == "compactSidebar") { s.setSidebarLayout(v == "1" ? "compact" : "full"); sawSidebarLayout = true; }  // legacy preference
        else if (k == "sidebarLayout") { s.setSidebarLayout(v); sawSidebarLayout = true; }
        else if (k == "producerShortcuts") { s.setProducerDock(v); sawProducerDock = true; }
        else if (k == "fieldOrdersHintShown") s.fieldOrdersHintShown = v == "1";
        else if (k == "iconStyle") s.setIconStyle(v);
        else if (k == "minimapLook") s.detailedMinimap = v != "original";
        else if (k == "compactTransparency") s.compactTransparency = panelTransparencyFrom(v);
        else if (k == "panelTransparency") s.panelTransparency = panelTransparencyFrom(v);
        else if (k == "healthBars") s.healthBars = v == "hover" ? HealthBars::Hover : v == "always" ? HealthBars::Always : v == "damaged-all" ? HealthBars::DamagedAll : v == "damaged" ? HealthBars::Damaged : HealthBars::Selected;
        else if (k == "groupNumbers") s.groupNumbers = groupNumbersFrom(v);
        else if (k == "infantryScale") s.infantryScale = infantryScaleFrom(v);
        else if (k == "infantryRev") sawInfantryRev = true;
        else if (k == "fullscreen") s.fullscreen = v == "1";
        else if (k == "fullscreenScale") s.fullscreenScale = fullscreenScaleFrom(toI(v, 100));
        else if (k == "stereo3d" || k == "stereo") s.stereo = stereoFrom(v);  // ("stereo": the PR's preview builds)
        else if (k == "stereoSeparation") s.stereoSeparation = std::clamp(toI(v, 50), kMinStereoSeparation, kMaxStereoSeparation);
        else if (k == "stereoWorldScale") legacyWorldScale = toI(v, 100);  // (0.0.6-test1; folded in below)
        else if (k == "stereoConvergence") s.stereoConvergence = std::clamp(toI(v, 100), kMinStereoConvergence, kMaxStereoConvergence);
        else if (k == "stereoSwap") s.stereoSwap = v == "on" || v == "1";
        else if (k == "musicVolume") s.musicVolume = toF(v, s.musicVolume);
        else rest = true;
        if (rest) {  // (the chain in two: MSVC C1061 "blocks nested too deeply" past ~128 else-ifs)
            if (k == "musicShuffle") s.musicShuffle = v != "0";
            else if (k == "soundVolume") s.soundVolume = toF(v, s.soundVolume);
            else if (k == "gameSpeed") { s.gameSpeed = std::clamp(toI(v, 75), kMinGameSpeed, kMaxGameSpeed); s.speedFromFile = true; }
            else if (k == "scrollRate") s.scrollRate = std::clamp(toI(v, 20), kMinScrollRate, kMaxScrollRate);
            else if (k == "controlsChosen") s.controlsChosen = v != "0";
            else if (k == "controls") s.controls = v == "modern" ? Controls::Modern : Controls::Original;
            else if (k == "smoothMotion") s.smoothMotion = v != "0";
            else if (k == "perfOverlay") s.perfOverlay = v == "1";
            else if (k == "deviceProfile") s.deviceProfile = v;
            else if (k == "renderResolution") s.renderResolution = renderResolutionFrom(v);
            else if (k == "productionQueue") s.productionQueue = v == "original" ? ProductionQueue::Original : ProductionQueue::Extended;
            else if (k == "unitReadySpeech") s.unitReadySpeech = v == "order" ? UnitReadySpeech::OrderComplete : UnitReadySpeech::EveryUnit;
            else if (k == "cheats") s.cheats = v != "0";
            else if (k == "rallyPoints") s.rallyPoints = v != "0";
            else if (k == "editorAiAssistant") s.editorAiAssistant = v == "1";
            else if (k == "infantryTurns") s.infantryTurns = v == "moving";
            else if (k == "factoryQueues") s.factoryQueues = v == "1" || v == "on";
            else if (k == "veterancy") s.veterancy = v == "1" || v == "on";
            else if (k == "unitMovement") { s.modernMovement = v == "modern"; sawMovement = true; }
            else if (k == "starportRetry") { s.starportRetry = v != "0"; sawStarportRetry = true; }
            else if (k == "buildTopRow") { s.buildTopRow = v != "0"; sawBuildTopRow = true; }
            else if (k == "wallRepair") { s.wallRepair = v != "0"; sawWallRepair = true; }
            else if (k == "ignoreLastHarvesters") { s.ignoreLastHarvesters = v != "0"; sawLastHarvesters = true; }
            else if (k == "showLastEnemies") { s.showLastEnemies = v != "0"; sawShowLastEnemies = true; }
            else if (k == "showPartnerAwareness") s.showPartnerAwareness = v != "0";
            else if (k == "mouseConfine") s.mouseConfine = v == "1" || v == "on";
            else if (k == "wormsEatThumpers") { s.wormsEatThumpers = v != "0"; sawWormsEatThumpers = true; }
            else if (k == "freeHarvester") { s.freeHarvester = v != "0"; sawFreeHarvester = true; }
            else if (k == "noBuildingDecay") s.noBuildingDecay = v == "1";
            else if (k == "fireOnTheMove") s.fireOnTheMove = v == "1";
            else if (k == "buildSpeed") { const int n = toI(v, 100); s.buildSpeed = n == 150 || n == 200 || n == 300 ? n : 100; }
            else if (k == "noMpOnlyUnits") s.noMpOnlyUnits = v == "1";
            else if (k == "idleHarvesters") s.idleHarvesters = v == "1";
            else if (k == "sharedStarts") s.sharedStarts = v == "1";
            else if (k == "pushInfantry") s.pushInfantry = v == "1";
            else if (k == "repairAirlift") s.repairAirlift = v == "1";
            else if (k == "smarterHarvesters") s.smarterHarvesters = v == "1";
            else if (k == "imperialGuard") s.imperialGuard = v == "1";
            else if (k == "skirmishTimer") { s.skirmishTimer = v != "0"; sawSkirmishTimer = true; }
            else if (k == "onSite") s.onSite = v == "1";
            else if (k == "fogOfWar") s.fogOfWar = v == "1";
            else if (k == "coopEnemyStrength") s.coopEnemyStrength = std::clamp(std::atoi(v.c_str()), 0, 2);
            else if (k == "modernAi") s.modernAi = v != "0";
            else if (k == "aiScaleToPlayer") s.aiScaleToPlayer = v == "1";
            else if (k == "modernAiRev") sawModernAiRev = true;
            else if (k == "starportOrderLimit") { const int n = toI(v, 6); s.starportOrderLimit = n == 10 || n == 15 || n == 20 || n == 0 || n == 255 ? n : 6; }
            else if (k == "cdRules") s.cdRules = v == "1.00" ? Settings::CdRules::Installed : v == "1.06" ? Settings::CdRules::V106 : Settings::CdRules::Auto;
            else if (k == "scrollDevice") s.scrollDevice = scrollDeviceFrom(v);
            else if (k == "rightDragKeepsSelection") s.rightDragKeepsSelection = v != "0";
            else if (k == "attackMove") { s.attackMove = v != "0"; sawAttackMove = true; }
            else if (k == "announcer") { s.modernAnnouncer = v == "modern"; sawAnnouncer = true; }
            else if (k == "tacticalPause") { s.tacticalPause = v != "0"; sawTacticalPause = true; }
            else if (k == "minimapWithoutRadar") { s.minimapNav = Settings::minimapNavFrom(v); }
            else if (k == "wildlife") { s.wildlife = v == "on" || v == "1"; sawWildlife = true; }
            else if (k == "wildlifeRev") sawWildlifeRev = true;
            else if (k == "smoothCamera") { s.smoothCamera = v != "0"; sawSmoothCamera = true; }
            else if (k == "upgradeReminder") { s.upgradeReminder = v != "0"; sawUpgradeReminder = true; }
            else if (k == "smoothDriving") { s.smoothDriving = v != "0"; sawSmoothDriving = true; }
            else if (k == "buildingPlacement") { s.buildingPlacement = buildingPlacementFrom(v); sawPlacement = true; }
            else if (k == "buildingPlacementRev") sawPlacementRev = toI(v, 0) >= 3;
            else if (k == "orderLimit") { s.unlimitedOrders = v == "unlimited"; sawLimits = true; }
            else if (k == "unitLimit") s.unlimitedUnits = v == "unlimited";
            else if (k == "cutscenes") s.cutscenes = v != "0";
            else if (k == "subtitleLanguage") s.subtitleLanguage = formats::subtitles::supportedLanguage(v) ? v : "";
            else if (k == "introOnStartup") s.introOnStartup = v != "0";
            else if (k == "introSeen") s.introSeen = v != "0";
            else if (k == "ps1Image") s.ps1Image = expandPortablePath(v);
            // Language codes in their canonical form: "ua" -> "uk", "ru-ai" (Русский (AI) before 0.0.6) -> "ru".
            else if (k == "language") {
                s.language = v.empty() ? "en" : canonicalLanguage(v);
                if (s.language != "en") s.languageChosen = true;  // a saved pick from before "languageChosen"
            }
            else if (k == "languageChosen") s.languageChosen = s.languageChosen || v != "0";
            else if (k == "ruRepackDismissed") s.ruRepackDismissed = v;
            else if (k == "languageText") s.languageText = canonicalLanguage(v);
            else if (k == "languageVoices") s.languageVoices = canonicalLanguage(v);
            else if (k == "languageMovies") s.languageMovies = canonicalLanguage(v);
            else if (k == "translationDir") s.translationDir = expandPortablePath(v);
            else if (k == "aiVoicesDir") s.aiVoicesDir = expandPortablePath(v);
            else if (k == "russianText") s.russianText = formats::lang::ruTextFromCode(v) ? v : std::string("fixes");
            else if (k == "russianTextFixes") { if (v == "0" && s.russianText == "fixes") s.russianText = "fargus"; }  // (before 0.0.4)
            else if (k == "resolution") s.resolution = v.empty() ? "auto" : v;
            else if (k == "uiScale") s.uiScale = v.empty() ? "auto" : v;
            else if (k == "touchLayout") s.touchLayout = touchLayoutFrom(v);
            else if (k == "phoneUiSize") s.phoneUiSize = phoneUiSizeFrom(v);
            else if (k == "quickBuildPins") s.quickBuildPins = v;
            else if (k == "quickBuildCounts") s.quickBuildCounts = v;
            else if (k == "skirmishMap") s.skirmishMap = v;
            else if (k == "skirmishHouse") s.skirmishHouse = std::clamp(toI(v, 0), 0, 3);  // (3: the Emperor, not original)
            else if (k == "skirmishAi") s.skirmishAi = std::clamp(toI(v, 1), 1, 7);
            else if (k == "skirmishTech") s.skirmishTech = std::clamp(toI(v, 7), 1, 9);
            else if (k == "skirmishCredits") s.skirmishCredits = std::clamp(toI(v, 5000), 0, 100000);
            else if (k == "skirmishDifficulty") s.skirmishDifficulty = std::clamp(toI(v, 1), 0, 2);
            else if (k == "workshopServer") s.workshopServer = v;
            else if (k == "skirmishKit") {
                const int kit = toI(v, 0);
                s.skirmishKit = kit >= 0 && kit < game::kStartKitLevels ? kit : 0;
            }
            else if (k == "skirmishUnits") s.skirmishUnits = std::clamp(toI(v, 10), 0, 10);
            else if (k == "skirmishWorms") s.skirmishWorms = std::clamp(toI(v, 0), 0, 3);
            else if (k == "skirmishColour") s.skirmishColour = std::clamp(toI(v, 0), 0, 7);
            else if (k == "customColour") s.customColour = std::clamp(toI(v, 0), 0, 0xFFFFFF);
            else if (k == "skirmishCrates") s.skirmishCrates = v == "1";
            else if (k == "skirmishTeam") s.skirmishTeam = std::clamp(toI(v, 0), 0, 4);
            else if (k == "skirmishAiSlots") {
                std::size_t i = 0, at = 0;
                while (i < s.skirmishAiSlots.size() && at <= v.size()) {
                    const std::size_t end = std::min(v.find(';', at), v.size());
                    int h = -1, c = -1, t = 0, d = -1, credits = -1;
                    if (std::sscanf(v.substr(at, end - at).c_str(), "%d,%d,%d,%d,%d", &h, &c, &t, &d, &credits) >= 4)
                        s.skirmishAiSlots[i] = {std::clamp(h, -1, 3), std::clamp(c, -1, 7), std::clamp(t, 0, 4),
                                                std::clamp(d, -1, 2), std::clamp(credits, -1, 100000)};
                    ++i;
                    at = end + 1;
                }
            }
            else if (k == "splitScreen") s.splitScreen = v == "1";
            else if (k == "splitLayout") s.splitLayout = splitLayoutFrom(v);
            else if (k == "splitRole") s.splitRole = splitRoleFrom(v);
            else if (k == "splitHouse") s.splitHouse = std::clamp(toI(v, 1), 0, 3);
            else if (k == "splitColour") s.splitColour = std::clamp(toI(v, 1), 0, 7);
            else if (k == "splitOpponents") s.splitOpponents = std::clamp(toI(v, 1), 0, 7);
            else if (k == "playerName") s.playerName = v;
            else if (k == "mpLastIp") s.mpLastIp = v;
            else if (k == "mpPort") s.mpPort = std::clamp(toI(v, 47100), 1024, 65535);
            else if (k == "mpMode") s.mpMode = std::clamp(toI(v, 0), 0, 2);
            else if (k == "mpRegion") s.mpRegion = v;
            else if (k == "mpRelayOnly") s.mpRelayOnly = v == "1";
            else if (k == "mpOnlinePublic") s.mpOnlinePublic = v != "0";
            else if (k == "mpRoomCode") s.mpRoomCode = v;
        }
    }
    if (!sawGraphics && legacyHq) s.graphics = Graphics::Enhanced;
    if (!sawShroud) s.shroud = s.effects == Effects::Modern ? Shroud::Soft : Shroud::Classic;
    // Field orders, Quick orders below the radar and the production menu are a NEW player's defaults (owner and
    // Astra, 0.0.7). An existing settings.ini that never stored one of these keys keeps what it had before: the Full
    // sidebar, no Quick orders, the Auto production menu (a first start's template takes the new defaults).
    if (!newPlayer) {
        if (!sawSidebarLayout) s.sidebarLayout = SidebarLayout::Full;
        if (!sawProducerDock) s.producerDock = ProducerDock::Off;
        if (!sawProductionMenu) s.productionMenu = ProductionPopup::Auto;
    }
    // The terrain of the Enhanced / 3D presets became "Designed (faithful)" (owner decision
    // 2026-11-11). A file that names one of those presets and holds exactly its values from
    // before - the terrain "designed" - follows the preset to its new terrain; a file on Custom
    // (or with any other difference) keeps what it says, "designed" included.
    // The Enhanced / 3D presets light the battlefield with the Modern lighting (2026-11-13): a file
    // from before (no "lighting" key) that names one of them follows it.
    if (!sawLighting && (s.graphicsPreset == GraphicsPreset::Enhanced || s.graphicsPreset == GraphicsPreset::ThreeD))
        s.lighting = Lighting::Modern;
    // The Enhanced / 3D presets use the day / night cycle (owner 2026-11-13): a file from before (no
    // "cycleDefault" key) that names one of them and still has the old preset's Day follows it.
    if (!sawCycleDefault && s.timeOfDay == TimeOfDay::Day &&
        (s.graphicsPreset == GraphicsPreset::Enhanced || s.graphicsPreset == GraphicsPreset::ThreeD))
        s.timeOfDay = TimeOfDay::Cycle;
    // The Enhanced / 3D presets lift the order and unit limits (owner 2026-11-14); Original keeps the 1998 ones.
    // A file from before the limit options that names one of those presets follows them.
    if (!sawLimits && (s.graphicsPreset == GraphicsPreset::Enhanced || s.graphicsPreset == GraphicsPreset::ThreeD))
        s.unlimitedOrders = s.unlimitedUnits = true;
    // Attack-move (2026-11-15): on in the Enhanced / 3D presets, off in Original; a file from before
    // it follows its preset.
    if (!sawAttackMove && (s.graphicsPreset == GraphicsPreset::Enhanced || s.graphicsPreset == GraphicsPreset::ThreeD))
        s.attackMove = true;
    // Announcer: Modern in the Enhanced / 3D presets; a file from before it follows its preset.
    if (!sawAnnouncer && (s.graphicsPreset == GraphicsPreset::Enhanced || s.graphicsPreset == GraphicsPreset::ThreeD))
        s.modernAnnouncer = true;
    // Tactical pause (0.0.4): the same - a file from before it follows its preset.
    if (!sawTacticalPause && (s.graphicsPreset == GraphicsPreset::Enhanced || s.graphicsPreset == GraphicsPreset::ThreeD))
        s.tacticalPause = true;
    // Wildlife (0.0.4): on for every setup but Original graphics. A file from before it (no "wildlife" key) follows
    // its stored graphics MODE - Enhanced or 3D, whatever the preset (Custom included), on; Original, off. The first
    // version followed the preset's name instead, left a Custom player without animals and saved "wildlife=off": a
    // file whose key was written before the "wildlifeRev" marker is migrated the same way once (a choice saved
    // with the marker stays).
    // Minimap without radar (0.0.5): the default became Auto; before the "minimapRev" marker the file always wrote
    // "original" (even untouched), so a saved "original" moves to Auto once (a choice saved with the marker stays).
    if (!sawMinimapRev && s.minimapNav == MinimapNav::Original) s.minimapNav = MinimapNav::Auto;
    if (!sawFpsRev && s.fpsLimit == 0) s.fpsLimit = -1;  // "none" written before the Display refresh default: migrated once
    if (!sawWildlife || !sawWildlifeRev) s.wildlife = s.graphics != Graphics::Original;
    // Infantry size (0.0.4): the default became 1.25x (owner 2026-11-25); a file written before the "infantryRev"
    // marker held the first default 100 and moves to 125 once (a size chosen after that stays).
    if (!sawInfantryRev) s.infantryScale = 125;
    // Smooth camera (2026-11-15): on in the Enhanced / 3D presets; a file from before follows its preset.
    if (!sawSmoothCamera && (s.graphicsPreset == GraphicsPreset::Enhanced || s.graphicsPreset == GraphicsPreset::ThreeD))
        s.smoothCamera = true;
    // Upgrade reminder: on in the Enhanced / 3D presets; a file from before follows its preset.
    if (!sawAutoSave && s.graphics != Graphics::Original) s.autoSave = 10;  // (new setting: 10 min unless Original)
    if (!sawSkirmishTimer) s.skirmishTimer = s.graphics == Graphics::Original;  // (new setting: hidden unless Original)
    if (!sawUpgradeReminder && (s.graphicsPreset == GraphicsPreset::Enhanced || s.graphicsPreset == GraphicsPreset::ThreeD))
        s.upgradeReminder = true;
    // Smooth driving (2026-11-15): the same.
    if (!sawSmoothDriving && (s.graphicsPreset == GraphicsPreset::Enhanced || s.graphicsPreset == GraphicsPreset::ThreeD))
        s.smoothDriving = true;
    // Unit movement: Modern and (3D) the Reimagined look became the Enhanced / 3D presets' defaults
    // (owner 2026-11-16); a file from before those keys follows its preset.
    if (!sawMovement && (s.graphicsPreset == GraphicsPreset::Enhanced || s.graphicsPreset == GraphicsPreset::ThreeD))
        s.modernMovement = true;
    // "Starport: retry blocked deliveries" / "Build on the top row of the map": on in the Enhanced / 3D presets.
    if (s.graphicsPreset == GraphicsPreset::Enhanced || isThreeDPreset(s.graphicsPreset)) {
        if (!sawStarportRetry) s.starportRetry = true;
        if (!sawBuildTopRow) s.buildTopRow = true;
        if (!sawWallRepair) s.wallRepair = true;  // ("Wall repair", 2026-12-08)
        if (!sawLastHarvesters) s.ignoreLastHarvesters = true;  // ("Last enemy units", 2026-12-09)
        // ("Show last enemies", 2026-12-09): off by default since 2026-12-11 (owner: optional, it can give a mission away)
        if (!sawWormsEatThumpers) s.wormsEatThumpers = true;  // ("Worms eat thumpers", 2026-12-09)
        if (!sawFreeHarvester) s.freeHarvester = true;  // ("Free harvester when none left", 2026-12-10)
        // "AI: Modern" became these presets' default 2026-12-09; the key was always written ("modernAi=0" untouched),
        // so a file from before the "modernAiRev" marker moves to Modern once (a choice saved with the marker stays).
        if (!sawModernAiRev) s.modernAi = true;
    }
    if (!sawReimagined && s.graphicsPreset == GraphicsPreset::ThreeD && s.deviceProfile != "lite") s.reimagined = true;
    // Building placement: Drop-in was the Enhanced / 3D presets' default 2026-11-15, Assemble since 2026-11-16
    // (owner: Drop-in "doesn't look good"). A file from before follows its preset: no key, or the old preset
    // default "dropin" written before the "buildingPlacementRev=2" marker, moves to Assemble (a Drop-in chosen
    // after that stays).
    // Rev 3 (owner 2026-11-16: "Assemble should be default"): also on the Custom preset - every setup but
    // Original moves from Drop-in (or no key) to Assemble once.
    if (s.graphicsPreset != GraphicsPreset::Original &&
        (!sawPlacement || (!sawPlacementRev && s.buildingPlacement == BuildingPlacement::DropIn)))
        s.buildingPlacement = BuildingPlacement::Assemble;
    // The Quality settings came 2026-11-13: a file from before that names the Enhanced / 3D preset
    // gets High (HDR rendering, 4x MSAA, 16x anisotropy) and the EDR output, like a new player.
    if (!sawQuality && (s.graphicsPreset == GraphicsPreset::Enhanced || s.graphicsPreset == GraphicsPreset::ThreeD)) {
        s.applyQuality(Quality::High);
        s.hdrOutput = true;
    }
    // The levels reach further since 0.0.8 ("detail"): a file from before keeps the level its values say.
    if (!sawDetail) s.detail = !s.hdr && s.msaa <= 1 && s.aniso <= 1 ? Detail::Low : s.hdr && s.msaa == 2 && s.aniso == 4 ? Detail::Medium : Detail::High;
    if (s.graphicsPreset == GraphicsPreset::Enhanced || s.graphicsPreset == GraphicsPreset::ThreeD) {
        Settings now = s;
        if (now.terrain2d == Terrain2D::Designed) now.terrain2d = Terrain2D::Faithful;
        if (s.graphicsPreset == GraphicsPreset::ThreeD && now.terrain3d == Terrain3D::Designed) now.terrain3d = Terrain3D::Faithful;
        if (!s.matchesPreset(s.graphicsPreset) && now.matchesPreset(s.graphicsPreset)) {
            s.terrain2d = now.terrain2d;
            s.terrain3d = now.terrain3d;
        }
    }
    // 0.0.6-test1's World scale divided the eyes' distance: folded into Eye separation (newSeparation = separation * 100 /
    // worldScale, rodion-dolin GitHub #75); the key is not written any more.
    if (legacyWorldScale > 0) s.stereoSeparation = stereoSeparationFromWorldScale(s.stereoSeparation, legacyWorldScale);
    // "lite" devices: the Enhanced / 3D presets draw the upscaled 2D terrain since 2026-12-09 (presetTerrain2d); a
    // file saved before with the preset's baked terrain moves with the preset (a Custom choice stays).
    // (the Sandstorm shroud likewise since 2026-12-22, presetShroudLook)
    if (s.deviceProfile == "lite" && (s.graphicsPreset == GraphicsPreset::Enhanced || isThreeDPreset(s.graphicsPreset))) {
        if (s.terrain2dBaked()) s.terrain2d = s.presetTerrain2d();
        s.shroudLook = s.presetShroudLook();
    }
    return s;
}

namespace {
// The art of the Enhanced / 3D presets: a redesign pack the player chose stays, anything else
// (the built-in upscale, an AI-upscale pack) becomes the original sprites.
bool presetArt(const std::string& artPack) { return artPack == "original" || render::ArtPack::isRedesign(artPack); }
// The redesign pack the Enhanced / 3D presets use when one is installed: the 3D pack (opend2k-redesign:
// models + DATA) if it is a redesign, else the first redesign pack; "" = none (original sprites).
std::string installedRedesign() {
    if (const std::string p = render::ArtPack::threeDPack("opend2k-redesign"); !p.empty() && render::ArtPack::isRedesign(p)) return p;
    for (const std::string& p : render::ArtPack::available())
        if (render::ArtPack::isRedesign(p)) return p;
    return {};
}
}  // namespace

bool Settings::modelPackInstalled() { return !render::ArtPack::threeDPack().empty(); }

namespace {
bool hasPs1Models(const std::string& image) {
    if (image.empty()) return false;
    formats::ps1::Disc disc;
    std::vector<formats::Model3D> models;
    std::string err;
    return disc.open(image) && formats::ps1::loadModels(disc, models, err);
}
}  // namespace

void Settings::setPs1ModelsReady(bool ready) {
    ps1ModelsReady = ready;
    // A named preset saved by 0.0.7 also follows the new default. Never change Custom.
    if (graphicsPreset == GraphicsPreset::ThreeDClassic) models3d = classicModels();
}

void Settings::refreshPs1Models() { setPs1ModelsReady(hasPs1Models(ps1ModelImage())); }

bool Settings::setPs1Image(const std::string& image, bool requireModels) {
    const bool ready = hasPs1Models(image);
    if (requireModels && !ready) return false;  // leave a working disc selected on a bad pick
    ps1Image = image;
    if (ps1Override.empty()) setPs1ModelsReady(ready);
    return true;
}

bool Settings::matchesPreset(GraphicsPreset p) const {
    if (p == GraphicsPreset::Original) return graphics == Graphics::Original;
    if (p != GraphicsPreset::Enhanced && !isThreeDPreset(p)) return false;
    const bool common = presetArt(artPack) && effects == Effects::Modern && shroud == Shroud::Soft &&
                        shroudLook == presetShroudLook() &&
                        healthBars == HealthBars::Selected && panelTransparency == PanelTransparency::Off &&
                        classicView == ClassicView::Hold && timeOfDay == TimeOfDay::Cycle && lighting == Lighting::Modern &&
                        vehicleAnimation == VehicleAnimation::Modern;
    if (p == GraphicsPreset::Enhanced) return common && graphics == Graphics::Enhanced && terrain2d == presetTerrain2d();
    const bool common3d = common && graphics == Graphics::ThreeD && shadows3d;
    // 3D (Reimagined): Faithful terrain + the Reimagined look (the "lite" iPads: without it, as applyPreset).
    if (p == GraphicsPreset::ThreeD) return common3d && models3d == Models3D::New && terrain3d == Terrain3D::Faithful && reimagined == (deviceProfile != "lite");
    // 3D Classic: the original tiles on the heightfield, Reimagined off.
    return common3d && models3d == classicModels() && terrain3d == Terrain3D::Tiles && !reimagined;
}

Settings::GraphicsPreset Settings::activePreset() const {
    if (graphicsPreset == GraphicsPreset::Custom) return GraphicsPreset::Custom;
    if (graphicsPreset != GraphicsPreset::Auto && matchesPreset(graphicsPreset)) return graphicsPreset;
    for (GraphicsPreset p : {GraphicsPreset::Original, GraphicsPreset::Enhanced, GraphicsPreset::ThreeD, GraphicsPreset::ThreeDClassic})
        if (matchesPreset(p)) return p;
    return GraphicsPreset::Custom;
}

void Settings::applyPreset(GraphicsPreset p) {
    if (p == GraphicsPreset::Original) {
        graphics = Graphics::Original;
        unlimitedOrders = unlimitedUnits = false;  // the 1998 limits (64-unit orders, 1000 objects per side)
        attackMove = false;  // the original has no attack-move
        modernAnnouncer = false;  // the 1998 speech queue
        tacticalPause = false;  // nor a tactical pause (Space opened its in-game menu)
        wildlife = false;  // nor animals on the battlefield (render/wildlife.*)
        smoothCamera = false;  // the original scrolling / zoom steps
        upgradeReminder = false;  // the original UPGRADE button does not pulse
        autoSave = 0;  // the original saves only when asked
        smoothDriving = false;  // the original 8-direction steps and turns in place
        buildingPlacement = BuildingPlacement::Rise;
        reimagined = false;
        tiltWithZoom = false;  // (3D only)
        starportRetry = buildTopRow = false;  // the original rules (blocked deliveries give up; row 0 stays empty)
        wallRepair = false;  // the original never repairs walls
        ignoreLastHarvesters = false;  // the original: any ground unit keeps a side in the game
        showLastEnemies = false;  // nor points at the last enemies
        skirmishTimer = true;  // the original shows the countdown in a skirmish too
        wormsEatThumpers = false;  // the original worm only sits at a thumper
        freeHarvester = false;  // the original: only a new refinery's free harvester (and mission scripts)
        noBuildingDecay = false;  // the original decays buildings off concrete to half health (Slon's rule)
        fireOnTheMove = false;  // the original fires only from a tile centre (Slon's rule)
        buildSpeed = 100;  // the original production speed (0.0.7 rules: none of them in any preset)
        noMpOnlyUnits = false;
        idleHarvesters = false;
        sharedStarts = false;
        repairAirlift = false;
        smarterHarvesters = false;
        imperialGuard = false;
        onSite = false;  // the original builds in the sidebar and places the finished building
        pushInfantry = false;  // the original refuses a building over any unit
        fogOfWar = false;  // the original shroud only (game/fog.hpp)
        modernAi = false;  // the original computer player
        starportOrderLimit = 6;  // the original's 6 units per starport order (no preset raises it: balance)
        modernMovement = false;  // the original tile-by-tile movement (a per-game rule, new games)
    } else if (p == GraphicsPreset::Enhanced || isThreeDPreset(p)) {
        graphics = isThreeDPreset(p) ? Graphics::ThreeD : Graphics::Enhanced;
        // A redesign pack the player chose stays; otherwise the installed redesign (the presets' look, as the
        // Graphics / welcome pages describe it), else the original sprites.
        if (artPack == "original" || !presetArt(artPack)) {
            const std::string r = installedRedesign();
            artPack = r.empty() ? "original" : r;
        }
        terrain2d = presetTerrain2d();  // also the 3D mode's fallback without SDL_gpu
        effects = Effects::Modern;
        shroud = Shroud::Soft;
        shroudLook = presetShroudLook();  // the drifting dust haze over the unexplored ground (render/shroud_haze.hpp)
        healthBars = HealthBars::Selected;
        panelTransparency = PanelTransparency::Off;
        classicView = ClassicView::Hold;
        timeOfDay = TimeOfDay::Cycle;  // the day / night cycle (owner 2026-11-13)
        unlimitedOrders = unlimitedUnits = true;  // no 64-unit order cap / 1000-object pool (owner 2026-11-14)
        attackMove = true;  // hold A + click (game/attack_move.cpp)
        modernAnnouncer = true;  // ready lines are never dropped (game/sound_system.hpp)
        tacticalPause = true;  // Space: pause and keep giving orders (platform/session.cpp)
        wildlife = true;  // mice, hawks, bats, scorpions (render only; render/wildlife.*)
        upgradeReminder = true;  // the UPGRADE button pulses softly while an upgrade waits
        autoSave = 10;  // an autosave every 10 minutes (three rotating slots)
        smoothCamera = true;  // camera inertia, eased zoom (platform/camera_smooth.hpp)
        smoothDriving = true;  // vehicles drive round corners (render/smooth_drive.hpp)
        buildingPlacement = BuildingPlacement::Assemble;  // 3D models are built up part by part (render/building_assemble.hpp)
        lighting = Lighting::Modern;
        vehicleAnimation = VehicleAnimation::Modern;
        applyQuality(presetQuality(), false);
        starportRetry = buildTopRow = true;  // not original (PR #44; issue #28)
        wallRepair = true;  // not original (Wolfblade / TAK02, Discord)
        ignoreLastHarvesters = true;  // not original: a hidden last harvester does not hold a mission open (owner)
        skirmishTimer = false;  // it changes nothing in a skirmish (mrcalhoun, CTLN7 and X3M, Discord)
        showLastEnemies = false;  // optional (owner 2026-12-11): the last enemy units pulse on the minimap
        wormsEatThumpers = true;  // not original: a worm that reaches a deployed thumper eats it (X3M, Discord)
        freeHarvester = true;  // not original: a side with a refinery and no harvester gets one (Module and TAK02)
        modernAi = true;  // not original: massed attack waves (game/ai_modern.cpp; owner 2026-12-09)
        modernMovement = true;  // Unit movement: Modern for new games (game/modern_move.cpp; owner 2026-11-16)
        reimagined = false;
        tiltWithZoom = isThreeDPreset(p);  // Emperor-style camera in the 3D presets (owner 2026-12-03)
        // Zoom-out limit (Nixon / Polf-h7t; TAK02: an option): 3D Classic - the original look in 3D - stops at a view a
        // little wider than the 1998 battlefield; Enhanced / 3D keep the free zoom.
        zoomLimit = p == GraphicsPreset::ThreeDClassic ? ZoomLimit::Wider : ZoomLimit::Free;
        if (p == GraphicsPreset::ThreeD) {
            terrain3d = Terrain3D::Faithful;
            shadows3d = true;
            models3d = Models3D::New;
            // The Reimagined look is the 3D preset's look (owner 2026-11-16), except on the A10 / A12-class
            // iPads ("lite" device profile), which keep the plain 3D look for speed.
            reimagined = deviceProfile != "lite";
        } else if (p == GraphicsPreset::ThreeDClassic) {
            // The PC tiles on the heightfield with the player's PS1 models when available.
            terrain3d = Terrain3D::Tiles;
            shadows3d = true;
            models3d = classicModels();
            reimagined = false;
        }
    } else {
        return;
    }
    graphicsPreset = p;
}

Settings::PresetValues Settings::presetValues() const {
    return {graphics, artPack, terrain2d, terrain3d, shadows3d, models3d, effects, shroud, shroudLook, healthBars, panelTransparency, classicView,
            timeOfDay, lighting, vehicleAnimation, reimagined};
}

void Settings::applyQuality(Quality q, bool extras) {
    switch (q) {
    case Quality::Low: hdr = false; msaa = 1; aniso = 1; detail = Detail::Low; break;
    case Quality::Medium: hdr = true; msaa = 2; aniso = 4; detail = Detail::Medium; break;
    case Quality::High: hdr = true; msaa = 4; aniso = 16; detail = Detail::High; break;
    case Quality::Ultra: hdr = true; msaa = 4; aniso = 16; detail = Detail::Ultra; break;
    case Quality::Custom: return;
    }
    if (!extras) return;
    const bool low = q == Quality::Low, medium = q == Quality::Medium;
    ambientOcclusion = !low;
    aerialHaze = dustHaze = sandDrift = !low;
    groundDetail = low ? GroundDetail::Off : medium ? GroundDetail::Sparse : GroundDetail::Dense;
}

Settings::Quality Settings::quality() const {
    for (Quality q : {Quality::Low, Quality::Medium, Quality::High, Quality::Ultra}) {
        Settings t = *this;
        t.applyQuality(q, false);
        if (t.hdr == hdr && t.msaa == msaa && t.aniso == aniso && t.detail == detail) return q;
    }
    return Quality::Custom;
}

Settings::DetailValues Settings::detailValues() const {
    switch (detail) {
    case Detail::Low: return {true, 0.35f, 0.7f, 512, 2048};
    case Detail::Medium: return {true, 0.7f, 0.85f, 1024, 3072};
    case Detail::Ultra: return {false, 2.0f, 1.4f, 0, 6144};
    case Detail::High: break;
    }
    return {false, 1.0f, 1.0f, 0, 4096};
}

std::string Settings::previewCacheDir() {
    const std::string p = prefPath();
    return p.empty() ? std::string() : p + "previews";
}

bool Settings::fullPixelDensity() const {
    if (renderResolution != RenderResolution::Auto) return renderResolution == RenderResolution::Full;
    return !(kDevicePlatform && deviceTier() == DeviceTier::Low);
}

void Settings::applyLiteProfile() {
    if (graphics == Graphics::ThreeD) graphics = Graphics::Enhanced;
    effects = Effects::Classic;
    shroud = Shroud::Classic;
    shroudLook = ShroudLook::Black;  // (the 2D Sandstorm needs the soft shroud anyway)
    if (artPack != "original") artPack = "upscaled";
    if (terrain2dBaked()) terrain2d = Terrain2D::Upscaled;  // the baked chunks need ~200 MB
    panelTransparency = PanelTransparency::Off;
    lighting = Lighting::Classic;  // no bloom (render/lighting.hpp: the lite profile has no lamps either)
    applyQuality(Quality::Low, false);
    hdrOutput = false;
}

bool Settings::moveToBasicProfile() {
    const bool preset = graphicsPreset != GraphicsPreset::Custom && graphicsPreset != GraphicsPreset::Original && activePreset() == graphicsPreset;
    const bool high = quality() == Quality::High;
    deviceProfile = "basic";
    if (!preset) return false;  // the player's own mix stays
    terrain2d = presetTerrain2d();
    shroudLook = presetShroudLook();
    if (high) applyQuality(presetQuality(), false);
    hdrOutput = false;
    return true;
}

bool Settings::save() const {
    const std::string file = path();
    if (file.empty()) return false;
    std::ostringstream text;
    write(text);
    const std::string t = text.str();
    std::string why;
    // Atomic + read back (platform/safe_fs.hpp); a failure goes to the log (and the caller's false).
    if (!safefs::writeFileVerified(safefs::u8(file), std::vector<std::uint8_t>(t.begin(), t.end()), why)) {
        SDL_Log("Could not save to %s: %s", file.c_str(), why.c_str());
        return false;
    }
    return true;
}

void Settings::write(std::ostream& out) const {
    out << "# d2k-mac settings\n";
    for (const auto& folder : enabledMods)
        if (formats::isSafeFileName(folder)) out << "enabledMod=" << folder << "\n";
    out << "dataDir=" << contractPortablePath(dataDir) << "\n"
        << "menuStyle=" << (menuStyle == MenuStyle::Auto ? "auto" : menuStyle == MenuStyle::Original ? "original" : "enhanced") << "\n"
        << "graphics=" << graphicsName(graphics) << "\n"
        << "graphicsPreset=" << graphicsPresetName(activePreset()) << "\n"
        << "artPack=" << artPack << "\n"
        << "models3d=" << models3dName(models3d) << "\n"
        << "infantry3d=" << infantry3dName(infantry3d) << "\n"
        << "modelPack=" << modelPack << "\n"
        << "artPackUpdateCheck=" << (artPackUpdateCheck ? 1 : 0) << "\n"
        << "artPackManifestUrl=" << artPackManifestUrl << "\n"
        << "firstRunArtPackAsked=" << (firstRunArtPackAsked ? 1 : 0) << "\n"
        << "setupGuideVersion=" << setupGuideVersion << "\n"
        << "achievementNotices=" << achievementNotices << "\n"
        << "appUpdateUrl=" << appUpdateUrl << "\n"
        << "terrain3d=" << terrain3dName(terrain3d) << "\n"
        << "terrain2d=" << terrain2dName(terrain2d) << "\n"
        << "classicView=" << classicViewName(classicView) << "\n"
        << "shadows3d=" << (shadows3d ? "on" : "off") << "\n"
        << "reimagined=" << (reimagined ? "on" : "off") << "\n"
        << "groundDetail=" << groundDetailName(groundDetail) << "\n"
        << "dustHaze=" << (dustHaze ? "on" : "off") << "\n"
        << "groundDust=" << (groundDust ? "on" : "off") << "\n"
        << "tiltWithZoom=" << (tiltWithZoom ? "on" : "off") << "\n"
        << "zoomLimit=" << zoomLimitName(zoomLimit) << "\n"
        << "aerialHaze=" << (aerialHaze ? "on" : "off") << "\n"
        << "sandDrift=" << (sandDrift ? "on" : "off") << "\n"
        << "mapSurroundings=" << (mapSurroundings ? "on" : "off") << "\n"
        << "mapSurroundingsFull=" << (mapSurroundingsFull ? "on" : "off") << "\n"
        << "naturalGrade=" << (naturalGrade ? "on" : "off") << "\n"
        << "epicSandworm=" << (epicSandworm ? "on" : "off") << "\n"
        << "vehicleWrecks=" << (vehicleWrecks ? "on" : "off") << "\n"
        << "headlights=" << headlightsName(headlights) << "\n"
        << "photoTerrain=" << (photoTerrain ? "on" : "off") << "\n"
        << "detail=" << detailName(detail) << "\n"
        << "ambientOcclusion=" << (ambientOcclusion ? "on" : "off") << "\n"
        << "timeOfDay=" << timeOfDayName(timeOfDay) << "\n"
        << "cycleDefault=1\n"
        << "cyclePhase=" << cyclePhase << "\n"
        << "lastZoom=" << lastZoom << "\n"
        << "lighting=" << lightingName(lighting) << "\n"
        << "hdr=" << (hdr ? "on" : "off") << "\n"
        << "hdrOutput=" << (hdrOutput ? "on" : "off") << "\n"
        << "msaa=" << msaa << "\n"
        << "aniso=" << aniso << "\n"
        << "resolution3d=" << (resolution3d > 0 ? std::to_string(resolution3d) : std::string("auto")) << "\n"
        << "upscale3d=" << (upscale3d == Upscale3D::Sharp ? "sharp" : "smooth") << "\n"
        << "vsync=" << vsyncName(vsync) << "\n"
        << "gpuDriver=" << gpuDriver << "\n"
        << "fullscreenStyle=" << fullscreenStyle << "\n"
        << "cursorStyle=" << cursorStyle << "\n"
        << "resizeFlush=" << resizeFlush << "\n"
        << "presentMode=" << presentMode << "\n"
        << "fullscreenGap=" << fullscreenGap << "\n"
        << "gpuSync3d=" << gpuSync3d << "\n"
        << "groundCache=" << groundCache << "\n"
        << "vkExclusiveFullscreen=" << vkExclusiveFullscreen << "\n"
        << "vkMinImages=" << vkMinImages << "\n"
        << "fullscreenTopmost=" << fullscreenTopmost << "\n"
        << "msaaAmdD3d12=" << msaaAmdD3d12 << "\n"
        << "uploadBands=" << uploadBands << "\n"
        << "fpsLimit=" << fpsLimit << "\n"
        << "fpsLimitRev=1\n"
        << "minimapRev=1\n"
        << "brightness=" << brightness << "\n"
        << "contrast=" << contrast << "\n"
        << "gamma=" << gamma << "\n"
        << "saturation=" << saturation << "\n"
        << "effects=" << effectsName(effects) << "\n"
        << "effectsIntensity=" << effectsIntensityName(effectsIntensity) << "\n"
        << "vehicleAnimation=" << (vehicleAnimation == VehicleAnimation::Original ? "original" : "modern") << "\n"
        << "shroud=" << shroudName(shroud) << "\n"
        << "shroudLook=" << shroudLookName(shroudLook) << "\n"
        << "stormLightning=" << (stormLightning ? "on" : "off") << "\n"
        << "unitSilhouettes=" << (unitSilhouettes ? "on" : "off") << "\n"
        << "decorProps=" << (decorProps ? "on" : "off") << "\n"
        << "boldSelection=" << (boldSelection ? "on" : "off") << "\n"
        << "infantryHalo=" << (infantryHalo ? "on" : "off") << "\n"
        << "wormHealthBar=" << (wormHealthBar ? "on" : "off") << "\n"
        << "unitNames=" << (unitNames ? "on" : "off") << "\n"
        << "modelVersion=" << modelVersionName(modelVersion) << "\n"
        << "softMapEdge=" << (softMapEdge ? "on" : "off") << "\n"
        << "healthBars=" << healthBarsName(healthBars) << "\n"
        << "groupNumbers=" << groupNumbersName(groupNumbers) << "\n"
        << "infantryScale=" << infantryScale << "\n"
        << "infantryRev=1\n"
        << "productionMenu=" << (productionMenu == ProductionPopup::Auto ? "auto" :
                                 productionMenu == ProductionPopup::On ? "1" : "0") << "\n"
        << "sidebarLayout=" << sidebarLayoutName() << "\n"
        << "producerShortcuts=" << producerDockName() << "\n"
        << "fieldOrdersHintShown=" << (fieldOrdersHintShown ? 1 : 0) << "\n"
        << "iconStyle=" << iconStyleName() << "\n"
        << "minimapLook=" << (detailedMinimap ? "detailed" : "original") << "\n"
        << "compactTransparency=" << panelTransparencyName(compactTransparency) << "\n"
        << "panelTransparency=" << panelTransparencyName(panelTransparency) << "\n"
        << "fullscreen=" << (fullscreen ? 1 : 0) << "\n"
        << "fullscreenScale=" << fullscreenScale << "\n"
        << "stereo3d=" << stereoName(stereo) << "\n"
        << "stereoSeparation=" << stereoSeparation << "\n"
        << "stereoConvergence=" << stereoConvergence << "\n"
        << "stereoSwap=" << (stereoSwap ? "on" : "off") << "\n"
        << "musicVolume=" << musicVolume << "\n"
        << "musicShuffle=" << (musicShuffle ? 1 : 0) << "\n"
        << "soundVolume=" << soundVolume << "\n"
        << "gameSpeed=" << gameSpeed << "\n"
        << "scrollRate=" << scrollRate << "\n"
        << "controls=" << (controls == Controls::Modern ? "modern" : "original") << "\n"
        << "controlsChosen=" << (controlsChosen ? 1 : 0) << "\n"
        << "smoothMotion=" << (smoothMotion ? 1 : 0) << "\n"
        << "perfOverlay=" << (perfOverlay ? 1 : 0) << "\n"
        << "deviceProfile=" << deviceProfile << "\n"
        << "renderResolution=" << renderResolutionName(renderResolution) << "\n"
        << "productionQueue=" << (extendedQueue() ? "extended" : "original") << "\n"
        << "unitReadySpeech=" << (unitReadySpeech == UnitReadySpeech::OrderComplete ? "order" : "every") << "\n"
        << "cheats=" << (cheats ? 1 : 0) << "\n"
        << "rallyPoints=" << (rallyPoints ? 1 : 0) << "\n"
        << "editorAiAssistant=" << (editorAiAssistant ? 1 : 0) << "\n"
        << "infantryTurns=" << (infantryTurns ? "moving" : "original") << "\n"
        << "factoryQueues=" << (factoryQueues ? 1 : 0) << "\n"
        << "veterancy=" << (veterancy ? 1 : 0) << "\n"
        << "unitMovement=" << (modernMovement ? "modern" : "original") << "\n"
        << "starportRetry=" << (starportRetry ? 1 : 0) << "\n"
        << "buildTopRow=" << (buildTopRow ? 1 : 0) << "\n"
        << "wallRepair=" << (wallRepair ? 1 : 0) << "\n"
        << "ignoreLastHarvesters=" << (ignoreLastHarvesters ? 1 : 0) << "\n"
        << "showLastEnemies=" << (showLastEnemies ? 1 : 0) << "\n"
        << "showPartnerAwareness=" << (showPartnerAwareness ? 1 : 0) << "\n"
        << "mouseConfine=" << (mouseConfine ? 1 : 0) << "\n"
        << "wormsEatThumpers=" << (wormsEatThumpers ? 1 : 0) << "\n"
        << "freeHarvester=" << (freeHarvester ? 1 : 0) << "\n"
        << "noBuildingDecay=" << (noBuildingDecay ? 1 : 0) << "\n"
        << "fireOnTheMove=" << (fireOnTheMove ? 1 : 0) << "\n"
        << "buildSpeed=" << buildSpeed << "\n"
        << "noMpOnlyUnits=" << (noMpOnlyUnits ? 1 : 0) << "\n"
        << "idleHarvesters=" << (idleHarvesters ? 1 : 0) << "\n"
        << "sharedStarts=" << (sharedStarts ? 1 : 0) << "\n"
        << "skirmishTimer=" << (skirmishTimer ? 1 : 0) << "\n"
        << "onSite=" << (onSite ? 1 : 0) << "\n"
        << "repairAirlift=" << (repairAirlift ? 1 : 0) << "\n"
        << "smarterHarvesters=" << (smarterHarvesters ? 1 : 0) << "\n"
        << "imperialGuard=" << (imperialGuard ? 1 : 0) << "\n"
        << "pushInfantry=" << (pushInfantry ? 1 : 0) << "\n"
        << "fogOfWar=" << (fogOfWar ? 1 : 0) << "\n"
        << "coopEnemyStrength=" << std::clamp(coopEnemyStrength, 0, 2) << "\n"
        << "modernAi=" << (modernAi ? 1 : 0) << "\n"
        << "modernAiRev=1\n"
        << "aiScaleToPlayer=" << (aiScaleToPlayer ? 1 : 0) << "\n"
        << "starportOrderLimit=" << starportOrderLimit << "\n"
        << "cdRules=" << (cdRules == CdRules::Installed ? "1.00" : cdRules == CdRules::V106 ? "1.06" : "auto") << "\n"
        << "attackMove=" << (attackMove ? 1 : 0) << "\n"
        << "scrollDevice=" << scrollDeviceName(scrollDevice) << "\n"
        << "rightDragKeepsSelection=" << (rightDragKeepsSelection ? 1 : 0) << "\n"
        << "announcer=" << (modernAnnouncer ? "modern" : "original") << "\n"
        << "tacticalPause=" << (tacticalPause ? 1 : 0) << "\n"
        << "minimapWithoutRadar=" << minimapNavName(minimapNav) << "\n"
        << "wildlife=" << (wildlife ? "on" : "off") << "\n"
        << "wildlifeRev=2\n"
        << "smoothCamera=" << (smoothCamera ? 1 : 0) << "\n"
        << "upgradeReminder=" << (upgradeReminder ? 1 : 0) << "\n"
        << "cursorSize=" << cursorSize << "\n"
        << "shiftAddsGroup=" << (shiftAddsGroup ? 1 : 0) << "\n"
        << "shiftQueue=" << (shiftQueue ? 1 : 0) << "\n"
        << "attackMoveConfirm=" << (attackMoveConfirm == AttackMoveConfirm::LeftClick ? "left" : "right") << "\n"
        << "targetLines=" << (targetLines == TargetLines::Off ? "off" : targetLines == TargetLines::Always ? "always" : "brief") << "\n"
        << "doubleClickSelect=" << (doubleClickRadius > 0 ? std::to_string(doubleClickRadius) : std::string("screen")) << "\n"
        << "doubleClickOriginal=" << (doubleClickOriginal ? 1 : 0) << "\n"
        << "repairButtons=" << (repairButtons ? 1 : 0) << "\n"
        << "boxSelectHarvesters=" << (boxSelectHarvesters ? 1 : 0) << "\n"
        << "longPressAttackMove=" << (longPressAttackMove ? 1 : 0) << "\n"
        << "dragScroll=" << (dragScroll == DragScroll::Push ? "push" : dragScroll == DragScroll::Off ? "off" : "grab") << "\n"
        << "autoSave=" << autoSave << "\n"
        << "smoothDriving=" << (smoothDriving ? 1 : 0) << "\n"
        << "buildingPlacement=" << buildingPlacementName(buildingPlacement) << "\n"
        << "buildingPlacementRev=3\n"
        << "orderLimit=" << (unlimitedOrders ? "unlimited" : "original") << "\n"
        << "unitLimit=" << (unlimitedUnits ? "unlimited" : "original") << "\n"
        << "cutscenes=" << (cutscenes ? 1 : 0) << "\n"
        << "subtitleLanguage=" << subtitleLanguage << "\n"
        << "introOnStartup=" << (introOnStartup ? 1 : 0) << "\n"
        << "introSeen=" << (introSeen ? 1 : 0) << "\n"
        << "ps1Image=" << contractPortablePath(ps1Image) << "\n"
        << "language=" << language << "\n"
        << "languageText=" << languageText << "\n"
        << "languageVoices=" << languageVoices << "\n"
        << "languageMovies=" << languageMovies << "\n"
        << "languageChosen=" << (languageChosen ? 1 : 0) << "\n"
        << "ruRepackDismissed=" << ruRepackDismissed << "\n"
        << "translationDir=" << contractPortablePath(translationDir) << "\n"
        << "aiVoicesDir=" << contractPortablePath(aiVoicesDir) << "\n"
        << "russianText=" << russianText << "\n"
        << "resolution=" << resolution << "\n"
        << "uiScale=" << uiScale << "\n"
        << "touchLayout=" << touchLayoutName(touchLayout) << "\n"
        << "phoneUiSize=" << phoneUiSizeName(phoneUiSize) << "\n"
        << "quickBuildPins=" << quickBuildPins << "\n"
        << "quickBuildCounts=" << quickBuildCounts << "\n"
        << "skirmishMap=" << skirmishMap << "\n"
        << "skirmishHouse=" << skirmishHouse << "\n"
        << "skirmishAi=" << skirmishAi << "\n"
        << "skirmishTech=" << skirmishTech << "\n"
        << "skirmishCredits=" << skirmishCredits << "\n"
        << "skirmishDifficulty=" << skirmishDifficulty << "\n"
        << "skirmishKit=" << skirmishKit << "\n"
        << "skirmishUnits=" << skirmishUnits << "\n"
        << "skirmishWorms=" << skirmishWorms << "\n"
        << "skirmishColour=" << skirmishColour << "\n"
        << "customColour=" << customColour << "\n"
        << "skirmishCrates=" << (skirmishCrates ? 1 : 0) << "\n"
        << "skirmishTeam=" << skirmishTeam << "\n"
        << "skirmishAiSlots=" << [&] {
               std::string out;
               for (const SkirmishAiSlot& a : skirmishAiSlots)
                   out += (out.empty() ? "" : ";") + std::to_string(a.house) + "," + std::to_string(a.color) + "," + std::to_string(a.team) + "," +
                          std::to_string(a.difficulty) + "," + std::to_string(a.credits);
               return out;
           }() << "\n"
        << (workshopServer.empty() ? "" : "workshopServer=" + workshopServer + "\n")
        << "splitScreen=" << (splitScreen ? 1 : 0) << "\n"
        << "splitLayout=" << splitLayoutName(splitLayout) << "\n"
        << "splitRole=" << splitRoleName(splitRole) << "\n"
        << "splitHouse=" << splitHouse << "\n"
        << "splitColour=" << splitColour << "\n"
        << "splitOpponents=" << splitOpponents << "\n"
        << "playerName=" << playerName << "\n"
        << "mpLastIp=" << mpLastIp << "\n"
        << "mpPort=" << mpPort << "\n"
        << "mpMode=" << mpMode << "\n"
        << "mpLobbyVersus=" << mpLobbyVersus << "\n"
        << "mpLobbyCoop=" << mpLobbyCoop << "\n"
        << "mpLobbyMission=" << mpLobbyMission << "\n"
        << "mpRegion=" << mpRegion << "\n"
        << "mpRelayOnly=" << (mpRelayOnly ? 1 : 0) << "\n"
        << "mpOnlinePublic=" << (mpOnlinePublic ? 1 : 0) << "\n"
        << "mpRoomCode=" << mpRoomCode << "\n";
    writePadSettings(pad, out);  // the gamepad (platform/gamepad_bindings.hpp)
    out << "tvMode=" << (tvMode == TvMode::On ? "on" : tvMode == TvMode::Off ? "off" : "auto") << "\n";
    writeKeySettings(keys, out);  // only the changed actions (platform/keybindings.hpp)
}

bool Settings::tvLayout() const {
    if (touchLayout == TouchLayout::Tv) return true;
    if (touchLayout != TouchLayout::Auto) return false;
    return kTVOS || SDL_IsTV();
}

}  // namespace d2k::platform
