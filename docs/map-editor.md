# Map editor (0.0.7, branch editor-007)

The in-game map editor: open any map, paint terrain and objects, test it in a real game and save it as a user map.
Design: `docs/superpowers/specs/2026-12-18-map-editor-design.md` (spec 6.x below). Owner's answers to the spec's
questions (2026-12-18): 0.0.7 is for skirmish / multiplayer maps (missions with the mission layer later, opened mission
scripts kept byte for byte); `.d2kmap` for everything above 128; user maps up to 8 MiB through the lobby; a copy of an
original map with MORE than 95 % of its cells unchanged counts as the original (never shared); a map that fails the
checks saves as a draft; own "Map editor" entry in the Enhanced main menu (Astra's layout), under Community in the
Original menus; one folder per map under the user data folder; plain panels ship if Astra's chrome is late; cheats on
and saving off in Test games; missions that need a mods folder are view-only; symmetry left-right, top-bottom, both,
half turn.

## How to get in

- In Enhanced menus choose **Map editor** on the main screen. In Original menus open
  **Load mission → Community → Map editor**. Menu style is independent of the battlefield graphics.
- Command line: `d2k --editor [MAP]` (a stem of the data folder or a user package), `--user-maps-dir DIR`,
  `--editor-selftest`, `--menu-screenshot FILE --menu-page editor` (the real editor; `D2K_EDITOR_DEMO=1` paints the
  demo map) or `--menu-page editor-<fake>` (the canned models for the chrome: workspace, objects, map, validation,
  browser, new-map, save-copy, unsaved, test-options, generator, recover, error).
- Desktop builds only (`!kDevicePlatform`); phones and Apple TV never show it.

## Code

| part | where | what |
|---|---|---|
| document | `src/editor/document.*` | `MapDocument`: tile words (bits 12-15 kept), spice 0/1/2, objects with stable ids (Start, WormSpot, Bloom, Unit, Building, Concrete, Crate, Opaque), the `.MIS` byte image, the `.ini` lines and 7 language overlays. Only `MapDocument::Writer` changes it (commands, the importer, tests) |
| history | `src/editor/history.*` | `EditCommand` (cells + objects, merged per stroke), `MetaCommand` (mission / texts), `ReplaceCommand` (whole document: the generator), `History` (64 MB / at least 100 steps, saved mark) |
| formats | `src/formats/mis_image.*`, `ini_doc.*`, `map.*` | the `.MIS` as its byte image with typed fields and a blank image of our own; the line-preserving `.ini`; `.MAP` keeps bytes after the grid |
| codec | `src/editor/codec.*` | special values <-> layers and objects (TILEDATA, the community encodings), `importClassic` / `exportClassic` |
| kit | `src/editor/kit.*` | terrain classes, paint groups and the piece table (the numbers of `tools/mission/tile_rules.py`), checked against the player's TILEATR; the border composer |
| tools | `src/editor/editor_core.*` | the controller: tools, symmetry, selection, clipboard, dialogs' logic, the model for the chrome |
| validation | `src/editor/validate.*` | spec 6.12 rows 1-8 and the shared rows deploy / one land / room (until `mapgen::check` takes them over) |
| packages | `src/editor/package.*` | names, the write gate, save with read-back and swap, repair of killed saves, listing |
| sharing | `src/editor/share_rule.*` | `kNearCopyUnchangedPercent = 95`: refused when unchanged * 100 > cells * 95 |
| mission | `src/editor/mission_basic.*` | the basic mission of 0.0.7 |
| mission layer | `src/editor/mission_script.*`, `editor_mission.cpp` | events and conditions as records and sentences, edits, markers, checks; the Mission tab |
| generator | `src/editor/generator_host.*` | the socket: `GeneratorBackend` (the generator's adapter), `GeneratorHost` |
| chrome model | `src/editor/ui_model.hpp`, `fake_models.cpp` | the interface for Astra's chrome; canned models |
| screen | `src/platform/editor_screen.*` | the App state: events, camera, files, Test |
| view | `src/platform/editor_view.*` | the preview World drawn by `MapRenderer`, overlays, icons, overview |
| desktop workspace | `src/platform/editor_{chrome,dialogs,panels,layout,symbols}.*` | `EditorChrome` handles layout, UI input and controls via `EditorModel` and `EditorAction`. Drawing in map coordinates stays in `EditorView`. |
| plain chrome | `src/platform/editor_plain_chrome.*` | the core's own panels (Ui toolkit) |
| user maps | `src/platform/catalog.*` | `loadUserMaps`, `userMapStart` (rows for the Skirmish page and lobby lists) |

## Tools

Paint (Sand / Rock / Dunes class brush, size 1-8, variant tiles, borders recomposed; cliffs and other pieces are left
alone unless "Overwrite cliffs"), Spice (thin, thick, erase; only on sand), Pieces (cliff and border pieces of the
piece table), Tiles (any tile of the sheet, a stamp up to 8 x 8), Fill (flood fill of one class with ground or spice),
Eraser (terrain / spice / objects), Eyedropper (also Alt + click), Select (rectangle; drag an object to move it; Ctrl+C
/ X / V, Delete; paste follows the pointer, click or Enter places it, Esc drops it), Start position (up to 8; numbered
in row order), Worm spot, Spice bloom (5 / 10 / 25 / 50 / unlimited regrowths), Units and Buildings (missions: side,
type list of the side's house, facing; properties stealth / tagged / primary / no free harvester). The secondary
button removes an object in the object tools. Keys: one letter per tool (shown next to it), `[` `]` brush size, Ctrl
(Cmd) + Z / Shift+Z / Y / C / X / V / S / Shift+S / N / O, arrows scroll, wheel zooms at the pointer (Shift: pan),
middle drag pans.

Decorations (key D; docs/decoration-props.md): the wrecks, bones and ruins of the tileset as objects - click places
the palette's prop as its original tiles, a drag that starts on one moves it whole, R turns it to the next variant, the
secondary button removes it (clean ground). Saved as the original tiles; not repeated by symmetry.
Copy and paste (owner 2026-12-19): Select (M) drags a rectangle; Ctrl (Cmd) + C / X copy / cut it in any tool while
the rectangle is there (without one, Ctrl+C switches to Select and says how). Ctrl+V or a click on a copied part makes
it follow the pointer (the ghost), a click or Enter places it (one undo step), Esc drops it, R turns it a quarter turn
clockwise and F mirrors it left-right. A turned / mirrored part pastes the ground kinds through the paint brush (the
composer draws variants and borders again; cliffs and other pieces have no turned art and are left out), its spice on
sand and its objects with turned facings. The clipboard lives in the core, so a part copied from one map pastes into
the next one opened. Every copy / cut goes into the history (`src/editor/clips.*`: at most 20, most recent first),
shown in the palette's Copies tab as thumbnails with their size; a part can be kept as a named stamp ("Stamp name" /
"Keep as stamp"; Delete stamp), written to `<userMapsDir>/.stamps/NNN.d2kstamp` through the write gate and read at the
editor's start (all maps, all sessions). A stamp records its tileset: on a map of another tileset it is greyed and is
not pasted. The stamp file (`encodeStamp` / `decodeStamp`): "D2KSTAMP" 1, name, tileset, size, cells, objects; sizes
are checked before anything is allocated.

Symmetry: off, mirror left-right, mirror top-bottom, mirror both ways, half turn. Exact for ground classes, spice and
objects (a building is placed so that its footprint is the image; facings turn); pieces take the piece facing the
other way when the table has one, else they are not repeated; raw tiles are not repeated (the tool says so).

The border composer (the fallback of spec 6.3 until the generator's `composeBorders`): the cells of a rock or dune
area that touch the outside get the 1 x 1 border pieces of groups 3 / 4 by their 8 neighbours (sides 3 C E D, outer
corners 1 5 Z B, inner corners W R S F; checked against the original maps: the border cell lies inside the area). A
cell that no 1 x 1 piece fits (a one-cell sliver, opposite sides open) leaves the area.

## Files

Opening (owner 2026-12-19: "I can't open any map, only skirmish"): the Open dialog lists every source the game knows,
in groups: User maps (drafts too), Skirmish maps (MultiplayerMaps.ini order with their names, then any other `.MAP` in
`maps/`), the Atreides / Harkonnen / Ordos campaigns (by mission), Community campaigns (campaign: step), other
Community missions, and OpenD2K missions (`campaigns/`, e.g. the Emperor campaign on the player's own base maps; from
`Catalog::load` + `formats::findBuiltinMission`). A search field filters by name, stem, author and campaign; the
selected row shows a preview (`render::MapPreview` with the map's own tileset), its size, tileset, start positions and
where it comes from. Rows open by their exact files (`EditorScreen::openEntry`). Anything not a user package is a
foreign source: Save becomes "Save a copy" and the source is never written. A mission whose `.ini` names a mods folder,
a text table, colours or players file opens view-only.

Saving (spec 6.9): `<prefPath>/usermaps/<STEM>/data/Missions/<STEM>.MAP`, `_<STEM>.MIS`, `<STEM>.ini`,
`<STEM>.<lang>.ini`. The stem is made from the title (A-Z 0-9 _ -, at most 24), unique among user packages, the data
folder and the built-in missions, never an original name. The package is written into `<STEM>.part`, read back and
compared, then swapped in; the previous version goes to `<STEM>/editor/backup`. A killed save is put right at the next
start (`repairPackages`). The write gate (`WriteGate`) refuses every path outside the user maps folder and every
original file name. One-frame runs write nothing unless `--user-maps-dir` is given; the self-test uses a temporary
folder.

`[OpenD2K]` keys written by Save: `Kind` (Skirmish / Mission), `Players`, `Id` (random, a copy gets a new one), `BasedOn`
(a copy's source stem; information only), `Playable` (Yes / No: a draft is not listed outside the editor), `AppVersion`,
`Script=Basic` (the basic mission's template), `Description` (skirmish maps; missions use `[Basic] Briefing`).

Round trip: opening and saving without an edit gives the same bytes. `editor_test` checks every `.MAP`, `.MIS` and
`.ini` of the player's data in memory (2026-12-18: 362 / 368 / 327 files, 0 different); nothing of the game data is
written or committed.

Sizes: up to 128 x 128 in the original files (opens in Dune 2000 and D2kEditor). Above 128 (owner 2026-12-19: "why
can't I make maps bigger than 128?") the package holds an oversize `.MAP` (u16 width / height, the same cell layout; the
form the generator and `--map-file` already play, docs/large-maps.md) next to the same `_<STEM>.MIS` and `.ini`, up to
`min(1024, game::playableMaxAt(...))` (phones and TVs: their device cap); it plays in OpenD2K only (the check says so).
The OpenD2K map file (`.d2kmap`) can replace it later. New map: sizes 32 to that limit, presets 64 / 96 / 128 / 255 /
512 / 1024 (`kSizePresets`), the tileset and the kind. Resize (toolbar): width, height and where the old map stays
(nine anchors); cells outside are cut off, new cells are the first plain sand tile, objects whose anchor falls outside
are dropped; one `ReplaceCommand` ("Resize"), so Undo brings the old size back (`resizedDocument`, clips.hpp).

## Test

Test validates (errors stop it), writes a recovery snapshot to `.recovery/` and the document as a package to
`.test/<STEM>/`, frees the editor's art, and starts a normal game with `GameStart::contentOverlay` = that package and
`GameStart::editorTest`: a skirmish (your house, computer players, credits, tech level, AI Modern) or the mission (the
side to play, difficulty); "Reveal the map" optional. In the game: the pause menu's Quit reads "Back to editor", saving
and autosaves are off, the cheat menu is available. When the game ends (won, lost, left, or an error), the App returns
to the editor with the document, camera, tool and history as they were and a line saying how the game ended. A
single-player skirmish on an overlay map takes the tileset of the map's own `.MIS` (as multiplayer starts did).

`d2k --editor-selftest` (temporary user maps folder): opens the first map of every Open group (each non-user map as a
foreign source), paints the demo map with the tools, tests it for 200 ticks, comes back, exits 0 when the document is
unchanged. `D2K_EDITOR_SELFTEST_MAP=large` tests a painted 512 x 512 map instead and `generated` a generated 96 x 96
map; both are saved, reopened and compared before the Test. `D2K_EDITOR_SHOTS=DIR` saves `test-game.bmp` (tick 150) and
`after-test.bmp`.

## Validation (spec 6.12)

Errors: a skirmish map without 2 to 8 starts; a worm spot or bloom not on sand; a unit on a cell it cannot use, a
building over the edge or over another building, a unit / building without a version for its side's house; more than
1000 objects for a side; tiles outside the tileset; a size this version cannot save; a start where the base cannot be
deployed (a 3 x 3 buildable yard on the flag or a neighbour, not in the top two rows or the last two); starts that
vehicles cannot reach from each other. Warnings: little room to build at a start (fewer than 150 buildable cells joined
to it, or no 6 x 6 block); more than 30 blooms; a skirmish map with events, or with units / buildings; a mission whose
player side has nothing, no other side with objects, no Win or no Fail event. Notes: where the map works (the original
game needs exactly 8 starts and BLOXBGBS for skirmish maps; community encodings and tile bits; above 128 OpenD2K only).
All 26 original multiplayer maps pass without an error.

## Sharing

`kNearCopyUnchangedPercent = 95` (owner 2026-12-18): a user map is compared tile by tile (tile word and special) with
every original map of the same size in the player's data; when `unchanged * 100 > cells * 95` it is still the original
and is never offered in a lobby ("You changed 3% of this map; change at least 5% to share it."). Up to 95 % unchanged is
the player's own map. Exact copies are never sent either. The test reads only the cells, never `BasedOn=` or any text.
`loadUserMaps` marks such maps `shareable = false` with the message; the lobby groups use it.

Share... (toolbar, owner 2026-12-19): the platform measures `ShareInfo` (saved user map without unsaved changes, not a
draft, the near-copy test above with the original's name and the changed percent) and the dialog says which of them
stops the sharing ("You changed 3% of this map; change at least 5% to share it.") or that the map can be shared. It
also says that shareable user maps are sent in a multiplayer lobby automatically. Upload... opens a
[workshop](workshop.md) preview of the saved map. The player can save a portable file there, or confirm
permission and publish it when the site is available. When the workshop would decline the map (a start without room for a
base, a hidden character, a web address in a text), the Share dialog names the place and Upload... stays off.
Export... (only when shareable) asks for a folder with the system's folder dialog (`SDL_ShowOpenFolderDialog`)
and copies the package's game files to `<folder>/<STEM>/data/Missions/` (`exportPackage`: a new folder, `_2` ... when
taken, never an original name, nothing overwritten).

## Generator (owner 2026-12-19: "the Generate button is not available")

`src/editor/mapgen_backend.*` implements `GeneratorBackend` over `src/mapgen` (docs/map-generator.md); the screen
installs it in `GeneratorHost`. The Generate dialog's fields: Style (Classic, Open desert, Broken land, Highlands, Spice
rich: sets the sliders), Width and Height (32 to the save limit), the generator's own rows (tileset, seed, the terrain
and resource sliders, players, layout incl. the six fair ones, start room, Start kit = MCV + army / Outpost / Base /
Full base, works in the original game), the map code (typing a code makes the same recipe) and a note that filling
only a selected region is not supported by the generator yet. Field ids 1900 to 2999 belong to the backend
(`kGeneratorFieldFirst` / `Last`). Each change restarts a background run (std::async; the newest recipe wins); the
finished map is the preview (`mapgen::overview` as a picture, the report's lines: size, starts, blooms, worm spots,
shares, one land, works in the original, problems, the map code) and is what Generate takes. Generate on a map with
unsaved changes asks first (Replace); the result is one `ReplaceCommand` with `[OpenD2K] MapCode=` and the generator's
sidecar keys; a tileset change loads that tileset's art (also after Undo). Check map adds `mapgen::check`: its problems
as warnings ("Playability check: ...") and a note with the buildable / spice shares and the starts.

Text size (owner 2026-12-19): the plain panels take `chromeScale` = the UI scale setting (Auto: by the window height in
points, as the Enhanced in-game UI) times the display's pixel density / 1.5; every text (palette names, check list,
tools, status, dialogs) is a multiple of it, the check list and info lines wrap, and the toolbar shrinks its text
before it cuts a button off.

## Basic mission (0.0.7)

Map tab, kind Mission: the player's side; per side in use the house, credits, tech level, computer player on / off (a
block that was never set up gets the engine's own InitAI defaults) and team (equal teams are allies). Unless the
mission has its own script, the editor writes one rule as vanilla events: Mission Win when every enemy side's base and
units are destroyed, Mission Fail when the player's are (`[OpenD2K] Script=Basic`). A mission with its own script keeps
it byte for byte and shows a summary. Once the player edits the events in the Mission tab the key becomes
`Script=Custom` and the template is never rewritten again (the house / credits / tech / computer rows still work).

## Mission events (the mission layer, creator tools track 2; owner 2026-12-19)

The Mission tab (palette tab 3) lists the mission's events as sentences, in the order they run: "When side 2
(Harkonnen) has no buildings left and side 2 (Harkonnen) has no units left: the player wins the mission", "When the
game time reaches 5:00: show the message "..."", "When the game time reaches 0:10: reinforcements for you (Atreides)
arrive by carryall at (7, 9): 2 x Combat Tank (then guard)". Below them the conditions (numbered C0, C1 ... as in the
file; a Flag is "flag #N", N = its condition number). Click a row to edit it:

- events of the original game: reinforcements (carryall; units, landing place, then guard / attack / retreat / stay),
  units appear (spawn), starport delivery, show a message, win, lose, reveal the map (radius 1-7), show / hide the
  mission timer, change allegiance, computer goes berserk, set a flag, set starting credits / tech level / unit build
  rate / building attack rate, do nothing; the conditions attached to each (up to 12, each with NOT);
- conditions of the original game: side has no buildings / no units left, game time (after / before / exactly at /
  every; times as m:ss, 25 ticks per game second), repeating interval, player sees a tile, side has a building / a
  unit, player has credits, side's losses, flag;
- with the community patch format: units / buildings of a side (or any side) in an area, at least / exactly N; "only
  once" and "any condition is enough" on events;
- every other record (the community patch's 200+ extended types) is shown as "community event 23 (Add unit), side 1"
  and edited as raw fields (type, side, x, y, value, amount, arguments, the 25 data bytes in hex); nothing is dropped.

Places are picked on the map ("Pick the place on the map": a click; "Drag the area on the map": a rectangle; Esc or the
secondary button cancels); while the tab is open the map shows the points (E3), reveal radii, revealed tiles and areas
(C2), the selected one brighter. Message texts are the mission `.ini` `[Text] <id>=` (what the community patch and
OpenD2K show in place of the game's text <id>), per language in the `<stem>.<lang>.ini` overlays (language tabs EN ...
NL); a new message takes the smallest free id from 1, as the community missions do. "Test the mission" is the Test
button. Every change is one undo step.

Saving: the records go into the `.MIS` (`MisImage::setRecords`): an untouched mission keeps every byte; slots past the
old count stay as they were; only slots freed by a deletion are cleared. A mission that needs more than 64 events / 48
conditions, an area condition, or "Use the community patch format" becomes the extended format (the 68066 original
bytes unchanged, the extended part appended: 143014 bytes). In the community format deleting is allowed for the last
record only and moving is off (its events refer to each other by number). `editor_test` reads every `.MIS` of the
player's data through the model and writes it back: 368 files (45 extended), 0 different (2026-12-19).

Checks (Check map, spec 6.12): an event / condition that refers to a missing condition or side, a place outside the
map, a unit / building type the tables do not have, a type the original game does not know (original format), a
reveal radius above 7, a timer that repeats every 0 ticks, more records than the original holds (errors); a side that
has nothing on the map, an event with no conditions (it runs every tick), a win that needs the player's own side
destroyed, a flag no event turns on, no reachable win event, a message with no text of the mission (warnings); the
community format (a note: OpenD2K and the patched game, not the original 1.06).

### For Astra (the chrome): what the Mission tab added to `ui_model.hpp` (all appended; nothing changed)

- `EditorModel::paletteTab == 3` (the fourth tab, "Mission"); `EditorModel::scriptRows` (`ScriptRow`: id, text, tag,
  selected, generic, problem, header), `scriptFields` (ordinary `Field`s, sent back as `FieldChanged`; ids 800-999),
  `scriptButtons` (`ToolInfo`, sent back as the new `EditorAction::ScriptButton` with the id), `scriptMarkers`
  (`ScriptMarkerModel`: the overlays for a legend; the core's view draws them), `pickHint` (non-empty while the next map
  click / drag picks a place), `scriptSummary`.
- `EditorAction::ScriptRow` (select: id = `kScriptEventRow | i` or `kScriptConditionRow | i`) and
  `EditorAction::ScriptButton` (appended to the enum, so the old values are unchanged).
- A `LocalizedText` field (the message) uses the existing `EditorAction::Language` for its language tabs.
- Choices of the "(remove)" / "(detach)" kind are the last entry of a unit / condition choice.
- `EditorServices::translate` (the core's sentences are translated text, like `where`).

## Start kits on mission flags

1. In a desktop mission, press **A**. With **Flag only** selected, place a start flag on clear ground.
2. In **Objects**, choose **MCV + army**, **Outpost**, **Base** or **Full base**. Choose the receiving
   side and set **Starting units** from 0 to 10. **House** and **Tech level** edit the side itself.
   The four skirmish houses are supported. A low tech level can limit a kit even on a large rock shelf.
3. Hover over the numbered flag. Amber footprints mark buildings and cyan marks show the army.
   Check the preview for missing buildings. Terrain, space, tech and prerequisites affect what fits.
4. Click to replace just that flag. Undo restores the flag and removes the entire placement. Right-click
   to return to **Flag only**. Save a copy or choose **Test** to play it.

Kits use the [skirmish placement rules](map-generator.md#ready-bases-spec-67-and-the-owners-full-base).
The preview protects existing objects, other flags and spice. A unit that would share a cell moves to a
nearby free one for the map file. A blocked start leaves the map intact. Symmetry does not duplicate
a kit. The resulting objects can be selected and moved like any other mission buildings and units.
Basic missions update their victory conditions. Authored scripts stay intact. Skirmish flags still
mark start positions for the match setup.

## Desktop workspace

Use the left toolbar to pick a tool and the right panel to set the brush or edit map properties.
Click or drag on the overview to move the camera. Click an issue to jump to its location.
Switch languages on the Map tab to add a translated name, author or description.
Click a numeric value to type it, or use the step buttons. Enter commits a field. Escape discards its edit.
The text controls support selection, clipboard shortcuts and input method composition.
In Open, choose a source and filter its list. Double-click a visible result or select it and press Open.

The shared text controls live in `Ui`. Set `D2K_EDITOR_PLAIN=1` to compare with the plain panels.
`editor_ui_test` exercises the desktop layout, actions, text controls and package list.

## Playing saved maps

After leaving the editor, look for **User maps** in Enhanced Skirmish or **User missions** on the mission
list. Drafts stay in the editor. A playable map with too few changes for sharing remains available locally.
The host can choose eligible packages in the corresponding lobby groups. An installed map takes priority
if a package reuses its name. The host checks the map against the version scanned for sharing and uses
the existing verified lobby transfer. If the file changed on disk, reopen the editor and return to the menu
to refresh the list. Neither the lobby messages nor a saved game contains a path to the host's folders.

Interface additions of 2026-12-19 (all appended; old chromes keep working): `IconRef::Picture` with the ids
`kPicBrowserPreview`, `kPicGeneratorPreview`, `kPicClipBase + clip id` (drawn by `EditorView::drawIcon`); symbols
`kSymResize`, `kSymShare`, `kSymClipboard`; `Dialog::Resize`, `Dialog::Share`; `Dialog::search`, `Dialog::preview`,
`Dialog::previewLines`; `EditorModel::clips` (groups "Recent copies" id 1 and "Stamps" id 2), `clipFields`, `pasting`,
`canShare`; actions `Resize`, `Share`, `Search`, `ClipItem`, `StampSave`, `StampRename`, `StampDelete`, `ClipRotate`,
`ClipMirror`, `NewSeed`; toolbar buttons `kBtnResize` (1010) and `kBtnShare` (1011); dialog buttons `kBtnExport`,
`kBtnNewSeed`, `kBtnReplace`; fields `kFieldNewPreset`, `kFieldResize*`, `kFieldStampName`, `kFieldStampKeep`,
`kFieldBrowserSearch` and the generator's 1900-2999. Fake models `resize` and `share`; the `new-map` fake has the
presets. Screenshot stages of the real core: `D2K_EDITOR_STAGE=new|large|resize|share|share-saved|share-copy|
generator|copies|browser[:SEARCH[:ROW]]` with `--menu-page editor` (`D2K_EDITOR_DEMO=1`).

## Not yet (E5 and later)

`.d2kmap` and sizes above 128 (large-maps plan Tasks 9-10); the generator backend (branch generator-007: implements
`GeneratorBackend`); `mapgen::check` and `composeBorders` taking over the editor's checks and composer; the preview as
a check (objects the setup refused); a far-zoom overview drawing; Resize / Shift; Change tileset; per-slot ownership of ready bases; props;
a dedicated touch layout. The editor package filter and the general transfer rules are separate checks.
`.d2kmap` (large-maps plan Tasks 9-10; maps above 128 are oversize `.MAP` files until then); the generator filling a
selected region (`scatter` / `stamp` are not in the generator yet); `composeBorders` taking over the editor's composer
and `mapgen::check` replacing the editor's own deploy / room / one-land rows (today both run); the preview as a check
(objects the setup refused); a far-zoom overview drawing; Shift; Change tileset; per-start ready-base objects; props;
in the mission layer: the AI settings per side, the briefing editor's picture book, IF / loop blocks of the community
format as nested rows, a "happens once" helper for the original format (a flag + Set Flag pair); the lobby's content-based exact-copy rule (today: by file name) and sending packages; sharing on
opend2k.com.
