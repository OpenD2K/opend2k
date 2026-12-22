#pragma once
// On-site building animation. Units are world pixels about the centre
// of the foundation, +Y up, +Z south. Shared between both renderers.
#include <algorithm>
#include <array>
#include <cstdint>

namespace d2k::formats { struct Model3D; }

namespace d2k::render::site {

// Bounding box beyond the occupied cells. Includes the 40 px maximum
// drop of a lifted roof part, the beam, motor and top fairing.
inline constexpr float kSideSpace = 6.f, kOverhead = 64.f;

enum class Piece : std::uint8_t { Sill, Rail, Mat, Cart, Mast, Piston, Cap, Truss, Winch, Line, Yoke, Count };

struct Lift {
    float x = 0, top = 0, z = 0;  // top centre of a roof module at rest
    float start = 0, duration = 0, drop = 0, height = 0;
};
struct Layout {
    float width, depth, roof;
    Lift lift{};
};
struct Instance {
    Piece piece = Piece::Count;
    float x = 0, y = 0, z = 0, sx = 1, sy = 1, sz = 1;
};
struct Pose {
    std::array<Instance, 24> items{};
    int count = 0;
};

// Keep time at both ends for delivery and retraction. The last roof
// seats at mesh progress .90, before the bridge splits in site time.
// These inverse clocks also keep the welding sparks on each joint.
inline constexpr float kStart = .11f, kSpan = .69f;
inline float meshTime(float p) { return std::clamp((p - kStart) / kSpan, 0.f, 1.f); }
inline float siteTime(float mesh) { return kStart + mesh * kSpan; }

// Follow a lowering part if one fits the crane. Otherwise the travelling
// head makes a finishing pass over the roof. Never advances a world tick.
bool canLift(const Layout& site, const Lift& load);
float hoistHeight(const Lift& load, float progress);
Pose pose(const Layout& site, float progress);
// The spreader follows the actual top edge of the central panel in 2D.
inline constexpr float kProjection = .86f;
Pose spritePose(const Layout& site, float progress, float front);
// Depth of each wall panel in the 2D art. u is horizontal across the site.
float panel(float u, float reveal);
// A single kit, one mesh per Piece. Renderers keep their own copy.
formats::Model3D makeCrane();

}  // namespace d2k::render::site
