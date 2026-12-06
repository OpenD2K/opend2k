// The battlefield key bindings in ONE table (not the front end's menus): the built-in defaults below plus the player's
// own bindings (Options -> Controls -> Key bindings, saved in settings.ini as `key.<id>=...`; a KeyMap). Keys are
// PHYSICAL keys (SDL scancodes: the same position on any keyboard layout, a Russian layout has no "t" keycode). The
// original's keys (Dune 2000 1998; the community patch's hotkeys-func.c lists the same stock defaults) are tagged
// `original`.
//
// Built-in defaults: conflicts with this port's own keys are resolved by the mouse scheme and the view:
//   Original controls: the original's keys win (E select all, P make primary, Home centre on the selection); the 3D
//     camera turns with , and . (and the reset moves to End).
//   Modern controls: the port's keys stay (3D: Q / E turn, Home resets the camera, P opens the menu); the original's keys
//     that do not clash are added (in 2D, where nothing turns, E and Home are the original's too); P (primary) is Shift+P.
// Always available: , . End as camera keys in 3D (also with Modern controls).
//
// The player's bindings: an action the player has changed (`ActionBinding::custom`) uses its own one or two keys in both
// mouse schemes (in its own view: the 3D camera keys only in 3D); every other action keeps the defaults above, taken from
// the mouse scheme in use (KeyMap::base Auto) or from the scheme a key preset fixed (Original / Modern). With nothing
// changed the behaviour is exactly the built-in table. Esc (menu / cancel), Tab in a network game (the player list) and
// Ctrl / Cmd shortcuts stay fixed.
#pragma once
#include <SDL3/SDL.h>

#include <array>
#include <iosfwd>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace d2k::platform {

enum class KeyAction {
    None,
    Stop,               // S   original: GenerateStopOrder
    Deploy,             // D   not original (the original deploys by a second click on the unit)
    AttackMove,         // A   not original (the original's A = alliance request, network games only)
    Scatter,            // X   original: GenerateUnitScatterOrder
    Guard,              // G   original: guard order + GUARDING
    Retreat,            // R   original: retreat order + RETREAT
    Repair,             // T   original: repair mode (as the REPAIR button)
    Sell,               // Y   original: sell mode (as the SELL button)
    SetPrimary,         // P   original: GenerateBuildingSetPrimaryOrder (selected buildings)
    CentreBase,         // H   original: centre on the base (primary construction yard)
    NextUnit,           // N   original: SelectNextUnit + centre on it
    SelectAllOnScreen,  // E   original: SelectAllUnitsInArea (the visible map)
    CentreSelection,    // Home original: centre on the selected units / buildings
    PauseMenu,          // P   not original (Modern controls): the in-game menu (Esc everywhere)
    TurnLeft,           // 3D camera (held)
    TurnRight,
    TiltUp,
    TiltDown,
    ResetCamera,
    ScrollUp,           // arrows (held), original: the scroll keys
    ScrollDown,
    ScrollLeft,
    ScrollRight,
    TacticalPause,      // Space / Pause (not original; Settings::tacticalPause; network games: the shared pause)
    ClassicView,        // Tab (not original; Settings::classicView)
    NextViewSide,       // F9 hot-seat: the next human side's view
    Group1,             // 1..9, 0 = group 10 (Ctrl assigns, Shift adds with Modern controls)
    Group2,
    Group3,
    Group4,
    Group5,
    Group6,
    Group7,
    Group8,
    Group9,
    Group10,
    Count
};
constexpr int kKeyActionCount = static_cast<int>(KeyAction::Count);

enum class KeyScheme { Both, Original, Modern };  // which mouse scheme the binding is active under
enum class KeyView { Any, Only2D, Only3D };

// One key: a physical key, with or without Shift.
struct KeyChord {
    SDL_Scancode sc = SDL_SCANCODE_UNKNOWN;
    bool shift = false;
    bool valid() const { return sc != SDL_SCANCODE_UNKNOWN; }
    bool operator==(const KeyChord&) const = default;
};

// A row of the built-in default table.
struct KeyBinding {
    KeyAction action;
    SDL_Scancode scancode;
    bool shift;  // needs Shift (bindings without it ignore Shift unless another binding has it)
    KeyScheme scheme;
    KeyView view;
    bool original;  // the 1998 game's own key
    const char* label;  // docs
};

// What the Controls page lists, one entry per action (menu order). The gamepad column (0.0.6, docs/superpowers/specs/
// 2026-12-06-gamepad-design.md "Rebinding") adds its own field to ActionBinding and the gamepad-only actions here.
enum class KeyCategory { Orders, Interface, Camera, Camera3D, Groups };
struct KeyActionInfo {
    KeyAction action;
    const char* id;     // settings.ini: key.<id>
    const char* label;  // untranslated (render::tr)
    KeyCategory category;
    KeyView view;       // where the player's own keys for it work (the 3D camera: Only3D)
    bool held;          // read while held (camera); Shift is ignored
    bool original;      // the original game has this action on a key
};
std::span<const KeyActionInfo> keyActions();
const KeyActionInfo& keyActionInfo(KeyAction a);
const char* keyCategoryName(KeyCategory c);  // untranslated header
int groupOf(KeyAction a);  // 1..10 for Group1..Group10, else 0
// Keys the session reads without looking at Shift (held camera keys, groups, attack-move, pause, classic view, F9): their
// bindings never carry Shift.
bool keyIgnoresShift(KeyAction a);

// One action's bindings as the player set them.
constexpr int kKeySlots = 2;
struct ActionBinding {
    bool custom = false;  // false: the built-in defaults
    std::array<KeyChord, kKeySlots> keys{};
    // (later: the gamepad binding)
    bool operator==(const ActionBinding&) const = default;
};
// Which mouse scheme's default rows the actions the player did not change use.
enum class KeyBase { Auto, Original, Modern };
struct KeyMap {
    KeyBase base = KeyBase::Auto;
    std::array<ActionBinding, kKeyActionCount> actions{};
    ActionBinding& operator[](KeyAction a) { return actions[std::size_t(a)]; }
    const ActionBinding& operator[](KeyAction a) const { return actions[std::size_t(a)]; }
    bool customised() const;  // anything differs from the plain defaults
    bool operator==(const KeyMap&) const = default;
};

struct KeyContext {
    bool modern = false;  // !Session::originalControls()
    bool view3d = false;
    const KeyMap* map = nullptr;  // the player's bindings (null: the defaults)
};

std::span<const KeyBinding> keyBindings();  // the built-in default table

// The action a key press triggers, or None (held camera keys and group keys are not press actions). Ctrl / Cmd / Alt
// held = None (those are other shortcuts).
KeyAction resolveKey(SDL_Scancode sc, SDL_Keymod mod, KeyContext ctx);
// A held-key action (camera turn / tilt / scroll): true when any binding of `action` valid in `ctx` is down in `keys`.
bool actionHeld(KeyAction action, const bool* keys, int keyCount, KeyContext ctx);
// The first scancode of an action valid in `ctx` (SDL_SCANCODE_UNKNOWN: none).
SDL_Scancode actionScancode(KeyAction action, KeyContext ctx);
// Whether `sc` is one of the action's keys in `ctx` (Shift not checked).
bool actionKey(KeyAction action, SDL_Scancode sc, KeyContext ctx);
// The control group (1..10) a key selects / assigns in `ctx`, else 0 (modifiers are the caller's).
int groupForKey(SDL_Scancode sc, KeyContext ctx);

// Every key of an action under a mouse scheme (both views, no duplicates), in table order: what the Controls page shows.
std::vector<KeyChord> actionChords(const KeyMap& m, KeyAction a, bool modernControls);

// Key names: "S", "Shift+P", "Page Up" (display, SDL's English names); settings.ini uses the same names ("#<n>" for a
// key SDL has no reversible name for).
std::string chordName(KeyChord c);
KeyChord chordFromName(std::string_view name);

// settings.ini: `keys.base=auto|original|modern` and `key.<id>=<key>[|<key>]` (empty = no key) for each changed action.
// parseKeySetting returns false for a line that is not one of these (unknown ids are skipped and return true).
bool parseKeySetting(KeyMap& m, std::string_view key, std::string_view value);
void writeKeySettings(const KeyMap& m, std::ostream& out);

// Conflicts: two actions that would both react to one key in some situation of the current mouse scheme.
enum class KeyConflictWhere { Battlefield, Camera3D, Groups };
const char* keyConflictWhereName(KeyConflictWhere w);  // untranslated
struct KeyConflict {
    KeyAction a, b;
    KeyChord chord;
    KeyConflictWhere where;
};
std::vector<KeyConflict> findKeyConflicts(const KeyMap& m, bool modernControls);
// The actions that already use `c` where `a` would use it (what binding `c` to `a` would clash with).
std::vector<KeyConflict> conflictsFor(const KeyMap& m, bool modernControls, KeyAction a, KeyChord c);

// Editing (each first copies the action's current keys under the scheme into its own binding).
void setActionKey(KeyMap& m, bool modernControls, KeyAction a, int slot, KeyChord c);
void clearActionKey(KeyMap& m, bool modernControls, KeyAction a, int slot);
void removeChord(KeyMap& m, bool modernControls, KeyAction a, KeyChord c);
// Binds `c` to slot `slot` of `a`; every other action using it (conflictsFor) gets `a`'s previous key of that slot in its
// place (or loses `c` when there was none).
void swapActionKey(KeyMap& m, bool modernControls, KeyAction a, int slot, KeyChord c);

// Presets. Default = no changes (each mouse scheme's own defaults); Original / Modern = that scheme's defaults whatever
// the mouse scheme; WASD = the defaults with the camera on W A S D (the arrows stay) and the actions there moved.
enum class KeyPreset { Default, Original, Modern, Wasd, Custom };
KeyMap keyPreset(KeyPreset p);
KeyPreset activeKeyPreset(const KeyMap& m);
struct KeyMove {
    KeyAction action;
    KeyChord from, to;
};
std::span<const KeyMove> wasdMoves();  // the actions WASD moves away from W A S D

}  // namespace d2k::platform
