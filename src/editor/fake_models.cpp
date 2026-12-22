// Canned models for the chrome (spec 6.16 "Working in parallel"): every kind of panel and dialog with plausible
// content, no game data. `d2k --menu-screenshot FILE --menu-page editor-<name>` draws them through the chrome.
#include "editor/ui_model.hpp"

namespace d2k::editor {

namespace {
Field field(Field::Kind k, ItemId id, const char* label, int v = 0, int lo = 0, int hi = 0, std::vector<std::string> choices = {},
            std::string text = {}) {
    Field f;
    f.kind = k;
    f.id = id;
    f.label = label;
    f.value = v;
    f.lo = lo;
    f.hi = hi;
    f.choices = std::move(choices);
    f.text = std::move(text);
    return f;
}
ToolInfo tool(ItemId id, const char* label, Symbol s, const char* key, bool active = false, bool enabled = true) {
    return {id, label, {IconRef::Symbol, s, 0}, key, active, enabled};
}

EditorModel workspace() {
    EditorModel m;
    m.title = "Twin Plateaus";
    m.where = "User maps / TWIN_PLATEAUS";
    m.modified = true;
    m.width = 96;
    m.height = 64;
    m.players = 2;
    m.tileset = "BLOXBGBS";
    const struct {
        const char* l;
        Symbol s;
        const char* k;
    } tools[] = {{"Paint", kSymPaint, "B"},           {"Spice", kSymSpice, "K"},          {"Pieces", kSymPieces, "P"},
                 {"Tiles", kSymTiles, "T"},           {"Fill", kSymFill, "G"},            {"Eraser", kSymEraser, "E"},
                 {"Eyedropper", kSymEyedropper, "I"}, {"Select", kSymSelect, "M"},        {"Start position", kSymStart, "A"},
                 {"Worm spot", kSymWorm, "W"},        {"Spice bloom", kSymBloom, "O"},    {"Units", kSymUnit, "U"},
                 {"Buildings", kSymBuilding, "N"}};
    ItemId id = 1;
    for (const auto& t : tools) m.tools.push_back(tool(id++, t.l, t.s, t.k, id == 2, id < 12));
    m.toolOptions = {field(Field::Int, 100, "Brush size", 3, 1, 8), field(Field::Toggle, 102, "Overwrite cliffs", 0, 0, 1)};
    m.symmetry = {field(Field::Choice, 200, "Symmetry", 1, 0, 4, {"Off", "Mirror left-right", "Mirror top-bottom", "Mirror both ways", "Half turn"})};
    m.layers = {field(Field::Toggle, 300, "Grid", 1, 0, 1), field(Field::Toggle, 301, "Passability", 0, 0, 1),
                field(Field::Toggle, 302, "Start numbers", 1, 0, 1)};
    PaletteGroup ground{1, "Ground", PaletteGroup::Grid, {}};
    ground.items = {{1 << 16, "Sand", {IconRef::Tile, 48, 0}, true, false, ""},
                    {(1 << 16) | 1, "Rock", {IconRef::Tile, 552, 0}, true, true, ""},
                    {(1 << 16) | 2, "Dunes", {IconRef::Tile, 63, 0}, true, false, ""}};
    PaletteGroup cliffs{2, "Rock cliff", PaletteGroup::Grid, {}};
    for (int i = 0; i < 12; ++i)
        cliffs.items.push_back({ItemId((2 << 16) | i), std::string(1, "23E4QADTGXCV"[i]), {IconRef::Preset, std::uint32_t(i), 0}, true, false, "2 x 2"});
    m.palette = {ground, cliffs};
    m.actions = {tool(1000, "New", kSymNew, "Ctrl+N"),        tool(1001, "Open", kSymOpen, "Ctrl+O"),
                 tool(1002, "Save", kSymSave, "Ctrl+S"),      tool(1003, "Save as", kSymSave, "Ctrl+Shift+S"),
                 tool(1004, "Undo", kSymUndo, "Ctrl+Z"),      tool(1005, "Redo", kSymRedo, "Ctrl+Shift+Z", false, false),
                 tool(1006, "Check map", kSymValidate, ""),   tool(1009, "Generate", kSymGenerate, "", false, false),
                 tool(1007, "Test", kSymTest, ""),            tool(1008, "Close", kSymNone, "")};
    m.status = "Cell %s, %s: tile %s (%s)";
    m.statusArgs = {"41", "17", "553", "rock"};
    m.message = "Saved";
    m.canUndo = true;
    m.undoLabel = "Paint";
    m.redoLabel = "";
    m.issues = {{Issue::Warning, "Little room to build at this start position (%s cells).", {"132"}, true, 12, 40, 1, 1},
                {Issue::Note, "The original game needs exactly 8 start positions on a multiplayer map.", {}, false, 0, 0, 1, 1}};
    m.warnings = 1;
    m.labels = {{120, 140, "1", 0}, {610, 380, "2", 0}};
    m.canSave = true;
    m.canTest = true;
    return m;
}
}  // namespace

std::vector<std::string> fakeModelNames() {
    return {"workspace", "objects", "map", "validation", "browser", "new-map", "save-copy", "unsaved", "test-options", "generator",
            "recover", "error", "resize", "share"};
}

EditorModel fakeModel(const std::string& name) {
    EditorModel m = workspace();
    if (name == "workspace") return m;
    if (name == "objects") {
        m.tools[1].active = false;
        m.tools[11].active = true;
        m.paletteTab = 1;
        m.toolOptions = {field(Field::Side, 104, "Side", 1, 0, 7), field(Field::Int, 105, "Facing", 2, 0, 7)};
        PaletteGroup markers{20, "Markers", PaletteGroup::Grid, {}};
        markers.items = {{20 << 16, "Start position", {IconRef::Marker, kMarkStart, 0}, true, false, ""},
                         {(20 << 16) | 1, "Worm spot", {IconRef::Marker, kMarkWorm, 0}, true, false, ""},
                         {(20 << 16) | 2, "Spice bloom", {IconRef::Marker, kMarkBloom, 0}, true, false, ""}};
        PaletteGroup units{21, "Units", PaletteGroup::List, {}};
        const char* names[] = {"Light Infantry", "Trooper", "Engineer", "Combat Tank", "Siege Tank", "Harvester", "MCV"};
        for (int i = 0; i < 7; ++i) units.items.push_back({ItemId((21 << 16) | i), names[i], {IconRef::Unit, std::uint32_t(i), 1}, true, i == 3, ""});
        m.palette = {markers, units};
        m.properties = {field(Field::Info, 0, "Selected", 0, 0, 0, {}, "Combat Tank"), field(Field::Side, 400, "Side", 1, 0, 7),
                        field(Field::Int, 401, "Facing", 2, 0, 7), field(Field::Toggle, 402, "Stealth", 0, 0, 1),
                        field(Field::Toggle, 403, "Tagged", 0, 0, 1)};
        return m;
    }
    if (name == "map") {
        m.paletteTab = 2;
        m.palette.clear();
        m.properties = {field(Field::LocalizedText, 500, "Name", 0, 0, 0, {}, "Twin Plateaus"),
                        field(Field::Text, 501, "Author", 0, 0, 0, {}, "Player"),
                        field(Field::LocalizedText, 502, "Description", 0, 0, 0, {}, "Two plateaus, one spice field between them."),
                        field(Field::Choice, 503, "Map kind", 0, 0, 1, {"Skirmish map", "Mission"}),
                        field(Field::Int, 504, "Recommended players", 2, 2, 8),
                        field(Field::Choice, 505, "Tileset", 0, 0, 0, {"BLOXBGBS"})};
        return m;
    }
    if (name == "validation") {
        m.issues = {{Issue::Error, "A skirmish map needs 2 to 8 start positions (it has %s).", {"1"}, false, 0, 0, 1, 1},
                    {Issue::Error, "The base cannot be deployed at this start position.", {}, true, 10, 10, 3, 3},
                    {Issue::Error, "A worm spot is not on sand.", {}, true, 50, 30, 1, 1},
                    {Issue::Warning, "Little room to build at this start position (%s cells).", {"98"}, true, 11, 11, 1, 1},
                    {Issue::Note, "Maps larger than 128 x 128 play in OpenD2K only.", {}, false, 0, 0, 1, 1}};
        m.errors = 3;
        m.warnings = 1;
        m.canTest = false;
        return m;
    }
    Dialog& d = m.dialog;
    auto button = [&](ItemId id, const char* label) { d.buttons.push_back(tool(id, label, kSymNone, "")); };
    if (name == "browser") {
        d.kind = Dialog::Browser;
        d.title = "Open a map";
        PaletteGroup user{0, "User maps", PaletteGroup::List, {}};
        user.items = {{0, "Twin Plateaus", {}, true, true, "96 x 64"}, {1, "Spice Canyon", {}, true, false, "128 x 128"}};
        PaletteGroup sk{1, "Skirmish maps", PaletteGroup::List, {}};
        sk.items = {{2, "2PLAY1", {}, true, false, "64 x 64"}, {3, "4PLAY2", {}, true, false, "96 x 96"}};
        PaletteGroup cm{3, "Community missions", PaletteGroup::List, {}};
        cm.items = {{4, "Desert Storm", {}, true, false, "view only"}};
        d.lists = {user, sk, cm};
        button(1100, "Open");
        button(1101, "Cancel");
    } else if (name == "new-map") {
        d.kind = Dialog::NewMap;
        d.title = "New map";
        d.text = "Up to 128 x 128 also opens in Dune 2000 and D2kEditor; larger maps play in OpenD2K only.";
        d.fields = {field(Field::Choice, 605, "Size", 1, 0, 6, {"Custom", "64 x 64", "96 x 96", "128 x 128", "255 x 255", "512 x 512", "1024 x 1024"}),
                    field(Field::Int, 600, "Width", 64, 32, 1024), field(Field::Int, 601, "Height", 64, 32, 1024),
                    field(Field::Choice, 602, "Tileset", 0, 0, 6, {"BLOXBGBS", "BLOXBASE", "BLOXBAT", "BLOXICE", "BLOXTREE", "BLOXWAST", "BLOXXMAS"}),
                    field(Field::Choice, 603, "Map kind", 0, 0, 1, {"Skirmish map", "Mission"})};
        button(1100, "Create");
        button(1101, "Cancel");
    } else if (name == "resize") {
        d.kind = Dialog::Resize;
        d.title = "Resize map";
        d.text = "Cells outside the new edges are cut off; new cells are sand. Undo brings the old size back.";
        Field now = field(Field::Info, 0, "Now", 0, 0, 0);
        now.text = "96 x 64";
        d.fields = {now, field(Field::Choice, 613, "Size", 0, 0, 6, {"Custom", "64 x 64", "96 x 96", "128 x 128", "255 x 255", "512 x 512", "1024 x 1024"}),
                    field(Field::Int, 610, "Width", 128, 32, 1024), field(Field::Int, 611, "Height", 64, 32, 1024),
                    field(Field::Choice, 612, "Keep the map at", 3, 0, 8,
                          {"Top left", "Top", "Top right", "Left", "Centre", "Right", "Bottom left", "Bottom", "Bottom right"})};
        button(1100, "Resize");
        button(1101, "Cancel");
    } else if (name == "share") {
        d.kind = Dialog::Share;
        d.title = "Share map";
        d.text = "You changed %s% of this map; change at least %s% to share it.";
        d.textArgs = {"3", "5"};
        Field orig = field(Field::Info, 0, "Original map", 0, 0, 0);
        orig.text = "4PLAY1.MAP";
        d.fields = {orig, field(Field::Info, 0, "In a multiplayer lobby, your shareable user maps are sent to the other players automatically.", 0, 0, 0)};
        d.buttons.push_back({1107, "Export...", {}, "", false, false});
        d.buttons.push_back({1110, "Upload...", {}, "", false, false});
        button(1101, "Close");
    } else if (name == "save-copy") {
        d.kind = Dialog::SaveCopy;
        d.title = "Save a copy";
        d.text = "The original stays as it is: the copy goes to your user maps.";
        d.fields = {field(Field::Text, 604, "Name", 0, 0, 0, {}, "My 4PLAY2")};
        button(1100, "Save");
        button(1101, "Cancel");
    } else if (name == "unsaved") {
        d.kind = Dialog::Unsaved;
        d.title = "Unsaved changes";
        d.text = "Save the changes to this map first?";
        button(1103, "Save");
        button(1102, "Discard");
        button(1101, "Cancel");
    } else if (name == "test-options") {
        d.kind = Dialog::TestOptions;
        d.title = "Test the map";
        d.text = "Cheats are available in a test game; saving is off.";
        d.fields = {field(Field::Choice, 700, "Your house", 0, 0, 2, {"Atreides", "Harkonnen", "Ordos"}),
                    field(Field::Int, 702, "Computer players", 1, 0, 7), field(Field::Int, 703, "Credits", 7000, 0, 100000),
                    field(Field::Int, 704, "Tech level", 7, 1, 9), field(Field::Toggle, 705, "AI: Modern", 0, 0, 1),
                    field(Field::Toggle, 706, "Reveal the map", 0, 0, 1),
                    field(Field::Toggle, 707, "Start the view at the editor's camera", 1, 0, 1)};
        button(1106, "Start test");
        button(1101, "Cancel");
    } else if (name == "generator") {
        d.kind = Dialog::Generator;
        d.title = "Generate map";
        d.fields = {field(Field::Seed, 800, "Seed", 0, 0, 0, {}, "1234567"), field(Field::Int, 801, "Rock", 50, 0, 100),
                    field(Field::Int, 802, "Cliffs", 50, 0, 100), field(Field::Int, 803, "Dunes", 50, 0, 100),
                    field(Field::Int, 804, "Spice", 50, 0, 100), field(Field::Int, 805, "Players", 4, 2, 8),
                    field(Field::Text, 806, "Map code", 0, 0, 0, {}, "OD2K-1A2B3C4D5E")};
        d.text = "Buildable cells per start: 320 / 305 / 331 / 298\n";
        d.progress = 0.4f;
        button(1100, "Apply");
        button(1101, "Cancel");
    } else if (name == "recover") {
        d.kind = Dialog::Recover;
        d.title = "Recover";
        d.text = "The editor was not closed properly last time. Recover the unsaved map?";
        button(1104, "Recover");
        button(1102, "Discard");
    } else if (name == "error") {
        d.kind = Dialog::Error;
        d.title = "Map editor";
        d.text = "This mission cannot be copied yet: it needs files from its mods folder.";
        button(1101, "OK");
    } else {
        return EditorModel{};
    }
    return m;
}

}  // namespace d2k::editor
