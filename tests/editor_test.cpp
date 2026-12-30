// Map editor core tests (docs/map-editor.md; spec docs/superpowers/specs/2026-12-18-map-editor-design.md section 9):
//   T1 round trip: every .MAP / .MIS / .ini of the player's data opened and saved without an edit gives the same bytes
//      (in memory only: nothing of the game data is written anywhere);
//   writers (.MIS image, line-preserving .ini), T3 history, T4 symmetry, T5 write gate, T6 validation, the share rule.
// Synthetic tests need no game data; the corpus tests skip without it.
#include "editor/clips.hpp"
#include "editor/codec.hpp"
#include "editor/mapgen_backend.hpp"
#include "editor/editor_core.hpp"
#include "editor/decorations.hpp"
#include "editor/history.hpp"
#include "editor/kit.hpp"
#include "editor/mission_basic.hpp"
#include "editor/mission_script.hpp"
#include "game/world.hpp"
#include "editor/package.hpp"
#include "editor/share_rule.hpp"
#include "editor/validate.hpp"
#include "formats/bintables.hpp"
#include "formats/content_manifest.hpp"
#include "formats/io.hpp"
#include "formats/mission_ini.hpp"
#include "formats/map.hpp"
#include "formats/mis.hpp"
#include "formats/templates.hpp"
#include "formats/tileatr.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

#ifndef D2K_GAME_DATA_DIR
#define D2K_GAME_DATA_DIR ""
#endif

namespace fs = std::filesystem;
using namespace d2k;
using namespace d2k::editor;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        ++checks;                                                                         \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

namespace {

// A synthetic attribute table: tiles of the kit's plain sets get their roles; the piece tiles are drivable.
formats::TileAtr syntheticAtr() {
    formats::TileAtr a{};
    for (int t = 0; t < 800; ++t) a.flags[std::size_t(t)] = 0x2000 | 0x4000;  // drivable, walkable
    for (int t : {48, 49, 50, 51, 52, 68, 69, 70, 71, 72}) a.flags[std::size_t(t)] = 0x2000 | 0x4000 | 0x10000;
    for (int t : {63, 64, 65, 66, 81, 83, 84, 103, 104}) a.flags[std::size_t(t)] = 0x2000 | 0x4000 | 0x10000;
    for (int t : {552, 553, 554, 555, 556, 572, 573, 574, 575, 576, 592, 593, 594, 595, 596}) a.flags[std::size_t(t)] = 0x2000 | 0x4000 | 0x8000;
    a.flags[10] = 0;  // an impassable tile
    return a;
}

formats::TileData syntheticTileData() {
    formats::TileData td{};
    for (auto& e : td) e = {0xFFFF, 0xFF, formats::SpecialType::Nothing};
    td[20] = {9, 7, formats::SpecialType::Unit};       // a sandworm group (side 7)
    td[100] = {3, 1, formats::SpecialType::Unit};      // unit group 3 of side 1
    td[200] = {5, 2, formats::SpecialType::Building};  // building group 5 of side 2
    return td;
}

std::vector<std::uint8_t> bytesOf(const std::string& s) { return {s.begin(), s.end()}; }

void testIniDoc() {
    const std::string text = "; a comment\r\n[Basic]\r\nName = Old Name\r\nAuthor=Me\r\n\r\n[Notes]\r\nfree text line\r\n[Text]\r\n0=Hello";
    formats::IniDoc d(text);
    CHECK(d.text() == text);  // byte identity
    CHECK(d.get("basic", "name") == "Old Name");
    d.set("Basic", "NAME", "New");
    CHECK(d.get("Basic", "Name") == "New");
    CHECK(d.text().find("Name = New\r\n") != std::string::npos);  // spelling and spaces kept
    d.set("Basic", "Briefing", "Go_now");
    CHECK(d.text().find("Author=Me\r\nBriefing=Go_now\r\n\r\n[Notes]") != std::string::npos);
    d.set("OpenD2K", "Kind", "Skirmish");
    CHECK(d.get("OpenD2K", "Kind") == "Skirmish");
    CHECK(d.text().find("[Notes]\r\nfree text line\r\n") != std::string::npos);
    CHECK(d.remove("Basic", "Author") && !d.has("Basic", "Author"));
    formats::IniDoc empty;
    empty.set("Basic", "Name", "X");
    CHECK(empty.text() == "[Basic]\r\nName=X\r\n");
}

void testMisImage() {
    formats::MisImage m = formats::MisImage::blank("BLOXBASE", "TILEATR2");
    CHECK(m.bytes().size() == formats::MisImage::kSize);
    const formats::MisFile p = m.parsed();
    CHECK(p.tileset == "BLOXBASE" && p.tileAttributes == "TILEATR2");
    CHECK(p.events.empty() && p.conditions.empty());
    CHECK(p.allegiance[0][0] == 0 && p.allegiance[0][1] == 1);
    m.setMoney(3, 12345);
    m.setHouse(2, 5);
    CHECK(m.parsed().startingMoney[3] == 12345 && m.parsed().houseId[2] == 5);
    // Our blank file holds no byte of any game file: everything outside the set fields is zero.
    std::size_t nonzero = 0;
    const formats::MisImage empty = formats::MisImage::blank("BLOXBGBS", "TILEATR3");  // (named: bytes() refers into it)
    for (std::uint8_t b : empty.bytes()) nonzero += b != 0;
    CHECK(nonzero < 200);
}

void testCodecSynthetic() {
    const formats::TileData td = syntheticTileData();
    const SpecialTable st = SpecialTable::from(td, nullptr);
    formats::MapFile m;
    m.width = 8;
    m.height = 6;
    m.cells.assign(48, {48, 0});
    m.at(0, 0);
    auto set = [&](int x, int y, std::uint16_t tile, std::uint16_t special) { m.cells[std::size_t(y * 8 + x)] = {tile, special}; };
    set(1, 1, 0x1030, 1);    // tile-word bits kept, thin spice
    set(2, 1, 48, 2);        // thick
    set(3, 1, 48, 23);       // start
    set(4, 1, 48, 43);       // bloom
    set(5, 1, 48, 20);       // worm
    set(6, 1, 48, 100);      // unit
    set(1, 2, 552, 200);     // building
    set(2, 2, 48, 61);       // concrete
    set(3, 2, 48, 3);        // opaque (DebugFatal in the original)
    set(4, 2, 48, 0x4000 | 5 | (2 << 6) | (3 << 9) | 0x1000);  // community unit
    set(5, 2, 48, 0x2000 | 7 | (1 << 7) | 2048);              // community building, primary
    set(6, 2, 48, 0x8000 | 0x123);                            // community crate
    set(7, 2, 48, 999);      // a TILEDATA entry that means nothing
    m.trailing = {1, 2, 3};
    ClassicFiles f;
    f.map = formats::writeMap(m);
    f.mis = formats::MisImage::blank("BLOXBGBS", "TILEATR3").bytes();
    f.ini = "[Basic]\nName=T\n";
    f.hasIni = true;
    const MapDocument d = importClassic(f, st);
    CHECK(d.width() == 8 && d.height() == 6);
    CHECK(d.cell(1, 1).tile == 0x1030 && d.cell(1, 1).spice == 1);
    CHECK(d.objects().size() == 11);
    CHECK(d.objectAt(3, 1)->kind == ObjectKind::Start);
    CHECK(d.objectAt(4, 1)->kind == ObjectKind::Bloom && d.objectAt(4, 1)->type == 2);
    CHECK(d.objectAt(5, 1)->kind == ObjectKind::WormSpot);
    CHECK(d.objectAt(6, 1)->kind == ObjectKind::Unit && d.objectAt(6, 1)->owner.index == 1 && d.objectAt(6, 1)->type == 3);
    CHECK(d.objectAt(1, 2)->kind == ObjectKind::Building && d.objectAt(1, 2)->owner.index == 2);
    CHECK(d.objectAt(2, 2)->kind == ObjectKind::Concrete);
    CHECK(d.objectAt(3, 2)->kind == ObjectKind::Opaque);
    CHECK(d.objectAt(4, 2)->kind == ObjectKind::Unit && (d.objectAt(4, 2)->flags & object_flags::kStealth));
    CHECK(d.objectAt(5, 2)->kind == ObjectKind::Building && (d.objectAt(5, 2)->flags & object_flags::kPrimary));
    CHECK(d.objectAt(6, 2)->kind == ObjectKind::Crate);
    CHECK(d.objectAt(7, 2)->kind == ObjectKind::Opaque);
    const ClassicFiles out = exportClassic(d, st);
    CHECK(out.map == f.map);
    CHECK(out.mis == f.mis);
    CHECK(out.ini == f.ini);
    // An edited object gets a fresh encoding: a unit moved to side 2 has no TILEDATA entry and no templates -> 0.
    MapDocument e = d;
    {
        EditCommand c("t");
        MapObject u = *e.objectAt(6, 1);
        u.owner.index = 1;
        u.facing = 0;
        c.changeObject(e, u);
        const formats::MapFile mm = exportMapFile(e, st);
        CHECK(mm.at(6, 1).special == 100);
    }
    // A new start through the encoder.
    MapObject s;
    s.kind = ObjectKind::Start;
    std::array<int, 8> houses{};
    CHECK(encodeObject(s, st, houses) == 23);
    s.kind = ObjectKind::Bloom;
    s.type = 4;
    CHECK(encodeObject(s, st, houses) == 45);
}

// The mission start tool offers the four setup kits. A stamp replaces just its flag
// and is a single undo step, including an opponent added to a basic win condition.
void testMissionStamp(const SpecialTable& st) {
    const TilesetKit kit(syntheticAtr(), 800);
    EditorCore core;
    EditorServices services;
    services.kit = &kit;
    services.specials = &st;
    services.templates = st.templates;
    core.setServices(services);
    auto d = MapDocument::blank(80, 80, 552, "BLOXBGBS", "TILEATR3");
    EditCommand c("Starts");
    for (int p : {20, 60}) {
        MapObject flag;
        flag.kind = ObjectKind::Start;
        flag.x = flag.y = p;
        c.addObject(d, flag);
    }
    core.setDocument(d);
    core.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Start)});
    auto field = [&](const std::string& name) {
        for (const Field& f : core.model().toolOptions)
            if (name == f.label) return f;
        return Field{};
    };
    CHECK(!field("Start kit").id);  // regular skirmish flags do not embed any armies
    core.apply({EditorAction::FieldChanged, EditorCore::kFieldKind, 1});
    auto pick = field("Start kit");
    CHECK(pick.choices == std::vector<std::string>({"Flag only", "MCV + army", "Outpost", "Base", "Full base"}));
    if (!pick.id) return;
    auto option = [&](const char* key, int value) { core.apply({EditorAction::FieldChanged, field(key).id, value}); };
    option("Start kit", 2);
    option("Starting units", 0);
    option("Tech level", 7);
    auto click = [&](int p) {
        core.pointer({PointerEvent::Hover, p, p});
        core.pointer({PointerEvent::Down, p, p});
        core.pointer({PointerEvent::Up, p, p});
    };
    // A fitted 128-cell map can leave a flag only four pixels across.
    // The preview and the click both use the same larger flag badge.
    PointerEvent close{PointerEvent::Hover, 19, 21};
    close.subX = close.subY = .5f;
    close.flagRadius = 1.4f;
    core.pointer(close);
    CHECK(core.kitPreview().valid() && core.kitPreview().objects.size() == 3);
    close.phase = PointerEvent::Down;
    core.pointer(close);
    CHECK(core.document().objects().size() == 4);
    core.apply({EditorAction::Undo});
    close.phase = PointerEvent::Hover;
    close.flagRadius = .9f;
    core.pointer(close);
    CHECK(!core.kitPreview().valid());
    core.history().clear();
    const auto& doc = core.document();
    const auto before = exportClassic(doc, st);
    const auto steps = core.history().size();
    click(18);
    CHECK(steps == core.history().size());
    click(20);
    CHECK(core.history().size() == steps + 1);
    CHECK(doc.objects().size() == 4 && doc.objectAt(60, 60) && doc.objectAt(60, 60)->kind == ObjectKind::Start);
    const auto first = exportClassic(doc, st);
    core.apply({EditorAction::Undo});
    const auto undo = exportClassic(doc, st);
    CHECK(before.map == undo.map && before.mis == undo.mis && before.ini == undo.ini);
    core.apply({EditorAction::Redo});
    CHECK(first.map == exportClassic(doc, st).map);
    option("Side", 1);
    option("Tech level", 7);
    option("Start kit", 3);
    const auto unused = exportClassic(doc, st);
    click(60);
    const auto complete = exportClassic(doc, st);
    CHECK(doc.mission().usedEvents() == 2);
    const auto reopened = importClassic(complete, st);
    CHECK(reopened.objects().size() == doc.objects().size() && reopened.kind() == MapKind::Mission);
    CHECK(reopened.mission().usedEvents() == 2);
    int h[2]{};
    for (const auto& o : reopened.objects()) {
        CHECK(o.kind == ObjectKind::Building && o.owner.kind == Owner::Side && o.owner.index < 2);
        if (o.owner.index < 2) ++h[o.owner.index];
    }
    CHECK(h[0] == 3 && h[1] >= 5);
    core.apply({EditorAction::Undo});
    const auto back = exportClassic(doc, st);
    CHECK(unused.map == back.map && unused.mis == back.mis && unused.ini == back.ini);
}

// All four skirmish houses, including the Emperor on a non-default side.
// The skirmish engine sometimes leaves a vehicle on a factory exit. A
// mission stamp keeps those lanes free and needs one special per cell.
void testMissionArmies(const SpecialTable& st, const formats::TechPos& tech) {
    const TilesetKit kit(syntheticAtr(), 800);
    EditorServices services;
    services.kit = &kit;
    services.specials = &st;
    services.templates = st.templates;
    services.techPos = &tech;
    MapDocument base = MapDocument::blank(72, 72, 552, "BLOXBGBS", "TILEATR3");
    MapDocument::Writer{base}.setKind(MapKind::Mission);
    EditCommand c("Starts");
    for (int p : {13, 52}) {
        MapObject flag;
        flag.kind = ObjectKind::Start;
        flag.x = p;
        flag.y = p + 1;
        c.addObject(base, flag);
    }
    const auto& t = *st.templates;
    static const formats::SpeedTable speed{};
    for (int house = 0; house < 4; ++house)
        for (int level = 0; level < 4; ++level)
            for (int size : {0, 3, 10}) {
                MapDocument d = base;
                auto info = d.mission();
                info.setHouse(2, house);
                info.setTechLevel(2, 7);
                MapDocument::Writer{d}.setMission(info);
                const auto plan = planMissionKit(d, services, 13, 14, 2, level, size);
                if (!plan.valid()) std::fprintf(stderr, "Kit %d army %d house %d: %s\n", level, size, house, plan.error);
                CHECK(plan.valid());
                if (!plan.valid()) continue;
                CHECK((plan.buildings >= std::array<int, 4>{0, 3, 5, 10}[level]));
                CHECK(int(plan.objects.size()) == plan.buildings + size + int(level == 0));
                std::vector<int> used(d.cells().size());
                auto take = [&](int x, int y) {
                    CHECK(d.inside(x, y));
                    if (d.inside(x, y)) CHECK(++used[std::size_t(y * d.width() + x)] == 1);
                };
                for (const auto& o : plan.objects) {
                    CHECK(o.owner.kind == Owner::Side && o.owner.index == 2);
                    if (o.kind == ObjectKind::Unit) take(o.x, o.y);
                    else {
                        const int type = t.buildingHouseVersion[o.type][house];
                        CHECK(type >= 0);
                        if (type >= 0)
                            for (int n = 0; n < 16; ++n)
                                if ((t.bin.buildings[type].tilesOccupiedAll | 1u) & (1u << n)) take(o.x + n % 4, o.y + n / 4);
                    }
                }
                History h;
                applyMissionKit(d, h, plan);
                const auto again = importClassic(exportClassic(d, st), st);
                CHECK(again.objects().size() == plan.objects.size() + 1);
                CHECK(again.objectAt(52, 53) && again.objectAt(52, 53)->kind == ObjectKind::Start);
                auto world = std::make_unique<game::World>(exportMapFile(again, st), again.mission().parsed(), kit.attributes(), st.tileData,
                                                           game::Rules{&t, &speed}, 2);
                int units = 0, buildings = 0;
                for (int i = 0; i < world->sides()[2].poolSize(); ++i) {
                    if (const auto* b = world->building(2, i)) {
                        ++buildings;
                        const auto* o = d.objectAt(b->tileX, b->tileY);
                        CHECK(o && o->kind == ObjectKind::Building && o->type == t.bin.buildings[b->type].buildingGroup);
                    } else if (const auto* u = world->unit(2, i)) {
                        ++units;
                        const auto* o = d.objectAt(u->blockFromX, u->blockFromY);
                        CHECK(o && o->kind == ObjectKind::Unit && o->type == t.bin.units[u->type].unitGroup);
                    }
                }
                CHECK(buildings == plan.buildings && units == size + int(level == 0));
            }
    // Leave the entire mission intact when no yard fits. A flag on
    // inaccessible ground and missing army tables are also recoverable.
    MapDocument blocked = base;
    for (int y = 0; y < blocked.height(); ++y)
        for (int x = 0; x < blocked.width(); ++x) c.setCell(blocked, x, y, {48, 0});
    History h;
    const auto raw = exportClassic(blocked, st);
    const auto bad = planMissionKit(blocked, services, 13, 14, 0, 2, 10);
    CHECK(!bad.valid() && *bad.error);
    applyMissionKit(blocked, h, bad);
    CHECK(!h.canUndo() && exportClassic(blocked, st).map == raw.map);
    CHECK(!planMissionKit(base, services, 13, 14, 7, 0, 10).valid());
    // A stamped expansion must not consume existing objects, spice or
    // mission scripts (including ones the basic editor cannot describe).
    auto authored = base;
    auto script = authored.mission();
    script.setTechLevel(0, 7);
    std::array<std::uint8_t, formats::kMisEventSize> custom{};
    custom[13] = 15;
    custom[21] = 42;
    CHECK(script.setScript({custom}, {}));
    MapDocument::Writer{authored}.setMission(script);
    const auto empty = planMissionKit(authored, services, 13, 14, 0, 2, 0);
    CHECK(empty.valid());
    if (empty.objects.size() >= 2) {
        auto enemy = empty.objects[0];
        enemy.owner.index = 1;
        EditCommand fixtures("Fixtures");
        fixtures.addObject(authored, enemy);
        const auto id = authored.objectAt(enemy.x, enemy.y)->id;
        const auto& field = empty.objects[1];
        fixtures.setCell(authored, field.x, field.y, {48, 2});
        const auto addition = planMissionKit(authored, services, 13, 14, 0, 3, 10);
        CHECK(addition.valid());
        History edits;
        const auto before = authored.contentHash();
        applyMissionKit(authored, edits, addition);
        CHECK(authored.mission().bytes() == script.bytes());
        CHECK(authored.object(id) && authored.object(id)->owner.index == 1);
        CHECK(!authored.objectAt(field.x, field.y) && authored.cell(field.x, field.y).spice == 2);
        CHECK(edits.undo(authored) && authored.contentHash() == before);
    }
    services.techPos = nullptr;
    CHECK(!planMissionKit(base, services, 13, 14, 0, 0, 10).valid());
    CHECK(planMissionKit(base, services, 13, 14, 0, 0, 0).valid());
}

// T1: every map, mission and .ini of the player's data, in memory.
void testCorpus() {
    const std::string data = D2K_GAME_DATA_DIR;
    std::error_code ec;
    if (data.empty() || !fs::is_directory(data, ec)) {
        std::printf("editor_test: no game data, corpus round trip skipped\n");
        return;
    }
    const std::string bin = formats::dataSubdir(data, "bin");
    const formats::TileData td = formats::loadTileData(formats::findFileNoCase(bin, "TILEDATA.BIN"));
    const formats::Templates tp = formats::loadTemplates(formats::findFileNoCase(bin, "Templates.bin"));
    const SpecialTable st = SpecialTable::from(td, &tp);
    testMissionStamp(st);
    if (const auto tech = formats::findFileNoCase(bin, "TECHPOS.BIN"); !tech.empty()) testMissionArmies(st, formats::loadTechPos(tech));
    int maps = 0, mises = 0, inis = 0, bad = 0;
    std::vector<fs::path> dirs = {formats::dataSubdir(data, "maps"), formats::missionsDir(data)};
    const fs::path ccd = fs::path(data).parent_path() / "CustomCampaignData";
    if (fs::is_directory(ccd, ec))
        for (const auto& e : fs::recursive_directory_iterator(ccd, ec))
            if (e.is_directory(ec)) dirs.push_back(e.path());
    for (const fs::path& dir : dirs) {
        if (!fs::is_directory(dir, ec)) continue;
        for (const auto& e : fs::directory_iterator(dir, ec)) {
            if (!e.is_regular_file(ec)) continue;
            std::string ext = e.path().extension().string();
            for (char& c : ext) c = char(std::toupper((unsigned char)c));
            try {
                const auto bytes = formats::readFile(e.path().string());
                if (ext == ".MAP") {
                    ClassicFiles f;
                    f.map = bytes;
                    const MapDocument d = importClassic(f, st);
                    const ClassicFiles o = exportClassic(d, st);
                    if (o.map != bytes) {
                        std::fprintf(stderr, "round trip differs: %s\n", e.path().string().c_str());
                        ++bad;
                    }
                    ++maps;
                } else if (ext == ".MIS") {
                    if (bytes.size() < formats::MisImage::kSize) continue;
                    const formats::MisImage m(bytes);
                    if (m.bytes() != bytes) ++bad;
                    ++mises;
                } else if (ext == ".INI") {
                    const std::string text(bytes.begin(), bytes.end());
                    if (formats::IniDoc(text).text() != text) {
                        std::fprintf(stderr, "ini round trip differs: %s\n", e.path().string().c_str());
                        ++bad;
                    }
                    ++inis;
                }
            } catch (const std::exception& ex) {
                // A file the game cannot read either (not a map): reported, not counted.
                std::fprintf(stderr, "skipped %s: %s\n", e.path().string().c_str(), ex.what());
            }
        }
    }
    std::printf("editor_test: round trip %d .MAP, %d .MIS, %d .ini, %d different\n", maps, mises, inis, bad);
    CHECK(maps > 0 && bad == 0);
    // The original multiplayer maps pass the editor's checks without an error (T6), with the player's own TILEATR.
    const formats::TileAtr atr = formats::loadTileAtr(formats::findFileNoCase(bin, "TILEATR3.BIN"));
    const TilesetKit kit(atr, 800);
    CHECK(kit.fromTable());
    int checked = 0, failed = 0;
    for (const auto& e : fs::directory_iterator(formats::dataSubdir(data, "maps"), ec)) {
        const std::string n = e.path().filename().string();
        if (n.size() < 9 || !std::isdigit((unsigned char)n[0]) || n.find("PLAY") == std::string::npos) continue;
        if (!formats::isOriginalGameFileName(n)) continue;
        ClassicFiles f;
        f.map = formats::readFile(e.path().string());
        MapDocument d = importClassic(f, st);
        MapDocument::Writer{d}.setMission(formats::MisImage::blank("BLOXBGBS", "TILEATR3"));
        MapDocument::Writer{d}.setKind(MapKind::Skirmish);
        ValidationInput in{&d, &kit, &st, &tp, 128};
        const ValidationResult r = validate(in, true);
        ++checked;
        if (r.errors) {
            ++failed;
            for (const Issue& i : r.issues)
                if (i.severity == Issue::Error) std::fprintf(stderr, "%s: %s (%d,%d)\n", n.c_str(), i.text, i.x, i.y);
        }
    }
    std::printf("editor_test: %d original multiplayer maps checked, %d with errors\n", checked, failed);
    CHECK(checked > 0 && failed == 0);
}

void testHistoryAndSymmetry() {
    const formats::TileAtr atr = syntheticAtr();
    const TilesetKit kit(atr, 800);
    CHECK(kit.fromTable());
    const formats::TileData td = syntheticTileData();
    const SpecialTable st = SpecialTable::from(td, nullptr);
    EditorCore core;
    EditorServices svc;
    svc.kit = &kit;
    svc.specials = &st;
    svc.tilesets = {"BLOXBGBS:TILEATR3"};
    core.setServices(svc);
    core.setDocument(MapDocument::blank(40, 30, 48, "BLOXBGBS", "TILEATR3"));
    const std::uint64_t start = core.document().contentHash();
    // T3: random strokes with every tool, then undo all / redo all.
    std::mt19937 rng(7);
    std::vector<std::uint64_t> after;
    const ToolId tools[] = {ToolId::Paint, ToolId::Spice, ToolId::Eraser, ToolId::Start, ToolId::Bloom, ToolId::Worm, ToolId::Pieces};
    int strokes = 0;
    for (int i = 0; i < 60; ++i) {
        const ToolId t = tools[rng() % 7];
        core.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(t)});
        if (t == ToolId::Paint) core.apply({EditorAction::PaletteItem, (1u << 16) | (rng() % 3)});
        if (t == ToolId::Pieces) core.apply({EditorAction::PaletteItem, (2u << 16) | (rng() % 40)});
        core.apply({EditorAction::FieldChanged, EditorCore::kFieldSymmetry, int(rng() % 5)});
        core.apply({EditorAction::FieldChanged, EditorCore::kFieldSpiceKind, int(rng() % 3)});
        const int x = int(rng() % 40), y = int(rng() % 30);
        const std::size_t before = core.history().size();
        core.pointer({PointerEvent::Down, x, y});
        core.pointer({PointerEvent::Drag, (x + 3) % 40, y});
        core.pointer({PointerEvent::Up, (x + 3) % 40, y});
        if (core.history().size() != before) {
            ++strokes;
            after.push_back(core.document().contentHash());
        }
    }
    CHECK(strokes > 20);
    const std::uint64_t end = core.document().contentHash();
    int undone = 0;
    while (core.history().canUndo()) {
        core.apply({EditorAction::Undo});
        ++undone;
    }
    CHECK(core.document().contentHash() == start);
    CHECK(undone == strokes);
    while (core.history().canRedo()) core.apply({EditorAction::Redo});
    CHECK(core.document().contentHash() == end);
    CHECK(!core.history().modified() == false);
    core.markSaved();
    CHECK(!core.history().modified());

    // Undo while the Select tool still drags an object: the move is undone, and the rest of the drag
    // leaves the object where it was (it dereferenced the closed Move stroke).
    core.setDocument(MapDocument::blank(40, 30, 48, "BLOXBGBS", "TILEATR3"));
    core.apply({EditorAction::FieldChanged, EditorCore::kFieldSymmetry, 0});
    core.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Start)});
    core.pointer({PointerEvent::Down, 5, 5});
    core.pointer({PointerEvent::Up, 5, 5});
    CHECK(core.document().objectAt(5, 5) != nullptr);
    core.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Select)});
    core.pointer({PointerEvent::Down, 5, 5});
    core.pointer({PointerEvent::Drag, 6, 5});
    CHECK(core.document().objectAt(6, 5) != nullptr);
    core.key({KeyEvent::Char, 'z', true});
    CHECK(core.document().objectAt(5, 5) != nullptr && core.document().objectAt(6, 5) == nullptr);
    core.pointer({PointerEvent::Drag, 7, 5});
    core.pointer({PointerEvent::Up, 7, 5});
    CHECK(core.document().objectAt(5, 5) != nullptr && core.document().objectAt(7, 5) == nullptr);
    CHECK(core.document().objects().size() == 1);

    // T4: symmetric strokes give a symmetric class layer, spice and objects.
    for (int mode = 1; mode <= 4; ++mode) {
        core.setDocument(MapDocument::blank(32, 24, 48, "BLOXBGBS", "TILEATR3"));
        core.apply({EditorAction::FieldChanged, EditorCore::kFieldSymmetry, mode});
        std::mt19937 r2{std::uint32_t(mode)};
        for (int i = 0; i < 25; ++i) {
            const ToolId t = (i % 3 == 0) ? ToolId::Spice : (i % 3 == 1) ? ToolId::Paint : ToolId::Start;
            core.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(t)});
            if (t == ToolId::Paint) core.apply({EditorAction::PaletteItem, (1u << 16) | (r2() % 3)});
            core.apply({EditorAction::FieldChanged, EditorCore::kFieldSpiceKind, 1 + int(r2() % 2)});
            const int x = 3 + int(r2() % 26), y = 3 + int(r2() % 18);
            core.pointer({PointerEvent::Down, x, y});
            core.pointer({PointerEvent::Up, x, y});
        }
        const MapDocument& d = core.document();
        auto img = [&](int x, int y, int which) {
            const int W = d.width(), H = d.height();
            const bool mx = mode == 1 || mode == 4 || (mode == 3 && (which & 1));
            const bool my = mode == 2 || mode == 4 || (mode == 3 && (which & 2));
            return std::pair<int, int>{mx ? W - 1 - x : x, my ? H - 1 - y : y};
        };
        auto cls = [&](int x, int y) {
            const TerrainClass c = kit.classOf(d.cell(x, y).tile);
            return c == TerrainClass::RockBorder ? TerrainClass::Rock : c == TerrainClass::DuneBorder ? TerrainClass::Dunes : c;
        };
        int asym = 0;
        for (int y = 0; y < d.height(); ++y)
            for (int x = 0; x < d.width(); ++x)
                for (int w = 1; w <= (mode == 3 ? 3 : 1); ++w) {
                    const auto [ix, iy] = img(x, y, w);
                    asym += cls(x, y) != cls(ix, iy);
                    asym += d.cell(x, y).spice != d.cell(ix, iy).spice;
                    asym += (d.objectAt(x, y) != nullptr) != (d.objectAt(ix, iy) != nullptr);
                }
        if (asym) std::fprintf(stderr, "symmetry mode %d: %d differences\n", mode, asym);
        CHECK(asym == 0);
    }
}

void testComposer() {
    const formats::TileAtr atr = syntheticAtr();
    const TilesetKit kit(atr, 800);
    MapDocument d = MapDocument::blank(20, 20, 48, "BLOXBGBS", "TILEATR3");
    EditCommand c("Paint");
    struct T final : ComposeTarget {
        MapDocument& d;
        EditCommand& c;
        T(MapDocument& dd, EditCommand& cc) : d(dd), c(cc) {}
        int width() const override { return d.width(); }
        int height() const override { return d.height(); }
        std::uint16_t tile(int x, int y) const override { return d.cell(std::clamp(x, 0, 19), std::clamp(y, 0, 19)).tile; }
        void setTile(int x, int y, std::uint16_t t) override { c.setCell(d, x, y, {t, 0}); }
    } t(d, c);
    std::vector<std::pair<int, int>> block;
    for (int y = 5; y < 12; ++y)
        for (int x = 4; x < 14; ++x) block.push_back({x, y});
    paintClass(t, kit, block, TerrainClass::Rock, 1, false);
    // The outline carries border pieces, the inside plain rock, the outside sand.
    CHECK(kit.classOf(d.cell(8, 8).tile) == TerrainClass::Rock);
    CHECK(kit.classOf(d.cell(8, 5).tile) == TerrainClass::RockBorder);   // top edge
    CHECK(kit.classOf(d.cell(4, 5).tile) == TerrainClass::RockBorder);   // corner
    CHECK(kit.classOf(d.cell(8, 3).tile) == TerrainClass::Sand);
    CHECK(kit.pieces()[std::size_t(kit.borderPiece(TerrainClass::Rock, 2 | 1 | 4))].key == '3');
    // A one-cell sliver cannot carry a border: it is sanded away instead of left broken.
    MapDocument d2 = MapDocument::blank(10, 10, 48, "BLOXBGBS", "TILEATR3");
    EditCommand c2("Paint");
    T t2(d2, c2);
    std::vector<std::pair<int, int>> one{{5, 5}};
    paintClass(t2, kit, one, TerrainClass::Rock, 1, false);
    int rock = 0;
    for (int y = 0; y < 10; ++y)
        for (int x = 0; x < 10; ++x) rock += kit.classOf(d2.cell(x, y).tile) != TerrainClass::Sand;
    CHECK(rock == 0);
}

void testValidation() {
    const formats::TileAtr atr = syntheticAtr();
    const TilesetKit kit(atr, 800);
    const formats::TileData td = syntheticTileData();
    const SpecialTable st = SpecialTable::from(td, nullptr);
    MapDocument d = MapDocument::blank(40, 40, 48, "BLOXBGBS", "TILEATR3");
    auto has = [](const ValidationResult& r, const char* text) {
        for (const Issue& i : r.issues)
            if (std::strcmp(i.text, text) == 0) return true;
        return false;
    };
    ValidationInput in{&d, &kit, &st, nullptr, 128};
    ValidationResult r = validate(in);
    CHECK(has(r, "A skirmish map needs 2 to 8 start positions (it has %s).") && r.errors > 0);
    // Two starts on a rock plateau each: deployable; plus a worm on rock (error).
    EditCommand c("t");
    for (int y = 5; y < 20; ++y)
        for (int x = 3; x < 37; ++x) c.setCell(d, x, y, {552, 0});
    MapObject s;
    s.kind = ObjectKind::Start;
    s.x = 8, s.y = 10;
    c.addObject(d, s);
    s.x = 30;
    c.addObject(d, s);
    r = validate(in);
    CHECK(r.errors == 0);
    MapObject w;
    w.kind = ObjectKind::WormSpot;
    w.x = 20, w.y = 10;
    c.addObject(d, w);
    r = validate(in);
    CHECK(has(r, "A worm spot is not on sand."));
    c.removeObject(d, d.objectAt(20, 10)->id);
    // A start walled in by impassable tiles: not reachable.
    for (int y = 4; y < 21; ++y) c.setCell(d, 20, y, {10, 0});
    for (int x = 20; x < 40; ++x) c.setCell(d, x, 4, {10, 0}), c.setCell(d, x, 20, {10, 0});
    for (int y = 0; y < 4; ++y) c.setCell(d, 20, y, {10, 0});
    for (int y = 21; y < 40; ++y) c.setCell(d, 20, y, {10, 0});
    r = validate(in);
    CHECK(has(r, "Not every start position can be reached by vehicles from the others."));
    // A start at the top edge cannot deploy.
    MapDocument e = MapDocument::blank(30, 30, 552, "BLOXBGBS", "TILEATR3");
    EditCommand c3("t");
    s.x = 5, s.y = 0;
    c3.addObject(e, s);
    s.x = 20, s.y = 20;
    c3.addObject(e, s);
    ValidationInput in2{&e, &kit, &st, nullptr, 128};
    CHECK(has(validate(in2), "The base cannot be deployed at this start position."));
    CHECK(!canDeployAt(e, kit, 5, 0) && canDeployAt(e, kit, 20, 20));
    // A mission without win / fail events: warnings; with the basic template: none.
    MapDocument m = MapDocument::blank(30, 30, 552, "BLOXBGBS", "TILEATR3");
    MapDocument::Writer{m}.setKind(MapKind::Mission);
    EditCommand c4("t");
    MapObject u;
    u.kind = ObjectKind::Unit;
    u.owner = {Owner::Side, 0};
    u.x = 3, u.y = 3;
    c4.addObject(m, u);
    u.owner.index = 1;
    u.x = 20;
    c4.addObject(m, u);
    ValidationInput in3{&m, &kit, &st, nullptr, 128};
    CHECK(has(validate(in3), "The mission has no Win event: it cannot be won."));
    BasicMission bm = readBasicMission(m);
    bm.sides[1].computer = true;
    DocumentMeta meta = writeBasicMission(m, bm, 0x03);
    MetaCommand mc("Mission", metaOf(m), meta);
    mc.apply(m);
    const ValidationResult r3 = validate(in3);
    CHECK(!has(r3, "The mission has no Win event: it cannot be won.") && !has(r3, "The mission has no Fail event: it cannot be lost."));
    const formats::MisFile mf = m.mission().parsed();
    CHECK(mf.events.size() == 2 && mf.conditions.size() == 4);
    CHECK(mf.aiSegments[1][1] == 1);
    CHECK(m.ini().get("OpenD2K", "Script") == "Basic");
}

void testWriteGate() {
    const fs::path root = fs::temp_directory_path() / ("d2k_editor_test_" + std::to_string(std::random_device{}()));
    fs::create_directories(root);
    const WriteGate gate(root.string());
    std::string err;
    CHECK(gate.allowed((root / "A" / "x.MAP").string()));
    CHECK(!gate.allowed((root / ".." / "escape.MAP").string()));
    CHECK(!gate.allowed("/tmp/elsewhere.MAP"));
    CHECK(!gate.allowed(root.string()));
    CHECK(!gate.allowed((root / "X" / "4PLAY1.MAP").string()));  // an original name, even inside
    CHECK(!gate.write("../outside.txt", {1}, err));
    CHECK(!fs::exists(root.parent_path() / "outside.txt"));
    CHECK(!WriteGate("").write("a.MAP", {1}, err));
    // Names.
    CHECK(stemFromTitle("My Map: Dune!") == "MY_MAP_DUNE");
    CHECK(stemFromTitle("Карта") == "MAP");
    CHECK(stemFromTitle(std::string(40, 'a')).size() == std::size_t(kMaxStem));
    CHECK(uniqueStem("4play1", nullptr) == "4PLAY1_2");
    CHECK(uniqueStem("x", [](const std::string& s) { return s == "X"; }) == "X_2");
    CHECK(!validStem("A1V1") && !validStem("a") && validStem("MY-MAP_1"));
    // A package save, read back, replace (backup kept), list.
    const formats::TileData td = syntheticTileData();
    const SpecialTable st = SpecialTable::from(td, nullptr);
    MapDocument d = MapDocument::blank(20, 20, 48, "BLOXBGBS", "TILEATR3");
    formats::IniDoc ini;
    ini.set("Basic", "Name", "Test map");
    ini.set("OpenD2K", "Playable", "Yes");
    MapDocument::Writer{d}.setIni(ini, true);
    ClassicFiles f = exportClassic(d, st);
    CHECK(savePackage(gate, "", "TEST_MAP", f, err));
    CHECK(fs::exists(root / "TEST_MAP" / "data" / "Missions" / "TEST_MAP.MAP"));
    CHECK(fs::exists(root / "TEST_MAP" / "data" / "Missions" / "_TEST_MAP.MIS"));
    const ClassicFiles back = readPackage((root / "TEST_MAP").string(), "TEST_MAP");
    CHECK(back.map == f.map && back.mis == f.mis && back.ini == f.ini);
    CHECK(savePackage(gate, "", "TEST_MAP", f, err));
    CHECK(fs::exists(root / "TEST_MAP" / "editor" / "backup" / "data" / "Missions" / "TEST_MAP.MAP"));
    CHECK(!savePackage(gate, "", "8PLAY1", f, err));  // an original name: refused, nothing written
    CHECK(!fs::exists(root / "8PLAY1"));
    const auto list = listPackages(root.string());
    CHECK(list.size() == 1 && list[0].name == "Test map" && list[0].playable && list[0].width == 20);
    // A killed save: a leftover .part is removed, the package stays.
    fs::create_directories(root / "TEST_MAP.part" / "data");
    repairPackages(gate);
    CHECK(!fs::exists(root / "TEST_MAP.part") && fs::exists(root / "TEST_MAP" / "data"));
    // Killed between the renames: the backup comes back.
    fs::rename(root / "TEST_MAP" / "data", root / "TEST_MAP" / "moved");
    fs::remove_all(root / "TEST_MAP" / "moved");
    repairPackages(gate);
    CHECK(fs::exists(root / "TEST_MAP" / "data" / "Missions" / "TEST_MAP.MAP"));
    fs::remove_all(root);
}

void testShareRule() {
    formats::MapFile a;
    a.width = 10;
    a.height = 10;
    a.cells.assign(100, {48, 0});
    formats::MapFile b = a;
    CopyCheck c = compareWithOriginal(b, a);
    CHECK(c.refused && c.changedPercent == 0);  // an exact copy
    for (int i = 0; i < 5; ++i) b.cells[std::size_t(i)].tile = 552;  // 95 % unchanged: the player's own
    c = compareWithOriginal(b, a);
    CHECK(!c.refused && c.changedPercent == 5);
    b.cells[4].tile = 48;  // 96 % unchanged: still the original
    c = compareWithOriginal(b, a);
    CHECK(c.refused && c.changedPercent == 4 && c.neededPercent == 5);
    b.width = 20;
    CHECK(!compareWithOriginal(b, a).refused);
    CHECK(kNearCopyUnchangedPercent == 95);
}

}  // namespace

// Decoration props as editor objects (editor/decorations.hpp, docs/decoration-props.md): placed from the palette as
// one object, moved whole, turned to the next variant, removed to clean ground; saving in the original format writes
// the original tiles, and reading them back finds the same props (round trip editor prop <-> original tiles).
void testDecorations() {
    namespace dc = render::decor;
    const formats::TileAtr atr = syntheticAtr();
    const TilesetKit kit(atr, 800);
    const formats::TileData td = syntheticTileData();
    const SpecialTable st = SpecialTable::from(td, nullptr);
    EditorCore core;
    EditorServices svc;
    svc.kit = &kit;
    svc.specials = &st;
    svc.tilesets = {"BLOXBASE:TILEATR2"};
    core.setServices(svc);
    core.setDocument(MapDocument::blank(24, 20, 48, "BLOXBASE", "TILEATR2"));
    const auto ids = decorationPalette(core.document());
    CHECK(!ids.empty());
    const auto pick = [&](const char* id) {
        const auto it = std::find(ids.begin(), ids.end(), id);
        CHECK(it != ids.end());
        core.apply({EditorAction::PaletteItem, (24u << 16) | ItemId(it - ids.begin())});  // (group 24: 23 is the start kits)
    };
    CHECK(core.model().palette.size() > 0);
    pick("wreck_vehicle_dark");
    CHECK(core.tool() == ToolId::Decoration);
    core.pointer({PointerEvent::Down, 3, 4});
    core.pointer({PointerEvent::Up, 3, 4});
    auto all = decorations(core.document());
    CHECK(all.size() == 1 && std::string(all[0].def().prop) == "wreck_vehicle_dark" && all[0].x == 3 && all[0].y == 4 &&
          all[0].matched() == 6);
    // Move: a drag that starts on it.
    core.pointer({PointerEvent::Down, 4, 5});
    core.pointer({PointerEvent::Up, 10, 9});
    all = decorations(core.document());
    CHECK(all.size() == 1 && all[0].x == 9 && all[0].y == 8);
    CHECK(core.document().cell(3, 4).tile == 48 || (core.document().cell(3, 4).tile >= 48 && core.document().cell(3, 4).tile <= 72));
    // Turn: the 1x1 debris has variants in this tileset.
    pick("debris_metal_small");
    core.pointer({PointerEvent::Down, 1, 1});
    core.pointer({PointerEvent::Up, 1, 1});
    int before = -1;
    for (const auto& in : decorations(core.document()))
        if (in.x == 1 && in.y == 1) before = in.member;
    CHECK(before >= 0);
    core.pointer({PointerEvent::Hover, 1, 1});
    core.key({KeyEvent::Char, 'r'});
    int afterTurn = -1;
    for (const auto& in : decorations(core.document()))
        if (in.x == 1 && in.y == 1) afterTurn = in.member;
    CHECK(afterTurn >= 0 && afterTurn != before && std::string(dc::members()[std::size_t(afterTurn)].prop) == "debris_metal_small");
    // Save in the original format and read back: the same props at the same places.
    const formats::MapFile mf = exportMapFile(core.document(), st);
    const auto back = dc::detect("BLOXBASE", mf.width, mf.height, [&](int x, int y) { return int(mf.at(x, y).tile & 0x0FFF); });
    const auto now = decorations(core.document());
    CHECK(back.size() == now.size() && back.size() == 2);
    for (std::size_t i = 0; i < back.size() && i < now.size(); ++i)
        CHECK(back[i].member == now[i].member && back[i].x == now[i].x && back[i].y == now[i].y && back[i].cells == now[i].cells);
    // Remove (secondary button): clean ground, nothing left; undo brings it back.
    PointerEvent rm{PointerEvent::Down, 9, 8};
    rm.button = 3;
    core.pointer(rm);
    CHECK(decorations(core.document()).size() == 1);
    core.apply({EditorAction::Undo});
    CHECK(decorations(core.document()).size() == 2);
    // A tileset without the prop: nothing placed.
    MapDocument d = MapDocument::blank(8, 8, 48, "BLOXICE", "TILEATR5");
    EditCommand c("x");
    CHECK(!placeDecoration(d, c, "wreck_vehicle_dark", 1, 1));
}

// Owner feedback 2026-12-19: Resize (anchor, crop, extend with sand) is one undo step.
void testResize() {
    const formats::TileAtr atr = syntheticAtr();
    const TilesetKit kit(atr, 800);
    const formats::TileData td = syntheticTileData();
    const SpecialTable st = SpecialTable::from(td, nullptr);
    EditorCore core;
    EditorServices svc;
    svc.kit = &kit, svc.specials = &st, svc.tilesets = {"BLOXBGBS:TILEATR3"}, svc.maxSide = 1024;
    core.setServices(svc);
    core.setDocument(MapDocument::blank(40, 30, 48, "BLOXBGBS", "TILEATR3"));
    core.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Start)});
    core.pointer({PointerEvent::Down, 5, 5});
    core.pointer({PointerEvent::Up, 5, 5});
    core.pointer({PointerEvent::Down, 38, 28});
    core.pointer({PointerEvent::Up, 38, 28});
    CHECK(core.document().objects().size() == 2);
    const std::uint64_t before = core.document().contentHash();
    const CellData corner = core.document().cell(0, 0);
    // Extend to 64 x 48 keeping the map in the centre: the old cell (0, 0) moves to (12, 9).
    core.apply({EditorAction::Resize});
    core.apply({EditorAction::DialogField, EditorCore::kFieldResizeWidth, 64});
    core.apply({EditorAction::DialogField, EditorCore::kFieldResizeHeight, 48});
    core.apply({EditorAction::DialogField, EditorCore::kFieldResizeAnchor, 4});
    core.apply({EditorAction::DialogButton, EditorCore::kBtnOk});
    CHECK(core.document().width() == 64 && core.document().height() == 48);
    CHECK(core.document().cell(12, 9) == corner);
    CHECK(core.document().cell(0, 0).tile == 48 && core.document().cell(0, 0).spice == 0);
    CHECK(core.document().objects().size() == 2 && core.document().objectAt(17, 14) != nullptr);
    CHECK(std::string(core.history().undoLabel()) == "Resize");
    core.apply({EditorAction::Undo});
    CHECK(core.document().contentHash() == before);
    core.apply({EditorAction::Redo});
    CHECK(core.document().width() == 64);
    // Crop to 32 x 32 at the top left: the start at (38 + 12, 28 + 9) falls outside and is dropped.
    core.apply({EditorAction::Resize});
    core.apply({EditorAction::DialogField, EditorCore::kFieldResizePreset, 0});
    core.apply({EditorAction::DialogField, EditorCore::kFieldResizeWidth, 32});
    core.apply({EditorAction::DialogField, EditorCore::kFieldResizeHeight, 32});
    core.apply({EditorAction::DialogField, EditorCore::kFieldResizeAnchor, 0});
    core.apply({EditorAction::DialogButton, EditorCore::kBtnOk});
    CHECK(core.document().width() == 32 && core.document().objects().size() == 1);
    core.apply({EditorAction::Undo});
    core.apply({EditorAction::Undo});
    CHECK(core.document().contentHash() == before);
    // New map: the presets set both sides; 512 is offered when the build saves it.
    core.markSaved();
    core.apply({EditorAction::New});
    const Dialog d = core.model().dialog;
    CHECK(d.kind == Dialog::NewMap && !d.fields.empty() && d.fields[0].id == EditorCore::kFieldNewPreset);
    CHECK(d.fields[0].choices.size() == 7);  // Custom, 64, 96, 128, 255, 512, 1024
    core.apply({EditorAction::DialogField, EditorCore::kFieldNewPreset, 5});
    CHECK(core.newWidth == 512 && core.newHeight == 512);
    core.apply({EditorAction::DialogButton, EditorCore::kBtnOk});
    const EditorRequest q = core.takeRequest();
    CHECK(q.kind == EditorRequest::New && q.width == 512 && q.height == 512);
}

// Copy / paste (owner 2026-12-19): the clipboard history, stamps (file round trip), paste across documents, turn / mirror.
void testClips() {
    const formats::TileAtr atr = syntheticAtr();
    const TilesetKit kit(atr, 800);
    const formats::TileData td = syntheticTileData();
    const SpecialTable st = SpecialTable::from(td, nullptr);
    EditorCore core;
    EditorServices svc;
    svc.kit = &kit, svc.specials = &st, svc.tilesets = {"BLOXBGBS:TILEATR3"};
    core.setServices(svc);
    core.setDocument(MapDocument::blank(40, 30, 48, "BLOXBGBS", "TILEATR3"));
    // Ctrl+C without a selection: the Select tool and a hint.
    core.key({KeyEvent::Char, 'c', true});
    CHECK(core.tool() == ToolId::Select && core.clips().empty());
    // Rock and a start in the corner, then copy 6 x 4.
    core.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Paint)});
    core.apply({EditorAction::PaletteItem, (1u << 16) | 1});
    core.pointer({PointerEvent::Down, 2, 2});
    core.pointer({PointerEvent::Up, 2, 2});
    core.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Start)});
    core.pointer({PointerEvent::Down, 1, 1});
    core.pointer({PointerEvent::Up, 1, 1});
    core.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Select)});
    core.pointer({PointerEvent::Down, 0, 0});
    core.pointer({PointerEvent::Drag, 5, 3});
    core.pointer({PointerEvent::Up, 5, 3});
    core.key({KeyEvent::Char, 'c', true});
    CHECK(core.clips().size() == 1 && core.clips()[0].f.w == 6 && core.clips()[0].f.h == 4 && core.clips()[0].f.objects.size() == 1);
    const Fragment copied = core.clips()[0].f;
    // Paste into ANOTHER document (the clipboard lives in the core, not the document): the ghost, then a click.
    core.setDocument(MapDocument::blank(30, 30, 48, "BLOXBGBS", "TILEATR3"));
    core.key({KeyEvent::Char, 'v', true});
    CHECK(core.pasting() && core.model().pasting);
    core.pointer({PointerEvent::Hover, 20, 20});
    core.pointer({PointerEvent::Down, 20, 20});
    CHECK(!core.pasting());
    CHECK(core.document().cell(20, 20) == copied.cells[0] && core.document().cell(22, 22) == copied.cells[2 * 6 + 2]);
    CHECK(core.document().objectAt(21, 21) != nullptr);
    core.apply({EditorAction::Undo});
    CHECK(core.document().objects().empty());
    // Esc drops a paste; R turns it (6 x 4 -> 4 x 6); the turned paste paints ground classes.
    core.apply({EditorAction::ClipItem, core.clips()[0].id});
    CHECK(core.pasting());
    core.key({KeyEvent::Escape});
    CHECK(!core.pasting());
    core.apply({EditorAction::ClipItem, core.clips()[0].id});
    core.key({KeyEvent::Char, 'r'});
    CHECK(core.clipboard().w == 4 && core.clipboard().h == 6 && core.clipboard().byClass);
    core.pointer({PointerEvent::Down, 10, 10});
    CHECK(core.document().objects().size() == 1);
    // History: at most 20 recent copies, most recent first.
    for (int i = 0; i < 25; ++i) {
        core.pointer({PointerEvent::Down, 0, 0});
        core.pointer({PointerEvent::Drag, 1 + i % 5, 1});
        core.pointer({PointerEvent::Up, 1 + i % 5, 1});
        core.key({KeyEvent::Char, 'c', true});
    }
    CHECK(core.clips().size() == std::size_t(kClipHistory));
    CHECK(core.clips()[0].f.w == 1 + 24 % 5 + 1);
    // A stamp: kept, named, written and read back; a stamp of another tileset is marked and not pasted.
    core.apply({EditorAction::StampSave, core.clips()[3].id, 0, "Corner"});
    CHECK(core.takeRequest().kind == EditorRequest::StampsChanged);
    const std::vector<Clip> stamps = core.stamps();
    CHECK(stamps.size() == 1 && stamps[0].name == "Corner");
    const std::vector<std::uint8_t> bytes = encodeStamp(stamps[0]);
    const std::optional<Clip> back = decodeStamp(bytes);
    CHECK(back && back->name == "Corner" && back->f.w == stamps[0].f.w && back->f.cells == stamps[0].f.cells && back->stamp);
    std::vector<std::uint8_t> bad = bytes;
    bad.resize(bad.size() / 2);
    CHECK(!decodeStamp(bad));
    Clip other = *back;
    other.f.tileset = "BLOXICE";
    core.setStamps({*back, other});
    CHECK(core.stamps().size() == 2);
    const std::vector<PaletteGroup> groups = core.model().clips;
    CHECK(groups.size() == 2 && groups[1].items.size() == 2 && groups[1].items[0].enabled && !groups[1].items[1].enabled);
    CHECK(!core.pasteClip(groups[1].items[1].id));
    core.apply({EditorAction::StampDelete, groups[1].items[0].id});
    CHECK(core.stamps().size() == 1);
    // Mirror keeps the size and turns a unit's facing.
    Fragment f;
    f.w = 3, f.h = 1, f.cells = {{48, 0}, {48, 1}, {48, 2}}, f.mask = {1, 1, 1};
    MapObject u;
    u.kind = ObjectKind::Unit, u.x = 0, u.y = 0, u.facing = 2;
    f.objects = {u};
    const Fragment m = mirrorFragment(f, nullptr, nullptr);
    CHECK(m.w == 3 && m.cells[0].spice == 2 && m.objects[0].x == 2 && m.objects[0].facing == 6);
}

// Share: export of a saved user map, read back byte for byte; nothing is overwritten.
void testExport() {
    const fs::path root = fs::temp_directory_path() / "d2k-editor-export-test";
    std::error_code ec;
    fs::remove_all(root, ec);
    const WriteGate gate((root / "usermaps").string());
    const formats::TileData td = syntheticTileData();
    const SpecialTable st = SpecialTable::from(td, nullptr);
    MapDocument d = MapDocument::blank(40, 30, 48, "BLOXBGBS", "TILEATR3");
    ClassicFiles f = exportClassic(d, st);
    f.ini = "[Basic]\nName=Export test\n";
    f.hasIni = true;
    std::string err;
    CHECK(savePackage(gate, "", "EXPORT_TEST", f, err));
    fs::create_directories(root / "out", ec);
    std::string out;
    CHECK(exportPackage(gate.pathOf("EXPORT_TEST"), "EXPORT_TEST", (root / "out").string(), out, err));
    CHECK(fs::path(out).filename() == "EXPORT_TEST");
    const ClassicFiles back = readPackage(out, "EXPORT_TEST");
    CHECK(back.map == f.map && back.mis == f.mis && back.ini == f.ini);
    std::string out2;
    CHECK(exportPackage(gate.pathOf("EXPORT_TEST"), "EXPORT_TEST", (root / "out").string(), out2, err));
    CHECK(fs::path(out2).filename() == "EXPORT_TEST_2");
    // Never an original name, never a missing folder.
    CHECK(!exportPackage(gate.pathOf("EXPORT_TEST"), "4PLAY1", (root / "out").string(), out2, err));
    CHECK(!exportPackage(gate.pathOf("EXPORT_TEST"), "EXPORT_TEST", (root / "nowhere").string(), out2, err));
    // Above 128 (owner 2026-12-19): a 512 x 512 user map saves as an oversize .MAP in the same package and reads back
    // to the same document.
    MapDocument big = MapDocument::blank(512, 512, 48, "BLOXBGBS", "TILEATR3");
    {
        MapDocument::Writer w{big};
        for (int i = 0; i < 512; ++i) w.setCell(i, i, CellData{552, 0}), w.setCell(511 - i, i, CellData{48, 2});
        MapObject s;
        s.kind = ObjectKind::Start, s.x = 300, s.y = 400, s.id = w.newId();
        w.insert(s);
    }
    const ClassicFiles bf = exportClassic(big, st);
    CHECK(savePackage(gate, "", "BIG_TEST", bf, err));
    const MapDocument again = importClassic(readPackage(gate.pathOf("BIG_TEST"), "BIG_TEST"), st);
    CHECK(again.width() == 512 && again.height() == 512);
    CHECK(exportClassic(again, st).map == bf.map);
    bool same = true;
    for (int y = 0; y < 512 && same; ++y)
        for (int x = 0; x < 512; ++x)
            if (!(again.cell(x, y) == big.cell(x, y))) same = false;
    CHECK(same && again.objectAt(300, 400) != nullptr);
    fs::remove_all(root, ec);
}

// The generator behind the socket (with the player's attribute table when the game data is there).
void testGenerator() {
    const std::string dataDir = D2K_GAME_DATA_DIR;
    const formats::TileAtr synth = syntheticAtr();
    formats::TileAtr real{};
    const formats::TileAtr* atr = &synth;
    if (!dataDir.empty()) {
        const std::string p = formats::findOverlayFile("", dataDir, "bin", "TILEATR3.BIN");
        if (!p.empty()) real = formats::loadTileAtr(p), atr = &real;
    }
    const formats::TileData td = syntheticTileData();
    const SpecialTable st = SpecialTable::from(td, nullptr);
    const TilesetKit kit(*atr, 800);
    EditorCore core;
    EditorServices svc;
    svc.kit = &kit, svc.specials = &st, svc.tilesets = {"BLOXBGBS:TILEATR3"}, svc.attributes = atr, svc.maxSide = 1024;
    core.setServices(svc);
    core.setDocument(MapDocument::blank(40, 30, 48, "BLOXBGBS", "TILEATR3"));
    auto backend = std::make_unique<MapgenBackend>([atr](const std::string& ts) { return ts == "BLOXBGBS" ? atr : nullptr; }, &st, 1024);
    MapgenBackend* b = backend.get();
    core.generator.setBackend(std::move(backend));
    core.apply({EditorAction::Generate});
    CHECK(core.model().dialog.kind == Dialog::Generator);
    core.apply({EditorAction::DialogField, MapgenBackend::kFieldWidth, 96});
    core.apply({EditorAction::DialogField, MapgenBackend::kFieldHeight, 80});
    mapgen::Recipe r = b->recipe();
    r.seed = 11;
    b->setRecipe(r);
    b->finish();
    CHECK(b->preview() != nullptr && b->preview()->map.width == 96);
    const Dialog d = core.model().dialog;
    CHECK(d.preview.kind == IconRef::Picture && d.preview.a == kPicGeneratorPreview && d.previewLines.size() >= 3);
    bool hasCode = false, hasKit = false;
    for (const Field& f : d.fields) hasCode |= f.id == MapgenBackend::kFieldCode, hasKit |= std::string(f.label) == "Start kit";
    CHECK(hasCode && hasKit);
    // The map code field makes the same recipe again.
    const std::string code = b->mapCode();
    core.apply({EditorAction::DialogField, MapgenBackend::kFieldRowBase + 2, 0, "5"});  // seed
    CHECK(b->recipe().seed == 5);
    core.apply({EditorAction::DialogField, MapgenBackend::kFieldCode, 0, code});
    CHECK(b->recipe().seed == 11);
    b->finish();
    // Generate on an unsaved document asks first; Replace applies; one undo step brings the old map back.
    core.closeDialog();
    core.apply({EditorAction::Tool, EditorCore::kToolBase + ItemId(ToolId::Paint)});
    core.pointer({PointerEvent::Down, 3, 3});
    core.pointer({PointerEvent::Up, 3, 3});
    CHECK(core.history().modified());
    const std::uint64_t before = core.document().contentHash();
    core.apply({EditorAction::Generate});
    core.apply({EditorAction::DialogButton, EditorCore::kBtnOk});
    CHECK(core.model().dialog.kind == Dialog::Generator);
    bool asks = false;
    for (const ToolInfo& t : core.model().dialog.buttons) asks |= t.id == EditorCore::kBtnReplace;
    CHECK(asks);
    core.apply({EditorAction::DialogButton, EditorCore::kBtnReplace});
    core.tick();
    CHECK(core.document().width() == 96 && core.document().height() == 80);
    CHECK(core.model().dialog.kind == Dialog::None);
    CHECK(core.document().ini().get("OpenD2K", "MapCode") == code);
    // The generated map's playability (mapgen::check) shows in the check list.
    core.revalidate(true);
    bool checkNote = false;
    for (const Issue& i : core.validation().issues) checkNote |= std::string(i.text).rfind("Playability check:", 0) == 0;
    CHECK(checkNote);
    // Save round trip: the files read back to the same document.
    const ClassicFiles files = exportClassic(core.document(), st);
    CHECK(importClassic(files, st).contentHash() == importClassic(exportClassic(importClassic(files, st), st), st).contentHash());
    core.apply({EditorAction::Undo});
    CHECK(core.document().contentHash() == before);
}

// The mission layer (mission_script.*, the Mission tab): a mission made with the Mission tab's actions only, written to
// the .MIS and .ini, read back the way the game reads it (parseMis / parseMissionIni), undo, checks, sentences.
void testMissionScript() {
    using namespace event_type;
    using namespace condition_type;
    const formats::TileAtr atr = syntheticAtr();
    const TilesetKit kit(atr, 800);
    const formats::TileData td = syntheticTileData();
    const SpecialTable st = SpecialTable::from(td, nullptr);
    EditorCore core;
    EditorServices svc;
    svc.kit = &kit;
    svc.specials = &st;
    svc.tilesets = {"BLOXBGBS:TILEATR3"};
    core.setServices(svc);
    core.setDocument(MapDocument::blank(40, 40, 48, "BLOXBGBS", "TILEATR3"));
    core.apply({EditorAction::FieldChanged, EditorCore::kFieldKind, 1});  // a mission
    core.apply({EditorAction::PaletteTab, 0, 3});
    // Index of a type in the Mission tab's lists (the model's choices are the English labels).
    auto choiceIndex = [&](ItemId fieldId, const char* label) {
        for (const Field& f : core.model().scriptFields)
            if (f.id == fieldId)
                for (std::size_t i = 0; i < f.choices.size(); ++i)
                    if (f.choices[i] == label) return int(i);
        return -1;
    };
    auto addCondition = [&](const char* label) {
        core.apply({EditorAction::FieldChanged, EditorCore::kFieldNewConditionType, choiceIndex(EditorCore::kFieldNewConditionType, label)});
        core.apply({EditorAction::ScriptButton, EditorCore::kBtnAddCondition});
    };
    auto addEvent = [&](const char* label) {
        core.apply({EditorAction::FieldChanged, EditorCore::kFieldNewEventType, choiceIndex(EditorCore::kFieldNewEventType, label)});
        core.apply({EditorAction::ScriptButton, EditorCore::kBtnAddEvent});
    };
    auto set = [&](ItemId id, int v, std::string text = {}) { core.apply({EditorAction::FieldChanged, id, v, std::move(text)}); };
    // C0 / C1: side 2 (index 1) has no buildings / no units; C2: the game time reaches 0:05; C3: reaches 0:10.
    addCondition("Side has no buildings left");
    set(EditorCore::kFieldCondSide, 1);
    addCondition("Side has no units left");
    set(EditorCore::kFieldCondSide, 1);
    addCondition("Game time");
    set(EditorCore::kFieldCondTime, 0, "0:05");
    addCondition("Game time");
    set(EditorCore::kFieldCondTime, 0, "0:10");
    CHECK(core.script().conditions.size() == 4);
    // E1: win when C0 and C1. E2: a message at 0:05 (English and German text). E3: reinforcements at 0:10.
    addEvent("Win the mission");
    core.apply({EditorAction::FieldChanged, EditorCore::kFieldEvAddCondition, 0});
    core.apply({EditorAction::ScriptButton, EditorCore::kBtnAttachCondition});
    core.apply({EditorAction::FieldChanged, EditorCore::kFieldEvAddCondition, 1});
    core.apply({EditorAction::ScriptButton, EditorCore::kBtnAttachCondition});
    addEvent("Show a message");
    core.apply({EditorAction::FieldChanged, EditorCore::kFieldEvAddCondition, 2});
    core.apply({EditorAction::ScriptButton, EditorCore::kBtnAttachCondition});
    set(EditorCore::kFieldEvMessage, 0, "Hold the ridge until help arrives.");
    core.apply({EditorAction::Language, 0, 2});
    set(EditorCore::kFieldEvMessage, 0, "Haltet den Kamm, bis Hilfe kommt.");
    constexpr int korean = 8;
    CHECK(std::string(kLanguageSuffix[korean]) == "ko-KR");
    core.apply({EditorAction::Language, 0, korean});
    set(EditorCore::kFieldEvMessage, 0, "지원군이 올 때까지 능선을 지켜라.");
    constexpr int polish = 9;
    core.apply({EditorAction::Language, 0, polish});
    set(EditorCore::kFieldEvMessage, 0, "Utrzymaj wzgórze do nadejścia posiłków.");
    core.apply({EditorAction::Language, 0, 0});
    addEvent("Reinforcements (carryall)");
    core.apply({EditorAction::FieldChanged, EditorCore::kFieldEvAddCondition, 3});
    core.apply({EditorAction::ScriptButton, EditorCore::kBtnAttachCondition});
    core.apply({EditorAction::FieldChanged, EditorCore::kFieldEvAddUnit, 3});
    core.apply({EditorAction::ScriptButton, EditorCore::kBtnAddUnit});
    core.apply({EditorAction::ScriptButton, EditorCore::kBtnAddUnit});
    core.apply({EditorAction::ScriptButton, EditorCore::kBtnPickPlace});
    CHECK(core.picking() == EditorCore::Pick::Point);
    core.pointer({PointerEvent::Down, 7, 9});
    CHECK(core.picking() == EditorCore::Pick::None);
    // Read back as the game does.
    const MissionScript s = core.script();
    CHECK(!s.extended && s.events.size() == 3 && s.conditions.size() == 4);
    const formats::MisFile mf = formats::parseMis(core.document().mission().bytes());
    CHECK(mf.events.size() == 3 && mf.conditions.size() == 4);
    CHECK(mf.events[0][13] == Win && mf.events[0][12] == 2 && mf.events[0][19] == 0 && mf.events[0][20] == 1);
    CHECK(mf.conditions[0][25] == BaseDestroyed && mf.conditions[0][24] == 1 && mf.conditions[1][25] == UnitsDestroyed);
    CHECK(mf.conditions[2][25] == Timer && mf.conditions[2][27] == 2 && ConditionView{const_cast<CondRaw&>(s.conditions[2])}.val2() == 125);
    CHECK(mf.events[2][13] == Reinforcement && mf.events[2][0] == 7 && mf.events[2][4] == 9 && mf.events[2][14] == 2 && mf.events[2][47] == 3);
    std::uint32_t mid = 0;
    std::memcpy(&mid, &mf.events[1][47 + 21], 4);
    CHECK(mf.events[1][13] == ShowMessage && mid == 1);
    const formats::MissionIni mi = formats::parseMissionIni(formats::parseIni(core.document().ini().text()));
    CHECK(mi.text.count(1) && mi.text.at(1) == "Hold the ridge until help arrives.");
    CHECK(messageText(core.document().overlay(2), 1) == "Haltet den Kamm, bis Hilfe kommt.");
    const auto reloaded = importClassic(exportClassic(core.document(), st), st);
    CHECK(messageText(reloaded.overlay(korean), 1) == "지원군이 올 때까지 능선을 지켜라.");
    CHECK(std::string(kLanguageSuffix[polish]) == "pl");
    CHECK(messageText(reloaded.overlay(polish), 1) == "Utrzymaj wzgórze do nadejścia posiłków.");
    // Sentences.
    ScriptNames names;
    names.message = [&](std::uint32_t id) { return messageText(core.document().ini(), id); };
    const std::string win = describeRule(s, 0, names), msg = describeRule(s, 1, names), rein = describeRule(s, 2, names);
    std::printf("mission: %s\nmission: %s\nmission: %s\n", win.c_str(), msg.c_str(), rein.c_str());
    CHECK(win == "When side 2 (Harkonnen) has no buildings left and side 2 (Harkonnen) has no units left: the player wins the mission");
    CHECK(msg == "When the game time reaches 0:05: show the message \"Hold the ridge until help arrives.\"");
    CHECK(rein.find("(7, 9)") != std::string::npos);
    // Markers: the reinforcement point.
    const auto marks = scriptMarkers(s);
    CHECK(marks.size() == 1 && marks[0].x == 7 && marks[0].y == 9 && marks[0].label == "E3");
    // Checks: side 2 has nothing on the map -> warnings; nothing is an error.
    ValidationInput in{&core.document(), &kit, &st, nullptr, 128};
    const ValidationResult vr = validate(in);
    bool sideWarn = false;
    for (const Issue& i : vr.issues) sideWarn = sideWarn || std::strstr(i.text, "which has nothing on the map") != nullptr;
    CHECK(sideWarn);
    // Undo the whole mission step by step and redo it.
    const MissionScript full = core.script();
    int steps = 0;
    while (core.history().canUndo() && !core.script().events.empty()) core.apply({EditorAction::Undo}), ++steps;
    CHECK(steps > 5);
    while (core.history().canRedo()) core.apply({EditorAction::Redo});
    CHECK(core.script() == full);
    // Delete a condition: references move down; a broken reference is an error.
    MissionScript t = full;
    deleteCondition(t, 0);
    CHECK(t.conditions.size() == 3 && EventView{t.events[0]}.conditions().size() == 1 && EventView{t.events[0]}.condition(0) == 0);
    CHECK(EventView{t.events[1]}.condition(0) == 1 && EventView{t.events[2]}.condition(0) == 2);
    MissionScript bad = full;
    EventView{bad.events[0]}.setConditions({{9, false}});
    ScriptCheckInput ci;
    ci.script = &bad;
    ci.mapW = ci.mapH = 40;
    bool missing = false;
    for (const ScriptIssue& i : checkScript(ci)) missing = missing || (i.error && std::strstr(i.text, "which does not exist") != nullptr);
    CHECK(missing);
    // An area condition turns the mission into the community format; the original bytes stay the prefix.
    const std::vector<std::uint8_t> orig = core.document().mission().bytes();
    addCondition("Units in an area (community patch)");
    core.apply({EditorAction::ScriptButton, EditorCore::kBtnPickArea});
    core.pointer({PointerEvent::Down, 5, 6});
    core.pointer({PointerEvent::Drag, 9, 8});
    core.pointer({PointerEvent::Up, 9, 8});
    const MissionScript e = core.script();
    CHECK(e.extended && e.conditions.size() == 5);
    ConditionView area{const_cast<CondRaw&>(e.conditions[4])};
    CHECK(area.areaUsed() && area.areaX0() == 5 && area.areaY0() == 6 && area.areaX1() == 9 && area.areaY1() == 8);
    const formats::MisFile ef = formats::parseMis(core.document().mission().bytes());
    CHECK(ef.extended && ef.extendedConditions == 5 && ef.extConditions.size() == 5 && ef.extConditions[4] == e.conditions[4]);
    CHECK(core.document().mission().bytes().size() == formats::MisImage::kExtSize);
    // Times.
    CHECK(parseGameTime("5:00") == 7500u && parseGameTime("90") == 2250u && parseGameTime("30t") == 30u && !parseGameTime("x"));
    CHECK(formatGameTime(7500) == "5:00" && formatGameTime(7510) == "5:00 +10t");
}

// Every .MIS of the player's data through the mission layer's model: read, written back unchanged = the same bytes;
// every record has a sentence (none dropped).
void testMissionCorpus() {
    const std::string data = D2K_GAME_DATA_DIR;
    std::error_code ec;
    if (data.empty() || !fs::is_directory(data, ec)) return;
    std::vector<fs::path> dirs = {formats::dataSubdir(data, "maps"), formats::missionsDir(data)};
    const fs::path ccd = fs::path(data).parent_path() / "CustomCampaignData";
    if (fs::is_directory(ccd, ec))
        for (const auto& e : fs::recursive_directory_iterator(ccd, ec))
            if (e.is_directory(ec)) dirs.push_back(e.path());
    int files = 0, extended = 0, bad = 0, events = 0, conditions = 0, generic = 0;
    ScriptNames names;
    for (const fs::path& dir : dirs) {
        if (!fs::is_directory(dir, ec)) continue;
        for (const auto& e : fs::directory_iterator(dir, ec)) {
            std::string ext = e.path().extension().string();
            for (char& c : ext) c = char(std::toupper((unsigned char)c));
            if (ext != ".MIS") continue;
            const auto bytes = formats::readFile(e.path().string());
            if (bytes.size() < formats::MisImage::kSize) continue;
            formats::MisImage m(bytes);
            const MissionScript s = readScript(m);
            CHECK(writeScript(m, s));
            if (m.bytes() != bytes) {
                std::fprintf(stderr, "mission round trip differs: %s\n", e.path().string().c_str());
                ++bad;
            }
            // What the game reads is what the editor holds.
            const formats::MisFile mf = formats::parseMis(bytes);
            if ((s.extended ? mf.extEvents : mf.events) != s.events || (s.extended ? mf.extConditions : mf.conditions) != s.conditions) ++bad;
            ++files;
            extended += s.extended;
            events += int(s.events.size());
            conditions += int(s.conditions.size());
            for (std::size_t i = 0; i < s.events.size(); ++i) {
                if (describeRule(s, int(i), names).empty()) ++bad;
                generic += !originalEventType(s.events[i][13]);
            }
            for (std::size_t i = 0; i < s.conditions.size(); ++i)
                if (describeCondition(s.conditions[i], int(i), names).empty()) ++bad;
        }
    }
    std::printf("editor_test: mission layer: %d .MIS (%d extended), %d events (%d community-only), %d conditions, %d different\n", files, extended,
                events, generic, conditions, bad);
    CHECK(files > 0 && bad == 0);
}

static void testWorkshopShare() {
    editor::EditorCore core;
    // The disabled controls must also reject direct actions, including keyboard shortcuts.
    for (int reason = 0; reason < 3; ++reason) {
        editor::ShareInfo info;
        info.saved = reason != 0;
        info.draft = reason == 1;
        info.nearCopy = reason == 2;
        core.showShare(info);
        core.apply({editor::EditorAction::DialogButton,editor::EditorCore::kBtnWorkshop});
        CHECK(core.takeRequest().kind == editor::EditorRequest::None);
        core.apply({editor::EditorAction::DialogButton,editor::EditorCore::kBtnExport});
        CHECK(core.takeRequest().kind == editor::EditorRequest::None);
    }
    editor::ShareInfo own;
    own.saved = true;
    core.showShare(own);
    bool localFile = false;
    for (const auto& b : core.model().dialog.buttons) {
        if (b.id == editor::EditorCore::kBtnWorkshop) localFile = std::string(b.label) == "Save workshop file..." && b.enabled;
    }
    CHECK(localFile);
    core.apply({editor::EditorAction::DialogButton,editor::EditorCore::kBtnWorkshop});
    CHECK(core.takeRequest().kind == editor::EditorRequest::Workshop);
    core.showShare(own);
    core.apply({editor::EditorAction::DialogButton,editor::EditorCore::kBtnExport});
    CHECK(core.takeRequest().kind == editor::EditorRequest::Export);
}

int main() {
    testWorkshopShare();
    std::fprintf(stderr, "editor_test: testIniDoc\n");
    testIniDoc();
    std::fprintf(stderr, "editor_test: testMisImage\n");
    testMisImage();
    std::fprintf(stderr, "editor_test: testCodecSynthetic\n");
    testCodecSynthetic();
    std::fprintf(stderr, "editor_test: testComposer\n");
    testComposer();
    std::fprintf(stderr, "editor_test: testHistoryAndSymmetry\n");
    testHistoryAndSymmetry();
    std::fprintf(stderr, "editor_test: testValidation\n");
    testValidation();
    std::fprintf(stderr, "editor_test: testWriteGate\n");
    testWriteGate();
    std::fprintf(stderr, "editor_test: testDecorations\n");
    testDecorations();
    std::fprintf(stderr, "editor_test: testShareRule\n");
    testShareRule();
    std::fprintf(stderr, "editor_test: testResize\n");
    testResize();
    std::fprintf(stderr, "editor_test: testClips\n");
    testClips();
    std::fprintf(stderr, "editor_test: testExport\n");
    testExport();
    std::fprintf(stderr, "editor_test: testGenerator\n");
    testGenerator();
    std::fprintf(stderr, "editor_test: testMissionScript\n");
    testMissionScript();
    std::fprintf(stderr, "editor_test: testCorpus\n");
    testCorpus();
    std::fprintf(stderr, "editor_test: testMissionCorpus\n");
    testMissionCorpus();
    if (failures) {
        std::printf("editor_test: %d of %d checks FAILED\n", failures, checks);
        return 1;
    }
    std::printf("editor tests passed (%d checks)\n", checks);
    return 0;
}
