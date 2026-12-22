#pragma once
// Read-only game files. One immutable selection shared by menu, sound worker and lobby.
// Installers, art packs, saves, the editor's output and received files use the physical filesystem.

#include "formats/io.hpp"
#include "formats/mod_stamp.hpp"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace d2k::formats {

enum class ModChange { None, Content, Rules };
ModChange compareMods(const std::vector<ModStamp>& saved, const std::vector<ModStamp>& active);

struct ModInfo {
    std::string folder, name, author, version, description, url;
    ModKind kind = ModKind::Cosmetic;
    std::map<std::string, std::string> files;  // lower-case game path -> actual data file
};

// Only the Options page scans disabled mods. mod.ini describes the mod. Its files decide its kind.
std::vector<ModInfo> installedMods(const std::string& modsDir);
int modConflicts(const ModInfo& a, const ModInfo& b);

class ModLayer {
public:
    ModLayer() = default;
    ModLayer(const std::string& dataDir, const std::string& modsDir, const std::vector<std::string>& folders);
    const std::vector<ModInfo>& mods() const { return mods_; }  // enabled, top first
    const std::vector<ModStamp>& stamps() const { return stamps_; }  // non-cosmetic, for saves
    std::string rulesLabel() const;
    const std::string& rulesDigest() const { return rulesDigest_; }
    bool appliesTo(const std::string& dataDir) const;

    // Paths relative to the game folder, with '/' as separator. Empty result means missing / refused.
    // The optional mission folder is .../CustomCampaignData/<campaign>/<mod>/data.
    std::string resolve(const std::string& relative, const std::string& missionData = {}) const;
    std::string replacement(const std::string& relative) const;  // enabled user mods only
    // For alternate names (e.g. speech language folders), mod priority comes before name priority.
    std::string preferred(const std::vector<std::string>& names, std::size_t* priority = nullptr) const;
    std::vector<std::string> list(const std::string& relative, const std::string& missionData = {}) const;
    std::string folder(const std::string& relative) const;
    std::vector<std::string> campaigns() const;
    bool fromMod(const std::string& path) const;
    // Convert a loader's logical folder back to a game path. Empty outside the mounted game.
    std::string relativeDir(const std::string& dir) const;

private:
    std::string data_, root_, rulesDigest_;
    std::vector<ModInfo> mods_;
    std::vector<ModStamp> stamps_;
    std::map<std::string, std::size_t> owners_;
    std::map<std::string, std::string> directories_;
    std::string physical(const std::string& relative) const;
};

// Changing a selection publishes a new snapshot. Existing readers keep their copy.
std::shared_ptr<const ModLayer> userMods();
void setUserMods(std::shared_ptr<const ModLayer> layer);

// Drop-in file and enumeration helpers for *game data* loaders. Return the original paths,
// including case, with no mods. findFileNoCase / forEachDirEntry always bypass the layer.
std::string findGameFile(const std::string& dir, const std::string& name);

template <class F>
void forEachGameEntry(const std::filesystem::path& dir, F&& visit) {
    const auto layer = userMods();
    if (layer->mods().empty()) return forEachDirEntry(dir, visit);
    const auto rel = layer->relativeDir(dir.string());
    if (rel.empty()) return forEachDirEntry(dir, visit);
    for (const auto& file : layer->list(rel)) {
        std::error_code ec;
        const std::filesystem::directory_entry entry(file, ec);
        if (ec) continue;
        if constexpr (std::is_same_v<std::invoke_result_t<F&, decltype(entry)>, bool>) {
            if (visit(entry)) break;
        } else visit(entry);
    }
}

}  // namespace d2k::formats
