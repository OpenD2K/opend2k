# Meta Horizon OS (Meta Quest)

On Horizon OS (Meta VR OS SDK 207+) the Android app supports *stereo surface composition*:
the system shows the left half of a Full SBS frame to the left eye, the right half to the
right eye (a regular app window, no immersive VR session).

## Build
The standard Android build ([docs/android.md](android.md)), no extra dependencies. `HorizonStereo.java`
calls `metavr.view.SurfaceViewExt.setStereoComposition` through reflection; the API is
part of the OS, no Meta SDK is downloaded or packaged. SDL's Java code is unchanged.

## Settings
On supported devices the Full SBS stereo format uses the native composition; the other
formats work as on other devices. Swap eyes is ignored while the system composes the eyes
(it knows which eye is which); the saved value is kept.

## Notes
- Swapchain: in SBS the system doubles the default buffer width (Vulkan's `currentExtent`),
  but the surface and SDL's window stay W x H. SDL sizes its swapchain from the window,
  not `currentExtent` (except on Apple platforms), so each eye would get a W/2 x H picture.
  `SurfaceHolder.setFixedSize(2W, H)` makes SDL render at full resolution per eye;
  `setSizeFromLayout()` restores mono.
- Resize: the SurfaceView uses `match_parent` instead of SDL's `wrap_content` (with a
  fixed surface size the panel could shrink but not grow). The fixed size follows the
  panel; both the size and composition survive surface recreation, but not a new view.
- Switching: surface size first, then composition (after `surfaceChanged`), then the
  renderer's layout. The UI and rendering threads can still disagree for a frame
  (a stretched picture or two squeezed halves). The composition API provides no
  acknowledgement from the compositor; a call returning without an exception is treated as
  success. A failed switch on restores the usual surface and Full SBS, keeping the setting;
  it is tried again when the setting changes. The reason is logged.
- Input: Android's pointer coordinates are relative to the view, SDL's to the surface.
  The touch and generic-motion listeners scale pointer events by surface / view size
  (joystick events unchanged). The wrappers are re-installed after SDL's resume handling
  (activity resume, window focus gain, surface change).
