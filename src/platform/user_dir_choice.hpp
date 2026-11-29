#pragma once
// The SDL-free, testable parts of choosing the user data folder (platform/user_data.hpp has the full story):
// the --user-dir / portable-marker priority, the marker detection and the non-ASCII path test.
#include "platform/safe_fs.hpp"

#include <filesystem>
#include <string>
#include <system_error>

namespace d2k::platform {

namespace user_data_detail {
inline bool writableDir(const std::filesystem::path& d) {
    if (!safefs::ensureDir(d)) return false;
    const std::filesystem::path probe = d / ".write-test";
    std::string why;
    const bool ok = safefs::writeRaw(probe, {'o', 'k'}, why) && safefs::isFile(probe);
    std::error_code ec;
    std::filesystem::remove(probe, ec);
    return ok;
}
}  // namespace user_data_detail

// ---- where the user data lives (pure parts first: tested by game_test) ----

// True when a path with non-ASCII bytes cannot be used by narrow path calls: on Windows without the UTF-8 code page.
inline bool needsAsciiPath(const std::string& p, bool utf8CodePage) {
    if (utf8CodePage) return false;
    for (const unsigned char c : p)
        if (c >= 0x80) return true;
    return false;
}

enum class UserDirSource { System, Env, CommandLine, PortableMarker };

// The "portable" marker beside the executable: a FILE named portable / portable.txt / portable.txt.txt (Explorer
// hides ".txt": "portable.txt" made in Notepad can really be "portable.txt.txt"), or an EMPTY folder portable.
inline bool portableMarkerPresent(const std::filesystem::path& exeDir, std::string* which = nullptr) {
    namespace fs = std::filesystem;
    if (exeDir.empty()) return false;
    for (const char* n : {"portable.txt", "portable.txt.txt", "portable"}) {
        const fs::path m = exeDir / n;
        std::error_code ec;
        const bool file = safefs::isFile(m);
        const bool emptyDir = safefs::isDir(m) && fs::directory_iterator(m, ec) == fs::directory_iterator() && !ec;
        if (file || emptyDir) {
            if (which) *which = n;
            return true;
        }
    }
    return false;
}

struct UserDirChoice {
    std::filesystem::path dir;  // empty for System
    UserDirSource source = UserDirSource::System;
};
// Priority: env (tests) > --user-dir > the portable marker (<exeDir>/UserData) > System (empty dir). Pure: touches
// the disk only to look for the marker.
inline UserDirChoice chooseUserDir(const std::string& env, const std::string& cli, const std::filesystem::path& exeDir) {
    if (!env.empty()) return {safefs::u8(env), UserDirSource::Env};
    if (!cli.empty()) return {safefs::u8(cli), UserDirSource::CommandLine};
    if (portableMarkerPresent(exeDir)) return {exeDir / "UserData", UserDirSource::PortableMarker};
    return {};
}

}  // namespace d2k::platform
