#include "platform/menu.hpp"
#include "formats/mod_layer.hpp"
#include "platform/menu_starts.hpp"
#include "platform/map_labels.hpp"

#include "platform/cd_import.hpp"
#include "net/discovery.hpp"
#include "platform/net_game.hpp"
#include "platform/platform_info.hpp"
#include "platform/pointer.hpp"

#include "formats/io.hpp"
#include "formats/map.hpp"
#include "formats/content_manifest.hpp"
#include "platform/data_dir.hpp"
#include "platform/app_update.hpp"
#include "platform/artpack_download.hpp"
#include "platform/game_options.hpp"
#include "platform/option_clips.hpp"
#include "platform/language.hpp"
#include "platform/movies.hpp"
#include "platform/preset_previews.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "platform/user_data.hpp"
#include "platform/log_share.hpp"
#include "platform/wifi_receive.hpp"
#include "render/art_pack.hpp"
#include "render/ui_text.hpp"

#include <functional>
#include <iterator>
#include <vector>
#include <algorithm>
#include <optional>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>

namespace d2k::platform {

namespace {

// Starting credits: the original lobbies' slider (UI_DATA Skirmish.uil / hostMP2.uil ... VALUEBAR creditBar
// "2500 7000 500") = 2500..7000 in steps of 500. 1000 and the larger budgets are additional choices (
// CTLN7, Discord 2026-12-02). A saved amount not in the list (0.0.4 offered 7500) picks the nearest entry.
const std::vector<int> kCredits = {1000, 2500, 3000, 3500, 4000, 4500, 5000, 5500, 6000, 6500, 7000, 10000, 15000, 20000, 25000, 50000, 100000};
int nearestCreditIndex(const std::vector<int>& v, int value) {
    int best = 0;
    for (int i = 1; i < int(v.size()); ++i)
        if (std::abs(v[size_t(i)] - value) < std::abs(v[size_t(best)] - value)) best = i;
    return best;
}

using render::tr;
using render::trf;

// "<pattern with one %s>" filled with a display string.
std::string trs(const char* english, const std::string& arg) {
    const std::string pat = tr(english), a = uiUtf8(arg);
    const auto at = pat.find("%s");
    return at == std::string::npos ? pat + " " + a : pat.substr(0, at) + a + pat.substr(at + 2);
}

// Two-string variant ("%s  -  by %s").
std::string trs2(const char* english, const std::string& a0, const std::string& b0) {
    const std::string a = uiUtf8(a0), b = uiUtf8(b0);
    std::string pat = tr(english);
    const auto at = pat.find("%s");
    if (at == std::string::npos) return pat;
    pat = pat.substr(0, at) + a + pat.substr(at + 2);
    const auto at2 = pat.find("%s", at + a.size());
    return at2 == std::string::npos ? pat : pat.substr(0, at2) + b + pat.substr(at2 + 2);
}

// Render the stored installer and folder messages in the current UI language.
std::string trMessage(const std::string& msg) {
    if (const char* t = tr(msg); t != msg.c_str() && msg != t) return t;
    for (const char* prefix : {"Not a usable installer: ", "Not a usable Dune 2000 CD: ", "Cannot move the unpacked files into place: ",
                               "Cannot unpack the CD: ", "No Dune 2000 data found in ", "No translation text, voices or movies found in "}) {
        const std::string p(prefix);
        if (msg.rfind(p, 0) == 0) return trs((p.substr(0, p.size() - 1) + " %s").c_str(), msg.substr(p.size()));
    }
    return msg;
}

// One entry of the "Play as" choice: the house name, the side number when several sides share
// the house, and a mark on the mission's own side.
std::string playAsLabel(const std::vector<PlayAsOption>& v, std::size_t i) {
    const PlayAsOption& o = v[i];
    const auto same = std::count_if(v.begin(), v.end(), [&](const PlayAsOption& p) { return p.house == o.house; });
    std::string l = tr(houseName(o.house));
    if (same > 1) l = trf("%s (side %d)", l.c_str(), o.side);
    if (o.original) l = trf("%s - mission side", l.c_str());
    return l;
}

// The modern Movies page title of a gallery entry (Movies::gallery() keeps the English).
std::string movieTitle(const Movies::Entry& e) {
    static const char* const kHouse[3] = {"Atreides", "Harkonnen", "Ordos"};
    const int h = std::clamp(e.house, 0, 2);
    const std::string hn = kHouse[h];
    if (e.name.rfind("mve_house_", 0) == 0) return tr("House " + hn);
    if (e.name.rfind("mve_briefing_", 0) == 0) return trf((hn + " mission %d").c_str(), e.name.back() - '0');
    if (e.name.size() > 5 && e.name.compare(e.name.size() - 5, 5, "_wins") == 0) return tr(hn + " victory");
    if (e.name == "mve_lost") return tr(hn + " defeat");
    return tr(e.title);
}

}  // namespace

Menu::Menu(SDL_Window* window, SDL_Renderer* r, Ui& ui, Settings& settings)
    : window_(window), r_(r), ui_(ui), settings_(settings), preview_(r),
      campaign_(std::make_unique<CampaignScreens>(r, ui, settings)),
      original_(std::make_unique<OriginalMenus>(r, ui, settings)) {}

void Menu::setMovies(Movies* m) {
    movies_ = m;
    campaign_->setMovies(m);
    original_->setMovies(m);
}

void Menu::setData(const std::string& dataDir) {
    dataDir_ = dataDir;
    previewFor_ = -1;
    mpMapsRead_ = false;
    mpMissionsCache_.clear();
    lobbyDownloadedOverlay_.clear();
    if (dataDir.empty()) return;
    const std::string gfx = formats::findGameFile(dataDir, "UI_GFX");
    const std::string d = gfx.empty() ? dataDir + "/UI_GFX" : gfx;
    // The language's own title art (the Russian translation's UI_gfx) first.
    const std::string& over = uiGfxOverlayDir();
    title_ = render::Texture::load(r_, !over.empty() && !formats::findGameFile(over, "Title.tga").empty() ? over : d, "Title.tga");
    multi_ = render::Texture::load(r_, d, "MULTIUI.TGA");
    back_ = render::Texture::load(r_, d, "back.tga");
    acct_[0] = render::Texture::load(r_, d, "AACCT.TGA");
    acct_[1] = render::Texture::load(r_, d, "HACCT.TGA");
    acct_[2] = render::Texture::load(r_, d, "OACCT.TGA");
    logo_[0] = render::Texture::load(r_, d, "ATLOGO.BMP");
    logo_[1] = render::Texture::load(r_, d, "HKLOGO.BMP");
    logo_[2] = render::Texture::load(r_, d, "ORLOGO.BMP");
    catalog_ = Catalog::load(dataDir);
    loadCommunityProgress();
    campaign_->setData(dataDir, &catalog_);
    original_->setData(dataDir, &catalog_);
    original_->setCommunityProgress(&progress_);
    refreshUserMaps();
}

void Menu::refreshUserMaps() {
    previewFor_ = -1;
    mpPreviewFile_.clear();
    mpMapsRead_ = false;
    mpMissionsCache_.clear();
    mpRestoredMode_ = -1;
    skirmishPinMap_.clear();
    userSel_ = mapSel_ = 0;
    library_.assign(catalog_, loadUserMaps(userMapsDir_, dataDir_));
    for (std::size_t i = 0; i < library_.skirmish.size(); ++i)
        if (library_.skirmish[i].stem == settings_.skirmishMap) mapSel_ = int(i);
}

void Menu::openOriginal(const std::vector<std::string>& stack) {
    page_ = MenuPage::Original;
    original_->open(stack);
}

void Menu::open(MenuPage p) {
    // An import can reload the data and ask to open Main. Keep the player on the
    // guide step they came from until they choose Finish or Skip.
    if (guide_.entry != SetupEntry::None && (p == MenuPage::Options || p == MenuPage::Main)) p = MenuPage::Setup;
    if (classicImport_ && guide_.choosingModels() && (p == MenuPage::Graphics || p == MenuPage::Setup)) {
        classicImport_ = false;
        p = MenuPage::Setup;
    }
    if (p != MenuPage::WifiReceive) wifiFromSubtitles_ = false;
    if (p != MenuPage::Movies && p != MenuPage::Subtitles && !wifiFromSubtitles_) moviesFromOptions_ = false;
    if (p != MenuPage::WifiReceive) stopWifiReceive();  // (also before the original pages below)
    if (p != MenuPage::WifiSend) stopWifiSend();
    if (p != MenuPage::Options) musicPreview_ = 0;
    if (p == MenuPage::Options) modOptions_ = {};
    if (p == MenuPage::Subtitles) {
        subtitleRefresh_ = 0;
        subtitleSource_ = {};
        subtitleId_.clear();
#ifdef D2K_SUBTITLE_TOOLS
        subtitleJobVisible_ = subtitleJob_.status().busy();
#endif
    }
    // Original menus -> the original pages for the screens that have one.
    if (!settings_.enhancedMenus() && hasData()) {
        switch (p) {
        case MenuPage::Main: openOriginal({"MAINMENU"}); return;
        case MenuPage::Skirmish: openOriginal({"MAINMENU", "MULTIPLAYERTYPE", "SKIRMISH"}); return;
        case MenuPage::Load: {
            openOriginal({"MAINMENU"});
            original_->openByName("load");
            return;
        }
        case MenuPage::Community:
            original_->openCommunity(communityTab_, communityTab_ == 0 ? communitySel_ : customSel_);
            page_ = MenuPage::Original;
            return;
        case MenuPage::CommunityCampaign:
            original_->openCommunityCampaign(communitySel_, -1);
            page_ = MenuPage::Original;
            return;
        default: break;
        }
    }
    // The art pack's and the app's update checks: only when the player opens Options (never at
    // startup), once per run.
    if (p == MenuPage::Options || p == MenuPage::Graphics || p == MenuPage::ArtPack || p == MenuPage::Updates ||
        p == MenuPage::Welcome)
        ArtPackDownloader::instance().autoCheck(settings_.artPackUpdateCheck);
    if (p == MenuPage::Options || p == MenuPage::Updates) AppUpdateChecker::instance().autoCheck(settings_.artPackUpdateCheck);
    page_ = p;
    // The Wi-Fi receiver runs only while its page is open (a reopen keeps it: the App reopens the page after a
    // received game data folder was loaded).
    if (p == MenuPage::WifiReceive) startWifiReceive();
    if (p == MenuPage::WifiSend) startWifiSend();
    if (p == MenuPage::Lobby) lobbyDownloadedOverlay_.clear();
    // Shared option clips stay loaded while a page that uses them is open.
    if (p != MenuPage::Options && p != MenuPage::Graphics && p != MenuPage::Skirmish && p != MenuPage::SplitScreen && p != MenuPage::Setup) OptionClips::release();
    if (p != MenuPage::Missions && p != MenuPage::Briefing) emperorTab_ = userMissions_ = false;
    loadFromGlobe_ = false;
    ui_.resetFocus(p == MenuPage::Briefing ? 1 : 0);  // briefing: the Start button
    if (p == MenuPage::Options) ui_.resetFocus(optionsTab_);
    if (p == MenuPage::Welcome)  // the card of the look in use
        ui_.resetFocus(std::min(static_cast<int>(settings_.activePreset()), static_cast<int>(Settings::GraphicsPreset::Enhanced)));
    if (p == MenuPage::Campaign && hasData()) campaign_->openHouseSelect();
    listScroll_ = 0;
    briefScroll_ = 0;
    if ((p == MenuPage::Skirmish || p == MenuPage::SplitScreen) && mapSel_ >= 0 && mapSel_ < int(library_.skirmish.size()) &&
        (mapClass(library_.skirmish[mapSel_].info) != game::MapClass::Original || std::size_t(mapSel_) >= catalog_.skirmish.size()))
        listScroll_ = Ui::kShowSelected;
    if (p == MenuPage::Graphics) {
        ui_.resetFocus(static_cast<int>(OptionsTab::Graphics));  // the Graphics tab of the Options strip
        settings_.refreshPs1Models();  // the drive may have been connected or removed
        graphicsTab_ = static_cast<int>(classicImport_ ? Settings::GraphicsPreset::ThreeDClassic : settings_.activePreset());
        classicImport_ = classicPickFailed_ = false;
        graphicsScroll_ = 0;
    }
    if (p == MenuPage::Load) {
        slots_ = listSaveSlots(true);  // (with the autosaves)
        slotScroll_ = 0;
        slotSel_ = 0;  // the newest save
        std::int64_t newest = INT64_MIN;
        for (const SaveSlot& sl : slots_)
            if (sl.valid && sl.meta.savedAt > newest) { newest = sl.meta.savedAt; slotSel_ = sl.index; }
    } else {
        loadError.clear();
    }
}

bool Menu::openByName(const std::string& name) {
    if (name == "hud-width") {
        open(MenuPage::Graphics);
        hudEditor_.open(settings_);
        ui_.resetFocus(0);
        return true;
    }
    // Original-only pages (any graphics mode), and the original versions of the modern pages.
    if (name == "difficulty" && settings_.enhancedMenus()) {
        open(MenuPage::Difficulty);
        return true;
    }
    static const char* const kOriginalOnly[] = {"credits", "skirmish-score", "difficulty", "select-mission", "mptype",
                                                "no-saves", "custom-missions",
                                                "original-community", "original-community-maps",
                                                "original-community-campaign"};
    for (const char* n : kOriginalOnly) {
        if (name == n) {
            page_ = MenuPage::Original;
            return original_->openByName(name);
        }
    }
    if (!settings_.enhancedMenus() && (name.empty() || name == "main" || name == "skirmish" || name == "load")) {
        page_ = MenuPage::Original;
        return original_->openByName(name.empty() ? "main" : name);
    }
    if (name.rfind("multiplayer", 0) == 0 || name.rfind("lobby", 0) == 0 || name.rfind("mp-result", 0) == 0 || name.rfind("split-result", 0) == 0) return openMultiplayerPreview(name);
    if (name.empty() || name == "main") open(MenuPage::Main);
    else if (name == "campaign" || name == "house") open(MenuPage::Campaign);
    else if (name.rfind("house-confirm", 0) == 0 || name.rfind("campaign-map", 0) == 0 || name.rfind("briefing-original", 0) == 0 ||
             name.rfind("briefing-emperor", 0) == 0 || name.rfind("score", 0) == 0 || name == "quit-campaign") {
        page_ = MenuPage::Campaign;
        return campaign_->openByName(name);
    }
    else if (name == "missions" || name == "missions-a") { house_ = 0; open(MenuPage::Missions); emperorTab_ = false; }
    else if (name == "missions-h") { house_ = 1; open(MenuPage::Missions); emperorTab_ = false; }
    else if (name == "missions-o") { house_ = 2; open(MenuPage::Missions); emperorTab_ = false; }
    else if (name == "missions-e" || name.rfind("briefing-e", 0) == 0) {
        // Select mission, Emperor tab (OpenD2K's campaign); "briefing-e[N]": the briefing of its N-th row.
        const int idx = emperorCampaignIndex();
        if (idx < 0) return false;
        communitySel_ = idx;
        communityRowSel_ = name == "missions-e" ? -1 : std::atoi(name.c_str() + 10);
        open(MenuPage::Missions);
        emperorTab_ = true;
        if (name != "missions-e") {
            const auto rows = communityRows(catalog_, catalog_.community[std::size_t(idx)], progress_);
            if (rows.empty()) return false;
            communityRowSel_ = std::clamp(communityRowSel_, 0, int(rows.size()) - 1);
            customSel_ = rows[std::size_t(communityRowSel_)].mission;
            briefingFromCustom_ = briefingFromCommunity_ = true;
            open(MenuPage::Briefing);
        }
    }
    else if (name == "briefing") { briefingFromCustom_ = briefingFromCommunity_ = false; open(MenuPage::Briefing); }
    else if (name.rfind("briefing-a", 0) == 0 && name.size() > 10 && std::isdigit(static_cast<unsigned char>(name[10]))) {
        // briefing-a<index>[-as<n>]: an Atreides campaign mission (list index) with the n-th
        // "Play as" entry picked (screenshots of the play-as choice).
        house_ = 0;
        missionSel_[0] = std::atoi(name.c_str() + 10);
        briefingFromCustom_ = briefingFromCommunity_ = false;
        open(MenuPage::Briefing);
        if (const MissionInfo* m = selectedMission()) refreshPlayAs(*m);
        if (const auto at = name.find("-as"); at != std::string::npos) playAsSel_ = std::atoi(name.c_str() + at + 3);
        if (const auto at = name.find("-house"); at != std::string::npos) yourHouseSel_ = std::atoi(name.c_str() + at + 6);
    }
    else if (name == "custom") open(MenuPage::Custom);
    else if (name == "achievements") openAchievements(false);
    else if (name == "workshop") openWorkshop(false, true);
    else if (name == "workshop-browse") openWorkshop(false);
    else if (name == "workshop-account" || name == "workshop-signin" || name == "workshop-review" || name == "workshop-rate") {
        openWorkshop(false, true);
        showWorkshopPage(name);
    }
    else if (name == "campaign-editor") openWorkshop(true);
    else if (name == "community") { communityTab_ = 0; open(MenuPage::Community); }
    else if (name == "community-maps") { communityTab_ = 1; open(MenuPage::Community); }
    else if (name == "community-campaign") {
        // The largest campaign with an arc structure if any (a representative page).
        communitySel_ = 0;
        for (int i = 0; i < int(catalog_.community.size()); ++i)
            if (catalog_.community[std::size_t(i)].chapters > 0) communitySel_ = i;
        communityRowSel_ = -1;
        open(MenuPage::CommunityCampaign);
    }
    else if (name == "community-briefing") {
        communitySel_ = 0;
        const auto rows = catalog_.community.empty() ? std::vector<CommunityRow>{}
                                                     : communityRows(catalog_, catalog_.community[0], progress_);
        if (!rows.empty()) customSel_ = rows[0].mission;
        briefingFromCustom_ = true;
        briefingFromCommunity_ = true;
        open(MenuPage::Briefing);
    }
    else if (name == "emperor" || name == "emperor-list" || name.rfind("emperor-briefing", 0) == 0) {
        // Our Emperor campaign as the house-selection page's button opens it (its territory map);
        // "emperor-list": its mission list (community page); "emperor-briefing[-N]": the briefing of its
        // N-th mission row (Enhanced: the briefing page; Original: that row selected, the briefing beside the list).
        const int idx = emperorCampaignIndex();
        if (idx < 0) return false;
        const int n = name.size() > 17 ? std::atoi(name.c_str() + 17) : 0;
        if (name == "emperor") {
            openEmperorCampaign();
            if (page_ == MenuPage::Campaign) campaign_->openByName("campaign-map-e1");  // (finished animation)
            return true;
        }
        openEmperorList();
        if (name == "emperor-list") return true;
        const auto rows = communityRows(catalog_, catalog_.community[std::size_t(idx)], progress_);
        if (rows.empty()) return false;
        const int row = std::clamp(n, 0, int(rows.size()) - 1);
        if (page_ == MenuPage::Original) {
            original_->openCommunityCampaign(idx, row);
        } else {
            communityRowSel_ = row;
            customSel_ = rows[std::size_t(row)].mission;
            briefingFromCustom_ = briefingFromCommunity_ = true;
            open(MenuPage::Briefing);
        }
    }
    else if (name == "skirmish") open(MenuPage::Skirmish);
    else if (name == "skirmish-rules") { skirmishTab_ = 2; open(MenuPage::Skirmish); }
    else if (name.rfind("split-mission", 0) == 0) {  // split-mission[-MAP]: the co-op missions of the Split screen page
        settings_.splitMission = true;
        if (name.size() > 14) settings_.splitMissionMap = name.substr(14);
        open(MenuPage::SplitScreen);
    }
    else if (name.rfind("split-screen", 0) == 0 || name.rfind("skirmish-split", 0) == 0) {
        // The Players tab (skirmish-split: of the Skirmish page). A digit at the end: that many opponents on a map for them.
        const int n = std::isdigit(static_cast<unsigned char>(name.back())) ? name.back() - '0' : 2;
        for (std::size_t i = 0; i < library_.skirmish.size(); ++i)
            if (library_.skirmish[i].maxPlayers >= std::min(n + 2, 8)) {
                mapSel_ = int(i);
                break;
            }
        settings_.splitOpponents = n;
        skirmishTab_ = 1;
        const bool page = name.rfind("split-screen", 0) == 0;
        settings_.splitMission = false;
        if (!page) settings_.splitScreen = true;
        open(page ? MenuPage::SplitScreen : MenuPage::Skirmish);
    }
    else if (name == "skirmish-team" || name == "skirmish-team-phone") {  // the Players table: you + an ally vs two computers
        for (std::size_t i = 0; i < library_.skirmish.size(); ++i)
            if (library_.skirmish[i].maxPlayers >= 4) {
                mapSel_ = int(i);
                break;
            }
        settings_.skirmishAi = 3;
        settings_.skirmishTeam = 1;
        settings_.skirmishAiSlots[0] = {2, 2, 1, 2};
        settings_.skirmishAiSlots[1] = {1, -1, 2, -1};
        settings_.skirmishAiSlots[2] = {-1, 5, 2, 0};
        skirmishTab_ = 1;
        open(MenuPage::Skirmish);
    }
    else if (name == "warn-3d" || name == "warn-3d-classic") {  // the question before 3D on a weak device
        open(MenuPage::Graphics);
        warn3dOpen_ = true;
        warn3dFull_ = name == "warn-3d";
        warn3dWanted_ = static_cast<int>(warn3dFull_ ? Settings::GraphicsPreset::ThreeD : Settings::GraphicsPreset::ThreeDClassic);
    }
    else if (name == "options-restore") {  // the question before the reset
        optionsTab_ = int(OptionsTab::General);
        open(MenuPage::Options);
        restoreAsk_ = true;
    }
    else if (name == "options" || name == "options-general" || name == "settings" || name == "game-options" ||
             name == "language" || name == "sound") {
        optionsTab_ = int(OptionsTab::General);
        open(MenuPage::Options);
    }
    else if (name == "options-controls") { optionsTab_ = 1; open(MenuPage::Options); }
    else if (name == "options-controls-end") { optionsTab_ = 1; open(MenuPage::Options); optionsScroll_ = 1e6f; }  // (its last rows)
    else if (name == "options-rules") { optionsTab_ = 2; open(MenuPage::Options); }
    else if (name.rfind("options-", 0) == 0 && openControlsTopic(name.substr(8))) { optionsTab_ = 1; open(MenuPage::Options); }  // options-orders ...
    else if (name.rfind("options-", 0) == 0 && openRulesTopic(name.substr(8))) { optionsTab_ = 2; open(MenuPage::Options); }  // options-economy ...
    else if (name == "options-interface") { optionsTab_ = int(OptionsTab::Interface); open(MenuPage::Options); }
    else if (name == "options-mods") { optionsTab_ = int(OptionsTab::Mods); open(MenuPage::Options); }
    else if (name == "keys" || name == "keys-capture" || name == "keys-conflict" || name == "keys-wasd") {
        // Options -> Controls -> Key bindings; -capture: waiting for a key; -conflict: the swap question (D for Stop);
        // -wasd: the WASD preset applied (one-frame runs never save settings).
        keyEditor_ = KeyEditorState{};
        if (name == "keys-wasd") settings_.keys = keyPreset(KeyPreset::Wasd);
        if (name == "keys-capture") keyEditor_.startCapture(KeyAction::Stop, 0);
        if (name == "keys-conflict") {
            keyEditor_.askAction = KeyAction::Stop;
            keyEditor_.askChord = KeyChord{SDL_SCANCODE_D, false};
        }
        optionsTab_ = 1;
        open(MenuPage::Keys);
    }
    else if (name == "graphics") open(MenuPage::Graphics);
    else if (name.rfind("artpack", 0) == 0) return openArtPackPreview(name);
    else if (name.rfind("setup", 0) == 0) return openSetupPreview(name);
    else if (name.rfind("welcome", 0) == 0) return openWelcomePreview(name);
    else if (name == "ru-repack" || name == "ru-repack-downloading" || name == "ru-repack-installed") {
        // The Russian repack prompt over the main menu (shown as if the stock text were Russian).
        ruRepackPreview_ = name == "ru-repack" ? 1 : name == "ru-repack-downloading" ? 2 : 3;
        open(MenuPage::Main);
    }
    else if (name == "first-controls") {
        // The first-run controls question over the main menu (--graphics original|enhanced picks the highlighted default).
        controlsPromptPreview_ = true;
        open(MenuPage::Main);
    }
    else if (name.rfind("updates", 0) == 0) return openUpdatesPreview(name);
    else if (name == "graphics-original" || name == "graphics-enhanced" || name == "graphics-3d" || name == "graphics-3d-classic") {
        // Screenshots of a preset tab: the preset applied (one-frame runs never save settings).
        const Settings::GraphicsPreset p = Settings::graphicsPresetFrom(name.substr(9));
        const bool no3d = Settings::isThreeDPreset(p) && !Settings::modelPackInstalled();  // the tab only explains
        if (!no3d) settings_.applyPreset(p);
        open(MenuPage::Graphics);
        if (no3d) graphicsTab_ = static_cast<int>(p);
    }
    else if (name == "graphics-custom" || name == "graphics-custom-end") {  // -end: scrolled to the bottom
        open(MenuPage::Graphics);
        graphicsTab_ = static_cast<int>(Settings::GraphicsPreset::Custom);
        if (name == "graphics-custom-end") graphicsScroll_ = 1e6f;
    }
    else if (name.rfind("graphics-custom-", 0) == 0) {  // graphics-custom-<PictureOption number>: that row compared
        open(MenuPage::Graphics);
        graphicsTab_ = static_cast<int>(Settings::GraphicsPreset::Custom);
        forcedProbe_ = name.substr(16);
    }
    else if (name == "datadir") open(MenuPage::DataDir);
    else if (name == "datadir-damaged" || name == "datadir-notinstaller") {  // the error state, as the import reports it
        ImportResult r;
        r.errorKind = name == "datadir-damaged" ? formats::nsis::ErrorKind::Truncated : formats::nsis::ErrorKind::NotAnInstaller;
        r.error = "Not a usable installer: NSIS: (preview)";
        r.installerBytes = 312ull * 1000 * 1000;
        showImportError(r);
        open(MenuPage::DataDir);
    }
    else if (name == "datadir-progress") { previewImport_ = true; open(MenuPage::DataDir); }
    else if (name == "datadir-nocutscenes") { previewCutscenes_ = 0; open(MenuPage::DataDir); }
    else if (name == "load") open(MenuPage::Load);
    else if (name == "movies") open(MenuPage::Movies);
    else if (name == "subtitles") open(MenuPage::Subtitles);
    else if (name.rfind("wifi-send", 0) == 0) return openWifiSendPreview(name);
    else if (name.rfind("wifi", 0) == 0) return openWifiPreview(name);
    else return false;
    return true;
}

void Menu::openCampaignSave(const game::SaveMeta& m) {
    page_ = MenuPage::Campaign;
    loadError.clear();
    campaign_->openSaved(m);
}

void Menu::returnFromSplit(const GameStart& start, SplitOutcome outcome, const game::ScoreInput* score) {
    if (!score) {
        open(splitFrom_);
        return;
    }
    mpResult_ = {};
    mpResult_.start = start;
    mpResult_.ended = true;
    mpResult_.score = *score;
    mpResult_.split = outcome;
    open(MenuPage::MpResult);
}

void Menu::returnFromGame(const GameStart& start, bool won, const game::ScoreInput* score, std::shared_ptr<NetGame> net) {
    if (start.replay) {  // the replay viewer: back to the replays list
        mpTab_ = 2;
        replaysRead_ = false;
        open(MenuPage::Multiplayer);
        return;
    }
    if (start.mp && !start.mp->players.empty() && start.mp->dataHash != 0) {
        // A network game: the result page (the outcome, the numbers, the lobby rules), then the multiplayer page.
        mpResult_.start = start;
        mpResult_.won = won;
        mpResult_.ended = score != nullptr;
        mpResult_.score = score ? *score : game::ScoreInput{};
        mpResult_.net = std::move(net);  // (kept for "Back to lobby" while the result page shows)
        mpResult_.fakeReturn = false;
        mpResult_.split = SplitOutcome::None;
        open(MenuPage::MpResult);
        return;
    }
    if (!start.contentOverlay.empty() && returnToWorkshop(start, won)) return;
    if (start.skirmish) {
        // Original: the result page (score.uil), Continue -> the lobby.
        if (!settings_.enhancedMenus() && score) {
            page_ = MenuPage::Original;
            original_->openScore(*score);
        } else {
            open(MenuPage::Skirmish);
        }
        return;
    }
    if (!start.contentOverlay.empty()) {
        for (std::size_t i = 0; i < library_.missions.size(); ++i) {
            if (library_.missions[i].map != start.map) continue;
            userSel_ = int(i);
            userMissions_ = true;
            open(MenuPage::Missions);
            return;
        }
    }
    int house = 0, mission = 0;
    // Played as another side (not original): no campaign / community progress, back to the list.
    const bool playAs = start.playAsSide >= 0;
    if (playAs) won = false;
    // (also `--map A1V1.MAP` runs: the original's GameType 0 is any [AHO]<n>V<v> mission)
    if (!playAs && start.campaignHouse != kCustomMissionsHouse && CampaignScreens::parseCampaignMap(start.map, house, mission)) {
        page_ = MenuPage::Campaign;
        if (score) {
            // Game__MainLoopFrame 0x448550: a win raises MissionNumber (mission 9 -> 10, the
            // end movie and the credits), then the score page; a loss keeps it (MVE_LOSE ->
            // score -> globe, FUN_004738b0).
            game::ScoreInput in = *score;
            in.myHouse = house;
            in.missionNumber = won ? mission + 1 : mission;
            campaign_->openScore(in);
            campaign_->setYourHouse(start.yourHouse);  // "Play as" (not original): the campaign goes on with it
            // ... after the movie: MVE_LOSE (lost.uil, "mve_lost" + the house letter) or, after
            // the last mission, MVE_<HOUSE>_END (AMisEnd.uil etc.: mve_<house>_wins).
            static const char* const kHouseKeys[3] = {"atreides", "harkonnen", "ordos"};
            if (movies_) {
                if (!won) movies_->play("mve_lost", house);
                else if (mission >= 9) movies_->play(std::string("mve_") + kHouseKeys[house] + "_wins", house);
            }
        } else {
            campaign_->openGlobe(house, mission, start.yourHouse);
        }
        return;
    }
    if (start.campaignHouse >= 0 && start.campaignHouse < 3) {
        house_ = start.campaignHouse;
        const int n = int(catalog_.campaign[house_].size());
        int sel = start.missionIndex;
        if (won) {
            // Next mission number (skip the alternative "b" variant of the same mission).
            const int num = sel >= 0 && sel < n ? catalog_.campaign[house_][sel].number : 0;
            while (sel + 1 < n && catalog_.campaign[house_][sel].number == num) ++sel;
            if (sel < n && catalog_.campaign[house_][sel].number == num) sel = start.missionIndex;
        }
        missionSel_[house_] = std::clamp(sel, 0, std::max(0, n - 1));
        open(MenuPage::Missions);
        return;
    }
    // OpenD2K's Emperor campaign (not original; docs/emperor-campaign.md "The territory map"): its missions
    // return to the territory map like the Houses' - the score page, then the map (+1 when won).
    if (!playAs && start.campaignHouse == kCommunityHouse && isEmperorMission(start)) {
        const int mission = campaign_->emperorMission(start.map);
        if (won) {  // (the Emperor's list and the community page show it won too)
            recordCommunityWin(catalog_, progress_, std::filesystem::path(start.map).stem().string());
            saveCommunityProgress();
        }
        page_ = MenuPage::Campaign;
        if (score) {
            game::ScoreInput in = *score;
            in.myHouse = game::kEmperorHouse;
            in.missionNumber = won ? mission + 1 : mission;
            campaign_->openScore(in);  // (no lose / end movie of our own: the score page at once)
        } else {
            campaign_->openGlobe(game::kEmperorHouse, mission);
        }
        return;
    }
    if (start.campaignHouse == kCommunityHouse || start.campaignHouse == kCustomMissionsHouse) {
        // A won community mission counts for every campaign that has it.
        if (won) {
            recordCommunityWin(catalog_, progress_, std::filesystem::path(start.map).stem().string());
            saveCommunityProgress();
        }
    }
    if (start.campaignHouse == kCommunityHouse) {
        // The campaign it was started from (a loaded save has no id: the first one with the map).
        const std::string stem = std::filesystem::path(start.map).stem().string();
        int found = -1;
        for (int i = 0; i < int(catalog_.community.size()) && found < 0; ++i)
            if (catalog_.community[std::size_t(i)].id == start.communityCampaign) found = i;
        for (int i = 0; i < int(catalog_.community.size()) && found < 0; ++i)
            for (const auto& st : catalog_.community[std::size_t(i)].steps)
                for (const auto& s2 : st.stems)
                    if (found < 0 && s2.size() == stem.size() &&
                        std::equal(s2.begin(), s2.end(), stem.begin(), [](char a, char b) {
                            return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
                        }))
                        found = i;
        if (found >= 0) communitySel_ = found;
        communityRowSel_ = -1;  // the next mission
        if (!settings_.enhancedMenus() && hasData()) {
            page_ = MenuPage::Original;
            original_->openCommunityCampaign(communitySel_, -1);
            return;
        }
        open(MenuPage::CommunityCampaign);
        return;
    }
    if (start.campaignHouse == kCustomMissionsHouse) {
        // Original: back to the custom missions page of the mission select screen.
        if (!settings_.enhancedMenus() && hasData()) {
            page_ = MenuPage::Original;
            original_->openCommunity(1, start.missionIndex);
            return;
        }
        communityTab_ = 1;
        customSel_ = std::max(0, start.missionIndex);
        open(MenuPage::Community);
        return;
    }
    open(MenuPage::Main);
}

std::string Menu::musicTrack() const {
    if (page_ == MenuPage::Options && optionsTab_ == static_cast<int>(OptionsTab::General)) {
        if (musicPreview_ == 1) return {};
        const auto& tracks = original_->musicTracks();
        if (musicPreview_ >= 2 && musicPreview_ - 2 < int(tracks.size())) return tracks[musicPreview_ - 2];
    }
    if (page_ == MenuPage::Main || page_ == MenuPage::Options || page_ == MenuPage::Graphics || page_ == MenuPage::Keys)
        return "options";
    if (page_ == MenuPage::Original) {
        if (original_->scorePage()) return "score";
        // The main menu and the dialogs over it keep options.aud; other pages are silent.
        const std::string top = original_->current();
        for (const char* m : {"MAINMENU", "DIFFICULTY", "MULTIPLAYERTYPE", "LOAD", "NO_SAVED_GAMES"})
            if (top == m) return "options";
        return {};
    }
    if (page_ == MenuPage::Campaign && campaign_->scorePage()) return "score";
    // Enhanced front end (not original, TAK02 on Discord): the main-menu theme goes on through every other page (mission
    // lists, briefings, the campaign territory map, lobbies, options). Original menus keep the original silence.
    if (settings_.enhancedMenus()) return "options";
    return {};
}

int Menu::cursorId() const { return page_ == MenuPage::Campaign ? campaign_->cursor() : 0; }
std::vector<MenuSound> Menu::takeSounds() {
    std::vector<MenuSound> s = campaign_->takeSounds();
    for (auto& m : original_->takeSounds()) s.push_back(m);
    return s;
}
void Menu::setSpeechBusy(bool b) { campaign_->setSpeechBusy(b); }
void Menu::setPersistent(bool p) {
    campaign_->persistHighScores = p;
    persistent_ = p;
}

// ---- drawing helpers -----------------------------------------------------------------------

namespace {
float gForcedPhoneDp = 0;                   // --phone-menus D (Menu::forcePhoneUi)
std::array<float, 4> gForcedSafeInsets{};  // --safe-insets with --phone-menus (points: left, top, right, bottom)
}  // namespace

void Menu::forcePhoneUi(float dpPixels, const std::array<float, 4>& safeInsetsPt) {
    gForcedPhoneDp = dpPixels;
    gForcedSafeInsets = safeInsetsPt;
}

bool Menu::phoneUi() const {
    if (gForcedPhoneDp > 0) return true;
    if constexpr (!kTouchPlatform) return false;  // desktop: the 640x400 stage, always
    if (settings_.touchLayout == Settings::TouchLayout::Tablet || settings_.tvLayout()) return false;
    if (settings_.touchLayout == Settings::TouchLayout::Phone || isPhoneDevice()) return true;
    if constexpr (kIOS) {  // any window under 600 pt on its short side (Split View / Slide Over too)
        int w = 0, h = 0;
        SDL_GetWindowSize(window_, &w, &h);
        return w > 0 && h > 0 && std::min(w, h) < 600;
    }
    return false;
}

SDL_FRect Menu::safeArea() const {
    int w = 0, h = 0;
    d2k::platform::currentRenderOutputSize(r_, &w, &h);
    if (gForcedPhoneDp > 0) {
        const auto& in = gForcedSafeInsets;
        const float d = gForcedPhoneDp;
        return {in[0] * d, in[1] * d, w - (in[0] + in[2]) * d, h - (in[1] + in[3]) * d};
    }
    SDL_Rect a{};
    // (stereo: the whole logical frame - a notch inset does not map onto both eye pictures)
    if (stereoPointer() || !SDL_GetWindowSafeArea(window_, &a) || a.w <= 0 || a.h <= 0) return {0, 0, float(w), float(h)};
    const SDL_FPoint k = windowToFrame(window_);
    return {a.x * k.x, a.y * k.y, a.w * k.x, a.h * k.y};
}

bool Menu::phoneText() const { return phoneUi() && settings_.enhancedMenus(); }

float Menu::phoneGrowth(float k) const {
    return phoneText() && k > 0 ? std::clamp(16 * dp() / 12.5f / (1.16f * k), 1.f, 1.3f) : 1.f;
}

float Menu::rawDp() const { return gForcedPhoneDp > 0 ? gForcedPhoneDp : pixelsPerPoint(r_); }

float Menu::dp() const {
    const float d = rawDp();
    // (the setup pages fill the screen at the plain density already)
    if (!phoneText() || page_ == MenuPage::DataDir || page_ == MenuPage::Welcome || page_ == MenuPage::Setup || page_ == MenuPage::WifiReceive ||
        page_ == MenuPage::WifiSend)
        return d;
    int w = 0, h = 0;
    d2k::platform::currentRenderOutputSize(r_, &w, &h);
    return d * Settings::phoneMenuScale(settings_.uiScale, float(w) / d, float(h) / d);
}

void Menu::backdrop(const render::Texture& t, float dim) {
    int w = 0, h = 0;
    d2k::platform::currentRenderOutputSize(r_, &w, &h);
    st_ = MenuStage::fit(w, h);
    const SDL_FRect stage = st_.r(0, 0, 640, 400);  // the picture
    ts_ = Ui::bodyScaleFor(w, h);
    ui_.textScale = Ui::labelScaleFor(w, h);
    if (phoneText()) {
        // The page takes the whole width of the screen (inside the notch), so the larger text has room. Labels 16 dp,
        // body 13 dp, times the UI scale; a label still has to fit the stage's 20-22 unit buttons.
        // The height stays the whole screen's, as in 0.0.7: a stage fitted between the system bars made every button lower.
        const SDL_FRect safe = safeArea();
        st_.wide = std::clamp(safe.w / (640 * st_.s), 1.0f, 1.75f);
        if (st_.wide > 1) st_.x = std::round(safe.x + (safe.w - 640 * st_.s * st_.wide) / 2);
        const auto step = [](float v) { return std::ceil(v * 4 - 0.01f) / 4; };
        // (never below 0.0.7's sizes, whatever the page or the UI scale: tools/phone_metrics.py)
        phoneLabel_ = std::max(ui_.textScale, std::round(16 * rawDp() / 12.5f * 2) / 2);
        phoneBody_ = std::max(ts_, std::round(13 * rawDp() / 12.5f * 2) / 2);
        ui_.textScale = std::max({phoneLabel_, step(16 * rawDp() / 12.5f), std::min(step(16 * dp() / 12.5f), 1.45f * st_.s)});
        ts_ = std::max(phoneBody_, step(13 * dp() / 12.5f));
    } else if (phoneUi()) {  // labels ~16 sp, body ~14 sp (12.5 px of text per scale step)
        ui_.textScale = std::max(ui_.textScale, std::round(16 * dp() / 12.5f * 2) / 2);
        ts_ = std::max(ts_, std::round(13 * dp() / 12.5f * 2) / 2);
    }
    ui_.minRowH = phoneUi() ? std::round(40 * dp()) : 0;
    ui_.bodyScale = ts_;
    SDL_SetRenderDrawColor(r_, 0, 0, 0, 255);
    SDL_RenderClear(r_);
    if (t) {
        // Fill the letterbox with a blurred-looking, darkened "cover" copy of the picture.
        const float cs = std::max(w / 640.0f, h / 400.0f) * 1.08f;
        const SDL_FRect cover{(w - 640 * cs) / 2, (h - 400 * cs) / 2, 640 * cs, 400 * cs};
        ui_.image(t.get(), cover, 0.28f);
        ui_.image(t.get(), stage);
        // Soft edges where the stage meets the letterbox.
    } else {
        ui_.gradient({0, 0, float(w), float(h)}, Colour{40, 26, 14, 255}, Colour{6, 4, 3, 255});
    }
    if (dim > 0) ui_.fill({0, 0, float(w), float(h)}, Colour{0, 0, 0, static_cast<unsigned char>(255 * dim)});
}

void Menu::title(const std::string& text, float x, float y) {
    SDL_FRect p = st_.r(x, y, 0, 0);
    float s = std::round(ui_.textScale * 1.5f);
    if (phoneText()) {
        // The larger labels: still above the panel, which starts at 60 on the pages with the title at the top. A title
        // that needs more height (never less than 0.0.7's) grows upwards.
        const float fits = std::min(ui_.textScale * 1.5f, (y <= 16 ? 1.6f : 1.45f) * st_.s);
        s = std::max(fits, std::round(phoneLabel_ * 1.5f));
        p.y = std::max(0.f, p.y - (ui_.textHeight(s) - ui_.textHeight(fits)));
    }
    ui_.text(text, p.x, p.y, theme::kTitle, s);
    const float w = ui_.textWidth(text, s);
    ui_.gradient({p.x, p.y + ui_.textHeight(s) + 4 * ts_, w + 40 * ts_, 2 * ts_}, theme::kAccent, Colour{240, 184, 80, 0});
}

const MissionInfo* Menu::selectedMission() const {
    if (userMissions_) return userSel_ >= 0 && userSel_ < int(library_.missions.size()) ? &library_.missions[userSel_] : nullptr;
    if (briefingFromCustom_) {
        return customSel_ >= 0 && customSel_ < int(catalog_.custom.size()) ? &catalog_.custom[customSel_] : nullptr;
    }
    const auto& list = catalog_.campaign[house_];
    const int sel = missionSel_[house_];
    return sel >= 0 && sel < int(list.size()) ? &list[sel] : nullptr;
}

GameStart Menu::startFor(const MissionInfo& m, int house, int index) const {
    GameStart s;
    s.map = m.map;
    s.title = house >= kCustomMissionsHouse ? m.name : originalMissionTitle(m, tr(kHouseNames[house]));
    s.campaignHouse = house;
    s.missionIndex = index;
    s.briefing = m.briefing;
    s.sk.difficulty = settings_.skirmishDifficulty;
    return s;
}

// ---- frame ---------------------------------------------------------------------------------

MenuResult Menu::frame() {
    if (dataDir_.empty() && page_ != MenuPage::DataDir && page_ != MenuPage::WifiReceive) open(MenuPage::DataDir);
    std::optional<Settings> before3d;  // weak devices: did this frame choose 3D? (menu_warn3d.cpp)
    if (settings_.weakDevice() && load3d(settings_) < 2) before3d = settings_;
    applyInstalledArtPack();
    if (hasData() && persistent_ &&
        (page_ == MenuPage::Main || (page_ == MenuPage::Original && original_ && original_->current() == "MAINMENU"))) {
        const auto entry = setupDue(persistent_, settings_.firstRunArtPackAsked, settings_.setupGuideVersion, appVersion());
        if (entry != SetupEntry::None) startSetup(entry);
    }
    // The Wi-Fi receiver never outlives its page (also when a page was set without open(): the original page stacks).
    if (page_ != MenuPage::WifiReceive && wifi_) stopWifiReceive();
    if (page_ != MenuPage::WifiSend && wifiSend_) stopWifiSend();
    ui_.beginFrame();
    // A question a page opens is drawn in the same frame, above the page: the tap that opened it must not press a button
    // of the question too (a quick tap is pressed and released within one frame; the slower the device, the likelier).
    const bool ruOpen = ruRepackOpen_, controlsOpen = controlsPromptOpen_, warnOpen = warn3dOpen_;
    MenuResult res;
    // Switch matching pages when the player changes the menu style or its linked preset.
    if (hasData()) {
        // Options is shared. Changing the menu style there must leave the current tab and scroll position alone.
        const bool modernTwin = page_ == MenuPage::Main || page_ == MenuPage::Skirmish || page_ == MenuPage::Load;
        if (!settings_.enhancedMenus() && modernTwin) {
            open(page_);
        } else if (settings_.enhancedMenus() && page_ == MenuPage::Original) {
            const std::string top = original_->current();
            if (top == "SKIRMISH" || top == "MULTIPLAYERTYPE") open(MenuPage::Skirmish);
            else if (top == "LOAD") open(MenuPage::Load);
            else if (top != "CREDITS" && top != "SCORE") open(MenuPage::Main);
        }
    }
    // Use the TrueType UI font on campaign pages with Enhanced menus.
    Ui::ModernScope modern(ui_, page_ != MenuPage::Original && (page_ != MenuPage::Campaign || settings_.enhancedMenus()));
    if (hudEditor_.active && (page_ == MenuPage::Graphics || page_ == MenuPage::Setup)) {
        backdrop(back_, 0.45f);
        hudEditor_.drawInMenu(ui_, settings_);
        if (!hudEditor_.active) ui_.resetFocus(page_ == MenuPage::Graphics ? int(OptionsTab::Graphics) : 0);
        ui_.endFrame();
        return res;
    }
    hudEditor_.active = false;
    if (!controlsPromptOpen_ && controlsPromptDue()) {
        SDL_Log("First run: controls question");
        controlsPromptOpen_ = true;
    }
    if (!ruRepackOpen_ && ruRepackDue()) {
        SDL_Log("Russian repack: the stock Text.UIB is Russian; offering the Russian (AI) pack");
        ruRepackOpen_ = true;
    }
    const bool modal = !notice_.empty() || ruRepackOpen_ || controlsPromptOpen_ || warn3dOpen_;  // the page below a notice gets no input
    if (modal) ui_.holdInput();
    switch (page_) {
    case MenuPage::Original: res = pageOriginal(); break;
    case MenuPage::Main: res = pageMain(); break;
    case MenuPage::Campaign: res = pageCampaign(); break;
    case MenuPage::Missions: res = pageMissions(false); break;
    case MenuPage::Custom: res = pageMissions(true); break;
    case MenuPage::Briefing: res = pageBriefing(); break;
    case MenuPage::Difficulty: res = pageDifficulty(); break;
    case MenuPage::Skirmish:
    case MenuPage::SplitScreen: res = settings_.splitMission ? pageSplitMission() : pageSkirmish(); break;
    case MenuPage::Options: res = pageOptions(); break;
    case MenuPage::Graphics: res = pageGraphics(); break;
    case MenuPage::Keys: res = pageKeys(); break;
    case MenuPage::ArtPack: res = pageArtPack(); break;
    case MenuPage::Updates: res = pageUpdates(); break;
    case MenuPage::DataDir: res = pageDataDir(); break;
    case MenuPage::WifiReceive: res = pageWifiReceive(); break;
    case MenuPage::WifiSend: res = pageWifiSend(); break;
    case MenuPage::Load: res = pageLoad(); break;
    case MenuPage::Community: res = pageCommunity(); break;
    case MenuPage::Workshop: res = pageWorkshop(); break;
    case MenuPage::Achievements: res = pageAchievements(); break;
    case MenuPage::CommunityCampaign: res = pageCommunityCampaign(); break;
    case MenuPage::Movies: res = pageMovies(); break;
    case MenuPage::Subtitles: {
        const auto& list = Movies::gallery();
        movieSel_ = std::clamp(movieSel_, 0, int(list.size()) - 1);
        res = pageSubtitles(movieTitle(list[std::size_t(movieSel_)]));
        break;
    }
    case MenuPage::Welcome: res = pageWelcome(); break;
    case MenuPage::Setup: res = pageSetup(); break;
    case MenuPage::Multiplayer: res = pageMultiplayer(); break;
    case MenuPage::Lobby: res = pageLobby(); break;
    case MenuPage::MpResult: res = pageMpResult(); break;
    }
    pollNet(res);
    if (modal) ui_.restoreInput();
    if (before3d && load3d(settings_) > load3d(*before3d)) ask3d(*before3d);
    if (ruRepackOpen_) {
        const bool under = !ruOpen || !notice_.empty();  // a notice over the prompt takes the input
        if (under) ui_.holdInput();
        drawRuRepackPrompt();
        if (under) ui_.restoreInput();
    }
    if (controlsPromptOpen_) {
        const bool under = !controlsOpen || !notice_.empty();
        if (under) ui_.holdInput();
        drawControlsPrompt();
        if (under) ui_.restoreInput();
    }
    if (warn3dOpen_) {
        const bool under = !warnOpen || !notice_.empty();
        if (under) ui_.holdInput();
        drawWarn3d();
        if (under) ui_.restoreInput();
    }
    drawNotice();
    ui_.endFrame();
    return res;
}

void Menu::showNotice(const std::string& text) {
    SDL_Log("Notice: %s", text.c_str());
    notice_ = text;
    noticeSince_ = SDL_GetTicks();
}

void Menu::drawNotice() {
    if (notice_.empty()) return;
    Ui::ModernScope modern(ui_, true);  // the TrueType font: any text, any language
    int w = 0, h = 0;
    d2k::platform::currentRenderOutputSize(r_, &w, &h);
    const float s = std::max(1.0f, ui_.textScale);
    const float bw = std::min(float(w) - 32, 560 * s), pad = 14 * s;
    const float ts = std::max(ui_.bodyScale, ui_.textScale);
    const float textW = bw - 2 * pad;
    const float textH = ui_.wrapped(notice_, {0, 0, textW, 10000}, theme::kText, ts, 0, false);
    const float btnH = 24 * s, bh = pad + textH + pad + btnH + pad;
    const SDL_FRect box{std::round((w - bw) / 2), std::round((h - bh) / 2), bw, bh};
    ui_.fill({0, 0, float(w), float(h)}, Colour{0, 0, 0, 120});
    ui_.panel(box);
    ui_.outline(box, theme::kBad, 1);
    ui_.wrapped(notice_, {box.x + pad, box.y + pad, textW, textH + 4}, theme::kText, ts);
    const SDL_FRect ok{box.x + (bw - 120 * s) / 2, box.y + bh - pad - btnH, 120 * s, btnH};
    // (a short grace period: the click that caused the message does not close it)
    const bool armed = SDL_GetTicks() - noticeSince_ > 300;
    if ((ui_.button(ok, tr("OK"), ButtonStyle::Primary) || (armed && (ui_.takeActivate() || ui_.takeBack()))) && armed)
        notice_.clear();
}

MenuResult Menu::pageMain() {
    backdrop(title_);
    MenuResult res;
    if (phoneUi()) {  // a 2 x 4 grid of large buttons under the title picture's logo
        int w = 0, h = 0;
        d2k::platform::currentRenderOutputSize(r_, &w, &h);
        // Five rows of 52 dp (0.0.7's; its fifth row was cut off): below the logo while they fit there, on a low screen a
        // little over it. The UI scale enlarges them only as far as there is room below the logo.
        const float d = dp(), gap = std::round(4 * rawDp());
        const float bh = std::round(std::max(std::min(52 * rawDp(), (h * 0.80f - 6 * gap) / 5), std::min(52 * d, (h * 0.70f - 6 * gap) / 5)));
        const float bw = std::round(std::min(w * 0.3f, 300 * d));
        const float gw = 2 * bw + gap, gh = 5 * bh + 4 * gap;
        const float x0 = std::round((w - gw) / 2), y0 = std::round(std::min(std::max(h * 0.30f, h - gh - 24 * d), h - gh - 1.5f * gap));
        ui_.fill({x0 - gap, y0 - gap, gw + 2 * gap, gh + 2 * gap}, Colour{0, 0, 0, 140});
        int i = 0;
        auto cell = [&] {
            const SDL_FRect r{x0 + (i % 2) * (bw + gap), y0 + (i / 2) * (bh + gap), bw, bh};
            ++i;
            return r;
        };
        if (ui_.button(cell(), tr("Campaign"), ButtonStyle::Primary)) {
            open(MenuPage::Campaign);
            if (movies_) movies_->play("mve_intro2");
        }
        if (ui_.button(cell(), tr("Skirmish"))) open(MenuPage::Skirmish);
        if (ui_.button(cell(), tr("Multiplayer"))) open(MenuPage::Multiplayer);
        if (ui_.button(cell(), tr("Select mission"))) open(MenuPage::Missions);
        if (ui_.button(cell(), tr("Community"), ButtonStyle::Normal, hasData())) {
            communityTab_ = 0;
            open(MenuPage::Community);
        }
        if (ui_.button(cell(), tr("Load game"))) open(MenuPage::Load);
        if (ui_.button(cell(), tr("Options"))) open(MenuPage::Options);
        if (ui_.button(cell(), tr("Movies"))) open(MenuPage::Movies);
        if (ui_.button(cell(), tr("Quit"))) res.kind = MenuResult::Quit;
        if (ui_.button(cell(), tr("Achievements"))) openAchievements(false);
        if (ui_.takeBack() && !kTVOS) res.kind = MenuResult::Quit;  // (Apple TV: Menu never quits; the TV button goes Home)
        // The version (ROADMAP 0.0.4), small in the bottom-right corner as on the desktop layout.
        const float vs = std::max(1.0f, std::round(10 * d / 8)), m = std::round(8 * d);
        const std::string ver = std::string("OpenD2K v") + appVersion();
        const SDL_FRect sa = safeArea();
        const float vx = sa.x + sa.w - m, vy = sa.y + sa.h - m - ui_.textHeight(vs);
        ui_.text(ver, vx + 1, vy + 1, Colour{0, 0, 0, 150}, vs, Align::Right);
        ui_.text(ver, vx, vy, Colour{235, 215, 180, 230}, vs, Align::Right);
        return res;
    }
    // Buttons inside the empty frame of the title picture (inner area ~232..406 x 167..317).
    const bool showEditor = hasData() && !kDevicePlatform;
    const float x = 240, w = 158, h = showEditor ? 13.25f : 14.5f, gap = showEditor ? 1.5f : 1.75f;
    float y = 169;
    const SDL_FRect frame = st_.r(232, 167, 175, 151);
    ui_.fill(frame, Colour{0, 0, 0, 120});
    // The rows are fixed by the picture's frame, so the label is sized to the row (about 80 % of its height, in quarter steps,
    // rasterised at that size: crisp at 4K) instead of the page-wide label size. Issue #33.
    struct ScaleBack { Ui& u; float v; ~ScaleBack() { u.textScale = v; } } scaleBack{ui_, ui_.textScale};
    ui_.textScale = std::max(ui_.textScale, std::floor(0.8f * h * st_.s / 12.5f * 4.0f) / 4.0f);
    if (ui_.button(st_.r(x, y, w, h), tr("Campaign"), ButtonStyle::Primary)) {
        // The original's Campaign -> DIFFICULTY -> MVE_INTRO2 (Intro2.uil) -> HOUSESELECTION.
        open(hasData() ? MenuPage::Difficulty : MenuPage::Campaign);
    }
    y += h + gap;
    if (ui_.button(st_.r(x, y, w, h), tr("Select mission"))) open(MenuPage::Missions);
    y += h + gap;
    if (ui_.button(st_.r(x, y, w, h), tr("Skirmish"))) open(MenuPage::Skirmish);
    y += h + gap;
    if (ui_.button(st_.r(x, y, w, h), tr("Multiplayer"))) open(MenuPage::Multiplayer);
    y += h + gap;
    if (ui_.button(st_.r(x, y, w, h), tr("Community"), ButtonStyle::Normal, hasData())) {
        communityTab_ = 0;
        open(MenuPage::Community);
    }
    y += h + gap;
    if (showEditor) {
        if (ui_.button(st_.r(x, y, w, h), tr("Map editor"))) res.kind = MenuResult::Editor;
        y += h + gap;
    }
    if (ui_.button(st_.r(x, y, w, h), tr("Load game"))) open(MenuPage::Load);
    y += h + gap;
    if (ui_.button(st_.r(x, y, w, h), tr("Options"))) open(MenuPage::Options);
    y += h + gap;
    if (ui_.button(st_.r(x, y, w, h), tr("Movies"))) open(MenuPage::Movies);
    y += h + gap;
    if (ui_.button(st_.r(x, y, w, h), tr("Quit"))) res.kind = MenuResult::Quit;
    if (ui_.takeBack() && !kTVOS) res.kind = MenuResult::Quit;  // (Apple TV: Menu never quits; the TV button goes Home)
    if (ui_.button(st_.r(14, 363, 144, 24), tr("Achievements"))) openAchievements(false);
    const SDL_FRect foot = st_.r(632, 388, 0, 0);
    // The version (ROADMAP 0.0.4: the owner could not find it; also on Options -> Updates): under the label, a
    // little larger and with a soft shadow so it reads over the bright sand.
    const std::string ver = std::string("OpenD2K v") + appVersion();
    const float vs = ts_ * 2.1f, vh = ui_.textHeight(vs), sh = std::max(1.0f, std::round(st_.s * 0.5f));
    ui_.text(ver, foot.x + sh, foot.y - vh + sh, Colour{0, 0, 0, 150}, vs, Align::Right);
    ui_.text(ver, foot.x, foot.y - vh, Colour{235, 215, 180, 230}, vs, Align::Right);
    ui_.text(tr("native rebuild"), foot.x, foot.y - vh - ui_.textHeight(ts_), Colour{200, 180, 150, 160}, ts_, Align::Right);
    return res;
}

bool Menu::takeFolderResult(MenuResult& res) {
    std::lock_guard lock(folderMutex_);
    if (!folderPicked_) return false;
    folderPicked_ = false;
    const std::string d = normalizeDataDir(pickedFolder_);
    if (d.empty()) {
        dataDirError = "No Dune 2000 data found there.";
        SDL_Log("%s (%s)", dataDirError.c_str(), pickedFolder_.c_str());
        return false;
    }
    dataDirError.clear();
    res.kind = MenuResult::DataDirChosen;
    res.dataDir = d;
    return true;
}

MenuResult Menu::pageOriginal() {
    MenuResult res;
    const OriginalMenuAction a = original_->frame();
    switch (a.kind) {
    case OriginalMenuAction::None: break;
    case OriginalMenuAction::Quit: res.kind = MenuResult::Quit; break;
    case OriginalMenuAction::Campaign: open(MenuPage::Campaign); break;
    case OriginalMenuAction::CampaignMission:
        page_ = MenuPage::Campaign;
        campaign_->openMission(a.mission);
        break;
    case OriginalMenuAction::Start:
        res.kind = MenuResult::Start;
        res.start = a.start;
        break;
    case OriginalMenuAction::Load:
        res.kind = MenuResult::Load;
        res.slot = a.slot;
        break;
    case OriginalMenuAction::DataDir: open(MenuPage::DataDir); break;
    case OriginalMenuAction::Multiplayer:  // MULTIPLAYERTYPE Network / Internet: our Multiplayer pages (Back returns there)
        mpTab_ = a.slot == 1 ? 3 : 0;
        mpFromOriginal_ = true;
        open(MenuPage::Multiplayer);
        break;
    case OriginalMenuAction::Options:
        optionsTab_ = static_cast<int>(OptionsTab::General);
        optionsScroll_ = optionsListH_ = 0;
        open(MenuPage::Options);
        break;
    case OriginalMenuAction::Workshop: openWorkshop(false); break;
    case OriginalMenuAction::Editor: res.kind = MenuResult::Editor; break;  // Community -> Map editor
    case OriginalMenuAction::ArtPack: openArtPackFrom(""); break;       // A mod can link directly to the pack page.
    case OriginalMenuAction::CustomMission:
        if (a.slot >= 0 && a.slot < int(catalog_.custom.size())) {
            customSel_ = a.slot;
            res.kind = MenuResult::Start;
            res.start = startFor(catalog_.custom[std::size_t(a.slot)], kCustomMissionsHouse, a.slot);
            res.start.playAsSide = a.playAsSide;
            res.start.yourHouse = a.yourHouse;
        }
        break;
    case OriginalMenuAction::CommunityMission:
        if (a.slot >= 0 && a.slot < int(catalog_.custom.size()) && a.campaign >= 0 &&
            a.campaign < int(catalog_.community.size())) {
            customSel_ = a.slot;
            communitySel_ = a.campaign;
            res.kind = MenuResult::Start;
            res.start = startFor(catalog_.custom[std::size_t(a.slot)], kCommunityHouse, a.slot);
            res.start.communityCampaign = catalog_.community[std::size_t(a.campaign)].id;
            res.start.playAsSide = a.playAsSide;
            res.start.yourHouse = a.yourHouse;
        }
        break;
    }
    takeFolderResult(res);
    return res;
}

// Save game slots (platform/saves.hpp): pick one and load it.
MenuResult Menu::pageLoad() {
    MenuResult res;
    backdrop(back_, 0.45f);
    title(tr("Load game"), 24, 16);
    std::vector<ListRow> rows;
    // Detail column: what the slot holds ("Campaign map" / "Battle") and when it was saved.
    for (const SaveSlot& sl : slots_) {
        std::string detail = slotDetail(sl);
        if (sl.valid) detail = slotKindLabel(sl, true) + std::string("  ") + detail;
        rows.push_back({slotTitle(sl, true), detail, sl.valid});
    }
    const SDL_FRect listR = st_.r(20, 60, 360, 296);
    const SDL_FRect info = st_.r(392, 60, 228, 296);
    const int previous = slotSel_;
    const int activated = ui_.list(listR, rows, slotSel_, slotScroll_);
    if (slotSel_ != previous) loadError.clear();
    const SaveSlot* sel = slotSel_ >= 0 && slotSel_ < int(slots_.size()) ? &slots_[slotSel_] : nullptr;
    const auto mods = sel && sel->valid ? saveModNotice(sel->meta) : SaveModNotice{};
    ui_.panel(info);
    float x = info.x + 12 * st_.s, y = info.y + 12 * st_.s;
    if (sel && sel->valid) {
        const game::SaveMeta& m = sel->meta;
        ui_.text(ui_.ellipsize(m.name.empty() ? m.map : m.name, info.w - 24 * st_.s, ts_ + 1), x, y, theme::kTitle, ts_ + 1);
        y += ui_.textHeight(ts_ + 1) + 10 * ts_;
        auto line = [&](const std::string& t) {
            ui_.text(ui_.ellipsize(t, info.w - 24 * st_.s, ts_), x, y, theme::kText, ts_);
            y += ui_.textHeight(ts_) + 5 * ts_;
        };
        if (m.kind == game::SaveKind::CampaignMap) {
            static const char* const kHouse[4] = {"Atreides", "Harkonnen", "Ordos", "Emperor"};
            static const char* const kSkill[3] = {"Easy", "Normal", "Hard"};
            line(tr("Campaign map"));
            line(trf("Territory map before mission %d", m.missionNumber));
            line(trs("House: %s", tr(kHouse[std::clamp(m.campaignHouse, 0, 3)])));
            line(trs("Difficulty: %s", tr(kSkill[std::clamp(m.difficulty, 0, 2)])));
        } else {
            line(m.skirmish ? trf("Skirmish - %d computer players", int(m.aiPlayers)) : std::string(tr("Campaign mission")));
            line(trs("Map: %s", m.map));
            const std::uint32_t secs = m.gameTicks / kTicksPerGameSecond;
            line(trf("Game time: %u:%02u:%02u", secs / 3600, secs / 60 % 60, secs % 60));
        }
        line(trs("Saved: %s", slotDetail(*sel)));
        if (!mods.text.empty() && loadError.empty()) {
            y += 6 * st_.s;
            ui_.wrapped(mods.text, {x, y, info.w - 24 * st_.s, info.y + info.h - y - 10 * st_.s},
                        mods.blocked ? theme::kBad : theme::kDim, ts_);
        }
    } else if (sel && sel->used) {
        ui_.text(tr("This save cannot be loaded:"), x, y, theme::kBad, ts_);
        y += ui_.textHeight(ts_) + 6 * ts_;
        ui_.wrapped(slotDetail(*sel), SDL_FRect{x, y, info.w - 24 * st_.s, info.y + info.h - y - 10 * st_.s}, theme::kDim, ts_);
    } else {
        ui_.text(savesDir().empty() ? tr("No folder for save games.") : tr("Empty slot."), x, y, theme::kDim, ts_);
        y += ui_.textHeight(ts_) + 6 * ts_;
        ui_.wrapped(tr("Save a running game from its Esc menu, or the campaign from the territory map."), SDL_FRect{x, y, info.w - 24 * st_.s, 60 * st_.s},
                    theme::kDim, ts_);
    }
    if (!loadError.empty())
        ui_.wrapped(saveErrorText(loadError), SDL_FRect{x, info.y + info.h - 60 * st_.s, info.w - 24 * st_.s, 50 * st_.s}, theme::kBad, ts_);
    const bool canLoad = sel && sel->valid && !mods.blocked;
    if (ui_.button(st_.r(20, 366, 96, 22), tr("Back")) || ui_.takeBack()) {
        if (loadFromGlobe_) {
            // Opened from the territory map (Globe.uil Load = JumpToMenu LOAD): Cancel = BackMenu.
            loadFromGlobe_ = false;
            loadError.clear();
            page_ = MenuPage::Campaign;
        } else {
            open(MenuPage::Main);
        }
    }
    if (ui_.button(st_.r(476, 366, 144, 22), tr("Load"), ButtonStyle::Primary, canLoad) || (activated >= 0 && canLoad)) {
        res.kind = MenuResult::Load;
        res.slot = slotSel_;
    }
    return res;
}

// Rewatch the cutscenes (not in the original, which only has "Replay intro" on its main menu).
MenuResult Menu::pageMovies() {
    MenuResult res;
    backdrop(back_, 0.45f);
    title(tr("Movies"), 24, 16);
    const auto& all = Movies::gallery();
    std::vector<ListRow> rows;
    std::vector<bool> have;
    for (const auto& e : all) {
        const bool ok = movies_ && movies_->available(e.name, e.house);
        have.push_back(ok);
        rows.push_back({movieTitle(e), ok ? std::string() : std::string(tr("not found")), ok});
    }
    const SDL_FRect listR = st_.r(20, 60, 360, 296);
    const SDL_FRect info = st_.r(392, 60, 228, 296);
    const int activated = ui_.list(listR, rows, movieSel_, movieScroll_);
    movieSel_ = std::clamp(movieSel_, 0, int(all.size()) - 1);
    ui_.panel(info);
    const float x = info.x + 12 * st_.s;
    float y = info.y + 12 * st_.s;
    const float tw = info.w - 24 * st_.s;
    std::size_t found = 0;
    for (bool b : have) found += b;
    ui_.text(trf("%d of %d movies found", int(found), int(all.size())), x, y, theme::kTitle, ts_);
    y += ui_.textHeight(ts_) + 10 * ts_;
    std::string help = tr("The VQA files are looked up in:");
    if (movies_)
        for (const std::string& f : movies_->searchFolders()) help += "\n" + f;
    help += std::string("\n\n") + tr("The data-folder page can add a Gruntmods cutscene installer (.exe).");
    ui_.wrapped(help, SDL_FRect{x, y, tw, info.y + info.h - y - 10 * st_.s}, theme::kDim, ts_);
    const bool canPlay = movieSel_ >= 0 && movieSel_ < int(have.size()) && have[std::size_t(movieSel_)];
    if (ui_.button(st_.r(20, 366, 96, 22), tr("Back")) || ui_.takeBack())
        open(moviesFromOptions_ ? MenuPage::Options : MenuPage::Main);
    if (ui_.button(st_.r(128, 366, 174, 22), tr("Subtitles"))) open(MenuPage::Subtitles);
    if (ui_.button(st_.r(476, 366, 144, 22), tr("Play"), ButtonStyle::Primary, canPlay) || (activated >= 0 && canPlay)) {
        const auto& e = all[std::size_t(movieSel_)];
        movies_->play(e.name, e.house, true);
    }
    return res;
}

MenuResult Menu::pageCampaign() {
    MenuResult res;
    campaign_->labelScale = phoneText() ? 16 * dp() / 12.5f : 0;
    const CampaignAction a = campaign_->frame();
    switch (a.kind) {
    case CampaignAction::None: break;
    case CampaignAction::MainMenu: open(MenuPage::Main); break;
    case CampaignAction::Credits: openOriginal({"MAINMENU", "CREDITS"}); break;
    case CampaignAction::LoadPage:
        open(MenuPage::Load);
        loadFromGlobe_ = true;
        break;
    case CampaignAction::LoadSlot:
        res.kind = MenuResult::Load;
        res.slot = a.slot;
        break;
    case CampaignAction::CustomMissions:
        communityTab_ = 1;
        open(MenuPage::Community);
        break;
    case CampaignAction::EmperorCampaign: openEmperorCampaign(); break;
    case CampaignAction::Start:
        res.kind = MenuResult::Start;
        res.start = a.start;
        break;
    case CampaignAction::Error: showNotice(a.message); break;
    }
    return res;
}

int Menu::emperorCampaignIndex() const {
    for (int i = 0; i < int(catalog_.community.size()); ++i)
        if (catalog_.community[std::size_t(i)].builtin == kEmperorCampaignFolder) return i;
    return -1;
}

bool Menu::isEmperorMission(const GameStart& start) const {
    if (campaign_->emperorMission(start.map) <= 0) return false;
    if (start.missionIndex >= 0 && start.missionIndex < int(catalog_.custom.size()))
        return catalog_.custom[std::size_t(start.missionIndex)].builtin == kEmperorCampaignFolder;
    const int idx = emperorCampaignIndex();
    return idx >= 0 && start.communityCampaign == catalog_.community[std::size_t(idx)].id;
}

void Menu::openEmperorCampaign() {
    // The original flow (not original: the Emperor is ours): the territory map of the Emperor's campaign
    // (CampaignScreens::openEmperor); the mission list when its table or missions are missing.
    if (hasData() && campaign_->openEmperor()) {
        page_ = MenuPage::Campaign;
        return;
    }
    openEmperorList();
}

void Menu::openEmperorList() {
    const int idx = emperorCampaignIndex();
    if (idx < 0) {
        SDL_Log("Emperor campaign: no missions (the campaigns/%s folder is not shipped with this build, or the game data "
                "lacks the original maps they run on)", kEmperorCampaignFolder);
        communityTab_ = 0;
        open(MenuPage::Community);
        return;
    }
    communitySel_ = idx;
    communityRowSel_ = -1;  // the next mission
    communityScroll_ = 0;
    open(MenuPage::CommunityCampaign);
}

void Menu::missionTabs() {
    // House tabs (the campaign flow itself is the Campaign button's territory map); the Emperor tab
    // is OpenD2K's own campaign (only when campaigns/emperor is shipped).
    const bool emperor = emperorCampaignIndex() >= 0;
    const bool users = !library_.missions.empty();
    const int n = 3 + int(emperor) + int(users);
    const float x0 = users ? 208 : emperor ? 236 : 300;
    const float step = users ? std::floor((628 - x0) / n) : emperor ? 98 : 108;
    const float w = step - (users ? 4 : emperor ? 6 : 8);
    for (int t = 0; t < n; ++t) {
        const bool isUser = users && t == n - 1;
        const bool isE = !isUser && t == 3;
        const bool on = isUser ? userMissions_ : isE ? emperorTab_ : (!userMissions_ && !emperorTab_ && t == house_);
        const auto text = tr(isUser ? "User missions" : isE ? "Emperor" : kHouseNames[t]);
        const float fit = std::min(1.f, (w - 6) * st_.s / std::max(1.f, ui_.textWidth(text, ui_.textScale)));
        if (ui_.button(st_.r(x0 + t * step, 18, w, 20), text, on ? ButtonStyle::Primary : ButtonStyle::Normal, true, fit)) {
            userMissions_ = isUser;
            emperorTab_ = isE;
            if (isUser) {
                listScroll_ = Ui::kShowSelected;
                continue;
            }
            if (isE) {
                communitySel_ = emperorCampaignIndex();
                communityRowSel_ = -1;
            } else {
                house_ = t;
            }
            listScroll_ = 0;
        }
    }
}

// Select mission, Emperor tab: the rows of OpenD2K's campaign in the style of the house tabs. Starting
// goes through the same briefing and GameStart as the campaign page (community path, our side 3).
MenuResult Menu::pageMissionsEmperor() {
    MenuResult res;
    backdrop(back_, 0.5f);
    title(tr("Select mission"), 24, 16);
    missionTabs();
    const int idx = emperorCampaignIndex();
    if (!emperorTab_ || idx < 0) return res;  // (a tab click switched away)
    communitySel_ = idx;
    const formats::CommunityCampaign& c = catalog_.community[std::size_t(idx)];
    const std::vector<CommunityRow> crow = communityRows(catalog_, c, progress_, true);
    if (communityRowSel_ < 0 || communityRowSel_ >= int(crow.size())) communityRowSel_ = communitySuggestedRow(crow, c, progress_);
    std::vector<ListRow> rows;
    for (const auto& r : crow) {
        const std::string& stem = catalog_.custom[std::size_t(r.mission)].stem;
        rows.push_back({missionLabel(r.text), r.status.empty() ? stem : r.status, !r.locked});
    }
    const SDL_FRect listR = st_.r(20, 60, 220, 296);
    const SDL_FRect info = st_.r(252, 60, 368, 296);
    const bool activated = ui_.list(listR, rows, communityRowSel_, listScroll_) >= 0;
    const CommunityRow* r =
        communityRowSel_ >= 0 && communityRowSel_ < int(crow.size()) ? &crow[std::size_t(communityRowSel_)] : nullptr;
    ui_.panel(info);
    if (r) {
        const MissionInfo& m = catalog_.custom[std::size_t(r->mission)];
        const float x = info.x + 14 * st_.s;
        float y = info.y + 12 * st_.s;
        const std::string name = uiUtf8(m.name);
        const SDL_FRect nameR{x, y, info.w - 28 * st_.s, 40 * st_.s};
        ui_.wrapped(name, nameR, theme::kTitle, ui_.fitScale(name, nameR, {ts_ + 1, ts_}));
        y = info.y + 58 * st_.s;
        const std::string sub = m.author.empty() ? missionMapLabel(m) : trs2("%s  -  by %s", missionMapLabel(m), m.author);
        ui_.text(ui_.ellipsize(sub, info.w - 28 * st_.s, ts_), x, y, theme::kDim, ts_);
        y = phoneText() ? std::max(info.y + 74 * st_.s, y + ui_.textHeight(ts_) + 6 * st_.s) : info.y + 74 * st_.s;
        const SDL_FRect textR{x, y, info.w - 28 * st_.s, info.y + info.h - y - 10 * st_.s};
        const std::string txt = communityBriefingText(m, true);
        ui_.wrapped(txt, textR, theme::kText, ui_.fitScale(txt, textR, {ui_.textScale, ts_}));
    }
    if (ui_.button(st_.r(20, 366, 96, 22), tr("Back")) || ui_.takeBack()) {
        open(MenuPage::Main);
        return res;
    }
    const bool canGo = r && !r->locked;
    difficultyRow(st_.r(150, 366, 300, 22));
    if (ui_.button(st_.r(476, 366, 144, 22), tr("Briefing"), ButtonStyle::Primary, canGo) || (activated && canGo)) {
        customSel_ = r->mission;
        briefingFromCustom_ = true;
        briefingFromCommunity_ = true;
        open(MenuPage::Briefing);
    }
    return res;
}

MenuResult Menu::pageMissions(bool custom) {
    MenuResult res;
    if (!custom && emperorTab_ && emperorCampaignIndex() >= 0) return pageMissionsEmperor();
    emperorTab_ = false;
    if (custom || library_.missions.empty()) userMissions_ = false;
    backdrop(custom || userMissions_ ? back_ : acct_[house_], custom ? 0.35f : 0.55f);
    const bool authored = custom || userMissions_;
    const auto& list = userMissions_ ? library_.missions : custom ? catalog_.custom : catalog_.campaign[house_];
    int& sel = userMissions_ ? userSel_ : custom ? customSel_ : missionSel_[house_];
    title(tr(custom ? "Custom missions" : "Select mission"), 24, 16);
    if (!custom) missionTabs();
    if (custom)
        ui_.text(tr("Gruntmods/community missions (extended event system: docs/extended-events.md)"),
                 st_.r(24, 44, 0, 0).x, st_.r(24, 44, 0, 0).y, theme::kDim, phoneText() ? std::min(ts_, std::max(.95f * st_.s, phoneBody_)) : ts_);

    std::vector<ListRow> rows;
    rows.reserve(list.size());
    for (const auto& m : list) {
        std::string stem = m.map.substr(0, m.map.find_last_of('.'));
        rows.push_back({authored ? m.name : originalMissionLabel(m), authored ? (m.author.empty() ? stem : m.author) : stem});
    }
    const SDL_FRect listR = st_.r(20, 60, authored ? 300 : 220, 296);
    const SDL_FRect info = st_.r(authored ? 332 : 252, 60, authored ? 288 : 368, 296);
    if (ui_.list(listR, rows, sel, listScroll_) >= 0 && sel < int(list.size())) {
        briefingFromCustom_ = authored;
        briefingFromCommunity_ = false;
        open(MenuPage::Briefing);
        return res;
    }
    ui_.panel(info);
    if (sel >= 0 && sel < int(list.size())) {
        const MissionInfo& m = list[sel];
        float x = info.x + 14 * st_.s, y = info.y + 12 * st_.s;
        const int lh = m.house >= 0 && m.house < 3 ? m.house : -1;
        if (lh >= 0 && logo_[lh]) {
            const float lw = 52 * st_.s, lhh = 55 * st_.s;
            ui_.image(logo_[lh].get(), {info.x + info.w - lw - 12 * st_.s, y, lw, lhh});
        }
        const std::string name = authored ? m.name : originalMissionLabel(m);
        float ns = 2 * ts_;
        if (phoneText()) ns = std::max(ts_, std::min({ns, std::max(1.6f * st_.s, 2 * phoneBody_), ns * (info.w - 90 * st_.s) / std::max(1.f, ui_.textWidth(name, ns))}));
        ui_.text(ui_.ellipsize(name, info.w - 90 * st_.s, ns), x, y, theme::kTitle, ns);
        y += ui_.textHeight(ns) + 6 * ts_;
        const std::string sub = m.author.empty() ? m.map : trs2("%s  -  by %s", m.map, m.author);
        ui_.text(ui_.ellipsize(sub, info.w - 28 * st_.s, ts_), x, y, theme::kDim, ts_);
        y = phoneText() ? std::max(info.y + 74 * st_.s, y + ui_.textHeight(ts_) + 6 * st_.s) : info.y + 74 * st_.s;
        const SDL_FRect textR{x, y, info.w - 28 * st_.s, info.y + info.h - y - 10 * st_.s};
        const std::string txt = m.briefing.empty() ? std::string(tr("(No briefing text.)")) : m.briefing;
        ui_.wrapped(txt, textR, theme::kText, ui_.fitScale(txt, textR, {ui_.textScale, ts_}));
    } else {
        ui_.text(tr("No missions found."), info.x + 14 * st_.s, info.y + 14 * st_.s, theme::kDim, ts_);
    }
    if (ui_.button(st_.r(20, 366, 96, 22), tr("Back")) || ui_.takeBack()) open(custom ? MenuPage::Campaign : MenuPage::Main);
    difficultyRow(st_.r(150, 366, 300, 22));
    if (ui_.button(st_.r(476, 366, 144, 22), tr("Briefing"), ButtonStyle::Primary, sel >= 0 && sel < int(list.size()))) {
        briefingFromCustom_ = authored;
        briefingFromCommunity_ = false;
        open(MenuPage::Briefing);
    }
    return res;
}

void Menu::difficultyRow(const SDL_FRect& r) {
    int d = std::clamp(settings_.skirmishDifficulty, 0, 2);
    if (ui_.choice(r, tr("Difficulty"), d, {tr("Easy"), tr("Normal"), tr("Hard")})) {
        settings_.skirmishDifficulty = d;
        wantSave = true;
    }
}

// Enhanced front end: the original's DIFFICULTY page (skill.uil) in the modern style, between the
// main menu's Campaign button and the house selection. Easy / Normal / Hard = gDifficultyLevel 0 / 1 / 2.
MenuResult Menu::pageDifficulty() {
    MenuResult res;
    backdrop(back_, 0.5f);
    title(tr("Difficulty"), 24, 16);
    static const char* const kName[3] = {"Easy", "Normal", "Hard"};
    static const char* const kDesc[3] = {
        "Your units and buildings cost 25% less and are built 25% faster. Enemy reinforcements arrive halved.",
        "The original balance.",
        "Your units and buildings cost 25% more and are built 25% slower."};
    int& d = settings_.skirmishDifficulty;
    d = std::clamp(d, 0, 2);
    for (int i = 0; i < 3; ++i) {
        const float y = 70 + i * 84;
        if (ui_.button(st_.r(170, y, 300, 30), tr(kName[i]), d == i ? ButtonStyle::Primary : ButtonStyle::Normal)) {
            d = i;
            wantSave = true;
        }
        const SDL_FRect t = st_.r(150, y + 36, 340, 36);
        const std::string txt = tr(kDesc[i]);
        ui_.wrapped(txt, t, theme::kDim, ui_.fitScale(txt, t, {ts_, ts_ * 0.8f}));
    }
    const bool back = ui_.button(st_.r(20, 366, 96, 22), tr("Back"));
    const bool go = ui_.button(st_.r(476, 366, 144, 22), tr("Continue"), ButtonStyle::Primary);
    if (back || ui_.takeBack()) open(MenuPage::Main);
    if (go) {
        wantSave = true;
        open(MenuPage::Campaign);
        if (movies_) movies_->play("mve_intro2");
    }
    return res;
}

MenuResult Menu::pageBriefing() {
    MenuResult res;
    const MissionInfo* m = selectedMission();
    const int house = briefingFromCustom_ ? (m && m->house >= 0 && m->house < 3 ? m->house : 0) : house_;
    backdrop(briefingFromCustom_ ? back_ : acct_[house], 0.6f);
    const MenuPage backTo = userMissions_ || (briefingFromCommunity_ && emperorTab_) ? MenuPage::Missions
                            : briefingFromCommunity_                                 ? MenuPage::CommunityCampaign
                            : briefingFromCustom_                                    ? MenuPage::Community
                                                                                     : MenuPage::Missions;
    if (!m) { open(backTo); return res; }
    const SDL_FRect box = st_.r(40, 16, 560, 302);  // (the Difficulty / Play as row below it)
    ui_.panel(box, Colour{14, 10, 7, 225});
    const float pad = 16 * st_.s;
    if (m->house >= 0 && m->house < 3 && logo_[m->house])
        ui_.image(logo_[m->house].get(), {box.x + pad, box.y + pad, 52 * st_.s, 55 * st_.s});
    const float tx = box.x + pad + 64 * st_.s;
    ui_.text(tr("MISSION BRIEFING"), tx, box.y + pad, theme::kAccent, ts_);
    const float hs = ui_.textScale + 1;
    ui_.text(ui_.ellipsize(briefingFromCustom_ ? m->name : originalMissionTitle(*m, tr(kHouseNames[house])),
                           box.x + box.w - tx - pad, hs),
             tx, box.y + pad + ui_.textHeight(ts_) + 4 * ts_, theme::kTitle, hs);
    const std::string mapLabel = missionMapLabel(*m);  // (our own missions: the original map they run on)
    const std::string sub = m->author.empty() ? mapLabel : trs2("%s  -  by %s", mapLabel, m->author);
    ui_.text(ui_.ellipsize(sub, box.x + box.w - tx - pad, ts_), tx, box.y + pad + ui_.textHeight(ts_) + ui_.textHeight(hs) + 10 * ts_, theme::kDim, ts_);
    float top = box.y + pad + 70 * st_.s;
    if (phoneText()) top = std::max(top, box.y + pad + 2 * ui_.textHeight(ts_) + ui_.textHeight(hs) + 10 * ts_ + 12 * st_.s);
    ui_.fill({box.x + pad, top - 8 * st_.s, box.w - 2 * pad, 1}, Colour{theme::kEdge.r, theme::kEdge.g, theme::kEdge.b, 180});
    SDL_FRect textR{box.x + pad, top, box.w - 2 * pad, box.y + box.h - top - pad};
    if (phoneText()) textR.h -= std::round(ui_.textHeight(ts_) * 0.6f);  // (clear of the "scroll for more" line)
    // Scroll with the wheel / Up / Down (the text is usually short enough to fit).
    const std::string txt = briefingFromCustom_ ? communityBriefingText(*m, true)
                            : m->briefing.empty() ? std::string(tr("(No briefing text.)")) : m->briefing;
    const float total = ui_.wrapped(txt, textR, theme::kText, ui_.fitScale(txt, textR, {ui_.textScale, ts_}), briefScroll_);
    const float maxScroll = std::max(0.f, total - textR.h);
    briefScroll_ = std::clamp(briefScroll_, 0.f, maxScroll);
    if (maxScroll > 0) ui_.text(tr("(scroll for more)"), box.x + box.w - pad, box.y + box.h - pad / 2 - ui_.textHeight(ts_) / 2,
                                theme::kDim, ts_, Align::Right);
    const bool back = ui_.button(st_.r(40, 362, 110, 24), tr("Back"));
    // Play as any side (not original): only when the mission has more than one side to offer.
    refreshPlayAs(*m);
    const bool playAsRow = playAs_.size() > 1;
    difficultyRow(st_.r(40, 326, 270, 24));
    if (playAsRow) {
        std::vector<std::string> opts;
        for (std::size_t i = 0; i < playAs_.size(); ++i) opts.push_back(playAsLabel(playAs_, i));
        playAsSel_ = std::clamp(playAsSel_, 0, int(opts.size()) - 1);
        ui_.choice(st_.r(330, 326, 270, 24), tr("Play as"), playAsSel_, opts);
    }
    // "Your house" (not original; docs/play-as.md): the house of the side played, or another great house.
    const std::vector<int> houses =
        playAs_.empty() ? std::vector<int>{} : yourHouseChoices(playAs_[std::size_t(std::clamp(playAsSel_, 0, int(playAs_.size()) - 1))].house);
    if (!houses.empty()) {
        std::vector<std::string> opts;
        for (std::size_t i = 0; i < houses.size(); ++i)
            opts.push_back(i == 0 ? trf("%s (mission's house)", tr(houseName(houses[i]))) : std::string(tr(houseName(houses[i]))));
        yourHouseSel_ = std::clamp(yourHouseSel_, 0, int(opts.size()) - 1);
        ui_.choice(st_.r(160, 362, 290, 24), tr("Your house"), yourHouseSel_, opts);
    }
    const bool go = ui_.button(st_.r(460, 362, 140, 24), tr("Start mission"), ButtonStyle::Primary);
    if (back || ui_.takeBack()) open(backTo);
    if (go) {
        res.kind = MenuResult::Start;
        if (userMissions_) {
            const auto* package = library_.package(m->map, true);
            if (!package) return {};
            res.start = userMapStart(*package);
            res.start.sk.difficulty = settings_.skirmishDifficulty;
        } else if (briefingFromCommunity_ && communitySel_ >= 0 && communitySel_ < int(catalog_.community.size())) {
            res.start = startFor(*m, kCommunityHouse, customSel_);
            res.start.communityCampaign = catalog_.community[std::size_t(communitySel_)].id;
        } else {
            res.start = briefingFromCustom_ ? startFor(*m, kCustomMissionsHouse, customSel_) : startFor(*m, house_, missionSel_[house_]);
        }
        if (playAsSel_ > 0 && playAsSel_ < int(playAs_.size())) res.start.playAsSide = playAs_[std::size_t(playAsSel_)].side;
        if (yourHouseSel_ > 0 && yourHouseSel_ < int(houses.size())) res.start.yourHouse = houses[std::size_t(yourHouseSel_)];
    }
    return res;
}

void Menu::refreshPlayAs(const MissionInfo& m) {
    if (playAsMap_ == m.map) return;
    playAsMap_ = m.map;
    playAsSel_ = 0;  // per start: a new mission begins on its own side
    yourHouseSel_ = 0;  // ... and with its own house
    const auto* package = userMissions_ ? library_.package(m.map, true) : nullptr;
    playAs_ = playAsOptions(dataDir_, m.map, package ? package->dir : std::string());
}

void Menu::refreshPreview() {
    if (previewFor_ == mapSel_ || mapSel_ < 0 || mapSel_ >= int(library_.skirmish.size())) return;
    previewFor_ = mapSel_;
    mpPreviewFile_.clear();
    try {
        auto& selected = library_.skirmish[mapSel_];
        const auto* package = library_.package(selected.file, false);
        const auto path = package ? package->mapPath : formats::findGameFile(formats::dataSubdir(dataDir_, "maps"), selected.file);
        selected.info = formats::inspectMap(path, false);
        if (!selected.info.complete || std::max(selected.info.width, selected.info.height) > game::kFlatMapMax) {
            preview_.clear();
            return;
        }
        const auto map = formats::loadMap(path);
        const auto tileset = package ? package->tileset : std::string("BLOXBGBS");
        auto tiles = formats::findGameFile(dataDir_, tileset + ".R16");
        if (tiles.empty()) tiles = formats::findGameFile(dataDir_, tileset + ".R8");
        preview_.build(map, tiles);
        selected.info.starts = int(preview_.spawns().size());
    } catch (const std::exception& e) {
        preview_.clear();
        SDL_Log("Map preview: %s", e.what());
    }
}

void Menu::skirmishRules(const SDL_FRect& area, float rowHeight, float gap, bool phone) {
    ui_.panel(area);
    const bool enhancedRules = settings_.graphics != Settings::Graphics::Original;
    const int count = 1 + (enhancedRules ? 19 : 17) + 2 + kRules007Rows + 3;  // harvesters, airlift and Imperial Guard
    const float h = phone ? rowHeight + gap : rowHeight;
    const SDL_FRect view{area.x + gap, area.y + gap, area.w - 2 * gap, area.h - 2 * gap};
    const float top = ui_.beginScroll(view, skirmishRulesScroll_, count * h, gap);
    auto choiceR = [&](int i) { return SDL_FRect{view.x, top + (i + 1) * h, view.w - 2 * gap, h - gap * .6f}; };
    rulesPresetChoice(ui_, settings_, choiceR(-1));
    std::vector<std::string> credits;
    int creditIndex = nearestCreditIndex(kCredits, settings_.skirmishCredits);
    for (std::size_t i = 0; i < kCredits.size(); ++i) {
        credits.push_back(std::to_string(kCredits[i]));
    }
    ui_.choice(choiceR(0), tr("Starting credits"), creditIndex, credits);
    settings_.skirmishCredits = kCredits[creditIndex];
    std::vector<std::string> techs;
    for (int i = 1; i <= 7; ++i) techs.push_back(std::to_string(i));
    int techIndex = std::clamp(settings_.skirmishTech, 1, 7) - 1;
    ui_.choice(choiceR(1), tr("Tech level"), techIndex, techs);
    settings_.skirmishTech = techIndex + 1;
    ui_.choice(choiceR(2), tr("AI difficulty"), settings_.skirmishDifficulty, {tr("Easy"), tr("Normal"), tr("Hard")});
    ui_.choice(choiceR(3), tr("Start kit"), settings_.skirmishKit, setup_ui::startKitNames());
    setup_ui::StartingUnits units(settings_.skirmishUnits);
    if (ui_.choice(choiceR(4), tr("Starting units"), units.index, units.labels)) settings_.skirmishUnits = units.count();
    int row = 5;
    // Not original: the game's movement rule (game/modern_move.cpp); remembered as the default.
    int movement = settings_.modernMovement ? 1 : 0;
    if (ui_.choice(choiceR(row++), tr("Unit movement"), movement, {tr("Original"), tr("Modern")})) settings_.modernMovement = movement == 1;
    // The original page's Crates / Worms (gNetCrates / gNetWorms, Skirmish.uil): the same Settings values as
    // original_menus.cpp, so both menu sets share them (defaults: crates off, worms Low = 1).
    {
        int crates = settings_.skirmishCrates ? 1 : 0;
        if (ui_.choice(choiceR(row++), tr("Crates"), crates, {tr("Off"), tr("On")})) settings_.skirmishCrates = crates == 1;
        int worms = std::clamp(settings_.skirmishWorms, 0, 3);
        if (ui_.choice(choiceR(row++), tr("Worms"), worms, {tr("Off"), tr("Low"), tr("Medium"), tr("High")})) settings_.skirmishWorms = worms;
    }
    // Not original: the starport and top-row rules (remembered as the defaults; hover descriptions).
    {
        int sr = settings_.starportRetry ? 1 : 0, tr0 = settings_.buildTopRow ? 1 : 0;
        const SDL_FRect delivery = choiceR(row++), topRow = choiceR(row++);
        if (ui_.choice(delivery, tr("Delivery retries"), sr, {tr("Off"), tr("On")})) settings_.starportRetry = sr == 1;
        if (ui_.choice(topRow, tr("Build on top row"), tr0, {tr("Off"), tr("On")})) settings_.buildTopRow = tr0 == 1;
        int ai = settings_.modernAi ? 1 : 0;  // the computer players' attack logic (game/ai_modern.cpp)
        if (mapSel_ >= 0 && mapSel_ < int(library_.skirmish.size()) &&
            mapClass(library_.skirmish[mapSel_].info) == game::MapClass::Experimental)
            setup_ui::centred(ui_, choiceR(row++), tr("Modern AI only"), ts_, theme::kTitle);
        else if (ui_.choice(choiceR(row++), tr("AI"), ai, {tr("Original"), tr("Modern")}))
            settings_.modernAi = ai == 1;
        int wr = settings_.wallRepair ? 1 : 0;  // "Wall repair" (Wolfblade / TAK02, Discord)
        if (ui_.choice(choiceR(row++), tr("Wall repair"), wr, {tr("Off"), tr("On")})) settings_.wallRepair = wr == 1;
        int sl = starportLimitIndex(settings_.starportOrderLimit);  // "Starport order limit" (Duke Falcon, forum.dune2k.com)
        if (ui_.choice(choiceR(row++), tr("Starport order limit"), sl, starportLimitNames()))
            settings_.starportOrderLimit = kStarportLimitChoices[sl];
        int le = settings_.ignoreLastHarvesters ? 1 : 0;  // "Last enemy units" (owner; World::ignoreLastHarvesters)
        if (ui_.choice(choiceR(row++), tr("Last enemy units"), le, {tr("Original"), tr("Ignore harvesters")}))
            settings_.ignoreLastHarvesters = le == 1;
        int wt = settings_.wormsEatThumpers ? 1 : 0;  // "Worms eat thumpers" (X3M, Discord; World::wormsEatThumpers)
        if (ui_.choice(choiceR(row++), tr("Worms eat thumpers"), wt, {tr("Original"), tr("On")})) settings_.wormsEatThumpers = wt == 1;
        int fh = settings_.freeHarvester ? 1 : 0;  // "Free harvester when none left" (Module and TAK02, Discord)
        if (ui_.choice(choiceR(row++), tr("Free harvester"), fh, {tr("Original"), tr("On")})) settings_.freeHarvester = fh == 1;
        if (enhancedRules) {
            infantryTurnsChoice(ui_, settings_, choiceR(row++));
            veterancyChoice(ui_, settings_, choiceR(row++));
        }
        factoryQueuesChoice(ui_, settings_, choiceR(row++));
    }
    int decay = settings_.noBuildingDecay ? 1 : 0;
    if (ui_.choice(choiceR(row++), tr("Concrete"), decay, {tr("Original"), tr("Not needed")})) settings_.noBuildingDecay = decay == 1;
    int moving = settings_.fireOnTheMove ? 1 : 0;
    if (ui_.choice(choiceR(row++), tr("Firing on the move"), moving, {tr("Original"), tr("On")})) settings_.fireOnTheMove = moving == 1;
    row += rules007Choices(ui_, settings_, choiceR, row);
    ui_.toggle(choiceR(row++), tr("Smarter harvesters"), settings_.smarterHarvesters);
    ui_.toggle(choiceR(row++), tr("Imperial Guard tank"), settings_.imperialGuard);
    ui_.toggle(choiceR(row++), tr("Repair Pad airlift"), settings_.repairAirlift);
    ui_.endScroll();
}

const char* Menu::splitReason() {
    if (const Uint64 now = SDL_GetTicks(); lobbySeatsAt_ == 0 || now - lobbySeatsAt_ > 250) {
        lobbySeatsAt_ = std::max<Uint64>(now, 1);
        static const char* fake = std::getenv("D2K_SPLIT_PADS");
        lobbyPads_ = connectedPads && !fake ? connectedPads() : std::vector<PadInfo>{};
        for (int i = 0; fake && i < std::atoi(fake); ++i) lobbyPads_.push_back({std::uint32_t(i + 1), i ? "DualSense Wireless Controller" : "Xbox Wireless Controller", true});
    }
    lobbySeats_ = assignSeats(lobbyPads_, !kDevicePlatform, splitSwapped_);
    const bool plain = (settings_.artPack == "upscaled" || settings_.artPack == "original") &&
                       (settings_.terrain2d == Settings::Terrain2D::Original || settings_.terrain2d == Settings::Terrain2D::Upscaled);
    const auto look = settings_.threeD() ? SplitGraphics::ThreeD
                      : !settings_.enhanced() ? SplitGraphics::Original
                      : plain ? SplitGraphics::EnhancedLite : SplitGraphics::Enhanced;
    return splitBlockedReason(lobbySeats_, settings_.stereo != Settings::Stereo::Off, look, SDL_GetSystemRAM(), kSplit3d && !kDevicePlatform);
}

std::string Menu::splitDevice(int player) const {
    for (const PadInfo& p : lobbyPads_)
        if (p.id == lobbySeats_.pad[std::size_t(player)]) return uiUtf8(p.name);
    return player == 0 && lobbySeats_.desk ? tr("Mouse and keyboard") : "-";
}

int Menu::lobbyComputers() const { return lobbySplit_ ? settings_.splitOpponents : settings_.skirmishAi; }

std::vector<int> Menu::lobbyAiTeams() const {
    std::vector<int> teams;
    for (int i = 0; i < lobbyComputers(); ++i) teams.push_back(settings_.skirmishAiSlots[std::size_t(i)].team);
    return teams;
}

void Menu::skirmishTable(const SDL_FRect& area, float rowH, float d, bool phone) {
    using namespace setup_ui;
    auto& settings = settings_;
    auto& bots = settings.skirmishAiSlots;
    auto& picks = skirmishPicks_;
    const bool two = lobbySplit_, shared = two && lobbyRole_ == SplitRole::Shared;
    const int count = lobbyComputers() + (two ? 2 : 1);
    const float gap = std::max(1.f, 1.3f * d), s = ts_ * (phone ? 1.f : 1.38f);
    const float head = phone ? 24 * d : 16 * d;
    const bool palette = !phone && count <= 6;
    const float reservedH = phone ? 0.f : (palette ? 103 : 67) * d;
    const SDL_FRect view{area.x, area.y + head, area.w, area.h - head - reservedH};
    if (!phone) rowH = std::min(40 * d, std::floor(view.h / count));
    static const char* names[] = {"Blue", "Red", "Green", "Purple", "Grey", "Brown", "Gold", "White"};
    constexpr int colours[]{0, 1, 2, 3, 5, 6, 4, 7};  // preserve the six familiar choices, then grey and white
    const float w = view.w - (count * rowH > view.h ? 7 * d : 0.f);
    constexpr float split[] = {0, .16f, .277f, .399f, .492f, .63f, .797f, 1};
    auto cell = [&](int i, float y, float height) {
        return SDL_FRect{area.x + split[i] * w + gap * .5f, y, (split[i + 1] - split[i]) * w - gap, height};
    };
    const char* heading[] = {"Player", "House", "Colour", "Team", "Position", "AI", "Credits"};
    for (int i = 0; i < 7; ++i) centred(ui_, cell(i, area.y, head), tr(heading[i]), ts_ * (phone ? 1.f : 1.16f), theme::kDim);
    const float top = ui_.beginScroll(view, skirmishPlayersScroll_, count * rowH, 5 * d);
    const char* difficulty[] = {"Easy", "Normal", "Hard"};
    int none = -1;  // (a shared base: player 2 has no choices of its own)
    auto rowHouse = [&](const SplitRow& w) -> int& {
        return w.kind == SplitRow::Player1 ? settings.skirmishHouse : w.kind == SplitRow::Player2 ? settings.splitHouse : bots[std::size_t(w.computer)].house;
    };
    auto rowColour = [&](const SplitRow& w) -> int& {
        if (w.kind == SplitRow::Player2 && shared) return none = -1;
        return w.kind == SplitRow::Player1 ? settings.skirmishColour : w.kind == SplitRow::Player2 ? settings.splitColour : bots[std::size_t(w.computer)].color;
    };
    auto rowName = [&](const SplitRow& w) {
        if (w.kind == SplitRow::Computer) return trf("AI %d", w.computer + 1);
        return two ? trf("Player %d", w.kind == SplitRow::Player2 ? 2 : 1) : std::string(tr("You"));
    };
    auto used = [&](int colour, int row) {
        for (int i = 0; i < count; ++i)
            if (i != row && rowColour(splitRow(i, two)) == colour) return true;
        return false;
    };
    // Player 2 takes the next free colour, also when a computer player has it: those are the normal skirmish's choices.
    if (two && !shared && used(settings.splitColour, 1))
        for (const int c : colours)
            if (!used(c, 1)) {
                settings.splitColour = c;
                break;
            }
    const auto [team1, team2] = splitTeams(two ? lobbyRole_ : SplitRole::Rival, settings.skirmishTeam, lobbyAiTeams());
    for (int row = 0; row < count; ++row) {
        const float y = top + rowH * row;
        const bool active = row == skirmishSeat_;
        const SplitRow who = splitRow(row, two);
        const bool human = who.kind != SplitRow::Computer, second = who.kind == SplitRow::Player2;
        auto& ai = bots[std::size_t(std::max(0, who.computer))];
        int& house = rowHouse(who);
        int& colour = rowColour(who);
        if (!human && colour >= 0 && used(colour, row)) colour = -1;
        int& team = human ? settings.skirmishTeam : ai.team;
        auto slot = [&](int i) { return cell(i, y, rowH - gap); };
        auto button = [&](int i, const std::string& value, bool selected = false) {
            const bool hit = ui_.button(slot(i), "", selected ? ButtonStyle::Primary : ButtonStyle::Normal);
            if (hit) skirmishSeat_ = row;
            if (!value.empty()) centred(ui_, slot(i), value, s, selected ? theme::kTitle : theme::kText);
            return hit;
        };
        if (second && shared) {  // player 2 commands player 1's side
            centred(ui_, slot(0), rowName(who), s, theme::kText);
            for (int i = 1; i < 7; ++i) centred(ui_, slot(i), "-", s, theme::kDim);
            continue;
        }
        button(0, rowName(who), active);
        if (button(1, house < 0 ? "?" : "")) house = nextSkirmishHouse(house, !human);
        auto glyph = slot(1);
        glyph.y += gap;
        glyph.h -= 2 * gap;
        badge(ui_, glyph, house);
        ui_.describe(slot(1), tr(house < 0 ? "Random" : skirmishHouseName(house)));
        if (button(2, colour < 0 ? tr("Auto") : "")) {
            int pos = -1;
            for (int i = 0; i < 8; ++i)
                if (colour == colours[i]) pos = i;
            for (int i = 0; i < 9; ++i) {
                pos = (pos + 1) % (human ? 8 : 9);
                colour = pos == 8 ? -1 : colours[pos];
                if (colour < 0 || !used(colour, row)) break;
            }
        }
        if (colour >= 0) {
            const auto r = slot(2);
            const float size = std::min(r.w * .68f, r.h * .56f);
            const SDL_FRect sw{r.x + (r.w - size) / 2, r.y + (r.h - size) / 2, size, size};
            ui_.fill(sw, swatch(colour));
            ui_.outline(sw, {255, 241, 207, 168}, std::max(1.f, .55f * d));
            ui_.describe(r, tr(names[colour & 7]));
        }
        if (second) centred(ui_, slot(3), team2 ? std::to_string(team2) : "-", s, theme::kDim);  // follows the Player 2 choice
        else if (const int shown = human ? team1 : team; button(3, shown ? std::to_string(shown) : "-")) team = (team + 1) % 5;
        const int seat = lobbyPick(row), chosen = picks.at[std::size_t(seat)];
        if (button(4, chosen < 0 ? std::string(tr("Random")) : std::to_string(chosen + 1))) picks.cycle(seat);
        if (human) {
            centred(ui_, slot(5), "-", s, theme::kDim);
            if (second) centred(ui_, slot(6), std::to_string(settings.skirmishCredits), s, theme::kDim);  // (one amount for both)
            else if (button(6, std::to_string(settings.skirmishCredits))) {
                const int next = (nearestCreditIndex(kCredits, settings.skirmishCredits) + 1) % int(kCredits.size());
                settings.skirmishCredits = kCredits[std::size_t(next)];
            }
        } else {
            if (button(5, ai.difficulty < 0 ? tr("Auto") : tr(difficulty[std::clamp(ai.difficulty, 0, 2)])))
                ai.difficulty = ai.difficulty == 2 ? -1 : ai.difficulty + 1;
            if (button(6, ai.credits < 0 ? std::string(tr("Auto")) : std::to_string(ai.credits))) ai.credits = nextBudget(ai.credits);
            ui_.describe(slot(6), tr("Auto credits follow difficulty and enemy strength."));
        }
        if (active) ui_.fill({area.x, y, gap, rowH - gap}, theme::kTitle);
    }
    ui_.endScroll();
    if (phone) return;
    // Large, direct house choices below the roster. A computer can also return to a random house.
    const SplitRow chosen = splitRow(skirmishSeat_, two);
    const bool own = chosen.kind != SplitRow::Computer;
    int& house = rowHouse(chosen);
    const float y = view.y + view.h + 5 * d, bw = std::min(44 * d, area.w * .13f);
    const float left = area.x + area.w - (own ? 4 : 5) * bw;
    const auto name = rowName(chosen);
    centred(ui_, {area.x, y, left - area.x - 4 * d, 15 * d}, name, ts_, theme::kDim);
    centred(ui_, {area.x, y + 15 * d, left - area.x - 4 * d, 22 * d}, tr(house < 0 ? "Random" : skirmishHouseName(house)), 1.44f * ts_,
            theme::kTitle);
    for (int i = 0; i < (own ? 4 : 5); ++i) {
        const int choice = i == 4 ? -1 : i;
        const SDL_FRect r{left + i * bw, y, bw - 2 * d, 38 * d};
        if (ui_.button(r, "", choice == house ? ButtonStyle::Primary : ButtonStyle::Normal)) house = choice;
        if (i == 4) centred(ui_, r, "?", ts_ * 1.55f, theme::kTitle);
        else badge(ui_, {r.x + 2 * d, r.y + 2 * d, r.w - 4 * d, r.h - 4 * d}, choice);
        ui_.describe(r, tr(choice < 0 ? "Random" : skirmishHouseName(choice)));
    }
    if (palette) {
        int& colour = rowColour(chosen);
        const float rowY = y + 44 * d, chip = std::min(29 * d, area.w * .09f);
        const float start = area.x + area.w - chip * (own ? 8 : 9);
        centred(ui_, {area.x, rowY, start - area.x - 4 * d, 26 * d}, tr(colour < 0 ? "Auto" : names[colour & 7]), ts_ * 1.3f, theme::kTitle);
        for (int i = 0; i < (own ? 8 : 9); ++i) {
            const int c = i == 8 ? -1 : colours[i];
            const bool enabled = c < 0 || !used(c, skirmishSeat_);
            const SDL_FRect r{start + i * chip, rowY, chip - 2 * d, 26 * d};
            if (ui_.button(r, "", c == colour ? ButtonStyle::Primary : ButtonStyle::Normal, enabled)) colour = c;
            if (c < 0) centred(ui_, r, tr("Auto"), ts_, theme::kText);
            else {
                const SDL_FRect sample{r.x + 4 * d, r.y + 4 * d, r.w - 8 * d, r.h - 8 * d};
                ui_.fill(sample, swatch(c));
                if (!enabled) ui_.fill(sample, {14, 9, 4, 162});
                if (c == colour) ui_.outline(sample, theme::kText, std::max(1.f, 1.3f * d));
                ui_.describe(r, tr(names[c]));
            }
        }
    }
    centred(ui_, {area.x, area.y + area.h - 20 * d, area.w, 18 * d}, tr("Auto credits follow difficulty and enemy strength."), ts_ * 1.13f,
            theme::kDim);
}

bool Menu::userMapList(const SDL_FRect& panel, const std::vector<ListRow>& rows, float h, float gap, bool phone) {
    // Buttons filter the list immediately. Keep mapSel_, previews and the
    // order sent to the game indexed by the complete catalog.
    std::array<std::vector<int>, 3> groups;
    int group = 0;
    for (std::size_t i = 0; i < library_.skirmish.size(); ++i) {
        const auto& m = library_.skirmish[i];
        const int source = i >= catalog_.skirmish.size() ? 2 : formats::isOriginalGameFileName(m.file) ? 0 : 1;
        if (int(i) == mapSel_) group = source;
        groups[source].push_back(int(i));
    }
    static constexpr const char* labels[] = {"Original maps", "Community maps", "User maps"};
    const float w = (panel.w - 2 * gap) / 3;
    for (int i = 0; i < 3; ++i) {
        const auto name = tr(labels[i]);
        const float fit = std::min(1.f, (w - gap * 2) / std::max(1.f, ui_.textWidth(name, ui_.textScale)));
        if (ui_.button({panel.x + i * (w + gap), panel.y, w, h}, name, i == group ? ButtonStyle::Primary : ButtonStyle::Subtle,
                       !groups[i].empty(), fit) &&
            group != i) {
            group = i;
            mapSel_ = groups[i].front();
            listScroll_ = 0;
        }
    }
    const auto& visible = groups[group];
    if (visible.empty()) return false;
    int sel = 0;
    std::vector<ListRow> list;
    for (int i : visible) {
        if (i == mapSel_) sel = int(list.size());
        list.push_back(rows[std::size_t(i)]);
    }
    const auto hit = ui_.list({panel.x, panel.y + h + gap, panel.w, panel.h - h - gap}, list, sel, listScroll_, phone ? 1.f : 1.26f);
    mapSel_ = visible[std::size_t(sel)];
    return hit >= 0;
}

MenuResult Menu::pageSkirmish() {
    using namespace setup_ui;
    MenuResult res;
    backdrop(multi_, .38f);
    const bool phone = phoneUi();
    const float d = phone ? dp() : st_.s;
    const float gap = (phone ? 6 : 5) * d, h = (phone ? 48 : 23) * d;
    const auto frame = phone ? safeArea() : st_.r(14, 14, 612, 372);
    const float margin = phone ? 7 * d : 0;
    const SDL_FRect bounds{frame.x + margin, frame.y + margin, frame.w - 2 * margin, frame.h - 2 * margin};
    const float lw = std::round(bounds.w * (phone ? .346f : .376f));
    const float rx = bounds.x + lw + 2 * gap, rw = bounds.x + bounds.w - rx;
    const SDL_FRect panel{rx, bounds.y + h + gap, rw, bounds.h - (phone ? 1 : 2) * (h + gap)};
    const float bar = bounds.y + bounds.h - h;
    const float action = phone ? (lw - gap) * .5f : 100 * d;
    const SDL_FRect backR{bounds.x, bar, action, h}, goR{phone ? bounds.x + lw - action : rx + rw - action, bar, action, h};
    const bool splitPage = page_ == MenuPage::SplitScreen;
    if (splitPage) splitKindTabs({bounds.x, bounds.y, lw, h}, gap);
    else if (!phone) title(tr("Skirmish"), 17, 15);
    const char* tabs[] = {"Map", "Players", "Game rules"};
    const float tab = (rw - 2 * gap) / 3;
    for (int i = 0; i < 3; ++i) {
        const SDL_FRect rect{rx + i * (tab + gap), bounds.y, tab, h};
        if (ui_.button(rect, tr(tabs[i]), i == skirmishTab_ ? ButtonStyle::Primary : ButtonStyle::Normal)) skirmishTab_ = i;
    }

    std::vector<ListRow> rows;
    for (const auto& m : library_.skirmish) {
        auto [name, detail] = splitMapLabel(m);
        if (const auto* package = library_.package(m.file, false)) {
            name = package->name;
            detail = package->shareable ? mapDimensions(m.info.width, m.info.height) : tr("Local only");
        }
        if (mapClass(m.info) != game::MapClass::Original) detail = mapDimensions(m.info.width, m.info.height);
        rows.push_back({std::move(name), std::move(detail)});
    }
    if (skirmishTab_ == 0) {
        // Keep the installed list intact on machines without editor packages.
        if (library_.skirmish.size() == catalog_.skirmish.size()) {
            if (ui_.list(panel, rows, mapSel_, listScroll_, phone ? 1.f : 1.26f) >= 0) skirmishTab_ = 1;
        } else if (userMapList(panel, rows, h, gap, phone)) skirmishTab_ = 1;
    }
    refreshPreview();
    const SkirmishMap* map = mapSel_ >= 0 && mapSel_ < int(library_.skirmish.size()) ? &library_.skirmish[mapSel_] : nullptr;
    const bool experimental = map && mapClass(map->info) == game::MapClass::Experimental;
    const auto issue = map ? mapIssue(map->info, settings_.threeD()) : std::string{};
    const int maxAi = map ? std::clamp(map->maxPlayers - 1, 1, 7) : 7;
    settings_.skirmishAi = std::clamp(settings_.skirmishAi, 1, maxAi);
    // Split screen: on when it is wanted and can start; its own page keeps the table while something is missing.
    const char* reason = phone ? nullptr : splitReason();
    const bool wantSplit = !phone && (splitPage || (settings_.splitScreen && !reason));
    const int mapPlayers = map ? map->maxPlayers : 8;
    const bool allyFits = splitOpponents(SplitRole::Ally, mapPlayers).offered();
    const SplitRole role = settings_.splitRole == SplitRole::Ally && !allyFits ? SplitRole::Rival : settings_.splitRole;
    if (wantSplit != lobbySplit_ || (wantSplit && (role == SplitRole::Shared) != (lobbyRole_ == SplitRole::Shared))) {
        skirmishPicks_ = {};  // (the rows mean other players now)
        skirmishSeat_ = 0;
    }
    lobbySplit_ = wantSplit;
    lobbyRole_ = role;
    const SplitRange range = splitOpponents(role, mapPlayers);
    const int maxOther = std::clamp(range.max, range.min, 7);
    if (lobbySplit_) settings_.splitOpponents = std::clamp(settings_.splitOpponents, range.min, maxOther);
    auto& picks = skirmishPicks_;
    if (!map || skirmishPinMap_ != map->file) {
        skirmishPinMap_ = map ? map->file : "";
        picks = {};
        skirmishSeat_ = 0;
    }
    picks.count = map ? int(preview_.spawns().size()) : 0;
    picks.shared = settings_.sharedStarts;
    picks.normalize();
    if (skirmishTab_ == 1) {
        ui_.panel(panel);
        const SDL_FRect area{panel.x + gap, panel.y + gap, panel.w - 2 * gap, panel.h - 2 * gap};
        const int fewest = lobbySplit_ ? range.min : 1, most = lobbySplit_ ? maxOther : maxAi;
        int ai = lobbyComputers() - fewest;
        std::vector<std::string> counts;
        for (int i = fewest; i <= most; ++i) counts.push_back(std::to_string(i));
        const float headerW = phone ? area.w : area.w * .56f;
        ui_.choice({area.x, area.y, headerW, h}, tr("Opponents"), ai, counts);
        (lobbySplit_ ? settings_.splitOpponents : settings_.skirmishAi) = ai + fewest;
        if (!phone) {
            const SDL_FRect countBox{area.x + headerW, area.y, area.w - headerW, h};
            centred(ui_, countBox, trf("Up to %d players", maxAi + 1), ts_ * 1.2f, theme::kDim);
        }
        float used = h + gap;
        if (!phone) {
            // Split screen | Player 2 (or why not), and who plays with what.
            const SDL_FRect rowS{area.x, area.y + used, area.w * .56f, h}, rowR{area.x + area.w * .56f + gap, area.y + used, area.w * .44f - gap, h};
            const auto fitted = [&](const SDL_FRect& r, const std::string& text, float scale, Colour colour) {
                const float w = ui_.textWidth(text, scale), room = r.w - 6 * d;
                centred(ui_, r, text, w > room ? scale * room / w : scale, colour);
            };
            // (long translations: the whole row smaller instead of a cut value)
            const auto choose = [&](const SDL_FRect& r, const std::string& label, int& index, const std::vector<std::string>& options) {
                const float full = ui_.textScale;
                float widest = 0;
                for (const auto& o : options) widest = std::max(widest, ui_.textWidth(o, full));
                const float need = ui_.textWidth(label, full) + widest + 78 * full;
                ui_.textScale = full * std::clamp(r.w / need, 0.6f, 1.0f);
                const bool changed = ui_.choice(r, label, index, options);
                ui_.textScale = full;
                return changed;
            };
            std::vector<std::string> layouts{tr("Left and right"), tr("Top and bottom")};
            if (!splitPage) layouts.insert(layouts.begin(), tr("Off"));
            int layout = (splitPage ? 0 : lobbySplit_ ? 1 : 0) + (lobbySplit_ && settings_.splitLayout == SplitLayout::Stacked ? 1 : 0);
            if (!lobbySplit_ && reason) {
                ui_.text(tr("Split screen"), rowS.x + 10 * ui_.textScale, rowS.y + (h - ui_.textHeight(ui_.textScale)) / 2, theme::kDisabled, ui_.textScale);
                ui_.text(tr("Off"), rowS.x + rowS.w - 10 * ui_.textScale, rowS.y + (h - ui_.textHeight(ui_.textScale)) / 2, theme::kDisabled,
                         ui_.textScale, Align::Right);
            } else if (choose(rowS, tr("Split screen"), layout, layouts)) {
                if (!splitPage) settings_.splitScreen = layout > 0;
                if (splitPage || layout > 0) settings_.splitLayout = layout == (splitPage ? 1 : 2) ? SplitLayout::Stacked : SplitLayout::Side;
            }
            ui_.describe(rowS, tr("Two players on this screen, each with their own half."));
            if (lobbySplit_) {
                std::vector<SplitRole> roles{SplitRole::Rival, SplitRole::Shared};
                std::vector<std::string> names{tr("Your rival"), tr("Shares your base")};
                if (allyFits) {
                    roles.insert(roles.begin(), SplitRole::Ally);
                    names.insert(names.begin(), tr("Your ally"));
                }
                int at = int(std::find(roles.begin(), roles.end(), role) - roles.begin());
                if (choose(rowR, trf("Player %d", 2), at, names)) settings_.splitRole = roles[std::size_t(at)];
                ui_.describe(rowR, tr("Ally: own base, same team. Rival: own base, against you. Shares your base: you both command one side."));
            } else if (reason) {
                const float scale = ui_.fitScale(tr(reason), rowR, {ts_ * 1.1f, ts_ * .95f, ts_ * .8f});
                const float high = ui_.wrapped(tr(reason), rowR, theme::kDim, scale, 0, false);
                ui_.wrapped(tr(reason), {rowR.x, rowR.y + std::max(0.f, (h - high) / 2), rowR.w, h}, theme::kDim, scale);
            }
            used += h + gap;
            if (lobbySplit_) {
                const bool pads = lobbySeats_.pad[0] && lobbySeats_.pad[1];
                const SDL_FRect line{area.x, area.y + used, pads ? area.w * .7f - gap : area.w, h};
                if (reason) fitted(line, tr(reason), ts_ * 1.1f, theme::kBad);
                else fitted(line, trf("Player %d", 1) + ": " + splitDevice(0) + ",  " + trf("Player %d", 2) + ": " + splitDevice(1), ts_ * 1.1f, theme::kText);
                if (pads) {
                    const SDL_FRect b{area.x + area.w * .7f, area.y + used, area.w * .3f, h};
                    const float w = ui_.textWidth(tr("Swap gamepads"), ui_.textScale), room = b.w - 8 * d;
                    if (ui_.button(b, tr("Swap gamepads"), ButtonStyle::Normal, true, w > room ? room / w : 1.f)) splitSwapped_ = !splitSwapped_;
                }
                used += h + gap;
            }
        }
        skirmishSeat_ = std::clamp(skirmishSeat_, 0, lobbyComputers() + (lobbySplit_ ? 1 : 0));
        for (int i = std::max(0, lobbyPick(lobbyComputers() + (lobbySplit_ ? 1 : 0))) + 1; i < 8; ++i) picks.at[std::size_t(i)] = -1;
        skirmishTable({area.x, area.y + used, area.w, area.h - used}, h, d, phone);
    } else if (skirmishTab_ == 2) {
        skirmishRules(panel, h, gap, phone);
        picks.shared = settings_.sharedStarts;
        picks.normalize();
    }
    const int lastRow = lobbyComputers() + (lobbySplit_ ? 1 : 0);
    const int sides = std::max(0, lobbyPick(lastRow)) + 1;  // places taken on the map
    for (int i = sides; i < 8; ++i) picks.at[std::size_t(i)] = -1;
    const int seat = skirmishTab_ == 1 ? std::min(skirmishSeat_, lastRow) : 0;
    const int target = std::max(0, lobbyPick(seat));
    Swatches colours{};
    colours[0] = swatch(settings_.skirmishColour);
    for (int i = 1; i <= lastRow; ++i) {
        const SplitRow who = splitRow(i, lobbySplit_);
        if (const int at = lobbyPick(i); at > 0)
            colours[std::size_t(at)] = swatch(who.kind == SplitRow::Player2 ? settings_.splitColour : settings_.skirmishAiSlots[std::size_t(who.computer)].color);
    }
    const float mapTop = phone ? bounds.y : panel.y;
    const float noteH = (phone ? 40 : 67) * d;
    const SDL_FRect pv{bounds.x, mapTop, lw, bar - gap - mapTop - noteH};
    ui_.fill(pv, {19, 13, 9, 234});
    if (map) {
        const auto terrain = overviewArea(ui_, {pv.x + gap, pv.y + gap, pv.w - 2 * gap, pv.h - 2 * gap},
                                          map->info.width, map->info.height, ts_);
        if (issue.empty()) {
            flagMap(ui_, preview_, terrain, (phone ? 46 : 25) * d, picks, colours, target);
        } else {
            preview_.drawTerrain(terrain);
            mapNotice(ui_, terrain, issue, ts_);
        }
        const float line = phone ? noteH * .5f : 15 * d;
        const float posY = pv.y + pv.h;
        ui_.fill({pv.x, posY, lw, noteH}, theme::kPanel);
        centred(ui_, {pv.x, posY, lw, line}, uiUtf8(rows[mapSel_].text), ts_ * 1.15f, theme::kTitle);
        if (!phone) {
            const auto stats = mapClass(map->info) == game::MapClass::Original
                                   ? trf("%d x %d cells  -  up to %d players", preview_.width(), preview_.height(), map->maxPlayers)
                                   : trf("Up to %d players", map->maxPlayers);
            centred(ui_, {pv.x, posY + line, lw, line}, stats, ts_, theme::kDim);
        }
        const int chosen = picks.at[std::size_t(target)];
        const SplitRow w = splitRow(seat, lobbySplit_);
        const auto who = w.kind == SplitRow::Computer ? trf("AI %d", w.computer + 1)
                         : lobbySplit_ ? trf("Player %d", w.kind == SplitRow::Player2 ? 2 : 1) : std::string(tr("You"));
        const auto value = chosen < 0 ? std::string(tr("Random")) : std::to_string(chosen + 1);
        const auto detail = who + "   /   " + tr("Position") + "   " + value + (picks.shared ? "    ·    " + std::string(tr("Shared")) : "");
        const float rowY = posY + (phone ? 1 : 2) * line;
        const auto caption = !issue.empty() ? (map->info.complete ? mapLimitHint(settings_.threeD()) : issue)
                                           : phone && experimental ? std::string(tr("Modern AI only")) + "   ·   " + detail : detail;
        centred(ui_, {pv.x, rowY, lw, line}, caption, ts_ * 1.08f, theme::kAccent);
        if (!phone) centred(ui_, {pv.x, rowY + line, lw, line}, experimental ? tr("Modern AI only") : tr("Select the same number for Random."),
                            ts_ * 1.12f, theme::kDim);
    }
    ui_.outline(pv, theme::kEdge, std::max(1.f, d * .7f));
    bool enemies = settings_.skirmishTeam == 0;
    for (int i = 0; i < settings_.skirmishAi; ++i) {
        const int team = settings_.skirmishAiSlots[std::size_t(i)].team;
        if (team == 0 || team != settings_.skirmishTeam) enemies = true;
    }
    if (lobbySplit_) enemies = splitHasEnemy(role, splitTeams(role, settings_.skirmishTeam, lobbyAiTeams()).first, lobbyAiTeams());
    const bool locations = picks.count > 0 && (picks.shared || picks.count >= sides);
    const auto* why = !enemies ? tr("Every computer player is on your team") : !locations ? tr("Invalid start position") : nullptr;
    if (!phone) {
        const SDL_FRect note{backR.x + backR.w + gap, bar, goR.x - backR.x - backR.w - 2 * gap, h};
        if (issue.empty()) {
            const auto* package = map ? library_.package(map->file, false) : nullptr;
            const auto detail =
                package && skirmishTab_ == 0 ? (package->shareable ? package->description : package->shareNote) : std::string();
            if (!why && !detail.empty()) {
                const auto scale = ui_.fitScale(detail, note, {ts_ * 1.1f, ts_ * .95f, ts_ * .85f});
                ui_.wrapped(detail, note, theme::kDim, scale);
            } else
                centred(ui_, note, why ? why : tr("Select a player, then a number on the map."), ts_ * 1.19f,
                        why ? theme::kBad : theme::kDim);
        }
    } else if (why && issue.empty()) {
        const SDL_FRect note{pv.x, pv.y, lw, 27 * d};
        ui_.fill(note, {23, 12, 8, 238});
        centred(ui_, note, why, ts_, theme::kBad);
    }
    const bool back = ui_.button(backR, tr("Back"));
    const bool available = map && issue.empty() && enemies && locations && !(lobbySplit_ && reason);
    const bool go = ui_.button(goR, tr("Start"), ButtonStyle::Primary, available);
    if (back || ui_.takeBack()) open(splitPage ? MenuPage::Multiplayer : MenuPage::Main);
    if (go && available) {
        settings_.skirmishMap = map->stem;
        res.kind = MenuResult::Start;
        GameStart& s = res.start;
        if (const auto* package = library_.package(map->file, false)) s = userMapStart(*package);
        else s.map = map->file;
        s.skirmish = true;
        s.title = std::string(tr("Skirmish")) + " - " + uiUtf8(rows[mapSel_].text);
        s.sk.playerHouse = settings_.skirmishHouse;
        s.sk.aiPlayers = lobbyComputers();
        s.sk.techLevel = settings_.skirmishTech;
        s.sk.startingCredits = std::uint32_t(settings_.skirmishCredits);
        s.sk.difficulty = settings_.skirmishDifficulty;
        s.readyBasesRule = settings_.skirmishKit;
        s.sk.unitCount = settings_.skirmishUnits;
        s.sk.playerColor = settings_.skirmishColour;
        s.sk.playerSpawn = picks.at[0];
        s.sk.worms = std::clamp(settings_.skirmishWorms, 0, 3);
        s.sk.crates = settings_.skirmishCrates;
        s.sk.playerTeam = std::clamp(settings_.skirmishTeam, 0, 4);
        for (int o = 0; o < s.sk.aiPlayers && o < int(settings_.skirmishAiSlots.size()); ++o) {
            const Settings::SkirmishAiSlot& a = settings_.skirmishAiSlots[static_cast<std::size_t>(o)];
            s.sk.computers.push_back({a.house, a.color, a.team, a.difficulty, picks.at[std::size_t(lobbyPick(o + (lobbySplit_ ? 2 : 1)))], a.credits});
        }
        if (lobbySplit_) {
            s.split = SplitSecond{role, settings_.splitHouse, settings_.splitColour, role == SplitRole::Shared ? -1 : picks.at[1], splitSwapped_};
            splitFrom_ = page_;
        }
        s.movement = settings_.modernMovement ? 1 : 0;
        s.infantryTurnsRule = settings_.newGameInfantryTurns() ? 1 : 0;
        s.factoryQueuesRule = settings_.factoryQueues ? 1 : 0;
        s.veterancyRule = settings_.newGameVeterancy() ? 1 : 0;
        s.starportRetryRule = settings_.starportRetry ? 1 : 0;
        s.buildTopRowRule = settings_.buildTopRow ? 1 : 0;
        s.modernAiRule = experimental || settings_.modernAi ? 1 : 0;
        s.wallRepairRule = settings_.wallRepair ? 1 : 0;
        s.starportLimitRule = settings_.starportOrderLimit;
        s.lastEnemiesRule = settings_.ignoreLastHarvesters ? 1 : 0;
        s.thumperRule = settings_.wormsEatThumpers ? 1 : 0;
        s.freeHarvesterRule = settings_.freeHarvester ? 1 : 0;
        s.decayRule = settings_.noBuildingDecay ? 1 : 0;
        s.fireMoveRule = settings_.fireOnTheMove ? 1 : 0;
        s.buildSpeedRule = settings_.buildSpeed;
        s.mpUnitsRule = settings_.noMpOnlyUnits ? 1 : 0;
        s.idleHarvestersRule = settings_.idleHarvesters ? 1 : 0;
        s.sharedStartsRule = settings_.sharedStarts ? 1 : 0;
        s.pushInfantryRule = settings_.pushInfantry ? 1 : 0;
        s.repairAirliftRule = settings_.repairAirlift ? 1 : 0;
        s.smarterHarvestersRule = settings_.smarterHarvesters ? 1 : 0;
        s.imperialGuardRule = settings_.imperialGuard ? 1 : 0;
        s.onSiteRule = settings_.onSite ? 1 : 0;
    }
    return res;
}

namespace {
// The Options tab strip (General | Controls | Game rules | Graphics | Mods) in 640x400 stage units: the same rectangle on
// the Options page and on the Graphics page, so the strip does not move when switching tabs.
constexpr float kOptTabsX = 104, kOptTabsY = 60, kOptTabsW = 426, kOptTabsH = 22;
constexpr float optionsTabW() { return (kOptTabsW - (kOptionsTabCount - 1) * 2) / kOptionsTabCount; }
}  // namespace

bool Menu::editingMods() const {
    return page_ == MenuPage::Options && optionsTab_ == static_cast<int>(OptionsTab::Mods);
}

MenuResult Menu::pageOptions() {
    MenuResult res;
    backdrop(back_, 0.25f);
    // Rectangles in stage units through R(): the 640x400 stage, or (phoneUi) the panel stretched over the
    // screen width with ~48 dp rows (the rows scroll; Back along the bottom).
    if (restoreAsk_) return pageRestoreDefaults();
    const bool desktop = !kDevicePlatform && !phoneUi();
    float sx = st_.s, sy = st_.s, ox = st_.x, oy = st_.y;
    const bool phone = phoneUi();
    // Keep the entire tab strip, mod checkboxes and scroll bar clear of phone cutouts in either orientation.
    const SDL_FRect safe = phone ? safeArea() : SDL_FRect{};
    if (phone) {
        const float d = phoneText() ? rawDp() : dp(), m = std::round(10 * d);  // (touch sizes do not follow the UI scale)
        sx = (safe.w - 2 * m) / 440.0f;
        sy = 48 * d / 21.0f;
        ox = safe.x + m - 100 * sx;
        oy = std::round(safe.y + safe.h - m - 48 * d) - 377 * sy;
    }
    auto R = [&](float x0, float y0, float w0, float h0) { return SDL_FRect{ox + x0 * sx, oy + y0 * sy, w0 * sx, h0 * sy}; };
    if (phone) {
        const float ts = std::round(ui_.textScale * 1.3f);
        ui_.text(tr("Options"), R(110, 0, 0, 0).x, safe.y + std::round(8 * dp()), theme::kTitle, ts);
    } else {
        title(tr("Options"), desktop ? MenuStage::left + 10 : 110, 30);
    }
    SDL_FRect box = desktop ? st_.optionsPanel() : R(100, 56, 440, 318);
    const SDL_FRect back = desktop ? st_.optionsBack() : R(100, 377, 110, 22);
    if (phone) {  // from under the title to above Back
        const float top = safe.y + std::round(8 * dp()) + ui_.textHeight(std::round(ui_.textScale * 1.3f)) + std::round(6 * dp());
        box.h = R(0, 377, 0, 0).y - std::round(6 * dp()) - top;
        box.y = top;
    }
    ui_.panel(box);
    const float x = desktop ? MenuStage::left + 16 : 116, w = desktop ? MenuStage::width - 32 : 408, gap = 1;
    // The tabs (General | Controls | Game rules | Graphics | Mods; the same set as the in-game options): inside the panel,
    // above the rows. Graphics is its own page.
    const float tabH = kOptTabsH;
    SDL_FRect view = desktop ? st_.optionsView() : R(104, 59 + tabH + 4, 426, 312 - tabH - 4);
    std::function<SDL_FRect(int)> tabRect = [&](int i) {
        if (desktop) return st_.optionsTab(i, kOptionsTabCount);
        return R(kOptTabsX + i * (optionsTabW() + 2), kOptTabsY, optionsTabW(), tabH);
    };
    if (phone) {  // from under the title to above Back; touch-size tabs
        const float th = std::round(40 * rawDp());
        tabRect = [&, th](int i) {
            const float vw = box.w - 14 * sx, tw = (vw - (kOptionsTabCount - 1) * 4 * dp()) / kOptionsTabCount;
            return SDL_FRect{box.x + 4 * sx + i * (tw + 4 * dp()), box.y + 3 * sy, tw, th};
        };
        view = {box.x + 4 * sx, box.y + 3 * sy + th + 6 * dp(), box.w - 14 * sx, box.h - 6 * sy - th - 6 * dp()};
    }
    const int tabTapped = optionsTabStrip(ui_, optionsTab_, tabRect);
    if (tabTapped == static_cast<int>(OptionsTab::Graphics)) {
        open(MenuPage::Graphics);
        return res;
    }
    if (tabTapped >= 0 && tabTapped != optionsTab_) {
        optionsTab_ = tabTapped;
        modOptions_ = {};
        musicPreview_ = 0;
        optionsScroll_ = 0;
        optionsListH_ = 0;
        ui_.resetFocus(tabTapped);
    }
    if (editingMods()) {
        modOptions_.draw(ui_, settings_, view, false);
        if (ui_.button(back, tr("Back")) || ui_.takeBack()) open(MenuPage::Main);
        return res;
    }
    // The rows scroll inside the panel (Back stays below it): wheel, scroll bar, keyboard focus.
    const int tab = optionsTab_;
    const auto& tracks = original_->musicTracks();
    const int generalRows = 1 + kLanguageOptionRows + kSoundOptionRows + kGeneralGameRows + int(!tracks.empty());
    const int tabRows = tab == 0 ? generalRows : tab == 1 ? controlsOptionRowCount(settings_)
                        : tab == int(OptionsTab::Interface) ? interfaceOptionRowCount(settings_) : rulesOptionRowCount(settings_);
    const float h = 20.f;
    const float contentH = std::max(2 + tabRows * (h + gap) + 4 + (tab == 0 ? 3 * (h + gap) + 30 + 22 + 4 + (kDevicePlatform ? 0 : 8 + 30 + 22 + 4) : 0),
                                    optionsListH_);
    float y = (ui_.beginScroll(view, optionsScroll_, contentH * sy, std::max(4.f, 5 * sy)) - oy) / sy + 2;
    const float optionsTop = y;
    if (tab == static_cast<int>(OptionsTab::General)) {
        if (ui_.button(R(x, y, w, h), std::string(tr("Setup guide")) + "   >", ButtonStyle::Primary)) {
            ui_.endScroll();
            startSetup(SetupEntry::Options);
            return res;
        }
        y += h + gap;
        {
            const float langY = y;
            y += languageOptionRows(ui_, settings_, [&](int i) { return R(x, langY + i * (h + gap), w, h); }) * (h + gap);
        }
        {
            const float audioY = y;
            y += soundOptionRows(ui_, settings_, [&](int i) { return R(x, audioY + i * (h + gap), w, h); }) * (h + gap);
        }
        // Preserve the installed track picker from the old Sound page. It never changes the match playlist.
        if (!tracks.empty()) {
            std::vector<std::string> choices{tr("Menu theme"), tr("Off")};
            choices.insert(choices.end(), tracks.begin(), tracks.end());
            ui_.choice(R(x, y, w, h), tr("Music preview"), musicPreview_, choices);
            y += h + gap;
        }
        {
            const float rowsY = y;
            y += generalGameRows(ui_, settings_, [&](int i) { return R(x, rowsY + i * (h + gap), w, h); }) * (h + gap);
        }
        // The downloadable art pack: installed version / update / not installed (menu_artpack.cpp).
        if (ui_.button(R(x, y, w, h), artPackRowLabel() + "  >")) {
            artPackBack_.clear();
            open(MenuPage::ArtPack);
        }
        y += h + gap;
        // Is a newer OpenD2K out? (menu_update.cpp; checked when Options opens, never at startup).
        if (ui_.button(R(x, y, w, h), updatesRowLabel() + "  >")) open(MenuPage::Updates);
        y += h + gap;
        {   // Not original (nithanoz, Discord): asks first (menu_restore.cpp).
            const bool done = restoredAt_ != 0 && SDL_GetTicks() - restoredAt_ < 2500;
            if (ui_.button(R(x, y, w, h), done ? std::string(tr("Default settings restored")) : std::string(tr("Restore default settings")) + "...")) {
                restoreAsk_ = true;
                ui_.resetFocus(0);  // (Cancel)
            }
            y += h + gap;
        }
        y += 4;
        const SDL_FRect lab = R(x + 5, y, 0, 0);
        ui_.text(tr("Game data folder"), lab.x, lab.y, theme::kText, ui_.textScale);
        ui_.text(ui_.ellipsize(dataDir_, R(0, 0, w - 10, 0).w, ts_), lab.x, lab.y + ui_.textHeight(ui_.textScale) + 4 * ts_,
                 theme::kDim, ts_);
        y += 30;
        if (ui_.button(R(x + 5, y, 150, 22), tr("Change..."))) open(MenuPage::DataDir);  // folder or installer
        // Copy log here too (0.0.7, Tempgame on Discord: on a phone the data page's button was below the screen).
        {
            const bool recent = logCopiedAt_ != 0 && SDL_GetTicks() - logCopiedAt_ < 2500;
            const char* label = !recent ? "Copy log" : logCopyOk_ ? "Log copied" : "No log yet";
            if (ui_.button(R(x + 165, y, 150, 22), ui_.ellipsize(tr(label), R(0, 0, 140, 0).w, ts_), ButtonStyle::Normal,
                           !prefPath().empty()))
                copyLogToClipboard();
        }
        if (!dataDirError.empty()) {
            const SDL_FRect e = R(x + 325, y + 5, 0, 0);
            ui_.text(ui_.ellipsize(dataDirErrorText(), R(0, 0, w - 330, 0).w, ts_), e.x, e.y, theme::kBad, ts_);
        }
        if constexpr (!kDevicePlatform) {  // the per-user folder (settings.ini, saves, imported data): user_data.hpp
            y += 22 + 8;
            const SDL_FRect ul = R(x + 5, y, 0, 0);
            ui_.text(tr("Settings and saves:"), ul.x, ul.y, theme::kText, ui_.textScale);
            ui_.text(ui_.ellipsize(userDataFolderForDisplay(), R(0, 0, w - 10, 0).w, ts_), ul.x,
                     ul.y + ui_.textHeight(ui_.textScale) + 4 * ts_, theme::kDim, ts_);
            y += 30;
            if (ui_.button(R(x + 5, y, 150, 22), ui_.ellipsize(tr("Open data folder"), R(0, 0, 140, 0).w, ts_), ButtonStyle::Normal,
                           !prefPath().empty()))
                openUserDataFolder();
        }
        y += 22;
    } else if (tab == static_cast<int>(OptionsTab::Controls)) {
        const float rowsY = y;
        y += controlsOptionRows(ui_, settings_, [&](int i) { return R(x, rowsY + i * (h + gap), w, h); }, [&] {
                 keyEditor_ = KeyEditorState{};
                 open(MenuPage::Keys);
             }) * (h + gap);
    } else if (tab == static_cast<int>(OptionsTab::Interface)) {
        const float rowsY = y;
        y += interfaceOptionRows(ui_, settings_, [&](int i) { return R(x, rowsY + i * (h + gap), w, h); }) * (h + gap);
    } else {
        const float rowsY = y;
        y += rulesOptionRows(ui_, settings_, [&](int i) { return R(x, rowsY + i * (h + gap), w, h); }) * (h + gap);
    }
    optionsListH_ = y + 6 - optionsTop;  // what was really drawn (the next frame scrolls that far)
    ui_.endScroll();
    if (ui_.button(back, tr("Back")) || ui_.takeBack()) open(MenuPage::Main);
    // Also reachable with the original main menu, which has no modern movie gallery.
    if (ui_.button(desktop ? st_.optionsMiddle() : R(220, 377, 148, 22), tr("Movies"))) {
        moviesFromOptions_ = true;
        open(MenuPage::Movies);
    }
    if (ui_.button(desktop ? st_.optionsRight() : R(378, 377, 162, 22), tr("Achievements"))) openAchievements(true);
    std::lock_guard lock(folderMutex_);
    if (folderPicked_) {
        folderPicked_ = false;
        const std::string d = normalizeDataDir(pickedFolder_);
        if (d.empty()) dataDirError = "No Dune 2000 data found there.";
        else { dataDirError.clear(); res.kind = MenuResult::DataDirChosen; res.dataDir = d; }
    }
    return res;
}

// Options -> Controls -> Key bindings (platform/key_bindings_page.hpp): the wide panel of the Graphics page, the editor
// inside it, Back to the Controls tab.
MenuResult Menu::pageKeys() {
    MenuResult res;
    backdrop(back_, 0.25f);
    title(tr("Key bindings"), 50, 30);
    const bool desktop = !kDevicePlatform && !phoneUi();
    const float px = MenuStage::left, pw = MenuStage::width, ph = desktop ? MenuStage::height : 318;
    ui_.panel(st_.r(px, 56, pw, ph));
    const SDL_FRect area = st_.r(px + 10, 63, pw - 20, ph - 14);
    keyBindingsEditor(ui_, settings_, keyEditor_, area, std::round(20 * st_.s), std::round(1 * st_.s));
    const SDL_FRect back = desktop ? st_.optionsBack() : st_.r(px + 60, 377, 110, 22);
    if (!keyEditor_.busy() && (ui_.button(back, tr("Back")) || ui_.takeBack())) {
        optionsTab_ = static_cast<int>(OptionsTab::Controls);
        open(MenuPage::Options);
        ui_.resetFocus(0);
    }
    return res;
}

// Options -> Graphics (docs/enhanced-graphics.md "Presets"): tabs Original / Enhanced / 3D (Reimagined) /
// 3D Classic (the original tiles on the 3D heightfield; owner 2026-11-18) are one-tap presets (a tap applies it; the tab shows a preview, one line on the look and its main
// values); Custom lists every graphics value grouped, and any change there makes the setup Custom.
// The Display rows (not part of a preset) follow on every tab. The active preset is underlined.
MenuResult Menu::pageGraphics() {
    using GP = Settings::GraphicsPreset;
    MenuResult res;
    {
        std::lock_guard lock(folderMutex_);
        acceptPs1Image();
    }
    backdrop(back_, 0.25f);
    title(tr("Options"), 50, 30);
    const bool desktop = !kDevicePlatform && !phoneUi();
    const float px = MenuStage::left, pw = MenuStage::width, ph = desktop ? MenuStage::height : 318;
    ui_.panel(st_.r(px, 56, pw, ph));
    // The Options tabs (General | Controls | Game rules | Graphics | Mods) on top, Graphics being this page.
    const float stripH = kOptTabsH, dy = stripH + 4;  // everything below moves down by dy
    {
        const int t = optionsTabStrip(ui_, static_cast<int>(OptionsTab::Graphics), [&](int i) {
            if (desktop) return st_.optionsTab(i, kOptionsTabCount);
            return st_.r(kOptTabsX + i * (optionsTabW() + 2), kOptTabsY, optionsTabW(), kOptTabsH);
        });
        if (t >= 0 && t != static_cast<int>(OptionsTab::Graphics)) {
            optionsTab_ = t;
            optionsScroll_ = 0;
            optionsListH_ = 0;
            open(MenuPage::Options);
            ui_.resetFocus(t);
            return res;
        }
    }
    static const char* const kNames[] = {"Original", "Enhanced", "3D", "3D Classic", "Custom"};
    constexpr int kTabs = 5, kCustomTab = static_cast<int>(GP::Custom);
    static_assert(static_cast<int>(GP::Custom) == kTabs - 1, "the tabs follow Settings::GraphicsPreset");
    auto is3dTab = [](int t) { return Settings::isThreeDPreset(static_cast<GP>(t)); };
    const GP active = settings_.activePreset();
    // 3D needs an installed OpenD2K 3D art pack: without one its tab only explains that (no preset applied).
    const bool can3d = Settings::modelPackInstalled();
    // Tabs: big enough to tap (24 page px = 48+ points on an iPad).
    {
        const float tx = px + 8, tw = pw - 16, th = 24, tgap = 6;
        const float each = (tw - (kTabs - 1) * tgap) / kTabs;
        for (int i = 0; i < kTabs; ++i) {
            const SDL_FRect r = st_.r(tx + i * (each + tgap), 63 + dy, each, th);
            Ui::BoldScope bold(ui_, i == graphicsTab_);
            const ButtonStyle style = i == graphicsTab_ ? ButtonStyle::Primary : is3dTab(i) && !can3d ? ButtonStyle::Subtle : ButtonStyle::Normal;
            if (ui_.button(r, tr(kNames[i]), style)) {
                graphicsTab_ = i;
                graphicsScroll_ = 0;
                if (i == static_cast<int>(GP::ThreeDClassic)) settings_.refreshPs1Models();
                classicPickFailed_ = false;
                if (i < kCustomTab && (!is3dTab(i) || can3d)) settings_.applyPreset(static_cast<GP>(i));  // one tap applies the preset (the look only)
            }
            if (static_cast<int>(active) == i)  // the preset in use
                ui_.fill(st_.r(tx + i * (each + tgap) + 10, 63 + dy + th + 1.5f, each - 20, 2), theme::kAccent);
        }
    }
    const bool custom = graphicsTab_ == kCustomTab;
    const bool tab3d = is3dTab(graphicsTab_);
    const bool classic = graphicsTab_ == static_cast<int>(GP::ThreeDClassic);
    // Custom: the rows on the left, the preview column (now / with the row pointed at) on the right.
    const float x = px + 16, w = custom ? 352 : pw - 32, h = 20, gap = 1;
    const float bodyTs = ui_.textScale * 0.85f;  // running text of the preset tabs
    OptionListLayout layout{[&](float yy, float hh) { return st_.r(x, yy, w, hh); }, h, gap, 18, {}};
    layout.hudEditor = &hudEditor_;
    layout.getArtPack = [this] { openArtPackFrom("graphics"); };  // the Custom tab's "Art" header
    const SDL_FRect view = st_.r(px + 4, 94 + dy, custom ? 368 : pw - 14, ph - 41 - dy);
    const float pvW = 256, pvH = 160;  // preset preview (16:10 like the rendered frame)
    const float promptH = tab3d && artPackPromptWanted() ? kArtPackPromptH : 0;  // "download the 3D art pack?"
    // (Custom: the height the rows took when last drawn - the estimate fell behind as rows were added.)
    const float cardH = classic ? std::max(pvH, classicCardH_) : pvH;
    const float contentH = custom ? std::max(graphicsOptionListHeight(layout, settings_), graphicsListH_)
                                  : cardH + 10 + promptH + layout.headerH + (kDisplayOptionRows + stereoRowCount(settings_)) * (h + gap);
    const float y0 = (ui_.beginScroll(view, graphicsScroll_, (contentH + 6) * st_.s, std::max(4.f, 5 * st_.s)) - st_.y) / st_.s + 3;
    float y = y0;
    PictureProbe probe;
    if (custom) {
        graphicsListH_ = graphicsOptionList(ui_, settings_, layout, y, window_, &probe);
    } else {
        // Preview: the curated scene rendered from the game data with this preset (preset_previews.hpp).
        const SDL_FRect pv = st_.r(x, y + 2, pvW, pvH);
        GraphicsPreviews::Picture pic;
        if (previews_) pic = previews_->preset(graphicsTab_, settings_);
        else pic.unavailable = true;
        static const char* const kBadge[] = {"1998", "2D", "3D", "3D"};
        const bool needsPack = tab3d && !can3d && pic.unavailable && previews_ && hasData();
        drawPreviewCard(ui_, pv, pic, kBadge[graphicsTab_],
                        needsPack ? tr("Needs the 3D art pack (a model pack)") : nullptr, bodyTs);
        // The look in one line, then its main values.
        static const char* const kLine[] = {
            "Exactly the look of 1998: pixel-exact sprites and tiles, the original sidebar, shroud and effects.",
            "Our best 2D: designed terrain, modern effects, soft shroud and the modern panel. Tab shows the 1998 view.",
            "A 2.5D battlefield: designed 3D terrain with sun shadows, modern effects and the modern panel.",
            "The original 1998 tiles on the 3D battlefield: 3D models, sun shadows, modern effects and the modern panel."};
        const float tx = x + pvW + 12, tw = w - pvW - 12;
        float ty = y + 2;
        {
            Ui::BoldScope bold(ui_);
            const SDL_FRect tr0 = st_.r(tx, ty, tw, 0);
            ui_.text(tr(kNames[graphicsTab_]), tr0.x, tr0.y, theme::kTitle, ui_.textScale + 0.5f);
            ty += ui_.textHeight(ui_.textScale + 0.5f) / st_.s + 4;
        }
        // Keep the status clear of the disc hint even with large text or a translated error on a phone.
        if (classic && can3d && static_cast<int>(active) == graphicsTab_) {
            const SDL_FRect a = st_.r(tx, y + 4, tw, 0);
            ui_.text(tr("Active"), a.x + a.w, a.y, Colour{150, 220, 120, 255}, bodyTs, Align::Right);
        }
        ty += ui_.wrapped(tr(kLine[graphicsTab_]), st_.r(tx, ty, tw, classic ? 160 : 70), theme::kText, bodyTs) / st_.s + 6;
        std::string details;
        auto add = [&](const char* label, const std::string& value) {
            details += (details.empty() ? "" : "\n") + std::string(tr(label)) + ": " + value;
        };
        if (graphicsTab_ == 0) {
            add("Interface", tr("Original"));
        } else if (classic) {
            add("3D models", tr(settings_.ps1ModelsReady ? "PS1 (disc)" : "New (art pack)"));
        } else {
            add("Terrain", tr(tab3d ? (settings_.terrain3d == Settings::Terrain3D::Designed ? "Designed"
                                                    : settings_.terrain3d == Settings::Terrain3D::Faithful ? "Faithful"
                                                    : "Original tiles")
                                                 : (settings_.terrain2d == Settings::Terrain2D::Designed ? "Designed"
                                                    : settings_.terrain2d == Settings::Terrain2D::Faithful ? "Faithful"
                                                    : settings_.terrain2d == Settings::Terrain2D::Original ? "Original tiles" : "Upscaled")));
            if (!tab3d)
                add("Art", settings_.artPack != "original" ? settings_.artPack
                           : artPackInstalled()            ? std::string(tr("Original"))
                                                           : std::string(tr("Original sprites (no art pack)")));
            else if (can3d) add("Art", render::ArtPack::threeDPack(settings_.modelPack));  // 3D: the objects' art
            if (tab3d) {
                static const char* const kModels[] = {"New (art pack)", "PS1"};
                add("3D models", tr(kModels[std::clamp(static_cast<int>(settings_.models3d), 0, 1)]));
            }
        }
        ty += ui_.wrapped(details, st_.r(tx, ty, tw, 60), theme::kDim, bodyTs) / st_.s + 6;
        if (classic) {
            // The desktop reads in place. Phones and tablets use Documents, Apple TV the Wi-Fi receiver.
            const char* label = settings_.ps1ModelsReady ? tr("Change PS1 disc...") : tr("Import PS1 disc...");
            const float bh = phoneUi() ? std::max(23.f, 48 * dp() / st_.s) : 23.f;
            if (ui_.button(st_.r(tx, ty, tw, bh), label, ButtonStyle::Normal, settings_.ps1Override.empty())) {
                beginModelImport();
            }
            ty += bh + 4;
            const bool failed = classicPickFailed_ || (!settings_.ps1ModelsReady && !settings_.ps1ModelImage().empty());
            const char* hint = failed ? tr("Could not read PS1 models. Choose a valid .cue or .bin file.")
                              : settings_.ps1ModelsReady ? tr("PS1 models use a fixed camera.")
                              : tr("Use your own PS1 disc image (.cue or .bin).");
            ty += ui_.wrapped(hint, st_.r(tx, ty, tw, 120), failed ? theme::kBad : theme::kDim, bodyTs) / st_.s;
            if (!can3d)
                ty += ui_.wrapped(tr(Settings::kNeeds3dPackNote), st_.r(tx, ty + 2, tw, 90), theme::kBad, bodyTs) / st_.s + 2;
            classicCardH_ = std::max(pvH, ty - y);
        }
        if (graphicsTab_ == static_cast<int>(GP::ThreeD) && can3d) {
            // The colours of 3D (Reimagined): vivid (default) or the optional Realistic grade (not part of the
            // preset, so switching it keeps the preset; also in Custom and the in-game options).
            ui_.toggle(st_.r(tx, ty, std::min(tw, 240.f), 20), tr("Realistic grade"), settings_.naturalGrade);
            ty += 24;
        }
        if (graphicsTab_ == 0 && static_cast<int>(active) == 0 && !settings_.all1998()) {
            // The look alone does not make it the game of 1998: the rules and the controls have their own presets.
            const std::string label = tr("1998 rules and controls too");
            const float bw = std::min(tw, 240.f), need = ui_.textWidth(label, ui_.textScale), room = (bw - 8) * st_.s;
            if (ui_.button(st_.r(tx, ty, bw, 22), label, ButtonStyle::Primary, true, need > room ? room / need : 1.f))
                settings_.applyAll(GP::Original);
        }
        if (graphicsTab_ == 1 && !artPackInstalled()) {
            // Enhanced without the redesign pack: never silently "original art" - offer it.
            const auto ds = ArtPackDownloader::instance().status();
            const bool busy = ds.state == ArtPackDownloader::State::Downloading || ds.state == ArtPackDownloader::State::Verifying ||
                              ds.state == ArtPackDownloader::State::Installing;
            if (ui_.button(st_.r(tx, ty, std::min(tw, 170.f), 20), busy ? artPackRowLabel() : std::string(tr("Get the art pack")),
                           ButtonStyle::Primary))
                openArtPackFrom("graphics");
        }
        if (classic) {
            y += classicCardH_ - pvH;
        } else if (tab3d && !can3d) {
            const SDL_FRect a = st_.r(tx, y + pvH + 2, tw, 0);
            ui_.wrapped(tr(Settings::kNeeds3dPackNote), SDL_FRect{a.x, a.y - 2 * ui_.textHeight(ui_.textScale), a.w,
                        2 * ui_.textHeight(ui_.textScale)}, theme::kBad, ui_.textScale);
        } else if (static_cast<int>(active) == graphicsTab_) {
            const SDL_FRect a = st_.r(tx, y + pvH + 2, 0, 0);
            if (st_.r(tx, ty, 0, 0).y <= a.y - ui_.textHeight(ui_.textScale))
                ui_.text(tr("Active"), a.x, a.y - ui_.textHeight(ui_.textScale), Colour{150, 220, 120, 255}, ui_.textScale);
            else  // (larger text fills the card: beside the title, as on the 3D Classic card)
                ui_.text(tr("Active"), st_.r(tx + tw, 0, 0, 0).x, st_.r(0, y + 4, 0, 0).y, Colour{150, 220, 120, 255}, ui_.textScale, Align::Right);
        }
        y += pvH + 10;
        if (promptH > 0) y += artPackPrompt(x, y, w);
        y += [&] {
            // Display: not part of a preset, shown under every tab.
            const SDL_FRect r = layout.rect(y, layout.headerH);
            const float ts = ui_.textScale;
            const float hy = r.y + r.h - ui_.textHeight(ts) - 3;
            ui_.text(tr("Display"), r.x + 4, hy, theme::kAccent, ts);
            ui_.text(tr("Not part of a preset"), r.x + r.w - 4, hy, theme::kDim, ts, Align::Right);
            ui_.fill(SDL_FRect{r.x, r.y + r.h - 1, r.w, 1}, Colour{150, 102, 52, 140});
            return layout.headerH + layout.gap;
        }();
        y += displayOptionList(ui_, settings_, layout, y, window_);
    }
    ui_.endScroll();
    if (custom && previews_) {
        if (!forcedProbe_.empty()) probe.option = static_cast<PictureOption>(std::atoi(forcedProbe_.c_str()));  // screenshots
        customPreviewColumn(ui_, *previews_, settings_, probe, st_.r(px + 380, 96 + dy, pw - 392, 272 - dy), bodyTs);
    }
    // After the presets: the common Custom comparisons in the background (once per setup).
    if (previews_) prefetchPreviews(*previews_, settings_);
    if (ui_.button(st_.optionsBack(), tr("Back")) || ui_.takeBack()) open(MenuPage::Options);
    return res;
}

void Menu::requestFolder() {
    {
        std::lock_guard lock(folderMutex_);
        if (folderPending_) return;
        folderPending_ = true;
    }
    auto cb = [](void* user, const char* const* list, int) {
        Menu* self = static_cast<Menu*>(user);
        std::lock_guard lock(self->folderMutex_);
        self->folderPending_ = false;
        if (list && list[0]) {
            self->pickedFolder_ = list[0];
            self->folderPicked_ = true;
        } else if (!list) {
            SDL_Log("Folder dialog failed: %s", SDL_GetError());
        }
    };
    SDL_ShowOpenFolderDialog(cb, this, window_, nullptr, false);
}

void Menu::requestInstaller() {
    {
        std::lock_guard lock(folderMutex_);
        if (folderPending_) return;
        folderPending_ = true;
    }
    auto cb = [](void* user, const char* const* list, int) {
        Menu* self = static_cast<Menu*>(user);
        std::lock_guard lock(self->folderMutex_);
        self->folderPending_ = false;
        if (list && list[0]) {
            self->pickedInstaller_ = list[0];
            self->installerPicked_ = true;
        } else if (!list) {
            SDL_Log("File dialog failed: %s", SDL_GetError());
        }
    };
    folderFilters_[0] = {tr("Gruntmods installer (*.exe)"), "exe"};
    // Android maps filters to MIME types; an .exe's type varies by provider, so no filter there.
    SDL_ShowOpenFileDialog(cb, this, window_, kAndroid ? nullptr : folderFilters_, kAndroid ? 0 : 1, nullptr, false);
}

void Menu::requestCd() {
    {
        std::lock_guard lock(folderMutex_);
        if (folderPending_) return;
        folderPending_ = true;
    }
    auto cb = [](void* user, const char* const* list, int) {
        Menu* self = static_cast<Menu*>(user);
        std::lock_guard lock(self->folderMutex_);
        self->folderPending_ = false;
        if (list && list[0]) {
            self->pickedInstaller_ = list[0];
            self->pickedIsCd_ = true;
            self->installerPicked_ = true;
        } else if (!list) {
            SDL_Log("File dialog failed: %s", SDL_GetError());
        }
    };
    // A CD image, or SETUP.EXE / AUTORUN.EXE on a mounted CD (its folder is the CD).
    folderFilters_[0] = {tr("Dune 2000 CD image (*.iso, *.cue, *.bin)"), "iso;cue;bin;img"};
    folderFilters_[1] = {tr("SETUP.EXE on the CD"), "exe"};
    SDL_ShowOpenFileDialog(cb, this, window_, kAndroid ? nullptr : folderFilters_, kAndroid ? 0 : 2, nullptr, false);
}

void Menu::requestTranslation() {
    {
        std::lock_guard lock(folderMutex_);
        if (folderPending_) return;
        folderPending_ = true;
    }
    auto cb = [](void* user, const char* const* list, int) {
        Menu* self = static_cast<Menu*>(user);
        std::lock_guard lock(self->folderMutex_);
        self->folderPending_ = false;
        if (list && list[0]) {
            self->pickedTranslation_ = list[0];
            self->translationPicked_ = true;
        } else if (!list) {
            SDL_Log("Folder dialog failed: %s", SDL_GetError());
        }
    };
    SDL_ShowOpenFolderDialog(cb, this, window_, nullptr, false);
}

void Menu::beginModelImport() {
    classicPickFailed_ = false;
    if constexpr (kDevicePlatform) {
        classicImport_ = true;
        dataDirScroll_ = dataDirContentH_ = 0;
        docScanAt_ = 0;
        open(kTVOS || SDL_IsTV() ? MenuPage::WifiReceive : MenuPage::DataDir);
    } else requestPs1Image();
}

void Menu::acceptPs1Image() {
    if (ps1Picked_) {
        ps1Picked_ = false;
        if (page_ == MenuPage::Graphics || classicImport_ || (page_ == MenuPage::Setup && guide_.choosingModels())) {
            classicPickFailed_ = !settings_.setPs1Image(pickedPs1_, true);
            if (!classicPickFailed_) {
                wantSave = true;
                cutscenesAt_ = 0;
            }
            return;
        }
        const std::string why = Movies::checkPs1Image(pickedPs1_);
        if (why.empty()) {
            settings_.setPs1Image(pickedPs1_);
            dataDirError.clear();
            importInfo_ = {.key = ps1DiscIsRussian(pickedPs1_) ? "Russian PS1 disc image set: voices and cutscenes for \"Russian (PS1)\""
                                                               : "PS1 disc image set: its movies fill in for missing PC cutscenes"};
        } else {
            dataDirError = why;
        }
    }
}

void Menu::requestPs1Image() {
    {
        std::lock_guard lock(folderMutex_);
        if (folderPending_) return;
        folderPending_ = true;
    }
    auto cb = [](void* user, const char* const* list, int) {
        Menu* self = static_cast<Menu*>(user);
        std::lock_guard lock(self->folderMutex_);
        self->folderPending_ = false;
        if (list && list[0]) {
            self->pickedPs1_ = list[0];
            self->ps1Picked_ = true;
        } else if (!list) {
            SDL_Log("File dialog failed: %s", SDL_GetError());
        }
    };
    folderFilters_[0] = {tr("PS1 disc image (*.cue, *.bin)"), "cue;bin"};
    SDL_ShowOpenFileDialog(cb, this, window_, folderFilters_, 1, nullptr, false);
}

void Menu::refreshDocuments() {
    const Uint64 now = SDL_GetTicks();
    if (docScanAt_ == 0 || now - docScanAt_ > 2000) {
        docScan_ = scanDocuments();
        docScanAt_ = now;
    }
}

void Menu::documentDiscs(float& y, float cx, float wide, float s, float bh) {
    for (const std::string& f : docScan_.ps1Images) {
        const bool current = f == settings_.ps1Image && settings_.ps1ModelsReady;
        if (current && !classicImport_) continue;
        const std::string file = std::filesystem::path(f).filename().string();
        const std::string label = std::string(tr(current ? "Active" : "Use PS1 disc image")) + " " + uiUtf8(file);
        if (ui_.button({cx - wide / 2, y, wide, bh}, ui_.ellipsize(label, wide - 16, s), ButtonStyle::Normal, !current)) {
            pickedPs1_ = f;
            ps1Picked_ = true;
        }
        y += bh + 6 * s;
    }
}

// iPad: how to get the data in (Files app / Finder file sharing) and one button per usable item
// found in the app's Documents: a game folder, an installer (unpacked like a chosen .exe), a PS1
// disc image. The scan repeats every 2 s, so files copied while the page is open show up.
void Menu::documentsSection(float& y, float cx, float w, float s, float bw, float bh) {
    refreshDocuments();
    static const char* const kIosLines[] = {"OpenD2K plays with the data files of your own copy of Dune 2000.",
                                            "Copy your Dune 2000 installer (.exe) or a \"Dune 2000\" game folder",
                                            "into this app's folder: Files app > On My iPad > OpenD2K,",
                                            "or from a Mac: Finder > your iPad > Files > OpenD2K (drag the file onto it).",
                                            "Cutscenes: a cutscene installer (.exe), .VQA files or a PS1 disc (.cue + .bin).",
                                            "Original CD (if you own it): copy its .iso image here."};
    // Android: Android/data/<app> is hidden from most file managers (11+), so the main way in is the
    // system file picker (the installer, e.g. from Downloads); a computer can still copy into the folder.
    static const char* const kAndroidLines[] = {"OpenD2K plays with the data files of your own copy of Dune 2000.",
                                                "Put your Dune 2000 installer (.exe) on this device (e.g. Downloads)",
                                                "and choose it below: it is unpacked once.",
                                                "Or copy a \"Dune 2000\" game folder from a computer (USB) into",
                                                "Android/data/com.opend2k.app/files."};
    const auto& lines = kAndroid ? std::vector<const char*>(std::begin(kAndroidLines), std::end(kAndroidLines))
                                 : std::vector<const char*>(std::begin(kIosLines), std::end(kIosLines));
    for (const char* l : lines) {
        std::string line = tr(l);
        if (kIOS && isPhoneDevice())  // the Files app / Finder name the device: "On My iPhone", "your iPhone"
            for (std::size_t at = line.find("iPad"); at != std::string::npos; at = line.find("iPad", at + 6)) line.replace(at, 4, "iPhone");
        ui_.text(ui_.ellipsize(line, w - 40.f, s), cx, y, theme::kText, s, Align::Centre);
        y += ui_.textHeight(s) + 6 * s;
    }
    if constexpr (kAndroid) {
        y += 4 * s;
        if (ui_.button({cx - bw / 2, y, bw, bh}, tr("Choose installer (.exe)..."), ButtonStyle::Primary)) requestInstaller();
        y += bh + 8 * s;
        if (ui_.button({cx - bw / 2, y, bw, bh}, tr("Original CD / ISO..."))) requestCd();  // if you own the CD: its .iso
        y += bh + 8 * s;
    }
    y += 6 * s;
    {  // What the app has: game data, cutscenes (any source: VQA files, the PS1 disc).
        const std::size_t found = hasData() ? std::size_t(cutsceneCount().first) : 0;
        const std::string gameLine = std::string(tr("Game data:")) + " " + (hasData() ? tr("found") : tr("missing"));
        const std::string movieLine =
            std::string(tr("Cutscenes:")) + " " +
            (!hasData() ? std::string("-")
                        : found ? trf("%d of %d", int(found), int(Movies::gallery().size())) : std::string(tr("none")));
        const float gw = ui_.textWidth(gameLine, s), mw = ui_.textWidth(movieLine, s), gap = 40 * s;
        const float x0 = cx - (gw + gap + mw) / 2;
        ui_.text(gameLine, x0, y, hasData() ? Colour{150, 220, 120, 255} : theme::kBad, s);
        ui_.text(movieLine, x0 + gw + gap, y, found ? Colour{150, 220, 120, 255} : hasData() ? theme::kAccent : theme::kDim, s);
        y += ui_.textHeight(s) + 6 * s;
        if (hasData() && !found) {
            ui_.text(ui_.ellipsize(tr("No cutscenes yet: add a cutscene installer (.exe), .VQA files or a PS1 disc image."), w - 40.f, s),
                     cx, y, theme::kDim, s, Align::Centre);
            y += ui_.textHeight(s) + 6 * s;
        }
    }
    y += 6 * s;
    namespace fs = std::filesystem;
    auto name = [](const std::string& p) {
        fs::path f(p);
        if (f.filename() == "data") f = f.parent_path();  // ".../Dune 2000/data" -> "Dune 2000"
        return f.filename().string();
    };
    if (docScan_.movieFiles) {
        ui_.text(trf("%d cutscene files (.VQA) in the OpenD2K folder", int(docScan_.movieFiles)), cx, y, theme::kDim, s, Align::Centre);
        y += ui_.textHeight(s) + 6 * s;
    }
    const bool none = docScan_.dataDirs.empty() && docScan_.installers.empty() && docScan_.ps1Images.empty() &&
                      docScan_.cdImages.empty() && !docScan_.movieFiles;
    if (none) {
        ui_.text(tr("Nothing found in the OpenD2K folder yet (checked every few seconds)."), cx, y, theme::kAccent, s, Align::Centre);
        y += ui_.textHeight(s) + 8 * s;
        return;
    }
    const float wide = std::min(w - 40.f, bw * 2 + 16 * s);
    std::lock_guard lock(folderMutex_);
    for (const std::string& d : docScan_.dataDirs) {
        if (d == dataDir_) continue;
        if (ui_.button({cx - wide / 2, y, wide, bh}, ui_.ellipsize(std::string(tr("Use game folder")) + " \"" + name(d) + "\"", wide - 16, s),
                       ButtonStyle::Primary)) {
            pickedFolder_ = d;
            folderPicked_ = true;
        }
        y += bh + 6 * s;
    }
    for (const std::string& f : docScan_.installers) {
        const std::string verb = isCutsceneInstallerName(f) ? tr("Add cutscenes from") : tr("Unpack");
        if (ui_.button({cx - wide / 2, y, wide, bh}, ui_.ellipsize(verb + " " + name(f), wide - 16, s), ButtonStyle::Primary)) {
            pickedInstaller_ = f;
            installerPicked_ = true;
        }
        y += bh + 6 * s;
    }
    for (const std::string& f : docScan_.cdImages) {  // the original CD: an .iso, or the CD's files in a folder
        if (ui_.button({cx - wide / 2, y, wide, bh}, ui_.ellipsize(std::string(tr("Unpack the original CD")) + " " + name(f), wide - 16, s),
                       ButtonStyle::Primary)) {
            pickedInstaller_ = f;
            pickedIsCd_ = true;
            installerPicked_ = true;
        }
        y += bh + 6 * s;
    }
    documentDiscs(y, cx, wide, s, bh);
}

void Menu::startPickedImport() {
    if (!installerPicked_) return;
    installerPicked_ = false;
    dataDirError.clear();
    importInfo_ = {};
    import_ = std::make_unique<InstallerImportTask>(pickedInstaller_, dataDir_, gameDataRoot, pickedIsCd_);
    pickedIsCd_ = false;
}

std::string Menu::dataDirErrorText() const { return trMessage(dataDirError); }

std::string Menu::importInfoText() const {
    if (importInfo_.moviesDir.empty()) return tr(importInfo_.key);
    return trs(trf("Added %d cutscene files to %%s", int(importInfo_.files)).c_str(), importInfo_.moviesDir);
}

// The import's failure on the data-folder page: damaged / incomplete / wrong file get a friendly line (+ the file size),
// the technical text goes to the log.
void Menu::showImportError(const ImportResult& r) {
    using nsis_kind = formats::nsis::ErrorKind;
    dataDirNoteBytes = 0;
    switch (r.cancelled ? nsis_kind::None : r.errorKind) {
        case nsis_kind::Corrupt:
        case nsis_kind::Truncated:
            SDL_Log("Installer problem (%s): %s", r.errorKind == nsis_kind::Corrupt ? "corrupt" : "truncated", r.error.c_str());
            dataDirError = "The installer file looks damaged or incomplete. Please download it again.";  // translated when drawn
            dataDirNoteBytes = r.installerBytes;
            break;
        case nsis_kind::NotAnInstaller:
            SDL_Log("Installer problem (not an NSIS installer): %s", r.error.c_str());
            dataDirError = "This file is not the Dune 2000 Gruntmods Edition installer.";
            dataDirNoteBytes = r.installerBytes;
            break;
        default: dataDirError = r.error; break;
    }
    dataDirNoteFor = dataDirError;
}

void Menu::pollImport(MenuResult& res) {
    if (!import_ || !import_->finished()) return;
    const ImportResult r = import_->result();
    import_.reset();
    importCancelled_ = false;
    cutscenesAt_ = 0;  // count again
    if (!r.ok) {
        showImportError(r);
    } else if (r.moviesOnly) {
        dataDirError.clear();
        importInfo_ = {.moviesDir = r.moviesDir, .files = r.files};
    } else {
        dataDirError.clear();
        importInfo_ = {};
        SDL_Log("Game data %s: %s", r.reused ? "reused" : "unpacked", r.dataDir.c_str());
        res.kind = MenuResult::DataDirChosen;
        res.dataDir = r.dataDir;
    }
}

std::pair<int, int> Menu::cutsceneCount() {
    const int total = int(Movies::gallery().size());
    if (previewCutscenes_ >= 0) return {std::min(previewCutscenes_, total), total};
    const Uint64 now = SDL_GetTicks();
    if (cutscenesAt_ == 0 || now - cutscenesAt_ > 2000) {
        cutscenesFound_ = 0;
        if (hasData() && movies_)
            for (const auto& e : Movies::gallery()) cutscenesFound_ += movies_->available(e.name, e.house);
        cutscenesAt_ = now;
    }
    return {cutscenesFound_, total};
}

// Data-folder page: choose the game folder, or build one from the Gruntmods installer (with a
// progress view while it unpacks on a worker thread).
MenuResult Menu::pageDataDir() {
    MenuResult res;
    // Apple TV / Android TV without game data: no file manager, so the Wi-Fi page is the way in - open it by itself
    // once (Back returns here; its button below opens it again).
    if (!hasData() && !wifiAutoShown_ && !import_ && !previewImport_ && (kTVOS || SDL_IsTV())) {
        wifiAutoShown_ = true;
        open(MenuPage::WifiReceive);
        return res;
    }
    int w = 0, h = 0;
    d2k::platform::currentRenderOutputSize(r_, &w, &h);
    backdrop(render::Texture{}, 0);
    // No game data means no FONT.FNT: the Ui falls back to SDL's built-in 8x8 font.
    float s = std::max(1.0f, std::floor(std::min(w / 640.0f, h / 400.0f)));
    if (phoneUi()) s = std::max(s, std::round(13 * dp() / 12.5f * 2) / 2);  // ~13 sp text on a phone
    ui_.textScale = s;
    const float cx = w / 2.0f;
    const bool phone = phoneUi();
    // The whole page is a scroll area: it scrolls only when its content (last frame's height) is taller than the window.
    // A guard closes the area and records the height on every return below.
    const float barW = std::max(4.f, 5 * s);
    // (The view starts 4 px in: beginScroll clips 3 px left of it for focus rings, and a clip rectangle with a negative x
    // made the GPU renderer drop the whole page.)
    const float top = ui_.beginScroll({4, 0, float(w) - barW - 8, float(h)}, dataDirScroll_, std::max(float(h), dataDirContentH_), barW);
    float y = top + h * (hasData() || phone || !kDevicePlatform ? 0.06f : 0.16f);  // desktop: room for the Downloads row
    struct EndScroll {
        Ui& ui;
        const float& y;
        float top, pad;
        float& outH;
        ~EndScroll() {
            outH = y - top + pad;
            ui.endScroll();
        }
    } endScroll{ui_, y, top, 16 * s, dataDirContentH_};
    const float titleS = phone ? 2.5f * s : 4 * s;
    ui_.text(classicImport_ ? tr("PS1 models") : "DUNE 2000", cx, y, theme::kTitle, titleS, Align::Centre);
    const float titleY = y;
    y += ui_.textHeight(titleS) + (phone ? 6 : 18) * s;
    float bw = 280 * s, bh = 18 * s + 8;
    if (phoneUi()) {  // >= 48 dp buttons
        bh = std::max(bh, std::round(48 * dp()));
        bw = std::min(float(w) * (phoneText() ? 0.47f : 0.6f), std::max(bw, std::round(320 * dp())));
    }

    // From Classic, show only the player's discs. Return directly to the preview on success.
    if (classicImport_) {
        refreshDocuments();
        const float wide = std::min(w - 40.f, 2 * bw + 16 * s);
        auto line = [&](const std::string& text, Colour colour) {
            y += ui_.wrapped(text, {cx - wide / 2, y, wide, 120 * s}, colour, s) + 8 * s;
        };
        if constexpr (kAndroid) {
            line(std::string(tr("Use your own PS1 disc image (.cue or .bin).")) + " Android/data/com.opend2k.app/files", theme::kText);
        } else {
            std::string tip = tr("Copy your PS1 .cue and .bin files to Files > On My iPad > OpenD2K.");
            if (const auto i = tip.find("iPad"); i != std::string::npos && isPhoneDevice()) tip.replace(i, 4, "iPhone");
            line(tip, theme::kText);
        }
        if (docScan_.ps1Images.empty())
            line(tr("Nothing found in the OpenD2K folder yet (checked every few seconds)."), theme::kDim);
        {
            std::lock_guard lock(folderMutex_);
            documentDiscs(y, cx, wide, s, bh);
            if (ps1Picked_) {
                acceptPs1Image();
                if (!classicPickFailed_) {
                    open(MenuPage::Graphics);
                    return res;
                }
            }
        }
        if (classicPickFailed_) line(tr("Could not read PS1 models. Choose a valid .cue or .bin file."), theme::kBad);
        if (!settings_.ps1Image.empty()) {
            if (ui_.button({cx - wide / 2, y, wide, bh}, tr("No PS1 disc image"))) {
                settings_.setPs1Image({});
                wantSave = true;
                cutscenesAt_ = 0;
                open(MenuPage::Graphics);
                return res;
            }
            y += bh + 6 * s;
        }
        const float half = (wide - 16 * s) / 2;
        if (ui_.button({cx - wide / 2, y, half, bh}, tr("Receive files over Wi-Fi"))) open(MenuPage::WifiReceive);
        else if (ui_.button({cx + 8 * s, y, half, bh}, tr("Back")) || ui_.takeBack()) open(MenuPage::Graphics);
        y += bh;
        return res;
    }

    if (import_ || previewImport_) {
        const bool preview = !import_;
        const std::string name = preview ? "Dune 2000 Gruntmods Edition 1.6.7.exe"
                                         : std::filesystem::path(import_->installer()).filename().string();
        const float frac = preview ? 0.42f : import_->fraction();
        const std::size_t done = preview ? 6123 : import_->filesDone(), total = preview ? 14003 : import_->filesTotal();
        const std::string cur = preview ? "Dune 2000/data/GAMESFX/S06V1-07.aud" : import_->currentFile();
        ui_.text(trs("Unpacking %s", name), cx, y, theme::kText, s, Align::Centre);
        y += ui_.textHeight(s) + 14 * s;
        const SDL_FRect bar{cx - 220 * s, y, 440 * s, 14 * s};
        ui_.fill(bar, Colour{0, 0, 0, 160});
        ui_.fill({bar.x, bar.y, bar.w * std::clamp(frac, 0.f, 1.f), bar.h}, theme::kAccent);
        ui_.outline(bar, theme::kEdge);
        y += bar.h + 10 * s;
        ui_.text(trf("%d%%   %d / %d files", int(frac * 100 + 0.5f), int(done), int(total)),
                 cx, y, theme::kDim, s, Align::Centre);
        y += ui_.textHeight(s) + 6 * s;
        ui_.text(ui_.ellipsize(cur, w - 80.f, s), cx, y, theme::kDim, s, Align::Centre);
        y += ui_.textHeight(s) + 20 * s;
        const bool cancelling = import_ && importCancelled_;
        if (ui_.button({cx - bw / 2, y, bw, bh}, cancelling ? tr("Cancelling...") : tr("Cancel"), ButtonStyle::Normal, !cancelling) ||
            ui_.takeBack()) {
            if (import_) {
                import_->cancel();
                importCancelled_ = true;
            }
        }
        pollImport(res);
        return res;
    }

    if (!hasData()) {
        namespace lang = formats::lang;
        const auto& sources = languageSources();
        std::array<lang::Id, 3> languages{};
        int count = 0;
        if (!sources.plOwnText.empty()) languages[count++] = lang::Id::Polish;
        if (!sources.koOwnText.empty()) languages[count++] = lang::Id::Korean;
        if (!sources.zhOwnText.empty()) languages[count++] = lang::Id::ChineseSimplified;
        if (count) {
            // Reserve enough room on each side for the larger group. On a small screen put
            // all offers in one centred row below the title. The active button returns to English.
            const auto current = languageSelection(settings_).text;
            const float gap = 8 * s;
            const float buttonW = std::min(104 * s, (w - (count + 1) * gap) / count);
            const int left = count / 2;
            const float step = buttonW + gap;
            const bool beside = cx - ui_.textWidth("DUNE 2000", titleS) / 2 >= (count - left) * step + gap;
            for (int i = 0; i < count; ++i) {
                const auto target = current == languages[i] ? lang::Id::English : languages[i];
                float x = cx - (count * step - gap) / 2 + i * step;
                if (beside) x = i < left ? gap + i * step : w - (count - i) * step;
                if (ui_.button({x, beside ? titleY : y, buttonW, bh}, lang::nativeName(target)))
                    settings_.languageText = lang::code(target);
            }
            if (!beside) y += bh + 6 * s;
        }
    }

    if constexpr (kTouchPlatform) {
        documentsSection(y, float(cx), float(w), s, bw, bh);
    } else if constexpr (kTVOS) {
        // Apple TV (docs/tvos.md): no Files app, no file dialogs - the files come over Wi-Fi from a phone or computer
        // (the Wi-Fi page, menu_wifi.cpp); a personal build may carry the data in its bundle.
        const char* lines[] = {"OpenD2K plays with the data files of your own copy of Dune 2000.",
                               "Send them from your phone or computer: choose Receive files over Wi-Fi below.",
                               "Game installer (.exe), original CD image (.iso), cutscenes (.vqa or a PS1 disc) and saved games."};
        for (const char* l : lines) {
            ui_.text(ui_.ellipsize(tr(l), w - 40.f, s), cx, y, theme::kText, s, Align::Centre);
            y += ui_.textHeight(s) + 6 * s;
        }
    } else {
        const char* lines[] = {"This native rebuild plays with the data files of your own copy of Dune 2000.",
                               "Choose the game's \"Dune 2000\" folder (or its \"data\" folder),",
                               "or the Gruntmods Edition installer (.exe): it is unpacked once.",
                               "If you own the original CD: choose Original CD / ISO... (an .iso image or the CD itself)."};
        for (const char* l : lines) {
            if (hasData() && l == lines[3]) continue;  // (room for the rows below; the button says it)
            ui_.text(ui_.ellipsize(tr(l), w - 40.f, s), cx, y, theme::kText, s, Align::Centre);
            y += ui_.textHeight(s) + 6 * s;
        }
    }
    y += 6 * s;
    if (hasData() && !kDevicePlatform) {  // iPad: a sandbox path; documentsSection says "Game data: found"
        // One line (room for the Downloads row below): "Current data folder: <path>".
        ui_.text(ui_.ellipsize(std::string(tr("Current data folder:")) + " " + dataDir_, w - 80.f, s), cx, y, theme::kDim, s,
                 Align::Centre);
        y += ui_.textHeight(s) + 4 * s;
    }
    if (hasData() && formats::installedDataIsCd()) {  // the 1998 CD's data (docs/cd-vs-106.md)
        const char* note = settings_.cdRules != Settings::CdRules::Installed
                               ? "Game data version 1.00 (the 1998 CD), played with the 1.06 rules in skirmish and multiplayer (Options > Game rules)."
                               : "Game data version 1.00 (the 1998 CD), with its own rules: online games need the same version on every machine (Options > Game rules).";
        ui_.text(ui_.ellipsize(tr(note), w - 40.f, s * 0.9f), cx, y, theme::kDim, s * 0.9f, Align::Centre);
        y += ui_.textHeight(s * 0.9f) + 4 * s;
    } else if (!triedDataDirs.empty() && !kDevicePlatform) {  // iPad: the sandbox paths mean nothing to the player
        ui_.text(tr("Looked in:"), cx, y, theme::kDim, s, Align::Centre);
        y += ui_.textHeight(s) + 6 * s;
        for (std::size_t i = 0; i < triedDataDirs.size() && i < 5; ++i) {
            ui_.text(ui_.ellipsize(triedDataDirs[i], w - 80.f, s), cx, y, theme::kDim, s, Align::Centre);
            y += ui_.textHeight(s) + 4 * s;
        }
    }
    {
        std::lock_guard lock(folderMutex_);
        if (folderPicked_) {
            folderPicked_ = false;
            const std::string d = normalizeDataDir(pickedFolder_);
            if (!d.empty()) { dataDirError.clear(); res.kind = MenuResult::DataDirChosen; res.dataDir = d; }
            else if (isCdSource(pickedFolder_)) {  // the original CD (mounted, or its files copied): unpack it
                pickedInstaller_ = pickedFolder_;
                pickedIsCd_ = installerPicked_ = true;
            } else dataDirError = "No Dune 2000 data found in " + pickedFolder_;
        }
        startPickedImport();
        if (translationPicked_) {
            translationPicked_ = false;
            if (formats::lang::scanTranslation(pickedTranslation_).any()) {
                settings_.translationDir = pickedTranslation_;
                dataDirError.clear();
                importInfo_ = {.key = "Translation folder set"};
            } else {
                dataDirError = "No translation text, voices or movies found in " + pickedTranslation_;
            }
        }
        acceptPs1Image();
    }
    y += 14 * s;
    if (!dataDirError.empty()) {
        const bool note = dataDirNoteBytes && dataDirNoteFor == dataDirError;
        ui_.text(ui_.ellipsize(dataDirErrorText(), w - 80.f, s), cx, y, theme::kBad, s, Align::Centre);
        y += ui_.textHeight(s) + (note ? 4 : 10) * s;
        if (note) {
            ui_.text(ui_.ellipsize(trs("File size: %s", formatBytes(dataDirNoteBytes)), w - 80.f, s), cx, y, theme::kDim, s,
                     Align::Centre);
            y += ui_.textHeight(s) + 10 * s;
        }
    } else if (const auto info = importInfoText(); !info.empty()) {
        ui_.text(ui_.ellipsize(info, w - 80.f, s), cx, y, theme::kAccent, s, Align::Centre);
        y += ui_.textHeight(s) + 10 * s;
    }
    if constexpr (!kDevicePlatform) {  // iPad: no file dialogs (documentsSection lists the files)
        // The player's own copy: a game folder, an installer they already have, or the original 1998 CD
        // (platform/cd_import.hpp). No download links (owner 2026-12-06, GitHub #68): OpenD2K reads these formats
        // but does not point to where to get the game. While no data is set up, the Downloads folder is watched
        // for a "Dune 2000 Gruntmods Edition*.exe" and one click unpacks it like "Choose installer".
        if (!hasData()) y += 10 * s;
        const float b3 = (2 * bw - 16 * s) / 3, x3 = cx - bw - 8 * s;
        if (ui_.button({x3, y, b3, bh}, ui_.ellipsize(tr("Choose folder..."), b3 - 12 * s, s), ButtonStyle::Primary))
            requestFolder();
        if (ui_.button({x3 + b3 + 16 * s, y, b3, bh}, ui_.ellipsize(tr("Choose installer (.exe)..."), b3 - 12 * s, s),
                       ButtonStyle::Primary))
            requestInstaller();
        if (ui_.button({x3 + 2 * (b3 + 16 * s), y, b3, bh}, ui_.ellipsize(tr("Original CD / ISO..."), b3 - 12 * s, s)))
            requestCd();
        y += bh + 10 * s;
        if (!hasData() || SDL_getenv("D2K_DOWNLOADS_DIR")) {
            const std::string& found = downloadsWatch_.poll(SDL_GetTicks());
            if (!found.empty()) {
                const std::string name = std::filesystem::path(found).filename().string();
                if (ui_.button({x3, y, 2 * bw + 16 * s, bh}, ui_.ellipsize(trs("Found: %s - Unpack", name), 2 * bw, s),
                               ButtonStyle::Primary)) {
                    std::lock_guard lock(folderMutex_);
                    pickedInstaller_ = found;
                    installerPicked_ = true;
                    startPickedImport();
                }
                y += bh + 10 * s;
            } else if (!downloadsWatch_.dir().empty()) {
                ui_.text(ui_.ellipsize(trs("Watching %s for a Dune 2000 installer...", downloadsWatch_.dir()), w - 80.f, s),
                         cx, y, theme::kDim, s, Align::Centre);
                y += ui_.textHeight(s) + 8 * s;
            }
        }
    }
    if (hasData()) {
        // Cutscenes: PC VQA files, else the PS1 disc's STR movies (platform/movies.hpp).
        const auto [found, total] = cutsceneCount();
        const std::string img = movies_ ? movies_->ps1Image() : std::string();
        const std::string info = trs(trf("Cutscenes found: %d of %d   PS1 disc image: %%s", found, total).c_str(),
                                     img.empty() ? std::string(tr("none")) : img);
        if (!kDevicePlatform || !img.empty()) {  // iPad: the count is in documentsSection's status line
            ui_.text(ui_.ellipsize(info, w - 80.f, s), cx, y, theme::kDim, s, Align::Centre);
            y += ui_.textHeight(s) + 8 * s;
        }
        if (!kDevicePlatform && found < total) {
            // Cutscenes missing: a cutscene installer the player has (the same import as "Choose installer") as the
            // first button of the PS1 row.
            const float b3 = (2 * bw - 16 * s) / 3, x3 = cx - bw - 8 * s;
            if (ui_.button({x3, y, b3, bh}, ui_.ellipsize(tr("Add cutscene installer..."), b3 - 12 * s, s), ButtonStyle::Primary))
                requestInstaller();
            if (ui_.button({x3 + b3 + 16 * s, y, b3, bh}, ui_.ellipsize(tr("PS1 disc image..."), b3 - 12 * s, s))) requestPs1Image();
            if (ui_.button({x3 + 2 * (b3 + 16 * s), y, b3, bh}, ui_.ellipsize(tr("No PS1 disc image"), b3 - 12 * s, s), ButtonStyle::Normal,
                           !settings_.ps1Image.empty()))
                settings_.setPs1Image({});
        } else {
            if (!kDevicePlatform && ui_.button({cx - bw - 8 * s, y, bw, bh}, tr("PS1 disc image..."))) requestPs1Image();
            if (ui_.button({kDevicePlatform ? cx - bw / 2 : cx + 8 * s, y, bw, bh}, tr("No PS1 disc image"), ButtonStyle::Normal,
                           !settings_.ps1Image.empty()))
                settings_.setPs1Image({});
        }
        y += bh + 10 * s;
        // Languages (platform/language.hpp): a Russian PC translation folder (text, fonts, voices,
        // movies; found by itself at <Dune 2000>/../ru-pc) — the Russian PS1 disc is the image above.
        const formats::lang::Translation& t = languageSources().translation;
        std::string tinfo;
        if (t.root.empty()) tinfo = tr("Translation folder: none");
        else {
            tinfo = std::string(tr("Translation folder:")) + " " + t.root +
                    (settings_.translationDir.empty() ? std::string(" ") + tr("(found)") : std::string()) + "  - ";
            std::string parts;
            for (const auto& [have, what] : {std::pair{!t.textDir.empty(), "text"}, std::pair{!t.voicesDir.empty(), "voices"},
                                             std::pair{!t.moviesDir.empty(), "movies"}})
                if (have) parts += (parts.empty() ? "" : ", ") + std::string(tr(what));
            tinfo += t.any() ? parts : std::string(tr("nothing usable"));
        }
        ui_.text(ui_.ellipsize(tinfo, w - 80.f, s), cx, y, theme::kDim, s, Align::Centre);
        y += ui_.textHeight(s) + 8 * s;
        if constexpr (!kDevicePlatform) {
            if (ui_.button({cx - bw - 8 * s, y, bw, bh}, tr("Translation folder..."))) requestTranslation();
            if (ui_.button({cx + 8 * s, y, bw, bh}, tr("No translation folder"), ButtonStyle::Normal, !settings_.translationDir.empty()))
                settings_.translationDir.clear();
            y += bh + 10 * s;
        }
    }
    if constexpr (!kDevicePlatform) {
        // Where settings.ini, saves/ and imported data live (user_data.hpp prefPath), with a button that shows
        // the folder in Finder / Explorer / the file manager. Touch platforms: a sandbox folder, no button.
        const std::string where = std::string(tr("Settings and saves:")) + " " + userDataFolderForDisplay();
        ui_.text(ui_.ellipsize(where, w - 80.f, s), cx, y, theme::kDim, s, Align::Centre);
        y += ui_.textHeight(s) + 8 * s;
    }
    // The last row. Desktop: Open data folder, Receive files over Wi-Fi, Back. Devices: Receive files over Wi-Fi and
    // Back (phones: stacked; the TV's Wi-Fi button is the main way in, so it is the primary one there).
    const char* wifiLabel = "Receive files over Wi-Fi";
    // "Send to another device" (menu_wifi_send.cpp): its own row above (phones, tablets, desktops; not on a TV).
    // "Copy log" (every platform; on phones and TVs the log's folder cannot be opened) shares that row: Send on the
    // left, Copy log on the right (phones too: no extra row); alone (centred) where Send is not offered.
    {
        const bool send = wifiSendAvailable();
        const bool recent = logCopiedAt_ != 0 && SDL_GetTicks() - logCopiedAt_ < 2500;
        const char* label = !recent ? "Copy log" : logCopyOk_ ? "Log copied" : "No log yet";
        SDL_FRect sendR{cx - bw - 8 * s, y, bw, bh}, copyR{cx + 8 * s, y, bw, bh};
        if (!send) copyR = {cx - bw / 2, y, bw, bh};
        if (send && ui_.button(sendR, ui_.ellipsize(tr("Send to another device"), bw - 12 * s, s))) open(MenuPage::WifiSend);
        if (page_ != MenuPage::DataDir) return res;
        if (ui_.button(copyR, ui_.ellipsize(tr(label), bw - 12 * s, s), ButtonStyle::Normal, !prefPath().empty()))
            copyLogToClipboard();
        y = copyR.y + bh + 8 * s;
    }
    float backX = cx - bw / 2, backW = bw;
    if constexpr (!kDevicePlatform) {
        const float b3 = (2 * bw - 16 * s) / 3, x3 = cx - bw - 8 * s;
        if (ui_.button({x3, y, b3, bh}, ui_.ellipsize(tr("Open data folder"), b3 - 12 * s, s), ButtonStyle::Normal, !prefPath().empty()))
            openUserDataFolder();
        if (ui_.button({x3 + b3 + 16 * s, y, b3, bh}, ui_.ellipsize(tr(wifiLabel), b3 - 12 * s, s))) open(MenuPage::WifiReceive);
        backX = x3 + 2 * (b3 + 16 * s);
        backW = b3;
    } else if (phone) {
        if (ui_.button({cx - bw / 2, y, bw, bh}, tr(wifiLabel), kTVOS || !hasData() ? ButtonStyle::Primary : ButtonStyle::Normal))
            open(MenuPage::WifiReceive);
        y += bh + 8 * s;
    } else {
        if (ui_.button({cx - bw - 8 * s, y, bw, bh}, tr(wifiLabel), kTVOS || SDL_IsTV() ? ButtonStyle::Primary : ButtonStyle::Normal))
            open(MenuPage::WifiReceive);
        backX = cx + 8 * s;
    }
    if (page_ != MenuPage::DataDir) return res;  // the Wi-Fi page was opened
    const bool back = ui_.button({backX, y, backW, bh}, hasData() ? tr("Back") : tr("Quit")) || ui_.takeBack();
    if (back) {
        if (hasData()) open(MenuPage::Options);
        else res.kind = MenuResult::Quit;
    }
    return res;
}

void Menu::copyLogToClipboard() {
    logCopiedAt_ = SDL_GetTicks();
    if (logCopiedAt_ == 0) logCopiedAt_ = 1;
    logCopyOk_ = false;
    std::vector<std::uint8_t> bytes, prev;
    const std::string dir = prefPath();
    if (dir.empty() || !safefs::readAll(safefs::u8(dir + "opend2k.log"), bytes) || bytes.empty()) return;
    (void)safefs::readAll(safefs::u8(dir + "opend2k.prev.log"), prev);  // the run before this one (a crash), if any
    const char* home = SDL_GetUserFolder(SDL_FOLDER_HOME);
    const std::string text = logsTextForSharing(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()),
                                                std::string_view(reinterpret_cast<const char*>(prev.data()), prev.size()),
                                                home ? home : "");
    logCopyOk_ = SDL_SetClipboardText(text.c_str());
    SDL_Log("Copy log: %zu bytes to the clipboard%s", text.size(), logCopyOk_ ? "" : " (failed)");
}

}  // namespace d2k::platform
