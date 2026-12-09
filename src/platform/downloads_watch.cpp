#include "platform/downloads_watch.hpp"

#include "platform/platform_info.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <system_error>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <knownfolders.h>
#include <shlobj.h>
#endif

namespace d2k::platform {

namespace fs = std::filesystem;

namespace {

std::string envOr(const char* name) {
    const char* v = std::getenv(name);  // Windows: UTF-8 (the executables' manifest sets the UTF-8 code page)
    return v && *v ? std::string(v) : std::string();
}

#if defined(__linux__) && !defined(__ANDROID__)
// XDG_DOWNLOAD_DIR="$HOME/Downloads" in $XDG_CONFIG_HOME/user-dirs.dirs (xdg-user-dirs; quoted, $HOME expanded).
std::string xdgDownloadDir(const std::string& home) {
    if (std::string env = envOr("XDG_DOWNLOAD_DIR"); !env.empty()) return env;
    std::string config = envOr("XDG_CONFIG_HOME");
    if (config.empty() && !home.empty()) config = home + "/.config";
    if (config.empty()) return {};
    std::ifstream in(config + "/user-dirs.dirs");
    std::string line;
    while (std::getline(in, line)) {
        const std::size_t a = line.find_first_not_of(" \t");
        if (a == std::string::npos || line.compare(a, 17, "XDG_DOWNLOAD_DIR=") != 0) continue;
        std::string v = line.substr(a + 17);
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ' || v.back() == '\t')) v.pop_back();
        if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
        if (v.rfind("$HOME", 0) == 0) v = home + v.substr(5);
        if (!v.empty() && v.front() == '/') return v;
    }
    return {};
}
#endif

}  // namespace

std::string downloadsDir() {
    if (std::string o = envOr("D2K_DOWNLOADS_DIR"); !o.empty()) return o == "-" ? std::string() : o;
    if constexpr (kDevicePlatform) return {};
#if defined(_WIN32)
    PWSTR wide = nullptr;
    std::string out;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &wide)) && wide) {
        const int n = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
        if (n > 1) {
            out.resize(std::size_t(n));
            WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), n, nullptr, nullptr);
            out.resize(std::size_t(n - 1));
        }
    }
    CoTaskMemFree(wide);
    if (out.empty()) {
        const std::string profile = envOr("USERPROFILE");
        if (!profile.empty()) out = (fs::path(profile) / "Downloads").string();
    }
    return out;
#else
    const std::string home = envOr("HOME");
#if defined(__linux__) && !defined(__ANDROID__)
    if (std::string x = xdgDownloadDir(home); !x.empty()) return x;
#endif
    return home.empty() ? std::string() : (fs::path(home) / "Downloads").string();
#endif
}

bool isGruntmodsEditionInstallerName(const std::string& fileName) {
    std::string n = fileName;
    for (char& c : n) c = c == '_' ? ' ' : char(std::tolower(static_cast<unsigned char>(c)));
    static const std::string kPrefix = "dune 2000 gruntmods edition", kExt = ".exe";
    return n.size() >= kPrefix.size() + kExt.size() && n.compare(0, kPrefix.size(), kPrefix) == 0 &&
           n.compare(n.size() - kExt.size(), kExt.size(), kExt) == 0;
}

const std::string& GruntmodsDownloadWatch::poll(std::uint64_t nowMs) {
    if (started_ && nowMs - lastMs_ < kIntervalMs) return found_;
    started_ = true;
    lastMs_ = nowMs;
    dir_ = downloadsDir();
    found_.clear();
    if (dir_.empty()) return found_;
    std::error_code ec;
    std::map<std::string, std::uintmax_t> sizes;
    fs::file_time_type newest{};
    const auto now = fs::file_time_type::clock::now();
    for (fs::directory_iterator it(dir_, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
         it.increment(ec)) {
        const fs::path& p = it->path();
        if (!isGruntmodsEditionInstallerName(p.filename().string())) continue;
        std::error_code e2;
        if (!it->is_regular_file(e2)) continue;  // (Safari's "<name>.download" is a folder and does not match anyway)
        // A browser still writing it: Firefox keeps an empty <name> next to <name>.part, Chrome / Edge write
        // <name>.crdownload, Safari <name>.download.
        bool partial = false;
        for (const char* ext : {".part", ".crdownload", ".download"})
            partial = partial || fs::exists(fs::path(p.string() + ext), e2);
        if (partial) continue;
        const std::uintmax_t size = it->file_size(e2);
        if (e2) continue;
        const fs::file_time_type t = it->last_write_time(e2);
        if (e2) continue;
        sizes[p.string()] = size;
        if (now - t < std::chrono::seconds(2)) continue;  // written to just now
        if (auto prev = sizes_.find(p.string()); prev != sizes_.end() && prev->second != size) continue;  // growing
        if (found_.empty() || t > newest) {
            found_ = p.string();
            newest = t;
        }
    }
    sizes_ = std::move(sizes);
    return found_;
}

}  // namespace d2k::platform
