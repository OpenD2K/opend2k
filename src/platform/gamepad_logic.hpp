#pragma once
// Pure helpers of the gamepad layer (platform/gamepad.hpp; docs/superpowers/specs/2026-12-06-gamepad-design.md), kept
// free of SDL state so game_test can check them: the virtual cursor's speed curve, the panel highlight's neighbour pick,
// the tap / hold / double-tap timing of one button, the ring menu's slice under a stick and the stick dead zone.

#include <cstdint>
#include <span>

namespace d2k::platform::pad {

// Stick dead zone and shaping: |v| below kDeadZone = 0, then rescaled to 0..1 (the direction kept).
inline constexpr float kDeadZone = 0.18f;
// The device becomes the active one beyond this deflection (sticks and triggers, spec "Active device").
inline constexpr float kActivateDeflection = 0.25f;
// A press and release within this many output pixels (x the UI scale) of the press point is a click, not a box.
inline constexpr float kClickSlop = 6.0f;
inline constexpr double kDoubleTapSecs = 0.30;  // A twice on the same spot: every unit of that type
inline constexpr double kHoldSecs = 0.5;        // groups: hold = assign; panel: A repeats after this
inline constexpr double kRepeatSecs = 0.15;     // panel: held A repeats this often after kHoldSecs
inline constexpr double kGroupAgainSecs = 0.4;  // a group's button tapped again within this: centre the view
inline constexpr double kStartHoldSecs = 0.6;   // long Start = tactical pause

// One stick axis pair -> shaped (x, y) with the radial dead zone; |result| <= 1.
void shapeStick(float rawX, float rawY, float& x, float& y);

// The virtual cursor's speed in output pixels per second for a shaped deflection 0..1 held for `heldSecs`, on a
// battlefield `viewW` pixels wide. Base (PS1, 240 px/s on a 384 px screen): ~60 % of the width per second at full tilt,
// ramping up to 1.6x after a second held; a small push stays slow for fine aiming (cubic response).
float cursorSpeed(float deflection, double heldSecs, float viewW);

// Panel navigation: the nearest rectangle from `from` in direction dir (0 up, 1 right, 2 down, 3 left), judged by the
// centres: only rectangles whose centre lies in that half-plane (beyond a small tolerance) count, and a sideways offset
// costs twice the distance along the direction. -1 when there is none.
struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
};
int pickNeighbour(std::span<const Rect> rects, int from, int dir);

// Ring menu: the slice (0..slices-1, 0 = up, clockwise) a stick points at, or -1 inside the inner dead zone (0.5).
int ringSlice(float x, float y, int slices);

// The tap / hold / double-tap timing of one button. Feed press / release with the time; poll() each frame.
class ButtonTimer {
public:
    enum Event : std::uint8_t { None, Tap, DoubleTap, Hold };
    // A press at time t.
    void press(double t);
    // A release at time t: Tap or DoubleTap (a second tap within kDoubleTapSecs of the first tap's release), or None
    // when the press had already turned into a Hold.
    Event release(double t);
    // Hold once the button has been down for holdSecs (once per press).
    Event poll(double t, double holdSecs = kHoldSecs);
    bool down() const { return down_; }
    double heldFor(double t) const { return down_ ? t - downAt_ : 0.0; }
    void reset() { *this = ButtonTimer{}; }

private:
    bool down_ = false, held_ = false;
    double downAt_ = 0, lastTapAt_ = -1e9;
};

// A stick or the D-pad used as a menu / panel direction: one step on the push, then repeats while held (0.35 s, then
// every 0.12 s). Returns the direction (0 up, 1 right, 2 down, 3 left) to step this frame, or -1.
class DirRepeat {
public:
    int update(float x, float y, double t);
    void reset() { dir_ = -1; }

private:
    int dir_ = -1;
    double next_ = 0;
};

}  // namespace d2k::platform::pad
