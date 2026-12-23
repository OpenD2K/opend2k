#pragma once
// The map editor's core controller (spec 6.4 - 6.7, 6.12 - 6.14, 6.16): the open document, its history, the tools,
// symmetry, selection and clipboard, validation, the dialogs' logic, and the model for the chrome. Pure (no SDL, no
// files): the platform's EditorScreen supplies the game data (kit, specials, templates) and does the files and the
// Test game when the core asks (takeRequest).

#include "editor/clips.hpp"
#include "editor/codec.hpp"
#include "editor/document.hpp"
#include "editor/generator_host.hpp"
#include "editor/history.hpp"
#include "editor/kit.hpp"
#include "editor/mission_basic.hpp"
#include "editor/mission_script.hpp"
#include "editor/mission_kit.hpp"
#include "editor/ui_model.hpp"
#include "editor/validate.hpp"
#include "formats/techpos.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace d2k::editor {

// A pointer event in map terms (spec 6.4): what a mouse, a pen or later a touch layer turns into.
struct PointerEvent {
    enum Phase : std::uint8_t { Hover, Down, Drag, Up, Cancel } phase = Hover;
    int cellX = 0, cellY = 0;
    float subX = 0, subY = 0;  // 0..1 inside the cell
    int button = 1;            // 1 primary, 3 secondary
    bool shift = false, ctrl = false, alt = false;
    float flagRadius = 0;  // start kit badge, in cells
};

// Keys of the editor's own small fixed table (not the battlefield key table).
struct KeyEvent {
    enum Code : std::uint16_t { None, Char, Delete, Escape, Enter } code = None;
    char ch = 0;  // Char: 'a'..'z', '0'..'9' (lower case)
    bool ctrl = false, shift = false, alt = false;
};

enum class ToolId : std::uint8_t { Paint, Spice, Pieces, Tiles, Fill, Eraser, Eyedropper, Select, Start, Worm, Bloom, Unit, Building, Decoration, kCount };
enum class Symmetry : std::uint8_t { Off, MirrorLeftRight, MirrorTopBottom, MirrorBoth, HalfTurn };

// What the core needs of the game data (the platform builds it from the player's files).
struct EditorServices {
    const TilesetKit* kit = nullptr;
    const SpecialTable* specials = nullptr;
    const formats::Templates* templates = nullptr;
    std::vector<std::string> tilesets;  // the tilesets the player has ("BLOXBGBS", ...) for New map / Change tileset
    int maxSide = kClassicMax;          // what this build saves (the size policy)
    // English key -> shown text, for the Mission tab's sentences (the platform passes render::tr; empty = English).
    std::function<std::string(const char*)> translate;
    const formats::TechPos* techPos = nullptr;
    // The attribute table of the document's tileset (TILEATRn): the generator's playability check (mapgen::check).
    const formats::TileAtr* attributes = nullptr;
};

// The Share dialog's facts (the platform measures them: the original maps are in the data folder).
struct ShareInfo {
    bool saved = false;       // a user map saved without unsaved changes
    bool draft = false;       // the last check had errors (Playable=No)
    bool nearCopy = false;    // more than 95 % of the tiles equal an original map (share_rule.hpp)
    int changedPercent = 0, neededPercent = 0;
    std::string original;     // that original's stem
    std::string stem;         // the package
    std::string workshopProblem;  // why the workshop would decline it, in the player's language ("" = it is fine)
    bool shareable() const { return saved && !draft && !nearCopy; }
};

// Requests for the platform (files, games): taken once per frame.
struct EditorRequest {
    enum Kind : std::uint8_t { None, New, Open, OpenRow, Save, SaveCopy, Test, Close, Recover, DiscardRecovery,
                               Share,           // measure ShareInfo, then core.showShare(info)
                               Workshop,        // show the upload review for this saved package
                               Export,          // export the package (title = a folder chosen by the player, "" = ask)
                               StampsChanged,   // write the stamps (core.stamps()) to the user maps folder
                               BrowserPreview,  // the browser's selected row changed: make its preview (row)
                               AiAssistant      // open the platform's "AI assistant" dialog (docs/editor-mcp.md)
                               } kind = None;
    int width = 0, height = 0;
    std::string tileset, title;
    int row = -1;     // OpenRow: the browser row
    bool mission = false;
};

// One browser row (the platform lists the sources; spec 6.9 "Opening").
struct BrowserRow {
    std::string label, detail;
    int group = 0;  // index into kBrowserGroups (editor_core.cpp): 0 User maps, 1 Skirmish maps, 2-4 the Atreides / Harkonnen /
                    // Ordos campaigns, 5 community campaigns, 6 community missions, 7 OpenD2K missions
    bool viewOnly = false;
    std::string search;  // extra words the search matches (stem, campaign name), lower case
};
constexpr int kBrowserGroupCount = 8;


class EditorCore {
public:
    EditorCore();
    void setServices(EditorServices s);
    const EditorServices& services() const { return svc_; }
    // A new document (opened, made or recovered): the history starts empty, the view state is reset.
    void setDocument(MapDocument d);
    bool hasDocument() const { return doc_.width() > 0; }
    const MapDocument& document() const { return doc_; }
    MapDocument& documentForTests() { return doc_; }
    History& history() { return history_; }
    void markSaved() { history_.markSaved(); }

    // ---- input (cells) ----
    void pointer(const PointerEvent& e);
    bool key(const KeyEvent& k);  // true when used
    void apply(const EditorAction& a);
    // Once per frame: polls the generator and applies its finished result (one undo step).
    void tick();
    EditorRequest takeRequest() {
        EditorRequest r = request_;
        request_ = {};
        return r;
    }
    // Asks the platform to open the browser / show messages.
    void setBrowser(std::vector<BrowserRow> rows) { browser_ = std::move(rows); }
    void openDialog(Dialog::Kind k);
    void closeDialog() { dialog_ = Dialog::None; }
    void showError(const std::string& text);  // an Error dialog with a translated text
    void setMessage(std::string m) { message_ = std::move(m); }
    void setWhere(std::string w) { where_ = std::move(w); }
    void setRecoveryAvailable(bool on) { recovery_ = on; }
    int browserSelection() const { return browserSel_; }
    void setBrowserPreview(std::vector<std::string> lines) { browserPreview_ = std::move(lines); }
    // The Share dialog with the platform's measurements.
    void showShare(const ShareInfo& info);
    const ShareInfo& shareInfo() const { return share_; }

    // ---- copied parts (clips.hpp) ----
    const std::vector<Clip>& clips() const { return clips_; }  // recent copies (most recent first), then the stamps
    void setStamps(std::vector<Clip> stamps);                    // at the start (read from the user maps folder)
    std::vector<Clip> stamps() const;
    const Clip* clip(std::uint32_t id) const;
    bool pasteClip(std::uint32_t id);  // the ghost follows the pointer; false for another tileset

    // ---- the model ----
    EditorModel model() const;

    // ---- state for the view ----
    ToolId tool() const { return tool_; }
    Symmetry symmetry() const { return sym_; }
    int brushSize() const { return brush_; }
    bool showGrid() const { return grid_; }
    bool showStartNumbers() const { return startNumbers_; }
    bool showPassability() const { return passability_; }
    std::optional<CellRect> selection() const { return selection_; }
    std::optional<std::uint32_t> selectedObject() const { return selectedObject_; }
    CellRect hoverRect() const;  // the brush / stamp under the pointer
    bool stampingKit() const { return tool_ == ToolId::Start && doc_.kind() == MapKind::Mission && kitChoice_ > 0; }
    const MissionKitPlan& kitPreview() const { return kitPreview_; }
    int hoverX() const { return hoverX_; }
    int hoverY() const { return hoverY_; }
    const Fragment& clipboard() const { return clipboard_; }
    bool pasting() const { return pasting_; }
    const ValidationResult& validation() const { return validation_; }
    void revalidate(bool full = true);
    // The cells a view must refresh since the last call (empty = nothing; the whole map after a document change).
    CellRect takeDirty();
    bool takeObjectsDirty();
    // Test options (spec 6.11): remembered by the platform.
    struct TestOptions {
        int house = 0, start = -1, computers = 1, credits = 7000, tech = 7;
        bool modernAi = false, reveal = false, atCamera = true;
        int missionSide = -1, difficulty = 1;
    } testOptions;
    // Paste: the fragment follows the pointer; click places it.
    void beginPaste();
    // Template footprint of a building object (for symmetry and the ghost): w, h in cells (1 x 1 when unknown).
    std::pair<int, int> footprint(const MapObject& o) const;
    int sideHouse(int side) const;
    std::string objectName(const MapObject& o) const;  // the game's own name for a unit / building (data)

    // Ids of the model's fields (tests and the chrome's DialogField / FieldChanged actions).
    enum FieldId : ItemId {
        kFieldBrush = 100, kFieldSpiceKind, kFieldOverwrite, kFieldBloomKind, kFieldSide, kFieldFacing, kFieldFillWhat,
        kFieldEraseTerrain, kFieldEraseSpice, kFieldEraseObjects, kFieldStampW, kFieldStampH,
        kFieldStartKit, kFieldKitSide, kFieldArmy,
        kFieldSymmetry = 200, kFieldGrid = 300, kFieldPassability, kFieldStartNumbers,
        kFieldPropSide = 400, kFieldPropFacing, kFieldPropStealth, kFieldPropTagged, kFieldPropPrimary, kFieldPropNoHarvester,
        kFieldName = 500, kFieldAuthor, kFieldDescription, kFieldKind, kFieldPlayers, kFieldTileset, kFieldPlayerSide,
        kFieldSideHouse = 520, kFieldSideCredits = 530, kFieldSideTech = 540, kFieldSideComputer = 550, kFieldSideTeam = 560,
        kFieldNewWidth = 600, kFieldNewHeight, kFieldNewTileset, kFieldNewKind, kFieldCopyTitle, kFieldNewPreset,
        kFieldResizeWidth = 610, kFieldResizeHeight, kFieldResizeAnchor, kFieldResizePreset,
        kFieldStampName = 620, kFieldStampKeep, kFieldBrowserSearch = 630,
        kFieldTestHouse = 700, kFieldTestStart, kFieldTestComputers, kFieldTestCredits, kFieldTestTech, kFieldTestModernAi,
        kFieldTestReveal, kFieldTestAtCamera, kFieldTestSide, kFieldTestDifficulty,
        // The Mission tab: the selected event (800..) / condition (900..).
        kFieldEvType = 800, kFieldEvSide, kFieldEvX, kFieldEvY, kFieldEvRadius, kFieldEvValue, kFieldEvTime, kFieldEvTarget,
        kFieldEvRelation, kFieldEvDeploy, kFieldEvMessage, kFieldEvMessageId, kFieldEvFlag, kFieldEvFlagOn, kFieldEvOnce,
        kFieldEvAnyCondition, kFieldEvAddUnit, kFieldEvAddCondition, kFieldEvRawType, kFieldEvRawAmount, kFieldEvRawArg2,
        kFieldEvRawArg3, kFieldEvRawArg4, kFieldEvRawData, kFieldNewEventType, kFieldNewConditionType,
        kFieldEvUnit = 840,           // + 0..24: one unit of the list (the last choice removes it)
        kFieldEvCondition = 870,      // + 0..11: an attached condition (the last choice detaches it)
        kFieldEvConditionNot = 885,   // + 0..11: its NOT
        kFieldCondType = 900, kFieldCondSide, kFieldCondBuilding, kFieldCondUnit, kFieldCondTime, kFieldCondCompare,
        kFieldCondDelay, kFieldCondRuns, kFieldCondX, kFieldCondY, kFieldCondCredits, kFieldCondRatio, kFieldCondFlagOn,
        kFieldCondX1, kFieldCondY1, kFieldCondExactly, kFieldCondAmount, kFieldCondRawType, kFieldCondRawVal1,
        kFieldCondRawVal2, kFieldCondRawValue, kFieldCondRawArg1, kFieldCondRawArg2, kFieldCondRawSide,
    };
    enum ButtonId : ItemId {
        kBtnNew = 1000, kBtnOpen, kBtnSave, kBtnSaveCopy, kBtnUndo, kBtnRedo, kBtnValidate, kBtnTest, kBtnClose, kBtnGenerate,
        kBtnResize, kBtnShare, kBtnAiAssistant,
        kBtnOk = 1100, kBtnCancel, kBtnDiscard, kBtnSaveFirst, kBtnRecover, kBtnDelete, kBtnStartTest, kBtnExport, kBtnNewSeed,
        kBtnReplace, kBtnWorkshop,
        // The Mission tab (EditorAction::ScriptButton).
        kBtnAddEvent = 1200, kBtnAddCondition, kBtnDeleteRow, kBtnMoveUp, kBtnMoveDown, kBtnDuplicate, kBtnPickPlace,
        kBtnPickArea, kBtnAttachNew, kBtnMakeExtended, kBtnTestMission, kBtnCancelPick, kBtnAddUnit, kBtnAttachCondition,
    };
    static constexpr ItemId kToolBase = 1;  // tool ids: kToolBase + ToolId
    // Field ids the generator backend owns (GeneratorBackend::fields): routed to GeneratorHost::set.
    static constexpr ItemId kGeneratorFieldFirst = 1900, kGeneratorFieldLast = 2999;

    // ---- the Mission tab (mission layer) ----
    MissionScript script() const { return readScript(doc_.mission()); }
    ScriptNames scriptNames() const;  // names for the sentences in the shown text language
    // Row selection: an event (kScriptEventRow | i), a condition (kScriptConditionRow | i), 0 = none.
    ItemId selectedScriptRow() const { return scriptSel_; }
    void selectScriptRow(ItemId id) { scriptSel_ = id; pick_ = Pick::None; }
    bool missionTab() const { return paletteTab_ == 3; }
    // While picking: the next primary click (an area: a drag) on the map sets the selected record's place.
    enum class Pick : std::uint8_t { None, Point, Area };
    Pick picking() const { return pick_; }
    std::optional<CellRect> pickPreview() const { return pickDrag_ ? std::optional<CellRect>(pickRect_) : std::nullopt; }
    std::vector<ScriptMarkerModel> missionMarkers() const;

    // Map text language shown in the Map tab (0 base .. 7).
    int textLanguage = 0;
    std::string newTitle;     // the Save copy dialog's title (typed)
    int newWidth = 64, newHeight = 64, newTileset = 0, newKind = 0;
    int resizeWidth = 64, resizeHeight = 64, resizeAnchor = 4;
    // The sizes the New map / Resize dialogs offer (both sides 32 .. maxSide); 0 = Custom.
    static constexpr int kSizePresets[] = {0, 64, 96, 128, 255, 512, 1024};
    static constexpr int kNewMin = 32;
    GeneratorHost generator;  // the generator socket (spec 6.13); unavailable until the generator lands

    // ---- whole changes built outside the core (the MCP tools, docs/editor-mcp.md): one undo step each ----
    // `label` must be a string literal (history keeps the pointer).
    void changeMeta(const char* label, DocumentMeta after) { metaChange(label, std::move(after)); }
    // False when the script does not fit the mission (nothing changed).
    bool changeScript(const char* label, const MissionScript& s, const std::function<void(DocumentMeta&)>& extra = {}) {
        const std::uint32_t before = doc_.revision();
        scriptChange(label, s, extra);
        return doc_.revision() != before;
    }
    // A whole area in one class-brush pass (borders made around the area as a whole, not per cell), with the
    // current symmetry: one "Paint" step. False when nothing changed.
    bool paintArea(const std::vector<std::pair<int, int>>& cells, TerrainClass cls, bool overwrite);
    const std::string& message() const { return message_; }
    Dialog::Kind dialogOpen() const { return dialog_; }
    // The toolbar shows "AI assistant" when the platform offers the live link (docs/editor-mcp.md).
    bool aiAssistantButton = false;

private:
    struct CommandTarget;
    void selectTool(ToolId t);
    void strokeAt(int x, int y, bool first);
    void paintCells(EditCommand& c, const std::vector<std::pair<int, int>>& cells, TerrainClass cls);
    void placeObject(EditCommand& c, MapObject o);
    void removeObjectAt(EditCommand& c, int x, int y);
    std::vector<std::pair<int, int>> brushCells(int x, int y) const;
    std::vector<std::pair<int, int>> images(int x, int y) const;  // the cell and its symmetry images
    MapObject mirrored(const MapObject& o, int which) const;     // symmetry image `which` (1..3)
    int imageCount() const;
    std::pair<int, int> imageOf(int x, int y, int which) const;
    void fill(int x, int y);
    void eyedropper(int x, int y);
    void copySelection(bool cut);
    void placePaste(int x, int y);
    void addClip(Fragment f);
    void transformPaste(bool mirror);
    void applyResize();
    void browserSearch(const std::string& text);
    std::vector<PaletteGroup> clipGroups() const;
    std::vector<Field> clipFields() const;
    void deleteSelection();
    void setField(ItemId id, int value, const std::string& text);
    void metaChange(const char* label, DocumentMeta after);
    void requestSave(bool copy);
    std::vector<Field> mapFields() const;
    std::vector<PaletteGroup> palette() const;
    // The Mission tab.
    void scriptModel(EditorModel& m) const;
    void scriptField(ItemId id, int value, const std::string& text);
    void scriptButton(ItemId id);
    void scriptChange(const char* label, const MissionScript& s, const std::function<void(DocumentMeta&)>& extra = {});
    bool pickPointer(const PointerEvent& e);  // true when the pick took the event
    int selectedEvent() const { return (scriptSel_ & 0xFFFF0000u) == kScriptEventRow ? int(scriptSel_ & 0xFFFF) : -1; }
    int selectedCondition() const { return (scriptSel_ & 0xFFFF0000u) == kScriptConditionRow ? int(scriptSel_ & 0xFFFF) : -1; }
    Dialog dialogModel() const;
    void dirtyAll();

    EditorServices svc_;
    MapDocument doc_;
    History history_;
    ToolId tool_ = ToolId::Paint;
    Symmetry sym_ = Symmetry::Off;
    int brush_ = 2;
    int paintGroup_ = 1;      // the kit's paint group (Rock)
    int spiceKind_ = 1;       // 0 erase, 1 thin, 2 thick
    bool overwrite_ = false;
    int bloomKind_ = 4;       // 0..4: 5 / 10 / 25 / 50 / unlimited regrowths
    int kitChoice_ = 0, kitArmy_ = 0, kitSide_ = 0;  // 0 flag only, then each skirmish kit
    MissionKitPlan kitPreview_;
    int side_ = 1, facing_ = 0;
    int fillWhat_ = 0;        // 0 the paint class, 1 thin spice, 2 thick spice
    bool eraseTerrain_ = true, eraseSpice_ = true, eraseObjects_ = true;
    int piece_ = -1;          // the Pieces tool's piece
    std::uint16_t stampTile_ = 0;
    int stampW_ = 1, stampH_ = 1;
    int unitGroup_ = -1, buildingGroup_ = -1;
    // Decorations (editor/decorations.hpp): the palette's prop, a drag that moves the decoration under the pointer.
    int decorProp_ = 0;
    bool decorDrag_ = false;
    int decorX0_ = 0, decorY0_ = 0;
    void decorationPointer(const PointerEvent& e, bool inside);
    int paletteTab_ = 0;
    bool grid_ = false, passability_ = false, startNumbers_ = true;
    int hoverX_ = -1, hoverY_ = -1;
    bool stroking_ = false;
    int strokeSeed_ = 1;
    std::uint32_t seedCounter_ = 1;
    std::optional<CellRect> selection_;
    int selX0_ = 0, selY0_ = 0;
    bool dragObject_ = false, rectSelecting_ = false;
    std::optional<std::uint32_t> selectedObject_;
    Fragment clipboard_;
    bool pasting_ = false;
    ValidationResult validation_;
    bool validationStale_ = true;
    CellRect dirty_;
    bool objectsDirty_ = true;
    EditorRequest request_;
    Dialog::Kind dialog_ = Dialog::None;
    std::string dialogText_;
    std::vector<BrowserRow> browser_;
    int browserSel_ = -1;
    std::string message_, where_;
    bool recovery_ = false;
    bool pendingAfterSave_ = false;  // Unsaved -> Save -> then the pending request
    ItemId scriptSel_ = 0;
    Pick pick_ = Pick::None;
    bool pickDrag_ = false;
    int pickX0_ = 0, pickY0_ = 0;
    CellRect pickRect_;
    int newEventType_ = 0, newConditionType_ = 0;  // indices into the Mission tab's type lists
    int addUnitType_ = 0, attachCondition_ = 0;
    EditorRequest pending_;
    std::vector<std::string> browserPreview_;
    std::string browserSearch_;
    ShareInfo share_;
    std::vector<Clip> clips_;
    std::uint32_t nextClipId_ = 1;
    std::uint32_t activeClip_ = 0;  // the clip being pasted / shown in clipFields
    bool generatorConfirm_ = false; // the Generator dialog asks before replacing unsaved changes
};

}  // namespace d2k::editor
