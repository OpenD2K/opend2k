#include "platform/keybindings.hpp"

#include <algorithm>
#include <cstdlib>
#include <ostream>

namespace d2k::platform {
namespace {
using A = KeyAction;
using S = KeyScheme;
using V = KeyView;
using C = KeyCategory;
constexpr KeyBinding kBindings[] = {
    {A::Stop, SDL_SCANCODE_S, false, S::Both, V::Any, true, "Stop"},
    {A::Deploy, SDL_SCANCODE_D, false, S::Both, V::Any, false, "Deploy (MCV, Devastator, thumper, saboteur)"},
    {A::AttackMove, SDL_SCANCODE_A, false, S::Both, V::Any, false, "Attack-move"},
    {A::Scatter, SDL_SCANCODE_X, false, S::Both, V::Any, true, "Scatter"},
    {A::Guard, SDL_SCANCODE_G, false, S::Both, V::Any, true, "Guard"},
    {A::Retreat, SDL_SCANCODE_R, false, S::Both, V::Any, true, "Retreat"},
    {A::Repair, SDL_SCANCODE_T, false, S::Both, V::Any, true, "Repair mode"},
    {A::Sell, SDL_SCANCODE_Y, false, S::Both, V::Any, true, "Sell mode"},
    {A::SetPrimary, SDL_SCANCODE_P, false, S::Original, V::Any, true, "Make the selected building primary"},
    {A::SetPrimary, SDL_SCANCODE_P, true, S::Modern, V::Any, false, "Make the selected building primary"},
    {A::PauseMenu, SDL_SCANCODE_P, false, S::Modern, V::Any, false, "In-game menu"},
    {A::CentreBase, SDL_SCANCODE_H, false, S::Both, V::Any, true, "Centre on the base"},
    {A::NextUnit, SDL_SCANCODE_N, false, S::Both, V::Any, true, "Select the next unit"},
    {A::SelectAllOnScreen, SDL_SCANCODE_E, false, S::Original, V::Any, true, "Select all units on screen"},
    {A::SelectAllOnScreen, SDL_SCANCODE_E, false, S::Modern, V::Only2D, true, "Select all units on screen"},
    {A::CentreSelection, SDL_SCANCODE_HOME, false, S::Original, V::Any, true, "Centre on the selection"},
    {A::CentreSelection, SDL_SCANCODE_HOME, false, S::Modern, V::Only2D, true, "Centre on the selection"},
    // 3D camera
    {A::TurnLeft, SDL_SCANCODE_Q, false, S::Modern, V::Only3D, false, "Turn the camera left"},
    {A::TurnRight, SDL_SCANCODE_E, false, S::Modern, V::Only3D, false, "Turn the camera right"},
    {A::TurnLeft, SDL_SCANCODE_COMMA, false, S::Both, V::Only3D, false, "Turn the camera left"},
    {A::TurnRight, SDL_SCANCODE_PERIOD, false, S::Both, V::Only3D, false, "Turn the camera right"},
    {A::TiltUp, SDL_SCANCODE_PAGEUP, false, S::Both, V::Only3D, false, "Tilt the camera up"},
    {A::TiltDown, SDL_SCANCODE_PAGEDOWN, false, S::Both, V::Only3D, false, "Tilt the camera down"},
    {A::ResetCamera, SDL_SCANCODE_HOME, false, S::Modern, V::Only3D, false, "Reset the camera (north up, default tilt)"},
    {A::ResetCamera, SDL_SCANCODE_END, false, S::Both, V::Only3D, false, "Reset the camera (north up, default tilt)"},
    // Camera scroll (0x4433a0: the scroll keys), the interface keys
    {A::ScrollUp, SDL_SCANCODE_UP, false, S::Both, V::Any, true, "Scroll up"},
    {A::ScrollDown, SDL_SCANCODE_DOWN, false, S::Both, V::Any, true, "Scroll down"},
    {A::ScrollLeft, SDL_SCANCODE_LEFT, false, S::Both, V::Any, true, "Scroll left"},
    {A::ScrollRight, SDL_SCANCODE_RIGHT, false, S::Both, V::Any, true, "Scroll right"},
    {A::TacticalPause, SDL_SCANCODE_SPACE, false, S::Both, V::Any, false, "Tactical pause"},
    {A::TacticalPause, SDL_SCANCODE_PAUSE, false, S::Both, V::Any, false, "Tactical pause"},
    {A::ClassicView, SDL_SCANCODE_TAB, false, S::Both, V::Any, false, "Classic view"},
    {A::NextViewSide, SDL_SCANCODE_F9, false, S::Both, V::Any, false, "Hot-seat: next player's view"},
    // Control groups (the digit row; Ctrl / Cmd assigns, Shift adds with Modern controls)
    {A::Group1, SDL_SCANCODE_1, false, S::Both, V::Any, true, "Control group 1"},
    {A::Group2, SDL_SCANCODE_2, false, S::Both, V::Any, true, "Control group 2"},
    {A::Group3, SDL_SCANCODE_3, false, S::Both, V::Any, true, "Control group 3"},
    {A::Group4, SDL_SCANCODE_4, false, S::Both, V::Any, true, "Control group 4"},
    {A::Group5, SDL_SCANCODE_5, false, S::Both, V::Any, true, "Control group 5"},
    {A::Group6, SDL_SCANCODE_6, false, S::Both, V::Any, true, "Control group 6"},
    {A::Group7, SDL_SCANCODE_7, false, S::Both, V::Any, true, "Control group 7"},
    {A::Group8, SDL_SCANCODE_8, false, S::Both, V::Any, true, "Control group 8"},
    {A::Group9, SDL_SCANCODE_9, false, S::Both, V::Any, true, "Control group 9"},
    {A::Group10, SDL_SCANCODE_0, false, S::Both, V::Any, true, "Control group 10"},
};

constexpr KeyActionInfo kInfo[] = {
    {A::Stop, "stop", "Stop", C::Orders, V::Any, false, true},
    {A::Deploy, "deploy", "Deploy (MCV, Devastator, thumper, saboteur)", C::Orders, V::Any, false, false},
    {A::AttackMove, "attackMove", "Attack-move", C::Orders, V::Any, false, false},
    {A::Scatter, "scatter", "Scatter", C::Orders, V::Any, false, true},
    {A::Guard, "guard", "Guard", C::Orders, V::Any, false, true},
    {A::Retreat, "retreat", "Retreat", C::Orders, V::Any, false, true},
    {A::Repair, "repair", "Repair mode", C::Orders, V::Any, false, true},
    {A::Sell, "sell", "Sell mode", C::Orders, V::Any, false, true},
    {A::SetPrimary, "setPrimary", "Make the selected building primary", C::Orders, V::Any, false, true},
    {A::NextUnit, "nextUnit", "Select the next unit", C::Interface, V::Any, false, true},
    {A::SelectAllOnScreen, "selectAllOnScreen", "Select all units on screen", C::Interface, V::Any, false, true},
    {A::CentreBase, "centreBase", "Centre on the base", C::Interface, V::Any, false, true},
    {A::CentreSelection, "centreSelection", "Centre on the selection", C::Interface, V::Any, false, true},
    {A::PauseMenu, "pauseMenu", "In-game menu", C::Interface, V::Any, false, false},
    {A::TacticalPause, "tacticalPause", "Tactical pause", C::Interface, V::Any, false, false},
    {A::ClassicView, "classicView", "Classic view", C::Interface, V::Any, false, false},
    {A::NextViewSide, "nextViewSide", "Hot-seat: next player's view", C::Interface, V::Any, false, false},
    {A::ScrollUp, "scrollUp", "Scroll up", C::Camera, V::Any, true, true},
    {A::ScrollDown, "scrollDown", "Scroll down", C::Camera, V::Any, true, true},
    {A::ScrollLeft, "scrollLeft", "Scroll left", C::Camera, V::Any, true, true},
    {A::ScrollRight, "scrollRight", "Scroll right", C::Camera, V::Any, true, true},
    {A::TurnLeft, "turnLeft", "Turn the camera left", C::Camera3D, V::Only3D, true, false},
    {A::TurnRight, "turnRight", "Turn the camera right", C::Camera3D, V::Only3D, true, false},
    {A::TiltUp, "tiltUp", "Tilt the camera up", C::Camera3D, V::Only3D, true, false},
    {A::TiltDown, "tiltDown", "Tilt the camera down", C::Camera3D, V::Only3D, true, false},
    {A::ResetCamera, "resetCamera", "Reset the camera (north up, default tilt)", C::Camera3D, V::Only3D, false, false},
    {A::Group1, "group1", "Control group 1", C::Groups, V::Any, false, true},
    {A::Group2, "group2", "Control group 2", C::Groups, V::Any, false, true},
    {A::Group3, "group3", "Control group 3", C::Groups, V::Any, false, true},
    {A::Group4, "group4", "Control group 4", C::Groups, V::Any, false, true},
    {A::Group5, "group5", "Control group 5", C::Groups, V::Any, false, true},
    {A::Group6, "group6", "Control group 6", C::Groups, V::Any, false, true},
    {A::Group7, "group7", "Control group 7", C::Groups, V::Any, false, true},
    {A::Group8, "group8", "Control group 8", C::Groups, V::Any, false, true},
    {A::Group9, "group9", "Control group 9", C::Groups, V::Any, false, true},
    {A::Group10, "group10", "Control group 10", C::Groups, V::Any, false, true},
};
static_assert(std::size(kInfo) == kKeyActionCount - 1, "one KeyActionInfo per action");

bool ignoresShift(A a) { return keyIgnoresShift(a); }

bool schemeOk(S s, bool modernRows) { return s == S::Both || (s == S::Modern) == modernRows; }
bool viewOk(V v, bool view3d) { return v == V::Any || (v == V::Only3D) == view3d; }
bool modernRowsFor(const KeyMap* m, bool modernControls) {
    if (m && m->base != KeyBase::Auto) return m->base == KeyBase::Modern;
    return modernControls;
}

// Every (action, key) active in `ctx`: the player's own keys first, then the default rows of the actions they did not
// change. `f` returns true to stop.
template <class F>
void forEachActive(const KeyContext& ctx, F&& f) {
    const KeyMap* m = ctx.map;
    const bool modernRows = modernRowsFor(m, ctx.modern);
    if (m)
        for (const KeyActionInfo& info : kInfo) {
            const ActionBinding& b = (*m)[info.action];
            if (!b.custom) continue;
            for (const KeyChord& c : b.keys) {
                if (!c.valid()) continue;
                // A key that is one of the action's defaults keeps that default's view (Modern E: select all in 2D only,
                // since E turns the 3D camera); any other key works in the action's own view.
                V view = info.view;
                for (const KeyBinding& r : kBindings)
                    if (r.action == info.action && r.scancode == c.sc && r.shift == c.shift && schemeOk(r.scheme, modernRows)) {
                        view = r.view;
                        break;
                    }
                if (viewOk(view, ctx.view3d) && f(info.action, c)) return;
            }
        }
    for (const KeyBinding& r : kBindings) {
        if (m && (*m)[r.action].custom) continue;
        if (!schemeOk(r.scheme, modernRows) || !viewOk(r.view, ctx.view3d)) continue;
        if (f(r.action, KeyChord{r.scancode, r.shift})) return;
    }
}

bool collide(A a, KeyChord ca, A b, KeyChord cb) {
    return ca.sc == cb.sc && (ca.shift == cb.shift || ignoresShift(a) || ignoresShift(b));
}

KeyConflictWhere whereOf(A a, A b, bool view3d) {
    if (groupOf(a) > 0 || groupOf(b) > 0) return KeyConflictWhere::Groups;
    return view3d ? KeyConflictWhere::Camera3D : KeyConflictWhere::Battlefield;
}

std::string trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return std::string(s);
}

void materialise(KeyMap& m, bool modernControls, A a) {
    ActionBinding& b = m[a];
    if (b.custom) return;
    // (the base is resolved inside actionChords: what the player sees is what gets copied)
    const std::vector<KeyChord> now = actionChords(m, a, modernControls);
    b = ActionBinding{};
    b.custom = true;
    for (std::size_t i = 0; i < now.size() && i < std::size_t(kKeySlots); ++i) b.keys[i] = now[i];
}

constexpr KeyMove kWasdMoves[] = {
    {A::Stop, {SDL_SCANCODE_S, false}, {SDL_SCANCODE_Z, false}},
    {A::Deploy, {SDL_SCANCODE_D, false}, {SDL_SCANCODE_F, false}},
    {A::AttackMove, {SDL_SCANCODE_A, false}, {SDL_SCANCODE_C, false}},
};
}  // namespace

std::span<const KeyBinding> keyBindings() { return kBindings; }
std::span<const KeyActionInfo> keyActions() { return kInfo; }

const KeyActionInfo& keyActionInfo(KeyAction a) {
    for (const KeyActionInfo& i : kInfo)
        if (i.action == a) return i;
    return kInfo[0];
}

const char* keyCategoryName(KeyCategory c) {
    switch (c) {
    case C::Orders: return "Orders";
    case C::Interface: return "Interface";
    case C::Camera: return "Camera";
    case C::Camera3D: return "3D camera";
    case C::Groups: return "Control groups";
    }
    return "";
}

int groupOf(KeyAction a) {
    const int g = static_cast<int>(a) - static_cast<int>(A::Group1) + 1;
    return g >= 1 && g <= 10 ? g : 0;
}

bool keyIgnoresShift(KeyAction a) {
    return keyActionInfo(a).held || groupOf(a) > 0 || a == A::AttackMove || a == A::TacticalPause || a == A::ClassicView ||
           a == A::NextViewSide;
}

bool KeyMap::customised() const {
    if (base != KeyBase::Auto) return true;
    for (const ActionBinding& b : actions)
        if (b.custom) return true;
    return false;
}

KeyAction resolveKey(SDL_Scancode sc, SDL_Keymod mod, KeyContext ctx) {
    if (mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_ALT)) return A::None;
    const bool shift = (mod & SDL_KMOD_SHIFT) != 0;
    KeyAction exact = A::None, loose = A::None;
    forEachActive(ctx, [&](A a, KeyChord c) {
        if (c.sc != sc || keyActionInfo(a).held || groupOf(a) > 0) return false;
        if (c.shift == shift) {
            exact = a;
            return true;
        }
        if (!c.shift && loose == A::None) loose = a;  // Shift held, no Shift-specific binding: still the plain key
        return false;
    });
    // (a Shift-specific binding of this key, e.g. Shift+P, must not be shadowed by the plain one when Shift is held)
    return exact != A::None ? exact : loose;
}

bool actionHeld(KeyAction action, const bool* keys, int keyCount, KeyContext ctx) {
    if (!keys) return false;
    bool down = false;
    forEachActive(ctx, [&](A a, KeyChord c) {
        down = a == action && int(c.sc) < keyCount && keys[c.sc];
        return down;
    });
    return down;
}

SDL_Scancode actionScancode(KeyAction action, KeyContext ctx) {
    SDL_Scancode sc = SDL_SCANCODE_UNKNOWN;
    forEachActive(ctx, [&](A a, KeyChord c) {
        if (a == action) sc = c.sc;
        return a == action;
    });
    return sc;
}

bool actionKey(KeyAction action, SDL_Scancode sc, KeyContext ctx) {
    if (sc == SDL_SCANCODE_UNKNOWN) return false;
    bool hit = false;
    forEachActive(ctx, [&](A a, KeyChord c) { return hit = a == action && c.sc == sc; });
    return hit;
}

int groupForKey(SDL_Scancode sc, KeyContext ctx) {
    if (sc == SDL_SCANCODE_UNKNOWN) return 0;
    int g = 0;
    forEachActive(ctx, [&](A a, KeyChord c) {
        if (c.sc == sc && groupOf(a) > 0) g = groupOf(a);
        return g > 0;
    });
    return g;
}

std::vector<KeyChord> actionChords(const KeyMap& m, KeyAction a, bool modernControls) {
    std::vector<KeyChord> out;
    for (const bool v3 : {false, true})
        forEachActive(KeyContext{modernControls, v3, &m}, [&](A b, KeyChord c) {
            if (b == a && std::find(out.begin(), out.end(), c) == out.end()) out.push_back(c);
            return false;
        });
    // The player's own keys keep their slots' order (both views were walked; a 3D-only key may have come second).
    if (m[a].custom) {
        std::vector<KeyChord> ordered;
        for (const KeyChord& c : m[a].keys)
            if (c.valid() && std::find(out.begin(), out.end(), c) != out.end() &&
                std::find(ordered.begin(), ordered.end(), c) == ordered.end())
                ordered.push_back(c);
        return ordered;
    }
    return out;
}

std::string chordName(KeyChord c) {
    if (!c.valid()) return "";
    std::string name;
    const char* n = SDL_GetScancodeName(c.sc);
    if (n && *n && SDL_GetScancodeFromName(n) == c.sc && std::string_view(n).find('|') == std::string_view::npos) name = n;
    else name = "#" + std::to_string(int(c.sc));
    return c.shift ? "Shift+" + name : name;
}

KeyChord chordFromName(std::string_view raw) {
    std::string s = trim(raw);
    KeyChord c;
    if (s.size() > 6 && s.compare(0, 6, "Shift+") == 0) {
        c.shift = true;
        s = s.substr(6);
    }
    if (s.empty()) return {};
    if (s[0] == '#' && s.size() > 1) {
        const int v = std::atoi(s.c_str() + 1);
        if (v > 0 && v < SDL_SCANCODE_COUNT) c.sc = static_cast<SDL_Scancode>(v);
    } else {
        c.sc = SDL_GetScancodeFromName(s.c_str());
    }
    if (!c.valid()) return {};
    return c;
}

bool parseKeySetting(KeyMap& m, std::string_view key, std::string_view value) {
    if (key == "keys.base") {
        const std::string v = trim(value);
        m.base = v == "original" ? KeyBase::Original : v == "modern" ? KeyBase::Modern : KeyBase::Auto;
        return true;
    }
    if (key.size() <= 4 || key.substr(0, 4) != "key.") return false;
    const std::string_view id = key.substr(4);
    for (const KeyActionInfo& info : kInfo) {
        if (id != info.id) continue;
        ActionBinding b;
        b.custom = true;
        const auto bar = value.find('|');
        b.keys[0] = chordFromName(value.substr(0, bar));
        if (bar != std::string_view::npos) b.keys[1] = chordFromName(value.substr(bar + 1));
        if (ignoresShift(info.action))
            for (KeyChord& c : b.keys) c.shift = false;
        m[info.action] = b;
        return true;
    }
    return true;  // a key.* line of an action this build does not know: skipped
}

void writeKeySettings(const KeyMap& m, std::ostream& out) {
    if (m.base != KeyBase::Auto) out << "keys.base=" << (m.base == KeyBase::Original ? "original" : "modern") << "\n";
    for (const KeyActionInfo& info : kInfo) {
        const ActionBinding& b = m[info.action];
        if (!b.custom) continue;
        out << "key." << info.id << "=" << chordName(b.keys[0]);
        if (b.keys[1].valid()) out << "|" << chordName(b.keys[1]);
        out << "\n";
    }
}

const char* keyConflictWhereName(KeyConflictWhere w) {
    switch (w) {
    case KeyConflictWhere::Battlefield: return "battlefield";
    case KeyConflictWhere::Camera3D: return "3D camera";
    case KeyConflictWhere::Groups: return "groups";
    }
    return "";
}

std::vector<KeyConflict> findKeyConflicts(const KeyMap& m, bool modernControls) {
    std::vector<KeyConflict> out;
    for (const bool v3 : {false, true}) {
        struct Entry {
            A a;
            KeyChord c;
        };
        std::vector<Entry> act;
        forEachActive(KeyContext{modernControls, v3, &m}, [&](A a, KeyChord c) {
            act.push_back({a, c});
            return false;
        });
        for (std::size_t i = 0; i < act.size(); ++i)
            for (std::size_t j = i + 1; j < act.size(); ++j) {
                if (act[i].a == act[j].a || !collide(act[i].a, act[i].c, act[j].a, act[j].c)) continue;
                const A a = std::min(act[i].a, act[j].a), b = std::max(act[i].a, act[j].a);
                const KeyChord c = act[i].a == a ? act[i].c : act[j].c;
                const bool seen = std::any_of(out.begin(), out.end(), [&](const KeyConflict& k) { return k.a == a && k.b == b && k.chord.sc == c.sc; });
                if (!seen) out.push_back({a, b, c, whereOf(a, b, v3)});  // (2D first: a conflict there is "battlefield")
            }
    }
    return out;
}

std::vector<KeyConflict> conflictsFor(const KeyMap& m, bool modernControls, KeyAction a, KeyChord c) {
    std::vector<KeyConflict> out;
    if (!c.valid()) return out;
    // `a` with `c` as the player's own key: in a's own view (or the default's view when c is one of a's defaults).
    KeyMap probe = m;
    materialise(probe, modernControls, a);
    probe[a].keys = {c, KeyChord{}};
    for (const bool v3 : {false, true}) {
        bool aActive = false;
        forEachActive(KeyContext{modernControls, v3, &probe}, [&](A b, KeyChord k) { return aActive = b == a && k == c; });
        if (!aActive) continue;
        forEachActive(KeyContext{modernControls, v3, &probe}, [&](A b, KeyChord k) {
            if (b != a && collide(a, c, b, k) &&
                std::none_of(out.begin(), out.end(), [&](const KeyConflict& x) { return x.b == b; }))
                out.push_back({a, b, k, whereOf(a, b, v3)});
            return false;
        });
    }
    return out;
}

void setActionKey(KeyMap& m, bool modernControls, KeyAction a, int slot, KeyChord c) {
    if (slot < 0 || slot >= kKeySlots) return;
    materialise(m, modernControls, a);
    if (ignoresShift(a)) c.shift = false;
    ActionBinding& b = m[a];
    for (int i = 0; i < kKeySlots; ++i)
        if (i != slot && b.keys[i] == c) b.keys[i] = {};  // (no key twice)
    b.keys[slot] = c;
}

void clearActionKey(KeyMap& m, bool modernControls, KeyAction a, int slot) {
    if (slot < 0 || slot >= kKeySlots) return;
    materialise(m, modernControls, a);
    m[a].keys[slot] = {};
}

void removeChord(KeyMap& m, bool modernControls, KeyAction a, KeyChord c) {
    materialise(m, modernControls, a);
    for (KeyChord& k : m[a].keys)
        if (k.sc == c.sc && (k.shift == c.shift || ignoresShift(a))) k = {};
}

void swapActionKey(KeyMap& m, bool modernControls, KeyAction a, int slot, KeyChord c) {
    if (slot < 0 || slot >= kKeySlots) return;
    materialise(m, modernControls, a);
    const KeyChord old = m[a].keys[slot];
    const std::vector<KeyConflict> others = conflictsFor(m, modernControls, a, c);
    setActionKey(m, modernControls, a, slot, c);
    for (const KeyConflict& k : others) {
        materialise(m, modernControls, k.b);
        for (KeyChord& x : m[k.b].keys)
            if (x == k.chord) x = old;  // (none: cleared)
        if (ignoresShift(k.b))
            for (KeyChord& x : m[k.b].keys) x.shift = false;
    }
}

KeyMap keyPreset(KeyPreset p) {
    KeyMap m;
    switch (p) {
    case KeyPreset::Original: m.base = KeyBase::Original; break;
    case KeyPreset::Modern: m.base = KeyBase::Modern; break;
    case KeyPreset::Wasd: {
        auto set = [&](A a, SDL_Scancode k0, SDL_Scancode k1) {
            m[a].custom = true;
            m[a].keys = {KeyChord{k0, false}, KeyChord{k1, false}};
        };
        set(A::ScrollUp, SDL_SCANCODE_W, SDL_SCANCODE_UP);
        set(A::ScrollLeft, SDL_SCANCODE_A, SDL_SCANCODE_LEFT);
        set(A::ScrollDown, SDL_SCANCODE_S, SDL_SCANCODE_DOWN);
        set(A::ScrollRight, SDL_SCANCODE_D, SDL_SCANCODE_RIGHT);
        for (const KeyMove& mv : kWasdMoves) {
            m[mv.action].custom = true;
            m[mv.action].keys = {mv.to, KeyChord{}};
        }
        break;
    }
    case KeyPreset::Default:
    case KeyPreset::Custom: break;
    }
    return m;
}

KeyPreset activeKeyPreset(const KeyMap& m) {
    for (const KeyPreset p : {KeyPreset::Default, KeyPreset::Original, KeyPreset::Modern, KeyPreset::Wasd})
        if (m == keyPreset(p)) return p;
    return KeyPreset::Custom;
}

std::span<const KeyMove> wasdMoves() { return kWasdMoves; }

}  // namespace d2k::platform
