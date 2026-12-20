#pragma once
// The interface between the map editor's core and its UI chrome (spec 6.16): model out, actions in. Written by the
// core (Claude), reviewed by the chrome (Astra); after the first handover it changes only by agreement.
// No SDL types: the core is pure. Every `label`, `text` key and choice is an English key for render::tr / trf; the
// chrome translates. The chrome holds no editor state beyond its own (open panels, scroll positions, focus).
//
// A frame: model = core.model() -> layout = chrome.layout(model, w, h) -> the core draws the map into
// layout.viewport -> chrome.draw(model, view) -> the core applies chrome.takeActions().
// Events go to the chrome first; what it does not take goes to the core's tools, camera and shortcuts.

#include <cstdint>
#include <string>
#include <vector>

namespace d2k::editor {

using ItemId = std::uint32_t;

struct IconRef {  // drawn by EditorView::drawIcon: the chrome never reads game data
    enum Kind : std::uint8_t { None, Symbol, Tile, Preset, Unit, Building, Marker, Picture } kind = None;
    std::uint32_t a = 0, b = 0;  // Symbol id (Symbol below); tile; piece index; template and house; marker kind;
                                 // Picture: a picture id (below) that the platform made (thumbnails, previews)
};
// Picture ids for IconRef::Picture (added 2026-12-19): the platform keeps one texture per id.
constexpr std::uint32_t kPicBrowserPreview = 1;    // the Open dialog's selected map
constexpr std::uint32_t kPicGeneratorPreview = 2;  // the Generate dialog's preview
constexpr std::uint32_t kPicClipBase = 0x1000;     // + clip id: a copied part / stamp thumbnail
// Symbol ids for IconRef::Symbol (tools and buttons).
enum Symbol : std::uint32_t {
    kSymNone, kSymPaint, kSymSpice, kSymPieces, kSymTiles, kSymFill, kSymEraser, kSymEyedropper, kSymSelect,
    kSymStart, kSymWorm, kSymBloom, kSymUnit, kSymBuilding, kSymUndo, kSymRedo, kSymSave, kSymTest, kSymValidate,
    kSymOpen, kSymNew, kSymGenerate, kSymResize, kSymShare, kSymClipboard, kSymAssistant, kSymCount
};
// Marker kinds for IconRef::Marker.
enum MarkerKind : std::uint32_t { kMarkStart, kMarkWorm, kMarkBloom, kMarkOpaque, kMarkCrate, kMarkConcrete };

struct Field {  // ONE generic control: tool options, symmetry, layers, map settings, test options, generator
                // sliders, object properties.
    enum Kind : std::uint8_t { Toggle, Int, Choice, Text, LocalizedText, Seed, Side, Info } kind = Info;
    ItemId id = 0;
    const char* label = "";  // the English key
    int value = 0, lo = 0, hi = 0;  // Toggle 0/1; Int lo..hi; Choice index into `choices`; Side 0..7; LocalizedText:
                                    // the language shown (index into kLanguageSuffix)
    std::vector<std::string> choices;  // English keys (Choice)
    std::string text;                  // Text / LocalizedText / Info (already data, not a key: names, numbers)
    bool enabled = true;
    const char* help = "";             // English key ("" = none)
};

struct PaletteItem {
    ItemId id = 0;
    std::string label;  // English key or data (type names from the game's own tables)
    IconRef icon;
    bool enabled = true, selected = false;
    std::string note;   // a small second line ("3 x 3", "variant 2")
};
struct PaletteGroup {
    ItemId id = 0;
    const char* label = "";
    enum Layout : std::uint8_t { Grid, List, Sheet } layout = Grid;
    std::vector<PaletteItem> items;
};
struct ToolInfo {
    ItemId id = 0;
    const char* label = "";
    IconRef icon;
    std::string shortcut;  // "B", "Ctrl+Z" (text: the chrome never hard-codes a key)
    bool active = false, enabled = true;
};
struct Issue {
    enum Severity : std::uint8_t { Error, Warning, Note } severity = Note;
    const char* text = "";           // English pattern for trf (%s per argument, in order)
    std::vector<std::string> args;
    bool located = false;
    int x = 0, y = 0, w = 1, h = 1;  // cells
};
struct MapLabel {  // text on the map (start numbers ...): screen position inside the viewport, drawn by the chrome
    float x = 0, y = 0;
    std::string text;
    int style = 0;  // 0 start number, 1 note
};
struct Dialog {
    enum Kind : std::uint8_t { None, Browser, NewMap, SaveCopy, Unsaved, Recover, Settings, TestOptions, Generator, Confirm,
                               Error, Progress, Resize, Share } kind = None;
    const char* title = "";
    std::string text;  // English key, or a trf pattern with `textArgs`
    std::vector<std::string> textArgs;
    std::vector<Field> fields;
    std::vector<PaletteGroup> lists;  // Browser: one group per source (rows: PaletteItem; id = browser row)
    std::vector<ToolInfo> buttons;    // the answer comes back as EditorAction::DialogButton with the button's id
    float progress = 0;
    // Added 2026-12-19 (all optional for a chrome):
    std::string search;                // Browser: the search text (EditorAction::Search sets it)
    IconRef preview;                   // Browser / Generator: a picture of the selected map / the generated map
    std::vector<std::string> previewLines;  // lines under the preview (data, already translated)
};

// The Mission tab (paletteTab 3; added 2026-12-19 for the mission layer, creator tools track 2): the mission's events
// as sentences, the selected row's controls and buttons, and map overlays for what the records point to.
struct ScriptRow {
    ItemId id = 0;           // kScriptEventRow | index, kScriptConditionRow | index, 0 = a header
    std::string text;        // the sentence (data, already translated)
    std::string tag;         // "E3", "C2" (data)
    bool selected = false;
    bool generic = false;    // a community record we show only as numbers (editable as raw fields)
    bool problem = false;    // a check found an error in it
    bool header = false;     // a group title: `text` is already translated
};
constexpr ItemId kScriptEventRow = 0x10000, kScriptConditionRow = 0x20000;
struct ScriptMarkerModel {  // drawn by the core's view (EditorView); listed for the chrome's legend
    enum Kind : std::uint8_t { Point, Circle, Tile, Area } kind = Point;
    int x = 0, y = 0, w = 1, h = 1;  // cells; Circle: centre, radius in w
    std::string label;
    bool selected = false;
};

struct EditorModel {
    std::string title;  // the map's name (data)
    std::string where;  // "User maps / MYMAP", "Original map 4PLAY1 (save a copy)" ... (data, already translated)
    bool modified = false, foreignSource = false, experimental = false;
    int width = 0, height = 0, players = 0;
    std::string tileset;
    std::vector<ToolInfo> tools;
    std::vector<Field> toolOptions, symmetry, layers, properties;
    std::vector<PaletteGroup> palette;
    int paletteTab = 0;  // 0 Terrain, 1 Objects, 2 Map (settings / mission), 3 Mission (events and conditions)
    std::vector<ToolInfo> actions;  // the toolbar's buttons: New, Open, Save, Save copy, Undo, Redo, Validate, Test ...
    const char* status = "";  // trf pattern ("Cell %s, %s: %s")
    std::vector<std::string> statusArgs;
    std::string message;      // the last result line (already translated: "Saved", "The test game ended: won")
    bool canUndo = false, canRedo = false;
    const char* undoLabel = "";
    const char* redoLabel = "";
    std::vector<Issue> issues;
    int errors = 0, warnings = 0;
    std::vector<MapLabel> labels;
    bool canSave = false, canTest = false, busy = false;
    Dialog dialog;
    // ---- the Mission tab (paletteTab == 3; empty otherwise) ----
    std::vector<ScriptRow> scriptRows;
    std::vector<Field> scriptFields;          // the selected row's controls (FieldChanged with their ids)
    std::vector<ToolInfo> scriptButtons;      // add / delete / move / pick on map ... (EditorAction::ScriptButton)
    std::vector<ScriptMarkerModel> scriptMarkers;
    const char* pickHint = "";                // non-empty while the next map click picks a place for the record
    std::string scriptSummary;                // "12 events, 9 conditions (original format)" (data, translated)
    // Added 2026-12-19: the copied parts. clips[0] "Recent copies" (most recent first, at most 20), clips[1] "Stamps"
    // (named, kept across sessions and maps). Item ids are clip ids (EditorAction::ClipItem); icon = Picture
    // kPicClipBase + id; note = "12 x 8"; enabled = false for another tileset (note says so); selected = the clip being
    // pasted / shown in clipFields.
    std::vector<PaletteGroup> clips;
    std::vector<Field> clipFields;   // the selected clip: size info, "Stamp name" (typing pins it), "Keep as stamp"
    bool pasting = false;            // a clip follows the pointer (click places, Esc drops, R / F turn / mirror)
    bool canShare = false;           // Share... is enabled
};

struct EditorAction {
    enum Kind : std::uint16_t { None, Tool, PaletteTab, PaletteItem, FieldChanged, Undo, Redo, Copy, Cut, Paste, Delete, New,
                                Open, Save, SaveCopy, Close, Validate, Test, Generate, JumpTo, CentreOn, Zoom, DialogButton,
                                Language, DialogField, BrowserRow,
                                // Added 2026-12-19:
                                Resize,      // opens the Resize dialog
                                Share,       // opens the Share dialog
                                Search,      // Browser: text = the search
                                ClipItem,    // id = clip id: paste it (the ghost follows the pointer)
                                StampSave,   // id = clip id, text = name: keep a recent copy as a stamp
                                StampRename, // id = clip id, text = the new name
                                StampDelete, // id = clip id
                                ClipRotate,  // turns the clip being pasted a quarter turn clockwise (objects, spice, ground classes)
                                ClipMirror,  // mirrors the clip being pasted left-right
                                NewSeed,     // Generator: a new random seed
                                ScriptRow, ScriptButton,  // the Mission tab (paletteTab 3)
                                AiAssistant  // the "AI assistant" dialog (docs/editor-mcp.md; the platform draws it)
                                } kind = None;
    ItemId id = 0;   // tool / palette item / field / button id; JumpTo: issue index
    int value = 0;   // the field's new value; PaletteTab: the tab (3 = Mission); Language: index into kLanguageSuffix
    std::string text;
    float x = 0, y = 0;  // CentreOn: cells; Zoom: factor in x
};

struct RectF {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};
struct EditorLayout {  // where the map shows (the rest is the chrome's)
    RectF viewport, overview;
    std::vector<RectF> panels;
};

// Canned models for the chrome to build against (spec 6.16): "workspace", "objects", "map", "validation",
// "browser", "new-map", "save-copy", "unsaved", "test-options", "generator", "recover", "error". Empty model for an
// unknown name. Reachable as `d2k --menu-screenshot FILE --menu-page editor-<name>`.
EditorModel fakeModel(const std::string& name);
std::vector<std::string> fakeModelNames();

}  // namespace d2k::editor
