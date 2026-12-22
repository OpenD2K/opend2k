#pragma once
// Compile-time platform facts (no SDL): the iPad build (docs/ios.md) switches a few defaults and
// the input to touch. TARGET_OS_IOS is also set for Mac Catalyst, which we do not build.

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include "platform/device_class.hpp"

#include <string>

namespace d2k::platform {

#if defined(TARGET_OS_IOS) && TARGET_OS_IOS
inline constexpr bool kIOS = true;
#else
inline constexpr bool kIOS = false;
#endif

// Apple TV (docs/tvos.md): no touch screen and no Files app; the Siri Remote / game controllers are gamepads
// (platform/gamepad.hpp), always full screen on the TV.
#if defined(TARGET_OS_TV) && TARGET_OS_TV
inline constexpr bool kTVOS = true;
#else
inline constexpr bool kTVOS = false;
#endif

#if defined(__ANDROID__)
inline constexpr bool kAndroid = true;
#else
inline constexpr bool kAndroid = false;
#endif

// Touch-first platform: touch controls (platform/touch_controls.hpp), no edge scrolling by the
// pointer, the data folder from the app's Documents (iPad: Files app; Android: the app's external
// files folder, Android/data/com.opend2k.app/files), Enhanced graphics by default.
inline constexpr bool kTouchPlatform = kIOS || kAndroid;
// A device app (iPad / iPhone, Android, Apple TV): always full screen at the screen's own resolution, sandboxed (no
// desktop file dialogs, no Downloads folder, no window / display-mode options), no OS mouse cursor by default.
inline constexpr bool kDevicePlatform = kTouchPlatform || kTVOS;

// The device model ("iPad7,11"; in the Simulator the simulated model; elsewhere hw.machine /
// "" when unknown) and its performance class (platform/device_class.hpp). The graphics chip counts once
// setDeviceGpu told its name (after the renderer is made). D2K_TEST_DEVICE_GPU=NAME: this computer counts as a
// phone with that chip and 8 GB of memory (tests of the defaults).
std::string deviceModel();
void setDeviceGpu(const std::string& name);
DeviceTier deviceTier();
bool testDevice();  // D2K_TEST_DEVICE_GPU is set
// An iPhone (or the iPhone Simulator): the phone layout's Auto choice (Settings::touchLayout).
bool isPhoneDevice();

}  // namespace d2k::platform
