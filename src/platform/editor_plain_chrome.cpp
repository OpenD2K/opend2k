#include "platform/editor_plain_chrome.hpp"
#include "editor/text_languages.hpp"

#include "platform/editor_view.hpp"
#include "platform/ui.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::platform {

using editor::EditorAction;
using editor::Field;

namespace {
std::string trArgs(const char* pattern, const std::vector<std::string>& args) {
    std::string out = render::tr(pattern);
    for (const std::string& a : args) {
        const auto p = out.find("%s");
        if (p == std::string::npos) break;
        out.replace(p, 2, a);
    }
    return out;
}
std::string trd(const std::string& s) { return render::tr(s.c_str()); }  // a key, or data (returned as it is)
}  // namespace

float EditorPlainChrome::sm() const { return std::max(0.85f, ui_.bodyScale * 0.9f); }

editor::EditorLayout EditorPlainChrome::layout(const editor::EditorModel& m, int outputW, int outputH) {
    (void)m;
    w_ = outputW;
    h_ = outputH;
    s_ = scale_;
    // Panels in output pixels; at most about a quarter of the width each so the map keeps room on small windows.
    const float top = std::round(34 * s_), bottom = std::round(26 * s_);
    const float left = std::round(std::min(230 * s_, float(outputW) * 0.24f)), right = std::round(std::min(290 * s_, float(outputW) * 0.28f));
    editor::EditorLayout l;
    l.viewport = {left, top, float(outputW) - left - right, float(outputH) - top - bottom};
    const float ov = right - 16 * s_;
    l.overview = {float(outputW) - right + 8 * s_, float(outputH) - bottom - ov - 8 * s_, ov, ov};
    l.panels = {{0, 0, float(outputW), top}, {0, top, left, float(outputH) - top}, {float(outputW) - right, top, right, float(outputH) - top},
                {0, float(outputH) - bottom, float(outputW), bottom}};
    layout_ = l;
    return l;
}

bool EditorPlainChrome::handleEvent(const SDL_Event& e, const editor::EditorModel& m) {
    if (editing_) {
        if (e.type == SDL_EVENT_KEY_DOWN) {
            if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER) {
                push({editDialog_ ? EditorAction::DialogField : EditorAction::FieldChanged, editing_, 0, editText_});
                editing_ = 0;
            } else if (e.key.key == SDLK_ESCAPE) {
                editing_ = 0;
            } else if (e.key.key == SDLK_BACKSPACE && !editText_.empty()) {
                // UTF-8: remove the last code point.
                std::size_t n = editText_.size() - 1;
                while (n > 0 && (static_cast<unsigned char>(editText_[n]) & 0xC0) == 0x80) --n;
                editText_.erase(n);
            }
            if (!editing_) SDL_StopTextInput(SDL_GetKeyboardFocus());
            return true;
        }
        if (e.type == SDL_EVENT_TEXT_INPUT) {
            editText_ += e.text.text;
            return true;
        }
    }
    if (m.dialog.kind != editor::Dialog::None) return e.type != SDL_EVENT_QUIT;
    float x = 0, y = 0;
    if (e.type == SDL_EVENT_MOUSE_MOTION) x = e.motion.x, y = e.motion.y;
    else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) x = e.button.x, y = e.button.y;
    else if (e.type == SDL_EVENT_MOUSE_WHEEL) x = e.wheel.mouse_x, y = e.wheel.mouse_y;
    else return false;
    for (const editor::RectF& p : layout_.panels)
        if (p.contains(x, y)) return true;
    return false;
}

void EditorPlainChrome::fields(const std::vector<Field>& fs, float x, float& y, float w, bool dlg) {
    const float rh = std::round(std::max(24 * s_, ui_.textHeight(ui_.textScale) + 8 * s_)), gap = std::round(4 * s_);
    const auto kind = dlg ? EditorAction::DialogField : EditorAction::FieldChanged;
    for (const Field& f : fs) {
        const SDL_FRect r{x, y, w, rh};
        std::string label = render::tr(f.label);
        if (!f.text.empty() && (f.id >= 520 && f.id < 570)) label = render::trf("Side %s", f.text.c_str()) + ": " + label;
        switch (f.kind) {
        case Field::Toggle: {
            bool v = f.value != 0;
            if (!f.enabled) {
                ui_.text(label + ": " + render::tr(v ? "On" : "Off"), x, y + 4 * s_, theme::kDisabled, ui_.bodyScale);
            } else if (ui_.toggle(r, label, v)) {
                push({kind, f.id, v ? 1 : 0});
            }
            break;
        }
        case Field::Int: {
            int v = f.value;
            if (ui_.slider(r, label, v, f.lo, f.hi, std::to_string(v)) && v != f.value) push({kind, f.id, v});
            break;
        }
        case Field::Choice:
        case Field::Side: {
            std::vector<std::string> ch;
            if (f.kind == Field::Side)
                for (int i = 1; i <= 8; ++i) ch.push_back(render::trf("Side %d", i));
            else
                for (const std::string& c : f.choices) ch.push_back(trd(c));
            int v = std::clamp(f.value, 0, std::max(0, int(ch.size()) - 1));
            if (ch.empty() || !f.enabled) {
                ui_.text(label + ": " + (ch.empty() ? std::string() : ch[std::size_t(v)]), x, y + 4 * s_, theme::kDisabled, ui_.bodyScale);
            } else if (ui_.choice(r, label, v, ch) && v != f.value) {
                push({kind, f.id, v});
            }
            break;
        }
        case Field::Text:
        case Field::LocalizedText:
        case Field::Seed: {
            const bool editing = editing_ == f.id;
            const std::string shown = editing ? editText_ + "_" : f.text;
            ui_.text(label, x, y + 4 * s_, theme::kDim, ui_.bodyScale);
            const SDL_FRect box{x + w * 0.38f, y, w * 0.62f, rh};
            if (ui_.button(box, ui_.ellipsize(shown.empty() ? std::string(" ") : shown, box.w - 8 * s_, ui_.bodyScale), ButtonStyle::Subtle)) {
                editing_ = f.id;
                editText_ = f.text;
                editDialog_ = dlg;
                SDL_StartTextInput(SDL_GetKeyboardFocus());
            }
            if (editing) ui_.outline(box, theme::kAccent, 2);
            break;
        }
        case Field::Info: {
            // Long lines wrap (help lines, the generator's notes).
            const std::string t = label + (f.text.empty() ? std::string() : (f.label[0] ? ": " : "") + f.text);
            const float th = ui_.wrapped(t, {x, y + 2 * s_, w, 4000}, f.enabled ? theme::kDim : theme::kDisabled, sm(), 0, true);
            y += std::max(th + 4 * s_, ui_.textHeight(sm()) + 4 * s_) + gap;
            continue;
        }
        }
        y += rh + gap;
    }
}

void EditorPlainChrome::palette(const editor::EditorModel& m, EditorView& view, const SDL_FRect& area) {
    // Tabs: the core's Terrain / Objects / Map / Mission (paletteTab 0..3) and the chrome's own Copies.
    static const char* const tabs[] = {"Terrain", "Objects", "Map", "Mission", "Copies"};
    const float tw = (area.w - 8 * s_) / 5, tabH = std::round(ui_.textHeight(sm()) + 8 * s_);
    for (int t = 0; t < 5; ++t) {
        const bool on = t == 4 ? copiesTab_ : (!copiesTab_ && m.paletteTab == t);
        if (ui_.button({area.x + 4 * s_ + float(t) * tw, area.y, tw - 2 * s_, tabH}, ui_.ellipsize(render::tr(tabs[t]), tw - 6 * s_, sm()),
                       on ? ButtonStyle::Primary : ButtonStyle::Subtle, true, sm())) {
            copiesTab_ = t == 4;
            if (t < 4) push({EditorAction::PaletteTab, 0, t});
        }
    }
    const SDL_FRect view_{area.x, area.y + tabH + 6 * s_, area.w, area.h - tabH - 6 * s_};
    float y = ui_.beginScroll(view_, copiesTab_ ? propsScroll_ : m.paletteTab == 3 ? scriptScroll_ : m.paletteTab == 2 ? propsScroll_ : paletteScroll_,
                              paletteContentH_);
    const float y0 = y;
    const float x = view_.x + 6 * s_, w = view_.w - 18 * s_;
    if (copiesTab_) {
        copies(m, view, x, y, w);
    } else if (m.paletteTab == 3) {
        mission(m, x, y, w);
    } else if (m.paletteTab == 2) {
        // Language tabs for the localized texts (the first localized field's language).
        int lang = 0;
        for (const Field& f : m.properties)
            if (f.kind == Field::LocalizedText) lang = f.value;
        const auto& langs = editor::kLanguageTabs;
        const float lw = w / float(std::size(langs)), lh = std::round(ui_.textHeight(sm()) + 6 * s_);
        for (int l = 0; l < int(std::size(langs)); ++l)
            if (ui_.button({x + float(l) * lw, y, lw - 2 * s_, lh}, langs[l], l == lang ? ButtonStyle::Primary : ButtonStyle::Subtle, true, sm()))
                push({EditorAction::Language, 0, l});
        y += lh + 6 * s_;
        fields(m.properties, x, y, w, false);
    } else {
        for (const editor::PaletteGroup& g : m.palette) {
            ui_.text(render::tr(g.label), x, y, theme::kTitle, ui_.bodyScale);
            y += ui_.textHeight(ui_.bodyScale) + 4 * s_;
            if (g.layout == editor::PaletteGroup::List) {
                const float rh = std::round(ui_.textHeight(ui_.bodyScale) + 8 * s_);
                for (const editor::PaletteItem& it : g.items) {
                    const SDL_FRect r{x, y, w, rh};
                    if (ui_.button(r, ui_.ellipsize(trd(it.label), w - 30 * s_, ui_.bodyScale), it.selected ? ButtonStyle::Primary : ButtonStyle::Normal,
                                   it.enabled))
                        push({EditorAction::PaletteItem, it.id});
                    y += rh + 2 * s_;
                }
            } else if (g.layout == editor::PaletteGroup::Grid) {
                // An icon and its name per row (the names at the body size: they were too small under the icons).
                const float rh = std::round(std::max(32 * s_, ui_.textHeight(ui_.bodyScale) + 10 * s_));
                for (const editor::PaletteItem& it : g.items) {
                    const SDL_FRect r{x, y, w, rh - 2 * s_};
                    if (r.y + r.h >= view_.y - rh && r.y <= view_.y + view_.h + rh) {
                        bool hot = false;
                        if (ui_.hotspot(r, &hot) && it.enabled) push({EditorAction::PaletteItem, it.id});
                        if (it.selected) ui_.fill(r, {200, 140, 60, 70});
                        view.drawIcon(it.icon, {r.x + 2 * s_, r.y + 2 * s_, r.h - 4 * s_, r.h - 4 * s_}, ui_);
                        const float tx = r.x + r.h + 6 * s_;
                        std::string label = trd(it.label);
                        if (!it.note.empty()) label += "  " + trd(it.note);
                        ui_.text(ui_.ellipsize(label, r.x + r.w - tx, ui_.bodyScale), tx, r.y + (r.h - ui_.textHeight(ui_.bodyScale)) / 2,
                                 it.enabled ? theme::kText : theme::kDisabled, ui_.bodyScale);
                        if (it.selected) ui_.outline(r, theme::kAccent, 2);
                    }
                    y += rh;
                }
                y += 4 * s_;
            } else {
                const float cell = 28 * s_;
                const int cols = std::max(1, int(w / cell));
                int i = 0;
                for (const editor::PaletteItem& it : g.items) {
                    const SDL_FRect r{x + float(i % cols) * cell, y + float(i / cols) * cell, cell - 2 * s_, cell - 2 * s_};
                    if (r.y + r.h >= view_.y - cell && r.y <= view_.y + view_.h + cell) {
                        bool hot = false;
                        if (ui_.hotspot(r, &hot) && it.enabled) push({EditorAction::PaletteItem, it.id});
                        view.drawIcon(it.icon, r, ui_);
                        if (it.selected) ui_.outline(r, theme::kAccent, 2);
                    }
                    ++i;
                }
                y += float((i + cols - 1) / cols) * cell + 4 * s_;

            }
            y += 6 * s_;
        }
        if (!m.properties.empty()) {
            ui_.text(render::tr("Properties"), x, y, theme::kTitle, ui_.bodyScale);
            y += ui_.textHeight(ui_.bodyScale) + 4 * s_;
            fields(m.properties, x, y, w, false);
        }
    }
    paletteContentH_ = y - y0 + 8 * s_;
    ui_.endScroll();
}

// The Mission tab (the mission layer): the summary, the rules and conditions as sentences, the selected row in full
// with its controls, the buttons.
void EditorPlainChrome::mission(const editor::EditorModel& m, float x, float& y, float w) {
    if (!m.scriptSummary.empty()) {
        y += ui_.wrapped(m.scriptSummary, {x, y, w, 400 * s_}, theme::kDim, sm()) + 6 * s_;
    }
    if (*m.pickHint) {
        y += ui_.wrapped(render::tr(m.pickHint), {x, y, w, 200 * s_}, theme::kAccent, sm()) + 6 * s_;
    }
    const float rh = std::round(ui_.textHeight(sm()) + 8 * s_);
    const editor::ScriptRow* sel = nullptr;
    for (const editor::ScriptRow& r : m.scriptRows) {
        if (r.header) {
            y += 4 * s_;
            ui_.text(r.text, x, y, theme::kTitle, ui_.bodyScale);
            y += ui_.textHeight(ui_.bodyScale) + 4 * s_;
            continue;
        }
        if (r.selected) sel = &r;
        const std::string label = r.tag + "  " + r.text;
        const SDL_FRect row{x, y, w, rh};
        if (ui_.button(row, ui_.ellipsize(label, w - 10 * s_, sm()), r.selected ? ButtonStyle::Primary : ButtonStyle::Subtle, true, sm()))
            push({EditorAction::ScriptRow, r.id});
        if (r.problem) ui_.outline(row, theme::kBad, 2);
        else if (r.generic) ui_.outline(row, theme::kDim, 1);
        y += rh + 2 * s_;
    }
    y += 6 * s_;
    if (sel) {
        y += ui_.wrapped(sel->tag + "  " + sel->text, {x, y, w, 400 * s_}, theme::kText, sm()) + 8 * s_;
    }
    // A message text: the same language tabs as the Map tab's texts.
    for (const Field& f : m.scriptFields)
        if (f.kind == Field::LocalizedText) {
            const auto& langs = editor::kLanguageTabs;
            const float lw = w / float(std::size(langs));
            for (int l = 0; l < int(std::size(langs)); ++l)
                if (ui_.button({x + float(l) * lw, y, lw - 2 * s_, std::round(ui_.textHeight(sm()) + 6 * s_)}, langs[l],
                               l == f.value ? ButtonStyle::Primary : ButtonStyle::Subtle, true, sm()))
                    push({EditorAction::Language, 0, l});
            y += std::round(ui_.textHeight(sm()) + 12 * s_);
            break;
        }
    fields(m.scriptFields, x, y, w, false);
    const float bh = std::round(ui_.textHeight(sm()) + 10 * s_);
    for (const editor::ToolInfo& b : m.scriptButtons) {
        if (ui_.button({x, y, w, bh}, ui_.ellipsize(render::tr(b.label), w - 10 * s_, sm()), ButtonStyle::Normal, b.enabled, sm()))
            push({EditorAction::ScriptButton, b.id});
        y += bh + 3 * s_;
    }
}

void EditorPlainChrome::copies(const editor::EditorModel& m, EditorView& view, float x, float& y, float w) {
    // The copied parts (most recent first) and the stamps: thumbnails with their size; click = paste.
    ui_.wrapped(render::tr("Select a part with M, then Ctrl+C. Click a part to paste it; R turns it, F mirrors it, Esc drops it."),
                {x, y, w, 400}, theme::kDim, sm());
    y += ui_.wrapped(render::tr("Select a part with M, then Ctrl+C. Click a part to paste it; R turns it, F mirrors it, Esc drops it."),
                     {x, y, w, 400}, theme::kDim, sm(), 0, false) + 8 * s_;
    for (const editor::PaletteGroup& g : m.clips) {
        ui_.text(render::tr(g.label), x, y, theme::kTitle, ui_.bodyScale);
        y += ui_.textHeight(ui_.bodyScale) + 4 * s_;
        if (g.items.empty()) {
            ui_.text(render::tr(g.id == 1 ? "Nothing copied yet." : "No stamps yet."), x, y, theme::kDim, sm());
            y += ui_.textHeight(sm()) + 8 * s_;
            continue;
        }
        const float cell = std::round(std::max(64 * s_, w / 3));
        const int cols = std::max(1, int(w / cell));
        const float th = ui_.textHeight(sm());
        int i = 0;
        for (const editor::PaletteItem& it : g.items) {
            const SDL_FRect r{x + float(i % cols) * cell, y + float(i / cols) * (cell + th + 4 * s_), cell - 4 * s_, cell - 4 * s_};
            bool hot = false;
            if (ui_.hotspot(r, &hot)) push({EditorAction::ClipItem, it.id});
            ui_.fill(r, {0, 0, 0, 160});
            view.drawIcon(it.icon, r, ui_);
            if (!it.enabled) ui_.fill(r, {0, 0, 0, 140});
            if (it.selected) ui_.outline(r, theme::kAccent, 2);
            ui_.text(ui_.ellipsize(g.id == 2 ? trd(it.label) : trd(it.note), cell - 4 * s_, sm()), r.x + r.w / 2, r.y + r.h + 2 * s_,
                     it.enabled ? theme::kText : theme::kDisabled, sm(), Align::Centre);
            ++i;
        }
        y += float((i + cols - 1) / cols) * (cell + th + 4 * s_) + 8 * s_;
    }
    if (!m.clipFields.empty()) {
        fields(m.clipFields, x, y, w, false);
        for (const editor::Field& f : m.clipFields)
            if (f.id == 621 && f.value) {  // a stamp: Delete
                const float bh = std::round(ui_.textHeight(ui_.bodyScale) + 8 * s_);
                for (const editor::PaletteGroup& g : m.clips)
                    for (const editor::PaletteItem& it : g.items)
                        if (it.selected && g.id == 2 && ui_.button({x, y, w, bh}, render::tr("Delete stamp"), ButtonStyle::Normal, true, ui_.bodyScale))
                            push({EditorAction::StampDelete, it.id});
                y += bh + 4 * s_;
            }
    }
}

void EditorPlainChrome::issues(const editor::EditorModel& m, const SDL_FRect& r) {
    ui_.panel(r);
    const float head = ui_.textHeight(ui_.bodyScale) + 8 * s_;
    ui_.text(render::trf("Check: %d errors, %d warnings", m.errors, m.warnings), r.x + 6 * s_, r.y + 4 * s_,
             m.errors ? theme::kBad : theme::kAccent, ui_.bodyScale);
    const SDL_FRect list{r.x, r.y + head, r.w, r.h - head - 2 * s_};
    float y = ui_.beginScroll(list, issuesScroll_, issuesContentH_);
    const float y0 = y, lh = ui_.textHeight(sm());
    for (std::size_t i = 0; i < m.issues.size(); ++i) {
        const editor::Issue& is = m.issues[i];
        const Colour c = is.severity == editor::Issue::Error ? theme::kBad : is.severity == editor::Issue::Warning ? theme::kAccent : theme::kDim;
        // Long lines wrap (they were cut off and tiny before).
        const std::vector<std::string> lines = ui_.textLines(trArgs(is.text, is.args), list.w - 18 * s_, sm());
        const SDL_FRect row{list.x + 4 * s_, y, list.w - 14 * s_, float(std::max<std::size_t>(1, lines.size())) * lh + 4 * s_};
        bool hot = false;
        if (ui_.hotspot(row, &hot) && is.located) push({EditorAction::JumpTo, editor::ItemId(i)});
        float ly = row.y + 2 * s_;
        for (const std::string& l : lines) {
            ui_.text(l, row.x, ly, c, sm());
            ly += lh;
        }
        y += row.h + 2 * s_;
    }
    issuesContentH_ = y - y0;
    ui_.endScroll();
}

void EditorPlainChrome::dialog(const editor::EditorModel& m, EditorView& view) {
    const editor::Dialog& d = m.dialog;
    const bool big = d.kind == editor::Dialog::Browser || d.kind == editor::Dialog::Generator;
    const bool pic = d.preview.kind != editor::IconRef::None;
    if (d.kind != lastDialog_) {
        // A new dialog: an estimate until the first frame measured it.
        lastDialog_ = d.kind;
        dialogScroll_ = 0;
        dialogContentH_ = float(d.fields.size()) * (std::max(24 * s_, ui_.textHeight(ui_.textScale) + 8 * s_) + 4 * s_) + 8 * s_;
    }
    const float w = std::min(float(w_) - 40, (big ? 820 : 600) * s_);
    // Small dialogs fit their content (measured on the previous frame); lists and previews take the large size.
    const float textH = d.text.empty() ? 0 : ui_.wrapped(trArgs(d.text.c_str(), d.textArgs), {0, 0, w - 32 * s_, 4000}, theme::kText, ui_.bodyScale, 0, false);
    const float want = 40 * s_ + ui_.textHeight(ui_.textScale * 1.3f) + textH + dialogContentH_ + 80 * s_;
    const float h = std::min(float(h_) - 40, big || pic ? 640 * s_ : std::max(200 * s_, want));
    const SDL_FRect box{std::round((float(w_) - w) / 2), std::round((float(h_) - h) / 2), w, h};
    ui_.fill({0, 0, float(w_), float(h_)}, {0, 0, 0, 140});
    ui_.panel(box);
    ui_.text(render::tr(d.title), box.x + 16 * s_, box.y + 12 * s_, theme::kTitle, ui_.textScale * 1.3f);
    float y = box.y + 20 * s_ + ui_.textHeight(ui_.textScale * 1.3f);
    if (!d.text.empty()) {
        const std::string t = trArgs(d.text.c_str(), d.textArgs);
        const SDL_FRect tr{box.x + 16 * s_, y, w - 32 * s_, 200 * s_};
        y += ui_.wrapped(t, tr, theme::kText, ui_.bodyScale) + 10 * s_;
    }
    const float bh = std::round(std::max(28 * s_, ui_.textHeight(ui_.textScale) + 10 * s_));
    // With a preview: the fields and lists on the left, the picture and its lines on the right.
    const float previewW = pic ? std::round(w * 0.38f) : 0;
    const SDL_FRect content{box.x + 12 * s_, y, w - 24 * s_ - previewW, box.y + h - y - bh - 24 * s_};
    float cy = ui_.beginScroll(content, dialogScroll_, dialogContentH_);
    const float cy0 = cy;
    fields(d.fields, content.x + 4 * s_, cy, content.w - 20 * s_, true);
    const float rh = std::round(ui_.textHeight(ui_.bodyScale) + 8 * s_);
    for (const editor::PaletteGroup& g : d.lists) {
        ui_.text(render::tr(g.label), content.x + 4 * s_, cy, theme::kTitle, ui_.bodyScale);
        cy += ui_.textHeight(ui_.bodyScale) + 6 * s_;
        for (const editor::PaletteItem& it : g.items) {
            const SDL_FRect r{content.x + 4 * s_, cy, content.w - 20 * s_, rh};
            if (r.y + r.h >= content.y - rh && r.y <= content.y + content.h + rh) {
                const std::string label = it.label + (it.note.empty() ? std::string() : "   (" + trd(it.note) + ")");
                if (ui_.button(r, ui_.ellipsize(label, r.w - 12 * s_, ui_.bodyScale), it.selected ? ButtonStyle::Primary : ButtonStyle::Subtle, true,
                               ui_.bodyScale))
                    push({EditorAction::BrowserRow, it.id});
            }
            cy += rh + 2 * s_;
        }
        cy += 6 * s_;
    }
    if (d.kind == editor::Dialog::Browser && d.lists.empty())
        ui_.text(render::tr("No map matches the search."), content.x + 4 * s_, cy, theme::kDim, ui_.bodyScale), cy += rh;
    dialogContentH_ = cy - cy0 + 8 * s_;
    ui_.endScroll();
    if (pic) {
        const SDL_FRect pr{box.x + w - previewW - 12 * s_, y, previewW, previewW};
        ui_.fill(pr, {0, 0, 0, 200});
        view.drawIcon(d.preview, pr, ui_);
        float py = pr.y + pr.h + 8 * s_;
        for (const std::string& l : d.previewLines) {
            if (py > box.y + h - bh - 30 * s_) break;
            py += ui_.wrapped(trd(l), {pr.x, py, pr.w, 200 * s_}, l.rfind("! ", 0) == 0 ? theme::kBad : theme::kDim, sm()) + 4 * s_;
        }
    }
    if (d.progress > 0) ui_.fill({box.x + 16 * s_, box.y + h - bh - 26 * s_, (w - 32 * s_) * d.progress, 4 * s_}, theme::kAccent);
    // Buttons: as wide as their labels.
    float bx = box.x + w - 16 * s_;
    for (auto it = d.buttons.rbegin(); it != d.buttons.rend(); ++it) {
        const std::string label = render::tr(it->label);
        const float bw = std::max(110 * s_, ui_.textWidth(label, ui_.textScale) + 28 * s_);
        bx -= bw;
        if (ui_.button({bx, box.y + h - bh - 14 * s_, bw, bh}, label, it == d.buttons.rend() - 1 ? ButtonStyle::Primary : ButtonStyle::Normal,
                       it->enabled, ui_.textScale))
            push({EditorAction::DialogButton, it->id});
        bx -= 8 * s_;
    }
    if (ui_.takeBack()) push({EditorAction::DialogButton, 1101});  // Cancel
}

void EditorPlainChrome::draw(const editor::EditorModel& m, EditorView& view, const SDL_FRect& camCells) {
    Ui::ModernScope modern(ui_);
    // All the editor's text follows s_ (UI scale x display density): no fixed small sizes any more.
    ui_.textScale = std::max(1.0f, s_ * 0.95f);
    ui_.bodyScale = std::max(1.0f, s_ * 0.9f);
    const bool modal = m.dialog.kind != editor::Dialog::None;
    if (modal) ui_.holdInput();
    const editor::EditorLayout& l = layout_;
    // Top bar: the title and the actions.
    ui_.fill({0, 0, float(w_), l.viewport.y}, {34, 24, 16, 255});
    std::string title = m.title.empty() ? std::string(render::tr("Map editor")) : m.title;
    if (m.modified) title += " *";
    const float titleW = std::min(260 * s_, float(w_) * 0.2f);
    ui_.text(ui_.ellipsize(title, titleW, ui_.textScale), 10 * s_, (l.viewport.y - ui_.textHeight(ui_.textScale)) / 2, theme::kTitle, ui_.textScale);
    float bx = titleW + 20 * s_;
    // The buttons share the bar: a smaller text when the window is narrow, never cut off.
    float bs = ui_.bodyScale;
    {
        float total = 0;
        for (const editor::ToolInfo& a : m.actions) total += ui_.textWidth(render::tr(a.label), bs) + 22 * s_;
        if (total > float(w_) - bx - 8) bs = std::max(0.85f, bs * (float(w_) - bx - 8) / total);
    }
    for (const editor::ToolInfo& a : m.actions) {
        const std::string label = render::tr(a.label);
        const float bw = ui_.textWidth(label, bs) + 18 * s_;
        if (bx + bw > float(w_) - 8) break;
        if (ui_.button({bx, 5 * s_, bw, l.viewport.y - 10 * s_}, label, a.id == 1007 ? ButtonStyle::Primary : ButtonStyle::Normal, a.enabled, bs))
            push({a.id == 1000 ? EditorAction::New : a.id == 1001 ? EditorAction::Open : a.id == 1002 ? EditorAction::Save
                : a.id == 1003 ? EditorAction::SaveCopy : a.id == 1004 ? EditorAction::Undo : a.id == 1005 ? EditorAction::Redo
                : a.id == 1006 ? EditorAction::Validate : a.id == 1007 ? EditorAction::Test : a.id == 1009 ? EditorAction::Generate
                : a.id == 1010 ? EditorAction::Resize : a.id == 1011 ? EditorAction::Share : a.id == 1012 ? EditorAction::AiAssistant
                : EditorAction::Close});
        bx += bw + 4 * s_;
    }
    // Left: tools, tool options, symmetry, layers.
    const editor::RectF& lp = l.panels[1];
    ui_.fill({lp.x, lp.y, lp.w, lp.h}, {26, 18, 12, 255});
    float y = lp.y + 8 * s_;
    const float tw = (lp.w - 16 * s_) / 2, th = std::round(ui_.textHeight(sm()) + 8 * s_);
    for (std::size_t i = 0; i < m.tools.size(); ++i) {
        const editor::ToolInfo& t = m.tools[i];
        const SDL_FRect r{lp.x + 8 * s_ + float(i % 2) * tw, y + float(i / 2) * (th + 2 * s_), tw - 4 * s_, th};
        const std::string label = std::string(render::tr(t.label)) + "  " + t.shortcut;
        if (ui_.button(r, ui_.ellipsize(label, r.w - 8 * s_, sm()), t.active ? ButtonStyle::Primary : ButtonStyle::Normal, t.enabled, sm()))
            push({EditorAction::Tool, t.id});
    }
    y += float((m.tools.size() + 1) / 2) * (th + 2 * s_) + 10 * s_;
    const float fw = lp.w - 16 * s_;
    fields(m.toolOptions, lp.x + 8 * s_, y, fw, false);
    y += 6 * s_;
    fields(m.symmetry, lp.x + 8 * s_, y, fw, false);
    y += 6 * s_;
    fields(m.layers, lp.x + 8 * s_, y, fw, false);
    // Right: the palette / map settings and the issues list, the overview at the bottom.
    const editor::RectF& rp = l.panels[2];
    ui_.fill({rp.x, rp.y, rp.w, rp.h}, {26, 18, 12, 255});
    const float issuesH = std::round(std::max(130 * s_, ui_.textHeight(sm()) * 7));
    if (m.paletteTab == 3 && !copiesTab_) {
        // The Mission tab takes the overview's room too: the rules, the selected record's controls and the buttons.
        const float bottom = l.panels[3].y;
        const float palH3 = bottom - rp.y - issuesH - 16 * s_;
        palette(m, view, {rp.x, rp.y + 6 * s_, rp.w, palH3});
        issues(m, {rp.x + 6 * s_, rp.y + palH3 + 10 * s_, rp.w - 12 * s_, issuesH});
    } else {
    const float palH = l.overview.y - rp.y - issuesH - 16 * s_;
    palette(m, view, {rp.x, rp.y + 6 * s_, rp.w, palH});
    issues(m, {rp.x + 6 * s_, rp.y + palH + 10 * s_, rp.w - 12 * s_, issuesH});
    }
    if (m.paletteTab != 3 || copiesTab_) {
    const SDL_FRect ov{l.overview.x, l.overview.y, l.overview.w, l.overview.h};
    ui_.fill(ov, {0, 0, 0, 255});
    view.drawOverview(ov, camCells);
    bool hot = false;
    if (ui_.hotspot(ov, &hot)) {
        float cx = 0, cy = 0;
        if (view.overviewToCell(ov, ui_.mouseX(), ui_.mouseY(), cx, cy)) push({EditorAction::CentreOn, 0, 0, {}, cx, cy});
    }
    }
    // Bottom: the status line and the last message.
    const editor::RectF& bp = l.panels[3];
    ui_.fill({bp.x, bp.y, bp.w, bp.h}, {34, 24, 16, 255});
    std::string status;
    if (*m.status) status = trArgs(m.status, m.statusArgs);
    status += "   " + std::to_string(m.width) + " x " + std::to_string(m.height) + "   " + m.tileset;
    if (!m.where.empty()) status += "   " + m.where;
    const float sy = bp.y + (bp.h - ui_.textHeight(sm())) / 2;
    const std::string msg = m.message.empty() ? std::string() : trd(m.message);
    const float msgW = msg.empty() ? 0 : std::min(ui_.textWidth(msg, sm()), float(w_) * 0.5f);
    ui_.text(ui_.ellipsize(status, float(w_) - msgW - 40 * s_, sm()), 10 * s_, sy, theme::kDim, sm());
    if (!msg.empty()) ui_.text(ui_.ellipsize(msg, msgW + 1, sm()), float(w_) - 10 * s_, sy, theme::kAccent, sm(), Align::Right);
    if (modal) {
        ui_.restoreInput();
        dialog(m, view);
    } else {
        lastDialog_ = editor::Dialog::None;
    }
}

}  // namespace d2k::platform
