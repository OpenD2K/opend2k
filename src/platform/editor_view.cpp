#include "platform/editor_view.hpp"
#include "formats/mod_layer.hpp"

#include "formats/io.hpp"
#include "formats/mission_ini.hpp"
#include "game/scenario.hpp"
#include "game/world.hpp"
#include "platform/ui.hpp"
#include "render/map_preview.hpp"
#include "render/sprites.hpp"
#include "render/tileset.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace d2k::platform {

namespace {
// A stock map of the data folder: loadGameData needs one to read everything else a game needs.
std::string anyStockMap(const std::string& dataDir) {
    const std::string maps = formats::dataSubdir(dataDir, "maps");
    for (const char* n : {"2PLAY1.MAP", "4PLAY1.MAP", "8PLAY1.MAP"})
        if (!formats::findGameFile(maps, n).empty()) return n;
    std::string map;
    formats::forEachGameEntry(maps, [&](const std::filesystem::directory_entry& e) {
        std::string ext = e.path().extension().string();
        for (char& c : ext) c = char(std::toupper((unsigned char)c));
        if (ext != ".MAP") return false;
        map = e.path().filename().string();
        return true;
    });
    return map;
}
const Colour kSideColours[8] = {{80, 120, 255, 255}, {230, 60, 60, 255}, {60, 200, 80, 255}, {200, 120, 220, 255},
                                {120, 200, 200, 255}, {220, 200, 60, 255}, {240, 150, 60, 255}, {180, 180, 180, 255}};
}  // namespace

EditorView::EditorView(SDL_Renderer* r, std::string dataDir, bool enhanced) : r_(r), dataDir_(std::move(dataDir)), enhanced_(enhanced) {}

EditorView::~EditorView() { release(); }

void EditorView::release() {
    if (map_) map_->forgetWorld();
    map_.reset();
    sprites_.reset();
    atlas_.reset();
    world_.reset();
    if (overview_) SDL_DestroyTexture(overview_);
    overview_ = nullptr;
    data_.reset();
    loadedTileset_.clear();
    for (auto& [id, t] : pictures_) SDL_DestroyTexture(t);
    pictures_.clear();
    mapPicture_.reset();
    mapPictureId_ = 0;
}

bool EditorView::prepare(const std::string& tileset, const std::string& tileAtr, std::string& err) {
    std::string key = tileset + "|" + tileAtr;
    for (char& c : key) c = char(std::toupper((unsigned char)c));
    if (key == loadedTileset_ && data_ && atlas_) return true;
    release();
    GameStart start;
    start.map = anyStockMap(dataDir_);
    start.skirmish = true;
    start.tileset = (tileset.empty() ? std::string("BLOXBGBS") : tileset) + ".R16";
    start.limits.preset3d = false;
    try {
        if (start.map.empty()) throw std::runtime_error("no map in data/maps");
        auto g = std::make_unique<GameData>(loadGameData(dataDir_, start));
        // The document's attribute table (the player's own bin/TILEATRn.BIN).
        const std::string atr = tileAtr.empty() ? std::string("TILEATR3") : tileAtr;
        const std::string atrPath = formats::findOverlayFile("", dataDir_, "bin", atr + ".BIN");
        if (atrPath.empty()) throw std::runtime_error(atr + ".BIN not found");
        g->tileAtr = formats::loadTileAtr(atrPath);
        data_ = std::move(g);
    } catch (const std::exception& e) {
        err = e.what();
        return false;
    }
    kit_ = std::make_unique<editor::TilesetKit>(data_->tileAtr, int(data_->tiles.frames.size()));
    specials_ = editor::SpecialTable::from(data_->tileData, &data_->templates);
    atlas_ = std::make_unique<render::TileAtlas>(r_, data_->tiles, enhanced_, nullptr, data_->tilesetName);
    sprites_ = std::make_unique<render::SpriteCache>(r_, data_->sprites, data_->colours);
    if (enhanced_) sprites_->setHq(true);
    map_ = std::make_unique<render::MapRenderer>(r_, *atlas_, *sprites_, data_->templates);
    map_->showShroud = false;
    map_->showMarkers = true;
    map_->classicSelection = !enhanced_;
    loadedTileset_ = key;
    return true;
}

void EditorView::rebuild(const editor::MapDocument& doc) {
    if (!data_ || !map_) return;
    map_->forgetWorld();
    world_.reset();
    const formats::MapFile mf = editor::exportMapFile(doc, specials_);
    formats::MisFile mis = doc.hasMissionFile() ? doc.mission().parsed() : formats::MisImage::blank("BLOXBGBS", "TILEATR3").parsed();
    // The preview never runs a script: no events, no timer.
    mis.events.clear();
    mis.conditions.clear();
    mis.extended = false;
    mis.extEvents.clear();
    mis.extConditions.clear();
    data_->map = mf;
    data_->mission = mis;
    try {
        world_ = std::make_unique<game::World>(mf, mis, data_->tileAtr, data_->tileData, rulesOf(*data_), 0);
    } catch (const std::exception& e) {
        SDL_Log("Editor: the preview world could not be built: %s", e.what());
        world_.reset();
    }
    scenario_ = game::buildScenario(mf, mis, data_->templates, data_->tileData);
    // (The preview as a check - objects the game's setup refused, spec 6.8 - is a later step; the validation checks
    // footprints and cells itself.)
    refused_ = 0;
    buildOverview(doc);
}

void EditorView::buildOverview(const editor::MapDocument& doc) {
    const int W = doc.width(), H = doc.height();
    if (W <= 0 || !atlas_) return;
    if (overview_ && (overviewW_ != W || overviewH_ != H)) SDL_DestroyTexture(overview_), overview_ = nullptr;
    if (!overview_) {
        overview_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, W, H);
        if (!overview_) return;
        SDL_SetTextureScaleMode(overview_, SDL_SCALEMODE_NEAREST);
        overviewW_ = W, overviewH_ = H;
    }
    std::vector<std::uint32_t> px(std::size_t(W) * std::size_t(H));
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const editor::CellData c = doc.cell(x, y);
            formats::Rgba p = atlas_->pixel(c.tile & 0x0FFF, 16, 16);  // 0xAABBGGRR
            if (c.spice) p = c.spice == 2 ? 0xFF1E5ABEu : 0xFF3C8CDCu;
            px[std::size_t(y) * std::size_t(W) + std::size_t(x)] = p | 0xFF000000u;
        }
    for (const editor::MapObject& o : doc.objects()) {
        std::uint32_t c = 0xFFFFFFFFu;
        if (o.owner.kind == editor::Owner::Side) {
            const Colour s = kSideColours[o.owner.index & 7];
            c = std::uint32_t(s.r) | std::uint32_t(s.g) << 8 | std::uint32_t(s.b) << 16 | 0xFF000000u;
        }
        if (doc.inside(o.x, o.y)) px[std::size_t(o.y) * std::size_t(W) + std::size_t(o.x)] = c;
    }
    SDL_UpdateTexture(overview_, nullptr, px.data(), W * 4);
}

void EditorView::draw(const SDL_FRect& vp, const render::Camera& cam, const editor::EditorCore& core, Ui& ui,
                      std::vector<editor::MapLabel>* labels) {
    const editor::MapDocument& doc = core.document();
    const SDL_Rect vpi{int(vp.x), int(vp.y), int(vp.w), int(vp.h)};
    ui.fill(vp, {12, 9, 6, 255});
    if (world_ && map_) {
        SDL_SetRenderViewport(r_, &vpi);
        map_->draw(*world_, scenario_, cam, vpi.w, vpi.h);
        SDL_SetRenderViewport(r_, nullptr);
    }
    SDL_SetRenderClipRect(r_, &vpi);
    const float cs = 32.0f * cam.zoom;
    auto cellRect = [&](int x, int y, int w = 1, int h = 1) {
        return SDL_FRect{vp.x + (float(x) * 32 - cam.x) * cam.zoom, vp.y + (float(y) * 32 - cam.y) * cam.zoom, cs * float(w), cs * float(h)};
    };
    const int x0 = std::max(0, int(cam.x / 32)), y0 = std::max(0, int(cam.y / 32));
    const int x1 = std::min(doc.width(), int((cam.x + vp.w / cam.zoom) / 32) + 1), y1 = std::min(doc.height(), int((cam.y + vp.h / cam.zoom) / 32) + 1);
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    // Passability: red = blocked, green = buildable, yellow = drivable only.
    if (core.showPassability() && kit_)
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                const std::uint16_t t = doc.cell(x, y).tile;
                const Colour c = kit_->buildable(t) ? Colour{60, 220, 60, 70} : kit_->drivable(t) ? Colour{230, 210, 60, 50} : Colour{230, 40, 40, 90};
                ui.fill(cellRect(x, y), c);
            }
    if (core.showGrid() && cs >= 6)
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) ui.outline(cellRect(x, y), {0, 0, 0, 70});
    // The map's border.
    ui.outline(cellRect(0, 0, doc.width(), doc.height()), {240, 180, 84, 200}, 2);
    // Objects the renderer shows only as markers: unknown values, crates, concrete; start numbers as labels.
    int startNo = 0;
    for (const editor::MapObject& o : doc.objects()) {
        const SDL_FRect r = cellRect(o.x, o.y);
        switch (o.kind) {
        case editor::ObjectKind::Start:
            ++startNo;
            if (labels) labels->push_back({r.x + r.w / 2, r.y + r.h / 2, std::to_string(startNo), 0});
            break;
        case editor::ObjectKind::Opaque:
        case editor::ObjectKind::Crate:
            ui.outline(r, {255, 255, 255, 200}, 2);
            if (labels) labels->push_back({r.x + r.w / 2, r.y + r.h / 2, "?", 1});
            break;
        case editor::ObjectKind::Building:
        case editor::ObjectKind::Unit: {
            if (core.selectedObject() && *core.selectedObject() == o.id) {
                const auto [w, h] = core.footprint(o);
                ui.outline(cellRect(o.x, o.y, w, h), {255, 255, 255, 255}, 2);
            }
            break;
        }
        default: break;
        }
        if (core.selectedObject() && *core.selectedObject() == o.id && o.kind != editor::ObjectKind::Building && o.kind != editor::ObjectKind::Unit)
            ui.outline(r, {255, 255, 255, 255}, 2);
    }
    // Validation marks.
    for (const editor::Issue& i : core.validation().issues)
        if (i.located && i.severity != editor::Issue::Note)
            ui.outline(cellRect(i.x, i.y, i.w, i.h), i.severity == editor::Issue::Error ? Colour{255, 60, 40, 230} : Colour{255, 200, 40, 200}, 2);
    // The Mission tab: where the events and conditions point (reinforcement / spawn points, reveal circles, revealed
    // tiles, areas); the selected record brighter; the area being dragged.
    if (core.missionTab()) {
        for (const editor::ScriptMarkerModel& mk : core.missionMarkers()) {
            const Colour c = mk.selected ? Colour{255, 255, 255, 240} : Colour{90, 200, 255, 200};
            SDL_FRect r = cellRect(mk.x, mk.y, mk.w, mk.h);
            switch (mk.kind) {
            case editor::ScriptMarkerModel::Area:
                ui.fill(r, {90, 200, 255, Uint8(mk.selected ? 60 : 30)});
                ui.outline(r, c, 2);
                break;
            case editor::ScriptMarkerModel::Circle: {
                // The reveal radius as the square of cells it reaches.
                r = cellRect(mk.x - mk.w, mk.y - mk.w, 2 * mk.w + 1, 2 * mk.w + 1);
                ui.outline(r, c, 1);
                ui.outline(cellRect(mk.x, mk.y), c, 2);
                break;
            }
            case editor::ScriptMarkerModel::Tile: ui.outline(r, c, 2); break;
            case editor::ScriptMarkerModel::Point:
            default:
                ui.fill({r.x + r.w * 0.25f, r.y + r.h * 0.25f, r.w * 0.5f, r.h * 0.5f}, {90, 200, 255, 120});
                ui.outline(r, c, 2);
                break;
            }
            if (labels) {
                const SDL_FRect a = cellRect(mk.x, mk.y);
                labels->push_back({a.x + a.w / 2, a.y - 6 * cam.zoom, mk.label, 1});
            }
        }
        if (const auto p = core.pickPreview()) {
            ui.fill(cellRect(p->x, p->y, p->w, p->h), {255, 220, 90, 50});
            ui.outline(cellRect(p->x, p->y, p->w, p->h), {255, 220, 90, 230}, 2);
        }
    }
    // Symmetry axes.
    const editor::Symmetry sym = core.stampingKit() ? editor::Symmetry::Off : core.symmetry();
    if (sym != editor::Symmetry::Off) {
        const SDL_FRect m = cellRect(0, 0, doc.width(), doc.height());
        const Colour ax{120, 220, 255, 180};
        if (sym == editor::Symmetry::MirrorLeftRight || sym == editor::Symmetry::MirrorBoth || sym == editor::Symmetry::HalfTurn)
            ui.fill({m.x + m.w / 2 - 1, m.y, 2, m.h}, ax);
        if (sym == editor::Symmetry::MirrorTopBottom || sym == editor::Symmetry::MirrorBoth || sym == editor::Symmetry::HalfTurn)
            ui.fill({m.x, m.y + m.h / 2 - 1, m.w, 2}, ax);
    }
    // The selection, the paste fragment, the brush ghost.
    if (core.selection()) {
        const editor::CellRect s = *core.selection();
        ui.fill(cellRect(s.x, s.y, s.w, s.h), {120, 200, 255, 40});
        ui.outline(cellRect(s.x, s.y, s.w, s.h), {120, 200, 255, 230}, 2);
    }
    // The preview comes from the same dry run as the stamp. Bases use
    // amber outlines and mobile units a smaller blue-green marker.
    if (core.stampingKit()) {
        const auto& plan = core.kitPreview();
        for (const auto& obj : plan.objects) {
            const auto [w, height] = core.footprint(obj);
            auto box = cellRect(obj.x, obj.y, w, height);
            const bool mobile = obj.kind == editor::ObjectKind::Unit;
            const float edge = std::min(box.w, box.h);
            const float pad = mobile ? edge * .19f : std::min(1.5f, edge * .08f);
            box = {box.x + pad, box.y + pad, box.w - 2 * pad, box.h - 2 * pad};
            ui.fill(box, mobile ? Colour{45, 205, 217, 134} : Colour{243, 163, 50, 96});
            ui.outline(box, mobile ? Colour{153, 249, 255, 255} : Colour{255, 211, 121, 255}, edge > 16 ? 2 : 1);
        }
    }
    const editor::CellRect h = core.hoverRect();
    if (!h.empty()) {
        if (core.pasting() && atlas_) {
            const editor::Fragment& f = core.clipboard();
            for (int y = 0; y < f.h; ++y)
                for (int x = 0; x < f.w; ++x) {
                    const SDL_FRect src = atlas_->sourceRect(f.cells[std::size_t(y * f.w + x)].tile & 0x0FFF);
                    const SDL_FRect dst = cellRect(h.x + x, h.y + y);
                    SDL_SetTextureAlphaMod(atlas_->texture(), 170);
                    SDL_RenderTexture(r_, atlas_->texture(), &src, &dst);
                    SDL_SetTextureAlphaMod(atlas_->texture(), 255);
                }
        }
        ui.outline(cellRect(h.x, h.y, h.w, h.h), *core.kitPreview().error ? Colour{255, 96, 65, 255} : Colour{255, 255, 255, 220}, 2);
        // The symmetry images of the brush.
        if (sym != editor::Symmetry::Off && core.tool() != editor::ToolId::Tiles) {
            auto img = [&](int x, int y, bool mx, bool my) {
                return std::pair<int, int>{mx ? doc.width() - 1 - x : x, my ? doc.height() - 1 - y : y};
            };
            std::vector<std::pair<bool, bool>> flips;
            if (sym == editor::Symmetry::MirrorLeftRight) flips = {{true, false}};
            if (sym == editor::Symmetry::MirrorTopBottom) flips = {{false, true}};
            if (sym == editor::Symmetry::HalfTurn) flips = {{true, true}};
            if (sym == editor::Symmetry::MirrorBoth) flips = {{true, false}, {false, true}, {true, true}};
            for (const auto& [mx, my] : flips) {
                const auto a = img(h.x, h.y, mx, my), b = img(h.x + h.w - 1, h.y + h.h - 1, mx, my);
                ui.outline(cellRect(std::min(a.first, b.first), std::min(a.second, b.second), h.w, h.h), {120, 220, 255, 160}, 2);
            }
        }
    }
    SDL_SetRenderClipRect(r_, nullptr);
}

void EditorView::setPicture(std::uint32_t id, int w, int h, const std::vector<std::uint32_t>& abgr) {
    dropPicture(id);
    if (w <= 0 || h <= 0 || abgr.size() < std::size_t(w) * std::size_t(h)) return;
    SDL_Texture* t = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!t) return;
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
    SDL_UpdateTexture(t, nullptr, abgr.data(), w * 4);
    pictures_[id] = t;
}
void EditorView::setCellPicture(std::uint32_t id, int w, int h, const std::vector<editor::CellData>& cells, const std::vector<std::uint8_t>* mask) {
    if (!atlas_ || w <= 0 || h <= 0 || cells.size() < std::size_t(w) * std::size_t(h)) return;
    std::vector<std::uint32_t> px(std::size_t(w) * std::size_t(h));
    for (std::size_t i = 0; i < px.size(); ++i) {
        const editor::CellData c = cells[i];
        formats::Rgba p = (c.tile & 0x0FFF) < std::uint16_t(atlas_->tileCount()) ? atlas_->pixel(c.tile & 0x0FFF, 16, 16) : 0;
        if (c.spice) p = c.spice == 2 ? 0xFF1E5ABEu : 0xFF3C8CDCu;
        px[i] = mask && i < mask->size() && !(*mask)[i] ? 0x40000000u : (p | 0xFF000000u);
    }
    setPicture(id, w, h, px);
}
void EditorView::setMapPicture(std::uint32_t id, const formats::MapFile& map, const std::string& tilesetPath) {
    dropPicture(id);
    if (!mapPicture_) mapPicture_ = std::make_unique<render::MapPreview>(r_);
    mapPicture_->build(map, tilesetPath);
    mapPictureId_ = id;
}
void EditorView::dropPicture(std::uint32_t id) {
    if (auto it = pictures_.find(id); it != pictures_.end()) {
        SDL_DestroyTexture(it->second);
        pictures_.erase(it);
    }
    if (id == mapPictureId_) mapPictureId_ = 0;
}
void EditorView::drawIcon(const editor::IconRef& icon, const SDL_FRect& r, Ui& ui) {
    switch (icon.kind) {
    case editor::IconRef::Picture: {
        if (icon.a == mapPictureId_ && mapPicture_ && mapPicture_->width() > 0) {
            const float s = std::min(r.w / float(mapPicture_->width()), r.h / float(mapPicture_->height()));
            const float w = float(mapPicture_->width()) * s, h = float(mapPicture_->height()) * s;
            mapPicture_->draw({r.x + (r.w - w) / 2, r.y + (r.h - h) / 2, w, h});
            return;
        }
        const auto it = pictures_.find(icon.a);
        if (it == pictures_.end()) return;
        float tw = 0, th = 0;
        SDL_GetTextureSize(it->second, &tw, &th);
        if (tw <= 0 || th <= 0) return;
        const float s = std::min(r.w / tw, r.h / th);
        const SDL_FRect dst{r.x + (r.w - tw * s) / 2, r.y + (r.h - th * s) / 2, tw * s, th * s};
        SDL_RenderTexture(r_, it->second, nullptr, &dst);
        return;
    }
    case editor::IconRef::Tile:
        if (atlas_ && int(icon.a) < atlas_->tileCount()) {
            const SDL_FRect src = atlas_->sourceRect(int(icon.a));
            SDL_RenderTexture(r_, atlas_->texture(), &src, &r);
        }
        return;
    case editor::IconRef::Preset:
        if (atlas_ && kit_ && icon.a < kit_->pieces().size()) {
            const editor::Piece& p = kit_->pieces()[icon.a];
            const float s = std::min(r.w / float(p.w), r.h / float(p.h));
            const float ox = r.x + (r.w - s * float(p.w)) / 2, oy = r.y + (r.h - s * float(p.h)) / 2;
            for (int y = 0; y < p.h; ++y)
                for (int x = 0; x < p.w; ++x) {
                    const SDL_FRect src = atlas_->sourceRect(p.tiles[std::size_t(y * p.w + x)]);
                    const SDL_FRect dst{ox + s * float(x), oy + s * float(y), s, s};
                    SDL_RenderTexture(r_, atlas_->texture(), &src, &dst);
                }
        }
        return;
    case editor::IconRef::Unit:
    case editor::IconRef::Building: {
        const Colour c = kSideColours[icon.b & 7];
        ui.fill({r.x + 2, r.y + 2, r.w - 4, r.h - 4}, {c.r, c.g, c.b, 120});
        ui.outline({r.x + 2, r.y + 2, r.w - 4, r.h - 4}, c, 1);
        return;
    }
    case editor::IconRef::Marker: {
        static const Colour mk[] = {{255, 255, 255, 255}, {200, 120, 60, 255}, {240, 140, 40, 255},
                                    {200, 200, 200, 255}, {120, 200, 255, 255}, {160, 160, 160, 255}};
        const Colour c = mk[std::min<std::uint32_t>(icon.a, 5)];
        ui.fill({r.x + r.w * 0.25f, r.y + r.h * 0.25f, r.w * 0.5f, r.h * 0.5f}, c);
        return;
    }
    case editor::IconRef::Symbol: {
        static const char* const letters[] = {"", "B", "K", "P", "T", "G", "E", "I", "M", "A", "W", "O", "U", "N", "<", ">", "S", "T", "V", "O", "+", "*"};
        const char* l = icon.a < sizeof letters / sizeof *letters ? letters[icon.a] : "?";
        ui.text(l, r.x + r.w / 2, r.y + (r.h - ui.textHeight(1)) / 2, theme::kText, 1, Align::Centre);
        return;
    }
    default: return;
    }
}

void EditorView::drawOverview(const SDL_FRect& r, const SDL_FRect& camCells) {
    if (!overview_ || overviewW_ <= 0) return;
    const float s = std::min(r.w / float(overviewW_), r.h / float(overviewH_));
    const SDL_FRect dst{r.x + (r.w - s * float(overviewW_)) / 2, r.y + (r.h - s * float(overviewH_)) / 2, s * float(overviewW_), s * float(overviewH_)};
    SDL_RenderTexture(r_, overview_, nullptr, &dst);
    SDL_SetRenderDrawColor(r_, 255, 255, 255, 230);
    // The camera rectangle, clipped to the overview (a view larger than the map would reach over the panels).
    const SDL_FRect c{dst.x + camCells.x * s, dst.y + camCells.y * s, camCells.w * s, camCells.h * s};
    SDL_FRect clipped{};
    if (SDL_GetRectIntersectionFloat(&c, &dst, &clipped)) SDL_RenderRect(r_, &clipped);
}

bool EditorView::overviewToCell(const SDL_FRect& r, float sx, float sy, float& cx, float& cy) const {
    if (overviewW_ <= 0) return false;
    const float s = std::min(r.w / float(overviewW_), r.h / float(overviewH_));
    const float ox = r.x + (r.w - s * float(overviewW_)) / 2, oy = r.y + (r.h - s * float(overviewH_)) / 2;
    cx = (sx - ox) / s;
    cy = (sy - oy) / s;
    return cx >= 0 && cy >= 0 && cx < float(overviewW_) && cy < float(overviewH_);
}

}  // namespace d2k::platform
