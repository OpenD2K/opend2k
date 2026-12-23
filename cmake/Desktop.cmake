# Windows / Linux desktop packaging (included from CMakeLists.txt when not APPLE).
#   Windows: d2k.exe (console: logs, --simtest, --screenshot) and OpenD2K.exe (GUI subsystem, no
#            console window - the one players start), both with cmake/windows/opend2k.manifest
#            (UTF-8 code page, long paths); SDL3.dll copied next to them after each build.
#   Linux:   d2k (RPATH $ORIGIN, so a bundled libSDL3.so.0 next to it is found).
#   Both:    `cmake --install build --prefix <dir>` makes a portable folder:
#            <dir>/d2k[.exe] (+ OpenD2K.exe), SDL3 runtime, assets/models, assets/terrain, assets/previews, licenses/,
#            README.md, CHANGELOG.md, LICENSE.txt (tools/release/package_*.sh zip / tar it).
#   Flatpak: -DD2K_FLATPAK=ON (Linux, packaging/flatpak, docs/flathub.md) installs into the Flatpak prefix /app instead:
#            the same folder under lib/opend2k/ (the program finds its assets next to itself, SDL_GetBasePath), a
#            bin/opend2k script that starts it, and the desktop entry, AppStream metainfo and icons under share/ with the app id
#            com.opend2k.OpenD2K. SDL3 is its own Flatpak module there (not copied next to the program).
# No original game data is ever installed or copied.

option(D2K_FLATPAK "Linux: install for a Flatpak (/app; packaging/flatpak, docs/flathub.md)" OFF)
if(D2K_FLATPAK)
    set(D2K_INSTALL_DIR "lib/opend2k")
else()
    set(D2K_INSTALL_DIR ".")
endif()

set(D2K_EXTRA_APP_TARGETS "")
if(WIN32)
    set(_manifest "${CMAKE_SOURCE_DIR}/cmake/windows/opend2k.manifest")
    if(MINGW)
        # MinGW: CMake does not merge .manifest sources; embed it as an RT_MANIFEST resource.
        file(WRITE "${CMAKE_BINARY_DIR}/generated/opend2k_manifest.rc"
             "1 24 \"${_manifest}\"\n")
        set(_manifest "${CMAKE_BINARY_DIR}/generated/opend2k_manifest.rc")
    endif()
    # The icon (cmake/windows/opend2k.ico, tools/make_icons.py) as a resource in both executables.
    set(_icon_rc "${CMAKE_SOURCE_DIR}/cmake/windows/opend2k.rc")
    target_sources(d2k PRIVATE "${_manifest}" "${_icon_rc}")
    add_executable(d2k_gui WIN32 src/platform/main.cpp "${_manifest}" "${_icon_rc}")
    target_link_libraries(d2k_gui PRIVATE d2k_frontend)
    set_target_properties(d2k_gui PROPERTIES OUTPUT_NAME "OpenD2K")
    list(APPEND D2K_EXTRA_APP_TARGETS d2k_gui)
    if(MINGW)
        # MinGW (cross-compile checks; MSVC is the supported Windows compiler): static runtimes,
        # so libstdc++-6.dll / libgcc_s*.dll / libwinpthread-1.dll need not be shipped (SDL3 is
        # linked through its import library by full path, unaffected).
        foreach(t d2k d2k_gui)
            target_link_options(${t} PRIVATE -static)
        endforeach()
    endif()
    if(TARGET SDL3::SDL3-shared)
        # One copy step both executables depend on: two POST_BUILD copies of the same file into the
        # same folder ran in parallel and failed now and then ("Error copying file", MinGW + Ninja).
        add_custom_target(d2k_sdl3_dll
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:SDL3::SDL3-shared>" "$<TARGET_FILE_DIR:d2k>"
            VERBATIM)
        add_dependencies(d2k_sdl3_dll SDL3::SDL3-shared)
        foreach(t d2k d2k_gui)
            add_dependencies(${t} d2k_sdl3_dll)
        endforeach()
    endif()
else()
    set_target_properties(d2k PROPERTIES INSTALL_RPATH "$ORIGIN")
endif()

install(TARGETS d2k ${D2K_EXTRA_APP_TARGETS} RUNTIME DESTINATION ${D2K_INSTALL_DIR})
if(D2K_FLATPAK)
    # SDL3 is installed into /app/lib by its own manifest module.
elseif(TARGET SDL3-shared)  # built by cmake/FetchSDL.cmake
    install(TARGETS SDL3-shared RUNTIME DESTINATION ${D2K_INSTALL_DIR} LIBRARY DESTINATION ${D2K_INSTALL_DIR} NAMELINK_SKIP)
elseif(TARGET SDL3::SDL3-shared)  # installed SDL3 (vcpkg, SDL's VC package, distro package)
    install(IMPORTED_RUNTIME_ARTIFACTS SDL3::SDL3-shared RUNTIME DESTINATION ${D2K_INSTALL_DIR} LIBRARY DESTINATION ${D2K_INSTALL_DIR})
endif()
install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/models" DESTINATION ${D2K_INSTALL_DIR}/assets)
if(NOT WIN32)  # Linux: the icon for a .desktop entry / file managers (tools/make_icons.py)
    install(FILES "${CMAKE_SOURCE_DIR}/assets/icon/png/opend2k-256.png" DESTINATION ${D2K_INSTALL_DIR} RENAME opend2k.png)
endif()
# Designed 3D terrain: rock meshes + CC0 textures (tools/fetch_terrain_assets.py; licences in it).
install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/terrain" DESTINATION ${D2K_INSTALL_DIR}/assets)
# The pre-rendered Graphics / welcome page previews (platform/preset_previews.hpp; assets/LICENSES.md) and the looping
# clips of the option descriptions (platform/option_clips.hpp). Some show the original 1998 art (watermarked; owner-
# approved for the GitHub releases). D2K_SHIP_ORIGINAL_ART_PREVIEWS=OFF (default for the Flatpak, owner 2026-12-06)
# leaves those out: the game renders the missing previews itself from the player's own data, a missing clip leaves
# the description text only.
if(D2K_FLATPAK)
    set(_d2k_orig_prev_default OFF)
else()
    set(_d2k_orig_prev_default ON)
endif()
option(D2K_SHIP_ORIGINAL_ART_PREVIEWS "Ship the previews / option clips that show the original 1998 art" ${_d2k_orig_prev_default})
if(D2K_SHIP_ORIGINAL_ART_PREVIEWS)
    install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/previews" DESTINATION ${D2K_INSTALL_DIR}/assets)
    install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/option-clips" DESTINATION ${D2K_INSTALL_DIR}/assets
            PATTERN "original-art.txt" EXCLUDE)
else()
    # Previews: drop the pictures index.json marks "watermark": true, and write an index without them.
    file(READ "${CMAKE_SOURCE_DIR}/assets/previews/index.json" _idx)
    string(JSON _n LENGTH "${_idx}" pictures)
    set(_excl "")
    math(EXPR _last "${_n} - 1")
    foreach(_i RANGE ${_last} 0 -1)  # (backwards: removing keeps the lower indices valid)
        string(JSON _wm GET "${_idx}" pictures ${_i} watermark)
        if(_wm)
            string(JSON _f GET "${_idx}" pictures ${_i} file)
            list(APPEND _excl PATTERN "${_f}" EXCLUDE)
            string(JSON _idx REMOVE "${_idx}" pictures ${_i})
        endif()
    endforeach()
    file(WRITE "${CMAKE_BINARY_DIR}/previews-no-original/index.json" "${_idx}")
    install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/previews" DESTINATION ${D2K_INSTALL_DIR}/assets
            PATTERN "index.json" EXCLUDE ${_excl})
    install(FILES "${CMAKE_BINARY_DIR}/previews-no-original/index.json" DESTINATION ${D2K_INSTALL_DIR}/assets/previews)
    # Option clips: the keys listed in original-art.txt.
    file(STRINGS "${CMAKE_SOURCE_DIR}/assets/option-clips/original-art.txt" _clips REGEX "^[^#]")
    set(_cexcl PATTERN "original-art.txt" EXCLUDE)
    foreach(_k IN LISTS _clips)
        string(STRIP "${_k}" _k)
        list(APPEND _cexcl PATTERN "${_k}.jpg" EXCLUDE PATTERN "${_k}.txt" EXCLUDE)
    endforeach()
    install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/option-clips" DESTINATION ${D2K_INSTALL_DIR}/assets ${_cexcl})
endif()
# OpenD2K's own Russian and Ukrainian text (platform/language.hpp findOwnText; docs/languages.md "Русский", "Ukrainian").
install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/lang/ru" DESTINATION ${D2K_INSTALL_DIR}/assets/lang)
install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/lang/uk" DESTINATION ${D2K_INSTALL_DIR}/assets/lang)
# OpenD2K's own Dutch text (the same; docs/languages.md "Nederlands").
install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/lang/nl" DESTINATION ${D2K_INSTALL_DIR}/assets/lang)
# The Simplified Chinese text + Noto Sans SC (platform/bundled_asset.hpp; docs/languages.md).
install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/lang/zh-CN" DESTINATION ${D2K_INSTALL_DIR}/assets/lang)
install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/lang/ko-KR" DESTINATION ${D2K_INSTALL_DIR}/assets/lang)
# OpenD2K's own missions (our mission scripts, text and maps; platform/data_dir.hpp builtinCampaignsDir):
# next to the program. Only what the game reads - the text specs stay in the repository. *.AUD: the Emperor voice
# (campaigns/emperor/voice[/ru|de|fr|es|uk], our own generated speech; docs/emperor-campaign.md G7).
if(EXISTS "${CMAKE_SOURCE_DIR}/campaigns")
    install(DIRECTORY "${CMAKE_SOURCE_DIR}/campaigns" DESTINATION ${D2K_INSTALL_DIR} FILES_MATCHING PATTERN "*.ini" PATTERN "*.MIS"
            PATTERN "*.MAP" PATTERN "*.AUD")
    # Guard (0.0.5: the pattern list above lacked *.MAP, so the Windows / Linux packages shipped the Emperor
    # campaign without its maps; #65): every file under campaigns/ except the *.txt text specs must be installed.
    install(CODE "
        file(GLOB_RECURSE _src RELATIVE \"${CMAKE_SOURCE_DIR}\" \"${CMAKE_SOURCE_DIR}/campaigns/*\")
        set(_missing \"\")
        foreach(_f IN LISTS _src)
            if(NOT _f MATCHES \"\\\\.txt$\" AND NOT EXISTS \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${D2K_INSTALL_DIR}/\${_f}\")
                list(APPEND _missing \"\${_f}\")
            endif()
        endforeach()
        if(_missing)
            message(FATAL_ERROR \"campaign files not installed (add their pattern to cmake/Desktop.cmake): \${_missing}\")
        endif()
    ")
endif()
install(FILES "${CMAKE_SOURCE_DIR}/third_party/fonts/play/OFL.txt" DESTINATION ${D2K_INSTALL_DIR}/licenses RENAME Play-Font-OFL.txt)
install(FILES "${CMAKE_SOURCE_DIR}/third_party/cgltf/LICENSE" DESTINATION ${D2K_INSTALL_DIR}/licenses RENAME cgltf-LICENSE.txt)
install(FILES "${CMAKE_SOURCE_DIR}/third_party/qrcodegen/LICENSE" DESTINATION ${D2K_INSTALL_DIR}/licenses RENAME qrcodegen-LICENSE.txt)
# Third-party notices for everything compiled in (stb and the LZMA SDK are public domain; listed anyway).
install(FILES "${CMAKE_SOURCE_DIR}/third_party/lzma/README.md" DESTINATION ${D2K_INSTALL_DIR}/licenses RENAME LZMA-SDK-README.md)
install(FILES "${CMAKE_SOURCE_DIR}/third_party/LICENSES.md" DESTINATION ${D2K_INSTALL_DIR}/licenses RENAME THIRD-PARTY.md OPTIONAL)
install(FILES "${CMAKE_SOURCE_DIR}/assets/LICENSES.md" DESTINATION ${D2K_INSTALL_DIR}/assets OPTIONAL)
foreach(_doc README.md CHANGELOG.md)
    if(EXISTS "${CMAKE_SOURCE_DIR}/${_doc}")
        install(FILES "${CMAKE_SOURCE_DIR}/${_doc}" DESTINATION ${D2K_INSTALL_DIR})
    endif()
endforeach()
# OpenD2K's own licence (GPL-3.0-or-later) next to the program.
install(FILES "${CMAKE_SOURCE_DIR}/LICENSE" DESTINATION ${D2K_INSTALL_DIR} RENAME LICENSE.txt)
install(FILES "${CMAKE_SOURCE_DIR}/LICENSE-EXCEPTION.md" DESTINATION ${D2K_INSTALL_DIR} OPTIONAL)
if(TARGET SDL3-shared AND EXISTS "${sdl3_SOURCE_DIR}/LICENSE.txt")
    install(FILES "${sdl3_SOURCE_DIR}/LICENSE.txt" DESTINATION ${D2K_INSTALL_DIR}/licenses RENAME SDL3-LICENSE.txt)
endif()

if(D2K_FLATPAK)
    set(_appid "com.opend2k.OpenD2K")
    set(_fp "${CMAKE_SOURCE_DIR}/packaging/flatpak")
    install(FILES "${_fp}/${_appid}.desktop" DESTINATION share/applications)
    install(FILES "${_fp}/${_appid}.metainfo.xml" DESTINATION share/metainfo)
    install(FILES "${CMAKE_SOURCE_DIR}/assets/icon/opend2k.svg" DESTINATION share/icons/hicolor/scalable/apps
            RENAME "${_appid}.svg")
    foreach(_px 16 24 32 48 64 128 256 512)
        install(FILES "${CMAKE_SOURCE_DIR}/assets/icon/png/opend2k-${_px}.png"
                DESTINATION "share/icons/hicolor/${_px}x${_px}/apps" RENAME "${_appid}.png")
    endforeach()
    # bin/opend2k: starts ${CMAKE_INSTALL_PREFIX}/lib/opend2k/d2k, which finds its assets next to itself
    # (SDL_GetBasePath). A script, not a symlink: flatpak-builder did not accept a symlinked command.
    file(WRITE "${CMAKE_BINARY_DIR}/generated/opend2k"
         "#!/bin/sh\nexec \"${CMAKE_INSTALL_PREFIX}/${D2K_INSTALL_DIR}/d2k\" \"$@\"\n")
    install(PROGRAMS "${CMAKE_BINARY_DIR}/generated/opend2k" DESTINATION bin)
endif()
