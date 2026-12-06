#pragma once
// Controller button glyphs for the gamepad hints (docs/gamepad.md "Glyphs"): drawn procedurally in our UI style - no
// console art. The face buttons follow the connected controller: Xbox (A B X Y in their colours), PlayStation (cross,
// circle, square, triangle as line shapes), Nintendo (the letters SDL reports for each position: B A Y X), others the
// Xbox letters; shoulders / triggers / Start / Back / sticks / D-pad as labelled caps ("LB" / "L1" / "L", ...).

#include <SDL3/SDL.h>

#include <string>

namespace d2k::platform {

class Ui;

// The short name of a button on this controller type ("A", "Cross", "L1", "ZR", "Options", ...); button codes as in
// gamepad_bindings.hpp (SDL buttons + kPadLT / kPadRT).
std::string padGlyphName(int button, SDL_GamepadType type);
// Draws the glyph centred at (cx, cy), `size` output pixels tall; returns its width.
float drawPadGlyph(Ui& ui, int button, SDL_GamepadType type, float cx, float cy, float size);
// The width drawPadGlyph would use.
float padGlyphWidth(Ui& ui, int button, SDL_GamepadType type, float size);

}  // namespace d2k::platform
