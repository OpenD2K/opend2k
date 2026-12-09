#pragma once

#include "platform/safe_fs.hpp"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <filesystem>
#include <string>

namespace d2k::platform {

// Paths are relative to the installed program, app Resources, source tree, or Android APK.
inline std::string findBundledAsset(const std::filesystem::path& relative) {
    namespace fs = std::filesystem;
    if (const char* base = SDL_GetBasePath()) {
        fs::path dir = safefs::u8(base).lexically_normal();
        if (dir.filename().empty()) dir = dir.parent_path();
        for (int up = 0; up < 6 && !dir.empty(); ++up) {
            const fs::path file = dir / relative;
            if (safefs::isFile(file)) return safefs::toUtf8(file);
            if (dir == dir.parent_path()) break;
            dir = dir.parent_path();
        }
    }
    if (safefs::isFile(relative)) return safefs::toUtf8(relative);
#ifdef SDL_PLATFORM_ANDROID
    // An APK asset (android/app/build.gradle copyD2kAssets): SDL_LoadFile reads it by this relative path. Not in the
    // adb command-line build (no Java VM for SDL's asset reads; data_dir.cpp).
    if (!std::getenv("D2K_ANDROID_CLI")) {
        const std::string asset = relative.generic_string();
        if (SDL_IOStream* stream = SDL_IOFromFile(asset.c_str(), "rb")) {
            SDL_CloseIO(stream);
            return asset;
        }
    }
#endif
    return {};
}

}  // namespace d2k::platform
