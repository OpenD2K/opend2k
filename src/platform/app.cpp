#include "platform/app.hpp"
#include "platform/mcp_main.hpp"
#include "platform/editor_link.hpp"
#include "platform/editor_screen.hpp"
#include "game/map_sources.hpp"
#include "formats/content_manifest.hpp"
#include "formats/mod_layer.hpp"
#include "platform/wifi_receive.hpp"
#include "platform/stereo.hpp"
#include "platform/horizon_stereo.hpp"
#include "render/tex_upload.hpp"
#include "platform/mp_start.hpp"
#include "platform/draw_scale.hpp"
#include "platform/net_game.hpp"
#include "platform/mp_downloads.hpp"
#include "platform/mp_files.hpp"
#include "platform/user_data.hpp"
#include "formats/utf8_bom.hpp"
#include "platform/preset_previews.hpp"

#include "platform/app_update.hpp"
#include "platform/artpack_download.hpp"
#include "render/mem_stats.hpp"
#include "render/motion.hpp"
#include "render/art_pack.hpp"

#include "render/ui_text.hpp"

#include "formats/io.hpp"
#include "platform/audio.hpp"
#include "platform/data_dir.hpp"
#include "platform/frame_pacing.hpp"
#include "platform/cd_import.hpp"
#include "platform/installer_import.hpp"
#include "platform/language.hpp"
#include "platform/community_menu.hpp"
#include "platform/log_file.hpp"
#include "platform/menu.hpp"
#include "platform/map_labels.hpp"
#include "platform/movies.hpp"
#include "platform/game_options.hpp"
#include "platform/pointer.hpp"
#include "platform/saves.hpp"
#include "platform/session.hpp"
#include "platform/split_screen.hpp"
#include "platform/sim_test.hpp"
#include "platform/mapgen_tool.hpp"
#include "platform/sound_bank.hpp"
#include "platform/touch_controls.hpp"
#include "platform/gamepad.hpp"
#include "platform/pad_script.hpp"
#include "platform/ui.hpp"
#include "render/cursor.hpp"
#include "render/frame_probe.hpp"
#include "render/hdr.hpp"
#include "platform/watchdog.hpp"
#include "platform/window_mode.hpp"
#include "platform/mac_display.hpp"
#include "render/text.hpp"
#include "render3d/gpu.hpp"
#include "render3d/gpu_probe.hpp"

#include <ctime>
#include <cstring>
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <exception>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <filesystem>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <d3d11.h>
#include <dxgi.h>
#endif

// The window title (CMake D2K_APP_NAME: "Dune 2000" in development builds, "OpenD2K" in releases).
#ifndef D2K_APP_TITLE
#define D2K_APP_TITLE "Dune 2000"
#endif

namespace d2k::platform {

namespace {

void logMapSummary(const GameData& g) {
    int nBuildings = 0, nUnits = 0;
    for (const auto& o : g.scenario.objects) {
        nBuildings += o.kind == game::ObjectKind::Building;
        nUnits += o.kind == game::ObjectKind::Unit;
    }
    SDL_Log("Map %s: %dx%d, tileset %s, %d buildings, %d units", g.start.map.c_str(), g.scenario.width, g.scenario.height,
            g.tilesetName.c_str(), nBuildings, nUnits);
}

}  // namespace

App::App(Options opt) : opt_(std::move(opt)) {
    if (!opt_.userDir.empty()) platform::setUserDir(opt_.userDir);  // before anything asks for prefPath()
    // Test / one-frame / recording runs never move a pre-0.0.3 user folder (user_data.hpp).
    if (opt_.smoke || !opt_.menuScreenshot.empty() || opt_.simtest || opt_.soundTest || !opt_.renderPreviews.empty() ||
        !opt_.screenshot.empty() || !opt_.recordDir.empty() || !opt_.coopTable.empty() || opt_.wifiSelftest || opt_.editorSelftest)
        platform::migrationAllowed() = false;
    settings_ = Settings::load();
    persist_ = !opt_.smoke && opt_.menuScreenshot.empty() && !opt_.simtest && !opt_.soundTest && opt_.renderPreviews.empty() &&
               opt_.coopTable.empty() && !opt_.wifiSelftest && !opt_.editorSelftest && !opt_.mcp;
    // opend2k.log next to settings.ini (log_file.hpp): normal runs only, never one-frame / test / recording runs.
    if (persist_ && opt_.screenshot.empty() && opt_.recordDir.empty() && !std::getenv("D2K_NO_LOG_FILE")) {
        std::string header = std::string("OpenD2K ") + appVersion() + " on " + SDL_GetPlatform() + ", SDL " +
                             std::to_string(SDL_MAJOR_VERSION) + "." + std::to_string(SDL_MINOR_VERSION) + "." +
                             std::to_string(SDL_MICRO_VERSION);
        const std::time_t now = std::time(nullptr);
        char ts[32] = "";
        if (const std::tm* lt = std::localtime(&now)) std::strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", lt);
        header += std::string("\nStarted ") + ts + "\nUser data: " + prefPath() + "\nCommand line:";
        for (const std::string& a : opt_.rawArgs) header += " " + a;
        startLogFile(prefPath(), header + "\n");
    }
    // --render-previews: exactly one art pack (--preview-pack, else the installed opend2k-redesign) is
    // visible, from a temporary folder holding a link to it, so the Art row's values are "original",
    // "upscaled" and that pack - what a player with the released pack sees.
    if (!opt_.renderPreviews.empty()) {
        namespace fs = std::filesystem;
        std::string pack = opt_.previewPack;
        if (pack.empty())
            for (const auto& d : render::ArtPack::searchDirs())
                if (std::error_code ec; fs::exists(fs::path(d) / kArtPackName / "pack.ini", ec)) {
                    pack = (fs::path(d) / kArtPackName).string();
                    break;
                }
        std::error_code ec;
        if (pack.empty() || !fs::exists(fs::path(pack) / "pack.ini", ec)) {
            SDL_Log("--render-previews: no art pack (--preview-pack DIR or an installed %s)", kArtPackName);
        } else {
            const fs::path stage = fs::temp_directory_path(ec) / ("d2k-preview-packs-" + std::to_string(SDL_GetTicksNS()));
            fs::create_directories(stage, ec);
            const fs::path abs = fs::absolute(fs::path(pack), ec).lexically_normal();
            fs::create_directory_symlink(abs, stage / (abs.filename().empty() ? abs.parent_path().filename() : abs.filename()), ec);
            if (ec) SDL_Log("--render-previews: %s", ec.message().c_str());
            render::ArtPack::setExclusiveDir(stage.string());
            previewStage_ = stage.string();
            SDL_Log("--render-previews: art pack %s", abs.string().c_str());
        }
    }
    if (!persist_) {
        // One-frame and headless runs are reproducible: defaults except the data folder.
        Settings defaults;
        defaults.dataDir = settings_.dataDir;
        settings_ = defaults;
        if (!opt_.menuScreenshot.empty() && opt_.skirmishHouse >= 0) settings_.skirmishHouse = opt_.skirmishHouse;
    }
    settings_.modOverride = opt_.modOverride;
    // iPad: lighter defaults once for A10 / A12-class devices (docs/ios.md "Performance").
    if (kDevicePlatform && persist_ && settings_.deviceProfile.empty()) {
        const DeviceTier tier = deviceTier();
        if (tier == DeviceTier::Low) settings_.applyLiteProfile();
        settings_.deviceProfile = deviceTierName(tier);
        SDL_Log("Device %s: %s profile", deviceModel().c_str(), settings_.deviceProfile.c_str());
    }
    if (!opt_.savesDir.empty()) setSavesDirOverride(opt_.savesDir);
    if (!opt_.mpDownloads.empty()) setMpDownloadsRoot(opt_.mpDownloads);
    // Art pack download (platform/artpack_download.hpp): URL / folder overrides; one-frame runs
    // never check for updates on their own (only with an explicit --artpack-manifest).
    if (!opt_.artpackDir.empty()) render::ArtPack::setUserDirOverride(opt_.artpackDir);
    ArtPackDownloader::instance().setManifestUrlOverride(opt_.artpackManifest);
    ArtPackDownloader::instance().setSettingsUrl(settings_.artPackManifestUrl);
    ArtPackDownloader::instance().setAutoCheckAllowed(persist_ || !opt_.artpackManifest.empty());
    // The app update check (platform/app_update.hpp): same rules, --update-url for tests.
    AppUpdateChecker::instance().setUrlOverride(opt_.updateUrl);
    AppUpdateChecker::instance().setSettingsUrl(settings_.appUpdateUrl);
    AppUpdateChecker::instance().setAutoCheckAllowed(persist_ || !opt_.updateUrl.empty());
    if (!opt_.menuStyle.empty()) settings_.menuStyle = Settings::parseMenuStyle(opt_.menuStyle);
    settings_.ps1Override = opt_.ps1Image;
    settings_.refreshPs1Models();
    if (!opt_.graphicsPreset.empty()) settings_.applyPreset(Settings::graphicsPresetFrom(opt_.graphicsPreset));
    if (!opt_.graphics.empty())
        settings_.graphics = Settings::parseGraphics(opt_.graphics);
    if (!opt_.models3d.empty()) {
        const auto before = settings_.presetValues();
        settings_.models3d = Settings::models3dFrom(opt_.models3d);
        settings_.noteGraphicsEdit(before);
    }
    if (opt_.infantryTurns >= 0) settings_.infantryTurns = opt_.infantryTurns != 0;
    if (opt_.extendedQueue >= 0)
        settings_.productionQueue = opt_.extendedQueue ? Settings::ProductionQueue::Extended : Settings::ProductionQueue::Original;
    if (opt_.factoryQueues >= 0) settings_.factoryQueues = opt_.factoryQueues != 0;
    if (opt_.veterancy >= 0) settings_.veterancy = opt_.veterancy != 0;
    if (!opt_.infantry3d.empty()) settings_.infantry3d = Settings::infantry3dFrom(opt_.infantry3d);
    if (!opt_.modelPack.empty()) settings_.modelPack = opt_.modelPack;
    if (!opt_.terrain3d.empty()) settings_.terrain3d = Settings::terrain3dFrom(opt_.terrain3d);
    if (!opt_.terrain2d.empty()) settings_.terrain2d = Settings::terrain2dFrom(opt_.terrain2d);
    if (!opt_.shadows3d.empty()) settings_.shadows3d = opt_.shadows3d != "off" && opt_.shadows3d != "0";
    if (!opt_.reimagined.empty()) settings_.reimagined = opt_.reimagined != "off" && opt_.reimagined != "0";
    if (!opt_.groundDetail.empty()) settings_.groundDetail = Settings::groundDetailFrom(opt_.groundDetail);
    if (!opt_.dustHaze.empty()) settings_.dustHaze = opt_.dustHaze != "off" && opt_.dustHaze != "0";
    if (!opt_.groundDust.empty()) settings_.groundDust = opt_.groundDust != "off" && opt_.groundDust != "0";
    if (!opt_.tiltWithZoom.empty()) settings_.tiltWithZoom = opt_.tiltWithZoom != "off" && opt_.tiltWithZoom != "0";
    if (!opt_.zoomLimit.empty()) settings_.zoomLimit = Settings::zoomLimitFrom(opt_.zoomLimit);
    if (!opt_.aerialHaze.empty()) settings_.aerialHaze = opt_.aerialHaze != "off" && opt_.aerialHaze != "0";
    if (!opt_.sandDrift.empty()) settings_.sandDrift = opt_.sandDrift != "off" && opt_.sandDrift != "0";
    if (!opt_.mapSurroundings.empty()) {
        settings_.mapSurroundings = opt_.mapSurroundings != "off" && opt_.mapSurroundings != "0";
        if (opt_.mapSurroundings == "full") settings_.mapSurroundingsFull = true;
        if (opt_.mapSurroundings == "band" || opt_.mapSurroundings == "on") settings_.mapSurroundingsFull = false;
    }
    if (!opt_.naturalGrade.empty()) settings_.naturalGrade = opt_.naturalGrade != "off" && opt_.naturalGrade != "0";
    if (!opt_.epicSandworm.empty()) settings_.epicSandworm = opt_.epicSandworm != "off" && opt_.epicSandworm != "0";
    if (!opt_.vehicleWrecks.empty()) settings_.vehicleWrecks = opt_.vehicleWrecks != "off" && opt_.vehicleWrecks != "0";
    if (!opt_.headlights.empty()) {  // development only (Natural is hidden in 0.0.4)
        settings_.headlights = Settings::headlightsFrom(opt_.headlights);
        settings_.headlightsNaturalDev = settings_.headlights == Settings::Headlights::Natural;
    }
    if (!opt_.photoTerrain.empty()) settings_.photoTerrain = opt_.photoTerrain != "off" && opt_.photoTerrain != "0";
    if (!opt_.ambientOcclusion.empty()) settings_.ambientOcclusion = opt_.ambientOcclusion != "off" && opt_.ambientOcclusion != "0";
    if (opt_.gameSpeed >= 0) settings_.gameSpeed = std::clamp(opt_.gameSpeed, Settings::kMinGameSpeed, Settings::kMaxGameSpeed);
    if (!opt_.timeOfDay.empty()) settings_.timeOfDay = Settings::timeOfDayFrom(opt_.timeOfDay);
    if (!opt_.lighting.empty()) settings_.lighting = Settings::lightingFrom(opt_.lighting);
    // Quality / display (one-frame runs: the struct defaults unless these are given).
    if (opt_.quality == "low") settings_.applyQuality(Settings::Quality::Low);
    else if (opt_.quality == "medium") settings_.applyQuality(Settings::Quality::Medium);
    else if (opt_.quality == "high") settings_.applyQuality(Settings::Quality::High);
    else if (opt_.quality == "ultra") settings_.applyQuality(Settings::Quality::Ultra);
    auto onOff = [](const std::string& v) { return v == "on" || v == "1" || v == "true"; };
    if (!opt_.hdr.empty()) settings_.hdr = onOff(opt_.hdr);
    if (!opt_.hdrOutput.empty()) settings_.hdrOutput = onOff(opt_.hdrOutput);
    if (!opt_.display.empty()) {  // --display B,C,G,S (brightness, contrast, gamma x100, saturation)
        int b = 0, c = 0, g = 100, sa = 0;
        if (std::sscanf(opt_.display.c_str(), "%d,%d,%d,%d", &b, &c, &g, &sa) >= 1) {
            settings_.brightness = std::clamp(b, Settings::kMinDisplayAdjust, Settings::kMaxDisplayAdjust);
            settings_.contrast = std::clamp(c, Settings::kMinDisplayAdjust, Settings::kMaxDisplayAdjust);
            settings_.gamma = std::clamp(g, Settings::kMinGamma, Settings::kMaxGamma);
            settings_.saturation = std::clamp(sa, Settings::kMinDisplayAdjust, Settings::kMaxDisplayAdjust);
        }
    }
    if (!opt_.stereo.empty()) settings_.stereo = Settings::stereoFrom(opt_.stereo);
    if (opt_.stereoSeparation >= 0)
        settings_.stereoSeparation = std::clamp(opt_.stereoSeparation, Settings::kMinStereoSeparation, Settings::kMaxStereoSeparation);
    if (opt_.stereoConvergence >= 0)
        settings_.stereoConvergence = std::clamp(opt_.stereoConvergence, Settings::kMinStereoConvergence, Settings::kMaxStereoConvergence);
    if (!opt_.stereoSwap.empty()) settings_.stereoSwap = onOff(opt_.stereoSwap);
    if (opt_.msaa > 0) settings_.msaa = opt_.msaa >= 4 ? 4 : opt_.msaa >= 2 ? 2 : 1;
    if (!opt_.resolution3d.empty()) settings_.resolution3d = Settings::resolution3dFrom(opt_.resolution3d);
    if (!opt_.upscale3d.empty()) settings_.upscale3d = opt_.upscale3d == "sharp" ? Settings::Upscale3D::Sharp : Settings::Upscale3D::Smooth;
    if (opt_.aniso > 0) settings_.aniso = opt_.aniso >= 16 ? 16 : opt_.aniso >= 4 ? 4 : 1;
    if (!opt_.vsync.empty()) settings_.vsync = Settings::vsyncFrom(opt_.vsync);
    if (opt_.fpsLimit >= 0) settings_.fpsLimit = opt_.fpsLimit;
    if (!opt_.resolution.empty()) settings_.resolution = opt_.resolution;  // --resolution (this run only)
    if (!opt_.uiScale.empty()) settings_.uiScale = opt_.uiScale;  // --ui-scale (this run only)
    if (!opt_.touchLayout.empty()) settings_.touchLayout = Settings::touchLayoutFrom(opt_.touchLayout);
    if (!opt_.phoneUiSize.empty()) settings_.phoneUiSize = Settings::phoneUiSizeFrom(opt_.phoneUiSize);
    if (!persist_) settings_.renderResolution = Settings::RenderResolution::Half;  // reproducible screenshots
    if (!opt_.renderResolution.empty()) settings_.renderResolution = Settings::renderResolutionFrom(opt_.renderResolution);
    if (!opt_.artPack.empty()) settings_.artPack = opt_.artPack;
    if (opt_.perfOverlay) settings_.perfOverlay = true;
    if (!opt_.effects.empty()) settings_.effects = opt_.effects == "classic" ? Settings::Effects::Classic : Settings::Effects::Modern;
    if (!opt_.effectsIntensity.empty()) settings_.effectsIntensity = Settings::effectsIntensityFrom(opt_.effectsIntensity);
    if (!opt_.controls.empty())
        settings_.controls = opt_.controls == "modern" ? Settings::Controls::Modern : Settings::Controls::Original;
    if (!opt_.attackMove.empty()) settings_.attackMove = onOff(opt_.attackMove);
    if (!opt_.attackMoveConfirm.empty())
        settings_.attackMoveConfirm = opt_.attackMoveConfirm == "left" ? Settings::AttackMoveConfirm::LeftClick : Settings::AttackMoveConfirm::RightClick;
    if (!opt_.workshopServer.empty()) settings_.workshopServerRun = opt_.workshopServer;
    if (!opt_.mpServer.empty()) settings_.mpServers = opt_.mpServer;  // --server: the Internet tab's servers too
    if (!opt_.minimapNav.empty()) settings_.minimapNav = opt_.minimapNav == "auto" ? Settings::MinimapNav::Auto : opt_.minimapNav == "navigate" || onOff(opt_.minimapNav) ? Settings::MinimapNav::Navigate : Settings::MinimapNav::Original;
    if (!opt_.wildlife.empty()) settings_.wildlife = onOff(opt_.wildlife);
    if (opt_.tacticalPause) settings_.tacticalPause = true;
    if (!opt_.upgradeReminder.empty()) settings_.upgradeReminder = onOff(opt_.upgradeReminder);
    if (!opt_.smoothCamera.empty()) settings_.smoothCamera = onOff(opt_.smoothCamera);
    if (!opt_.smoothDriving.empty()) settings_.smoothDriving = onOff(opt_.smoothDriving);
    if (!opt_.construction.empty()) settings_.onSite = opt_.construction == "on-site";
    if (!opt_.buildingPlacement.empty()) settings_.buildingPlacement = Settings::buildingPlacementFrom(opt_.buildingPlacement);
    if (!opt_.vehicleAnimation.empty())
        settings_.vehicleAnimation =
            opt_.vehicleAnimation == "original" ? Settings::VehicleAnimation::Original : Settings::VehicleAnimation::Modern;
    // Language for this run (--language / --text-language / ... ; platform/language.hpp).
    // A known code is stored in its canonical form ("ua" -> "uk").
    auto langCode = [](const std::string& c) {
        const auto id = formats::lang::fromCode(c);
        return id ? std::string(formats::lang::code(*id)) : c;
    };
    if (!opt_.language.empty()) {
        settings_.language = langCode(opt_.language);
        settings_.languageText = settings_.languageVoices = settings_.languageMovies = "";
        settings_.languageChosen = true;
    }
    if (!opt_.textLanguage.empty()) settings_.languageText = langCode(opt_.textLanguage);
    if (!opt_.voicesLanguage.empty()) settings_.languageVoices = langCode(opt_.voicesLanguage);
    if (!opt_.moviesLanguage.empty()) settings_.languageMovies = langCode(opt_.moviesLanguage);
    if (!opt_.translationDir.empty()) settings_.translationDir = opt_.translationDir;
    if (!opt_.aiVoicesDir.empty()) settings_.aiVoicesDir = opt_.aiVoicesDir;
    if (formats::lang::ruTextFromCode(opt_.ruText)) settings_.russianText = opt_.ruText;
    if (!opt_.infantryScale.empty()) settings_.infantryScale = Settings::infantryScaleFrom(opt_.infantryScale);
    else if (!persist_) settings_.infantryScale = 100;
    if (!opt_.productionMenu.empty()) settings_.setProductionMenu(opt_.productionMenu);
    if (!opt_.compactSidebar.empty()) settings_.setSidebarLayout(onOff(opt_.compactSidebar) ? "compact" : "full");
    if (!opt_.iconStyle.empty()) settings_.setIconStyle(opt_.iconStyle);
    if (!opt_.sidebarLayout.empty()) settings_.setSidebarLayout(opt_.sidebarLayout);
    if (!opt_.producerShortcuts.empty()) settings_.setProducerDock(opt_.producerShortcuts);
    else if (const char* dock = std::getenv("D2K_PRODUCER_SHORTCUTS"))
        settings_.previewProducerDock = Settings::parseProducerDock(dock);
    if (!opt_.minimapLook.empty()) settings_.detailedMinimap = opt_.minimapLook != "original";
    if (!opt_.panelTransparency.empty())
        settings_.activePanel() = Settings::panelTransparencyFrom(opt_.panelTransparency);
    else if (!persist_) settings_.panelTransparency = Settings::PanelTransparency::Off;
    if (!opt_.shroud.empty()) settings_.shroud = opt_.shroud == "classic" ? Settings::Shroud::Classic : Settings::Shroud::Soft;
    else if (!persist_) settings_.shroud = settings_.effects == Settings::Effects::Modern ? Settings::Shroud::Soft : Settings::Shroud::Classic;
    if (!opt_.shroudLook.empty()) settings_.shroudLook = opt_.shroudLook == "sandstorm" ? Settings::ShroudLook::Sandstorm : Settings::ShroudLook::Black;
    else if (!persist_) settings_.shroudLook = Settings::ShroudLook::Black;  // (one-frame runs: reproducible)
    if (!opt_.stormLightning.empty()) settings_.stormLightning = opt_.stormLightning != "off" && opt_.stormLightning != "0";
    else if (!persist_) settings_.stormLightning = true;
    {  // 0.0.7 map drawing (docs/enhanced-graphics.md "Map readability"); one-frame runs: the defaults unless given
        const Settings def;
        auto flag = [&](const std::string& v, bool& out, bool d) {
            if (!v.empty()) out = v != "off" && v != "0";
            else if (!persist_) out = d;
        };
        flag(opt_.unitSilhouettes, settings_.unitSilhouettes, def.unitSilhouettes);
        flag(opt_.decorProps, settings_.decorProps, def.decorProps);
        flag(opt_.boldSelection, settings_.boldSelection, def.boldSelection);
        flag(opt_.infantryHalo, settings_.infantryHalo, def.infantryHalo);
        flag(opt_.wormHealthBar, settings_.wormHealthBar, def.wormHealthBar);
        flag(opt_.unitNames, settings_.unitNames, def.unitNames);
        if (!opt_.modelVersion.empty()) settings_.modelVersion = Settings::modelVersionFrom(opt_.modelVersion);
        else if (!persist_) settings_.modelVersion = def.modelVersion;
        flag(opt_.softMapEdge, settings_.softMapEdge, def.softMapEdge);
    }
    if (!persist_) {  // option clips / screenshots only: never in a normal run, so never saved
        if (!opt_.healthBars.empty())
            settings_.healthBars = opt_.healthBars == "hover"         ? Settings::HealthBars::Hover
                                   : opt_.healthBars == "always"        ? Settings::HealthBars::Always
                                   : opt_.healthBars == "damaged-all" ? Settings::HealthBars::DamagedAll
                                   : opt_.healthBars == "damaged"     ? Settings::HealthBars::Damaged
                                                                      : Settings::HealthBars::Selected;
        if (!opt_.smoothMotion.empty()) settings_.smoothMotion = onOff(opt_.smoothMotion);
        if (!opt_.groupNumbers.empty()) settings_.groupNumbers = Settings::groupNumbersFrom(opt_.groupNumbers);
    }
    // Graphics: 3D draws every object from the OpenD2K 3D art pack (never the original sprites): without
    // one installed, a saved or --graphics 3d choice runs as Enhanced.
    if (settings_.threeD() && !Settings::modelPackInstalled()) {
        SDL_Log("Graphics: 3D needs the OpenD2K 3D art pack (artpacks/<name>/ with models/ and DATA/) - none installed, "
                "using Enhanced");
        settings_.graphics = Settings::Graphics::Enhanced;
    }
}

App::~App() {
    if (!previewStage_.empty()) {
        std::error_code ec;
        std::filesystem::remove_all(previewStage_, ec);  // the link only (remove_all does not follow it)
    }
    movies_.reset();
    split_.reset();
    session_.reset();
    persistSettings();  // the day / night cycle phase of a game still running at quit
    if (menu_) menu_->setPreviews(nullptr);
    previews_.reset();
    cursor_.reset();
    menu_.reset();
    text_.reset();
    ui_.reset();
    sounds_.reset();
    audio_.reset();
    padScripts_.clear();
    shutdownVideo();
}

namespace {
// settings.ini text without the fields that change on their own (the day / night phase, the last zoom).
std::string stableSettingsText(const Settings& st) {
    std::ostringstream o;
    st.write(o);
    std::istringstream in(o.str());
    std::string line, out;
    while (std::getline(in, line))
        if (line.rfind("cyclePhase=", 0) != 0 && line.rfind("lastZoom=", 0) != 0) out += line + "\n";
    return out;
}
}  // namespace

void App::persistSettings() {
    if (persist_ && safeMode_) {
        // Safe start: the saved settings stay as they were until the player changes something.
        if (stableSettingsText(settings_) == safeBaseline_) return;
        safeMode_ = false;  // changed: from now on the settings are the player's again
    }
    if (persist_ && !settings_.save()) SDL_Log("Could not save settings to %s", Settings::path().c_str());
}

// ---- safe start mode (issue #7) ----------------------------------------------------------------------------------------

void App::startMarker(bool on) {
    const std::string dir = prefPath();
    if (dir.empty()) return;
    const std::filesystem::path f = std::filesystem::path(dir) / "starting.marker";
    std::error_code ec;
    if (on) {
        std::ofstream o(f, std::ios::trunc);
        o << "OpenD2K is starting; this file is removed once the window has drawn for a few seconds.\n";
        // The Graphics API in use (once the device exists): a start that does not finish makes the next one try
        // the other (decideSafeMode).
        if (SDL_GPUDevice* dev = renderer_ ? render3d::gpuDeviceOf(renderer_) : nullptr)
            if (const char* d = SDL_GetGPUDeviceDriver(dev)) o << "driver=" << d << "\n";
        if (renderer_ && !render3d::gpuDeviceOf(renderer_))
            if (const char* n = SDL_GetRendererName(renderer_)) o << "driver=" << n << "\n";  // (the plain renderer: direct3d11)
        markerActive_ = true;
        markerSinceNs_ = 0;
    } else if (markerActive_) {
        std::filesystem::remove(f, ec);
        markerActive_ = false;
    }
}

// Right after SDL_Init(video), before the window and the GPU device exist.
void App::decideSafeMode() {
    if (!persist_ || !opt_.screenshot.empty() || !opt_.recordDir.empty() || kDevicePlatform) return;
    const std::string dir = prefPath();
    std::error_code ec;
    const bool leftover = !dir.empty() && std::filesystem::exists(std::filesystem::path(dir) / "starting.marker", ec);
    SDL_PumpEvents();
    const bool shift = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
    if (opt_.safeMode) safeReason_ = "--safe-mode";
    else if (shift) safeReason_ = "Shift held at start";
    else if (leftover) safeReason_ = "the last start did not finish";
#ifdef _WIN32
    // A start that did not finish: the next tries the other Graphics API than the one it died on (issue #7: an AMD
    // driver crashed in Vulkan fullscreen) - for this start only; settings.ini keeps its choice.
    if (leftover && !opt_.safeMode && !std::getenv("SDL_GPU_DRIVER")) {
        std::ifstream in(std::filesystem::path(dir) / "starting.marker");
        std::string line;
        while (std::getline(in, line))
            if (line.rfind("driver=", 0) == 0) {
                const std::string d = line.substr(7);
                safeDriver_ = d == "vulkan" ? "direct3d12" : d == "direct3d12" ? "direct3d11" : d == "direct3d11" ? "vulkan" : "";
            }
    }
#endif
    if (!safeReason_.empty()) {
        SDL_Log("Safe mode (%s): windowed, Graphics API %s, no 3D / HDR output / stereo, render scale 100%%; settings.ini stays as saved "
                "until something is changed",
                safeReason_.c_str(), safeDriver_.empty() ? "auto" : (safeDriver_ + " (the last start used the other)").c_str());
        settings_.fullscreen = false;
        settings_.gpuDriver = "auto";
        settings_.fullscreenScale = 100;
        settings_.hdrOutput = false;
        settings_.stereo = Settings::Stereo::Off;
        if (settings_.threeD()) settings_.graphics = Settings::Graphics::Enhanced;  // (no 3D)
        safeMode_ = true;
        safeBaseline_ = stableSettingsText(settings_);
    }
    startMarker(true);
}

// SDL's GPU renderer (3.4) draws into its own backbuffer and re-creates it at the swapchain's new size only in
// SDL_RenderPresent. In the frame after a window size change (a fullscreen switch above all) the renderer already
// reports the new output size, so every draw sets a viewport / scissor bigger than the old backbuffer - SDL_gpu's
// debug mode asserts ("Viewport size exceeds current render target dimensions", stack: a mid-frame
// SDL_UpdateTexture flushing the queue); without it the oversized scissor goes to the driver, undefined in Vulkan:
// NVIDIA shrugs it off, the AMD / Intel (Mesa) drivers of issues #3 / #7 froze on the next frames and crashed.
// So the first thing after a size change is one present of a cleared frame - no draw, no viewport (a clear is the
// render pass's load op), the logical presentation (render scale) off for it - which brings the backbuffer to the
// swapchain's size before anything is drawn.
// Called before each frame draws (the main loop, beginFrame - the loading screens too): a change of the window's
// pixel size since the backbuffer was last made / flushed.
const char* App::resizeFlushMode() const {
    std::string v = settings_.resizeFlush;
    if (const char* e = std::getenv("D2K_RESIZE_FLUSH"); e && *e) v = e;
    if (v == "blank") return "blank";
    if (v == "idle") return "idle";
    if (v == "skip") return "skip";
    if (v == "wait") return "wait";
    // rebuild = hide: releasing / re-claiming the swapchain (SDL_ReleaseWindowFromGPUDevice + SDL_ClaimWindowForGPUDevice)
    // would pull it from under SDL's GPU renderer, which keeps its own backbuffer + swapchain state - not safe; so both
    // names hide the window around the resize instead (the OS drops and re-makes the window's surface).
    if (v == "hide" || v == "rebuild") return "hide";
    // auto: wait on Windows with an AMD GPU (D2K_FORCE_AMD=1 also off Windows: tests), blank elsewhere
#ifdef _WIN32
    constexpr bool winLike = true;
#else
    const bool winLike = std::getenv("D2K_FORCE_AMD") != nullptr;
#endif
    return winLike && render3d::gpuIsAmd() ? "wait" : "blank";
}

namespace {
// AMD test build 3 / issue #7 (D3D11: large buildings missing, nothing logged): the renderer's name, its texture size
// limit and, for Direct3D 11, the adapter (description, dedicated VRAM, feature level).
void logRendererInfo(SDL_Renderer* r) {
    if (!r) return;
    const SDL_PropertiesID pr = SDL_GetRendererProperties(r);
    const char* name = SDL_GetRendererName(r);
    SDL_Log("Renderer info: %s, max texture size %lld", name ? name : "?", (long long)SDL_GetNumberProperty(pr, SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 0));
#ifdef _WIN32
    if (name && std::strcmp(name, "direct3d11") == 0) {
        auto* dev = static_cast<ID3D11Device*>(SDL_GetPointerProperty(pr, SDL_PROP_RENDERER_D3D11_DEVICE_POINTER, nullptr));
        if (!dev) return;
        const D3D_FEATURE_LEVEL fl = dev->GetFeatureLevel();
        IDXGIDevice* dxgi = nullptr;
        IDXGIAdapter* ad = nullptr;
        if (SUCCEEDED(dev->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgi))) && dxgi && SUCCEEDED(dxgi->GetAdapter(&ad)) && ad) {
            DXGI_ADAPTER_DESC d{};
            if (SUCCEEDED(ad->GetDesc(&d))) {
                char buf[256] = {};
                WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, buf, int(sizeof buf) - 1, nullptr, nullptr);
                SDL_Log("Direct3D 11 adapter: %s, vendor %04x device %04x, dedicated VRAM %llu MB, shared system memory %llu MB, feature level %d_%d",
                        buf, unsigned(d.VendorId), unsigned(d.DeviceId), (unsigned long long)(d.DedicatedVideoMemory >> 20),
                        (unsigned long long)(d.SharedSystemMemory >> 20), int(fl) >> 12, (int(fl) >> 8) & 15);
            }
            ad->Release();
        }
        if (dxgi) dxgi->Release();
    }
#endif
}
}  // namespace

void App::updateWatchdogInfo() {
    watchdog::setInfo(std::string("resizeFlush=") + resizeFlushMode() + ", presentMode=" + presentModeName_);
}

void App::flushAfterResize() {
    if (!renderer_ || !window_ || kDevicePlatform || !render3d::gpuDeviceOf(renderer_)) return;  // (others: no backbuffer)
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(window_, &pw, &ph);
    if (pw <= 0 || ph <= 0 || (pw == backbufferW_ && ph == backbufferH_)) return;
    backbufferW_ = pw, backbufferH_ = ph;
    const std::string mode = resizeFlushMode();
    const bool doHide = mode == "hide";
    const bool doIdle = mode == "idle" || mode == "wait" || doHide, doBlank = mode == "blank" || mode == "idle", doSkip = mode == "skip" || mode == "wait" || doHide;
    SDL_Log("Window: size changed to %dx%d - resizeFlush=%s", pw, ph, mode.c_str());
    updateWatchdogInfo();
    SDL_GPUDevice* dev = render3d::gpuDeviceOf(renderer_);
    if (doHide) {  // the window leaves the screen while the GPU drains and comes back: the driver makes its surface anew
        watchdog::phase("window size: SDL_HideWindow");
        render3d::gpuBreadcrumb("SDL_HideWindow (resizeFlush=hide)");
        SDL_HideWindow(window_);
        SDL_SyncWindow(window_);
        watchdog::phase("window size: SDL_WaitForGPUIdle (hidden)");
        render3d::gpuBreadcrumb("SDL_WaitForGPUIdle (hidden window)");
        SDL_WaitForGPUIdle(dev);
        watchdog::phase("window size: SDL_ShowWindow");
        render3d::gpuBreadcrumb("SDL_ShowWindow (resizeFlush=hide)");
        SDL_ShowWindow(window_);
        SDL_SyncWindow(window_);
        SDL_Log("Window: hidden and shown again around the size change (resizeFlush=hide)");
    }
    if (doIdle && !doHide) {  // let the OS finish the resize and the GPU drain before anything is presented
        watchdog::phase("window size: SDL_SyncWindow");
        render3d::gpuBreadcrumb("SDL_SyncWindow (after a window size change)");
        SDL_SyncWindow(window_);
        watchdog::phase("window size: SDL_WaitForGPUIdle");
        render3d::gpuBreadcrumb("SDL_WaitForGPUIdle (after a window size change)");
        SDL_WaitForGPUIdle(dev);
    }
    if (appliedScale_ < 1.0f) {
        SDL_SetRenderTarget(renderer_, nullptr);
        SDL_SetRenderLogicalPresentation(renderer_, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
        appliedScale_ = 1.0f;  // applyRenderScale sets it again right after
        appliedOutW_ = appliedOutH_ = 0;
        renderScaleFactor() = 1.0f;
    }
    if (doBlank) {
        SDL_Texture* prev = SDL_GetRenderTarget(renderer_);
        SDL_SetRenderTarget(renderer_, nullptr);
        SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
        SDL_RenderClear(renderer_);
        watchdog::phase("window size: blank present");
        render3d::gpuBreadcrumb("SDL_RenderPresent (blank, after a window size change)");
        SDL_RenderPresent(renderer_);
        SDL_SetRenderTarget(renderer_, prev);
        int w = 0, h = 0;
        SDL_GetRenderOutputSize(renderer_, &w, &h);
        SDL_Log("Window: size changed - one blank present so the GPU renderer's backbuffer is %dx%d before drawing", w, h);
        applyPresentMode();  // (the swapchain was re-made: the chosen present mode again)
    }
    if (doSkip) {
        skipFrames_ = 2;  // the main loop draws nothing for these frames; the renderer re-makes its backbuffer at its next present
        SDL_Log("Window: size changed - no blank present, the next %d frames are not drawn", skipFrames_);
    }
}

// The swapchain's present mode: Settings::presentMode (auto | vsync | immediate) or D2K_PRESENT_MODE (vsync | mailbox |
// immediate; wins). Auto leaves what the renderer chose for the VSync setting (vsync). Called after SDL_SetRenderVSync and
// again whenever the swapchain may have been re-made (a window size change). Immediate = the frame cap paces the frames.
void App::applyPresentMode() {
    SDL_GPUDevice* dev = render3d::gpuDeviceOf(renderer_);
    if (!dev || hdrExtended_) return;
    std::string pm = settings_.presentMode;
    if (const char* e = std::getenv("D2K_PRESENT_MODE"); e && *e) pm = e;
    if (pm != "vsync" && pm != "mailbox" && pm != "immediate") {
        // (the renderer's own choice for the VSync state in effect: with VSync off it is mailbox where there is one)
        int on = 0;
        const bool vs = !SDL_GetRenderVSync(renderer_, &on) || on != SDL_RENDERER_VSYNC_DISABLED;
        presentModeName_ = std::string(rendererPresentMode(vs, SDL_WindowSupportsGPUPresentMode(dev, window_, SDL_GPU_PRESENTMODE_MAILBOX),
                                                           SDL_WindowSupportsGPUPresentMode(dev, window_, SDL_GPU_PRESENTMODE_IMMEDIATE))) +
                           " (renderer default)";
        updateWatchdogInfo();
        return;
    }
    const SDL_GPUPresentMode m = pm == "mailbox" ? SDL_GPU_PRESENTMODE_MAILBOX : pm == "immediate" ? SDL_GPU_PRESENTMODE_IMMEDIATE : SDL_GPU_PRESENTMODE_VSYNC;
    render3d::gpuBreadcrumb("SDL_SetGPUSwapchainParameters (present mode)");
    const bool ok = SDL_WindowSupportsGPUPresentMode(dev, window_, m) && SDL_SetGPUSwapchainParameters(dev, window_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, m);
    SDL_Log("Present mode %s: %s", pm.c_str(), ok ? "set" : SDL_GetError());
    presentModeName_ = ok ? pm : "vsync (" + pm + " unavailable)";
    if (ok && m != SDL_GPU_PRESENTMODE_VSYNC) vsync_ = false;  // the display no longer paces the presents: the frame cap does
    updateWatchdogInfo();
}

// Settings::fullscreenScale: in fullscreen the whole drawing is at that share of the output's pixels and scaled up with
// linear filtering (an SDL logical presentation: every texture / render target the game makes follows the smaller size).
// Checked every frame: the output size changes a moment after a fullscreen switch.
void App::applyRenderScale() {
    if (!window_ || !renderer_ || kDevicePlatform) return;
    // (+ Render: Half where SDL keeps the window in real pixels - Windows / X11: platform/draw_scale.hpp; GitHub #7)
    const bool full = settings_.fullscreen && persist_ && window_mode::isFullscreen(window_);
    float want = drawScale(settings_.fullscreenScale, full, !renderFull_ && persist_, SDL_GetWindowPixelDensity(window_),
                           SDL_GetWindowDisplayScale(window_));
    if (const char* f = std::getenv("D2K_FORCE_RENDER_SCALE")) want = std::clamp(float(std::atof(f)) / 100.0f, 0.25f, 1.0f);  // tests
    int ow = 0, oh = 0;
    SDL_GetRenderOutputSize(renderer_, &ow, &oh);
    if (want == appliedScale_ && ow == appliedOutW_ && oh == appliedOutH_) return;
    appliedOutW_ = ow;
    appliedOutH_ = oh;
    if (want != appliedScale_) SDL_Log("Render scale %.0f%% (was %.0f%%), drawable %dx%d", double(want * 100), double(appliedScale_ * 100), ow, oh);
    appliedScale_ = want;
    renderScaleFactor() = want;
    if (want >= 1.0f) {
        SDL_SetRenderLogicalPresentation(renderer_, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    } else {
        const int lw = std::max(1, int(std::lround(float(ow) * want))), lh = std::max(1, int(std::lround(float(oh) * want)));
        if (!SDL_SetRenderLogicalPresentation(renderer_, lw, lh, SDL_LOGICAL_PRESENTATION_STRETCH)) {
            SDL_Log("Render scale: logical presentation failed (%s) - full resolution", SDL_GetError());
            renderScaleFactor() = appliedScale_ = 1.0f;
            SDL_SetRenderLogicalPresentation(renderer_, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
        } else {
            int cw = 0, ch = 0;
            SDL_GetCurrentRenderOutputSize(renderer_, &cw, &ch);
            SDL_Log("Render scale: drawing %dx%d (renderer reports %dx%d), scaled up to %dx%d", lw, lh, cw, ch, ow, oh);
        }
    }
}

void App::setFullscreen(bool on) {
    settings_.fullscreen = on;
    if (window_) window_mode::setFullscreen(window_, on);
    persistSettings();
}

bool App::handleFullscreenShortcut(const SDL_Event& e) {
    if constexpr (kDevicePlatform) {
        return false;  // iPad / Android: always full screen, no shortcut
    } else {
#ifdef __APPLE__
        // The window went in / out of fullscreen by SDL's Window menu (Ctrl+Cmd+F), the green button or our own
        // call: the setting follows, so it is saved and the Options toggle shows it.
        if (e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN || e.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN) {
            macFsEventSeen_ = true;
            const bool on = e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN;
            if (settings_.fullscreen != on) {
                settings_.fullscreen = on;
                persistSettings();
            }
            return false;
        }
#endif
        if (e.type != SDL_EVENT_KEY_DOWN && e.type != SDL_EVENT_KEY_UP) return false;
        const SDL_Keymod mod = e.key.mod;
        const bool enter = e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER;
        const bool altEnter = enter && (mod & SDL_KMOD_ALT) && !(mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_SHIFT));
#ifdef __APPLE__
        const bool ctrlCmdF = e.key.key == SDLK_F && (mod & SDL_KMOD_CTRL) && (mod & SDL_KMOD_GUI) &&
                              !(mod & (SDL_KMOD_ALT | SDL_KMOD_SHIFT));
#else
        const bool ctrlCmdF = false;
#endif
        if (!altEnter && !ctrlCmdF) return false;
        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
            // Ctrl+Cmd+F is also SDL's Window menu shortcut on macOS: when the menu took it, its fullscreen event
            // comes in the same batch - applied after the batch only when none came (no double toggle).
            if (ctrlCmdF) macFsRequest_ = true;
            else setFullscreen(!settings_.fullscreen);
        }
        return true;  // the release (and repeats) too: no game hotkey sees the shortcut
    }
}

void App::finishFullscreenShortcut() {
    if (macFsRequest_ && !macFsEventSeen_) setFullscreen(!settings_.fullscreen);
    macFsRequest_ = macFsEventSeen_ = false;
}

// --- networked multiplayer (docs/multiplayer.md Phase B) ------------------------------------

bool App::netConnectStart(std::string& error) {
    const auto rules = mpRulesInfo(dataDir_);
    if (opt_.mpHost) {
        // The command-line host: a lobby that starts by itself once --players N are here (joiners are ready at once).
        net::LobbySettings set = lobbySettingsFrom(opt_, settings_, dataDir_);
        net::LobbyPlayer me;
        me.maxMapSide = supportedMapSide(settings_.threeD());
        if (opt_.mpLoad.empty() && set.mode != net::LobbyMode::CoopCampaign && set.mapSide > me.maxMapSide) {
            const auto info = formats::inspectMap(formats::findDataMap(dataDir_, set.map), false);
            const auto limits = mapLimits(settings_.threeD());
            error = mapRefusalText(game::mapRefusal(info.width, info.height, limits), info.width, info.height, limits);
            return false;
        }
        me.name = !opt_.mpName.empty() ? opt_.mpName : settings_.playerName.empty() ? std::string("Host") : settings_.playerName;
        me.house = settings_.skirmishHouse;
        me.color = settings_.skirmishColour & 7;
        me.customRgb = std::uint32_t(settings_.customColour);
        netConnect_ = hostFromOptions(opt_, settings_, set, me, rules, error);
        if (netConnect_) {
            netConnect_->attachContent(dataDir_);
            net::LobbyHost& lh = *netConnect_->lobbyHost();
            if (!opt_.mpLoad.empty() && !netConnect_->hostLoad(opt_.mpLoad, error)) {
                netConnect_.reset();
                error = "cannot load " + opt_.mpLoad + ": " + error;
                return false;
            }
            for (int a = 0; a < opt_.skirmishAi && opt_.mpLoad.empty(); ++a) lh.addComputer();
            lh.autoStart = std::clamp(opt_.mpPlayers, 2, 8);
            lh.autoSeed = opt_.seed ? opt_.seed : static_cast<std::uint32_t>(std::time(nullptr) ^ (SDL_GetTicks() << 8));
            lh.autoDataHash = mpDataHash(dataDir_, net::startFromLobby(lh.state(), 1));
        }
    } else {
        const std::string name = !opt_.mpName.empty() ? opt_.mpName : settings_.playerName.empty() ? std::string("Player") : settings_.playerName;
        netConnect_ = joinFromOptions(opt_, settings_, name, rules, SDL_GetTicks(), error);
        if (netConnect_) {
            netConnect_->attachContent(dataDir_);
            netConnect_->lobbyClient()->mine().maxMapSide = supportedMapSide(settings_.threeD());
            netConnect_->lobbyClient()->autoReady = true;
        }
    }
    if (netConnect_)
        for (const std::string& l : netConnect_->statusLines()) SDL_Log("Multiplayer: %s", l.c_str());
    return netConnect_ != nullptr;
}

void App::netConnectFrame() {
    const std::uint64_t now = SDL_GetTicks();
    netConnect_->poll(now);
    auto giveUp = [&](const std::string& why) {
        SDL_Log("Multiplayer: %s", why.c_str());
        netConnect_.reset();
        menu_->open(MenuPage::Main);
        menu_->showNotice(why);
    };
    if (netConnect_->failed()) return giveUp(trNet(netConnect_->error()));
    if (netConnect_->started()) {
        const game::MpStart mp = netConnect_->start();
        if (!netConnect_->isHost() && mpDataHash(dataDir_, mp) != mp.dataHash) {
            const std::string why = "Map / data mismatch: " + gameStartOf(mp).map + " or its mission file differs from the host's";
            netConnect_->abort(why);
            return giveUp(render::trf("Map / data mismatch: %s or its mission file differs from the host's",
                                      gameStartOf(mp).map.c_str()));
        }
        GameStart gs = gameStartOf(mp);
        if (netConnect_->isHost() && !netConnect_->lobbyContentOverlay().empty() && !netConnect_->lobby().set.loading())
            gs.contentOverlay = netConnect_->lobbyContentOverlay();
        gs.mpSavePath = netConnect_->savePath();  // a resumed save: this machine's copy
        if (menu_) menu_->fillCoopBriefing(gs);  // the mission's briefing + co-op note for the in-game Mission briefing
        if (!startGame(gs)) {
            if (netConnect_) {
                if (!netConnect_->isHost()) netConnect_->abort("could not start: " + startError_);
                giveUp(render::trf("Could not start the network game: %s", saveErrorText(startError_).c_str()));
            }
        }
        return;
    }
    static std::vector<std::string> lastLines;
    const auto lines = netConnect_->statusLines();
    if (lines != lastLines) {
        for (std::size_t i = 0; i < lines.size(); ++i)
            if (i >= lastLines.size() || lines[i] != lastLines[i]) SDL_Log("Multiplayer: %s", lines[i].c_str());
        lastLines = lines;
    }
    int w = 0, h = 0;
    d2k::platform::currentRenderOutputSize(renderer_, &w, &h);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);
    ui_->gradient({0, 0, float(w), float(h)}, Colour{26, 18, 10, 255}, Colour{0, 0, 0, 255});
    const float s = h >= 1100 ? 2.f : 1.f;
    float y = h * 0.3f;
    ui_->text(render::tr("Multiplayer (LAN / IP)"), w / 2.0f, y, theme::kTitle, 2 * s, Align::Centre);
    y += ui_->textHeight(2 * s) + 16 * s;
    for (const std::string& l : lines) {
        ui_->text(l, w / 2.0f, y, theme::kDim, s, Align::Centre);
        y += ui_->textHeight(s) + 6 * s;
    }
}

int App::runMpHeadlessMode() {
    const std::string dir = toolDataDir();
    if (dir.empty()) {
        std::printf("MP-RESULT status=error error=\"no Dune 2000 data folder found (use --data DIR)\"\n");
        return 1;
    }
    applyLanguage(settings_, dir, opt_.ps1Image, appMoviesDir(opt_.gameDataRoot));
    Settings lobby;  // headless: the default lobby values (reproducible), --mp-rules / --seed on top
    lobby.dataDir = dir;
    // D2K_MP_REPORT_DIR: where a desync report goes (tests keep it out of the user folder).
    const char* rd = std::getenv("D2K_MP_REPORT_DIR");
    return runMpHeadless(opt_, lobby, dir, rd && *rd ? std::string(rd) : prefPath() + "desync");
}

// --replay FILE --replay-verify: plays the replay headless from its start and compares every recorded sync hash
// and the final one (docs/multiplayer.md "Replays"). Prints REPLAY-RESULT; 0 = reproduced.
int App::runReplayVerify() {
    const std::string dir = toolDataDir();
    auto fail = [](const std::string& why) {
        std::printf("REPLAY-RESULT status=error error=\"%s\"\n", why.c_str());
        std::fflush(stdout);
        return 1;
    };
    if (dir.empty()) return fail("no Dune 2000 data folder found (use --data DIR)");
    try {
        // A desync report folder (net_session.cpp writeDesyncReport: start.bin + orders.bin + info.txt): replay the
        // game from its start and orders up to the report's tick and print worldSyncHash every 100 ticks, so two
        // machines (or two builds) can be compared tick by tick (docs/multiplayer.md "Desync detection").
        if (std::filesystem::is_directory(opt_.replay)) {
            const std::filesystem::path d(opt_.replay);
            auto slurp = [&](const char* name) {
                std::ifstream f(d / name, std::ios::binary);
                if (!f) throw std::runtime_error(std::string("missing ") + name);
                return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f), {});
            };
            game::Replay r;
            r.start = game::decodeStart(slurp("start.bin"));
            r.orders = game::decodeOrders(slurp("orders.bin"));
            std::uint32_t until = 0;
            {
                std::ifstream info(d / "info.txt");
                std::string line;
                while (std::getline(info, line))
                    if (line.rfind("tick: ", 0) == 0) until = static_cast<std::uint32_t>(std::stoul(line.substr(6)));
            }
            if (until == 0 && !r.orders.empty()) until = r.orders.back().tick;
            if (std::getenv("D2K_DESYNC_LIST"))
                for (const auto& o : r.orders)
                    std::printf("ORDER tick=%u side=%d player=%d seq=%u type=%d unit=%d x=%d y=%d\n", o.tick, int(o.side),
                                int(o.player), o.seq, int(o.order.kind), int(o.order.unitIndex), int(o.order.x), int(o.order.y));
            r.endTick = until;
            GameStart st = gameStartOf(r.start);
            const GameData g = loadGameData(dir, st);
            auto w = makeMpWorld(g, r.start);
            game::ReplayPlayer player(r);
            // world.bin = this peer's saveWorldState at the snapshot tick: compare it with the replay's world there.
            std::uint32_t snapTick = 0;
            {
                std::ifstream info(d / "info.txt");
                std::string line;
                while (std::getline(info, line))
                    if (auto p = line.find("saveWorldState at tick "); p != std::string::npos)
                        snapTick = static_cast<std::uint32_t>(std::stoul(line.substr(p + 23)));
            }
            std::vector<std::uint8_t> snap;
            if (snapTick > 0) snap = slurp("world.bin");
            // D2K_DESYNC_SELECT="tick:side" (check): at that tick select the side's first live unit locally, as a
            // player clicking it would (Unit::selected is per-peer presentation): the hashes must not change.
            int selTick = -1, selSide = -1;
            if (const char* e = std::getenv("D2K_DESYNC_SELECT")) std::sscanf(e, "%d:%d", &selTick, &selSide);
            // D2K_DESYNC_MOTION=1 (check): run Smooth unit motion's draw-time apply / restore around every tick, as a
            // drawing peer does (render/motion.*): the hashes must not change.
            const bool motionCheck = std::getenv("D2K_DESYNC_MOTION") != nullptr;
            render::MotionInterpolator motion;
            while (!player.done(*w)) {
                if (motionCheck) motion.beforeTick(*w);
                player.step(*w);
                if (motionCheck)
                    for (float a : {0.25f, 0.5f, 0.75f}) {
                        motion.apply(*w, a, 1.0f / 60, nullptr, true);
                        motion.applyDrawn(*w);
                        motion.restoreDrawn(*w);
                        motion.restore(*w);
                    }
                if (selSide >= 0 && selSide < game::kMaxSides && int(w->gameTicks()) >= selTick) {
                    auto& s = w->sides()[std::size_t(selSide)];
                    for (int i = s.firstUnit; i != -1; i = s.nextObject(i))
                        if (s.units[std::size_t(i)].state != game::UnitState::Dead) {
                            s.units[std::size_t(i)].selected = true;
                            break;
                        }
                }
                if (snapTick > 0 && w->gameTicks() == snapTick) {
                    const auto mine = game::saveWorldState(*w);
                    std::size_t first = 0, diffs = 0;
                    for (std::size_t i = 0; i < std::min(mine.size(), snap.size()); ++i)
                        if (mine[i] != snap[i] && diffs++ == 0) first = i;
                    std::printf("DESYNC-REPLAY snapshot tick=%u sizes %zu/%zu differing bytes=%zu first=%zu\n", snapTick,
                                mine.size(), snap.size(), diffs, first);
                    for (std::size_t i = 0, n = 0; i < std::min(mine.size(), snap.size()) && n < 12; ++i)
                        if (mine[i] != snap[i]) {
                            std::printf("  byte %zu: replay %02x report %02x\n", i, mine[i], snap[i]);
                            ++n;
                        }
                    auto other = makeMpWorld(g, r.start);
                    game::loadWorldState(*other, snap);
                    std::printf("DESYNC-REPLAY snapshot sync hash: report %016llx replay %016llx\n",
                                static_cast<unsigned long long>(game::worldSyncHash(*other)),
                                static_cast<unsigned long long>(game::worldSyncHash(*w)));
                }
                static const int every = std::getenv("D2K_DESYNC_EVERY") ? std::atoi(std::getenv("D2K_DESYNC_EVERY")) : 100;
                static const int dumpAt = std::getenv("D2K_DESYNC_DUMP") ? std::atoi(std::getenv("D2K_DESYNC_DUMP")) : -1;
                if (int(w->gameTicks()) == dumpAt)
                    if (const char* out = std::getenv("D2K_DESYNC_SAVE")) {
                        const auto bytes = game::saveWorldState(*w);
                        std::ofstream(out, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
                    }
                if (int(w->gameTicks()) == dumpAt)  // every live unit / building, for diffing two builds
                    for (int sd = 0; sd < game::kMaxSides; ++sd) {
                        const auto& s = w->sides()[std::size_t(sd)];
                        for (int i = s.firstUnit; i != -1; i = s.nextObject(i)) {
                            const auto& u = s.units[std::size_t(i)];
                            std::printf("U %d %d type=%d st=%d pos=%d,%d face=%d tur=%d hp=%d tgt=%d,%d anim=%d flags=%x steps=%d route=%zu:",
                                        sd, i, int(u.type), int(u.state), u.posX, u.posY, int(u.facing), int(u.facingTurret),
                                        int(u.health), int(u.targetX), int(u.targetY), int(u.animType), unsigned(u.flags),
                                        int(u.routeSteps), u.routeX.size());
                            for (std::size_t k = 0; k < u.routeX.size(); ++k) std::printf(" %d,%d", int(u.routeX[k]), int(u.routeY[k]));
                            std::printf("\n");
                        }
                        for (int i = s.firstBuilding; i != -1; i = s.nextObject(i)) {
                            const auto& b = s.buildings[std::size_t(i)];
                            std::printf("B %d %d type=%d hp=%d\n", sd, i, int(b.type), int(b.health));
                        }
                        std::printf("S %d credits=%d\n", sd, int(s.cash + s.spice));
                    }
                if (int(w->gameTicks()) % every == 0)
                    std::printf("DESYNC-REPLAY tick=%u hash=%016llx\n", w->gameTicks(),
                                static_cast<unsigned long long>(game::worldSyncHash(*w)));
            }
            std::printf("DESYNC-REPLAY done ticks=%u orders=%zu\n", w->gameTicks(), r.orders.size());
            std::fflush(stdout);
            return 0;
        }
        const game::Replay r = readReplayFile(opt_.replay);
        GameStart st = gameStartOf(r.start);
        const GameData g = loadGameData(dir, st);
        auto w = makeMpWorld(g, r.start);
        if (!r.startWorld.empty()) game::loadWorldState(*w, r.startWorld, r.startWorldVersion);
        const game::ReplayCheck c = game::verifyReplay(*w, r);
        std::printf("REPLAY-RESULT status=%s ticks=%u hash=%016llx recorded=%016llx checks=%d mismatches=%d first_mismatch=%u orders=%zu\n",
                    c.ok ? "ok" : "mismatch", c.ticks, static_cast<unsigned long long>(c.finalHash), static_cast<unsigned long long>(r.endHash),
                    c.checks, c.mismatches, c.firstMismatch, r.orders.size());
        std::fflush(stdout);
        return c.ok ? 0 : 2;
    } catch (const std::exception& e) {
        return fail(e.what());
    }
}

int App::runSimTest() {
    const std::string dir = toolDataDir();
    if (dir.empty()) {
        SDL_Log("Failed to load game data: no Dune 2000 data folder found (use --data DIR)");
        return 1;
    }
    applyLanguage(settings_, dir, opt_.ps1Image, appMoviesDir(opt_.gameDataRoot));
    GameStart start;
    start.map = opt_.map;
    start.mapFile = opt_.mapFile;
    if (opt_.readyBases >= 0) start.readyBasesRule = opt_.readyBases;
    start.tileset = opt_.tileset;
    start.movement = opt_.movement;
    start.factoryQueuesRule = opt_.factoryQueues;
    start.imperialGuardRule = opt_.imperialGuard;
    start.yourHouse = opt_.yourHouse;  // "Your house" (--your-house): the save round trip plays with it
    if (opt_.cdRules >= 0) start.cdRules106Rule = opt_.cdRules == 1 && formats::dataIsCd100(dir) ? 1 : 0;
    if (opt_.mpSelftest) {  // --mp-selftest: a multiplayer map (default 4PLAY1), 2 humans + 1 AI
        if (start.map == Options::kDefaultMap) start.map = "4PLAY1.MAP";
        start.skirmish = true;
        start.sk.aiPlayers = 1;
        start.sk.techLevel = 7;
        start.sk.crates = true;
        Settings host;  // defaults, never this machine's settings.ini
        host.rallyPoints = true;
        host.unlimitedOrders = true;
        start.mp = hotSeatStart(start, {0, 1}, host, 12345);
    }
    GameData g;
    try {
        g = loadGameData(dir, start);
    } catch (const std::exception& e) {
        SDL_Log("Failed to load game data: %s", e.what());
        return 1;
    }
    logMapSummary(g);
    if (opt_.mpSelftest) return platform::runMpSelfTest(g);
    if (opt_.balanceProbe) {  // --balance-probe (sim_test.hpp)
        ProbeOptions p;
        if (opt_.ticks > 0) p.ticks = opt_.ticks;
        p.pilot = opt_.pilot == "ai" ? ProbeOptions::Ai : opt_.pilot == "rush" ? ProbeOptions::Rush
                  : opt_.pilot == "hold" ? ProbeOptions::Hold : opt_.pilot == "build" ? ProbeOptions::Build : ProbeOptions::Idle;
        if (opt_.difficulty >= 0) p.difficulty = opt_.difficulty;
        p.seed = opt_.seed;
        p.pilotFrom = opt_.pilotFrom;
        p.assaultFrom = opt_.assaultFrom;
        p.strikeSide = opt_.strikeSide;
        p.strikeFrom = opt_.strikeFrom;
        p.buildLimit = opt_.buildLimit;
        return platform::runBalanceProbe(g, p);
    }
    return platform::runSimTest(g);
}

// --sound-test: where the speech of the active language comes from (platform/language.hpp).
int App::runSoundTest() {
    const std::string dir = toolDataDir();
    if (dir.empty()) {
        SDL_Log("No data folder");
        return 1;
    }
    applyLanguage(settings_, dir, opt_.ps1Image, appMoviesDir(opt_.gameDataRoot));
    SoundBank bank(dir);
    static const char* const kNames[] = {"BUTTON",          "S_LMG",          "S_GAMESAVED",   "H_MISSIONWON",  "O_MISSIONWON",
                                         "S_UNITREADY",     "H_BUILDREADY",   "O_LOWPOWER",    "S_UNDERATTACK", "H_WORMSIGN",
                                         "O_FRIGATEIN3",    "S_MISSIONFAILED", "S_MISSIONWON", "S_AT_INF_REP1", "S_AT_VEH_CON2"};
    int missing = 0;
    for (const char* n : kNames) {
        const std::string src = bank.sourceOf(n);
        missing += src.empty();
        SDL_Log("sound-test: %-16s -> %s", n, src.empty() ? "[missing]" : src.c_str());
    }
    // Every sample of the table: where each comes from.
    std::map<std::string, int> bySource;
    for (int id = 0;; ++id) {
        const std::string& n = bank.nameOf(id);
        if (n.empty()) break;
        std::string src = bank.sourceOf(n);
        if (const auto slash = src.find_last_of('/'); slash != std::string::npos) src.resize(slash);
        if (src.rfind("ps1:", 0) == 0) src = "the PS1 disc";
        ++bySource[src.empty() ? "[missing]" : src];
    }
    for (const auto& [src, count] : bySource) SDL_Log("sound-test: %4d samples from %s", count, src.c_str());
    return missing ? 1 : 0;
}

bool App::initVideo() {
    if constexpr (kTouchPlatform) {
        SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");     // a connected mouse stays a mouse
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1");     // menus take taps as clicks
        SDL_SetHint(SDL_HINT_AUDIO_CATEGORY, "soloambient");
        SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");  // first swipe only shows the bar
        // Landscape only (iOS: Info.plist). Android: SDLActivity ignores the manifest's screenOrientation and
        // allows any rotation for a resizable window unless this hint names the orientations.
        SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
        SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");  // Back = Escape (the event loop), not "close the app"
    }
    if constexpr (kTVOS) {
        // Apple TV (docs/tvos.md): the Siri Remote is a gamepad (touch surface = left stick, click = A, Menu = B;
        // platform/gamepad.cpp maps Play/Pause to Start), like a paired controller. Controller input generates no UIKit
        // events (so Menu / B never leave the app mid-game); updateTvMenuButton() allows them at the main menu only,
        // where the Menu button goes to the Home screen as tvOS expects.
        SDL_SetHint(SDL_HINT_TV_REMOTE_AS_JOYSTICK, "1");
        SDL_SetHint(SDL_HINT_APPLE_TV_CONTROLLER_UI_EVENTS, "0");
        SDL_SetHint(SDL_HINT_APPLE_TV_REMOTE_ALLOW_ROTATION, "0");
        SDL_SetHint(SDL_HINT_AUDIO_CATEGORY, "soloambient");
    }
#if defined(__linux__) && !defined(__ANDROID__)
    // Linux desktops: the Wayland app_id / X11 WM_CLASS match the desktop entry (com.opend2k.OpenD2K.desktop,
    // packaging/flatpak), so the window gets the app's icon and name in the task bar (docs/flathub.md).
    SDL_SetAppMetadata("OpenD2K", D2K_VERSION, "com.opend2k.OpenD2K");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    // Gamepads (platform/gamepad.hpp): normal runs and scripted gamepad tests (one-frame runs stay without devices).
    // (The scripted runs' window is hidden and never focused: SDL would drop the button presses.)
    if (!opt_.gamepadScripts.empty()) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if ((persist_ || !opt_.gamepadScripts.empty()) && !SDL_InitSubSystem(SDL_INIT_GAMEPAD))
        SDL_Log("Gamepad support unavailable: %s", SDL_GetError());
    decideSafeMode();  // (may window the start and drop 3D / HDR output / a forced Graphics API; writes the start marker)
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE;
    if (settings_.fullscreen && persist_) flags |= SDL_WINDOW_FULLSCREEN;
    // One-frame / recording runs (--screenshot, --record, --smoke, --menu-screenshot, --simtest):
    // a hidden window - nothing appears on the screen, no focus, no stray input.
    // (Apple TV / iPad: the app's only window; hidden it gets no drawable and a one-frame run reads back black.)
    if (!persist_ && !kDevicePlatform) flags |= SDL_WINDOW_HIDDEN;
    // D2K_TEST_MINIMIZED=1 (tests): started minimised, as from a shortcut with "Run: Minimized" (no swapchain can be made yet).
    if (std::getenv("D2K_TEST_MINIMIZED")) flags = (flags & ~SDL_WindowFlags(SDL_WINDOW_HIDDEN)) | SDL_WINDOW_MINIMIZED;
    if constexpr (kDevicePlatform) flags |= SDL_WINDOW_FULLSCREEN | SDL_WINDOW_BORDERLESS;
    // Settings "Render resolution": Full = the display's real pixels (Retina), Half = points.
    // Everything draws in output pixels; mouse events are converted (platform/pointer.hpp).
    renderFull_ = settings_.fullPixelDensity();
    if (renderFull_) flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
    setRenderFullActive(renderFull_);
    const int winW = opt_.windowW > 0 ? opt_.windowW : 1280, winH = opt_.windowH > 0 ? opt_.windowH : 800;
    // HDR / EDR output (Settings::hdrOutput, render/hdr.hpp): only for a game that starts in
    // Enhanced / 3D (Original stays untouched). The window starts one pixel short and windowed, so
    // the GPU renderer re-creates its backbuffer - in the swapchain's new half-float format - at
    // the first present (it does that when the swapchain size changes).
    // (Direct3D 12 - the Graphics API setting or SDL_GPU_DRIVER: no extended-range output; its start-up
    // sequence - a window one pixel short, then resized - crashes there. render3d::gpuHdrOk.)
    const char* envDrv = std::getenv("SDL_GPU_DRIVER");
    // (Auto = Vulkan first on Windows - render3d/gpu.cpp - so only an explicit choice / the safe mode's switch.)
    const bool d3d12Wanted = envDrv ? std::strcmp(envDrv, "direct3d12") == 0
                                    : safeDriver_ == "direct3d12" || (persist_ && settings_.gpuDriver == "direct3d12");
    // (A hidden window - one-frame runs: screenshots, tests - never acquires a swapchain image, so the GPU
    // renderer's backbuffer would keep the one-pixel-short size while the output reports the full size:
    // viewport / scissor past the backbuffer, SDL asserts, Vulkan loses the device. Nothing to show there.)
    const bool wantHdr = !kDevicePlatform && settings_.hdrOutput && settings_.enhanced() && !d3d12Wanted &&
                         !(flags & SDL_WINDOW_HIDDEN);
    const bool startFull = (flags & SDL_WINDOW_FULLSCREEN) != 0;
    // Windows: always created windowed; the fullscreen follows once the renderer exists and the GPU is known
    // (window_mode.hpp: an AMD GPU gets the emulated style; issues #3 / #7). D2K_FULLSCREEN_AT_CREATE=1: as before.
    bool laterFull = wantHdr;
#ifdef _WIN32
    if (!std::getenv("D2K_FULLSCREEN_AT_CREATE")) laterFull = true;
#endif
    if (laterFull) flags &= ~SDL_WindowFlags(SDL_WINDOW_FULLSCREEN);
    // Windows: Options > Graphics > Graphics API (Settings::gpuDriver) for this start; the SDL_GPU_DRIVER
    // environment variable still wins. Auto = Vulkan first, then Direct3D 12 (render3d/gpu.cpp).
#ifdef _WIN32
    if (!std::getenv("SDL_GPU_DRIVER")) {
        // Direct3D 11 = SDL's plain renderer (no GPU device: 2D only, the 3D mode falls back to Enhanced): the way out
        // for a PC where neither Vulkan nor Direct3D 12 works (render3d/gpu.cpp does not make a GPU renderer when
        // a render driver is named).
        const std::string wantDrv = !safeDriver_.empty() ? safeDriver_ : persist_ ? settings_.gpuDriver : std::string("auto");
        if (wantDrv == "direct3d11") SDL_SetHint(SDL_HINT_RENDER_DRIVER, "direct3d11");
        else if (wantDrv != "auto") SDL_SetHint(SDL_HINT_GPU_DRIVER, wantDrv.c_str());
    }
#endif
    // AMD test build 4: the patched SDL's Vulkan choices (cmake/patches/sdl-vulkan-fse-disallowed.patch) are read from the
    // environment at device creation; a variable the user set wins. auto = disallow exclusive fullscreen (needs the extension).
    {
        const std::string& fse = settings_.vkExclusiveFullscreen;
        SDL_setenv_unsafe("D2K_VK_FSE", fse == "allow" ? "allow" : fse == "default" ? "default" : "disallowed", 0);
        if (settings_.vkMinImages == "2" || settings_.vkMinImages == "3") SDL_setenv_unsafe("D2K_VK_MIN_IMAGES", settings_.vkMinImages.c_str(), 0);
    }
    // The SDL GPU renderer when available: the 3D mode shares its device (render3d/gpu.hpp).
    if (!render3d::createWindowAndRenderer(D2K_APP_TITLE, winW, wantHdr ? winH - 1 : winH, flags, &window_, &renderer_)) {
        SDL_Log("Window creation failed: %s", SDL_GetError());
        SDL_Quit();
        return false;
    }
    SDL_GetWindowSizeInPixels(window_, &backbufferW_, &backbufferH_);  // (the GPU renderer made its backbuffer at this size)
    // Low-memory devices without BC texture formats: model textures at most 1024 texels (render3d/gpu.hpp).
    if (SDL_GPUDevice* dev = render3d::gpuDeviceOf(renderer_))
        setDeviceGpu(SDL_GetStringProperty(SDL_GetGPUDeviceProperties(dev), SDL_PROP_GPU_DEVICE_NAME_STRING, ""));
    const DeviceTier tier = deviceTier();
    // (All of them: at full size they are 1.8 GB, and an iPhone 12 Pro Max with 6 GB ends the game, 2026-12-23. 512 with 4 GB.)
    if (kDevicePlatform) render3d::setModelTextureLimit(SDL_GetSystemRAM() < 4500 ? 512 : 1024);
    // The class by graphics chip: a new player's defaults, and once a preset saved before 0.0.8 (a Custom mix stays).
    if (((kDevicePlatform && persist_) || testDevice()) && tier == DeviceTier::Basic && settings_.deviceProfile != "basic") {
        const bool moved = settings_.moveToBasicProfile();
        SDL_Log("Device %s: small graphics chip, basic profile (%s)", deviceModel().c_str(),
                moved ? "the preset's lighter settings" : "the player's own settings kept");
    }
    if (!opt_.gpuProbe.empty() || !opt_.gpuProbeDump.empty()) {  // diagnostics (render3d/gpu_probe.hpp): run and quit
        auto inAppDir = [](std::string p) {  // Apple TV / iPad: a relative name is in the app's own folder (docs/tvos.md)
            if (kDevicePlatform && std::filesystem::path(p).is_relative() && !prefPath().empty())
                p = (std::filesystem::path(prefPath()) / p).string();
            return p;
        };
        if (!opt_.gpuProbeDump.empty()) render3d::dumpBuiltinMsl(inAppDir(opt_.gpuProbeDump));
        if (!opt_.gpuProbe.empty()) render3d::runGpuProbe(render3d::gpuDeviceOf(renderer_), inAppDir(opt_.gpuProbe));
        return false;
    }
    SDL_SetWindowMinimumSize(window_, std::min(800, winW), std::min(500, winH - 1));
    {
        SDL_GPUDevice* dev = render3d::gpuDeviceOf(renderer_);
        setActiveGpuDriver(dev ? SDL_GetGPUDeviceDriver(dev) : SDL_GetRendererName(renderer_));  // (the Graphics API row's label)
        window_mode::setStyle(window_mode::resolveStyle(settings_.fullscreenStyle, render3d::gpuIsAmd()));
        render3d::gpuResolveSync3d(settings_.gpuSync3d, dev);
        {   // gap auto = 0 with FSE disallowed (the fix); with allow / default on Windows + AMD the test-build-3 workaround (1) is back
            std::string gapSetting = settings_.fullscreenGap;
            const char* fseNow = std::getenv("D2K_VK_FSE");
#ifdef _WIN32
            if (gapSetting == "auto" && render3d::gpuIsAmd() && fseNow && (std::strcmp(fseNow, "allow") == 0 || std::strcmp(fseNow, "default") == 0))
                gapSetting = "1";
#endif
            window_mode::setGap(window_mode::resolveGap(gapSetting, render3d::gpuIsAmd()));
        }
        window_mode::setTopmost(window_mode::resolveTopmost(settings_.fullscreenTopmost));
        {
            std::string ub = settings_.uploadBands;
            if (const char* e = std::getenv("D2K_UPLOAD_BANDS"); e && *e) ub = e;
            const bool d3d11 = !dev && SDL_GetRendererName(renderer_) && std::strcmp(SDL_GetRendererName(renderer_), "direct3d11") == 0;
            render::uploadBandsAlways() = ub == "on" || ub == "1" || (ub != "off" && ub != "0" && d3d11);
        }
        render3d::gpuResolveMsaaAmdD3d12(settings_.msaaAmdD3d12, dev);
        {
            const char* fseEnv = std::getenv("D2K_VK_FSE");
            const char* imgEnv = std::getenv("D2K_VK_MIN_IMAGES");
            SDL_Log("AMD test switches: amd=%d driver=%s vkExclusiveFullscreen=%s (D2K_VK_FSE=%s; SDL's own log line says what the "
                    "swapchain got) vkMinImages=%s (D2K_VK_MIN_IMAGES=%s) fullscreenGap=%s (effective %d) fullscreenTopmost=%s (effective %s) "
                    "fullscreenStyle=%s (effective %s) resizeFlush=%s presentMode=%s gpuSync3d=%s (effective %s) msaaAmdD3d12=%s (effective %s) "
                    "uploadBands=%s (effective %s) gpuDriver=%s",
                    render3d::gpuIsAmd() ? 1 : 0, dev ? SDL_GetGPUDeviceDriver(dev) : "(renderer)", settings_.vkExclusiveFullscreen.c_str(),
                    fseEnv ? fseEnv : "-", settings_.vkMinImages.c_str(), imgEnv ? imgEnv : "-", settings_.fullscreenGap.c_str(),
                    window_mode::gap(), settings_.fullscreenTopmost.c_str(), window_mode::topmost() ? "on" : "off",
                    settings_.fullscreenStyle.c_str(), window_mode::styleName(window_mode::style()), settings_.resizeFlush.c_str(),
                    settings_.presentMode.c_str(), settings_.gpuSync3d.c_str(), render3d::gpuSync3dFence() ? "fence" : "off",
                    settings_.msaaAmdD3d12.c_str(), render3d::gpuForceMsaa1() ? "off (1x)" : "on", settings_.uploadBands.c_str(),
                    render::uploadBandsAlways() ? "on" : "off", settings_.gpuDriver.c_str());
        }
        window_mode::logWindowState(window_, "created");
    }
    if (markerActive_) startMarker(true);  // (again: now with the Graphics API in use)
#if !defined(__APPLE__) && !defined(__ANDROID__)
    {  // The window icon (title bar, task bar; tools/make_icons.py). macOS / iOS / Android: the bundle's icon.
        static const unsigned char kIcon[] = {
#include "platform/app_icon_png.inc"
        };
        if (SDL_Surface* icon = SDL_LoadPNG_IO(SDL_IOFromConstMem(kIcon, sizeof kIcon), true)) {
            SDL_SetWindowIcon(window_, icon);
            SDL_DestroySurface(icon);
        }
    }
#endif
    // Render at the display refresh rate (Settings::vsync); smooth motion interpolates between model ticks.
    applySync();
    if (wantHdr) {
        hdrOut_ = std::make_unique<render::Hdr>(renderer_);
        hdrWanted_ = render3d::gpuHdrOk() && hdrOut_->available();
        // An SDR display (no EDR headroom, e.g. an external monitor without HDR): the extended-range
        // half-float swapchain would only cost compositing; SDR until the window is on an EDR display.
        hdrExtended_ = hdrWanted_ && edrDisplay(true) && setHdrSwapchain(true);
        if (!hdrWanted_) hdrOut_.reset();
        SDL_SetWindowSize(window_, winW, winH);
        hdrCheckFrames_ = hdrExtended_ ? 3 : 0;
    }
    if (startFull && !(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN)) window_mode::setFullscreen(window_, true);
    setHdrOutputStart(settings_.hdrOutput, hdrExtended_);
    updateHdrHeadroom(true);
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    applyRenderScale();
    if (stereoLayoutWanted() != Settings::Stereo::Off) {  // Stereo: the logical frame from the start (a game started from
                                                          // the command line lays itself out before the first frame)
        int w = 0, h = 0;
        outputDrawingSize(renderer_, w, h);
        logicalFrameOverride() = StereoOutput::frameSize(static_cast<StereoOutput::Layout>(stereoLayoutWanted()), w, h);
        stereoLayoutOverride() = static_cast<StereoOutput::Layout>(stereoLayoutWanted());
    }
    logRendererInfo(renderer_);
    {
        int ww = 0, wh = 0, ow = 0, oh = 0;
        SDL_GetWindowSize(window_, &ww, &wh);
        SDL_GetRenderOutputSize(renderer_, &ow, &oh);
        SDL_Log("Renderer: %s, window %dx%d points, output %dx%d pixels (render resolution %s)", SDL_GetRendererName(renderer_), ww,
                wh, ow, oh, renderFull_ ? "full" : "half");
    }
    ui_ = std::make_unique<Ui>(renderer_);
    menu_ = std::make_unique<Menu>(window_, renderer_, *ui_, settings_);
    menu_->userMapsFolder(userMapsDir(opt_.userMapsDir, persist_));
    forcedPixelsPerPoint() = opt_.phoneMenus;
    if (opt_.phoneMenus > 0) Menu::forcePhoneUi(opt_.phoneMenus, opt_.safeInsets.value_or(std::array<float, 4>{}));
    menu_->setPersistent(persist_);
    movies_ = std::make_unique<Movies>(renderer_, settings_);
    if (!opt_.gameDataRoot.empty()) movies_->setMoviesDirOverride(appMoviesDir(opt_.gameDataRoot));
    if (!opt_.ps1Image.empty()) movies_->setPs1Override(opt_.ps1Image);
    menu_->setMovies(movies_.get());
    menu_->gameDataRoot = opt_.gameDataRoot;
    touch_ = std::make_unique<TouchControls>(settings_);
    if (!opt_.padPreset.empty()) settings_.pad = padPreset(opt_.padPreset == "ps1" ? PadPreset::Ps1 : PadPreset::Default);
    gamepad_ = std::make_unique<Gamepad>(settings_);
    for (std::string script : opt_.gamepadScripts) {
        // Apple TV / iPad: a relative name is in the app's own folder (copied there with devicectl, docs/tvos.md).
        if (kDevicePlatform && std::filesystem::path(script).is_relative() && !prefPath().empty())
            script = (std::filesystem::path(prefPath()) / script).string();
        auto pad = std::make_unique<PadScript>();
        if (pad->load(script)) padScripts_.push_back(std::move(pad));
    }
    SDL_AddEventWatch(&App::appEventWatch, this);
    return true;
}

// Runs inside the event pump (iOS may give no more time after these events).
// VSync On / Off / Adaptive (Settings::vsync). Adaptive = late frames are shown at once (tearing)
// instead of waiting a whole refresh; the GPU renderer may not have it: then On.
// The swapchain composition (EDR output): HDR_EXTENDED_LINEAR or back to SDR, with the present mode
// the renderer chose for the vsync setting (SDL_SetRenderVSync re-sets the swapchain with SDR).
bool App::setHdrSwapchain(bool hdr) {
    SDL_GPUDevice* dev = render3d::gpuDeviceOf(renderer_);
    if (!dev) return false;
    const SDL_GPUSwapchainComposition c = hdr ? SDL_GPU_SWAPCHAINCOMPOSITION_HDR_EXTENDED_LINEAR : SDL_GPU_SWAPCHAINCOMPOSITION_SDR;
    if (!SDL_WindowSupportsGPUSwapchainComposition(dev, window_, c)) {
        SDL_Log("HDR output: the display has no extended range swapchain - SDR");
        return false;
    }
    int v = 1;
    SDL_GetRenderVSync(renderer_, &v);
    SDL_GPUPresentMode mode = SDL_GPU_PRESENTMODE_VSYNC;
    if (v == 0) {  // as the GPU renderer picks it
        mode = SDL_WindowSupportsGPUPresentMode(dev, window_, SDL_GPU_PRESENTMODE_IMMEDIATE) ? SDL_GPU_PRESENTMODE_IMMEDIATE
               : SDL_WindowSupportsGPUPresentMode(dev, window_, SDL_GPU_PRESENTMODE_MAILBOX) ? SDL_GPU_PRESENTMODE_MAILBOX
                                                                                             : SDL_GPU_PRESENTMODE_VSYNC;
    }
    if (!SDL_SetGPUSwapchainParameters(dev, window_, c, mode)) {
        SDL_Log("HDR output: swapchain change failed (%s) - SDR", SDL_GetError());
        return false;
    }
    return true;
}

// The window's display can show EDR (macOS: its potential headroom > 1; unknown elsewhere = yes).
// D2K_EDR=force / off overrides (measurements).
bool App::edrDisplay(bool log) {
    const char* e = std::getenv("D2K_EDR");
    if (e && std::strcmp(e, "force") == 0) return true;
    if (e && std::strcmp(e, "off") == 0) return false;
    const float h = potentialEdrHeadroom(window_);
    const SDL_DisplayID d = SDL_GetDisplayForWindow(window_);
#if !defined(__APPLE__)
    // Windows / Linux: an extended-range swapchain only while the desktop really runs in HDR (SDL's window property);
    // on an SDR desktop it brought nothing but a second swapchain format to recreate on every fullscreen switch (the
    // Vulkan crashes of issues #3 / #7).
    {
        const bool on = SDL_GetBooleanProperty(SDL_GetWindowProperties(window_), SDL_PROP_WINDOW_HDR_ENABLED_BOOLEAN, false);
        if (log) SDL_Log("HDR output: %s - the desktop is %s", SDL_GetDisplayName(d) ? SDL_GetDisplayName(d) : "?", on ? "in HDR mode" : "SDR (SDR swapchain)");
        return on;
    }
#endif
    if (log || h >= 0)
        SDL_Log("HDR output: %s - potential EDR headroom %.2f%s", SDL_GetDisplayName(d) ? SDL_GetDisplayName(d) : "?", double(h),
                h >= 0 && h <= 1.0f ? " (an SDR display: SDR swapchain)" : "");
    return h < 0 || h > 1.0f;
}

// The window moved to another display: the extended-range swapchain only where it can show EDR.
// To EDR: the GPU renderer re-creates its backbuffer in the swapchain's format only when the
// swapchain size changes, so a window is made one pixel shorter for a frame (as at the start);
// in fullscreen the swapchain stays SDR until the next start.
void App::retargetHdr() {
    if (!hdrWanted_ || !hdrOut_) return;
    const bool want = edrDisplay(false);
    if (want == hdrExtended_) return;
    if (!want) {
        setHdrSwapchain(false);
        hdrExtended_ = false;
        if (canvas_) SDL_DestroyTexture(canvas_);
        canvas_ = nullptr;
        render::setScreenTarget(nullptr);
        SDL_Log("HDR output: SDR display - SDR swapchain");
    } else {
        if (window_mode::isFullscreen(window_)) return;
        if (!setHdrSwapchain(true)) return;
        hdrExtended_ = true;
        hdrCheckFrames_ = 4;
        int w = 0, h = 0;
        SDL_GetWindowSize(window_, &w, &h);
        SDL_SetWindowSize(window_, w, h - 1);
        restoreHeight_ = h;
        SDL_Log("HDR output: EDR display - extended range again");
    }
    setHdrOutputStart(settings_.hdrOutput, hdrExtended_);
}

// The display adjustments of this frame (Options -> Display; Enhanced / 3D only - Original stays
// byte-identical): identity = none (an SDR frame is then drawn straight to the window, as before).
render::DisplayAdjust App::displayAdjust() const {
    if (!settings_.enhanced() || !settings_.displayAdjusted()) return {};
    return render::DisplayAdjust::fromSettings(settings_.brightness, settings_.contrast, settings_.gamma, settings_.saturation);
}

// The frame's target: the canvas (half float, sRGB-coded values; EDR: kept above 1) or the window.
// SDR uses the canvas only while a display adjustment is set (presentFrame applies it).
void App::beginFrame() {
    flushAfterResize();  // (a no-op unless the window's size changed; the main loop calls it before the render scale)
    frameResolved_ = false;
    canvasFrame_ = hdrExtended_;
    if (!canvasFrame_ && !displayAdjust().identity()) {
        if (!hdrOut_) hdrOut_ = std::make_unique<render::Hdr>(renderer_);
        canvasFrame_ = hdrOut_->available();
    }
    if (!canvasFrame_) {
        if (canvas_) {  // the adjustments were reset (SDR): back to drawing straight to the window
            SDL_DestroyTexture(canvas_);
            canvas_ = nullptr;
        }
        render::setScreenTarget(nullptr);
        beginStereo();
        return;
    }
    int w = 0, h = 0;
    outputDrawingSize(renderer_, w, h);  // (the logical presentation's size at a fullscreen render scale)
    float cw = 0, ch = 0;
    if (canvas_) SDL_GetTextureSize(canvas_, &cw, &ch);
    if (!canvas_ || int(cw) != w || int(ch) != h) {
        if (canvas_) SDL_DestroyTexture(canvas_);
        canvas_ = render::Hdr::createTarget(renderer_, std::max(1, w), std::max(1, h), hdrExtended_ || !settings_.weakDevice());
    }
    render::setScreenTarget(canvas_);
    SDL_SetRenderTarget(renderer_, canvas_);
    beginStereo();
}

// Settings::Stereo and StereoOutput::Layout list the layouts in the same order (App maps one onto the other).
static_assert(int(StereoOutput::Layout::Off) == int(Settings::Stereo::Off) && int(StereoOutput::Layout::FullSbs) == int(Settings::Stereo::FullSbs) &&
              int(StereoOutput::Layout::HalfSbs) == int(Settings::Stereo::HalfSbs) &&
              int(StereoOutput::Layout::SbsAspect) == int(Settings::Stereo::SbsAspect) &&
              int(StereoOutput::Layout::FullTb) == int(Settings::Stereo::FullTb) && int(StereoOutput::Layout::HalfTb) == int(Settings::Stereo::HalfTb));

// The layout Settings::stereo asks for. Horizon OS (platform/horizon_stereo.hpp): the setting is Off / On there, and
// the layout follows the composition set - Full SBS once the system composes it on a surface of its size (each eye
// then W x H), mono otherwise, also while a switch either way is not complete.
Settings::Stereo App::stereoLayoutWanted() const {
    if (horizon::available()) return horizon::status().sbs ? Settings::Stereo::FullSbs : Settings::Stereo::Off;
    return split_ ? Settings::Stereo::Off : settings_.stereo;  // (a split screen is never stereo)
}

// Horizon OS: the composition for On.
bool App::horizonWanted() const { return renderer_ && !split_ && settings_.stereo != Settings::Stereo::Off; }

// Horizon OS: the system's composition follows the setting (no JNI while unchanged). A failed switch leaves the
// composition it started from: the setting goes back to it and a notice says so (the menu's dialog, or in a game the
// in-game notice line). Once they match the failure is not acted on again; a changed setting tries again.
void App::syncHorizonStereo() {
    if (!horizon::available()) return;
    const bool want = horizonWanted();
    horizon::request(want);  // (first: the status read next is then this request's)
    const horizon::Status st = horizon::status();
    if (st.state != horizon::State::Failed || want == st.sbs) return;
    SDL_Log("Stereo: Horizon OS stereo composition failed to switch %s - Stereo %s", want ? "on" : "off",
            st.sbs ? "On" : "Off");
    settings_.stereo = st.sbs ? Settings::Stereo::FullSbs : Settings::Stereo::Off;
    horizon::request(st.sbs);
    const std::string notice = st.sbs ? render::tr("Stereo could not be switched off in the headset - Stereo is On.")
                                      : render::tr("Stereo could not be switched on in the headset - Stereo is Off.");
    if (session_) {
        gameNotice_ = notice;
        gameNoticeSince_ = SDL_GetTicks();
    } else if (menu_) {
        menu_->showNotice(notice);
    }
}

// Stereo (Settings::stereo): the frame's screen target becomes the flat layer at the logical frame's size (what
// every screen lays itself out in: pointer.hpp logicalFrameOverride); off = nothing changes (mono).
void App::beginStereo() {
    stereoFrame_ = stereoComposed_ = false;
    syncHorizonStereo();
    const Settings::Stereo want = renderer_ ? stereoLayoutWanted() : Settings::Stereo::Off;
    if (want == Settings::Stereo::Off) {
        if (stereo_) {
            stereo_->release();
            SDL_Log("Stereo: off");
        }
        stereo_.reset();
        setStereoFrame(nullptr);
        logicalFrameOverride() = SDL_Point{0, 0};
        stereoLayoutOverride() = StereoLayout::Off;
        return;
    }
    if (!stereo_) stereo_ = std::make_unique<StereoOutput>(renderer_);
    int w = 0, h = 0;
    outputDrawingSize(renderer_, w, h);
    const StereoOutput::Layout layout = static_cast<StereoOutput::Layout>(want);
    if (!stereo_->begin(layout, w, h, canvasFrame_, float(settings_.stereoSeparation) / 100.0f,
                        float(settings_.stereoConvergence) / 100.0f,
                        settings_.stereoSwap && !horizon::status().sbs)) {  // (the system knows the eyes)
        setStereoFrame(nullptr);
        logicalFrameOverride() = SDL_Point{0, 0};
        stereoLayoutOverride() = StereoLayout::Off;
        return;
    }
    stereoFrame_ = true;
    setStereoFrame(stereo_.get());
    logicalFrameOverride() = SDL_Point{stereo_->width(), stereo_->height()};
    stereoLayoutOverride() = layout;
    render::setScreenTarget(stereo_->flat());
    SDL_SetRenderTarget(renderer_, stereo_->flat());
}

// SBS: both eyes into the frame's real target - the canvas (EDR / display adjustments: resolveFrame decodes it next) or
// the window. Once per frame (an EDR screenshot composes before it reads the canvas).
void App::composeStereo() {
    if (!stereoFrame_ || stereoComposed_ || !stereo_) return;
    stereoComposed_ = true;
    SDL_SetRenderTarget(renderer_, canvasFrame_ ? canvas_ : nullptr);
    render::setScreenTarget(canvasFrame_ ? canvas_ : nullptr);
    SDL_SetRenderViewport(renderer_, nullptr);
    SDL_SetRenderClipRect(renderer_, nullptr);
    int w = 0, h = 0;
    outputDrawingSize(renderer_, w, h);
    stereo_->compose(w, h);
}

// The canvas into the backbuffer, with the display adjustments: EDR decoded to linear light (the
// half-float backbuffer), SDR sRGB-coded. Once per frame (an SDR screenshot resolves first, so it
// shows the adjusted picture; an EDR one reads the canvas).
void App::resolveFrame() {
    if (frameResolved_) return;
    frameResolved_ = true;
    composeStereo();
    if (canvasFrame_ && canvas_ && hdrOut_) {
        SDL_SetRenderTarget(renderer_, nullptr);
        SDL_SetRenderViewport(renderer_, nullptr);
        SDL_SetRenderClipRect(renderer_, nullptr);
        int w = 0, h = 0;
        outputDrawingSize(renderer_, w, h);
        hdrOut_->presentCanvas(canvas_, SDL_FRect{0, 0, float(w), float(h)}, hdrExtended_, displayAdjust());
    } else if (SDL_GetRenderTarget(renderer_)) {
        SDL_SetRenderTarget(renderer_, nullptr);
    }
}

// Present (the canvas resolved into the backbuffer first).
void App::presentFrame() {
    resolveFrame();
    render3d::gpuBreadcrumb("SDL_RenderPresent");
    if (render3d::gpuTimingLevel() > 0) {
        // D2K_GPU_TIMING (measuring only): reading one pixel submits the renderer's own drawing and waits for it. Not the
        // present itself, which also waits for the display.
        const Uint64 t0 = SDL_GetTicksNS();
        const SDL_Rect one{0, 0, 1, 1};
        if (SDL_Surface* px = SDL_RenderReadPixels(renderer_, &one)) SDL_DestroySurface(px);
        render::FrameProbe::get().add("gpu:2D", SDL_GetTicksNS() - t0);
    }
    // SDL's GPU renderer returns true even when it got no picture from the display; the reason is only in SDL_GetError.
    SDL_ClearError();
    if (const bool ok = SDL_RenderPresent(renderer_); !ok || *SDL_GetError()) {
        if (++presentErrors_ <= 10 || presentErrors_ % 600 == 0)
            SDL_Log("Present failed (%llu so far, frame %llu, present mode %s): %s", (unsigned long long)presentErrors_,
                    (unsigned long long)presents_, presentModeName_.c_str(), SDL_GetError());
    }
    if (markerActive_) {  // the start survived: ~5 s of frames drawn (safe start mode marker)
        if (markerSinceNs_ == 0) markerSinceNs_ = SDL_GetTicksNS();
        else if (presents_ >= 30 && SDL_GetTicksNS() - markerSinceNs_ > 5000000000ull) startMarker(false);
    }
    if (++presents_ == 10) {  // the swapchain as SDL_gpu set it up (drawables, display sync, format)
        if (const std::string info = metalLayerInfo(window_); !info.empty()) SDL_Log("Swapchain: %s", info.c_str());
    }
    if (restoreHeight_ > 0) {  // retargetHdr: back to the full height (the backbuffer is re-created)
        int w = 0, h = 0;
        SDL_GetWindowSize(window_, &w, &h);
        SDL_SetWindowSize(window_, w, restoreHeight_);
        restoreHeight_ = 0;
    }
    if (hdrCheckFrames_ > 0 && --hdrCheckFrames_ == 0) {
        // The backbuffer must have become half float (the swapchain's format) by now; else SDR.
        const SDL_Rect one{0, 0, 1, 1};
        SDL_Surface* s = SDL_RenderReadPixels(renderer_, &one);
        const bool isFloat = s && SDL_ISPIXELFORMAT_FLOAT(s->format);
        if (s) SDL_DestroySurface(s);
        if (!isFloat) {
            SDL_Log("HDR output: the backbuffer stayed 8-bit - SDR");
            setHdrSwapchain(false);
            hdrExtended_ = false;
            setHdrOutputStart(settings_.hdrOutput, false);
            updateHdrHeadroom(true);
        } else {
            SDL_Log("HDR output: extended range active (half-float backbuffer)");
        }
    }
}

int App::fpsLimitNow(float refreshHz) const {
    return kDevicePlatform ? devicePlatformLimit(settings_.fpsLimit, refreshHz) : settings_.fpsLimit;
}

void App::applySync() {
    appliedVsync_ = settings_.vsync;
    syncApplied_ = true;
    // (phones, tablets, TVs: always on, frame_pacing.hpp devicePlatformLimit)
    int mode = kDevicePlatform ? 1
               : settings_.vsync == Settings::VSync::Off ? SDL_RENDERER_VSYNC_DISABLED
               : settings_.vsync == Settings::VSync::Adaptive ? SDL_RENDERER_VSYNC_ADAPTIVE : 1;
    bool ok = SDL_SetRenderVSync(renderer_, mode);
    if (!ok && mode == SDL_RENDERER_VSYNC_ADAPTIVE) {
        SDL_Log("Adaptive VSync unavailable (%s): VSync on", SDL_GetError());
        mode = 1;
        ok = SDL_SetRenderVSync(renderer_, mode);
    }
    if (!ok && mode == SDL_RENDERER_VSYNC_DISABLED) SDL_Log("VSync off unavailable (%s)", SDL_GetError());
    int now = 0;
    vsync_ = SDL_GetRenderVSync(renderer_, &now) && now != SDL_RENDERER_VSYNC_DISABLED;
    if (!vsync_ && settings_.vsync != Settings::VSync::Off) SDL_Log("VSync unavailable (%s): pacing frames to the display rate", SDL_GetError());
    applyPresentMode();  // (Settings::presentMode / D2K_PRESENT_MODE; immediate = vsync_ off: the frame cap paces)
    const SDL_DisplayID disp = SDL_GetDisplayForWindow(window_);
    const SDL_DisplayMode* dm = SDL_GetCurrentDisplayMode(disp);
    SDL_Log("Display: %s at %.0f Hz, VSync %s (%d), frame limit %s", SDL_GetDisplayName(disp) ? SDL_GetDisplayName(disp) : "?",
            dm ? double(dm->refresh_rate) : 0.0, kDevicePlatform ? "always on here" : Settings::vsyncName(settings_.vsync), now,
            settings_.fpsLimit > 0 ? std::to_string(settings_.fpsLimit).c_str() : settings_.fpsLimit == 0 ? "unlimited" : "display refresh");
    SDL_Log("Present: renderer %s, present mode %s, VSync %s, frame cap: %s (menus/pause/unfocused 30, minimized 10)",
            SDL_GetRendererName(renderer_) ? SDL_GetRendererName(renderer_) : "?", presentModeName_.c_str(), vsync_ ? "effective" : "not effective",
            framePaceName(framePace(fpsLimitNow(dm ? dm->refresh_rate : 0.0f), vsync_, dm ? dm->refresh_rate : 0.0f).why));
    if (hdrExtended_) setHdrSwapchain(true);  // SDL_SetRenderVSync may have reset it to SDR
}

// The EDR / HDR headroom of the window's display (changes with the brightness on a Mac; SDL sends
// SDL_EVENT_WINDOW_HDR_STATE_CHANGED): the tone map's peak (render/hdr.hpp).
void App::updateHdrHeadroom(bool log) {
    const SDL_PropertiesID p = SDL_GetWindowProperties(window_);
    const bool on = SDL_GetBooleanProperty(p, SDL_PROP_WINDOW_HDR_ENABLED_BOOLEAN, false);
    const float h = on ? std::max(1.0f, SDL_GetFloatProperty(p, SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT, 1.0f)) : 1.0f;
    if (log || std::fabs(h - hdrHeadroom_) > 0.01f)
        SDL_Log("HDR output: %s, display headroom %.2fx SDR white%s", hdrExtended_ ? "extended range" : "SDR", h,
                hdrExtended_ ? " (highlights use up to 4x)" : "");
    hdrHeadroom_ = h;
    render::setHdrOutput(hdrExtended_, h);
}

bool SDLCALL App::appEventWatch(void* self, SDL_Event* e) {
    App* app = static_cast<App*>(self);
    switch (e->type) {
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        // Android stops the main loop inside SDL's event pump, before enterBackground() can run, and may then end the app:
        // the settings are saved here. (The pump runs on the main thread, between two frames.)
        if (!app->background_ && SDL_IsMainThread()) app->persistSettings();
        app->background_ = true;
        break;
    case SDL_EVENT_WILL_ENTER_FOREGROUND:
    case SDL_EVENT_DID_ENTER_FOREGROUND: app->background_ = false; break;
    case SDL_EVENT_TERMINATING: app->persistSettings(); break;
    default: break;
    }
    return true;
}

// Background: the game pauses (its pause menu stays open on return), sound stops, nothing is
// drawn (Metal must not render in the background) and the settings are saved.
void App::enterBackground(bool bg) {
    if (bg == inBackground_) return;
    inBackground_ = bg;
    if (bg) {
        if (session_ && !session_->paused() && session_->endState() == game::GameEnd::None) session_->setPaused(true);
        if (split_) split_->hold();
        if (touch_) touch_->reset();
        persistSettings();
    }
    if (audio_) audio_->setDevicePaused(bg);
}

void App::shutdownVideo() {
    watchdog::stop();
    startMarker(false);  // a clean exit
    if (window_) SDL_RemoveEventWatch(&App::appEventWatch, this);
    hdrOut_.reset();
    stereo_.reset();
    setStereoFrame(nullptr);
    logicalFrameOverride() = SDL_Point{0, 0};
    stereoLayoutOverride() = StereoLayout::Off;
    if (canvas_) SDL_DestroyTexture(canvas_);
    canvas_ = nullptr;
    render::setScreenTarget(nullptr);
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    renderer_ = nullptr;
    window_ = nullptr;
    SDL_Quit();
}

// Everything that depends on the data folder outside a game: the menu font and artwork,
// the mission lists, sounds and music.
namespace {
// The original keeps GameSpeed / ScrollRate in dune2000.ini next to the data folder.
void importOriginalIni(const std::string& dataDir, Settings& s) {
    const std::string ini = formats::findFileNoCase(dataDir + "/..", "dune2000.ini");
    if (ini.empty()) return;
    std::ifstream in(ini);
    formats::skipUtf8Bom(in);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        try {
            if (k == "GameSpeed") s.gameSpeed = std::clamp(std::stoi(v), Settings::kMinGameSpeed, Settings::kMaxGameSpeed);
            else if (k == "ScrollRate") s.scrollRate = std::clamp(std::stoi(v), Settings::kMinScrollRate, Settings::kMaxScrollRate);
        } catch (...) {}
    }
    SDL_Log("Imported GameSpeed %d / ScrollRate %d from %s", s.gameSpeed, s.scrollRate, ini.c_str());
}
}  // namespace

// All entry points select the same read-only game files. Headless captures have already
// reset settings to defaults. A command-line selection never changes the saved one.
void App::selectMods(const std::string& dir) {
    const auto& chosen = settings_.modsForRun();
    if (chosen.empty() || dir.empty()) {
        formats::setUserMods({});
        return;
    }
    const auto active = std::make_shared<formats::ModLayer>(dir, userModsFolder(), chosen);
    for (const auto& mod : active->mods())
        SDL_Log("Mod: %s %s (%s, %zu files)", mod.name.c_str(), mod.version.c_str(), mod.folder.c_str(), mod.files.size());
    if (active->mods().size() != chosen.size()) SDL_Log("Mods: some entries were missing, invalid or duplicated.");
    formats::setUserMods(active);
}

std::string App::toolDataDir() {
    const auto dir = discoverDataDir(opt_.dataDir, settings_.dataDir);
    selectMods(dir);
    return dir;
}

bool App::loadData(const std::string& dir) {
    loadedModRevision_ = settings_.modRevision;
    // A bad font or catalog must not lock a player out of Options. A CLI run reports the
    // requested mod's failure. Interactive startup can recover with the clean data.
    if (!persist_ || settings_.modOverride || settings_.enabledMods.empty()) return loadMenuData(dir);
    try {
        if (loadMenuData(dir)) return true;
    } catch (const std::exception& e) {
        SDL_Log("Mods: could not refresh the menu: %s", e.what());
    }
    auto selected = std::move(settings_.enabledMods);
    settings_.enabledMods.clear();
    if (!loadMenuData(dir)) {
        settings_.enabledMods = std::move(selected);
        return false;
    }
    menu_->showNotice(render::tr("A mod could not load. Mods are off. Check Options > Mods."));
    return true;
}

bool App::loadMenuData(const std::string& dir) {
    selectMods(dir);
    // The language first: it picks the font, texts, speech and cutscene files (platform/language.hpp).
    applyLanguage(settings_, dir, opt_.ps1Image, appMoviesDir(opt_.gameDataRoot));
    languageKey_ = languageKey(settings_);
    render::setUiLanguage(uiTextLanguage(settings_));
    try {
        font_ = loadGameFont(dir, false);
    } catch (const std::exception& e) {
        SDL_Log("Font: %s", e.what());
        return false;
    }
    dataDir_ = dir;
    formats::noteInstalledData(dir);  // 1998 CD data? (Options -> Game rules, the lobby's texts; docs/cd-vs-106.md)
    formats::setCdRules106(opt_.cdRules >= 0 ? opt_.cdRules == 1 : settings_.cdRules != Settings::CdRules::Installed);
    ui_->setFont(nullptr);
    if (menu_) menu_->setPreviews(nullptr);
    previews_.reset();  // its Ui holds the old font
    text_ = std::make_unique<render::TextRenderer>(renderer_, font_);
    ui_->setFont(text_.get());
    // Graphics page previews (one-frame runs: rendered when asked, cached only with D2K_PREVIEWS_DIR).
    previews_ = std::make_unique<GraphicsPreviews>(renderer_, text_.get());
    {
        const char* env = std::getenv("D2K_PREVIEWS_DIR");
        previews_->setData(dir, languageKey_, env && *env ? std::string(env) : persist_ ? Settings::previewCacheDir() : std::string(),
                           settings_.languageText.empty() ? languageCode(settings_) : settings_.languageText);
    }
    previews_->setSynchronous(!persist_ && !std::getenv("D2K_PREVIEWS_ASYNC"));  // (async in one-frame runs: a check)
    menu_->setPreviews(previews_.get());
    menu_->connectedPads = [this] { return gamepad_ ? gamepad_->pads() : std::vector<PadInfo>{}; };
    menu_->setData(dir);
    movies_->setData(dir);
    // The original cursors replace the system cursor while it is over the window.
    try {
        cursor_ = std::make_unique<render::CursorRenderer>(renderer_, formats::findGameFile(dir, "MOUSE.R16"));
        SDL_HideCursor();
    } catch (const std::exception& e) {
        SDL_Log("Cursors: %s (using the system cursor)", e.what());
        cursor_.reset();
        SDL_ShowCursor();
    }
    if (audio_) {
        // Release any channels still using the old bank before a language or mod change.
        audio_->stopAll();
        audio_->stopMusic();
        menuSpeech_.reset();
        musicMenuPage_ = -1;
        musicSession_ = nullptr;
        sounds_ = std::make_unique<SoundBank>(dir);
        sounds_->startPrefetch();
        music_ = opt_.noMusic ? MusicPlayer{} : MusicPlayer(dir);
    }
    if (persist_ && !settings_.speedFromFile) {
        importOriginalIni(dir, settings_);
        settings_.speedFromFile = true;
        persistSettings();
    }
    SDL_Log("Game data: %s", dir.c_str());
    return true;
}

void App::drawLoading(const std::string& what) {
    beginFrame();
    drawLoadingPicture(what);
    presentFrame();
}

void App::drawLoadingPicture(const std::string& what) {
    int w = 0, h = 0;
    d2k::platform::currentRenderOutputSize(renderer_, &w, &h);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);
    ui_->gradient({0, 0, float(w), float(h)}, Colour{26, 18, 10, 255}, Colour{0, 0, 0, 255});
    // A phone (GitHub #109): 13 dp for the name, twice that for the title; the pixel rule below knows no density.
    const float s = menu_ && menu_->phoneText() ? std::max(1.f, 13 * menu_->dp() / 12.5f) : h >= 1100 ? 2.f : 1.f;
    ui_->text(render::tr("Loading"), w / 2.0f, h / 2.0f - ui_->textHeight(2 * s), theme::kTitle, 2 * s, Align::Centre);
    ui_->text(menu_ && menu_->phoneText() ? ui_->ellipsize(what, w * 0.9f, s) : what, w / 2.0f, h / 2.0f + 6 * s, theme::kDim, s, Align::Centre);
}

bool App::startGame(const GameStart& startIn) {
    GameStart start = startIn;
    if (menu_) menu_->resolveUserMap(start);
    // "Unit movement" (not original): fixed for the whole game from here on (restart keeps it).
    if (start.infantryTurnsRule < 0) start.infantryTurnsRule = settings_.newGameInfantryTurns() ? 1 : 0;
    if (start.factoryQueuesRule < 0) start.factoryQueuesRule = settings_.factoryQueues ? 1 : 0;
    if (start.veterancyRule < 0) start.veterancyRule = settings_.newGameVeterancy() ? 1 : 0;
    if (start.movement < 0) start.movement = opt_.movement >= 0 ? opt_.movement : settings_.modernMovement ? 1 : 0;
    if (start.starportRetryRule < 0) start.starportRetryRule = settings_.starportRetry ? 1 : 0;
    if (start.buildTopRowRule < 0) start.buildTopRowRule = settings_.buildTopRow ? 1 : 0;
    if (start.modernAiRule < 0) start.modernAiRule = settings_.modernAi ? 1 : 0;
    start.limits.preset3d = settings_.threeD();  // large maps: what this machine plays (game/map_policy.hpp)
    if (start.wallRepairRule < 0) start.wallRepairRule = settings_.wallRepair ? 1 : 0;
    if (start.starportLimitRule < 0) start.starportLimitRule = settings_.starportOrderLimit;
    if (start.lastEnemiesRule < 0) start.lastEnemiesRule = settings_.ignoreLastHarvesters ? 1 : 0;
    if (start.thumperRule < 0) start.thumperRule = settings_.wormsEatThumpers ? 1 : 0;
    if (start.freeHarvesterRule < 0) start.freeHarvesterRule = settings_.freeHarvester ? 1 : 0;
    if (start.decayRule < 0) start.decayRule = settings_.noBuildingDecay ? 1 : 0;
    if (start.fireMoveRule < 0) start.fireMoveRule = settings_.fireOnTheMove ? 1 : 0;
    // 0.0.7 rules (not original): Build speed, Multiplayer-only units, Idle harvesters, Start positions.
    if (start.buildSpeedRule < 0) start.buildSpeedRule = settings_.buildSpeed;
    if (start.mpUnitsRule < 0) start.mpUnitsRule = settings_.noMpOnlyUnits ? 1 : 0;
    if (start.idleHarvestersRule < 0) start.idleHarvestersRule = settings_.idleHarvesters ? 1 : 0;
    if (start.sharedStartsRule < 0) start.sharedStartsRule = start.skirmish && settings_.sharedStarts ? 1 : 0;
    if (start.onSiteRule < 0) start.onSiteRule = settings_.onSite ? 1 : 0;
    if (start.repairAirliftRule < 0) start.repairAirliftRule = settings_.repairAirlift ? 1 : 0;
    if (start.imperialGuardRule < 0) start.imperialGuardRule = settings_.imperialGuard ? 1 : 0;
    if (start.smarterHarvestersRule < 0) start.smarterHarvestersRule = settings_.smarterHarvesters ? 1 : 0;
    if (start.pushInfantryRule < 0) start.pushInfantryRule = settings_.pushInfantry ? 1 : 0;  // (GitHub #90)
    // The 1998 CD's data: its own rules or 1.06's (Options -> Game rules; multiplayer sets it from the fingerprint's flag).
    if (start.cdRules106Rule < 0 && opt_.cdRules >= 0) start.cdRules106Rule = opt_.cdRules == 1 && formats::installedDataIsCd() ? 1 : 0;
    if (start.cdRules106Rule < 0) start.cdRules106Rule = formats::installedDataIsCd() && settings_.cdRules106For(start.skirmish) ? 1 : 0;
    startError_.clear();
    // The random seed of a single player game: --seed, else the clock (one-frame, test and recording runs: the fixed 1).
    // A split screen game draws its own in the same way (prepareSplit), once for both halves.
    if (start.split) {
        if (!prepareSplit(start)) return false;
    } else if (!start.mp && !start.replay && !start.seed) {
        start.freshSeed = drawsFreshSeed();
        start.seed = opt_.seed ? opt_.seed : start.freshSeed ? newGameSeed() : 0u;
    }
    if (!opt_.smoke && opt_.menuScreenshot.empty()) drawLoading(start.title.empty() ? start.map : start.title);
    SDL_Log("Mission start: difficulty %s (%d) map %s", start.sk.difficulty == 0 ? "Easy" : start.sk.difficulty == 2 ? "Hard" : "Normal",
            start.sk.difficulty, start.map.c_str());
    std::unique_ptr<GameData> g;
    try {
        g = std::make_unique<GameData>(loadGameData(dataDir_, start));
    } catch (const std::exception& e) {
        SDL_Log("Failed to load game data: %s", e.what());
        startError_ = e.what();
        return false;
    }
    logMapSummary(*g);
    SessionConfig cfg;
    cfg.at = opt_.at;
    cfg.zoom = opt_.zoom;
    cfg.waitForModels = (opt_.frames <= 1 && (opt_.smoke || !opt_.screenshot.empty() || !opt_.menuScreenshot.empty())) ||
                        std::getenv("D2K_MODEL_WAIT");  // (=1: recordings that are compared picture by picture)
    cfg.ticks = opt_.ticks;
    cfg.reveal = opt_.reveal;
    cfg.classicPeek = opt_.classicPeek;
    cfg.tacticalPause = opt_.tacticalPause;
    cfg.mpView = opt_.mpView;
    if (netConnect_ && netConnect_->started() && start.mp) {  // the network game takes the socket
        cfg.net = netConnect_->takeGame(SDL_GetTicks());
        cfg.net->reportDir = prefPath() + "desync";
        netConnect_.reset();
    }
    if (pendingReplay_ && start.replay) {  // the replay viewer
        cfg.replay = pendingReplay_;
        if (pendingReplay_->recordedBy >= 0 && pendingReplay_->recordedBy < static_cast<int>(pendingReplay_->start.players.size()))
            cfg.mpView = pendingReplay_->start.sideOf(pendingReplay_->recordedBy);
    }
    pendingReplay_.reset();
    if (opt_.killBuilding) { cfg.killX = opt_.killBuilding->first; cfg.killY = opt_.killBuilding->second; }
    cfg.battle = opt_.battle;
    cfg.vfxDemo = opt_.vfxDemo;
    cfg.autoSaves = persist_ && !start.editorTest;  // (one-frame runs, screenshots, recordings, editor Tests: no autosaves)
    cfg.selectAll = opt_.selectAll;
    cfg.liveTiming = persist_;
    cfg.recordAchievements = persist_ && !start.editorTest && !cfg.replay && !cfg.battle && !cfg.vfxDemo &&
                             cfg.ticks == 0 && cfg.killX < 0 && opt_.screenshot.empty() && opt_.recordDir.empty() && !opt_.reveal;
    if (cfg.recordAchievements && menu_) cfg.emperorMission = menu_->awardEmperorMission(start);
    cfg.cursorMode = opt_.cursorMode;
    if (opt_.smoke) cfg.gameEnd = opt_.gameEnd;
    if (opt_.smoke) cfg.mouseAt = opt_.cursorAt;
    cfg.sidebarPage = opt_.sidebarPage;
    cfg.safeInsets = opt_.safeInsets;
    cfg.cameraTilt = opt_.cameraTilt;
    cfg.cameraYaw = opt_.cameraYaw;
    if (previews_) previews_->release();  // the preview game's GPU memory
    // A game still running (a load from the game): gone before the new one loads, and its GPU memory
    // with it - SDL_gpu frees released resources only once the GPU is done with them, which without a
    // frame in between kept the old game's models alive during the new load (docs/memory.md).
    session_.reset();
    split_.reset();
    SDL_FlushRenderer(renderer_);  // (texture destructions are commands too)
    if (SDL_GPUDevice* dev = render3d::gpuDeviceOf(renderer_)) SDL_WaitForGPUIdle(dev);
    render::mem::releaseFreeMemory();
    if (sounds_) {
        // Community mission sounds (cleared in the menu); a new overlay is decoded in the background too.
        if (sounds_->setOverlay(g->modsDataDir)) sounds_->startPrefetch();
    }
    render::mem::checkpoint("game data loaded");
    // A failure while the game is set up (the renderer, the 3D mode, out of memory): a message on the page the game
    // was started from, which stays usable (issue #3: a start that died half-way left a dead briefing page).
    try {
        if (start.split) {
            startSplit(std::move(g), cfg);
        } else {
            session_ = std::make_unique<Session>(renderer_, std::move(g), settings_, audio_.get(), sounds_.get(), cfg);
            session_->setMovies(movies_.get());
        }
    } catch (const std::exception& e) {
        session_.reset();
        split_.reset();
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Failed to start the game: %s", e.what());
        startError_ = e.what();
        if (SDL_GPUDevice* dev = render3d::gpuDeviceOf(renderer_)) SDL_WaitForGPUIdle(dev);
        return false;
    }
    render::mem::checkpoint("session created");
    if (!opt_.recordDir.empty() || opt_.fixedStep) {
        std::error_code ec;
        std::filesystem::create_directories(opt_.recordDir, ec);
        if (session_) session_->setFixedStep(1.0 / double(opt_.recordFps));
    }
    // The demo switches apply to the first game only.
    opt_.at.reset();
    opt_.killBuilding.reset();
    opt_.ticks = 0;
    opt_.battle = opt_.selectAll = opt_.vfxDemo = false;
    return true;
}

// The replay viewer (docs/multiplayer.md "Replays"): the replay's game start, then its orders.
bool App::startReplay(const std::string& path, std::string& error) {
    try {
        pendingReplay_ = std::make_shared<game::Replay>(readReplayFile(path));
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
    GameStart st = gameStartOf(pendingReplay_->start);
    st.replay = true;
    st.title = std::string(render::tr("Replay")) + " - " + uiUtf8(pendingReplay_->title.empty() ? st.map : pendingReplay_->title);
    if (!startGame(st)) {
        error = saveErrorText(startError_);
        return false;
    }
    return true;
}

// Recreates the saved session: the same data a new game of that map/setup loads, then the
// saved world state on top (game/savegame.hpp).
bool App::loadSavedGame(int slot, std::string& error) {
    const std::vector<std::uint8_t> bytes = readSaveSlot(slot, error);
    if (bytes.empty()) return false;
    game::SaveMeta meta;
    std::span<const std::uint8_t> section;
    try {
        meta = game::readSaveFile(bytes, section);
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
    const auto mods = saveModNotice(meta);
    if (!mods.text.empty()) SDL_Log("Save mods: %s", mods.text.c_str());
    if (mods.blocked) {
        error = mods.text;
        return false;
    }
    if (meta.kind == game::SaveKind::CampaignMap) {
        // Saved on the territory map (UISaveGame FUN_00474e20 outside a battle): no world, back to
        // that map (FUN_00475740: LOADMISSION -> MAINMENU, GLOBE), also from inside a battle.
        // (house 3: the Emperor's territory map, not original)
        if (meta.campaignHouse < 0 || meta.campaignHouse > 3 || meta.missionNumber < 1 || meta.missionNumber > 9) {
            error = render::trf("Bad campaign-map save (house %d, mission %d)", meta.campaignHouse, meta.missionNumber);
            return false;
        }
        session_.reset();
        menu_->openCampaignSave(meta);
        if (!mods.text.empty()) menu_->showNotice(mods.text);
        persistSettings();  // gDifficultyLevel from the save
        SDL_Log("Loaded the territory map: house %d, mission %d", meta.campaignHouse, meta.missionNumber);
        return true;
    }
    const int ticksAfter = opt_.ticks;  // --load N --ticks M: M ticks after loading
    opt_.ticks = 0;
    if (!startGame(gameStartOf(meta))) {
        const auto map = uiUtf8(meta.map);
        error = startError_.empty()
                    ? render::trf("Could not load the game data for %s", map.c_str())
                    : render::trf("Could not load the game data for %s: %s", map.c_str(), saveErrorText(startError_).c_str());
        return false;
    }
    try {
        session_->applySave(meta, section);
        if (!mods.text.empty()) {
            gameNotice_ = mods.text;
            gameNoticeSince_ = SDL_GetTicks();
        }
    } catch (const std::exception& e) {
        session_.reset();
        error = render::trf("Could not restore the save: %s", saveErrorText(e.what()).c_str());
        return false;
    }
    if (ticksAfter > 0) session_->runTicks(ticksAfter);
    return true;
}

namespace {
// The frame as an 8-bit sRGB surface. With EDR output it is read from the half-float canvas, whose
// values are sRGB-coded (render/hdr.hpp; highlights above SDR white clip).
SDL_Surface* readFrame(SDL_Renderer* r) {
    SDL_Surface* s = SDL_RenderReadPixels(r, nullptr);
    if (!s || SDL_BITSPERPIXEL(s->format) == 32) return s;
    SDL_SetSurfaceColorspace(s, SDL_COLORSPACE_SRGB);
    SDL_Surface* c = SDL_ConvertSurfaceAndColorspace(s, SDL_PIXELFORMAT_ARGB8888, nullptr, SDL_COLORSPACE_SRGB, 0);
    SDL_DestroySurface(s);
    return c;
}
}  // namespace

bool App::saveScreenshot(const std::string& path0) {
    SDL_Surface* s = readFrame(renderer_);
    if (!s) return false;
    std::string path = path0;
    // Apple TV / iPad: the working directory is read-only; a relative name goes to the app's own folder (prefPath), where
    // `xcrun devicectl device copy from --domain-type appDataContainer` picks it up (docs/tvos.md).
    if (kDevicePlatform && !path.empty() && std::filesystem::path(path).is_relative() && !prefPath().empty())
        path = (std::filesystem::path(prefPath()) / path).string();
    const bool ok = SDL_SaveBMP(s, path.c_str());
    if (ok && kDevicePlatform) SDL_Log("Screenshot: %s", path.c_str());
    SDL_DestroySurface(s);
    return ok;
}

// The mouse cursor, on top of everything: the session picks it from what is under the mouse;
// menus use the pointer (the original's CUIManager pages force cursor 0).
// Music per screen (CUIManager__JumpToMenu 0x473700 / FUN_00473130: the main menu plays
// options.aud from the start each time it is entered, other front-end pages stop the music;
// Game__MainLoopFrame 0x448550 starts the mission's track) and the UI click sound (FUN_00437600
// plays "BUTTON" through FUN_004762f0 at volume 100 in menus, SFXVolume in game).
// The house whose random track list follows a mission's first track (MusicPlayer::play), or -1: loop it.
// Campaign and custom missions: the player's house (re/notes/audio.md §5). A skirmish loops arakatak in
// the original; with "Skirmish music: Shuffle" (Settings::musicShuffle, not original) it goes on like the campaign.
int App::musicHouse(const GameData& g) const {
    if (g.campaignMusic) return std::clamp(g.playerSide, 0, 2);
    if (!settings_.musicShuffle) return -1;
    const int house = g.mission.houseId[std::size_t(std::clamp(g.playerSide, 0, 7))];
    return house >= 0 && house <= 2 ? house : 3;  // (3+: the shared tracks only)
}

void App::updateSound() {
    if (!audio_) return;
    audio_->update();
    if (movies_ && movies_->active()) {
        // CMovie (FUN_0048d730) stops the music and the sample channels; the page music starts
        // again when the movie is over.
        music_.silenceForMovie(*audio_, "playing");
        musicMenuPage_ = -1;
        musicSession_ = nullptr;
        audio_->stopAll();
        menuSpeech_.reset();
        ui_->takeClickSounds();
        return;
    }
    Session* const game = gameSession();
    if (!opt_.noMusic) music_.setOverlay(game ? game->data().modsDataDir : std::string());
    if (game != musicSession_) {
        musicSession_ = game;
        musicMenuPage_ = -1;
        if (game) {
            music_.play(game->data().musicTrack, musicHouse(game->data()));
        }
    }
    if (game) {
        if (const std::string m = game->takeMusicRequest(); !m.empty()) {
            std::string t = m;
            if (const auto dot = t.rfind('.'); dot != std::string::npos) t.resize(dot);
            music_.play(t, musicHouse(game->data()));
        }
        // "Next music track" (not original): the key / the pause menu's button. Nothing with the music volume at 0.
        const bool next = game->takeNextTrack(), next2 = split_ && split_->half(1).takeNextTrack();  // (split screen: either player)
        if ((next || next2) && settings_.musicVolume > 0.0f) {
            if (const std::string name = music_.next(); !name.empty()) {
                musicToast_ = render::trf("Music: %s", name.c_str());
                musicToastSince_ = SDL_GetTicks();
            }
        }
    }
    if (!game) {
        // A new page (or a new track on the campaign pages, e.g. the score page's score.aud).
        const std::string track = menu_->musicTrack();
        // Keep the theme playing as the player opens Options in either front end.
        const int key = track == "options" ? -2
                        : int(menu_->page()) * 65536 + int(std::hash<std::string>{}(track) & 0xffff);
        if (key != musicMenuPage_) {
            musicMenuPage_ = key;
            if (!track.empty()) music_.play(track);
            else music_.stop();
        }
        // Campaign pages: speech (territory announcements, S_SCORETICK) through QueueAudioToPlay
        // on the speech channel at volume 100, UI samples on the click channels.
        if (sounds_) {
            if (sounds_->setOverlay({})) sounds_->startPrefetch();  // back from a community mission: the game's own sounds
            ChannelOutput out(audio_.get(), sounds_.get());
            for (const MenuSound& m : menu_->takeSounds()) {
                const int id = sounds_->idOf(m.name);
                if (id < 0) continue;
                if (m.queued) menuSpeech_.queue(out, id, false, 0, 0, static_cast<std::uint32_t>(SDL_GetTicks()));
                else game::SoundSystem::playUi(out, id, 100);
            }
            menuSpeech_.update(out, 100);
            menu_->setSpeechBusy(menuSpeech_.speaking() || out.busy(0));
        }
    } else {
        menuSpeech_.reset();
    }
    music_.update(*audio_, settings_.musicVolume);
    if (const int clicks = ui_->takeClickSounds() + (split_ ? split_->takeClickSounds() : 0); clicks > 0 && sounds_) {
        if (game) {
            game->uiSound("BUTTON");
        } else {
            ChannelOutput out(audio_.get(), sounds_.get());
            game::SoundSystem::playUi(out, sounds_->idOf("BUTTON"), 100);
        }
    }
}

void App::drawGameNotice() {
    if (gameNotice_.empty() || !ui_) return;
    if (SDL_GetTicks() - gameNoticeSince_ > 15000) {  // 15 s, then gone
        gameNotice_.clear();
        return;
    }
    int ow = 0, oh = 0;
    d2k::platform::currentRenderOutputSize(renderer_, &ow, &oh);
    SDL_SetRenderViewport(renderer_, nullptr);
    SDL_SetRenderClipRect(renderer_, nullptr);
    Ui::ModernScope modern(*ui_, true);  // the TrueType font: any text, any language
    const float ts = std::max(1.0f, float(oh) / 720.0f);
    const float bw = std::min(float(ow) - 32, 640 * ts), pad = 10 * ts;
    const float textH = ui_->wrapped(gameNotice_, {0, 0, bw - 2 * pad, 10000}, theme::kText, ts, 0, false);
    const SDL_FRect box{std::round((float(ow) - bw) / 2), std::round(40 * ts), bw, textH + 2 * pad};
    ui_->fill(box, Colour{0, 0, 0, 200});
    ui_->outline(box, theme::kBad, 1);
    ui_->wrapped(gameNotice_, {box.x + pad, box.y + pad, bw - 2 * pad, textH + 4}, theme::kText, ts);
}

// "Music: <track>" after Next track: a small box at the top for 3 s (not original).
void App::drawMusicToast() {
    if (musicToast_.empty() || !ui_) return;
    if (SDL_GetTicks() - musicToastSince_ > 3000) {
        musicToast_.clear();
        return;
    }
    int ow = 0, oh = 0;
    d2k::platform::currentRenderOutputSize(renderer_, &ow, &oh);
    SDL_SetRenderViewport(renderer_, nullptr);
    SDL_SetRenderClipRect(renderer_, nullptr);
    Ui::ModernScope modern(*ui_, true);
    const float ts = std::max(1.0f, float(oh) / 720.0f);
    const float bw = std::min(float(ow) - 32, 420 * ts), pad = 8 * ts;
    const float textH = ui_->wrapped(musicToast_, {0, 0, bw - 2 * pad, 10000}, theme::kText, ts, 0, false);
    const SDL_FRect box{std::round((float(ow) - bw) / 2), std::round(12 * ts), bw, textH + 2 * pad};
    ui_->fill(box, Colour{0, 0, 0, 200});
    ui_->outline(box, theme::kAccent, 1);
    ui_->wrapped(musicToast_, {box.x + pad, box.y + pad, bw - 2 * pad, textH + 4}, theme::kText, ts);
}

bool App::handleLostGpu() {
    if (!render3d::gpuDeviceLost()) return false;
    const std::string why = render3d::gpuFailureText();
    const bool was3d = settings_.graphics == Settings::Graphics::ThreeD;
    // A lost Vulkan device invalidates every texture. On Android avoid both the
    // failed bake and a second attempt at it when the app creates a fresh device.
    const bool tiles = render3d::gpuAndroidLimits() && (was3d || (settings_.enhanced() && settings_.terrain2dBaked()));
    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "GPU device lost (%s)%s - closing", why.c_str(),
                 tiles ? ", next start: Enhanced with upscaled tiles"
                       : was3d ? ", Graphics set to Enhanced for the next start" : "");
    if (tiles) {
        settings_.graphics = Settings::Graphics::Enhanced;
        settings_.terrain2d = Settings::Terrain2D::Upscaled;
        settings_.graphicsPreset = Settings::GraphicsPreset::Custom;
    } else if (was3d) {
        settings_.applyPreset(Settings::GraphicsPreset::Enhanced);
    }
    if (tiles || was3d) persistSettings();
    // One-frame / test runs: the log line only.
    if (opt_.smoke || !opt_.menuScreenshot.empty() || !opt_.screenshot.empty() || !opt_.recordDir.empty()) return true;
    std::string msg = render::trf("The graphics driver stopped responding (GPU device lost: %s), so OpenD2K has to close.",
                                  why.c_str());
    if (tiles)
        msg += std::string("\n\n") + render::tr("The next start will use Enhanced graphics with upscaled tiles.");
    else if (was3d)
        msg += std::string("\n\n") + render::tr("Graphics was set to Enhanced for the next start. Graphics: 3D can be "
                                                  "turned on again in Options > Graphics.");
    msg += std::string("\n\n") + (kDevicePlatform ? render::tr("Please report it with the log (Options > Game data folder > Copy log).")
                                                    : render::tr("Please report it with opend2k.log (Options > Open data folder)."));
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenD2K", msg.c_str(), window_);
    return true;
}

void App::reportFrame(double frameMs, double cpuMs, double presentMs) {
    const Session* g = gameSession();
    auto& probe = render::FrameProbe::get();
    if (g != reportOf_) {
        reportOf_ = g;
        frameReport_.restart();
        if (kDevicePlatform) probe.on = g != nullptr;  // (its sections: which part of the drawing took the time)
        probe.reset();
        return;  // (this frame's time holds the loading)
    }
    if (!g || g->paused() || !frameReport_.add(frameMs, cpuMs, presentMs)) return;
    const double n = double(std::max<std::size_t>(1, frameReport_.frames()));
    std::string parts;
    if (kDevicePlatform) {
        std::vector<std::pair<Uint64, const char*>> top;
        for (int i = 0; i < probe.count; ++i)
            if (const auto& s = probe.sections[std::size_t(i)]; s.ns && std::strcmp(s.name, "dt") && std::strcmp(s.name, "present")) top.emplace_back(s.ns, s.name);
        std::sort(top.begin(), top.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (std::size_t i = 0; i < std::min<std::size_t>(8, top.size()); ++i) {
            char t[64];
            SDL_snprintf(t, sizeof t, "%s%s %.1f", i ? ", " : "; ", top[i].second, double(top[i].first) / 1e6 / n);
            parts += t;
        }
        probe.reset();
    }
    SDL_Log("Frames %s%s", frameReport_.line().c_str(), parts.c_str());
}

void App::drawPerfOverlay() {
    if (!settings_.perfOverlay || perfFrameMs_.empty() || !ui_) return;
    const std::size_t n = std::min<std::size_t>(perfFrameMs_.size(), 60);
    double sumF = 0, sumC = 0, maxF = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t k = (perfAt_ + perfFrameMs_.size() - 1 - i) % perfFrameMs_.size();
        sumF += perfFrameMs_[k];
        sumC += perfCpuMs_[k];
        maxF = std::max(maxF, double(perfFrameMs_[k]));
    }
    const double avgF = sumF / double(n), avgC = sumC / double(n);
    int ow = 0, oh = 0;
    d2k::platform::currentRenderOutputSize(renderer_, &ow, &oh);
    static const std::string model = deviceModel();
    char line[200];
    SDL_snprintf(line, sizeof line, "%.0f fps   frame %.1f ms (max %.1f)   cpu %.1f ms   %dx%d   %s %s", avgF > 0 ? 1000.0 / avgF : 0.0,
                 avgF, maxF, avgC, ow, oh, model.c_str(), settings_.deviceProfile.c_str());
    SDL_SetRenderViewport(renderer_, nullptr);
    SDL_SetRenderClipRect(renderer_, nullptr);
    Ui::ModernScope modern(*ui_);
    const float ts = std::max(1.0f, float(oh) / 540.0f);
    const float w = ui_->textWidth(line, ts) + 16, h = ui_->textHeight(ts) + 8;
    // Phones and tablets: out of the notch, and off the edge (a curved screen bends the first letters away and reports no
    // inset for it; Tempgame, Discord 2026-12-23).
    float x = 4, y = 4;
    if (kDevicePlatform) {
        x += 28 * ts;
        int ww = 0, wh = 0;
        SDL_Rect safe{};
        if (window_ && SDL_GetWindowSize(window_, &ww, &wh) && ww > 0 && wh > 0 && SDL_GetWindowSafeArea(window_, &safe) && safe.w > 0) {
            x = std::max(x, float(safe.x) * float(ow) / float(ww) + 4);
            y = std::max(y, float(safe.y) * float(oh) / float(wh) + 4);
        }
        x = std::max(4.0f, std::min(x, float(ow) - w - 4));
        if (kTouchPlatform) y = std::max(y, float(oh) * 0.073f);  // under the bar with the credits
    }
    ui_->fill({x, y, w, h}, Colour{0, 0, 0, 170});
    ui_->text(line, x + 8, y + 4, avgF > 20 ? Colour{255, 120, 90, 255} : Colour{200, 240, 160, 255}, ts);
}

void App::updateMouseConfine() {
    // Fullscreen keeps the pointer in the game while it has the keyboard focus, without the option (sankasan, GitHub
    // #91: on Linux with two monitors the pointer left a fullscreen game for the other screen; the mouse focus left with
    // it, so the rect was never set). Alt+Tab (focus lost) releases it. Windowed: only with "Confine mouse", as before.
    const bool fullscreen = window_ && window_mode::isFullscreen(window_);
    bool want = (settings_.mouseConfine || fullscreen) && persist_ && !kDevicePlatform && window_ &&
                SDL_GetKeyboardFocus() == window_ && (fullscreen || SDL_GetMouseFocus() == window_);
    SDL_Rect r{0, 0, 0, 0};
    if (want) {
        int ww = 0, wh = 0;
        SDL_GetWindowSize(window_, &ww, &wh);
        r = SDL_Rect{0, 0, ww, wh};
        if (stereoPointer()) {  // the eye picture the pointer is in (platform/pointer.hpp)
            float mx = 0, my = 0;
            SDL_GetMouseState(&mx, &my);
            const SDL_FRect e = stereoEyeWindowRect(window_, stereoEyeAt(window_, mx, my));
            if (e.w > 0 && e.h > 0)
                r = SDL_Rect{int(std::ceil(e.x)), int(std::ceil(e.y)), std::max(1, int(std::floor(e.w))), std::max(1, int(std::floor(e.h)))};
        }
        if (const SDL_FRect& h = halfPointerRect(); h.w > 0)  // split screen: player 1's half
            r = SDL_Rect{int(std::ceil(h.x)), int(std::ceil(h.y)), std::max(1, int(std::floor(h.w))), std::max(1, int(std::floor(h.h)))};
        want = r.w > 0 && r.h > 0;
    }
    mouseConfined() = want;
    if (want == confineOn_ && (!want || (r.x == confineRect_.x && r.y == confineRect_.y && r.w == confineRect_.w && r.h == confineRect_.h)))
        return;
    if (!SDL_SetWindowMouseRect(window_, want ? &r : nullptr) && want) {
        SDL_Log("Confine mouse: %s", SDL_GetError());
        mouseConfined() = false;
    }
    confineOn_ = want;
    confineRect_ = r;
}

// Is there a real mouse? A finger on a touch screen says no, a moved or clicked mouse yes.
void App::noteRealMouse(const SDL_Event& e) {
    const bool finger = e.type == SDL_EVENT_FINGER_DOWN || e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_MOTION ||
                        e.type == SDL_EVENT_FINGER_CANCELED;
    if (finger && SDL_GetTouchDeviceType(e.tfinger.touchID) == SDL_TOUCH_DEVICE_DIRECT) realMouse_ = false;
    else if ((e.type == SDL_EVENT_MOUSE_MOTION && e.motion.which != SDL_TOUCH_MOUSEID) ||
             (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.which != SDL_TOUCH_MOUSEID))
        realMouse_ = true;
}

void App::drawCursor() {
    // Gamepad (platform/gamepad.hpp): the game's cursor at the virtual cursor (none in panel mode); the OS pointer hides.
    float padX = 0, padY = 0;
    const bool padCursor = gamepad_ && gamepad_->active() && !movies_->active();
    if (padCursor && cursor_) {
        if (SDL_CursorVisible()) SDL_HideCursor();
        if (!gamepad_->cursor(padX, padY)) return;
        int ow = 0, oh = 0;
        d2k::platform::currentRenderOutputSize(renderer_, &ow, &oh);
        SDL_SetRenderViewport(renderer_, nullptr);
        SDL_SetRenderClipRect(renderer_, nullptr);
        render::Cursor id = render::Cursor::Arrow;
        float scale = 1;
        bool hq = false;
        if (session_) {
            const Session::CursorChoice c = session_->cursorAt(padX, padY);
            id = c.id;
            scale = c.scale;
            hq = c.hq;
        } else {
            scale = float(std::max(1, std::min(ow / 640, oh / 400)));
            id = static_cast<render::Cursor>(menu_->cursorId());
            hq = settings_.enhancedMenus();
        }
        if (session_ ? settings_.enhanced() : settings_.enhancedMenus()) scale = cursorSized(scale, oh);
        // A larger cursor on a TV (TV mode) and on the Steam Deck's small screen.
        if (gamepad_->tvMode(window_) || std::getenv("SteamDeck")) scale *= 1.5f;
        cursor_->draw(id, padX, padY, scale, hq);
        return;
    }
    // A resting long press that will give an attack order (platform/touch_controls.hpp): the game's attack cursor at
    // the point, twice the pointer's size so that it shows around the fingertip.
    if (float ax = 0, ay = 0; cursor_ && session_ && touch_ && !movies_->active() && touch_->longPressAim(ax, ay)) {
        SDL_SetRenderViewport(renderer_, nullptr);
        SDL_SetRenderClipRect(renderer_, nullptr);
        const Session::CursorChoice c = session_->cursorAt(ax, ay);
        cursor_->draw(render::Cursor::Attack, ax, ay, c.scale * 2, c.hq);
        return;
    }
    if (!cursor_ || !realMouse_) return;  // iPad: only for a connected mouse / trackpad
    // Desktop, mouse over the window: the system cursor shows the game's cursor (it keeps moving
    // when a frame is late); one-frame runs (--cursor-at, screenshots) and the iPad draw it.
    // (Windows + an AMD GPU in fullscreen, or Settings::cursorStyle / D2K_CURSOR_STYLE = game: no animated OS cursor -
    // the click-time freeze of issues #3 / #7 may involve it; the game draws the pointer, as on the iPad.)
    bool gameCursor = false;
    {
        std::string cs = settings_.cursorStyle;
        if (const char* e = std::getenv("D2K_CURSOR_STYLE"); e && *e) cs = e;
        gameCursor = cs == "game";
#ifdef _WIN32
        if (cs == "auto") gameCursor = render3d::gpuIsAmd() && window_mode::isFullscreen(window_);
#endif
        static int lastLogged = -1;
        if (lastLogged != int(gameCursor)) {
            lastLogged = int(gameCursor);
            SDL_Log("Pointer: %s", gameCursor ? "drawn by the game" : "the system cursor (animated)");
        }
    }
    // Stereo SBS (platform/stereo.hpp): the game draws the pointer into the frame's flat / UI layer - the layer both eyes
    // show - at the position of the window -> one eye's frame mapping (pointer.hpp windowToFrame); the system cursor
    // (one, at the window's position) hides.
    const bool stereo = stereoFrame_;
    const bool system = !kDevicePlatform && persist_ && !opt_.cursorAt && SDL_GetMouseFocus() == window_ && !systemCursorFailed_ && !gameCursor &&
                        !stereo;
    float x = 0, y = 0;
    if (opt_.cursorAt) {
        x = opt_.cursorAt->first;
        y = opt_.cursorAt->second;
    } else if (!cursorPosition(window_, settings_.fullscreen, x, y)) {  // platform/pointer.hpp (notch band)
        return;
    }
    // Mouse coordinates are window points; the renderer draws in output pixels.
    int ww = 0, wh = 0, ow = 0, oh = 0;
    SDL_GetWindowSize(window_, &ww, &wh);
    d2k::platform::currentRenderOutputSize(renderer_, &ow, &oh);
    if (stereo && !opt_.cursorAt) {  // (the same mapping as the mouse events)
        windowPointToFrame(window_, x, y);
    } else if (!opt_.cursorAt && ww > 0 && wh > 0) {
        x *= float(ow) / float(ww);
        y *= float(oh) / float(wh);
    }
    SDL_SetRenderViewport(renderer_, nullptr);
    SDL_SetRenderClipRect(renderer_, nullptr);
    render::Cursor id = render::Cursor::Arrow;
    float scale = 1;
    bool hq = false;
    if (session_ || split_) {
        Session::CursorChoice c;
        if (session_) c = session_->cursorAt(x, y);
        else if (!split_->pointerAt(x, y, c)) {  // (split screen: each half draws its gamepad's cursor itself)
            if (SDL_CursorVisible()) SDL_HideCursor();
            return;
        }
        id = c.id;
        scale = c.scale;
        hq = c.hq;
    } else {
        scale = float(std::max(1, std::min(ow / 640, oh / 400)));
        id = static_cast<render::Cursor>(menu_->cursorId());
        hq = settings_.enhancedMenus();
    }
    if (session_ || split_ ? settings_.enhanced() : settings_.enhancedMenus()) scale = cursorSized(scale, oh);  // Cursor size (not original; Original keeps game pixels)
    if (system) {
        // scale is in output pixels per cursor pixel: in points for the system cursor.
        const float outPerPt = ww > 0 ? float(ow) / float(ww) : 1.0f;
        if (cursor_->showSystem(id, scale / outPerPt, hq, SDL_GetWindowDisplayScale(window_))) {
            if (!SDL_CursorVisible()) SDL_ShowCursor();
            return;
        }
        systemCursorFailed_ = true;
    }
    if (SDL_CursorVisible()) SDL_HideCursor();
    cursor_->draw(id, x, y, scale, hq);
}

// Cursor size (not original; GitHub #20 - 4K / ultrawide screens): `base` = output pixels per cursor pixel as chosen
// above. Auto keeps it, but at least 1.5 from 1440p and 2 above 1600 px of output height; a percentage gives that size
// in screen points (one original cursor pixel per point x the percentage) on the battlefield and in the menus alike.
float App::cursorSized(float base, int outputH) const {
    const std::string& v = settings_.cursorSize;
    if (v == "auto" || v.empty()) return std::max(base, outputH > 1600 ? 2.0f : outputH >= 1440 ? 1.5f : 1.0f);
    const int pct = std::atoi(v.c_str());
    if (pct < 50 || pct > 400) return base;
    const float density = window_ ? std::max(1.0f, SDL_GetWindowPixelDensity(window_)) : 1.0f;
    return density * float(pct) / 100.0f;
}

// --install-from: unpack the Gruntmods installer (or reuse the copy) and use that data folder;
// --install-from-cd: the same from the original CD (platform/cd_import.hpp).
int App::runInstallFrom() {
    SDL_Log("Building the game data from %s ...", opt_.installFrom.c_str());
    int lastDecile = -1;
    const std::string current = opt_.dataDir.empty() ? settings_.dataDir : normalizeDataDir(opt_.dataDir);
    const auto progress = [&](const formats::nsis::Progress& p) {
        const int d = p.inputTotal ? int(p.inputDone * 10 / p.inputTotal) : 0;
        if (d != lastDecile) {
            lastDecile = d;
            SDL_Log("  %3d%%  %zu/%zu files", d * 10, p.filesDone, p.filesTotal);
        }
        return true;
    };
    // --install-from-cd, or a CD image / CD folder given to --install-from: the original CD.
    const ImportResult r = opt_.installFromCd || isCdSource(opt_.installFrom)
                               ? importCd(opt_.installFrom, opt_.gameDataRoot, progress)
                               : importInstaller(opt_.installFrom, current, opt_.gameDataRoot, progress);
    if (!r.ok) {
        SDL_Log("Install from %s failed: %s", opt_.installFrom.c_str(), r.error.c_str());
        return 1;
    }
    if (r.reused) SDL_Log("Using the existing copy %s", r.dataDir.c_str());
    else if (r.moviesOnly) SDL_Log("Added %zu cutscene files (%.1f MB) in %.1f s to %s", r.files, double(r.bytes) / 1e6, r.seconds, r.moviesDir.c_str());
    else SDL_Log("Unpacked %zu files (%.1f MB) in %.1f s -> %s", r.files, double(r.bytes) / 1e6, r.seconds, r.dataDir.c_str());
    if (r.dataDir.empty()) return 0;  // movies only, no data folder yet
    opt_.dataDir = r.dataDir;
    if (persist_ && opt_.gameDataRoot.empty() && settings_.dataDir != r.dataDir) {
        settings_.dataDir = r.dataDir;
        persistSettings();
    }
    return 0;
}

void App::startupMovie() {
    if (dataDir_.empty()) return;
    if (!opt_.movie.empty()) {
        const bool file = opt_.movie.find('.') != std::string::npos || opt_.movie.find('/') != std::string::npos;
        if (!(file ? movies_->playFile(opt_.movie) : movies_->play(opt_.movie, opt_.movieHouse, true)))
            SDL_Log("--movie %s: cannot play it", opt_.movie.c_str());
        return;
    }
    // FUN_00442580: the first start plays MVE_INTRO1 (Intro1.uil mve_intro1 -> MVE_INTRO2), later
    // starts MVE_INTRO3 (Intro3.uil: mve_fast, the title). The original then goes on to house
    // selection after the full intro; we return to the main menu.
    if (!persist_ || !opt_.map.empty() || opt_.loadSlot >= 0 || !settings_.introOnStartup) return;
    if (!settings_.introSeen) {
        if (movies_->play("mve_intro1")) {
            movies_->queue("mve_intro2");
            settings_.introSeen = true;
            persistSettings();
        }
    } else {
        movies_->play("mve_fast");
    }
}

int App::run() {
    if (opt_.mcp) return runMcp(opt_, toolDataDir());  // the editor's MCP server on stdin / stdout (docs/editor-mcp.md)
    // "Game rules (1998 CD data)" for multiplayer fingerprints (also the headless modes, which never reach loadData).
    formats::setCdRules106(opt_.cdRules >= 0 ? opt_.cdRules == 1 : settings_.cdRules != Settings::CdRules::Installed);
    if (!opt_.installFrom.empty()) {
        const int rc = runInstallFrom();
        if (rc != 0 || opt_.installOnly) return rc;
    }
    if (opt_.updateCheck) return AppUpdateChecker::instance().runBlocking([](const std::string& l) { SDL_Log("%s", l.c_str()); });
    if (opt_.artpackCheck || opt_.artpackInstall)
        return ArtPackDownloader::instance().runBlocking(opt_.artpackInstall, [](const std::string& l) { SDL_Log("%s", l.c_str()); });
    if (!opt_.httpGetUrl.empty())
        return httpGetToFile(opt_.httpGetUrl, opt_.httpGetOut, [](const std::string& l) { SDL_Log("%s", l.c_str()); });
    if (!opt_.coopTable.empty()) {  // --coop-table OUT [--coop-review DIR] (docs/multiplayer.md "Co-op modes")
        const std::string dir = toolDataDir();
        if (dir.empty()) {
            SDL_Log("--coop-table: no Dune 2000 data folder found (use --data DIR)");
            return 1;
        }
        const std::string t = coopTable(dir, opt_.coopReview);
        std::FILE* f = std::fopen(opt_.coopTable.c_str(), "wb");
        if (!f) return 1;
        std::fwrite(t.data(), 1, t.size(), f);
        std::fclose(f);
        SDL_Log("Co-op table: %s", opt_.coopTable.c_str());
        return 0;
    }
    if (!opt_.tileMapSrc.empty()) {  // --tile-map SRC.MAP --size WxH --out FILE (docs/large-maps.md; a development tool)
        const std::string dir = toolDataDir();
        std::string src = opt_.tileMapSrc;
        if (!std::filesystem::exists(src) && !dir.empty()) src = formats::findGameFile(formats::dataSubdir(dir, "maps"), opt_.tileMapSrc);
        if (src.empty() || opt_.tileMapW <= 0 || opt_.tileMapH <= 0 || opt_.tileMapOut.empty()) {
            SDL_Log("--tile-map SRC.MAP --size WxH --out FILE: missing or unknown argument");
            return 1;
        }
        const formats::MapFile big = game::tileMap(formats::loadMap(src), opt_.tileMapW, opt_.tileMapH);
        const std::vector<std::uint8_t> bytes = formats::writeMap(big);
        std::FILE* f = std::fopen(opt_.tileMapOut.c_str(), "wb");
        if (!f || std::fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) {
            if (f) std::fclose(f);
            SDL_Log("--tile-map: cannot write %s", opt_.tileMapOut.c_str());
            return 1;
        }
        std::fclose(f);
        SDL_Log("--tile-map: %s %dx%d -> %s", src.c_str(), big.width, big.height, opt_.tileMapOut.c_str());
        return 0;
    }
    if (!opt_.generateMap.empty() || !opt_.mapgenCheck.empty() || opt_.mapgenBench) return runMapgenTool(opt_, toolDataDir());
    if (opt_.wifiSelftest) return wifi::runSelfTest();  // headless: the Wi-Fi receiver over 127.0.0.1
    if (opt_.simtest) return runSimTest();
    if (opt_.mpHeadless && (opt_.mpHost || !opt_.mpJoin.empty())) return runMpHeadlessMode();
    if (!opt_.replay.empty() && opt_.replayVerify) return runReplayVerify();
    if (opt_.soundTest) return runSoundTest();
    if (!initVideo()) return 1;
    // (D2K_SMOKE_AUDIO=1 with SDL_AUDIO_DRIVER=dummy: a hidden test run with sound, for D2K_SOUND_LOG / D2K_SPEECH_LOG)
    if ((!opt_.smoke || std::getenv("D2K_SMOKE_AUDIO")) && !opt_.mute && opt_.menuScreenshot.empty()) audio_ = std::make_unique<Audio>();
    movies_->setAudio(audio_.get());

    // Our own labels follow the text language from the first page on (a --menu-screenshot page is built before the
    // first frame sets it).
    render::setUiLanguage(settings_.languageText.empty() ? settings_.language : settings_.languageText);
    std::vector<std::string> tried;
    const std::string dir = discoverDataDir(opt_.dataDir, settings_.dataDir, &tried);
    if (!dir.empty() && loadData(dir)) {
        if (persist_ && opt_.dataDir.empty() && settings_.dataDir != dir) {
            settings_.dataDir = dir;
            persistSettings();
        }
    } else {
        SDL_Log("No Dune 2000 data folder found");
        applyLanguage(settings_, {}, opt_.ps1Image, appMoviesDir(opt_.gameDataRoot));
        languageKey_ = languageKey(settings_);
        render::setUiLanguage(uiTextLanguage(settings_));
        menu_->triedDataDirs = tried;
        const bool wantsDataPage = !opt_.menuScreenshot.empty() && (opt_.menuPage.rfind("datadir", 0) == 0 || opt_.menuPage.rfind("wifi", 0) == 0);
        if ((opt_.smoke || !opt_.menuScreenshot.empty()) && !wantsDataPage) {
            SDL_Log("Failed to load game data: no data folder (use --data DIR)");
            return 1;
        }
    }

    // Safe start mode after a failed start (not for --safe-mode / Shift: the player asked for it): say so once, in the
    // front end's language.
    if (safeMode_ && safeReason_ == "the last start did not finish" && menu_) {
        render::setUiLanguage(uiTextLanguage(settings_));
        menu_->showNotice(render::tr("The last start failed - started in safe mode. Check Options \xe2\x86\x92 Graphics."));
    }

    // --render-previews OUTDIR: the shipped Graphics previews (platform/preset_previews.hpp).
    if (!opt_.renderPreviews.empty()) {
        if (!previews_) {
            SDL_Log("--render-previews: no game data (use --data DIR)");
            return 1;
        }
        return previews_->renderShippedSet(opt_.renderPreviews, settings_);
    }

    // --replay FILE: the replay viewer.
    if (!opt_.replay.empty() && !dataDir_.empty()) {
        std::string err;
        if (!startReplay(opt_.replay, err)) {
            SDL_Log("Replay: %s", err.c_str());
            if (opt_.smoke || !opt_.menuScreenshot.empty()) return 1;
            menu_->showNotice(err);
        }
    } else
    // --host / --join: the network game's connection phase (docs/multiplayer.md Phase B).
    if ((opt_.mpHost || !opt_.mpJoin.empty()) && !dataDir_.empty()) {
        std::string err;
        if (!netConnectStart(err)) {
            SDL_Log("Multiplayer: %s", err.c_str());
            menu_->showNotice(err);
        }
    } else
    // --map: straight into that mission, as before the menu existed.
    if (!opt_.map.empty() && !dataDir_.empty()) {
        GameStart start;
        start.map = opt_.map;
        start.mapFile = opt_.mapFile;
        if (opt_.readyBases >= 0) start.readyBasesRule = opt_.readyBases;
        start.tileset = opt_.tileset;
        start.title = opt_.mapFile.empty() ? opt_.map : opt_.mapFile;
        start.playAsSide = opt_.playAs;
        start.yourHouse = opt_.yourHouse;
        if (opt_.skirmish) {
            start.skirmish = true;
            start.title = std::string(render::tr("Skirmish")) + " - " + opt_.map;
            start.imperialGuardRule = opt_.imperialGuard;
            start.sk.playerHouse = opt_.skirmishHouse >= 0 ? opt_.skirmishHouse : settings_.skirmishHouse;
            start.sk.aiPlayers = opt_.skirmishAi > 0 ? std::clamp(opt_.skirmishAi, 1, 7) : settings_.skirmishAi;
            start.sk.techLevel = settings_.skirmishTech;
            start.sk.startingCredits = std::uint32_t(settings_.skirmishCredits);
            start.sk.difficulty = settings_.skirmishDifficulty;
            if (!opt_.splitScreen.empty()) {  // --split-screen: two players in this window (docs/split-screen.md)
                settings_.splitLayout = splitLayoutFrom(opt_.splitScreen);
                if (!opt_.splitRole.empty()) settings_.splitRole = splitRoleFrom(opt_.splitRole);
                start.split = SplitSecond{settings_.splitRole, settings_.splitHouse, settings_.splitColour, -1};
                start.sk.playerColor = settings_.skirmishColour;
                start.sk.aiPlayers = opt_.skirmishAi >= 0 ? std::min(opt_.skirmishAi, 7) : settings_.splitOpponents;
            }
            // --mp-local-sides: a multiplayer start without a network (hot-seat / debug); the
            // lobby rules are taken from this machine's settings once, here.
            if (!opt_.mpLocalSides.empty())
                start.mp = hotSeatStart(start, opt_.mpLocalSides, settings_, opt_.seed ? opt_.seed : 1u, opt_.mpColours);
            if (start.mp)  // --mp-teams: allied hot-seat players (transfers, co-op awareness screenshots)
                for (std::size_t k = 0; k < opt_.mpTeams.size() && k < start.mp->players.size(); ++k)
                    start.mp->players[k].team = opt_.mpTeams[k];
        }
        if (!startGame(start) && (opt_.smoke || !opt_.menuScreenshot.empty())) return 1;
        if (session_ && opt_.saveSlot >= 0) {
            std::string err;
            if (!session_->saveToSlot(opt_.saveSlot, err)) {
                SDL_Log("Save failed: %s", err.c_str());
                if (opt_.smoke || !opt_.menuScreenshot.empty()) return 1;
            }
        }
    } else if (opt_.loadSlot >= 0 && !dataDir_.empty()) {
        std::string err;
        if (!loadSavedGame(opt_.loadSlot, err)) {
            SDL_Log("Load failed: %s", err.c_str());
            if (opt_.smoke || !opt_.menuScreenshot.empty()) return 1;
            menu_->open(MenuPage::Load);
            menu_->loadError = err;
        }
    }

    // --menu-page NAME in a normal run (no --menu-screenshot): start on that page (e.g. "wifi" on an Apple TV started
    // from the Mac: docs/wifi-receive.md).
    if (opt_.menuScreenshot.empty() && !opt_.menuPage.empty() && !session_ && !netConnect_) {
        if (!menu_->openByName(opt_.menuPage)) SDL_Log("Unknown menu page '%s'", opt_.menuPage.c_str());
    }
    if (!opt_.menuScreenshot.empty()) {
        if (opt_.menuPage.rfind("pause", 0) == 0) {
            if (!gameSession()) {
                SDL_Log("--menu-page pause needs --map (or --load)");
                return 1;
            }
            const char* two = std::getenv("D2K_SPLIT_MENU");  // =2: split screen, player 2's menu
            (split_ && two && *two == '2' ? &split_->half(1) : gameSession())->showPausePage(opt_.menuPage);
        } else if (opt_.menuPage.empty() && opt_.loadSlot >= 0 && !session_ && menu_->page() == MenuPage::Campaign) {
            // --load N of a campaign-map save: its territory map as loaded.
        } else {
            session_.reset();
            if (opt_.menuPage.rfind("editor", 0) == 0) {
                // (the editor is opened below)
            } else if (opt_.menuPage != "loading" && !menu_->openByName(opt_.menuPage)) {
                SDL_Log("Unknown menu page '%s'", opt_.menuPage.c_str());
                return 1;
            }
            // --menu-page campaign-map[-a|-h|-o] --save N: a campaign-map save of that map.
            if (opt_.saveSlot >= 0 && opt_.map.empty() && menu_->campaignMapShown()) {
                std::string err;
                if (!menu_->saveCampaignMap(opt_.saveSlot, err)) {
                    SDL_Log("Save failed: %s", err.c_str());
                    return 1;
                }
            }
        }
    }

    // The map editor: --editor [MAP], --editor-selftest, --menu-page editor[-<fake model>] (docs/map-editor.md).
    if (!dataDir_.empty() && !session_ && (opt_.editor || opt_.menuPage.rfind("editor", 0) == 0)) {
        // The self-test never touches the player's folders: a temporary user maps folder unless one is given.
        if (opt_.editorSelftest && opt_.userMapsDir.empty())
            opt_.userMapsDir = (std::filesystem::temp_directory_path() / "d2k-editor-selftest").string();
        if (!openEditor(opt_.editorMap) && (opt_.smoke || !opt_.menuScreenshot.empty() || opt_.editorSelftest)) return 1;
        // A painted demo map (the self-test; D2K_EDITOR_DEMO=1 for screenshots).
        if (opt_.editorSelftest) {
            // D2K_EDITOR_SELFTEST_MAP=large|generated: the Test game on a 512 map / a generated map (docs/map-editor.md).
            const char* which = std::getenv("D2K_EDITOR_SELFTEST_MAP");
            if (!editor_->selftestExtras(which ? which : "")) return 1;
        } else if (std::getenv("D2K_EDITOR_DEMO") && opt_.editorMap.empty()) {
            editor_->buildDemo();
        }
        if (opt_.menuPage.rfind("editor-", 0) == 0) editor_->showFake(opt_.menuPage.substr(7));
        // Screenshots of an opened map: D2K_EDITOR_TAB=0..3 (3 = Mission), D2K_EDITOR_ROW=E<n> / C<n> (a Mission row).
        if (const char* t = std::getenv("D2K_EDITOR_TAB")) editor_->core().apply({editor::EditorAction::PaletteTab, 0, std::atoi(t)});
        if (const char* r = std::getenv("D2K_EDITOR_ROW"); r && (r[0] == 'E' || r[0] == 'C'))
            editor_->core().apply({editor::EditorAction::ScriptRow,
                                   (r[0] == 'E' ? editor::kScriptEventRow | editor::ItemId(std::atoi(r + 1) - 1) : editor::kScriptConditionRow | editor::ItemId(std::atoi(r + 1)))});
        // D2K_EDITOR_STAGE=<name> (screenshots of the plain panels): a dialog or panel opened on the real core.
        if (const char* stage = std::getenv("D2K_EDITOR_STAGE"); stage && *stage) editor_->stage(stage);
        if (opt_.editorSelftest && !editor_->requestTest()) {
            for (const editor::Issue& i : editor_->core().validation().issues)
                if (i.severity == editor::Issue::Error) SDL_Log("--editor-selftest: error: %s %s", i.text, i.args.empty() ? "" : i.args[0].c_str());
            SDL_Log("--editor-selftest: the map cannot be tested");
            return 1;
        }
    }
    const std::uint64_t selftestHash = editor_ ? editor_->document().contentHash() : 0;
    int selftestExit = 0;  // --editor-selftest: frames left before exiting

    startupMovie();

    int rc = 0;
    bool running = true;
    int framesLeft = opt_.frames;  // --frames: one-frame modes run this many frames
    std::vector<double> cpuMs, frameMs;
    Uint64 frameStart = SDL_GetTicksNS();
    // D2K_FRAME_LOG=FILE: per-frame times + sections (render/frame_probe.hpp); D2K_QUIT_AFTER=S: quit after S seconds.
    std::FILE* frameLog = nullptr;
    if (const char* e = std::getenv("D2K_FRAME_LOG"); e && *e) {
        frameLog = std::fopen(e, "w");
        render::FrameProbe::get().on = frameLog != nullptr;
    }
    const double quitAfter = std::getenv("D2K_QUIT_AFTER") ? std::atof(std::getenv("D2K_QUIT_AFTER")) : 0.0;
    const Uint64 runStart = SDL_GetTicksNS();
    Uint64 logLast = runStart, reportLast = runStart;
    if (persist_) watchdog::start();  // (opend2k.log notes a frame that never finishes: platform/watchdog.hpp)
    while (running) {
        const Uint64 cpuStart = SDL_GetTicksNS();
        watchdog::phase("events");
        if (quitAfter > 0 && double(cpuStart - runStart) / 1e9 > quitAfter) running = false;
        SDL_Event e;
        // Window points -> the frame's pixels: x 1 unless Render resolution: Full on Retina; stereo: from the eye picture
        // the pointer is in onto the logical frame (platform/pointer.hpp eventToFrame).
        for (auto& p : padScripts_) p->frame();  // --gamepad-script: this frame's virtual buttons / axes
        while (SDL_PollEvent(&e)) {
            eventToFrame(e, window_);  // mouse positions in the frame's pixels from here on (platform/pointer.hpp)
            if (e.type == SDL_EVENT_QUIT) running = false;
            if (audio_) {
                if (e.type == SDL_EVENT_AUDIO_DEVICE_REMOVED && !e.adevice.recording) audio_->deviceEvent(true);
                else if (e.type == SDL_EVENT_AUDIO_DEVICE_ADDED && !e.adevice.recording) audio_->deviceEvent(false);
                else if (e.type == SDL_EVENT_DID_ENTER_FOREGROUND || e.type == SDL_EVENT_WILL_ENTER_FOREGROUND)
                    audio_->foreground();
            }
            if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED || e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
                window_mode::onFocus(window_, e.type == SDL_EVENT_WINDOW_FOCUS_GAINED);  // (fullscreenTopmost)
            if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN ||
                e.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN) {
                int dw = 0, dh = 0, ww2 = 0, wh2 = 0;
                SDL_GetWindowSizeInPixels(window_, &dw, &dh);
                SDL_GetWindowSize(window_, &ww2, &wh2);
                SDL_Log("Window: %s - drawable %dx%d pixels, window %dx%d points, fullscreen %d",
                        e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ? "resized" : "fullscreen change", dw, dh, ww2, wh2,
                        window_mode::isFullscreen(window_) ? 1 : 0);
                if (e.type != SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) window_mode::logWindowState(window_, "fullscreen event");
            }
            // VSync and the frame limit again after the swapchain may have been rebuilt or the display mode changed
            // (PKgamer425, GitHub #89: after Alt+Tab or a Windows resolution change VSync / the FPS limit were gone
            // until a restart). applySync() runs on the next frame; it only sets what the settings already say.
            if (e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED || e.type == SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED ||
                e.type == SDL_EVENT_RENDER_DEVICE_RESET || e.type == SDL_EVENT_RENDER_TARGETS_RESET ||
                e.type == SDL_EVENT_WINDOW_FOCUS_GAINED || e.type == SDL_EVENT_WINDOW_RESTORED ||
                e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN || e.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN)
                syncApplied_ = false;
            if (e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED) retargetHdr();
            if (e.type == SDL_EVENT_WINDOW_HDR_STATE_CHANGED || e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED) updateHdrHeadroom(false);
            if constexpr (kAndroid) {
                // Android: the surface often starts smaller (system bars / cutout) and grows once immersive
                // fullscreen applies; the window's size in pixels was already the full size, so SDL sends no
                // PIXEL_SIZE_CHANGED and SDL_gpu (3.4) keeps the first, smaller Vulkan swapchain, which Android
                // then stretches: a cropped picture and taps in the wrong place. Re-setting the frames in flight
                // (the GPU renderer's 1) rebuilds the swapchain at the surface's current size.
                if (e.type == SDL_EVENT_WINDOW_RESIZED || e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
                    if (SDL_GPUDevice* dev = render3d::gpuDeviceOf(renderer_)) SDL_SetGPUAllowedFramesInFlight(dev, 1);
                // The system Back button / gesture (SDL: AC Back, SDL_HINT_ANDROID_TRAP_BACK_BUTTON) = Escape:
                // the in-game menu, a page back.
                if ((e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) && e.key.scancode == SDL_SCANCODE_AC_BACK) {
                    // TV remotes / air mice (docs/gamepad.md): in a game Back first deselects / cancels the cursor mode
                    // or placement; the in-game menu only when there is nothing to cancel.
                    if (session_ && !session_->paused() && session_->endState() == game::GameEnd::None &&
                        (session_->anyOwnUnitSelected() || session_->gamepadPlacing() || session_->attackMoveArmed())) {
                        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) session_->gamepadCancel();
                        continue;
                    }
                    e.key.scancode = SDL_SCANCODE_ESCAPE;
                    e.key.key = SDLK_ESCAPE;
                }
            }
            if (split_ && e.type >= SDL_EVENT_GAMEPAD_AXIS_MOTION && e.type <= SDL_EVENT_GAMEPAD_STEAM_HANDLE_UPDATED) {
                // A split screen game: the menus' object only follows which devices are there.
                if (e.type == SDL_EVENT_GAMEPAD_ADDED || e.type == SDL_EVENT_GAMEPAD_REMOVED) gamepad_->handleEvent(e);
                split_->handleEvent(e);
                continue;
            }
            if (gamepad_ && gamepad_->handleEvent(e)) continue;  // controllers (platform/gamepad.hpp)
            // (D2K_INPUT_CHECK=onsite sends finger events of its own in a one-frame run: Session::onSiteInputCheck)
            if (!persist_ && session_ && touch_ && e.type >= SDL_EVENT_FINGER_DOWN && e.type <= SDL_EVENT_FINGER_CANCELED &&
                std::getenv("D2K_INPUT_CHECK"))
                touch_->handleEvent(e, *session_, *ui_, window_);
            if (!persist_) continue;  // one-frame / recording runs take no input (hidden window)
            if (handleFullscreenShortcut(e)) continue;  // Alt+Enter / Ctrl+Cmd+F: menus, game, movies alike
            if (movies_->active()) {
                movies_->handleEvent(e);  // skip keys; nothing else gets input during a movie
                if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) swallowMouseUp_ = true;
                continue;
            }
            if (swallowMouseUp_ && e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                swallowMouseUp_ = false;  // the release of the click that skipped a movie
                continue;
            }
            if (split_) {
                noteRealMouse(e);
                split_->handleEvent(e);
                continue;
            }
            if (netConnect_ && !session_) {  // waiting for players / the start: Esc cancels
                if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) {
                    netConnect_.reset();
                    menu_->open(MenuPage::Main);
                }
                continue;
            }
            if (editor_ && !session_) {  // the map editor: the Ui (its panels) and the editor screen
                ui_->handleEvent(e);
                editor_->handleEvent(e);
                continue;
            }
            const bool sessionInput = session_ && !session_->paused() && session_->endState() == game::GameEnd::None;
            // Touch (iPad; a touch screen elsewhere): SDL turns touches into mouse events with
            // which == SDL_TOUCH_MOUSEID. Menus use those; in a game the gestures are read from
            // the finger events instead (platform/touch_controls.hpp).
            const bool finger = e.type == SDL_EVENT_FINGER_DOWN || e.type == SDL_EVENT_FINGER_UP ||
                                e.type == SDL_EVENT_FINGER_MOTION || e.type == SDL_EVENT_FINGER_CANCELED;
            const bool directTouch = finger && SDL_GetTouchDeviceType(e.tfinger.touchID) == SDL_TOUCH_DEVICE_DIRECT;
            SDL_MouseID mouseId = 0;
            if (e.type == SDL_EVENT_MOUSE_MOTION) mouseId = e.motion.which;
            else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) mouseId = e.button.which;
            else if (e.type == SDL_EVENT_MOUSE_WHEEL) mouseId = e.wheel.which;
            const bool touchMouse = mouseId == SDL_TOUCH_MOUSEID;
            // The last device used wins (docs/gamepad.md): a real mouse moving > 4 px or clicking takes over from a gamepad.
            if (gamepad_ && gamepad_->active() && !touchMouse && mouseId != kPadMouseId &&
                ((e.type == SDL_EVENT_MOUSE_MOTION && std::abs(e.motion.xrel) + std::abs(e.motion.yrel) > 4) ||
                 e.type == SDL_EVENT_MOUSE_BUTTON_DOWN))
                gamepad_->mouseUsed();
            noteRealMouse(e);
            if (sessionInput && directTouch) {
                touch_->handleEvent(e, *session_, *ui_, window_);
                continue;
            }
            if (sessionInput && touchMouse) continue;
            if (sessionInput && gamepad_ && !touchMouse && gamepad_->airMouseEvent(e, *session_, *ui_)) continue;  // TV remotes
            if (!sessionInput && finger) touch_->reset();
            if (sessionInput && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) session_->setTouchInput(false);
            if (sessionInput) {
                session_->handleEvent(e);
                if (e.type == SDL_EVENT_MOUSE_MOTION) ui_->handleEvent(e);
            } else {
                ui_->handleEvent(e);
                if (!session_ && menu_ && menu_->page() == MenuPage::Workshop) menu_->workshopEvent(e);
                if (session_) session_->handleEvent(e);  // ignored while paused; keeps the camera keys alive after the end
            }
        }
        // Gamepad (platform/gamepad.hpp): battle input while the game takes input, else the menus / pause menu / end
        // prompt. A scripted run (--gamepad-script) runs on a fixed 1/60 s clock.
        if (gamepad_ && !split_ && !movies_->active()) {
            const Uint64 nowNs = SDL_GetTicksNS();
            double dt = padLastNs_ ? double(nowNs - padLastNs_) / 1e9 : 0.0;
            padLastNs_ = nowNs;
            if (!padScripts_.empty()) dt = 1.0 / 60.0;
            dt = std::clamp(dt, 0.0, 0.1);
            settings_.autoTvActive = settings_.tvMode == Settings::TvMode::Auto && gamepad_->tvMode(window_);
            if (session_ && !session_->paused() && session_->endState() == game::GameEnd::None) gamepad_->updateGame(*session_, *ui_, dt);
            else if (session_ || !netConnect_) gamepad_->updateMenu(*ui_, session_.get(), dt);
            if (gamepad_->active() != padWasActive_) {
                padWasActive_ = gamepad_->active();
                if (padWasActive_ && SDL_CursorVisible()) SDL_HideCursor();
            }
        }
        // D2K_TEST_FULLSCREEN=F[,F...] (tests): toggles fullscreen in loop iteration F (resizeFlush smoke tests).
        if (static const char* fs = std::getenv("D2K_TEST_FULLSCREEN"); fs && *fs) {
            static int loopNo = 0, testWinW = 0, testWinH = 0;  // (the windowed size before the toggle into fullscreen)
            for (const char* q = fs; q && *q; q = std::strchr(q, ',') ? std::strchr(q, ',') + 1 : nullptr)
                if (std::atoi(q) == loopNo) {
                    SDL_Log("Test fullscreen toggle (iteration %d)", loopNo);
                    if (!settings_.fullscreen) SDL_GetWindowSize(window_, &testWinW, &testWinH);
                    setFullscreen(!settings_.fullscreen);
                    // (the compositor may not change the size at once - or at all in a one-frame run: force the windowed
                    // size it had before, so the test exercises the resize without changing the size it ends with; it used
                    // to force 1200 / 1400 x 800, which read like a restore bug in the log)
                    if (!settings_.fullscreen && !window_mode::isFullscreen(window_) && testWinW > 0) {
                        int w = 0, h = 0;
                        SDL_GetWindowSize(window_, &w, &h);
                        if (w != testWinW || h != testWinH) SDL_SetWindowSize(window_, testWinW, testWinH);
                    }
                }
            ++loopNo;
        }
        // D2K_TEST_CLICK=X,Y,F[;X,Y,F...] (tests of one-frame runs, which take no real input): left clicks on
        // the menu at output pixel X,Y - pressed in frame F, released in frame F+1. X,Y,F,1: a quick tap, pressed and released
        // within frame F (as on a slow phone).
        if (static const char* clicks = std::getenv("D2K_TEST_CLICK"); clicks && *clicks && !session_) {
            static int frameNo = 0;
            float cx = 0, cy = 0;
            int at = 0;
            for (const char* click = clicks; click && *click; click = std::strchr(click, ';') ? std::strchr(click, ';') + 1 : nullptr)
            if (int quick = 0; std::sscanf(click, "%f,%f,%d,%d", &cx, &cy, &at, &quick) >= 3 && (frameNo == at || (!quick && frameNo == at + 1))) {
                SDL_Event m{};
                m.type = SDL_EVENT_MOUSE_MOTION;
                m.motion.x = cx;
                m.motion.y = cy;
                ui_->handleEvent(m);
                SDL_Event b{};
                b.type = frameNo == at ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                b.button.button = SDL_BUTTON_LEFT;
                b.button.down = frameNo == at;
                b.button.clicks = 1;
                b.button.x = cx;
                b.button.y = cy;
                ui_->handleEvent(b);
                if (quick) {
                    b.type = SDL_EVENT_MOUSE_BUTTON_UP;
                    b.button.down = false;
                    ui_->handleEvent(b);
                }
                SDL_Log("Test click %s at %.0f,%.0f (frame %d)", frameNo == at ? "down" : "up", cx, cy, frameNo);
            }
            ++frameNo;
        }

        finishFullscreenShortcut();
        enterBackground(background_);
        // Options changed in the pause menu are saved when it closes, not only when the game is left (a crash or a killed app
        // would lose them).
        if (const bool open = session_ && session_->paused(); open != pauseMenuWasOpen_) {
            if (!open) persistSettings();
            pauseMenuWasOpen_ = open;
        }
        if (inBackground_) {  // iPad in the background: no drawing, just wait
            SDL_Delay(100);
            continue;
        }
        watchdog::phase("window size / render scale");
        flushAfterResize();
        if (skipFrames_ > 0) {  // resizeFlush skip / wait: nothing is drawn or presented while the window settles
            watchdog::phase("window size: skipped frame");
            SDL_Delay(16);
            if (--skipFrames_ == 0) {
                SDL_Log("Window: size change settled - drawing again");
                applyPresentMode();  // (the swapchain may have been re-made)
            }
            watchdog::beat();
            continue;
        }
        applyRenderScale();
        watchdog::phase("begin frame");
        beginFrame();
        watchdog::phase("draw (menu / game / movie)");
        // Our own labels (render/ui_text.hpp) follow the text language.
        render::setUiLanguage(uiTextLanguage(settings_));
        if (movies_->active()) {
            if (menu_ && !session_) menu_->pollNetDuringMovie();  // (a cutscene watched from the lobby: stay connected)
            if (session_ && session_->endMovieActive()) session_->update();  // (the end movie of a co-op game: the lockstep goes on)
            movies_->render(*ui_);
        } else if (split_) {
            if (!splitFrame()) return 1;
        } else if (session_) {
            const bool sessionInput = !session_->paused() && session_->endState() == game::GameEnd::None;
            if (sessionInput) touch_->update(*session_, *ui_);
            else touch_->reset();
            // A failure inside the game (e.g. the 3D mode's first frame running out of memory): back to the menu
            // with a message instead of a dead window (issue #3).
            std::string gameError;
            try {
                {
                    render::FrameProbe::Scope ps("update");
                    session_->update();
                }
                ui_->beginFrame();
                {
                    render::FrameProbe::Scope ps("render");
                    session_->render(*ui_);
                }
                // On-screen touch buttons: always on the iPad, elsewhere once a touch screen was used (D2K_TOUCH_BAR=1:
                // always, for screenshots of the tablet / Graphics: Original bar on the Mac).
                static const bool forceTouchBar = std::getenv("D2K_TOUCH_BAR") != nullptr;
                if (sessionInput && ((kTouchPlatform && !settings_.tvLayout()) || touch_->used() || session_->phoneLayout() ||
                                     forceTouchBar))
                    touch_->draw(*session_, *ui_);  // (the TV layout: only once the screen was touched)
                if (sessionInput && gamepad_) gamepad_->drawGame(*session_, *ui_);
                ui_->endFrame();
            } catch (const std::exception& e) {
                gameError = e.what();
            }
            if (!gameError.empty()) {
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "The game stopped: %s", gameError.c_str());
                const std::string title = session_->start().title.empty() ? session_->start().map : session_->start().title;
                ui_->endFrame();
                session_.reset();
                SDL_FlushRenderer(renderer_);
                if (SDL_GPUDevice* dev = render3d::gpuDeviceOf(renderer_)) SDL_WaitForGPUIdle(dev);
                if (opt_.smoke || !opt_.menuScreenshot.empty() || !opt_.screenshot.empty()) return 1;
                menu_->open(MenuPage::Main);
                menu_->showNotice(render::trf("%s stopped: %s", uiUtf8(title).c_str(), uiUtf8(gameError).c_str()));
            }
        } else if (editor_) {
            editorFrame();
        } else if (netConnect_) {
            netConnectFrame();
        } else {
            // The same snapshot must serve a match, its saves and the lobby it returns to.
            // Apply the new selection between menu frames, once outside the mod list.
            const auto page = menu_->page();
            if (loadedModRevision_ != settings_.modRevision && !dataDir_.empty() && !menu_->editingMods() &&
                (page == MenuPage::Options || page == MenuPage::Graphics || page == MenuPage::Main || page == MenuPage::Original)) {
                if (loadData(dataDir_)) {
                    if (page == MenuPage::Original) menu_->open(MenuPage::Main);
                    persistSettings();
                }
            }
            if (previews_) previews_->work();  // offscreen, between the menu frames
            const bool loadingShot = !opt_.menuScreenshot.empty() && opt_.menuPage == "loading";
            const MenuResult res = loadingShot ? MenuResult{} : menu_->frame();
            if (loadingShot) drawLoadingPicture(render::tr("Mission briefing"));
            if (res.kind == MenuResult::Quit) running = false;
            if (res.kind == MenuResult::NetStart) {  // a lobby's game starts: netConnectFrame loads it next frame
                netConnect_ = menu_->takeNet();
                persistSettings();
            }
            if (menu_->wantSave) {  // e.g. the first-run welcome page's choice
                menu_->wantSave = false;
                persistSettings();
            }
            // A new language (Options or the data-folder page): reload
            // the front end's font, texts, sounds and movie names, back on the options page.
            if (languageKey(settings_) != languageKey_ && res.kind == MenuResult::None) {
                const bool fromDataPage = menu_->page() == MenuPage::DataDir;
                const bool fromArtPack = menu_->page() == MenuPage::ArtPack;  // (the AI voices were downloaded)
                persistSettings();
                if (dataDir_.empty()) {
                    applyLanguage(settings_, {}, opt_.ps1Image, appMoviesDir(opt_.gameDataRoot));
                    languageKey_ = languageKey(settings_);
                } else if (loadData(dataDir_)) {
                    // Changing the PS1 disc reloads languages too. Keep Classic's new preview visible,
                    // or let the receiver finish reporting a device import.
                    if (menu_->page() != MenuPage::Graphics && menu_->page() != MenuPage::WifiReceive)
                        menu_->open(fromDataPage ? MenuPage::DataDir : fromArtPack ? MenuPage::ArtPack : MenuPage::Options);
                }
            }
            if (res.kind == MenuResult::DataDirChosen) {
                // Received over Wi-Fi (menu_wifi.cpp): stay on that page (more files may follow: cutscenes, saves).
                const bool fromWifi = menu_->page() == MenuPage::WifiReceive;
                if (loadData(res.dataDir)) {
                    settings_.dataDir = res.dataDir;
                    persistSettings();
                    menu_->open(fromWifi ? MenuPage::WifiReceive : MenuPage::Main);
                }
            }
            if (res.kind == MenuResult::Load) {
                persistSettings();
                std::string err;
                if (!loadSavedGame(res.slot, err)) {
                    SDL_Log("Load failed: %s", err.c_str());
                    menu_->open(MenuPage::Load);
                    menu_->showNotice(saveErrorText(err));
                }
            }
            if (res.kind == MenuResult::WatchReplay) {
                std::string err;
                if (!startReplay(res.path, err)) menu_->showNotice(render::trf("Could not play the replay: %s", uiUtf8(err).c_str()));
            }
            if (res.kind == MenuResult::Editor) {
                if (!openEditor(res.path)) menu_->showNotice(render::trf("Could not open the map editor: %s", uiUtf8(startError_).c_str()));
            }
            if (res.kind == MenuResult::Start) {
                persistSettings();
                if (!startGame(res.start))
                    menu_->showNotice(render::trf("Could not start %s: %s", uiUtf8(res.start.title.empty() ? res.start.map : res.start.title).c_str(),
                                                  saveErrorText(startError_).c_str()));
            }
        }

        if (static const char* sc = std::getenv("D2K_SPLIT_CHECK"); sc && std::strncmp(sc, "after", 5) == 0 && splitAfterCheck(rc)) running = false;
        if (Session* game = gameSession()) {
            if (std::string n = game->takeNotice(); !n.empty()) {
                gameNotice_ = std::move(n);
                gameNoticeSince_ = SDL_GetTicks();
            }
            drawGameNotice();
            drawMusicToast();
        }
        updateMouseConfine();
        if (!movies_->active()) drawCursor();
        else if (cursor_ && SDL_CursorVisible()) SDL_HideCursor();  // (the system cursor: none over a movie)
        if (!render3d::gpuDeviceLost()) drawPerfOverlay();
        if (handleLostGpu()) {
            running = false;
            rc = 1;
            break;
        }
        const bool lastFrame = framesLeft <= 1;
        std::string shot = !lastFrame ? std::string() : !opt_.menuScreenshot.empty() ? opt_.menuScreenshot : opt_.screenshot;
        // D2K_MP_SHOT=PATH,TICK (windowed network games, docs/multiplayer-testing.md): one screenshot once the game
        // reaches that tick, then the game is left (the others see the leave).
        if (static const char* mpShot = std::getenv("D2K_MP_SHOT"); mpShot && session_ && session_->isNetGame()) {
            static bool taken = false;
            const std::string spec = mpShot;
            const auto comma = spec.rfind(',');
            const std::uint32_t at = comma == std::string::npos ? 300u : std::uint32_t(std::atoi(spec.c_str() + comma + 1));
            if (!taken && session_->gameTicks() >= at) {
                taken = true;
                shot = spec.substr(0, comma);
                running = false;
            }
        }
        if (!opt_.recordDir.empty() && gameSession()) {  // --record: every frame (D2K_RECORD_FROM=N: from frame N on;
                                                    // D2K_RECORD_EVERY=K: every K-th frame from there)
            static const int from = [] { const char* e = std::getenv("D2K_RECORD_FROM"); return e ? std::atoi(e) : 0; }();
            static const int every = [] { const char* e = std::getenv("D2K_RECORD_EVERY"); return e ? std::max(1, std::atoi(e)) : 1; }();
            char name[32];
            SDL_snprintf(name, sizeof name, "/frame_%05d.bmp", recordFrame_);
            if (recordFrame_ >= from && (recordFrame_ - from) % every == 0) shot = opt_.recordDir + name;
            ++recordFrame_;
        }
        // D2K_ASSISTANT_SHOTS=DIR: the editor after every step an AI assistant applied over the live link (docs/editor-mcp.md).
        if (static const char* aiShots = std::getenv("D2K_ASSISTANT_SHOTS"); aiShots && *aiShots && editor_ && !session_) {
            static int seen = 0;
            if (const int n = editor_->link().requests(); n != seen) {
                seen = n;
                char name[48];
                SDL_snprintf(name, sizeof name, "/assistant-%03d.bmp", n);
                shot = std::string(aiShots) + name;
            }
        }
        // D2K_EDITOR_SHOTS=DIR (--editor-selftest): the Test game at tick 150 and the editor right after the return.
        if (static const char* edShots = std::getenv("D2K_EDITOR_SHOTS"); edShots && *edShots && opt_.editorSelftest) {
            static bool gameShot = false;
            if (session_ && !gameShot && session_->gameTicks() >= 150) {
                gameShot = true;
                shot = std::string(edShots) + "/test-game.bmp";
            }
            if (!session_ && editor_ && selftestExit == 1) shot = std::string(edShots) + "/after-test.bmp";
        }
        perfCpuEnd_ = SDL_GetTicksNS();
        Uint64 presentedNs = perfCpuEnd_;
        if (opt_.frames > 1) cpuMs.push_back(double(perfCpuEnd_ - cpuStart) / 1e6);
        if (!shot.empty() && !hdrExtended_) resolveFrame();  // SDR: the shot shows the display adjustments
        else if (!shot.empty()) composeStereo();               // (EDR SBS: the shot reads the composed canvas)
        if (!shot.empty() && !saveScreenshot(shot)) {
            SDL_Log("Screenshot failed: %s", SDL_GetError());
            rc = 1;
        }
        {
            render::FrameProbe::Scope ps("present");
            watchdog::phase("present (SDL_RenderPresent)");
            presentFrame();
            presentedNs = SDL_GetTicksNS();
            watchdog::phase("frame pacing / sound");
        }
        if (selftestExit > 0 && --selftestExit == 0) running = false;
        if (!syncApplied_ || appliedVsync_ != settings_.vsync) applySync();
        {
            // Frame pacing (platform/frame_pacing.hpp): the frame limit (Settings::fpsLimit; also under vsync when it is
            // below the refresh rate), else the display rate - under vsync too, just above it (a composited present does
            // not always wait), and when vsync is wanted but unavailable; Unlimited runs uncapped.
            const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_));
            const FramePace pace = framePace(fpsLimitNow(mode ? mode->refresh_rate : 0.0f), vsync_, mode ? mode->refresh_rate : 0.0f);
            float paceHz = pace.hz;
            bool precise = pace.precise;
            // Throttle hard when nothing moves fast: menus, the lobby, a paused game, an unfocused or minimized window.
            // Never stall an active networked lockstep match to 10/30 Hz: a minimized/unfocused peer that stops
            // polling/flushing for 33-100 ms inflates RTT/jitter and forces adaptive input delay up for everyone.
            const bool oneFrameMode = opt_.smoke || opt_.frames > 1 || !shot.empty() || !opt_.menuScreenshot.empty() || !opt_.recordDir.empty();
            if (!oneFrameMode) {
                const SDL_WindowFlags wf = SDL_GetWindowFlags(window_);
                const bool activeNet = session_ && session_->isNetGame() && !session_->paused();
                float cap = 0;
                if (wf & SDL_WINDOW_MINIMIZED) cap = activeNet ? 60.0f : 10.0f;
                else if (!(wf & SDL_WINDOW_INPUT_FOCUS)) cap = activeNet ? 0.0f : 30.0f;
                else if (split_ ? split_->state().menuOf >= 0 || split_->state().padLost[0] || split_->state().padLost[1]
                                : !session_ || session_->paused())
                    cap = 30.0f;
                if (cap > 0 && (paceHz <= 0 || cap < paceHz)) {
                    paceHz = cap;
                    precise = false;
                }
            }
            // (frame_pacing.hpp paceStep: never more than a frame ahead, restarted when the cap changes - GitHub #89)
            if (const Uint64 wait = paceStep(frameClock_, paceHz, SDL_GetTicksNS()); wait > 0) {
                if (precise) SDL_DelayPrecise(wait);
                else SDL_DelayNS(wait);  // (a safety cap or a throttle: no spinning)
            }
        }
        {
            render::FrameProbe::Scope ps("sound");
            updateSound();
        }
        watchdog::beat();
        if (persist_ && !frameLog) {
            const Uint64 now = SDL_GetTicksNS();
            reportFrame(double(now - reportLast) / 1e6, double(perfCpuEnd_ - cpuStart) / 1e6, double(presentedNs - perfCpuEnd_) / 1e6);
            reportLast = now;
        }
        if (settings_.perfOverlay) {
            const Uint64 now = SDL_GetTicksNS();
            if (perfFrameMs_.size() < 120) {
                perfFrameMs_.push_back(0);
                perfCpuMs_.push_back(0);
            }
            perfAt_ %= perfFrameMs_.size();
            perfFrameMs_[perfAt_] = float(double(now - perfLast_) / 1e6);
            perfCpuMs_[perfAt_] = float(double(perfCpuEnd_ - cpuStart) / 1e6);
            ++perfAt_;
            perfLast_ = now;
        } else {
            perfLast_ = SDL_GetTicksNS();
        }
        if (frameLog) {
            render::FrameProbe& fp = render::FrameProbe::get();
            const Uint64 now = SDL_GetTicksNS();
            std::fprintf(frameLog, "%.3f cpu %.2f frame %.2f ticks %d", double(now - runStart) / 1e9,
                         double(perfCpuEnd_ - cpuStart) / 1e6, double(now - logLast) / 1e6, fp.ticks);
            for (int i = 0; i < fp.count; ++i)
                if (fp.sections[std::size_t(i)].ns > 20000)  // > 0.02 ms
                    std::fprintf(frameLog, " %s %.2f", fp.sections[std::size_t(i)].name, double(fp.sections[std::size_t(i)].ns) / 1e6);
            std::fputc('\n', frameLog);
            fp.reset();
            logLast = now;
        }
        if (opt_.frames > 1) {
            const Uint64 now = SDL_GetTicksNS();
            frameMs.push_back(double(now - frameStart) / 1e6);
            frameStart = now;
        }
        if constexpr (kDevicePlatform) {  // the terrain, the tiles and the first pictures are built: give back what that needed
            static const Session* of = nullptr;
            static int shown = 0;
            static std::uint32_t tick = 0;  // (a restarted or loaded game may stand at the old one's address)
            const std::uint32_t t = gameSession() ? std::uint32_t(gameSession()->world().gameTicks()) : 0;
            if (gameSession() != of || t < tick) of = gameSession(), shown = 0;
            tick = t;
            if (of && ++shown == 60) render::mem::releaseFreeMemory();
        }
        if (const Session* g = render::mem::enabled() ? gameSession() : nullptr) {  // D2K_MEM=1: every 5000 ticks of a game
            static std::uint32_t last = 0;
            const std::uint32_t part = g->world().gameTicks() / 5000;
            if (part > last) render::mem::checkpoint(("tick " + std::to_string(g->world().gameTicks())).c_str());
            last = part;
        }
        if ((opt_.smoke || !opt_.menuScreenshot.empty()) && --framesLeft <= 0) {
            running = false;
            render::mem::checkpoint(gameSession() ? "game frame" : "menu frame");
            // D2K_MEM_RELOADS=N (with D2K_MEM=1): leave the game and start the same one again N times, one
            // frame each - memory must return to the same level (docs/memory.md).
            static int reloads = [] { const char* e = std::getenv("D2K_MEM_RELOADS"); return e ? std::atoi(e) : 0; }();
            if (gameSession() && reloads > 0) {
                --reloads;
                const GameStart start = gameSession()->start();
                session_.reset();
                split_.reset();
                SDL_FlushRenderer(renderer_);
                if (SDL_GPUDevice* dev = render3d::gpuDeviceOf(renderer_)) SDL_WaitForGPUIdle(dev);
                render::mem::checkpoint("game closed");
                if (startGame(start)) {
                    running = true;
                    framesLeft = 1;
                }
            }
            if (opt_.frames > 1 && cpuMs.size() > 10) {
                // Frame-time report (skip the first frames: texture uploads, warm-up).
                auto report = [](const char* what, std::vector<double> v) {
                    v.erase(v.begin(), v.begin() + 5);
                    std::sort(v.begin(), v.end());
                    double sum = 0;
                    for (double x : v) sum += x;
                    SDL_Log("%s: avg %.2f ms, p50 %.2f, p95 %.2f, max %.2f (%zu frames)", what, sum / double(v.size()),
                            v[v.size() / 2], v[v.size() * 95 / 100], v.back(), v.size());
                };
                report("CPU update+render", cpuMs);
                report("Frame (incl. present/vsync)", frameMs);
            }
        }

        if (split_) {
            static const bool check = std::getenv("D2K_SPLIT_CHECK") != nullptr;
            if (const auto code = split_->checkResult()) {  // (tests: the scenario decides)
                rc = *code;
                if (opt_.screenshot.empty()) running = false;  // (--screenshot: the last of --frames is still wanted)
            } else if (!check && !splitResult()) {
                running = false;
            }
        }
        if (session_) {
            const SessionResult r = session_->result();
            if (r == SessionResult::QuitApp) running = false;
            if (r == SessionResult::LoadGame) {
                const int slot = session_->loadSlot();
                const GameStart start = session_->start();
                session_.reset();
                persistSettings();  // the day / night cycle phase (Settings::cyclePhase)
                touch_->reset();
                if (gamepad_) gamepad_->reset();
                std::string err;
                if (!loadSavedGame(slot, err)) {
                    SDL_Log("Load failed: %s", err.c_str());
                    if (!dataDir_.empty()) menu_->returnFromGame(start, false);
                    menu_->open(MenuPage::Load);
                    menu_->showNotice(saveErrorText(err));
                }
            }
            // --editor-selftest: 200 ticks of the Test game, then back to the editor.
            const bool selftestDone = opt_.editorSelftest && session_->start().editorTest && session_->gameTicks() >= 200;
            if ((r == SessionResult::QuitToMenu || selftestDone) && session_->start().editorTest && editor_) {
                const game::GameEnd end = session_->endState();
                session_.reset();
                SDL_FlushRenderer(renderer_);
                if (SDL_GPUDevice* dev = render3d::gpuDeviceOf(renderer_)) SDL_WaitForGPUIdle(dev);
                touch_->reset();
                if (gamepad_) gamepad_->reset();
                editor_->resumeAfterTest(end == game::GameEnd::Won    ? render::tr("The test game ended: won")
                                         : end == game::GameEnd::Lost ? render::tr("The test game ended: lost")
                                                                      : render::tr("The test game ended: left"));
                if (opt_.editorSelftest) {
                    const bool same = editor_->document().contentHash() == selftestHash;
                    SDL_Log("--editor-selftest: back in the editor after %s, document %s", selftestDone ? "200 ticks" : "the game ended",
                            same ? "unchanged" : "CHANGED");
                    rc = same ? 0 : 1;
                    selftestExit = 3;  // a few editor frames (the screenshot after the return), then exit
                }
                continue;
            }
            if (r == SessionResult::QuitToMenu) {
                const GameStart start = session_->start();
                const bool won = session_->endState() == game::GameEnd::Won;
                const bool ended = session_->endState() != game::GameEnd::None;
                const game::ScoreInput score = session_->scoreInput();
                // A finished network match keeps its connection for the result page's "Back to lobby": the lockstep
                // ends now (the others play on), the socket stays (docs/multiplayer.md section 15). A player who left
                // mid-game leaves the room as before.
                std::shared_ptr<NetGame> net = ended ? session_->netConnection() : nullptr;
                session_.reset();
                if (net) net->endSession();
                persistSettings();  // the day / night cycle phase (Settings::cyclePhase)
                touch_->reset();
                if (gamepad_) gamepad_->reset();
                // Skirmish: the result page follows an abort too (FUN_004738b0 ABORT_MP_GAME -> SCORE).
                if (!dataDir_.empty()) menu_->returnFromGame(start, won, ended || start.skirmish ? &score : nullptr, std::move(net));
            }
        }
    }
    if (frameLog) std::fclose(frameLog);
    persistSettings();
    return rc;
}

bool App::openEditor(const std::string& map) {
    startError_.clear();
    session_.reset();
    editor_ = std::make_unique<EditorScreen>(renderer_, *ui_, settings_, dataDir_, userMapsDir(opt_.userMapsDir, persist_));
    std::string err;
    if (!editor_->open(map, err)) {
        SDL_Log("Map editor: %s", err.c_str());
        startError_ = err;
        if (!map.empty() && editor_->open({}, err)) {
            editor_->core().showError(render::trf("Could not open the map: %s", startError_.c_str()));
            return true;
        }
        editor_.reset();
        return false;
    }
    return true;
}

void App::editorFrame() {
    int w = 0, h = 0;
    SDL_GetCurrentRenderOutputSize(renderer_, &w, &h);
    ui_->beginFrame();
    EditorScreen::Result res = EditorScreen::Result::None;
    try {
        res = editor_->frame(w, h);
    } catch (const std::exception& e) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Map editor: %s", e.what());
        editor_->core().showError(e.what());
    }
    ui_->endFrame();
    if (res == EditorScreen::Result::Close) {
        editor_.reset();
        if (menu_) {
            menu_->refreshUserMaps();
            if (menu_->page() != MenuPage::Workshop) menu_->open(MenuPage::Main);
        }
        return;
    }
    if (res == EditorScreen::Result::StartTest) {
        // Two sets of game art are never alive together (docs/memory.md): the editor's view goes first.
        editor_->release();
        SDL_FlushRenderer(renderer_);
        if (SDL_GPUDevice* dev = render3d::gpuDeviceOf(renderer_)) SDL_WaitForGPUIdle(dev);
        const bool reveal = opt_.reveal;
        opt_.reveal = reveal || editor_->core().testOptions.reveal;
        const GameStart start = editor_->testStart();
        const bool ok = startGame(start);
        opt_.reveal = reveal;
        if (!ok) editor_->resumeAfterTest(render::trf("Could not start the test game: %s", startError_.c_str()));
    }
}

}  // namespace d2k::platform
