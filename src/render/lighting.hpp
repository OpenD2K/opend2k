#pragma once
// Time of day and the Modern lighting of the Enhanced / 3D views (docs/enhanced-graphics.md
// "Lighting"): the frame's global light - the sun's direction relative to the view's base sun,
// the sun (diffuse) and sky (ambient) colours as multipliers of the old light, the strength of the
// vehicle / building lamps (render/scene_lights.*), bloom and the 3D specular boost.
//
// Render only and pure (no SDL): the simulation never sees any of it. Classic lighting at Day is
// the identity - exactly the look from before this existed (the struct defaults, so one-frame /
// screenshot runs without --time-of-day / --lighting draw as before). Original graphics never
// use it.

#include <cstdint>

namespace d2k::render {

enum class TimeOfDay : std::uint8_t { Day, Dawn, Dusk, Night, Cycle };
// Classic = the old light (only the time of day changes it); Modern = the daylight look: warm
// directional sun against a cooler sky (more lit / shade contrast), bloom on highlights, specular
// glints on 3D metal, a warm grade.
enum class LightingStyle : std::uint8_t { Classic, Modern };

struct SceneLight {
    // Sun: azimuth offset (compass degrees, clockwise) and elevation factor against the view's
    // base sun (3D tiles / Designed: north-west 40 degrees; Faithful: west-south-west 48).
    float dAz = 0, elK = 1;
    float sun[3] = {1, 1, 1};  // multiplies the sun's diffuse term
    float amb[3] = {1, 1, 1};  // multiplies the ambient (sky) term
    float fog[3] = {1, 1, 1};  // 3D haze tint
    float lamps = 0;           // vehicle / building lamps, 0 (off) .. 1 (full night strength)
    float bloom = 0;           // bloom strength (0 = off)
    float bloomThreshold = 0.8f;
    float spec = 1;            // 3D: sun highlight on glTF materials
    float sat = 1;             // saturation of the sun / sky lit colour (night: towards grey)
    bool identity = true;      // Classic Day: nothing to do anywhere
    bool modern = false;       // LightingStyle::Modern (the sprites' shadows follow the sun, 3D glare)
    // The 2D sprites' cast shadows in the Cycle (spriteShadowWarp): between a sun key and the Night the
    // sun's shadows fade out with the dusk's / dawn's geometry (shadowK 1 -> 0), then the moon's fade in
    // with the night's - never one shadow that shrinks and turns into the other. shadowOwn = false: the
    // light's own dAz / elK at full strength (every fixed time, and the Cycle between two sun keys).
    bool shadowOwn = false;
    float shadowDAz = 0, shadowElK = 1, shadowK = 1;

    // The colour flat sunlit ground gets relative to the old light, for a shader whose light is
    // (ambient + diffuse * N.L) normalised by flat ground (ambient + diffuse * sunY): the 2D grade
    // over sprites and the 3D billboards' tint.
    void grade(float ambient, float diffuse, float sunY, float out[3]) const {
        const float n = ambient + diffuse * sunY;
        for (int i = 0; i < 3; ++i) out[i] = n > 0 ? (ambient * amb[i] + diffuse * sunY * sun[i]) / n : 1.0f;
    }
    // The sun's direction (unit, towards the sun; x east, y up, z south) from the base sun.
    void sunDirection(const float base[3], float out[3]) const;
};

// How the sprites' baked shadows (art-pack .shadow.png layers, the original index-1 pixels) follow
// the sun in Enhanced 2D with Modern lighting (docs/enhanced-graphics.md "Sun-following sprite
// shadows"): the shadow direction on the screen at the base sun (dx0, dy0; the art is lit from the
// north-west: towards the south-east) and now (dx, dy), the length factor cot(el) / cot(el0) and the
// mask strength (1 = as drawn; lower = fainter: long shadows fade a little, and the terrain's
// lit / shade ratio of the time of day). active = false: draw them as before (Day, Classic lighting).
struct SpriteShadowWarp {
    bool active = false;
    float dx0 = 0.70710678f, dy0 = 0.70710678f, dx = 0.70710678f, dy = 0.70710678f;
    float k = 1, strength = 1;
    // The length factor for art-pack frames rendered from 3D models (tools/render_sprites: their sun
    // stands 58 degrees high, so their shadows are shorter; the same elevation factor of that sun).
    float kPack = 1;
    // Units drawn from 3D-rendered pack frames: their .shadow.png holds only the part of the 58-degree
    // sun's shadow that sticks out from under the model (a thin rim), which cannot be turned / stretched
    // into a long shadow. They cast their silhouette instead (MapRenderer::drawSilhouetteShadow); this
    // is its share against the pack's own shadow (0 at Day .. 1 a little away from it: the Cycle blends).
    float silhouette = 0;
    // The silhouettes' cast length per screen px of the caster's height (cot 58 x kPack: Day 0.62, Dawn
    // 1.37, Dusk 1.44, Night 0.49 - one rule for buildings, vehicles and infantry), the blur of their
    // mask in world px (the wider penumbra of a low sun and of the moon) and its darkness (the share of
    // the light taken at the caster's base: the pack's shadow core 0.5 x the terrain's lit / shade ratio of
    // the time of day x the moon's 0.7; the mask's own blur and far-end fade are its softness, so not
    // `strength`'s fade for long shadows).
    float cast = 0.6249f, soft = 0, dark = 0.5f;
    // The silhouettes' cast direction on the screen: the view's own sun (baseBearing: where its shadows
    // fall at Day, compass degrees - the faithful bake / Reimagined 3D north-east 58, the Designed bake
    // south-east 135) turned by the time of day like the baked terrain's and the 3D view's shadows, never
    // further north than north-east (a shadow falling straight north lies hidden behind what casts it).
    float sx = 0.70710678f, sy = 0.70710678f;
};
SpriteShadowWarp spriteShadowWarp(const SceneLight& l, float baseBearing = 135.0f);

// The Reimagined "Realistic grade" (docs/3d-mode.md "Realistic grade"): the Modern day's warm cast held back -
// the sun a paler straw yellow instead of orange, the haze halfway to neutral, no extra saturation - weighted by how much of the day is
// in l (dawn, dusk and night keep their colours). The identity light (Classic day) is left alone.
void calmDayCast(SceneLight& l);

// The light for a setting; cycleSeconds: effect seconds (game ticks / 20) for TimeOfDay::Cycle
// (one day lasts cycleLength() seconds). lite: the iPad lite profile (no bloom, no lamps).
SceneLight sceneLight(TimeOfDay t, LightingStyle s, double cycleSeconds = 0, bool lite = false);
// Seconds per Cycle day: 960 (16 minutes of game time at the default speed); D2K_CYCLE_SECONDS
// overrides it (recordings).
double cycleLength();
// The multiplayer lobby rule "Sync day/night" (game::MpStart::dayNight 1..4 = Day, Dusk, Night, Dawn): the Cycle
// clock every player draws - the start key's place in the day plus the game time (ticks / 20, `frac` = the
// part of the next tick already drawn). The same on every peer for the same tick; render only.
double syncedCycleSeconds(int startPhase, std::uint32_t ticks, double frac = 0);

const char* timeOfDayName(TimeOfDay t);  // day, dawn, dusk, night, cycle
TimeOfDay timeOfDayFrom(const char* v);
const char* lightingStyleName(LightingStyle s);  // classic, modern
LightingStyle lightingStyleFrom(const char* v);

}  // namespace d2k::render
