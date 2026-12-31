#include "render/command_panel.hpp"
#include "render/shown_timer.hpp"

#include "render/compact_hud.hpp"
#include "render/compact_style.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace d2k::render {

namespace {
using Icon = UiSkin::Icon;
using State = UiSkin::State;
// Layout in original pixels, relative to the column's left edge (x) and the window top (y).
constexpr float kRadarX = 8, kRadarY = 8, kRadarSize = 144;  // minimap frame
constexpr float kRow1Y = 158, kRow1H = 24, kRow2Y = 186, kRow2H = 20, kGiftY = 5, kGiftH = 22;
struct Def { float x, y, w, h; Icon icon; };
constexpr Def kDefs[] = {
    {8, kRow1Y, 34, kRow1H, Icon::Repair},
    {0, kRow1Y, 0, kRow1H, Icon::Buildings},  {0, kRow1Y, 0, kRow1H, Icon::Vehicles},
    {46, kRow1Y, 34, kRow1H, Icon::Sell},
    {84, kRow1Y, 34, kRow1H, Icon::Guard},     {122, kRow1Y, 34, kRow1H, Icon::Retreat},
    {8, kRow2Y, 72, kRow2H, Icon::Upgrade},    {84, kRow2Y, 72, kRow2H, Icon::Starport},
    {4, 3, 70, 17, Icon::Options},  // x: left of the power well (CommandPanel::buttonRect); top-left when that has no room
    // Transfers to allies (setCoop): give the selected units, send 500 / 1000 / 5000 credits.
    {8, kGiftY, 52, kGiftH, Icon::None},  {63, kGiftY, 29, kGiftH, Icon::None},
    {95, kGiftY, 29, kGiftH, Icon::None}, {127, kGiftY, 29, kGiftH, Icon::None},
};
// The same actions and order in the narrower column.
constexpr Def kCompact[] = {
    {4, 116, 25.5f, 21, Icon::Repair}, {0, 116, 0, 21, Icon::Buildings}, {0, 116, 0, 21, Icon::Vehicles},
    {31.5f, 116, 25.5f, 21, Icon::Sell},
    {59, 116, 25.5f, 21, Icon::Guard}, {86.5f, 116, 25.5f, 21, Icon::Retreat},
    {4, 139, 53, 18, Icon::Upgrade}, {59, 139, 53, 18, Icon::Starport},
    {4, 4, 23, 21, Icon::Options}, {4, 4, 35, 20, Icon::None},
    {41, 4, 22, 20, Icon::None}, {65, 4, 22, 20, Icon::None}, {89, 4, 23, 20, Icon::None},
};
static_assert(sizeof(kCompact) == sizeof(kDefs));
constexpr int kCreditAmounts[3] = {500, 1000, 5000};
}  // namespace

float CommandPanel::radarOffset() const {
    return coopRow_ ? (compact_ ? CompactHud::transferHeight : kGiftH + 4) : 0;
}

float CommandPanel::blockBottom() const {
    const float h = compact_ ? float(CompactHud{skin_.k()}.blockBottom(coopRow_)) : skin_.px(kBlockH + radarOffset());
    return h + skin_.px(toolsHeight());
}

void CommandPanel::layout(float panelX, int right, int outH, bool compact, bool repairButtons, bool largeMap, int left) {
    static_assert(std::size(kDefs) == kCount);
    compact_ = compact;
    repairButtons_ = repairButtons;
    largeMap_ = largeMap;
    panelX_ = panelX;
    left_ = left;
    right_ = right;
    outH_ = outH;
}

SDL_FRect CommandPanel::radarRect() const {
    if (compact_) return {panelX_ + skin_.px(5), skin_.px(6 + radarOffset()), skin_.px(106), skin_.px(106)};
    const float in = skin_.px(4);
    return {panelX_ + skin_.px(kRadarX) + in, skin_.px(kRadarY + radarOffset()) + in, skin_.px(kRadarSize) - 2 * in, skin_.px(kRadarSize) - 2 * in};
}

bool CommandPanel::visible(int b) const {
    if (b == kRepairBuildings || b == kRepairVehicles) return repairButtons_;
    return b < kGive || coopRow_;
}

SDL_FRect CommandPanel::buttonRect(int b) const {
    const Def& d = compact_ ? kCompact[b] : kDefs[b];
    if (repairButtons_ && b < kUpgrade) {
        const float left = compact_ ? 4 : 8, span = compact_ ? 108 : 148;
        const float pitch = (span + 2) / float(kUpgrade);
        return {panelX_ + skin_.px(left + b * pitch), skin_.px(d.y + radarOffset() + toolsHeight()), skin_.px(pitch - 2), skin_.px(d.h)};
    }
    if (b == kOptions) {
        // Not at the battlefield's top-left corner any more (sebastiannowak8443, YouTube 2026-12-02: clicks and boxes
        // aimed at units there opened the pause menu): in the top-right group beside the power and credits wells,
        // where the map is already covered. A window too narrow for it (the mission timer in the way) keeps the
        // top-left place.
        const float w = skin_.px(d.w), gap = skin_.px(4);
        float x = powerRect().x - gap - w;
        const float leftLimit = timerShown_ ? timerRect().x + timerRect().w + gap : left_ + skin_.px(d.x);
        if (x < leftLimit) x = left_ + skin_.px(d.x);
        return {x, skin_.px(d.y), w, skin_.px(d.h)};
    }
    return {panelX_ + skin_.px(d.x), skin_.px(d.y + (b < kOptions ? radarOffset() + toolsHeight() : 0)), skin_.px(d.w), skin_.px(d.h)};
}

// The original shows UPGRADE while something can be upgraded (FUN_00446760) and STARPORT with a
// starport; here they stay in place and are disabled otherwise.
bool CommandPanel::enabled(int b, const game::World& w, int side) const {
    if (b == kUpgrade) return !w.upgradableBuildings(side).empty() || w.upgradeQueue(side).active;
    if (b == kStarport) return w.starportOpen(side);
    if (b == kGive) return coopGive_ >= 0 && coopHasUnits_;
    if (b >= kCr500 && b <= kCr5000) return coopCredits_ >= 0 && w.transferableCredits(side) >= kCreditAmounts[b - kCr500];
    return true;
}

int CommandPanel::hit(float x, float y) const {
    for (int b = 0; b < kCount; ++b) {
        if (!visible(b)) continue;
        const SDL_FRect rc = buttonRect(b);
        if (x >= rc.x && y >= rc.y && x < rc.x + rc.w && y < rc.y + rc.h) return b;
    }
    return -1;
}

SDL_FRect CommandPanel::creditsRect() const {
    if (compact_) return {panelX_ - skin_.px(75), skin_.px(4), skin_.px(71), skin_.px(21)};
    const float w = skin_.px(92);
    return {panelX_ - w - skin_.px(6), skin_.px(3), w, skin_.px(17)};
}

SDL_FRect CommandPanel::powerRect() const {
    const SDL_FRect c = creditsRect();
    if (compact_) return {c.x - skin_.px(84), c.y, skin_.px(83), c.h};
    const float w = skin_.px(84);
    return {c.x - w - skin_.px(4), c.y, w, c.h};
}

SDL_FRect CommandPanel::timerRect() const {
    if (compact_) {
        const int x = left_ + CompactHud{skin_.k()}.timerLeft(int(panelX_) - left_, int(powerRect().x) - left_);
        return {float(x), skin_.px(4), skin_.px(54), skin_.px(21)};
    }
    const float w = skin_.px(64);
    return {std::round((left_ + panelX_) / 2 - w / 2), skin_.px(3), w, skin_.px(17)};
}

bool CommandPanel::contains(float x, float y) const {
    auto in = [&](const SDL_FRect& r) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; };
    if (x >= panelX_ && x < right_ && y >= 0 && y < blockBottom()) return true;
    if (in(buttonRect(kOptions)) || in(creditsRect()) || in(powerRect())) return true;
    return timerShown_ && in(timerRect());
}

void CommandPanel::drawBlock(const game::World& w, int side, int cursorMode, bool upgradeLit, bool starportLit, float mouseX,
                             float mouseY) {
    if (compact_) {
        compact::backing(skin_, {panelX_, 0, float(right_) - panelX_, blockBottom()});
        const auto m = radarRect();
        skin_.outline({m.x - 1, m.y - 1, m.w + 2, m.h + 2}, compact::kLine);
    } else {
        skin_.panel({panelX_, 0, float(right_) - panelX_, float(outH_)});
        skin_.frame({panelX_ + skin_.px(kRadarX), skin_.px(kRadarY + radarOffset()), skin_.px(kRadarSize), skin_.px(kRadarSize)});
    }
    const int hot = hit(mouseX, mouseY);
    static const char* const kLabels[kCount] = {"", "", "", "", "", "", "UPGRADE", "STARPORT", "OPTIONS", "GIVE", "", "", ""};
    for (int b = 0; b < kCount; ++b) {
        if (b == kOptions || !visible(b)) continue;
        if (b >= kCr500) {  // the amounts are plain numbers (not translated)
            const bool on = enabled(b, w, side);
            const State s = !on ? State::Disabled : pressed_ == b ? State::Pressed : hot == b ? State::Hot : State::Normal;
            const int a = kCreditAmounts[b - kCr500];
            const std::string amount = a >= 1000 ? std::to_string(a / 1000) + "k" : std::to_string(a);
            if (compact_) compact::button(skin_, buttonRect(b), Icon::None, s, amount);
            else skin_.button(buttonRect(b), Icon::None, s, amount);
            continue;
        }
        const bool on = enabled(b, w, side);
        const bool lit = (b == kRepair && cursorMode == 2) || (b == kSell && cursorMode == 3) || (b == kUpgrade && upgradeLit) ||
                         (b == kStarport && starportLit);
        const State s = !on ? State::Disabled : pressed_ == b ? State::Pressed : lit ? State::Lit : hot == b ? State::Hot : State::Normal;
        const char* text = *kLabels[b] ? tr(kLabels[b]) : "";
        // Field orders lets you close the drawer to issue commands. Picks have
        // already cost credits, so keep them visible until purchase or refund.
        const int picks = b == kStarport && compact_ && on && !w.starportBusy(side) ? w.starportPickedTotal(side) : 0;
        if (picks) {
            const auto r = buttonRect(b);
            compact::button(skin_, r, Icon::None, s);
            const float pad = skin_.px(2), size = r.h - 2 * pad;
            const SDL_FRect count{r.x + pad, r.y + pad, size, size};
            skin_.fill(count, compact::kAmber);
            compact::centre(skin_, count, std::to_string(picks), compact::kInk, skin_.ts());
            compact::centre(skin_, {r.x + r.h, r.y, r.w - r.h - pad, r.h}, text, compact::kIvory, skin_.ts());
        } else if (compact_) compact::button(skin_, buttonRect(b), kCompact[b].icon, s, text);
        else skin_.button(buttonRect(b), kDefs[b].icon, s, text);
        if (b == kRepairBuildings || b == kRepairVehicles) {
            const SDL_FRect r = buttonRect(b);
            const float p = std::max(1.f, std::round(skin_.px(1.05f)));
            const float x = std::round(r.x + r.w - 6 * p), y = std::round(r.y + p);
            skin_.fill({x - p, y, 7 * p, 7 * p}, compact::kInk);
            skin_.fill({x, y + 3 * p, 5 * p, p}, UiSkin::kGold);
            skin_.fill({x + 2 * p, y + p, p, 5 * p}, UiSkin::kGold);
        }
    }
    // Upgrade reminder (Settings::upgradeReminder; the original only shows the button): the whole UPGRADE button
    // breathes softly in the accent colour while an upgrade can be started; still while one runs or the list is open.
    if (upgradePulse_ >= 0 && !upgradeLit && !w.upgradableBuildings(side).empty() && !w.upgradeQueue(side).active) {
        const float p = std::clamp(upgradePulse_, 0.0f, 1.0f);
        const SDL_FRect rc = buttonRect(kUpgrade);
        const Colour a = skin_.accent();
        const float in = std::max(1.0f, skin_.px(1));
        skin_.fill({rc.x + in, rc.y + in, rc.w - 2 * in, rc.h - 2 * in}, Colour{a.r, a.g, a.b, Uint8(8 + 64 * p)});
        skin_.outline({rc.x + in, rc.y + in, rc.w - 2 * in, rc.h - 2 * in}, Colour{a.r, a.g, a.b, Uint8(20 + 200 * p)}, std::max(1.0f, skin_.px(1.5f)));
    }
}

void CommandPanel::drawTopBar(const game::World& w, int side, float mouseX, float mouseY) {
    timerShown_ = shownMissionTimer(w) >= 0;  // (before the OPTIONS button: its place depends on it)
    const int hot = hit(mouseX, mouseY);
    const auto state = pressed_ == kOptions ? State::Pressed : hot == kOptions ? State::Hot : State::Normal;
    if (compact_) compact::button(skin_, buttonRect(kOptions), Icon::Options, state);
    else skin_.button(buttonRect(kOptions), Icon::Options, state, tr("OPTIONS"));

    // Credits (FUN_004254a0): CashReal + SpiceReal clamped to 9999999.
    const auto eco = w.economy(side);
    const SDL_FRect c = creditsRect();
    if (compact_) compact::plate(skin_, c);
    else skin_.well(c);
    const float cy = c.y + c.h / 2;
    // A small spice gem: an amber diamond.
    {
        const float d = skin_.px(4.5f), x = c.x + skin_.px(8);
        SDL_Vertex v[4];
        const SDL_FColor top{1.0f, 0.86f, 0.5f, 1}, bot{0.75f, 0.42f, 0.12f, 1};
        v[0] = {{x, cy - d}, top, {0, 0}};
        v[1] = {{x + d * 0.8f, cy}, bot, {0, 0}};
        v[2] = {{x, cy + d}, bot, {0, 0}};
        v[3] = {{x - d * 0.8f, cy}, top, {0, 0}};
        const int idx[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(skin_.renderer(), nullptr, v, 4, idx, 6);
    }
    const std::string cr = std::to_string(std::clamp(eco.credits, 0, 9999999));
    const float sc = compact_ ? compact::fit(skin_, cr, skin_.ts() * 1.45f, c.w - skin_.px(19)) : skin_.ts() * 1.15f;
    skin_.label(cr, c.x + c.w - skin_.px(5) - skin_.textW(cr, sc, true), cy - skin_.textH(sc) / 2, Colour{255, 214, 130, 255}, sc, true);

    // Power: a lamp (green / yellow / red like the power bar) and output / demand.
    const SDL_FRect p = powerRect();
    if (compact_) compact::plate(skin_, p);
    else skin_.well(p);
    const int pct = int(eco.powerPercent);
    const Colour lamp = pct >= 100 ? Colour{90, 230, 90, 255} : pct > 50 ? Colour{240, 200, 50, 255} : Colour{240, 60, 40, 255};
    if (compact_) {
        const float h = std::max(2.0f, skin_.px(1.5f));
        const float d = skin_.px(13);
        const auto colour = pct >= 100 ? compact::kReady : lamp;
        skin_.glyph({p.x + skin_.px(2), p.y + (p.h - d) / 2, d, d}, Icon::Bolt, colour);
        const float bar = std::clamp(pct / 200.0f, 0.0f, 1.0f);
        skin_.fill({p.x, p.y + p.h - h, std::round(p.w * bar), h}, colour);
        skin_.fill({std::round(p.x + p.w / 2), p.y + p.h - h - 1, 1, h + 1}, compact::kIvory);
    } else {
        skin_.lamp(p.x + skin_.px(8), p.y + p.h / 2, skin_.px(8), lamp);
    }
    const std::string pw = std::to_string(eco.powerOutput) + "/" + std::to_string(eco.powerDemand);
    const float room = p.w - skin_.px(19);
    float ps = skin_.ts();
    const Colour pc = pct >= 100 ? UiSkin::kSand : pct > 50 ? UiSkin::kWarn : UiSkin::kBad;
    if (compact_) {
        compact::centre(skin_, {p.x + skin_.px(15), p.y, room, p.h}, pw, pct >= 100 ? compact::kIvory : pc, ps * 1.16f);
    } else {
        while (ps > 0.7f && skin_.textW(pw, ps) > room) ps -= 0.125f;
        skin_.label(pw, p.x + skin_.px(15) + (room - skin_.textW(pw, ps)) / 2, p.y + (p.h - skin_.textH(ps)) / 2, pc, ps);
    }

    // Mission timer (FUN_004255e0: "%02d:%02d" of t / 1500, t / 25 % 60), red like FONTCOL.
    if (timerShown_) {
        const SDL_FRect t = timerRect();
        if (compact_) compact::plate(skin_, t);
        else skin_.well(t);
        const int ticks = shownMissionTimer(w);
        char buf[16];
        std::snprintf(buf, sizeof buf, "%02d:%02d", ticks / 1500, ticks / 25 % 60);
        const float ts = compact_ ? compact::fit(skin_, buf, skin_.ts() * 1.3f, t.w - skin_.px(3)) : skin_.ts() * 1.1f;
        skin_.label(buf, t.x + (t.w - skin_.textW(buf, ts, true)) / 2, t.y + (t.h - skin_.textH(ts)) / 2, Colour{255, 90, 64, 255}, ts, true);
    }
}

CommandAction CommandPanel::mouseUp(float x, float y) {
    const int b = pressed_;
    pressed_ = -1;
    if (b < kOptions || hit(x, y) != b) return {};
    if (b == kOptions) return {CommandAction::Options};
    if (b == kGive) return {CommandAction::GiveUnits, 0, coopGive_};
    return {CommandAction::SendCredits, kCreditAmounts[b - kCr500], coopCredits_};
}

CommandAction CommandPanel::mouseDown(float x, float y, int button, const game::World& w, int side) {
    pressed_ = -1;
    if (button != SDL_BUTTON_LEFT) return {};
    const int b = hit(x, y);
    if (b < 0 || !enabled(b, w, side)) return {};
    pressed_ = b;
    if (waitingForRelease()) return {};
    switch (b) {
    case kRepair: return {CommandAction::RepairMode};
    case kRepairBuildings: return {CommandAction::RepairBuildings};
    case kRepairVehicles: return {CommandAction::RepairVehicles};
    case kSell: return {CommandAction::SellMode};
    case kGuard: return {CommandAction::Guard};
    case kRetreat: return {CommandAction::Retreat};
    case kUpgrade: return {CommandAction::Upgrade};
    case kStarport: return {CommandAction::Starport};
    default: return {};
    }
}

std::vector<UiSkin::TipLine> CommandPanel::tooltipAt(float x, float y, const game::World& w, int side) const {
    const Colour hint{170, 155, 125, 255};
    const auto eco = w.economy(side);
    auto in = [&](const SDL_FRect& r) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; };
    if (in(powerRect()))
        return {{std::string(tr("Power")) + " " + std::to_string(eco.powerPercent) + "%", UiSkin::kGold},
                {std::string(tr("Output")) + " " + std::to_string(eco.powerOutput) + "   " + tr("Demand") + " " + std::to_string(eco.powerDemand), hint},
                {tr("Below 100%: slower building, no radar"), hint}};
    if (in(creditsRect())) {
        const auto& player = w.sides()[side];
        return {{tr("Credits"), UiSkin::kGold},
                {std::string(tr("Cash")) + " " + std::to_string(eco.cash) + "   " + tr("Spice") + " " + std::to_string(eco.spice) + " / " + std::to_string(eco.storage), hint},
                {std::string(tr("Harvesters")) + " " + std::to_string(player.harvesterCount) + "   " + tr("Carryalls") + " " + std::to_string(player.carryallCount), hint},
                {tr("Refineries and silos store the spice"), hint}};
    }
    if (timerShown_ && in(timerRect())) return {{tr("Mission timer"), UiSkin::kGold}};
    const bool on = enabled(hit(x, y), w, side);
    switch (hit(x, y)) {
    case kRepair: {
        std::vector<UiSkin::TipLine> tip{{tr("Repair"), UiSkin::kGold}, {tr("Then click a building (or a damaged vehicle)"), hint}};
        if (repairBoxHint_) tip.push_back({tr("Drag a box to repair buildings"), hint});
        return tip;
    }
    case kRepairBuildings: return {{tr("Repair all buildings"), UiSkin::kGold}, {tr("Start repairs on damaged buildings"), hint}};
    case kRepairVehicles: return {{tr("Repair all vehicles"), UiSkin::kGold}, {tr("Send damaged vehicles to a repair pad"), hint}};
    case kSell: return {{tr("Sell"), UiSkin::kGold}, {tr("Then click one of your buildings"), hint}};
    case kGuard: return {{tr("Guard"), UiSkin::kGold}, {tr("Selected units hold and guard their area"), hint}};
    case kRetreat: return {{tr("Retreat"), UiSkin::kGold}, {tr("Selected units fall back to the base"), hint}};
    case kUpgrade: return {{tr("Upgrades"), UiSkin::kGold}, {on ? tr("Shows the building upgrades") : tr("Nothing can be upgraded now"), hint}};
    case kStarport:
        if (compact_ && on && !w.starportBusy(side) && w.starportPickedTotal(side))
            return {{std::string(tr("Starport")) + "  $" + std::to_string(w.starportOrderValue(side)), UiSkin::kGold},
                    {tr("Credits reserved. Purchase or cancel for a refund."), hint}};
        return {{tr("Starport"), UiSkin::kGold}, {on ? tr("Order units at today's prices (CHOAM)") : tr("Needs a Starport"), hint}};
    case kOptions: return {{tr("Options"), UiSkin::kGold}, {tr("Pause menu (Esc)"), hint}};
    case kGive:
        return {{trf("Give units to %s", coopPartner_.c_str()), UiSkin::kGold},
                {!on ? tr("Select your ground units first")
                     : w.skirmish ? tr("Give ground units, including MCVs")
                                  : tr("The selected units change sides (not aircraft or the MCV)"), hint}};
    case kCr500:
    case kCr1000:
    case kCr5000:
        return {{trf("Send %d credits to %s", kCreditAmounts[hit(x, y) - kCr500], coopPartner_.c_str()), UiSkin::kGold},
                {on ? tr("Taken from your cash first, then your spice") : tr("Not enough credits"), hint}};
    default: return {};
    }
}

std::vector<SDL_FRect> CommandPanel::navButtons(const game::World& w, int side) const {
    std::vector<SDL_FRect> v;
    for (int b = 0; b < kCount; ++b)
        if (visible(b) && enabled(b, w, side)) v.push_back(buttonRect(b));
    return v;
}

}  // namespace d2k::render
