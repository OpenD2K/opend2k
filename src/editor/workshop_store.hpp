#pragma once
#include "editor/workshop.hpp"

namespace d2k::editor::workshop {

// Shared between the remote catalogue, the installed list and the campaign editor.
struct Listing {
    std::string id, title, author, description, terrain;
    Kind kind = Kind::Map;
    int count = 0, players = 0, width = 0, height = 0, palette = 0;
    std::size_t bytes = 0;
    int downloads = 0, votes = 0, tenths = 0;
    Overview preview;
};
struct Location {
    std::string id;
    int chapter = -1;
};
Listing describe(const Package& package, std::string id, std::size_t bytes);
std::string packageId(std::span<const std::uint8_t> bytes);
bool validId(std::string_view id);
bool readArchive(const std::string& path, Bytes& bytes, std::string& error);

// Every package is self-contained in <user maps>/.workshop/<sha256>/, outside the user's editable
// maps. Reinstalling the same bytes is a no-op. Each game gets a deterministic short stem for saves.
class Store {
public:
    explicit Store(const std::string& userMaps) : gate_(userMaps) {}
    static std::string stem(const std::string& id, int chapter);
    std::string directory(const std::string& id, int chapter) const;
    std::string archive(const std::string& id) const;
    bool install(const Bytes& bytes, const std::string& expected, std::string& error) const;
    bool open(const std::string& id, Package& package, std::string& error) const;
    std::vector<Listing> entries() const;
    Location identify(const std::string& map) const;
    // Editing always copies out to a new slot in the ordinary editor. No original file is replaced.
    bool editCopy(const Package& p, int index, const std::string& dataDir, std::string& stem, std::string& error) const;

private:
    WriteGate gate_;
    std::vector<std::string> ids() const;
};

}  // namespace d2k::editor::workshop
