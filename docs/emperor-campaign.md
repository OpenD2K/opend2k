# Emperor campaign — design and state (Phase 7)

> **Owner decisions 2026-11-22:** story A "The Hidden Hand"; the 4 / 2 / 3 split (carryall / starport / palace);
> the Emperor button is always on the house-selection page, like the Mercenaries one (no setting); the advisor
> stays silent text for now (no voice until a generic AI set exists). Next: prototypes E2a and E5 (section 7).

> **Owner feedback on the prototypes (2026-11-22, authoritative - section 10 is the state after it):**
> (1) missions in the original manner: a small base or an MCV, build up, harvest, destroy the enemy; unusual
> missions are rare, come later and follow kinds the originals have (E2 is no longer a timed raid); the Emperor's
> flavour early on is Sardaukar by carryall; (2) **every Emperor mission runs on a NEW map that we author** - no
> `BaseMap=` in a shipped mission; (3) balance like the originals; E5's hold phase was too easy.
> Where sections 0-9 say "reuses an original map unmodified", "E1 commando" or "E2 timed raid", section 10 replaces them.
>
> **Owner note 2026-11-23:** E5's Harkonnen base is too small; make it a proper late-campaign base (more buildings, defences, a bigger army at the final assault), in line with H5V1. Paused here: the E4 / E5-edges pass was stopped half-way at the owner's request; its worktree is kept, not merged.
>
> **Owner play-test of E5 (2026-11-23):** (1) enemy carryall drops land right on our base - move them out to the approaches; (2) the Harkonnen attack too little apart from the carryall drops - more and regular ground attacks from their bases; (3) their bases are weak - heavy factories, more refineries / harvesters, a real late-campaign economy and army; (4) the north base sold its buildings when attacked, which never happens in the original. Cause (lead, from ai.cpp ~1700-1735, ported original code): when power demand exceeds output and the AI has under 400 credits and is not repairing a power plant, it sells a building (power consumers first). The E5 Harkonnen are too poor, so losing a wind trap triggers it; the rich H5V1 AI never hits it. Fix = the economy in (3) (credits, refineries, harvesters, spare wind traps), not a code change. (5) the Harkonnen bases also get a research centre so they can build missile tanks (check the prerequisite in the templates); (6) the Ordos side in E5 also gets heavy factories and defends its own base actively, but attacks rarely (defence-heavy AI settings, few attack groups).

> **Addressed 2026-11-26 (section 10.8):** E5 point (2) - the Harkonnen bases now march in turn, one march about every
> 3500 ticks from ~7:15 on, 4-8 tanks each and growing (before: 0-4 units; the cause was the AI's home guard and slow
> production, the pre-placed army stays home as in H5V1).

> **Owner play-test of E4 (2026-11-26):** "Mission 4 was a bit easy." Addressed in section 10.6: the probe found that
> the Harkonnen of E4 hardly ever marched (their regular attacks went out with no units - the default home guard
> soaked up every new unit - and the base was short of power, so it built slowly); both are fixed in the mission
> data, the base got a second refinery and rocket turrets, and the hunting drops moved off our nearest spice.
> E4 now sits between A4V1 and H4V1 / O4V1 in the probe (build pilot lost 6 of 6 at 26.6-33.0k, idle lost 6 of 6 at
> 17.1-17.8k; before: 5 of 6 at 37.9-43.0k and 3 of 6).

> **Owner requirements for E6-E9 (2026-11-26) - section 11 is the design made from them:** missions in the original
> manner (build up, harvest, destroy) with the occasional special mechanic of a kind the originals have; the
> "changing ally" stays and must be dramatic and fair - the ally who turns on us (E7) and the hired ally who quits
> when bloodied plus the palace kill that splits the enemy pact (E8); E9 is hard: the final stand against every House
> that is left, on a big map, with a full base and palace and all three reinforcement channels, then the
> counter-attack; every mission on a new map of our own, our own words, the advisor stays silent text; the difficulty
> rises from E5 to E9 inside the bands of the mission numbers. The E6-E9 sheets of 4.2 (written for reused maps) are
> superseded by section 11.

> **Addressed 2026-11-25 (section 10.5; the owner's play-test of E4 and E5 is next):**
> - *Too small Harkonnen base:* the map grew from 68x76 to 76x81 (the two Harkonnen plateaus widened, the rest moved
>   with them); the Harkonnen now hold 38 buildings (29 core + 9 turrets, band 5: core 18-29, turrets 6-12; H5V1: 35)
>   and start with 31 units worth 8720 (H5V1: 39 / 8200).
> - *(1) Drops onto our base:* the six hunting drops come down on the two approaches to the port's plateau - the sand
>   at the foot of the western slope (45,35) and the sand north of the open north-east side (69,17) - and hunt from
>   there, through the hosts' turrets.
> - *(2) Regular ground attacks:* both bases march on a rhythm (first attack 6000 / 5000, then every 4000 / 3500, 85 %
>   of their new units, a small home guard); the drops went from eight to six (9700 instead of 14770) so that the
>   marches carry the weight. With an idle player the Harkonnen lose 36-55 units by tick 30000, mostly against
>   the hosts (six seeds).
> - *(3) Real economy and army:* each base has a heavy factory, the camp a refinery and the base two, two
>   harvesters per refinery (pre-placed, then rebuilt by the AI's own rule), credits 6000 + 9000 = 15000 (band
>   median). They harvest about 1500 per 1000 ticks together; up to tick 30000 their purse never falls under 13000
>   and they never lose or sell a building in any of the 18 probe runs of 10.5.
> - *(4) Selling from poverty:* fixed by economy, as decided - every computer side has at least one spare wind
>   trap's worth of power (camp 1000 for 790, base 1400 for 1105, hosts 1000 for 725) and money; game_test asserts
>   the 200 spare. (`DontSell = 1` would also switch the rule off; not used.)
> - *(5) Research centre / missile tanks:* the stock template wants a research centre AND a heavy factory upgraded
>   once (missile tank: prerequisite 1 = heavy factory, owners A/H/E/F, 1 upgrade; prerequisite 2 = research centre;
>   tech 4). Both bases have both; extended event 41 `SetBuildingUpgrades` (group 15 = heavy factory, level 1) at tick 1
>   upgrades the factories; game_test asserts the missile tank on both sides' build lists.
> - *(6) Ordos:* a heavy factory, two more wind traps, a harvester; computer player with `GuardBase` (a home guard
>   that goes for whatever attacks a building), first attack 20000, then every 15000 with 30 % and one group at a
>   time, unit build rate 1700 (the band's slowest); no rebuilding.

> **Owner decision 2026-11-26 (E5 "The Smugglers' Den"), built - section 10.7:** the economy stays starport-only (no
> refinery or harvester for the player); a walled smugglers' den on the middle mesa (outpost = radar, repair pad, two
> turrets, guards) surrenders when its last guard dies (buildings to the player + a cash cache); at 9:00 the Baron's
> carryall buys it if it is still the smugglers'; at 4:00 the Guild sells exactly one engineer.

**Status 2026-11-25: E1-E5 are built on maps of our own (section 10); E4 was added and E5 reworked after the owner's

**Status 2026-11-26: E6-E9 are designed (section 11: story beats, briefings, maps, sides, scripts, balance targets),
E6 is built (11.3 "As built"), E7-E9 not yet.** **Status 2026-11-25: E1-E5 are built on maps of our own (section 10); E4 was added and E5 reworked after the owner's
play-test (10.5).** Status 2026-11-23: E1, E2, E3 and E5 are rebuilt on maps of our own (section 10); the four layouts were
redrawn in a second pass so that they read as designed, not generated (10.1 "Shapes", 10.2), and every mission was
probed again on its new map (10.4); the owner's play-test is next.** Before that - 2026-11-22: Phase 0 (groundwork) and Phase 1 (the prototypes E2a and E5) were built. What exists, how to use it and what the first measurements say: sections 8 and 9. The
design below is unchanged except where a line says *As built* or *Correction*. Working title: **The Hidden
Hand**.
Facts were measured from the owner's game data (Gruntmods 1.6.7: `Missions/*.MAP`, `_*.MIS`, `*.ini`,
`bin/Templates.bin`, `TILEDATA.BIN`, `ARMOUR.BIN`, `VARS.BIN`, `UI_DATA/campaign.uib`, `HouseSel.uil`) with
throw-away scripts and from our sources. No game text is quoted; story and briefings are our own words.

Conventions: a *tick* is a model tick. The mission clock shows 1500 ticks as one minute. At the owner's
GameSpeed 100 the game runs 60 ticks/s (1000 ticks ≈ 17 s); at the default 75 it runs 20 ticks/s
(private notes/timing.md). A *seat* is a side slot of a map whose pre-placed objects the player takes over.
`E1`..`E9` are the Emperor missions, `M1`..`M9` the original mission numbers.

## 0. The design in short

1. Nine missions (eleven maps: two territory choices), the Emperor = house 3, **stock Templates/VARS, no
   `[Vars]` overrides**. Everything special is mission script.
2. Sardaukar escalate the way the original itself uses them: by carryall (E1-E4), bought at the starport
   (E5-E6 and later), trained at the barracks under an Imperial palace plus scripted guard drops (E7-E9).
3. Every mission reuses an original map **unmodified** (read from the player's data), mission N on a map of
   original mission N, usually in the Emperor's own or the original player's seat — so map size, spice and
   enemy bases sit in the original balance band by construction.
4. No two missions share a set-up: commando, timed raid, protect, capped-tech capture, starport economy,
   capture-and-hold with a buyable third party, palace base with a turning ally, beachhead that grows, final.
5. Story: the Emperor keeps the three Houses fighting; secrecy forces small deniable teams, exposure forces
   the Guild bargain, open war brings the palace down to Arrakis.
6. Engine work is small and none of it is rules: a built-in mission folder with `BaseMap=`, the house-select
   button, a .MIS compiler, a balance probe; later the fourth campaign in the original territory-map flow.

## 1. Feasibility

### 1.1 The Emperor in the stock data

- **Index.** House 3 (COLOURS.BIN order Atreides, Harkonnen, Ordos, Emperor, Fremen, Smugglers, Mercenaries,
  Sandworm; mission .ini `SideId=3`). The originals put the Emperor on side 3 (A7V1, A9V1/2, H5V1, H7V1,
  O7V1, O8V1, O9V1; H9V1 uses sides 2+3, H9V2 3+6, O9V2 3+4). A side's house is a byte in the .MIS, and
  TILEDATA.BIN has an entry for every building and unit group on every side (also IMPERIAL_PALACE and
  SARDAUKAR), so any side slot of any map can be made Imperial without touching the map.
- **Playable today.** `--map A9V1.MAP --play-as 3` gives a purple Imperial base with a starport button and the
  Sardaukar icon on the unit strip (checked with a one-frame screenshot).
- **Build list** (the logic of `World::updateIcons`, production.cpp, replayed over Templates.bin for house 3):

| | Stock Templates.bin, house 3 |
|---|---|
| Own templates | IMPERIAL CONSTRUCTION YARD, IMPERIAL HEAVY FACTORY, IMPERIAL PALACE (6000 HP, power 50, no special behaviour), SARDAUKAR. Everything else is the Harkonnen-style version (owner mask Harkonnen + Emperor); the combat tank is the Harkonnen one |
| Buildable from an Imperial yard (tech) | concrete, wind trap, refinery, silo (0); barracks, light factory, outpost (1); wall (2); heavy factory, repair pad (3); research centre, medium turret (4); starport (5); large turret, large concrete (6) |
| Never buildable | high-tech factory and the Harkonnen-style palace (their second prerequisite is a construction yard whose owner mask is Harkonnen only; the Imperial yard's mask is Emperor only); the Imperial palace (TechLevelBuild −1, read as 255) |
| Units (tech) | light infantry (0), trike (1), trooper, quad (2), engineer, harvester, combat tank, MCV (3), missile tank (4), siege tank (5). Carryall only with a pre-placed high-tech factory. No Devastator, no air strike, no superweapon |
| Sardaukar (unit 4) | cost 120, tech 5, built at any barracks while the side owns a building of the IMPERIAL_PALACE group. 1000 HP (light infantry 600, trooper 700), trooper speed, the Fremen's weapon pair (125 bullet, range 80; 250 with the quad's warhead, range 112), explodes when killed. `AvailableInStarport` = 0. Unit 29 "MP SARDAUKAR" is multiplayer only |
| Starport | 8 slots, all taken: trike, quad, harvester, combat tank, MCV, missile tank, siege tank, carryall (`World::initStarport`). Stock VARS: each type +1 every 1500 ticks with a 25 % chance, at most 5; price = cost minus 1..25 %; frigate after 1500 ticks; at most 6 units per order |
| Stock quirk | the unit-icon test compares a prerequisite's owner mask with the *building template's* mask, not with the side's house. Whoever owns a Harkonnen-style palace (pre-placed or captured — palaces are capturable) gets the Death Hand at tech 7; an Atreides palace gives Fremen, an Ordos one the saboteur (read from the icon logic; not yet tried in play) |

### 1.2 Sardaukar in the original — all three channels already exist

| Channel | Used by the Emperor AI in | Expressed as |
|---|---|---|
| Carryall | A7V1 (no Imperial base at all: three drops at tick 10000, one with 4 Sardaukar), H7V1 (3 Sardaukar + vehicles on a 6500 period), A9, O9 | vanilla event 0 *Reinforcement*: side, drop tile, up to 25 unit types, deploy action (0 stay, 1 hunt), conditions. Ten running deliveries per side; the carryall enters at the nearest map edge and unloads one unit every 4 ticks. Event 18 *Unit Spawn* places units at once |
| Starport | H5V1 (Imperial starport post with 5 Sardaukar and a frigate every 8000), O8V1 (3 Sardaukar / 9000), O9V1 (6 / 5021), H9V1/2 | vanilla event 1 *Starport Delivery* (free; only while the side has a starport). Purchases are rule driven (1.1): stock and prices are in neither .MIS nor .ini. The extended format adds events 42 *Set Starport Stock*, 43 *Set Starport Cost*, 44 *Change Starport Unit* (slot 0..7 → unit type), conditions 22 / 24 (`mission_ext.cpp`) |
| Palace | Imperial palace pre-placed in O7V1, A9V1/2, H9V1/2, O9V1/2; the AI trains Sardaukar | map special value (TILEDATA) or extended event 24 *Add Building*; then stock production |

Mission .ini: `[Basic] SideId`, `Briefing`, `Music`; `[Text]` message overrides; `[Vars]` rule overrides (not
used). Tech level, credits, houses, diplomacy and the eight AI blocks are in the .MIS header.

### 1.3 Gaps

| # | Wanted | Missing | Smallest way | Stock rules intact? |
|---|---|---|---|---|
| G1 | Sardaukar bought at the starport | not a starport unit; all 8 slots are used | at tick ≥ 10: event 44 puts unit 4 into a slot (e.g. the carryall's), 43 "default cost" (otherwise the price is 0 until the next re-roll), 42 sets and refills the stock. All three are implemented and used by shipped community missions. Keep all eight slots filled (an empty one trips an original quirk in the pick code). To verify: infantry icon and tooltip on both starport pages (a frigate unloading infantry is original: H8V1) | yes — script only; the mission must use the extended .MIS format |
| G2 | The player's palace | cannot be built (1.1) | (a) pre-placed: nothing to add. (b) "the palace is landed" during a mission: event 24 at a fixed site. (c) on the sidebar: Templates change (tech −1 → 7) | (a), (b) yes; (c) no — rejected |
| G3 | Palace powers | the Imperial palace has none; house specials are template-locked | (a) scripted guard drop: Interval + Building Exists(palace) → Reinforcement of 3 Sardaukar — the Imperial counterpart of the Atreides palace's free Fremen, vanilla types only. (b) the stock quirk: capture a House palace, get its weapon. (c) a player-targeted Imperial power: new template + engine code | (a), (b) yes; (c) no — not planned |
| G4 | Income without a refinery (E5) | vanilla Set Cash only changes the starting value | the **extended** event 8 *Set Cash* with the operation "add" on an Interval ("Guild stipend"). *Correction:* the first draft named event 40 *Transfer Credits*; that one only moves credits between spice storage and cash (the total does not change) | yes |
| G5 | Our missions without writing into the game folder or committing original maps | missions are searched only in `<data>/maps` and `<data>/Missions` (`loadGameData`, `Catalog`) | (a) a second, read-only mission root shipped with the app (`campaigns/emperor/`); (b) .ini key `BaseMap=H5V1`: the .MAP comes unmodified from the player's data, .MIS and .ini are ours; (c) later an optional cell-edit overlay (`MapPatch=`) for derived maps | yes — loader only |
| G6 | Player starts with nothing on the map (E1-E3) | start camera; the side is entered in the defeat order at tick 1 (`World::setDeadOrder` — only a score-order record) | extended event 31 *Change Viewport* at tick 1; lose conditions guarded by a flag, as the originals do | yes |
| G7 | Advisor speech | `Session::mentatSpeech` is silent for houses above 2 (as the original); unit replies use a clamped house index; Sardaukar have their own lines | a platform-level voice set for house 3 (done: our generated announcer and unit replies in English and Russian, see the state table) | yes |
| G8 | Imperial UI art | radar logo falls back to Atreides; no Imperial region, score or briefing pictures in UI_GFX | our own logo; region pictures recoloured at load from one House's set; unit pictures rendered from DATA.R16 | yes |
| G9 | Fourth campaign in the original flow | see 1.5 | | yes |
| G10 | Authoring and checking | no .MIS writer, no balance probe | text spec → .MIS compiler (`tools/mission/`); `--balance-probe` (5.3) | — |

Not gaps (vanilla event / condition types do it): alliances and their changes, capture objectives (Building
Exists with a foreign building type), "this unit must live" (Unit Exists), clocks, trip-wires (Tile
Revealed), an ally who leaves after losses (Casualties), tech caps (per-side tech level).

**State of the gaps (2026-11-25)**

| # | State | Where |
|---|---|---|
| G1 | done, tested | events 44 / 43 / 42 at tick 10 (E5); game_test `testStarportSlotSwap` (synthetic: slot, price 0 without "default cost", cost with it, stock, purchase, frigate landing infantry, later re-roll) and `testEmperorCampaign` (E5 on H5V1: all eight slots filled, Sardaukar 120 / stock 3, two bought and landed, re-rolled price 90..119). Icon and tooltip checked on both starport pages (screenshots, section 9) |
| G2 | not started (a) needs nothing; (b) is for E8 | — |
| G3 | not started (E7) | — |
| G4 | done, tested (with the correction above) | E5's stipend; game_test `testStipendEvent`, `testEmperorCampaign` |
| G5 | (a) and (b) done, tested; (c) not started | `campaigns/`, `BaseMap=`: section 8.1; formats_test `testBuiltinMissionsSynthetic`, `testCampaignFolders` |
| G6 | done, tested | event 31 at tick 1 and a flag-guarded lose condition (E2a); game_test `testEmptySideStart`, `testEmperorCampaign` |
| G7 | done (owner decisions 2026-11-25 / 2026-11-26) | **Announcer:** OpenD2K's own 47 lines (every PlayMentatSound event: the plain status phrase each event has in the other houses, e.g. "Construction complete", "Unit ready", "Our base is under attack"), Yandex SpeechKit stock voice `john`, speed 1.2, pitch shift -25 ("crisp"); dry, band-limited 140 Hz-7 kHz, 2.5:1 compression, active RMS -15.2 dBFS like the game's announcer; 22050 Hz mono Westwood AUD (IMA ADPCM), 469 KB in `campaigns/emperor/voice/<EVENT>.AUD` (bundled with the campaigns). `SoundBank` appends them to the sample table as `E_<EVENT>` (after the game's entries); `Session::mentatPrefix` gives house 3 the `E_` prefix (silent when the folder is missing). **Changed 2026-11-27 (owner): the Emperor's announcer now uses the Harkonnen advisor (`H_`) from the player's own game data; the generated announcer files stay on disk for a later retry, the unit replies below still use OpenD2K's voices.** **Ukrainian (2026-12-06, owner):** the game data has no Ukrainian speech, so with Ukrainian speech (`SoundBank::emperorAnnouncer`) house 3 takes `E_` again from `voice/uk/` (an event without a file falls back to `H_`) and the Sardaukar answers with `E_ISELn` / `E_ICONFn` instead of its English `S_ALL_SAR_*` replies. Regenerate: `tools/voice/emperor_announcer.py --lang en|ru` + `emperor_announcer[_ru].tsv` (key from `~/.config/d2k/yandex_api_key` at run time). **Russian** (2026-11-26): when the speech language is Russian (Русский, Русский (AI), Русский (PS1)), `SoundBank` takes `campaigns/emperor/voice/ru/<EVENT>.AUD` first (a missing file stays English): the 47 announcer events in the project's Russian terms (voice `madirus`, 663 KB), the crew and the infantry replies (below). **Unit replies** (`Session::unitVoice`): the Sardaukar keeps its own select / order voices from the player's data (`S_ALL_SAR_REP*` / `S_ALL_SAR_CON*`); vehicles and aircraft answer "over the radio" with OpenD2K's crew lines `E_VSEL1-3` ("Crew ready." / "Awaiting orders." / "Your orders?") and `E_VCONF1-3` ("Acknowledged." / "As you command." / "For the Emperor."), variant gameTicks % 3 as the original; `john` speed 1.15 pitch -90 + a procedural radio framing (variant `john-gruff-radioA`, owner decision 2026-11-25), `campaigns/emperor/voice/VSEL*.AUD` / `VCONF*.AUD`; every other Emperor infantry type (`isInfantry`: light infantry, troopers, engineers...) answers with the infantry lines `E_ISEL1-3` ("Yes, sir?" / "Ready." / "Trooper reporting.") and `E_ICONF1-3` ("Moving." / "Yes, sir." / "Long live the Emperor!"), `john` speed 1.1 pitch +10 on the gated infantry radio (owner decision 2026-11-26); Russian: crew `zahar` («Экипаж готов.» / «Ждем приказа.» / «Ваш приказ?» / «Принято.» / «Так точно.» / «За Императора!»), infantry `anton` («Слушаю!» / «Готов.» / «Приказывайте!» / «Выполняю.» / «Есть!» / «Да здравствует Император!»). Regenerate with `tools/voice/emperor_unit_radio.py --set crew|infantry --lang en|ru` + `emperor_unit_radio[_ru].tsv` (docs/ai-voices.md); without those files they fall back to the Sardaukar's lines. **German / French / Spanish (2026-11-27):** SoundBank also takes `voice/de|fr|es/` for those speech languages (English fallback); lines in `emperor_unit_radio_{de,fr,es}.tsv`; generated with Piper (male CC0 voices thorsten-high / gilles-low / davefx-medium, docs/ai-voices.md; owner approved 2026-11-27), shipped in `voice/de|fr|es/`. Other houses unchanged. Checks: formats_test `testCampaignFolders` (voice/ and voice/ru/ hold only valid 22050 Hz AUDs, ru/ only names voice/ has); `D2K_SOUND_LOG=1 D2K_SELECT=infantry|vehicles d2k --map E1V1.MAP --select [--language ru-pc|ru-ai]` logs `E_ISEL1` / `E_VSEL1` from voice/ (voice/ru/ in Russian), `--map E5V1.MAP --select` logs `S_ALL_SAR_REP1` (Sardaukar); `--battle --save 9` also logs `E_GAMESAVED`, `E_UNITLOST`, `E_REINFORCE` |
| G8 | the territory map, pointer and score bars done (section 12: violet recolour at run time); the radar logo still falls back | section 12 |
| G9 | done 2026-12-06: the fourth campaign in the original flow (territory map in violet, briefing, battle, score, map) | section 12 |
| G10 | done in its first form | `tools/mission/mis_tool.py` (section 8.2), `d2k --balance-probe` (section 5.3) |

### 1.4 The button on the house-selection page

- **Today.** The Gruntmods data defines it: `HouseSel.uil` has `BUTTON RiseOfMercenaries` (440,37, 200×25,
  text key `TitleMerc`, art `but1_up/dn`, command `BackMenuAndJumpTo RiseOfMercs`) and `menus.uib` maps that
  name to `RiseOfMercs.uil`. Our code only intercepts the jump: `CampaignScreens::special()`
  (campaign_screens.cpp:233) turns `RISEOFMERCS` into `CampaignAction::CustomMissions`, which
  `Menu::pageCampaign` (menu.cpp:828) answers by opening Community → Maps & missions. The button is a
  Gruntmods addition; plain 1.06 data will not have it.
- **One page for both looks.** There is no separate Enhanced house-selection page: the Enhanced main menu's
  Campaign button and the Original flow both open the same `CampaignScreens` page drawn from `HouseSel.uil`
  (Original: integer scale; Enhanced: smooth fit).
- **Adding "Emperor" without editing game files.** Use the injection we already do on other original pages
  (`OriginalMenus::page()` clones Gruntmods' Survival button into our Community button; the SETTINGS rows):
  give `CampaignScreens` a page hook that returns an in-memory copy of HOUSESELECTION with one more BUTTON —
  cloned from `RiseOfMercenaries` when the data has it (same art, mirrored to the top left), otherwise built
  from the Cancel button's fields with the stock `but1` art — text "Emperor" (a key that is not in Text.UIB
  is shown as written; translated through `ui_text`), command `JumpToMenu D2K_EMPEROR`, handled in `special()`
  as a new `CampaignAction::EmperorCampaign`.
  Enhanced extras: a fourth "Emperor" tab on the modern Select-mission page (three House tabs today).
  Owner decision (2026-11-22): always visible, no setting.
- *As built* (`CampaignScreens::pageFor`, `Menu::openEmperorCampaign`): exactly this, in both looks (the page
  is the same one). The button is always there. It opens the campaign's page of the current look (Enhanced:
  the modern campaign page; Original: the community campaign page built from the original widgets); Back /
  Cancel returns to the house selection. If the campaign has no missions - a build shipped without the
  `campaigns/` folder, or game data without the original maps the missions run on - the button opens the
  community campaigns list instead (where the Mercenaries button leads too) and the log says why. The
  fourth tab on the Select-mission page is not built.

### 1.5 Campaign flow for a fourth house — recommendation

**Recommended: the full original flow** (territory map → picture-book briefing → battle → score → map), as the
roadmap asks, **reached in two steps**:

1. *Prototype and first complete run on the community-campaign path.* It works today: missions named
   `<Series> - Mission <n>[a/b]` are grouped into a campaign with choice steps and progress
   (`formats/community.*`, `community_progress.ini`), with a briefing page in both looks. The button opens that
   campaign page. No new flow code; it stays as the fallback.
2. *Fourth campaign in `CampaignScreens`* once the missions are approved. Touch points found in the code:
   `game::kCampaignHouses` = 3 and `CampaignTable::parse` (campaign.uib is exactly 3 × 10 × 0x104 bytes) → a
   fourth table from our own file with the same fields; `kNoOwner` = 3 → a real fourth owner; house letter
   and name arrays, `parseCampaignMap` ("AHO"), `openGlobe` / `openScore` clamps, `Catalog::campaign[3]`;
   region pictures `Regions/<a|h|o><n>` (recolour one set at load for the Emperor); pointer animation; the
   briefing pages `L<h><n>MIS` and in-game `IG<h><n>MIS` (generate them in memory from an existing page's
   layout with our text, as the community pages are built); score-page house art; `mve_*` movies (none: a
   MOVIE page without a file already falls through); `GameStart::campaignHouse` (3 and 4 mean custom /
   community today → renumber, save version bump); high-score house label.

The Emperor's table uses the territories of the reused maps, so terrain and map position agree with the
House campaigns: **13 → 5 / 14 → 10 → 9 → 16 → 21 → 2 → 6 → 22 / 3**. In E1-E6 the struck territory is not
painted Imperial (the war is covert): our table names the House that gains it; purple appears with E7.
Score multipliers 1.0..5.0 as in campaign.uib. *2026-11-26:* with maps of our own the territories are ours to
choose; 11.7 keeps this order up to E8 (21, 2, 6), proposes territory 13 for E9 and gives the entries of E6-E9.

### 1.6 Maps: reuse without copying

- A map copy with edits is a derivative of copyrighted data and must never be committed. So: `BaseMap=` (G5b)
  — our .MIS + .ini over the player's own unmodified .MAP. The .MIS already lets us choose the player's side,
  re-house any side (changes building / unit versions and colours), set tech, credits, AI and diplomacy;
  extended events can add or hand over objects at tick 1. An overlay (G5c) is only needed if a mission wants
  more than that.
- "Original Emperor maps" = the eleven maps where the Emperor has units or a base: A7V1, H5V1, H7V1, O7V1,
  O8V1, A9V1/2, H9V1/2, O9V1/2. Gruntmods ships nine "Emperor" versions of them by a community author
  (modified copies, `SideId=3`); they show that these seats play, but are not used as a base.
- Curiosity: `O4V2.MAP` + `_O4V2.MIS` (96×96, a smuggler fortress of ~200 buildings) is in the data but no
  campaign record uses it — a candidate for a bonus mission.

## 2. Story

### 2.1 Three pitches

- **A. The Hidden Hand (recommended).** The Emperor offered Arrakis to the House that delivers the most spice
  and intends that none ever does: a long war drains three armies far from Kaitain. While the Landsraad
  watches he must seem neutral, so his Sardaukar come in handfuls, unmarked, and strike whoever is ahead.
  When the Houses begin to suspect, carryalls from a hidden frigate are no longer enough; he buys passage
  from the Guild and troops come down through starports as "contract guards". When the truth is out there
  is nothing left to hide: he lands his palace and rules by force.
- **B. The Last Bashar.** Faithful to the three House endings: the Emperor is losing from the first mission.
  Every battle is a holding action that buys the court time; the last mission is a rearguard at the palace
  while the Emperor's ship lifts off. The player wins every battle and still loses the war. Strong mood, but
  nine defensive missions and a defeat.
- **C. The Guild's Ledger.** The throne is in debt to the Guild; only spice pays. The missions are about
  quotas, convoys and punishing whoever interrupts the flow — the Houses are tools, the Guild the real
  master. Good for economy missions, weak as a reason for Sardaukar to escalate.

**Why A:** it explains the escalation instead of merely allowing it; it lets the player fight (and stand
beside) all three Houses; and it follows the original's own record of Imperial appearances — no Imperial
unit in missions 1-4 of any House, the first one at a starport in mission 5 (H5V1), carryall Sardaukar in
mission 7, palaces from mission 7 on. Each House campaign shows one outcome of the war; this is the fourth.

### 2.2 The recommended story

The player is a Sardaukar **Bashar**, briefed by the **Court Mentat** (cold, ceremonious; our own character).

- **Act I — The Unseen Hand (E1-E4).** Landsraad observers are on Arrakis; one Imperial banner would unite
  the Houses. Squads go down by unmarked carryall, hit and are lifted out. The Harkonnen land first and too
  strong — delay them (E1). A radar post has tracked the carryalls — it must fall before the observers'
  ship lands (E2). The Ordos are about to erase the Atreides foothold — the balance needs the Atreides alive,
  and they must never learn who saved them (E3). Then a carryall goes down; the Harkonnen hold its flight
  recorder in a listening post. The proof must be taken, not buried in rubble where a search party can dig
  (E4). The Baron cannot prove anything — but he knows.
- **Act II — The Guild's Price (E5-E6).** Carryalls cannot feed a war. The Guild will land Imperial troops
  through its ports as contract guards, paid in advance, for as long as the port stands. The first port lies
  inside Ordos lines; the Ordos are paid to look away and the Harkonnen come to burn it (E5). The Ordos then
  sell what they saw and hire mercenaries; the Emperor needs a port of his own and takes theirs, buying the
  mercenaries out from under them (E6).
- **Act III — The Lion Throne on Dune (E7-E9).** Nothing is left to hide. The Emperor declares the contest
  void and lands his palace "under the protection" of the Atreides, his last ally. Together they break the
  Ordos expedition — and then the Duke, who has read the orders to disarm him next, strikes first (E7). The
  Baron and the Duke, enemies for generations, sign a pact; the court moves forward to break it: without the
  Baron's palace and his gold the alliance falls apart (E8). In the end every army left on Arrakis closes on
  the palace (E9).
- **Ending.** The Emperor wins. The contest is annulled and Arrakis becomes a fief of the throne; the
  Houses go home with what is left. The last word is uneasy on purpose: the Sardaukar have been seen to
  bleed, the Guild holds the Emperor's note, and three Great Houses now have the same enemy. The Mentat's
  closing line is that the throne has never been so strong, and never so visible — in keeping with the fate
  later Dune games give this Emperor, without retelling it.

## 3. What makes the owner's favourite originals distinct

Read from their .MIS files (side tables, diplomacy, events, conditions). They are models for the *kind* of
variety; no Emperor mission reuses the map of the mission that inspired it.

| Mission | Set-up | Sides and alliances | Events | Win / lose | What makes it distinct |
|---|---|---|---|---|---|
| **Ordos 5** (80×80, tech 4, 6000 cr, no clock) | no base: 3 tanks, 2 raiders, 6 infantry, 3 engineers in a corner | one enemy House on four allied sides: main base, two infantry posts, a walled starport post | when the player owns that starport a frigate brings an MCV (once); carryall waves at 6000-23000 and a heavy one at 68000; all four sides go berserk when their bases are gone | win: 15000 credits. Lose: starport gone before the MCV came; no engineer left before the capture; everything lost | a commando opening whose only way to a base is taking an enemy building intact; then a quota, not annihilation |
| **Ordos 6** (80×80, tech 5, 6000 cr, clock 45000) | yard, starport, outpost, 2 turrets, walls, a few units, no refinery | two enemy Houses, allied, full bases | from tick 45000, every 5000: a free frigate with 7-8 heavy vehicles; announced carryall waves from 3000 to 43000, the last one large | win: both Houses destroyed. Lose: base destroyed, or the starport lost at any time | a thin economy under a visible clock that runs towards a heavy delivery; one building is the whole mission |
| **Atreides 5** (64×64, tech 4, 7000 cr, clock 15000) | barracks, light factory, refinery — no yard — 6 units, 2 engineers | enemy House (full base, 15000 cr); Smugglers with a starport: neutral to the player, allied to the enemy; Mercenaries: hostile, arrive later | seeing a tile near the smuggler post makes them hostile; capturing their starport brings an MCV + 5 vehicles, hides the clock and starts three mercenary attacks; if the clock runs out first the smugglers get a delivery; enemy build rate jumps to the fastest at 10000 | win: the player owns one named enemy building (engineer). Lose: that building no longer exists; everything lost | a capped base, a target that must not be destroyed, and a neutral third party that is both a trip-wire and an optional shortcut |
| **Harkonnen 8** (80×90, tech 7, 7000 cr, no clock) | MCV and 9 units | two enemy Houses (bases with palaces, allied); Mercenaries with a heavy factory and a starport, allied to both | the mercenaries get a hunting frigate every 4970 ticks; when the player captures their factory they change sides and the same schedule delivers for him; when one House's palace is destroyed the other House stops fighting the player | win: one of the two Houses destroyed. Lose: everything lost | a third force that one capture turns from a steady threat into steady help; a building kill that takes an enemy out of the war |

More of the original vocabulary: protect an ally's building (Atreides 4: lose when the Fremen sietch falls);
capture a named building (Ordos 4); destroy a named building (Harkonnen 6: the starport); allied mercenaries
fed by frigates who turn neutral — in Ordos 9 hostile — once their casualties pass a threshold (Ordos 7-9);
a soft time cap (Atreides 8/9: every enemy build rate jumps at tick 100000).

## 4. Missions

### 4.1 Overview

| # | Title | Territory · map (seat) | Enemies (allies) | Set-up | Sardaukar arrive | Special mechanic (inspired by) | Band | Ticks |
|---|---|---|---|---|---|---|---|---|
| E1 | The Quiet Drop | 13 · H1V2 (none) | Harkonnen | fixed force, no base | carryall: 4 + 3 | commando: kill one building | A1 / H1 | 4-6k |
| E2 | No Witnesses | 5 · A2V1 **or** 14 · H2V2 (none) | Harkonnen **or** Atreides | reinforcement-driven, hard clock | carryall: 5, then 2-3 every 2500 | timed raid — the only loss clock | A2 / H2 | ≤ 12k |
| E3 | A Friend Unseen | 10 · A3V1 (none) | Ordos (Atreides protected) | reinforcement-driven defence | carryall: 6, then 3 every 4000 | protect another House's yard until the clock ends (Atreides 4) | A3 / O3 | 22.5k |
| E4 | The Evidence | 9 · A4V1 (player's) | Harkonnen ×2; Fremen neutral | capped-tech base, irreplaceable armour | carryall: 3 / 3 / 4 | capture intact + trip-wire neutral (**Atreides 5**) | A4 | 20-30k |
| E5 | Port of Call | 16 · H5V1 (Emperor's) | Harkonnen ×2 (Ordos host) | starport only: no yard, no refinery | **starport** + a free frigate | starport economy under a countdown; the port must stand (**Ordos 6**) | H5 / O5 | 35-45k |
| E6 | Bought and Paid For | 21 · A6V2 (player's) | Ordos ×2, Smugglers; Mercenaries hostile → allied | base-building, own starport | **starport** + one carryall | take a port intact and hold it (**Ordos 5**); buy out a third force (**Harkonnen 8**) | A6 / H6 | 36-48k |
| E7 | The Pact | 2 · O7V1 (Emperor's) | Ordos + Mercenaries; then Atreides ×3 (allies first) | palace base | **barracks + palace**, guard drops | the ally turns (Ordos 7-9) | O7 | 45-60k |
| E8 | Throne on the Sand | 6 · O8V1 (Emperor's) | Harkonnen, Atreides (Mercenaries hired) | beachhead: factory + starport, MCV bought from the Guild | starport; **palace lands** → barracks | palace kill splits the enemy pact; hired ally quits when bloodied (**Harkonnen 8**) | O8 / H8 | 55-70k |
| E9 | The Lion Throne | 22 · A9V1 **or** 3 · H9V2 (Emperor's) | all that is left | full base, palace, starport | all three channels | final stand, then counter-attack | A9 / H9 | 80-110k |

Whole campaign ≈ 330-400k ticks: 1.5-2 h at GameSpeed 100, 4.5-5.5 h at the default speed.
**The rows E6-E9 are the first plan (reused maps); the designs to build are in section 11 (overview: 11.1).**
"Script" lines give type numbers. Vanilla events (`ev`): 0 Reinforcement, 1 Starport Delivery, 2 Allegiance,
4 Berserk, 6 Set Build Rate, 17 Show Message (10 / 11 Win / Lose and 19 Set Flag are in every mission).
Vanilla conditions (`cond`): 0 Building Exists, 1 Unit Exists, 2 Interval, 3 Timer, 4 Casualties, 5 Base
Destroyed, 6 Units Destroyed, 7 Tile Revealed, 9 Flag. Extended events (`ext`): 24 Add Building, 31 Change
Viewport, 8 Set Cash with the operation "add" (in the extended format it changes the current credits; G4),
42-44 starport stock / cost / slot, 62 Change Owner. All nine missions use the extended file format (one
code path; ext 31 for the start view); E1-E4 need no other extended type.

### 4.2 Mission sheets

**E1 · The Quiet Drop** — `H1V2` 28×24. *Story:* the Harkonnen landed first; delay them.
- Sides: Harkonnen in the original player's seat (yard in the middle, 6 light infantry, 2 trikes; AI, cannot
  produce). The map's Atreides infantry are bystanders: neutral to us, at war with the Harkonnen.
- Start: nothing on the map; 4 Sardaukar by carryall at tick 5; +3 at 3000. No production, no credits.
- Win: the Harkonnen construction yard is gone. Lose: no unit left after the first landing.
- Enemy: 2 infantry hunt from 4000; AI first attack 4000. Curve: a first taste — few, tough, not replaceable.
- Script: ev 0, 17; cond 0, 3, 6, 9. Deviation: enemy units worth 900 exceed the M1 band (150-500) because he
  sits in a player seat; compensated by 7 Sardaukar (≈ 1400 by the rule in 5.2) and an enemy that cannot build.

**E2 · No Witnesses** (choice) — a: `A2V1`, Harkonnen base in the south (yard, barracks, 2 wind traps, 17
units); b: `H2V2`, Atreides base in the south-east (yard, barracks, light factory, 12 units). 48×48.
- Sides: the other House's yard seat is a bystander. Start: 5 Sardaukar + 2 trikes (two carryalls, tick 5).
- Reinforcements: 2500: 3 Sardaukar; 5000: 2 Sardaukar + quad; 7500: 3 Sardaukar. Nothing else, ever.
- Win: the enemy barracks and yard are gone before the clock. Lose: mission clock 12000 (8:00) runs out
  or no unit left. Enemy: AI timing from the band (first attack 4000-5000), two hunting
  drops (4000, 8000; ≈ 900 in all — band 850-1750).
- Curve: first pressure; teaches moving in one fist. Script: ev 0; cond 0, 3, 6, 9; the .MIS time limit.
- *As built (E2a, `campaigns/emperor/E2V1.*`):* the player is side 3 with nothing on the map; the view
  starts on the landing zone, a rock shelf in the east (44,19), where every squad comes down - nine tiles
  or more from every Harkonnen unit of the map (closer, a guarding unit opens fire at the landing in some
  runs). The Atreides yard seat is neutral to both sides and has no computer player. Harkonnen: tech 1,
  first attack 4500, between attacks 4000, strength 100 %, build rate 1000, no rebuilding; hunting drops
  (a trike and three infantry each) at 4000 and 8000 on the rock patch between the landing zone and the
  base. **Enemy credits 600**, set with the probe (section 9): they are twelve light infantry over the
  mission. Lose: the clock shows 0:00, or no unit is left once the first squad has landed (a squad wiped
  out while the next carryall is still in the air loses the mission).

**E3 · A Friend Unseen** — `A3V1` 64×64. *Story:* keep the Atreides alive; they must not know.
- Sides: Atreides yard seat in the north-west with 6 units (AI, neutral to us); Ordos base in the north-east
  (13 buildings, tech 2). Start: 6 Sardaukar + 2 quads at tick 5; every 4000 ticks 3 Sardaukar + a trike (×4).
  No production.
- Win: clock reaches 22500 (15:00) and the Atreides yard stands; an Atreides tank drop then lands for show.
  Lose: the yard is destroyed. Our own losses do not end the mission.
- Enemy: five Ordos hunting drops near the yard at 3500 / 7000 / 10500 / 14000 / 18000, growing from
  infantry to quads (≈ 5000 in all; band 1570-5350, top end because the Atreides units help); AI first
  attack 7000. Curve: fixed length, rising waves. Script: ev 0, 17; cond 0, 3, 9.

**E4 · The Evidence** — `A4V1` 64×64. *Story:* take the listening post that holds the flight recorder.
- Seat: the original player's (yard in the west; 6 combat tanks, 3 infantry, 2 trikes, 1 quad become
  Imperial). **Tech 2 against tech 3**: wind trap, barracks, refinery, light factory, outpost, walls;
  infantry, trikes, quads — the six tanks cannot be replaced. 5000 credits.
- Sardaukar: carryall, 3 at 4000, 3 at 9000, 4 at 14000. Engineers: 3 at 2000, the last 2 at 12000.
- Enemy: Harkonnen main base in the south (heavy factory, barracks, 2 turrets; seven hunting drops,
  ≈ 6700 = the band median) and the walled radar post in the east (outpost, wind trap, 5 infantry). The
  Fremen sietch beside the post (17 Fremen) is neutral until a tile on its side of the post is revealed —
  then hostile and berserk.
- Win: the player owns the Harkonnen outpost (cond 0 with that building type). Lose: the outpost no longer
  exists; no engineer left after the last delivery; base and units lost. At 15000 the Harkonnen build rate
  jumps to the fastest. Curve: first base, a route puzzle, a target you may not shell.
- Script: ev 0, 2, 4, 6; cond 0, 1, 3, 7, 9. Deviation: player tech one below the band; compensated by
  10 Sardaukar, the starting tanks, and no later tank reinforcements.

**E5 · Port of Call** — `H5V1` 70×80, the Emperor's own seat (starport, 2 wind traps, 5 Sardaukar).
*Story:* the first Guild port. The alignment of the original battle is kept (Emperor + Ordos against
Harkonnen); the player now holds what he once stormed.
- No yard, no barracks, no refinery. 6000 credits + a Guild stipend of 2000 every 5000 ticks while the port
  stands (extended Set Cash "add", G4) — roughly half of what two harvesters bring in (simtest on A9V1:
  about 700 per 1000 ticks); there are no buildings to pay for. Tech 4.
- Starport catalogue (ext 44 / 43 / 42 at tick 10): Sardaukar, light infantry and trooper replace harvester,
  MCV and carryall; trike, quad, combat, missile and siege tank stay. Sardaukar stock 3 at start, +2 at
  9000 and 18000 (the Guild's transports); between those the stock rule refills every listed type.
- Sides: Ordos base around the port = host, allied, AI defends itself. Harkonnen camp in the west (the
  original player's seat: yard, special outpost, 2 turrets) and the south-west base re-housed as Harkonnen
  (barracks, light factory, refinery: a producing AI).
- Clock 30000 (20:00). From then, every 6000: a free frigate with 3 combat tanks, 2 siege tanks, 2 missile
  tanks, 4 Sardaukar (ev 1, as in Ordos 6).
- Win: both Harkonnen sides destroyed. Lose: the starport is lost — at any time.
- Enemy: eight Harkonnen hunting drops from 3000 to 29000, infantry first, tanks from 13000 (≈ 10000 in
  all; band 5540-14870). Curve: the mid-campaign spike, like Harkonnen 5.
- Script: ev 0, 1; cond 0, 3, 5, 6; G1, G4. Deviation: enemy bases smaller than the band (12 core buildings
  against 18-29); compensated by drops at the band median and a player who cannot produce.
- *As built (`campaigns/emperor/E5V1.*`):* the Guild's list is trike, quad, **light infantry**, combat tank,
  **trooper**, missile tank, siege tank, **Sardaukar** (slots 2, 4 and 7 swapped at tick 10, each with the
  template cost until the next re-roll). Harkonnen credits 3000 (west camp) + 8000 (south-west base);
  their standing army is completed at tick 1 by Unit Spawn, as the original does for its computer sides:
  6470 in 33 units (band 3080-7800). Computer players: west camp first attack 14000 / between 3000 /
  strength 60 %, south-west base 12000 / 4000 / 60 % / build rate 600 (the band's median); both
  rebuild, neither builds engineers, and both rate the port highest among our buildings. The Ordos host
  has a computer player that rebuilds but neither builds units nor attacks. The eight hunting drops are
  worth 10100 and **come down inside the walls**, in the yards north-west and south-west of the port in
  turn: dropped outside, a hunting party goes for the nearest Ordos turret and never reaches the port
  (probe, section 9.2). With both Harkonnen bases gone their last units go berserk (the original's
  device). Lose: the port is destroyed or captured. The catalogue starts with nothing in stock but the
  three Sardaukar: every other type appears by the stock rule (5.2 rule 4), so the first minutes are
  played with eight Sardaukar and the purse.

> **Superseded (2026-11-26): the four sheets below (E6-E9) are the first sketches, written for reused original
> maps. The designs to build are in section 11** (new maps of our own, original-manner starts, the scripts in the
> extended events the engine has). What stays from the sketches: the titles, the story beats, the tech levels 5-8,
> the Sardaukar channels (starport in E6, palace from E7) and the three special mechanics (the mercenaries who can be
> bought, the ally who turns, the pact that a palace kill splits). What changed: no reused map or seat; E6's port
> belongs to the mercenaries and one capture does everything; E7 has two Ordos and two Atreides bases and an
> ultimatum with a visible clock; E8 starts from a yard instead of a starport purchase; E9 is one map with the
> palace in the middle and no choice of territory.

**E6 · Bought and Paid For** — `A6V2` 80×80, the original player's seat (yard in the north-east, 10 units).
*Story:* a port of the Emperor's own.
- Tech 5, 7000 credits, the whole build list of 1.1 up to tech 5; the player's own starport (outpost +
  heavy factory) sells Sardaukar in the carryall's slot (stock 2, +2 every 8000). One carryall drop of 4
  Sardaukar at 6000.
- Enemy: Ordos main base in the south, their lone starport in the south-east (a hunting frigate every
  8000) and the smuggler compound guarding it. **Mercenaries** in the north-west (yard, barracks, refinery,
  light factory, 3 turrets): hostile, with a hunting drop every 9000 — until the player captures their
  construction yard; then they are his allies and enemies of the Ordos, and their drops fight for him
  (six Allegiance events; two alternating lists by a flag, as in Harkonnen 8).
- Win: the player owns the Ordos starport when the clock passes 36000 (24:00) — captured earlier, it must
  be held; later, it wins at once. Lose: that starport no longer exists; base and units lost.
- Curve: self-paced; the mercenaries are optional but shorten it. Script: ev 0, 1, 2, 6; cond 0, 3, 9; G1.
  The capture test is the Harkonnen 8 pattern (mercenaries have no yard, player has one of that type).

**E7 · The Pact** — `O7V1` 80×80, the Emperor's seat (Imperial yard, barracks, light and heavy factory,
**Imperial palace**, 4 turrets). Original alignment again: Emperor + Atreides against Ordos + mercenaries.
- (As built, owner 2026-11-27: the starport also lists Sardaukar in slot 0 from tick 10, 2 in stock, +1 every 8000, max 4.)
- Tech 6, 5000 credits. First mission with Sardaukar on the barracks strip (120). Guard drop: 3 Sardaukar
  by carryall at the palace every 6000 ticks while it stands (G3a).
- Phase 1: the Ordos yard and the mercenary starport in the north-west; the mercenaries get two frigate
  lists (every 5000 and 12000, as in the original battle), hunting. Destroy the starport and the yard.
- The turn: when phase 1 is done, or at 30000 at the latest, all three Atreides sides become enemies
  (ev 2); an intercepted-signal message warns 6000 ticks earlier. Their northern base adjoins the palace.
- Win: phase 1 done and the Atreides northern base and its units destroyed; the two other Atreides bases
  may stand. Lose: the palace is destroyed; base and units lost.
- Curve: comfortable start, sharp spike at the turn — the briefing says plainly not to trust the Duke.
- Script: ev 0, 1, 2, 17; cond 0, 2, 3, 5, 6, 9 (G1 if the player builds a starport).

**E8 · Throne on the Sand** — `O8V1` 80×100, the Emperor's seat (Imperial heavy factory, starport, 4 wind
traps, 2 turrets; 2 Sardaukar, 2 siege tanks). *Story:* break the pact of Baron and Duke.
- Tech 7, 7000 credits. No yard: an MCV is in the starport list by stock rules (stock 1 at start) — buy it,
  deploy, build. Catalogue otherwise stock, with Sardaukar in the carryall's slot.
- At 18000 (12:00) the palace is landed on a marked site beside the port (ext 24, G2b); from then
  Sardaukar at the barracks and a guard drop every 6000.
- Enemy: Harkonnen in the south-east and Atreides in the north-east, full bases with palaces, allied.
  Hired Mercenaries in the north-west are the player's allies with a frigate schedule of their own; they
  turn neutral when their casualties pass the threshold (cond 4). The Ordos yard seat is inert.
- When the Harkonnen palace is destroyed — or captured, which by the stock quirk also hands the player the
  Death Hand — the Atreides become neutral (ev 2). Win: Harkonnen base and units destroyed. Lose: the
  Imperial palace is destroyed after it landed; everything lost.
- Curve: long build under two fronts; cutting it short through the palace is the lesson.
- Script: ev 1, 2, 17; cond 0, 3, 4, 5, 6, 9; G1, G2b.

**E9 · The Lion Throne** (choice) — a: `A9V1` 98×120, the Emperor's seat in the north-east (yard, 3
barracks, refinery, both factories, starport, research centre, palace, 6 turrets); enemies: the great
Harkonnen base directly south, a second one in the north-west, the Atreides base in the south (the original
player's seat), and Ordos landings by carryall from 20000 (a side without a base, as the Emperor is in A7V1).
b: `H9V2` 126×94, the seat in the centre plus the Imperial starport post in the west (handed to the player
at tick 1, ext 62); enemies: two Atreides bases, the Harkonnen from the north-west; Smugglers neutral.
- Tech 8, 7000 credits. All three channels: train, buy, guard drop every 5000; a last carryall wave of 8
  Sardaukar at 60000 for a player who has held that long.
- Win: every Harkonnen and Atreides side destroyed. Lose: the palace is destroyed; base and units lost.
- Enemy knobs from the band (first attack 5000-24000, 7-14 scripted deliveries); build rates jump at
  100000 as in Atreides 9. Curve: the peak — hold, then counter-attack House by House.
- Script: ev 0, 1, 6; cond 0, 2, 3, 5, 6, 9; G1 (ext 62 in b).

## 5. Balance method

The owner's complaint about community missions is that they are far too easy or far too hard. The answer is
not taste but measurement: the original campaign defines a band per mission number, and every Emperor
mission must sit inside the band of its number.

### 5.1 The original curve (42 mission files; O4V2, which no campaign record uses, left out)

Median (min-max). Costs are sums of Templates.bin `Cost` over armed units; "start" includes units spawned at
tick 1; a "delivery" is one scripted carryall / frigate event with armed units, counted once even when it
repeats.

| M | Maps | Map cells | Spice cells | Tech | Player credits | Player start: core bld / armed units / cost | Enemy sides | Enemy credits (sum) | Enemy base: core bld / turrets | Enemy start army: units / cost |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 6 | 672 | 141 (103-208) | 0 (enemy 1) | 2300 | 1 / 7 (6-8) / 900 (850-1150) | 1 | 1250 (1-5000) | 0 / 0 | 4 (3-5) / 225 (150-500) |
| 2 | 6 | 2304 | 283 (242-376) | 1 | 3500 (3000-5000) | 1 (1-2) / 7 (6-8) / 1100 (800-1650) | 1 | 2250 (1-5000) | 5 (3-5) / 0 | 12 (7-17) / 1850 (1050-2600) |
| 3 | 6 | 4096 | 512 (320-656) | 2 | 5000 (3000-5000) | 1 / 6 (5-9) / 1490 (940-1730) | 1 | 5000 (3000-7000) | 11 (7-13) / 0 | 10 (8-16) / 2185 (1680-2480) |
| 4 | 3 | 4096 (-6300) | 630 (433-1008) | 3 | 5000 (5000-6000) | 1 / 9 (7-12) / 2650 (1690-5350) | 3 (2-3) | 9000 (5000-15000) | 16 (12-16) / 4 (2-8) | 23 (9-27) / 2810 (1070-5260) |
| 5 | 3 | 5600 (4096-6400) | 852 (549-858) | 4 | 6000 (6000-7000) | 4 (0-5) / 6 (6-11) / 950 (940-3260) | 3 (2-4) | 15000 (8000-17000) | 18 (18-29) / 7 (6-12) | 39 (15-41) / 6450 (3080-7800) |
| 6 | 6 | 6490 (6400-7200) | 968 (756-1328) | 5 | 6000 (5000-7000) | 1 (0-6) / 9 (5-13) / 1945 (710-3890) | 2 (2-4) | 10000 (10000-30000) | 35 (26-43) / 11 (10-16) | 23 (20-32) / 5155 (3170-9120) |
| 7 | 3 | 6400 (-7000) | 951 (919-1039) | 6 | 5000 (5000-6000) | 1 (0-1) / 10 (2-19) / 2700 (700-4530) | 4 | 25000 (17000-41000) | 38 (36-55) / 16 (11-16) | 31 (30-37) / 6760 (5570-8600) |
| 8 | 3 | 8000 (7200-9216) | 1143 (1130-1495) | 7 | 7000 (6000-7000) | 0 (0-2) / 13 (9-14) / 4030 (3640-9140) | 3 | 15000 (15000-28000) | 56 (54-57) / 15 (13-15) | 34 (19-35) / 8110 (5220-11810) |
| 9 | 6 | 11380 (9216-12000) | 1916 (1180-2316) | 8 (7-8) | 6500 (5000-8500) | 5 (0-10) / 16 (11-25) / 5240 (3310-9920) | 4 (3-5) | 25500 (16000-31000) | 77 (61-104) / 26 (24-30) | 43 (36-62) / 13220 (11760-16500) |

AI block (private notes/ai.md offsets: FirstAttackBuildingDelay 0xf10, TimeBetweenBuildingAttacks 0xf14,
UnitBuildRate 0x1d2c — smaller is faster —, AttackBuildingStrength 0xf3d, BuyUnits 0x04) and timing, in ticks.
"First contact" = the earlier of the AI's first attack delay and the first hunting delivery.

| M | AI first attack | Between attacks | Unit build rate | Attack strength % | AI buys at starport | Enemy deliveries: events / cost | First hunting delivery | First contact | Last scripted event | Player deliveries: events / cost | Clock |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 1600 (1600-4000) | 3000 (1000-5000) | 600 (500-1000) | 100 | no | 1 (1-2) / 200 (100-250) | 3500 (3500-4400) | 1600 (1600-3500) | 4700 | 1 / 325 (150-550) | — |
| 2 | 4500 (3000-5000) | 4000 (3000-7000) | 600 (500-1500) | 100 (30-100) | no | 3 (2-4) / 1425 (850-1750) | 4000 (1500-5850) | 3500 (1500-5000) | 8100 (-15000) | 0 (0-1) / 0 (0-450) | — |
| 3 | 7000 (2000-12000) | 5000 (1500-5000) | 600 (500-2500) | 50 (35-70) | no | 5 (2-8) / 3620 (1570-5350) | 4250 (3000-4500) | 4000 (2000-4500) | 10500 (-16000) | 1 (1-3) / 1200 (700-2800) | — |
| 4 | 7000 (5000-9000) | 8000 (8000-9000) | 700 (700-800) | 40 (30-50) | no | 6 (3-7) / 6700 (1200-8770) | 7000 (2500-10000) | 7000 (2500-7000) | 10000 (-17000) | 1 (1-2) / 1400 (200-3500) | — |
| 5 | 14000 (1000-15000) | 3000 (2000-7000) | 600 (600-1700) | 60 (30-100) | no | 9 (6-10) / 10420 (5540-14870) | 6000 (1000-6000) | 6000 (1000-6000) | 16000 (-68000) | 2 (0-2) / 3160 (0-3900) | A5: 15000 |
| 6 | 12000 (5000-14000) | 6500 (4000-8000) | 800 (750-1000) | 50 (30-100) | no | 8 (4-12) / 12455 (6120-14820) | 3500 (2000-5500) | 3500 (2000-5500) | 25000 (-43000) | 1 (0-2) / 5275 (0-6800) | O6: 45000 |
| 7 | 7000 (7000-12000) | 5500 (5000-9000) | 800 (750-900) | 60 (30-100) | 2 of 3 | 4 (3-5) / 4820 (3520-13130) | 6500 (3000-10000) | 7000 (3000-10000) | 10000 (-13000) | 1 (0-2) / 1400 (0-3180) | — |
| 8 | 8000 (6000-10000) | 6000 (6000-7000) | 1100 (950-1150) | 100 (60-100) | yes | 8 (6-15) / 10440 (8900-11750) | 200 (1-3000) | 200 (1-3000) | 10000 (-24000) | 0 | — |
| 9 | 13500 (5000-24000) | 4000 (4000-8000) | 775 (500-900) | 70 (30-100) | yes | 8 (7-14) / 10620 (7520-25770) | 2000 (1000-5500) | 2000 (1000-5500) | 53000 (-75000) | 0 (0-1) / 0 (0-3700) | — |

Also decodable and read by the probe rather than tabulated: per-type unit build priorities (0x19f8), base
defence strengths, rebuild flags. Difficulty follows the original rules untouched: Easy = costs 75 %, build
speed 125 %, and every second unit of enemy deliveries is skipped; Hard = 125 % / 75 %, and the AI's
UnitBuildRate value is multiplied by 1.5 (ai.cpp, as ported — a larger value is a longer interval, so the probe
should confirm the direction).

### 5.2 Rules for the Emperor missions

1. **Mission N lives in band N.** Map, spice and enemy bases come from an original map of mission N, so they
   are inside by construction. Tech, credits, the AI's three timing values, attack strength, and the number,
   cost and first time of deliveries are set inside the M-N row; the sheet names a reference mission
   ("like H5"). AI blocks are written from our spec inside the bands, not copied from an original file.
2. **Deviations only where the mechanic needs one, each with its compensation**, as written in the sheets:
   E1 (enemy in a player seat → more Sardaukar, enemy cannot build), E4 (tech 2 against 3 → Sardaukar drops
   and fixed tanks), E5 (small enemy bases → drops at the band median, no production for the player). Any
   new deviation found in play-testing is added to the sheet with its compensation, never left implicit.
3. **Sardaukar are strong, so they are counted, not re-priced.** From Templates.bin and ARMOUR.BIN one
   Sardaukar is a light infantryman's gun (125 per shot against infantry, a little slower: delay 40
   against 30) and a quad-class gun (250 against light armour, 125 against heavy armour and buildings; a
   trooper does 300 against heavy armour) on 1000 HP for 120 credits — light infantry + trooper cost 140 for
   1300 HP in two bodies. For band sums **one Sardaukar counts as 200** (two House infantry). They remain
   infantry: tanks crush them, siege shells and turrets kill them, they are slow. Compensation is always on
   our side of the table — fewer of them, later drops, scripted starport stock, enemy armour earlier inside
   its band — **never a rule or template change**.
4. **Throttles per channel.** Carryall: the schedule is the budget (E1-E4 totals: 7, 13, 18, 10).
   Starport: once listed, Sardaukar follow the stock rule like any unit (on average +1 per 6000 ticks, at
   most 5 in stock) plus scripted top-ups of 2 per 8000-9000 ticks; an order holds 6 units. Barracks: stock
   build speed (slower than both House infantry) and one barracks queue; the guard drop is 3 per 5000-6000.
5. **No hidden timers** beyond those the briefing states; soft caps use the original's own device (build
   rate jump at a late tick).

### 5.3 Verification before the owner plays

- **Headless probe** (to build with the prototypes, in `sim_test.*`): `d2k --balance-probe --map <mission>
  --ticks N --pilot idle|ai`. It runs the mission deterministically and prints one row per 1000 ticks: per
  side buildings, armed units and their cost, credits, spice harvested, units lost / killed; plus marks:
  first shot at a player object, first player building lost, every delivery, win / lose tick. `--pilot ai`
  puts a computer player in the player's seat through the play-as machinery (`World(..., mySide,
  scriptSide)`: the seat gets the AI block of its .MIS, written for the probe only; the human is a spectator).
- *As built (first form, `runBalanceProbe` in `platform/sim_test.cpp`):*
  `d2k --balance-probe --map E5V1.MAP [--ticks N] [--pilot idle|ai|rush|hold] [--pilot-from T]
  [--assault-from T] [--difficulty easy|normal|hard] [--seed N] > report.txt` — no window, a few seconds
  per run, the report on stdout. Rows every 1000 ticks for three groups - the seat, the sides hostile to
  it, its allies: buildings without walls, armed units, their value (a Sardaukar counts 200, rule 3 of
  5.2), credits, credits received so far (the seat) or spice harvested (the enemy), units lost / killed,
  and the mission clock. Marks: every delivery (side, carryall or frigate, units, armed cost, deploy
  action), the first damage to a player object (= time to first attack), the first unit and building
  lost, the tick the mission was won or lost. Then a summary with the enemy army's value at the start,
  its peak and its end, and the seat's income per 1000 ticks.
  Pilots: **idle** (nobody gives an order); **ai** - the seat's own computer-player block of the .MIS is
  switched on for the run (not through the play-as constructor: that one swaps the meaning of the
  mission's Win / Lose events for a spectator, and the probe wants the mission's own verdict); **rush** -
  crude: every armed unit fights what comes within 6 tiles and otherwise walks to the nearest enemy
  building; **hold** - crude: the seat buys whatever its starport has in stock and can pay for, Sardaukar
  first, and gives no other order. `--pilot-from T` keeps rush / hold idle until tick T (wait for the
  third squad, then go); `--assault-from T` adds the rush orders from tick T to any pilot (buy and hold,
  then attack). `--strike-side S --strike-from T` (2026-11-26, for E5's den): from tick T the seat's idle armed
  units attack the nearest unit of side S while it has any, then walk back to the seat's first building; the report
  marks when side S has no units / buildings left and when it turns hostile, and the summary says who holds the
  buildings around side S's start. The computer player cannot build a base, so `--pilot ai` is no stand-in for a human in
  missions that need one (H5V1 with it is lost at 12051, idle at 8099).
  Not done yet: per-side rows, and a pilot that builds.
- **Comparison.** The same probe runs the reference original mission. Because we reuse its map — often its
  very seat — the curves compare directly: time to first contact, enemy army cost over time, income of the
  seat, tick at which an idle player is dead. Accept when each stays within about ±25 % of the reference or
  inside the band, and no curve leaves the band's min-max. The probe cannot play objectives (captures,
  holding a port); those parts are judged by hand.
- **Owner loop**, one mission at a time, Normal, GameSpeed 100: rebuild the play worktree, he plays, reports
  three things — result and mission clock at the end, the moment it felt lost or won, what felt unfair. One
  class of knob changes per round (timing → counts → credits), the probe is re-run, the sheet is updated.
  A mission is done after two consecutive runs he calls "like the original". Easy and Hard get one sanity
  run each at the end.

## 6. Briefing drafts (our own text; tone of the 1998 briefings)

**E1 — The Quiet Drop**

> Bashar. The Emperor has promised Arrakis to the House that brings him the most spice. He has not promised
> that the contest will be short. The Harkonnen have landed ahead of their rivals and are already raising a
> yard — that is one House too far ahead. You will go down by unmarked carryall with a single squad. No
> banners, no prisoners, no word of who you were. A second squad follows when the sky is clear.
>
> Objective: Destroy the Harkonnen Construction Yard.

**E5 — Port of Call**

> Bashar. Carryalls can no longer feed this war. The Guild will land our troops through its own port — as
> contract guards, at a price, and only while the port stands. The Ordos around it have been paid to look
> away. The Harkonnen have not: the Baron has guessed who struck him, and he means to burn the port before
> our transports arrive. You have no yard and no refinery. Everything you need comes down the Guild's ramp,
> and the Guild is paid in advance. Hold for twenty minutes; the heavy lift will do the rest.
>
> Objective: Keep the Starport standing until the Guild transport lands. Then destroy the Harkonnen camps.

**E9 — The Lion Throne** (first draft; the briefings of E6-E9 as they are to be shipped are in section 11)

> Bashar. There is nothing left to hide and no one left to deceive. The Houses that bled each other at our
> bidding have found a common enemy at last, and it is us. Their armies are closing on the Palace. Good — an
> enemy who gathers spares us the trouble of hunting him. The Emperor will watch from the Palace. Every
> Sardaukar on Arrakis is yours, and the barracks will raise more for as long as the Palace stands. Break
> them here and the contest is over. The Throne keeps what it lent.
>
> Objective: Defend the Imperial Palace. Destroy all Harkonnen and Atreides forces.

## 7. Implementation plan

| Phase | Work | Result | State |
|---|---|---|---|
| 0. Groundwork | G5a/b (built-in mission root, `BaseMap=`); text spec → .MIS compiler; the house-select button opening the campaign on the community path; game_test cases: Sardaukar icon with barracks + palace at tech 5 and not at 4, the starport slot swap (G1) incl. price and frigate, start with an empty side (G6) | missions can be written, shipped and started without touching the game folder | **done 2026-11-22** (section 8) |
| 1. Two prototypes on unmodified maps | **E2a** (`A2V1`: carryall, clock — vanilla types only) and **E5** (`H5V1`: starport economy, G1 + G4). Probe (5.3) in its first form. Owner plays both | the two riskiest ideas — "no base" and "buy Sardaukar" — judged in play before anything else is built | **built and measured 2026-11-22** (section 9); the owner's play-test is open |
| 2. The rest, in order | E1, E3, E4 (Act I); E6; E7 (first palace); E8 (G2b landing); E9a, then the second choices E2b and E9b. Owner loop per mission (5.3) | nine missions playable in a row on the community path | E1-E5 built on maps of our own (section 10); E6-E9 designed (section 11), not built; the second choices E2b / E9b dropped for now |
| 3. Text | briefings and in-mission messages (`Briefing=`, `[Text]`), English and Russian, mission titles; ending text | the story reads end to end | English briefings and messages of E2a and E5 only |
| 4. Original flow | fourth campaign in `CampaignScreens` (1.5): our territory table, recoloured regions, generated briefing-book and in-game briefing pages, score page, campaign-map saves | territory map → briefing book → battle → score, as for the three Houses | not started |
| 5. Presentation, later | Imperial radar logo and sidebar details; briefing-book unit pages from sprites; 3D coverage check for Imperial types. **Voices:** a generic "Imperial adjutant" advisor set and briefing readings made with AI voices only — generic voices, no recordings of real actors and no imitation of the original cast; optional download like the Russian AI set | complete look and sound | not started |

**Risks**

- *Reused maps feel like replays.* Mitigation: different seat or House, new objectives and scripts, and the
  overlay (G5c) or a new map of our own for any mission the owner finds too familiar.
- *Sardaukar at 120 trivialise the palace missions.* Only the levers of 5.2 are allowed; if they are not
  enough the mission changes, not the rule. E7 is the test.
- *AI variance in missions with allies and protect goals* (E3, E5, E7): the AI prefers human targets and
  picks by weighted random. Mitigation: scripted hunting drops carry the difficulty, the AI only the colour;
  several probe seeds per build.
- *Extended-format paths are less travelled than the vanilla ones* (starport slot swap, Add Building, Set
  Cash "add"): covered by the Phase 0 tests before any mission depends on them (the slot swap and Set Cash
  are; Add Building gets its test with E8).
- *Copyright hygiene.* Only our .MIS / .ini / text are committed; never a map or a copied AI block; no
  Westwood text. The export audit must list `campaigns/` explicitly.
- *Other data sets.* Plain 1.06 data lacks the Mercenaries button and may differ in details; the campaign
  must check Templates / TILEDATA at load and say so instead of misbehaving.
- *Silence.* Solved (G7, 2026-11-25): house 3 has its own generated announcer and its units answer with
  their own radio replies (the Sardaukar keeps its original lines). Russian speech gets a Russian announcer and replies (2026-11-26); French / German / Spanish still hear English.
- *Scope.* Eleven mission files, each needing the owner's play-testing; the two choice variants come last
  and can ship after the first release of the campaign.

- *Learned in Phase 1 (section 9):* in a duel a Sardaukar loses to a trike (it takes 9 damage per tick and
  deals 4; ARMOUR.BIN: bullets do 100 % to infantry, its second gun 65 % to a trike) and barely beats one
  light infantryman (takes 4.2, deals 3.1, on 1000 against 600 hit points) - its worth is the hit points
  and the gun against quads and tanks. So "one Sardaukar counts 200" (5.2 rule 3) overrates a squad
  against the trikes and infantry of the early missions. An allied computer player with a base shields
  the player's buildings almost completely (E5); guarding enemy units open fire on a landing within six
  tiles; small fights end very differently from one RNG seed to the next - always probe with several.

**Owner decisions (2026-11-22, taken):** story A; the 4 / 2 / 3 split; the button always visible; the advisor
silent for now. **Wanted next:** the play-test verdict on E2a and E5 (5.3 owner loop; the knobs proposed in
9.1 and 9.2); whether `campaigns/` goes into the public repository (the allow-list proposal is commented
out, see 8.1) - until then the CHANGELOG and STATUS entries describe something a public build lacks; and
whether Hard should get the original's build-rate factor back (9.3).

## 8. What is built (Phase 0 and Phase 1)

### 8.1 Mission files without maps (G5)

```
campaigns/emperor/campaign.ini     [Campaign] AllMissionsOpen=Yes while the campaign is play-tested
campaigns/emperor/E2V1.ini         [Basic] Name, Author, SideId=3, BaseMap=A2V1, Music, Briefing; [Text] messages
campaigns/emperor/E2V1.mis.txt     the mission script as text - the source
campaigns/emperor/E2V1.MIS         compiled from it (143014 bytes, extended format)
campaigns/emperor/E5V1.*           the same for E5 (BaseMap=H5V1)
```

- **No map is in the repository.** `BaseMap=` names a map of the player's own data (`maps/` or
  `Missions/`); it is loaded unmodified and our .MIS / .ini apply on top. A path is refused (a name only).
- Names: `E<mission>V<variant>`, like the original `A5V1` (E2V1 = 2a, E2V2 = 2b later). The stems of a
  built-in folder are reserved: `loadGameData` asks the built-in folders first
  (`formats::findBuiltinMission`), so `--map E5V1.MAP`, the menus and a saved game all find the mission by
  its name - no save format change. Everything else of the loader is as before; vanilla missions do not
  pass through any new code path other than that one lookup.
- The app finds the folder `campaigns` next to the program, in the macOS bundle's `Contents/Resources`
  (the build copies it there, again whenever a mission file changes - a commit that only tunes a mission
  relinks nothing, and the bundle's copy is the one the app finds first), up to five folders above (the
  plain `build/d2k` finds the repository's), or under the working directory (`platform/data_dir.*`;
  `D2K_CAMPAIGNS_DIR=DIR` overrides it, `-` = none). `cmake --install` (Windows / Linux portable folders)
  and the iOS bundle copy it too. **Android is not done:** an APK's assets are not a folder the loader
  can list.
- A mission whose base map is not in the player's data is not listed (the log says which map is missing);
  started by name it fails with that message.
- In the menus the missions are part of the catalogue (`Catalog::custom`, `MissionInfo::builtin`): they
  appear under Community → Maps & missions too, and - grouped by their names like the community ones -
  as the campaign "The Hidden Hand" (id `opend2k_emperor` in `community_progress.ini`). Our missions only
  group among themselves. "Play as" is not offered for them. Names follow the scheme `The Hidden Hand -
  Mission 2a: No Witnesses` (the letter makes the two territories of a step one choice).
- Rules: none of the mission .ini files has a `[Vars]` section (formats_test checks it).
- Public repository: `campaigns/`, `tools/mission/` and this document are **not** on the export allow-list;
  `tools/release/public-allowlist.txt` holds the proposal as comments, with what the audit needs changed
  (it treats every `.mis` as original data by its extension).

### 8.2 The mission compiler (G10)

`tools/mission/mis_tool.py` (Python 3, no packages) turns a text spec into a .MIS and back:

```
tools/mission/mis_tool.py build campaigns/emperor          compile every *.mis.txt next to it
tools/mission/mis_tool.py check campaigns/emperor          fail if a committed .MIS is not what its spec gives (ctest)
tools/mission/mis_tool.py decompile "<data>/maps/_H5V1.MIS"   read any mission as text (study, never commit)
tools/mission/mis_tool.py roundtrip "<data>/maps" "<data>/Missions"   every .MIS: text and back, same bytes?
```

- The spec: `format`, `tileset`, `timer`, one `side` line per side (house, tech, credits), `diplomacy`
  rows, `ai N ... end` blocks, named `condition`s and `event`s that refer to them (`if port !clock`),
  units and buildings by this tool's own names for the stock type table (`sardaukar*5,trike*2`,
  `starport_h`) or by number. Interval conditions can be written in real ticks (`first=5000 every=5000`;
  the game fires an Interval at start+1 and then every next+1 ticks). The file header of the tool is the
  reference; `campaigns/emperor/*.mis.txt` are the examples.
- **Computer-player blocks are ours.** A block is the InitAI defaults (the engine's own start values:
  `tools/mission/ai_fields.py` mirrors `World::aiDefaults`, and game_test compares a compiled block with
  the engine's) plus the named fields written in the spec, with values chosen inside the bands of 5.1.
  Nothing is copied from an original file.
- **Proof that the format is right:** all 368 .MIS files of the owner's data (323 vanilla, 41 extended, 4
  odd-sized) decompile and compile back to the same bytes (32928 events, 369 of them kept as raw hex
  because they use extended types the tool has no words for yet; 16374 conditions, none raw).
  formats_test does it for four of them on every run and reads both files with `formats::loadMis`. The
  decompiled text of an original stays on the developer's machine.
- Changing a mission: edit the `.mis.txt` (and the `.ini` for text), run `build`, run the probe (5.3),
  commit spec and .MIS together.

### 8.3 The button and the pages

Section 1.4 "As built". Screenshot names: `--menu-page campaign` (house selection, both looks),
`--menu-page emperor` (the campaign page), `--menu-page emperor-briefing-0` / `-1` (a mission's briefing:
the modern briefing page, or the row selected on the Original page).

### 8.4 Tests

- game_test: `testStarportSlotSwap` (G1), `testStipendEvent` (G4), `testEmptySideStart` (G6) - synthetic,
  they run without game data; `testEmperorCampaign` - with the game data: the Sardaukar icon needs a
  barracks and an Imperial palace at tech 5 (not at 4, not without either); E5 and E2a on their maps
  (catalogue, purchase and frigate, stipend, losing the port; empty seat, start view, landing, win, both
  ways to lose); both missions inside the band of their number (the 5.1 rows for missions 2 and 5 as
  assertions on the compiled files); save / load round trips of both.
- formats_test: `testBuiltinMissionsSynthetic` (BaseMap, lookup, grouping, AllMissionsOpen),
  `testCampaignFolders` (only .ini / .mis.txt / .MIS in `campaigns/`, never a map; every message a script
  shows has its text), `testMissionCompiler` (round trip through the loader).
- ctest `mission_files_check`: the committed .MIS files are what their specs compile to.
- Unchanged: `d2k --simtest --map H5V1.MAP` hash fa6fe9de2d1e8aa5.

### 8.5 Playing and measuring

```
./build/d2k                                   Campaign -> Emperor (top left of the house selection)
./build/d2k --map E2V1.MAP                    straight into "No Witnesses"; E5V1.MAP = "Port of Call"
./build/d2k --balance-probe --map E5V1.MAP --ticks 36000 > e5-idle.txt
./build/d2k --balance-probe --map E5V1.MAP --ticks 60000 --pilot hold --assault-from 30500
./build/d2k --balance-probe --map E2V1.MAP --ticks 13000 --pilot rush --pilot-from 5200 --seed 11
```

One-frame runs: `--ticks N` pre-simulates without the frame loop, so the mission's start-view event is
still pending in such a screenshot; `--frames N --record-fps 60` (no `--at`) runs the real loop and shows
the view the player gets.

## 9. Probe results (2026-11-22)

Normal difficulty, the probe of 5.3, each run with the default seed and with eight more (`--seed 11` ..
`88`). The reports are not in the repository; the commands of 8.5 reproduce them. Values are armed-unit
costs, a Sardaukar counted 200.

### 9.1 E2a "No Witnesses" against A2V1

| | E2a | A2V1 (reference) | Band 2 |
|---|---|---|---|
| Enemy at the start: buildings / armed units / value | 4 / 17 / 2600 (the map's) | 4 / 17 / 2600 | 12 (7-17) / 1850 (1050-2600) |
| Enemy credits | 600 | 1 | 2250 (1-5000) |
| Player's force | nothing at tick 0; 1600 from the landing (tick 332), 2200 from 2500, 3000 from 5000, 3600 from 7500 | 8 units worth 1650, a yard, 5000 credits | start 1100 (800-1650) |
| First enemy delivery | 4000 | 4001 | 4000 (1500-5850) |
| **Time to first attack** (idle) | **4525**, all nine seeds | **4309**, all nine seeds | first contact 3500 (1500-5000) |
| **Enemy army value over time** (idle) | 2600 → 2750 at 4000 → 2900 at 7000 → 2850 at 12000: one light infantryman per 1000 ticks; both drops (450 each) die on the squads | 2600 → 2950 at 5000 → 2600 at 7000 → 2000 at 12000 | — |
| **Player income** | none: the schedule is the budget (3600 in four deliveries) | none while idle (5000 credits and a yard to spend them) | — |
| Idle player | loses no unit - the squads beat both hunting drops without orders; lost by the clock at 12000 | first unit lost at 4368-4388, the yard at 6449-6605 | — |

The crude rush pilot (5.3), eight seeds per row:

| Attack from tick | Force | Result |
|---|---|---|
| 300 | first squad: 5 Sardaukar, 2 trikes | lost 8 of 8, at 1863-2519 |
| 2700 | two squads: 8 Sardaukar, 2 trikes | lost 8 of 8, at 4391-6839 |
| 5200 | three: 10 Sardaukar, 2 trikes, a quad | won 6 of 8, at 7667-8328 |
| 7700 | all four: 13 Sardaukar, 2 trikes, a quad | won 8 of 8, at 9876-10560 (default seed: 10773) - 0:49 to 1:25 left on the clock |

The same pilot in A2V1 from tick 0: the eight starting units raze all four Harkonnen buildings by tick
3000-4000 in every seed.

How the enemy's credits were set (rush from 7700; measured with the first landing zone, one to three
tiles further south - a guarding infantryman fired on the trikes there in some seeds, so it moved): 2000
→ won 3 of 7; 1000 → 6 of 8; 600 → 8 of 8; 300 → 8 of 8; 1 → every run, and already with two squads at
about tick 5000.

Reading: the timing sits on the reference (first attack +5 %), the enemy's army stays inside the
reference's curve, and the mission asks for what the sheet wants - one fist: alone the first squads die,
three squads usually win, four always. It is harder than A2V1 for a careless attacker, because this
enemy is trikes and infantry, the two things Sardaukar are poor against (section 7, risks). The pilot
neither focuses fire nor pulls back; what margin a human has is the play-test's question.
Knobs, in the order of 5.3: the third delivery's time (5000) and the clock (12000); the hunting drops (450
each; the band allows 850-1750 in all); enemy credits (300 / 1000, both measured).

### 9.2 E5 "Port of Call" against H5V1

| | E5 | H5V1 (reference) | Band 5 |
|---|---|---|---|
| Enemy bases: buildings without walls | 16 (two sides) | 35 | core 18 (18-29) + turrets 7 (6-12) |
| Enemy army at tick 1000: units / value | 33 / 6470 | 39 / 8200 | 39 (15-41) / 6450 (3080-7800) |
| Enemy credits | 11000 | 8001 | 15000 (8000-17000) |
| Allies | the Ordos host: 22 buildings, 8 units worth 3080 | none | — |
| Player at the start | starport, 2 wind traps, 5 Sardaukar (1000), 6000 credits | 6 buildings, 6 units worth 950, 6000 credits | 950 (940-3260), 6000 (6000-7000) |
| First enemy delivery | 3000 | 1001 | 6000 (1000-6000) |
| **Time to first attack** (idle) | **3272-3274**, all nine seeds | **2150**, all nine seeds | first contact 6000 (1000-6000) |
| **Enemy army value** at 1000 / 5000 / 8000 / 10000 (idle) | 6470 / 8420 / 9820 / 9990; highest 11400 | 8200 / 11880 / 13650 / 18710; no ceiling once the player is dead (53370 at 45000) | — |
| **Player income** | the stipend: 2000 per 5000 ticks while the port stands (400 per 1000 ticks); no spice | none while idle; a refinery to harvest with | — |
| Idle player lost at | 6037; the eight seeds 7151-18852 (median 13200) | 8099; the eight seeds 8115-10899 (median 8840) | — |

The hold pilot (buys whatever the port has in stock and can pay for, Sardaukar first; no other order),
45000 ticks: 65 units for 21767 credits; own army 1600 at tick 3000, 6880 at 9000, 8700 at 18000, 15370
(44 units) at 30000; five units lost by then, no building ever. From tick 6000 until the clock runs out
the enemy's army stays between about 8400 and 10300 while it loses 67 units. With `--assault-from 30500`
(after the first heavy lift) the mission is won at 40633, in the eight seeds at 38457-40312, every run,
no building lost - inside the length planned in 4.1 (35-45k ticks).

Reading:
- Timing is inside the band; the first attack comes 52 % later than in the reference.
- During the reference's lifetime (8000 ticks) the enemy's army is 71-79 % of the reference's - the lower
  edge of the ±25 % rule - and here an allied base stands in front of the player.
- An idle player dies later than in the reference (median +50 %) and with a far wider spread: the host
  absorbs a seed-dependent share of every wave.
- **A player who only buys is never in danger: the hold phase is too easy as built.** The attack phase
  and the total length are as intended.
- Changing the south-west base's build rate from 700 to the band's median 600 moved nothing beyond the
  spread between seeds; 600 stays.
- The first form of the mission dropped the hunting parties outside the walls: they went for the nearest
  Ordos turret, the idle player was never attacked before 10879 and never lost. Inside the walls (as
  built) the first shot at a player unit comes 272 ticks after the first drop.

Knobs proposed for the owner's rounds (5.3, one class per round; none applied - the sheet's values are
the baseline he should judge first):
1. Timing: the first attack of the south-west base 12000 → 8000 and of the west camp 14000 → 10000 (band
   1000-15000); the first drop 3000 → 2000.
2. Counts: the eight drops from 10100 towards the band's top 14870, armour from the third drop on.
3. Credits: the stipend 2000 → 1500 per 5000 ticks, or Sardaukar top-ups of 1 instead of 2.
4. The host: its computer player without rebuilding, so that lost turrets stay lost.

### 9.3 Found on the way

- **Sardaukar against light units** - section 7, risks. Rule 3 of 5.2 (count 200) rests on the second
  gun, the one for quads, tanks and buildings; against trikes and light infantry a Sardaukar is worth
  less than its price (the duel numbers there). E1-E4 should count on it: enemy trikes are the dangerous
  unit of Act I, and the E2a numbers above already carry it (enemy credits 600 instead of the band's
  median).
- **Hard difficulty and the AI build rate (existing code, not changed):** `Session::createWorld` sets
  `World::difficulty` after the World constructor has run ActivateAI, so the "UnitBuildRate × 1.5 on
  Hard" line of `ai.cpp` never applies to a campaign game (a skirmish passes the difficulty in). It
  concerns the original campaigns too, so it is the owner's call; the probe sets the difficulty the same
  way as the session, so `--difficulty hard` measures what a game does today.
- **Easy and Hard, one run each (default seed):** Easy halves the enemy's deliveries - E2a's four-squad
  assault wins at 9503 instead of 10773, and in E5 the idle player is still alive at 36000. On Hard E2a
  is Normal tick for tick (nothing in it is bought or built, and the build-rate factor above does not
  apply); E5 differs only in the prices (+25 %: 70 units instead of 86 for the same money, won at 40409).
  So Hard is not harder in E2a - a mission without an economy needs its own Hard lever (the owner's call:
  none, or a Difficulty condition in the script, extended condition type).
- **The probe's `--pilot ai`** enables the seat's own computer-player block instead of using the play-as
  constructor (5.3). In E2a and E5 the seat has nothing to build with, so the pilots used here are idle,
  rush and hold.
- **Original look:** the radar frame shows the Atreides emblem for the Emperor's seat until G8's logo
  exists; `--at X Y` does not centre the Original view (it assumes the full window), which matters for
  screenshots only.

## 10. After the owner's feedback (2026-11-23): our own maps, original-style missions

### 10.1 The map tool (`tools/mission/map_tool.py`, `tile_rules.py`, `d2kmap.py`)

```
.venv/bin/python -I tools/mission/map_tool.py build campaigns/emperor/E2V1.map.txt [--png FILE]   layout -> .MAP + check
.venv/bin/python -I tools/mission/map_tool.py check FILE.MAP [--spec SPEC] [--stage N]
.venv/bin/python -I tools/mission/map_tool.py render FILE.MAP OUT.png [--scale S]
.venv/bin/python -I tools/mission/map_tool.py stats [--stage N]      the same measurements for the original maps
```

- **A map is a hand-written layout** (`<stem>.map.txt`: plateaus as polygons or ovals with the edges that are
  cliffs, ridges as polylines, spice fields, dunes, bases, pre-placed buildings and units by TILEDATA side and
  Templates.bin group name) **plus procedural detail from a seed** (rough plateau edges, tile variants, border
  and cliff pieces, scattered decorations). The same spec always gives the same map. The statement list is in
  the tool's header.
- **How the tiles join.** The positions of the multi-tile pieces (cliff segments, rock and dune borders) are a
  table in `tile_rules.py` (reference: D2kEditor's tileset .ini block presets, MIT - facts about the tileset,
  our own code). Everything else is read from the player's own original maps when the tool runs and kept in
  memory only: which two tiles were ever neighbours (the pair table), which cliff piece follows which at what
  offset (a grammar: a cliff line is routed along the layout's polyline as a chain of pieces that the
  originals chain the same way, with proper end pieces), what lies around each piece (sand, rock, more
  cliff), and which decorations a tileset has. Rock and dune borders are chosen from the neighbourhood
  (straight, outer and inner corners, 2x2 diagonals where they fit).
  **No tile grid of an original map is copied, not even partly**; a .MAP holds tile numbers of the player's
  tileset in our arrangement.
- **The checker** (part of `build`, also `check`): every tile is one the originals use; every neighbouring
  pair of tiles occurs in an original map (all four maps: 0 unknown pairs); spice only on sand; buildings on
  buildable rock without overlap (footprints from Templates.bin), units on passable tiles; each base has room
  to build and a way to spice; a vehicle route between the bases, its length and the width of its narrowest
  point (cell-disjoint paths); and the band of the same mission number measured on the originals (size,
  buildable rock, cliffs, spice, thick spice, base distance, narrowest way).
- Engine: a built-in mission folder may hold `<stem>.MAP`; it wins over `BaseMap=` (`findBuiltinMission`,
  `MissionFiles::ownMap`). `BaseMap=` still works; no shipped mission uses it. formats_test allows `.map.txt`
  / `.MAP` in `campaigns/` only as a pair.
- Building a map needs the game data (so CI cannot rebuild them; the .MAP is committed next to its spec).
  Only BLOXBASE has been used; the other tilesets share the piece table and should work (not tried).

**Shapes (second pass, 2026-11-23).** The first layouts joined correctly but read as generated: oval plateaus
with an even fringe, short cliff "worms" in open sand, round spice fields. What the tool has for that now (the
statement list is in its header):

- **Plateaus** are polygons whose outline is bent at three scales: `lobes` (two warps of the plane, 11 and 5 cells
  wide - whole stretches of the outline move, and the cliff lines move with them), `bays` (the odd deep notch, never
  a hole inside) and `rough` (the fringe, whose strength itself varies along the outline: ragged stretches next to
  nearly straight ones). Vertices may lie outside the map, so a mass comes in over the edge; `rock ridge ... width=W`
  is a neck or spine along a line, `sand ridge` cuts a pass.
- **Cliff lines** follow the bent outline; a line that leaves the map ends open there; `ramp X,Y r=R` is a way up
  (the line stops within R cells of it and gets proper end pieces). **`tail=V:X,Y;X,Y`** lets the cliff run that
  starts or ends at vertex V go on into the sand: the chain changes from plateau cliff to sand cliff through one of
  the eight joint pieces the tileset has for it (the same tiles are in both piece groups; the grammar of either
  side is read from the originals as before). This is what gives the long lines that bound a plateau and then cut
  the desert into lanes. Sand cliffs (`cliff ...`) meander by `wiggle` cells around the line written.
- **Borders next to cliffs** are settled by a search: where a plateau border meets a cliff piece in a way no
  original has (a piece's "what lies around me" profile is only the majority of what the originals put there),
  single cells around the bad join are switched between rock and sand, one at a time, and a switch is kept when it
  leaves fewer unknown joins. All four maps: 0 unknown joins.
- **Spice** is a line with a width, uneven at two scales, with a thick core around its own line (default: a skewed
  part of the field's line; `core=all` or `core=X,Y;X,Y`). Its randomness has its own stream, so a field keeps its
  outline when the rock is edited.
- **Shape measurements** (`check`, `stats`), each beside the span of the originals of the same mission number:
  the share of cliff tiles that lie in lines of 40 tiles or more, the mean elongation of the spice fields (long
  axis over short axis, from second moments; 1 = round), and the mean fill of the rock masses (area over the area
  of the convex hull; an oval is 1). They are reported, not enforced - the picture decides, the numbers say where
  to look.
- Gameplay traps the redesign fell into, now part of the routine: after every layout change `check` (bases,
  routes, bands), the script's `at=` points against the new ground, then the probe. Two were found by the probe
  only: a cliff tail that cut our E2 plateau off from the spice below it (income halved - a ramp fixed it), and a
  tail that wrapped the E2 post so that the only ways in were a three-cell gap and the far south.

### 10.2 The maps against the originals of their stage

Measured by `map_tool.py` (originals: min .. max of the same mission number). Pictures: the lead's work folder,
`maps/out/<stem>.png` (map), `maps/out/<stem>_game.png` (in the game, Enhanced) and side by side with an original in
`maps/compare/`.

| Map | Size | Buildable rock % | Cliffs + rough % | Spice (thick) | Base distance / narrowest way | Unknown joins |
|---|---|---|---|---|---|---|
| E1V1 | 28x24 (= all M1) | 22.9 (10.6 .. 27.7) | 8.2 (7.6 .. 14.3) | 173 (71) (103 .. 208, thick 33 .. 87) | no enemy base (as M1) | 0 |
| E2V1 | 48x48 (= all M2) | 21.1 (12.2 .. 22.1) | 11.2 (10.9 .. 15.9) | 253 (58) (242 .. 376, 39 .. 117) | 49 steps / 10 (28 .. 72 / 5 .. 13) | 0 |
| E3V1 | 64x64 (= all M3) | 17.8 (10.0 .. 17.9) | 13.0 (8.4 .. 18.9) | 439 (96) (320 .. 656, 46 .. 283) | 69 / 10 (44 .. 100 / 2 .. 11) | 0 |
| E4V1 | 64x64, BLOXWAST (4096 .. 9216) | 19.6 (15.7 .. 19.8) | 12.9 (7.7 .. 15.8) | 662 (248) (433 .. 1420, 157 .. 473) | 85 / 9 (81 .. 119 / 6 .. 14) | 0 |
| E5V1 | 76x81 (4096 .. 6400 cells) | **30.6** (15.5 .. 23.3) | **13.3** (13.9 .. 17.9) | 694 (283) (549 .. 858, 180 .. 316) | 76 / 9 (73 .. 111 / 1 .. 10) | 0 |

Every value of E1-E4 is inside its band (the misses of the first pass - E5's cliff share and base distance, E3's
narrowest way, E1's thick spice - are gone). E5 as reworked on 2026-11-25 (10.5) is over on buildable rock and a
little under on cliffs: the two Harkonnen plateaus had to hold 38 buildings with room to move between them (the
owner's "proper late-campaign base"), and the hosts' plateau around the port is large too. The originals of mission
5 fit their bases on less rock because they pack them tighter and put concrete everywhere; trimming the masses
along the map edges would bring the share down if the owner finds the map too open.

Shape, the same way (the first-pass layouts in the last column):

| Map | Cliff tiles in lines of 40+ % | Spice elongation | Rock fill (1 = convex) | First pass: lines / elongation / fill |
|---|---|---|---|---|
| E1V1 | 0 (0 .. 0: no M1 map has such a line) | 1.89 (1.80 .. 2.67) | 0.75 (0.64 .. 0.77) | - |
| E2V1 | 48 (33 .. 79) | 1.75 (1.45 .. 2.37) | 0.80 (0.77 .. 0.88) | 0 / 1.24 / 0.85 |
| E3V1 | 87 (80 .. 90) | 1.89 (1.68 .. 3.11) | 0.78 (0.68 .. 0.79) | 19 / 1.23 / 0.90 |
| E5V1 | 92 (74 .. 89) | 2.13 (1.86 .. 2.00) | 0.76 (0.68 .. 0.76) | 18 / 1.14 / 0.89 |
| E4V1 (2026-11-25) | 54 (73 .. 99) | 2.24 (1.93 .. 2.19) | 0.83 (0.57 .. 0.74) | - |
| E5V1 (2026-11-25) | 83 (74 .. 89) | 2.18 (1.86 .. 2.00) | 0.86 (0.68 .. 0.76) | (the row above) |

E5 is a little over on two of them (one line more connected, fields a little longer than the three originals of
its number). What a viewer still can tell, looking at the sheets: the originals of mission 5 carry more rock along
the map edges, bounded by cliff for longer stretches, and their thick spice comes in more angular blocks; ours is
three plateaus and open desert between. The early maps (E1-E3) are closer to their originals than E5 is.

### 10.3 The missions as rebuilt

| # | Title | Model | Set-up | Sardaukar | Win / lose |
|---|---|---|---|---|---|
| E1 | The Quiet Landing | original mission 1 | Imperial yard, 4 light infantry, 2 trikes, a quad; tech 0, 2300 credits; Harkonnen scouts without a base (4 units, two hunting drops worth 250, first attack 2400) | 3 by carryall at 3200 (the original gives 3 light infantry there) | 2500 credits / neither refinery nor yard left |
| E2 | No Witnesses | original mission 2 | yard and the same 7 units; tech 1, 4000 credits; Harkonnen post: yard, barracks, refinery, 2 wind traps, 7 infantry, 5 trikes, 2250 credits; three hunting drops worth 1550 from 4000 | 3 at 5500, 2 at 11000 | post and garrison destroyed / everything lost |
| E3 | A Friend Unseen | original mission 3 | yard, 2 quads, trike, trooper, 2 infantry; tech 2, 5000 credits; Ordos base of 11 buildings, 10 units, 4000 credits, build rate 1500, first attack 5500, then every 2500 at 65 %; five hunting drops worth 3750 from 4250 (the first a raider and two infantry); an Atreides foothold as a neutral bystander (no computer player, no objective) | 4 + a quad at 6000, 3 at 12000 - only while our base stands | Ordos destroyed / everything lost (with our base gone the Ordos hunt down what is left) |
| E4 | The Evidence | original mission 4 | yard, 2 combat tanks, 2 quads, trike, 2 troopers, 2 infantry; tech 3, 5000 credits; Harkonnen base (north-east: 17 buildings - 2 refineries, 5 wind traps, a heavy factory, 3 gun and 2 rocket turrets -, 15 units, 10000 credits) and their listening post (north-west, on a plateau ringed by cliff: outpost, 2 wind traps, barracks, 2 turrets, 10 units, 3000 credits); six hunting drops worth 7070 from 7000, on the two approaches (since 10.6) | 4 at 6000, 4 at 13000 - only while our base stands | both Harkonnen sides destroyed / everything lost |
| E5 | Port of Call | Ordos 6 (the one unusual mission) | as section 4.2, on its own map: port, 2 wind traps, 5 Sardaukar among the Ordos hosts; Harkonnen camp (north-west) and base (south-west), both full bases since 10.5 | bought at the port | both Harkonnen sides destroyed / the port lost |

E1-E4 replace a lost harvester the way the originals do. The titles and briefings are ours (`*.ini`).
The story of section 2 stands; Act I is now told through four outposts instead of raids: a hidden purse
(E1), the post that counted our harvesters (E2), the Ordos kept from finishing the Atreides (E3), and the
listening post that holds what a downed carryall carried (E4: it must burn with the base that guards it).
**E4 (2026-11-25)** is an original-style mission 4 on a map of our own - not the capture of sheet 4.2: the owner wants
the unusual missions rare and later, and E5 is already the unusual one of the first five. Map: our plateau in the
south-west (comes in over the west and south edges), the Harkonnen base over the north and east edges behind a
cliff with one ramp, the post on a ringed plateau with two ways up; a long cliff from the central mesa parts north
from south; spice in stepped blocks along the lanes (`spice box`, a map-tool statement added for it). The first
tileset other than BLOXBASE (BLOXWAST / TILEATR4): 0 unknown joins, so the shared piece table holds for it.
The campaign page lists E1-E5 in this order (`AllMissionsOpen=Yes`).

Second pass (new maps), what changed in the scripts: every `at=` point was checked against the new ground (E2's
hunting parties land at 30,29 / 19,27 / 30,29; E3's second point is 36,29; E5's parties land at 48,31 and 51,41,
between the port's guard and the hosts' turrets, which stand on the rim again). **E3** was tuned towards the
originals (10.4): the Ordos attack earlier, more often and with more of what they have, and build slower; the
first hunting party is lighter, so the yard of an idle player falls at about 7500 as in A3V1 instead of 6000; the
Sardaukar come only to a standing base, and a player without one is hunted down (`Berserk` for the Ordos once our
base is gone - the original's own device, mirrored). E1, E2 and E5 keep their numbers.

E5's hold phase, changes against the prototype (the knobs of 9.2): first attacks 10000 / 8000 instead of 14000 /
12000; attack strength 100 % and 3000 between attacks for both Harkonnen sides; first drop at 2500; the eight
drops worth 14770 (band top 14870) with tanks from the third; stipend 1500 instead of 2000; Sardaukar top-ups of
1 instead of 2; the hosts do not rebuild and are a smaller base (11 buildings, 4 turrets, 8 units); the camp has
a barracks.

### 10.4 Probe results on the redrawn maps (Normal unless said; `--seed` 0, 11, 22 ... ; reports in the lead's work folder, `maps/probe/v2-*.txt`)

Pilots as before: `--pilot build [--build-limit N]` is a plain base builder (fixed build order, nearest free spot,
trains the dearest armed unit each factory offers; units guard until `--assault-from T`). It is a weak player: it
never repairs, retreats or focuses fire, and its assault walks in a trickle. It is the same pilot on our map and
on the originals, so the comparison is fair, but it does not prove a human's margin. Two additions: past its
building limit it adds a silo when the store is full (see E1 on Hard), and the report marks every lost player
harvester with the place and who hit it last ("nobody" = swallowed by the worm).

| Mission | Pilot | Ours | Originals with the same pilot |
|---|---|---|---|
| E1 | build, wind trap + refinery only (9 seeds) | won at 9611 (8 seeds), 10890 (1); first attack 4173 | A1V1 won 7140-11518 (first attack 129); H1V2 8473-11026 (4388); O1V1 6922-7199 (2256) |
| E1 | Easy (3 seeds) | won 8969-9017 | - |
| E1 | **Hard** (3 seeds) | won 13415-15477 | A1V1 12476-13424; H1V2 13547-13998; O1V1 9134-9663 |
| E1 | idle (3 seeds) | alive at 20000: the yard stands, 4 of 10 units lost | - |
| E2 | build, assault from 14000 (5 seeds) | won 3 of 5 at 19267-22339, 2 undecided at 40000, none lost, no building lost; first attack 4582 | A2V1 won 5/5 at 17059-17651 (2998); A2V2 5/5 at 17315-17923 (4526); O2V1 5/5 at 17411-37699 (6383); H2V1 won 2, lost 2, 1 open; O2V2 lost 5/5 |
| E2 | build, assault from 9000 | won 4 of 5 at 13811-17795, 1 undecided | A2V1 won 5/5 at 11715-12083 |
| E2 | idle (3 seeds) | lost at 23015 and 24295; one seed has three units and no building left at 30000 | A2V1 lost at 16017-16033 (one seed alive at 30000) |
| E2 | Easy / Hard (3 seeds) | Easy won 3/3 at 18179-21299; Hard won 2 (18419, 18499), 1 undecided | - |
| E3 | build, assault from 16000 (5 seeds) | never decided by 45000 (no run lost); first attack 4839-4867 | never won: A3V1 lost at 20177-30609 (4857-4931); O3V2 19685-22085 (3919-4285); H3V1 18163-35635 (5174) |
| E3 | enemy army value at 5000 / 10000 / 15000 | 3120-3470 / 3560-3870 / 5030-5080 | A3V1 3050 / 3400 / 3810; O3V2 4550 / 3500 / 4540; H3V1 3970 / 4210 / 4550 |
| E3 | idle (3 seeds) | first building lost 7340-7660, lost at 11383-11543 | A3V1: 7717, lost at about 10950 |
| E3 | Easy / Hard (3 seeds) | Easy won 3/3 at 23029-23397; Hard won 2 (29205, 30421), 1 undecided | - |
| E5 | idle (9 seeds) | lost at 10671-20520 (median 12482); first attack 2876 in every seed | H5V1 lost at 8099-10899 (first attack 2150) |
| E5 | hold, assault from 30500 (9 seeds) | won 8 at 39619-49513, 1 undecided at 60000; no building lost | first-pass map: 9/9 at 38051-49059 |
| E5 | hold only from tick 9000 (a late buyer) | won 5, **lost 4** (10132-12280) | first-pass map: won 6, lost 3 |
| E5 | Easy / Hard (3 seeds) | Easy won 3/3 at 40323-41475; Hard won 3/3 at 41363-59715 | - |

Reading:
- **E1 on Hard** (the first pass reported "not won by 20000"). Nothing was wrong with the mission: on Hard the
  wind trap and the refinery cost 2250 of the 2300 credits, one refinery stores 2000, so the purse stops at 2144
  under a quota of 2500 until a silo is built - and the pilot was told to build two buildings only. The original
  first missions stop at the same 2144 with that pilot (A1V1, H1V2, O1V1, three seeds each). With the silo the
  pilot wins all of them; ours a little later than the latest original (worm and scouts cost it one to three
  harvesters a run, as in the originals: three per run in A1V1). A draft of the redrawn map had the south-eastern
  scout rock five cells from the spice - its trike shot every harvester; the rock and the field were moved apart.
- **E2** sits between A2V1 and H2V1. An attacker at 14000 wins 3 of 5 (5 of 5 on the first map: the redrawn post
  has a corner entrance and a ramp where the old one had an open side, and the pilot's assault walks in as a
  trickle - its undecided runs bleed out there), an early one wins 4 of 5 (2 of 5 before); no run is lost (on
  Hard one was).
- **E3** against the originals, which was the open point: the idle player now dies when A3V1's does (11400 against
  10950; the yard at about 7500 against 7717), and the Ordos army is inside the reference curves at 5000 and
  10000 and 11 % over the highest at 15000 (it was 29 % over). The build pilot loses no run in 45000 ticks where
  it loses every run on the originals - it also never wins on Normal; on Easy it wins every time.
- **E5**: the first shot comes at 2876 in every seed (the first map's parties went for a turret first in some
  seeds: 3318-8918), the idle player dies in the same window as before, a buyer from the first minute holds, a
  late one loses four runs in nine. Length 40-50k ticks, at the long end of the plan.
- Knobs for the owner's rounds, unchanged in kind: E2 enemy credits and the post's garrison; E3 the Ordos attack
  interval (2500) and strength (65 %); E5 the stipend and the drop schedule.

### 10.5 E4 built, E5 reworked after the owner's play-test (2026-11-25)

What changed is listed one point at a time at the top of this document. Reports: the lead's work folder
`emperor/e45/probe/` (E5: `v7/`, E4: `e4v2/`, the original missions of stage 4: `ref/`); overview pictures
`emperor/E4V1-overview.png`, `emperor/E5V1-overview.png` (Enhanced, the whole map revealed).

**E5 against H5V1** (the reference's enemy is the Emperor + Ordos seat; values as in 9.2):

| | E5 (2026-11-25) | E5 before (dev, same probe) | H5V1 | Band 5 |
|---|---|---|---|---|
| Map | 76x81 | 68x76 | 70x80 | 4096-6400 cells |
| Enemy buildings / of them turrets | 38 / 9 (camp 16, base 22) | 13 / 4 | 35 | core 18 (18-29), turrets 7 (6-12) |
| Enemy army at the start | 31 units / 8720 | 33 / 6470 | 39 / 8200 (tick 1000) | 39 (15-41) / 6450 (3080-7800) |
| Enemy credits | 6000 + 9000 | 3000 + 8000 | 8001 | 15000 (8000-17000) |
| Enemy computer players: first attack / between / strength / build rate | 6000 / 4000 / 85 % / 1000 (camp), 5000 / 3500 / 85 % / 850 (base) | 10000 / 3000 / 100 % / 700, 8000 / 3000 / 100 % / 600 | 8000 / 8000 / 30 % / 1000, 1000 / 2000 / 100 % / 600, 10000 / 7000 / 30 % / 850 | 14000 (1000-15000) / 3000 (2000-7000) / 60 (30-100) / 600 (600-1700) |
| Hunting drops | 6, worth 9700, 2500-20500, on the approaches | 8, worth 14770, inside the walls | 9 | 9 (6-10) / 10420 (5540-14870) |
| Enemy army value, idle player: 5000 / 10000 / 20000 | 12120-12320 / 16540-17500 / 17620-22120 | - | 11880 / 18710 / - | - |

Probe runs, six seeds each (0, 11 ... 55), Normal:

| Pilot | E5 now | E5 before (dev) |
|---|---|---|
| idle, 30000 ticks | first damage to us 10387-21482; lost 1 of 6 (21594), the other five still standing at 30000 - the hosts take the waves | lost 6 of 6 at 11863-20006 |
| hold (buys from the first minute), assault from 36500 (after the second heavy lift) | won 4 of 6 at 50051-57593, lost 2 (26079, 48448); first damage 10389-16605 | assault from 30500: won 5 of 6 at 39619-49513 |
| hold from tick 9000 (a late buyer), 30000 ticks | 6 of 6 standing; first damage 10535-17089 (one seed never) | (9 seeds, earlier map) won 5, lost 4 |
| hold, assault from 24500 (the first heavy lift) | v6, 8 drops then: won 3, lost 3 - the crude pilot leaves the port bare | - |

Reading:
- The bases are what the owner asked for, and they work as an economy: no building sold or lost before tick
  30000 in any run, purse never under 13000, 1500 harvested per 1000 ticks, missile tanks on the build list, an army
  worth 20800-24800 at its height (H5V1's reaches 18710 at 10000 and has no ceiling once the player is dead).
- The weight moved from the drops to the marches, and from the hold phase to the attack phase. The Harkonnen choose
  whom to attack by the original rule (most objects for the distance, a side without a computer player counted four
  times): the hosts, with their new factory and guard, draw most marches, so an idle player is rarely reached, while a
  player who buys a lot becomes the target (the early buyer is hit sooner and lost two runs; the late buyer none).
- Destroying two full bases takes long: 50-58k ticks with the probe's trickle assault (planned 35-45k). A human who
  masses the heavy lifts should be faster; if not, the knobs are the lift (more or earlier) and the bases' build
  rate.
- What changed in tuning, for the record (one class per step): drops on the approaches; bases with 650 / 600 build
  rate and 70 % strength drew everything on the hosts (idle never lost, enemy army 25000, the Harkonnen sat on 22000
  credits); 100 % lost every hold run; 85 % with build rates 1000 / 850, six drops and slower hosts is the state
  above.

**E4 against the originals of stage 4** (pilot `build`, assault from 18000, five seeds; idle 30000 ticks):

| | E4 | A4V1 | H4V1 | O4V1 |
|---|---|---|---|---|
| build pilot | never won; lost 4 of 5 at 37879-41303, one still running at 45000 | never won; lost 2 of 5 at 30081-32640 | lost 5 of 5 at 13827-21779 | lost 5 of 5 at 14069-19685 |
| first damage to us | 7506-7518 | 10532 | 2942 | 8998-10457 |
| first building lost (build pilot) | 21345-21355 | 11465-16955 | 10540-10961 | 13009-13264 |
| idle | lost 3 of 5 at 21191-27399, two standing at 30000 | lost 4 of 5 at 19082-26384 | lost 5 of 5 at 10051-11347 | lost 5 of 5 at 14069-23717 |
| enemy army value (start, highest by 30000 idle) | 3630, 10990-13140 | 1070, 7000-8160 | 150, 14560-17500 | 2690, 13420-16940 |
| player income (build pilot, per 1000 ticks) | 217-285 | 387 | 52 | 5 |

- The probe's builder wins no mission 4 of the originals, and none of E4 either (on Easy neither: still running at
  50000 in 2 of 3 seeds, lost 1); it takes the listening post in every run and then bleeds against the base. E4
  sits at the A4V1 end of the stage - later contact and a longer life than H4V1 and O4V1 - which is where the
  eight Sardaukar and the starting tanks put it. Enemy credits went from 6500 to 9000 (the band median) after the
  first probe, where the idle player survived four seeds in five.
- The player's income is lower than A4V1's: the hunting drops north of our plateau land on our nearest spice and
  kill harvesters (4-8 a run). Knob if the owner finds the economy thin: that drop point, or a richer field south of
  the central cliff.
- Owner's rounds: E4 enemy credits and the drop schedule; E5 as in the reading above.

### 10.6 E4 made harder after the owner's play-test (2026-11-26)

The owner found E4 "a bit easy"; the probe of 10.5 had it at the A4V1 end of the stage. Reading the probe rows and the
computer player showed why: up to tick 18000 the Harkonnen lost no units except the hunting drops - **their regular
attacks went out empty**. Two causes, both in the mission data (no code change):

- **The home guard took everything.** Our AI blocks left `GuardBase` at the engine default (on) and `GuardGroupSize`
  at its default 1000. The base's defend area then wants sqrt(base area) x 1000 strength (MonitorGroups, ai.cpp ~1271;
  about 19000, i.e. some thirty tanks), and DoDefendChecks moves every new unit into the defend group until it has it;
  DoAttackBuildings splits its share off the (empty) new-units group. With `GuardGroupSize = 250` (as in E5) a small
  guard stays home and the rest marches.
- **The base was short of power** (1020 for 1065 with the first draft of this pass; three wind traps for a heavy
  factory, a light factory, a refinery, a barracks, an outpost, a silo and turrets before it), so it built slowly.

What changed (`E4V1.mis.txt`, `E4V1.map.txt`; all values inside the band of mission 4 in 5.1):

| | E4 before (10.5) | E4 now | Band 4 |
|---|---|---|---|
| Harkonnen base | 12 buildings: 3 wind traps, refinery, silo, 2 gun turrets ... | 17: 5 wind traps, 2 refineries (no silo), 3 gun turrets (one over the ramp), 2 rocket turrets | with the post: core 16 (12-16), turrets 7 (2-8) |
| Power, base / post | 1020 / 1065 (short) / 600 / 455 | 1164-1214 / 1050 / 600 / 455 | - |
| Enemy start army | 23 units / 3630 | 25 / 5030 (2 more combat tanks at the base) | 23 (9-27) / 2810 (1070-5260) |
| Enemy credits | 7000 + 2000 | 10000 + 3000 | 9000 (5000-15000) |
| Base AI: first attack / between / strength / build rate | 6000 / 8000 / 50 % / 800 | 5000 / 8000 / 50 % / 700, home guard 250, tanks first (priority 3, quads 2) | 7000 (5000-9000) / 8000 (8000-9000) / 40 (30-50) / 700 (700-800) |
| Post AI | 9000 / 9000 / 30 % / 800 | 7000 / 8000 / 40 % / 700, home guard 250 | (as above) |
| Hunting drops | 6, worth 7070, from 7000; at 25,62 and 10,40 (on our nearest spice) | the same six, at 31,61 (the sand pocket south-east of our plateau, at the foot of its back way up) and 22,37 (the gap between the two cliffs north of our field) | 6 (3-7) / 6700 (1200-8770) |

The player's side is unchanged (yard, nine units, 5000 credits, eight Sardaukar). The first contact is still the
south-eastern drop at 7000 (first damage 7592-7594); the post's first march (3 infantry) follows at about 8300 and the
base's at about 13600, growing with every interval.

Probe (pilot `build`, assault from 18000, 45000 ticks; idle 30000; six seeds 0, 11 ... 55; Normal). Reports: the
lead's work folder `emperor/e45/probe/e4v3/` (`before/` = dev before this pass, same probe; `after/` = now; the
originals of stage 4 in `ref/`, five seeds):

| | E4 before | **E4 now** | A4V1 | H4V1 | O4V1 |
|---|---|---|---|---|---|
| build pilot | lost 5 of 6 at 37879-43047, one still running at 45000 | **lost 6 of 6 at 26599-33031** (median 27679) | never won; lost 2 of 5 at 30081-32640 | lost 5 of 5 at 13827-21779 | lost 5 of 5 at 14069-19685 |
| first building lost (build pilot) | 21346-21355 | **16975-21418** | 11465-16955 | 10540-10961 | 13009-13264 |
| idle | lost 3 of 6 at 21191-27399, three standing at 30000 | **lost 6 of 6 at 17143-17847** | lost 4 of 5 at 19082-26384 | lost 5 of 5 at 10051-11347 | lost 5 of 5 at 14069-23717 |
| enemy army value: start, highest by 30000 idle | 3630, 10990-13140 | **5030, 14640-19240** | 1070, 7000-8160 | 150, 14560-17500 | 2690, 13420-16940 |
| player income (build pilot, per 1000 ticks) | 217-289 | 125-254 | 387 | 52 | 5 |
| player harvesters lost (build pilot, per run) | 4-8, most to the drops on the northern field | 3-6, early ones to the post's infantry and the worm, the rest when the base falls | - | - | - |

Easy / Hard (build pilot, three seeds, 50000 ticks): Easy lost 3 of 3 at 27831-31255, Hard 3 of 3 at 26247-28151 (the
probe's builder wins no mission 4 of the originals either, on any difficulty).

Reading:
- E4 now sits between A4V1 and H4V1 / O4V1 on every line the probe measures: the idle player dies a little before
  A4V1's and well after H4V1's; the build pilot holds a little shorter than in A4V1 and much longer than in H4V1 /
  O4V1; the Harkonnen army reaches H4V1's size. The early game is unchanged, so a player who builds defences at the
  two approaches has the same first 7000 ticks as before; the pressure comes from regular marches from tick ~8300 on.
- The enemy army now tops the references a little (up to 19240 against H4V1's 17500) and the start army is near the
  band's top (5030 of 5260). If the owner finds E4 too hard: the base's `UnitBuildPriority[10]` (tanks first) is the
  softest knob, then the attack strength (50 / 40), then the credits.
- Selling: the base has 115-170 power to spare and the post 145; the two purses together never fall under 6800
  before tick 30000 in the twelve runs (the post, without a refinery, spends its own down to almost nothing, but its
  power is never short), so the ported DoOverrides rule (power short and under 400 credits) cannot fire, and no
  Harkonnen building is lost or sold in the idle runs before our side is gone; game_test asserts 100 spare for both.

### 10.7 E5 "The Smugglers' Den" (owner-approved design 2026-11-26)

Reports: the lead's work folder `emperor/e45/probe/e5den/` (one file per variant and seed, `summary.txt` the table
below); overview picture `emperor/E5V1-overview-den.png` (Enhanced, whole map revealed). Files: `E5V1.map.txt` (the
mesa and the den), `E5V1.mis.txt` (side 5, the den's events, the engineer), `E5V1.ini` (one briefing sentence,
messages 9017-9022).

**What was built.**
- *Map.* The small mesa in the middle (35..43 x 39..46) became a plateau of about 15 x 8 buildable cells (31..46 x
  38..44): cliffs on its north and south sides, open rock slopes in the east (towards the port; it touches the foot of
  the port's western slope) and the west (towards the Harkonnen). Smugglers (side 5): outpost 39,39, repair pad 34,41,
  wind trap 42,39, medium turrets 45,41 (east gate) and 31,42 (west gate), walls beside each turret (45,39-40/42 and
  31,41/43/44), guards: 2 quads, 2 troopers, 3 light infantry (worth 1130). `check`: 0 errors, 0 warnings, 0 unknown
  joins; routes unchanged in kind (port - camp 77 steps / narrowest 9, port - base 76 / 10, camp - base 65 / 9, port -
  den 21 / 8). Rock share 32.3 % (was 30.6; the band of mission 5 is 15.5-23.3, see 10.2).
- *Neutral, the original way.* Side 5 has no computer player; diplomacy: neutral to and from every House (Atreides 5's
  smugglers are the model: neutral to the player, Tile Revealed inside their compound -> Allegiance both ways). Two
  devices make them fight: the engine's own rule (a shot at a neutral side makes the shooter's side its enemy, both
  ways - `World::breakAlliance`, also on an engineer capture), and Tile Revealed at the den's centre (38,41, inside the
  walls) -> Allegiance 5<->3 enemy + message 9018. Revealing the east gate (45,40) shows the warning 9017. The centre is
  under the shroud at the start (game_test).
- *Surrender.* Condition Units Destroyed (side 5) while neither flag is set -> Change Owner (event 62, an empty filter =
  every building of side 5) to side 3, Set Cash add 2500 (the extended Set Cash; Transfer Credits only moves money
  between spice and cash, see G4), message 9019 ("The smugglers strike their colours."), flag `den_ours`. Note: the
  engine counts a side's units once per 16 ticks and dying infantry stays a unit for its death animation, so the
  surrender comes up to ~150 ticks after the last shot.
- *The race (13500 = 9:00).* Den still the smugglers': a carryall lands a garrison for the Harkonnen camp (side 1: 3
  troopers, 2 light infantry, a quad, deploy guard) at 38,41, the den's buildings go over to side 1 (Change Owner) and
  the smugglers become the Baron's allies (Allegiance 5<->1 and 5<->4 ally, 5<->3 enemy), message 9020, flag
  `den_lost`. The guards stay smugglers on purpose: Change Unit Owner (event 52) kills infantry instead of handing it
  over, as the original does - tried first, it killed five of the seven. Den ours: the same carryall lands an assault
  party (2 Harkonnen combat tanks, 3 troopers, a quad; deploy guard, so they fight what stands at the landing, our den)
  and message 9021. An outpost an engineer took early stays ours either way. Walls do not count for Base Destroyed, so
  a Harkonnen-held den adds four buildings + 2 turrets to what the player must destroy (or capture) to win.
- *The Guild's technician (6000 = 4:00).* Change Starport Unit puts the engineer into slot 2 (light infantry), stock 1,
  message 9022 ("The Guild offers one technician. No refunds."). While it is listed, every tick: stock capped at 1 (at 0
  while it sits in the order, so an unpick gives it back), price set to 1000 (template cost 400). Bought (stock 0 and
  none in the order - extended condition 24 Starport Pick, which `mis_tool.py` now names like 22) -> the light infantry
  gets slot 2 back. The script runs before the stock rule in a tick, so a re-roll can show stock 2 / the re-rolled price
  for that one tick (25 % every 1500 ticks); the next pass puts both back (game_test checks that it never lasts two
  ticks).
- *Capturing.* The den's outpost and the Harkonnen heavy factories carry the engineer flag (0x400); game_test: an engineer of ours takes a side-4
  heavy factory; the Emperor (tech 4) then builds the Harkonnen combat tank and a harvester there (no missile tank:
  that needs a research centre and the upgraded factory of the player's own side; no refinery, so the harvester is
  useless). The den's outpost gives radar to its owner (with power: the den's wind trap comes with it).
- *Briefing* gains one sentence of our own about the den and that the Baron has noticed it too; the rest unchanged.
- *game_test* (E5 block "smugglers' den"): the den's four building kinds and seven guards, no computer player, neutral
  both ways; no refinery for the player or in the den, nothing buildable for side 3; engineer flags; the captured heavy
  factory; inside the walls -> enemies both ways; (a) last guard dead -> outpost, repair pad, wind trap, 2 turrets ours
  and +2500, then the 13500 carryall comes for our den and side 1 gets nothing; (b) at 13500 the four kinds go to side
  1, the 7 guards stay smugglers allied to both Harkonnen sides and hostile to us, no late surrender to us; (c) the
  engineer: slot, stock 1 at 1000 through two re-rolls, pick, purchase, slot back, exactly one engineer lands.
- *Computer players (the E4 "home guard" trap).* The two Harkonnen blocks already had `GuardGroupSize = 250`; the Ordos
  hosts had the engine default 1000 and now have 250 too. A temporary log in `doAttackBuildings` (removed) shows what
  the marches really carry: the Harkonnen send **0-4 units** per march (and some empty ones) every 3500-4000 ticks, one
  of 12 once; the 31 pre-placed units stay for the whole game in the base group (task "base"; side 4: 17, side 1: 14),
  and attack groups are split only from the new-units group. The Ordos send 0-1. So the "regular ground attacks" the
  owner asked for in his 2026-11-23 play-test are thin - an open point below, not changed here.

**Probe** (Normal, seeds 0, 11 ... 55; "before" = dev's E5 with the same build; hold = buys from the first minute, assault
from 36500; early / late = hold + `--strike-side 5` from 3000 / 10500):

| Variant | Result (6 seeds) | First damage to us | Den |
|---|---|---|---|
| before, idle, 30000 ticks | 1 lost (21594), 5 standing | 10387-21408 | - |
| den ignored, idle, 30000 | **6 lost at 17908-22600** | 10704-17676 | Harkonnen 6 of 6 |
| before, hold | won 4 at 50051-57593, lost 2 (26079, 48448) | 10389-16605 | - |
| den ignored, hold | won 5 at 52514-59331, lost 1 (41213) | 12287-18584 | Harkonnen 6 of 6 |
| den taken early, hold | won 4 at 48339-55875, 2 undecided at 60000, none lost | 3260-3621 (the den's guards) | ours 6 of 6, at 4558-6860 |
| den taken late, hold | won 3 at 47913-52163, 2 undecided, lost 1 (31597) | 10716-11167 | ours 5 of 6 (11690-12243), Harkonnen 1 |

Reading:
- **Ignoring the den still works for a buyer** (5 of 6 won, the "before" mission 4 of 6). An idle player now always dies
  at ~18000: the Harkonnen den sits 15 tiles from the port, and with its four buildings and the Baron's garrison the
  marches turn on the port (before, the hosts drew them).
- **Taking it is cheap and safe early**: the hold army takes the den by 4558-6860 in every seed, before the first
  Harkonnen march; late (from 10500) it wins the race 5 times of 6.
- **Shorter?** Barely with this pilot: early 48-56k against 50-58k. The probe uses none of what the den gives - radar,
  repairs, the engineer (a captured heavy factory: tank production) - and the trickle assault is the bottleneck; the
  2500 cash buys about a dozen more units. In the probe the den is lost to the Harkonnen marches by ~25000 when nobody
  repairs or defends it (it lies on their way to the port). A human who masses the lifts and keeps the den should be
  faster; that is the play-test's question.
- First tries that were changed: Change Unit Owner for the guards (killed the infantry, see above); the den drop with
  deploy "hunt" (the band check of game_test counts every enemy hunting delivery as part of the fixed schedule - a
  conditional one is "guard" now); a probe pilot that left the army at the den (lost 2 of 6 early runs with the port
  bare - the strike now walks back).

**Open points for the owner's play-test.**
1. The race time (13500) and the den's garrison (7 guards, 2 turrets): too easy / too hard to take before 9:00?
2. The cash cache (2500; the agreed range was 2000-3000) and the engineer's price (1000).
3. The idle player now loses at ~18000 when the Baron holds the den - fine for a mission that asks you to act, or should
   the sold den be weaker (no turrets for the Harkonnen, or a later race)?
4. ~~The Harkonnen marches are 0-4 units~~ - **done (10.8)**: one Harkonnen march about every 3500 ticks from ~7:15 on,
   4-8 tanks each and growing, aimed at the port.
5. Smugglers' colours: side 5's buildings are drawn in the smugglers' house colour; the den walls go with the buildings.

### 10.8 E5: regular Harkonnen ground attacks (2026-11-26)

The owner's play-test of 2026-11-23, point (2): "the Harkonnen attack too little apart from the carryall drops - more and
regular ground attacks from their bases". 10.7 measured 0-4 units per march. Reports: the lead's work folder
`emperor/e45/probe/e5waves/` (`before/` = dev before this pass, `after/` = now; `summary.txt` per folder lists every
march as tick:side:units>target side, `waves.txt` the tables below). Files: `E5V1.mis.txt` only (no code change).

**Why the marches were small** (ai.cpp, the ported AI; private notes/ai.md):
- *A march only takes new units.* DoAttackBuildings splits AttackBuildingStrength % of the **new-units group** off into an
  attack group. Units placed on the map go into the **base group** (task 2) at ActivateAI and never leave it (its
  default task only answers attackers) - the 31 pre-placed Harkonnen units stayed home all game. The original's only
  way out is `FreePercentage` (ActivateAI frees that share of the base group; H4V1 / A4V1 use 100 with GuardBase 0).
- *The home guard eats first.* With GuardBase on, DoDefendChecks tops up the base's defend group from the new-units
  group every 100 ticks (up to 20 % of its want each time; want = sqrt(base area) x GuardGroupSize); with 250 it held 4-5
  tanks and refilled after every loss, so a march found 0-4 units left.
- *Slow production with a full purse.* One unit per UnitBuildRate calls (850 / 1000) while the purse stood at 19000-24000;
  about one unit per 1000-1500 ticks per base actually came out.
- *Target:* not the cause - GetBestSideToAttack scores a human side x4, so every march but the ones after our side is
  nearly gone goes for side 3 (the port, AttackBuildingPriority 40); the route crosses the hosts' base, so the Ordos
  take part of every march.

**What changed** (all values inside band 5 of 5.1; game_test's `inBand` unchanged):

| | before (10.7) | now |
|---|---|---|
| Base (side 4): first attack / between / strength / build rate | 5000 / 3500 / 85 % / 850 | 10000 / 7000 / 75 % / 800 |
| Camp (side 1) | 6000 / 4000 / 85 % / 1000 | 15000 / 7000 / 75 % / 950 |
| Both: home guard (GuardGroupSize) / timing random | 250 / 25 % | 150 / 10 % (the bases march in turn) |
| Growth | - | Set Build Rate at 21000 (650 / 800); Set AI Property at 30000: AttackBuildingStrength 100 (the whole share of new units) |
| Hunting drops (6, band 6-10 / 5540-14870) | 9700 | 9200: the last (20500) is a tank + a missile tank + 2 troopers instead of 2 tanks + a siege tank + 2 troopers |

Tried and dropped: `FreePercentage` (25-50) on the base and the camp - the pre-placed army would march, but its
splinter size goes through the original's unsigned random factor (CreateSplinterGroup, private notes/ai.md 4), so in some
seeds it frees the whole base group: a first march of 14-17 units at ~7:00 that overran the hold pilot (seed 11). Faster
building (550 / 700) as a second growth step made the bases too strong for the probe's assault; the Ordos built faster
(1100, 4000 credits) kept the idle player alive; lighter drops 4 and 5 left the idle player alive in half the seeds.

**Marches** (tick ranges and units over six seeds; strength = the AI's own HP x weight sum, a combat tank ~1300-1700):

| | before, hold | now, hold |
|---|---|---|
| Base march 1 | 11916-12575, 2-4 units (str 4105) | **10900 (7:15), 3-5 (6703)** |
| Base march 2 | 15623-16361, 1-4 (3554) | **18180-18461, 4-6 (9358)** |
| Base march 3 | 19193-20560, 2-4 (5456) | **25530-26022, 5-7 (10009)** |
| Base march 4 | 22798-24690, 3-4 (4905) | **32880-33724, 7-8 (13360)** |
| Camp march 1 | 10960-15564, 1-12 (median 1) | **14550, 11-15** (the Baron's den garrison goes along; 3-6 when the den is ours) |
| Camp march 2 | 15760-20486, 2-13 (the garrison) | **21830-22250, 3-7 (7304)** |
| Camp march 3 / 4 | 2-3 / 3-4 | **3-5 / 4-6 (8004 / 8654)** |
| Marches up to 37000 | 14, every ~1800-4000, median 3 units | **8, every ~3500 (alternating), median 5-6** |

Before, the base marched twice as often with a third of the units; now each march is a real one, the waves grow, and
both bases' marches target the port (side 3) in every hold run until the probe's own assault from 36500.

**Probe** (Normal, seeds 0, 11 ... 55; idle 30000 ticks, hold = buys from the first minute and assaults from 36500,
60000 ticks; early = hold + `--strike-side 5 --strike-from 3000`):

| Variant | before (10.7) | **now** |
|---|---|---|
| idle (den sold at 13500) | lost 6 at 17908-22600 | **lost 5 at 18351-23798**, one standing (seed 0: the marches stall in the hosts' base, and from 24000 the heavy lift keeps an idle port alive; seeds 66 and 77: lost at 17844 / 22976) |
| hold (den ignored) | won 5 at 52514-59331, lost 1 (41213) | **won 4 at 51651-57689, lost 1 (41015, after the probe's assault failed), 1 undecided at 60000** |
| early (den taken) | won 4 at 48339-55875, 2 undecided | **won 5 at 49043-58755, lost 1** (22595: the pilot lost its whole strike force at the den - 0 units at 11000 - in that seed) |
| first damage to us, idle / hold | 10704-17676 / 12287-18584 | 14943-17719 / 13117-17730 |

Reading:
- The den race and the drops work as before (den sold at 13500 when ignored, ours at 4700-5452 when taken early; the
  six drops land on the two approaches). The hold pilot still wins most seeds; it now loses or stalls only when its own
  assault from 36500 fails against the full bases (the probe's assault, not the marches, decides those runs).
- If the owner finds E5 too hard now: the softest knob is the Set AI Property step at 30000 (drop it), then the 21000
  build-rate step, then the strength (75). Too easy: the base's TimeBetweenBuildingAttacks (7000 -> 6000) or the 21000
  step earlier.
- game_test (E5 block "marches"): the AI fields above; on the real mission no side-4 unit marches before 9500 and at
  least three march by 11500; the build rates at 21001 and the strength at 30001.

## 11. Missions E6-E9 (design 2026-11-26)

**Design (E6 since built: 11.3 "As built").** It replaces the E6-E9 sheets of 4.2 and the E6-E9 rows of 4.1
(written for reused original maps) and is made from the owner's requirements of 2026-11-26 (top of this document).
The method is section 10's: a map of our own from a `.map.txt`, a script from a `.mis.txt`, text in the `.ini`, the
band of the mission number, the probe, then the owner. Conventions as in the rest of the document (ticks; 1500 ticks
= one minute on the mission clock; side numbers are .MIS side slots). **Coordinates are cells of the layouts
sketched here - starting points for the `.map.txt`, not measurements:** every `at=` of a script is checked against
the built ground, then probed (10.1 "Gameplay traps"). Facts about the engine were read from the sources and the
owner's Templates.bin on 2026-11-26; the probe numbers of the originals were measured the same day (11.2).

### 11.1 Overview

| # | Title | Map (tileset) | Player | Enemies (allies) | Sardaukar arrive | Special mechanic (the original device it follows) | Win / lose | Band | Ticks |
|---|---|---|---|---|---|---|---|---|---|
| E6 | Bought and Paid For | 80x80 (BLOXBGBS) | tech 5, 6000 credits; yard, 12 units | Ordos x2; Mercenaries, who change paymaster | 3 at the start, 4 by carryall at 6000; for hire at the port once it is ours | a port to take intact and keep (the capture of Ordos 4 / Atreides 5, the "must stand" of Ordos 6); one capture turns a third force from threat to help (Harkonnen 8) | both Ordos bases destroyed and the port ours / the port destroyed; everything lost | 6 | 40-50k |
| E7 | The Pact | 80x80 (BLOXTREE) | tech 6, 5000; yard, **Imperial palace**, wind trap, 12 units | Ordos x2; Atreides x2 - allies first, enemies after the ultimatum | trained at the barracks under the palace; 3 by carryall every 6000 | **the ally turns** (the family of Ordos 7-9's mercenaries, with the sign reversed): ultimatum, two minutes on the clock, war | Ordos and Atreides destroyed / the palace destroyed; everything lost | 7 | 50-65k |
| E8 | Throne on the Sand | 84x100 (BLOXBAT) | tech 7, 7000; yard, wind trap, 14 units | Harkonnen x2, Atreides (hired Mercenaries) | starport list; the palace lands at 12:00, then barracks and guard drops | **the hired ally quits when bloodied** (Ordos 7-9); **a palace kill takes one House out of the war** (Harkonnen 8) | Harkonnen destroyed / the palace destroyed once it has landed; everything lost | 8 | 55-70k |
| E9 | The Lion Throne | 100x110 (BLOXBGBS) | tech 8, 7000; full base around the palace, 16 units | Harkonnen x2, Atreides, Ordos - nobody else is left | all three: carryall, starport, barracks + guard drops | none: the final stand with a visible clock to the joint assault, then the counter-attack House by House | all four enemy sides destroyed / the palace destroyed; everything lost | 9 | 80-110k |

- **Story after E5** (section 2.2, unchanged in substance): the Ordos sell what they saw at the Guild's port and
  lease their own port to a mercenary company - the Emperor takes it (E6). With the proofs before the Landsraad
  nothing is left to hide: the palace lands under the Duke's "protection", the Ordos expedition is broken together,
  and the Duke, who has read the orders to disarm him next, strikes first (E7). Duke and Baron sign a pact paid with
  the Baron's gold; the court goes to meet them and breaks it at the Baron's palace (E8). Every House left closes on
  the palace, which now stands in the open on the rock of the first hidden outpost (E9).
- **The thread of Acts II-III is that allegiance is for sale.** E6: a force you buy (enemy to ally, by a capture).
  E7: an ally who sells you (ally to enemy, announced). E8: a hired ally who walks away (it goes home, by its
  losses) and an enemy pact you can cut (one House stands down, by a kill). E9: nobody left to buy.
- **Curve:** E6 at the band's median with one objective that must not be shelled; E7 comfortable for the first half
  (an ally in the field) and sharp at the turn; E8 in the upper half of its band with early landings, as every
  original mission 8 opens; E9 at the top of its band on every line.
- **Length:** 225-295k ticks for the four (63-82 minutes at GameSpeed 100; 3.1-4.1 hours at the default speed).
- Files: `campaigns/emperor/E6V1.*` ... `E9V1.*`; names `The Hidden Hand - Mission 6: Bought and Paid For`,
  `... 7: The Pact`, `... 8: Throne on the Sand`, `... 9: The Lion Throne` (11.7).

### 11.2 Rules for all four missions

**What the Emperor builds.** Replayed over Templates.bin with the rule of `World::updateIcons` (production.cpp) for
house 3; stock data, no `[Vars]`:

| Tech (mission) | New on the building list | New on the unit lists | Notes |
|---|---|---|---|
| 5 (E6) | starport (needs an outpost and a heavy factory) | siege tank (heavy factory upgraded once) | below it everything of 1.1: concrete, wind trap, refinery, silo, barracks, light factory, outpost, wall, Imperial heavy factory, repair pad, research centre, gun turret; light infantry, trooper and engineer (barracks upgraded), trike, quad (light factory upgraded), harvester, combat tank (the Harkonnen one), MCV (upgraded factory **and** a repair pad), missile tank (upgraded factory and research centre). **Carryalls only from the starport** - there is no high-tech factory |
| 6 (E7) | yard upgrade (1000) gives the large (rocket) turret and large concrete | **Sardaukar** (120) on the barracks strip while the side owns an Imperial palace | the thumper is a multiplayer-only template: not in a campaign game |
| 7 (E8), 8 (E9) | nothing | nothing | no template of house 3 has tech 7 or 8; the level matters for the enemy and for captures |

- **Never on the lists:** the Imperial palace (tech -1), the high-tech factory and the House palaces (they want a
  House's own yard), Devastator / sonic tank / deviator (they want that House's heavy factory), air strike, palace
  weapons. The Emperor has **no superweapon of his own** in any mission.
- **By capture (the stock quirk of 1.1, replayed the same way; nothing in E6-E9 needs it, nothing forbids it):** a
  Harkonnen palace gives the Death Hand (tech 7), an Atreides palace the Fremen (6), an Ordos palace the saboteur
  (5); a House's heavy factory plus any research centre gives that House's tank at tech 6 (Devastator, sonic tank,
  deviator); a House's construction yard puts its high-tech factory and its palace on our building list (carryalls;
  with an Atreides yard, after the upgrade, the air strike). E8 points the player at the first of these.
- **The palace** (IMPERIAL PALACE: 6000 hit points, power 50, 3x3, no weapon) is pre-placed in E7 and E9
  (`building 3 imperial_palace`) and landed by the script in E8. It is the lose condition of all three.
- **Sardaukar at the starport** go into **slot 0 (the trike's)**, not into the carryall's slot 7 as in E5: from E6 on
  the player harvests, and the port is his only source of carryalls. Slots: 0 trike, 1 quad, 2 harvester, 3 combat
  tank, 4 MCV, 5 missile tank, 6 siege tank, 7 carryall (`World::initStarport`).

**Computer players** (our own blocks: the InitAI defaults plus the fields a sheet names, all inside the bands):

- `GuardBase = 1` with `GuardGroupSize = 250` (300 for the big bases of E8 / E9). With the default 1000 every new
  unit joins the home guard and the attacks leave empty (10.6).
- Each side has 200 power to spare and a purse that does not fall under 400, so the ported selling rule cannot fire
  (10.5); game_test asserts both. The wind-trap counts in the sheets are worked out for that.
- At tick 1, as in E5: `SetBuildingUpgrades` level 1 for barracks (group 4), light factory (13) and heavy factory
  (15) - troopers, quads, siege and missile tanks from the start; from tech 6 also the yard (0: lost rocket turrets
  are rebuilt) and for an Atreides side the high-tech factory (11: the air strike).
- Build priority 0 for engineer, thumper, harvester, MCV, carryalls and the palace weapons (types 2, 3, 8, 12, 18,
  19, 20, 21, 23, 24), as in every late original: harvesters and carryalls come from the computer player's own
  rule, palace weapons from DoSpecialWeapons. **No computer side builds or is sent an engineer, and no enemy has an
  Ordos palace in E7-E9:** an engineer or a saboteur inside the Imperial palace would end the mission in one step.
- `AttackBuildingPriority` for our building types (the palace per sheet): yard_imperial 100, windtrap_h 45,
  heavy_factory_imperial 28, refinery_h 25, light_factory_h 20, starport_h 18, outpost_h 15, barracks_h 12, silo_h
  8, research_h 8, repair_pad_h 5, wall_h 0.
- Scripted hunting drops come down **on the approaches** - never inside our base, never on our nearest spice, six
  cells or more from pre-placed units (owner 2026-11-23; 10.6). The sketches mark them with small letters.
- **Every map has a sandworm.** Besides its usual work it is the target of last resort: a computer player none of
  whose enemies has anything left still picks a "best side to attack" among all sides, with a weight of four for a
  seat without a computer player; the worm's side outbids the human (`recalculateSideToAttack`, ai.cpp). The
  scripts do not lean on it - a side without an enemy gets its clocks held or its computer player switched off
  (below) - but no map goes without.
- A lost harvester is replaced once per loss, Berserk for a House whose bases are gone: as in E2-E5.
- In the `.map.txt` a pre-placed object takes its House's version of the group by itself (the mercenaries' port is
  the Ordos-type one, `starport_o` in a script; their heavy factory the mercenary one), **except where a House has a
  group of its own:** an Atreides base's high-tech factory is `at_high_tech_factory` (with `high_tech_factory` it
  would get the other Houses' and no air strike), and the palaces are `atreides_palace`, `harkonnen_palace`,
  `ordos_palace`, `imperial_palace`. Gun turret = `medium_gun_turret`, rocket turret = `large_gun_turret`.

**Diplomacy and script facts the four scripts use** (checked in mission_ext.cpp, combat.cpp, ai.cpp, shroud.cpp):

- *Ally (0) and neutral (2).* Nobody targets either on his own. Units of a side that regards the player as an ally
  share their sight with him. Hitting an ally changes nothing - and its computer player's retaliation code skips
  attackers of an allied side, so an ally can be shot to pieces unanswered (E7 closes that door with a trip-wire).
  Hitting a side that regards the attacker as **neutral** makes the two enemies at once (`breakAlliance`: the
  original's rule for smugglers; a splash is enough).
- *Event 2 Allegiance* with `both=1` sets both directions; "ally" and "neutral" drop the side's current targets.
- **A computer player's attack groups remember the side they were sent against** (found while designing E8 by
  reading the ported code - `monitorGroups` / `attackBestBuilding` / `attackBuildingOrder` in ai.cpp, one method
  per original function; E8's game_test is to confirm it in a run). When that side stops being an enemy the group
  loses its target - and three calm monitor visits later orders an attack on the same side's best building again;
  attack orders carry no diplomacy test. Hunting parties (deliveries with `deploy=attack`) and base defenders are
  safe: they look for the nearest *enemy*. Two rules follow.
  (1) *A side that is to change from enemy to friend must never have sent attack groups at us:* the mercenaries of
  E6 (and of E8, for the day the Duke becomes their friend) get no building attacks at all
  (`FirstAttackBuildingDelay = 1000000000` - not more: the start value is multiplied by up to 1.25 and must stay a
  positive 32-bit number); their frigate parties are hunters.
  (2) *A side that has marched on us and is to stop* (the Atreides of E8) **gets its computer player switched off
  and its units called home**; a change of stance alone does not stop it.
- *The stand-down* is three events: extended event 46 Set AI Property, byte 1 of the side's block ("enabled") set
  to 0 - no more marches, purchases, palace weapons or rebuilding; turrets and units still defend themselves;
  extended event 56 Select Unit without a filter (every unit of the side); extended event 89 Order Retreat for the
  selected units (64 at most) - they turn round and drive to their base. The stance is made **ally in both
  directions** and stays so: with "neutral" one stray shell would make enemies of a side that can no longer fight
  (`breakAlliance` looks at the victim's view), with "ally" nothing can. The original's own device (Harkonnen 8:
  our view neutral, theirs ally, then neutral at the next full 1000 ticks) has, as the code reads, both holes - the
  remembered side and the stray shell - and is not copied.
- *Sending a computer side out on command* (extended event 46, dword unless said): the attack countdown `0xf18` set
  to N sends the next march N ticks later with `AttackBuildingStrength` (byte `0xf3d`) per cent of what is not in
  the home guard; a large N holds the marches. `0x1d18` (the first tick at which palace weapons and the air strike
  may be used) set to 0x7fffffff holds those, 0 releases them. Events 6 and 7 set the build rate and the time
  between marches as in the originals.
- *"N ticks after X":* a Timer or Interval condition written `inactive=1` and extended event 36 Activate Timer.
- *A visible clock:* the `timer` line of the script, or event 15 Set Timer in the middle of a mission; event 16
  hides it. It counts down by itself.
- *Flags:* conditions are evaluated before the events of a tick, so a flag set by an event is seen from the next
  tick on; a group of events shares one condition list and a flag closes it, as in E1-E5.
- *Handing over a whole side* (extended events 62 / 52 without a filter: every building / every vehicle of the
  side; infantry cannot change sides, they die) is the device of E5's smugglers' den (being reworked on
  2026-11-26). E6-E9 use it only as a fallback (11.8).

**The events every one of the four scripts has** (as `E4V1.mis.txt` / `E5V1.mis.txt`; the sheets print only what is
new): tick 1 - Change Viewport to our yard or palace and the `SetBuildingUpgrades` of the computer sides; tick 10 -
the starport slot, where the sheet has one; tick 100 - the objective as a message; the three events and the flag
that replace a lost harvester; one Reinforcement with `deploy=attack` per row of the sheet's delivery table, with
a message on the first and on every second; our own Sardaukar carryalls only while our base (from E7: the palace)
stands, each with its message; one message per enemy side when it has neither buildings nor units; Berserk for a
House whose bases are gone; Win and Lose as the sheet says.

**Bands.** The mission bands of numbers 6-9 are the rows of 5.1 (quoted in each sheet). The map bands were missing
and are measured now (`map_tool.py stats --stage N`; min .. max, median in brackets):

| Stage | Maps | Cells | Buildable rock % | Cliffs + rough % | Spice (thick) | Base distance / narrowest way | Cliff in lines of 40+ % | Spice elongation | Rock fill |
|---|---|---|---|---|---|---|---|---|---|
| 6 | 6 | 6400 .. 7200 (6580) | 17.1 .. 28.9 (22.7) | 12.3 .. 18.8 (15.6) | 756 .. 1328 (973), thick 259 .. 574 (312) | 62 .. 136 (99) / 4 .. 11 (10) | 77 .. 97 (94) | 1.59 .. 2.78 (2.11) | 0.68 .. 0.78 (0.77) |
| 7 | 3 | 6400 .. 7000 (6400) | 22.9 .. 33.0 (29.3) | 13.5 .. 16.7 (13.7) | 919 .. 1039 (951), thick 393 .. 433 (408) | 91 .. 125 (110) / 3 .. 14 (5) | 68 .. 80 (76) | 1.93 .. 2.12 (2.06) | 0.67 .. 0.82 (0.75) |
| 8 | 3 | 7200 .. 9216 (8000) | 22.1 .. 26.5 (26.0) | 13.8 .. 16.8 (16.0) | 1130 .. 1495 (1143), thick 410 .. 486 (452) | 96 .. 140 (137) / 5 .. 10 (6) | 70 .. 90 (80) | 2.11 .. 2.24 (2.21) | 0.74 .. 0.75 (0.74) |
| 9 | 6 | 9216 .. 12000 (11760) | 20.8 .. 29.2 (25.4) | 14.6 .. 17.7 (16.8) | 1180 .. 2316 (2011), thick 540 .. 1107 (817) | 90 .. 176 (132) / 5 .. 14 (10) | 74 .. 94 (93) | 1.74 .. 2.44 (2.29) | 0.65 .. 0.80 (0.78) |

The rock budget is the tight one: the originals of these stages put a building on about 25 cells of rock. The
polygons of the sketches are sized for it (the share is printed with each sketch); landmarks in the open desert
are sand cliffs, not mesas.

**Probe references** (new: the originals of stages 6-9 with the probe of 5.3; Normal, seeds 0 / 11 / 22; idle for
40000 ticks, pilot `build` with `--assault-from 24000` for 70000 ticks; the binary of the play worktree of
2026-11-26; "enemy army" = value of the enemy's armed units with the idle pilot at ticks 5000 / 10000 / 20000 /
30000, in thousands - it has no ceiling once the player is dead):

| Original (start) | Idle: lost at | First damage | Pilot `build`: lost at | Enemy army 5k / 10k / 20k / 30k |
|---|---|---|---|---|
| A6V1 (MCV) | 11089-11473 | 4862 | - | 6.5-7.1 / 12.5-13.1 / 17.0-18.4 / 21.9-22.0 |
| A6V2 (yard) | 12017-12369 | 6416-6448 | 19217-20113 | 10.6-11.0 / 19.9-20.6 / 30.5-32.5 / 40.5-41.6 |
| H6V1 (MCV) | 7875-9139 | 3785 | - | 6.1-6.4 / 11.1-12.5 / 22.4-22.6 / 33.8-34.3 |
| H6V2 (yard) | 6019-8899 | 2864-2867 | 17795-23155 | 7.2-8.1 / 11.5-12.2 / 22.5-23.4 / 38.1-38.7 |
| O6V1 (port, yard) | 6945-7014 (the port) | 6221-6225 | 6961-6997 | 12.6-12.7 / 16.2-17.6 / 23.3-24.2 / 32.1-34.1 |
| O6V2 (port, yard) | 10952-12834 | 3689 | 10377-13481 | 13.6 / 15.1-16.2 / 22.5-24.3 / 31.6-32.1 |
| A7V1 (yard) | 12289-12689 | 10630 | 16097-17857 | 11.0-12.3 / 14.4-15.1 / 25.8-27.1 / 38.3-40.8 |
| H7V1 (no base) | 9762-10321 | 8234-8271 | - | 8.2-8.8 / 14.2-15.6 / 27.7-29.3 / 40.3-42.0 |
| O7V1 (yard, allied mercenaries) | 28757-35845 | 4227-5792 | 30117, 40373, one still running at 70000 | 10.7-12.8 / 16.2-16.3 / 19.4-20.5 / 17.1-19.3 |
| A8V1 (MCV) | 11697-16353 | 889-905 | - | 9.9-10.9 / 14.2-15.9 / 24.4-26.5 / 41.0-41.4 |
| H8V1 (MCV) | 12371-12611 | 3660-3661 | - | 12.2-13.0 / 22.7-25.1 / 45.2-48.8 / 65.2-68.3 |
| O8V1 (2 buildings, allied mercenaries) | 23397-24309 | 1043 | 33733-37477 | 15.5-16.4 / 20.8-21.3 / 27.9-31.0 / 37.4-38.9 |
| A9V1 (10 buildings) | 18465-21425 | 6336-6359 | 20913-23873 | 16.5-17.2 / 26.9-28.4 / 41.6-43.6 / 59.2-62.1 |
| A9V2 (12 buildings) | 25729-27585 | 5783-5799 | 24993-35249 | 18.5-19.1 / 26.7-28.6 / 40.8-42.6 / 58.0-60.8 |
| H9V1 (MCV) | 6019-15715 | 2183 | - | 24.4-26.5 / 36.6-39.7 / 60.5-61.3 / 86.3-87.5 |
| H9V2 (7 buildings) | 18739-19443 | 2052-2054 | 18403-20131 | 19.6-21.1 / 27.5-29.0 / 39.4-44.9 / 62.9-64.9 |
| O9V1 (1 building, allied mercenaries) | 34309, 35797, one standing at 40000 | 13871-15349 | 37077-63173 | 17.9-18.4 / 27.0-28.2 / 34.3-36.4 / 36.4-38.6 |
| O9V2 (4 buildings, allied mercenaries) | 25829-39285 | 3193 | 35365-51749 | 21.2-22.0 / 31.6-32.3 / 33.3-37.0 / 38.9-42.1 |

Reading: (1) **the pilot `build` cannot deploy an MCV** - its runs of the MCV missions are the idle runs, tick for
tick - so none of E6-E9 starts with an MCV: each has a yard, like E1-E4. (2) An allied computer player doubles or
triples the life of an idle player (O7 - O9 against the rest), which is what E5 showed; E7 and E8 are measured against
the Ordos rows, E6 and E9 against the others. (3) As in 10.4-10.6 the builder wins none of these on Normal; the
comparison is how long it holds.

**Tilesets.** A6 / H6 / O6 use BLOXBGBS, BLOXBAT, BLOXBASE and BLOXWAST, mission 7 BLOXBASE, BLOXTREE and BLOXWAST,
mission 8 BLOXBAT and BLOXBGBS, mission 9 mostly BLOXBGBS (one BLOXBASE, one BLOXICE). Our tool has built BLOXBASE
and BLOXWAST; a trial on 2026-11-26 (E4's layout with only the `tileset` line changed) built BLOXBGBS / TILEATR3,
BLOXBAT / TILEATR6, BLOXICE / TILEATR5 and BLOXTREE / TILEATR1 with 0 unknown joins each, so the choice is free. The
ground is the same in all of them; they differ in the scattered decorations. If a tileset gives trouble in the
Enhanced or 3D looks, BLOXBASE is the fallback for any of the four maps.

**Text.** Briefings and messages are text only (silent advisor); the announcer and the unit replies of G7 play by
themselves, no new line is needed. In the `.ini` a briefing is one line with `__` between paragraphs and plain
hyphens, as in E1-E5; messages stay under about 150 characters (to be looked at in the game). Message numbers:
96xx, 97xx, 98xx, 99xx.

### 11.3 E6 · Bought and Paid For

**Story beat.** Act II closes. The Ordos, paid to look away at the Guild's port (E5), sold what they saw; the next
Guild transport for the Emperor would be watched. He needs a port that is his. The Ordos keep one in the middle
desert and have leased it to a mercenary company, whose contract - by Guild custom - is with the port, not with
the tenant. Take the port and the company comes with it. It is the last mission in which the Emperor still acts
through a nameless Bashar; the capture is what makes the secret impossible to keep.

**Briefing** (`Music=LANDSAND.AUD`):

> Bashar. The port held, and the Ordos have learned what a paid silence is worth: they sold it twice. What their
> agents saw at the Guild's ramp is on its way to the Landsraad, and the next transport the Guild lands for us will
> be watched. The Emperor will not rent another berth from a House. He will own one.
>
> The Ordos keep a starport on the mesa in the middle desert, and a company of mercenaries to hold it. The
> company's contract is written on the port, not on the Ordos: whoever holds the ramp pays the men, and the Guild's
> ledger says so. Raise a base, gather spice, and take the port whole - with an Engineer, not with shells. A port
> in ruins is of no use to the throne.
>
> Objective: Capture the mercenary Starport and keep it standing. Destroy both Ordos bases.

**The mission in one paragraph.** An original mission 6: a yard and twelve units on a plateau in the south-west,
tech 5, two Ordos bases to destroy. In the middle of the map stands the port on a walled mesa, held by the
mercenaries; Guild frigates land hunting parties there every 6000 ticks. The port must not be destroyed - by
anybody, at any time. An engineer takes it; in that tick the mercenaries change sides, the frigates land for the
player, and the Guild lists Sardaukar at the port again. From then on the Ordos march to burn it. The order of
things is the player's choice: the port first (hard to reach, and then everything gets easier) or the Ordos first.

**Map** - 80x80, BLOXBGBS / TILEATR3, stage 6. Rock 25.5 % of the sketch's polygons (band 17.1 .. 28.9), thick spice
blocks 450 cells (band 259 .. 574; about 950 with the thin fringe, band 756 .. 1328).

```
                    north                         2 cells per character across, 4 per row down
+----------------------------------------+        #  buildable rock      .  sand
|...........................#############|        :  spice (thick blocks) ^  sand cliff
|#########.....::::.........#############|        =  ramp / way up
|##########......:::::.......######2#####|        E  our yard
|#####1#####........::::.....############|        1  Ordos forward base (side 1)
|##########...................=##########|        2  Ordos main base (side 2)
|.#######..=.....................#######.|        M  the port on its mesa (side 6)
|...................................=....|        a b  where the Ordos carryalls set down
|........................................|        w  sandworm
|.........^^^........#######=...::::::...|
|......^^^^^^^^^^^^.####M####.......:::..|
|......::::......^^^#########............|
|.........::::.......=#####^.............|
|..b.........:::..........^^^............|
|....=...............::::...^^...........|
|########.....a...w.....::::.^^..........|
|##########....:::............^^.::::....|
|###########.....::::.........^^..:::::..|
|####E#####.........:::.............::::.|
|##########..............................|
|###########............######...........|
+----------------------------------------+
```

| Feature | Cells | Notes |
|---|---|---|
| Our plateau | (0,56) (9,55) (17,58) (21,64) (20,73) (22,80) (0,80) | over the west and south edges; a cliff on the north-east side; the east side open; a ramp north at (8,55). Yard at (8,68) |
| Ordos forward base | (0,6) (8,4) (18,6) (22,12) (21,19) (14,24) (4,23) (0,20) | cliff south and east, ramp at (20,20), open to the north |
| Ordos main base | (54,0) (80,0) (80,21) (73,25) (64,22) (58,16) (54,7) | cliff along the south-west; ramps at (58,17) and (71,24) |
| The port mesa | (39,34) (46,32) (54,34) (56,42) (51,47) (43,46) (38,41) | cliff all round; ramps south-west (40,45) and north-east (55,35), each with two walls and a pair of turrets; the port in the middle at (46,38) with **no turret within three cells of it** (splash) |
| Sand cliffs | (38,41) (30,39) (22,36) (14,37) and (51,47) (57,54) (60,64) | tails of the mesa's cliff. The first parts our northern field from the Ordos forward base (the way round is the gap at the west edge); the second fences the far south-eastern field |
| Spice (stepped `spice box` fields) | ours: (11,41)-(29,49) and (27,62)-(43,70); under the mesa (40,52)-(53,57); between the Ordos bases (28,6)-(45,14); south of the Ordos main base (61,31)-(76,40); the far field (63,62)-(77,72) | five or six blooms, none within ten cells of a base |
| Drop points | a (26,57): the sand east of our open side; b (5,48): the foot of our ramp, west of the field | not on spice |
| Worm | (34,58) | |

**Sides.**

| Side | House | Role | Tech / credits | Base: core + turrets | Units at the start |
|---|---|---|---|---|---|
| 3 | Emperor | the player | 5 / 6000 | Imperial yard | 3 Sardaukar, 2 combat tanks, 2 quads, a trike, 2 troopers, 2 light infantry: 12 worth 3380 (a Sardaukar counted 200) |
| 1 | Ordos | forward base, north-west | 5 / 4000 | 10 + 3: yard, 4 wind traps, refinery, barracks, light factory, outpost, silo; 3 gun turrets | 2 raiders, a quad, 2 troopers, 2 light infantry: 7 worth 1380; 2 harvesters |
| 2 | Ordos | main base, north-east | 5 / 9000 | 18 + 6: yard, 7 wind traps, 2 refineries, barracks, light and heavy factory, outpost, repair pad, high-tech factory, 2 silos; 6 gun turrets | 2 combat tanks, a siege tank, 2 quads, 2 raiders, 2 troopers, 2 light infantry: 11 worth 3880; 4 harvesters |
| 6 | Mercenaries | the port mesa; allied to both Ordos sides until the port is ours | 5 / 3000 | 7 + 4: **starport**, outpost, barracks, 4 wind traps; 4 gun turrets; walls at the ramps | 2 combat tanks, 2 quads, 2 troopers, 2 light infantry: 8 worth 2480 |

Diplomacy: sides 1, 2 and 6 allied with one another, all three at war with side 3.

| Computer player | First attack | Between attacks | Strength % | Unit build rate | Home guard | Notes |
|---|---|---|---|---|---|---|
| 1 Ordos forward | 6000 | 5500 | 50 | 900 | 250 | infantry, raiders, quads; rebuilds; the port 120, as side 2 |
| 2 Ordos main | 11000 | 6500 | 50 | 800 | 250 | combat tanks first (priority 3), siege tanks and quads 2; rebuilds; `AttackBuildingPriority[48]` (the Ordos-type port, once it is ours) 120 - above our yard's 100 |
| 6 Mercenaries | **never** (`FirstAttackBuildingDelay = 1000000000`) | - | - | 250000 (builds nothing) | 300 (the whole garrison stays on the mesa) | no rebuilding; the frigate parties are its army, and they are hunters. It must never send an attack group of its own at us: such a group would go on attacking our buildings after the company has changed sides (11.2) |

**Deliveries.**

| Tick | For | What | Where / condition |
|---|---|---|---|
| 3500 | side 1, hunting | raider, 3 light infantry (500) | a |
| 6000 | side 2, hunting | 2 quads, 2 troopers (980) | b |
| 6000 | us, carryall | 4 Sardaukar | at our yard, while our base stands |
| 7000, then every 6000 | side 6, hunting, **frigate at the port** | in turn: 4 troopers + 2 quads (1160); 2 Ordos combat tanks + 2 raiders (2100) | while the port is theirs |
| 9000 | side 2, hunting | 2 combat tanks, 3 light infantry (1550) | a |
| 12500 | side 2, hunting | 2 raiders, 4 troopers (1060) | b |
| 16500 | side 2, hunting | 2 combat tanks, a siege tank (2100) | a |
| 21000 | side 2, hunting | 2 siege tanks, 2 quads, 3 troopers (2470) | b |
| capture + 600, then every 6000 | **us, frigate at our port** | the same two lists in turn - the company's own machines, raiders and Ordos tanks, under our orders | while the port is ours |
| capture | us | Sardaukar in slot 0 (the trike's), 3 in stock - the reward (owner 2026-11-27: only after the capture) | once |
| capture + 2000, every 2000 | us | 2 more Sardaukar (owner 2026-11-27; never more than 10) | while the port is ours |
| 45000 | us, frigate | 3 combat tanks, 2 siege tanks, 2 missile tanks: the Guild's heavy lift (the originals' late help: Atreides 6 at 50000) | if the port is ours |

Enemy: 8 lists worth 11920 (band 6: 8 (4-12) lists, 12455 (6120-14820)); the first at 3500 (band 2000-5500), the last
single one at 21000 (band 25000, up to 43000), the frigates until the capture.

**Script** (the part that is new; harvester replacement, messages on a timer, Berserk as in `E4V1.mis.txt`):

```
side 1 house=Ordos       tech=5 credits=4000
side 2 house=Ordos       tech=5 credits=9000
side 3 house=Emperor     tech=5 credits=6000
side 6 house=Mercenaries tech=5 credits=3000
#            0 1 2 3 4 5 6 7
diplomacy 1 = E A A E E E A E
diplomacy 2 = E A A E E E A E
diplomacy 3 = E E E A E E E E
diplomacy 6 = E A A E E E A E

condition merc_port BuildingExists side=6 building=starport_o
condition my_port   BuildingExists side=3 building=starport_o     # a captured port keeps its Ordos type; one we build is starport_h
condition bought    Flag
condition alt       Flag                                          # which of the two frigate lists is next
condition frig      Interval first=7000 every=6000
condition our_frig  Interval inactive=1 first=600 every=6000
condition topup     Interval inactive=1 first=8000 every=8000
condition burn      Timer inactive=1 op== ticks=400
condition port_seen TileRevealed at=41,44 runs=1                  # the top of the south-western ramp
condition lift      Timer op== ticks=45000

# the company hunts for us while the port is theirs
event StarportDelivery if frig merc_port !bought !alt side=6 deploy=attack units=trooper*4,quad*2
event SetFlag          if frig merc_port !bought !alt flag=alt value=1
event StarportDelivery if frig merc_port !bought alt side=6 deploy=attack units=combat_tank_o*2,raider*2
event SetFlag          if frig merc_port !bought alt flag=alt value=0
event ShowMessage      if frig merc_port !bought text=9604 once
event ShowMessage      if port_seen !bought text=9605

# the capture: one tick, three consequences
event Allegiance         if !merc_port my_port !bought side=6 target=3 stance=ally both=1
event Allegiance         if !merc_port my_port !bought side=6 target=1 stance=enemy both=1
event Allegiance         if !merc_port my_port !bought side=6 target=2 stance=enemy both=1
event ChangeStarportUnit if !merc_port my_port !bought side=3 slot=0 unit=sardaukar
event SetStarportCost    if !merc_port my_port !bought side=3 unit=sardaukar default=1
event SetStarportStock   if !merc_port my_port !bought side=3 unit=sardaukar op=set value=3
event ActivateTimer      if !merc_port my_port !bought timer=our_frig
event ActivateTimer      if !merc_port my_port !bought timer=topup
event ActivateTimer      if !merc_port my_port !bought timer=burn
event ShowMessage        if !merc_port my_port !bought text=9606
event SetFlag            if !merc_port my_port !bought flag=bought value=1

# 400 ticks later: the Ordos come for it (their attack clock from 5500 / 6500 to 4000 / 4500, band 4000-8000)
event SetAttackBuildingRate if burn side=1 op=set value=4000
event SetAttackBuildingRate if burn side=2 op=set value=4500
event ShowMessage           if burn text=9607

# the company's frigates and the Guild's list, for as long as the port is ours
event StarportDelivery if our_frig my_port !alt side=3 units=trooper*4,quad*2
event SetFlag          if our_frig my_port !alt flag=alt value=1
event StarportDelivery if our_frig my_port alt side=3 units=combat_tank_o*2,raider*2
event SetFlag          if our_frig my_port alt flag=alt value=0
event ShowMessage      if our_frig my_port text=9608 once
event SetStarportStock if topup my_port side=3 unit=sardaukar op=add value=1
event SetStarportStock if topup my_port side=3 unit=sardaukar op=cap value=5
event StarportDelivery if lift my_port side=3 units=combat_tank_h*3,siege_tank*2,missile_tank*2
event ShowMessage      if lift my_port text=9612

# win / lose
event ShowMessage if !merc_port !my_port text=9611 once
event Lose        if !merc_port !my_port
event Win         if o1_base o1_units o2_base o2_units my_port
event Lose        if my_base my_units
```

**The mechanic, tick by tick.**

1. *From tick 100* the objective is on screen; the first time a unit of ours sees the top of the mesa's ramp, the
   advisor says it once more in plain words: silence the guns, send an engineer, do not shell the ramp (9605).
2. *While the port is theirs:* a frigate every 6000 ticks from 7000, its party hunting us. The garrison itself never
   leaves the mesa (its home guard takes all eight units).
3. *The approach.* Idle units never fire at a building that is not a turret (`UnitAutoTarget`: nearest enemy unit,
   else nearest enemy turret), so a force parked on the mesa does not raze the port by itself; an order, an
   attack-move through the compound or splash can. The turrets stand three cells or more from the port for that.
4. *The capture* - the engineer's own tick. The port is re-added for side 3 (`captureBuilding`), so `my_port`
   becomes true while the mercenaries' old record is still dying; a tick or two later `merc_port` is false and the
   group fires: the company and we are allies in both directions (their turrets stop in mid-salvo, our units drop
   their targets; a shell still in the air does no harm between allies), the company and both Ordos sides are
   enemies in both directions, slot 0 of our port's list is the Sardaukar with three in stock, and the advisor says
   so (9606). The mesa's turrets, wind traps and garrison stay the company's - an allied garrison around our port.
   Its frigate parties still in the field are hunters: they lose us as a target in that tick and go for the
   nearest Ordos (the reason the company never gets attack groups of its own, 11.2).
5. *Capture + 400:* the Ordos shorten their attack rhythm and rate the port highest among our buildings (9607).
   *Capture + 600:* the first frigate for us, then one every 6000; the announcer's "Reinforcements have arrived"
   plays by itself, the advisor names it once (9608).
6. *From the capture on* the port must stand: destroyed or sold, the mission is lost (9611). It is lost the same way
   if the port is destroyed before the capture - by our shells or anybody's.
7. *The end.* Both Ordos bases and their units gone and the port ours: won. If the Ordos fall first, the
   mercenaries - still hostile - remain; the capture then ends the mission at once.

**Win / lose.** Win: sides 1 and 2 have neither buildings nor units and we own the port. Lose: the port no longer
exists (theirs or ours); or we have neither buildings nor units. With both Ordos bases gone their last units go
berserk (the original's device). No clock.

**Balance against band 6 and the references.**

| | E6 | Band 6 (5.1) / references (11.2) |
|---|---|---|
| Player: tech / credits / start | 5 / 6000 / yard, 12 units worth 3380 | 5 / 6000 (5000-7000) / 1 (0-6) buildings, 9 (5-13) units, 1945 (710-3890) |
| Enemy sides / credits | 3 / 16000 | 2 (2-4) / 10000 (10000-30000) |
| Enemy bases: core / turrets | 35 / 13 | 35 (26-43) / 11 (10-16) |
| Enemy army at the start | 26 units / 7740 | 23 (20-32) / 5155 (3170-9120) |
| First attack / between / build rate / strength | Ordos 6000, 11000 / 5500, 6500 / 900, 800 / 50; the company never marches (frigate parties from 7000) | 12000 (5000-14000) / 6500 (4000-8000) / 800 (750-1000) / 50 (30-100) |
| Enemy deliveries | 8 lists, 11920; first 3500 | 8 (4-12), 12455 (6120-14820); first 3500 (2000-5500) |
| Player deliveries | 4 Sardaukar (800) at 6000; after the capture a frigate per 6000 and the lift (5300) at 45000 | 1 (0-2), 5275 (0-6800) |
| Probe, idle: lost at / first damage | target 9000-13000 / 3700-6500 | A6V2 12017-12369 / 6416-6448; O6V2 10952-12834 / 3689; H6V2 6019-8899 / 2864 |
| Probe, pilot `build`, assault from 24000: lost at | target 17000-24000 (it never captures: it must not win) | A6V2 19217-20113; H6V2 17795-23155 |
| Enemy army (idle) at 10k / 20k / 30k | target 12-20k / 18-31k / 22-41k | A6V2 20 / 31 / 41; H6V2 12 / 23 / 38; O6V2 16 / 23 / 32; A6V1 13 / 18 / 22 |

Deviations (5.2 rule 2): three enemy sides with a start army in the band's upper half - compensated inside the
mechanic: one of the three never leaves its mesa and can be turned. Player deliveries above the band's count once
the port is ours - they are the reward of the objective and come with the Ordos' faster marches.

**Text** (`E6V1.ini`):

```
9601=Raise a base and gather spice. The port stands on the mesa in the middle desert; the Ordos hold the north.
9602=Carryall inbound: Sardaukar at the base.
9603=Ordos carryall sighted near our plateau.
9604=A Guild frigate has landed at the port. The company is hunting for us.
9605=The mercenary port. Silence its guns, then send an Engineer. Do not shell the ramp.
9606=The port is ours, and the company with it: their contract was written on the ramp. The Guild lists Sardaukar again.
9607=The Ordos mean to burn what they can no longer sell. Hold the port.
9608=A Guild frigate is landing at our port. The company's reinforcements answer to you.
9609=The Ordos forward base is destroyed.
9610=The Ordos are finished on this ground.
9611=The port is lost. The Guild lands nothing in a crater.
9612=The Guild's heavy lift is coming down at our port.
```

**Checks before the owner plays.** game_test (E6 on its map): band-6 assertions on the compiled files; power to
spare and purse for the three computer sides; an engineer walked into the port flips the three stances, puts the
Sardaukar into slot 0 at 120 with 3 in stock and starts a frigate for side 3 600 ticks later; a starport we build
ourselves (starport_h) does none of that; **for 10000 ticks after the capture nothing of the company's fires on
anything of ours** - a frigate party in the field at that moment included; the port destroyed before or after the
capture loses; both Ordos sides removed without the port does not win, with it wins; save / load round trip across
the capture. Probe: idle and
`build`, six seeds each, against the table. By hand: that a tank group can clear the mesa without the port taking
more than scratches, and how long the port survives the Ordos marches untended.
**Knobs,** in the order of 5.3: the frigate period (6000) and the first Ordos attack; the garrison and the mesa's
turrets; Ordos credits. If the owner finds "lost when the port dies" unfair: keep the rule after the capture and
drop it before (a destroyed port then only ends the frigates and costs the Sardaukar - the mission becomes a plain
mission 6).

#### E6 as built (2026-11-26)

Files: `campaigns/emperor/E6V1.{ini,mis.txt,MIS,map.txt,MAP}`; `campaign.ini` lists it after E5 (comment only:
the catalogue orders by the mission number in `Name=`). Overview: the lead's work folder `emperor/E6V1-overview.png`
(Enhanced, revealed); probe reports `emperor/e69/probe/e6/` (`idle_s*.txt`, `build_s*.txt`).

*Map* (80x80, BLOXBGBS / TILEATR3, seed 61; `check`: 0 errors, 0 warnings, 0 unknown joins). As sketched: our
plateau over the west and south edges (cliff north and north-east, ramp at 7,55, open east; its cliff runs on as a
sand cliff east to 41,60, fencing our eastern field from the north); the forward base (cliff south and east, way
out at its south-east corner and the open north); the main base over the north and east edges (cliff south-west,
ramps at 58,17 and 71,24; its west cliff runs on south to 50,27 and parts the two Ordos bases); the port mesa
(cliff north, east and south; the way up is an **open slope in the south-west** instead of a ramp - a mesa ramp
gives no vertex where the west tail can start, see below - and the ramp in the north-east, which came out wider
than drawn, 50..56 x 32..38). The mesa's west tail runs to 14,37 (the way round is the gap along the west edge,
narrowed by a small mass over the edge at y 26-36); the south-eastern fence is a separate sand cliff 54,50 - 60,64.
Masses over the north, east and south edges, a sand cliff north of the mesa (24,14 - 30,31). Drop points a 26,57
and b 5,48 as sketched; worm 33,53; five blooms.

| Measure | E6V1 | Band 6 |
|---|---|---|
| Cells / buildable rock % | 6400 / 19.5 | 6400-7200 / 17.1-28.9 |
| Cliffs + rough % | **10.2** | 12.3-18.8 |
| Spice (thick) | 907 (470) | 756-1328 (259-574) |
| Base distance / narrowest way | 110 / **14** | 62-136 / 4-11 |
| Cliff in lines of 40+ % / spice elongation / rock fill | **55** / 2.35 / **0.88** | 77-97 / 1.59-2.78 / 0.68-0.78 |

The four misses are shape measures (reported, not enforced - 10.1). The tool's tails start only at the vertex
where a plateau's cliff run ends, so a ringed mesa or a run cut by ramps cannot carry them; more sand cliffs would
raise the cliff share and shorten the narrowest way (the main base's two ramps and the open north of the forward
base are the widest doors). Knob if the owner finds the map too open.

*Objects.* The sheet's sides exactly: player yard + 12 units (3 Sardaukar); forward base 10 + 3, main base 18 + 6,
company 7 + 4 (the port at 46,37, the nearest turret 4 cells away), walls across both ways up; 26 enemy units
(7740). Power: 1020/720, 1620/1235, 1000/705 (300 / 385 / 295 to spare). The company's pre-placed port is the
Ordos-type one (`starport_o`, Templates index 48) and carries the engineer flag 0x400 - no data change needed.

*Script* - the sheet's, with three notes. (1) The SW "ramp" is the open slope; `port_seen` is 41,42. (2) The Ordos
blocks also carry the 11.2 build priorities and AttackBuildingPriority table; tick 1 upgrades barracks, light and
heavy factory for both. (3) Messages carry `duration=`. No deviation in the sides, AI timing, deliveries or text.

*Untried events (11.8), proved by game_test on the real mission:* Activate Timer on an `inactive=1` Interval and Timer
(our frigate at capture + 600, the burn at + 400); a Sardaukar swap into slot 0 in the middle of a mission for a
**captured** port (price 120, stock 3; `primaryBuilding[7]` is set for the captured port, so Starport Delivery works
for it); Allegiance with `both` from condition 0 on a foreign building type. No fallback was needed.

*Marches* (temporary log in `doAttackBuildings`, removed; idle, seeds 0/11/22): the forward base's first march at
5940 is empty (nothing built yet), then 5-7 units every ~6000 (strength 4000-6100); the main base's first at 11000
with 3-6 units, then 3-10 (up to strength 12900). The company never marches. Targets: side 3 until the player is
gone (then the worm, side 7 - 11.2).

*Probe* (Normal, seeds 0, 11 ... 55; idle 40000 ticks, `build --assault-from 24000` 70000 ticks; references 11.2):

| | E6 | Target (11.3) | References |
|---|---|---|---|
| Idle: lost at | **14055-15447** (median 14500) | 9000-13000 | A6V2 12017-12369; O6V2 10952-12834; H6V2 6019-8899 |
| First damage | 4204 (every seed: the 3500 drop's raider) | 3700-6500 | A6V2 6416; O6V2 3689; H6V2 2864 |
| Build pilot: lost at | 20231-23495 | 17000-24000 | A6V2 19217-20113; H6V2 17795-23155 |
| Build pilot: first building lost | 13353-14863 | - | A6V2 7283-11797; H6V2 3275-3418; O6V2 4555-4579 |
| Build pilot income per 1000 ticks | 56-116 | - | A6V2 69-112; H6V2 37-121; O6V2 16-46 |
| Enemy army, idle, 5k / 10k / 20k / 30k | 11.4-11.9 / 17.7-18.5 / 25.7-27.8 / 37.8-40.0 | - / 12-20 / 18-31 / 22-41 | A6V2 10.8 / 20 / 31 / 41; O6V2 13.6 / 16 / 23 / 32 |

The build pilot, the first damage and the enemy army are inside their targets; **the idle player lives 1000-2400
ticks longer than the target** (the yard falls when the two first marches arrive, ~13800-14900). Tried, one class
at a time, three seeds each, none moving it by more than ~500: forward base build rate 800, its first attack 8000,
main base first attack 9000, attack strength 75 for both, the tank frigate list first, frigates from 6000, drops 3 / 4
at 8000 / 11000, home guard 150 (11.2 asks 250). Without any frigate the idle loss is the same: the frigate parties
do not decide it. The sheet's values are kept. If the owner finds the opening slow, the knobs in this order: the
main base's first attack with a faster build rate (both, to keep the first march full), then the home guard.

*game_test* (E6 block at the end of `testEmperorCampaign`): band-6 assertions on the compiled files (`inBand`,
sides 1 and 2; the company's block: enabled, no buying, FirstAttackBuildingDelay 1000000000, guard 300, build rate
250000); map size / spice / worm; our yard + 12 units, 3 Sardaukar; enemy core / turrets / army in band 6; the
diplomacy; the port's type, engineer flag and the three-cell rule; power +200 and purse >= 400 for sides 1, 2, 6;
(a) mesa cleared, Ordos computer players off, an engineer takes the port with four frigate hunters in the field:
the three stances flip both ways, slot 0 = Sardaukar at 120 x3, Ordos rhythm 4000 / 4500 at +401, our frigate
under way at +601, **no hit by the company on anything of ours for 10000 ticks**, then the captured port destroyed
loses; (c) the port destroyed before the capture loses; (d) a starport_h of our own changes nothing (no flip, slot 0
the trike, no frigate); (e) both Ordos sides removed: not won, then the capture wins; (f) everything of ours
destroyed loses; our Sardaukar at 6000 and the company's frigate at 7000; save / load round trip across the capture
(identical).

*For the owner's play-test.* (1) The idle pace above. (2) Whether a tank group can clear the mesa without the port
taking more than scratches (the probe cannot capture; the engineer walk is tested, the fight is not). (3) How long
the port survives the Ordos marches once ours and untended. (4) The NE ramp of the mesa is wider than drawn - an easy
way up from the east; walls / turrets stand across it. (5) The 11.8 question 1 (lost when the port dies before the
capture too) is built as designed.

### 11.4 E7 · The Pact

**Story beat.** Act III opens. The Landsraad has the Ordos' proofs; the Emperor answers by declaring the contest
void and landing his palace on Arrakis "under the protection" of House Atreides, the one House still willing to
stand beside him. Together they break the Ordos expedition that comes to undo the decree. The Duke has meanwhile
read the throne's sealed orders - his own House is to be disarmed next - and when the last Ordos yard falls he
sends an ultimatum and then his army. The pact of the title is the one that breaks here; the one it drives the
Duke into, with the Baron, is the next mission's.

**Briefing** (`Music=WAITGAME.AUD`):

> Bashar. The Landsraad has seen the Ordos' proofs. There is nothing left to hide, and so the Emperor hides nothing:
> the contest for Arrakis is void, and the Imperial Palace has come down on the western rock under the protection
> of House Atreides. The Duke was quick to offer it. A Duke who guards the Emperor expects to be remembered when the
> planet is shared out.
>
> The Ordos have landed an army to undo the decree. Break it. The Atreides will march beside you, and while the
> Ordos stand they will march straight. Build a Barracks: under the Palace it trains Sardaukar. But mark where the
> Duke sets his turrets, and which way they face. The throne's orders for House Atreides are already sealed, and
> sealed orders have a way of being read. When the last Ordos yard falls, look to your own walls.
>
> Objective: Destroy the Ordos. Whatever follows, the Imperial Palace must stand.

**The mission in one paragraph.** An original mission 7 with the palace in the starting base: yard, palace, a wind
trap and twelve units in the south; two Ordos bases east and north-east; two Atreides bases west and north-west,
allied computer players that march on the Ordos. The player builds up, trains Sardaukar for the first time, and
destroys the Ordos with an ally in the field. When both Ordos bases are gone a herald brings the Duke's ultimatum
and **the mission clock appears with two minutes on it**; when it runs out both Atreides sides are enemies, a
strike party lands on the western approach and the guard base marches. The second half is an original mission 7
against the Atreides, with sonic tanks and air strikes, and the palace must stand through all of it.

**Map** - 80x80, BLOXTREE / TILEATR1 (the Duke's country; BLOXBASE if it gives trouble), stage 7. Rock 31.9 % of the
sketch's polygons (band 22.9 .. 33.0: at the top - trim rather than add), thick spice blocks 411 cells (band 393 ..
433; about 950 with the fringe, band 919 .. 1039).

```
                    north
+----------------------------------------+        P  the Imperial palace     E  our yard
|#############.............##############|        0  the Duke's guard base (side 0)
|#############..............#############|        4  the Duke's camp (side 4)
|######4######...::::::.....######2######|        1  Ordos forward base (side 1)
|###########=........::::.....###########|        2  Ordos main base (side 2)
|....##........................#=########|        a b  where the Ordos carryalls set down
|...................................#....|        x y  where the Duke's strike comes down
|..........::::.............::::.........|        w  sandworm
|............:::..............:::........|        #  rock   .  sand   :  spice   ^  sand cliff
|.........^^^^....^^^^^^^^...............|        =  ramp / way up
|...........^^^..^^^....^^^^......#######|
|#######..................w^.....=#######|
|########.......::::..:::........####1###|
|###0####=.........::::...........#######|
|########.......y.........b..............|
|######..........####=###......a.........|
|...........x.##############...::::......|
|..::::.......=######P#######....::::....|
|....:::::....###############......::::..|
|......::::...####E#########.............|
|..............############..............|
+----------------------------------------+
```

| Feature | Cells | Notes |
|---|---|---|
| The palace plateau | (27,61) (35,57) (46,57) (54,61) (56,70) (52,80) (30,80) (25,70) | over the south edge; cliffs north-west and north-east of the north ramp (41,57); the west gap (26,67) and the open east side are the other ways in. Palace at (40,64), yard at (33,71), a wind trap beside it |
| The Duke's guard base | (0,42) (7,39) (15,42) (18,50) (13,58) (0,60) | over the west edge, fifteen to twenty cells of sand from our west gap; cliff on its east side with a ramp at (17,50); **two of its turrets stand on the east rim, over the road to the palace** (out of range of our plateau) |
| The Duke's camp | (0,0) (25,0) (27,7) (22,15) (11,18) (0,16) | north-west corner; cliffs south and east, ramp at (23,14) |
| Ordos forward base | (80,36) (71,35) (65,39) (64,47) (70,53) (80,52) | over the east edge; ramp west at (64,43) |
| Ordos main base | (53,0) (80,0) (80,19) (71,22) (60,18) (54,9) | north-east corner; cliff along the south-west, ramp at (62,19) |
| Sand cliffs | (33,37) (41,34) (48,36) (53,41) and (19,34) (26,37) | a broken wall across the middle; the roads north go round its ends |
| Spice | ours: north of the plateau (29,45)-(48,50) and south-east (60,62)-(75,71); south-west, shared with the guard base (4,66)-(19,75); centre-north (31,7)-(47,15); the Ordos lane (54,26)-(64,31); the Atreides field (20,24)-(30,29) | |
| Drop points | Ordos: a (60,57) on the east approach, b (50,53) north-east of the ramp. The Duke: x (22,62) on the sand between his guard base and our west gap, y (30,53) north-west of the ramp | not on spice |
| Worm | (50,42) | |

Distances from the palace, centre to centre: the guard base 37 cells (its ramp is under 20 from our west gap), the
Ordos forward base 37, the Ordos main base 62, the Duke's camp 64. The guard base's columns bound for the Ordos pass
just north of our ramp, in sight of our walls, all mission long - that road is the one the strike comes down later.

**Sides.**

| Side | House | Role | Tech / credits | Base: core + turrets | Units at the start |
|---|---|---|---|---|---|
| 3 | Emperor | the player | 6 / 5000 | Imperial yard, **Imperial palace**, a wind trap | 3 Sardaukar, 2 combat tanks, a siege tank, 2 quads, 2 troopers, 2 light infantry: 12 worth 3780 |
| 1 | Ordos | forward base, east | 6 / 4000 | 9 + 3: yard, 4 wind traps, refinery, barracks, light factory, outpost; 2 gun turrets, a rocket turret | 2 raiders, a quad, 2 troopers, 2 light infantry: 7 worth 1380 |
| 2 | Ordos | main base, north-east | 6 / 15000 | 21 + 18: yard, 11 wind traps, 2 refineries, barracks, light and heavy factory, outpost, research centre, starport, silo; 18 gun and rocket turrets (balance 2026-11-27) | 2 combat tanks, a deviator, 2 quads, 2 troopers, 2 light infantry + 2 combat tanks, a siege tank, 2 troopers: 14 |
| 0 | Atreides | the Duke's guard base, west: **ally, then enemy** | 6 / 4000 | 11 + 3: yard, 5 wind traps, refinery, barracks, light and heavy factory, outpost; 2 gun turrets, a rocket turret | 2 combat tanks, 2 trikes, 2 troopers, 2 light infantry: 8 worth 2280 |
| 4 | Atreides | the Duke's camp, north-west: **ally, then enemy** | 6 / 8000 | 19 + 5: yard, 8 wind traps, 2 refineries, barracks, light and heavy factory, outpost, research centre, high-tech factory (upgraded), starport, silo; 3 gun and 2 rocket turrets | a sonic tank, 2 combat tanks, a missile tank, a quad, 2 troopers, 2 light infantry: 9 worth 3980 |

Diplomacy at the start: 0, 3 and 4 allied with one another; 1 and 2 allied; the two groups at war.

| Computer player | First attack | Between attacks | Strength % | Unit build rate | Home guard | Notes |
|---|---|---|---|---|---|---|
| 1 Ordos forward | 7000 | 5500 | 60 | 800 | 250 | palace priority 30 |
| 2 Ordos main | 10000 | 7000 | 50 | 850 | 250 | buys at its starport; deviators and tanks first; palace priority 30 |
| 0 guard base | 12000 | 9000 | 30 | 900 | 250 | marches on the Ordos. **After the turn:** 4500 between, 70 %, build rate 750; palace priority 80 |
| 4 the Duke's camp | 14000 | 10000 | 30 | 900 | 250 | buys at its starport; no air strike before 15000 (`SpecialWeaponDelay`), and then on the Ordos. **After the turn:** 5500 between, 60 %, build rate 750 - and the air strike is ours to take; palace priority 80 |

The Atreides march rarely and thinly while they are allies (30 %, every 9000-10000): they are seen to fight, they
do not win the first half for the player - and what they do not send stays in their bases for the second half.

**Deliveries.**

| Tick | For | What | Where / condition |
|---|---|---|---|
| 6000, then every 6000 | us, carryall | 3 Sardaukar: the palace guard (G3a) | beside the palace, while it stands |
| 6500 | side 1, hunting | 2 raiders, 3 troopers (970) | a |
| 10000 | side 2, hunting | 2 combat tanks, a quad (1800) | b |
| 14000 | side 2, hunting | a deviator, a combat tank, 3 troopers (1970) | a |
| 19000 | side 2, hunting | a siege tank, 2 combat tanks (2100) | b |
| the turn | side 0, hunting | 2 combat tanks, 2 trikes, 3 troopers (2270) | x |
| the turn + 200 | side 4, hunting | a sonic tank, 3 troopers (1270) | y |
| the turn + 4500 | side 4, hunting | a sonic tank, 2 combat tanks (2400) | y |

Enemy: 7 lists worth 12780 (band 7: 4 (3-5) lists, 4820 (3520-13130)) - the Ordos' four are worth 6840, first at 6500
(band 6500 (3000-10000)); the Duke's three, 5940, exist only after the turn.

**Script** (the part that is new):

```
side 0 house=Atreides tech=6 credits=4000     # the Duke's guard base
side 1 house=Ordos    tech=6 credits=4000     # Ordos forward base
side 2 house=Ordos    tech=6 credits=9000     # Ordos main base
side 3 house=Emperor  tech=6 credits=5000
side 4 house=Atreides tech=6 credits=8000     # the Duke's camp
#            0 1 2 3 4 5 6 7
diplomacy 0 = A E E A A E E E
diplomacy 1 = E A A E E E E E
diplomacy 2 = E A A E E E E E
diplomacy 3 = A E E A A E E E
diplomacy 4 = A E E A A E E E

condition palace   BuildingExists side=3 building=palace_imperial
condition guard    Interval first=6000 every=6000
condition ult      Flag                                   # the ultimatum is running
condition go       Flag                                   # the Duke turns on the next tick
condition turned   Flag
condition ult_half Timer inactive=1 op== ticks=1500
condition ult_end  Timer inactive=1 op== ticks=3000
condition w2       Timer inactive=1 op== ticks=200
condition w3       Timer inactive=1 op== ticks=4500
condition cap_warn Timer op== ticks=54000
condition cap      Timer op== ticks=60000
# Check Buildings with an object filter (no words for it in mis_tool yet): a building of side 0 / side 4 whose
# recorded attacker is the player's side (criterion "category" = 29). Bytes 0-23 filter, then side, type 15, 0, 1.
condition a0_hit   raw=000000000000000004000000000000001d00000000000000000f0001
condition a4_hit   raw=000000000000000004000000000000001d00000000000000040f0001
# ... and a building of ours (side 3) whose template belongs to House Atreides (criterion "owner house" = 0):
# before the turn that can only be one of the Duke's, taken by an engineer - which leaves no attacker behind
condition a_taken  raw=000000000000000006000000000000000000000000000000030f0001

event Reinforcement if guard palace side=3 at=42,68 units=sardaukar*3
event ShowMessage   if guard palace text=9703

# foreshadowing (t600, t9000: Timer op== conditions)
event ShowMessage   if t600 text=9702
event ShowMessage   if t9000 !ult !turned text=9705
event ShowMessage   if o1_base !ult !turned text=9706 once
event ShowMessage   if cap_warn !ult !turned text=9712

# the ultimatum: both Ordos bases are gone
event ShowMessage   if o1_base o2_base !ult !turned text=9707
event SetTimer      if o1_base o2_base !ult !turned op=set value=3000            # 2:00 on the mission clock
event ActivateTimer if o1_base o2_base !ult !turned timer=ult_half
event ActivateTimer if o1_base o2_base !ult !turned timer=ult_end
event SetAIProperty if o1_base o2_base !ult !turned side=0 amount=2 value=100000 data=00180f0000   # hold the marches
event SetAIProperty if o1_base o2_base !ult !turned side=4 amount=2 value=100000 data=00180f0000
event SetAIProperty if o1_base o2_base !ult !turned side=4 amount=2 value=0x7fffffff data=00181d0000   # and the air strike
event SetFlag       if o1_base o2_base !ult !turned flag=ult value=1
# ... or the Duke's patience is: the same eight events with `cap !ult !turned` and text 9716; 9712 at cap_warn
event ShowMessage   if ult_half !turned text=9708
event SetFlag       if ult_end !turned flag=go value=1

# who fires on the Duke's house first needs no clock
event ShowMessage   if a0_hit !turned !go text=9711
event SetFlag       if a0_hit !turned !go flag=go value=1
event ShowMessage   if a4_hit !turned !go text=9711
event SetFlag       if a4_hit !turned !go flag=go value=1
event ShowMessage   if a_taken !turned !go text=9711
event SetFlag       if a_taken !turned !go flag=go value=1

# the turn
event Allegiance    if go !turned side=0 target=3 stance=enemy both=1
event Allegiance    if go !turned side=4 target=3 stance=enemy both=1
event HideTimer     if go !turned
event ShowMessage   if go !turned text=9709
event PlayMusic     if go !turned data=414d425553482e415544                 # "AMBUSH.AUD"
event SetAIProperty if go !turned side=0 amount=0 value=70 data=003d0f0000     # AttackBuildingStrength (byte 0xf3d)
event SetAIProperty if go !turned side=0 amount=2 value=300 data=00180f0000    # attack countdown 0xf18: march in 300
event SetAIProperty if go !turned side=4 amount=0 value=60 data=003d0f0000
event SetAIProperty if go !turned side=4 amount=2 value=1800 data=00180f0000
event SetAIProperty if go !turned side=4 amount=2 value=0 data=00181d0000      # the air strike is released - on us
event SetAttackBuildingRate if go !turned side=0 op=set value=4500
event SetAttackBuildingRate if go !turned side=4 op=set value=5500
event SetBuildRate  if go !turned side=0 op=set value=750
event SetBuildRate  if go !turned side=4 op=set value=750
event Reinforcement if go !turned side=0 at=22,62 deploy=attack units=combat_tank_a*2,trike*2,trooper*3
event ActivateTimer if go !turned timer=w2
event ActivateTimer if go !turned timer=w3
event SetFlag       if go !turned flag=turned value=1
event Reinforcement if w2 side=4 at=30,53 deploy=attack units=sonic_tank,trooper*3
event Reinforcement if w3 side=4 at=30,53 deploy=attack units=sonic_tank,combat_tank_a*2
event ShowMessage   if w3 text=9710

# win / lose
event Win  if o1_base o1_units o2_base o2_units a0_base a0_units a4_base a4_units
event ShowMessage if !palace text=9715 once
event Lose if !palace
event Lose if my_base my_units
```

**The mechanic, tick by tick.**

1. *Foreshadowing, in this order:* the briefing says in so many words not to trust the Duke and when to expect
   him. Tick 600: "allies while the Ordos stand" (9702). Tick 9000: his patrols have paced out our walls (9705).
   When the first Ordos base falls: a courier with a copy of the throne's sealed orders for the Duke was stopped at
   our lines (9706). All the while the player sees the allied units' sight - and the guard base's columns passing
   his north ramp.
2. *T0, the ultimatum* - the tick both Ordos sides have no building left. The herald's message (9707), and the
   mission clock appears at 2:00 and runs. The Atreides' own marches and the air strike are held for the two
   minutes (their countdowns are pushed out): a computer player without an enemy left must not pick a target by
   itself (11.2), and no column is to be under way by accident. The last Ordos units go berserk.
3. *T0 + 1500:* Atreides armour is turning toward the palace (9708).
4. *T0 + 3000, the clock at 0:00:* the flag; on the next tick **the turn**. Both Atreides sides and we are enemies in
   both directions: whatever of theirs stands within range of ours fires, and ours answer. The clock goes, the
   message comes (9709), the music changes to AMBUSH. A strike party of seven lands at x. The guard base marches
   300 ticks later with 70 % of everything outside its home guard, the Duke's camp 1800 ticks later with 60 %;
   from then on they march every 4500 / 5500 and build faster.
5. *The turn + 200 and + 4500:* sonic tanks land at y - the unit that punishes a crowd of Sardaukar (9710).
6. *What the two minutes are for:* at the stock speeds a combat tank covers the 60 cells from the Ordos main base
   to the palace in about 1300 ticks, a siege tank in 1900, a Sardaukar in 2600. An army that turns round at the
   herald's word is home before the clock ends; one that does not finds the palace held by its turrets, the
   barracks and the guard drop alone.
7. *The trip-wires.* While they are allies the Atreides cannot be made to fight back (11.2), and an engineer could
   walk into their yard unopposed, so the script watches for both: the first Atreides building whose attacker is
   one of ours, or the first building with an Atreides template in our hands, ends the alliance on the next tick,
   without the two minutes (9711). Striking first is allowed - it just starts the whole war. (The record a
   building keeps is its first attacker, so a base the Ordos have already shelled gives a shelling away a
   building or two later; units and stray shells in the field do not trip it.)
8. *The cap.* A player who leaves the Ordos standing is warned at 54000 (9712) and gets the ultimatum at 60000
   anyway (9716): a three-sided war. It is the original's soft cap in story clothes (5.2 rule 5: no hidden timer -
   the message gives four minutes' notice, and no mission played as intended comes near it).

**Why it is fair, and why it is a moment.** Nothing is hidden: the briefing, three messages, a clock on screen,
and an enemy who comes down the road he has used all mission. Nothing is scripted into our base. What makes it a
moment is where the player's army is when the herald arrives - at the far end of the map, by his own doing.

**Win / lose.** Win: sides 1, 2, 0 and 4 have neither buildings nor units. Lose: the palace is destroyed; or we have
neither buildings nor units. Berserk for a House when both its bases are gone.

**Balance against band 7 and the references.**

| | E7 | Band 7 (5.1) / references (11.2) |
|---|---|---|
| Player: tech / credits / start | 6 / 5000 / yard, palace, wind trap; 12 units worth 3780 | 6 / 5000 (5000-6000) / 1 (0-1) buildings, 10 (2-19) units, 2700 (700-4530) |
| Enemy sides / credits | 4 over the mission (2, then 2) / 13000 + 12000 | 4 / 25000 (17000-41000) |
| Enemy bases: core / turrets | Ordos 26 / 8, Atreides 30 / 8: 56 / 16 | 38 (36-55) / 16 (11-16) |
| Enemy army at the start | Ordos 16 units / 4860; Atreides 17 / 6260 | 31 (30-37) / 6760 (5570-8600) |
| First attack / between / build rate / strength | Ordos 7000, 10000 / 5500, 7000 / 800, 850 / 60, 50; the Duke after the turn: 300 and 1800 ticks / 4500, 5500 / 750 / 70, 60 | 7000 (7000-12000) / 5500 (5000-9000) / 800 (750-900) / 60 (30-100); 2 of 3 buy at a starport |
| Enemy deliveries | 4 lists, 6840, first 6500; after the turn 3 more, 5940 | 4 (3-5), 4820 (3520-13130); first 6500 (3000-10000) |
| Player deliveries | 3 Sardaukar per 6000 while the palace stands | 1 (0-2), 1400 (0-3180) |
| Probe, idle: lost at / first damage | target 22000-36000 / 4000-6500 (the Atreides shield an idle player as Ordos 7's mercenaries do) | O7V1 28757-35845 / 4227-5792; A7V1 12289-12689 / 10630 |
| Probe, pilot `build`, assault from 24000 | holds to the ultimatum in most seeds; after the turn it is expected to lose - how fast is the number to tune (target: not before the turn + 6000) | O7V1 30117, 40373, one still running at 70000; A7V1 16097-17857 |
| Enemy army (idle) at 10k / 20k / 30k | Ordos alone: target 12-16k / 17-21k / 17-22k | O7V1 16 / 20 / 18; A7V1 15 / 26 / 39 |

Deviations: three buildings at the start instead of one (the palace and its wind trap; the palace does nothing but
allow Sardaukar); four enemy bases at the band's top, but never four enemies at once - the second pair is at
peace with us for the first half and has been bled by the first; deliveries above the band's count for the same
reason; the palace guard above the band's player deliveries (the palace channel of the 4 / 2 / 3 split, throttled
as 5.2 rule 4 says). **This is the mission that tests "Sardaukar at 120"** (section 7, risks): the levers are the
Ordos' deviators and siege tanks, crushing, and the Duke's sonic tanks and air strike - no rule changes.

**Text** (`E7V1.ini`):

```
9701=The Palace has landed. Build a Barracks: under the Palace it trains Sardaukar. The Ordos hold the east and the north-east.
9702=The Atreides hold the western rock and the north-west. They are our allies while the Ordos stand.
9703=Carryall inbound: the Palace guard is relieved.
9704=Ordos carryall sighted near the Palace.
9705=Atreides patrols have paced out our walls. The Duke calls it courtesy.
9706=The eastern Ordos base is destroyed. An Atreides courier was stopped at our lines with a copy of the throne's sealed orders for the Duke.
9707=The Ordos are broken. A herald from the Duke: the Emperor is to quit Arrakis within two minutes, or be removed. Recall your columns.
9708=Atreides armour is turning from the Ordos front toward the Palace.
9709=The Duke has drawn his sword. House Atreides is our enemy. Hold the Palace, then destroy them.
9710=Sonic tanks. The Duke sends his best.
9711=You have struck at the Duke's house. He needed no better pretext.
9712=The Duke grows impatient. He will not wait for the Ordos to fall much longer.
9713=The Duke's guard base is destroyed. His own camp lies in the north-west.
9714=House Atreides is finished on this ground. The Palace stands.
9715=The Palace has fallen.
9716=The Duke will wait no longer. His herald: the Emperor is to quit Arrakis within two minutes, or be removed.
```

**Checks before the owner plays.** game_test: band-7 assertions (the Ordos pair and the Atreides pair counted as
the sheet says); power and purse of the four computer sides; the Sardaukar on the barracks strip once a barracks
stands (the rule is tested since Phase 0; here on the mission's own start); the guard drop while the palace
stands and not after; both Ordos sides stripped of buildings start the clock at 3000, and 3001 ticks later sides 0
and 4 are enemies in both directions with their countdowns at 300 / 1800; an Atreides building hit by one of our
units turns them on the next tick, and so does one taken by an engineer; the palace destroyed loses; all four removed wins; save / load across the
ultimatum (the clock, the two inactive timers, the flags). Probe: idle and `build`, six seeds, and the tick of the
ultimatum in each; **a run that reports no Atreides shot at us before the turn** (the allied computer players must
never pick us while the Ordos live or during the two minutes).
**Knobs,** in the order of 5.3: the two minutes (3000) and the march delays (300 / 1800); the strike parties and
the Duke's strength after the turn (70 / 60); Atreides credits and their build rate while allied (it sets how much
is waiting in their bases). If the turn proves too sharp for the owner, the first knob is the guard base's
strength (70 to 50), not the clock.

#### 11.4 As built (2026-11-26)

Files: `campaigns/emperor/E7V1.{ini,mis.txt,MIS,map.txt,MAP}`; game_test `testEmperorE7` (its own function, after
`testEmperorCampaign`). Overview picture: the lead's work folder `emperor/E7V1-overview.png` (Enhanced, whole map
revealed); probe reports `emperor/e69/probe/e7/` (`summary.txt` = the tables below; the `MARCH` / `BLDLOST` lines in the
reports come from a temporary log in ai.cpp / combat.cpp, removed afterwards). `campaign.ini` is not touched (11.7: the
order comes from the names).

**Map** (80x80, BLOXTREE / TILEATR1, the layout of the sketch; `check`: 0 errors, 0 warnings, 0 unknown joins):

| | E7V1 | Band 7 |
|---|---|---|
| Buildable rock | 25.3 % | 22.9 .. 33.0 |
| Cliffs + rough | **12.0 %** | 13.5 .. 16.7 |
| Spice (thick) | 944 (406) | 919 .. 1039 (393 .. 433) |
| Base distance / narrowest way | 106 / 3 | 91 .. 125 / 3 .. 14 |
| Cliff in lines of 40+ / spice elongation / rock fill | **63** / 1.95 / **0.89** | 68 .. 80 / 1.93 .. 2.12 / 0.67 .. 0.82 |

Routes: palace - guard base 40 steps (narrowest 17), - Ordos forward base 48 (14), - camp 78 (6), - Ordos main 90 (3).
Cliffs a little short of the band and the plateaus a little too convex (reported, not enforced): the long lines are the
tails of the plateaus (the palace's north-east cliff runs on east, the western mass's cliff runs across to the broken
wall, the guard base's south cliff runs on south, the camp's east cliff runs down past the Atreides field) plus the
broken wall. The palace plateau is open to the west (the gap is wide) and the east, with the ramp in the north.

**Deviations from the sheet, and why** (all from the probe, one class per step; values inside band 7 unless said):

1. *The palace sits deeper.* (41,71) instead of (40,64), the yard (32,69), the wind trap (36,70), the guard drop at
   (45,72). At the sketch's place, on the plateau's north edge above the ramp, the palace was the first building in
   reach of everything coming up the ramp: an idle player lost at 12572, the build pilot at ~22000 in most seeds.
2. *The Duke's picket* (not in the sheet): six side-0 units at the foot of our north ramp and on the open east side (2
   Atreides combat tanks, 3 troopers, a quad; the comment in the `.map.txt` calls it his "protection" of the palace).
   Pre-placed units belong to the computer player's base group and stay where they stand. While the alliance holds
   they meet the Ordos drops and marches that come for the palace (an idle player lived 15-16k without them, 21-39k
   with them; first damage to us moved from ~5700 to 6000-11400); at the turn they are at our door - fair (in view the
   whole mission, the briefing says to mark where the Duke sets his men) and part of the moment. Shooting them before
   the turn trips nothing (units carry no trip-wire, see 7).
3. *Computer players:* Ordos forward base first attack 12000 (sheet 7000), between 9000 (5500), strength 30 % (60),
   build rate 900 (800), credits 2500 (4000); Ordos main base 12000 (10000) / 8000 (7000) / 35 % (50); the palace's
   AttackBuildingPriority for the Ordos 15 (30). The forward base's second march took 18-20 units at ~22000 and razed the
   palace in half the build runs. The Atreides while allied march more (45 % instead of 30 %; first marches 9000 /
   12000 instead of 12000 / 14000; the camp every 9000 instead of 10000, which was outside the band) so they bleed
   against the Ordos, have less money (3000 / 6000 instead of 4000 / 8000) and one harvester per refinery
   (`HarvestersPerRefinery = 1`): with the sheet's values their bases held 76-87 units worth ~41000 at the turn.
4. *The turn is softer:* guard base 35 % (sheet 70) marching 300 ticks after the turn; camp 25 % (60) after 3000 (1800);
   the first sonic tank at the turn + 1200 (200) - one sonic tank landing next to the ramp 200 ticks after the turn
   killed the palace in 1200 ticks in a probe run with 50 units at home. The ultimatum's hold value is 1000000 (the
   sheet's 100000 would do too).
5. *Ordos drops:* the first at 5000 (6500), a raider and 3 troopers (2 raiders, 3 troopers: 970 -> 620); the
   deviator party (14000) lands at b and the siege-tank party (19000) at a, the other way round from the sheet (a siege
   tank at b shelled the palace from outside its guard). Four lists worth 6490, first at 5000 (band 3520-13130,
   3000-10000).
6. *Text:* the briefing says the palace came down on the "southern" rock (it is in the south of the sketch); 9706
   (the courier) shows when the forward base falls first (its text names the eastern base).
7. *Trip-wire holes, as designed:* only buildings carry a recorded attacker - a building killed outright by one shot
   leaves nothing to find (the next hit on another building trips), units and stray shells in the field trip nothing.
   A splash of ours on an Atreides building while fighting the Ordos next to it does trip (a building keeps its first
   attacker).

**What the engine does with the untried events (11.8), proved by game_test on the real mission:** Set Timer / Hide
Timer in mid-mission (the clock shows 3000 and counts down; at 0:00 the flag is set, and at the next tick the turn hides
it); Activate Timer on `inactive=1` Timer conditions (1500 / 3000 after the ultimatum, 1200 / 4500 after the turn;
they survive a save / load); Set AI Property on 0xf18 (held at 1000000, then 300 / 3000), 0x1d18 (0x7fffffff, then
0) and 0xf3d; Check Buildings filters as raw hex - category 29 (attacker is the player) and owner house 0. The
ultimatum comes up to ~46 ticks after the last Ordos building is destroyed (a building dies over 30 ticks; existence
is counted every 16). The **allies turning:** both Atreides sides are enemies both ways 3001 ticks after the ultimatum
(or 2 ticks after a trip-wire); their computer players then pick us (the guard base's first march after the turn
leaves with 7 units, the camp's with 4; the post-turn marches in the probe log are aimed at side 3 while the Ordos are
gone, at the Ordos when the cap started a three-sided war). **No Atreides shot at us before the turn** in any probe
run (18 runs, every building we lost before the turn was the Ordos'), nor during the two minutes in game_test (Ordos
removed by hand, so the allies have no enemy left; the worm's side outbids us as 11.2 says).

**game_test (`testEmperorE7`):** band 7 (computer players' timing, home guard 250, no engineers, 2 of 4 buy at a
starport, no air strike before 15000, credits 20500, the Ordos' four hunting lists and the Duke's three); diplomacy at
the start; power 200 to spare and a purse over 400 for all four computer sides; the camp's Atreides high-tech factory;
Sardaukar on the barracks strip (120) once a barracks stands, not before; the guard drop at 6000 (3 Sardaukar at
45,72); the palace destroyed loses (9715); the ultimatum (clock 3000, message 9707, marches and air strike held, still
allied), 9708 at 1500, the turn at exactly ultimatum + 3001 (enemies both ways, clock hidden, 9709, AMBUSH.AUD,
countdowns 300 / 3000, strengths 35 / 25, between 4500 / 5500, build rate 750, air strike released, the strike party
at 22,62, the sonic tank at 30,53 at the turn + 1200), marches leave with units and hit us, none before; the
trip-wires (a hit on a guard-base turret and on a camp turret, an engineer taking the guard base's outpost: the turn 2
ticks later, 9711, the strike party lands while the Ordos still stand); the 54000 / 60000 cap conditions; win with all
four sides removed; lose with nothing left; a save round trip across the ultimatum. It also prints how long an idle
palace stands against unbled Atreides (the Ordos removed by hand at 500): ~4500 ticks after the turn.

**Probe** (Normal, seeds 0, 11 ... 55; `idle` 40000 ticks; `build` assault from 24000, 75000 ticks; `home` = `build`
without an assault - the army stays at home -, 80000 ticks):

| | E7 | O7V1 | A7V1 | Target (sheet) |
|---|---|---|---|---|
| idle: lost at | 20828, 20846, 23586, 24490, 39332; one standing at 40000 | 28757-35845 | 12289-12689 | 22000-36000 |
| first damage to us | 6010-11402 (always the Ordos; the picket meets the first drop) | 4227-5792 | 10630 | 4000-6500 |
| enemy army, idle, 10k / 20k / 30k | 11.9-12.7k / 12.0-20.7k / 9.3-20.0k | 16 / 20 / 18 | 15 / 26 / 39 | 12-16 / 17-21 / 17-22 |
| build: result | 4 of 6 hold to the turn and lose 1440-8300 after it (69004, 71318, 66069, 62921); 2 lose the palace before it (20928, 22561) | 30117, 40373, one >70000 | 16097-17857 | holds to the turn in most seeds; then not before the turn + 6000 |
| build: the turn | 61483 and 63001 (the 60000 cap) in the runs that reached it | - | - | - |
| home: lost at | 20928-27745 (5 seeds), 58890 - all before the turn | - | - | - |

Reading:
- *The first half* sits between the two references, nearer O7V1 for an idle player (the picket and the allied marches
  shield it as O7's mercenaries do) and nearer A7V1 for a passive builder: the Ordos choose whom to march on by the
  original rule (objects over distance, a seat without a computer player counted four times), so a player who builds
  draws every march. The two build runs lost before the turn lost the palace to the Ordos' second wave (~21-22k).
- *The ultimatum in the probe usually comes from the cap*: neither the probe's trickle assault nor the allies finish
  two Ordos bases by 60000, so most probe turns are three-sided wars (warned at 54000). A human who clears the Ordos
  sees the herald much earlier; the turn then meets an army that has just won.
- *After the turn* the builder lasts 1440-8300 ticks (target 6000): it has 4-15 units left by then (the trickle assault
  spends them) and never recalls, repairs or defends the palace. The Atreides bases still hold their pre-placed units
  and their guard. Whether the turn is fair for a human is the play-test's question; the knobs are below.
- *home* (a builder that never attacks) does worse than one that does: the Ordos are never thinned and both bases'
  marches keep coming at the palace. With a human's army at home the turn would be met by it.

**Knobs** for the owner's rounds (in the order to try): too sharp at the turn - the camp's post-turn strength (25) and
countdown (3000), then the guard base's (35 / 300), then the sonic drops (turn + 1200 / + 4500), then the clock
(3000); too easy - the same the other way, or the Atreides' `HarvestersPerRefinery` back to 2 (their bases grow).
The first half too hard - the Ordos main base's strength (35) or its second drop (19000); too easy - the forward
base's strength (30, the band's floor) or its first attack (12000).

**E7 balance, 2026-11-27 (owner: "the top Ordos base is too weak, the Atreides destroyed it easily").** Cause, from the
headless run (`D2K_TEST_E7_ONLY=1 D2K_E7_PROBE=<ticks> ./build/game_test`, the player idle; `D2K_E7_PROBE_IMMORTAL=1` keeps
the idle palace alive, `D2K_E7_PROBE_KILLORDOS=<tick>` kills the Ordos field armies every 1500 ticks - a player who keeps
beating their drops - and `D2K_E7_PROBE_KILLALL=1` kills every Ordos unit, home guard too; `D2K_E7_PROBE_LOSSES=1` logs
each lost building): with the Ordos armies alive nothing falls in 45000 ticks, but once the player has cleaned out the
Ordos units the Duke's camp (45 % marches every 9000 from 12000, plus the air strike from 15000) razed the main base
alone: first building lost at 16175, no building left at **27851** (18.6 min), the main base's 5 turrets all on the
south-west diagonal. Changes: the main base got 13 more turrets (6 near the ramp and the western flank, 7 on the
south and west rim; 18 in all), 4 more wind traps for them (the power-to-spare test), 3 more units, credits 9000 ->
15000 (rebuilds); the camp (side 4) credits 6000 -> 4500, first march 12000 -> 14000, strength 45 -> 30 (the band's
floor), air strike delay 15000 -> **36000** (on the Ordos; after the turn it is released at once as before); the guard
base's first march 9000 -> 14000, strength 45 -> 30. After: with every Ordos unit killed every 1500 ticks from 9000 the
main base still has 30 of 39 buildings at 40000 and stands past 42000 (before: gone at 27851); with the field armies
cleaned and the home guard alive, 29 of 39 left at 48000; idle, 38 of 39 at 44000. Ultimatum and turn untouched (game_test).

**Open points for the play-test.** (1) The turn: two minutes enough, the strike and the post-turn marches too much or
too little? (2) The picket (deviation 2): keep it at our ramp, or move it farther out? (3) The cap at 60000 (warning at
54000): right, or later? (4) The palace deeper in the plateau (deviation 1): does it still read as the heart of the
base? (5) The Atreides air strike after the turn is not exercised by the probe (its pilot never sees one before it
dies); a human will.

### 11.5 E8 · Throne on the Sand

**Story beat.** The Duke, driven out of the west, signs with the Baron: the enemies of generations in one camp, the
Baron's gold paying for both armies. The Baron has brought his palace forward to watch the money spent. The court
does not wait for them: the Bashar lands ahead, the palace follows twelve minutes later on a shelf of rock in the
open sand - the throne on the sand of the title - and the war is carried to the paymaster. The mercenaries of E6
are hired again; they are worth what they cost.

**Briefing** (`Music=FIGHTPWR.AUD`):

> Bashar. The Duke lives, and he has found the one man on Arrakis who hates the Emperor more than he hates the
> Atreides. Baron and Duke have signed a pact. The Baron's gold pays for both armies, and the Baron has come
> forward with his Palace to watch it spent. The court will go to meet him.
>
> You land ahead of the Palace. Raise a base on the western rock and keep the landing shelf clear: in twelve
> minutes the Palace comes down on it, and from that hour it must not fall. A mercenary company holds the northern
> rock in our pay. It will fight while its losses are light. Do not count on it for longer.
>
> The Duke fights for the Baron's gold, not for the Baron. Burn the Baron's Palace and there is no paymaster: the
> Duke will take his banners home. Then finish the Harkonnen.
>
> Objective: Protect the Imperial Palace once it has landed. Destroy the Harkonnen.

**The mission in one paragraph.** An original mission 8: a yard and fourteen units, tech 7, two Houses in a pact
with full bases and palaces, early landings on the player from the second minute. Three things are its own. The
clock on screen counts twelve minutes to a good event: the palace lands on a shelf beside the base and from then
on must stand (Sardaukar at the barracks, a guard drop every 6000). A hired mercenary company in the north-west
fights for the player (carryall parties that answer the Houses' landings, from 1800) and leaves the war when it has bled enough. And the Atreides fight
only while the Baron's palace stands: it sits on the spur of his base nearest to the player, behind his best
turrets, and whoever takes it down fights one House for the rest of the mission instead of two. Only the
Harkonnen have to be destroyed.

**Map** - 84x100, BLOXBAT / TILEATR6, stage 8. Rock 25.6 % of the sketch's polygons (band 22.1 .. 26.5), thick spice
blocks 480 cells (band 410 .. 486; about 1200 with the fringe, band 1130 .. 1495).

```
                     north
+------------------------------------------+      E  our yard
|............................##############|      P  the landing shelf: the palace from 12:00
|########....................##############|      M  the mercenary company's camp (side 6, hired)
|####M####.....::::::.........######0######|      0  Atreides base, with its palace
|########=.........::::........############|      1  Harkonnen base
|.#####......^^.................###########|      h  the Baron's palace, on the spur
|............^^^^...............=.########.|      4  Harkonnen spice works
|..............^^^.........................|      a b c  where their carryalls set down
|.............:^^:.........................|      d  the raid on the shelf at 17000
|..........c....::::..............::::.....|      w  sandworm
|..................:::..............::::...|      #  rock   .  sand   :  spice   ^  sand cliff
|#########........^^^^.....................|      =  ramp / way up
|##########.........^^^^^...:::::..........|
|####E#####=.....a......^^....:::::........|
|##########...##.........^^................|
|######=#.....#P#..d.....^..........::::...|
|.......................^^........:::::....|
|.......b..............w...................|
|..::::.............::::...................|
|....::::............::::........##......##|
|......::::............::.....=#h##########|
|............................##############|
|...........................###############|
|..........###=####.........#########1#####|
|.........####4#####........###############|
|........###########.........##############|
+------------------------------------------+
```

| Feature | Cells | Notes |
|---|---|---|
| Our beachhead | (0,42) (9,39) (18,42) (21,50) (18,57) (9,60) (0,58) | over the west edge; ways out east (20,50) and south (12,59). Yard at (8,50), a wind trap beside it |
| **The landing shelf** | (25,55) (28,53) (31,54) (32,58) (30,60) (26,60) | about 35 cells of buildable rock in the open sand, no cliff, **four cells or more of sand between it and the beachhead on every side** - see "the landing" below. The palace comes down with its top-left cell at (27,56) |
| The company's camp | (0,4) (13,3) (19,8) (17,16) (8,19) (0,17) | north-west corner; ramp at (17,14) |
| Atreides base | (56,0) (84,0) (84,21) (75,25) (64,21) (57,10) | north-east corner; cliff along the south-west, ramp at (62,20); its palace deep in the corner |
| Harkonnen base | (56,79) (64,74) (74,75) (84,74) (84,100) (58,100) (53,90) | south-east corner. **The Baron's palace stands on the north-western spur, at (61,77)** - the part of his base nearest to us - with four rocket and two gun turrets round it and a ramp at (59,78); the yard, the factories and the starport lie behind |
| Harkonnen spice works | (16,100) (18,91) (26,87) (35,89) (38,95) (37,100) | over the south edge; ramp north at (27,88) |
| Sand cliffs | (36,42) (45,46) (50,54) (48,63) and (26,20) (32,25) (30,28) | the first splits the middle: the straight road from the shelf to the Baron's spur passes south of its end |
| Spice | ours (25,30)-(41,38); the north (27,7)-(44,15) between the company and the Atreides; the middle (54,44)-(68,52); the east (66,33)-(78,38) and (66,58)-(78,63); the south-west (3,70)-(20,78), in reach of the spice works; the south (38,70)-(48,78) | |
| Drop points | a (32,48) east of the beachhead; b (14,65) south of it; c (20,33) north-east, west of our field; d (37,59) five cells east of the shelf | not on spice |
| Worm | (44,66) | |

Distances: yard to shelf 21 cells; shelf to the Baron's palace 38; yard to the spice works 48, to the company 40, to
the Atreides and to the Harkonnen yard about 74.

**Sides.**

| Side | House | Role | Tech / credits | Base: core + turrets | Units at the start |
|---|---|---|---|---|---|
| 3 | Emperor | the player | 7 / 7000 | Imperial yard, a wind trap; the palace from 18000 | 4 Sardaukar, 3 combat tanks, 2 siege tanks, a missile tank, 2 quads, 2 troopers: 14 worth 6180 |
| 1 | Harkonnen | the Baron's base, south-east | 7 / 9000 | 24 + 7: yard, 10 wind traps, 3 refineries, barracks, light and heavy factory, outpost, research centre, high-tech factory, starport, **palace**, repair pad, silo; 4 rocket and 3 gun turrets | a Devastator, 2 combat tanks, a siege tank, a missile tank, 2 quads, 3 troopers, 2 light infantry: 12 worth 5220 |
| 4 | Harkonnen | the spice works, south | 7 / 4000 | 12 + 3: yard, 5 wind traps, 2 refineries, barracks, heavy factory, outpost, silo; 2 gun turrets, a rocket turret | 2 combat tanks, a quad, 2 troopers, 2 light infantry: 7 worth 2080 |
| 0 | Atreides | north-east; **out of the war when the Baron's palace falls** | 7 / 8000 | 21 + 5: yard, 9 wind traps, 2 refineries, barracks, light and heavy factory, outpost, research centre, high-tech factory (upgraded), starport, **palace**, silo; 3 rocket and 2 gun turrets | a sonic tank, 2 combat tanks, 2 trikes, a quad, 3 troopers, 2 light infantry: 11 worth 3770 |
| 6 | Mercenaries | the hired company, north-west: **our ally; it goes home when it has bled enough** | 7 / 3000 | 9 + 3: starport, mercenary heavy factory, barracks, outpost, 5 wind traps; 3 gun turrets | 2 combat tanks, 2 quads, 2 troopers, 2 light infantry: 8 worth 2480 |

Diplomacy at the start: 0, 1 and 4 allied with one another; 3 and 6 allied; the two groups at war.

| Computer player | First attack | Between attacks | Strength % | Unit build rate | Home guard | Notes |
|---|---|---|---|---|---|---|
| 4 spice works | 6000 | 6000 | 80 | 1100 | 250 | palace priority 60 |
| 0 Atreides | 8000 | 7000 | 60 | 1050 | 300 | buys at its starport; air strike and Fremen not before 13000; palace priority 40 |
| 1 the Baron | 9000 | 6500 | 70 | 1000 | 300 | buys at its starport; Devastators; **Death Hand** not before 12000; palace priority 60 |
| 6 the company (ally) | never (1000000000, as in E6) | - | - | 250000 (builds nothing) | 200 | no rebuilding; its scripted **carryall** parties are its army: hunters, who go for the nearest enemy of the moment (a frigate's party would join the camp's home group instead and never leave it: 11.5 "The company, tuned") |

At 90000 the two Harkonnen build rates go to 500 (the originals' soft cap: Atreides 8 at 100000).

**Deliveries.**

| Tick | For | What | Where / condition |
|---|---|---|---|
| 1500 | side 4, hunting | 6 light infantry (300) | b |
| 1500 | side 1, hunting | 5 troopers (450) | a |
| 3500 | side 0, hunting | 4 light infantry, 2 trikes (800) | c |
| 6000 | side 1, hunting | 2 combat tanks, 3 troopers (1670) | a |
| 1800, 3800, 12300, 14300, 24300 | the company, carryall, hunting the Houses (sheet: frigate lists every 6500 / 13500, see "The company, tuned") | 4 troopers + 2 quads at 26,47; 3 troopers + 2 quads at 16,34; 2 Ordos combat tanks + 3 light infantry at 26,47; 3 troopers + 2 quads at 16,34; a combat tank, 2 quads, 2 troopers at 16,34 | while the port stands and until it quits |
| 9000 | side 0, hunting | 2 quads, a combat tank (1500) | c |
| 12500 | side 4, hunting | a siege tank, 2 quads, 4 light infantry (1700) | b |
| 10800, 20800 | the company, carryall | 2 Ordos combat tanks, 3 troopers, a quad at 16,62; 2 Ordos combat tanks + a siege tank at 16,62 | the first answers the works' march, the second the 20500 landing |
| 17000 | side 1, hunting | 2 combat tanks, a missile tank (2300) | d: beside the shelf, a minute before the palace |
| **18000** | us | **the palace lands** | the shelf |
| 24000, then every 6000 | us, carryall | 3 Sardaukar: the palace guard | on the shelf, while the palace stands |
| 24000 | side 0, hunting | a sonic tank, a combat tank, 3 troopers (1970) | c |

Enemy: 8 lists worth 10690 (band 8: 8 (6-15) lists, 10440 (8900-11750)); the first at 1500 (band 200 (1-3000) - every
original mission 8 opens with landings on the player), the last at 24000 (band 10000, up to 24000).

**Script** (the part that is new):

```
timer 18000                                   # the mission clock: 12:00 until the Palace lands

side 0 house=Atreides    tech=7 credits=8000
side 1 house=Harkonnen   tech=7 credits=9000
side 3 house=Emperor     tech=7 credits=7000
side 4 house=Harkonnen   tech=7 credits=4000
side 6 house=Mercenaries tech=7 credits=3000
#            0 1 2 3 4 5 6 7
diplomacy 0 = A A E E A E E E
diplomacy 1 = A A E E A E E E
diplomacy 3 = E E E A E E A E
diplomacy 4 = A A E E A E E E
diplomacy 6 = E E E A E E A E

condition t10       Timer op== ticks=10
condition warn_land Timer op== ticks=16500
condition land      Timer op== ticks=18000
condition landed    Flag
condition palace    BuildingExists side=3 building=palace_imperial
condition guard     Interval inactive=1 first=6000 every=6000
condition h_palace  BuildingExists side=1 building=palace_h
condition h_seen    TileRevealed at=59,76 runs=1
condition split     Flag
condition m_port    BuildingExists side=6 building=starport_o
condition m_1       Timer op== ticks=1800                          # also m_2 3800, m_8 10800, m_3 12300, m_4 14300, m_5 20800, m_6 24300
condition m_warn    Casualties side=6 threshold=12 ratio=1.5      # more than 12 units lost, at 1.5 lost per kill
condition m_quit    Casualties side=6 threshold=22 ratio=2.5
condition warned    Flag
condition quit      Flag

# Sardaukar in the trike's slot of any port we build (stock rule from then on, no top-ups)
event ChangeStarportUnit if t10 side=3 slot=0 unit=sardaukar
event SetStarportCost    if t10 side=3 unit=sardaukar default=1
event SetStarportStock   if t10 side=3 unit=sardaukar op=set value=2

# the Palace lands (method 1: on its own concrete, with the build-up animation)
event ShowMessage   if warn_land text=9804
event AddBuilding   if land side=3 at=27,56 building=palace_imperial method=1
event SetFlag       if land flag=landed value=1
event ActivateTimer if land timer=guard
event ShowMessage   if land text=9805
event Reinforcement if guard palace side=3 at=29,60 units=sardaukar*3
event ShowMessage   if guard palace text=9806

# the hired company (the sheet's two frigate lists were replaced by carryall parties, see "The company, tuned")
event Reinforcement if m_1 m_port !quit side=6 at=26,47 deploy=attack units=trooper*4,quad*2     # also m_2 .. m_8
event ShowMessage   if m_warn !warned !quit text=9807
event SetFlag       if m_warn !warned !quit flag=warned value=1
# it quits: no more parties, its computer player off, every unit it has in the field called home (11.2).
# It stays our ally: nothing has to be un-learned and no stray shell can make an enemy of it.
event ShowMessage   if m_quit !quit text=9808
event SetAIProperty if m_quit !quit side=6 amount=0 value=0 data=0001000000   # byte 1 of the block: enabled = 0
event Type56        if m_quit !quit side=6                                    # Select Unit, no filter: all its units
event Type89        if m_quit !quit side=6 bool=1                             # Order Retreat for them, selection restored
event SetFlag       if m_quit !quit flag=quit value=1

# the pact: the Baron's palace gone, the Duke stands down - allies in both directions, his computer player off,
# his units called home
event ShowMessage   if h_seen h_palace !split text=9809
event Allegiance    if !h_palace !split side=0 target=3 stance=ally both=1
event Allegiance    if !h_palace !split side=0 target=6 stance=ally both=1
event SetAIProperty if !h_palace !split side=0 amount=0 value=0 data=0001000000
event Type56        if !h_palace !split side=0
event Type89        if !h_palace !split side=0 bool=1
event ShowMessage   if !h_palace !split text=9810
event SetFlag       if !h_palace !split flag=split value=1

# win / lose
event Win  if h1_base h1_units h4_base h4_units
event ShowMessage if landed !palace text=9815 once
event Lose if landed !palace
event Lose if my_base my_units
```

**The three mechanics, tick by tick.**

*The landing.*
1. Tick 1: the clock runs from 12:00. Tick 100: the objective and the shelf are named and the shelf is revealed
   (9801; Reveal Map, radius 4).
2. **Nothing of ours can stand on the shelf before the palace does**, and that is the map's doing, not the
   script's: a building or a slab may only be placed with one of our own buildings or slabs within two cells
   (`canPlaceBuilding`), and the shelf is four cells of sand from anything we can own. So the tile the script uses
   is free of buildings by construction. `check` must show the gap, game_test the placement.
3. Tick 16500: "the Palace is in descent, clear the shelf" (9804). Tick 17000: a Harkonnen raid lands five cells
   east of the shelf (9814) - the player learns before the palace arrives that the shelf is where the war will be.
4. Tick 18000: Add Building, Imperial palace, top-left (27,56), on its own concrete, building up. What the engine
   does with units on the cells (`markBuildingTiles`): enemy vehicles become ours, enemy infantry die, our own
   units are simply inside and walk out. The clock has reached 0:00 and is gone. From this tick: the palace on the
   radar, **Sardaukar on the barracks strip** if a barracks stands, turrets may be built on the shelf round it, the
   guard drop every 6000 from 24000, and the lose rule is armed (9805).

*The hired company.*
1. From tick 1 an ally, its camp revealed (Reveal Map at tick 1, as Ordos 7 / 8 show their mercenaries); the
   player sees what its units see. Its carryall parties (seven, from 1800: "The company, tuned" below) land beside
   the Houses' landings and hunt them; its garrison stays home. Message 9802 at tick 500 says what it is worth.
2. More than 20 of its units lost at more than 1.1 losses per kill (sheet: 12 / 1.5): the captain complains (9807).
   The player can answer - fight beside the parties and the ratio stays down - or let it go.
3. More than 32 lost at more than 1.25 per kill (sheet: 22 / 2.5): "they are out of the war" (9808). In that tick the
   parties stop for good,
   the company's computer player is switched off, and **every unit it has in the field turns round and drives
   home** (the stand-down of 11.2). It stays our ally - its garrison still shoots at whatever of the Houses comes
   to its camp, and nothing we do by accident can turn it against us.
   Thresholds of the originals for comparison: Ordos 7 20 / 2.2 then 25 / 3.5; Ordos 8 15 / 2.0 then 27 / 3.0;
   Ordos 9 10 / 1.75 then 15 / 2.5. There the company turns neutral and stays in the field; ours goes home, which
   reads at a glance and cannot go wrong.

*The pact.*
1. The briefing states the rule. The first time a unit of ours sees the spur: "the Baron's Palace: burn it and the
   pact is paper" (9809).
2. The tick the Baron no longer owns a palace - destroyed, **or captured** - the Duke stands down: his side and
   ours (and the company's) are allies in both directions, so every Atreides unit drops what it was shooting at
   and ours drop them; his computer player is switched off - no march, no air strike, no Fremen, no rebuilding;
   and **his units are called home**: wherever they are on the map, they turn round and drive back to the
   north-east (the first 64 of them; the rest stand where they are). The advisor says it (9810). The Harkonnen
   fight on alone.
3. Why not simply "neutral", as in Harkonnen 8: an Atreides column on its way to us would attack again a few
   seconds later (11.2: attack groups remember their side), and one stray shell at a neutral makes an enemy of
   him. Switched off and allied, the Duke is out for good; a player who shells his base afterwards does it
   unanswered and gains nothing by it - the win does not ask for the Atreides. (One who walks engineers into it
   gets the Duke's sonic tanks or his air strike by the stock quirk of 11.2. No rule is broken and the mission is
   nearly over by then; if the owner minds, the palace kill can remove the Duke's side outright instead - event 3
   Leave, the fallback of 11.8.)
4. A captured palace is the stock quirk of 11.2: it puts the Death Hand on our strip (tech 7). It is left in: the
   Baron's own missile for whoever dares to walk an engineer onto the spur.
5. Until the palace falls the Baron's Death Hand comes down on us from tick 12000 on: the same building is his
   paymaster's desk and his missile, and both end together. One rocket cannot destroy the Imperial palace on its
   slab (6000 hit points; to be looked at in play), repair can keep pace.

**Win / lose.** Win: sides 1 and 4 have neither buildings nor units - the Atreides need not be touched, whether
the pact was cut or not. Lose: the Imperial palace is destroyed after it has landed; or we have neither buildings
nor units. Berserk for the Harkonnen when both their bases are gone.

**Balance against band 8 and the references.**

| | E8 | Band 8 (5.1) / references (11.2) |
|---|---|---|
| Player: tech / credits / start | 7 / 7000 / yard and wind trap; 14 units worth 6180 | 7 / 7000 (6000-7000) / 0 (0-2) buildings, 13 (9-14) units, 4030 (3640-9140) |
| Enemy sides / credits | 3 / 21000 | 3 / 15000 (15000-28000) |
| Enemy bases: core / turrets | 57 / 15 | 56 (54-57) / 15 (13-15) |
| Enemy army at the start | 30 units / 11070 | 34 (19-35) / 8110 (5220-11810) |
| First attack / between / build rate / strength | 6000, 8000, 9000 / 6000-7000 / 1000-1100 / 60-80 | 8000 (6000-10000) / 6000 (6000-7000) / 1100 (950-1150) / 100 (60-100); the enemy buys at starports |
| Enemy deliveries | 8 lists, 10690; first 1500, last 24000 | 8 (6-15), 10440 (8900-11750); first 200 (1-3000) |
| Player deliveries | none before the palace; then 3 Sardaukar per 6000; the company's frigates fight beside us while it stays | 0 |
| Probe, idle: lost at / first damage | target 18000-26000 (the palace falls soon after it lands) / 1500-2500 | O8V1 23397-24309 / 1043; H8V1 12371-12611 / 3660 |
| Probe, pilot `build`, assault from 24000: lost at | target 28000-38000 | O8V1 33733-37477 |
| Enemy army (idle) at 10k / 20k / 30k | target 18-23k / 26-32k / 35-42k | O8V1 21 / 30 / 38; A8V1 15 / 25 / 41; H8V1 24 / 47 / 67 |

Deviations: a start army above the band's median and a palace guard where the band gives the player nothing -
both are the Imperial flavour, paid for by a palace that must be defended on an open shelf 38 cells from the
Baron's spur; the yard instead of an MCV (two of the three originals start with one) because the palace's site is
fixed and the probe's builder cannot deploy.

**Text** (`E8V1.ini`):

```
9801=Raise a base. The Palace lands in twelve minutes on the rock shelf south-east of the yard. Keep the shelf clear.
9802=The mercenary company on the northern rock fights for us while the pay is good and its losses are light.
9803=Enemy carryalls. They know where we have landed.
9804=The Palace is in descent. Clear the landing shelf.
9805=The Emperor is on Arrakis. The Palace must not fall. Sardaukar may now be trained at the Barracks.
9806=Carryall inbound: the Palace guard.
9807=The mercenary captain complains of his losses. One more bad day and he takes his company home.
9808=The mercenaries have had enough. The company is going home.
9809=The Baron's Palace. Burn it and the pact is paper.
9810=The Baron's Palace is gone, and his gold with it. The Duke recalls his banners: House Atreides is out of the war.
9812=The Harkonnen spice works are destroyed.
9813=The Baron is beaten. The pact is ash.
9814=A Harkonnen raid is coming down beside the landing shelf.
9815=The Palace has fallen.
```

**Checks before the owner plays.** game_test: band-8 assertions; power and purse of the four computer sides; on
the built map no cell of the shelf is placeable for us at tick 17999 with a base built out to the beachhead's
south-eastern rim; at 18000 the palace stands at (27,56) at full health with every cell on rock, an enemy tank
parked there has become ours; the Sardaukar on the strip with a barracks from then on and not before; the palace
destroyed after 18000 loses, an empty map before 18000 loses only by "everything lost"; the company's two
thresholds (units removed through the test hooks with the counters set) give 9807, then 9808 with its computer
player off, no further party, and its field units with a Retreat order; the Baron's palace removed makes sides
0 and 3 allies in both directions with side 0's computer player off and its units under a Retreat order, and
**for 20000 ticks afterwards nothing of the Atreides fires on anything of ours - tested with an Atreides attack
group on its way to our base at that moment** (the case a change of stance alone gets wrong); the palace
captured instead of destroyed does the same and puts the Death Hand on our strip; both Harkonnen sides removed
wins with the Atreides alive; save / load across the landing and across the split.
Probe: idle and `build`, six seeds; the ticks at which the company warns and quits in each run (they should fall
between 20000 and 45000 with an idle player and later with a builder - else the thresholds move).
**Knobs,** in the order of 5.3: the three early landings (1500 / 1500 / 3500) and the first attacks; the company's
thresholds and frigate lists; the turrets on the Baron's spur; Harkonnen credits. If the open shelf proves too
hard to hold: move it two cells nearer the beachhead (the gap must stay four cells) before touching the enemy.

#### E8 as built (2026-11-26)

Files: `campaigns/emperor/E8V1.{ini,mis.txt,MIS,map.txt,MAP}`; `campaign.ini` gains a comment line. Overview: the
lead's work folder `emperor/E8V1-overview.png` (Enhanced, revealed); probe reports `emperor/e69/probe/e8/`
(`idle_s*.txt`, `build_s*.txt`, `summary.txt`; `nopalace/` = the build pilot with the palace lose rule taken out, to
measure the base alone; `map.png` the tool's map picture).

*Map* (84x100, BLOXBAT / TILEATR6, seed 83; `check`: 0 errors, 0 warnings, 0 unknown joins). As sketched: our
beachhead over the west edge (cliff all round, ramps east 21,50 and south 12,59); the company's camp in the north-west
corner (cliff east and south, ramp 17,13); the Atreides over the north and east edges (cliff along the south; with
`lobes` low the south-west face came out as open rough ground, so they have no single ramp but a wide rough slope);
the Baron over the east and south edges, cliff round the spur and the west, open to the north-east, the palace at
58,77 on the spur with four rocket and two gun turrets round it; the spice works over the south edge with a ramp
north. Sand cliffs: the long one through the middle (36,42 - 48,63), the short one between our field and the company,
and six more short ones in the open (for the cliff share). Masses over all four edges. Spice in stepped blocks
(`fringe=2`), five blooms, worm 44,66.

| Measure | E8V1 | Band 8 |
|---|---|---|
| Cells / buildable rock % | 8400 / 24.0 | 7200-9216 / 22.1-26.5 |
| Cliffs + rough % | **9.3** | 13.8-16.8 |
| Spice (thick) | 1386 (486) | 1130-1495 (410-486) |
| Base distance / narrowest way | 136 / 7 | 96-140 / 5-10 |
| Cliff in lines of 40+ % / spice elongation / rock fill | **14** / 2.13 / **0.94** | 70-90 / 2.11-2.24 / 0.74-0.75 |

The three misses are shape measures (reported, not enforced - 10.1), as in E6: the long cliff lines of the originals
come from tails, and the tool starts a tail only where a plateau's cliff run ends inside the map.

*The landing shelf.* 35 cells of buildable rock (25..32 x 52..61), no cliff; the palace's 3x3 at 27,56 is all
buildable rock. No other buildable cell lies within six cells of it (game_test), so the placement rule (two cells)
can never reach it: with walls on every cell the rule allows on the beachhead (90 of them), no shelf cell is
placeable at 17990. **Found while testing:** Add Building method 1 lays concrete only on free cells
(`addConcrete` skips cells with a unit or crate), and a building's start health is half its hit points plus half
times its share on concrete; with less than all of it on concrete it decays to half. So a unit standing on the shelf
at 18000 costs the palace hit points (a parked tank: 5570 of 6000) and a slow decay to 3000 - which is what 9804
"Clear the landing shelf" now means in play. Nothing on the shelf: the palace lands whole and does not decay.

*Sides and computer players* as the sheet, with these tuning changes (all inside band 8, one class per probe step):

| | Sheet | As built | Band 8 |
|---|---|---|---|
| Enemy credits | 8000 + 9000 + 4000 = 21000 | **7000 + 7000** + 4000 = 18000 | 15000-28000 |
| Spice works: first attack / between / strength / build rate | 6000 / 6000 / 80 / 1100 | **10000** / 6000 / **60** / **1150** | 6000-10000 / 6000-7000 / 60-100 / 950-1150 |
| Atreides | 8000 / 7000 / 60 / 1050 | 8000 / 7000 / 60 / **1150** | |
| Baron | 9000 / 6500 / 70 / 1000 | 9000 / 6500 / 70 / **1150** | |
| Air strike and Fremen / Death Hand not before | 13000 / 12000 | **20000 / 16000** | - |
| Starport buying | yes | yes, from what is held above 12000 (`CashStash[8]`) | buys at starports |
| Company: warns / quits | 12 lost at 1.5 / 22 at 2.5 | **16 at 1.1 / 28 at 1.25** | - |

Enemy start: 57 buildings + 15 turrets, 30 units worth 11070; power 2020/1675, 2220/1910, 1220/830 and the company
1200/805 (all over 200 spare). Our side: yard, wind trap, 14 units worth 6180 (4 Sardaukar).

*Deliveries* (hunting, carryall; band: 6-15 lists worth 8900-11750, the first at 1-3000, the last by 24000):

| Tick | Sheet | As built |
|---|---|---|
| 1500 | side 4: 6 light infantry at b; side 1: 5 troopers at a | the same |
| 3500 | side 0: 4 light infantry, 2 trikes at c (20,33) | the same at **c = 14,31** (20,33 lies three cells from our field; 11.2: never on our nearest spice) |
| 6000 | side 1: 2 combat tanks, 3 troopers (1670) | **2 quads, 3 troopers (1070)** |
| 9000 | side 0: 2 quads, a combat tank (1500) | **2 trikes, 2 light infantry (700)** |
| 12500 | side 4: siege tank, 2 quads, 4 light infantry (1700) | **15500**: 2 quads, 2 troopers, 2 light infantry (1080) |
| 17000 | side 1: 2 combat tanks, a missile tank at d (37,59) | the same |
| - | - | **20500**: side 4: siege tank, 2 quads, 4 light infantry at b (the sheet's 12500 list, after the landing) |
| 24000 | side 0: sonic tank, combat tank, 3 troopers at c | the same |

Nine lists worth 10370 (sheet: eight worth 10690). The Atreides lists only while the pact holds (`!split`).

*Script* - the sheet's, with three additions. (1) At the split the Duke's ornithopters are removed (Destroy Unit,
silently, with an object filter: unit type 20): game_test found an air strike launched just before the split still
strafing our units after the stance change (ornithopters fly to a target tile and ignore diplomacy). (2) The Atreides
hunting lists carry `!split`. (3) Messages carry `duration=`; RevealMap of the company's camp at tick 1 (radius 9) and
of the shelf at 100 (radius 4).

*Untried events, proved by game_test on the real mission (no fallback needed):* Add Building method 1 (the palace at
27,56 at 18000, enemy tank on it becomes ours, Sardaukar on the barracks strip afterwards, not before); Activate
Timer on an Interval (the guard at 24000); Set AI Property on byte 1 (enabled) for the company and for the Atreides;
Select Unit without a filter + Order Retreat (every armed unit of the side gets a Move to its base position; 64 at
most); Casualties on side 6; Destroy Unit with a filter.

*Marches* (temporary log in `doAttackBuildings`, removed): the spice works march 5 units at ~11000, then 0-5 every
~6000-7000 (they are the only computer player whose marches carry real weight before 20000); the Baron and the Duke
send 0-3 per march - their home guards (300, sqrt of a big base area) take nearly every new unit (the 10.6 trap at
its full size; a guard of 200 changed nothing measurable and made the idle player die earlier, so 300 stays). Their
weight reaches us as hunters instead: the scripted lists and the starport purchases (frigates of 1-6 units every
~2000 ticks from ~11500). Targets: side 3 while it lives; the company (6) for some marches (it has more objects near
the Atreides); the worm once both are gone.

*Probe* (Normal, seeds 0, 11 ... 55; idle 40000 ticks, `build --assault-from 24000` 70000 ticks; references 11.2):

| | E8 | Target (11.5) | References |
|---|---|---|---|
| Idle: lost at | **12567-19639** (median ~15300) | 18000-26000 | O8V1 23397-24309; H8V1 12371-12611 |
| First damage | 2090-2134 (the 1500 landings) | 1500-2500 | O8V1 1043; H8V1 3660 |
| Build pilot: lost at | **18910-21951** - every run by the palace, 900-3900 ticks after it lands | 28000-38000 | O8V1 33733-37477 |
| Build pilot, base only (palace lose rule taken out) | 20215-22247 | - | - |
| Build pilot: first building lost | 12619-16902 | - | - |
| Enemy army, idle, 10k / 20k / 30k | 23.0-23.8 / 29.4-36.6 / 29.3-47.1 | 18-23 / 26-32 / 35-42 | O8V1 21 / 30 / 38; A8V1 15 / 25 / 41; H8V1 24 / 47 / 67 |
| Company warns / quits (idle) | 4 of 6 warn at 23151-27764, 3 quit at 24203-28326 | 20000-45000 | - |
| Company warns / quits (build) | 6 of 6 warn at 21735-25191, 4 quit at 22681-28362 | later than idle | - |

Reading:
- **E8 is harder than the sheet's target on the two survival lines.** The idle player dies between H8V1 and O8V1
  (O8V1's player has its allied mercenaries next door; ours are 40 cells away), the build pilot about 10000 ticks
  before its target. What kills: up to 15000 the scripted hunting lists and the spice works' first march (5 units,
  siege tanks among them, against the pilot's infantry); from 16000 the starport purchases of the Baron and the Duke
  (hunters) and the raid at 17000. The tuning above moved the idle loss from 11687-12999 and the build pilot from
  17527-19605; every knob of the sheet's list in the softer direction is now at or near its band limit.
- **The palace falls in every build run**, 900-3900 ticks after it lands: the pilot never sends a unit to the shelf,
  the 17000 raid waits next to it, and the palace draws every march and hunter (AttackBuildingPriority 60 / 40). It
  is the case the probe cannot play (11.8); a human who clears the raid before 18000 and builds turrets on the shelf
  is the play-test's question. A first guard with the landing (+600 instead of +6000) and a lighter raid were tried
  (three seeds) and did not save the undefended palace; the sheet's values stay.
- The company bleeds mostly after the player has fallen (the Houses then turn on it); while the player lives it
  loses 0-21 units by 20000 at about one loss per kill, so the sheet's ratios (1.5 / 2.5) were never reached. The
  thresholds were lowered so that it warns and quits inside the window in most runs; in play it depends on whether
  the player fights beside its parties.
- Knobs if the owner finds E8 too hard, in this order: the starport purchases (`CashStash[8]` 12000 -> 20000: the
  army at 30k drops to ~30k, the base lasts about 1000 ticks longer), the 17000 raid (lighter, or at 15500 so that it
  hits the base before the palace is down), the first guard with the landing, then the spice works' first march.
  Too easy: the sheet's credits (21000) and the 6000 / 9000 lists back.

*game_test* (E8 block at the end of `testEmperorCampaign`): band-8 assertions on the compiled files (timing, build
rates, strengths, guard, credits, deliveries; the company block); map size / spice / worm; our yard + wind trap + 14
units; enemy core / turrets / army in band 8; the diplomacy; power +200 and purse >= 400 for sides 0, 1, 4, 6; the
shelf (35 cells, the palace cells, the gap); (a) walls out to the rim, no shelf cell placeable at 17990, no Sardaukar
on the strip; at 18001 the palace at 27,56, an enemy tank on it now ours (and the palace short of full health, see
above), the clock gone, the shelf placeable round the palace, Sardaukar on the strip, the guard by 24900; the palace
destroyed loses; (a2) nothing on the shelf: the palace lands whole and does not decay; (b) before the landing only
"everything lost" loses; (c) the company: counters set to 21 / 10 -> warned, no switch-off; 33 / 10 -> computer player off,
every armed unit ordered to its base position, still our ally, no party up to 28000; (d) the Atreides marching
(their computer player on, the Harkonnen held), the Baron's palace destroyed - and in a second run captured by an
engineer: 0<->3 and 0<->6 allies both ways, 0<->1 still allies, the Duke's computer player off, his units ordered
home, **no Atreides hit on anything of ours for 20000 ticks** (from 20 ticks after the split: shells in flight), and
after the capture the Death Hand on our strip; (e) both Harkonnen sides removed: won with the Atreides alive; (f)
everything of ours destroyed: lost; the 1500 landings and the company's answer (a hunting carryall party) at 1800; the company block (seven
parties by carryall, none by frigate; 3 or more kills and at most 2 losses by 3000 with an idle player, 5 by 6000); save / load round trips across
the landing and across the stand-down (identical).

*For the owner's play-test.* (1) The pace above: E8 is harder than planned for the probe's pilots. (2) Whether the
shelf can be held from 18000 with what a player has by then (the 17000 raid, turrets on the shelf, repairs). (3) The
palace's health when units stand on the shelf at the landing (a real cost now, see above) - keep, or clear the shelf
by script before the landing? (4) The company's thresholds (20 / 1.1, 32 / 1.25) and whether its parties help enough. (5) The 11.8 question 3: a captured
Baron's palace gives the Death Hand (tested; kept as designed).

*Tuning pass 2026-11-26.* Goal: the build pilot's median loss at 28000 or later, the idle player's loss at
18000-26000. Only mission data changed; the landing, the company quitting and the Baron's palace stand-down are as
above (their game_tests pass unchanged). Probe as above (Normal, seeds 0, 11 ... 55; idle 40000, build
`--assault-from 24000` 70000, nopalace = the build pilot with `Lose if landed !palace` taken out). Reports:
`emperor/e69/probe/e8-tune/<step>/` (`summary.txt` per step). Lost at: min / median / max.

| Step | Change (on top of the step before) | Idle | Build | Nopalace |
|---|---|---|---|---|
| 0 | as built (reproduced) | 12567 / 15263 / 19639 | 18910 / 19138 / 21951 | 20215 / 21559 / 22247 |
| 1 | `CashStash[8]` 12000 -> **20000** (Duke, Baron) | 12567 / 15271 / 19748 | 19343 / 19705 / 23588 | 19831 / 20959 / 23831 |
| 2a | 17000 raid lighter: **1 combat tank + missile tank** (was 2 + 1) | 12567 / 15271 / 19672 | 19288 / 19733 / 26270 | 20535 / 21511 / 26471 |
| 2b | ... and at 19500 instead of 17000 (rejected: after the landing it goes straight for the palace) | 12567 / 15271 / 19748 | 19594 / 19661 / 21315 | 20951 / 21855 / 25079 |
| 3 | 2a + **3 Sardaukar with the palace** at 18000 (an extra Reinforcement on `land`; the guard timer unchanged, next drop 24000) | 12567 / 15271 / 19747 | 19419 / 20167 / 20888 | 20743 / 21559 / 28759 |
| 4 | first attacks Duke 8000 / Baron 9000 -> **10000**; between: works 6000, Baron 6500 -> **7000** | 13671 / 14239 / 15943 | 17447 / 21187 / 21749 | 17447 / 22415 / 28071 |
| 5a | the 15500 list (works) -> **22000** | 13671 / 14239 / 15943 | 19098 / 21106 / 22480 | 19591 / 22455 / 31943 |
| 6a | the works' home guard 250 -> **300** (the Duke's and the Baron's value) | 12839 / 15423 / 19544 | 20358 / 21145 / 22480 | 21575 / 22951 / 25062 |
| 7b (kept) | the 6000 list (Baron) -> **12000**, the 9000 list (Duke) -> **14000** | 14455 / 15927 / 19782 | 20456 / 21394 / 21773 | 22678 / 22903 / 23047 |
| 7c | instead of 7b: those two lists -> 21000 / 23000 (not kept: five lists in 3500 ticks after the landing) | 14743 / 16655 / 20576 | 20579 / 21353 / 21960 | 22055 / 24239 / 25079 |
| 7d | 7b + Baron strength 70 -> 60 + enemy credits 18000 -> 15000 (band minimum) (not kept: no effect) | 14455 / 15927 / 19782 | 20456 / 21532 / 22182 | 22678 / 22919 / 23191 |
| 8 | 7b + special weapons Duke 20000 -> 30000, Baron 16000 -> 26000 (not kept: no effect) | 14455 / 15927 / 20631 | 20566 / 21116 / 21674 | 22535 / 23783 / 26199 |
| 9 | 7b with the Duke / Baron first attacks back at 8000 / 9000 (not kept: worse on both) | 14391 / 15191 / 20374 | 19672 / 20716 / 21995 | 21927 / 22319 / 26871 |

Final values (step 7b): enemy credits 7000 + 7000 + 4000 (unchanged); all three computer players first attack 10000,
between 7000, home guard 300, build rate 1150 (unchanged); strength works 60 / Duke 60 / Baron 70 (unchanged);
starport buying above 20000; hunting lists 1500 (two), 3500, **12000** (Baron: 2 quads, 3 troopers), **14000** (Duke:
2 trikes, 2 light infantry), 17000 (Baron at the shelf: **combat tank, missile tank**), 20500, **22000** (works: 2
quads, 2 troopers, 2 light infantry), 24000 - nine lists worth **9670** (band 8900-11750); Sardaukar x3 with the
palace at 18000, then every 6000. Enemy army (idle) at 10k / 20k / 30k: 22.1-24.3k / 29.2-34.7k / 27.3-34.5k (as built
23.0-23.8 / 29.4-36.6 / 29.3-47.1; target 18-23 / 26-32 / 35-42) - the late army is now under its target because the
Houses no longer buy before 20000 credits.

Result: **the band limits were reached before the targets.** Idle median 15263 -> 15927 (target 18000-26000), build
pilot median 19138 -> 21394 (target 28000+), base alone 21559 -> 22903. Every knob in the builder's list is now at or
near its band-8 limit (first attack 10000, between 7000, strength 60/70, build rate 1150, credits had no measurable
effect at 15000), and the hunting lists are no longer what kills. What the temporary logs of this pass showed (a
building-lost line in the probe and a march-strength line in `doAttackBuildings`, both removed):
- The idle player's yard and wind trap fall at 11000-15000 to the Duke's and the Baron's first marches (10000) and
  their surviving hunters; a later first march is only a bigger one (step 4: idle 1000 ticks worse).
- The build pilot dies to the three **second marches**, all leaving within ~1000 ticks of each other (seed 0: works
  18420 strength 5700, Baron 19111 strength 9500, Duke 19350 strength 7500; the first marches at 11000-11300 were
  3700 / 5900 / 1700). Their home guards (300) are full by then, so everything built since the first march goes. The
  palace and the base fall within 1000-1500 ticks of each other at 20500-21800 whether or not the palace loses the
  game.
- Knobs outside band 8 / the 11.2 rules, if the owner's play still finds E8 too hard: the Duke's and the Baron's home
  guard above 300 (keeps the second marches home; game_test asserts 250-300 now), a random spread of the march timing
  (CAI byte 0xf6e, as E5 uses 10 %) so the three second marches do not land together, or a FreePercentage / build rate
  slower than 1150. The probe pilot still never defends the shelf, so how much of the gap a human closes is the
  play-test's question.

*The company, tuned (2026-11-28).* Owner report: "the Mercenaries in E8V1 are a bit passive." The company is the
player's ally (side 6, hired, home in the north-west camp), and it *was* passive; this pass measured why and fixed it
in `E8V1.mis.txt` only (map unchanged). Probe: `d2k --balance-probe` (idle 40000 ticks, `--pilot build
--assault-from 24000` 60000, seeds 0, 11, 22, 33; the report now carries the ally's lost / kill columns) and
`D2K_TEST_E8_ONLY=1 D2K_E8_PROBE=<ticks> game_test` (the company's armed units, centroid, kills and losses per 500
ticks with an idle player; `D2K_E8_PROBE_UNITS=<tick>` / `D2K_E8_PROBE_NEAR=<tick>` print its party units / the enemies
near them).

*Why it was passive.* (1) **Its parties never left the camp.** A scripted *frigate* delivery on a computer-player
side does not make a hunting group: `groupNewUnits` puts the units of a frigate delivery (`type == 2`) into the base
group (`B(0x1d3c)`), and only carryall deliveries get their own group with the deploy action (hunt). The company has
no marches (`FirstAttackBuildingDelay = 1000000000`, required by 11.2), so the new units only guarded the camp: with an
idle player its first kill came at tick 14690-15000 (the Houses had to walk to its camp), 4-13 kills by 20000, and
nothing at all before the player was dead. (Same machinery in E6, where the player is next door to the camp and the
enemy company's frigate parties meet him on the way; not touched.) (2) **A carryall party alone is not enough.** First
try (parties every 4000 / 8000 at the beachhead's east ramp, or at the Atreides landing site): a hunter group takes
`nearestHostileThing`, the nearest enemy *unit* of the moment, anywhere on the map, and with nothing hostile near the
beachhead that is a harvester at the Atreides or the spice works - the party crossed the map and died at a base,
7 units lost for 0-1 kills. (3) Its economy is not what holds it back: 3000 credits, no refinery, builds nothing
(`UnitBuildRate 250000`) - its army is the scripted free deliveries; nothing to sustain, so no income was added.
(The 1700 credits left after 1500 ticks are spent by the starport's own upkeep.)

*The change.*

| | Before | After |
|---|---|---|
| Parties | 2 frigate lists every 6500 / 13500 (7 and 6 units): they sat in the camp | **7 carryall parties, hunting,** each set down beside one of the Houses' landings or marches a few hundred ticks after it, so the nearest enemy is the landing party: 1800 (answers the 1500 landings, 4 troopers + 2 quads at 26,47 east of the beachhead), 3800 (the Atreides at c: 3 troopers + 2 quads at 16,34), 10800 (the works' first march: 2 Ordos tanks, 3 troopers, a quad at 16,62), 12300 (Baron's 12000 list: 2 Ordos tanks + 3 light infantry at 26,47), 14300 (the Duke's 14000 list: 3 troopers + 2 quads at 16,34), 20800 (the works' 20500 landing: 2 Ordos tanks + a siege tank at 16,62), 24300 (the Duke's 24000 party: a combat tank, 2 quads, 2 troopers at 16,34) |
| Gating | port stands, not quit | the same (`m_port`, `!quit`) |
| Warns / quits | 16 lost at 1.1 / 28 at 1.25 | **20 at 1.1 / 32 at 1.25** (it takes part now and bleeds, so the thresholds move up; it still quits in 28000-32000 in 4 of 8 runs and always before it is spent) |
| Everything else (AI block, garrison, diplomacy, stand-down) | | unchanged |

Rejected on the way: a party raiding the Atreides' north spice field at 8000 (7 lost for 1 kill - it runs into the
Atreides turrets); frigate parties with `GuardBase = 0` (they only stand in the new-units group). The gap 4500-10800
is left as it is: the Houses land nothing in it either (the sheet's own gap), and a party sent into an empty field
goes for a harvester (above).

*Before / after* (Normal, seeds 0, 11, 22, 33; the player idle / the build pilot; the company's numbers are its own):

| | Before | After |
|---|---|---|
| Company's first kill (idle) | 15000-17000 (14690 in the log) | **2300-3000** |
| Company's kills at 5000 / 10000 / 20000 (idle) | 0 / 0 / 4-13 | **6-9 / 6-9 / 20-23** |
| Same, build pilot | 0 / 0 / 0-4 | 7-11 / 7-11 / 19-29 |
| Company's losses at 10000 / 20000 | 0 / 0-9 | 11 / 27 |
| Company warns / quits (idle; approximated from the 1000-tick rows) | not in 4 of 8 runs; 30000-40000 when at all | warns 14000-18000, quits 28000-31000 (3 of 4) |
| Armed units of the company at 10000 / 20000 | 15 / 28-36 (a parked garrison) | 8 / 8 (the garrison; the parties are spent) |
| Idle player lost at (min / median / max) | 15335 / 17962 / 21486 | 20063 / 21506 / 21579 |
| Build pilot lost at | 19330 / 21339 / 22548 | 19906 / 20775 / 21738 |
| Idle player: first unit lost / first building lost | 2597-2599 / 14149-20039 | **4303-11388 / 19612-21548** (the first damage to a player object stays 2134: the 1500 landings are not touched; the 1800 party then takes them) |
| Palace falls | in every build run, 900-3900 ticks after it lands | the same (the pilot never defends the shelf) |

So the mission is not made much easier: the idle player loses its first unit 1700-8800 ticks later and its base about 3500 ticks later (median 17962 -> 21506), the build pilot (who never
fights back) dies at the same time, 20000-22000, because the palace falls to the second marches (see the tuning pass);
what changed is that the company is in the fight from tick 2300 instead of tick 15000, kills about 20 enemy units by
20000 and then goes home when it has bled. Winnability is the play-test's question as before (the win still needs both
Harkonnen bases; the company never attacks a base).

### 11.6 E9 · The Lion Throne

**Story beat.** The Baron's field army is gone and the pact with it, but nobody is beaten at home: Harkonnen,
Atreides and Ordos have understood at last who kept their war alive, and all three march on the palace. It stands
in the middle of the northern desert, on the rock where the Bashar raised a nameless outpost in the first mission;
now it flies every banner the throne owns. There is nobody left to buy and nothing left to hide. The mission is
the original's finale turned round: the player holds the Emperor's seat.

**Briefing** (`Music=ARAKATAK.AUD`):

> Bashar. There is nothing left to hide and no one left to deceive. The Houses that bled each other at our bidding
> have found a common enemy at last, and it is us. Harkonnen, Atreides and Ordos are gathering on every side of the
> Palace. Good - an enemy who gathers spares us the trouble of hunting him.
>
> The Palace stands on the rock where you raised your first outpost under no banner. Now it flies every banner the
> throne owns, and it goes no further. The Emperor will watch from it. Every Sardaukar on Arrakis is yours: the last
> companies come by carryall, the Guild still sells what it can land, and the Barracks will raise more for as long
> as the Palace stands. Our watchers give the Houses twenty minutes to join hands. Use every one of them.
>
> Break them at the walls. Then hunt them down, House by House, and the contest is over. The throne keeps what it
> lent.
>
> Objective: Defend the Imperial Palace. Destroy all Harkonnen, Atreides and Ordos forces.

**The mission in one paragraph.** The original finale in the original manner, from the other chair: a full base
round the palace in the middle of a big map, four enemy bases round it - two Harkonnen, one Atreides, one Ordos -
with palaces, starports and every House weapon, at the top of band 9 on every line. Three acts. *The stand:* the
mission clock counts twenty minutes; hunting parties from the second minute, the nearest bases marching from the
fourth, all three reinforcement channels feeding the defence. *The assault:* at 0:00 every computer player marches
at once with everything outside its home guard, and three heavy parties land on three approaches. *The
counter-attack:* the Guild's last lift and the last Sardaukar arrive, and the player destroys four bases one by
one while the Baron's Death Hand and the Duke's air strikes keep falling. No trick, no ally, no shortcut.

**Map** - 100x110, BLOXBGBS / TILEATR3, stage 9. Rock 28.8 % of the sketch's polygons (band 20.8 .. 29.2: at the top -
no further rock; landmarks are sand cliffs), thick spice blocks 879 cells (band 540 .. 1107; about 1900 with the
fringe, band 1180 .. 2316).

```
                         north
+--------------------------------------------------+     P  the Imperial palace    E  our yard
|################...................###############|     1  Harkonnen base   h  the Baron's palace
|#################......:::::......############h###|     4  Harkonnen forward base
|#######0#########........:::::.....###############|     0  Atreides base (with its palace)
|################.....^^^...........=#######1######|     2  Ordos base (no palace)
|###############........^^^^.........##############|     n e s x  where their carryalls set down:
|#############.=...........^^^........#############|        north, east, south-west, west
|....................:::::..^^.........############|     w  sandworm
|...........::::........::::::.........=.##########|     #  rock  .  sand  :  spice  ^  sand cliff
|.............:::::.........::::.............#.....|     =  ramp / way up
|......^^..................n.......................|
|......^^..............###=##......................|
|.......^^.:::::....############....:::::.....::::.|
|.......^^..:::::..##############.....::::::.::::..|
|......^^..:::::...#######P######=......:::::......|
|......^^..........####E########....e.^^...........|
|......^........x...=##########.......^^.....######|
|......................#####.........^^....########|
|..................s.................^^...#=#######|
|......................::::::::.......^^...####4###|
|............................:::::.....^...########|
|.....#......................................######|
|###########.=....::::..^^^.......w................|
|#############...........^^^^^...:::::.............|
|##############..............^^....::::::..........|
|######2######....:::::.......^^......:::::........|
|#############.....:::::...........................|
|#############.....................................|
|############......................................|
+--------------------------------------------------+
```

| Feature | Cells | Notes |
|---|---|---|
| The palace plateau | (38,45) (48,41) (59,43) (64,51) (62,61) (54,66) (43,66) (36,57) | the middle of the map; cliff all round except **three ways in: the north ramp (50,41), the open east slope (64,55), the south-west ramp (38,62)**. About 520 cells: the starting base and room for as much again |
| Harkonnen base | (70,0) (100,0) (100,31) (89,34) (79,29) (73,20) (69,9) | north-east corner; cliff along the south-west with ramps at (77,29) and (70,14); the Baron's palace in the far corner (93,7) - no shortcut this time |
| Harkonnen forward base | (100,62) (89,60) (83,67) (84,78) (91,84) (100,82) | over the east edge, the nearest enemy to our east slope; ramp west (84,71) |
| Atreides base | (0,0) (32,0) (34,10) (29,20) (18,25) (0,23) | north-west corner; ramp south-east (28,20) |
| Ordos base | (0,86) (10,82) (22,85) (27,93) (25,110) (0,110) | south-west corner; ramp north-east (24,87) |
| Sand cliffs | north (43,14) (51,18) (57,25); south (47,87) (57,91) (61,99); west (13,38) (17,47) (13,60); east (76,60) (74,68) (77,76) | they bend each House's road onto one of our three ways in: Harkonnen and Atreides share the north ramp, the forward base has the east slope, the Ordos the south-west ramp |
| Spice | a ring round the palace - north (39,25)-(61,34), east (70,43)-(87,54), south (43,71)-(65,80), west (20,45)-(32,56) - and the far fields: north-west (21,30)-(35,35), north (46,4)-(59,9), south-east (64,88)-(84,98), south (33,84)-(46,104), east (88,43)-(96,51) | the ring is ours for the first minutes and the first thing the marches cross |
| Drop points | n (52,38) off the north ramp; e (70,58) below the east slope; s (37,70) below the south-west ramp; x (31,61) on the western sand | none on the plateau, none on spice |
| Worm | (66,84) | |

Distances from the palace in a straight line: the forward base 47 cells, the Harkonnen yard 53, the Atreides and
the Ordos yards about 57. Every enemy is nearer than in the original finales, whose bases lie 90 .. 176 steps apart by
vehicle (11.2) - ours will come out at the bottom of that band or just under it (`check` will say). That, not a
bigger army, is where the difficulty comes from.

**Sides.**

| Side | House | Role | Tech / credits | Base: core + turrets | Units at the start |
|---|---|---|---|---|---|
| 3 | Emperor | the player | 8 / 7000 | 12 + 4: Imperial yard, **Imperial palace**, barracks, refinery with its harvester, Imperial heavy factory, starport, outpost, 5 wind traps; 4 gun turrets (two at the north ramp, one at each of the other ways in) | 6 Sardaukar, 4 combat tanks, 2 siege tanks, 2 missile tanks, 2 quads: 16 worth 8000 |
| 1 | Harkonnen | main base, north-east | 8 / 10000 | 30 + 10: yard, 12 wind traps, 3 refineries, 2 barracks, light factory, 2 heavy factories, outpost, research centre, high-tech factory, starport, **palace**, repair pad, 3 silos; 6 rocket and 4 gun turrets | a Devastator, 3 combat tanks, a siege tank, a missile tank, 2 quads, 2 troopers, 2 light infantry: 12 worth 5830 |
| 4 | Harkonnen | forward base, east | 8 / 5000 | 13 + 4: yard, 5 wind traps, refinery, barracks, light and heavy factory, outpost, repair pad, silo; 2 rocket and 2 gun turrets | 2 combat tanks, 2 quads, 2 troopers, 2 light infantry: 8 worth 2480 |
| 0 | Atreides | north-west | 8 / 8000 | 24 + 8: yard, 10 wind traps, 2 refineries, barracks, light and heavy factory, outpost, research centre, high-tech factory (upgraded), starport, **palace**, repair pad, 2 silos; 5 rocket and 3 gun turrets | a sonic tank, 2 combat tanks, a missile tank, 2 trikes, 2 troopers, 2 light infantry: 10 worth 4180 |
| 2 | Ordos | south-west | 8 / 6000 | 18 + 5: yard, 7 wind traps, 2 refineries, barracks, light and heavy factory, outpost, research centre, high-tech factory, 2 silos; 3 rocket and 2 gun turrets. **No palace** (11.2: no saboteur near our palace) | a deviator, 2 combat tanks, 2 raiders, 2 troopers, 2 light infantry: 9 worth 3380 |

Diplomacy: sides 0, 1, 2 and 4 allied with one another, all at war with side 3. Nobody is neutral, nobody changes.

| Computer player | First attack | Between attacks | Strength % | Unit build rate | Home guard | Notes |
|---|---|---|---|---|---|---|
| 4 Harkonnen forward | 5000 | 4500 | 70 | 700 | 250 | palace priority 60 |
| 0 Atreides | 8000 | 6000 | 60 | 650 | 300 | buys at its starport; air strike and Fremen not before 12000; palace priority 60 |
| 2 Ordos | 10000 | 7000 | 60 | 750 | 250 | deviators first; palace priority 60 |
| 1 Harkonnen | 14000 | 6000 | 60 | 600 | 300 | buys at its starport; Devastators; **Death Hand** not before 10000; **palace priority 150** (above the yard's 100: the Baron wants the throne) |

At 30000 every computer player's march clock is set and its strength raised to 100 for 3000 ticks (below). At
100000 all four build rates go to 400 (the soft cap of Atreides 8 / 9).

**Deliveries.**

| Tick | For | What | Where / condition |
|---|---|---|---|
| 2000 | side 4, hunting | 2 trikes, 4 troopers (960) | e |
| 4000 | **us, carryall** | 5 Sardaukar | the palace court, while the palace stands |
| 4500 | side 0, hunting | 2 quads, 4 light infantry (1000) | x |
| 5000, then every 5000, eight times (to 40000) | **us, carryall** | 3 Sardaukar: the palace guard | the court, while the palace stands |
| 7000 | side 2, hunting | 3 raiders, 3 troopers (1320) | s |
| 10000 | side 1, hunting | 2 combat tanks, a missile tank (2300) | n |
| 12000, 24000, 36000 | **us, starport** | 2 more Sardaukar on the port's list (never more than 5; 3 from tick 10) | while we have a port |
| 13500 | side 0, hunting | 2 combat tanks, 3 troopers (1670) | x |
| 17000 | side 2, hunting | 2 combat tanks, a deviator (2400) | s |
| 20000 | **us, carryall** | 6 Sardaukar | the court |
| **30000** | side 1, hunting | a Devastator, a combat tank, a siege tank (2450) | n |
| **30000** | side 0, hunting | a sonic tank, 2 combat tanks, 3 troopers (2670) | x |
| **30000** | side 2, hunting | a deviator, 2 combat tanks, a siege tank (3100) | s |
| 37500 | **us, frigate** | 4 combat tanks, 2 siege tanks, 2 missile tanks, 4 Sardaukar: the Guild's last lift | if our port stands |
| 50000 | side 1, hunting | 4 combat tanks (2800) | e |
| 55000 | side 0, hunting | 2 sonic tanks (2000) | x |
| 60000 | **us, carryall** | 8 Sardaukar: the last companies | the court |
| 62000 | side 2, hunting | 2 quads, 2 combat tanks (2200) | s |

Enemy: 12 lists worth 24870 (band 9: 8 (7-14) lists, 10620 (7520-25770)): the first at 2000 (band 2000 (1000-5500)),
the last at 62000 (band 53000, up to 75000). Ours, free: 19 Sardaukar by carryall, 24 by the guard, the lift - 15400
in all with a Sardaukar at 200, where band 9 gives the player 0 (0-3700). That is the owner's "all three channels";
it is paid for on the enemy's side of the table (every line at the band's top, the joint assault, four bases at
47-57 cells) and it stops: the guard at 40000, the carryalls at 60000 - the counter-attack is fought with what the
refineries pay for.

**Script** (the part that is new):

```
timer 30000                                   # the mission clock: 20:00 until the Houses strike together

side 0 house=Atreides  tech=8 credits=8000
side 1 house=Harkonnen tech=8 credits=10000
side 2 house=Ordos     tech=8 credits=6000
side 3 house=Emperor   tech=8 credits=7000
side 4 house=Harkonnen tech=8 credits=5000
#            0 1 2 3 4 5 6 7
diplomacy 0 = A A A E A E E E
diplomacy 1 = A A A E A E E E
diplomacy 2 = A A A E A E E E
diplomacy 3 = E E E A E E E E
diplomacy 4 = A A A E A E E E

condition t10      Timer op== ticks=10
condition palace   BuildingExists side=3 building=palace_imperial
condition port     BuildingExists side=3 building=starport_h
condition guard    Interval first=5000 every=5000 runs=8
condition five     Timer op== ticks=22500
condition assault  Timer op== ticks=30000
condition calm     Timer op== ticks=33000
condition lift     Timer op== ticks=37500
condition late     Timer op== ticks=100000
condition done     Flag
condition bow      Timer inactive=1 op== ticks=450

# the Guild's list: Sardaukar in the trike's slot, three in stock, two more at 12000 / 24000 / 36000
event ChangeStarportUnit if t10 side=3 slot=0 unit=sardaukar
event SetStarportCost    if t10 side=3 unit=sardaukar default=1
event SetStarportStock   if t10 side=3 unit=sardaukar op=set value=3

# the palace guard, eight times
event Reinforcement if guard palace side=3 at=52,57 units=sardaukar*3

# the joint assault: every House marches now, with all it has outside its home guard
event ShowMessage   if five text=9905
event ShowMessage   if assault text=9906
event PlayMusic     if assault data=534f4c44415050522e415544                    # "SOLDAPPR.AUD"
event SetAIProperty if assault side=4 amount=0 value=100 data=003d0f0000         # strength (byte 0xf3d)
event SetAIProperty if assault side=4 amount=2 value=200 data=00180f0000         # march countdown (0xf18)
event SetAIProperty if assault side=0 amount=0 value=100 data=003d0f0000
event SetAIProperty if assault side=0 amount=2 value=400 data=00180f0000
event SetAIProperty if assault side=2 amount=0 value=100 data=003d0f0000
event SetAIProperty if assault side=2 amount=2 value=600 data=00180f0000
event SetAIProperty if assault side=1 amount=0 value=100 data=003d0f0000
event SetAIProperty if assault side=1 amount=2 value=900 data=00180f0000
event SetAIProperty if calm side=4 amount=0 value=70 data=003d0f0000             # back to the sheet's strengths
event SetAIProperty if calm side=0 amount=0 value=60 data=003d0f0000
event SetAIProperty if calm side=2 amount=0 value=60 data=003d0f0000
event SetAIProperty if calm side=1 amount=0 value=60 data=003d0f0000

# the counter-attack
event ShowMessage      if lift text=9907
event StarportDelivery if lift port side=3 units=combat_tank_h*4,siege_tank*2,missile_tank*2,sardaukar*4
event ShowMessage      if lift port text=9908
event SetBuildRate     if late side=0 op=set value=400      # and the same for sides 1, 2 and 4

# the end: the last word, then the win
event ShowMessage   if h1_base h1_units h4_base h4_units a_base a_units o_base o_units !done text=9913
event ActivateTimer if h1_base h1_units h4_base h4_units a_base a_units o_base o_units !done timer=bow
event SetFlag       if h1_base h1_units h4_base h4_units a_base a_units o_base o_units !done flag=done value=1
event Win           if bow
event ShowMessage   if !palace text=9914 once
event Lose          if !palace
event Lose          if my_base my_units
```

**The three acts, tick by tick.**

1. *The stand (0 to 30000).* The clock shows 20:00 and the briefing has said what it counts. A hunting party every
   2500-3500 ticks from 2000, on a different approach each time; the forward base marches from 5000 every 4500, the
   Atreides from 8000, the Ordos from 10000, the Harkonnen from 14000; the Death Hand from 10000, the air strike
   from 12000. On our side: 5 Sardaukar at 4000, 3 more every 5000, 6 at 20000, the port's list, and what the base
   earns. At 22500 the advisor counts five minutes (9905).
2. *The assault (30000 to about 36000).* The clock reaches 0:00 and is gone. "They are coming. All of them."
   (9906), the music changes. Three heavy parties land at n, x and s in the same tick - a Devastator, a sonic tank
   and a deviator among them - and every computer player's march countdown is set so that the four columns start
   200, 400, 600 and 900 ticks later with 100 % of everything outside their home guards (the columns need
   different times for 47-57 cells; they arrive spread over about a minute and a half, on all three ways in). At
   33000 the strengths go back to the sheet's.
3. *The turn of the tide (37500).* "The assault is broken. Now hunt them down, House by House." (9907) - said by
   the clock, not by a count of the dead, so it is also the signal to a player who is still fighting at his walls
   that nothing bigger is coming. If the port stands, the Guild's last lift lands in the same minute (9908).
4. *The counter-attack (to the end).* The guard's eighth and last drop is at 40000; the last companies, 8 Sardaukar,
   land at 60000 (9912) for a player who has held that long. Scripted pressure thins out (parties at 50000, 55000,
   62000); the bases keep marching on their rhythm and the palace weapons keep falling until their palaces are
   destroyed. The natural order is the forward base (nearest, weakest), then the Ordos or the Atreides, the
   Harkonnen last. At 100000 every surviving enemy builds at the fastest rate.
5. *The end.* When the last of the four has neither buildings nor units, the Mentat speaks the epilogue line
   (9913); 450 ticks later the mission is won.

**Win / lose.** Win: sides 0, 1, 2 and 4 have neither buildings nor units. Lose: the Imperial palace is destroyed,
at any time; or we have neither buildings nor units. Berserk for a House when its bases are gone (the Harkonnen
when both are).

**Balance against band 9 and the references.**

| | E9 | Band 9 (5.1) / references (11.2) |
|---|---|---|
| Player: tech / credits / start | 8 / 7000 / 16 buildings (12 + 4 turrets); 16 units worth 8000 | 8 (7-8) / 6500 (5000-8500) / 5 (0-10) buildings (A9V2: 12), 16 (11-25) units, 5240 (3310-9920) |
| Enemy sides / credits | 4 / 29000 | 4 (3-5) / 25500 (16000-31000) |
| Enemy bases: core / turrets | 85 / 27 | 77 (61-104) / 26 (24-30) |
| Enemy army at the start | 39 units / 15870 | 43 (36-62) / 13220 (11760-16500) |
| First attack / between / build rate / strength | 5000, 8000, 10000, 14000 / 4500-7000 / 600-750 / 60-70 | 13500 (5000-24000) / 4000 (4000-8000) / 775 (500-900) / 70 (30-100); the enemy buys at starports |
| Enemy deliveries | 12 lists, 24870; first 2000, last 62000 | 8 (7-14), 10620 (7520-25770); first 2000 (1000-5500); last 53000 (up to 75000) |
| Player deliveries | 43 Sardaukar and one frigate: 15400 | 0 (0-1), 0 (0-3700) |
| Probe, idle: lost at / first damage | target 16000-22000 / 2000-3500 | A9V1 18465-21425 / 6336-6359; H9V2 18739-19443 / 2052-2054; A9V2 25729-27585 |
| Probe, pilot `build`, assault from 40000: lost at | target 20000-33000: the builder dies before the joint assault or in it. A seed that survives the assault means too soft; no seed reaching 20000 means harder than A9V1 and H9V2 | A9V1 20913-23873; H9V2 18403-20131; A9V2 24993-35249 |
| Enemy army (idle) at 10k / 20k / 30k | target 28-32k / 40-45k / 58-64k | A9V1 28 / 43 / 60; A9V2 28 / 42 / 59; H9V2 28 / 42 / 63 |

Deviations: a start of 16 buildings where the largest original start has 12 - the owner's "full base, palace";
free deliveries far above the band - the owner's "all three channels". Compensation: the enemy at the top of every
band line, all four bases inside 57 cells, a palace that loses the mission, and the joint assault. If the probe
shows the idle player outliving A9V2's (27600), the order of knobs is the first attacks (5000 / 8000 / 10000 /
14000), then the three parties of the assault, then the guard (8 drops to 6) - never the enemy's credits first.

**Text** (`E9V1.ini`):

```
9901=The Houses need twenty minutes to join hands. Fortify the three ways up and gather spice while you can.
9902=Carryall inbound: Sardaukar for the Palace.
9903=Enemy carryalls on the approaches.
9904=Guild transport in orbit: more Sardaukar are for hire at the port.
9905=Five minutes. The Houses are forming up.
9906=They are coming. All of them. Hold the Palace.
9907=The assault is broken. Now hunt them down, House by House.
9908=The Guild's heavy lift is coming down. It is the last debt the Guild will pay.
9909=House Ordos is finished on Arrakis.
9910=House Atreides is finished on Arrakis.
9911=House Harkonnen is finished on Arrakis.
9912=The last companies have landed. There are no more Sardaukar to send.
9913=It is done, Bashar. Arrakis is a fief of the throne. The throne has never been so strong - and never so visible.
9914=The Palace has fallen. The throne is empty.
```

**Checks before the owner plays.** game_test: band-9 assertions; power and purse of the four computer sides (and
ours: the starting base has power to spare for its four turrets); no Ordos palace and no engineer in any list; the
Sardaukar in slot 0 with 3 in stock at tick 10 and at most 5 after the top-ups; the guard drop exactly eight times
and none without the palace; at 30001 the four countdowns are 200 / 400 / 600 / 900 and the four strengths 100, at
33001 the strengths are the sheet's; the lift only with a port; the palace destroyed loses at once; the four sides
removed shows 9913 and wins 450 ticks later; save / load across 30000. Probe: idle and `build`, six seeds each,
against the table; the tick and the size of each column of the joint assault (from the report's unit rows); a run
to 110000 for the soft cap. By hand, by the lead before the owner: one play through the assault on Normal.

#### 11.6 As built (2026-11-26)

Files: `campaigns/emperor/E9V1.{ini,mis.txt,MIS,map.txt,MAP}`; game_test `testEmperorE9` (its own function, after
`testEmperorE7`); `campaign.ini` gains one comment line. Overview picture: the lead's work folder
`emperor/E9V1-overview.png` (Enhanced, whole map revealed); probe reports `emperor/e69/probe/e9/` (`summary.txt` = the
tuning steps and the tables below; `final/` the committed mission; the `MARCH` / `SPECIAL` / `BLDLOST` lines come from a
temporary log in ai.cpp / combat.cpp, removed afterwards).

**Map** (100x110, BLOXBGBS / TILEATR3, the layout of the sketch; `check`: 0 errors, 0 warnings, 0 unknown joins):

| | E9V1 | Band 9 |
|---|---|---|
| Buildable rock | 25.8 % | 20.8 .. 29.2 |
| Cliffs + rough | **10.3 %** | 14.6 .. 17.7 |
| Spice (thick) | 1746 (677) | 1180 .. 2316 (540 .. 1107) |
| Base distance / narrowest way | 153 / **4** | 90 .. 176 / 5 .. 14 |
| Cliff in lines of 40+ / spice elongation / rock fill | **64** / 1.93 / **0.93** | 74 .. 94 / 1.74 .. 2.44 / 0.65 .. 0.80 |

Routes from the palace by vehicle: forward base 55 steps, Harkonnen 71, Ordos 74, Atreides 83 (straight line 47-57 as the
sheet says). The shape misses are the ones of E6 / E7 (reported, not enforced): four corner bases, a ringed central
plateau and five masses over the edges, joined by eight sand cliffs; the router leaves the north edge of the palace
plateau without its ramp statement (a ramp there made a ten-cell open slope), so **the north way up is a two-cell gap the
cliff leaves by itself (52,42)**; the south-west ramp (39,60) is three cells; the east slope (x 60-63, y 44-60) is open
and wide, as drawn. The forward base's plateau was made larger than the sketch (13 buildings did not fit).

*Objects:* the sheet's sides exactly - ours 12 + 4 turrets (palace 47,52 in the middle of the plateau, ten cells from
every way up; yard 42,48; refinery 57,48 towards the east slope) and 16 units; Harkonnen 30 + 10 (the Baron's palace in
the far corner, 93,5), forward base 13 + 4, Atreides 24 + 8 (the Duke's palace 3,3), Ordos 18 + 5 and no palace: 112
enemy buildings, 39 armed units worth 15870. No harvester is pre-placed: each refinery's free one comes by carryall at
tick 1. Power: ours 1220 / 980; every computer side 200 to spare (game_test).

**Deviations from the sheet, and why** (from the probe, one class per step; all values inside band 9):

1. *Computer players' timing:* Atreides first attack **18000** (sheet 8000), Harkonnen **24000** (14000), Ordos 12000
   (10000); unit build rates 800 / 750 / 850 / 700 for forward base / Atreides / Ordos / Harkonnen (700 / 650 / 750 / 600).
   With the sheet's values the build pilot lost at 19322-20604 and the idle player at 13159-18415, the enemy army stood at
   46-58k at 20000 (target 40-45k); the Atreides' first march at ~12000 - five units, sonic, siege and missile tanks -
   razed yard and palace on its own (BLDLOST log). The Harkonnen first march now leaves at 28560 with 24-35 units, just
   before the clock runs out, so it is part of the assault.
2. *The Atreides do not buy at their starport* (sheet: they do). Their frigates land as hunters at our walls; without them
   the enemy army is 30k / 47-52k / 65-72k at 10k / 20k / 30k and the builder lives 1000-3000 ticks longer. The Harkonnen
   still buy.
3. *Tried and not kept* (no effect or worse): the Harkonnen palace priority 60 instead of 150 (identical to the tick: the
   Baron never reached the palace before the end), Atreides strength 40 or no sonic preference, one harvester per refinery
   for everyone (they spend on units sooner - lost earlier), all strengths 40-45, a lighter 17000 Ordos party, no missile
   tank at 10000. Without the hunting parties of 10000-17000 only one seed in three lived longer.
4. *Text:* none changed. The guard drops land at 56,58 (the sheet's 52,57 is a wind trap on the built plateau); the
   hunting parties land at the sheet's n / e / s / x, which are all on sand, off spice and six cells or more from our units.

**Untried events, proved by game_test on the real mission:** the 20:00 clock from the `timer` line runs out at 30000 and
the assault fires on the next tick: SOLDAPPR.AUD, 9906, the three heavy parties (Devastator at n, sonic tank at x, deviator
at s), Set AI Property on 0xf18 / 0xf3d for all four sides (countdowns 200 / 400 / 600 / 900, strength 100) and back to
70 / 60 / 60 / 60 at 33001; the guard Interval with `runs=8` lands exactly eight times; Activate Timer on the `bow` timer
gives the win 450 ticks after the epilogue line (9913); the four "finished" lines; the soft cap (build rate 400 for all
four at 100001); save / load across the assault. No fallback was needed.

**Probe** (Normal, seeds 0, 11 ... 55; `idle` 40000 ticks; `build` assault from 40000, 70000 ticks; references 11.2):

| | E9 | Target (sheet) | References |
|---|---|---|---|
| idle: lost at | **16961-22521** (median 21180) | 16000-22000 | A9V1 18465-21425; H9V2 18739-19443; A9V2 25729-27585 |
| first damage | 2694 (every seed: the 2000 party below the east slope) | 2000-3500 | A9V1 6336; H9V2 2052 |
| build: lost at | **19923-28493** (median 23900); none reaches 30000 | 20000-33000 | A9V1 20913-23873; H9V2 18403-20131; A9V2 24993-35249 |
| enemy army, idle, 10k / 20k / 30k | 29.4-30.9k / 47.2-52.3k / 65.3-72.1k | 28-32k / 40-45k / 58-64k | A9V1 28 / 43 / 60; H9V2 28 / 42 / 63 |
| ms per tick (wall, Debug build) | idle 0.19-0.25, build 0.34-0.48; 0.66-0.68 with ~200 units on the map | - | - |

- *All four sides march with units on us* (log, build pilot): the forward base 3-6 units every ~5000 from ~10500, the Ordos
  1-7 from ~12500, the Atreides 8-12 at ~22000, the Harkonnen 24-35 at 28560. The marches that leave once our side is gone
  pick the worm's side (11.2), as in E6 / E7.
- *Palace weapons happen in every run:* the Death Hand at 11647 and 23423 (one hit leaves the palace 4976 of 6000 hit
  points: game_test), the air strike at ~12100 and ~23900, Fremen every ~4860 ticks from 12096.
- *The joint assault* (a probe run with every first attack and the hunting parties held, so the player lives to 30000 -
  an upper bound, the bases had not marched before): columns of 20 / 20 / 14 / 28 units at 30201 / 30401 / 30601 / 30901,
  the builder's base gone 2400 ticks later. Performance there: ~157 enemy and 46 own armed units, 0.68 ms per tick.
- *Reading:* the idle player sits on the references and inside the target. The builder holds as long as in A9V1 and A9V2's
  lower half, but **no seed of six survives the 20:00 phase** (the lead's aim was a minority): what kills it is the
  sum - the 10000 party's missile tank picking off turrets from the north ramp (the probe never focuses fire), the
  Atreides' first march at ~22000, the Harkonnen's at 28560. The steps that would make a builder see 30000 (Harkonnen
  first attack past the band's 24000, no 10000-17000 parties, the Atreides held to 20000+) take the stand phase below
  the band; a human who walls the two narrow ways up and keeps the tanks at the east slope should hold it - that is the
  play-test's question.

**Knobs** for the owner's rounds (in the order to try): too hard in the stand - the Atreides' first attack (18000, up to
the band's 24000), then their sonic tank preference, then the 10000 / 13500 / 17000 parties; too easy - the Atreides'
starport buying back on (the sheet), then their first attack earlier (8000 in the sheet), then the guard 8 drops to 6
(the sheet's order: first attacks, the assault parties, the guard). The assault itself: the countdowns 200-900 and the
three parties.

**Open points for the play-test.** (1) Is the stand (0-30000) survivable for a strong human with these values, and is the
joint assault then the climax it should be? (2) The north way up is a two-cell gap, the south-west ramp three cells, the
east slope wide open: fair, or should the north be wider? (3) The Death Hand aims at the palace (it is the computer
player's best target): one hit costs a sixth of it. (4) The 11.8 question 4 (43 free Sardaukar and a frigate) stands as
designed. (5) The counter-attack (30000 to the end) is not exercised by the probe (its builder dies first); a human will.

### 11.7 The campaign after E5: flow, territory map, epilogue

**Flow today** (the community-campaign path of 8.1). Missions are grouped by their names and played in the order
of their numbers. E6-E9 are single steps - no choice of territory; the second choices of 4.1 (E2b, E9b) are dropped
until the nine are approved. Per mission the same five files as E1-E5:

```
campaigns/emperor/E6V1.ini .mis.txt .MIS .map.txt .MAP    Name=The Hidden Hand - Mission 6: Bought and Paid For
                  E7V1 ...                                Name=The Hidden Hand - Mission 7: The Pact
                  E8V1 ...                                Name=The Hidden Hand - Mission 8: Throne on the Sand
                  E9V1 ...                                Name=The Hidden Hand - Mission 9: The Lion Throne
```

`[Basic]` as in E1-E5 (`Author=OpenD2K`, `SideId=3`, `Music=` LANDSAND / WAITGAME / FIGHTPWR / ARAKATAK, `Briefing=`),
`[Text]` as in the sheets, no `[Vars]`. `campaign.ini`: the comment "Built so far" gains the four;
`AllMissionsOpen=Yes` stays while the owner play-tests and goes when the nine are approved - from then on a mission
opens when the one before it is won, the catalogue's normal rule. After E9 the player is back on the campaign page;
the campaign's last words are E9's last message (below).

**The territory map** (Phase 4 of section 7; a proposal - nothing reads it yet: `catalog.cpp` takes only
`[Campaign] AllMissionsOpen` from `campaign.ini` and ignores other sections, so the table can be kept there from
now on). One section per mission with the fields of a campaign.uib record (private notes/campaign-flow.md 3) and a fourth
change list for the throne:

```
[Mission6]
Mission=E6V1          ; the mission's stem
Territory=21          ; region 1..27 of the globe
Holder=None           ; who holds it once the mission is won: Emperor / Atreides / Harkonnen / Ordos / None
ToAtreides=           ; other regions that change hands on the way to the next mission (at most three per list,
ToHarkonnen=20        ; as in campaign.uib): the Houses' own war goes on around ours
ToOrdos=
ToEmperor=
Multiplier=3.5        ; score multiplier
ScoreEnemy=Ordos      ; the House of the score page's enemy bars
Music=LANDSAND
Pointer=0,0           ; pointer position on the globe; 0,0 = the region's centroid
```

| | E6 | E7 | E8 | E9 |
|---|---|---|---|---|
| Territory | 21 | 2 | 6 | 13 |
| Where on the globe | south-east: Ordos ground (their start regions in campaign.uib are 21, 25, 27) | the far west: the Duke's country | the west centre, between the Duke's lost lands and the Baron's advance; it borders 4, which E7 gave the throne, and 5, where the Duke went | the middle of the northern desert - **the region of E1** |
| Holder after the mission | None: the Ordos lose their port country, no banner is shown yet (the last covert step) | Emperor: the first purple on the map | Emperor | Emperor |
| Changes shown with it | to Harkonnen 20: the Baron takes what the Ordos cannot hold | to Emperor 21 (the port is declared), 3 and 4 (the Duke's western lands fall with his guard); to Atreides 5: what is left of the Duke's army goes north, toward the Baron | to Emperor 7 and 8 (the south-west is swept); to Harkonnen 10 and 14: the Baron closes on the centre | to Emperor: every region. The contest is annulled |
| Score multiplier | 3.5 | 4.0 | 4.5 | 5.0 |
| Enemy bars on the score page | Ordos | Atreides | Harkonnen | Harkonnen |
| Music | LANDSAND | WAITGAME | FIGHTPWR | ARAKATAK |

- The order 21, 2, 6 is the one of 1.5 (it came from the reused maps and still reads well: Ordos country, the
  Duke's country, the advance between them). **E9 moves from 22 / 3 to 13**, the region where the first mission was
  played: the palace ends where the hidden hand began, in the middle of the map with every House around it - which
  is also the map's layout. The table allows it (E1 leaves 13 unpainted: `Holder=None`). If the owner prefers a
  region not seen before, 14 (south of it, as central) serves and the briefing's sentence about the first outpost
  goes.
- The start row and the rows of E1-E5 are written with Phase 4 (their regions per 1.5: 13, 5, 10, 9, 16). The change
  lists above assume what those rows will have to show by E5: the three Houses hold about a third of the globe each
  and the centre is contested.
- The briefing book, the in-game briefing and the score page take their text from the `.ini` files of the missions
  as they are; nothing new is needed from this design.

**Epilogue.** In the mission it is the last message, shown when the fourth House has neither a building nor a unit
left, 450 ticks before the win (11.6):

> It is done, Bashar. Arrakis is a fief of the throne. The throne has never been so strong - and never so visible.

For the end page of Phase 4 (a text page where the House campaigns show their end movie), kept as
`[Campaign] Epilogue=` in `campaign.ini`:

> It is done, Bashar. The contest is annulled; Arrakis is a fief of the throne, and the Houses go home with what
> is left of them. They go home knowing three things: that the Sardaukar bleed, that the Guild holds the
> Emperor's note, and that they now have one enemy in common. The throne has never been so strong - and never so
> visible.

It is the ending of 2.2: the Emperor wins, and the last word is uneasy on purpose.

### 11.8 What the engine and the tools need, fallbacks, build order

**No engine code is needed.** Every event and condition the four scripts use is implemented (mission_ext.cpp was
read for this design). Some have never carried one of our missions; each gets its game_test with the mission that
brings it in:

| Needed for | Event / condition | State | If it does not hold - the fallback |
|---|---|---|---|
| E6: stances flip on a capture | event 2 Allegiance (`both`), condition 0 with a foreign building type | the device of Harkonnen 8, vanilla types | - |
| E6, E8, E9: Sardaukar in slot 0 | extended events 44 / 43 / 42 | tested (G1). New: a swap in the middle of a mission, for a port that was captured | swap at tick 10 for any port: in E6 a starport we build then sells Sardaukar too - the capture loses a third of its point, the mission stands |
| all four: "N ticks after X" | extended event 36 Activate Timer on a Timer / Interval written `inactive=1` | implemented; not yet used by us | none that is clean (a timer cannot be started late any other way), so it is the first thing tested; the code is ten lines |
| E7: a clock in the middle of a mission | events 15 Set Timer, 16 Hide Timer | implemented; we have only used the `timer` line (E5) | the two minutes by messages alone (at 3000, 1500 and 0 ticks to go) |
| E7, E9: march on command, hold a march | extended event 46 Set AI Property (0xf18, 0xf3d, 0x1d18) | implemented; not yet used by us | the scripted parties carry the moment and events 6 / 7 quicken the rest |
| E8: a computer side stands down (twice) | extended event 46 on byte 1 ("enabled"), extended events 56 Select Unit and 89 Order Retreat | implemented (56 and 89 are used by community missions); switching a computer player off in mid-game is new | without 56 / 89: the units stop where they are instead of driving home. Without the switch there is **no** sound fallback for the Atreides (a side that has marched on us keeps attacking, 11.2) - then the palace kill has to do something else: the Duke's side is removed outright with event 3 Leave (everything of his blows up - crude, but a clear moment and safe). The company needs no switch to be safe (it has no attack groups); without it, it only stops getting frigates |
| E7: the trip-wires | condition 15 Check Buildings with an object filter (category 29: attacked by us; owner house 0: an Atreides template in our hands) | implemented; `mis_tool` has no words for filters, so `raw=` conditions (11.4) or a small addition to the tool | leave them out: a player can then raze or capture his ally's base unanswered before the turn - a known hole, not a broken mission. (The capture alone can also be caught without a filter: one Building Exists condition per Atreides building type on side 3) |
| E8: the palace lands | extended event 24 Add Building, method 1 | implemented and used by community missions; not yet by us (the open risk of section 7) | pre-place the palace for an unused side 5 "the Court" (house Emperor, allied, no computer player) and hand that side's buildings over at 18000 (extended event 62 without a filter). The palace is then in sight from tick 1 - a weaker moment, the same rules |
| E8: quits when bloodied | condition 4 Casualties | the device of Ordos 7-9, vanilla type | - |
| E7, E9: music at the moment | event 21 Play Music | implemented (app.cpp plays the request) | none needed |

**What the engine cannot do, and how the designs live with it.**

- *Forbid one building to the player* (template edits are not implemented): E6 does not try to stop the player
  from building a starport of his own; the Guild's Sardaukar and the company's frigates are tied to the **captured**
  port through its building type.
- *Make an ally fight back, or tell who attacked whom* other than through an object filter: E7's trip-wire.
- *Make a computer player that has marched on a side stop attacking it by a change of stance* (11.2: its attack
  groups remember the side; as the code reads, the original's Harkonnen 8 has the same hole): the stand-down
  switches the computer player off and calls its units home. A game_test with a column under way has to show the
  silence (11.5). The same finding is why the mercenaries of E6 and E8 never get attack groups of their own.
- *Make "neutral" safe:* one shell at a neutral makes an enemy of him, whoever fired it. E8 therefore ends both of
  its partnerships in "ally and switched off", not in "neutral".
- *Move infantry to another side* (Change Unit Owner kills them): the mercenaries change sides by stance in E6
  and E8, never by handing units over.
- *Change the in-game briefing during a mission:* new objectives are messages; the briefings of E7 and E8
  foreshadow instead ("whatever follows, the Palace must stand").
- *Show an ending page for a built-in campaign* on the community path: the last message and a delayed win; the
  longer text waits for Phase 4, like the territory entries.
- *Play objectives in the probe* (5.3): the capture, the turn, the palace kill and the landing are driven through
  game_test and judged by hand. *And its builder cannot deploy an MCV* (11.2) - all four missions start with a yard.
- *Speak:* the advisor is text by decision; no new sound is needed anywhere.

**Tools.** `mis_tool.py`: words for Set AI Property (`offset=`, `type=`), Play Music (`name=`) and the object
filter of Check Units / Check Buildings would replace the `data=` / `raw=` hex of the sheets - small, and not a
condition for building. `map_tool.py`: nothing new; these are its first maps of 84x100 and 100x110 and its first
real use of BLOXBGBS, BLOXBAT and BLOXTREE. The probe: nothing needed; useful would be a mark for every change of
stance and for the mission clock being set, so that the turn and the split show up in the reports.

**Build order.** The four maps and scripts do not depend on each other; shared are `tests/game_test.cpp`,
formats_test's folder check, `campaign.ini`'s comment and this document (the lead merges). Per mission: the
`.map.txt` to a clean `check` (the bands of 11.2, the routes, room at every base, E8's gap round the shelf) and a
picture; the `.mis.txt` with every `at=` looked up on the built ground; the `.ini`; game_test; the probe against the
sheet's table with six seeds; then the owner, one mission at a time (5.3). If only one can be finished in a night:
E6 - it uses the fewest untried events. E8 carries the most risk (Add Building, the two stand-downs), E9 the most
tuning.

**For the owner to decide** (none of it blocks the build):

1. E6 - "lost when the port is destroyed": before the capture too (as designed, like Atreides 5), or only once it
   is ours?
2. E7 - the turn is announced by an ultimatum with two minutes on the mission clock. Right, or would he rather have
   it by messages only, or with more or less time?
3. E8 - a captured Baron's palace gives the player the Death Hand (the stock quirk). Leave it in as a reward, or
   take it out (the script can destroy a captured palace)?
4. E9 - the region of E1 for the finale, or a new one; and whether 43 free Sardaukar and one frigate are what
   "all three channels" should mean, or too much help for a mission that is to be hard.
5. Hard difficulty rests on the stock rules in all four (prices, build speeds). A Difficulty condition could add a
   party at E7's turn and E9's assault on Hard; it is not designed in.


## 12. The territory map (owner 2026-12-06, built)

> Owner: "update the missions for Emperor and show the same idea map as in the original, but with violet filling. So
> it will be not a list of missions but the mission itself." This replaces the community-path flow of 8.3 / 11.7 for
> the Emperor button; section 11.7's table was a proposal and is superseded by the one below.

**Flow.** House selection -> **Emperor** -> the map-unfolding movie (`MVE_UNFOLD`, as after a House's "Yes") ->
`GLOBE` of house 3 at MissionNumber 1 -> click the territory -> the picture-book briefing (`PRECAP`) -> Continue ->
battle -> score page -> the map again (MissionNumber + 1 when won, the same when lost) ... after E9: score -> the final
map (all violet) -> credits.
The same `CampaignScreens` pages in both looks (Original: integer scale; Enhanced: smooth). There is no briefing movie
and no "Do you want to play House X?" page for the Emperor; "Your house" (play-as) is not offered for him (the three
Houses keep it). Load / Save on the map work as for the Houses (a campaign-map save with `campaignHouse` 3; old builds
reject such a file with "Bad campaign-map save"); Cancel -> "leave the campaign map?" -> main menu.

**Code.** `game/campaign.*`: a fourth table (`kEmperorHouse` = 3, `kTableHouses` = 4; `kNoOwner` moved from 3 to 4),
a fourth change list ("to the Emperor") and a fourth reveal group in `CampaignRecord` (both unused by campaign.uib's
records, which stay bit-exact: game_test checks it), `parseEmperorCampaign` (the ini below), `emperorMissionNumber`.
`platform/campaign_screens.*`: `openEmperor`, the table loaded in `setData` from `campaigns/emperor/campaign.ini`,
`LoadMission e<n>v1` -> `PRECAP` built from `LA1MIS.uil` (`emperorBriefingPage`: the picture book without the
arrows to the unit pages; title = the mission's name after "The Hidden Hand - ", body = its `Briefing=`, both in the
UI language), the start = the same `GameStart` as the Emperor's mission list (`kCommunityHouse` + the campaign id, so
battle saves and the in-game briefing are unchanged). `Menu::returnFromGame` sends any won / lost Emperor mission
(also one started from the Select-mission tab or the community page) to the score page and the map, and still marks
it won in `community_progress.ini`. `Menu::openEmperorCampaign` falls back to the list (`openEmperorList`) when the
table or the missions are missing. The mission list stays reachable for replays: Select mission -> Emperor tab
(Enhanced) and Select Mission -> Community (Original), as the Houses replay theirs from the Select Mission page.

**Violet.** The original has a pre-coloured picture per House and region (`UI_GFX/Regions/<a|h|o><n>.BMP`, 8-bit,
magenta key), blitted over `DUNEMAP` (re/notes/campaign-flow.md 3); there is no recolour in the game. Ours: the
Harkonnen picture of the region (the most saturated of the three) loaded with every pixel's hue set to **290 degrees**
(HSV; saturation and value kept: `render::Texture::load(..., hueDegrees)`, `OriginalUi::imageIn(sub, name, hue)`),
the hue of the Emperor's ramp in COLOURS.BIN (row 3: #902898 ...). Done at run time from the player's own files;
nothing recoloured is written or shipped. The score page's bars are the red ones with the same hue; the House crest
of the score page and of the pointer has no Emperor version, so the score page writes "Emperor" in violet in the
crest's place and the pointer is four violet arrows of our own (drawn shapes, moving in and out at the pointers'
14 fps / 20 frames rhythm). The high-score table names the House "Emperor".

**The table** (`campaigns/emperor/campaign.ini`, sections `[Territories]`, `[Mission1..9]` and `[Final]`; the fields of a
campaign.uib record, at most three territories per list; `RevealOrder=Emperor,Harkonnen,Ordos,Atreides`). A list
under a mission is shown on the map after that mission is won (the original's semantics). One territory per step.

Rewritten 2026-12-07 after the owner's play-through ("in mission 8 Harkonnen came from nowhere onto Atreides tiles ...
mission 9 the same: some tiles looked like they belong to nobody but they were the Emperor's"). **Cause:** not a
code bug in rebuilding the owners (globeState is a pure function of house + MissionNumber, so a save, Prev / Next
and a new map all give the same result), but (a) the table itself: E7's list gave the Harkonnen regions 4 and 6 in
the middle of the Atreides lands with no Harkonnen land near them, and E8's list handed the Emperor's own regions 10,
9 and 16 back to the three Houses (on the E9 map the Atreides' grey-blue picture on 10 reads as bare sand); and
(b) the reveal: CreateGlobe draws DUNEMAP with only the territories that are not fresh, so a region that changes
hands is bare sand until its turn comes and then fades in - original behaviour, but with violet regions going back
to the Houses it looked like land coming from nobody. Now:
- **Rules** (owner): a region the Emperor won stays violet to the end; a House only takes a region next to land it
  already held (a short chain out of it at most), rarely and as the story says; every target borders the Emperor's
  land; the violet only grows, like the player's colour in the original tables (theirs: about 25 of 27 regions
  before mission 9). game_test `testEmperorTerritoryMap` checks all of it on the shipped ini (neighbours computed
  from the region outlines) and that map n starts where map n-1 ended.
- **Reveal** (not original, the Emperor's map only): a changing region keeps its previous owner's picture until the
  new owner's fades in over it (taken, not appearing from nowhere). The Houses' maps stay as the original draws them.

| Map | Target | Story | New on this map (won the step before) | Speech on this map |
|---|---|---|---|---|
| E1 | 13 | the outpost under no banner | the Houses' start regions: A 2, 3, 4; H 12, 18, 22; O 21, 25, 27 | E_MAP1 (with the Harkonnen group: nothing violet yet) |
| E2 | 10 | the Harkonnen post (H) | 13 violet; H 9, 10 (scouts out of 12); O 17 (from 21) | E_MAP2 |
| E3 | 7 | the plateau below the Duke's rock | 10, 14 violet; A 6 (from 4) | E_MAP3 |
| E4 | 9 | the Harkonnen listening post (H) | 7, 11 violet; A 5 (from 4 / 6) | E_MAP4 |
| E5 | 16 | the Guild's port (O) | 9, 15 violet; O 16 (from 17) | E_MAP5 |
| E6 | 17 | the Ordos starport (O) | 16, 19 (the smugglers' mesa) violet | E_MAP6 |
| E7 | 8 | the Palace on the Duke's southern rock (A) | 17, 20 violet; A 8 (from 3: the Duke offers it) | E_MAP7 |
| E8 | 4 | the Duke's western rock (A), the Baron's Palace | 8, 23, 24, 26 violet (the Ordos army broken) | E_MAP8 |
| E9 | 13 | the Lion Throne, on our own first region | 4, 1, 5, 6 violet: only the Houses' start regions are left | E_MAP9 |
| Final | - | after E9's score page, then the credits | the Houses' last eight regions: all 27 violet | E_MAP10 |

Violet per map: 0, 1, 3, 5, 7, 9, 11, 15, 19, 27. Multipliers 1.0 .. 5.0 and the score enemies as before.

**The end** (re/notes/campaign-flow.md section 2): after a House's mission 9 the original raises MissionNumber to 10,
plays `MVE_<HOUSE>_END` (the victory movie), then the score page, then CREDITS (CUIManager__ProcessJump: GLOBE is
replaced by CREDITS when MissionNumber >= 10); it shows no territory map after mission 9 - its "conquered" picture
is the mission-9 map, where everything but the last target is already in the player's colour, with the record-9
line ("... will prevail"). The Emperor has no victory movie, so ours: E9 map (19 violet, line E_MAP9) -> E9 won ->
score page -> the **final map** (MissionNumber 10: the Houses' last regions turn violet one by one, line E_MAP10,
then all of Arrakis is violet; no title, no target) -> CREDITS after a click / Enter / Esc, or 6 s after the
territories and the speech are done. Prev steps back from it; Next reaches it once it was shown; a campaign-map save
on it reopens it. Not original.

**The map lines** (the original: campaign.uib record[n] +0x40 / +0x7C / +0xB8 = one sample per reveal group,
FUN_0042c6b0: on map n, before the first new region of group k appears, the game waits for the current speech and
queues record[n]'s sample of that group unless it is "NONE"; a group with no new region says nothing. The Houses use
three lines on maps 1-2 (their own group and the two others: C_A1a/b/c = AI_MAP1A/B/C ...) and one line, their own,
later; the mission-9 map has the closing line, e.g. AI_MAP9A, HI_MAP9A, OI_MAP9A.) Ours: one line per map,
`Speech<House>=E_MAP<n>` in `[Mission<n>]` (the speech of record n, played on map n) and `[Final]`, files
`campaigns/emperor/voice/[<lang>/]MAP<n>.AUD` (SoundBank's E_ samples), our own wording
(`tools/voice/emperor_map[_<lang>].tsv`, generated by `tools/voice/emperor_announcer.py --map`):

| Line | English |
|---|---|
| E_MAP1 | The Great Houses have landed on Arrakis. The throne's hand stays hidden. |
| E_MAP2 | An outpost under no banner holds the deep desert. |
| E_MAP3 | The Harkonnen post is silenced. No witnesses remain. |
| E_MAP4 | The Ordos are broken. The Duke does not know whom to thank. |
| E_MAP5 | The evidence is ashes. Imperial forces hold the north. |
| E_MAP6 | The Guild's port is secured. Imperial troops land in strength. |
| E_MAP7 | The starport belongs to the throne. The Duke offers his southern rock. |
| E_MAP8 | The Imperial Palace has landed. The throne no longer hides. |
| E_MAP9 | The Houses are driven back to where they began. The Lion Throne will stand. |
| E_MAP10 | Arrakis belongs to the Emperor. |

Voices = each language's Emperor voice: English `john` 1.2 / -25 and Russian `madirus` 1.1 (Yandex SpeechKit, as the
announcer); Ukrainian Piper mykyta (as the announcer, stress-marked text); German / French / Spanish have no
announcer of their own, so the Piper CC0 voices of their Emperor unit replies (thorsten-high, gilles-low,
davefx-medium). Same processing and level as the announcer (-15.2 dBFS active RMS, 30 / 430 ms pads). Chinese
(2026-12-07, `emperor_map_zh.tsv`): FireRedTTS3 spoken from the zh announcer's own cached bootstrap clip (`--map --lang
zh` reuses `WORK/raw-zh/boot`), so the same voice as `voice/zh-CN/<EVENT>.AUD`; Whisper toneless pinyin error mean 0.04,
max 0.12 (MAP2 seed=505, MAP4 seed=909 picked from 3 candidates each).

**Prev / Next** (Globe.uil's two text buttons; FUN_0042d0e0 / FUN_0042d110 step MissionNumber in 1..9 with no
check, so the original's Next skips missions - Discord #suggestions "Campaing rewind", Nixon and l0cal 2026-12-04):
not original, `game::globeStep` - Next goes no further than the furthest map reached (a map shown after a win, a
score page, or a loaded save; per campaign in `campaign_progress.ini` next to settings.ini), Prev to any earlier map;
the button that cannot step is drawn disabled. A mission is completed only by winning it; replaying a won mission is
Prev, then the region. Applies to all four campaigns. game_test `testCampaignGlobeStep`, `testEmperorTerritoryMap`.

**Screenshots:** `--menu-page campaign-map-e<N>[-reached<R>][-at<U>]` (the Emperor's map at MissionNumber N, finished;
N = 10 the final map; `-at<U>` = after U animation updates instead of finished),
`briefing-emperor<N>`, `score-e`; `campaign-map[-a|-h|-o]<N>-reached<R>` for the Houses; `emperor` = the button's
target, `emperor-list` = the old list.
