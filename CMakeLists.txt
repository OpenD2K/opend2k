cmake_minimum_required(VERSION 3.24)
# iPadOS: optimised by default. RelWithDebInfo (-O2 -g) comes first, so it is the Xcode
# project's default configuration (also for SDL3, built inside the project); the scheme's Run
# action uses it too (cmake/IOSApp.cmake). Debug (-O0) stays selectable in the scheme editor.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR CMAKE_SYSTEM_NAME STREQUAL "tvOS")
    set(CMAKE_CONFIGURATION_TYPES "RelWithDebInfo;Release;Debug" CACHE STRING "Xcode configurations (first = default)" FORCE)
endif()
project(d2k VERSION 0.0.8 LANGUAGES C CXX)  # the release version (CHANGELOG.md, docs/release.md)
# Shown in the menu, the logs and the User-Agent; a pre-release of 0.0.8 for the update check (formats::compareSemver:
# newer than 0.0.7, older than 0.0.8). Empty for the release (docs/release.md).
set(D2K_VERSION_SUFFIX "")
# Apple: Objective-C++ (platform/http_client_apple.mm) enabled here, before the fetched SDL3 subdirectory is added:
# enabled only further down, the generate step fails with D2K_FETCH_SDL=ON ("CMAKE_OBJCXX_COMPILE_OBJECT" not set).
if(APPLE)
    enable_language(OBJCXX)
endif()

# MSVC: the static C/C++ runtime (/MT, /MTd for Debug) for every target, the fetched SDL3 included, so a
# release zip runs without the VC++ redistributable (MSVCP140 / VCRUNTIME140). Set before any target is
# created (CMP0091); -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL keeps the DLL runtime.
if(MSVC AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# iPadOS (docs/ios.md): cmake -G Xcode -DCMAKE_SYSTEM_NAME=iOS ... builds the app only; SDL3 is
# compiled from its release sources (D2K_SDL_SOURCE) as a static library inside the project.
# Apple TV (docs/tvos.md): -DCMAKE_SYSTEM_NAME=tvOS takes the same path (D2K_IOS: SDL3 from source, the app target
# only) with its own target d2k_tvos (cmake/TVOSApp.cmake).
if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR CMAKE_SYSTEM_NAME STREQUAL "tvOS")
    set(D2K_IOS ON)
else()
    set(D2K_IOS OFF)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "tvOS")
    set(D2K_TVOS ON)
else()
    set(D2K_TVOS OFF)
endif()
if(D2K_IOS)
    set(D2K_SDL_SOURCE "$ENV{HOME}/Tools/sdl-ios/SDL3-3.4.20" CACHE PATH "SDL3 release source tree (iOS builds)")
    if(NOT EXISTS "${D2K_SDL_SOURCE}/CMakeLists.txt")
        message(FATAL_ERROR "iOS: SDL3 sources not found at D2K_SDL_SOURCE=${D2K_SDL_SOURCE} (see docs/ios.md)")
    endif()
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    add_subdirectory("${D2K_SDL_SOURCE}" "${CMAKE_BINARY_DIR}/SDL3" EXCLUDE_FROM_ALL)
else()
    # Desktop: an installed SDL3 (Homebrew, vcpkg, distro package, CMAKE_PREFIX_PATH) or, when none
    # is found (or D2K_FETCH_SDL=ON), the pinned release downloaded and built with the project
    # (cmake/FetchSDL.cmake; a shared library: SDL3.dll / libSDL3.so.0 next to the executable).
    option(D2K_FETCH_SDL "Always download and build SDL3 instead of using an installed one" OFF)
    if(NOT D2K_FETCH_SDL)
        find_package(SDL3 3.4 CONFIG QUIET)
    endif()
    if(SDL3_FOUND AND NOT D2K_FETCH_SDL)
        message(STATUS "SDL3: installed ${SDL3_VERSION} (${SDL3_DIR})")
    else()
        include(cmake/FetchSDL.cmake)
    endif()
endif()

# Compiler settings shared by our targets (not applied to SDL / third_party).
include(cmake/CompilerOptions.cmake)

# Pure game logic + file formats: no SDL, no OS calls (portable, testable).
add_library(d2k_core STATIC
    src/formats/r16.cpp
    src/formats/ui_art_fixes.cpp
    src/formats/map.cpp
    src/formats/mis.cpp
    src/formats/mis_image.cpp
    src/formats/ini_doc.cpp
    src/formats/templates.cpp
    src/formats/bintables.cpp
    src/formats/colour_ramp.cpp
    src/formats/aud.cpp
    src/formats/font.cpp
    src/formats/cyrillic_font.cpp
    src/formats/uib.cpp
    src/formats/soundrs.cpp
    src/formats/tileatr.cpp
    src/formats/vars.cpp
    src/formats/techpos.cpp src/formats/rules106.cpp
    src/formats/tga.cpp
    src/formats/uil.cpp
    src/formats/nsis.cpp
    src/formats/iso9660.cpp
    src/formats/is3.cpp
    src/formats/vqa.cpp
    src/formats/ps1_disc.cpp
    src/formats/ps1_str.cpp
    src/formats/subtitles.cpp
    src/formats/caption_timing.cpp
    src/formats/ps1_sound.cpp
    src/formats/ps1_models.cpp
    src/formats/mission_ini.cpp
    src/formats/mod_layer.cpp
    src/formats/content_manifest.cpp
    src/formats/content_transfer.cpp
    src/formats/compress.cpp
    src/formats/community.cpp
    src/formats/language.cpp
    src/formats/sha256.cpp
    src/formats/zip_reader.cpp
    src/formats/file_list.cpp
    src/formats/tar_reader.cpp
    src/formats/artpack_manifest.cpp
    src/formats/json.cpp
    src/formats/release_info.cpp
    src/game/scenario.cpp
    src/game/world.cpp
    src/render/icon_scale.cpp  # pure CPU scaling and local production icon cache
    src/render/lighting.cpp  # pure (no SDL): the time of day model, tested by game_test
    src/render/camera_smooth.cpp  # pure (no SDL): Smooth camera motion model, tested by game_test
    src/render/scroll_input.cpp  # pure (no SDL): scroll wheel vs trackpad classifier, tested by game_test
    src/render/motion.cpp  # pure (no SDL): tick interpolation, tested by game_test
    src/render/smooth_drive.cpp  # pure (no SDL): Smooth driving, tested by game_test
    src/render/shroud_field.cpp  # pure (no SDL): the soft shroud's darkness field, tested by game_test
    src/render/haze_noise.cpp  # pure (no SDL): the Sandstorm shroud's noise textures, tested by game_test
    src/render/storm_lightning.cpp  # pure (no SDL): the Sandstorm shroud's lightning schedule, tested by game_test
    src/render/storm_gusts.cpp  # pure (no SDL): the small gusts at the Sandstorm shroud's edge, tested by game_test
    src/render/cursor_pick.cpp  # pure (no SDL): the cursor decision (pickCursor), tested by game_test
    src/render/control_groups.cpp  # pure (no SDL): the local player's control groups, tested by game_test
    src/render/selection.cpp  # pure (no SDL): which units the player may select, tested by game_test
    src/render/crossings.cpp
    src/render/decor_props.cpp  # pure (no SDL): decoration props (docs/decoration-props.md), tested by game_test
    src/render/storm_clear.cpp  # pure (no SDL): the own units' clear discs at the Sandstorm shroud's edge
    src/render3d/model_texture.cpp  # pure (no SDL): model texture mips + BC encoding, tested by game_test
    src/game/spawn.cpp
    src/game/movement.cpp
    src/game/modern_move.cpp
    src/game/pathfind.cpp
    src/game/combat.cpp
    src/game/projectiles.cpp
    src/game/buildings.cpp
    src/game/economy.cpp
    src/game/production.cpp
    src/game/on_site.cpp
    src/game/factory_queues.cpp
    src/game/cheats.cpp
    src/game/rally.cpp
    src/game/last_enemies.cpp
    src/game/attack_move.cpp
    src/game/order_queue.cpp
    src/game/veterancy.cpp
    src/game/transfer.cpp
    src/game/shroud.cpp
    src/game/fog.cpp
    src/game/mission.cpp
    src/game/mission_ext.cpp
    src/game/ai.cpp
    src/game/ai_modern.cpp
    src/game/ally_orders.cpp
    src/game/sound_system.cpp
    src/game/savegame.cpp
    src/game/save_check.cpp
    src/game/map_sources.cpp
    src/game/start_kit.cpp
    src/mapgen/description.cpp  # the map generator (docs/map-generator.md): pure, no SDL
    src/mapgen/compose.cpp
    src/mapgen/cliffs.cpp
    src/mapgen/generator.cpp
    src/mapgen/recipe.cpp
    src/game/multiplayer.cpp
    src/game/coop.cpp
    src/game/lockstep.cpp
    src/game/replay.cpp
    src/game/campaign.cpp
    src/game/your_house.cpp
    # The map editor's core (docs/map-editor.md): pure, no SDL.
    src/editor/document.cpp
    src/editor/history.cpp
    src/editor/codec.cpp
    src/editor/kit.cpp
    src/editor/validate.cpp
    src/editor/package.cpp
    src/editor/share_rule.cpp
    src/editor/workshop.cpp
    src/editor/workshop_codec.cpp
    src/editor/workshop_store.cpp
    src/editor/workshop_text.cpp
    src/formats/deflate.cpp
    src/editor/mission_basic.cpp
    src/editor/mission_script.cpp
    src/editor/editor_mission.cpp
    src/editor/mission_kit.cpp
    src/editor/generator_host.cpp
    src/editor/mapgen_backend.cpp
    src/editor/clips.cpp
    src/editor/editor_core.cpp
    src/editor/decorations.cpp  # decoration props as editor objects (docs/decoration-props.md)
    src/editor/fake_models.cpp
    # The editor's MCP server for AI assistants (docs/editor-mcp.md): protocol, tools, headless host; pure.
    src/editor/mcp/encode.cpp
    src/editor/mcp/tools.cpp
    src/editor/mcp/server.cpp
    src/editor/mcp/headless_host.cpp
)
target_include_directories(d2k_core PUBLIC src)

# Networking (docs/multiplayer.md Phase B): the lockstep session over a datagram transport (UDP
# sockets, an in-process loopback for tests). No SDL; the only OS calls are the sockets in udp.cpp.
# Internet play (docs/online-play.md): server/ holds opend2k-server (the online server, standalone
# C++20) and the rendezvous protocol + UDP socket it shares with the game (opend2k_rendezvous).
if(D2K_IOS OR ANDROID)
    set(D2K_SERVER OFF CACHE BOOL "Build opend2k-server (the online server) and its tests")
endif()
add_subdirectory(server)
add_library(d2k_net STATIC
    src/net/internet_transport.cpp
    src/net/online_regions.cpp
    src/net/loopback.cpp
    src/net/udp.cpp
    src/net/protocol.cpp
    src/net/net_session.cpp
    src/net/local_pair.cpp
    src/net/handshake.cpp
    src/net/lobby.cpp
    src/net/lobby_memory.cpp
    src/net/discovery.cpp
    src/net/file_transfer.cpp
    src/net/save_transfer.cpp
    src/net/local_link.cpp
)
target_link_libraries(d2k_net PUBLIC d2k_core opend2k_rendezvous)
if(WIN32)
    target_link_libraries(d2k_net PUBLIC ws2_32 iphlpapi)
endif()

# LZMA SDK decoder (Igor Pavlov, public domain) for NSIS installers (src/formats/nsis.cpp).
add_library(d2k_lzma STATIC third_party/lzma/LzmaDec.c)
target_include_directories(d2k_lzma PUBLIC third_party/lzma)
if(NOT MSVC)
    target_compile_options(d2k_lzma PRIVATE -O2)  # fast unpacking even in Debug builds
endif()
target_link_libraries(d2k_core PRIVATE d2k_lzma)
# PKWARE DCL "explode" decoder (Mark Adler's blast, zlib licence) for InstallShield 3 archives
# (src/formats/is3.cpp: the original CD's SETUP.Z).
add_library(d2k_blast STATIC third_party/blast/blast.c)
target_include_directories(d2k_blast PUBLIC third_party/blast)
if(NOT MSVC)
    target_compile_options(d2k_blast PRIVATE -O2)
endif()
target_link_libraries(d2k_core PRIVATE d2k_blast)
# Ogg Vorbis in user mods. Same bundled decoder on every platform, memory input only.
add_library(d2k_vorbis STATIC third_party/stb/stb_vorbis.c)
target_include_directories(d2k_vorbis PUBLIC third_party/stb)
target_compile_definitions(d2k_vorbis PUBLIC STB_VORBIS_NO_STDIO STB_VORBIS_NO_PUSHDATA_API STB_VORBIS_NO_COMMENTS
                                             STB_VORBIS_MAX_CHANNELS=2)
set_target_properties(d2k_vorbis PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Optional zlib for deflate-compressed NSIS installers (Gruntmods uses LZMA).
if(D2K_IOS)
    # iOS: the SDK's libz by name (an absolute .tbd path would pin the device SDK in Simulator builds).
    target_link_libraries(d2k_core PRIVATE z)
    target_compile_definitions(d2k_core PRIVATE D2K_HAVE_ZLIB=1)
else()
    # macOS / Linux have a system zlib; Windows usually not (then deflate installers are refused,
    # the Gruntmods installers are LZMA and still work). D2K_FETCH_ZLIB=ON builds zlib from source.
    option(D2K_FETCH_ZLIB "Download and build zlib when it is not installed (deflate NSIS installers)" OFF)
    find_package(ZLIB QUIET)
    if(NOT ZLIB_FOUND AND D2K_FETCH_ZLIB)
        include(cmake/FetchZLIB.cmake)
    endif()
endif()
if(ZLIB_FOUND AND NOT D2K_IOS)
    target_link_libraries(d2k_core PRIVATE ZLIB::ZLIB)
    target_compile_definitions(d2k_core PRIVATE D2K_HAVE_ZLIB=1)
endif()
# Bit-exact float math in the simulation (audit-1 item 5; docs/building.md "Determinism").
d2k_deterministic_fp(d2k_core)

# Native executable: SDL3 platform layer + renderer.
set(D2K_APP_SOURCES
    src/platform/app.cpp
    src/platform/window_mode.cpp
    src/platform/watchdog.cpp
    src/platform/artpack_download.cpp
    src/platform/app_update.cpp
    src/platform/http_client.cpp
    src/platform/workshop_client.cpp
    src/platform/workshop_account.cpp
    src/platform/qr_code.cpp
    src/platform/pack_update.cpp
    src/platform/pack_update_http.cpp
    src/platform/audio.cpp
    src/platform/campaign_screens.cpp
    src/platform/catalog.cpp
    src/platform/community_menu.cpp
    src/platform/menu_community.cpp
    src/platform/menu_workshop.cpp
    src/platform/achievements.cpp
    src/platform/award_icon.cpp
    src/platform/menu_achievements.cpp
    src/platform/menu_subtitles.cpp
    src/platform/session_achievements.cpp
    src/platform/workshop_screen.cpp
    src/platform/workshop_online.cpp
    src/platform/workshop_campaign.cpp
    src/platform/menu_multiplayer.cpp
    src/platform/colour_picker.cpp
    src/platform/mp_files.cpp
    src/platform/mp_downloads.cpp
    src/platform/menu_internet.cpp
    src/platform/menu_split.cpp
    src/platform/menu_artpack.cpp
    src/platform/menu_update.cpp
    src/platform/menu_restore.cpp
    src/platform/menu_warn3d.cpp
    src/platform/menu_wifi.cpp
    src/platform/menu_wifi_send.cpp
    src/platform/wifi_receive.cpp
    src/platform/wifi_send.cpp
    src/platform/qr_scan.cpp
    src/platform/original_community.cpp
    src/platform/data_dir.cpp
    src/platform/downloads_watch.cpp
    src/platform/installer_import.cpp
    src/platform/cd_import.cpp
    src/platform/log_file.cpp
    src/platform/language.cpp
    src/platform/game_data.cpp
    src/platform/map_labels.cpp
    src/platform/game_options.cpp
    src/platform/mod_options.cpp
    src/platform/menu.cpp
    src/platform/menu_starts.cpp
    src/platform/menu_setup.cpp
    src/platform/editor_screen.cpp
    src/platform/editor_view.cpp
    src/platform/editor_plain_chrome.cpp
    src/platform/editor_chrome.cpp
    src/platform/editor_panels.cpp
    src/platform/editor_dialogs.cpp
    src/platform/editor_link.cpp
    src/platform/editor_assistant.cpp
    src/platform/mcp_main.cpp
    src/platform/editor_symbols.cpp
    src/platform/music.cpp
    src/platform/mod_audio.cpp
    src/platform/movie_player.cpp
    src/platform/subtitle_tracks.cpp
    src/platform/subtitle_overlay.cpp
    src/platform/movies.cpp
    src/platform/options.cpp
    src/platform/session.cpp
    src/platform/keybindings.cpp
    src/platform/gamepad_bindings.cpp
    src/platform/gamepad_logic.cpp
    src/platform/gamepad.cpp
    src/platform/pad_script.cpp
    src/platform/pad_glyphs.cpp
    src/platform/key_bindings_page.cpp
    src/platform/input_check.cpp
    src/platform/preset_previews.cpp
    src/platform/option_clips.cpp
    src/platform/cheat_menu.cpp
    src/platform/rally_ui.cpp
    src/platform/saves.cpp
    src/platform/mp_start.cpp
    src/platform/net_game.cpp
    src/platform/net_online.cpp
    src/platform/session_net.cpp
    src/platform/session_split.cpp
    src/platform/split_screen.cpp
    src/platform/split_check.cpp
    src/platform/app_split.cpp
    src/platform/session_coop.cpp
    src/platform/session_sites.cpp
    src/platform/session_ping.cpp
    src/platform/session_ally.cpp
    src/platform/session_radar.cpp
    src/platform/session_replay.cpp
    src/platform/settings.cpp
    src/platform/stereo.cpp
    src/platform/sim_test.cpp
    src/platform/mapgen_tool.cpp
    src/platform/sound_bank.cpp
    src/platform/touch_controls.cpp
    src/platform/touch_logic.cpp
    src/platform/platform_info.cpp
    src/platform/ui.cpp
    src/platform/uil_view.cpp
    src/platform/uil_pages.cpp
    src/platform/original_menus.cpp
    src/platform/ingame_pages.cpp
    src/render/tileset.cpp
    src/render/sprites.cpp
    src/render/art_pack.cpp
    src/render/guard_sprites.cpp
    src/render/decor_assets.cpp
    src/render/decor_sprites.cpp
    src/render/mod_art.cpp
    src/render/effects.cpp
    src/render/effects_weapons.cpp
    src/render/effects_events.cpp
    src/render/worm_sand.cpp
    src/render/effects_hulks.cpp
    src/render/effects_devastator.cpp
    src/render/effects_fire.cpp
    src/render/effects_budget.cpp
    src/render/effects_craters.cpp
    src/render/map_renderer.cpp
    src/render/soft_shroud.cpp
    src/render/shroud_haze.cpp
    src/render/wildlife.cpp
    src/render/wildlife_anim.cpp
    src/render/wildlife_models.cpp
    src/render/wildlife_raster.cpp
    src/render/wildlife_2d.cpp
    src/render/breach_raster.cpp
    src/render/sandworm_2d.cpp
    src/render/wind_layer.cpp
    src/render/scene_lights.cpp
    src/render/weld_fx.cpp
    src/render/buildup_fx.cpp
    src/render/site_crane.cpp
    src/render/site_crane_2d.cpp
    src/render/building_dropin.cpp
    src/render/effects_dropin.cpp
    src/render/effects_assemble.cpp
    src/render/effects_rise.cpp
    src/render/bloom.cpp
    src/render/hdr.cpp
    src/render/minimap.cpp
    src/render/map_overview.cpp  # render::MapOverview (docs/large-maps.md): minimap / Original radar / previews
    src/render/large_radar.cpp
    src/render/order_feedback.cpp
    src/render/target_lines.cpp
    src/render/text.cpp
    src/render/ttf_font.cpp
    src/render/ui_text.cpp
    src/render/sidebar.cpp
    src/render/production_menu.cpp
    src/render/producer_shortcuts.cpp
    src/render/ui_skin.cpp
    src/render/veterancy_ui.cpp
    src/render/command_panel.cpp
    src/render/phone_hud.cpp
    src/render/classic_sidebar.cpp
    src/render/image.cpp
    src/render/mem_stats.cpp
    src/render/map_preview.cpp
    src/render/vehicle_motion.cpp
    src/render/muzzle_tips.cpp
    src/render/cursor.cpp
    src/render3d/gpu.cpp
    src/render3d/gpu_probe.cpp
    src/render3d/camera3d.cpp
    src/render3d/terrain.cpp
    src/render3d/bridge_mesh.cpp
    src/render3d/surround.cpp
    src/render3d/terrain_v2.cpp
    src/render3d/ground_clutter.cpp
    src/render3d/ground_cache.cpp
    src/render3d/wildlife3d.cpp
    src/render3d/sandworm3d.cpp
    src/render3d/sandworm.cpp
    src/render3d/sandworm_mesh.cpp
    src/render3d/sandworm_fx.cpp
    src/render3d/photo_terrain.cpp
    src/render3d/ssao.cpp
    src/render3d/shroud_haze3d.cpp
    src/render3d/haze_textures.cpp
    src/render3d/terrain_guide.cpp
    src/render3d/terrain_bake.cpp
    src/render3d/renderer3d.cpp
    src/render3d/cinematic_fx.cpp
    src/render3d/wrecks.cpp
    src/render3d/models.cpp
    src/render3d/models_life.cpp
    src/render3d/models_factory.cpp
    src/render3d/factory_floor.cpp
    src/render3d/repair_service.cpp
    src/render3d/model_gltf.cpp
    src/render3d/model_assembly.cpp
    src/render3d/model_drive.cpp
    src/render3d/track_marks.cpp
    src/render3d/model_anim.cpp
    src/render3d/infantry_motion.cpp
    src/render3d/model_atlas.cpp
    src/render3d/infantry_atlas.cpp
    src/render3d/machinery_atlas.cpp
    src/render3d/shader_blobs.cpp
)
# The faithful terrain's layout guide reads every tile pixel of the map at mission start (a few
# million pixels of image processing): fast even in Debug builds (as the LZMA decoder above).
if(NOT MSVC)
    set_source_files_properties(src/render3d/terrain_guide.cpp PROPERTIES COMPILE_OPTIONS "-O2")
    # The world beyond the map: a few hundred thousand noise samples at map start.
    set_source_files_properties(src/render3d/surround.cpp PROPERTIES COMPILE_OPTIONS "-O2")
    # Model textures are block-compressed on the loader threads (render3d/model_texture.*): seconds in -O0.
    set_source_files_properties(src/render3d/model_texture.cpp PROPERTIES COMPILE_OPTIONS "-O2")
    # Deform the sandworm, light its falling sand and build the skin texture in real time in Debug too.
    set_source_files_properties(src/render/worm_sand.cpp src/render/breach_raster.cpp src/render3d/sandworm.cpp src/render3d/sandworm_mesh.cpp src/render3d/sandworm_fx.cpp
                                PROPERTIES COMPILE_OPTIONS "-O2")
    # Wildlife: a few thousand vertices are built and (Enhanced 2D) rasterised or (3D) written out every frame.
    set_source_files_properties(src/render/wildlife_models.cpp src/render/wildlife_raster.cpp src/render/wildlife_anim.cpp
                                src/render/wildlife_2d.cpp src/render3d/wildlife3d.cpp PROPERTIES COMPILE_OPTIONS "-O2")
endif()
# The Enhanced UI's fonts (third_party/fonts, OFL) compiled in; stb_truetype rasterises them.
include(cmake/EmbedFonts.cmake)
d2k_embed_fonts(D2K_EMBEDDED_FONTS)
list(APPEND D2K_APP_SOURCES ${D2K_EMBEDDED_FONTS})
# meshoptimizer's simplifier (MIT): the Enhanced soldiers' levels of detail (src/render3d/models.cpp).
add_library(d2k_meshopt STATIC third_party/meshoptimizer/simplifier.cpp third_party/meshoptimizer/vcacheoptimizer.cpp
            third_party/meshoptimizer/allocator.cpp)
target_include_directories(d2k_meshopt PUBLIC third_party/meshoptimizer)
set_target_properties(d2k_meshopt PROPERTIES POSITION_INDEPENDENT_CODE ON)
# QR Code generator (Project Nayuki, MIT) for the Wi-Fi receive page's code (src/platform/menu_wifi.cpp).
add_library(d2k_qrcodegen STATIC third_party/qrcodegen/qrcodegen.cpp)
target_include_directories(d2k_qrcodegen PUBLIC third_party/qrcodegen)
target_compile_features(d2k_qrcodegen PUBLIC cxx_std_20)
# quirc (Daniel Beer, ISC) reads the other device's QR code for "Send to another device" (src/platform/qr_scan.cpp).
add_library(d2k_quirc STATIC third_party/quirc/quirc.c third_party/quirc/decode.c third_party/quirc/identify.c
            third_party/quirc/version_db.c)
target_include_directories(d2k_quirc PUBLIC third_party/quirc)
if(NOT MSVC)
    target_link_libraries(d2k_quirc PRIVATE m)
endif()
# Compiled once, linked into the command-line binary and the macOS app bundle.
add_library(d2k_frontend OBJECT ${D2K_APP_SOURCES})
if(NOT D2K_IOS AND NOT ANDROID)
    target_sources(d2k_frontend PRIVATE src/platform/subtitle_generator.cpp src/platform/subtitle_models.cpp)
    target_compile_definitions(d2k_frontend PUBLIC D2K_SUBTITLE_TOOLS=1)
endif()
target_link_libraries(d2k_frontend PRIVATE d2k_meshopt)
target_link_libraries(d2k_frontend PUBLIC d2k_core d2k_net d2k_qrcodegen d2k_quirc d2k_vorbis SDL3::SDL3)
# HTTPS for the in-app art pack download (platform/http_client.hpp): the platform's own stack.
# Apple: NSURLSession (ARC); Windows: WinHTTP; Android: HttpURLConnection (JNI); elsewhere libcurl loaded at run time (dlopen; no
# build dependency). macOS also builds the libcurl backend (D2K_HTTP_BACKEND=curl tests it).
if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
    # platform/trackpad_rotate.mm: the trackpad's rotate gesture (macOS: AppKit; iPadOS: UIKit, linked with SDL).
    target_sources(d2k_frontend PRIVATE src/platform/http_client_apple.mm src/platform/mac_display.mm src/platform/trackpad_rotate.mm)
    set_source_files_properties(src/platform/http_client_apple.mm src/platform/mac_display.mm src/platform/trackpad_rotate.mm
                                PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_compile_definitions(d2k_frontend PRIVATE D2K_HTTP_HAVE_NATIVE=1)
    target_link_libraries(d2k_frontend PUBLIC "-framework Foundation")
    if(NOT D2K_IOS)
        target_link_libraries(d2k_frontend PUBLIC "-framework AppKit" "-framework QuartzCore")  # platform/mac_display.mm
        target_sources(d2k_frontend PRIVATE src/platform/http_client_curl.cpp)
        target_compile_definitions(d2k_frontend PRIVATE D2K_HTTP_HAVE_CURL=1)
    endif()
elseif(ANDROID)
    # java.net.HttpURLConnection through JNI (android/app/src/main/java/org/opend2k/HttpBridge.java).
    target_sources(d2k_frontend PRIVATE src/platform/http_client_android.cpp)
    # Meta Horizon OS stereo surface composition (android/app/src/main/java/org/opend2k/HorizonStereo.java).
    target_sources(d2k_frontend PRIVATE src/platform/horizon_stereo_android.cpp)
    target_compile_definitions(d2k_frontend PRIVATE D2K_HTTP_HAVE_NATIVE=1)
elseif(WIN32)
    target_sources(d2k_frontend PRIVATE src/platform/http_client_win.cpp)
    target_compile_definitions(d2k_frontend PRIVATE D2K_HTTP_HAVE_NATIVE=1)
    target_link_libraries(d2k_frontend PUBLIC winhttp shell32 ole32)  # shell32/ole32: the Downloads known folder (platform/downloads_watch.cpp)
else()
    target_sources(d2k_frontend PRIVATE src/platform/http_client_curl.cpp)
    target_compile_definitions(d2k_frontend PRIVATE D2K_HTTP_HAVE_CURL=1)
    target_link_libraries(d2k_frontend PUBLIC ${CMAKE_DL_LIBS})
endif()
target_compile_definitions(d2k_frontend PRIVATE "D2K_VERSION=\"${PROJECT_VERSION}${D2K_VERSION_SUFFIX}\"")
# Desktop app name: the macOS bundle name and the window title. Development builds keep "Dune 2000";
# release builds (tools/release/package_*.sh) pass -DD2K_APP_NAME=OpenD2K. Settings, saves and
# unpacked data stay in SDL_GetPrefPath("OpenD2K", "Dune 2000") either way.
set(D2K_APP_NAME "Dune 2000" CACHE STRING "Desktop app name (macOS bundle, window title)")
target_compile_definitions(d2k_frontend PRIVATE "D2K_APP_TITLE=\"${D2K_APP_NAME}\"")
# cgltf (MIT, Johannes Kuhlmann) for glTF model packs (src/render3d/model_gltf.cpp).
target_include_directories(d2k_frontend PRIVATE third_party/cgltf)
# The Imperial skirmish unit must also work in Original with no art pack installed.
set(_guard_png "${CMAKE_CURRENT_SOURCE_DIR}/assets/models/imperial-guard.png")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_guard_png}")
file(READ "${_guard_png}" _guard_hex HEX)
# Keep each generated line small for the Windows compiler.
string(REPEAT "[0-9a-f]" 32 _guard_line)
string(REGEX REPLACE "(${_guard_line})" "\\1\n" _guard_hex "${_guard_hex}")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _guard_bytes "${_guard_hex}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/guard_atlas.inc" CONTENT "@_guard_bytes@\n" @ONLY)
target_include_directories(d2k_frontend PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
# 3D shaders: MSL (in the sources) + SPIR-V (src/render3d/shaders_spirv.inc, checked in) always;
# DXIL for Direct3D 12 when dxc is available (Windows SDK / Vulkan SDK; cmake/CompileShadersDXIL.cmake).
include(cmake/CompileShadersDXIL.cmake)
d2k_dxil_shaders(d2k_frontend)

# OpenD2K's own language assets the Apple bundles carry (platform/language.hpp findOwnText, platform/bundled_asset.hpp;
# docs/languages.md): a change relinks the macOS app so its POST_BUILD copy runs before the bundle is signed.
if(APPLE)
    file(GLOB D2K_LANG_ASSETS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/lang/ru/*" "${CMAKE_SOURCE_DIR}/assets/lang/uk/*"
         "${CMAKE_SOURCE_DIR}/assets/lang/zh-CN/*" "${CMAKE_SOURCE_DIR}/assets/lang/ko-KR/*" "${CMAKE_SOURCE_DIR}/assets/lang/nl/*"
             "${CMAKE_SOURCE_DIR}/assets/lang/pl/*")
endif()

if(D2K_TVOS)
    include(cmake/TVOSApp.cmake)
    return()  # tvOS: the app target only
elseif(D2K_IOS)
    include(cmake/IOSApp.cmake)
    return()  # iOS: the app target only (no command-line binary, no tests)
endif()

if(ANDROID)
    # Android (android/: the Gradle project, docs/android.md): SDL's Java activity loads libSDL3.so and
    # libmain.so and calls SDL_main (SDL_main.h in main.cpp). Built by Gradle's externalNativeBuild.
    add_library(main SHARED src/platform/main.cpp)
    target_link_libraries(main PRIVATE d2k_frontend)
    # D2K_ANDROID_TESTS (docs/android.md "Checks on a device ABI"): also the command-line d2k (--simtest, --mp-selftest)
    # and game_test, run with adb shell on a device / emulator of that ABI (e.g. armeabi-v7a, x86: 32-bit determinism).
    option(D2K_ANDROID_TESTS "Android: also build the command-line d2k and game_test for adb shell" OFF)
    if(NOT D2K_ANDROID_TESTS)
        return()  # Android: the app library only (no command-line binary, no tests)
    endif()
endif()

add_executable(d2k src/platform/main.cpp)
target_link_libraries(d2k PRIVATE d2k_frontend)
if(ANDROID)
    target_compile_definitions(d2k PRIVATE SDL_MAIN_HANDLED)  # a plain main() for adb shell (no SDL activity)
endif()

# macOS: "Dune 2000.app" (D2K_APP_NAME; release builds "OpenD2K.app"; double-clickable; finds the game data next to the bundle, in the
# saved settings, or asks for the folder). SDL3 is copied into Contents/Frameworks.
# No original game data goes into the bundle.
option(D2K_APP_BUNDLE "Build the macOS app bundle \"Dune 2000.app\"" ${APPLE})
if(APPLE AND D2K_APP_BUNDLE)
    if(CMAKE_OSX_DEPLOYMENT_TARGET)
        set(_d2k_min "${CMAKE_OSX_DEPLOYMENT_TARGET}")
    else()
        execute_process(COMMAND xcrun --sdk macosx --show-sdk-version OUTPUT_VARIABLE _d2k_min
                        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(NOT _d2k_min)
            set(_d2k_min "11.0")
        endif()
    endif()
    set(D2K_MACOS_MINIMUM "${_d2k_min}" CACHE STRING "LSMinimumSystemVersion of the app bundle")
    set(D2K_MACOS_BUNDLE_ID "com.d2kmac.dune2000" CACHE STRING "macOS bundle identifier (release builds: com.opend2k.app)")
    set(D2K_MACOS_ICON "${CMAKE_SOURCE_DIR}/cmake/macos/OpenD2K.icns")  # from assets/icon (our own art)
    set_source_files_properties(${D2K_MACOS_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    # Relink when translations change so POST_BUILD copies them before BundleSDL.cmake signs the app.
    set(_d2k_locale_stamp "${CMAKE_CURRENT_BINARY_DIR}/d2k_app_locale.cpp")
    add_custom_command(OUTPUT "${_d2k_locale_stamp}"
        COMMAND ${CMAKE_COMMAND} -E touch "${_d2k_locale_stamp}"
        DEPENDS ${D2K_LANG_ASSETS}
        VERBATIM)
    add_executable(d2k_app MACOSX_BUNDLE src/platform/main.cpp ${D2K_MACOS_ICON} "${_d2k_locale_stamp}")
    target_link_libraries(d2k_app PRIVATE d2k_frontend)
    set_target_properties(d2k_app PROPERTIES
        OUTPUT_NAME "${D2K_APP_NAME}"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/cmake/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_NAME "${D2K_APP_NAME}"
        MACOSX_BUNDLE_GUI_IDENTIFIER "${D2K_MACOS_BUNDLE_ID}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "1"
        MACOSX_BUNDLE_ICON_FILE "OpenD2K.icns"
        BUILD_WITH_INSTALL_RPATH ON
        INSTALL_RPATH "@executable_path/../Frameworks")
    # Built-in 3D models (our own, tools/models/): Contents/Resources/assets/models
    # (SDL_GetBasePath of a bundle = Contents/Resources; render3d/models.cpp builtInModelsDir).
    add_custom_command(TARGET d2k_app POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/models"
            "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/assets/models"
        # Designed 3D terrain (render3d/terrain_v2.*): rock meshes + the CC0 textures fetched by
        # tools/fetch_terrain_assets.py (whatever is there; without the textures it uses the tiles).
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/terrain"
            "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/assets/terrain"
        # The pre-rendered Graphics / welcome page previews (platform/preset_previews.hpp).
        COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/assets/previews"  # (no pictures of an older set)
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/previews"
            "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/assets/previews"
        # The looping clips of the option descriptions (platform/option_clips.hpp).
        COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/assets/option-clips"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/option-clips"
            "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/assets/option-clips"
        # OpenD2K's own Russian, Ukrainian and Dutch text and the Simplified Chinese text + font (platform/language.hpp
        # findOwnText, platform/bundled_asset.hpp; docs/languages.md).
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/lang/ru"
            "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/assets/lang/ru"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/lang/uk"
            "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/assets/lang/uk"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/lang/nl"
            "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/assets/lang/nl"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/lang/pl"
            "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/assets/lang/pl"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/lang/zh-CN"
            "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/assets/lang/zh-CN"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/lang/ko-KR"
            "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/assets/lang/ko-KR"
        # Last: SDL3 into Contents/Frameworks and the ad-hoc signature over everything copied above.
        COMMAND ${CMAKE_COMMAND}
            -DAPP=$<TARGET_BUNDLE_DIR:d2k_app>
            -DEXE=$<TARGET_FILE:d2k_app>
            -DSDL=$<TARGET_FILE:SDL3::SDL3>
            -DSONAME=$<TARGET_SONAME_FILE_NAME:SDL3::SDL3>
            -P ${CMAKE_SOURCE_DIR}/cmake/BundleSDL.cmake
        COMMENT "Bundling assets, language files and SDL3 into ${D2K_APP_NAME}.app")
    # OpenD2K's own missions (campaigns/: our mission scripts and text, no maps; platform/data_dir.hpp
    # builtinCampaignsDir, docs/emperor-campaign.md): Contents/Resources/campaigns.
    # A step of its own that follows the mission files, not a POST_BUILD step of the app: a commit that
    # changes only missions does not relink the app, and the copy in the bundle is the one the app finds first.
    if(EXISTS "${CMAKE_SOURCE_DIR}/campaigns")
        file(GLOB_RECURSE D2K_CAMPAIGN_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/campaigns/*")
        add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/campaigns_bundled.stamp"
            COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/campaigns"
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/campaigns"
                "$<TARGET_BUNDLE_CONTENT_DIR:d2k_app>/Resources/campaigns"
            COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:d2k_app>"
            COMMAND ${CMAKE_COMMAND} -E touch "${CMAKE_BINARY_DIR}/campaigns_bundled.stamp"
            DEPENDS ${D2K_CAMPAIGN_FILES} d2k_app
            COMMENT "Copying the built-in campaigns into ${D2K_APP_NAME}.app")
        add_custom_target(d2k_app_campaigns ALL DEPENDS "${CMAKE_BINARY_DIR}/campaigns_bundled.stamp")
    endif()
endif()

# Windows / Linux: the game executable(s), SDL3 runtime next to them, built-in models, install
# rules for a portable folder (cmake --install build --prefix dist). cmake/Desktop.cmake.
if(NOT APPLE)
    include(cmake/Desktop.cmake)
endif()
# The OpenD2K Launcher (Windows, macOS, Linux; docs/launcher.md).
include(cmake/Launcher.cmake)

foreach(t d2k_core d2k_net d2k_frontend d2k ${D2K_EXTRA_APP_TARGETS})
    d2k_project_options(${t})
    d2k_warnings(${t})
endforeach()

# Tests (use the local original game data when present; without it the data tests are skipped).
set(D2K_TEST_DATA_DIR "${CMAKE_SOURCE_DIR}/game/Dune 2000/data" CACHE PATH
    "Original game data folder used by formats_test / game_test (skipped when missing)")
file(TO_CMAKE_PATH "${D2K_TEST_DATA_DIR}" D2K_TEST_DATA_DIR_FWD)  # forward slashes: it becomes a C string
enable_testing()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(sdl_resources_test tests/sdl_resources_test.cpp)
    target_link_libraries(sdl_resources_test PRIVATE SDL3::SDL3)
    d2k_project_options(sdl_resources_test)
    add_test(NAME sdl_resources_test COMMAND sdl_resources_test)
    option(D2K_TEST_VULKAN_RESOURCES "Run the SDL resource regression on a local Vulkan display/GPU" OFF)
    if(D2K_TEST_VULKAN_RESOURCES)
        add_test(NAME sdl_vulkan_resources_test COMMAND sdl_resources_test --vulkan)
    endif()
endif()
# render/ui_text.cpp is pure (no SDL): the Ukrainian UI text coverage check.
add_executable(formats_test tests/formats_test.cpp src/render/ui_text.cpp)
target_link_libraries(formats_test PRIVATE d2k_core)
target_compile_definitions(formats_test PRIVATE D2K_GAME_DATA_DIR="${D2K_TEST_DATA_DIR_FWD}")
add_test(NAME formats_test COMMAND formats_test)

# The internet transport against an in-process opend2k-server over 127.0.0.1 (no game data needed).
if(TARGET opend2k_server_core)
    add_executable(online_test tests/online_test.cpp)
    target_link_libraries(online_test PRIVATE d2k_net opend2k_server_core)
    d2k_project_options(online_test)
    add_test(NAME online_test COMMAND online_test)
endif()

# (+ the key bindings table: pure apart from SDL's scancode names; testKeyBindings; + the 3D camera's maths for
#  testStereoCamera: no SDL, not part of d2k_core)
add_executable(game_test tests/game_test.cpp src/platform/keybindings.cpp src/platform/gamepad_bindings.cpp
               src/platform/mp_start.cpp
               src/platform/gamepad_logic.cpp src/platform/wifi_receive.cpp src/platform/wifi_send.cpp
               src/platform/qr_scan.cpp src/render3d/camera3d.cpp
               src/render3d/model_anim.cpp src/render3d/infantry_motion.cpp src/render3d/sandworm.cpp src/render/worm_sand.cpp
               src/render3d/sandworm_mesh.cpp src/render3d/sandworm_fx.cpp src/render/breach_raster.cpp
               src/platform/touch_logic.cpp src/platform/rally_ui.cpp src/platform/pack_update.cpp
               src/launcher/launcher_core.cpp src/launcher/launcher_place.cpp)
target_link_libraries(game_test PRIVATE d2k_core d2k_net d2k_qrcodegen d2k_quirc d2k_vorbis SDL3::SDL3)
if(TARGET opend2k_server_core)  # testOnlineMesh: internet games against an in-process online server
    target_link_libraries(game_test PRIVATE opend2k_server_core)
    target_compile_definitions(game_test PRIVATE D2K_HAVE_SERVER_CORE=1)
endif()
target_compile_definitions(game_test PRIVATE D2K_GAME_DATA_DIR="${D2K_TEST_DATA_DIR_FWD}")
# MSVC gives the main thread 1 MB of stack (macOS / Linux: 8 MB). game_test's data-backed tests keep the player's map,
# mission and tile attributes by value: testYourHouse (~405 KB of locals in Release) calls testYourHouseAllMissions
# (~604 KB), which overflowed it (0xC00000FD after testPlayAs; every later test was skipped on Windows).
if(MSVC)
    target_link_options(game_test PRIVATE /STACK:8388608)
endif()
add_test(NAME game_test COMMAND game_test)

foreach(t d2k_core d2k_net d2k_frontend d2k game_test formats_test opend2k_server_core)
    if(TARGET ${t})
        d2k_sanitize(${t})
    endif()
endforeach()

# The map editor's core (docs/map-editor.md): round trip of the player's own map files (in memory), writers, history,
# symmetry, validation, the write gate and the share rule.
add_executable(editor_test tests/editor_test.cpp)
target_link_libraries(editor_test PRIVATE d2k_core)
d2k_project_options(editor_test)
target_compile_definitions(editor_test PRIVATE D2K_GAME_DATA_DIR="${D2K_TEST_DATA_DIR_FWD}")
add_test(NAME editor_test COMMAND editor_test)

add_executable(workshop_test tests/workshop_test.cpp)
target_link_libraries(workshop_test PRIVATE d2k_core)
d2k_project_options(workshop_test)
add_test(NAME workshop_test COMMAND workshop_test)

add_executable(workshop_client_test tests/workshop_client_test.cpp src/platform/workshop_client.cpp src/platform/workshop_account.cpp)
target_link_libraries(workshop_client_test PRIVATE d2k_core $<$<PLATFORM_ID:Darwin>:-framework\ CoreFoundation>)
d2k_project_options(workshop_client_test)
add_test(NAME workshop_client_test COMMAND workshop_client_test)

# Against the real website code on this computer (docs/workshop.md): built, not run by ctest.
add_executable(workshop_site_test tests/workshop_site_test.cpp)
target_link_libraries(workshop_site_test PRIVATE d2k_frontend)
d2k_project_options(workshop_site_test)

add_executable(workshop_screen_test tests/workshop_screen_test.cpp)
target_link_libraries(workshop_screen_test PRIVATE d2k_frontend)
d2k_project_options(workshop_screen_test)
add_test(NAME workshop_screen_test COMMAND workshop_screen_test)

# The editor's MCP server for AI assistants (docs/editor-mcp.md): protocol, tools, IP rule, the live link over
# 127.0.0.1 and (with game data) the owner's Harkonnen-against-the-Emperor scenario played headless.
add_executable(mcp_test tests/mcp_test.cpp src/platform/editor_link.cpp)
target_link_libraries(mcp_test PRIVATE d2k_core d2k_net)
d2k_project_options(mcp_test)
target_compile_definitions(mcp_test PRIVATE D2K_GAME_DATA_DIR="${D2K_TEST_DATA_DIR_FWD}")
add_test(NAME mcp_test COMMAND mcp_test)
add_test(NAME mcp_stdio COMMAND ${CMAKE_COMMAND} -DD2K=$<TARGET_FILE:d2k> "-DDATA=${D2K_TEST_DATA_DIR}"
                                -DWORK=${CMAKE_BINARY_DIR}/mcp_stdio -P ${CMAKE_SOURCE_DIR}/tests/mcp/stdio_check.cmake)

add_executable(editor_ui_test tests/editor_ui_test.cpp)
target_link_libraries(editor_ui_test PRIVATE d2k_core)
d2k_project_options(editor_ui_test)
add_test(NAME editor_ui_test COMMAND editor_ui_test)

add_executable(guard_sprites_test tests/guard_sprites_test.cpp)
target_link_libraries(guard_sprites_test PRIVATE d2k_frontend)
d2k_project_options(guard_sprites_test)
add_test(NAME guard_sprites_test COMMAND guard_sprites_test)

add_executable(art_pack_discovery_test tests/art_pack_discovery_test.cpp)
target_link_libraries(art_pack_discovery_test PRIVATE d2k_frontend)
d2k_project_options(art_pack_discovery_test)
add_test(NAME art_pack_discovery_test COMMAND art_pack_discovery_test)

add_executable(tower_anchors_test tests/tower_anchors_test.cpp)
target_link_libraries(tower_anchors_test PRIVATE d2k_frontend)
d2k_project_options(tower_anchors_test)
add_test(NAME tower_anchors_test COMMAND tower_anchors_test)

add_executable(model_sides_test tests/model_sides_test.cpp)
target_link_libraries(model_sides_test PRIVATE d2k_frontend)
d2k_project_options(model_sides_test)
add_test(NAME model_sides_test COMMAND model_sides_test)

add_executable(achievements_test tests/achievements_test.cpp src/platform/achievements.cpp)
target_include_directories(achievements_test PRIVATE src)
d2k_project_options(achievements_test)
add_test(NAME achievements_test COMMAND achievements_test)

add_executable(subtitles_test tests/subtitles_test.cpp)
target_link_libraries(subtitles_test PRIVATE d2k_core)
d2k_project_options(subtitles_test)
add_test(NAME subtitles_test COMMAND subtitles_test)

add_executable(subtitle_store_test tests/subtitle_store_test.cpp src/platform/subtitle_tracks.cpp)
target_link_libraries(subtitle_store_test PRIVATE d2k_core)
d2k_project_options(subtitle_store_test)
add_test(NAME subtitle_store_test COMMAND subtitle_store_test)

add_executable(subtitle_overlay_test tests/subtitle_overlay_test.cpp)
target_link_libraries(subtitle_overlay_test PRIVATE d2k_frontend)
d2k_project_options(subtitle_overlay_test)
add_test(NAME subtitle_overlay_test COMMAND subtitle_overlay_test)

if(NOT ANDROID)
    add_executable(subtitle_generator_test tests/subtitle_generator_test.cpp)
    target_link_libraries(subtitle_generator_test PRIVATE d2k_frontend)
    d2k_project_options(subtitle_generator_test)
    add_test(NAME subtitle_generator_test COMMAND subtitle_generator_test)
endif()

add_executable(site_crane_test tests/site_crane_test.cpp src/render/site_crane.cpp)
target_include_directories(site_crane_test PRIVATE src)
d2k_project_options(site_crane_test)
add_test(NAME site_crane_test COMMAND site_crane_test)

add_executable(factory_floor_test tests/factory_floor_test.cpp src/render3d/factory_floor.cpp
                                  src/render3d/repair_service.cpp)
target_include_directories(factory_floor_test PRIVATE src)
d2k_project_options(factory_floor_test)
add_test(NAME factory_floor_test COMMAND factory_floor_test)

add_executable(terrain_cache_test tests/terrain_cache_test.cpp)
target_include_directories(terrain_cache_test PRIVATE src)
d2k_project_options(terrain_cache_test)
add_test(NAME terrain_cache_test COMMAND terrain_cache_test)
add_executable(ground_tiles_test tests/ground_tiles_test.cpp src/render3d/camera3d.cpp)
target_include_directories(ground_tiles_test PRIVATE src)
d2k_project_options(ground_tiles_test)
add_test(NAME ground_tiles_test COMMAND ground_tiles_test)

add_executable(bridge_mesh_test tests/bridge_mesh_test.cpp src/render3d/bridge_mesh.cpp src/render/crossings.cpp)
target_include_directories(bridge_mesh_test PRIVATE src)
d2k_project_options(bridge_mesh_test)
add_test(NAME bridge_mesh_test COMMAND bridge_mesh_test)
foreach(t formats_test game_test)
    d2k_project_options(${t})
    # OpenD2K's own missions (campaigns/: text + compiled mission scripts, no maps; docs/emperor-campaign.md).
    # The tests that need them skip when the folder (or the game data their base maps come from) is missing.
    if(ANDROID)  # D2K_ANDROID_TESTS: pushed next to the data (docs/android.md "Checks on a device ABI")
        target_compile_definitions(${t} PRIVATE D2K_CAMPAIGNS_DIR="${D2K_TEST_DATA_DIR}/../campaigns")
    else()
        target_compile_definitions(${t} PRIVATE D2K_CAMPAIGNS_DIR="${CMAKE_SOURCE_DIR}/campaigns")
    endif()
endforeach()
# MSVC caps a string literal piece at ~16 KB (C2026); the embedded shader sources must stay split.
# Clang / GCC accept longer ones, so this check guards the Windows build from any platform.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME msvc_literal_check
             COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/check_msvc_literals.py"
                     "${CMAKE_SOURCE_DIR}/src" "${CMAKE_SOURCE_DIR}/tests")
    # Networked multiplayer on one machine: a headless host + joiner over UDP 127.0.0.1, the same final
    # hash, and a deliberate desync caught (tools/mp/localhost_test.py; needs the game data).
    if(EXISTS "${D2K_TEST_DATA_DIR}/bin")
        add_test(NAME mp_localhost
                 COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/mp/localhost_test.py" $<TARGET_FILE:d2k>
                         --data "${D2K_TEST_DATA_DIR}" --port 47150 --ticks 1000 --mp-mode all)
        set_tests_properties(mp_localhost PROPERTIES TIMEOUT 600)
        # "Restart mission" (Discord #bug-reports, Cartman_, 0.0.4): the pause menu's restart twice in a 3D game,
        # the picking probed right after each (Session::update, D2K_TEST_RESTART; the 3D picking read the freed World).
        # Force real explosions in view before restarting. A reset on the first frame is too late
        # and a clock comparison misses two worlds with the same tick.
        add_test(NAME restart_check
                 COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --map H1V1.MAP --graphics-preset 3d --frames 90
                         --vfx-demo --at 15 15 --reveal --record-fps 20 --mute
                         --screenshot "${CMAKE_BINARY_DIR}/restart_check.bmp")
        set_tests_properties(restart_check PROPERTIES TIMEOUT 300 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                             ENVIRONMENT "D2K_TEST_RESTART=4,40"
                             FAIL_REGULAR_EXPRESSION "AddressSanitizer|The game stopped|Restart left old effects")
        # SDL's software renderer must not receive the off-screen map fades at the centre of a map.
        add_test(NAME software_map_edge_check
                 COMMAND d2k --user-dir "${CMAKE_BINARY_DIR}/software-map-edge" --data "${D2K_TEST_DATA_DIR}"
                         --map A3V1.MAP --graphics-preset enhanced --soft-map-edge on --at 32 32 --zoom 1.65
                         --window 1100x680 --reveal --record-fps 20 --frames 8 --mute --smoke)
        set_tests_properties(software_map_edge_check PROPERTIES TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                             ENVIRONMENT "SDL_RENDER_DRIVER=software"
                             PASS_REGULAR_EXPRESSION "Renderer: software"
                             FAIL_REGULAR_EXPRESSION "Present failed|AddressSanitizer|The game stopped")
        # A stale/missing preview pack must never start a second game on Android (#73).
        add_test(NAME android_preview_check
                 COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --window 1100x720 --mute
                         --graphics-preset enhanced --menu-page graphics-enhanced
                         --menu-screenshot "${CMAKE_BINARY_DIR}/android_preview_check.bmp")
        set_tests_properties(android_preview_check PROPERTIES TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                             ENVIRONMENT "D2K_TEST_ANDROID_GPU=1;D2K_SHIPPED_PREVIEWS=-;D2K_PREF_DIR=${CMAKE_BINARY_DIR}/android-preview/"
                             FAIL_REGULAR_EXPRESSION "preview game ready|Terrain: Designed|GPU failure")
        if(EXISTS "${CMAKE_SOURCE_DIR}/assets/terrain/materials/sand/albedo.jpg")
            # A real Enhanced map still bakes. Backends without SDL_gpu use the existing tile fallback.
            add_test(NAME android_terrain_check
                     COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tests/terrain_check.py" $<TARGET_FILE:d2k>
                             --data "${D2K_TEST_DATA_DIR}" --map H5V1.MAP --graphics-preset enhanced
                             --window 1100x720 --zoom 2.2 --frames 12 --mute
                             --screenshot "${CMAKE_BINARY_DIR}/android_terrain_check.bmp")
            set_tests_properties(android_terrain_check PROPERTIES TIMEOUT 300 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                                 ENVIRONMENT "D2K_TEST_ANDROID_GPU=1")
            add_test(NAME android_terrain_restart
                     COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tests/terrain_restart.py" $<TARGET_FILE:d2k>
                             --data "${D2K_TEST_DATA_DIR}" --map H5V1.MAP --graphics-preset enhanced
                             --window 1100x720 --at 15 9 --zoom 2.2 --reveal --record-fps 20 --frames 63 --mute)
            set_tests_properties(android_terrain_restart PROPERTIES TIMEOUT 300 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                                 ENVIRONMENT "D2K_TEST_ANDROID_GPU=1" SKIP_RETURN_CODE 77)
            # Inject a lost first submission without persisting any test settings.
            add_test(NAME android_gpu_loss_check
                     COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --map H5V1.MAP --graphics-preset enhanced
                             --window 1100x720 --frames 2 --mute
                             --screenshot "${CMAKE_BINARY_DIR}/android_gpu_loss_check.bmp")
            set_tests_properties(android_gpu_loss_check PROPERTIES TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                                 ENVIRONMENT "D2K_TEST_ANDROID_GPU=1;D2K_GPU_FAIL=lost:1"
                                 PASS_REGULAR_EXPRESSION "next start: Enhanced with upscaled tiles|using the tiles"
                                 FAIL_REGULAR_EXPRESSION "AddressSanitizer|The game stopped")
        endif()
        add_test(NAME classic_selection_check
                 COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --map H5V1.MAP --graphics-preset enhanced --classic-peek
                         --window 1100x720 --frames 200 --reveal --record-fps 20 --mute
                         --screenshot "${CMAKE_BINARY_DIR}/classic_selection_check.bmp")
        set_tests_properties(classic_selection_check PROPERTIES TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                             ENVIRONMENT "D2K_INPUT_CHECK=selection"
                             PASS_REGULAR_EXPRESSION "INPUT_CHECK RESULT: PASS"
                             FAIL_REGULAR_EXPRESSION "AddressSanitizer|The game stopped|INPUT_CHECK RESULT: FAIL")
        # Use the Original viewport offsets and the actual SDL input path for deployment (CTLN7).
        add_test(NAME mcv_click_check
                 COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --map H5V1.MAP --graphics-preset original
                         --window 1100x720 --frames 2000 --reveal --record-fps 20 --mute
                         --screenshot "${CMAKE_BINARY_DIR}/mcv_click_check.bmp")
        set_tests_properties(mcv_click_check PROPERTIES TIMEOUT 300 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                             ENVIRONMENT "D2K_INPUT_CHECK=mcv"
                             PASS_REGULAR_EXPRESSION "INPUT_CHECK RESULT: PASS"
                             FAIL_REGULAR_EXPRESSION "AddressSanitizer|The game stopped|INPUT_CHECK RESULT: FAIL")
        # Two scripted gamepads (platform/pad_script.hpp): both reach the game.
        add_test(NAME pad_scripts_check
                 COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --map A1V1.MAP --graphics-preset original
                         --window 960x540 --frames 40 --record-fps 60 --mute --smoke
                         --gamepad-script tests/split/pad_a.txt --gamepad-script tests/split/pad_b.txt)
        set_tests_properties(pad_scripts_check PROPERTIES TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                             ENVIRONMENT "D2K_PAD_LOG=1"
                             PASS_REGULAR_EXPRESSION "Gamepad: A down"
                             FAIL_REGULAR_EXPRESSION "cannot read|no virtual joystick|AddressSanitizer")
        # Split screen scenarios (platform/split_check.cpp): Original graphics, a hidden window, no picture written.
        # script ON: both sides get scripted orders. Further arguments go to the game.
        function(d2k_split_check name script)
            set(env "D2K_SPLIT_CHECK=${name}")
            if(script)
                list(APPEND env "D2K_MP_SCRIPT=1")
            endif()
            add_test(NAME split_${name}
                     COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --map 4PLAY1.MAP --skirmish --skirmish-ai 1 --seed 4242 --split-screen side
                             --graphics-preset original --window 960x540 --frames 1000 --record-fps 20 --mute --smoke ${ARGN})
            set_tests_properties(split_${name} PROPERTIES TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                                 ENVIRONMENT "${env}" PASS_REGULAR_EXPRESSION "SPLIT RESULT: PASS"
                                 FAIL_REGULAR_EXPRESSION "SPLIT RESULT: FAIL|AddressSanitizer|stopped:")
        endfunction()
        d2k_split_check(play ON)
        d2k_split_check(shared ON --split-role shared)
        d2k_split_check(input OFF --gamepad-script tests/split/pad1_scroll.txt --gamepad-script tests/split/pad2_scroll.txt)
        d2k_split_check(layout OFF)
        d2k_split_check(pause ON --gamepad-script tests/split/pad1_pause.txt --gamepad-script tests/split/pad2_pause.txt)
        d2k_split_check(tactical OFF --tactical-pause)
        d2k_split_check(end OFF --split-role rival --skirmish-ai 0 --gamepad-script tests/split/pad1_end.txt
                        --gamepad-script tests/split/pad2_scroll.txt)
        d2k_split_check(spectator OFF --split-role rival --gamepad-script tests/split/pad1_watch.txt --gamepad-script tests/split/pad2_scroll.txt)
        d2k_split_check(restart ON)
        # The same without --seed: a restart draws another seed, the same one for both halves.
        add_test(NAME split_restart_fresh
                 COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --map 4PLAY1.MAP --skirmish --skirmish-ai 1 --split-screen side
                         --graphics-preset original --window 960x540 --frames 1000 --record-fps 20 --mute --smoke)
        set_tests_properties(split_restart_fresh PROPERTIES TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                             ENVIRONMENT "D2K_SPLIT_CHECK=restart;D2K_MP_SCRIPT=1" PASS_REGULAR_EXPRESSION "SPLIT RESULT: PASS"
                             FAIL_REGULAR_EXPRESSION "SPLIT RESULT: FAIL|AddressSanitizer|stopped:")
        # Co-op missions: the shared base, the mission's ally, player 2's own base, a community campaign's files, the end.
        function(d2k_split_mission name check map mode)
            add_test(NAME split_mission_${name}
                     COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --map ${map} --seed 4242 --split-screen side --split-coop ${mode}
                             --graphics-preset original --window 960x540 --frames 1000 --record-fps 20 --mute --smoke)
            set_tests_properties(split_mission_${name} PROPERTIES TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                                 ENVIRONMENT "D2K_SPLIT_CHECK=${check};D2K_MP_SCRIPT=1" PASS_REGULAR_EXPRESSION "SPLIT RESULT: PASS"
                                 FAIL_REGULAR_EXPRESSION "SPLIT RESULT: FAIL|AddressSanitizer|stopped:")
        endfunction()
        d2k_split_mission(shared play A5V1.MAP shared)
        d2k_split_mission(ally play A4V1.MAP ally)
        d2k_split_mission(own play E6V1.MAP own)
        d2k_split_mission(restart restart A4V1.MAP own)
        d2k_split_mission(won mission-won A4V1.MAP own)
        d2k_split_mission(lost mission-lost E6V1.MAP own)
        d2k_split_check(lost ON --gamepad-script tests/split/pad1_idle.txt --gamepad-script tests/split/pad2_lost.txt)
        d2k_split_check(join OFF --gamepad-script tests/split/pad1_join.txt --gamepad-script tests/split/pad1_idle.txt)
        d2k_split_check(focus OFF --gamepad-script tests/split/pad1_idle.txt --gamepad-script tests/split/pad2_hold.txt)
        d2k_split_check(3d ON --graphics-preset 3d --frames 200)
        set_property(TEST split_3d APPEND PROPERTY ENVIRONMENT "D2K_SPLIT_3D=1")
        # (Without the 3D art pack, artpacks/ next to the sources, there is no 3D to check: "skipped", not "failed".)
        set_property(TEST split_3d PROPERTY SKIP_REGULAR_EXPRESSION "3D needs the OpenD2K 3D art pack")
        # Started minimised (cmake/patches/sdl-vulkan-minimized-start.patch): Windows gives a minimised window a surface of 0 x 0.
        if(WIN32)
            add_test(NAME start_minimized
                     COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --window 960x540 --frames 20 --mute --smoke)
            set_tests_properties(start_minimized PROPERTIES TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                                 ENVIRONMENT "D2K_TEST_MINIMIZED=1;SDL_GPU_DRIVER=vulkan")
        endif()
        # A normal game before and after a split screen game: the same picture (App::splitAfterCheck).
        foreach(look original enhanced)
            add_test(NAME split_after_${look}
                     COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --map 4PLAY1.MAP --skirmish --skirmish-ai 1 --seed 4242
                             --graphics-preset ${look} --window 960x540 --frames 400 --record-fps 20 --mute --smoke)
            set_tests_properties(split_after_${look} PROPERTIES TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                                 ENVIRONMENT "D2K_SPLIT_CHECK=after" PASS_REGULAR_EXPRESSION "SPLIT RESULT: PASS"
                                 FAIL_REGULAR_EXPRESSION "SPLIT RESULT: FAIL|AddressSanitizer|stopped:")
        endforeach()
        add_test(NAME split_after_pad
                 COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --map 4PLAY1.MAP --skirmish --skirmish-ai 1 --seed 4242 --graphics-preset original
                         --window 960x540 --frames 400 --record-fps 20 --mute --smoke --gamepad-script tests/split/pad_held.txt)
        set_tests_properties(split_after_pad PROPERTIES TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                             ENVIRONMENT "D2K_SPLIT_CHECK=after-pad" PASS_REGULAR_EXPRESSION "SPLIT RESULT: PASS"
                             FAIL_REGULAR_EXPRESSION "SPLIT RESULT: FAIL|AddressSanitizer|stopped:")
        # From the lobby into the game with the first gamepad (Up: the Start button, A).
        add_test(NAME split_lobby
                 COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --menu-page split-screen2 --graphics-preset original --window 960x540 --frames 80
                         --record-fps 20 --mute --smoke --gamepad-script tests/split/pad1_lobby.txt --gamepad-script tests/split/pad1_idle.txt)
        set_tests_properties(split_lobby PROPERTIES TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                             PASS_REGULAR_EXPRESSION "Split screen: side, 480x540 and 480x540 of 960x540, player 1: OpenD2K script gamepad, player 2: OpenD2K script gamepad"
                             FAIL_REGULAR_EXPRESSION "AddressSanitizer|stopped:|Failed to start|Unknown menu page")
        add_test(NAME split_mission_lobby
                 COMMAND d2k --data "${D2K_TEST_DATA_DIR}" --menu-page split-mission-E6V1.MAP --graphics-preset original --window 960x540
                         --frames 80 --record-fps 20 --mute --smoke --gamepad-script tests/split/pad1_lobby.txt --gamepad-script tests/split/pad1_idle.txt)
        set_tests_properties(split_mission_lobby PROPERTIES TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                             PASS_REGULAR_EXPRESSION "Split screen: side, 480x540 and 480x540 of 960x540, player 1: OpenD2K script gamepad, player 2: OpenD2K script gamepad"
                             FAIL_REGULAR_EXPRESSION "AddressSanitizer|stopped:|Failed to start|Unknown menu page")
        # The co-op table (assets/coop/missions.ini): deterministic and still what the analysis gives.
        add_test(NAME coop_table
                 COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/mission/coop_table_check.py" $<TARGET_FILE:d2k>
                         --data "${D2K_TEST_DATA_DIR}" --table "${CMAKE_SOURCE_DIR}/assets/coop/missions.ini")
        set_tests_properties(coop_table PROPERTIES TIMEOUT 600 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
        # Internet play on one machine (docs/online-play.md): opend2k-server on 127.0.0.1, a private room with a
        # password played 2000 ticks through the relay (punching blocked), a public room joined by invite link
        # going peer to peer, the refusals, the regions and the mesh (3 players, one relay-only, the host leaves mid-game)
        # (tools/mp/online_test.py; ~2 min).
        if(TARGET opend2k-server)
            add_test(NAME mp_online
                     COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/mp/online_test.py" $<TARGET_FILE:d2k>
                             --server-exe $<TARGET_FILE:opend2k-server> --data "${D2K_TEST_DATA_DIR}" --port 47210 --ticks 2000)
            set_tests_properties(mp_online PROPERTIES TIMEOUT 600)
        endif()
    endif()
    # The mission compiler (tools/mission/mis_tool.py: text spec <-> .MIS).
    if(EXISTS "${CMAKE_SOURCE_DIR}/tools/mission/mis_tool.py")
        # formats_test round-trips original .MIS files through it and reads the result with our loader.
        file(TO_CMAKE_PATH "${Python3_EXECUTABLE}" D2K_PYTHON_FWD)
        target_compile_definitions(formats_test PRIVATE D2K_PYTHON="${D2K_PYTHON_FWD}"
                                   D2K_MISSION_TOOL="${CMAKE_SOURCE_DIR}/tools/mission/mis_tool.py")
        # Every committed campaigns/*/<stem>.MIS is what its <stem>.mis.txt compiles to.
        if(EXISTS "${CMAKE_SOURCE_DIR}/campaigns/emperor")
            add_test(NAME mission_files_check
                     COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/mission/mis_tool.py" check
                             "${CMAKE_SOURCE_DIR}/campaigns/emperor")
        endif()
    endif()
endif()

# terrain_scan (dev tool, needs the original game data): the 3D faithful terrain's slopes and pits on
# the cells ground units use, every campaign + skirmish map (docs/3d-mode.md "Passable ground").
add_executable(terrain_scan tests/terrain_scan.cpp)
target_link_libraries(terrain_scan PRIVATE d2k_frontend)
d2k_project_options(terrain_scan)

# wildlife_sheet (dev tool, no game data): contact sheets of the Wildlife animals - their meshes and animation
# drawn with the Enhanced 2D sprite rasteriser (docs/enhanced-graphics.md "Wildlife"). Plain C++ (no SDL).
add_executable(wildlife_sheet tests/wildlife_sheet.cpp src/render/wildlife_models.cpp src/render/wildlife_anim.cpp
               src/render/wildlife_raster.cpp)
target_include_directories(wildlife_sheet PRIVATE src)
target_compile_features(wildlife_sheet PRIVATE cxx_std_20)
d2k_project_options(wildlife_sheet)

# render::MapOverview (docs/large-maps.md): in d2k_frontend's list above (Android / iOS / tvOS return before here).
add_executable(map_overview_test tests/map_overview_test.cpp src/render/map_overview.cpp)
target_link_libraries(map_overview_test PRIVATE d2k_core SDL3::SDL3)
d2k_project_options(map_overview_test)
add_test(NAME map_overview_test COMMAND map_overview_test)

add_executable(radar_view_test tests/radar_view_test.cpp)
target_include_directories(radar_view_test PRIVATE src)
d2k_project_options(radar_view_test)
add_test(NAME radar_view_test COMMAND radar_view_test)

add_executable(large_radar_test tests/large_radar_test.cpp src/render/map_overview.cpp src/render/large_radar.cpp)
target_link_libraries(large_radar_test PRIVATE d2k_core SDL3::SDL3)
d2k_project_options(large_radar_test)
add_test(NAME large_radar_test COMMAND large_radar_test)

# Large maps (docs/large-maps.md): groups of tests/large_maps_test.cpp, run by game_test.
target_sources(game_test PRIVATE tests/large_maps_test.cpp)
# Map generator (docs/map-generator.md): tests/mapgen_test.cpp, run by game_test.
target_sources(game_test PRIVATE tests/mapgen_test.cpp tests/mod_layer_test.cpp src/platform/mod_audio.cpp)

# Large maps: phones, tablets and TVs play maps up to 1024 x 1024 (game/map_policy.hpp kBuildMapCap).
if(D2K_IOS OR D2K_TVOS OR ANDROID)
    target_compile_definitions(d2k_core PUBLIC D2K_MAP_CAP=1024)
endif()
