#pragma once
// Windows-robust file system helpers for installs (issue #2: art pack install on a portable layout):
//  - longPathSafe(): the "\\?\" extended-length form for paths near MAX_PATH (260) - a deep pack folder under a
//    long portable root otherwise fails to create files (std::ofstream / CreateDirectory refuse > 259 chars);
//  - retryFs(): re-runs a rename / delete that fails because an antivirus scanner, the search indexer or a
//    backup tool holds a freshly written file open (ERROR_ACCESS_DENIED / SHARING_VIOLATION), a few times with a
//    growing pause. Pure (the caller passes the operation and the sleeper), tested by game_test.
#include <cstddef>
#include <string>
#include <system_error>

namespace d2k::formats {

// `windows` = the target OS (a parameter so the logic is testable everywhere). Absolute drive / UNC paths of at
// least `threshold` chars become "\\?\C:\..." / "\\?\UNC\server\share\..." with backslashes; others (relative,
// already extended, short) are returned unchanged.
inline std::string longPathSafe(const std::string& p, bool windows, std::size_t threshold = 240) {
    if (!windows || p.size() < threshold) return p;
    if (p.compare(0, 4, "\\\\?\\") == 0 || p.compare(0, 4, "\\\\.\\") == 0) return p;
    std::string s = p;
    for (char& c : s)
        if (c == '/') c = '\\';
    if (s.size() > 2 && s[0] == '\\' && s[1] == '\\') return "\\\\?\\UNC\\" + s.substr(2);
    const bool drive = s.size() > 2 && ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z')) && s[1] == ':' && s[2] == '\\';
    return drive ? "\\\\?\\" + s : p;
}

#ifdef _WIN32
inline constexpr bool kIsWindows = true;
#else
inline constexpr bool kIsWindows = false;
#endif

// Runs op() (returns a std::error_code) up to `attempts` times; sleep(n) is called before attempt n+1 (n = 1..).
// Returns the last error (empty = success). Only worth it on Windows: pass attempts = 1 elsewhere.
template <class Op, class Sleep>
std::error_code retryFs(Op op, Sleep sleep, int attempts) {
    std::error_code ec;
    for (int n = 1; n <= attempts; ++n) {
        ec = op();
        if (!ec) return ec;
        if (n < attempts) sleep(n);
    }
    return ec;
}

}  // namespace d2k::formats
