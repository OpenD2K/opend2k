# Android

OpenD2K builds as an Android app (`android/`, app id `com.opend2k.app`, minSdk 26 / Android 8.0,
arm64-v8a + armeabi-v7a + x86_64, landscape; armeabi-v7a for 32-bit devices such as many Android TVs). Like the iPad build it is a *touch platform* (`kTouchPlatform`): touch
controls, Enhanced graphics by default, phone layout (`render/phone_hud.*`) when the screen's short side
is under 600 dp, the iPad/tablet touch layout above that (`Settings::touchLayout` overrides it).

## Game data
The data page's **Choose installer (.exe)...** opens the system file picker (Storage Access Framework, no
storage permission): the player picks the Gruntmods Edition installer, e.g. from Downloads. SDL returns a
`content://` URI; `InstallerImportTask` copies it into the app's external files folder, unpacks it like any
installer (into the app's private storage, `files/GameData/...`) and deletes the copy.
Alternatively a computer can copy a `Dune 2000` folder or the installer into
`Android/data/com.opend2k.app/files/` over USB (hidden from most on-device file managers since Android 11);
`data_dir.cpp` scans it like the iPad's Documents folder. Uninstalling the app deletes both.

## Art pack download
`src/platform/http_client_android.cpp` is the HTTP backend (`http_client.hpp`): it calls
`org.opend2k.HttpBridge.get` (`android/app/src/main/java`, java.net.HttpURLConnection) through JNI from the
download's worker thread; the class comes from the activity's class loader, the body comes back through
`nativeOnData`, cancels through `nativeCancelled`. Redirects are followed by hand (never to a non-HTTPS URL),
`Range: bytes=N-` resumes, User-Agent `OpenD2K/<version>`. Packs install into the app's private storage
(`SDL_GetPrefPath`/artpacks). `res/xml/network_security_config.xml` allows plain http only to localhost /
127.0.0.1 (a local test server: `adb reverse tcp:8765 tcp:8765` + `artPackManifestUrl=` in settings.ini).

## Build
Needs JDK 17 (`JAVA_HOME`) and the Android SDK (`ANDROID_HOME`) with `platforms;android-35`,
`build-tools;35.0.0`, `ndk;27.2.12479018`, `cmake;3.31.6`. Gradle comes with the wrapper.

```
tools/release/package_android.sh            # build-release/OpenD2K-<ver>-android.apk (+ .sha256)
tools/release/package_android.sh --debug    # debug-signed, for sideloading tests
```

Gradle's `externalNativeBuild` runs the repository's `CMakeLists.txt`; its `ANDROID` branch builds
`libmain.so` (`main.cpp` via SDL_main) next to SDL's `libSDL3.so` (FetchContent, `cmake/FetchSDL.cmake`).
The Java side is SDL's own `SDLActivity`, taken from the SDL source tree (`-Psdl.dir=`; the script
downloads the tarball pinned in FetchSDL.cmake), so Java and native SDL always match.
In Android Studio: open `android/`, put `sdl.dir=<SDL source>` in `android/local.properties`.

### Checks on a device ABI (32-bit)
The simulation must give the same results on every ABI (lockstep multiplayer, saves). `-DD2K_ANDROID_TESTS=ON` (with
the NDK toolchain, outside Gradle) also builds the command-line `d2k` (`SDL_MAIN_HANDLED`) and `game_test`, with SDL and
libc++ linked statically (`-DANDROID_STL=c++_static`; an emulator's ARM translation does not search
`LD_LIBRARY_PATH`); `-DD2K_TEST_DATA_DIR=/data/local/tmp/d2k/data` is where the tests look for game data (and
`../campaigns` next to it). Run them with `adb shell` and `D2K_ANDROID_CLI=1` (skips the APK asset unpacking, which
needs SDL's Java side). The data folder names are case-sensitive there (`maps`, `Missions`, `bin`).
Legion results (2026-12-06, dev d722c0c + the fixes below; API 30 x86 emulator image, armeabi-v7a through its ARM
translation): `--simtest --map H5V1.MAP` gives `fa6fe9de2d1e8aa5` / `41227621f000357e` on x86 and armeabi-v7a, as on
64-bit; `game_test` passes with game data; a headless lockstep game (`--host` on Windows x64, `--join 10.0.2.2` from the
emulator, 3000 ticks, sync hash every 100) ends `status=ok` with equal hashes on both sides.
Fixed for 32-bit: `Side::prevBuildingIcons` / `prevUnitIcons` were `std::size_t` and saved by size (4 bytes on 32-bit
instead of 8: a different save file and sync hash); the simtest's distance searches used `long` with `1L << 40`.

## Signing
Release APKs are signed with the project key, which is **never in the repository**. It is held by the
owner (generated 2026-11-13 on the Windows build machine, PKCS12, alias `opend2k`, RSA 4096, 30 years;
certificate SHA-256 `99:34:B6:C6:81:44:F9:8E:DC:9C:0F:A2:EB:A5:26:AB:60:1A:9A:DF:13:85:31:AE:7A:8C:53:A0:94:A8:9F:0A`).
Every future update must be signed with the same key or Android refuses to install it over the old one.
`package_android.sh` takes it from the environment: `D2K_KEYSTORE` (path), `D2K_KEYSTORE_PASS`
(optional `D2K_KEY_ALIAS`, `D2K_KEY_PASS`), handed to Gradle as `ORG_GRADLE_PROJECT_*` properties.

## Notes
- Renderer: SDL's GPU renderer on Vulkan where available (the 3D mode needs it); otherwise SDL falls back
  to OpenGL ES (2D only).
- Back button / gesture: SDL_HINT_ANDROID_TRAP_BACK_BUTTON; the app turns SDL's AC Back key into Escape
  (the in-game menu, a page back).
- Orientation: SDL_HINT_ORIENTATIONS "LandscapeLeft LandscapeRight" (SDLActivity ignores the manifest's
  screenOrientation for a resizable window).
- Full screen on wide phones (RedMagic 10 Pro, 2480x1116 = 20:9; issue: black bars): the theme sets
  `windowLayoutInDisplayCutoutMode` (shortEdges from API 28 in `values-v28`, always from API 30 in `values-v30`;
  SDLActivity only requests `always` at run time, and not below API 30), the manifest declares
  `resizeableActivity` and `android.max_aspect` 3.0 (OEM compat modes letterbox apps without a wide max aspect).
  The map/3D scene covers the whole window; only UI stays in `SDL_GetWindowSafeArea`. Graphics: Original rounds the
  auto game size UP (`Settings::gameResolution`), so a non-multiple window crops less than one game pixel instead of
  leaving a black column/row. Not testable without a device: if bars remain, check the phone's per-app
  "full screen display" switch.
- Swapchain: the surface usually starts smaller (system bars, cutout) and grows when immersive fullscreen
  applies; SDL sends RESIZED but no PIXEL_SIZE_CHANGED, so SDL_gpu 3.4 keeps the first Vulkan swapchain
  (cropped, stretched picture, taps off). App re-sets the frames in flight on every resize, which rebuilds it.
- Scale: SDL's window coordinates are pixels on Android; the density is the display scale.
  `pointer.hpp`: `windowToPixels()` (window coordinates -> pixels, 1 here) vs `pixelsPerPoint()` (UI scale =
  the density here); identical on the other platforms. Phone layout below 600 dp short side.
