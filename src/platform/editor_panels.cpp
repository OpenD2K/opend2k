#include "platform/editor_chrome.hpp"
#include "editor/text_languages.hpp"
#include "platform/editor_view.hpp"
#include "render/compact_style.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::platform {
using namespace render::compact;
using render::tr;
using render::trf;

float EditorChrome::fieldHeight(const Field& f, bool wide) const {
    // Choice names, map titles and descriptions get the full panel width.
    if (!wide && (f.kind == Field::Choice || f.kind == Field::Side || f.kind == Field::Text || f.kind == Field::Seed ||
                  f.kind == Field::LocalizedText || f.kind == Field::Int))
        return px(57);
    return px(wide ? 46 : 34);
}
float EditorChrome::fieldsHeight(const std::vector<Field>& fs, bool wide) const {
    float h = 0;
    for (const auto& f : fs) h += fieldHeight(f, wide);
    return h;
}

float EditorChrome::fields(const std::vector<Field>& fs, Box area, bool wide) {
    const auto kind = wide ? Action::DialogField : Action::FieldChanged;
    const auto s = space_.scale;
    const float gap = px(5);
    float y = area.y;
    for (const auto& f : fs) {
        const float h = fieldHeight(f, wide);
        const Box row{area.x, y, area.w, h - gap};
        y += h;
        std::string name = tr(f.label);
        if (f.id >= editor_ui::Core::kFieldSideHouse && f.id < editor_ui::Core::kFieldSideTeam + 8 && !f.text.empty())
            name = trf("Side %s", f.text.c_str()) + " · " + name;
        const auto text = f.enabled ? kIvory : theme::kDisabled;
        const std::string tip = (*f.help) ? tr(f.help) : name;
        if (f.kind == Field::Info) {
            const auto v = name + (name.empty() || f.text.empty() ? "" : "   ") + f.text;
            label(row, v, theme::kDim, 1.02f);
            if (ui_.overField(row)) hint_ = v;
            continue;
        }
        if (f.kind == Field::Toggle) {
            if (item(row, tip, f.enabled, false, false, true)) send(kind, f.id, !f.value);
            const float ww = px(33), hh = px(16);
            const Box slider{row.x + row.w - ww - gap, row.y + std::round((row.h - hh) / 2), ww, hh};
            const auto c = !f.enabled ? theme::kDisabled : f.value ? kAmber : theme::kDim;
            ui_.fill(slider, f.value && f.enabled ? Colour{111, 76, 34, 255} : Colour{48, 39, 30, 255});
            ui_.outline(slider, f.value ? c : kLine);
            const auto pad = px(3);
            ui_.fill({slider.x + pad + (f.value ? ww - hh : 0), slider.y + pad, hh - pad * 2, hh - pad * 2}, c);
            const auto word = tr(f.value ? "On" : "Off");
            const auto nameSize = wide ? 1.15f : 1.04f;
            const auto right = std::min(px(67), ui_.textWidth(word, s) + px(12));
            const bool room = ui_.textWidth(name, nameSize * s) < row.w - ww - right - gap * 3;
            label({row.x + gap, row.y, row.w - ww - 3 * gap - (room ? right : 0), row.h}, name, text, nameSize);
            if (room) label({slider.x - right - gap, row.y, right, row.h}, word, c, 1, Align::Right);
            continue;
        }
        const float nameWidth = wide ? std::floor(row.w * .425f) : row.w;
        label({row.x, row.y, nameWidth - (wide ? px(12) : 0), wide ? row.h : px(20)}, name,
              !f.enabled ? theme::kDisabled
              : wide     ? kIvory
                         : theme::kDim,
              wide ? 1.14f : 1.01f);
        const float indent = wide ? nameWidth : 0;
        Box b{row.x + indent, row.y + (wide ? px(3) : px(21)), row.w - indent, wide ? row.h - px(6) : row.h - px(21)};
        if (ui_.overField(row)) hint_ = tip;
        const bool choice = f.kind == Field::Choice || f.kind == Field::Side;
        const bool step = choice || f.kind == Field::Int;
        const int low = choice ? 0 : f.lo;
        const int high = f.kind == Field::Choice ? int(f.choices.size()) - 1 : f.kind == Field::Side ? 7 : f.hi;
        const bool editable = f.enabled && (!step || high > low);
        if (step) {
            const float pitch = std::min(px(wide ? 37 : 30), std::floor(b.w / 4));
            const float dw = pitch - px(3);
            for (const int dir : {-1, 1}) {
                const Box button{dir < 0 ? b.x : b.x + b.w - dw, b.y, dw, b.h};
                const bool on = editable && (choice || (dir < 0 ? f.value > low : f.value < high));
                if (item(button, tip, on)) {
                    const int inc = (!choice && (SDL_GetModState() & SDL_KMOD_SHIFT)) ? 10 : 1;
                    const int next = choice ? (f.value + dir + high + 1) % (high + 1)
                                            : int(std::clamp(std::int64_t(f.value) + dir * inc, std::int64_t(low), std::int64_t(high)));
                    send(kind, f.id, next);
                }
                const auto c = on ? kAmber : theme::kDisabled;
                if (choice) arrow(button, dir, c);
                else {
                    const float t = std::max(1.f, px(1.7f)), len = px(11);
                    ui_.fill({button.x + (dw - len) / 2, button.y + (button.h - t) / 2, len, t}, c);
                    if (dir > 0) ui_.fill({button.x + (dw - t) / 2, button.y + (button.h - len) / 2, t, len}, c);
                }
            }
            b.x += pitch;
            b.w -= 2 * pitch;
        }
        if (choice) {
            const auto v = std::clamp(f.value, 0, std::max(0, high));
            const std::string option = f.kind == Field::Side ? trf("Side %d", v + 1)
                                       : f.choices.empty()   ? ""
                                                             : tr(f.choices[std::size_t(v)].c_str());
            if (item(b, name + "   ·   " + option, editable)) send(kind, f.id, (v + 1) % (high + 1));
            label({b.x + gap, b.y, b.w - 2 * gap, b.h}, option, text, wide ? 1.13f : 1.04f, Align::Centre);
        } else {
            const bool editing = edit_ && edit_->field.id == f.id && edit_->dialog == wide;
            const auto v = f.kind == Field::Int ? std::to_string(f.value) : f.text;
            const bool focus = keyboard_ && ui_.focus() == ui_.widgetCount();
            if (editable && !behindModal_ && ui_.hotspot(b, nullptr, false)) beginEdit(f, wide, b);
            if (editing) edit_->box = b;
            const float size = s * (wide ? 1.15f : 1.06f);
            const auto shown = editing ? edit_->line.value : ui_.ellipsize(v, b.w - 12 * size - ui_.textWidth("_", size), size);
            ui_.textField(b, {}, shown, editing, false, editing ? &edit_->line : nullptr, size);
            if (editable && focus) ui_.outline(b, kAmber);
            if (ui_.overField(b) && !v.empty() && f.kind != Field::Int) hint_ = v;
        }
    }
    return y;
}

void EditorChrome::tile(const editor::PaletteItem& it, EditorView& view, Box b, editor::PaletteGroup::Layout layout) {
    const bool list = layout == editor::PaletteGroup::List;
    const bool sheet = layout == editor::PaletteGroup::Sheet;
    const auto text = std::string(tr(it.label.c_str()));
    const auto tip = text + (it.note.empty() ? "" : "   ·   " + it.note);
    const auto colour = !it.enabled ? theme::kDisabled : it.selected ? kAmber : kIvory;
    const bool enabled = it.enabled && !behindModal_;
    const bool hover = ui_.overField(b);
    if (hover) hint_ = tip;
    if (enabled && ui_.hotspot(b, nullptr, false)) send(Action::PaletteItem, it.id);
    const bool focused = keyboard_ && enabled && ui_.focus() == ui_.widgetCount() - 1;
    const bool hot = hover || focused;
    // The clipping rect belongs to Ui's current scroll region. Offscreen rows
    // still get stable focus ids but do not submit any textures.
    const auto& pal = space_.palette;
    if (b.y + b.h <= pal.y || b.y >= pal.y + pal.h) return;
    const float pad = px(4);
    if (!sheet) ui_.fill(b, it.selected ? Colour{79, 56, 28, 255} : hot ? Colour{59, 48, 35, 255} : Colour{37, 31, 25, 255});
    const float bh = sheet ? b.h : list ? b.h - 2 * pad : b.h - px(22);
    const Box art = sheet ? b : list ? Box{b.x + pad, b.y + pad, bh, bh} : Box{b.x + pad, b.y + pad, b.w - 2 * pad, bh - pad};
    using I = editor::IconRef;
    if (it.icon.kind == I::Symbol) {
        symbol(art, editor::Symbol(it.icon.a), colour);
    } else if (it.icon.kind == I::Marker) {
        const auto sym = it.icon.a == editor::kMarkStart  ? editor::kSymStart
                         : it.icon.a == editor::kMarkWorm ? editor::kSymWorm
                                                          : editor::kSymBloom;
        symbol(art, sym, colour);
    } else if (it.icon.kind == I::Unit || it.icon.kind == I::Building) {
        view.drawIcon(it.icon, art, ui_);
        symbol(art, it.icon.kind == I::Unit ? editor::kSymUnit : editor::kSymBuilding, colour);
    } else if (view.ready()) view.drawIcon(it.icon, art, ui_);
    else {
        // With no loaded map the canned models have no atlas. Use a neutral
        // swatch and the item key, never data from another tileset.
        ui_.fill(art, {69, 56, 38, 255});
        if (!it.note.empty()) label(art, it.note, theme::kDim, .94f, Align::Centre);
    }
    if (!sheet) {
        const Box title = list ? Box{art.x + bh + pad * 2, b.y, b.w - bh - pad * 4, b.h} : Box{b.x + pad, b.y + bh, b.w - 2 * pad, b.h - bh};
        label(title, text, colour, list ? 1.02f : 1.f, list ? Align::Left : Align::Centre, it.selected);
    }
    if (hot || it.selected) ui_.outline(b, it.enabled ? kAmber : theme::kDisabled, std::max(1.f, px(it.selected ? 2 : 1)));
}

void EditorChrome::paletteGroup(const editor::PaletteGroup& group, EditorView& view, Box area, float& y, bool paint) {
    using G = editor::PaletteGroup;
    const bool list = group.layout == G::List, sheet = group.layout == G::Sheet;
    const int cols = list ? 1 : std::max(1, int(area.w / px(sheet ? 27 : 69)));
    const float pitch = area.w / float(cols), gap = sheet ? 0 : px(list ? 2 : 5), rh = list ? px(34) : sheet ? std::floor(pitch) : px(74);
    const auto count = group.items.size();
    if (paint) section({area.x, y, area.w, px(31)}, group.label, std::to_string(count));
    y += px(31);
    if (paint)
        for (std::size_t i = 0; i < count; ++i) {
            const int col = int(i) % cols, row = int(i) / cols;
            const float x = std::floor(float(col) * pitch);
            const float w = std::floor(float(col + 1) * pitch) - x;
            tile(group.items[i], view, {area.x + x, y + rh * float(row), w - gap, rh - gap}, group.layout);
        }
    y += rh * float((count + cols - 1) / cols) + px(6);
}

void EditorChrome::palette(const Model& m, EditorView& view) {
    const auto& r = space_.palette;
    const float pad = px(12), gap = px(3);
    const int tab = std::clamp(m.paletteTab, 0, 3);
    const float pitch = (r.w - 2 * pad + gap) / 4;
    static constexpr const char* names[] = {"Terrain", "Objects", "Map", "Mission"};  // (Mission: the mission layer)
    for (int i = 0; i < 4; ++i) {
        const auto text = tr(names[i]);
        const Box b{r.x + pad + std::floor(float(i) * pitch), r.y + pad, std::floor(pitch) - gap, px(33)};
        if (item(b, text, true, tab == i)) send(Action::PaletteTab, 0, i);
        label({b.x + gap, b.y, b.w - 2 * gap, b.h}, text, i == tab ? kAmber : kIvory, 1.08f, Align::Centre, i == tab);
    }
    const Box clip{r.x + pad, r.y + pad + px(37), r.w - pad * 2, r.h - pad - px(37)};
    if (tab == 3) {
        mission(m, clip);
        return;
    }
    float height = 0;
    Id tool = 0;
    for (const auto& t : m.tools)
        if (t.active) tool = t.id;
    auto& scroll = paletteScroll_[std::size_t(tab)];
    if (tab == 2) height += px(38);
    if (!m.properties.empty()) height += fieldsHeight(m.properties, false) + (tab == 2 ? 0 : px(30));
    for (const auto& g : m.palette) {
        if (tool != lastTool_ && std::any_of(g.items.begin(), g.items.end(), [](const auto& it) { return it.selected; })) scroll = height;
        paletteGroup(g, view, clip, height, false);
    }
    lastTool_ = tool;
    float y = ui_.beginScroll(clip, scroll, height, px(5));
    if (tab == 2) {
        int language = 0;
        for (const auto& f : m.properties)
            if (f.kind == Field::LocalizedText) {
                language = f.value;
                break;
            }
        const auto& langs = editor::kLanguageTabs;
        const float col = clip.w / float(std::size(langs));
        for (int i = 0; i < int(std::size(langs)); ++i) {
            const Box b{clip.x + std::floor(float(i) * col), y + gap, std::floor(col) - 1, px(27)};
            if (item(b, langs[i], true, language == i)) send(Action::Language, 0, i);
            label(b, langs[i], language == i ? kAmber : kIvory, .91f, Align::Centre);
        }
        y += px(38);
    }
    if (!m.properties.empty()) {
        if (tab != 2) {
            section({clip.x, y, clip.w, px(30)}, "Properties");
            y += px(30);
        }
        y = fields(m.properties, {clip.x, y, clip.w, 0}, false);
    }
    for (const auto& g : m.palette) paletteGroup(g, view, clip, y, true);
    ui_.endScroll();
}

// The Mission tab (the mission layer, src/editor/editor_mission.cpp): a minimal rendering with the chrome's own widgets
// (Claude, 2026-12-19; Astra may restyle it): the summary, the rules and conditions as rows, the selected row in full,
// its fields and the buttons. The plain fallback draws the same model (EditorPlainChrome::mission).
void EditorChrome::mission(const Model& m, Box clip) {
    const float rowH = px(27), gap = px(3), lineH = px(22);
    const editor::ScriptRow* sel = nullptr;
    float height = lineH * 2;
    for (const auto& row : m.scriptRows) {
        height += row.header ? px(30) : rowH + gap;
        if (row.selected) sel = &row;
    }
    if (sel) height += lineH * 3;
    height += fieldsHeight(m.scriptFields, false) + float(m.scriptButtons.size()) * (rowH + gap) + px(12);
    auto& scroll = paletteScroll_[3];
    float y = ui_.beginScroll(clip, scroll, height, px(5));
    if (!m.scriptSummary.empty()) {
        label({clip.x, y, clip.w, lineH}, m.scriptSummary, kIvory, .85f);
        y += lineH;
    }
    if (*m.pickHint) {
        label({clip.x, y, clip.w, lineH}, tr(m.pickHint), kAmber, .85f);
        y += lineH;
    }
    for (const auto& row : m.scriptRows) {
        if (row.header) {
            section({clip.x, y, clip.w, px(30)}, row.text.c_str());
            y += px(30);
            continue;
        }
        const Box b{clip.x, y, clip.w, rowH};
        const std::string text = row.tag + "  " + row.text;
        if (item(b, text, true, row.selected)) send(Action::ScriptRow, row.id);
        label({b.x + gap * 2, b.y, b.w - gap * 4, b.h}, ui_.ellipsize(text, b.w - gap * 4, .85f), row.problem ? Colour{255, 110, 90, 255}
                                                                                               : row.selected ? kAmber : kIvory, .85f);
        y += rowH + gap;
    }
    if (sel) {
        const Box t{clip.x, y + gap, clip.w, lineH * 3 - gap};
        ui_.wrapped(sel->tag + "  " + sel->text, {t.x, t.y, t.w, t.h}, kIvory, .85f);
        y += lineH * 3;
    }
    for (const auto& f : m.scriptFields)
        if (f.kind == Field::LocalizedText) {  // the message's language tabs
            const auto& langs = editor::kLanguageTabs;
            const float col = clip.w / float(std::size(langs));
            for (int i = 0; i < int(std::size(langs)); ++i) {
                const Box b{clip.x + std::floor(float(i) * col), y + gap, std::floor(col) - 1, px(27)};
                if (item(b, langs[i], true, f.value == i)) send(Action::Language, 0, i);
                label(b, langs[i], f.value == i ? kAmber : kIvory, .91f, Align::Centre);
            }
            y += px(38);
            break;
        }
    y = fields(m.scriptFields, {clip.x, y, clip.w, 0}, false);
    for (const auto& b : m.scriptButtons) {
        const Box r{clip.x, y, clip.w, rowH};
        if (item(r, tr(b.label), b.enabled)) send(Action::ScriptButton, b.id);
        label(r, tr(b.label), b.enabled ? kIvory : Colour{120, 110, 100, 255}, .9f, Align::Centre);
        y += rowH + gap;
    }
    ui_.endScroll();
}
}  // namespace d2k::platform
