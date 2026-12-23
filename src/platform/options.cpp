#include "platform/options.hpp"
#include "platform/settings.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace d2k::platform {

Options parseArgs(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) o.rawArgs.emplace_back(argv[i]);  // (opend2k.log's header)
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        try {
            bool rest = false, rest2 = false;
            if (a == "--mods" || a == "--no-mods") {
                auto& mods = o.modOverride.emplace();
                if (a == "--mods") {
                    const auto list = next();
                    for (std::size_t p = 0; p < list.size();) {
                        const auto end = std::min(list.size(), list.find(',', p));
                        if (p < end) mods.push_back(list.substr(p, end - p));
                        p = end + 1;
                    }
                }
                continue;
            }
            if (a == "--cd-rules") {  // (outside the chain below: MSVC's nesting limit, C1061)
                const std::string v = next();
                o.cdRules = v == "1.06" || v == "106" ? 1 : v == "1.00" || v == "100" ? 0 : -1;
                continue;
            }
            if (a == "--your-house") {  // "Your house" (not original): atreides|harkonnen|ordos or 0..2 (outside the chain: C1061)
                std::string v = next();
                for (auto& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                o.yourHouse = v == "atreides" || v == "a" || v == "0" ? 0 : v == "harkonnen" || v == "h" || v == "1" ? 1
                              : v == "ordos" || v == "o" || v == "2" ? 2 : -1;
                continue;
            }
            if (a == "--data") o.dataDir = next();
            else if (a == "--install-from") o.installFrom = next();
            else if (a == "--install-from-cd") { o.installFrom = next(); o.installFromCd = true; }
            else if (a == "--install-only") o.installOnly = true;
            else if (a == "--game-data-root") o.gameDataRoot = next();
            else if (a == "--artpack-manifest") o.artpackManifest = next();
            else if (a == "--artpack-dir") o.artpackDir = next();
            else if (a == "--artpack-check") o.artpackCheck = true;
            else if (a == "--artpack-install") o.artpackInstall = true;
            else if (a == "--update-url") o.updateUrl = next();
            else if (a == "--update-check") o.updateCheck = true;
            else if (a == "--http-get") { o.httpGetUrl = next(); o.httpGetOut = next(); }
            else if (a == "--map") o.map = next();
            else if (a == "--map-file") { o.mapFile = next(); o.map = "8PLAY1.MAP"; o.skirmish = true; }
            else if (a == "--tile-map") o.tileMapSrc = next();
            else if (a == "--generate-map") o.generateMap = next();  // docs/map-generator.md: recipe or map code, with --out FILE
            else if (a == "--mapgen-check") o.mapgenCheck = next();
            else if (a == "--mapgen-bench") o.mapgenBench = true;
            else if (a == "--ready-bases") o.readyBases = std::clamp(std::stoi(next()), 0, 3);  // skirmish: 0 none, 1 Outpost, 2 Base, 3 Full base
            else if (a == "--size") std::sscanf(next().c_str(), "%dx%d", &o.tileMapW, &o.tileMapH);
            else if (a == "--out") o.tileMapOut = next();
            else if (a == "--play-as") o.playAs = std::stoi(next());  // side 0..7 (not original, docs/play-as.md)
            else if (a == "--tileset") o.tileset = next();
            else if (a == "--zoom") o.zoom = std::stof(next());
            else if (a == "--camera-tilt") o.cameraTilt = std::stof(next());  // 3D mode, degrees
            else if (a == "--camera-yaw") o.cameraYaw = std::stof(next());
            else if (a == "--at") { const int x = std::stoi(next()); const int y = std::stoi(next()); o.at = {x, y}; }
            else if (a == "--screenshot") { o.screenshot = next(); o.smoke = true; }
            else if (a == "--record") { o.recordDir = next(); o.smoke = true; }
            else if (a == "--record-fps") { o.recordFps = std::max(1, std::stoi(next())); o.fixedStep = true; }
            else if (a == "--smoke") o.smoke = true;
            else if (a == "--frames") o.frames = std::max(1, std::stoi(next()));
            else if (a == "--simtest") o.simtest = true;
            else if (a == "--balance-probe") o.balanceProbe = o.simtest = true;  // headless like --simtest
            else if (a == "--pilot") {
                o.pilot = next();
                if (o.pilot != "idle" && o.pilot != "ai" && o.pilot != "rush" && o.pilot != "hold" && o.pilot != "build") {
                    SDL_Log("--pilot wants idle, ai, rush, hold or build, not '%s'", o.pilot.c_str());
                    o.pilot.clear();
                }
            }
            else if (a == "--difficulty") {
                const std::string v = next();
                o.difficulty = v == "easy" ? 0 : v == "hard" ? 2 : 1;
            }
            else if (a == "--seed") o.seed = static_cast<unsigned>(std::stoul(next()));
            else if (a == "--pilot-from") o.pilotFrom = std::stoi(next());
            else if (a == "--assault-from") o.assaultFrom = std::stoi(next());
            else if (a == "--strike-side") o.strikeSide = std::stoi(next());
            else if (a == "--strike-from") o.strikeFrom = std::stoi(next());
            else if (a == "--build-limit") o.buildLimit = std::stoi(next());
            else if (a == "--ticks") o.ticks = std::stoi(next());
            else if (a == "--battle") o.battle = true;
            else if (a == "--infantry-turns") {
                const auto mode = next();
                if (mode == "moving" || mode == "original") o.infantryTurns = mode == "moving" ? 1 : 0;
                else SDL_Log("--infantry-turns wants original or moving, not '%s'", mode.c_str());
            }
            else if (a == "--production-queue") {
                const auto mode = next();
                if (mode == "extended" || mode == "original") o.extendedQueue = mode == "extended";
                else SDL_Log("--production-queue expects original or extended, got '%s'", mode.c_str());
            }
            else if (a == "--factory-queues") {
                const auto mode = next();
                if (mode == "independent" || mode == "on") o.factoryQueues = 1;
                else if (mode == "shared" || mode == "off") o.factoryQueues = 0;
                else SDL_Log("--factory-queues expects shared or independent, got '%s'", mode.c_str());
            }
            else if (a == "--imperial-guard") {
                const auto mode = next();
                if (mode == "on" || mode == "off") o.imperialGuard = mode == "on" ? 1 : 0;
                else SDL_Log("--imperial-guard expects on or off, got '%s'", mode.c_str());
            }
            else if (a == "--veterancy") {
                const auto mode = next();
                if (mode == "on" || mode == "off") o.veterancy = mode == "on" ? 1 : 0;
                else SDL_Log("--veterancy expects on or off, got '%s'", mode.c_str());
            }
            else if (a == "--movement") o.movement = next() == "modern" ? 1 : 0;
            else if (a == "--vfx-demo") o.vfxDemo = true;
            else if (a == "--select") o.selectAll = true;
            else if (a == "--mute") o.mute = true;
            else if (a == "--movie") o.movie = next();
            else if (a == "--movie-house") o.movieHouse = std::stoi(next());
            else if (a == "--ps1") o.ps1Image = next();
            else if (a == "--language") o.language = next();
            else if (a == "--text-language") o.textLanguage = next();
            else if (a == "--voices-language") o.voicesLanguage = next();
            else if (a == "--movies-language") o.moviesLanguage = next();
            else if (a == "--translation") o.translationDir = next();
            else if (a == "--ai-voices") o.aiVoicesDir = next();
            else if (a == "--ru-text") o.ruText = next();
            else if (a == "--sound-test") o.soundTest = true;
            else if (a == "--safe-mode") o.safeMode = true;
            else if (a == "--hq") o.graphics = "enhanced";
            else if (a == "--models3d") o.models3d = next();
            else if (a == "--infantry3d") o.infantry3d = next();
            else if (a == "--model-pack") o.modelPack = next();
            else if (a == "--terrain3d") o.terrain3d = next();
            else if (a == "--terrain2d") o.terrain2d = next();
            else if (a == "--shadows3d") o.shadows3d = next();
            else if (a == "--reimagined") o.reimagined = next();
            else if (a == "--ground-detail") o.groundDetail = next();
            else if (a == "--dust-haze") o.dustHaze = next();
            else if (a == "--ground-dust") o.groundDust = next();
            else if (a == "--tilt-with-zoom") o.tiltWithZoom = next();
            else if (a == "--zoom-limit") o.zoomLimit = next();  // free | wider | original
            else if (a == "--aerial-haze") o.aerialHaze = next();
            else rest = true;   // (the chain in two halves: MSVC stops at 128 nested blocks, C1061)
            if (rest) {
            if (a == "--sand-drift") o.sandDrift = next();
            else if (a == "--map-surroundings") o.mapSurroundings = next();
            else if (a == "--natural-grade") o.naturalGrade = next();
            else if (a == "--epic-sandworm") o.epicSandworm = next();
            else if (a == "--vehicle-wrecks") o.vehicleWrecks = next();
            else if (a == "--headlights") o.headlights = next();
            else if (a == "--photo-terrain") o.photoTerrain = next();
            else if (a == "--ambient-occlusion") o.ambientOcclusion = next();
            else if (a == "--game-speed") o.gameSpeed = std::stoi(next());
            else if (a == "--time-of-day") o.timeOfDay = next();
            else if (a == "--skirmish-ai") o.skirmishAi = std::atoi(next().c_str());
            else if (a == "--split-screen") o.splitScreen = next();
            else if (a == "--split-role") o.splitRole = next();
            else if (a == "--skirmish-house") o.skirmishHouse = std::clamp(std::atoi(next().c_str()), 0, 3);
            else if (a == "--mp-local-sides") {
                const std::string v = next();
                o.mpLocalSides.clear();
                for (std::size_t p = 0; p <= v.size();) {
                    const std::size_t q = std::min(v.find(',', p), v.size());
                    if (q > p) o.mpLocalSides.push_back(std::clamp(std::atoi(v.substr(p, q - p).c_str()), 0, 7));
                    p = q + 1;
                }
                o.skirmish = true;
            }
            else if (a == "--mp-colours") {
                const std::string v = next();
                o.mpColours.clear();
                for (std::size_t p = 0; p <= v.size();) {
                    const std::size_t q = std::min(v.find(',', p), v.size());
                    if (q > p) o.mpColours.push_back(std::uint32_t(std::strtoul(v.substr(p, q - p).c_str(), nullptr, 16) & 0xFFFFFF));
                    p = q + 1;
                }
            }
            else if (a == "--mp-teams") {  // hot-seat teams per player (equal non-zero = allies), e.g. 1,1
                const std::string v = next();
                o.mpTeams.clear();
                for (std::size_t p = 0; p <= v.size();) {
                    const std::size_t q = std::min(v.find(',', p), v.size());
                    if (q > p) o.mpTeams.push_back(std::clamp(std::atoi(v.substr(p, q - p).c_str()), 0, 8));
                    p = q + 1;
                }
            }
            else if (a == "--mp-view") o.mpView = std::atoi(next().c_str());
            else if (a == "--mp-selftest") o.mpSelftest = o.simtest = true;  // headless like --simtest
            else if (a == "--wifi-receive-selftest") o.wifiSelftest = true;
            else if (a == "--host") { o.mpHost = true; o.skirmish = true; }
            else if (a == "--join") { o.mpJoin = next(); o.skirmish = true; }
            else if (a == "--port") o.mpPort = std::atoi(next().c_str());
            else if (a == "--players") o.mpPlayers = std::clamp(std::atoi(next().c_str()), 2, 8);
            else if (a == "--mp-headless") o.mpHeadless = true;
            else if (a == "--mp-sabotage") o.mpSabotage = std::atoi(next().c_str());
            else if (a == "--name") o.mpName = next();
            else if (a == "--mp-timeout") o.mpTimeout = std::atoi(next().c_str());
            else if (a == "--mp-delay") o.mpDelay = std::clamp(std::atoi(next().c_str()), 0, 60);
            else if (a == "--mp-rules") { o.mpRules = next(); o.mpRulesSet = true; }
            else if (a == "--mp-mode") o.mpMode = next();          // versus | coop | campaign (Phase C)
            else if (a == "--mp-mission") { o.mpMission = next(); o.mpMode = "campaign"; }
            else if (a == "--mp-ally") o.mpAlly = true;              // co-op mission: the 2nd player takes the ally
            else if (a == "--mp-coop") o.mpCoop = next();            // co-op mission mode: shared | ally | own (default: the best)
            else if (a == "--coop-table") o.coopTable = next();      // write the co-op table of every campaign mission, exit
            else if (a == "--coop-review") o.coopReview = next();    // ... and an overview PNG per mission into this folder
            else if (a == "--mp-pause-test") o.mpPauseTest = std::atoi(next().c_str());
            else if (a == "--mp-surrender") o.mpSurrender = std::atoi(next().c_str());
            else if (a == "--mp-pauses") { const std::string v = next(); o.mpPauses = v == "unlimited" ? -1 : std::clamp(std::atoi(v.c_str()), 0, 99); }
            else if (a == "--mp-pause-who") o.mpPauseWho = next();
            else if (a == "--mp-pause-max") o.mpPauseMax = std::clamp(std::atoi(next().c_str()), 0, 3600);
            else if (a == "--mp-pause-orders") o.mpPauseOrders = next() == "off" ? 0 : 1;
            else if (a == "--mp-day-night") {
                const std::string v = next();
                o.mpDayNight = v == "day" ? 1 : v == "dusk" ? 2 : v == "night" ? 3 : v == "dawn" ? 4 : 0;
            }
            else if (a == "--mp-load") { o.mpLoad = next(); o.mpHost = true; o.skirmish = true; }
            else if (a == "--mp-leave") o.mpLeave = std::atoi(next().c_str());
            else if (a == "--mp-save") o.mpSave = std::atoi(next().c_str());
            else if (a == "--mp-vote") o.mpVote = next();
            else if (a == "--mp-replay") o.mpReplay = next();
            else if (a == "--replay") o.replay = next();
            else if (a == "--replay-verify") o.replayVerify = true;
            else if (a == "--server") o.mpServer = next();
            else if (a == "--workshop-server") o.workshopServer = next();
            else if (a == "--room") { o.mpRoom = next(); o.mpHost = true; o.skirmish = true; }
            else if (a == "--room-password") o.mpRoomPassword = next();
            else if (a == "--room-name") o.mpRoomName = next();
            else if (a == "--region") o.mpRegion = next();
            else if (a == "--join-room") { o.mpJoinRoom = next(); o.skirmish = true; }
            else if (a == "--mp-no-punch") o.mpNoPunch = true;
            else if (a.rfind("opend2k://", 0) == 0) { o.mpJoinRoom = a; o.skirmish = true; }  // an invite link (URL handler)
            else if (a == "--lighting") o.lighting = next();
            else if (a == "--quality") o.quality = next();
            else if (a == "--hdr") o.hdr = next();
            else if (a == "--hdr-output") o.hdrOutput = next();
            else if (a == "--display") o.display = next();
            else if (a == "--stereo") o.stereo = next();
            else if (a == "--stereo-separation") o.stereoSeparation = int(std::lround(std::atof(next().c_str())));
            else if (a == "--stereo-convergence") o.stereoConvergence = int(std::lround(std::atof(next().c_str())));
            else if (a == "--stereo-swap") {  // bare = on; an explicit on|off|1|0|true|false is taken (not the next flag)
                const std::string v = i + 1 < argc ? argv[i + 1] : "";
                if (v == "on" || v == "off" || v == "1" || v == "0" || v == "true" || v == "false") o.stereoSwap = next();
                else o.stereoSwap = "on";
            }
            else if (a == "--msaa") o.msaa = std::stoi(next());
            else if (a == "--aniso") o.aniso = std::stoi(next());
            else if (a == "--resolution3d") o.resolution3d = next();
            else if (a == "--upscale3d") o.upscale3d = next();
            else if (a == "--vsync") o.vsync = next();
            else if (a == "--fps-limit") o.fpsLimit = std::stoi(next());
            else if (a == "--graphics") {
                o.graphics = next();
                if (o.graphics != "original" && o.graphics != "enhanced" && o.graphics != "3d") {
                    SDL_Log("--graphics wants original, enhanced or 3d, not '%s'", o.graphics.c_str());
                    o.graphics.clear();
                }
            }
            else rest2 = true;  // (and the second half in two again: C1061)
            }
            if (rest2) {
            if (a == "--graphics-preset") {
                o.graphicsPreset = next();
                if (o.graphicsPreset != "original" && o.graphicsPreset != "enhanced" && o.graphicsPreset != "3d" &&
                    o.graphicsPreset != "3d-classic") {
                    SDL_Log("--graphics-preset wants original, enhanced, 3d or 3d-classic, not '%s'", o.graphicsPreset.c_str());
                    o.graphicsPreset.clear();
                }
            }
            else if (a == "--menu-style") {
                o.menuStyle = next();
                if (o.menuStyle != "auto" && o.menuStyle != "original" && o.menuStyle != "enhanced") {
                    SDL_Log("--menu-style expects auto, original or enhanced, received '%s'", o.menuStyle.c_str());
                    o.menuStyle.clear();
                }
            }
            else if (a == "--art-pack") o.artPack = next();
            else if (a == "--vehicle-animation") o.vehicleAnimation = next();
            else if (a == "--controls") o.controls = next();
            else if (a == "--attack-move") o.attackMove = next();
            else if (a == "--attack-move-confirm") o.attackMoveConfirm = next();
            else if (a == "--minimap-without-radar") o.minimapNav = next();
            else if (a == "--wildlife") o.wildlife = next();
            else if (a == "--smooth-camera") o.smoothCamera = next();
            else if (a == "--upgrade-reminder") o.upgradeReminder = next();
            else if (a == "--smooth-driving") o.smoothDriving = next();
            else if (a == "--building-placement") o.buildingPlacement = next();
            else if (a == "--construction") o.construction = next();
            else if (a == "--effects") {
                o.effects = next();
                if (o.effects != "classic" && o.effects != "modern") {
                    SDL_Log("--effects wants classic or modern, not '%s'", o.effects.c_str());
                    o.effects.clear();
                }
            }
            else if (a == "--effects-intensity") {
                o.effectsIntensity = next();
                if (o.effectsIntensity != "clean" && o.effectsIntensity != "balanced" && o.effectsIntensity != "cinematic") {
                    SDL_Log("--effects-intensity wants clean, balanced or cinematic, not '%s'", o.effectsIntensity.c_str());
                    o.effectsIntensity.clear();
                }
            }
            else if (a == "--minimap-look") o.minimapLook = next();
            else if (a == "--production-menu") o.productionMenu = next();
            else if (a == "--compact-sidebar") o.compactSidebar = next();
            else if (a == "--icons") o.iconStyle = next();
            else if (a == "--sidebar-layout") o.sidebarLayout = next();
            else if (a == "--producer-shortcuts") o.producerShortcuts = next();
            else if (a == "--panel-transparency") o.panelTransparency = next();
            else if (a == "--infantry-scale") {
                o.infantryScale = next();
                if (Settings::infantryScaleFrom(o.infantryScale) == 100 && o.infantryScale != "1" && o.infantryScale != "100" &&
                    o.infantryScale != "1x" && o.infantryScale != "1.0") {
                    SDL_Log("--infantry-scale wants 0.5, 0.8, 1, 1.25 or 1.5, not '%s'", o.infantryScale.c_str());
                    o.infantryScale.clear();
                }
            }
            else if (a == "--shroud") {
                o.shroud = next();
                if (o.shroud != "classic" && o.shroud != "soft") {
                    SDL_Log("--shroud wants classic or soft, not '%s'", o.shroud.c_str());
                    o.shroud.clear();
                }
            }
            else if (a == "--shroud-look") {
                o.shroudLook = next();
                if (o.shroudLook != "black" && o.shroudLook != "sandstorm") {
                    SDL_Log("--shroud-look wants black or sandstorm, not '%s'", o.shroudLook.c_str());
                    o.shroudLook.clear();
                }
            }
            else if (a == "--storm-lightning") o.stormLightning = next();
            else if (a == "--silhouettes") o.unitSilhouettes = next();
            else if (a == "--decor-props") o.decorProps = next();
            else if (a == "--bold-selection") o.boldSelection = next();
            else if (a == "--infantry-halo") o.infantryHalo = next();
            else if (a == "--worm-health-bar") o.wormHealthBar = next();
            else if (a == "--unit-names") o.unitNames = next();
            else if (a == "--model-version") {
                o.modelVersion = next();
                if (o.modelVersion != "latest" && o.modelVersion != "previous") {
                    SDL_Log("--model-version wants latest or previous, not '%s'", o.modelVersion.c_str());
                    o.modelVersion.clear();
                }
            }
            else if (a == "--low-poly-soldiers") { const std::string v = next(); o.modelVersion = v != "off" && v != "0" ? "previous" : "latest"; }
            else if (a == "--soft-map-edge") o.softMapEdge = next();
            else if (a == "--health-bars") o.healthBars = next();
            else if (a == "--smooth-motion") o.smoothMotion = next();
            else if (a == "--group-numbers") o.groupNumbers = next();
            else if (a == "--reveal") o.reveal = true;
            else if (a == "--classic-peek") o.classicPeek = true;
            else if (a == "--tactical-pause") o.tacticalPause = true;
            else if (a == "--perf-overlay") o.perfOverlay = true;
            else if (a == "--game-end") { const std::string v = next(); o.gameEnd = v == "won" ? 1 : v == "lost" ? 2 : 0; }
            else if (a == "--kill-building") { const int x = std::stoi(next()); const int y = std::stoi(next()); o.killBuilding = {x, y}; }
            else if (a == "--classic-ui") o.graphics = "original";
            else if (a == "--no-music") o.noMusic = true;
            else if (a == "--skirmish") o.skirmish = true;
            else if (a == "--menu-screenshot") o.menuScreenshot = next();
            else if (a == "--menu-page") o.menuPage = next();
            else if (a == "--render-previews") o.renderPreviews = next();
            else if (a == "--preview-pack") o.previewPack = next();
            else if (a == "--cursor-at") { const float x = std::stof(next()); const float y = std::stof(next()); o.cursorAt = {x, y}; }
            else if (a == "--cursor-mode") o.cursorMode = std::stoi(next());
            else if (a == "--sidebar-page") o.sidebarPage = next();
            else if (a == "--load") o.loadSlot = std::stoi(next());
            else if (a == "--save") o.saveSlot = std::stoi(next());
            else if (a == "--saves-dir") o.savesDir = next();
            else if (a == "--editor") {
                o.editor = true;
                if (i + 1 < argc && argv[i + 1][0] != '-') o.editorMap = argv[++i];
            }
            else if (a == "--user-maps-dir") o.userMapsDir = next();
            else if (a == "--editor-selftest") o.editor = o.editorSelftest = true;
            else if (a == "--mcp") o.mcp = true;
            else if (a == "--mcp-code") o.mcpCode = next();
            else if (a == "--user-dir") o.userDir = next();
            else if (a == "--mp-downloads") o.mpDownloads = next();
            else if (a == "--window") {
                const std::string v = next();
                const auto x = v.find('x');
                if (x == std::string::npos) throw std::invalid_argument(v);
                o.windowW = std::stoi(v.substr(0, x));
                o.windowH = std::stoi(v.substr(x + 1));
            }
            else if (a == "--resolution") o.resolution = next();
            else if (a == "--ui-scale") o.uiScale = next();
            else if (a == "--phone-layout") o.touchLayout = "phone";
            else if (a == "--gamepad-script") o.gamepadScripts.push_back(next());
            else if (a == "--pad-preset") o.padPreset = next();
            else if (a == "--gpu-probe") o.gpuProbe = next();
            else if (a == "--gpu-probe-dump") o.gpuProbeDump = next();
            else if (a == "--phone-menus") o.phoneMenus = std::stof(next());
            else if (a == "--tablet-layout") o.touchLayout = "tablet";
            else if (a == "--tv-layout") o.touchLayout = "tv";  // TV screen layout on any machine (recordings)
            else if (a == "--ui-size") o.phoneUiSize = next();
            else if (a == "--safe-insets") {
                const std::string v = next();
                std::array<float, 4> in{};
                if (std::sscanf(v.c_str(), "%f,%f,%f,%f", &in[0], &in[1], &in[2], &in[3]) != 4) throw std::invalid_argument(v);
                o.safeInsets = in;
            }
            else if (a == "--render-resolution") o.renderResolution = next();
            else if (a.rfind("-psn_", 0) == 0) { /* macOS Finder process serial number */ }
            else SDL_Log("Ignoring unknown option %s", a.c_str());
            }
        } catch (const std::exception&) {
            SDL_Log("Bad value for option %s", a.c_str());
        }
    }
    // Internet play: an invite link given to --join is a room; --join-room also starts the join path.
    if (o.mpJoinRoom.empty() && (o.mpJoin.rfind("opend2k:", 0) == 0 || o.mpJoin.find("/join/") != std::string::npos)) o.mpJoinRoom = o.mpJoin;
    if (!o.mpJoinRoom.empty() && o.mpJoin.empty()) o.mpJoin = o.mpJoinRoom;
    if (!o.mpServer.empty() && o.mpJoinRoom.empty() && !o.mpJoin.empty()) o.mpJoinRoom = o.mpJoin;  // --server S --join CODE
    // Headless and one-frame runs keep the old behaviour of defaulting to a skirmish map.
    if (o.map.empty() && o.loadSlot < 0 && (o.simtest || (o.smoke && o.menuScreenshot.empty() && o.menuPage.empty()))) o.map = Options::kDefaultMap;
    return o;
}

}  // namespace d2k::platform
