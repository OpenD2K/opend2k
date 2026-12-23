#pragma once
// The map editor's document (docs/map-editor.md, spec docs/superpowers/specs/2026-12-18-map-editor-design.md 6.2):
// one map with its mission data and texts, in layers - terrain (the .MAP tile word, whole), spice, and a list of
// objects with stable ids. Pure (no SDL); every change goes through a Command (history.hpp).
//
// What the editor does not understand is kept: tile-word bits 12-15 stay in CellData::tile, a special value with no
// meaning to us is an Opaque object written back unchanged, the .MIS is its whole byte image (formats::MisImage) and
// the .ini its lines (formats::IniDoc).

#include "editor/text_languages.hpp"
#include "formats/ini_doc.hpp"
#include "formats/mis_image.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace d2k::editor {

enum class MapKind : std::uint8_t { Skirmish, Mission };
enum class FileFormat : std::uint8_t { Classic, OpenD2K };  // both sides <= 128 -> Classic (owner, 2026-12-18)

constexpr int kClassicMax = 128;  // the original game and D2kEditor
constexpr int kMinSide = 16;

struct CellData {
    std::uint16_t tile = 0;   // the .MAP tile word, whole: low 12 bits = tileset tile, bits 12-15 kept as read
    std::uint8_t spice = 0;   // 0 none, 1 thin, 2 thick
    bool operator==(const CellData&) const = default;
};

struct CellRect {
    int x = 0, y = 0, w = 0, h = 0;
    bool empty() const { return w <= 0 || h <= 0; }
    bool contains(int cx, int cy) const { return cx >= x && cy >= y && cx < x + w && cy < y + h; }
    CellRect unite(const CellRect& o) const;
    CellRect clip(int width, int height) const;
};

enum class ObjectKind : std::uint8_t { Unit, Building, Start, WormSpot, Bloom, Crate, Concrete, Prop, Opaque };
struct Owner {
    enum Kind : std::uint8_t { None, Side, StartSlot } kind = None;
    std::uint8_t index = 0;
    bool operator==(const Owner&) const = default;
};
namespace object_flags {
constexpr std::uint16_t kExplicitType = 1;  // `type` is a template index (community-patch encoding), not a group
constexpr std::uint16_t kStealth = 2;
constexpr std::uint16_t kTagged = 4;
constexpr std::uint16_t kNoHarvester = 8;
constexpr std::uint16_t kPrimary = 16;
}  // namespace object_flags

struct MapObject {
    std::uint32_t id = 0;       // stable inside the document: undo, selection, references from the mission layer
    std::int32_t x = 0, y = 0;  // anchor cell (a building's top-left)
    ObjectKind kind = ObjectKind::Opaque;
    Owner owner;
    std::uint16_t type = 0;     // unit / building GROUP, or with kExplicitType the template; Bloom: regrowth class 0..4;
                                // Concrete: slab 0..2; Crate / Opaque: unused
    std::uint8_t facing = 0;
    std::uint16_t flags = 0;
    std::uint16_t rawSpecial = 0;  // the value it was read from (an identical re-save); Opaque / Crate: all we know
    // Same content (everything but the id and the place).
    bool sameContent(const MapObject& o) const {
        return kind == o.kind && owner == o.owner && type == o.type && facing == o.facing && flags == o.flags;
    }
    bool operator==(const MapObject&) const = default;
};

// Where a document came from (6.9). A foreign source can only be saved as a copy.
struct Provenance {
    enum Kind : std::uint8_t { New, Generated, Copy, UserPackage } kind = New;
    std::string sourceStem;   // the file stem it was opened from ("4PLAY1", "A1V1", a package stem)
    std::string sourceWhere;  // "maps", "Missions", "campaigns", "usermaps" ... (for the title line)
    std::uint64_t sourceHash = 0;  // FNV-1a of the source .MAP bytes (Copy)
    bool viewOnly = false;         // a mission that needs files beyond its three (mods folder, text table): no copy
    std::string viewOnlyReason;    // English key
    bool foreign() const { return kind != UserPackage && kind != New && kind != Generated; }
};

// The texts of one language: the base .ini (CP1252 / its own code page) or a <stem>.<lang>.ini overlay (UTF-8).
extern const std::array<const char*, kTextLanguages> kLanguageSuffix;  // "", "fr", "de", ...

class Command;

class MapDocument {
public:
    MapDocument() = default;
    // An empty map: plain sand (`fillTile`), no objects, a blank mission for `tileset` / `tileAtr`, a skirmish.
    static MapDocument blank(int width, int height, std::uint16_t fillTile, const std::string& tileset, const std::string& tileAtr);

    int width() const { return width_; }
    int height() const { return height_; }
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }
    MapKind kind() const { return kind_; }
    FileFormat format() const { return width_ <= kClassicMax && height_ <= kClassicMax ? FileFormat::Classic : FileFormat::OpenD2K; }
    std::string tileset() const { return mis_.empty() ? std::string() : mis_.tileset(); }
    std::string tileAttributes() const { return mis_.empty() ? std::string() : mis_.tileAttributes(); }

    CellData cell(int x, int y) const { return cells_[std::size_t(y) * std::size_t(width_) + std::size_t(x)]; }
    std::span<const CellData> cells() const { return cells_; }
    // Ordered by (y, x): the order the game's setup reads them.
    std::span<const MapObject> objects() const { return objects_; }
    const MapObject* object(std::uint32_t id) const;
    const MapObject* objectAt(int x, int y) const;  // the anchor at that cell
    const formats::MisImage& mission() const { return mis_; }
    const formats::IniDoc& ini() const { return ini_; }
    const formats::IniDoc& overlay(int lang) const { return overlays_[std::size_t(lang)]; }
    bool hasOverlay(int lang) const { return lang > 0 && !overlays_[std::size_t(lang)].empty(); }
    const std::vector<std::uint8_t>& trailing() const { return trailing_; }
    const Provenance& provenance() const { return prov_; }
    void setProvenance(Provenance p) { prov_ = std::move(p); }  // (not content: no command, no revision)
    bool hasMissionFile() const { return !mis_.empty(); }
    bool hasIni() const { return hadIni_ || !ini_.empty(); }

    // Texts (6.14): the base language from the .ini, others from the overlays. `lang` 0..kTextLanguages-1.
    std::string name(int lang = 0) const;
    std::string author() const;
    std::string description(int lang = 0) const;
    int players() const;  // [OpenD2K] Players=, else the number of start positions

    std::uint32_t revision() const { return revision_; }
    std::uint32_t terrainRevision() const { return terrainRevision_; }
    std::uint32_t objectsRevision() const { return objectsRevision_; }
    std::uint32_t nextId() const { return nextId_; }
    // A stable hash of the content (tests, the Test round trip).
    std::uint64_t contentHash() const;

    // ---- for Commands, the import and the tests only (history.hpp) ----
    struct Writer;
    friend struct Writer;

private:
    int width_ = 0, height_ = 0;
    MapKind kind_ = MapKind::Skirmish;
    std::vector<CellData> cells_;
    std::vector<MapObject> objects_;
    std::uint32_t nextId_ = 1;
    formats::MisImage mis_;
    formats::IniDoc ini_;
    bool hadIni_ = false;
    std::array<formats::IniDoc, kTextLanguages> overlays_{};
    std::vector<std::uint8_t> trailing_;
    Provenance prov_;
    std::uint32_t revision_ = 0, terrainRevision_ = 0, objectsRevision_ = 0;
};

// The low-level writes. Only Commands (history.cpp), the importer (codec.cpp) and tests use it: everything a player
// does is a Command, so it can be undone.
struct MapDocument::Writer {
    MapDocument& d;
    void resize(int w, int h, CellData fill);
    void setCell(int x, int y, CellData c);
    void setKind(MapKind k) { d.kind_ = k; touch(); }
    std::uint32_t newId() { return d.nextId_++; }
    void setNextId(std::uint32_t n) { d.nextId_ = n; }
    // Inserts in (y, x) order; the object's id must be unused.
    void insert(const MapObject& o);
    bool erase(std::uint32_t id);
    void setMission(formats::MisImage m) { d.mis_ = std::move(m); touch(); }
    void setIni(formats::IniDoc i, bool present = true) { d.ini_ = std::move(i); d.hadIni_ = present; touch(); }
    void setOverlay(int lang, formats::IniDoc i) { d.overlays_[std::size_t(lang)] = std::move(i); touch(); }
    void setTrailing(std::vector<std::uint8_t> t) { d.trailing_ = std::move(t); }
    void touch() { ++d.revision_; }
    void touchTerrain() { ++d.terrainRevision_; ++d.revision_; }
    void touchObjects() { ++d.objectsRevision_; ++d.revision_; }
};

// The non-terrain part of a document that "settings" commands swap whole (mission image, .ini, overlays, kind).
struct DocumentMeta {
    MapKind kind = MapKind::Skirmish;
    formats::MisImage mis;
    formats::IniDoc ini;
    bool hadIni = false;
    std::array<formats::IniDoc, kTextLanguages> overlays{};
};
DocumentMeta metaOf(const MapDocument& d);

}  // namespace d2k::editor
