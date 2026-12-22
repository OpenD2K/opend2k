#pragma once
// The map editor screen (spec 6.1, 6.8 - 6.11): the third App state next to Menu and Session. It owns the core
// (src/editor), the view and the chrome; reads and writes files (only through the editor's write gate, under the user
// maps folder); runs the Test flow: validate, write the test package, hand App a GameStart, and resume with the
// document, camera, tool and history as they were.

#include "editor/editor_core.hpp"
#include "editor/mapgen_backend.hpp"
#include "editor/mcp/tools.hpp"
#include "editor/package.hpp"
#include "platform/editor_chrome.hpp"
#include "platform/editor_view.hpp"
#include "platform/game_data.hpp"
#include "render/map_renderer.hpp"

#include <SDL3/SDL.h>

#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>

namespace d2k::platform {

class Ui;
struct Settings;
class EditorLink;
class WorkshopScreen;

// <prefPath>/usermaps, or --user-maps-dir; "" in one-frame / headless runs without --user-maps-dir (nothing written).
std::string userMapsDir(const std::string& cliDir, bool persist);

class EditorScreen {
public:
    enum class Result { None, Close, StartTest };
    EditorScreen(SDL_Renderer* r, Ui& ui, Settings& settings, std::string dataDir, std::string userMapsDir);
    ~EditorScreen();

    // Opens a map by name ("" = a new empty map): a stem of the data folder (maps/, Missions/) or a user package.
    bool open(const std::string& name, std::string& err);
    // A fake model through the editor chrome (--menu-page editor-<name>): no document needed.
    void showFake(const std::string& name);

    void handleEvent(const SDL_Event& e);
    Result frame(int outW, int outH);
    // StartTest: what to start (the App frees the view first: release()).
    const GameStart& testStart() const { return testStart_; }
    void release() { view_.release(); }
    // Back from a Test game: rebuild the view; `how` = a line for the status ("won", "lost", "left").
    void resumeAfterTest(const std::string& how);
    const editor::MapDocument& document() const { return core_.document(); }
    editor::EditorCore& core() { return core_; }
    // --editor-selftest: requests a Test as if the player pressed it (returns false when the map cannot be tested).
    bool requestTest();
    void centreOn(float cx, float cy);
    // The Open dialog's rows (every source the game knows) and opening one of them (tests).
    void listBrowser();
    int browserRows() const { return int(browser_.size()); }
    int browserGroup(int row) const { return browser_[std::size_t(row)].group; }
    bool openRow(int row, std::string& err);
    // Share: measures the share facts and opens the dialog; Export writes the package to `dir` (the player's choice).
    editor::ShareInfo measureShare() const;
    bool exportTo(const std::string& dir, std::string& outDir, std::string& err);
    bool save(bool copy, const std::string& title, std::string& err);
    // The generator backend (null when the generator cannot run with this game data).
    editor::MapgenBackend* generatorBackend() { return mapgen_; }
    // --editor-selftest extras (owner feedback 2026-12-19): opens the first map of every browser group, then, by `map`,
    // keeps for the Test game: "" the painted demo, "large" a 512 x 512 map painted, saved and reopened, "generated" a
    // generated map saved and reopened. False (with a log line) on any failure.
    bool selftestExtras(const std::string& map);
    // Screenshot stages (D2K_EDITOR_STAGE): new, resize, browser[:SEARCH[:ROW]], share, generator, copies.
    void stage(const std::string& name);
    // A painted demo map made with the tools (rock plateaus, spice, dunes, symmetric starts; the self-test and the
    // documentation screenshots).
    void buildDemo();
    void buildDemoMission();  // (D2K_EDITOR_DEMO=mission)

    // ---- the AI assistant live link (platform/editor_link.hpp, docs/editor-mcp.md) ----
    std::vector<editor::mcp::MapEntry> mapsForAssistant();
    bool openUserMapForAssistant(const std::string& stem, std::string& err);
    // A new empty document as the New map dialog makes it (`tileset` "BLOXBGBS").
    bool newDocument(int w, int h, const std::string& tileset, bool mission, std::string& err);
    const std::string& packageStem() const { return stem_; }
    void assistantChanged() { viewDirty_ = true; }
    EditorLink& link() { return *link_; }
    // The "AI assistant" dialog (also D2K_EDITOR_STAGE=ai).
    void showAssistantDialog(bool on) { aiDialog_ = on; }

private:
    bool openFiles(const editor::ClassicFiles& f, editor::Provenance prov, const std::string& tileset, const std::string& atr, std::string& err);
    bool prepareView(std::string& err);
    void handleRequests();
    void makePictures();
    float chromeScale(int outW, int outH) const;
    void loadStamps();
    void writeStamps();
    const formats::TileAtr* attributesFor(const std::string& tilesetFile);
    bool writeTest(std::string& err);
    std::string titleWhere() const;
    void pointerAt(float x, float y, editor::PointerEvent::Phase ph, int button, SDL_Keymod mod);
    bool stemTaken(const std::string& stem) const;
    float fitZoom() const;
    void clampCamera();

    SDL_Renderer* r_;
    Ui& ui_;
    Settings& settings_;
    std::string dataDir_;
    editor::WriteGate gate_;
    std::unique_ptr<WorkshopScreen> upload_;
    editor::EditorCore core_;
    EditorView view_;
    EditorChrome chrome_;
    editor::EditorLayout layout_;
    render::Camera cam_;
    bool panning_ = false, painting_ = false;
    float lastX_ = 0, lastY_ = 0;
    int outW_ = 0, outH_ = 0;
    bool fake_ = false;
    editor::EditorModel fakeModel_;
    std::string stem_;  // the user package being edited ("" = not saved yet / a foreign source)
    struct BrowserEntry {
        std::string label, detail, dir, stem;  // dir: the package folder (user maps)
        int group = 0;
        bool package = false, viewOnly = false;
        std::string reason;
        std::string map, mis, ini;   // the files (paths; "" = none)
        std::string where;           // English key: "Skirmish map", "Campaign mission" ...
        std::string search;          // lower-case extra words
    };
    bool openEntry(const BrowserEntry& e, std::string& err);
    std::vector<BrowserEntry> browser_;
    Result result_ = Result::None;
    GameStart testStart_;
    bool viewDirty_ = true;
    bool fitPending_ = true;
    float scrollX_ = 0, scrollY_ = 0;
    std::uint64_t lastFrameNs_ = 0;
    // Pictures made for the chrome: clip ids with a thumbnail (for the tileset loaded when they were made).
    std::set<std::uint32_t> clipPictures_;
    std::string picturesTileset_;
    std::uint32_t generatorPreviewSerial_ = 0;
    editor::MapgenBackend* mapgen_ = nullptr;  // owned by core_.generator
    std::map<std::string, formats::TileAtr> attributes_;  // per tileset file, for the generator
    // Export: the folder the player picked in the system dialog (set from SDL's callback thread).
    std::mutex exportMutex_;
    std::string exportDir_;
    bool exportPicked_ = false;
    std::unique_ptr<EditorLink> link_;
    bool aiDialog_ = false;
    std::string aiError_, assistantLast_;
    void drawAssistantDialog(int outW, int outH);
    float aiDialogH_ = 0;  // the AI assistant dialog's measured height (last frame)
};

// The tools' host over an editor screen (platform/editor_assistant.cpp); `lastSummary` gets each change's line.
std::unique_ptr<editor::mcp::ToolHost> makeGameToolHost(EditorScreen& s, std::string& lastSummary);

}  // namespace d2k::platform
