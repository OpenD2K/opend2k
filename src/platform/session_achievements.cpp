// Read the local player's events only after a tick. The World never
// reads a profile. No progress from a replay, a preview or a cheat gets
// written to the player's record. An award is saved when it is earned.
#include "platform/session.hpp"

#include "platform/award_icon.hpp"
#include "platform/campaign_screens.hpp"
#include "platform/community_menu.hpp"
#include "platform/menu.hpp"
#include "platform/safe_fs.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "platform/user_data.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::platform {
using render::tr;

void Session::beginAwards() {
    awards_.started = true;
    const auto& g = *data_;
    const auto& st = g.start;
    const auto& w = *world_;
    if (!cfg_.recordAchievements || replay_ || cfg_.presetPreview || cfg_.gameEnd || st.editorTest || (st.mp && !net_) ||
        playerSide_ < 0 || playerSide_ >= game::kMaxSides || !w.isHuman(playerSide_))
        return;
    awards_.localSide = playerSide_;
    awards_.file = awards::profileFile(safefs::u8(prefPath()), settings_.playerName);
    awards::Book book;
    std::string error;
    if (!book.read(awards_.file, error)) {
        SDL_Log("Achievements: %s", error.c_str());
        return;
    }
    awards::Context c;
    c.house = w.sides()[playerSide_].house;
    c.skirmish = st.skirmish;
    c.multiplayer = bool(st.mp);
    if (st.skirmish) {
        if (st.mp) {
            for (int i = 0; i < int(st.mp->players.size()); ++i) {
                const auto& player = st.mp->players[i];
                const int side = st.mp->sideOf(i);
                if (side == playerSide_ || w.diplomacy(playerSide_, side) != 1) continue;
                ++c.opponents;
                if (player.human && !player.absent) c.humanEnemy = true;
            }
        } else {
            for (int side = 1; side < game::kMaxSides && side <= st.sk.aiPlayers; ++side) {
                if (w.diplomacy(playerSide_, side) != 1)
                    ++c.allies;
                else {
                    ++c.opponents;
                    if (w.sideDifficulty(side) == 2) ++c.hardEnemies;
                }
            }
        }
    } else {
        c.hard = w.difficulty == 2;
        c.alternate = !st.mp && g.playAs();
        if (st.mp && st.mp->campaign()) {
            int present = 0;
            for (const auto& player : st.mp->players)
                if (player.human && !player.absent) ++present;
            c.coop = present >= 2;
        }
        if (cfg_.emperorMission > 0) {
            c.campaign = 3;
            c.mission = cfg_.emperorMission;
        } else if (st.campaignHouse == kCommunityHouse || !st.communityCampaign.empty()) {
            c.community = true;
        } else if (st.campaignHouse != kCustomMissionsHouse && st.mapFile.empty() && st.contentOverlay.empty()) {
            int house = -1, mission = 0;
            if (CampaignScreens::parseCampaignMap(st.map, house, mission)) {
                c.campaign = house;
                c.mission = mission;
                c.exchanged = st.yourHouse >= 0 && st.yourHouse != house;
            }
        }
    }
    awards_.battle.emplace(book, c, w.gameTicks());
    for (int i = 0; i < awards::kCount; ++i)
        if (book.has(awards::Award(i))) awards_.announced.set(i);
}

void Session::observeAwards() {
    const auto& w = *world_;
    auto& a = awards_;
    const int side = a.localSide; // never follow a change of viewing side
    const auto& s = w.sides()[side];
    awards::Sample now;
    now.ticks = w.gameTicks();
    now.cheats = w.cheatsUsed();
    now.events = w.battleEvents()[side];
    now.spice = s.spiceHarvested;
    now.sparePower = int(std::clamp<std::int64_t>(std::int64_t(s.powerOutput) - s.powerDemand, 0, 500));
    now.harvesters = s.harvesterCount;
    now.unitsLost = s.unitsLost;
    now.buildingsLost = s.buildingsLost;
    now.preset = int(settings_.activePreset());
    if (w.veterancy() && !a.announced[int(awards::Award::Elite)] && !a.earned[int(awards::Award::Elite)]) {
        for (int i = s.firstUnit; i >= 0; i = s.nextObject(i)) {
            const auto& u = s.units[i];
            if (u.experience && w.veteranRank(u) == game::veterancy::kRanks) {
                now.elite = true;
                break;
            }
        }
    }
    a.battle->watch(now);
    a.earned = a.battle->pending();
    if (a.battle->disqualified()) {
        a.done = true;
        a.notice = -1;
        return;
    }
    if (a.earned != a.kept) {  // a new one: saved at once, whatever happens to the battle
        a.kept = a.earned;     // (one try: save() writes them again at the end)
        std::string error;
        if (!a.battle->keep(a.file, awards::localDate(), error)) SDL_Log("Achievements: %s", error.c_str());
    }
    const auto result = w.multiplayer() ? w.gameEndState(side) : w.gameEndState();
    if (result == game::GameEnd::None) return;
    a.done = true;
    const bool win = result == game::GameEnd::Won;
    const auto today = awards::localDate();
    std::string error;
    if (!a.battle->save(a.file, win, today, error)) {
        SDL_Log("Achievements: %s", error.c_str());
        a.earned.reset();
        a.notice = -1;
        return;
    }
    const auto book = a.battle->complete(win, today);
    for (int i = 0; i < awards::kCount; ++i)
        if (book.has(awards::Award(i))) a.earned.set(i);
}

void Session::drawAwards(Ui& ui) {
    auto& a = awards_;
    if (a.battle->disqualified() || playerSide_ != a.localSide || !settings_.showAchievementNotices()) return;
    const auto now = SDL_GetTicks();
    if (a.until <= now) {
        a.notice = -1;
        for (int i = 0; i < awards::kCount; ++i) {
            if (!a.earned[i] || a.announced[i]) continue;
            a.announced.set(i);
            a.notice = i;
            a.until = now + 3500;
            break;
        }
    }
    if (a.notice < 0) return;
    const auto view = battlefieldRect();
    const float k = std::clamp(std::min(view.w / 640.f, view.h / 400.f), .72f, 3.75f);
    const float w = std::min(view.w - 8.f, 245 * k), h = 44 * k;
    if (w < 100 || view.h < h * 2) return;
    const float slide = std::max(0.f, (float(a.until - now) - 3320) / 180.f);
    const float x = std::round(view.x + (view.w - w) * .5f);
    const float y = std::round(view.y + (26 - 12 * slide * slide) * k);
    ui.gradient({x, y, w, h}, {51, 39, 26, 240}, {25, 21, 17, 238});
    ui.outline({x, y, w, h}, theme::kEdge, std::max(1.f, k));
    awards::drawBadge(ui, {x + 4 * k, y + 4 * k, 36 * k, 36 * k}, awards::Award(a.notice), true);
    const auto title = tr(awards::kList[a.notice].title);
    const auto hint = tr("Achievement unlocked");
    auto line = [&](const char* text, float offset, float scale, render::Colour colour) {
        const SDL_FRect r{x + 46 * k, y + offset * k, w - 51 * k, 17 * k};
        const float s = ui.fitScale(text, r, {scale * k, .9f * k, .77f * k, .68f * k});
        ui.text(ui.ellipsize(text, r.w, s), r.x, r.y, colour, s);
    };
    line(title, 6, 1.24f, theme::kTitle);
    line(hint, 25, .92f, theme::kText);
}
} // namespace d2k::platform
