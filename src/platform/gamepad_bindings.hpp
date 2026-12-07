#pragma once
// The gamepad's bindings (docs/superpowers/specs/2026-12-06-gamepad-design.md "Rebinding"; docs/gamepad.md): the same
// action list as the keys (KeyAction, platform/keybindings.hpp) plus the gamepad-only actions below, one button (or a
// modifier button held + a button: the PS1-style teams) per action. Presets: Default (the spec's table) and PS1-style
// (the 1998 PlayStation version's layout as far as it maps: L1 + face buttons = select team, L2 + face = assign, R2 =
// scatter, R1 = precision, Select = the ring, L3 = the build ring). Default: RB = the build ring (no precision: the analog stick is slow when
// pushed a little and the cursor slows over objects - owner 2026-12-06). Saved in settings.ini as `pad.preset=default|ps1` plus one
// `pad.<id>=<button>` line per action that differs from the preset. Pure: no SDL state (game_test checks it).
#include "platform/keybindings.hpp"

#include <array>
#include <iosfwd>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace d2k::platform {

// The gamepad-only actions (KeyActions can have a button too, e.g. the control groups on the D-pad).
enum class PadAction {
    None,
    Confirm,      // A: left click (select / order / place / panel item)
    Cancel,       // B: deselect / cancel the cursor mode; closes the panel
    CursorMode,   // X: normal -> repair -> sell; panel: one fewer / hold
    Panel,        // Y: the build panel (panel mode)
    Ring,         // LB held: the ring menu
    BuildRing,    // RB held: the build ring (the sidebar's items by page; owner 2026-12-06)
    Precision,    // held: the cursor at 1/3 speed (PS1-style: R1; not in Default - the stick is analog)
    ZoomOut,      // LT
    ZoomIn,       // RT
    PanelToggle,  // Back / View: the translucent sidebar solid / translucent
    RepeatBuild,  // R3: +1 of the last picked type
    FastScroll,   // L3 held: the right stick scrolls twice as fast
    Count
};
constexpr int kPadActionCount = static_cast<int>(PadAction::Count);

// Buttons: SDL_GamepadButton values (0 .. 25), plus the two triggers as buttons.
inline constexpr int kPadNone = -1;
inline constexpr int kPadLT = 64, kPadRT = 65;
// One binding: a button, optionally with a modifier button held (PS1-style teams).
struct PadChord {
    int button = kPadNone;
    int mod = kPadNone;
    bool valid() const { return button != kPadNone; }
    bool operator==(const PadChord&) const = default;
};

struct PadActionInfo {
    PadAction action;
    const char* id;     // settings.ini: pad.<id>
    const char* label;  // untranslated
};
std::span<const PadActionInfo> padActions();
const PadActionInfo& padActionInfo(PadAction a);

enum class PadPreset { Default, Ps1, Custom };
struct PadMap {
    std::array<PadChord, kKeyActionCount> key{};  // a button for a KeyAction (none for most)
    std::array<PadChord, kPadActionCount> pad{};
    PadChord& operator[](KeyAction a) { return key[std::size_t(a)]; }
    const PadChord& operator[](KeyAction a) const { return key[std::size_t(a)]; }
    PadChord& operator[](PadAction a) { return pad[std::size_t(a)]; }
    const PadChord& operator[](PadAction a) const { return pad[std::size_t(a)]; }
    bool operator==(const PadMap&) const = default;
};
PadMap padPreset(PadPreset p);  // (Custom = Default)
PadPreset activePadPreset(const PadMap& m);
const char* padPresetName(PadPreset p);  // untranslated: "Default", "PS1-style", "Custom"

// What one press resolves to: a KeyAction or a PadAction (the other None). `held` says which buttons are down (indexed
// by button code, size >= 66): a chord whose modifier is held wins over the plain binding of the button.
struct PadResolved {
    KeyAction key = KeyAction::None;
    PadAction pad = PadAction::None;
    PadChord chord;
    bool any() const { return key != KeyAction::None || pad != PadAction::None; }
};
PadResolved resolvePad(const PadMap& m, int button, std::span<const bool> held);
// Is `button` the modifier of any chord (then its own press waits for the release before acting).
bool padIsModifier(const PadMap& m, int button);
// The (first) chord of an action, for hints.
PadChord padChordOf(const PadMap& m, PadAction a);
PadChord padChordOf(const PadMap& m, KeyAction a);

// Names in settings.ini and the generic display (the hints use the controller's own labels: render/pad_glyphs.hpp):
// "A", "B", "X", "Y", "Back", "Guide", "Start", "L3", "R3", "LB", "RB", "Up", "Down", "Left", "Right", "Misc", ...,
// "LT", "RT"; a chord is "LB+A".
std::string padButtonName(int button);
int padButtonFromName(std::string_view name);
std::string padChordName(PadChord c);
PadChord padChordFromName(std::string_view name);

bool parsePadSetting(PadMap& m, std::string_view key, std::string_view value);
void writePadSettings(const PadMap& m, std::ostream& out);

// Two actions on the same chord (a modifier and the same button as a plain binding is no conflict).
struct PadConflict {
    std::string a, b;  // untranslated labels
    PadChord chord;
};
std::vector<PadConflict> findPadConflicts(const PadMap& m);

// The Controls page's "press a button" capture: while `wanted`, the gamepad layer hands the next press here (with a held
// button as the modifier) instead of acting on it.
struct PadCapture {
    bool wanted = false;
    PadChord got;
};
PadCapture& padCapture();

}  // namespace d2k::platform
