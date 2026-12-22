#include "formats/mod_layer.hpp"

#include "formats/content_transfer.hpp"
#include "formats/mission_ini.hpp"
#include "formats/sha256.hpp"

#include <algorithm>
#include <mutex>
#include <set>

namespace d2k::formats {
namespace {
namespace fs = std::filesystem;
using Files = std::map<std::string, std::string>;

std::string lower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

std::string absoluteDir(const std::string& path) {
    if (path.empty()) return {};
    std::error_code ec;
    auto d = fs::absolute(path, ec).lexically_normal();
    if (ec) return {};
    if (!d.has_filename()) d = d.parent_path();
    return d.generic_string();
}

// Keep the physical path (and its real extension) for decoding. A WAV replacing an AUD
// occupies the same slot as an Ogg in the next mod, including in the conflict count.
std::string fileKey(const std::string& rel) {
    auto key = lower(rel);
    if (key == "data/rules.ini") return "rules.ini";
    if ((key.starts_with("data/gamesfx") || key.starts_with("data/music/") ||
         key.find("/data/gamesfx") != std::string::npos || key.find("/data/music/") != std::string::npos) &&
        (key.ends_with(".wav") || key.ends_with(".ogg")))
        key.replace(key.size() - 3, 3, "aud");
    return key;
}

ModKind classify(const std::string& key) {
    if (key == "rules.ini" || key.starts_with("data/bin/") || key.ends_with("/rules.ini") ||
        key.find("/data/bin/") != std::string::npos) return ModKind::Rules;
    if (key.ends_with(".map") || key.ends_with(".mis") || key.starts_with("campaigns/") ||
        key.starts_with("customcampaigndata/") ||
        (key.ends_with(".ini") && (key.starts_with("data/missions/") || key.starts_with("data/maps/"))))
        return ModKind::Content;
    return ModKind::Cosmetic;
}

bool accepted(const std::string& key) {
    if (key == "rules.ini") return true;
    if (!key.starts_with("data/") && !key.starts_with("movies/") && !key.starts_with("campaigns/") &&
        !key.starts_with("customcampaigndata/")) return false;
    // Some rule tables have no extension. Keep the game data allowlist for all other files.
    if (key.starts_with("data/bin/") && !fs::path(key).has_extension()) return true;
    return transferExtensionAllowed(key) || key.ends_with(".vqa") || key.ends_with(".bmp") || key.ends_with(".tga") ||
           key.ends_with(".png") || key.ends_with(".fnt") || key.ends_with(".fpl");
}

// Never follow directory links (including the mod folder itself). Canonical containment
// also covers junctions. Recheck on lookup so replacing an indexed file with a link fails closed.
bool contained(const fs::path& dir, const fs::path& path) {
    std::error_code ec;
    const auto root = fs::canonical(dir, ec);
    if (ec || fs::is_symlink(fs::symlink_status(path, ec)) || ec) return false;
    const auto real = fs::canonical(path, ec);
    if (ec) return false;
    const auto rel = real.lexically_relative(root);
    return !rel.empty() && *rel.begin() != ".." && !rel.is_absolute();
}

using Folders = std::map<std::string, fs::path>;
Folders modDirs(const std::string& dir) {
    Folders result;
    if (dir.empty()) return result;
    forEachDirEntry(dir, [&](const fs::directory_entry& entry) {
        const auto fn = entry.path().filename().string();
        std::error_code ec;
        if (!isSafeFileName(fn) || fn.front() == '.' || !entry.is_directory(ec) || !contained(dir, entry.path())) return;
        const auto ini = findFileNoCase(entry.path().string(), "mod.ini");
        if (ini.empty() || !contained(entry.path(), ini) || !fs::is_regular_file(ini, ec) || fs::file_size(ini, ec) > 65536) return;
        auto& path = result[lower(fn)];
        if (path.empty() || entry.path() < path) path = entry.path();
    });
    return result;
}

void indexFolder(ModInfo& mod, const fs::path& dir, const std::string& prefix) {
    forEachDirEntry(dir, [&](const fs::directory_entry& e) {
        const auto name = e.path().filename().string();
        const auto rel = prefix + name;
        if (name.empty() || name.front() == '.' || !isSafeRelativePath(rel)) return;
        std::error_code ec;
        if (e.is_symlink(ec) || ec) return;
        if (e.is_directory(ec)) {
            if (contained(dir, e.path())) indexFolder(mod, e.path(), rel + "/");
            return;
        }
        const auto key = fileKey(rel);
        if (!accepted(key) || !e.is_regular_file(ec)) return;
        mod.kind = std::max(mod.kind, classify(key));
        auto& p = mod.files[key];
        if (p.empty() || e.path().string() < p) p = e.path().string();
    });
}

ModInfo readMod(const fs::path& dir) {
    ModInfo m;
    const auto ini = readIni(findFileNoCase(dir.string(), "mod.ini"));
    auto field = [&](const char* key) {
        auto s = iniGet(ini, "mod", key, iniGet(ini, "", key));
        for (char& c : s) if (static_cast<unsigned char>(c) < 32) c = ' ';
        return s;
    };
    m.folder = dir.filename().string();
    m.name = field("name");
    if (m.name.empty()) m.name = m.folder;
    m.author = field("author");
    m.description = field("description");
    m.version = field("version");
    m.url = field("url");
    indexFolder(m, dir, "");
    return m;
}

// The filename and digest together distinguish both edits and renames. No timestamps, absolute
// folders or directory traversal order. Reads are streamed, and disabled mods are never hashed.
std::string stamp(const Files& files) {
    Sha256 sha;
    for (const auto& [key, file] : files) {
        const auto hex = Sha256::fileHex(file);
        sha.update(key.c_str(), key.size() + 1);
        sha.update(hex.c_str(), hex.size() + 1);
    }
    return sha.finishHex();
}

std::string walk(std::string dir, const std::string& rel) {
    if (dir.empty() || !isSafeRelativePath(rel)) return {};
    for (const auto& name : fs::path(rel)) {
        dir = findFileNoCase(dir, name.string());
        if (dir.empty()) break;
    }
    return dir;
}

std::mutex modMutex;
std::shared_ptr<const ModLayer> current = std::make_shared<ModLayer>();
}  // namespace

std::vector<ModInfo> installedMods(const std::string& modsDir) {
    std::vector<ModInfo> result;
    for (const auto& [key, dir] : modDirs(modsDir)) result.push_back(readMod(dir));
    return result;
}

ModChange compareMods(const std::vector<ModStamp>& saved, const std::vector<ModStamp>& active) {
    auto matches = [&](bool rulesOnly) {
        auto a = saved.begin(), b = active.begin();
        auto skip = [&](const ModStamp& m) {
            return m.kind == ModKind::Cosmetic || (rulesOnly && m.kind != ModKind::Rules);
        };
        for (;;) {
            while (a != saved.end() && skip(*a)) ++a;
            while (b != active.end() && skip(*b)) ++b;
            if (a == saved.end() || b == active.end()) return a == saved.end() && b == active.end();
            if (a->kind != b->kind || lower(a->folder) != lower(b->folder) ||
                a->hash != b->hash || a->version != b->version) return false;
            ++a;
            ++b;
        }
    };
    if (matches(false)) return ModChange::None;
    return matches(true) ? ModChange::Content : ModChange::Rules;
}

int modConflicts(const ModInfo& a, const ModInfo& b) {
    if (a.files.size() > b.files.size()) return modConflicts(b, a);
    int n = 0;
    for (const auto& [key, path] : a.files) if (b.files.count(key)) ++n;
    return n;
}

ModLayer::ModLayer(const std::string& dataDir, const std::string& modsDir, const std::vector<std::string>& folders)
    : data_(absoluteDir(dataDir)), root_(absoluteDir(modsDir)) {
    if (data_.empty() || root_.empty() || folders.empty()) return;
    auto dirs = modDirs(root_);
    for (const auto& name : folders) {
        auto it = dirs.find(lower(name));
        if (it == dirs.end()) continue;
        auto mod = readMod(it->second);
        dirs.erase(it);
        if (mod.kind != ModKind::Cosmetic) stamps_.push_back({mod.kind, mod.folder, mod.version, stamp(mod.files)});
        for (const auto& [key, file] : mod.files) {
            owners_.emplace(key, mods_.size());
            auto path = fs::path(file).parent_path();
            for (auto k = key.rfind('/'); k != std::string::npos; k = key.rfind('/', k - 1)) {
                if (!directories_.emplace(key.substr(0, k), path.string()).second) break;
                path = path.parent_path();
            }
        }
        mods_.push_back(std::move(mod));
    }
    // Hash only effective rule files here, including rules.ini and bin files outside the
    // stock rules table. A mixed pack's audio and maps have no bearing on the lobby rules.
    Files rules;
    for (const auto& [key, owner] : owners_)
        if (classify(key) == ModKind::Rules) rules.emplace(key, mods_[owner].files.at(key));
    if (!rules.empty()) rulesDigest_ = stamp(rules);
}

std::string ModLayer::rulesLabel() const {
    std::string names;
    for (const auto& m : mods_) {
        if (m.kind != ModKind::Rules) continue;
        if (!names.empty()) names += ", ";
        names += m.name;
        if (!m.version.empty()) names += " " + m.version;
    }
    return names;
}

bool ModLayer::appliesTo(const std::string& dataDir) const {
    return !mods_.empty() && absoluteDir(dataDir) == data_;
}

bool ModLayer::fromMod(const std::string& path) const {
    return !mods_.empty() && absoluteDir(path).starts_with(root_ + "/");
}

std::string ModLayer::folder(const std::string& relative) const {
    const auto it = directories_.find(lower(relative));
    if (it == directories_.end()) return {};
    const auto& path = it->second;
    const auto rel = fs::path(path).lexically_relative(root_);
    if (rel.empty()) return {};
    const auto root = fs::path(root_) / *rel.begin();
    return contained(root_, root) && contained(root, path) ? path : std::string();
}

std::vector<std::string> ModLayer::campaigns() const {
    std::vector<std::string> dirs;
    for (const auto& [key, path] : directories_)
        if (key.starts_with("campaigns/") && key.find('/', 10) == std::string::npos)
            if (auto actual = folder(key); !actual.empty()) dirs.push_back(actual);
    return dirs;
}

std::string ModLayer::relativeDir(const std::string& dir) const {
    if (mods_.empty() || dir.empty()) return {};
    const auto path = absoluteDir(dir);
    if (path.starts_with(root_ + "/")) {
        const auto cut = path.find('/', root_.size() + 1);
        return cut == std::string::npos ? std::string() : lower(path.substr(cut + 1));
    }
    if (path == data_) return "data";
    if (path.starts_with(data_ + "/")) return "data" + path.substr(data_.size());
    const auto parent = fs::path(data_).parent_path().generic_string();
    if (path.starts_with(parent + "/")) {
        const auto rel = lower(path.substr(parent.size() + 1));
        if (rel == "missions") return "data/missions";  // installations with Missions beside data
        if (rel == "movies" || rel == "customcampaigndata" || rel.starts_with("customcampaigndata/")) return rel;
    }
    return {};
}

std::string ModLayer::replacement(const std::string& rel) const {
    if (owners_.empty() || !isSafeRelativePath(rel)) return {};
    const auto key = fileKey(rel);
    const auto it = owners_.find(key);
    if (it == owners_.end()) return {};
    const auto& mod = mods_[it->second];
    const auto& file = mod.files.at(key);
    const auto root = fs::path(root_) / mod.folder;
    if (!contained(root_, root) || !contained(root, file)) return {};
    return file;
}

std::string ModLayer::preferred(const std::vector<std::string>& names, std::size_t* priority) const {
    std::size_t best = mods_.size();
    std::string file;
    for (const auto& name : names) {
        const auto it = owners_.find(fileKey(name));
        if (it == owners_.end() || it->second >= best) continue;
        if (auto actual = replacement(name); !actual.empty()) {
            best = it->second;
            file = std::move(actual);
        }
    }
    if (priority) *priority = best;
    return file;
}

std::string ModLayer::physical(const std::string& rel) const {
    if (data_.empty() || !isSafeRelativePath(rel)) return {};
    const auto key = lower(rel);
    if (key == "data") return data_;
    if (key == "data/missions") return missionsDir(data_);
    if (key.starts_with("data/missions/")) return walk(missionsDir(data_), rel.substr(14));
    if (key.starts_with("data/")) return walk(data_, rel.substr(5));
    return walk(fs::path(data_).parent_path().string(), rel);
}

std::string ModLayer::resolve(const std::string& relative, const std::string& missionData) const {
    if (!isSafeRelativePath(relative)) return {};
    if (!missionData.empty() && lower(relative).starts_with("data/")) {
        if (!fromMod(missionData)) {
            auto f = walk(missionData, relative.substr(5));
            if (!f.empty() && contained(missionData, f)) return f;
        }
        // The user mod can also supply part or all of a campaign, under its private path.
        const auto campaign = relativeDir(missionData);
        if (campaign.starts_with("customcampaigndata/"))
            if (auto f = replacement(campaign + "/" + relative.substr(5)); !f.empty()) return f;
    }
    if (lower(relative).starts_with("customcampaigndata/"))
        if (auto f = physical(relative); !f.empty()) return f;
    if (auto f = replacement(relative); !f.empty()) return f;
    return physical(relative);
}

std::vector<std::string> ModLayer::list(const std::string& relative, const std::string& missionData) const {
    if (!isSafeRelativePath(relative)) return {};
    const auto prefix = lower(relative) + "/";
    Files paths;
    auto add = [&](const std::string& dir) {
        if (dir.empty()) return;
        forEachDirEntry(dir, [&](const fs::directory_entry& e) {
            paths.emplace(fileKey(prefix + e.path().filename().string()), e.path().string());
        });
    };
    if (!missionData.empty() && prefix.starts_with("data/")) {
        const auto campaign = relativeDir(missionData);
        if (campaign.starts_with("customcampaigndata/")) {
            for (const auto& file : list(campaign + relative.substr(4)))
                paths.emplace(fileKey(prefix + fs::path(file).filename().string()), file);
        } else if (!fromMod(missionData)) {
            const auto dir = prefix == "data/" ? missionData : walk(missionData, relative.substr(5));
            if (!dir.empty() && contained(missionData, dir)) add(dir);
        }
    }
    const bool campaign = prefix.starts_with("customcampaigndata/");
    if (campaign) add(physical(relative));
    for (auto it = owners_.lower_bound(prefix); it != owners_.end() && it->first.starts_with(prefix); ++it) {
        if (it->first.find('/', prefix.size()) != std::string::npos) continue;
        if (auto p = replacement(it->first); !p.empty()) paths.emplace(it->first, p);
    }
    if (!campaign) add(physical(relative));
    std::vector<std::string> result;
    for (auto& [key, path] : paths) result.push_back(std::move(path));
    return result;
}

std::shared_ptr<const ModLayer> userMods() {
    std::lock_guard lock(modMutex);
    return current;
}

void setUserMods(std::shared_ptr<const ModLayer> layer) {
    if (!layer) layer = std::make_shared<ModLayer>();
    std::lock_guard lock(modMutex);
    current.swap(layer);
}

std::string findGameFile(const std::string& dir, const std::string& name) {
    auto layer = userMods();
    if (!layer->mods().empty()) {
        if (!isSafeFileName(name)) return {};
        const auto relative = layer->relativeDir(dir);
        if (!relative.empty()) {
            const auto key = relative + "/" + name;
            if (layer->fromMod(dir) || relative.starts_with("customcampaigndata/")) {
                if (auto f = layer->resolve(key); !f.empty()) return f;
                return layer->folder(key);
            }
            if (auto f = layer->replacement(key); !f.empty()) return f;
            // Keep a physical base directory when possible, so files missing in a partial mod
            // still come from the game. A folder supplied only by mods can also be browsed.
            if (auto base = findFileNoCase(dir, name); !base.empty()) return base;
            return layer->folder(key);
        } else if (lower(name) == "rules.ini" && layer->appliesTo((fs::path(dir) / "data").string())) {
            if (auto f = layer->replacement(name); !f.empty()) return f;
        }
    }
    return findFileNoCase(dir, name);
}

}  // namespace d2k::formats
