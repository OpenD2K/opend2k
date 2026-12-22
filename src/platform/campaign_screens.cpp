#include "platform/campaign_screens.hpp"
#include "formats/mod_layer.hpp"

#include "formats/io.hpp"
#include "formats/language.hpp"
#include "platform/community_menu.hpp"
#include "platform/text_input.hpp"
#include "formats/mission_ini.hpp"
#include "platform/community_menu.hpp"
#include "platform/data_dir.hpp"
#include "platform/ingame_pages.hpp"
#include "platform/movies.hpp"
#include "platform/saves.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace d2k::platform {

namespace {

constexpr double kStepSeconds = 1.0 / 30;  // one CUIManager page update (assumed 30 per second)
const char kHouseLetter[3] = {'A', 'H', 'O'};
const char* const kHouseMenu[3] = {"ATREIDES", "HARKONNEN", "ORDOS"};
const char* const kHouseKey[3] = {"Atreides", "Harkonnen", "Ordos"};
const char kBarColour[3] = {'b', 'r', 'g'};  // CreateScore 0x43d820: u1_b / u1_r / u1_g
const char* const kScoreLogo[3] = {"at_score", "hk_score", "od_score"};
const char* const kPointer[3] = {"ATpoint", "HKpoint", "ORpoint"};
// The Emperor's violet (not original): the hue of the Emperor's COLOURS.BIN ramp (row 3, about 290-300
// degrees). Harkonnen's red pictures (the most saturated of the three) take it at run time.
constexpr float kEmperorHue = 290.0f;
constexpr int kEmperor = game::kEmperorHouse;
const char* houseKey(int h) { return h == kEmperor ? "Emperor" : kHouseKey[std::clamp(h, 0, 2)]; }
const char* const kScoreBoxes[2][3] = {{"ourUnitCasualty", "ourBuildingCasualty", "ourSpiceHarvested"},
                                       {"theirUnitCasualty", "theirBuildingCasualty", "theirSpiceHarvested"}};

std::string upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool startsWith(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

std::string highScorePath() {
    const std::string p = Settings::path();
    if (p.empty()) return {};
    return (std::filesystem::path(p).parent_path() / "highscores.txt").string();
}

std::string progressPath() {
    const std::string p = Settings::path();
    if (p.empty()) return {};
    return (std::filesystem::path(p).parent_path() / "campaign_progress.ini").string();
}

}  // namespace

CampaignScreens::CampaignScreens(SDL_Renderer* r, Ui& ui, Settings& settings)
    : r_(r), ui_(ui), settings_(settings), res_(r) {}

CampaignScreens::~CampaignScreens() {
    if (mapTex_) SDL_DestroyTexture(mapTex_);
    if (editing_) SDL_StopTextInput(SDL_GetRenderWindow(r_));
}

void CampaignScreens::setData(const std::string& dataDir, const Catalog* catalog) {
    dataDir_ = dataDir;
    catalog_ = catalog;
    res_.setData(dataDir, catalog ? &catalog->text : nullptr);
    dialog_.reset();  // rebuilt with the new data on the next Save / Load
    dialogOpen_ = false;
    houseSelBuilt_ = false;
    playPagesBuilt_ = {};
    table_ = {};
    if (dataDir.empty()) return;
    const std::string ui = formats::findGameFile(dataDir, "UI_DATA");
    const std::string path = ui.empty() ? std::string() : formats::findGameFile(ui, "campaign.uib");
    try {
        if (!path.empty()) table_ = game::CampaignTable::parse(formats::readFile(path));
    } catch (const std::exception& e) {
        SDL_Log("campaign.uib: %s", e.what());
    }
    emperorBriefingBuilt_ = false;
    // OpenD2K's Emperor campaign (not original): its territory table from campaigns/emperor/campaign.ini.
    if (const std::string camp = builtinCampaignsDir(); !camp.empty()) {
        const std::string dir = formats::findGameFile(camp, kEmperorCampaignFolder);
        const std::string ini = dir.empty() ? std::string() : formats::findGameFile(dir, "campaign.ini");
        if (!ini.empty()) {
            try {
                const auto bytes = formats::readFile(ini);
                std::string err;
                if (!game::parseEmperorCampaign(std::string(bytes.begin(), bytes.end()), table_, &err))
                    SDL_Log("%s: territory map: %s", ini.c_str(), err.c_str());
            } catch (const std::exception& e) {
                SDL_Log("%s: %s", ini.c_str(), e.what());
            }
        }
    }
    globe_.dirty = true;
}

bool CampaignScreens::parseCampaignMap(const std::string& map, int& house, int& mission) {
    // [AHO]<n>V<v>(.MAP), as CUIManager__LoadMission 0x4752c0 reads it (atoi(name + 1)).
    if (map.size() < 4) return false;
    const char h = static_cast<char>(std::toupper(static_cast<unsigned char>(map[0])));
    const char* p = std::strchr("AHO", h);
    if (!p || !std::isdigit(static_cast<unsigned char>(map[1]))) return false;
    std::size_t i = 1;
    int n = 0;
    while (i < map.size() && std::isdigit(static_cast<unsigned char>(map[i]))) n = n * 10 + (map[i++] - '0');
    if (i >= map.size() || std::toupper(static_cast<unsigned char>(map[i])) != 'V') return false;
    house = static_cast<int>(p - "AHO");
    mission = n;
    return n >= 1 && n <= 9;
}

// ---- entry points ------------------------------------------------------------------------

void CampaignScreens::openHouseSelect() {
    yourHouse_ = -1;
    moviePending_ = false;
    dialogOpen_ = false;
    stack_ = {"HOUSESELECTION"};
    enter();
}

int CampaignScreens::shownHouse(int house) const {
    if (yourHouse_ < 0 || yourHouse_ == house_) return house;
    return house == house_ ? yourHouse_ : house == yourHouse_ ? house_ : house;
}

const MissionInfo* CampaignScreens::emperorMissionInfo(int missionNumber, int* index) const {
    if (!catalog_ || !table_.emperorLoaded || missionNumber < 1 || missionNumber > 9) return nullptr;
    const std::string want = upper(table_.at(kEmperor, missionNumber).mission[0]);
    for (std::size_t i = 0; i < catalog_->custom.size(); ++i) {
        const MissionInfo& m = catalog_->custom[i];
        if (m.builtin != kEmperorCampaignFolder || upper(m.stem) != want) continue;
        if (index) *index = static_cast<int>(i);
        return &m;
    }
    return nullptr;
}

bool CampaignScreens::emperorAvailable() const { return emperorMissionInfo(1) != nullptr; }

int CampaignScreens::emperorMission(const std::string& map) const {
    return game::emperorMissionNumber(table_, std::filesystem::path(map).stem().string());
}

bool CampaignScreens::openEmperor() {
    if (!emperorAvailable()) return false;
    house_ = kEmperor;
    yourHouse_ = -1;
    mission_ = 1;
    noteReached(house_, mission_);
    moviePending_ = false;
    dialogOpen_ = false;
    // Like the houses' "Yes" (playAT.uil): the map unfolds (MVE_UNFOLD -> BackMenuAndJumpTo GLOBE).
    stack_ = {"HOUSESELECTION"};
    if (res_.page(pageFile("MVE_UNFOLD"))) {
        run({"JumpToMenu MVE_UNFOLD"});
    } else {
        stack_.push_back("GLOBE");
        enter();
    }
    return true;
}

void CampaignScreens::openGlobe(int house, int missionNumber, int yourHouse) {
    house_ = house == kEmperor && table_.emperorLoaded ? kEmperor : std::clamp(house, 0, 2);
    setYourHouse(yourHouse);
    mission_ = std::clamp(missionNumber, 1, game::lastGlobeMission(table_, house_));  // (10: the Emperor's final map)
    noteReached(house_, mission_);
    moviePending_ = false;
    dialogOpen_ = false;
    stack_ = {"MAINMENU", "GLOBE"};
    enter();
}

void CampaignScreens::openSaved(const game::SaveMeta& m) {
    settings_.skirmishDifficulty = std::clamp(m.difficulty, 0, 2);  // gDifficultyLevel (LoadGame 0x4418b0)
    openGlobe(m.campaignHouse, m.missionNumber, m.yourHouse);
}

bool CampaignScreens::onGlobe() const { return current() == "GLOBE" && !dialogOpen_ && !moviePending_; }

bool CampaignScreens::saveToSlot(int slot, const std::string& name, std::string& error) {
    if (current() != "GLOBE") {
        error = "not on the territory map";
        return false;
    }
    game::SaveMeta m = campaignSaveMeta(house_, mission_, settings_.skirmishDifficulty, name);
    m.yourHouse = yourHouse_;
    if (!writeSaveSlot(slot, game::writeCampaignSaveFile(m), error)) return false;
    // FUN_00474e20: PlayMentatSound(H_/O_/S_GAMESAVED) after the file is written.
    static const char* const kMentat[3] = {"S_", "H_", "O_"};
    if (house_ != kEmperor) sounds_.push_back({std::string(kMentat[house_]) + "GAMESAVED", true});  // (the Emperor's advisor is silent)
    SDL_Log("Saved the territory map (%s, mission %d) to %s", houseKey(house_), mission_, slotPath(slot).c_str());
    return true;
}

void CampaignScreens::ensureDialog() {
    if (dialog_) return;
    dialog_ = std::make_unique<InGamePages>(r_, ui_, settings_);
    dialog_->setup(dataDir_, catalog_ ? &catalog_->text : nullptr, false, std::string(), std::string());
    dialog_->saveGame = [this](int slot, const std::string& name, std::string& err) { return saveToSlot(slot, name, err); };
}

void CampaignScreens::openDialog(const std::string& menu) {
    ensureDialog();
    dialog_->canSave = !savesDir().empty();
    dialog_->openDialog(menu);
    dialogOpen_ = !dialog_->empty();
}

void CampaignScreens::openScore(const game::ScoreInput& in) {
    score_ = in;
    house_ = in.myHouse == kEmperor && table_.emperorLoaded ? kEmperor : std::clamp(in.myHouse, 0, 2);
    mission_ = in.missionNumber;
    const int last = game::lastGlobeMission(table_, house_);
    noteReached(house_, std::min(mission_, last));
    moviePending_ = false;
    // FUN_004738b0 "SCORE": MAINMENU, then GLOBE (CREDITS after the last mission), then the page.
    // Not original: after E9 the Emperor's final map (MissionNumber 10, every region violet) comes between the
    // score page and the credits, in place of a House's victory movie (drawGlobe sends it on to CREDITS).
    stack_ = {"MAINMENU", mission_ <= last ? "GLOBE" : "CREDITS", "SCORE_SINGLE"};
    enter();
}

void CampaignScreens::openMission(const std::string& name) {
    moviePending_ = false;
    stack_ = {"MAINMENU"};
    run({"LoadMission " + name});
}

bool CampaignScreens::openByName(const std::string& name) {
    persistHighScores = false;
    if (name == "campaign" || name == "house") {
        openHouseSelect();
    } else if (name == "house-confirm") {
        house_ = 0;
        yourHouse_ = -1;
        stack_ = {"HOUSESELECTION", "PLAY_ATREIDES"};
        enter();
    } else if (startsWith(name, "house-confirm-as")) {  // house-confirm-as<h>: "Play as" switched to house h
        house_ = 0;
        setYourHouse(std::atoi(name.c_str() + 16));
        stack_ = {"HOUSESELECTION", "PLAY_ATREIDES"};
        enter();
    } else if (name == "campaign-map-save" || name == "campaign-map-load") {
        openGlobe(0, 3);
        finishGlobe();
        openDialog(name == "campaign-map-save" ? "SAVE" : "LOAD");
    } else if (startsWith(name, "campaign-map")) {
        // campaign-map[-a|-h|-o|-e][N][-as<h>][-reached<R>][-at<U>]: MissionNumber N (default 3); "-as<h>" = the
        // campaign played with house h ("Play as"); "-reached<R>" = the furthest map reached (Prev / Next);
        // "-at<U>" = the map after U page updates of its animation (30 per second) instead of finished.
        const int h = startsWith(name, "campaign-map-h") ? 1 : startsWith(name, "campaign-map-o") ? 2
                      : startsWith(name, "campaign-map-e") ? kEmperor : 0;
        if (h == kEmperor && !table_.emperorLoaded) return false;
        int n = 3;
        if (name.size() > 14 && std::isdigit(static_cast<unsigned char>(name[14]))) n = std::atoi(name.c_str() + 14);
        const auto as = name.find("-as");
        const auto rch = name.find("-reached");
        reached_ = {};
        progressLoaded_ = true;  // (no progress file in a screenshot run)
        if (rch != std::string::npos) reached_[std::size_t(h)] = std::atoi(name.c_str() + rch + 8);
        openGlobe(h, n, as == std::string::npos ? -1 : std::atoi(name.c_str() + as + 3));
        if (const auto at = name.find("-at"); at != std::string::npos) {
            for (int k = std::atoi(name.c_str() + at + 3); k > 0; --k) stepGlobe();
            sounds_.clear();
        } else {
            finishGlobe();
        }
    } else if (startsWith(name, "briefing-emperor")) {
        // "briefing-emperor<N>": the picture-book briefing of Emperor mission N.
        if (!table_.emperorLoaded) return false;
        house_ = kEmperor;
        yourHouse_ = -1;
        mission_ = std::clamp(name.size() > 16 ? std::atoi(name.c_str() + 16) : 1, 1, 9);
        pendingMap_ = table_.at(kEmperor, mission_).mission[0];
        stack_ = {"MAINMENU", "GLOBE", "PRECAP"};
        enter();
    } else if (startsWith(name, "briefing-original")) {
        // "briefing-original-<PAGE>" opens a later picture-book page, e.g. A7L_Page_2 (the units).
        house_ = 0;
        mission_ = 1;
        pendingMap_ = "a1v1";
        stack_ = {"MAINMENU", "GLOBE", "PRECAP"};
        if (name.size() > 18) stack_.push_back(name.substr(18));
        enter();
    } else if (name == "quit-campaign") {
        openGlobe(0, 3);
        finishGlobe();
        stack_.push_back("QUIT_CAMPAIGN");
        enter();
    } else if (startsWith(name, "score")) {
        game::ScoreInput in;
        in.mySide = 0;
        in.myHouse = 0;
        in.lost = name == "score-lost";
        in.missionNumber = in.lost ? 3 : 4;
        if (name == "score-e" && table_.emperorLoaded) in.myHouse = kEmperor;  // the Emperor's score page
        in.sides[0] = {true, 0, 12, 2, 4200};
        in.sides[1] = {true, 1, 31, 9, 1900};
        in.sides[2] = {true, 2, 0, 0, 0};
        for (int i = 3; i < 8; ++i) in.sides[i] = {true, 0, 0, 0, 0};
        openScore(in);
        if (name != "score-counting") {
            finishScore();
        } else {
            for (int i = 0; i < 40; ++i) counter_.step(0);
        }
    } else {
        return false;
    }
    return true;
}

// ---- page stack ----------------------------------------------------------------------------

std::string CampaignScreens::pageFile(const std::string& menu) const {
    if (menu == "PRECAP") {
        if (house_ == kEmperor) return "LA1MIS";  // (the layout of emperorBriefingPage)
        char buf[16];
        std::snprintf(buf, sizeof buf, "L%c%dMIS", kHouseLetter[house_], mission_);
        return buf;
    }
    return res_.menuFile(menu);
}

CampaignAction CampaignScreens::special(const std::string& menu, bool& handled) {
    handled = true;
    CampaignAction a;
    const std::string m = upper(menu);
    if (m == "MAINMENU") a.kind = CampaignAction::MainMenu;
    else if (m == "CREDITS") a.kind = CampaignAction::Credits;  // after mission 9 (original_menus)
    // The territory map's Load / Save (Globe.uil): Load.uil / Save.uil over the map like the
    // original (UISaveGame FUN_00474e20 writes a campaign-map save there); Enhanced loads from
    // the modern load page (it lists both kinds of saves).
    else if (m == "LOAD" && settings_.enhancedMenus()) a.kind = CampaignAction::LoadPage;
    else if (m == "LOAD" || m == "SAVE") openDialog(m);
    else if (m == "RISEOFMERCS") a.kind = CampaignAction::CustomMissions;
    else if (m == "D2K_EMPEROR") a.kind = CampaignAction::EmperorCampaign;  // our button (pageFor)
    else handled = false;
    return a;
}

const formats::UilPage* CampaignScreens::emperorBriefingPage() {
    if (emperorBriefingBuilt_) return emperorBriefing_.widgets.empty() ? nullptr : &emperorBriefing_;
    emperorBriefingBuilt_ = true;
    const formats::UilPage* base = res_.page("LA1MIS");
    if (!base) return nullptr;
    emperorBriefing_ = *base;
    // Our missions have no unit / building pages: the arrows to them go; the texts come from frame().
    auto& w = emperorBriefing_.widgets;
    w.erase(std::remove_if(w.begin(), w.end(),
                           [](const formats::UilWidget& x) {
                               if (x.kind != "BUTTON") return false;
                               for (const std::string& c : x.commands())
                                   if (startsWith(c, "JumpToMenu")) return true;
                               return false;
                           }),
            w.end());
    return &emperorBriefing_;
}

const formats::UilPage* CampaignScreens::pageFor(const std::string& menu) {
    if (menu == "PRECAP" && house_ == kEmperor) return emperorBriefingPage();
    const formats::UilPage* base = res_.page(pageFile(menu));
    if (!base) return base;
    // PLAY_<HOUSE>: our "Play as: <house>" button (not original, "Your house"): a text button like Yes / No (no art,
    // transparent), centred under them, so the page looks as it was until it is used.
    for (int h = 0; h < 3; ++h) {
        if (upper(menu) != std::string("PLAY_") + kHouseMenu[h]) continue;
        if (playPagesBuilt_[std::size_t(h)]) return &playPages_[std::size_t(h)];
        playPagesBuilt_[std::size_t(h)] = true;
        formats::UilPage& pg = playPages_[std::size_t(h)];
        pg = *base;
        const formats::UilWidget* yes = base->find("yes");
        const std::size_t fixed = formats::UilWidget::fixedFields("BUTTON");
        if (!yes || yes->fields.size() < fixed) return &pg;
        formats::UilWidget b = *yes;
        b.name = "yourHouse";
        b.w = 200;
        b.h = 18;
        b.x = 320 - b.w / 2;
        b.y = std::min(yes->y + yes->h + 12, 400 - b.h - 2);
        b.fields.resize(fixed);
        b.fields[0] = "NoText";  // (the label comes from frame(): our text, in the UI language)
        b.fields.push_back("D2kCycleYourHouse");
        pg.widgets.push_back(std::move(b));
        return &pg;
    }
    if (upper(menu) != "HOUSESELECTION") return base;
    if (houseSelBuilt_) return &houseSelPage_;
    houseSelBuilt_ = true;
    houseSelPage_ = *base;
    const std::size_t fixed = formats::UilWidget::fixedFields("BUTTON");
    formats::UilWidget b;
    if (const formats::UilWidget* merc = base->find("RiseOfMercenaries"); merc && merc->fields.size() >= fixed) {
        b = *merc;  // the same art and colours, mirrored to the left half of the page
        const render::Texture* art = res_.image(merc->field(7));
        b.x = 640 - merc->x - (art ? art->width() : merc->w);
    } else if (const formats::UilWidget* cancel = base->find("cancel"); cancel && cancel->fields.size() >= fixed) {
        // Data without the Mercenaries button (plain 1.06): a text button with the stock but1 art in
        // the same place, the colours of the other text buttons.
        b = *cancel;
        static const char* const kLook[8] = {"LightRed", "VDarkRed", "Red", "DarkRed", "ButtonUpColour", "ButtonDownColour",
                                             "but1_up", "but1_dn"};
        for (std::size_t i = 0; i < 8; ++i) b.fields[i + 1] = kLook[i];
        const render::Texture* art = res_.image("but1_up");
        b.w = art ? art->width() : 139;
        b.h = art ? art->height() : 19;
        b.x = 61;
        b.y = 37;
    } else {
        return &houseSelPage_;
    }
    b.name = "emperor";
    b.fields.resize(fixed);
    b.fields[0] = "NoText";  // (the label comes from frame(): our text, in the UI language)
    b.fields.push_back("JumpToMenu D2K_EMPEROR");
    houseSelPage_.widgets.push_back(std::move(b));
    return &houseSelPage_;
}

void CampaignScreens::enter() {
    view_.reset();
    cursor_ = 0;
    lastNs_ = 0;
    const std::string cur = current();
    if (cur == "GLOBE") {
        globe_ = {};
        globe_.state = game::globeState(table_, house_, mission_);
        globe_.reveal = game::revealOrder(table_, globe_.state, house_, mission_);
        // CreateGlobe: DUNEMAP gets the territories that are not fresh (FUN_0042c370), so a region that changes
        // hands is bare until its turn comes. Not original, the Emperor's map only: a changing region keeps its
        // previous owner's picture until the new one fades in over it (it is taken, it does not come from nowhere;
        // owner feedback 2026-12-07). The Houses' maps stay as the original draws them.
        for (int i = 0; i < game::kRegionCount; ++i)
            globe_.shown[i] = !globe_.state.fresh[i] ? globe_.state.owner[i]
                              : house_ == kEmperor  ? globe_.state.ownerBefore[i]
                                                    : game::kNoOwner;
        globe_.finalNs = 0;
    } else if (cur == "SCORE_SINGLE") {
        const game::CampaignRecord& rec = table_.at(house_, mission_ - 1);
        counter_ = game::ScoreCounter(score_, table_.loaded ? rec.scoreMultiplier : 1.0f);
        enemyHouse_ = std::clamp(rec.enemyHouse, 0, 2);
        scoreDone_ = false;
        scoreStepNs_ = 0;
        newEntry_ = -1;
        loadHighScores();
    }
}

CampaignAction CampaignScreens::jump(const std::string& menu) {
    bool handled = false;
    CampaignAction a = special(menu, handled);
    if (handled) return a;
    stack_.push_back(menu);
    enter();
    // A page that is just a movie (CMovie FUN_0048d730 / FUN_0048d8f0): play it, then its end
    // command; at once when it cannot play (cutscenes off, no file).
    if (const formats::UilPage* p = res_.page(pageFile(menu))) {
        for (const auto& w : p->widgets) {
            if (w.kind != "MOVIE") continue;
            if (movies_ && movies_->play(w.name, house_)) {
                movieCommands_ = w.commands();
                moviePending_ = true;
                return {};
            }
            return run(w.commands());
        }
    }
    return {};
}

CampaignAction CampaignScreens::back() {
    if (!stack_.empty()) stack_.pop_back();
    if (stack_.empty()) return CampaignAction{CampaignAction::MainMenu, {}};
    bool handled = false;
    CampaignAction a = special(current(), handled);
    if (handled) return a;
    enter();
    return {};
}

CampaignAction CampaignScreens::quitTo(const std::string& menu) {
    stack_.clear();
    return jump(menu);
}

CampaignAction CampaignScreens::startPending() {
    gameStatePending_ = false;
    CampaignAction a;
    if (!catalog_ || pendingMap_.empty()) return a;
    const std::string want = upper(pendingMap_);
    if (house_ == kEmperor) {
        // Our mission as the Emperor's tab / campaign page starts it (Menu::startFor, community path), so the
        // battle, its saves and the in-game briefing are the same; Menu::returnFromGame brings it back here.
        int idx = -1;
        const MissionInfo* m = emperorMissionInfo(mission_, &idx);
        if (!m) {
            a.kind = CampaignAction::Error;
            a.message = render::trf("Mission %s cannot start: it is not in the campaigns/%s folder.", want.c_str(), kEmperorCampaignFolder);
            return a;
        }
        a.kind = CampaignAction::Start;
        a.start.map = m->map;
        a.start.title = m->name;
        a.start.campaignHouse = kCommunityHouse;
        a.start.missionIndex = idx;
        a.start.briefing = m->briefing;
        a.start.sk.difficulty = settings_.skirmishDifficulty;
        for (const auto& c : catalog_->community)
            if (c.builtin == kEmperorCampaignFolder) a.start.communityCampaign = c.id;
        return a;
    }
    const auto& list = catalog_->campaign[house_];
    for (std::size_t i = 0; i < list.size(); ++i) {
        const std::string stem = upper(list[i].map.substr(0, list[i].map.find_last_of('.')));
        if (stem != want) continue;
        a.kind = CampaignAction::Start;
        a.start.map = list[i].map;
        const bool chinese = formats::lang::activeCodepage() == formats::lang::kUtf8;
        a.start.title = chinese ? originalMissionTitle(list[i], render::tr(kHouseNames[house_]))
                                : std::string(kHouseNames[house_]) + " - " + list[i].shortName;
        a.start.campaignHouse = house_;
        a.start.missionIndex = static_cast<int>(i);
        a.start.yourHouse = yourHouse_;  // "Play as" (not original): -1 = the campaign's house
        a.start.sk.difficulty = settings_.skirmishDifficulty;  // gDifficultyLevel (skill.uil)
        return a;
    }
    SDL_Log("Campaign mission %s not found in Missions/", pendingMap_.c_str());
    a.kind = CampaignAction::Error;
    a.message = render::trf("Mission %s cannot start: %s.MAP and its _%s.MIS were not found in the Missions folder of the game data "
                            "(%s).",
                            want.c_str(), want.c_str(), want.c_str(), formats::missionsDir(dataDir_).c_str());
    return a;
}

CampaignAction CampaignScreens::run(const std::vector<std::string>& cmds) {
    for (const std::string& c : cmds) {
        const auto sp = c.find(' ');
        const std::string op = c.substr(0, sp);
        const std::string arg = sp == std::string::npos ? std::string() : c.substr(sp + 1);
        CampaignAction a;
        if (op == "JumpToMenu") {
            a = jump(arg);
        } else if (op == "BackMenu") {
            a = back();
        } else if (op == "BackMenuAndJumpTo") {
            if (!stack_.empty()) stack_.pop_back();
            a = jump(arg);
        } else if (op == "QuitAndJumpToMenu") {
            a = quitTo(arg);
        } else if (op == "SetValueS4To" && startsWith(arg, "gSideId ")) {
            house_ = std::clamp(std::atoi(arg.c_str() + 8), 0, 2);
            yourHouse_ = -1;
        } else if (op == "D2kCycleYourHouse") {  // our "Play as: <house>" button (pageFor)
            const std::vector<int> v = yourHouseChoices(house_);
            const int cur = yourHouse_ < 0 ? house_ : yourHouse_;
            const auto it = std::find(v.begin(), v.end(), cur);
            const std::size_t next = it == v.end() ? 0 : (std::size_t(it - v.begin()) + 1) % v.size();
            setYourHouse(v.empty() ? -1 : v[next]);
        } else if (op == "SetValueU1To" && startsWith(arg, "gMissionNumber ")) {
            mission_ = std::clamp(std::atoi(arg.c_str() + 15), 1, 10);
        } else if (op == "SetValueECTo" && arg == "gGameState GameStateMainLoop") {
            gameStatePending_ = true;
        } else if (op == "QuitMenu") {
            if (gameStatePending_) return startPending();
        } else if (op == "LoadMission") {
            // CUIManager__LoadMission 0x4752c0: MissionNumber = atoi(name + 1), house by letter,
            // then the briefing movie MVE_<HOUSE><n> (-> PRECAP).
            int h = 0, n = 0;
            pendingMap_ = arg;
            if (parseCampaignMap(arg, h, n)) {
                house_ = h;
                mission_ = n;
                a = jump(std::string("MVE_") + kHouseMenu[h] + std::to_string(n));
            } else if (const int e = game::emperorMissionNumber(table_, arg); e > 0) {
                // The Emperor (not original): no briefing movie, straight to the picture book.
                house_ = kEmperor;
                mission_ = e;
                a = jump("PRECAP");
            }
        } else if (op == "PreviousMission" || op == "NextMission") {
            // FUN_0042d0e0 / FUN_0042d110: MissionNumber -/+ 1 (1..9) and the globe again. Not original: Next
            // only goes as far as the furthest map reached by winning (the original lets it skip any mission).
            const int n = game::globeStep(mission_, op == "NextMission" ? 1 : -1, reached(house_),
                                          game::lastGlobeMission(table_, house_));
            if (n != mission_) {
                mission_ = n;
                enter();
            }
        } else if (op == "PlaySample") {
            if (arg != "BUTTON") sounds_.push_back({arg, false});  // BUTTON: the click sound already
        }
        if (a.kind != CampaignAction::None) return a;
    }
    return {};
}

bool CampaignScreens::scorePage() const { return current() == "SCORE_SINGLE"; }

// ---- frame -----------------------------------------------------------------------------------

CampaignAction CampaignScreens::frame() {
    const bool enhanced = settings_.enhancedMenus();
    res_.setSmooth(enhanced);
    st_ = UiStage::fit(r_, enhanced);
    SDL_SetRenderDrawColor(r_, 0, 0, 0, 255);
    SDL_RenderClear(r_);
    cursor_ = 0;
    if (moviePending_ && !(movies_ && movies_->active())) {  // the movie is over
        moviePending_ = false;
        const std::vector<std::string> cmds = std::move(movieCommands_);
        return run(cmds);
    }
    if (stack_.empty()) return CampaignAction{CampaignAction::MainMenu, {}};
    const std::string cur = current();
    const formats::UilPage* page = pageFor(cur);
    if (!page) {
        UilView::text(ui_, st_, "Missing page " + pageFile(cur) + ".uil (Esc: back)", 20, 20, {220, 200, 160, 255});
        if (ui_.takeBack() || ui_.clicked()) return back();
        return {};
    }
    // Dialog pages without a picture (QUIT_CAMPAIGN) are drawn over the page below them.
    const bool dialog = !page->widgets.empty() && page->widgets.front().kind != "BACKGROUND" && stack_.size() >= 2;
    if (dialog && stack_[stack_.size() - 2] == "GLOBE") drawGlobeBelow();
    if (cur == "GLOBE" && dialogOpen_) return drawDialog();
    if (cur == "GLOBE") return drawGlobe(*page);
    if (cur == "SCORE_SINGLE") return drawScore(*page);

    UilOverrides ov;
    if (page == &houseSelPage_)  // our Emperor button: our word, in the UI language and the page font's code page
        ov.text["emperor"] = formats::lang::toCodepage(render::tr("Emperor"), formats::lang::activeCodepage());
    if (page == &emperorBriefing_) {  // the Emperor's briefing: our mission's title and text
        if (const MissionInfo* m = emperorMissionInfo(mission_)) {
            std::string t = m->name;
            if (const auto d = t.find(" - "); d != std::string::npos) t = t.substr(d + 3);
            ov.text["briefText1"] = formats::lang::toCodepage(t, formats::lang::activeCodepage());
            ov.text["briefText2"] = formats::lang::toCodepage(m->briefing, formats::lang::activeCodepage());
        }
    }
    if (page >= playPages_.data() && page < playPages_.data() + playPages_.size())  // "Play as" (not original)
        ov.text["yourHouse"] = formats::lang::toCodepage(render::trf("Play as: %s", render::tr(houseName(shownHouse(house_)))),
                                                         formats::lang::activeCodepage());
    // A phone's picture-book briefing (GitHub #109): the page font at 1 stage pixel per pixel is ~13 dp there.
    if (labelScale > 0 && !page->widgets.empty() && page->widgets.front().name == "pictbook")
        ov.textZoom = std::max(1.0f, labelScale / st_.s);
    const std::string hit = view_.draw(res_, ui_, *page, st_, ov);
    const formats::UilWidget* pressed = hit.empty() ? nullptr : page->find(hit);
    // Keyboard: Enter = the button marked EnterActions (else Yes); Esc = Cancel / No / back.
    if (!pressed && ui_.takeActivate()) {
        for (const auto& w : page->widgets)
            if (w.kind == "BUTTON") {
                const auto c = w.commands();
                if (std::find(c.begin(), c.end(), "EnterActions") != c.end() || w.name == "yes") {
                    pressed = &w;
                    break;
                }
            }
    }
    if (!pressed && ui_.takeBack()) {
        for (const auto& w : page->widgets)
            if (w.kind == "BUTTON" && (w.name == "cancel" || w.name == "no")) pressed = &w;
        if (!pressed) return back();
    }
    if (pressed) return run(pressed->commands());
    return {};
}

// ---- globe -------------------------------------------------------------------------------------

void CampaignScreens::drawGlobeBelow() {
    const formats::UilPage* p = res_.page(pageFile("GLOBE"));
    if (!p) return;
    // Drawn as it is (finished map, no input).
    UilView passive;
    UilOverrides ov;
    for (const auto& w : p->widgets) {
        if (w.kind != "BACKGROUND") continue;
        ov.hidden.insert(w.name);
        if (const auto* bg = res_.image(w.name)) ui_.image(bg->get(), st_.r(0, 0, 640, 400));
    }
    if (globe_.dirty) rebuildMap();
    if (mapTex_) ui_.image(mapTex_, st_.r(0, 0, 640, 400));
    if (savesDir().empty()) ov.disabled.insert("save");
    ov.inert = true;
    passive.draw(res_, ui_, *p, st_, ov);
}

// Save.uil / Load.uil (and SAVE_DESC, CONFIRM_OVERWRITE, NO_SAVED_GAMES) over the territory map;
// closing them (Cancel, a save written) returns to the map, Load hands the slot to the menu.
CampaignAction CampaignScreens::drawDialog() {
    drawGlobeBelow();
    const InGameAction a = dialog_->frame(settings_.enhancedMenus());
    for (MenuSound& m : dialog_->takeSounds()) sounds_.push_back(std::move(m));
    CampaignAction out;
    switch (a.kind) {
    case InGameAction::Load:
        if (!a.loadBlock.empty()) {
            out.kind = CampaignAction::Error;
            out.message = a.loadBlock;
            break;
        }
        dialogOpen_ = false;
        out.kind = CampaignAction::LoadSlot;
        out.slot = a.slot;
        break;
    case InGameAction::None: break;
    default: dialogOpen_ = false; break;  // Resume (closed / saved)
    }
    if (dialog_->empty()) dialogOpen_ = false;
    return out;
}

void CampaignScreens::finishGlobe() {
    for (int i = 0; i < game::kRegionCount; ++i) globe_.shown[i] = globe_.state.owner[i];
    globe_.phase = 3;
    globe_.counter = 32;
    globe_.dirty = true;
}

// One FUN_0042c9b0 step: phase 0 fades DUNEMAP2 into DUNEMAP (+4/32), then each new territory
// fades in (+2/32) in FUN_0042c6b0 order, the first of a house group after its speech; then
// the pointers once the speech is over.
void CampaignScreens::stepGlobe() {
    GlobeAnim& g = globe_;
    if (g.phase == 0) {
        if (g.counter > 32) {
            g.phase = 1;
            g.step = -1;
            g.counter = 33;
        } else {
            g.counter += 4;
        }
        return;
    }
    if (g.phase == 1) {
        if (g.counter <= 32) {
            g.counter += 2;
            return;
        }
        if (g.step >= 0) {
            const int r = g.reveal[g.step].region - 1;
            g.shown[r] = g.state.owner[r];
            g.dirty = true;
        }
        const int next = g.step + 1;
        if (next >= static_cast<int>(g.reveal.size())) {
            g.phase = 2;
            return;
        }
        if (!g.reveal[next].sound.empty()) {
            if (speechBusy_) return;  // "while (speaking) update" before the next speech
            sounds_.push_back({g.reveal[next].sound, true});
        }
        g.step = next;
        g.counter = 0;
        return;
    }
    if (g.phase == 2 && !speechBusy_) g.phase = 3;
}

void CampaignScreens::rebuildMap() {
    if (!mapTex_) {
        mapTex_ = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_TARGET, 640, 400);
        if (!mapTex_) return;
        SDL_SetTextureBlendMode(mapTex_, SDL_BLENDMODE_BLEND);
    }
    SDL_SetTextureScaleMode(mapTex_, settings_.enhancedMenus() ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    SDL_Texture* old = SDL_GetRenderTarget(r_);
    SDL_Rect vp;
    SDL_GetRenderViewport(r_, &vp);
    SDL_SetRenderTarget(r_, mapTex_);
    SDL_SetRenderDrawColor(r_, 0, 0, 0, 0);
    SDL_RenderClear(r_);
    if (const auto* t = res_.image("dunemap")) {
        const SDL_FRect d{0, 0, 640, 400};
        SDL_RenderTexture(r_, t->get(), nullptr, &d);
    }
    const auto& shapes = game::regionShapes();
    for (int i = 0; i < game::kRegionCount; ++i) {
        const auto* t = regionPicture(shownHouse(globe_.shown[i]), i + 1);
        if (!t) continue;
        const SDL_FRect d{float(shapes[i].x), float(shapes[i].y), float(t->width()), float(t->height())};
        SDL_RenderTexture(r_, t->get(), nullptr, &d);
    }
    SDL_SetRenderTarget(r_, old);
    SDL_SetRenderViewport(r_, &vp);
    globe_.dirty = false;
}

CampaignAction CampaignScreens::drawGlobe(const formats::UilPage& page) {
    const Uint64 now = SDL_GetTicksNS();
    if (lastNs_ == 0) lastNs_ = now;
    globe_.acc += double(now - lastNs_) / 1e9;
    lastNs_ = now;
    globe_.acc = std::min(globe_.acc, 0.5);
    while (globe_.acc >= kStepSeconds) {
        globe_.acc -= kStepSeconds;
        stepGlobe();
    }
    if (mapSmooth_ != settings_.enhancedMenus()) {
        mapSmooth_ = settings_.enhancedMenus();
        globe_.dirty = true;
    }
    if (globe_.dirty) rebuildMap();

    // The page background (DUNEMAP2), the composite map fading in, the territory appearing.
    UilOverrides ov;
    for (const auto& w : page.widgets)
        if (w.kind == "BACKGROUND") {
            ov.hidden.insert(w.name);
            if (const auto* t = res_.image(w.name)) ui_.image(t->get(), st_.r(0, 0, 640, 400));
        }
    const float a0 = globe_.phase == 0 ? std::min(globe_.counter, 32) / 32.0f : 1.0f;
    if (mapTex_) ui_.image(mapTex_, st_.r(0, 0, 640, 400), a0);
    if (globe_.phase == 1 && globe_.step >= 0 && globe_.step < static_cast<int>(globe_.reveal.size())) {
        const int r = globe_.reveal[globe_.step].region - 1;
        if (const auto* t = regionPicture(shownHouse(globe_.state.owner[r]), r + 1)) {
            const auto& sh = game::regionShapes()[r];
            ui_.image(t->get(), st_.r(float(sh.x), float(sh.y), float(t->width()), float(t->height())),
                      std::min(globe_.counter, 32) / 32.0f);
        }
    }
    // The two territories to attack: animated pointers (FUN_0042c400, 72x70 frames at 14 fps).
    const game::CampaignRecord& rec = table_.at(house_, mission_);
    const bool finalMap = mission_ >= game::kCampaignRecords;  // the Emperor's final map (not original): no target
    if (finalMap) {
    } else if (globe_.phase == 3 && shownHouse(house_) == kEmperor) {
        // The Emperor has no pointer art (the three show their House's crest): four violet arrows of our own
        // round the 72x70 box, moving in and out at the pointers' 20 frames / 14 fps.
        for (int v = 0; v < 2; ++v) {
            if (rec.region[v] == 0) continue;
            int x = rec.pointerX[v], y = rec.pointerY[v];
            if (x == 0 && y == 0) {
                const auto p = game::regionPointerPos(rec.region[v]);
                x = p[0];
                y = p[1];
            }
            const float ph = float(SDL_GetTicks() % 1430) / 1430.0f;
            const float d = 4.0f * std::sin(ph * 6.2831853f);  // in / out
            const float cx = x + 36.0f, cy = y + 35.0f;
            const SDL_FColor fill{0.66f, 0.30f, 0.86f, 1}, edge{0.25f, 0.04f, 0.33f, 1};
            for (int k = 0; k < 4; ++k) {
                // arrow k points at the centre from above / right / below / left
                const float dx = k == 1 ? 1.0f : k == 3 ? -1.0f : 0.0f, dy = k == 0 ? -1.0f : k == 2 ? 1.0f : 0.0f;
                const float dist = 27.0f + d, len = 9.0f, half = 8.0f;
                const float tipX = cx + dx * (dist - len), tipY = cy + dy * (dist - len);
                const float bX = cx + dx * dist, bY = cy + dy * dist;
                for (int pass = 0; pass < 2; ++pass) {
                    const float g = pass == 0 ? 1.5f : 0.0f;  // dark rim, then the violet face
                    SDL_Vertex vt[3];
                    const SDL_FRect a = st_.r(tipX - dx * g, tipY - dy * g, 0, 0);
                    const SDL_FRect b = st_.r(bX + dy * (half + g) + dx * g, bY + dx * (half + g) + dy * g, 0, 0);
                    const SDL_FRect c = st_.r(bX - dy * (half + g) + dx * g, bY - dx * (half + g) + dy * g, 0, 0);
                    vt[0] = {{a.x, a.y}, pass == 0 ? edge : fill, {0, 0}};
                    vt[1] = {{b.x, b.y}, pass == 0 ? edge : fill, {0, 0}};
                    vt[2] = {{c.x, c.y}, pass == 0 ? edge : fill, {0, 0}};
                    SDL_RenderGeometry(r_, nullptr, vt, 3, nullptr, 0);
                }
            }
        }
    } else if (globe_.phase == 3) {
        if (const auto* t = res_.image(kPointer[shownHouse(house_)])) {
            const int frames = std::max(1, t->width() / 72);
            const int f = static_cast<int>(SDL_GetTicks() * 14 / 1000 % static_cast<Uint64>(frames));
            for (int v = 0; v < 2; ++v) {
                if (rec.region[v] == 0) continue;
                int x = rec.pointerX[v], y = rec.pointerY[v];
                if (x == 0 && y == 0) {
                    const auto p = game::regionPointerPos(rec.region[v]);
                    x = p[0];
                    y = p[1];
                }
                const SDL_FRect src{float(f * 72), 0, 72, 70};
                const SDL_FRect dst = st_.r(float(x), float(y), 72, 70);
                SDL_RenderTexture(r_, t->get(), &src, &dst);
            }
        }
    }
    if (savesDir().empty()) ov.disabled.insert("save");  // no folder for save games
    // Prev / Next (not original: only the maps already reached; the original's Next skips missions).
    if (mission_ <= 1) ov.disabled.insert("prev");
    if (mission_ >= std::min(reached(house_), game::lastGlobeMission(table_, house_))) ov.disabled.insert("next");
    if (finalMap) ov.hidden.insert("title");  // ("Choose a territory to attack": there is none left)
    const std::string hit = view_.draw(res_, ui_, page, st_, ov);
    if (finalMap) {
        // Not original: the whole of Arrakis violet, the final line, then the credits (as a House's campaign ends
        // with its victory movie, the score page and CREDITS). A click, Enter or Esc goes on at once; otherwise
        // 6 s after the territories and the speech are done.
        if (!hit.empty()) {
            if (const auto* w = page.find(hit)) return run(w->commands());
        }
        if (globe_.phase == 3 && globe_.finalNs == 0) globe_.finalNs = now;
        const bool timeUp = globe_.finalNs != 0 && now - globe_.finalNs > Uint64(6) * 1000000000ULL;
        if (ui_.clicked() || ui_.takeActivate() || ui_.takeBack() || timeUp) return run({"JumpToMenu CREDITS"});
        return {};
    }

    const int mx = static_cast<int>(std::floor(st_.pageX(ui_.mouseX())));
    const int my = static_cast<int>(std::floor(st_.pageY(ui_.mouseY())));
    int variant = 0;
    const int region = game::choosableRegionAt(table_, house_, mission_, mx, my, &variant);
    if (region) cursor_ = 2;  // FUN_0042c400: the attack cursor over a territory to attack
    if (!hit.empty()) {
        if (const auto* w = page.find(hit)) return run(w->commands());
    }
    if (region && ui_.clicked()) {
        ui_.addClickSound();
        return run({"LoadMission " + rec.mission[variant]});
    }
    if (ui_.takeBack()) {
        if (const auto* w = page.find("cancel")) return run(w->commands());
        return back();
    }
    return {};
}

const render::Texture* CampaignScreens::regionPicture(int owner, int region) {
    if (region < 1 || region > game::kRegionCount) return nullptr;
    if (owner == kEmperor) return res_.imageIn("Regions", "H" + std::to_string(region), kEmperorHue);
    if (owner < 0 || owner > 2) return nullptr;
    return res_.imageIn("Regions", std::string(1, kHouseLetter[owner]) + std::to_string(region));
}

// ---- Prev / Next: the maps reached (not original) ---------------------------------------------

void CampaignScreens::loadProgress() {
    if (progressLoaded_) return;
    progressLoaded_ = true;
    reached_ = {};
    if (!persistHighScores) return;  // (screenshot runs)
    const std::string path = progressPath();
    if (path.empty()) return;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        // "Atreides=4": the furthest MissionNumber reached in that House's campaign
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = upper(line.substr(0, eq));
        for (int h = 0; h < game::kTableHouses; ++h)
            if (k == upper(houseKey(h))) reached_[std::size_t(h)] = std::clamp(std::atoi(line.c_str() + eq + 1), 0, 10);
    }
}

int CampaignScreens::reached(int house) const {
    return house >= 0 && house < game::kTableHouses ? std::max(reached_[std::size_t(house)], 1) : 1;
}

void CampaignScreens::noteReached(int house, int missionNumber) {
    loadProgress();
    if (house < 0 || house >= game::kTableHouses || missionNumber <= reached_[std::size_t(house)]) return;
    reached_[std::size_t(house)] = std::clamp(missionNumber, 1, 10);
    if (!persistHighScores) return;
    const std::string path = progressPath();
    if (path.empty()) return;
    std::ofstream out(path, std::ios::trunc);
    out << "; OpenD2K: the furthest territory map reached per campaign (Prev / Next on the map go no further)\n";
    for (int h = 0; h < game::kTableHouses; ++h)
        if (reached_[std::size_t(h)] > 0) out << houseKey(h) << '=' << reached_[std::size_t(h)] << '\n';
}

// ---- score ---------------------------------------------------------------------------------------

void CampaignScreens::finishScore() {
    std::uint32_t t = 0;
    for (int i = 0; i < 2000 && !counter_.done(); ++i) {
        counter_.step(t);
        t += 2001;
    }
}

void CampaignScreens::loadHighScores() {
    highScores_ = {};
    if (!persistHighScores) {
        // Sample table for the screenshot pages.
        highScores_[0] = {true, "Duncan", game::scoreRank(1210), 0, 8, 1210};
        highScores_[1] = {true, "Feyd", game::scoreRank(640), 1, 5, 640};
        highScores_[2] = {true, "Ammon", game::scoreRank(260), 2, 2, 260};
        return;
    }
    const std::string path = highScorePath();
    if (path.empty()) return;
    std::ifstream in(path);
    std::string line;
    int i = 0;
    while (i < game::kHighScores && std::getline(in, line)) {
        // score rank house mission name...
        std::istringstream ss(line);
        game::HighScore h;
        if (!(ss >> h.score >> h.rank >> h.house >> h.mission)) continue;
        std::getline(ss, h.name);
        if (!h.name.empty() && h.name[0] == ' ') h.name.erase(0, 1);
        h.used = true;
        highScores_[i++] = h;
    }
}

void CampaignScreens::saveHighScores() {
    if (!persistHighScores) return;
    const std::string path = highScorePath();
    if (path.empty()) return;
    std::ofstream out(path, std::ios::trunc);
    for (const auto& h : highScores_)
        if (h.used) out << h.score << ' ' << h.rank << ' ' << h.house << ' ' << h.mission << ' ' << h.name << '\n';
}

void CampaignScreens::drawHighScores() {
    // FUN_0043fc90: the table under the counters (hs_table at (90, 233), rows 15 px apart).
    const render::Colour white = res_.colour("White");
    if (const auto* t = res_.image("hs_table")) ui_.image(t->get(), st_.r(90, 233, float(t->width()), float(t->height())));
    UilView::text(ui_, st_, res_.text("SS_HighScore"), 90 + 410 / 2.0f, 220, white, 1);
    UilView::text(ui_, st_, res_.text("SS_Name"), 110, 235, white);
    UilView::text(ui_, st_, res_.text("SS_Rating"), 210, 235, white);
    UilView::text(ui_, st_, res_.text("SS_House"), 370, 235, white);
    UilView::text(ui_, st_, res_.text("SS_Mission"), 450, 235, white);
    UilView::text(ui_, st_, res_.text("SS_Score"), 500, 235, white);
    for (int i = 0; i < game::kHighScores; ++i) {
        const float y = 250.0f + 15 * i;
        UilView::text(ui_, st_, std::to_string(i + 1), 90, y, white);
        const game::HighScore& h = highScores_[i];
        if (!h.used) continue;
        const bool editName = editing_ && i == newEntry_;
        const float cursorW = editName ? ui_.textWidth("_", st_.s) : 0.0f;
        std::string name = ui_.ellipsize(h.name, (210 - 110 - 4) * st_.s - cursorW, st_.s);
        if (editName && (SDL_GetTicks() / 400) % 2 == 0) name += "_";
        UilView::text(ui_, st_, name, 110, y, white);
        UilView::text(ui_, st_, res_.text("Rank" + std::to_string(std::clamp(h.rank, 0, 11) + 1)), 210, y, white);
        const std::string hn = h.house >= 0 && h.house < 3 ? res_.text(kHouseKey[h.house])
                               : h.house == kEmperor ? formats::lang::toCodepage(render::tr("Emperor"), formats::lang::activeCodepage())
                                                     : std::string();
        UilView::text(ui_, st_, hn, 370, y, white);
        UilView::text(ui_, st_, std::to_string(h.mission), 450, y, white);
        UilView::text(ui_, st_, std::to_string(h.score), 500, y, white);
    }
}

CampaignAction CampaignScreens::drawScore(const formats::UilPage& page) {
    // FUN_0043f030 once per page update (assumed 30 per second).
    const Uint64 now = SDL_GetTicksNS();
    if (scoreStepNs_ == 0) scoreStepNs_ = now;
    int steps = 0;
    while (now >= scoreStepNs_ && steps < 8) {
        scoreStepNs_ += Uint64(kStepSeconds * 1e9);
        ++steps;
        if (!counter_.done() && counter_.step(static_cast<std::uint32_t>(now / 1000000)))
            sounds_.push_back({"S_SCORETICK", true});
    }
    if (now > scoreStepNs_ + Uint64(1e9)) scoreStepNs_ = now;
    if (counter_.done() && !scoreDone_) {
        scoreDone_ = true;
        if (persistHighScores) {
            newEntry_ = game::insertHighScore(highScores_, counter_.ourTotal(), house_, mission_);
            if (newEntry_ >= 0) {
                editing_ = true;
                SDL_StartTextInput(SDL_GetRenderWindow(r_));
            }
        }
    }
    auto commitName = [&]() {
        if (!editing_) return;
        editing_ = false;
        SDL_StopTextInput(SDL_GetRenderWindow(r_));
        saveHighScores();
    };

    UilOverrides ov;
    for (const auto& w : page.widgets)
        if (w.kind == "BACKGROUND") {
            ov.hidden.insert(w.name);
            if (const auto* t = res_.image(w.name)) ui_.image(t->get(), st_.r(0, 0, 640, 400));
        }
    // CreateScore: the house picture at (16, 12).
    if (shownHouse(house_) == kEmperor) {
        // No crest for the Emperor (not original): the House's name in the logo's place, in violet.
        UilView::text(ui_, st_, formats::lang::toCodepage(render::tr("Emperor"), formats::lang::activeCodepage()), 16 + 70, 74,
                      render::Colour{200, 120, 230, 255}, 1);
    } else if (const auto* t = res_.image(kScoreLogo[shownHouse(house_)])) {
        ui_.image(t->get(), st_.r(16, 12, float(t->width()), float(t->height())));
    }
    for (int side = 0; side < 2; ++side)
        for (int c = 0; c < 3; ++c) ov.text[kScoreBoxes[side][c]] = std::to_string(counter_.shown(side == 0, c));
    ov.text["ourScore"] = std::to_string(counter_.ourTotal());
    ov.text["theirScore"] = std::to_string(counter_.theirTotal());
    const std::string hit = view_.draw(res_, ui_, page, st_, ov);

    // The bars (x 265; ours at y 40/100/160, theirs 20 lower), clipped to counter * 100 / max.
    static const char* const kBar[3] = {"u", "b", "s"};
    for (int c = 0; c < 3; ++c)
        for (int side = 0; side < 2; ++side) {
            const int house = shownHouse(side == 0 ? house_ : enemyHouse_);
            // (the Emperor: Harkonnen's red bars in violet)
            const std::string name = std::string(kBar[c]) + (side == 0 ? "1_" : "2_") + kBarColour[house == kEmperor ? 1 : house];
            const auto* t = res_.image(name, house == kEmperor ? kEmperorHue : -1);
            const int w = std::min(counter_.barWidth(side == 0, c), t ? t->width() : 0);
            if (!t || w <= 0) continue;
            const float y = 40.0f + 60 * c + 20 * side;
            const SDL_FRect src{0, 0, float(w), float(t->height())};
            const SDL_FRect dst = st_.r(265, y, float(w), float(t->height()));
            SDL_RenderTexture(r_, t->get(), &src, &dst);
        }
    if (scoreDone_) drawHighScores();

    if (editing_ && newEntry_ >= 0) {
        std::string& name = highScores_[newEntry_].name;
        appendInputCharacters(name, ui_.takeTextInput(true), 15);
        for (int n = ui_.takeBackspaces(); n > 0 && !name.empty(); --n) eraseInputCharacter(name);
        ui_.takeBack();  // Backspace edits the name here
        if (ui_.takeActivate()) commitName();
        if (!hit.empty()) {
            commitName();
            if (const auto* w = page.find(hit)) return run(w->commands());
        }
        return {};
    }
    if (!hit.empty() || ui_.takeActivate() || ui_.takeBack()) {
        const auto* w = page.find(hit.empty() ? "continue" : hit);
        if (w) return run(w->commands());
        return back();
    }
    return {};
}

}  // namespace d2k::platform
