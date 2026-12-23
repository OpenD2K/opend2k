// Multiplayer pages of the Enhanced front end (docs/multiplayer.md "Phase C"): the Multiplayer page
// (host a game: name, mode, port, map / mission with its preview; join a game: the LAN games found by
// discovery, or an address) and the lobby (players, computer players, the host's rules shown to
// everyone, chat, ready / start). The connection is a NetConnect (platform/net_game.hpp); when its
// game starts the App takes it (MenuResult::NetStart, Menu::takeNet).

#include "platform/wifi_receive.hpp"
#include "formats/mod_layer.hpp"  // ~Menu: the Wi-Fi receiver
#include "platform/menu.hpp"
#include "editor/workshop_store.hpp"
#include "platform/map_labels.hpp"
#include "platform/menu_starts.hpp"
#include "game/start_kit.hpp"
#include "platform/text_input.hpp"

#include "common/utf8.hpp"
#include "formats/content_manifest.hpp"
#include "formats/io.hpp"
#include "formats/mission_ini.hpp"
#include "formats/map.hpp"
#include "formats/mis.hpp"
#include "net/discovery.hpp"
#include "net/lobby_memory.hpp"
#include "net/protocol.hpp"
#include "platform/campaign_screens.hpp"
#include "platform/data_dir.hpp"
#include "platform/movies.hpp"
#include "platform/language.hpp"
#include "platform/game_options.hpp"
#include "platform/mp_start.hpp"
#include "platform/net_game.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "render/ttf_font.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <map>
#include <set>
#include <thread>

namespace d2k::platform {

namespace {

using render::tr;
using render::trf;

// Starting credits: the original lobbies' slider (UI_DATA Skirmish.uil / hostMP2.uil ... VALUEBAR creditBar
// "2500 7000 500") = 2500..7000 in steps of 500; 1000 and 10000 / 15000 / 20000 are our extras (not original;
// CTLN7, Discord 2026-12-02). A saved amount not in the list (0.0.4 offered 7500) picks the nearest entry.
const std::vector<int> kMpCredits = {1000, 2500, 3000, 3500, 4000, 4500, 5000, 5500, 6000, 6500, 7000, 10000, 15000, 20000};
const std::vector<int> kMpPauses = {0, 1, 3, 5, game::kUnlimitedPauses};
const std::vector<int> kMpPauseMax = {0, 30, 60};

Colour colourSwatch(int c) { return setup_ui::swatch(c); }
// The swatch of a lobby row: its free colour, else the preset's.
Colour rowSwatch(const net::LobbyPlayer& p) {
    if (!p.customRgb) return colourSwatch(p.color);
    return Colour{std::uint8_t(p.customRgb >> 16 & 255), std::uint8_t(p.customRgb >> 8 & 255), std::uint8_t(p.customRgb & 255), 255};
}
// The co-op partner's house names (the Emperor and the Mercenaries are free-choice houses of the own base).
const char* coopHouseName(int house) {
    switch (house) {
        case 3: return "Emperor";
        case 6: return "Mercenaries";
        default: return kHouseNames[std::clamp(house, 0, 2)];
    }
}

const char* colourName(int c) {
    static const char* const k[8] = {"Blue", "Red", "Green", "Purple", "Grey", "Brown", "Gold", "White"};
    return k[c & 7];
}
const char* modeName(net::LobbyMode m) {
    switch (m) {
    case net::LobbyMode::Versus: return "Versus";
    case net::LobbyMode::CoopSkirmish: return "Co-op skirmish";
    case net::LobbyMode::CoopCampaign: return "Co-op mission";
    }
    return "";
}

std::map<std::string, CoopMissionInfo>& missionCache() {
    static std::map<std::string, CoopMissionInfo> c;
    return c;
}

// The co-op modes (game/coop.hpp) as shown: the label, and why a mode is not offered (translated).
std::string coopModeLabel(const net::LobbySettings& set, game::CoopMode m) {
    switch (m) {
    case game::CoopMode::Shared: return tr("Shared base");
    case game::CoopMode::Ally: return set.allySide >= 0 ? trf("Play the ally (%s)", tr(houseName(set.allyHouse))) : std::string(tr("Play the ally"));
    case game::CoopMode::OwnBase: return tr("Own base");
    }
    return {};
}
std::string coopReasonTr(const net::LobbySettings& set, game::CoopMode m) {
    switch (static_cast<game::CoopReason>(set.coopReason[static_cast<std::size_t>(m)])) {
    case game::CoopReason::None: return {};
    case game::CoopReason::NoAlly: return tr("No allied side in this mission");
    case game::CoopReason::HarvestGoal: return tr("This mission's goal is to harvest spice; a second base would make it trivial");
    case game::CoopReason::NoBase: return tr("The player starts without a base");
    case game::CoopReason::NoFreeSide: return tr("All eight sides are used by this mission");
    case game::CoopReason::NoSpace:
        return trf("Not enough free buildable space on this map for a second base (largest safe area %d cells, needs %d)", set.coopReasonArg,
                   game::coop_rules::kMinCells);
    case game::CoopReason::TooFar:
        return trf("The only free buildable space is too far from the player's base (%d cells away, at most %d)", set.coopReasonArg,
                   game::coop_rules::kOwnBaseMaxDist);
    case game::CoopReason::Disabled: return tr("Not offered for this mission");
    case game::CoopReason::Unsafe: return tr("The free buildable space within reach is too close to the enemy");
    }
    return {};
}

int indexOf(const std::vector<int>& v, int value, int fallback) {
    for (std::size_t i = 0; i < v.size(); ++i)
        if (v[i] == value) return static_cast<int>(i);
    return fallback;
}

// The lobby rules a game was played with (docs/multiplayer.md "Lobby rules"), as label / value rows (translated).
// network false: a split screen game, without the rows only network games have (pauses, leaver, delay, day / night sync).
std::vector<std::pair<std::string, std::string>> mpRulesRows(const game::MpStart& m, bool network = true) {
    namespace r = game::mp_rules;
    std::vector<std::pair<std::string, std::string>> out;
    auto onOff = [&](const char* label, std::uint32_t bit, const char* off, const char* on) {
        out.emplace_back(tr(label), tr((m.rules & bit) ? on : off));
    };
    const bool coop = !m.campaign() && m.humanSideCount() < m.humanCount();
    out.emplace_back(tr("Mode"), tr(!network ? "Split screen" : m.campaign() ? "Co-op mission" : coop ? "Co-op skirmish" : "Versus"));
    out.emplace_back(tr(m.campaign() ? "Mission" : "Map"), m.campaign() ? m.mission : m.map);
    if (m.campaign()) {
        out.emplace_back(tr("Difficulty"), tr(m.difficulty == 0 ? "Easy" : m.difficulty == 2 ? "Hard" : "Normal"));
        onOff("AI", r::kModernAi, "Original", "Modern");
    } else {
        out.emplace_back(tr("Starting credits"), std::to_string(m.startingCredits));
        out.emplace_back(tr("Tech level"), std::to_string(m.techLevel));
        out.emplace_back(tr("Start kit"), tr(game::startKit(m.readyBases).name));
        out.emplace_back(tr("Starting units"), std::to_string(m.unitCount));
        out.emplace_back(tr("Worms"), tr(m.worms == 0 ? "Off" : m.worms == 1 ? "Low" : m.worms == 2 ? "Medium" : "High"));
        out.emplace_back(tr("Crates"), tr(m.crates ? "On" : "Off"));
        out.emplace_back(tr("AI difficulty"), tr(m.difficulty == 0 ? "Easy" : m.difficulty == 2 ? "Hard" : "Normal"));
        onOff("AI", r::kModernAi, "Original", "Modern");  // (next to the difficulty: the computer players' behaviour)
    }
    out.emplace_back(tr("Game speed"), Settings::speedLabels()[Settings::speedStep(m.gameSpeed)]);
    onOff("Unit movement", r::kModernMovement, "Original", "Modern");
    onOff("Fog of war", r::kFogOfWar, "Off", "On");
    onOff("Infantry turns", r::kInfantryTurns, "Original", "On the move");
    onOff("Veterancy", r::kVeterancy, "Off", "On");
    onOff("Factory queues", r::kFactoryQueues, "Shared", "Independent");
    onOff("Delivery retries", r::kStarportRetry, "Off", "On");
    onOff("Build on top row", r::kBuildTopRow, "Off", "On");
    onOff("Wall repair", r::kWallRepair, "Off", "On");
    {
        out.emplace_back(tr("Starport order limit"), starportLimitName(r::starportLimitOf(m.rules)));
    }
    // 0.0.7 rules (not original): Build speed (DaveKing12345, #86), Multiplayer-only units (DaveKing12345, #88),
    // Idle harvesters (MrChaser and strategyfun), Start positions (Pirate667; skirmish only).
    out.emplace_back(tr("Build speed"), buildSpeedNames()[static_cast<std::size_t>(buildSpeedIndex(r::buildSpeedOf(m.rules)))]);
    if (!m.campaign()) onOff("Multiplayer-only units", r::kNoMpOnlyUnits, "On", "Off");
    onOff("Idle harvesters", r::kIdleHarvesters, "Original", "Back to work");
    if (!m.campaign()) onOff("Start positions", r::kSharedStarts, "Original", "Shared");
    onOff("Last enemy units", r::kIgnoreLastHarvesters, "Original", "Ignore harvesters");
    onOff("Worms eat thumpers", r::kWormsEatThumpers, "Original", "On");
    onOff("Free harvester", r::kFreeHarvester, "Original", "On");
    onOff("Concrete", r::kNoBuildingDecay, "Original", "Not needed");
    onOff("Firing on the move", r::kFireOnTheMove, "Original", "On");
    out.emplace_back(tr("Building placement"), tr((m.rules2 & game::mp_rules2::kPushInfantry) ? "Push infantry" : "Original"));
    out.emplace_back(tr("Construction"), tr((m.rules2 & game::mp_rules2::kOnSite) ? "On site" : "Original"));
    if (m.campaign() || coop) {  // (co-op only: versus never scales the computer players)
        static const char* const kStrength[] = {"Normal", "Co-op (scaled)", "Hard co-op"};
        out.emplace_back(tr("Enemy strength"), tr(kStrength[r::enemyStrengthOf(m.rules)]));
    }
    if (!coop) {  // (co-op skirmish: one shared side)
        static const char* const kTransfers[] = {"Off", "Units", "Units + credits"};
        out.emplace_back(tr("Transfers to allies"), tr(kTransfers[r::transfersOf(m.rules)]));
    }
    if (!m.campaign()) out.emplace_back(tr("Imperial Guard tank"), tr((m.rules2 & game::mp_rules2::kImperialGuard) ? "On" : "Off"));
    out.emplace_back(tr("Smarter harvesters"), tr((m.rules2 & game::mp_rules2::kSmarterHarvesters) ? "On" : "Off"));
    onOff("Rally points", r::kRallyPoints, "Off", "On");
    out.emplace_back(tr("Repair Pad airlift"), tr((m.rules2 & game::mp_rules2::kRepairAirlift) ? "On" : "Off"));
    onOff("Extended queue", r::kExtendedQueue, "Off", "On");
    onOff("Attack-move", r::kAttackMove, "Off", "On");
    onOff("Unit limit", r::kUnlimitedUnits, "Original", "Unlimited");
    onOff("Tactical pause", r::kTacticalPause, "Off", "On");
    if (!network) return out;
    out.emplace_back(tr("Pauses per player"), m.unlimitedPauses() ? std::string(tr("Unlimited")) : std::to_string(m.pausesPerPlayer));
    if (m.tacticalPause()) {
        out.emplace_back(tr("Who may pause"), tr(m.pauseWho == game::PauseWho::Consent ? "With consent" : "Anyone"));
        out.emplace_back(tr("Longest pause"), m.pauseMaxSec > 0 ? trf("%d s", m.pauseMaxSec) : std::string(tr("No limit")));
        out.emplace_back(tr("Orders while paused"), tr(m.pauseOrders ? "Allowed" : "Not allowed"));
    }
    {
        static const char* const kStart[] = {"Off", "Day", "Dusk", "Night", "Dawn"};
        out.emplace_back(tr("Sync day/night"), tr(kStart[std::min<int>(m.dayNight, game::kDayNightDawn)]));
    }
    out.emplace_back(tr("A leaver's side"), tr(m.leaverAi ? "Computer" : "Stays idle"));
    out.emplace_back(tr("Input delay"), m.adaptiveDelay ? std::string(tr("Adaptive")) : trf("%u ticks", m.inputDelay));
    if (m.startTick > 0) out.emplace_back(tr("Resumed from a save"), trf("tick %u", m.startTick));
    return out;
}

}  // namespace

Menu::~Menu() = default;

// After a network game: the outcome, every player's numbers and the lobby rules the game was played with.
MenuResult Menu::pageMpResult() {
    MenuResult res;
    backdrop(multi_, 0.25f);
    const MpResultInfo& R = mpResult_;
    if (!R.start.mp) {
        open(MenuPage::Multiplayer);
        return res;
    }
    const game::MpStart& m = *R.start.mp;
    const bool split = R.split != SplitOutcome::None;
    if (split) title(R.split == SplitOutcome::Player1Wins   ? trf("%s wins", trf("Player %d", 1).c_str())
                     : R.split == SplitOutcome::Player2Wins ? trf("%s wins", trf("Player %d", 2).c_str())
                     : R.split == SplitOutcome::Victory     ? std::string(tr("Victory"))
                                                            : std::string(tr("Defeat")),
                     30, 18);
    else title(!R.ended ? tr("You left the game") : R.won ? tr("Victory") : tr("Defeat"), 30, 18);
    if (phoneText()) ts_ = std::min(ts_, std::max(.9f * st_.s, phoneBody_));  // (the rules' rows are 13 units)
    const float s = ui_.textScale;
    // The players (one row per player; co-op partners share their side's numbers).
    const SDL_FRect pp = st_.r(20, 52, 390, 300);
    ui_.panel(pp);
    const float cols[] = {28, 150, 200, 250, 300, 350};
    {
        const char* heads[] = {"Player", "Killed", "Lost", "Destroyed", "Lost", "Spice"};
        for (int i = 0; i < 6; ++i) {
            const SDL_FRect h = st_.r(cols[i] + (i == 0 ? 14 : 0), 58, 0, 0);  // (the name column starts after the colour swatch)
            ui_.text(tr(heads[i]), h.x, h.y, theme::kDim, ts_);
        }
        const SDL_FRect u = st_.r(150, 70, 0, 0), b = st_.r(250, 70, 0, 0);
        ui_.text(tr("units"), u.x, u.y, theme::kDim, ts_);
        ui_.text(tr("buildings"), b.x, b.y, theme::kDim, ts_);
    }
    float y = 86;
    for (int p = 0; p < static_cast<int>(m.players.size()) && p < 10; ++p) {
        const game::MpPlayer& pl = m.players[static_cast<std::size_t>(p)];
        const int side = m.sideOf(p);
        const game::ScoreSide& sc = R.score.sides[static_cast<std::size_t>(side)];
        const bool me = side == R.score.mySide && pl.human && !split;
        if (me) ui_.fill(st_.r(22, y - 2, 386, 18), Colour{255, 200, 120, 26});
        const SDL_FRect sw = st_.r(cols[0], y + 2, 8, 8);  // inside the panel (its left edge is x = 20)
        ui_.fill(sw, colourSwatch(sc.colour));
        const SDL_FRect n = st_.r(cols[0] + 14, y, 0, 0);
        ui_.text(ui_.ellipsize(pl.human ? pl.name : std::string(tr("Computer")) + " - " + tr(houseName(sc.house)), st_.r(0, 0, 104, 0).w, ts_), n.x, n.y,
                 pl.human ? theme::kText : theme::kDim, ts_);
        const int vals[] = {sc.unitsKilled, sc.unitsLost, sc.buildingsKilled, sc.buildingsLost, sc.spiceHarvested};
        for (int i = 0; i < 5; ++i) {
            const SDL_FRect c = st_.r(cols[i + 1], y, 0, 0);
            ui_.text(std::to_string(vals[i]), c.x, c.y, theme::kText, ts_);
        }
        y += 18;
    }
    // The rules of this game.
    const SDL_FRect rp = st_.r(420, 52, 204, 300);
    ui_.panel(rp);
    {
        const SDL_FRect h = st_.r(428, 58, 0, 0);
        ui_.text(tr("Rules of this game"), h.x, h.y, theme::kTitle, ts_);
        // The list (30+ rows since 0.0.6) is longer than the panel: it scrolls inside it (wheel / drag / bar) instead
        // of running out under the buttons (owner, 0.0.6 video stills).
        const auto rows = mpRulesRows(m, !split);
        const float pitch = 13;
        const SDL_FRect view = st_.r(428, 72, 186, 276);  // (the bar goes in the 4 units right of it, inside the panel)
        float ry = (ui_.beginScroll(view, mpResultRulesScroll_, rows.size() * pitch * st_.s, 4 * st_.s) - st_.y) / st_.s;
        for (const auto& [label, value] : rows) {
            const SDL_FRect r = st_.r(428, ry, 186, 14);
            ui_.text(ui_.ellipsize(label, r.w * 0.6f, ts_), r.x, r.y, theme::kDim, ts_);
            ui_.text(ui_.ellipsize(value, r.w * 0.4f, ts_), r.x + r.w, r.y, theme::kText, ts_, Align::Right);
            ry += pitch;
        }
        ui_.endScroll();
    }
    (void)s;
    // "Back to lobby" (docs/multiplayer.md section 15): the same room with the same players and settings; the match's
    // socket is kept alive while this page shows. Continue leaves the room (a host closes it for the others).
    if (mpResult_.net) mpResult_.net->idle();
    const bool canReturn = mpResult_.fakeReturn || (mpResult_.net && mpResult_.net->canReturn());
    if (mpResult_.net && !canReturn) {
        const SDL_FRect t = st_.r(20, 372, 0, 0);
        ui_.text(tr("The host closed the room"), t.x, t.y, theme::kDim, ts_);
    }
    // The buttons sit in the frame's middle and right button slots (like Back / Start on the skirmish page); a long
    // translation shrinks its label to the slot's width.
    auto fit = [&](const std::string& label, const SDL_FRect& r) {
        const float w = ui_.textWidth(label, ui_.textScale), room = r.w - 8 * st_.s;
        return w > room && w > 0 ? std::max(0.6f, room / w) : 1.0f;
    };
    const SDL_FRect lobbyR = st_.r(277, 367, 82, 22), continueR = st_.r(470, 367, 82, 22);
    // A won co-op campaign mission: going back opens the lobby with the campaign's next mission chosen, so say so.
    const bool nextMission = mpResult_.won && mpResult_.start.mp && mpResult_.start.mp->campaign() &&
                             mpNextMission(mpResult_.start.mp->mission, mpResult_.start.mp->campaignId) >= 0;
    // Continue goes back to the room's lobby (owner 2026-12-14, MrChaser and strategyfun's co-op stream: they pressed
    // Continue / Enter and left the room, the host's leaving closed it for everybody): Continue (Next mission after a
    // won co-op campaign mission), Enter, gamepad A and Esc all go back; leaving takes the separate "Leave the room".
    // When going back is not possible (the host closed the room) Continue opens the multiplayer page as before.
    const std::string goLabel = nextMission ? tr("Next mission") : tr("Continue"), leaveLabel = tr("Leave the room");
    if (split) {  // Continue first: it has the focus
        const std::string again = tr("Play again");
        const bool leave = ui_.button(continueR, goLabel, ButtonStyle::Primary, true, fit(goLabel, continueR));
        if (ui_.button(lobbyR, again, ButtonStyle::Normal, true, fit(again, lobbyR))) {  // a new seed: App::prepareSplit
            res.kind = MenuResult::Start;
            res.start = R.start;
        } else if (leave || ui_.takeActivate() || ui_.takeBack()) {
            open(splitFrom_);
        }
        return res;
    }
    if (canReturn) {
        if (ui_.button(lobbyR, goLabel, ButtonStyle::Primary, true, fit(goLabel, lobbyR)) || ui_.takeActivate() || ui_.takeBack()) {
            mpBackToLobby();
            return res;
        }
        if (ui_.button(continueR, leaveLabel, ButtonStyle::Normal, true, fit(leaveLabel, continueR))) {
            mpResult_.net.reset();  // (leaves the room: a host tells the others it is closed)
            mpResult_.fakeReturn = false;
            open(MenuPage::Multiplayer);
        }
        return res;
    }
    if (ui_.button(continueR, tr("Continue"), ButtonStyle::Primary, true, fit(tr("Continue"), continueR)) || ui_.takeBack() ||
        ui_.takeActivate()) {
        mpResult_.net.reset();
        mpResult_.fakeReturn = false;
        open(MenuPage::Multiplayer);
    }
    return res;
}

// The result page's "Back to lobby": the room's lobby on the match's socket (NetConnect::backToLobby). The host gets
// the lobby the match started from; after a won co-op mission the campaign's next mission is chosen already. A joiner
// waits for the host (lobbyReturningPage) and gets its old row back.
void Menu::mpBackToLobby() {
    if (!mpResult_.net) {
        open(MenuPage::Multiplayer);
        return;
    }
    std::string err;
    net_ = NetConnect::backToLobby(*mpResult_.net, SDL_GetTicks(), err);
    mpResult_.net.reset();
    if (!net_) {
        open(MenuPage::Multiplayer);
        showNotice(trNet(err));
        return;
    }
    net_->attachContent(dataDir_, library_.hosted());
    if (net::LobbyHost* lh = net_->lobbyHost()) {
        const net::LobbySettings& set = lh->state().set;
        if (set.mode == net::LobbyMode::CoopCampaign && mpResult_.won) {
            const int next = mpNextMission(set.mission, set.campaignId);
            if (next >= 0) {
                net::LobbySettings edit = set;
                const game::CoopMode was = edit.coopMode;
                mpMissionSel_ = next;
                if (mpMissionInto(edit, next)) {
                    if (edit.coopOffers(was)) edit.coopMode = was;  // (the co-op mode the players chose, if the next mission offers it)
                    lh->edit().set = edit;
                    lh->changed(true);
                }
            }
        }
    }
    lobbyRulesScroll_ = lobbyChatScroll_ = 0;
    lobbyPicker_ = 0;
    lobbyMapLarge_ = false;
    lobbyPickSeat_ = -1;
    lobbyBriefing_ = lobbyColourPick_ = false;
    open(MenuPage::Lobby);
}

// A returning joiner: the host is still on its result page (or in the match); the lobby appears when it returns.
MenuResult Menu::lobbyReturningPage() {
    MenuResult res;
    backdrop(multi_, 0.4f);
    title(tr("Back to lobby"), 30, 18);
    const SDL_FRect box = st_.r(120, 140, 400, 90);
    ui_.panel(box, Colour{14, 10, 7, 225});
    const float pad = 16 * st_.s;
    const float pulse = 0.65f + 0.35f * std::sin(SDL_GetTicks() / 300.0f);
    ui_.wrapped(tr("Waiting for the host to return to the lobby..."), SDL_FRect{box.x + pad, box.y + pad, box.w - 2 * pad, box.h - 2 * pad},
                Colour{255, 226, 170, static_cast<unsigned char>(255 * pulse)}, ui_.textScale);
    if (ui_.button(st_.r(20, 367, 100, 22), tr("Leave")) || ui_.takeBack()) {
        stopTextInput();
        net_->leave();
        net_.reset();
        open(MenuPage::Multiplayer);
    }
    return res;
}

// The campaign's next mission after `map` (co-op: one click to go on after a won mission), as an mpMissions() index;
// -1 when there is none. Original campaigns: the next mission number of the same house (its first variant); the
// Emperor and community campaigns: the first mission of the next step.
int Menu::mpNextMission(const std::string& map, const std::string& campaignId) {
    const auto& list = mpMissions();
    auto indexOfMap = [&](const std::string& m, const std::string& cid) {
        for (std::size_t i = 0; i < list.size(); ++i)
            if (SDL_strcasecmp(list[i].map.c_str(), m.c_str()) == 0 && list[i].campaignId == cid) return static_cast<int>(i);
        for (std::size_t i = 0; i < list.size(); ++i)  // (a mission listed once under another campaign)
            if (SDL_strcasecmp(list[i].map.c_str(), m.c_str()) == 0) return static_cast<int>(i);
        return -1;
    };
    int house = 0, n = 0;
    if (campaignId.empty() && CampaignScreens::parseCampaignMap(map, house, n)) {
        for (std::size_t i = 0; i < list.size(); ++i) {
            int h2 = 0, n2 = 0;
            if (list[i].campaignId.empty() && CampaignScreens::parseCampaignMap(list[i].map, h2, n2) && h2 == house && n2 == n + 1)
                return static_cast<int>(i);
        }
        return -1;
    }
    for (const auto& c : catalog_.community) {
        if (c.id != campaignId) continue;
        for (std::size_t st = 0; st + 1 < c.steps.size(); ++st) {
            bool here = false;
            for (int i : c.steps[st].missions)
                if (i >= 0 && i < static_cast<int>(catalog_.custom.size()) &&
                    SDL_strcasecmp(catalog_.custom[static_cast<std::size_t>(i)].map.c_str(), map.c_str()) == 0)
                    here = true;
            if (!here) continue;
            for (int i : c.steps[st + 1].missions)
                if (i >= 0 && i < static_cast<int>(catalog_.custom.size())) return indexOfMap(catalog_.custom[static_cast<std::size_t>(i)].map, campaignId);
            return -1;
        }
    }
    return -1;
}

std::unique_ptr<NetConnect> Menu::takeNet() {
    scanner_.reset();
    stopTextInput();
    return std::move(net_);
}

void Menu::stopTextInput() {
    if (editField_ >= 0 && window_) SDL_StopTextInput(window_);
    editField_ = -1;
}

std::string Menu::localFieldText(int id, const std::string& value) const {
    const auto legacy = legacyFieldValues_.find(id);
    if (legacy == legacyFieldValues_.end() || legacy->second.value != value) return value;
    return formats::lang::toUtf8(value, legacy->second.codepage);
}

// A one-line text field (name, address, port, chat): a click starts typing, a click elsewhere or Esc
// stops; returns true when Enter was pressed in it.
bool Menu::textField(const SDL_FRect& r, const std::string& label, std::string& value, int id, std::size_t maxLen,
                     bool placeholder, TextFieldLimit limit, std::size_t utf8MaxLen) {
    if (ui_.clicked()) {
        if (ui_.overField(r) && editField_ != id) {
            stopTextInput();
            editField_ = id;
            ui_.startText(window_);
        } else if (!ui_.overField(r) && editField_ == id) stopTextInput();
    }
    const bool editing = editField_ == id;
    const int cp = formats::lang::activeCodepage();
    const auto previous = legacyFieldValues_.find(id);
    int legacyCp = 0;
    if (previous != legacyFieldValues_.end() && previous->second.value == value) legacyCp = previous->second.codepage;
    else if (legacyInput(value)) legacyCp = cp == formats::lang::kUtf8 ? 1252 : cp;
    bool submit = false;
    if (editing) {
        const std::string before = value;
        const std::string t = ui_.takeTextInput(true);
        for (int bs = ui_.takeBackspaces(); bs > 0 && !value.empty(); --bs)
            eraseInputCharacter(value, legacyCp != 0);
        if (value.empty()) legacyCp = 0;
        if (limit == TextFieldLimit::Characters) {
            appendInputCharacters(value, t, maxLen, legacyCp != 0);
        } else if (limit == TextFieldLimit::LocalizedBytes && cp != formats::lang::kUtf8 && legacyCp == cp) {
            // Existing code-page fields keep their encoding when edited in their original language.
            const auto localText = formats::lang::toCodepage(t, cp);
            appendInput(value, localText, maxLen, [](const auto&) { return true; }, false, cp, true);
        } else if (limit == TextFieldLimit::LocalizedBytes && legacyCp == 0 && utf8MaxLen != 0) {
            // Persist fresh input as UTF-8. Old-language fields still accept their original number
            // of letters when the text can fit the wire field using a legacy encoding.
            appendInput(value, t, 4 * maxLen, [&](const std::string& text) {
                return inputCharacterCount(text) <= maxLen &&
                    (text.size() <= utf8MaxLen || (cp != formats::lang::kUtf8 && multiplayerWireText(text, utf8MaxLen).size() <= utf8MaxLen));
            }, false, formats::lang::kUtf8);
        } else {
            appendInput(value, t, maxLen, [](const auto&) { return true; }, false, formats::lang::kUtf8, legacyCp != 0);
        }
        if (legacyCp != 0 && value != before && formats::lang::isUtf8(value)) {
            // A legacy edit can produce bytes that would be mistaken for UTF-8 after restart.
            value = formats::lang::toUtf8(value, legacyCp);
            legacyCp = 0;
        }
        if (legacyCp != 0) legacyFieldValues_[id] = {value, legacyCp};
        else legacyFieldValues_.erase(id);
        submit = enterPressed_ && t.find(' ') == std::string::npos;
        if (submit) enterPressed_ = false;
    }
    ui_.textField(r, label, legacyCp != 0 ? formats::lang::toUtf8(value, legacyCp) : uiUtf8(value), editing, placeholder);
    return submit;
}

// "Atreides - Mission 1a" -> "Atreides 1a" (fits the lobby's rules row); "Emperor - Foo" -> "Emperor Foo".
static std::string shortMissionTitle(std::string t) {
    if (const auto p = t.find(" - Mission "); p != std::string::npos) t.replace(p, 11, " ");
    else if (const auto q = t.find(" - "); q != std::string::npos) t.replace(q, 3, " ");
    return t;
}

// The co-op missions on offer: the three original campaigns, OpenD2K's Emperor campaign and every community
// campaign's missions (then the community missions that belong to no campaign), grouped for the list. Built once
// (the language changes the house names).
const std::vector<Menu::MpMission>& Menu::mpMissions() const {
    const std::string key = std::string(tr("Atreides")) + "|" + tr("Emperor") + "|" + std::to_string(catalog_.custom.size());
    if (key == mpMissionsKey_ && !mpMissionsCache_.empty()) return mpMissionsCache_;
    mpMissionsKey_ = key;
    missionCache().clear();  // refreshed packages may have the same file name but new sides
    std::vector<MpMission>& out = mpMissionsCache_;
    out.clear();
    std::set<std::string> seen;  // a mission in two campaigns is listed once
    auto add = [&](const std::string& map, const std::string& title, const std::string& campaignId, const std::string& group) {
        if (!seen.insert(map).second) return;
        out.push_back({map, title, campaignId, group});
    };
    const bool chinese = formats::lang::activeCodepage() == formats::lang::kUtf8;
    for (int h = 0; h < 3; ++h)
        for (const MissionInfo& m : catalog_.campaign[h]) {
            const char* house = tr(kHouseNames[h]);
            const std::string title = chinese ? originalMissionTitle(m, house) : std::string(house) + " - " + m.shortName;
            add(m.map, title, "", tr("Original campaigns"));
        }
    const int e = emperorCampaignIndex();
    if (e >= 0) {
        const auto& c = catalog_.community[static_cast<std::size_t>(e)];
        for (const auto& st : c.steps)
            for (int i : st.missions)
                if (i >= 0 && i < static_cast<int>(catalog_.custom.size())) {
                    const auto& mission = catalog_.custom[static_cast<std::size_t>(i)];
                    const auto& title = chinese ? mission.shortName : st.label;
                    add(mission.map, std::string(tr("Emperor")) + " - " + title, c.id, tr("Emperor campaign"));
                }
    }
    // Community campaigns (Gruntmods and others; the built-in ones are above), then the loose missions.
    std::set<int> inCampaign;
    for (std::size_t ci = 0; ci < catalog_.community.size(); ++ci) {
        const auto& c = catalog_.community[ci];
        if (!c.builtin.empty()) continue;
        const std::string group = std::string(tr("Community")) + " - " + c.name;
        for (const auto& st : c.steps)
            for (int i : st.missions) {
                if (i < 0 || i >= static_cast<int>(catalog_.custom.size())) continue;
                inCampaign.insert(i);
                const MissionInfo& m = catalog_.custom[static_cast<std::size_t>(i)];
                add(m.map, m.name.empty() ? m.map : m.name, c.id, group);
            }
    }
    for (std::size_t i = 0; i < catalog_.custom.size(); ++i) {
        const MissionInfo& m = catalog_.custom[i];
        if (!m.builtin.empty() || inCampaign.count(static_cast<int>(i))) continue;
        add(m.map, m.name.empty() ? m.map : m.name, "", std::string(tr("Community")) + " - " + tr("Other missions"));
    }
    for (const auto& m : library_.missions)
        if (library_.package(m.map, true, true)) add(m.map, m.name, "", tr("User missions"));
    return out;
}

// The original 26 multiplayer maps (the 1998 CD's); everything else the catalog knows is community content.
static bool originalMpMap(const std::string& stem) {
    std::string u = stem;
    for (char& c : u) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    static const std::set<std::string> k = {"2PLAY1", "2PLAY2", "2PLAY3", "2PLAY4", "2PLAY5", "2PLAY6", "2PLAY7", "2PLAY8", "2PLAY9", "2PLAY10",
                                            "3PLAY1", "4PLAY1", "4PLAY2", "4PLAY3", "4PLAY4", "4PLAY5", "4PLAY6", "4PLAY7", "6PLAY1", "6PLAY2",
                                            "8PLAY1", "8PLAY2", "8PLAY3", "8PLAY4", "8PLAY5", "8PLAY6"};
    return k.count(u) > 0;
}

// The multiplayer maps: MultiplayerMaps.ini (Original first, then what Gruntmods and other installs added), then
// maps of the data folder the ini does not list and the community missions' maps that have start positions (a
// campaign map with two or more start-position cells plays as a skirmish map; maps that need a mods folder do
// not: the skirmish loader has no mods overlay).
const std::vector<Menu::MpMap>& Menu::mpMaps() {
    if (mpMapsRead_) return mpMapsCache_;
    mpMapsRead_ = true;
    std::vector<MpMap> orig, comm;
    std::set<std::string> have;
    for (const SkirmishMap& m : catalog_.skirmish) {
        MpMap x;
        x.file = m.file;
        x.info = m.info;
        x.stem = m.stem;
        auto [name, detail] = splitMapLabel(m);
        x.name = std::move(name);
        x.detail = mapClass(x.info) == game::MapClass::Original ? std::move(detail) : mapDimensions(x.info.width, x.info.height);
        x.stockName = m.stockName.substr(0, m.stockName.find(" ("));
        x.maxPlayers = std::clamp(m.maxPlayers, 2, 8);
        x.community = !originalMpMap(m.stem);
        x.group = x.community ? std::string(tr("Community maps")) : std::string(tr("Original maps"));
        std::string l = m.file;
        for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        have.insert(l);
        (x.community ? comm : orig).push_back(std::move(x));
    }
    const std::string mapsDir = formats::dataSubdir(dataDir_, "maps"), missionsDir = formats::missionsDir(dataDir_);
    auto lowerOf = [](std::string v) {
        for (char& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return v;
    };
    // Maps in maps/ the ini does not list (named <n>PLAY*.MAP or with start positions).
    {
        std::vector<std::string> extra;
        formats::forEachGameEntry(mapsDir, [&](const std::filesystem::directory_entry& e) {
            const std::string f = e.path().filename().string();
            if (lowerOf(e.path().extension().string()) != ".map" || have.count(lowerOf(f))) return;
            if (formats::mapStartPositions(e.path().string()) >= 2) extra.push_back(f);
        });
        std::sort(extra.begin(), extra.end());
        for (const std::string& f : extra) {
            MpMap x;
            x.file = f;
            x.stem = std::filesystem::path(f).stem().string();
            x.name = x.stem;
            x.community = true;
            x.group = tr("Community maps");
            x.info = formats::inspectMap(formats::findGameFile(mapsDir, f));
            if (mapClass(x.info) != game::MapClass::Original) x.detail = mapDimensions(x.info.width, x.info.height);
            x.maxPlayers = std::clamp(x.info.starts, 2, 8);
            have.insert(lowerOf(f));
            comm.push_back(std::move(x));
        }
    }
    // Community missions whose maps have start positions.
    for (const MissionInfo& m : catalog_.custom) {
        if (!m.builtin.empty() || !m.modsFolder.empty() || have.count(lowerOf(m.map))) continue;
        const std::string path = formats::findDataMap(dataDir_, m.map);
        const auto info = formats::inspectMap(path);
        if (info.starts < 2) continue;
        MpMap x;
        x.info = info;
        x.file = m.map;
        x.stem = m.stem;
        x.name = m.name.empty() ? m.stem : m.name;
        x.detail = mapClass(info) == game::MapClass::Original ? m.author : mapDimensions(info.width, info.height);
        x.community = true;
        x.group = tr("Community maps");
        x.maxPlayers = std::clamp(info.starts, 2, 8);
        have.insert(lowerOf(m.map));
        comm.push_back(std::move(x));
    }
    mpMapsCache_ = std::move(orig);
    mpMapsCache_.insert(mpMapsCache_.end(), std::make_move_iterator(comm.begin()), std::make_move_iterator(comm.end()));
    for (std::size_t i = catalog_.skirmish.size(); i < library_.skirmish.size(); ++i) {
        const auto& m = library_.skirmish[i];
        const auto* user = library_.package(m.file, false, true);
        if (!user || !have.insert(lowerOf(m.file)).second) continue;
        MpMap choice;
        choice.name = m.name;
        choice.stem = m.stem;
        choice.file = m.file;
        choice.info = m.info;
        choice.maxPlayers = m.maxPlayers;
        choice.detail = mapDimensions(m.info.width, m.info.height);
        choice.group = tr("User maps");
        choice.overlay = user->dir;
        mpMapsCache_.push_back(std::move(choice));
    }
    return mpMapsCache_;
}

// A list with group headings (disabled rows) between the groups; `sel` indexes `entries`. True when the user chose
// another entry. Keyboard moves skip the headings.
bool Menu::groupedList(const SDL_FRect& r, const std::vector<MpEntry>& entries, int& sel, float& scroll) {
    std::vector<ListRow> rows;
    std::vector<int> rowOf, entryOf;
    std::string group = "\x01";
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].group != group) {
            group = entries[i].group;
            if (!group.empty()) {
                rows.push_back({group, "", false});
                entryOf.push_back(-1);
            }
        }
        rowOf.push_back(static_cast<int>(rows.size()));
        entryOf.push_back(static_cast<int>(i));
        rows.push_back({entries[i].text, entries[i].detail, true});
    }
    if (entries.empty()) return false;
    sel = std::clamp(sel, 0, static_cast<int>(entries.size()) - 1);
    const int before = rowOf[static_cast<std::size_t>(sel)];
    int row = before;
    ui_.list(r, rows, row, scroll);
    if (row == before) return false;
    if (entryOf[static_cast<std::size_t>(row)] < 0) {  // a heading: the next entry in the direction of the move
        const int d = row > before ? 1 : -1;
        int k = row;
        while (k >= 0 && k < static_cast<int>(rows.size()) && entryOf[static_cast<std::size_t>(k)] < 0) k += d;
        if (k < 0 || k >= static_cast<int>(rows.size())) return false;
        row = k;
    }
    sel = entryOf[static_cast<std::size_t>(row)];
    return true;
}

void Menu::mpMapInto(net::LobbySettings& set, int mapIndex) {
    const auto& maps = mpMaps();
    if (maps.empty()) return;
    mapIndex = std::clamp(mapIndex, 0, static_cast<int>(maps.size()) - 1);
    const MpMap& m = maps[static_cast<std::size_t>(mapIndex)];
    set.map = m.file;
    set.mapTitle = m.stockName.empty() ? m.name : m.stockName;
    set.maxPlayers = std::clamp(m.maxPlayers, 2, 8);
    const auto info = m.overlay.empty() ? formats::inspectMap(formats::findDataMap(dataDir_, m.file)) : m.info;
    set.startCount = info.starts;
    set.mapSide = std::max(info.width, info.height);
    settings_.skirmishMap = m.stem;
}

std::string Menu::mpMapTitle(const std::string& title, const std::string& file, bool host) {
    for (const auto& map : mpMaps()) {
        if (SDL_strcasecmp(map.file.c_str(), file.c_str()) != 0) continue;
        const bool stock = !map.stockName.empty() && title == map.stockName;
        // Only the host can resolve its own filename fallback to an authored map name.
        const bool filename = host && (title.empty() || SDL_strcasecmp(map.file.c_str(), title.c_str()) == 0);
        if (stock || filename) {
            // An original installation may have no map-name INI. Keep the known standard title then.
            if (!map.stockName.empty() && SDL_strcasecmp(map.name.c_str(), map.stem.c_str()) == 0) return map.stockName;
            return map.name;
        }
        break;
    }
    return uiUtf8(title.empty() ? file : title);
}

bool Menu::mpMissionInto(net::LobbySettings& set, int index) {
    const auto& list = mpMissions();
    if (list.empty()) return false;
    index = std::clamp(index, 0, static_cast<int>(list.size()) - 1);
    const MpMission& m = list[static_cast<std::size_t>(index)];
    auto& cache = missionCache();
    auto it = cache.find(dataDir_ + "|" + m.map);
    if (it == cache.end()) {
        const auto* package = library_.package(m.map, true, true);
        it = cache.emplace(dataDir_ + "|" + m.map, coopMissionInfo(dataDir_, m.map, package ? package->dir : std::string{})).first;
    }
    const CoopMissionInfo& ci = it->second;
    set.mission = m.map;
    set.missionTitle = m.title;
    set.campaignId = m.campaignId;
    set.maxPlayers = 4;
    set.startCount = 0;
    set.mapSide = 0;
    coopInto(set, ci);  // availability, reasons, spawn; the default = the best mode offered
    return ci.ok;
}

void Menu::mpPreview(const std::string& file, bool mission, const std::string& overlay) {
    // A transfer can replace a local map of the same name while the lobby stays open.
    const auto revision = net_ ? net_->downloadRevision() : 0;
    const std::string key = overlay.empty() ? file : overlay + "/" + std::to_string(revision) + "/" + file;
    if (!key.empty() && key == mpPreviewFile_) return;
    mpPreviewFile_ = key;
    mpPreviewInfo_ = {};
    preview_.clear();
    previewFor_ = -1;  // (the Skirmish page builds its own again)
    if (file.empty()) return;
    try {
        const auto& root = overlay.empty() ? dataDir_ : formats::overlayDataDir(overlay);
        const std::string mapsDir = formats::dataSubdir(root, "maps"), missionsDir = formats::missionsDir(root);
        std::string path = formats::findGameFile(mapsDir, file);
        if (path.empty() && !missionsDir.empty()) path = formats::findGameFile(missionsDir, file);
        if (path.empty()) return;
        mpPreviewInfo_ = formats::inspectMap(path, false);
        if (!mpPreviewInfo_.complete || std::max(mpPreviewInfo_.width, mpPreviewInfo_.height) > game::kFlatMapMax) return;
        std::string tiles = formats::findGameFile(dataDir_, "BLOXBGBS.R16");
        if (mission || !overlay.empty()) {
            const std::string stem = std::filesystem::path(file).stem().string();
            std::string mis = formats::findGameFile(mapsDir, "_" + stem + ".MIS");
            if (mis.empty() && !missionsDir.empty()) mis = formats::findGameFile(missionsDir, stem + ".MIS");
            if (mis.empty() && !missionsDir.empty()) mis = formats::findGameFile(missionsDir, "_" + stem + ".MIS");
            if (!mis.empty()) {
                const auto m = formats::loadMis(mis);
                auto t = formats::findGameFile(dataDir_, m.tileset + ".R16");
                if (t.empty()) t = formats::findGameFile(dataDir_, m.tileset + ".R8");
                if (!t.empty()) tiles = t;
            }
        }
        preview_.build(formats::loadMap(path), tiles);
    } catch (const std::exception& e) {
        SDL_Log("Map preview: %s", e.what());
    }
}

// Shared by the Host tab and the lobby chooser, including keyboard activation.
static bool mapOverview(Ui& ui, const render::MapPreview& preview, const SDL_FRect& pv, const formats::MapInfo& meta,
                        float scale, float unit, bool threeD, std::string& info) {
    const auto area = setup_ui::overviewArea(ui, {pv.x + 4, pv.y + 4, pv.w - 8, pv.h - 8}, meta.width, meta.height, scale);
    if (const auto issue = mapIssue(meta, threeD); !issue.empty()) {
        preview.drawTerrain(area);
        setup_ui::mapNotice(ui, area, issue, scale);
        info = meta.complete ? mapLimitHint(threeD) : "";
        return false;
    }
    setup_ui::numberedMap(ui, preview, area, 19 * unit);
    if (mapClass(meta) == game::MapClass::Experimental) info = std::string(tr("Modern AI only")) + "   ·   " + info;
    return true;
}

// Co-op missions keep their map hidden in the lobby (like the campaign, which never shows a mission's map before the
// battle; a co-op stream, 2026-12-09): a dark box with a line instead of the preview. Skirmish maps keep theirs.
void Menu::mpHiddenMapBox(const SDL_FRect& area) {
    ui_.wrapped(tr("The map stays hidden until the mission starts"), {area.x + 8, area.y + area.h / 2 - 10, area.w - 16, 30}, theme::kDim, ts_);
}

void Menu::pollNetDuringMovie() {
    MenuResult r;
    pollNet(r);
    // The shared intro movie ends with the phase (the host cancelled it, started, or the lobby is gone).
    if (lobbyMovieMine_ && movies_ && (!net_ || r.kind == MenuResult::NetStart || (net_->inLobby() && !net_->lobby().moviePhase))) movies_->stop();
}

void Menu::pollNet(MenuResult& res) {
    if (!net_) return;
    const std::uint64_t now = SDL_GetTicks();
    if (auto* lc = net_->lobbyClient()) {
        const int cap = supportedMapSide(settings_.threeD());
        if (lc->mine().maxMapSide != cap) {
            lc->mine().maxMapSide = cap;
            lc->changed();
        }
    }
    net_->poll(now);
    for (auto& p : previewNet_)
        if (p) p->poll(now);
    if (net_->failed()) {
        const std::string why = net_->error();
        net_.reset();
        stopTextInput();
        if (page_ == MenuPage::Lobby || page_ == MenuPage::Multiplayer) open(MenuPage::Multiplayer);
        showNotice(why);
        return;
    }
    if (net_->started()) {
        res.kind = MenuResult::NetStart;
        return;
    }
    if (net::LobbyHost* lh = net_->lobbyHost(); lh && lh->state().briefPhase && net::briefingComplete(lh->state())) {
        // Everybody finished the briefing (also while one of us watches the cutscene): the shared intro movie
        // (Cutscenes: Together), else the host starts.
        if (net::lobbyBlocker(lh->state()).empty() && !lh->beginMovies()) net_->hostStart(dataDir_);
    }
    if (net::LobbyHost* lh = net_->lobbyHost(); lh && lh->state().moviePhase && net::moviesComplete(lh->state())) {
        // Everybody saw (or skipped, or cannot play) the intro movie: the mission begins for all at once.
        if (net::lobbyBlocker(lh->state()).empty()) net_->hostStart(dataDir_);
    }
    if (page_ == MenuPage::Multiplayer && net_->inLobby()) {
        stopTextInput();
        open(MenuPage::Lobby);
    }
}

// --- the Multiplayer page --------------------------------------------------------------------

// The lobby settings of a new hosted game from the "Host a game" tab's choices (the map / mission, the mode,
// the skirmish rows, the lobby rules) and this player's row. Shared by the Host tab (LAN / direct IP) and the
// Internet tab (menu_internet.cpp). False (with a notice) when the mission cannot be played.
bool Menu::mpHostSettings(net::LobbySettings& set, net::LobbyPlayer& me) {
    const int mode = std::clamp(settings_.mpMode, 0, 2);
    set = net::LobbySettings{};
    set.mode = static_cast<net::LobbyMode>(mode);
    bool ok = true;
    if (mode == 2) ok = mpMissionInto(set, mpMissionSel_);
    else {
        mpMapInto(set, mpMapSel_);
        if (const auto issue = mapIssue(formats::inspectMap(formats::findDataMap(dataDir_, set.map), false), settings_.threeD());
            !issue.empty()) {
            showNotice(issue);
            return false;
        }
    }
    set.techLevel = settings_.skirmishTech;
    set.credits = static_cast<std::uint32_t>(settings_.skirmishCredits);
    set.unitCount = settings_.skirmishUnits;
    set.readyBases = mode == 2 ? 0 : settings_.skirmishKit;
    set.worms = settings_.skirmishWorms;
    set.difficulty = settings_.skirmishDifficulty;
    set.crates = settings_.skirmishCrates;
    set.rules = lobbyRulesOf(settings_);
    set.rules2 = lobbyRules2Of(settings_);
    // "Transfers to allies" (strategyfun and MrChaser, YouTube co-op stream; the owner): Units + credits in co-op, off in versus.
    set.rules = game::mp_rules::withTransfers(set.rules, mode == 0 ? game::mp_rules::kTransfersOff : game::mp_rules::kTransfersAll);
    // "Fog of war" (Mihail, Discord; game/fog.hpp): on in versus, off in co-op.
    set.rules = mode == 0 ? (set.rules | game::mp_rules::kFogOfWar) : (set.rules & ~game::mp_rules::kFogOfWar);
    set.gameSpeed = settings_.gameSpeed;
    set.leaverAi = mode == 0;  // versus: the computer takes a leaver's side; co-op: the partner plays on
    if (!ok) {
        showNotice(tr("This mission cannot be played here"));
        return false;
    }
    // The host's last lobby of this mode (settings.ini mpLobby*) over those defaults; the map / mission is the tab's
    // choice (mpRestoreChoice put the remembered one there), a remembered co-op mode only if this mission offers it.
    int myTeam = 0;
    if (const std::string& mem = settings_.mpLobby(mode); !mem.empty()) {
        const game::CoopMode best = set.coopMode;
        const net::LobbyMemory m = net::applyLobbyMemory(mem, set);
        if (mode == 2 && (!m.coopModeSet || !set.coopOffers(set.coopMode))) set.coopMode = best;
        myTeam = m.team;
    }
    // A remembered room can predate the switch back to Original graphics.
    if (settings_.graphics == Settings::Graphics::Original)
        set.rules &= ~(game::mp_rules::kInfantryTurns | game::mp_rules::kVeterancy);
    me = net::LobbyPlayer{};
    me.maxMapSide = supportedMapSide(settings_.threeD());
    me.team = mode == 0 ? myTeam : 0;
    me.name = localFieldText(1, settings_.playerName);
    me.house = settings_.skirmishHouse;
    me.color = settings_.skirmishColour & 7;
    me.customRgb = std::uint32_t(settings_.customColour);
    return true;
}

// After net_ became a hosted lobby: the remembered computer rows (house / colour / team / difficulty; without a
// remembered lobby the co-op skirmish's one computer opponent), then the lobby page.
void Menu::mpOpenHostedLobby() {
    const int mode = std::clamp(settings_.mpMode, 0, 2);
    net::LobbyHost& lh = *net_->lobbyHost();
    net::LobbySettings scratch;
    const net::LobbyMemory m = net::applyLobbyMemory(settings_.mpLobby(mode), scratch);
    if (mode != 2 && m.haveComputers) {
        for (const net::LobbyMemoryAi& a : m.computers) {
            if (!lh.addComputer()) break;
            net::LobbyPlayer& row = lh.edit().players.back();
            row.house = a.house;
            row.team = a.team;
            row.difficulty = a.difficulty;
            row.aiCredits = a.credits;
            bool used = false;  // (a preset another row has now: automatic)
            for (std::size_t i = 0; i + 1 < lh.state().players.size(); ++i)
                if (a.color >= 0 && lh.state().players[i].color == a.color && !lh.state().players[i].customRgb) used = true;
            row.color = used ? -1 : a.color;
        }
        lh.changed(false);
    } else if (mode == 1) {
        lh.addComputer();
    }
    lobbyRulesScroll_ = lobbyChatScroll_ = 0;
    lobbyPickSeat_ = -1;
    lobbyMapLarge_ = false;
    open(MenuPage::Lobby);
}

// The Host tab's map / mission choice of `mode` from the remembered lobby (else the Skirmish page's map), once per mode.
void Menu::mpRestoreChoice(int mode) {
    if (mode == mpRestoredMode_) return;
    mpRestoredMode_ = mode;
    net::LobbySettings scratch;
    const net::LobbyMemory m = net::applyLobbyMemory(settings_.mpLobby(mode), scratch);
    if (mode == 2) {
        if (m.mission.empty()) return;
        const auto& list = mpMissions();
        int pick = -1;
        for (std::size_t i = 0; i < list.size(); ++i)
            if (SDL_strcasecmp(list[i].map.c_str(), m.mission.c_str()) == 0 && (pick < 0 || list[i].campaignId == m.campaignId)) pick = static_cast<int>(i);
        if (pick >= 0) {
            mpMissionSel_ = pick;
            mpListScroll_ = Ui::kShowSelected;
        }
        return;
    }
    const auto& maps = mpMaps();
    for (std::size_t i = 0; i < maps.size(); ++i)
        if (m.map.empty() ? maps[i].stem == settings_.skirmishMap : SDL_strcasecmp(maps[i].file.c_str(), m.map.c_str()) == 0) {
            mpMapSel_ = static_cast<int>(i);
            if (!maps[i].overlay.empty() || mapClass(maps[i].info) != game::MapClass::Original) mpListScroll_ = Ui::kShowSelected;
            return;
        }
}

// The host's lobby into settings.ini (one text per mode) whenever it changes: the next hosted room starts from it.
void Menu::mpRememberLobby(const net::LobbyState& L) {
    if (L.set.loading() || L.briefPhase || L.moviePhase) return;
    const int mode = std::clamp(static_cast<int>(L.set.mode), 0, 2);
    const std::string text = net::encodeLobbyMemory(L.set, L.players);
    std::string& stored = settings_.mpLobby(mode);
    if (text == stored) return;
    stored = text;
    wantSave = true;
}

// "Reset to defaults": every value and rule as a new player of the current graphics preset gets them (the rules from
// that preset's gameplay options; Custom: Original or Enhanced by its graphics), the map / mission and the players stay.
void Menu::mpLobbyDefaults(net::LobbySettings& set) {
    using GP = Settings::GraphicsPreset;
    GP preset = settings_.graphicsPreset;
    if (preset == GP::Custom || preset == GP::Auto) preset = settings_.graphics == Settings::Graphics::Original ? GP::Original : GP::Enhanced;
    Settings d;
    d.applyPreset(preset);
    const net::LobbySettings def;
    set.techLevel = def.techLevel;
    set.credits = def.credits;
    set.unitCount = def.unitCount;
    set.readyBases = def.readyBases;
    set.worms = def.worms;
    set.difficulty = def.difficulty;
    set.crates = def.crates;
    set.rules = lobbyRulesOf(d);
    set.rules2 = lobbyRules2Of(d);
    set.rules = game::mp_rules::withTransfers(set.rules, set.mode == net::LobbyMode::Versus ? game::mp_rules::kTransfersOff
                                                                                           : game::mp_rules::kTransfersAll);
    if (set.mode == net::LobbyMode::Versus) set.rules |= game::mp_rules::kFogOfWar;  // ("Fog of war": on in versus)
    else set.rules &= ~game::mp_rules::kFogOfWar;
    set.gameSpeed = def.gameSpeed;
    set.pauses = def.pauses;
    set.pauseWho = def.pauseWho;
    set.pauseMaxSec = def.pauseMaxSec;
    set.pauseOrders = def.pauseOrders;
    set.dayNight = def.dayNight;
    set.leaverAi = set.mode == net::LobbyMode::Versus;
    set.autoSendFiles = def.autoSendFiles;
    set.briefing = def.briefing;
    set.cutscenes = def.cutscenes;
    set.partnerHouseFree = def.partnerHouseFree;
    if (set.mode == net::LobbyMode::CoopCampaign) {  // the mission's best co-op mode
        const auto& list = mpMissions();
        for (std::size_t i = 0; i < list.size(); ++i)
            if (SDL_strcasecmp(list[i].map.c_str(), set.mission.c_str()) == 0 && list[i].campaignId == set.campaignId) {
                net::LobbySettings probe;
                if (mpMissionInto(probe, static_cast<int>(i))) set.coopMode = probe.coopMode;
                break;
            }
    }
}

MenuResult Menu::pageMultiplayer() {
    MenuResult res;
    backdrop(multi_);
    title(tr("Multiplayer"), 30, 22);
    enterPressed_ = false;
    if (editField_ >= 0) {
        enterPressed_ = ui_.takeActivate();
        if (ui_.takeBack()) stopTextInput();
    }
    if (mpPortText_.empty()) mpPortText_ = std::to_string(settings_.mpPort);
    const bool connecting = net_ && !net_->isHost();
    // Back to where the page was opened from (the original MULTIPLAYERTYPE page in Graphics: Original).
    auto leavePage = [&]() {
        if (mpFromOriginal_ && !settings_.enhancedMenus()) {
            mpFromOriginal_ = false;
            openOriginal({"MAINMENU", "MULTIPLAYERTYPE"});
        } else {
            open(MenuPage::Main);
        }
    };
    // Tabs.
    {
        // Internet first (tab id 3), then the LAN host / join tabs and the replays.
        static const int ids[4] = {3, 0, 1, 2};
        const char* names[4] = {"Host on LAN", "Join on LAN", "Replays", "Internet"};
        // A fifth button beside the tabs: split screen (not on phones).
        const bool split = !phoneUi();
        const float pitch = split ? 117 : 146, width = split ? 112 : 140;
        const auto fit = [&](const char* label) {
            const float w = ui_.textWidth(label, ui_.textScale), room = (width - 6) * st_.s;
            return split && w > room ? room / w : 1.0f;
        };
        for (int k = 0; k < 4; ++k) {
            const int i = ids[k];
            Ui::BoldScope bold(ui_, i == mpTab_);
            if (ui_.button(st_.r(28 + k * pitch, 50, width, 20), tr(names[i]), i == mpTab_ ? ButtonStyle::Primary : ButtonStyle::Normal, !connecting, fit(tr(names[i])))) {
                mpTab_ = i;
                mpHostInternet_ = false;
                replaysRead_ = false;
                stopTextInput();
            }
        }
        if (split && ui_.button(st_.r(28 + 4 * pitch, 50, width, 20), tr("Split screen"), ButtonStyle::Normal, !connecting, fit(tr("Split screen")))) {
            stopTextInput();
            skirmishTab_ = 1;
            open(MenuPage::SplitScreen);
            return res;
        }
    }
    if (mpTab_ == 3 && phoneText()) {  // a dense page: 10-16 unit rows
        ts_ = std::min(ts_, std::max(.85f * st_.s, phoneBody_));
        ui_.textScale = std::min(ui_.textScale, std::max(1.05f * st_.s, phoneLabel_));
    }
    if (mpTab_ == 3) return pageMultiplayerInternet();  // menu_internet.cpp
    const float s = ui_.textScale;
    if (mpTab_ == 2) {
        // Replays: every network game writes one (replays/ in the user data folder); Watch plays it back.
        scanner_.reset();
        if (!replaysRead_) {
            replays_ = listReplays();
            replaysRead_ = true;
            replayDeleteArmed_.clear();
        }
        std::vector<ListRow> rows;
        for (const ReplayEntry& r : replays_) {
            char when[32] = "";
            if (r.savedAt > 0) {
                const std::time_t t = static_cast<std::time_t>(r.savedAt);
                std::tm tm{};
#if defined(_WIN32)
                localtime_s(&tm, &t);
#else
                localtime_r(&t, &tm);
#endif
                std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", &tm);
            }
            rows.push_back({r.valid ? (r.title.empty() ? r.map : r.title) : r.file, r.valid ? std::string(when) + "  " + r.names : r.error, r.valid});
        }
        const SDL_FRect listR = st_.r(28, 76, 400, 276);
        replaySel_ = std::clamp(replaySel_, 0, std::max(0, static_cast<int>(rows.size()) - 1));
        int activated = -1;
        if (rows.empty()) {
            ui_.panel(listR);
            ui_.wrapped(tr("No replays yet. Every network game records one; it appears here after the game."),
                        {listR.x + 10 * s, listR.y + 10 * s, listR.w - 20 * s, listR.h - 20 * s}, theme::kDim, ts_);
        } else {
            activated = ui_.list(listR, rows, replaySel_, replayScroll_);
        }
        const ReplayEntry* sel = rows.empty() ? nullptr : &replays_[static_cast<std::size_t>(replaySel_)];
        if (sel && sel->valid) {
            const unsigned sec = sel->endTick / 60;  // (an estimate at the default rate; the viewer shows the real clock)
            const std::string info = std::string(tr("Map")) + ": " + uiUtf8(sel->map) + "\n" + trf("Players: %s", sel->names.c_str()) + "\n" +
                                     trf("Length: %u ticks (about %u:%02u)", sel->endTick, sec / 60, sec % 60) + "\n\n" +
                                     tr("In the viewer: Space pause, - / + speed, F9 whose view, R reveal the map, Esc back.");
            ui_.wrapped(info, st_.r(440, 76, 172, 220), theme::kDim, ts_);
        }
        const bool watch = ui_.button(st_.r(470, 367, 142, 22), tr("Watch"), ButtonStyle::Primary, sel && sel->valid);
        const bool armed = sel && replayDeleteArmed_ == sel->path;
        if (ui_.button(st_.r(360, 367, 100, 22), armed ? tr("Really delete?") : tr("Delete"), ButtonStyle::Normal, sel != nullptr)) {
            if (armed) {
                std::error_code ec;
                std::filesystem::remove(sel->path, ec);
                replaysRead_ = false;
            } else {
                replayDeleteArmed_ = sel->path;
            }
        }
        if ((watch || activated >= 0) && sel && sel->valid) {
            res.kind = MenuResult::WatchReplay;
            res.path = sel->path;
        }
        const bool back = ui_.button(st_.r(84, 367, 82, 22), tr("Back"));
        if (back || ui_.takeBack()) leavePage();
        return res;
    }
    if (mpTab_ == 0) {
        scanner_.reset();
        const int mode = std::clamp(settings_.mpMode, 0, 2);
        const bool mission = mode == 2;
        static const std::vector<MpMission> kNoMissions;
        const std::vector<MpMission>& missions = mission ? mpMissions() : kNoMissions;
        const std::vector<MpMap>& maps = mpMaps();
        mpRestoreChoice(mode);  // (the host's last map / mission of this mode)
        std::vector<MpEntry> entries;
        if (mission) {
            for (const auto& m : missions) entries.push_back({m.title, m.map, m.group});
            mpMissionSel_ = std::clamp(mpMissionSel_, 0, std::max(0, static_cast<int>(missions.size()) - 1));
            groupedList(st_.r(28, 100, 282, 252), entries, mpMissionSel_, mpListScroll_);
        } else {
            for (const auto& m : maps) entries.push_back({m.name, m.detail, m.group});
            groupedList(st_.r(28, 100, 282, 252), entries, mpMapSel_, mpListScroll_);
        }
        textField(st_.r(326, 100, 286, 20), tr("Your name"), settings_.playerName, 1, 24, false, TextFieldLimit::LocalizedBytes, 32);
        // The mode switches the list below: Versus / Co-op skirmish = the multiplayer maps, Co-op mission = the campaigns.
        {
            const char* const modeNames[3] = {"Versus", "Co-op skirmish", "Co-op mission"};
            for (int i = 0; i < 3; ++i) {
                Ui::BoldScope bold(ui_, i == mode);
                if (ui_.button(st_.r(28 + i * 196, 76, 190, 20), tr(modeNames[i]), i == mode ? ButtonStyle::Primary : ButtonStyle::Normal) && i != mode) {
                    settings_.mpMode = i;
                    mpListScroll_ = 0;
                    wantSave = true;
                }
            }
        }
        if (!mpHostInternet_) textField(st_.r(326, 124, 286, 20), tr("UDP port"), mpPortText_, 2, 5);
        const SDL_FRect pv = st_.r(326, 150, 286, 150);
        ui_.fill(pv, Colour{0, 0, 0, 170});
        std::string info;
        if (mission && !missions.empty()) {
            net::LobbySettings probe;
            if (mpMissionInto(probe, mpMissionSel_)) {
                info = trf("You play %s", tr(houseName(probe.missionHouse)));
                std::string modes;
                for (int k = 0; k < game::kCoopModes; ++k)
                    if (probe.coopOffers(static_cast<game::CoopMode>(k)))
                        modes += (modes.empty() ? "" : ", ") + coopModeLabel(probe, static_cast<game::CoopMode>(k));
                info += "  -  " + trf("Co-op modes: %s", modes.c_str());
            } else {
                info = tr("This mission cannot be played here");
            }
        } else if (!mission && mpMapSel_ >= 0 && mpMapSel_ < static_cast<int>(maps.size())) {
            const MpMap& sm = maps[static_cast<std::size_t>(mpMapSel_)];
            mpPreview(sm.file, false, sm.overlay);
            info = trf("Up to %d players", sm.maxPlayers);
            if (!sm.overlay.empty()) info += "  -  " + std::string(tr("User maps"));
            else if (sm.community) info += "  -  " + std::string(tr("community map"));
            if (mode == 1) info += "  -  " + std::string(tr("all players share one base against the computer"));
        }
        if (mission) mpHiddenMapBox(pv);
        const bool available = mission ? !missions.empty()
                                       : !maps.empty() && mapOverview(ui_, preview_, pv, mpPreviewInfo_, ts_, st_.s, settings_.threeD(), info);
        ui_.outline(pv, Colour{0, 0, 0, 220});
        ui_.wrapped(info, st_.r(326, 304, 286, 40), theme::kDim, ts_);
        const bool back = ui_.button(st_.r(84, 367, 82, 22), tr("Back"));
        const bool go = ui_.button(st_.r(mpHostInternet_ ? 412 : 470, 367, mpHostInternet_ ? 200 : 142, 22),
                                   mpHostInternet_ ? tr("Use this and go back") : tr("Host game"), ButtonStyle::Primary,
                                   available);
        if (back || (ui_.takeBack() && editField_ < 0)) {
            stopTextInput();
            if (mpHostInternet_) {  // back to the Internet tab (the choice stays)
                mpHostInternet_ = false;
                mpTab_ = 3;
            } else {
                leavePage();
            }
            return res;
        }
        if (go && mpHostInternet_) {
            stopTextInput();
            mpHostInternet_ = false;
            mpTab_ = 3;
            wantSave = true;
        } else if (go) {
            stopTextInput();
            const int port = std::atoi(mpPortText_.c_str());
            settings_.mpPort = port >= 1024 && port <= 65535 ? port : 47100;
            mpPortText_ = std::to_string(settings_.mpPort);
            if (settings_.playerName.empty()) settings_.playerName = "Player";
            wantSave = true;
            net::LobbySettings set;
            net::LobbyPlayer me;
            if (mpHostSettings(set, me)) {
                std::string err;
                net_ = NetConnect::host(set, me, static_cast<std::uint16_t>(settings_.mpPort), mpRulesInfo(dataDir_), err);
                if (!net_) showNotice(trf("Could not host on UDP port %d: %s", settings_.mpPort, uiUtf8(trNet(err)).c_str()));
                else {
                    net_->attachContent(dataDir_, library_.hosted());
                    mpOpenHostedLobby();
                }
            }
        }
        return res;
    }
    // Join a game.
    if (!scanner_) scanner_ = std::make_unique<net::LanScanner>();
    scanner_->poll(SDL_GetTicks());
    std::vector<ListRow> rows;
    const auto& games = scanner_->games();
    for (const auto& f : games) {
        const net::LanGame& g = f.game;
        std::string text = uiUtf8(g.host) + "  -  " + uiUtf8(g.title);
        std::string detail = std::string(tr(modeName(g.mode))) + "  " + std::to_string(g.players) + "/" + std::to_string(g.maxPlayers) + "  " + g.address;
        rows.push_back({text, detail, g.protocol == net::kNetProtocol});
    }
    SDL_FRect listR = st_.r(28, 76, 400, 256);
    // A phone's larger text: the heading needs a line of its own between the tabs (down to 70) and the list.
    if (const float top = st_.r(0, 71, 0, 0).y + ui_.textHeight(ts_) + 4 * ts_; phoneText() && top > listR.y) {
        listR.h -= top - listR.y;
        listR.y = top;
    }
    ui_.text(tr("Games on this network"), listR.x, listR.y - ui_.textHeight(ts_) - 2 * ts_, theme::kDim, ts_);
    lanSel_ = std::clamp(lanSel_, 0, std::max(0, static_cast<int>(rows.size()) - 1));
    int activated = -1;
    if (rows.empty()) {
        ui_.panel(listR);
        ui_.wrapped(scanner_->ok() ? tr("Looking for games on this network... A host appears here when its lobby is open.")
                                   : tr("LAN discovery is not available here; type the host's address."),
                    {listR.x + 10 * s, listR.y + 10 * s, listR.w - 20 * s, listR.h - 20 * s}, theme::kDim, ts_);
    } else {
        activated = ui_.list(listR, rows, lanSel_, lanScroll_);
    }
    if (ui_.button(st_.r(28, 337, 110, 20), tr("Refresh"), ButtonStyle::Normal, !connecting)) scanner_->refresh();
    textField(st_.r(440, 76, 172, 20), tr("Name"), settings_.playerName, 1, 24, false, TextFieldLimit::LocalizedBytes, 32);
    if (settings_.mpLastIp.empty() && !games.empty()) settings_.mpLastIp = games[static_cast<std::size_t>(lanSel_)].game.address;
    if (activated >= 0 && activated < static_cast<int>(games.size())) settings_.mpLastIp = games[static_cast<std::size_t>(activated)].game.address;
    if (ui_.clicked() && !rows.empty() && ui_.mouseX() >= listR.x && ui_.mouseX() < listR.x + listR.w && ui_.mouseY() >= listR.y &&
        ui_.mouseY() < listR.y + listR.h && lanSel_ < static_cast<int>(games.size()))
        settings_.mpLastIp = games[static_cast<std::size_t>(lanSel_)].game.address;
    const bool typedEnter = textField(st_.r(440, 100, 172, 20), tr("Address"), settings_.mpLastIp, 3, 64);
    {
        const std::string help = tr("Pick a game on the left, or type the host's address (IP, or IP:port).");
        const SDL_FRect helpR = st_.r(440, 126, 172, phoneText() ? 68 : 60);
        ui_.wrapped(help, helpR, theme::kDim, phoneText() ? ui_.fitScale(help, helpR, {ts_, .9f * ts_, .8f * ts_, .7f * ts_, .6f * ts_}) : ts_);
    }
    if (connecting) {
        ui_.wrapped(trf("Connecting to %s...", net_->address().c_str()), st_.r(440, 196, 172, 60), theme::kAccent, ts_);
        if (ui_.button(st_.r(470, 367, 142, 22), tr("Cancel"))) {
            net_->leave();
            net_.reset();
        }
    } else {
        const bool go = ui_.button(st_.r(470, 367, 142, 22), tr("Join game"), ButtonStyle::Primary, !settings_.mpLastIp.empty());
        if ((go || typedEnter || activated >= 0) && !settings_.mpLastIp.empty()) {
            stopTextInput();
            if (settings_.playerName.empty()) settings_.playerName = "Player";
            wantSave = true;
            std::string err;
            net_ = NetConnect::join(settings_.mpLastIp, localFieldText(1, settings_.playerName), mpRulesInfo(dataDir_), SDL_GetTicks(), err);
            if (!net_) showNotice(trNet(err));
            else net_->attachContent(dataDir_);
        }
    }
    const bool back = ui_.button(st_.r(84, 367, 82, 22), tr("Back"));
    if (back || (ui_.takeBack() && editField_ < 0)) {
        stopTextInput();
        if (net_) {
            net_->leave();
            net_.reset();
        }
        scanner_.reset();
        leavePage();
    }
    return res;
}

// --- the lobby -------------------------------------------------------------------------------

// The mission's intro movie (the one the single-player campaign plays after the mission is chosen: the page
// MVE_<HOUSE><n> holds its movie widget "mve_briefing_<house><n>"); "" for a mission that is not a campaign map.
// `house` = the campaign house (the movie's language / house variant).
std::string Menu::missionMovie(const std::string& map, int& house) const {
    static const char* const kHouse[3] = {"atreides", "harkonnen", "ordos"};
    int n = 0;
    house = 0;
    if (!movies_ || !CampaignScreens::parseCampaignMap(map, house, n)) return {};
    return std::string("mve_briefing_") + kHouse[std::clamp(house, 0, 2)] + std::to_string(n);
}

// The shared intro movie phase (Cutscenes: Together): this machine plays the mission's movie once (when it has
// it; else it is done at once), reports done when it ends or is skipped, and waits for the others.
MenuResult Menu::lobbyMoviePage(const std::string& map, const net::LobbyState& L) {
    MenuResult res;
    backdrop(multi_, 0.6f);
    const bool host = net_ && net_->isHost();
    const int me = net_ ? net_->myRow() : -1;
    const bool done = me >= 0 && me < static_cast<int>(L.players.size()) && L.players[static_cast<std::size_t>(me)].movieDone;
    int h = 0;
    const std::string movie = missionMovie(map, h);
    if (!done && !lobbyMovieStarted_) {
        lobbyMovieStarted_ = true;
        lobbyMovieMine_ = !movie.empty() && movies_->available(movie, h) && movies_->play(movie, h, true);
    }
    if (!done && lobbyMovieStarted_ && !(lobbyMovieMine_ && movies_->active())) {  // over, skipped, or nothing to play
        if (host) net_->lobbyHost()->hostMovieDone();
        else if (net_->lobbyClient()) {
            net_->lobbyClient()->mine().movieDone = true;
            net_->lobbyClient()->changed();
        }
    }
    const SDL_FRect box = st_.r(120, 120, 400, 120);
    ui_.panel(box, Colour{14, 10, 7, 225});
    const float pad = 16 * st_.s;
    ui_.text(tr("MISSION CUTSCENE"), box.x + pad, box.y + pad, theme::kAccent, ts_);
    const std::vector<std::string> waiting = net::moviesWaitingFor(L);
    std::string names;
    for (const std::string& w : waiting) names += (names.empty() ? "" : ", ") + uiUtf8(w);
    std::string msg;
    if (waiting.empty()) msg = tr("Starting...");
    else if (done) msg = waiting.size() == 1 && L.players.size() <= 2 ? std::string(tr("Waiting for your partner...")) : trf("Waiting for %s...", names.c_str());
    else msg = tr("Starting...");
    ui_.wrapped(msg, SDL_FRect{box.x + pad, box.y + pad + 34 * st_.s, box.w - 2 * pad, 40 * st_.s}, theme::kText, ts_);
    if (host) {
        if (ui_.button(st_.r(310, 202, 150, 24), tr("Cancel cutscene"))) {
            net_->lobbyHost()->cancelMovies();
            movies_->stop();
        }
    } else if (ui_.button(st_.r(170, 202, 100, 24), tr("Leave"))) {
        stopTextInput();
        net_->leave();
        net_.reset();
        for (auto& p : previewNet_) p.reset();
        open(MenuPage::Multiplayer);
    }
    (void)ui_.takeBack();
    return res;
}

bool Menu::lobbyHasMatchingContent() {
    if (!net_ || net_->isHost()) return true;
    const auto& set = net_->lobby().set;
    // A resumed lobby advertises the save hash, which cannot verify the host's current mission files.
    if (set.loading() || set.contentHash == 0) return false;
    const auto& mine = net_->lobbyClient()->mine();
    return mine.contentFor == set.contentHash && mine.content == set.contentHash;
}

const MissionInfo* Menu::lobbyDownloadedMission(const std::string& map) {
    if (!net_ || !lobbyHasMatchingContent()) return nullptr;
    if (net_->isHost()) {
        for (const auto& item : library_.missions)
            if (item.map == map && library_.package(item.map, true, true)) return &item;
        return nullptr;
    }
    const auto& overlay = net_->lobbyContentOverlay();
    if (overlay.empty()) {
        lobbyDownloadedOverlay_.clear();
        return nullptr;
    }
    const auto language = campaignTextSuffix();
    const auto revision = net_->downloadRevision();
    if (lobbyDownloadedOverlay_ != overlay || lobbyDownloadedMap_ != map || lobbyDownloadedLanguage_ != language ||
        lobbyDownloadedRevision_ != revision) {
        lobbyDownloadedMission_ = {};
        if (formats::overlayHasMission(overlay, map)) {
            lobbyDownloadedMission_.map = map;
            const auto ini = loadDownloadedMissionIni(dataDir_, overlay, map);
            lobbyDownloadedMission_.name = formats::lang::sourceToUtf8(ini.name, ini.codepage);
            lobbyDownloadedMission_.briefing = formats::missionBriefingUtf8(ini);
            lobbyDownloadedMission_.coopBriefing = formats::missionCoopBriefingUtf8(ini);
            if (lobbyDownloadedMission_.briefing.empty() && !ini.textUibBriefingKey.empty()) {
                const auto mods = formats::missionModsDataDir(formats::overlayDataDir(overlay), ini);
                const std::string name = ini.textUib.empty() ? "Text.UIB" : ini.textUib;
                const auto path = formats::findOverlayFile(mods, {}, "UI_DATA", name);
                // The host may have the requested table outside its mods folder, even when we do not.
                const bool unverified = path.empty() && SDL_strcasecmp(name.c_str(), "Text.UIB") != 0;
                formats::StringTable text;
                try {
                    if (!path.empty()) text = loadGameText(dataDir_, path, formats::lang::kUtf8);
                } catch (const std::exception& e) { SDL_Log("%s: %s", path.c_str(), e.what()); }
                if (const auto* briefing = text.find(ini.textUibBriefingKey))
                    lobbyDownloadedMission_.briefing = uibBriefingUtf8(*briefing, formats::lang::kUtf8);
                else if (!unverified)
                    if (const auto* briefing = catalog_.text.find(ini.textUibBriefingKey))
                        lobbyDownloadedMission_.briefing = uibBriefingUtf8(*briefing, formats::lang::activeCodepage());
            }
        }
        lobbyDownloadedOverlay_ = overlay;
        lobbyDownloadedMap_ = map;
        lobbyDownloadedLanguage_ = language;
        lobbyDownloadedRevision_ = revision;
    }
    return lobbyDownloadedMission_.map.empty() ? nullptr : &lobbyDownloadedMission_;
}

void Menu::resolveUserMap(GameStart& start) const {
    // Saves and replays persist the file name. Explicit overlays (a download or
    // an editor test) and installed names always have priority over a package.
    if (!start.mapFile.empty() || !start.contentOverlay.empty()) return;
    const auto* package = library_.package(start.map, !start.skirmish);
    if (!package) {
        if (start.mp || userMapsDir_.empty() || !start.map.starts_with("W")) return;
        const editor::workshop::Store store(userMapsDir_);
        const auto found = store.identify(start.map);
        editor::workshop::Package item;
        std::string error;
        if (found.chapter >= 0 && store.open(found.id, item, error) && store.ready(found.id, item, found.chapter, error)) start.contentOverlay = store.directory(found.id, found.chapter);
        return;
    }
    if (start.mp && start.mp->dataHash &&
        mpContent(dataDir_, !start.skirmish, start.map, start.mp->campaignId, package->dir).lobbyHash() != start.mp->dataHash)
        return;
    start.contentOverlay = package->dir;
    if (start.briefing.empty() && package->mission) start.briefing = package->description;
}

// A co-op game's GameStart: the mission's briefing (online co-op starts carry none: the Emperor and community missions
// had no in-game briefing) and its co-op note, from this player's mission list (campaigns, custom / built-in campaigns,
// or the files received in the lobby). Presentation only.
void Menu::fillCoopBriefing(GameStart& gs) {
    if (!gs.mp || !gs.mp->campaign()) return;
    const MissionInfo* m = lobbyDownloadedMission(gs.map);
    if (!m && !gs.contentOverlay.empty()) {
        const auto* package = library_.package(gs.map, true);
        if (package && package->dir == gs.contentOverlay) {
            if (gs.briefing.empty()) gs.briefing = package->description;
            return;
        }
    }
    if (!m) {
        for (const auto& h : catalog_.campaign)
            for (const MissionInfo& mi : h) if (!m && SDL_strcasecmp(mi.map.c_str(), gs.map.c_str()) == 0) m = &mi;
        for (const MissionInfo& mi : catalog_.custom)
            if (!m && SDL_strcasecmp(mi.map.c_str(), gs.map.c_str()) == 0) m = &mi;
    }
    if (!m) return;
    if (gs.briefing.empty() && !m->briefingNeedsUnverifiedUib) gs.briefing = m->briefing;
    gs.coopBriefing = m->coopBriefing;
}

// The co-op lobby's local Briefing overlay: the mission's full name and briefing text, and Watch cutscene when
// the campaign's briefing movie (MVE_<HOUSE><n>) exists. Nothing is sent: only this player sees it.
MenuResult Menu::lobbyBriefingPage(const std::string& map, const net::LobbyState* phase) {
    MenuResult res;
    backdrop(multi_, 0.6f);
    const MissionInfo* m = nullptr;
    const bool haveFiles = lobbyHasMatchingContent();
    const auto* downloaded = lobbyDownloadedMission(map);
    if (haveFiles && !downloaded) {
        for (const auto& h : catalog_.campaign)
            for (const MissionInfo& mi : h) if (!m && SDL_strcasecmp(mi.map.c_str(), map.c_str()) == 0) m = &mi;
        for (const MissionInfo& mi : catalog_.custom)
            if (!m && SDL_strcasecmp(mi.map.c_str(), map.c_str()) == 0) m = &mi;
    }
    const SDL_FRect box = st_.r(40, 16, 560, 336);
    ui_.panel(box, Colour{14, 10, 7, 225});
    const float pad = 16 * st_.s;
    ui_.text(tr("MISSION BRIEFING"), box.x + pad, box.y + pad, theme::kAccent, ts_);
    const float hs = ui_.textScale + 1;
    std::string name = m ? m->name : net_ ? uiUtf8(net_->lobby().set.missionTitle) : map;
    if (m && m->standardName && formats::lang::activeCodepage() == formats::lang::kUtf8) {
        const auto& missions = mpMissions();
        const auto listed = std::find_if(missions.begin(), missions.end(), [&](const MpMission& entry) {
            return SDL_strcasecmp(entry.map.c_str(), map.c_str()) == 0;
        });
        if (listed != missions.end()) name = listed->title;
    }
    if (downloaded && !downloaded->name.empty()) name = downloaded->name;
    if (name.empty()) name = map;
    ui_.text(ui_.ellipsize(name, box.w - 2 * pad, hs), box.x + pad, box.y + pad + ui_.textHeight(ts_) + 4 * ts_, theme::kTitle, hs);
    const float top = box.y + pad + 50 * st_.s;
    ui_.fill({box.x + pad, top - 8 * st_.s, box.w - 2 * pad, 1}, Colour{theme::kEdge.r, theme::kEdge.g, theme::kEdge.b, 180});
    const SDL_FRect textR{box.x + pad, top, box.w - 2 * pad, box.y + box.h - top - pad};
    const MissionInfo* briefing = downloaded ? downloaded : m;
    std::string txt;
    if (briefing && (!briefing->briefingNeedsUnverifiedUib || !net_ || net_->isHost())) txt = briefing->briefing;
    // The mission's co-op note (CoopBriefing=, 0.0.7; MrChaser and strategyfun's co-op stream, E6V1), after the briefing.
    if (briefing && !briefing->coopBriefing.empty() && !txt.empty()) txt += "\n\n" + std::string(tr("Co-op")) + ": " + briefing->coopBriefing;
    if (txt.empty()) {
        const bool loading = net_ && net_->lobby().set.loading();
        txt = tr(haveFiles || loading ? "(No briefing text.)"
                                     : "You do not have the files of this mission. Install the same community content as the host.");
    }
    const float total = ui_.wrapped(txt, textR, theme::kText, ui_.fitScale(txt, textR, {ui_.textScale, ts_}), lobbyBriefScroll_);
    lobbyBriefScroll_ = std::clamp(lobbyBriefScroll_, 0.f, std::max(0.f, total - textR.h));
    if (total > textR.h) ui_.text(tr("(scroll for more)"), box.x + box.w - pad, box.y + box.h - pad / 2 - ui_.textHeight(ts_) / 2, theme::kDim, ts_, Align::Right);
    int h = 0;
    const std::string movie = missionMovie(map, h);
    const bool hasMovie = !movie.empty() && (!net_ || net_->lobby().set.cutscenes == game::CoopCutscenes::Each);  // (Together plays it for everybody at the start; Off: none)
    const bool canWatch = hasMovie && movies_->available(movie, h);
    if (!phase) {  // the optional, local-only overlay
        const bool back = ui_.button(st_.r(40, 362, 110, 24), tr("Back"));
        if (hasMovie && ui_.button(st_.r(160, 362, 170, 24), tr("Watch cutscene"), ButtonStyle::Primary, canWatch) && canWatch) movies_->play(movie, h, true);
        if (back || ui_.takeBack()) lobbyBriefing_ = false;
        return res;
    }
    // The synchronized briefing: Continue when done, then wait for the others; the host can start without waiting.
    const bool host = net_ && net_->isHost();
    const int me = net_ ? net_->myRow() : -1;
    const bool done = me >= 0 && me < static_cast<int>(phase->players.size()) && phase->players[static_cast<std::size_t>(me)].briefDone;
    const std::vector<std::string> waiting = net::briefingWaitingFor(*phase);
    if (hasMovie && ui_.button(st_.r(40, 362, 120, 24), tr("Watch cutscene"), ButtonStyle::Normal, canWatch) && canWatch) movies_->play(movie, h, true);
    if (!done) {
        if (ui_.button(st_.r(460, 362, 140, 24), tr("Continue"), ButtonStyle::Primary) || ui_.takeActivate()) {
            if (host) net_->lobbyHost()->hostBriefed();
            else if (net_->lobbyClient()) {
                net_->lobbyClient()->mine().briefDone = true;
                net_->lobbyClient()->changed();
            }
        }
    } else {
        std::string names;
        for (const std::string& w : waiting) names += (names.empty() ? "" : ", ") + uiUtf8(w);
        const std::string msg = names.empty() ? std::string(tr("Starting...")) : trf("Waiting for %s...", names.c_str());
        ui_.text(ui_.ellipsize(msg, box.w - 2 * pad, ts_), st_.r(56, 338, 0, 0).x, st_.r(0, 338, 0, 0).y, theme::kAccent, ts_);
    }
    if (host) {
        if (ui_.button(st_.r(310, 362, 130, 24), tr("Cancel briefing"))) net_->lobbyHost()->cancelBriefing();
    } else if (ui_.button(st_.r(170, 362, 100, 24), tr("Leave"))) {
        stopTextInput();
        net_->leave();
        net_.reset();
        for (auto& p : previewNet_) p.reset();
        open(MenuPage::Multiplayer);
    }
    (void)ui_.takeBack();
    return res;
}

// The host's chooser in the lobby: the maps (Original / Community) or the co-op missions (Original campaigns,
// Emperor, one group per community campaign) as a grouped list with the preview; Choose applies it and clears
// everybody's Ready (their files are checked against the new choice).
// The free colour picker (docs/multiplayer.md "Free colours"): a page of its own over the lobby. Apply sends the row's
// colour (a client: LobbyClient::mine, the host's word wins; the host: its live row) and remembers it in settings.ini.
MenuResult Menu::lobbyColourPage() {
    MenuResult res;
    backdrop(multi_, 0.4f);
    net::LobbyHost* lh = net_ ? net_->lobbyHost() : nullptr;
    net::LobbyClient* lc = net_ ? net_->lobbyClient() : nullptr;
    const int me = net_ ? net_->myRow() : -1;
    if (!net_ || !net_->inLobby() || me < 0 || (!lh && !lc)) {
        lobbyColourPick_ = false;
        return res;
    }
    const net::LobbyState L = net_->lobby();
    title(tr("Choose your colour"), 30, 18);
    auto check = [&](std::uint32_t rgb, int preset) {
        ColourPicker::Verdict v;
        if (preset >= 0) {
            if (!net::colourFree(L, me, preset)) {
                v.ok = false;
                v.note = "Another player or a mission side already has this colour.";
                if (const int c = net::firstFreeColour(L, me); net::colourFree(L, me, c)) v.suggestion = formats::presetRgb(c);
            }
            return v;
        }
        const formats::ColourVerdict cv = net::colourVerdict(L, me, rgb);
        if (cv.ok()) return v;
        v.ok = false;
        v.suggestion = cv.suggestion;
        switch (cv.problem) {
            case formats::ColourProblem::TooDark: v.note = "Too dark: your units would vanish against the sand."; break;
            case formats::ColourProblem::TooPale: v.note = "Too pale: your units would wash out."; break;
            case formats::ColourProblem::TooGrey: v.note = "Too grey: pick a colour with more colour in it."; break;
            default: v.note = "Practically the same as another player's colour."; break;
        }
        return v;
    };
    const auto stage = [this](float x, float y, float w, float h) { return st_.r(x, y, w, h); };
    const ColourPicker::Result r = colourPicker_.draw(ui_, stage, ui_.textScale, check);
    if (r == ColourPicker::Result::Apply) {
        const bool custom = colourPicker_.preset() < 0;
        const std::uint32_t rgb = custom ? colourPicker_.rgb() : 0;
        const int preset = custom ? formats::nearestPreset(rgb) : colourPicker_.preset();
        net::LobbyPlayer& row = lh ? lh->edit().players[static_cast<std::size_t>(me)] : lc->mine();
        row.color = preset;
        row.customRgb = rgb;
        if (lh) lh->changed(false);
        else lc->changed();
        settings_.skirmishColour = preset;
        settings_.customColour = int(rgb);
    }
    if (r != ColourPicker::Result::Open) lobbyColourPick_ = false;
    return res;
}

MenuResult Menu::lobbyPickerPage() {
    MenuResult res;
    backdrop(multi_, 0.4f);
    net::LobbyHost* lh = net_ ? net_->lobbyHost() : nullptr;
    const bool mission = lobbyPicker_ == 2;
    if (!lh) {
        lobbyPicker_ = 0;
        return res;
    }
    title(tr(mission ? "Choose a mission" : "Choose a map"), 30, 18);
    std::vector<MpEntry> entries;
    std::string info;
    if (mission) {
        for (const auto& m : mpMissions()) entries.push_back({m.title, "", m.group});
    } else {
        for (const auto& m : mpMaps()) entries.push_back({m.name, m.detail, m.group});
    }
    const SDL_FRect listR = st_.r(28, 52, 330, 300);
    groupedList(listR, entries, lobbyPickerSel_, lobbyPickerScroll_);
    const SDL_FRect pv = st_.r(372, 52, 250, 130);
    ui_.fill(pv, Colour{0, 0, 0, 170});
    if (!entries.empty()) {
        if (mission) {
            const MpMission& m = mpMissions()[static_cast<std::size_t>(lobbyPickerSel_)];
            net::LobbySettings probe;
            if (mpMissionInto(probe, lobbyPickerSel_)) {
                info = trf("You play %s", tr(houseName(probe.missionHouse)));
            } else {
                info = tr("This mission cannot be played here");
            }
            info += "\n" + m.group;
        } else {
            const MpMap& m = mpMaps()[static_cast<std::size_t>(lobbyPickerSel_)];
            mpPreview(m.file, false, m.overlay);
            info = trf("Up to %d players", m.maxPlayers) + "\n" + m.group;
        }
    }
    if (mission) mpHiddenMapBox(pv);
    const bool available = !entries.empty() && (mission || mapOverview(ui_, preview_, pv, mpPreviewInfo_, ts_, st_.s, settings_.threeD(), info));
    ui_.outline(pv, Colour{0, 0, 0, 220});
    ui_.wrapped(info, st_.r(372, 188, 250, 80), theme::kDim, ts_);
    const bool choose = (ui_.button(st_.r(520, 367, 104, 22), tr("Choose"), ButtonStyle::Primary, available) || ui_.takeActivate()) && available;
    const bool cancel = ui_.button(st_.r(20, 367, 100, 22), tr("Cancel")) || ui_.takeBack();
    if (choose) {
        net::LobbySettings edit = lh->state().set;
        if (mission) {
            mpMissionSel_ = lobbyPickerSel_;
            mpMissionInto(edit, lobbyPickerSel_);
        } else {
            mpMapSel_ = lobbyPickerSel_;
            mpMapInto(edit, lobbyPickerSel_);
        }
        lh->edit().set = edit;
        auto& rows = lh->edit().players;
        if (!mission) {
            int humans = 0;
            for (const auto& p : rows) humans += p.human;
            const bool coop = edit.mode == net::LobbyMode::CoopSkirmish;
            while (static_cast<int>(rows.size()) > (coop ? edit.maxPlayers - 1 + humans : edit.maxPlayers) && !rows.back().human) rows.pop_back();
        }
        lh->changed(true);
    }
    if (choose || cancel) lobbyPicker_ = 0;
    return res;
}

MenuResult Menu::pageLobby() {
    MenuResult res;
    if (net_ && net_->waitingForHost()) return lobbyReturningPage();  // "Back to lobby": the host is not back yet
    backdrop(multi_, 0.2f);
    if (!net_ || !net_->inLobby()) {
        open(MenuPage::Multiplayer);
        return res;
    }
    enterPressed_ = false;
    if (editField_ >= 0) {
        enterPressed_ = ui_.takeActivate();
        if (ui_.takeBack()) stopTextInput();
    }
    const bool host = net_->isHost();
    net::LobbyHost* lh = net_->lobbyHost();
    net::LobbyClient* lc = net_->lobbyClient();
    const net::LobbyState L = net_->lobby();  // (a copy: edits below change the live one)
    const net::LobbySettings& set = L.set;
    const int me = net_->myRow();
    const bool campaign = set.mode == net::LobbyMode::CoopCampaign, coop = set.mode == net::LobbyMode::CoopSkirmish;
    // Keep the compact lobby inside the safe area. The map opens into a full touch picker.
    if (phoneUi() && !phoneText()) {  // (Enhanced menus: backdrop's wide stage is inside it already)
        const auto bounds = safeArea();
        st_.s = std::min(bounds.w / 640.f, bounds.h / 400.f);
        st_.x = bounds.x + (bounds.w - 640 * st_.s) * .5f;
        st_.y = bounds.y + (bounds.h - 400 * st_.s) * .5f;
    }
    // (the wide stage of a phone has room for the largest text its 16 unit rows take)
    const float rs = phoneText() ? std::min(st_.s * .95f, ts_) : std::min(st_.s * .67f, std::max(ts_, std::round((ts_ + ui_.textScale) * 0.5f * 2) / 2));
    struct ScaleBack {
        Ui& ui;
        float v;
        ~ScaleBack() { ui.textScale = v; }
    } scaleBack{ui_, ui_.textScale};
    if (!L.moviePhase) lobbyMovieStarted_ = lobbyMovieMine_ = false;
    if (campaign && L.moviePhase) return lobbyMoviePage(set.mission, L);  // Cutscenes: Together: the intro movie for everybody
    if (campaign && L.briefPhase) return lobbyBriefingPage(set.mission, &L);  // the synchronized briefing before the start
    if (lobbyBriefing_ && campaign) return lobbyBriefingPage(set.mission, nullptr);
    lobbyBriefing_ = false;
    if (lobbyColourPick_) return lobbyColourPage();
    // The saved free colour goes to the host once, when this client's row is known (the host may refuse it).
    if (lc && me >= 0 && lobbyColourSentFor_ != lc) {
        lobbyColourSentFor_ = lc;
        if (settings_.customColour && !lc->mine().customRgb && !set.loading() && !(campaign && set.mode == net::LobbyMode::CoopCampaign && me == 0)) {
            lc->mine().customRgb = std::uint32_t(settings_.customColour);
            lc->mine().color = formats::nearestPreset(lc->mine().customRgb);
            lc->changed();
        }
    }
    if (host) mpRememberLobby(L);  // (settings.ini: the next hosted room of this mode starts from this lobby)
    if (lobbyPicker_ != 0 && host && !set.loading()) return lobbyPickerPage();
    lobbyPicker_ = 0;
    const bool haveFiles = lobbyHasMatchingContent();
    const auto* downloadedMission = campaign ? lobbyDownloadedMission(set.mission) : nullptr;
    const bool useLocalMap = !campaign && haveFiles && net_->lobbyContentOverlay().empty();
    std::string where = uiUtf8(campaign ? set.missionTitle : set.mapTitle);
    if (campaign) {
        if (downloadedMission) {
            if (!downloadedMission->name.empty()) where = downloadedMission->name;
        } else if (haveFiles) {
            const auto& missions = mpMissions();
            const auto local = std::find_if(missions.begin(), missions.end(), [&](const MpMission& m) {
                return SDL_strcasecmp(m.map.c_str(), set.mission.c_str()) == 0 && m.campaignId == set.campaignId;
            });
            if (local != missions.end()) where = local->title;
        }
        if (where.empty()) where = set.mission;
    } else {
        if (useLocalMap) where = mpMapTitle(set.mapTitle, set.map, host);
        else if (where.empty()) where = set.map;
    }
    const bool selectable = !campaign && !set.loading();
    auto canPick = [&](int row) {
        if (!selectable || row < 0 || row >= int(L.players.size())) return false;
        const bool human = L.players[std::size_t(row)].human;
        return human ? row == me && (!coop || row == 0) : host;
    };
    if (!canPick(lobbyPickSeat_)) lobbyPickSeat_ = canPick(me) ? me : -1;
    StartPicks picks;
    setup_ui::Swatches colours{};
    {
        picks.count = selectable ? set.startSlots() : 0;
        picks.shared = (set.rules & game::mp_rules::kSharedStarts) != 0;
        picks.at.fill(-1);
        for (std::size_t i = 0; selectable && i < L.players.size(); ++i) {
            const auto& p = lc && int(i) == me ? lc->mine() : L.players[i];
            if (coop && i && p.human) continue;
            picks.at[i] = p.spawn;
            colours[i] = rowSwatch(p);
        }
    }
    const bool mapAvailable = selectable && (haveFiles || !set.contentHash);
    if (!mapAvailable) lobbyMapLarge_ = false;
    else mpPreview(set.map, false, net_->lobbyContentOverlay());
    auto sendPick = [&] {
        if (!canPick(lobbyPickSeat_)) return;
        const int chosen = picks.at[std::size_t(lobbyPickSeat_)];
        if (lc) {
            lc->mine().spawn = chosen;
            lc->changed();
        } else if (host) {
            lh->edit().players[std::size_t(lobbyPickSeat_)].spawn = chosen;
            lh->changed(false);
        }
    };
    if (lobbyMapLarge_) {
        std::vector<setup_ui::Seat> rows;
        for (std::size_t i = 0; i < L.players.size(); ++i) {
            const auto& p = int(i) == me && lc ? lc->mine() : L.players[i];
            rows.push_back({int(i) == me ? tr("You") : uiUtf8(p.name), p.house, canPick(int(i))});
            if (i && coop && p.human) {
                rows.back().house = rows.front().house;
                rows.back().name += " (" + std::string(tr("shared")) + ")";
                colours[i] = colours[0];
            }
        }
        const float unit = phoneUi() ? dp() : st_.s * .7f;
        const SDL_FRect area = phoneUi() ? safeArea() : st_.r(14, 14, 612, 372);
        if (setup_ui::chooseOnMap(ui_, preview_, area, unit, ts_ * 1.1f, picks, colours, lobbyPickSeat_, rows, lobbyMapScroll_,
                                  lobbyMapLarge_))
            sendPick();
        return res;
    }
    if (phoneUi()) {
        ui_.textScale = phoneText() ? st_.s : st_.s * .8f;
        ts_ = rs;
    }
    title(std::string(tr("Lobby")) + "  -  " + where, 30, 18);
    ui_.textScale = rs;
    const float s = ui_.textScale;
    {
        std::string sub = std::string(tr(modeName(set.mode)));
        // The AI rule for everybody at a glance (the computer players' behaviour; also in the rules below).
        sub += set.experimentalMap() ? std::string("   ") + tr("Modern AI only")
                                     : std::string("   ") + tr("AI") + ": " + tr((set.rules & game::mp_rules::kModernAi) ? "Modern" : "Original");
        if (host && net_->online()) {
            sub += "   " + lobbyOnlineLine();
        } else if (host) {
            std::string addrs;
            for (const std::string& a : net::localAddresses()) addrs += (addrs.empty() ? "" : ", ") + a;
            sub += "   " + trf("Others join: %s (UDP port %d)", addrs.empty() ? "127.0.0.1" : addrs.c_str(), int(net_->port()));
        } else {
            const std::string hostName = L.players.empty() ? "?" : uiUtf8(L.players[0].name);
            sub += "   " + trf("Host: %s (%s)", hostName.c_str(), net_->address().c_str());
        }
        const SDL_FRect p = st_.r(32, 44, 0, 0);
        ui_.text(ui_.ellipsize(sub, st_.r(0, 0, net_->online() ? 466 : 580, 0).w, rs), p.x, p.y, theme::kDim, rs);
        lobbyOnlineButton(st_.r(504, 40, 120, 15));  // internet host: Copy invite link
    }
    // Players.
    const SDL_FRect pp = st_.r(20, 56, 400, 168);
    ui_.panel(pp);
    const float cols[] = {
        26, 140, selectable ? 212.f : 216.f, selectable ? 265.f : 280.f, selectable ? 294.f : 324.f, selectable ? 338.f : 372.f, 371, 402};
    {
        const char* heads[] = {"Player", "House", "Colour", "Team", "Position", "Ready", "Credits"};
        for (int i = 0; i < (selectable ? 7 : 6); ++i) {
            if (selectable && i > 0) {
                std::string label = tr(heads[i]);
                if (i == 5) label = std::string(tr("AI")) + "/" + tr("Ready");
                setup_ui::centred(ui_, st_.r(cols[i], 58, cols[i + 1] - cols[i], 15), label, rs, theme::kDim);
            } else {
                const SDL_FRect h = st_.r(cols[i], 60, 0, 0);
                ui_.text(tr(heads[i]), h.x, h.y, theme::kDim, rs);
            }
        }
    }
    const std::vector<std::string> teams = {"-", "1", "2", "3", "4"};
    const std::vector<int> seats = net::lobbySeats(L);  // a saved game: the saved player each row takes
    int humanIndex = 0;
    int removeRow = -1;
    for (int row = 0; row < static_cast<int>(L.players.size()); ++row) {
        const net::LobbyPlayer& p = L.players[static_cast<std::size_t>(row)];
        const float y = 74 + row * 18.0f;
        const bool mine = row == me;
        const bool hostEditsComputer = host && !p.human;
        if (mine) ui_.fill(st_.r(22, y - 1, 396, 18), Colour{255, 200, 120, 26});
        if (canPick(row)) {
            const auto target = st_.r(25, y, 112, 16);
            if (ui_.button(target, "", row == lobbyPickSeat_ ? ButtonStyle::Primary : ButtonStyle::Subtle)) lobbyPickSeat_ = row;
            ui_.describe(target, tr("Select a player, then a number on the map."));
        }
        // Name.
        {
            const SDL_FRect n = st_.r(cols[0], y + 2, 0, 0);
            std::string name = uiUtf8(p.name);
            if (!p.human && p.name == "Computer") name = tr("Computer");
            else if (!p.human && p.name.starts_with("Computer ") && p.name.size() > 9 &&
                     p.name.find_first_not_of("0123456789", 9) == std::string::npos)
                name = std::string(tr("Computer")) + p.name.substr(8);
            if (row == 0) name += "  (" + std::string(tr("host")) + ")";
            const bool showFiles = p.human && set.contentHash != 0 && !set.loading();
            ui_.text(ui_.ellipsize(name, st_.r(0, 0, showFiles ? 80 : 110, 0).w, rs), n.x, n.y, p.human ? theme::kText : theme::kDim, rs);
            if (showFiles) {  // do this machine's files for the chosen map / mission match the host's?
                const char* label = "OK";
                Colour c{140, 220, 120, 255};
                switch (p.files) {
                case net::FilesState::Same: break;
                case net::FilesState::Missing: label = "Missing"; c = theme::kBad; break;
                case net::FilesState::Different: label = "Different"; c = theme::kBad; break;
                case net::FilesState::Unknown: label = "..."; c = theme::kDim; break;
                }
                // A file transfer from the host running for this row: its progress (the joiner's own row from its live state).
                net::XferState xs = p.xfer;
                int pct = p.xferPct;
                if (mine && lc) {
                    const NetConnect::Transfer xt = net_->transfer();
                    xs = xt.state;
                    pct = static_cast<int>(xt.progress * 100.0f);
                }
                if (p.files != net::FilesState::Same && xs == net::XferState::Running) {
                    const SDL_FRect bar = st_.r(96, y + 3, 40, 11);
                    ui_.fill(bar, Colour{0, 0, 0, 170});
                    ui_.fill(SDL_FRect{bar.x, bar.y, bar.w * std::clamp(pct, 0, 100) / 100.0f, bar.h}, theme::kAccent);
                    ui_.outline(bar, Colour{0, 0, 0, 230}, 1);
                    ui_.text(std::to_string(std::clamp(pct, 0, 100)) + "%", bar.x + bar.w / 2, bar.y + (bar.h - ui_.textHeight(rs)) / 2, theme::kText, rs,
                             Align::Centre);
                } else {
                    const SDL_FRect f = st_.r(136, y + 2, 0, 0);
                    ui_.text(ui_.ellipsize(tr(label), st_.r(0, 0, 54, 0).w, rs), f.x, f.y, c, rs, Align::Right);
                }
            }
        }
        // What this row may change: its own row (a client: through LobbyClient), the host's computer rows.
        net::LobbyPlayer want = mine && lc ? lc->mine() : p;
        bool changed = false;
        auto cycle = [&](float x, float w, const std::string& label, bool editable, Colour c = theme::kText) -> bool {
            const SDL_FRect r = st_.r(x, y, w, 16);
            if (selectable) {
                const bool hit = editable && ui_.button(r, "");
                setup_ui::centred(ui_, r, label, rs, editable ? theme::kText : c);
                if (hit && canPick(row)) lobbyPickSeat_ = row;
                return hit;
            }
            if (editable) return ui_.button(r, label, ButtonStyle::Normal, true);
            ui_.text(ui_.ellipsize(label, r.w, rs), r.x + 3 * s, r.y + (r.h - ui_.textHeight(rs)) / 2, c, rs);
            return false;
        };
        const bool sharedPartner = (coop || campaign) && p.human && humanIndex > 0;
        if (set.loading() && p.human) {
            // A saved game: the row takes one of the saved players' seats (its side, house and colour as saved).
            const int seat = seats[static_cast<std::size_t>(row)];
            const std::string label = seat >= 0 && seat < static_cast<int>(set.saveSeats.size())
                                          ? trf("Plays %s (side %d)", uiUtf8(set.saveSeats[static_cast<std::size_t>(seat)].name).c_str(),
                                                set.saveSeats[static_cast<std::size_t>(seat)].side + 1)
                                          : std::string(tr("No seat left"));
            if (cycle(cols[1], 230, label, mine)) {
                const int n = static_cast<int>(set.saveSeats.size());
                for (int step = 1; step <= n; ++step) {
                    const int next = ((seat < 0 ? -1 : seat) + step) % n;
                    bool taken = !set.saveSeats[static_cast<std::size_t>(next)].human;
                    for (std::size_t i = 0; i < L.players.size(); ++i)
                        if (static_cast<int>(i) != row && seats[i] == next) taken = true;
                    if (!taken) {
                        want.seat = next;
                        break;
                    }
                }
                changed = true;
            }
        } else if (campaign && p.human && humanIndex == 1 && set.ownBase()) {
            // Own base: player 2 picks the house (Atreides / Harkonnen / Ordos) and the colour of the new side.
            // (a wide house cell and the colour where Team / Position would be: a mission has neither)
            if (!set.partnerHouseFree) want.house = game::coopDefaultHouse(set.missionHouse);  // rule: the mission's house
            else want.house = game::coopFreeHouse(want.house);
            if (cycle(cols[1], 134, trf("Own base - %s", tr(coopHouseName(want.house))), mine && set.partnerHouseFree, theme::kAccent)) {
                want.house = game::coopNextFreeHouse(want.house);  // free choice: any of the five, an enemy's too (told apart by colour)
                changed = true;
            }
            const SDL_FRect sw = st_.r(cols[3] + 2, y + 3, 10, 10);
            want.color = game::coopPartnerColour(set.usedColours, want.color);  // only colours no mission side shows
            ui_.fill(sw, rowSwatch(want));
            ui_.outline(sw, Colour{0, 0, 0, 255}, 1);
            if (mine && ui_.button(st_.r(cols[3] + 16, y, 24, 16), "...", ButtonStyle::Normal, true)) {  // the colour picker
                colourPicker_.open(net::rowRgb(want), want.customRgb ? -1 : want.color);
                lobbyColourPick_ = true;
            }
        } else if (campaign && p.human) {
            const bool ally = humanIndex == 1 && set.takeAlly();
            const std::string role = ally ? trf("Ally - %s", tr(houseName(set.allyHouse))) : trf("Mission side - %s", tr(houseName(set.missionHouse)));
            const SDL_FRect r = st_.r(cols[1], y + 2, 0, 0);
            ui_.text(role + (humanIndex > 0 && !ally ? std::string("  (") + tr("shared") + ")" : std::string()), r.x, r.y, theme::kAccent, rs);
        } else if (sharedPartner) {
            const SDL_FRect r = st_.r(cols[1], y + 2, 0, 0);
            ui_.text(tr("shares the host's base"), r.x, r.y, theme::kAccent, rs);
        } else {
            // The badge and the text are one house control. The emblem identifies
            // the faction even when the player chooses a different army colour.
            const int emblem = want.house;
            const bool random = !game::skirmishHouseValid(emblem);
            const auto label = std::string(tr(random ? "Random" : skirmishHouseName(want.house)));
            const bool edit = !set.loading() && (mine || hostEditsComputer);
            const auto hr = st_.r(cols[1], y, 70, 16);
            if (edit && ui_.button(hr, "")) {
                want.house = nextSkirmishHouse(random ? -1 : want.house, !p.human);
                if (canPick(row)) lobbyPickSeat_ = row;
                changed = true;
            }
            const float icon = random ? 0.f : 16.f;
            setup_ui::badge(ui_, st_.r(cols[1] + 1, y + 1, 14, 14), emblem);
            setup_ui::centred(ui_, st_.r(cols[1] + icon, y, 70 - icon, 16), label, rs, p.human || edit ? theme::kText : theme::kDim);
            // Colour.
            if (p.human) {
                const SDL_FRect sw = st_.r(cols[2], y + 3, 10, 10);
                ui_.fill(sw, rowSwatch(want));
                ui_.outline(sw, Colour{0, 0, 0, 255}, 1);
                if (cycle(cols[2] + 12, 39, want.customRgb ? tr("Custom") : tr(colourName(want.color)), mine && selectable)) {  // opens the picker
                    colourPicker_.open(net::rowRgb(want), want.customRgb ? -1 : want.color);
                    lobbyColourPick_ = true;
                }
            } else {  // a computer player: automatic (drawn as the original) or a preset no other row uses
                if (want.color >= 0) {
                    const SDL_FRect sw = st_.r(cols[2], y + 3, 10, 10);
                    ui_.fill(sw, rowSwatch(want));
                    ui_.outline(sw, Colour{0, 0, 0, 255}, 1);
                }
                if (cycle(cols[2] + 12, 39, want.color < 0 ? tr("Auto") : tr(colourName(want.color)), edit, theme::kDim)) {
                    // Same eight choices as the offline roster. A co-op guest shares the host's army.
                    int next = want.color;
                    for (int step = 0; step < 9; ++step) {
                        next = next >= 7 ? -1 : next + 1;
                        if (next < 0) break;
                        if (!net::colourFree(L, row, next)) continue;
                        if (coop) {
                            bool taken = false;
                            for (std::size_t i = 0; i < L.players.size(); ++i)
                                if (int(i) != row && (!i || !L.players[i].human) && L.players[i].color == next) taken = true;
                            if (taken) continue;
                        }
                        break;
                    }
                    want.color = next;
                    changed = true;
                }
            }
            // Team and flag number.
            if (cycle(cols[3], 27, teams[static_cast<std::size_t>(std::clamp(want.team, 0, 4))], edit)) {
                want.team = (want.team + 1) % 5;
                changed = true;
            }
            const std::string sp = want.spawn < 0 ? std::string(tr("Random")) : std::to_string(want.spawn + 1);
            if (cycle(cols[4], 42, sp, canPick(row))) {
                want.spawn = picks.cycle(row);
                changed = true;
            }
            if (selectable) {
                const auto amount = p.human              ? std::to_string(set.credits)
                                    : want.aiCredits < 0 ? std::string(tr("Auto"))
                                                         : std::to_string(want.aiCredits);
                if (cycle(cols[6], 30, amount, hostEditsComputer, theme::kDim)) {
                    want.aiCredits = setup_ui::nextBudget(want.aiCredits);
                    changed = true;
                }
                if (!p.human) ui_.describe(st_.r(cols[6], y, 30, 16), tr("Auto credits follow difficulty and enemy strength."));
            }
        }
        // Ready.
        {
            const SDL_FRect r = st_.r(cols[5], y + 2, 0, 0);
            if (set.loading() && p.human && !p.haveSave) {
                // The host's save on its way to this row (crc4430, GitHub #67): the percentage, else "No save".
                net::XferState xs = p.xfer;
                int pct = p.xferPct;
                if (mine && lc) {
                    const NetConnect::Transfer xt = net_->transfer();
                    xs = xt.state;
                    pct = static_cast<int>(xt.progress * 100.0f);
                }
                if (xs == net::XferState::Running || xs == net::XferState::Done) ui_.text(std::to_string(std::clamp(pct, 0, 100)) + "%", r.x, r.y, theme::kAccent, rs);
                else ui_.text(tr("No save"), r.x, r.y, theme::kBad, rs);
            }
            else if (row == 0) ui_.text(tr("Host"), r.x, r.y, theme::kDim, rs);
            else if (!p.human) {  // the computer player's own AI difficulty (-1: the lobby's), the host cycles it
                const int d = want.difficulty >= 0 ? want.difficulty : std::clamp(set.difficulty, 0, 2);
                const char* dl = d == 0 ? "Easy" : d == 2 ? "Hard" : "Normal";
                if (cycle(cols[5], 31, tr(want.difficulty < 0 ? "Auto" : dl), hostEditsComputer && !set.loading(), theme::kDim)) {
                    want.difficulty = want.difficulty == 2 ? -1 : want.difficulty + 1;
                    changed = true;
                }
            } else
                setup_ui::centred(ui_, st_.r(cols[5], y, 31, 16), p.ready ? tr("Ready") : "...", rs,
                                  p.ready ? Colour{140, 220, 120, 255} : theme::kDim);
        }
        if (host && row > 0 && ui_.button(st_.r(402, y, 14, 16), "x", ButtonStyle::Subtle)) removeRow = row;
        if (changed) {
            if (mine && lc) {
                lc->mine() = want;
                lc->changed();
            } else if (host) {
                net::LobbyPlayer& live = lh->edit().players[static_cast<std::size_t>(row)];
                live.house = want.house;
                live.color = want.color;
                live.customRgb = want.customRgb;
                live.team = want.team;
                live.spawn = want.spawn;
                live.seat = want.seat;
                live.difficulty = want.difficulty;
                live.aiCredits = want.aiCredits;
                lh->changed(false);
            }
        }
        if (p.human) ++humanIndex;
    }
    if (host && removeRow > 0) {
        lh->removeRow(removeRow);
        lobbyPickSeat_=me;
    }
    if (!host && me >= 0 && me < static_cast<int>(L.players.size()) && !set.loading() && set.contentHash != 0) {
        // This player's own files do not match: say what to do (the host cannot start until they do).
        const net::FilesState f = L.players[static_cast<std::size_t>(me)].files;
        const NetConnect::Transfer xt = net_->transfer();
        const bool fake = xt.state == net::XferState::Running && f == net::FilesState::Same;  // (screenshots)
        if (f == net::FilesState::Missing || f == net::FilesState::Different || fake) {
            // The in-lobby file transfer (docs/multiplayer.md section 14): progress, "Get files from host", or why not.
            std::string msg;
            Colour mc = theme::kBad;
            const SDL_FRect area = st_.r(26, 190, 388, 32);
            if (xt.state == net::XferState::Running) {
                const SDL_FRect bar = st_.r(26, 192, 388, 10);
                ui_.fill(bar, Colour{0, 0, 0, 170});
                ui_.fill(SDL_FRect{bar.x, bar.y, bar.w * std::clamp(xt.progress, 0.0f, 1.0f), bar.h}, theme::kAccent);
                ui_.outline(bar, Colour{0, 0, 0, 230}, 1);
                const int pct = static_cast<int>(std::clamp(xt.progress, 0.0f, 1.0f) * 100.0f);
                const std::string t = xt.total ? trf("Getting the files from the host: %d%% (%.1f of %.1f MB)", pct, xt.done / 1048576.0, xt.total / 1048576.0)
                                               : trf("Getting the file list from the host...");
                ui_.text(ui_.ellipsize(t, area.w, rs), area.x, st_.r(0, 206, 0, 0).y, theme::kText, rs);
            } else if (xt.state == net::XferState::Done) {
                ui_.wrapped(tr("Files received. Checking them..."), area, theme::kDim, ts_);
            } else if (xt.state == net::XferState::MissingOriginal || (set.transfer == net::XferAvail::Nothing && set.contentHash != 0)) {
                msg = tr("Missing original game data: install the game data");
            } else if (set.transfer == net::XferAvail::Offer) {
                const bool failed = xt.state == net::XferState::Failed;
                if (failed) msg = trf("The file transfer failed: %s", uiUtf8(trNet(xt.error)).c_str());
                else msg = trf(campaign ? "The host can send you this mission's community files (%.1f MB)." : "The host can send you this map's community files (%.1f MB).",
                               set.transferBytes / 1048576.0);
                mc = failed ? theme::kBad : theme::kText;
                if (ui_.button(st_.r(294, 204, 120, 17), tr(failed ? "Try again" : "Get files from host"), ButtonStyle::Primary, net_->canRequestFiles()))
                    net_->requestFiles(SDL_GetTicks());
                ui_.wrapped(msg, st_.r(26, 190, 262, 32), mc, ts_);
                msg.clear();
            } else {
                msg = f == net::FilesState::Missing
                          ? std::string(tr(campaign ? "You do not have the files of this mission. Install the same community content as the host."
                                                    : "You do not have the files of this map. Install the same community content as the host."))
                          : std::string(tr(campaign ? "Your files for this mission differ from the host's. You both need the same version."
                                                    : "Your files for this map differ from the host's. You both need the same version."));
            }
            if (!msg.empty()) ui_.wrapped(msg, st_.r(26, 196, 388, 26), mc, ts_);
        }
    }
    if (!host && me >= 0 && me < static_cast<int>(L.players.size()) && set.loading() && !L.players[static_cast<std::size_t>(me)].haveSave) {
        // This machine has no copy of the saved game the host loaded: get it from the host (crc4430, GitHub #67).
        const NetConnect::Transfer xt = net_->transfer();
        const SDL_FRect area = st_.r(26, 190, 388, 32);
        if (!net_->saveModBlock().empty()) {
            ui_.wrapped(net_->saveModBlock(), area, theme::kBad, ts_);
        } else if (xt.state == net::XferState::Running) {
            const SDL_FRect bar = st_.r(26, 192, 388, 10);
            ui_.fill(bar, Colour{0, 0, 0, 170});
            ui_.fill(SDL_FRect{bar.x, bar.y, bar.w * std::clamp(xt.progress, 0.0f, 1.0f), bar.h}, theme::kAccent);
            ui_.outline(bar, Colour{0, 0, 0, 230}, 1);
            const int pct = static_cast<int>(std::clamp(xt.progress, 0.0f, 1.0f) * 100.0f);
            const std::string t = xt.total ? trf("Getting the saved game from the host: %d%% (%.1f of %.1f MB)", pct, xt.done / 1048576.0, xt.total / 1048576.0)
                                           : trf("Getting the file list from the host...");
            ui_.text(ui_.ellipsize(t, area.w, rs), area.x, st_.r(0, 206, 0, 0).y, theme::kText, rs);
        } else if (xt.state == net::XferState::Done) {
            ui_.wrapped(tr("Saved game received. Checking it..."), area, theme::kDim, ts_);
        } else if (set.transfer == net::XferAvail::Offer) {
            const bool failed = xt.state == net::XferState::Failed;
            const std::string msg = failed ? trf("The file transfer failed: %s", uiUtf8(trNet(xt.error)).c_str())
                                           : trf("The host can send you this saved game (%.1f MB).", set.transferBytes / 1048576.0);
            if (ui_.button(st_.r(294, 204, 120, 17), tr(failed ? "Try again" : "Get save from host"), ButtonStyle::Primary, net_->canRequestFiles()))
                net_->requestFiles(SDL_GetTicks());
            ui_.wrapped(msg, st_.r(26, 190, 262, 32), failed ? theme::kBad : theme::kText, ts_);
        } else {
            ui_.wrapped(tr("You do not have this saved game. Copy the host's file into your saves/mp folder."), st_.r(26, 196, 388, 26), theme::kBad, ts_);
        }
    }
    if (host) {  // "Back to lobby": the last match's players not back yet (their rows come back with them)
        std::string names;
        for (const std::string& n : lh->returning()) names += (names.empty() ? "" : ", ") + uiUtf8(n);
        if (!names.empty()) {
            const SDL_FRect t = st_.r(152, 206, 0, 0);
            ui_.text(ui_.ellipsize(trf("Coming back: %s", names.c_str()), st_.r(0, 0, 262, 0).w, rs), t.x, t.y, theme::kDim, rs);
        }
    }
    if (host && !campaign && !set.loading() && L.players.size()<net::kLobbyMaxRows) {
        int computers = 0, humans = 0;
        for (const auto& p : L.players) (p.human ? humans : computers)++;
        const int sides = (coop ? 1 : humans) + computers;
        if (ui_.button(st_.r(26, 204, 120, 16), std::string("+ ") + tr("Computer player"), ButtonStyle::Normal,
                       sides < set.maxPlayers))
            lh->addComputer();
    }
    // Chat.
    const SDL_FRect cp = st_.r(20, 230, 400, 128);
    ui_.panel(cp);
    {
        const float lh2 = ui_.textHeight(rs) + 2 * rs;
        const SDL_FRect area = st_.r(26, 234, 388, 98);
        const int fit = std::max(1, static_cast<int>(area.h / lh2));
        const int n = static_cast<int>(L.chat.size());
        float y = area.y + area.h - std::min(fit, n) * lh2;
        for (int i = std::max(0, n - fit); i < n; ++i) {
            const auto& c = L.chat[static_cast<std::size_t>(i)];
            const float nw = ui_.text(c.name + ":", area.x, y, theme::kAccent, rs);
            (void)nw;
            const float x2 = area.x + ui_.textWidth(c.name + ": ", rs);
            ui_.text(ui_.ellipsize(c.text, area.x + area.w - x2, rs), x2, y, theme::kText, rs);
            y += lh2;
        }
        if (n == 0) ui_.text(tr("Chat: click the line below, type, Enter sends."), area.x, area.y, theme::kDim, rs);
        if (textField(st_.r(26, 336, 388, 18), tr("Say"), mpChat_, 10, 120, true, TextFieldLimit::LocalizedBytes, 160) && !mpChat_.empty()) {
            const auto text = multiplayerWireText(localFieldText(10, mpChat_), 160);
            if (host) lh->say(text);
            else lc->say(text);
            mpChat_.clear();
        }
    }
    // Map preview + the rules (the host edits, the others read).
    const SDL_FRect rp = st_.r(428, 56, 196, 302);
    ui_.panel(rp);
    const float rulesY = selectable ? 220.f : 156.f;
    {
        const SDL_FRect pv = st_.r(434, 60, 184, rulesY - 64);
        ui_.fill(pv, Colour{0, 0, 0, 170});
        if (campaign) {
            mpHiddenMapBox(pv);
        } else if (selectable) {
            if (!canPick(lobbyPickSeat_)) lobbyPickSeat_ = canPick(me) ? me : -1;
            const int row = lobbyPickSeat_;
            const auto title = row < 0 ? std::string(tr("Position"))
                                       : (row == me ? std::string(tr("You")) : uiUtf8(L.players[std::size_t(row)].name)) + "    /    " +
                                             tr("Position") + "   " +
                                             (picks.at[row] < 0 ? std::string(tr("Random")) : std::to_string(picks.at[row] + 1));
            const auto label = st_.r(434, 60, 184, 15);
            const bool expand = mapAvailable && ui_.button(label, "", ButtonStyle::Subtle);
            setup_ui::centred(ui_, label, mapAvailable ? title + "    +" : title, rs, theme::kTitle);
            const auto map = st_.r(436, 75, 180, rulesY - 80);
            if (mapAvailable) {
                const bool phone = phoneUi();
                const auto terrain = setup_ui::overviewArea(ui_, map, mpPreviewInfo_.width, mpPreviewInfo_.height, rs);
                if (setup_ui::flagMap(ui_, preview_, terrain, 22 * st_.s, picks, colours, phone ? -1 : row)) sendPick();
                if (expand || (phone && ui_.hotspot(map))) {
                    stopTextInput();
                    lobbyMapLarge_ = true;
                    lobbyMapScroll_ = 0;
                    ui_.resetFocus();
                }
            } else {
                setup_ui::centred(ui_, map, tr("Waiting for files"), rs, theme::kDim);
            }
        } else {
            mpPreview(set.map, false, net_->lobbyContentOverlay());
            preview_.draw({pv.x + 2, pv.y + 2, pv.w - 4, pv.h - 4});
        }
        ui_.outline(pv, Colour{0, 0, 0, 220});
    }
    {
        const SDL_FRect view = st_.r(432, rulesY, 186, 354 - rulesY);
        const int rowsN = (campaign ? 13 : 17) + 12 + (campaign ? 3 : 6);  // (+2 veterancy / factory queues, +2 Slon's "Concrete" / "Firing on the move", 0.0.7: +2 / +4, wall placement +1)
        const float contentH = std::max(rowsN * 18.0f, lobbyRulesH_);
        float y = (ui_.beginScroll(view, lobbyRulesScroll_, contentH * st_.s, 4 * st_.s) - st_.y) / st_.s;
        const float y0 = y;
        net::LobbySettings edit = set;
        std::string tipTitle, tipBody;
        SDL_FRect tipAnchor{};
        bool changed = false, resetReady = true;
        const bool editable = host && !set.loading();  // (a saved game keeps its own rules)
        bool gameChanged = false;                      // the host picked another game: this frame's copy is stale
        auto row = [&](const char* label, int& idx, const std::vector<std::string>& opts) {
            const SDL_FRect r = st_.r(434, y, 176, 17);
            y += 18;
            if (editable && opts.size() > 1) {
                if (ui_.choice(r, tr(label), idx, opts)) changed = true;
                return;
            }
            ui_.text(ui_.ellipsize(tr(label), r.w * 0.58f, rs), r.x + 4 * s, r.y + (r.h - ui_.textHeight(rs)) / 2, theme::kDim, rs);
            const std::string v = idx >= 0 && idx < static_cast<int>(opts.size()) ? opts[static_cast<std::size_t>(idx)] : "?";
            ui_.text(ui_.ellipsize(v, r.w * 0.42f, rs), r.x + r.w - 4 * s, r.y + (r.h - ui_.textHeight(rs)) / 2, theme::kText, rs, Align::Right);
        };
        auto flag = [&](const char* label, std::uint32_t bit, const char* off, const char* on) {
            int v = (edit.rules & bit) ? 1 : 0;
            row(label, v, {tr(off), tr(on)});
            edit.rules = v ? (edit.rules | bit) : (edit.rules & ~bit);
        };
        // The game: new, or a saved multiplayer game to resume (the host picks; everybody needs the same save).
        if (host) {
            if (mpSaves_.empty() || SDL_GetTicks() - mpSavesAt_ > 3000) {
                mpSaves_ = listMpSaves();
                mpSavesAt_ = SDL_GetTicks();
            }
            std::vector<std::string> games = {tr("New game")};
            int gsel = 0;
            for (std::size_t i = 0; i < mpSaves_.size(); ++i) {
                const MpSaveEntry& e = mpSaves_[i];
                games.push_back(e.valid ? trf("%s (tick %u)", uiUtf8(e.meta.name.empty() ? e.file : e.meta.name).c_str(), e.start.startTick) : e.file);
                if (set.loading() && e.valid && e.contentHash == set.saveHash) gsel = static_cast<int>(i) + 1;
            }
            const SDL_FRect r = st_.r(434, y, 176, 17);
            y += 18;
            int pick = gsel;
            if (ui_.choice(r, tr("Game"), pick, games) && pick != gsel) {
                std::string err;
                if (pick == 0) net_->hostLoad("", err);
                else if (!net_->hostLoad(mpSaves_[static_cast<std::size_t>(pick - 1)].path, err))
                    showNotice(trf("Cannot load that saved game: %s", uiUtf8(err).c_str()));
                gameChanged = true;
            }
        }
        if (set.loading()) {
            const std::string t = trf("Saved game: %s, tick %u", uiUtf8(set.saveTitle).c_str(), set.saveTick);
            const SDL_FRect wr = st_.r(436, y, 172, 200);
            const float hgt = ui_.wrapped(t, wr, theme::kAccent, ts_, 0, false);
            ui_.wrapped(t, SDL_FRect{wr.x, wr.y, wr.w, hgt + 2}, theme::kAccent, ts_);
            y += hgt / st_.s + 4;
        }
        if (campaign) {
            const auto& missions = mpMissions();
            int sel = -1;
            for (std::size_t i = 0; i < missions.size(); ++i)
                if (SDL_strcasecmp(missions[i].map.c_str(), set.mission.c_str()) == 0) sel = static_cast<int>(i);
            if (!set.mission.empty() || (editable && !missions.empty())) {
                const auto* downloaded = downloadedMission;
                const std::string& title = where;
                const float rowY = y;
                {  // the host opens the chooser (a long grouped list), the others see the name ("Atreides 1a"; the full name is in the tooltip)
                    const std::string cur = formats::lang::activeCodepage() == formats::lang::kUtf8 ? title : shortMissionTitle(title);
                    const SDL_FRect r = st_.r(434, y, 176, 17);
                    y += 18;
                    if (editable && !missions.empty()) {
                        if (ui_.button(r, ui_.ellipsize(std::string(tr("Mission")) + ": " + cur, r.w - 8 * s, rs))) {
                            lobbyPicker_ = 2;
                            lobbyPickerSel_ = std::max(sel, 0);
                            lobbyPickerScroll_ = 0;
                        }
                    } else {
                        ui_.text(ui_.ellipsize(tr("Mission"), r.w * 0.3f, rs), r.x + 4 * s, r.y + (r.h - ui_.textHeight(rs)) / 2, theme::kDim, rs);
                        ui_.text(ui_.ellipsize(cur, r.w * 0.68f, rs), r.x + r.w - 4 * s, r.y + (r.h - ui_.textHeight(rs)) / 2, theme::kText, rs, Align::Right);
                    }
                }
                {  // local only: opens the briefing (and its cutscene) for this player alone
                    const SDL_FRect br = st_.r(434, y, 176, 17);
                    y += 18;
                    if (ui_.button(br, tr("Briefing"))) {
                        lobbyBriefing_ = true;
                        lobbyBriefScroll_ = 0;
                    }
                }
                {  // hover tooltip: the full name and the start of the briefing
                    const SDL_FRect rr = st_.r(434, rowY, 176, 17);
                    if (ui_.mouseX() >= rr.x && ui_.mouseX() < rr.x + rr.w && ui_.mouseY() >= rr.y && ui_.mouseY() < rr.y + rr.h &&
                        ui_.mouseY() >= view.y && ui_.mouseY() < view.y + view.h) {
                        tipTitle = title;
                        tipBody.clear();
                        bool foundMission = downloaded != nullptr || !haveFiles;
                        auto scan = [&](const MissionInfo& mi) {
                            if (foundMission || SDL_strcasecmp(mi.map.c_str(), set.mission.c_str()) != 0) return;
                            foundMission = true;
                            const bool localized = mi.standardName && formats::lang::activeCodepage() == formats::lang::kUtf8;
                            if (!localized && !mi.name.empty()) tipTitle = uiUtf8(mi.name);
                            if (host || !mi.briefingNeedsUnverifiedUib) tipBody = mi.briefing;
                        };
                        for (const auto& h : catalog_.campaign) for (const MissionInfo& mi : h) scan(mi);
                        for (const MissionInfo& mi : catalog_.custom) scan(mi);
                        if (downloaded)
                            tipBody = downloaded->briefing;
                        tipAnchor = rr;
                    }
                }
            }
            int diff = std::clamp(edit.difficulty, 0, 2);
            row("Difficulty", diff, {tr("Easy"), tr("Normal"), tr("Hard")});
            edit.difficulty = diff;
            flag("AI", game::mp_rules::kModernAi, "Original", "Modern");  // (the enemy's behaviour, next to its difficulty)
            {
                int brief = edit.briefing ? 1 : 0;
                row("Briefing before the mission", brief, {tr("Off"), tr("On")});
                edit.briefing = brief == 1;
                int cut = static_cast<int>(edit.cutscenes);
                row("Cutscenes", cut, {tr("Off"), tr("Each player"), tr("Together")});
                edit.cutscenes = static_cast<game::CoopCutscenes>(std::clamp(cut, 0, 2));
                if (edit.ownBase()) {  // host rule: the partner plays the mission's house or any of the three
                    int ph = edit.partnerHouseFree ? 1 : 0;
                    row("Partner house", ph, {tr("Mission"), tr("Free choice")});
                    edit.partnerHouseFree = ph == 1;
                }
            }
            // The co-op mode: three choices; a mode the mission does not offer is greyed with the reason.
            {
                const SDL_FRect h = st_.r(434, y, 176, 17);
                ui_.text(tr("Co-op mode"), h.x + 4 * s, h.y + (h.h - ui_.textHeight(rs)) / 2, theme::kDim, rs);
                y += 18;
                for (int k = 0; k < game::kCoopModes; ++k) {
                    const auto m = static_cast<game::CoopMode>(k);
                    const bool offered = edit.coopOffers(m), chosen = edit.coopMode == m;
                    const SDL_FRect r = st_.r(440, y, 170, 17);
                    y += 18;
                    if (editable) {
                        if (ui_.button(r, coopModeLabel(edit, m), chosen ? ButtonStyle::Primary : ButtonStyle::Normal, offered) && offered && !chosen) {
                            edit.coopMode = m;
                            changed = true;
                        }
                    } else {
                        ui_.text(ui_.ellipsize((chosen ? "> " : "  ") + coopModeLabel(edit, m), r.w, rs), r.x + 4 * s,
                                 r.y + (r.h - ui_.textHeight(rs)) / 2, offered ? (chosen ? theme::kAccent : theme::kText) : theme::kDim, rs);
                    }
                    if (!offered) {
                        const std::string why = coopReasonTr(edit, m);
                        const SDL_FRect wr = st_.r(444, y, 166, 200);
                        const float hgt = ui_.wrapped(why, wr, theme::kDim, ts_, 0, false);
                        ui_.wrapped(why, SDL_FRect{wr.x, wr.y, wr.w, hgt + 2}, Colour{150, 130, 110, 255}, ts_);
                        y += hgt / st_.s + 3;
                    }
                }
            }
        } else {
            const auto& maps = mpMaps();
            int sel = -1;
            for (std::size_t i = 0; i < maps.size(); ++i)
                if (SDL_strcasecmp(maps[i].file.c_str(), set.map.c_str()) == 0) sel = static_cast<int>(i);
            {
                const std::string& cur = where;
                const bool comm = useLocalMap && sel >= 0 && maps[static_cast<std::size_t>(sel)].community;
                const SDL_FRect r = st_.r(434, y, 176, 17);
                y += 18;
                if (editable) {
                    if (ui_.button(r, ui_.ellipsize(std::string(tr("Map")) + ": " + cur, r.w - 8 * s, rs))) {
                        lobbyPicker_ = 1;
                        lobbyPickerSel_ = std::max(0, sel);
                        lobbyPickerScroll_ = set.mapSide > game::kOriginalMapMax ? Ui::kShowSelected : 0;
                    }
                } else {
                    ui_.text(ui_.ellipsize(tr("Map"), r.w * 0.2f, rs), r.x + 4 * s, r.y + (r.h - ui_.textHeight(rs)) / 2, theme::kDim, rs);
                    ui_.text(ui_.ellipsize(cur, r.w * 0.76f, rs), r.x + r.w - 4 * s, r.y + (r.h - ui_.textHeight(rs)) / 2, theme::kText, rs, Align::Right);
                }
                if (comm) {
                    ui_.text(tr("Community map"), r.x + 4 * s, y + 0, theme::kDim, ts_);
                    y += 12;
                }
            }
            std::vector<std::string> credits;
            for (int c : kMpCredits) credits.push_back(std::to_string(c));
            int ci = 0;  // the nearest entry (a 7500 saved by 0.0.4 -> 7000)
            for (int i = 1; i < static_cast<int>(kMpCredits.size()); ++i)
                if (std::abs(kMpCredits[static_cast<std::size_t>(i)] - static_cast<int>(edit.credits)) <
                    std::abs(kMpCredits[static_cast<std::size_t>(ci)] - static_cast<int>(edit.credits)))
                    ci = i;
            row("Starting credits", ci, credits);
            edit.credits = static_cast<std::uint32_t>(kMpCredits[static_cast<std::size_t>(ci)]);
            int tech = std::clamp(edit.techLevel, 1, 7) - 1;
            row("Tech level", tech, {"1", "2", "3", "4", "5", "6", "7"});
            edit.techLevel = tech + 1;
            row("Start kit", edit.readyBases, setup_ui::startKitNames());
            setup_ui::StartingUnits units(edit.unitCount);
            row("Starting units", units.index, units.labels);
            edit.unitCount = units.count();
            int worms = std::clamp(edit.worms, 0, 3);
            row("Worms", worms, {tr("Off"), tr("Low"), tr("Medium"), tr("High")});
            edit.worms = worms;
            int crates = edit.crates ? 1 : 0;
            row("Crates", crates, {tr("Off"), tr("On")});
            edit.crates = crates == 1;
            int diff = std::clamp(edit.difficulty, 0, 2);
            row("AI difficulty", diff, {tr("Easy"), tr("Normal"), tr("Hard")});
            edit.difficulty = diff;
            if (edit.experimentalMap()) {
                int fixed = 0;
                row("AI", fixed, {tr("Modern")});
            } else {
                flag("AI", game::mp_rules::kModernAi, "Original", "Modern");
            }
        }
        const int previousSpeed = Settings::speedStep(edit.gameSpeed);
        int speed = previousSpeed;
        row("Game speed", speed, Settings::speedLabels());
        if (speed != previousSpeed) edit.gameSpeed = Settings::speedValues[speed];
        flag("Unit movement", game::mp_rules::kModernMovement, "Original", "Modern");
        flag("Fog of war", game::mp_rules::kFogOfWar, "Off", "On");  // (Mihail, Discord; snowgoos and strategyfun)
        // Joiners and players resuming a save see the shared rule with any local graphics.
        if (!editable || settings_.graphics != Settings::Graphics::Original) {
            flag("Infantry turns", game::mp_rules::kInfantryTurns, "Original", "On the move");
            flag("Veterancy", game::mp_rules::kVeterancy, "Off", "On");
        }
        flag("Factory queues", game::mp_rules::kFactoryQueues, "Shared", "Independent");
        flag("Delivery retries", game::mp_rules::kStarportRetry, "Off", "On");
        flag("Build on top row", game::mp_rules::kBuildTopRow, "Off", "On");
        flag("Wall repair", game::mp_rules::kWallRepair, "Off", "On");
        {
            int sl = starportLimitIndex(game::mp_rules::starportLimitOf(edit.rules));  // (Duke Falcon, forum.dune2k.com)
            row("Starport order limit", sl, starportLimitNames());
            edit.rules = game::mp_rules::withStarportLimit(edit.rules, kStarportLimitChoices[sl]);
        }
        flag("Last enemy units", game::mp_rules::kIgnoreLastHarvesters, "Original", "Ignore harvesters");  // (owner)
        flag("Worms eat thumpers", game::mp_rules::kWormsEatThumpers, "Original", "On");  // (X3M, Discord)
        flag("Free harvester", game::mp_rules::kFreeHarvester, "Original", "On");  // (Module and TAK02, Discord)
        flag("Concrete", game::mp_rules::kNoBuildingDecay, "Original", "Not needed");  // (Slon, Discord)
        flag("Firing on the move", game::mp_rules::kFireOnTheMove, "Original", "On");  // (Slon, Discord)
        {   // (disorderforever-cmd, GitHub #90; the second rules word)
            int pi = (edit.rules2 & game::mp_rules2::kPushInfantry) ? 1 : 0;
            row("Building placement", pi, {tr("Original"), tr("Push infantry")});
            edit.rules2 = pi ? (edit.rules2 | game::mp_rules2::kPushInfantry) : (edit.rules2 & ~game::mp_rules2::kPushInfantry);
        }
        {   // (the owner; docs/on-site-construction.md)
            int wl = (edit.rules2 & game::mp_rules2::kOnSite) ? 1 : 0;
            row("Construction", wl, {tr("Original"), tr("On site")});
            edit.rules2 = wl ? (edit.rules2 | game::mp_rules2::kOnSite) : (edit.rules2 & ~game::mp_rules2::kOnSite);
        }
        {
            int bs = buildSpeedIndex(game::mp_rules::buildSpeedOf(edit.rules));  // (DaveKing12345, GitHub #86)
            row("Build speed", bs, buildSpeedNames());
            edit.rules = game::mp_rules::withBuildSpeed(edit.rules, kBuildSpeedChoices[bs]);
        }
        if (!campaign) flag("Multiplayer-only units", game::mp_rules::kNoMpOnlyUnits, "On", "Off");  // (DaveKing12345, GitHub #88)
        flag("Idle harvesters", game::mp_rules::kIdleHarvesters, "Original", "Back to work");  // (MrChaser and strategyfun)
        if (!campaign) flag("Start positions", game::mp_rules::kSharedStarts, "Original", "Shared");  // (Pirate667, Discord)
        if (edit.mode != net::LobbyMode::Versus) {  // co-op only (the owner, after strategyfun and MrChaser's co-op stream)
            int es = game::mp_rules::enemyStrengthOf(edit.rules);
            row("Enemy strength", es, {tr("Normal"), tr("Co-op (scaled)"), tr("Hard co-op")});
            edit.rules = game::mp_rules::withEnemyStrength(edit.rules, es);
        }
        if (edit.mode != net::LobbyMode::CoopSkirmish) {  // (co-op skirmish: one shared side, nothing to give)
            int tf = game::mp_rules::transfersOf(edit.rules);  // (strategyfun and MrChaser, YouTube co-op stream; the owner)
            row("Transfers to allies", tf, {tr("Off"), tr("Units"), tr("Units + credits")});
            edit.rules = game::mp_rules::withTransfers(edit.rules, tf);
        }
        if (!campaign) {
            constexpr auto mask = game::mp_rules2::kImperialGuard;
            int guard = (edit.rules2 & mask) ? 1 : 0;
            row("Imperial Guard tank", guard, {tr("Off"), tr("On")});
            edit.rules2 = guard ? (edit.rules2 | mask) : (edit.rules2 & ~mask);
        }
        {
            constexpr auto mask = game::mp_rules2::kSmarterHarvesters;
            int smart = (edit.rules2 & mask) ? 1 : 0;
            row("Smarter harvesters", smart, {tr("Off"), tr("On")});
            edit.rules2 = smart ? (edit.rules2 | mask) : (edit.rules2 & ~mask);
        }
        flag("Rally points", game::mp_rules::kRallyPoints, "Off", "On");
        {
            constexpr auto mask = game::mp_rules2::kRepairAirlift;
            int lift = (edit.rules2 & mask) ? 1 : 0;
            row("Repair Pad airlift", lift, {tr("Off"), tr("On")});
            edit.rules2 = lift ? (edit.rules2 | mask) : (edit.rules2 & ~mask);
        }
        flag("Extended queue", game::mp_rules::kExtendedQueue, "Off", "On");
        flag("Attack-move", game::mp_rules::kAttackMove, "Off", "On");
        flag("Unit limit", game::mp_rules::kUnlimitedUnits, "Original", "Unlimited");
        // Pausing: without the tactical pause the shared pause (anyone, the game stops, no orders); with it the host
        // sets who may pause, how long a pause may last and whether orders may be given while paused.
        flag("Tactical pause", game::mp_rules::kTacticalPause, "Off", "On");
        int pauses = indexOf(kMpPauses, edit.pauses, 2);
        row("Pauses per player", pauses, {"0", "1", "3", "5", tr("Unlimited")});
        edit.pauses = kMpPauses[static_cast<std::size_t>(pauses)];
        if (edit.rules & game::mp_rules::kTacticalPause) {
            int who = edit.pauseWho == game::PauseWho::Consent ? 1 : 0;
            row("Who may pause", who, {tr("Anyone"), tr("With consent")});
            edit.pauseWho = who ? game::PauseWho::Consent : game::PauseWho::Anyone;
            int longest = indexOf(kMpPauseMax, edit.pauseMaxSec, 0);
            row("Longest pause", longest, {tr("No limit"), trf("%d s", 30), trf("%d s", 60)});
            edit.pauseMaxSec = kMpPauseMax[static_cast<std::size_t>(longest)];
            int orders = edit.pauseOrders ? 1 : 0;
            row("Orders while paused", orders, {tr("Not allowed"), tr("Allowed")});
            edit.pauseOrders = orders == 1;
        }
        {  // render only: every player sees the same time of day (the Cycle from a chosen start), else their own setting
            int sync = edit.dayNight != game::kDayNightOff ? 1 : 0;
            row("Sync day/night", sync, {tr("Off"), tr("On")});
            if (sync == 0) {
                edit.dayNight = game::kDayNightOff;
            } else {
                int start = std::clamp(int(edit.dayNight), int(game::kDayNightDay), int(game::kDayNightDawn)) - 1;
                row("Start time", start, {tr("Day"), tr("Dusk"), tr("Night"), tr("Dawn")});
                edit.dayNight = static_cast<std::uint8_t>(start + 1);
            }
        }
        int leaver = edit.leaverAi ? 0 : 1;
        row("A leaver's side", leaver, {tr("Computer"), tr("Stays idle")});
        edit.leaverAi = leaver == 0;
        {  // the in-lobby file transfer: joiners missing the community files get them without a click
            int autoSend = edit.autoSendFiles ? 1 : 0;
            const bool before = changed;
            row("Send missing files automatically", autoSend, {tr("Off"), tr("On")});
            if (changed && !before) resetReady = false;  // (not a game rule)
            edit.autoSendFiles = autoSend == 1;
        }
        lobbyRulesH_ = y - y0 + 4;
        ui_.endScroll();
        if (!tipTitle.empty()) {  // drawn over everything, left of the rules panel
            const float tw = 230 * s;
            const float ln = ui_.textHeight(ts_) + 3 * ts_;
            std::string body = uiUtf8(tipBody);
            if (body.size() > 420) {  // keep complete UTF-8 characters in the preview
                body = opend2k::clipUtf8(std::move(body), 420);
                if (!render::TtfFont::hasCjk(body)) {
                    if (const auto sp = body.rfind(' '); sp != std::string::npos && body.size() - sp <= 32) body.resize(sp);
                }
                body += "...";
            }
            const float inner = tw - 16 * s;
            const float th = ui_.wrapped(tipTitle, {0, 0, inner, 1000}, theme::kAccent, ts_, 0, false);
            const float bh = body.empty() ? 0 : ui_.wrapped(body, {0, 0, inner, 1000}, theme::kText, ts_, 0, false);
            const float maxBody = ln * 6;  // a few lines
            const float shownBody = std::min(bh, maxBody);
            const float h = th + (body.empty() ? 0 : 6 * s) + shownBody + 14 * s;
            SDL_FRect box{rp.x - tw - 6 * s, std::max(tipAnchor.y, rp.y), tw, h};
            if (box.y + box.h > st_.r(0, 360, 0, 0).y) box.y = st_.r(0, 360, 0, 0).y - box.h;
            ui_.panel(box);
            ui_.outline(box, theme::kAccent, 1);
            ui_.wrapped(tipTitle, {box.x + 8 * s, box.y + 7 * s, inner, th}, theme::kAccent, ts_);
            if (!body.empty()) ui_.wrapped(body, {box.x + 8 * s, box.y + 7 * s + th + 6 * s, inner, shownBody}, theme::kText, ts_);
        }
        if (editable && changed && !gameChanged) {
            lh->edit().set = edit;
            // Fewer start positions: computer rows over the limit go, start positions past it reset.
            auto& rows = lh->edit().players;
            if (!campaign) {
                int humans = 0;
                for (const auto& p : rows) humans += p.human;
                while (static_cast<int>(rows.size()) > (coop ? edit.maxPlayers - 1 + humans : edit.maxPlayers) && !rows.back().human) {
                    rows.pop_back();
                }
            }
            lh->changed(resetReady);
            if (campaign) settings_.skirmishDifficulty = edit.difficulty;
            else {
                settings_.skirmishCredits = static_cast<int>(edit.credits);
                settings_.skirmishTech = edit.techLevel;
                settings_.skirmishUnits = edit.unitCount;
                settings_.skirmishKit = edit.readyBases;
                settings_.skirmishWorms = edit.worms;
                settings_.skirmishCrates = edit.crates;
                settings_.skirmishDifficulty = edit.difficulty;
            }
        }
    }
    // Leave / Ready / Start.
    std::string blocker = net::lobbyBlocker(L);
    {
        net::FilesState what = net::FilesState::Same;
        const int prow = set.loading() ? -1 : net::firstFilesProblem(L, &what);
        if (prow >= 0 && !blocker.empty() && blocker.find(L.players[static_cast<std::size_t>(prow)].name) != std::string::npos) {
            const std::string displayName = uiUtf8(L.players[static_cast<std::size_t>(prow)].name);
            const char* name = displayName.c_str();
            blocker = what == net::FilesState::Missing
                          ? trf(campaign ? "%s does not have the files of this mission" : "%s does not have the files of this map", name)
                      : what == net::FilesState::Different
                          ? trf(campaign ? "%s has other files than the host for this mission" : "%s has other files than the host for this map", name)
                          : trf("Checking %s's files...", name);
        }
    }
    {
        constexpr std::string_view waiting = "waiting for ", ready = " to be ready", noSave = " does not have this saved game";
        if (blocker.starts_with(waiting) && blocker.ends_with(ready)) {
            const auto name = uiUtf8(blocker.substr(waiting.size(), blocker.size() - waiting.size() - ready.size()));
            blocker = trf("Waiting for %s to be ready", name.c_str());
        } else if (blocker.ends_with(noSave)) {
            const auto name = uiUtf8(blocker.substr(0, blocker.size() - noSave.size()));
            blocker = trf("%s does not have this saved game", name.c_str());
        } else if (blocker == "invalid start position") {
            blocker = tr("Invalid start position");
        } else if (!blocker.empty()) {
            blocker = tr(blocker.c_str());
        }
    }
    const auto cap = supportedMapSide(settings_.threeD());
    const bool compatible = !selectable || set.mapSide <= cap;
    const auto limitHint = settings_.threeD() && cap == game::k3dMapMax
                               ? trf("Use 2D for maps above %d x %d.", cap, cap) : mapLimitHint(settings_.threeD());
    if (host && !set.loading() && !net_->lobbyContentOverlay().empty() && !set.contentHash) {
        blocker = tr("Map changed. Reopen the editor to refresh the list.");
    } else if (!compatible) {
        blocker = limitHint;
    } else if (const auto* p = net::mapLimitProblem(L)) {
        const auto name = ui_.ellipsize(uiUtf8(p->name), st_.r(0, 0, 68, 0).w, rs);
        blocker = trf("%s supports up to %d x %d", name.c_str(), p->mapLimit(), p->mapLimit());
    }
    if (ui_.button(st_.r(20, 367, 100, 22), tr("Leave")) || (ui_.takeBack() && editField_ < 0)) {
        stopTextInput();
        net_->leave();
        net_.reset();
        for (auto& p : previewNet_) p.reset();
        open(MenuPage::Multiplayer);
        return res;
    }
    if (host) {
        const bool canReset = !set.loading() && !L.briefPhase && !L.moviePhase;
        if (!blocker.empty())
            ui_.text(ui_.ellipsize(blocker, st_.r(0, 0, canReset ? 252 : 380, 0).w, rs), st_.r(130, 372, 0, 0).x, st_.r(0, 372, 0, 0).y, theme::kDim, rs);
        // "Reset to defaults": every value and rule of the current graphics preset (the map / mission and the players stay).
        if (canReset && ui_.button(st_.r(390, 367, 124, 22), tr("Reset to defaults"))) {
            net::LobbySettings edit = lh->state().set;
            mpLobbyDefaults(edit);
            lh->edit().set = edit;
            for (net::LobbyPlayer& p : lh->edit().players)
                if (!p.human) {
                    p.house = p.color = p.difficulty = p.spawn = p.aiCredits = -1;
                    p.team = 0;
                }
            lh->edit().players[0].team = 0;
            lh->changed(true);
        }
        if (ui_.button(st_.r(520, 367, 104, 22), tr("Start game"), ButtonStyle::Primary, blocker.empty())) {
            stopTextInput();
            if (campaign && set.briefing && !set.loading()) {
                lh->beginBriefing();  // everybody reads the briefing first; the game starts when all are done (pollNet)
                lobbyBriefScroll_ = 0;
            } else if (campaign && !set.loading() && lh->beginMovies()) {
                // Cutscenes: Together without a briefing: the intro movie plays for everybody (lobbyMoviePage), then the start
            } else if (!net_->hostStart(dataDir_)) {
                showNotice(blocker.empty() ? std::string(tr("The game could not start")) : blocker);
            }
        }
    } else {
        const bool ready = me >= 0 && lc->mine().ready;
        const auto status = !compatible ? limitHint : ready ? tr("Waiting for the host to start the game...") : tr("Press Ready when you are set.");
        if (compatible)
            ui_.text(ui_.ellipsize(status, st_.r(0, 0, 380, 0).w, rs), st_.r(130, 372, 0, 0).x, st_.r(0, 372, 0, 0).y, theme::kDim, rs);
        else
            setup_ui::centred(ui_, st_.r(126, 367, 388, 22), status, rs, theme::kBad);
        if (ui_.button(st_.r(520, 367, 104, 22), ready ? tr("Not ready") : tr("Ready"), ready ? ButtonStyle::Normal : ButtonStyle::Primary,
                       me >= 0 && (compatible || ready))) {
            lc->mine().ready = !ready;
            lc->changed();
        }
    }
    return res;
}

// --- screenshots: --menu-page multiplayer[-join|-mission] / lobby[-client] ---------------------

bool Menu::openMultiplayerPreview(const std::string& name) {
    if (name == "lobby-returning") {  // a joiner back from the match, waiting for the host's lobby (nobody answers here)
        std::string err;
        auto c = NetConnect::join("127.0.0.1:47191", "Sandrider", mpRulesInfo(dataDir_), SDL_GetTicks(), err);
        if (!c || !c->lobbyClient()) return false;
        c->lobbyClient()->returning(1);
        net_ = std::move(c);
        open(MenuPage::Lobby);
        return true;
    }
    if (name == "mp-result" || name == "mp-result-lobby" || name == "split-result") {  // the result page of a made-up 3-player game (-lobby: with "Back to lobby")
        game::MpStart m;
        m.map = "4PLAY1.MAP";
        m.players = {{"Desert Fox", true, 0, 0, 0, 0, -1, 0}, {"Sandrider", true, 1, 1, 1, 0, -1, 1}, {"Computer", false, -1, 2, 2, 0, -1, -1}};
        m.rules = game::mp_rules::kRallyPoints | game::mp_rules::kAttackMove | game::mp_rules::kTacticalPause;
        m.pauseWho = game::PauseWho::Consent;
        m.pauseMaxSec = 60;
        mpResult_.start.mp = m;
        mpResult_.start.map = m.map;
        mpResult_.won = true;
        mpResult_.ended = true;
        mpResult_.fakeReturn = name == "mp-result-lobby";
        for (int i = 0; i < 3; ++i) {
            game::ScoreSide& sc = mpResult_.score.sides[static_cast<std::size_t>(i)];
            sc.participates = true;
            sc.house = i;
            sc.colour = i;
            sc.unitsKilled = 40 - 11 * i;
            sc.unitsLost = 12 + 7 * i;
            sc.buildingsKilled = 9 - 3 * i;
            sc.buildingsLost = 2 + 3 * i;
            sc.spiceHarvested = 21000 - 5500 * i;
        }
        if (name == "split-result") {  // a split screen game of rivals
            game::MpStart& two = *mpResult_.start.mp;
            two.players[0].name = trf("Player %d", 1);
            two.players[1].name = trf("Player %d", 2);
            two.players[2].name = "Computer 1";
            mpResult_.split = SplitOutcome::Player1Wins;
        }
        page_ = MenuPage::MpResult;
        return true;
    }
    if (name == "multiplayer" || name == "multiplayer-join" || name == "multiplayer-mission" || name == "multiplayer-replays" ||
        name == "multiplayer-internet") {
        mpTab_ = name == "multiplayer-join" ? 1 : name == "multiplayer-replays" ? 2 : name == "multiplayer-internet" ? 3 : 0;
        if (mpTab_ == 3) prefetchOnlineList();  // (one frame: wait for the list / the timeout first)
        if (name == "multiplayer-mission") settings_.mpMode = 2;
        open(MenuPage::Multiplayer);
        return true;
    }
    if (name == "lobby-briefing") {  // the co-op lobby's local Briefing overlay
        if (!openMultiplayerPreview("lobby-mission")) return false;
        lobbyBriefing_ = true;
        return true;
    }
    if (name == "lobby-briefing-phase") {  // the synchronized briefing: the host pressed Start, the guest is still reading
        if (!openMultiplayerPreview("lobby-mission")) return false;
        if (net_ && net_->lobbyHost()) {
            net_->lobbyHost()->beginBriefing();
            net_->lobbyHost()->hostBriefed();
        }
        return true;
    }
    if (name == "lobby-colour" || name == "lobby-colour-taken") {  // the free colour picker over a versus lobby (a taken colour: the note)
        if (!openMultiplayerPreview("lobby")) return false;
        colourPicker_.open(name == "lobby-colour" ? 0xC0A030 : 0xDA5046, -1);
        if (name == "lobby-colour" && std::getenv("D2K_PICKER_PRESET")) colourPicker_.open(formats::presetRgb(2), 2);
        lobbyColourPick_ = true;
        return true;
    }
    if (name == "lobby-custom") {  // the lobby with the host's free colour picked
        if (!openMultiplayerPreview("lobby")) return false;
        if (net::LobbyHost* lh = net_ ? net_->lobbyHost() : nullptr) {
            lh->edit().players[0].customRgb = 0xC0A030;
            lh->edit().players[0].color = formats::nearestPreset(0xC0A030);
            lh->changed(false);
        }
        return true;
    }
    if (name == "lobby-online") return openOnlineLobbyPreview();  // menu_internet.cpp (needs --server)
    if (name != "lobby" && name != "lobby-client" && name != "lobby-coop" && name != "lobby-mission" && name != "lobby-own" && name != "lobby-shared" &&
        name != "lobby-construction" && name != "lobby-pause" && name != "lobby-files" && name != "lobby-files-client" && name != "lobby-picker" && name != "lobby-picker-missions" &&
        name != "lobby-community" && name != "lobby-transfer" && name != "lobby-transfer-client" && name != "lobby-transfer-offer" && name != "lobby-save-offer" &&
        name != "lobby-team")
        return false;
    // A real lobby over 127.0.0.1: a host and a client in this process, polled until the client is in.
    net::LobbySettings set;
    const bool missionPage = name == "lobby-mission" || name == "lobby-own" || name == "lobby-shared" || name == "lobby-community" ||
                             name == "lobby-picker-missions";
    set.mode = name == "lobby-coop" ? net::LobbyMode::CoopSkirmish : missionPage ? net::LobbyMode::CoopCampaign : net::LobbyMode::Versus;
    if (set.mode == net::LobbyMode::CoopCampaign) {
        // lobby-mission: A4V1 with the ally; lobby-own: O7V1 with an own base; lobby-shared: A1V1 (shared only, reasons shown).
        std::string want = name == "lobby-own" ? "O7V1.MAP" : name == "lobby-shared" ? "A1V1.MAP" : "A4V1.MAP";
        if (name == "lobby-community" || name == "lobby-picker-missions") {  // the first community mission the catalog has
            for (const auto& m : mpMissions())
                if (m.group.rfind(tr("Community"), 0) == 0) {
                    want = m.map;
                    break;
                }
        }
        const auto& missions = mpMissions();
        int idx = 0;
        for (std::size_t i = 0; i < missions.size(); ++i)
            if (missions[i].map == want) idx = static_cast<int>(i);
        mpMissionInto(set, idx);
        if (name == "lobby-mission") set.coopMode = set.allySide >= 0 ? game::CoopMode::Ally : game::CoopMode::Shared;
    } else {
        int idx = 0;
        for (std::size_t i = 0; i < mpMaps().size(); ++i)
            if (mpMaps()[i].stem == "4PLAY1") idx = static_cast<int>(i);
        mpMapInto(set, idx);
    }
    set.rules = game::mp_rules::kRallyPoints | game::mp_rules::kAttackMove | game::mp_rules::kTacticalPause;
    if (name == "lobby-construction") {  // the building rules, "Construction: On site" chosen
        set.rules2 = game::mp_rules2::kOnSite;
        lobbyRulesScroll_ = 690;
    }
    if (name == "lobby-pause") {  // the pause rule group, scrolled into view
        set.pauseWho = game::PauseWho::Consent;
        set.pauseMaxSec = 30;
        set.pauses = game::kUnlimitedPauses;
        set.dayNight = game::kDayNightDusk;  // (the "Sync day/night" rows below the pause group)
        lobbyRulesScroll_ = 1000;
    }
    net::LobbyPlayer me;
    me.name = "Desert Fox";
    me.color = 0;
    if (!missionPage) me.house = settings_.skirmishHouse;
    std::string err;
    const auto rules = mpRulesInfo(dataDir_);
    auto hostConn = NetConnect::host(set, me, 47190, rules, err);
    if (!hostConn) {
        SDL_Log("lobby preview: %s", err.c_str());
        return false;
    }
    hostConn->attachContent(dataDir_, library_.hosted());
    if (name == "lobby-team") {  // offline team skirmish: the host alone, an allied computer and two enemies (no joiner)
        net::LobbyHost& lh = *hostConn->lobbyHost();
        for (int i = 0; i < 3; ++i) lh.addComputer();
        auto& rows = lh.edit().players;
        rows[0].team = 1;
        if (rows.size() >= 4) {
            rows[1].team = 1, rows[1].house = 2, rows[1].color = 2, rows[1].difficulty = 2;
            rows[2].team = 2, rows[2].house = 1;
            rows[3].team = 2, rows[3].color = 5, rows[3].difficulty = 0;
        }
        lh.changed(false);
        for (int i = 0; i < 20; ++i) hostConn->poll(SDL_GetTicks());
        net_ = std::move(hostConn);
        open(MenuPage::Lobby);
        return true;
    }
    auto joinConn = NetConnect::join("127.0.0.1:47190", "Sandrider", rules, SDL_GetTicks(), err);
    if (!joinConn) return false;
    joinConn->attachContent(dataDir_);
    if (set.mode != net::LobbyMode::CoopCampaign) hostConn->lobbyHost()->addComputer();
    for (int i = 0; i < 400; ++i) {
        const std::uint64_t now = SDL_GetTicks();
        hostConn->poll(now);
        joinConn->poll(now);
        if (joinConn->inLobby() && i == 60) {
            joinConn->lobbyClient()->mine().house = 1;
            joinConn->lobbyClient()->mine().team = set.mode == net::LobbyMode::Versus ? 2 : 0;
            joinConn->lobbyClient()->mine().ready = true;
            joinConn->lobbyClient()->changed();
            joinConn->lobbyClient()->say("Ready when you are.");
            hostConn->lobbyHost()->say("Welcome! Allied or not?");
        }
        if (i > 140) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    const bool xferPage = name == "lobby-transfer" || name == "lobby-transfer-client";
    if (name == "lobby-save-offer") {  // a loaded save the joiner does not have: "Get save from host" (a fake save + offer)
        net::LobbySettings& hs = hostConn->lobbyHost()->edit().set;
        const game::MpStart probe = net::startFromLobby(hostConn->lobbyHost()->state(), 1);
        hs.saveHash = 0x5a5e5a5e12345678ull;
        hs.saveTitle = "2PLAY1-0badf00d-t012345.d2kmp";
        hs.saveTick = 12345;
        hs.saveSeats = net::savedSeatsOf(probe);
        hs.autoSendFiles = false;
        hostConn->lobbyHost()->changed(false);
        for (int i = 0; i < 40; ++i) {  // (the host works out its own offer first: it has no such file)
            const std::uint64_t now = SDL_GetTicks();
            hostConn->poll(now);
            joinConn->poll(now);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        hostConn->lobbyHost()->edit().set.transfer = net::XferAvail::Offer;
        hostConn->lobbyHost()->edit().set.transferBytes = 412345;
        hostConn->lobbyHost()->changed(false);
        for (int i = 0; i < 80; ++i) {
            const std::uint64_t now = SDL_GetTicks();
            hostConn->poll(now);
            joinConn->poll(now);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    if (name == "lobby-transfer-offer") {  // the joiner is offered the host's files ("Get files from host"; a fake offer)
        net::LobbySettings& hs = hostConn->lobbyHost()->edit().set;
        hs.transfer = net::XferAvail::Offer;
        hs.transferBytes = 3495252;
        hs.autoSendFiles = false;
        hostConn->lobbyHost()->changed(false);
    }
    if (name == "lobby-files" || name == "lobby-files-client" || xferPage || name == "lobby-transfer-offer") {  // the joiner's files differ from the host's
        joinConn->lobbyClient()->setContentResolver([](const net::LobbySettings&) { return std::uint64_t{0x1234}; });
        if (xferPage) {  // a file transfer from the host in progress (a fake state: no community map needed)
            NetConnect::Transfer t;
            t.state = net::XferState::Running;
            t.progress = 0.42f;
            t.done = 1468006;
            t.total = 3495252;
            joinConn->setFakeTransfer(t);
        }
        for (int i = 0; i < 120; ++i) {
            const std::uint64_t now = SDL_GetTicks();
            hostConn->poll(now);
            joinConn->poll(now);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    if (name == "lobby-picker") lobbyPicker_ = 1;
    if (name == "lobby-picker-missions") lobbyPicker_ = 2;
    if (name == "lobby-client" || name == "lobby-files-client" || name == "lobby-transfer-client" || name == "lobby-transfer-offer" ||
        name == "lobby-save-offer") {
        net_ = std::move(joinConn);
        previewNet_[0] = std::move(hostConn);
    } else {
        net_ = std::move(hostConn);
        previewNet_[0] = std::move(joinConn);
    }
    open(MenuPage::Lobby);
    return true;
}

}  // namespace d2k::platform
