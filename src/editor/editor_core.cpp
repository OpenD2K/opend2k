#include "editor/editor_core.hpp"
#include "game/start_kit.hpp"

#include "editor/decorations.hpp"

#include "mapgen/mapgen.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <queue>

namespace d2k::editor {

namespace {
struct ToolDef {
    ToolId id;
    const char* label;
    Symbol sym;
    const char* key;
};
constexpr ToolDef kTools[] = {
    {ToolId::Paint, "Paint", kSymPaint, "B"},         {ToolId::Spice, "Spice", kSymSpice, "K"},
    {ToolId::Pieces, "Pieces", kSymPieces, "P"},      {ToolId::Tiles, "Tiles", kSymTiles, "T"},
    {ToolId::Fill, "Fill", kSymFill, "G"},            {ToolId::Eraser, "Eraser", kSymEraser, "E"},
    {ToolId::Eyedropper, "Eyedropper", kSymEyedropper, "I"}, {ToolId::Select, "Select", kSymSelect, "M"},
    {ToolId::Start, "Start position", kSymStart, "A"}, {ToolId::Worm, "Worm spot", kSymWorm, "W"},
    {ToolId::Bloom, "Spice bloom", kSymBloom, "O"},   {ToolId::Unit, "Units", kSymUnit, "U"},
    {ToolId::Building, "Buildings", kSymBuilding, "N"},
    {ToolId::Decoration, "Decorations", kSymPieces, "D"},
};
const char* const kBloomKinds[] = {"5 regrowths", "10 regrowths", "25 regrowths", "50 regrowths", "Unlimited"};
const char* const kHouses[] = {"Atreides", "Harkonnen", "Ordos", "Emperor", "Fremen", "Smugglers", "Mercenaries", "Sandworm"};
// Palette group ids.
constexpr ItemId kPalGround = 1, kPalPieces = 2, kPalTiles = 10, kPalMarkers = 20, kPalUnits = 21, kPalBuildings = 22, kPalKits = 23;
constexpr ItemId kPalDecorations = 24;  // decoration props (editor/decorations.hpp; 23 is the start kits)
ItemId palItem(ItemId group, int index) { return (group << 16) | ItemId(index & 0xffff); }
const char* const kBrowserGroups[kBrowserGroupCount] = {"User maps", "Skirmish maps", "Atreides campaign", "Harkonnen campaign",
                                                        "Ordos campaign", "Community campaigns", "Community missions", "OpenD2K missions"};
const char* const kAnchors[] = {"Top left", "Top", "Top right", "Left", "Centre", "Right", "Bottom left", "Bottom", "Bottom right"};
std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::vector<std::string> presetChoices(int maxSide) {
    std::vector<std::string> out{"Custom"};
    for (int p : EditorCore::kSizePresets)
        if (p > 0 && p <= maxSide) out.push_back(std::to_string(p) + " x " + std::to_string(p));
    return out;
}
int presetIndex(int w, int h, int maxSide) {
    int i = 0;
    for (int p : EditorCore::kSizePresets)
        if (p > 0 && p <= maxSide) {
            ++i;
            if (w == p && h == p) return i;
        }
    return 0;
}
int presetSide(int index, int maxSide) {
    int i = 0;
    for (int p : EditorCore::kSizePresets)
        if (p > 0 && p <= maxSide && ++i == index) return p;
    return 0;
}
std::pair<int, int> footprintOf(const void* ctx, const MapObject& o) { return static_cast<const EditorCore*>(ctx)->footprint(o); }

// The document's terrain through an EditCommand (the composer's view of it).
class CmdTarget final : public ComposeTarget {
public:
    CmdTarget(MapDocument& d, EditCommand& c) : d_(d), c_(c) {}
    int width() const override { return d_.width(); }
    int height() const override { return d_.height(); }
    std::uint16_t tile(int x, int y) const override {
        return d_.cell(std::clamp(x, 0, d_.width() - 1), std::clamp(y, 0, d_.height() - 1)).tile;
    }
    void setTile(int x, int y, std::uint16_t t) override {
        CellData cd = d_.cell(x, y);
        cd.tile = t;
        c_.setCell(d_, x, y, cd);
    }

private:
    MapDocument& d_;
    EditCommand& c_;
};
}  // namespace

EditorCore::EditorCore() = default;

void EditorCore::setServices(EditorServices s) {
    svc_ = std::move(s);
    kitPreview_ = {};
    if (svc_.kit) paintGroup_ = std::min<int>(paintGroup_, std::max<int>(0, int(svc_.kit->paintGroups().size()) - 1));
}

void EditorCore::setDocument(MapDocument d) {
    doc_ = std::move(d);
    kitChoice_ = kitArmy_ = 0;
    kitSide_ = readBasicMission(doc_).playerSide;
    kitPreview_ = {};
    history_.clear();
    selection_.reset();
    selectedObject_.reset();
    pasting_ = false;
    stroking_ = false;
    scriptSel_ = 0;
    pick_ = Pick::None;
    pickDrag_ = false;
    validationStale_ = true;
    dirtyAll();
    revalidate();
}

void EditorCore::dirtyAll() {
    dirty_ = {0, 0, doc_.width(), doc_.height()};
    objectsDirty_ = true;
}

CellRect EditorCore::takeDirty() {
    const CellRect r = dirty_;
    dirty_ = {};
    return r;
}

bool EditorCore::takeObjectsDirty() {
    const bool b = objectsDirty_;
    objectsDirty_ = false;
    return b;
}

void EditorCore::revalidate(bool full) {
    if (!hasDocument() || !svc_.kit) return;
    ValidationInput in;
    in.doc = &doc_;
    in.kit = svc_.kit;
    in.specials = svc_.specials;
    in.templates = svc_.templates;
    in.maxSide = svc_.maxSide;
    validation_ = validate(in, full);
    // The generator's playability check (mapgen::check, docs/map-generator.md): its problems as warnings, its numbers
    // as a note. Only with the attribute table of the document's tileset.
    if (full && svc_.attributes && svc_.specials) {
        mapgen::Tileset ts = mapgen::Tileset::Bgbs;
        mapgen::tilesetByName(doc_.tileset(), ts);
        const mapgen::Report rep = mapgen::check(exportMapFile(doc_, *svc_.specials), *svc_.attributes, ts);
        for (const std::string& p : rep.problems) {
            validation_.issues.push_back({Issue::Warning, "Playability check: %s", {p}, false});
            ++validation_.warnings;
        }
        auto pct = [](int pm) { return std::to_string(pm / 10) + "." + std::to_string(pm % 10); };
        validation_.issues.push_back({Issue::Note, "Playability check: %s% buildable, %s% spice, %s starts.",
                                      {pct(rep.buildablePct10), pct(rep.spicePct10), std::to_string(rep.sites.size())}, false});
    }
    validationStale_ = false;
}

int EditorCore::sideHouse(int side) const { return doc_.hasMissionFile() ? doc_.mission().house(side) & 7 : side & 7; }

std::pair<int, int> EditorCore::footprint(const MapObject& o) const {
    if (o.kind != ObjectKind::Building || !svc_.templates) return {1, 1};
    const int side = o.owner.kind == Owner::Side ? o.owner.index & 7 : 0;
    int t = o.flags & object_flags::kExplicitType ? o.type : o.type < formats::kMaxBuildingTypes ? svc_.templates->buildingHouseVersion[o.type][sideHouse(side)] : -1;
    if (t < 0 || t >= formats::kMaxBuildingTypes) return {1, 1};
    const std::uint32_t m = svc_.templates->bin.buildings[t].tilesOccupiedAll;
    int w = 1, h = 1;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            if (m & (1u << (y * 4 + x))) w = std::max(w, x + 1), h = std::max(h, y + 1);
    return {w, h};
}

std::string EditorCore::objectName(const MapObject& o) const {
    if (!svc_.templates) return {};
    const auto& T = *svc_.templates;
    const int side = o.owner.kind == Owner::Side ? o.owner.index & 7 : 0;
    if (o.kind == ObjectKind::Unit || o.kind == ObjectKind::WormSpot) {
        const int t = o.flags & object_flags::kExplicitType ? o.type : o.type < formats::kMaxUnitTypes ? T.unitHouseVersion[o.type][sideHouse(side)] : -1;
        if (t >= 0 && t < formats::kMaxUnitTypes) return T.bin.unitNames[t];
        return o.type < formats::kMaxUnitTypes ? std::string(T.bin.unitGroupNames[o.type]) : std::string();
    }
    if (o.kind == ObjectKind::Building) {
        const int t = o.flags & object_flags::kExplicitType ? o.type : o.type < formats::kMaxBuildingTypes ? T.buildingHouseVersion[o.type][sideHouse(side)] : -1;
        if (t >= 0 && t < formats::kMaxBuildingTypes) return T.bin.buildingNames[t];
        return o.type < formats::kMaxBuildingTypes ? std::string(T.bin.buildingGroupNames[o.type]) : std::string();
    }
    return {};
}

// ---- symmetry -----------------------------------------------------------------------------------------------

int EditorCore::imageCount() const {
    switch (sym_) {
    case Symmetry::Off: return 1;
    case Symmetry::MirrorBoth: return 4;
    default: return 2;
    }
}

std::pair<int, int> EditorCore::imageOf(int x, int y, int which) const {
    const int W = doc_.width(), H = doc_.height();
    const bool mx = (sym_ == Symmetry::MirrorLeftRight && which == 1) || (sym_ == Symmetry::MirrorBoth && (which == 1 || which == 3)) ||
                    (sym_ == Symmetry::HalfTurn && which == 1);
    const bool my = (sym_ == Symmetry::MirrorTopBottom && which == 1) || (sym_ == Symmetry::MirrorBoth && (which == 2 || which == 3)) ||
                    (sym_ == Symmetry::HalfTurn && which == 1);
    return {mx ? W - 1 - x : x, my ? H - 1 - y : y};
}

std::vector<std::pair<int, int>> EditorCore::images(int x, int y) const {
    std::vector<std::pair<int, int>> out;
    for (int i = 0; i < imageCount(); ++i) {
        const auto p = imageOf(x, y, i);
        if (std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
    }
    return out;
}

MapObject EditorCore::mirrored(const MapObject& o, int which) const {
    MapObject m = o;
    const auto [fw, fh] = footprint(o);
    const auto a = imageOf(o.x, o.y, which);
    const auto b = imageOf(o.x + fw - 1, o.y + fh - 1, which);
    m.x = std::min(a.first, b.first);
    m.y = std::min(a.second, b.second);
    const bool mx = a.first != o.x || (fw == 1 && imageOf(0, 0, which).first != 0);
    const bool my = a.second != o.y || (fh == 1 && imageOf(0, 0, which).second != 0);
    // Facings 0..7 clockwise from north: a mirror left-right is 8 - f, top-bottom 4 - f.
    int f = o.facing & 7;
    if (mx) f = (8 - f) & 7;
    if (my) f = (12 - f) & 7;
    m.facing = std::uint8_t(f);
    m.id = 0;
    m.rawSpecial = 0;
    return m;
}

// ---- tools --------------------------------------------------------------------------------------------------

void EditorCore::selectTool(ToolId t) {
    if (history_.inStroke()) history_.endStroke();
    tool_ = t;
    kitChoice_ = 0;
    kitPreview_ = {};
    pasting_ = false;
    if (t == ToolId::Unit || t == ToolId::Building || t == ToolId::Start || t == ToolId::Worm || t == ToolId::Bloom) paletteTab_ = 1;
    else if (t != ToolId::Select && t != ToolId::Eyedropper) paletteTab_ = 0;
}

std::vector<std::pair<int, int>> EditorCore::brushCells(int x, int y) const {
    std::vector<std::pair<int, int>> out;
    const int n = std::max(1, brush_), o = (n - 1) / 2;
    for (int dy = 0; dy < n; ++dy)
        for (int dx = 0; dx < n; ++dx)
            if (doc_.inside(x - o + dx, y - o + dy)) out.push_back({x - o + dx, y - o + dy});
    return out;
}

CellRect EditorCore::hoverRect() const {
    if (hoverX_ < 0) return {};
    switch (tool_) {
    case ToolId::Paint:
    case ToolId::Spice:
    case ToolId::Eraser: {
        const int n = std::max(1, brush_), o = (n - 1) / 2;
        return {hoverX_ - o, hoverY_ - o, n, n};
    }
    case ToolId::Pieces:
        if (svc_.kit && piece_ >= 0 && piece_ < int(svc_.kit->pieces().size()))
            return {hoverX_, hoverY_, svc_.kit->pieces()[std::size_t(piece_)].w, svc_.kit->pieces()[std::size_t(piece_)].h};
        return {hoverX_, hoverY_, 1, 1};
    case ToolId::Tiles: return {hoverX_, hoverY_, stampW_, stampH_};
    case ToolId::Building: {
        MapObject o;
        o.kind = ObjectKind::Building;
        o.owner = {Owner::Side, std::uint8_t(side_)};
        o.type = std::uint16_t(std::max(0, buildingGroup_));
        const auto [w, h] = footprint(o);
        return {hoverX_, hoverY_, w, h};
    }
    case ToolId::Select:
        if (pasting_) return {hoverX_, hoverY_, clipboard_.w, clipboard_.h};
        return {hoverX_, hoverY_, 1, 1};
    default: return {hoverX_, hoverY_, 1, 1};
    }
}

void EditorCore::paintCells(EditCommand& c, const std::vector<std::pair<int, int>>& cells, TerrainClass cls) {
    if (!svc_.kit) return;
    CmdTarget t(doc_, c);
    paintClass(t, *svc_.kit, cells, cls, std::uint32_t(strokeSeed_), overwrite_);
    // Spice belongs on sand: painting rock or dunes takes it away.
    if (cls != TerrainClass::Sand)
        for (const auto& [x, y] : cells)
            if (doc_.inside(x, y) && doc_.cell(x, y).spice) {
                CellData cd = doc_.cell(x, y);
                if (!svc_.kit->sand(cd.tile)) cd.spice = 0, c.setCell(doc_, x, y, cd);
            }
}

bool EditorCore::paintArea(const std::vector<std::pair<int, int>>& cells, TerrainClass cls, bool overwrite) {
    if (!svc_.kit || !hasDocument()) return false;
    if (history_.inStroke()) history_.endStroke();
    std::vector<std::pair<int, int>> all;
    all.reserve(cells.size() * std::size_t(imageCount()));
    for (const auto& [x, y] : cells)
        for (const auto& p : images(x, y)) all.push_back(p);
    std::sort(all.begin(), all.end());
    all.erase(std::unique(all.begin(), all.end()), all.end());
    strokeSeed_ = int(++seedCounter_);
    EditCommand& c = history_.beginStroke("Paint");
    const bool ow = overwrite_;
    overwrite_ = overwrite;
    paintCells(c, all, cls);
    overwrite_ = ow;
    dirty_ = dirty_.unite(c.touched());
    const bool changed = !c.emptyChange();
    history_.endStroke();
    objectsDirty_ = validationStale_ = true;
    return changed;
}

void EditorCore::placeObject(EditCommand& c, MapObject o) {
    if (!doc_.inside(o.x, o.y)) return;
    if (const MapObject* old = doc_.objectAt(o.x, o.y)) c.removeObject(doc_, old->id);
    // An anchor cell holds no spice of its own (a special value is one value).
    CellData cd = doc_.cell(o.x, o.y);
    if (cd.spice) cd.spice = 0, c.setCell(doc_, o.x, o.y, cd);
    c.addObject(doc_, o);
}

void EditorCore::removeObjectAt(EditCommand& c, int x, int y) {
    if (const MapObject* o = doc_.objectAt(x, y)) c.removeObject(doc_, o->id);
}

void EditorCore::strokeAt(int x, int y, bool first) {
    if (!doc_.inside(x, y)) return;
    EditCommand* c = history_.stroke();
    if (!c) return;
    switch (tool_) {
    case ToolId::Paint: {
        if (!svc_.kit || paintGroup_ < 0 || paintGroup_ >= int(svc_.kit->paintGroups().size())) return;
        const TerrainClass cls = svc_.kit->paintGroups()[std::size_t(paintGroup_)].cls;
        std::vector<std::pair<int, int>> cells;
        for (const auto& [bx, by] : brushCells(x, y))
            for (const auto& p : images(bx, by)) cells.push_back(p);
        paintCells(*c, cells, cls);
        break;
    }
    case ToolId::Spice:
        for (const auto& [bx, by] : brushCells(x, y))
            for (const auto& [ix, iy] : images(bx, by)) {
                CellData cd = doc_.cell(ix, iy);
                if (spiceKind_ != 0 && svc_.kit && !svc_.kit->sand(cd.tile)) continue;  // spice lies on sand
                if (spiceKind_ != 0 && doc_.objectAt(ix, iy)) continue;
                cd.spice = std::uint8_t(spiceKind_);
                c->setCell(doc_, ix, iy, cd);
            }
        break;
    case ToolId::Eraser:
        for (const auto& [bx, by] : brushCells(x, y))
            for (const auto& [ix, iy] : images(bx, by)) {
                if (eraseObjects_) removeObjectAt(*c, ix, iy);
                CellData cd = doc_.cell(ix, iy);
                if (eraseSpice_) cd.spice = 0;
                c->setCell(doc_, ix, iy, cd);
                if (eraseTerrain_ && svc_.kit) {
                    std::vector<std::pair<int, int>> one{{ix, iy}};
                    const bool ow = overwrite_;
                    overwrite_ = true;
                    paintCells(*c, one, TerrainClass::Sand);
                    overwrite_ = ow;
                }
            }
        break;
    case ToolId::Pieces: {
        if (!first || !svc_.kit || piece_ < 0 || piece_ >= int(svc_.kit->pieces().size())) return;
        for (int i = 0; i < imageCount(); ++i) {
            int pi = piece_;
            const Piece* p = &svc_.kit->pieces()[std::size_t(pi)];
            int ax = x, ay = y;
            if (i > 0) {
                const auto a = imageOf(x, y, i), b = imageOf(x + p->w - 1, y + p->h - 1, i);
                const bool mx = a.first != x || b.first != x + p->w - 1, my = a.second != y || b.second != y + p->h - 1;
                pi = svc_.kit->partner(piece_, mx, my);
                if (pi < 0) continue;  // no piece faces the other way: not repeated (spec 6.5)
                p = &svc_.kit->pieces()[std::size_t(pi)];
                ax = std::min(a.first, b.first);
                ay = std::min(a.second, b.second);
            }
            for (int r = 0; r < p->h; ++r)
                for (int q = 0; q < p->w; ++q)
                    if (doc_.inside(ax + q, ay + r)) {
                        CellData cd = doc_.cell(ax + q, ay + r);
                        cd.tile = std::uint16_t((cd.tile & 0xF000) | p->tiles[std::size_t(r * p->w + q)]);
                        cd.spice = 0;
                        c->setCell(doc_, ax + q, ay + r, cd);
                    }
        }
        break;
    }
    case ToolId::Tiles:
        // Raw tile stamps are not repeated by symmetry (the tool says so).
        for (int r = 0; r < stampH_; ++r)
            for (int q = 0; q < stampW_; ++q)
                if (doc_.inside(x + q, y + r)) {
                    CellData cd = doc_.cell(x + q, y + r);
                    cd.tile = std::uint16_t((cd.tile & 0xF000) | (stampTile_ + r * 20 + q));
                    c->setCell(doc_, x + q, y + r, cd);
                }
        break;
    case ToolId::Start:
    case ToolId::Worm:
    case ToolId::Bloom:
    case ToolId::Unit:
    case ToolId::Building: {
        if (!first) return;
        MapObject o;
        o.x = x;
        o.y = y;
        o.facing = std::uint8_t(facing_);
        if (tool_ == ToolId::Start) {
            int n = 0;
            for (const MapObject& e : doc_.objects()) n += e.kind == ObjectKind::Start;
            if (n + imageCount() > 8 && !(doc_.objectAt(x, y) && doc_.objectAt(x, y)->kind == ObjectKind::Start)) {
                message_ = "At most 8 start positions.";
                return;
            }
            o.kind = ObjectKind::Start;
        } else if (tool_ == ToolId::Worm) {
            o.kind = ObjectKind::WormSpot;
            o.owner = {Owner::Side, 7};
            if (svc_.specials)
                for (int g = 0; g < 256; ++g)
                    if (svc_.specials->wormGroup[std::size_t(g)]) {
                        o.type = std::uint16_t(g);
                        break;
                    }
            if (svc_.specials) {
                // The side of the table's first sandworm entry (the original's special 20).
                const auto& e = svc_.specials->tileData[20];
                if (e.type == formats::SpecialType::Unit && e.side < 8) o.owner.index = e.side, o.type = e.index;
            }
        } else if (tool_ == ToolId::Bloom) {
            o.kind = ObjectKind::Bloom;
            o.type = std::uint16_t(bloomKind_);
        } else {
            const int g = tool_ == ToolId::Unit ? unitGroup_ : buildingGroup_;
            if (g < 0) {
                message_ = "Pick a type in the palette first.";
                return;
            }
            o.kind = tool_ == ToolId::Unit ? ObjectKind::Unit : ObjectKind::Building;
            o.owner = {Owner::Side, std::uint8_t(side_)};
            o.type = std::uint16_t(g);
            if (tool_ == ToolId::Building) o.facing = 0;
        }
        for (int i = 0; i < imageCount(); ++i) {
            MapObject m = i == 0 ? o : mirrored(o, i);
            if (!doc_.inside(m.x, m.y)) continue;
            if (i > 0 && m.x == o.x && m.y == o.y) continue;
            placeObject(*c, m);
        }
        break;
    }
    default: break;
    }
}

void EditorCore::fill(int x, int y) {
    if (!doc_.inside(x, y) || !svc_.kit) return;
    const TerrainClass from = svc_.kit->classOf(doc_.cell(x, y).tile);
    std::vector<std::uint8_t> seen(std::size_t(doc_.width()) * std::size_t(doc_.height()), 0);
    std::vector<std::pair<int, int>> area;
    std::queue<std::pair<int, int>> q;
    q.push({x, y});
    seen[std::size_t(y) * std::size_t(doc_.width()) + std::size_t(x)] = 1;
    while (!q.empty()) {
        auto [cx, cy] = q.front();
        q.pop();
        area.push_back({cx, cy});
        static const int dd[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const auto& s : dd) {
            const int nx = cx + s[0], ny = cy + s[1];
            if (!doc_.inside(nx, ny)) continue;
            std::uint8_t& v = seen[std::size_t(ny) * std::size_t(doc_.width()) + std::size_t(nx)];
            if (v || svc_.kit->classOf(doc_.cell(nx, ny).tile) != from) continue;
            v = 1;
            q.push({nx, ny});
        }
    }
    EditCommand& c = history_.beginStroke("Fill");
    if (fillWhat_ == 0) {
        if (paintGroup_ >= 0 && paintGroup_ < int(svc_.kit->paintGroups().size()))
            paintCells(c, area, svc_.kit->paintGroups()[std::size_t(paintGroup_)].cls);
    } else {
        for (const auto& [cx, cy] : area) {
            CellData cd = doc_.cell(cx, cy);
            if (!svc_.kit->sand(cd.tile) || doc_.objectAt(cx, cy)) continue;
            cd.spice = std::uint8_t(fillWhat_);
            c.setCell(doc_, cx, cy, cd);
        }
    }
    dirty_ = dirty_.unite(c.touched());
    history_.endStroke();
    validationStale_ = true;
}

void EditorCore::eyedropper(int x, int y) {
    if (!doc_.inside(x, y)) return;
    if (const MapObject* o = doc_.objectAt(x, y)) {
        switch (o->kind) {
        case ObjectKind::Start: selectTool(ToolId::Start); return;
        case ObjectKind::WormSpot: selectTool(ToolId::Worm); return;
        case ObjectKind::Bloom: bloomKind_ = o->type; selectTool(ToolId::Bloom); return;
        case ObjectKind::Unit:
            if (!(o->flags & object_flags::kExplicitType)) unitGroup_ = o->type;
            side_ = o->owner.index;
            selectTool(ToolId::Unit);
            return;
        case ObjectKind::Building:
            if (!(o->flags & object_flags::kExplicitType)) buildingGroup_ = o->type;
            side_ = o->owner.index;
            selectTool(ToolId::Building);
            return;
        default: break;
        }
    }
    const CellData cd = doc_.cell(x, y);
    if (cd.spice) {
        spiceKind_ = cd.spice;
        selectTool(ToolId::Spice);
        return;
    }
    if (svc_.kit) {
        const int g = svc_.kit->paintGroupOf(svc_.kit->classOf(cd.tile));
        if (g >= 0) {
            paintGroup_ = g;
            selectTool(ToolId::Paint);
            return;
        }
    }
    stampTile_ = std::uint16_t(cd.tile & 0x0FFF);
    stampW_ = stampH_ = 1;
    selectTool(ToolId::Tiles);
}

void EditorCore::copySelection(bool cut) {
    if (!selection_) {
        // Nothing selected: the Select tool, and how to use it.
        selectTool(ToolId::Select);
        message_ = "Drag a rectangle over the map, then Ctrl+C (Cmd+C) copies it.";
        return;
    }
    const CellRect r = selection_->clip(doc_.width(), doc_.height());
    if (r.empty()) return;
    clipboard_ = {};
    clipboard_.w = r.w;
    clipboard_.h = r.h;
    clipboard_.tileset = doc_.tileset();
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) {
            clipboard_.cells.push_back(doc_.cell(x, y));
            clipboard_.mask.push_back(1);
        }
    for (const MapObject& o : doc_.objects())
        if (r.contains(o.x, o.y)) {
            MapObject m = o;
            m.x -= r.x;
            m.y -= r.y;
            clipboard_.objects.push_back(m);
        }
    addClip(clipboard_);
    if (cut) deleteSelection();
    message_ = cut ? "Cut" : "Copied";
}

void EditorCore::addClip(Fragment f) {
    Clip c;
    c.id = nextClipId_++;
    c.f = std::move(f);
    // Recent copies first (most recent at the front), then the stamps; at most kClipHistory recent ones.
    clips_.insert(clips_.begin(), std::move(c));
    int recent = 0;
    for (auto it = clips_.begin(); it != clips_.end();)
        if (!it->stamp && ++recent > kClipHistory) it = clips_.erase(it);
        else ++it;
    activeClip_ = clips_.front().id;
}
void EditorCore::setStamps(std::vector<Clip> stamps) {
    clips_.erase(std::remove_if(clips_.begin(), clips_.end(), [](const Clip& c) { return c.stamp; }), clips_.end());
    for (Clip& c : stamps) {
        c.id = nextClipId_++;
        c.stamp = true;
        clips_.push_back(std::move(c));
    }
}
std::vector<Clip> EditorCore::stamps() const {
    std::vector<Clip> out;
    for (const Clip& c : clips_)
        if (c.stamp) out.push_back(c);
    return out;
}
const Clip* EditorCore::clip(std::uint32_t id) const {
    for (const Clip& c : clips_)
        if (c.id == id) return &c;
    return nullptr;
}
bool EditorCore::pasteClip(std::uint32_t id) {
    const Clip* c = clip(id);
    if (!c) return false;
    activeClip_ = id;
    if (!c->f.tileset.empty() && c->f.tileset != doc_.tileset()) {
        message_ = "This part was copied from a map with another tileset: it can only be pasted on that tileset.";
        return false;
    }
    clipboard_ = c->f;
    beginPaste();
    return true;
}
void EditorCore::transformPaste(bool mirror) {
    if (!pasting_ || clipboard_.empty()) return;
    clipboard_ = mirror ? mirrorFragment(clipboard_, &footprintOf, this) : turnFragment(clipboard_, &footprintOf, this);
    message_ = "Turned and mirrored parts paste the ground kinds: borders are drawn again, cliffs are left out.";
}
std::vector<PaletteGroup> EditorCore::clipGroups() const {
    PaletteGroup recent{1, "Recent copies", PaletteGroup::Grid, {}};
    PaletteGroup stampsG{2, "Stamps", PaletteGroup::Grid, {}};
    for (const Clip& c : clips_) {
        PaletteItem it;
        it.id = c.id;
        it.label = c.stamp ? (c.name.empty() ? std::string("Stamp") : c.name) : std::to_string(c.f.w) + " x " + std::to_string(c.f.h);
        it.icon = {IconRef::Picture, kPicClipBase + c.id, 0};
        it.enabled = c.f.tileset.empty() || c.f.tileset == doc_.tileset();
        it.selected = c.id == activeClip_;
        it.note = it.enabled ? std::to_string(c.f.w) + " x " + std::to_string(c.f.h) : c.f.tileset;
        (c.stamp ? stampsG : recent).items.push_back(std::move(it));
    }
    return {recent, stampsG};
}
std::vector<Field> EditorCore::clipFields() const {
    std::vector<Field> out;
    const Clip* c = clip(activeClip_);
    if (!c) return out;
    Field info;
    info.kind = Field::Info;
    info.label = "Copied part";
    info.text = std::to_string(c->f.w) + " x " + std::to_string(c->f.h) + ", " + c->f.tileset;
    out.push_back(info);
    if (!c->f.tileset.empty() && c->f.tileset != doc_.tileset()) {
        Field other;
        other.kind = Field::Info;
        other.label = "Another tileset: paste it on a map of that tileset.";
        out.push_back(other);
    }
    Field name;
    name.kind = Field::Text;
    name.id = kFieldStampName;
    name.label = "Stamp name";
    name.text = c->name;
    name.help = "Typing a name keeps this part as a stamp for all your maps.";
    out.push_back(name);
    Field keep;
    keep.kind = Field::Toggle;
    keep.id = kFieldStampKeep;
    keep.label = "Keep as stamp";
    keep.value = c->stamp;
    keep.lo = 0, keep.hi = 1;
    out.push_back(keep);
    return out;
}

void EditorCore::deleteSelection() {
    if (selectedObject_ && !selection_) {
        EditCommand& c = history_.beginStroke("Delete");
        c.removeObject(doc_, *selectedObject_);
        history_.endStroke();
        selectedObject_.reset();
        objectsDirty_ = true;
        validationStale_ = true;
        return;
    }
    if (!selection_) return;
    const CellRect r = selection_->clip(doc_.width(), doc_.height());
    EditCommand& c = history_.beginStroke("Delete");
    std::vector<std::uint32_t> ids;
    for (const MapObject& o : doc_.objects())
        if (r.contains(o.x, o.y)) ids.push_back(o.id);
    for (std::uint32_t id : ids) c.removeObject(doc_, id);
    std::vector<std::pair<int, int>> cells;
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) {
            CellData cd = doc_.cell(x, y);
            cd.spice = 0;
            c.setCell(doc_, x, y, cd);
            cells.push_back({x, y});
        }
    const bool ow = overwrite_;
    overwrite_ = true;
    paintCells(c, cells, TerrainClass::Sand);
    overwrite_ = ow;
    dirty_ = dirty_.unite(c.touched());
    history_.endStroke();
    objectsDirty_ = true;
    validationStale_ = true;
}

void EditorCore::beginPaste() {
    if (clipboard_.empty()) return;
    tool_ = ToolId::Select;
    pasting_ = true;
    if (!clipboard_.tileset.empty() && clipboard_.tileset != doc_.tileset())
        message_ = "The copied region comes from another tileset: its tiles may look different here.";
}

void EditorCore::placePaste(int x, int y) {
    EditCommand& c = history_.beginStroke("Paste");
    if (clipboard_.byClass && svc_.kit) {
        // A turned / mirrored part: the ground kinds are painted (the composer picks variants and borders), the spice
        // is put back on sand; cliffs and other pieces have no turned art and are left out.
        std::vector<std::pair<int, int>> byCls[3];
        for (int r = 0; r < clipboard_.h; ++r)
            for (int q = 0; q < clipboard_.w; ++q) {
                if (!clipboard_.mask[std::size_t(r * clipboard_.w + q)] || !doc_.inside(x + q, y + r)) continue;
                removeObjectAt(c, x + q, y + r);
                const TerrainClass k = svc_.kit->classOf(clipboard_.cells[std::size_t(r * clipboard_.w + q)].tile);
                const int g = k == TerrainClass::Sand ? 0 : (k == TerrainClass::Rock || k == TerrainClass::RockBorder) ? 1
                            : (k == TerrainClass::Dunes || k == TerrainClass::DuneBorder) ? 2 : -1;
                if (g >= 0) byCls[g].push_back({x + q, y + r});
            }
        paintCells(c, byCls[0], TerrainClass::Sand);
        paintCells(c, byCls[1], TerrainClass::Rock);
        paintCells(c, byCls[2], TerrainClass::Dunes);
        for (int r = 0; r < clipboard_.h; ++r)
            for (int q = 0; q < clipboard_.w; ++q) {
                const CellData& src = clipboard_.cells[std::size_t(r * clipboard_.w + q)];
                if (!src.spice || !clipboard_.mask[std::size_t(r * clipboard_.w + q)] || !doc_.inside(x + q, y + r)) continue;
                CellData cd = doc_.cell(x + q, y + r);
                if (svc_.kit->sand(cd.tile)) cd.spice = src.spice, c.setCell(doc_, x + q, y + r, cd);
            }
    } else
    for (int r = 0; r < clipboard_.h; ++r)
        for (int q = 0; q < clipboard_.w; ++q) {
            if (!clipboard_.mask[std::size_t(r * clipboard_.w + q)] || !doc_.inside(x + q, y + r)) continue;
            removeObjectAt(c, x + q, y + r);
            c.setCell(doc_, x + q, y + r, clipboard_.cells[std::size_t(r * clipboard_.w + q)]);
        }
    for (MapObject o : clipboard_.objects) {
        o.x += x;
        o.y += y;
        o.id = 0;
        if (doc_.inside(o.x, o.y)) placeObject(c, o);
    }
    dirty_ = dirty_.unite(c.touched());
    history_.endStroke();
    pasting_ = false;
    objectsDirty_ = true;
    validationStale_ = true;
    selection_ = CellRect{x, y, clipboard_.w, clipboard_.h};
}

void EditorCore::pointer(const PointerEvent& e) {
    if (!hasDocument() || dialog_ != Dialog::None) return;
    hoverX_ = e.cellX;
    hoverY_ = e.cellY;
    if (pickPointer(e)) return;  // the Mission tab picks a place for a record
    const bool inside = doc_.inside(e.cellX, e.cellY);
    if (e.phase == PointerEvent::Cancel) {
        if (history_.inStroke()) {
            history_.cancelStroke(doc_);
            dirty_ = dirty_.unite(history_.lastTouched());
            objectsDirty_ = true;
        }
        stroking_ = false;
        rectSelecting_ = dragObject_ = false;
        pasting_ = false;
        return;
    }
    if (e.phase == PointerEvent::Down && e.alt && inside) {  // Alt + click: the eyedropper in any tool
        eyedropper(e.cellX, e.cellY);
        return;
    }
    if (stampingKit()) {
        // One flag, one side, one history step. Recheck on click even if a
        // previous hover was valid. A drag cannot consume the next flag.
        if (e.phase == PointerEvent::Down && e.button == 3) {
            selectTool(ToolId::Start);
        } else if (e.phase == PointerEvent::Hover || (e.phase == PointerEvent::Down && e.button == 1)) {
            const auto* flag = inside ? doc_.objectAt(e.cellX, e.cellY) : nullptr;
            if (e.flagRadius > .5f && (!flag || flag->kind != ObjectKind::Start)) {
                // In the fitted view each flag can be smaller than its
                // badge. If two badges overlap, choose the nearer flag.
                float best = 2 * e.flagRadius * e.flagRadius + 1;
                for (const auto& o : doc_.objects()) {
                    if (o.kind != ObjectKind::Start) continue;
                    const float dx = float(o.x - e.cellX) + .5f - e.subX, dy = float(o.y - e.cellY) + .5f - e.subY;
                    if (std::abs(dx) > e.flagRadius || std::abs(dy) > e.flagRadius || dx * dx + dy * dy >= best) continue;
                    flag = &o;
                    best = dx * dx + dy * dy;
                }
            }
            if (!flag || flag->kind != ObjectKind::Start) kitPreview_ = {};
            else {
                hoverX_ = flag->x;
                hoverY_ = flag->y;
                if (e.phase == PointerEvent::Down || kitPreview_.flag != flag->id)
                    kitPreview_ = planMissionKit(doc_, svc_, hoverX_, hoverY_, kitSide_, kitChoice_ - 1, kitArmy_);
            }
            if (e.phase == PointerEvent::Down && kitPreview_.valid()) {
                applyMissionKit(doc_, history_, kitPreview_);
                kitPreview_ = {};
                selectedObject_.reset();
                selection_.reset();
                objectsDirty_ = validationStale_ = true;
            }
        }
        return;
    }
    // The secondary button removes the object under the pointer in the object tools.
    if (e.phase == PointerEvent::Down && e.button == 3 && inside &&
        (tool_ == ToolId::Start || tool_ == ToolId::Worm || tool_ == ToolId::Bloom || tool_ == ToolId::Unit || tool_ == ToolId::Building)) {
        if (doc_.objectAt(e.cellX, e.cellY)) {
            EditCommand& c = history_.beginStroke("Delete");
            for (const auto& [ix, iy] : images(e.cellX, e.cellY)) removeObjectAt(c, ix, iy);
            history_.endStroke();
            objectsDirty_ = true;
            validationStale_ = true;
        }
        return;
    }
    if (tool_ == ToolId::Decoration) {
        decorationPointer(e, inside);
        return;
    }
    if (e.button != 1) return;
    switch (tool_) {
    case ToolId::Eyedropper:
        if (e.phase == PointerEvent::Down) eyedropper(e.cellX, e.cellY);
        return;
    case ToolId::Fill:
        if (e.phase == PointerEvent::Down) fill(e.cellX, e.cellY);
        objectsDirty_ = true;
        return;
    case ToolId::Select:
        if (pasting_) {
            if (e.phase == PointerEvent::Down) placePaste(e.cellX, e.cellY);
            return;
        }
        if (e.phase == PointerEvent::Down) {
            const MapObject* o = inside ? doc_.objectAt(e.cellX, e.cellY) : nullptr;
            if (o) {
                selectedObject_ = o->id;
                selection_.reset();
                dragObject_ = true;
                history_.beginStroke("Move");
            } else {
                selectedObject_.reset();
                rectSelecting_ = true;
                selX0_ = std::clamp(e.cellX, 0, doc_.width() - 1);
                selY0_ = std::clamp(e.cellY, 0, doc_.height() - 1);
                selection_ = CellRect{selX0_, selY0_, 1, 1};
            }
        } else if (e.phase == PointerEvent::Drag) {
            if (rectSelecting_) {
                const int x1 = std::clamp(e.cellX, 0, doc_.width() - 1), y1 = std::clamp(e.cellY, 0, doc_.height() - 1);
                selection_ = CellRect{std::min(selX0_, x1), std::min(selY0_, y1), std::abs(x1 - selX0_) + 1, std::abs(y1 - selY0_) + 1};
            } else if (dragObject_ && selectedObject_ && inside) {
                const MapObject* o = doc_.object(*selectedObject_);
                if (o && (o->x != e.cellX || o->y != e.cellY) && !doc_.objectAt(e.cellX, e.cellY)) {
                    MapObject m = *o;
                    m.x = e.cellX;
                    m.y = e.cellY;
                    // Undo and Redo end the Move stroke while the button is still down.
                    EditCommand* c = history_.stroke();
                    if (!c) return;
                    CellData cd = doc_.cell(m.x, m.y);
                    if (cd.spice) cd.spice = 0, c->setCell(doc_, m.x, m.y, cd);
                    c->changeObject(doc_, m);
                    objectsDirty_ = true;
                }
            }
        } else if (e.phase == PointerEvent::Up) {
            if (dragObject_) history_.endStroke(), validationStale_ = true;
            rectSelecting_ = dragObject_ = false;
        }
        return;
    default: break;
    }
    if (e.phase == PointerEvent::Down && inside) {
        stroking_ = true;
        strokeSeed_ = int(++seedCounter_);
        const char* label = "Paint";
        for (const ToolDef& t : kTools)
            if (t.id == tool_) label = t.label;
        history_.beginStroke(label);
        strokeAt(e.cellX, e.cellY, true);
    } else if (e.phase == PointerEvent::Drag && stroking_) {
        strokeAt(e.cellX, e.cellY, false);
    } else if (e.phase == PointerEvent::Up && stroking_) {
        stroking_ = false;
        if (EditCommand* c = history_.stroke()) dirty_ = dirty_.unite(c->touched());
        history_.endStroke();
        validationStale_ = true;
        objectsDirty_ = true;
    }
    if (EditCommand* c = history_.stroke()) dirty_ = dirty_.unite(c->touched()), objectsDirty_ = true;
}

bool EditorCore::key(const KeyEvent& k) {
    if (k.code == KeyEvent::Escape && pick_ != Pick::None) {
        pick_ = Pick::None;
        pickDrag_ = false;
        return true;
    }
    if (k.code == KeyEvent::Escape) {
        if (dialog_ != Dialog::None) {
            closeDialog();
            return true;
        }
        if (history_.inStroke()) {
            pointer({PointerEvent::Cancel, hoverX_, hoverY_});
            return true;
        }
        if (pasting_ || selection_ || selectedObject_) {
            pasting_ = false;
            selection_.reset();
            selectedObject_.reset();
            return true;
        }
        return false;
    }
    if (dialog_ != Dialog::None) return false;
    if (k.code == KeyEvent::Delete) {
        deleteSelection();
        return true;
    }
    if (k.code == KeyEvent::Enter && pasting_ && hoverX_ >= 0) {
        placePaste(hoverX_, hoverY_);
        return true;
    }
    if (k.code != KeyEvent::Char) return false;
    if (pasting_ && !k.ctrl && (k.ch == 'r' || k.ch == 'f')) {  // turn / mirror the part being pasted
        transformPaste(k.ch == 'f');
        return true;
    }
    if (k.ctrl) {
        switch (k.ch) {
        case 'z': apply({k.shift ? EditorAction::Redo : EditorAction::Undo}); return true;
        case 'y': apply({EditorAction::Redo}); return true;
        case 'c': apply({EditorAction::Copy}); return true;
        case 'x': apply({EditorAction::Cut}); return true;
        case 'v': apply({EditorAction::Paste}); return true;
        case 's': apply({k.shift ? EditorAction::SaveCopy : EditorAction::Save}); return true;
        case 'n': apply({EditorAction::New}); return true;
        case 'o': apply({EditorAction::Open}); return true;
        default: return false;
        }
    }
    if (k.ch == '[' || k.ch == ']') {
        brush_ = std::clamp(brush_ + (k.ch == ']' ? 1 : -1), 1, 8);
        return true;
    }
    if (k.ch == 'r' && tool_ == ToolId::Decoration && doc_.inside(hoverX_, hoverY_)) {  // turn: the next variant
        EditCommand& c = history_.beginStroke("Turn decoration");
        const bool turned = turnDecorationAt(doc_, c, hoverX_, hoverY_);
        dirty_ = dirty_.unite(c.touched());
        history_.endStroke();
        if (turned) objectsDirty_ = true, validationStale_ = true;
        return true;
    }
    for (const ToolDef& t : kTools)
        if (t.key[0] == char(k.ch - 'a' + 'A') || t.key[0] == k.ch) {
            selectTool(t.id);
            return true;
        }
    return false;
}

void EditorCore::metaChange(const char* label, DocumentMeta after) {
    history_.run(doc_, std::make_unique<MetaCommand>(label, metaOf(doc_), std::move(after)));
    validationStale_ = true;
    objectsDirty_ = true;
}

void EditorCore::setField(ItemId id, int value, const std::string& text) {
    if (id >= kFieldEvType && id < kFieldCondType + 100) {
        scriptField(id, value, text);
        return;
    }
    // The generator's own fields (ids kGeneratorFieldFirst .. kGeneratorFieldLast) go to the generator socket.
    if (id >= kGeneratorFieldFirst && id <= kGeneratorFieldLast) {
        generator.set(id, value, text);
        return;
    }
    switch (id) {
    case kFieldStartKit:
        kitChoice_ = std::clamp(value, 0, game::kStartKitLevels);
        return;
    case kFieldKitSide:
        kitSide_ = std::clamp(value, 0, 7);
        return;
    case kFieldArmy:
        kitArmy_ = std::clamp(value, 0, 10);
        return;
    case kFieldBrush: brush_ = std::clamp(value, 1, 8); return;
    case kFieldSpiceKind: spiceKind_ = std::clamp(value, 0, 2); return;
    case kFieldOverwrite: overwrite_ = value != 0; return;
    case kFieldBloomKind: bloomKind_ = std::clamp(value, 0, 4); return;
    case kFieldSide: side_ = std::clamp(value, 0, 7); return;
    case kFieldFacing: facing_ = value & 7; return;
    case kFieldFillWhat: fillWhat_ = std::clamp(value, 0, 2); return;
    case kFieldEraseTerrain: eraseTerrain_ = value != 0; return;
    case kFieldEraseSpice: eraseSpice_ = value != 0; return;
    case kFieldEraseObjects: eraseObjects_ = value != 0; return;
    case kFieldStampW: stampW_ = std::clamp(value, 1, 8); return;
    case kFieldStampH: stampH_ = std::clamp(value, 1, 8); return;
    case kFieldSymmetry: sym_ = Symmetry(std::clamp(value, 0, 4)); return;
    case kFieldGrid: grid_ = value != 0; return;
    case kFieldPassability: passability_ = value != 0; return;
    case kFieldStartNumbers: startNumbers_ = value != 0; return;
    case kFieldNewWidth: newWidth = std::clamp(value, kNewMin, svc_.maxSide); return;
    case kFieldNewHeight: newHeight = std::clamp(value, kNewMin, svc_.maxSide); return;
    case kFieldNewPreset:
        if (const int p = presetSide(value, svc_.maxSide); p > 0) newWidth = newHeight = p;
        return;
    case kFieldResizeWidth: resizeWidth = std::clamp(value, kNewMin, svc_.maxSide); return;
    case kFieldResizeHeight: resizeHeight = std::clamp(value, kNewMin, svc_.maxSide); return;
    case kFieldResizePreset:
        if (const int p = presetSide(value, svc_.maxSide); p > 0) resizeWidth = resizeHeight = p;
        return;
    case kFieldResizeAnchor: resizeAnchor = std::clamp(value, 0, 8); return;
    case kFieldBrowserSearch: browserSearch(text); return;
    case kFieldStampName:
        for (Clip& c : clips_)
            if (c.id == activeClip_) {
                c.name = text;
                if (!text.empty()) c.stamp = true;
                request_ = {EditorRequest::StampsChanged};
            }
        return;
    case kFieldStampKeep:
        for (Clip& c : clips_)
            if (c.id == activeClip_ && c.stamp != (value != 0)) {
                c.stamp = value != 0;
                if (c.stamp && c.name.empty()) c.name = std::to_string(c.f.w) + " x " + std::to_string(c.f.h);
                request_ = {EditorRequest::StampsChanged};
            }
        return;
    case kFieldNewTileset: newTileset = std::clamp(value, 0, std::max(0, int(svc_.tilesets.size()) - 1)); return;
    case kFieldNewKind: newKind = value != 0; return;
    case kFieldCopyTitle: newTitle = text; return;
    case kFieldTestHouse: testOptions.house = std::clamp(value, 0, 2); return;
    case kFieldTestStart: testOptions.start = std::clamp(value, -1, 7); return;
    case kFieldTestComputers: testOptions.computers = std::clamp(value, 0, 7); return;
    case kFieldTestCredits: testOptions.credits = std::clamp(value, 0, 100000); return;
    case kFieldTestTech: testOptions.tech = std::clamp(value, 1, 9); return;
    case kFieldTestModernAi: testOptions.modernAi = value != 0; return;
    case kFieldTestReveal: testOptions.reveal = value != 0; return;
    case kFieldTestAtCamera: testOptions.atCamera = value != 0; return;
    case kFieldTestSide: testOptions.missionSide = std::clamp(value, -1, 7); return;
    case kFieldTestDifficulty: testOptions.difficulty = std::clamp(value, 0, 2); return;
    default: break;
    }
    // Object properties.
    if (id >= kFieldPropSide && id <= kFieldPropNoHarvester && selectedObject_) {
        const MapObject* o = doc_.object(*selectedObject_);
        if (!o) return;
        MapObject m = *o;
        auto flag = [&](std::uint16_t f) { m.flags = value ? std::uint16_t(m.flags | f) : std::uint16_t(m.flags & ~f); };
        if (id == kFieldPropSide) m.owner = {Owner::Side, std::uint8_t(value & 7)};
        if (id == kFieldPropFacing) m.facing = std::uint8_t(value & 7);
        if (id == kFieldPropStealth) flag(object_flags::kStealth);
        if (id == kFieldPropTagged) flag(object_flags::kTagged);
        if (id == kFieldPropPrimary) flag(object_flags::kPrimary);
        if (id == kFieldPropNoHarvester) flag(object_flags::kNoHarvester);
        if (m == *o) return;
        EditCommand& c = history_.beginStroke("Properties");
        c.changeObject(doc_, m);
        history_.endStroke();
        objectsDirty_ = true;
        validationStale_ = true;
        return;
    }
    // Map settings and the basic mission: one MetaCommand each.
    DocumentMeta meta = metaOf(doc_);
    const int lang = std::clamp(textLanguage, 0, kTextLanguages - 1);
    formats::IniDoc& target = lang == 0 ? meta.ini : meta.overlays[std::size_t(lang)];
    switch (id) {
    case kFieldName:
        target.set("Basic", "Name", text);
        meta.hadIni = true;
        metaChange("Name", std::move(meta));
        return;
    case kFieldAuthor:
        meta.ini.set("Basic", "Author", text);
        meta.hadIni = true;
        metaChange("Author", std::move(meta));
        return;
    case kFieldDescription:
        if (doc_.kind() == MapKind::Mission) target.set("Basic", "Briefing", text);
        else target.set("OpenD2K", "Description", text);
        meta.hadIni = true;
        metaChange("Description", std::move(meta));
        return;
    case kFieldKind:
        meta.kind = value ? MapKind::Mission : MapKind::Skirmish;
        meta.ini.set("OpenD2K", "Kind", value ? "Mission" : "Skirmish");
        meta.hadIni = true;
        metaChange("Map kind", std::move(meta));
        return;
    case kFieldPlayers:
        meta.ini.set("OpenD2K", "Players", std::to_string(std::clamp(value, 2, 8)));
        meta.hadIni = true;
        metaChange("Players", std::move(meta));
        return;
    case kFieldTileset:
        if (value >= 0 && value < int(svc_.tilesets.size()) && !meta.mis.empty()) {
            meta.mis.setTileset(svc_.tilesets[std::size_t(value)]);
            // The attribute table that goes with it (TILEATR1..7 in the order the platform lists them is not known
            // here): the platform passes "NAME:TILEATRn" pairs in `tilesets`.
            const std::string& s = svc_.tilesets[std::size_t(value)];
            if (const auto c = s.find(':'); c != std::string::npos) {
                meta.mis.setTileset(s.substr(0, c));
                meta.mis.setTileAttributes(s.substr(c + 1));
            }
            metaChange("Tileset", std::move(meta));
        }
        return;
    default: break;
    }
    BasicMission bm = readBasicMission(doc_);
    bool basic = true;
    if (id == kFieldPlayerSide) bm.playerSide = value & 7;
    else if (id >= kFieldSideHouse && id < kFieldSideHouse + 8) bm.sides[id - kFieldSideHouse].house = value & 7;
    else if (id >= kFieldSideCredits && id < kFieldSideCredits + 8) bm.sides[id - kFieldSideCredits].credits = std::uint32_t(std::clamp(value, 0, 1000000));
    else if (id >= kFieldSideTech && id < kFieldSideTech + 8) bm.sides[id - kFieldSideTech].tech = std::clamp(value, 1, 9);
    else if (id >= kFieldSideComputer && id < kFieldSideComputer + 8) bm.sides[id - kFieldSideComputer].computer = value != 0;
    else if (id >= kFieldSideTeam && id < kFieldSideTeam + 8) bm.sides[id - kFieldSideTeam].team = std::clamp(value, 0, 4);
    else basic = false;
    if (basic) {
        DocumentMeta after = writeBasicMission(doc_, bm, missionSidesInUse(doc_));
        after.hadIni = true;
        metaChange("Mission", std::move(after));
    }
}

void EditorCore::requestSave(bool copy) {
    revalidate(true);
    if (copy || doc_.provenance().kind != Provenance::UserPackage) {
        if (doc_.provenance().viewOnly) {
            showError(doc_.provenance().viewOnlyReason.empty() ? "This mission cannot be copied yet." : doc_.provenance().viewOnlyReason);
            return;
        }
        if (newTitle.empty()) newTitle = doc_.name().empty() ? doc_.provenance().sourceStem : doc_.name();
        openDialog(Dialog::SaveCopy);
        return;
    }
    request_ = {EditorRequest::Save};
}

void EditorCore::applyResize() {
    const int w = std::clamp(resizeWidth, kNewMin, svc_.maxSide), h = std::clamp(resizeHeight, kNewMin, svc_.maxSide);
    if (w == doc_.width() && h == doc_.height()) return;
    // New cells: the first plain sand tile of the kit (tile 48 is the first sand variant of every original tileset).
    std::uint16_t sand = 48;
    if (svc_.kit && !svc_.kit->sand(sand))
        for (std::uint16_t t = 0; t < 800; ++t)
            if (svc_.kit->sand(t) && svc_.kit->classOf(t) == TerrainClass::Sand) {
                sand = t;
                break;
            }
    int dropped = 0;
    MapDocument after = resizedDocument(doc_, w, h, resizeAnchor, CellData{sand, 0}, &dropped);
    history_.run(doc_, std::make_unique<ReplaceCommand>("Resize", doc_, std::move(after)));
    selection_.reset();
    selectedObject_.reset();
    pasting_ = false;
    dirtyAll();
    objectsDirty_ = true;
    validationStale_ = true;
    message_ = dropped ? "Resized; objects outside the new edges were removed." : "Resized";
}
void EditorCore::browserSearch(const std::string& text) {
    browserSearch_ = text;
    browserSel_ = -1;
    browserPreview_.clear();
}
void EditorCore::showShare(const ShareInfo& info) {
    share_ = info;
    openDialog(Dialog::Share);
}
void EditorCore::tick() {
    if (!generator.available()) return;
    generator.poll();
    if (std::unique_ptr<Command> c = generator.takeResult(doc_)) {
        history_.run(doc_, std::move(c));
        selection_.reset();
        selectedObject_.reset();
        pasting_ = false;
        dirtyAll();
        objectsDirty_ = true;
        validationStale_ = true;
        if (dialog_ == Dialog::Generator) closeDialog();
        message_ = "Generated map: Undo brings the previous map back.";
    }
}
void EditorCore::openDialog(Dialog::Kind k) {
    dialog_ = k;
    if (k == Dialog::Browser) browserSel_ = -1;
}

void EditorCore::showError(const std::string& text) {
    dialogText_ = text;
    dialog_ = Dialog::Error;
}

void EditorCore::apply(const EditorAction& a) {
    kitPreview_ = {};
    switch (a.kind) {
    case EditorAction::Tool:
        if (a.id >= kToolBase && a.id < kToolBase + ItemId(ToolId::kCount)) selectTool(ToolId(a.id - kToolBase));
        return;
    case EditorAction::PaletteTab:
        paletteTab_ = std::clamp(a.value, 0, 3);
        if (paletteTab_ != 3) pick_ = Pick::None;
        return;
    case EditorAction::ScriptRow: selectScriptRow(a.id); return;
    case EditorAction::ScriptButton: scriptButton(a.id); return;
    case EditorAction::PaletteItem: {
        const ItemId group = a.id >> 16;
        const int index = int(a.id & 0xffff);
        if (group == kPalGround) paintGroup_ = index, selectTool(ToolId::Paint);
        else if (group == kPalPieces) piece_ = index, selectTool(ToolId::Pieces);
        else if (group == kPalTiles) stampTile_ = std::uint16_t(index), selectTool(ToolId::Tiles);
        else if (group == kPalMarkers) selectTool(index == 0 ? ToolId::Start : index == 1 ? ToolId::Worm : ToolId::Bloom);
        else if (group == kPalKits && index < game::kStartKitLevels && doc_.kind() == MapKind::Mission) {
            selectTool(ToolId::Start);
            kitChoice_ = index + 1;
        } else if (group == kPalUnits) unitGroup_ = index, selectTool(ToolId::Unit);
        else if (group == kPalBuildings) buildingGroup_ = index, selectTool(ToolId::Building);
        else if (group == kPalDecorations) decorProp_ = index, selectTool(ToolId::Decoration);
        return;
    }
    case EditorAction::FieldChanged:
    case EditorAction::DialogField: setField(a.id, a.value, a.text); return;
    case EditorAction::Language: textLanguage = std::clamp(a.value, 0, kTextLanguages - 1); return;
    case EditorAction::Undo:
        if (history_.undo(doc_)) dirty_ = dirty_.unite(history_.lastTouched()), objectsDirty_ = true, validationStale_ = true;
        if (dirty_.empty() && !history_.lastTouched().empty()) dirty_ = history_.lastTouched();
        if (history_.lastTouched().empty()) dirtyAll();
        return;
    case EditorAction::Redo:
        if (history_.redo(doc_)) dirty_ = dirty_.unite(history_.lastTouched()), objectsDirty_ = true, validationStale_ = true;
        if (history_.lastTouched().empty()) dirtyAll();
        return;
    case EditorAction::Copy: copySelection(false); return;
    case EditorAction::Cut: copySelection(true); return;
    case EditorAction::Paste: beginPaste(); return;
    case EditorAction::Delete: deleteSelection(); return;
    case EditorAction::New:
        if (history_.modified()) {
            pending_ = {EditorRequest::New};
            openDialog(Dialog::Unsaved);
        } else {
            openDialog(Dialog::NewMap);
        }
        return;
    case EditorAction::Open:
        if (history_.modified()) {
            pending_ = {EditorRequest::Open};
            openDialog(Dialog::Unsaved);
        } else {
            request_ = {EditorRequest::Open};
        }
        return;
    case EditorAction::Save: requestSave(false); return;
    case EditorAction::SaveCopy: requestSave(true); return;
    case EditorAction::Close:
        if (history_.modified()) {
            pending_ = {EditorRequest::Close};
            openDialog(Dialog::Unsaved);
        } else {
            request_ = {EditorRequest::Close};
        }
        return;
    case EditorAction::Validate: revalidate(true); return;
    case EditorAction::Test:
        revalidate(true);
        if (validation_.errors > 0) {
            message_ = "Fix the errors in the list before testing.";
            return;
        }
        openDialog(Dialog::TestOptions);
        return;
    case EditorAction::Generate:
        if (!generator.available()) {
            message_ = "The map generator is not part of this build yet.";
            return;
        }
        generatorConfirm_ = false;
        openDialog(Dialog::Generator);
        return;
    case EditorAction::NewSeed: generator.reroll(-1); return;
    case EditorAction::Resize:
        if (!hasDocument()) return;
        resizeWidth = doc_.width();
        resizeHeight = doc_.height();
        openDialog(Dialog::Resize);
        return;
    case EditorAction::Share:
        if (hasDocument()) request_ = {EditorRequest::Share};
        return;
    case EditorAction::Search: browserSearch(a.text); return;
    case EditorAction::AiAssistant: request_ = {EditorRequest::AiAssistant}; return;
    case EditorAction::ClipItem: pasteClip(a.id); return;
    case EditorAction::StampSave:
    case EditorAction::StampRename:
        for (Clip& c : clips_)
            if (c.id == a.id) {
                c.stamp = true;
                c.name = a.text.empty() ? (c.name.empty() ? std::to_string(c.f.w) + " x " + std::to_string(c.f.h) : c.name) : a.text;
                request_ = {EditorRequest::StampsChanged};
            }
        return;
    case EditorAction::StampDelete:
        clips_.erase(std::remove_if(clips_.begin(), clips_.end(), [&](const Clip& c) { return c.id == a.id && c.stamp; }), clips_.end());
        request_ = {EditorRequest::StampsChanged};
        return;
    case EditorAction::ClipRotate: transformPaste(false); return;
    case EditorAction::ClipMirror: transformPaste(true); return;
    case EditorAction::JumpTo: return;  // the platform centres the camera (it owns it)
    case EditorAction::BrowserRow:
        browserSel_ = int(a.id);
        browserPreview_.clear();
        request_ = {EditorRequest::BrowserPreview};
        request_.row = browserSel_;
        return;
    case EditorAction::DialogButton: {
        const Dialog::Kind d = dialog_;
        if (a.id == kBtnCancel) {
            if (d == Dialog::Generator) generator.cancel();
            closeDialog();
            return;
        }
        if (d == Dialog::Unsaved) {
            closeDialog();
            if (a.id == kBtnDiscard) {
                if (pending_.kind == EditorRequest::New) openDialog(Dialog::NewMap);
                else request_ = pending_;
            } else if (a.id == kBtnSaveFirst) {
                pendingAfterSave_ = true;
                requestSave(false);
            }
            return;
        }
        if (d == Dialog::Resize && a.id == kBtnOk) {
            closeDialog();
            applyResize();
            return;
        }
        if (d == Dialog::Share && (a.id == kBtnExport || a.id == kBtnWorkshop)) {
            if (!share_.shareable() || (a.id == kBtnWorkshop && !share_.workshopProblem.empty())) return;
            closeDialog();
            request_ = {a.id == kBtnExport ? EditorRequest::Export : EditorRequest::Workshop};
            return;
        }
        if (d == Dialog::Generator && a.id == kBtnNewSeed) {
            generator.reroll(-1);
            return;
        }
        if (d == Dialog::Generator && a.id == kBtnOk) {
            if (history_.modified() && !generatorConfirm_) {
                generatorConfirm_ = true;  // the dialog now asks; Replace confirms
                return;
            }
            generator.accept(doc_);
            return;  // the dialog stays open (progress) until tick() takes the result
        }
        if (d == Dialog::Generator && a.id == kBtnReplace) {
            generator.accept(doc_);
            return;
        }
        if (d == Dialog::NewMap && a.id == kBtnOk) {
            closeDialog();
            request_ = {EditorRequest::New, newWidth, newHeight,
                        newTileset < int(svc_.tilesets.size()) ? svc_.tilesets[std::size_t(newTileset)] : std::string("BLOXBGBS:TILEATR3"),
                        {}, -1, newKind != 0};
            return;
        }
        if (d == Dialog::SaveCopy && a.id == kBtnOk) {
            closeDialog();
            request_ = {EditorRequest::SaveCopy};
            request_.title = newTitle;
            return;
        }
        if (d == Dialog::Browser && a.id == kBtnOk && browserSel_ >= 0) {
            closeDialog();
            request_ = {EditorRequest::OpenRow};
            request_.row = browserSel_;
            return;
        }
        if (d == Dialog::TestOptions && a.id == kBtnStartTest) {
            closeDialog();
            request_ = {EditorRequest::Test};
            return;
        }
        if (d == Dialog::Recover) {
            closeDialog();
            request_ = {a.id == kBtnRecover ? EditorRequest::Recover : EditorRequest::DiscardRecovery};
            return;
        }
        closeDialog();
        return;
    }
    default: return;
    }
}

// After a save the platform calls markSaved; a pending request (Unsaved -> Save) follows.
// (Handled in model(): nothing here.)

// ---- the model ----------------------------------------------------------------------------------------------

std::vector<Field> EditorCore::mapFields() const {
    std::vector<Field> f;
    const int lang = std::clamp(textLanguage, 0, kTextLanguages - 1);
    auto text = [&](ItemId id, const char* label, Field::Kind k, std::string v) {
        Field x;
        x.kind = k;
        x.id = id;
        x.label = label;
        x.text = std::move(v);
        x.value = lang;
        f.push_back(std::move(x));
    };
    auto num = [&](ItemId id, const char* label, Field::Kind k, int v, int lo, int hi, std::vector<std::string> choices = {}) {
        Field x;
        x.kind = k;
        x.id = id;
        x.label = label;
        x.value = v;
        x.lo = lo;
        x.hi = hi;
        x.choices = std::move(choices);
        f.push_back(std::move(x));
    };
    text(kFieldName, "Name", Field::LocalizedText, doc_.name(lang));
    text(kFieldAuthor, "Author", Field::Text, doc_.author());
    text(kFieldDescription, doc_.kind() == MapKind::Mission ? "Briefing" : "Description", Field::LocalizedText, doc_.description(lang));
    num(kFieldKind, "Map kind", Field::Choice, doc_.kind() == MapKind::Mission ? 1 : 0, 0, 1, {"Skirmish map", "Mission"});
    if (doc_.kind() == MapKind::Skirmish) num(kFieldPlayers, "Recommended players", Field::Int, std::clamp(doc_.players(), 2, 8), 2, 8);
    {
        std::vector<std::string> names;
        int cur = 0;
        for (std::size_t i = 0; i < svc_.tilesets.size(); ++i) {
            const std::string& s = svc_.tilesets[i];
            names.push_back(s.substr(0, s.find(':')));
            std::string a = names.back(), b = doc_.tileset();
            for (char& c : a) c = char(std::toupper((unsigned char)c));
            for (char& c : b) c = char(std::toupper((unsigned char)c));
            if (a == b) cur = int(i);
        }
        num(kFieldTileset, "Tileset", Field::Choice, cur, 0, int(names.size()) - 1, names);
        f.back().enabled = false;  // Change tileset: later (the tiles are pictures of the old one)
    }
    if (doc_.kind() == MapKind::Mission) {
        const BasicMission bm = readBasicMission(doc_);
        num(kFieldPlayerSide, "Player's side", Field::Side, bm.playerSide, 0, 7);
        if (bm.ownScript) {
            Field info;
            info.kind = Field::Info;
            info.label = "Mission script";
            info.text = std::to_string(bm.events) + " / " + std::to_string(bm.conditions) + (bm.extendedScript ? " ext" : "");
            info.help = "The mission's own events: see and edit them in the Mission tab.";
            f.push_back(info);
        }
        const std::uint8_t used = missionSidesInUse(doc_) | std::uint8_t(1u << bm.playerSide);
        std::vector<std::string> houses(std::begin(kHouses), std::end(kHouses));
        for (int s = 0; s < 8; ++s) {
            if (!((used >> s) & 1)) continue;
            const BasicSide& b = bm.sides[std::size_t(s)];
            num(kFieldSideHouse + ItemId(s), "House", Field::Choice, b.house, 0, 7, houses);
            f.back().text = std::to_string(s + 1);
            num(kFieldSideCredits + ItemId(s), "Credits", Field::Int, int(b.credits), 0, 100000);
            f.back().text = std::to_string(s + 1);
            num(kFieldSideTech + ItemId(s), "Tech level", Field::Int, b.tech, 1, 9);
            f.back().text = std::to_string(s + 1);
            num(kFieldSideComputer + ItemId(s), "Computer player", Field::Toggle, b.computer, 0, 1);
            f.back().text = std::to_string(s + 1);
            f.back().enabled = s != bm.playerSide;
            num(kFieldSideTeam + ItemId(s), "Team", Field::Int, b.team, 0, 4);
            f.back().text = std::to_string(s + 1);
        }
    }
    return f;
}

std::vector<PaletteGroup> EditorCore::palette() const {
    std::vector<PaletteGroup> out;
    if (paletteTab_ == 0 && svc_.kit) {
        PaletteGroup ground{kPalGround, "Ground", PaletteGroup::Grid, {}};
        for (std::size_t i = 0; i < svc_.kit->paintGroups().size(); ++i) {
            const PaintGroup& g = svc_.kit->paintGroups()[i];
            ground.items.push_back({palItem(kPalGround, int(i)), g.label, {IconRef::Tile, g.tiles.empty() ? 0u : g.tiles[0], 0}, true,
                                    tool_ == ToolId::Paint && paintGroup_ == int(i), ""});
        }
        out.push_back(std::move(ground));
        for (const PieceGroup& pg : svc_.kit->pieceGroups()) {
            PaletteGroup g{kPalPieces, pg.label, PaletteGroup::Grid, {}};
            for (int pi : pg.pieces) {
                const Piece& p = svc_.kit->pieces()[std::size_t(pi)];
                g.items.push_back({palItem(kPalPieces, pi), std::string(1, p.key), {IconRef::Preset, std::uint32_t(pi), 0}, true,
                                   tool_ == ToolId::Pieces && piece_ == pi, std::to_string(p.w) + " x " + std::to_string(p.h)});
            }
            out.push_back(std::move(g));
        }
        PaletteGroup sheet{kPalTiles, "Tiles", PaletteGroup::Sheet, {}};
        for (int t = 0; t < svc_.kit->tileCount(); ++t)
            sheet.items.push_back({palItem(kPalTiles, t), std::to_string(t), {IconRef::Tile, std::uint32_t(t), 0}, true,
                                   tool_ == ToolId::Tiles && stampTile_ == t, ""});
        out.push_back(std::move(sheet));
    } else if (paletteTab_ == 1) {
        PaletteGroup markers{kPalMarkers, "Markers", PaletteGroup::Grid, {}};
        markers.items.push_back({palItem(kPalMarkers, 0),
                                 "Start position",
                                 {IconRef::Marker, kMarkStart, 0},
                                 true,
                                 tool_ == ToolId::Start && !stampingKit(),
                                 ""});
        markers.items.push_back({palItem(kPalMarkers, 1), "Worm spot", {IconRef::Marker, kMarkWorm, 0}, true, tool_ == ToolId::Worm, ""});
        markers.items.push_back({palItem(kPalMarkers, 2), "Spice bloom", {IconRef::Marker, kMarkBloom, 0}, true, tool_ == ToolId::Bloom, ""});
        out.push_back(std::move(markers));
        if (doc_.kind() == MapKind::Mission) {
            PaletteGroup kits{kPalKits, "Start kit", PaletteGroup::List, {}};
            for (int i = 0; i < game::kStartKitLevels; ++i)
                kits.items.push_back({palItem(kPalKits, i),
                                      game::startKit(i).name,
                                      {IconRef::Symbol, i == 0 ? kSymUnit : kSymBuilding, std::uint32_t(i)},
                                      !doc_.provenance().viewOnly,
                                      stampingKit() && kitChoice_ == i + 1,
                                      ""});
            out.push_back(std::move(kits));
        }
        if (svc_.templates) {
            const auto& T = *svc_.templates;
            const int house = sideHouse(side_);
            const bool mission = doc_.kind() == MapKind::Mission;
            PaletteGroup units{kPalUnits, "Units", PaletteGroup::List, {}};
            for (int g = 0; g < int(T.bin.unitGroupCount) && g < formats::kMaxUnitTypes; ++g) {
                const int t = T.unitHouseVersion[g][house];
                if (t < 0 || (svc_.specials && svc_.specials->wormGroup[std::size_t(g)])) continue;
                units.items.push_back({palItem(kPalUnits, g), T.bin.unitNames[t], {IconRef::Unit, std::uint32_t(t), std::uint32_t(house)}, mission,
                                       tool_ == ToolId::Unit && unitGroup_ == g, ""});
            }
            out.push_back(std::move(units));
            PaletteGroup blds{kPalBuildings, "Buildings", PaletteGroup::List, {}};
            for (int g = 0; g < int(T.bin.buildingGroupCount) && g < formats::kMaxBuildingTypes; ++g) {
                const int t = T.buildingHouseVersion[g][house];
                if (t < 0) continue;
                blds.items.push_back({palItem(kPalBuildings, g), T.bin.buildingNames[t], {IconRef::Building, std::uint32_t(t), std::uint32_t(house)},
                                      mission, tool_ == ToolId::Building && buildingGroup_ == g, ""});
            }
            out.push_back(std::move(blds));
        }
        // Decoration props of the tileset (editor/decorations.hpp): one object each; the icon is its first tile.
        PaletteGroup decor{kPalDecorations, "Decorations", PaletteGroup::List, {}};
        const auto ids = decorationPalette(doc_);
        for (int i = 0; i < int(ids.size()); ++i) {
            const int mi = render::decor::memberFor(doc_.tileset(), ids[std::size_t(i)]);
            const auto& m = render::decor::members()[std::size_t(mi)];
            int first = 0;
            for (int k = 0; k < m.w * m.h; ++k)
                if (m.tiles[k] >= 0) {
                    first = m.tiles[k];
                    break;
                }
            decor.items.push_back({palItem(kPalDecorations, i), ids[std::size_t(i)], {IconRef::Tile, std::uint32_t(first), 0}, true,
                                   tool_ == ToolId::Decoration && decorProp_ == i,
                                   std::to_string(m.w) + " x " + std::to_string(m.h)});
        }
        if (!decor.items.empty()) out.push_back(std::move(decor));
    }
    return out;
}

// Decorations tool: click places the palette's prop (its original tiles, top-left at the pointer), a drag that
// starts on a decoration moves it whole, the secondary button removes the one under the pointer (clean ground), R
// turns it (the next variant). Not repeated by symmetry (the original tiles cannot be mirrored).
void EditorCore::decorationPointer(const PointerEvent& e, bool inside) {
    auto finish = [&](EditCommand& c, bool changed) {
        dirty_ = dirty_.unite(c.touched());
        history_.endStroke();
        if (changed) objectsDirty_ = true, validationStale_ = true;
    };
    if (e.phase == PointerEvent::Down && e.button == 3 && inside) {
        EditCommand& c = history_.beginStroke("Delete decoration");
        finish(c, removeDecorationAt(doc_, c, e.cellX, e.cellY));
        return;
    }
    if (e.button != 1) return;
    if (e.phase == PointerEvent::Down && inside) {
        if (decorationAt(decorations(doc_), e.cellX, e.cellY) >= 0) {
            decorDrag_ = true;
            decorX0_ = e.cellX, decorY0_ = e.cellY;
            return;
        }
        const auto ids = decorationPalette(doc_);
        if (ids.empty()) return;
        EditCommand& c = history_.beginStroke("Decoration");
        finish(c, placeDecoration(doc_, c, ids[std::size_t(std::clamp(decorProp_, 0, int(ids.size()) - 1))], e.cellX, e.cellY));
    } else if (e.phase == PointerEvent::Up && decorDrag_) {
        decorDrag_ = false;
        const int dx = e.cellX - decorX0_, dy = e.cellY - decorY0_;
        if (dx == 0 && dy == 0) return;
        EditCommand& c = history_.beginStroke("Move decoration");
        finish(c, moveDecorationAt(doc_, c, decorX0_, decorY0_, dx, dy));
    }
}

Dialog EditorCore::dialogModel() const {
    Dialog d;
    d.kind = dialog_;
    auto button = [&](ItemId id, const char* label) { d.buttons.push_back({id, label, {}, "", false, true}); };
    auto num = [&](ItemId id, const char* label, Field::Kind k, int v, int lo, int hi, std::vector<std::string> choices = {}) {
        Field x;
        x.kind = k;
        x.id = id;
        x.label = label;
        x.value = v;
        x.lo = lo;
        x.hi = hi;
        x.choices = std::move(choices);
        d.fields.push_back(std::move(x));
    };
    switch (dialog_) {
    case Dialog::None: break;
    case Dialog::NewMap: {
        d.title = "New map";
        d.text = svc_.maxSide > kClassicMax ? "Up to 128 x 128 also opens in Dune 2000 and D2kEditor; larger maps play in OpenD2K only."
                                            : "Up to 128 x 128 also opens in Dune 2000 and D2kEditor.";
        num(kFieldNewPreset, "Size", Field::Choice, presetIndex(newWidth, newHeight, svc_.maxSide), 0, 0, presetChoices(svc_.maxSide));
        num(kFieldNewWidth, "Width", Field::Int, newWidth, kNewMin, svc_.maxSide);
        num(kFieldNewHeight, "Height", Field::Int, newHeight, kNewMin, svc_.maxSide);
        std::vector<std::string> names;
        for (const std::string& s : svc_.tilesets) names.push_back(s.substr(0, s.find(':')));
        num(kFieldNewTileset, "Tileset", Field::Choice, newTileset, 0, int(names.size()) - 1, names);
        num(kFieldNewKind, "Map kind", Field::Choice, newKind, 0, 1, {"Skirmish map", "Mission"});
        button(kBtnOk, "Create");
        button(kBtnCancel, "Cancel");
        break;
    }
    case Dialog::SaveCopy: {
        d.title = "Save a copy";
        d.text = doc_.provenance().foreign() ? "The original stays as it is: the copy goes to your user maps." : "Save under a new name in your user maps.";
        Field t;
        t.kind = Field::Text;
        t.id = kFieldCopyTitle;
        t.label = "Name";
        t.text = newTitle;
        d.fields.push_back(t);
        button(kBtnOk, "Save");
        button(kBtnCancel, "Cancel");
        break;
    }
    case Dialog::Resize: {
        d.title = "Resize map";
        d.text = "Cells outside the new edges are cut off; new cells are sand. Undo brings the old size back.";
        Field now;
        now.kind = Field::Info;
        now.label = "Now";
        now.text = std::to_string(doc_.width()) + " x " + std::to_string(doc_.height());
        d.fields.push_back(now);
        num(kFieldResizePreset, "Size", Field::Choice, presetIndex(resizeWidth, resizeHeight, svc_.maxSide), 0, 0, presetChoices(svc_.maxSide));
        num(kFieldResizeWidth, "Width", Field::Int, resizeWidth, kNewMin, svc_.maxSide);
        num(kFieldResizeHeight, "Height", Field::Int, resizeHeight, kNewMin, svc_.maxSide);
        num(kFieldResizeAnchor, "Keep the map at", Field::Choice, resizeAnchor, 0, 8, {std::begin(kAnchors), std::end(kAnchors)});
        button(kBtnOk, "Resize");
        button(kBtnCancel, "Cancel");
        break;
    }
    case Dialog::Share: {
        d.title = "Share map";
        const ShareInfo& si = share_;
        auto line = [&](const char* label, std::string text = {}) {
            Field f;
            f.kind = Field::Info;
            f.label = label;
            f.text = std::move(text);
            d.fields.push_back(std::move(f));
        };
        if (!si.saved) {
            d.text = "Save the map in your user maps first: only a saved user map can be shared.";
        } else if (si.draft) {
            d.text = "This map is a draft (the check found errors): fix them and save again to share it.";
        } else if (si.nearCopy) {
            d.text = "You changed %s% of this map; change at least %s% to share it.";
            d.textArgs = {std::to_string(si.changedPercent), std::to_string(si.neededPercent)};
            line("Original map", si.original);
        } else {
            d.text = "This map can be shared.";
            if (!si.original.empty()) {
                d.text = "This map can be shared: you changed %s% of the original.";
                d.textArgs = {std::to_string(si.changedPercent)};
            }
        }
        if (si.shareable() && !si.workshopProblem.empty()) {
            d.text = "This map can be shared, but not yet in the workshop. %s";
            d.textArgs = {si.workshopProblem};
        }
        line("In a multiplayer lobby, your shareable user maps are sent to the other players automatically.");
        if (si.onlineWorkshop && si.shareable() && si.workshopProblem.empty()) line("Review the workshop file before publishing or saving a copy.");
        if (si.shareable()) line("Export writes the map's folder (map, mission and texts) to a folder you choose.");
        d.buttons.push_back({kBtnExport, "Export...", {}, "", false, si.shareable()});
        d.buttons.push_back({kBtnWorkshop, si.onlineWorkshop ? "Upload..." : "Save workshop file...", {}, "", false,
                             si.shareable() && si.workshopProblem.empty()});
        button(kBtnCancel, "Close");
        break;
    }
    case Dialog::Unsaved:
        d.title = "Unsaved changes";
        d.text = "Save the changes to this map first?";
        button(kBtnSaveFirst, "Save");
        button(kBtnDiscard, "Discard");
        button(kBtnCancel, "Cancel");
        break;
    case Dialog::Recover:
        d.title = "Recover";
        d.text = "The editor was not closed properly last time. Recover the unsaved map?";
        button(kBtnRecover, "Recover");
        button(kBtnDiscard, "Discard");
        break;
    case Dialog::Browser: {
        d.title = "Open a map";
        d.text = "Maps that are not your own open as a copy: the original files are never changed.";
        d.search = browserSearch_;
        Field search;
        search.kind = Field::Text;
        search.id = kFieldBrowserSearch;
        search.label = "Search";
        search.text = browserSearch_;
        d.fields.push_back(search);
        const std::string q = lower(browserSearch_);
        for (int g = 0; g < kBrowserGroupCount; ++g) {
            PaletteGroup pg{ItemId(g), kBrowserGroups[g], PaletteGroup::List, {}};
            for (std::size_t i = 0; i < browser_.size(); ++i) {
                const BrowserRow& r = browser_[i];
                if (r.group != g) continue;
                if (!q.empty() && lower(r.label).find(q) == std::string::npos && lower(r.detail).find(q) == std::string::npos &&
                    r.search.find(q) == std::string::npos)
                    continue;
                pg.items.push_back({ItemId(i), r.label, {}, true, int(i) == browserSel_, r.viewOnly ? std::string("view only") : r.detail});
            }
            if (!pg.items.empty()) d.lists.push_back(std::move(pg));
        }
        if (browserSel_ >= 0) {
            d.preview = {IconRef::Picture, kPicBrowserPreview, 0};
            d.previewLines = browserPreview_;
        }
        button(kBtnOk, "Open");
        button(kBtnCancel, "Cancel");
        break;
    }
    case Dialog::TestOptions: {
        d.title = "Test the map";
        if (doc_.kind() == MapKind::Skirmish) {
            num(kFieldTestHouse, "Your house", Field::Choice, testOptions.house, 0, 2, {"Atreides", "Harkonnen", "Ordos"});
            num(kFieldTestComputers, "Computer players", Field::Int, testOptions.computers, 0, std::max(0, doc_.players() - 1));
            num(kFieldTestCredits, "Credits", Field::Int, testOptions.credits, 0, 100000);
            num(kFieldTestTech, "Tech level", Field::Int, testOptions.tech, 1, 9);
            num(kFieldTestModernAi, "AI: Modern", Field::Toggle, testOptions.modernAi, 0, 1);
        } else {
            num(kFieldTestSide, "Side to play", Field::Side, std::max(0, testOptions.missionSide < 0 ? readBasicMission(doc_).playerSide : testOptions.missionSide), 0, 7);
            num(kFieldTestDifficulty, "Difficulty", Field::Choice, testOptions.difficulty, 0, 2, {"Easy", "Normal", "Hard"});
        }
        num(kFieldTestReveal, "Reveal the map", Field::Toggle, testOptions.reveal, 0, 1);
        num(kFieldTestAtCamera, "Start the view at the editor's camera", Field::Toggle, testOptions.atCamera, 0, 1);
        d.text = "Cheats are available in a test game; saving is off.";
        button(kBtnStartTest, "Start test");
        button(kBtnCancel, "Cancel");
        break;
    }
    case Dialog::Generator:
        d.title = "Generate map";
        d.fields = generator.fields();
        d.preview = {IconRef::Picture, kPicGeneratorPreview, 0};
        d.previewLines = generator.report();
        d.progress = generator.progress();
        if (generatorConfirm_) {
            d.text = "The map has unsaved changes. Replace it with the generated map? Undo brings it back.";
            button(kBtnReplace, "Replace");
        } else {
            d.text = "Generating replaces the whole map (one step: Undo brings it back).";
            button(kBtnOk, "Generate");
        }
        button(kBtnNewSeed, "New seed");
        button(kBtnCancel, "Cancel");
        break;
    case Dialog::Error:
        d.title = "Map editor";
        d.text = dialogText_;
        button(kBtnCancel, "OK");
        break;
    default:
        d.title = "Map editor";
        d.text = dialogText_;
        button(kBtnOk, "OK");
        break;
    }
    return d;
}

EditorModel EditorCore::model() const {
    EditorModel m;
    if (validationStale_) const_cast<EditorCore*>(this)->revalidate(false);
    m.title = doc_.name().empty() ? (doc_.provenance().sourceStem.empty() ? std::string("Untitled") : doc_.provenance().sourceStem) : doc_.name();
    m.where = where_;
    m.modified = history_.modified();
    m.foreignSource = doc_.provenance().foreign();
    m.width = doc_.width();
    m.height = doc_.height();
    m.experimental = std::max(m.width, m.height) > 255;
    m.players = doc_.players();
    m.tileset = doc_.tileset();
    for (const ToolDef& t : kTools) {
        ToolInfo ti{kToolBase + ItemId(t.id), t.label, {IconRef::Symbol, t.sym, 0}, t.key, tool_ == t.id, hasDocument()};
        if ((t.id == ToolId::Unit || t.id == ToolId::Building) && doc_.kind() != MapKind::Mission) ti.enabled = false;
        m.tools.push_back(ti);
    }
    auto opt = [&](std::vector<Field>& into, ItemId id, const char* label, Field::Kind k, int v, int lo, int hi,
                   std::vector<std::string> choices = {}, const char* help = "") {
        Field x;
        x.kind = k;
        x.id = id;
        x.label = label;
        x.value = v;
        x.lo = lo;
        x.hi = hi;
        x.choices = std::move(choices);
        x.help = help;
        into.push_back(std::move(x));
    };
    switch (tool_) {
    case ToolId::Paint:
        opt(m.toolOptions, kFieldBrush, "Brush size", Field::Int, brush_, 1, 8);
        opt(m.toolOptions, kFieldOverwrite, "Overwrite cliffs", Field::Toggle, overwrite_, 0, 1, {}, "Paint over cliffs and other pieces too.");
        break;
    case ToolId::Spice:
        opt(m.toolOptions, kFieldBrush, "Brush size", Field::Int, brush_, 1, 8);
        opt(m.toolOptions, kFieldSpiceKind, "Spice", Field::Choice, spiceKind_, 0, 2, {"Erase", "Thin", "Thick"});
        break;
    case ToolId::Eraser:
        opt(m.toolOptions, kFieldBrush, "Brush size", Field::Int, brush_, 1, 8);
        opt(m.toolOptions, kFieldEraseTerrain, "Terrain", Field::Toggle, eraseTerrain_, 0, 1);
        opt(m.toolOptions, kFieldEraseSpice, "Spice", Field::Toggle, eraseSpice_, 0, 1);
        opt(m.toolOptions, kFieldEraseObjects, "Objects", Field::Toggle, eraseObjects_, 0, 1);
        break;
    case ToolId::Fill: opt(m.toolOptions, kFieldFillWhat, "Fill with", Field::Choice, fillWhat_, 0, 2, {"Ground", "Thin spice", "Thick spice"}); break;
    case ToolId::Tiles:
        opt(m.toolOptions, kFieldStampW, "Stamp width", Field::Int, stampW_, 1, 8);
        opt(m.toolOptions, kFieldStampH, "Stamp height", Field::Int, stampH_, 1, 8);
        if (sym_ != Symmetry::Off) {
            Field i;
            i.kind = Field::Info;
            i.label = "Raw tiles are not repeated by symmetry.";
            m.toolOptions.push_back(i);
        }
        break;
    case ToolId::Start:
        if (doc_.kind() == MapKind::Mission) {
            std::vector<std::string> names{"Flag only"};
            for (int i = 0; i < game::kStartKitLevels; ++i) names.emplace_back(game::startKit(i).name);
            opt(m.toolOptions, kFieldStartKit, "Start kit", Field::Choice, kitChoice_, 0, game::kStartKitLevels, std::move(names),
                "Replace one flag with editable units and buildings.");
            if (stampingKit()) {
                opt(m.toolOptions, kFieldKitSide, "Side", Field::Side, kitSide_, 0, 7);
                opt(m.toolOptions, kFieldArmy, "Starting units", Field::Int, kitArmy_, 0, 10);
                const auto b = readBasicMission(doc_).sides[kitSide_];
                opt(m.toolOptions, kFieldSideHouse + kitSide_, "House", Field::Choice, b.house & 7, 0, 7,
                    {std::begin(kHouses), std::end(kHouses)});
                opt(m.toolOptions, kFieldSideTech + kitSide_, "Tech level", Field::Int, std::clamp(b.tech, 1, 9), 1, 9);
            }
        }
        break;
    case ToolId::Select: {
        Field i;
        i.kind = Field::Info;
        i.label = pasting_ ? "Click places the part, R turns it, F mirrors it, Esc drops it."
                           : "Drag a rectangle. Ctrl+C copy, Ctrl+X cut, Ctrl+V paste, Delete clears (Cmd on a Mac).";
        m.toolOptions.push_back(i);
        break;
    }
    case ToolId::Bloom: opt(m.toolOptions, kFieldBloomKind, "Regrowths", Field::Choice, bloomKind_, 0, 4, {std::begin(kBloomKinds), std::end(kBloomKinds)}); break;
    case ToolId::Unit:
    case ToolId::Building:
        opt(m.toolOptions, kFieldSide, "Side", Field::Side, side_, 0, 7);
        if (tool_ == ToolId::Unit) opt(m.toolOptions, kFieldFacing, "Facing", Field::Int, facing_, 0, 7);
        break;
    default: break;
    }
    opt(m.symmetry, kFieldSymmetry, "Symmetry", Field::Choice, int(sym_), 0, 4,
        {"Off", "Mirror left-right", "Mirror top-bottom", "Mirror both ways", "Half turn"});
    if (stampingKit()) {
        m.symmetry.back().enabled = false;
        m.symmetry.back().value = 0;
    }
    opt(m.layers, kFieldGrid, "Grid", Field::Toggle, grid_, 0, 1);
    opt(m.layers, kFieldPassability, "Passability", Field::Toggle, passability_, 0, 1);
    opt(m.layers, kFieldStartNumbers, "Start numbers", Field::Toggle, startNumbers_, 0, 1);
    if (selectedObject_)
        if (const MapObject* o = doc_.object(*selectedObject_)) {
            Field info;
            info.kind = Field::Info;
            info.label = "Selected";
            info.text = objectName(*o);
            m.properties.push_back(info);
            if (o->kind == ObjectKind::Unit || o->kind == ObjectKind::Building) {
                opt(m.properties, kFieldPropSide, "Side", Field::Side, o->owner.index, 0, 7);
                if (o->kind == ObjectKind::Unit) {
                    opt(m.properties, kFieldPropFacing, "Facing", Field::Int, o->facing, 0, 7);
                    opt(m.properties, kFieldPropStealth, "Stealth", Field::Toggle, (o->flags & object_flags::kStealth) != 0, 0, 1);
                } else {
                    opt(m.properties, kFieldPropPrimary, "Primary", Field::Toggle, (o->flags & object_flags::kPrimary) != 0, 0, 1);
                    opt(m.properties, kFieldPropNoHarvester, "No free harvester", Field::Toggle, (o->flags & object_flags::kNoHarvester) != 0, 0, 1);
                }
                opt(m.properties, kFieldPropTagged, "Tagged", Field::Toggle, (o->flags & object_flags::kTagged) != 0, 0, 1);
            }
        }
    m.paletteTab = paletteTab_;
    m.palette = paletteTab_ >= 2 ? std::vector<PaletteGroup>{} : palette();
    if (paletteTab_ == 2) m.properties = mapFields();
    if (paletteTab_ == 3) scriptModel(m);
    auto action = [&](ItemId id, const char* label, Symbol s, const char* key, bool enabled) {
        m.actions.push_back({id, label, {IconRef::Symbol, s, 0}, key, false, enabled});
    };
    m.canUndo = history_.canUndo();
    m.canRedo = history_.canRedo();
    m.undoLabel = history_.undoLabel();
    m.redoLabel = history_.redoLabel();
    m.canSave = hasDocument() && !doc_.provenance().viewOnly;
    m.canTest = hasDocument() && validation_.errors == 0;
    action(kBtnNew, "New", kSymNew, "Ctrl+N", true);
    action(kBtnOpen, "Open", kSymOpen, "Ctrl+O", true);
    action(kBtnSave, m.foreignSource ? "Save a copy" : "Save", kSymSave, "Ctrl+S", m.canSave);
    action(kBtnSaveCopy, "Save as", kSymSave, "Ctrl+Shift+S", m.canSave && !m.foreignSource);
    action(kBtnUndo, "Undo", kSymUndo, "Ctrl+Z", m.canUndo);
    action(kBtnRedo, "Redo", kSymRedo, "Ctrl+Shift+Z", m.canRedo);
    action(kBtnValidate, "Check map", kSymValidate, "", hasDocument());
    action(kBtnResize, "Resize", kSymResize, "", hasDocument());
    action(kBtnGenerate, "Generate", kSymGenerate, "", generator.available());
    m.canShare = hasDocument();
    action(kBtnShare, "Share...", kSymShare, "", m.canShare);
    if (aiAssistantButton) action(kBtnAiAssistant, "AI assistant", kSymAssistant, "", true);
    action(kBtnTest, "Test", kSymTest, "", m.canTest);
    action(kBtnClose, "Close", kSymNone, "", true);
    if (hoverX_ >= 0 && doc_.inside(hoverX_, hoverY_)) {
        const CellData c = doc_.cell(hoverX_, hoverY_);
        static const char* const cls[] = {"sand", "rock", "dunes", "rock border", "dune border", "cliff", "other"};
        m.status = "Cell %s, %s: tile %s (%s)";
        m.statusArgs = {std::to_string(hoverX_), std::to_string(hoverY_), std::to_string(c.tile & 0x0FFF),
                        svc_.kit ? cls[int(svc_.kit->classOf(c.tile))] : ""};
    }
    m.message = message_;
    if (stampingKit()) {
        m.message.clear();
        m.statusArgs.clear();
        if (*kitPreview_.error) m.status = kitPreview_.error;
        else if (kitPreview_.valid()) {
            m.status = "Place kit · Buildings %s · Units %s";
            m.statusArgs = {std::to_string(kitPreview_.buildings), std::to_string(int(kitPreview_.objects.size()) - kitPreview_.buildings)};
        } else m.status = "Click a start flag to place the kit.";
    }
    m.issues = validation_.issues;
    m.errors = validation_.errors;
    m.warnings = validation_.warnings;
    m.dialog = dialogModel();
    m.clips = clipGroups();
    m.clipFields = clipFields();
    m.pasting = pasting_;
    if (recovery_ && dialog_ == Dialog::None) {
        // (the platform opens the Recover dialog itself)
    }
    return m;
}

}  // namespace d2k::editor
