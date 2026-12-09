# Flatpak / Flathub

OpenD2K's Linux build as a Flatpak for [Flathub](https://flathub.org) (GitHub #48 by boustanihani). Like OpenRA,
OpenMW or DevilutionX, the package contains only OpenD2K: **no game data is ever part of it**; players point the app
at their own copy of Dune 2000 from the data page, through the desktop's file chooser.

| File | What |
|---|---|
| `packaging/flatpak/com.opend2k.OpenD2K.yml` | the manifest (runtime, permissions, modules) |
| `packaging/flatpak/com.opend2k.OpenD2K.desktop` | the desktop entry (installed by CMake) |
| `packaging/flatpak/com.opend2k.OpenD2K.metainfo.xml` | AppStream metadata: store page text, screenshots, OARS rating, releases (installed by CMake) |
| `packaging/flatpak/build_local.sh` | local test build from a working tree (+ lint) |
| `cmake/Desktop.cmake` (`-DD2K_FLATPAK=ON`) | the `/app` install layout |

## What the package is

- **App id** `com.opend2k.OpenD2K` (the project owns `opend2k.com`; Flathub checks that the domain answers over HTTPS).
- **Runtime** `org.freedesktop.Platform` / `Sdk` **26.08** (the current stable branch, December 2026). The runtime has
  SDL 3.4.14, but the manifest builds **SDL 3.4.20** (the version of every OpenD2K release, `cmake/FetchSDL.cmake`) with
  OpenD2K's Vulkan swapchain patch (`cmake/patches/sdl-vulkan-fse-disallowed.patch`) as its own module into `/app/lib`,
  which wins over the runtime's copy.
- **No network during the build** (Flathub builds offline): SDL is a manifest source, zlib and libcurl come from the
  runtime (libcurl is loaded with `dlopen` for the art pack / update downloads), the SPIR-V shader blobs are committed,
  `D2K_FETCH_SDL` / `D2K_FETCH_ZLIB` stay off. The CC0 ground textures of the Designed 3D terrains
  (`tools/fetch_terrain_assets.py`, ambientCG + Poly Haven) are manifest sources of the `terrain-assets` module, with
  pinned sha256s.
- **Layout** (`-DD2K_FLATPAK=ON`): the same folder as the portable Linux package under `/app/lib/opend2k/` (`d2k`,
  `assets/`, `campaigns/`, `licenses/`, README, CHANGELOG, LICENSE) so the program finds its assets next to itself
  (`SDL_GetBasePath`), `/app/bin/opend2k` a two-line script that `exec`s `/app/lib/opend2k/d2k` (flatpak-builder
  rejected a symlinked command), and under `/app/share/` the desktop
  entry, the metainfo and the icons (`assets/icon`: SVG + 16..512 px PNGs) renamed to the app id.
- **User data**: `SDL_GetPrefPath` gives `~/.var/app/com.opend2k.OpenD2K/data/OpenD2K/Dune 2000/` (settings, saves,
  imported game data from the installer, art packs, cutscenes). Uninstalling with `--delete-data` removes it.
- **Window identity**: on Linux the app sets `SDL_SetAppMetadata(..., "com.opend2k.OpenD2K")`, so the Wayland app_id /
  X11 class match the desktop entry (icon and name in the task bar / dock).
- **Updates**: the in-app "new version available" note says to update through the software manager in a Flatpak
  (detected by `FLATPAK_ID` / `/.flatpak-info`) and hides the Download button (Flathub apps never update themselves).

### Permissions

| Permission | Why |
|---|---|
| `--socket=wayland`, `--socket=fallback-x11`, `--share=ipc` | the window (Wayland first; X11 only where there is no Wayland; X11 needs IPC for MIT-SHM) |
| `--socket=pulseaudio` | sound and music (PulseAudio or PipeWire-Pulse) |
| `--device=all` | the GPU (Vulkan / OpenGL) **and gamepads**. `--device=input` would be narrower, but needs Flatpak >= 1.16 (Ubuntu 24.04 and Debian 12 ship 1.14; Flathub's linter then requires `--require-version=1.16.0`), and SDL reads PlayStation / Switch / Steam controllers through `/dev/hidraw*` as well, which `input` does not cover. Revisit when 1.16 is widespread: `--device=dri` + `--device=input` + `--require-version=1.16.0`. |
| `--share=network` | online and LAN multiplayer (room server, direct connections), the art pack download and the update check (HTTPS), the "Receive over Wi-Fi" page (a small local web server another device uploads files to) |
| `--filesystem=xdg-download:ro` | read-only: the data page notices a Gruntmods Edition installer the player downloaded into Downloads and offers to unpack it (`platform/downloads_watch.*`). Without it the player picks the file through the portal. It can be dropped if the Flathub reviewers ask; the feature then simply finds nothing. |

**Not requested**: `--filesystem=home` / `host`. Everything else - the game folder, a CD, the installer elsewhere, PS1
disc images, cutscene installers - goes through SDL3's file dialogs, which use the **XDG desktop portal** inside a
Flatpak (`SDL_ShowOpenFolderDialog` / `SDL_ShowOpenFileDialog`); the portal hands the app a `/run/user/<uid>/doc/...`
path that stays valid across restarts, which the data folder setting stores. Searching `~/Games/Dune 2000` and Wine
prefixes (`platform/data_dir.cpp`) finds nothing in the sandbox; that is expected. A player who wants that can grant it
with Flatseal or `flatpak override --user --filesystem=~/Games:ro com.opend2k.OpenD2K`.

## Build and test locally

Needs Linux with `flatpak` and the Flathub remote, plus Flathub's builder app (flatpak-builder + flatpak-builder-lint):

```sh
flatpak remote-add --user --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
flatpak install --user flathub org.flatpak.Builder org.freedesktop.Sdk//26.08 org.freedesktop.Platform//26.08
packaging/flatpak/build_local.sh                       # -> build-flatpak/ (repo + installed app), lint output
flatpak run com.opend2k.OpenD2K                        # the game
```

`build_local.sh` copies the manifest with the git source of the `opend2k` module replaced by the working tree
(`type: dir`, skipping `game/`, build folders, `.git`, `artpacks/`), puts the SDL patch next to it, builds, installs
and lints the manifest and the build repository.

**In Docker** (no flatpak on the host): a privileged `ubuntu:24.04` container with `flatpak dbus`, the Flathub remote and
the builder app; `flatpak run` needs a system bus (`dbus-daemon --system --fork`) and a session bus
(`dbus-run-session`), and `FP_INSTALLATION=--system` when the SDK was installed system-wide.

**Headless checks inside the sandbox** with your own game data (for the test run only; the data never goes into the
package):

```sh
flatpak run --filesystem=/path/to/Dune\ 2000:ro --env=SDL_VIDEO_DRIVER=offscreen --env=SDL_AUDIO_DRIVER=dummy \
    --env=D2K_RENDERER=sdl com.opend2k.OpenD2K --data "/path/to/Dune 2000/data" --simtest --map H5V1.MAP
# the data page on a virtual X server:
xvfb-run -s "-screen 0 1280x800x24" flatpak run --env=D2K_RENDERER=sdl com.opend2k.OpenD2K \
    --menu-screenshot /tmp/datadir.bmp --menu-page datadir
```

`--simtest` must end with exit code 0 and the same hashes as the native build.

## Submitting to Flathub (owner)

Flathub builds from the **public** repository, so the release that is submitted must contain `packaging/flatpak/`
and the `D2K_FLATPAK` CMake option (0.0.6 or later).

1. Tag the release in the public repository as usual (`v0.0.6`), then in the manifest set `tag: v0.0.6` and
   `commit: <the tag's commit>` (the linter warns about a tag without a commit).
2. Check the metainfo: a `<release>` entry for the version, the screenshot URLs point at the tag
   (`raw.githubusercontent.com/OpenD2K/opend2k/<tag>/docs/media/...`).
3. App verification: Flathub's website (after the first login with the GitHub account) shows a token for
   `com.opend2k.OpenD2K`; publish it as `https://opend2k.com/.well-known/org.flathub.VerifiedApps.txt` (a plain text
   file with the token on one line; Laravel `website/public/.well-known/`). This gives the "verified" check mark.
4. Fork `github.com/flathub/flathub`, create a branch from **`new-pr`**, add the manifest
   `com.opend2k.OpenD2K.yml` and a copy of `cmake/patches/sdl-vulkan-fse-disallowed.patch` at the top of the branch,
   and open a pull request against `new-pr` titled "Add com.opend2k.OpenD2K". Also copy `packaging/flatpak/flathub.json`
   (`{"only-arches": ["x86_64"]}`: x86_64 only for the first submission, owner 2026-12-06; see aarch64 below).
5. Comment `bot, build` on the pull request for a test build, answer the reviewers (permissions, licences, the
   game-data question); after approval Flathub creates `github.com/flathub/com.opend2k.OpenD2K`, where later updates
   are made.

## Per release

In the Flathub repository `flathub/com.opend2k.OpenD2K` (a pull request per release, merged after the test build):
- manifest: `tag` + `commit` of the new public tag; SDL's version / sha256 when `cmake/FetchSDL.cmake` changes it (and
  the patch copy when `cmake/patches/` changes); the runtime version once a year (August, freedesktop SDK).
- upstream (this repository, before tagging): a `<release version="..." date="...">` entry at the top of
  `packaging/flatpak/com.opend2k.OpenD2K.metainfo.xml` (from CHANGELOG.md), new screenshots if the look changed.
- the terrain texture sources only change if `tools/fetch_terrain_assets.py` changes (new sha256s).

## Open questions

- **IP / licences for the reviewers**: decided (owner 2026-12-06): the Flatpak ships **no** picture of the original
  1998 art. `-DD2K_FLATPAK=ON` turns `D2K_SHIP_ORIGINAL_ART_PREVIEWS` off: the 30 watermarked previews (`"watermark":
  true` in `assets/previews/index.json`; an index without them is installed) and the 8 option clips listed in
  `assets/option-clips/original-art.txt` (`render_option_clips.py --list-original`) are left out. The game renders the
  missing previews itself from the player's own data; those descriptions are text only.
  The metainfo licence lists `CC-BY-NC-SA-4.0` for the own preview art; Flathub then shows the app as not fully free
  software. "Dune" / "Dune 2000" appear only descriptively (the app is called OpenD2K).
- **Screenshots**: `enhanced-night.jpg` and `3d-dusk.jpg` (OpenD2K's own rendering with the redesign pack). Flathub
  mirrors them on its media server at build time.
- **aarch64** (decided 2026-12-06: x86_64 only at first, `packaging/flatpak/flathub.json`; add aarch64 once
  checked): Flathub builds x86_64 and aarch64 by default. The code is portable (the Android build is arm64), but
  the deterministic floating point (`d2k_deterministic_fp`) has only been checked against x86-64 hashes on Linux; run
  `--simtest` on an aarch64 Linux machine before enabling it, else ship `flathub.json` with `only-arches: [x86_64]`.
  A multiplayer game between x86-64 and aarch64 players relies on the same bit-exactness (the sync hash will tell).
- **Steam Deck test plan** (desktop mode, Discover): install, start in Game Mode as a non-Steam game, the gamepad
  layout (docs/gamepad.md), the on-screen keyboard for names, the data page through the portal (SD card / USB stick
  with the game), suspend / resume, 1280x800 UI scale, Vulkan on the Deck's GPU.
- **File chooser portal on a real desktop**: not tested yet (the headless checks cannot open the dialog). Check once on
  GNOME and KDE: Choose folder / Choose installer / Original CD / ISO, and that the chosen folder still works after a
  restart (document portal path).
- **Unit tests in the sandbox**: `game_test` / `formats_test` are built by the manifest but not run (flatpak-builder
  removes the build folder); they run in CI and in the release Docker build. `run-tests: true` could run them during the
  Flathub build if wanted (game_test without game data).

## Test results (2026-12-06, 0.0.5 + this branch, freedesktop 26.08, x86_64, Docker on Ubuntu 24.04)

- `flatpak-builder` (org.flatpak.Builder, 1.4.12): build + install OK, no network use outside the manifest sources.
- `flatpak-builder-lint manifest`: only the warning `module-opend2k-source-git-no-commit-with-tag` (filled in at
  release time).
- `flatpak-builder-lint repo`: `appstream-external-screenshot-url` and (with `--mirror-screenshots-url`)
  `appstream-remote-icon-not-mirrored`: the screenshots / icons are mirrored to `dl.flathub.org/media` by Flathub's own
  build; these two are expected outside Flathub's infrastructure.
- `appstreamcli validate`: OK (1 pedantic note); `desktop-file-validate`: OK.
- In the sandbox with the game data passed read-only: `--simtest --map H5V1.MAP` exit 0, save/load hashes
  `fa6fe9de2d1e8aa5` and modern `41227621f000357e` (same as the native builds).
- `--menu-screenshot --menu-page datadir` under Xvfb (X11 fallback, OpenGL): the data page shows "Watching
  /root/Downloads for a Dune 2000 installer..." and "Settings and saves: ~/.var/app/com.opend2k.OpenD2K/data/OpenD2K/Dune
  2000"; assets (previews, models) are found under `/app/lib/opend2k`.
- Size: about 104 MB in the repository (plus a 123 MB `.Debug` extension).
