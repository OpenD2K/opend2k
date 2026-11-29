// Which keys mean "back / leave" for the menus' Ui (platform/ui.cpp). Header-only so game_test covers it.
#pragma once

#include <cstdint>

namespace d2k::platform {

// Esc always; Backspace only while no text field has the keyboard (SDL text input off): while typing it
// deletes a character and must never leave the page or the game (owner's first play-test, 2026-11-27).
inline bool keyIsBack(std::uint32_t key, bool textInputActive) {
    constexpr std::uint32_t kEscape = 0x1B, kBackspace = 0x08;  // SDLK_ESCAPE, SDLK_BACKSPACE
    if (key == kEscape) return true;
    return key == kBackspace && !textInputActive;
}

}  // namespace d2k::platform
