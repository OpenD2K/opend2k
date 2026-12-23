#include "render/sidebar.hpp"

#include "render/compact_style.hpp"
#include "render/build_icons.hpp"
#include "render/ui_text.hpp"
#include "formats/language.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace d2k::render {

namespace {
// Scroll buttons in the footer: direction per index (up, down).
constexpr int kArrowDir[2] = {-1, 1};
const char* const kTabNames[4] = {"Buildings", "Infantry", "Vehicles", "Special"};

bool inRect(const SDL_FRect& r, float x, float y) { return r.w > 0 && x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }

// "HARKONNEN COMBAT TANK" -> "Harkonnen Combat Tank" (names missing from Text.UIB).
std::string titleCase(std::string s) {
    bool start = true;
    for (auto& c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        c = static_cast<char>(start ? std::toupper(u) : std::tolower(u));
        start = !std::isalnum(u);
    }
    return s;
}

bool launchable(int beh) { return game::isPalacePower(beh); }

// The skirmish Emperor's perks (not original; docs/play-as.md "The Emperor in skirmish") in the building tooltips.
std::string guildFavourLine() {
    return trf("Guild favour: %d%% off, frigate %d%% sooner", game::kGuildDiscountPercent, 100 - game::kGuildDeliveryPercent);
}
template <class Lines> void imperialPerkLines(const game::World& w, int side, int type, Lines& lines) {
    if (!w.imperialPerks(side) || type < 0) return;
    const auto& bt = w.rules().templates->bin.buildings[type];
    const Colour c{200, 255, 180, 255};
    if (bt.buildingGroup == w.imperialPalaceGroup()) {
        lines.push_back({tr("Sardaukar drop"), c});
        // (credits a minute at game speed 75: 20 ticks a second)
        lines.push_back({trf("Imperial tribute: +%d credits a minute", int(game::kImperialTributeAmount * 1200 / game::kImperialTributePeriod)), c});
    } else if (bt.specialBehavior == game::building_behaviour::kStarport) {
        lines.push_back({guildFavourLine(), c});
    }
}
}  // namespace

bool Sidebar::contains(float x, float y) const { return inRect(area_, x, y) || inRect(power_, x, y) || strip_.hit(x, y); }

float Sidebar::maxScroll() const {
    const float visible = compact_ ? tray_.h : tray_.h - skin_.px(6);
    return std::max(0.0f, contentH_ - visible);
}

void Sidebar::scrollBy(float px) {
    const int t = int(tab_);
    const float maxS = maxScroll();
    scroll_[t] = std::clamp(scroll_[t] + px, 0.0f, maxS);
}

void Sidebar::scroll(float x, float y, float wheel) {
    if (!contains(x, y)) return;
    if (paired()) {
        lists_.move(x >= tray_.x + .5f * tray_.w ? 1 : 0, -wheel);
        return;
    }
    scrollBy(-wheel * std::max(1.0f, compact_ ? rowPitch_ : rowPitch_ / 2));
}

// The upgrade list like the original's UPGRADE page (Display__DrawUpgradeSideBarMenu 0x4278a0):
// every building group that can be upgraded now (CanSideUpgradeBuildingGroup), plus the one
// being upgraded when it no longer qualifies.
std::vector<game::BuildOption> Sidebar::upgradeList(const game::World& w, int side) const {
    auto list = w.upgradableBuildings(side);
    const game::QueueState q = w.upgradeQueue(side);
    if (q.active && std::none_of(list.begin(), list.end(), [&](const game::BuildOption& o) { return o.type == q.type; })) {
        const auto& T = *w.rules().templates;
        const int g = T.bin.buildings[q.type].buildingGroup;
        list.push_back({q.type, g, q.cost, T.firstBuildingIconFrame + q.type, int(w.sides()[side].upgrades[std::size_t(g)])});
    }
    return list;
}

std::vector<Sidebar::Item> Sidebar::items(Tab t, const game::World& w, int side) const {
    std::vector<Item> out;
    const auto& T = w.rules().templates->bin;
    auto unit = [&](const game::BuildOption& o) {
        Item it;
        it.kind = Item::Unit;
        it.type = o.type;
        it.group = o.group;
        it.iconFrame = o.iconFrame;
        it.cost = o.cost;
        return it;
    };
    switch (t) {
    case Tab::Buildings:
        for (const auto& o : w.buildableBuildings(side)) {
            Item it;
            it.kind = Item::Building;
            it.type = o.type;
            it.group = o.group;
            it.iconFrame = o.iconFrame;
            it.cost = o.cost;
            out.push_back(it);
        }
        break;
    case Tab::Infantry:
    case Tab::Vehicles:
        for (const auto& o : w.buildableUnits(side)) {
            const auto& ut = T.units[o.type];
            if (specialBuildUnit(ut.specialBehavior) || (ut.isInfantry != 0) != (t == Tab::Infantry)) continue;
            out.push_back(unit(o));
        }
        break;
    case Tab::Special: {
        auto header = [&](Section s) {
            Item h;
            h.kind = Item::Header;
            h.section = s;
            out.push_back(h);
        };
        bool first = true;
        for (const auto& o : w.buildableUnits(side)) {
            if (!specialBuildUnit(T.units[o.type].specialBehavior)) continue;
            if (first) header(Section::Palace);
            first = false;
            out.push_back(unit(o));
        }
        const auto ups = upgradeList(w, side);
        if (!ups.empty()) header(Section::Upgrades);
        for (const auto& o : ups) {
            Item it;
            it.kind = Item::Upgrade;
            it.type = o.type;
            it.group = o.group;
            it.iconFrame = o.iconFrame;
            it.cost = o.cost;
            it.level = o.upgradeLevel;
            out.push_back(it);
        }
        if (w.starportOpen(side)) {
            header(Section::Starport);
            Item p;
            p.kind = Item::Purchase;
            out.push_back(p);
            p.kind = Item::Cancel;
            out.push_back(p);
            for (const auto& o : w.starportUnits(side)) {
                if (o.type < 0) continue;
                Item it;
                it.kind = Item::Port;
                it.type = o.type;
                it.iconFrame = o.iconFrame;
                it.cost = o.price;
                it.stock = o.stock;
                it.ordered = o.ordered;
                it.available = o.available;
                out.push_back(it);
            }
        }
        break;
    }
    }
    return out;
}

// --- drawing ---

void Sidebar::drawCompactSlot(const SDL_FRect& rc, const Sprite* sprite, const game::QueueState& q, UiSkin::Bezel st) {
    using B = UiSkin::Bezel;
    const bool hot = st == B::Hot || st == B::Pressed;
    const float d = std::max(1.0f, skin_.px(1));
    const auto accent = compact::accent(skin_);
    const float t = skin_.panelOpacity();
    skin_.sprite(sprite, rc, hot ? 255 : Uint8(189 + 66 * t));
    const auto bottom = rc.y + rc.h;
    // A graduated ink wash holds the price against bright portraits without
    // boxing in the artwork. Use a single shaded quad for each price rail.
    const SDL_FColor a{.05f, .036f, .021f, 0}, b{.05f, .036f, .021f, .95f};
    const float y = bottom - std::min(rc.h * .57f, skin_.lineH() * 1.94f);
    const SDL_Vertex v[] = {{{rc.x, y}, a, {}}, {{rc.x + rc.w, y}, a, {}},
                            {{rc.x + rc.w, bottom}, b, {}}, {{rc.x, bottom}, b, {}}};
    const int indices[] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(skin_.renderer(), nullptr, v, 4, indices, 6);
    if (q.active && !q.ready) {
        const float h = std::max(3.0f, skin_.px(2));
        const float done = std::round(rc.w * std::clamp(q.fraction, 0.0f, 1.0f));
        // Keep the picture legible. The light edge moves across the portrait and
        // the meter still reads at small sizes or over a dark icon.
        skin_.fill({rc.x + done, rc.y, rc.w - done, rc.h}, {16, 9, 4, 116});
        skin_.fill({rc.x, rc.y + rc.h - h, rc.w, h}, {19, 12, 8, 255});
        skin_.fill({rc.x, rc.y + rc.h - h, done, h}, q.onHold ? compact::kAmber : compact::kReady);
    }
    if (st == B::Pressed) skin_.fill(rc, {12, 7, 4, 70});
    if (hot || st == B::Lit) skin_.outline(rc, hot ? compact::kAmber : accent, d);
}

void Sidebar::drawFieldStrip(SDL_FRect credits, const game::World& w, int side, float mouseX, float mouseY, int target) {
    if (!field_) return;
    using namespace compact;
    strip_.layout(credits, w, side);
    const float d = std::max(1.f, skin_.px(.75f));
    const auto* hot = strip_.hit(mouseX, mouseY);
    for (const auto& slot : strip_.slots) {
        const auto& r = slot.rc;
        const auto q = slot.progress(w, side);
        const auto art = buildPortrait(sprites_.artPack(), w, side, slot.icon, slot.building(), slot.behaviour);
        const auto* pic = sprites_.get(art.frame, art.colour);
        const bool targeting = !slot.building() && slot.behaviour == target;
        const bool lit = hot == &slot || targeting;
        const auto edge = lit ? kAmber : q.ready ? kReady : alpha(kAmber, 135);
        skin_.fill({r.x - d, r.y - d, r.w + 2 * d, r.h + 3 * d}, {13, 9, 6, 196});
        skin_.sprite(pic, r, q.ready || lit ? 255 : 220);
        const float bar = std::max(2.f, skin_.px(2));
        if (q.ready || q.onHold) {
            // Reserve the bottom only. Even in the ready state the player
            // can still recognise the portrait without reading the label.
            const float h = std::max(bar * 2, std::round(r.h * .31f));
            const SDL_FRect band{r.x, r.y + r.h - h, r.w, h};
            const auto ink = q.onHold ? kAmber : kReady;
            skin_.fill(band, {13, 11, 9, 229});
            centre(skin_, band, q.onHold ? tr("HOLD") : tr("READY"), ink, skin_.ts() * .81f);
        } else {
            const float progress = std::round(r.w * std::clamp(q.fraction, 0.f, 1.f));
            skin_.fill({r.x + progress, r.y, r.w - progress, r.h - bar}, {21, 14, 7, 76});
            skin_.fill({r.x, r.y + r.h - bar, r.w, bar}, {17, 12, 8, 255});
            skin_.fill({r.x, r.y + r.h - bar, progress, bar}, slot.building() ? kAmber : kReady);
        }
        skin_.outline(r, edge, targeting ? 2 * d : d);
        // "Construction: On site": this one card stands for all the sites, their number on it.
        if (const int n = slot.building() && w.onSite() ? int(w.sites(side).size()) : 0; n > 1) drawQueueCount(r, {n});
    }
}

void Sidebar::drawSlotIcon(const SDL_FRect& rc, int frame, bool greyed, const game::QueueState& q, int house,
                           UiSkin::Bezel st) {
    const Sprite* bright = sprites_.get(frame, house);
    const Sprite* grey = sprites_.get(frame, house, true);
    if (compact_) {
        drawCompactSlot(rc, greyed ? grey : bright, q, st);
        return;
    }
    // The icon sits in a bezel: drop shadow / hover glow, the picture, then glass and steel rim.
    skin_.bezelUnder(rc, st);
    SDL_FRect in = skin_.bezelInner(rc);
    if (st == UiSkin::Bezel::Pressed) in.y += std::max(1.0f, std::round(skin_.k() * 0.5f));
    // Greyed exactly like the original sidebar (0x426e80 / Image__BlitTImage_4326B0); the building
    // or unit in production as the original clock wedge (bright from 12 o'clock up to progress).
    if (q.active && !q.ready && !greyed) skin_.clock(bright, grey, in, q.fraction);
    else skin_.sprite(greyed ? grey : bright, in);
    // A thin progress line along the bottom while it builds.
    if (q.active && !q.ready && !greyed) {
        const float h = std::max(2.0f, skin_.px(1.5f));
        const SDL_FRect pb{in.x, in.y + in.h - h, in.w, h};
        skin_.fill(pb, Colour{0, 0, 0, 170});
        const Colour a = skin_.accent();
        skin_.fill({pb.x, pb.y, std::round(pb.w * q.fraction), pb.h}, Colour{a.r, a.g, a.b, 255});
    }
    skin_.bezelOver(rc, st);
}

// Ready / Hold (Display__DrawNormalSideBarMenu): in the original pulsing green (r = b = 20 + t,
// g = 210 + t, t 0..40 per drawn frame), centred on a dark pill, the slot framed in the same colour.
void Sidebar::drawReadyText(const SDL_FRect& slot, bool ready) {
    const char* text = ready ? tr("READY") : tr("HOLD");
    if (compact_) {
        const auto ink = ready ? compact::kReady : compact::kAmber;
        const float h = skin_.lineH() + skin_.px(2);
        const SDL_FRect plate{slot.x, std::round(slot.y + (slot.h - h) * 0.5f), slot.w, h};
        skin_.fill(plate, {20, 16, 11, 236});
        compact::centre(skin_, plate, text, ink, skin_.ts());
        skin_.outline(slot, ink, std::max(1.0f, skin_.px(1)));
        return;
    }
    const SDL_FRect rc = skin_.bezelInner(slot);
    const int t = int(SDL_GetTicks() / 16 % 41);
    const Colour c{Uint8(20 + t), Uint8(210 + t), Uint8(20 + t), 255};
    const float one = std::max(1.0f, std::round(skin_.k() * 0.75f));
    skin_.outline(rc, c, one);
    const float ts = skin_.ts();
    const float tw = skin_.textW(text, ts, true), th = skin_.textH(ts);
    const SDL_FRect back{std::round(rc.x + (rc.w - tw) / 2 - skin_.px(4)), std::round(rc.y + rc.h * 0.36f - th / 2 - skin_.px(1)),
                         std::round(tw + skin_.px(8)), std::round(th + skin_.px(2))};
    skin_.fill(back, Colour{0, 0, 0, 170});
    skin_.label(text, back.x + skin_.px(4), back.y + skin_.px(1), c, ts, true);
}

// Not original (extended production queue, re/notes/economy.md §10): a badge at the icon's
// top-left with the queued count, or an infinity mark (a lemniscate).
void Sidebar::drawQueueCount(const SDL_FRect& slot, const game::AutoQueueState& st, bool right) {
    const SDL_FRect rc = compact_ ? slot : skin_.bezelInner(slot);
    const float ts = skin_.ts(), th = skin_.textH(ts);
    const std::string n = std::to_string(st.infinite ? st.repeats : st.count);
    const float digits = st.infinite && st.repeats <= 1 ? 0.f : skin_.textW(n, ts, true) + skin_.px(st.infinite ? 3 : 6);
    const float mark = st.infinite ? th * 1.7f : 0.f;
    const float bw = digits + mark, bh = th + skin_.px(1);
    const float x = right ? rc.x + rc.w - std::round(bw) - skin_.px(1) : rc.x + skin_.px(2);
    const SDL_FRect badge{x, rc.y + skin_.px(right ? 1 : 2), std::round(bw), std::round(bh)};
    if (compact_) {
        skin_.fill(badge, {19, 14, 10, 235});
        skin_.fill({badge.x, badge.y, std::max(1.0f, skin_.px(1)), badge.h}, compact::kAmber);
    } else {
        skin_.fill(badge, Colour{0, 0, 0, 190});
        skin_.outline(badge, UiSkin::kGold, std::max(1.0f, std::round(skin_.k() * 0.6f)));
    }
    if (digits > 0)
        skin_.label(n, badge.x + skin_.px(3), badge.y + skin_.px(0.5f), compact_ ? compact::kIvory : UiSkin::kGold, ts, true);
    if (!st.infinite) return;
    const float cx = badge.x + digits + mark / 2, cy = badge.y + bh / 2, a = mark * 0.38f;
    constexpr int kN = 48;
    SDL_FPoint pts[kN + 1];
    SDL_SetRenderDrawColor(skin_.renderer(), UiSkin::kGold.r, UiSkin::kGold.g, UiSkin::kGold.b, 255);
    for (float o : {-0.5f, 0.0f, 0.5f}) {
        for (int i = 0; i <= kN; ++i) {
            const float t = float(i) * 6.2831853f / kN, sn = std::sin(t), d = 1 + sn * sn;
            pts[i] = {cx + a * std::cos(t) / d, cy + o + a * 1.15f * sn * std::cos(t) / d};
        }
        SDL_RenderLines(skin_.renderer(), pts, kN + 1);
    }
}

void Sidebar::drawItem(const Item& it, const game::World& w, int side, bool hover) {
    const int behaviour = it.kind == Item::Unit ? w.rules().templates->bin.units[it.type].specialBehavior : 0;
    const auto icon = buildPortrait(sprites_.artPack(), w, side, it.iconFrame,
                                    it.kind == Item::Building || it.kind == Item::Upgrade, behaviour);
    const SDL_FRect& rc = it.rc;
    const SDL_FRect ir = compact_ ? rc : skin_.bezelInner(rc);
    const float ts = skin_.ts() * 0.92f;
    using B = UiSkin::Bezel;
    using S = UiSkin::State;
    const B bz = hover ? (pressed_ ? B::Pressed : B::Hot) : B::Normal;
    auto cornerText = [&](const std::string& s, bool right, bool bottom, Colour c) {
        if (compact_) {
            const float pad = skin_.px(2);
            const float width = right ? ir.w * 0.67f : it.kind == Item::Port ? ir.w * 0.61f : ir.w;
            const float sc = compact::fit(skin_, s, skin_.ts() * (bottom ? .91f : 1), width - 2 * pad);
            const float w = std::round(skin_.textW(s, sc, true)) + 2 * pad;
            const float h = skin_.textH(sc) + skin_.px(1);
            const float x = right ? ir.x + ir.w - w : ir.x;
            const float y = bottom ? ir.y + ir.h - h - std::max(3.0f, skin_.px(2)) : ir.y;
            const SDL_FRect r{x, y, w, h};
            if (!bottom) skin_.fill(r, {19, 14, 10, 224});
            compact::centre(skin_, r, s, bottom ? compact::kIvory : c, sc);
            return;
        }
        const float tw = skin_.textW(s, ts, true), th = skin_.textH(ts);
        const float x = right ? ir.x + ir.w - tw - skin_.px(2) : ir.x + skin_.px(2);
        const float y = bottom ? ir.y + ir.h - th - skin_.px(1) : ir.y + skin_.px(1);
        skin_.fill({std::round(x - skin_.px(2)), std::round(y), std::round(tw + skin_.px(4)), std::round(th)}, Colour{0, 0, 0, 140});
        skin_.label(s, x, y, c, ts, true);
    };
    switch (it.kind) {
    case Item::Header: {
        if (compact_) skin_.fill(rc, {23, 18, 15, 137});
        // Section title with house-colour rules either side.
        const char* title = tr(it.section == Section::Upgrades ? "UPGRADES" : it.section == Section::Starport ? "STARPORT" : "PALACE");
        const float sc = compact_ ? compact::fit(skin_, title, skin_.ts(), rc.w - skin_.px(16)) : skin_.ts();
        const float tw = skin_.textW(title, sc, true), cy = std::round(rc.y + rc.h / 2);
        const float tx = std::round(rc.x + (rc.w - tw) / 2);
        const Colour a = compact_ ? compact::accent(skin_) : skin_.accent();
        const float t = std::max(1.0f, std::round(skin_.k() * 0.6f));
        skin_.fill({rc.x + skin_.px(2), cy, tx - skin_.px(5) - rc.x - skin_.px(2), t}, Colour{a.r, a.g, a.b, 200});
        skin_.fill({tx + tw + skin_.px(5), cy, rc.x + rc.w - skin_.px(2) - (tx + tw + skin_.px(5)), t}, Colour{a.r, a.g, a.b, 200});
        skin_.label(title, tx, rc.y + (rc.h - skin_.textH(sc)) / 2, UiSkin::kGold, sc, true);
        return;
    }
    case Item::Purchase: {
        const bool ok = w.starportPickedTotal(side) > 0 && !w.starportBusy(side);
        const auto state = !ok ? S::Disabled : hover ? (pressed_ ? S::Pressed : S::Hot) : S::Normal;
        if (compact_) compact::button(skin_, rc, UiSkin::Icon::Starport, state, tr("PURCHASE"));
        else skin_.button(rc, UiSkin::Icon::Starport, state, tr("PURCHASE"));
        return;
    }
    case Item::Cancel: {
        const bool busy = w.starportBusy(side), picked = w.starportPickedTotal(side) > 0;
        std::string status = busy ? std::string(tr("FRIGATE ON ITS WAY")) : std::string(tr("ORDER")) + " $" + std::to_string(w.starportOrderValue(side));
        // "Starport order limit" (not original): with a limit other than the original 6, the units picked / the limit.
        if (!busy && w.starportOrderCap(side) != 6)
            status += "  " + std::to_string(w.starportPickedTotal(side)) + "/" + std::to_string(w.starportOrderCap(side));
        const SDL_FRect cr{rc.x + rc.w - skin_.px(46), rc.y, skin_.px(46), rc.h};
        const auto state = !picked ? S::Disabled : hover ? S::Hot : S::Normal;
        const auto ink = busy ? UiSkin::kWarn : UiSkin::kSand;
        if (compact_) {
            skin_.fill(rc, {23, 18, 15, 137});
            if (busy) {
                compact::centre(skin_, rc, status, ink, skin_.ts());
            } else {
                // A custom cap already makes the line longer. Keep its useful
                // numbers at normal size by dropping the redundant heading.
                if (skin_.textW(status, skin_.ts(), true) > cr.x - rc.x - skin_.px(2))
                    status.erase(0, std::string(tr("ORDER")).size() + 1);
                compact::centre(skin_, {rc.x, rc.y, cr.x - rc.x, rc.h}, status, ink, skin_.ts());
                compact::button(skin_, cr, UiSkin::Icon::None, state, tr("CANCEL"));
            }
        } else {
            skin_.label(status, rc.x + skin_.px(3), rc.y + (rc.h - skin_.lineH()) / 2, ink);
            skin_.button(cr, UiSkin::Icon::None, state, tr("CANCEL"));
        }
        return;
    }
    case Item::Building: {
        const game::QueueState bq = w.buildingQueue(side);
        game::QueueState q;
        if (bq.active && bq.type == it.type) q = bq;
        drawSlotIcon(rc, icon.frame, buildingIconGreyed(bq, it.type, extendedQueue || w.onSite()), q, icon.colour, bz);
        cornerText(std::to_string(it.cost), true, true, UiSkin::kGold);
        if (q.ready) drawReadyText(rc, true);
        else if (q.onHold) drawReadyText(rc, false);
        const int pending = w.buildingCountQueued(side, it.type);
        if (pending > 0) drawQueueCount(rc, {pending + int(q.active)});
        break;
    }
    case Item::Unit: {
        const int factory = it.factory != game::kNoIndex ? it.factory : w.selectedProducer(side, it.type);
        const auto queues = w.unitQueues(side);
        const game::QueueState* mine = nullptr;
        const bool busy = unitIconBusy(w, queues, it.type, &mine, factory);
        const bool special = specialBuildUnit(behaviour);
        const game::QueueState q = w.unitQueueFor(side, it.type, factory);
        drawSlotIcon(rc, icon.frame, busy && !mine && (!extendedQueue || special), q, icon.colour, bz);
        if (!special) cornerText(std::to_string(it.cost), true, true, UiSkin::kGold);
        if (q.active && q.ready) drawReadyText(rc, true);
        else if (q.active && q.onHold) drawReadyText(rc, false);
        const game::AutoQueueState st = w.autoQueueFor(side, it.type, factory);
        if (st.infinite || st.count > 1 || (extendedQueue && st.count == 1)) drawQueueCount(rc, st);
        break;
    }
    case Item::Upgrade: {
        const game::QueueState uq = w.upgradeQueue(side);
        game::QueueState q;
        if (uq.active && uq.type == it.type) q = uq;
        drawSlotIcon(rc, icon.frame, uq.active && uq.type != it.type, q, icon.colour, bz);
        cornerText(trf("LV %d>%d", it.level, it.level + 1), false, false, Colour{200, 255, 180, 255});
        cornerText(std::to_string(it.cost), true, true, UiSkin::kGold);
        if (q.onHold) drawReadyText(rc, false);
        break;
    }
    case Item::Port: {
        game::QueueState none;
        drawSlotIcon(rc, icon.frame, false, none, icon.colour, it.ordered ? B::Lit : !it.available ? B::Disabled : bz);
        if (!it.available) skin_.fill(ir, Colour{0, 0, 0, 140});
        if (it.ordered) cornerText("x" + std::to_string(it.ordered), true, false, UiSkin::kGood);
        cornerText(std::to_string(it.stock) + " " + tr("LEFT"), false, false, UiSkin::kSand);
        cornerText(std::to_string(it.cost), true, true, UiSkin::kGold);
        break;
    }
    }
}

void Sidebar::drawPower(const game::World& w, int side) {
    // The original's power bar (FUN_00425860): the bottom min(percent, 200) / 200 filled in red
    // (< 51 %), yellow (< 100 %) or green; here a modern meter with a tick at 100 %.
    const int pct = std::min(200, int(w.economy(side).powerPercent));
    const Colour c = pct < 51 ? Colour{230, 70, 50, 255} : pct < 100 ? Colour{240, 200, 60, 255} : Colour{90, 220, 90, 255};
    skin_.meter(power_, pct / 200.0f, c, 0.5f);
}

void Sidebar::drawTabs(const game::World& w, int side, float mouseX, float mouseY) {
    static const UiSkin::Icon kIcons[4] = {UiSkin::Icon::Buildings, UiSkin::Icon::Infantry, UiSkin::Icon::Vehicles,
                                           UiSkin::Icon::Special};
    const game::QueueState bq = w.buildingQueue(side);
    const auto queues = w.unitQueues(side);
    const auto& T = w.rules().templates->bin;
    const Tab right = lists_.atVehicles(infantryCount_, tab_ == Tab::Vehicles) ? Tab::Vehicles : Tab::Infantry;
    for (int i = 0; i < 4; ++i) {
        const Tab t = Tab(i);
        const bool empty = items(t, w, side).empty();
        const SDL_FRect rc = tabRc_[i];
        const bool sel = paired() ? (!empty && (t == Tab::Buildings || t == right))
                                  : t == tab_ && !(compact_ && section_ != Section::None);
        const bool hot = !sel && !empty && inRect(rc, mouseX, mouseY);
        // A segmented control with a separate indicator for the active tab.
        using S = UiSkin::State;
        const auto state = sel ? S::Lit : empty ? S::Disabled : hot ? S::Hot : S::Normal;
        if (compact_) compact::button(skin_, rc, kIcons[i], state, {}, true);
        else skin_.button(rc, kIcons[i], state);
        // Progress line of the tab's running production and a badge with the ready count.
        int ready = 0;
        float progress = -1;
        if (t == Tab::Buildings && bq.active) {
            if (bq.ready) ++ready;
            else progress = bq.fraction;
        }
        if (t == Tab::Infantry || t == Tab::Vehicles || t == Tab::Special) {
            for (const auto& q : queues) {
                if (q.factory != w.selectedProducer(side, q.type)) continue;
                const auto& ut = T.units[q.type];
                const bool sp = specialBuildUnit(ut.specialBehavior);
                const Tab qt = sp ? Tab::Special : ut.isInfantry ? Tab::Infantry : Tab::Vehicles;
                if (qt != t) continue;
                if (sp && q.ready) ++ready;
                else if (!q.ready && progress < 0) progress = q.fraction;
            }
        }
        if (t == Tab::Special) {
            const game::QueueState uq = w.upgradeQueue(side);
            if (uq.active && !uq.onHold && progress < 0) progress = uq.fraction;
        }
        if (progress >= 0) {
            const float h = std::max(2.0f, skin_.px(1.5f));
            const SDL_FRect pb = compact_ ? SDL_FRect{rc.x, rc.y + rc.h - h, rc.w, h}
                                          : SDL_FRect{rc.x + skin_.px(4), rc.y + rc.h - h - skin_.px(2), rc.w - skin_.px(8), h};
            skin_.fill(pb, Colour{0, 0, 0, 200});
            const Colour a = compact_ ? compact::kAmber : skin_.accent();
            skin_.fill({pb.x, pb.y, std::round(pb.w * progress), pb.h}, a);
        }
        if (ready > 0) {
            const std::string n = std::to_string(ready);
            const float ts = skin_.ts() * 0.9f, th = skin_.textH(ts);
            const float bw = std::max(th, skin_.textW(n, ts, true) + skin_.px(4));
            const SDL_FRect b{std::round(rc.x + rc.w - bw + skin_.px(2)), std::round(rc.y - skin_.px(3)), std::round(bw), std::round(th)};
            if (compact_) {
                skin_.fill({b.x - 1, b.y - 1, b.w + 2, b.h + 2}, compact::kInk);
                skin_.fill(b, {17, 74, 62, 255});
                compact::centre(skin_, b, n, compact::kReady, ts);
                continue;
            }
            const int pulse = int(SDL_GetTicks() / 16 % 41);
            skin_.fill({b.x - 1, b.y - 1, b.w + 2, b.h + 2}, Colour{10, 30, 6, 255});
            skin_.fill(b, Colour{Uint8(30 + pulse), Uint8(170 + pulse), Uint8(30 + pulse), 255});
            skin_.label(n, b.x + (b.w - skin_.textW(n, ts, true)) / 2, b.y, Colour{255, 255, 255, 255}, ts, true);
        }
    }
}

SDL_FRect Sidebar::arrowRect(int i) const {
    if (paired()) {
        const float gap = skin_.px(2);
        const float w = std::floor((tray_.w - 3 * gap) / 4);
        const float center = std::round(tray_.x + tray_.w / 2);
        const float x = i < 2 ? tray_.x : center + std::ceil(gap / 2);
        return {x + (i % 2) * (w + gap), footer_.y + gap, w, footer_.h - gap};
    }
    if (compact_) {
        const float w = skin_.px(28);
        return {i == 0 ? tray_.x : tray_.x + tray_.w - w, footer_.y + skin_.px(2), w, footer_.h - skin_.px(2)};
    }
    const float w = std::floor((tray_.w - skin_.px(4)) / 2);
    return {std::round(tray_.x + i * (w + skin_.px(4))), footer_.y + skin_.px(3), w, footer_.h - skin_.px(6)};
}

void Sidebar::drawFooter(float mouseX, float mouseY) {
    const int hot = arrowAt(mouseX, mouseY);
    const float maxS = maxScroll();
    const float s = scroll_[int(tab_)];
    using S = UiSkin::State;
    for (int i = 0; i < (paired() ? 4 : 2); ++i) {
        const bool up = i % 2 == 0;
        const int col = i / 2;
        if (paired() && !lists_.limit[col]) continue;
        const bool can = paired() ? (up ? lists_.first(col) > 0 : lists_.first(col) < lists_.limit[col])
                                  : (up ? s > 0 : s < maxS - 0.5f);
        const auto icon = up ? UiSkin::Icon::Up : UiSkin::Icon::Down;
        const auto state = !can ? S::Disabled : pressedArrow_ == i ? S::Pressed : hot == i ? S::Hot : S::Normal;
        if (compact_) compact::button(skin_, arrowRect(i), icon, state);
        else skin_.button(arrowRect(i), icon, state);
    }
    if (compact_ && !paired() && maxS > 0) {
        const float gap = skin_.px(33);
        const float w = tray_.w - 2 * gap;
        const float h = std::max(2.0f, skin_.px(2));
        const float y = std::round(footer_.y + (footer_.h - h) / 2);
        skin_.fill({tray_.x + gap, y, w, h}, compact::kLine);
        const float thumb = std::max(skin_.px(6), std::round(w * tray_.h / contentH_));
        skin_.fill({tray_.x + gap + std::round((w - thumb) * s / maxS), y, thumb, h}, compact::accent(skin_));
    }
}

int Sidebar::arrowAt(float x, float y) const {
    if (footer_.h <= 0) return -1;
    for (int i = 0; i < (paired() ? 4 : 2); ++i)
        if ((!paired() || lists_.limit[i / 2]) && inRect(arrowRect(i), x, y)) return i;
    return -1;
}

void Sidebar::draw(const SDL_FRect& area, const game::World& w, int side, float mouseX, float mouseY, bool compact, bool field,
                   bool columns) {
    field_ = compact && field;
    columns_ = compact && !field_ && columns;
    split_ = false;
    if (!field_) drawer_ = false;
    area_ = area;
    compact_ = compact;
    const float k = skin_.k();
    power_ = {};
    footer_ = {};
    if (!compact_) {
        footer_ = SDL_FRect{area.x, area.y + area.h - skin_.px(26), area.w, skin_.px(26)};
        const float h = std::max(1.0f, std::round(k * 0.6f));
        skin_.fill({area.x + skin_.px(6), area.y, area.w - skin_.px(12), h}, Colour{0, 0, 0, 140});
        skin_.fill({area.x + skin_.px(6), area.y + h, area.w - skin_.px(12), 1}, Colour{255, 240, 210, 30});
        power_ = SDL_FRect{area.x + skin_.px(4), area.y + skin_.px(4), skin_.px(7), footer_.y - skin_.px(2) - (area.y + skin_.px(4))};
        drawPower(w, side);
    }

    // Field orders has no tabs. Only the two explicit service requests can
    // open a drawer. When shut it ends at the radar block, with no hit area
    // below it. The gamepad's full panel and the normal sidebar are separate.
    auto clearDrawer = [&] {
        drawer_ = false;
        laid_.clear();
        tray_ = {};
        rowPitch_ = contentH_ = 0;
        area_.h = 0;
    };
    strip_.slots.clear();
    if (field_) {
        for (auto& r : tabRc_) r = {};
        if (!drawer_ || section_ == Section::None) return clearDrawer();
    }

    // Tabs: pick the first tab with something in it when the current one is empty.
    if (!field_ && items(tab_, w, side).empty()) {
        for (int i = 0; i < 4; ++i)
            if (!items(Tab(i), w, side).empty()) { tab_ = Tab(i); break; }
    }
    if (tab_ != Tab::Special) section_ = Section::None;
    const float tabsX = area.x + skin_.px(compact_ ? 4 : 15);
    const float tabsW = compact_ ? area.w - 2 * skin_.px(4) : skin_.px(141);
    const float tabGap = skin_.px(2);
    const float tabW = std::floor((tabsW - 3 * tabGap) / 4);
    for (int i = 0; !field_ && i < 4; ++i)
        tabRc_[i] = SDL_FRect{std::round(tabsX + i * (tabW + tabGap)), area.y + skin_.px(compact_ ? 0 : 5), tabW, skin_.px(22)};
    if (compact_) {
        tray_ = {tabsX, area.y + skin_.px(field_ ? 1 : 25), tabsW, 0};
    } else {
        tray_ = SDL_FRect{tabsX, area.y + skin_.px(31), tabsW, footer_.y - skin_.px(2) - (area.y + skin_.px(31))};
        skin_.well(tray_);
    }

    // Measure both layouts against the same ordered list, including wide rows.
    const bool production = columns_ && tab_ != Tab::Special;
    laid_ = items(production ? Tab::Buildings : tab_, w, side);
    const int buildingRows = int(laid_.size());
    if (production) {
        for (auto tab : {Tab::Infantry, Tab::Vehicles}) {
            const auto group = items(tab, w, side);
            if (tab == Tab::Infantry) infantryCount_ = int(group.size());
            laid_.insert(laid_.end(), group.begin(), group.end());
        }
    }
    // The compact shortcuts show just the requested section. A click on
    // Special reopens the full list. The gamepad ring still uses items().
    if (compact_ && section_ != Section::None) {
        auto first = std::find_if(laid_.begin(), laid_.end(), [&](const Item& it) {
            return it.kind == Item::Header && it.section == section_;
        });
        if (first == laid_.end()) {
            if (field_) return clearDrawer();
            section_ = Section::None;
        } else {
            auto last = std::find_if(first + 1, laid_.end(), [](const Item& it) { return it.kind == Item::Header; });
            laid_.erase(last, laid_.end());
            laid_.erase(laid_.begin(), first);
        }
    }
    const float pad = compact_ ? 0 : skin_.px(4), gap = skin_.px(compact_ ? 2 : 3);
    SDL_FRect inner{tray_.x + pad, tray_.y + pad, tray_.w - 2 * pad, tray_.h - 2 * pad};
    const auto grid = CompactHud::productionGrid(buildingRows, int(laid_.size()) - buildingRows, int(inner.w), int(gap));
    split_ = production && grid.split;
    const int across = production ? grid.across :
                       compact_ ? CompactHud::gridColumns(int(inner.w), int(gap), tab_ == Tab::Special) : 2;
    const float cellW = std::floor((inner.w - gap * (across - 1)) / across), cellH = std::round(cellW * 47 / 60);
    rowPitch_ = cellH + gap;
    float y = 0;
    int col = 0;
    int rows[2]{};
    float jumpY = -1;
    for (auto& it : laid_) {
        if (paired()) {
            const int c = it.kind == Item::Building ? 0 : 1;
            it.rc = {inner.x + c * (cellW + gap), rows[c] * rowPitch_, cellW, cellH};
            y = std::max(y, ++rows[c] * rowPitch_);
            continue;
        }
        const bool wide = it.kind == Item::Header || it.kind == Item::Purchase || it.kind == Item::Cancel;
        if (wide) {
            if (col) { y += rowPitch_; col = 0; }
            const float h = it.kind == Item::Header ? skin_.px(16) : it.kind == Item::Purchase ? skin_.px(22) : skin_.px(16);
            if (it.kind == Item::Header && it.section == section_ && jumpY < 0) jumpY = y;
            it.rc = {inner.x, y, inner.w, h};
            y += h + gap;
            continue;
        }
        it.rc = {inner.x + col * (cellW + gap), y, cellW, cellH};
        if (++col == across) { col = 0; y += rowPitch_; }
    }
    if (col) y += rowPitch_;
    contentH_ = y;
    if (compact_) {
        const float bottom = skin_.px(4);
        contentH_ = laid_.empty() ? skin_.px(18) : y - gap;
        const auto fit = CompactHud{k}.tray(int(area.y + area.h - inner.y - bottom), int(contentH_),
                                            int(rowPitch_), int(gap), tab_ != Tab::Special);
        inner.h = tray_.h = float(fit.visible);
        footer_ = {inner.x, inner.y + inner.h, inner.w, float(fit.footer)};
        area_.h = footer_.y + footer_.h + bottom - area.y;
        if (production) {
            const int visible = std::max(1, int((inner.h + gap) / rowPitch_));
            const int jumpRow = grid.originRow(columnJump_ == 2 ? infantryCount_ : 0);
            if (paired()) {
                lists_.layout(buildingRows, rows[1], visible);
                if (columnJump_ >= 0) lists_.jump(columnJump_ == 0 ? 0 : 1, jumpRow);
            } else if (columnJump_ >= 0) {
                scroll_[int(tab_)] = jumpRow * rowPitch_;
            }
            const auto q = w.buildingQueue(side);
            const int ready = q.ready ? q.type : -1;
            // Reveal the new placement once. A player can still scroll it
            // away and use the Buildings button to bring it back.
            if (ready >= 0 && (ready != lastReady_ || columnJump_ == 0)) {
                for (int i = 0; i < buildingRows; ++i) {
                    if (laid_[i].type != ready) continue;
                    const int row = grid.originRow(i);
                    if (paired()) lists_.reveal(0, row);
                    else {
                        auto& scroll = scroll_[int(tab_)];
                        scroll = std::clamp(scroll, (row - visible + 1) * rowPitch_, row * rowPitch_);
                    }
                    break;
                }
            }
            lastReady_ = ready;
        }
        columnJump_ = -1;
        compact::backing(skin_, area_);
        skin_.fill({area_.x, area_.y + area_.h - 1, area_.w, 1}, compact::kLine);
    }
    if (!field_) drawTabs(w, side, mouseX, mouseY);
    const int t = int(tab_);
    if (jumpPending_ && jumpY >= 0) scroll_[t] = jumpY;
    jumpPending_ = false;
    scrollBy(0);  // clamp
    const float s = scroll_[t];
    // Clip to the tray (bezel shadows may spill into its padding).
    const int inset = compact_ ? 0 : 1;
    const SDL_Rect clip{int(tray_.x) + inset, int(tray_.y) + inset, int(std::ceil(tray_.w)) - 2 * inset,
                        int(std::ceil(tray_.h)) - 2 * inset};
    SDL_SetRenderClipRect(skin_.renderer(), &clip);
    if (paired()) {
        const float divider = inner.x + cellW + std::floor(gap / 2);
        skin_.fill({divider, inner.y, 1, inner.h}, compact::kLine);
    }
    // Empty slots below the list fill the tray.
    if (!compact_ && (tab_ != Tab::Special || laid_.empty())) {
        const int rows = int(std::ceil((inner.h + s) / rowPitch_));
        const int used = int(laid_.size());
        for (int i = used; i < rows * 2; ++i) {
            const SDL_FRect rc{inner.x + (i % 2) * (cellW + gap), inner.y + (i / 2) * rowPitch_ - s, cellW, cellH};
            skin_.bezelUnder(rc, UiSkin::Bezel::Empty);
            skin_.bezelOver(rc, UiSkin::Bezel::Empty);
        }
    }
    for (auto& it : laid_) {
        const float offset = paired() ? lists_.first(it.kind == Item::Building ? 0 : 1) * rowPitch_ : s;
        it.rc.y += inner.y - offset;
        if (it.rc.y + it.rc.h < inner.y || it.rc.y > inner.y + inner.h) continue;
        const bool hover = it.kind != Item::Header && it.kind != Item::Cancel && inRect(it.rc, mouseX, mouseY) &&
                           inRect(inner, mouseX, mouseY);
        drawItem(it, w, side, hover || (it.kind == Item::Cancel && inRect({it.rc.x + it.rc.w - skin_.px(46), it.rc.y, skin_.px(46), it.rc.h}, mouseX, mouseY)));
    }
    if (compact_ && laid_.empty()) {
        compact::centre(skin_, inner, tr("NOTHING TO BUILD"), UiSkin::kDim, skin_.ts());
    } else if (laid_.empty()) {
        const char* msg = tr("NOTHING TO BUILD");
        const float tw = skin_.textW(msg), tx = inner.x + (inner.w - tw) / 2, ty = inner.y + rowPitch_ / 2 - skin_.lineH() / 2;
        skin_.fill({std::round(tx - skin_.px(4)), std::round(ty - skin_.px(2)), std::round(tw + skin_.px(8)),
                    std::round(skin_.lineH() + skin_.px(4))}, Colour{6, 5, 4, 220});
        skin_.label(msg, tx, ty, UiSkin::kDim);
    }
    SDL_SetRenderClipRect(skin_.renderer(), nullptr);
    // Scroll hint: a soft shadow at the tray edge that has more content beyond it.
    if (!compact_ && s > 0) for (int i = 0; i < 4; ++i) skin_.fill({inner.x, inner.y + i * k, inner.w, k}, Colour{0, 0, 0, Uint8(120 - 30 * i)});
    if (!compact_ && s + inner.h < contentH_ - 1)
        for (int i = 0; i < 4; ++i) skin_.fill({inner.x, inner.y + inner.h - (i + 1) * k, inner.w, k}, Colour{0, 0, 0, Uint8(120 - 30 * i)});
    if (footer_.h > 0) drawFooter(mouseX, mouseY);
}

std::vector<Sidebar::NavRect> Sidebar::navRects() const {
    std::vector<NavRect> v;
    for (int i = 0; i < 4; ++i)
        if (tabRc_[i].w > 0) v.push_back({tabRc_[i], 1});
    const float top = tray_.y + skin_.px(2), bottom = tray_.y + tray_.h - skin_.px(2);
    for (const auto& it : laid_) {
        if (it.kind == Item::Header) continue;
        const float cy = it.rc.y + it.rc.h / 2;
        if (cy < top || cy > bottom) continue;  // scrolled out of the tray
        SDL_FRect r = it.rc;
        if (it.kind == Item::Cancel) r = {it.rc.x + it.rc.w - skin_.px(46), it.rc.y, skin_.px(46), it.rc.h};
        v.push_back({r, 0});
    }
    return v;
}

SidebarAction Sidebar::selectTab(int i, const game::World& w, int side) {
    if (!tabUsable(i, w, side)) return {};
    if (field_) return {};
    if (columns_ && Tab(i) != Tab::Special) columnJump_ = i;
    if (Tab(i) == tab_) {
        if (compact_ && section_ != Section::None) {
            section_ = Section::None;
            scroll_[i] = 0;
        }
        return {};
    }
    const bool leaving = tab_ == Tab::Special && w.starportPickedTotal(side) > 0;
    tab_ = Tab(i);
    section_ = Section::None;
    return leaving ? SidebarAction{SidebarAction::StarportCancel} : SidebarAction{};
}

// --- input ---

// One item's click rule (click() and the gamepad's build ring).
SidebarAction Sidebar::itemAction(const Item& it, int button, const game::World& w, int side, bool onCancel) const {
    const bool picked = w.starportPickedTotal(side) > 0;
    switch (it.kind) {
    case Item::Header: return {};
    case Item::Purchase:
        if (button == SDL_BUTTON_LEFT && picked && !w.starportBusy(side)) return {SidebarAction::StarportPurchase};
        return {};
    case Item::Cancel:
        if (onCancel && picked) return {SidebarAction::StarportCancel};
        return {};
    case Item::Port:
        if (w.starportBusy(side)) return {};
        return {button == SDL_BUTTON_RIGHT ? SidebarAction::StarportUnpick : SidebarAction::StarportPick, it.type};
    case Item::Upgrade: {
        // Original page: left = GenerateUpgradePickOrder (starts it, or resumes it from hold),
        // right = GenerateUpgradeCancelOrder for that type (hold, then cancel).
        const game::QueueState uq = w.upgradeQueue(side);
        if (button == SDL_BUTTON_RIGHT)
            return uq.active && uq.type == it.type ? SidebarAction{SidebarAction::CancelUpgrade, it.type} : SidebarAction{};
        if (uq.active && uq.type != it.type) return {};
        return {SidebarAction::Upgrade, it.group};
    }
    case Item::Building: {
        const auto q = w.buildingQueue(side);
        const bool mine = q.active && q.type == it.type;
        if (button == SDL_BUTTON_RIGHT)
            return mine || w.buildingCountQueued(side, it.type) ? SidebarAction{SidebarAction::CancelBuilding, it.type} : SidebarAction{};
        if ((mine && q.ready) || w.onSite()) return {SidebarAction::BeginPlacement, it.type};
        return {SidebarAction::BuildBuilding, it.type};
    }
    case Item::Unit: {
        // Palace weapons / air strike are built automatically and launched when ready.
        const int beh = w.rules().templates->bin.units[it.type].specialBehavior;
        if (launchable(beh)) {
            if (button == SDL_BUTTON_RIGHT || !w.unitQueueFor(side, it.type, w.selectedProducer(side, it.type)).ready) return {};
            if (game::palacePowerTargets(beh)) return {SidebarAction::TargetWeapon, beh};
            return {SidebarAction::SpecialWeapon, beh};
        }
        if (button == SDL_BUTTON_RIGHT) return {SidebarAction::CancelUnit, it.type};
        return {SidebarAction::BuildUnit, it.type};
    }
    }
    return {};
}

SidebarAction Sidebar::click(float x, float y, int button, const game::World& w, int side) {
    if (!contains(x, y)) return {};
    if (const auto* slot = strip_.hit(x, y)) {
        if (!slot->valid(w, side) || (button != SDL_BUTTON_LEFT && button != SDL_BUTTON_RIGHT)) return {};
        Item it;
        it.kind = slot->building() ? Item::Building : Item::Unit;
        it.type = slot->type;
        return itemAction(it, button, w, side, false);
    }
    if (button == SDL_BUTTON_LEFT)
        for (int i = 0; i < 4; ++i)
            if (inRect(tabRc_[i], x, y)) return selectTab(i, w, side);
    if (const int a = arrowAt(x, y); a >= 0) {
        pressedArrow_ = a;
        if (paired()) lists_.move(a / 2, float(kArrowDir[a % 2] * (button == SDL_BUTTON_RIGHT ? lists_.rows : 1)));
        else scrollBy(kArrowDir[a] * rowPitch_ * (button == SDL_BUTTON_RIGHT ? 3 : 1));  // right: a page
        return {};
    }
    if (!inRect(tray_, x, y)) return {};
    for (const auto& it : laid_) {
        if (!inRect(it.rc, x, y)) continue;
        pressed_ = button == SDL_BUTTON_LEFT;
        return itemAction(it, button, w, side, it.kind == Item::Cancel && x >= it.rc.x + it.rc.w - skin_.px(46));
    }
    return {};
}

// --- the gamepad's build ring (platform/gamepad.hpp) ---

Sidebar::Item Sidebar::fromRing(const BuildRingItem& r) {
    Item it;
    it.kind = r.kind == BuildRingItem::Building  ? Item::Building
              : r.kind == BuildRingItem::Upgrade ? Item::Upgrade
              : r.kind == BuildRingItem::Port    ? Item::Port
                                                 : Item::Unit;
    it.type = r.type;
    it.group = r.group;
    it.iconFrame = r.iconFrame;
    it.cost = r.cost;
    it.level = r.level;
    it.stock = r.stock;
    it.ordered = r.ordered;
    it.available = r.available;
    it.factory = r.factory;
    return it;
}

std::vector<BuildRingItem> Sidebar::ringItems(BuildRingPage p, const game::World& w, int side) const {
    std::vector<Item> src;
    switch (p) {
    case BuildRingPage::Units:
        src = items(Tab::Infantry, w, side);
        for (const Item& it : items(Tab::Vehicles, w, side)) src.push_back(it);
        break;
    case BuildRingPage::Buildings: src = items(Tab::Buildings, w, side); break;
    case BuildRingPage::Special:
    case BuildRingPage::Starport: {
        Section sec = Section::None;
        for (const Item& it : items(Tab::Special, w, side)) {
            if (it.kind == Item::Header) sec = it.section;
            else if ((sec == Section::Starport) == (p == BuildRingPage::Starport)) src.push_back(it);
        }
        break;
    }
    default: break;
    }
    std::vector<BuildRingItem> out;
    for (const Item& it : src) {
        BuildRingItem r;
        switch (it.kind) {
        case Item::Building: r.kind = BuildRingItem::Building; break;
        case Item::Unit: r.kind = BuildRingItem::Unit; break;
        case Item::Upgrade: r.kind = BuildRingItem::Upgrade; break;
        case Item::Port: r.kind = BuildRingItem::Port; break;
        default: continue;  // (headers, the PURCHASE / CANCEL rows: the ring has its own buttons)
        }
        r.type = it.type;
        r.group = it.group;
        r.iconFrame = it.iconFrame;
        r.cost = it.cost;
        r.level = it.level;
        r.stock = it.stock;
        r.ordered = it.ordered;
        r.available = it.available;
        out.push_back(r);
    }
    return out;
}

SidebarAction Sidebar::ringClick(const BuildRingItem& it, int button, const game::World& w, int side) const {
    return itemAction(fromRing(it), button, w, side, false);
}

SidebarAction Sidebar::ringPurchase(const game::World& w, int side) const {
    Item p;
    p.kind = Item::Purchase;
    return itemAction(p, SDL_BUTTON_LEFT, w, side, false);
}

void Sidebar::drawProducerPortrait(SDL_FRect rc, const game::World& w, int side, int type, int icon, bool building, Uint8 opacity) {
    const auto& t = w.rules().templates->bin;
    const auto art = buildPortrait(sprites_.artPack(), w, side, icon, building,
                                   building ? t.buildings[type].specialBehavior : t.units[type].specialBehavior);
    skin_.sprite(sprites_.get(art.frame, art.colour), rc, opacity);
}

void Sidebar::drawUnitPortrait(const SDL_FRect& rc, const BuildRingItem& it, const game::World& w, int side) {
    const auto icon = buildPortrait(sprites_.artPack(), w, side, it.iconFrame, false,
                                    w.rules().templates->bin.units[it.type].specialBehavior);
    skin_.sprite(sprites_.get(icon.frame, icon.colour), rc);
}

void Sidebar::drawRingIcon(const SDL_FRect& rc, const BuildRingItem& r, const game::World& w, int side, bool hot, bool compact) {
    Item it = fromRing(r);
    it.rc = rc;
    const bool wasPressed = pressed_, wasCompact = compact_;
    compact_ = compact;  // the gamepad ring keeps its own presentation
    pressed_ = false;
    drawItem(it, w, side, hot);
    pressed_ = wasPressed;
    compact_ = wasCompact;
}

// --- names and tooltips ---

// The names the original's tooltips show (FUN_0044b5c0): Text.UIB entry of the template's group
// name (_UnitGroupTextIds / _BuildingGroupTextIds, GetTextID is case-insensitive).
std::string unitDisplayName(const game::World& w, const formats::StringTable* strings, int type) {
    if (type >= 0 && type == w.imperialGuardType())
        return formats::lang::toCodepage(tr("Imperial Guard tank"), formats::lang::activeCodepage());
    const auto& T = *w.rules().templates;
    if (strings)
        if (const std::string* t = strings->findNoCase(T.bin.unitGroupNames[T.bin.units[type].unitGroup])) return *t;
    return titleCase(T.unitName(type));
}

std::string buildingDisplayName(const game::World& w, const formats::StringTable* strings, int type) {
    const auto& T = *w.rules().templates;
    if (strings)
        if (const std::string* t = strings->findNoCase(T.bin.buildingGroupNames[T.bin.buildings[type].buildingGroup]))
            return *t;
    return titleCase(T.buildingName(type));
}

// The panel's TrueType font takes UTF-8: the Text.UIB names converted from the text code page.
std::string Sidebar::buildCostLine(const game::World& w, int side, int type, bool building, int cost) const {
    const auto& t = w.rules().templates->bin;
    if (type < 0 || type >= (building ? t.buildingCount : t.unitCount)) return {};
    if (!building && specialBuildUnit(t.units[type].specialBehavior)) return {};
    std::string line = "$" + std::to_string(cost);
    const int ticks = w.buildDurationTicks(side, type, building);
    if (ticks > 0 && buildTicksPerSecond > 0) line += "   " + trf("%d s", 1 + (ticks - 1) / buildTicksPerSecond);
    if (building) {
        const auto net = -std::int64_t(t.buildings[type].powerConsumption);
        line += "   ";
        line += tr("Power");
        line += net > 0 ? " +" : " ";
        line += std::to_string(net);
    }
    return line;
}

std::string Sidebar::unitName(const game::World& w, int type) const {
    if (type >= 0 && type == w.imperialGuardType()) return tr("Imperial Guard tank");
    if (w.rules().templates->bin.units[type].specialBehavior == game::behaviour::kSardaukarDrop) return tr("Sardaukar drop");
    return formats::lang::toUtf8(unitDisplayName(w, strings_, type), formats::lang::activeCodepage());
}
std::string Sidebar::buildingName(const game::World& w, int type) const {
    return formats::lang::toUtf8(buildingDisplayName(w, strings_, type), formats::lang::activeCodepage());
}

// The right panel and on-map menu dispatch the same BuildInput. Use the
// live Extended rule here. Independent selects the producer, not the gesture.
void Sidebar::productionHints(std::vector<UiSkin::TipLine>& lines, const game::World& w, int side, int type, bool building,
                              bool deviceMenu) const {
    const Colour hint{212, 199, 175, 255}, good = UiSkin::kGood;
#if defined(SDL_PLATFORM_MACOS)
    constexpr auto repeatKey = "Option";
    auto removeOne = [] { return tr("Cmd+right-click removes one"); };
#else
    constexpr auto repeatKey = "Alt";
    auto removeOne = [] { return tr("Ctrl+right-click removes one"); };
#endif
    if (!building) {
        if (!extendedQueue) {
            lines.push_back({tr("Left: build   Right: hold / cancel"), hint});
        } else if (!deviceMenu) {
            lines.push_back({tr("Click +1    Shift+click +10"), hint});
            lines.push_back({trf("%s+click adds to the infinite cycle", repeatKey), UiSkin::kGold});
#if !defined(SDL_PLATFORM_MACOS)
            lines.push_back({tr("Or use Ctrl+Shift+click"), hint});
#endif
            lines.push_back({tr("Right-click cancels this type"), hint});
            lines.push_back({removeOne(), hint});
        }
        return;
    }
    const auto q = w.buildingQueue(side);
    const int pending = w.buildingCountQueued(side, type);
    const bool mine = q.active && q.type == type;
    if (w.onSite()) {  // "Construction: On site"
        if (mine) lines.push_back({trf("Building %d%%", int(q.fraction * 100)), good});
        if (pending > 0) lines.push_back({trf("%d waiting to be built", pending), hint});
        lines.push_back({tr(w.isWallType(type) ? "Left: draw a wall on the map" : "Left: place it on the map, it is built there"), hint});
        if (mine || pending > 0) lines.push_back({tr("Right: cancel the last one, money back"), hint});
        return;
    }
    if (mine && pending == 0) {
        if (q.ready) lines.push_back({tr("Ready - left click, then place it"), good});
        else if (q.onHold) lines.push_back({tr("On hold - left: resume, right: cancel"), hint});
        else lines.push_back({trf("Building %d%%   Right: hold", int(q.fraction * 100)), hint});
    } else if (mine && q.ready) lines.push_back({tr("Ready - left click, then place it"), good});
    else if (mine && q.onHold) lines.push_back({tr("Click to resume"), hint});
    else if (mine) lines.push_back({trf("Building %d%%", int(q.fraction * 100)), good});
    else if (!extendedQueue) lines.push_back({tr("Left: build"), hint});
    if (extendedQueue && !(mine && (q.ready || q.onHold))) lines.push_back({tr("Click +1    Shift+click +10"), hint});
    if (pending > 0) {
        if (deviceMenu) lines.push_back({trf("%d waiting. Right-click removes one", pending), hint});
        else {
            lines.push_back({trf("%d waiting. Right-click clears these", pending), hint});
            lines.push_back({removeOne(), hint});
        }
    }
}

void Sidebar::drawTooltip(float x, float y, const game::World& w, int side, float maxX, float maxY, bool deviceMenu) {
    if (!contains(x, y)) return;
    const Colour gold = UiSkin::kGold, hint{170, 155, 125, 255}, good = UiSkin::kGood;
    std::vector<UiSkin::TipLine> lines;
    for (int i = 0; i < 4 && lines.empty(); ++i) {
        if (!inRect(tabRc_[i], x, y)) continue;
        const int n = int(items(Tab(i), w, side).size());
        lines.push_back({tr(kTabNames[i]), gold});
        const bool jump = columns_ && Tab(i) != Tab::Special;
        lines.push_back({!n ? tr("Nothing to build here yet") :
                         jump ? tr("Jump to this section") : tr("Click to show this tab"), hint});
    }
    if (lines.empty() && inRect(power_, x, y)) {
        const auto eco = w.economy(side);
        lines = {{std::string(tr("Power")) + " " + std::to_string(eco.powerPercent) + "%", gold},
                 {std::string(tr("Output")) + " " + std::to_string(eco.powerOutput) + "   " + tr("Demand") + " " + std::to_string(eco.powerDemand), hint}};
    }
    if (lines.empty() && arrowAt(x, y) >= 0) lines = {{tr("Scroll"), gold}, {tr("Right click: a page"), hint}};
    const auto* slot = strip_.hit(x, y);
    if (lines.empty() && (slot || inRect(tray_, x, y))) {
        Item shortcut;
        const Item* hit = nullptr;
        if (slot && slot->valid(w, side)) {
            shortcut.type = slot->type;
            shortcut.kind = slot->building() ? Item::Building : Item::Unit;
            shortcut.cost = slot->progress(w, side).cost;
            hit = &shortcut;
        }
        for (const auto& it : laid_)
            if (inRect(it.rc, x, y)) hit = &it;
        if (!hit) return;
        const Item& it = *hit;
        switch (it.kind) {
        case Item::Header:
            if (it.section == Section::Upgrades) lines = {{tr("Building upgrades"), gold}, {tr("Upgrades unlock new units and structures"), hint}};
            else if (it.section == Section::Starport) lines = {{tr("Starport"), gold}, {tr("Order units at today's prices (CHOAM)"), hint}};
            else lines = {{tr("PALACE"), gold}, {tr("Special weapons, launched when charged"), hint}};
            break;
        case Item::Purchase: lines = {{tr("Purchase"), gold}, {tr("Pay and send the frigate with the picks"), hint}}; break;
        case Item::Cancel: lines = {{tr("Cancel"), gold}, {tr("Drop all picks"), hint}}; break;
        case Item::Upgrade: {
            const game::QueueState uq = w.upgradeQueue(side);
            const std::string name = buildingName(w, it.type);  // already UTF-8
            lines.push_back({trf("Upgrade %s", name.c_str()), gold});
            lines.push_back({trf("Level %d to %d", it.level, it.level + 1) + "   $" + std::to_string(it.cost), gold});
            if (uq.active && uq.type == it.type) {
                lines.push_back({uq.onHold ? tr("On hold") : trf("Upgrading %d%%", int(uq.fraction * 100)), good});
                lines.push_back({uq.onHold ? tr("Left: resume   Right: cancel") : tr("Right: hold"), hint});
            } else if (uq.active) {
                lines.push_back({tr("Another upgrade is running"), hint});
            } else {
                lines.push_back({tr("Left: upgrade"), hint});
            }
            break;
        }
        case Item::Port:
            lines.push_back({unitName(w, it.type), gold});
            lines.push_back({"$" + std::to_string(it.cost) + "   " + trf("%d in stock", it.stock), gold});
            if (w.imperialPerks(side)) lines.push_back({guildFavourLine(), hint});
            lines.push_back({tr("Left: pick   Right: unpick"), hint});
            break;
        case Item::Building: {
            lines.push_back({buildingName(w, it.type), gold});
            lines.push_back({buildCostLine(w, side, it.type, true, it.cost), gold});
            imperialPerkLines(w, side, it.type, lines);
            productionHints(lines, w, side, it.type, true, deviceMenu);
            break;
        }
        case Item::Unit: {
            const int beh = w.rules().templates->bin.units[it.type].specialBehavior;
            lines.push_back({unitName(w, it.type), gold});
            if (specialBuildUnit(beh)) {
                const auto q = w.unitQueueFor(side, it.type, w.selectedProducer(side, it.type));
                std::string action = q.ready ? tr("Ready - left click to launch") : tr("Charging (palace / airstrike)");
                if (slot && !q.ready) action += "  " + std::to_string(int(q.fraction * 100)) + "%";
                lines.push_back({action, q.ready ? good : hint});
                if (beh == game::behaviour::kSardaukarDrop)
                    lines.push_back({trf("A carryall drops %d Sardaukar on the target", game::kSardaukarDropSquad), hint});
            } else {
                lines.push_back({buildCostLine(w, side, it.type, false, it.cost), gold});
                productionHints(lines, w, side, it.type, false, deviceMenu);
            }
            break;
        }
        }
    }
    skin_.tooltip(lines, x, y, maxX, maxY);
}

}  // namespace d2k::render
