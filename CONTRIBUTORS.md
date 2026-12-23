# Contributors

Thank you to everyone who helps make OpenD2K better. Public handles only (as on GitHub / YouTube / ModDB / Reddit).

## Code

| Handle | Contribution | Release | GitHub co-author line |
|---|---|---|---|
| petik3 | macOS startup crash fix: directory scans that stop cleanly on errors (PR #8) | 0.0.4 | `Co-authored-by: petik3 <689936+petik3@users.noreply.github.com>` |
| aurimasAPG | macOS App Translocation crash: analysis and fix (issue #22, PR #23) | 0.0.4 | `Co-authored-by: aurimasAPG <187844014+aurimasAPG@users.noreply.github.com>` |
| akiamuradev (Artem) | Russian localization: briefings, descriptions, UI coverage, localized map names, Play font for Russian on Enhanced campaign screens (PR #39) | 0.0.5 | `Co-authored-by: akiamuradev <106972261+akiamuradev@users.noreply.github.com>` |
| morfidon | Double-click selects units of the same type (PR #42); building names on hover in the Enhanced HUD (PR #43); Starport retries blocked deliveries (PR #44); faster Modern-movement route search (PR #45); one serialization for the multiplayer sync hash and desync snapshot (PR #46) | 0.0.5 | `Co-authored-by: morfidon <57798071+morfidon@users.noreply.github.com>` |
| rodion-dolin | Android: 3D terrain assets packed into the APK and loaded from it (PR #47, issue #40); stereo 3D output with the shared multi-view rendering architecture, eye-aware screen-space effects, per-view depth reuse and the once-per-frame model sort (PR #75, #76); native stereo composition on Meta Horizon OS (PR #84) | 0.0.5, 0.0.6, 0.0.7 | `Co-authored-by: rodion-dolin <1239394+rodion-dolin@users.noreply.github.com>` |
| fritzone | GCC 12 build fix: compile-time joined Metal shader sources (PR #49) | 0.0.5 | `Co-authored-by: fritzone <736764+fritzone@users.noreply.github.com>` |
| nitogel (Kyrylo Liehotin) | Ukrainian language: game text with own briefings and unit / building descriptions, the Enhanced interface and option descriptions, the Emperor campaign texts and announcer voice, Ukrainian transliteration for bitmap pages, the Ukrainian AI voice generator and the Ukrainian AI voices pack itself (PR #70; GPL-3.0-or-later with the app-store permission) | 0.0.6 | `Co-authored-by: nitogel <10072011+nitogel@users.noreply.github.com>` |
| zhouyq | Simplified Chinese language: game text with own briefing summaries and unit / building descriptions, the Enhanced and Original interface with option descriptions, the Emperor campaign texts, Noto Sans SC packaging, Unicode text input, UTF-8 names / chat / room titles on the wire, save and name encodings (PR #72; GPL-3.0-or-later with the app-store permission) | 0.0.6 | `Co-authored-by: zhouyq <1088647+zhouyq@users.noreply.github.com>` |

## Game data values

| Who | What | Where it is used | Release |
|---|---|---|---|
| The Gruntmods Edition team | The extra map-special entries of `bin/TILEDATA.BIN` and the skirmish mission `maps/_SPAWN.MIS` (values only, in OpenD2K's own 1.06 table) | 1998 CD players play online with Gruntmods players (`formats/rules106.*`, docs/cd-vs-106.md) | 0.0.6 |

## Reference work

| Who | What | Where it is used | Release |
|---|---|---|---|
| jkoncick (D2kEditor, MIT) and the community patch authors (FunkyFr3sh and contributors, dune2000-sp-patches) | What each mission event and condition field means, the extended event format (facts only, no code) | the map editor's Mission tab (`src/editor/mission_script.*`), the extended missions (`game/mission_ext.cpp`) | 0.0.7 |

Every public release snapshot commit carries the co-author lines of that release's code contributors, so GitHub
links their profiles (docs: the release checklist, export step).

## Reports and ideas

| Handle | What | Where | Release |
|---|---|---|---|
| Tempgame | long press to attack-move on touch screens | Discord | 0.0.8 (in development) |
| Tempgame | the fps line hidden by a curved phone screen, and speed results for Enhanced, 3D Classic and 3D | Discord | 0.0.8 (in development) |
| RandyArmy | split screen for two players | YouTube 0.0.6 | 0.0.8 (in development) |
| kruhol | split screen co-op with two controllers on one big screen | Discord | 0.0.8 (in development) |
| mmagaszd-byte | reported Android Vulkan failures with Enhanced and 3D graphics | GitHub #73 | 0.0.8 (in development) |
| Tempgame | supplied Android logs that isolated the Vulkan failure during graphics previews, and tested the graphics settings on a phone with a small graphics chip | Discord | 0.0.8 (in development) |
| GreenIsNikola | spotted blast marks on the ground after a mission restart | YouTube | 0.0.8 (in development) |
| CTLN7 | solo skirmishes that always began at the same start position | Discord #suggestions | 0.0.8 (in development) |
| TheVekToR and CTLN7 | walls in a line, now dragged with Construction: On site | Discord #general | 0.0.8 (in development) |
| X3M and TAK02 | walls that are placed first and then built piece by piece, the idea behind Construction: On site | Discord, "Wall repair" thread | 0.0.8 (in development) |
| Nanakio and Module | building without concrete slabs, part of Construction: On site | Discord | 0.0.8 (in development) |
| mrcalhoun, CTLN7, X3M and feda | the option to hide the skirmish timer, and what it is for | Discord | 0.0.8 (in development) |
| Slon | single orders before endless ones in the extended production queue | Discord #general-ru | 0.0.8 (in development) |
| bouldozer | the launcher ignoring portable mode | Discord #general, #suggestions | 0.0.8 (in development) |
| nithanoz | the button that restores the default settings, and choosing the launcher's install folder | Discord | 0.0.8 (in development) |
| Noctis4822 | menu, loading and briefing text too small on a wide phone | GitHub #109 | 0.0.8 (in development) |
| CTLN7 | missed MCV deployment clicks near the edge or just after selection | Discord #bug-reports | 0.0.8 (in development) |
| CTLN7 | health bar placement in Enhanced 2D | Discord #bug-reports | 0.0.8 (in development) |
| darthskarr8975 | light infantry carrying a minigun with a top grip and flexible ammunition feed | YouTube 0.0.6 | 0.0.8 (in development) |
| DaveKing12345 | Imperial Palace picture and Emperor house identity in skirmish and multiplayer | GitHub #87 | 0.0.8 (in development) |
| darthskarr8975 | a visible starship on the Imperial Palace | YouTube | 0.0.8 (in development) |
| disorderforever-cmd, Slon, Mihail, ДжекКовальский | checking when tanks fire on the PC and PlayStation versions | GitHub #90, Discord and YouTube | 0.0.8 (in development) |
| CTLN7 and X3M | Repair Pad rally point, now also used for optional return flights | Discord | 0.0.8 (in development) |
| MrChaser and strategyfun | a sharper view of the original production icons | YouTube co-op stream, 2026-12-14 | 0.0.8 (in development) |
| Project owner | online map and mission library, campaign editing with branching routes | project brief | 0.0.8 (in development) |
| Project owner, Nixon and Slon | setup guide and feedback on making new options easier to find | project brief and Discord | 0.0.8 (in development) |
| Project owner | Atreides, Harkonnen and Ordos palaces, damage and the Death Hand launch | project brief | 0.0.8 (in development) |
| The owner | giving an MCV to an ally in a team skirmish | project feedback | 0.0.8 (in development) |
| A YouTube viewer | dispatch harvesters to nearby spice after unloading, with separate destinations | YouTube via the owner, 2026-12-08 | 0.0.8 (in development) |
| Project owner | a working economy and active starting forces for the mission's side in Play as | Project discussion, 2026-12-11 | 0.0.8 (in development) |
| Luca and TAK02 | Extended mission checks for Your house | Discord #suggestions, original idea and feedback | 0.0.8 (in development) |
| X3M and TAK02 | the discussion about seeing construction in stages, including a separate proposal for walls | Discord, Wall repair | 0.0.8 (in development) |
| Project owner | local achievements for campaigns, exploration and battles | Project discussion, 2026-12-06 | 0.0.8 (in development) |
| Project owner | requests for support, production and supplies from computer allies | Project discussion, 2026-12-09 | 0.0.8 (in development) |
| Project owner | locally generated subtitles for cutscenes, including English | Project discussion, 2026-12-08 | 0.0.8 (in development) |
| Project owner | Imperial Guard tank and Original-style sprites for new units | project brief | 0.0.8 (in development) |
| Qbert | walking out through the angled barracks doors | Discord barracks thread | 0.0.8 (in development) |
| TheVekToR | reported the canyon bridge hidden by ruins and the missing crossings in Enhanced and 3D | Discord #bug-reports | 0.0.8 (in development) |
| TAK02 and Luca | mod manager with separate folders, switches and priority order | Discord #mods, Mod-Manager | 0.0.8 (in development) |
| Random Bystander | sound pack support, including loose replacement sounds | Discord #general | 0.0.8 (in development) |
| The owner | automatic PS1 models and disc import on the 3D Classic tab | Project feedback | 0.0.8 (in development) |
| The owner | launcher display scaling on Windows | Project feedback | 0.0.8 (in development) |
| Random Bystander and TAK02 | silhouettes of own units hidden behind buildings | Discord #suggestions | 0.0.7 (in development) |
| CTLN7 and Module | bolder selection marks and a ground halo for small infantry | Discord #suggestions | 0.0.7 (in development) |
| DaveKing12345 | unit names when pointing at a unit | GitHub #96 | 0.0.7 (in development) |
| TAK02 and Nixon | keeping the low-poly soldiers available in the Previous models option | Discord #suggestions | 0.0.7 (in development) |
| Nixon and Slon | feedback on the first-run setup guide | Discord | 0.0.7 (in development) |
| TAK02 and Nixon | the low-poly soldiers kept as an option | Discord #suggestions | 0.0.7 (in development) |
| strategyfun and TAK02 | 3D decoration props: the wrecks, ruins, bones and the worm skeleton of the original tiles kept as 3D props | YouTube co-op stream (strategyfun), Discord #general (TAK02) | 0.0.7 (in development) |
| omnisightseeing, TAK02, Qbert and X3M | the barracks rework: eagle wings and talons, diagonal gates, the ram's support, nostrils and red eyes | Discord barracks thread | 0.0.7 (in development) |
| Nixon | a soft fade at the edge of the map | Discord #suggestions | 0.0.7 (in development) |
| willow3100 | support for the French CD version: French, German and Spanish CDs are recognised as their language | GitHub #101 | 0.0.7 (in development) |
| MrChaser and strategyfun | AI: Modern flank attacks, waves that stop falling back, home defence and allied computer players attacking together | YouTube co-op stream, 2026-12-14 | 0.0.7 (in development) |
| disorderforever-cmd | an AI that scales to the player's strength ("AI strength: Scale to player") | GitHub #90 | 0.0.7 (in development) |
| DaveKing12345 | a "Build speed" game rule; switching the multiplayer-only units off | GitHub #86, #88 | 0.0.7 (in development) |
| MrChaser and strategyfun | idle harvesters going back to work (game rule) | YouTube co-op stream, 2026-12-14 | 0.0.7 (in development) |
| Pirate667 | several armies on one start position (game rule "Start positions: Shared") | Discord #suggestions | 0.0.7 (in development) |
| Duke Falcon | the starport order limit, now also "6 per starport" | Dune2k forum | 0.0.7 (in development) |
| PKgamer425 | frame limit lost after switching away from the game | GitHub #89 | 0.0.7 (in development) |
| Ax! | full Options from the Original main and pause menus, plus Enhanced skirmish setup with Original graphics | Discord #bug-reports | 0.0.7 (in development) |
| Nixon and TAK02 | building power in the build cards, plus game speed steps from Nixon | Discord | 0.0.7 (in development) |
| MrChaser, strategyfun and CTLN7 | clickable starting positions online and in offline team games | YouTube co-op stream, Discord | 0.0.7 (in development) |
| DaveKing12345 | house emblems, numbered flags and individual skirmish opponents | GitHub #85 | 0.0.7 (in development) |
| DaveKing12345 | building power and construction times for buildings and units | GitHub #95 | 0.0.7 (in development) |
| MrChaser and strategyfun | co-op ping wheel and drawing routes for allies | YouTube co-op stream, 2026-12-14 | 0.0.7 (in development) |
| MrChaser and strategyfun | a detailed minimap with terrain and clearer unit markers | YouTube co-op stream, 2026-12-14 | In development |
| strategyfun and MrChaser | feedback on the Devastator self-destruct effect | YouTube co-op stream, 2026-12-14 | 0.0.7 (in development) |
| TAK02 | feedback on the moving sand and blue sparks that give away a travelling worm | Discord | 0.0.7 (in development) |
| TAK02 and Tempgame | how kills count and how quickly units progress | Discord | 0.0.7 (in development) |
| X3M and pouqya | independent production queues for individual factories and barracks | Discord and YouTube | 0.0.7 (in development) |
| theholyark4443 and James-nb5fd | feedback on accessing production and construction together | YouTube | 0.0.7 (in development) |
| LongJohnNova and James-nb5fd | queuing building projects at the Construction Yard | Discord and YouTube | 0.0.7 (in development) |
| LongJohnNova, CTLN7 and DaveKing12345 | Shift-queued (chained) orders and target lines | Discord and GitHub #97 | 0.0.7 (in development) |
| Slon | cycling several continuous orders in the requested proportions with Alt+left click | Discord | 0.0.7 (in development) |
| Slon | attack-move confirmed with the right click in Modern controls (left click cancels) | Discord | 0.0.7 (in development) |
| Slon | the "Concrete: Not needed" game rule (first "Building decay: Off"): full health without concrete, no decay, no concrete offered | Discord | 0.0.7 (in development) |
| Slon | reported the pixelated craters on the Enhanced terrain with Classic effects and the grey selection box over the shroud in the 1998 graphics | Discord | 0.0.7 (in development) |
| CTLN7 and X3M | a rally point for vehicles leaving the Repair Pad | Discord | 0.0.7 (in development) |
| TAK02 | moving ally transfers away from routine production clicks | Discord | 0.0.7 (in development) |
| TAK02 | separate hotkeys to recall harvesters and retreat armed units | Discord | 0.0.7 (in development) |
| CTLN7 | an up arrow for units awaiting a carryall in Enhanced and 3D, cancelling repair or sell on empty ground with Modern controls | Discord | 0.0.7 (in development) |
| pouqya | optional unit veterancy | YouTube | 0.0.7 (in development) |
| morfidon | three ranks, promotion feedback and Elite recovery | GitHub #51 | 0.0.7 (in development) |
| Luca and X3M | promotion by value destroyed and different bonuses for each house | Discord | 0.0.7 (in development) |
| Luca | the OpenD2K Launcher with one-click updates ("Launcher updater", like CnCNet's) | Discord #suggestions | 0.0.7 (in development) |
| bladan83 | a larger 3D sandworm with lightning and a longer swallow animation | GitHub #38 | 0.0.7 (in development) |
| strategyfun and MrChaser | the Engineer's white suit for visibility and the Trooper's shoulder pose | YouTube co-op stream, 2026-12-14 | 0.0.7 (in development) |
| hansvangent | trackpad scrolling on Mac (two-finger pan, pinch zoom) | GitHub #9 | 0.0.4 |
| khaiphamba5991 | attack-move with one press of A | YouTube | 0.0.4 |
| khaiphamba5991 | smoother leg movement for 3D infantry ("the 3D infantry legs when moving are kinda clunky") | YouTube | 0.0.6 |
| Traxis | crates and worms in the Enhanced skirmish lobby; menu music stopping for cutscenes | GitHub #11, #12 | 0.0.4 |
| CZpersi | menu music and cutscenes; Android mouse cursor, two-finger rotation, audio recovery | YouTube | 0.0.4 |
| MarkFeuerborn | infantry size option and classic infantry sprites in 3D | GitHub #6 | 0.0.4 |
| Duke Falcon | infantry size; Windows 7 testing; starport order limit | Dune2k forum / ModDB | 0.0.4, 0.0.6 |
| MODDEDbyBACTERIA | Windows 8.1 testing | YouTube | 0.0.4 |
| JacksonAllan | fullscreen crash, safe start mode, fullscreen resolution, display scaling (Render: Half on Windows, 3D Auto floor, 3D upscale Sharp) | GitHub #7, #3 | 0.0.4, 0.0.6 |
| JohanW1977 | 3D GPU fallback, campaign start on Linux, fullscreen crash report | GitHub #3 | 0.0.4 |
| r30413 | feedback on visible muzzle flashes | YouTube | 0.0.7 (in development) |
| X3M | 4K fullscreen report; worms eat thumpers | ModDB forum / Discord | 0.0.4, 0.0.6 |
| omarh92 | skirmish colour, stealth units hidden in Enhanced / 3D | GitHub #4 | 0.0.4 |
| conquerer6 | "can't deploy" feedback for a blocked MCV | GitHub #10 | 0.0.4 |
| Dmcfrost | difficulty in the Enhanced menus | YouTube | 0.0.4 |
| GavxSG | Android 20:9 full screen | Reddit | 0.0.4 |
| Nyerguds | faster ornithopter wings | YouTube | 0.0.4 |
| DamianWozniak-g2s | a sandstorm instead of the black fog of war; wild animals | YouTube | 0.0.4 |
| temp911Luke | sandstorm haze as the fog of war | YouTube | 0.0.4 |
| pausetacticality | tactical pause | YouTube | 0.0.4 |
| alexandrepv | stronger ambient occlusion on 3D models | YouTube | 0.0.4 |
| Mobay18 | flyers that feel airborne | YouTube | 0.0.4 |
| profjang4058 | moving the map without a radar | YouTube | 0.0.4 |
| IlfirinPL | Modern-controls repair pad / refinery / primary building clicks; auto save and select-all ideas | GitHub #14, #16, #17 | 0.0.4 / 0.0.5 |
| Brakker643 | confirming #14, primary building, 3D edge panning | GitHub #14, #19 | 0.0.4 |
| optimyst99 | art pack installer crash | GitHub #2 | 0.0.4 |
| pandafirebird | Harkonnen repair pad | GitHub #1 | earlier |
| N0iRWoLF | skirmish music | GitHub #13 | earlier |
| CTLN7 | offline team skirmish with computer allies | Discord | 0.0.6 |
| WindyQ (AlphaZeroQ) | customizable hotkeys | GitHub #41 | 0.0.6 |
| edemirkan | gamepad / TV remote support | GitHub #35 | 0.0.6 |
| Slon | first-run controls question (Classic 1998 or Modern RTS) after finding the default mouse scheme unplayable | Discord | 0.0.6 |
| JosephD2K | key rebinding for online players | YouTube | 0.0.6 |
| a ModDB guest | WASD camera keys | ModDB | 0.0.6 |
| foxtrot2novmbr | attack-move and factory rally points on the touch bar (phones / tablets) | ModDB | 0.0.6 |
| TiberFCSL | menus switching between English and Spanish; Graphics options pictures freezing the menus (Linux) | ModDB | 0.0.6 |
| PKgamer425 | VR: geometric stereo with per-eye cameras, HUD over both eyes, world-scale slider | GitHub #31, discussion #26 | 0.0.6 |
| rodion-dolin | VR: side-by-side stereo with eye separation / convergence as the first step (Quest 3, SteamVR theatre); stereo as a display setting for the whole app, World scale folded into Eye separation, mouse confinement (PR #75 discussion) | discussion #26, PR #75 | 0.0.6 |
| JinXter | VR diorama view of Arrakis | Discord | 0.0.6 |
| Nixon | zoom-out limit like the 1998 view, tighter camera angle | Discord #suggestions | 0.0.6 |
| Polf-h7t | zoom-out limit in 3D Classic | YouTube | 0.0.6 |
| TAK02 | zoom-out limit as an option, not a fixed change | Discord #suggestions | 0.0.6 |
| Luca | "Your house": play a mission / campaign with another house | Discord #suggestions | 0.0.6 |
| corral1976 | Spanish mission-won banner typo ("MISIÓN COMPLIDA") | GitHub #74 | 0.0.6 |
| Luca | Ordos mission 2: the Raider had no description in the briefing | Discord | 0.0.6 |
| TAK02 | comments on "Your house" (faction choice versions) | Discord #suggestions | 0.0.6 |
| Wolfblade | wall repair instead of sell + rebuild | Discord #suggestions | 0.0.6 |
| TAK02 | wall repair by placing a new segment on a damaged wall (C&C style) | Discord #suggestions | 0.0.6 |
| Nixon | the territory map's Next button skipped missions ("Campaing rewind") | Discord #suggestions | 0.0.6 |
| l0cal | "you have to play at least the final mission" (Next / campaign completion) | Discord #suggestions | 0.0.6 |
| crc4430 | the host sends a multiplayer save (.d2kmp) to joiners in the lobby | GitHub #67 | 0.0.6 |
| strategyfun and MrChaser | co-op stream: the building placement cursor stayed after the partner placed it; the last enemy harvester should not keep a mission going; the host's lobby settings should be remembered and a match should return to the lobby; transfers to allies; co-op awareness (the partner's placement outline, pings on the minimap); few enemy attacks (AI: Modern became the Enhanced / 3D default); Shared base was too easy (co-op enemy strength) | YouTube stream | 0.0.6 |
| Module and TAK02 | always one free harvester for a side with a refinery (the "Free harvester when none left" rule) | Discord #suggestions | 0.0.6 |
| Slovnoslon | "unit ready" only when the queued order is complete; double-click type select with the Original controls | YouTube | 0.0.6 |
| sebastiannowak8443 | Windows 7 testing on two PCs: pixelated terrain when zoomed in; the in-game Options button clicked by accident (Enhanced); a clearer 3D fallback message on Windows 7 / 8.1 | YouTube | 0.0.6 |
| darthskarr8975 | the Emperor barracks with a lion (the house animal on every barracks) | YouTube | 0.0.5 / 0.0.6 |
| TAK02 | damaged buildings: more soot, small open flames (the gate lion's damaged model) | Discord | 0.0.6 |
| MrChaser | the infantry as the weakest part of the 3D look (new 3D infantry models, faces, field gear and movement) | YouTube | 0.0.6 |
| TAK02 | soldiers walking out of the Emperor lion barracks' mouth (as in the Psi-Corps barracks) | Discord #suggestions | 0.0.6 |
| Demian Rootring | private security report: multiplayer file names and transfers, crafted game data / saves / 3D models, room server | email | 0.0.6 |

<!-- TODO (2026-12-08): add X3M (Discord) as the tester of the Dutch language (Nederlands) once he has tested it - not a credit yet. -->

Ideas on the roadmap: saxus (readability in 3D), airun5362 (building shapes, icon perspective), IlfirinPL (auto save, select all).
