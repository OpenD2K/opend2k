#include "platform/mod_options.hpp"

#include "platform/community_menu.hpp"
#include "platform/platform_info.hpp"
#include "platform/safe_fs.hpp"
#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "platform/user_data.hpp"
#include "render/ui_text.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

namespace d2k::platform {
namespace {
using render::tr;
using render::trf;

bool openFolder() {
    const auto path = userModsFolder();
    return !path.empty() && safefs::ensureDir(path) && SDL_OpenURL(fileUrl(path).c_str());
}

void checkBox(Ui& ui, const SDL_FRect& r, bool on) {
    ui.fill(r, on ? theme::kAccent : Colour{18, 12, 8, 205});
    ui.outline(r, on ? theme::kTitle : theme::kDim);
    if (!on) return;
    auto* renderer = ui.renderer();
    SDL_SetRenderDrawColor(renderer, 40, 23, 8, 255);
    const float d = r.w / 16;
    for (int i = 0; i < std::max(2, int(std::round(2 * d))); ++i) {
        const SDL_FPoint tick[]{{r.x + 3*d, r.y + 7*d + i}, {r.x + 6*d, r.y + 10*d + i}, {r.x + 13*d, r.y + 4*d + i}};
        SDL_RenderLines(renderer, tick, 3);
    }
}

bool moveButton(Ui& ui, const SDL_FRect& r, bool up, bool enabled) {
    const bool hit = ui.button(r, "", ButtonStyle::Subtle, enabled);
    const float x = r.x + r.w / 2, y = r.y + r.h / 2, w = std::min(r.w, r.h) * .19f;
    const float h = w * (up ? 0.62f : -0.62f);
    const auto c = enabled ? theme::kTitle : theme::kDisabled;
    const SDL_FColor color{c.r / 255.f, c.g / 255.f, c.b / 255.f, 1};
    const SDL_Vertex arrow[]{{{x, y - h}, color, {}}, {{x - w, y + h}, color, {}}, {{x + w, y + h}, color, {}}};
    SDL_RenderGeometry(ui.renderer(), nullptr, arrow, 3, nullptr, 0);
    if (enabled) ui.describe(r, tr(up ? "Move up" : "Move down"));
    return hit;
}

const char* badge(const ModOrder::Row& row) {
    if (row.missing) return tr("Missing");
    switch (row.info.kind) {
    case formats::ModKind::Rules: return tr("Rules");
    case formats::ModKind::Content: return tr("Content");
    default: return tr("Cosmetic");
    }
}
}  // namespace

void ModOptions::draw(Ui& ui, Settings& s, const SDL_FRect& view, bool inGame) {
    const auto& selected = s.modsForRun();
    const bool locked = s.modOverride.has_value();
    auto refresh = [&] {
        order.reset(formats::installedMods(userModsFolder()), selected);
        scanned = true;
        folderError = false;
        scroll = 0;
    };
    if (!scanned) refresh();
    // Fit the actions to the shared panel. The rest scrolls, including long conflict lists.
    const float u = view.w / 426;
    const float small = ui.textScale * .82f, nameScale = ui.textScale * .96f;
    const float line = ui.textHeight(small) + 2 * u, title = ui.textHeight(nameScale) + 2 * u;
    const float gap = 4 * u, control = std::max(23 * u, ui.textHeight(ui.textScale) + 6 * u);
    bool changed = false;
    auto action = [&](float left, float width, const char* text, bool enabled) {
        const SDL_FRect r{view.x + left * u, view.y + 2 * u, width * u, control};
        float size = std::min(.89f, (r.w - 8 * u) / std::max(1.f, ui.textWidth(text, ui.textScale)));
        return ui.button(r, text, ButtonStyle::Normal, enabled, size);
    };
    if constexpr (!kDevicePlatform)
        if (action(3, 167, tr("Open mods folder"), !userModsFolder().empty())) folderError = !openFolder();
    if (action(kDevicePlatform ? 3 : 174, kDevicePlatform ? 202 : 97, tr("Refresh"), true)) {
        refresh();
        ++s.modRevision;  // pick up files replaced under an already enabled name
    }
    if (action(kDevicePlatform ? 209 : 275, kDevicePlatform ? 214 : 148, tr("Disable all mods"), !locked && !selected.empty())) {
        order.disableAll();
        changed = true;
    }
    const char* hint = folderError ? tr("Could not open the mods folder.")
                     : locked ? tr("The command line sets the mods for this run.")
                     : inGame ? tr("Changes apply when you return to the main menu.")
                     : tr("The top enabled mod wins when files overlap.");
    const float textY = view.y + control + 6 * u;
    const float hintH = ui.wrapped(hint, {view.x + gap, textY, view.w - 2 * gap, 3 * line},
                                   folderError ? theme::kBad : theme::kDim, small);
    const float top = textY + hintH + gap;
    const SDL_FRect list{view.x, top, view.w, std::max(1.f, view.y + view.h - top)};
    if (order.rows.empty()) {
        const auto text = kDevicePlatform ? tr("No mods installed.")
            : tr("Put each mod folder with its mod.ini file in the mods folder, then choose Refresh.");
        ui.wrapped(text, {list.x + 12 * u, list.y + 14 * u, list.w - 24 * u, list.h - 14 * u}, theme::kText, nameScale);
        return;
    }

    auto height = [&](const ModOrder::Row& row) {
        const int lines = 1 + !row.info.description.empty() + !row.info.url.empty() + int(row.conflicts.size());
        return std::max(control + 2 * gap, title + lines * line + 2 * gap);
    };
    float total = gap;
    for (const auto& row : order.rows) total += height(row) + gap;
    float y = ui.beginScroll(list, scroll, total, std::max(4.f, 5 * u)) + 2 * u;
    int toggle = -1, move = -1, direction = 0;
    for (int i = 0; i < int(order.rows.size()); ++i) {
        const auto& row = order.rows[i];
        const auto& mod = row.info;
        const float h = height(row);
        const SDL_FRect body{view.x + 3 * u, y, list.w - 17 * u - 2 * control, h};
        const bool available = !row.missing && !mod.files.empty();
        const bool editable = !locked && (available || row.on);
        const auto tone = !available ? theme::kBad
                        : mod.kind == formats::ModKind::Rules ? Colour{246, 162, 116, 255}
                        : mod.kind == formats::ModKind::Content ? Colour{146, 211, 200, 255} : theme::kTitle;
        ui.fill(body, row.on ? Colour{70, 46, 25, 197} : Colour{18, 13, 10, 168});
        if (row.on) ui.fill({body.x, y, std::max(1.f, 1.6f * u), h}, tone);
        bool hot = false;
        if (ui.hotspot(body, &hot, false) && editable) toggle = i;
        if (hot && editable) ui.outline(body, theme::kAccent);
        const float size = std::min(16 * u, title + u);
        checkBox(ui, {body.x + 7 * u, y + (h - size) / 2, size, size}, row.on);
        const float tx = body.x + size + 14 * u, right = body.x + body.w - 6 * u, width = right - tx;
        const std::string kind = badge(row);
        const float bw = std::min(width * .36f, ui.textWidth(kind, small) + 12 * u);
        const float labelW = width - bw - 6 * u;
        ui.fill({right - bw, y + gap, bw, title}, {9, 8, 5, 159});
        ui.text(ui.ellipsize(kind, bw - 4 * u, small), right - bw / 2, y + gap + (title - ui.textHeight(small)) / 2,
                tone, small, Align::Centre);
        float ty = y + gap;
        const std::string name = uiUtf8(mod.name + (mod.version.empty() ? "" : "  " + mod.version));
        {
            Ui::BoldScope bold(ui, row.on);
            ui.text(ui.ellipsize(name, labelW, nameScale), tx, ty, row.on ? theme::kTitle : theme::kText, nameScale);
        }
        ty += title;
        std::string extra;
        auto detail = [&](const std::string& msg, Colour color) {
            if (msg.empty()) return;
            const auto part = ui.ellipsize(msg, width, small);
            ui.text(part, tx, ty, color, small);
            if (msg != part) extra += "\n" + msg;
            ty += line;
        };
        if (row.missing) detail(tr("Folder missing. Uncheck to forget it."), theme::kBad);
        else if (mod.files.empty()) detail(tr("No supported files."), theme::kBad);
        else detail(uiUtf8(mod.author.empty() ? mod.folder : mod.author + "  /  " + mod.folder), theme::kDim);
        detail(uiUtf8(mod.description), theme::kText);
        detail(uiUtf8(mod.url), theme::kDim);  // plain text, never opened
        for (const auto& [other, count] : row.conflicts) {
            const bool won = i < other;
            auto with = uiUtf8(order.rows[other].info.name);
            const auto conflict = count == 1
                ? trf(won ? "Overrides %s (1 file)" : "%s takes priority (1 file)", with.c_str())
                : trf(won ? "Overrides %s (%d files)" : "%s takes priority (%d files)", with.c_str(), count);
            detail(conflict, won ? theme::kAccent : Colour{250, 168, 122, 255});
        }
        if (!extra.empty() || ui.textWidth(name, nameScale) > labelW) ui.describe(body, name + extra);
        const float by = y + (h - control) / 2, bx = body.x + body.w + 2 * u;
        if (moveButton(ui, {bx, by, control, control}, true, !locked && i > 0)) { move = i; direction = -1; }
        if (moveButton(ui, {bx + control + 2 * u, by, control, control}, false, !locked && i + 1 < int(order.rows.size()))) {
            move = i;
            direction = 1;
        }
        y += h + gap;
    }
    ui.endScroll();
    // Finish drawing before swapping rows or changing their conflict maps.
    if (toggle >= 0) changed = order.toggle(toggle);
    if (move >= 0) changed = order.move(move, direction);
    if (changed) {
        s.enabledMods = order.enabled();
        ++s.modRevision;
    }
}

}  // namespace d2k::platform
