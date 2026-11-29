#pragma once
// Free player colours (owner decision 2026-11-28): a custom colour becomes a full 16-shade house ramp (the
// shape of an original COLOURS.BIN ramp: shade 8 is the base colour, 0 the darkest, 15 the lightest), and the
// lobby's distinctness rule (CIEDE2000) decides which colours may be taken. Pure: no SDL, no game data.
// docs/multiplayer.md "Free colours".

#include "formats/r16.hpp"

#include <array>
#include <cstdint>
#include <span>

namespace d2k::formats {

// 0x00RRGGBB (UI / wire); `Rgba` (r16.hpp) is the renderer's 0xAABBGGRR.
constexpr std::uint32_t packRgb(int r, int g, int b) { return std::uint32_t(r & 255) << 16 | std::uint32_t(g & 255) << 8 | std::uint32_t(b & 255); }
constexpr Rgba rgbToRgba(std::uint32_t rgb) { return 0xFF000000u | (rgb & 0xFF) << 16 | (rgb & 0xFF00) | (rgb >> 16 & 0xFF); }
constexpr std::uint32_t rgbaToRgb(Rgba c) { return (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF); }

// The base colour (shade 8) of the original's 8 house colour rows (Atreides, Harkonnen, Ordos, Emperor, Fremen,
// Smugglers, Mercenaries, Sandworm): the quick presets and what a preset counts as in the distinctness rule.
std::uint32_t presetRgb(int preset);
// The preset whose base colour is nearest (CIEDE2000) to `rgb`.
int nearestPreset(std::uint32_t rgb);

// Colour pickers: HSV (h 0..360, s and v 0..1) <-> 0x00RRGGBB.
std::uint32_t hsvToRgb(float h, float s, float v);
void rgbToHsv(std::uint32_t rgb, float& h, float& s, float& v);

// CIELAB (D65) and the colour difference CIEDE2000 of two colours (about 1 = just noticeable, 2.3 = JND,
// 10 = clearly two colours at a glance for flat swatches).
struct Lab { double L = 0, a = 0, b = 0; };
Lab rgbToLab(std::uint32_t rgb);
double deltaE2000(const Lab& x, const Lab& y);
double colourDistance(std::uint32_t a, std::uint32_t b);

// The ramp of a base colour: 16 shades, dark to light, `ramp[8]` == the base colour. Built in OKLab on the
// luminance / chroma curve averaged over the original ramps (Atreides, Harkonnen, Ordos, Emperor, Smugglers,
// Mercenaries): lightness L(k) = L8 * r(k) below the base and L8 + (1 - L8) * w(k) above it, chroma
// C(k) = C8 * c(k) (less colour in the highlights), the hue of the base throughout; gamut-clipped by chroma.
std::array<Rgba, 16> makeColourRamp(std::uint32_t rgb);

// --- the distinctness rule ---------------------------------------------------------------
// A colour is taken when it is not practically identical to another player's or an AI side's colour
// (CIEDE2000 below kMinColourDistance) and not an extreme where units vanish (too dark, too pale, no colour).
// Close colours are fine: blue and sky blue differ by about 25.
inline constexpr double kMinColourDistance = 10.0;
inline constexpr double kMinColourL = 22.0, kMaxColourL = 88.0;  // CIELAB L*
inline constexpr double kMinColourChroma = 14.0;                 // CIELAB C*: below that it is grey

enum class ColourProblem : std::uint8_t { None = 0, TooDark, TooPale, TooGrey, TooClose };
struct ColourVerdict {
    ColourProblem problem = ColourProblem::None;
    int closeTo = -1;              // TooClose: the index into `others`
    std::uint32_t suggestion = 0;  // not None: the nearest colour that passes (to `rgb`)
    bool ok() const { return problem == ColourProblem::None; }
};
// The extreme-brightness / saturation test alone.
ColourProblem colourExtreme(std::uint32_t rgb);
ColourVerdict checkCustomColour(std::uint32_t rgb, std::span<const std::uint32_t> others);

}  // namespace d2k::formats
