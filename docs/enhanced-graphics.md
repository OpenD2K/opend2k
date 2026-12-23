# Enhanced graphics: art packs and modern effects

Everything here applies to the **Enhanced** graphics mode only. The **Original** mode stays
pixel-exact. With Original selected, the art pack and effects settings are ignored: a screenshot
with `--graphics original --effects modern --art-pack <pack>` is byte-identical to one with
`--effects classic --art-pack original`.

None of it touches the simulation. Effects only read `World` state and keep their own state and
their own RNG (xorshift), so the game RNG, the saves and `--simtest` do not change.

## Settings

| setting (settings.ini) | values | default | where |
|---|---|---|---|
| `graphicsPreset` | `original`, `enhanced`, `3d`, `custom` | new players: `enhanced` (no key: the preset the values match, else `custom`) | Options → Graphics in either menu style. See "Presets" below |
| `artPack` | `original`, `upscaled`, or an art-pack folder name | `upscaled` (built-in default; the Enhanced / 3D presets set `original` unless a redesign pack is chosen) | Graphics page → Custom: "Art"; in-game options |
| `effects` | `classic`, `modern` | `modern` | Graphics page → Custom: "Effects"; in-game options; Original UIL game options: "Modern effects" |
| `effectsIntensity` | `clean`, `balanced`, `cinematic` | `balanced` (not part of any preset; one-frame runs: `balanced`) | Graphics page → Custom → Effects: "Intensity" (next to "Effects"); `--effects-intensity`. See "Effects intensity" below |
| `vehicleAnimation` | `original`, `modern` | `modern` (the Enhanced / 3D presets: `modern`; inert in Graphics: Original) | Graphics page → Custom → Effects: "Vehicle animation"; `--vehicle-animation`. See "Vehicle animation" below |
| `shroud` | `classic`, `soft` | `soft` (absent key: `soft` with Modern effects, `classic` with Classic) | Graphics page → Custom: "Shroud"; in-game options (row shared with "Health") |
| `healthBars` | `selected`, `damaged`, `always` | `selected` | Graphics page → Custom → Interface: "Health bars"; in-game options |
| `iconStyle` | `redesign`, `sharp`, `pixel` | `redesign` | Graphics page → Custom → Interface and in-game options. `--icons redesign\|sharp\|pixel` |
| `panelTransparency` | `off`, `light`, `medium` | `off` | Graphics page → Custom → Interface; in-game options |
| `classicView` | `off`, `hold`, `toggle` | `hold` | Graphics page → Custom and in-game options: "Classic view key (Tab)" (touch: "Classic view (1998 button)"); see "Classic view" below |
| `zoomLimit` | `free`, `wider`, `original` | `free` (Enhanced / 3D presets: `free`, 3D Classic: `wider`; not part of the preset match) | Graphics page → Custom → Interface: "Zoom-out limit"; in-game options (2D: next to "Storm lightning", 3D: next to "Tilt with zoom"); `--zoom-limit`. See "Zoom-out limit" below |
| `terrain2d` | `original`, `upscaled`, `designed`, `faithful` | new players / the Enhanced preset: `faithful`; struct default (one-frame runs, a file without the key): `designed` (both silently `upscaled` without assets/terrain or the GPU renderer; Lite profile: `upscaled`) | Graphics page → Custom: "Terrain" (Original tiles / Upscaled / Designed / Faithful); in-game options (row shared with "Panel transparency"; Graphics: 3D shows its own "3D terrain" there) |
| `timeOfDay` | `day`, `dawn`, `dusk`, `night`, `cycle` | `day` (Enhanced / 3D presets: `cycle`) | Graphics page → Custom → Lighting: "Time of day"; in-game options (row shared with "Lighting"); see "Lighting" below |
| `lighting` | `classic`, `modern` | struct default (one-frame runs): `classic`; the Enhanced / 3D presets (and so new players): `modern`; a file without the key that names one of those presets: `modern` | Graphics page → Custom → Lighting: "Lighting"; in-game options |

### Presets
Options → Graphics (`Menu::pageGraphics`, `Settings::applyPreset` / `matchesPreset` / `activePreset`):

| preset | sets | compared |
|---|---|---|
| Original | `graphics=original` | `graphics` only (the Enhanced-only values are inert and kept) |
| Enhanced | `graphics=enhanced`, `terrain2d=faithful`, `effects=modern`, `timeOfDay=day`, `lighting=modern`, `shroud=soft`, `healthBars=selected`, `panelTransparency=off`, `classicView=hold`, `artPack` = the chosen redesign pack (`ArtPack::isRedesign`: pack.ini `kind=rendered`/`redesign`, or written by `tools/render_sprites/render_pack.py`) else `original` | all of these |
| 3D | the Enhanced values with `graphics=3d`, plus `terrain3d=faithful`, `shadows3d=on` (`models3d` left alone) | all but `terrain2d` |

Not compared (a change keeps the preset), but set by the tabs: Original sets `unitMovement=original` and `reimagined=off`;
Enhanced and 3D set `unitMovement=modern` (new games; docs/modern-movement.md) and 3D also `reimagined=on`
(except the "lite" iPad profile) - owner 2026-11-16. A settings.ini from before those keys follows its preset.
| Custom | — | anything else |

A tap on a preset tab applies it. Any change to one of these values on the Custom tab or in the in-game options
marks the setup Custom (`Settings::noteGraphicsEdit`). Display values (resolution, UI scale, fullscreen, render
resolution) are not part of a preset. A first launch uses Enhanced. Once game data is available, the setup guide shows all four
preset previews. Choose a preset to apply it or leave the current options in place. Selecting 3D without the models
marks the choice for when the pack is installed. Downloading it takes a separate action. The Original preset offers
five steps with an **All steps** button. Reopen the guide from **Options → General**. After an update it starts
with **New in this version**. Skip and Finish both keep the settings already chosen.

In `Settings::load`, the struct defaults are unchanged, so one-frame / screenshot / `--simtest` runs look as before (their terrain is
`designed` unless `--terrain2d` / `--terrain3d` says otherwise). The presets' terrain became `faithful` on 2026-11-11
(owner decision; before: `designed`): a settings.ini that names the Enhanced or 3D preset and holds exactly its old
values follows the preset to the new terrain when it is loaded; a file on Custom keeps `designed`. Each preset tab shows
a preview (`platform/preset_previews.*`). **Shipped set** (owner decision 2026-11-13): `d2k --render-previews DIR`
(`tools/release/render_previews.sh`, before each release) renders every picture the menus show for the default
setups - the three presets (= the welcome cards), and for the default Original / Enhanced / 3D setup and Enhanced
without the art pack every value of every picture row of the Custom tab in that row's framing (74 pictures,
~10 MB as 256-colour PNGs) - into `assets/previews` (+ `index.json`: portable key → file, watermark flag, engine
version, pack fingerprint / content hash); the packages ship it. Pictures that show original art (Graphics:
Original, original / upscaled sprites, original tiles terrain, PS1 models) get a small "Dune 2000 © Westwood Studios
/ EA" watermark. The game shows a shipped picture when its key (`GraphicsPreviews::shippedKeyOf`: scene version,
A1V1 map + mission hash, text language, framing, settings, and for pack-drawn pictures the pack's fingerprint =
file names + sizes + pack.ini / models.ini text) matches - no rendering, no stall; a changed pack only drops its own
pictures. Anything else is rendered from the player's own data as below: a curated scene on A1V1 (an Atreides base on the plateau, a harvester on the spice,
a Harkonnen raid fought by tanks, infantry and two turrets, the barracks burning; map objects and events stripped,
`presetPreviewScene`, `SessionConfig::presetPreview`) drawn by a second, offscreen `Session` with its own Settings into a
640x400 target, the same framing for every preset (3D: tilt 50, yaw 14). The 3D tab needs a model pack (else "Needs
the 3D art pack"). The Custom tab gets a preview column: the row under the mouse (else the focused one) compared on
the **standard scene** (owner 2026-11-14: what the option does, not the player's exact combination;
`GraphicsPreviews::standardScene` / `comparison`): the default setup with the preset of the player's graphics mode -
the same bases the shipped set steps from - with only that row set to the player's value ("Now") and to the value a
click would choose (`stepPictureOption` + `setPictureOption`; the left arrow = the previous value), so both are
shipped pictures and appear at once. Only the player's install stays (art / model pack choice, PS1 disc, device
profile): another pack version, the lite profile, a "Custom" quality level (HDR / MSAA / filtering mixed) or PS1 models
without a disc still render locally. Each
option with a framing that shows it (`previewShotFor`: effects / health bars / MSAA the fight close up, time of day /
lighting / HDR the base, terrain / shadows / filtering the ridge, the rest the whole frame); rows that change nothing in
the current mode say so, rows that never change the picture (display, classic view) show the current setup. Work is
spread over the menu frames (`GraphicsPreviews::work`: the map data loads on a worker thread, then a few warm-up frames
per menu frame; meanwhile the closest shipped picture - same framing and mode, most key fields equal,
`closestShippedKey` - with "Rendering preview...", else a placeholder). Shipped / cached PNGs decode on worker threads.
Cost: creating the preview game is one stall (Debug, Enhanced on an M-series Mac: ~1.2-1.8 s; the designed-terrain JPEGs
are decoded on the data worker ahead of it, `DesignedTerrain::prefetchAssets`; Original ~50 ms); then ~0.1-0.5 s per
picture. The preview game's render sets its own settings' UI language: `render::UiLanguageScope` puts the menu's back
(without it the menus flickered between English and the player's language, TiberFCSL, ModDB, 2026-12-10). Pictures are cached as
`<pref path>/previews/preview-<hash>.png` (hash of the scene version `kSceneVersion`, data folder, language, art /
model pack stamps, the picture's settings and framing; at most 200 files, 40 textures in memory) - later visits load
them in milliseconds. Prefetching (the other presets, the common Custom comparisons) only prepares shipped / cached
pictures and never starts the preview game: on a first visit it stopped the menu for seconds (3D presets ~5 + 3.5 s,
TiberFCSL, ModDB, 2026-12-10), so only the picture the page shows is rendered; the preview game is dropped 8 s after the last request and when a game starts. One-frame runs render
when asked (blocking); `D2K_PREVIEWS_DIR` sets the cache folder (also for one-frame runs), `D2K_PREVIEWS_ASYNC=1` keeps
the spread-over-frames path in one-frame runs, `--menu-page graphics-custom-N` shows the comparison of row N
(`PictureOption` number, e.g. 4 Effects, 5 Time of day, 2 Terrain).

Art (unit / building frames):
- `original`: the original frames, unfiltered (nearest), with the Enhanced UI.
- `upscaled`: the built-in Scale2x (4x) frames, smoothly filtered. This was the Enhanced look
  before art packs existed.
- `<folder>`: replacement images from `artpacks/<folder>/`. A frame the pack lacks uses the
  `upscaled` version.

Terrain (independent of Art and Effects; any combination works):
- `original`: the original tiles, unfiltered.
- `upscaled`: the built-in Scale2x (4x) tiles, or the chosen art pack's tiles (a tile the pack lacks
  uses the upscaled one). With Art `upscaled` this is exactly the Enhanced look from before the switch.
- `designed`: the designed terrain baked from above (see "Designed terrain" below). Option label "Designed".
- `faithful`: "Designed (faithful)", terrain v3 - the same bake laid out after the original tiles (see
  "Designed (faithful)" below). Option label "Faithful". The terrain of the Enhanced preset.

The settings take effect in a running game, through the in-game Options too.

CLI flags for one run, for screenshots: `--art-pack NAME`, `--terrain2d original|upscaled|designed|faithful`, `--effects classic|modern` and
`--shroud classic|soft` (without `--shroud`, a one-frame run follows `--effects`: Modern -> Soft).
`--frames N` runs a one-frame mode (`--screenshot`, `--smoke`) for N real-time frames, takes the
screenshot on the last one and logs the frame times. Use it to capture effects in motion and to
measure performance.

## Art packs

### Layout
```
<pack>/pack.ini                 [pack] name=..., scale=N  (texels per original pixel)
                                optional: derive_house=0|1 (default 1), derive_shadows=0|1 (default 1)
<pack>/DATA/<frame>.png         RGBA base colour; house-colour pixels as a neutral grey ramp
<pack>/DATA/<frame>.house.png   optional 8-bit house-colour intensity mask
<pack>/DATA/<frame>.shadow.png  optional 8-bit shadow mask
<pack>/DATA/hotspots.txt        optional: "<frame> <x> <y>" per line, the frame's own hotspot in texels
<pack>/<TILESET>/<tile>.png     terrain tile, e.g. BLOXBGBS/123.png (32*scale square)
```
`<frame>` is the DATA.R16 entry index and `<tile>` the tileset entry index. Folder names are matched
case-insensitively.

**Building life** (0.0.4, render only): a redesign pack may add a loop of overlay frames for a building's main
frame, its fans / turbines / anemometer turning: overlay k (1..n-1, at most 15) is the ordinary pack frame
`500000 + main * 16 + k` (`ArtPack::lifeFrame`, with its own hotspot; frame k = 0 is the main frame alone).
`MapRenderer::drawBuilding` draws overlay `(clock / 2 + index * 3) % n` (effect clock in game ticks) over the main
frame while the building is intact (not the damaged frame), not building up / selling, and the base has power (a
power plant always). Only templates without a permanent animation need it (refinery, construction yard): the wind
traps' turbines are in their own buildingAnimation overlay frames. Written by `tools/render_sprites/redesign_v2.py`
(docs/art-pipeline.md). Older engines never ask for those frame numbers. models.ini keys prefixed `2d.` (`2d.scale`,
`2d.anchor2d_dy`, `2d.anchor.fx_light*`, ...) are read only by the 2D anchors (`render/weld_fx.cpp PackAnchors`) and
override the shared key / replace that anchor list; the 3D loader skips them - for a pack whose 2D frames show another
model than its glb (the Reimagined v2 harvester). `artpacks/` is gitignored, because packs are derived from copyrighted art.

**Search paths** (`ArtPack::searchDirs`):
1. `<pref path>/artpacks/` (`~/Library/Application Support/OpenD2K/Dune 2000/artpacks/`)
2. `artpacks/` next to the executable and up to four folders above it. For `build/d2k` that
   includes the repository root; for the app bundle, the folder that holds `Dune 2000.app`.
3. `artpacks/` in the working directory.

### Alignment
The image's top-left corner is the original frame's top-left corner. The draw position uses the
original hotspot (`anchor - R16Frame.x/y`), and the size in world pixels is
`(png.w / scale, png.h / scale)`. A pack image made at exactly `scale` times the original
therefore covers the original frame pixel for pixel. Extra width or height extends right and down.

A frame listed in `DATA/hotspots.txt` has its own geometry instead (packs rendered from 3D models,
docs/art-pipeline.md "Rendered from 3D"): texel `(x, y)` of the image lands on the frame's anchor,
so the image may be larger than the original or offset from it. `SpriteCache` gives such a frame its
own header (`width/height = png size / scale`, `x/y = hotspot / scale`, rounded to whole original
pixels; the tool writes multiples of `scale`), which every draw path (2D, 3D billboards, collapse,
repair icon) uses in place of the R16 header. House and shadow masks are never derived from the
original's palette indices for these frames.

### House colours
For a pixel with house mask `m` (0..255), the base colour's luminance is mapped onto the house's
COLOURS.BIN ramp: the 16 entries are sorted by luminance, the grey range 0..255 is stretched over the
ramp's darkest..brightest, and adjacent entries are interpolated. The result is `lerp(base, ramp, m)`.
Without a `.house.png`, the mask is derived from the original frame's palette indices 240..255,
sampled nearest at the pack resolution, unless `derive_house=0`.

### Enhanced production portraits
The sidebar, phone and build ring can use the pack's own portraits. Use the template's icon frame
as the filename. A matching `.house.png` makes the painted areas follow the player's colour, including
custom multiplayer colours. Shared art needs only one portrait. The base set uses the 30 unit slots
4922–4951 and the 62 building slots 4962–5023. Upgrades and Starport orders reuse their item's art.
The repair marker on the map uses frame 3. Check greyscale, queue progress and a custom colour at play size.

The Emperor's building portraits can use the same million-frame offset as his building frames.
For example, the gate lion portrait is `DATA/1004976.png`. His Sardaukar drop can use
`DATA/1004926.png` while the regular soldier keeps 4926. A missing variant falls back to the
base frame. If the pack supplies neither frame, the existing house row still applies. These lookups
do not change the build list, tech tree or the Classic sidebar.

### Vehicles and workshops in Enhanced 2D

With the OpenD2K redesign pack, the Reimagined models installed and an SDL GPU
renderer, Enhanced uses the vehicle and workshop rigs directly. The map keeps
its fixed camera and its normal object order. A unit, its turret and the
projected shadow are rendered at 45 degrees in `render3d::MachineryAtlas`.
The Light and Heavy Factories and the Repair Pad get larger cells. The vehicle
on the lift shares the building's depth buffer, including while cloaking.
It moves to its own cell on exit. Modern effects drive assembly, cancellation,
the powered tools and the light from welds. This display follows the existing
production clocks in either queue mode. Vehicle movement and turn options
remain independent.

The sheet grows to 4096 × 2048 pixels on desktop with multisampling,
2048 × 1024 with multisampling off and 1024 × 512 on mobile and TV.
The right half holds shadows. When the sheet fills up, workshops and their
occupants take priority, followed by vehicles nearest the middle of the view.
The remaining vehicles use pack frames. To test that path directly, start the
game with `D2K_MACHINERY_2D=0`. It also runs without an SDL GPU or without the
model overlay. The flat frames support turning, ambient motion and anchored
flashes. The articulated assembly and service equipment require the live rig.
Original mode, the classic peek and other art packs keep their own graphics.

To refresh the flat frames, use the same staged GLBs as the 3D pack. Prepare a
copy of the 4× base pack, an empty render directory and an empty patch directory.
Set `BASE`, `MODELS`, `WORK` and `BLENDER` to the corresponding paths.

```sh
python3 tools/render_sprites/machinery.py --blender "$BLENDER" \
    --base "$BASE" --models "$MODELS" --out "$WORK/baked"
python3 tools/render_sprites/stage_machinery.py --base "$BASE" --models "$MODELS" \
    --frames "$WORK/baked" --out "$WORK/patch"
```

For smaller batches use `--types` with comma-separated model keys and a different
empty output directory per batch. Pass all those directories after `--frames`.
Review the patch before copying its contents over the staged base pack. It
includes the merged `DATA/hotspots.txt` and `models.ini`. The Stealth Raider,
the Emperor's Combat Tank and the Imperial Heavy Factory use the alternate
frame bank. The factory design follows the template after capture. The tank
paint follows the owning house. `--proof` renders only a few directions and
still buildings for inspection.

### Live infantry in Enhanced 2D
With **Options → Controls → Smooth unit motion** on, Enhanced can use the infantry rigs from the selected
redesign pack. The flat map and its drawing order stay in place.
`render3d::InfantryAtlas` uses the 3D walk and turn animation to draw a fresh
transparent sheet each frame. It draws the bodies on the left and their projected shadows on the right, with
an orthographic camera fixed at 41 degrees. `MapRenderer` places the two tiles at the soldier's normal sort
position. It still handles building overlap, visibility, infantry size and the time of day. The frame map's
`anchor_px` keeps the contact point at the feet. This changes presentation only. The separate Infantry turns
game rule still decides when a soldier may start moving.

Newly trained troops walking south out of a friendly Emperor barracks (the lion gate) begin their first step half a tile inside
the doorway. For up to 16 simulation ticks the renderer moves the soldier and shadow together from that
point to the normal map position. The foot animation follows the same distance. The shade on the uniform
and ground fades as the soldier steps out. This uses the unit's birth tick and the displayed fraction of a
tick. Training, selection and movement in the world are unchanged. The pack's foreground layer should
cover the lintel and jambs, leaving the passage floor on the rear layer. The Atreides, Ordos and Harkonnen
barracks keep their current art and the plain exit (owner 2026-12-13, pending community feedback).

The sheet grows to at most 2048 × 1024 pixels (1024 soldiers), or 1024 × 512 (256 soldiers) with MSAA off
or on mobile. Soldiers beyond that limit, flattened poses and types without a compatible rig use the pack's
normal frames. Those frames also work without SDL GPU, on allocation or upload failure, with Smooth unit motion
off and in packs without rigs. For a direct comparison, start with `D2K_INFANTRY_2D=0` to keep the frames
while leaving the other motion effects on. Original mode and the classic peek always use their own art.

### Shadows
A shadow mask value `m` multiplies the destination by `1 - m/510`: 255 halves it, like the original
index-1 shadow blit. The shadow is a separate `SDL_BLENDMODE_MOD` texture drawn before the sprite.
Without a `.shadow.png`, the mask is derived from the original's index-1 pixels, unless
`derive_shadows=0` (use that when the base PNG already has its shadow baked in).

### Build-up
The original plays per-building build-up frames (DATA.R16, 1998 art) while a building is placed and,
backwards, while it is sold. Those frames: a dark splash on the slab at the centre, dark cracks and a
few stones spreading out, a heap of brown rocks piling up until it covers the whole footprint (about
the building's size), the building's outlines showing through the heap, then the finished structure
breaking out of it in a dithered dissolve with loose rubble left along its front and sides, which
clears in the last frames. No glow, no dust particles.

A building whose main frame comes from the art pack and whose pack has no build-up frame of its own
(`MapRenderer::packBuildup`) does the same with its finished pack art (`render/buildup_fx.*`). The
progress is the same counter (`buildupCounter / (3 x build-up frames)`, smoothed between ticks), so the
duration matches and the simulation is untouched; a sale runs it backwards (the building sinks into the
rubble, the heap grows back, then sinks away).
- The heap: about 30 procedural rocks per solid footprint cell (`buildupRocks`: a jittered Halton spread,
  a mound up to ~35% of the art's height; the rock atlas `makeBuildupRockTexture` is grey, faceted, lit
  from the top left, colour-modulated with the ground colour sampled around the footprint, with a contact
  shadow each). Rocks drop in from p 0.015 to 0.35, the low ones first. A darker stain of disturbed sand
  lies under it (`buildupStain`), starting as the original's centre splash.
- The rise (`buildupReveal(p)`, from p 0.06 to 0.92): the art and its shadow stand below a cut line that
  climbs in screen space from the base line (the front edge of the art box, `tileY*32 + artHeight`) to
  the top of the art; what lies in front of the base (aprons, the cast shadow) stands from the start, and
  the base frame rises with the main art. The cut is broken, stone-shaped (`buildupJag`, value noise in
  world x, so the art, its barrel and its base break alike), and its fresh edge carries a band of the
  ground's dust fading downwards. Nothing above the cut.
- Rocks the cut line passes slide down and fade (the structure pushes the rubble off); the ones at the
  foot of the walls (the front band and the sides) settle into a low ridge and, with the rest, tumble and
  sink away between p 0.66 and 0.94, the top of the heap first.
- Modern effects add dust puffs (soft ground-coloured puffs rolling off the heap and the edge) and a few
  faint, intermittent warm sparks at the edge. Effects Classic: the rise and the rocks, no particles. At
  night the heap is lit by the time of day's grade only, plus a dim warm work light
  (`SceneLights::addBuilding`); no glow.
- Buildings with original art (no pack frame, a mod's own art) and packs with their own build-up frames
  keep the original frames. Graphics: Original never takes this path (pixel-identical).
- 3D models: `model_fs` (`walkMode.yzw` = cut height, glow band, scan drift): fragments above a
  world-space plane rising from the foundation (flat parts up to 1.5 px stand from the start) to the
  model's highest vertex become cyan scan lines, a warm band glows below it (and lights the ground at
  night); the sun-shadow caster is squashed by the progress.
- Check: `D2K_BUILDUP=<0..1>[s][g]` puts every building at that point of its build-up (`s`: of its sale;
  `g`: first adds a gallery from cell (2, 2), a row per house) before the first frame.

#### On site

**Graphics → Effects → Building animation → On site** is an optional way to see
a redesigned building go up. It fits six wall sections across the footprint
and seats them in courses. The apron, main art and turret use the same cuts. The lifting bar
follows the top of a centre section while it rises.
Live workshops use their own 3D assembly in the vehicle sheet. For sprite
buildings the renderer projects the [3D crane](3d-mode.md#on-site-construction) into
the sprite view with SDL geometry. No 3D graphics pack or separate download
is needed for the crane. Choose **Rise from rock** to go back to a pack's own building
sequence or the usual rubble.

### Loading and filtering
- Frames are decoded lazily on first use (`SDL_LoadPNG`), tinted per house, and cached per
  (frame, house, grey) like the original frames.
- Building art loads in groups. The base and facade can appear together on screen, with a soldier
  between them. The sprite cache always fetches the actual base. While a view of the facade loads,
  only a view of that facade in the same damage state can stand in for it. To compare the first
  frame after an art change with synchronous loading, start with `D2K_SPRITE_ASYNC=0`.
- Texture memory (`SpriteCache::setMemoryBudget`, set by Session): unlimited on the desktop; iPad 384 MB,
  iPhone 256 MB as an LRU budget (sprites no frame drew for 2 frames freed oldest first down to 90 %),
  and the touch profiles prefetch one neighbour each side and only the objects in the 2D view.
  `D2K_SPRITE_BUDGET_MB` / `D2K_SPRITE_RADIUS` try it on the desktop. Measured (H5V1 --battle, 25 s
  zoom 1 -> 2.5 + pan across the map, LG 100 Hz, 4800x2000 px, 2 runs): unlimited peak 407-408 MB;
  384 MB: peak 385, 74 evicted, 183-185 sync builds (unlimited 139-144); 256 MB: peak 257, 455 evicted,
  263-268 sync builds, 3.8-4.5 ms of eviction in total; frame p50 10.0 / p99 11.6-14.3 ms in all.
- Textures use linear filtering. SDL_Renderer has no mipmaps, so `SpriteCache` builds a
  premultiplied 2x box-filtered mip chain down to 1 texel per world pixel. `Sprite::level(zoom)`
  picks the sharpest level that is minified at most 2x.
- Tiles: `TileAtlas` is built at the pack's scale (up to 8). Replacement tiles are resampled to
  `32*scale` if their size differs and get their edges extruded into the padding. Missing tiles are
  Scale2x / 4x / 8x upscaled originals. Atlases at scale 4 or more also get a half-resolution copy
  for zoomed-out views.
- Zoomed in (more than 1 output pixel per world pixel), the built-in upscaled atlas (no pack tiles) is
  not drawn tile by tile: Scale2x hardly changes the noisy terrain tiles, so they would show 4x4
  blocks next to the sharp redesigned sprites. `MapRenderer::drawTerrainComposite` draws the visible
  cells at 1x (`TileAtlas::baseTexture`, nearest) into an offscreen target, every tile next to its
  real neighbours, and magnifies that block linearly with the tiles' own screen mapping: no blocks,
  no seams (`render/terrain_composite.hpp`, tested by game_test). This is the look of "Terrain:
  Upscaled" and of Designed / Faithful without the SDL GPU renderer (Windows 7 / 8.1 on Direct3D 11,
  OpenGL, software). Original tiles (scale 1) and art pack tiles keep the per-tile draw.
- Loading a pack with ~5000 frames and 800 tiles adds about 1 s at game start (mostly the atlas).

## Designed terrain (`render3d/terrain_bake.*`)

"Terrain: Designed" brings the 3D mode's designed terrain (docs/3d-mode.md "Terrain v2": CC0
materials, Poly Haven rock meshes along the cliffs, sun shadows) to the 2D view. Gameplay, the
Original mode and every other layer are untouched: decals (craters), building bases, units,
effects, shroud, selection, placement grid and rally flags draw on top exactly as with tiles.

**Bake.** At the first frame of a map, `TerrainBaker` builds the designed heightfield + materials +
rocks (its own `DesignedTerrain` instance) and renders them with SDL_gpu from straight above: an
orthographic camera looking down -y with north up, so a world point (x, h, z) lands on (x, z)
whatever its height and cell (x, y) covers exactly the rectangle its tile would. The map is cut
into chunks of 16 x 16 cells; each chunk gets a sun shadow map (2048², D32, the same sun as 3D:
NW, 40°) fitted to its ground (the depth range covers the whole map, casters up-sun included) and
is rendered with 4x MSAA into its own texture. Texels per cell: as many as fit ~48 M texels
(multiple of 16, 32..128): A5V1 / A6V1 (64x64) 96, H5V1 (70x80) 80, a 128x128 skirmish 48
(`D2K_BAKE_PPC` overrides). Each chunk also keeps a half- and a quarter-resolution copy
(SDL_Renderer has no mipmaps); the draw picks the sharpest copy minified at most 2x. GPU memory:
~190 MB at the budget (level 0 + copies), plus a 4x MSAA chunk target.

**Draw.** `MapRenderer::terrainLayer` (`render::TerrainLayer`): when set, `drawTerrain` draws the
visible chunks with the tiles' own edge rounding (`round(t * 32 * zoom) - round(cam * zoom)`, so chunk
borders sit on the same pixels as tile borders) instead of the tile atlas, then the damage decals as
before. Linear filtering, no blending.

**Detail tiles (zoomed in;** owner 2026-11-11: at Enhanced zoom 2-3 on a Retina MacBook the terrain
looked pixelated and blurry - a cell covers 128-192 output pixels there, the chunks have 48-96 texels per
cell). When a cell on the screen (`32 * cam.zoom`; the camera zoom is in output pixels, so it includes the
display scale) is over 1.1 x the chunks' texels per cell, the VISIBLE part is re-baked as detail tiles of
4 x 4 cells at a level of 64 / 96 / 128 / 192 / 256 texels per cell (the smallest level at least 0.92 x the
on-screen size, above the chunks' own): Retina zoom 2 -> 128, zoom 3 -> 192, zoom 3.5-4 -> 256 (1:1 or
nearly); non-Retina zoom 3 keeps the chunks (96 is exact there). They are drawn over the chunks with
the same edge rounding. Baking: the same passes as a partial re-bake (shadow map fitted to the tile,
the terrain rows it needs, its rocks; rendered into the MSAA target, resolved into scratch_ and copied),
the shadow softness scaled to the light frustum of the chunk around the tile (so tiles and partial
re-bakes soften shadows by the same world px as whole chunks). Scheduling (`updateDetail`, called by
`drawTerrain`, so new tiles show in the same frame): the first frame after a build bakes every visible
tile at once (part of the build pause; screenshots are sharp); later the missing tiles of the wanted
level from the view centre out, then a one-tile ring around the view. A visible tile can reclaim a
ring slot. Tiles queued for a GPU update keep their slots through submission. See [Android](android.md)
for mobile limits. Desktop builds schedule ~1 M texels per frame (one
256-tile, two 192-tiles, four 128-tiles; after 30 frames without a bake the budget starts at 1/8 and doubles
per baking frame - the GPU at rest runs at a low clock: 0.15 M texels took 3.9 ms after 5 s at rest, 0.7 ms
right after other work; no new tiles while the last bake's fence is still pending), not until the level has been the same for 6 frames (a wheel
zoom passes through levels without baking them); meanwhile each tile shows the nearest resident level
still sharper than the chunks, else the chunks. Cache: LRU under a budget of 160 MB (never a tile of the
current frame; a tile no view used for 1800 frames is freed). Spice / concrete changes mark resident
tiles like the chunks: a tile in view re-bakes the dirty part (same per-frame budget), one out of view
is dropped. Levels below the chunks' own are never used. Env: `D2K_BAKE_DETAIL=0` (off),
`D2K_BAKE_DETAIL_MB` (budget), `D2K_BAKE_DETAIL_FRAME` (texels per frame), `D2K_BAKE_DETAIL_SYNC=0` (no
first-view sync, to watch the progressive bake), `D2K_BAKE_PAN="dx dy"` (streaming test: the terrain
alone scrolls under the view), `D2K_BAKE_TIMING=1` logs each detail bake, `D2K_BAKE_TEST=1` also
re-bakes 3 x 3-cell parts of the first view's tiles.

Measured (M4 Pro, Debug, A5V1, 2560 x 1600 output; GPU time waited for after idle): Retina zoom 2: 25
tiles of 128 px/cell (1 MB each) 6.6 M texels in 14 ms (0.57 ms per tile), 25 MB; zoom 3: 12 tiles of 192
(2.25 MB) 7.1 M texels in 13-16 ms (~1.2 ms per tile), 27 MB; zoom 4: 9 tiles of 256 (4 MB) 9.4 M texels in
15-16 ms (1.7 ms per tile), 36 MB. Peak process footprint +37 / +37 / +45 MB against detail off. With the
progressive bake (no sync; or `D2K_BAKE_PAN="6 2"`, 36 output px per frame across the map: 170 tiles
baked, 99 evicted, cache peak 160 MB) the frame time stays at the 120 Hz rate (p95 9.1 ms, 9.3 with detail
off). Partial re-bakes of tiles match their full bake (zoom 3, H5V1: max channel difference 26, mean
0.015); of chunks at zoom 1 max 18, mean 0.010 (was 24 / 0.014 before the softness scaling).

**Top-down look** (`DesignedTerrain::setTopDown`, the baker only; 3D keeps its look): seen from
above only the sunlit tops show, so the crags would come out lighter than the original tiles (whose
mean includes their drawn shadows): cliff material ×0.72, rough ×0.9, rocks at the full cliff colour;
more ridge rocks (80 % of the cliff cells instead of 35 %); face rocks closer to their own cell
(3-6 px out instead of 8-12, 20-28 px across instead of 24-36) so crags stay on impassable cells;
more light contrast (ambient 0.46 / diffuse 0.78 instead of 0.62 / 0.55, shadows keep 12 % of the
sun). The shaders' bake mode (`fog2.w = 2`) skips shroud and the 8 px map-edge fade.

**Colour** (3D and 2D, `DesignedTerrain::computeTints`): after the colour lock to the map's tile
means, sand and dunes get saturation ×1.25 around the luminance and a slight orange bias, rock ×1.15,
rough rock ×1.3 and darker / browner, cliffs ×1.2; rock scans keep a tenth (was a fifth) of their
own greyish hue. The open sand read pale / grey next to the original's warm orange.

**Changes during play.** Every 250 ms `DesignedTerrain::update` reports the cells whose spice amount
(0..7) or concrete bit changed (a building placed on concrete changes nothing: the slabs look the same
with and without one - owner, 2026-11-11); the cell
±3 (the splat blur reaches one cell, the organic spice field - below - about three) is marked dirty in
every chunk it touches. Dirty parts are re-baked as small
regions (≤160 cells per frame): shadow map fitted to the region, the terrain rows it needs (row-major
index buffer), only the rocks within reach (+ their shadow margin) from a per-job instance subset,
rendered into a scratch target and copied into the chunk, then the region of the half / quarter
copies is re-blitted. `D2K_BAKE_TEST=1` re-bakes a grid of 3x3-cell regions after the build: the
picture matches the full bake (H5V1 zoom 1: max channel difference 15, mean 0.07, no seams).
Craters: with Effects: Modern they are the modern crater decals (below); buildings cover their cells as before.

**Cost** (M4 Pro, Debug build): first use decodes the textures (~2 s, once per run, shared with no
one: the 3D mode has its own instance); per map build A5V1 ~0.6 s (CPU 0.34 s heightfield / splat /
rocks, GPU 0.22-0.29 s for 16 chunks of 1536²), H5V1 ~0.65 s (CPU 0.45, GPU 0.18-0.28 for 25
chunks of 1280²). A harvested cell's re-bake (3x3 cells, often split over 2 chunks): CPU recording
0.2-0.7 ms, GPU ~1.2-1.4 ms (`D2K_BAKE_TIMING=20`: the job 20 times in a row after the GPU went
idle, averaged; a single timed job reads 5-15 ms only because of the GPU's clock ramp). Frame cost
otherwise: one textured quad per visible chunk instead of one per tile (H5V1 `--frames 3000`, zoom
1: CPU update+render avg 1.7 ms, the same as with tiles).

**Craters** (`render/crater_decals.hpp`, `render/effects_craters.cpp`; the Designed / Faithful terrain, 2D and 3D, whatever the effects setting since 0.0.7: the original sprites carry their own sand pixels and showed as pixelated squares on this ground, Slon, Discord): the
terrain damage the simulation keeps per cell (cell +9; DamageTiles) is drawn exactly where and when
the original draws its crater sprite (damage > 0x10 on a rock / build-on cell or a sand cell; skipped
under full shroud), as a soft lit dent instead of the pixel-art sprite: a procedural 2-layer atlas
(8 variants: 4 sand, 4 rock) built at start-up - a ground layer (the dent's shading, lit from the
north-west like the bake, tinted with the cell's material colour: the tile mean pushed to the
designed terrain's warmer, more saturated look) and an overlay (pale blown-out dust on the rim and
in ejecta rays, light grains, then the charred blotchy centre, soot rays and dark debris specks).
Size grows with the damage level (damage >> 4: 26..56 px sand, 24..50 px rock), soot with it too;
the variant and a ±3 px offset come from the cell. 2D: `MapRenderer::drawTerrain` draws them over
the baked chunks instead of `drawDecals`; 3D: `Renderer3D::collect` lays them as ground quads when
the designed terrain is active. Terrain Original / Upscaled, the 3D tile terrain, Graphics: Original and
the classic view key keep the original crater sprites. Check: `D2K_VFX_DEMO=craters --vfx-demo --at X Y`
writes damage levels 1..15 into a row of sand and of rock cells; `D2K_CRATER_DUMP=file.bmp` saves the atlas.

**Spice** (`spiceField` in render3d/terrain_v2_msl.hpp + shaders.hlsl; Designed and Faithful, 2D bake and
3D; owner note 2026-11-11: thick spice read as square blocks). The spice texture holds per cell (RG8,
`DesignedTerrain::buildSpiceTex`) the *presence* - the amount up to thin spice (2 of the 7 levels) - and the
*richness* - what lies above thin (thick spice 2 more levels, blooms more), blurred with a 5 x 5 binomial
kernel. The shader reads both through a three-scale noise warp (45 / 17 / 6.5 px, up to ±22 px), the presence
with a round nine-tap kernel, and breaks the richness into clumps (noise at 9 / 21 / 47 px). Thin spice is
the speckled cover; its edge towards the sand dissolves against a noise threshold (lobes and specks, no
line). Thick spice is a soft richer, redder cloud with the original's darker mounds as ROUND spots
(`spots`: jittered points on a lattice turned off the map's axes, bigger and denser where the spice is
thick) - the first version thresholded a value noise for the mounds, which read as square blocks. No cell
grid at zoom 1 or 2. It still is the simulated amount: a harvested cell thins out and clears, a field shrinks where it is
harvested.

**Concrete** (`concreteSlab` in render3d/terrain_v2_msl.hpp + shaders.hlsl; 2D bake and 3D): the
concrete bit's cells are foundation slabs, one per cell, with a crisp border where they meet sand /
rock (the splat's concrete channel is not blurred; docs/3d-mode.md "Materials"). The Concrete040
scan is colour-locked to a designed slab colour (not the concrete tiles' mean, which made pale
sand-coloured slabs), then per slab: a seam groove on the cell edges with a bevel that catches the
sun on the north-west edges and falls into shade on the others, a shade / hue variation, panel
detail picked by a hash of the cell (expansion joint across the slab, bolt plates in the corners,
drainage slots along an edge), a few faded paint stripes (some hazard-striped), weathering (grime,
oil / scorch stains, chipped corners) and sand drifted into the seams and onto the edges in patches
(the map's sand colour). Styles (`kConcreteStyles` in terrain_v2.cpp; `D2K_CONCRETE_STYLE=0..2` for
one run): 0 grey (116,116,114), 1 blue-grey (104,110,118, most panel detail and paint; default),
2 weathered warm grey (114,108,98, dusty and stained). Uniform slot 7 of the designed terrain
(`tint[7]` = dust colour + style, `lum[7]` = detail, weathering, markings, drift). Building bases
and buildings draw on top as before. Check: `D2K_VFX_DEMO=base --vfx-demo --at 6 11` (H5V1) lays a
small base with an apron of slabs.

Not yet: the bake starts on the first frame (a short pause at mission start / on switching to
Designed in battle).

## Designed (faithful) (`terrain2d=faithful`, option "Faithful"; terrain v3)

The designed materials laid out after the ORIGINAL tiles (owner, 2026-11-10/11: keep the sand and the
buildable rock; cliffs like the original's; non-buildable rock obviously different; concrete like the
original's slabs). The terrain of the Enhanced preset. "Designed" above is untouched by it (its own
fragment shader and code paths; only the organic spice is shared). The method and the 3D side are in
docs/3d-mode.md "Terrain v3"; this section is the 2D bake.

- **Layout guide** (`render3d/terrain_guide.*`): at map load the map's own tile pixels are read (in
  memory only - nothing derived from the game data is stored or shipped, like the colour lock) and turned
  into four fields at 32 (maps over 96 cells: 16) texels per cell: rock coverage (the original's sand /
  rock outline), relief height, tone (how light / dark the original paints a rock pixel) and ruggedness
  (plain vs broken rock). The shader reads it smoothly upsampled - a Catmull-Rom bicubic through a slight
  noise warp (docs/3d-mode.md "Terrain v3", `guideAt`) - so zoomed in the original's pixels do not show as
  square blocks and the rock outlines are curves, not stair-steps. ~0.25 s for a 64 x 64 map, ~1.1 s for 128 x 128 (the file is compiled optimised
  in Debug builds too); the whole faithful bake of A5V1 ~0.85 s, of a 128 x 128 skirmish ~2.7 s.
- **Sand, dunes, spice, buildable rock**: the Designed materials, colours and light (the level ground's
  detail is lit by the Designed bake's north-west sun), so they look as in Designed.
- **Passability decides the look** (owner, 2026-11-11, checkpoint 4: pale crumbling rock that tanks can
  drive over was drawn as the same dark cliff as the real wall). The cell flags the simulation itself tests
  (`World::canUnitUseSquare`, CanUnitUseSquare 0x45d990: every wheeled / tracked unit needs the drive-on bit
  0x2000, infantry the walk-on bit 0x4000) sort the rock cells:
  - *vehicles can use it* (buildable rock, shores, rough non-buildable rock): never any relief, dark tone
    or boulder. Shores show the original's ragged outline with sand in the cracks and its pale broken crust,
    its dark specks held back; buildable rock is the only calm surface. The plateau may lie high behind a
    cliff, but it lies level;
  - *no vehicle can use it and the original paints a cliff face on it*: the raised dark cliff (below);
  - *no vehicle can use it, but the original paints it pale and low* (the crumbling ends of cliffs, rubble
    at the sand's edge, outcrops on the plateau, wrecks and bones): pale and low like the original, in the
    original's own tones, and marked as blocked by a boulder field - the rock meshes, in the original's
    shaded-rock colour, with their shadows: 3 - 7 per cell, 9 - 15 px, the first one big; where infantry
    can still walk 2 - 4 smaller ones (6 - 9 px), on the original's dark lumps first; a boulder never hangs
    over into a cell vehicles can use. No blocked cell looks like open ground. (Wrecks and bones themselves
    are not drawn yet - new art.)
- **Cliffs** (owner: "impassable rock must read unmistakably as a solid raised barrier"): relief instead of
  boulder meshes, PAINTED from a height field the way the original tiles show their 3D scene. The guide
  finds the original's faces - rock whose mean tone over 13 x 13 px is 10 .. 24 % darker than plain rock
  (shaded rock, crevices); a blocked cell with faces on a third of its rock is a full cliff, with an
  eighth none. Crumbling edge cells (part sand, almost no face) stay on the ground; every other rock cell
  takes its level from its neighbours (Laplace): a mesa's plain top stands as tall as its rim, the plateau
  behind an edge cliff is level with it and slopes away gently, a cliff tapers off towards a crumbling end.
  Inside a cliff cell the height rises from the sand outline over a face 20 px wide on the south side, 10 px
  east / west, 5 px north, and meets the level of passable rock next to it over most of the cell, so no
  face ever stands on or against a passable cell. The shader turns the height into tone (relative
  luminance), which indexes the original's own palette - the map's broken-rock pixels sorted into five
  tones (crevice, shaded, mid, lit, pale rim), drawn with crisp edges:
  - a face is darker than its top (-0.38, ±0.2 by the side it looks to: lightest towards the south-west
    sun, near-black facing north-east), follows the original's big light and dark, and is built in two or
    three tiers of blocky columns: each column a lit side falling off into a dark gully, a dark ledge
    line under each tier, every tier with its own columns (no gully runs from the foot to the top);
  - level broken rock (a rim's top, a ridge's crest, rubble) is the original's own tone; a thin broken
    pale rim line where a face breaks into its top, on the sunward sides; a dark foot and a soft contact
    shadow on the sand;
  - the CC0 crag scan (ambientCG Rock 026) adds grain and small relief on the faces only.
- **Light and shadows**: the level ground (sand, plain rock) is lit as in Designed. The cliffs' shading is
  the painted tone above (the mesh's macro shape is not lit in the bake). The shadows on the sand are real:
  the baked mesh is the same relief at half the cliff height (`TerrainGuide::heightAt` with
  `Params::topDown`), cast by a sun in the south-west (238°, 42° up) through a soft filter - a cliff's
  shadow lies 8 - 16 px over the sand to its north-east, like the original's. All rock stands 4 px above
  the sand (a low step along its outline).
- **Concrete** (`concreteSlab3` in render3d/terrain_v3_msl.hpp; owner: the original's slab pattern and
  colour with the used look of the Designed concrete): two slabs per cell (32 x 16 px, a plain grid), a pale
  seam along the south / west edge and a dark joint along the north / east edge, the slab colour of this
  tileset's own concrete tiles, speckle with the original's statistics (light specks paler, dark ones
  red-brown) - and used: a shade per slab (±10 %), grime in soft blotches, dark stains on a third of the
  slabs, a hairline crack on some, chipped corners, dirt along the joints and sand drifted into them. A
  slab looks the same with and without a building on it (owner, 2026-11-11: an earlier rule drew the slabs
  under buildings and their skirt cells paler, after the original's skirt tiles, and wiped the grime with
  it). Check: `D2K_VFX_DEMO=slabs` / `slabs-built` with `--vfx-demo` lay an apron of slabs and build a wind
  trap on it after the first bake - the two frames differ only in the building and its shadow.
  To check restart after shelling, use `D2K_VFX_DEMO=slabs-hit` with `--vfx-demo --map A8V1.MAP --at 88 24
  --reveal --record-fps 20 --game-speed 75`. Three howitzer impacts break concrete at tick 12. Compare
  `--frames 4`, `--frames 63` and `D2K_TEST_RESTART=64` with `--frames 78` at the same camera. The last
  apron should look as clean as the first, with no scorch, smoke, embers or craters from the old world.
- **Fallback**: a tileset whose tiles cannot be classified (no plain sand cells, or sand and rock too close
  in colour) gets the Designed layout (a log line). `D2K_GUIDE_OFF=1` forces that; `D2K_GUIDE_DUMP=<dir>`
  writes the four guide fields as BMPs plus two one-pixel-per-cell maps for the passability audit
  (`guide_cells.bmp`: blocked mask, infantry-only / crumbling / outcrop, level; `guide_flags.bmp`: rock
  share, cell class, the drive-on / walk-on bits as the relief read them); `D2K_GUIDE_RES=16|32` picks the
  guide resolution.

Measured against the original and audited against the game's passability on whole maps of all six stock
tilesets (checkpoint 4 of the terrain work). Partial re-bakes match the full bake
(`D2K_BAKE_TEST=1`).

**State (2026-11-11, checkpoint 4 - the owner: good, stop here for now) and open items:**
- *Cliff polish*: the faces' columns, gullies and ledges are procedural - the original's individual facets
  and big sloped planes (the hollow east of the A5V1 pipeline) are not copied; the pale rim line is thin and
  broken; a cliff's top is the original's tone on the rough material, plainer than the original's.
- *Wasteland blacks* (BLOXWAST): the original's cliffs there go almost black (5th percentile of the
  luminance 11, spread 69; H4V1 at (31,57)); in Faithful that percentile is 34 (spread 61), so its faces
  read browner and flatter than the original's on that tileset. The five tone levels are averages of the
  map's own broken-rock pixels; a sixth, near-black level or a per-tileset face tone would fix it.
- *Blocked rock the original paints pale*: marked by boulders now. The owner may want it without boulders
  (exactly the original's look) or with a stronger mark - the counts and sizes are constants in
  `TerrainGuide::build` ("boulders").
- *Wrecks, bones, the cave of the wasteland tileset*: their cells get boulders / plain rock under the
  building sprite - new art needed.
- Man-made tiles of community tilesets (bridges) are drawn as banded rock.
- The guide is read at map start, so tiles an extended mission event changes later keep their first look.
- 3D: the same rule (faces as real geometry only on blocked cells with a face, boulder fields as meshes);
  checked on four views only, no 3D-specific tuning since checkpoint 3.

## Modern effects (`render/effects.*`)

`MapRenderer` owns an `Effects` instance when `effects=modern` (`setModernEffects`). Every frame,
`Session::render` sets the effect clock to `gameTicks + tickAccumulator`. Effect time is
`ticks / 20`, which equals real seconds at the default game speed. A pause freezes the effects, and
a faster game speed speeds them up along with the sprite animations.

### Detecting events
Each object slot remembers its last key: the type, plus the explosion frame or the bullet's
`moveSteps`. A new key, a frame that went backwards, or `moveSteps` that went up means a new
explosion or bullet. On the first frame of a view (a screenshot, after a load, after switching the
mode), the continuous emitters are pre-warmed for 2 s. Running explosions spawn their burst aged by
`frame / frames`, and bullets already in flight get no muzzle flash.

Shots come from the world's shot log instead (`World::shotEvents`, render-only, not saved: every
bullet ModelAddBullet created in the last 16 ticks with its muzzle point, aim point, firer and start
delay). Machine-gun bullets (LMG, HMG, M_LMG / M_HMG, FREMEN_S / L: 351 px per tick) are created and
land within the same tick, so they never exist when a frame is drawn and only their impacts showed
(the trike "not firing"); the log carries every shot exactly once, at its real rate. Each shot whose
fire tick (creation + delay) passed since the last update gets its muzzle flash (`spawnShot`) at the
**barrel tip** (below) - plus, for machine guns, a tracer streak muzzle -> aim point (1100 px/s, 24 px,
with a faint full-length line for 0.06 s) and a short light (58 px, 0.08 s).
`D2K_VFX_DEMO=units --vfx-demo --at X Y` puts a column of real units (trike, raider, quad, infantry,
tanks) shooting at the ground through the real FireAt path; `D2K_VFX_DEMO=column` a vehicle column
(the three combat tanks, siege, devastator, missile tank, quad, trike) that sets off, stops, fires,
drives a diagonal and turns about (period 400 ticks; H5V1: `--at 30 40`).

### Barrel tips (`Effects::muzzlePoints`, `render/muzzle_tips.*`)
The bullet starts at the firer + ShootOffset (2-5 px along the facing, inside the hull). Muzzle flashes,
tracers and the drawn projectile start at the gun's real end instead, from the first source that has it:
1. **the model's `fx_muzzle_N` anchors** - Graphics: 3D with models: the 3D model's (under `turret`: turned
   by the turret about its pivot, `ModelRenderer::unitAnchors`, with the hull pose below). Live Enhanced
   vehicles project the current gun tips from the same hull and turret matrices that drew the frame.
   The flash follows its selected socket while the vehicle moves. Flat vehicles use the pack's
   `models.ini` (`anchor.fx_muzzle_N = x y z size [turret]`
   + `turret_pivot`, written by `tools/models/muzzle_anchors.py PACK --write [--front DEVASTATOR_TANK]` from
   the glbs' `fx_muzzle*` nodes, else the tip of the `barrel` node's mesh, else the front-most body
   vertices) projected like render_pack's frames (`PackAnchors::unitAnchors`: turret anchors turn with the
   eased turret facing about the pivot, which the pack's turret frames keep where it is at body facing 0;
   the origin `anchor2d_dy` below the unit). A unit with several guns fires them in turn (per slot shot
   counter); the devastator both cannons at once;
2. **infantry animation**. The smooth 3D rig and the live Enhanced 2D sheet use the visible
   pose. Flat Enhanced sprites can supply a projected point for the current frame in
   `DATA/hotspots.txt` (see [the pack format](art-pipeline.md), “Rendered from 3D”).
   The infantry size setting scales this point about the same pivot as the image.
3. **measured on the original sprites** (`MuzzleTips`, Enhanced with the original / upscaled art, 3D sprite
   cards, types without anchors): the turret frame (turreted units) or the body frame - the opaque pixel
   furthest along the facing's screen direction within 2 (3.5, 6) px of the axis through the anchor, cached
   per frame, turned with the eased facing's residual like the sprite; height 7 px (turrets) / 5 px;
4. The fallback keeps the old offsets for infantry, buildings and other units.
The projectile (rockets, shells, plasma, gas ...) is drawn from that point too: the offset tip - bullet
start, taken when the bullet first appears, shrinks linearly with the bullet's remaining distance to its
target (`SlotSeen::ox/oy/oz/d0`), so it flies from the barrel to the same impact. Render-only.

### Vehicle animation (`render/vehicle_motion.*`, Settings `vehicleAnimation`)
"Vehicle animation: Modern" (Enhanced / 3D; the presets' default) gives ground vehicles render-only hull
motion on top of their simulated position (`VehicleMotion::update` once per frame from the drawn, smooth-
motion positions and the shot log; damped springs in effect time, so a pause freezes them; nothing is
written back - the world hash of a run is the same with Original / Modern / Graphics: Original):
- **pitch**: the original starts and stops at full speed; the difference of two low-passed speeds
  (0.06 s / 0.28 s) is the "acceleration": squat (nose up, up to ~4 deg) when setting off, nose dip on
  stopping, with a little overshoot (2.2 Hz, damping 0.42);
- **roll** out of a turn: turn rate x 0.008 x speed (a hull turning in place stays level); the turn rate
  comes from the facing eased into a continuous heading (60 ms), so the 32 facing steps give no ripple;
- **suspension**: one bounce where the ground class changes (sand / dunes / rock / concrete), 3.4 Hz;
- no random rough-ground bumps and no idling engine tremble (removed 2026-11-14, owner: "every unit has some
  small shaking"): a standing vehicle does not move at all except for its recoil;
- **recoil** per shot (strength by gun: siege 1.4, devastator 1.2, combat tanks 1.0, missile / deviator
  0.45, sonic 0.35, trike / quad / raider 0.14): the hull pushed back against the shot (~1-2 px), the turret
  further (~2-3 px), the hull rocking away from it (pitch / roll by the shot's direction to the hull);
- **dust** (with Modern effects): a puff kicked up behind and beside a vehicle that sets off after standing
  0.6 s (`Effects::setVehicleAnimation`).
2D (`MapRenderer::drawUnit` -> `blitScreen` with `warp_`): body and turret sprites are drawn as quads whose
points move vertically by a linear field - a sprite pixel d screen px from the anchor is taken as the ground
point (d.x, d.y / sin 45), its height change pitch (g . forward) - roll (g . right) + lift drawn cos 45 higher
(a shear / squash that stays sub-pixel smooth with the linearly filtered art; nearest-sampled pixel art only
gets whole-pixel offsets); the recoil shifts them against the shot; the shadow stays on the ground; the
position is the simulated one (no lag). 3D models (`ModelRenderer::unitPlacement`): pitch / roll about the
model's ground origin, lift and recoil as translations, the turret pushed back along its barrel; sprite cards
get the lift and recoil only. Infantry: none (a separate roadmap item). Wheels / tracks: the redesign's
vehicle glbs have one `body` mesh (no wheel / track nodes), so nothing turns or scrolls yet.

### Effects
| trigger | effect |
|---|---|
| explosion class Huge / Big / Medium (classified by the Templates.bin explosion names: EX_BUILDING, EX_BANG*, EX_ROCKET, ...) | light flash, fire (alpha flames for colour, a few additive for heat), smoke plume with a delayed start and drift, streak sparks with gravity and bounce, debris chunks (Big/Huge), screen shake (Big/Huge) |
| EX_MG / EX_HMG impacts | sparks, a small dust puff tinted by the terrain, a short glow |
| MUZ_* / EX_FLASH | muzzle glow |
| EX_TRAIL / EX_SMOKE4 / EX_PUFF | nothing (the bullets draw their own trails) |
| EX_SMOKE3 (damage smoke, see "Original events") | on a building: feeds its fire record (see "Building fires"); on a vehicle: a smaller dark puff, nearly dead vehicles flare up now and then |
| EX_FLAME / EX_FLAME2 (building damage flames) | feeds the building's fire record (see "Building fires") |
| EX_WORM / EX_WORMDUST / EX_WORMSN1..6 + the worm's sand particles | the sandworm's own sand (see "Original events"): the maw sprite stays in 2D, the rest is replaced |
| EX_HARVDUST* | modern harvest dust (see "Original events") |
| EX_DHM (Death Hand missile trail, one per flight tick) | smoke puff, as EX_TRAIL |
| EX_REF (refinery processing, one per unloaded spice blob) | the chimneys vent: a flame tongue with its light and embers from both chimney tops, then a column of brown industrial smoke that thickens while unloading goes on and fades after (see "Original events"; never a blast: EX_REF as "Huge" once made every unload look like a building blowing up) |
| EX_SPICEBLOOM (a bloom grows a stage) | the mound heaves: spice grains, a dust puff, a faint sand ring |
| EX_HARV (harvester unload art), EX_CASH / EX_CRATE* (crates), EX_WHITEN1 | nothing extra: animations, not explosions |
| new bullet | muzzle flash by weapon class (gun, cannon, rocket, artillery, sonic, devastator, deviator): glow, forward sparks, smoke puff; sonic: a pressure ring; deviator: a puff of house-coloured gas |
| bullets in flight | per-frame light; trails by distance travelled: rocket and artillery smoke (rockets: plus a small flame at the nozzle only), magenta plasma (devastator: a hot core trail behind each of its twin bolts, violet haze, arcing motes), house-coloured gas (deviator), ember smoke on debris |
| sonic shot (weapon SOUND, bullet flag 0x800) | a sonic beam instead of the projectile sprite (see below) |
| EX_DEVIATE (deviator hit) | a swirling cloud of the firer's house-coloured gas, a soft glow and motes (the original sprite and the conversion stay underneath) |
| EX_GREENEXP (the deviator's per-tick trail explosion) | nothing extra: the bullet trail draws the gas (the original sprite stays) |
| EX_DEVASTATOR (devastator hit) | magenta plasma burst that pulses twice (white-hot flash, then a magenta pulse ~0.09 s later: the twin bolts), three shock rings, streak motes, glow blobs, a little dark smoke, a scorch, a light kick; no flames |
| moving ground vehicles | dust trail (terrain colour; more on sand, wheeled vehicles more), tread marks on sand for tracked vehicles (fading decals, 9 s; 3D: lit track / tyre imprints for every vehicle, docs/3d-mode.md "Track marks") |
| damaged vehicles / buildings | only the original's smoke events (EX_SMOKE3 / EX_FLAME above), no health thresholds |
| destroyed buildings (state 17) | the collapse sequence below; their EX_BUILDING death explosions become fireballs without their own light or shake (see "Modern weapon effects") |

#### Weapon looks
Each weapon's look follows its nature; nothing but real fire uses flames.
- **Sonic tank**: the original draws its shot as a lens distortion (`SetLensImage` 0x42ada0, bullet
  flag 0x800; re/notes/rendering.md §6a): a 16 px disc magnifying what is drawn under it 1.5x. Original
  graphics and Enhanced with Classic effects reproduce it (`MapRenderer::buildLens`, the drawn frame
  read back and bent on the CPU; continuous at other zooms). Graphics: 3D with Classic effects draws the
  same lens from the 3D scene texture after it is rendered (`Renderer3D::drawPostRefraction`: a 32-segment
  fan whose texture coordinates are centre + offset * 2/3, nearest sampling; no read-back), so no blue
  square is left anywhere. With Modern
  effects the projectile sprite is skipped (2D and 3D) and a beam is drawn from the emitter to the
  shot's head (`SonicBeam`, strips rebuilt every frame in `beams()`): a translucent rippling band on
  the ground (alpha, sky blue), 10 thin interweaving sine strands (cyan / sky / white / pale violet,
  varied width and brightness, phases flowing forward; an alpha pass for the colour on bright sand
  plus a faint additive glow), a bright core filament with a layered halo, a pulse running along
  the beam, arc wavefronts convex towards the target (`kArc`, bigger and fainter away from the
  emitter, each with a fainter echo) and motes riding the waves. When the shot ends: light-blue
  rings, a burst of motes and a ground ripple; the ribbon fades out over 0.45 s.
  **Heat haze**: the battlefield under and around the beam is bent in screen space
  (`Effects::buildHaze`): a mesh along the beam (5 px segments x 9 rows, 26 px to either side, a little
  narrower at the emitter) whose vertices stay put while their texture coordinates are displaced by up
  to 2.6 world px (two travelling sines across the beam, one along it; zero at the band's edges and
  ends, so it is seamless; fades with the beam). 2D: while any beam is on, `MapRenderer::draw` renders
  the map up to the projectiles into `hazeTex_` (same size, viewport and clip as the target), copies it
  to the target and draws the mesh from it, then the beams, particles, shroud and vignette as usual - no
  read-back, and frames without a beam take the normal path. 3D: the mesh samples the scene texture
  after the 3D picture is drawn; the beam is already in it, so the displacement is reduced to 30 % on
  the beam's own line (`coreKeep`).
- **Deviator**: a tunnel of gas in the firing side's house colour (COLOURS.BIN ramp shades 9 and 13,
  saturated; `setHouseColours`): billowing, swirling, slowly spreading `kGas` puffs with darker cores
  now and then, a faint inner glow and drifting motes; the hit releases a gas cloud of the same colour.
- **Devastator**: magenta / purple plasma (trail and hit, above).
- **Missiles**: smoke trail and a small flame at the nozzle only.
- **Guns / cannons**: tracer light and impact sparks (unchanged).

Lights use a custom blend, `dst * (1 + src)` (`SDL_ComposeCustomBlendMode(DST_COLOR, ONE, ADD)`),
so a light brightens what it falls on instead of washing bright sand out to white. If the backend
lacks custom blending, they fall back to dimmed additive. Hot cores and sparks are additive. Smoke,
dust and debris use alpha blending.

#### Destroyed buildings
DestroyBuilding 0x49ca10 leaves a building in state 17 for 30 ticks, drawn normally under its
2 x solidTiles EX_BUILDING explosions, and frees it on tick 31 (re/notes/combat.md §6). With Modern
effects `Effects` tracks each such building as a `Wreck` (from its first state-17 frame; DeadTimer 0 on
the first sight = sold, ignored) and keys everything to the time since the death (effect seconds =
ticks / 20, so the 30 ticks are 1.5 s at any game speed; a view opened mid-sequence spawns the past
events pre-aged). Size: `big` = (solid cells - 1) / 8 (turret, wall 0; windtrap 0.4; construction yard,
palace, factories 1) scales counts, sizes and speeds.

| time | what |
|---|---|
| 0 | flash on the surroundings (Light glow 5x the footprint), white-hot core, shake (0.45 + 0.55 big; big buildings up to trauma 1.25 = 9 px), 8 + 3/cell debris chunks flying out |
| 0 - 0.85 s | shockwave: a dark ring of pushed sand with a bright rim racing out to ~4x the footprint (ground mark) |
| 0.04 - 1.34 s | a chain of 3 + 0.6/cell fireballs of varied size at random solid cells (the last two bigger) |
| 0.1 - 1.4 s | the collapse (`collapseLook`): the art in 2 - 7 vertical pieces, each sinking below the base line with an accelerating fall (the middle first, staggered), its top leaning outwards, the colour charring to 45 %, trembling; turret barrels sink with the average |
|  | (2026-11: every piece now ends fully sunk by ~1.2 s - before it stopped at 88-97 % - and the age is also taken from the building's own DeadTimer, so an effect clock that fell behind the ticks (frame hitches at 60 ticks/s) cannot leave it unfinished when the original frees it on the last death tick; the building's base art chars and fades with it (`CollapseLook::fade`); the wreck's fire light keeps fading after the record is freed. `D2K_BUILDING_DEATH_FADE=0` = the old timeline, `D2K_FX_DT_SCALE=0.5` = a lagging effect clock, checks only. What still changes on the removal frame is the BARREL explosion the original fires then.) |
| 0.1 - 1.7 s | a low dust cloud rolling out from the footprint's edges (terrain colour), dust boiling up along the base line (hides the cut) |
| 0.75 s | a second rumble and a slower wave of chunks crumbling off |
| 0.1 - 11 s | the smoke column: thick, dark (some puffs lit orange by the fire below), rising 26 - 44 px/s, drifting with the wind, thinning out after 2.5 s |
| 0.25 s - 28 s | the ruin (ground marks drawn after the building bases, `drawMarks`): scorch blotches, rubble stones, glowing embers (until ~14 s); fades out from 20 s |
| 1.2 s on | 1 + cells/3 small fires in the ruin (7 - 15 s, with smoke and a flickering light), sparks rising until 16 s |

Debris chunks (`kFxLandDust` / `kFxLandFire` / `kFxTrail` / `kFxLateFade` particle flags) arc with
gravity and bounce; their first hard landing puffs dust, 10 % start a small fire there (2.5 - 6 s),
30 % burn in flight (smoke and a flicker of flame behind them); lying chunks fade over the last
quarter of their 2.4 - 4.2 s. Fires and lights are skipped under the shroud; in 2D the shroud covers
the rest, in 3D every quad tests its map point. 3D draws the same pieces (billboard slices with the
UV sub-range, the top corners shifted along the camera's right axis) and the ground marks as terrain
quads.

#### Devastator self-destruct (0.0.7)

Modern effects share the timing and trajectories in `render/devastator.hpp` between Enhanced 2D, 3D Classic
and Reimagined. The effect starts when a fresh EX_DEVDEATH and a dying Devastator coincide on the same side
and pixel. A normal vehicle loss still uses the regular wreck effect. A load or view change skips any old
blast. The effect uses no simulation random numbers, and no new fields go into saves, commands or replays.

The renderer clips the active frame into panels in 2D. In 3D it clips the model triangles once on upload
and keeps their UVs. The unit, side and tick determine which panels stay attached, how far the others go
and where the secondary flashes appear. Fire can linger in the hull, beside the surviving track or in both
places, with separate cooling times. The metal casts moving shadows, bounces and settles. Turning off
Vehicle wrecks shortens the time the fragments remain. Classic effects keep the existing animation.

To check the effect, self-destruct three Devastators facing the same way, first together and then one at a time.
Look for different break patterns, dust at contact, light on nearby vehicles at night and clear ground when
another vehicle drives over a fragment. Pause mid-flight and rotate the 3D camera. The parts should stay in
place. The geometry and timing tests run in `game_test`.

#### Vehicle wrecks (`render/effects_hulks.cpp`, 0.0.4)
The 2D counterpart of the Reimagined hulks (docs/3d-mode.md "Vehicle wrecks"); the same setting `vehicleWrecks`
(Options → Graphics → Effects, the in-game options; `--vehicle-wrecks`, env `D2K_WRECKS_OFF=1`), active with Modern
effects in Enhanced 2D only (3D draws its own; the Original look has no Modern effects, so it is unchanged).

- **Death test** (as 3D): DestroyUnit's flash EX_WHITEN1 (no drift flag, on the ground, not under the shroud; in
  view or not) on the pixel (2.5 px) of a ground vehicle in state Dead - not infantry, not flying / carried / hidden.
  A worm's meal, a deviated unit's old slot, a carried unit and flyers never qualify.
- **Hulk** (`Effects::VehicleHulk`): type, house, ground point and the body / turret facings it was drawn with
  (the eased `UnitVisual` facings). `MapRenderer::drawHulks` draws its body and turret frames with `Blend::Char`
  after the ground marks and before the sorted objects (live units over it): colour-modulated to 55 % → 22 %
  (warm-dark, the house colour no longer reads) in 0.6 s, an additive ember pass dying down over 55 % of its life,
  its shadow kept. The dying unit, still in the pool for its 10 Dead ticks, is drawn as the hulk instead.
  The existing wreck fire / smoke column and scorch (the Whiten effect) burn on top as before.
- **Life**: 7 s (trike, quad, raider), 8.5 s (tanks), 10 s (harvester, MCV, Devastator) + up to 0.8 s, effect
  seconds (frozen when paused); fades out over the last 1.8 s. A live unit within 25 px (infantry 11 px, + 3 px per
  size class) makes it fade in 0.22 s and it never comes back. At most 24 (the one nearest its end is replaced).
- Render only: reads the World, never writes it; the simtest hash is unchanged.
- **Check**: `D2K_VFX_DEMO=wrecks D2K_VFX_DEMO_KILL=10 ./build/d2k --map 2PLAY1.MAP --skirmish --graphics enhanced
  --reveal --frames 400 --at 20 17 --zoom 2 --vfx-demo --screenshot out.bmp` (`D2K_VFX_DEMO_DRIVE=30`: a tank
  drives through them; `--frames 2400`: gone, the scorch left).
- **Not done**: no turret pop or hop (the sprite stays as it was); aircraft crashes stay 3D only (a 2D flyer keeps
  its old death); the hulk is the frame of animation 0 (a harvester docked at a refinery cannot die there anyway).

#### Original events (`render/effects_events.cpp`)
Modern versions of the original's non-weapon events, each timed by the simulation's own event (the
simulation is untouched; Effects: Classic, the classic view and Graphics: Original keep the sprites).
- **Harvest dust** (EX_HARVDUST0..7: one per load step, every harvestLoadSpiceDelay ticks, at the
  harvester; the digit = facing / 4): a burst when it appears, a trickle (8/s) while the original
  animation runs. Pale sand-spice dust plumes (one denser darker core) start *behind* the harvester -
  where the original draws its dust - and drift with the wind; spice grains are thrown up and fall
  back; a low skirt of dust rolls out under the body.
- **Damage smoke / fire**: no health thresholds any more. The original spawns EX_SMOKE3 for a damaged
  vehicle every ~4 ticks while its smoke timer runs (64..191, set by each hit below half health, one
  less every 4 ticks: 13-38 s) and, for a selectable building below half health, EX_SMOKE3 / EX_FLAME
  at each BUILEXP.BIN point whose bit is set, with the point's period (3-12 ticks), the bits clearing at
  random over the timer's last 200 ticks. On a building both feed its fire record ("Building fires"
  below); on a vehicle each EX_SMOKE3 becomes a smaller puff (under 25 % health a flame lick + flicker
  20 % of the time). So smoke and fire flare up after hits and die out with the original's; walls,
  concrete and other structures without the kSelectable template flag never smoke or burn.

#### Building fires (`render/effects_fire.cpp`)
Every EX_SMOKE3 / EX_FLAME at a damaged building's BUILEXP.BIN point (`feedBurn`: the building whose art
box holds the point) refreshes a record per building and point (`BurnSite` / `BurnPoint`): full heat while
the events keep coming, held 1.3 s after the last one, then dying down over 2.6 s - so the fire follows the
original's smoke timer exactly. How big it burns follows the health (severity 0 at 50 % .. 1 at 10 %):
flame points burn at 0.55-1.4, smoke points smoke (a light grey wisp just below half health, a thick black
column near destruction) and catch fire below ~30 %. Per burning point:
- **Flame tongues** (`flameLick`): 1-4 tongues spread along the roof edge around the point (count by size
  and Quality), each a stream of coloured tongue sprites (`kTongue` / `kTongue2` atlas cells with the colour
  baked in: white-yellow core low on the axis, yellow, orange, dark red edges and tip) that rise, thin out,
  lean with a gently varying wind and cool (colour x c0 -> c1, t^2), plus a billowing orange body
  (`kFire`) at their feet; a small additive yellow core glow and a wide orange halo (per frame, `beams_`).
- **Embers** drifting up with the wind, **lit smoke**: the column's foot tinted orange by the fire.
- **Smoke column**: dark puffs (graded by the time of day like other smoke), darker / bigger / longer with damage.
- **Firelight**: one flickering warm light per building at its fires' heat-weighted centre (the light list:
  2D glow, 3D point light on the building and the ground), 2D stronger at night (by the grade's luminance).
- **Soot** (`burnMarks`): kScorch ground marks under the fires at the footprint's south wall and the nearer
  side wall, building up while it burns (0.05-0.17 / s) and fading slowly once it is out.
Flames, glows and lit smoke use `Blend::Glow`: over-blending (they replace the colour under them) that the
time of day does not darken (2D: no grade; 3D: the unlit straight-alpha pipe `kEmit`). Additive orange on
the blue night picture read pink / purple (red saturates, the background's blue stays).
**Placement**: a model's `fx_fire*` anchors when it has them (3D, point i -> anchor i mod n; Enhanced 2D: the pack's
models.ini `2d.anchor.fx_fire*` of that building, `PackAnchors` - so far the Emperor's gate lion); else the event's
drawn point split into ground point + height inside the solid cells' box (x clamped into it, ground y = south
edge - 0.55 x height above it, the drawn point kept but never above the box's north edge: on the roof or the
front, never in the air beside the building); 3D with models then moves it onto the model's top surface
(`EffectAnchors::buildingSurface`: the nearest cell within 16 px of the model's top-down height map that
stands at least a third of the model's height; `ModelRenderer::roof`), 3D sprite cards onto the card. A dying
building (state 17) hands over to the wreck's fire. Rates scale with `Effects::setDetail` (Quality Low 0.45,
Medium 0.7, High 1) and the particle budget. The small fires of ruins / debris / wrecks use the same tongues.
`D2K_VFX_DEMO=fire ./build/d2k --map H5V1.MAP --vfx-demo --at 9 9 --zoom 3`: refinery, heavy factory, light
factory and barracks of three houses at 40 % (north row) and 15 % (south row), hit every 200 ticks.
`D2K_VFX_DEMO_HOUSE=IMPERIAL` makes the player the Emperor (the barracks burn as the gate lion), `D2K_VFX_DEMO_DX` /
`_DY=N` move the rows N tiles (-7: the barracks under the camera); the fires need `--frames`, not `--ticks`.
- **Walls breaking** (destroyed non-selectable structures, `Wreck::lite`): a short flash, a small kick
  (trauma 0.08), chunks (no burning / smoking ones) and dust; the EX_BUILDING bursts become small
  Medium bursts; no fireball chain, no smoke column, no ruin fires, sparks or embers, a faint scorch.
- **Spice blooms** (crate records of type 7..10; `Effects::replacesCrate` hides the bloom sprite in
  2D and 3D): a mound drawn as ground marks every frame - a dark ring of disturbed spice, a soft
  south-east shadow, a grainy dome lit from the north-west (`kMound`, spice orange, radius 5.5 + 2.6 x
  stage px), a highlight; from stage 2 a hot vent glowing with the pulse. Stage 0 (type 7) draws
  nothing, like the original (its crate art, DATA.R16 frame 106, is one pixel): it is the bloom's seed,
  and a burst bloom with regrowths left goes back to type 7 on the same cell (RecycleCrate), so the
  mound vanishes with the burst and reappears when the seed grows to stage 8. The mound breathes (rate 1.3
  + 0.45 x stage); a ripe bloom whose timer is under 300 ticks beats faster and swells, glows (a warm
  light) and seeps spice motes. Growth (EX_SPICEBLOOM): grains, a dust puff, a faint ring. **Burst**:
  a bloom of stage 8..10 leaves its record while SpiceMound's shells (groupIds[50] SPICEEXPL) start
  from its cell -> a flash (150 px), a geyser of spice (30 puffs shooting up 90-240 px/s and raining
  back), 22 clumps flung out, a low dust cloud rolling out, a dust ring and a faint shockwave, a fine
  golden haze settling for 3 s, a dark spice stain (scorch kind 4, 9 s). The shells fly as spice globs
  (shadow, clump, a thin spice-dust trail; no muzzle flash) and their EX_TANKGUN hit (detected near a
  live / just landed shell's target) is drawn as a spice splash (grains, puff, ring, stain) - no
  fireball, light or shake. The spice itself is the simulation's (the terrain shows it).
- **Capture** (CaptureBuilding: the old record dies in state 17 with DeadTimer 1 and kDontRemoveTiles,
  the copy lives on for the new owner): never a wreck - no blast, collapse, smoke or shake; a soft glow
  in the new owner's house colour (COLOURS.BIN shade 13) over the footprint, a thin ring, motes rising
  and a 0.6 s light.
- **Refinery processing** (EX_REF = groupIds[80]; economy.cpp updateUnloadingSpice, state 15: one per
  unloaded blob, harvestUnloadDelay = 60 ticks ~ 3 s apart, at refinery pos + refineryExplosionOffset
  (62, -79)). The original sprite is flames from the refinery's two chimney tops (the short west one at
  (-34.5, -9) and the tall one at (+8, -37) drawn px from that point, measured from the sprite; the same
  for every house). Modern (`Effects::spawnRefineryVent` / `updateRefineryVents`): every event sends a
  flame tongue out of each pipe (fed for ~0.8 s, hot at the lip, tapering, bending with the wind), a
  hot core, a flash light and 2-4 embers, and a thick puff of smoke; a vent record per refinery keeps a
  heat (+0.3 per event, at least 0.55, cap 1.3; holds for 3.6 s, then cools at 0.32/s) that drives a
  continuous rising, wind-drifting column of dark orange-brown smoke from both chimneys (rate, size and
  darkness grow with the heat), small flame licks and a flickering pipe glow for ~2.4 s after each burst.
  So the column thickens while a harvester keeps unloading and is gone a few seconds after the last
  blob. In 3D the chimney points stand on the building card (a point d px up the art: d cos(tilt) north
  of the south edge, d sin(tilt) high; `Effects::setCardTilt`, set by the session around the 3D effects
  update), so the flames leave the drawn chimney tops at any sprite tilt. With 3D models the vents are the
  model's `fx_flue*` anchor points instead (any number up to 8, each with its own strength; docs/3d-models.md
  "Anchors"), so they leave the redesigned refinery's own flue tops.
- **Sandworms** (`Effects::updateWorms`, the owner: "these grey dots and sparks are still old sprites"): the original
  shows a worm only through effects - while it travels (state 27, not cloaked) Worm_SpawnSandParticles drops 8
  one-pixel specks of the tile colour per tick (World::particles), now and then (rand % 80) a wormsign burst
  EX_WORMSN1..6, and when it swallows a vehicle its maw EX_WORM (the redesign pack renders it) and EX_WORMDUST. Modern
  effects replace those specks and the wormsign and dust sprites. `render/worm_motion.hpp` rounds the crest's path
  into the next route leg. Its centre stays within six pixels of the moving worm. Pathfinding, targeting, occupied
  tiles and swallow timing stay the same.
  - **Shifting sand** (TAK02, Discord). In Enhanced 2D and with Epic sandworm in 3D, `render/worm_sand.cpp`
    samples the curved path every four world pixels. A low hill rises in front of the worm. The two banks
    spread and settle where it passed, even through a turn. When the worm stops, the last crest collapses before
    the outer banks. The surface tapers at rock, foundations and units. In 2D, shaded triangles bend the terrain
    texture over the ridge. Low detail, distant zoom and a simultaneous heat haze use shading alone. In 3D
    the raised mesh takes the ground's materials, shadows and dynamic lights. The ground beneath stays intact.
  - **Blue sparks** (`Effects::spawnWormArc`, `updateWormArcs`). Each wormsign event throws sand out from the ridge.
    Short, separate blue sparks skip across the raised sand for 0.46–0.56 game seconds. `render/wormsign.hpp`
    builds the same seeded paths for both views. The contact lights, returning pulse and airborne grains follow
    the discharge. With Epic sandworm off in 3D, the earlier `kCrest` marks and longer shared flash remain.
  `D2K_WORM_ARCS=1` keeps discharges over travelling worms for screenshots. A swallow throws up sand and a ring of dust,
  gives the camera a small kick and leaves churned sand (kind 6, ~12 s). Enhanced 2D and the 3D fallback keep the maw
  sprite and fling metal from the victim. With [Epic sandworm](3d-mode.md#epic-sandworm) on, the 3D renderer replaces
  that meal's maw and breaks up the vehicle inside the mouth. `D2K_VFX_DEMO=worm --vfx-demo --at 31
  50` (H5V1, `--reveal`): a worm awake 3 tiles west of three unarmed vehicles of the player (MCV, harvester, MCV).
- `D2K_VFX_DEMO=harvest|bloom|damage|capture|refinery --vfx-demo --at X Y` (H5V1: harvest 27 50, bloom 33 38,
  damage / capture 45 46, refinery 8 8) stage each case through the real simulation paths (sim_test.cpp);
  `D2K_VFX_DEMO_REFINERY="ATREIDES REFINERY"` builds another refinery template (default Harkonnen).

### Modern weapon effects (`render/effects_weapons.cpp`)
With Effects: Modern the original projectile, muzzle-flash and explosion sprites are **not drawn** in
Enhanced 2D and 3D (`Effects::replacesExplosion(type)` / `replacesBullet(weapon)`, checked by
`MapRenderer::drawExplosions` / `drawBullets` and `Renderer3D::collect`); the effects draw their own,
following the simulated objects (positions, flight, timing), so the simulation is untouched.
Kept as sprites: non-weapon animations (EX_HARV, EX_CASH, EX_CRATE*), the sandworm (EX_WORM*) and
unknown names / weapons; harvest dust, damage smoke, EX_REF and the spice bloom have modern versions
("Original events"). Classic effects, the classic view
key and Graphics: Original keep every original sprite exactly.

| what | Modern look |
|---|---|
| muzzle flash (`spawnMuzzle`, per shot from the shot log at the gun's end) | a directional flash star (`kMuzzle`, along the shot, length / width per weapon: gun 13x8, cannon 24x14, artillery 30x18, rocket backblast), a hot core glow, a timed light (gun 58 px / 0.08 s ... artillery 112 px / 0.14 s), smoke blown forward (cannon, artillery) or back (rockets); the MUZ_* / EX_TRIKEM / EX_FLASH sprites are hidden |
| machine guns (LMG, HMG, Fremen; the bullets arrive within a tick: from the shot log) | a tracer (`spawnTracer`): a 24 px bright streak flying muzzle -> target at 1100 px/s, a faint line along the path for 0.06 s |
| cannon shells (80 / 110 mm, BULLET14) | a hot slug with a short glowing streak, a faint wisp trail, a small light |
| rockets / missiles (bazooka, rocket, missile tank, hydra) | a capsule body, a flickering flame jet and nozzle glow, a dense white smoke trail (every 3 px, spreading, 1.4 - 2.3 s), a moving light |
| artillery / grenades (155 mm, GRENADE, SPICEEXPL) | a dark capsule shell, a hot glow, a faint trail, a ground shadow |
| bombs, debris | a dark falling bomb with a shadow; burning chunks (ember glow, smoke) |
| devastator, deviator, sonic | devastator: TWIN plasma bolts 8 px apart across the flight (the original DEVBULLET frames show two orbs, MUZ_DEVAS two flashes; still ONE bullet per shot in the model), twin muzzle flashes; house-coloured gas orb; sonic beam as before |
| small-arms impact (EX_MG / EX_HMG; `spawnImpact`) | armour (a vehicle / building cell, or in the air): 3-4 short sparks, a glow, a tiny light, a smoke wisp; sand: dust puffs in the terrain colour and flying grains; rock: dust, a chip and maybe one spark |
| tank shells (EX_TANKGUN, `ExClass::Shell`) | a heavy impact: sparks + a short flash on armour; on the ground a dust burst in the terrain colour and a small mark; no fireball |
| artillery (EX_155MMGUN: siege tank howitzer, grenade ~0.6 size told apart by the grenades in flight, crate trap; `spawnArtillery`) | no fireball: a white flash for a few frames + a short light; on the ground a fountain of sand / earth (terrain colour darkened) thrown up ~90 px that spreads and sinks back, a grit spray, clods of earth raining down, a low dust ring, a short-lived brown-grey cloud drifting with the wind, a sand shock ring (mark kind 7) and the crater; on armour: flash, sparks and a small burst of dark smoke |
| fireballs (EX_ROCKET ... EX_BANG14, EX_DEATHHAND, EX_DEVDEATH; size per type, `exScale_`) | flash core + timed light; a billowing fireball of `kFire` puffs (additive white-hot cores, deep orange alpha flames, soot), colour held hot then cooling (`kFxHot`), part of it rolling up for up to 0.6 s; secondary bursts for blasts over 1.3; a smoke column released over ~1 s (first puffs lit orange) that rises and drifts; a few falling sparks (no glitter); debris chunks (vehicle deaths and bigger) with dust where they land; on the ground: a dust ring pushed out, a dust-ring mark, a scorch decal (`kScorch`, 22 - 50 s, glowing for 2 s), a bright shockwave ring for Huge ones. Sizes grow ~s^0.6 above 1 and counts with s, so big blasts keep detail |
| vehicle death (EX_WHITEN1 under the death explosion) | a burning wreck: a charred hulk mark (scorch + blackened chunks, 45 s) and a fire (9 - 14 s) with a dark smoke column and a flickering light |
| destroyed buildings | the EX_BUILDING sprites become staggered fireballs over the building (thinner where they bunch), on top of the existing collapse / smoke / ruin sequence; a shockwave ring at the death |
| building damage | smoke from 60 % health (grey, thickening and darkening, up to 3 points, turrets included), fire from 40 % growing to 10 %, flickering light; the BUILEXP smoke / flame sprites are hidden |
| damaged vehicles, EX_SMOKE*, EX_TRAIL*, EX_PUFF | the existing damage smoke and the bullet trails draw these; the sprites are hidden |
| Death Hand missile (EX_DHM, per flight tick) | thick smoke puffs, the motor flame and a light |

Particles are capped at 9000 (`kMaxParticles`); explosions and impacts thin out (x0.7 / x0.45) once
the budget is 40 % / 67 % used (`Effects::load`). Timed lights are capped at 256, ground marks at 420
(the oldest scorch goes first).
The particle list is the draw order (2D draws it as it is, 3D breaks depth ties by it): dead particles are
dropped with the survivors kept in spawn order, and a spawn at the full budget is dropped. (Until 2026-11-16 a
dead particle's slot took the last one - a fresh puff then drew under older ones from one frame to the next -
and a spawn at the budget replaced a random live particle; with many overlapping smoke puffs both made the
smoke flicker.)

### Light list
`Effects::lights()` is the frame's list of light sources (rebuilt by every `update`): every
explosion's flash (a timed light: `addFlash(x, drawnY, z, reach, colour, life, attack)` - instant
or with an attack, then a quadratic fade; peak x 0.5 in the list) and its glow while it burns,
muzzle flashes, projectiles in flight, fires (ruins, burning wrecks, damaged buildings / vehicles),
sonic / plasma / gas hits. A `Light` is `{x, y, size, c, z}`: the drawn point (ground x, ground
y - z), the height of the source above the ground, the reach in world px and an RGBA colour whose
alpha is the intensity (255 = 1). Lights under full shroud are dropped.
- **2D** (`drawAir`): each light is a soft glow (`kGlowPM`) of diameter `size` drawn with the Light
  blend `dst * (1 + 1.6 * c * a)` after the objects, so it brightens the ground, the units and the
  buildings under it (a backend without custom blending falls back to dimmed additive). Under a time-of-day
  grade the colour is divided by the grade (in up to three passes, as the lamps): the light lights the
  ground's own colour, not the moonlit one (without it a warm light on the blue night kept the blue and
  read pink / purple).
- **3D**: `Renderer3D::buildPointLights` turns every visible light into a shader light, binned into a
  ground grid that each fragment reads only its cell of (clustered forward lighting, `render3d/lights.hpp`,
  docs/3d-mode.md "Dynamic lights"; budget 768, 192 on phones); the terrain, rocks, models and sprites /
  smoke are lit per pixel.
- **Lamps** of the time of day (vehicle head / tail lights, building lamps, floodlights) are a second,
  independent list (`render::SceneLights`, also without Modern effects; see "Lighting" below): 2D draws it
  before the effects, 3D adds them to the same light grid (spot lights for headlight beams). The time of
  day itself scales the sun / ambient terms (the point-light block's head) and leaves the lights additive.

Textures are all procedural (no external assets): one atlas of 128 px cells (glow,
smoke, spark, debris, flame, ring, soft, premultiplied glow, wave, gas, arc, line, fire, muzzle
star, tracer streak, capsule, scorch, shock ring, mound, two coloured flame tongues) built from value
noise at start-up (grey cells tinted by the vertex colour; the tongues carry their own fire colours).

Checking it: `--vfx-demo --at X Y` fires every weapon kind in rows and repeats vehicle deaths, a
heavy shell, a missile hit, a devastator hit and a Death Hand around the tile; `--record DIR` saves
a deterministic frame sequence (docs/STATUS.md).

Performance (M-series MacBook, 120 Hz, debug build, `--frames 600`, CPU update+render avg / p95):
4-player `--battle` (4PLAY1, 2500 ticks, zoom 1): Enhanced Classic 0.51 / 1.18 ms, Enhanced Modern
0.98 / 1.85 ms, 3D Classic 1.28 / 2.41 ms, 3D Modern 1.04 / 2.09 ms; the `--vfx-demo` stress scene
(~10 explosions and 15 shots a second on screen, zoom 1): Enhanced 2.02 / 3.88 ms, 3D 2.72 /
4.85 ms. All runs stay locked to the 120 Hz vsync (frame avg 8.34 - 8.36 ms).

### Effects intensity (`render/fx_budget.hpp`, `render/effects_budget.cpp`; Settings `effectsIntensity`)

Owner feedback (2026-11-16): "with a lot of tanks it's just a lot of smoke and explosions and looks messy". Options →
Graphics → Custom → Effects: **Intensity** (next to "Effects") Clean / Balanced / Cinematic (`effectsIntensity`,
`--effects-intensity`; one-frame runs use the default, Clean - owner 2026-11-16). Render-only, for the Modern effects in Enhanced 2D
and plain 3D and the Reimagined cinematic particles (`render3d/cinematic_fx.*`, which copy the Modern effects'
budget every frame).
- **Busy level** (`FxBudget`): every weapon event that spawns in view adds a weight (tank shell 0.8, rocket / medium
  blast 1, howitzer 1 x size, big 1.5, huge 2.5, small arms 0.15) to a load that decays with 2.5 s; times the view's
  area factor (reference 1600 x 900 world px: zoomed in, the same events fill more of the screen) it maps
  smoothstep 5..25 onto a target busy level 0..1, which the level follows with hysteresis (rises in ~0.6 s, settles
  over ~4 s: nothing pops). A single explosion never leaves 0. `D2K_FX_BUDGET_LOG=1` logs it once a second.
- **Transient vs lasting**: particles spawned inside an event (`Effects::EventScope`: explosions, hits, artillery,
  muzzles, tracers, projectile trails, debris landings / trails; cinematic: every event except wreck / ruin / building
  columns and drop-in dust, `lasting_`) are budgeted at spawn (`Effects::budgetSpawn`, `CinematicFx::budgetSpawn`):
  smoke / dust / soot puffs get a cap `cut` (Balanced 3 s calm .. 1.2 s busy, Clean 1 s): up to the cap the puff looks
  exactly as spawned, then it fades out over the last ~1 s (`FxBudget::capAlpha`) and goes. With the busy level:
  puffs x(1 - 0.3 level) in size, x(1 - 0.4 level) in opacity, and smoke / dust / sparks / debris thinned to
  (1 - 0.55 level) (a hashed counter, not the effects' RNG - calm scenes stay bit-identical); cinematic cool smoke
  drifts towards a pale sandy haze (and less soot) as the level rises. Flashes, flames, the fireball's core, ground
  marks stay. Clean = level >= 0.7 always.
- **Ground dust** (Reimagined: vehicle dust trails, placement dust ring; docs/3d-mode.md "Atmosphere") is not a battle
  event and not thinned by the busy level; the intensity scales it directly (Clean 0.6, Balanced 0.8, Cinematic 1).
- **Lasting columns** (burning wrecks / ruins / burning buildings) keep their smoke, but: a vehicle wreck burning
  within 48 px (~1.5 tiles) of another stokes that one instead of starting its own (cinematic `addBurner`: 48 px
  instead of 20; burning-building fire points within 48 px of a stronger one feed its column); only so many columns
  per screen area (Balanced 7, Clean 3 per reference area; `FxBudget::columnCap`) - past it the oldest die down over
  a few seconds; their emission rate / puff life x(1 - 0.35 busy) (Clean x0.45).
- **Units stay readable** (`Effects::updateSeeThrough`, `CinematicFx::seeThrough`): every alpha-blended puff eases
  (10/s) a `clear` towards how much it covers a unit (screen-plane distance from the puff's middle against its
  radius + the unit's; cinematic: only puffs in front of the unit) and its opacity is x(1 - clear): down to 38 %
  over units (20 % over the player's selected units and buildings) in Balanced, 25 / 12 % in Clean, 75 / 55 % in
  Cinematic (the "light" version). Health bars and selection markers are drawn after the effects in 2D / as the 3D
  overlay; the 3D selection rings lie under the unit, where the smoke is see-through.
- **Cinematic** = no budget: everything spawns as before (calm scenes and busy ones bit-identical to before apart
  from the light see-through).
- Measurement switches (no effect otherwise): `D2K_FX_HIDE=1` simulates the particles but draws none (2D, 3D,
  cinematic), `D2K_HIDE_UNITS=1` draws no ground units, `D2K_RECORD_EVERY=K` records every K-th frame;
  `D2K_VFX_DEMO=bigfight` (32 tanks a side, two buildings destroyed) and `D2K_VFX_DEMO=single` (one event at a time in
  an empty area). Numbers: d2k-compare/effects-readability/README.md. (private review notes)

### Presentation
- **Smooth turning**: vehicles with 32 direction frames ease their body and turret facing towards
  the model facing (exponential, rate 20/s; jumps of more than 6 steps snap). The closest frame is
  drawn rotated by the residual angle (at most ±5.6°), shadow included, about the unit's anchor.
- **Unit placement** (all Enhanced effects levels): units, flyers and their overlays are placed at
  their exact (interpolated) sub-pixel position, rounded once on the screen grid like the terrain;
  the frame offset is rounded separately so body, turret and cargo keep a fixed layout around the
  anchor. (Flooring to world pixels first made a unit at zoom 2 advance 2,2,2,2,2,2,4 px per frame,
  and at zoom 1.5 the turret hopped a pixel against the body with the anchor's parity.) The
  Original mode keeps the original whole-pixel placement.
- **No bobbing**: an earlier sine bob of 0.35-0.55 world px while driving was removed - on the
  whole-pixel screen grid it could only show as 1-2 px vertical hops ~20 times a second at
  GameSpeed 100, which read as the units shaking.
- **Screen shake**: big explosions add trauma, weighted by their distance from the view centre. The
  offset is `trauma² * 6 px` of smooth pseudo-noise and is applied only to the map camera (the
  HUD and the input mapping are unaffected).
- **Grade and vignette**: a faint warm multiply and a soft vignette over the map view.

## Map readability (0.0.7)

Seven switches on Options -> Graphics -> Interface (Enhanced 2D and 3D; render only, not part of a preset, never in
Graphics: Original). settings.ini keys in brackets; `--silhouettes`, `--bold-selection`, `--infantry-halo`,
`--worm-health-bar`, `--unit-names`, `--soft-map-edge` (on|off) and `--model-version latest|previous` for one-frame runs.

- **Unit silhouettes** (`unitSilhouettes`, off; Random Bystander and TAK02, Discord #suggestions; reworked after the
  owner's feedback 2026-12-18: the flat shape read as a blob on the building). Own units hidden behind something show
  through it as a thin outline in the house colour (brightened a little, 90 % opaque) with a faint fill inside
  (~15 %). In the in-game options too (3D: the last row of the Graphics tab, with Bold selection).
  2D (`MapRenderer::drawUnitSilhouettes`): an own unit of the sorted list that a later building's art box overlaps is
  painted again - whole, its sprite / sheet tile only (`silPaint_`: no shadow layer, glow or flash) - into a view-sized
  target whose colour is then set to white with its alpha kept (`silUnits_`); a second target (`silEdge_`) gets eight
  copies of it moved t px (t = 1.5 x zoom, 1..4) minus the figures themselves (the ring) plus a faint copy (the fill),
  then its alpha is multiplied by the boxes' mask, and it is drawn over the picture with the house colour as its
  colour mod. All passes are clipped to the boxes' bounds. 3D (`ModelRenderer::setSilhouettes`, shader
  `silhouette_fs` in MSL + HLSL): own ground units within two cells of a building are drawn after every other model;
  first a pass of their meshes moved 12 px towards the eye with depth test GREATER and no depth write paints where
  something nearer hides them, then they are drawn as usual over it (the nudge keeps a hull sunk a little into the
  relief from getting a rim). The shader draws the outline where the surface turns away from the eye: a band about
  1.5 px wide at 800 render lines (the screen derivative of n.v) plus faces seen nearly edge-on, drops the faces
  turned away (no pile-up of hidden layers) and keeps a 12 % fill elsewhere.
- **Bold selection** (`boldSelection`, on; CTLN7, Discord): corner arms 2 px+ thick and a little longer, each with a
  dark 1 px outline (as the building brackets), the health bars 4 px high in a dark frame; 3D: the ring gets a dark
  ring just outside and a second coloured one inside. Off = the thin marks of 0.0.6.
- **Infantry halo** (`infantryHalo`, on; Module, Discord): a soft ring of the house colour on the ground under every
  visible soldier (2D: a generated 64 x 64 ring texture under every object; 3D: two ring decals).
- **Sandworm health bar** (`wormHealthBar`, off; MrChaser and strategyfun): the worm's bar over the wormsign on a
  visible cell, with a mark at half (below it a wandering worm dives and sleeps; re/notes/crates-worms.md).
- **Unit names** (`unitNames`, on; DaveKing12345, GitHub #96): the name of the unit under the pointer as a tooltip, as
  buildings have (`Session` hover tooltip; not for cloaked enemies or shrouded cells). `D2K_HOVER_AT=X,Y` puts the
  pointer there for screenshots.
- **Model version** (`modelVersion`, Latest; owner, and TAK02 / Nixon on Discord for the low-poly soldiers): Previous
  (lighter) draws the models 0.0.7 replaced from the optional pack `models-previous` (the 0.0.5 soldiers, the 0.0.6
  Reimagined factories / repair pad / Atreides vehicles), in 3D and in the Enhanced 2D live models; changing it reloads
  the models. Without the pack the row says so and nothing changes. It replaces the 0.0.7 test switch "Low-poly
  soldiers" (`lowPolySoldiers=on` reads as Previous). docs/3d-models.md "Previous models".
- **Soft map edge** (`softMapEdge`, on; Nixon, Discord: the PS1 version's vignette). The outermost 1.5 cells of the
  map fade to black (2D: four mitred vertex-coloured strips over the objects, under the bars and the shroud; 3D: six
  bands of ground decals, only without the world beyond the map). What was there before: the soft / sandstorm shroud
  only blurs the edge between explored and unexplored cells, the explored map still ended at a hard line, and in 2D the
  camera stops at the map's edge (the screen edge is the map edge).

### Decoration props (0.0.7)

Option **Decoration props** (Settings `decorProps`, default on): the wrecks, bones and ruins painted into the original
tiles are drawn as the sprites of our own props (`models/props/<id>.png` of an art pack) over clean ground, before every
object; the Designed (faithful) bake puts no boulder field on their cells. A prop without a sprite keeps its tiles.
Render only. docs/decoration-props.md.

## Lighting: time of day and Modern lighting (`render/lighting.*`, `render/scene_lights.*`, `render/bloom.*`)

Enhanced 2D and 3D (Original graphics never: byte-identical). Two settings, Options → Graphics → Custom →
**Lighting** (one row: "Time of day" | "Lighting") and the in-game options (Enhanced / 3D):

- **Time of day**: Day / Dawn / Dusk / Night / Cycle (the Enhanced / 3D presets' default since 2026-11-13, owner).
- **Lighting**: Classic (the old light; only the time of day changes it) / Modern (the daylight look: warm
  directional sun against a cooler sky = more lit / shade contrast, a slightly richer colour, bloom on
  highlights, a stronger sun highlight on 3D metal, faint lamps).

The Enhanced and 3D presets set Day + Modern; the struct defaults are Day + Classic, so one-frame /
screenshot runs look exactly as before unless they pass `--time-of-day day|dawn|dusk|night|cycle` /
`--lighting classic|modern`. Classic + Day is the identity (`SceneLight::identity`): nothing below runs
(measured against the commit before: Original byte-identical, Enhanced / 3D at most 2 pixels off by one level -
float rounding of the rewritten light term). Render only: no simulation state, vision or shroud changes;
everything is a function of the settings and the game clock, so screenshots and recordings stay reproducible.

### The light (`render::SceneLight`, `sceneLight()`)
Per time of day: the sun's azimuth turn and elevation factor against the view's own base sun (3D tiles /
Designed: north-west 40°; Faithful: west-south-west 48°; never below 20°, so the 2D bake's caster margins and
the 3D shadow-map fit stay valid), the sun (diffuse) and sky (ambient) colours as multipliers of the old light,
a saturation (night: towards grey, then the moonlight tints it - otherwise orange rock stays orange under a
blue light), the haze tint (3D), the lamp strength, bloom strength / threshold and the 3D specular factor:

| time | sun turn / elevation | sun colour | sky colour | saturation | lamps | bloom (Modern) |
|---|---|---|---|---|---|---|
| Day, Classic | - | 1 | 1 | 1 | 0 | 0 |
| Day, Modern | - | 1.20 1.05 0.84 | 0.86 0.90 1.00 | 1.06 | 0.12 | 0.4 (threshold 0.84) |
| Dawn | -40°, x0.62 | 1.06 0.92 0.90 (peach-pink) | 0.76 0.76 0.94 (lilac) | 0.72 | 0.55 | 0.55 (0.72) |
| Dusk | +28°, x0.6 | 1.04 0.78 0.50 (red-gold) | 0.48 0.48 0.64 | 0.78 | 0.8 | 0.55 (0.72) |
| Night | +12°, x1.1 (moon) | 0.28 0.37 0.58 | 0.25 0.31 0.48 | 0.55 | 1 | 0.75 (0.6) |

The turns stay near the base sun on purpose: the original tiles (and the Faithful relief painted after them)
and the sprites' drawn shadows are lit from one side, so a dawn sun from the east would contradict them.
**Cycle** loops Day (40 % of the cycle) → Dusk → Night (26 %) → Dawn → Day over 5400 game seconds (ticks / 20): 30 minutes at GameSpeed 100 (owner 2026-11-13), 90 minutes at the default GameSpeed. The cycle carries over between games (owner 2026-11-13): when a played game ends, its clock is kept in settings.ini `cyclePhase` and the next game starts there (previews and one-frame runs start at day and never write it)
(effect seconds = game ticks / 20, so it pauses with the game and is reproducible; smoothstep between the keys;
`D2K_CYCLE_SECONDS` sets the length, e.g. for a recording). `SceneLight::grade(ambient, diffuse, sunY)` is the
colour flat sunlit ground gets relative to the old light - the 2D grade and the 3D billboards' tint.
iPad lite profile (`deviceProfile=lite`): the colours only, no bloom, no lamps (`applyLiteProfile` also sets
Lighting Classic).

### 3D
The point-light block (`render3d/lights.hpp`, fragment uniform buffer 1 of every lit shader) got a head:
`sunColor`, `ambColor`, `spriteTint` and `info.y` = specular factor, `info.z` = saturation. Every lit shader
(terrain_fs, terrain2_fs, terrain3_fs, rock_fs, model_fs, sprite_fs; MSL + the HLSL twin, SPIR-V regenerated)
computes `satur(albedo) * (ambient * ambColor + diffuse * N.L * shadow * sunColor) + albedo * pointLights`
(`sunAmb`, `satur` in `lights_msl.hpp` / the top of `shaders.hlsl`); billboards take `spriteTint`; glTF
highlights x `info.y` x `sunColor`. The renderer turns its sun (`Renderer3D::baseSun_` → `sun_`) every frame, so
the shadow map follows the time of day (Cycle: the sun moves); the baked per-vertex visibility (shadow map off)
keeps the base sun. Haze colour x `fog`. glTF materials that are emissive but not light sources (the infantry's
flat-shaded `fx_*` skin / cloth) now follow the light (`lit` 0.35 in `model_gltf.cpp`: tinted like a billboard);
a material whose name contains GLOW / LIGHT / LAMP / FLASH keeps glowing at night (devastator `GLOW`,
thumper `fx_lamp`, muzzle `FLASH`).

**Moonlit silver** (`moonSilver`, lights_msl.hpp / shaders.hlsl; owner 2026-11-26: "why is it blue?" - open pale sand
revealed at night read as a glowing lilac sheet): the night grade multiplies a desaturated albedo by a moon about twice
as blue as red, so the brightest, palest ground got the most blue (and a display saturation boost made it lilac). The
ground shaders (terrain_fs, terrain2_fs, terrain3_fs, rock_fs, clutter_fs) now take the part of the lit colour that
points along the moon's blue out with brightness: up to 85 % of it, smoothstep of the luminance 0.02 .. 0.14. Only that
direction (warm colours - spice, lamps, fires - keep theirs), luminance kept; the strength follows the sun colour itself
((b - r) / luma over 0.2 .. 0.7: night 1; day, dawn, dusk 0 - byte-identical; Cycle blends). Darks keep the full blue.
Enhanced 2D had no lilac (its grade is one multiply over the picture; the Faithful bake runs under light / grade, which
is neutral).

Point lights may be **spot lights** now: `spot` = beam direction + cos of the half angle (w < -1: a point
light); the beam fades over the outer 45 % of its cone. `buildPointLights` (2026-11-14: clustered, no small cap):
all visible effect lights and lamps; past the budget by priority x intensity x screen coverage across the whole
view (effects first), lamps fading in / out over 0.3 s when the budget takes / drops them. Headlight cones are spot lights from the lamp tilted to reach the ground half
way along the beam; pools are point lights above their point. The lamps' flares are additive billboards pulled
14 px towards the eye (so a model's own surface does not hide them).

### 2D
- **Terrain**: the Designed / Faithful bake (`TerrainBaker::setLight`) is baked under the turned suns (relief,
  shadow and detail sun) with the sun / sky colours **divided by the 2D grade** (the bake's own ambient 0.46 /
  diffuse 0.78), so flat sunlit ground bakes at its own colour; a change re-bakes every chunk at once (A5V1
  ~0.3-0.6 s, like the first build) and drops the detail tiles. Cycle bakes the Day light once and lets the grade
  follow the clock (no re-bake every minute). Original / upscaled tiles have no bake: the grade alone.
- **Grade**: `MapRenderer` multiplies everything drawn up to the projectiles (terrain, buildings, units,
  flyers) by the grade (`SDL_BLENDMODE_MOD` rect, `lightingGrade`); the Modern effects' alpha particles (smoke,
  dust) drawn after it get the same factor (`Effects::setGrade`); their light / additive particles keep glowing.
- **Lamps** (below) are drawn next with the Light blend `dst * (1 + c)`; since dst was darkened by the grade, a
  lamp's c is divided by the grade (`SceneLights::setGrade`) - it lights the ground's own colour, as in 3D - in up
  to three passes of at most x2 (vertex colours stop at 1). Then the flares (additive), then the effects.
- **Bloom**: with Modern lighting the battlefield up to the lights is drawn into an offscreen copy of the view
  (as the sonic haze does; the haze nests inside), copied back and its bloom added.

### Sun-following sprite shadows (`render::spriteShadowWarp`, `MapRenderer::drawShadowWarped`)
With Modern lighting the sprites' drawn shadows turn and stretch with the sun like the baked terrain shadows
(owner 2026-11-13). Every unit / building shadow is a separate layer already - the art pack's `.shadow.png`
or the original frame's index-1 pixels - so this works for the redesigned art and the original sprites alike
(body, unit turrets / barrels, building turrets, overlay frames, the base frames and the Modern build-up).
- **Geometry**: the art's shadows point south-east (sun north-west, 40°; measured on the redesign pack: median
  bearing ~144°, close enough). The object gives its ground contact - units: the unit position, a box of ±2.5 px
  (infantry) / ±7 px (vehicles); buildings: the bounding box of the solid cells (`tilesOccupiedSolid`; the apron
  cells receive the shadow), 4 px inside. A shadow point that lies `s` beyond that box along the art's direction
  `d0` (the slab entry going back along `d0`; 0 on / under the box, so the shadow stays attached) is moved to
  `p - s d0 + s k d`: `d` = the sun's shadow direction (`d0` turned by `SceneLight::dAz`), `k` = cot(el) / cot(el0)
  (el = el0 x `elK`, never below 20°): a skew / stretch around the object. Frames rendered from 3D models (own
  hotspot, `Sprite::rendered3d`) were lit by a 58° sun (tools/render_sprites), so they use el0 = 58° (`kPack`;
  dawn x2.2, dusk x2.3, night x0.85); original art 40° (dawn x1.8, dusk x1.9, night x0.87).
- **Darkness**: the mask is drawn as a 12 x 12 grid (`SDL_RenderGeometry`) with the blend
  `dst x lerp(1, mask, a)` (src = DST_COLOR, dst = ONE_MINUS_SRC_ALPHA, vertex colour = a): `a` = the 2D bake's
  shade loss (ambient 0.46 / diffuse 0.78 under this light) against Day's, at most 1, times a fade of up to a
  quarter for long shadows (k 1 → 2).
- **Units from 3D-rendered frames cast their silhouette** (`MapRenderer::drawSilhouetteShadow`, owner 2026-11-14:
  "not correct shadows" - a thin dark slanted strip beside a tank at dusk): the pack's `.shadow.png` holds only
  the rim of the 58-degree sun's shadow that sticks out from under the model, which turned / stretched became a
  streak. Instead the body frame's alpha (and the turret's, on the body's ground) is taken as the unit seen from
  45 degrees - its footprint swept up by its height: rows above the lowest opaque row are squeezed towards it by
  1 - beta (beta = the height's share of the screen rise: vehicles 0.42, infantry 0.8), then the footprint is
  stretched along the shadow direction by the cast length (beta x rise x cot 58 x kPack) - the sweep of the
  footprint, i.e. a box's shadow. Darkness: alpha x 0.5 x strength (`dst x (1 - a)`), drawn before the body and
  turret (no turret shadow on the hull), without the vehicle-motion shear. `SpriteShadowWarp::silhouette` fades
  it in away from Day (|dAz| / 15 degrees, |kPack - 1| / 0.3) while the pack's own shadow fades out, so the Cycle
  has no pop; at Day the pack's shadow is drawn as before. Original-art frames keep the warp above (buildings of
  3D-rendered frames did too until 2026-11-26: "One shadow model" below).
- **Vehicles: the footprint swept, not stretched** (`MapRenderer::sweepSilhouette`, owner 2026-11-25: "the tank looks
  like floating in the air, the harvester the same"). The stretch above keeps only the sun side of the footprint's
  bounding box in place and moves everything else by up to v, so whatever does not touch that side - the
  harvester's wheel balls, the near corner of a turned hull - left its own shadow behind, with lit sand in between.
  Vehicles now draw the squeezed footprint at every step t v (t = 0..1, steps of <= 1.5 screen px, at most 64): the
  union of the slices' shadows, which always contains the footprint, so the shadow starts under the tracks / wheels.
  The copies go into one view-size mask (`silMask_`, alpha max-blended, cleared per frame) in a pre-pass over the
  sorted list's vehicles (`SilMode::Collect`; FrameProbe "unitShadows"), which darkens the view once
  (`dst x (1 - coverage x 0.5 x strength x silhouette)`) right before the sorted list; overlapping shadows of
  neighbours no longer add up. Units' shadows thus never darken a building or unit of the list (before, a shadow
  drawn just before its unit could fall on one drawn earlier). (Infantry kept the stretch until 2026-11-26, see
  below.) With a render scale != 1 (no mask) units fall back to the stretch and buildings to the warp
  (`SilMode::Direct`).
- **One shadow model for buildings, vehicles and infantry** (owner 2026-11-26: "shadows still feel off,
  especially at night; I don't see shadows from buildings"). What was wrong: (1) buildings kept the warp of the
  pack's `.shadow.png`, which for a 3D-rendered frame is only the rim of the 58-degree sun's shadow beside the
  model - turned and stretched it stayed a sliver, so at dawn / dusk / night the buildings seemed to cast nothing
  while the units did; (2) infantry kept the stretch: the figure squeezed to its "footprint" (a band a fifth of its
  height, as wide as arms and gun) and pulled along the cast, anchored at the footprint's sun side instead of the
  feet - a thin faint streak under a low sun, a blob beside the soldier at night; (3) the silhouettes fell from a
  fixed north-west sun (south-east at Day), whatever the view's own sun - with the faithful bake (lit from the
  west-south-west, as 3D Reimagined is) up to 100 degrees off the cliffs' shadows. Now, away from Day, everything
  of the sorted list that is drawn from 3D-rendered frames goes into the one mask of the vehicles' sweep:
  - **Direction** (`SpriteShadowWarp::sx / sy`): the view's own sun - `MapRenderer::shadowBaseBearing`, set by the
    session from the bake's base sun (faithful: shadows to the north-east, bearing 58; Designed / no bake:
    south-east, 135) - turned by the time of day's `dAz` like the baked terrain and the 3D shadow map; never
    further north than north-east (45: a shadow falling straight north lies hidden behind its caster; the
    faithful Dawn would be 18). Faithful: Dawn 45, Day 58, Dusk 86, Night 70 - as 3D Reimagined (52 + dAz).
  - **Length** (`cast`): height on the screen x cot 58 x `kPack` = x 0.62 at Day, 1.37 Dawn, 1.44 Dusk (the cap:
    `kPack` <= 2.4), 0.49 Night - shorter than 3D's real cot(el) on purpose (no streaks), the same for all.
  - **Vehicles**: the sweep above. **Buildings** (`sweepBuildingSilhouette`, from `drawBuilding` in the
    pre-pass): the same sweep with the base followed column by column - the art stands turned in its cells, so
    its lower outline is a V, and squeezing all rows to one bottom line would push the footprint out in front
    of the walls. `Sprite::baseLine` (25 samples across the frame, the 30th percentile of the opaque columns'
    bottoms around each, built with the opaque bounds) is each strip's ground line; rows above it are squeezed
    by rho = 0.6 x the solid cells' depth / the frame's rise (the footprint's share; the height's share beta =
    1 - rho, 0.25 .. 0.7), the height x `cast` is the sweep, in steps of 2 - 4 px. Rising / sold (Modern
    build-up) and collapsing buildings cast by what stands (`buildupReveal`, 1 - sink). The pack's own shadow
    layer fades by the silhouette's share, as the units' does. Base-only arts (star port, repair pad: drawn
    under the units, before the mask), walls and original-art frames keep the warp.
  - **Infantry** (`projectSilhouette`): the figure laid on the ground from the feet - a frame point `hgt` above
    the feet goes to feet + hgt x 0.8 x `cast` x d, the frame's width turned across d (x 0.9), over the lowest
    third of the figure still the frame's own, so both feet stand on their shadow. A fallen soldier (a frame
    wider than 4/3 of its height) gets the sweep.
  - **Darkness and softness**: every copy is as dark as `castFade` of its way (1 at the base .. 0.7 at the far
    end, alpha max-blended), the mask is blurred (13 taps into a half-size copy, radius `soft` = 0.35 world px +
    0.8 for a low sun + 0.5 under the moon, x zoom; the taps multiply their share of the darkness, the copy
    multiplies the view) and takes `dark` = 0.6 x the terrain's lit / shade ratio of the time of day (Dusk
    0.57, Dawn 0.50) x 0.7 under the moon (Night 0.42; "moon" = the sun colour's luminance below the dusk's).
  - **Cycle around the night** (`SceneLight::shadowOwn / shadowDAz / shadowElK / shadowK`): between Dusk and
    Night (and Night and Dawn) the first key's shadows fade out where they are (no shadow at the middle), then
    the second key's fade in - not one shadow that shrinks and turns from the sun's into the moon's. The 3D
    shadow map keeps following `dAz` / `elK`.
  - Cost (Debug build, the preview scene at dusk, 1728 x 1117): the pre-pass 1.1 ms a frame (1.7 ms before, for
    the vehicles alone - the copies are now written straight into the vertex arrays, objects outside the view
    are skipped) + 14 textured quads for the blur and the composite.
  - Left as it was: Day (the pack's own shadows: buildings fall east-north-east, units east-south-east, as
    rendered), the Cycle's terrain bake (the Day light: its cliffs' shadows do not turn with the clock),
    vehicle hulks and flyers. `D2K_SHADOW_NOBLUR=1` composites the mask unblurred.
- Check scene: `D2K_FACING_DEMO="ATREIDES COMBAT TANK,TRIKE,..."` puts one row per unit type, the 8 body
  facings 3 tiles apart, from `--at` - 10 / - 3 (e.g. H5V1 `--at 22 38 --reveal`).
- Day (dAz 0, elK 1), Classic lighting and Original graphics: inactive, the old `SDL_BLENDMODE_MOD` blit
  (pixel-identical). Not warped: flyers' ground silhouettes and the collapse of destroyed buildings.
- Checks: `D2K_NO_SHADOW_WARP=1` draws the shadows as before; `D2K_PREVIEW_SCENE=1` puts the Graphics previews'
  scene (base, tanks, infantry) on the `--map` of a one-frame run.

### Lamps (`render::SceneLights`)
Rebuilt every frame from the World (read only) for the view + 160 px; lamps on fully shrouded cells, of cloaked
or fading units and of dying buildings are left out; buildings of a side below 100 % power are dimmed and
flicker. Strength = `SceneLight::lamps` (the visible lamps themselves at least 0.2 - 0.4 of it, so tail lights and
beacons show faintly by day with Modern lighting). Blinking uses the effect clock and a per-object phase.
- **Vehicles** (by template: small = trike / quad / raider, big = harvester / MCV / devastator, else medium; the
  Modern effects' eased facing when available): a warm headlight cone ahead (64 - 92 px, ±24°) + two headlamps,
  two small red tail lights (no pool, no light on the ground); harvester / MCV: an amber rotating beacon on the roof; a harvesting
  harvester: amber work lamps on both sides. These offsets were measured on the original sprites.
- **Work lamps hold** (owner 2026-11-28, "harvester flickering is not fixed", recording owner-2104: E8, two harvesters at the
  storm edge; the amber work lamps and their orange pool blinked on one frame in three): the game's Harvesting state is not
  steady while a harvester works. `World::updateHarvesting` sends it to MovingToHarvest when a better spice cell is
  near but blocked by another harvester, and `updateMovingToHarvest` sends it back at once: state 12 / 11 alternates every
  tick (the original's logic, simulation untouched). The lamps were lit by the raw state. Now `render/work_lamp.hpp`
  (`WorkLampHold`, pure, tested by game_test `testWorkLampHold`) holds them 0.6 s, fades them out over 0.5 s and rises
  over 0.25 s; 2D and 3D share it through `SceneLights`. The units themselves were never skipped: own units draw
  regardless of the shroud; no on / off threshold in the shroud or the sandstorm layer was involved. Repro: three or
  more harvesters sent to the same cells (`D2K_VFX_DEMO=harvest` with a row of harvesters, night, sandstorm, 60 fps):
  ~22 / 100 jumps of the local light every third frame before, none after.
- **Redesigned vehicles and flyers** (the owner: "what is the floating light over the harvester?"): a unit type drawn
  from a redesigned art - a 3D model (`ModelHook::hasUnitModel`) or pack frames with their own hotspot - gets only the
  lamps its model carries as anchors (`SceneLights::addModelUnit`): `fx_light_head*` (white lamp + the headlight cone
  from their middle), `fx_light_tail*` (small red points), `fx_light_beacon*` (rotating amber), `fx_light_work*` (amber, lit
  while harvesting, the pool thrown ahead), flyers `fx_light_port*` / `_starboard*` / `_strobe*`; flares pulled only 3 px.
  No anchors: no lamps. 3D takes the model's anchors through its placement; 2D (`PackAnchors::unitAnchors`) projects
  the pack's models.ini anchors as render_pack renders them (turned by the eased facing, orthographic 45 degrees) from the
  unit position + `anchor2d_dy` (where the rendered frames draw the model origin: render_pack's vertical centroid
  alignment, e.g. harvester 6.5 px, MCV 5; flyers add their flight height). Original-art units keep the old offsets.
  `D2K_VFX_DEMO=mcv --vfx-demo --at 6 12` (H5V1): three MCVs - one driving, one deploying at tick 120, one standing.
- **Headlight beams in 2D** (owner 2026-11-14, a tank at dusk with "orange cones" at both ends): the glow at the
  rear was the tail lights' red pool on orange ground - gone, tail lights are only small red flares now. A beam
  multiplies the ground less (x 0.7) and adds a faint veil of its own warm white (ADD, 0.16, not divided by the
  grade): white light on orange sand clipped to orange (red saturates first), the veil keeps it warm white.
  Beams point along the eased body facing; every redesigned vehicle's `fx_light_head*` anchors lie at its front
  (`D2K_FACING_DEMO`, below).
  Soft beams (2026-11-27, Modern effects; `SceneLights::setSoftBeams`, docs/3d-mode.md "Headlight beams"): a cool
  white beam (`0xC6D8FF`) from the lamps (its apex lifted half the lamp height on screen), 1.5 x the spread wide, with
  no rim - a bell over the angle and `1 / (1 + d²/0.3)` over the distance (`coneSoftTex_`) - and a stronger ADD
  veil (0.36) that reads as the beam's light in the dusty air. Only with the setting Headlights: Natural (default
  Warm = the warm cones above; docs/3d-mode.md "Headlight beams").
- **Flyers** (carryall, ornithopter, frigate): red port / green starboard lights, a white tail strobe.
- **Buildings** (per kind from the special behaviour / building group; points on the footprint): construction
  yard and factories - a floodlight pool on the apron in front, lamps on the door posts, a red beacon; refinery -
  an orange processing glow (slow pulse), beacon, amber lamp; barracks / palace - a lit door, windows (palace:
  two beacons); starport - landing lights running round the pad + a dim glow; outpost - a blinking red radar
  beacon, a green lamp; research centre - a cyan glow; repair pad - four blinking green corner lights; silo -
  an amber lamp; wind trap - a cool cyan glow; turrets - a slow red lamp. Walls / concrete: none.
- **3D models with anchors**: a building model's `fx_light*` anchors (docs/3d-models.md "Anchors"; e.g. the
  redesign's barracks, construction yards, high-tech factories) become warm lamps with a pool each instead of
  the per-type door / window points.
- **Redesigned buildings** (2026-11, the owner's "lights floating in the air"): the per-type points above were
  measured on the original sprites. The redesigned art is laid out differently (3D models shrunk / moved onto their
  cells, other roof heights, aprons in front), so the door-post / window flares and beacons hung in the air or on
  the empty ground beside the new buildings, and the 14 px pull towards the eye of the 3D flares made it worse. A
  building type drawn from a redesigned art - a 3D model (`ModelHook::hasBuildingModel`) or an art-pack frame
  rendered from one (its own hotspot in `hotspots.txt`) - gets none of them (`SceneLights::update(...,
  redesigned)`, filled by `Session::prepareLighting`): its visible lights are its own emissive surfaces
  ("Emission" below) and `fx_light*` anchors (a small halo pulled only 3 px, `Flare::pull`); the only extra light
  is one soft pool from inside the footprint that follows the glow (wind trap cyan, larger; refinery orange;
  research centre cyan; others warm and faint; none for silos / turrets). The original sprites keep the old points.
- **Star port landing lights** (the owner: "the starport had lights when the frigate arrives"): the original's
  primary star port runs its one-shot building animation while the CHOAM frigate carries its cargo in
  (re/notes/starport.md "Flight"); the 2D pack's overlay frames are those landing lights (the check pack driver's
  "dots"), and now also their own glow layers (`render_glow.py --overlay-lights`, the repair pad's guide lights too;
  `MapRenderer` queues the overlay frame's glow like the main frame's). The redesigned star port models have
  `fx_landing_N` anchors (the pack's models.ini: the lamp sockets in the pit, Atreides / Harkonnen 8, Ordos 7, the
  smuggler's 7 on its pad). `SceneLights` lights them from the **frigate**, not from the building animation
  (`render::starportLanding`): while a frigate of the side carries a delivery to the primary star port (flag 0x100,
  not leaving), the first lamp is on, one more each step of its last 14 tiles (the newest pulsing), and all of them
  blink while it is over the pad (descending, unloading); green, every third amber, the last red, plus a faint
  green pool. So the smuggler star port, whose template has no animation (flags 0x700, no HAS_ANIMATION), lights
  too. 3D: every redesigned star port; 2D Enhanced (`PackAnchors` projects `fx_landing*` like `fx_weld*`): the star
  ports without an overlay animation (the smuggler's; the house star ports keep their pack overlay frames).
  Check: `D2K_VFX_DEMO=exits D2K_VFX_DEMO_HOUSE=SMUGGLER D2K_VFX_DEMO_DX=12 --vfx-demo --at 40 40 --record-fps 10`
  (H5V1; the demo buys a delivery every 120 ticks and lets it come 40 ticks later instead of 1500: the lamps come on
  from about frame 100, all blink from about 185).
- **Flyers cover the lights below** (owner 2026-11-25: "at night some lights from the starport go through the
  frigate that is landing there"). 2D adds the emission layers (`glows_`) and the lamps (`SceneLights::draw2D`)
  over the finished, graded picture - flyers included - so the star port's glow layers, pools and lamp flares lit
  the frigate's hull. Now the flyers queue their own glows apart (`airGlows_`), lamps of flying / carried units
  are tagged `Lamp::air` / `Flare::air`, and where a ground light's screen rect meets a flyer's sprite the flyer
  body is drawn again after the ground's glows and lamps (`MapRenderer::flyerRedraw_`: no shadow, colour x the
  time of day's grade = what the grade fill gave it), then the flyers' own glows and lamps. Without a flyer over
  a light the order and the pixels are as before. `D2K_FLYER_COVER_OFF=1` for A/B. 3D: depth already hides the
  lamp billboards and emission; the pad's pools (14 px up) stood above the frigate settling at 10 px and lit its
  hull, so a ground pool under a low flyer is moved down to 2 px, smoothly with the flyer's distance and height
  (`SceneLights::shadeUnderFlyers`; 2D ignores a pool's height), and a flyer's sprite card is lit as the plane it
  flies in with less wrap (`sprite_fs`, params.x 2). Check: the star port demo above (also HOUSE=ATREIDES,
  `--time-of-day night`); T7 `0.0.4/starport-turret/starport_frigate_*`.

### Emission (glowing surfaces: lamps, energy cores, lit windows)
The owner's idea: light from inside the buildings instead of lamps beside them. The redesigned models carry glTF
emission (docs/3d-models.md "Emission"): the lamp beads, the cyan louvres / light strips (wind trap energy cores,
research centres, Ordos strips and glass orbs), red / green warning lamps, the Harkonnen red domes, the
refinery's arched windows.
- **Strength** `render::buildingGlow(world, templates, side, building, lamps, time)`: 0 without lamps (Day +
  Classic: nothing changes), `0.25 + 0.95 x SceneLight::lamps` (Day + Modern 0.36, dusk 1.0, night 1.2); off while
  building up / selling / destroyed (state 17); below half health it flickers; a side without power: off, low
  power: dim (0.22-0.44) and flickering; wind traps instead breathe with their energy (x 0.78-1.08, 2.2 s period). 3D models
  (`buildingGlow(..., dayPulse)`, owner 2026-11-13: the 2D original's wind trap visibly works by day): the wind
  trap pulses in the rhythm of the original's working animation (its `animCounter` over frames x animationSpeed
  = 30 ticks, interpolated within the tick; damaged = no animation: the 2.2 s breath), a peaked pulse p²:
  `k x (0.55 + 0.45 p²) + 0.55 x (1 - lamps) x p²` - by day 0.2 .. 0.84 (readable), at night 0.66 .. 1.2; off if
  the side has no power at all. 2D keeps the breath (its frames carry the original animation).
- **3D**: model_fs adds `hue(albedo) x emission x strength` after the light (may exceed 1: with HDR it blooms).
- **2D**: an art pack frame may have `<frame>.glow.png` (RGB emission, same size and hotspot as `<frame>.png`;
  `ArtPack::loadGlow`, `Sprite::Level::glow`, additive, mip-mapped with the frame). `MapRenderer` queues the glow of
  every building frame it draws (main and base frames) with that building's strength and adds them after the time
  of day's grade (x up to 2 in two passes), before the lamps and the bloom. By day the frames look as rendered
  (the lit surfaces are in the colour frames already), so the layer only shows with Modern lighting / at night.
  Rendered by `tools/render_sprites/render_glow.py` (below / docs/3d-models.md).

### Performance (M4 Pro, Debug, 120 Hz; 4-player skirmish `--map 4PLAY1.MAP --skirmish --skirmish-ai 3 --battle
--ticks 8000 --reveal --frames 600`, redesign pack; the machine was shared with other jobs, so +-0.3 ms is noise)

| view | Day + Classic: CPU avg / frame avg (p95) | Night + Modern: CPU avg / frame avg (p95) |
|---|---|---|
| 2D, AI base, zoom 1 (1280 x 800) | 1.36 ms / 8.49 (9.50) | 1.79 ms / 8.54 (9.25) |
| 2D, whole map, zoom 0.33 | 1.55 ms / 8.58 (9.61) | 1.86 ms / 8.52 (9.18) |
| 2D, AI base, zoom 2, Retina full (2560 x 1600) | 1.43 ms / 8.55 (9.32) | 1.64 ms / 8.50 (8.96) |
| 3D models, AI base, zoom 1 | 1.06 ms / 8.39 (8.84) | 1.22 ms / 8.35 (8.96) |
| 3D models, wide, zoom 0.4 | 1.35 ms / 8.34 (9.16) | 1.49 ms / 8.35 (9.21) |
| 3D models, wide, Retina full | 1.30 ms / 9.88 (10.64) | 1.62 ms / 11.13 (13.30) |

Everything holds the 120 Hz vsync except 3D at Retina full resolution, which already misses it at Day / Classic (GPU
bound; the night adds ~1.2 ms: 8 lamp lights + bloom). The lamp budget came from the wide 3D view: with all ~40 lamps
as lights it ran at 9.68 ms (p95 13.1); 0 / 12 lamp slots 8.34 ms (`D2K_LAMP_SLOTS`, since replaced by
`D2K_MAX_LIGHTS`). That budget is gone since the clustered light grid (docs/3d-mode.md "Dynamic lights"): every
lamp in view is lit. The 2D lamps are quads (no budget: every lamp of the view + 160 px is drawn). Lite profile: no lamps, no bloom.

## Quality: HDR rendering, tone mapping, EDR output, MSAA, anisotropy, VSync (`render/hdr.*`)

Options → Graphics → Custom → **Quality** (Enhanced / 3D; Original never reads these: a `--graphics original`
screenshot is byte-identical with any value) and Display → VSync | Frame limit. settings.ini `hdr`, `hdrOutput`,
`msaa`, `aniso`, `vsync`, `fpsLimit`. **Quality** (also first under Display with a preset) is a shortcut (`Settings::applyQuality`):

| level | HDR rendering | MSAA (3D) | anisotropy (3D) | `detail` (3D, `Settings::detailValues`) | switches it sets when the player picks it |
|---|---|---|---|---|---|
| Low (small phones, lite profile) | off | 1x | off | 35 % of the pixel budget, models 0.7, textures 512, shadow map 2048, soft ground | ambient occlusion, haze, sand drift, clutter off |
| Medium | on | 2x | 4x | 70 %, models 0.85, textures 1024, shadow map 3072, soft ground | clutter Sparse, the rest on |
| High (Enhanced / 3D presets; new players) | on | 4x | 16x | 100 %, models 1, all texels, shadow map 4096 | all on |
| Ultra (0.0.8) | on | 4x | 16x | 200 %, models 1.4, all texels, shadow map 6144 | all on |

The pixel budget is `Resolution3D::budgetMp` (3D resolution: Auto). "Soft ground": `GroundTiles::Params::soft` (docs/3d-mode.md "Ground cache").
Phones, tablets and TV boxes keep their own limits on top (models 0.7, shadow map 2048, their share of the pixels). The texture size counts
from the next game on. A preset sets the level without the switches: what the player turned off stays off. A settings.ini without
`detail` (before 0.0.8) keeps the level its three values say. High is the picture of before 0.0.8 (compared 2026-12-23).

Any other mix of the four values shows as Custom. The values are not part of the preset match (like Display). The struct defaults
(one-frame / screenshot runs) are no HDR, 4x MSAA, 16x anisotropy: screenshots stay as before (Enhanced
identical, 3D at most one level off on 1 pixel in 60000 - the designed terrain had a fixed 8x before).
A settings.ini from before that names the Enhanced / 3D preset gets High and the EDR output.

### HDR rendering + tone map (`render::Hdr`, `tonemap_fs`)
With Modern lighting the battlefield is already drawn into an offscreen copy for the bloom (2D) / resolved into
its own texture (3D). HDR rendering makes that copy half float (`Hdr::createTarget`: RGBA64_FLOAT with the
**sRGB colourspace**, so SDL passes its values through raw - a float texture with the default linear colourspace
would be converted). Light blends (`dst * (1 + c)`), additive glows, lamps and the 3D point lights / emissive
materials keep values above 1. 3D: `Renderer3D::Quality::hdr` picks R16G16B16A16_FLOAT for the colour target (+ its
MSAA texture), wrapped the same way. Then:
1. `Bloom::compute` (steps 1-3 of `apply`, unchanged maths) blurs the unclamped picture;
2. `Hdr::compose` draws the scene with a custom fragment shader of SDL's GPU renderer (`SDL_CreateGPURenderState`;
   `tonemap_fs`, MSL in `shaders_msl.hpp` + HLSL twin in `shaders.hlsl` → SPIR-V; slot 0 = the scene, slot 1 = the
   bloom): `scene + srgbEncode(bloom) * strength` (the 8-bit path adds the bloom that way: SDL encodes the linear
   bloom texture) → linear light → exposure (1; `D2K_EXPOSURE` for tests) → a **hue-preserving filmic shoulder**:
   identity up to the knee - 0.8 linear with EDR output (sRGB ~0.91, so sunlit sand is untouched), **0.6 on an SDR
   output** (sRGB ~0.80; see "SDR output" below) - then `knee + room * (1 - exp(-(m - knee) / room))`
   on the largest channel, approaching the peak (1 = SDR white); pixels hotter than the peak drift towards white
   (fire cores, flashes) - towards the same shoulder applied per channel, so the brightest channel saturates first
   and the others catch up (orange → yellow → white; drifting towards the grey max passed fire through salmon
   pink) → sRGB.
Classic lighting in a float 3D scene: no shoulder, clamped at 1 (the old picture). Without the GPU renderer
`Hdr::available()` is false and everything stays 8-bit. The sonic haze / lens post pass samples the float scene
raw (clamped).

### EDR / HDR display output
SDL's own HDR route (`SDL_PROP_RENDERER_CREATE_OUTPUT_COLORSPACE_NUMBER` = SRGB_LINEAR, supported by the GPU
renderer) was tried and rejected: the renderer then blends **everything** in linear light (also into 8-bit
targets) - shadows got lighter, the night grade weaker, lamps duller; the whole UI changed. Instead the renderer
stays an sRGB one and:
- `App::initVideo` (only when `hdrOutput` and the game starts in Enhanced / 3D, desktop): the window is created one
  pixel short and windowed, `SDL_SetGPUSwapchainParameters(..., HDR_EXTENDED_LINEAR, present mode)` switches the
  swapchain to half-float linear, then the window gets its real size / fullscreen - the GPU renderer re-creates its
  backbuffer in the swapchain's format when the swapchain size changes (SDL_render_gpu.c `GPU_RenderPresent`). After
  the third present the backbuffer format is read back; if it is not float the swapchain goes back to SDR (logged).
  `applySync` re-applies the composition (SDL_SetRenderVSync re-sets the swapchain with SDR).
- every frame is drawn into a half-float sRGB-colourspace **canvas** (`App::beginFrame`; `render::screenTarget()`
  replaces `nullptr` for code that returns to the screen, e.g. the Original frame), so every blend is exactly the
  SDR one; `App::presentFrame` draws the canvas into the backbuffer with `tonemap_fs` as a plain sRGB → linear
  decode (no clamp), then presents.
- the tone map's peak becomes the display headroom (`SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT`, refreshed on
  `SDL_EVENT_WINDOW_HDR_STATE_CHANGED`), capped at 4x; it writes extended sRGB-coded values above 1. The UI stays at
  SDR white. A screenshot reads the canvas and clips at 1 (an EDR screenshot equals the SDR one except ~700
  highlight pixels). MacBook Pro XDR: "display headroom 16.00x", "extended range active (half-float backbuffer)".
  Windows HDR: the same SDL calls, not tested yet. The row reads "Restart to apply" until the next start.
- only on a display that can show EDR (macOS: `NSScreen.maximumPotentialExtendedDynamicRangeColorComponentValue`
  > 1, `platform/mac_display.mm`): an SDR monitor (LG UltraWide: 1.00) keeps the 8-bit SDR swapchain. Moving the
  window between displays switches (`App::retargetHdr`; to EDR only windowed - a one-frame 1 px resize re-creates
  the backbuffer). `D2K_EDR=force|off` overrides. The 10th present logs the CAMetalLayer (SDL_gpu: 3 drawables,
  display sync on with VSync, frames in flight 1 - the GPU renderer's choice). Measured on the LG at 100 Hz
  (4800x2000 px, idle battle, 15 s): float vs SDR swapchain p50 10.0 / p99 10.5-11.8 ms either way, WindowServer
  36-42 % either way (BetterDisplay alone keeps it at ~55 % with the game closed).

### SDR output and the display adjustments (`DisplayAdjust`, Options → Display)
Owner (2026-11-14): on the LG (an SDR monitor, the SDR swapchain) the picture felt too contrasty. Checked:
- **Colour management**: the SDR CAMetalLayer is tagged `kCGColorSpaceSRGB` (logged with the swapchain line at the
  10th present: "colour space ..."), the EDR one extended linear sRGB - both colour matched by macOS, so the SDR
  frame is not shown raw on the monitor's gamut / curve. Gamma: the renderer is an sRGB one; the tone map decodes /
  encodes the exact sRGB curve; nothing in between is linear-vs-gamma confused.
- **Blacks**: below the knee the tone map is the identity; no toe, no black crush in the pipeline (the near-black
  pixels of a frame are the shroud, the vignette and the night grade).
- **Highlights**: this was the difference. With EDR the shoulder rolls off from 0.8 to the headroom (up to 4x);
  on SDR it went from 0.8 to 1.0 - everything hotter (headlight cones, lamps, bloom, flashes, fire) was squeezed
  into the top 10 % of the sRGB range: hard, blown highlights next to the dark night / dusk grade. Now the SDR knee
  is 0.6 linear (`Hdr::sdrKnee_`, `D2K_SDR_KNEE` for tests): a softer roll-off that keeps their gradation. The
  per-channel drift towards white (the fire fix) is unchanged. The night / dusk grades and the bloom are display
  independent (no EDR tuning). Cost to Day: the brightest sunlit sand (0.8 linear) goes from sRGB 0.906 to 0.89;
  most of the picture (below 0.6 linear) is unchanged. EDR output: unchanged. Graphics: Original: untouched.
  The shipped Graphics previews (Modern lighting + HDR) shift by that much in their brightest pixels - re-render
  them with the next preview refresh (`tools/release/render_previews.sh`; `check_previews.py` only checks the
  engine version / packs).

**Display adjustments** (Options → Graphics → Display, under every tab, and the in-game options; settings.ini
`brightness`, `contrast`, `saturation` -50..50, `gamma` 80..140 = x100; `--display B,C,G,S` for one-frame runs):
**Brightness**, **Contrast**, **Gamma** (0.80 - 1.40), **Saturation**, a "Reset picture" button and a test pattern
(12 grey steps from black - 0 / 8 / 16 / 28 should stay apart - then sand, red, green, blue). Defaults = the picture
unchanged. Render only, the last colour step of the whole frame (battlefield, panel, menus - like a game's gamma
setting), **Enhanced / 3D only**: Graphics: Original never gets it (byte-identical with any value; the row shows
"Enhanced / 3D only" instead of the pattern) - a 1998-exact picture with a gamma shift would no longer be exact.
- Where: `Hdr::presentCanvas` (`tonemap_fs` with `c.y` = on, `d` = the values). EDR output: the canvas was already
  drawn through it - the adjustments are added there (values above SDR white keep their headroom). SDR: while any
  value is not at its default the frame is drawn into the same half-float canvas (`App::beginFrame`) and resolved
  sRGB-coded into the 8-bit backbuffer; at the defaults SDR draws straight to the window as before (no extra pass,
  pixel-identical). A screenshot of an SDR frame resolves first, so it shows the adjustments.
- Maths (`displayAdjust` in shaders_msl.hpp / `tmDisplayAdjust` in shaders.hlsl): saturation around the Rec.709
  luminance in linear light (`1 + s/100`); then on the sRGB-coded value (clamped to 1; the part above 1 is added
  back): gamma `e^(100/g)`, contrast a symmetric power curve around mid grey, `p = 1 + 2k` / `1 / (1 - 2k)` with
  `k = c x 0.006` (black and white stay; lower contrast lifts the shadows and lowers the highlights), brightness
  `e + b(1 - e)` / `e(1 + b)` with `b = v / 200` (lifts towards white / scales towards black - nothing clips).
- Live preview: the whole frame changes as a slider moves - in game the battlefield behind the options, in the
  main menu the page itself, the preset preview picture and the test pattern.

### MSAA, anisotropy (3D) and the display
`Renderer3D::Quality {msaa, aniso, hdr}` is fixed per renderer (the pipelines depend on it); `Session::sync3d`
rebuilds the 3D renderer when it changes. MSAA 1 / 2 / 4 (lowered to what the device supports for the colour and
depth formats). Anisotropy goes to the tile-array sampler, the designed terrain's material sampler and the model
texture sampler. VSync: `SDL_SetRenderVSync` 1 / 0 (IMMEDIATE or MAILBOX) / adaptive (unsupported by the GPU
renderer: falls back to On, logged). Frame limit: frames are paced with `SDL_DelayPrecise` to the limit (also under
vsync when it is below the refresh rate); VSync Off without a limit runs uncapped. Checked headless: the 30 fps limit
gives 33.33 ms frames; VSync Off was accepted (IMMEDIATE) but a hidden window still ran at the 120 Hz display rate.

Cost (M-series, Debug, `--vfx-demo` at night, CPU update+render avg / p95, all at the 120 Hz vsync): Enhanced HDR
off 1.54 / 2.48 ms, on 1.76 / 3.38 ms; 3D MSAA 1x 2.03 / 2.85, 4x 2.27 / 3.00, 4x + HDR 2.23 / 3.00 ms.

## Soft shroud (`render/soft_shroud.*`, `render/shroud_field.*`)

`shroud=soft` replaces the original's tile-shaped edge pieces (DATA.R16 frames 38+, reverse-subtract,
`MapRenderer::drawShroud`) with a wide smooth fade into darkness. Render only: it reads
`Cell::shroud` and never changes the shroud rules; the minimap is untouched. Original graphics always
uses the original pieces (a `--graphics original` screenshot is byte-identical with either value).

`ShroudField` (pure, no SDL, tested by `game_test` `testShroudField`) computes the darkness mask;
`SoftShroud` owns the texture, feeds the field the cells' shroud bytes and the light sources each
frame and uploads the texel rects that changed. 3D samples the same texture (docs/3d-mode.md).

**Version 2 (0.0.4, 2026-11-25).** The first version blurred a 2-texel-per-cell mask and forced
every texel next to a fully shrouded cell to black; the owner's play test: "black transparent squares
on edges", and around a harvester "some flashlight ... also flickering". Root causes, all three
reproduced in recordings (T7 `OpenD2K-work/0.0.4/shroud-v2/`, `*_before*`):
1. *Squares.* The forced-black texels are whole 16 px texels along cell borders. Where the blurred
   gradient had not reached 0 there - at every corner of the shrouded area, and wherever the unit
   light lifted it - the cut showed as cell-sized blocks and stair-steps with a hard edge.
2. *Flashlight.* The unit light was a separate disc (`max(light, lift)`, full light to none within
   one tile) laid over the gradient and clipped by those texels; own buildings' lit art boxes showed
   as hard rectangles.
3. *Flicker.* The disc moved in 4 px steps and was sampled at the centres of 16 px texels, so its
   two-texel ramp changed in jumps every fourth frame (15 Hz at GameSpeed 100: in a recording the
   light changes in a burst every 4th frame and not at all between), and each reveal restarted
   an ease-out dissolve, a pulse per cell a slow unit entered.

- **Mask**: 4x4 texels per cell (8 px; 512x512 for a 128x128 map), black with alpha = darkness,
  stretched with linear filtering.
- **Analytic edge** instead of a blur of cells. Per texel: `D` = the exact Euclidean distance (px)
  from its centre to the nearest fully shrouded cell (low nibble 1; edge pieces 2..15 and clear cells
  are the same here: the original's ring of edge pieces is simply the first tile of the gradient).
  Exact means rounded corners: per cell row the horizontal distance to the row's nearest shrouded
  cell is kept (`rowDistances`), and a texel takes the minimum over the rows within reach
  (`distanceAt`, at most 4 rows each way, usually 1-2 thanks to the early out). The map's border is
  not shrouded (a revealed area stays lit up to the border). `D` is capped at edge + 1 tile and
  smoothed with a small separable gaussian (sigma `kSmoothPx` = 20 px, radius 6 texels): that removes
  what is left of the reveal circles' stair-steps and the creases a distance field has along the
  middle of narrow revealed strips, while a corner keeps a radius of about a tile.
- **Shaping**: `q = clamp((D - kEdgeStart) / (kEdgeTiles * 32 - kEdgeStart), 0, 1)` and
  `light = smoothstep(q)`: black up to `kEdgeStart` = 16 px from a fully shrouded cell (half a tile
  into the ring of edge pieces, as before), 16 % at 36 px, half light at about 55 px, full light
  `kEdgeTiles` = 3 tiles out (owner 2026-11-25: 2 felt too sudden, 3 picked, "I love how it looks
  now" - the profile along a straight edge and around a base matches version 1 within a few percent:
  T7 `shroud-v2/base_edge_profiles.txt`). `D2K_SHROUD_EDGE=<tiles>` overrides the width for
  comparisons (also `D2K_SHROUD_SMOOTH=<px>`).
- **Nothing hidden is revealed**: `q` is also capped by `(D - 8 px) / 16`, so every texel in or
  (8-)next to a fully shrouded cell is exactly 0 whatever the smoothing, the small openings or the
  unit light do; bilinear filtering of the stretched texture is then exactly black over the whole
  area of every fully shrouded cell (checked every frame in the test, also mid-fade and with a light
  source standing on the border). The smoothstep's zero slope at 0 means this never shows as an edge.
- **Small openings**: a clear cell with at most 4 clear cells in its 5x5 neighbourhood (the cell
  FireAt clears under a turret or trooper shooting at the player's units from the shroud,
  re/notes/shroud.md §6, which the radar does show) keeps its light: a round pool, full within
  14 px of the cell's centre (78 % at the cell's corners), none from 42 px, inside its ring of edge
  pieces (v1: a hard-edged square). **The pool stays** (`holeFloor_`, per texel the most light an opening
  gave it): the owner (2026-11-25) saw a turret that shot at him from the fog "covered in fog of war again
  ... flickering once" when he reached it. Not the game: FireAt clears the shooter's cell for good and the
  original never shrouds a cell again (re/notes/shroud.md §2, §6). The field did it: once the player's sight
  came within two cells, the opening was no longer "small" and the plain field there (fully shrouded cells a
  tile or two away) is near black - the cell snapped dark, then faded back in as the sight cleared more.
  Now a lit cell never goes darker; only a cell that becomes fully shrouded again (load / restart; capQ 0)
  loses it, so nothing hidden is shown. The field now depends on the order of the reveals (game_test feeds
  the from-scratch field the same sequence; test 3b). Check: `D2K_VFX_DEMO=turretfog D2K_VFX_DEMO_MOVER="LIGHT INF"
  D2K_VFX_DEMO_START=150 --vfx-demo --at 40 40 --record-fps 20` (H5V1; the turret fires at about frame 294,
  the infantry's sight reaches it at 324; T7 `0.0.4/starport-turret/turret_fog_*`).
- **Unit light** (the owner's first report, 2026-11-25: a harvester working at the frontier sat in
  near-black): a harvester has sight 1, so the game reveals only a plus of five cells around it and
  the fully shrouded cells start two tiles from its centre - the plain 3-tile edge leaves it at about
  a third of the light. It is now part of the same field: each light source asks for just enough,
  the factor on `q` that brings the `q` shown at its own position up to `kUnitTarget` = 0.9 (light
  0.97), at most `1 + kUnitGain` = 3; the factor applies in full within `kUnitInner` = 16 px of the
  source and falls off smoothly to none at `kUnitOuter` = 112 px, and the sources' shares add up (no
  crease between two units). So the edge is *narrower* next to a unit that would otherwise be dim -
  a soft round pool, black still exactly where it was - and a unit or building that stands in full
  light already changes nothing at all (tested: the mask is identical with and without it): the
  edge keeps its three tiles everywhere else. Sources: every unit whose sight reveals
  for the player (his own and allied sides, `revealUnitsSlice`: a sight radius, on the ground, not
  carried / gone / undrawn) at its **drawn** position - the tick-interpolated, eased one the map draw
  uses (`render/motion.hpp`; the shroud is drawn inside that scope), sub-pixel, no quantising - and
  the player's own buildings (art box; the dimmest of its centre and the middles of its sides
  counts). A source that appears or vanishes (built, killed, lifted by a carryall) fades in / out
  over 0.3 s. Per frame only the gradient cells within reach of a source whose light moved or changed
  are composed again. `D2K_SHROUD_UNIT_LIGHT=0` turns it off (`D2K_SHROUD_GAIN`, `D2K_SHROUD_TARGET`,
  `D2K_SHROUD_OUTER` for comparisons; T7 `shroud-v2/unit_light_off_065_08_10.png`).
- **Reveal dissolve** (`SoftShroud::setFrame(dt, fade)`, on with Shroud = Soft in Enhanced and 3D;
  `Session::shroudFadeWanted`): `q` - not the darkness - fades from what is shown to its new target,
  so the edge glides outward instead of cross-fading in place. A lone reveal (a building placed, a
  drop, a unit's first step) takes `kFadeSeconds` = 0.35 s, ease-out cubic, as before. A reveal that
  follows the last one next to it (within 3 cells) by at most `kFadeMaxSeconds` = 1 s - a unit
  revealing cell after cell as it drives - fades **linearly over that interval** instead (at least
  0.35 s): it ends about when the next reveal begins, so the steps chain into one even glide that
  keeps pace with the unit (a harvester takes about 0.5 s per cell at GameSpeed 100; v1 showed a
  0.35 s ease-out pulse and a rest per cell). One duration per reveal, so its texels move together.
  A target of 0 (a cell that became fully shrouded: load / restart) is shown at once; everything
  else fades, brighter or darker. Real frame time (`frameDt`; `--record`: the fixed step), so it
  looks the same at every game speed; it keeps running during the tactical pause and the pause menu.
  Snaps: the first build (a new game, a load), the first 12 game ticks (the initial reveal; a
  skirmish reveals its units over 8 ticks), a clock that went back or jumped more than 200 ticks,
  more than `kSnapCells` = 400 cells changed in one frame (reveal cheat, big scripted reveals) and
  fade off. `D2K_SHROUD_FADE_OFF=1` turns the dissolve off, `D2K_SHROUD_CHAIN=0` only the chaining.
  Classic shroud and Original graphics: instant, as in 1998.
- **Incremental**: every frame the shroud bytes are compared with the last copy (16K bytes max;
  one edge piece replacing another changes nothing). Per 16x16-cell block the bounding box of the
  changed cells: the row distances of their rows, the distance within 4 cells of the box, then -
  only around the texels whose distance did change (the shrouded side stays 0) - the smoothing and
  the targets. Equal to a full rebuild (the test compares the two after random reveals). Running
  fades are a list of texels. The changed texels go to the texture as one sub-rect per block
  (`SDL_UpdateTexture`; the test mirrors the pixels through those rects only).
- **Cost** (128x128 map, Release, M-series; `ShroudField::update` alone): nothing changing 0.013 ms
  per frame; a frame with a harvester's reveal 0.08 ms, a scout's (sight 4) 0.18 ms; the frames
  between (dissolve and unit light running) 0.02 ms; 300 units moving with about half of them at
  the gradient (stress) 0.33 ms; the first build 6 ms, revealing the whole map at once 17 ms.
  In the game (4PLAY10 `--battle`, Release, 1200 frames) the shroud section stays under 0.2 ms in
  95-99 % of the frames, at most 0.36 ms - the same as version 1 (max 0.30 ms) within the noise.
  Debug builds: about 6-8 times that. Memory: 512x512 texels x 37 bytes (10 MB) + the 1 MB texture.
- **Texture**: `SDL_BLENDMODE_BLEND`, linear filtering, drawn over the whole map with the terrain's
  origin snapping (`round(cam * zoom)`), so it stays locked to the tiles at any zoom, with smooth
  scrolling and screen shake. `D2K_SHROUD_DUMP=<file.pgm>` writes the mask once a second.
- The vignette (`drawPost`) is drawn after it and simply multiplies on top; both are black, so the
  edges of the view and the shroud fade into each other without banding.
- **Evidence** (T7 `OpenD2K-work/0.0.4/shroud-v2/`; A5V1, GameSpeed 100, `--record-fps 60`; left =
  before, right = after): `harvester_{enhanced,3d}_before_after.mp4` (the harvester driving out into
  the dark, zoom 3), `scout_{enhanced,3d}_before_after.mp4` (a quad sent west into the shroud),
  stills `*_f120/200/300_before_after.png`, `base_edge_{enhanced,3d}_before_after.png` (the base's
  perimeter at zoom 1, with the light maps `base_edge_enhanced_lightmap_before_after.png`), and
  `metrics.txt`: the light of every 8x8 px block (frame / the same frame without shroud) per frame.
  Harvester, Enhanced: blocks whose light changes by more than 0.05 in one frame 9384 -> 462,
  roughness (sum of second differences / sum of first) 0.84 -> 0.29; 3D 4192 -> 93, 0.85 -> 0.38.
  Scout: 12468 -> 485 (Enhanced), 9528 -> 618 (3D).

### Draw order
Terrain, then decals, then tread marks (`drawGround`), then the building bases, the sorted list,
the flyers and the projectiles, then particles and lights (`drawAir`), then the shroud, then the
vignette (`drawPost`). Effects under full shroud are not spawned, and the shroud covers the rest.

### Performance
Particles are capped at 9000 and track-mark trail nodes at 8192 in a ring (2D stamps at the `stamp` nodes). Everything is drawn in four
`SDL_RenderGeometry` batches (ground, alpha, light, additive) from one 768x64 procedural texture
atlas (glow, smoke, spark, debris, flame, ring, soft, premultiplied glow, wave, gas, arc, line). A
sonic beam is about 500-800 strips; four sonic tanks and four deviators firing at once at zoom 2
measured about 1.0-2.5 ms CPU per frame on average (p50 0.6-1.0 ms), the same order as before. Measured on an M-series MacBook with a ProMotion display, vsync at 120 Hz, during a 4-player
`--battle` at zoom 1 (`--frames 600`):

| configuration | CPU update+render avg / p95 | frame avg / p95 |
|---|---|---|
| Enhanced, classic, upscaled | 1.59 / 3.82 ms | 8.39 / 9.14 ms |
| Enhanced, modern, upscaled | 1.74 / 4.81 ms | 8.40 / 9.22 ms |
| Enhanced, modern, upscaled-sample pack | 1.62 / 3.91 ms | 8.41 / 9.29 ms |

All three hold 120 Hz. The occasional spikes come from lazy texture creation.

Destroyed buildings and the sonic haze (same machine, debug build, `--frames 300/600`, CPU
update+render avg / p95): six buildings (palace, heavy factory, refinery, barracks, windtrap, large
turret) destroyed at once at zoom 2: Enhanced Classic 0.99-1.55 / 2.4-3.3 ms, Modern 1.56-1.62 /
3.1 ms, 3D Modern 1.34-1.50 / 3.0 ms (run-to-run noise is larger than the difference); 4-player
`--battle` (4PLAY1, 2500 ticks, zoom 1): Classic 1.15 / 1.98, Modern 1.66 / 2.71 ms; three sonic tanks
firing at zoom 2: Enhanced Modern (beams + haze) 2.22 / 3.48 ms vs Classic (CPU lens) 1.65 / 3.14 ms,
3D Modern 2.81 / 5.28 ms, 3D Classic (GPU lens) 1.26 / 2.43 ms. Every run stays locked to the 120 Hz
vsync (frame avg 8.33 - 8.37 ms).

## Sandstorm shroud (`render/shroud_haze.*`, `render3d/shroud_haze3d.*`, 0.0.4)

Not original, render only. A YouTube viewer (2026-11-27): "instead of just blackness, the fog of war should be like a
sandstorm haze". Setting **Shroud look: Black / Sandstorm** (Options → Graphics → Shroud, next to the edge choice;
the in-game options: 2D next to the rally points, 3D below the infantry rows; settings.ini `shroudLook`
black|sandstorm, `--shroud-look`, env `D2K_SANDSTORM_OFF=1` for A/B). **Sandstorm is part of the Enhanced and 3D
presets** (2026-11-27: it looked clearly better than black in every view we checked); a settings.ini without the key
gets Sandstorm; the lite profile and one-frame runs (`--screenshot`, `--record`) without `--shroud-look` use Black, so
existing reference screenshots stay byte-identical. Graphics: Original is always black; the minimap and the radar
always draw the black shroud. Enhanced 2D needs Shroud: Soft (with the Classic edge pieces it stays black); 3D works
with both.

Second pass the same day (owner: "the sandstorm itself should be more detailed", "real sand animation", lightning,
the storm beyond the map, and the edge: "like the real end of a storm ... more steps of dissolving ... some small
gusts still going into the explored area"). What follows is that version. The files: the look
`render3d/haze_msl.hpp` (MSL) + the "sandstorm shroud" block of `render3d/shaders.hlsl` (HLSL twin - change both,
regenerate the SPIR-V), its noise `render/haze_noise.*`, its uniforms `render/haze_look.hpp`, colours / light
`hazeLook` in `render/shroud_haze.cpp`, the lightning `render/storm_lightning.*`, the small gusts
`render/storm_gusts.*`, the GPU noise textures `render3d/haze_textures.*`.

**Third pass (storm-v3, 2026-11-27; supersedes the numbers below where they differ).** The owner played the second
pass: "I like the sparks (the lightning) and maybe the sand clouds, although they look like normal clouds, which is not
possible on Arrakis. But this white wind animation is so off and very fast, so I would get rid of the white things";
then "the edges feel just cut", "the dark and grey animation moves inside this cut shape, not like a real cloud",
small explored pockets (a harvester on a spice field) half covered by dust, and lightning 2.5 x more often. Now:
- **A haboob, not clouds**: no lit tops, no pale tone anywhere. The dust's *density* (the same masses, walls and
  billows) gives the colour - dense curtains towards the dark tone, thin stretches towards a lighter ochre - with only
  a slight light from the sun's side (relief x 0.9 instead of 1.5, no `top` highlight). Tones (`hazeLook`): day
  dense (0.33, 0.23, 0.15) / body (0.52, 0.40, 0.27) / thin (0.60, 0.46, 0.31) - never cream; dusk the same lit by the
  low sun (rust-orange); night a dark brown-grey with a little blue (0.052 .. 0.204). The brightest 0.5 % of the
  storm's pixels by day: ~(158, 110, 66) (before: ~(203, 153, 101)).
- **No streaks**: the three stretched wind-streak layers, the pale strands, the striation and the bright sand dashes
  are gone (shader and shader-free). Instead **the sand's grain**: granular mottling at two scales (the wisp noise at
  ~150 / ~62 px tiles, signed around the dust's tone) and dark specks of coarser sand at two depths (the wisp noise's
  specks at ~150 / ~210 px tiles, more where the dust is dense) - nothing lighter than the dust is ever added.
- **Slow and heavy**: masses 2.5 px/s (was 6), walls 4 (10), billows 4 / 8 / 13 (11 / 23 / 38), turbulence 18 (54);
  the gusts are rare slow surges (70 px/s instead of 190, threshold 0.62 .. 0.9) that thicken the dust a little
  instead of paling it. Edge: billows 8 (22), clumps 12 (34), veils 25 (70), streamers 34 (98, and broad: 1800 x
  520 px instead of 2600 x 150), loose sand 50 / 30 (150 / 96) as soft drifts (520 x 200 px, not 760 x 76 strands);
  the edge warp drifts 4 px/s (9). Small gusts: slots 6.5 .. 9.2 s (3.4 .. 4.9), life 3 .. 5.5 s (1.3 .. 2.7),
  22 .. 34 px/s (55 .. 85), at most 0.32 coverage (0.42).
- **The edge is part of the cloud**: the dense ramp (`cov` in `hazeFront`) now holds two "growth" terms - sines of
  the clock whose phase comes from slowly drifting noise (~420 / ~230 px, rates 0.31 / 0.47 rad/s) - so puffs swell,
  thin out and vanish in place at their own rates and the outline changes shape with the dust instead of a pattern
  sliding under a fixed stencil; the density maps over a wide soft range (`smoothstep(-0.15, 1.05, cov)`) so it ends
  by thinning in volume (translucent, lighter puffs), and the look-up warp is +-40 px (26).
- **Explored ground stays readable**: the dense dust is over within about a cell and a half of the full storm (the
  ramp's scale 44 px instead of 78), the veils / halo / loose sand are fainter and shorter (veils to 140 px instead of
  196, at most ~0.2 instead of ~0.5 over open ground). Small reveal pockets (r = 1 .. 2 cells) stay clear; shots:
  sandstorm-v3-review/stills/before_after_small_pockets_spice.png. The hard rule is unchanged (`hazeFloor`, the
  mask^4 body): fully shrouded ground is the storm alone.
- **Shader-free twin**: the same palette, speeds and grain (signed wisp layers at 150 / 62 px, dark speck layers,
  a darkening surge wave), the big shapes' tone from their density; its stage 2 + 3 coverage is d^2 x two clump
  layers drifting apart (the mask multiplied in once more, a second clump layer across the wind at 3 px/s), its veils
  fainter (0.10 / 0.15 / 0.22 / 0.40), no sand strands. Its edge stays rounder and softer than the shader's. Day mean
  colour within ~4 % of the shader's.
- **Lightning 2.5 x as often** (below): 3 .. 8.2 s between flashes, a quarter less bright, alternating sides.
- **Leak check** (storm-v3, same method as below): 3D Day 43 / 5 / 0 px at erode 0 / 1 / 2 (up to 10 levels), Night
  80 / 19 / 4 / 0 (up to 5 levels; the innermost half cell's dust is held dense: `cov` + 0.8 x (1 - smoothstep(0, 16,
  X))), 3D Classic 196 / 19 / 0, a held flash the same as without; 2D shader-free 29 px at erode 0, 0 from erode 1. 2D
  shader: ~3650 px differ in a 16 px strip at the map's right edge in the 2PLAY1 / 2PLAY2 frames - the explored ground
  of 2PLAY1's corner continued beyond the map (the world beyond the map, by design; the dev build gives the same strip,
  3493 px), nothing anywhere else. Frame to frame (60 fps, same views as below): the storm 0.27 levels (was 0.44), the
  base edge at zoom 2 0.11 (0.49), small pockets 0.32 (0.52). Material: sandstorm-v3-review/.

**Storm motion (storm-v5, 2026-11-27; on top of v3, colours / densities / edge unchanged).** Owner: lightning more often, a slower and
livelier storm, own units readable at the edge. (storm-v4's grey haze over the explored map and its grey-blue night were not
brought back: nothing here adds haze, colour or layers.)
- **Lightning 1.5x more often**: slot 3.73 s (was 5.6), a flash 0.87 .. 2.6 s into it: 2.0 .. 5.5 s between flashes (was 3 ..
  8.2). Unchanged: left / right alternation, the brightness cap, one smooth 0.46 s pulse (game_test: the gap is more than 4
  pulses long, so never more than one pulse per ~2 s). Lightning keeps the real haze clock (a flash is not slowed).
- **Slower, varying motion** (`hzMotion` in haze_msl.hpp / shaders.hlsl, twin `render/storm_motion.hpp`): every drift, billow
  evolution, surge and edge puff runs on a local time `te` whose speed is 1/3 .. 1/2 of v3's: a slow wave in time (periods ~210 /
  ~337 s) with phases from smooth noise (~30 / ~45 cells), so at one moment some areas creep at 1/3, others roll at 1/2, and it
  moves on over minutes. Closed form, so the time shift stays bounded (no growing shear). Small gusts (`StormGusts`) run on the
  mean 5/12 clock and each puff at its start area's speed; the shader-free 2D path gets the mean 5/12 (no direction field).
- **Local wind directions**: the drift is the main wind plus a bounded circular deviation (velocity 0.26 and 0.14 of v3's
  speed, periods ~100 / ~170 s, phases from noise at ~25 / ~60 cells), so areas drift in different directions (up to ~90 degrees
  off the main wind in game_test), changing every couple of minutes; the texture axes stay fixed (rotating them would smear the
  look-ups). A slow noise warp (+-~100 px) moves the big billow layers' look-ups so no tile period shows. Speeds are therefore
  not strictly 1/3 .. 1/2 where the deviation adds to / cancels the main drift (the speed *field* is exactly 1/3 .. 1/2).
- **Own units readable at the edge** (`render/storm_clear.*`, `hzClear` / `hazeClearOver`): up to 24 discs (unit size + 16 px,
  soft) around own units / buildings standing on a revealed cell within 8 cells of the storm fade the storm's coverage, never
  below `hazeFloor` (the black shroud's own darkness): shrouded ground is never revealed, nothing is added over revealed ground.
  `D2K_STORM_CLEAR_OFF=1` turns it off (A/B). 2D shader and 3D only.
- **The map's edge (edgefix, owner 2026-11-27)**: v5's soft rounded creep inside the map's border (`hz2Edge`) and the Black look's
  ~1 cell gradient (`drawBlackMapEdge`) are gone again: the map edge is as after edge2d - the storm beyond the map, the hard
  edge, the Black look plain black beyond. The own-unit clear discs, motion, wind and lightning of v5 stay.
- **Aircraft fly into the storm** (owner, replaces edge2d's "aircraft above the storm"): 2D with the storm beyond the map no
  longer clips the world to the map's rect and the redraw pass above the storm is gone; carryalls, frigates, ornithopters and
  projectiles beyond the edge are drawn under the storm, hidden by it. Flyers get no clear disc. 3D (edgefix): flyers beyond the
  map are drawn over the terrain 3D shows there (`ModelRenderer::collect`, `Renderer3D::addFlyers`, lamps) and fade by the storm's
  density at their ground point (`SoftShroud::flyerFadeBeyond`: only where d is high, 0.45 .. 0.95 = ~3.5 .. 6.2 cells out over a
  revealed edge), shadow with them. The simulation removes delivery craft 4 cells out (state Dead, full health), earlier than
  that: `render3d/flyer_ghosts.hpp` (`FlyerGhosts`, render-only) remembers each flyer's last pose and observed speed and, when
  the simulation drops one still visible beyond the map, keeps a copy of its `Unit` flying on (same heading and speed, last
  animation pose, flyer motion state handed over) until the fade completes; never in the World, not pickable, no gameplay
  effect (`D2K_GHOST_LOG=1` logs births / ends). `D2K_FLYOUT_DEMO="x y edge unitType"` brings a carryall in and out for clips
  (the carryall leaves over the nearest edge through its last position's axis; east / south edges lie under the sidebar, so use
  `--camera-yaw 180 --zoom 0.9 --at 70 20` with `D2K_CAM_MARGIN=14` (cells the camera may scroll past the edge, check only)).
- **Checks**: `D2K_TEST_STORM_ONLY=1 ./build/game_test` runs the storm tests (lightning schedule, motion field ranges, clear
  discs). Leak check (same scripts, `sandstorm-v5-review/tools/leak.sh`): the same as v3 within rounding at this checkout (2D
  3555 vs 3564 differing px at erode 0, from the objects on the last revealed cells; 3D day 241 / 104 / 52 / 23 px at erode
  0..3, max 7 levels, vs v3 191 / 63 / 10 / 10; the discs add only up to 26 levels at erode 0). 3D GPU pass 5.2 ms (v3 5.2 ms).
  edgefix (same scripts, `edgefix-review/tools/leak.sh`): 3D day 250 / 104 / 52 / 23 / 21 px and night 129 / 39 / 6 / 0 as v5; 2D
  shader (Enhanced) 1438 px at erode 0 (the explored ground's strip at the map's right edge, as v3); Original 0.

**Volumetric in 3D Reimagined (volstorm, 2026-11-27)**: the same look, now ground-hugging sand smoke the view rays
march through (densest at the ground, clinging to cliffs, ragged billowing top, the tilt shows depth) - docs/3d-mode.md "Volumetric sandstorm".
3D Classic and 2D unchanged.
**Sand smoke in 3D Reimagined (smoke, 2026-11-27)**: replaces the volume as the default (owner: it walked with the camera
and still read as a carpet) - v5's flat storm as the opaque base and world-anchored soft dust puffs over it, billow towers
deep inside, small low puffs at the edge, lit like smoke; nothing moves with the camera. docs/3d-mode.md "Sand smoke"
(the volume: `D2K_STORM_RAYMARCH=1`).

**Look** (`hazePattern`): an opaque storm seen from above, a pure function of a point on the ground plane (world px),
the clock, the wind and the light. It builds the top of the dust as a height field with its slope and lights it from
the sun's / moon's side:
- **noise**: two small tiling RGBA8 textures baked once on the CPU on a worker thread (`hazeNoisePrewarm` when a
  game with the look starts; ~60 ms Release), each a height with its own slopes (r = height, g / b = d height / du,
  dv, a = a second noise), so one fetch lights a layer from any direction: `cloud` (256 px: a warped gradient-noise
  fbm rounded by two octaves of softly merged cell-noise domes - soft billows; alpha: an independent smooth noise)
  and `wisp` (512 px: a mostly plain, a quarter ridged fbm - strands when stretched along the wind; alpha: sparse
  soft specks). Both with a full mip chain: the shaders read them with an explicit level from the footprint (world
  px per screen px: 2D the zoom, 3D the plane point's screen derivatives), so every fine layer fades by itself where
  a pixel covers many texels (zoomed out, far away in a tilted view) - no shimmer;
- **the big shapes** (procedural value noise with its analytic slope, so they never repeat): slow masses ~1250 px
  across drifting 6 px/s, and now and then a **dust wall** - a denser bank lying across the wind whose edge is a long
  lit / shadowed front - with thinner, paler stretches between;
- **billowing clouds** in three sizes (cloud noise at ~1900 / ~760 / ~290 px, 11 / 23 / 38 px/s; read one mip level
  up: soft shapes and slopes - dust, not rock), each carried along the big shapes' contours (a flow field from their
  slope) and nudged by the next bigger one, so they roll and change instead of sliding;
- **wind streaks** in three sizes (wisp noise stretched ~7 : 1 along the wind, 44 / 72 / 122 px/s) that bend round the
  masses and billows as they pass them, and a fine unstretched turbulence;
- **light**: the summed slope against the light's ground direction (the view's own sun turned by the time of day -
  2D: the art's north-west sun, 3D: the terrain style's; at night the moon), soft-clipped, stronger the lower the
  light (1 at 40 degrees .. 1.5 at dusk): lit sides and tops go towards the lit tone, sides facing away and the
  folds between the billows towards the shadowed tone - lit tops, shadowed undersides;
- **colour**: three tones per time of day (`hazeLook`): shadowed folds / body / lit tops. Day: an ochre a little
  darker and calmer than the lit sand (the explored ground always reads as the brighter, sharper layer), its folds
  a red-brown, its tops a pale cream; lit like the ground by the time of day (the folds mostly by the sky's colour,
  the tops mostly by the sun's) - dusk: orange-brown with long lit sides, night: a dark blue-grey with moonlit,
  silvery tops. Warm (red ochre) and cooler patches from the cloud noise's alpha; walls a little darker;
- **on top**: wind-drawn striation (soft lighter / darker bands, stronger where the dust lies low), pale strands
  streaming along the wind, a fine grain, and sand grains whipped along at two depths (short dashes from the wisp
  noise's specks, 190 / 280 px/s);
- **gusts**: waves of faster air sweep downwind (a stretched value noise moving 190 px/s: a wave passes a spot
  every ~8 s): inside one the fast strands, the grain and the sand grains come up and the dust pales a little.
- Calm: nothing flickers - every part only moves or fades. Frame to frame (60 fps, 1040 x 760 view full of storm,
  zoom 0.75, Day) the picture changes by 0.44 levels of 255 on average (the first version, an almost still
  gradient: 0.12), 0.2 % of the pixels by more than 8 levels, and 16 x 16 px blocks change their mean
  by 0.17 levels a frame; 3D 0.39 / 0.1 % / 0.16. When zoomed out (a pixel covers
  1.2 .. 3 world px) the strands and the striation are weakened further.
- Clock: real seconds (2D: the frame's real dt; 3D: the render dt), wrapped hourly; `D2K_HAZE_CLOCK=<s>` sets where
  it starts (stills of a gust or a flash; one-frame runs otherwise show clock ~0). `D2K_HAZE_DETAIL=<0..2>` scales
  the relief / streak contrast.

**Storm lightning** (owner: "sparks inside the storm" - Herbert's Coriolis storms carry static charge). Setting
**Storm lightning: On / Off** (default On; Options → Graphics → Shroud and the in-game options; settings.ini
`stormLightning` on|off, `--storm-lightning on|off`); Off = no flashes at all. `render/storm_lightning.*` (pure,
tested by game_test), drawn by `hzLightning`:
- **frequent but never in one spot** (storm-v3; was one per 14 s slot, 8 .. 20 s apart): one 5.6 s slot = at most
  one flash, at a hashed moment 1.3 .. 3.9 s into it - 3 .. 8.2 s between two flashes anywhere on screen, never two at
  once; the slots take turns between the view's left part (u 0.06 .. 0.44) and its right part (0.56 .. 0.94), so two
  flashes in a row never light the same spot (game_test checks both); the light a quarter weaker (flashCol day
  0.27, night (0.15, 0.19, 0.27)) and a bolt with three flashes in ten (was three in eight), so the more frequent
  flashes do not strobe - at most one 0.46 s pulse per 3 s, far below the three a second of WCAG 2.3;
- **one smooth pulse**: 60 ms rise, an exponential fall, gone after 0.46 s; no re-strikes, no flicker. With
  photosensitivity in mind: one pulse per 8 s or more is far below the three flashes a second the guidelines (WCAG
  2.3) limit, and the light is local and soft - at its peak (held, 1040 x 760 view, zoom 1) the glow raises the
  luminance by ~18 .. 24 levels of 255 on average over the area it lights (about a sixth of the view), by more than
  40 levels over 2 .. 3.5 % of the view, and the whole view's mean by 3 .. 5 levels; with a bolt (three flashes in
  eight) the thin channel itself goes to white and 0.6 .. 1.8 % of the view rises by more than 80 levels for ~0.1 s.
  In a recording the frame-to-frame change peaks at 1.0 .. 1.4 levels on the flash's first frames (0.4 without);
- **only deep in the storm**: hashed points of the view are tried until one lies at least 6 cells from every cell that
  is not fully shrouded (beyond the map counts as storm); the glow's reach ends 2 cells before the nearest such cell
  (at most 9.5 cells), and both are re-checked every frame: ground revealed meanwhile shrinks or ends the flash. A
  slot without such a point has no flash - so never near the edge or the player's units;
- **look**: a soft glow from inside the dust - weaker under the thick billows, brighter in the folds, the slopes that
  face the strike brighter still - and with three flashes in eight a thin jagged bolt (a channel of 8 points with a
  branch, wobbled by a fine noise) of which the dust hides most: broken pieces and a diffuse glow along the rest.
  Day: a warm white; night: a pale silver-blue (3D: a little less blue, its night grade deepens it);
- **deterministic**: from the haze clock, the view and the shroud through hashes - not the simulation's RNG, nothing
  saved. `D2K_STORM_FLASH=<cell x>,<cell y>[,<bolt 0|1>[,hold]]` forces every flash to a cell (stills, the leak check).
- No sound. (Idea, not done: a faint distant rumble a second or two after a flash on screen.)

**The edge** (owner 2026-11-27: "the edges look cheap ... it looks like it ends immediately", then "a great, natural
dissolve", "more steps of dissolving", "like the real end of a storm, with some small gusts still going into the
explored area"). Kept apart from the pattern (the edge block after `hazePattern`: `hazeFront` / `hazeOver`). Not a
line and not a blurred rim: the tail end of a storm passing, in stages that run into each other, each with its own
noise, scale and speed:
1. the full storm - wherever the mask is black: opaque, whatever the rest does (the hard rule);
2. its end: the body thinning out in rolling billows;
3. a broken zone: separate soft clumps and strands of dust with the ground showing between them;
4. thin veils and long streamers (a faint patchy halo all round within the band, long veils where the wind carries
   the dust);
5. loose sand: grains blown along and faint streams low over the ground (150 / 96 px/s - over the visible ground
   everything moves slower than inside the storm);
and the **small gusts**: now and then a puff of dust breaks off and drifts a few cells into the explored ground.
- **Distance from the mask**: the soft shroud's mask is `1 - smoothstep(q)` of the distance D to the nearest fully
  shrouded cell, q = (D - 16) / 80 (render/shroud_field.hpp), so its darkness gives D back (`hazeDist`) within its
  three-cell band. Two more look-ups 64 / 128 px upwind follow the dust up to seven cells downwind of the storm. On
  the storm's lee and its sides the distance is made to rise steeply towards the band's end, so everything is over
  before it (a sharper, denser end, and no ring where the mask ends); where the wind carries the dust over the
  ground the stages trail off in long veils.
- **The mask's shape is broken up**: the look-up point is first bent by a slow noise (`hazeEdgeWarp`: +-26 px,
  ~500 px lobes), so nothing follows the round reveal circles or the cell grid; not at the map's own edges.
- **Stages 2 + 3** are one soft ramp of the dust's density over about three cells that three noises move to and fro
  (billows: lobes ~110 px at 22 px/s; clumps ~60 px at 34 px/s; wind-drawn strands at 70 px/s): near the storm that
  leaves a body with thin spots, further out separate clumps with ground between, then nothing. A passing gust
  pushes it out a little and it falls back.
- **Colour**: dense dust takes the pattern's colour, thin dust a pale lit tone (never a dark muddy ring), the sand
  the lit tone. Over visible ground everything but the innermost band is translucent and low in contrast; the
  mask is lighter round the player's own units (the soft shroud's unit light), so the dust recedes there too.
- **The floor**: the storm covers at least `1 - x^2`, x = saturate((1 - d) * 5), of the scene where the mask's
  darkness is d: nothing below 80 %, everything at 1 - and close to everything just below it (98.4 % at d = 0.975),
  where the veils and the sand are taken out too: the storm is its pattern alone as the mask goes black. In 3D that
  curve is exactly what the lit shaders still darken (below).
- **Small gusts** (`render/storm_gusts.*`, pure, tested by game_test): four channels with their own slot lengths
  (3.4 .. 4.9 s: never in step), at most one puff per slot. A hashed point of the view is followed along the wind to
  the storm's edge (the last clear point with the storm upwind of it); the puff starts there, lives 1.3 .. 2.7 s,
  drifts 55 .. 85 px/s with the wind (at most ~7 cells), stretches, and fades over the second half. Drawn as a ragged
  tongue of thin dust (at most ~0.5 coverage at its core, usually far less) and let out only as far as stage 5
  reaches. Deterministic (clock, view, shroud; hashes), nothing saved; 1 .. 2 alive at a time in a mostly shrouded
  view, at most four.
- **3D** (docs/3d-mode.md "Sandstorm shroud"): while the storm's pass runs, the lit shaders darken only the innermost
  part of the soft band (`shroudLit`: black under full shroud as ever, nothing from 80 % of the mask's darkness
  down), so the ground between the clumps is lit ground, not a dark rim; the pass knows that rule and keeps exactly
  the share of the scene its coverage leaves.
- Frame to frame the edge region (zoom 2, a 740 x 660 px crop round the explored ground, Day, 60 fps) changes by
  0.51 levels on average, 1.3 % of its pixels by more than 8 levels (3D: 0.53 /
  1.2 %; the first version's still gradient: 0.03).

**Beyond the map** (Enhanced 2D; owner: "the map sits inside an endless sandstorm, as in 3D"): with Sandstorm the
mask is drawn over the whole battlefield view, not only the map's rect (`ShroudHaze2D::draw`: one quad with the
mask's uv running on beyond 0..1, clamped addressing, the caller's map clip lifted for the draw); beyond the map the
darkness is 1, rising over the map's last half cell (16 px: the edge's stages are squeezed into it, so the map's
outermost cells stay readable; the look-ups are not bent at the map's edges). Dust from beyond an upwind map edge
blows in like from any other part of the storm (thin veils and sand). The Modern effects' grade / vignette
(`Effects::drawPost`) is then drawn over the whole view too. `D2K_STORM_MAP_ONLY=1` = black beyond the map (A/B).
Black shroud: as before.

**Ground beyond the map** (2026-11-27, owner: "in Enhanced 2D there is no world beyond the map at all" - the map sat in
a box of storm with a hard edge): with the shader path (not Graphics: Original) the storm beyond the map now lies over
ground (`MapRenderer::drawBeyondGround`, look.map.z = 2; the camera still stops at the map, so it shows on small maps
zoomed out, right / bottom of the map). No new art, no tile seams - two layers of the map's own ground, one textured
quad per cell batched per texture (the designed terrain's chunk textures via `TerrainLayer::cellSource`, else the
tile atlas), nothing cached:
- the far layer: the map's outermost 8 cells repeated outwards (cell -1 shows cell 7, ...): real ground, lit as the
  map is (a reflection would show the relief lit from the other side);
- the near layer over it, fading out over ~2 cells: each cell mirrored across the edge, its texture flipped, so at
  the edge the ground continues seamlessly (sand beyond sand, rock beyond rock) and the far layer's seam never shows;
- only fully explored cells are ever drawn (a far cell under shroud takes the mirrored cell, neither: the flat tone),
  so nothing hidden shows beyond the edge either;
- vertex colours darken (to 68 %) and dull it towards the dust tone (50 %) over 2.5 cells - smooth, no step per cell;
  beyond the 8-cell band a flat dark dust tone (the storm is opaque there); the time of day's grade applied;
- the storm over it (`haze2d_fs`, map.z 2): beyond the map the darkness is the edge's own (an unexplored edge's storm
  goes on) over the distant storm's ramp `hazeBeyond` (clear at the edge, full ~7 cells out; the same ramp as 3D),
  through the edge's stages (bent look-ups - now bent beyond the map too -, billows, clumps, veils), plus a thin
  airlight `hazeBeyondVeil` rising from nothing at the edge. Inside the map nothing changes (no 16 px rise at the
  map's edge any more in this mode).
Black shroud: black beyond the map as before (no ground). The shader-free twin keeps the opaque storm beyond the map
(no ground under it). Nothing there is interactive: it is drawn only; the cursor, selection and orders still stop at
the map. `D2K_BEYOND_GROUND_OFF=1` = the storm alone beyond the map (A/B). `D2K_REVEAL_AT="x y r;..."` (check)
reveals circles of cells for shots of explored map edges. Shots: sandstorm-v2-review/mapedge.

**Enhanced 2D**: the soft shroud's mask (render/soft_shroud.*) is drawn through a custom fragment shader of SDL's GPU
renderer (`haze2d_fs`, SDL_GPURenderState like the tone map; the two noise textures as additional samplers): rgb =
the storm at the map pixel under it, alpha = the edge's coverage. Cost: one textured quad over the view; clear
ground with no storm near it costs four mask look-ups and one noise fetch per pixel, the storm's body ten noise
fetches and seven value-noise evaluations.

**Without custom shaders** (Direct3D 12 with SDL 3.4 - the Windows default -, any plain SDL renderer: OpenGL, Metal,
Direct3D 11, Vulkan, software; forced anywhere with env `D2K_HAZE_NO_SHADER=1`) a shader-free twin draws the look
with textures and fixed-function blending (`ShroudHaze2D::drawTextures`):
- **Layers** baked on the CPU from the same two noise textures, in the shader's frames, sizes and speeds, tinted by
  the vertex colour: the big shapes + billows as a lit tone (added) and a shadowed tone (multiplied in), the medium
  clouds as one signed tone (rgb lighter / alpha darker with `MUL`: dst x (src rgb + 1 - src a)) - these two are
  re-baked when the light has turned 3 degrees or changed height (a fixed time of day: once; the Cycle: every few
  seconds, ~2 ms Release) -, warm patches, wind-drawn striation in two sizes + the fine turbulence (signed), pale
  strands in two sizes, sand grains at two depths, the gusts' waves as a soft pale wave. The fine layers keep three
  half-size levels of their own (SDL textures have no mip chain) and the level is picked from the zoom. ~9 MB.
- **Composition** in a view-sized target whose alpha is the edge's coverage, built with ADD / MUL only (both keep the
  destination alpha on every backend), then drawn over the view with plain alpha blending.
- **The edge** in stages too, from copies of the mask (alpha only; a second, scratch target of the view's size):
  the storm's body is the mask to the fourth power (the mask copied, then multiplied by itself three times with a
  custom blend dst alpha x src alpha: 1 only where the mask is 1 - the hard rule); stages 2 + 3 are a **soft
  threshold**: the mask times a clump noise (lobes ~110 px, 22 px/s) in the scratch target, blended over the body
  three times - 1 - (1 - d c)^3: where the mask is dark nearly everything is covered (thin spots, no holes), further
  out only the noise's peaks, separate clumps with the ground between them; stage 4, the scratch target again: the
  mask and three copies of it 44 / 88 / 132 px downwind, fainter each (long veils downwind; swaying a little) and
  the small gusts' puffs as soft tongues, broken up by multiplying with a wind-drawn streak texture and a finer
  clump texture, then over the target. The pattern is then mixed towards the pale veil tone by 1 - coverage and pale
  sand strands are added by 1 - coverage (custom blends with the target's alpha). The storm beyond the map: alpha 1
  outside the map's rect, the map's last half cell rising into it.
- **Lightning**: the glow only (a soft additive disc at the flash, its strength and colour as the shader's) - no
  bolt, not shaped by the dust.
- **Differences**: the layers only scroll (the shader's are carried by a flow field and bend), the big shapes repeat
  every 4096 px, no dust walls, the gusts do not change the strands, the edge's outline is not bent and its clumps
  are rounder and softer than the shader's, the downwind veils an even streaky fall-off. Side by side (Day, zoom 1)
  the mean colour matches within ~1 % and the contrast per scale band within ~10 %. Frame to frame: 0.74 levels
  (storm, as above), 0.37 (edge).
- **The software renderer** (no custom blends, no texture wrap for geometry, slow fills): a reduced set - body, big
  shapes, one strand layer - and an even veil downwind; each layer as one quad per texture tile in pieces of at
  most ~256 screen px.

**3D**: see docs/3d-mode.md "Sandstorm shroud".

**Nothing leaks** (the hard rule: where the shroud is fully dark, nothing under it may show). The check (2026-11-27,
second pass; the scripts are kept with the review material, not in the repo): skirmish 2PLAY1 (cliffs, spice fields
and both bases under the shroud) and 2PLAY2 at the same camera (zoom 0.5, cell 32,32, 1040 x 760 view, frame 30):
every view pixel that is pure black in both black-shroud frames (fully shrouded on both maps, or beyond the map)
must be identical in the two maps' Sandstorm frames - the storm there may depend on the camera, the clock and the
light only. ~750 000 px each. "erode n" = that black region shrunk by n px: its rim is where 8-bit rounding makes a
not quite fully dark pixel of the soft band - explored ground - black in the reference frames (the darker the scene,
the wider: night), and where an object standing on the last revealed cell reaches over.
- **Enhanced 2D, shader** (Metal): Day 2 px differ at erode 0 (by up to 181 levels: objects on the last revealed
  cells), 0 from erode 1. Dusk 8 px, 0 from erode 1. Night 11 px, 1 px (1 level) at erode 1, 0 from erode 2.
- **Enhanced 2D, shader-free** (the GPU renderer without the shader, `D2K_HAZE_NO_SHADER=1`): Day 5 px at erode 0, 0
  from erode 1. Dusk 38 px, 0 from erode 1. Night 108 px (up to 29 levels) at erode 0, 16 px (up to 2 levels) at
  erode 1, 0 from erode 2. **OpenGL**: 6 px at erode 0, 0 from erode 1. **Software**: 337 px at erode 0, then
  differences of one level only - 171 / 70 / 26 / 3 px at erode 1 .. 4 (its blender rounds down, so mask texels of
  254 / 255 are black in the reference frames too).
- **3D** (Reimagined; the day bloom off): Day 25 px (up to 14 levels) at erode 0, 1 px (1 level) at erode 1, 0 from
  erode 2; 3D Classic (no world beyond the map) the same; Night 34 px (up to 6 levels), 4 px (1 level) at erode 1, 0
  from erode 2; Dusk 0 px (only 135 000 px are pure black in both reference frames there: the low sun's flare
  lights the black shroud). With the day bloom on: 1467 / 1041 / 672 / 487 / 338 px at erode 0 .. 4 (up to 14, then
  7 / 6 / 3 / 2 levels) - see below; the first version: 431 / 116 / 23 / 9 / 8 px, and 179 / 1 / 0 with the bloom
  off.
- **With a flash held at its peak** in the middle of the view (`D2K_STORM_FLASH=32,32,1,hold`): the same counts as
  without, in 2D (shader and shader-free) and 3D - the lightning shows nothing either.
At a darkness of 1 every path is the storm alone; the rim is where each path's coverage has not quite reached 1 yet
(the shader's floor is at 98 % at a darkness of 0.975). 3D with the Reimagined day's bloom on (Aerial haze), the
bloom of the visible ground next to the storm spills a few levels over it - light from explored ground, as over
anything else next to it; with the lit shaders now leaving that ground undarkened there is more of it than in the
first version. With the bloom off (`--aerial-haze off`) the 3D pass is exact from the second pixel.

**Cost**: see docs/3d-mode.md "Sandstorm shroud" (3D, measured on / off in one run). 2D: the same shader over the
view, inside the frame's own render pass.

## Dust haze and sand drift (`render/wind_layer.*`, 0.0.4)

The 2D twins of the Reimagined 3D "Dust haze" and "Sand drift" (docs/3d-mode.md; ROADMAP "Enhanced catch-up" part 3).
Not original, render only, Enhanced 2D only (`Session` sets `MapRenderer::dustHaze2d` / `sandDrift2d` when the
graphics are not Original and the view is not the classic one; the Original look is pixel-identical). The same
settings switch both views: **Dust haze** (`dustHaze`, `--dust-haze`, env `D2K_HAZE_OFF=1`) and **Sand drift**
(`sandDrift`, `--sand-drift`, env `D2K_SAND_DRIFT_OFF=1`), now in Options → Graphics → Effects (2D and 3D) and in
the in-game options in Enhanced 2D (3D keeps its own rows); the 3D section keeps Ground dust | Aerial haze.

- **Clock / wind**: the effect clock (game ticks / 20, the same clock as the Modern effects: frozen while paused,
  restarted on a load); no game RNG (own hashes). The one wind of 3D (`CinematicFx::kWindX / kWindZ` = 13, -6 px/s;
  2D y = 3D z): east-north-east.
- **Dust haze** ("cloud shadows"; Arrakis has no clouds): the 3D `dustHaze` function baked once into a repeating
  512 x 256 texture in wind-aligned coordinates (4096 px along the wind x 1024 across; three octaves of value noise
  on a repeating lattice, meandering), premultiplied (0.92, 0.86, 0.75) x cover. One screen quad, `SDL_BLENDMODE_MUL`
  (dst x (1 - k + tint k): up to ~14 % darker and warmer under a veil core, ~20-40 % of the view under some haze),
  its UVs rotated along the wind and drifting at 15 px/s. Drawn after the sorted objects (terrain, buildings and
  units pass under the same veil), before the explosions, flyers' blasts, lamps and bloom; half strength at night.
- **Sand drift**: rare gusts as 3D - a value-noise field (~560 px along the wind, ~330 across) travelling at 38 px/s,
  smoothstep(0.84 - 0.14 act, 0.97 - 0.08 act) with the same slow activity waves (`D2K_SAND_DRIFT_ACT` fixes it), so
  a spot sees a gust roughly every 30-60 s and most frames have none in view. The gust noise is evaluated every 4th
  cell corner (bilinear between); no gust reaching the view = nothing else is done. Open sand per cell corner = the
  least of its four cells (sand flag, not concrete / building / wall; spice thins it out, 3+ = none), refreshed
  every 32 frames: the drift fades out inside the last sand cell and never reaches rock, concrete or buildings.
  The cell-corner grid in view becomes `SDL_RenderGeometry` quads (only those with drift) whose vertex alpha =
  gust x open sand, drawn after the terrain and the ground marks, before every object (it is part of the ground;
  the shroud covers it). Three layers (`D2K_SAND_DRIFT_MODE=ribbons|ground|both`, default both):
  low ribbons (a 256 x 256 texture = 512 x 256 px: 20 snaking pale ribbons 12.8 px apart, ~2.8 px half width,
  broken into wisps; 74 px/s), high ribbons (the same texture at 2x: broader, softer; 52 px/s), and the ground's
  sand flowing (broken sheets 85 x 24 px / 40 x 52 px filled with a fine sand grain; 50 px/s). Faded out far zoomed
  out (2 .. 4.5 world px per screen px), 55 % at night. In a still the grain layer is nearly invisible by design.
- **Debug**: `D2K_SAND_DRIFT_FORCE=1` makes broad gusts wherever the gust noise is above its middle (screenshots).
- **Cost** (M4 Pro, Debug build, 1280 x 800, A9V1 open sand `--at 30 24`, `--frames 600`, FrameProbe sections):
  dust haze < 0.01 ms CPU (one quad); sand drift ~0.15 ms CPU per frame with the natural gusts, ~0.33 ms with a
  forced gust over the whole view (the CPU corner loop; 3 geometry draws ~0.04 ms). The frame stays at the 120 Hz
  vsync (8.35 ms with and without); the CPU update+render difference is under the run-to-run noise (2.8-3.2 ms).
- **Not done**: the ribbons only scroll (3D's also change shape as their bend slides); the grain is a fixed sand
  colour, not the terrain's own texture re-sampled; no parallax height.
- **Check**: `D2K_SAND_DRIFT_FORCE=1 ./build/d2k --map A9V1.MAP --graphics enhanced --reveal --at 30 24 --window
  1280x800 --frames 60 --screenshot on.bmp` and the same with `D2K_SAND_DRIFT_OFF=1 D2K_HAZE_OFF=1`.

## Wildlife (`render/wildlife*`, 0.0.4)

Not original, render only, Enhanced 2D and 3D (docs/3d-mode.md "Wildlife"). Settings::wildlife (settings.ini `wildlife`
on|off; `--wildlife on|off`): on in the Enhanced / 3D presets, off in Original, not part of the preset match. A
settings.ini from before the key follows its stored graphics *mode*: Enhanced or 3D - whatever the preset, Custom
included - turns it on, Original leaves it off. (The first build followed the preset's name, left a Custom player
without animals and wrote `wildlife=off`: a file whose key was written before the `wildlifeRev` marker is migrated
the same way once; a choice saved with the marker stays.) Options → Graphics → Effects (next to Vehicle wrecks) and
the in-game options (2D: own row; 3D: next to Sand drift). Label translated in `render/ui_text_options.inc`.

**The animals** - our own designs of generic desert creatures (a jerboa-like hopping mouse, a buzzard-like hawk, a
small bat, a pale desert scorpion); nothing is taken from the Dune films, book covers or other games. Version 2
(2026-11-25; the first were 20-50 flat-coloured triangles each, "cheap" in the owner's words): smooth meshes *built
in code every frame from the pose* with a small modelling kit (`render/wildlife_mesh.hpp`): tubes lofted along
Catmull-Rom splines (bodies, heads, limbs, tails - the spine itself bends, so nothing is skinned and nothing folds),
ellipsoids (eyes, bulbs), thin sheets and two-layer shells (ears, wings, feathers, membranes), a two-bone reach for
legs. Per vertex: position, smooth normal, albedo, gloss. The colour patterns are painted per vertex - white
undersides, darker backs, value-noise mottling, feather bars, shell plates - and a contact occlusion is baked in near
the ground. Level of detail = fewer segments of the same shapes (`Builder::lod`) while an animal is a few pixels
across. They are drawn larger than life (`Wildlife::scale`; a real jerboa would be under a pixel): readable at
gameplay zoom, still small beside a soldier. At full detail (`render/wildlife_models.cpp`):

| animal | size (world px) | vertices / triangles | look |
|---|---|---|---|
| hopping mouse | body 4.6, tail 7, ear tips 4.6 high | ~1830 / 3120 | grey-buff back a shade darker than the sand, white underside and hip stripe, long pink-lined ears, big dark eyes that catch the sun, a black-and-white flag at the tail's end, whiskers in close views |
| hawk | 16 across the wings | ~1770 / 2650 | brown above with a paler band over the coverts and a pale rump, a rufous fanned tail with a dark band, eight separate primaries per wing (the outer ones spread as "fingers"), hooked beak, feet tucked up; pale below |
| bat | 7 across | ~530 / 670 | brown fur, tall ears, skin wings over arm and finger bones with a scalloped trailing edge, tail membrane |
| scorpion | 4.7 long | ~1440 / 2340 | amber plates with darker bands, eight arched legs, five beaded tail segments and the sting curled over the back, two-fingered claws, glossy |

**Animation** (`render/wildlife_anim.cpp`; no World, so the sheet tool runs it too). `Critter::ch` holds the pose
channels the mesh builders read; the primary motion comes straight from the state's phase, ears / tail / head hang on
damped springs so they lag, overshoot and settle.
- *Mouse*: a hop has four phases (`Wildlife::Hop`): Crouch (anticipation: the haunches sink, the body squashes), Push
  (the legs stretch with the feet still planted, the body stretches, the ears stay behind), Air (a ballistic arc; the
  legs trail, tuck, reach forward; the nose comes down, the tail swings up as a counterweight), Land (squash,
  recovery, the ears flop forward, the tail whips down); a mouse on the run pushes off again out of the squash. It
  turns into the hop as it takes off; the head stays level whatever the body does. Idle: breathing, sniffing bursts,
  look-arounds, single ear twitches, now and then sitting up tall. Alert: tall, head and ears turned to the danger.
  Digging in: nose down, forepaws scrabbling at 9 Hz, hind feet kicking, the body slides down a slanted tunnel and
  the tail follows it down the hole; coming out: nose first, a look round with only head and ears out, then the rest.
- *Hawk*: the wing is drawn flat and curled about the body's axis by the beat (`Bend`): the arm rises and falls from
  the shoulder, the hand lags, the wing half folds on the upstroke, the body rides the beats; soaring, the tips flex
  up and the primaries spread; gliding, the wings fold to an "M"; the tail fans and twists into the turn; the head
  turns on its own, scanning the ground.
- *Bat*: a deep 8-10 Hz beat that folds the hand on the way up, the body bobbing against it; short glides in a
  shallow V.
- *Scorpion*: each foot stays planted while the body passes over it, then lifts and swings forward - two
  alternating sets of four with a small lag from pair to pair, the cycle driven by the ground covered (no sliding);
  tail and claws sway and open slowly, rise and spread when it squares up to something.

**Life** (`Wildlife::update`, once per frame from `Session::updateWildlife`): never part of the simulation - reads
the World (cell flags, shroud, unit / explosion / bullet positions), never writes it; no World objects, orders or
saves; its own xorshift RNG seeded per map (size + a sample of tiles), never the game's rand. **Clock**: real seconds
(`Session::wildClock_`), so a mouse hops at a mouse's pace at every GameSpeed (the game clock runs three times as
fast at GameSpeed 100); it stands still while the battle does (the Esc menu, the tactical pause), recordings step it
by their fixed frame time, and a load / restart (the game clock jumps back) starts the animals over.
- *Mice* on open sand (sand, drivable, no spice, no concrete / building / wall / worm): sit, sniff, hop about in
  spells (hops of 4.5-7.5 px, 1-1.6 px high, sometimes two or three in a row). A unit of any side or a blast within
  150 px: they sit up and watch it (hopping round to face it); within 82 px: they bound away in a zigzag (12-16 px
  bounds, ~45 px/s) for 0.8-1.4 s, then stop and look back - or dig themselves in when it is still within 130 px or
  it is their second fright. Now and then one digs in by itself. New ones dig themselves out elsewhere.
- *Hawks*: 1 (2 on maps of 9000+ cells), global. Idle = soaring a thermal: circling at 70-120 px radius, climbing
  from ~100 to 134 px, the thermal drifting with the wind, a few wing beats every 7-16 s; then a glide (faster,
  sinking, wings half folded) to the next thermal a few hundred px on. The flight is steered (turn rate, speed), the
  bank follows the turn (`atan(speed * turn / 27)`) with a little unrest from the air. Shots / blasts within 320 px:
  it beats away to a thermal far from the fighting. When the lamps are stronger than 0.8 (night; dusk is 0.6) it
  leaves over the nearest map edge and comes back below 0.7.
- *Bats* when the lamps are stronger than 0.45 (dusk and night; Cycle included; none on the lite profile, which has no
  lamps): groups of 3-5 come out of a rock-edge cell's crack one after another, hunt in quick darts round it (a new
  point every 0.2-0.75 s, 11-27 px up) for 25-45 s and go back in.
- *Scorpions* by the rocks (walkable rock next to a cliff): long stills, short slow walks; a unit / blast within
  125 px: it turns to face it with tail and claws raised; within 70 px: it runs to the cliff edge and slips into
  the crack.

Ground animals and bats live in and near the view only: every 1.5-3.5 s one more may appear on a random revealed
cell of the view (mice <= 5, 1 per ~240 view cells; scorpions <= 2; bat groups 1-2), never near a unit; a jump of
the view or a new map populates it at once (no mass emergence); anything 6 cells outside the view is dropped. So the
count on screen stays a handful and the cost does not grow with the map.

**Sand and marks**: digging paws and landing feet throw grains (ballistic, some of the darker sand from below) and
soft dust puffs (`Wildlife::grains`, at most 220); a burrow leaves its dark mouth and a pale fan of thrown sand for
~27 s (it appears while the mouse digs), every landing a pair of hind-foot prints for 16 s (`Wildlife::marks`, at
most 64).

**Shroud and placement**: ground animals are drawn only on fully clear cells (shroud nibble 0) and never on a
building / wall / concrete / worm cell (a building placed over a mouse makes it vanish); flyers only over cells not
fully shrouded, their shadows likewise.

**2D drawing** (`render/wildlife_raster.*`, `render/wildlife_2d.cpp` `WildlifeSprites`, owned by MapRenderer): every
visible animal's mesh is rasterised on the CPU into a sprite of the view each frame - an orthographic camera from
the south at the original sprites' 45 degrees, a depth buffer, 2x2 to 4x4 supersampling (soft edges at a few
pixels' size), the vertices lit like a pre-rendered sprite (the frame's sun with a soft terminator, sky light from
above, a fill light from the viewer's side, a sky rim along the silhouette, per-pixel highlights on glossy parts:
eyes, chitin, beak), thin one-layer surfaces lit from whichever side is seen. A ground animal's sprite includes its
own soft shadow - the mesh pushed along the sun onto the ground and blurred - so the shadow has the animal's shape,
moves with its limbs and separates from it in a hop; a burrowing animal is cut off at the ground line. The frame's
sprites are packed into one 1024 x 1024 streaming texture (one upload, one draw call per pass) and placed on whole
pixels with the sub-pixel position rasterised in. A new sprite every frame only in close views (more than 5 screen
px per world px); smaller ones are kept for a few frames (`WildSpriteCache`, per animal by its `Critter::seed`): a
hopping or running animal gets 60 sprites a second, a bat 40, a soaring hawk 20, a sitting animal 12, shadows of
flyers half of that (a kept sprite is still placed at the animal's current position); a bat's shadow in a wide view
is a soft ellipse. The cache is dropped when the zoom or the light changes (about a degree of the sun). Pass 0 (after the crates, before the sorted objects): burrows and
prints, the flyers' shadows (their blurred silhouettes where the sun puts them), mice and scorpions, the sand in the
air. Pass 1 (after the projectiles): hawks and bats, drawn up the screen by their height as the game's own flyers.
Both before the time of day's grade, which lights them like the rest of the battlefield.

**Cost** (M-series MacBook, Retina). Per animal, on a performance core: building a mesh 0.01-0.05 ms; a 2D sprite
0.03 ms (a bat) / 0.06 ms (a mouse) at 2 px per world px, up to 0.3-0.4 ms at the closest zoom. Per frame, measured
with `D2K_FRAME_LOG` on a 128x128 map (8PLAY1, the widest zoom, dusk with a bat group in view - the busiest case;
the test ran on a loaded machine, where the same code takes 3-5 times its benchmark time): Enhanced 2D 0.7 ms
(`wildlife`; 2.9 ms before the sprites were kept), 3D 0.4 ms (`3dWildlife`); by day a fraction of that; the life
itself (`wildlifeUpd`) stays under the probe's 0.2 ms. The cost follows the animals in view, not the map. The
wildlife sources that run every frame are compiled with -O2 in Debug builds too (CMakeLists.txt).

**Debug**: `D2K_WILDLIFE_DEBUG=1` - a crowd near the view's centre (6 mice, 2 scorpions, a hawk circling there) and a
log line every 2 s; `=2` - the mice in a ring round the view's centre (put a unit's route through it for the
fleeing); `=3` - a staged line-up at the view's centre whatever the ground, calm (two mice, two scorpions, a hawk
circling low, bats from dusk on): `D2K_WILDLIFE_SHOW=mouse,scorpion,hawk,bat` picks the kinds,
`D2K_WILDLIFE_ACT=hop|flee|dig|alert|still` what the first mouse does (default: the whole round - hops, alarm,
flight, burrow, the next one digs itself out), `D2K_WILDLIFE_HAWK_Z=<px>` the staged hawk's height.
`D2K_WILDLIFE_LOG=1`: the counts and every animal's place every 2 s. Use `--record-fps` for repeatable frames (the
clock is real time).
**Sheet tool**: `build/wildlife_sheet OUT.bmp mouse|hop|flee|dig|hawk|bat|scorpion|sizes [scale]`
(tests/wildlife_sheet.cpp; plain C++, no SDL, no game data) draws contact sheets of the designs and the animation
with the 2D rasteriser. Evidence: T7 `OpenD2K-work/0.0.4/wildlife-v2/` (v1: `OpenD2K-work/0.0.4/wildlife/`).

## Classic view (`Session::drawClassicPeek`)

An instant before/after comparison, like the Space-bar swap of C&C Remastered: with Enhanced or 3D graphics,
**Tab** (touch: the **1998** button) draws the battlefield in the original 1998 graphics while held
(`classicView=hold`, default) or until pressed again (`toggle`); `off` disables it. Graphics: Original ignores it.
A small "Original 1998 graphics" caption (`render/ui_text`, translated) shows at the top centre.

- **Key**: Tab. The original game binds Space in battle (Game__MainLoopFrame 0x448550: `KeyIsDown1[0x20]`
  opens the in-game menu like Esc `KeyIsDown1[0x1b]`), so Space stays free for that; nothing in the original
  (dune2000.ini `[Hotkeys]`, the hard-coded checks) nor in our session uses Tab. While paused the key still
  works (the Enhanced pause menu's own Tab focus step happens as well).
- **What swaps**: only the battlefield - terrain = the original tiles, units / buildings / projectiles /
  explosions = the original 1x frames (no art pack), effects = Classic, shroud = the original edge pieces,
  selection = the original bars / brackets / pips, whole-pixel unit positions (MapRenderer `classicSelection`).
  The Enhanced panel, radar, top bar, messages, placement squares, rally flag and the selection box stay - the
  point is the battlefield comparison, and swapping the panel would change the layout under the cursor.
- **How**: a second `MapRenderer` with its own original `TileAtlas` and a 1x `SpriteCache`, set up like the
  Original mode, draws into an offscreen target at one world pixel per texel from the whole-pixel camera
  (exactly the Original mode's picture), which is scaled to the Enhanced zoom (whole factors nearest, others
  SDL pixel-art filtering, below 1 linear) and shifted by the camera's sub-pixel part so it lines up with the
  Enhanced overlays and the input mapping. The original screen shake shifts it like in the Original mode.
  3D: while it shows, the 2D original view of the same camera centre and zoom is drawn and all input maps
  through the 2D camera (`Session::view3d()` is null); the 3D camera snaps back afterwards.
- **Instant**: the original atlas is built when the session starts in Enhanced / 3D with the key enabled (or
  on switching to Enhanced) and kept until the session ends or the mode becomes Original: 800 tiles = ~3.5 MB
  texture + ~3.1 MB CPU copy, ~28 ms once. The 1x sprite textures are built lazily the first time each sprite
  is on screen (small; all of DATA.R16 once would be ~22 MB), then cached. The designed terrain chunks stay
  baked (not updated while hidden); the Modern effects keep simulating unseen so they do not jump on return.
- Render only: nothing in `World` changes; `--simtest` and saves are unaffected.
- `--classic-peek` holds the key for one-frame runs: e.g. `--map A5V1.MAP --graphics enhanced --terrain2d designed
  --classic-peek --screenshot peek.bmp` vs the same without it.

## In-game UI

The Enhanced mode's in-game UI (`render/ui_skin.*`, `render/command_panel.*`, `render/sidebar.*`,
`render/ttf_font.*`, `render/ui_text.*`; laid out by `Session::layout` / `Session::render`). A modern
skin drawn procedurally at the screen's native resolution: no original UI bitmap (UIBB / UI_ENG) is
used or stretched anywhere in the chrome.

### Production icons

The **Icons** choice applies to the desktop sidebar, Field orders, the phone build drawer and the
gamepad build ring. Changing the option clears just the production texture cache. Graphics presets
preserve the preference. The Original interface always uses its classic sidebar.

- **Redesign** uses the chosen art pack or an installed pack with portraits. Missing frames use the
  previous built-in upscale. Emperor portraits still use their house variant when available.
- **Original, sharp** reads the player's own frames, including their house ramp and the original disabled
  colours. A CPU filter follows sloped edges across similar palette shades, leaving straight edges and
  isolated marks sharp. It enlarges each variant four times on first use and saves it in
  `cache/build-icons/` in the user data folder. The filename depends on the pixels, dimensions and
  filter version. A damaged entry is regenerated. With a read-only profile the result stays in memory.
  This cache is private to the device. Never package, sync or upload it.
- **Original, pixel** displays the local frame with nearest sampling, including the production clock.

The last two choices use the active game's own templates. A unit that uses a stand-in icon in the
classic sidebar also uses that stand-in here. They need no network connection or model download.

### Scale
Settings "UI scale" (`Settings::uiScale`, settings.ini `uiScale`, CLI `--ui-scale auto|100..300`;
the options row shows "UI scale" in Enhanced / 3D and "Resolution" in Original): Auto =
`UiSkin::scaleFor`: k = window height / 540 in quarter steps (1.5 at 800 rows, 1.75 at 900, 2 at
1080), capped so the 160-px column stays under 30 % of the width; a percentage = k / 100 (capped at
40 % of the width). Read every frame, so a change in the pause options applies at once. Every piece
is laid out in original pixels times k and baked at its exact pixel size.

### Text
`render/ttf_font.*`: the **Play** font (Regular / Bold, Jonas Hecksher / Playtypes, SIL Open Font
License 1.1, `third_party/fonts/play/` with its OFL.txt; Latin + Cyrillic) compiled into the binary
(`cmake/EmbedFonts.cmake` writes `build/generated/embedded_fonts.cpp`) and rasterised with
**stb_truetype** (public domain, `third_party/stb/`) at whole-pixel sizes into per-size glyph atlases
(kerning applied). Line height = 10 px x the text scale (0.8 k in quarter steps: 13 px at 800 rows,
15 at 1080). Strings are UTF-8; a string that is not valid UTF-8 is a game string (Text.UIB) in the
active code page (CP1251 Russian / CP1252) and is converted. If the font fails, the original bitmap
font is used. Our own labels go through `render::tr()` (`render/ui_text.*`: English key -> French,
German, Spanish, Russian; the language follows Settings languageText / language, set every frame by
`App`). The table is `kRows` in `ui_text.cpp` plus one `ui_text_*.inc` per area (common, menu,
options, game, cheats); `render::trf()` formats a translated printf pattern (translations keep the
conversions in order). A game name mixed into one of our strings is converted to UTF-8 first
(`formats::lang::toUtf8`), since a string is decoded either as UTF-8 or as the code page as a whole.

The modern front-end pages and our in-game pages are drawn by `platform::Ui` (`platform/ui.*`): a
`Ui::ModernScope` switches its text to the same Play font (`Menu::frame` for every page except the
original .uil ones - `MenuPage::Original` / `Campaign`; `Session::drawPauseMenu` for the Enhanced pause
menu, options and slots and, in every mode, the cheat menu; the end-of-game prompt). The original
pages (campaign flow, Graphics: Original menus and Esc menu) keep the original bitmap font and
untranslated strings. `Ui::ellipsize` cuts UTF-8 by whole characters.

### Palette
Dune 2000's own colours, kept modern and crisp: dark brushed bronze over leather brown for the
column (the grain tinted R > G > B), bronze-copper icon rims, leather-brown button plates with a warm
lit edge, warm-black wells with a copper lip, a dark brown tooltip box with the amber border, sand /
amber text and icons. The house colour stays a subtle accent: the column edge line is mixed 55 / 45
with sand-amber, its glow is faint, and the minimap corner marks are toned 35 % towards amber. The
front-end widgets (`platform::theme`) use the same browns and amber.

### Desktop sidebar

Choose **Options → Graphics → Custom → Interface → Sidebar** or use **Sidebar** on the
Graphics tab during a match. Enhanced 2D and 3D have four layouts. The choice belongs to the
player and persists across graphics presets. It has no effect on a saved match or its rules.
Original, phone, tablet and TV keep their existing controls.

- **Full** is the default with the complete production column.
- **Compact** keeps the tabs and uses a shorter, translucent list.
- **Columns** shows buildings on the left and units on the right. When only one list
  has items, it fills the panel width. Both lists return as soon as both have items.
  The tabs follow the same order as Compact. Scroll either list
  with the wheel or the arrows below it. Right-click an arrow to move a page. The Infantry
  and Vehicles buttons jump within the right column. A newly finished building scrolls
  into view on the left. Click Buildings to find it again. Special opens the wider list
  of powers, upgrades and imports. Click any production shortcut to return to both lists.
- **Field orders** keeps the minimap, services, power and credits. Select your Construction
  Yard for buildings, a factory for vehicles, a barracks for infantry or the Starport for
  imports. The menu sits beside the building. Click a portrait to order. At the Starport,
  right-click to remove one pick, use the cross to clear the basket and Purchase to dispatch it.
  The Upgrade and Starport buttons also open their lists without moving the camera.
  Click again or press Esc to close one of these lists. Closing the Starport drawer in
  Field orders keeps your picks. The amber count on Starport shows how many are reserved.
  Hover for the total. Reopen to purchase the order or cancel and recover the credits.

In Field orders a construction job appears below the power figures. Click its portrait when
ready to place it without returning to the yard. Available powers appear below credits with a
recharge bar and a Ready label. Fremen and the Saboteur deploy immediately. The ornithopter
strike, Death Hand and Sardaukar drop need a map target. Click the same icon again or press
Esc to cancel targeting. With a [gamepad](gamepad.md#field-orders), hold the build ring and
use the triggers to change buildings.

Use `--sidebar-layout full|compact|field|columns` or `sidebarLayout` in settings.ini. Existing
`compactSidebar` preferences and `--compact-sidebar on|off` remain readable. The explicit
layout takes precedence when both flags are passed. Field orders always shows the contextual
menu and preserves the Production menu preference for Full, Compact and Columns.
Those three layouts default to **Auto**, which shows the menu for independent
queues. With shared queues the ground beside the factory stays clear for rally
points. Choose **On** to keep both the shared sidebar and the factory menu.

With Field orders selected, **Quick orders** adds shortcuts to individual factories
and barracks. It starts **Off**. Choose **Below radar** to put the rows below Upgrade
and Starport or **Below credits** to put them below the special powers. The preference
is saved as `producerShortcuts` and accepts `--producer-shortcuts off|services|credits`.
The preview variable `D2K_PRODUCER_SHORTCUTS` still works without changing the saved value.
An explicit command-line choice takes priority over that variable. Each shortcut
shows its producer until work starts, then the active unit with progress and the number
of orders at that site. A gold pin marks the selected primary building beside its health bar.
Numbers on duplicate sites identify the building in both the shortcuts and the menu.

Left-click to repeat the pictured unit. An idle producer remembers its last completed
unit for the current session. A held or cancelled order does not replace that memory.
Right-click for the production list, or use either button if the building has no
portrait of a unit yet. Esc closes the list. Use the arrows or scroll on a tile for
more buildings. Shared queues have one shortcut per primary producer. With independent
queues, each site receives its own orders even when another building is selected.
The game does not save shortcut history in a save file or send it to other players.

#### Compact sidebar

At 1600×900 with automatic UI scale, the column uses 203 pixels instead of 280. It ends after
the last row of choices. Select units and give orders on the ground below it. The power indicator
sits below the power figures, with a mark at 100%. Upgrade and Starport open their own lists.
The diamond tab opens the full list, including palace abilities. Queue counts, prices, progress
and Ready or Hold stay on the portraits. Arrows appear only when more choices are available.

`render::CompactHud` limits the requested scale to keep one complete row of choices and the
scroll controls available, including the co-op transfer row. `Session` keeps camera clearance
for the column while rendering the full width. Hit tests use the current panel bounds. The
minimap uses the largest aspect-preserving fit and the same transform for clicks and pings.
The grid adds no information about unexplored ground.

The narrow layout uses warm translucent controls. **Panel transparency** starts at Medium here
and is remembered separately (`compactTransparency`). Off makes the backing opaque. Numbers and
the action symbols keep full contrast. With at least 52 pixels per portrait the standard tabs
show three columns. Smaller panels and the Special tab keep two to leave room for badges.

### Detailed minimap

In Graphics, **Minimap look** switches between Original and Detailed (`--minimap-look original|detailed`,
`minimapLook` in settings.ini). Enhanced 2D and 3D start on Detailed. Original graphics and
the Classic view keep their own radar. Thanks to MrChaser and strategyfun for the suggestion.

The detailed map uses the 2D terrain chunks or the active tile atlas. In 3D a north-up pass
draws the height field and terrain materials with steady light. It excludes unit shadows and
dynamic lights. A change to the ground refreshes the picture. Buildings follow the occupied
cells, including gaps. Infantry dots are smaller than vehicle dots and a hit briefly lights
the unit dot. The shroud softens on explored ground. The camera outline, pings and map clicks
use the same coordinates. Without a powered outpost, Navigate still shows a black map with
the camera frame. Enemy cloak and sight rules apply to both looks.

### Panel transparency
Settings "Panel transparency" (`Settings::panelTransparency`, settings.ini `panelTransparency`, CLI
`--panel-transparency off|light|medium`, Enhanced / 3D, default Off on the wide panel). Light and Medium use
`UiSkin::setPanelOpacity` 0.65 and 0.4 - the column is drawn over a dark warm veil (a gradient, deeper
to the right: a cheap stand-in for a blur that keeps the icons readable) and its metal at that
opacity, the edge line stays solid; wells (tray, readouts, the minimap screen) at 0.87 / 0.78.
Icons, text, buttons and the minimap picture stay opaque. The battlefield is drawn under the
column (`Session::drawW_` = the window width, 2D and 3D), while `viewW_` stays the visible part:
camera limits, centring, clicks (`Session::overUi`), edge of the clickable map.

### Materials and pieces (`UiSkin`, all procedural; signed-distance shapes, cached per size/state/house)
| piece | look |
|---|---|
| column (`panel`) | brushed bronze over dark leather brown: per-row grain, low-frequency value noise, a soft central fold; a 1.5-px sand-amber / house-colour line with a faint glow along the battlefield edge |
| wells (`well`: tray, readouts, minimap screen) | recessed rounded rectangle, inner shadow from the top, faint lit lip at the bottom, dark rim |
| minimap frame (`frame`) | a well with house-colour corner marks |
| buttons (`button`) | rounded plate: vertical gradient, grain, 1-px lit top edge / dark bottom, soft drop shadow; vector icon (amber metal gradient, dark edge, drop shadow) and an optional bold label. Hover: lighter body, amber border and outer glow, brighter icon. Pressed: darker, inner shadow, icon pushed down, no shadow. Lit (active: repair / sell click mode, shown Special section, selected tab): pressed look with a house-colour line and glow. Disabled: flat, grey icon |
| vector icons | wrench (repair), coin with "$" (sell), shield with cross (guard), arrow (retreat), double chevron (upgrade), frigate (starport), gear (options), triangles (scroll), house / soldier / tank / star (tabs) |
| icon bezels (`bezelUnder` / `bezelInner` / `bezelOver`) | drop shadow (amber hover glow, house-colour lit glow), dark well, the picture, inner shadow, glass gloss, rounded bronze-copper rim lit from the top-left; empty slots are dim bezels |
| readouts | credits: well + amber spice gem + bold amber number; power: well + round glass lamp (`lamp`, green / yellow / red) + output / demand; timer: bold red |
| power meter (`meter`) | vertical well, filled bottom min(percent, 200) / 200 (the original rule and colours: red < 51 %, yellow < 100 %, green), segment gaps, tick at 100 % |
| radar off (`radarOff`) | dark screen with house-colour scanlines and "RADAR OFFLINE", fading in over 64 frames (the original fades its house logo, FUN_00425fa0) |
| tooltip | dark brown box, amber 1-px border, bold title line |

The production clock stays the original's (the greyed icon with the bright one revealed by an
`SDL_RenderGeometry` fan clockwise from 12 o'clock, FUN_004263b0) plus a thin progress line; READY /
HOLD keep the original pulsing green.

### Layout (original pixels x k)
- Right column: minimap frame (8, 8, 144x144), command row (repair, sell, guard, retreat; 34x24 at
  y 158), UPGRADE / STARPORT (72x20 at y 186; disabled unless something can be upgraded / there is a
  starport), then the production panel from y 212: power meter on the left, a segmented control of
  four tabs (22 tall, ready badge, progress line), the tray with the 2-column icon grid, two scroll
  buttons at the bottom.
- Top: the mission timer centred over the battlefield; OPTIONS, the power and the credits readouts against the
  column (OPTIONS was at the top-left until 0.0.6, where clicks aimed at units opened it by accident -
  sebastiannowak8443, YouTube; it now opens on release, and returns to the top-left only when the window is too narrow).
- No selection panel: health shows as bars above the selected units and buildings (MapRenderer,
  health-bar setting; a selected building gets corner brackets around its whole footprint -
  tilesOccupiedAll, skirt included - and the bar centred above its art, plus the PRIMARY "1"; a
  selected own refinery / silo shows the side's spice storage as pips under the bar - the original's
  N - 1 pips, filled = min(spice * N / capacity, N - 1), N = 16 / 8; a selected harvester shows its
  load as 7 pips, green loaded / black empty like the original). Commands: repair / sell (click mode) /
  guard / retreat / UPGRADE / STARPORT on the column, deploy / self-destruct / thump / stealth with D
  or a second click on the selected unit, primary with a second click on a selected factory, building
  upgrades on the Special tab's list. Control groups stay on the keys (Ctrl+N assigns, N recalls).
- The panels sit over the battlefield (which keeps the full height); clicks, the wheel and the
  cursor over them never reach the map (`Session::overUi`).

Screenshot flags that help: `--window WxH`, `--ui-scale P`, `--select`, `--ticks N`, `--sidebar-page
starport|upgrade|select-upgradable|select-building|select-buildings`, `--cursor-at X Y` (tooltips,
hover glow).

### Beyond the map, revised (edge2d, 2026-11-27)
The mirrored / repeated "ground beyond the map" (`drawBeyondGround`) is gone (it read as fake: chevron patterns from
the mirror tiling, a carryall drawn under it). Enhanced 2D, Shroud look = Sandstorm: beyond the map is the same storm
at full density as over unexplored ground (`look.map[2] = 1`; continuous across the edge, no ground under it; the
shader-free twin was already opaque storm there). Shroud look = Black: plain black beyond the map as in 0.0.3.
- Air units (and projectiles) are drawn once more after the storm, clipped to the view outside the map's rect, so a
  carryall / ornithopter / frigate over or past the edge is above the storm (`flyersBeyond` in `map_renderer.cpp`;
  inside the map the shroud still covers them). Ground units cannot be there.
- The camera may scroll past the map's edges (Sandstorm look only; Black and Graphics: Original keep the original
  clamp): margin = max(a third of the view, 6 cells) per axis, a map smaller than the view is centred
  (`cameraRange` / `Session::cameraBeyond`). Clicks, placement and box-less selections beyond the map are ignored
  (`Session::beyondMap`); the minimap's view rectangle is clipped to the minimap. 3D is unchanged.

### Free panning (panfly, 2026-11-27)
Enhanced 2D, Sandstorm look: the camera clamp is now one rule per axis, whether the map is larger or smaller than the
view (`cameraRange` in session.cpp): the view may slide until only min(6 cells, a third of the view) of the map stays on
screen, so a small map zoomed out far can be moved anywhere (edge scroll, keys, trackpad / right-drag pan, zoom around
the cursor, glides all go through the same clamp). Zooming out past the fit centres the map once on that axis
(`Session::zoomAround`); it never snaps back afterwards. Black look and Graphics: Original keep the original clamp.

## Zoom-out limit (`render/zoom_limit.hpp`, Settings `zoomLimit`)

Not original (Nixon, Discord #suggestions 2026-12-04; Polf-h7t, YouTube; TAK02: an option, not a fixed change): how
much of the MAP the battlefield view may show at most when zoomed out, Enhanced and 3D (Graphics: Original has no
zoom). The cap is a ground AREA in world px, so it does not depend on the window / display size, its pixel density,
the UI scale or the window's shape (a wide window sees wider and a little less tall, same number of cells):

| value | area | e.g. 1040 x 800 px view |
|---|---|---|
| `free` | none (the view's own 0.25x / 3D 0.3x) | - |
| `original` | 480 x 380 world px (178 cells): the 1998 battlefield, its 640x400 game screen minus the 160 px sidebar and the 20 px options bar (re/notes/ui.md §2) | 15.2 x 11.7 cells |
| `wider` | 1.5 x 1.5 times that (720 x 570 px, 401 cells) | 22.8 x 17.6 cells |

2D: the smallest zoom = sqrt(viewW * viewH / area) (`viewW_ x viewH_`, the visible battlefield; the phone layout: the
whole screen). `Session::minZoom()` is the floor of the wheel / pinch / trackpad / gamepad (LT) zoom and of the Smooth
camera's zoom target, and `Session::enforceZoomLimit()` (every frame, before the map-edge clamp) zooms a wider view in
around its centre (a saved `lastZoom`, `--zoom`, the option changed in the pause menu, a window resize). Zooming in,
the edge clamp and the minimap frame are unchanged (the frame is drawn from the same camera). Free = the code paths
of before (screenshots byte-identical). The graphics previews (`presetPreview`) frame their own shots: no limit.
For the 3D camera see docs/3d-mode.md "Zoom-out limit". Screenshot runs: `--zoom-limit free|wider|original`.

