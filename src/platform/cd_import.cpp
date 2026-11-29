#include "platform/cd_import.hpp"
#include "platform/safe_fs.hpp"

#include "formats/io.hpp"
#include "formats/is3.hpp"
#include "formats/iso9660.hpp"
#include "platform/data_dir.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <vector>

namespace d2k::platform {

namespace fs = std::filesystem;
namespace is3 = formats::is3;
namespace iso = formats::iso9660;

namespace {

constexpr const char* kMarker = ".d2k-extracted";

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool startsWithNoCase(const std::string& s, const std::string& prefix) {
    return s.size() >= prefix.size() && lower(s.substr(0, prefix.size())) == lower(prefix);
}

// A path below a folder, every step safe ("a/b/c": no "..", ".", empty, ':' or '\').
bool safeRelative(const std::string& rel) {
    if (rel.empty() || rel.front() == '/') return false;
    std::size_t start = 0;
    while (start <= rel.size()) {
        const std::size_t end = std::min(rel.find('/', start), rel.size());
        const std::string c = rel.substr(start, end - start);
        if (c.empty() || c == "." || c == ".." || c.find_first_of(":\\") != std::string::npos || c.find('\0') != std::string::npos)
            return false;
        start = end + 1;
    }
    return true;
}

// The CD's files: a disc image or a folder (a mounted CD, a copy of one).
class Disc {
public:
    struct Item {
        std::string path;  // '/'-separated from the CD root
        std::uint64_t size = 0;
    };
    virtual ~Disc() = default;
    virtual std::unique_ptr<formats::ByteSource> open(const std::string& path) = 0;
    std::vector<Item> files;
    std::string label, description;
    // A file by path ignoring case; null when missing.
    const Item* find(const std::string& path) const {
        const std::string want = lower(path);
        for (const Item& i : files)
            if (lower(i.path) == want) return &i;
        return nullptr;
    }
};

class ImageDisc final : public Disc {
public:
    explicit ImageDisc(const std::string& path) {
        if (!img_.open(path)) throw std::runtime_error(img_.error());
        label = img_.volumeId();
        description = std::string("ISO 9660 image") + (img_.joliet() ? " (Joliet)" : "") + ", volume " + label;
        for (const iso::Entry& e : img_.entries())
            if (!e.directory) files.push_back({e.path, e.size});
    }
    std::unique_ptr<formats::ByteSource> open(const std::string& path) override {
        const iso::Entry* e = img_.find(path);
        return e ? img_.openFile(*e) : nullptr;
    }

private:
    iso::Image img_;
};

class FolderDisc final : public Disc {
public:
    explicit FolderDisc(const fs::path& root) : root_(root) {
        std::error_code ec;
        fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
        if (ec) throw std::runtime_error("cannot read " + root.string() + ": " + ec.message());
        for (; it != end; it.increment(ec)) {
            if (ec) break;
            if (it.depth() > 8) {
                it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file(ec)) continue;
            const std::string rel = fs::relative(it->path(), root, ec).generic_string();
            if (ec || !safeRelative(rel)) continue;
            files.push_back({rel, it->file_size(ec)});
        }
        label = root.filename().string();
        if (label.empty()) label = root.parent_path().filename().string();
        description = "CD folder " + root.string();
    }
    std::unique_ptr<formats::ByteSource> open(const std::string& path) override {
        auto f = std::make_unique<formats::FileSource>((root_ / fs::path(path)).string());
        if (!f->isOpen()) return nullptr;
        return f;
    }

private:
    fs::path root_;
};

bool isImageExt(const fs::path& p) {
    const std::string e = lower(p.extension().string());
    return e == ".iso" || e == ".cue" || e == ".bin" || e == ".img";
}

// The CD root for a folder or a file chosen on the CD (or empty): the folder holding SETUP/SETUP.Z.
fs::path cdRootOf(const fs::path& chosen) {
    std::error_code ec;
    auto hasSetupZ = [&](const fs::path& dir) {
        const std::string setup = formats::findFileNoCase(dir.string(), "SETUP");
        return !setup.empty() && fs::is_directory(setup, ec) && !formats::findFileNoCase(setup, "SETUP.Z").empty();
    };
    fs::path dir = fs::is_directory(chosen, ec) ? chosen : chosen.parent_path();
    if (dir.filename().empty()) dir = dir.parent_path();  // "/Volumes/DUNE2000/"
    for (int up = 0; up < 2 && !dir.empty(); ++up) {
        if (hasSetupZ(dir)) return dir;
        if (dir == dir.parent_path()) break;
        dir = dir.parent_path();
    }
    return {};
}

std::unique_ptr<Disc> openDisc(const std::string& source) {
    const fs::path p(source);
    std::error_code ec;
    if (!fs::is_directory(p, ec) && isImageExt(p)) return std::make_unique<ImageDisc>(source);
    const fs::path root = cdRootOf(p);
    if (root.empty()) throw std::runtime_error("no SETUP/SETUP.Z found: not the Dune 2000 CD");
    return std::make_unique<FolderDisc>(root);
}

// Folder name for a copy: "Dune 2000 CD (<volume label>)" without odd characters.
std::string copyName(const std::string& label) {
    std::string clean;
    for (char c : label) {
        const unsigned char u = static_cast<unsigned char>(c);
        clean += (std::isalnum(u) || c == ' ' || c == '-' || c == '_') ? c : '_';
    }
    while (!clean.empty() && clean.back() == ' ') clean.pop_back();
    return clean.empty() ? std::string("Dune 2000 CD") : "Dune 2000 CD (" + clean + ")";
}

bool readsAs(const fs::path& file, const std::string& prefix) {
    std::ifstream in(file, std::ios::binary);
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return content.compare(0, prefix.size(), prefix) == 0;
}

// One planned output file.
struct Job {
    std::string dest;            // relative to the copy's root ("Dune 2000/data/bin/VARS.BIN")
    const is3::File* packed = nullptr;  // from SETUP.Z, else a plain disc file
    std::string discPath;
    std::uint64_t input = 0;     // bytes read (compressed size / file size): the progress weight
    std::uint64_t output = 0;    // bytes written
};

}  // namespace

bool isCdSource(const std::string& path) {
    if (path.empty()) return false;
    const fs::path p(path);
    std::error_code ec;
    if (!fs::is_directory(p, ec) && isImageExt(p)) return true;
    return !cdRootOf(p).empty();
}

ImportResult importCd(const std::string& source, const std::string& rootOverride, const formats::nsis::ProgressFn& progress) {
    ImportResult r;
    const auto t0 = std::chrono::steady_clock::now();
    auto finish = [&]() -> ImportResult {
        r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        return r;
    };
    std::unique_ptr<Disc> disc;
    std::unique_ptr<formats::ByteSource> setupZ;
    is3::Archive arc;
    try {
        disc = openDisc(source);
        const Disc::Item* z = disc->find("SETUP/SETUP.Z");
        if (!z) throw std::runtime_error("no SETUP/SETUP.Z: not the Dune 2000 CD");
        setupZ = disc->open(z->path);
        if (!setupZ) throw std::runtime_error("cannot read SETUP/SETUP.Z");
        arc = is3::open(*setupZ);
    } catch (const std::exception& e) {
        r.error = std::string("Not a usable Dune 2000 CD: ") + e.what();
        return finish();
    }
    SDL_Log("CD %s: %s, SETUP.Z %zu files in %zu folders", source.c_str(), disc->description.c_str(), arc.files.size(),
            arc.dirs.size());

    // The game's folder in SETUP.Z: the parent of the directory holding DATA.R16 ("DUNE" for "DUNE/Data").
    std::string gameDir, dataDir;
    for (const is3::File& f : arc.files)
        if (lower(fs::path(f.path).filename().string()) == "data.r16") {
            dataDir = arc.dirs[f.dir];
            const std::size_t slash = dataDir.rfind('/');
            gameDir = slash == std::string::npos ? std::string() : dataDir.substr(0, slash);
            break;
        }
    if (dataDir.empty()) {
        r.error = "This CD contains no Dune 2000 data (no DATA.R16 in SETUP.Z)";
        return finish();
    }

    // The plan: SETUP.Z's game folder -> "Dune 2000/" (its data folder -> "data"), then the disc's
    // MISSIONS -> data/Missions, MUSIC -> data/Music, MOVIES -> movies.
    std::vector<Job> jobs;
    const std::string gamePrefix = gameDir.empty() ? std::string() : gameDir + "/";
    for (const is3::File& f : arc.files) {
        if (!gamePrefix.empty() && !startsWithNoCase(f.path, gamePrefix)) continue;  // API: the Westwood online API
        std::string rel = f.path.substr(gamePrefix.size());
        const std::string dataName = dataDir.substr(gamePrefix.size());
        if (startsWithNoCase(rel, dataName + "/")) rel = "data" + rel.substr(dataName.size());
        if (!safeRelative(rel)) {
            r.error = "unsafe path in SETUP.Z: " + f.path;
            return finish();
        }
        Job j;
        j.dest = "Dune 2000/" + rel;
        j.packed = &f;
        j.input = f.compressedSize;
        j.output = f.size;
        jobs.push_back(std::move(j));
    }
    const std::pair<const char*, const char*> kDiscFolders[] = {
        {"MISSIONS/", "Dune 2000/data/Missions/"}, {"MUSIC/", "Dune 2000/data/Music/"}, {"MOVIES/", "Dune 2000/movies/"}};
    std::size_t counts[3] = {0, 0, 0};
    for (const Disc::Item& i : disc->files)
        for (int k = 0; k < 3; ++k)
            if (const auto& [from, to] = kDiscFolders[k]; startsWithNoCase(i.path, from)) {
                const std::string rel = i.path.substr(std::string(from).size());
                if (!safeRelative(rel)) continue;
                Job j;
                j.dest = to + rel;
                j.discPath = i.path;
                j.input = j.output = i.size;
                jobs.push_back(std::move(j));
                ++counts[k];
            }
    const std::size_t missionFiles = counts[0], musicFiles = counts[1], movieFiles = counts[2];
    if (missionFiles == 0) SDL_Log("CD import: no MISSIONS folder on the disc (the campaign will be missing)");
    SDL_Log("CD import: %zu files from SETUP.Z, %zu missions, %zu music, %zu movie files", jobs.size() - missionFiles - musicFiles - movieFiles,
            missionFiles, musicFiles, movieFiles);

    const std::string rootStr = gameDataRoot(rootOverride);
    if (rootStr.empty()) {
        r.error = "No folder for application data (SDL_GetPrefPath failed)";
        return finish();
    }
    const fs::path root(rootStr);
    const std::string name = copyName(disc->label);
    const fs::path dest = root / name, partial = root / (name + ".partial");
    std::ostringstream sigs;
    sigs << "cd=" << disc->label << "\nsetup.z=" << arc.size << "\nfiles=" << jobs.size() << "\n";
    const std::string sig = sigs.str();
    std::error_code ec;
    if (fs::exists(dest / kMarker, ec) && readsAs(dest / kMarker, sig)) {
        r.dataDir = normalizeDataDir((dest / "Dune 2000").string());
        if (!r.dataDir.empty()) {
            r.ok = r.reused = true;
            return finish();
        }
    }

    std::uint64_t inputTotal = 0, outputTotal = 0;
    for (const Job& j : jobs) {
        inputTotal += j.input;
        outputTotal += j.output;
    }
    platform::safefs::ensureDir(root);
    if (const fs::space_info sp = fs::space(root, ec); !ec && sp.available < outputTotal + (64ull << 20)) {
        r.error = "Not enough free space: " + std::to_string((outputTotal >> 20) + 64) + " MB needed, " +
                  std::to_string(sp.available >> 20) + " MB free";
        return finish();
    }

    fs::remove_all(partial, ec);
    formats::nsis::Progress pr;
    pr.inputTotal = inputTotal;
    pr.filesTotal = jobs.size();
    bool cancelled = false;
    auto report = [&]() {
        if (progress && !progress(pr)) cancelled = true;
        return !cancelled;
    };
    auto failWith = [&](const std::string& why) -> ImportResult {
        fs::remove_all(partial, ec);
        r.cancelled = cancelled;
        r.error = cancelled ? "Cancelled" : why;
        return finish();
    };
    std::vector<char> buf(1 << 20);
    try {
        for (const Job& j : jobs) {
            pr.current = j.dest;
            if (!report()) return failWith("Cancelled");
            const fs::path out = partial / fs::path(j.dest);
            std::string dirWhy;
            if (!platform::safefs::ensureDir(out.parent_path(), &dirWhy))
                return failWith("Cannot create " + out.parent_path().string() + ": " + dirWhy);
            std::ofstream o(out, std::ios::binary | std::ios::trunc);
            if (!o) return failWith("Cannot write " + out.string());
            if (j.packed) {
                const std::vector<std::uint8_t> data = is3::readFile(*setupZ, *j.packed);
                o.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
                pr.inputDone += j.input;
                pr.bytesWritten += data.size();
            } else {
                std::unique_ptr<formats::ByteSource> in = disc->open(j.discPath);
                if (!in) return failWith("Cannot read " + j.discPath + " on the CD");
                for (std::uint64_t at = 0; at < j.output;) {
                    const std::size_t n = std::size_t(std::min<std::uint64_t>(buf.size(), j.output - at));
                    if (!in->read(at, buf.data(), n)) return failWith("Read error on the CD: " + j.discPath);
                    o.write(buf.data(), std::streamsize(n));
                    if (!o) break;
                    at += n;
                    pr.inputDone += n;
                    pr.bytesWritten += n;
                    if (!report()) return failWith("Cancelled");
                }
            }
            o.close();
            if (!o) return failWith("Write error (disk full?) on " + j.dest);
            ++pr.filesDone;
        }
    } catch (const std::exception& e) {
        return failWith(std::string("Cannot unpack the CD: ") + e.what());
    }
    report();
    r.files = pr.filesDone;
    r.bytes = pr.bytesWritten;

    fs::remove_all(dest, ec);
    std::string moveWhy;
    if (!platform::safefs::movePath(partial, dest, moveWhy)) {
        r.error = "Cannot move the unpacked files into place: " + moveWhy;
        fs::remove_all(partial, ec);
        return finish();
    }
    std::ofstream(dest / kMarker, std::ios::binary) << sig << disc->description << "\n";
    r.dataDir = normalizeDataDir((dest / "Dune 2000").string());
    if (r.dataDir.empty()) {
        r.error = "The CD did not contain a complete Dune 2000 data folder";
        return finish();
    }
    r.ok = true;
    return finish();
}

}  // namespace d2k::platform
