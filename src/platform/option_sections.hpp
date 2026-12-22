#pragma once

#include <SDL3/SDL_rect.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string_view>

namespace d2k::platform {

enum class OptionsTab { General, Controls, Rules, Graphics };
inline constexpr int kOptionsTabCount = 4;

struct MenuStage {
    float x = 0, y = 0, s = 1;

    static MenuStage fit(int w, int h) {
        const float scale = std::min(w / 640.f, h / 400.f);
        return {std::round((w - 640 * scale) / 2), std::round((h - 400 * scale) / 2), scale};
    }
    SDL_FRect r(float x0, float y0, float w, float h) const { return {x + x0 * s, y + y0 * s, w * s, h * s}; }
};

// Coordinates on the 640 x 400 menu stage. Use the same 16:9 panel and navigation
// in the desktop menus and over the battlefield, independent of the HUD width.
struct OptionPanel {
    float x, y, w, h;

    constexpr OptionPanel tab(int index) const {
        constexpr float gap = 2;
        const float width = (w - 16 - gap * (kOptionsTabCount - 1)) / kOptionsTabCount;
        return {x + 8 + index * (width + gap), y + 4, width, 22};
    }
    constexpr OptionPanel sections() const { return {x + 8, y + 29, w - 16, 20}; }
    constexpr OptionPanel view() const { return {x + 4, y + 54, w - 14, h - 57}; }
    // Clip the longer graphics lists between rows at both ends of the scroll range.
    // The desktop panel fits twelve 20-unit rows with a one-unit gap.
    constexpr OptionPanel graphicsView() const {
        const auto v = view();
        return {v.x, v.y + 2, v.w, v.h - 4};
    }
    constexpr OptionPanel back() const { return {x, 377, 110, 22}; }

    SDL_FRect rect(const MenuStage& stage) const { return stage.r(x, y, w, h); }
};
inline constexpr OptionPanel kOptionsPanel{40, 56, 560, 315};
inline constexpr OptionPanel kPhoneOptionsPanel{100, 56, 440, 318};
inline constexpr OptionPanel kPhoneWideOptionsPanel{40, 56, 560, 318};


enum class OptionSection {
    All, Game, Sound, Language, Files, Camera, Selection, Orders, Production, Units, Economy, Match,
    Presets, Interface, Terrain, Effects, ThreeD, Display, Picture
};

// The menu and the pause dialog share the same order, translated labels and capture names.
// Only the main menu can switch graphics presets, install data or change language.
struct OptionPage {
    OptionSection section;
    const char* label;
    std::string_view slug;
};

inline std::span<const OptionPage> optionPages(OptionsTab tab, bool inGame, bool enhanced) {
    using S = OptionSection;
    static constexpr OptionPage general[] = {
        {S::Game, "Game", "game"}, {S::Sound, "Sound", "sound"}, {S::Language, "Language", "language"}, {S::Files, "Files", "files"}};
    static constexpr OptionPage controls[] = {
        {S::Camera, "Camera", "camera"}, {S::Selection, "Selection", "selection"},
        {S::Orders, "Orders", "orders"}, {S::Production, "Production", "production"}};
    static constexpr OptionPage rules[] = {
        {S::Units, "Units", "units"}, {S::Economy, "Economy", "economy"}, {S::Match, "Match", "match"}};
    static constexpr OptionPage graphics[] = {
        {S::Presets, "Presets", "presets"}, {S::Interface, "Interface", "interface"}, {S::Terrain, "Terrain", "terrain"},
        {S::Effects, "Effects", "effects"}, {S::ThreeD, "3D", "3d"}, {S::Display, "Display", "display"}, {S::Picture, "Picture", "picture"}};
    static constexpr OptionPage live[] = {graphics[1], graphics[2], graphics[3], graphics[5]};
    static constexpr OptionPage original[] = {graphics[1], graphics[3], graphics[5]};
    switch (tab) {
    case OptionsTab::Controls: return controls;
    case OptionsTab::Rules: return rules;
    case OptionsTab::Graphics:
        if (!inGame) return graphics;
        if (enhanced) return live;
        return original;
    default: return std::span<const OptionPage>(general).first(inGame ? 2 : 4);
    }
}

// Transient UI state only. Switching tabs remembers the subject but never inherits
// the previous list's scroll offset. A mode change may remove the current page.
struct OptionNavigation {
    std::array<OptionSection, kOptionsTabCount> selected{};
    float scroll = 0, height = 0;

    void resetScroll() { scroll = height = 0; }
    void select(OptionsTab tab, OptionSection section) {
        selected[static_cast<int>(tab)] = section;
        resetScroll();
    }
    OptionSection current(OptionsTab tab, std::span<const OptionPage> pages) {
        const auto value = selected[static_cast<int>(tab)];
        for (const auto& page : pages)
            if (page.section == value) return value;
        select(tab, pages.front().section);
        return pages.front().section;
    }
    // --menu-page options-<slug> and pause-options-<slug>
    bool open(std::string_view slug, int& tab, bool inGame, bool enhanced) {
        for (int i = 0; i < kOptionsTabCount; ++i) {
            for (const auto& page : optionPages(OptionsTab(i), inGame, enhanced)) {
                if (page.slug == slug) {
                    tab = i;
                    select(OptionsTab(i), page.section);
                    return true;
                }
            }
        }
        return false;
    }
};

}  // namespace d2k::platform
