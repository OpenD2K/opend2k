#include "platform/menu.hpp"

#include "platform/award_icon.hpp"
#include "platform/community_menu.hpp"
#include "platform/safe_fs.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "platform/user_data.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace d2k::platform {
using render::tr;

int Menu::awardEmperorMission(const GameStart& start) const {
    if (start.skirmish || start.campaignHouse != kCommunityHouse || !campaign_ || !isEmperorMission(start)) return 0;
    return campaign_->emperorMission(start.map);
}

void Menu::openAchievements(bool fromOptions) {
    awardsFromOptions_ = fromOptions;
    open(MenuPage::Achievements);
    std::string error;
    awardReadFailed_ = !awards_.read(awards::profileFile(safefs::u8(prefPath()), settings_.playerName), error);
    const auto& d = awards_.dates;
    awardPick_ = int(std::max_element(d.begin(), d.end()) - d.begin());
    ui_.resetFocus(awardPick_);
}

MenuResult Menu::pageAchievements() {
    using namespace awards;
    const auto safe = safeArea();
    const float k = std::min(safe.w / 640, safe.h / 400);
    if (k <= 0) return {};
    const float big = phoneGrowth(k);  // (GitHub #109: larger text on a phone, in the width a wide phone has)
    const float width = std::min(big > 1 ? 1000.f : 740.f, safe.w / k);
    auto r = [&](float x, float y, float w, float h) -> SDL_FRect {
        return {std::round(safe.x + (safe.w - width * k) * .5f + x * k), std::round(safe.y + (safe.h - 400 * k) * .5f + y * k),
                std::round(w * k), std::round(h * k)};
    };
    SDL_Renderer* renderer = ui_.renderer();
    SDL_SetRenderDrawColor(renderer, 18, 16, 14, 255);
    SDL_RenderClear(renderer);
    ui_.gradient(safe, {36, 30, 22, 255}, {18, 16, 15, 255});
    constexpr Colour edge{106, 85, 61, 255}, paper{243, 229, 205, 255}, dim{192, 171, 139, 255}, gold{251, 193, 101, 255},
        green{139, 216, 169, 255};
    const auto centred = [&](const std::string& text, SDL_FRect area, float scale, Colour c) {
        const float size = ui_.fitScale(text, area, {scale * big * k, scale * (.67f * big + .33f) * k, scale * (.33f * big + .67f) * k, scale * k, scale * .86f * k, scale * .75f * k, scale * .62f * k});
        ui_.text(ui_.ellipsize(text, area.w, size), area.x + area.w * .5f, area.y + (area.h - ui_.textHeight(size)) * .5f, c, size,
                 Align::Centre);
    };
    // Top bar, local player's collection and total.
    const std::string title = tr("Achievements");
    const float hd = ui_.fitScale(title, r(18, 9, 278, 31), {1.98f * k, 1.67f * k, 1.45f * k, 1.25f * k});
    const auto top = r(17, 9, 274, 31);
    ui_.text(title, top.x, top.y + (top.h - ui_.textHeight(hd)) * .5f, paper, hd);
    const float counter = width - 111;
    auto player = r(307, 9, counter - 313, 31);
    const auto name = settings_.playerName.empty() ? std::string(tr("Player")) : settings_.playerName;
    ui_.text(ui_.ellipsize(name, player.w, 1.15f * big * k), player.x + player.w,
             player.y + (player.h - ui_.textHeight(1.15f * big * k)) * .5f, dim, 1.15f * big * k, Align::Right);
    const int count = awards_.unlocked();
    centred(std::to_string(count) + " / " + std::to_string(kCount), r(counter, 8, 98, 33), 1.6f, gold);
    ui_.fill(r(17, 46, width - 34, 2), edge);
    if (count) ui_.fill(r(17, 46, (width - 34) * count / kCount, 2), gold);

    // Every medal has a large hit area. Arrow keys move by row and
    // column. A click keeps the description on screen after touch-up.
    ui_.gridKeys(6, kCount);
    const float cell = 47;
    const auto slot = [&](int i) { return r(15 + (i % 6) * cell, 57 + (i / 6) * cell, cell - 1, cell - 1); };
    for (int i = 0; i < kCount; ++i) {
        const auto bounds = slot(i);
        if (ui_.hotspot(bounds, nullptr, false)) {
            awardPick_ = i;
            ui_.resetFocus(i);
        }
    }
    if (ui_.focus() >= 0 && ui_.focus() < kCount) awardPick_ = ui_.focus();
    // hotspot follows mouse movement and touch. A parked pointer must
    // leave the keyboard or controller selection alone.
    const int pick = awardPick_;
    for (int i = 0; i < kCount; ++i) {
        const auto bounds = slot(i);
        const bool current = i == pick;
        ui_.fill(bounds, current ? Colour{89, 61, 33, 255} : Colour{24, 21, 18, 255});
        if (current) ui_.outline(bounds, gold, std::max(1.f, k * 1.35f));
        const float pad = 3.5f * k;
        drawBadge(ui_, {bounds.x + pad, bounds.y + pad, bounds.w - 2 * pad, bounds.h - 2 * pad}, Award(i), awards_.has(Award(i)));
    }
    // One large badge, date or locked status, objective and progress.
    const float x = 309, w = width - x - 16;
    ui_.gradient(r(x, 57, w, 281), {45, 36, 26, 255}, {25, 21, 18, 255});
    ui_.outline(r(x, 57, w, 281), edge, std::max(1.f, k));
    const auto& item = kList[pick];
    const Award id = Award(pick);
    const bool earned = awards_.has(id);
    drawBadge(ui_, r(x + w * .5f - 45, 68, 90, 90), id, earned);
    centred(tr(item.title), r(x + 8, 164, w - 16, 29), 1.72f, paper);
    centred(earned ? std::string(tr("Earned")) + "   " + awards_.date(id) : tr("Locked"), r(x + 10, 196, w - 20, 20), 1.04f,
            earned ? green : gold);
    const auto hint = r(x + 16, 222, w - 32, 59);
    std::vector<std::string> lines;
    float size = k * 1.16f;
    for (float scale : {1.16f * big, 1.16f, 1.08f, 1.f, .9f, .83f}) {
        size = k * scale;
        lines = ui_.textLines(tr(item.hint), hint.w, size);
        if (lines.size() * ui_.textHeight(size) <= hint.h) break;
    }
    float yy = hint.y + .5f * (hint.h - lines.size() * ui_.textHeight(size));
    for (const auto& line : lines) {
        ui_.text(line, hint.x + hint.w * .5f, yy, paper, size, Align::Centre);
        yy += ui_.textHeight(size);
    }
    int progress = 0, total = 0;
    if (pick < 4) {
        progress = awards_.story[pick];
        total = 9;
    } else if (id == Award::Hard) {
        auto ranks = [](int v) { return std::popcount(unsigned(v)); };
        for (auto v : awards_.hard)
            if (ranks(v) > ranks(progress)) progress = v;
        total = 9;
    } else if (id == Award::Houses) {
        progress = awards_.skirmish;
        total = 4;
    } else if (id == Award::Meals) {
        progress = (1 << awards_.meals) - 1;
        total = 10;
    }
    if (total) {
        const float step = std::min((w - 55) / total, 32.f);
        for (int i = 0; i < total; ++i) {
            const bool yes = progress & (1 << i);
            const auto bar = r(x + w * .5f - step * total * .5f + step * i + 1, 289, step - 2, 24);
            ui_.fill(bar, yes ? Colour{90, 62, 28, 255} : Colour{48, 40, 32, 255});
            centred(std::to_string(i + 1), bar, 1.1f, yes ? gold : dim);
        }
    } else {
        const char* group[] = {"Campaigns", "Economy", "Base and army", "Battle", "Skirmish", "Exploration"};
        centred(tr(group[pick / 6]), r(x + 8, 285, w - 16, 26), 1.04f, dim);
    }
    centred(tr(awardReadFailed_ ? "Cannot read achievement record" : "Finish a battle without cheats to keep your achievements."),
            r(16, 341, width - 32, 19), .98f, awardReadFailed_ ? theme::kBad : dim);
    const float old = ui_.textScale;
    ui_.textScale = 1.14f * big * k;
    ui_.choice(r(186, 365, width - 202, 29), tr("Battle notices"), settings_.achievementNotices, {tr("Auto"), tr("On"), tr("Off")});
    if (ui_.button(r(16, 365, 136, 29), tr("Back")) || ui_.takeBack())
        open(awardsFromOptions_ ? MenuPage::Options : MenuPage::Main);
    ui_.textScale = old;
    return {};
}

} // namespace d2k::platform
