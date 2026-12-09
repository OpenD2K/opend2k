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
Setup (`World(map, mis, ..., mySide, scriptSide)`, `World::setupPlayAs`, mission.cpp):
- The chosen side is the human player: its computer player is switched off (CAI +1 = 0).
- The mission's own side (`scriptSide()`, the .ini SideId) gets a computer player from its own
  .MIS AI block (every shipped .MIS stores a full parameter set for all 8 sides; only the
  "enabled" byte is 0 for the player), or the InitAI defaults when that block is empty. It is
  activated with the other computer players (ActivateAI, same RNG order).
- Houses, credits, tech levels, starting units, diplomacy, events, reinforcements, messages,
  timers: as the mission defines them. Map objects of the chosen side start Idle, those of the
  former player side Guard (the original's rule for non-player sides in single player).
- Difficulty (costs / build speed) applies to the human side, as for MySideID.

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
World: `scriptSide_` and `playAsHostiles_`; SaveMeta / GameStart: `playAsSide` (save version 6).
A loaded game recreates the World for the same start, then overwrites it.

## Tests
game_test `testPlayAs`: A9V1 played as the Sardaukar (side 3) — AI swapped, the Atreides AI
builds/moves within 6000 ticks, outcome remap and elimination rules, save/load round trip
identical; a normal start with scriptSide == mySide hashes equal to the plain constructor.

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
  when they run). Cheat reinforcements, starport purchases and production are not touched (they already use the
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
