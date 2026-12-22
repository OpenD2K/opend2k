#include "editor/document.hpp"

#include <algorithm>
#include <cstdlib>

namespace d2k::editor {

const std::array<const char*, kTextLanguages> kLanguageSuffix = {"", "fr", "de", "es", "ru", "uk", "zh-CN", "nl", "pl"};

CellRect CellRect::unite(const CellRect& o) const {
    if (empty()) return o;
    if (o.empty()) return *this;
    const int x0 = std::min(x, o.x), y0 = std::min(y, o.y);
    const int x1 = std::max(x + w, o.x + o.w), y1 = std::max(y + h, o.y + o.h);
    return {x0, y0, x1 - x0, y1 - y0};
}

CellRect CellRect::clip(int width, int height) const {
    const int x0 = std::max(0, x), y0 = std::max(0, y);
    const int x1 = std::min(width, x + w), y1 = std::min(height, y + h);
    return {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

MapDocument MapDocument::blank(int width, int height, std::uint16_t fillTile, const std::string& tileset, const std::string& tileAtr) {
    MapDocument d;
    Writer w{d};
    w.resize(width, height, CellData{fillTile, 0});
    w.setMission(formats::MisImage::blank(tileset, tileAtr));
    w.setIni(formats::IniDoc{}, false);
    d.revision_ = d.terrainRevision_ = d.objectsRevision_ = 0;
    return d;
}

const MapObject* MapDocument::object(std::uint32_t id) const {
    for (const MapObject& o : objects_)
        if (o.id == id) return &o;
    return nullptr;
}

const MapObject* MapDocument::objectAt(int x, int y) const {
    for (const MapObject& o : objects_)
        if (o.x == x && o.y == y) return &o;
    return nullptr;
}

std::string MapDocument::name(int lang) const {
    if (lang > 0 && hasOverlay(lang)) {
        const std::string v = overlays_[std::size_t(lang)].get("Basic", "Name");
        if (!v.empty()) return v;
    }
    return ini_.get("Basic", "Name");
}

std::string MapDocument::author() const { return ini_.get("Basic", "Author"); }

std::string MapDocument::description(int lang) const {
    // A skirmish map: [OpenD2K] Description=; a mission: its Briefing= ('_' = line break, kept as written).
    const char* section = kind_ == MapKind::Mission ? "Basic" : "OpenD2K";
    const char* key = kind_ == MapKind::Mission ? "Briefing" : "Description";
    if (lang > 0 && hasOverlay(lang)) {
        const std::string v = overlays_[std::size_t(lang)].get(section, key);
        if (!v.empty()) return v;
    }
    return ini_.get(section, key);
}

int MapDocument::players() const {
    const std::string p = ini_.get("OpenD2K", "Players");
    if (!p.empty()) return std::atoi(p.c_str());
    int n = 0;
    for (const MapObject& o : objects_) n += o.kind == ObjectKind::Start;
    return n;
}

std::uint64_t MapDocument::contentHash() const {
    std::uint64_t h = 1469598103934665603ull;
    auto mix = [&](std::uint64_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) {
            h ^= (v >> (8 * i)) & 0xff;
            h *= 1099511628211ull;
        }
    };
    mix(std::uint64_t(width_), 4);
    mix(std::uint64_t(height_), 4);
    mix(std::uint64_t(kind_), 1);
    for (const CellData& c : cells_) {
        mix(c.tile, 2);
        mix(c.spice, 1);
    }
    for (const MapObject& o : objects_) {
        mix(o.id, 4);
        mix(std::uint32_t(o.x), 4);
        mix(std::uint32_t(o.y), 4);
        mix(std::uint64_t(o.kind), 1);
        mix(o.owner.kind, 1);
        mix(o.owner.index, 1);
        mix(o.type, 2);
        mix(o.facing, 1);
        mix(o.flags, 2);
        mix(o.rawSpecial, 2);
    }
    for (std::uint8_t b : mis_.bytes()) mix(b, 1);
    for (char c : ini_.text()) mix(std::uint8_t(c), 1);
    for (const auto& ov : overlays_)
        for (char c : ov.text()) mix(std::uint8_t(c), 1);
    return h;
}

void MapDocument::Writer::resize(int w, int h, CellData fill) {
    d.width_ = w;
    d.height_ = h;
    d.cells_.assign(std::size_t(w) * std::size_t(h), fill);
    d.objects_.clear();
    touchTerrain();
    touchObjects();
}

void MapDocument::Writer::setCell(int x, int y, CellData c) {
    d.cells_[std::size_t(y) * std::size_t(d.width_) + std::size_t(x)] = c;
    touchTerrain();
}

void MapDocument::Writer::insert(const MapObject& o) {
    auto at = std::upper_bound(d.objects_.begin(), d.objects_.end(), o, [](const MapObject& a, const MapObject& b) {
        return a.y != b.y ? a.y < b.y : a.x < b.x;
    });
    d.objects_.insert(at, o);
    if (o.id >= d.nextId_) d.nextId_ = o.id + 1;
    touchObjects();
}

bool MapDocument::Writer::erase(std::uint32_t id) {
    for (auto it = d.objects_.begin(); it != d.objects_.end(); ++it)
        if (it->id == id) {
            d.objects_.erase(it);
            touchObjects();
            return true;
        }
    return false;
}

DocumentMeta metaOf(const MapDocument& d) {
    DocumentMeta m;
    m.kind = d.kind();
    m.mis = d.mission();
    m.ini = d.ini();
    m.hadIni = d.hasIni();
    for (int l = 0; l < kTextLanguages; ++l) m.overlays[std::size_t(l)] = d.overlay(l);
    return m;
}

}  // namespace d2k::editor
