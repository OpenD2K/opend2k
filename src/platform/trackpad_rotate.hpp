#pragma once
// The trackpad's rotate gesture (GitHub #131; platform/trackpad_rotate.mm, other platforms: the stubs). SDL 3.4 reports
// a trackpad's two-finger scroll (SDL_EVENT_MOUSE_WHEEL) and pinch (SDL_EVENT_PINCH_*) but not its rotation, and the
// OS never hands out the fingers on a trackpad (the touchscreen's twist is worked out from the finger events instead,
// platform/touch_controls.cpp). So the gesture is read natively:
//   macOS: a local NSEvent monitor for NSEventTypeRotate on the game's window;
//   iPadOS: a UIRotationGestureRecognizer on SDL's view that takes the trackpad (UITouchTypeIndirectPointer) only, so
//           a twist on the screen stays with the touch controls; it recognises together with SDL's pinch.
// Both run on the main thread (as the SDL event loop) and add up the change; the App takes it once per frame and hands
// it to Session::touchRotate (3D: turns the camera, as the twist on the screen). Apple TV: nothing.

#include <SDL3/SDL.h>

namespace d2k::platform {

#ifdef __APPLE__
// Starts listening for the window's rotate gesture (once; again for another window replaces it).
void installTrackpadRotate(SDL_Window* w);
// The rotation since the last call, radians, positive = clockwise on the screen (touchRotate's sense); 0 when none.
float takeTrackpadRotation();
#else
inline void installTrackpadRotate(SDL_Window*) {}
inline float takeTrackpadRotation() { return 0.0f; }
#endif

}  // namespace d2k::platform
