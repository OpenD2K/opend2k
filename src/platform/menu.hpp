#pragma once
// Front-end menus: main menu, campaign (house -> missions -> briefing), custom missions,
// skirmish lobby, options, and the "where is the game data?" screen. Drawn with the original
// menu artwork from data/UI_GFX and FONT.FNT through the Ui toolkit.

#include "platform/artpack_download.hpp"
#include "platform/campaign_screens.hpp"
#include "platform/catalog.hpp"
#include "platform/map_library.hpp"
#include "platform/start_positions.hpp"
#include "platform/setup_guide.hpp"
#include "platform/colour_picker.hpp"
#include "platform/community_menu.hpp"
#include "platform/game_data.hpp"
#include "platform/achievements.hpp"
#include "platform/subtitle_tracks.hpp"
#ifdef D2K_SUBTITLE_TOOLS
#include "platform/subtitle_generator.hpp"
#endif
#include "platform/hud_width_editor.hpp"
#include "platform/downloads_watch.hpp"
#include "platform/installer_import.hpp"
#include "platform/key_bindings_page.hpp"
#include "platform/mp_files.hpp"
#include "platform/mod_options.hpp"
#include "platform/original_menus.hpp"
#include "platform/saves.hpp"
#include "render/image.hpp"
#include "render/map_preview.hpp"
#include "render/text.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace d2k::net {
class LanScanner;
class RegionDirectory;
struct LobbySettings;
struct LobbyState;
struct LobbyPlayer;
}

namespace d2k::platform {

class NetConnect;
struct NetGame;
class Ui;
struct ListRow;
namespace wifi {
class Server;
struct Received;
}
class Movies;
class GraphicsPreviews;
struct Settings;
class WorkshopScreen;

// Original: the original front-end pages (platform/original_menus.hpp). Menu style
// selects the pages used for Main / Skirmish / Options / Load, independently of the battlefield.
// Community / CommunityCampaign: the community campaigns & maps pages (menu_community.cpp).
// Graphics: Options -> Graphics, the preset tabs Original / Enhanced / 3D / Custom (any graphics
// mode: the page stays modern while Original is picked; Back returns to the Options twin).
// ArtPack: Options -> Art pack, the downloadable OpenD2K art pack (menu_artpack.cpp).
// Updates: Options -> Updates, the app update check + the art pack's state (menu_update.cpp).
// Welcome: the first-run page (menu_artpack.cpp): what OpenD2K is, the look (Original / Enhanced /
// 3D) and the art pack offer; shown once per install after the game data is set up.
enum class MenuPage { Main, Campaign, Missions, Briefing, Custom, Skirmish, Options, DataDir, Load, Original, Community,
                      CommunityCampaign, Movies, Graphics, ArtPack, Updates, Welcome, Setup, Multiplayer, Lobby, MpResult, Difficulty, Keys,
                      WifiReceive, WifiSend, Workshop, Achievements, Subtitles, SplitScreen };
// SplitScreen: the Skirmish page with split screen on (docs/split-screen.md 4.1), opened from Multiplayer in both menu styles.
// WifiReceive: "Receive files over Wi-Fi" (menu_wifi.cpp, platform/wifi_receive.hpp, docs/wifi-receive.md), reached from
// the data page; works without game data like DataDir.
// WifiSend: "Send to another device" (menu_wifi_send.cpp, platform/wifi_send.hpp): reads the receiving device's QR code
// with the camera (or the typed address) and sends this device's game data, cutscenes and saves to it.

struct MenuResult {
    // NetStart: a multiplayer lobby started its game; the App takes the connection (Menu::takeNet).
    // WatchReplay: the replay viewer for `path` (a .d2krep file, platform/mp_files.hpp).
    // Editor: open the map editor (docs/map-editor.md).
    enum Kind { None, Start, Quit, DataDirChosen, Load, NetStart, WatchReplay, Editor } kind = None;
    GameStart start;      // Start
    int slot = -1;        // Load: save slot (platform/saves.hpp)
    std::string dataDir;  // DataDirChosen
    std::string path;     // WatchReplay, or Editor with a copied user-map stem
};

// MenuPage::Campaign is the original campaign flow (platform/campaign_screens.hpp: house
// selection, territory map, briefing, score); Missions/Briefing remain for the custom missions.

// GameStart::campaignHouse value for games started from the custom-missions list.
constexpr int kCustomMissionsHouse = 3;

class Menu {
public:
    void fillCoopBriefing(GameStart& gs);  // a co-op game: the mission's briefing + CoopBriefing= note (0.0.7)
    Menu(SDL_Window* window, SDL_Renderer* r, Ui& ui, Settings& settings);

    // Loads the artwork and the mission/map lists from a valid data folder ("" = no data yet).
    void setData(const std::string& dataDir);
    void userMapsFolder(const std::string& path) { userMapsDir_ = path; }
    void refreshUserMaps();
    void workshopEvent(const SDL_Event& event);
    void resolveUserMap(GameStart& start) const;
    // Cutscenes (platform/movies.hpp), shared with the campaign and original page stacks.
    void setMovies(Movies* m);
    bool hasData() const { return !dataDir_.empty(); }

    void open(MenuPage p);
    MenuPage page() const { return page_; }
    // Selects a page by its --menu-page name; false if unknown.
    bool openByName(const std::string& name);
    // Back from a game. Original campaign maps: an ended battle (`score` set) opens the score
    // page and then the territory map; a quit one the territory map of the same mission.
    // Other games: skirmish lobby / custom missions / main menu.
    // `net`: a finished network match's connection (its lockstep ended, the socket kept) for "Back to lobby".
    void returnFromGame(const GameStart& start, bool won, const game::ScoreInput* score = nullptr, std::shared_ptr<NetGame> net = {});
    // A split screen game: the common result page, then the page it was started from. score null: left before the end.
    void returnFromSplit(const GameStart& start, SplitOutcome outcome, const game::ScoreInput* score);
    // A campaign-map save was loaded: its territory map (house, MissionNumber, difficulty).
    void openCampaignSave(const game::SaveMeta& m);
    // The campaign's territory map is on screen (no dialog): `--save N` writes a campaign-map save.
    bool campaignMapShown() const { return page_ == MenuPage::Campaign && campaign_->onGlobe(); }
    bool saveCampaignMap(int slot, std::string& error) { return campaign_->saveToSlot(slot, std::string(), error); }
    // Front-end music for the current page ("options", "score", "" = silence).
    std::string musicTrack() const;
    int cursorId() const;  // MOUSE.R16 cursor for the current page
    std::vector<MenuSound> takeSounds();
    void setSpeechBusy(bool b);
    void setPersistent(bool p);  // false: screenshot runs (no high-score file)
    std::function<std::vector<PadInfo>()> connectedPads;  // every gamepad (the App's Gamepad); D2K_SPLIT_PADS=N: made-up ones
    void setPreviews(GraphicsPreviews* p) { previews_ = p; }  // Options -> Graphics previews
    // Draws one frame of the current page and handles its input.
    MenuResult frame();
    bool editingMods() const;
    int awardEmperorMission(const GameStart& start) const;

    // Problems to show on the data-folder screen.
    std::vector<std::string> triedDataDirs;
    std::string dataDirError;
    // A dimmer second line under dataDirError (the installer's file size); shown only while dataDirError is still
    // the message it belongs to.
    std::uint64_t dataDirNoteBytes = 0;
    std::string dataDirNoteFor;
    std::string gameDataRoot;  // --game-data-root (empty = <pref path>/GameData)
    std::string loadError;  // shown on the Load page (a save that could not be loaded)
    // A message box over whatever page is open (a mission that could not start, ...): stays until a
    // click or a key, so a failure is never silent.
    void showNotice(const std::string& text);
    // Set when a page changed settings that should be written at once (the welcome page's
    // choice); the App saves and clears it.
    bool wantSave = false;
    // Multiplayer (menu_multiplayer.cpp, docs/multiplayer.md Phase C): after MenuResult::NetStart,
    // the started connection for App::netConnectFrame.
    std::unique_ptr<NetConnect> takeNet();
    ~Menu();

private:
    void drawNotice();
    std::string notice_;
    Uint64 noticeSince_ = 0;
    struct Stage {
        float x = 0, y = 0, s = 1;
        float wide = 1;  // phoneText(): x and widths stretched to the screen's width
        SDL_FRect r(float x0, float y0, float w, float h) const { return {x + x0 * s * wide, y + y0 * s, w * s * wide, h * s}; }
    };
    void backdrop(const render::Texture& t, float dim = 0);
    // Phones (Android: short side < 600 dp; iPhone / an iOS window under 600 pt): the 640x400 stage puts ~1 dp in a
    // stage unit there, too small to touch and read; text then scales by the density and the main
    // pages (main, skirmish, options, data folder) use their own layouts with >= 48 dp targets.
    bool phoneUi() const;
    float rawDp() const;  // output pixels per dp (Android: the screen density)
    SDL_FRect safeArea() const;  // the window's safe area (out of the notch / home bar) in output pixels
public:
    bool phoneText() const;  // phoneUi() with the Enhanced menus: the larger text and the wide stage (GitHub #109)
    // The same for the pages that lay themselves out on a 640 x 400 grid of `k` pixels (Achievements, Subtitles): how much
    // larger their text gets on a phone, as far as their rows have room. 1 anywhere else.
    float phoneGrowth(float k) const;
    float phoneLabel_ = 1, phoneBody_ = 1;  // 0.0.7's label and body size on this phone (backdrop): the least any page uses
    float dp() const;        // rawDp() times the UI scale (Settings::phoneMenuScale; Enhanced menus only)
    // Screenshot / test runs on a desktop (--phone-menus D): phoneUi() on, D output pixels per dp.
    static void forcePhoneUi(float dpPixels, const std::array<float, 4>& safeInsetsPt);

private:
    MenuResult pageMain();
    MenuResult pageCampaign();  // the original flow (CampaignScreens)
    MenuResult pageMissions(bool custom);
    MenuResult pageMissionsEmperor();    // Select mission, Emperor tab (OpenD2K's campaign)
    void missionTabs();                  // Select mission: the house tabs (+ Emperor when shipped)
    MenuResult pageBriefing();
    MenuResult pageDifficulty();         // Enhanced: the original's DIFFICULTY step before the house selection
    // A "Difficulty" row (gDifficultyLevel = Settings::skirmishDifficulty), remembered in settings.ini.
    void difficultyRow(const SDL_FRect& r);
    bool userMapList(const SDL_FRect& panel, const std::vector<ListRow>& rows, float h, float gap, bool phone);
    MenuResult pageSkirmish();
    MenuResult pageSplitMission();  // the Split screen page's co-op missions (menu_split.cpp)
    void splitKindTabs(const SDL_FRect& r, float gap);  // Skirmish | Co-op mission
    MenuResult pageOptions();
    MenuResult pageRestoreDefaults();  // the question over it (menu_restore.cpp)
    MenuResult pageGraphics();  // Options -> Graphics (preset tabs + Custom)
    MenuResult pageKeys();      // Options -> Controls -> Key bindings (platform/key_bindings_page.hpp)
    MenuResult pageDataDir();
    MenuResult pageLoad();
    MenuResult pageOriginal();
    MenuResult pageWorkshop();
    MenuResult pageAchievements();
    void openAchievements(bool fromOptions);
    awards::Book awards_;
    int awardPick_ = 0;
    bool awardReadFailed_ = false, awardsFromOptions_ = false;
    void openWorkshop(bool campaign, bool local = false);
    void showWorkshopPage(const std::string& name);  // screenshots (openByName)
    bool returnToWorkshop(const GameStart& start, bool won);
    std::shared_ptr<WorkshopScreen> workshop_;
    MenuResult pageCommunity();          // tabs: Campaigns / Maps & missions
    MenuResult pageCommunityCampaign();  // one campaign's missions with progress
    MenuResult pageSubtitles(const std::string& movieTitle);
    MenuResult pageMovies();             // rewatch the cutscenes (Enhanced main menu)
    // Multiplayer (menu_multiplayer.cpp): host / join (LAN list) and the lobby.
    MenuResult pageMultiplayer();
    MenuResult pageLobby();
    MenuResult pageMpResult();  // after a network game: the outcome, the numbers, the lobby rules it was played with
    void pollNet(MenuResult& res);
    MenuResult lobbyBriefingPage(const std::string& map, const net::LobbyState* phase);
    bool lobbyHasMatchingContent();
    const MissionInfo* lobbyDownloadedMission(const std::string& map);
    std::string lobbyDownloadedOverlay_, lobbyDownloadedMap_, lobbyDownloadedLanguage_;
    std::uint64_t lobbyDownloadedRevision_ = 0;
    MissionInfo lobbyDownloadedMission_;
    MenuResult lobbyMoviePage(const std::string& map, const net::LobbyState& phase);
    std::string missionMovie(const std::string& map, int& house) const;

public:
    // Keeps the lobby connection alive while a cutscene (watched from the lobby) has the screen.
    void pollNetDuringMovie();  // (a cutscene watched from the lobby: stay connected; a cancelled or started phase stops it)

private:
    enum class TextFieldLimit { Bytes, Characters, LocalizedBytes };
    bool textField(const SDL_FRect& r, const std::string& label, std::string& value, int id, std::size_t maxLen,
                   bool placeholder = false, TextFieldLimit limit = TextFieldLimit::Bytes, std::size_t utf8MaxLen = 0);
    std::string localFieldText(int id, const std::string& value) const;
    void stopTextInput();
    struct MpMission {
        std::string map, title, campaignId, group;  // group: the list heading ("Original", "Community - <campaign>", ...)
    };
    const std::vector<MpMission>& mpMissions() const;
    void mpHiddenMapBox(const SDL_FRect& area);  // co-op missions: the lobby hides the map
    // The multiplayer maps: the original ones, then the community's (docs/multiplayer.md "Community content").
    struct MpMap {
        std::string file, stem, name, detail, group, stockName, overlay;
        formats::MapInfo info;
        int maxPlayers = 8;
        bool community = false;
    };
    const std::vector<MpMap>& mpMaps();
    std::string mpMapTitle(const std::string& title, const std::string& file, bool host);
    // A list with group headings (rows of a disabled kind); `sel` indexes the entries, not the rows.
    struct MpEntry {
        std::string text, detail, group;
    };
    bool groupedList(const SDL_FRect& r, const std::vector<MpEntry>& entries, int& sel, float& scroll);
    mutable std::vector<MpMission> mpMissionsCache_;
    mutable std::string mpMissionsKey_;
    std::vector<MpMap> mpMapsCache_;
    bool mpMapsRead_ = false;
    MenuResult lobbyPickerPage();  // the host's map / mission chooser (grouped list + preview)
    // The lobby's free colour picker (a page of its own like the map chooser; platform/colour_picker.hpp).
    ColourPicker colourPicker_;
    bool lobbyColourPick_ = false;
    const void* lobbyColourSentFor_ = nullptr;  // the LobbyClient the saved free colour was proposed to
    MenuResult lobbyColourPage();
    int lobbyPicker_ = 0;  // the lobby's map (1) / mission (2) chooser overlay (host)
    float lobbyPickerScroll_ = 0;
    int lobbyPickerSel_ = 0;
    int lobbyPickSeat_ = -1;
    bool lobbyMapLarge_ = false;
    float lobbyMapScroll_ = 0;
    void mpMapInto(net::LobbySettings& set, int mapIndex);      // a skirmish map into lobby settings
    bool mpMissionInto(net::LobbySettings& set, int index);     // a co-op mission (its sides from the data)
    bool mpHostSettings(net::LobbySettings& set, net::LobbyPlayer& me);  // a new hosted game from the Host tab's choices
    void mpOpenHostedLobby();                                   // net_ just hosted: the remembered computer rows, the lobby
    // The host's remembered lobby (net/lobby_memory.hpp, Settings::mpLobby*): restore the Host tab's map / mission choice
    // of `mode` once per mode, save the hosted lobby when it changes, and the defaults of the graphics preset.
    void mpRestoreChoice(int mode);
    int mpRestoredMode_ = -1;
    std::string mpRememberedText_;
    void mpRememberLobby(const net::LobbyState& L);
    void mpLobbyDefaults(net::LobbySettings& set);  // "Reset to defaults": the values and rules of the current preset
    int mpNextMission(const std::string& map, const std::string& campaignId);  // co-op: the campaign's next mission (index), -1 none
    MenuResult lobbyReturningPage();  // "Back to lobby": waiting for the host to return to the room
    void mpBackToLobby();             // the result page's "Back to lobby"
    bool enterPressed_ = false;  // Enter this frame while a text field is edited
    void mpPreview(const std::string& file, bool mission, const std::string& overlay = {});
    bool openMultiplayerPreview(const std::string& name);  // --menu-page multiplayer[-join] / lobby[-client]
    std::unique_ptr<NetConnect> net_;
    std::unique_ptr<net::LanScanner> scanner_;
    bool mpHostInternet_ = false;  // the Host a game tab was opened from the Internet tab ("Choose map..."): its button returns there
    int mpTab_ = 3;          // (shown order: internet, host on LAN, join on LAN, replays) 0 host, 1 join, 2 replays, 3 internet (menu_internet.cpp)
    MenuPage splitFrom_ = MenuPage::Skirmish;  // where the split screen game was started
    bool mpFromOriginal_ = false;  // opened from the original MULTIPLAYERTYPE page: Back returns there
    int replaySel_ = 0;
    float replayScroll_ = 0;
    std::vector<ReplayEntry> replays_;  // the Replays tab's list (read when the tab opens)
    bool replaysRead_ = false;
    std::string replayDeleteArmed_;
    std::vector<MpSaveEntry> mpSaves_;  // the lobby host's "Game" row: the multiplayer saves (re-read every few s)
    std::uint64_t mpSavesAt_ = 0;
    // The last network game for the result page (MenuPage::MpResult).
    struct MpResultInfo {
        GameStart start;
        bool won = false, ended = false;
        game::ScoreInput score;
        std::shared_ptr<NetGame> net;  // the match's connection, kept for "Back to lobby" (null: none)
        SplitOutcome split = SplitOutcome::None;  // a split screen game's outcome (None: a network game)
        bool fakeReturn = false;       // --menu-page mp-result-lobby: the button without a connection
    } mpResult_;
    int mpMapSel_ = 0, mpMissionSel_ = 0, lanSel_ = 0;
    float mpListScroll_ = 0, lanScroll_ = 0, lobbyRulesScroll_ = 0, lobbyChatScroll_ = 0;
    float mpResultRulesScroll_ = 0;  // the result page's "Rules of this game" list (scrolls when it is longer than its panel)
    float lobbyRulesH_ = 0;  // the rules panel's content height last frame (the co-op reasons wrap)
    std::string mpPortText_, mpChat_;
    int editField_ = -1;     // the text field typed into (-1 none)
    struct LegacyFieldValue {
        std::string value;
        int codepage;
    };
    std::map<int, LegacyFieldValue> legacyFieldValues_;  // keep input encoding across focus changes
    std::string mpPreviewFile_;
    formats::MapInfo mpPreviewInfo_;
    bool mpPreviewOnly_ = false;  // --menu-page lobby-*: a drawn lobby without a network
    std::unique_ptr<NetConnect> previewNet_[2];  // screenshot lobbies (host + client over 127.0.0.1)
    // The Internet tab (menu_internet.cpp, docs/online-play.md): the public list, join by room code /
    // invite link, host a public or private room; the lobby's room code line and invite button.
    MenuResult pageMultiplayerInternet();
    std::string lobbyOnlineLine() const;  // "" = not an internet game
    void lobbyOnlineButton(const SDL_FRect& r);
    bool openOnlineLobbyPreview();  // --menu-page lobby-online --server HOST:PORT: a private room, host + joiner in this process
    void prefetchOnlineList();  // --menu-page multiplayer-internet: the list answered (or failed) before the frame
    std::string onlineHighPingHint(int region) const;  // "" unless that region's ping is high
    std::unique_ptr<net::RegionDirectory> regions_;   // pings + public lists of every region
    std::string regionsFor_;                          // the server list regions_ was started with
    int regionFilter_ = 0;                            // 0 = all regions, else 1 + region index
    int onlineSel_ = 0;
    float onlineScroll_ = 0;
    std::string onlineHostPassword_, onlineJoinPassword_;  // not saved
    // Art pack download (menu_artpack.cpp; platform/artpack_download.hpp): the page, the Options
    // row's label, the "download the 3D art pack?" prompt of the Graphics page (returns its
    // height in page units, 0 when not shown), and the settings switch once a download installed.
    MenuResult pageArtPack();
    std::string artPackRowLabel() const;
    float artPackPrompt(float x, float y, float w);
    bool artPackPromptWanted() const;
    static constexpr float kArtPackPromptH = 46;
    bool openArtPackPreview(const std::string& name);  // --menu-page artpack[-update|-downloading|-error|-done|-prompt]
    void applyInstalledArtPack();
    bool artPackPromptLater_ = false;  // "Later" pressed (this run)
    // A Russian repack's stock text (formats/language.hpp isStockTextRussian; menu_artpack.cpp): "your Russian translation
    // is not the original" over the main menu (both graphics modes), once per data folder until "Don't show again"
    // (Settings::ruRepackDismissed). Its button downloads the ru-ai-voices extra (the art pack downloader, progress in
    // the box) and switches to Русский (AI); with the voices already there it only switches.
    bool ruRepackDue() const;
    void drawRuRepackPrompt();
    void switchToRussian();
    bool ruRepackOpen_ = false;        // on screen (modal)
    bool ruRepackLater_ = false;       // closed this run
    bool ruRepackDontShow_ = false;    // the "Don't show again" switch
    bool ruRepackWaiting_ = false;     // our download is running: switch once it installed the voices
    // First-run "Choose your controls" modal (Settings::controlsChosen; menu_artpack.cpp), over the main menu once the welcome
    // page is done. --menu-page first-controls.
    bool controlsPromptDue() const;
    void drawControlsPrompt();
    void chooseControls(bool modern);
    bool controlsPromptOpen_ = false;
    // Weak devices: the question before 3D (menu_warn3d.cpp).
    static int load3d(const Settings& s);
    void ask3d(const Settings& before);
    void drawWarn3d();
    bool warn3dOpen_ = false, warn3dFull_ = false;
    int warn3dWanted_ = 0;  // Settings::GraphicsPreset
    bool controlsPromptLater_ = false;  // answered this run
    bool controlsPromptPreview_ = false;
    int ruRepackPreview_ = 0;          // --menu-page ru-repack (1), ru-repack-downloading (2), ru-repack-installed (3)
    // First launch, one visit per update, or opened from Options. Sub-pages return here.
    void startSetup(SetupEntry why);
    bool openSetupPreview(const std::string& name);
    void leaveSetup();
    MenuResult pageSetup();
    void chooseLook(int preset, bool apply);  // a preset card (first start: the rules and controls too)
    float setupRows(MenuResult& res, const SDL_FRect& body, float rowH, float gap, float unit);
    void setupPreset(int index);
    void acceptPs1Image();  // caller holds folderMutex_
    SetupGuide guide_;
    float guideStepScroll_ = 0, guideBodyScroll_ = 0, guideHeight_ = 0, guideHelpScroll_ = 0;
    bool guideFollow_ = false;
    std::string guideTip_, guideClip_;

    // Legacy welcome previews and shared import controls (menu_artpack.cpp).
    MenuResult pageWelcome();
    bool welcomeDue() const;
    void finishWelcome();
    // Its Download: the main pack, + the 3D Reimagined extras when that look was chosen.
    bool welcomeWantsReimagined() const;
    void welcomeDownload();
    std::string welcomeDownloadSize(const ArtPackDownloader::Status& s) const;
    // --menu-page welcome[-downloading|-installed|-failed|-cutscenes-*][-step2] (-step2: the phone Downloads step)
    bool openWelcomePreview(const std::string& name);
    bool welcomeWants3d_ = false;  // 3D picked on the welcome page: the 3D preset once the pack is installed
    int welcomeWanted3d_ = 2;      // which one (Settings::GraphicsPreset as int: ThreeD or ThreeDClassic)
    // The welcome page's "Cutscenes (optional)" box (stage units): status,
    // Add cutscene installer... (the data-folder page's import), the progress.
    void welcomeCutscenes(MenuResult& res, float x, float y, float w, float h);
    int previewCutscenes_ = -1;  // --menu-page welcome-cutscenes-*: the found count to show (-1 = real)
    // Phones (phoneUi): the welcome page in two steps, 0 "Choose your look" (three large cards) and 1
    // "Downloads" (the art pack and the cutscenes boxes with their full text, 48 dp buttons).
    MenuResult pageWelcomePhone(bool installed, bool can3d);
    int welcomeStep_ = 0;
    float welcomeScroll_ = 0;
    // The cutscenes box's state shared by both layouts: the iOS installer found in Documents, the
    // box's text and the small note under it.
    struct CutsceneBoxText {
        std::string iosInstaller;
        const char* text = nullptr;
        std::string note;
        render::Colour noteColour{176, 156, 124, 255};
    };
    CutsceneBoxText cutsceneBoxText(bool all);
    // The phone layout's cutscenes box inside `r` (pixels); draw = false only measures. Returns its height.
    float welcomeCutscenesPhone(MenuResult& res, const SDL_FRect& r, bool draw);
    // A redesign art pack is installed (Enhanced tab / Custom "Art" row: else offer it).
    bool artPackInstalled() const;
    void openArtPackFrom(const char* back);  // Options -> Art pack, Back returns to `back`
    std::string artPackBack_;          // page to return to: "graphics", "updates" or "" (Options)
    float artPackExtrasScroll_ = 0;
    // App update check (menu_update.cpp; platform/app_update.hpp): the page and the Options row.
    MenuResult pageUpdates();
    std::string updatesRowLabel() const;
    bool openUpdatesPreview(const std::string& name);  // --menu-page updates[-available|-checking|-failed|-disabled|-live]
    // Update checks (Updates and Art pack pages): a press of Check now / Retry shows "Checking..." with a
    // spinner for at least kCheckShowMs even when the answer is back at once, then the result and
    // "Checked at HH:MM" (local time) under it.
    static constexpr std::uint64_t kCheckShowMs = 650;
    static bool checkingShown(bool checking, std::uint64_t startedMs);
    static std::string checkedAtText(std::int64_t checkedAt);  // "" when never checked
    void checkingSpinner(float x, float y, float size);       // page units: top-left, side
    bool artPackCheckingShown() const;  // the art pack's manifest check, held as above (menu_artpack.cpp)
    void loadCommunityProgress();
    void saveCommunityProgress();
    // The house-selection page's Emperor button (not original; CampaignScreens::pageFor): our Emperor
    // campaign (campaigns/emperor) on the community-campaign pages of the current look. Without its
    // files (a build shipped without the folder, or game data without its base maps): the
    // community campaigns list, where the Mercenaries button leads too.
    void openEmperorCampaign();  // the Emperor's territory map (else its list)
    void openEmperorList();      // the Emperor's mission list (the community campaign page)
    bool isEmperorMission(const GameStart& start) const;  // a mission of the Emperor's campaign (its globe)
    int emperorCampaignIndex() const;  // in Catalog::community, -1 = not available
    void openOriginal(const std::vector<std::string>& stack);
    bool takeFolderResult(MenuResult& res);
    void title(const std::string& text, float x, float y);
    const MissionInfo* selectedMission() const;
    GameStart startFor(const MissionInfo& m, int house, int index) const;
    // "Play as" choice of the briefing page (not original; docs/play-as.md): the sides of the
    // mission shown (`playAsMap_`), the picked entry (0 = the mission's own side).
    void refreshPlayAs(const MissionInfo& m);
    std::vector<PlayAsOption> playAs_;
    std::string playAsMap_;
    int playAsSel_ = 0;
    // "Your house" (not original): the briefing's choice, 0 = the house of the side played (the mission's), then the
    // other two great houses (yourHouseChoices). Reset with the "Play as" choice for every mission.
    int yourHouseSel_ = 0;
    void requestFolder();
    void requestInstaller();  // SDL file dialog for the Gruntmods installer (.exe)
    // SDL file dialog for the original CD (platform/cd_import.hpp): an .iso / .cue / .bin image or the
    // CD's SETUP.EXE (a mounted CD); "Choose folder..." takes a CD folder too.
    void requestCd();
    void beginModelImport();  // shared by 3D Classic and the setup guide
    void requestPs1Image();   // SDL file dialog for a PS1 disc image (.cue / .bin)
    // Installer import shared by the data-folder and welcome pages: starts the import of a picked
    // installer (call with folderMutex_ held) / takes the finished import's result.
    void startPickedImport();
    void pollImport(MenuResult& res);
    void showImportError(const ImportResult& r);
    // Cutscenes playable now / offered (Movies::gallery()), rechecked every two seconds.
    std::pair<int, int> cutsceneCount();
    Uint64 cutscenesAt_ = 0;
    int cutscenesFound_ = 0;
    void requestTranslation();  // folder dialog for a Russian translation folder (platform/language.hpp)
    void refreshPreview();
    // iPad: the data-folder page lists what the player copied into the app's Documents
    // (platform/data_dir.hpp scanDocuments, rescanned every few seconds) instead of file dialogs.
    void refreshDocuments();
    void documentDiscs(float& y, float cx, float wide, float s, float bh);  // caller holds folderMutex_
    void documentsSection(float& y, float cx, float w, float s, float bw, float bh);
    DocumentsScan docScan_;
    Uint64 docScanAt_ = 0;

    SDL_Window* window_;
    SDL_Renderer* r_;
    Ui& ui_;
    Settings& settings_;
    std::string dataDir_;
    Catalog catalog_;
    MapLibrary library_;
    std::string userMapsDir_;
    bool userMissions_ = false;
    int userSel_ = 0;
    render::Texture title_, multi_, back_, acct_[3], logo_[3];
    render::MapPreview preview_;
    std::unique_ptr<CampaignScreens> campaign_;
    std::unique_ptr<OriginalMenus> original_;
    Movies* movies_ = nullptr;
    bool moviesFromOptions_ = false;
    int movieSel_ = 0;
    float movieScroll_ = 0;
    captions::Source subtitleSource_;
    std::string subtitleId_, subtitleFile_;
    std::uint64_t subtitleRefresh_ = 0;
    bool subtitleExists_ = false, subtitleReady_ = false;
#ifdef D2K_SUBTITLE_TOOLS
    captions::Generator subtitleJob_;
    captions::Tools subtitleTools_;
    std::uint64_t subtitleSpeechMissing_ = 0, subtitleAllMissing_ = 0;
    bool subtitleJobVisible_ = false, subtitleWasBusy_ = false;
#endif
    int musicPreview_ = 0;   // menu theme, off, then local track index + 2. Only on the General tab.
    int optionsTab_ = 0;  // OptionsTab, Graphics is its own page
    bool restoreAsk_ = false;       // "Restore default settings": the question is on the screen
    std::uint64_t restoredAt_ = 0;  // SDL_GetTicks when it was done (the button says so for a moment)
    ModOptions modOptions_;
    HudWidthEditor hudEditor_;
    float optionsScroll_ = 0;  // Options page content (stage pixels * scale)
    // The data page scrolls when it is taller than the screen (Tempgame, Discord 2026-12-16: on a 2400x1080 phone the
    // last rows, Copy log and Back, were cut off); its content height is measured on the previous frame.
    float dataDirScroll_ = 0, dataDirContentH_ = 0;
    // Graphics page: the tab shown (Settings::GraphicsPreset as int; Original..Custom), its scroll,
    // and the previews rendered from the data (GraphicsPreviews).
    int graphicsTab_ = 1;
    float graphicsScroll_ = 0;
    KeyEditorState keyEditor_;  // Options -> Controls -> Key bindings
    float optionsListH_ = 0;   // the Options page rows as last drawn (page units): its scroll height (the estimate ran short)
    float classicCardH_ = 0;  // 3D Classic preview and translated disc controls as last drawn
    float graphicsListH_ = 0;  // the Custom tab's rows as last drawn (page units): the scroll area's height
    GraphicsPreviews* previews_ = nullptr;  // the App's (platform/preset_previews.hpp)
    std::string forcedProbe_;               // --menu-page graphics-custom-N: the row compared
    int previewFor_ = -1;

    MenuPage page_ = MenuPage::Main;
    Stage st_;
    float ts_ = 1;  // text scale
    int house_ = 0;
    bool emperorTab_ = false;             // Select mission shows the Emperor tab (campaigns/emperor)
    bool briefingFromCustom_ = false;
    bool briefingFromCommunity_ = false;  // briefing of a community campaign mission (customSel_)
    int communityTab_ = 0;                // 0 campaigns, 1 maps & missions
    int communitySel_ = 0;                // campaign
    int communityRowSel_ = 0;             // row of the campaign page
    float communityScroll_ = 0;
    float communityInfoScroll_ = 0;
    formats::CommunityProgress progress_;
    bool persistent_ = true;
    int missionSel_[3] = {0, 0, 0}, customSel_ = 0, mapSel_ = 0;
    float listScroll_ = 0, briefScroll_ = 0;
    bool lobbyMovieStarted_ = false, lobbyMovieMine_ = false;  // the shared intro movie phase: this machine's movie started / playing
    bool lobbyBriefing_ = false;  // co-op lobby: the local Briefing overlay (menu_multiplayer.cpp); never networked
    float lobbyBriefScroll_ = 0;
    int splitMissionSel_ = -1;               // the split screen page's mission (an mpMissions() index), -1: from the settings
    float splitMissionScroll_ = 0;
    std::optional<GameStart> splitPending_;  // its game starts when the intro movie is over
    float skirmishRulesScroll_ = 0;  // short phone screens
    int skirmishTab_ = 0, skirmishSeat_ = 0;
    float skirmishPlayersScroll_ = 0;
    std::string skirmishPinMap_;
    StartPicks skirmishPicks_;
    void skirmishTable(const SDL_FRect& area, float rowHeight, float scale, bool phone);
    // Split screen in the lobby (docs/split-screen.md 4.2). lobbySplit_: the table has player 2.
    bool lobbySplit_ = false;
    SplitRole lobbyRole_ = SplitRole::Ally;  // the choice, or what the map allows
    bool splitSwapped_ = false;              // Swap gamepads: for the next start
    SplitSeats lobbySeats_;
    std::uint64_t lobbySeatsAt_ = 0;
    const char* splitReason();               // refreshes lobbySeats_; why a split screen game cannot start, nullptr = it can
    std::string splitDevice(int player) const;
    std::vector<PadInfo> lobbyPads_;
    int lobbyComputers() const;
    std::vector<int> lobbyAiTeams() const;
    int lobbyPick(int row) const {  // the row's place in skirmishPicks_, -1: a shared base has no second one
        if (!lobbySplit_ || lobbyRole_ != SplitRole::Shared) return row;
        return row == 0 ? 0 : row == 1 ? -1 : row - 1;
    }
    void skirmishRules(const SDL_FRect& area, float rowHeight, float gap, bool phone);

    std::vector<SaveSlot> slots_;  // Load page (read when the page opens)
    bool loadFromGlobe_ = false;   // Load page opened from the territory map: Back returns there
    int slotSel_ = 0;
    float slotScroll_ = 0;  // index into the starting-units choices

    std::mutex folderMutex_;
    std::string pickedFolder_;
    SDL_DialogFileFilter folderFilters_[2]{};  // kept alive until the dialog callback
    bool folderPending_ = false, folderPicked_ = false;
    // Building the data folder from the Gruntmods installer (data-folder page).
    std::string pickedInstaller_;
    bool installerPicked_ = false;
    bool pickedIsCd_ = false;  // pickedInstaller_ is the original CD (requestCd; Android: a content:// URI)
    std::string pickedPs1_;
    bool ps1Picked_ = false;
    bool classicImport_ = false, classicPickFailed_ = false;  // 3D Classic disc picker / device import
    std::string pickedTranslation_;
    bool translationPicked_ = false;
    std::unique_ptr<InstallerImportTask> import_;
    bool importCancelled_ = false;
    bool previewImport_ = false;  // --menu-page datadir-progress (screenshot of the progress view)
    struct {
        const char* key = "";
        std::string moviesDir;
        std::size_t files = 0;
    } importInfo_;
    std::string importInfoText() const;
    std::string dataDirErrorText() const;
    // Desktop data-folder page without game data: the Downloads folder is checked every 2 s while the page is open
    // for a Gruntmods Edition installer the player already has; "Found: <name> - Unpack" imports it
    // (platform/downloads_watch.hpp).
    GruntmodsDownloadWatch downloadsWatch_;

    // "Receive files over Wi-Fi" (menu_wifi.cpp): the server runs only while MenuPage::WifiReceive is open.
    MenuResult pageWifiReceive();
    void startWifiReceive();
    void stopWifiReceive();
    std::string wifiReceivedDir() const;  // <pref path>/Received
    void wifiRefreshSaves();               // the page's "Your saved games" list
    void wifiHandle(const wifi::Received& f, MenuResult& res);
    void wifiPollImport(MenuResult& res);
    void wifiFinish(int id, bool ok, const std::string& message);
    void wifiBuildQr(const std::string& url);
    bool openWifiPreview(const std::string& name);  // --menu-page wifi[-receiving|-unpacking|-done|-error|-noaddress]
    std::unique_ptr<wifi::Server> wifi_;
    std::string wifiError_, wifiAddress_, wifiMessage_, wifiPendingCue_;
    bool wifiFromSubtitles_ = false;
    bool wifiMessageOk_ = true;
    Uint64 wifiAddressAt_ = 0;
    int wifiImportId_ = 0;                      // the upload whose installer / CD import_ unpacks (0 = none)
    std::vector<std::string> wifiDeleteAfter_;  // received files removed once that import ends
    int wifiCutscenes_ = 0;                     // loose VQA files received on this page
    std::vector<std::uint8_t> wifiQr_;          // QR modules (row-major) of wifiQrFor_
    int wifiQrSize_ = 0;
    std::string wifiQrFor_;
    int wifiPreview_ = 0;         // screenshots: 1 receiving, 2 unpacking, 3 done, 4 error, 5 no address
    bool wifiAutoShown_ = false;  // TV without game data: the page was opened by itself once

    // "Send to another device" (menu_wifi_send.cpp): the camera is open and a send runs only while MenuPage::WifiSend is open.
    MenuResult pageWifiSend();
    void startWifiSend();
    void stopWifiSend();
    bool openWifiSendPreview(const std::string& name);  // --menu-page wifi-send[-confirm|-sending|-done|-error]
    bool wifiSendAvailable() const;                      // the data page shows the button (not on a TV)
    // "Copy log" (data page; platform/log_share.hpp): opend2k.log's head + tail on the clipboard, home folder as "~".
    void copyLogToClipboard();
    Uint64 logCopiedAt_ = 0;  // SDL_GetTicks of the last Copy log, for the button's "Log copied" / "No log yet" label
    bool logCopyOk_ = false;
    struct WifiSendState;
    struct WifiSendDeleter {
        void operator()(WifiSendState* p) const;
    };
    std::unique_ptr<WifiSendState, WifiSendDeleter> wifiSend_;
};

}  // namespace d2k::platform
