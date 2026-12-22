# Play as any side (not original)

Start a campaign, custom or community mission playing a side other than the one it was written
for: the Emperor's Sardaukar in an Atreides mission, the Harkonnen defending against an Atreides
attack, the Fremen allied with the Atreides, ... Nothing changes unless the player picks a side.

## What Gruntmods does
Gruntmods 1.6.7 has no player-facing "play as" choice. "Play as" exists only for mission
authors: the map editor's "Play as" field writes `SideId=` into `Missions/<map>.ini`
([Basic]), and the MissionLauncher (.NET; strings `SideId`, `MySideID`, `spawn.ini`) copies it to
`spawn.ini` `[Settings] MySideID=` before it starts the game (seen: `Scenario=EO7V1`,
`MySideID=3` for a Sardaukar mission). The game then simply runs with that MySideID: the side
keeps whatever the .MIS AI block says (the editors write the AI block of the intended player with
the "enabled" byte 0) and the mission's events are written for that side. Playing the Emperor
in Gruntmods therefore means playing a community mission whose author chose SideId=3 (War of the
Landsraad – Sardaukar, already under Community here). The launcher's "house selection" tab only
picks a campaign. MissionLauncher-readme.txt and Dune2000MissionLauncherManual.pdf
(Documentation/) describe the same keys.

We keep that meaning (the human side = MySideID, `World::mySide()`) and add what the launcher
cannot do: pick the side at start, swap the computer player, and give the mission's win/lose
events a sensible meaning for the new side.

## Rules
When you choose another side at the start of a single-player mission, your side comes
under human control. The original player's side gets its own Modern AI commander. Other
computer players keep the selected AI setting. Choosing the intended player keeps the
normal campaign unchanged.

The commander uses the mission's starting force, tech level, diplomacy and scripts. It
can deploy its MCV, build a base from a lone yard, and send the starting troops out.
Where the authored computer settings already allow a full base, the commander keeps
them. Where building was disabled or restricted to replacing lost structures, it
prioritises power and a working refinery. It gets no extra units or revealed terrain.

| Difficulty | Starting credits | Unit order rate | Attack strength target |
| --- | ---: | ---: | ---: |
| Easy | ×1.25 | ×1.25 | +15% |
| Normal | ×1.5 | ×1.5 | +25% |
| Hard | ×1.75 | ×2 | +30% |

The rate controls how often the AI tries to order a unit. Factories still require money,
time, power and prerequisites. Attacks scale to the mission tech level. Starting cash
stays below any unmet credit objective. If an extended script computes the threshold
at run time the commander keeps the mission's opening balance. In the opening missions
it saves for the objective once it has enough storage and a working harvester.

Outcome (`World::missionOutcome`, `World::checkPlayAsEnd`):
1. Mission Win / Mission Fail events (vanilla 10/11, extended ET_WIN/ET_LOSE) are the mission's
   verdict for its own side. When the chosen side and the mission's side are enemies (diplomacy
   1 either way, at the time of the event) the verdict is inverted: the Atreides failing (base
   destroyed, time out, key unit lost) is a Sardaukar win; the Atreides winning (enemies
   destroyed, survived the timer, spice quota) is a loss. Allied or neutral to the mission's side
   (e.g. the Fremen in an Atreides mission): the same verdict.
2. Elimination, checked after the events every tick (like the skirmish rules): the human side
   loses when it has no buildings (walls excluded) and no ground units (gBuildingsExist /
   gUnitsExist), and wins when no side hostile to it (diplomacy 1 either way) has any — once at
   least one hostile side was seen with objects (`playAsHostiles_`), so a mission whose enemies
   only arrive later does not end at once. Neutral sides need not be destroyed.
3. First verdict wins (gWin / gLose never both), as in the original.

Side references remapped to the mission's side (`scriptSide()`):
- Spice Harvested condition (vanilla type 8 reads MySideID's credits).
- Extended events: the "my side" object/side filters, ET_GET_MY_SIDE_ID, the spice-harvested
  style conditions (everything that called the runner's `mySide()`).
- Not remapped: Tile Revealed (the shroud is the human side's; the original player's view does
  not exist) and Reveal Map (reveals for the human). The extended "Switch my side" event is
  ignored while playing as another side (the human keeps the chosen side).

UI follows the chosen side's house automatically (sidebar art, house colours, unit voices,
radar, shroud = MySideID). Mentat speech is silent for houses 3..7 exactly as the original's
PlayMentatSound 0x46f900 (only Atreides/Harkonnen/Ordos have mentat lines). The mission music
stays the mission's own track.

Progress: a mission played as another side does not advance the campaign or community progress
(won = false for the menus); the game returns to the mission list.

## Which sides are offered
`playAsOptions(dataDir, map)` (game_data.cpp): the mission's own side first, then every side that
starts with units or buildings in the map's special layer (`game::sideObjectCounts`, the same
decoding as buildScenario), the Sandworm house (7) excluded. A side that only arrives through
reinforcement events is not offered. Missions with one side show no choice. OpenD2K's own missions
(the `campaigns/` folder shipped with the app) show none either: they are written for one seat.

## UI
- Enhanced briefing page (campaign mission list, custom missions, community campaign missions):
  "Play as" choice between Back and Start mission, "Atreides - mission side", "Emperor",
  "Ordos (side 2)" when several sides share a house. Resets to the mission's side for every
  mission; nothing is saved in settings.
- Original pages: the custom / community pages (Maps & Missions tab, a community campaign's
  mission list) have an "As: <house>" button between Cancel and Start that cycles the sides.
  The original mission select page (54 campaign buttons) starts at once and has no choice.
- `--map A9V1.MAP --play-as 3` starts a mission straight away as that side.

## Saving
The save records the chosen side and the mission's side. The optional PLAY record
keeps the commander's army when the other AIs use the original behaviour. Older saves
keep their existing AI. Loading a game never adds a second bonus.

An extended mission with a changed house also saves the two houses in an optional HFLT
record. A save without the record continues to interpret extended filters as before.

## Tests

Run `D2K_TEST_PLAY_AS_ONLY=1 ./build/game_test` to check the three difficulty levels,
an empty AI block, cash objectives, the human side and save loading. With local game
data the checks also cover the first refinery and income on A1V1, the mission outcome
as the Sardaukar on A9V1 and an identical continuation after saving mid-mission.

## Your house (0.0.6)
Requested by Luca (Discord #suggestions "faction choice versions", 2026-12-06; TAK02 commented there). Play a
mission - or a whole campaign - with another of the three great houses. Not original; nothing changes unless the
player picks it, and no game file is written: everything is applied when the mission loads.

### Rules (`World(..., yourHouse)`, `World::setupYourHouse`, `game/your_house.*`)
- The human side (the mission's side, or the "Play as" side) gets the chosen house (Atreides / Harkonnen / Ordos).
- **Every other side that already has that house takes the human side's own house** (`swapHouses`): O6V1 (Ordos,
  side 2, against an Atreides side 0) played as the Atreides makes side 0 Ordos. Nobody else changes.
- Everything that follows the house follows automatically: build lists (Templates owner houses), the palace and its
  weapon, the starport list, sidebar art, announcer / mentat, unit voices, the colours of the pre-placed objects
  (campaign colour = house, `render/side_colour.hpp`).
- The house-only units and buildings the mission gives a side whose house changed become the matching ones of its
  new house: the map's pre-placed objects (spawn pass 2 places by group: `yourHouseUnitGroup` /
  `yourHouseBuildingGroup`), the vanilla Reinforcement / Starport Delivery / Unit Spawn events (their unit lists are
  rewritten once at the start), and the extended events' deliveries, Unit Spawn, Add Unit and Add Building (mapped
  when they run). The vanilla Building Exists / Unit Exists conditions of a changed side trade the two houses'
  versions (the player's house <-> the chosen one; other houses' types stay): O6V1 as the Harkonnen checks the
  Harkonnen starport the map now gives it, A5V1's "captured a Harkonnen barracks" becomes an Atreides one (game_test
  testYourHouseAllMissions: every campaign mission with each other house).
- Extended missions apply the same trade to literal unit and building IDs in existence checks,
  conditions, scripted deliveries and spawns, event filters and map tiles. This includes
  explicit extended-map objects and group-based placement. A unit group such as a trike can become its
  counterpart, a raider. A filter that examines an attacker looks at the attacker's side.
  IDs read from variables and numerical thresholds keep their live values. See
  [extended event filters](extended-events.md#4-object-filters-objectfilterstruct-24-bytes).
- Cheat reinforcements, starport purchases and production are not touched (they already use the
  side's own house).
- Only the three great houses are offered, and only for a side that is one of them: the Emperor / Fremen / smuggler
  ... sides have no full building set, sidebar art or announcer of their own, so they keep their house (Play as
  still lets you play such a side as it is).
- No RNG is drawn and the original order is kept: the mission's own house is bit-exact (the same world hash as the
  plain start; game_test).
- Progress: a mission played with another house counts like the mission itself (the same seat, the same events);
  "Play as" another side still does not.

### Counterparts (from bin/Templates.bin)
How a template is mapped for the new house `h` (`yourHouseUnitType` / `yourHouseBuildingType`):
1. `h` owns it (UnitTemplate / BuildingTemplate `ownerHouse` bit): unchanged (CARRYALL stays CARRYALL, not CARRYALL2).
2. Its group has a version owned by `h`: that version (`unitHouseVersion` - the three combat tanks, the house
   buildings).
3. Its group is in a role below: the first member of the role that `h` owns, then step 2.
4. Otherwise unchanged (no counterpart).

Roles (group names of Templates.bin; ownership read from the data, the 1.06 data gives):

| Role | Atreides | Harkonnen | Ordos |
|---|---|---|---|
| House tank | SONIC_TANK | DEVASTATOR | DEVIATOR |
| Light vehicle | TRIKE | TRIKE | RAIDER (STEALTH_RAIDER -> TRIKE for the others) |
| Palace infantry | FREMEN | (none: the Death Hand is a missile) | SABOTEUR |
| Palace (building) | ATREIDES_PALACE | HARKONNEN_PALACE | ORDOS_PALACE |
| High tech factory (building) | AT_HIGH_TECH_FACTORY | HIGH_TECH_FACTORY | HIGH_TECH_FACTORY |
| Outpost (building) | OUTPOST (for SP_OUTPOST) | SP_OUTPOST stays | SP_OUTPOST stays |

Without a counterpart (unchanged): MISSILE_TANK for the Ordos, GRENADIER (Atreides), SARDAUKAR / MP Sardaukar,
FREMEN and SABOTEUR for the Harkonnen, NSFREMEN, sandworm, frigate, Death Hand. Example: O6V1 as the Atreides - the
two Deviators of the reinforcements are Sonic Tanks, the player's Raider a Trike; the Atreides AI (now Ordos)
would get Raiders for any Trikes of its own. As the Harkonnen the Deviators would be Devastators.

### UI
- **A. Per mission.** Enhanced briefing page (campaign mission list, custom and community missions): "Your house" -
  "<house> (mission's house)" (default) and the other two great houses, between Back and Start mission; it follows
  the "Play as" side and resets for every mission. Graphics: Original's custom / community pages (Maps & Missions
  tab, a community campaign's mission list): a "House: <house>" button right of "As: <house>". Single player only
  (the multiplayer / co-op lobbies do not offer it). `--map O6V1.MAP --your-house atreides` (or 0..2) starts with it;
  `--simtest --map X --your-house h` runs the save round trip with it.
- **B. Whole campaign.** The campaign flow's house confirmation page (PLAY_<HOUSE>, "Do you want to play House X?")
  has a small text button "Play as: <house>" under Yes / No, drawn like them (no art), that cycles the three houses.
  The campaign's story stays the chosen campaign (its missions, briefings, movies and mentat); every mission is
  played with the chosen house, and the territory map and the score page show the two houses traded (your
  territories in your house's colours and pointers, the enemy that had your house in the campaign house's). Kept with
  the campaign: from mission to mission (`CampaignScreens::yourHouse_`, `GameStart::yourHouse`), in battle saves and in
  territory-map saves (`SaveMeta::yourHouse`). Picking a house on the house-selection page resets it.

### Saving
World: `houseSwapped_` (the sides whose house changed) in a marked tail written only when it is set; the houses
themselves are in `Side::house`. SaveMeta / GameStart: `yourHouse`. Save version 19; version 18 files load as
"the mission's houses".

### Tests
game_test `testYourHouse` (`D2K_TEST_HOUSE_ONLY=1`): the counterpart table and the swap rule on synthetic
templates; O6V1 as the Atreides (Atreides AI -> Ordos, Deviators -> Sonic Tanks in the events, no Raider / Deviator /
Saboteur left on the player's side, same unit count and credits as the plain start, the mission's own house hashes
equal to the plain start, save / load keeps the swap, round trip identical).

## The Emperor in skirmish (0.0.6)
Approved by the owner for 0.0.6; X3M (Discord) wanted to hear the Emperor voices in skirmish. Not original: the original's
skirmish draws one of the three great houses for every computer player and offers the player only those three.

- **Lobbies.** The house choice offers a fourth house, **Emperor (OpenD2K)**, for you and for every computer row: the
  Enhanced skirmish lobby ("Your house" and the Players table), the multiplayer / co-op skirmish lobby (human and
  computer rows). Random stays the original's draw of the three. Graphics: Original's SKIRMISH page keeps its three
  original house boxes (a fourth would change the original page): a remembered Emperor choice shows as "Emperor" with no
  box ticked until one of the three is picked there. `--map 2PLAY1.MAP --skirmish --skirmish-house 3` starts a skirmish as
  the Emperor from the command line.
  The Emperor uses the lion badge from the player table on the skirmish results page and on the inactive
  radar in skirmish and for a co-op partner with an Imperial base. For a visual check use
  `--skirmish-house 3 --menu-page skirmish-team --menu-screenshot players.bmp`, then repeat with
  `lobby` and with `skirmish-score --menu-style original`. The latter adds a fourth sample row.
- **What the Emperor builds** (the game's own Templates.bin, as the co-op "Own base" partner, docs/multiplayer.md section
  11): the Emperor's MCV deploys into the construction yard whose owner mask lists the Emperor with the Harkonnen (0x0a), so
  the base is the Harkonnen tree (Harkonnen buildings and units list house bit 3) with the **Imperial heavy factory** in
  place of the Harkonnen one and, in a skirmish / multiplayer game, the **Imperial palace** (stock tech level -1, read here
  as the palaces' tech 7; research centre + yard as in the data; no superweapon); the **Sardaukar** train at the barracks
  under it. **No Harkonnen palace / Death Hand** (owner 2026-12-10): its prerequisites would take the Emperor's yard, but
  `World::updateIcons` drops it for house 3 in a skirmish / multiplayer game (campaign missions keep the data's rule). No
  Devastator (it wants the Harkonnen heavy factory). The high-tech factory and the starport stay. Sardaukar in the data:
  `SARDAUKAR` (Emperor mask 0x08, tech 5) needs the barracks and an Imperial palace; the multiplayer-only `MP SARDAUKAR`
  (Harkonnen mask 0x02, tech 6, barracks + high-tech factory, 200 credits) shares its unit group, so in a skirmish /
  multiplayer game the Harkonnen train MP Sardaukar once they have a high-tech factory, and the Emperor trains its own
  Sardaukar (120 credits) from either row (high-tech factory or Imperial palace); the Atreides and the Ordos never. Starting units: TECHPOS's Harkonnen column in the Emperor's versions
  (`coopTechposColumn`). `World::updateIcons`: the Imperial palace rule is on for house 3 when `World::skirmish` (only
  OpenD2K's lobby gives a skirmish side house 3) or for the co-op partner; campaign missions keep the data's rule.
- **Sardaukar drop** (the Imperial palace's power; owner 2026-12-10; skirmish / multiplayer only, where the Imperial
  palace is buildable). Like the Fremen of the Atreides palace: a palace "unit" on the sidebar (the Sardaukar's icon,
  "Sardaukar drop"), picked automatically, free, charged by the palace (`kSardaukarDropBuildSpeed` 4: 5760 ticks at full
  power, 125 % of the Fremen's 4608, slower on low power; about 4 min 50 s at game speed 75). When it is ready, "Unit ready" plays; click
  it and pick a target cell (the air strike / Death Hand target mode: mouse, gamepad, touch; Original and Enhanced sidebars)
  and one carryall brings a squad of **5 Sardaukar** (`kSardaukarDropSquad`, fixed by the owner) from the nearest map edge
  to that cell, as a .MIS Reinforcement (`World::startReinforcement`), announced by "Reinforcements have arrived". The
  computer Emperor launches it when charged at a building or unit of the side it attacks (AI `doSpecialWeapons` slot 5,
  aimed like the air strike). How: Templates.bin has no such unit, so a skirmish / multiplayer `World` with an Emperor side
  appends one to its own copy of the templates (`World::addSardaukarDropTemplate`: the Sardaukar copied, its own unit
  group `SARDAUKAR_DROP`, behaviour `behaviour::kSardaukarDrop` 0xd0, prerequisite the Imperial palace, cost 0); only house
  3 in a skirmish gets it (`updateIcons`; a captured Imperial palace gives nobody else the drop). The charge is an ordinary
  unit-queue slot, so save games and the sync hash carry it with no new field (save version 25 only keeps older builds from
  loading such a save); the order is the palace weapon order (`Order::SpecialWeapon`, behaviour 0xd0). `kMpProtocol` 31.
  Balance (game_test `D2K_TEST_EMPEROR_SKIRMISH=50000 D2K_TEST_EMPEROR_PALACE=12000`, 5 seeds x 18 games: every computer
  player gets its house's palace at tick 12000, since the computer players never build one on their own): side 1 won /
  lost 18/12 (Atreides), 20/10 (Harkonnen), 22/13 (Ordos); the Emperor with the drop 19/12 (kill ratio 1.01; Harkonnen
  1.00), with a charge 5 times slower 9/19, with charge speed 7 (71 %) 26/12. So the Fremen's timing alone keeps it on
  par; with the two perks below the charge became 4 (see "Balance with the perks").
- **Guild favour** (owner 2026-12-10; skirmish / multiplayer Emperor only, `World::imperialPerks`): its starport prices are
  `kGuildDiscountPercent` 25 % lower (applied where the price is rolled, `updateStarport`, so the sidebars show the lower
  price and the computer Emperor's BuyUnitsFromStarport compares it with the cost as usual) and the frigate is due after
  `kGuildDeliveryPercent` 70 % of starportFrigateDelay (`World::starportDelay`; the "frigate arriving" countdown scales
  with it). The Enhanced tooltips of the starport and of its units say so.
- **Imperial tribute** (owner 2026-12-10; same scope): while the Emperor owns at least one Imperial palace it receives
  `kImperialTributeAmount` 70 credits every `kImperialTributePeriod` 240 ticks (350 a minute at game speed 75, half a
  harvester load of 700), paid as cash like a refund (no silo needed); a second palace adds nothing. Shown in the
  palace's Enhanced tooltip. Both perks keep no state of their own (prices and delivery times are saved as before; the
  tribute follows the game tick), so save games and the sync hash need nothing new.
- **Balance with the perks** (the sweep as above, 24 seeds x 18 games = 432 games per row; side 1 won / lost, kill ratio):
  the three houses Atreides 77/68 (0.98), Harkonnen 79/50 (1.04), Ordos 99/60 (1.04); the Emperor with the drop at the
  Fremen's speed and no perks (12 seeds) 46/29 against 42-54 / 25-37 for the houses in the same seeds; with both perks at
  the owner's starting values and drop speed 5 115/47 (too strong), speed 4 99/50 (1.01), speed 3 91/53 (1.04); the perks
  at 20 % / 75 % / 50 credits with speed 4 96/54. Chosen: the owner's perk values and speed 4: the Emperor level with the
  Ordos (the strongest house in the sweep), its kill ratio between the houses'. The computer players do not build palaces
  on their own (any house), so the sweep gives every computer player its palace at tick 12000; in a game without palaces
  the Emperor has only the Guild favour.
- **Voices.** As for every Emperor side (docs/emperor-campaign.md G7): the announcer is the Harkonnen advisor from the
  player's game data (H_), or the Emperor's own announcer (E_, campaigns/emperor/voice/<lang>) in a speech language the
  game data has no speech in (Ukrainian, Dutch); the units answer over the radio with OpenD2K's Emperor lines (E_ISEL /
  E_ICONF / E_VSEL / E_VCONF), the Sardaukar with its own replies. Chinese speech plays the English set (voice/zh-CN is off
  for 0.0.6); without the Emperor voice folder the units fall back to the Sardaukar's replies.
- **Computer players.** No AI change was needed: both AIs pick from the side's sidebar lists, so the Emperor AI builds
  the Harkonnen-style base with the Imperial heavy factory and trains its units. Balance check (game_test
  `D2K_TEST_EMPEROR_SKIRMISH=20000`, 2PLAY1 / 4PLAY1 / 4PLAY2, classic and Modern AI, Emperor against each house, 18 games
  of 20000 ticks; the same run with the Harkonnen in the Emperor's place as the baseline, `D2K_TEST_EMPEROR_SIDE1=1`): the
  Emperor built 994 units (its opponents 938) and destroyed the other base once, lost its own once; the Harkonnen baseline
  999 units (opponents 968), 2 bases destroyed, none lost. Per game the Emperor built 38 to 88 units and 9 to 16 buildings
  and killed enemy units in every game (6 to 46). In 20000 ticks at tech 7 no computer player (any house) reaches the palace on
  these maps, so the Sardaukar of an Emperor AI are its starting ones.
- **Multiplayer.** House 3 travels in the lobby rows and the game start as before (u8 / i32); `kMpProtocol` 29 so that an
  older version, which would read it differently, cannot join. The remembered lobby (settings.ini `mpLobby*`, the
  computer rows' `ai=` field) keeps house 3; any other unknown house reads as Random. Settings: `skirmishHouse` and the
  `skirmishAiSlots` houses accept 3.
- **Tests.** game_test `testSardaukarDrop` (`D2K_TEST_SARDROP_ONLY=1`: no template without an Emperor; offered to the
  Emperor with an Imperial palace, not to an Atreides side with one, not with the campaign rule; charges in 5760 ticks;
  save / load half way through gives the same game; launched at a tile, the 5 Sardaukar arrive there owned by the side; the
  computer Emperor launches it). `testImperialPerks`: the Emperor's starport prices within 75 % of the cost (another
  house's within the original range), the shorter frigate delay, the tribute (none without a palace, 700 credits in 2400
  ticks with one, the same with two), nothing under the campaign rule. The balance sweep takes `D2K_TEST_EMPEROR_PALACE=<tick>`, `D2K_TEST_EMPEROR_DIFF`,
  `D2K_TEST_EMPEROR_SEED` and prints the palace / drops / kills.
  game_test `testEmperorSkirmish` (`D2K_TEST_EMPSKIRMISH_ONLY=1`, data-backed: the start as the Emperor with
  an Emperor and an Atreides computer, every starting unit an Emperor type, the yard, the buildables with a full base,
  the Emperor computer side building and training in 6000 ticks, a plain start without house 3) and `testEmperorLobby`
  (lobby rows on the wire, MpStart and its encoding, the SkirmishSetup, the remembered computer rows).
