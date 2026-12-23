#pragma once
#include "editor/workshop.hpp"

namespace d2k::editor::workshop {

// Shared between the remote catalogue, the installed list and the campaign editor.
struct Listing {
    std::string id;  // the SHA-256 of the file: the same for a listing and its installed copy
    std::string title, author, description, terrain;
    Kind kind = Kind::Map;
    int count = 0, players = 0, width = 0, height = 0, palette = 0;
    std::size_t bytes = 0;
    // Only from the website:
    std::string item, uploader;  // its own id, the account's name
    int downloads = 0, votes = 0, tenths = 0;
    bool hidden = false;  // an own item that waits for a moderator
    // Only in the library: the file can't be read. It is listed so that the player can remove it.
    bool damaged = false;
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
    // The package of an installed file with an unchanged digest. Before a chapter is played ready() compares its files.
    bool open(const std::string& id, Package& package, std::string& error) const;
    bool ready(const std::string& id, Package& package, int chapter, std::string& error) const;
    // Reads each file once: what the list shows is kept beside it (card.json), also that a file is damaged.
    std::vector<Listing> entries() const;
    bool remove(const std::string& id, std::string& error) const;  // the item's own folder and nothing else
    Location identify(const std::string& map) const;
    // Editing always copies out to a new slot in the ordinary editor. No original file is replaced.
    bool editCopy(Package& p, int index, const std::string& dataDir, std::string& stem, std::string& error) const;

private:
    WriteGate gate_;
    std::vector<std::string> ids() const;
    Listing listing(const std::string& id) const;
    bool readCard(const std::string& id, Listing& listing) const;
    void writeCard(const std::string& folder, const Listing& listing) const;
};

}  // namespace d2k::editor::workshop
