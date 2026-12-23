# Changelog

All notable changes to OpenD2K. Versions follow `MAJOR.MINOR.PATCH`; while the major version is 0,
any release may change settings or save games (old saves keep loading where possible).

## Unreleased (0.0.8)

### Added
- **Long press to attack-move on touch screens** (Tempgame, Discord). With armed units selected, hold a spot on the map
  and let go without dragging: they attack-move there, and on an enemy they attack it. A ring and the attack cursor show
  what letting go will do. Drag, or put down a second finger, to cancel; a drag still draws a selection box. On by
  default, also with Graphics: Original; turn it off with **Options > Controls > Long press: Attack-move** (shown with a
  touch screen).
- **3D on phones and tablets no longer freezes when you zoom in** (the owner, on an iPhone 16 Pro Max). The game stood still for half
  a second or longer whenever new ground came into view. Now the ground is soft for a moment and then sharp. The 3D picture is
  also drawn with fewer pixels there (text and buttons stay sharp), and **3D resolution: Auto** now reacts when a game is very slow.
- **Placing buildings on a touch screen: V and X** (the owner). A building stands on the map as soon as you choose it. Drag it, or
  tap the map to put it there, and press V to build or X to cancel. A tap alone no longer builds anything.
- **The side panel always fits the screen** (the owner, on an Android TV). With a large UI scale the building cards could be
  pushed off the bottom, and nothing could be built.
- **Quality: Low, Medium, High and Ultra** (the owner). The levels are now the first choice in **Options > Graphics > Display** and
  cover the whole 3D picture: its resolution, how early simpler models are used, the size of model textures, shadows, contact shadows, haze and
  small stones. **High** is the look you have now. **Low** and **Medium** also stop the short freezes when new ground comes into view
  on slow graphics chips. **Ultra** draws more pixels, finer shadows and more detail on models. Texture sizes change with the next game.
- **Art packs from the shared folder on phones and tablets**: a pack copied with a cable into `artpacks` next to the game's data is
  found, without downloading it on the phone.
- **3D needs much less memory on phones** (the owner, on an iPhone 12 Pro Max and a Galaxy A16, where the system closed the game).
  Phones whose graphics chip cannot use the models' compressed textures load them in a smaller size, and Android gets back the
  memory that was only needed for loading.
- **No more half-second stops in 3D when the map changes** (the owner). The minimap's ground was drawn anew for the whole map after
  every new building or harvested field: half a second each time on an iPhone. Now only the part that changed is drawn.
- **Frame time display moved in on phones and tablets** (Tempgame, Discord): the fps line no longer starts at the very edge,
  where a curved screen or a notch hides the first numbers.
- **Split screen: two players on one screen** (RandyArmy, YouTube, and kruhol, Discord). In **Skirmish > Players** turn on
  *Split screen* and choose whether player 2 is your ally, your rival or shares your base. Use two gamepads, or mouse and
  keyboard for player 1 and a gamepad for player 2. The halves lie side by side or one above the other. **Multiplayer**
  has the same page. Off by default; saving is not available in split screen. Original and Enhanced graphics;
  Enhanced needs a machine with 8 GB of memory.
- **Mod manager in Options → Mods** (TAK02 and Luca, Discord #mods, and Random Bystander, Discord #general,
  for sound packs). Mods start off. On desktop, open the mods folder, drop in a folder with `mod.ini` and
  choose Refresh. Switch mods on or off and move them up or down. The highest checked mod wins each conflict.
  Try different sounds, music, art, maps, campaigns or rules without overwriting game files. WAV and Ogg Vorbis
  replacements work alongside AUD. Different cosmetic packs work in multiplayer. If the rules differ, the lobby
  names the packs. Saves warn about changed content and require the same rules mods.
- **Construction: On site** (the owner, after ideas from X3M, TAK02, TheVekToR, CTLN7, Nanakio and Module, Discord). A new
  rule in **Options > Game rules**: you place a building first, then it is built there, over the original's whole building
  time. Choose a building and its footprint hangs on the pointer at once. Place as many as you like: the construction yard
  builds them one after another and you pay little by little. Every graphics mode shows how far the work is. Enemies can
  shoot at a building that isn't finished; it works only when it is. Right click it with nothing selected, sell it or right
  click its card to cancel and get your money back. No concrete is needed. **Walls are drawn as a line**: press, drag, let
  go. With touch, drag one finger; with a gamepad, hold A and move. The computer players build the same way. Off by default
  and in the Original preset; for skirmish, missions, split screen and multiplayer (the host sets it in the lobby).
- **36 local achievements** (owner request). Open **Achievements** from the main menu or from
  **Options** with the original menus. Track campaign progress, drive off a worm or beat three Hard
  opponents. An award is saved the moment you earn it, without cheats. Notices stay quiet by default
  in Original. [How achievements work](docs/achievements.md).
- **Orders for computer allies** (the owner). Ask a Modern AI teammate in a skirmish to attack, defend,
  escort a harvester, follow you, retreat or build more tanks or anti-air. In multiplayer you can request troops
  or credits if the host allows transfers. Press **V**, or hold it and release in the centre of the ping wheel
  if you have human allies too. On touch hold **Guard**. On a controller use the command ring and Confirm.
  See [Ally orders](docs/ally-orders.md).
- **Community workshop and campaign editor** (the owner). Save a campaign with branching missions, a
  tactical cover and translated briefings. Import, play and edit local copies in either menu style. When the
  online [workshop](docs/workshop.md) on opend2k.com opens, you can browse and download without an account. Sign in
  with Discord by typing a short code on the website, from a computer, phone or TV, to upload, rate and manage your
  own creations. Campaigns may hold up to 100 MB of maps. The game checks a map before the upload and names what
  needs a change. Take a creation off your device with Remove in the Library. Until the online workshop opens, its page
  says so and everything local works.
- **On-site construction** (the owner, with ideas from X3M and TAK02 on Discord). Choose **Building
  animation → On site** in Enhanced 2D or 3D. A pair of tracked carriers lays the foundation and raises
  a crane. Watch the building go up in sections or come apart when you sell it. The animation uses the
  usual construction time. Walls and concrete keep their existing rules.
- **[Imperial Guard tank](docs/imperial-guard.md)** (the owner). Turn on Imperial Guard tank in
  skirmish setup or in the multiplayer lobby to give the Emperor a slow, heavily armoured tank with
  a powerful gun. Requires a Heavy Factory and a Research Centre at tech level 6. Costs 1,050 credits.
  Off by default. Works in all graphics modes.
- **[Cutscene subtitles](docs/subtitles.md)** (the owner). In **Movies → Subtitles**, choose one of eight
  languages for PC and PlayStation movies. Open **Options → Movies** if you use the Original menu.
  On a computer you can generate editable subtitles from your own movies with local tools and an optional
  model download. Your device can receive the files over Wi-Fi. Subtitles start off.
- **Repair Pad airlift** (the owner, building on CTLN7 and X3M's rally point suggestion).
  Set a flag more than 20 tiles from your Repair Pad near another of your buildings. An idle Carryall
  can take repaired vehicles there if the ground route is explored and clear of enemy lines. Otherwise
  they drive. A blocked landing sends the Carryall back to the pad area. Turn this on in Game rules
  or in the multiplayer lobby. It starts off.
- **Smarter harvesters** (a YouTube viewer, via the owner). After unloading, harvesters can head for
  nearby spice and spread out across open tiles. The rule applies to computer players too. It is off
  by default. In multiplayer, the host chooses it for everyone.
- **Play as another side** (the owner). The mission's original side now has a Modern AI commander.
  It builds an economy, sends out its starting forces and adapts to difficulty. You still control the
  side you chose. Starting on the usual side or continuing an older save keeps the previous behaviour.
- **Your house in extended missions** (the owner, following Luca's suggestion and TAK02's feedback on Discord).
  When you switch houses, scripted objectives and events recognise your new units and buildings.
  A captured enemy palace still counts as a capture.
- **Give an MCV to an ally** (the owner). With unit transfers on, select one or more MCVs in a team
  skirmish and press **J**. Your human ally can deploy them. Keep at least one ground unit or a building
  other than a wall. Campaign missions still keep each MCV with its owner.
- **Choose your build icons** (MrChaser and strategyfun, YouTube). Under Graphics, choose Icons in the
  Interface section or change them while paused. Keep the redesigned portraits or use the icons from
  your game files. Original, sharp smooths diagonal edges on this device. Original, pixel keeps the
  blocky look. The choice carries over between Enhanced and both 3D presets.
- **Skirmish timer** (mrcalhoun, CTLN7 and X3M, Discord; feda explained it). The countdown in skirmish and multiplayer
  battles is only a reference for games with a "no rush" agreement. **Options > Controls > Skirmish timer** shows or hides
  it. It is hidden by default with Enhanced and 3D graphics and shown with Original. Missions keep their timer.
- **Restore default settings** (nithanoz, Discord). The button is at the end of **Options > General** in the main menu and
  asks first. Options, key bindings and controller buttons go back to a new player's defaults on your device. Your game
  data folder, disc images, art packs, mods, saves, achievements, player name and language stay.
- **Choose the launcher's folder** (nithanoz, Discord). "Choose folder..." in the launcher sets where the game is
  installed. If OpenD2K can't write there, the launcher tells you.
- **Setup guide for 0.0.8** (the owner, Nixon and Slon). The guide includes the Mods list and load order.
  Open the PS1 disc picker, manage mods or find the Repair Pad airlift setting from the update page.
  Opening the guide preserves your settings.

### Changed
- **Single orders go before endless ones** (Slon, Discord #general-ru; **Production queue: Extended**). A unit you order
  once is built before the next unit of an endless order. The unit in progress is finished first, and the endless order
  stays set. The Original queue is unchanged. Everybody in a network game needs the same version.
- **3D Classic now uses the models from your PS1 disc when available** (the owner). Select
  **Options → Graphics → 3D Classic → Import PS1 disc...** or use an image you already selected.
  The original PC tiles stay on 3D terrain. You can tilt and zoom with the PS1 models, but the
  camera direction stays fixed. Both 3D presets still need the 3D art pack. Classic uses its
  models if the disc is unavailable. You can also choose them in Custom.
- **Light infantry carry a minigun** (darthskarr8975, YouTube). The new art shows a six-barrel gun,
  an overhead grip and a segmented feed that hangs from the gun and folds out beside a crawling soldier.
  In Enhanced 2D and 3D the muzzle flash follows the gun. With smooth motion the barrels spin up during
  a burst and coast to a stop. The rate of fire, damage and Original graphics stay the same.
- **The Emperor's insignia** (DaveKing12345, [#87](https://github.com/OpenD2K/opend2k/issues/87)).
  The lion now appears on the skirmish score screen. With the classic sidebar, the Emperor's inactive
  radar also shows the lion in skirmish, multiplayer, the Emperor campaign and Play as.
- **A frigate on the Imperial Palace** (darthskarr8975, YouTube, and DaveKing12345,
  [#87](https://github.com/OpenD2K/opend2k/issues/87)). The Emperor now has a ship docked above the
  stepped galleries, with a boarding stair, two flags and three engines. The new palace and its build
  picture appear with the updated art packs. The Sardaukar drop works as before.
- **Atreides Palace** (the owner). The new art packs add a council hall with a blue pennant,
  copper domes and a gallery overlooking the gate. The lamps show when the palace is charging.
  In Enhanced and 3D, heavy damage breaks the front wall and part of the terrace.
- **Harkonnen Palace** (the owner). The new palace opens its launch doors as the Death Hand rises
  through the shaft. You can follow the same rocket into the sky in Enhanced and 3D. The old art packs
  still work. Launch time, damage and targeting stay the same.
- **Ordos Palace** (the owner). The new exchange has twin green roofs above a gold terrace.
  Glass lamps pick out the entrance and the gallery at night. The updated art packs include the
  damaged palace and a matching picture in the build menu.

### Performance
- **Enhanced starts lighter on small phones and TVs** (Tempgame, Discord, tested it on his phone). On a phone, tablet or TV with a small
  graphics chip a new player gets Enhanced with the upscaled ground, the plain soft shroud and no HDR drawing. On his phone these
  settings went from 2 or 3 pictures a second to about 30. If you use one of the presets, it changes once; your own mix of settings stays,
  and you can choose everything in Options as before.
- **A question before 3D on small phones and TVs** (Tempgame, Discord). 3D can be very slow there or stop the graphics driver. The game now
  says so before it switches, and offers 3D Classic.
- **Enhanced and 3D need less memory** (the owner). The 3D models take a third less room, and the enlarged copies of the
  original ground tiles are only made when they are drawn. Enhanced's unit and building pictures are only kept as sharp as the
  zoom can show, and get sharper when you zoom in. On a 1080p screen a large Enhanced battle needs about half the memory it did.
- **3D starts lighter and loads models when they are needed** (the owner). A game no longer loads every model its houses could ever
  build. It loads what you see, and the rest while you play, when you start building it or when an enemy comes near. A few hundred MB less
  in most 3D games. Model textures are only as sharp as your zoom can show and get sharper when you zoom in; for a moment a model can
  look a little soft.
- **No more short stalls in 3D when something new appears** (the owner). Each explosion or unit picture shown for the first time made
  the game wait for the graphics chip.
- **3D no longer draws what nobody can see** (the owner's idea: "in old games the buildings were empty inside"). About a third of
  the triangles of our buildings and vehicles are inside, underneath or always covered. With the 3D packs of this version the game
  leaves them out, and skips the sides that face away from you. The picture is the same, and the graphics chip has 6 to 18 % less to
  do in 3D. While a building goes up, is sold or falls apart it is still drawn whole. Older packs work as before.
- **3D runs up to twice as fast** (the owner). In 3D with the Reimagined look, more than half of the graphics chip's work was to work out
  sand, rock, spice and concrete again for every pixel of every picture. Now the game paints the ground once, piece by piece as the
  camera gets there, and only the light on it is new in every picture. On the Mac we tested, the graphics chip needs about half the time in a
  normal battle, and less than half on a 5K display; on our Windows laptop about a quarter less. So 3D is smoother and the computer
  stays cooler. It looks the same and needs no more
  memory. It works on Android too. (`groundCache=on` or `off` in settings.ini decides by hand.)
- **Zoomed out, 3D draws simpler models** (the owner's rule: "zoomed out = simpler models, zoomed in = the full ones", for everything). A tank
  has 23,500 triangles, even when it is only 40 pixels long. With the 3D packs of this version every model has up to three simpler versions:
  vehicles, soldiers, buildings, turrets, walls, aircraft, wrecks and the sandworm. The game takes the one that fits its size on your screen, so the
  picture stays the same: house colours, emblems, lamps, windows and moving parts are still in their places. Close up you always see the full
  model. The graphics chip needs a sixth to a quarter less time for a 3D picture (measured on an M4 Pro Mac), most in large battles. The vehicles in
  Enhanced follow the same rule. Older packs work as before.
- **Much less memory in long games** (the owner). Enhanced kept every unit and building picture it had ever prepared, for the
  whole map, so a long skirmish with five computer players reached 5 GB. There is a limit now that depends on your
  computer's memory, and only what you can see and are about to see is prepared. That skirmish stays below 3 GB. 3D
  Classic and 3D Reimagined no longer prepare 2D pictures for things they draw as 3D models: about 1.3 GB less in a large
  battle. The picture is the same.

### Fixed
- **Settings changed during a battle are kept** when the phone closes the game in the background, or when it crashes. Until now they were only
  saved when you left the battle (found while testing the Android test build).
- **The picture no longer freezes on phones with VSync off** (Tempgame, Discord). On an Android phone the picture could stop at
  the start or the end of a mission while the game ran on. Phones, tablets and TVs now always wait for the display and never
  draw more pictures than it can show, which also saves battery. Options there have a *Frame rate limit* but no *VSync* row.
- **Every solo skirmish is different again** (CTLN7, Discord #suggestions). Random start positions, the computer
  players' houses and the crates came out the same in every game. Each new skirmish and mission now draws its own
  random numbers, and so does Restart mission. The number is in the log, and `--seed N` repeats a game.
- **The launcher works with a portable OpenD2K** (bouldozer, Discord). Put the launcher in the folder with
  `portable.txt`, or choose that folder. It then finds the game, settings, saves and art packs there and updates that copy
  with only the changed files, instead of downloading everything again. Your own files stay where they are.
- **Larger menu text on phones** (Noctis4822, GitHub #109). The Esc menu, its Options, the save and load pages, the
  loading screen and the campaign briefing were laid out for a computer screen and hard to read on a phone. They now use
  the whole screen with larger text and buttons, and long briefings scroll. The other menus use the full width of a wide
  phone. **UI scale** (Options > Graphics) now also enlarges the menus on phones: 200 to 300 % make the text bigger as
  far as the screen has room. Quit on the main menu is no longer cut off at the bottom edge.
- **Soldier poses in long games** (the owner). Enhanced and 3D kept every pose of every soldier and machine until the
  game ended. Poses that nobody shows any more are now dropped after some seconds (a few MB in a long game).
- **Low graphics memory** (the owner). If Enhanced switches to a lower level of ground
  detail, it now frees the graphics memory used by the sharper tiles. The sharp ground comes back by itself
  after a few seconds, and in 3D a missing ground texture no longer hides the units and buildings.
- **Scrolling over changing spice** (the owner). Fixed a possible crash when scrolling or
  zooming while harvesters change the ground in Enhanced.
- **Enhanced terrain after a restart** (the owner). If the graphics driver interrupted the first
  frame, restarting the mission could leave the ground black or discoloured. Restart now restores
  the ground textures.
- **Android graphics stalls and Vulkan errors** (mmagaszd-byte, GitHub #73, and Tempgame, Discord).
  Opening Graphics now uses saved preview pictures. Enhanced terrain draws in smaller batches and uses
  less graphics memory. If the graphics driver stops while drawing the terrain or playing in 3D, the
  game starts in Enhanced with upscaled tiles next time. You can change this in Options > Graphics.
- **Starting minimised on Windows** (found in our own tests). With the Vulkan graphics driver, the game crashed when a shortcut
  started it minimised. It now starts and opens normally.
- **Windows launcher size** (the owner). The launcher follows the display scaling you set in Windows,
  including when you move it between screens. In narrow windows the buttons fit on two rows.
- **Vehicles attacking together no longer circle on the spot** (the owner, Atreides mission 9b; Unit movement: Modern,
  the default in Enhanced and 3D): when a cliff made the real route to the target lead away first, a vehicle
  switched between the target and its place in the group's fan every few seconds and never got to fire (a Harkonnen
  trike circling over four tiles, a combat tank turning back and forth). Once it heads for the target it now keeps
  going. Everybody in a network game needs the same version.
- **Bridges, cliff ramps and ice cliffs keep their own look in Enhanced and 3D** (TheVekToR, Discord #bug-reports;
  Decoration props, on by default): on maps with the standard desert tileset (for example Atreides mission 9 and
  Ordos mission 9) the painted bridge over the canyon was mistaken for a ruin and covered with three ruined building
  frames, and the wooden ramp that infantry climbs up a cliff became a gate between two pillars on a flat sand square.
  On the ice tileset a piece of an ice cliff became sand with ice crystals. All of these now show the map's own
  tiles in the tile-based views.
- **Bridges and stairs are visible on the modern terrain** (TheVekToR, Discord #bug-reports, and the owner).
  The default Enhanced terrain and 3D Reimagined now show wooden steps, stone bridges and metal grating,
  including broken spans. When a mission destroys a bridge, the gap appears during play.
  Metal bridges in 3D stand on piers, with room for a Harvester between the rails.
  Both lanes meet the bank on 6PLAY4. A stone arch spans the canyon in the ninth Atreides and Ordos missions.
  Units take the same paths as before. On the battle tileset, the Carryall wreck and collapsed radar
  dish no longer cover the cliff and low ruins. Both tile groups remain available in the map editor.
- **Clicking larger soldiers in Enhanced 2D** (the owner; Infantry size 125% and 150%). A click on the helmet now
  picks the soldier, also while he walks out of the barracks. A vehicle just behind him keeps its own clicks.
- **New soldiers walk through the barracks entrance** (Qbert, Discord). In 3D the Harkonnen and Ordos troops
  follow their angled gates, then turn onto the apron. The Atreides use the front arch. In Enhanced 2D the
  soldier comes out from under the lintel. The game still sends each unit to the same spot.
- **Restart mission clears blast marks** (GreenIsNikola, YouTube). The new battlefield is clear of the previous
  fight's scorches, smoke and wrecks, including impacts on concrete.
- **Deploying an MCV after selecting it** (CTLN7, Discord). A quick second click on the MCV now deploys it
  even if it registers as a double-click. With Original graphics, controls and movement, releasing outside
  its cell still gives the order at that point. Every other combination allows a slight slip across the edge.
  Modern controls also recognise a quick click on the body of a moving MCV.
  A blocked site still gives the usual warning.
- **Health bars in Enhanced 2D** (CTLN7, Discord). The bars follow each unit's size and the roof of a building.
  Infantry bars stay at the same height when you turn on veterancy. Group numbers and rank marks move with the bar.

### Verified
- **Firing on the move** (disorderforever-cmd, [GitHub #90](https://github.com/OpenD2K/opend2k/issues/90),
  Slon on Discord, Mihail and ДжекКовальский on YouTube). The Combat Tanks we tested in the PC and PlayStation games
  stopped to fire. Original remains the default. Select **On** in Game rules to let a turreted tank
  fire while pursuing a target.

## 0.0.7 - 2026-12-19

### Added
- **Field orders hint** (the owner and Astra): the first game you start with Field orders shows a small hint once:
  select your Construction Yard, Barracks or Factory to build with it, or use Quick orders. Click it to close; it
  also goes once you select a building, and never shows in Graphics: Original. Translated into every language.
- **AI assistant for the editor** (the owner's idea): your own AI assistant (Claude, ChatGPT or any app that speaks
  MCP) can build maps, generated terrain and missions for you. Ask in plain words ("a mission where Harkonnen fight
  the Emperor, who gets waves of Sardaukar") and it paints terrain and spice, places starts, bases and units, runs the
  generator, writes mission rules (reinforcements, repeating waves, messages in all 8 languages, win and lose), checks
  the map and saves it as your user map, which then shows in Custom missions or Skirmish. With the game open, Editor,
  **AI assistant**, switch the connection on and give the assistant the code: you watch every step appear in the
  editor, Ctrl+Z undoes any of them, and it can start a Test game. Off by default; only this computer can connect.
  The dialog has a ready configuration to copy (the assistant app starts `OpenD2K --mcp`). Privacy: what the assistant
  reads goes to its company's servers, so the original game's maps and missions are never sent (save a copy first if
  you want it to edit one) and it gets plain colour previews, not the game's graphics. Guide: docs/editor-mcp.md.
- **New Atreides, Ordos and Harkonnen barracks** (3D Reimagined models; Discord barracks thread and vote: omnisightseeing,
  TAK02, Qbert and X3M; darthskarr8975, YouTube: every barracks shows its house animal; the owner approved them on
  2026-12-19). Atreides: a bronze eagle with raised wings and open talons over lower, wider arches. Ordos: the serpent's
  gate now follows its gaze, with the cyan stones back at the base. Harkonnen: the ram skull on a taller red support,
  smoke from its own nostrils, solid red eyes and an angled iron gate. Each has a damaged look below half health. Same
  cells, exits, rules and sounds as before; soldiers crouch under the arches with Smooth motion on (render only).
- **Concrete: Original / Not needed** (Slon, Discord; completed by the owner): Slon's "Building decay" rule is now a
  complete "no concrete" rule. With Not needed, every building starts at full health without concrete and never wears
  down, concrete slabs are no longer offered (for you and the computer players), and no concrete is laid by itself
  under mission and skirmish start buildings, ready bases or a deployed MCV. Concrete drawn on the map stays. Same
  place as before: Options, Game rules (skirmish uses it from there) and the multiplayer and co-op lobby; Original
  stays the default in every preset, and your old setting carries over.
- **Decoration props** (the owner 2026-11-30; strategyfun, YouTube co-op stream: wrecks and the worm skeleton in 3D;
  TAK02, Discord: "Bit of a shame some detail gets lost in 3D"). The
  wrecks, bones and ruins that the original tilesets paint into some maps are no longer flattened in Enhanced and 3D:
  the game finds them on every map and draws our own props there (a 3D model in Graphics: 3D, a sprite made from the
  same model in Enhanced) over clean sand or rock. Only the look changes: every cell stays passable or blocked exactly
  as in the original. Original graphics keeps the original tiles. New option **Decoration props** (Options ->
  Graphics, Enhanced and 3D pages; on by default); a decoration without a model in an installed art pack keeps its
  painted tiles, so nothing disappears while the models are made. The map editor has a **Decorations** tool (place,
  move, turn and remove a decoration as one object; it saves as the original tiles) and the map generator a
  **Decoration props** slider (none / a few / many).
  The first art set includes 26 decorations. Look for a worm skeleton in the sand, a collapsed radar dish,
  half-buried silos and a tank with its turret torn loose (the owner's suggestion). The wrecked Quad
  uses its own wide tyres, with two lying loose in the sand (owner feedback).
- **Building placement: Push infantry** (disorderforever-cmd, GitHub #90): new option in Options -> Game rules and a
  multiplayer lobby rule. A building may be placed over your own soldiers: they walk off to free ground nearby and the
  building goes up as soon as they have left. If they have nowhere to go (or anything else stands there) the building
  cannot be placed, as before. Computer players and concrete keep the original rule; Original by default.
- **Setup guide** (the owner, with feedback from Nixon and Slon on Discord). Choose graphics and controls, adjust settings and find optional downloads.
  You can skip any step and reopen the guide from **Options → General**. After an update it starts with
  **New in this version** and keeps your current settings.
- **Choose starts on the map** (MrChaser and strategyfun on YouTube, CTLN7 on Discord,
  DaveKing12345 on GitHub #85). Select a player in
  Skirmish or the lobby and pick a numbered flag. Pick it again for Random. The host can set each computer's
  house, colour, team, start, difficulty and credits. The larger map opens from the lobby's position bar.
- **Ally calls and route arrows** (MrChaser and strategyfun, YouTube co-op stream). Hold V to choose one of six signals or hold V and
  drag to draw a route on the map or minimap. Quick pings stay available. On a controller use the command ring.
  On touch screens long-press the minimap.
- **AI: Modern attacks from the flanks, defends its base and fights with its allies** (MrChaser and strategyfun,
  YouTube co-op stream 2026-12-14; disorderforever-cmd, GitHub #90). When the enemy's army guards the direct way to its
  base, a wave of 12 or more splits into two or three mixed groups that go round to different sides of the base, wait
  for each other and attack at the same time. After a wave falls back the next one waits for up to twice as many units,
  and after two fallbacks in a row (Easy three, Hard one) a wave no longer turns back until it has lost 70 %. Easy
  retreats sooner, Hard later, and Hard sends a few fast vehicles after unguarded harvesters while its wave gathers.
  Waves come in from the side the enemy army does not cover and go for outlying buildings and refineries before the
  guarded core. The army now turns back to defend its base when attackers outweigh the base defence (while it
  gathers or is still on its way; once at the enemy base only when its own base is about to fall), and carries on
  afterwards. Allied computer players (for example the Mercenaries and the Ordos in E6V1, or a team skirmish) pick the
  same target, launch together, come in from different sides and attack at the same time. New option **AI strength:
  Scale to player** (Options -> Game rules, with AI: Modern, single-player games): each wave matches the army it
  attacks (plus your buildings and money), and while the computer player is ahead its waves come less often. AI:
  Original is unchanged.
- **Zoom and pan on large maps.** On maps over 128 tiles across or high, use the wheel, pinch or the controller
  shoulder buttons to zoom the Enhanced minimap in 2D or 3D. Drag to look around. **Fit** shows the entire map
  and **Follow** tracks the camera. The Original radar follows the camera in a 128 × 128 window. Skirmish and
  lobby previews show dimensions, start flags and any restrictions before you play.
- **Map editor** (the owner). Open any map, paint sand, rock and dunes (the borders are put
  in for you), spice, cliff and border pieces or single tiles, place start positions, worm spots, spice blooms and, in
  missions, units and buildings per side; undo / redo, copy / paste of regions and symmetric painting (left-right,
  top-bottom, both, half turn) for fair maps. Check map lists errors and warnings with their place. Test plays the map
  at once (cheats available, saving off) and brings you back to the editor where you were. Maps are saved as your own
  copies under User maps in the user data folder (originals are never changed); up to 128 x 128 they are ordinary
  .MAP / .MIS / .ini files that also open in Dune 2000 and D2kEditor, and opening and saving a map unchanged gives the
  same bytes. A map that still has errors is saved as a draft. A copy of an original map is shared in a lobby only when
  at least 5 % of its cells were changed. Choose **Map editor** on the Enhanced main menu or open **Load mission →
  Community** in Original menus. Browse and search your maps, translate the description and jump from an issue to its
  location. Find playable **User maps** and **User missions** in Enhanced menus and share eligible maps in the lobby.
  See [the editor guide](docs/map-editor.md).
  Details: docs/map-editor.md.
- **Map editor: mission events** (owner, 2026-12-19: "where can I setup events for missions?"). A new Mission tab in
  the map editor shows a mission's events as readable rules, in the order they run ("When side 2 (Harkonnen) has no
  buildings left and no units left: the player wins the mission", "When the game time reaches 5:00: show the message
  ..."), and lets you add, change, reorder and delete them: reinforcements by carryall, units appearing, starport
  deliveries, messages (with their text in all 8 languages), win, lose, reveal the map, the mission timer, allegiance
  changes, berserk computer players, flags, credits, tech level and build rates, triggered by game time, repeating
  intervals, a side losing its buildings or units, a side having a unit or building, the player seeing a tile, credits,
  losses or flags (each with NOT). Places and areas are picked on the map and shown on it. Missions made with the
  community patch keep all their events: the ones the editor knows are shown as rules, the others as numbered rows you
  can still edit, and "units / buildings in an area" conditions are available in that format. Check map warns about
  events that refer to something missing, places outside the map, flags nothing turns on and a win that cannot happen;
  Test plays the mission. Saved missions open in Dune 2000 and D2kEditor (the community format needs the patched game),
  and an unchanged mission saves byte for byte. The event and condition facts come from D2kEditor (jkoncick) and the
  community patch (FunkyFr3sh and contributors). Details: docs/map-editor.md "Mission events".
- **Map editor: after the owner's first test** (owner, 2026-12-19). All the editor's text (palette names, the check
  list, buttons, dialogs) follows the UI scale and the screen's density like the rest of the Enhanced UI, and long lines
  wrap. **New map** offers sizes from 32 to 1024 per side (presets 64, 96, 128, 255, 512, 1024, within what the device
  plays) and the tileset; **Resize** changes an open map's size (keep it at a corner, an edge or the centre; cut off or
  add sand; one undo step). Maps larger than 128 x 128 can now be saved as user maps (they play in OpenD2K only).
  **Open** lists every map the game knows: your user maps, skirmish maps, the three original campaigns by house and
  mission, community campaigns and missions, and OpenD2K's own missions (the Emperor campaign), with a search and a
  preview; anything that is not your own opens as a copy and is never overwritten. **Share...** says whether the map can
  be shared (saved, no errors, and at least 5 % changed from an original map, with how much you changed) and exports
  the map's folder to a folder you choose; in a multiplayer lobby shareable user maps are sent automatically, sharing on
  opend2k.com comes later. **Generate** opens the map generator: style, size, players, layout, terrain and spice
  sliders, start kit, seed, new seed and the map code, with a preview; generating replaces the map as one undo step
  (it asks first when there are unsaved changes), and Check map adds the generator's playability check. **Copy and
  paste**: drag a rectangle with Select (M), Ctrl+C / Ctrl+X / Ctrl+V (Cmd on a Mac), the part follows the pointer,
  click places it, Esc drops it, R turns and F mirrors it; it works between maps. The new **Copies** tab keeps the
  last 20 copies as thumbnails, and any of them can be kept as a named **stamp** for all your maps (rename, delete;
  stamps of another tileset are marked and paste only on that tileset).
- **Map generator** (the owner). New maps from a size, a seed and a few
  sliders (rock, cliffs, dunes, rough ground, feature size, spice, thick spice, blooms, worm spots, players, start
  room), built only from your own tileset: plateaus with cliff lines and ramps, ridges, dune fields, outcrops, spice
  fields, blooms, worm spots and start positions that every player can reach, with room to build and spice nearby.
  Fair layouts (mirrored, turned, eight-way). The same seed and options give the same map on every computer; a short
  map code (`OD2K-...`) makes it again. Maps up to 128 x 128 can also load in the original game. Open it with **Generate** in
  the map editor (also `--generate-map` on the command line, docs/map-generator.md).
- **Start kits** (the owner). In Skirmish and the lobby, choose what every player starts with.
  MCV + army is the default. Outpost gives you a construction yard, wind trap and refinery. Base adds
  barracks and a light factory. Full base adds defences and the available production and support buildings
  for your house and tech level. Starting units sets army size separately for every kit. In the mission
  editor, choose a kit and click a start flag to place an editable base and army. Undo removes the whole set.
- **Experimental maps up to 1024 x 1024** (the owner). Maps larger than 255 x 255 run on whole-number
  coordinates and are labelled Experimental; the Modern AI plays them (the original base building with wide
  coordinates), carryalls and frigates fly in and out 40 cells from their drop point (fading in when they
  arrive and out as they fly off, owner 2026-12-18), ornithopter strikes enter about 40 cells from their target (the
  three craft apart) and leave there, the Death Hand comes down from 40 cells north of its target, saves and online games work.
  Original and Enhanced graphics (Enhanced draws the upscaled terrain there); the 3D graphics and missions stay at
  255 x 255 and below.
- **Larger maps: up to 255 x 255** (the owner). Maps larger than the original 128 x 128 play with the original
  game logic (stable, original AI and Modern AI); a carryall, frigate or reinforcement next to any edge arrives and
  leaves as on the original maps. The lobby tells you when another player's game cannot play the chosen map size. A
  map that is too large for this version, this device or the 3D graphics is refused with a message in your language.
  Original maps play exactly as before.
- **Fog of war** (Mihail, Discord, "dynamic fog" in PvP; snowgoos and strategyfun, YouTube co-op stream). Explored
  ground outside your current sight hides enemy units on the battlefield and minimap. You cannot click or
  target them. Enemy buildings there show what you saw last (one put
  up out of sight stays unseen, one destroyed out of sight stays until you look again). Your own and your allies'
  units are never hidden. A multiplayer lobby rule, on by default in versus and off in co-op; in single player and
  skirmish, Options -> Game rules -> "Fog of war" (off). Each player's fog is drawn on their own computer only, so it
  cannot desync a game. Off keeps the original shroud. With fog on, Original graphics use shaped edges.
  In Enhanced and 3D, the sandstorm setting leaves a thin drifting haze over explored ground and a tint
  on the detailed minimap (the owner). Enemy units and buildings fade in and out of sight over the same 0.3 seconds
  as the fog instead of popping; a unit that leaves your sight fades out where you last saw it (Enhanced and 3D;
  Original keeps the instant switch; asked by the owner). See [Fog of war](docs/fog-of-war.md).
- **Easier to read battlefield** (Enhanced and 3D; Options -> Graphics -> Interface; none of it in Graphics:
  Original). **Unit silhouettes** (Random Bystander and TAK02, Discord #suggestions): your units hidden behind a
  building show through it as a thin outline in your colour (off by default; Options, Graphics, also in the in-game
  options). **Bold selection** (CTLN7, Discord): thicker selection
  marks with a dark outline and outlined health bars. **Infantry halo** (Module, Discord): a soft ring in the house
  colour under every visible soldier, so small infantry stand out on dark ground. **Sandworm health bar** (MrChaser and
  strategyfun, YouTube co-op stream 2026-12-14; off by default): a worm's health with a mark at half, where a wandering
  worm gives up and dives. **Unit names** (DaveKing12345, GitHub #96): point at a unit to see its name, as with
  buildings. **Soft map edge** (Nixon, Discord): the map's outermost cells fade softly into darkness instead of ending
  at a hard line. All are on except the worm bar.
- **Model version: Latest / Previous (lighter)** (owner; the low-poly soldiers asked for by TAK02 and Nixon, Discord).
  Options -> Graphics picks the current OpenD2K models or the earlier ones that 0.0.7 replaced, from the new optional
  art pack *Previous models (lighter)* (Options -> Art pack, also in the Launcher; one-click updates): the soldiers of
  0.0.5 and the Reimagined light / heavy factories, repair pad and Atreides trike, quad, combat, missile and siege tank
  of 0.0.6 (the factories and tanks the Reimagined pack only got in 0.0.7 use the redesign pack's model again). For 3D
  Reimagined, 3D Classic and the Enhanced 2D live models; about 200 MB less memory in a base view. Without the pack the
  row says it is needed. It replaces the 0.0.7 test switch "Low-poly soldiers" (its setting carries over).
- **Shift-queued orders and target lines** (LongJohnNova, Discord #suggestions "Target lines and Shift-queued
  (chained) orders"; CTLN7, Discord; DaveKing12345, GitHub #97 "Add sequential orders"). With Modern controls, hold
  Shift while giving an order (right click, A + click, the minimap): it is added to the end of each selected unit's
  order list (move, attack a unit or building, attack-move, attack the ground, dock at a refinery, go to a repair pad),
  and the units carry the orders out one after another. An order without Shift clears the list. In Enhanced and 3D,
  target lines show where the selected units are going: green for a move, red for an attack, orange for an
  attack-move, with a marker at each waypoint; they stay while Shift is held or a unit has queued orders, and show
  for a moment after every order. Options -> Controls: "Shift queues orders" and "Target lines" (both on). Original
  controls and Graphics: Original are unchanged. Lists are saved and work in multiplayer and replays.
- **Game rule "Build speed"** (DaveKing12345, GitHub #86): Original / 1.5x / 2x / 3x production speed for buildings,
  upgrades and units, the same for every player (the computer players too); low power, several factories and the
  difficulty still work as in the original. Options -> Game rules (used by the skirmish) and the multiplayer lobby.
  Original is the default.
- **Game rule "Multiplayer-only units"** (DaveKing12345, GitHub #88): On (original) / Off. Off leaves the Thumper,
  Grenadier, Stealth Raider and multiplayer Sardaukar out of the skirmish and multiplayer build lists (the computer
  players too), for a skirmish closer to the campaign.
- **Game rule "Idle harvesters: Back to work"** (MrChaser and strategyfun, YouTube co-op stream 2026-12-14): a
  harvester that stands idle for about a minute (for example after you moved it somewhere) goes back to harvesting the
  nearest spice on its own, as after a delivery. Every player; Original keeps it waiting for orders.
- **Starport order limit "6 per starport"** (after Duke Falcon's request, Dune2k forum): 6 units for every starport
  you own. The first 6 land at the primary starport, the rest at your other starports, each load with its own frigate,
  all at the same time; a starport lost on the way sends its load to the primary one. The original 6 stays the default.
- **Game rule "Start positions: Shared"** (Pirate667, Discord #suggestions): several armies may begin on one start
  position. In the multiplayer lobby two players may pick the same start; every army without a picked start (in a
  skirmish all of them) begins on one random start, for a brawl from the first second. Original: one army per start.
- **Art pack updates download only what changed** (Luca, Discord #suggestions "Launcher updater"; MrChaser and strategyfun,
  YouTube co-op stream 2026-12-14). An installed art pack, 3D extra or AI voice set now fetches only its new
  and changed files (for example tens of MB instead of the whole 616 MB redesign pack), also when versions were
  skipped, and removes files the new version no longer has. Every file is checked before anything installed is
  touched; an interrupted update continues where it stopped. Without the new file list (an older release) or when
  most of the pack changed, the whole zip is downloaded as before.
- **OpenD2K Launcher** for Windows, macOS and Linux (MrChaser and strategyfun, YouTube co-op stream 2026-12-14;
  Discord #suggestions "Launcher updater"). A small program that shows the installed and the latest version with
  what's new, **Update** and **Play**. Update downloads the new version (only its changed files when possible) and
  the changed art pack files, checks every file and installs the new version beside the old one before switching to
  it, so a broken download never leaves a half-installed game; settings, saves and art packs are kept. Play starts the
  game, also offline. Windows asks once (unsigned); on macOS see the next entry. The game still runs on its own as before.
- **macOS: signed and notarised by Apple** (the owner). The game and the OpenD2K Launcher no longer need
  Privacy & Security -> Open Anyway on the first start: macOS only asks once whether to open an app from the internet.
- **Native stereo on Meta Quest** (rodion-dolin, GitHub PR #84). On Meta Horizon OS 2.7 or later (Meta VR OS
  SDK 207+) the headset composes the stereo picture itself in the ordinary app window: no immersive VR session, PC
  streaming or external viewer. There the Stereo setting is just Off / On; Eye separation and Convergence stay, Swap
  eyes is hidden (the system knows the eyes). If the headset cannot switch, the setting goes back and a notice says
  so; without the native composition it falls back to the usual side by side. Other devices are unchanged.
- **Co-op briefings** (MrChaser and strategyfun, YouTube co-op stream): a mission can carry a co-op note
  (`CoopBriefing=`) shown after its briefing in co-op, in the lobby and in the game menu's Mission briefing. E6V1 says
  that the Emperor's player at the main base should take the starport (its Sardaukar and frigates come only there), in
  all eight languages. Online co-op games of the Emperor campaign and community missions now have their briefing in
  the game menu too (it was empty).
- **[Unit veterancy](docs/veterancy.md)** is an optional rule for new games. Earn a stripe by destroying
  enemies worth three times the unit's cost. Each house has its own bonuses. Elite units recover to half
  health. Trained Imperial Sardaukar and palace drops start with one stripe in skirmish and multiplayer
  skirmish. Enable it under Game rules or in the lobby. Thanks to pouqya, morfidon (GitHub #51), Luca,
  X3M, TAK02, Tempgame and everyone who voted on Discord.
- **Full Options in both menu styles** (Ax! on Discord and the owner). The main menu and the pause
  menu now open the same four settings tabs. Back returns to the selected menu style. Under General,
  Menu style follows the graphics preset by default. Choose Enhanced there for the larger Skirmish
  setup with Original graphics. Music preview lets you listen to installed tracks from the main menu.
- **Group repairs** (the owner). With Modern controls, press T and drag a box around damaged buildings.
  Shift+B starts repairs on all damaged buildings. Shift+V sends damaged vehicles to a Repair Pad.
  A rally point helps vehicles leave the pad. Enable **Group repair buttons** in Options → Controls
  to add both actions beside the wrench in Enhanced and 3D. They also appear on the gamepad
  command ring when no units are selected. Left-click empty ground to put away the wrench
  or sell tool with Modern controls (CTLN7 on Discord).
- **Build estimates** in Enhanced 2D and 3D. A building card shows its power output or demand.
  Both building and unit cards estimate production time at current power, difficulty and game speed.
  Thanks to Nixon and TAK02 on Discord and DaveKing12345 in GitHub #95.
- **Seven game speeds** in the modern Options menu and multiplayer lobby (Nixon on Discord).
  Normal speed is 100%. Opening the lobby preserves the host's current speed.
- **Factory assembly** in Reimagined 3D. Watch a vehicle take shape inside a Light or Heavy
  Factory. The arms pause when you put the order on hold and take the vehicle apart when
  you cancel it. The doors fold clear for the finished vehicle. Only you and your allies
  can see what is being built.
- **Repair Pad** in Reimagined 3D. With the new model and Building life enabled, two arms work on
  the vehicle as it regains health. They fold away if credits run out. The lights and arms along the
  rim lower to make room for traffic. Repair costs and travel orders are unchanged.
- **Epic sandworm** (bladan83, GitHub #38). In Reimagined and 3D Classic with Modern effects, a giant sandworm
  erupts under a vehicle and lifts it high above the sand. Blue lightning travels along its back as the hull crumples
  in its jaws. The worm dives and leaves a cloud of drifting sand. Turn it off under Graphics → Custom → 3D.
  Vehicles tip into the mouth and keep their lights until the explosion. The attack still happens on the same
  game tick. The existing **Worms eat thumpers** rule determines whether a deployed thumper can be swallowed.
- **Devastator self-destruct** (strategyfun and MrChaser, YouTube co-op stream). With Modern effects in
  Enhanced 2D and both 3D views, the hull tears open in a flash. A shockwave kicks up sand, burning metal
  tumbles and bounces, and smoke rises from the crater. Each tank breaks apart differently. The countdown
  and damage are unchanged.
- **[Factory queues](docs/factory-queues.md)** (X3M on Discord and pouqya on YouTube). Choose Independent before a game
  to build at several factories or barracks at once. Each building works at normal speed. Shared
  remains the default. In desktop Enhanced 2D and 3D, **Production menu → Auto** shows a menu
  beside the selected producer with Independent queues. With Shared queues it keeps the ground
  clear for rally points. Choose On to use the menu with both. **Make primary** sets the default producer.
  In Original graphics, select a factory to see its orders in the right column. Saves from before this
  option use Shared. On desktop, hover a production card to see the shortcuts for your queue settings.
- **[Field orders](docs/enhanced-graphics.md#desktop-sidebar)** moves the build list to the selected
  building. Order units, place structures and shop at the Starport. Power icons appear under credits
  as abilities unlock. Hold the gamepad build ring and use the triggers to switch buildings while
  keeping your selection. Quick orders can show individual producers below the radar or credits.
  Click to repeat one order or right-click for the list. An amber Starport count shows reserved picks.
- **Columns** puts buildings beside units with separate scrolling (theholyark4443). When only one
  list has entries it fills the panel. Choose Full, Compact, Columns or Field orders in Graphics → Sidebar.
- **Extended production** queues buildings for placement in order (James-nb5fd and LongJohnNova).
  Right-click a building to clear its waiting copies. Ctrl-right-click or Cmd-right-click removes one.
  For a repeating unit mix, Alt-click or Ctrl-Shift-click once for each turn in the cycle (Slon).
- **[Detailed minimap](docs/enhanced-graphics.md#detailed-minimap)** shows terrain, building
  footprints and hits on units. Enhanced 2D and 3D start with this look. Switch back in
  Graphics → Minimap look. Thanks to MrChaser and strategyfun for the suggestion.
- **Compact sidebar** is an optional desktop layout for Enhanced 2D and 3D. It fits more build
  choices on screen, moves the power gauge beside the credits and leaves the map below short lists
  playable. Its warm translucent controls remember their own opacity. The main tabs fit three
  portraits per row when there is room. Open Options → Graphics during a game to try it.
- **Moving sand** (feedback from TAK02 on Discord). In Enhanced 2D with Modern effects and with Epic sandworm
  in 3D, a travelling worm pushes a ridge of sand ahead of it. Short blue sparks play over the crest as the banks
  settle behind it.
- **Two optional game rules for Slon** (Slon, Discord). The building rule became **Concrete: Original / Not needed**
  (see above). **Firing on the move: Original / On**: with
  On, vehicles with a turret keep driving while they shoot at a target in range, instead of firing only after
  stopping on a tile. Both are in Options, Game rules (skirmish uses them from there) and in the multiplayer and
  co-op lobby; Original stays the default in every preset. Multiplayer protocol 38, save version 29.

### Changed
- **Field orders is the new default in Enhanced and 3D** (the owner and Astra): Quick orders below the radar, the
  production menu on, special abilities below credits, the detailed minimap; independent factory queues stay
  optional and off. Original is unchanged and existing players keep their layout (Options, Interface, Sidebar).
- **Recall harvesters and retreat the army** (TAK02, Discord): Shift+H sends every harvester to its nearest working
  refinery, Shift+R sends all armed ground units back to your base. Modern key preset; both can be rebound in
  Options, Controls.
- **Waiting for a carryall** (CTLN7, Discord): a small up arrow beside the health bar of your unit that is waiting
  for a carryall, in Enhanced and 3D (Original keeps its own icon).
- **Ally transfers moved** (TAK02, Discord): the give units / send credits buttons now sit above the minimap, away from
  the production buttons, and only act when you release on the same button. J and Shift+J still work.
- **Game rules and Restart** (the owner): rule changes made in the options during a game now say "Changes apply when
  the next game starts (also Restart)" and mark the changed rows; Restart in single player and skirmish takes the rules
  from Options (before, it kept the first game's rules). Multiplayer and loaded saves keep their own rules.
- **Attack-move with Modern controls: right click** (Slon, Discord 2026-12-18). With Modern mouse controls the
  attack-move (A, then a click) is now given with a right click like every other Modern order (Shift + right click
  queues it; the minimap's right click too), and a left click cancels it. New option **Attack-move confirm: Right click
  / Left click** in Options -> Controls (Modern only) brings back the left click. Original controls, touch and gamepad
  are unchanged.
- **Modern AI no longer sells its own base** (Discord bug report; the owner 2026-12-18): a computer player that went
  berserk (no construction yard and no factory, or out of money with no refinery or harvester) sold its buildings one
  by one, and one short of power and money sold its top sell-priority building. With AI: Modern it keeps them (a
  berserk side still sends all its groups to hunt). AI: Original is unchanged.
- **Modern AI keeps attacking while it is winning** (the owner): a wave attacking a base fell back once it had lost 70 %
  of its units, even with nobody left to fight it, so a winning attack could suddenly turn home. Now it falls back only
  when the defenders around it (units and turrets) clearly outweigh what is left of it.
- **Clearer online room choice** (MrChaser and strategyfun, YouTube co-op stream: they looked for their Private game in
  the public list): when hosting online, Room now says **In the list** or **Code only** instead of Public / Private, in
  all languages.
- **Faster map scrolling** (Slon, CTLN7, Discord): Scroll speed (Options, Controls) now goes up to 150 instead of 40.
  Both menu styles now offer the full range under Options → Controls.
- **Infantry in Enhanced 2D and 3D** (strategyfun and MrChaser, YouTube co-op stream). The Engineer wears
  ivory coveralls with house-coloured trim. The Trooper carries the launcher on one shoulder. The Trooper,
  light infantry, Fremen and Sardaukar keep their feet planted as their upper bodies recoil and settle.
  The trail follows the animated model in 3D and Enhanced 2D with Smooth motion on. The new uniforms,
  poses and per-frame points in flat Enhanced 2D require the updated redesign pack.
- **More co-op pings** (MrChaser and strategyfun, YouTube co-op stream): mark 20-30 or more points at once; before
  there could be only one ping a second. Only extreme spam is held back (30 at once, then 20 a second). Multiplayer
  protocol 34.
- **Reimagined 3D factories** have eight new models. The five Heavy Factories have different
  roof lines, entrances and moving gates. Dust settles on ledges and around the loading bays.
- **[Tracked vehicles in Reimagined 3D](docs/3d-models.md#five-tracked-vehicles-reimagined-3d)**
  have moving wheels and tracks, worn paint and lights at dusk. Look for swept ivory shoulders
  on the Atreides Combat Tank, a heavy crest on the Harkonnen and a glass dome on the Ordos.
  The Siege Tank has a high rotating collar and the Missile Tank has two low housings.

### Fixed
- **Classic-looking artifacts on the battlefield** (Slon, Discord 2026-12-18). Two fixes:
  - With the Enhanced terrain (Designed or Faithful, 2D or 3D) and Effects: Classic, craters were the original 1998 crater
    pictures, whose own sand pixels showed as pixelated squares on the new ground. That terrain now always gets the
    craters made for it; the original tiles (Graphics: Original, Terrain Original / Upscaled, 3D Classic, the classic
    view) keep the original craters.
  - In Graphics: Original and in the classic view (Tab), the selection box was filled with a light tint that turned the
    black unexplored area inside it into a flat grey block with stepped edges. The box is now an outline only, as in the
    original game. Enhanced keeps its tinted box.
- **Enhanced 2D vehicles and factories keep their colours** (the owner). Visible models could turn solid black under
  normal map visibility while their lights stayed on. The map still hides unexplored units and buildings.
- **Production menu portraits** (the owner). The building menu keeps each portrait's proportions,
  including the two-column infantry view. The unit name, price and order count stay visible.
- **Heavy Factory cancellations** (the owner). The hoist keeps its turret until the gate closes. Reordering the same
  vehicle reuses the load. A different order swaps it behind the closed gate without slowing production.
- **Large maps in multiplayer** (the owner). A joining player's map limit now reaches the host even when the host can
  play larger maps. The lobby explains incompatible settings before either player starts.
- **The frame limit is kept after Alt+Tab or a minimize** (PKgamer425, GitHub #89): the FPS limit (and the VSync cap)
  could be lost until a restart after switching away from the game or minimizing it; the game then ran at the display's
  rate or uncapped.
- **3D: the sandstorm's edge no longer flickers along a plateau's lip** (owner). A thin dark seam ran along the border
  between the storm and explored high ground and jumped from pixel to pixel while the camera moved; the storm now meets
  the lip cleanly. Presentation only.
- **3D: no more black blotches under battle dust** (owner). The ground shadows of the dust that vehicles kick up piled
  up into large dark blots; they are now faint, short-lived and capped per area and in number, and cheaper to draw.
- **8-player skirmish: every player has their own colour** (Feda, Discord). The original has 6 player colours for its
  skirmish draws, so in a game with 7 or 8 players two pairs of computer players shared a colour. The 7th and 8th
  player now take grey and white (the two colours the original's draws skip, also offered in the lobbies for them).
  Games with up to 6 players get exactly the colours they had.
- **Carryall hovering over its drop point for ever** (mod8596, Discord). When nothing within 8 cells of a carryall's
  drop point is free (a crowded base on a small plateau), the original keeps descending, climbing and descending there
  for ever. With the rule "Delivery retries" on, it now looks up to 32 cells away for a free cell (delivered units and
  airlifted harvesters alike). Off keeps the original.
- **Enemy shadows next to the black shroud** (x3m_bark, Discord). In Enhanced, a unit standing on a fully shrouded cell
  cast its shadow onto the explored ground next to it, giving away where it was. Units and buildings under the black
  shroud now cast no shadow.
- **Windows build with Visual Studio** (MSVC): the OpenD2K Launcher's command-line program is now
  `opend2k-launcher-cli.exe` on Windows, so it no longer clashes with `OpenD2K-Launcher.exe` (Windows file names ignore
  case).
- **French, German and Spanish game CDs play in their own language** (willow3100, GitHub #101). A non-English
  retail CD has plain file names (its text, voices and fonts look like the English ones), so OpenD2K took it for English:
  its own menus stayed English, the language could not be chosen and the in-game sidebar used the English art. Now the
  data folder's language is recognised (the language its text file names, the one the original game also reads, plus
  that language's sidebar art next to the English one) and becomes the game language until you pick another: the CD's
  text and voices, its sidebar art, its cutscenes and OpenD2K's own menus in that language. Tested with the French CD
  v1.02; English data behaves as before.
- **Fullscreen keeps the mouse in the game** (sankasan, GitHub #91): with two monitors the pointer could leave a fullscreen
  game for the other screen (seen on Linux). In fullscreen the pointer now stays in the game while it has the focus,
  and Alt+Tab (or any other focus change) releases it. Windowed play is unchanged: confined only with Confine mouse.
- **VSync and the FPS limit come back after Alt+Tab or a resolution change** (PKgamer425, GitHub #89): when Windows
  rebuilt the game's display chain (Alt+Tab, a new resolution, a display change), VSync or the frame limit could stay
  off until a restart. The game now applies both again after those events.
- **"Box select harvesters: No" works with Original controls too** (zutmkr, GitHub #92): the option only applied to the
  Modern controls' box and the touch / gamepad box, so with Original controls a box still took the harvesters. Now it
  applies to every selection box; the default (Yes) keeps the 1998 box unchanged.
- **Copy log also brings the run that crashed** (Tempgame, Discord; GitHub #73): after a crash you start the game again to
  press Copy log, and the crashed run's log had just moved to opend2k.prev.log, so it was not copied. Now Copy log puts
  the previous run first, then this run (each shortened, your home folder still hidden). Copy log is also in Options,
  General, next to Change... for the game data folder.
- **Vehicles stay on the heavy factory ramp in 3D.** Buildings with a missing corner now sit on their
  own levelled ground, even next to a cliff or a higher building.
- **Enhanced production portraits** follow the player's colour in the sidebar and build ring. Art packs
  can give the Emperor's barracks and Sardaukar drop their own portraits. The eighth custom colour
  now has a separate cache entry from the next untinted picture.
- **Tank flashes in Reimagined 3D** stay attached as the vehicle turns and recoils. A shorter burst makes the
  starting point visible. The new Missile Tank alternates sides. Lights fade as the lens turns
  away from the camera. Thanks to r30413 on YouTube for the suggestion about muzzle flashes.
- **Attack-move answers attackers on the way** (Slon, Discord): attack-moving units could drive on to the point while
  an enemy that outranged them (a turret, rocket launchers) kept shooting, and fought only on arrival. A unit
  remembered just the first enemy that ever hit it, so after one earlier fight it never answered a new shooter. Now a
  unit hit in the last moment turns on whoever can reach it (within the usual chase distance) and then goes on.
- **The data page scrolls on short screens** (Tempgame, Discord): on a wide phone (2400x1080) the last rows of the data
  page, Copy log and Back, were below the screen and could not be reached. The page now scrolls when it is taller
  than the window (finger, wheel or scroll bar).
- **Continue goes back to the lobby after an online match** (MrChaser and strategyfun, YouTube co-op stream; the owner):
  on the result page Continue (and Enter, the gamepad's A, Esc) left the room, and the host leaving closed it for
  everybody. Now Continue takes everyone back to the room's lobby (after a won co-op campaign mission it says **Next
  mission**, with that mission chosen); leaving is the separate **Leave the room** button. Translated in all languages.
- **E6V1 in co-op: the partner capturing the starport no longer loses the mission** (MrChaser and strategyfun, YouTube
  co-op stream): in co-op "Own base" the mission checks "building / unit exists" now count the partner's side as the
  main player's, as "base destroyed" already did. After the capture the mercenaries now also make peace with the partner (and stay at war with the Ordos), whoever took the port (found in testing by Astra). Single player is unchanged. Multiplayer protocol 35.
- **A Devastator told to self-destruct while driving no longer rolls back to its factory first** (PaulDreyer09, GitHub #93; MrChaser and
  strategyfun, same stream; Unit movement: Modern, the default in Enhanced and 3D): it blows up where it is. The MCV had
  the same bug in 0.0.4.
- **Mission briefing in online co-op** (the owner): the menu of a network game (Esc) had no Mission briefing button, so
  co-op players could not read the briefing again during the mission. It is now there, as in single player, for
  co-op campaign and custom missions (not skirmish or versus).

## 0.0.6 - 2026-12-13

### Added
- **Attack-move and rally points on phones and tablets** (foxtrot2novmbr, ModDB): the touch command bar had no way to use
  them. With your own armed units selected it now shows an **Attack-move** button (no need to turn on Options, Attack-move:
  that option is for the A key on a keyboard; in multiplayer the lobby's Attack-move rule still applies): tap it (it lights up), then tap the
  map, and the units attack-move there (an enemy under your finger is attacked); tap the button again, X or Menu to
  cancel. With exactly one factory selected (barracks, light / heavy factory, high-tech, WOR, starport) it shows **Rally
  point**: tap it, then tap the ground to set the rally point (a tap on the factory clears it), and **Clear rally** when
  the factory has one; the flag and dashed line show as on the computer. On the phone, the tablet and Graphics: Original
  (where the buttons wrap onto a second row if the screen is narrow). On a gamepad the command ring's Attack-move slice
  becomes **Rally point** when a factory is selected. Translated in all eight languages.
- **The host sends a multiplayer save in the lobby** (crc4430, GitHub #67): when the host resumes a saved multiplayer game
  and a joiner does not have that `.d2kmp`, the joiner gets "The host can send you this saved game" with **Get save from
  host** (or it starts by itself with "Send missing files automatically"), with the same progress bar as community maps.
  The joiner checks the file (size, checksum, and that it is exactly the host's save) before it goes into its own
  saves/mp folder under a safe name (at most 16 MB); joiners who already have the save get nothing. Works on LAN and
  through the online relay; no new protocol version. Translated in all eight languages.
- **First-run controls question** (Slon, Discord, 2026-12-10): a Modern-RTS player right-clicked to give orders in the default
  Original mouse scheme (right click deselects, right-drag pans the screen), lost his selection and found the game
  unplayable; Options, Controls, Mouse controls: Modern was there but not found. A new player is now asked once, after the
  welcome page, over the main menu (Original and Enhanced): *Classic (1998)* (left click gives orders, right click
  deselects) or *Modern RTS* (left click selects, right click gives orders), highlighted Classic with Graphics: Original,
  Modern otherwise; Esc takes the highlighted one. Mouse, keyboard and gamepad. The keys follow the scheme. Never asked of
  players with a settings.ini, of touch / TV devices, or after Mouse controls was set in Options (`controlsChosen`).
  `--menu-page first-controls`.
- **The Emperor barracks: the gate lion** (darthskarr8975, YouTube: every house's barracks shows its house animal; the
  owner approved round 4 on 2026-12-10; TAK02, Discord: more soot and small open flames on damaged buildings). A barracks
  owned by the Emperor is now a colossal lion of dusty gold lying on a marble plinth, with the soldiers' gate in its chest,
  a cloth in the house colour over its hips, braziers and sentinels at its paws and flags at the back - in Graphics 3D
  (Reimagined models pack) and Enhanced 2D (redesign pack). Below half health it is a broken building: a bite out of the
  mane, the ear gone, a crack across the face, blast holes with the inside showing, the tail broken, the cloth burnt, and
  the damage fires burn at those wounds (in Enhanced 2D too). Render only: the Emperor still builds the Harkonnen-style
  barracks, with the same cells, rules and sounds.
  In 3D the soldiers now walk out through the lion's open mouth (TAK02, Discord: soldiers walking out of the lion's mouth,
  as in the Psi-Corps barracks): tall infantry crouch under the arch and step down the paving with their feet on the
  ground (Smooth motion on). Render only.
  In Enhanced 2D the lion has new layered art with the roof, lintel and posts in front, and newly trained soldiers step
  out of the shade inside its mouth (Smooth unit motion on; render only). The Atreides, Ordos and Harkonnen barracks are
  unchanged.
- **Co-op awareness** (strategyfun and MrChaser, YouTube co-op stream; the owner): while your ally places a building you
  see a translucent outline of it in the ally's colour on the tiles under the ally's cursor, with the ally's name, red
  where it cannot be placed; it disappears when the ally places or cancels. **Pings**: Alt+click on the map or the
  minimap (or the radar), or press **V** at the cursor (rebindable), and your allies see a pulsing mark on the map and
  on the minimap with a short sound (at most about one per second). Your ally's view shows as a thin frame in the
  ally's colour on your minimap. All of it travels in a small separate network message outside the game's order
  stream, so it can never desync a game, and a lost message is simply replaced by the next; it works on LAN and through
  the online relay, and only allies receive it. New option **Show partner's cursor / pings / camera** (Options >
  Controls, on by default). Part of the kMpProtocol 30 update. Translated in all eight languages.
- **Transfers to allies** (strategyfun and MrChaser, YouTube co-op stream; the owner): in co-op "Own base" and "Play the
  ally", and in team games with allied human players, you can give your selected ground units to your ally (harvesters
  included; aircraft and the MCV not for now) and send credits. Press **J**, the **GIVE** button under the command
  buttons (Enhanced), or hold **Alt** and drag from your selected units onto the ally's unit or building. The units change
  owner and colour at once, keep their health and spice load, and your ally hears "Reinforcements have arrived" and sees
  a notice. **Shift+J** sends 1000 credits; the **500 / 1k / 5k** buttons send those amounts (taken from your cash
  first, then your spice; refused with a message when you have less). With several allies, pressing J again within a
  moment picks the next one (the name shows). Never to enemies or computer players. New lobby rule **Transfers to
  allies: Off / Units / Units + credits** (Units + credits in co-op, Off in versus by default; `--mp-rules
  transfers=off|units|all`); both keys can be rebound (Options > Controls > Key bindings). The transfers are ordinary
  lockstep orders, so every player sees the same game and saves keep them. New network protocol (kMpProtocol 30): every
  player needs this version. Translated in all eight languages.
- **The Emperor in skirmish and multiplayer** (the owner; X3M, Discord): the skirmish and multiplayer lobbies offer a
  fourth house, "Emperor (OpenD2K)", for you and for the computer players. The Emperor plays the Harkonnen-style base with
  the Imperial heavy factory, the Imperial palace and the Sardaukar, and you hear the Emperor's unit voices over the radio.
  The computer players build and attack with it like with the other houses. Graphics: Original's SKIRMISH page keeps the
  three original houses. The remembered lobby settings keep the Emperor. New network protocol (kMpProtocol 29): every
  player needs this version. Translated in all eight languages. The Emperor cannot build the Harkonnen palace (no Death Hand; the
  owner): its palace is the Imperial one (kMpProtocol 31). **Sardaukar drop**: the Imperial palace's power, like the
  Fremen of the Atreides palace: when it is charged, click it on the sidebar, pick a spot on the map and a carryall brings
  5 Sardaukar there. The computer Emperor uses it too. **Guild favour**: the Emperor's starport is 25 % cheaper and the
  frigate arrives 30 % sooner. **Imperial tribute**: an Imperial palace brings a steady 350 credits a minute (at the
  default game speed). Skirmish and multiplayer only; translated in all eight languages.
- **The lobby remembers the host's settings, and "Back to lobby" after a match** (strategyfun and MrChaser, YouTube co-op
  stream; the owner). A hosted room (LAN or online) now starts from the host's last lobby of that mode: versus, co-op
  skirmish and co-op mission each remember the map or mission, starting credits, tech level, units, worms, crates, the
  difficulty, every game rule, game speed, the pause rules, Sync day/night, a leaver's side, the co-op mode and mission
  rules, "Send missing files automatically" and the computer players with their house, colour, team and difficulty
  (settings.ini `mpLobbyVersus` / `mpLobbyCoop` / `mpLobbyMission`; unknown or damaged values fall back to the defaults).
  A new **Reset to defaults** button in the host's lobby puts every value and rule back to what the current graphics
  preset gives. At the end of a multiplayer or co-op match the result page offers **Back to lobby** next to Continue:
  whoever picks it returns to the same room with the same players and settings (each player keeps house, colour, team and
  start position, nobody is ready), the host can change settings or press Start for a rematch, players who leave free
  their slot, and an online room is listed and joinable again. After a won co-op mission the campaign's next mission is
  already chosen, so going on is one click. The lobby also shows the AI rule (Original / Modern) to everybody in its
  subtitle and next to the AI difficulty. New network protocol (kMpProtocol 28): every player needs 0.0.6. The online room
  servers get a small update for the statistics (they keep working with 0.0.6 before it). Translated in all eight
  languages.
- **Menu music on the mission screens** (TAK02, Discord): in the Enhanced front end the main-menu theme (options.aud) now goes
  on, without a restart, through the campaign house/territory/briefing pages, mission lists, custom missions, community
  campaigns, the skirmish, multiplayer and co-op lobbies and Options, instead of silence. The score page keeps score.aud and
  the mission's track still takes over when it starts. Graphics: Original keeps the original's silent pages.
- **Next music track** (the owner): the key M (or the keyboard's media next-track key), rebindable as "Next music track"
  in Options, Controls, Key bindings, and a "Next track" button in the in-game options (Enhanced: next to Music volume;
  Graphics: Original: the options page's Music button) skip to another track, picked as when a track ends (the house's
  list, never the same one twice in a row). A small "Music: name" note shows for three seconds. Nothing happens with the
  music volume at 0 or without music files. Translated in all eight languages.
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
- **Last enemy units: Original / Ignore harvesters** (game rule; strategyfun and MrChaser, YouTube co-op stream; the owner): a mission no longer drags on
  because the enemy's last harvester is hiding somewhere. With Ignore harvesters, a computer player with no buildings
  left is defeated even while unarmed vehicles (harvesters and the like) remain; armed units, infantry and the MCV still
  keep it in the game. Your own side (and every human side in co-op and multiplayer) keeps the original counting, so a
  lone harvester of yours never loses the game. Original in the Original preset, Ignore harvesters in Enhanced / 3D;
  Options -> Game rules, the skirmish lobby and a multiplayer / co-op lobby rule (protocol 25). Save version 22 (older
  saves load; a game with the rule off saves as before).
- **Worms eat thumpers: Original / On** (game rule; X3M, Discord): in the original a sandworm goes to a deployed
  thumper and stays there, but never eats it (worms only eat vehicles). With On, a worm that reaches a working thumper
  waits about 3 seconds next to it (60 game ticks), then swallows it like a vehicle: the WORMATTACK warning for the
  owner, the thumper counts as lost, and the worm digests and goes on as usual. Original in the Original preset, On in
  Enhanced / 3D; Options -> Game rules, the skirmish lobby and a multiplayer / co-op lobby rule (protocol 26,
  `--mp-rules worms-eat-thumpers`). Save version 23 (older saves load; a game with the rule off saves as before).
- **Co-op enemy strength: Normal / Co-op / Hard co-op** (co-op lobby rule; the owner, after strategyfun and MrChaser's
  co-op stream, where two players in Shared base steamrolled Emperor missions 1 to 5): until now only Own base made
  the computer enemies stronger. With Co-op (the default in co-op games) every co-op mode scales them: Own base keeps
  its values (credits x1.5, units built 1.5x as often, attack strength +25 %), Shared base, Play the ally and co-op
  skirmish get a lighter version (credits x1.25, build rate intervals a quarter shorter, attack strength +15 %). On
  top of that, in co-op missions the enemy's scripted reinforcements and unit spawns bring about 1.5x the units
  (rounded up per unit type), and the computer sides' starting units are about 1.5x: the copies stand on free cells
  next to the originals, placed in a fixed order without any random draw. Hard co-op: credits x1.75, build rate
  intervals halved, attack strength +30 %, starting units and waves x2. Normal = the scaling before this rule (only Own
  base). The lobby row shows only in co-op lobbies, and the rules summary the guests see says "Enemy strength: Co-op
  (scaled)"; Options -> Game rules "Co-op enemy strength" sets the host's default. Versus and single player are never
  changed. Protocol 27, `--mp-rules enemy-strength=normal|coop|hard`.
- **Free harvester when none left: Original / On** (game rule; Module and TAK02, Discord): a side that still owns a
  refinery but has lost every harvester, with none on its way, gets one by carryall to its refinery about 20 seconds
  later (400 game ticks), just like a new refinery's free harvester. It counts for every side, players and computer
  players alike. A mission that replaces the harvester with its own script is left to the script, and there is never a
  second one while one is on its way; in co-op it replaces the partner's harvester replacement. Original in the
  Original preset (only a new refinery brings a free harvester), On in Enhanced / 3D; Options -> Game rules, the
  skirmish lobby and a multiplayer / co-op lobby rule (protocol 27, `--mp-rules free-harvester`). Save version 24
  (older saves load; a game with the rule off saves as before).
- **Show last enemies** (strategyfun and MrChaser, YouTube co-op stream; the owner): when a computer player has no buildings and at most 5 ground units left
  (harvesters included), they pulse on the minimap (the Original radar too) and a marker at the screen edge points
  toward each group of them, with the group's size; on screen they get a pulsing ring. Only after that computer player
  has lost buildings (a mission whose enemy never had a base, like the first Atreides mission, never shows it), and
  never for human opponents. Optional: Options -> Controls, off by default (it can give a mission away).
  settings.ini `showLastEnemies`.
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
  Missions that check for one of your house's buildings or units (O6V1's starport, A5V1's captured barracks) check
  the traded house's version, so they no longer fail or win at once (every campaign mission is tested with each
  house). Single player only; the mission's own house is unchanged and bit-exact. `--your-house atreides|harkonnen|ordos`.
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
- **Send to another device** (owner idea 2026-12-06): the other half of Receive files over Wi-Fi. Data page -> Send to
  another device (phones, tablets and computers; not on a TV): point the camera at the QR code the receiving OpenD2K
  shows (a TV, tablet or computer on its Receive files over Wi-Fi page), or type the address shown there, check what to
  send (game data folder, cutscenes, saved games, with their sizes) and Send. The already unpacked game data goes
  straight to the other device, which uses it at once, so it needs no installer; cutscenes go to its cutscene folder and
  saves into its free slots (never over a save). Progress, Cancel and the result (with any refused file) show on the
  phone, the progress also on the TV. Only addresses of the local network with the receive page's one-time code are
  ever contacted, and the other side must answer as OpenD2K first. Phones and tablets open the camera with the page,
  computers only on "Use camera"; the system asks for camera access once (iOS / macOS camera text, Android camera
  permission). QR codes are read with quirc (ISC). Translated in all eight languages. docs/wifi-receive.md.
- **Stereo 3D (VR)** (architecture and port base by rodion-dolin, GitHub #75 / #76; requested by PKgamer425, GitHub #31 /
  discussion #26; rodion-dolin, discussion #26; JinXter, Discord). Options -> Graphics -> Display (and the pause menu's
  Graphics tab): **Stereo** Off / Side by side (full / half / true aspect) / Top-bottom (full / half), Eye separation,
  Convergence and Swap eyes. Stereo is a display format of the whole app: menus, movies and the 2D views show flat in
  both eyes, so the headset or TV can stay in its 3D mode; the 3D battlefield is rendered once per eye (real geometric
  stereo) from one shared frame preparation (shadows, particles, wrecks, lights, storm and the model list are prepared
  once, each eye only draws), with eye-aware ambient occlusion, sandstorm and markers (order markers, placement,
  pings, rally points drawn at their depth in each eye). Mouse and touch work from either eye's picture; Eye separation
  and Convergence can be adjusted live on the battlefield. Eye separation now goes up to 400 % and replaces the first
  test build's World scale (saved settings are converted). docs/3d-mode.md "Stereo (side by side / top-bottom)".
- **Confine mouse** (rodion-dolin, GitHub #75 review): Options -> Controls; keeps the pointer inside the game window,
  and with stereo inside one eye's picture so it cannot jump to the other one (edge scrolling works at that picture's
  edges). Off by default.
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
- **The sandworm's blue lightning is back in the Modern effects** (the owner): the original's wormsign shows blue
  lightning over a travelling worm, and the Modern effects only drew a sand burst there. Each wormsign now crackles with
  a forked electrical discharge: a bright white-hot leader with branching forks, a return pulse and small contact sparks
  on the sand, with a blue glow that falls off over the ground and a cold blue light at night. Behind the worm the sand
  crest rolls into two banks that settle slowly, and the crest and wake now bend smoothly through the worm's turns
  instead of snapping to a new direction (Astra). Our own procedural drawing, in Enhanced and in 3D (on the terrain
  height), never over the shroud; Graphics: Original and Classic effects keep the earlier look. Render only.
- **Russian repack prompt** (owner 2026-12-10, a Russian player's video): when the game's own text is a non-original
  Russian translation (a repack that replaced the English Text.UIB), the main menu says so once, in Russian, and offers
  **Download and switch to Russian**: the Russian AI voices download with its progress, then the language Русский
  (OpenD2K's Russian text and voices). With the voices already installed it only switches. **Not now** closes it,
  **Don't show again** remembers it for that game folder. Works in Graphics: Original and Enhanced.
- **Unit ready announcement** (Slovnoslon, YouTube): new option in Options > Controls (and the in-game options),
  **Every unit** (the original, default) or **When the order is complete**. With the Extended production queue the
  second choice says "unit ready" only when the last unit of a factory's queue comes out, so a queued group of ten
  tanks is announced once instead of ten times (an infinite queue stays quiet). Speech only: the game itself is
  unchanged. settings.ini `unitReadySpeech=every|order`. Translated in all eight languages.
- **Double-click selects type with the Original controls** (Slovnoslon, YouTube): new option in Options > Controls
  (shown with the Original mouse controls, off by default so they stay exact). On: a double-click on one of your units
  also selects your other units of that type, like the Modern controls; the "Double-click selects" range applies and
  Shift + double-click takes the whole map. A double-click on the ground or an enemy keeps its original meaning.
  settings.ini `doubleClickOriginal=1`. Translated in all eight languages.
- **Copy log** (Tempgame, Discord: on Android 15 the app's folder, and with it opend2k.log, cannot be opened): the data
  page (Options > Game data folder) has a **Copy log** button on every platform. It puts the log on the clipboard, ready
  to paste into Discord or a GitHub issue: the first lines (version, device, settings) and the last 300 lines, with your
  home folder shown as "~" so your account name is not in it. The "GPU device lost" message on phones and TVs now points
  to it. Translated in all eight languages.

### Changed
- **Drag scrolling: Off** (Slovnoslon, YouTube): Options > Controls > Drag scrolling now has Grab / Push / **Off**. With Off the
  mouse buttons never move the map (the screen edges, the keys and the minimap still do), and a right-button press that
  moves a little while held still counts as a click (deselect with the Original controls, an order with Modern).
  Description translated in all languages.
- **3D infantry movement and new infantry models** (khaiphamba5991 and MrChaser, YouTube). With Smooth motion on, soldiers take steps to
  match the ground they cover. They plant a foot to turn, bend their knees on slopes, and break into a run at
  higher speeds. They also lower themselves to the ground and crawl on alternating knees. The existing pack works
  as-is. With the original rules, timing and sprite animation are unchanged.
  In Enhanced 2D with Smooth unit motion on, soldiers are now drawn live from the same 3D rigs at a fixed angle, so
  they walk, turn, settle and cast shadows as smoothly as in 3D, while the map stays 2D. Without a GPU renderer, or
  with Smooth unit motion off, the pack's frames are used as before. Render only: no rules, saves or multiplayer change.
- **Infantry turns** (optional trial). In Enhanced and 3D, select **On the move** under Options → Game rules
  before starting a game. Soldiers take short steps as they turn to follow their route. The default is
  **Original**. This affects movement timing, so saved games remember the rule and the multiplayer host
  chooses it for everyone. It works with the existing models and sprites.
- **Field gear** (art trial). The eight infantry generators can also build new field uniforms for a separate
  3D and Enhanced pack. The current pack and the movement rule work independently of this trial.
- **AI: Modern is the default in the Enhanced and 3D presets** (the owner, after strategyfun and MrChaser's co-op
  stream, where few enemy attacks came in Emperor missions 1 to 5): new games there start with the computer players
  gathering their armies and attacking in massed waves. The Original preset keeps the original AI and Custom keeps your
  choice; a settings file from before moves to Modern once in Enhanced / 3D. A co-op or multiplayer host's lobby starts
  from it too, and the rules summary the guests see shows "AI: Original / Modern". Before switching, every campaign
  mission (original, community and Emperor) ran headless with both AIs, and AI-only skirmishes on four maps: no crash,
  no stuck game. The sweep found one problem, now fixed: in missions whose base guard is complete with 2 or 3 units
  (Emperor 4 and 5 among them), the Modern army never formed and no wave left.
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
- **The in-game OPTIONS button (Enhanced / 3D) moved out of the way** (sebastiannowak8443, YouTube): it sat on the
  battlefield's top-left corner, where clicks and selection boxes aimed at units opened the pause menu by accident. It
  now sits in the top-right group next to the power and credits readouts, and it opens when the mouse button is
  released over it (a press that slides off does nothing). Esc still opens the menu. Graphics: Original keeps the
  original OPTIONS button in its place.
- **A clearer message when 3D cannot start on Windows** (sebastiannowak8443, YouTube, Windows 7): instead of only "3D is
  not available on this GPU", the game now says that 3D needs Vulkan or Direct3D 12 and, for Windows 7 / 8.1 (which
  have no Direct3D 12), to update the graphics driver and choose Options > Graphics > Graphics API: Vulkan; with Graphics
  API: Direct3D 11 it says to pick Vulkan or Auto and restart. The README's Windows section explains the same, plus the
  Windows 7 update KB3140245 (TLS 1.2) that the in-game art pack download needs. Translated in all eight languages.

### Fixed
- **Co-op / multiplayer desync between Mac and Windows** (the owner's co-op test): a shot at a spot far off the map
  (for example after a player's side was defeated) overflowed the bullet setup's math, which compilers handle
  differently, so a Mac and a Windows player could end up with a different bullet and the game stopped with DESYNC. The
  math now wraps like the original game's. Multiplayer protocol 33.
- Switching graphics during a match no longer briefly draws a second copy of a building's front, or an undamaged layer
  over a damaged building, while Enhanced art loads.
- **Security hardening** (Demian Rootring, private report): a multiplayer host or player, or a crafted file, can no
  longer make the game read files outside its folders or corrupt memory. Map, mission and campaign names from the lobby
  and the file transfer must be plain file names; Templates.bin, save games, replays and multiplayer saves, mission
  scripts and 3D models in art packs are checked before use (a bad file is refused); invalid build orders are ignored;
  art-pack links must be web addresses; the room server limits how many addresses it tracks. Thanks Demian for
  reporting it privately.
- Options: hovering a choice's arrows or value (or a slider's track, a toggle's switch) no longer shows the description popover over the value being chosen; it appears over the label and the (i) mark only (streamer report).
- Art pack list: the titles of the extras (Russian / Ukrainian / Chinese / Dutch AI voices, 3D Reimagined models, Ground clutter) are translated in every language, also when the downloaded list carries an English title (matched by pack name).
- **Menus switching between English and your language** (TiberFCSL, ModDB): while the pictures of Options -> Graphics
  were being made, OpenD2K's own menu labels kept flipping between English and the chosen language (Spanish in the
  report). The preview pictures drew their own labels in English and left that language behind for the next menu
  frame. The menus now keep your language all the time, and the labels next to the pictures ("Your settings",
  "Rendering preview" and others) are now translated into French, German and Spanish too.
- **Graphics options pictures froze the menus** (TiberFCSL, ModDB): opening Options -> Graphics no longer renders
  pictures in the background for tabs and rows you have not pointed at (that alone stopped the menu for up to several
  seconds, longest for the 3D presets). The included pictures load without stopping the menu, a picture that has to be
  rendered on your computer first shows the closest included picture with "Rendering preview..." until it is ready,
  and the terrain textures for it are read ahead in the background.
- **Russian repacks showed garbled text** (owner 2026-12-10, a Russian player's video): some Russian repacks replace the
  game's English text file with a Russian one, and OpenD2K read it as English, so the original pages (the territory
  map, Load / Cancel and others) showed "Çàãðóçèòü" instead of "Загрузить". Such text is now recognised and shown as
  Russian with Cyrillic letters (the repack's own fonts when it has them) whatever language is selected, and as long as
  you never picked a language, OpenD2K's own menus switch to Russian too. A language you chose (English included) is kept.
- **Pixelated terrain when zoomed in** (sebastiannowak8443, YouTube): in Graphics: Enhanced on a PC without the GPU
  renderer the 3D mode needs (Windows 7 / 8.1, or Graphics API: Direct3D 11), and with Terrain: Upscaled everywhere, the
  ground showed its pixels as blocks when zooming in while units and buildings stayed sharp. The terrain is now smooth at
  every zoom, with no seams between the tiles. Graphics: Original and Terrain: Original tiles keep the exact original
  pixels.
- **Display scaling on high-density screens** (JacksonAllan, GitHub #7): **Render: Half** now works on Windows with
  display scaling (for example 2880 x 1800 at 200 %): the game draws at the desktop's scaled size (1440 x 900, each pixel
  a 2 x 2 block) instead of changing nothing, because Windows never gives a window the separate "high density" mode the
  setting relied on. **3D resolution: Auto** no longer halves a picture that is already halved: it never goes below half
  of the screen's real pixels, so with Resolution (fullscreen) 50 % the 3D view stays at 100 % of it instead of sinking
  to a blurry quarter of the screen over a few seconds (seen on Vulkan), and when stepping down does not make the frames
  faster (a present or vsync limit rather than the pixel count) it goes back up after three steps and waits instead of
  sinking to its floor. New option **3D upscale: Smooth / Sharp** (Options > Graphics > Quality, under 3D resolution;
  settings.ini `upscale3d`, `--upscale3d`): Sharp shows a 3D view at 50 % as crisp 2 x 2 pixel blocks instead of
  blending them (uneven scales such as 75 % stay smooth). The help texts of Render, Resolution (fullscreen) and 3D
  resolution now explain how the three stack. Translated in all eight languages.
- **Low power no longer makes the base flicker** (the owner): the lights and glowing windows stay steadily dimmed, and
  every 6 to 10 seconds each building's lights sag slowly for about a second and come back, like a brownout, at its own
  moment, instead of all flickering several times a second (Enhanced and 3D).
- **Emperor mission 5: a stronger Harkonnen camp in the north** (the owner, after strategyfun and MrChaser's co-op stream
  took it too easily): three rocket turrets and two gun turrets on its two open sides, a wall with a gate across the
  south-west slope, two more wind traps and three more tanks.
- **Emperor mission 5: the Baron's assault on a captured smugglers' den** (strategyfun and MrChaser, YouTube co-op
  stream): the Harkonnen carryall no longer lands its party inside the den on top of your units. It lands outside the walls
  at the foot of the western slope and storms the den from there, and a warning 45 seconds before gives time to man the
  west wall (all 8 languages).
- **3D: the Sardaukar stood taller than the other infantry** (players on strategyfun and MrChaser's co-op stream,
  YouTube): the model was enlarged 14 % as a whole (the others 4 to 7 %), so in 3D it read as a tall, slim figure.
  It is now as tall as the light infantry and broader and heavier instead (wider armour, heavy shoulder plates, a
  cuirass, hip plates, a lower helmet), as the original's broad Sardaukar sprite; rig, animations and colours unchanged.
- **Co-op lobby: no map preview for missions** (strategyfun and MrChaser, YouTube co-op stream): the lobby showed a
  wrong, older map for built-in campaign missions (it could not find their maps). Co-op missions now keep the map hidden
  until the mission starts, like the campaign; skirmish maps still show their preview.
- **Co-op: the building placement cursor** (strategyfun and MrChaser, YouTube co-op stream): when the partner placed
  the finished building first, your cursor kept its outline (the game already refused a second building, so nothing was
  duplicated); it now closes by itself, also when the partner cancels the building.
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
