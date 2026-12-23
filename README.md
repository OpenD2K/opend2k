# OpenD2K

*Faithful to the original gameplay, inspired by the original art, reimagined for modern graphics.*

**OpenD2K is a native, open-source rebuild of the original *Dune 2000* (Westwood, 1998)** for macOS,
Windows, Linux, Android and iPad / iPhone. It plays the original game, from the original game files, with the
original rules: the game logic is reimplemented in modern C++ (C++20, SDL3) from a study of the original
executable, down to its random-number calls and known quirks, so missions, the AI, the economy and
combat behave as they did in 1998. On top of that come optional modern graphics, a 3D battlefield and
quality-of-life features, each behind a setting.

> **Not OpenRA.** OpenRA's Dune 2000 mod (called "d2k") is a separate project with its own engine and
> rules. OpenD2K is a faithful rebuild of the original game itself.

> **You need your own copy of Dune 2000.** OpenD2K contains no game data. It reads the original CD, an installed
> game or the *Gruntmods Edition* installer directly, on every platform — no Windows or Wine needed to unpack it.

Current release: **0.0.7**: [download the latest release](https://github.com/OpenD2K/opend2k/releases/latest) · what changed: [CHANGELOG.md](CHANGELOG.md).
Downloads: [Releases](https://github.com/OpenD2K/opend2k/releases) · Bugs: [Issues](https://github.com/OpenD2K/opend2k/issues) ·
Ideas and questions: [Discussions](https://github.com/OpenD2K/opend2k/discussions) · Chat: [Discord](https://discord.opend2k.com)

OpenD2K is free and stays free. If you want to help with servers, test devices and time, you can
[support its maintainer on GitHub Sponsors](https://github.com/sponsors/Alexpop2). It is voluntary, and nobody gets extra features for it.

## What's new in 0.0.7

- **Map editor**: open any map (originals open as your own copy), paint terrain with automatic borders, spice, starts
  and worm spots, symmetric painting for fair maps, copy and paste, decorations, **mission events** as readable rules,
  Check map, Test and Share.
- **AI assistant support**: any AI app that speaks MCP (Claude, ChatGPT and others) can build a map and a mission in
  the open editor while you watch; every step can be undone. Off by default ([docs/editor-mcp.md](docs/editor-mcp.md)).
- **Map generator** with shareable map codes and start kits, and **huge maps**: up to 255 x 255 with the original
  game logic, up to 1024 x 1024 as Experimental.
- **Fog of war** (optional), **new Atreides, Ordos and Harkonnen barracks**, decoration props, **Field orders** as the
  new default sidebar for new players, independent factory queues, group repairs, new optional rules and a smarter
  Modern AI.
- **OpenD2K Launcher**: installs the game and updates it and your art packs, downloading only what changed. macOS
  builds are now signed and notarised by Apple. Full list with every credit: [CHANGELOG.md](CHANGELOG.md).

## Trailer

[![OpenD2K 0.0.1 trailer: Original, Enhanced 2D and 3D (YouTube)](docs/media/trailer-thumbnail.jpg)](https://www.youtube.com/watch?v=pWEZdnSceE8)

**[Watch the trailer on YouTube](https://www.youtube.com/watch?v=pWEZdnSceE8)** (1 min: Original, Enhanced 2D, day / night and 3D).
Original game art © Westwood Studios / Electronic Arts; the music is our own.

## Screenshots

![The original 1998 graphics next to OpenD2K's Enhanced 2D mode](docs/media/original-vs-enhanced.jpg)
*Left: the original 1998 graphics (Graphics: Original; Dune 2000 art © Westwood Studios / Electronic Arts, shown
for comparison). Right: the same battle in OpenD2K's Enhanced 2D mode with the redesign art pack.*

![Enhanced 2D at night](docs/media/enhanced-night.jpg)
*Enhanced 2D at night: Modern lighting, lamps and building lights, redesigned art pack.*

![The 3D mode at dusk](docs/media/3d-dusk.jpg)
*Graphics: 3D at dusk: terrain relief, sun shadows, the redesigned 3D models.*

## Features

- **The original game, faithfully** (*Graphics: Original*): all three campaigns with the original
  campaign map, briefings and scoring, skirmish against the original computer player, the original menus
  and in-game interface, original controls, sounds, music and cutscenes (PC VQA movies, or the PlayStation
  versions from a disc image). Pixel-exact sprites and the original sidebar at an integer scale.
- **Enhanced 2D** (*Graphics: Enhanced*, the default for new players): a modern interface, high-quality
  sprite scaling or replacement art packs, soft shroud, health bars and a "classic view" key (Tab) that
  shows the 1998 graphics while held.
- **3D mode** (*Graphics: 3D*): a 2.5D battlefield with terrain relief, sun light and shadows, a rotating and
  tilting camera, animated 3D models for units and buildings — Metal, Direct3D 12 or Vulkan.
- **Modern effects** (optional): new weapon effects, building destruction, refinery processing, harvest dust,
  spice blooms, damage smoke.
- **Faithful terrain** (optional): designed terrain with modelled cliffs and CC0 materials that follows each
  map's own layout, in Enhanced 2D and in 3D.
- **Redesigned models** (separate download, see below): new 3D models for the units and buildings and the
  2D sprites rendered from them. The first versions are simple; high-detail redesigns are ongoing.
- **Original or modern controls**, extended production queues, factory rally points, game speed and other
  quality-of-life options — every non-original feature can be switched off. An optional cheat menu.
- **Save anywhere**: complete save games (battles and the campaign map) that continue bit-identically.
- **Multiplayer and co-op**: internet, LAN and direct IP; versus, co-op skirmish and the campaigns in co-op;
  replays of every network game.
- **The Emperor campaign** "The Hidden Hand" (OpenD2K's own, nine missions), next to the three original campaigns.
- **Community content**: Gruntmods community campaigns and custom missions, including the community
  patch's extended mission events. Play any mission as any side.
- **Time of day and lighting** (optional, Enhanced and 3D): dawn, dusk, night or a day–night cycle, modern
  lighting with lamps and headlights at night, HDR rendering and HDR displays, quality settings.
- **Languages**: English, French, German and Spanish (from the game data), Russian (including PC and
  PlayStation voice options), Ukrainian, Dutch, Simplified Chinese (简体中文) and Polish (Polski) text. [Language settings](docs/languages.md).
- **Android, iPad and iPhone**: touch controls and a phone layout. Android: a sideloaded APK. iPad / iPhone / Apple TV:
  the TestFlight public beta, an unsigned IPA to sideload, or built from source ([docs/ios.md](docs/ios.md)).

## Getting the game data

OpenD2K needs the data files of **your own copy of Dune 2000**; it does not include them. Supported:

- the original 1998 CD (or an `.iso` image of it): **Original CD / ISO…**;
- an installed game: **Choose folder…** → the `Dune 2000` folder that contains `data`;
- the *Dune 2000 Gruntmods Edition* installer (`Dune 2000 Gruntmods Edition 1.6.7.exe`) and its cutscene installers:
  **Choose installer (.exe)…**. OpenD2K unpacks them itself (nothing is executed) into its own application-data folder;
- cutscenes also from loose `.VQA` files or a PlayStation disc image (`.cue` + `.bin`).

Start OpenD2K: when it finds no game, it shows the data page with these buttons.

OpenD2K also finds a game folder placed next to it and the usual install locations; see
[docs/building.md](docs/building.md#first-start-game-data).

## Install and run

Downloads are on the [Releases](https://github.com/OpenD2K/opend2k/releases) page.

**macOS 11 or later** (Apple Silicon and Intel): `OpenD2K-<version>-macos-universal.zip`. Unzip and move
`OpenD2K.app` to Applications. Since 0.0.7 the game and the OpenD2K Launcher are signed and notarised by Apple, so
macOS only asks once whether to open an app downloaded from the internet. (Up to 0.0.6 the first start was blocked:
*System Settings → Privacy & Security* → **Open Anyway**.)

**Windows 10 (1903) / 11, x64**: `OpenD2K-<version>-windows-x64.zip`. Unzip anywhere and start
`OpenD2K.exe` (`d2k.exe` is the same program with a console window and the command-line options).
SmartScreen may warn about an unknown publisher: *More info → Run anyway*.
Windows 7 and 8.1 work too (confirmed by players, not tested by us): there is no Direct3D 12 there, so 3D uses Vulkan if
your graphics driver has it. If the game says 3D is not available, update the graphics driver (from AMD, NVIDIA or Intel's
site; the GPU must support Vulkan) and choose **Options → Graphics → Graphics API: Vulkan**, then restart; without Vulkan,
Enhanced 2D still works. The in-game art pack download needs TLS 1.2: on Windows 7 install the Windows update
**KB3140245**, or download the zip by hand (see *The redesigned art pack*). On Windows 7 keep your Windows user name and the game folder in Latin letters, or use the
portable mode below (a folder next to `OpenD2K.exe`, no AppData); see *Troubleshooting: saves, art packs, data folder*.

**Linux x86-64** (glibc 2.38 and libstdc++ of GCC 13 or newer: Ubuntu 24.04, Debian 13, Fedora 39 or later):
`OpenD2K-<version>-linux-x86_64.tar.gz`. Unpack and run `./d2k` in the folder. Needs X11 or Wayland, and
Vulkan drivers for the 3D mode. The file pickers use the desktop portal or `zenity`; without them start
with `./d2k --install-from "Dune 2000 Gruntmods Edition 1.6.7.exe"` or `./d2k --data DIR`.

**Android 8.0 or later** (arm64 / x86_64): `OpenD2K-<version>-android.apk`. Open the file on the device and allow
your browser or file manager to *install unknown apps* when Android asks (the APK is not on Google Play).
In the game, **Choose installer (.exe)…** picks an installer you copied to the device (e.g. in Downloads). Updating: install the
newer APK over the old one (settings, saves and the game data are kept).

**iPad / iPhone (iPadOS / iOS 17+) and Apple TV (tvOS 17+)**:
- **TestFlight (easiest)**: install Apple's free [TestFlight](https://apps.apple.com/app/testflight/id899247664) app,
  then open **https://testflight.apple.com/join/tsKcZGvK** on the device and tap Accept, then Install. No re-signing;
  new versions arrive through TestFlight. On Apple TV the data page offers **Receive files over Wi-Fi**: send the
  game files from your phone or computer.
- **Sideload the unsigned IPA** `OpenD2K-<version>-ios-unsigned.ipa`: sign and install it with
  [AltStore](https://altstore.io) / [SideStore](https://sidestore.io) or [Sideloadly](https://sideloadly.io) using a
  (free) Apple ID, or install it with [TrollStore](https://github.com/opa334/TrollStore) on the iOS versions it
  supports. With a free Apple ID the app expires after **7 days** and must be re-signed (AltStore / SideStore
  refresh it; your data and saves stay), and at most 3 sideloaded apps can be active at a time.
- **Build it from source** with Xcode and install it with your own Apple ID.

All three: [docs/ios.md](docs/ios.md). Game data: copy your Dune 2000 installer `.exe` (or a `Dune 2000` game folder) into *Files → On My iPad / iPhone →
OpenD2K* (or drag it onto OpenD2K in Finder's device "Files" tab), then tap **Unpack** on the data page.

### Where are my settings and saves?

Settings (`settings.ini`), saved games (`saves`), the game data unpacked from the installer (`GameData`), imported
cutscenes and the downloaded art pack all live in one folder outside the app. The easiest way to get there: open
**Options → Data Folder** and click **Open data folder** (in the Enhanced menus the button is also at the bottom of
**Options**); the folder's path is written next to the button. By hand:

- **Windows**: press **Win+R**, paste `%APPDATA%\OpenD2K` and press Enter (or paste it into File Explorer's address
  bar), then open `Dune 2000`. The real path is `C:\Users\<you>\AppData\Roaming\OpenD2K\Dune 2000`; `AppData` is
  hidden in Explorer by default, which is why typing the path is easier. In portable mode (below) everything is in
  the `UserData` folder next to `OpenD2K.exe` instead.
- **Mac**: in Finder choose **Go → Go to Folder...**, paste `~/Library/Application Support/OpenD2K/Dune 2000` and
  press Enter.
- **Linux**: `~/.local/share/OpenD2K/Dune 2000` (or `$XDG_DATA_HOME/OpenD2K/Dune 2000`).
- **Android, iOS**: the app's own storage (kept across updates).

Version 0.0.2 used a folder named `d2k-mac` instead of `OpenD2K`; newer versions move it to the new place by
themselves on the first start, so your settings and saves are kept.

### Troubleshooting: the game does not start or freezes

If a start crashes or is killed, the next start runs once in **safe mode** (windowed, Graphics API Auto, no 3D, no HDR
output) and says so; your saved settings are not touched. You can force it by holding **Shift** while the game starts
or with `--safe-mode`. Then fix the setting in **Options → Graphics** (for example the Graphics API, fullscreen or the
3D look). To edit `settings.ini` by hand it is in the folder above: Windows `%APPDATA%\OpenD2K\Dune 2000\settings.ini`,
Mac `~/Library/Application Support/OpenD2K/Dune 2000/settings.ini`, Linux `~/.local/share/OpenD2K/Dune 2000/settings.ini`
(delete the file to reset everything; `gpuDriver=auto`, `fullscreen=0` and `graphics=enhanced` are the usual fixes).
`opend2k.log` in the same folder says what failed - please attach it to a bug report. If the picture is too heavy at
your screen's full resolution, use **Options → Graphics → Display → Resolution (fullscreen)**.

### Troubleshooting: saves, art packs, data folder (Windows 7, portable mode)

**Where everything is.** Settings, `saves\`, `opend2k.log`, `artpacks\`, the unpacked game data, downloads: Windows
`%APPDATA%\OpenD2K\Dune 2000\` (the log's second line says exactly which folder is used). **Options → Data folder →
Open data folder** opens it. A failed save now says `Could not save to <file>: <reason>` and writes the same to the log.

**Keep everything next to the game (portable mode).** Create an empty text file named `portable.txt` (or an empty folder
named `portable`) next to `OpenD2K.exe`. The game then keeps ALL its data - settings, saves, logs, art packs, game data,
downloads - in a `UserData` folder next to the exe and never touches AppData. Move the whole folder to move the game.
(A `portable` folder that is NOT empty is the old read-only content mode of private builds.) The same from the command
line, for any folder: `OpenD2K.exe --user-dir D:\OpenD2K-Data`. If the folder cannot be written the game says so in the log
and uses the normal folder. Do not put the game into `C:\Program Files` for this.

**Art packs installed by hand.** Each zip holds one folder; extract the zips so that the folders sit directly in the
`artpacks` folder (`%APPDATA%\OpenD2K\Dune 2000\artpacks\`, or `UserData\artpacks\` in portable mode):

| zip | folder it must create inside `artpacks\` | game finds it by |
|---|---|---|
| `OpenD2K-redesign-pack-<v>.zip` | `opend2k-redesign\` | `opend2k-redesign\pack.ini` |
| `OpenD2K-reimagined-models-pack-<v>.zip` | `models-reimagined\` | its `models\` folder |
| `OpenD2K-photo-terrain-pack-<v>.zip` | `photo-terrain\` | its `*.d2kt` files |
| `OpenD2K-ground-clutter-pack-<v>.zip` | `ground-clutter\` | its `clutter\` folder |
| `OpenD2K-ru-ai-voices-pack-<v>.zip` | not an art pack: contents go to `Voices\ru-ai\` (`GAMESFX\`, `text_ru.tsv`) | `Voices\ru-ai\GAMESFX` |

The `.sha256` files and `installed.ini` are not needed (only the in-game download writes them). The game also accepts a
folder one level too deep (`artpacks\<zip name>\opend2k-redesign\pack.ini`); if the files lie directly in `artpacks\`
or the folder has no `pack.ini`, **Options → Art pack** says what to fix.

### Updating

**Options → Updates** shows whether a newer OpenD2K is out (it asks GitHub when you open Options — never at
startup — and the switch "Check for updates when Options opens" turns that off). **Download** opens the file for
your system in the browser; the game does not replace itself. To update, replace the app (or unpack the new zip
anywhere — the old folder can be deleted). Everything the game keeps — settings, saves, the game data unpacked from
the installer, imported cutscenes and voices, the downloaded art pack — is in the settings folder above, not in
the app, so nothing has to be downloaded or imported again. If the game data folder you picked was next to the old
app and is gone, the game looks again in the usual places (next to the new app, the unpacked installer copy …) and
asks only when it finds nothing. The art pack is downloaded again only when a new pack version is published.

### The redesigned art pack

`OpenD2K-redesign-pack-<version>.zip` holds the redesigned 3D models and the sprites rendered from them (~580 MB).
The 0.0.7 pack brings the new Atreides, Ordos and Harkonnen barracks and the decoration props.
Optional extras for the 3D (Reimagined) look: `OpenD2K-reimagined-models-pack-<version>.zip`,
`OpenD2K-photo-terrain-pack-<version>.zip` and `OpenD2K-ground-clutter-pack-<version>.zip`; the lighter
*Previous models* `OpenD2K-previous-models-pack-<version>.zip`; and the Russian AI
voices `OpenD2K-ru-ai-voices-pack-<version>.zip` (also Ukrainian `uk`, Chinese `zh` and Dutch `nl`).
**Easiest: Options → Art pack → Download** in the game (**Get all for 3D** takes the extras too; also offered on the
Graphics page's 3D tab). The game
fetches it from this repository's GitHub release, checks its SHA-256, installs it into the settings folder's
`artpacks/` and selects it. It looks for a newer pack only when you open Options (switch that off on the same
page) and downloads nothing unless you press Download; the only data sent is a standard web request.

By hand: download the zip from the release page and unzip it into an `artpacks` folder next to the program or in
the settings folder above (the zip contains the folder `opend2k-redesign/`, so you get
`artpacks/opend2k-redesign/pack.ini`). On Linux the in-game download needs libcurl (`libcurl4`, installed on most
desktops); without it the page links to the release. Then:
- 2D: Options → Graphics → *Custom* → **Art: opend2k-redesign** (the Enhanced and 3D presets keep it);
- 3D: **3D models: New (art pack)** uses the installed pack.

Without the pack, Enhanced uses the original sprites and 3D shows the built-in models and sprites.

## Multiplayer and co-op

**Main menu → Multiplayer** (both front ends). Everybody needs the same OpenD2K version and their own game data.
- **Internet** (first tab): the public games of all three server regions (America, Europe, Asia) in one list, with
  their ping. Join one with a double click, or type a friend's **room code** (Paste takes an invite). To host, pick
  the mode (Versus / Co-op skirmish / Co-op mission), *Choose map...* and **Host public game** or **Host private game**
  (listed or code-only, optionally with a password) and send the room code to your friends. No account, no port
  forwarding: the game connects directly where it can and through the server's relay where it cannot.
- **Host on LAN / Join on LAN**: games on your network are found by themselves; *Join on LAN* also takes an IP
  address (UDP port 47100) for direct play.
- **The lobby**: houses, free colours, teams, start positions, computer players, chat and Ready. The host's rules
  apply to everybody (credits, tech level, worms, crates, game speed, unit movement, tactical pause...); your
  graphics, controls and sound stay your own. In the game: **Enter** chats, **Alt + click** pings the map, every
  network game is saved under **Replays**.
- **Co-op mission**: play any original, community or Emperor mission with a friend. The host chooses how the partner
  plays: **Shared base** (one base and one credit pool), **Play the ally** (the mission's allied side) or **Own base**
  (an MCV on a free plateau; the enemy gets stronger), the partner's house, and whether cutscenes play together.
  Both read the briefing and press Ready before the battle starts. A community map or mission the partner lacks is
  sent by the host in the lobby.

## Controls

The original mouse scheme is the default (Options → Controls: Original / Modern). The most useful keys:

| Input | Action |
|---|---|
| Left click / drag | select units; with units selected: move, attack (Original scheme) |
| Right click | Original: deselect · Modern: move / attack |
| Ctrl + click | force attack (any unit, building or the ground) |
| Alt + click | force move (crushers drive over infantry) |
| S / D | stop / deploy (MCV; a second click on a selected MCV deploys it too) |
| Ctrl+1..9 / 1..9 | assign / recall control groups |
| Right drag, arrow keys | scroll the map · mouse wheel: zoom · Mac trackpad: two-finger scroll pans, pinch zooms (Options → Scroll wheel / trackpad) |
| Tab | (Enhanced / 3D) hold to see the original 1998 graphics |
| Esc | in-game menu (Modern controls: P too) |
| Space | **tactical pause**: the battle stops, you keep giving orders (Options → Tactical pause; on in Enhanced / 3D) |
| T / Y / G / R / X | the original's hotkeys: repair, sell, guard, retreat, scatter |
| Shift+H | Recall all harvesters. Each returns to its nearest working refinery. |
| Shift+R | Retreat all armed ground units to your base. |
| P | make the selected building primary (Original controls; Shift+P with Modern controls) |
| H / N / E / Home | centre on the base / next unit / select all units on screen / centre on the selection (E and Home: in 3D with Modern controls they turn / reset the camera) |
| **Attack-move** | press **A** once, then click the ground (also on the minimap; A again, Esc or a right click cancels; holding A while clicking works too): the selected units walk there and fight every enemy they meet on the way, then guard. Options → Attack-move (on in the Enhanced / 3D presets) |
| **Factory rally point** | Select one barracks, factory, Starport or Repair Pad with no units selected. Alt + click the ground (Original) or right click (Modern). New units and repaired vehicles go there after clearing the exit. Harvesters follow a flag on spice. The same click on the building clears the flag. Options → Factory rally points |
| **Production columns** (Enhanced 2D and 3D desktop) | Choose **Options → Graphics → Sidebar → Columns** to keep buildings on the left and units on the right. Scroll either side separately. Use the tank icon to jump to vehicles. [Sidebar layouts](docs/enhanced-graphics.md#desktop-sidebar) |
| **Production queue** (Extended, default) | Click a unit for one, Shift-click for ten. **Alt-click adds a repeating turn (∞)**. Right-click cancels that type, Ctrl-right-click removes one. See [production controls](docs/factory-queues.md). Choose Original in Options for the 1998 controls. |
| **Construction Yard** (Extended) | Click to queue one building or Shift-click for ten. Place the ready building to start the next. Right-click removes a waiting copy, then holds or cancels active construction. |
| **3D camera** | rotate: **, / .** (Original controls, where E and Home are the 1998 hotkeys) or **Q / E** and , / . (Modern controls); reset: End (Modern: also Home); tilt: Page Up / Down or Ctrl + wheel; middle drag rotates + tilts |

Touch (iPad / iPhone / Android): tap to select / order, two-finger drag to scroll, pinch to zoom, long press for
tooltips, a Pause button for the tactical pause. All keys and options: [docs/STATUS.md](docs/STATUS.md) ("Controls").

## Building from source

Short version (every platform, options and packaging in [docs/building.md](docs/building.md)):

```sh
# macOS:   brew install cmake ninja sdl3
# Linux:   compiler, CMake, Ninja + SDL3's build dependencies (docs/building.md)
# Windows: Visual Studio 2022 "Desktop development with C++", then use the "x64 Native Tools Command Prompt"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```
Then run `build/Dune 2000.app` (macOS; `-DD2K_APP_NAME=OpenD2K` names it `OpenD2K.app`), `build\OpenD2K.exe`
(Windows) or `build/d2k` (Linux). SDL3 is downloaded and built automatically when it is not installed.
iPad / iPhone: [docs/ios.md](docs/ios.md). Android: [docs/android.md](docs/android.md). Release packages: `tools/release/package_{macos,linux,windows,android}.sh`.

Tests: `ctest --test-dir build` (the tests that need the original data are skipped without it).

## Status and roadmap

The original single-player game is complete and playable: campaigns, skirmish, AI, saves, all original
screens. What works, every option and the controls: [docs/STATUS.md](docs/STATUS.md).

Next:
- **0.0.8**: a community workshop for maps and missions, a campaign editor, a minigun for the light infantry, more
  Emperor details, checks against the PlayStation version, and fixes from your reports.
- **Later**: high-detail redesigned models for every unit and building, weathered units, ranked play, incremental
  art pack updates.

Ideas are welcome in [Discussions](https://github.com/OpenD2K/opend2k/discussions); bugs go to
[Issues](https://github.com/OpenD2K/opend2k/issues) (see [CONTRIBUTING.md](CONTRIBUTING.md)).

## How it was made

The game logic was reimplemented by studying the original executable (disassembled and decompiled with
Ghidra) and writing new code that behaves the same — no original code or data is included in this
repository. Source comments name the original functions and addresses they correspond to. The file
formats are described in [docs/formats.md](docs/formats.md). The 3D models are our own, built by the
procedural Blender scripts in `tools/models/`.

OpenD2K was built with heavy help from AI: the owner directed and play-tested it, and Claude Code (Anthropic's AI
coding assistant) did most of the reverse engineering, programming and the Blender scripts that generate the 3D
models. No original game assets are included or copied.

## Credits

*Dune 2000* was made by **Westwood Studios** (1998, published by Electronic Arts); OpenD2K exists out of love for it.
OpenD2K stands on the work of the Dune 2000 community:

- **FunkyFr3sh** and the **CnCNet** patch authors (hifi, Sonarpulse, mvi, CCHyper and others) — the Dune 2000
  community patches ([dune2000-sp-patches](https://github.com/FunkyFr3sh/dune2000-sp-patches),
  [CnCNet/d2k-patches](https://github.com/CnCNet/d2k-patches)), whose symbol table and structure layouts were an
  invaluable map of the original executable (used as reference only; none of their code is included).
- **jkoncick** — the [D2kEditor](https://github.com/jkoncick/D2kEditor) map and mission editor (MIT), the
  reference for the mission, map and rules file formats.
- **Gruntmods** — the Gruntmods Edition of Dune 2000, its community campaigns and the cutscene installers.
- The Dune 2000 community at CnCNet, FED2K and Gruntmods for decades of documentation, patches and missions.
- Contributors: **petik3** (macOS startup crash fix, pull request #8) and **aurimasAPG** (analysis and fix of the
  launch crash under App Translocation, #22 / #23), and everyone who reported bugs and suggested features - the
  [CHANGELOG](CHANGELOG.md) names them with each change.
- [ambientCG](https://ambientcg.com) and [Poly Haven](https://polyhaven.com) — the CC0 terrain textures and rock
  scans of the designed terrain ([assets/terrain/LICENSES.md](assets/terrain/LICENSES.md)).
- Piper TTS (MIT, [rhasspy/piper](https://github.com/rhasspy/piper)) and its CC0 voices Thorsten-Voice by Thorsten
  Müller (German), Gilles (French, Kaggle single-speaker dataset) and DaveFX (Spanish): the Emperor unit replies in
  German, French and Spanish (`docs/ai-voices.md`).
- Preview images that show the original 1998 art (the watermarked pictures in `assets/previews`, shown on the
  Graphics and welcome pages, and the left half of `docs/media/original-vs-enhanced.jpg`) are screenshots of *Dune 2000* © Westwood Studios / Electronic Arts, shown for
  comparison; they are not covered by OpenD2K's licences ([assets/LICENSES.md](assets/LICENSES.md)).

Libraries ([third_party/LICENSES.md](third_party/LICENSES.md)): [SDL3](https://libsdl.org) (zlib licence;
downloaded at build time when not installed), the LZMA SDK decoder by Igor Pavlov (public domain),
[stb_truetype / stb_image](https://github.com/nothings/stb) by Sean Barrett (public domain / MIT),
[cgltf](https://github.com/jkuhlmann/cgltf) by Johannes Kuhlmann (MIT), [zlib](https://zlib.net) (zlib licence), the
[Play](https://fonts.google.com/specimen/Play) font by Jonas Hecksher (SIL Open Font License 1.1).
Tools: [Ghidra](https://ghidra-sre.org) (Apache 2.0) for the analysis, [Blender](https://www.blender.org) for the models.

## Legal

OpenD2K is an unofficial fan project. It is not affiliated with, endorsed by or connected to Electronic Arts,
Westwood Studios, the Herbert estate or any rights holder of *Dune* or *Dune 2000*. *Dune* is a trademark of
its respective owners; *Dune 2000* and all its game data (graphics, sounds, music, movies, text, missions)
are the property of their owners. **This repository and the release packages contain no original game files**,
and the game cannot run without a copy you obtain yourself. (The only original imagery shipped is in a few
watermarked comparison screenshots among the graphics previews, `assets/previews`, and in the README screenshot
`docs/media/original-vs-enhanced.jpg`, both shown for comparison.)

## Licence

OpenD2K is free software: you can redistribute it and/or modify it under the terms of the **GNU General Public
License, version 3 or (at your option) any later version** (`GPL-3.0-or-later`, see [LICENSE](LICENSE)), with an
additional permission to ship it through app stores as long as the source stays freely available
([LICENSE-EXCEPTION.md](LICENSE-EXCEPTION.md)). It comes with no warranty. Third-party components keep their own licences ([third_party/LICENSES.md](third_party/LICENSES.md));
the shipped 3D models and assets are listed in [assets/LICENSES.md](assets/LICENSES.md).

The downloadable redesign art pack (rendered sprites and 3D models, Options → Art pack) is licensed under
**Creative Commons Attribution-NonCommercial-ShareAlike 4.0** (`CC BY-NC-SA 4.0`, from 0.0.4): share and adapt it
for non-commercial purposes with credit to "OpenD2K contributors", and share changed art under the same licence
(see [LICENSE-ART.md](LICENSE-ART.md); the same goes for the other art downloads: Reimagined models, ground
clutter, Russian AI voices, Russian text). Packs released as 0.0.1-0.0.3 stay CC BY-SA 4.0. The scripts that generate the models are part of this
repository (GPL-3.0-or-later). The original Dune 2000 game data is **not** part of this project — you need your own copy.
