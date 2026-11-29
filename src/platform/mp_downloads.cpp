// Community content received in a multiplayer lobby (platform/mp_downloads.hpp).

#include "platform/mp_downloads.hpp"

#include "platform/user_data.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>

namespace d2k::platform {

namespace {
std::string& rootOverride() {
    static std::string s;
    return s;
}
std::string hex(std::uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(v));
    return b;
}
}  // namespace

void setMpDownloadsRoot(const std::string& dir) { rootOverride() = dir; }

std::string mpDownloadsRoot() {
    if (!rootOverride().empty()) return rootOverride();
    if (const char* e = std::getenv("D2K_MP_DOWNLOADS"); e && *e) return e;
    const std::string p = prefPath();
    return p.empty() ? std::string() : (std::filesystem::path(p) / "mp-downloads").string();
}

std::string mpDownloadPath(std::uint64_t fingerprint) {
    const std::string root = mpDownloadsRoot();
    return root.empty() || fingerprint == 0 ? std::string() : (std::filesystem::path(root) / hex(fingerprint)).string();
}

std::string mpDownloadStage(std::uint64_t fingerprint) {
    const std::string p = mpDownloadPath(fingerprint);
    return p.empty() ? p : p + ".part";
}

std::string mpDownloadDir(std::uint64_t fingerprint) {
    const std::string p = mpDownloadPath(fingerprint);
    std::error_code ec;
    return !p.empty() && std::filesystem::is_directory(p, ec) ? p : std::string();
}

}  // namespace d2k::platform
