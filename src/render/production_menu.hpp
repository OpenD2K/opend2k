#pragma once
// The desktop production menu lives in screen space next to a selected producer.
// Use the last drawn rectangles for input, including while the camera is moving.
#include "render/sidebar.hpp"

#include <algorithm>
#include <cmath>
#include <span>

namespace d2k::render {

// Count doubles as "no orders here". Check the live slot, not just the
// template that was drawn last frame. Pool indices can be recycled.
inline BuildRingPage sitePage(const game::World& w, int side, int id, bool field = true) {
    if (side < 0 || side >= game::kMaxSides || id < 0 || id >= w.sides()[side].poolSize()) return BuildRingPage::Count;
    const auto& s = w.sides()[side];
    if (s.links[id].kind != game::SlotKind::Building) return BuildRingPage::Count;
    const auto& b = s.buildings[id];
    namespace flags = game::building_flags;
    if (!b.alive || b.state == 17 || (b.flags & (flags::kBuildup | flags::kSelling | flags::kSold | flags::kSite))) return BuildRingPage::Count;
    if (field) {
        const int kind = w.rules().templates->bin.buildings[b.type].specialBehavior;
        if (kind == game::building_behaviour::kConstructionYard) return BuildRingPage::Buildings;
        if (kind == game::building_behaviour::kStarport) return BuildRingPage::Starport;
    }
    return w.productionBuilding(side, id) ? BuildRingPage::Units : BuildRingPage::Count;
}

inline int selectedSite(const game::World& w, int side, bool field = true) {
    if (side < 0 || side >= game::kMaxSides) return -1;
    const auto& s = w.sides()[side];
    int site = -1;
    for (int i = s.firstBuilding; i != -1; i = s.nextObject(i)) {
        if (!s.buildings[i].selected) continue;
        if (site != -1 || sitePage(w, side, i, field) == BuildRingPage::Count) return -1;
        site = i;
    }
    return site;
}

// Always number the producers in trigger order. A lost or captured
// building can change the total while the ring is held open.
inline bool siteBefore(const game::Building& a, const game::Building& b) {
    if (a.type != b.type) return a.type < b.type;
    if (a.tileY != b.tileY) return a.tileY < b.tileY;
    return a.tileX < b.tileX;
}

inline std::string siteNumber(const game::World& w, int side, int id) {
    if (sitePage(w, side, id) == BuildRingPage::Count) return {};
    const auto& s = w.sides()[side];
    const auto& site = s.buildings[id];
    int ordinal = 1, count = 1;
    for (int i = s.firstBuilding; i != -1; i = s.nextObject(i)) {
        const auto& b = s.buildings[i];
        if (i == id || b.type != site.type || sitePage(w, side, i) == BuildRingPage::Count) continue;
        ++count;
        if (siteBefore(b, site)) ++ordinal;
    }
    return count < 2 ? std::string{} : std::to_string(ordinal) + "/" + std::to_string(count);
}

inline int nextSite(std::span<const int> sites, int from, int dir) {
    if (sites.empty()) return -1;
    const auto found = std::find(sites.begin(), sites.end(), from);
    if (found == sites.end()) return dir > 0 ? sites.front() : sites.back();
    const int count = int(sites.size());
    return sites[(int(found - sites.begin()) + (dir > 0 ? 1 : count - 1)) % count];
}

// The same filtered catalog for the mouse menu and gamepad ring.
std::vector<BuildRingItem> siteItems(const Sidebar& sidebar, const game::World& world, int side, int building);

struct ProductionSite {
    int building = -1;
    SDL_FRect area{};
};

struct ProductionLayout {
    SDL_FRect panel{}, primary{}, footer{};
    SDL_FRect cancel() const { return {primary.x - gap - primary.h, primary.y, primary.h, primary.h}; }
    int columns = 0, rows = 0;
    bool single = false;
    float scale = 1, gap = 0, w = 0, h = 0;

    static bool inside(SDL_FRect r, float x, float y) {
        return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
    }
    int capacity() const { return columns * rows; }
    SDL_FRect cell(int i) const {
        return {panel.x + 2 * gap + i % columns * (w + gap),
                primary.y + primary.h + gap + i / columns * (h + gap), w, h};
    }
    int hit(float x, float y) const {
        if (single) return inside({cell(0).x, cell(0).y, 2 * w + gap, h}, x, y) ? 0 : -1;
        for (int i = 0; i < capacity(); ++i)
            if (inside(cell(i), x, y)) return i;
        return -1;
    }

    // Attach the hover card to a free edge of the menu. Keep the order
    // targets stable when the pointer moves between different unit types.
    SDL_FRect details(SDL_FRect view, SDL_FRect object, float width, float height) const {
        SDL_FRect result{};
        float best = -1;
        const float left = panel.x - gap, right = panel.x + panel.w + gap;
        const float top = panel.y - gap, bottom = panel.y + panel.h + gap;
        const float x1 = view.x + view.w, y1 = view.y + view.h;
        auto consider = [&](float x, float y, float availW, float availH, bool side = false) {
            if (availW <= 0 || availH <= 0) return;
            const float scale = std::min({1.f, availW / width, availH / height});
            const float w = std::floor(width * scale), h = std::floor(height * scale);
            SDL_FRect rc{std::clamp(x, view.x, x1 - w), std::clamp(y, view.y, y1 - h), w, h};
            // Slide along the edge to expose the selected building when
            // that still leaves the card attached to the menu.
            if (SDL_HasRectIntersectionFloat(&object, &rc)) {
                if (side) {
                    const float above = object.y - gap - h, below = object.y + object.h + gap;
                    if (above >= view.y && above + h > panel.y) rc.y = above;
                    else if (below + h <= y1 && below < panel.y + panel.h) rc.y = below;
                } else {
                    const float before = object.x - gap - w, after = object.x + object.w + gap;
                    if (before >= view.x && before + w > panel.x) rc.x = before;
                    else if (after + w <= x1 && after < panel.x + panel.w) rc.x = after;
                }
            }
            const float score = scale - (SDL_HasRectIntersectionFloat(&object, &rc) ? .18f : 0.f);
            if (score > best) best = score, result = rc;
        };
        consider(panel.x, bottom, view.w, y1 - bottom);
        consider(panel.x, top - height, view.w, top - view.y);
        consider(right, panel.y, x1 - right, view.h, true);
        consider(left - width, panel.y, left - view.x, view.h, true);
        return result;
    }

    // Reserve room for the selection bar between the roof and the badge.
    SDL_FRect badge(SDL_FRect view, SDL_FRect object) const {
        const float bw = std::round(43 * scale), bh = std::round(15 * scale);
        if (object.w < bw + 2 * gap || object.h < bh) return {};
        const SDL_FRect rc{std::round(object.x + (object.w - bw) * .5f),
                           std::round(object.y - bh - 4 * gap), bw, bh};
        if (rc.x < view.x || rc.x + rc.w > view.x + view.w || rc.y < view.y || rc.y + rc.h > view.y + view.h ||
            SDL_HasRectIntersectionFloat(&rc, &panel)) return {};
        return rc;
    }

    static ProductionLayout place(SDL_FRect view, SDL_FRect object, int count, float requested,
                                  std::span<const ProductionSite> neighbours = {}) {
        ProductionLayout l;
        if (count < 1 || view.w < 150 || view.h < 110) return l;
        l.single = count == 1;
        l.columns = count <= 2 || count == 4 ? 2 : count > 9 ? 4 : 3;
        l.rows = std::min(3, (count + l.columns - 1) / l.columns);
        const float width = l.columns == 2 ? 100 : l.columns == 3 ? 147 : 181;
        // An oversized interface setting must still leave room to see the building.
        l.scale = std::min({requested, view.w / (width + 3), std::max(1.f, view.w * .36f / width), view.h * .69f / (38 + l.rows * 38)});
        const auto px = [&](float k) { return std::max(1.f, std::round(k * l.scale)); };
        l.gap = px(1.5f);
        // The sidebar and the pack use 60:47. With two columns size from
        // the intended height so the entire card, including its hit area,
        // stays in proportion. Wider grids are constrained by the panel.
        l.w = l.columns == 2 ? std::round(px(36) * 60 / 47) : std::floor((px(width) - (l.columns + 3) * l.gap) / l.columns);
        l.h = std::round(l.w * 47 / 60);
        const float pw = l.columns * l.w + (l.columns + 3) * l.gap;
        const float ph = px(16) + l.rows * (l.h + l.gap) + px(14) + 3 * l.gap;
        const float margin = px(9);
        const float x = object.x + (object.w - pw) * .5f;
        const float y = object.y + (object.h - ph) * .5f;
        // Score four possible docks. Covering the selected building is the
        // last resort. Keep nearby producers visible so one click can switch.
        // Leave the exit free where possible and use the right as a tie-break.
        float best = 1e9f;
        auto consider = [&](float cx, float cy, float penalty) {
            SDL_FRect r{std::clamp(std::round(cx), view.x, view.x + view.w - pw),
                        std::clamp(std::round(cy), view.y, view.y + view.h - ph), pw, ph};
            auto overlap = [&](SDL_FRect other) {
                SDL_FRect clip;
                return SDL_GetRectIntersectionFloat(&r, &other, &clip) ?
                       clip.w * clip.h / std::max(1.f, std::min(pw * ph, other.w * other.h)) : 0.f;
            };
            const float covered = overlap(object);
            if (covered > 0) penalty += 10 + 20 * covered;
            for (const auto& near : neighbours) penalty += overlap(near.area);
            if (penalty < best) best = penalty, l.panel = r;
        };
        consider(object.x + object.w + margin, y, 0);
        consider(object.x - pw - margin, y, .06f);
        consider(x, object.y - ph - margin, .15f);
        consider(x, object.y + object.h + margin, .34f);
        const float button = std::min(px(56), std::floor(pw * .47f));
        l.primary = {l.panel.x + pw - button - 2 * l.gap, l.panel.y + l.gap, button, px(16)};
        l.footer = {l.panel.x + 2 * l.gap, l.panel.y + ph - px(14) - l.gap, pw - 4 * l.gap, px(14)};
        return l;
    }
};

class ProductionMenu {
public:
    void draw(UiSkin& skin, Sidebar& sidebar, const game::World& world, int side, int building,
              SDL_FRect view, SDL_FRect object, std::span<const ProductionSite> neighbours, float mouseX, float mouseY, bool keyboard);
    void hide() { layout_ = {}; building_ = -1; page_ = 0; badges_.clear(); }
    bool shows(int building) const { return building_ == building && layout_.capacity() != 0; }
    bool contains(float x, float y) const {
        if (ProductionLayout::inside(layout_.panel, x, y)) return true;
        for (const auto& badge : badges_)
            if (ProductionLayout::inside(badge.area, x, y)) return true;
        return false;
    }
    bool scroll(float x, float y, float wheel);
    struct Choice { SidebarAction action{}; int primary = -1, select = -1; };
    Choice click(float x, float y, int button, const Sidebar& sidebar, const game::World& world, int side,
                 const BuildRingSite* pinned = nullptr);

private:
    int building_ = -1, type_ = -1, page_ = 0, pages_ = 1;
    BuildRingPage kind_ = BuildRingPage::Count;
    std::vector<BuildRingItem> options_;
    std::vector<ProductionSite> badges_;
    ProductionLayout layout_;
    SDL_FRect previous_{}, next_{};
};

}  // namespace d2k::render
