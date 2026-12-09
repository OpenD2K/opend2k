#pragma once
// Options -> Controls -> Key bindings (ROADMAP "Controls menu with key rebinding", GitHub #41): one row per battlefield
// action with its two keys (platform/keybindings.hpp), the key presets (Default / Original / Modern / WASD), Reset to
// defaults, conflicts per context and the "press a key" capture with swap / clear. Drawn by the Enhanced main menu
// (MenuPage::Keys) and the in-game options (pause menu) alike. Graphics: Original's original option pages have no free
// row for it (the Enhanced menus only; docs/STATUS.md).
#include "platform/keybindings.hpp"

#include <SDL3/SDL.h>

#include <string>

namespace d2k::platform {

class Ui;
struct Settings;

struct KeyEditorState {
    KeyAction capture = KeyAction::None;  // waiting for a key for this action ...
    int padCapture = -1;   // waiting for a gamepad button: a KeyAction index, or 1000 + a PadAction
    Uint64 padCaptureAt = 0;
    int slot = 0;                         // ... in this slot
    KeyAction askAction = KeyAction::None;  // the conflict question: binding askChord to askAction / askSlot
    int askSlot = 0;
    KeyChord askChord;
    float scroll = 0;
    std::string message;  // the last note (translated): what a preset moved, what a swap did
    bool busy() const { return capture != KeyAction::None || askAction != KeyAction::None || padCapture >= 0; }
    void startCapture(KeyAction a, int s) {
        capture = a;
        slot = s;
        askAction = KeyAction::None;
        padCapture = -1;
    }
};

// The gamepad column (0.0.6, docs/gamepad.md): every action row gets a Gamepad button next to its two keys, and a
// "Gamepad" section lists the gamepad-only actions with the gamepad preset (Default / PS1-style) and TV mode.
// Draws the editor inside `area` (output pixels; rows `rowH` high, `gap` apart, text at ui.textScale). While busy() it
// takes every key itself (Esc cancels the capture); otherwise the caller's Back / Esc closes the page.
void keyBindingsEditor(Ui& ui, Settings& s, KeyEditorState& st, const SDL_FRect& area, float rowH, float gap);

// The label of the Controls tab's row that opens the page.
inline const char* keyBindingsRowLabel() { return "Key bindings"; }

}  // namespace d2k::platform
