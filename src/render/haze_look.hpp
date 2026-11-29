#pragma once
// The "Sandstorm" shroud's uniforms (render/shroud_haze.hpp fills them; pure, no SDL).

namespace d2k::render {

// Uniform block HazeU of the haze shaders (render3d/haze_msl.hpp; cbuffer HazeU in shaders.hlsl).
struct HazeLook {
    float lo[4] = {};        // rgb the dust's dense curtains (sRGB-coded), a the relief's strength (the light's height)
    float mid[4] = {};       // rgb its body, a the detail strength
    float hi[4] = {};        // rgb its thin stretches (a lighter ochre, never pale), a spare
    float wind[4] = {};      // xy the wind's direction (world x, y / 3D z; unit), z clock (s), w world px per screen px (2D)
    float map[4] = {};       // xy the map's size (px), z 1 = the storm goes on beyond the map (2D), w spare
    float sun[4] = {};       // xy the ground direction towards the light (unit), z night 0..1, w spare
    float warm[4] = {};      // rgb the warm (red ochre) patches' tint, a their strength
    float flash[4] = {};     // lightning (render/storm_lightning.hpp): xy its ground point (px), z its reach (px), w the glow now
    float flashCol[4] = {};  // rgb its light, a the bolt's strength now
    float bolt[6][4] = {};   // the bolt: 12 points (xy, zw each; px): 0..7 the channel, 8..11 a branch
    float puff[4][4] = {};   // small gusts (render/storm_gusts.hpp): xy a puff's centre (px), z half its length, w its strength now
    float disc[24][4] = {};  // the own units' clear discs (render/storm_clear.hpp): xy centre (px), z the full-clear radius, w the radius where it ends (0: unused)
};
static_assert(sizeof(HazeLook) == 304 + 24 * 16);

}  // namespace d2k::render
