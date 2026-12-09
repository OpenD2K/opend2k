# Changelog

All notable changes to OpenD2K. Versions follow `MAJOR.MINOR.PATCH`; while the major version is 0,
any release may change settings or save games (old saves keep loading where possible).

## Unreleased (0.0.6)

### Added
- **Russian without any download** (the owner, after a Russian streamer's language list showed no Russian at all: he had
  no translation folder, no Russian PS1 disc and no AI voices): the language list always offers **Русский**, like
  Українська - OpenD2K's own Russian text now ships with the game on every platform (desktop, macOS app, iOS, tvOS,
  Android), with English speech and cutscenes, also in Graphics: Original (OpenD2K's own Cyrillic letters). With the
  optional Russian AI voices installed, Русский speaks with them: the former *Русский (AI, оригинальные голоса)* entry is
  now this one (saved `ru-ai` settings and `--language ru-ai` keep working; the code is `ru`). Русский (перевод) and
  Русский (PS1) are unchanged and show up when their files are there.
- **Health bars: Selected + hover** (TAK02, Discord #suggestions): a new choice for Options, Graphics, Health bars (also
  the in-game Health row) - bars stay hidden except over selected units / buildings and the unit or building under the
  mouse pointer, Tiberian Sun / Red Alert 2 style (nothing under the shroud, no cloaked enemies). Enhanced and 3D; the
  other modes are unchanged. settings.ini `healthBars=hover`, `--health-bars hover`.
- **Double-click selects: On screen / within 5, 10 or 15 cells** (TAK02, Discord, World in Conflict style): Options,
  Controls. A double-click (touch and gamepad: double tap) on an own unit selects the units of its type on the screen
  (as before, the default) or only those within that many cells of it, on screen or not. Shift + double-click still
  takes the whole map. settings.ini `doubleClickSelect`.
- **Box select harvesters: On / Off** (l0cal, Discord; Deimos_Fresh, YouTube): Options, Controls. Off: a selection box
  that also catches other units leaves the harvesters and MCVs out; a box with only harvesters / MCVs still takes them.
  Modern controls' box (2D and 3D) and the touch / gamepad box; the Original controls' box stays the 1998 one.
  settings.ini `boxSelectHarvesters`.
- **Drag scrolling: Grab / Push** (a ModDB guest, 2026-12-07; older wishes "reverse mouse scrolling" and "right-mouse
  map scrolling like C&C"): Options, Controls. Grab (the default) = the map follows the pointer while the right button
  is held; Push = the view scrolls in the drag's direction, faster the farther the pointer is from where the button went
  down (Command & Conquer style; the Scroll speed setting scales it). settings.ini `dragScroll`.
  All four are presentation / input only: no change to the simulation, saves or multiplayer rules.
- **Infantry size 0.5x** (onewayplay7437 and WindzSkyz, YouTube): Options, Graphics, Infantry size now goes down to half
  size (0.5x / 0.8x / Original / 1.25x / 1.5x; `--infantry-scale 0.5`). Enhanced and 3D, render only.
- **The Emperor campaign on the territory map** (owner idea): the Emperor button on the house-selection page now opens
  the original campaign flow, like the three Houses - the map unfolds, you pick the next territory on the map of Arrakis,
  read the picture-book briefing, fight, see the score page and return to the map. The Emperor's territories are filled
  **violet** (the player's own region pictures recoloured at run time; nothing new is shipped), with violet arrows over
  the next target and a violet score page. Nine steps across the map, one territory each, from the deep desert in the
  middle (E1) to the final stand back in that same region (E9), while the Houses' own war moves around it
  (docs/emperor-campaign.md section 12; the table is data in `campaigns/emperor/campaign.ini`). Saves on the map,
  Load, the score page and high scores work as for the Houses, in Graphics: Original and Enhanced. The mission list
  stays for replays (Select mission -> Emperor tab; Original: Select Mission -> Community).
  Reworked after the owner's play-through (2026-12-07): the Emperor's regions now stay violet to the end (no House
  retakes one), the Houses only expand next to their own lands, a captured region shows its old owner until the violet
  fades in over it, and the violet keeps growing until only the Houses' start regions are left before E9. After E9's
  score page a **final map** turns all of Arrakis violet before the credits. The map has **announcer lines** like the
  original's, OpenD2K's own wording, one per step plus the final one ("Arrakis belongs to the Emperor."), in English,
  Russian, Ukrainian, German, French and Spanish (text-to-speech, the Emperor campaign's voices).
- **Українська (Ukrainian)** (contributed by nitogel, GitHub PR #70): OpenD2K's own Ukrainian text for the game (with
  our own short briefings for all 27 campaign missions and descriptions of all units and buildings), the Enhanced / 3D
  interface with every option description, and the Emperor campaign. Options -> Language, or `--language uk` (`ua`
  works too). The original voices and the cutscenes stay English; Graphics: Original and the original-style pages in
  Enhanced draw the Ukrainian letters with OpenD2K's own Cyrillic bitmap glyphs (below). The Emperor campaign's announcer and unit replies speak Ukrainian (Piper TTS, voice uk_UA-ukrainian_tts-medium, CC0 dataset; generated by nitogel). Shipped on every platform (Windows, macOS, Linux / Flatpak, iOS, tvOS, Android).
  docs/languages.md "Українська".
- **简体中文 (Simplified Chinese)** (contributed by zhouyq, GitHub PR #72): OpenD2K's own Simplified Chinese text for the
  game (the original campaigns' briefings and messages as our own Chinese summaries, unit and building descriptions), the
  Enhanced / 3D interface with every option description, the original-style pages of Graphics: Original, and the
  Emperor campaign. Options -> Language (also offered on the first-run data page), or `--language zh-CN`. The
  Chinese characters are drawn with the bundled Noto Sans SC font (SIL OFL 1.1, `assets/lang/zh-CN`), also over the
  original bitmap fonts; voices and cutscenes stay English. Names, save descriptions, chat and room titles may now use
  any Unicode text: player names, chat and room titles go over the network as UTF-8 (clipped at a character boundary);
  ASCII and Western European room passwords stay compatible, other non-ASCII passwords need 0.0.6 on both ends.
  Old saves and names in the old code pages still load and show. Shipped on every platform (Windows, macOS, Linux /
  Flatpak, iOS, tvOS, Android). docs/languages.md "Simplified Chinese".
- **Nederlands (Dutch)** (owner, who lives in the Netherlands; tester X3M, Discord): OpenD2K's own Dutch text for the
  game (our own short briefings for the campaign missions and our own unit / building descriptions; the interface-type
  game strings translated), the Enhanced / 3D interface with every option description, and the Emperor campaign
  ("De Verborgen Hand"). Options -> Language -> Nederlands, or `--language nl`. Graphics: Original draws it with the
  game's own bitmap fonts, which have the accents (ë é ï). Voices and cutscenes stay English. Term list:
  `assets/lang/nl/glossary.tsv` (spice = "specerij").
- **Cyrillic in Graphics: Original without the Fargus files** (owner idea, for the Ukrainian translation, GitHub PR
  #70 by nitogel): OpenD2K now draws its own Cyrillic bitmap letters (Russian А-Я а-я Ё ё, Ukrainian Є є І і Ї ї Ґ ґ,
  № « ») in the style of the game's text font and of its coloured message font, and adds them to the player's own
  fonts at load time. Russian text in Graphics: Original no longer falls back to English when the Russian translation
  folder is missing, and without it Ё ё are drawn as such (the Fargus fonts have no Ё). The glyphs are our own pixel art (`assets/fonts/cyrillic/glyphs.txt`,
  GPL-3.0-or-later); nothing of the original fonts is copied. With the Fargus folder its fonts are used as before;
  English, French, German and Spanish are unchanged. docs/languages.md "Fonts".
- **Starport order limit** (game rule; requested by Duke Falcon, forum.dune2k.com 2026-12-08: "the six unit limit is a
  burden"): Original (6) / 10 / 15 / 20 / Unlimited units per starport order. The per-type stock (0..5) is unchanged, so
  a higher limit matters when several types are in stock; Unlimited stops at 40 (every unit the 8 starport types can
  hold, one full frigate). The computer players follow the same limit (their purchase may take all 8 types above 6).
  The Enhanced starport panel shows the units picked / the limit; the Original page greys its icons when the limit is
  reached. Original (6) in every preset (a balance change); Options -> Game rules, the skirmish lobby and a multiplayer
  lobby rule (protocol 24). Save version 21 (older saves load; a game with 6 saves as before).
- **Wall repair** (game rule; requested by Wolfblade, Discord #suggestions "Wall repair"; the C&C-style replacement
  suggested by TAK02): repair mode works on your own walls, at the normal building repair rate of the original
  (Model_RepairBuildings: `((cost * BuildingRepairValue) >> 1) / maxHP` credits, at least 1, per 12 HP every 8 ticks -
  for a 2000 HP wall of cost 20 that is 1 credit per step, about 117 credits from 30 % to full), and a finished wall
  placed from the sidebar on one of your damaged walls restores it to full health (the built wall is used up). Off in
  the Original preset (walls cannot be repaired, bit-exact), on in Enhanced / 3D; Options -> Game rules, the skirmish
  lobby and a multiplayer lobby rule (protocol 23). The computer players' repair pass may include their walls too. Save
  version 20 (older saves load). A wall repairs at its own price: a full repair costs at most what a new wall costs (20 credits).
- **Your house** (requested by Luca, Discord #suggestions "faction choice versions"; TAK02 commented): play a mission or
  a whole campaign with another of the three great houses. Enhanced briefing page: "Your house" next to "Play as";
  Graphics: Original custom / community pages: a "House: <house>" button; the campaign's "Do you want to play House
  X?" page: "Play as: <house>" under Yes / No for the whole campaign (kept from mission to mission and in saves; the
  territory map and score page show your house). An enemy that had your house takes the mission's house in exchange,
  and the house-only units the mission gives you become your house's (O6V1 as the Atreides: the Deviator delivery
  brings Sonic Tanks; Raider <-> Trike, Fremen <-> Saboteur, the palaces, ...; table in docs/play-as.md "Your house").
  Single player only; the mission's own house is unchanged and bit-exact. `--your-house atreides|harkonnen|ordos`.
  Save version 19 (older saves load).
- **Zoom-out limit** (requested by Nixon, Discord #suggestions "Limit Zoom-out in Campaign"; Polf-h7t, YouTube; made an
  option rather than a fixed change after TAK02's point that some players like the wide view). Options -> Graphics ->
  Zoom-out limit, Enhanced and 3D: **Free** (as before), **Wider** (1.5 times the original view across, about 22 x 18
  cells) or **Original** (the battlefield of the 1998 game: its 640x400 screen minus the sidebar, about 15 x 12 cells).
  The limit is an amount of map, so a 4K screen sees no more than a laptop at the same setting; in 3D it caps the
  camera's ground footprint and keeps the camera from tilting far towards the horizon (Wider: 55 degrees, Original: 45).
  The 3D Classic preset now uses Wider; the Enhanced and 3D presets stay Free. Camera only (no game rule; the minimap
  frame follows). docs/enhanced-graphics.md, docs/3d-mode.md "Zoom-out limit".
- **Receive files over Wi-Fi with a QR code** (owner idea; first for the Apple TV, which has no Files app or USB).
  Data page -> Receive files over Wi-Fi, on every platform: the screen shows a QR code and the address of a small
  upload page; open it with the phone's camera (or type the address in a browser on the same Wi-Fi) and send your own
  game installer (.exe), original CD image (.iso), PS1 disc (.cue + .bin), cutscenes (.vqa) or saved games (.sav).
  The files go to the same importers as the file dialogs, with the progress and the result on both screens; the page
  also lets you download your saves as a backup. It only runs while the page is open, every opening has a new random
  code, only those file types are accepted and a save never replaces another. Apple TV and Android TV show the page
  by themselves while no game data is set up. QR codes: Project Nayuki's QR Code generator (MIT). docs/wifi-receive.md.
- **Stereo 3D (VR), first step** (requested by PKgamer425, GitHub #31 / discussion #26; rodion-dolin, discussion #26;
  JinXter, Discord). Options -> Graphics -> 3D -> Stereo 3D (VR): the 3D battlefield is rendered once per eye (real
  geometric stereo, not a depth-buffer trick) as side by side, side by side with the true aspect, or top-bottom, for
  3D TVs, SteamVR's theatre screen in SBS mode or cross-eye viewing. Sliders for eye separation, convergence and world
  scale (miniature diorama to life size), and Swap eyes. The interface is drawn into both eyes at screen depth and the
  mouse works in either half. Graphics: 3D only, off by default. The Quest 3 stereo window and a native OpenXR mode
  come later. docs/3d-mode.md "Stereo 3D (VR)".
- **Gamepad and TV remote controls** (requested by edemirkan, GitHub #35). Play a whole mission or skirmish with a
  controller, menus included (docs/gamepad.md): a cursor on the left stick (speeds up, slows over units, edge push
  scrolls), right stick scroll, LT / RT zoom, A select / order / box / double tap for all of a type, B
  cancel / deselect, X repair / sell mode, D-pad control groups 1-4 (tap, tap again centres, hold assigns), Start menu
  (hold: tactical pause), R3 repeats the last build. **Y opens the build panel** like the PlayStation version: a
  highlight walks the sidebar (Enhanced and Graphics: Original), A builds (+1, held: more), X one fewer / hold, RB + A
  build forever, LB / RB tabs; the sidebar is half transparent over the map while you play with a gamepad, solid in
  the panel. **LB holds a command ring**: Guard, Scatter, Attack-move, Stop, Deploy, Force fire, Force move, Repeat
  build. Button hints show your controller's own symbols (Xbox, PlayStation, Nintendo). The last device you touch wins:
  the mouse works exactly as before. Options -> Controls -> Key bindings has a Gamepad column (presets Default and
  PS1-style with L1 + face buttons for teams) and TV mode (larger panel, cursor and hints). Android TV: the app is on
  the TV home screen with a banner; air-mouse remotes open the ring with a long OK and their Back button deselects
  first.
- **Gamepad build ring** (owner idea): hold RB (R1) for a radial menu of what the sidebar can build, drawn like the
  command ring: Units first, D-pad up / down switches to Buildings, Special (palace weapons, upgrades) and the Starport,
  D-pad left / right shows the next 8. Each slot has the sidebar's icon, price, queue count and build progress (greyed
  like the sidebar; the price red when the credits do not cover it). Point with a stick: A = +1 (held: more), X = one
  fewer / hold, Y = build forever (Extended queue) or the starport's Purchase; a ready building starts its placement
  when you let go of RB (or press A). Same clicks as the sidebar, so nothing changes for saves or multiplayer. The
  precision cursor is gone from the Default layout (the analog stick is already slow when pushed a little); the
  PS1-style layout keeps R1 = slow cursor and opens the build ring with L3. docs/gamepad.md "Build ring".
- **Screen layout: TV** (owner, tested on an Android TV): Options -> Graphics -> Screen layout (was "Touch UI") is now
  Auto / Phone / Tablet / TV. TV = the normal layout with TV-mode sizes and no on-screen touch buttons (they appear only
  if the screen is actually touched); Auto picks it on Android TV and Apple TV (a 1080p Android TV used to get the
  phone layout).
- **Gamepad: option descriptions on demand** (owner, tested on a TV): with a controller the description of the focused
  option shows only while you hold Y / Triangle (a hint says so); the Siri Remote gets a short line at the bottom. The
  mouse keeps the hover descriptions.
- **Key bindings: rebind every battlefield key** (requested by WindyQ / AlphaZeroQ, GitHub #41; JosephD2K, YouTube; a
  ModDB guest asking for WASD). Options -> Controls -> Key bindings (Enhanced main menu and in-game options) lists every
  action - orders, interface keys, camera scroll, 3D camera, control groups - with two keys each: click, press the new
  key, Esc cancels, Backspace clears. Keys used twice are found per context (battlefield / 3D camera / groups) and you
  can swap, clear the other or keep both (marked red). Presets: Default (as before, per mouse controls), Original,
  Modern and WASD (W A S D scroll the camera; Stop moves to Z, Deploy to F, Attack-move to C); Reset to defaults. Saved
  in settings.ini; with nothing changed every key works exactly as before. Control groups now follow the physical digit
  row (they also work on AZERTY keyboards).
- **Offline team skirmish: you + computer allies vs computer enemies** (CTLN7, Discord). The Enhanced skirmish lobby
  has a Players table: your team, and for each computer player its house (or Random), colour (or Auto), team and AI
  difficulty. The multiplayer lobby's computer rows get the same house / colour / difficulty choices, and the host
  can start alone when the players form at least two sides that fight. Allies never attack each other; you win when
  every enemy team is beaten. The original skirmish (no teams, one difficulty) plays exactly as before; the Graphics:
  Original Practice page is unchanged. Save version 17, multiplayer protocol 20.

### Changed
- **Android on 32-bit devices** (many Android TVs, e.g. a TCL Smart TV Pro): the APK also carries armeabi-v7a.
  Saves and multiplayer are the same on 32 and 64 bit (two save fields had a pointer-size type); checked with the
  simulation test, game_test and a 32-bit vs 64-bit multiplayer game (docs/android.md).
- **Players with the original 1998 CD (version 1.00) can play online with 1.06 / Gruntmods players**: OpenD2K plays the
  CD's data with the 1.06 rules (Options -> Game rules -> "Game rules (1998 CD data)": Auto = 1.06 in skirmish and
  multiplayer, the CD's own 1.00 in the campaign; 1.00; 1.06) from its own table of the 1.06 values - the faster
  trike / raider / quad and light factory, the Fremen weapons, Devastator range, and the Grenadier, Stealth Raider and
  multiplayer Sardaukar (drawn from the redesign art pack, or stand-ins from the original art). The result is exactly
  the rules Gruntmods 1.6.7 players have (with the Gruntmods Edition's map-special entries and skirmish mission:
  thanks to its team), so the lobby lets them play together. The data page and the lobby say when game data
  version 1.00 is the reason two players cannot play. Saves record the choice (save version 18). docs/cd-vs-106.md.
- **Faster, lighter game (code contributions by morfidon, GitHub #52-#64)**, no change to how the game plays (the
  simulation and save files stay identical): splash damage skips buildings out of reach, Modern movement reuses its
  route search buffers, faster save writing; 3D: model draws batched, terrain culling buffers reused, the SSAO depth
  reused for cinematic smoke, tile uploads skipped where unused; Enhanced: bloom downsampled in two passes, one minimap
  rebuild per frame. Multiplayer: round trip and jitter kept paired for the input delay, less duplicate relay traffic,
  fast resend of lost file chunks, network games stay responsive in a background window. Server: rooms indexed and the
  public room list cached.
- **No more download links for the game data** (morfidon's question, GitHub #68): the data page, the welcome page,
  the README and the docs no longer link to or recommend a download of Dune 2000 or its cutscenes (the "Get the free
  Gruntmods Edition" and "Get cutscenes" buttons are gone). OpenD2K still reads the same data: the original CD, an
  installed game, the Gruntmods Edition and cutscene installers, .VQA files and PS1 disc images.
- **Packaging**: Windows / Linux packaging fails when a campaign file is left out (0.0.5 shipped the Emperor campaign
  without its maps there; erenard, GitHub #65, fix by akiamuradev #66), and Android ships the built-in campaigns.

### Fixed
- **Spanish: "MISIÓN CUMPLIDA"** (reported by corral1976, GitHub #74): the original Spanish art (`ui_SPA.r16`) spells
  the mission-won banner "MISIÓN COMPLIDA". The player's own banner is corrected in memory when it loads (the O becomes
  a U, drawn in the frame's own colours; only the exact original frame is touched, game files are never changed), in
  Graphics: Original and Enhanced.
- **The Raider's description in the Ordos mission 2 briefing** (reported by Luca, Discord): the original page
  (`lo2mis2.uil`) asks for the text "B_raider" while Text.UIB has "B_Raider"; the original's text lookup ignores case,
  ours did not, so the page showed only the title and the picture. The briefing pages now look up their text the same
  way, in every language. (Ordos building no Missile Tank is original: the 1998 rules give it to the Atreides and the
  Harkonnen only; the Ordos get the Deviator.)
- **The territory map's Next button no longer skips missions** (reported by Nixon, Discord #suggestions "Campaing
  rewind": "I can complete missions by pushing 'Next' button"; l0cal: "you have to play at least the final mission to
  complete the campaign"). The original's Prev / Next step through all nine maps without a check; now Next goes no
  further than the furthest map you reached by winning (or by loading a save), Prev back to any earlier one to replay
  a won mission. The button that cannot step is greyed out. Kept per campaign in `campaign_progress.ini` next to
  settings.ini. All four campaigns.
- **A carryall could be selected** (owner, E9V1: a box over freshly delivered Sardaukar also took the landed
  reinforcement carryall). The Modern click / box select (also the 3D box, double-click, touch and gamepad, which end
  there) took every live own unit; it now skips what the original never lets you select (carryall, frigate,
  ornithopter, Death Hand, sandworm, bird; carried / flying units), through one shared check (`render/selection.hpp`)
  that control groups use too. The Original box select already skipped them. UI only: the simulation is unchanged.
- **Ukrainian: the Emperor's announcer and the Sardaukar spoke English** (owner). The Emperor uses the Harkonnen
  advisor from the player's game data, which has no Ukrainian speech, so the shipped Ukrainian Emperor announcer
  (`campaigns/emperor/voice/uk`) was never played. With Ukrainian speech the Emperor now takes that announcer (any event
  it lacks: the Harkonnen line), and the Sardaukar answers with the Ukrainian trooper lines. Russian, German, French
  and Spanish are unchanged (their game data speaks those languages).
- **Clicking a driving MCV to deploy it moved it somewhere else** (X3M, Discord): the sprite of a moving MCV covers more
  than the one cell it holds, so a click on its body often hit the next cell and became a move order there (Original
  controls) or only re-selected it (Modern controls). With the Enhanced / 3D presentation or Unit movement: Modern, a
  click on the body of a selected MCV (or another deployer) now deploys it where it stands. Graphics: Original with the
  original movement keeps the original's exact click.
- **Carryall hovering for ever over a building with a harvester** (Module and Random Bystander, Discord): a carryall
  delivery (a harvester reinforcement, the free harvester of a refinery) whose drop point had become an exit tile of
  your own building (a factory exit, a repair pad) went down, waited, climbed and tried again until the building was
  destroyed - the original game does the same. With the rule "Retry blocked deliveries" on (renamed from "Starport: retry blocked deliveries") (Enhanced / 3D
  presets) it now drops the units on the nearest free ground. In co-op, the replacement harvester of a partner's
  refinery is delivered to its dock again (it was aimed three rows lower). Multiplayer protocol 21.
- **Buildings missing in Enhanced with game data from the original 1998 CD** (GitHub #69 by revanmj; also Jaypers in #7): the CD's 1.00
  data numbers its sprite frames differently from 1.06 (one unit art, two projectiles, one animation and three unit
  icons fewer), so the redesign art pack looked up the wrong frames for every building. The frame numbers are now
  mapped onto the pack's (render/data_frame_layout.hpp); Gruntmods / 1.06 data is unchanged.

## 0.0.5 — 2026-12-06

### Added
- **New barracks for the Atreides, Harkonnen and Ordos** (3D Reimagined and Enhanced 2D; TAK02 and Qbert on Discord,
  darthskarr8975 on YouTube asked for barracks that show the house animal): rebuilt from scratch as sculptures - the
  Atreides white eagle with spread wings on a domed ivory hall, the Harkonnen ram's skull with glowing horn veins on an
  armoured hall, the Ordos golden serpent on a teal enamel hall. 3D Building life: glowing eyes (`eye*`), waving
  house-colour flags (`flag*`), the ram's nostril steam when a soldier is ready, braziers, lamps and searchlights at
  night; a damaged model below half health (`KEY_damaged.glb`, also the Enhanced 2D damaged frame); in Enhanced 2D the
  door and path are drawn under units, so a trained soldier is seen leaving the door. The Emperor's lion barracks is
  still in design; Emperor-owned barracks keep the Harkonnen model until then.
- **Cursor size** (Options → Controls; GitHub #20 by l-c-l, also X3M and MusicHavenSG on 4K / ultrawide screens): Auto /
  100 / 150 / 200 / 300 % for the pointer in Enhanced / 3D (battlefield, menus, system cursor); Auto keeps today's size
  but makes it at least 150 % from 1440p and 200 % above 1600 px of screen height. Graphics: Original is unchanged.
- **Shift + group number adds the group** (Modern controls; GitHub #21 by 3DMasterNL, C&C style): Shift+1..0 adds that
  control group to the current selection (Options → Controls can turn it off).
- **Auto save** (Options → General; GitHub #16 by IlfirinPL): Off / 5 / 10 / 15 minutes (10 in Enhanced / 3D, Off in
  Original) into three rotating autosave slots beside the ten manual ones ("Autosave 1-3" in the Load pages, with the
  mission and time), plus one save when you win a mission ("<mission> - won"). Not in multiplayer, never during the
  end of a game; the normal save format.
- **AI: Modern** (new optional per-game rule; owner idea, KobraThor1 on YouTube asked for a modern AI): the computer
  players stop sending their army in a trickle. Each wave gathers at their base in rows (infantry in front, then light
  and heavy tanks, rocket and siege tanks at the back, so an attack on the rows meets a wall) until it has 15 / 30 / 50
  units (Easy / Normal / Hard; less if they cannot field that many), marches together to a spot near your base just
  outside your turrets, waits there until every unit has arrived, then attacks all at once, fighting whatever it meets
  on the way (each wave decides at random whether to hunt harvesters). They keep away
  from a stronger army you park at their gathering spot (they pick another spot, or gather at home) and fall back
  when outmatched; survivors regroup for the next wave, damaged vehicles via the repair pad. The assault starts as soon as the wave
  meets the base, and every unit that is not fighting attacks the building nearest to it. Base building and economy stay the original AI.
  Skirmish and multiplayer lobby row "AI", Options -> Game rules "AI (new games)" for campaigns; off by default (the
  original AI). Save games version 16, multiplayer protocol 19.
- **Tilt with zoom** (3D option, on in the 3D presets; suggested by TAK02, Discord): zoomed out the camera looks down
  steeply and lowers towards the horizon as you zoom in, as in Emperor: Battle for Dune. Your own tilt (Ctrl + wheel,
  middle drag, Page Up / Down) still works on top; Home resets it.
- **Clips in the option descriptions**: hovering an option row now shows a short looping clip of what it does above the
  description (36 options: effects, wrecks, health bars, time of day, lighting, terrain, art, shroud, the 3D options...;
  Off / On and the other values one after the other, about 3 seconds each, 360 x 225). Made by the game itself from its
  demo scenes, which place buildings only on buildable ground and units only where they can be
  (`tools/release/render_option_clips.py`, docs/option-clips.md). Rows with a description show a small (i) mark after their
  name; the description appears over the name or the mark (not over the value being chosen).
- **Starport: retry blocked deliveries** (new optional per-game rule; PR #44 by morfidon): when the landing pad is blocked
  or the unit limit is reached, the starport frigate keeps your paid units and delivers them as soon as it can, instead
  of cancelling the order (a frigate that cannot spawn also tries again). Off in the Original preset (original rules),
  on in Enhanced / 3D; Options, skirmish and multiplayer lobby (new lobby rule, multiplayer protocol 14). Options rows
  now show a hover description for these rules.
- **Build on the top row of the map** (new optional per-game rule, as the community patch; report by atesin, issue #28):
  buildings and concrete can be placed on the northern edge of the map. Off in the Original preset (the top row stays
  empty), on in Enhanced / 3D; Options, skirmish and multiplayer lobby. The computer player and MCV deployment keep the
  original row-0 limit, as in the patch. Save games version 13.
- **Double-click selects units of the same type** (Modern controls; PR #42 by morfidon, idea by LongJohnNova on
  Discord): double-click one of your units to select every unit of that type on screen; **Shift + double-click** selects
  every one on the map, added to the selection. The unit is picked like a single click picks it (a near miss counts).
  Original controls are unchanged.
- **Building names on hover** (Enhanced / 3D HUD; PR #43 by morfidon): hovering a visible building on the battlefield
  shows its name.
- **Health bars for damaged units** (Enhanced / 3D; Options → Health, in-game options → Health): the new choice
  **Damaged** shows the bar on every damaged building *and* unit; the old "Damaged" (buildings only) is now called
  **Buildings**. Feedback by h01d-and-m0dify (YouTube).

### Changed
- **Barracks are not welded when built** (Assemble build-up in 3D): no cutting / seating sparks or weld flash, dust only.
- **Extended unit queue in click order** (GitHub issue #24 by Brakker643): with Production queue: Extended, units now come
  out exactly in the order you click them - tank, trike, tank, trike builds tank, trike, tank, trike (before, each type
  had one counter, so it came out as tank, trike, trike, tank). Ctrl+right (one fewer) removes the last one of that type
  you queued; Shift+click (+10) adds ten at that place; build forever (∞) sits where you first clicked the type and still
  takes turns with other ∞ types. Icon counts still show the totals. Production queue: Original is unchanged. Save
  games version 14 (older saves load), multiplayer protocol 15.
- **Options say when an optional 3D pack is missing**: Ground detail, Photo terrain and the Reimagined look show
  "(pack not installed)" / "(no pack)" on their row when their pack (ground clutter, photo terrain, Reimagined models)
  is not installed, and their hover description adds where to get it (Options > Art pack). The rows stay usable. The
  hover description with a clip also stays inside the options panel instead of covering the Back button.
- **Options in tabs, with a hover description on every row** (the Discord request for clearer options): Options (main menu
  and in game, Enhanced / 3D front end) are now four tabs - **General** (language, cutscenes, volumes, game speed, announcer,
  frame time, art pack / updates / folders), **Controls** (mouse, scrolling, camera, queues, rally points, minimap),
  **Game rules** (unit movement, unit and order limits, starport retries, building on the top row, cheats) and
  **Graphics** (the Graphics page with its presets, unchanged). Every option row has a one- or two-sentence description
  in English, French, German, Spanish and Russian while the pointer is over its name; it says "Not in the original game."
  for our own features and "Off = original rules." for rules. The description can also show a short looping clip above the
  text (`assets/option-clips`, none shipped yet). Every setting behaves exactly as before.
- **Multiplayer: smoother sync checks** (PR #46 by morfidon): on the ticks that also keep a desync snapshot, the world is
  serialized once for both; the worst sync-check frame fell from about 30 ms to 9 ms in his test. No protocol change.
- **Modern movement: faster route search in crowded passages** (PR #45 by morfidon): each tile's cost is computed once
  per search and hopeless detours stop early; the routes are exactly the same (about 23 % less time on the slowest
  ticks with 256 tanks in a narrow passage).
- **Russian localization completed** (PR #39 by akiamuradev / Artem): the Russian campaign briefings and unit and
  building descriptions, more of the interface (options, cheats, art pack, multiplayer, file dialogs, Original-mode
  menu labels), translated stock map names in the lists, and the credits / spice terms "Солярисы" / "Пряность".
  Enhanced and 3D campaign screens (house select, territory map, briefing) now draw their text in the Play font, so
  Russian shows there; Graphics: Original is unchanged.

### Fixed
- **Restart mission crashed to the desktop in the 3D presets** (the 3D renderer's picking still used the old world).
- **UI text size "Auto" is proportional to the screen at every size** (issue #33 by sanox1, Windows tester): the
  menu / options / pause text scale was rounded to whole steps, so 1280x720 dropped to half the size of 1280x800
  (11 px vs 18 px text). It now follows the output height in quarter steps (rounded up), so 720p stays readable and
  a 4K desktop-resolution fullscreen gets large text, drawn at native resolution (the font is rasterised at that size,
  not upscaled). Graphics: Original and explicit UI scale choices are unchanged.
- **3D: anti-air rockets and their blasts reach the aircraft** (report by X3M on Discord): in 3D the aircraft are drawn
  above the relief (flight ground) while the simulation keeps the 2D altitude over plain ground, so shots, blasts and
  smoke aimed at an ornithopter or carryall showed on the ground below it. Presentation only: they are now lifted to
  the aircraft's drawn height (simulation bit-exact).
- **PS1 disc 3D models as on the PlayStation** (reverse engineered from the PS1 game; reports by darkside1989 on
  Discord and the owner): the house colour is the PS1's per-house ambient glow (shaded sides glow in the house colour:
  Atreides blue-violet, Harkonnen red, Ordos olive, Emperor purple, Fremen, Smugglers, Mercenaries with the PS1's own
  values; units stronger than buildings; damaged buildings darker), lit from the PS1's own light direction; buildings
  stand where the PS1 puts them (the wind trap, refinery, factories, barracks, outpost, IX and high-tech factory were one
  tile too far south); the **PS1 walls** are used (they were never imported) and join turrets as on the PS1; the repair
  wrench shows over 3D-modelled buildings. The art pack's night lamps / glow rules are not applied to PS1 models.
- **AMD graphics on Windows** (issue #7, also #3 and X3M on Discord; tested by JacksonAllan, Jaypers and X3M): the
  game no longer freezes when switching to fullscreen with Vulkan (exclusive fullscreen is disallowed, at least two
  swapchain images), the 3D battlefield shows on Direct3D 12 (shader buffer access that AMD accepts), and large
  textures upload in bands on Direct3D 11. Advanced switches for testing live in settings.ini (docs/3d-mode.md "AMD").
- **Android: Faithful and Reimagined 3D terrain loaded no textures** (issue #40; PR #47 by rodion-dolin): the terrain
  materials and models are now packed into the APK and read from it.
- **Linux: GCC 12 could not compile the game** (PR #49 by fritzone): the Metal shader sources are joined at compile time
  without the raw-string macro GCC 12 mishandles; the shaders are byte-identical.
- **MCV drove back to the factory instead of deploying** (DamianWozniak-g2s on YouTube, LongJohnNova and X3M on Discord;
  Harkonnen mission 4 and elsewhere): with Unit movement: Modern the deploying MCV treated its "under way" flag as a
  step in progress and drove to the cell it was built at (the factory exit, or the rally point) and never deployed.
  It now deploys where it stands. Original movement is unchanged. Multiplayer protocol 13.
- **Starting credits as in the original** (CTLN7, Discord): the Enhanced skirmish and multiplayer lobbies offer the
  original 2,500-7,000 in steps of 500 (0.0.4 offered 7,500); 1,000 and 10,000 / 15,000 / 20,000 stay as extras.
  A saved amount that is no longer listed picks the nearest one. Graphics: Original already used the original slider.

## 0.0.4 — 2026-11-29

Highlights: **multiplayer** over the internet and LAN (versus, co-op skirmish and **co-op campaign**), OpenD2K's own
**Emperor campaign**, the **sandstorm shroud** with 3D sand smoke and storm lightning, **tactical pause**, Mac trackpad
scrolling, the original's letter hotkeys, Windows 7 / 8.1 support, safe start mode and portable mode. Community:
the OpenD2K Discord is at https://discord.opend2k.com.

### Licence
- **Art licence: from 0.0.4 the art packs are CC BY-NC-SA 4.0 (non-commercial)**: the redesign pack, the Reimagined
  models, ground clutter, the Russian AI voices and the Russian text (`LICENSE-ART.md`). 0.0.3 and earlier stay
  CC BY-SA 4.0 as released. Why: to protect the project and the rights of the original game's owners (it is a
  non-commercial fan project). Code and generator scripts stay GPL-3.0-or-later; photo terrain stays CC0.

### Multiplayer (new)
- **Multiplayer Game** on the main menu: play over the **internet**, on a **LAN** or by **direct IP**. Tabs: Internet,
  Host on LAN, Join on LAN (also by address) and Replays; the lobby has houses, colours, teams, start positions, computer players, a chat and Ready for
  everyone. Mac and Windows players can play together (crossplay).
- **Internet play with three regions** (America, Europe, Asia): the Internet tab pings the servers, shows one merged
  game list, and connects directly where it can, through a relay where it cannot. **Private rooms** with a room code
  and an optional password; public rooms are listed. No account needed.
- **The host's lobby rules apply to everybody**: starting credits, tech level, starting units, worms, crates, AI
  difficulty, game speed, unit movement (Original / Modern), rally points, extended queue, attack-move, unit limit,
  tactical pause (with a limit of pauses per player), and what happens to a leaver's side (computer takes over / idle).
  Cheats are never allowed. Your own graphics, controls and sound settings stay yours.
- **Free player colours**: pick any colour from the lobby (a Photoshop-style picker with brightness and saturation,
  the 8 original colours as presets); units and buildings get a properly shaded ramp in every graphics mode. Close
  colours are fine (blue and sky blue); only practically identical colours and unreadable extremes are refused, with the
  nearest allowed colour suggested. Your last colour is remembered.
- **In the game**: chat, pause (with consent and limits), surrender, a leaving player's side goes to the computer,
  partner markers on units your co-op partner orders, and **Alt + click pings** on the map. The input delay adapts to
  the connection by itself. Every network game is recorded and appears under **Replays**; the result screen shows the
  rules that were used.
- **Co-op campaign missions**: play the original (and community, and Emperor) missions together. The host picks how the
  partner plays: **Shared base** (one base, one credit pool), **Play the ally** (the mission's allied side), or
  **Own base** (the partner gets an MCV and an escort on a free, safe plateau; enemies scale up). A mode a mission
  cannot support is greyed with the reason in the lobby. A **briefing ready-up** step lets both players read the briefing
  before the battle starts. **Co-op skirmish** (one shared base against computer players) too.
  - **Partner house** (host rule): *Mission* (the partner plays the mission's house) or *Free choice*: Atreides,
    Harkonnen, Ordos, **Emperor** or **Mercenaries** (an Emperor partner can build the Imperial palace at palace tech
    and train Sardaukar; Mercenaries hear the Ordos advisor). The partner's colour is never one a mission side uses.
  - **Cutscenes** (host rule): Off / Each player / **Together** - the intro movie plays for both before the start
    and the end movie together. Skipping a briefing or a movie never starts the mission for the other player.
  - The free replacement harvester (when you lose your last one) now also comes for an own-base partner and for the
    played ally, not only for the mission's player.
- **Community maps and missions in multiplayer**: the lobby lists Original and Community maps and campaign missions; each
  player's copy is checked by a content fingerprint (OK / Missing / Different), so a mismatch is told before the start
  instead of becoming a desync. A joiner who lacks the host's community map or mission **gets it from the host in the
  lobby** ("Get files from host", progress bar; host rule "Send missing files automatically"). Only community files
  are ever sent, never original game data.
- **Sync day/night** (lobby rule): everybody sees the same time of day (render only; Off = each player's own setting).
- Fixes from the first network games: control groups (Ctrl+number) no longer desync a co-op game; the cursor of a
  joining player no longer shows "move" over unexplored ground; Alt+click pings only when none of your units or
  buildings is selected (with a factory selected, Alt+click sets its rally point as before). The Internet tab's
  Host page has the mode and map choosers too.
- The internet server keeps anonymous counters only (games per day / week, modes, maps, house picks, average game
  length, players online) - no per-player records.
- The multiplayer menus, status lines and errors are translated (English, German, Spanish, French, Russian). Desyncs are
  detected and reported with a folder you can send in (`desync/` next to settings.ini).
- Multiplayer is also in the Original front end (Graphics: Original): its page opens from the main menu.

### Emperor campaign: "The Hidden Hand" (ships with 0.0.4)
- **A campaign for the Emperor's Sardaukar, nine missions** - OpenD2K's own story, missions, maps and text (English,
  German, Spanish, French, Russian), the house-selection page has an **Emperor** button (top left, both looks). It
  plays the original flow (territory map, briefing, battle, score). Mission 2 gives you no base at all - squads come
  down by carryall and the clock runs; in mission 5 everything is bought at a Guild starport, Sardaukar included,
  with a stipend instead of a refinery. Still being play-tested: expect balance changes in later versions.
- Everything is OpenD2K's own work: mission scripts, maps and text are made by the tools in `tools/mission/` from
  the text sources in `campaigns/emperor/`, and no original map or mission file is included. The missions use the
  stock rules and the original graphics and sounds of your own game data.
- **The Emperor's units have their own voices**: playing the Emperor, the battle announcer is the Harkonnen advisor's
  voice from your game data, and Emperor units no longer answer with the Ordos voices. The Sardaukar keeps its own
  select / order lines from your game data; vehicles and aircraft answer with new crew replies over the radio ("Crew
  ready.", "Awaiting orders.", "Acknowledged.", "For the Emperor."...) with a squelch at each end of the line, and the
  other Emperor infantry (light infantry, troopers, engineers...) with a trooper's voice on the infantry radio ("Yes,
  sir?", "Trooper reporting.", "Moving.", "Long live the Emperor!"). Replies are OpenD2K's own, made with stock
  text-to-speech voices. The Atreides, Harkonnen and Ordos keep their original announcers and unit voices.
- **Replies in Russian, German, French and Spanish** when the speech language matches: Russian crew («Экипаж готов.»,
  «Так точно.», «За Императора!») and infantry («Слушаю!», «Выполняю.», «Да здравствует Император!»), German ("Für den
  Imperator!"), French ("Pour l'Empereur !") and Spanish ("¡Por el Emperador!"); English otherwise.
- **Select mission has an Emperor tab** (The Hidden Hand E1-E9; Hidden Hand is first in the Community list) and the
  campaign works in multiplayer co-op. Organic spice fields with thin rims and spice blooms on all nine maps.
- **Balance**: E4 "The Evidence" is a real fight (Harkonnen attacks, a stronger base, drops on your spice); E5 "Port of
  Call" has the Smugglers' Den race and regular Harkonnen ground attacks; E6 "Bought and Paid For", E7 "The Pact" (the
  top Ordos base now holds out with 18 turrets and the Atreides camp marches later), E8 "Throne on the Sand" (the hired
  Mercenary company now really fights, landing beside the Houses' attacks) and E9 "The Lion Throne" are the closing
  missions.

### Game data
- **Original CD / ISO…** on the data-folder page: if you own the original 1998 Dune 2000 CD, OpenD2K now builds its
  game data from it - choose the CD's `.iso` image (a `.bin`/`.cue` works too) or, on a computer, the CD itself or a
  copy of its files. The installer archive on the CD is unpacked by OpenD2K (no Windows, no InstallShield), on every
  platform, and the CD's missions, music and cutscenes are copied with it, so the campaign, skirmish and the
  original cutscenes work right away. Command line: `--install-from-cd PATH`.
- Original game data without the community files plays skirmish too: without `_SPAWN.MIS` the skirmish uses the
  original `_PRAC.MIS`, and without `MultiplayerMaps.ini` the skirmish list shows every multiplayer map by its name.
- **Friendly installer errors**: a damaged or cut-off Gruntmods installer download (or the wrong file) shows a clear,
  translated message with the file size instead of a failure.

### Interface
- **Attack-move is a toggle (both mouse schemes; requested by khaiphamba5991)**: press **A** once (units selected) and the attack cursor shows the
  mode; a left click sends the units attack-moving there; press **A** again, **Esc**, a right click, deselect, or open
  a menu to cancel. Holding A while clicking still works. Original controls had only "hold A"; the original game has
  no A hotkey. Option "Attack-move (A)" must be on; touch unchanged.
- **Trackpad scrolling (requested by hansvangent, issue #9)**: on a Mac trackpad, two-finger scrolling now pans the map instead of zooming it.
  New option **Scroll wheel / trackpad** (Auto / Trackpad / Mouse, Options and in-game options, translated): Auto
  tells a trackpad from a mouse wheel per event (fractional deltas, horizontal scroll; with hysteresis); in trackpad
  mode scroll pans (natural-scrolling direction respected), pinch zooms, and holding the right button while scrolling
  vertically zooms without deselecting or giving an order. Mouse mode keeps the wheel zoom. Works in every graphics
  preset including Original (where it only pans: that view has a fixed scale).
- **Skirmish music: Shuffle** (Options and the in-game options; not original): the original plays one track
  (arakatak) in a loop for the whole skirmish; *Shuffle* (the default) goes on after it with random other tracks of
  your house's list, as the campaign does. *Original (one track)* keeps the loop (settings.ini `musicShuffle`).
- **Minimap without radar** (requested by profjang4058; Options and the in-game options; not original): with *Navigate* the radar box keeps
  working as a camera control while the radar is off (no outpost, or low power) - it stays black, shows only the
  view rectangle (no terrain, units or buildings, nothing revealed, as on the PS1) and a click / drag (tap / drag on
  touch) moves the camera. Orders through the radar still need a working radar. *Original* keeps the 1998 house logo
  that takes no clicks. Default **Auto**: Navigate in Enhanced / 3D graphics and on iPad / phones, Original when Graphics is Original
  (decided live; settings.ini `minimapWithoutRadar=auto|original|navigate`, `--minimap-without-radar auto|original|navigate`;
  an "original" saved by older versions, when it was written untouched, moves to Auto once).
- **Tactical pause** (requested by pausetacticality and others; owner decision; "for touch devices this is a game changer"): press **Space** (or Pause) to stop
  the battle and keep giving orders - select, move, attack, attack-move, build, queue, cancel, place, sell, repair,
  set rally points, move the camera. Everything runs on the first tick after you resume, exactly as if given then.
  Touch layouts get a Pause / Resume button next to the command buttons; a "PAUSED" plate marks it. The Esc menu stays
  separate (opening it over the tactical pause and closing it returns to the pause). Options → Tactical pause
  (Space): on in the Enhanced / 3D presets, off in Original (where Space stays unbound and the game is unchanged).
  In multiplayer it is a host lobby rule (off by default; consent and a limit of pauses per player).
- **Version on the main menu**: a small "OpenD2K v0.0.x" in the bottom-right corner of the main menu, in both the
  Enhanced menu and the Original front end (above the game's own "V 1.06", in the page's font and colour), and on
  the phone / tablet layout.
- **Easier game data setup** (desktop): the data-folder page has a **Get the free Gruntmods Edition** button that
  opens Gruntmods' own page in your browser - you download the installer there yourself; OpenD2K downloads nothing.
  While the page is open it then looks in your Downloads folder every two seconds and, as soon as the download has
  finished, offers **Found: Dune 2000 Gruntmods Edition ….exe - Unpack**, which unpacks it in one click (the same
  import as Choose installer). Unfinished downloads (.crdownload / .part / .download, a file still growing) are
  ignored. Phones and tablets keep the system file picker.
- **Closer 3D zoom**: the wheel / pinch now zooms the 3D view in to 6x (was 4x), as close as the 0.0.3 trailer's
  shots. Enhanced 2D stays at 4x (the sprites would blur); a close zoom saved from a 3D game comes back as 4x there.
- **Fullscreen shortcut**: **Alt+Enter** on every desktop platform, and **Ctrl+Cmd+F** on macOS, toggle fullscreen in
  menus and in game - the same setting as Options → Graphics → Display → Fullscreen, and it is saved. On macOS the
  window menu's "Toggle Full Screen" and the green button now update the setting too.
- **Adjust on the battlefield**: a button in the in-game options (Enhanced and 3D) hides the menu and shows the paused
  battlefield undimmed with a compact bar at the bottom - brightness, contrast, gamma, saturation, the 3D colour grade
  (Vivid / Realistic) and effects intensity - so you see each change on the real picture. Reset goes back to the
  values from when you opened it, Done (or Esc) returns to the options. Works with mouse, keyboard and touch; on
  phones the bar takes two rows of sliders.
- **Difficulty in the Enhanced front end** (requested by Dmcfrost): Easy / Normal / Hard for the campaign, Select
  mission, the Emperor tab, custom and community missions, with accurate descriptions of what each does.
- **Crates and Worms in the Enhanced skirmish lobby** (requested by Traxis, issue #11); worms default Off, as in the
  original.
- **Announcer: Original / Modern** (Options and the in-game options): *Modern* never drops the "ready" lines and merges
  duplicates; *Original* keeps the 1998 speech queue exactly.
- **Right-drag keeps selection** (JacksonAllan, issue #7; Original controls; Options and in-game options): On (default) deselects when you let
  go of the right button without having dragged; Off deselects on press, as in 1998. Dragging the view no longer
  deselects.
- **Frame rate limit** (Options → Graphics → Display): Display refresh (default) / 30 / 60 / 120 / 144 / 240 /
  Unlimited. Menus, pause and an unfocused window are throttled.
- **Edge scrolling works in a window** (a thin band at the window's edge, only while it is focused; profjang4058).
- **"Can't deploy" for a blocked MCV** (conquerer6, issue #10): the MCV says so (click, D key, touch) instead of doing
  nothing.
- **Modern controls: docking and repair** (IlfirinPL, issue #14): right-click a refinery or repair pad with the "enter"
  cursor to dock a harvester / send vehicles; repair mode works on units as in the original; Alt shows the move cursor
  over your own units. Alt + click on your own infantry joins its cell (Original controls).
- **Modern controls: make a building primary by clicking it** (IlfirinPL, Brakker643, issue #14 follow-up): a click on an
  already selected production building makes it primary, as the original's second click does (the cursor showed it, the
  click did nothing).
- **Modern controls: click a selected MCV to deploy it** (issue #4): a click on a selected MCV (or Devastator,
  thumper, saboteur) deploys it, as the original's second click; the cursor shows the deploy / can't-deploy arrow (and a
  blocked MCV says so). Original controls are unchanged.
- **The original's letter hotkeys** (issue #4): **T** repair, **Y** sell, **G** guard, **R** retreat,
  **X** scatter, **P** make the selected building primary (Original controls; Shift+P with Modern controls, where P
  keeps opening the menu), **H** centre on the base, **N** next unit, **E** select all units on screen and **Home**
  centre on the selection. Where they clashed with the 3D camera, the camera moved: with Original controls it turns with
  **, and .** (End resets it); Modern controls keep Q / E and Home in 3D. The full table is in docs/STATUS.md
  (Controls); the planned Controls menu will rebind them.
- **Upgrade reminder** (Options and the in-game options; not original): the UPGRADE button pulses softly while an
  upgrade can be started. On in the Enhanced / 3D presets, off in Original.
- **3D camera slides along the map edges at full speed** (Brakker643, issue #19): panning along an edge with a turned
  camera no longer crawls or stops the smooth camera. With the Sandstorm look a map that fits on screen can be moved
  freely (2D and 3D).
- **Menu music stops for cutscenes** (Traxis, CZpersi, issue #12).
- **Unit orders**: a harvester docking or unloading ignores orders, as in the original (pinned by a test).

### Enhanced graphics
- **Sandstorm shroud** (idea by DamianWozniak-g2s, also asked by temp911Luke: "instead of just blackness, the fog of war should be like a sandstorm
  haze"): Options → Graphics → Shroud → **Shroud look: Black / Sandstorm** (also in the in-game options). With
  Sandstorm the unexplored ground lies under a slow dust storm instead of black: warm ochre by day, orange-brown at
  dusk, dark blue-grey at night, with gusts, wind streaks and sand streaming past. It thins out over the explored
  ground like the tail end of a storm, and your units at its edge stay readable. It hides exactly what the black shroud
  hides: no terrain, cliff, spice, unit or building shows through. The default of the Enhanced and 3D presets.
  Graphics: Original, the minimap and the radar keep the black shroud. Render only.
  - **In 3D (Reimagined) the storm is smoke made of sand that you look into**: big soft billows of dust stand over
    the unexplored ground, piled into tall lit towers deep inside the storm with darker dust between them, small and
    low at its edge, where they billow out, curl and dissolve; deep inside it drifts slowly with the storm's wind.
    Tilting the camera shows its depth, and it stays nailed to the ground when the camera pans, turns, tilts or
    zooms. The lightning lights the smoke from inside and its bolt shows through it; flyers sink into it and cast no
    shadow while hidden. About 0.5-1.1 ms of extra GPU time on an M4 Pro; if the GPU cannot take it, the flat storm
    is used automatically. Its edges are smooth and correct against hills and cliffs, and newly explored ground
    clears gently. The storm no longer paints dust up the faces of nearer cliffs, and aircraft sink into it and come
    out of it smoothly, shadow included. Revealed ground clears over two to three seconds in ragged lobes, and no dust patches are
    left on it.
  - **Beyond the map's edge** (3D and Enhanced 2D) the world is storm too, so the view can pan past the edges, and a
    small map can be panned freely in 2D with the sandstorm look; flyers cross it above the storm.
- **Storm lightning** (Options → Graphics → Shroud → Storm lightning: On / Off, default On; also in the in-game
  options): with the Sandstorm shroud, rare soft flashes deep inside the storm light the dust from within, sometimes
  with a thin branching bolt half hidden in it. Every few seconds, a single smooth pulse of under half a second, of
  limited brightness, and never near explored ground. Render only, no sound.
- **Infantry size** (requested by Duke Falcon; 0.8x by MarkFeuerborn, GitHub issue #6): Options → Graphics → Interface → Infantry size draws
  soldiers smaller or bigger - 0.8x / Original / 1.25x / 1.5x - in Enhanced 2D and 3D (sprites, 3D infantry models, the PS1 mode's sprite billboards).
  They grow from their feet, and selection boxes / rings, health bars and clicking follow the drawn size. Render only:
  the game itself is unchanged; Graphics: Original always draws them at the original size. Default 1.25x (Original
  graphics always 1x; settings.ini `infantryScale`, `--infantry-scale 0.8|1|1.25|1.5`).
- **The 0.0.3 redesigns in 2D**: the Enhanced look (redesign art pack) now shows the new Atreides refinery and
  construction yard (with its crane), the bigger harvester and the new wind traps of all three houses, rendered from
  the same models as 3D (Reimagined). Needs the new redesign pack release.
- **Building life in 2D**: the wind traps' turbines turn, the refinery's and construction yard's fans and weather
  vanes turn while the base has power (Enhanced only; Original unchanged).
- **Vehicle wrecks in Enhanced 2D**: a destroyed vehicle now leaves its charred hulk (its own sprite at the facing
  it died with, darkened, embers glowing at first, the old wreck fire and smoke on top) for 7-10 s, then it fades
  out; a unit driving into it makes it go at once. Render only. The "Vehicle wrecks" switch moved to Options →
  Graphics → Effects (it covers 2D and 3D) and is in the in-game options in Enhanced 2D too. Infantry and aircraft
  keep their old deaths in 2D.
- **Dust haze and sand drift in Enhanced 2D**: soft shadows of high dust veils drift slowly over the map with the
  wind, and every so often a gust of sand skims the open sand (thin pale ribbons and the sand flowing in broken
  patches; never on rock, concrete or buildings) - the same wind, timing and rarity as in 3D (Reimagined). Render
  only. The "Dust haze" and "Sand drift" switches moved to Options → Graphics → Effects (they cover 2D and 3D) and
  are in the in-game options in Enhanced 2D too. Original graphics unchanged.
- **Soft shroud, reworked** (Shroud = Soft, Enhanced and 3D): the edge of the explored area is now a smooth,
  rounded fade with no squares, blocks or stair-steps - it is computed from the distance to the unexplored ground
  instead of blurring whole tiles. It still fades over about three tiles of the revealed side (was two in 0.0.3),
  unexplored tiles stay fully black, and a lone revealed cell (a shooter attacking you) still shows in full light.
- **Shroud reveal dissolve**: newly revealed ground fades in over about a third of a second instead of appearing at
  once, and the edge glides outward as your units explore - evenly, at the pace of the unit, even behind a slow
  harvester (no pulse per tile). It follows real time (the same at every game speed); big reveals and the start of a
  battle still show at once. Render only: nothing is shown before the game reveals it.
- **Your units stand in the light**: a harvester or a scout working right at the edge of the revealed area (or
  alone in the dark) no longer sits in near darkness - the fade simply gets narrower around your own units and
  buildings (and your allies' units) where they would otherwise be dim. No spotlight: the light is part of the same
  soft edge, moves smoothly with the unit without flicker, and nothing changes around units that are in the open.
  Classic shroud and Original graphics are unchanged.
- **Wildlife** (idea by DamianWozniak-g2s; Enhanced and 3D; Options → Graphics → Effects "Wildlife", on in every Enhanced / 3D setup, off in
  Original): a few small desert animals of our own design live on the battlefield. Hopping mice with big ears and a
  long flagged tail sit on the open sand, sniff and look about; when a unit comes near they sit up and watch it, then
  bound away and dig themselves in with the sand flying - a burrow and their prints stay for a while, and new ones
  dig themselves out elsewhere. A hawk or two soar in slow banked circles on spread wings, glide on to the next
  thermal, beat away from fighting and leave at night; their shadows cross the ground. Bats come out of the rock
  edges at dusk and night, and pale scorpions by the rocks raise tail and claws at a unit before slipping into a
  crack. Smooth animated shapes lit by the time of day with real shadows, in real time at every game speed; never on
  shrouded cells or under buildings; sparse (a handful on screen). Render only - not part of the game (no saves, the
  game's random numbers untouched).
- **No black map edge in 2D**: beyond the map you see the sandstorm (or black with Shroud look: Black), never mirrored
  ground, and the camera can go a little past the edges.
- **Reworked buildings v2 in 2D**: the redesign pack's v2 buildings of all three houses (see 3D models) are drawn as sprites in
  Enhanced 2D too.

### 3D models
- **Infantry: Original sprites** (MarkFeuerborn, GitHub issue #6): a new 3D option, Options → Graphics → 3D → Infantry (also in the
  in-game options, next to Infantry size): *Models* (the default) or *Original sprites*, which draws the soldiers as
  the original sprites from your own game data, standing in the 3D scene like the PS1 models mode does, while
  vehicles and buildings stay 3D models - the look of a much enhanced PS1 port. House colours, facings, animation,
  their small shadows, selection rings, health bars, picking and the Infantry size all work as before; with the PS1
  models the soldiers are sprites anyway. Render only. settings.ini `infantry3d=models|sprites`,
  `--infantry3d models|sprites`.
- **PS1 models: fixed camera.** The PS1 disc's models were built for one fixed camera and their backs are unfinished,
  so with Options → 3D models → PS1 the 3D camera now keeps its default direction (Q / E, middle-drag turning and the
  turn gestures do nothing; tilt and zoom still work). A short note under the option says why.
- **PS1 models: the original art for the rest.** Infantry, walls and the other types the disc has no model for are
  now drawn with the original sprites from your own game data, as in the Original look, instead of OpenD2K's
  redesigned art, which looked out of place next to the PS1 models. The New / Reimagined models keep the redesigns.
- **Fix: carried units no longer cut through the carryall.** A harvester (or any vehicle) carried by a carryall now
  hangs clearly below the carryall, with every carryall model (PS1, New, Reimagined). Only the picture changes.
- **Fix: the Death Hand missile now flies as a 3D rocket.** In every 3D look (Reimagined, Classic, PS1 models) the
  Harkonnen missile used to cruise flat across the map at low height, like a small 2D sprite. Now it climbs out of the
  palace nose up, almost straight up, and dives nose down onto its target. Its smoke trail follows the rocket. The
  launch flame and smoke at the palace are unchanged. Only the picture changes: where it hits and when are the same.
- **Stronger ambient occlusion on the 3D models** (from alexandrepv's comment "add AO to all units to make the shapes
  stand out"): in 3D (Reimagined) with Ambient occlusion on, units and buildings now darken softly in their own
  creases - between hull and tracks, under turrets, between a building's parts and in its recesses - on their sunlit
  sides too, not only in shadow. Buildings take it for the first time. The ground's occlusion is unchanged; Options →
  Ambient occlusion still turns it all off; Original and 3D Classic are unchanged.
- **Flyers that feel airborne** (from Mobay18's comment "flying units need some motion to look like flying
  objects"): in 3D (Reimagined) carryalls, ornithopters and frigates bank into their turns (up to about 23 degrees,
  the frigate about 12), dip the nose as they speed up and raise it as they brake or come down, and sway and bob
  gently while they hover over a pickup or a drop. They still cruise at one height, with no bobbing over hills.
- **Ornithopter wings beat fast** (Nyerguds: "in the movies they move very fast"): in 3D (Reimagined) the wings
  now beat about 13 times a second with a faint blur at the ends of each stroke. Before, they stepped slowly between
  three positions.
- **Fix: carried units stay fixed under the carryall.** A carried harvester now moves exactly with its carryall
  (it also banks and sways with it). Before, it could slide under the carryall for a moment when it was picked up.
- These are picture changes only. 3D Classic, Original vehicle animation or effects and the PS1 models keep the
  original rigid flight and the three wing positions.
- **Reworked buildings, version 2 (all houses)**: Atreides, Harkonnen and Ordos refineries and construction yards,
  barracks, light and heavy factories, silos, outposts and repair pads, gun turrets, star ports, palaces, research
  centres and high-tech factories are redrawn with more detail and depth in 3D (Reimagined) and the Enhanced 2D
  redesigns (with the wind-trap look). Needs the new redesign pack release (CC BY-NC-SA).
- **3D cliffs** (Reimagined): eroded, wandering cliff outlines with rounded rims and ragged rock strata, scree and
  rubble at the foot, and no floating rim line.
- **Flyers over hills**: a carryall or ornithopter keeps a smooth altitude over the terrain (render only).
- **Crates as 3D models**: in 3D a crate is a sand-painted supply container with a house-coloured lid and a beacon,
  bobbing slightly (built into the game; an art pack may replace it). The redesign pack draws Enhanced 2D crates
  from the same model (frames 102-105, needs the 0.0.4 pack); Original and the PS1 models keep the original crates.
- **Buildings die over time in 3D** (Reimagined): a destroyed building chars, crumbles and sinks over its death
  timer instead of vanishing in one frame (model, lamps and shadow). In Enhanced 2D the collapse always finishes
  before the building is removed, and its base chars and fades.
- **Building pads stay put in 3D**: the ground levelled under a building stays levelled after the building is gone
  (no jump of the terrain, the rocks or a neighbouring turret when something next to it is destroyed or sold), new
  buildings reuse the pads, and a pad that has to change height eases instead of snapping.
- **Headlights come from the real lamps** in 3D: the lamp points and the warm cones start at each
  Reimagined vehicle's own lamps (the combat tank's headlamps on the glacis, the siege tank's cyan lamps and the
  sonic tank's corner lamps on the pod tips, ...) instead of points measured on the older models, and they follow
  the hull as it tilts on slopes, bounces and pitches.
- **3D Classic: black terrain cells fixed** (wrong tile-array layer).

### Languages
- **OpenD2K's own Russian text** (first draft, for review): *Русский (AI)* can now show a Russian text written for
  OpenD2K from the English game text, with no other Russian translation installed. Menus, unit and building names,
  messages, options, ranks and credits roles are translated with one fixed term list (`assets/lang/ru/glossary.tsv`:
  пряность, Атрейдес / Харконнен / Ордос, комбайн, ...). Mission briefings become our own short Russian briefings
  (three samples so far: Atreides 1, Harkonnen 3, Ordos 5); the rest of the briefings and the unit descriptions stay
  English for now. Unofficial fan work.
- New choice **Russian text: Fargus / Fargus + fixes / OpenD2K** (Options → Language; `russianText` in settings.ini,
  `--ru-text opend2k`). Without a Fargus folder the text is OpenD2K's automatically.
- Shown with the Play font in the Enhanced and 3D looks. The Original look needs a Cyrillic bitmap font: without the
  Fargus fonts it stays English (our own Cyrillic bitmap font comes later).
- The 0.0.4 Russian AI voices download carries the text too (`text_ru.tsv`).

### Performance
- **Smoother frames on Mac and Windows**: frame pacing sleeps instead of spinning and caps just above the display rate
  under VSync; the **3D resolution Auto** budget is tuned (a 5K ultrawide Mac went from 55-87 to about 100 fps) and no
  longer drops while the window is unfocused. Menus and pause are throttled.
- **Wildlife and sprites stream smoothly**: the 2D wildlife uploads only what changed and sprite streaming prepares
  neighbouring frames and scrolls ahead (fewer hitches).
- **Multiplayer pacing**: buffer-aware pacing, no input-delay notices, the frame limit applies.
- **Windows: Graphics API Auto = Vulkan first**, Direct3D 12 only when Vulkan fails; a failed start tries the other API
  (Options → Graphics → Graphics API).

### Platforms
- **Safe start mode** (JacksonAllan, issue #7): if the last start did not finish (a crash in fullscreen or on a GPU
  driver), the next start opens windowed with the safe Graphics API, no 3D, no HDR and render scale 100% and says so;
  Shift at startup or `--safe-mode` forces it. Your settings.ini stays as saved.
- **Fullscreen**: Options → Graphics → Display → **Resolution (fullscreen)**: Desktop / 75 / 67 / 50 % renders smaller
  and scales up (JacksonAllan, issue #7; X3M's 4K report); the fullscreen crash is fixed (blank present on window
  change, issues #3 / #7, reported by JacksonAllan and JohanW1977); GPU target allocations are logged.
- **Portable mode**: an empty `portable.txt` file (or an empty `portable` folder) next to the game keeps all of its
  data - settings, saves, logs, art packs, imported game data - in `UserData` beside it; `--user-dir DIR` does the
  same from the command line. Saves and settings are written and read back to verify (a failure says where and why).
- **Android**: a real mouse gets the game cursor, two-finger twist rotates the view the way the fingers turn, audio
  recovers from a stalled or lost device (CZpersi), and wide 20:9 phones fill the screen with no black bars and the
  cutout area drawn into (GavxSG).
- **Windows 7 and 8.1 work** (reported by Duke Falcon and MODDEDbyBACTERIA); the art pack download no longer fails with
  "cannot create folder" there, and a data folder whose path has non-Latin letters is opened by its short (8.3) name there.
- **Art packs found where players put them**: a pack unzipped one folder too deep is used, and Options → Art pack
  says so when the files are in the wrong place. The in-app art pack install retries when an antivirus or the
  indexer holds a file, copes with long paths and reports clear errors (optimyst99, issue #2).
- **macOS startup crash fixed** (petik3, pull request #8; also found and analysed by aurimasAPG, issue #22 / pull request #23:
  the crash on every launch from Finder while macOS runs the app from App Translocation): a directory scan that threw now
  ends cleanly; all directory scans are exception-safe.

### Fixes
- **Multiplayer-only units in skirmish and multiplayer** (issue #4): the Thumper, Grenadier (Atreides), Stealth
  Raider (Ordos) and MP Sardaukar (Harkonnen) can be built again, as in the original, which disables them only in the
  campaign: Grenadier / Stealth Raider / Sardaukar need their barracks / light factory upgrade and a high-tech factory
  (capturing an Atreides barracks or Ordos light factory unlocks the Grenadier for any house); the Thumper needs the
  Worms option. The computer players build them too. Network protocol 12 (this changes what players and computers can build, so it cannot join games of earlier dev builds).
- **3D GPU failures no longer crash or freeze** (JohanW1977, issue #3, Linux / Intel Mesa): failed 3D pipelines and GPU submissions
  are logged by name; a failing 3D game switches to Enhanced with a message, a lost GPU device shows a message, sets
  the graphics to Enhanced and closes cleanly, and a game that cannot start returns to the menu with a notice.
- **3D carryall deliveries:** the harvester no longer drops in one frame at the end of a landing (it is set down exactly
  where it then stands), hangs closer under the carryall, and a flyer's shadow follows the fog where it lands.
- **3D: flyers at the fog edge** no longer show as black silhouettes: a carryall or ornithopter takes the fog of the ground
  it is seen against and fades in and out at the fog edge (its lights too) instead of popping.
- **Carryalls pick up harvesters under Modern movement again:** a harvester on a clear road asked for a carryall only
  when traffic stopped it, so it drove long trips itself; it now asks as soon as it sets off, as with Original movement.
- **Log file for bug reports:** every run writes `opend2k.log` to the settings folder (Options → Open data folder), with
  the version, system, graphics driver and a line if the game crashes; the previous run is kept as `opend2k.prev.log`.
- **Campaign on Linux / original installs** (JohanW1977, issue #3): Start on a campaign briefing did nothing when the game data's
  folders were spelled differently (`MISSIONS`, `Maps`, `Data/` from the original CD or the Westwood installer) on a
  case-sensitive file system, or when the data had no Gruntmods `Missions/<mission>.ini` files (the original CD, a
  plain 1.06 patch). Every data subfolder is now found whatever its case, the data folder too (`Westwood/Dune2000/Data`,
  also under Wine), the original campaigns are listed from the maps and missions alone (house and mission number from
  the name, the original briefing text; a Harkonnen / Ordos mission is played as its house), and a mission or game that
  cannot start now says why in a message box instead of nothing happening.
- **Your colour in skirmish** (omarh92, issue #4): the colour picked for your house now shows on your units, buildings, radar
  dots and 3D models - it was chosen but never drawn, so everyone kept their house colours. The computer players get
  the colours the original deals them (as in the original's skirmish). The Enhanced skirmish lobby gained the
  original Practice page's colour choice (*Your colour*: blue, red, green, purple, brown, gold; shared with the
  Original page). Campaign colours are unchanged.
- **Stealth is stealth again in Enhanced and 3D** (omarh92, issue #4): an enemy stealth raider (or any cloaked enemy) no longer
  gives itself away by its tread marks, its dust, a clear patch moving through smoke, hulks and wrecks fading under it,
  animals fleeing from it, the attack ring following it, a Modern-controls click selecting it or the 3D cursor snapping
  to it. Your own cloaked units are unchanged; the Original preset never showed these.
- **Smoother 3D**: the 3D view looked up its art-pack folders on disk every frame (about 1 ms a frame, spikes of
  15-40 ms on a slow disk - a stutter when a Death Hand flies, among others); it now does so once per choice. A pack
  installed during a game is picked up by the next game. Enhanced 2D also loads the next frames of running explosions
  ahead (fewer hitches in a big blast).
- Enhanced 2D: away from midday (Time of day: Cycle, Dawn, Dusk) vehicle shadows no longer come loose from the
  vehicle - tanks and harvesters looked as if they hovered, the harvester's wheels had their shadows a step away.
  The shadow now starts under the tracks / wheels at every sun angle (infantry and midday unchanged).
- Enhanced 2D, Lighting: Modern, away from midday: buildings, vehicles and infantry now cast shadows by one rule.
  Buildings of the redesign pack had almost none at dawn, dusk and night while the units had theirs - they now
  cast the shadow of their shape. Infantry cast the shadow of the figure, starting at the feet, instead of a long
  thin streak or a blob beside the soldier. All shadows fall the same way as the terrain's (and as in 3D), are at
  most about as long as the object is tall on screen, get softer when the sun is low, and are fainter and short
  under the moon; in the day / night cycle the sun's shadows fade out at nightfall before the moon's fade in.
  Midday, Classic lighting and the Original preset are unchanged.
- At night the star port's lamps, glows and light pools no longer shine through the CHOAM frigate landing on it
  (Enhanced 2D: a flyer now covers the ground lights under it; 3D: the pad's light no longer lights the frigate
  from below). The frigate's own navigation lights stay.
- Soft shroud (Enhanced and 3D): a turret or trooper shooting at you from the fog is revealed by its shot as a
  small lit pool, as before - but it no longer goes dark again ("covered in fog", a single flicker) when your
  unit's sight reaches it. The game rules are unchanged: the original never shrouds a revealed cell again.
- 3D at night: open pale sand no longer glows as a lilac / blue sheet once your units reveal it. The moonlight's blue
  now fades out of the brighter ground, so moonlit sand reads silver-grey, while the shadows and the dark ground stay
  blue and spice keeps its dark rust. Day, dawn and dusk are unchanged.
- 3D at night: no more pale blue / lilac blotches on moonlit gravel, rock and concrete, and the vehicles' headlight
  glow no longer flickers while the map scrolls. Both came from the night's bloom: its threshold left only the blue
  part of the pale moonlit ground as a glow, and its blur stamped every bright texel as a small lattice of dots that
  crawled as the camera moved. The glow is now smooth and grey there; headlights, lamps and fire glow as before.
- **Save / load memory fix**: a unit-on-tile walk in extended missions started at -1 and read outside memory; it fits
  the "sometimes crashes on load" reports. Community house ids are guarded.
- **Razorback** (Summers' Solstice): the Harkonnen ally no longer sells its construction yard once the MCV deploys
  (the community patch's AutoBerserkMode rule). Crash class in the Check Tiles unit scan fixed.
- **Background downloads and imports report errors instead of crashing** (optimyst99, issue #2).
- **Hard difficulty** reaches the computer player's build rate (x1.5) in campaign games, as the original.
- **Modern movement** (the optional rule; Original movement unchanged): guarding vehicles chase an attacker at full
  speed, fast units overtake slow ones, vehicles route round standing units before asking them to move, a group
  attacking one target fans out, a column arrives in a box formation, and two deadlocks are gone (harvesters between
  two refinery docks, a siege tank stuck on the starport's drop tile).
- Fire, fireball, wreck and vent glows fade in and out instead of switching (3D and Enhanced 2D); harvester work
  lamps no longer blink while harvesting; a carried harvester no longer hangs too deep under the carryall in 3D.

## 0.0.3 — 2026-11-21

### Graphics presets
- **New preset line-up** (Options → Graphics): *Original* / *Enhanced* / *3D (Reimagined)* / *3D Classic*
  (the original 1998 tiles on the 3D battlefield) / *Custom*. The welcome page shows the same four looks.
- **3D (Reimagined)**, the new 3D look: taller sculpted sandstone cliffs, a low warm sun with soft long
  shadows, detailed terrain, cinematic fireballs, smoke and craters. Everything is render-only: the game
  itself plays exactly as before.

### 3D Reimagined
- **Realistic grade** (optional; vivid colours are the default): a desaturated, filmic look with khaki sand and
  cinnamon spice — a switch on the Options → Graphics → 3D tab.
- **Photo terrain**: the ground made from photographed sand, rock and cliff scans (free CC0 scans from
  Poly Haven), without visible tiling.
- **Ambient occlusion**: soft contact shadows where buildings, units and rocks meet the ground.
- **Lit smoke**: smoke lit by the sun, the sky and the fire under it, ageing from brown to grey; dust takes the
  colour of the ground.
- **Vehicle wrecks** and **aircraft crashes**: destroyed vehicles burn out as charred hulks (turrets pop off),
  shot-down aircraft spin and dive into the ground, their cargo falls too.
- **Ground marks on slopes**: scorch marks, craters and track marks follow the terrain instead of floating over
  slopes and cliff edges, and fade on steep faces.
- **Track marks** in the sand (tread and tyre imprints that slowly fade), **dust trails** behind vehicles.
- **Spice relief**: spice fields as wind-shaped mounds and drifts with cinnamon clumps; the spice sparkle stays
  on the ground (no more flicker while scrolling).
- **Ground clutter**: boulders, rubble, pebbles, gravel and dry scrub on the ground.
- **Building life**: wind trap turbines and fans spin, turrets scan, stacks and vents steam, beacons blink at night.
- **World beyond the map**: the landscape continues past the map edge — *Off*, *Near* (the explored edge for a
  few cells, then dark) or *Full*.
- **Dust haze**: drifting dust in the air and a depth haze (setting *Aerial haze*).
- **Redesigned buildings**: the wind traps of all three houses, the Atreides refinery and construction yard (with
  its working crane) and a new, bigger harvester — with real materials and human-scale detail (doors, ladders,
  railings, lamps). Wheels and tracks turn while driving.
- New buildings can **assemble** from the ground up or **drop in** and unfold (placement setting).
- 3D uses far less memory (about 1.4 GB instead of 8 GB with Reimagined).

### Getting the 3D content
- **Options → Art pack** now lists the extras for 3D (Reimagined) — the redesigned 3D models, the photo terrain
  and the ground clutter — each with its size and its own Download button, plus **Get all for 3D**. Choosing the
  3D preset (on the Graphics page or the welcome page) offers whatever is still missing in one download. Each
  extra is optional; the game works without them.

### Languages
- **Russian AI voices** as an optional download (Options → Art pack → Extras, about 4 MB): Russian voices created
  with AI, similar to the original — an unofficial fan work — for the language *Русский (AI, оригинальные голоса)*.
  The pack has voices only: Russian text needs your own Russian translation, otherwise the text stays English.

### Smoother play
- **Smoother units at lower game speeds**: infantry walk smoothly between steps, vehicles drive round corners,
  flyers keep one cruising height (no bobbing over hills, no clipping through cliffs) and turn smoothly.
- **Smooth camera** option: camera inertia, eased zoom and glides.
- **Effects intensity**: *Clean* (default) / *Balanced* / *Cinematic*.

### Controls and game rules (all optional)
- **Unit movement: Modern** (not original, a per-game rule; the Enhanced and 3D presets use it): ground vehicles
  move at any angle, slide along edges and avoid each other; Original stays bit-exact. Vehicles meeting head-on
  no longer get stuck facing each other.
- **Attack-move**: hold A and click — units walk there and fight what they meet on the way.
- Letter hotkeys work with any keyboard layout (for example Russian).
- The Enhanced pause menu shows the **mission briefing**.

### Fixes
- Crushed infantry lie flat on the ground in 3D; smoke no longer flickers; artillery hits throw up earth instead
  of a fireball; the zoom carries over between missions.
- Direct3D 12 (Windows): no more black or dark battlefield with the Reimagined grade or the display adjustments
  (Brightness / Contrast / Gamma / Saturation are not available on Direct3D 12 for now; Vulkan has them).
  <!-- Windows fullscreen freeze (ModDB report): not reproduced on the Legion - pending (Legion); add a line here if a fix lands. -->

### Your files
- The settings / saves folder is now called **OpenD2K** (it was `d2k-mac`); your settings, saves and imported
  game data are **moved automatically** on the first start. Where it is: README "Where are my settings and saves?".
- **Open data folder** button (Options → Game data folder) opens that folder.

## 0.0.2 — 2026-11-14

### Original game behaviour
- **Order feedback as in 1998**: the small circle where you send units, and the attacked unit or building
  blinks grey (units too, not only buildings); the blink no longer runs too fast on 120 Hz screens.
- **Radar orders**: with units selected, a click on the radar sends them there (Original controls), with
  the radar's ring cursor; Modern controls: right click on the minimap orders, left click moves the camera.
- **Right click always deselects** with Original controls, even if the mouse moves a little.
- **Enemy shooters are revealed** in Enhanced / 3D like in the original: a turret firing at your carryall
  or ornithopter becomes visible on the battlefield, not only on the radar.
- Only destroyed buildings shake the screen (no shake on unit explosions), as in the original.
- New options **Order limit** and **Unit limit** (Original: 64 units obey an order, 1000 objects per side
  — the exact 1998 limits; Unlimited is the default in the Enhanced / 3D presets).

### Graphics
- **Real building fire**: flames, embers, smoke lit from below, firelight and soot; the purple tint of
  fire at night is fixed.
- **Building working animations** on the redesigned art: welding in the factories, repair sparks, door
  and palace lamps, the Death Hand launch, star port landing lights, research centre lights.
- **New build-up**: in Enhanced the building rises out of a heap of rocks like in 1998; 3D keeps its
  glowing construction effect.
- **Vehicle animation** (Modern): tanks squat when starting, dip when stopping, roll in turns, recoil;
  shots start at the real gun barrel.
- **Shadows follow the sun** for units and buildings; dawn and dusk shadows are long and point the right
  way; headlights are warm white, tail lights small and red, and large armies keep their lights.
- **Many more lights in 3D**: every vehicle's headlights at night, even in big armies (hundreds of lights
  instead of 10–20), and lights no longer switch off at the sides of wide screens.
- A slightly brighter night; the day / night cycle and your zoom carry over to the next mission.
- **Display settings**: Brightness, Contrast, Gamma and Saturation (Enhanced / 3D); a softer picture on
  non-HDR monitors.
- **Group numbers** next to units in control groups (Options → Graphics → Custom → Interface).
- **Instant Custom previews**: Options → Graphics → Custom now compares each option on a standard scene, so
  its pictures come pre-rendered whatever your other settings are (no "Rendering…").

### Performance and smoothness
- No more micro-freezes from loading unit art and voices during play; the cursor stays smooth.
- **3D is much faster** (about 2–3× on a MacBook Pro: 100+ fps on a 5K ultrawide display) and units turn
  smoothly; new "3D resolution" option (Auto scales the 3D view only when needed).
- Smaller fixes: the selection box stays put while the view scrolls; in 3D, clicking any visible part of
  a building or unit targets it; Direct3D 12 works on Windows (Vulkan stays the default).

### Other
- Update check shows "Checking…" and the time of the last check.
- The art pack is updated to 0.0.2 (the game offers the update in Options → Art pack).

## 0.0.1 — 2026-11-13

The first public release: the complete single-player *Dune 2000*, rebuilt natively, plus optional
modern graphics and a 3D mode. Requires your own copy of the game data (the free Gruntmods Edition
installer works directly).

### The original game
- All three campaigns (Atreides, Harkonnen, Ordos) with the original territory map, picture-book
  briefings, score screen, ranks and high scores; credits after the last mission.
- Skirmish against the original computer player (production, base building and rebuilding, attack /
  defend groups, starport purchases, palace weapons, air strikes).
- The simulation follows the original executable: movement and its pathfinder, combat, economy and
  production, power, carryalls, starport and frigate, sandworms, crates and spice blooms, stealth,
  capture and deviators, shroud, mission events and win/lose rules, with the original balance — down to
  the random-number calls, timing and game speed.
- Original controls, including Alt force move and turret attack orders; one original bug is fixed
  (infantry leaving a building could become invulnerable).
- The original front end and in-game interface (Graphics: *Original*): menus from the game's own page
  scripts, sidebar, radar, power bar, cursors, tooltips, pixel-exact sprites at an integer scale.
- Sound and music as the original picks them: effect channels, the mentat / unit speech queue, repeat
  guards, menu and mission music.
- Cutscenes: the PC VQA movies (from the Gruntmods cutscene installers) or the PlayStation versions
  from a disc image.
- Save anywhere: complete save games of battles and of the campaign map that continue bit-identically.
- Community content: Gruntmods community campaigns and custom missions, including most of the
  community patch's extended mission events; campaigns that change unit or building art keep their
  own art (never replaced by the redesign pack or the 3D models).
- Play any mission as any side.
- Languages: English, French, German, Spanish from the game data; Russian (the PC translation's text,
  fonts and voices, or the Russian PlayStation dub).

### Setup and updates
- Setup from the *Gruntmods Edition* installer `.exe` on every platform: OpenD2K unpacks it itself
  (nothing is executed; no Windows or Wine needed). An installed `Dune 2000` folder works too.
- The Gruntmods cutscene installers are imported the same way.
- First-run welcome page: pick Original, Enhanced or 3D from preview pictures and download the art pack.
- Options → Updates: tells you when a newer OpenD2K is released (asks GitHub only when you open
  Options; can be switched off). Settings, saves, imported data and the art pack live outside the
  app, so replacing the app by a newer one loses nothing.

### Optional (not original, each behind a setting)
- Graphics presets: *Original*, *Enhanced* (the default for new players), *3D* and *Custom*.
- *Enhanced 2D*: a modern interface (Play font, translated), high-quality sprite scaling or replacement
  art packs, soft shroud, health bars, designed terrain that follows each map's own layout, a "classic
  view" key (Tab) that shows the 1998 graphics while held.
- *3D* (2.5D battlefield): terrain relief with modelled cliffs and CC0 materials, sun light and
  shadows, a rotating / tilting camera, glTF models with animation (infantry poses, harvester,
  building variants and moving parts), sprites as billboards where no model exists. Metal on macOS /
  iOS, Vulkan (default) or Direct3D 12 on Windows, Vulkan on Linux and Android.
- Time of day and lighting (Enhanced and 3D): Day / Dawn / Dusk / Night or a day–night cycle; *Modern*
  lighting with a warm sun, cool sky, bloom, sun-following shadows, and lamps, headlights, building
  windows, muzzle flashes and fires that light their surroundings at night.
- Quality settings: Low / Medium / High, HDR rendering, HDR display output (EDR on Mac XDR screens,
  Windows HDR), MSAA, anisotropic filtering, V-sync and an FPS limit.
- Modern effects: new weapon effects, building destruction, refinery processing, harvest dust, spice
  blooms, damage smoke, sandworm sand humps, capture effects.
- Modern build-up and sell animations for redesigned buildings: in Enhanced they rise out of a heap of
  terrain-tinted rocks and dust, in the spirit of the 1998 build-up.
- Controls: Original or Modern mouse scheme; extended production queues; factory rally points; game
  speed and scroll options.
- Cheat menu (Ctrl+Shift+C): credits, tech level, build overrides, deliveries, reinforcements,
  spawning, reveal map, instant build.

### Redesigned art pack (separate download, CC BY-SA 4.0)
- `OpenD2K-redesign-pack-0.0.1.zip` (~580 MB): new 3D models for the units and buildings of all houses
  and the 2D sprites rendered from them for *Enhanced*. Download it in the game (Options → Art pack, or
  the welcome page) or by hand from the release page. Simple first versions; high-detail redesigns
  follow in later releases. The models are generated by the Blender scripts in `tools/models/`.

### Platforms
- macOS 11 or later, universal (Apple Silicon and Intel). Ad-hoc signed, not notarised.
- Windows 10 (1903) / 11, x64.
- Linux x86-64 (glibc 2.38 or newer: Ubuntu 24.04, Debian 13, Fedora 39 or later).
- Android 8.0 or later (arm64 and x86_64), sideloaded APK: touch controls, phone layout, in-app art
  pack download.
- iPadOS / iOS 17 or later: build from source with Xcode and install with your own Apple ID (touch
  controls, phone layout); no App Store version.

### Known issues
- No multiplayer yet.
- Redesign art pack: the high-tech factories are the weakest models; the Harkonnen research centre and
  the smugglers' starport are missing some working animations; several buildings still show the 1998
  animation overlays in Enhanced or no working animation in 3D.
- The Modern building fire effect looks like a flash rather than fire; a real fire effect comes in 0.0.2.
- The builds are not signed: macOS needs *Open Anyway* once (Gatekeeper), Windows SmartScreen warns
  about an unknown publisher, Android needs "install unknown apps" for the APK.
- Intel Macs have been tested under emulation (Rosetta) only.
- Linux needs glibc 2.38 (Ubuntu 24.04 or newer); the Windows and Linux builds have had little testing
  on real hardware — please report problems.
- Direct3D 12 on Windows runs without HDR and anisotropic filtering; Vulkan (the default) has both.
- iPhone / iPad: no download; you build it yourself with Xcode (docs/ios.md).
- Some rare extended mission events of community missions are not implemented.
