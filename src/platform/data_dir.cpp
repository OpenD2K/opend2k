#include "platform/data_dir.hpp"
#include "formats/mod_layer.hpp"

#include "formats/io.hpp"
#include "platform/platform_info.hpp"
#include "platform/user_data.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>

namespace d2k::platform {

namespace fs = std::filesystem;

bool isDataDir(const std::string& dir) {
    if (dir.empty()) return false;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return false;
    if (formats::findFileNoCase(dir, "DATA.R16").empty()) return false;
    const std::string bin = formats::findFileNoCase(dir, "bin");
    return !bin.empty() && !formats::findFileNoCase(bin, "Templates.bin").empty();
}

std::string normalizeDataDir(const std::string& dir) {
    if (dir.empty()) return {};
    if (isDataDir(dir)) return dir;
    // Each path step matched ignoring case: "Data" (the original Westwood installer's Westwood/Dune2000/Data),
    // "DATA" from a CD copy - on a case-sensitive file system (Linux) "data" would miss them.
    for (const char* sub : {"data", "Dune 2000/data", "game/Dune 2000/data", "Dune2000/data", "Westwood/Dune2000/data"}) {
        std::string p = dir;
        for (const auto& part : fs::path(sub)) {
            p = formats::findFileNoCase(p, part.string());
            if (p.empty()) break;
        }
        if (isDataDir(p)) return p;
    }
    return {};
}

std::string gameDataRoot(const std::string& overrideRoot) {
    if (!overrideRoot.empty()) return overrideRoot;
    const std::string pref = prefPath();
    return pref.empty() ? std::string() : (fs::path(pref) / "GameData").string();
}

std::string appMoviesDir(const std::string& overrideRoot) {
    if (!overrideRoot.empty()) return (fs::path(overrideRoot).parent_path() / "Movies").string();
    const std::string pref = prefPath();
    return pref.empty() ? std::string() : (fs::path(pref) / "Movies").string();
}

std::string portableMoviesDir() { return portablePath("Movies"); }

#if defined(__ANDROID__)
namespace {
// Android: the campaigns ship as APK assets (android/app/build.gradle copyD2kAssets), which cannot be listed or opened
// as a folder, so they are unpacked once per build into <pref>/campaigns-builtin/ from the asset campaigns/index.txt
// (path TAB SHA-256 per file). The stamp holds the index and version so even same-size edits re-unpack the files.
std::string unpackAndroidCampaigns() {
    // The command-line d2k of D2K_ANDROID_TESTS (adb shell) has no Java VM: SDL's asset reads would crash.
    if (std::getenv("D2K_ANDROID_CLI")) return {};
    std::size_t len = 0;
    char* idx = static_cast<char*>(SDL_LoadFile("campaigns/index.txt", &len));
    if (!idx) {
        SDL_Log("Built-in campaigns: no campaigns/index.txt in the APK (%s)", SDL_GetError());
        return {};
    }
    const std::string index(idx, len);
    SDL_free(idx);
    const fs::path dst = fs::path(prefPath()) / "campaigns-builtin";
    const std::string stamp = std::string("D2K ") + D2K_VERSION + "\n" + index;
    std::error_code ec;
    if (std::size_t n = 0; void* old = SDL_LoadFile((dst / ".stamp").string().c_str(), &n)) {
        const bool same = std::string(static_cast<char*>(old), n) == stamp;
        SDL_free(old);
        if (same) return dst.string();
    }
    fs::remove_all(dst, ec);
    int files = 0;
    std::size_t pos = 0;
    while (pos < index.size()) {
        std::size_t end = index.find('\n', pos);
        if (end == std::string::npos) end = index.size();
        const std::string line = index.substr(pos, end - pos);
        pos = end + 1;
        const std::string rel = line.substr(0, line.find('\t'));
        if (rel.empty() || rel.find("..") != std::string::npos) continue;
        std::size_t n = 0;
        void* data = SDL_LoadFile(("campaigns/" + rel).c_str(), &n);
        if (!data) {
            SDL_Log("Built-in campaigns: cannot read asset campaigns/%s (%s)", rel.c_str(), SDL_GetError());
            return {};
        }
        const fs::path out = dst / rel;
        fs::create_directories(out.parent_path(), ec);
        const bool ok = SDL_SaveFile(out.string().c_str(), data, n);
        SDL_free(data);
        if (!ok) {
            SDL_Log("Built-in campaigns: cannot write %s (%s)", out.string().c_str(), SDL_GetError());
            return {};
        }
        ++files;
    }
    SDL_SaveFile((dst / ".stamp").string().c_str(), stamp.data(), stamp.size());
    SDL_Log("Built-in campaigns: unpacked %d files into %s", files, dst.string().c_str());
    return dst.string();
}
}  // namespace
#endif

std::string builtinCampaignsDir() {
    std::error_code ec;
    if (const char* env = std::getenv("D2K_CAMPAIGNS_DIR"); env && *env)  // tests: "-" = none
        return std::string(env) == "-" || !fs::is_directory(env, ec) ? std::string() : std::string(env);
#if defined(__ANDROID__)
    static const std::string unpacked = unpackAndroidCampaigns();
    if (!unpacked.empty()) return unpacked;
#endif
    if (const char* base = SDL_GetBasePath()) {
        fs::path p = fs::path(base).lexically_normal();
        if (p.filename().empty()) p = p.parent_path();
        for (int up = 0; up < 6 && !p.empty(); ++up) {
            if (fs::is_directory(p / "campaigns", ec)) return (p / "campaigns").string();
            if (p == p.parent_path()) break;
            p = p.parent_path();
        }
    }
    if (const fs::path c = fs::current_path(ec) / "campaigns"; !ec && fs::is_directory(c, ec)) return c.string();
    return {};
}

std::vector<std::string> builtinMissionDirs() {
    static const std::vector<std::string> dirs = [] {
        std::vector<std::string> out;
        const std::string root = builtinCampaignsDir();
        std::error_code ec;
        if (!root.empty())
            formats::forEachDirEntry(root, [&](const fs::directory_entry& e) {
                if (e.is_directory(ec) && e.path().filename().string().rfind('.', 0) != 0) out.push_back(e.path().string());
            });
        std::sort(out.begin(), out.end());
        if (root.empty()) SDL_Log("Built-in campaigns: no 'campaigns' folder next to the program");
        else SDL_Log("Built-in campaigns: %s (%zu)", root.c_str(), out.size());
        return out;
    }();
    auto all = formats::userMods()->campaigns();
    all.insert(all.end(), dirs.begin(), dirs.end());
    return all;
}

std::string documentsDir() {
    if constexpr (!kTouchPlatform) return {};
#if defined(__ANDROID__)
    // Android: the app's external files folder (Android/data/com.opend2k.app/files): reachable over USB / a file
    // manager without a storage permission; the player copies the "Dune 2000" folder (or the installer) there.
    const char* d = SDL_GetAndroidExternalStoragePath();
#else
    const char* d = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
#endif
    return d ? std::string(d) : std::string();
}

DocumentsScan scanDocuments() {
    DocumentsScan out;
    const std::string docs = documentsDir();
    if (docs.empty()) return out;
    auto lowerExt = [](const fs::path& p) {
        std::string e = p.extension().string();
        std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        return e;
    };
    std::error_code ec;
    std::vector<std::string> bins;
    auto visit = [&](const fs::path& dir, int depth, auto& self) -> void {
        std::size_t vqas = 0;
        formats::forEachDirEntry(dir, [&](const fs::directory_entry& e) {
            const fs::path p = e.path();
            if (p.filename().string().rfind('.', 0) == 0) return;  // hidden / .Trash
            if (e.is_directory(ec)) {
                if (const std::string d = normalizeDataDir(p.string()); !d.empty()) out.dataDirs.push_back(d);
                else if (const std::string setup = formats::findFileNoCase(p.string(), "SETUP");
                         !setup.empty() && !formats::findFileNoCase(setup, "SETUP.Z").empty())
                    out.cdImages.push_back(p.string());  // the original CD's files copied into a folder
                else if (depth < 2) self(p, depth + 1, self);
                return;
            }
            const std::string ext = lowerExt(p);
            if (ext == ".vqa") {
                if (e.file_size(ec) > 0) ++vqas;  // (0-byte placeholders do not count)
                return;
            }
            if (depth > 1) return;  // deeper: only movies
            if (ext == ".exe") out.installers.push_back(p.string());
            else if (ext == ".iso") out.cdImages.push_back(p.string());
            else if (ext == ".cue") out.ps1Images.push_back(p.string());
            else if (ext == ".bin") bins.push_back(p.string());
        });
        if (vqas) {
            out.movieDirs.push_back(dir.string());
            out.movieFiles += vqas;
        }
    };
    visit(fs::path(docs), 0, visit);
    if (out.ps1Images.empty()) out.ps1Images = bins;  // a lone .bin works without its .cue
    for (auto* v : {&out.dataDirs, &out.installers, &out.ps1Images, &out.movieDirs, &out.cdImages}) std::sort(v->begin(), v->end());
    return out;
}

bool isCutsceneInstallerName(const std::string& path) {
    std::string n = fs::path(path).filename().string();
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return n.find("cutscene") != std::string::npos || n.find("movie") != std::string::npos;
}

std::vector<std::string> documentsMovieDirs() {
    if constexpr (!kTouchPlatform) return {};
    static std::vector<std::string> dirs;
    static Uint64 at = 0;
    const Uint64 now = SDL_GetTicks();
    if (at == 0 || now - at > 3000) {
        dirs = scanDocuments().movieDirs;
        at = now;
    }
    return dirs;
}

std::vector<std::string> usualInstallDirs() {
    std::vector<std::string> out;
    auto env = [](const char* name) {
        const char* v = std::getenv(name);
        return v && *v ? fs::path(v) : fs::path();
    };
    auto add = [&](const fs::path& base, const char* sub) {
        if (!base.empty()) out.push_back((base / sub).string());
    };
#if defined(_WIN32)
    // std::getenv gives UTF-8 here: the executables' manifest sets the UTF-8 code page.
    add(env("ProgramFiles(x86)"), "Dune 2000");
    add(env("ProgramFiles"), "Dune 2000");
    const char* sd = std::getenv("SystemDrive");  // "C:" (a bare "C:" would be drive-relative)
    const fs::path drive = std::string(sd && *sd ? sd : "C:") + "/";
    add(drive / "Games", "Dune 2000");
    add(drive / "Westwood", "Dune2000");
    add(drive, "Dune 2000");
#elif defined(__linux__)
    const fs::path home = env("HOME");
    add(home / "Games", "Dune 2000");
    const fs::path wine = env("WINEPREFIX").empty() ? home / ".wine" : env("WINEPREFIX");
    if (!home.empty() || !env("WINEPREFIX").empty()) {
        add(wine / "drive_c" / "Program Files (x86)", "Dune 2000");
        add(wine / "drive_c" / "Program Files", "Dune 2000");
        add(wine / "drive_c" / "Games", "Dune 2000");
        add(wine / "drive_c" / "Westwood", "Dune2000");  // the original 1998 installer's default
    }
#endif
    (void)env;  // (unused on macOS / iPadOS)
    (void)add;
    return out;
}

std::string discoverDataDir(const std::string& cliDir, const std::string& savedDir, std::vector<std::string>* tried) {
    auto attempt = [&](const std::string& d) -> std::string {
        if (d.empty()) return {};
        if (tried) tried->push_back(d);
        return normalizeDataDir(d);
    };
    if (!cliDir.empty()) return attempt(cliDir);  // an explicit --data is not second-guessed
    // A portable build's own data (platform/user_data.hpp) wins over a saved folder.
    if (const std::string p = portablePath("Dune 2000/data"); !p.empty())
        if (auto d = attempt(p); !d.empty()) return d;
    if (auto d = attempt(savedDir); !d.empty()) return d;
    // Apple TV personal build (docs/tvos.md, CMake D2K_TVOS_BUNDLE_DATA): the owner's own game folder copied into the
    // app bundle at build time as <bundle>/GameData/Dune 2000 (read-only; tvOS has no Files app to copy it in).
    if constexpr (kTVOS) {
        if (const char* base = SDL_GetBasePath())
            if (auto d = attempt((fs::path(base) / "GameData").string()); !d.empty()) return d;
    }
    // Next to the executable. Inside "Dune 2000.app/Contents/MacOS" (SDL_GetBasePath returns
    // Contents/Resources/ for bundles) walk up to the folder that holds the .app.
    if (const char* base = SDL_GetBasePath()) {
        fs::path p = fs::path(base).lexically_normal();
        if (p.filename().empty()) p = p.parent_path();
        for (int up = 0; up < 5 && !p.empty(); ++up) {
            if (p.extension() != ".app" && p.filename() != "Contents" && p.filename() != "Resources" &&
                p.filename() != "MacOS")
                if (auto d = attempt(p.string()); !d.empty()) return d;
            if (p == p.parent_path()) break;
            p = p.parent_path();
        }
    }
    std::error_code ec;
    const fs::path cwd = fs::current_path(ec);
    if (!ec) {
        if (auto d = attempt((cwd / "game" / "Dune 2000" / "data").string()); !d.empty()) return d;
    }
    // Windows / Linux: an existing installation in a usual place (Gruntmods Edition installs a
    // "Dune 2000" folder with data/ inside; Linux players often have it under Wine).
    for (const std::string& d : usualInstallDirs())
        if (auto found = attempt(d); !found.empty()) return found;
    // iPad: a game folder copied into the app's Documents (Files app / Finder).
    for (const std::string& d : scanDocuments().dataDirs)
        if (auto found = attempt(d); !found.empty()) return found;
    // Copies built from the installer (".d2k-extracted" marks a finished one); newest first.
    const fs::path root = gameDataRoot();
    fs::path best;
    fs::file_time_type bestTime{};
    formats::forEachDirEntry(root, [&](const fs::directory_entry& e) {
        const fs::path marker = e.path() / ".d2k-extracted";
        if (!e.is_directory(ec) || !fs::exists(marker, ec)) return;
        const auto t = fs::last_write_time(marker, ec);
        if (best.empty() || t > bestTime) { best = e.path(); bestTime = t; }
    });
    if (!best.empty()) return attempt((best / "Dune 2000").string());
    return {};
}

}  // namespace d2k::platform
