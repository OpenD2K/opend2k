#include "launcher/launcher_place.hpp"

#include "formats/utf8_bom.hpp"
#include "launcher/launcher_core.hpp"
#include "platform/safe_fs.hpp"
#include "platform/user_dir_choice.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <system_error>
#include <utility>
#include <vector>

namespace d2k::launcher {

namespace fs = std::filesystem;
namespace safefs = platform::safefs;

namespace {

constexpr const char* kApp = "OpenD2K.app";

fs::path clean(const std::string& folder) {
    fs::path p = safefs::u8(folder).lexically_normal();
    if (!p.has_filename() && p.has_parent_path() && p != p.root_path()) p = p.parent_path();
    return p;
}

bool emptyOrMissing(const fs::path& p) {
    std::error_code ec;
    if (!safefs::exists(p)) return true;
    for (const auto& e : fs::directory_iterator(p, ec)) {
        const std::string n = safefs::toUtf8(e.path().filename());
        if (n != ".DS_Store" && n != "desktop.ini") return false;
    }
    return !ec;
}

bool launcherFolder(const fs::path& p) { return safefs::isFile(p / "state.ini") && safefs::isDir(p / "versions"); }

// A portable build that brings its own content (platform/user_data.hpp portableDir): a portable/ folder with files.
bool hasPortableContent(const fs::path& p) { return safefs::isDir(p) && !emptyOrMissing(p); }

bool sameContent(const fs::path& a, const fs::path& b) {
    std::uintmax_t sa = 0, sb = 0;
    if (!safefs::fileSize(a, sa) || !safefs::fileSize(b, sb) || sa != sb) return false;
    std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
    std::vector<char> ba(1 << 16), bb(1 << 16);
    while (fa && fb) {
        fa.read(ba.data(), std::streamsize(ba.size()));
        fb.read(bb.data(), std::streamsize(bb.size()));
        if (fa.gcount() != fb.gcount() || std::memcmp(ba.data(), bb.data(), std::size_t(fa.gcount())) != 0) return false;
        if (fa.gcount() == 0) break;
    }
    return fa.eof() && fb.eof();
}

// Every file (links included) under `dir`, relative to it.
bool filesUnder(const fs::path& dir, std::vector<fs::path>& out) {
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
        if (!it->is_directory(ec) || it->is_symlink(ec)) out.push_back(it->path().lexically_relative(dir));
    return !ec;
}

}  // namespace

bool holdsGame(const std::string& dir, const std::string& os) {
    return !dir.empty() && safefs::isFile(safefs::u8(dir) / gameCommand("", os).checkPath);
}

Place placeOf(const std::string& folder, const std::string& os) {
    Place p;
    const fs::path dir = clean(folder);
    p.root = safefs::toUtf8(dir);
    const bool game = holdsGame(p.root, os);
    // A build inside a launcher folder: <root>/versions/<v> (or versions itself).
    for (const fs::path& up : {dir.parent_path(), dir.parent_path().parent_path()}) {
        const fs::path versions = up == dir.parent_path() ? dir : dir.parent_path();
        if (versions.filename() == "versions" && launcherFolder(up)) {
            p.root = safefs::toUtf8(up);
            return p;
        }
    }
    const bool marker = platform::portableMarkerPresent(dir);
    if (game || marker) {
        p.inPlace = true;
        const fs::path content = os == "macos" ? dir / kApp / "Contents" / "Resources" / "portable" : dir / "portable";
        if (marker) p.prefDir = safefs::toUtf8(dir / "UserData");
        else if (hasPortableContent(content)) p.prefDir = safefs::toUtf8(dir / "OpenD2K Data");
        return p;
    }
    if (launcherFolder(dir) || emptyOrMissing(dir)) return p;
    const fs::path sub = dir / "OpenD2K";
    if (dir.filename() == "OpenD2K" || (!launcherFolder(sub) && !emptyOrMissing(sub) && !holdsGame(safefs::toUtf8(sub), os) &&
                                         !platform::portableMarkerPresent(sub))) {
        p.root = safefs::toUtf8(dir / "OpenD2K Launcher");  // (that name is taken by something else)
        return p;
    }
    return placeOf(safefs::toUtf8(sub), os);
}

std::string readChosenFolder(const std::string& dir) {
    std::ifstream in(safefs::u8(dir) / "launcher.ini", std::ios::binary);
    formats::skipUtf8Bom(in);
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
        if (line.rfind("folder=", 0) != 0 || line.size() == 7) continue;
        const fs::path p = safefs::u8(line.substr(7));
        return safefs::toUtf8(p.is_absolute() ? p : clean(safefs::toUtf8(safefs::u8(dir) / p)));
    }
    return {};
}

bool writeChosenFolder(const std::string& dir, const std::string& folder, std::string& error) {
    std::string value = folder;
    if (!folder.empty()) {
        const fs::path rel = clean(folder).lexically_relative(clean(dir));
        if (!rel.empty() && *rel.begin() != "..") value = safefs::toUtf8(rel);
    }
    const std::string text = "; OpenD2K Launcher: the folder chosen for the game (docs/launcher.md)\nfolder=" + value + "\n";
    if (!safefs::ensureDir(safefs::u8(dir), &error)) return false;
    return safefs::writeRaw(safefs::u8(dir) / "launcher.ini", {text.begin(), text.end()}, error);
}

std::string buildVersion(const std::string& dir, const std::string& os) {
    if (!holdsGame(dir, os)) return {};
    std::ifstream in(safefs::u8(dir) / "CHANGELOG.md", std::ios::binary);
    std::string line;
    for (int i = 0; i < 200 && std::getline(in, line); ++i) {
        if (line.rfind("## ", 0) != 0) continue;
        const std::string v = versionInName(line.substr(3));
        if (isSafeVersion(v)) return v;
        break;
    }
    std::ifstream list(safefs::u8(dir) / "installed-files.txt", std::ios::binary);
    for (int i = 0; i < 12 && std::getline(list, line); ++i)
        if (line.rfind("version=", 0) == 0 && isSafeVersion(line.substr(8))) return line.substr(8);
    return "?";
}

bool installOver(const std::string& newDirStr, const std::string& folderStr, const std::string& previousStr, std::string& error,
                 const std::function<bool(std::uint64_t, std::uint64_t)>& progress) {
    const fs::path newDir = safefs::u8(newDirStr), folder = safefs::u8(folderStr), previous = safefs::u8(previousStr);
    std::error_code ec;
    fs::remove_all(previous, ec);  // (a program still running keeps its own file on Windows: that one stays)
    std::vector<fs::path> files;
    if (!filesUnder(newDir, files) || files.empty()) {
        error = "the new build cannot be read";
        return false;
    }
    std::stable_partition(files.begin(), files.end(), [](const fs::path& f) { return f != "CHANGELOG.md"; });

    struct Move {
        fs::path from, to;
    };
    std::vector<Move> done;
    auto move = [&](const fs::path& from, const fs::path& to) {
        if (!safefs::ensureDir(to.parent_path(), &error)) return false;
        std::error_code e;
        if (fs::exists(fs::symlink_status(to, e))) {  // never over something that is there
            error = safefs::toUtf8(to) + " is in the way";
            return false;
        }
        fs::rename(from, to, e);
        if (e) {
            error = "cannot replace " + safefs::toUtf8(from.lexically_relative(folder)) + " (is the game still running?): " + e.message();
            return false;
        }
        done.push_back({from, to});
        return true;
    };
    auto undo = [&] {
        for (auto it = done.rbegin(); it != done.rend(); ++it) {
            std::error_code e;
            fs::rename(it->to, it->from, e);
        }
        return false;
    };
    // A leftover that could not be deleted above must not stop the update.
    auto keepAt = [&](const fs::path& rel) {
        fs::path to = previous / rel;
        std::error_code e;
        for (int i = 2; fs::exists(fs::symlink_status(to, e)); ++i) to = previous / (safefs::toUtf8(rel) + "." + std::to_string(i));
        return to;
    };
    std::uint64_t n = 0;
    for (const fs::path& f : files) {
        if (progress && !progress(n++, files.size())) {
            error = "cancelled";
            return undo();
        }
        const fs::path dst = folder / f;
        if (safefs::isDir(dst)) {
            error = safefs::toUtf8(dst) + " is a folder";
            return undo();
        }
        const bool had = fs::exists(fs::symlink_status(dst, ec));
        if (had && !fs::is_symlink(fs::symlink_status(dst, ec)) && sameContent(newDir / f, dst)) continue;
        if (had && !move(dst, keepAt(f))) return undo();
        if (!move(newDir / f, dst)) return undo();
    }
    // macOS seals the app as a whole: a file of the old app inside the new one breaks its signature.
    if (safefs::isDir(newDir / kApp)) {
        std::vector<fs::path> old;
        filesUnder(folder / kApp, old);
        for (const fs::path& f : old) {
            const fs::path rel = fs::path(kApp) / f;
            if (std::find(files.begin(), files.end(), rel) == files.end() && !move(folder / rel, keepAt(rel))) return undo();
        }
    }
    return true;
}

}  // namespace d2k::launcher
