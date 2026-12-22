#include "platform/original_menus.hpp"
#include "formats/mod_layer.hpp"

#include "formats/io.hpp"
#include "formats/language.hpp"
#include "game/start_kit.hpp"
#include "platform/app_update.hpp"
#include "platform/community_menu.hpp"
#include "platform/map_labels.hpp"
#include "platform/menu_starts.hpp"
#include "platform/window_mode.hpp"
#include "platform/language.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>

namespace d2k::platform {

namespace {

constexpr const char* kDifficultyChecks[3] = {"easyCheck", "normalCheck", "hardCheck"};
constexpr const char* kHouseChecks[3] = {"atreidesCheck", "harkonnenCheck", "ordosCheck"};
// Skirmish.uil colour boxes and their gNetPlayerColour values (no box for 4 and 7: the yellow
// colours the AI skips too, World::assignSkirmishColours).
constexpr std::pair<const char*, int> kColourChecks[] = {{"colourRedCheck", 0},   {"colourGreenCheck", 1},
                                                         {"colourBlueCheck", 2},  {"colourGreyCheck", 3},
                                                         {"colourPurpleCheck", 5}, {"colourBlackCheck", 6}};
const char* const kScoreIcon[3] = {"mp_at", "mp_hk", "mp_or"};

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

const char* trBitmapUi(const char* english) {
    // Dutch is CP1252 like French / German / Spanish, but its rows are complete (ui_text_nl.inc) and the game's bitmap
    // fonts have its accents (the text goes through lang::forBitmapFont), so it is translated here too.
    return formats::lang::activeCodepage() != 1252 || activeLanguage().sel.text == formats::lang::Id::Dutch ? render::tr(english)
                                                                                                         : english;
}

// A copy of a widget with a new name / position / text.
formats::UilWidget clone(const formats::UilWidget& w, const std::string& name, int x, int y) {
    formats::UilWidget c = w;
    c.name = name;
    c.x = x;
    c.y = y;
    return c;
}

}  // namespace

OriginalMenus::OriginalMenus(SDL_Renderer* r, Ui& ui, Settings& settings) : UilPageStack(r, ui, settings) {}

void OriginalMenus::setData(const std::string& dataDir, const Catalog* catalog) {
    dataDir_ = dataDir;
    catalog_ = catalog;
    res_.setData(dataDir, catalog ? &catalog->text : nullptr);
    skirmishBuilt_ = false;
    loadMisBuilt_ = customBuilt_ = false;
    communityBuilt_ = communityCampaignBuilt_ = false;
    customSel_ = 0;
    briefFor_ = -1;
    tracks_.clear();
    credits_.clear();
    if (dataDir.empty()) return;
    // The shared Options screen can preview the locally installed tracks.
    if (const std::string dir = formats::findGameFile(dataDir, "MUSIC"); !dir.empty()) {
        std::error_code ec;
        formats::forEachGameEntry(dir, [&](const std::filesystem::directory_entry& e) {
            const auto ext = lower(e.path().extension().string());
            if (ext == ".aud" || ((ext == ".wav" || ext == ".ogg") && formats::userMods()->fromMod(e.path().string())))
                tracks_.push_back(lower(e.path().stem().string()));
        });
        std::sort(tracks_.begin(), tracks_.end());
    }
    // CreateCredits 0x43d2a0: the Text.UIB entries from CreditsStart to CreditsEnd, after a
    // screen of empty lines ((CreditsScreenBottom - Top) / (10 + 5) + 1).
    if (catalog) {
        const auto& e = catalog->text.entries;
        std::size_t a = e.size(), b = e.size();
        for (std::size_t i = 0; i < e.size(); ++i) {
            if (e[i].first == "CreditsStart") a = i;
            if (e[i].first == "CreditsEnd") { b = i; break; }
        }
        if (a < b && b < e.size()) {
            credits_.assign((350 - 50) / 15 + 1, std::string());
            for (std::size_t i = a; i <= b; ++i) credits_.push_back(e[i].second);
        }
    }
}

std::string OriginalMenus::pageFile(const std::string& menu) const { return UilPageStack::pageFile(menu); }

// Community, skirmish and mission pages keep the game's controls.
const formats::UilPage* OriginalMenus::page(const std::string& menu) const {
    if (const formats::UilPage* p = communityPage(menu)) return p;  // D2K_COMMUNITY*
    if (menu == "SKIRMISH") {
        if (skirmishBuilt_) return &skirmishPage_;
        const auto* base = UilPageStack::page(menu);
        if (!base) return nullptr;
        skirmishPage_ = *base;
        skirmishBuilt_ = true;
        const auto* label = base->find("aiPlayers");
        const auto* slider = base->find("aiBar");
        const auto* start = base->find("start");
        const auto count = formats::UilWidget::fixedFields("BUTTON");
        if (label && slider && start && start->fields.size() >= count && count > 0 && !base->find("startKit") && !base->find("startKitLabel")) {
            const int y = std::max(label->y + label->h, slider->y + slider->h) + 4;
            const int right = slider->x + start->w, bottom = y + std::max(label->h, start->h);
            // Custom data may have used this gap for another control.
            bool fits = label->x >= 0 && right <= 640 && bottom <= 480 && label->x + label->w <= slider->x;
            for (const auto& w : base->widgets)
                if (w.kind != "BACKGROUND" && w.x < right && w.x + w.w > label->x && w.y < bottom && w.y + w.h > y)
                    fits = false;
            if (fits) {
                auto kit = clone(*start, "startKit", slider->x, y);
                kit.fields.resize(count);
                kit.fields[0] = "NoText";
                kit.fields.push_back("D2kCycleStartKit");
                skirmishPage_.widgets.push_back(clone(*label, "startKitLabel", label->x, y));
                skirmishPage_.widgets.push_back(std::move(kit));
            }
        }
        return &skirmishPage_;
    }
    if (menu == "LOADMISSION") {
        // loadmis.uil; Gruntmods' Survival button slot (top left, hidden here) becomes our
        // "Custom Missions" button with the same art.
        if (loadMisBuilt_) return &loadMisPage_;
        const formats::UilPage* base = UilPageStack::page(menu);
        if (!base) return nullptr;
        loadMisBuilt_ = true;
        loadMisPage_ = *base;
        if (const formats::UilWidget* sv = base->find("Survival")) {
            formats::UilWidget b = clone(*sv, "customMissions", sv->x, sv->y);
            b.fields[0] = "NoText";
            b.fields.resize(formats::UilWidget::fixedFields("BUTTON"));
            b.fields.push_back("JumpToMenu D2K_COMMUNITY");
            loadMisPage_.widgets.push_back(b);
        }
        return &loadMisPage_;
    }
    if (menu == "D2K_CUSTOMMISSIONS") {
        // Built from loadmis.uil (background, title text, Cancel) and Load.uil (the list box).
        if (customBuilt_) return &customPage_;
        const formats::UilPage* mis = UilPageStack::page("LOADMISSION");
        const formats::UilPage* load = UilPageStack::page("LOAD");
        const formats::UilWidget* title = mis ? mis->find("msg") : nullptr;
        const formats::UilWidget* cancel = mis ? mis->find("cancel") : nullptr;
        const formats::UilWidget* list = load ? load->find("loadListBox") : nullptr;
        if (!title || !cancel || !list) return nullptr;
        customBuilt_ = true;
        customPage_ = {};
        auto& ws = customPage_.widgets;
        for (const auto& w : mis->widgets)
            if (w.kind == "BACKGROUND") ws.push_back(w);
        formats::UilWidget t = clone(*title, "title", title->x, title->y);
        ws.push_back(t);
        auto box = [&](const char* name, int x, int y, int w, int h) {
            formats::UilWidget g;
            g.kind = "GROUPBOX";
            g.name = name;
            g.x = x;
            g.y = y;
            g.w = w;
            g.h = h;
            g.fields = {"Black", "DarkRed", "NONE"};
            ws.push_back(g);
        };
        box("listFrame", 18, 50, 292, 304);
        box("briefFrame", 322, 50, 300, 304);
        auto listBox = [&](const char* name, int x, int y, int w, int h) {
            formats::UilWidget l = clone(*list, name, x, y);
            l.w = w;
            l.h = h;
            l.fields.resize(formats::UilWidget::fixedFields("LISTBOX"));
            ws.push_back(l);
        };
        listBox("missionList", 22, 54, 284, 296);
        listBox("briefList", 326, 54, 292, 296);
        formats::UilWidget c = clone(*cancel, "cancel", cancel->x, cancel->y);
        ws.push_back(c);
        formats::UilWidget st = clone(*cancel, "start", 640 - cancel->x - 70, cancel->y);
        st.fields[0] = "NoText";
        st.fields.resize(formats::UilWidget::fixedFields("BUTTON"));
        st.fields.push_back("D2kStartCustomMission");
        ws.push_back(st);
        formats::UilWidget pa = clone(*cancel, "playAs", 320 - 69 - 74, cancel->y);  // between Cancel and Start
        pa.fields[0] = "NoText";
        pa.fields.resize(formats::UilWidget::fixedFields("BUTTON"));
        pa.fields[7] = "but3_up";  // the wide art (community tabs)
        pa.fields[8] = "but3_dn";
        pa.fields.push_back("D2kCyclePlayAs");
        ws.push_back(pa);
        formats::UilWidget yh = pa;  // "Your house" (not original): the same wide button, right of "As:"
        yh.name = "yourHouse";
        yh.x = 320 - 69 + 74;
        yh.fields.back() = "D2kCycleYourHouse";
        ws.push_back(yh);
        return &customPage_;
    }
    return UilPageStack::page(menu);
}

bool OriginalMenus::special(const std::string& menu) {
    // The Original front end and mods may use either name for their settings button.
    if (menu == "SETTINGS" || menu == "OPTIONS" || menu == "SOUNDOPTIONS" || menu == "D2K_LANGUAGE") {
        action_.kind = OriginalMenuAction::Options;
        return true;
    }
    if (menu == "HOUSESELECTION") {
        action_.kind = OriginalMenuAction::Campaign;
        return true;
    }
    // MULTIPLAYERTYPE: Network (IPXLOBBY) and Internet (INETLOGON) lead to our Multiplayer pages (LAN discovery /
    // direct IP; docs/multiplayer.md "Graphics: Original"): the same lobby as the Enhanced front end.
    if (menu == "IPXLOBBY" || menu == "INETLOGON") {
        action_.kind = OriginalMenuAction::Multiplayer;
        action_.slot = menu == "IPXLOBBY" ? 0 : 1;
        return true;
    }
    if (menu == "LOBBY_SCREEN") {  // FUN_004738b0 case 1: GameType 1 -> SKIRMISH
        jump("SKIRMISH");
        return true;
    }
    if (menu == "09L_Page_4") {  // Gruntmods' "Select Mission" target: the mission select page
        jump("LOADMISSION");
        return true;
    }
    if (menu == "LOAD") {  // FUN_004738b0 case 5: no saved games -> NO_SAVED_GAMES
        bool any = false;
        for (const SaveSlot& s : listSaveSlots()) any = any || s.used;
        if (!any) {
            jump("NO_SAVED_GAMES");
            return true;
        }
    }
    if (menu == "D2K_DATAFOLDER") {
        action_.kind = OriginalMenuAction::DataDir;
        return true;
    }
    if (menu == "D2K_ARTPACK") {
        action_.kind = OriginalMenuAction::ArtPack;
        return true;
    }
    return false;
}

void OriginalMenus::stackEmpty() { setStack({"MAINMENU"}); }

void OriginalMenus::enter(const std::string& menu, UilState& s) {
    enterCommunity(menu, s);
    if (menu == "HOUSESELECTION") {
        // Only below our own campaign's page (openCommunityCampaign): back on it = the campaign
        // screens' house selection. (frame() clears the action set while the stack is being built.)
        action_.kind = OriginalMenuAction::Campaign;
    } else if (menu == "DIFFICULTY" || menu == "DIFFICULTY2") {
        for (int i = 0; i < 3; ++i) s.checks[kDifficultyChecks[i]] = settings_.skirmishDifficulty == i;
    } else if (menu == "SKIRMISH") {
        enterSkirmish(s);
    } else if (menu == "LOAD") {
        slots_.clear();
        UilList& l = s.lists["loadListBox"];
        std::int64_t newest = INT64_MIN;
        for (const SaveSlot& sl : listSaveSlots(true)) {  // (with the autosaves)
            if (!sl.used) continue;
            if (sl.valid && sl.meta.savedAt > newest) {
                newest = sl.meta.savedAt;
                l.sel = int(slots_.size());
            }
            slots_.push_back(sl);
            l.rows.push_back(slotTitle(sl, formats::lang::activeCodepage() == formats::lang::kUtf8) + "  " + slotDetail(sl));
            l.dim.push_back(!sl.valid);
            l.white.push_back(sl.valid && !isCampaignMapSave(sl));  // FUN_00475a00: battle saves in White
        }
        if (l.sel < 0 && !slots_.empty()) l.sel = 0;
    } else if (menu == "D2K_CUSTOMMISSIONS") {
        UilList& l = s.lists["missionList"];
        if (catalog_)
            for (const auto& m : catalog_->custom) l.rows.push_back(m.name.empty() ? m.map : m.name);
        l.sel = l.rows.empty() ? -1 : std::clamp(customSel_, 0, int(l.rows.size()) - 1);
        l.top = std::max(0, l.sel - 8);
        s.lists["briefList"].selectable = false;
        briefFor_ = -1;
        fillCustomBriefing(s);
    } else if (menu == "CREDITS") {
        creditsPos_ = 0;
        creditsLast_ = 0;
        creditsEndAt_ = 0;
    }
}

// The briefing list of the custom missions page: name, author / map, then the briefing text.
void OriginalMenus::fillCustomBriefing(UilState& s) {
    const int sel = s.lists["missionList"].sel;
    if (sel == briefFor_) return;
    briefFor_ = sel;
    UilList& b = s.lists["briefList"];
    b.rows.clear();
    b.dim.clear();
    b.top = 0;
    b.selectable = false;
    if (!catalog_ || sel < 0 || sel >= int(catalog_->custom.size())) return;
    const MissionInfo& m = catalog_->custom[std::size_t(sel)];
    constexpr float kW = 292 - 26;  // list width less the scroll bar
    for (auto& line : wrapLines(m.name.empty() ? m.map : m.name, kW)) b.rows.push_back(line);
    std::string sub = m.map;
    if (!m.author.empty()) sub = "by " + m.author + "  (" + m.map + ")";
    for (auto& line : wrapLines(sub, kW)) {
        b.rows.push_back(line);
        b.dim.resize(b.rows.size(), false);
        b.dim.back() = true;
    }
    b.rows.push_back("");
    for (auto& line : wrapLines(m.briefing.empty() ? std::string(trBitmapUi("(No briefing text.)")) : m.briefing, kW))
        b.rows.push_back(line);
    b.dim.resize(b.rows.size(), false);
}

void OriginalMenus::openCustomMissions(int sel) {
    customSel_ = std::max(0, sel);
    setStack({"MAINMENU", "LOADMISSION", "D2K_CUSTOMMISSIONS"});
}

void OriginalMenus::enterSkirmish(UilState& s) {
    s.setEdit("nameEdit", settings_.playerName);
    s.focus = "nameEdit";  // EDITBOXFOCUS
    UilList& maps = s.lists["mapList"];
    if (catalog_) {
        for (std::size_t i = 0; i < catalog_->skirmish.size(); ++i) {
            const auto& m = catalog_->skirmish[i];
            const bool large = mapClass(m.info) != game::MapClass::Original;
            const auto size = large ? std::to_string(m.info.width) + "x" + std::to_string(m.info.height) + "  " : "";
            maps.rows.push_back(size + m.name);
            if (catalog_->skirmish[i].stem == settings_.skirmishMap) maps.sel = int(i);
        }
    }
    if (maps.sel < 0 && !maps.rows.empty()) maps.sel = 0;
    const int visible = 7;
    maps.top = std::max(0, maps.sel - visible / 2);
    s.values["unitCountBar"] = settings_.skirmishUnits;
    s.values["techLevelBar"] = settings_.skirmishTech;
    s.values["creditBar"] = settings_.skirmishCredits;
    s.values["aiBar"] = settings_.skirmishAi;
    s.values["wormsCheck"] = settings_.skirmishWorms;
    s.checks["crateCheck"] = settings_.skirmishCrates;
    for (int i = 0; i < 3; ++i) s.checks[kHouseChecks[i]] = settings_.skirmishHouse == i;
    for (int i = 0; i < 3; ++i) s.checks[kDifficultyChecks[i]] = settings_.skirmishDifficulty == i;
    for (const auto& [name, c] : kColourChecks) s.checks[name] = settings_.skirmishColour == c;
}

const SkirmishMap* OriginalMenus::selectedMap() const {
    if (!catalog_) return nullptr;
    auto it = states_.find("SKIRMISH");
    if (it == states_.end()) return nullptr;
    auto l = it->second.lists.find("mapList");
    if (l == it->second.lists.end()) return nullptr;
    const int sel = l->second.sel;
    return sel >= 0 && sel < int(catalog_->skirmish.size()) ? &catalog_->skirmish[std::size_t(sel)] : nullptr;
}

void OriginalMenus::overrides(const std::string& menu, UilOverrides& ov) {
    communityOverrides(menu, ov);
    playAsOverrides(menu, ov);
    if (menu == "MAINMENU") {
        ov.hidden.insert("startNewGame");  // CInterface__Create removes it (debug builds only)
    } else if (menu == "MULTIPLAYERTYPE") {
        ov.disabled.insert("serialModem");  // (no serial / modem play; Network and Internet open our Multiplayer pages)
    } else if (menu == "SKIRMISH") {
        ov.hidden.insert("tooltip");
        ov.utf8Edits.insert("nameEdit");
        if (const auto* kit = skirmishPage_.find("startKit"); kit && skirmishPage_.find("startKitLabel")) {
            ov.text["startKitLabel"] = ui_.ellipsize(trBitmapUi("Start kit"), skirmishPage_.find("startKitLabel")->w - 2, 1);
            ov.text["startKit"] = ui_.ellipsize(trBitmapUi(game::startKit(settings_.skirmishKit).name), kit->w - 4, 1);
        }
        if (const char* money = render::skirmishCreditsOverride(activeLanguage())) ov.text["credits"] = money;
        // The original page keeps its three house boxes; the Emperor (not original, picked in the Enhanced lobby) shows by
        // name with no box ticked, until one of the three is picked here.
        ov.text["sideName"] = trBitmapUi(settings_.skirmishHouse == 3 ? "Emperor" : kHouseNames[std::clamp(settings_.skirmishHouse, 0, 2)]);
        // GetStringIfValue..Init gNetCrates / gNetWorms
        ov.text["crates"] = res_.text(settings_.skirmishCrates ? "CratesOn" : "CratesOff");
        static const char* const kWorms[4] = {"WormsOff", "WormsLow", "WormsMedium", "WormsHigh"};
        ov.text["worms"] = res_.text(kWorms[std::clamp(settings_.skirmishWorms, 0, 3)]);
        const SkirmishMap* m = selectedMap();
        if (!m) {
            ov.disabled.insert("start");
        } else if (const auto issue = mapIssue(m->info, settings_.threeD()); !issue.empty()) {
            ov.disabled.insert("start");
            ov.text["chosenMap"] = m->info.complete ? mapLimitHint(settings_.threeD()) : issue;
        } else if (mapClass(m->info) == game::MapClass::Experimental) {
            ov.text["chosenMap"] = std::string(trBitmapUi("Experimental")) + " - " + trBitmapUi("Modern AI only");
        } else {
            ov.text["chosenMap"] = m->name;
        }
    } else if (menu == "LOADMISSION") {
        for (const char* b : {"atmis", "hkmis", "odmis", "Survival"}) ov.hidden.insert(b);  // test missions / Gruntmods survival
        ov.text["customMissions"] = trBitmapUi("Community");
        if (!catalog_ || catalog_->custom.empty()) ov.disabled.insert("customMissions");
        if (const formats::UilPage* p = page(menu); p && catalog_) {
            for (const auto& w : p->widgets) {
                if (w.kind != "BUTTON") continue;
                for (const auto& c : w.commands()) {
                    if (c.rfind("LoadMission ", 0) != 0) continue;
                    const std::string want = lower(c.substr(12)) + ".map";
                    bool found = false;
                    for (const auto& list : catalog_->campaign)
                        for (const auto& mi : list) found = found || lower(mi.map) == want;
                    if (!found) ov.disabled.insert(w.name);
                }
            }
        }
    } else if (menu == "D2K_CUSTOMMISSIONS") {
        const int n = catalog_ ? int(catalog_->custom.size()) : 0;
        ov.text["title"] = std::string(trBitmapUi("CUSTOM MISSIONS")) + " (" + std::to_string(n) + ")";
        ov.text["start"] = trBitmapUi("Start");
        const auto it = states_.find(menu);
        const int sel = it == states_.end() ? -1 : it->second.lists.count("missionList") ? it->second.lists.at("missionList").sel : -1;
        if (sel < 0 || sel >= n) ov.disabled.insert("start");
    } else if (menu == "LOAD") {
        const auto it = states_.find("LOAD");
        int sel = -1;
        if (it != states_.end()) {
            auto l = it->second.lists.find("loadListBox");
            if (l != it->second.lists.end()) sel = l->second.sel;
        }
        if (sel < 0 || sel >= int(slots_.size()) || !slots_[std::size_t(sel)].valid) ov.disabled.insert("loadGame");
    }
}

std::string OriginalMenus::escapeButton(const std::string& menu) const {
    if (menu == "MAINMENU") return kTVOS ? std::string() : "exit";  // (Apple TV: Menu / B never quits the app)
    if (menu == "CREDITS") return {};
    return UilPageStack::escapeButton(menu);
}

void OriginalMenus::command(const std::string& menu, const std::string& op, const std::string& arg) {
    if (communityCommand(menu, op, arg)) return;
    if (op == "D2kCyclePlayAs") {
        if (!playAs_.empty()) playAsSel_ = (playAsSel_ + 1) % int(playAs_.size());
        yourHouseSel_ = 0;  // (another side: its own house again)
        return;
    }
    if (op == "D2kCycleYourHouse") {
        yourHouseSel_ = (yourHouseSel_ + 1) % 3;
        return;
    }
    if (op == "SetValueECTo" && arg == "gGameState GameStateQuit") {
        action_.kind = OriginalMenuAction::Quit;
    } else if (op == "StartGame") {
        startSkirmish();
    } else if (op == "UILoadGame") {
        const UilList& l = state("LOAD").lists["loadListBox"];
        if (l.sel >= 0 && l.sel < int(slots_.size()) && slots_[std::size_t(l.sel)].valid) {
            action_.kind = OriginalMenuAction::Load;
            action_.slot = slots_[std::size_t(l.sel)].index;
        }
    } else if (op == "LoadMission") {
        action_.kind = OriginalMenuAction::CampaignMission;
        action_.mission = arg;
    } else if (op == "D2kStartCustomMission") {
        const int sel = state("D2K_CUSTOMMISSIONS").lists["missionList"].sel;
        if (catalog_ && sel >= 0 && sel < int(catalog_->custom.size())) {
            customSel_ = sel;
            action_.kind = OriginalMenuAction::CustomMission;
            action_.slot = sel;
        }
    } else if (op == "D2kCycleStartKit") {
        settings_.skirmishKit = (settings_.skirmishKit + 1) % game::kStartKitLevels;
    }
}

void OriginalMenus::widgetEvent(const std::string& menu, const UilEvents& ev, UilState& s) {
    communityEvent(menu, ev, s);
    if (menu == "DIFFICULTY" || menu == "DIFFICULTY2" || menu == "SKIRMISH") {
        for (int i = 0; i < 3; ++i)
            if (ev.checked == kDifficultyChecks[i]) settings_.skirmishDifficulty = i;  // SetValueU2To gDifficultyLevel
    }
    if (menu == "SKIRMISH") {
        for (int i = 0; i < 3; ++i)
            if (ev.checked == kHouseChecks[i]) settings_.skirmishHouse = i;
        for (const auto& [name, c] : kColourChecks)
            if (ev.checked == name) settings_.skirmishColour = c;
        if (ev.checked == "crateCheck") settings_.skirmishCrates = s.checks["crateCheck"];
        if (ev.checked == "wormsCheck") settings_.skirmishWorms = s.values["wormsCheck"];
        if (ev.changed == "unitCountBar") settings_.skirmishUnits = s.values["unitCountBar"];
        if (ev.changed == "techLevelBar") settings_.skirmishTech = s.values["techLevelBar"];
        if (ev.changed == "creditBar") settings_.skirmishCredits = s.values["creditBar"];
        if (ev.changed == "aiBar") settings_.skirmishAi = s.values["aiBar"];
        if (ev.edited == "nameEdit") settings_.playerName = s.edits["nameEdit"];
        if (ev.selected == "mapList")
            if (const SkirmishMap* m = selectedMap()) settings_.skirmishMap = m->stem;
    } else if (menu == "LOAD") {
        if (!ev.activated.empty()) command(menu, "UILoadGame", "loadListBox");
    } else if (menu == "D2K_CUSTOMMISSIONS") {
        if (ev.selected == "missionList" || !ev.activated.empty()) fillCustomBriefing(s);
        if (ev.activated == "missionList") command(menu, "D2kStartCustomMission", "");
    }
}

void OriginalMenus::startSkirmish() {
    const SkirmishMap* m = selectedMap();
    if (!m || !mapIssue(m->info, settings_.threeD()).empty()) return;
    settings_.skirmishMap = m->stem;
    action_.kind = OriginalMenuAction::Start;
    GameStart& s = action_.start;
    s = {};
    s.map = m->file;
    s.skirmish = true;
    s.title = std::string(trBitmapUi("Skirmish")) + " - " + uiUtf8(splitMapLabel(*m).first);
    if (mapClass(m->info) == game::MapClass::Experimental) s.modernAiRule = 1;
    s.sk.playerHouse = settings_.skirmishHouse;
    // gNetAIPlayers 1..5 on the page; a map has spawn points for maxPlayers - 1 opponents.
    s.sk.aiPlayers = std::clamp(settings_.skirmishAi, 1, std::max(1, m->maxPlayers - 1));
    s.sk.techLevel = settings_.skirmishTech;
    s.sk.startingCredits = std::uint32_t(settings_.skirmishCredits);
    s.sk.difficulty = settings_.skirmishDifficulty;
    s.sk.unitCount = settings_.skirmishUnits;
    if (skirmishPage_.find("startKit") && skirmishPage_.find("startKitLabel")) s.readyBasesRule = settings_.skirmishKit;
    s.sk.worms = settings_.skirmishWorms;
    s.sk.crates = settings_.skirmishCrates;
    s.sk.playerColor = settings_.skirmishColour;
}

// ---- credits (CreateCredits 0x43d2a0, FUN_0043d520 per frame) -----------------------------
// Lines 15 px apart (font 10 + 5) between CreditsScreenTop 50 and Bottom 350, centred in
// CreditsScreenWidth 640; the top and bottom tenth fade (White at (distance << 5) / 30); the
// text moves up 1 px whenever more than 10 ms passed; at the end a 2 s pause, then again.
void OriginalMenus::drawCredits(const UiStage& st, bool top) {
    constexpr int kTop = 50, kBottom = 350, kLine = 15, kFade = (kBottom - kTop) / 10;
    const Uint64 now = SDL_GetTicks();
    const double total = double(kLine) * double(credits_.size());
    if (creditsLast_ == 0) creditsLast_ = now;
    if (creditsPos_ < total) {
        creditsPos_ += double(now - creditsLast_) / 11.0;
        if (creditsPos_ >= total) creditsEndAt_ = now;
    } else if (now - creditsEndAt_ > 2000) {
        creditsPos_ = 0;
    }
    creditsLast_ = now;
    const int pos = int(creditsPos_);
    const int first = pos / kLine;
    for (int i = first; i < int(credits_.size()); ++i) {
        const int y = kTop - pos % kLine + (i - first) * kLine;
        if (y >= kBottom) break;
        if (y <= kTop || credits_[std::size_t(i)].empty()) continue;
        int level = 32;
        if (y > kBottom - kFade) level = std::min(kFade, kBottom - y) * 32 / kFade;
        else if (y < kTop + kFade) level = std::min(kFade, y - kTop) * 32 / kFade;
        const auto c = static_cast<unsigned char>(255 * level / 32);
        UilView::text(ui_, st, credits_[std::size_t(i)], 320, float(y), {c, c, c, 255}, 1);
    }
    if (top && (ui_.clicked() || ui_.takeBack() || ui_.takeActivate())) back();
}

// ---- skirmish result (FUN_0043dcb0) ---------------------------------------------------------

void OriginalMenus::openScore(const game::ScoreInput& in) {
    score_.clear();
    // The sides taking part; sums for the score.
    std::uint32_t U = 0, B = 0, S = 0;
    int n = 0;
    for (int i = 0; i < 8; ++i) {
        const game::ScoreSide& sd = in.sides[std::size_t(i)];
        if (!sd.participates) continue;
        SkirmishScoreRow r;
        r.name = i == in.mySide ? settings_.playerName : res_.text("UI_Computer");
        if (r.name.empty()) r.name = i == in.mySide ? "Player" : "Computer";
        r.house = sd.house == game::kSkirmishEmperor ? sd.house : std::clamp(sd.house, 0, 2);
        r.colour = std::clamp(sd.colour, 0, 7);
        r.unitsLost = sd.unitsLost;
        r.buildingsLost = sd.buildingsLost;
        r.spice = sd.spiceHarvested;
        r.unitsKilled = sd.unitsKilled;
        r.buildingsKilled = sd.buildingsKilled;
        U += std::uint32_t(r.unitsLost);
        B += std::uint32_t(r.buildingsLost);
        S += std::uint32_t(r.spice);
        ++n;
        score_.push_back(r);
    }
    // Score per row: units (U - lost) * n * 150 / U - kills, buildings likewise with 100,
    // spice * n * 50 / S (0 for a category nobody scored in); rows sorted by it, best first.
    for (auto& r : score_) {
        const std::int64_t nu = n;
        const std::int64_t a = U ? (std::int64_t(U) - r.unitsLost) * nu * 150 / std::int64_t(U) : 0;
        const std::int64_t b = B ? (std::int64_t(B) - r.buildingsLost) * nu * 100 / std::int64_t(B) : 0;
        const std::int64_t c = S ? std::int64_t(r.spice) * nu * 50 / std::int64_t(S) : 0;
        r.score = int((a - r.unitsKilled) + (b - r.buildingsKilled) + c);
    }
    std::stable_sort(score_.begin(), score_.end(), [](const auto& x, const auto& y) { return x.score > y.score; });
    setStack({"MAINMENU", "MULTIPLAYERTYPE", "SCORE"});
}

void OriginalMenus::drawScore(const UiStage& st) {
    const render::Colour white = res_.colour("White"), grey = res_.colour("LGrey");
    auto centred = [&](const std::string& s, int x, int y, int w, int h, render::Colour c) {
        UilView::text(ui_, st, s, float(x) + w / 2.0f, float(y) + std::round((h - ui_.textHeight(1)) / 2), c, 1);
    };
    centred(res_.text("TitlePracticeScore"), 20, 20, 600, 25, white);
    centred(res_.text("PlayerNames"), 87, 53, 150, 24, white);
    centred(res_.text("Casualties"), 235, 53, 133, 24, white);
    centred(res_.text("Buildings"), 368, 53, 124, 24, white);
    centred(res_.text("Spice"), 492, 53, 59, 24, white);
    centred(res_.text("Inflicted"), 235, 77, 69, 24, white);
    centred(res_.text("Received"), 304, 77, 64, 24, white);
    centred(res_.text("Lost"), 368, 77, 60, 24, white);
    centred(res_.text("Destroyed"), 428, 77, 64, 24, white);
    centred(res_.text("Harvested"), 492, 77, 58, 24, white);
    int y = 101;
    for (const auto& r : score_) {
        const auto mark = st.r(87, float(y + 1), 24, 24);
        if (r.house == game::kSkirmishEmperor)
            setup_ui::badge(ui_, mark, r.house);
        else if (const render::Texture* t = res_.image(kScoreIcon[r.house]))
            ui_.image(t->get(), mark);
        const render::Colour nc = res_.colour("NetColour" + std::to_string(r.colour));
        UilView::text(ui_, st, ui_.ellipsize(r.name, 124, 1), 113, float(y) + std::round((24 - ui_.textHeight(1)) / 2), nc);
        centred(std::to_string(r.unitsKilled), 235, y, 69, 24, grey);
        centred(std::to_string(r.unitsLost), 304, y, 64, 24, grey);
        centred(std::to_string(r.buildingsLost), 368, y, 60, 24, grey);
        centred(std::to_string(r.buildingsKilled), 428, y, 64, 24, grey);
        centred(std::to_string(r.spice), 492, y, 58, 24, grey);
        y += 24;
    }
}

void OriginalMenus::drawExtra(const std::string& menu, const UiStage& st, bool top) {
    if (menu == "CREDITS") drawCredits(st, top);
    else if (menu == "SCORE") drawScore(st);
    else if (menu == "MAINMENU") {
        // Not original: our version, one line above the page's own "V 1.06" (TEXTBOX_R versionnumber at 535, 385,
        // 100 x 15, Black), right-aligned to the same edge, in the same font and colour (ROADMAP 0.0.4).
        const float h = ui_.textHeight(1);
        const float y = 385.0f + std::max(0.0f, (15.0f - h) / 2) - h - 1;
        UilView::text(ui_, st, std::string("OpenD2K v") + appVersion(), 635, y, res_.colour("Black"), 2);
    }
}

// ---- frame -------------------------------------------------------------------------------------

OriginalMenuAction OriginalMenus::frame() {
    action_ = {};
    res_.setSmooth(false);
    st_ = UiStage::fit(r_, false);
    SDL_SetRenderDrawColor(r_, 0, 0, 0, 255);
    SDL_RenderClear(r_);
    if (stack_.empty()) setStack({"MAINMENU"});
    drawPages(st_);
    if ((action_.kind == OriginalMenuAction::CustomMission || action_.kind == OriginalMenuAction::CommunityMission) &&
        catalog_ && action_.slot >= 0 && action_.slot < int(catalog_->custom.size()) &&
        catalog_->custom[std::size_t(action_.slot)].map == playAsMap_ && playAsSel_ > 0 &&
        playAsSel_ < int(playAs_.size()))
        action_.playAsSide = playAs_[std::size_t(playAsSel_)].side;
    if ((action_.kind == OriginalMenuAction::CustomMission || action_.kind == OriginalMenuAction::CommunityMission) &&
        catalog_ && action_.slot >= 0 && action_.slot < int(catalog_->custom.size()) &&
        catalog_->custom[std::size_t(action_.slot)].map == playAsMap_ && yourHouseSel_ > 0 && !playAs_.empty()) {
        const auto houses = yourHouseChoices(playAs_[std::size_t(std::clamp(playAsSel_, 0, int(playAs_.size()) - 1))].house);
        if (yourHouseSel_ < int(houses.size())) action_.yourHouse = houses[std::size_t(yourHouseSel_)];
    }
    return action_;
}

// --- Play as (not original) ---------------------------------------------------------------

bool OriginalMenus::playAsPage(const std::string& menu) {
    return menu == "D2K_CUSTOMMISSIONS" || menu == "D2K_COMMUNITY" || menu == "D2K_COMMUNITYCAMPAIGN";
}

void OriginalMenus::playAsOverrides(const std::string& menu, UilOverrides& ov) {
    if (!playAsPage(menu)) return;
    const MissionInfo* m = playAsMission(menu);
    if (!m) {
        ov.hidden.insert("playAs");
        ov.hidden.insert("yourHouse");
        return;
    }
    if (m->map != playAsMap_) {
        playAsMap_ = m->map;
        playAsSel_ = 0;
        yourHouseSel_ = 0;
        playAs_ = playAsOptions(dataDir_, m->map);
    }
    // "Your house" (not original): "House: Ordos" cycles the great houses for the side played.
    const std::vector<int> houses =
        playAs_.empty() ? std::vector<int>{} : yourHouseChoices(playAs_[std::size_t(std::clamp(playAsSel_, 0, int(playAs_.size()) - 1))].house);
    if (houses.empty()) {
        ov.hidden.insert("yourHouse");
    } else {
        yourHouseSel_ = std::clamp(yourHouseSel_, 0, int(houses.size()) - 1);
        ov.text["yourHouse"] = formats::lang::toCodepage(render::trf("House: %s", render::tr(houseName(houses[std::size_t(yourHouseSel_)]))),
                                                         formats::lang::activeCodepage());
    }
    if (playAs_.size() <= 1) {
        ov.hidden.insert("playAs");
        return;
    }
    playAsSel_ = std::clamp(playAsSel_, 0, int(playAs_.size()) - 1);
    const PlayAsOption& o = playAs_[std::size_t(playAsSel_)];
    // "As: Harkonnen", "As: Ordos 2" when sides share a house.
    int same = 0;
    for (const auto& p : playAs_) same += p.house == o.house;
    std::string t = formats::lang::activeCodepage() == formats::lang::kUtf8
                        ? std::string(render::tr("Play as")) + "：" + render::tr(houseName(o.house))
                        : std::string("As: ") + houseName(o.house);
    if (same > 1) t += " " + std::to_string(o.side);
    ov.text["playAs"] = t;
}

bool OriginalMenus::openByName(const std::string& name) {
    if (name == "main") setStack({"MAINMENU"});
    else if (name == "difficulty") setStack({"MAINMENU", "DIFFICULTY"});
    else if (name == "select-mission") setStack({"MAINMENU", "LOADMISSION"});
    else if (name == "custom-missions" || name == "original-community-maps") openCommunity(1, 0);
    else if (name == "original-community") openCommunity(0, 0);
    else if (name == "original-community-campaign") {
        int pick = 0;  // a campaign with arcs if there is one (a representative page)
        if (catalog_)
            for (int i = 0; i < int(catalog_->community.size()); ++i)
                if (catalog_->community[std::size_t(i)].chapters > 0) pick = i;
        openCommunityCampaign(pick, -1);
    }
    else if (name == "mptype") setStack({"MAINMENU", "MULTIPLAYERTYPE"});
    else if (name == "skirmish") setStack({"MAINMENU", "MULTIPLAYERTYPE", "SKIRMISH"});
    else if (name == "load") { setStack({"MAINMENU"}); jump("LOAD"); }
    else if (name == "no-saves") setStack({"MAINMENU", "NO_SAVED_GAMES"});
    else if (name == "credits") {
        setStack({"MAINMENU", "CREDITS"});
        creditsPos_ = 15.0 * 30;  // some text on screen
        creditsLast_ = SDL_GetTicks();
    } else if (name == "skirmish-score") {
        game::ScoreInput in;
        in.mySide = 0;
        in.sides[0] = {true, 0, 14, 3, 6200, 41, 11, 0};
        in.sides[1] = {true, 1, 37, 8, 2600, 9, 2, 1};
        in.sides[2] = {true, 2, 22, 5, 3100, 23, 3, 2};
        if (settings_.skirmishHouse == game::kSkirmishEmperor)
            in.sides[3] = {true, game::kSkirmishEmperor, 21, 6, 4800, 14, 2, 3};
        openScore(in);
    } else {
        return false;
    }
    return true;
}

}  // namespace d2k::platform
