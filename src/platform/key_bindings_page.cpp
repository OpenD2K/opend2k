#include "platform/key_bindings_page.hpp"

#include "platform/settings.hpp"
#include "platform/ui.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace d2k::platform {
namespace {
using render::tr;
using render::trf;

std::string actionLabel(KeyAction a) {
    if (const int g = groupOf(a)) return trf("Control group %d", g);
    return tr(keyActionInfo(a).label);
}

std::string keyText(KeyChord c) {
    if (!c.valid()) return "-";
    std::string n = chordName(c);
    if (c.shift) n = std::string(tr("Shift")) + "+" + n.substr(6);
    return n;
}

// The two keys a row shows: the player's own slots, or the defaults of the scheme in use.
std::array<KeyChord, kKeySlots> slotsOf(const KeyMap& m, KeyAction a, bool modern) {
    if (m[a].custom) return m[a].keys;
    std::array<KeyChord, kKeySlots> out{};
    const std::vector<KeyChord> now = actionChords(m, a, modern);
    for (std::size_t i = 0; i < now.size() && i < out.size(); ++i) out[i] = now[i];
    return out;
}

bool modifierOnly(SDL_Scancode sc) {
    return sc == SDL_SCANCODE_LSHIFT || sc == SDL_SCANCODE_RSHIFT || sc == SDL_SCANCODE_LCTRL || sc == SDL_SCANCODE_RCTRL ||
           sc == SDL_SCANCODE_LALT || sc == SDL_SCANCODE_RALT || sc == SDL_SCANCODE_LGUI || sc == SDL_SCANCODE_RGUI ||
           sc == SDL_SCANCODE_CAPSLOCK || sc == SDL_SCANCODE_MODE;
}

std::string conflictNames(const std::vector<KeyConflict>& cs) {
    std::string out;
    for (const KeyConflict& c : cs) {
        if (!out.empty()) out += ", ";
        out += actionLabel(c.b) + " (" + tr(keyConflictWhereName(c.where)) + ")";
    }
    return out;
}

// A small modal box in the middle of `area`: title, one or two lines, then `n` buttons; returns the button hit (-1 none).
int modalBox(Ui& ui, const SDL_FRect& area, float rowH, const std::string& title, const std::string& line,
             const std::vector<std::string>& buttons) {
    const float ts = ui.textScale, th = ui.textHeight(ts), pad = std::round(th * 0.8f);
    const float w = std::min(area.w - 2 * pad, std::max(th * 26, area.w * 0.8f));
    const SDL_FRect textR{0, 0, w - 2 * pad, 1e6f};
    const float lineH = ui.wrapped(line, textR, theme::kText, ts, 0, false);
    const float h = pad + th + pad * 0.6f + lineH + pad + rowH + pad;
    const SDL_FRect box{std::round(area.x + (area.w - w) / 2), std::round(area.y + (area.h - h) / 2), std::round(w), std::round(h)};
    ui.fill({area.x, area.y, area.w, area.h}, Colour{0, 0, 0, 120});
    ui.panel(box, Colour{38, 26, 16, 245});
    ui.text(ui.ellipsize(title, w - 2 * pad, ts), box.x + w / 2, box.y + pad, theme::kTitle, ts, Align::Centre);
    ui.wrapped(line, {box.x + pad, box.y + pad + th + pad * 0.6f, w - 2 * pad, lineH + 2}, theme::kText, ts, 0, true);
    const int n = int(buttons.size());
    const float bgap = std::round(pad * 0.5f), bw = (w - 2 * pad - (n - 1) * bgap) / n;
    int hit = -1;
    for (int i = 0; i < n; ++i) {
        const SDL_FRect b{box.x + pad + i * (bw + bgap), box.y + h - pad - rowH, bw, rowH};
        if (ui.button(b, ui.ellipsize(buttons[std::size_t(i)], bw - 8, ts), i == 0 ? ButtonStyle::Primary : ButtonStyle::Normal))
            hit = i;
    }
    return hit;
}

std::string padText(PadChord c) { return c.valid() ? padChordName(c) : std::string("-"); }

std::string padTargetLabel(int t) {
    return t >= 1000 ? std::string(tr(padActionInfo(PadAction(t - 1000)).label)) : actionLabel(KeyAction(t));
}

PadChord& padTarget(PadMap& m, int t) { return t >= 1000 ? m[PadAction(t - 1000)] : m[KeyAction(t)]; }

void bind(Settings& s, KeyEditorState& st, KeyAction a, int slot, KeyChord c) {
    const bool modern = s.controls == Settings::Controls::Modern;
    if (keyIgnoresShift(a)) c.shift = false;
    const std::vector<KeyConflict> cs = conflictsFor(s.keys, modern, a, c);
    st.capture = KeyAction::None;
    if (cs.empty()) {
        setActionKey(s.keys, modern, a, slot, c);
        st.message = trf("%s: %s", actionLabel(a).c_str(), keyText(c).c_str());
        return;
    }
    st.askAction = a;  // ask: swap / clear the other / keep both / cancel
    st.askSlot = slot;
    st.askChord = c;
}
}  // namespace

void keyBindingsEditor(Ui& ui, Settings& s, KeyEditorState& st, const SDL_FRect& area, float rowH, float gap) {
    const bool modern = s.controls == Settings::Controls::Modern;
    const float ts = ui.textScale, th = ui.textHeight(ts);
    // The capture: the key pressed this frame (before any widget sees the frame's input).
    if (st.capture != KeyAction::None) {
        SDL_Scancode sc = SDL_SCANCODE_UNKNOWN;
        SDL_Keymod mod = 0;
        if (ui.takeKeyPress(sc, mod)) {
            if (sc == SDL_SCANCODE_ESCAPE) {
                st.capture = KeyAction::None;
            } else if (sc == SDL_SCANCODE_BACKSPACE || sc == SDL_SCANCODE_DELETE) {
                clearActionKey(s.keys, modern, st.capture, st.slot);
                st.message = trf("%s: no key", actionLabel(st.capture).c_str());
                st.capture = KeyAction::None;
            } else if (mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) {
                if (!modifierOnly(sc)) st.message = tr("Ctrl, Alt and Cmd combinations are kept for other shortcuts.");
            } else if (!modifierOnly(sc)) {
                bind(s, st, st.capture, st.slot, KeyChord{sc, (mod & SDL_KMOD_SHIFT) != 0});
            }
        }
        ui.takeBack();  // (Esc / Backspace were the capture's)
        ui.takeActivate();
    } else {
        SDL_Scancode sc;
        SDL_Keymod mod;
        ui.takeKeyPress(sc, mod);  // (keys pressed outside the capture mean nothing here)
    }
    // The gamepad capture: the gamepad layer hands the next press to padCapture() (platform/gamepad_bindings.hpp).
    if (st.padCapture >= 0) {
        PadCapture& cap = padCapture();
        SDL_Scancode sc = SDL_SCANCODE_UNKNOWN;
        SDL_Keymod mod = 0;
        const bool keyed = st.capture == KeyAction::None && ui.takeKeyPress(sc, mod);
        if (cap.got.valid()) {
            padTarget(s.pad, st.padCapture) = cap.got;
            st.message = trf("%s: %s", padTargetLabel(st.padCapture).c_str(), padText(cap.got).c_str());
            cap = {};
            st.padCapture = -1;
        } else if (keyed && (sc == SDL_SCANCODE_BACKSPACE || sc == SDL_SCANCODE_DELETE)) {
            padTarget(s.pad, st.padCapture) = {};
            st.message = trf("%s: no button", padTargetLabel(st.padCapture).c_str());
            cap = {};
            st.padCapture = -1;
        } else if ((keyed && sc == SDL_SCANCODE_ESCAPE) || SDL_GetTicks() - st.padCaptureAt > 8000) {
            cap = {};
            st.padCapture = -1;
        } else {
            cap.wanted = true;
        }
        ui.takeBack();
        ui.takeActivate();
    }
    const bool busy = st.busy();
    if (busy) ui.holdInput();

    // Row 1: the preset | Reset to defaults.
    const float bw = std::min(area.w * 0.34f, std::max(th * 9, ui.textWidth(tr("Reset to defaults"), ts) + th * 2));
    const KeyPreset active = activeKeyPreset(s.keys);
    std::vector<std::string> names = {tr("Default"), tr("Original"), tr("Modern"), "WASD"};
    if (active == KeyPreset::Custom) names.push_back(tr("Custom"));
    int pick = static_cast<int>(active);
    const SDL_FRect presetR{area.x, area.y, area.w - bw - gap * 4, rowH};
    if (ui.choice(presetR, tr("Key preset"), pick, names) && pick != static_cast<int>(KeyPreset::Custom)) {
        s.keys = keyPreset(static_cast<KeyPreset>(pick));
        if (pick == static_cast<int>(KeyPreset::Wasd)) {
            std::string moved;
            for (const KeyMove& mv : wasdMoves())
                moved += (moved.empty() ? "" : ", ") + actionLabel(mv.action) + " " + keyText(mv.from) + " -> " + keyText(mv.to);
            st.message = trf("W A S D scroll the camera (the arrows too). Moved: %s.", moved.c_str());
        } else if (pick == static_cast<int>(KeyPreset::Default)) {
            st.message = tr("The keys of the mouse controls in use (Original or Modern).");
        } else {
            st.message = trf("The %s controls' keys, whatever the mouse controls.", names[std::size_t(pick)].c_str());
        }
        st.scroll = 0;
    }
    if (ui.button({area.x + area.w - bw, area.y, bw, rowH}, tr("Reset to defaults"), ButtonStyle::Normal,
                  s.keys.customised() || activePadPreset(s.pad) != PadPreset::Default)) {
        s.keys = KeyMap{};
        s.pad = padPreset(PadPreset::Default);
        st.message = tr("Every key and gamepad button is back to its default.");
    }
    // Row 2: the note / hint, the conflict count.
    const std::vector<KeyConflict> conflicts = findKeyConflicts(s.keys, modern);
    {
        const float y = area.y + rowH + gap + std::round((rowH - th) / 2);
        std::string right;
        if (!conflicts.empty()) right = conflicts.size() == 1 ? std::string(tr("1 conflict")) : trf("%d conflicts", int(conflicts.size()));
        const float rw = right.empty() ? 0 : ui.textWidth(right, ts) + th;
        const std::string note = st.message.empty() ? std::string(tr("Click a key to change it: Esc cancels, Backspace clears.")) : st.message;
        ui.text(ui.ellipsize(note, area.w - rw - th, ts), area.x + th * 0.4f, y, theme::kDim, ts);
        if (!right.empty()) ui.text(right, area.x + area.w - th * 0.4f, y, theme::kBad, ts, Align::Right);
    }

    // The list (scrolls): a header per category, then label | key 1 | key 2.
    const float listY = area.y + 2 * (rowH + gap) + gap;
    const SDL_FRect view{area.x, listY, area.w - std::max(6.0f, th * 0.4f) - 2, area.y + area.h - listY};
    int rows = 0;
    KeyCategory cat = KeyCategory::Groups;
    bool first = true;
    for (const KeyActionInfo& info : keyActions()) {
        if (first || info.category != cat) ++rows;
        first = false;
        cat = info.category;
        ++rows;
    }
    rows += 3 + int(padActions().size());  // the Gamepad section: header, preset, TV mode, its actions
    const float contentH = rows * (rowH + gap) + gap;
    float y = ui.beginScroll(view, st.scroll, contentH, std::max(6.0f, th * 0.4f));
    const float keyW = std::round(view.w * 0.19f), labelW = view.w - 3 * keyW - 3 * gap * 3;
    const std::vector<PadConflict> padConflicts = findPadConflicts(s.pad);
    auto padButton = [&](int target, float rowY) {
        const SDL_FRect pr{view.x + labelW + gap * 3 + 2 * (keyW + gap * 3), rowY, keyW, rowH};
        const bool waiting = st.padCapture == target;
        const PadChord c = padTarget(s.pad, target);
        bool clash = false;
        for (const PadConflict& pc : padConflicts) clash = clash || (pc.chord == c && c.valid());
        const std::string txt = waiting ? std::string(tr("Press a button...")) : padText(c);
        if (ui.button(pr, ui.ellipsize(txt, keyW - 6, ts), waiting ? ButtonStyle::Primary : clash ? ButtonStyle::Subtle : ButtonStyle::Normal)) {
            st.padCapture = target;
            st.padCaptureAt = SDL_GetTicks();
            st.capture = KeyAction::None;
            padCapture() = {};
            st.message.clear();
        }
        if (clash && !waiting) ui.outline(pr, theme::kBad, 1);
    };
    first = true;
    for (const KeyActionInfo& info : keyActions()) {
        if (first || info.category != cat) {
            ui.text(tr(keyCategoryName(info.category)), view.x + th * 0.3f, y + std::round((rowH - th) / 2), theme::kAccent, ts);
            // Column heads: the two keys, the gamepad button.
            ui.text(tr("Keyboard"), view.x + labelW + gap * 3 + keyW + gap * 1.5f, y + std::round((rowH - th) / 2), theme::kDim, ts, Align::Centre);
            ui.text(tr("Gamepad"), view.x + labelW + gap * 3 + 2 * (keyW + gap * 3) + keyW / 2, y + std::round((rowH - th) / 2), theme::kDim, ts,
                    Align::Centre);
            ui.fill({view.x, y + rowH - 1, view.w, 1}, Colour{theme::kEdge.r, theme::kEdge.g, theme::kEdge.b, 120});
            y += rowH + gap;
        }
        first = false;
        cat = info.category;
        const KeyAction a = info.action;
        std::vector<KeyConflict> mine;
        for (const KeyConflict& c : conflicts)
            if (c.a == a || c.b == a) mine.push_back(KeyConflict{a, c.a == a ? c.b : c.a, c.chord, c.where});
        const SDL_FRect labelR{view.x, y, labelW, rowH};
        if (y + rowH >= view.y && y <= view.y + view.h) {
            ui.fill(labelR, Colour{0, 0, 0, 60});
            std::string label = actionLabel(a);
            if (s.keys[a].custom) label += " *";
            const Colour lc = !mine.empty() ? theme::kBad : theme::kText;
            ui.text(ui.ellipsize(label, labelW - th, ts), view.x + th * 0.5f, y + std::round((rowH - th) / 2), lc, ts);
            if (!mine.empty()) ui.describe(labelR, trf("Same key as: %s", conflictNames(mine).c_str()));
            else if (info.original) ui.describe(labelR, tr("A key of the original game."));
        }
        const std::array<KeyChord, kKeySlots> keys = slotsOf(s.keys, a, modern);
        for (int k = 0; k < kKeySlots; ++k) {
            const SDL_FRect kr{view.x + labelW + gap * 3 + k * (keyW + gap * 3), y, keyW, rowH};
            const bool waiting = st.capture == a && st.slot == k;
            const std::string txt = waiting ? std::string(tr("Press a key...")) : keyText(keys[std::size_t(k)]);
            if (ui.button(kr, ui.ellipsize(txt, keyW - 6, ts), waiting ? ButtonStyle::Primary : ButtonStyle::Normal)) {
                st.startCapture(a, k);
                st.message.clear();
            }
        }
        padButton(int(a), y);
        y += rowH + gap;
    }
    // The Gamepad section (docs/gamepad.md): the preset, TV mode and the gamepad-only actions.
    ui.text(tr("Gamepad"), view.x + th * 0.3f, y + std::round((rowH - th) / 2), theme::kAccent, ts);
    if (!padConflicts.empty())
        ui.text(padConflicts.size() == 1 ? std::string(tr("1 button conflict")) : trf("%d button conflicts", int(padConflicts.size())),
                view.x + view.w - th * 0.4f, y + std::round((rowH - th) / 2), theme::kBad, ts, Align::Right);
    ui.fill({view.x, y + rowH - 1, view.w, 1}, Colour{theme::kEdge.r, theme::kEdge.g, theme::kEdge.b, 120});
    y += rowH + gap;
    {
        const PadPreset pp = activePadPreset(s.pad);
        std::vector<std::string> pn = {tr(padPresetName(PadPreset::Default)), tr(padPresetName(PadPreset::Ps1))};
        if (pp == PadPreset::Custom) pn.push_back(tr(padPresetName(PadPreset::Custom)));
        int pick = static_cast<int>(pp);
        if (ui.choice({view.x, y, view.w, rowH}, tr("Gamepad preset"), pick, pn) && pick != static_cast<int>(PadPreset::Custom)) {
            s.pad = padPreset(static_cast<PadPreset>(pick));
            st.message = pick == static_cast<int>(PadPreset::Ps1)
                             ? std::string(tr("PS1-style: L1 + face buttons select teams 1-4, L2 + face assigns, R2 scatter, R1 slow cursor, Select the ring, L3 the build ring."))
                             : std::string(tr("Default: D-pad groups 1-4, LB the ring, RB the build ring, LT / RT zoom."));
        }
        y += rowH + gap;
        int tv = static_cast<int>(s.tvMode);
        if (ui.choice({view.x, y, view.w, rowH}, tr("TV mode"), tv, {tr("Auto"), tr("Off"), tr("On")}))
            s.tvMode = static_cast<Settings::TvMode>(tv);
        ui.describe({view.x, y, view.w, rowH}, tr("Larger panel, text, cursor and button hints for a TV. Auto: on Android TV, and "
                                                  "in fullscreen wider than 1600 pixels while a gamepad is in use."));
        y += rowH + gap;
    }
    for (const PadActionInfo& info : padActions()) {
        const SDL_FRect labelR{view.x, y, labelW, rowH};
        if (y + rowH >= view.y && y <= view.y + view.h) {
            ui.fill(labelR, Colour{0, 0, 0, 60});
            ui.text(ui.ellipsize(tr(info.label), labelW - th, ts), view.x + th * 0.5f, y + std::round((rowH - th) / 2), theme::kText, ts);
        }
        padButton(1000 + int(info.action), y);
        y += rowH + gap;
    }
    ui.endScroll();
    if (busy) ui.restoreInput();

    // The capture box / the conflict question (above the list).
    if (st.padCapture >= 0) {
        const int hit = modalBox(ui, area, rowH, trf("Press a gamepad button for: %s", padTargetLabel(st.padCapture).c_str()),
                                 tr("Hold a shoulder button first for a combination (PS1-style teams). Esc or 8 seconds "
                                    "cancel, Backspace clears."),
                                 {tr("Cancel")});
        if (hit == 0) {
            st.padCapture = -1;
            padCapture() = {};
        }
        ui.takeActivate();
    } else if (st.capture != KeyAction::None) {
        const int hit = modalBox(ui, area, rowH, trf("Press a key for: %s", actionLabel(st.capture).c_str()),
                                 tr("Esc cancels, Backspace or Delete clears this key."), {tr("Cancel")});
        if (hit == 0) st.capture = KeyAction::None;
        ui.takeActivate();
    } else if (st.askAction != KeyAction::None) {
        const std::vector<KeyConflict> cs = conflictsFor(s.keys, modern, st.askAction, st.askChord);
        const std::string line = trf("%s is already used by: %s.", keyText(st.askChord).c_str(), conflictNames(cs).c_str());
        const int hit = modalBox(ui, area, rowH, actionLabel(st.askAction), line,
                                 {tr("Swap"), tr("Clear the other"), tr("Keep both"), tr("Cancel")});
        if (hit == 0) {
            swapActionKey(s.keys, modern, st.askAction, st.askSlot, st.askChord);
            st.message = trf("Swapped: %s", conflictNames(cs).c_str());
        } else if (hit == 1) {
            for (const KeyConflict& c : cs) removeChord(s.keys, modern, c.b, c.chord);
            setActionKey(s.keys, modern, st.askAction, st.askSlot, st.askChord);
            st.message = trf("%s: %s", actionLabel(st.askAction).c_str(), keyText(st.askChord).c_str());
        } else if (hit == 2) {
            setActionKey(s.keys, modern, st.askAction, st.askSlot, st.askChord);
            st.message = tr("Both actions keep the key: the conflict is marked in red.");
        }
        if (hit >= 0 || ui.takeBack()) st.askAction = KeyAction::None;
    }
}

}  // namespace d2k::platform
