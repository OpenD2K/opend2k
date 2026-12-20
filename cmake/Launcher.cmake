# The OpenD2K Launcher (docs/launcher.md): a small separate program for Windows, macOS and Linux that updates the
# game (only the changed files when the release has per-file lists) and starts it. Not on iOS / iPadOS / tvOS (no
# sideloading outside TestFlight / the App Store) or Android (the APK goes through the system installer).
# It shares the game's downloader (platform/http_client*), checksums / zip / file lists (d2k_core), the incremental
# update code (platform/pack_update*) and the UI font + translations (render/ttf_font, render/ui_text) - not the
# game itself, so it stays small.
#   macOS:   "OpenD2K Launcher.app" (SDL3 bundled like the game's app) + the command-line opend2k-launcher
#   Windows: OpenD2K-Launcher.exe (GUI subsystem, next to SDL3.dll) + the command-line opend2k-launcher-cli.exe
#   Linux:   opend2k-launcher (RPATH $ORIGIN)
if(D2K_IOS OR ANDROID)
    return()
endif()

set(D2K_LAUNCHER_SOURCES
    src/launcher/launcher_main.cpp
    src/launcher/launcher_core.cpp
    src/launcher/launcher_update.cpp
    src/platform/http_client.cpp
    src/platform/pack_update.cpp
    src/platform/pack_update_http.cpp
    src/render/ttf_font.cpp
    src/render/ui_text.cpp
    ${D2K_EMBEDDED_FONTS})
set(D2K_LAUNCHER_HTTP_DEFS "")
set(D2K_LAUNCHER_HTTP_SOURCES "")
set(D2K_LAUNCHER_HTTP_LIBS "")
if(APPLE)
    list(APPEND D2K_LAUNCHER_HTTP_SOURCES src/platform/http_client_apple.mm src/platform/http_client_curl.cpp)
    list(APPEND D2K_LAUNCHER_HTTP_DEFS D2K_HTTP_HAVE_NATIVE=1 D2K_HTTP_HAVE_CURL=1)
    list(APPEND D2K_LAUNCHER_HTTP_LIBS "-framework Foundation")
elseif(WIN32)
    list(APPEND D2K_LAUNCHER_HTTP_SOURCES src/platform/http_client_win.cpp)
    list(APPEND D2K_LAUNCHER_HTTP_DEFS D2K_HTTP_HAVE_NATIVE=1)
    list(APPEND D2K_LAUNCHER_HTTP_LIBS winhttp)
else()
    list(APPEND D2K_LAUNCHER_HTTP_SOURCES src/platform/http_client_curl.cpp)
    list(APPEND D2K_LAUNCHER_HTTP_DEFS D2K_HTTP_HAVE_CURL=1)
    list(APPEND D2K_LAUNCHER_HTTP_LIBS ${CMAKE_DL_LIBS})
endif()

function(d2k_launcher_setup t)
    target_link_libraries(${t} PRIVATE d2k_core SDL3::SDL3 ${D2K_LAUNCHER_HTTP_LIBS})
    target_compile_definitions(${t} PRIVATE ${D2K_LAUNCHER_HTTP_DEFS} "D2K_VERSION=\"${PROJECT_VERSION}\"")
    d2k_project_options(${t})
    d2k_warnings(${t})
endfunction()

# The command-line / development binary (every desktop platform).
add_executable(opend2k-launcher ${D2K_LAUNCHER_SOURCES} ${D2K_LAUNCHER_HTTP_SOURCES})
d2k_launcher_setup(opend2k-launcher)

if(WIN32)
    # The one players start: no console window. Same manifest + icon as the game.
    set(_lmanifest "${CMAKE_SOURCE_DIR}/cmake/windows/opend2k.manifest")
    if(MINGW)
        set(_lmanifest "${CMAKE_BINARY_DIR}/generated/opend2k_manifest.rc")
    endif()
    target_sources(opend2k-launcher PRIVATE "${_lmanifest}" "${CMAKE_SOURCE_DIR}/cmake/windows/opend2k.rc")
    # Windows file names ignore case: "opend2k-launcher.exe" and the GUI's "OpenD2K-Launcher.exe" would be one
    # file (MSVC: LNK1104 when both link into the build folder). The console one gets its own name.
    set_target_properties(opend2k-launcher PROPERTIES OUTPUT_NAME "opend2k-launcher-cli")
    add_executable(opend2k_launcher_gui WIN32 ${D2K_LAUNCHER_SOURCES} ${D2K_LAUNCHER_HTTP_SOURCES} "${_lmanifest}"
                   "${CMAKE_SOURCE_DIR}/cmake/windows/opend2k.rc")
    d2k_launcher_setup(opend2k_launcher_gui)
    set_target_properties(opend2k_launcher_gui PROPERTIES OUTPUT_NAME "OpenD2K-Launcher")
    if(MINGW)
        target_link_options(opend2k-launcher PRIVATE -static)
        target_link_options(opend2k_launcher_gui PRIVATE -static)
    endif()
    if(TARGET d2k_sdl3_dll)
        add_dependencies(opend2k-launcher d2k_sdl3_dll)
        add_dependencies(opend2k_launcher_gui d2k_sdl3_dll)
    endif()
    install(TARGETS opend2k_launcher_gui RUNTIME DESTINATION launcher COMPONENT launcher EXCLUDE_FROM_ALL)
elseif(APPLE)
    set_source_files_properties(src/platform/http_client_apple.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    # "OpenD2K Launcher.app": SDL3 in Contents/Frameworks, ad-hoc signed (cmake/BundleSDL.cmake).
    option(D2K_LAUNCHER_BUNDLE "macOS: also build OpenD2K Launcher.app" ON)
    if(D2K_LAUNCHER_BUNDLE)
        add_executable(opend2k_launcher_app MACOSX_BUNDLE ${D2K_LAUNCHER_SOURCES} ${D2K_LAUNCHER_HTTP_SOURCES} ${D2K_MACOS_ICON})
        d2k_launcher_setup(opend2k_launcher_app)
        set_target_properties(opend2k_launcher_app PROPERTIES
            OUTPUT_NAME "OpenD2K Launcher"
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/cmake/Info.plist.in"
            MACOSX_BUNDLE_BUNDLE_NAME "OpenD2K Launcher"
            MACOSX_BUNDLE_GUI_IDENTIFIER "com.opend2k.launcher"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
            MACOSX_BUNDLE_BUNDLE_VERSION "1"
            MACOSX_BUNDLE_ICON_FILE "OpenD2K.icns"
            BUILD_WITH_INSTALL_RPATH ON
            INSTALL_RPATH "@executable_path/../Frameworks")
        add_custom_command(TARGET opend2k_launcher_app POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/lang/ko-KR"
                "$<TARGET_BUNDLE_CONTENT_DIR:opend2k_launcher_app>/Resources/assets/lang/ko-KR"
            COMMAND ${CMAKE_COMMAND}
                -DAPP=$<TARGET_BUNDLE_DIR:opend2k_launcher_app>
                -DEXE=$<TARGET_FILE:opend2k_launcher_app>
                -DSDL=$<TARGET_FILE:SDL3::SDL3>
                -DSONAME=$<TARGET_SONAME_FILE_NAME:SDL3::SDL3>
                -P ${CMAKE_SOURCE_DIR}/cmake/BundleSDL.cmake
            COMMENT "Bundling SDL3 into OpenD2K Launcher.app")
    endif()
else()
    set_target_properties(opend2k-launcher PROPERTIES INSTALL_RPATH "$ORIGIN")
    install(TARGETS opend2k-launcher RUNTIME DESTINATION launcher COMPONENT launcher EXCLUDE_FROM_ALL)
endif()

if(NOT APPLE)
    install(DIRECTORY "${CMAKE_SOURCE_DIR}/assets/lang/ko-KR" DESTINATION launcher/assets/lang
            COMPONENT launcher EXCLUDE_FROM_ALL)
endif()
