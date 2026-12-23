#pragma once
// Command-line options of the d2k executable (see parseArgs for the list).

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <utility>

namespace d2k::platform {

struct Options {
    // A command line selection is temporary, including the empty list (--no-mods).
    std::optional<std::vector<std::string>> modOverride;
    std::string dataDir;  // --data DIR (empty = discover, see data_dir.hpp)
    // --install-from INSTALLER.exe: build the data folder from the Gruntmods installer first
    // (platform/installer_import.hpp; reuses a finished copy), then continue as usual with it;
    // --install-only exits after that (headless). --game-data-root DIR: unpack under DIR
    // instead of <pref path>/GameData (tests). --install-from-cd PATH: the same from the original
    // 1998 CD (an .iso / .bin / .cue image, a mounted CD or a copied CD folder; platform/cd_import.hpp).
    std::string installFrom;
    bool installFromCd = false;
    bool installOnly = false;
    std::string gameDataRoot;
    // The art pack download (platform/artpack_download.hpp): --artpack-manifest URL overrides the
    // manifest URL (also D2K_ARTPACK_MANIFEST_URL); --artpack-dir DIR installs into / searches DIR
    // instead of <pref path>/artpacks (tests); --artpack-check / --artpack-install run headless
    // (fetch the manifest / download + verify + install, then exit). --http-get URL FILE: one
    // download through the platform HTTP backend (tests redirects), then exit.
    std::string artpackManifest, artpackDir;
    bool artpackCheck = false, artpackInstall = false;
    // App update check (platform/app_update.hpp): --update-url URL overrides the release info URL
    // (also D2K_UPDATE_URL; plain http only to localhost); --update-check checks once, prints the
    // result and exits.
    std::string updateUrl;
    bool updateCheck = false;
    std::string httpGetUrl, httpGetOut;
    std::string map;      // --map NAME: go straight into that mission (empty = main menu)
    // Large maps (docs/large-maps.md): --map-file PATH plays a map by path as a skirmish map (tileset and _SPAWN.MIS
    // as for 8PLAY1.MAP); --tile-map SRC.MAP --size WxH --out FILE writes SRC repeated to that size (a development tool).
    std::string mapFile, tileMapSrc, tileMapOut;
    int tileMapW = 0, tileMapH = 0;
    // Map generator (docs/map-generator.md): --generate-map "<recipe or OD2K- code>" --out FILE writes FILE (.MAP) and
    // FILE.ini; --mapgen-check FILE.MAP prints the checks; --mapgen-bench [--size WxH] times the sizes.
    std::string generateMap, mapgenCheck;
    bool mapgenBench = false;
    int readyBases = -1;  // --ready-bases N: the skirmish start-kit rule (SkirmishSetup::readyBases); -1 = none
    int playAs = -1;      // --play-as SIDE: play the --map mission as that side (GameStart::playAsSide)
    int yourHouse = -1;   // --your-house atreides|harkonnen|ordos (or 0..2): GameStart::yourHouse ("Your house")
    std::string tileset;  // --tileset NAME.R16 (empty = take it from the map's mission file)
    std::string screenshot;
    // --record DIR (with --frames N, --record-fps F): deterministic recording - every frame
    // advances the game by exactly 1/F s (game clock, not real time) and is saved as
    // DIR/frame_00000.bmp ...; a hidden window like the other one-frame runs.
    std::string recordDir;
    int recordFps = 30;
    bool fixedStep = false;  // --record-fps given: also --screenshot runs step 1/F s per frame (deterministic)
    std::optional<std::pair<int, int>> at;  // --at TX TY: tile to centre the view on
    float zoom = 1.0f;
    bool smoke = false;    // render one frame and exit
    std::vector<std::string> rawArgs;  // the command line as given (opend2k.log's header)
    int frames = 1;        // --frames N: one-frame modes run N real-time frames (screenshot of the last)
                           // and log the frame times (performance checks)
    bool simtest = false;  // headless self-test (sim_test.hpp)
    // --balance-probe (headless; sim_test.hpp runBalanceProbe, docs/emperor-campaign.md 5.3): the
    // --map mission for --ticks N (default 30000) with --pilot idle|ai|rush|hold, --difficulty
    // easy|normal|hard and --seed N; the report goes to stdout.
    bool balanceProbe = false;
    std::string pilot;     // "" = idle
    int difficulty = -1;   // -1 = normal
    unsigned seed = 0;
    int pilotFrom = 0;     // --pilot-from N: the rush / hold pilot stays idle until tick N
    int buildLimit = -1;   // --build-limit N: the build pilot places at most N buildings (-1: no limit)
    int assaultFrom = 0;   // --assault-from N: from tick N the seat also assaults (pilot hold + attack)
    int strikeSide = -1;   // --strike-side S --strike-from N: from tick N the seat's idle armed units attack side S's units
    int strikeFrom = 0;
    int ticks = 0;         // --ticks N: simulate N ticks before showing/screenshotting
    int cdRules = -1;      // --cd-rules 1.00|1.06: the 1998 CD's data with its own / the 1.06 rules (docs/cd-vs-106.md)
    int infantryTurns = -1;  // --infantry-turns original|moving (Enhanced / 3D)
    int extendedQueue = -1;  // --production-queue original|extended
    int factoryQueues = -1;  // --factory-queues shared|independent
    int imperialGuard = -1;  // --imperial-guard on|off (solo skirmish)
    int veterancy = -1;  // --veterancy on|off (new games in Enhanced / 3D)
    int movement = -1;     // --movement original|modern ("Unit movement" of the games started; -1 = Settings)
    bool battle = false;   // --battle: every armed ground unit attacks the nearest enemy (demo)
    bool vfxDemo = false;  // --vfx-demo: a weapon effects gallery around --at (render checks; changes the world)
    bool selectAll = false;  // --select: select all player units and buildings (HUD demo)
    bool mute = false;     // --mute: no audio
    // --camera-tilt DEG / --camera-yaw DEG: initial 3D camera (reproducible screenshots).
    std::optional<float> cameraTilt, cameraYaw;
    // --models3d new|ps1 (the old "sprites" reads as new) and --model-pack NAME (Graphics: 3D; docs/3d-models.md).
    std::string models3d, modelPack;
    std::string infantry3d;  // --infantry3d models|sprites (Graphics: 3D infantry: models or original sprites; empty = saved)
    std::string terrain2d;  // --terrain2d original|upscaled|designed|faithful (Graphics: Enhanced; docs/enhanced-graphics.md)
    std::string terrain3d;  // --terrain3d tiles|designed|faithful (Graphics: 3D; docs/3d-mode.md "Terrain v2" / "Terrain v3")
    std::string shadows3d;  // --shadows3d on|off (Graphics: 3D; docs/3d-mode.md "Sun shadows")
    std::string reimagined;  // --reimagined on|off (Graphics: 3D, experimental; docs/3d-mode.md "Reimagined")
    std::string groundDetail;  // --ground-detail off|sparse|dense (Reimagined; docs/3d-mode.md "Ground clutter")
    std::string dustHaze;      // --dust-haze on|off (Reimagined; docs/3d-mode.md "Dust haze")
    std::string groundDust;    // --ground-dust on|off (Reimagined; vehicle dust trails, placement dust ring)
    std::string naturalGrade;  // --natural-grade on|off (Reimagined; docs/3d-mode.md "Realistic grade")
    std::string epicSandworm;  // --epic-sandworm on|off (both 3D looks with Modern effects)
    std::string vehicleWrecks;  // --vehicle-wrecks on|off (Reimagined; docs/3d-mode.md "Vehicle wrecks")
    std::string headlights;     // --headlights warm|natural (docs/3d-mode.md "Headlight beams")
    std::string photoTerrain;      // --photo-terrain on|off (Reimagined; docs/3d-mode.md "Photo terrain")
    std::string ambientOcclusion;  // --ambient-occlusion on|off (Reimagined; docs/3d-mode.md "Ambient occlusion")
    int gameSpeed = -1;         // --game-speed 0..100 (the GameSpeed of this run; -1 = the setting's)
    std::string mapSurroundings;  // --map-surroundings off|band|full (on = band) (Reimagined; docs/3d-mode.md "World beyond the map")
    std::string sandDrift;     // --sand-drift on|off (Reimagined; docs/3d-mode.md "Sand drift")
    std::string tiltWithZoom;  // --tilt-with-zoom on|off (3D; docs/3d-mode.md "Tilt with zoom"; screenshot modes)
    std::string zoomLimit;     // --zoom-limit free|wider|original (Enhanced / 3D; Settings::zoomLimit; screenshot modes)
    std::string aerialHaze;    // --aerial-haze on|off (Reimagined; docs/3d-mode.md "Aerial haze": depth haze + bloom)
    std::string timeOfDay;  // --time-of-day day|dawn|dusk|night|cycle (Enhanced / 3D; docs/enhanced-graphics.md "Lighting")
    std::string lighting;   // --lighting classic|modern (Enhanced / 3D; docs/enhanced-graphics.md "Lighting")
    // Quality / display for this run (docs/enhanced-graphics.md "Quality"): --quality low|medium|high,
    // --hdr on|off (HDR rendering), --hdr-output on|off (EDR output; windowed runs only),
    // --msaa 1|2|4, --aniso 1|4|16, --vsync on|off|adaptive, --fps-limit 0|30|60|120.
    std::string quality, hdr, hdrOutput, vsync;
    std::string display;  // --display B,C,G,S: brightness, contrast, gamma x100, saturation (Settings)
    // Stereo output (Settings::stereo; platform/stereo.hpp): --stereo off|sbs|sbs-full|sbs-aspect|tb|tb-full (sbs / tb =
    // the half formats; sbs-half / tb-half also read), --stereo-separation PERCENT (Eye separation 0..400),
    // --stereo-convergence PERCENT (Convergence), --stereo-swap [on|off] (bare = on). One-frame runs: this run only.
    std::string stereo, stereoSwap;
    int stereoSeparation = -1, stereoConvergence = -1;
    int msaa = 0, aniso = 0, fpsLimit = -1;
    std::string resolution3d;  // --resolution3d auto|100|75|50 (Settings::resolution3d)
    std::string upscale3d;     // --upscale3d smooth|sharp (Settings::upscale3d)
    std::string graphics;  // --graphics original|enhanced|3d (empty = the saved setting);
                           // --hq = enhanced, --classic-ui = original
    // --graphics-preset original|enhanced|3d|3d-classic: that graphics preset (Settings::applyPreset) before
    // the other flags, which then override single values; empty = none (one-frame runs: the defaults).
    std::string graphicsPreset;
    std::string menuStyle;
    std::string artPack;   // --art-pack NAME (original|upscaled|<pack folder>; empty = the saved setting)
    std::string effects;   // --effects classic|modern (empty = the saved setting)
    std::string effectsIntensity;  // --effects-intensity clean|balanced|cinematic (empty = the saved setting)
    std::string controls;          // --controls original|modern (empty = the saved setting)
    std::string smoothDriving;     // --smooth-driving on|off (empty = the saved setting / the default)
    std::string upgradeReminder;   // --upgrade-reminder on|off
    std::string smoothCamera;      // --smooth-camera on|off (empty = the saved setting / the default)
    std::string buildingPlacement; // --building-placement rise|dropin|assemble|site (3D models and Enhanced sites; empty = the saved setting)
    std::string construction;  // --construction original|on-site: the rule for this run (docs/on-site-construction.md)
    std::string attackMove;        // --attack-move on|off (empty = the saved setting / the default)
    std::string attackMoveConfirm; // --attack-move-confirm right|left (Modern controls; empty = the saved setting)
    std::string minimapNav;        // --minimap-without-radar auto|original|navigate (empty = the saved setting / the default)
    std::string wildlife;          // --wildlife on|off (Enhanced / 3D; render/wildlife.*; empty = the saved setting / the default)
    std::string vehicleAnimation;  // --vehicle-animation original|modern (empty = the saved setting)
    std::string infantryScale;  // --infantry-scale 0.5|0.8|1|1.25|1.5 (Enhanced / 3D infantry size; empty = saved)
    std::string minimapLook;  // --minimap-look original|detailed
    std::string productionMenu;  // --production-menu auto|on|off
    std::string compactSidebar;  // --compact-sidebar on|off
    std::string iconStyle;  // --icons redesign|sharp|pixel
    std::string sidebarLayout;  // --sidebar-layout full|compact|field|columns
    std::string producerShortcuts;  // --producer-shortcuts off|services|credits
    std::string panelTransparency;  // --panel-transparency off|light|medium (Enhanced panel; empty = saved)
    std::string shroud;    // --shroud classic|soft (Enhanced shroud edge; empty = the saved setting)
    std::string shroudLook;  // --shroud-look black|sandstorm (Enhanced / 3D; docs/enhanced-graphics.md "Sandstorm shroud")
    std::string stormLightning;  // --storm-lightning on|off (the Sandstorm shroud's lightning; docs/enhanced-graphics.md)
    // 0.0.7 map drawing (Settings::unitSilhouettes ... softMapEdge; docs/enhanced-graphics.md "Map readability"), on|off:
    // --silhouettes, --bold-selection, --infantry-halo, --worm-health-bar, --unit-names, --soft-map-edge.
    std::string unitSilhouettes, boldSelection, infantryHalo, wormHealthBar, unitNames, softMapEdge;
    // --model-version latest|previous (Settings::modelVersion; --low-poly-soldiers on|off is the same, on = previous).
    std::string modelVersion;
    std::string decorProps;  // --decor-props on|off (Settings::decorProps; docs/decoration-props.md)
    // Option clips / screenshots only (ignored in a normal run, never saved): --health-bars selected|damaged|damaged-all|always|hover,
    // --smooth-motion on|off, --group-numbers off|selected|always (tools/release/render_option_clips.py).
    std::string healthBars, smoothMotion, groupNumbers;
    bool reveal = false;   // --reveal: draw without shroud
    bool classicPeek = false;  // --classic-peek: the classic view key held (Enhanced / 3D screenshots)
    bool tacticalPause = false;  // --tactical-pause: the setting on and the game starts tactically paused (screenshots)
    bool perfOverlay = false;  // --perf-overlay: the frame-time overlay (Settings::perfOverlay) this run
    std::optional<std::pair<int, int>> killBuilding;  // --kill-building TX TY: destroy it before --ticks (debug)
    bool noMusic = false;  // --no-music
    bool skirmish = false; // --skirmish: start --map as a skirmish (lobby values from the settings)
    int skirmishAi = -1;   // --skirmish-ai N: computer players of that skirmish (this run; -1 = the setting; 0 = none in a split screen game, else the setting)
    std::string splitScreen, splitRole;  // --split-screen side|stacked, --split-role ally|rival|shared: two players (docs/split-screen.md)
    int skirmishHouse = -1;  // --skirmish-house N: the player's house of that skirmish, 0..3 (3 the Emperor; -1 = the setting)
    // Multiplayer without a network (docs/multiplayer.md; hot-seat / debug): --mp-local-sides 0,1
    // = player k commands side list[k] (equal entries: co-op shared command), all on this
    // machine, as a multiplayer skirmish of --map; --mp-view N = the side shown (F9 cycles).
    std::vector<int> mpLocalSides;
    std::vector<int> mpTeams;  // --mp-teams 1,1[,2...]: the hot-seat players' teams (equal non-zero = allies; screenshots)
    std::vector<std::uint32_t> mpColours;  // --mp-colours RRGGBB[,RRGGBB...]: free colours of the hot-seat players (screenshots)
    int mpView = -1;
    // --mp-selftest: headless lockstep check - two Worlds from one start and one order stream,
    // hashes compared every 100 ticks (needs the game data; --map picks the multiplayer map).
    bool mpSelftest = false;
    // --wifi-receive-selftest: headless check of the Wi-Fi receiver (platform/wifi_receive.hpp) over 127.0.0.1.
    bool wifiSelftest = false;
    // Networked multiplayer (docs/multiplayer.md Phase B; docs/multiplayer-testing.md):
    // --host [--port N] --map 2PLAY1.MAP [--players N] [--skirmish-ai N] [--mp-rules LIST]: wait for
    // N-1 players on UDP port N (default 47100), then start; --join HOST[:PORT]: connect and play.
    // --mp-headless: no window - scripted orders for this side, --ticks N (default 3000), prints
    // the final sync hash ("MP-RESULT ..."). --mp-sabotage T: one extra local order at tick T (a
    // deliberate desync). --name NAME: the player name. --mp-timeout S: give up waiting after S s.
    // --mp-delay N: input delay in ticks (host). --mp-rules: comma list of modern,infantry-turns,veterancy,factory-queues,unlimited-units,
    // rally,queue,attack-move,unlimited-orders (host; default: the host's settings).
    bool mpHost = false;
    std::string mpJoin;          // HOST[:PORT]
    int mpPort = 0;              // 0 = default port
    int mpPlayers = 2;
    bool mpHeadless = false;
    int mpSabotage = 0;
    std::string mpName;
    int mpTimeout = 0;           // seconds; 0 = default (headless 120, windowed: until Esc)
    int mpDelay = -1;
    std::string mpRules;         // "" = from the host's settings
    bool mpRulesSet = false;
    // Phase C (docs/multiplayer.md): the lobby mode of a command-line host (versus | coop | campaign), the
    // co-op mission (--mp-mission A4V1.MAP) and "take an ally" (--mp-ally); headless test hooks:
    // --mp-pause-test T (pause at tick T, resume 300 ms later), --mp-surrender T.
    std::string mpMode = "versus";
    std::string mpMission;
    bool mpAlly = false;
    std::string mpCoop;          // --mp-coop shared|ally|own ("" = the mission's best mode; docs/multiplayer.md "Co-op modes")
    std::string coopTable;       // --coop-table OUT.ini: the co-op table (assets/coop/missions.ini), then exit
    std::string coopReview;      // --coop-review DIR: with --coop-table, an overview PNG per mission
    int mpPauseTest = 0;
    int mpSurrender = 0;
    // Mesh, delay, pause rules, saves and replays (docs/multiplayer.md "Mesh, adaptive delay, pause rules, saves,
    // replays"). Host lobby rules: --mp-pauses N|unlimited, --mp-pause-who anyone|consent, --mp-pause-max S (0 = no
    // limit), --mp-pause-orders on|off (with the tactical-pause rule). --mp-delay N fixes the input delay (else adaptive).
    // --mp-load FILE: the host resumes a multiplayer save (the joiners need the same save in their saves/mp folder).
    // Headless hooks: --mp-leave T (leave at tick T), --mp-save T (ask for a save at tick T: every peer writes it to
    // saves/mp), --mp-vote yes|no (answer pause requests), --mp-replay FILE (write the replay there; else
    // replays/ in the user data folder). --replay FILE: watch a replay (with --replay-verify: headless, prints
    // REPLAY-RESULT and exits 0 when it reproduces every recorded hash).
    int mpPauses = -2;              // -2 = the host's setting; -1 = unlimited
    std::string mpPauseWho;         // "" = anyone
    int mpPauseMax = -1;            // -1 = none set
    int mpPauseOrders = -1;         // -1 = default (on)
    int mpDayNight = -1;            // --mp-day-night off|day|dusk|night|dawn (-1 = default: off)
    std::string mpLoad;
    int mpLeave = 0, mpSave = 0;
    std::string mpVote;
    std::string mpReplay;
    std::string replay;
    bool replayVerify = false;
    // Internet play (docs/online-play.md): --server LIST the online servers, "HOST[:PORT]" or
    // "US=host:port,EU=host:port,..." (default: the saved setting, else the built-in regions); with it,
    // --host registers a room (--room public|private, --room-password X, --room-name X, --region ID; default
    // the lowest ping) and --join-room CODE|LINK joins one ("EU-K7QZ3M"; "opend2k://join/EU-K7QZ3M" links
    // also work as --join or a bare argument). Headless runs print "MP-ROOM code=EU-K7QZ3M region=EU ..."
    // once the room exists and path=direct|relay in MP-RESULT. --mp-no-punch: no NAT punching (as the
    // setting "Always use server relay"; the tests use it to simulate NATs that let nothing through).
    std::string mpServer;
    std::string workshopServer;  // --workshop-server URL: Settings::workshopServer for this run (tests)
    std::string mpRegion;
    std::string mpRoom;          // "", "public" or "private"
    std::string mpRoomPassword, mpRoomName;
    std::string mpJoinRoom;      // CODE or invite link
    bool mpNoPunch = false;
    bool online() const { return !mpServer.empty() || !mpRoom.empty() || !mpJoinRoom.empty(); }
    std::string menuScreenshot;  // --menu-screenshot FILE.bmp: render one menu frame and exit
    // --render-previews OUTDIR: render every Graphics / welcome page preview the menus can show into
    // OUTDIR (PNG + index.json; the shipped assets/previews, platform/preset_previews.hpp) and exit.
    // --preview-pack DIR: the redesign art pack to render them with (default: the installed opend2k-redesign).
    std::string renderPreviews, previewPack;
    // --cursor-at X Y: virtual mouse position (window pixels) for one-frame runs, so the
    // screenshot shows the cursor the game would pick there; --cursor-mode N: click mode
    // (gMouseMode: 2 repair, 3 sell, 4 air strike target, 5 death hand target).
    std::optional<std::pair<float, float>> cursorAt;
    int cursorMode = 0;
    int gameEnd = 0;             // --game-end won|lost: one-frame runs draw the game end (banner screenshots)
    std::string sidebarPage;     // --sidebar-page starport|upgrade|select-upgradable: open that sidebar page
                                 //   / select an upgradable building (screenshots)
    std::string menuPage;        // --menu-page NAME (main, campaign, missions[-a|-h|-o], briefing,
                                 //   custom, skirmish, options, datadir, datadir-progress, load, pause, pause-options, pause-adjust,
                                 //   pause-save, pause-load, loading)
    // Save games: --load N starts straight into save slot N (then --ticks M more ticks);
    // --save N writes the game started with --map (after --ticks) to slot N; --saves-dir DIR
    // uses DIR instead of <pref path>/saves (tests and screenshots).
    int loadSlot = -1, saveSlot = -1;
    std::string savesDir;
    // Map editor (docs/map-editor.md): --editor [MAP] opens the editor (with that map: a .MAP stem of the data folder
    // or a user package); --user-maps-dir DIR keeps user maps in DIR (tests); --editor-selftest: a synthetic map, a
    // Test game of 200 ticks and back, then exit (0 = the document came back unchanged).
    bool editor = false, editorSelftest = false;
    // --mcp: the map editor's MCP server for AI assistants on stdin / stdout (docs/editor-mcp.md); no window.
    // --mcp-code CODE: connect to the running game's editor at once (the code it shows).
    bool mcp = false;
    std::string mcpCode;
    std::string editorMap, userMapsDir;
    std::string userDir;  // --user-dir DIR: ALL user data (settings, saves, logs, art packs, GameData, downloads) in DIR
    std::string mpDownloads;  // --mp-downloads DIR: where lobby file transfers go (default <prefPath>/mp-downloads)
    // --window WxH: initial window size in points (default 1280x800); --resolution R: the
    // Original-mode game resolution for this run (auto, native or WxH; see Settings::resolution).
    int windowW = 0, windowH = 0;
    std::string resolution;
    std::string uiScale;  // --ui-scale auto|100..300: the Enhanced UI scale for this run (Settings::uiScale)
    // --phone-layout / --tablet-layout / --tv-layout: Settings::touchLayout Phone / Tablet / Tv for this run (the iPhone
    // layout on the Mac for testing); --ui-size tiny|small|normal: Settings::phoneUiSize this run;
    // --safe-insets L,T,R,B: pretend the window has these safe-area insets (points; e.g. an iPhone
    // 12 Pro Max in landscape: 47,0,47,21) for phone-layout screenshots.
    std::string touchLayout, phoneUiSize;
    // --gamepad-script FILE (one-frame runs, tests): a virtual gamepad driven by the script (platform/pad_script.hpp). May be
    // given again: the next gamepad.
    std::vector<std::string> gamepadScripts;
    // --pad-preset default|ps1: the gamepad layout for this run (Settings::pad; one-frame runs, tests).
    std::string padPreset;
    // --gpu-probe FILE: build the pipelines FILE lists and log which the GPU accepts, then quit (render3d/gpu_probe.hpp);
    // --gpu-probe-dump DIR: write the built-in MSL sources to DIR and quit.
    std::string gpuProbe, gpuProbeDump;
    // --phone-menus D: the front end's phone layouts (Menu::phoneUi) on a desktop, D output pixels per
    // dp (e.g. 1 at --window 844x390, 2.8125 for a 450 dpi Android phone at 2340x1080); with
    // --safe-insets the welcome page keeps out of the notch too.
    float phoneMenus = 0;
    std::optional<std::array<float, 4>> safeInsets;
    // --render-resolution auto|full|half (Settings::renderResolution) for this run. One-frame and
    // headless runs default to half (point resolution), so screenshots have the --window size on
    // any display.
    std::string renderResolution;
    // --movie NAME|FILE.VQA: play that cutscene at startup (a UIL movie name such as
    // "mve_briefing_atreides3", or a file), whatever the cutscene setting; with
    // --menu-screenshot it captures the movie after --frames frames. --movie-house H for "mve_lost".
    std::string movie;
    int movieHouse = 0;
    // --ps1 IMAGE.cue|bin: PS1 disc image for this run (see Settings::ps1Image).
    std::string ps1Image;
    // --language en|fr|de|es|ru-ps1|ru-pc|ru-ai (this run; Settings::language), --text-language /
    // --voices-language / --movies-language CODE (the Advanced overrides), --translation DIR
    // (Settings::translationDir).
    std::string language, textLanguage, voicesLanguage, moviesLanguage, translationDir;
    // --ai-voices DIR: the Russian AI voice set (Settings::aiVoicesDir; default <pref path>/Voices/ru-ai).
    std::string aiVoicesDir;
    // --ru-text fargus|fixes|opend2k: the Russian text (Settings::russianText).
    std::string ruText;
    // --sound-test: log where a set of speech samples (mentat lines, unit voices) come from in the
    // active language, then exit (no window).
    bool soundTest = false;
    // --safe-mode: start in the safe mode (windowed, Graphics API auto, no 3D / HDR output, render scale 100; the saved
    // settings are not overwritten). The same happens when the last start did not finish or Shift is held at start.
    bool safeMode = false;

    // Map used when a headless/one-frame mode is requested without --map (the old default).
    static constexpr const char* kDefaultMap = "2PLAY1.MAP";
};

Options parseArgs(int argc, char** argv);

}  // namespace d2k::platform
